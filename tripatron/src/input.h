// Host input for Trip-A-Tron: pads connecting / going, every PC key to the ST keyboard (F12 = the music mode).
// The pad itself is polled by trip::Update (tripatron.cpp). Llamatron's other controls were removed with its other
// games (the Lightsynth Collection's fork, 2026-11-23).
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>

namespace st {
class Machine;
}

namespace input {

void Init();
void Shutdown();
// Handles an SDL event (gamepad hotplug, keys). Returns true if it was consumed.
bool HandleEvent(const SDL_Event& e, st::Machine* m);
// Forgets the state of the last run (before starting again).
void Reset();
SDL_Gamepad* FirstPad();
// --showcase (the Lightsynth Collection's Lightshow mixes our picture in from the background): no pads are opened.
void SetNoPads(bool on);
// A line to show over the picture, or null. It goes at the top (Trip-A-Tron's Control Panel fills the bottom).
const char* Hint(st::Machine* m);

}  // namespace input
