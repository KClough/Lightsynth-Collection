// neon_lite (NATIVE.md, step 2): the SDK's hook macro. A hook is a strong definition of a recompiled function's
// name (the generated code defines those names weak).
#pragma once

#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <rex/logging.h>

#define REX_HOOK_RAW(name) extern "C" REX_FUNC(name)
