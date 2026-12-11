// native_ui - the native neon.exe's window side above the picture: the collection's settings menu (..\src\menu.cpp,
// the same as the other programs'), the readout, short messages, and music chosen while running (dropped on the
// window, or the Windows file picker). All on the window's thread unless said otherwise.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <string>

namespace native_ui {

// The settings (userdata\neon_settings.txt next to the exe; written with the defaults when missing). Before Start.
void LoadSettings(const std::filesystem::path& path);
// Render resolution asked for: 0 = auto, 1-4.
int RenderScale();
bool Vsync();
bool Fullscreen();

struct Host {
  SDL_Window* window = nullptr;
  SDL_Renderer* renderer = nullptr;
  bool from_launcher = false;
};
void Start(const Host& host);

void OpenMenu();
bool MenuOpen();
// Each window frame, with this frame's pad (may be null) and keys: runs the menu, applies what changed. Returns
// true when Neon should quit (Quit / Return to launcher).
bool Update(SDL_Gamepad* pad, const bool* keys);
// Over the picture: the readout (when on), the menu, messages.
void Draw(int out_w, int out_h);
// The pads belong to the menu: open, and for half a second after it closes.
bool PadsBlocked();

// A short message over the picture. Any thread.
void Message(const std::string& text);
// Music: dropped items (gathered for 250 ms into one playlist), the file picker (O; folder = Shift+O), the PC.
void Dropped(const std::filesystem::path& path);
void PickMusic(bool folder);
void ListenToPc();

void ToggleFullscreen();
void ToggleReadout();
// Before the renderer goes.
void Shutdown();

}  // namespace native_ui
