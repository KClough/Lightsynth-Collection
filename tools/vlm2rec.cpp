// vlm2rec: VLM-2 (Nuon, Samsung N501 PE 1.3.51) recorded headless - reference frames for the native VLM-2 work.
//
// Runs MoparStephen's VLM-2 runner (vlm2run.cof built for PE 1.3.51: Private\VLM2\VLM2-151) in the Nuance libretro
// core (build_nuance\nuance_libretro.dll, tools\build_nuance.bat) with emulated timing and no window, and saves the
// frames VLM-2 finishes, read straight from its framebuffers (no OSD, no display path):
//  - the PE's env object (pointer at $806302CC) gives fbBase / fbSize / fbCount; VLMTick returns
//    fbBase + fbSize * [$80630230] and then advances [$80630230], so a change of that index = a finished frame, the
//    previous index its buffer. Pixels: 32bpp YCrCb (bytes Y Cr Cb -), 176x120 at the top left of a 360-wide buffer,
//    converted as Nuance's display shader does (CCIR-601: Y 16-235, Cr / Cb 16-240, BT.601 matrix).
//  - Music: the host side of the runner's live-audio mailbox ($80700000: 'VLMA', ring of big-endian int16 L,R at
//    +0x40, write count +0x0C, rate +0x10, state +0x14, source +0x18, features +0x1C) from a music file (miniaudio:
//    WAV / MP3 / FLAC), 48 kHz, 800 frames per field (60 Hz), looped; without --music, silence.
//  - Effects: the runner's controls (A next, B previous, NUON hold); hold is pressed once VLM-2 runs (checked with
//    the runner's _autoHold from vlm2app.cof's symbols, when that file is beside the .cof).
//
// usage: vlm2rec --cof=<vlm2run.cof> --out=<dir> [--music=<file>] [--core=<dll>]
//          [--effect=E] [--seconds=S] [--every=N] [--raw] [--width=176|180]    record every Nth frame for S seconds
//          [--survey[=A-B]] [--warm=2.5]                                         one frame per effect + contact sheets
//          [--press=F:a|b|start|nuon|l|r|up|down|left|right|cup|cdown|cleft|cright[:len]] (fields after start)
//          [--mpe3] [--vbeat] [--stick=X,Y] [--post=N]  controller dumps; tests: hold the stick, a beat post every N fields
//          [--verbose]
// Output: BMPs (+ .ycc raw 176x120x4 YCrCb with --raw), frames.csv (frame, field, effect, gain, beat params).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#include "miniaudio.h"

namespace fs = std::filesystem;

static std::string U8(const fs::path& p) {
  const auto s = p.u8string();
  return std::string(s.begin(), s.end());
}

// ---- libretro (the parts we use)
struct retro_game_info { const char* path; const void* data; size_t size; const char* meta; };
typedef bool (*env_t)(unsigned, void*);
typedef void (*video_t)(const void*, unsigned, unsigned, size_t);
typedef void (*audio1_t)(int16_t, int16_t);
typedef size_t (*audiob_t)(const int16_t*, size_t);
typedef void (*poll_t)();
typedef int16_t (*state_t)(unsigned, unsigned, unsigned, unsigned);
enum { ENV_GET_SYSTEM_DIRECTORY = 9, ENV_SET_HW_RENDER = 14, ENV_GET_LOG_INTERFACE = 27 };
enum { J_B = 0, J_Y = 1, J_SELECT = 2, J_START = 3, J_UP = 4, J_DOWN = 5, J_LEFT = 6, J_RIGHT = 7, J_A = 8, J_X = 9,
       J_L = 10, J_R = 11, J_L2 = 12, J_R2 = 13 };

static std::string g_sysdir;
static bool g_verbose = false;
static uint16_t g_buttons = 0;  // bit = libretro joypad id

static void LogCb(int, const char* fmt, ...) {
  if (!g_verbose) return;
  va_list a; va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a);
}
static bool Env(unsigned cmd, void* data) {
  switch (cmd) {
    case ENV_GET_SYSTEM_DIRECTORY: *(const char**)data = g_sysdir.c_str(); return true;
    case ENV_GET_LOG_INTERFACE: *(void**)data = (void*)&LogCb; return true;
    default: return false;  // also SET_HW_RENDER: no GL, the core's software path (we read memory, not its picture)
  }
}
static void Video(const void*, unsigned, unsigned, size_t) {}
static void Audio1(int16_t, int16_t) {}
static size_t AudioB(const int16_t*, size_t n) { return n; }
static void Poll() {}
static int16_t State(unsigned port, unsigned dev, unsigned, unsigned id) {
  return port == 0 && dev == 1 && id < 16 && (g_buttons >> id & 1) ? 1 : 0;
}

// ---- the machine's memory (big-endian words)
static uint8_t* g_sys = nullptr;  // system bus $80000000
static size_t g_sys_size = 0;
static uint8_t* g_main = nullptr;  // main bus $40000000
static uint8_t* g_mpe2 = nullptr;  // MPE2 (the renderer) local memory, $20000000 + (addr & 0x7FFFFF)
static size_t g_main_size = 0;

static uint8_t* Ptr(uint32_t a, size_t n) {
  if (a >= 0x80000000u && a - 0x80000000u + n <= g_sys_size) return g_sys + (a - 0x80000000u);
  if (a >= 0x40000000u && a < 0x80000000u && a - 0x40000000u + n <= g_main_size) return g_main + (a - 0x40000000u);
  return nullptr;
}
static uint32_t Rd(uint32_t a) {
  const uint8_t* p = Ptr(a, 4);
  return p ? uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3] : 0;
}
static void Wr(uint32_t a, uint32_t v) {
  if (uint8_t* p = Ptr(a, 4)) { p[0] = uint8_t(v >> 24); p[1] = uint8_t(v >> 16); p[2] = uint8_t(v >> 8); p[3] = uint8_t(v); }
}

// PE 1.3.51 (Samsung N501 update, BIOS ROM 1.3.52) - Private\VLM2\README.txt has the map from 1.3.45.
constexpr uint32_t kPeVersion = 0x8066A7C8;   // "PE version 1.3.51.00"
constexpr uint32_t kRunning = 0x80630220;
constexpr uint32_t kNumEffects = 0x80630224;
constexpr uint32_t kCurEffect = 0x80630228;
constexpr uint32_t kShowIndex = 0x80630230;
constexpr uint32_t kEnvPtr = 0x806302CC;
constexpr uint32_t kPeFrame = 0x80630238;     // the frame number VLMTick sends the renderer (mod 0x8000)
constexpr uint32_t kParams = 0x8066557C;      // VLM parameters: 0 gain, 1/2 stick, 3 beat post, 5 beat detect
constexpr uint32_t kBank = 0x80637EA0;        // VLM-2's built-in effect bank (descriptors are edited in place)
constexpr uint32_t kBankSize = 0x2BB70;       // its size (vlm2test --list)
constexpr uint32_t kAudio = 0x806302D0;       // audio buffer: scaled / raw / slew spectra, levels, envelopes
constexpr uint32_t kPacket = 0x80665560;      // the comm packet VLMTick sends MPE2: target fb, audio, blob, frame|effect
constexpr uint32_t kMailbox = 0x80700000;
constexpr uint32_t kMagic = 0x564C4D41;       // 'VLMA'
constexpr int kRate = 48000, kPerField = 800;

// ---- --records: the target framebuffer after each renderer record (the per-routine tests). MPE2's kernel (the same
// 0x4DC bytes at the start of every routine image) comes back to $2030014E with the DMA idle before it loads each
// record: hit 0 of a job is before the first record, hit k after record k-1 (whose tag is still at $201000BC).
// r<pe_frame>_<k>.rec, little-endian header 'V2RC' version=1 pe_frame k tag target, then the target's 360x120x4
// pixels and MPE2 DTRAM $20100000..+0x1000 as they are (big-endian); version 2 adds the bank as it is then (u32 size,
// bytes): the bank is state - routine 7 writes the shape streams routine 6 draws, 2.3 paints textures.
static fs::path g_rec_dir;
static uint32_t g_rec_frame = 0xFFFFFFFF;
static int g_rec_k = 0;
static uint32_t Mpe2(uint32_t a) {
  const uint8_t* p = g_mpe2 + (a & 0x7FFFFF);
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
static void RecordHook(int, uint32_t) {
  if (!g_mpe2) return;
  const uint32_t job = Mpe2(0x20100188), frame = job >> 16, tag = Mpe2(0x201000BC), target = Mpe2(0x20100184);
  if (frame != g_rec_frame) { g_rec_frame = frame; g_rec_k = 0; }
  const int k = g_rec_k++;
  const uint8_t* px = Ptr(target, 360 * 120 * 4);
  if (!px) return;
  char name[48];
  snprintf(name, sizeof name, "r%05u_%d.rec", frame, k);
  FILE* fp = _wfopen((g_rec_dir / name).c_str(), L"wb");
  if (!fp) return;
  const uint32_t hdr[6] = {0x43523256, 2, frame, uint32_t(k), k ? tag : 0, target};
  fwrite(hdr, 4, 6, fp);
  fwrite(px, 1, 360 * 120 * 4, fp);
  fwrite(g_mpe2 + 0x100000, 1, 0x1000, fp);
  const uint32_t bank_size = kBankSize;
  const uint8_t* bank = Ptr(kBank, bank_size);
  const uint32_t n = bank ? bank_size : 0;
  fwrite(&n, 4, 1, fp);
  if (n) fwrite(bank, 1, n, fp);
  fclose(fp);
}

// --reghook=ADDR: MPE2's r0..r31 each time it starts a block at ADDR (a branch target or return address), for
// reading what a routine really gets.
static void (*g_get_regs)(int, uint32_t*) = nullptr;
static int g_reg_hits = 0;
static void RegHook(int, uint32_t pc) {
  if (!g_get_regs || g_reg_hits >= 40) return;
  ++g_reg_hits;
  uint32_t r[32];
  g_get_regs(2, r);
  printf("pc %08x frame %u tag %08x:", pc, Mpe2(0x20100188) >> 16, Mpe2(0x201000BC));
  for (int i = 0; i < 32; ++i) printf("%s r%d=%08x", i % 8 ? "" : "\n ", i, r[i]);
  printf("\n");
}

// ---- --mpe3: the controller's (MPE3, the PE's C code) inputs and outputs, for the native controller / analysis.
// VLMTick calls the controller ($805D94D8: analysis $805D910E, then the effect's parameter program on its
// descriptor, in place in the bank) once per frame. m<pe_frame>.m3 (pe_frame = [$80630238] at entry, i.e. the frame
// before the one this job sends), little-endian header:
//   'V2M3' version=1 pe_frame effect desc_offset nrec clockA clockB r0 r1 r2 (the controller's arguments)
// then twice (at entry, at return $805D8C96) the machine's big-endian bytes: PE data $80630220..$806302D0 (0xB0) |
// audio buffer $806302D0 (0x800) | VLM bss $80665560 (0x1A0) | the descriptor nrec*64.
// clockA / clockB: what the clock returned to the two beat channels ($805D8E6E's call; hook at its return $805D8EA2).
constexpr uint32_t kM3Data = 0x80630220, kM3DataN = 0xB0, kM3Bss = 0x80665560, kM3BssN = 0x1A0;
static fs::path g_m3_dir;
static std::vector<uint8_t> g_m3_in;
static uint32_t g_m3_hdr[12];
static int g_m3_clocks = 0;
static void M3Blocks(std::vector<uint8_t>& out, uint32_t desc, uint32_t nrec) {
  auto block = [&](uint32_t a, size_t n) {
    const uint8_t* q = Ptr(a, n);
    if (q) out.insert(out.end(), q, q + n);
    else out.insert(out.end(), n, 0);
  };
  block(kM3Data, kM3DataN);
  block(0x806302D0, 0x800);
  block(kM3Bss, kM3BssN);
  block(0x80637EA0 + desc, nrec * 64);
}
static void M3Entry(int, uint32_t) {
  uint32_t r[32] = {};
  if (g_get_regs) g_get_regs(3, r);
  const uint32_t bank = 0x80637EA0, eff = Rd(0x80630228), et = Rd(bank + 0x14), desc = Rd(bank + et + eff * 16);
  uint32_t nrec = 0;
  while (nrec < 32 && Rd(bank + desc + nrec * 64 + 60) != 0x800000FF) ++nrec;
  const uint32_t h[12] = {0x334D3256, 1, Rd(0x80630238), eff, desc, nrec, 0, 0, r[0], r[1], r[2], 0};
  memcpy(g_m3_hdr, h, sizeof h);
  g_m3_clocks = 0;
  g_m3_in.clear();
  M3Blocks(g_m3_in, desc, nrec);
}
static void M3Clock(int, uint32_t) {
  uint32_t r[32] = {};
  if (g_get_regs) g_get_regs(3, r);
  if (g_m3_clocks < 2) g_m3_hdr[6 + g_m3_clocks] = r[0];
  ++g_m3_clocks;
}
static void M3Exit(int, uint32_t) {
  if (g_m3_in.empty()) return;
  std::vector<uint8_t> out;
  M3Blocks(out, g_m3_hdr[4], g_m3_hdr[5]);
  char name[32];
  snprintf(name, sizeof name, "m%05u.m3", g_m3_hdr[2]);
  if (FILE* fp = _wfopen((g_m3_dir / name).c_str(), L"wb")) {
    fwrite(g_m3_hdr, 4, 11, fp);
    fwrite(g_m3_in.data(), 1, g_m3_in.size(), fp);
    fwrite(out.data(), 1, out.size(), fp);
    fclose(fp);
  }
  g_m3_in.clear();
}

// ---- --vbeat: VLMBeat ($805D84DC: beat detectors, AGC, auto change), once per call, all into vbeat.bin. Each
// record, little-endian: 'V2VB' args[3] (level A, level B, total) nclocks clocks[16] (what the PE clock returned,
// in order: hooks at the return of each clock call in VLMBeat and its effect picker), then the PE data block
// ($80630220, 0xB0) + VLM bss ($80665560, 0x1A0) at entry and as VLMBeat left them (taken at the next hook - the
// controller's entry or VLMBeat's next call - since its exit has no block start of its own).
static FILE* g_vb = nullptr;
static FILE* g_vb_win = nullptr;  // window.bin: per VLMBeat call, the runner's histW lp1 lp2 bassPlay, window 0x400
static uint32_t g_vb_written = 0;
static uint32_t g_hist_w = 0, g_lp1 = 0, g_lp2 = 0, g_bass_play = 0;  // the runner's feed state (its symbols)
static bool g_vb_open = false;
static uint32_t g_vb_hdr[21];
static std::vector<uint8_t> g_vb_in;
static void VbState(std::vector<uint8_t>& out) {
  out.clear();
  for (auto [a, n] : {std::pair<uint32_t, size_t>{kM3Data, kM3DataN}, {kM3Bss, kM3BssN}}) {
    const uint8_t* q = Ptr(a, n);
    if (q) out.insert(out.end(), q, q + n);
    else out.insert(out.end(), n, 0);
  }
}
static void VbFlush() {
  if (!g_vb_open || !g_vb) return;
  std::vector<uint8_t> out;
  VbState(out);
  fwrite(g_vb_hdr, 4, 21, g_vb);
  fwrite(g_vb_in.data(), 1, g_vb_in.size(), g_vb);
  fwrite(out.data(), 1, out.size(), g_vb);
  g_vb_open = false;
}
static void VbEntry(int, uint32_t) {
  VbFlush();
  uint32_t r[32] = {};
  if (g_get_regs) g_get_regs(3, r);
  memset(g_vb_hdr, 0, sizeof g_vb_hdr);
  g_vb_hdr[0] = 0x42563256;
  g_vb_hdr[1] = r[0]; g_vb_hdr[2] = r[1]; g_vb_hdr[3] = r[2];
  VbState(g_vb_in);
  g_vb_open = true;
  if (g_vb_win) {  // the window the runner just filled for this field (env +0x18), and the frames written so far
    const uint32_t win = Rd(Rd(kEnvPtr) + 0x18);
    const uint8_t* q = Ptr(win, 0x400);
    std::vector<uint8_t> z(0x400, 0);
    const uint32_t st[4] = {g_hist_w ? Rd(g_hist_w) : g_vb_written, g_lp1 ? Rd(g_lp1) : 0, g_lp2 ? Rd(g_lp2) : 0,
                            g_bass_play ? Rd(g_bass_play) : 0};
    fwrite(st, 4, 4, g_vb_win);
    fwrite(q ? q : z.data(), 1, 0x400, g_vb_win);
  }
}
static void VbClock(int, uint32_t) {
  if (!g_vb_open) return;
  uint32_t r[32] = {};
  if (g_get_regs) g_get_regs(3, r);
  if (g_vb_hdr[4] < 16) g_vb_hdr[5 + g_vb_hdr[4]] = r[0];
  ++g_vb_hdr[4];
}
static void VbAtTick(int, uint32_t) { VbFlush(); }

// ---- pictures
static void YccToRgb(uint8_t Y, uint8_t Cr, uint8_t Cb, uint8_t rgb[3]) {
  auto cl = [](double v) { return v < 0 ? 0.0 : v > 1 ? 1.0 : v; };
  const double y = cl((Y - 16) / 219.0), cr = cl((Cr - 16) / 224.0) - 0.5, cb = cl((Cb - 16) / 224.0) - 0.5;
  const double c[3] = {y + 1.402 * cr, y - 0.34413 * cb - 0.714136 * cr, y + 1.772 * cb};
  for (int i = 0; i < 3; ++i) rgb[i] = uint8_t(std::lround(cl(c[i]) * 255.0));
}

struct Image {
  int w = 0, h = 0;
  std::vector<uint8_t> rgb;  // top-down
};

static bool SaveBmp(const fs::path& path, const Image& im) {
  const int stride = (im.w * 3 + 3) & ~3;
  const uint32_t size = 54 + stride * im.h;
  std::vector<uint8_t> f(size, 0);
  auto u32 = [&](int o, uint32_t v) { memcpy(&f[o], &v, 4); };
  auto u16 = [&](int o, uint16_t v) { memcpy(&f[o], &v, 2); };
  f[0] = 'B'; f[1] = 'M'; u32(2, size); u32(10, 54); u32(14, 40); u32(18, im.w); u32(22, im.h);
  u16(26, 1); u16(28, 24); u32(34, stride * im.h);
  for (int y = 0; y < im.h; ++y)
    for (int x = 0; x < im.w; ++x) {
      const uint8_t* s = &im.rgb[(y * im.w + x) * 3];
      uint8_t* d = &f[54 + (im.h - 1 - y) * stride + x * 3];
      d[0] = s[2]; d[1] = s[1]; d[2] = s[0];
    }
  FILE* fp = _wfopen(path.c_str(), L"wb");
  if (!fp) return false;
  fwrite(f.data(), 1, f.size(), fp);
  fclose(fp);
  return true;
}

// ---- options
struct Press { int field, len; uint16_t mask; };
struct Opts {
  fs::path cof, out, music, core;
  int effect = -1, every = 1, width = 176;
  // 400000 rounds a field: VLM-2 finishes a frame every 3 fields (20 fps, its pace on the N501); the core's
  // default (200000, for Tempest 3000) gave every 4.
  double seconds = 10, warm = 2.5, rounds = 400000;
  bool survey = false, raw = false, state = false, records = false, mpe3 = false, vbeat = false;
  uint32_t reghook = 0;
  int stick_x = 0, stick_y = 0, post_every = 0;  // tests: the analog stick (parameters 1 / 2), beat posts
  bool stick = false;
  int survey_a = 0, survey_b = -1;
  std::vector<Press> presses;
};

static uint16_t ButtonMask(const std::string& n) {
  static const struct { const char* n; int id; } k[] = {
      {"a", J_A}, {"b", J_B}, {"start", J_START}, {"nuon", J_SELECT}, {"l", J_L}, {"r", J_R}, {"up", J_UP},
      {"down", J_DOWN}, {"left", J_LEFT}, {"right", J_RIGHT}, {"cup", J_X}, {"cleft", J_Y}, {"cdown", J_L2},
      {"cright", J_R2}};
  for (auto& e : k) if (n == e.n) return uint16_t(1u << e.id);
  return 0;
}

static bool Arg(const char* a, const char* name, std::string& v) {
  const size_t n = strlen(name);
  if (strncmp(a, name, n) != 0) return false;
  if (a[n] == '=') { v = a + n + 1; return true; }
  if (a[n] == 0) { v.clear(); return true; }
  return false;
}

// ---- the run
struct Rec {
  Opts o;
  int field = 0;
  // audio
  std::vector<int16_t> pcm;  // 48 kHz stereo
  size_t pcm_pos = 0;
  bool live = false;
  uint32_t ring_frames = 0, written = 0;
  // frames
  uint32_t last_index = 0xFFFFFFFF;
  int frames = 0;
  Image last;
  bool have_last = false;
  int last_effect = -1;
  FILE* csv = nullptr;
  uint32_t auto_hold_addr = 0;
  void (*run)() = nullptr;

  void Mailbox() {
    const uint32_t magic = Rd(kMailbox);
    if (!live && magic == kMagic) {
      ring_frames = Rd(kMailbox + 8);
      if (ring_frames < 256 || ring_frames > 65536 || (ring_frames & (ring_frames - 1))) {
        Wr(kMailbox + 0x14, 2);
        fprintf(stderr, "vlm2rec: mailbox asks for a ring of %u frames: refused\n", ring_frames);
        return;
      }
      written = 0;
      Wr(kMailbox + 0x0C, 0); Wr(kMailbox + 0x10, kRate); Wr(kMailbox + 0x18, 1); Wr(kMailbox + 0x1C, 1);
      Wr(kMailbox + 0x14, 1);
      live = true;
      if (g_verbose) fprintf(stderr, "vlm2rec: live audio on (ring %u frames) at field %d\n", ring_frames, field);
    } else if (live && magic != kMagic) {
      live = false;
    }
    if (!live) return;
    for (int i = 0; i < kPerField; ++i) {
      int16_t l = 0, r = 0;
      if (!pcm.empty()) {
        l = pcm[pcm_pos]; r = pcm[pcm_pos + 1];
        pcm_pos += 2;
        if (pcm_pos >= pcm.size()) pcm_pos = 0;
      }
      uint8_t* p = Ptr(kMailbox + 0x40 + (written % ring_frames) * 4, 4);
      if (p) { p[0] = uint8_t(uint16_t(l) >> 8); p[1] = uint8_t(l); p[2] = uint8_t(uint16_t(r) >> 8); p[3] = uint8_t(r); }
      ++written;
    }
    Wr(kMailbox + 0x0C, written);
    g_vb_written = written;
  }

  // A finished frame since the last field? Reads it into `last`.
  bool Frame() {
    const uint32_t env = Rd(kEnvPtr);
    if (!env || !Rd(kRunning)) return false;
    const uint32_t idx = Rd(kShowIndex);
    if (idx == last_index) return false;
    const bool first = last_index == 0xFFFFFFFF;
    last_index = idx;
    if (first) return false;  // the index's start value, not a finished frame
    const uint32_t base = Rd(env), size = Rd(env + 4), count = Rd(env + 8);
    if (!count || count > 8) return false;
    const uint32_t fb = base + size * ((idx + count - 1) % count);
    const uint8_t* px = Ptr(fb, 360 * 120 * 4);
    if (!px) return false;
    last.w = o.width; last.h = 120;
    last.rgb.resize(size_t(last.w) * last.h * 3);
    for (int y = 0; y < last.h; ++y)
      for (int x = 0; x < last.w; ++x) {
        const uint8_t* s = px + (y * 360 + x) * 4;
        YccToRgb(s[0], s[1], s[2], &last.rgb[(y * last.w + x) * 3]);
      }
    last_fb = fb;
    have_last = true;
    ++frames;
    return true;
  }
  uint32_t last_fb = 0;  // the buffer `last` came from (SaveRaw)

  // --state: everything the renderer works from, right after the VLMTick that returned frame N-1 and sent frame N's
  // job (so state N-1 + its framebuffers -> the finished frame in state N). Little-endian header, then the machine's
  // big-endian bytes as they are:
  //   'V2ST' version=1 field pe_frame effect fbBase fbSize fbCount fbFinished nrec packet[4]
  //   bank header 0x80 | audio buffer 0x800 ($806302D0) | descriptor nrec*64 (in place in the bank) |
  //   MPE2 DTRAM $20100000..+0x1000 | the fbCount framebuffers, 360x240x4 each | (version 2) the window, 0x400
  void SaveState(const fs::path& p) {
    const uint32_t env = Rd(kEnvPtr), base = Rd(env), size = Rd(env + 4), count = Rd(env + 8);
    const uint32_t eff = Rd(kCurEffect), et = Rd(kBank + 0x14), desc = Rd(kBank + et + eff * 16);
    uint32_t nrec = 0;
    while (nrec < 32 && Rd(kBank + desc + nrec * 64 + 60) != 0x800000FF) ++nrec;
    FILE* fp = _wfopen(p.c_str(), L"wb");
    if (!fp) return;
    const uint32_t hdr[14] = {0x54533256, 2, uint32_t(field), Rd(kPeFrame), eff, base, size, count, last_fb, nrec,
                              Rd(kPacket), Rd(kPacket + 4), Rd(kPacket + 8), Rd(kPacket + 12)};
    fwrite(hdr, 4, 14, fp);
    auto block = [&](uint32_t a, size_t n) {
      const uint8_t* q = Ptr(a, n);
      std::vector<uint8_t> z;
      if (!q) { z.assign(n, 0); q = z.data(); }
      fwrite(q, 1, n, fp);
    };
    block(kBank, 0x80);
    block(kAudio, 0x800);
    block(kBank + desc, nrec * 64);
    std::vector<uint8_t> dt(0x1000, 0);
    if (g_mpe2) memcpy(dt.data(), g_mpe2 + 0x100000, dt.size());
    fwrite(dt.data(), 1, dt.size(), fp);
    for (uint32_t i = 0; i < count && i < 8; ++i) block(base + i * size, 360 * 240 * 4);
    block(Rd(env + 0x18), 0x400);  // version 2: the sample window as it is now (env +0x18)
    fclose(fp);
  }

  void SaveRaw(const fs::path& p) {
    const uint8_t* px = Ptr(last_fb, 360 * 120 * 4);
    if (!px) return;
    FILE* fp = _wfopen(p.c_str(), L"wb");
    if (!fp) return;
    for (int y = 0; y < 120; ++y) fwrite(px + y * 360 * 4, 1, size_t(o.width) * 4, fp);
    fclose(fp);
  }

  // One field: scheduled presses, the core, the mailbox. Returns true when a frame finished.
  uint16_t held = 0;
  bool Step() {
    uint16_t b = held;
    for (auto& p : o.presses)
      if (field >= p.field && field < p.field + p.len) b |= p.mask;
    g_buttons = b;
    if (g_verbose && (field < 3 || field % 600 == 0)) fprintf(stderr, "vlm2rec: field %d\n", field);
    if (o.stick) { Wr(kParams + 4, uint32_t(o.stick_x)); Wr(kParams + 8, uint32_t(o.stick_y)); }
    if (o.post_every && field % o.post_every == 0) Wr(kParams + 12, Rd(kParams + 12) | 3);  // as VLMBeat posts
    run();
    Mailbox();
    ++field;
    const bool f = Frame();
    if (f && csv) {
      fprintf(csv, "%d,%d,%u,%u,%u,%u,%u\n", frames, field, Rd(kPeFrame), Rd(kCurEffect), Rd(kParams),
              Rd(kParams + 12), Rd(kParams + 20));
    }
    return f;
  }

  bool Fields(int n) { for (int i = 0; i < n; ++i) Step(); return true; }

  void Tap(uint16_t mask) {
    held = mask; Fields(2);
    held = 0; Fields(4);
  }

  bool Hold() {
    for (int tries = 0; tries < 3; ++tries) {
      Tap(ButtonMask("nuon"));
      if (!auto_hold_addr) return true;  // can't check
      if (Rd(auto_hold_addr)) return true;
    }
    fprintf(stderr, "vlm2rec: the runner's hold didn't come on\n");
    return false;
  }

  bool GoTo(int e) {
    const int n = int(Rd(kNumEffects));
    if (n <= 0 || e < 0 || e >= n) { fprintf(stderr, "vlm2rec: no effect %d (%d effects)\n", e, n); return false; }
    for (int guard = 0; guard < 2 * n; ++guard) {
      const int c = int(Rd(kCurEffect));
      if (c == e) return true;
      const int fwd = (e - c + n) % n;
      Tap(ButtonMask(fwd <= n - fwd ? "a" : "b"));
    }
    fprintf(stderr, "vlm2rec: couldn't reach effect %d (at %u)\n", e, Rd(kCurEffect));
    return false;
  }
};

static uint32_t CofSymbol(const fs::path& cof, const char* name) {
  FILE* fp = _wfopen(cof.c_str(), L"rb");
  if (!fp) return 0;
  std::vector<uint8_t> b;
  fseek(fp, 0, SEEK_END); b.resize(size_t(ftell(fp))); fseek(fp, 0, SEEK_SET);
  fread(b.data(), 1, b.size(), fp); fclose(fp);
  auto be32 = [&](size_t o) { return uint32_t(b[o]) << 24 | uint32_t(b[o + 1]) << 16 | uint32_t(b[o + 2]) << 8 | b[o + 3]; };
  if (b.size() < 20) return 0;
  const uint32_t symptr = be32(8), nsym = be32(12);
  const size_t strtab = size_t(symptr) + size_t(nsym) * 18;
  if (strtab > b.size()) return 0;
  for (uint32_t i = 0; i < nsym; ++i) {
    const size_t e = symptr + size_t(i) * 18;
    std::string n;
    if (be32(e) == 0) {
      const size_t s = strtab + be32(e + 4);
      while (s + n.size() < b.size() && b[s + n.size()]) n += char(b[s + n.size()]);
    } else {
      for (int k = 0; k < 8 && b[e + k]; ++k) n += char(b[e + k]);
    }
    if (n == name) return be32(e + 8);
    i += b[e + 17];
  }
  return 0;
}

static bool LoadMusic(const fs::path& p, std::vector<int16_t>& pcm) {
  ma_decoder_config cfg = ma_decoder_config_init(ma_format_s16, 2, kRate);
  ma_decoder dec;
  if (ma_decoder_init_file_w(p.c_str(), &cfg, &dec) != MA_SUCCESS) return false;
  int16_t buf[4096 * 2];
  for (;;) {
    ma_uint64 got = 0;
    ma_decoder_read_pcm_frames(&dec, buf, 4096, &got);
    if (!got) break;
    pcm.insert(pcm.end(), buf, buf + got * 2);
  }
  ma_decoder_uninit(&dec);
  return !pcm.empty();
}

static void Sheet(const fs::path& out, const std::vector<std::pair<int, Image>>& shots, int first, int last) {
  // 10 x 5 per sheet, a 2-pixel gap
  const int cols = 10, rows = 5, gap = 2;
  for (int s = first; s <= last; s += cols * rows) {
    std::vector<const Image*> cell(cols * rows, nullptr);
    int tw = 176, th = 120;
    for (auto& [e, im] : shots)
      if (e >= s && e < s + cols * rows) { cell[e - s] = &im; tw = im.w; th = im.h; }
    const int used = (std::min)((last - s + 1 + cols - 1) / cols, rows);
    Image sh;
    sh.w = cols * (tw + gap) - gap; sh.h = used * (th + gap) - gap;
    sh.rgb.assign(size_t(sh.w) * sh.h * 3, 40);
    for (int k = 0; k < cols * rows; ++k) {
      if (!cell[k]) continue;
      const int ox = (k % cols) * (tw + gap), oy = (k / cols) * (th + gap);
      for (int y = 0; y < th; ++y)
        memcpy(&sh.rgb[((oy + y) * sh.w + ox) * 3], &cell[k]->rgb[y * tw * 3], size_t(tw) * 3);
    }
    char name[64];
    snprintf(name, sizeof name, "sheet_%03d-%03d.bmp", s, (std::min)(s + cols * rows - 1, last));
    SaveBmp(out / name, sh);
  }
}

static LONG CALLBACK Crash(EXCEPTION_POINTERS* e) {
  const DWORD code = e->ExceptionRecord->ExceptionCode;
  if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION) return EXCEPTION_CONTINUE_SEARCH;
  void* at = e->ExceptionRecord->ExceptionAddress;
  HMODULE m = nullptr;
  char name[MAX_PATH] = "?";
  if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                         (LPCSTR)at, &m))
    GetModuleFileNameA(m, name, MAX_PATH);
  fprintf(stderr, "vlm2rec: crash %08lx at %p = %s+0x%llx (reading %p)\n", code, at, name,
          (unsigned long long)((uint8_t*)at - (uint8_t*)m), (void*)e->ExceptionRecord->ExceptionInformation[1]);
  fflush(stderr);
  TerminateProcess(GetCurrentProcess(), 3);
  return EXCEPTION_CONTINUE_SEARCH;
}

int wmain(int argc, wchar_t** wargv) {
  AddVectoredExceptionHandler(1, Crash);
  Opts o;
  for (int i = 1; i < argc; ++i) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr, nullptr);
    std::string a(size_t(n > 0 ? n - 1 : 0), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, a.data(), n, nullptr, nullptr);
    std::string v;
    auto path = [&](const std::string& s) { return fs::absolute(fs::u8path(s)); };
    if (Arg(a.c_str(), "--cof", v)) o.cof = path(v);
    else if (Arg(a.c_str(), "--out", v)) o.out = path(v);
    else if (Arg(a.c_str(), "--music", v)) o.music = path(v);
    else if (Arg(a.c_str(), "--core", v)) o.core = path(v);
    else if (Arg(a.c_str(), "--effect", v)) o.effect = atoi(v.c_str());
    else if (Arg(a.c_str(), "--seconds", v)) o.seconds = atof(v.c_str());
    else if (Arg(a.c_str(), "--every", v)) o.every = (std::max)(1, atoi(v.c_str()));
    else if (Arg(a.c_str(), "--width", v)) o.width = atoi(v.c_str()) == 180 ? 180 : 176;
    else if (Arg(a.c_str(), "--warm", v)) o.warm = atof(v.c_str());
    else if (Arg(a.c_str(), "--rounds", v)) o.rounds = atof(v.c_str());
    else if (Arg(a.c_str(), "--raw", v)) o.raw = true;
    else if (Arg(a.c_str(), "--state", v)) o.state = true;
    else if (Arg(a.c_str(), "--records", v)) o.records = o.state = true;
    else if (Arg(a.c_str(), "--mpe3", v)) o.mpe3 = true;
    else if (Arg(a.c_str(), "--vbeat", v)) o.vbeat = true;
    else if (Arg(a.c_str(), "--stick", v)) o.stick = sscanf(v.c_str(), "%d,%d", &o.stick_x, &o.stick_y) == 2;
    else if (Arg(a.c_str(), "--post", v)) o.post_every = atoi(v.c_str());
    else if (Arg(a.c_str(), "--reghook", v)) o.reghook = uint32_t(strtoul(v.c_str(), nullptr, 16));
    else if (Arg(a.c_str(), "--verbose", v)) g_verbose = true;
    else if (Arg(a.c_str(), "--survey", v)) {
      o.survey = true;
      if (!v.empty() && sscanf(v.c_str(), "%d-%d", &o.survey_a, &o.survey_b) == 1) o.survey_b = o.survey_a;
    } else if (Arg(a.c_str(), "--press", v)) {
      int f = 0, len = 2;
      char name[32] = {};
      if (sscanf(v.c_str(), "%d:%31[a-z]:%d", &f, name, &len) >= 2 && ButtonMask(name))
        o.presses.push_back({f, len, ButtonMask(name)});
      else { fprintf(stderr, "vlm2rec: bad --press=%s\n", v.c_str()); return 2; }
    } else { fprintf(stderr, "vlm2rec: unknown option %s (see tools/vlm2rec.cpp)\n", a.c_str()); return 2; }
  }
  if (o.cof.empty() || o.out.empty()) {
    fprintf(stderr, "usage: vlm2rec --cof=<vlm2run.cof> --out=<dir> [--music=<file>] [--effect=E] [--seconds=S] "
                    "[--every=N] [--survey[=A-B]] [--warm=S] [--raw] [--width=176|180] [--press=F:btn[:len]] "
                    "[--core=<dll>] [--verbose]\n");
    return 2;
  }
  if (o.core.empty()) {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    o.core = fs::path(exe).parent_path().parent_path() / "build_nuance" / "nuance_libretro.dll";
  }
  if (!fs::exists(o.cof)) { fprintf(stderr, "vlm2rec: no %s\n", U8(o.cof).c_str()); return 1; }
  if (!fs::exists(o.core)) { fprintf(stderr, "vlm2rec: no core %s (tools\\build_nuance.bat)\n", U8(o.core).c_str()); return 1; }
  fs::create_directories(o.out);

  Rec r;
  r.o = o;
  if (!o.music.empty()) {
    if (!LoadMusic(o.music, r.pcm)) { fprintf(stderr, "vlm2rec: can't decode %s\n", U8(o.music).c_str()); return 1; }
    printf("music: %s, %.1f s\n", U8(o.music.filename()).c_str(), r.pcm.size() / 2.0 / kRate);
  }
  r.auto_hold_addr = CofSymbol(o.cof.parent_path() / "vlm2app.cof", "_autoHold");
  g_hist_w = CofSymbol(o.cof.parent_path() / "vlm2app.cof", "_histW");
  g_lp1 = CofSymbol(o.cof.parent_path() / "vlm2app.cof", "_lp1");
  g_lp2 = CofSymbol(o.cof.parent_path() / "vlm2app.cof", "_lp2");
  g_bass_play = CofSymbol(o.cof.parent_path() / "vlm2app.cof", "_bassPlay");

  g_sysdir = U8(o.core.parent_path());
  HMODULE dll = LoadLibraryW(o.core.c_str());
  if (!dll) { fprintf(stderr, "vlm2rec: can't load the core (%lu)\n", GetLastError()); return 1; }
  auto sym = [&](const char* n) { return (void*)GetProcAddress(dll, n); };
  ((void (*)(env_t))sym("retro_set_environment"))(Env);
  ((void (*)(video_t))sym("retro_set_video_refresh"))(Video);
  ((void (*)(audio1_t))sym("retro_set_audio_sample"))(Audio1);
  ((void (*)(audiob_t))sym("retro_set_audio_sample_batch"))(AudioB);
  ((void (*)(poll_t))sym("retro_set_input_poll"))(Poll);
  ((void (*)(state_t))sym("retro_set_input_state"))(State);
  auto set_timing = (void (*)(int, double))sym("nuance_set_timing");
  auto get_mem = (uint8_t * (*)(int, size_t*)) sym("nuance_get_memory");
  r.run = (void (*)())sym("retro_run");
  if (!set_timing || !get_mem || !r.run) { fprintf(stderr, "vlm2rec: not the Lightsynth / Tempest Nuance core\n"); return 1; }
  ((void (*)())sym("retro_init"))();
  set_timing(1, o.rounds);  // emulated time: fixed work per field (--rounds, else the core's), no PC clock
  const std::string cof8 = U8(o.cof);
  retro_game_info gi{cof8.c_str(), nullptr, 0, nullptr};
  if (!((bool (*)(const retro_game_info*))sym("retro_load_game"))(&gi)) { fprintf(stderr, "vlm2rec: load failed\n"); return 1; }
  g_sys = get_mem(0, &g_sys_size);
  g_main = get_mem(1, &g_main_size);
  {
    size_t n = 0;
    g_mpe2 = get_mem(4, &n);
    if (n < 0x101000) g_mpe2 = nullptr;
  }
  {
    char ver[24] = {};
    if (const uint8_t* p = Ptr(kPeVersion, 20)) memcpy(ver, p, 20);
    if (strncmp(ver, "PE version 1.3.51", 17) != 0) {
      fprintf(stderr, "vlm2rec: %s is not the runner with PE 1.3.51 (found \"%s\")\n", cof8.c_str(), ver);
      return 1;
    }
  }
  r.csv = _wfopen((o.out / "frames.csv").c_str(), L"w");
  if (r.csv) fprintf(r.csv, "frame,field,pe_frame,effect,gain,beat_post,beat_detect\n");

  // Start: until VLM-2 runs and has shown a few frames (the runner starts on effect 26), then hold.
  int guard = 0;
  while (r.frames < 3 && guard++ < 60 * 30) r.Step();
  if (r.frames < 3) { fprintf(stderr, "vlm2rec: no VLM-2 frames after 30 s (running=%u)\n", Rd(kRunning)); return 1; }
  printf("VLM-2 running at field %d: %u effects, live audio %s\n", r.field, Rd(kNumEffects), r.live ? "on" : "OFF");
  if (!r.live) fprintf(stderr, "vlm2rec: the runner didn't ask for live audio (stock build?)\n");
  r.Hold();

  int saved = 0;
  if (o.survey) {
    const int n = int(Rd(kNumEffects));
    const int a = (std::max)(0, o.survey_a), b = o.survey_b < 0 ? n - 1 : (std::min)(o.survey_b, n - 1);
    std::vector<std::pair<int, Image>> shots;
    for (int e = a; e <= b; ++e) {
      if (!r.GoTo(e)) return 1;
      r.Fields(int(o.warm * 60));
      int g = 0;
      while (!r.Step() && g++ < 300) {}
      char name[32];
      snprintf(name, sizeof name, "e%03d.bmp", e);
      SaveBmp(o.out / name, r.last);
      if (o.raw) { snprintf(name, sizeof name, "e%03d.ycc", e); r.SaveRaw(o.out / name); }
      shots.emplace_back(e, r.last);
      ++saved;
      if (e % 10 == 9 || e == b) printf("  effect %d done (field %d)\n", e, r.field);
      fflush(stdout);
    }
    Sheet(o.out, shots, a, b);
  } else {
    if (o.effect >= 0 && !r.GoTo(o.effect)) return 1;
    const int start = r.field, end = start + int(o.seconds * 60);
    int k = 0;
    if (o.records || o.reghook || o.mpe3 || o.vbeat) {
      auto hook = (void (*)(int, uint32_t, void (*)(int, uint32_t)))GetProcAddress(dll, "nuance_add_pc_hook");
      g_get_regs = (void (*)(int, uint32_t*))GetProcAddress(dll, "nuance_get_regs");
      if (!hook || !g_get_regs) {
        fprintf(stderr, "vlm2rec: --records / --reghook / --mpe3 need a core with nuance_add_pc_hook\n");
        return 1;
      }
      g_rec_dir = g_m3_dir = o.out;
      if (o.reghook) hook(2, o.reghook, RegHook);
      else if (o.records) hook(2, 0x2030014E, RecordHook);
      if (o.mpe3) {
        hook(3, 0x805D94D8, M3Entry);
        hook(3, 0x805D8EA2, M3Clock);
        hook(3, 0x805D8C96, M3Exit);
      }
      if (o.vbeat) {
        g_vb = _wfopen((o.out / "vbeat.bin").c_str(), L"wb");
        g_vb_win = _wfopen((o.out / "window.bin").c_str(), L"wb");
        hook(3, 0x805D84DC, VbEntry);
        hook(3, 0x805D94D8, VbAtTick);
        for (uint32_t a : {0x805D85E0u, 0x805D862Cu, 0x805D8644u, 0x805D8684u, 0x805D881Au, 0x805D88A4u, 0x805D8478u,
                           0x805D84A8u, 0x805D8904u, 0x805D8930u, 0x805D896Au})
          hook(3, a, VbClock);
      }
    }
    while (r.field < end) {
      if (!r.Step()) continue;
      char name[48];
      if (o.state) {  // every frame (pairs of consecutive ones are the renderer's tests), named by the PE's number
        snprintf(name, sizeof name, "s%05u.vst", Rd(kPeFrame));
        r.SaveState(o.out / name);
      }
      if (k++ % o.every) continue;
      snprintf(name, sizeof name, "f%06d_e%03u.bmp", r.field, Rd(kCurEffect));
      SaveBmp(o.out / name, r.last);
      if (o.raw) { snprintf(name, sizeof name, "f%06d_e%03u.ycc", r.field, Rd(kCurEffect)); r.SaveRaw(o.out / name); }
      ++saved;
    }
  }
  printf("saved %d frames to %s (%d VLM-2 frames in %d fields)\n", saved, U8(o.out).c_str(), r.frames, r.field);
  if (r.csv) fclose(r.csv);
  if (g_vb) fclose(g_vb);
  if (g_vb_win) fclose(g_vb_win);
  fflush(stdout);
  fflush(stderr);
  TerminateProcess(GetCurrentProcess(), 0);  // the core's worker threads
  return 0;
}
