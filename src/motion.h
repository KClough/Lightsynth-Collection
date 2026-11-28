// motion.h - how the music moves a light synth's cursor (more dynamic, especially in movement:
// a pronounced or isolated beat makes straight lines to accentuate that percussive feeling; fuller or louder
// music, bigger and more vigorous gestures). Shared by Psychedelia / Colourspace (performer.cpp steers their
// digital stick toward it) and Trip-A-Tron (tripatron\src: a copy - keep them alike - writes it to the light).
//
// Two parts:
// - Ears: what the music is doing beyond music::Frame - how full it is (loudness against its own recent peak,
//   how many bands are busy, how dense the beats come) and how much each beat stands out from what lies between
//   beats (the dip in level since the last one): its punch.
// - Hand: a path in screen space (0..1 both ways) from a repertoire of gestures - orbit, figure eight, spiral,
//   star (straight jumps between vertices on the beat), zigzag (sweeps across, stepping down) and roam (the centre
//   wanders the whole screen) - the size and speed from the fullness, the centre always drifting, a new gesture at
//   phrases (16 beats) or when the music changes character. A punchy beat strikes: a fast straight line from where
//   the cursor is, in a direction from the strike set of the moment (across / up-down, the diagonals, out from the
//   centre, all eight), longer for harder beats and fuller music.
#pragma once

#include "music.h"

namespace motion {

struct Listen {
  float fullness = 0;     // 0 sparse or quiet .. 1 full and loud (smoothed over ~1 s)
  float percussive = 0;   // 0..1: how much the recent beats stood out (isolated hits, little in between)
  float punch = 0;        // this frame's beat: strength x how isolated it is (0 = no beat)
  float isolation = 0;    // this frame's beat: how far the level dropped since the last one (0..1)
  float dip_db = 0;       // ... in dB
  bool accent = false;    // this frame's beat is well above the recent beats' strength
};

class Ears {
 public:
  Listen Step(const music::Frame& f, double dt);

 private:
  double short_loud_ = 0, peak_loud_ = 0, spread_ = 0, full_ = 0, perc_ = 0;
  double dip_ = 1, last_peak_ = 0, since_beat_ = 10, avg_strength_ = 0.5;
  double beat_times_[16] = {};
  int beat_n_ = 0;
  double time_ = 0;
};

enum Gesture { kOrbit, kFigure8, kSpiral, kStar, kZigzag, kRoam, kGestures };
const char* Name(Gesture g);

struct Pose {
  double x = 0.5, y = 0.5;     // where the cursor should be (0..1; may wrap past the edges)
  bool striking = false;       // a strike: a straight line, fire held
  int sdx = 0, sdy = 0;        // the strike's direction (-1 / 0 / +1; screen: down = +1)
  double strike_len = 0;       // its length, in screen widths
  bool strike_started = false; // this frame
  float rush = 0;              // 0..1: how fast the cursor should move (vigour; 1 during a strike)
  float paint = 0;             // 0..1: how much the base gesture should paint (low in sparse percussive music)
  const char* gesture = nullptr;   // the new gesture's name, the frame it changes
};

class Hand {
 public:
  // aspect: the screen's width / height as seen (circles stay round); seed: per program.
  explicit Hand(double aspect = 1.6, unsigned seed = 1);
  // The point the gestures move around (Trip-A-Tron: the player's left stick moves it); default the middle.
  void SetAnchor(double x, double y) { ax_ = x, ay_ = y; }
  // cur_x / cur_y: where the cursor really is (0..1), or < 0 if not known. max_speed: how fast the cursor can go
  // without a rush, screen widths a second (0 = any speed: the path slows to what the cursor can follow).
  // breakdown / drop: the performer's moments (a gentle gesture / a vigorous one and a strike).
  Pose Step(const music::Frame& f, const Listen& l, double dt, double cur_x, double cur_y, double max_speed,
            bool breakdown, bool drop);
  void EndStrike() { strike_left_ = 0; }   // the cursor has drawn the whole line
  Gesture Current() const { return g_; }

 private:
  void Choose(float fullness, bool vigorous, bool gentle);
  double Rand();   // 0..1

  double aspect_;
  unsigned rng_;
  double ax_ = 0.5, ay_ = 0.5;
  Gesture g_ = kOrbit;
  double theta_ = 0, turn_ = 1, since_flip_ = 0, since_change_ = 0, time_ = 0;
  double size_ = 0.12, kick_ = 0;
  int beats_ = 0, band_ = 0, band_for_ = 0;   // fullness band (0 quiet / 1 mid / 2 full) and how long held (frames)
  double band_time_ = 0;
  // star / zigzag: the vertex we are heading for and where we came from
  int vertex_ = 0, star_n_ = 5, star_m_ = 2;
  double from_x_ = 0, from_y_ = 0, to_x_ = 0, to_y_ = 0, leg_ = 1, zig_y_ = 0, zig_dir_ = 1;
  bool in_breakdown_ = false;
  // the drifting centre
  double drift_a_ = 0, drift_b_ = 0;
  // strikes
  int strike_set_ = 0, strike_i_ = 0;
  double strike_left_ = 0, since_strike_ = 10, sx_ = 0, sy_ = 0, s_len_ = 0, s_prog_ = 0;
  int sdx_ = 0, sdy_ = 0;
};

}  // namespace motion
