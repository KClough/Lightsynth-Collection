// synth8_hud.cpp - see synth8_hud.h.
#include "synth8_hud.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "pixfont.h"

namespace hud {
namespace {

using pixfont::Col;

std::string Upper(std::string s) {
  for (auto& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

// Cut to fit n characters.
std::string Fit(const std::string& s, size_t n) { return s.size() <= n ? s : s.substr(0, n - 1) + "."; }

void Rect(SDL_Renderer* ren, float x, float y, float w, float h, Col c, float a) {
  SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColorFloat(ren, c.r, c.g, c.b, a);
  const SDL_FRect r{x, y, w, h};
  SDL_RenderFillRect(ren, &r);
}

void Frame(SDL_Renderer* ren, float x, float y, float w, float h, Col c, float a) {
  SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColorFloat(ren, c.r, c.g, c.b, a);
  const SDL_FRect r{x, y, w, h};
  SDL_RenderRect(ren, &r);
}

}  // namespace

void Draw(SDL_Renderer* ren, const SDL_FRect& view, int w, int h, const Inputs& in, float ar, float ag, float ab,
          uint64_t now) {
  if (!in.view) return;
  const play::View& v = *in.view;
  const float side = view.x;                 // the space on each side
  const float u = std::max(1.f, float(h) / 540.f);   // one font pixel
  if (side < 24 * 6 * u * 0.8f) return;      // too narrow for ~19 characters
  const Col accent{ar, ag, ab}, dim{0.45f, 0.45f, 0.5f}, white{1, 1, 1}, grey{0.7f, 0.7f, 0.75f};
  const float line = 11 * u;                 // text line height
  const float pad = side * 0.08f;
  const size_t chars = size_t((side - 2 * pad) / (6 * u));

  // ---- left: the right stick
  {
    const float x0 = pad, pw = side - 2 * pad;
    float y = h * 0.08f;
    pixfont::Text(ren, "RIGHT STICK", x0, y, u, accent, 1.f, -1);
    y += line * 1.6f;
    // the diagram: a ring, four arms lit by their pushes, the stick's dot
    const float r = std::min(pw * 0.3f, h * 0.09f), cx = x0 + pw / 2, cy = y + r + line;
    const int ns = 48;
    for (int i = 0; i < ns; ++i) {
      const float a0 = 6.2831853f * i / ns, a1 = 6.2831853f * (i + 1) / ns;
      pixfont::Beam(ren, cx + r * std::cos(a0), cy + r * std::sin(a0), cx + r * std::cos(a1), cy + r * std::sin(a1),
                    1.5f * u, dim, 0.5f);
    }
    const float ex[4] = {1, -1, 0, 0}, ey[4] = {0, 0, -1, 1};   // right, left, up, down
    for (int d = 0; d < play::kDirs; ++d) {
      const float m = v.m[d];
      pixfont::Beam(ren, cx, cy, cx + ex[d] * r, cy + ey[d] * r, 2 * u, dim, 0.35f);
      if (m > 0.01f) pixfont::Glow(ren, cx, cy, cx + ex[d] * r * m, cy + ey[d] * r * m, 3 * u, accent, 0.9f);
    }
    const float dx = (v.m[play::kRight] - v.m[play::kLeft]) * r, dy = (v.m[play::kDown] - v.m[play::kUp]) * r;
    Rect(ren, cx + dx - 3 * u, cy + dy - 3 * u, 6 * u, 6 * u, v.source == 0 ? dim : white, 1.f);
    y = cy + r + line * 1.2f;
    // who drives it
    const std::string who = v.source == 1 ? "YOU" : v.source == 2 ? "MUSIC" : "NEUTRAL";
    pixfont::Text(ren, who, cx, y, u, v.source == 0 || v.source == 3 ? grey : white, 1.f, 0);
    y += line;
    if (v.source == 3)   // the music waits after the player used the stick
      pixfont::Text(ren, "MUSIC IN " + std::to_string(int(std::ceil(v.music_resume))) + "S", cx, y, u * 0.8f, dim,
                    1.f, 0, 0.f);
    y += line * 1.2f;
    // the four pushes
    for (int d : {play::kRight, play::kLeft, play::kUp, play::kDown}) {
      static const char* arrows[4] = {">", "<", "^", "v"};
      const float m = v.m[d];
      const std::string label = std::string(arrows[d]) + " " + Upper(v.push_names[d] ? v.push_names[d] : "");
      pixfont::Text(ren, label, x0, y, u, m > 0.01f ? white : grey, 1.f, -1, m > 0.01f ? 1.f : 0.f);
      const std::string pct = m > 0.01f ? std::to_string(int(std::lround(m * 100))) + "%" : "-";
      pixfont::Text(ren, pct, x0 + pw, y, u, m > 0.01f ? accent : dim, 1.f, 1);
      y += line;
    }
    y += line * 0.8f;
    pixfont::Text(ren, "SETTINGS", x0, y, u, accent, 1.f, -1);
    y += line * 1.3f;
    // every live setting: value (neutral), a bar lo..hi, the neutral tick
    for (const play::LiveView& l : v.lives) {
      const bool away = l.value != l.neutral;
      const Col c = !l.in_mode ? dim : away ? accent : grey;
      pixfont::Text(ren, Fit(Upper(l.name), chars - 7), x0, y, u, c, 1.f, -1, away ? 1.f : 0.f);
      std::string val = std::to_string(l.value);
      if (away) val += " (" + std::to_string(l.neutral) + ")";
      pixfont::Text(ren, l.in_mode ? val : "-", x0 + pw, y, u, c, 1.f, 1);
      y += line * 0.95f;
      const float bh = 3 * u, span = float(std::max(1, l.hi - l.lo));
      const float fv = std::clamp((l.value - l.lo) / span, 0.f, 1.f), fn = std::clamp((l.neutral - l.lo) / span, 0.f, 1.f);
      Frame(ren, x0, y, pw, bh, dim, 0.6f);
      Rect(ren, x0, y, pw * fv, bh, c, away ? 0.95f : 0.45f);
      Rect(ren, x0 + pw * fn - u * 0.5f, y - 2 * u, u, bh + 4 * u, white, l.in_mode ? 0.9f : 0.3f);
      y += line * 1.05f;
    }
    if (v.queued > 0) pixfont::Text(ren, "KEYS GOING IN: " + std::to_string(v.queued), x0, y + line * 0.3f, u, dim, 1.f, -1);
  }

  // ---- right: what is playing
  {
    const float x0 = view.x + view.w + pad, pw = side - 2 * pad;
    float y = h * 0.08f;
    pixfont::Text(ren, "NOW", x0, y, u, accent, 1.f, -1);
    y += line * 1.6f;
    auto row = [&](const char* label, const std::string& value, Col c) {
      pixfont::Text(ren, label, x0, y, u * 0.8f, dim, 1.f, -1, 0.f);
      y += line * 0.85f;
      // a long value goes on two lines, split at the last space that fits
      std::string first = Upper(value), second;
      if (first.size() > chars) {
        size_t cut = first.rfind(' ', chars);
        if (cut == std::string::npos || cut == 0) cut = chars;
        second = first.substr(cut + (first[cut] == ' ' ? 1 : 0));
        first = first.substr(0, cut);
      }
      pixfont::Text(ren, first, x0, y, u, c, 1.f, -1, 0.6f);
      if (!second.empty()) {
        y += line * 0.95f;
        pixfont::Text(ren, Fit(second, chars), x0, y, u, c, 1.f, -1, 0.6f);
      }
      y += line * 1.3f;
    };
    row("PRESET", v.preset, white);
    row("SYMMETRY", v.symmetry, white);
    row(Upper(in.shape_label).c_str(), v.shape, white);
    row(Upper(in.look_label).c_str(), v.look, white);
    row("STYLE", v.style, white);
    std::string fire = in.fire ? (v.fire_lock ? "ON - LOCKED (R3)" : in.music_fire ? "ON - MUSIC" : "ON") :
                       v.fire_lock ? "LOCKED (R3)" : "OFF";
    if (in.squeeze > 0 && !v.fire_lock) fire = "PULSED " + std::to_string(in.squeeze) + "%";   // (steady, not flickering)
    row("FIRE", fire, in.fire || in.squeeze > 0 ? accent : grey);
    y += line * 0.4f;
    pixfont::Text(ren, "MUSIC", x0, y, u, accent, 1.f, -1);
    y += line * 1.3f;
    static const char* modes[3] = {"OFF", "PULSE", "FULL"};
    pixfont::Text(ren, std::string("MODE ") + modes[std::clamp(in.music_mode, 0, 2)], x0, y, u, white, 1.f, -1, 0.f);
    // the beat lamp
    static uint64_t beat_ns = 0;
    if (in.music.beat) beat_ns = now;
    const float beat = std::max(0.f, 1.f - float(now - beat_ns) / 2.5e8f);
    Rect(ren, x0 + pw - 7 * u, y, 7 * u, 7 * u, beat > 0 ? accent : dim, 0.25f + 0.75f * beat);
    y += line * 1.3f;
    auto meter = [&](const char* label, float f) {
      pixfont::Text(ren, label, x0, y, u * 0.8f, dim, 1.f, -1, 0.f);
      const float bx = x0 + 7 * 6 * u * 0.8f, bw = pw - (bx - x0);
      Frame(ren, bx, y, bw, 5 * u, dim, 0.6f);
      Rect(ren, bx, y, bw * std::clamp(f, 0.f, 1.f), 5 * u, accent, 0.85f);
      y += line;
    };
    meter("LEVEL", in.music.silent ? 0.f : in.music.level);
    meter("BASS", in.music.silent ? 0.f : in.music.bass);
    meter("TREBLE", in.music.silent ? 0.f : in.music.treble);
    if (in.moment) {
      const float age = float(now - in.moment_ns) / 1e9f;
      if (age < 6.f) {
        y += line * 0.4f;
        pixfont::Text(ren, Upper(in.moment), x0, y, u * 1.4f, white, std::clamp(1.5f - age / 4.f, 0.f, 1.f), -1);
      }
    }
  }
}

}  // namespace hud
