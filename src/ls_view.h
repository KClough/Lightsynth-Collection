// ls_view.h - the Lightsynth Collection launcher's look, ported from the Tempest Collection's launcher_view
// (its src/launcher_view.cpp): portrait cover panels scrolled horizontally, glowing pixel
// text, a warp on start. Here each program's background is a small light synth in its spirit, played by the music the
// PC is playing (SetMusic, from music.cpp), drifting calmly in silence. X shows a program's history card (DrawCard).
// Art: <art dir>\<id>.png (3:4 panel; tools/launcher_art.py) and an optional <id>_logo.png.
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <string>
#include <vector>

#include "music.h"

namespace lsview {

struct Entry {
  std::string id;                  // psy csp trip vlm neon: art file names and the background
  std::string title;               // shown when the logo is missing
  std::string line1;               // "1984 - COMMODORE 64"
  std::string line2;               // "JEFF MINTER - LLAMASOFT"
  std::string blurb;               // one line under the info
  std::string status;              // "", "not found" ...
  std::vector<std::string> help;   // what to do, shown under the info while selected
  bool ready = true;
  bool manual = false;             // it has a manual (Y reads it)
  std::string action = "START";    // what A does, in the hints ("SEE THE LIST": ALSO BY LLAMASOFT)
  bool history = true;             // it has a history card (X)
};

// A row of the ALSO BY LLAMASOFT list: its wide picture is <art dir>\more_<key>.png (tools/more_art.py).
struct MoreItem {
  std::string key, title, line;
  std::string open;   // what A does on it ("OPEN ITS STEAM PAGE")
};

// Loads the art (missing files are drawn as placeholders); false only without a renderer.
bool Init(SDL_Renderer* ren, const std::filesystem::path& art_dir);
void Shutdown();
void SetEntries(const std::vector<Entry>& entries);

// The music this frame (the backgrounds play it); call before Draw.
void SetMusic(const music::Frame& f);

// One frame of the picker. sel = the selected entry, dt = seconds since the last frame; message = a one-line note.
void Draw(SDL_Renderer* ren, int sel, double dt, const std::string& message);

// The start warp for entry i (about 0.7 s); Draw shows it. Warping() is true until it has finished.
void StartWarp(int i);
bool Warping();

// How much the backgrounds and logos move: 1 full, 0.35 reduced, 0 still (the scroll and the warp are unchanged).
void SetMotion(float k);
// 0 = the backgrounds ignore the music (their calm drift only).
void SetReactive(bool on);

// The history card of entry i over the picker (after Draw): its title, year line and paragraphs (wrapped to fit),
// scrolled by `scroll` (in lines; clamped and returned).
int DrawCard(SDL_Renderer* ren, int i, const std::vector<std::string>& paragraphs, int scroll);

// Entry i's manual, full screen (after Draw): its lines, the long ones wrapped to the width (keeping their indent),
// from wrapped line `scroll`. Returns the scroll clamped; *page = the lines on screen, *total = the wrapped lines.
int DrawManual(SDL_Renderer* ren, int i, const std::vector<std::string>& lines, int scroll, int* page, int* total);

// ALSO BY LLAMASOFT (the Tempest Collection's MORE LLAMASOFT list): the rows (rows from first_ours on are the free
// ones on GitHub, under their own label), then the list drawn over the picker (after Draw) with row sel selected.
void SetMore(const std::vector<MoreItem>& items, int first_ours);
void DrawMore(SDL_Renderer* ren, int sel, double dt, const std::string& message);

// The screen under a starting program: its logo and "STARTING ..." on black.
void DrawStarting(SDL_Renderer* ren, int i, const std::string& text);

// The Lightshow (ls_show.cpp): the lower-third caption of the synth on air (id = its colour), a = 0..1; a note
// along the bottom.
void DrawShowCaption(SDL_Renderer* ren, const std::string& id, const std::string& title, const std::string& line,
                     float a);
void DrawShowNote(SDL_Renderer* ren, const std::string& text, float a);
// A small mark in the top right corner ("HOLD", "FROZEN"); row 0, 1 ... downwards.
void DrawShowMark(SDL_Renderer* ren, const std::string& text, int row, float a);

}  // namespace lsview
