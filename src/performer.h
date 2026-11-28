// performer.h - plays a light synth from the music (music.h), for the programs performed with a stick and a fire
// button: Psychedelia, Colourspace (and Trip-A-Tron's idea on the ST: "react to music like Neon, but still be
// interactive"). Shared by the collection's 8-bit programs.
//
// Two layers:
// - The hands, every frame (motion.h, 2026-11-23): the digital stick steers the program's real cursor (read from
//   RAM) along a gesture that changes with the music - bigger, faster and more vigorous (a rush on the cursor speed)
//   the fuller it is; a punchy or isolated beat strikes a straight line, fire held. Beats hold fire, loud passages
//   pulse it; in sparse percussive music the gestures paint little, so the strikes stand out. Live settings follow
//   the energy: pulse (-1 solid .. +1 sparse), size (-1 small .. +1 big), rush (0 .. 1).
// - The choices, at clear musical moments only:
//   * a drop (the music comes back in hard after a quieter stretch): a one-shot (burst / strobe), a new preset and
//     symmetry;
//   * a phrase (every 32 beats, on a beat): a new preset; every second phrase also a new look or drawing style;
//   * a breakdown (energy well under its recent level for a while): sparser and smaller until it ends.
// The player always wins: their stick / fire takes over at once (the hands rest for 1.5 s after), their choices
// keep the automatic ones away for 15 s, and their right stick overrides the live settings.
#pragma once

#include <cstdint>

#include "music.h"

namespace performer {

enum Mode { kOff = 0, kPulse = 1, kFull = 2 };

struct Out {
  int dx = 0, dy = 0;          // -1 / 0 / +1 (screen directions; up = -1)
  bool fire = false;
  float pulse = 0;             // live setting wish: -1 solid stream .. 0 the preset's .. +1 sparse
  float size = 0;              // -1 small .. 0 the preset's .. +1 big
  float rush = 0;              // 0 the preset's cursor speed .. 1 the fastest (vigour; strikes)
  const char* gesture = nullptr;  // a new gesture this frame (logged)
  bool strike = false;         // a strike started this frame (logged)
  // full mode, at musical moments:
  bool new_preset = false, new_symmetry = false, new_shape = false, new_look = false, toggle_style = false;
  bool one_shot = false;       // a drop: burst / strobe flash
  const char* moment = nullptr;   // "Drop", "Phrase", "Breakdown" (logged / shown)
};

struct Config {
  double speed_x = 80, speed_y = 48;   // the program's cursor speed in screen units a second (drift estimate)
  double width = 320, height = 200;   // the screen in those units
  double aspect = 1.6;                 // the screen's width / height as seen
};

// The program's cursor, read from its RAM (0..1 across / down); known = false: estimated from the stick.
struct Cursor {
  bool known = false;
  double x = 0.5, y = 0.5;
};

void Configure(const Config& c);

// Once a frame. player_moving: the player's stick / fire this frame; player_chose: the player picked a preset /
// symmetry / shape / look this frame.
Out Step(const music::Frame& f, double dt, Mode mode, bool player_moving, bool player_chose, const Cursor& cur);

}  // namespace performer
