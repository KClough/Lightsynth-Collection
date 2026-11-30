// VLM-2 native: what feeds VLM-2 each video field - the 2 x 128 word sample window the controller reads (on the N501
// the BIOS audio DSP fills it) and the levels for VlmBeat (the DSP's "CD Beat" reports). Neither is known from the
// player, so this follows MoparStephen's VLM-2 runner (github.com/MoparStephen/VLM2-Nuon, shim/vlm2run.c
// feed_audio / spectrum_at / ian_fft, MIT; his FFT is a port of VLM_PC's ianfft.c, the Jaguar VLM's DSP FFT), window
// mode 1, default shifts:
//  - first half: 128 magnitudes |re| + |im| of a 256-point fixed-point FFT over every 7th frame, mono 12-bit;
//  - second half: the newest 128 frames, mono, << 10;
//  - levels: A = B = a bass band (two one-pole low-passes, ~110 Hz at 44.1 kHz) summed over the field >> 6;
//    total = sum |L| + |R| over the field >> 16; each at least 4 (keeps the AGC out of its silence trap).
// Validated against the runner (vlm2rec --vbeat window.bin + the levels VLMBeat got; vlm2test --feed).
#pragma once
#include <cstdint>
#include <vector>

namespace vlm2 {

class Feed {
 public:
  // Frames as they arrive (16-bit stereo, interleaved). The runner keeps the newest 16384.
  void Push(const int16_t* lr, size_t frames);
  // One field: `per_field` frames (rate / 60, 128..2048) end at the newest pushed frame.
  struct Field {
    int32_t window[256];
    int32_t level_a, level_b, total;
  };
  void Step(int per_field, Field& out);
  // Tests: the bass filter as the runner had it after a field (its lp1, lp2, bassPlay).
  void SetBass(int32_t lp1, int32_t lp2, int64_t bass_play) { lp1_ = lp1; lp2_ = lp2; bass_play_ = bass_play; }

 private:
  static constexpr int kHist = 16384;
  int16_t l_[kHist] = {}, r_[kHist] = {};
  int64_t written_ = 0;  // frames pushed
  int64_t bass_play_ = 0;
  int32_t lp1_ = 0, lp2_ = 0;
};

}  // namespace vlm2
