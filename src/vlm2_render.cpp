// VLM-2 native renderer routines - see vlm2_render.h. Fixed point as the MPE does it, so the frames match the N501's
// (checked against the recorded ones: vlm2test --records).
#include "vlm2_render.h"

#include <algorithm>
#include <cstdlib>

namespace vlm2 {
namespace {

// ---- MPE arithmetic
int32_t Mul(int32_t a, int32_t b, int shift) { return int32_t((int64_t(a) * int64_t(b)) >> shift); }
int Msb(int32_t n) {  // significant bits
  if (uint32_t(n) + 1 <= 1) return 0;
  uint32_t u = uint32_t(n ^ (n >> 31)), k = 0;
  while (u) { ++k; u >>= 1; }
  return int(k);
}
int32_t Ls(int32_t v, int sh) { return sh >= 0 ? int32_t(uint32_t(v) >> sh) : int32_t(uint32_t(v) << -sh); }
int32_t As(int32_t v, int sh) { return sh >= 0 ? v >> sh : int32_t(uint32_t(v) << -sh); }

// Reciprocal (the routines' $20300E06): a table guess (block 0 at $201001B0: 128 entries, from the bank) and two Newton
// steps. x > 0; returns the mantissa, *e = the exponent the caller shifts by (e_in - Msb(x) + 29).
int32_t Recip(const Local& m, int32_t x, int32_t* e) {
  const int b = Msb(x);
  const int32_t idx = As(x, b - 10);
  *e = b - *e + 29;
  const int32_t y0 = int32_t(m.U32((0x200FFFB0u + uint32_t(idx)) & ~3u));
  int32_t t = 0x40000000 - Mul(y0, x, b);
  const int32_t y1 = Mul(t, y0, 29);
  t = 0x40000000 - Mul(y1, x, b);
  return Mul(y1, t, 29);
}

// Sine and cosine ($20300E4C): angle 0x10000 = a turn; 2.30 results. A quarter's polynomial in x^2, both ends.
void SinCos(uint32_t a, int32_t* c, int32_t* s) {
  const uint32_t q = (a >> 12) & 0xC;
  int32_t r1 = 0, r6 = 0x40000000;
  if ((a << 18) != 0) {
    const int32_t x = int32_t((a << 18) >> 2), y = 0x40000000 - x;
    const int32_t x2 = Mul(x, x, 30), y2 = Mul(y, y, 30);
    const int32_t k[4] = {int32_t(0xFFB901AF), 0x051573CA, int32_t(0xD6A9B10A), 0x6487D705};
    r1 = Mul(x2, k[0], 30) + k[1];
    r6 = Mul(y2, k[0], 30) + k[1];
    r1 = Mul(x2, r1, 30) + k[2];
    r6 = Mul(y2, r6, 30) + k[2];
    r1 = Mul(x2, r1, 30) + k[3];
    r6 = Mul(y2, r6, 30) + k[3];
    r1 = Mul(x, r1, 30);
    r6 = Mul(y, r6, 30);
  }
  switch (q) {
    case 0: *c = r6; *s = r1; break;
    case 4: *c = -r1; *s = r6; break;
    case 8: *c = -r6; *s = -r1; break;
    default: *c = r1; *s = -r6; break;
  }
}

// ---- pixels: 16-bit components as the MPE's pixel registers hold them (Y << 6; Cr, Cb signed, - 128 << 6)
struct Px { int16_t c[3]; };
Px Load(uint32_t w) {
  Px p;
  p.c[0] = int16_t((w >> 24) << 6);
  p.c[1] = int16_t((int32_t((w >> 16) & 0xFF) - 128) << 6);
  p.c[2] = int16_t((int32_t((w >> 8) & 0xFF) - 128) << 6);
  return p;
}
uint32_t Store(const Px& p, uint32_t old) {
  const int y = std::clamp(p.c[0] >> 6, 0, 255);
  const int cr = std::clamp(p.c[1] >> 6, -128, 127) + 128, cb = std::clamp(p.c[2] >> 6, -128, 127) + 128;
  return uint32_t(y) << 24 | uint32_t(cr) << 16 | uint32_t(cb) << 8 | (old & 0xFF);
}
int16_t Scale(int32_t f14, int16_t v) { return int16_t((f14 * int32_t(v)) >> 14); }  // mul_p >>#30, top half

uint32_t Get(const Frame& f, int x, int y) {
  const uint8_t* p = f.px + (size_t(y) * f.stride + x) * 4;
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
void Put(const Frame& f, int x, int y, uint32_t w) {
  uint8_t* p = f.px + (size_t(y) * f.stride + x) * 4;
  p[0] = uint8_t(w >> 24); p[1] = uint8_t(w >> 16); p[2] = uint8_t(w >> 8); p[3] = uint8_t(w);
}

constexpr uint32_t kRec = 0x20100080, kTile = 0x201009B0, kLine = 0x20100E50;

}  // namespace

// The feedback (routine 5; the Jaguar's DVF): each pixel of the band's view is the previous frame sampled through
// an affine map - zoom, rotation and shift about the centre - blended bilinearly and faded:
// fade + (sample - fade) * decay. The view is done in blocks of N x N pixels (N <= 32, as many as keep a block's
// source within 16 x 16); each block copies its 16 x 16 source tile into local memory (outside the buffer: the edge
// colour) and samples from it. As on the N501 the last column and row of the band are left alone, the map's own
// centre is (90, 60) while the view's is 0x7FEF / 0x10000 of the record's (89.95, 59.97), and each strip of blocks
// starts N * (step << 8) >> 8 further on, not N steps.
void Feedback(Ctx& ctx, const Frame& src, const Frame& dst) {
  Local& m = ctx.m;
  if (m.U32(0x201001A8) == 0) return;  // no previous frame yet
  if (const uint32_t n = m.U32(kRec + 0x24)) m.Set(kRec + 0x2C, m.U32(0x20100048 + 4 * (n - 1)));  // fade colour
  uint32_t w[16];
  for (int i = 0; i < 16; ++i) w[i] = m.U32(kRec + 4 * i);
  const uint32_t geo = m.U32(0x2010003C);
  const int32_t sx = int32_t(geo >> 16) + 0x11, sy = int32_t(geo & 0xFFFF) + 0x11;
  const int32_t shx = Mul(sx, int32_t(w[2]), 16), shy = Mul(sy, int32_t(w[3]), 16);
  const int32_t bw = Mul(sx, int32_t(w[1] >> 16), 16), bh = Mul(sy, int32_t(w[1] & 0xFFFF), 16);
  const int32_t zx = int32_t(w[4]), zy = int32_t(w[5]);
  const uint32_t rot = w[6] | 1;

  // the forward map (10.22) for the bounding box, the reciprocals of the zooms (8.24)
  int32_t c, s;
  SinCos(rot, &c, &s);
  const int32_t f00 = Mul(zx, c, 24), f01 = Mul(zy, -s, 24), f10 = Mul(zx, s, 24), f11 = Mul(zy, c, 24);
  auto inv = [&](int32_t z) {
    int32_t e = 16;
    const int32_t q = Recip(m, std::abs(z), &e), r = Ls(q, e - 24);
    return z < 0 ? -r : r;
  };
  const int32_t izx = inv(zx), izy = inv(zy);

  // the block size: a 14-pixel step's footprint
  int32_t n;
  {
    int32_t rx = Mul(zy, izx, 24), ry = Mul(zx, izy, 24);
    const bool nx = rx < 0, ny = ry < 0;
    rx = std::min(std::abs(rx), 0x10000);
    ry = std::min(std::abs(ry), 0x10000);
    if (nx) rx = -rx;
    if (ny) ry = -ry;
    int32_t e = 30;
    const int32_t sum = std::abs(c) + std::abs(s);
    const int32_t q = Recip(m, sum, &e), k = Ls(q, e - 16);
    const int32_t t = std::abs(Mul(Mul(std::abs(s), 14, 14), k, 16));
    int32_t p0 = -0x70000, p1 = t - 0x70000, p2 = 0xE0000 - t - 0x70000, p3 = -0x70000;
    const int32_t a = Mul(zx, std::abs(c), 30), b = Mul(zy, -std::abs(s), 30);
    p0 = Mul(a, Mul(rx, p0, 16), 16);
    p2 = Mul(a, Mul(rx, p2, 16), 16);
    p1 = Mul(b, Mul(ry, p1, 16), 16);
    p3 = Mul(b, Mul(ry, p3, 16), 16);
    n = int32_t(uint32_t(std::abs((p2 + p3) - (p0 + p1))) >> 16);
    if (n > 32) n = 32;
  }
  if (n <= 0) return;

  // the bounding box of the map's corners (+-bw, +-bh), sorted by y
  int32_t cx_[4], cy_[4];
  {
    const int32_t xs[4] = {-bw, bw, bw, -bw}, ys[4] = {-bh, -bh, bh, bh};
    for (int i = 0; i < 4; ++i) {
      cx_[i] = Mul(xs[i], f00, 6) + Mul(ys[i], f01, 6);
      cy_[i] = Mul(xs[i], f10, 6) + Mul(ys[i], f11, 6);
    }
    auto order = [&](int i, int j) {
      if (cy_[j] - cy_[i] < 0) { std::swap(cy_[i], cy_[j]); std::swap(cx_[i], cx_[j]); }
    };
    order(0, 1); order(0, 2); order(0, 3); order(1, 2); order(1, 3); order(2, 3);
  }
  int32_t x0 = std::min(cx_[1], cx_[2]), wd = std::abs(cx_[2] - cx_[1]);
  int32_t y0 = cy_[0], ht = cy_[3] - cy_[0];
  const uint32_t xr = m.U32(0x20100030), yr = m.U32(0x20100034);
  const int32_t xmin = int32_t(xr << 16), xmax = int32_t(xr >> 16 << 16);
  const int32_t ymin = int32_t(yr << 16), ymax = int32_t(yr >> 16 << 16);
  const int32_t vcx = Mul(int32_t(geo >> 16), int32_t(w[0]), 16);
  const int32_t vcy = Mul(int32_t(geo & 0xFFFF), int32_t(w[0] << 16), 16);
  {
    const int32_t ax = x0 + vcx, ay = y0 + vcy;
    if (ax - xmax >= 0 || ay - ymax >= 0) return;
    const int32_t rx = ax + wd, ry = ay + ht;
    if (rx - xmin <= 0 || ry - ymin <= 0) return;
    if (ax - xmin < 0) { wd += ax - xmin; x0 -= ax - xmin; }
    if (ay - ymin < 0) { ht += ay - ymin; y0 -= ay - ymin; }
    if (rx - xmax > 0) wd -= rx - xmax;
    if (ry - ymax > 0) ht -= ry - ymax;
  }
  const int32_t W = int32_t(uint32_t(wd) >> 16), H = int32_t(uint32_t(ht) >> 16);

  // the inverse map (output -> source, relative to the centres)
  SinCos(0u - rot, &c, &s);
  const int32_t i00 = Mul(izx, c, 30), i01 = Mul(izx, -s, 30), i10 = Mul(izy, s, 30), i11 = Mul(izy, c, 30);
  const int32_t sux = Mul(i00, n, 8), svx = Mul(i10, n, 8);  // a strip of n columns on
  int32_t u = Mul(i00, x0, 24) + Mul(i01, y0, 24), v = Mul(i10, x0, 24) + Mul(i11, y0, 24);
  const int32_t dux = i00 >> 8, duy = i01 >> 8, dvx = i10 >> 8, dvy = i11 >> 8;

  const uint32_t edge = m.U32(kRec + 0x28);
  const Px fade = Load(m.U32(kRec + 0x2C));
  const int16_t decay = int16_t(w[7] >> 16);
  const int32_t hx = bw >> 1, hy = bh >> 1;
  int32_t wr = W, sxo = x0;
  for (;;) {  // strips of n columns
    int32_t bu = u, bv = v, by = y0;
    for (int32_t hr = H; ; ) {  // blocks of n rows
      const int32_t bwid = wr - n > 0 ? n : wr, bhgt = hr - n < 0 ? hr : n;
      hr -= n;
      // the block's source footprint -> its tile
      int32_t mu = bu, mv = bv;
      const int32_t u1 = bu + sux, v1 = bv + svx, ny_u = Mul(duy, n, 0), ny_v = Mul(dvy, n, 0);
      if (mu > u1) mu = u1;
      if (mv > v1) mv = v1;
      const int32_t u2 = ny_u + u1, v2 = v1 + ny_v, u3 = ny_u + mu, v3 = ny_v + mv;
      if (mu > u2) mu = u2;
      if (mv > v2) mv = v2;
      if (mu > u3) mu = u3;
      if (mv > v3) mv = v3;
      const int32_t tu = mu >> 16, tv = mv >> 16;
      const int32_t tx = tu + hx, ty = tv + hy;
      const bool skip = tx + 16 <= 0 || ty + 16 <= 0 || tx - bw >= 0 || ty - bh >= 0;
      if (!skip) {
        for (int r = 0; r < 16; ++r)
          for (int k = 0; k < 16; ++k) {
            const int x = tx + k, y = ty + r;
            const bool in = x >= 0 && x < bw && y >= 0 && y < bh;
            m.Set(kTile + uint32_t(r * 64 + k * 4), in ? Get(src, x + (shx >> 16), y + (shy >> 16)) : edge);
          }
        const int32_t lu = bu + shx - ((tu + (shx >> 16)) << 16), lv = bv + shy - ((tv + (shy >> 16)) << 16);
        for (int32_t row = 0; row < bhgt; ++row) {
          int32_t pu = lu + row * duy, pv = lv + row * dvy;
          const int ox = int(uint32_t(vcx + sxo) >> 16), oy = int(uint32_t(vcy + by + (row << 16)) >> 16);
          for (int32_t i = 0; i < bwid; ++i, pu += dux, pv += dvx) {
            auto at = [&](int32_t uu, int32_t vv) {
              const uint32_t a = (uint32_t(vv) >> 16 & 0xFFFF) * 16 + (uint32_t(uu) >> 16 & 0xFFFF);
              return Load(m.U32(kTile + a * 4));
            };
            const Px p00 = at(pu, pv), p10 = at(pu + 0x10000, pv), p01 = at(pu, pv + 0x10000),
                     p11 = at(pu + 0x10000, pv + 0x10000);
            const int32_t fu = (pu >> 2) & 0x3FFF, fv = (pv >> 2) & 0x3FFF;
            Px o;
            for (int ch = 0; ch < 3; ++ch) {
              const int16_t a = Scale(fu, int16_t(p10.c[ch] - p00.c[ch]));
              const int16_t b = Scale(fu, int16_t(p11.c[ch] - p01.c[ch]));
              const int16_t d = int16_t(b - int16_t(a + int16_t(p00.c[ch] - p01.c[ch])));
              int16_t t = int16_t(int16_t(p00.c[ch] + a) - fade.c[ch]);
              t = int16_t(t + Scale(fv, d));
              o.c[ch] = int16_t(Scale(decay, t) + fade.c[ch]);
            }
            const uint32_t lw = kLine + uint32_t(i) * 4;
            m.Set(lw, Store(o, m.U32(lw)));
          }
          for (int32_t i = 0; i < bwid; ++i) Put(dst, ox + i, oy, m.U32(kLine + uint32_t(i) * 4));
        }
      }
      if (hr <= 0) break;
      bu += Mul(n, duy, 0);
      bv += Mul(n, dvy, 0);
      by += n << 16;
    }
    u += sux;
    v += svx;
    sxo += n << 16;
    wr -= n;
    if (wr <= 0) break;
  }
}

namespace {

// The record's area (word 0 = x | y, word 1 = w | h, half pixels) in pixels, cut to the band ($20300B78). Also how
// much was cut at the top and the left (variant 2 starts its walk there).
struct Area { int32_t x, y, w, h, cut_top, cut_left; };
bool Clip(const Local& m, Area* a) {
  const uint32_t w0 = m.U32(kRec), w1 = m.U32(kRec + 4), g = m.U32(0x2010003C);
  const uint32_t rows = m.U32(0x20100034), cols = m.U32(0x20100030);
  const int32_t sx = int32_t(g >> 16), sy = int32_t(g & 0xFFFF);
  const int32_t x0 = Mul(sx, int32_t(w0), 32), y0 = Mul(sy, int32_t(w0 << 16), 32);
  const int32_t x1 = x0 + Mul(sx, int32_t(w1), 32) - 1, y1 = y0 + Mul(sy, int32_t(w1 << 16), 32) - 1;
  const int32_t ylast = int32_t(rows >> 16), yfirst = int32_t(rows & 0xFFFF);
  const int32_t xlast = int32_t(cols >> 16), xfirst = int32_t(cols & 0xFFFF);
  if (ylast - y0 < 0 || yfirst - y1 > 0 || xlast - x0 < 0 || xfirst - x1 > 0) return false;
  const int32_t ct = y0 < yfirst ? yfirst - y0 : 0, cb = ylast < y1 ? y1 - ylast : 0;
  const int32_t cl = x0 < xfirst ? xfirst - x0 : 0, cr = xlast < x1 ? x1 - xlast : 0;
  *a = {x0 + cl, y0 + ct, x1 - x0 + 1 - cl - cr, y1 - y0 + 1 - ct - cb, ct, cl};
  return true;
}

// Bilinear from four pixels and the 14-bit fractions, as the overlays' pixel loops do it (2.14 halves, wrapping).
Px Bilinear(const Px& p00, const Px& p10, const Px& p01, const Px& p11, int32_t fu, int32_t fv) {
  Px o;
  for (int ch = 0; ch < 3; ++ch) {
    const int16_t a = Scale(fu, int16_t(p10.c[ch] - p00.c[ch]));
    const int16_t b = Scale(fu, int16_t(p11.c[ch] - p01.c[ch]));
    const int16_t d = int16_t(b - int16_t(a + int16_t(p00.c[ch] - p01.c[ch])));
    o.c[ch] = int16_t(int16_t(p00.c[ch] + a) + Scale(fv, d));
  }
  return o;
}

constexpr uint32_t kTexture = 0x201005B0;

// Variant 2 ($2030088A): the texture (record word 9 = its bank offset; 16 x 16, wrapping) walked with steps that
// change as they go: u, v += a, b each pixel and a, b += word 6 (both halves); each row starts from the last by the
// row steps (words 7, 10), which change by word 11. Word 2, 3 = u, v at the area's centre. Keyed by its own
// brightness: dst + (texture - dst) * texture Y.
void LayerTexture(Ctx& ctx, const Frame& dst) {
  Local& m = ctx.m;
  Area ar;
  if (!Clip(m, &ar)) return;
  const uint32_t toff = m.U32(kRec + 0x24);
  if (ctx.bank && toff + 0x400 <= ctx.bank_size)
    for (uint32_t i = 0; i < 0x400; ++i) m.b[(kTexture & 0xFFF) + i] = ctx.bank[toff + i];
  uint32_t w[16];
  for (int i = 0; i < 16; ++i) w[i] = m.U32(kRec + 4 * i);
  const uint32_t g = m.U32(0x2010003C), t = m.U32(0x20100040);
  const int32_t sx = int32_t(g >> 16), sy = int32_t(g & 0xFFFF), tx = int32_t(t >> 16), ty = int32_t(t & 0xFFFF);
  int32_t u = int32_t(w[2]), v = int32_t(w[3]);
  int32_t da = Mul(tx, int32_t(w[6]), 24), db = Mul(tx, int32_t(w[6] << 16), 24);
  int32_t a = Mul(tx, int32_t(w[4]), 8), b = Mul(tx, int32_t(w[5]), 8);
  int32_t rda = Mul(ty, int32_t(w[11]), 24), rdb = Mul(ty, int32_t(w[11] << 16), 24);
  int32_t ra = Mul(ty, int32_t(w[7]), 8), rb = Mul(ty, int32_t(w[10]), 8);
  // from the centre to the area's top ...
  for (int32_t k = Mul(sy, int32_t(w[1] << 16) >> 17, 16); ; ) {
    --k;
    u += ra; v += rb;
    ra -= rda; rb -= rdb;
    if (k == 0) break;
  }
  for (int32_t k = ar.cut_top; k != 0; --k) {
    u += ra; v += rb;
    ra += rda; rb += rdb;
  }
  // ... and to its left
  if (int32_t k = ar.cut_left - Mul(sx, int32_t(w[1]) >> 17, 16)) {
    const int32_t sgn = k < 0 ? -1 : 1;
    for (k = std::abs(k); k != 0; --k) {
      u += a; v += b;
      a += sgn * da; b += sgn * db;
    }
  }
  for (int32_t row = 0; row < ar.h; ++row) {
    int32_t pu = u, pv = v, pa = a, pb = b;
    for (int32_t x = 0; x < ar.w; x += 64) {
      const int32_t len = std::min<int32_t>(64, ar.w - x);
      for (int32_t i = 0; i < len; ++i) {
        auto at = [&](int32_t uu, int32_t vv) {
          return Load(m.U32(kTexture + ((uint32_t(vv) >> 16 & 15) * 16 + (uint32_t(uu) >> 16 & 15)) * 4));
        };
        const Px tex = Bilinear(at(pu, pv), at(pu + 0x10000, pv), at(pu, pv + 0x10000), at(pu + 0x10000, pv + 0x10000),
                                (pu >> 2) & 0x3FFF, (pv >> 2) & 0x3FFF);
        const int px = ar.x + x + i, py = ar.y + row;
        const uint32_t old = Get(dst, px, py);
        const Px d = Load(old);
        Px o;
        for (int ch = 0; ch < 3; ++ch) o.c[ch] = int16_t(d.c[ch] + Scale(tex.c[0], int16_t(tex.c[ch] - d.c[ch])));
        Put(dst, px, py, Store(o, old));
        pu += pa; pv += pb;
        pa += da; pb += db;
      }
      pu += pa;  // each 64-pixel chunk ends with u one step further on (but not v): the loop's rts delay slots
    }
    u += ra; v += rb;
    ra += rda; rb += rdb;
  }
}

}  // namespace

void Layer(Ctx& ctx, const Frame& dst) {
  const int variant = int(ctx.m.U32(kRec + 0x3C) >> 8 & 0xFF);
  if (variant == 2) LayerTexture(ctx, dst);
}

}  // namespace vlm2
