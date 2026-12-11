// cspace.h - Colourspace ST (Jeff Minter, Atari ST 1986; tripatron.exe --program=YAK.PRG) played with a pad.
//
// The program itself knows only the mouse and the keyboard (SPACE.TXT): this turns the pad into those, in the
// collection's layout for its 8-bit / ST synths - left stick = the light (the mouse), RT = paint (the left button),
// R3 = paint locked on, LB / RB = preset, d-pad up / down = symmetry, left / right = pattern shape, A = random
// preset + symmetry + shape, B = a single strobe (soft: the calm background), X = extra symmetry, Y = next palette,
// LT = the background picture on / off, Start = music mode, L3 = the starfield on / off, right stick = the light's
// place. Back = the settings (main.cpp).
// Music (cst_music 0 off / 1 pulse / 2 full, default full): the light's gestures and strikes (motion.h) around where
// the player left it, the button on beats; full also changes preset / palette / shape / symmetry on the music's
// moments. The player's stick, mouse or RT take over at once (the music waits 1.5 s); a choice of their own keeps
// the automatic ones away for 15 s. The light is steered with mouse movement (it paints only as the mouse moves),
// toward the gesture's point, read back from YAK.PRG's RAM (text + $1068 / $106A).
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>

#include "machine.h"
#include "tripatron.h"   // (trip::TestPad: the scripted pad of tests)

namespace cspace {

void Reset();   // (reads cst_music)
void LoadSettings();   // cst_music again (the menu changed it)
void SetMusicMode(int mode);   // for this run (--trip-music, the showcase), not saved
void SetShowcase(bool on);     // the Lightshow: no pad; the title picture away and a random preset at the start
// Per frame, before the machine runs: the pad (and the PC's mouse, passed through) -> the ST's mouse and keys.
void Update(st::Machine* m, SDL_Gamepad* pad, int mouse_dx, int mouse_dy, uint8_t mouse_buttons);
// A line to show at the top of the picture (the last choice, for a moment), or nullptr.
const char* Hint();
void SetTestPad(const trip::TestPad& t);   // tests: --press=F:g... (one frame)

}  // namespace cspace
