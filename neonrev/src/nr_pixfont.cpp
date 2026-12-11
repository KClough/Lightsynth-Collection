// nr_pixfont.cpp - see nr_pixfont.h. The glyphs are the Lightsynth Collection's pixfont.cpp (src/;
// keep the table alike); the drawing as neon\src\neon_pixfont.cpp (lit pixels as filled runs, the glow as soft
// squares behind them), but into a list of coloured triangles the d3d9 proxy draws over the game's frame.
#include "nr_pixfont.h"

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

uint32_t Argb(float r, float g, float b, float a) {   // (D3DCOLOR)
  auto byte = [](float v) { return uint32_t(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
  return byte(a) << 24 | byte(r) << 16 | byte(g) << 8 | byte(b);
}

std::vector<Vertex> g_verts;

void Quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c) {   // in order
  const Vertex v[4] = {{x0, y0, 0.f, 1.f, c}, {x1, y1, 0.f, 1.f, c}, {x2, y2, 0.f, 1.f, c}, {x3, y3, 0.f, 1.f, c}};
  g_verts.insert(g_verts.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
}
void Box(float x0, float y0, float x1, float y1, uint32_t c) { Quad(x0, y0, x1, y0, x1, y1, x0, y1, c); }
void Line(float x0, float y0, float x1, float y1, float width, uint32_t c) {
  const float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
  if (len <= 0.f) return;
  const float nx = -dy / len * width / 2, ny = dx / len * width / 2;
  Quad(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
}

}  // namespace

void BeginFrame() { g_verts.clear(); }
void EndFrame() {}
const std::vector<Vertex>& Vertices() { return g_verts; }

void Rect(float x, float y, float w, float h, Col c, float a) { Box(x, y, x + w, y + h, Argb(c.r, c.g, c.b, a)); }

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
  const uint32_t core = Argb(c.r * 0.6f + 0.43f, c.g * 0.6f + 0.43f, c.b * 0.6f + 0.43f, a);
  // glow only where it shows (titles, headings, the selection): it is the costly part
  const bool glows = glow >= 0.5f;
  const uint32_t halo = Argb(c.r, c.g, c.b, std::min(1.f, 0.10f * a * glow));
  for (char ch : s) {
    auto it = gl.find(ch);
    const float yc = y + (Descends(ch) ? kDescent : 0) * unit;
    if (it != gl.end()) {
      for (int r = 0; r < 7; ++r) {
        for (int k = 0; k < 5;) {   // runs of lit pixels along the row
          if (it->second[r * 5 + k] != '#') { ++k; continue; }
          int e = k;
          while (e < 5 && it->second[r * 5 + e] == '#') ++e;
          if (glows) Box(x0 + k * unit - unit, yc + r * unit - unit, x0 + e * unit + unit, yc + (r + 1) * unit + unit, halo);
          Box(x0 + k * unit, yc + r * unit, x0 + (e - 0.08f) * unit, yc + (r + 0.92f) * unit, core);
          k = e;
        }
      }
    }
    x0 += unit * 6;
  }
}

void Glow(float x0, float y0, float x1, float y1, float width, Col c, float a, float glow) {
  Line(x0, y0, x1, y1, width * glow, Argb(c.r, c.g, c.b, a * 0.18f));
  Line(x0, y0, x1, y1, std::max(1.f, width * 1.6f), Argb(c.r * 0.5f + 0.5f, c.g * 0.5f + 0.5f, c.b * 0.5f + 0.5f, a));
}

}  // namespace pixfont

