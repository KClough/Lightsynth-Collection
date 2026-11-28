// show_pad.h - the Lightshow's viewer for a synth that takes the sticks itself (2026-11-24): the launcher makes one
// small shared memory block per synth started and writes it every frame; the synth reads it. Neon (its camera, both
// sticks; neon\src\show_pad.h - keep the two structs alike), and with --show-pad=<name> Psychedelia / Colourspace
// (the right stick's pushes), the VLM (the right stick = the Jaguar d-pad, VLM's interactor) and Trip-A-Tron
// (tripatron\src\show_pad.*: the right stick, spirograph / starfield flight).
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

// The synth's side: opens the block named on its command line (once; empty name = none).
bool Open(const std::string& name);
// This frame's sticks while on air; false (and *b zeroed) when off air or there is no block.
bool Read(Block* b);

}  // namespace show_pad
