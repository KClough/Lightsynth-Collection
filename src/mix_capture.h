// mix_capture.h - live pictures of other programs' windows (Windows.Graphics.Capture, as OBS's window capture), for
// the experimental Lightshow mixer (mix_test.cpp): the light synths run in their own windows behind the mixer's,
// each window's frames arrive on the GPU and are copied into an SDL texture of the mixer's Direct3D 11 renderer.
// Windows keep being captured while covered (not while minimised).
#pragma once

#include <SDL3/SDL.h>
#define NOMINMAX
#include <windows.h>

#include <memory>

namespace mixcap {

// Once, before any Source: the renderer must be SDL's "direct3d11" (its device is shared with the capture).
bool Init(SDL_Renderer* ren);

class Source {
 public:
  Source();
  ~Source();
  // Starts capturing the window (false if Windows refuses: an old Windows, or a window that can't be captured).
  bool Start(HWND window);
  // The same on a worker thread (setting up takes ~8 ms - and may wait on the window's program): Update gives
  // frames once it is done; Failed() if Windows refused.
  void StartAsync(HWND window);
  bool Failed() const;
  void Stop();
  // Takes the newest frame, if one came, into the texture (main thread, between frames). True if it changed.
  bool Update();
  // The window's picture so far (nullptr before the first frame); its size in pixels.
  SDL_Texture* Texture() const;
  int Width() const;
  int Height() const;
  // Frames taken so far (tests: is it live?).
  uint64_t Frames() const;

 private:
  bool StartNow(HWND window);
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace mixcap
