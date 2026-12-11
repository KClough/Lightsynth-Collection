// ls_show.h - the Lightshow (their effects mixed like directing live TV): the launcher as a vision
// mixer. The light synths run off-screen in their showcase modes (no input, the music in charge, a random look); their
// windows are captured live on the GPU (mix_capture.h) and this director cuts between them:
//   - one synth on air, the next one warming up behind it (started its warm-up time before it is wanted), a random
//     one each time, never the one on air;
//   - after the time on air (setting show_seconds) it waits for a clear moment in the music for the change:
//     a drop = a burst (the new one added over the old at full, the old fading), a breakdown = a long dissolve,
//     a phrase (16 beats) = a crossfade, a cut on the beat or a short burst; nothing clear for a while = a crossfade
//     on the next beat;
//   - the old one is closed when its transition is over; a caption names the new one (setting show_captions).
// Every synth started is in a job object: they all go when the show ends, or if the launcher dies.
// Prototype: mixtest.exe (src/mix_test.cpp). Plan: PLAN.md "Lightshow".
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "music.h"

namespace lsshow {

struct Synth {
  std::string id;               // psy csp trip vlm neon (the caption's colour)
  std::string title;            // "PSYCHEDELIA"
  std::string line;             // "1984 - COMMODORE 64"
  std::filesystem::path exe;
  std::string args;             // its showcase command line
  double warmup = 8;            // seconds from its start to a real light show
  // The synth takes the viewer's sticks itself (show_pad.h): the option that names the shared block
  // ("--neon_show_pad=" / "--show-pad=", the name follows). The right stick is always its while on air (Neon: the
  // camera's tumble; Psychedelia / Colourspace: the four pushes; the VLM: the Jaguar d-pad; Trip-A-Tron: the
  // spirograph / starfield flight); with pad_left the left stick too (Neon: zoom and roll), else it stays the
  // mixer's size / glow.
  std::string pad_arg;
  bool pad_left = false;
  // Neon Rev (2026-12-06): a synth the show doesn't start itself but asks for - start(config) puts it in place and
  // asks Steam (returns "" or why not; config = the lines its DLL reads: where its window goes, its stick block) -
  // then finds its process by name (proc). Started once, as the show begins; it stays running the whole show, off
  // air between its turns (it changes its scene as it goes off), and is closed with the show; stop() after it ended.
  bool resident = false;
  std::wstring proc;
  std::function<std::string(const std::string& config)> start;
  std::function<void()> stop;
};

struct Options {
  double seconds = 40;          // each one on air (before the wait for a moment)
  bool captions = true;
  int view_entry = -1;          // the launcher entry whose logo the warm-up screen shows
  // Tests: every change this way - "cut", "crossfade", "burst", "lighten", "duet", "wipe" or "wipe:<shape>"
  // (left right down up diagonal iris doors shutters). Empty: the music chooses.
  std::string only;
};

// Once, after the renderer is made (it must be SDL's "direct3d11"). False: no Lightshow on this PC.
bool Init(SDL_Renderer* ren);
bool Available();

void Begin(const std::vector<Synth>& pool, const Options& o);
void End();   // all the synths closed (a resident one: asked to close, put back on a thread)
void Finish();   // at the launcher's exit: End, then waits until a resident one is closed and put back (~7 s at most)
bool Running();

// The viewer (a little interaction, things that add to the show without
// breaking it), playable any time. The mixer's own effects on the picture, for every synth alike - the synths
// never know (each synth's own enhancers: a later step):
//   size (left stick X: right bigger, left smaller - mirrored tiles, a kaleidoscope), glow (left stick Y up: a halo
//   and brighter; down: echo trails), pulses of light (RT: each beat flashes and punches in, by pressure; a press
//   fires one), jitter (LT: a beat-locked shake with a colour split).
// They spring back when let go; freeze (X) keeps the current mix (again: back to none, eased); hold (A) keeps the
// synth on air (again: the show moves on at the next beat).
struct Viewer {
  float lx = 0, ly = 0;   // -1..1 (up = +), dead zone applied by the caller
  float rx = 0, ry = 0;   // the right stick: only for a synth that takes the sticks itself (Synth::pad_arg)
  float lt = 0, rt = 0;   // 0..1
  bool hold = false;      // A tapped this frame
  bool freeze = false;    // X tapped this frame
};
void Play(const Viewer& v);

// Once a frame: the music, seconds since the last frame.
void Update(const music::Frame& f, double dt);
// The mix, filling the renderer's output.
void Draw(SDL_Renderer* ren);
// True for a moment after a synth's window appeared (it may have taken the front: the launcher takes it back).
bool FrontWanted();
// What took time on this thread since the last call ("capture start 12.3 ms, ..."; empty: nothing over 0.5 ms).
std::string TakeNotes();

}  // namespace lsshow
