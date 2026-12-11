// nr_settings.h - Neon Rev's settings for its menu: neonrev.txt next to GridRunnerRev_PC.exe, "key = value" lines
// with '#' comments, as the Lightsynth Collection's programs keep theirs (neon\src\neon_settings.h; keep alike).
// Written with the defaults when missing; a change is saved at once (comments and unknown keys kept). The proxy's
// own LoadSettings reads the same file into its globals (after each Save, and when the file changes on disk).
#pragma once

#include <filesystem>
#include <string>

namespace nr_settings {

void Load(const std::filesystem::path& path);
std::string Str(const std::string& key, const std::string& def);
double Num(const std::string& key, double def);
void Save(const std::string& key, const std::string& value);
int Version();   // + 1 at each Save

}  // namespace nr_settings
