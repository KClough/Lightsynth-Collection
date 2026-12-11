// native - what the window's thread (neon_native.cpp) and Neon's guest thread (native_driver.cpp) share in the native
// neon.exe: the frames Neon records (nd3d), handed over one at a time; the pads as Neon reads them; what the readout
// shows; quitting.
#pragma once

#include <cstdint>
#include <string>

#include "nd3d.h"

namespace native {

// One pad as the 360's XInput gives it (wButtons bits, triggers 0-255, sticks -32768..32767, up +).
struct Pad {
  bool connected = false;
  uint16_t buttons = 0;
  uint8_t lt = 0, rt = 0;
  int16_t lx = 0, ly = 0, rx = 0, ry = 0;
};

// The window's thread: the pads now (Neon reads them through its XInput calls).
void SetPads(const Pad pads[4]);
// The window's thread: the newest frame Neon finished, swapped into `out` (false if none since the last).
bool TakeFrame(nd3d::Frame& out);
// Neon's thread: hands a finished frame over (waits while the last one hasn't been taken).
void GiveFrame(nd3d::Frame& f);
// Either thread: stop (Neon's thread returns from its wait and stops).
void Stop();
bool Stopping();

// What the readout shows (Neon's thread writes, the window reads).
struct Info {
  int bank = 0, slot = 0, preset = -1, preset_count = 0;
  uint16_t buttons = 0;
  uint32_t frame = 0;
};
Info GetInfo();
void SetInfo(const Info& i);

// Requests from Neon's thread to the window (pad Back = the menu, Start + Back = quit).
enum Request { kNone = 0, kOpenMenu = 1, kQuit = 2 };
void Ask(Request r);
Request TakeRequest();

// Requests from the window to Neon's thread: a preset by number, the pads blocked (the menu has them).
void AskPreset(int n);
int TakePresetRequest();   // -1 = none
void BlockPads(bool on);
bool PadsBlocked();

}  // namespace native
