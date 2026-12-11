// nd3d - the Xbox 360 D3D under Neon, replaced (nd3d.h). Addresses are the 2.0.1888 Blades dash.xex's.
//
// Neon (its GX layer and set-up code) treats D3D objects as opaque pointers - it stores, AddRefs and Releases them
// - except for texture locks, where it copies texels into the memory LockRect returns. So every object here is a
// small guest block {magic, id, kind, references, width, height, texels}; the GPU side knows only the ids.
// Render states go through the device's state-setter table (bctrl on device + offset): the device is a guest block
// whose words point at code addresses 0x920B3FA8 + offset (inside Direct3D_CreateDevice, never run now), and their
// dispatch-table slots at SetterHit, which finds the offset from ctr.

#include "nd3d.h"

#include <rex/hook.h>
#include <rex/image_info.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>

extern const rex::PPCImageInfo PPCImageConfig;

REX_EXTERN(sub_920AC2A0);  // the dashboard's malloc(size)

namespace nd3d {
namespace {

constexpr uint32_t kMagic = 0x4E443344;            // "ND3D"
constexpr uint32_t kSetterBase = 0x920B3FA8;       // setter slot k at kSetterBase + 4k
constexpr uint32_t kSetterSlots = 256;             // device + 0 .. + 1020
constexpr uint32_t kPixelShaderTable = 0x924730B0; // Neon's 27 pixel shader blobs
constexpr uint32_t kExtraPixelShader = 0x9207DE58; // the one 0x92439620 makes (never drawn with)

enum Kind : uint32_t { kTexture = 1, kSurface = 2, kPixelShader = 3, kVertexShader = 4, kDeclaration = 5 };

uint8_t* g_base = nullptr;
uint32_t g_device = 0, g_backbuffer = 0, g_next_id = 2;
Frame g_frame;
DrawState g_state;           // as set now
bool g_state_recorded = false;  // g_state is g_frame.states.back()

uint32_t Ld(uint32_t a) {
  const uint8_t* p = g_base + a;
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
void St(uint32_t a, uint32_t v) {
  uint8_t* p = g_base + a;
  p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
}
float Ldf(uint32_t a) {
  const uint32_t v = Ld(a);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}

uint32_t Malloc(PPCContext& ctx, uint8_t* base, uint32_t size) {
  ctx.r3.u64 = size;
  sub_920AC2A0(ctx, base);
  const uint32_t p = ctx.r3.u32;
  if (p) std::memset(base + p, 0, size);
  return p;
}

// An object: +0 magic, +4 id, +8 kind, +12 references, +16 width, +20 height, +24 texels (guest), +28 extra.
uint32_t NewObject(PPCContext& ctx, uint8_t* base, Kind kind, uint32_t w = 0, uint32_t h = 0, uint32_t extra = 0) {
  const uint32_t o = Malloc(ctx, base, 32);
  if (!o) {
    REXLOG_ERROR("nd3d: out of guest memory for an object");
    return 0;
  }
  St(o, kMagic), St(o + 4, g_next_id++), St(o + 8, kind), St(o + 12, 1), St(o + 16, w), St(o + 20, h);
  St(o + 28, extra);
  return o;
}
bool IsObject(uint32_t o) { return o != 0 && Ld(o) == kMagic; }
uint32_t IdOf(uint32_t o) { return IsObject(o) ? Ld(o + 4) : 0; }

void Push(Op op, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0, uint32_t d = 0) {
  g_frame.cmds.push_back({op, a, b, c, d});
}
void StateChanged() { g_state_recorded = false; }

void LogOnce(const char* what, uint32_t value) {
  static std::mutex m;
  static std::set<std::pair<std::string, uint32_t>> seen;
  std::lock_guard lock(m);
  if (seen.insert({what, value}).second) REXLOG_INFO("nd3d: {} {}", what, value);
}

// The device's state setters (r3 = device, r4 / r5 = the values).
void SetterHit(PPCContext& ctx, uint8_t*) {
  const uint32_t offset = ctx.ctr.u32 - kSetterBase;
  const uint32_t v = ctx.r4.u32, v2 = ctx.r5.u32;
  switch (offset) {
    case 136: case 140: case 148: case 280: case 404:  // z enable / func, and three frame-start states: no depth here
      LogOnce(offset == 136 ? "z enable" : offset == 140 ? "z func" : offset == 148 ? "state 148" :
              offset == 280 ? "state 280" : "state 404", v);
      break;
    case 152: g_state.cull = uint8_t(v); StateChanged(); break;
    case 156: g_state.blend = v != 0; StateChanged(); break;
    case 168: g_state.src = uint8_t(v); StateChanged(); break;
    case 172: g_state.dst = uint8_t(v); StateChanged(); break;
    case 484: case 488: case 500: case 504:
      LogOnce(offset == 484 ? "address u (stage << 8 | value)" : offset == 488 ? "address v (stage << 8 | value)" :
              offset == 500 ? "filter 500 (stage << 8 | value)" : "filter 504 (stage << 8 | value)", v << 8 | v2);
      if (v < 3) {
        Sampler& s = g_state.sampler[v];
        if (offset == 484) s.address_u = uint8_t(v2);
        else if (offset == 488) s.address_v = uint8_t(v2);
        else s.filter = uint8_t(v2);  // (500 / 504: two filters, set alike by Neon)
        StateChanged();
      }
      break;
    default: LogUnknownSlot(offset); break;
  }
  ctx.r3.u64 = 0;
}

void Ret(PPCContext& ctx, uint32_t v) { ctx.r3.u64 = v; }

// The byte offset of texel (x, y) in a Xenos 2D-tiled 32-bit texture `width` texels wide (rounded up to 32): the
// GPU's tiled address (32 x 32 macro tiles, banks and channels swizzled), as Xenia computes it (Tools\untile.py).
size_t TiledOffset(uint32_t x, uint32_t y, uint32_t width) {
  const uint32_t pitch = (width + 31) & ~31u;
  uint32_t macro = ((y >> 5) * (pitch >> 5)) << 9;
  uint32_t micro = ((y & 6) << 2) << 2;
  const uint32_t row = macro + ((micro & ~0xFu) << 1) + (micro & 0xF) + ((y & 8) << 5) + ((y & 1) << 4);
  macro = (x >> 5) << 9;
  micro = (x & 7) << 2;
  const uint32_t offset = row + macro + ((micro & ~0xFu) << 1) + (micro & 0xF);
  return ((offset & ~0x1FFu) << 3) + ((offset & 0x1C0) << 2) + (offset & 0x3F) + ((y & 16) << 7) +
         ((((((y & 8) >> 2) + (x >> 3)) & 3)) << 6);
}

}  // namespace

void LogUnknownSlot(uint32_t offset) { LogOnce("unknown device setter at offset", offset); }

void Install(uint8_t* base) {
  g_base = base;
  uint8_t* table = base + PPCImageConfig.image_base + PPCImageConfig.image_size;
  for (uint32_t k = 0; k < kSetterSlots; ++k)
    *reinterpret_cast<PPCFunc**>(table + uint64_t(kSetterBase + 4 * k - PPCImageConfig.code_base) * 2) = SetterHit;
}

uint32_t Backbuffer() { return g_backbuffer; }
Frame& Recording() { return g_frame; }
void FrameTaken() { g_state_recorded = false; }

// Made on the guest thread by the driver (it has a context to call malloc with).
uint32_t MakeDevice(PPCContext& ctx, uint8_t* base) {
  g_device = Malloc(ctx, base, kSetterSlots * 4);
  for (uint32_t k = 0; k < kSetterSlots; ++k) St(g_device + 4 * k, kSetterBase + 4 * k);
  g_backbuffer = NewObject(ctx, base, kSurface, kBackbufferWidth, kBackbufferHeight);
  St(g_backbuffer + 4, kBackbufferId);
  return g_device;
}

}  // namespace nd3d

using namespace nd3d;

// ---- objects

REX_HOOK_RAW(sub_920B3DC8) { Ret(ctx, 1); }   // device AddRef
REX_HOOK_RAW(sub_920B3E88) { Ret(ctx, 0); }   // device Release

// CreateTexture(width, height, depth, levels, usage, format, pool, type)
REX_HOOK_RAW(sub_920B6128) {
  const uint32_t w = ctx.r3.u32, h = ctx.r4.u32, format = ctx.r8.u32;
  LogOnce("texture format", format);
  const uint32_t o = NewObject(ctx, base, kTexture, w, h, format);
  if (o) Push(Op::kCreate, IdOf(o), w, h, 0);
  Ret(ctx, o);
}
// CreateRenderTarget(width, height, format, multisample, flags) -> surface
REX_HOOK_RAW(sub_920B6248) {
  const uint32_t w = ctx.r3.u32, h = ctx.r4.u32;
  const uint32_t o = NewObject(ctx, base, kSurface, w, h);
  if (o) Push(Op::kCreate, IdOf(o), w, h, 1);
  Ret(ctx, o);
}
REX_HOOK_RAW(sub_920BC728) {   // AddRef(object)
  const uint32_t o = ctx.r3.u32;
  if (!IsObject(o)) return Ret(ctx, 1);
  St(o + 12, Ld(o + 12) + 1);
  Ret(ctx, Ld(o + 12));
}
REX_HOOK_RAW(sub_920BCCA8) {   // Release(object)
  const uint32_t o = ctx.r3.u32;
  if (!IsObject(o) || o == g_backbuffer) return Ret(ctx, 0);
  const uint32_t refs = Ld(o + 12);
  St(o + 12, refs ? refs - 1 : 0);
  if (refs == 1) {
    // (the block and its texels stay: Neon may still hold the pointer for a frame; leaked, as rare as region
    // size changes)
    Push(Op::kDestroy, IdOf(o));
    for (uint32_t& t : g_state.texture)
      if (t == IdOf(o)) t = 0, StateChanged();
    St(o, 0);
  }
  Ret(ctx, refs ? refs - 1 : 0);
}
// LockRect(texture, level, D3DLOCKED_RECT* {pitch, bits}, rect, flags): the texels in guest memory, rows packed
REX_HOOK_RAW(sub_920B6100) {
  const uint32_t o = ctx.r3.u32, locked = ctx.r5.u32;
  if (!IsObject(o)) return Ret(ctx, 0);
  const uint32_t w = Ld(o + 16), h = Ld(o + 20);
  // (a tiled texture's memory covers whole 32 x 32 tiles)
  const uint32_t bytes = (Ld(o + 28) & 0x100) ? ((w + 31) & ~31u) * ((h + 31) & ~31u) * 4 : w * h * 4;
  if (!Ld(o + 24)) St(o + 24, Malloc(ctx, base, std::max(1u, bytes)));
  St(locked, w * 4), St(locked + 4, Ld(o + 24));
  Ret(ctx, 0);
}
// UnlockRect(texture, level): the texels (big-endian 0xAARRGGBB words) uploaded as RGBA
REX_HOOK_RAW(sub_920B4BA8) {
  const uint32_t o = ctx.r3.u32;
  if (!IsObject(o) || !Ld(o + 24)) return Ret(ctx, 0);
  const uint32_t w = Ld(o + 16), h = Ld(o + 20);
  const uint8_t* src = base + Ld(o + 24);
  const size_t at = g_frame.texels.size();
  g_frame.texels.resize(at + size_t(w) * h * 4);
  uint8_t* dst = g_frame.texels.data() + at;
  // Neon's own textures are tiled (format bit 8: it tiles them itself, through XG, into the locked bits); ours
  // (yak1.jpg) linear. Texels big-endian A R G B -> R G B A.
  const bool tiled = (Ld(o + 28) & 0x100) != 0;
  for (uint32_t y = 0; y < h; ++y)
    for (uint32_t x = 0; x < w; ++x) {
      const uint8_t* t = src + (tiled ? TiledOffset(x, y, w) : (size_t(y) * w + x) * 4);
      uint8_t* d = dst + (size_t(y) * w + x) * 4;
      d[0] = t[1], d[1] = t[2], d[2] = t[3], d[3] = t[0];
    }
  Push(Op::kUpload, IdOf(o), w, h, uint32_t(at));
  Ret(ctx, 0);
}

// ---- shaders: pixel shaders by their number in Neon's table; vertex shaders and declarations are fixed

REX_HOOK_RAW(sub_920C8548) {   // CreatePixelShader(microcode blob)
  const uint32_t blob = ctx.r3.u32;
  int32_t n = blob == kExtraPixelShader ? 27 : -1;
  for (int32_t i = 0; i < 27 && n < 0; ++i)
    if (Ld(kPixelShaderTable + 4 * i) == blob) n = i;
  if (n < 0) REXLOG_WARN("nd3d: an unknown pixel shader {:08X}", blob);
  Ret(ctx, NewObject(ctx, base, kPixelShader, 0, 0, uint32_t(n)));
}
REX_HOOK_RAW(sub_920C8658) { Ret(ctx, NewObject(ctx, base, kVertexShader)); }   // CreateVertexShader
REX_HOOK_RAW(sub_920C8330) { Ret(ctx, NewObject(ctx, base, kDeclaration)); }    // CreateVertexDeclaration
REX_HOOK_RAW(sub_920C7DC8) { Ret(ctx, 0); }   // releases: pixel shader, vertex shader, declaration
REX_HOOK_RAW(sub_920C7E80) { Ret(ctx, 0); }
REX_HOOK_RAW(sub_920C83F0) { Ret(ctx, 0); }
REX_HOOK_RAW(sub_920C82A8) { Ret(ctx, 0); }   // SetVertexShader
REX_HOOK_RAW(sub_920C8750) { Ret(ctx, 0); }   // SetVertexDeclaration
REX_HOOK_RAW(sub_920C7F38) {   // SetPixelShader(device, shader)
  const uint32_t o = ctx.r4.u32;
  const int32_t n = IsObject(o) ? int32_t(Ld(o + 28)) : -1;
  if (n != g_state.pixel_shader) g_state.pixel_shader = n, StateChanged();
  Ret(ctx, 0);
}
// Set{Vertex,Pixel}ShaderConstantF(device, start, data, count): count float4s, big-endian
REX_HOOK_RAW(sub_920C7B18) {
  const uint32_t start = ctx.r4.u32, data = ctx.r5.u32, count = ctx.r6.u32;
  for (uint32_t i = 0; i < count; ++i)
    if (start + i < 8)
      for (int c = 0; c < 4; ++c) g_state.vs[start + i][c] = Ldf(data + (i * 4 + c) * 4);
  StateChanged();
  Ret(ctx, 0);
}
REX_HOOK_RAW(sub_920C7C60) {
  const uint32_t start = ctx.r4.u32, data = ctx.r5.u32, count = ctx.r6.u32;
  for (uint32_t i = 0; i < count; ++i)
    if (start + i < 5)
      for (int c = 0; c < 4; ++c) g_state.ps[start + i][c] = Ldf(data + (i * 4 + c) * 4);
  StateChanged();
  Ret(ctx, 0);
}

// ---- targets, clears, resolves, textures

REX_HOOK_RAW(sub_920B65F0) {   // SetTexture(device, stage, texture)
  const uint32_t stage = ctx.r4.u32, id = IdOf(ctx.r5.u32);
  if (id == 0 && ctx.r5.u32 != 0)
    LogOnce("SetTexture: not ours (stage << 28 | pointer)", stage << 28 | (ctx.r5.u32 & 0x0FFFFFFF));
  // A null texture leaves the stage as it was: the 360's D3D writes no fetch constant for it, so the GPU samples
  // the stage's last texture (preset 9 draws its first layer with null on stage 0 and gets the yak picture).
  if (id == 0) return Ret(ctx, 0);
  if (stage < 3 && g_state.texture[stage] != id) g_state.texture[stage] = id, StateChanged();
  Ret(ctx, 0);
}
REX_HOOK_RAW(sub_920B9578) {   // SetRenderTarget(device, index, surface)
  if (ctx.r4.u32 == 0) Push(Op::kTarget, IdOf(ctx.r5.u32));
  Ret(ctx, 0);
}
REX_HOOK_RAW(sub_920BA450) {   // Clear(device, count, rects, flags, colour 0xAARRGGBB; f1 z, r8 stencil)
  if (ctx.r6.u32 & 0xF) Push(Op::kClear, ctx.r7.u32);
  Ret(ctx, 0);
}
REX_HOOK_RAW(sub_920C1878) {   // Resolve(device, flags, rect, destination texture, ...)
  if (const uint32_t id = IdOf(ctx.r6.u32)) Push(Op::kResolve, id);
  Ret(ctx, 0);
}

// DrawVerticesUP(device, primitive, vertex count, vertices, stride 32): turned into a triangle list
REX_HOOK_RAW(sub_924253B0) {
  const uint32_t prim = ctx.r4.u32, count = ctx.r5.u32, data = ctx.r6.u32, stride = ctx.r7.u32;
  if (stride != 32 || !data || !count) return Ret(ctx, 0);
  auto vertex = [&](uint32_t i) {
    Vertex v;
    const uint32_t a = data + i * 32;
    v.x = Ldf(a), v.y = Ldf(a + 4), v.z = Ldf(a + 8), v.argb = Ld(a + 12);
    v.s0 = Ldf(a + 16), v.t0 = Ldf(a + 20), v.s1 = Ldf(a + 24), v.t1 = Ldf(a + 28);
    return v;
  };
  std::vector<Vertex>& out = g_frame.vertices;
  const size_t first = out.size();
  switch (prim) {
    case 4:  // triangle list
      for (uint32_t i = 0; i + 3 <= count; i += 3)
        out.push_back(vertex(i)), out.push_back(vertex(i + 1)), out.push_back(vertex(i + 2));
      break;
    case 5:  // fan
      for (uint32_t i = 1; i + 1 < count; ++i)
        out.push_back(vertex(0)), out.push_back(vertex(i)), out.push_back(vertex(i + 1));
      break;
    case 6:  // strip
      for (uint32_t i = 0; i + 2 < count; ++i)
        out.push_back(vertex(i)), out.push_back(vertex(i + 1)), out.push_back(vertex(i + 2));
      break;
    case 8:  // rectangle list: three corners, the fourth = v1 + v2 - v0
      for (uint32_t i = 0; i + 3 <= count; i += 3) {
        const Vertex a = vertex(i), b = vertex(i + 1), c = vertex(i + 2);
        Vertex d = b;
        d.x = b.x + c.x - a.x, d.y = b.y + c.y - a.y, d.z = b.z + c.z - a.z;
        d.s0 = b.s0 + c.s0 - a.s0, d.t0 = b.t0 + c.t0 - a.t0, d.s1 = b.s1 + c.s1 - a.s1, d.t1 = b.t1 + c.t1 - a.t1;
        out.push_back(a), out.push_back(b), out.push_back(c);
        out.push_back(b), out.push_back(d), out.push_back(c);
      }
      break;
    case 13:  // quad list
      for (uint32_t i = 0; i + 4 <= count; i += 4) {
        const Vertex a = vertex(i), b = vertex(i + 1), c = vertex(i + 2), d = vertex(i + 3);
        out.push_back(a), out.push_back(b), out.push_back(c);
        out.push_back(a), out.push_back(c), out.push_back(d);
      }
      break;
    default:
      LogOnce("primitive type not drawn", prim);
      return Ret(ctx, 0);
  }
  if (out.size() == first) return Ret(ctx, 0);
  if (!g_state_recorded) {
    g_frame.states.push_back(g_state);
    g_state_recorded = true;
  }
  Push(Op::kDraw, uint32_t(first), uint32_t(out.size() - first), uint32_t(g_frame.states.size() - 1));
  Ret(ctx, 0);
}

// The emulated build's command-buffer hook (neon_config.toml puts a call in D3D's device creation, never run here).
void CommandBufferSizeHook(PPCRegister&, PPCRegister&) {}
