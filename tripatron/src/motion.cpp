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
  static const char* const kNames[kGestures] = {"Orbit", "Figure eight", "Spiral",   "Star",  "Zigzag",
                                                "Roam",  "Lissajous",    "Epicycles", "Pendulum", "Bounce",
                                                "Hops",  "Scribble",     "Stillness"};
  return g >= 0 && g < kGestures ? kNames[g] : "?";
}

const char* Name(Mood m) {
  static const char* const kNames[kMoods] = {"calm", "groove", "build", "peak", "release", "breakdown"};
  return m >= 0 && m < kMoods ? kNames[m] : "?";
}

const char* Name(Rhythm r) {
  static const char* const kNames[kRhythms] = {"held", "quarters", "eighths", "off-beats", "tresillo", "gallop",
                                               "breaths"};
  return r >= 0 && r < kRhythms ? kNames[r] : "?";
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

// ---- Recent ----

void Recent::Use(int key) { keys_[n_++ % 8] = key; }

double Recent::Weight(int key) const {
  for (int i = 0; i < depth_ && i < n_; ++i)
    if (keys_[(n_ - 1 - i) % 8] == key) return 0.08 + 0.92 * i / depth_;   // the last one 0.08, then rising
  return 1.0;
}

int Pick(const double* w, int n, double r) {
  double sum = 0;
  for (int i = 0; i < n; ++i) sum += std::max(0.0, w[i]);
  if (sum <= 0) return -1;
  r *= sum;
  for (int i = 0; i < n; ++i)
    if (w[i] > 0 && (r -= w[i]) < 0) return i;
  for (int i = n - 1; i >= 0; --i)
    if (w[i] > 0) return i;
  return -1;
}

// ---- Conductor ----

Conductor::Conductor(unsigned seed) : rng_(seed * 2246822519u + 3266489917u) {}

double Conductor::Rand() {
  rng_ = rng_ * 1664525u + 1013904223u;
  return (rng_ >> 8) / double(1u << 24);
}

void Conductor::NewSection(const char* why) {
  Cue& c = cue_;
  c.section = true, c.why = why;
  c.section_beats = 0, c.section_pos = 0;
  ++c.sections;
  section_time_ = 0;
  ticks_ = 0;
  // Its length, by mood: calm stretches out, a peak or a build moves on quickly.
  static const int kLens[kMoods][4] = {
      {32, 32, 64, 16},   // calm
      {16, 32, 32, 16},   // groove
      {8, 16, 16, 8},     // build
      {8, 16, 16, 32},    // peak
      {16, 32, 16, 32},   // release
      {8, 16, 16, 8},     // breakdown
  };
  c.section_len = kLens[c.mood][int(Rand() * 4) & 3];
  // Its rhythm: what the paint does in time, by mood (held = as the music asks, no gate).
  static const double kRw[kMoods][kRhythms] = {
      // held quarters eighths off-beats tresillo gallop breaths
      {4, 1, 0, 0, 0.5, 0, 3},      // calm: mostly held, or long breaths
      {2, 2, 2, 1.5, 1.5, 1, 1},    // groove
      {1, 1, 3, 1, 1, 2, 0},        // build: busy, quickening
      {2, 2, 2, 2, 2, 2, 0},        // peak: anything with drive
      {3, 1, 0.5, 1, 1, 0, 2},      // release
      {3, 0.5, 0, 0, 0, 0, 3},      // breakdown: held or breaths
  };
  double w[kRhythms];
  for (int i = 0; i < kRhythms; ++i) w[i] = kRw[c.mood][i] * rhythms_.Weight(i);
  if (c.tempo <= 0) std::fill(w + 1, w + kRhythms, 0.0);   // no clock yet: no rhythm
  const int r = Pick(w, kRhythms, Rand());
  c.rhythm = Rhythm(r < 0 ? 0 : r);
  if (c.rhythm != kHeld) rhythms_.Use(c.rhythm);
}

// The rhythm's gate at the clock's place: 16 sixteenths a bar.
float Conductor::Gate() const {
  const Cue& c = cue_;
  if (c.rhythm == kHeld || c.tempo <= 0) return 1;
  static const unsigned kBits[kRhythms] = {
      0xFFFF,   // held
      0x7777,   // quarters: the first three sixteenths of each beat
      0x5555,   // eighths
      0xCCCC,   // off-beats: the second half of each beat
      0x9249,   // tresillo 3 + 3 + 2 in eighths, twice: hits at 0 3 6 / 8 11 14
      0xDDDD,   // gallop: 1 . 1 1
      0x00FF,   // breaths: two beats on, two off
  };
  const int six = int((c.beat_in_bar + c.phase) * 4) & 15;
  return (kBits[c.rhythm] >> six) & 1 ? 1.f : 0.f;
}

Cue Conductor::Step(const music::Frame& f, const Listen& l, double dt) {
  Cue& c = cue_;
  c.section = false, c.why = nullptr, c.drop = false, c.tick = false, c.downbeat = false;
  time_ += dt;
  section_time_ += dt;
  mood_time_ += dt;

  // Energy over ~8 s and ~2 s; the trend is the difference.
  const double full = f.silent ? 0.0 : l.fullness;
  Ease(slow_, full, dt, 8.0);
  Ease(fast_, full, dt, 2.0);
  c.energy = float(slow_);
  c.trend = float(std::clamp((fast_ - slow_) * 4.0, -1.0, 1.0));

  // Breakdowns from the absolute loudness, weighted to the bass (the normalised bands re-level within seconds):
  // 0.5 s average ~5 dB under the 8 s one for 2 s; a drop = back to the level before on a beat, after >= 4 s.
  const double loud = f.silent ? 0.0 : 0.6 * f.bass_level + 0.4 * f.level;
  Ease(short_e_, loud, dt, 0.5);
  Ease(long_e_, loud, dt, 8.0);
  const bool low = long_e_ > 0.2 && short_e_ < long_e_ - 0.08;
  low_for_ = low ? low_for_ + dt : 0;
  bool new_breakdown = false;
  if (!c.breakdown && low_for_ > 2.0) c.breakdown = new_breakdown = true, before_ = long_e_;
  if (c.breakdown && low_for_ > 4.0) armed_ = true;
  if (c.breakdown && short_e_ > before_ - 0.03 && f.beat) {
    c.breakdown = false;
    c.drop = armed_;
    armed_ = false;
  }

  // The beat clock: the tempo from the onsets' spacing (the median of the last 12, folded into 0.4-0.85 s), the
  // phase pulled toward each onset; between onsets it ticks on by itself (up to 4 s without one).
  if (f.beat) {
    const double gap = time_ - last_onset_;
    if (gap > 0.2 && gap < 2.0) {
      double g = gap;
      while (g < 0.4) g *= 2;
      while (g > 0.85) g /= 2;
      intervals_[n_int_++ % 12] = g;
    }
    last_onset_ = time_;
  }
  const int have = std::min(n_int_, 12);
  if (have >= 4) {
    double v[12];
    std::copy(intervals_, intervals_ + have, v);
    std::nth_element(v, v + have / 2, v + have);
    c.tempo = c.tempo > 0 ? c.tempo + (v[have / 2] - c.tempo) * 0.2 : v[have / 2];
  }
  if (f.silent || time_ - last_onset_ > 4.0) c.tempo = c.tempo > 0 && time_ - last_onset_ < 8.0 ? c.tempo : 0;
  since_tick_ += dt;
  if (c.tempo > 0) {
    c.phase += dt / c.tempo;
    if (f.beat) {   // onsets near a beat pull the phase onto it; one mid-beat is an off-beat: left alone
      const double err = c.phase - std::round(c.phase);
      if (std::fabs(err) < 0.3) c.phase -= err * 0.5;
    }
    if (c.phase >= 1.0 && since_tick_ > c.tempo * 0.5) c.phase -= std::floor(c.phase), c.tick = true;
    c.phase = std::clamp(c.phase, 0.0, 1.5);
  } else {
    c.phase = 0, c.tick = f.beat && since_tick_ > 0.2;
  }
  if (c.tick) {
    since_tick_ = 0;
    c.beat_in_bar = ticks_ & 3;
    c.downbeat = c.beat_in_bar == 0;
    ++ticks_;
    ++c.section_beats;
  }

  // The mood the music asks for, followed once it has asked for 3 s (6 s into the mood; a breakdown at once).
  Mood want;
  if (c.breakdown) want = kBreakdown;
  else if (f.silent || slow_ < 0.28) want = kCalm;
  else if (c.trend > 0.12) want = kBuild;
  else if (c.trend < -0.14) want = slow_ > 0.4 ? kRelease : kCalm;
  else if (slow_ > 0.6) want = kPeak;
  else want = slow_ > 0.42 ? kGroove : kCalm;
  if (c.mood == kBreakdown && !c.breakdown) want = c.drop ? kPeak : want;   // (out of it at once)
  if (want != target_) target_ = want, target_time_ = 0;
  target_time_ += dt;
  bool mood_changed = false;
  if (want != c.mood &&
      (want == kBreakdown || c.mood == kBreakdown || c.drop || (target_time_ > 3.0 && mood_time_ > 6.0))) {
    c.mood = want, mood_time_ = 0, mood_changed = true;
  }

  // Sections: a drop or a breakdown at once; a mood change or the planned length on the next downbeat (or any
  // tick once 4 over); a long time without beats.
  if (c.sections == 0 && !f.silent) NewSection("start");
  else if (c.drop) NewSection("drop");
  else if (new_breakdown) NewSection("breakdown");
  else if (mood_changed) pending_mood_ = true;
  if (!c.section && c.sections > 0) {
    if (pending_mood_ && c.tick && (c.downbeat || mood_time_ > 4.0)) NewSection("mood");
    else if (c.tick && c.section_beats >= c.section_len && (c.downbeat || c.section_beats >= c.section_len + 4))
      NewSection("length");
    else if (section_time_ > std::max(30.0, c.section_len * std::max(c.tempo, 0.5) * 1.5)) NewSection("time");
  }
  if (c.section) pending_mood_ = false;
  c.section_pos = Clamp01(double(c.section_beats) / std::max(1, c.section_len));

  // Intensity: the mood's own level, a build rising and a release falling through the section, the energy.
  static const double kBase[kMoods] = {0.25, 0.5, 0.35, 0.85, 0.65, 0.15};
  double base = kBase[c.mood];
  if (c.mood == kBuild) base += 0.5 * c.section_pos;
  if (c.mood == kRelease) base -= 0.35 * c.section_pos;
  c.intensity = float(Clamp01(0.6 * base + 0.4 * slow_ + (c.drop ? 0.3 : 0.0)));
  c.gate = Gate();
  return c;
}

// ---- Hand ----

Hand::Hand(double aspect, unsigned seed) : aspect_(aspect), rng_(seed * 2654435761u + 12345u) {}

double Hand::Rand() {
  rng_ = rng_ * 1664525u + 1013904223u;
  return (rng_ >> 8) / double(1u << 24);
}

void Hand::Choose(const Cue& c) {
  // weights per gesture and mood
  static const double kW[kMoods][kGestures] = {
      // orbit fig8 spiral star zigzag roam lissa epicyc pend bounce hops scribble still
      {2, 1.5, 2, 0.3, 0, 1, 2, 2, 2, 0.3, 0.5, 0, 1.5},          // calm
      {1, 2, 1, 1.5, 1, 2, 2, 2, 1, 1.5, 1, 0.5, 0.3},            // groove
      {0.5, 1, 2, 1.5, 2, 1, 1, 1.5, 0.5, 1.5, 1.5, 1.5, 0},      // build
      {0, 1.5, 0.3, 2.5, 2.5, 1.5, 1, 1, 0.3, 2, 2.5, 2, 0},      // peak
      {1.5, 1.5, 2, 0.5, 0.3, 1.5, 2, 1.5, 2, 0.5, 0.5, 0, 1},    // release
      {2, 0.5, 2, 0, 0, 0.5, 1, 1, 2, 0, 0.3, 0, 3},              // breakdown
  };
  double w[kGestures];
  for (int i = 0; i < kGestures; ++i) w[i] = kW[c.mood][i] * recent_.Weight(i);
  if (c.drop) w[kStill] = w[kOrbit] = w[kSpiral] = w[kPendulum] = 0, w[kStar] += 2, w[kHop] += 2, w[kBounce] += 1;
  if (c.tempo <= 0) w[kHop] *= 0.3;   // (hops want a clock)
  w[g_] = 0;   // something new
  const int pick = Pick(w, kGestures, Rand());
  g_ = Gesture(pick < 0 ? 0 : pick);
  recent_.Use(g_);
  since_change_ = 0;
  // the gesture's own choices
  static const int kStars[][2] = {{5, 2}, {7, 3}, {8, 3}, {3, 1}, {4, 1}, {7, 2}, {6, 1}};
  const int s = int(Rand() * 7) % 7;
  star_n_ = kStars[s][0], star_m_ = kStars[s][1];
  zig_y_ = 0, zig_dir_ = Rand() < 0.5 ? 1 : -1;
  vertex_ = 0, leg_ = 1;
  static const int kRatios[][2] = {{1, 2}, {2, 3}, {3, 4}, {3, 2}, {5, 4}, {1, 3}, {4, 5}, {2, 5}};
  const int r = int(Rand() * 8) & 7;
  la_ = kRatios[r][0], lb_ = kRatios[r][1];
  static const int kEpi[] = {-3, -4, 5, 6, -2, 4, -5, 7};
  epi_k_ = kEpi[int(Rand() * 8) & 7], epi_d_ = 0.25 + 0.3 * Rand();
  const double a = Rand() * 2 * kPi;
  bvx_ = std::cos(a), bvy_ = std::sin(a);
  for (double& p : sc_) p = Rand() * 100;
  strike_set_ = int(Rand() * 5) % 5;
  if (Rand() < 0.5) turn_ = -turn_;
  // Tempo-locked speed: turns a bar - a quarter in calm, up to two at a peak.
  static const double kCycles[] = {0.25, 0.5, 1.0, 2.0};
  const double up = c.intensity * 3.2 + Rand() * 0.8;
  cycles_ = kCycles[std::clamp(int(up), 0, 3)];
  if (g_ == kStill || g_ == kPendulum) cycles_ = std::min(cycles_, 0.5);
  // A long section changes gesture halfway.
  change_at_ = c.section_len >= 32 ? c.section_len / 2 : 1 << 20;
}

Pose Hand::Step(const music::Frame& f, const Listen& l, const Cue& c, double dt, double cur_x, double cur_y,
                double max_speed) {
  Pose p;
  time_ += dt;
  since_change_ += dt;
  since_flip_ += dt;
  since_strike_ += dt;
  const double full = l.fullness, in = c.intensity;
  if (f.silent) {   // nothing playing: a slow, small drift (the programs paint nothing without fire anyway)
    theta_ += dt * 0.1 * 2 * kPi;
    p.x = ax_ + 0.08 * std::cos(theta_), p.y = ay_ + 0.08 * aspect_ * std::sin(theta_);
    p.paint = 0;
    return p;
  }

  // A new gesture with each section, halfway through a long one, or after 40 s of the same.
  if (c.section || (c.tick && c.section_beats == change_at_) || since_change_ > 40) {
    Choose(c);
    p.gesture = Name(g_);
  }

  // Size from the intensity; a beat kicks it out a little.
  double want = 0.06 + 0.22 * in + 0.06 * f.bass;
  if (c.mood == kBreakdown) want *= 0.6;
  Ease(size_, want, dt, 0.6);
  if (f.beat) kick_ = std::max(kick_, 0.3 * double(f.beat_strength) * (0.4 + in));
  kick_ *= std::exp(-dt / 0.25);
  const double s = size_ * (1 + kick_);
  if (c.downbeat && f.beat_strength > 0.7f && since_flip_ > 6 && g_ != kLissajous && g_ != kEpicycle)
    turn_ = -turn_, since_flip_ = 0;
  // Speed: tempo-locked (cycles a bar) when the clock runs, else from the fullness.
  double rev = c.tempo > 0 ? cycles_ / (4 * c.tempo) : 0.1 + 0.45 * full + 0.25 * f.mid;   // turns a second
  if (max_speed > 0) rev = std::min(rev, max_speed * 1.1 / (2 * kPi * s * 1.25));
  theta_ += turn_ * rev * 2 * kPi * dt;

  // The drifting centre (roam: across the whole screen; stillness and hops: hardly).
  const double roam = g_ == kRoam ? 0.3 : g_ == kStill ? 0.02 : 0.05 + 0.1 * in;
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
    case kLissajous: {   // its phase drifts: the figure turns over through its shapes
      lphase_ += dt * (0.08 + 0.2 * in);
      const double t = theta_ / std::max(la_, lb_);
      ox = 1.4 * s * std::sin(la_ * t + lphase_), oy = 0.9 * s * std::sin(lb_ * t);
      break;
    }
    case kEpicycle: {   // a circle carried on a circle: spirograph loops
      const double t = theta_ * 0.5;
      ox = s * (1.0 * std::cos(t) + epi_d_ * std::cos(epi_k_ * t)) * 1.2;
      oy = s * (1.0 * std::sin(t) + epi_d_ * std::sin(epi_k_ * t)) * 0.8;
      break;
    }
    case kPendulum: {   // a swing across, slowing at its ends, the pivot sinking and rising slowly
      const double a = 1.1 * std::sin(theta_);
      ox = 1.6 * s * std::sin(a), oy = s * (0.9 * (1 - std::cos(a)) - 0.4 + 0.3 * std::sin(theta_ * 0.17));
      break;
    }
    case kBounce: {   // a ball in a box: straight runs, off the walls; a strong beat throws it a new way
      const double v = std::max(0.3, rev * 2 * kPi * 1.3);
      if (f.beat && f.beat_strength > 0.75f) {
        const double a = Rand() * 2 * kPi;
        bvx_ = std::cos(a), bvy_ = std::sin(a);
      }
      bx_ += bvx_ * v * dt, by_ += bvy_ * v * dt;
      if (bx_ > 1.5) bx_ = 3.0 - bx_, bvx_ = -std::fabs(bvx_);
      if (bx_ < -1.5) bx_ = -3.0 - bx_, bvx_ = std::fabs(bvx_);
      if (by_ > 1.0) by_ = 2.0 - by_, bvy_ = -std::fabs(bvy_);
      if (by_ < -1.0) by_ = -2.0 - by_, bvy_ = std::fabs(bvy_);
      ox = s * bx_, oy = s * 0.8 * by_;
      break;
    }
    case kScribble: {   // quick, nervous: three wobbles at unrelated speeds
      const double k = 2 * kPi * (0.6 + 1.4 * in);
      sc_[0] += dt * k * 1.0, sc_[1] += dt * k * 1.618, sc_[2] += dt * k * 2.414;
      ox = s * (0.9 * std::sin(sc_[0]) + 0.5 * std::sin(sc_[2] * 1.3));
      oy = s * 0.8 * (0.9 * std::cos(sc_[1]) + 0.4 * std::sin(sc_[2]));
      break;
    }
    case kStill: {   // the light rests, breathing a little: the patterns pulse where they are
      ox = 0.2 * s * std::cos(theta_), oy = 0.15 * s * std::sin(theta_ * 1.5);
      break;
    }
    case kStar:
    case kZigzag:
    case kHop: {
      // straight legs between vertices: the next one on a beat (once most of the way), or when the last leg is
      // done and no beat came for a while; hops: a new place each tick, a snap there
      const double leg_time = g_ == kHop ? 0.12 : 0.35 - 0.2 * full;
      leg_ += dt / leg_time;   // past 1: resting on the vertex
      const bool beat = g_ == kHop ? c.tick : f.beat;
      const bool next = (beat && leg_ > 0.6) || leg_ > (g_ == kHop ? 8.0 : 2.5);
      if (next || since_change_ == 0) {
        from_x_ = to_x_, from_y_ = to_y_;
        if (g_ == kStar) {
          vertex_ = (vertex_ + 1) % star_n_;
          const double a = 2 * kPi * vertex_ * star_m_ / star_n_ - kPi / 2 + theta_ * 0.05;
          to_x_ = 1.5 * std::cos(a), to_y_ = 1.0 * std::sin(a);
        } else if (g_ == kZigzag) {
          vertex_ ^= 1;
          zig_y_ += 0.35 * zig_dir_;
          if (std::fabs(zig_y_) > 1.0) zig_dir_ = -zig_dir_, zig_y_ = std::clamp(zig_y_, -1.0, 1.0);
          to_x_ = vertex_ ? 1.7 : -1.7, to_y_ = zig_y_;
        } else {   // somewhere else, not too near
          do to_x_ = (Rand() * 2 - 1) * 1.8, to_y_ = (Rand() * 2 - 1) * 1.1;
          while (std::hypot(to_x_ - from_x_, to_y_ - from_y_) < 0.8);
          p.hop = since_change_ > 0;
        }
        if (since_change_ == 0) from_x_ = to_x_, from_y_ = to_y_;
        leg_ = 0;
      }
      const double t = std::min(1.0, leg_), e = 1 - (1 - t) * (1 - t);   // ease out: a snap, then settle
      ox = s * (from_x_ + (to_x_ - from_x_) * e), oy = s * 0.8 * (from_y_ + (to_y_ - from_y_) * e);
      if (g_ == kHop) ox += 0.15 * s * std::cos(theta_ * 3), oy += 0.12 * s * std::sin(theta_ * 3);   // a tremble
      break;
    }
    default: break;
  }
  const double path_x = cx + ox, path_y = cy + oy * aspect_;

  // Strikes: a punchy beat (or the drop) draws a straight line from where the cursor is.
  // Two kinds: an isolated hit (any time, 0.18 s apart: sparse percussive music becomes a play of lines) and an
  // accent (1.2-2 s apart, so the gestures show between them; more readily at a peak, never while calm).
  const double accent_gap = c.mood == kPeak ? 0.9 : c.mood == kBuild ? 1.4 : 1.2 + 0.8 * full;
  const bool isolated = l.isolation > 0.4f && l.punch > 0.5 - 0.15 * l.percussive && since_strike_ > 0.18 &&
                        g_ != kStill;
  const bool accented = f.beat && l.accent && f.beat_strength > 0.7f && since_strike_ > accent_gap &&
                        c.mood != kCalm && c.mood != kBreakdown && g_ != kHop;
  if (c.drop || isolated || accented) {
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
    const double punch = c.drop ? 1.0 : std::max(double(l.punch), isolated ? 0.0 : 0.5 * f.beat_strength);
    s_len_ = std::min(0.5, 0.1 + 0.25 * punch + 0.15 * in);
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
    p.rush = 1, p.paint = 1, p.gate = 1;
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
  p.rush = float(std::min(0.9, Clamp01((in - 0.5) / 0.4) * 0.6 + kick_));   // (1 = a strike's)
  // In sparse percussive music the base gesture paints little, so the strikes stand out as lines; stillness
  // paints on the beats only (the performers' beat holds).
  p.paint = float(1 - 0.85 * l.percussive * Clamp01((0.8 - full) / 0.4));
  if (g_ == kStill) p.paint *= 0.3f;
  p.gate = c.gate;
  return p;
}

}  // namespace motion
