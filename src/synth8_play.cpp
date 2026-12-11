// synth8_play.cpp - see synth8_play.h.
#include "synth8_play.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <random>

#include "../third_party/vice-libretro/libretro-common/include/libretro.h"
#include "menu.h"

namespace play {
namespace {

std::vector<std::string> Numbered(const char* prefix, int from, int n) {
  std::vector<std::string> v;
  for (int i = 0; i < n; ++i) v.push_back(std::string(prefix) + std::to_string(from + i));
  return v;
}

Instrument MakePsychedelia() {
  Instrument p;
  // Running, not still loading: BASIC out of direct mode (MSGFLG $9D: $80 while typing LOAD / RUN; the BASIC stub's
  // SYS leaves it 0) and the keyboard buffer empty (NDX $C6: autostart types RUN into it).
  p.ready_addr[0] = 0x9D, p.ready_value[0] = 0x00;
  p.ready_addr[1] = 0xC6, p.ready_value[1] = 0x00;
  // the top row (vice-libretro's positional map): left arrow, 1-0, +, -, pound, CLR/HOME, INST/DEL
  p.presets = {RETROK_BACKQUOTE, RETROK_1, RETROK_2, RETROK_3, RETROK_4, RETROK_5, RETROK_6, RETROK_7, RETROK_8,
               RETROK_9, RETROK_0, RETROK_MINUS, RETROK_EQUALS, RETROK_INSERT, RETROK_HOME, RETROK_BACKSPACE};
  // psychedelia.asm: currentSymmetrySetting $15 (S: INC, wraps at 5; prints the name on the bottom line)
  p.symmetry = {"Symmetry", 0x15, 5, RETROK_s,
                {"No symmetry", "Y-axis symmetry", "X-Y symmetry", "X-axis symmetry", "Quad symmetry"}, true};
  // currentPatternElement $0F (Space: INC, AND #$0F; 0-7 built in, 8-15 the user's)
  std::vector<std::string> pats = Numbered("Pattern ", 1, 8);
  for (auto& s : Numbered("User pattern ", 1, 8)) pats.push_back(s);
  p.shape = {"Pattern", 0x0F, 16, RETROK_SPACE, pats};
  // pixelShapeIndex $1D48 (up arrow = Delete in vice-libretro's map: INC, AND #$0F, rewrites the screen)
  p.look = {"Pixel shape", 0x1D48, 16, RETROK_DELETE, Numbered("Pixel shape ", 1, 16)};
  p.style_key = RETROK_l;
  p.style_addr = 0x0E51;   // lineModeActivated
  p.style_mask = 0xFF;
  p.style_on = "Line mode on";
  p.style_off = "Line mode off";
  p.bursts = {RETROK_F1, RETROK_F3, RETROK_F5, RETROK_F7};   // the burst generators (Jeff's own)
  // presetValueArray $0E3E: pulseSpeed $0E42 (1 = a solid stream), baseLevel $0E47 (levels a pattern grows, 1-7)
  // presetValueArray $0E3E: smoothingDelay $0E3F (frames between a point's growth steps; 0 would wrap to 256),
  // cursorSpeed $0E40 (interrupts between joystick reads: 1 = fastest), pulseSpeed $0E42 (1 = a solid stream),
  // baseLevel $0E47 (the levels a pattern grows, 1-7). All read for every new point.
  enum { kSmooth, kCursor, kPulse, kSize };
  p.lives = {{"Smoothing", 0x0E3F, 1, 64}, {"Cursor", 0x0E40, 1, 8}, {"Pulse", 0x0E42, 1, 16}, {"Size", 0x0E47, 1, 7}};
  p.push[kRight] = {"Pulse", {{kPulse, 16}}};
  p.push[kLeft] = {"Slow-mo", {{kSmooth, 48}}};
  p.push[kUp] = {"Rush", {{kCursor, 1}, {kSmooth, 1}}};
  p.push[kDown] = {"Shrink", {{kSize, 1}}};
  // cursorXPosition / cursorYPosition (character cells, 40 x 24; found in the PRG: the joystick handler's
  // INC INC DEC; both start at 10, before presetValueArray)
  p.cursor_x = 0x0E39, p.cursor_y = 0x0E3A, p.cols = 40, p.rows = 24;
  p.vigour = {"Vigour", {{kCursor, 1}}};
  return p;
}

Instrument MakeColourspace() {
  Instrument c;
  // colourspace.asm presetKeys: Esc 1-0 < > Backspace - = ; Caps = the next of 5 banks
  c.presets = {RETROK_ESCAPE, RETROK_1, RETROK_2, RETROK_3, RETROK_4, RETROK_5, RETROK_6, RETROK_7, RETROK_8,
               RETROK_9, RETROK_0, RETROK_LESS, RETROK_GREATER, RETROK_BACKSPACE, RETROK_MINUS, RETROK_EQUALS};
  c.bank_key = RETROK_CAPSLOCK;
  c.banks = 5;
  // currentSymmetry $ED (S: +1, wraps at 5; the status line names it)
  c.symmetry = {"Symmetry", 0xED, 5, RETROK_s,
                {"No symmetry", "Y-axis symmetry", "X-Y symmetry", "X-axis symmetry", "Quad symmetry"}, true};
  // currentPatternIndex $EA (Space: INC, wraps at 24: 8 lightforms + 16 of the user's; the status line names it)
  std::vector<std::string> forms = {"The Twist", "The Smooth Crossflow", "The Dentures", "Deltoids",
                                    "Pulsar Crosses", "Slothful Multicross", "Cross-and-a-bit", "Star2-small and fast"};
  for (auto& f : Numbered("User lightform ", 1, 16)) forms.push_back(f);
  c.shape = {"Lightform", 0xEA, 24, RETROK_SPACE, forms, true};
  // screenMode $4B08 (M: +1, wraps at 7; the status line names it)
  c.look = {"Screen mode", 0x4B08, 7, RETROK_m,
            {"Variable resolution", "Hires + hard reflect", "Curved colourspace 1", "Curved colourspace 2",
             "Curve + hard reflect", "Hoopy 4x curvyreflex", "Zarjaz interlace res"}, true};
  c.style_key = RETROK_e;
  c.style_addr = 0x2CAF;   // explosionMode, bit 7
  c.style_mask = 0x80;
  c.style_on = c.style_off = nullptr;   // the status line says it
  // Stroboscopics ("?", and presets that bring them): disarmed in the program, our safe pulse instead
  // (PatchStrobe below); B and the music's drops ask for the pulse directly, no key.
  c.safe_strobe = true;
  // pulseSpeed $F3 (0 = a solid stream, 1-15 pulsed; pulseSpeed2 $F4 counts down)
  // pulseSpeed $F3 (0 = a solid stream, 1-15 pulsed; pulseSpeed2 $F4 counts down)
  // bufferLength $F7 (1-64: the trail; B: +1 and PropagateNewBufferLength), and in Variable Resolution (screen mode
  // 0) numberOfLinesToDraw $C2 (2-17: pixel height; Z / shift-Z)
  // (the stick's floor is 8, not the program's 1: a trail of 1-3 shows next to nothing and looks stuck; the B key
  // still goes all the way; the key wraps 64 -> 1, so "8" is reached through 7 + B as any other value)
  // smoothingDelay $F5 (frames between a point's paint steps), speedBoostAdjust $E8 (1-15: cursor steps a frame;
  // X wraps 16 -> 1).
  enum { kPulse, kTrail, kHeight, kSmooth, kBoost };
  c.lives = {{"Pulse", 0xF3, 0, 15, 0, 0xF4},
             {"Trail", 0xF7, 1, 64, RETROK_b},
             {"Pixels", 0xC2, 2, 17, 0, 0, 0x4B08, 0},   // only in Variable Resolution (screen mode 0)
             {"Smoothing", 0xF5, 1, 64},
             {"Boost", 0xE8, 1, 15}};
  c.push[kRight] = {"Pulse", {{kPulse, 15}}};
  c.push[kLeft] = {"Slow-mo", {{kSmooth, 48}}};
  c.push[kUp] = {"Rush", {{kBoost, 15}, {kSmooth, 1}}};
  c.push[kDown] = {"Shrink", {{kTrail, 8}, {kHeight, 2}}};   // (the trail stops at 8: shorter shows next to nothing)
  c.key_register = 0x02FC;     // CH (constants.asm inputCharacter): the OS puts a key here, the program takes it
  c.key_none = 0xFF;
  c.demo_off_key = RETROK_a;   // it boots into its Auto Demo; A ends it ("TERMINATED")
  c.demo_off_frame = 150;
  // pixelXPosition $DB (0-79), pixelYPosition $DC (0 .. bottomMostYPos $D1 - 1: per screen mode)
  c.cursor_x = 0xDB, c.cursor_y = 0xDC, c.cols = 80, c.rows_addr = 0xD1;
  // No vigour push: its cursor already runs at its fastest (cursorSpeed 1 in the presets), and Boost repeats the
  // whole paint step per cursor step (up to 15 a frame) - pushed by the music it filled the 64-step trail with
  // the same spot: static columns for a whole song (2026-11-23).
  return c;
}

// Keys the program presses itself, one after another: each held 4 frames, 2 frames apart; an item may first
// write a byte (the "value - 1, then the key" way of setting a stepped value).
struct Tap {
  std::vector<unsigned> keys;
  int frames = -1;     // frames held (-1 = the program's key_hold)
  int write_addr = -1;
  uint8_t write_value = 0;
  bool live = false;   // a live setting's (coalesced: one at a time)
  int verify_addr = -1;   // after the program took the key: this byte must be verify_value, else it is put right
  uint8_t verify_value = 0;
  int waited = 0;      // frames waited for the program to take the key (after letting go)
  int held = 0;        // frames held so far
  bool preset = false; // a preset key (it brings its own live values: the live settings wait for it)
};
std::deque<Tap> g_taps;
int g_gap = 0;

void Add(Tap t) { g_taps.push_back(std::move(t)); }
void AddKey(unsigned k) { Add(Tap{{k}}); }
bool LiveTapPending() {
  return std::any_of(g_taps.begin(), g_taps.end(), [](const Tap& t) { return t.live; });
}

// The program reads one key at a time, when its main loop gets round to it (Colourspace: slowly in the busy screen
// modes): a key sent before it took the last one overwrote it (seen 2026-11-21: a lost B left the trail length
// at 0 - nothing drawn any more). So: hold the key, then wait until the program has taken it (key_taken: the
// machine's key register back to "none"; else a fixed 6 frames), then check the value it was meant to set.
// Without a key register (Psychedelia: it reads the key the C64 holds, $C5, and repeats it after 16 of its
// interrupts - a 4-frame hold could count twice): hold 2 frames, then wait 6 before checking.
int g_key_addr = -1;
uint8_t g_key_none = 0;
int g_key_hold = 4;
bool g_ready = false;   // Ready()

// ---- The safe strobe (photosensitivity, 2026-11-28) ----
// Colourspace's stroboscopics (colourspace.asm UpdateStrobo) save the 8 colour registers (PCOLR0..COLOR3 shadows,
// $02C0-$02C7), zero them - the whole screen black - for `rate` frames, restore them for 2: at rates 1-7 that is
// 16.7-5.6 full-screen flashes a second, all inside the band that can trigger photosensitive seizures (an
// extended sequence of strobing white light is very uncomfortable to watch). Presets bring it on by themselves (preset 6,
// some in the later banks), and the music's random presets kept it on for a whole phrase.
// Disarmed in RAM once the program is there, found by its bytes:
//   CheckStrobesAndColorFlow:  LDA flag / BEQ +3 / JMP UpdateStrobo   (AD lo hi F0 03 4C xx yy)
//     -> the JMP becomes NOPs: the colour flow (ooze) runs as with strobe off, nothing blanks the screen;
//   UpdateStrobo (checked):    LDA flag / BNE / RTS                    (AD lo hi D0 01 60)
//   RestoreStrobo:             LDX #8 / LDA table,X / STA $02BF,X ...  (A2 08 BD tl th 9D BF 02 CA D0 F7 60)
//     -> RTS: "?" off no longer copies the long-stale saved colours back.
// The flag (stroboscopicsEnabled) still goes on and off as before ("?", presets): it is the wish for our pulse.
int g_strobe_flag = -1;          // the flag's address once disarmed
int g_strobe_check = -1, g_strobe_restore = -1;   // the patched places (checked every frame: put back if reloaded)

bool PatchStrobe(uint8_t* ram) {
  if (g_strobe_flag >= 0) {
    if (ram[g_strobe_check + 5] == 0xEA && ram[g_strobe_restore] == 0x60) return true;
    std::fprintf(stderr, "play: the strobe code came back (reloaded?): disarming again\n");
    g_strobe_flag = -1;
  }
  int check = -1, restore = -1;
  for (int a = 0x1000; a + 8 < 0xC000; ++a) {
    if (ram[a] == 0xAD && ram[a + 3] == 0xF0 && ram[a + 4] == 0x03 && ram[a + 5] == 0x4C) {
      const int flag = ram[a + 1] | ram[a + 2] << 8, upd = ram[a + 6] | ram[a + 7] << 8;
      if (upd + 6 < 0x10000 && ram[upd] == 0xAD && (ram[upd + 1] | ram[upd + 2] << 8) == flag &&
          ram[upd + 3] == 0xD0 && ram[upd + 4] == 0x01 && ram[upd + 5] == 0x60)
        check = a;
    }
    if (ram[a] == 0xA2 && ram[a + 1] == 0x08 && ram[a + 2] == 0xBD && ram[a + 5] == 0x9D && ram[a + 6] == 0xBF &&
        ram[a + 7] == 0x02 && ram[a + 8] == 0xCA)
      restore = a;
  }
  if (check < 0 || restore < 0) return false;
  const int flag = ram[check + 1] | ram[check + 2] << 8;
  const int table = ram[restore + 3] | ram[restore + 4] << 8;   // f4D2A (LDA f4D2A,X with X 8..1)
  // Caught in a blackout (the flag on, its counter - the next byte - counting down from the rate): the colours back.
  const uint8_t counter = ram[(flag + 1) & 0xFFFF];
  if (ram[flag] && counter != 0x00 && counter != 0xFF)
    for (int x = 1; x <= 8; ++x) ram[0x02BF + x] = ram[(table + x) & 0xFFFF];
  ram[check + 5] = ram[check + 6] = ram[check + 7] = 0xEA;   // NOP NOP NOP
  ram[restore] = 0x60;                                       // RTS
  g_strobe_flag = flag;
  g_strobe_check = check;
  g_strobe_restore = restore;
  std::fprintf(stderr, "play: stroboscopics disarmed (check $%04X, restore $%04X, flag $%04X%s)\n", check, restore,
               flag, ram[flag] ? ", was on" : "");
  return true;
}

// The pulse that stands in for the strobe: while wanted, the picture dims to kLow and flashes back to full on the
// beat (or every kEvery s without one), the flashes never closer than kMinGap s (2.2 a second at most: under the general flash
// limit of WCAG 2.3.1 / Ofcom's guidance); each flash rises over kRise s and decays with kDecay s. The dimming
// itself eases in and out over kEase s (no hard step when the strobe is switched on or off).
constexpr double kLow = 0.45, kMinGap = 0.45, kEvery = 0.5, kRise = 0.05, kDecay = 0.12, kEase = 0.3;
// Its clock is the machine's frames (SetFrameRate), not the PC's: one step per emulated frame, as the viewer sees
// them (and tests that run faster than real time measure the same pulse).
struct {
  bool held = false;           // the player's B (one-shot) held
  double music_left = 0;       // a drop: seconds of pulse left
  double depth = 0;            // 0 .. 1: how far the dimming is in
  double since = 1e9;          // seconds since the last flash
} g_pulse;
double g_frame_dt = 1.0 / 50;  // SetFrameRate

float SafeStrobeLight(bool wanted, bool beat) {
  const double dt = g_frame_dt;
  g_pulse.depth = std::clamp(g_pulse.depth + (wanted ? dt : -dt) / kEase, 0.0, 1.0);
  g_pulse.since += dt;
  if (wanted && g_pulse.since >= kMinGap && (beat || g_pulse.since >= kEvery)) g_pulse.since = 0;
  if (g_pulse.depth <= 0) return 1.f;
  const double s = g_pulse.since;
  const double env = s < kRise ? s / kRise : std::exp(-(s - kRise) / kDecay);
  return float(1 - g_pulse.depth * (1 - kLow) * (1 - env));
}

std::vector<unsigned> RunTaps(uint8_t* ram) {
  static const char* taplog = std::getenv("SYNTH8_TAPLOG");   // tests: "<hex address>" - log its changes + taps
  if (taplog && ram) {
    static int last = -1, n = 0;
    const int a = int(std::strtol(taplog, nullptr, 16)), v = ram[a];
    ++n;
    if (v != last)
      std::fprintf(stderr, "taplog %d: $%04X = %d (queue %zu, front key %u, %s, frames %d, waited %d, CH %02X)\n", n,
                   a, v, g_taps.size(), g_taps.empty() || g_taps.front().keys.empty() ? 0 : g_taps.front().keys[0],
                   g_gap ? "gap" : "tap", g_taps.empty() ? -1 : g_taps.front().frames,
                   g_taps.empty() ? -1 : g_taps.front().waited, g_key_addr >= 0 ? ram[g_key_addr] : 0);
    last = v;
  }
  if (g_gap > 0) { --g_gap; return {}; }
  if (g_taps.empty()) return {};
  Tap& t = g_taps.front();
  if (t.write_addr >= 0 && ram) {
    ram[t.write_addr] = t.write_value;
    t.write_addr = -1;
  }
  // A key that sets a value is held until the program has acted on it (the value is there), then let go at once:
  // one press exactly - never lost, never repeated (Psychedelia repeats a key held past its own delay). Others are
  // held key_hold frames.
  const bool checked = t.verify_addr >= 0 && ram && !t.keys.empty();
  if (t.frames < 0) t.frames = checked ? 25 : g_key_hold;
  if (checked && t.held > 0 && ram[t.verify_addr] == t.verify_value) t.frames = 0;   // acted on: let go
  if (t.frames > 0) {
    --t.frames;
    ++t.held;
    return t.keys;
  }
  // released: wait for the program to take it (up to 1 s; without a key register 6 frames), then check
  const bool taken = g_key_addr >= 0 ? (!ram || ram[g_key_addr] == g_key_none || t.keys.empty())
                                     : (t.keys.empty() || t.waited >= 6);
  if (!taken && ++t.waited < 50) return {};
  if (t.verify_addr >= 0 && ram && ram[t.verify_addr] != t.verify_value) {
    std::fprintf(stderr, "play: a key was lost; $%04X put right (%d -> %d)\n", t.verify_addr, ram[t.verify_addr],
                 t.verify_value);
    ram[t.verify_addr] = t.verify_value;
  }
  g_taps.pop_front();
  // (a preset key's handler goes on loading the preset after the program took the key: the next item's write must
  // not land before it is done - it overwrote a trail-length write once; 8 frames after a preset, else 3)
  g_gap = t.preset ? 8 : 3;
  return {};
}

// A stepped value to `target` the program's way.
void SetStepper(const Stepper& s, int target, uint64_t now) {
  target = ((target % s.count) + s.count) % s.count;
  Tap t{{s.key}, -1, s.addr, uint8_t((target + s.count - 1) % s.count)};
  t.verify_addr = s.addr;   // (a lost key leaves the value one short: put right)
  t.verify_value = uint8_t(target);
  Add(t);
  if (!s.program_shows)
    menu::Toast(s.names.empty() ? std::string(s.what) + " " + std::to_string(target + 1)
                                : s.names[size_t(target)], now);
}
// The value now - or, while steps of it are still queued, the last one queued (quick presses add up).
int Current(const Stepper& s, const uint8_t* ram) {
  for (auto it = g_taps.rbegin(); it != g_taps.rend(); ++it)
    if (it->verify_addr == s.addr && !it->live) return it->verify_value;
  return ram ? ram[s.addr] % s.count : 0;
}

// The live settings' state: the preset's own value (base: neutral) while the stick rests, ours while it is pushed.
struct LiveState {
  bool active = false;
  int base = 0, written = -1;
};
std::vector<LiveState> g_lives;

void ResetLives() {   // the values in RAM now are neutral (a preset loaded them, or L3 kept them)
  for (LiveState& l : g_lives) l = LiveState{};
}

// (clamped: a value outside the setting's range is never taken as the preset's own)
int Read(const Live& l, const uint8_t* ram) { return std::clamp(int(ram[l.addr]), l.lo, l.hi); }
// False when a key-set value has to wait for the one before it (try again next frame).
bool Write(const Live& l, uint8_t* ram, int v) {
  if (l.key) {   // through the program's key: one at a time
    if (LiveTapPending()) return false;
    // the key adds one (and wraps hi -> lo): written as v - 1, or hi for lo, so no step ever holds a value the
    // program can't work with (a 0 trail length drew nothing at all)
    Tap t{{l.key}, -1, l.addr, uint8_t(v > l.lo ? v - 1 : l.hi), true};
    t.verify_addr = l.addr;
    t.verify_value = uint8_t(v);
    Add(t);
  } else {
    ram[l.addr] = uint8_t(v);
    if (l.counter && ram[l.counter] > v) ram[l.counter] = uint8_t(std::max(v, 1));
  }
  return true;
}

// The four pushes at strengths m[dir] (0..1). Each live setting: neutral + the sum of every push's pull toward its
// target (a push never extends a setting the preset already has past its target). Returns the shown text.
// vigour: the music's own push (Instrument::vigour), 0..1.
std::string RunPushes(const Instrument& ins, uint8_t* ram, const float m[kDirs], float vigour = 0) {
  g_lives.resize(ins.lives.size());
  const bool any = m[0] > 0 || m[1] > 0 || m[2] > 0 || m[3] > 0 || vigour > 0;
  const Push* pushes[kDirs + 1] = {&ins.push[0], &ins.push[1], &ins.push[2], &ins.push[3], &ins.vigour};
  const float strengths[kDirs + 1] = {m[0], m[1], m[2], m[3], vigour};
  std::string shown;
  for (size_t i = 0; i < ins.lives.size(); ++i) {
    const Live& l = ins.lives[i];
    LiveState& st = g_lives[i];
    if (l.when_addr >= 0 && ram[l.when_addr] != l.when_value) continue;   // not in this mode
    if (!any) {
      if (st.active) {   // let go: back to neutral
        if (Write(l, ram, st.base)) st = LiveState{};
      } else {
        st.base = Read(l, ram);
      }
      continue;
    }
    if (!st.active) {
      st.base = Read(l, ram);
      st.active = true;
    }
    float want = float(st.base);
    for (int d = 0; d <= kDirs; ++d)
      for (const Push::Move& mv : pushes[d]->moves)
        if (mv.live == int(i) && strengths[d] > 0) {
          // only outward: toward the target from neutral (a preset already past it stays put)
          // (outward = toward the end of the range the target sits at)
          const int toward = std::clamp(mv.toward, l.lo, l.hi);
          const bool up = toward * 2 > l.lo + l.hi;
          if (up ? toward > st.base : toward < st.base) want += strengths[d] * float(toward - st.base);
        }
    const int v = std::clamp(int(std::lround(want)), l.lo, l.hi);
    if (v != st.written && Write(l, ram, v)) st.written = v;
  }
  for (int d = 0; d < kDirs; ++d)
    if (m[d] > 0.15f && ins.push[d].name)
      shown += (shown.empty() ? "" : " + ") + std::string(ins.push[d].name) + " " +
               std::to_string(int(std::lround(m[d] * 100))) + "%";
  return shown;
}

std::mt19937 g_rng{std::random_device{}()};
int g_preset = 0, g_bank = 0, g_burst = 0;
bool g_fire_lock = false;
bool g_push_toasts = true;   // off while the readouts show the pushes
std::string g_status;

}  // namespace

const Instrument& Psychedelia() {
  static const Instrument p = MakePsychedelia();
  return p;
}
const Instrument& Colourspace() {
  static const Instrument c = MakeColourspace();
  return c;
}

std::string Status() { return g_status; }
bool Ready() { return g_ready; }

performer::Cursor ReadCursor(const Instrument& ins, const uint8_t* ram) {
  performer::Cursor c;
  if (!ram || !g_ready || ins.cursor_x < 0) return c;
  const int rows = ins.rows_addr >= 0 ? ram[ins.rows_addr] : ins.rows;
  if (rows <= 1 || ins.cols <= 1 || ram[ins.cursor_x] >= ins.cols || ram[ins.cursor_y] >= rows) return c;
  c.known = true;
  c.x = (ram[ins.cursor_x] + 0.5) / ins.cols;
  c.y = (ram[ins.cursor_y] + 0.5) / rows;
  return c;
}
void SetPushToasts(bool on) { g_push_toasts = on; }

namespace {
float g_view_m[kDirs] = {};
int g_view_source = 0;          // View::source
double g_music_resume = 0;      // seconds until the music may push again
}  // namespace

View GetView(const Instrument& ins, const uint8_t* ram) {
  View v;
  for (int d = 0; d < kDirs; ++d) {
    v.m[d] = g_view_m[d];
    v.push_names[d] = ins.push[d].name;
  }
  v.source = g_view_source;
  v.music_resume = g_music_resume;
  v.fire_lock = g_fire_lock;
  v.queued = int(g_taps.size());
  if (!ram) return v;
  g_lives.resize(ins.lives.size());
  for (size_t i = 0; i < ins.lives.size(); ++i) {
    const Live& l = ins.lives[i];
    LiveView lv;
    lv.name = l.what;
    lv.lo = l.lo;
    lv.hi = l.hi;
    lv.value = ram[l.addr];
    lv.neutral = g_lives[i].active ? g_lives[i].base : lv.value;
    lv.in_mode = l.when_addr < 0 || ram[l.when_addr] == l.when_value;
    v.lives.push_back(lv);
  }
  auto name = [&](const Stepper& st) {
    const int c = ram[st.addr] % st.count;
    return st.names.empty() ? std::string(st.what) + " " + std::to_string(c + 1) : st.names[size_t(c)];
  };
  v.preset = g_status.empty() ? "As loaded" : g_status;
  v.symmetry = name(ins.symmetry);
  v.shape = name(ins.shape);
  v.look = name(ins.look);
  const bool on = ram[ins.style_addr] & ins.style_mask;
  v.style = ins.style_on ? (on ? ins.style_on : ins.style_off) : (on ? "Explosion mode on" : "Normal pattern mode");
  return v;
}

bool StrobeDisarmed() { return g_strobe_flag >= 0; }
void SetFrameRate(double fps) { g_frame_dt = fps > 1 ? 1.0 / fps : 1.0 / 50; }

Frame Step(const Instrument& ins, uint8_t* ram, const PadIn& pad, const performer::Out& music, bool music_on,
           bool beat, int frame, uint64_t now) {
  Frame out;
  // The safe strobe, from the first frame (the program's own demo can bring the strobe on too). SYNTH8_RAW_STROBE=1:
  // the program's own, untouched (tests only: tools/flash_check.py measures the before).
  static const bool raw_strobe = std::getenv("SYNTH8_RAW_STROBE") != nullptr;
  if (ins.safe_strobe && !raw_strobe) {
    const bool flag_on = ram && PatchStrobe(ram) && ram[g_strobe_flag] != 0;
    g_pulse.music_left = std::max(0.0, g_pulse.music_left - g_frame_dt);
    out.light = SafeStrobeLight(flag_on || g_pulse.held || g_pulse.music_left > 0, beat);
  }
  g_key_addr = ins.key_register;
  g_key_none = ins.key_none;
  g_key_hold = ins.key_register >= 0 ? 4 : 3;
  bool booting = frame < ins.ready_frame;
  for (int k = 0; k < 2 && !booting && ram; ++k)
    if (ins.ready_addr[k] >= 0 && ram[ins.ready_addr[k]] != ins.ready_value[k]) booting = true;
  if (booting && g_ready) booting = false;   // (once running, it stays so: the bytes may change later)
  g_ready = !booting;
  if (booting) {   // still booting / loading: the player's joystick only
    out.joy = pad.joy;
    return out;
  }
  // Safety net: a live setting the program can't work with (outside its range) is put back in range.
  if (ram)
    for (const Live* l = ins.lives.data(); l != ins.lives.data() + ins.lives.size(); ++l)
      if (l->addr && l->when_addr < 0 && (ram[l->addr] < l->lo || ram[l->addr] > l->hi) && g_taps.empty() &&
          frame > std::max(ins.demo_off_frame, 200)) {   // (not while the machine boots: RAM is still empty)
        std::fprintf(stderr, "play: %s was %d, out of range: set to %d\n", l->what, ram[l->addr], l->hi);
        ram[l->addr] = uint8_t(l->hi);
      }
  const int presets = int(ins.presets.size());
  auto choose_preset = [&](int i) {
    g_preset = ((i % presets) + presets) % presets;
    Tap t{{ins.presets[size_t(g_preset)]}};
    t.preset = true;
    Add(t);
    ResetLives();   // the preset brings its own values: the new neutral
    g_status = ins.banks > 1 ? "Preset " + std::to_string(g_bank + 1) + "-" + std::to_string(g_preset + 1)
                             : "Preset " + std::to_string(g_preset + 1);
    if (!ins.bank_key) menu::Toast(g_status, now);   // (Colourspace prints "RUNNING PRESET # n" itself)
  };
  auto random_preset = [&]() {
    int n;
    do n = int(g_rng() % uint32_t(presets));
    while (n == g_preset && presets > 1);
    choose_preset(n);
  };

  // The program's own demo ends when the music starts playing it, or at the player's first touch of the pad.
  static bool demo_over = false;
  const bool touched = pad.joy || pad.fire_lock_toggle || std::fabs(pad.rx) > 0.15f || std::fabs(pad.ry) > 0.15f ||
                       pad.preset_step || pad.symmetry_step || pad.shape_step || pad.bank || pad.random ||
                       pad.style || pad.look || pad.one_shot_down;
  if (ins.demo_off_key && !demo_over && frame >= ins.demo_off_frame && (music_on || touched)) {
    demo_over = true;
    AddKey(ins.demo_off_key);
  }

  // The player.
  if (pad.fire_lock_toggle) {
    g_fire_lock = !g_fire_lock;
    menu::Toast(g_fire_lock ? "Fire locked on (R3)" : "Fire lock off", now);
  }
  if (pad.preset_step) choose_preset(g_preset + pad.preset_step);
  if (pad.bank && ins.bank_key) {
    g_bank = (g_bank + 1) % ins.banks;
    Tap t{{ins.bank_key}};
    t.preset = true;
    Add(t);
  }
  if (ram) {
    if (pad.symmetry_step) SetStepper(ins.symmetry, Current(ins.symmetry, ram) + pad.symmetry_step, now);
    if (pad.shape_step) SetStepper(ins.shape, Current(ins.shape, ram) + pad.shape_step, now);
    if (pad.look) SetStepper(ins.look, Current(ins.look, ram) + 1, now);
  }
  if (pad.style) {
    AddKey(ins.style_key);
    if (ins.style_on && ram) menu::Toast((ram[ins.style_addr] & ins.style_mask) ? ins.style_off : ins.style_on, now);
  }
  if (pad.random && ram) {
    random_preset();
    SetStepper(ins.symmetry, int(g_rng() % uint32_t(ins.symmetry.count)), now);
    SetStepper(ins.shape, int(g_rng() % uint32_t(ins.shape.count)), now);
  }
  if (pad.one_shot_down) {
    if (!ins.bursts.empty()) {
      AddKey(ins.bursts[size_t(g_burst)]);
      g_burst = (g_burst + 1) % int(ins.bursts.size());
    } else if (ins.safe_strobe) {
      g_pulse.held = true;   // the safe strobe while held (no key: the program's own is disarmed)
    }
  }
  if (pad.one_shot_up) g_pulse.held = false;
  if (pad.keep) {
    ResetLives();   // the values now are the new neutral
    menu::Toast("Kept as the new neutral (L3)", now);
  }

  // The music's choices (performer: clear moments only).
  if (music_on && ram) {
    if (music.new_preset) random_preset();
    if (music.new_symmetry) SetStepper(ins.symmetry, int(g_rng() % uint32_t(ins.symmetry.count)), now);
    if (music.new_shape) SetStepper(ins.shape, int(g_rng() % uint32_t(ins.shape.count)), now);
    if (music.new_look) {
      const int v = int(g_rng() % uint32_t(ins.look.count));
      SetStepper(ins.look, v, now);
      std::fprintf(stderr, "music: %s -> %s at frame %d\n", ins.look.what, ins.look.names.empty() ? "" : ins.look.names[size_t(v)].c_str(), frame);
    }
    if (music.toggle_style) AddKey(ins.style_key);
    if (music.one_shot) {
      if (!ins.bursts.empty()) AddKey(ins.bursts[g_rng() % ins.bursts.size()]);
      else if (ins.safe_strobe)   // the safe strobe for a moment (was the program's own, on then off by key)
        g_pulse.music_left = 1.5;
    }
    if (music.moment) std::fprintf(stderr, "music: %s at frame %d: %s\n", music.moment, frame, music.detail ? music.detail : "");
  }

  // Live settings: the right stick's four pushes (the player's, else the music's wish: pulse out and shrink). Not
  // while a preset key is going in (it brings its own values: the new neutral once it has loaded).
  static int settle = 0;
  const bool choosing = std::any_of(g_taps.begin(), g_taps.end(), [](const Tap& t) { return t.preset; });
  if (choosing) {
    settle = 10;
    ResetLives();
  } else if (settle > 0) {
    --settle;
  } else if (ram) {
    float m[kDirs] = {};
    const bool player = std::hypot(pad.rx, pad.ry) > 0.15f;
    // (the pulse appeared stuck on - the music had taken the pushes over: it waits 8 s after the
    // player last used the stick, then fades back in over 2 s)
    static double since_player = 100;
    since_player = player ? 0 : since_player + 1.0 / 50;
    g_music_resume = std::max(0.0, 8.0 - since_player);
    const float music_share = float(std::clamp((since_player - 8.0) / 2.0, 0.0, 1.0));
    if (player) {
      m[kRight] = std::max(pad.rx, 0.f);
      m[kLeft] = std::max(-pad.rx, 0.f);
      m[kUp] = std::max(pad.ry, 0.f);
      m[kDown] = std::max(-pad.ry, 0.f);
    } else if (music_on) {
      for (int d = 0; d < kDirs; ++d) m[d] = std::clamp(music.push[d], 0.f, 1.f) * music_share;   // (the section's shape)
    }
    // the vigour: the cursor's speed only (Rush's smoothing made the patterns flash past: a full song left the
    // screen nearly empty); all of it while a strike draws its line
    const float vigour = player || !music_on ? 0.f : std::min(1.f, music.rush) * music_share;
    const std::string shown = RunPushes(ins, ram, m, vigour);
    for (int d = 0; d < kDirs; ++d) g_view_m[d] = m[d];
    g_view_source = player ? 1 : (m[0] + m[1] + m[2] + m[3] > 0.01f) ? 2 : music_on && g_music_resume > 0 ? 3 : 0;
    static uint64_t last_toast = 0;
    if (player && !shown.empty() && g_push_toasts && now - last_toast > 150'000'000ull) {
      menu::Toast(shown, now);
      last_toast = now;
    }
  }

  out.joy = pad.joy | (g_fire_lock ? 16 : 0);
  out.keys = RunTaps(ram);
  return out;
}

}  // namespace play
