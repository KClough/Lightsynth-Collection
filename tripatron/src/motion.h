// motion.h - how the music plays a light synth: what it is doing over the last half minute (the conductor), and
// where the light goes (the hand). Shared by Psychedelia / Colourspace (performer.cpp steers their digital stick),
// Trip-A-Tron and Colourspace ST (tripatron\src: a copy - keep them alike).
//
// Three parts:
// - Ears: what the music is doing beyond music::Frame - how full it is (loudness against its own recent peak, how
//   many bands are busy, how dense the beats come) and how much each beat stands out (its punch).
// - Conductor (2026-12-11): the shape of the performance. Moods from the energy and its trend over ~10-30 s - calm,
//   groove, build, peak, release, breakdown - with hysteresis; a beat clock locked to the onsets (tempo, phase, the
//   bar), ticking on its own between them; sections of 8 to 64 beats by mood, a new one at the planned length, a
//   mood change, a breakdown or a drop; the intensity to play at (the mood, the energy, the section's own arc - a
//   build rises through it, a release falls); and a rhythm per section that gates the painting (held, quarters,
//   eighths, off-beats, tresillo, gallop, breaths) so the patterns stutter in time.
// - Hand: a path in screen space (0..1 both ways) from thirteen gestures - orbit, figure eight, spiral, star,
//   zigzag, roam, Lissajous (its figure morphing), epicycles (spirograph), pendulum, bounce, hops (a new place on
//   each beat), scribble and stillness - a new one with each section (or halfway through a long one), chosen by
//   mood and never one used lately; size from the intensity, speed locked to the tempo (a turn a bar, two, four),
//   the centre drifting. A punchy beat strikes a fast straight line; how readily depends on the mood.
// Recent: what was used lately (a weight for the next choice), for every level of choice the performers make.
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

// What was used lately: Weight(k) = 1 for anything not among the last `depth` uses, down to 0.08 for the last one.
class Recent {
 public:
  explicit Recent(int depth = 4) : depth_(depth > 8 ? 8 : depth < 1 ? 1 : depth) {}
  void Use(int key);
  double Weight(int key) const;
  int Last() const { return n_ ? keys_[(n_ - 1) % 8] : -1; }

 private:
  int keys_[8] = {};
  int n_ = 0, depth_;
};

// An index from weights (r: 0..1); -1 if they are all 0.
int Pick(const double* w, int n, double r);

enum Mood { kCalm, kGroove, kBuild, kPeak, kRelease, kBreakdown, kMoods };
const char* Name(Mood m);
enum Rhythm { kHeld, kQuarters, kEighths, kOffbeats, kTresillo, kGallop, kBreaths, kRhythms };
const char* Name(Rhythm r);

struct Cue {
  Mood mood = kCalm;
  float energy = 0;          // 0..1, the fullness over ~8 s
  float trend = 0;           // -1..1: rising / falling over the last few seconds
  float intensity = 0;       // 0..1: how much to do now
  double tempo = 0;          // seconds a beat (0: not known yet)
  double phase = 0;          // 0..1 through the beat
  bool tick = false;         // the clock's beat this frame (an onset, or the clock between them)
  int beat_in_bar = 0;       // 0..3, bars counted from the section's start
  bool downbeat = false;     // a tick that starts a bar
  bool section = false;      // a new section starts this frame
  const char* why = nullptr; // ... and why: "start", "length", "mood", "breakdown", "drop", "time"
  int section_len = 16;      // its planned length, beats
  int section_beats = 0;     // beats into it
  double section_pos = 0;    // 0..1 through it
  int sections = 0;          // how many so far
  bool breakdown = false;    // in a breakdown
  bool drop = false;         // this frame: the music came back hard after a breakdown
  Rhythm rhythm = kHeld;     // this section's paint rhythm
  float gate = 1;            // ... now: 1 paint, 0 not
};

class Conductor {
 public:
  explicit Conductor(unsigned seed = 7);
  Cue Step(const music::Frame& f, const Listen& l, double dt);
  const Cue& Last() const { return cue_; }

 private:
  double Rand();
  void NewSection(const char* why);
  float Gate() const;

  unsigned rng_;
  Cue cue_;
  double time_ = 0;
  // energy and moods
  double slow_ = 0, fast_ = 0, mood_time_ = 0, target_time_ = 0;
  Mood target_ = kCalm;
  // breakdowns (the absolute loudness, weighted to the bass)
  double short_e_ = 0, long_e_ = 0, low_for_ = 0, before_ = 0;
  bool armed_ = false;
  // the beat clock
  double intervals_[12] = {};
  int n_int_ = 0;
  double last_onset_ = -10, since_tick_ = 0;
  int ticks_ = 0;
  // the section
  double section_time_ = 0;
  bool pending_mood_ = false;   // a mood change waiting for the next downbeat
  Recent rhythms_{3};
};

enum Gesture {
  kOrbit, kFigure8, kSpiral, kStar, kZigzag, kRoam, kLissajous, kEpicycle, kPendulum, kBounce, kHop, kScribble,
  kStill, kGestures
};
const char* Name(Gesture g);

struct Pose {
  double x = 0.5, y = 0.5;     // where the cursor should be (0..1; may wrap past the edges)
  bool striking = false;       // a strike: a straight line, fire held
  int sdx = 0, sdy = 0;        // the strike's direction (-1 / 0 / +1; screen: down = +1)
  double strike_len = 0;       // its length, in screen widths
  bool strike_started = false; // this frame
  float rush = 0;              // 0..1: how fast the cursor should move (vigour; 1 during a strike)
  float paint = 0;             // 0..1: how much the base gesture should paint (low in sparse percussive music)
  float gate = 1;              // the section's rhythm (Cue::gate; 1 during a strike)
  bool hop = false;            // a hop's jump this frame (the performers may lift the paint while it travels)
  const char* gesture = nullptr;   // the new gesture's name, the frame it changes
};

class Hand {
 public:
  // aspect: the screen's width / height as seen (circles stay round); seed: per program.
  explicit Hand(double aspect = 1.6, unsigned seed = 1);
  // The point the gestures move around (the player's last place for the light); default the middle.
  void SetAnchor(double x, double y) { ax_ = x, ay_ = y; }
  // cur_x / cur_y: where the cursor really is (0..1), or < 0 if not known. max_speed: how fast the cursor can go
  // without a rush, screen widths a second (0 = any speed: the path slows to what the cursor can follow).
  Pose Step(const music::Frame& f, const Listen& l, const Cue& c, double dt, double cur_x, double cur_y,
            double max_speed);
  void EndStrike() { strike_left_ = 0; }   // the cursor has drawn the whole line
  Gesture Current() const { return g_; }

 private:
  void Choose(const Cue& c);
  double Rand();   // 0..1

  double aspect_;
  unsigned rng_;
  double ax_ = 0.5, ay_ = 0.5;
  Gesture g_ = kOrbit;
  Recent recent_{5};
  double theta_ = 0, turn_ = 1, since_flip_ = 0, since_change_ = 0, time_ = 0;
  double size_ = 0.12, kick_ = 0, cycles_ = 0.5;   // cycles: turns a bar (tempo-locked)
  int change_at_ = 0;          // beats into the section at which a long section changes gesture halfway
  // star / zigzag / hop: the vertex we are heading for and where we came from
  int vertex_ = 0, star_n_ = 5, star_m_ = 2;
  double from_x_ = 0, from_y_ = 0, to_x_ = 0, to_y_ = 0, leg_ = 1, zig_y_ = 0, zig_dir_ = 1;
  // Lissajous / epicycles / pendulum / bounce / scribble
  int la_ = 1, lb_ = 2, epi_k_ = -3;
  double lphase_ = 0, epi_d_ = 0.4, bx_ = 0, by_ = 0, bvx_ = 1, bvy_ = 0.7, sc_[3] = {};
  // the drifting centre
  double drift_a_ = 0, drift_b_ = 0;
  // strikes
  int strike_set_ = 0, strike_i_ = 0;
  double strike_left_ = 0, since_strike_ = 10, sx_ = 0, sy_ = 0, s_len_ = 0, s_prog_ = 0;
  int sdx_ = 0, sdy_ = 0;
};

}  // namespace motion
