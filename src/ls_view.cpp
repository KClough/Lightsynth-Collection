// ls_view.cpp - the launcher's look; see ls_view.h. The drawing helpers (glow = additive soft sprites, feedback
// buffers in two render-target textures, the blurred backdrops) are the Tempest Collection's launcher_view.cpp; the
// backgrounds are new: one small music-played light synth per program.
#include "ls_view.h"

#include "pixfont.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace fs = std::filesystem;

namespace lsview {
namespace {

constexpr float kPi = 3.14159265f;

struct Col { float r, g, b; };

struct Style {          // per program: accent colour, motion (0 calm .. 1 wild)
  const char* id;
  Col accent;
  float motion;
};
const Style kStyles[] = {   // each program's colour, the same as its own menu's accent
    {"psy", {0.4f, 1.f, 0.5f}, 0.6f},                   // Psychedelia (synth8_main.cpp kTitles)
    {"csp", {1.f, 0.55f, 0.2f}, 0.5f},                  // Colourspace
    {"cst", {1.f, 85 / 255.f, 95 / 255.f}, 0.6f},       // Colourspace ST: coral (tripatron settings_menu.cpp)
    {"trip", {1.f, 210 / 255.f, 60 / 255.f}, 0.7f},     // Trip-A-Tron: the cover's gold (its Lightsynth menu too)
    {"vlm", {1.f, 120 / 255.f, 220 / 255.f}, 0.8f},     // VLM (vlm_menu.cpp)
    {"vlm2", {60 / 255.f, 220 / 255.f, 200 / 255.f}, 0.8f},  // VLM-2 (vlm2_menu.cpp)
    {"neon", {80 / 255.f, 200 / 255.f, 1.f}, 0.9f},     // Neon: the dashboard's blue (its menu too)
    {"nrev", {190 / 255.f, 1.f, 70 / 255.f}, 0.8f},     // Neon Rev: lime (its menu: neonrev\src\d3d9_proxy.cpp)
    {"show", {0.85f, 0.7f, 1.f}, 0.7f},                 // the Lightshow (ls_show.cpp): all of them, mixed
    {"more", {1.f, 95 / 255.f, 95 / 255.f}, 0.35f},     // ALSO BY LLAMASOFT: a warm red (gold is Trip-A-Tron's)
};
const Style& StyleOf(const std::string& id) {
  for (const Style& s : kStyles)
    if (id == s.id) return s;
  return kStyles[0];
}

Col Hsl(float h, float s, float l) {   // h in degrees, s / l 0..1
  h = std::fmod(std::fmod(h, 360.f) + 360.f, 360.f) / 60.f;
  const float c = (1 - std::fabs(2 * l - 1)) * s, x = c * (1 - std::fabs(std::fmod(h, 2.f) - 1)), m = l - c / 2;
  Col o{};
  switch (int(h)) {
    case 0: o = {c, x, 0}; break;
    case 1: o = {x, c, 0}; break;
    case 2: o = {0, c, x}; break;
    case 3: o = {0, x, c}; break;
    case 4: o = {x, 0, c}; break;
    default: o = {c, 0, x}; break;
  }
  return {o.r + m, o.g + m, o.b + m};
}

// The C64's bright colours (Psychedelia's colour cycle).
const Col kC64[] = {{1, 1, 1},          {0.69f, 0.25f, 0.21f}, {0.43f, 0.77f, 0.82f}, {0.63f, 0.34f, 0.64f},
                    {0.36f, 0.68f, 0.37f}, {0.22f, 0.2f, 0.62f}, {0.8f, 0.83f, 0.5f},   {0.67f, 0.44f, 0.25f},
                    {0.6f, 0.82f, 0.51f}, {0.56f, 0.53f, 0.96f}, {1, 0.6f, 0.55f}};

// ---- the music, smoothed for drawing ----
struct Mus {
  float bass = 0, mid = 0, treble = 0, level = 0;
  float bands[music::kBands] = {};
  float pulse = 0;     // 1 on a beat, falling
  int beats = 0;       // beats so far (changes on a beat)
  bool beat = false;   // a beat this frame
};
Mus g_mus;
music::Frame g_frame;
float g_live = 0.f;        // 0 = the calm drift .. 1 = the music (eased: no jump when it starts / stops)
bool g_reactive = true;

void UpdateMusic(float dt, float t) {
  const bool live = g_reactive && !g_frame.silent;
  g_live += ((live ? 1.f : 0.f) - g_live) * (1 - std::pow(0.2f, dt));
  // the calm drift: slow sines, no beats
  const float cb = 0.35f + 0.15f * std::sin(t * 0.31f), cm = 0.3f + 0.15f * std::sin(t * 0.23f + 1),
              ct = 0.25f + 0.1f * std::sin(t * 0.41f + 2);
  const float k = 1 - std::pow(0.02f, dt);   // smoothing (~0.25 s)
  auto mix = [&](float calm, float real) { return calm + (real - calm) * g_live; };
  g_mus.bass += (mix(cb, g_frame.bass) - g_mus.bass) * k;
  g_mus.mid += (mix(cm, g_frame.mid) - g_mus.mid) * k;
  g_mus.treble += (mix(ct, g_frame.treble) - g_mus.treble) * k;
  g_mus.level += (mix(0.3f, g_frame.level) - g_mus.level) * k;
  for (int i = 0; i < music::kBands; ++i) {
    const float calm = 0.3f + 0.2f * std::sin(t * 0.5f + i * 0.6f);
    const float want = mix(calm, g_frame.bands[i]);
    // fast attack, smooth release
    g_mus.bands[i] += (want - g_mus.bands[i]) * (want > g_mus.bands[i] ? 1 - std::pow(0.0001f, dt) : k);
  }
  g_mus.beat = live && g_frame.beat;
  if (g_mus.beat) {
    g_mus.pulse = std::max(g_mus.pulse, 0.5f + 0.5f * g_frame.beat_strength);
    ++g_mus.beats;
  }
  g_mus.pulse *= std::pow(0.02f, dt);
}

// ---- textures made at start ----
SDL_Texture* g_dot = nullptr;        // gaussian dot (white, alpha)
SDL_Texture* g_beam = nullptr;       // a line's cross profile (white, alpha by v)
SDL_Texture* g_vignette = nullptr;   // black, alpha rising to the edges
SDL_Texture* g_radial = nullptr;     // white, alpha 1 in the middle -> 0

struct Burst { float x, y, age, hue; };   // Colourspace's lightforms

struct Art {
  SDL_Texture* cover = nullptr;
  SDL_Texture* blur = nullptr;   // the cover, tiny and blurred: the backdrop
  SDL_Texture* logo = nullptr;
  SDL_Texture* logo_glow = nullptr;   // the logo's alpha, blurred, white
  float logo_w = 0, logo_h = 0;
  SDL_Texture* fb[2] = {nullptr, nullptr};   // feedback backgrounds
  int fb_cur = 0;
  bool fb_live = false;
  std::vector<Burst> bursts;
  float spawn = 0;   // time to the next calm burst
  int sides = 5;     // Trip-A-Tron's polygon
};

SDL_Renderer* g_ren = nullptr;
std::vector<Entry> g_entries;
std::vector<Art> g_art;
fs::path g_dir;
std::vector<float> g_fades;   // background crossfade per entry
float g_pos = 0.f;            // eased scroll position
double g_time = 0.0;
int g_warp = -1;
float g_motion = 1.f;   // SetMotion
double g_warp_t = 0.0;
int g_w = 0, g_h = 0;
// ALSO BY LLAMASOFT (SetMore / DrawMore)
std::vector<MoreItem> g_more;
std::vector<SDL_Texture*> g_more_art;
int g_more_ours = -1;
float g_more_scroll = 0.f;
bool g_more_snap = true;   // the first frame jumps to the selection

SDL_Texture* MakeTexture(SDL_Surface* s, SDL_BlendMode mode) {
  SDL_Texture* t = SDL_CreateTextureFromSurface(g_ren, s);
  if (t) {
    SDL_SetTextureBlendMode(t, mode);
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
  }
  return t;
}

// A white RGBA surface whose alpha is f(x, y) in 0..1 (x, y in 0..1).
template <typename F>
SDL_Texture* AlphaTexture(int w, int h, F f, Col c = {1, 1, 1}, SDL_BlendMode mode = SDL_BLENDMODE_ADD) {
  SDL_Surface* s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
  if (!s) return nullptr;
  for (int y = 0; y < h; ++y) {
    uint8_t* row = static_cast<uint8_t*>(s->pixels) + y * s->pitch;
    for (int x = 0; x < w; ++x) {
      const float a = std::clamp(f((x + 0.5f) / w, (y + 0.5f) / h), 0.f, 1.f);
      row[x * 4 + 0] = uint8_t(c.r * 255);
      row[x * 4 + 1] = uint8_t(c.g * 255);
      row[x * 4 + 2] = uint8_t(c.b * 255);
      row[x * 4 + 3] = uint8_t(a * 255 + 0.5f);
    }
  }
  SDL_Texture* t = MakeTexture(s, mode);
  SDL_DestroySurface(s);
  return t;
}

// Box blur of an RGBA32 surface, in place (n passes of radius r: close to a gaussian).
void Blur(SDL_Surface* s, int r, int n) {
  const int w = s->w, h = s->h;
  std::vector<float> a(size_t(w) * h * 4), b(a.size());
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w * 4; ++x) a[size_t(y) * w * 4 + x] = static_cast<uint8_t*>(s->pixels)[y * s->pitch + x];
  for (int pass = 0; pass < n; ++pass) {
    for (int dir = 0; dir < 2; ++dir) {
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
          for (int c = 0; c < 4; ++c) {
            float sum = 0;
            int cnt = 0;
            for (int k = -r; k <= r; ++k) {
              const int xx = dir == 0 ? std::clamp(x + k, 0, w - 1) : x, yy = dir == 1 ? std::clamp(y + k, 0, h - 1) : y;
              sum += a[(size_t(yy) * w + xx) * 4 + c];
              ++cnt;
            }
            b[(size_t(y) * w + x) * 4 + c] = sum / cnt;
          }
      std::swap(a, b);
    }
  }
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w * 4; ++x)
      static_cast<uint8_t*>(s->pixels)[y * s->pitch + x] = uint8_t(std::clamp(a[size_t(y) * w * 4 + x], 0.f, 255.f));
}

SDL_Surface* LoadRGBA(const fs::path& p) {
  SDL_Surface* s = SDL_LoadPNG(p.string().c_str());
  if (!s) return nullptr;
  SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
  SDL_DestroySurface(s);
  return c;
}

void LoadArt(size_t i) {
  Art& a = g_art[i];
  const std::string& id = g_entries[i].id;
  if (SDL_Surface* s = LoadRGBA(g_dir / (id + ".png"))) {
    a.cover = MakeTexture(s, SDL_BLENDMODE_BLEND);
    if (SDL_Surface* small = SDL_ScaleSurface(s, 45, 60, SDL_SCALEMODE_LINEAR)) {
      Blur(small, 3, 3);
      a.blur = MakeTexture(small, SDL_BLENDMODE_BLEND);
      SDL_DestroySurface(small);
    }
    SDL_DestroySurface(s);
  }
  if (SDL_Surface* s = LoadRGBA(g_dir / (id + "_logo.png"))) {
    a.logo = MakeTexture(s, SDL_BLENDMODE_BLEND);
    a.logo_w = float(s->w);
    a.logo_h = float(s->h);
    // the glow: the logo's alpha, padded, small, blurred, in white
    const int gw = 160, gh = std::max(8, int(160 * a.logo_h / a.logo_w)), pad = 24;
    if (SDL_Surface* small = SDL_ScaleSurface(s, gw, gh, SDL_SCALEMODE_LINEAR)) {
      SDL_Surface* g = SDL_CreateSurface(gw + 2 * pad, gh + 2 * pad, SDL_PIXELFORMAT_RGBA32);
      if (g) {
        SDL_FillSurfaceRect(g, nullptr, 0);
        SDL_Rect dst{pad, pad, gw, gh};
        SDL_SetSurfaceBlendMode(small, SDL_BLENDMODE_NONE);
        SDL_BlitSurface(small, nullptr, g, &dst);
        for (int y = 0; y < g->h; ++y) {
          uint8_t* row = static_cast<uint8_t*>(g->pixels) + y * g->pitch;
          for (int x = 0; x < g->w; ++x) row[x * 4] = row[x * 4 + 1] = row[x * 4 + 2] = 255;
        }
        Blur(g, 4, 3);
        a.logo_glow = MakeTexture(g, SDL_BLENDMODE_ADD);
        SDL_DestroySurface(g);
      }
      SDL_DestroySurface(small);
    }
    SDL_DestroySurface(s);
  }
}

void FreeArt(Art& a) {
  for (SDL_Texture* t : {a.cover, a.blur, a.logo, a.logo_glow, a.fb[0], a.fb[1]})
    if (t) SDL_DestroyTexture(t);
  a = Art{};
}

// ---- drawing helpers ----
void SetDraw(Col c, float a, SDL_BlendMode mode = SDL_BLENDMODE_BLEND) {
  SDL_SetRenderDrawBlendMode(g_ren, mode);
  SDL_SetRenderDrawColorFloat(g_ren, c.r, c.g, c.b, a);
}
void Fill(float x, float y, float w, float h, Col c, float a, SDL_BlendMode mode = SDL_BLENDMODE_BLEND) {
  SetDraw(c, a, mode);
  const SDL_FRect r{x, y, w, h};
  SDL_RenderFillRect(g_ren, &r);
}
void Sprite(SDL_Texture* t, float x, float y, float w, float h, Col c, float a, double angle = 0.0,
            SDL_FlipMode flip = SDL_FLIP_NONE) {
  if (!t || a <= 0.f) return;
  SDL_SetTextureColorModFloat(t, c.r, c.g, c.b);
  SDL_SetTextureAlphaModFloat(t, std::min(a, 1.f));
  const SDL_FRect r{x, y, w, h};
  if (angle != 0.0 || flip != SDL_FLIP_NONE) SDL_RenderTextureRotated(g_ren, t, nullptr, &r, angle, nullptr, flip);
  else SDL_RenderTexture(g_ren, t, nullptr, &r);
}
void Dot(float x, float y, float size, Col c, float a) { Sprite(g_dot, x - size / 2, y - size / 2, size, size, c, a); }
// A soft line (additive): the beam profile across, `width` wide.
void Beam(float x0, float y0, float x1, float y1, float width, Col c, float a) {
  if (a <= 0.f) return;
  float dx = x1 - x0, dy = y1 - y0;
  const float len = std::sqrt(dx * dx + dy * dy);
  if (len < 1e-3f) return;
  const float nx = -dy / len * width / 2, ny = dx / len * width / 2;
  const SDL_FColor fc{c.r, c.g, c.b, std::min(a, 1.f)};
  const SDL_Vertex v[4] = {{{x0 + nx, y0 + ny}, fc, {0, 0}}, {{x1 + nx, y1 + ny}, fc, {1, 0}},
                           {{x0 - nx, y0 - ny}, fc, {0, 1}}, {{x1 - nx, y1 - ny}, fc, {1, 1}}};
  const int idx[6] = {0, 1, 2, 1, 3, 2};
  SDL_RenderGeometry(g_ren, g_beam, v, 4, idx, 6);
}
// A glowing line: a wide faint beam and a thin bright core.
void Glow(float x0, float y0, float x1, float y1, float width, Col c, float a, float glow = 4.f) {
  Beam(x0, y0, x1, y1, width * glow, c, a * 0.35f);
  Beam(x0, y0, x1, y1, width * 1.6f, {std::min(1.f, c.r * 0.5f + 0.5f), std::min(1.f, c.g * 0.5f + 0.5f),
                                      std::min(1.f, c.b * 0.5f + 0.5f)}, a);
}

// Pixel text (pixfont); unit = one font pixel.
void Text(const std::string& str, float x, float y, float unit, Col c, float a, int align = 0, float glow = 1.f) {
  pixfont::Text(g_ren, str, x, y, unit, {c.r, c.g, c.b}, a, align, glow);
}
// A unit that fits s into width (at most `size`).
float Fit(const std::string& s, float size, float width) {
  return std::min(size, width / std::max(1.f, float(s.size()) * 6.f));
}

// ---- backgrounds: one small light synth per program, played by g_mus ----
float W() { return float(g_w); }
float H() { return float(g_h); }

// Feedback: the previous picture drawn into the other buffer zoomed, turned, faded (colour mod), then new sparks.
template <typename F>
SDL_Texture* Feedback(Art& art, float zoom, float angle_deg, Col fade, const F& sparks) {
  const int fw = 480, fh = std::max(120, int(480.f * g_h / std::max(1, g_w)));
  for (SDL_Texture*& t : art.fb) {
    float tw = 0, th = 0;
    if (t) SDL_GetTextureSize(t, &tw, &th);
    if (t && (int(tw) != fw || int(th) != fh)) { SDL_DestroyTexture(t); t = nullptr; }
    if (!t) {
      t = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, fw, fh);
      if (!t) {
        static bool told = false;
        if (!told) std::fprintf(stderr, "launcher: no feedback buffer (%s)\n", SDL_GetError());
        told = true;
        return nullptr;
      }
      SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
      art.fb_live = false;
    }
  }
  SDL_Texture* old_target = SDL_GetRenderTarget(g_ren);
  if (!art.fb_live) {
    for (SDL_Texture* t : art.fb) {
      SDL_SetRenderTarget(g_ren, t);
      SDL_SetRenderDrawColor(g_ren, 0, 0, 0, 255);
      SDL_RenderClear(g_ren);
    }
    art.fb_live = true;
  }
  SDL_Texture* src = art.fb[art.fb_cur];
  SDL_Texture* dst = art.fb[art.fb_cur ^ 1];
  SDL_SetRenderTarget(g_ren, dst);
  SDL_SetRenderDrawColor(g_ren, 0, 0, 0, 255);
  SDL_RenderClear(g_ren);
  SDL_SetTextureBlendMode(src, SDL_BLENDMODE_NONE);
  SDL_SetTextureColorModFloat(src, fade.r, fade.g, fade.b);
  SDL_SetTextureAlphaModFloat(src, 1.f);
  const SDL_FRect r{fw * (1 - zoom) / 2, fh * (1 - zoom) / 2, fw * zoom, fh * zoom};
  SDL_RenderTextureRotated(g_ren, src, nullptr, &r, angle_deg, nullptr, SDL_FLIP_NONE);
  SDL_SetTextureColorModFloat(src, 1, 1, 1);
  sparks(float(fw), float(fh));
  SDL_SetRenderTarget(g_ren, old_target);
  art.fb_cur ^= 1;
  return dst;
}

void ShowFeedback(SDL_Texture* fb, float a) {
  if (!fb) return;
  static const bool debug = std::getenv("LAUNCHER_FB_DEBUG") != nullptr;   // the raw buffer, opaque (tests)
  SDL_SetTextureBlendMode(fb, debug ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_ADD);
  Sprite(fb, 0, 0, W(), H(), {1, 1, 1}, debug ? 1.f : a);
}

// Psychedelia: a cursor wandering (as the music plays its stick), leaving Psychedelia's blocky star pattern, mirrored
// four ways; the pattern's size from the bass, the colours cycling through the C64's; trails from the feedback.
void BgPsy(Art& art, float t, float a, float dt) {
  const float k = std::clamp(dt * 60.f, 0.f, 3.f);
  const float f = std::pow(0.88f, k);   // (short trails: the same cells are drawn frame after frame)
  SDL_Texture* fb = Feedback(art, 1.f, 0.f, {f, f, f}, [&](float fw, float fh) {
    const float cell = fh / 48;
    // the cursor: a Lissajous walk, quicker with the mids, kept round the panel (the middle is behind it)
    const float px = std::cos(t * (0.55f + 0.5f * g_mus.mid)) * fw * 0.36f;
    const float py = std::sin(t * 0.41f + std::sin(t * 0.13f) * 2) * fh * 0.34f;
    const int levels = 2 + int(g_mus.bass * 6 + g_mus.pulse * 2);
    SDL_SetRenderDrawBlendMode(g_ren, SDL_BLENDMODE_ADD);
    for (int l = 1; l <= levels; ++l) {
      const Col c = kC64[1 + (l + int(t * 3)) % 10];   // (not white: overlaps wash out to grey)
      SDL_SetRenderDrawColorFloat(g_ren, c.r, c.g, c.b, 0.3f);
      const float d = l * cell * 1.5f;
      const float offs[8][2] = {{d, 0}, {-d, 0}, {0, d}, {0, -d}, {d * 0.7f, d * 0.7f}, {-d * 0.7f, d * 0.7f},
                                {d * 0.7f, -d * 0.7f}, {-d * 0.7f, -d * 0.7f}};
      for (const auto& o : offs)
        for (int m = 0; m < 4; ++m) {   // the four-way symmetry
          const float x = fw / 2 + (m & 1 ? -1 : 1) * (px + o[0]), y = fh / 2 + (m & 2 ? -1 : 1) * (py + o[1]);
          const SDL_FRect r{std::floor(x / cell) * cell, std::floor(y / cell) * cell, cell, cell};
          SDL_RenderFillRect(g_ren, &r);
        }
    }
  });
  Fill(0, 0, W(), H(), {0, 0, 0}, 0.55f * a);
  ShowFeedback(fb, 0.9f * a);
}

// Colourspace: lightforms - rings of glowing segments (the cover's tunnel) bursting out from points mirrored left /
// right, one on each beat (every ~1.5 s in silence), coloured by the Atari's hues; the bass widens them.
void BgCsp(Art& art, float t, float a, float dt) {
  Fill(0, 0, W(), H(), {2 / 255.f, 2 / 255.f, 30 / 255.f}, 0.85f * a);
  Sprite(g_radial, W() / 2 - H(), H() * 0.45f - H(), 2 * H(), 2 * H(), {40 / 255.f, 20 / 255.f, 120 / 255.f}, 0.6f * a);
  art.spawn -= dt;
  const bool spawn = g_mus.beat || (art.spawn <= 0 && g_live < 0.5f);
  if (spawn && art.bursts.size() < 24) {
    art.spawn = 1.5f;
    const float q = t * 1.7f;
    art.bursts.push_back({0.2f + 0.12f * std::sin(q), 0.25f + 0.5f * (0.5f + 0.5f * std::sin(q * 0.7f + 1)), 0.f,
                          std::fmod(t * 40.f + art.bursts.size() * 67.f, 360.f)});
  }
  const float speed = H() * (0.18f + 0.25f * g_mus.bass);
  for (Burst& b : art.bursts) b.age += dt;
  art.bursts.erase(std::remove_if(art.bursts.begin(), art.bursts.end(), [](const Burst& b) { return b.age > 3.f; }),
                   art.bursts.end());
  const float lw = std::max(1.f, H() / 500);
  for (const Burst& b : art.bursts) {
    const float al = a * std::clamp(1 - b.age / 3.f, 0.f, 1.f);
    for (int ring = 0; ring < 3; ++ring) {
      const float r = b.age * speed - ring * H() * 0.04f;
      if (r <= 0) continue;
      const Col c = Hsl(b.hue + ring * 25, 1, 0.55f);
      const int segs = 16;
      for (int m = 0; m < 2; ++m) {   // the X-axis symmetry
        const float cx = m ? W() * (1 - b.x) : W() * b.x, cy = H() * b.y;
        for (int s = 0; s < segs; ++s) {   // segments with gaps, as the cover's tunnel
          const float q0 = (s + 0.12f) / segs * 2 * kPi + t * 0.2f, q1 = (s + 0.88f) / segs * 2 * kPi + t * 0.2f;
          Glow(cx + std::cos(q0) * r, cy + std::sin(q0) * r, cx + std::cos(q1) * r, cy + std::sin(q1) * r,
               lw * (1.5f + ring), c, 0.6f * al, 3);
        }
      }
    }
  }
}

// Colourspace ST: the light (a wandering point) plotting little ST-pixel dashes at its four- / six-way mirror
// images, the colours cycling as its palettes do, into a slowly turning feedback - beaded arms around the middle, as
// its pinwheels; the symmetry changes on strong beats, the bass spreads the dashes.
void BgCst(Art& art, float t, float a, float dt) {
  const float k = std::clamp(dt * 60.f, 0.f, 3.f);
  if (g_mus.beat && g_mus.pulse > 0.8f) art.sides = art.sides == 4 ? 6 : 4;
  const float f = std::pow(0.955f, k);
  SDL_Texture* fb = Feedback(art, 1.f, 0.35f * k, {f, f * 0.97f, f}, [&](float fw, float fh) {
    const float px = fh / 160;   // an ST pixel
    const float r = fh * (0.16f + 0.14f * std::sin(t * 0.37f) + 0.08f * g_mus.bass);
    const float q = t * (0.7f + 0.6f * g_mus.mid) + std::sin(t * 0.23f) * 2;
    const float lx = std::cos(q) * r + std::sin(t * 1.3f) * fh * 0.05f, ly = std::sin(q * 1.4f) * r;
    const int n = art.sides;
    SDL_SetRenderDrawBlendMode(g_ren, SDL_BLENDMODE_ADD);
    for (int d = 0; d < 3; ++d) {   // the pattern shape: three dashes about the light
      const Col c = Hsl(std::fmod(t * 90.f + d * 40.f, 360.f), 1, 0.55f);
      SDL_SetRenderDrawColorFloat(g_ren, c.r, c.g, c.b, 0.75f);
      const float off = (d - 1) * px * (4 + 6 * g_mus.bass);
      for (int m = 0; m < n; ++m) {   // turned n ways round the middle, every other one mirrored
        const float ang = m * 2 * kPi / n, y0 = m & 1 ? -ly : ly;
        const float x = lx + off, y = y0 + off * 0.5f;
        const float rx = x * std::cos(ang) - y * std::sin(ang), ry = x * std::sin(ang) + y * std::cos(ang);
        const SDL_FRect rc{fw / 2 + rx * 1.3f, fh / 2 + ry, px * 3, px};
        SDL_RenderFillRect(g_ren, &rc);
      }
    }
  });
  Fill(0, 0, W(), H(), {0, 0, 0}, 0.5f * a);
  ShowFeedback(fb, 0.95f * a);
}

// Trip-A-Tron: a spinning vector polygon drawn into a feedback buffer, so its echoes spiral out; the sides change on
// strong beats, the size follows the bass, the spin the mids, the colour cycles.
void BgTrip(Art& art, float t, float a, float dt) {
  const float k = std::clamp(dt * 60.f, 0.f, 3.f);
  if (g_mus.beat && g_mus.pulse > 0.8f) art.sides = 3 + (art.sides - 2) % 5;
  const float f = std::pow(0.94f, k);
  SDL_Texture* fb = Feedback(art, std::pow(1.012f, k), 0.6f * k, {f, f * 0.98f, f}, [&](float fw, float fh) {
    const float cx = fw / 2, cy = fh / 2, rot = t * (0.6f + 1.5f * g_mus.mid);
    const float r = fh * (0.3f + 0.15f * g_mus.bass + 0.06f * g_mus.pulse);
    const Col c = Hsl(t * 50, 1, 0.6f);
    const int n = art.sides;
    for (int i = 0; i < n; ++i) {
      const float q0 = rot + i * 2 * kPi / n, q1 = rot + (i + 1) * 2 * kPi / n;
      Beam(cx + std::cos(q0) * r * 1.3f, cy + std::sin(q0) * r, cx + std::cos(q1) * r * 1.3f, cy + std::sin(q1) * r,
           3 + 3 * g_mus.treble, c, 0.9f);
      // and the star through every second corner
      const float q2 = rot + (i + 2) * 2 * kPi / n;
      Beam(cx + std::cos(q0) * r * 1.3f, cy + std::sin(q0) * r, cx + std::cos(q2) * r * 1.3f, cy + std::sin(q2) * r,
           2, Hsl(t * 50 + 180, 1, 0.6f), 0.5f);
    }
  });
  Fill(0, 0, W(), H(), {0, 0, 0}, 0.6f * a);
  ShowFeedback(fb, 0.95f * a);
}

// VLM: a zooming, turning feedback fed by the spectrum - the 20 bands as glowing points on a ring (their distance
// from the middle = their level), a kick in the zoom on each beat.
void BgVlm(Art& art, float t, float a, float dt) {
  const float k = std::clamp(dt * 60.f, 0.f, 3.f);
  const float f = std::pow(0.95f, k);
  const float zoom = std::pow(1.02f + 0.04f * g_mus.pulse, k);
  SDL_Texture* fb = Feedback(art, zoom, (std::sin(t * 0.3f) * 1.2f + 0.5f) * k, {f, f, f}, [&](float fw, float fh) {
    for (int i = 0; i < music::kBands; ++i) {
      for (int m = 0; m < 2; ++m) {   // mirrored: the ring is symmetrical
        const float q = (m ? -1.f : 1.f) * (i + 0.5f) / music::kBands * kPi + t * 0.4f;
        const float r = fh * (0.28f + 0.2f * g_mus.bands[i]);
        const Col c = Hsl(i * 18.f + t * 30, 1, 0.6f);
        Dot(fw / 2 + std::cos(q) * r * 1.3f, fh / 2 + std::sin(q) * r, 8 + 14 * g_mus.bands[i], c, 0.9f);
      }
    }
  });
  Fill(0, 0, W(), H(), {0, 0, 0}, 0.6f * a);
  ShowFeedback(fb, 0.95f * a);
}

// VLM-2: a soft feedback, turning and slowly zooming, fed by a glowing figure - a Lissajous curve of dots whose
// lobes swell with the bands (VLM-2's flowing lines), mirrored four ways; teal into violet.
void BgVlm2(Art& art, float t, float a, float dt) {
  const float k = std::clamp(dt * 60.f, 0.f, 3.f);
  const float f = std::pow(0.96f, k);
  const float zoom = std::pow(1.012f + 0.02f * g_mus.pulse, k);
  SDL_Texture* fb = Feedback(art, zoom, 0.6f * k, {f * 0.97f, f, f}, [&](float fw, float fh) {
    const float cx = fw / 2, cy = fh / 2;
    const int n = 48;
    for (int i = 0; i < n; ++i) {
      const float s = i / float(n) * 2 * kPi;
      const float b = g_mus.bands[i % music::kBands];
      const float r = fh * (0.22f + 0.12f * b);
      const float x = std::sin(3 * s + t * 0.5f) * r * 1.3f, y = std::sin(2 * s + t * 0.37f) * r;
      const Col c = Hsl(170 + 100 * (0.5f + 0.5f * std::sin(s + t * 0.3f)), 1, 0.6f);
      for (int m = 0; m < 4; ++m)
        Dot(cx + (m & 1 ? -x : x), cy + (m & 2 ? -y : y), 5 + 9 * b, c, 0.8f);
    }
  });
  Fill(0, 0, W(), H(), {0, 0, 0}, 0.6f * a);
  ShowFeedback(fb, 0.95f * a);
}

// Neon: a tunnel falling inwards (feedback shrinking), fed by a star of glowing beams whose length is the music's
// level and rings that flash out on the beats; the dashboard's blues and magentas.
void BgNeon(Art& art, float t, float a, float dt) {
  const float k = std::clamp(dt * 60.f, 0.f, 3.f);
  const float f = std::pow(0.955f, k);
  SDL_Texture* fb = Feedback(art, std::pow(0.985f, k), -0.7f * k, {f * 0.97f, f, f}, [&](float fw, float fh) {
    const float cx = fw / 2, cy = fh / 2, rot = t * 0.5f;
    const int arms = 12;
    for (int i = 0; i < arms; ++i) {
      const float q = rot + i * 2 * kPi / arms;
      const float b = g_mus.bands[(i * 3) % music::kBands];
      const float r0 = fh * 0.42f, r1 = fh * (0.46f + 0.25f * b);
      const Col c = i % 2 ? Col{80 / 255.f, 200 / 255.f, 1} : Col{1, 80 / 255.f, 220 / 255.f};
      Beam(cx + std::cos(q) * r0 * 1.3f, cy + std::sin(q) * r0, cx + std::cos(q) * r1 * 1.3f, cy + std::sin(q) * r1,
           4 + 6 * b, c, 0.9f);
    }
    if (g_mus.pulse > 0.3f) {   // a ring on the beat
      const Col c = Hsl(200 + 100 * std::sin(t), 1, 0.6f);
      for (int i = 0; i < 40; ++i) {
        const float q0 = i / 40.f * 2 * kPi, q1 = (i + 1) / 40.f * 2 * kPi, r = fh * 0.5f;
        Beam(cx + std::cos(q0) * r * 1.3f, cy + std::sin(q0) * r, cx + std::cos(q1) * r * 1.3f, cy + std::sin(q1) * r,
             6, c, g_mus.pulse);
      }
    }
  });
  Fill(0, 0, W(), H(), {0, 0, 0}, 0.6f * a);
  ShowFeedback(fb, a);
}

// Neon Rev: a Gridrunner grid in Neon's feedback - lime lines across and down, each rippling with a band of the
// music, flying outwards and slowly turning; a magenta ribbon sweeps through it, brighter on the beats.
void BgNrev(Art& art, float t, float a, float dt) {
  const float k = std::clamp(dt * 60.f, 0.f, 3.f);
  const float f = std::pow(0.95f, k);
  SDL_Texture* fb = Feedback(art, std::pow(1.01f, k), 0.25f * k, {f * 0.95f, f, f * 0.97f}, [&](float fw, float fh) {
    const float cx = fw / 2, cy = fh / 2, span = fh * 0.34f;
    const Col lime{190 / 255.f, 1, 70 / 255.f}, magenta{1, 70 / 255.f, 200 / 255.f};
    const int n = 7, seg = 12;
    for (int i = 0; i < n; ++i) {
      const float u = (i / float(n - 1) - 0.5f) * 2;   // -1..1
      const float b = g_mus.bands[(i * 3) % music::kBands];
      const float wob = span * 0.06f * b;
      for (int s = 0; s < seg; ++s) {   // a line across (y = u) and one down (x = u), bent by the band
        const float v0 = (s / float(seg) - 0.5f) * 2, v1 = ((s + 1) / float(seg) - 0.5f) * 2;
        const float o0 = wob * std::sin(v0 * 4 + t * 2 + i), o1 = wob * std::sin(v1 * 4 + t * 2 + i);
        Beam(cx + v0 * span * 1.3f, cy + u * span + o0, cx + v1 * span * 1.3f, cy + u * span + o1, 2 + 3 * b, lime,
             0.35f + 0.4f * b);
        Beam(cx + u * span * 1.3f + o0, cy + v0 * span, cx + u * span * 1.3f + o1, cy + v1 * span, 2 + 3 * b, lime,
             0.35f + 0.4f * b);
      }
    }
    const int m = 40;   // the ribbon: a Lissajous sweep
    for (int i = 0; i < m; ++i) {
      const float s0 = t * 0.7f + i * 0.05f, s1 = s0 + 0.05f;
      Beam(cx + std::sin(s0 * 1.3f) * span * 1.4f, cy + std::sin(s0 * 2.1f) * span,
           cx + std::sin(s1 * 1.3f) * span * 1.4f, cy + std::sin(s1 * 2.1f) * span, 5 + 8 * g_mus.pulse, magenta,
           (0.25f + 0.6f * g_mus.pulse) * (i / float(m)));
    }
  });
  Fill(0, 0, W(), H(), {0, 0, 0}, 0.5f * a);
  ShowFeedback(fb, 0.95f * a);
}

// The Lightshow: the seven backgrounds in turn, as the show does it - each on for 8 s, crossfading into the next,
// with the one after that added faintly underneath (each with its own buffers).
constexpr int kShowBgs = 7;
Art g_show_art[kShowBgs];

void BgOne(int k, Art& art, float t, float a, float dt) {
  switch (k) {
    case 0: BgPsy(art, t, a, dt); break;
    case 1: BgCsp(art, t, a, dt); break;
    case 2: BgCst(art, t, a, dt); break;
    case 3: BgTrip(art, t, a, dt); break;
    case 4: BgVlm(art, t, a, dt); break;
    case 5: BgVlm2(art, t, a, dt); break;
    default: BgNeon(art, t, a, dt); break;
  }
}

void BgShow(float t, float a, float dt) {
  const float period = 8.f, ph = std::fmod(float(g_time), period) / period;
  const int cur = int(float(g_time) / period) % kShowBgs, nxt = (cur + 1) % kShowBgs, under = (cur + 3) % kShowBgs;
  const float x = std::clamp((ph - 0.7f) / 0.3f, 0.f, 1.f), k = x * x * (3 - 2 * x);
  for (int i = 0; i < kShowBgs; ++i) {
    const float wgt = i == cur ? 1 - k : i == nxt ? k : i == under ? 0.3f : 0.f;
    if (wgt * a < 0.01f) {
      g_show_art[i].fb_live = false;
      continue;
    }
    BgOne(i, g_show_art[i], t, a * wgt, dt);
  }
}

// ALSO BY LLAMASOFT (the Tempest Collection's MORE LLAMASOFT): Llamasoft's rainbow - soft colour bands drifting
// up, slowly cycling, swelling a little with the music.
void BgMore(float t, float a) {
  Fill(0, 0, W(), H(), {5 / 255.f, 3 / 255.f, 14 / 255.f}, 0.85f * a);
  const int n = 30;
  const float bh = H() / n;
  for (int i = 0; i <= n; ++i) {
    const float y = std::fmod(i * bh - t * H() * 0.015f + 100 * (H() + bh), H() + bh) - bh;
    const float al = 0.09f * a * (0.6f + 0.4f * std::sin(t * 0.7f + i * 0.45f)) * (1 + 0.6f * g_mus.pulse);
    Fill(0, y, W(), bh * 0.5f, Hsl(i * 360.f / n + t * 18, 1, 0.5f), al, SDL_BLENDMODE_ADD);
  }
}

void Background(size_t i, float t, float a, float dt) {
  const std::string& id = g_entries[i].id;
  Art& art = g_art[i];
  if (id == "psy") BgPsy(art, t, a, dt);
  else if (id == "csp") BgCsp(art, t, a, dt);
  else if (id == "cst") BgCst(art, t, a, dt);
  else if (id == "trip") BgTrip(art, t, a, dt);
  else if (id == "vlm") BgVlm(art, t, a, dt);
  else if (id == "vlm2") BgVlm2(art, t, a, dt);
  else if (id == "nrev") BgNrev(art, t, a, dt);
  else if (id == "show") BgShow(t, a, dt);
  else if (id == "more") BgMore(t, a);
  else BgNeon(art, t, a, dt);
}

// The logo (or the title in the pixel font), glowing with the beat, fitted in bw x bh with its top at y, centred on x;
// returns its height.
float Logo(size_t i, float x, float y, float bw, float bh, float t, float alpha) {
  const Art& art = g_art[i];
  const Entry& e = g_entries[i];
  const Style& st = StyleOf(e.id);
  const float glow = 0.5f + 0.25f * std::sin(t * 2) + 0.8f * g_mus.pulse;
  if (!art.logo) {   // no logo: the title in the system font, large
    const float u = Fit(e.title, bh / 9, bw);
    Text(e.title, x, y + (bh - u * 7) / 2, u, st.accent, alpha, 0, 1.2f + glow);
    return bh;
  }
  const float k = std::min(bw / art.logo_w, bh / art.logo_h);
  const float w = art.logo_w * k, h = art.logo_h * k;
  const float sc = 1 + 0.04f * g_mus.pulse;
  const float cx = x, cy = y + h / 2, dw = w * sc, dh = h * sc;
  if (art.logo_glow) {   // the glow texture is padded: 24 px around a 160 px wide logo
    const float px = dw * 24 / 160.f * 1.6f, py = px;
    Sprite(art.logo_glow, cx - dw / 2 - px, cy - dh / 2 - py, dw + 2 * px, dh + 2 * py, st.accent,
           std::min(1.f, glow) * alpha);
  }
  Sprite(art.logo, cx - dw / 2, cy - dh / 2, dw, dh, {1, 1, 1}, alpha);
  return h;
}

// Words into lines of at most `cols` characters.
std::vector<std::string> Wrap(const std::string& s, size_t cols) {
  std::vector<std::string> out;
  std::string line, word;
  auto flush_word = [&] {
    if (word.empty()) return;
    if (!line.empty() && line.size() + 1 + word.size() > cols) {
      out.push_back(line);
      line.clear();
    }
    line += (line.empty() ? "" : " ") + word;
    word.clear();
  };
  for (char c : s) {
    if (c == ' ') flush_word();
    else word += c;
  }
  flush_word();
  if (!line.empty()) out.push_back(line);
  return out;
}

}  // namespace

bool Init(SDL_Renderer* ren, const fs::path& art_dir) {
  g_ren = ren;
  g_dir = art_dir;
  if (!ren) return false;
  g_dot = AlphaTexture(64, 64, [](float x, float y) {
    const float d2 = (x - 0.5f) * (x - 0.5f) + (y - 0.5f) * (y - 0.5f);
    return std::exp(-d2 * 18.f);
  });
  g_beam = AlphaTexture(4, 64, [](float, float y) { return std::exp(-(y - 0.5f) * (y - 0.5f) * 22.f); });
  g_vignette = AlphaTexture(128, 128, [](float x, float y) {
    const float d = std::sqrt((x - 0.5f) * (x - 0.5f) + (y - 0.5f) * (y - 0.5f)) * 2;
    return 0.8f * std::clamp((d - 0.45f) / 0.75f, 0.f, 1.f);
  }, {0, 0, 0}, SDL_BLENDMODE_BLEND);
  g_radial = AlphaTexture(128, 128, [](float x, float y) {
    const float d = std::sqrt((x - 0.5f) * (x - 0.5f) + (y - 0.5f) * (y - 0.5f)) * 2;
    return std::clamp(1 - d, 0.f, 1.f);
  }, {1, 1, 1}, SDL_BLENDMODE_BLEND);
  return true;
}

void Shutdown() {
  for (Art& a : g_show_art) FreeArt(a);
  for (Art& a : g_art) FreeArt(a);
  g_art.clear();
  for (SDL_Texture* t : g_more_art)
    if (t) SDL_DestroyTexture(t);
  g_more_art.clear();
  for (SDL_Texture* t : {g_dot, g_beam, g_vignette, g_radial})
    if (t) SDL_DestroyTexture(t);
  g_dot = g_beam = g_vignette = g_radial = nullptr;
  pixfont::Shutdown();
}

void SetEntries(const std::vector<Entry>& entries) {
  const bool reload = g_art.size() != entries.size() ||
                      !std::equal(entries.begin(), entries.end(), g_entries.begin(), g_entries.end(),
                                  [](const Entry& a, const Entry& b) { return a.id == b.id; });
  g_entries = entries;
  if (!reload) return;
  for (Art& a : g_art) FreeArt(a);
  g_art.assign(entries.size(), Art{});
  for (size_t i = 0; i < entries.size(); ++i) LoadArt(i);
  g_fades.assign(entries.size(), 0.f);
}

void SetMusic(const music::Frame& f) { g_frame = f; }
void SetMotion(float k) { g_motion = std::clamp(k, 0.f, 1.f); }
void SetReactive(bool on) { g_reactive = on; }

void StartWarp(int i) {
  g_warp = i;
  g_warp_t = 0.0;
}
bool Warping() { return g_warp >= 0; }

void Draw(SDL_Renderer* ren, int sel, double dt_in, const std::string& message) {
  if (g_entries.empty()) return;
  SDL_GetRenderOutputSize(ren, &g_w, &g_h);
  const float dt = float(std::min(dt_in, 0.05));
  const int n = int(g_entries.size());
  sel = std::clamp(sel, 0, n - 1);
  static bool first = true;
  if (first) {   // start on the selected one, no scroll in
    g_pos = float(sel);
    g_fades[sel] = 1.f;
    first = false;
  }
  g_time += dt * g_motion;
  UpdateMusic(dt, float(g_time));
  // eased scroll
  g_pos += (sel - g_pos) * (1 - std::pow(0.0005f, dt));
  for (int i = 0; i < n; ++i) g_fades[i] += ((i == sel ? 1.f : 0.f) - g_fades[i]) * (1 - std::pow(0.0001f, dt));

  SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
  SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
  SDL_RenderClear(ren);
  const float w = W(), h = H();

  // backdrop: the blurred covers, crossfaded, then each program's own light synth
  for (int i = 0; i < n; ++i) {
    const float a = g_fades[i];
    if (a < 0.01f) {
      g_art[i].fb_live = false;
      continue;
    }
    if (g_art[i].blur) {
      const float s = std::max(w / 45.f, h / 60.f);
      Sprite(g_art[i].blur, (w - 45 * s) / 2, (h - 60 * s) / 2, 45 * s, 60 * s, {1, 1, 1}, a * 0.45f);
    }
    const float m = StyleOf(g_entries[i].id).motion;
    Background(size_t(i), float(g_time) * (0.25f + m), a, dt * g_motion);
  }
  Sprite(g_vignette, 0, 0, w, h, {1, 1, 1}, 1.f);

  // panels, the far ones first
  const float ph = h * 0.54f, pw = ph * 0.75f, gap = pw * 0.18f, cy = h * 0.4f;
  std::vector<int> order(n);
  for (int i = 0; i < n; ++i) order[i] = i;
  std::sort(order.begin(), order.end(), [](int a, int b) { return std::fabs(a - g_pos) > std::fabs(b - g_pos); });
  for (int i : order) {
    const Art& art = g_art[i];
    const Entry& e = g_entries[i];
    const Col ac = StyleOf(e.id).accent;
    const float d = i - g_pos, ad = std::fabs(d), sc = 1 - std::min(ad, 2.f) * 0.2f;
    const float pwi = pw * sc, phi = ph * sc;
    const float x = w / 2 + d * (pw * 0.78f + gap) - pwi / 2 + (d > 0 ? 1 : d < 0 ? -1 : 0) * std::min(ad, 1.f) * pw * 0.08f;
    const float y = cy - phi / 2;
    if (x > w || x + pwi < 0) continue;
    const float focus = std::max(0.f, 1 - ad);
    Fill(x, y, pwi, phi, {0, 0, 0}, 1);
    if (art.cover) Sprite(art.cover, x, y, pwi, phi, {1, 1, 1}, 1);
    else {   // no art: the title on a dark panel
      Fill(x, y, pwi, phi, {0.06f, 0.06f, 0.1f}, 1);
      Text(e.title, x + pwi / 2, y + phi * 0.45f, Fit(e.title, pwi / 40, pwi * 0.85f), ac, 1);
    }
    if (!e.ready) Fill(x, y, pwi, phi, {0, 0, 0}, 0.55f);   // can't start: greyed
    Fill(x, y, pwi, phi, {0, 0, 0}, std::min(0.65f, ad * 0.45f));
    // the frame glows with the beat on the selected panel
    const float lw = std::max(1.f, h / 600) * (1 + focus) * (1 + 0.5f * focus * g_mus.pulse);
    const float ea = 0.35f + 0.6f * focus;
    const float gl = 3 + 5 * focus * (1 + g_mus.pulse);
    Glow(x, y, x + pwi, y, lw, ac, ea, gl);
    Glow(x + pwi, y, x + pwi, y + phi, lw, ac, ea, gl);
    Glow(x + pwi, y + phi, x, y + phi, lw, ac, ea, gl);
    Glow(x, y + phi, x, y, lw, ac, ea, gl);
    // reflection: the cover's bottom third mirrored below it, fading out (vertex alpha: no dark box)
    if (art.cover) {
      const float ra = 0.2f * (0.4f + 0.6f * focus), rh = phi * 0.36f, v0 = 1.f - 0.36f;
      const SDL_FColor top{1, 1, 1, ra}, bot{1, 1, 1, 0};
      const SDL_Vertex v[4] = {{{x, y + phi}, top, {0, 1}}, {{x + pwi, y + phi}, top, {1, 1}},
                               {{x, y + phi + rh}, bot, {0, v0}}, {{x + pwi, y + phi + rh}, bot, {1, v0}}};
      const int idx[6] = {0, 1, 2, 1, 3, 2};
      SDL_SetTextureColorModFloat(art.cover, 1, 1, 1);
      SDL_SetTextureAlphaModFloat(art.cover, 1);
      SDL_RenderGeometry(g_ren, art.cover, v, 4, idx, 6);
    }
  }

  // the title and the info of the one in focus (fades in as the scroll settles)
  const Entry& e = g_entries[sel];
  const Col ac = StyleOf(e.id).accent;
  const float show = std::max(0.f, 1 - std::fabs(sel - g_pos) * 2.5f);
  const float logo_top = cy + ph / 2 + h * 0.025f;
  const bool helping = !e.help.empty();
  const float logo_box = helping ? h * 0.05f : h * 0.08f;
  const float logo_h = Logo(size_t(sel), w / 2, logo_top, w * 0.8f, logo_box, float(g_time), show);
  const float u = std::max(1.5f, h / 330.f);
  float ty = logo_top + std::max(logo_h, logo_box) + h * 0.015f;
  Text(e.line1, w / 2, ty, u, ac, show);
  ty += u * 11;
  if (!helping) {
    Text(e.line2, w / 2, ty, u * 0.8f, {180 / 255.f, 180 / 255.f, 200 / 255.f}, show * 0.8f);
    ty += u * 10;
    if (!e.blurb.empty()) {
      Text(e.blurb, w / 2, ty, Fit(e.blurb, u * 0.8f, w * 0.9f), {0.85f, 0.85f, 0.95f}, show * 0.9f, 0, 0.5f);
      ty += u * 10;
    }
  }
  if (!e.status.empty()) {
    Text(e.status, w / 2, ty, u * 0.9f, {1, 160 / 255.f, 60 / 255.f}, show);
    ty += u * 10;
  }
  // the help: each line scaled to fit the width, the block kept clear of the hint row at the bottom
  if (!e.help.empty()) {
    const float hu = u * 0.7f;
    ty = std::min(ty, h * 0.94f - float(e.help.size()) * hu * 11.f - u * 2);
    for (const std::string& line : e.help) {
      Text(line, w / 2, ty, Fit(line, hu, w * 0.94f), {1, 190 / 255.f, 110 / 255.f}, show, 0, 0.6f);
      ty += hu * 11.f;
    }
  }
  if (!message.empty()) Text(message, w / 2, ty + u * 2, Fit(message, u * 0.8f, w * 0.94f), {1, 1, 0.3f}, 1);

  // header, position dots, hints
  Text("LIGHTSYNTH COLLECTION", w / 2, h * 0.035f, u * 1.2f, Hsl(float(g_time) * 20, 1, 0.65f), 1,
       0, 1 + g_mus.pulse);
  for (int i = 0; i < n; ++i) {
    const float s = i == sel ? u * 2.4f : u * 1.4f;
    Fill(w / 2 + (i - (n - 1) / 2.f) * u * 7 - s / 2, h * 0.085f - s / 2, s, s,
         i == sel ? StyleOf(g_entries[i].id).accent : Col{1, 1, 1}, i == sel ? 1.f : 0.25f);
  }
  const std::string hints = "< >  CHOOSE     A  " + e.action + (e.history ? "     X  HISTORY" : "") +
                            (e.manual ? "     Y  MANUAL" : "") + "     BACK  SETTINGS     B  QUIT";
  Text(hints, w / 2, h - h * 0.04f, Fit(hints, u * 0.8f, w * 0.96f), {120 / 255.f, 200 / 255.f, 1}, 0.8f);

  // the start warp: beams rushing out of the panel, then white
  if (g_warp >= 0) {
    g_warp_t += dt;
    const float k = float(std::min(1.0, g_warp_t / 0.7));
    const Col c = StyleOf(g_entries[g_warp].id).accent;
    for (int i = 0; i < 40; ++i) {
      const float q = i / 40.f * 2 * kPi, r0 = h * 0.4f * k, r1 = r0 + h * k * 1.2f;
      Beam(w / 2 + std::cos(q) * r0, cy + std::sin(q) * r0, w / 2 + std::cos(q) * r1, cy + std::sin(q) * r1, 4 + k * 14, c,
           0.7f * k);
    }
    Fill(0, 0, w, h, {1, 1, 1}, std::max(0.f, (k - 0.55f) / 0.45f));
    if (g_warp_t >= 0.75) g_warp = -1;
  }
}

int DrawCard(SDL_Renderer* ren, int i, const std::vector<std::string>& paragraphs, int scroll) {
  SDL_GetRenderOutputSize(ren, &g_w, &g_h);
  if (i < 0 || i >= int(g_entries.size())) return 0;
  const Entry& e = g_entries[i];
  const float w = W(), h = H(), u = std::max(1.5f, h / 330.f);
  const Col ac = StyleOf(e.id).accent;
  Fill(0, 0, w, h, {0, 0, 0}, 0.75f);
  const float pw = std::min(w * 0.92f, std::max(w * 0.6f, u * 6 * 80)), ph = h * 0.84f;
  const float x = (w - pw) / 2, y = (h - ph) / 2;
  Fill(x, y, pw, ph, {0.02f, 0.02f, 0.05f}, 0.95f);
  const float lw = std::max(1.f, h / 600) * 1.5f;
  Glow(x, y, x + pw, y, lw, ac, 0.9f, 6);
  Glow(x + pw, y, x + pw, y + ph, lw, ac, 0.9f, 6);
  Glow(x + pw, y + ph, x, y + ph, lw, ac, 0.9f, 6);
  Glow(x, y + ph, x, y, lw, ac, 0.9f, 6);
  // the cover beside the text when there is room
  const Art& art = g_art[i];
  float tx = x + u * 10, tw = pw - u * 20;
  if (art.cover && pw > h * 0.9f) {
    const float ch = ph * 0.5f, cw = ch * 0.75f;
    Sprite(art.cover, x + u * 10, y + ph * 0.18f, cw, ch, {1, 1, 1}, 1);
    tx += cw + u * 10;
    tw -= cw + u * 10;
  }
  float ty = y + u * 10;
  const float tu = Fit(e.title, u * 1.6f, pw - u * 20);
  Text(e.title, w / 2, ty, tu, ac, 1, 0, 1.2f);
  ty += tu * 7 + u * 6;
  Text(e.line1 + "  -  " + e.line2, w / 2, ty, Fit(e.line1 + "  -  " + e.line2, u * 0.9f, pw - u * 20),
       {0.75f, 0.75f, 0.85f}, 1, 0, 0.4f);
  ty += u * 16;
  // the text: wrapped to the width, a blank line between paragraphs, scrolled
  const float bu = std::max(1.2f, std::min(u * 0.85f, tw / (6.f * 48)));   // at least ~48 characters a line
  const size_t cols = size_t(std::max(20.f, tw / (bu * 6)));
  std::vector<std::string> lines;
  for (const std::string& p : paragraphs) {
    if (!lines.empty()) lines.push_back("");
    for (std::string& l : Wrap(p, cols)) lines.push_back(std::move(l));
  }
  const float lh = bu * 11, bottom = y + ph - u * 20;
  const int fit = std::max(1, int((bottom - ty) / lh));
  scroll = std::clamp(scroll, 0, std::max(0, int(lines.size()) - fit));
  for (int k = scroll; k < int(lines.size()) && k < scroll + fit; ++k)
    Text(lines[k], tx, ty + (k - scroll) * lh, bu, {0.9f, 0.92f, 1.f}, 1, -1, 0.3f);
  const bool more = int(lines.size()) > fit;
  std::string hint = more ? "^ v  SCROLL     A  START" : "A  START";
  if (e.manual) hint += "     Y  MANUAL";
  hint += "     X / B  CLOSE";
  Text(hint, w / 2, y + ph - u * 12, Fit(hint, u * 0.9f, pw - u * 20), {120 / 255.f, 200 / 255.f, 1}, 1);
  return scroll;
}

int DrawManual(SDL_Renderer* ren, int i, const std::vector<std::string>& lines, int scroll, int* page, int* total) {
  SDL_GetRenderOutputSize(ren, &g_w, &g_h);
  if (i < 0 || i >= int(g_entries.size())) return 0;
  const Entry& e = g_entries[i];
  const float w = W(), h = H(), u = std::max(1.5f, h / 330.f);
  const Col ac = StyleOf(e.id).accent;
  Fill(0, 0, w, h, {0, 0, 0}, 0.85f);
  const float pw = w * 0.96f, ph = h * 0.94f, x = (w - pw) / 2, y = (h - ph) / 2;
  Fill(x, y, pw, ph, {0.015f, 0.015f, 0.035f}, 0.97f);
  const float lw = std::max(1.f, h / 600) * 1.5f;
  Glow(x, y, x + pw, y, lw, ac, 0.9f, 6);
  Glow(x + pw, y, x + pw, y + ph, lw, ac, 0.9f, 6);
  Glow(x + pw, y + ph, x, y + ph, lw, ac, 0.9f, 6);
  Glow(x, y + ph, x, y, lw, ac, 0.9f, 6);
  const std::string head = e.title + " - THE MANUAL";
  const float hu = Fit(head, u * 1.2f, pw - u * 20);
  Text(head, w / 2, y + u * 6, hu, ac, 1, 0, 1.1f);
  // the text: at least 82 characters a line (Trip-A-Tron's manual is set at 78)
  const float tx = x + u * 10, tw = pw - u * 26;
  const float bu = std::max(1.f, std::min(u * 0.8f, tw / (6.f * 82)));
  const size_t cols = size_t(std::max(40.f, tw / (bu * 6)));
  // wrapped once per manual and width
  static const std::vector<std::string>* cached_src = nullptr;
  static size_t cached_cols = 0;
  static std::vector<std::string> wrapped;
  if (cached_src != &lines || cached_cols != cols) {
    cached_src = &lines;
    cached_cols = cols;
    wrapped.clear();
    for (const std::string& l : lines) {
      if (l.size() <= cols) {
        wrapped.push_back(l);
        continue;
      }
      const size_t indent = std::min(l.find_first_not_of(' ') == std::string::npos ? 0 : l.find_first_not_of(' '),
                                     cols / 3);
      const std::string pad(indent, ' ');
      for (const std::string& part : Wrap(l, cols - indent)) wrapped.push_back(pad + part);
    }
  }
  const float top = y + u * 6 + hu * 7 + u * 8, bottom = y + ph - u * 16, lh = bu * 10.5f;
  const int fit = std::max(1, int((bottom - top) / lh));
  const int n = int(wrapped.size());
  scroll = std::clamp(scroll, 0, std::max(0, n - fit));
  for (int k = scroll; k < n && k < scroll + fit; ++k)
    Text(wrapped[k], tx, top + (k - scroll) * lh, bu, {0.9f, 0.92f, 1.f}, 1, -1, 0.25f);
  // the scroll bar
  if (n > fit) {
    const float bx = x + pw - u * 8, bh = bottom - top;
    Fill(bx, top, u * 2, bh, {1, 1, 1}, 0.08f);
    const float t0 = bh * scroll / n, t1 = bh * std::min(n, scroll + fit) / n;
    Fill(bx, top + t0, u * 2, std::max(u * 3, t1 - t0), ac, 0.85f);
  }
  char pos[48];
  std::snprintf(pos, sizeof pos, "%d%%", n > fit ? int(100.f * scroll / std::max(1, n - fit) + 0.5f) : 100);
  const std::string hint = std::string("^ v  SCROLL     < >  PAGE     LB RB  10 PAGES     B / Y  CLOSE     ") + pos;
  Text(hint, w / 2, y + ph - u * 11, Fit(hint, u * 0.85f, pw - u * 20), {120 / 255.f, 200 / 255.f, 1}, 1);
  if (page) *page = fit;
  if (total) *total = n;
  return scroll;
}

void SetMore(const std::vector<MoreItem>& items, int first_ours) {
  for (SDL_Texture* t : g_more_art)
    if (t) SDL_DestroyTexture(t);
  g_more = items;
  g_more_ours = first_ours;
  g_more_art.assign(items.size(), nullptr);
  for (size_t i = 0; i < items.size(); ++i)
    if (SDL_Surface* s = LoadRGBA(g_dir / ("more_" + items[i].key + ".png"))) {
      g_more_art[i] = MakeTexture(s, SDL_BLENDMODE_BLEND);
      SDL_DestroySurface(s);
    }
  g_more_snap = true;
}

// The list over the picker (the Tempest Collection's DrawMore): a heading, then one row per game - its wide picture,
// title, line and (selected) what A does - scrolled to keep the selection in view.
void DrawMore(SDL_Renderer* ren, int sel, double dt_in, const std::string& message) {
  if (g_more.empty()) return;
  SDL_GetRenderOutputSize(ren, &g_w, &g_h);
  const float dt = float(std::min(dt_in, 0.05));
  const float w = W(), h = H(), u = std::max(1.5f, h / 330.f);
  const Col ac = StyleOf("more").accent, magenta{1, 80 / 255.f, 1}, dim{0.7f, 0.72f, 0.8f};
  const int n = int(g_more.size());
  sel = std::clamp(sel, 0, n - 1);
  Fill(0, 0, w, h, {3 / 255.f, 2 / 255.f, 10 / 255.f}, 0.97f);
  BgMore(float(g_time) * 0.6f, 0.6f);
  auto fit = [&](const std::string& s, float size, float width) {
    return std::min(size, width / std::max(1.f, float(s.size()) * 6.f));
  };
  // the heading
  const std::string h1 = "IF YOU LIKE THESE LIGHT SYNTHS, TRY THESE", h2 = "OTHER EXCELLENT LLAMASOFT GAMES:";
  const float hu = fit(h1, u * 1.2f, w * 0.94f);
  Text(h1, w / 2, h * 0.04f, hu, magenta, 1, 0, 1.2f);
  Text(h2, w / 2, h * 0.04f + hu * 11, hu, magenta, 1, 0, 1.2f);
  // the rows
  const float top = h * 0.04f + hu * 24, bottom = h * 0.9f, view = bottom - top;
  const float rh = std::min(h * 0.17f, view / 3.2f), ah = rh * 0.84f, aw = ah * 920.f / 430.f;
  const float cw = std::min(w * 0.94f, aw + u * 6 * 36), x0 = (w - cw) / 2, tx = x0 + aw + u * 8, tw = cw - aw - u * 10;
  const float label_h = u * 18;
  auto row_y = [&](int i) { return i * rh + (g_more_ours >= 0 && i >= g_more_ours ? label_h : 0.f); };
  const float total = row_y(n - 1) + rh;
  const float target = std::clamp(row_y(sel) + rh / 2 - view / 2, 0.f, std::max(0.f, total - view));
  if (g_more_snap) g_more_scroll = target, g_more_snap = false;
  g_more_scroll += (target - g_more_scroll) * (1 - std::pow(0.0005f, dt));
  const SDL_Rect clip{0, int(top), g_w, int(view)};
  SDL_SetRenderClipRect(ren, &clip);
  for (int i = 0; i < n; ++i) {
    const float y = top + row_y(i) - g_more_scroll;
    if (g_more_ours >= 0 && i == g_more_ours) {
      const std::string lab = "FREE ON GITHUB - OUR OTHER COLLECTIONS AND MORE";
      Text(lab, w / 2, y - label_h + u * 5, fit(lab, u * 0.95f, cw), {120 / 255.f, 200 / 255.f, 1}, 1, 0, 0.8f);
    }
    if (y > bottom || y + rh < top) continue;
    const MoreItem& m = g_more[i];
    const bool on = i == sel;
    const float ay = y + (rh - ah) / 2;
    if (on) {   // the selected row: a lit band with glowing edges
      Fill(x0 - u * 3, y + u, cw + u * 6, rh - u * 2, ac, 0.10f);
      const float lw = std::max(1.f, h / 600) * 1.5f, y0 = y + u, y1 = y + rh - u;
      Glow(x0 - u * 3, y0, x0 + cw + u * 3, y0, lw, ac, 0.9f, 6);
      Glow(x0 - u * 3, y1, x0 + cw + u * 3, y1, lw, ac, 0.9f, 6);
    }
    if (g_more_art[i]) Sprite(g_more_art[i], x0, ay, aw, ah, {1, 1, 1}, on ? 1.f : 0.7f);
    else Fill(x0, ay, aw, ah, {0.15f, 0.15f, 0.2f}, 1);
    const float tu = fit(m.title, u * 1.3f, tw);
    float ty = y + rh * 0.24f;
    Text(m.title, tx, ty, tu, on ? ac : Col{1, 1, 1}, on ? 1.f : 0.8f, -1, on ? 1.2f : 0.5f);
    ty += tu * 7 + u * 6;
    Text(m.line, tx, ty, fit(m.line, u * 0.85f, tw), dim, on ? 1.f : 0.7f, -1, 0.3f);
    ty += u * 0.85f * 7 + u * 6;
    if (on) Text("A  " + m.open, tx, ty, fit("A  " + m.open, u * 0.85f, tw), {120 / 255.f, 200 / 255.f, 1}, 1, -1, 0.5f);
  }
  SDL_SetRenderClipRect(ren, nullptr);
  if (!message.empty()) Text(message, w / 2, h - h * 0.075f, u * 0.8f, {1, 1, 0.3f}, 1);
  Text("^ v  CHOOSE     A  OPEN THE PAGE     B  BACK", w / 2, h - h * 0.04f, u * 0.8f, {120 / 255.f, 200 / 255.f, 1}, 0.8f);
}

void DrawStarting(SDL_Renderer* ren, int i, const std::string& text) {
  SDL_GetRenderOutputSize(ren, &g_w, &g_h);
  SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
  SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
  SDL_RenderClear(ren);
  const float w = W(), h = H(), u = std::max(1.5f, h / 330.f);
  if (i >= 0 && i < int(g_entries.size())) {
    Logo(size_t(i), w / 2, h * 0.36f, w * 0.7f, h * 0.12f, 0.f, 1.f);
    Text(text, w / 2, h * 0.6f, Fit(text, u, w * 0.9f), StyleOf(g_entries[i].id).accent, 1);
  } else {
    Text(text, w / 2, h / 2, u, {1, 1, 0.3f}, 1);
  }
}

void DrawShowCaption(SDL_Renderer* ren, const std::string& id, const std::string& title, const std::string& line,
                     float a) {
  SDL_GetRenderOutputSize(ren, &g_w, &g_h);
  const float w = W(), h = H(), u = std::max(2.f, h / 200.f);
  const Col ac = StyleOf(id).accent;
  const float x = w * 0.06f, y = h * 0.8f;
  // a dark band behind it, fading off to the right
  const SDL_FColor dark{0, 0, 0, 0.55f * a}, clear{0, 0, 0, 0};
  const float bx = 0, by = y - u * 5, bw = w * 0.6f, bh = u * 24;
  const SDL_Vertex v[4] = {{{bx, by}, dark, {0, 0}}, {{bx + bw, by}, clear, {0, 0}},
                           {{bx, by + bh}, dark, {0, 0}}, {{bx + bw, by + bh}, clear, {0, 0}}};
  const int idx[6] = {0, 1, 2, 1, 3, 2};
  SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
  SDL_RenderGeometry(ren, nullptr, v, 4, idx, 6);
  Glow(x - u * 2, y - u * 2, x - u * 2, y + u * 16, std::max(1.f, u / 2), ac, a, 4);
  Text(title, x, y, u * 1.4f, ac, a, -1, 1.5f);
  Text(line, x, y + u * 11, u * 0.8f, {0.85f, 0.85f, 0.95f}, a * 0.9f, -1, 0.5f);
}

void DrawShowMark(SDL_Renderer* ren, const std::string& text, int row, float a) {
  SDL_GetRenderOutputSize(ren, &g_w, &g_h);
  const float w = W(), h = H(), u = std::max(1.5f, h / 360.f);
  Text(text, w * 0.96f, h * 0.05f + row * u * 11, u, {0.85f, 0.7f, 1.f}, a, 1, 1.f);
}

void DrawShowNote(SDL_Renderer* ren, const std::string& text, float a) {
  SDL_GetRenderOutputSize(ren, &g_w, &g_h);
  const float w = W(), h = H(), u = std::max(1.5f, h / 330.f);
  Text(text, w / 2, h * 0.92f, Fit(text, u, w * 0.9f), {0.85f, 0.7f, 1.f}, a * (0.6f + 0.2f * std::sin(float(g_time) * 3)));
}

}  // namespace lsview
