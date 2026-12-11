// vlm_menu.h - the Virtual Light Machine's settings page and controls (the shared menu.h / controls.h).
#pragma once
#include <SDL3/SDL.h>

#include "host.h"
#include "menu.h"

namespace vlm_menu {

enum Action { kReset = menu::kGameAction };

// Registers the controls functions and the menu page. from_launcher: the last item says "Return to launcher".
void Install(bool from_launcher);

// This frame's input. The Jaguar pad gets A / B / C (VLM's envelope triggers) and the keypad (keys 0-9, - = *,
// = = #); the rest are ours: effect / bank steps, random, auto change on / off.
struct Commands {
  host::Input jaguar;
  int effect_step = 0;   // -1 / +1, on the press
  int bank_step = 0;
  bool random = false;
  bool toggle_auto = false;
  float rx = 0, ry = 0;  // the right stick, -1..1 (ry up = +1): CRT++'s trails (vlm_main.cpp, crt.h Live)
  bool interact = false; // the left stick or A / B / C used: VLM mode on (vlm_main.cpp)
};
// Pad: d-pad left-right = effect, up-down = bank (repeating while held); the left stick = the Jaguar d-pad (VLM's
// interactor in VLM mode); bound buttons (defaults: A B X = Jaguar A B C, Y random, LB / RB effect, Start auto
// change). Keys: arrows, R random, Space auto change,
// Z X C = Jaguar A B C, the number row = the keypad.
Commands Read(SDL_Gamepad* pad, const bool* keys, uint64_t now_ns);

}  // namespace vlm_menu
