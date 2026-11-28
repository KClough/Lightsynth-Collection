// neon_core.xex: the user's dash.xex cut down to what the trimmed Neon reads (Tools/neon_core.py is the reference).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace neon_core {

// The file Neon loads: neon_core.xex in the trimmed build, dash.xex in the full one.
const char* XexName();

// Empty if the file is the one this build needs, else what is wrong (for the user).
std::string Check(const std::filesystem::path& path);

// Trimmed build: cut dash.xex (Blades 2.0.1888) into neon_core.xex. Empty on success, else what went wrong.
std::string Build(const std::vector<uint8_t>& dash, std::vector<uint8_t>& core);

// --neon_install: from dash.xex or a zip holding it (the Internet Archive's "Xbox 360 Dashboard.zip"), write
// <game_dir>\neon_core.xex. Empty on success, else what went wrong.
std::string Install(const std::filesystem::path& source, const std::filesystem::path& game_dir);

// What to tell a user who has no (or the wrong) file.
std::string Help();

std::string Sha256Hex(const uint8_t* data, size_t size);

}  // namespace neon_core
