// vlm2_menu.h - VLM-2's settings page and controls (the shared menu.h / controls.h).
#pragma once
#include <SDL3/SDL.h>

#include "menu.h"

namespace vlm2_menu {

enum Action { kNone = menu::kGameAction };

// Registers the controls functions and the menu page. from_launcher: the last item says "Return to launcher";
// on_gpu: the PICTURE section says where the high-resolution picture is drawn.
void Install(bool from_launcher, bool on_gpu);

// This frame's input (not while the menu is open).
struct Commands {
  int effect_step = 0;        // -1 / +1 / -10 / +10, on the press (repeating while held)
  bool random = false;
  bool cycle_auto = false;    // off -> with the music -> on a timer -> off
  bool cycle_beat = false;    // beat detection off -> RAQ 1 -> RAQ 2 -> off
  bool toggle_remaster = false;
  int stick_x = 0, stick_y = 0;  // VLM-2's stick (the left stick), -128..127, up +
};
// Pad: d-pad left / right = effect, up / down = ten effects (repeating while held), left stick = VLM-2's stick,
// bound buttons (defaults: LB / RB effect, Y random, A / Start auto change, X beat detection, B remaster on / off).
// Keys: arrows, R / Space random, A / Enter auto change, B beat detection, H remaster on / off.
Commands Read(SDL_Gamepad* pad, const bool* keys, uint64_t now_ns);

}  // namespace vlm2_menu
