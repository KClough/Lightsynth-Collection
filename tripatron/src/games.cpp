// games.cpp - see games.h.
#include "games.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <vector>

#include "log.h"

namespace fs = std::filesystem;

namespace games {
namespace {

std::string Upper(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::toupper(c)); });
  return s;
}

// The files under a root, a few folders deep.
void Walk(const fs::path& root, std::vector<fs::path>* out) {
  std::error_code ec;
  if (!fs::is_directory(root, ec)) return;
  std::vector<fs::path> here;
  for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
       it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (ec) break;
    if (it.depth() > 3) {
      it.disable_recursion_pending();
      continue;
    }
    if (it->is_regular_file(ec)) here.push_back(it->path());
  }
  std::sort(here.begin(), here.end());
  out->insert(out->end(), here.begin(), here.end());
}

}  // namespace

fs::path ExeDir() {
  const char* base = SDL_GetBasePath();
  return base ? fs::path(base) : fs::current_path();
}

std::vector<fs::path> SearchRoots() {
  std::vector<fs::path> roots = {ExeDir() / "game", ExeDir()};
  for (fs::path p = ExeDir(); !p.empty(); p = p.parent_path()) {
    roots.push_back(p / "Private");
    if (p == p.parent_path()) break;
  }
  return roots;
}

std::map<std::string, disk::Bytes> ReadSource(const fs::path& source, std::string* error) {
  std::map<std::string, disk::Bytes> files;
  std::error_code ec;
  if (fs::is_directory(source, ec)) {
    for (const auto& e : fs::directory_iterator(source, ec))
      if (e.is_regular_file()) files[Upper(e.path().filename().string())] = disk::ReadHostFile(e.path().string());
    return files;
  }
  std::string err;
  disk::Bytes image = disk::LoadImage(source.string(), &err);
  if (image.empty() && error) *error = err.empty() ? "can't read the disk image" : err;
  return disk::ReadFiles(image);
}

Game Find(const std::string& disk) {
  Game g;
  if (!disk.empty()) {
    g.source = disk;
    LOG("%s: %s (--disk)", g.name.c_str(), disk.c_str());
    return g;
  }
  std::vector<fs::path> files;
  for (const fs::path& root : SearchRoots()) Walk(root, &files);
  for (const fs::path& f : files)
    if (Upper(f.filename().string()) == g.install) {
      g.source = f.parent_path();
      break;
    }
  LOG("%s (%s): %s", g.name.c_str(), g.program.c_str(), g.source.empty() ? "not found" : g.source.string().c_str());
  return g;
}

fs::path SaveDir(const Game& g, const fs::path& userdata) { return userdata / g.id; }

}  // namespace games
