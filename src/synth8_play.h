// synth8_play.h - the 8-bit light synths as instruments on a pad: live settings written into the
// machine's RAM, stepped choices made the program's own way, one-shots, and the music script's moments.
//
// Stepped choices (symmetry, shape, look): the variable is set to the wanted value minus one and the program's own
// key is tapped, so its key handler steps to the value and does all its own work (redraws, status line, pointers)
// - any value, either direction. Addresses from mwenge's commented sources (reference/psychedelia), checked against
// the original disks: Psychedelia's PRG is byte-identical to orig/psychedelia.prg; Colourspace's code sits where the
// source assembles it ($1F00 on): its Z handler at $4DE4, the status texts at $4F4C.
//
// Pad (per program): left stick = joystick; RT = fire (half pressed: pulsed), R3 = fire lock; right stick = four pushes out from neutral (the
// preset's values): right Pulse, left Slow-mo, up Rush, down Shrink (springs back
// to the preset's own value; L3 keeps the current values); LB / RB = preset; LT = preset bank (Colourspace);
// d-pad up / down = symmetry, left / right = shape; A = random (preset, symmetry, shape); B = one-shot (bursts /
// strobe while held); X = drawing style; Y = look; Start = music mode; Back = menu.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "performer.h"

namespace play {

// A value stepped by one of the program's keys (INC + wrap in its handler).
struct Stepper {
  const char* what;          // "Symmetry"
  uint16_t addr;
  int count;                 // values 0 .. count-1
  unsigned key;              // RETROK_*
  std::vector<std::string> names;   // shown (empty: "<what> n")
  bool program_shows = false;       // the program prints its own name for it (no toast of ours)
};

// A live setting in RAM (the program reads it for every new point).
struct Live {
  const char* what;          // "Pulse"
  uint16_t addr = 0;
  int lo = 0, hi = 0;        // the program's range (a value outside it is never written)
  unsigned key = 0;          // set through the program's key (write value - 1, tap) instead of a plain write
  uint16_t counter = 0;      // a down-counter to clamp to the new value (0 = none)
  int when_addr = -1;        // only while this byte is when_value (-1: always)
  uint8_t when_value = 0;
};

// One direction of the right stick (the centre is neutral - the preset's own values - and each
// push extends one effect out from there; easing back reduces it; letting go returns to neutral, L3 keeps).
// A push moves each of its settings from the preset's value toward `toward`, never past it, and never "extends"
// a setting the preset already has beyond it.
struct Push {
  const char* name;          // "Pulse"
  struct Move { int live; int toward; };   // index into Instrument::lives
  std::vector<Move> moves;
};

enum Dir { kRight, kLeft, kUp, kDown, kDirs };

struct Instrument {
  std::vector<unsigned> presets;      // the preset keys of a bank, in order
  unsigned bank_key = 0;              // next preset bank (0 = none)
  int banks = 1;
  Stepper symmetry, shape, look;
  unsigned style_key;                 // drawing style toggle
  uint16_t style_addr; uint8_t style_mask;
  const char* style_on; const char* style_off;
  std::vector<unsigned> bursts;       // one-shot keys, taken in turn (empty: the safe strobe while held)
  // The program's own stroboscopics are disarmed (photosensitivity, 2026-11-28: Colourspace blanked the whole
  // screen at 5.6-16.7 Hz) and replaced by our pulse (Frame::light): safe_strobe = find and patch them in RAM
  // (Colourspace's CheckStrobesAndColorFlow / RestoreStrobo, by byte pattern), their on / off flag kept as the wish.
  bool safe_strobe = false;
  std::vector<Live> lives;            // the settings the right stick moves
  Push push[kDirs];                   // right, left, up, down
  unsigned demo_off_key = 0; int demo_off_frame = -1;   // the program starts in its own demo
  // The machine's "key pressed" register and its "no key" value: the next key goes in only after the program has
  // taken the last one (-1: none known, a fixed gap instead).
  int key_register = -1;
  // Nothing is written or pressed before this frame (the machine is still booting / loading the program: RAM
  // writes then landed in the OS's own variables).
  int ready_frame = 150;
  // ... and, when known, not before the program runs: these RAM bytes must hold these values (-1: none). In a
  // window the C64's autostart can still be typing RUN at frame 150, and a key then broke it (2026-11-22, the
  // Lightshow test).
  int ready_addr[2] = {-1, -1};
  uint8_t ready_value[2] = {0, 0};
  uint8_t key_none = 0;
  // The cursor in RAM (for the music's gestures, motion.h): x 0..cols-1, y 0..rows-1 (rows_addr: the row count
  // lives in RAM, per screen mode).
  int cursor_x = -1, cursor_y = -1, cols = 0, rows = 0, rows_addr = -1;
  // The music's push for vigour and strikes (performer::Out::rush): the cursor's speed only (Rush's smoothing made
  // the patterns flash past). Empty: none.
  Push vigour;
};

// The program is running and taking our writes (the last Step's verdict).
bool Ready();
// Where the program's cursor is (0..1), from RAM; known = false before it runs or without the addresses.
performer::Cursor ReadCursor(const Instrument& ins, const uint8_t* ram);

const Instrument& Psychedelia();
const Instrument& Colourspace();

// This frame's pad, already read into what it means.
struct PadIn {
  int joy = 0;               // 1 u, 2 d, 4 l, 8 r, 16 fire
  bool fire_lock_toggle = false;
  float rx = 0, ry = 0;      // right stick, -1..1 (ry up = +1)
  bool keep = false;         // L3
  int preset_step = 0, symmetry_step = 0, shape_step = 0;
  bool bank = false, random = false, style = false, look = false;
  bool one_shot_down = false, one_shot_up = false;
};

// Runs the instrument once a frame: returns the keys to hold this frame (taps) and the joystick bits; writes RAM.
// ram: the machine's 64 KB. Toasts go through menu::Toast. player_keys: keys the player holds on the PC keyboard.
struct Frame {
  int joy = 0;
  std::vector<unsigned> keys;
  // The picture's brightness this frame (multiply the RGB): the safe strobe's pulse, 1 = as the program drew it.
  // While a strobe is wanted the picture dims to 45% and flashes back up on the beat (or every 0.5 s), never more
  // than 2.2 flashes a second (the WCAG / Ofcom general flash limit is 3; flash_guard.h is the net behind it).
  float light = 1.f;
};
// beat: a beat in the music this frame (the safe strobe flashes on it).
Frame Step(const Instrument& ins, uint8_t* ram, const PadIn& pad, const performer::Out& music, bool music_on,
           bool beat, int frame, uint64_t now_ns);

// The safe strobe's state, for tests and logs: the program's strobe code was found and disarmed.
bool StrobeDisarmed();
// The machine's frame rate: the safe strobe's pulse runs on emulated frames.
void SetFrameRate(double fps);

// The preset chosen last (for the menu / log).
std::string Status();
// The right stick's pushes as a toast (off while the readouts beside the picture show them).
void SetPushToasts(bool on);

// For the readouts beside the picture (synth8_hud.cpp).
struct LiveView {
  std::string name;
  int lo = 0, hi = 0, neutral = 0, value = 0;
  bool in_mode = true;       // false: this screen mode doesn't use it
};
struct View {
  std::vector<LiveView> lives;
  float m[kDirs] = {};       // the pushes now, 0..1
  const char* push_names[kDirs] = {};
  int source = 0;            // 0 neutral, 1 the player, 2 the music, 3 the music waiting (music_resume s)
  double music_resume = 0;
  bool fire_lock = false;
  int queued = 0;            // the program's own keys still to go in
  std::string preset, symmetry, shape, look, style;
};
View GetView(const Instrument& ins, const uint8_t* ram);

}  // namespace play
