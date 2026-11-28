// synth8_hud.h - live readouts in the space beside the 4:3 picture (so it is easy to see whether an effect has
// turned off: the dead space around the 4:3 image holds control readouts, in real time):
//   left  - the right stick: where it is pushed, each push's strength, who drives it (you / the music / neutral),
//           and every live setting as a bar with a tick at the preset's neutral value (lit while away from it);
//   right - what is playing: preset, symmetry, shape, look, style, fire, the music (mode, level, beat, moment).
// Drawn only when the side space is wide enough (a 16:9 window or screen); setting "readouts" (1 on / 0 off).
#pragma once
#include <SDL3/SDL.h>

#include <cstdint>
#include <string>

#include "music.h"
#include "performer.h"
#include "synth8_play.h"

namespace hud {

struct Inputs {
  const play::View* view = nullptr;
  music::Frame music;          // this frame's analysis
  const char* moment = nullptr;  // the music's last moment ("Drop"...), and when (ns)
  uint64_t moment_ns = 0;
  bool fire = false;           // fire held this frame (by anyone)
  bool music_fire = false;     // ... by the music
  int squeeze = 0;             // a fire trigger half pressed: pulsing, how deep (1..99 %); 0 = not
  int music_mode = 0;          // 0 off, 1 pulse, 2 full
  const char* shape_label = "Shape";   // "Pattern" / "Lightform"
  const char* look_label = "Look";     // "Pixel shape" / "Screen mode"
};

// view: the picture's rectangle in the window (w, h: the window's output size).
void Draw(SDL_Renderer* ren, const SDL_FRect& view, int w, int h, const Inputs& in, float accent_r, float accent_g,
          float accent_b, uint64_t now_ns);

}  // namespace hud
