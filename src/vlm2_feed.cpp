// VLM-2 native: the field feed (see vlm2_feed.h). Ported from MoparStephen's VLM2-Nuon shim/vlm2run.c (MIT,
// Copyright (c) 2026 MoparStephen); 32-bit wrapping arithmetic as on the Nuon (long = 32 bits).
#include "vlm2_feed.h"

namespace vlm2 {
namespace {

int32_t Wrap(int64_t v) { return int32_t(uint32_t(uint64_t(v))); }
int32_t Imul16(int32_t a, int32_t b) { return int32_t(int16_t(a)) * int32_t(int16_t(b)); }
int32_t Wmul(int32_t x, int32_t w) {
  return Wrap(int64_t(uint32_t(Imul16(w, x >> 15)) << 15) + Imul16(w, int32_t((uint32_t(x) << 17) >> 17)));
}

// 256-point decimation-in-time FFT with the Jaguar DSP's twiddle recurrence; mag = |re| + |im| of bins 0..127.
void IanFft(const int32_t* in, int32_t* mag) {
  static const int32_t kStepC[8] = {-256, 0, 0xB5, 0xEC, 0xFB, 0xFF, 0xFF, 0x100};
  static const int32_t kStepS[8] = {0, -255, -181, -98, -50, -25, -13, -6};
  int32_t re[256], im[256];
  for (int i = 0; i < 256; ++i) {
    int r = 0;
    for (int b = 0; b < 8; ++b) r |= ((i >> b) & 1) << (7 - b);
    re[i] = in[r];
    im[i] = 0;
  }
  for (int stage = 1; stage <= 8; ++stage) {
    int32_t c = 0x100, s = 0;
    const int32_t sc = kStepC[stage - 1], ss = kStepS[stage - 1];
    const int span = 1 << stage, half = span >> 1;
    for (int j = 0; j < half; ++j) {
      for (int q = j; q < 256; q += span) {
        const int p = q + half;
        const int32_t tr = Wrap(int64_t(Wmul(re[p], c)) - Wmul(im[p], s)) >> 8;
        const int32_t ti = Wrap(int64_t(Wmul(im[p], c)) + Wmul(re[p], s)) >> 8;
        const int32_t qr = re[q], qi = im[q];
        re[p] = Wrap(int64_t(qr) - tr);
        im[p] = Wrap(int64_t(qi) - ti);
        re[q] = Wrap(int64_t(qr) + tr);
        im[q] = Wrap(int64_t(qi) + ti);
      }
      const int32_t c0 = c;
      c = (Imul16(c, sc) - Imul16(s, ss)) >> 8;
      s = (Imul16(s, sc) + Imul16(c0, ss)) >> 8;
    }
  }
  auto abs32 = [](int32_t v) { return v < 0 ? Wrap(-int64_t(v)) : v; };
  for (int i = 0; i < 128; ++i) mag[i] = Wrap(int64_t(abs32(re[i])) + abs32(im[i]));
}

int32_t Mono12(int16_t l, int16_t r) { return ((int32_t(l) >> 4) + (int32_t(r) >> 4)) >> 1; }

}  // namespace

void Feed::Push(const int16_t* lr, size_t frames) {
  for (size_t i = 0; i < frames; ++i) {
    const int k = int(written_ & (kHist - 1));
    l_[k] = lr[i * 2];
    r_[k] = lr[i * 2 + 1];
    ++written_;
  }
}

void Feed::Step(int per_field, Field& out) {
  if (per_field > 2048) per_field = 2048;
  if (per_field < 128) per_field = 128;
  const int64_t play = written_;
  auto at = [&](int64_t i) { return int(i & (kHist - 1)); };
  int32_t a = 0, b = 0;
  for (int64_t i = play - per_field; i < play; ++i) {
    const int32_t l = l_[at(i)], r = r_[at(i)];
    a += l < 0 ? -l : l;
    b += r < 0 ? -r : r;
  }
  // The bass band, over the frames not seen yet.
  if (play - bass_play_ > 4096 || play < bass_play_) bass_play_ = play - per_field;
  int32_t bass = 0;
  for (int64_t i = bass_play_; i < play; ++i) {
    const int32_t m = (int32_t(l_[at(i)]) + r_[at(i)]) * 16;
    lp1_ += (m - lp1_) >> 6;
    lp2_ += (lp1_ - lp2_) >> 6;
    if (i >= play - per_field) bass += (lp2_ < 0 ? -lp2_ : lp2_) >> 4;
  }
  bass_play_ = play;
  int32_t in[256];
  for (int i = 0; i < 256; ++i) {
    const int k = at(play - int64_t(256 - i) * 7);
    in[i] = Mono12(l_[k], r_[k]);
  }
  IanFft(in, out.window);
  for (int i = 0; i < 128; ++i) {
    const int k = at(play - 128 + i);
    out.window[128 + i] = int32_t(uint32_t((int32_t(l_[k]) + r_[k]) >> 1) << 10);
  }
  const int32_t la = bass >> 6, lt = Wrap(int64_t(a) + b) >> 16;
  out.level_a = out.level_b = la < 4 ? 4 : la;
  out.total = lt < 4 ? 4 : lt;
}

}  // namespace vlm2
