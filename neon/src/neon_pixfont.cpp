// neon_pixfont.cpp - see neon_pixfont.h. The glyphs are the Lightsynth Collection's pixfont.cpp (src/;
// keep the table alike); the drawing is ImGui's: lit pixels as filled runs, the glow as soft squares behind them.
#include "neon_pixfont.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace pixfont {
namespace {

// 35 characters a glyph: 7 rows of 5, '#' lit.
const std::map<char, std::string>& Glyphs() {
  static std::map<char, std::string> g;
  if (!g.empty()) return g;
  const std::pair<char, const char*> src[] = {
      {'A', ".###.#...##...#######...##...##...#"}, {'B', "####.#...##...#####.#...##...#####."},
      {'C', ".#####....#....#....#....#.....####"}, {'D', "####.#...##...##...##...##...#####."},
      {'E', "######....#....####.#....#....#####"}, {'F', "######....#....####.#....#....#...."},
      {'G', ".#####....#....#.####...##...#.###."}, {'H', "#...##...##...#######...##...##...#"},
      {'I', "#####..#....#....#....#....#..#####"}, {'J', "..###...#....#....#....##..#..##..."},
      {'K', "#...##..#.#.#..##...#.#..#..#.#...#"}, {'L', "#....#....#....#....#....#....#####"},
      {'M', "#...###.###.#.##.#.##...##...##...#"}, {'N', "#...###..##.#.##..###...##...##...#"},
      {'O', ".###.#...##...##...##...##...#.###."}, {'P', "####.#...##...#####.#....#....#...."},
      {'Q', ".###.#...##...##...##.#.##..#..##.#"}, {'R', "####.#...##...#####.#.#..#..#.#...#"},
      {'S', ".#####....#.....###.....#....#####."}, {'T', "#####..#....#....#....#....#....#.."},
      {'U', "#...##...##...##...##...##...#.###."}, {'V', "#...##...##...##...##...#.#.#...#.."},
      {'W', "#...##...##...##.#.##.#.###.###...#"}, {'X', "#...##...#.#.#...#...#.#.#...##...#"},
      {'Y', "#...##...#.#.#...#....#....#....#.."}, {'Z', "#####....#...#...#...#...#....#####"},
      {'0', ".###.#...##..###.#.###..##...#.###."}, {'1', "..#...##....#....#....#....#...###."},
      {'2', ".###.#...#....#...#...#...#...#####"}, {'3', "####.....#....#.###.....#....#####."},
      {'4', "...#...##..#.#.#..#.#####...#....#."}, {'5', "######....####.....#....##...#.###."},
      {'6', ".###.#....#....####.#...##...#.###."}, {'7', "#####....#...#...#...#....#....#..."},
      {'8', ".###.#...##...#.###.#...##...#.###."}, {'9', ".###.#...##...#.####....#....#.###."},
      {'-', "...............#####..............."}, {'.', "................................#.."},
      {':', ".......#..............#............"}, {'!', "..#....#....#....#....#.........#.."},
      {'\'', "..#....#..........................."}, {'/', "....#...#....#...#....#...#....#..."},
      {'<', "...#...#...#...#.....#.....#.....#."}, {'>', ".#.....#.....#.....#...#...#...#..."},
      {'(', "..#...#...#....#....#.....#.....#.."}, {')', "..#.....#.....#....#....#...#...#.."},
      {',', "..........................##..##..."}, {'"', ".#.#..#.#.........................."},
      {'=', "..........#####.....#####.........."}, {'%', "##...##..#...#...#...#...#..##...##"},
      {'_', "..............................#####"}, {'+', ".......#....#..#####..#....#......."},
      {'?', ".###.#...#....#...#...#.........#.."}, {'\\', "#.....#....#.....#.....#....#.....#"},
      {'&', ".##..#..#..##...#...#.#.##..#..##.#"}, {'^', "..#...#.#.#...#...................."},
      // lower case (setup help: Steam launch options are case-sensitive) and the shell's $ { } @
      {'a', "...........###.....#.#####...#.####"}, {'b', "#....#....####.#...##...##...#####."},
      {'c', "...........#####....#....#.....####"}, {'d', "....#....#.#####...##...##...#.####"},
      {'e', "...........###.#...#######.....###."}, {'f', "..##..#....#...####..#....#....#..."},
      {'g', "......#####...##...#.####....#.###."}, {'h', "#....#....####.#...##...##...##...#"},
      {'i', "..#........##....#....#....#...###."}, {'j', "...#.........##....#....##..#..##.."},
      {'k', "#....#....#..#.#.#..##...#.#..#..#."}, {'l', ".##....#....#....#....#....#...###."},
      {'m', "..........##.#.#.#.##.#.##.#.##.#.#"}, {'n', "..........####.#...##...##...##...#"},
      {'o', "...........###.#...##...##...#.###."}, {'p', ".....####.#...##...#####.#....#...."},
      {'q', "......#####...##...#.####....#....#"}, {'r', "..........#.##.##..##....#....#...."},
      {'s', "...........#####.....###.....#####."}, {'t', ".#....#...####..#....#....#..#..##."},
      {'u', "..........#...##...##...##..##.##.#"}, {'v', "..........#...##...##...#.#.#...#.."},
      {'w', "..........#...##.#.##.#.##.#.#.#.#."}, {'x', "..........#...#.#.#...#...#.#.#...#"},
      {'y', ".....#...##...##...#.####....#.###."}, {'z', "..........#####...#...#...#...#####"},
      {'$', "..#...#####.#...###...#.#####...#.."}, {'{', "...##..#....#..##.....#....#.....##"},
      {'}', "##.....#....#.....##..#....#..##..."}, {'@', ".###.#...##.####.#.##.####.....####"},
  };
  for (const auto& [c, s] : src) {
    std::string v(s);
    v.resize(35, '.');
    g[c] = v;
  }
  // added for the settings menus (row by row)
  auto add = [&](char c, std::initializer_list<const char*> r) {
    std::string v;
    for (const char* line : r) v += line;
    v.resize(35, '.');
    g[c] = v;
  };
  add(';', {".....", "..#..", ".....", ".....", "..#..", ".#...", "....."});
  add('[', {".###.", ".#...", ".#...", ".#...", ".#...", ".#...", ".###."});
  add(']', {".###.", "...#.", "...#.", "...#.", "...#.", "...#.", ".###."});
  add('|', {"..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."});
  add('*', {".....", "#.#.#", ".###.", "#####", ".###.", "#.#.#", "....."});
  add('#', {".#.#.", ".#.#.", "#####", ".#.#.", "#####", ".#.#.", ".#.#."});
  add(kFolded, {".#...", ".##..", ".###.", ".####", ".###.", ".##..", ".#..."});
  add(kOpen, {".....", "#####", ".###.", "..#..", ".....", ".....", "....."});
  // lower case with descenders (drawn kDescent rows lower: x-height in rows 0-4, the tail in 5-6)
  add('g', {".####", "#...#", "#...#", "#...#", ".####", "....#", ".###."});
  add('p', {"####.", "#...#", "#...#", "#...#", "####.", "#....", "#...."});
  add('q', {".####", "#...#", "#...#", "#...#", ".####", "....#", "....#"});
  add('y', {"#...#", "#...#", "#...#", "#...#", ".####", "....#", ".###."});
  return g;
}

constexpr int kDescent = 2;
bool Descends(char c) { return c == 'g' || c == 'p' || c == 'q' || c == 'y'; }

ImU32 Rgba(float r, float g, float b, float a) {
  return ImGui::ColorConvertFloat4ToU32(ImVec4(std::clamp(r, 0.f, 1.f), std::clamp(g, 0.f, 1.f), std::clamp(b, 0.f, 1.f),
                                               std::clamp(a, 0.f, 1.f)));
}

// The draw lists: ImGui's renderer here has 16-bit indices and no vertex offsets, so a list holds at most 65535
// vertices. Drawing moves on to another full-screen, input-less window's list before that.
int g_list = 0;
bool g_in_window = false;
ImDrawList* List() {
  ImDrawList* dl = g_in_window ? ImGui::GetWindowDrawList() : nullptr;
  if (dl && dl->VtxBuffer.Size < 48000) return dl;
  if (g_in_window) ImGui::End();
  const ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(io.DisplaySize);
  constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoFocusOnAppearing |
                                      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
  char name[32];
  std::snprintf(name, sizeof name, "##pixfont%d", g_list++);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
  ImGui::Begin(name, nullptr, kFlags);
  ImGui::PopStyleVar(2);
  g_in_window = true;
  return ImGui::GetWindowDrawList();
}

}  // namespace

void BeginFrame() {
  g_list = 0;
  g_in_window = false;
}
void EndFrame() {
  if (g_in_window) ImGui::End();
  g_in_window = false;
}

void Rect(float x, float y, float w, float h, Col c, float a) {
  List()->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), Rgba(c.r, c.g, c.b, a));
}

bool HasGlyph(char c) { return Glyphs().count(c) != 0; }

float TextWidth(const std::string& s, float unit) { return s.empty() ? 0.f : (s.size() * 6 - 1) * unit; }

void Text(const std::string& str, float x, float y, float unit, Col c, float a, int align, float glow) {
  if (a <= 0.f) return;
  std::string s = str;
  const auto& gl = Glyphs();
  for (char& ch : s)
    if (!gl.count(ch)) ch = char(std::toupper(static_cast<unsigned char>(ch)));
  const float w = TextWidth(s, unit);
  float x0 = align == 0 ? x - w / 2 : align > 0 ? x - w : x;
  const ImU32 core = Rgba(c.r * 0.6f + 0.43f, c.g * 0.6f + 0.43f, c.b * 0.6f + 0.43f, a);
  // glow only where it shows (titles, headings, the selection): it is the costly part
  const bool glows = glow >= 0.5f;
  const ImU32 halo = Rgba(c.r, c.g, c.b, std::min(1.f, 0.10f * a * glow));
  for (char ch : s) {
    auto it = gl.find(ch);
    const float yc = y + (Descends(ch) ? kDescent : 0) * unit;
    if (it != gl.end()) {
      for (int r = 0; r < 7; ++r) {
        for (int k = 0; k < 5;) {   // runs of lit pixels along the row
          if (it->second[r * 5 + k] != '#') { ++k; continue; }
          int e = k;
          while (e < 5 && it->second[r * 5 + e] == '#') ++e;
          ImDrawList* dl = List();
          if (glows)
            dl->AddRectFilled(ImVec2(x0 + k * unit - unit, yc + r * unit - unit),
                              ImVec2(x0 + e * unit + unit, yc + (r + 1) * unit + unit), halo);
          dl->AddRectFilled(ImVec2(x0 + k * unit, yc + r * unit), ImVec2(x0 + (e - 0.08f) * unit, yc + (r + 0.92f) * unit),
                            core);
          k = e;
        }
      }
    }
    x0 += unit * 6;
  }
}

void Glow(float x0, float y0, float x1, float y1, float width, Col c, float a, float glow) {
  ImDrawList* dl = List();
  dl->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), Rgba(c.r, c.g, c.b, a * 0.18f), width * glow);
  dl->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), Rgba(c.r * 0.5f + 0.5f, c.g * 0.5f + 0.5f, c.b * 0.5f + 0.5f, a),
              std::max(1.f, width * 1.6f));
}

}  // namespace pixfont
