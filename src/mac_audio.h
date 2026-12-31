// mac_audio.h - the macOS port's ears: what the Mac is playing, for music.cpp (Windows: WASAPI loopback).
// A Core Audio process tap (macOS 14.2+) on everything playing except this process, read through a private aggregate
// device. The first use asks the user for "System Audio Recording" permission (Privacy & Security); refused, the tap
// delivers silence.
#pragma once
#ifdef __APPLE__

#include <cstdint>
#include <string>

namespace mac_audio {

using Sink = void (*)(const float* interleaved_stereo, uint32_t frames);

// Starts the tap; frames arrive on a Core Audio thread. false + *why when it can't be had (older macOS, ...).
bool StartTap(Sink sink, uint32_t* rate, std::string* why);
void Stop();
// The launcher says whether a call is showing Lightsynth Camera (mac_camera.mm). While one is, every program of the
// collection leaves the call apps out of what it hears, so the lights follow the music and not the voices; the rest of
// the time music played in Discord or Slack drives them like any other.
void LeaveOutCalls(bool on);

}  // namespace mac_audio

#endif
