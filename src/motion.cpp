// motion.cpp - see motion.h. (A copy lives in tripatron\src: keep them alike.)
#include "motion.h"

#include <algorithm>
#include <cmath>

namespace motion {
namespace {

constexpr double kPi = 3.14159265358979;
double Clamp01(double v) { return std::clamp(v, 0.0, 1.0); }
// Smoothing toward v with time constant tau.
void Ease(double& x, double v, double dt, double tau) { x += (v - x) * std::min(1.0, dt / tau); }

}  // namespace

const char* Name(Gesture g) {
  static const char* const kNames[kGestures] = {"Orbit", "Figure eight", "Spiral", "Star", "Zigzag", "Roam"};
  return g >= 0 && g < kGestures ? kNames[g] : "?";
}

// ---- Ears ----

Listen Ears::Step(const music::Frame& f, double dt) {
  Listen l;
  time_ += dt;
  since_beat_ += dt;
  if (f.silent) {
    Ease(full_, 0, dt, 0.8);
    Ease(perc_, 0, dt, 2.0);
    short_loud_ = 0;
    l.fullness = float(full_), l.percussive = float(perc_);
    return l;
  }
  // Loudness against its own recent peak (the absolute level depends on the PC's volume and the track's mastering;
  // the peak falls 0.6 dB a second, so a quiet song settles in within half a minute).
  const double loud = 0.6 * f.bass_level + 0.4 * f.level;
  Ease(short_loud_, loud, dt, 0.4);
  peak_loud_ = std::max(short_loud_, peak_loud_ - 0.01 * dt);
  const double loud_rel = Clamp01(1.0 - (peak_loud_ - short_loud_) / 0.2);   // 12 dB under the peak = 0
  // Spread: how many bands are busy (each is normalised to its own peak; one under the loudest by 24 dB is 0).
  int busy = 0;
  for (float b : f.bands) busy += b > 0.45f;
  Ease(spread_, busy / double(music::kBands), dt, 0.6);
  // Beat density over the last 4 s (2.5 a second = 1).
  int recent = 0;
  for (double t : beat_times_) recent += t > 0 && time_ - t < 4.0;
  const double density = Clamp01(recent / 10.0);
  const double raw = 0.45 * loud_rel + 0.35 * Clamp01(spread_ * 1.5) + 0.2 * density;
  Ease(full_, raw, dt, raw > full_ ? 0.6 : 1.5);

  // Isolation: how far the whole signal fell between the last beat and this one. A hit in silence: 40 dB; a kick
  // on top of a full mix: ~8 dB (measured: logs\contrast.wav, test120.wav 6 dB). (The low bands alone dip far
  // between kicks even in a dense mix: not used.) 6 dB = 0 .. 24 dB = 1.
  if (since_beat_ > 0.06) dip_ = std::min(dip_, double(f.level));
  if (since_beat_ < 0.12) last_peak_ = std::max(last_peak_, double(f.level));
  if (f.beat) {
    l.dip_db = float(60 * (std::max(double(f.level), last_peak_) - dip_));
    l.isolation = float(Clamp01((l.dip_db - 6.0) / 18.0));
    if (since_beat_ > 2.0) l.isolation = std::max(l.isolation, 0.8f);  // the first beat after a gap
    l.punch = f.beat_strength * (0.3f + 0.7f * l.isolation);
    // an accent: well above the recent beats' strength (a pronounced beat, isolated or not)
    l.accent = f.beat_strength >= 0.95f || f.beat_strength > avg_strength_ + 0.15;
    avg_strength_ += (f.beat_strength - avg_strength_) * 0.15;
    perc_ += (l.isolation - perc_) * 0.2;
    beat_times_[beat_n_++ % 16] = time_;
    since_beat_ = 0;
    dip_ = 1;
    last_peak_ = f.level;
  } else if (since_beat_ > 1.5) {
    Ease(perc_, 0, dt, 3.0);   // no beats: not percussive
  }
  l.fullness = float(full_), l.percussive = float(perc_);
  return l;
}

// ---- Hand ----

Hand::Hand(double aspect, unsigned seed) : aspect_(aspect), rng_(seed * 2654435761u + 12345u) {}

double Hand::Rand() {
  rng_ = rng_ * 1664525u + 1013904223u;
  return (rng_ >> 8) / double(1u << 24);
}

void Hand::Choose(float fullness, bool vigorous, bool gentle) {
  // weights per gesture: quiet / middling / full music
  static const double kW[3][kGestures] = {
      // orbit fig8 spiral star zigzag roam
      {3, 2, 3, 0.5, 0, 1},
      {1, 3, 2, 2, 1, 3},
      {0, 2, 0.5, 3, 3, 2},
  };
  double w[kGestures];
  const int band = fullness < 0.33f ? 0 : fullness < 0.62f ? 1 : 2;
  for (int i = 0; i < kGestures; ++i) w[i] = kW[band][i];
  if (vigorous) w[kOrbit] = w[kSpiral] = 0, w[kStar] += 2, w[kZigzag] += 2;
  if (gentle) w[kStar] = w[kZigzag] = 0, w[kOrbit] += 2, w[kSpiral] += 2;
  w[g_] = 0;   // something new
  double sum = 0;
  for (double v : w) sum += v;
  double r = Rand() * sum;
  int pick = 0;
  for (; pick < kGestures - 1; ++pick)
    if ((r -= w[pick]) < 0) break;
  g_ = Gesture(pick);
  since_change_ = 0;
  beats_ = 0;
  // the gesture's own choices
  static const int kStars[][2] = {{5, 2}, {7, 3}, {8, 3}, {3, 1}, {4, 1}, {7, 2}, {6, 1}};
  const int s = int(Rand() * 7) % 7;
  star_n_ = kStars[s][0], star_m_ = kStars[s][1];
  zig_y_ = 0, zig_dir_ = Rand() < 0.5 ? 1 : -1;
  vertex_ = 0, leg_ = 1;
  strike_set_ = int(Rand() * 5) % 5;
  if (Rand() < 0.5) turn_ = -turn_;
}

Pose Hand::Step(const music::Frame& f, const Listen& l, double dt, double cur_x, double cur_y, double max_speed,
                bool breakdown, bool drop) {
  Pose p;
  time_ += dt;
  since_change_ += dt;
  since_flip_ += dt;
  since_strike_ += dt;
  const double full = l.fullness;
  if (f.silent) {   // nothing playing: a slow, small drift (the programs paint nothing without fire anyway)
    theta_ += dt * 0.1 * 2 * kPi;
    p.x = ax_ + 0.08 * std::cos(theta_), p.y = ay_ + 0.08 * aspect_ * std::sin(theta_);
    p.paint = 0;
    return p;
  }

  // A new gesture: at a phrase, when the music changes character (held 2 s), at a drop / breakdown, or after 20 s.
  const int band = full < 0.33 ? 0 : full < 0.62 ? 1 : 2;
  if (band != band_) band_time_ += dt; else band_time_ = 0;
  if (band_time_ > 2.0) band_ = band, band_time_ = 0;
  bool change = false, vigorous = false, gentle = false;
  if (drop) change = vigorous = true;
  else if (breakdown && !in_breakdown_) change = gentle = true;
  else if (f.beat && beats_ >= 16 && since_change_ > 6) change = true;
  else if (band_ != band_for_ && since_change_ > 3) change = true;
  else if (since_change_ > 20) change = true;
  in_breakdown_ = breakdown;
  if (f.beat) ++beats_;
  if (change) {
    Choose(float(full), vigorous, gentle || breakdown);
    band_for_ = band_;
    p.gesture = Name(g_);
  }

  // Size and speed from the fullness; a beat kicks the size out a little.
  double want = 0.07 + 0.2 * full + 0.06 * f.bass;
  if (breakdown) want *= 0.6;
  Ease(size_, want, dt, 0.5);
  if (f.beat) kick_ = std::max(kick_, 0.3 * double(f.beat_strength) * (0.5 + full));
  kick_ *= std::exp(-dt / 0.25);
  const double s = size_ * (1 + kick_);
  if (f.beat && f.beat_strength > 0.7f && since_flip_ > 4) turn_ = -turn_, since_flip_ = 0;
  double rev = 0.1 + 0.45 * full + 0.25 * f.mid;   // turns a second
  if (max_speed > 0) rev = std::min(rev, max_speed * 1.1 / (2 * kPi * s * 1.25));
  theta_ += turn_ * rev * 2 * kPi * dt;

  // The drifting centre (roam: across the whole screen).
  const double roam = g_ == kRoam ? 0.3 : 0.06 + 0.1 * full;
  drift_a_ += dt * 2 * kPi * (g_ == kRoam ? 0.11 + 0.1 * full : 0.05);
  drift_b_ += dt * 2 * kPi * (g_ == kRoam ? 0.083 + 0.08 * full : 0.037);
  const double cx = ax_ + roam * std::sin(drift_a_), cy = ay_ + roam * 0.9 * std::sin(drift_b_);

  // The gesture's offset from the centre, in screen widths (y scaled by the aspect below).
  double ox = 0, oy = 0;
  switch (g_) {
    case kOrbit: ox = 1.25 * s * std::cos(theta_), oy = 0.85 * s * std::sin(theta_); break;
    case kFigure8: ox = 1.4 * s * std::sin(theta_), oy = 0.8 * s * std::sin(2 * theta_); break;
    case kSpiral: {
      const double r = s * (0.2 + 0.8 * (0.5 + 0.5 * std::sin(theta_ * 0.13)));
      ox = 1.3 * r * std::cos(theta_), oy = 0.9 * r * std::sin(theta_);
      break;
    }
    case kRoam: ox = 0.6 * s * std::cos(theta_), oy = 0.45 * s * std::sin(theta_); break;
    case kStar:
    case kZigzag: {
      // straight legs between vertices: the next one on a beat (once most of the way), or when the last leg is
      // done and no beat came for a while
      const double leg_time = 0.35 - 0.2 * full;
      leg_ += dt / leg_time;   // past 1: resting on the vertex
      const bool next = (f.beat && leg_ > 0.6) || leg_ > 2.5;
      if (next || since_change_ == 0) {
        from_x_ = to_x_, from_y_ = to_y_;
        if (g_ == kStar) {
          vertex_ = (vertex_ + 1) % star_n_;
          const double a = 2 * kPi * vertex_ * star_m_ / star_n_ - kPi / 2 + theta_ * 0.05;
          to_x_ = 1.5 * std::cos(a), to_y_ = 1.0 * std::sin(a);
        } else {
          vertex_ ^= 1;
          zig_y_ += 0.35 * zig_dir_;
          if (std::fabs(zig_y_) > 1.0) zig_dir_ = -zig_dir_, zig_y_ = std::clamp(zig_y_, -1.0, 1.0);
          to_x_ = vertex_ ? 1.7 : -1.7, to_y_ = zig_y_;
        }
        if (since_change_ == 0) from_x_ = to_x_, from_y_ = to_y_;
        leg_ = 0;
      }
      const double t = std::min(1.0, leg_), e = 1 - (1 - t) * (1 - t);   // ease out: a snap, then settle
      ox = s * (from_x_ + (to_x_ - from_x_) * e), oy = s * 0.8 * (from_y_ + (to_y_ - from_y_) * e);
      break;
    }
    default: break;
  }
  const double path_x = cx + ox, path_y = cy + oy * aspect_;

  // Strikes: a punchy beat (or the drop) draws a straight line from where the cursor is.
  // Two kinds: an isolated hit (any time, 0.18 s apart: sparse percussive music becomes a play of lines) and an
  // accent in full music (1.2-2 s apart, so the gestures show between them).
  const bool isolated = l.isolation > 0.4f && l.punch > 0.5 - 0.15 * l.percussive && since_strike_ > 0.18;
  const bool accented = f.beat && l.accent && f.beat_strength > 0.7f && since_strike_ > 1.2 + 0.8 * full;
  if (drop || isolated || accented) {
    const double from_x = cur_x >= 0 ? cur_x : path_x, from_y = cur_y >= 0 ? cur_y : path_y;
    auto toward = [&](double dx, double dy, int* ox8, int* oy8) {   // the nearest of the 8 directions
      const int d = int(std::lround(std::atan2(dy, dx) / (kPi / 4))) & 7;
      static const int kX[8] = {1, 1, 0, -1, -1, -1, 0, 1}, kY[8] = {0, 1, 1, 1, 0, -1, -1, -1};
      *ox8 = kX[d], *oy8 = kY[d];
    };
    const double rx = (from_x - ax_), ry = (from_y - ay_) / aspect_;
    const bool near_centre = std::hypot(rx, ry) < 0.05;
    int dx = 0, dy = 0;
    switch (strike_set_) {
      case 0:   // across, up and down
        if (strike_i_ % 2 == 0) dx = (strike_i_ / 2) % 2 ? -1 : 1; else dy = (strike_i_ / 2) % 2 ? -1 : 1;
        break;
      case 1: {  // the diagonals, turning
        static const int kD[4][2] = {{1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
        dx = kD[strike_i_ % 4][0], dy = kD[strike_i_ % 4][1];
        break;
      }
      case 2:   // out from the centre
        if (!near_centre) { toward(rx, ry, &dx, &dy); break; }
        [[fallthrough]];
      case 3:   // any of the eight, never the last one again
        do toward(std::cos(Rand() * 2 * kPi), std::sin(Rand() * 2 * kPi), &dx, &dy);
        while (dx == sdx_ && dy == sdy_);
        break;
      default:  // in through the centre
        if (near_centre) toward(std::cos(Rand() * 2 * kPi), std::sin(Rand() * 2 * kPi), &dx, &dy);
        else toward(-rx, -ry, &dx, &dy);
        break;
    }
    ++strike_i_;
    const double punch = drop ? 1.0 : std::max(double(l.punch), isolated ? 0.0 : 0.5 * f.beat_strength);
    s_len_ = std::min(0.5, 0.1 + 0.25 * punch + 0.15 * full);
    sx_ = from_x, sy_ = from_y, sdx_ = dx, sdy_ = dy, s_prog_ = 0;
    strike_left_ = 0.12 + 0.25 * s_len_;   // (the copies that move the cursor themselves end it when it gets there)
    since_strike_ = 0;
    p.strike_started = true;
  }
  if (strike_left_ > 0) {
    const double total = 0.12 + 0.25 * s_len_;
    strike_left_ -= dt;
    s_prog_ = Clamp01(1 - strike_left_ / total);
    const double k = (sdx_ && sdy_) ? 0.7071 : 1.0;
    const double e = 1 - (1 - s_prog_) * (1 - s_prog_);
    p.x = sx_ + sdx_ * s_len_ * k * e, p.y = sy_ + sdy_ * s_len_ * k * e * aspect_;
    p.striking = true, p.sdx = sdx_, p.sdy = sdy_, p.strike_len = s_len_;
    p.rush = 1, p.paint = 1;
    return p;
  }
  // After a strike, back to the path over 0.35 s (no jump).
  const double back = Clamp01(since_strike_ / 0.35);
  if (back < 1) {
    const double k = (sdx_ && sdy_) ? 0.7071 : 1.0;
    const double ex = sx_ + sdx_ * s_len_ * k, ey = sy_ + sdy_ * s_len_ * k * aspect_;
    auto wrapped = [](double from, double to) { return from + std::remainder(to - from, 1.0); };
    p.x = ex + (wrapped(ex, path_x) - ex) * back, p.y = ey + (wrapped(ey, path_y) - ey) * back;
  } else {
    p.x = path_x, p.y = path_y;
  }
  p.rush = float(std::min(0.9, Clamp01((full - 0.5) / 0.4) * 0.6 + kick_));   // (1 = a strike's)
  // In sparse percussive music the base gesture paints little, so the strikes stand out as lines.
  p.paint = float(1 - 0.85 * l.percussive * Clamp01((0.8 - full) / 0.4));
  return p;
}

}  // namespace motion
