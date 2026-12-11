// performer.cpp - see performer.h.
#include "performer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string_view>

#include "motion.h"

namespace performer {
namespace {

constexpr double kPi = 3.14159265358979;
Config g_cfg;
std::mt19937 g_rng{12345};   // seeded per run in Configure (PERFORMER_SEED=n: the same show, for tests)
motion::Ears g_ears;
motion::Conductor g_conductor{12345};
motion::Hand g_hand;
motion::Recent g_kinds{2};   // the kinds of change made at the last section starts
motion::Recent g_shapes{3};  // the live settings' shapes

// The 8 directions, clockwise from right.
const int kDx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
const int kDy[8] = {0, 1, 1, 1, 0, -1, -1, -1};

enum Kind { kPreset, kSymmetry, kShape, kLook, kStyle, kKinds };
enum PushShape { kNeutral, kRising, kFalling, kPumping, kSlowTrails, kSmallSlow, kSparse, kWaves, kShapes };
const char* const kShapeNames[kShapes] = {"neutral", "rising pulse", "falling into trails", "pumping", "slow trails",
                                          "small and slow", "sparse", "waves"};

struct State {
  // hands
  double x = 0.5, y = 0.5;   // the cursor (0..1): from RAM, else estimated from the stick
  double last_x = -1, last_y = -1;
  double speed = 0;          // how fast the cursor moves while pushed (screen widths a second; measured)
  double acc_d = 0, acc_t = 0;
  bool pushed = false, was_striking = false;   // last frame
  double fire_left = 0, lift = 0;   // fire held for a beat; lifted while a hop travels
  double pulse_phase = 0;
  double quiet = 0;          // hands off after the player moved
  double strike_x = 0, strike_y = 0, strike_time = 0;   // where the strike started, how long it has run
  double no_choices = 0;     // after the player chose something
  // the section's live settings
  PushShape shape = kNeutral;
  float amount = 0.5f;       // how strong this section's shape is
  float pump = 0;            // a downbeat's push, decaying
} g;

double Wrap(double d) { return std::remainder(d, 1.0); }   // the shortest way across a wrapping screen
double Rand() { return std::uniform_real_distribution<double>(0, 1)(g_rng); }

// The live settings' shape for a section, by mood.
void NewShape(const motion::Cue& c) {
  static const double kW[motion::kMoods][kShapes] = {
      // neutral rising falling pumping slow small sparse waves
      {2, 0, 0, 0, 3, 1, 1, 2},   // calm
      {2, 1, 0, 2, 1, 0, 1, 2},   // groove
      {0, 4, 0, 1, 0, 0, 1, 0},   // build
      {2, 0, 0, 3, 0, 0, 1, 1},   // peak
      {0, 0, 4, 0, 2, 0, 1, 1},   // release
      {0, 0, 1, 0, 2, 4, 1, 0},   // breakdown
  };
  double w[kShapes];
  for (int i = 0; i < kShapes; ++i) w[i] = kW[c.mood][i] * g_shapes.Weight(i);
  const int s = motion::Pick(w, kShapes, Rand());
  g.shape = PushShape(s < 0 ? 0 : s);
  g_shapes.Use(g.shape);
  g.amount = float(0.4 + 0.6 * Rand());
}

// This frame's pushes from the section's shape (0..1 each: right pulse, left slow-mo, up rush, down shrink).
void Pushes(const motion::Cue& c, const music::Frame& f, double dt, float* m) {
  const float a = g.amount, pos = float(c.section_pos);
  if (c.downbeat) g.pump = 1;
  g.pump *= float(std::exp(-dt / 0.35));
  switch (g.shape) {
    case kNeutral: m[0] = 0.25f * std::max(0.f, f.treble - f.bass); break;   // the preset's own, a touch of treble
    case kRising: m[1] = a * 0.7f * pos, m[0] = a * 0.5f * pos * pos; break;   // the trails grow, pulsing at the top
    case kFalling: m[1] = a * pos, m[0] = 0.3f * a * (1 - pos); break;       // into long trails
    case kPumping: m[0] = a * 0.7f * g.pump, m[3] = a * 0.25f * (1 - g.pump); break;   // breathes with the bar
    case kSlowTrails: m[1] = a * 0.8f; break;
    case kSmallSlow: m[3] = a * 0.8f, m[1] = a * 0.5f; break;
    case kSparse: m[0] = a * 0.4f; break;
    case kWaves: {   // slow swells between slow-mo and pulse, a bar or two each way
      const double t = c.tempo > 0 ? (c.section_beats + c.phase) / 8.0 : c.section_pos * 2;
      const float w = float(std::sin(t * kPi));
      m[0] = a * std::max(0.f, w), m[1] = a * 0.8f * std::max(0.f, -w);
      break;
    }
    default: break;
  }
  if (c.mood == motion::kBreakdown) m[3] = std::max(m[3], 0.5f);
  // A rhythm already gates the fire: the pulse (the program's own blinking) gives way, or the two together leave
  // the screen nearly empty.
  if (c.rhythm != motion::kHeld && c.tempo > 0) m[0] *= 0.35f;
}

}  // namespace

void Configure(const Config& c) {
  g_cfg = c;
  const char* seed_env = std::getenv("PERFORMER_SEED");
  const unsigned seed = seed_env ? unsigned(std::atoi(seed_env)) : std::random_device{}();
  g_rng.seed(seed);
  g_conductor = motion::Conductor(seed * 2654435761u + 1);
  g_hand = motion::Hand(c.aspect, seed);
  g.speed = c.speed_x / c.width;
}

Out Step(const music::Frame& f, double dt, Mode mode, bool player_moving, bool player_chose, const Cursor& cur) {
  Out o;
  g.no_choices = std::max(0.0, g.no_choices - dt);
  if (player_chose) g.no_choices = 15;
  if (player_moving) g.quiet = 1.5;

  // Where the cursor is, and how fast it goes while we push it outside strikes (it changes with the preset and
  // the rush; the programs step a cell every few frames: measured over half a second).
  if (cur.known) {
    if (g.last_x >= 0 && g.pushed && !g.was_striking) {
      const double moved = std::hypot(Wrap(cur.x - g.last_x), Wrap(cur.y - g.last_y) / g_cfg.aspect);
      if (moved < 0.3) g.acc_d += moved, g.acc_t += dt;
      if (g.acc_t >= 0.5) g.speed += (g.acc_d / g.acc_t - g.speed) * 0.5, g.acc_d = g.acc_t = 0;
    }
    g.x = cur.x, g.y = cur.y, g.last_x = cur.x, g.last_y = cur.y;
  }
  g.pushed = false, g.was_striking = false;

  // The music, tracked even while the player plays (so a drop is known when it comes).
  const motion::Listen heard = g_ears.Step(f, dt);
  const motion::Cue c = g_conductor.Step(f, heard, dt);
  const double e = f.silent ? 0.0 : 0.5 * f.bass + 0.3 * f.mid + 0.2 * f.treble;   // for the fire

  if (mode == kOff || f.silent) {
    g.fire_left = 0;
    return o;
  }

  // A new section: its live settings' shape, and (full mode) its choices.
  if (c.section) {
    NewShape(c);
    static char detail[160];
    std::snprintf(detail, sizeof detail, "%s (%s), %d beats, rhythm %s, settings %s, intensity %.2f, tempo %.0f",
                  motion::Name(c.mood), c.why, c.section_len, motion::Name(c.rhythm), kShapeNames[g.shape],
                  c.intensity, c.tempo > 0 ? 60 / c.tempo : 0.0);
    o.detail = detail;
    static const char* const kMoments[motion::kMoods] = {"Calm", "Groove", "Build", "Peak", "Release", "Breakdown"};
    o.moment = c.drop ? "Drop" : kMoments[c.mood];
  }
  if (mode == kFull && g.no_choices <= 0) {
    if (c.section) {
      if (c.drop) {
        o.one_shot = o.new_preset = o.new_symmetry = true;
      } else if (std::string_view(c.why) == "mood" || std::string_view(c.why) == "breakdown") {
        o.new_preset = true;
        const int extra = int(Rand() * 3);
        o.new_symmetry = extra == 0, o.new_shape = extra == 1, o.new_look = extra == 2 && c.mood != motion::kCalm;
      } else if (!(c.mood == motion::kCalm && Rand() < 0.35)) {   // (a calm section sometimes just goes on)
        static const double kW[motion::kMoods][kKinds] = {
            // preset symmetry shape look style
            {3, 1, 1, 0.5, 0.3},   // calm
            {2, 2, 2, 1, 1},       // groove
            {1, 2, 3, 0.5, 1},     // build
            {2, 3, 2, 1.5, 1.5},   // peak
            {3, 1, 1, 1, 0.5},     // release
            {2, 1, 1, 0, 0},       // breakdown
        };
        const int n = c.intensity > 0.6f && Rand() < 0.5 ? 2 : 1;
        for (int k = 0; k < n; ++k) {
          double w[kKinds];
          for (int i = 0; i < kKinds; ++i) w[i] = kW[c.mood][i] * g_kinds.Weight(i);
          const int pick = motion::Pick(w, kKinds, Rand());
          g_kinds.Use(pick);
          switch (pick) {
            case kPreset: o.new_preset = true; break;
            case kSymmetry: o.new_symmetry = true; break;
            case kShape: o.new_shape = true; break;
            case kLook: o.new_look = true; break;
            case kStyle: o.toggle_style = true; break;
            default: break;
          }
        }
      }
    } else if (c.mood == motion::kPeak && c.downbeat && c.section_beats % 8 == 1 && c.section_beats > 1 &&
               Rand() < 0.4) {
      o.new_symmetry = true;   // a peak flicks its symmetry on the bar
    }
  }
  Pushes(c, f, dt, o.push);

  // The hands: follow the gesture (motion.h). The path slows to what the cursor can follow without a rush.
  const motion::Pose pose = g_hand.Step(f, heard, c, dt, g.x, g.y, std::max(0.02, g.speed));
  o.gesture = pose.gesture;
  o.strike = pose.strike_started;
  static const bool trace = std::getenv("PERFORMER_LOG") != nullptr;   // tests: the hands twice a second
  static int n = 0;
  if (trace && (++n % 25 == 0 || pose.strike_started))
    std::fprintf(stderr, "perf %5.1fs %s full %.2f in %.2f gate %.0f %s%s cur %.2f,%.2f%s to %.2f,%.2f rush %.2f "
                 "paint %.2f push %.2f %.2f %.2f %.2f\n", n * dt, motion::Name(c.mood), heard.fullness, c.intensity,
                 pose.gate, motion::Name(g_hand.Current()), pose.strike_started ? " STRIKE" : "", g.x, g.y,
                 cur.known ? "" : "?", pose.x, pose.y, pose.rush, pose.paint, o.push[0], o.push[1], o.push[2],
                 o.push[3]);
  if (g.quiet > 0) {
    g.quiet -= dt;
    g.fire_left = 0;
    if (pose.striking) g_hand.EndStrike();   // (no strike of ours while the player plays)
    o.strike = false;
    return o;
  }
  // The rush (the cursor's speed) belongs to peaks and drops: elsewhere a fast cursor spreads the patterns thin.
  o.rush = pose.striking ? pose.rush
                         : pose.rush * (c.mood == motion::kPeak || c.drop ? 1.f : c.mood == motion::kBuild ? 0.3f : 0.2f);
  int dx = 0, dy = 0;
  if (pose.striking) {
    // A straight line: the strike's own direction held (no steering wobble) until the cursor has gone its length.
    if (pose.strike_started) g.strike_x = g.x, g.strike_y = g.y, g.strike_time = 0;
    g.strike_time += dt;
    dx = pose.sdx, dy = pose.sdy;
    const double gone = std::hypot(Wrap(g.x - g.strike_x), Wrap(g.y - g.strike_y) / g_cfg.aspect);
    if (gone >= pose.strike_len * 0.95 || g.strike_time > 1.2) g_hand.EndStrike();
    o.fire = true;
  } else {
    // Steer: the nearest of the 8 directions toward the point (nothing when there: the cursor rests).
    const double tx = Wrap(pose.x - g.x), ty = Wrap(pose.y - g.y) / g_cfg.aspect;   // in screen widths
    const double cell = g_cfg.speed_x / g_cfg.width * 0.05;   // about one cursor step
    const double dist = std::hypot(tx, ty);
    if (dist > std::max(cell, 0.012)) {
      const int d = int(std::lround(std::atan2(ty, tx) / (kPi / 4))) & 7;
      dx = kDx[d], dy = kDy[d];
    }
    // Fire: beats hold it (shorter in sparse percussive music: the strikes are the lines); the section's rhythm
    // gates the rest - held: loud passages pulse it as before; a rhythm: on its steps. A hop lifts it while the
    // cursor travels to its new place (separate blooms, not a line between them).
    if (pose.hop) g.lift = 0.6;
    if (g.lift > 0) g.lift = dist < 0.03 ? 0 : g.lift - dt;
    if (f.beat) g.fire_left = std::max(g.fire_left, (0.2 + 0.2 * f.beat_strength) * (0.4 + 0.6 * pose.paint));
    if (c.drop) g.fire_left = 0.8;
    const bool rhythm = c.rhythm != motion::kHeld && c.tempo > 0;
    if (g.lift > 0) {
      o.fire = false;
    } else if (rhythm) {
      o.fire = pose.gate > 0.5f && (pose.paint > 0.35f || g.fire_left > 0);
      if (g.fire_left > 0) g.fire_left -= dt;
    } else if (g.fire_left > 0) {
      o.fire = true;
      g.fire_left -= dt;
    } else if (e > 0.55 && pose.paint > 0.5) {
      g.pulse_phase += dt * (4 + 8 * f.treble);
      o.fire = std::fmod(g.pulse_phase, 1.0) < 0.5;
    }
  }
  o.dx = dx, o.dy = dy;
  g.pushed = dx || dy, g.was_striking = pose.striking;
  if (!cur.known) {   // no RAM: estimate where the stick took it (wrapping like the programs' cursors)
    g.x = std::fmod(g.x + dx * g_cfg.speed_x / g_cfg.width * dt + 1.0, 1.0);
    g.y = std::fmod(g.y + dy * g_cfg.speed_y / g_cfg.height * dt + 1.0, 1.0);
  }
  return o;
}

}  // namespace performer
