// Trip-A-Tron's settings, shown in the Lightsynth Collection's menu (lsmenu.h: the one its other programs show):
// Resume, TRIP-A-TRON, CONTROLS (to read), PICTURE, SOUND, SAVE STATES, Return to launcher. Back / F1 open it in
// main.cpp; it reads the pad / keys itself (Update) and its outcome (close, quit) comes from TakeResult.
// Changes are saved at once (settings.txt) and applied through the callback.
#pragma once

#include <SDL3/SDL.h>

#include <functional>
#include <string>

#include "savestate.h"

namespace menu {

enum class Result { kNone, kClose, kQuit };
Result TakeResult();

// Rereads every module's settings after a change.
void SetApply(std::function<void()> apply);
// For the fullscreen row.
void SetWindow(SDL_Window* window);

void Open(const std::string& title);
void Close();
bool IsOpen();

// Once per displayed frame, while open: the pad and keys.
void Update(SDL_Gamepad* pad);
// Savestates (the SAVE STATES section): a save / load asked for, for main to do between frames. SetStatePeek: how a
// slot is read (set while the game runs: the section shows only then).
struct StateRequest {
  bool save = false;
  int slot = 1;
};
bool TakeStateRequest(StateRequest* r);
void SetStatePeek(std::function<bool(int, savestate::Info*)> peek);
// Over whatever is drawn, at the output's resolution (the logical presentation is set aside meanwhile).
void Render(SDL_Renderer* r);

}  // namespace menu
