// nr_pixfont.h - the Lightsynth Collection's glowing 5x7 pixel font (src/pixfont.h) for Neon Rev's settings menu
// (lsmenu.cpp), as neon\src\neon_pixfont.h but drawn into a list of coloured triangles (screen pixels, Direct3D 9's
// pre-transformed XYZRHW + DIFFUSE vertices) that the d3d9 proxy draws over the game's frame before it is presented.
// BeginFrame empties the list; Vertices() is what to draw (a triangle list), alpha-blended.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pixfont {

struct Col { float r, g, b; };

struct Vertex { float x, y, z, rhw; uint32_t colour; };   // D3DFVF_XYZRHW | D3DFVF_DIFFUSE (ARGB)

// Characters beyond ASCII in the font: section chevrons.
constexpr char kFolded = '\x01';   // a small triangle pointing right
constexpr char kOpen = '\x02';     // pointing down

void BeginFrame();
void EndFrame();
const std::vector<Vertex>& Vertices();
bool HasGlyph(char c);
// Width of s in pixels; unit = one font pixel (a character is 6 units wide with its gap, 7 tall).
float TextWidth(const std::string& s, float unit);
// align: 0 centred on x, > 0 right edge at x, < 0 left edge at x. glow 0 = none.
void Text(const std::string& s, float x, float y, float unit, Col c, float a, int align = 0, float glow = 1.f);
// A glowing line: a wide faint line and a thin bright core.
void Glow(float x0, float y0, float x1, float y1, float width, Col c, float a, float glow = 4.f);
void Rect(float x, float y, float w, float h, Col c, float a);

}  // namespace pixfont
