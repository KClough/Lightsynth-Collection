// kml.h - Trip-A-Tron's KML (its own language, Jeff Minter 1988) written by us: a compiler from text to the words
// TRIP.PRG runs, and the bank in memory our programs go into (2026-11-23; tools\kml.py = the same in Python, and a
// disassembler: `python tools/kml.py <ram dump> dis <bank.KML>`).
//
// The bank (a .KML file is its image; in RAM at $3C4DC, 8916 bytes):
//   +$0000  programs, one after another, each ended by $FFFF. A statement = the command's number (its place in
//           TRIP.PRG's name table) and its arguments, a word each: a 14-bit signed constant ($0000-$3FFF),
//           $4000|n letter variable A..Z, $8000|n system variable (the name table's order; GA..GZ = 24..49),
//           $C000|byte a binary constant (]00001111).
//   +$1F40  129 longs: where each program starts (in RAM: addresses), then the end of the last.
//   +$2156  a word per ST scancode: the key's program (0-based; >= 128 none).
// The interpreter finds a program through the pointer table, so ours sit in the free space before it with the
// table's last slots pointing at them; the demos' own programs stay where they are.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace kml {

constexpr uint32_t kBank = 0x3C4DC, kPointers = 0x1F40, kKeys = 0x2156, kBankSize = 8916;
constexpr uint32_t kCommandNames = 0x3EE74;   // TRIP.PRG text $2ED74: "NAME <argc>" $FF ...
constexpr uint32_t kVariableNames = 0x3F3C3;  // text $2F2C3: names $FF-separated; their addresses follow at $3F4BA

struct Names {
  std::vector<std::string> commands;
  std::vector<int> argc;
  std::vector<std::string> variables;
  bool ok() const { return commands.size() > 100 && variables.size() > 50; }
};
Names ReadNames(const uint8_t* ram);

struct Program {
  std::string name;
  std::vector<uint16_t> words;   // without the $FFFF
};

// Compiles KML text: "#name" starts a program; a statement a line ("COMMAND arg, arg"; ";" starts a comment);
// arguments: numbers, letters, ]binary, system variable names, "@name" = that program's number (programs are
// numbered first_number, first_number + 1 ... in the order written). False + *error on a mistake.
bool Compile(const std::string& text, const Names& names, int first_number, std::vector<Program>* out,
             std::string* error);

}  // namespace kml
