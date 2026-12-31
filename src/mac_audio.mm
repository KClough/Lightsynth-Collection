// mac_audio.mm - see mac_audio.h. Core Audio process tap -> private aggregate device -> IOProc -> Sink.
#include "mac_audio.h"

#import <CoreAudio/AudioHardware.h>
#import <CoreAudio/AudioHardwareTapping.h>
#import <CoreAudio/CATapDescription.h>
#import <Foundation/Foundation.h>
#include <notify.h>
#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <mutex>
#include <thread>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace mac_audio {
namespace {

AudioObjectID g_tap = kAudioObjectUnknown;
AudioObjectID g_agg = kAudioObjectUnknown;
AudioDeviceIOProcID g_proc = nullptr;
Sink g_sink = nullptr;
std::mutex g_lock;              // the IOProc's set-up (its own thread) against Stop
NSMutableArray<NSNumber*>* g_self = nil;   // our own audio object, always left out
CATapDescription* g_desc = nil;
std::vector<float> g_scratch;   // interleaving non-interleaved buffers (sized before start)

// MAC_AUDIO_DEBUG=1: the peak level heard, about once a second (silence all along = no permission).
bool g_debug = false;
uint64_t g_debug_frames = 0;
float g_debug_peak = 0;
void Deliver(const float* f, uint32_t n) {
  if (g_debug) {
    for (uint32_t i = 0; i < n * 2; ++i) g_debug_peak = std::max(g_debug_peak, std::fabs(f[i]));
    if ((g_debug_frames += n) >= 48000) {
      fprintf(stderr, "mac_audio: peak %.4f\n", g_debug_peak);
      g_debug_frames = 0;
      g_debug_peak = 0;
    }
  }
  g_sink(f, n);
}

template <typename T> OSStatus Get(AudioObjectID obj, AudioObjectPropertySelector sel, T* out, UInt32 qsize = 0,
                                   const void* qdata = nullptr) {
  AudioObjectPropertyAddress a{sel, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
  UInt32 size = sizeof(T);
  return AudioObjectGetPropertyData(obj, &a, qsize, qdata, &size, out);
}

std::string Status(const char* what, OSStatus st) {
  char buf[96];
  snprintf(buf, sizeof buf, "%s failed (OSStatus %d)", what, int(st));
  return buf;
}

// ---- call apps, left out while Lightsynth Camera is in use ----
// By the start of the bundle id: what they play mostly comes from helpers (com.hnc.Discord.helper, FaceTime's
// avconferenced), and a tap matches a process only by its own id.
constexpr const char* kCallApps[] = {"us.zoom.", "com.apple.FaceTime", "com.apple.avconferenced", "com.microsoft.teams",
                                     "com.cisco.webex", "Cisco-Systems.Spark", "com.hnc.Discord",
                                     "com.tinyspeck.slackmacgap"};
// "In use", from the launcher to every program: a Darwin notification whose state is the launcher's pid (0 = not in
// use), so that a launcher that crashed doesn't leave it set.
constexpr const char* kInUse = "io.github.lightsynth-collection.camera-in-use";
int g_in_use = NOTIFY_TOKEN_INVALID;
AudioObjectPropertyListenerBlock g_procs_changed = nil;
constexpr AudioObjectPropertyAddress kProcs{kAudioHardwarePropertyProcessObjectList, kAudioObjectPropertyScopeGlobal,
                                            kAudioObjectPropertyElementMain};

dispatch_queue_t CallsQueue() {
  static dispatch_queue_t q = dispatch_queue_create("lightsynth.calls", DISPATCH_QUEUE_SERIAL);
  return q;
}

bool CameraInUse() {
  uint64_t pid = 0;
  return g_in_use != NOTIFY_TOKEN_INVALID && notify_get_state(g_in_use, &pid) == NOTIFY_STATUS_OK && pid &&
         kill(pid_t(pid), 0) == 0;
}

NSArray<NSNumber*>* LeftOut() {
  NSMutableArray<NSNumber*>* out = [NSMutableArray arrayWithArray:g_self];
  UInt32 size = 0;
  if (!CameraInUse() || AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &kProcs, 0, nullptr, &size) != noErr)
    return out;
  std::vector<AudioObjectID> ids(size / sizeof(AudioObjectID));
  if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &kProcs, 0, nullptr, &size, ids.data()) != noErr) return out;
  ids.resize(size / sizeof(AudioObjectID));
  for (AudioObjectID id : ids) {
    CFStringRef s = nullptr;
    if (Get(id, kAudioProcessPropertyBundleID, &s) != noErr || !s) continue;
    NSString* bundle = (__bridge_transfer NSString*)s;
    for (const char* app : kCallApps)
      if ([bundle hasPrefix:@(app)]) {
        [out addObject:@(id)];
        break;
      }
  }
  return out;
}

// The running tap brought up to date (on CallsQueue): the camera came into use or went out of it, or a program that
// makes sound started or ended.
void UpdateLeftOut() {
  std::lock_guard lock(g_lock);
  if (g_tap == kAudioObjectUnknown || !g_desc) return;
  NSArray<NSNumber*>*now = LeftOut(), *before = g_desc.processes;
  if ([[NSSet setWithArray:now] isEqualToSet:[NSSet setWithArray:before]]) return;
  g_desc.processes = now;
  AudioObjectPropertyAddress a{kAudioTapPropertyDescription, kAudioObjectPropertyScopeGlobal,
                               kAudioObjectPropertyElementMain};
  CATapDescription* desc = g_desc;
  const OSStatus st = AudioObjectSetPropertyData(g_tap, &a, 0, nullptr, sizeof(desc), &desc);
  if (st != noErr) g_desc.processes = before;   // (tried again at the next change)
  if (st != noErr) fprintf(stderr, "mac_audio: %s\n", Status("changing the tap", st).c_str());
  else if (g_debug) fprintf(stderr, "mac_audio: %d call processes left out\n", int(now.count - g_self.count));
}

}  // namespace

void LeaveOutCalls(bool on) {
  static int token = NOTIFY_TOKEN_INVALID;
  if (token == NOTIFY_TOKEN_INVALID && notify_register_check(kInUse, &token) != NOTIFY_STATUS_OK) return;
  notify_set_state(token, on ? uint64_t(getpid()) : 0);
  notify_post(kInUse);
}

bool StartTap(Sink sink, uint32_t* rate, std::string* why) {
  if (@available(macOS 14.2, *)) {
  } else {
    *why = "the system audio tap needs macOS 14.2 or later";
    return false;
  }
  @autoreleasepool {
    // everything playing, except ourselves (no audio object yet = nothing to leave out) and, while Lightsynth Camera
    // is in use, the call apps
    g_debug = std::getenv("MAC_AUDIO_DEBUG") != nullptr;
    g_self = [NSMutableArray array];
    pid_t pid = getpid();
    AudioObjectID self_obj = kAudioObjectUnknown;
    if (Get(kAudioObjectSystemObject, kAudioHardwarePropertyTranslatePIDToProcessObject, &self_obj, sizeof pid, &pid) ==
            noErr &&
        self_obj != kAudioObjectUnknown)
      [g_self addObject:@(self_obj)];
    if (g_in_use == NOTIFY_TOKEN_INVALID)
      notify_register_dispatch(kInUse, &g_in_use, CallsQueue(), ^(int) { UpdateLeftOut(); });
    CATapDescription* desc = [[CATapDescription alloc] initStereoGlobalTapButExcludeProcesses:LeftOut()];
    desc.name = @"Lightsynth Collection";
    desc.privateTap = YES;
    desc.muteBehavior = CATapUnmuted;
    OSStatus st = AudioHardwareCreateProcessTap(desc, &g_tap);
    if (st != noErr) {
      *why = Status("AudioHardwareCreateProcessTap", st);
      g_tap = kAudioObjectUnknown;
      Stop();
      return false;
    }
    AudioStreamBasicDescription fmt{};
    if ((st = Get(g_tap, kAudioTapPropertyFormat, &fmt)) != noErr) {
      *why = Status("reading the tap's format", st);
      Stop();
      return false;
    }

    // the aggregate device: the default output as its clock, the tap as its input
    AudioObjectID out_dev = kAudioObjectUnknown;
    CFStringRef out_uid = nullptr;
    Get(kAudioObjectSystemObject, kAudioHardwarePropertyDefaultSystemOutputDevice, &out_dev);
    if (out_dev != kAudioObjectUnknown) Get(out_dev, kAudioDevicePropertyDeviceUID, &out_uid);
    NSMutableDictionary* agg = [@{
      @kAudioAggregateDeviceNameKey : @"Lightsynth Collection tap",
      @kAudioAggregateDeviceUIDKey : [[NSUUID UUID] UUIDString],
      @kAudioAggregateDeviceIsPrivateKey : @YES,
      @kAudioAggregateDeviceIsStackedKey : @NO,
      @kAudioAggregateDeviceTapAutoStartKey : @YES,
      @kAudioAggregateDeviceTapListKey : @[ @{
        @kAudioSubTapUIDKey : desc.UUID.UUIDString,
        @kAudioSubTapDriftCompensationKey : @YES,
      } ],
    } mutableCopy];
    if (out_uid) {
      NSString* uid = (__bridge_transfer NSString*)out_uid;
      agg[@kAudioAggregateDeviceMainSubDeviceKey] = uid;
      agg[@kAudioAggregateDeviceSubDeviceListKey] = @[ @{@kAudioSubDeviceUIDKey : uid} ];
    }
    if ((st = AudioHardwareCreateAggregateDevice((__bridge CFDictionaryRef)agg, &g_agg)) != noErr) {
      *why = Status("AudioHardwareCreateAggregateDevice", st);
      g_agg = kAudioObjectUnknown;
      Stop();
      return false;
    }

    g_sink = sink;
    const bool interleaved = !(fmt.mFormatFlags & kAudioFormatFlagIsNonInterleaved);
    const bool is_float = (fmt.mFormatFlags & kAudioFormatFlagIsFloat) && fmt.mBitsPerChannel == 32;
    if (!is_float) {
      *why = "the tap's format isn't 32-bit float";
      Stop();
      return false;
    }
    g_scratch.assign(16384 * 2, 0.0f);
    // The IOProc on a thread of its own: while macOS's permission prompt for this app is open, creating it waits
    // (in coreaudiod) until the user answers - on the main thread that froze the launcher with a black window.
    *rate = uint32_t(fmt.mSampleRate);
    {
      std::lock_guard lock(g_lock);
      g_desc = desc;
      g_procs_changed = ^(UInt32, const AudioObjectPropertyAddress*) { UpdateLeftOut(); };
      AudioObjectAddPropertyListenerBlock(kAudioObjectSystemObject, &kProcs, CallsQueue(), g_procs_changed);
    }
    dispatch_async(CallsQueue(), ^{ UpdateLeftOut(); });   // (what changed since LeftOut above)
    std::thread([interleaved] {
    std::lock_guard lock(g_lock);
    if (g_agg == kAudioObjectUnknown) return;   // (stopped meanwhile)
    OSStatus st = AudioDeviceCreateIOProcIDWithBlock(
        &g_proc, g_agg, nullptr,
        ^(const AudioTimeStamp*, const AudioBufferList* in, const AudioTimeStamp*, AudioBufferList*,
          const AudioTimeStamp*) {
          if (!in || in->mNumberBuffers == 0 || !g_sink) return;
          const AudioBuffer& b0 = in->mBuffers[0];
          if (interleaved || in->mNumberBuffers == 1) {
            const UInt32 ch = std::max<UInt32>(1, b0.mNumberChannels);
            const UInt32 frames = b0.mDataByteSize / (sizeof(float) * ch);
            const float* src = static_cast<const float*>(b0.mData);
            if (ch == 2) {
              Deliver(src, frames);
            } else {   // mono / more channels: the first two (or the one twice)
              const UInt32 n = std::min<UInt32>(frames, UInt32(g_scratch.size() / 2));
              for (UInt32 i = 0; i < n; ++i) {
                g_scratch[i * 2] = src[i * ch];
                g_scratch[i * 2 + 1] = src[i * ch + (ch > 1 ? 1 : 0)];
              }
              Deliver(g_scratch.data(), n);
            }
          } else {   // one buffer per channel
            const AudioBuffer& b1 = in->mBuffers[in->mNumberBuffers > 1 ? 1 : 0];
            const UInt32 frames = std::min<UInt32>(b0.mDataByteSize / sizeof(float), UInt32(g_scratch.size() / 2));
            const float* l = static_cast<const float*>(b0.mData);
            const float* r = static_cast<const float*>(b1.mData);
            for (UInt32 i = 0; i < frames; ++i) {
              g_scratch[i * 2] = l[i];
              g_scratch[i * 2 + 1] = r[i];
            }
            Deliver(g_scratch.data(), frames);
          }
        });
    if (st != noErr) {
      fprintf(stderr, "mac_audio: %s\n", Status("AudioDeviceCreateIOProcIDWithBlock", st).c_str());
      g_proc = nullptr;
      return;
    }
    if ((st = AudioDeviceStart(g_agg, g_proc)) != noErr)
      fprintf(stderr, "mac_audio: %s\n", Status("AudioDeviceStart", st).c_str());
    }).detach();
    return true;
  }
}

void Stop() {
  if (g_procs_changed)   // (outside the lock its block takes)
    AudioObjectRemovePropertyListenerBlock(kAudioObjectSystemObject, &kProcs, CallsQueue(), g_procs_changed);
  g_procs_changed = nil;
  std::lock_guard lock(g_lock);
  if (g_in_use != NOTIFY_TOKEN_INVALID) notify_cancel(g_in_use);
  g_in_use = NOTIFY_TOKEN_INVALID;
  g_desc = nil;
  if (g_agg != kAudioObjectUnknown && g_proc) {
    AudioDeviceStop(g_agg, g_proc);
    AudioDeviceDestroyIOProcID(g_agg, g_proc);
  }
  g_proc = nullptr;
  if (g_agg != kAudioObjectUnknown) AudioHardwareDestroyAggregateDevice(g_agg);
  g_agg = kAudioObjectUnknown;
  if (g_tap != kAudioObjectUnknown) {
    if (@available(macOS 14.2, *)) AudioHardwareDestroyProcessTap(g_tap);
  }
  g_tap = kAudioObjectUnknown;
  g_sink = nullptr;
}

}  // namespace mac_audio
