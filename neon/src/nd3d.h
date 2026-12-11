// nd3d - native Neon, step 1: the Xbox 360 D3D below Neon replaced. The recompiled Neon (and its GX layer) still
// runs on the guest thread; every D3D call it makes lands here (REX_HOOK_RAW + the device's state-setter table) and
// becomes a command in a Frame, which the renderer (nrender) plays on the PC's GPU. No Xenos emulation.
#pragma once

#include <cstdint>
#include <vector>

struct PPCContext;

namespace nd3d {

// A vertex as Neon's GX layer writes it (32 bytes), turned little-endian: position, colour 0xAARRGGBB, two
// texture coordinate pairs.
struct Vertex {
  float x, y, z;
  uint32_t argb;
  float s0, t0, s1, t1;
};
static_assert(sizeof(Vertex) == 32);

// Sampler state per texture stage, as the 360's D3D values (address: 0 wrap, 1 mirror, 2 clamp; filter: 0 point,
// 1 linear).
struct Sampler {
  uint8_t address_u = 0, address_v = 0, filter = 1, pad = 0;
};

struct DrawState {
  float vs[8][4] = {};      // vertex shader constants c0-c7 (projection x position, texture matrices)
  float ps[5][4] = {};      // pixel shader constants c0-c4
  int32_t pixel_shader = -1;  // Neon's pixel shader number (its table at 0x924730B0), -1 = none set
  uint32_t texture[3] = {};   // object ids per stage (0 = none)
  Sampler sampler[3];
  bool blend = true;
  uint8_t src = 1, dst = 1;   // 360 D3DBLEND values (1 = ONE)
  uint8_t cull = 0;           // 0 none, 2 / 6 = the 360's cull modes
};

enum class Op : uint8_t {
  kCreate,   // a = id, b = width, c = height, d = 1 render target / 0 texture
  kDestroy,  // a = id
  kUpload,   // a = id, b = width, c = height, d = offset into Frame::texels (RGBA8, rows packed)
  kTarget,   // a = id (render target surface; 1 = the backbuffer)
  kClear,    // a = colour 0xAARRGGBB
  kResolve,  // a = destination texture id: the current target copied into it
  kDraw,     // a = first vertex (Frame::vertices, triangle list), b = count, c = index into Frame::states
};

struct Cmd {
  Op op;
  uint32_t a = 0, b = 0, c = 0, d = 0;
};

struct Frame {
  std::vector<Cmd> cmds;
  std::vector<Vertex> vertices;
  std::vector<DrawState> states;
  std::vector<uint8_t> texels;
  uint32_t number = 0;
  void Clear() {
    cmds.clear(), vertices.clear(), states.clear(), texels.clear();
  }
};

constexpr uint32_t kBackbufferId = 1;
constexpr int kBackbufferWidth = 1280, kBackbufferHeight = 720;

// The guest side (call on the guest thread). Install: the device (a guest block whose state-setter table points at
// our handlers) and the backbuffer object; returns the device's guest address.
void Install(uint8_t* base);
uint32_t MakeDevice(PPCContext& ctx, uint8_t* base);
uint32_t Backbuffer();
// The commands being recorded; after handing them on (swapped out), FrameTaken.
Frame& Recording();
void FrameTaken();

// Unknown setter-table slots called (offset) - logged once each.
void LogUnknownSlot(uint32_t offset);

}  // namespace nd3d
