// nr_settings.cpp - see nr_settings.h (neon\src\neon_settings.cpp with Neon Rev's defaults; keep alike).
#include "nr_settings.h"

#include <cstdlib>
#include <fstream>
#include <mutex>
#include <sstream>
#include <vector>

namespace nr_settings {
namespace {

const char kDefaults[] =
    "# Neon Rev settings (the settings menu: Back / Esc). key = value; '#' starts a comment.\n"
    "\n"
    "# How strongly the scenes follow the music, 0-200 %.\n"
    "neon_music = 60\n"
    "\n"
    "# How fast the sticks fly, turn and drift through a scene, 0-1000 %.\n"
    "neon_steer = 100\n"
    "\n"
    "# Change scene by itself: off, or timer (every auto_seconds while music plays; auto_order random or next).\n"
    "auto_change = off\n"
    "auto_seconds = 60\n"
    "auto_order = random\n"
    "\n"
    "# 1 = show the scene's number when it changes.\n"
    "show_scene = 1\n"
    "\n"
    "# Frames a second at most (0 = no limit: Neon steps once a frame, so it runs faster above 60).\n"
    "max_fps = 60\n"
    "\n"
    "# The next start: 1 = a window without a frame covering the monitor (0 = the game's own mode); 1 = wait for the\n"
    "# display (no tearing).\n"
    "borderless = 1\n"
    "vsync = 1\n"
    "\n"
    "# 1 = PlayStation pads read as Xbox pads (Cross = A ...).\n"
    "sony_layout = 1\n";

std::mutex g_mutex;
std::filesystem::path g_path;
std::vector<std::string> g_lines;   // the file as it is, comments included
int g_version = 0;

std::string Trim(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
  return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// The line index holding key (-1: none) and its value.
int Find(const std::string& key, std::string* value) {
  for (size_t i = 0; i < g_lines.size(); ++i) {
    const std::string line = Trim(g_lines[i]);
    if (line.empty() || line[0] == '#') continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos || Trim(line.substr(0, eq)) != key) continue;
    if (value) *value = Trim(line.substr(eq + 1));
    return int(i);
  }
  return -1;
}

void Write() {
  if (g_path.empty()) return;
  std::ofstream f(g_path, std::ios::binary | std::ios::trunc);
  for (const std::string& l : g_lines) f << l << "\n";
}

}  // namespace

void Load(const std::filesystem::path& path) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_path = path;
  g_lines.clear();
  std::ifstream f(path, std::ios::binary);
  std::stringstream text;
  if (f) text << f.rdbuf();
  else text << kDefaults;
  for (std::string line; std::getline(text, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    g_lines.push_back(line);
  }
  if (!f) Write();
}

std::string Str(const std::string& key, const std::string& def) {
  std::lock_guard<std::mutex> lock(g_mutex);
  std::string v;
  return Find(key, &v) >= 0 && !v.empty() ? v : def;
}

double Num(const std::string& key, double def) {
  const std::string v = Str(key, "");
  return v.empty() ? def : std::atof(v.c_str());
}

void Save(const std::string& key, const std::string& value) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const int i = Find(key, nullptr);
  if (i >= 0) g_lines[size_t(i)] = key + " = " + value;
  else g_lines.push_back(key + " = " + value);
  Write();
  ++g_version;
}

int Version() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_version;
}

}  // namespace nr_settings
