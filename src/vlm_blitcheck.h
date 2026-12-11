// VLM_BLITCHECK=1 (tests): our model of VLM's feedback blits checked against the core's blitter (vlm_blitcheck.cpp).
#pragma once

#include <cstdint>
#include <vector>

namespace vlm_blitcheck {
void Install(const std::vector<uint8_t>& core);   // after the core is loaded (core: vlm_cart::Info::core)
void Report();    // on stderr
}
