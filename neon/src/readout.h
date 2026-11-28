// On-screen readout (toggled with Back on the pad / Tab on the keyboard): what Neon is showing and how to play it.

#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace rex::ui {
class ImGuiDialog;
class ImGuiDrawer;
}  // namespace rex::ui

namespace neon_readout {

// Published by the Neon driver every frame (guest thread), read by the readout (UI thread).
struct Info {
  int bank = -1, slot = -1;              // Neon's preset grid: 8 banks x 16 slots (D-pad up/down, left/right)
  int preset = -1, preset_count = 0;     // the same preset as a number in Neon's preset list, -1 if not found
  uint16_t buttons = 0;                  // controller 1 buttons held (XInput bits)
  float fps = 0.0f;
  std::string music;                     // what Neon is listening to
};

void Publish(const Info& info);
Info Latest();

std::unique_ptr<rex::ui::ImGuiDialog> CreateReadoutDialog(rex::ui::ImGuiDrawer* drawer);

// A one-line message in the middle of the screen for `seconds` (UI thread; replaces any hint still showing).
void ShowHint(rex::ui::ImGuiDrawer* drawer, const char* text, double seconds);

}  // namespace neon_readout
