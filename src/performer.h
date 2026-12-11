// performer.h - plays a light synth from the music (music.h), for the programs performed with a stick and a fire
// button: Psychedelia, Colourspace (and Trip-A-Tron's idea on the ST: "react to music like Neon, but still be
// interactive"). Shared by the collection's 8-bit programs.
//
// The conductor (motion.h, 2026-12-11) shapes it: moods (calm, groove, build, peak, release, breakdown), sections
// of 8-64 beats, the intensity, a paint rhythm per section.
// - The hands, every frame (motion.h): the digital stick steers the program's real cursor (read from RAM) along
//   one of thirteen gestures, a new one each section, tempo-locked; a punchy or isolated beat strikes a straight
//   line, fire held. Fire: beats hold it, the section's rhythm gates it (held, quarters, eighths, off-beats,
//   tresillo, gallop, breaths); in sparse percussive music the gestures paint little, so the strikes stand out.
// - The live settings: each section has its own shape of the four pushes (pulse, slow-mo, rush, shrink) - a build
//   pulses harder as it goes, a release slows into long trails, a breakdown shrinks and slows, a peak pumps on the
//   downbeats - so a preset sounds different from section to section.
// - The choices, at section starts (full mode): a drop = a one-shot, a new preset and symmetry; a new mood = a new
//   preset and one more change; otherwise one or two of preset / symmetry / shape / look / style, by mood, never
//   the kind used last; a calm section sometimes changes nothing. At a peak a symmetry may flick on a downbeat.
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
  float push[4] = {};          // live setting wishes 0..1: right pulse, left slow-mo, up rush, down shrink (play::Dir)
  float rush = 0;              // 0 the preset's cursor speed .. 1 the fastest (vigour; strikes)
  const char* gesture = nullptr;  // a new gesture this frame (logged)
  bool strike = false;         // a strike started this frame (logged)
  // full mode, at musical moments:
  bool new_preset = false, new_symmetry = false, new_shape = false, new_look = false, toggle_style = false;
  bool one_shot = false;       // a drop: burst / strobe flash
  const char* moment = nullptr;   // a new section: its mood ("Build", "Drop", ...; logged / shown)
  const char* detail = nullptr;   // ... with its length, rhythm and gesture (logged)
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
