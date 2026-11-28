// neon_menu.h - Neon's settings menu (Back / Esc), the Lightsynth Collection's menu (lsmenu.h) with Neon's page:
// NEON (readout, music source), CONTROLS (what each button does), PICTURE (fullscreen, render resolution, vsync,
// graphics API), Return to launcher / Quit. Drawn by an ImGui dialog that exists only while the menu shows. While it is
// open (and a moment after) Neon's own pad input is held at zero (neon_driver.cpp asks BlockPads).
#pragma once

#include <functional>

namespace rex::ui {
class ImGuiDrawer;
}

namespace neon_menu {

// What the menu asks of the app (main.cpp); called on the UI thread.
struct Host {
  std::function<void()> quit;               // Return to launcher / Quit
  std::function<void()> toggle_fullscreen;  // the Fullscreen button
  std::function<bool()> is_fullscreen;
  std::function<void(bool)> set_readout;    // the readout shown / hidden
  std::function<void(bool folder)> pick_music;
  std::function<void()> listen_to_pc;
  std::function<void()> restart;            // a setting that needs a restart changed: start again, exit 75
};

// The page; from_launcher: the last item says "Return to launcher". Call once at start (UI thread).
void Install(bool from_launcher, Host host);
// Opens the menu (UI thread): makes its dialog.
void Open(rex::ui::ImGuiDrawer* drawer);
// Any thread.
bool IsOpen();
// True while the menu is open and for half a second after: the buttons that closed it don't reach Neon.
bool BlockPads();

}  // namespace neon_menu
