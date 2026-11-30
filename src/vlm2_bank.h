// VLM-2 native: the effect bank (MoparStephen's notes, docs/technical-notes.md "Effect bank" / "Record types" /
// "Parameter programs"). Offsets are from the bank start; all words big-endian.
//   +0x04 effect count, +0x10 load table (renderer routines: code -> MPE2 IRAM, data -> DTRAM), +0x14 effect table:
//   per effect {descriptor offset, program offset, category flags, 0}.
//   Descriptor = 64-byte records, the last word the tag TTTT.VVOO (OO = renderer routine, TTTT bits 4-6 = audio blocks
//   it loads), ended by a record whose tag is 0x800000FF. Program = 16-byte ops {w0, w1, w2, dest}, ended by
//   0xFFFFFFFF.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace vlm2 {

struct Record {
  uint32_t w[16] = {};
  uint32_t Tag() const { return w[15]; }
  uint16_t Type() const { return uint16_t(w[15] >> 16); }
  uint8_t Routine() const { return uint8_t(w[15]); }
};

struct Op {
  uint32_t w[4] = {};
  uint8_t Code() const { return uint8_t(w[0]); }
};

struct Effect {
  uint32_t desc_off = 0, prog_off = 0;
  uint8_t flags = 0;  // kvlm*Bit: 1 Fast, 2 Overdriven, 4 Ambient, 8 MultiColor, 0x10 RAQ1, 0x20 RAQ1x, 0x40 RAQ2, 0x80 Classic
  std::vector<Record> records;  // the descriptor as stored (the program rewrites a working copy every frame)
  std::vector<Op> program;
};

struct Routine {  // load table entry
  uint32_t code_off = 0, code_dest = 0, code_size = 0, data_off = 0, data_dest = 0, data_size = 0;
};

struct Bank {
  std::vector<uint8_t> bytes;
  std::vector<Effect> effects;
  std::vector<Routine> routines;
  uint32_t U32(uint32_t off) const;
};

bool ParseBank(const std::vector<uint8_t>& bytes, Bank& bank, std::string& err);

}  // namespace vlm2
