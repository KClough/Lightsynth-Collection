// VLM-2 native: reading vlm2rec --state files (see vlm2_state.h).
#include "vlm2_state.h"

#include <cstring>
#include <fstream>

namespace vlm2 {

bool LoadState(const std::filesystem::path& p, State& s) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  uint32_t h[14];
  if (!f.read(reinterpret_cast<char*>(h), sizeof h) || h[0] != 0x54533256 || h[1] < 1 || h[1] > 2) return false;
  s = State{};
  s.field = h[2]; s.pe_frame = h[3]; s.effect = h[4];
  s.fb_base = h[5]; s.fb_size = h[6]; s.fb_count = h[7]; s.fb_finished = h[8];
  const uint32_t nrec = h[9];
  memcpy(s.packet, &h[10], sizeof s.packet);
  if (nrec > 32 || s.fb_count == 0 || s.fb_count > 8) return false;
  auto block = [&](std::vector<uint8_t>& v, size_t n) {
    v.resize(n);
    return bool(f.read(reinterpret_cast<char*>(v.data()), std::streamsize(n)));
  };
  if (!block(s.header, 0x80) || !block(s.audio, 0x800) || !block(s.descriptor, nrec * 64) || !block(s.dtram, 0x1000))
    return false;
  s.fbs.resize(s.fb_count);
  for (auto& fb : s.fbs)
    if (!block(fb, size_t(kFbW) * kFbH * 4)) return false;
  if (h[1] >= 2 && !block(s.window, 0x400)) return false;
  const int fin = s.IndexOf(s.fb_finished);
  return fin >= 0 && fin < int(s.fb_count);
}

}  // namespace vlm2
