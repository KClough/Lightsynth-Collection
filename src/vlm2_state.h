// VLM-2 native: a renderer job recorded by build\vlm2rec.exe --state (tools/vlm2rec.cpp SaveState) - what MPE2 was
// given for one frame. State N + its framebuffers -> the frame finished in state N+1 (Finished()).
#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>

namespace vlm2 {

constexpr int kFbW = 360, kFbH = 240;  // VLM-2's framebuffers: 360 wide, 32bpp YCrCb (bytes Y Cr Cb -)
constexpr int kViewW = 176, kViewH = 120;  // what it draws (the top left)

struct State {
  uint32_t field = 0, pe_frame = 0, effect = 0;
  uint32_t fb_base = 0, fb_size = 0, fb_count = 0, fb_finished = 0;
  uint32_t packet[4] = {};          // target fb, audio buffer, bank, frame << 16 | effect
  std::vector<uint8_t> header;      // bank header, 0x80 (+0x20..+0x47: runtime geometry the kernel reads)
  std::vector<uint8_t> audio;       // 0x800: scaled / raw / slew spectra, levels, envelopes, beat channels
  std::vector<uint8_t> descriptor;  // the effect's records as the controller left them this frame
  std::vector<uint8_t> dtram;       // MPE2 DTRAM $20100000..+0x1000 (palette etc., before this frame)
  std::vector<std::vector<uint8_t>> fbs;  // fb_count buffers, kFbW * kFbH * 4
  std::vector<uint8_t> window;      // version 2: the sample window (0x400; the second half = header +0x44)

  int IndexOf(uint32_t addr) const {  // which buffer an address is
    return fb_size ? int((addr - fb_base) / fb_size) : -1;
  }
  const std::vector<uint8_t>& Finished() const { return fbs[size_t(IndexOf(fb_finished))]; }
};

bool LoadState(const std::filesystem::path& p, State& s);

}  // namespace vlm2
