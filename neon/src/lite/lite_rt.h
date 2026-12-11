// Our own runtime for the recompiled code (NATIVE.md, step 2): what generated\lite\neon_pch.h needs instead of the
// ReXGlue SDK's runtime (rexruntime.dll). Only header-only parts of the SDK are used (PPCContext, the PPC
// intrinsics); src\lite_runtime.cpp is the rest.
#pragma once

#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <rex/ppc/intrinsics.h>
#include <rex/types.h>
#include <rex/image_info.h>
#include <rex/logging.h>   // (src\lite\rex\logging.h: ours)

#include <cstdint>
#include <mutex>

namespace neon_lite {

// A call through a pointer to an address with no function in the dispatch table: logged, Neon stops.
PPCFunc* ResolveIndirect(uint32_t address);
// The guest's time base (mftb): 50 MHz, as the Xbox 360's.
uint64_t TimeBase();
// The dashboard's interrupt lock (never contended: Neon runs on one thread).
std::recursive_mutex& GlobalMutex();
// Memory-mapped I/O (the GPU's registers): Neon's code never touches it; logged if it does.
void MmioStore(uint32_t address, uint32_t value);
void MmioLoad(uint32_t address, uint32_t* value);

// Set-up (neon_native.cpp): guest memory, the image from neon_core.xex, the dispatch table. "" = done, else why not.
std::string Load(const std::string& xex_path);
// Neon's thread: runs `entry` (the main() hook) on a guest stack, with the float mode the SDK's threads had.
void Start(PPCFunc* entry);
uint8_t* Base();

}  // namespace neon_lite
