// The programs this ST machine runs, and finding their files under game\ next to the exe, the exe's folder or
// Private\ up the tree (a few folders deep):
// - Trip-A-Tron (1988): the folder of its loose files, the one with TRIP1.TOS (its installer).
// - Colourspace ST (1986, --program=YAK.PRG): its disk image (.msa / .st with YAK.PRG in the root) or a folder of
//   its files (the one with YAK.PRG); run as it is, no installer.
// Llamatron's registry of its other ST games was removed (the Lightsynth Collection's fork, 2026-11-23).
#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "disk.h"

namespace games {

struct Game {
  std::string id = "tripatron";   // settings keys, the save folder (userdata\tripatron)
  std::string name = "TRIP-A-TRON";
  std::string program = "TRIP.PRG";  // what runs (written by the installer)
  std::string install = "TRIP1.TOS";  // run first, writing `program` into the save folder (empty: none)
  std::filesystem::path source;       // the folder found (empty: not found)
};

// Looks for the program named (--program: TRIP.PRG or YAK.PRG; empty = Trip-A-Tron). `disk` (--disk) is a folder
// (or image) to use instead of searching.
Game Find(const std::string& program, const std::string& disk);

// Colourspace ST rather than Trip-A-Tron.
inline bool IsColourspace(const Game& g) { return g.program == "YAK.PRG"; }

// The files of a disk image or folder, keyed by upper-case name (root directory only).
std::map<std::string, disk::Bytes> ReadSource(const std::filesystem::path& source, std::string* error);

// Where its saves go: userdata\tripatron.
std::filesystem::path SaveDir(const Game& g, const std::filesystem::path& userdata);

// The folders searched (game\, the exe's folder, Private\ up the tree).
std::vector<std::filesystem::path> SearchRoots();
std::filesystem::path ExeDir();

}  // namespace games
