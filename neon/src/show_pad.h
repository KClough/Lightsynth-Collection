// show_pad.h - the Lightshow's viewer for Neon (2026-11-24: Neon keeps the game's own stick behaviour,
// as it is like a camera control). The collection's launcher runs Neon off-screen, non-interactive (--neon_pad=0:
// a zeroed pad buffer, so the real pad never reaches it), and writes the viewer's sticks into a small shared memory
// block every frame (the collection's src/show_pad.h: keep the two structs alike). With --neon_show_pad=<name> the
// driver puts those sticks - only the sticks - into pad 1's record before Neon applies the pads.
// (First tried as an SDK input driver through RuntimeConfig::input_factory: the SDK never asked it - not even its
// Setup - so the sticks go straight into Neon's own pad record instead.)
#pragma once

#include <cstdint>
#include <string>

namespace show_pad {

struct Block {
  uint32_t magic;        // kMagic once the launcher has written it
  uint32_t seq;          // +1 each write
  uint32_t on_air;       // 1 while this synth is on air (else the sticks are 0)
  float lx, ly, rx, ry;  // -1..1, up = +
  float lt, rt;          // 0..1
  uint32_t held;         // 1 while the viewer holds this synth on air (A): it makes no changes of its own
};
constexpr uint32_t kMagic = 0x3150534C;   // "LSP1"

// Opens the block (once; empty name = off). False when there is none.
bool Open(const std::string& name);
// Pad 1's record (0xA4 bytes, guest memory, big-endian) gets the viewer's sticks - raw at +4..+10, Neon's floats at
// +12..+24 as ReadPads (sub_9243B108) makes them - or rest while this synth is off air.
void Apply(uint8_t* record);

}  // namespace show_pad
