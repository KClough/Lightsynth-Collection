// Finding Trip-A-Tron: the folder of its loose files (the one with TRIP1.TOS, its installer) under game\ next to
// the exe, the exe's folder or Private\ up the tree (a few folders deep). Llamatron's registry of its other ST games
// was removed (the Lightsynth Collection's fork, 2026-11-23).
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
  std::string install = "TRIP1.TOS";  // run first, writing `program` into the save folder
  std::filesystem::path source;       // the folder found (empty: not found)
};

// Looks for it. `disk` (--disk) is a folder (or image) to use instead of searching.
Game Find(const std::string& disk);

// The files of a disk image or folder, keyed by upper-case name (root directory only).
std::map<std::string, disk::Bytes> ReadSource(const std::filesystem::path& source, std::string* error);

// Where its saves go: userdata\tripatron.
std::filesystem::path SaveDir(const Game& g, const std::filesystem::path& userdata);

// The folders searched (game\, the exe's folder, Private\ up the tree).
std::vector<std::filesystem::path> SearchRoots();
std::filesystem::path ExeDir();

}  // namespace games
