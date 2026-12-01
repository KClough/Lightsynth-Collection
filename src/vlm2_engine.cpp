// VLM-2 native: the frame loop (see vlm2_engine.h).
#include "vlm2_engine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "vlm2_kernel.h"
#include "vlm2_state.h"

namespace vlm2 {

namespace {
void PutBe(uint8_t* p, uint32_t v) {
  p[0] = uint8_t(v >> 24); p[1] = uint8_t(v >> 16); p[2] = uint8_t(v >> 8); p[3] = uint8_t(v);
}
constexpr uint32_t kTicksPerField = 1500;  // the PE clock (90 kHz) at 60 fields a second
}  // namespace

bool Engine::Load(const std::filesystem::path& firmware, std::string& err) {
  Firmware fw;
  if (!LoadFirmware(firmware, fw, err)) return false;
  if (!ParseBank(fw.bank, bank_, err)) return false;

  work_ = fw.bank;
  // The geometry VLMTick ($805D7F40) writes into the bank header at run time (as recorded, every effect): rows per
  // band, the drawn area (175 x 119: the last column and row are left alone), the view's centre, the window's
  // second half (only its being non-zero matters here: the kernel takes window_be_).
  PutBe(&work_[0x20], 0x00770000);
  PutBe(&work_[0x30], 0x00AF0000);
  PutBe(&work_[0x34], 0x00770000);
  PutBe(&work_[0x3C], 0x7FEF7FEF);
  PutBe(&work_[0x44], 0x8001FBA0);
  pristine_ = work_;
  ctl_ = Control{};
  ctl_.bands = fw.bands;
  beat_ = BeatState{};
  ctx_ = Ctx{};
  ctx_.bank = work_.data();
  ctx_.bank_size = work_.size();
  for (auto& f : fb_) {  // black: Y 0x10, Cr / Cb 0x80
    f.assign(size_t(kFbW) * kFbH * 4, 0);
    for (size_t i = 0; i < f.size(); i += 4) { f[i] = 0x10; f[i + 1] = 0x80; f[i + 2] = 0x80; }
  }
  field_ = frame_ = 0;
  shown_ = 0;
  SetEffect(effect_ < EffectCount() ? effect_ : 0);
  return true;
}

void Engine::SetEffect(int e) {
  if (bank_.effects.empty()) return;
  effect_ = std::clamp(e, 0, EffectCount() - 1);
  // a fresh descriptor (the program animates the working copy from the stored one)
  const auto& fx = bank_.effects[size_t(effect_)];
  for (uint32_t o = fx.desc_off; o + 64 <= work_.size(); o += 64) {
    memcpy(&work_[o], &pristine_[o], 64);
    if (Be32(&pristine_[o + 60]) == 0x800000FF) break;
  }
}

bool Engine::Field() {
  const int per_field = std::clamp(rate / 60, 128, 2048);
  feed_.Step(per_field, last_);
  ++field_;
  const uint32_t now = field_ * kTicksPerField;
  struct Pick { uint32_t* rng; } pick{&rng_};
  VlmBeat(
      ctl_, beat_, last_.level_a, last_.level_b, last_.total, [](void* t) { return *static_cast<uint32_t*>(t); },
      const_cast<uint32_t*>(&now),
      [](void* p, int32_t n) {
        uint32_t& r = *static_cast<Pick*>(p)->rng;
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        return n > 0 ? int32_t(r % uint32_t(n)) : 0;
      },
      &pick);
  if (beat_.gain < 4) beat_.gain = 4;
  if (beat_.change_to >= 0) {
    SetEffect(beat_.change_to);
    beat_.change_to = -1;
  }
  hd_fresh_ = false;
  if (field_ % 3) {
    // between frames: the HD preview two thirds of the way, then the frame itself
    if (hd_ && hd_steps_ > 1 && !list_.cmds.empty()) {
      for (HdRenderer* r : {hd_, mirror_}) {
        if (!r) continue;
        if (phase_ == 0) r->Preview(prev_list_, list_, 2.0 / 3);
        else r->Render(list_);
      }
      ++phase_;
      hd_fresh_ = true;
    }
    return false;
  }

  // VLMTick: the controller on the last tick's samples, then the new window in
  const auto& fx = bank_.effects[size_t(effect_)];
  size_t desc_bytes = 0;
  for (uint32_t o = fx.desc_off; o + 64 <= work_.size(); o += 64) {
    desc_bytes += 64;
    if (Be32(&work_[o + 60]) == 0x800000FF) break;
  }
  const uint32_t clocks[2] = {now, now};
  ControllerTick(ctl_, fx.program, &work_[fx.desc_off], desc_bytes, stick_x_, stick_y_, clocks);
  for (int i = 0; i < 128; ++i) {
    const int32_t raw = last_.window[i];
    ctl_.audio[kAudRaw + i] = raw;
    const int64_t s = int64_t(raw) * beat_.gain;
    ctl_.audio[kAudScaled + i] = int32_t(s / 8);  // C division (truncating), as the PE
  }
  for (int i = 0; i < 512; ++i) PutBe(&audio_be_[i * 4], uint32_t(ctl_.audio[i]));
  for (int i = 0; i < 128; ++i) PutBe(&window_be_[i * 4], uint32_t(last_.window[128 + i]));

  frame_ = (frame_ + 1) & 0x7FFF;
  const int dst = (shown_ + 1) % 3;
  KernelJob job;
  job.effect = uint32_t(effect_);
  job.frame = frame_;
  job.audio = audio_be_;
  job.window_hi = window_be_;
  job.src = Frame{fb_[shown_].data(), kFbW};
  job.dst = Frame{fb_[dst].data(), kFbW};
  std::swap(prev_list_, list_);  // previews go from the last frame's commands to these
  list_.Clear();
  ctx_.hd = hd_ ? &list_ : nullptr;
  RunJob(ctx_, job);
  ctx_.hd = nullptr;
  if (hd_) {
    phase_ = 0;
    for (HdRenderer* r : {hd_, mirror_}) {
      if (!r) continue;
      if (hd_steps_ > 1) r->Preview(prev_list_, list_, 1.0 / 3);  // the frame itself two fields on
      else r->Render(list_);
    }
    hd_fresh_ = true;
  }
  shown_ = dst;
  return true;
}

void Engine::PictureRgb(uint8_t* rgb) const {
  const uint8_t* p = Picture();
  auto cl = [](double v) { return v < 0 ? 0.0 : v > 1 ? 1.0 : v; };
  for (int y = 0; y < kViewH; ++y)
    for (int x = 0; x < kViewW; ++x) {
      const uint8_t* s = &p[(y * kFbW + x) * 4];
      const double Y = cl((s[0] - 16) / 219.0), cr = cl((s[1] - 16) / 224.0) - 0.5, cb = cl((s[2] - 16) / 224.0) - 0.5;
      const double c[3] = {Y + 1.402 * cr, Y - 0.34413 * cb - 0.714136 * cr, Y + 1.772 * cb};
      for (int i = 0; i < 3; ++i) rgb[(y * kViewW + x) * 3 + i] = uint8_t(std::lround(cl(c[i]) * 255.0));
    }
}

}  // namespace vlm2
