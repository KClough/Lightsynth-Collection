// performer.cpp - see performer.h.
#include "performer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

#include "motion.h"

namespace performer {
namespace {

constexpr double kPi = 3.14159265358979;
Config g_cfg;
std::mt19937 g_rng{12345};   // fixed seed: headless tests repeat
motion::Ears g_ears;
motion::Hand g_hand;

// The 8 directions, clockwise from right.
const int kDx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
const int kDy[8] = {0, 1, 1, 1, 0, -1, -1, -1};

struct State {
  // hands
  double x = 0.5, y = 0.5;   // the cursor (0..1): from RAM, else estimated from the stick
  double last_x = -1, last_y = -1;
  double speed = 0;          // how fast the cursor moves while pushed (screen widths a second; measured)
  double acc_d = 0, acc_t = 0;
  bool pushed = false, was_striking = false;   // last frame
  double fire_left = 0;
  double pulse_phase = 0;
  double quiet = 0;          // hands off after the player moved
  double strike_x = 0, strike_y = 0, strike_time = 0;   // where the strike started, how long it has run
  // musical moments
  double no_choices = 0;     // after the player chose something
  double short_e = 0, long_e = 0;   // energy, ~0.5 s and ~8 s averages
  double low_for = 0;        // seconds the short energy has been well under the long one
  bool breakdown = false;
  double before = 0;         // the loudness before the breakdown (its end is a return to it)
  bool drop_armed = false;   // a breakdown long enough that its end counts as a drop
  int beats = 0, phrases = 0;
  double since_choice = 100; // seconds since the last automatic choice
} g;

double Wrap(double d) { return std::remainder(d, 1.0); }   // the shortest way across a wrapping screen

}  // namespace

void Configure(const Config& c) {
  g_cfg = c;
  g_hand = motion::Hand(c.aspect, unsigned(c.width + c.height));
  g.speed = c.speed_x / c.width;
}

Out Step(const music::Frame& f, double dt, Mode mode, bool player_moving, bool player_chose, const Cursor& cur) {
  Out o;
  g.no_choices = std::max(0.0, g.no_choices - dt);
  g.since_choice += dt;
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

  // Energy and the moments, tracked even while the player plays (so a drop is known when it comes).
  // (sections from the absolute loudness, weighted to the bass: the normalised bands re-level within seconds)
  const double e = f.silent ? 0.0 : 0.5 * f.bass + 0.3 * f.mid + 0.2 * f.treble;   // for the hands
  const double loud = f.silent ? 0.0 : 0.6 * f.bass_level + 0.4 * f.level;
  g.short_e += (loud - g.short_e) * std::min(1.0, dt / 0.5);
  g.long_e += (loud - g.long_e) * std::min(1.0, dt / 8.0);
  const bool low = g.long_e > 0.2 && g.short_e < g.long_e - 0.08;   // ~5 dB under the recent level
  g.low_for = low ? g.low_for + dt : 0;
  if (!g.breakdown && g.low_for > 2.0) {
    g.breakdown = true;
    g.before = g.long_e;
    o.moment = "Breakdown";
  }
  if (g.breakdown && g.low_for > 4.0) g.drop_armed = true;
  bool drop = false;
  if (g.breakdown && g.short_e > g.before - 0.03 && f.beat) {
    g.breakdown = false;
    drop = g.drop_armed;
    g.drop_armed = false;
  }
  if (f.beat) ++g.beats;
  const motion::Listen heard = g_ears.Step(f, dt);

  if (mode == kOff || f.silent) {
    g.fire_left = 0;
    return o;
  }

  // Live settings: breakdowns go sparse and small; otherwise the bass grows the pattern and busy treble thins
  // the stream a little.
  if (g.breakdown) {
    o.pulse = 0.7f;
    o.size = -0.6f;
  } else {
    o.pulse = float(std::clamp(0.6 * f.treble - 0.5 * f.bass, -1.0, 1.0)) * 0.6f;
    o.size = float(std::clamp((f.bass - 0.4) * 1.6, -1.0, 1.0));
  }

  // Choices, at clear moments only.
  if (mode == kFull && g.no_choices <= 0) {
    if (drop) {
      o.moment = "Drop";
      o.one_shot = o.new_preset = o.new_symmetry = true;
      g.beats = 0;
      g.since_choice = 0;
    } else if (f.beat && g.beats >= 32 && g.since_choice > 8) {
      o.moment = "Phrase";
      g.beats = 0;
      g.since_choice = 0;
      o.new_preset = true;
      if (++g.phrases % 2 == 0) {
        switch (g_rng() % 3) {
          case 0: o.new_look = true; break;
          case 1: o.toggle_style = true; break;
          default: o.new_shape = true; break;
        }
      }
    }
  }

  // The hands: follow the gesture (motion.h). The path slows to what the cursor can follow without a rush.
  const motion::Pose pose = g_hand.Step(f, heard, dt, g.x, g.y, std::max(0.02, g.speed), g.breakdown && !drop,
                                        drop);
  o.gesture = pose.gesture;
  o.strike = pose.strike_started;
  static const bool trace = std::getenv("PERFORMER_LOG") != nullptr;   // tests: the hands twice a second
  static int n = 0;
  if (trace && (++n % 25 == 0 || pose.strike_started))
    std::fprintf(stderr, "perf %5.1fs full %.2f perc %.2f %s%s punch %.2f iso %.2f cur %.2f,%.2f%s to %.2f,%.2f rush %.2f "
                 "paint %.2f speed %.3f\n", n * dt, heard.fullness, heard.percussive, motion::Name(g_hand.Current()),
                 pose.strike_started ? " STRIKE" : "", heard.punch, heard.isolation, g.x, g.y, cur.known ? "" : "?",
                 pose.x, pose.y, pose.rush, pose.paint, g.speed);
  if (g.quiet > 0) {
    g.quiet -= dt;
    g.fire_left = 0;
    if (pose.striking) g_hand.EndStrike();   // (no strike of ours while the player plays)
    o.strike = false;
    return o;
  }
  o.rush = pose.rush;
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
    if (std::hypot(tx, ty) > std::max(cell, 0.012)) {
      const int d = int(std::lround(std::atan2(ty, tx) / (kPi / 4))) & 7;
      dx = kDx[d], dy = kDy[d];
    }
    // Fire: beats hold it (shorter in sparse percussive music: the strikes are the lines), loud passages pulse it.
    if (f.beat) g.fire_left = std::max(g.fire_left, (0.2 + 0.2 * f.beat_strength) * (0.4 + 0.6 * pose.paint));
    if (drop) g.fire_left = 0.8;
    if (g.fire_left > 0) {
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
