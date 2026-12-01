// VLM-2 native: the renderer's kernel (the 0x4DC bytes at the start of every routine image on MPE2) - what it puts
// into local memory around each routine, so the routines (vlm2_render) run on our own Local instead of a recording.
//  - per job: target / previous target / audio / bank / frame|effect at $20100184.., the bank header copied to
//    $20100000 on the first job only, the effect's table entry at $20100198, $20100190 = 0xFF00 (no routine loaded,
//    no blocks);
//  - per record: the record DMA'd to $20100080 (tag $FE skip, $FF end);
//  - before a routine: the blocks the tag asks for (bits 20-22), each once until a routine clears its flag (bits
//    0-2 of $20100190), from the BANK at header +0x2C (block 0 +0 0x200 bytes -> $201001B0, 1 +0x200 0x400 ->
//    $201003B0, 2 +0x600 0x300 -> $201007B0); when the routine differs from the one loaded, its load-table entry
//    (-> $201000E0) and its data block (size / 4 + 1 words -> its address);
//  - what each routine does first: the flags it clears, its own DMAs of the audio buffer ($201001AC) and of the
//    window's second half (header +0x44).
// The band loop is the routines' own business here (ours draw the whole view at once).
#pragma once
#include <cstdint>
#include <vector>

#include "vlm2_render.h"

namespace vlm2 {

struct KernelJob {
  uint32_t effect = 0, frame = 0;       // frame number (mod 0x8000)
  const uint8_t* audio = nullptr;       // the PE's audio buffer, 0x800 bytes big-endian (scaled / raw / slew / levels)
  const uint8_t* window_hi = nullptr;   // the window's second half, 0x200 bytes big-endian
  Frame src, dst;                       // the previous frame, the target (its old contents: three frames back)
  void (*after)(void* user, int k, uint32_t tag) = nullptr;  // tests: called after record k ran
  void* user = nullptr;
  // the addresses the PE would have used (they land in local memory; only their being 0 / not matters to us)
  uint32_t target_addr = 0x401A8C00, prev_addr = 0x40154600, audio_addr = 0x806302D0, bank_addr = 0x80637EA0;
};

// Runs one job: every record of the effect's descriptor (in ctx.bank) through our routines. Returns false (and
// stops) at a record whose routine we don't have.
bool RunJob(Ctx& ctx, const KernelJob& job);

}  // namespace vlm2
