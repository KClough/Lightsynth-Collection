// VLM-2 native: parsing the effect bank (see vlm2_bank.h).
#include "vlm2_bank.h"

#include "vlm2_firmware.h"

namespace vlm2 {

uint32_t Bank::U32(uint32_t off) const { return off + 4 <= bytes.size() ? Be32(&bytes[off]) : 0; }

bool ParseBank(const std::vector<uint8_t>& bytes, Bank& bank, std::string& err) {
  bank = Bank{};
  bank.bytes = bytes;
  const uint32_t count = bank.U32(4), lt = bank.U32(0x10), et = bank.U32(0x14);
  if (!count || count > 160 || !lt || !et || et + count * 16 > bytes.size()) { err = "not a VLM-2 effect bank"; return false; }
  for (uint32_t o = lt; o + 32 <= bytes.size() && bank.U32(o + 4) == 0x20300000; o += 32)
    bank.routines.push_back({bank.U32(o), bank.U32(o + 4), bank.U32(o + 8), bank.U32(o + 16), bank.U32(o + 20),
                             bank.U32(o + 24)});
  for (uint32_t e = 0; e < count; ++e) {
    Effect fx;
    fx.desc_off = bank.U32(et + e * 16);
    fx.prog_off = bank.U32(et + e * 16 + 4);
    fx.flags = uint8_t(bank.U32(et + e * 16 + 8));
    for (uint32_t o = fx.desc_off;; o += 64) {
      if (o + 64 > bytes.size() || fx.records.size() > 32) { err = "effect " + std::to_string(e) + ": no end"; return false; }
      Record r;
      for (int k = 0; k < 16; ++k) r.w[k] = bank.U32(o + k * 4);
      if (r.Tag() == 0x800000FF) break;
      fx.records.push_back(r);
    }
    for (uint32_t o = fx.prog_off; bank.U32(o) != 0xFFFFFFFF; o += 16) {
      if (o + 16 > bytes.size() || fx.program.size() > 256) { err = "effect " + std::to_string(e) + ": no program end"; return false; }
      Op op;
      for (int k = 0; k < 4; ++k) op.w[k] = bank.U32(o + k * 4);
      fx.program.push_back(op);
    }
    bank.effects.push_back(std::move(fx));
  }
  return true;
}

}  // namespace vlm2
