// VLM_BLITCHECK=1 (vlm.exe, tests): an experiment towards a native VLM. Every blit of the shape VLM's feedback
// module (beta) sends - A1 the source (fractional increments or plain pixels), A2 the 16bpp destination, LFU =
// source, optional source shading, optional A1 clip - is run again on a copy of the memory as it was before, by our
// own model of that one shape, and compared with what Virtual Jaguar's accurate blitter wrote.
// The model: per pixel, read A1 (16bpp, address base + (y * width + x) * 2), with SRCSHADE add IINC's integer byte to
// the intensity byte, saturating (0 / 255), write A2 unless A1 is outside A1_CLIP (unsigned compare, so negative is
// outside); then A1 += A1_INC.A1_FINC (fraction carries), A2.x += 1; after each line A1 += A1_STEP.A1_FSTEP, A2 +=
// A2_STEP. (Tempest 2000's scale / rotate - the same recipe as VLM's beta - was checked this way against BigPEmu
// by the T2K native project; this checks it against our core on VLM's own blits.)
#include "vlm_blitcheck.h"
#include "vlm_beta.h"
#include "vlm_params.h"
#include "vlm_audio.h"
#include "vlm_alpha.h"
#include "vlm_frame.h"
#include "vlm_blit.h"
#include "vlm_fft.h"
#include "vlm_machine.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

extern "C" void (*vjHostBlit)(uint32_t cmd, uint32_t who);
extern "C" void (*vjHostBlitDone)(uint32_t cmd, uint32_t who);
extern "C" const uint8_t* vjBlitterRam(void);
extern "C" uint8_t* jaguarMainRAM;
extern "C" size_t BlitterStateSave(uint8_t* buf);
extern "C" size_t BlitterStateLoad(const uint8_t* buf);
extern "C" void BlitterMidsummer2(void);
extern "C" uint8_t GPUReadByte(uint32_t offset, uint32_t who);
extern "C" uint32_t GPUGetPC(void);
extern "C" uint32_t GPUGetReg(int n);
extern "C" void (*vjHostGpuHook)(uint32_t pc);
extern "C" uint32_t vjHostGpuHookPc[8];
extern "C" uint8_t DSPReadByte(uint32_t offset, uint32_t who);
extern "C" uint32_t gpu_reg_bank_0[32];
extern "C" uint32_t gpu_reg_bank_1[32];

extern "C" int (*vjHostLineIn)(int16_t* left, int16_t* right);
extern "C" void (*vjHostDspHook)(uint32_t pc);
extern "C" uint32_t vjHostDspHookPc[2];

namespace vlm_blitcheck {
namespace {

constexpr uint32_t kRam = 0x200000;

// "fftcheck": the DSP's FFT (vlm_fft) - each run's 256 samples (at its start, $F1BA60) through our Transform,
// compared with what the DSP wrote by its end ($F1BC30); and where in the music the samples came from (every pair
// the line-in handed the DSP, as mono): every 7th pair, the gap between runs in kept samples.
struct FftCheck {
  int (*orig)(int16_t*, int16_t*) = nullptr;
  std::vector<uint32_t> mono;   // pairs from base on
  uint64_t base = 0;
  int64_t prev_last = -1;       // the pair index of the last run's last sample
  uint32_t samples[vlm_fft::kSamples], want[vlm_fft::kBins];
  bool armed = false;
  uint64_t runs = 0, exact = 0, found = 0;
  std::map<int64_t, uint64_t> gaps, lags;
} g_fft;

uint32_t D32(uint32_t a) {
  return uint32_t(DSPReadByte(a, 0)) << 24 | uint32_t(DSPReadByte(a + 1, 0)) << 16 |
         uint32_t(DSPReadByte(a + 2, 0)) << 8 | DSPReadByte(a + 3, 0);
}

int FftLineIn(int16_t* l, int16_t* r) {
  int ok = g_fft.orig ? g_fft.orig(l, r) : 0;
  g_fft.mono.push_back(ok ? uint32_t(vlm_fft::Mono(*l, *r)) : 0u);
  if (g_fft.mono.size() > (1u << 18)) {
    const size_t cut = g_fft.mono.size() - (1u << 16);
    g_fft.mono.erase(g_fft.mono.begin(), g_fft.mono.begin() + cut);
    g_fft.base += cut;
  }
  return ok;
}

void FftHook(uint32_t pc) {
  using namespace vlm_fft;
  if (pc == 0xF1BA60) {
    for (int i = 0; i < kSamples; i++) g_fft.samples[i] = D32(0xF1B630 + 4 * i);
    Transform(g_fft.samples, g_fft.want);
    g_fft.armed = true;
    // Where the samples came from: the last one within the last 64 pairs, the rest every 7th before it.
    const int64_t n = int64_t(g_fft.mono.size());
    for (int64_t e = n - 1; e >= n - 64 && e >= 7 * 255; --e) {
      bool same = true;
      for (int k = 0; k < kSamples && same; k++) same = g_fft.mono[e - 7 * (255 - k)] == g_fft.samples[k];
      if (!same) continue;
      ++g_fft.found;
      ++g_fft.lags[n - 1 - e];
      const int64_t last = int64_t(g_fft.base) + e;
      if (g_fft.prev_last >= 0) ++g_fft.gaps[(last - 7 * 255 - g_fft.prev_last) / 7 - 1];
      g_fft.prev_last = last;
      break;
    }
  } else if (pc == 0xF1BC30 && g_fft.armed) {
    g_fft.armed = false;
    ++g_fft.runs;
    int bad = 0, first = -1;
    for (int i = 0; i < kBins; i++)
      if (D32(0xF1B030 + 4 * i) != g_fft.want[i]) {
        if (first < 0) first = i;
        ++bad;
      }
    if (!bad) ++g_fft.exact;
    else if (g_fft.runs - g_fft.exact <= 8)
      std::fprintf(stderr, "fftcheck: run %llu: %d bins differ, first %d (want %08X got %08X)\n",
                   (unsigned long long)g_fft.runs, bad, first, (unsigned)g_fft.want[first],
                   (unsigned)D32(0xF1B030 + 4 * first));
  }
}

uint32_t G32(const uint8_t* p, uint32_t o) {
  return uint32_t(p[o]) << 24 | uint32_t(p[o + 1]) << 16 | uint32_t(p[o + 2]) << 8 | p[o + 3];
}
uint16_t G16(const uint8_t* p, uint32_t o) { return uint16_t(p[o] << 8 | p[o + 1]); }
void S16(uint8_t* p, uint32_t o, uint16_t v) { p[o] = uint8_t(v >> 8), p[o + 1] = uint8_t(v); }

// VLM_BLITCHECK=probe: the blitter state before each blit (for running the core's engine again on a test pattern).
bool g_probe = false;
uint8_t g_pre_state[8192];
size_t g_pre_size = 0;

struct Tally {
  uint64_t blits = 0, exact = 0, pixels = 0, bad_bytes = 0;
};

bool g_armed = false;          // the blit just launched is one we model
bool g_gourd_armed = false;    // gamma's Gouraud span just launched (vlm_blit::kGouraudCmd)
uint8_t g_regs[0x100];
std::vector<uint8_t> g_before, g_model;
std::map<uint32_t, Tally> g_tally;   // key: command | A1 x-add mode << 30 ... (see Key)
std::map<uint32_t, uint64_t> g_skipped;
int g_logged = 0;

uint32_t Width(uint32_t flags) {
  const uint32_t w6 = (flags >> 9) & 0x3F, e = w6 >> 2, m = w6 & 3;
  return ((4 | m) << e) >> 2;
}

constexpr uint32_t kAllowed = 0x1 | 0x40 | 0x100 | 0x200 | 0x400 | 0x800 | 0x2000 | 0x01E00000 | 0x40000000;

bool Modelled(uint32_t cmd, const uint8_t* r) {
  if (cmd & ~kAllowed) return false;
  if (!(cmd & 0x1) || !(cmd & 0x800) || ((cmd >> 21) & 0xF) != 0xC) return false;   // SRCEN, DSTA2, LFU = S
  const uint32_t f1 = G32(r, 0x04), f2 = G32(r, 0x28);
  if ((f1 & 3) || ((f1 >> 3) & 7) != 4 || (f1 & 0x1C0000)) return false;          // pitch 1, 16bpp, no y-add / signs
  if ((f2 & 3) || ((f2 >> 3) & 7) != 4 || (f2 & 0x1C0000)) return false;
  const uint32_t m1 = (f1 >> 16) & 3, m2 = (f2 >> 16) & 3;
  if (!(m1 == 3 || m1 == 1 || m1 == 0) || !(m2 == 1 || m2 == 0)) return false;
  return true;
}

// beta's register maths: while beta's code is in the GPU's RAM, each blit the GPU launches is predicted by
// vlm_beta::Run from the live inputs (the fxobj r18 points at, the screen pointers) and compared register by register.
struct BetaTally {
  uint64_t checked = 0, exact = 0;
  std::map<std::string, uint64_t> fields;   // register -> times it differed
};
std::map<std::string, BetaTally> g_beta;   // by kind: fill / straight / turned
int g_beta_logged = 0;

bool BetaResident() {
  static const uint8_t a[] = {0x88, 0x72, 0x92, 0x52}, b[] = {0x98, 0x1A, 0x2F, 0x41, 0x41, 0x80};
  for (uint32_t i = 0; i < sizeof(a); ++i)
    if (GPUReadByte(0xF03000 + i, 0) != a[i]) return false;
  for (uint32_t i = 0; i < sizeof(b); ++i)
    if (GPUReadByte(0xF031AC + i, 0) != b[i]) return false;
  return true;
}

void BetaCheck(uint32_t cmd) {
  const uint8_t* r = vjBlitterRam();
  vlm_beta::Inputs in;
  const uint32_t fx = GPUGetReg(18) & 0xFFFFFF;
  if (fx + 256 > kRam) return;
  for (int i = 0; i < 64; ++i) in.fx[i] = G32(jaguarMainRAM, fx + 4 * i);
  auto gl = [](uint32_t a) {
    return uint32_t(GPUReadByte(a, 0)) << 24 | uint32_t(GPUReadByte(a + 1, 0)) << 16 |
           uint32_t(GPUReadByte(a + 2, 0)) << 8 | GPUReadByte(a + 3, 0);
  };
  in.screen_f44 = gl(0xF03F44);
  in.screen_f54 = gl(0xF03F54);
  in.read_byte = [](uint32_t a) { return jaguarMainRAM[a & (kRam - 1)]; };
  const std::vector<vlm_beta::Blit> want = vlm_beta::Run(in);
  const bool fill = cmd == 0x00010200;
  const vlm_beta::Blit* w = nullptr;
  for (auto& b : want)
    if (b.fill == fill) { w = &b; break; }
  const std::string kind = fill ? "fill" : (cmd & 0x100) ? "turned" : "straight";
  BetaTally& t = g_beta[kind];
  ++t.checked;
  std::string bad;
  auto cmp = [&](const char* name, uint32_t off, uint32_t v, uint32_t mask = 0xFFFFFFFF) {
    const uint32_t got = G32(r, off) & mask;
    if (got == (v & mask)) return;
    ++t.fields[name];
    char s[64];
    std::snprintf(s, sizeof(s), " %s %08X/%08X", name, (unsigned)(v & mask), (unsigned)got);
    bad += s;
  };
  if (!w) {
    ++t.fields["no such blit predicted"];
    bad = " (none predicted)";
  } else {
    if (w->cmd != cmd) {
      ++t.fields["cmd"];
      char s[48];
      std::snprintf(s, sizeof(s), " cmd %08X/%08X", (unsigned)w->cmd, (unsigned)cmd);
      bad += s;
    }
    cmp("count", 0x3C, w->count);
    cmp("a1_base", 0x00, w->a1_base);
    cmp("a1_flags", 0x04, w->a1_flags);
    cmp("a1_pixel", 0x0C, w->a1_pixel);
    cmp("a1_step", 0x10, w->a1_step);
    if (fill) {
      cmp("patd", 0x68, w->patd);
    } else {
      cmp("a2_base", 0x24, w->a2_base);
      cmp("a2_flags", 0x28, w->a2_flags);
      cmp("a2_pixel", 0x30, w->a2_pixel);
      cmp("a2_step", 0x34, w->a2_step);
      cmp("iinc", 0x70, w->iinc, 0xFFFFFF);
      if (cmd & 0x100) {
        cmp("a1_clip", 0x08, w->a1_clip);
        cmp("a1_fstep", 0x14, w->a1_fstep);
        cmp("a1_fpixel", 0x18, w->a1_fpixel);
        cmp("a1_inc", 0x1C, w->a1_inc);
        cmp("a1_finc", 0x20, w->a1_finc);
      }
    }
  }
  if (bad.empty()) {
    ++t.exact;
    return;
  }
  if (g_beta_logged++ < 16) {
    std::fprintf(stderr, "betacheck: %s cmd %08X: (want/got)%s; fx $%06X:", kind.c_str(), (unsigned)cmd, bad.c_str(),
                 (unsigned)fx);
    for (uint32_t o : {0x00u, 0x04u, 0x08u, 0x0Cu, 0x10u, 0x14u, 0x18u, 0x1Cu, 0x20u, 0x2Cu, 0x30u, 0x8Cu, 0xA4u, 0xE0u,
                       0xE4u})
      std::fprintf(stderr, " %02X:%08X", (unsigned)o, (unsigned)in.fx[o / 4]);
    std::fprintf(stderr, "\n");
  }
}

void Pre(uint32_t cmd, uint32_t who) {
  // (beta's four commands only: while its code is still in the GPU's RAM, omega also loads the next module with
  // other blits)
  if (who == 3 && (cmd == 0x00010200 || cmd == 0x41802F41 || cmd == 0x01800F41 || cmd == 0x41802E01) &&
      BetaResident())
    BetaCheck(cmd);
  const uint8_t* r = vjBlitterRam();
  // VLM_GPUDUMP=<file>: GPU RAM ($F03000, 4 KB), PC and both register banks at the first rotate / scale blit.
  static bool dumped = false;
  if (!dumped && cmd == 0x41802F41 && who == 3)
    if (const char* path = std::getenv("VLM_GPUDUMP")) {
      dumped = true;
      if (FILE* f = std::fopen(path, "wb")) {
        for (uint32_t a = 0; a < 0x1000; ++a) std::fputc(GPUReadByte(0xF03000 + a, 0), f);
        std::fclose(f);
      }
      std::fprintf(stderr, "gpudump: pc %06X\n", (unsigned)GPUGetPC());
      for (int b = 0; b < 2; ++b) {
        std::fprintf(stderr, "gpudump: bank %d:", b);
        for (int i = 0; i < 32; ++i) std::fprintf(stderr, " r%d=%08X", i, (unsigned)(b ? gpu_reg_bank_1 : gpu_reg_bank_0)[i]);
        std::fprintf(stderr, "\n");
      }
    }
  if (cmd == vlm_blit::kGouraudCmd) {   // gamma's spans: checked by vlm_blit's model
    g_gourd_armed = true;
    std::memcpy(g_regs, r, sizeof(g_regs));
    g_before.assign(jaguarMainRAM, jaguarMainRAM + kRam);
    return;
  }
  g_armed = Modelled(cmd, r);
  if (!g_armed) {
    ++g_skipped[cmd];
    return;
  }
  std::memcpy(g_regs, r, sizeof(g_regs));
  g_before.assign(jaguarMainRAM, jaguarMainRAM + kRam);
  if (g_probe) {
    uint8_t tmp[8192];
    g_pre_size = BlitterStateSave(tmp);
    if (g_pre_size <= sizeof(g_pre_state)) std::memcpy(g_pre_state, tmp, g_pre_size);
    else g_pre_size = 0;
  }
}

// The probe: the core's accurate engine run again from the state before, on memory where each source pixel holds
// its own coordinate (k: x or y; high byte k & 255, low byte 0x80 + (k >> 8), so the shading leaves it readable) and
// the destination rows hold 0. Then each destination pixel says which source pixel it got, or that it wasn't
// written. Everything is put back as the real blit left it.
struct ProbeLine { int first = -1, last = -1; int off_min = 1 << 30, off_max = -(1 << 30); int gaps = 0; };
std::map<std::string, uint64_t> g_probe_kinds;
int g_probe_logged = 0;

bool ProbeRun(int axis, std::vector<int>* got) {   // got: per destination pixel of the rows, source k or -1
  const uint8_t* r = g_regs;
  const uint32_t b1 = G32(r, 0x00) & 0xFFFFF8, b2 = G32(r, 0x24) & 0xFFFFF8;
  const uint32_t w1 = Width(G32(r, 0x04)), w2 = Width(G32(r, 0x28));
  const int y1 = int16_t(G16(r, 0x0C)), y2 = int16_t(G16(r, 0x30));
  const int lines = G16(r, 0x3C);
  const int ishade = int8_t(r[0x71]);
  const uint32_t s0 = b1 + uint32_t(std::max(0, y1 - 1)) * w1 * 2, s1 = b1 + uint32_t(y1 + lines + 1) * w1 * 2;
  const uint32_t d0 = b2 + uint32_t(y2) * w2 * 2, d1 = b2 + uint32_t(y2 + lines) * w2 * 2;
  if (y1 < 0 || y2 < 0 || s1 > kRam || d1 > kRam || (s0 < d1 && d0 < s1)) return false;
  std::vector<uint8_t> after(jaguarMainRAM, jaguarMainRAM + kRam);
  uint8_t post[8192];
  const size_t post_size = BlitterStateSave(post);
  std::memcpy(jaguarMainRAM, g_before.data(), kRam);
  for (uint32_t a = s0; a < s1; a += 2) {
    const uint32_t p = (a - b1) / 2, k = axis ? p / w1 : p % w1;
    S16(jaguarMainRAM, a, uint16_t((k & 0xFF) << 8 | (0x80 + (k >> 8))));
  }
  std::memset(jaguarMainRAM + d0, 0, d1 - d0);
  BlitterStateLoad(g_pre_state);
  BlitterMidsummer2();
  got->assign((d1 - d0) / 2, -1);
  for (uint32_t a = d0; a < d1; a += 2) {
    const uint16_t v = G16(jaguarMainRAM, a);
    if (v) (*got)[(a - d0) / 2] = (v >> 8) | (((v & 0xFF) - ishade - 0x80) << 8);
  }
  std::memcpy(jaguarMainRAM, after.data(), kRam);
  if (post_size <= sizeof(post)) BlitterStateLoad(post);
  return true;
}

void Probe(uint32_t cmd) {
  if (!g_pre_size) return;
  const uint8_t* r = g_regs;
  const uint32_t w2 = Width(G32(r, 0x28));
  const int x1 = int16_t(G16(r, 0x0E)), x2 = int16_t(G16(r, 0x32)), y1 = int16_t(G16(r, 0x0C));
  const int n = G16(r, 0x3E), lines = G16(r, 0x3C);
  std::vector<int> gx, gy;
  if (!ProbeRun(0, &gx) || !ProbeRun(1, &gy)) return;
  // Per line: the written span, the x offset source - destination, rows read.
  // Expected (as Run): each line starts where the last ended, rounded up to a phrase, plus the step.
  int plain = 0, e1 = x1, e2 = x2;
  const int st1 = int16_t(G16(r, 0x12)), st2 = int16_t(G16(r, 0x36));
  std::string odd;
  for (int l = 0; l < lines; ++l, e1 = ((e1 + n + 3) & ~3) + st1, e2 = ((e2 + n + 3) & ~3) + st2) {
    ProbeLine pl;
    int row_lo = 1 << 30, row_hi = -1;
    for (int x = 0; x < int(w2); ++x) {
      const int k = gx[l * w2 + x];
      if (k < 0) continue;
      if (pl.first < 0) pl.first = x;
      else if (x != pl.last + 1) ++pl.gaps;
      pl.last = x;
      pl.off_min = std::min(pl.off_min, k - x), pl.off_max = std::max(pl.off_max, k - x);
      const int ky = gy[l * w2 + x] - (y1 + l);
      row_lo = std::min(row_lo, ky), row_hi = std::max(row_hi, ky);
    }
    const bool ok = pl.first == e2 && pl.last == e2 + n - 1 && !pl.gaps && pl.off_min == e1 - e2 &&
                    pl.off_max == e1 - e2 && row_lo == 0 && row_hi == 0;
    if (ok) {
      ++plain;
      continue;
    }
    char b[160];
    std::snprintf(b, sizeof(b), " line %d: x %d..%d gaps %d off %d..%d rows %+d..%+d;", l, pl.first, pl.last, pl.gaps,
                  pl.off_min, pl.off_max, row_lo, row_hi);
    if (odd.size() < 600) odd += b;
  }
  char key[96];
  std::snprintf(key, sizeof(key), "cmd %08X x1 %%4=%d x2 %%4=%d n %%4=%d: %s", (unsigned)cmd, x1 & 3, x2 & 3, n & 3,
                plain == lines ? "every line plain" : "odd lines");
  ++g_probe_kinds[key];
  if (plain != lines && g_probe_logged++ < 8)
    std::fprintf(stderr, "blitprobe: x1 %d x2 %d n %d lines %d: %d plain;%s\n", x1, x2, n, lines, plain, odd.c_str());
}

// Our model on g_model (a copy of the memory before). False if it would touch memory outside main RAM.
bool Run(uint32_t cmd, uint64_t* pixels) {
  const uint8_t* r = g_regs;
  const uint32_t f1 = G32(r, 0x04), f2 = G32(r, 0x28);
  const uint32_t b1 = G32(r, 0x00) & 0xFFFFF8, b2 = G32(r, 0x24) & 0xFFFFF8;
  const uint32_t w1 = Width(f1), w2 = Width(f2), m1 = (f1 >> 16) & 3, m2 = (f2 >> 16) & 3;
  const uint16_t clipw = G16(r, 0x0A), cliph = G16(r, 0x08);
  uint16_t ax = G16(r, 0x0E), ay = G16(r, 0x0C), afx = G16(r, 0x1A), afy = G16(r, 0x18);
  const uint16_t ix = G16(r, 0x1E), iy = G16(r, 0x1C), ifx = G16(r, 0x22), ify = G16(r, 0x20);
  const uint16_t sx = G16(r, 0x12), sy = G16(r, 0x10), sfx = G16(r, 0x16), sfy = G16(r, 0x14);
  uint16_t bx = G16(r, 0x32), by = G16(r, 0x30);
  const uint16_t bsx = G16(r, 0x36), bsy = G16(r, 0x34);
  const uint32_t n = G16(r, 0x3E), lines = G16(r, 0x3C);
  const int8_t ishade = int8_t(r[0x71]);   // B_IINC ($F02270) integer byte
  const bool clip = cmd & 0x40, shade = cmd & 0x40000000;
  for (uint32_t l = 0; l < lines; ++l) {
    for (uint32_t i = 0; i < n; ++i) {
      const bool inhibit = clip && (ax >= clipw || ay >= cliph);
      if (!inhibit) {
        const uint32_t sa = (b1 + (uint32_t(int16_t(ay)) * w1 + uint32_t(int16_t(ax))) * 2) & 0xFFFFFF;
        const uint32_t da = (b2 + (uint32_t(int16_t(by)) * w2 + uint32_t(int16_t(bx))) * 2) & 0xFFFFFF;
        if (sa + 1 >= kRam || da + 1 >= kRam) return false;
        uint16_t v = G16(g_model.data(), sa);
        if (shade) {
          const int lo = std::max(0, std::min(255, int(v & 0xFF) + ishade));
          v = uint16_t((v & 0xFF00) | lo);
        }
        g_model[da] = uint8_t(v >> 8);
        g_model[da + 1] = uint8_t(v);
        ++*pixels;
      }
      if (m1 == 3) {
        const uint32_t fx = uint32_t(afx) + ifx, fy = uint32_t(afy) + ify;
        afx = uint16_t(fx), afy = uint16_t(fy);
        ax = uint16_t(ax + ix + (fx >> 16)), ay = uint16_t(ay + iy + (fy >> 16));
      } else {
        ax = uint16_t(ax + 1);
      }
      bx = uint16_t(bx + 1);
    }
    // Phrase mode (x-add 0): the pointer moves a phrase (4 pixels at 16bpp) at a time, so a line ends on the next
    // phrase boundary - the line after an unaligned end starts that much further right (probed on the core).
    if (m1 == 0) ax = uint16_t((ax + 3) & ~3u);
    if (m2 == 0) bx = uint16_t((bx + 3) & ~3u);
    if (cmd & 0x100) {   // UPDA1F
      const uint32_t fx = uint32_t(afx) + sfx, fy = uint32_t(afy) + sfy;
      afx = uint16_t(fx), afy = uint16_t(fy);
      ax = uint16_t(ax + (fx >> 16)), ay = uint16_t(ay + (fy >> 16));
    }
    if (cmd & 0x200) ax = uint16_t(ax + sx), ay = uint16_t(ay + sy);   // UPDA1
    if (cmd & 0x400) bx = uint16_t(bx + bsx), by = uint16_t(by + bsy);   // UPDA2
  }
  return true;
}

// gamma's Gouraud spans (vlm_blit::Gouraud) against the core.
struct VecBus : vlm_params::Bus {
  std::vector<uint8_t>& ram;
  explicit VecBus(std::vector<uint8_t>& r) : ram(r) {}
  uint8_t R8(uint32_t a) override { return (a &= 0xFFFFFF) < kRam ? ram[a] : 0; }
  void W8(uint32_t a, uint8_t v) override {
    if ((a &= 0xFFFFFF) < kRam) ram[a] = v;
  }
};
struct GourdTally { uint64_t spans = 0, exact = 0, pixels = 0; int logged = 0; std::map<std::string, uint64_t> bad; };
GourdTally g_gourd;

void GourdDone() {
  g_gourd_armed = false;
  const uint8_t* r = g_regs;
  vlm_blit::Span s;
  s.a1_base = G32(r, 0x00), s.a1_flags = G32(r, 0x04), s.a1_clip = G32(r, 0x08), s.a1_pixel = G32(r, 0x0C);
  s.count = G32(r, 0x3C), s.iinc = G32(r, 0x70);
  s.patd = uint64_t(G32(r, 0x68)) << 32 | G32(r, 0x6C), s.srcd = uint64_t(G32(r, 0x40)) << 32 | G32(r, 0x44);
  g_model = g_before;
  VecBus bus(g_model);
  vlm_blit::Gouraud(bus, s);
  ++g_gourd.spans;
  g_gourd.pixels += s.count & 0xFFFF;
  uint64_t bad = 0;
  for (uint32_t i = 0; i < kRam; ++i) bad += g_model[i] != jaguarMainRAM[i];
  const uint32_t mode = (s.a1_flags >> 16) & 3;
  if (!bad) {
    ++g_gourd.exact;
    return;
  }
  ++g_gourd.bad[mode ? "pixel mode" : "phrase mode"];
  if (g_gourd.logged++ >= 16) return;
  const uint32_t base = s.a1_base & 0xFFFFF8, y = s.a1_pixel >> 16, x0 = s.a1_pixel & 0xFFFF;
  std::fprintf(stderr, "gourdcheck: bad %s x %u y %u n %u: %llu bytes; IINC %08X PATD %016llX SRCD %016llX\n",
               mode ? "pixel" : "phrase", (unsigned)x0, (unsigned)y, (unsigned)(s.count & 0xFFFF),
               (unsigned long long)bad, (unsigned)s.iinc, (unsigned long long)s.patd, (unsigned long long)s.srcd);
  std::string got = "  core:", want = "  model:";
  for (uint32_t x = (x0 & ~3u) - 4; x < x0 + (s.count & 0xFFFF) + 4 && x < 384; ++x) {
    const uint32_t a = base + (y * 384 + x) * 2;
    char t[16];
    std::snprintf(t, sizeof(t), " %04X", G16(jaguarMainRAM, a));
    got += t;
    std::snprintf(t, sizeof(t), " %04X", G16(g_model.data(), a));
    want += t;
  }
  std::fprintf(stderr, "%s\n%s\n", got.c_str(), want.c_str());
}

void Done(uint32_t cmd, uint32_t) {
  if (g_gourd_armed && cmd == vlm_blit::kGouraudCmd) return GourdDone();
  if (!g_armed) return;
  g_armed = false;
  const uint32_t m1 = (G32(g_regs, 0x04) >> 16) & 3;
  Tally& t = g_tally[cmd ^ (m1 << 28)];
  if (g_probe && m1 != 3) Probe(cmd);
  g_model = g_before;
  uint64_t px = 0;
  if (!Run(cmd, &px)) {
    ++g_skipped[cmd ^ 0x80000000u];
    return;
  }
  ++t.blits;
  t.pixels += px;
  uint64_t bad = 0;
  uint32_t first = 0;
  for (uint32_t i = 0; i < kRam; ++i)
    if (g_model[i] != jaguarMainRAM[i]) {
      if (!bad) first = i;
      ++bad;
    }
  t.bad_bytes += bad;
  if (!bad) {
    ++t.exact;
    return;
  }
  std::fprintf(stderr, "blitcheck: bad cmd %08X A1 mode %u: %llu bytes, A1 x %u n %u\n", (unsigned)cmd,
               (unsigned)m1, (unsigned long long)bad, (unsigned)G16(g_regs, 0x0E), (unsigned)G16(g_regs, 0x3E));
  if (g_logged++ < 12) {
    std::fprintf(stderr, "blitcheck: cmd %08X A1 mode %u: %llu bytes differ, first at $%06X (model %04X, core %04X,"
                         " before %04X); regs:", (unsigned)cmd, (unsigned)m1, (unsigned long long)bad,
                 (unsigned)first, G16(g_model.data(), first & ~1u), G16(jaguarMainRAM, first & ~1u),
                 G16(g_before.data(), first & ~1u));
    for (uint32_t o = 0; o < 0x40; o += 4) std::fprintf(stderr, " %02X:%08X", (unsigned)o, (unsigned)G32(g_regs, o));
    std::fprintf(stderr, " IINC:%08X\n", (unsigned)G32(g_regs, 0x70));
    // Each differing pixel as (x, y) in the destination, with the source pixel at the same place.
    const uint32_t b2 = G32(g_regs, 0x24) & 0xFFFFF8, w2 = Width(G32(g_regs, 0x28));
    const uint32_t b1 = G32(g_regs, 0x00) & 0xFFFFF8, w1 = Width(G32(g_regs, 0x04));
    int shown = 0;
    for (uint32_t i = 0; i < kRam && shown < 24; i += 2)
      if (G16(g_model.data(), i) != G16(jaguarMainRAM, i)) {
        const uint32_t p = (i - b2) / 2, x = p % w2, y = p / w2;
        const uint32_t s = b1 + (y * w1 + x) * 2;
        std::fprintf(stderr, "   (%u,%u) model %04X core %04X before %04X src %04X src-1 %04X src+1 %04X\n",
                     (unsigned)x, (unsigned)y, G16(g_model.data(), i), G16(jaguarMainRAM, i),
                     G16(g_before.data(), i), G16(g_before.data(), s), G16(g_before.data(), s - 2),
                     G16(g_before.data(), s + 2));
        ++shown;
      }
  }
}

// "paramcheck": omega's parameter update, at its start ($F03BB2: UpdateOSCBank) run by our model (vlm_params) on the
// live memory with its writes kept aside, compared when omega gets to $F03DBE (the update done): the fxobj (1 KB),
// the 8 oscillator values, the 64 result words.
struct Overlay : vlm_params::Bus {
  std::map<uint32_t, uint8_t> w;
  uint8_t R8(uint32_t a) override {
    auto it = w.find(a);
    return it != w.end() ? it->second : Live(a);
  }
  void W8(uint32_t a, uint8_t v) override { w[a] = v; }
  static uint8_t Live(uint32_t a) {
    a &= 0xFFFFFF;
    if (a < kRam) return jaguarMainRAM[a];
    if (a >= 0xF03000 && a < 0xF04000) return GPUReadByte(a, 0);
    if (a >= 0xF1B000 && a < 0xF1D000) return DSPReadByte(a, 0);
    return 0;
  }
};
// "audiocheck": psi's music analysis, from psi's start ($F03000) to its return from the band routine ($F03096). The
// DSP writes its next FFT while psi reads (VLM's GPU and DSP aren't in step), so the model gets each FFT long as the
// GPU loaded it ($F03046).
std::vector<std::pair<const char*, std::pair<uint32_t, std::vector<uint8_t>>>> g_audio_want;
uint64_t g_audio_checked = 0, g_audio_exact = 0, g_audio_fired = 0;
std::map<std::string, uint64_t> g_audio_bad;
int g_audio_logged = 0;
std::map<std::string, uint64_t> g_modules;   // "bank-effect signature" -> runs
uint32_t g_audio_where[5] = {};   // table, cobuf, avbank, levels, +44 (reported)
bool g_audio_collect = false;
Overlay g_audio_start;                                   // psi's state at its start (bytes the model reads)
std::vector<uint32_t> g_audio_loads;                     // the FFT longs as the GPU loaded them, 4 a bin
bool PsiResident();
uint32_t GpuBusLong(uint32_t a) {
  return uint32_t(Overlay::Live(a)) << 24 | uint32_t(Overlay::Live(a + 1)) << 16 | uint32_t(Overlay::Live(a + 2)) << 8 |
         Overlay::Live(a + 3);
}
struct ParamRegion { const char* name; uint32_t at, size; std::vector<uint8_t> want; };
std::vector<ParamRegion> g_param_want;
uint64_t g_param_checked = 0, g_param_exact = 0;
std::map<std::string, uint64_t> g_param_bad, g_param_cover;
int g_param_logged = 0;

uint32_t GpuLong(uint32_t a) {
  return uint32_t(GPUReadByte(a, 0)) << 24 | uint32_t(GPUReadByte(a + 1, 0)) << 16 |
         uint32_t(GPUReadByte(a + 2, 0)) << 8 | GPUReadByte(a + 3, 0);
}

bool PsiResident() { return GpuLong(0xF03000) == 0x98003F60 && GpuLong(0xF03004) == 0x00F0980E; }

// The GPU module at $F03000, by name (from its first bytes; see the module survey in PLAN.md).
std::string ModuleName() {
  const uint32_t a = GpuLong(0xF03000), b = GpuLong(0xF03004);
  if (a == 0x98003F74) return "dbeast";
  if (a == 0x98003F60 && b == 0x00F0980E) return "psi";
  if (a == 0x88729252) return "beta";
  if (a == 0x98000098) return "delta";
  if (a == 0x980E3F80) return GpuLong(0xF0300C) == 0xA4010981 ? "theta" : "gamma";
  if (a == 0x98003F5C) {
    if (GpuLong(0xF03042) == 0x98003F40) return "alpha";
    for (uint32_t p = 0xF03000; p < 0xF03100; p += 2)
      if (GpuLong(p) == 0x39C000F0) return "epsilon";
    return "sigma";
  }
  return "?";
}

// VLM_MODDIFF=<module>: main RAM at the module's start against its end (omega's $F03B40 after an echo run, $F03BB2
// after the live run): which 4 KB pages it changed, how many bytes; per [$F03F5C] (the module's mode) and run kind.
struct ModDiff {
  std::string name;
  bool armed = false;
  std::vector<uint8_t> before;
  uint32_t mode = 0, fx = 0;
  std::map<std::string, uint64_t> pages;   // "mode m live|echo page $xxx000" -> bytes changed
  std::map<std::string, uint64_t> runs;
} g_moddiff;

// "alphacheck": alpha's model run on the state at the module's start; at its return to omega every byte of the screens
// and of the fxobj's first $100 compared (want = the model's write, else the byte as it was).
struct AlphaCheck {
  bool armed = false;
  uint32_t fx = 0, mode = 0;
  bool echo = false;
  std::vector<uint8_t> screens, fxb;
  std::map<uint32_t, uint8_t> want;
  std::map<std::string, uint64_t> runs, exact, skipped, written;
  uint64_t bad_bytes = 0;
  int logged = 0;
} g_alpha;
constexpr uint32_t kScreens = 0x100000, kScreensEnd = 0x190000;

void AlphaStart() {
  g_alpha.armed = false;
  const uint32_t fx = GPUGetReg(3);
  if (fx + 0x100 > kRam) return;
  vlm_alpha::Globals g;
  g.screen = GpuLong(0xF03F40), g.mode = GpuLong(0xF03F5C), g.update = GpuLong(0xF03F58) & 1;
  Overlay o;
  const std::string kind = "mode " + std::to_string(g.mode);
  if (!vlm_alpha::Run(o, fx, g)) {
    ++g_alpha.skipped[kind];
    return;
  }
  g_alpha.armed = true;
  g_alpha.fx = fx, g_alpha.mode = g.mode;
  g_alpha.screens.assign(jaguarMainRAM + kScreens, jaguarMainRAM + kScreensEnd);
  g_alpha.fxb.assign(jaguarMainRAM + fx, jaguarMainRAM + fx + 0x100);
  g_alpha.written[kind] += o.w.size();
  g_alpha.want = std::move(o.w);
}

void AlphaEnd(bool echo) {
  if (!g_alpha.armed) return;
  g_alpha.armed = false;
  const std::string kind = "mode " + std::to_string(g_alpha.mode) + (echo ? " echo" : " live");
  ++g_alpha.runs[kind];
  uint64_t bad = 0;
  std::string where;
  auto check = [&](uint32_t a, uint8_t before) {
    auto it = g_alpha.want.find(a);
    const uint8_t want = it != g_alpha.want.end() ? it->second : before;
    if (jaguarMainRAM[a] != want) {
      if (++bad <= 6) {
        char s[48];
        std::snprintf(s, sizeof(s), " $%06X %02X/%02X", (unsigned)a, want, jaguarMainRAM[a]);
        where += s;
      }
    }
  };
  for (uint32_t a = kScreens; a < kScreensEnd; ++a) check(a, g_alpha.screens[a - kScreens]);
  for (uint32_t i = 0; i < 0x100; ++i) check(g_alpha.fx + i, g_alpha.fxb[i]);
  if (!bad) ++g_alpha.exact[kind];
  else {
    g_alpha.bad_bytes += bad;
    if (g_alpha.logged++ < 12)
      std::fprintf(stderr, "alphacheck: bad %s fx $%06X: %llu bytes (want/got)%s\n", kind.c_str(),
                   (unsigned)g_alpha.fx, (unsigned long long)bad, where.c_str());
  }
}

// "framecheck": whole frames. Main + GPU RAM saved at the frame's start ($F03A90, after the sync wait); at its end
// ($F03DEC) vlm_frame::Frame runs on that copy with the FFT psi loaded, and what the frame owns is compared: the
// screens, the six fxobjs, both echo rings, psi's buffers.
struct SnapBus : vlm_params::Bus {   // works on the saved copies themselves (the frame's start is not needed after)
  std::vector<uint8_t>& ram;
  std::vector<uint8_t>& gpu;
  SnapBus(std::vector<uint8_t>& r, std::vector<uint8_t>& g) : ram(r), gpu(g) {}
  uint8_t R8(uint32_t a) override {
    a &= 0xFFFFFF;
    if (a < kRam) return ram[a];
    if (a >= 0xF03000 && a < 0xF04000) return gpu[a - 0xF03000];
    return 0;
  }
  void W8(uint32_t a, uint8_t v) override {
    a &= 0xFFFFFF;
    if (a < kRam) ram[a] = v;
    else if (a >= 0xF03000 && a < 0xF04000) gpu[a - 0xF03000] = v;
  }
};
// VLM_READMAP=1: every address a modelled frame reads before it writes it (what the frame takes from outside:
// the 68K's tables, the state carried from frame to frame), over all frames; listed as ranges by Report.
struct ReadMap {
  std::vector<uint8_t> read, written;   // main RAM, then GPU RAM at kRam
} g_readmap;
struct TrackBus : vlm_params::Bus {
  vlm_params::Bus& in;
  explicit TrackBus(vlm_params::Bus& b) : in(b) {}
  static uint32_t Slot(uint32_t a) {
    a &= 0xFFFFFF;
    if (a < kRam) return a;
    if (a >= 0xF03000 && a < 0xF04000) return kRam + (a - 0xF03000);
    return ~0u;
  }
  uint8_t R8(uint32_t a) override {
    const uint32_t k = Slot(a);
    if (k != ~0u && !g_readmap.written[k]) g_readmap.read[k] = 1;
    return in.R8(a);
  }
  void W8(uint32_t a, uint8_t v) override {
    const uint32_t k = Slot(a);
    if (k != ~0u) g_readmap.written[k] = 1;
    in.W8(a, v);
  }
};
struct FrameCheck {
  bool armed = false;
  std::vector<uint8_t> ram, gpu;
  std::string effect;
  std::map<std::string, uint64_t> frames, exact, skipped;
  std::map<std::string, uint64_t> bad_area;
  int logged = 0;
} g_frame;

// VLM_68KDIFF=1: main RAM the 68K changes between the GPU's frames (from one frame's end to the next one's start),
// [0] within an effect, [1] across an effect change; listed as ranges by Report.
struct Between {
  std::vector<uint8_t> end, gpu_end, gpu_changed = std::vector<uint8_t>(0x1000);
  std::string effect;
  std::vector<uint8_t> changed[2] = {std::vector<uint8_t>(kRam), std::vector<uint8_t>(kRam)};
} g_between;

std::string EffectName() {
  const uint32_t bank = uint32_t(jaguarMainRAM[0x1AF068]) << 8 | jaguarMainRAM[0x1AF069];
  const uint32_t eff = uint32_t(jaguarMainRAM[0x1AF05E]) << 8 | jaguarMainRAM[0x1AF05F];
  return std::to_string(bank + 1) + "-" + std::to_string(eff);
}

// VLM_MACHINECHECK=1: the 68K side (vlm_machine). At the first frame our machine boots on the same effect and is
// compared with the emulated RAM, area by area; at each effect change (once the 68K has unpacked it: action 0) our
// Select is compared (the list, the bank's other effects, the interactor block, the delay lines' settings).
// VLM_MACHINECHECK=chain: from then on every frame also runs on our machine's own RAM (with the FFT psi loaded),
// compared with the emulated RAM at the frame's end; on a difference the emulated state is taken over (a resync).
struct MachineCheck {
  vlm_machine::Machine m;
  bool booted = false, chain = false, failed = false, pending = false;
  uint32_t bank = 0, effect = 0;   // what our machine has loaded
  uint64_t frames = 0, exact = 0, resyncs = 0, selects = 0, selects_exact = 0, swaps_bad = 0, taken_over = 0;
  std::map<std::string, uint64_t> bad;
  std::vector<uint8_t> ignore = std::vector<uint8_t>(kRam);   // bytes the 68K changes between frames (its own)
  std::vector<uint8_t> last_end;
  int logged = 0;
} g_mc;
std::vector<uint8_t> g_core;

uint32_t EmuBank() { return G16(jaguarMainRAM, 0x1AF068); }
uint32_t EmuEffect() { return G16(jaguarMainRAM, 0x1AF05E); }

// Our machine against the emulated RAM over [a, b): differing bytes, the first few noted in *where.
uint64_t McCompare(const char* name, uint32_t a, uint32_t b, std::string* where, bool use_ignore = false) {
  uint64_t n = 0;
  for (uint32_t x = a; x < b; ++x) {
    const uint8_t want = x < kRam ? jaguarMainRAM[x] : GPUReadByte(x, 0);
    const uint8_t got = g_mc.m.R8(x);
    if (want == got || (use_ignore && x < kRam && g_mc.ignore[x])) continue;
    if (++n <= 4 && where->size() < 600) {
      char s[64];
      std::snprintf(s, sizeof(s), " %s $%06X %02X/%02X", name, (unsigned)x, got, want);
      *where += s;
    }
  }
  if (n) g_mc.bad[name] += n;
  return n;
}

void McBoot() {
  g_mc.booted = true;
  g_mc.chain = std::strcmp(std::getenv("VLM_MACHINECHECK"), "chain") == 0;
  g_mc.bank = EmuBank(), g_mc.effect = EmuEffect();
  std::string err;
  if (!g_mc.m.Boot(g_core, int(g_mc.bank), int(g_mc.effect), &err)) {
    std::fprintf(stderr, "machinecheck: boot failed: %s\n", err.c_str());
    g_mc.failed = true;
    return;
  }
  struct Area { const char* name; uint32_t a, b; };
  std::vector<Area> areas = {
      {"image", 0x192000, 0x192000 + uint32_t(g_core.size())},   // (3 bytes: the DSP's "initialised", our patch) {"screens", 0x100000, 0x148000 + 384 * 384 * 2},
      {"line2", 0x1AE000, 0x1AE00C}, {"list", 0x1AE550, 0x1AE568}, {"refblock", 0x1B4BF8, 0x1B63F8},
      {"matrix", 0x1D83F8, 0x1D83F8 + 9 * 0x1800}, {"wave tables", 0x1E7540, 0x1E7A51},
      {"envvals", 0x1E80B4, 0x1E80D4}, {"results", 0x1E81F4, 0x1E8274}, {"particles", 0x1F5278, 0x1F927C},
      {"cube", 0x1F927C, 0x1FD280}, {"GPU screens", 0xF03F40, 0xF03F58}, {"GPU in_buf", 0xF03F60, 0xF03F80}};
  std::string where;
  for (auto& r : areas) {
    const uint64_t n = McCompare(r.name, r.a, r.b, &where);
    std::fprintf(stderr, "machinecheck: boot (bank %u effect %u) %s: %llu bytes differ\n", (unsigned)g_mc.bank + 1,
                 (unsigned)g_mc.effect, r.name, (unsigned long long)n);
  }
  for (uint32_t i = 0; i < 128; ++i) {
    const uint32_t x = 0x1C03F8 + i * 0x300 + 248;
    McCompare("ring info", x, x + 4, &where);
  }
  if (!where.empty()) std::fprintf(stderr, "machinecheck: boot (ours/emulated)%s\n", where.c_str());
  for (uint32_t x : {0x1AC1FEu, 0x1AC1FFu, 0x1AC4DFu}) g_mc.ignore[x] = 1;
  g_mc.m.W32(0xF03F3C, (uint32_t(GPUReadByte(0xF03F3C, 0)) << 24) | (uint32_t(GPUReadByte(0xF03F3D, 0)) << 16) |
                           (uint32_t(GPUReadByte(0xF03F3E, 0)) << 8) | GPUReadByte(0xF03F3F, 0));   // trig: as found
}

void McResync() {
  ++g_mc.resyncs;
  std::copy(jaguarMainRAM, jaguarMainRAM + kRam, g_mc.m.ram.begin());
  for (uint32_t a = 0; a < 0x1000; ++a) g_mc.m.gpu[a] = GPUReadByte(0xF03000 + a, 0);
}

void McFrameStart() {
  if (g_mc.failed) return;
  if (!g_mc.booted) return McBoot();
  if (!g_mc.last_end.empty())
    for (uint32_t i = 0; i < kRam; ++i)
      if (g_mc.last_end[i] != jaguarMainRAM[i]) g_mc.ignore[i] = 1;
  // An unpack: action set (the keypad's gm) and then cleared by the 68K - also the same effect chosen again.
  const bool action = G32(jaguarMainRAM, 0x1AE524) != 0;
  if (action) g_mc.pending = true;
  if ((g_mc.pending || EmuBank() != g_mc.bank || EmuEffect() != g_mc.effect) && !action) {
    g_mc.pending = false;
    g_mc.bank = EmuBank(), g_mc.effect = EmuEffect();
    g_mc.m.Select(int(g_mc.bank), int(g_mc.effect));
    ++g_mc.selects;
    std::string where;
    uint64_t n = McCompare("select list", 0x1AE550, 0x1AE568, &where);
    for (uint32_t e = 0; e < 9; ++e)   // the bank, but not the effect now running (the GPU has moved it on)
      if (e + 1 != g_mc.effect)
        n += McCompare("select matrix", 0x1D83F8 + e * 0x1800, 0x1D83F8 + (e + 1) * 0x1800, &where);
    n += McCompare("select interactor", 0x199B98, 0x199BF8, &where);
    for (uint32_t line : {0x199BF8u, 0x1AE000u}) {
      n += McCompare("select delay", line, line + 2, &where);
      n += McCompare("select delay", line + 4, line + 12, &where);
    }
    if (!n) ++g_mc.selects_exact;
    else std::fprintf(stderr, "machinecheck: select %u-%u (ours/emulated)%s\n", (unsigned)g_mc.bank + 1,
                      (unsigned)g_mc.effect, where.c_str());
    if (g_mc.chain) McResync();   // the 68K unpacked while the GPU ran: from here on its state
  }
  if (g_mc.chain) {
    std::string where;
    if (McCompare("swap", 0xF03F40, 0xF03F58, &where)) {
      ++g_mc.swaps_bad;
      if (g_mc.logged++ < 16) std::fprintf(stderr, "machinecheck: screens (ours/emulated)%s\n", where.c_str());
      McResync();
    }
  }
}

// At the frame's end (fft = what psi loaded, or null): our frame on our machine, compared, then the swap.
void McFrameEnd(const uint32_t (*fft)[4], bool same_effect) {
  if (g_mc.failed || !g_mc.booted || !g_mc.chain) return;
  // The effect list changed during the frame (the 68K unpacked while the GPU ran - natively never): taken over.
  if (std::memcmp(jaguarMainRAM + 0x1AE550, &g_mc.m.ram[0x1AE550], 24) != 0) same_effect = false;
  g_mc.last_end.assign(jaguarMainRAM, jaguarMainRAM + kRam);
  if (!fft || !same_effect) {
    ++g_mc.taken_over;
    McResync();
  } else {
    std::string why;
    if (!vlm_frame::Frame(g_mc.m, fft, &why)) {
      std::fprintf(stderr, "machinecheck: frame not run: %s\n", why.c_str());
      McResync();
    } else {
      ++g_mc.frames;
      std::string where;
      // Main RAM but the 68K's own: low RAM (vectors, its stack), the interactor block's first $58 bytes (the GPU
      // reads only px / py and delay line 1 at its end), its variables around the effect list (beasties, object
      // lists, timers, stack), the 1-bit text overlay (board) - line 2, the list and cobuf / psi's buffers are
      // compared.
      const uint64_t n = McCompare("chain RAM", 0x100000, 0x199B98, &where, true) +
                         McCompare("chain RAM", 0x199BF0, 0x1AE00C, &where, true) +
                         McCompare("chain RAM", 0x1AE550, 0x1AE568, &where, true) +
                         McCompare("chain RAM", 0x1AE57C, 0x1AE77C, &where, true) +
                         McCompare("chain RAM", 0x1AF100, 0x1B00F8, &where, true) +
                         McCompare("chain RAM", 0x1B00F8 + 320 * 240 / 8, 0x1B63F8, &where, true) +
                         McCompare("chain RAM", 0x1B63F8 + 6 * 0x400, 0x1E80D4, &where, true) +
                         McCompare("chain RAM", 0x1E80D6, 0x1F4A78, &where, true) +   // (a 68K word; monoobj:)
                         McCompare("chain RAM", 0x1F5278, 0x1FD280, &where, true) +   // (spherobj and on: no effect
                                                                                       //  draws them)
                         McCompare("chain GPU", 0xF03F3C, 0xF03F58, &where) +
                         McCompare("chain GPU", 0xF03F60, 0xF03F80, &where);
      if (!n) {
        ++g_mc.exact;
      } else {
        if (g_mc.logged++ < 16)
          std::fprintf(stderr, "machinecheck: chain frame %llu, effect %u-%u: %llu bytes (ours/emulated)%s\n",
                       (unsigned long long)g_mc.frames, (unsigned)g_mc.bank + 1, (unsigned)g_mc.effect,
                       (unsigned long long)n, where.c_str());
        McResync();
      }
    }
  }
  g_mc.m.Swap();
}

void FrameStart() {
  if (std::getenv("VLM_MACHINECHECK")) McFrameStart();
  g_frame.armed = true;
  g_frame.effect = EffectName();
  g_frame.ram.assign(jaguarMainRAM, jaguarMainRAM + kRam);
  if (std::getenv("VLM_68KDIFF") && !g_between.end.empty()) {   // what changed since the last frame's end
    const std::string e = EffectName();
    for (uint32_t i = 0; i < kRam; ++i)
      if (g_between.end[i] != g_frame.ram[i]) g_between.changed[e == g_between.effect ? 0 : 1][i] = 1;
    for (uint32_t i = 0; i < 0x1000; ++i)
      if (g_between.gpu_end[i] != GPUReadByte(0xF03000 + i, 0)) g_between.gpu_changed[i] = 1;
  }
  g_frame.gpu.resize(0x1000);
  for (uint32_t a = 0; a < 0x1000; ++a) g_frame.gpu[a] = GPUReadByte(0xF03000 + a, 0);
  static int started = 0;
  if (const char* d = std::getenv("VLM_RAMDUMP")) {   // F:<file>: main RAM + GPU RAM at the F-th frame's start
    if (started == std::atoi(d)) {
      if (const char* f = std::strchr(d, ':'))
        if (FILE* o = std::fopen(f + 1, "wb")) {
          std::fwrite(g_frame.ram.data(), 1, g_frame.ram.size(), o);
          std::fwrite(g_frame.gpu.data(), 1, g_frame.gpu.size(), o);
          std::fclose(o);
        }
    }
  }
  ++started;
  static int where_logged = 0;
  if (std::getenv("VLM_WHERE") && where_logged++ % 300 == 0) {   // the frame's pointers, now and then
    SnapBus m(g_frame.ram, g_frame.gpu);
    std::fprintf(stderr, "where: effect %s GPU $F03F3C..:", g_frame.effect.c_str());
    for (uint32_t a = 0xF03F3C; a < 0xF03F80; a += 4) std::fprintf(stderr, " %08X", (unsigned)m.R32(a));
    const uint32_t table = m.R32(vlm_frame::kInBuf), list = m.R32(vlm_frame::kInBuf + 8);
    std::fprintf(stderr, "\nwhere: table $%06X:", (unsigned)table);
    for (uint32_t a = table; a < table + 0x4C; a += 4) std::fprintf(stderr, " %08X", (unsigned)m.R32(a));
    std::fprintf(stderr, "\nwhere: fx list $%06X:", (unsigned)list);
    for (uint32_t k = 0; k < 6; ++k) std::fprintf(stderr, " %08X", (unsigned)m.R32(list + 4 * k));
    std::fprintf(stderr, "\n");
  }
}

void FrameEnd() {
  if (std::getenv("VLM_68KDIFF")) {
    g_between.end.assign(jaguarMainRAM, jaguarMainRAM + kRam);
    g_between.effect = EffectName();
    g_between.gpu_end.resize(0x1000);
    for (uint32_t i = 0; i < 0x1000; ++i) g_between.gpu_end[i] = GPUReadByte(0xF03000 + i, 0);
  }
  if (std::getenv("VLM_MACHINECHECK")) {
    uint32_t f[64][4];
    const bool have = g_audio_loads.size() == 256;
    for (uint32_t i = 0; have && i < 64; ++i)
      for (uint32_t k = 0; k < 4; ++k) f[i][k] = g_audio_loads[4 * i + k];
    McFrameEnd(have ? f : nullptr, g_frame.armed && EffectName() == g_frame.effect);
  }
  if (!g_frame.armed) return;
  g_frame.armed = false;
  const std::string& e = g_frame.effect;
  if (EffectName() != e || g_audio_loads.size() != 256) {
    ++g_frame.skipped[e + (g_audio_loads.size() != 256 ? " (no FFT)" : " (effect changed)")];
    return;
  }
  uint32_t fft[64][4];
  for (uint32_t i = 0; i < 64; ++i)
    for (uint32_t k = 0; k < 4; ++k) fft[i][k] = g_audio_loads[4 * i + k];
  SnapBus m(g_frame.ram, g_frame.gpu);
  std::string why;
  bool ran;
  if (std::getenv("VLM_READMAP")) {
    g_readmap.read.resize(kRam + 0x1000);
    g_readmap.written.assign(kRam + 0x1000, 0);
    TrackBus t(m);
    ran = vlm_frame::Frame(t, fft, &why);
  } else {
    ran = vlm_frame::Frame(m, fft, &why);
  }
  if (!ran) {
    ++g_frame.skipped[why];
    return;
  }
  ++g_frame.frames[e];
  // The areas the frame owns.
  std::vector<std::pair<std::string, std::pair<uint32_t, uint32_t>>> areas;
  areas.push_back({"screens", {kScreens, kScreensEnd}});
  const uint32_t table = m.R32(vlm_frame::kInBuf), list = m.R32(vlm_frame::kInBuf + 8);
  for (uint32_t k = 0; k < 6; ++k)
    if (const uint32_t fx = m.R32(list + 4 * k)) areas.push_back({"fx" + std::to_string(k), {fx, fx + 0x400}});
  const uint32_t lines[2] = {m.R32(vlm_frame::kInBuf + 0x14), m.R32(table + 32)};
  for (int i = 0; i < 2; ++i) {
    const uint32_t ring = m.R32(lines[i] + 4);
    areas.push_back({"ring" + std::to_string(i + 1), {ring, ring + 64 * 0x600}});
    areas.push_back({"line" + std::to_string(i + 1), {lines[i], lines[i] + 12}});
  }
  areas.push_back({"cobuf", {m.R32(table + 28), m.R32(table + 28) + 0x200}});
  areas.push_back({"avbank", {m.R32(table + 36), m.R32(table + 36) + 40}});
  areas.push_back({"levels", {m.R32(table + 40), m.R32(table + 40) + 10}});
  areas.push_back({"to68k", {table - 4, table - 2}});   // delta mode 3's colour word
  {   // gamma's three vertex buffers
    const uint32_t b = m.R32(0xF03F7C);
    areas.push_back({"gammabuf", {b, b + 3 * 0x3000}});
  }
  for (uint32_t i = 0; i < 2; ++i) {   // theta's particles / epsilon's point lists
    const uint32_t l = m.R32(m.R32(table + 12) + 4 * i);
    areas.push_back({"points" + std::to_string(i), {l, l + 4 + 512 * 32}});
  }
  areas.push_back({"zoffs3", {m.R32(table + 8) + 0xC0, m.R32(table + 8) + 0xCE}});
  uint64_t bad = 0;
  std::string where;
  for (auto& [name, r] : areas)
    for (uint32_t a = r.first; a < r.second && a < kRam; ++a) {
      const uint8_t want = m.R8(a), got = jaguarMainRAM[a];
      if (want != got) {
        ++g_frame.bad_area[e + " " + name];
        if (++bad <= 6) {
          char s[64];
          std::snprintf(s, sizeof(s), " %s $%06X %02X/%02X", name.c_str(), (unsigned)a, want, got);
          where += s;
        }
      }
    }
  if (!bad) ++g_frame.exact[e];
  else if (g_frame.logged++ < 16)
    std::fprintf(stderr, "framecheck: bad %s frame %llu: %llu bytes (want/got)%s\n", e.c_str(),
                 (unsigned long long)g_frame.frames[e], (unsigned long long)bad, where.c_str());
}

void GpuHook(uint32_t pc) {
  if (pc == 0xF03A90) FrameStart();
  else if (pc == 0xF03DEC) FrameEnd();
  if (pc == 0xF03000 && std::getenv("VLM_MODULES")) {   // fx +$FC (module index << 16 | mode) against the module
    const uint32_t fx = GPUGetReg(3);
    if (fx + 0x100 <= kRam) {
      const std::string name = ModuleName();
      if (name != "dbeast" && name != "psi")
        ++g_modules["index " + std::to_string(G32(jaguarMainRAM, fx + 0xFC) >> 16) + " = " + name];
    }
  }
  if (pc == 0xF03000 && ModuleName() == "alpha") AlphaStart();
  else if (pc == 0xF03B40) AlphaEnd(true);
  else if (pc == 0xF03BB2) AlphaEnd(false);
  if (!g_moddiff.name.empty()) {
    if (pc == 0xF03000 && ModuleName() == g_moddiff.name) {
      static bool dumped = false;   // VLM_MODDUMP=<file>: GPU RAM ($F03000, 4 KB) at the module's first start
      if (const char* f = std::getenv("VLM_MODDUMP"); f && !dumped) {
        dumped = true;
        if (FILE* o = std::fopen(f, "wb")) {
          for (uint32_t a = 0; a < 0x1000; ++a) std::fputc(GPUReadByte(0xF03000 + a, 0), o);
          std::fclose(o);
        }
      }
      g_moddiff.before.assign(jaguarMainRAM, jaguarMainRAM + kRam);
      g_moddiff.mode = GpuLong(0xF03F5C);
      g_moddiff.fx = GPUGetReg(3);
      if (g_moddiff.name == "alpha" && g_moddiff.fx + 0x100 <= kRam) {   // which pixel kinds / plot paths are used
        const uint8_t* f = jaguarMainRAM + g_moddiff.fx;
        auto L = [&](uint32_t o) { return uint32_t(f[o]) << 24 | f[o + 1] << 16 | f[o + 2] << 8 | f[o + 3]; };
        char s[96];
        std::snprintf(s, sizeof(s), "mode %u: E8 %u A0 %08X EC>>16 %u", (unsigned)g_moddiff.mode, (unsigned)L(0xE8),
                      (unsigned)(L(0xA0) & 0x101FF), (unsigned)(L(0xEC) >> 16));
        ++g_moddiff.runs[s];
      }
      g_moddiff.armed = true;
    } else if ((pc == 0xF03B40 || pc == 0xF03BB2 || pc == 0xF03DEC) && g_moddiff.armed) {
      g_moddiff.armed = false;
      const std::string run = "mode " + std::to_string(g_moddiff.mode) + (pc == 0xF03B40 ? " echo" : pc == 0xF03DEC ? " psi" : " live");
      ++g_moddiff.runs[run];
      for (uint32_t a = 0; a < kRam; ++a)
        if (jaguarMainRAM[a] != g_moddiff.before[a]) {
          char s[40];
          const uint32_t rel = a - g_moddiff.fx;
          if (rel < 0x400) std::snprintf(s, sizeof(s), " fx+$%03X", (unsigned)(rel & ~3u));
          else if (a >= 0x100000 && a < 0x190000) std::snprintf(s, sizeof(s), " screens");
          else std::snprintf(s, sizeof(s), " $%06X", (unsigned)(a & ~0xFu));
          ++g_moddiff.pages[run + s];
        }
    }
  }
  // VLM_PSIDUMP=<prefix>: at the first start of psi (the module after all six; it begins "movei #in_buf, r0"),
  // GPU RAM -> <prefix>_gpu.bin (4 KB at $F03000) and DSP RAM -> <prefix>_dsp.bin (8 KB at $F1B000).
  if (pc == 0xF03000) {
    {  // Which module each effect runs (by its first 8 bytes), counted per effect: reported at the end.
      const uint32_t bank = uint32_t(jaguarMainRAM[0x1AF068]) << 8 | jaguarMainRAM[0x1AF069];
      const uint32_t eff = uint32_t(jaguarMainRAM[0x1AF05E]) << 8 | jaguarMainRAM[0x1AF05F];
      char k[96];
      std::snprintf(k, sizeof(k), "%u-%u %08X%08X.%08X%08X%08X", (unsigned)bank + 1, (unsigned)eff,
                    (unsigned)GpuLong(0xF03000), (unsigned)GpuLong(0xF03004), (unsigned)GpuLong(0xF0300C),
                    (unsigned)GpuLong(0xF03010), (unsigned)GpuLong(0xF03014));
      // alpha / epsilon / sigma begin alike: alpha has movei #$F03F40 at +$42; epsilon an early movei #$F039C0,
      // sigma #$F039D8.
      std::string tag = GpuLong(0xF03042) == 0x98003F40 ? " alpha" : "";
      for (uint32_t a = 0xF03000; a < 0xF03100; a += 2) {
        if (GpuLong(a) == 0x39C000F0) tag += " 39C0";
        if (GpuLong(a) == 0x39D800F0) tag += " 39D8";
      }
      std::strncat(k, tag.c_str(), sizeof(k) - std::strlen(k) - 1);
      if (GpuLong(0xF03000) == 0x98003F74) {   // dbeast: the delay line's word at [delayf] (< 0: nothing to do)
        const uint32_t d = GpuLong(0xF03F74) & 0xFFFFFF;
        const int16_t w = int16_t(jaguarMainRAM[d] << 8 | jaguarMainRAM[d + 1]);
        auto word = [](uint32_t a) { return int16_t(jaguarMainRAM[a] << 8 | jaguarMainRAM[a + 1]); };
        char s[160];
        std::snprintf(s, sizeof(s), "dbeast %u-%u: line1 f %d p? t %d n %d / line2 f %d t %d n %d", (unsigned)bank + 1,
                      (unsigned)eff, w, word(d + 8), word(d + 10), word(0x1AE000), word(0x1AE008), word(0x1AE00A));
        ++g_modules[s];
      }
      ++g_modules[k];
    }
    static bool dumped = false;
    const char* prefix = std::getenv("VLM_PSIDUMP");
    if (!dumped && prefix && GpuLong(0xF03000) == 0x98003F60 && GpuLong(0xF03004) == 0x00F0980E) {
      dumped = true;
      if (FILE* f = std::fopen((std::string(prefix) + "_gpu.bin").c_str(), "wb")) {
        for (uint32_t a = 0; a < 0x1000; ++a) std::fputc(GPUReadByte(0xF03000 + a, 0), f);
        std::fclose(f);
      }
      if (FILE* f = std::fopen((std::string(prefix) + "_dsp.bin").c_str(), "wb")) {
        for (uint32_t a = 0; a < 0x2000; ++a) std::fputc(DSPReadByte(0xF1B000 + a, 0), f);
        std::fclose(f);
      }
      std::fprintf(stderr, "psidump: written\n");
    }
    // psi's state as it starts (what the model reads besides the FFT); the FFT each bin reads comes at $F03040.
    g_audio_start.w.clear();
    g_audio_loads.clear();
    g_audio_collect = PsiResident();
    if (!g_audio_collect) return;
    const uint32_t table = GpuLong(0xF03F60);
    auto save = [](uint32_t at, uint32_t size) {
      for (uint32_t i = 0; i < size; ++i) g_audio_start.w[at + i] = Overlay::Live(at + i);
    };
    save(table, 48);
    save(g_audio_start.R32(table + 28), 0x210);
    save(g_audio_start.R32(table + 36), 40);
    save(g_audio_start.R32(table + 40), 10);
    save(vlm_audio::kTrig, 4);
    return;
  }
  if (pc == 0xF03046) {   // "load (r20), r23": each FFT long as the GPU loads it (4 a bin)
    if (!g_audio_collect || !PsiResident()) return;
    const uint32_t v = GpuBusLong(GPUGetReg(20));
    g_audio_loads.push_back(v);
    return;
  }
  if (pc == 0xF03096) {
    if (!g_audio_collect || !PsiResident()) return;
    g_audio_collect = false;
    if (g_audio_loads.size() != 256) {
      ++g_audio_bad["FFT loads seen != 256"];
      return;
    }
    // The model on psi's starting state with each bin's FFT as the GPU loaded it.
    uint32_t window[64][4];
    for (uint32_t i = 0; i < 64; ++i)
      for (uint32_t k = 0; k < 4; ++k) window[i][k] = g_audio_loads[4 * i + k];
    Overlay o = g_audio_start;
    const uint32_t table = GpuLong(0xF03F60);
    vlm_audio::Analyse(o, table, window);
    g_audio_want.clear();
    auto keep = [&](const char* name, uint32_t at, uint32_t size) {
      std::vector<uint8_t> v;
      for (uint32_t i = 0; i < size; ++i) v.push_back(o.R8(at + i));
      g_audio_want.push_back({name, {at, std::move(v)}});
    };
    keep("cobuf", o.R32(table + 28), 0x200);
    keep("avbank", o.R32(table + 36), 40);
    keep("levels", o.R32(table + 40), 10);
    keep("trig", vlm_audio::kTrig, 4);
    keep("F03FF8", 0xF03FF8, 4);
    if (o.R32(vlm_audio::kTrig) & 0x1F) ++g_audio_fired;
    if (!g_audio_where[0])
      g_audio_where[0] = table, g_audio_where[1] = o.R32(table + 28), g_audio_where[2] = o.R32(table + 36),
      g_audio_where[3] = o.R32(table + 40), g_audio_where[4] = o.R32(table + 44);
    ++g_audio_checked;
    std::string bad;
    for (auto& [name, r] : g_audio_want)
      for (uint32_t i = 0; i < r.second.size(); ++i)
        if (Overlay::Live(r.first + i) != r.second[i]) {
          char s[80];
          std::snprintf(s, sizeof(s), " %s+$%03X %02X/%02X", name, (unsigned)i, r.second[i],
                        Overlay::Live(r.first + i));
          if (bad.size() < 500) bad += s;
          ++g_audio_bad[name];
        }
    if (bad.empty()) ++g_audio_exact;
    else if (g_audio_logged++ < 12) std::fprintf(stderr, "audiocheck: (want/got)%s\n", bad.c_str());
    g_audio_want.clear();
    return;
  }
  if (pc == 0xF03BB2) {
    g_param_want.clear();
    if (GpuLong(0xF03BB6) != 0x98000300) return;   // omega's "movei #$300, r0": omega is there
    vlm_params::Where w;
    w.fx = GpuLong(0xF03FDC), w.oscvals = GpuLong(0xF03F64), w.results = GpuLong(0xF03F6C);
    w.pbinfo = GpuLong(0xF03F70), w.delayf = GpuLong(0xF03F74);
    // Coverage: the oscillator modes and parameter types these updates use.
    for (uint32_t k = 0; k < 8; ++k) {
      const uint32_t mode = uint32_t(Overlay::Live(w.fx + 0x30C + 16 * k)) << 24 |
                            uint32_t(Overlay::Live(w.fx + 0x30D + 16 * k)) << 16 |
                            uint32_t(Overlay::Live(w.fx + 0x30E + 16 * k)) << 8 | Overlay::Live(w.fx + 0x30F + 16 * k);
      ++g_param_cover["osc mode " + std::to_string(int32_t(mode))];
    }
    for (uint32_t p = 0; p < 64; ++p) {
      if (!(Overlay::Live(w.fx + 0x100 + 4 * p) | Overlay::Live(w.fx + 0x101 + 4 * p))) continue;
      const uint32_t sel = Overlay::Live(w.fx + 0x100 + 4 * p);   // high byte: the depth picks
      ++g_param_cover["param type " + std::to_string(Overlay::Live(w.pbinfo + 40 * p + 33))];
      if (sel) ++g_param_cover["param with a depth pick"];
    }
    Overlay o;
    vlm_params::Update(o, w);
    for (auto r : {ParamRegion{"fxobj", w.fx, 0x400, {}}, ParamRegion{"oscvals", w.oscvals, 16, {}},
                   ParamRegion{"results", w.results, 128, {}}}) {
      for (uint32_t i = 0; i < r.size; ++i) r.want.push_back(o.R8(r.at + i));
      g_param_want.push_back(std::move(r));
    }
  } else if (pc == 0xF03DBE && !g_param_want.empty()) {
    ++g_param_checked;
    std::string bad;
    for (auto& r : g_param_want)
      for (uint32_t i = 0; i < r.size; ++i)
        if (Overlay::Live(r.at + i) != r.want[i]) {
          char s[80];
          std::snprintf(s, sizeof(s), " %s+$%03X %02X/%02X", r.name, (unsigned)i, r.want[i],
                        Overlay::Live(r.at + i));
          if (bad.size() < 500) bad += s;
          ++g_param_bad[r.name];
        }
    if (bad.empty()) ++g_param_exact;
    else if (g_param_logged++ < 12)
      std::fprintf(stderr, "paramcheck: fxobj $%06X (want/got)%s\n", (unsigned)g_param_want[0].at, bad.c_str());
    g_param_want.clear();
  }
}

}  // namespace

void Install(const std::vector<uint8_t>& core) {
  g_core = core;
  vjHostBlit = Pre;
  vjHostBlitDone = Done;
  vjHostGpuHookPc[0] = 0xF03BB2;
  vjHostGpuHookPc[1] = 0xF03DBE;
  vjHostGpuHookPc[2] = 0xF03000;
  vjHostGpuHookPc[3] = 0xF03096;
  vjHostGpuHookPc[4] = 0xF03046;
  vjHostGpuHookPc[5] = 0xF03B40;
  vjHostGpuHookPc[6] = 0xF03DEC;
  vjHostGpuHookPc[7] = 0xF03A90;
  if (const char* m = std::getenv("VLM_MODDIFF")) g_moddiff.name = m;
  vjHostGpuHook = GpuHook;
  g_fft.orig = vjHostLineIn;
  vjHostLineIn = FftLineIn;
  vjHostDspHookPc[0] = 0xF1BA60;
  vjHostDspHookPc[1] = 0xF1BC30;
  vjHostDspHook = FftHook;
  const char* e = std::getenv("VLM_BLITCHECK");
  g_probe = e && std::strcmp(e, "probe") == 0;
  std::fprintf(stderr, "blitcheck: on%s\n", g_probe ? " (probing the core's engine on the straight copies)" : "");
}

void Report() {
  if (g_mc.booted) {
    std::fprintf(stderr, "machinecheck: %llu selects, %llu exact; chain: %llu frames on our own RAM, %llu exact, %llu resyncs (%llu effect changes taken over), %llu screen swaps differ",
                 (unsigned long long)g_mc.selects, (unsigned long long)g_mc.selects_exact, (unsigned long long)g_mc.frames,
                 (unsigned long long)g_mc.exact, (unsigned long long)g_mc.resyncs, (unsigned long long)g_mc.taken_over,
                 (unsigned long long)g_mc.swaps_bad);
    for (auto& [k, n] : g_mc.bad) std::fprintf(stderr, "; %s x%llu", k.c_str(), (unsigned long long)n);
    std::fputc(10, stderr);
  }
  if (std::getenv("VLM_68KDIFF"))
    for (uint32_t i = 0; i < 0x1000; ++i)
      if (g_between.gpu_changed[i]) std::fprintf(stderr, "68kdiff: GPU RAM $%06X\n", (unsigned)(0xF03000 + i));
  for (int k = 0; k < 2 && std::getenv("VLM_68KDIFF"); ++k) {
    const auto& r = g_between.changed[k];
    for (uint32_t a = 0; a < kRam;) {
      if (!r[a]) { ++a; continue; }
      uint32_t e = a, n = 0;
      for (uint32_t b = a; b < kRam && b < e + 32; ++b)
        if (r[b]) e = b + 1, ++n;
      std::fprintf(stderr, "68kdiff: %s $%06X-$%06X (%u bytes, %u changed)\n", k ? "effect change" : "same effect",
                   (unsigned)a, (unsigned)e, (unsigned)(e - a), (unsigned)n);
      a = e;
    }
  }
  if (!g_readmap.read.empty()) {
    const auto& r = g_readmap.read;
    for (uint32_t a = 0; a < r.size();) {
      if (!r[a]) { ++a; continue; }
      uint32_t e = a, n = 0;
      for (uint32_t b = a; b < r.size() && b < e + 64; ++b)
        if (r[b]) e = b + 1, ++n;
      const uint32_t at = a < kRam ? a : 0xF03000 + (a - kRam);
      std::fprintf(stderr, "readmap: $%06X-$%06X (%u bytes, %u read)\n", (unsigned)at, (unsigned)(at + e - a), (unsigned)(e - a), (unsigned)n);
      a = e;
    }
  }
  std::fprintf(stderr, "fftcheck: %llu runs, %llu exact; samples found in the music for %llu\n",
               (unsigned long long)g_fft.runs, (unsigned long long)g_fft.exact, (unsigned long long)g_fft.found);
  for (auto& [k, n] : g_fft.gaps)
    std::fprintf(stderr, "fftcheck: %lld kept samples dropped between runs x%llu\n", (long long)k, (unsigned long long)n);
  for (auto& [k, n] : g_fft.lags)
    std::fprintf(stderr, "fftcheck: run started %lld pairs after its last sample x%llu\n", (long long)k, (unsigned long long)n);
  for (auto& [k, t] : g_tally)
    std::fprintf(stderr, "blitcheck: cmd %08X A1 mode %u: %llu blits, %llu exact, %llu pixels, %llu bytes differ\n",
                 (unsigned)(k & 0xCFFFFFFF), (unsigned)((k >> 28) & 3), (unsigned long long)t.blits,
                 (unsigned long long)t.exact, (unsigned long long)t.pixels, (unsigned long long)t.bad_bytes);
  std::fprintf(stderr, "audiocheck: %llu frames, %llu exact, %llu with a band firing", (unsigned long long)g_audio_checked,
               (unsigned long long)g_audio_exact, (unsigned long long)g_audio_fired);
  for (auto& [k, n] : g_audio_bad) std::fprintf(stderr, "; %s bytes x%llu", k.c_str(), (unsigned long long)n);
  std::fprintf(stderr, "\n");
  std::fprintf(stderr, "audiocheck: table $%06X cobuf $%06X avbank $%06X levels $%06X +44 $%06X\n", g_audio_where[0],
               g_audio_where[1], g_audio_where[2], g_audio_where[3], g_audio_where[4]);
  for (auto& [k, n] : g_moddiff.runs)
    std::fprintf(stderr, "moddiff: %s %s: %llu runs\n", g_moddiff.name.c_str(), k.c_str(), (unsigned long long)n);
  for (auto& [k, n] : g_moddiff.pages)
    std::fprintf(stderr, "moddiff: %s %s: %llu bytes\n", g_moddiff.name.c_str(), k.c_str(), (unsigned long long)n);
  for (auto& [k, n] : g_alpha.runs)
    std::fprintf(stderr, "alphacheck: %s: %llu runs, %llu exact\n", k.c_str(), (unsigned long long)n,
                 (unsigned long long)g_alpha.exact[k]);
  for (auto& [k, n] : g_alpha.written)
    std::fprintf(stderr, "alphacheck: %s: the model wrote %llu bytes\n", k.c_str(), (unsigned long long)n);
  for (auto& [k, n] : g_alpha.skipped)
    std::fprintf(stderr, "alphacheck: %s: %llu runs not modelled\n", k.c_str(), (unsigned long long)n);
  std::fprintf(stderr, "gourdcheck: %llu spans, %llu exact, %llu pixels", (unsigned long long)g_gourd.spans,
               (unsigned long long)g_gourd.exact, (unsigned long long)g_gourd.pixels);
  for (auto& [k, n] : g_gourd.bad) std::fprintf(stderr, "; bad %s x%llu", k.c_str(), (unsigned long long)n);
  std::fprintf(stderr, "\n");
  if (std::getenv("VLM_MODULES"))
    for (auto& [k, n] : g_modules) std::fprintf(stderr, "modules: %s x%llu\n", k.c_str(), (unsigned long long)n);
  {
    uint64_t frames = 0, exact = 0;
    for (auto& [k, n] : g_frame.frames) {
      frames += n, exact += g_frame.exact[k];
      std::fprintf(stderr, "framecheck: effect %s: %llu frames, %llu exact\n", k.c_str(), (unsigned long long)n,
                   (unsigned long long)g_frame.exact[k]);
    }
    std::fprintf(stderr, "framecheck: %llu whole frames, %llu exact\n", (unsigned long long)frames,
                 (unsigned long long)exact);
    for (auto& [k, n] : g_frame.bad_area)
      std::fprintf(stderr, "framecheck: differs: %s x%llu\n", k.c_str(), (unsigned long long)n);
    for (auto& [k, n] : g_frame.skipped)
      std::fprintf(stderr, "framecheck: not run: %s x%llu\n", k.c_str(), (unsigned long long)n);
  }
  std::fprintf(stderr, "paramcheck: %llu updates, %llu exact", (unsigned long long)g_param_checked,
               (unsigned long long)g_param_exact);
  for (auto& [k, n] : g_param_bad) std::fprintf(stderr, "; %s bytes x%llu", k.c_str(), (unsigned long long)n);
  std::fprintf(stderr, "\nparamcheck: covered:");
  for (auto& [k, n] : g_param_cover) std::fprintf(stderr, " %s x%llu;", k.c_str(), (unsigned long long)n);
  std::fprintf(stderr, "\n");
  for (auto& [k, t] : g_beta) {
    std::fprintf(stderr, "betacheck: %s: %llu blits, %llu exact", k.c_str(), (unsigned long long)t.checked,
                 (unsigned long long)t.exact);
    for (auto& [f, n] : t.fields) std::fprintf(stderr, "; %s x%llu", f.c_str(), (unsigned long long)n);
    std::fprintf(stderr, "\n");
  }
  for (auto& [k, n] : g_probe_kinds) std::fprintf(stderr, "blitprobe: %s x%llu\n", k.c_str(), (unsigned long long)n);
  for (auto& [k, n] : g_skipped)
    std::fprintf(stderr, "blitcheck: not modelled: cmd %08X%s x%llu\n", (unsigned)(k & 0x7FFFFFFF),
                 (k & 0x80000000u) ? " (outside RAM)" : "", (unsigned long long)n);
}

}  // namespace vlm_blitcheck
