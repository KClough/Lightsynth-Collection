// mix_test.cpp - mixtest.exe, the Lightshow experiment (their effects mixed like directing live TV):
// two light synths run in their own windows behind this one; their live pictures are captured (mix_capture.h) and
// mixed here - a crossfade, or both added together. A test of the idea before any director is built.
//
//   mixtest.exe [--a=psy|csp|vlm|trip|neon] [--b=...] [--fullscreen] [--auto] [--seconds=N] [--shot=S:<file.bmp>]
//
// Defaults: A = Psychedelia, B = Neon, a 1280x720 window on top. The synths listen to logs\test120.wav (not heard)
// so the test doesn't depend on what the PC plays. Keys / pad: Left / Right or LB / RB (held) move the crossfade,
// Space / A switches crossfade <-> add, Esc / B quits (the synths are closed with it). --auto sweeps the crossfade
// and switches modes by itself; --seconds quits after N s; --shot saves the picture at S s. Every second stderr says
// how many frames each capture delivered and how fast the mixer draws.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#define NOMINMAX
#include <windows.h>
#include <winrt/base.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "mix_capture.h"

namespace fs = std::filesystem;

namespace {

struct Synth {
  fs::path exe;
  std::string args;
};

// How each one starts for the test: windowed, 1280x720, in its showcase mode (no input, the music in charge, a
// random look), listening to the test file.
Synth SynthFor(const std::string& id, const fs::path& base, const fs::path& repo) {
  const std::string music = (repo / "logs" / "test120.wav").string();
  const std::string common = "--showcase --winsize=1280x720 --userdata=\"" + (repo / "logs" / "mixud").string() +
                             "\" --music=\"" + music + "\"";
  if (id == "csp") return {base / "colourspace.exe", common};
  if (id == "vlm") return {base / "vlm.exe", common};
  if (id == "trip")
    return {repo / "tripatron" / "build" / "tripatron.exe",
            "--program=TRIP.PRG --showcase --window --window-size=1280x720 --userdata=\"" +
                (repo / "logs" / "mixud" / "trip").string() + "\" --music=\"" + music + "\""};
  if (id == "neon")
    return {repo / "neon" / "dist" / "Neon" / "neon.exe",
            "--fullscreen=false --window_width=1280 --window_height=720 --resolution_scale=1 --neon_exit_after=600 "
            "--neon_pad=0 --neon_preset=" + std::to_string(SDL_rand(100)) + " --neon_audio=\"" + music +
                "\" --neon_audio_volume=0"};
  return {base / "psychedelia.exe", common};
}

HWND FindProcessWindow(DWORD pid) {
  struct Want { DWORD pid; HWND hwnd; } want{pid, nullptr};
  EnumWindows(
      [](HWND h, LPARAM p) -> BOOL {
        auto* w = reinterpret_cast<Want*>(p);
        DWORD owner = 0;
        GetWindowThreadProcessId(h, &owner);
        if (owner == w->pid && IsWindowVisible(h) && !GetWindow(h, GW_OWNER)) {
          w->hwnd = h;
          return FALSE;
        }
        return TRUE;
      },
      reinterpret_cast<LPARAM>(&want));
  return want.hwnd;
}

// Out of sight: beyond the right edge of all the screens, at the bottom of the window order, no taskbar button. Windows
// keeps capturing it there (a minimised window it would not).
void Offscreen(HWND h) {
  const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
  const LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
  SetWindowLongPtrW(h, GWL_EXSTYLE, (ex | WS_EX_TOOLWINDOW) & ~WS_EX_APPWINDOW);
  SetWindowPos(h, HWND_BOTTOM, vx + vw + 64, 0, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

struct Running {
  PROCESS_INFORMATION pi{};
  HWND window = nullptr;
  mixcap::Source source;
};

bool Launch(const Synth& s, Running* r) {
  std::wstring cmd = L"\"" + s.exe.wstring() + L"\" " + fs::path(s.args).wstring();
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  const std::wstring dir = s.exe.parent_path().wstring();
  if (!CreateProcessW(s.exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &r->pi)) {
    std::fprintf(stderr, "mixtest: could not start %s\n", s.exe.string().c_str());
    return false;
  }
  return true;
}

void Close(Running* r) {
  r->source.Stop();
  if (r->pi.hProcess) {
    TerminateProcess(r->pi.hProcess, 0);
    CloseHandle(r->pi.hProcess);
    CloseHandle(r->pi.hThread);
  }
  r->pi = {};
}

// The source's picture fitted into the window (its aspect kept), drawn with weight k added to what is there.
void DrawFitted(SDL_Renderer* ren, mixcap::Source& s, int w, int h, float k, SDL_BlendMode add) {
  SDL_Texture* t = s.Texture();
  if (!t || k <= 0.f) return;
  const float sc = std::min(float(w) / s.Width(), float(h) / s.Height());
  const SDL_FRect dst{(w - s.Width() * sc) / 2, (h - s.Height() * sc) / 2, s.Width() * sc, s.Height() * sc};
  SDL_SetTextureBlendMode(t, add);
  SDL_SetTextureColorModFloat(t, k, k, k);
  SDL_RenderTexture(ren, t, nullptr, &dst);
}

}  // namespace

int main(int argc, char** argv) {
  std::string a_id = "psy", b_id = "neon";
  bool fullscreen = false, autoplay = false, visible = false;   // --visible: leave the synths' windows on screen
  float start_fade = 0.f;
  double seconds = 0;
  std::map<double, std::string> shots;
  for (int i = 1; i < argc; ++i) {
    const std::string s = argv[i];
    if (s.rfind("--a=", 0) == 0) a_id = s.substr(4);
    else if (s.rfind("--b=", 0) == 0) b_id = s.substr(4);
    else if (s == "--fullscreen") fullscreen = true;
    else if (s == "--auto") autoplay = true;
    else if (s == "--visible") visible = true;
    else if (s.rfind("--fade=", 0) == 0) start_fade = float(std::atof(s.c_str() + 7));   // 0 = A, 1 = B (tests)
    else if (s.rfind("--seconds=", 0) == 0) seconds = std::atof(s.c_str() + 10);
    else if (s.rfind("--shot=", 0) == 0) {
      const size_t c = s.find(':', 7);
      if (c != std::string::npos) shots[std::atof(s.substr(7, c - 7).c_str())] = s.substr(c + 1);
    }
  }
  winrt::init_apartment(winrt::apartment_type::multi_threaded);
  SetProcessDPIAware();
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;
  // The capture's free-threaded frame pool needs a device that may be used from other threads (SDL otherwise makes
  // a single-threaded one, and the pool fails with E_NOINTERFACE).
  SDL_SetHint(SDL_HINT_RENDER_DIRECT3D_THREADSAFE, "1");
  SDL_Window* win = SDL_CreateWindow("Lightshow test", 1280, 720,
                                     SDL_WINDOW_ALWAYS_ON_TOP | (fullscreen ? SDL_WINDOW_FULLSCREEN : 0));
  SDL_Renderer* ren = win ? SDL_CreateRenderer(win, "direct3d11") : nullptr;
  if (!ren) {
    std::fprintf(stderr, "mixtest: no Direct3D 11 renderer: %s\n", SDL_GetError());
    return 1;
  }
  SDL_SetRenderVSync(ren, 1);
  if (!mixcap::Init(ren)) return 1;

  const fs::path base(SDL_GetBasePath()), repo = base / "..";
  Running a, b;
  const Synth sa = SynthFor(a_id, base, repo), sb = SynthFor(b_id, base, repo);
  if (!Launch(sa, &a) || !Launch(sb, &b)) return 1;
  std::fprintf(stderr, "mixtest: A = %s, B = %s\n", sa.exe.filename().string().c_str(), sb.exe.filename().string().c_str());

  // pure addition of colour, whatever the captured alpha says
  const SDL_BlendMode add = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD,
                                                       SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
  float fade = start_fade;   // 0 = all A .. 1 = all B
  bool adding = false;   // both at full, added
  const uint64_t t0 = SDL_GetTicksNS();
  uint64_t last = t0, report = t0;
  int frames = 0;
  uint64_t a_frames = 0, b_frames = 0;
  bool running = true;
  SDL_Gamepad* pad = nullptr;
  while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT) running = false;
      if (e.type == SDL_EVENT_GAMEPAD_ADDED && !pad) pad = SDL_OpenGamepad(e.gdevice.which);
      if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE) running = false;
      if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_SPACE) adding = !adding;
      if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) adding = !adding;
      if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) running = false;
    }
    const uint64_t now = SDL_GetTicksNS();
    const float dt = float(now - last) / 1e9f, t = float(now - t0) / 1e9f;
    last = now;
    // the synths' windows, once they have them; then their capture
    for (Running* r : {&a, &b})
      if (!r->window && r->pi.dwProcessId)
        if ((r->window = FindProcessWindow(r->pi.dwProcessId))) {
          if (!visible) Offscreen(r->window);
          const bool ok = r->source.Start(r->window);
          std::fprintf(stderr, "mixtest: window of pid %lu found at %.1f s, capture %s\n", r->pi.dwProcessId, t,
                       ok ? "started" : "FAILED");
          SDL_RaiseWindow(win);   // (on top anyway: always-on-top)
        }
    a.source.Update();
    b.source.Update();
    // the controls
    const bool* keys = SDL_GetKeyboardState(nullptr);
    float dir = (keys[SDL_SCANCODE_RIGHT] ? 1.f : 0.f) - (keys[SDL_SCANCODE_LEFT] ? 1.f : 0.f);
    if (pad)
      dir += (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? 1.f : 0.f) -
             (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) ? 1.f : 0.f);
    fade = std::clamp(fade + dir * dt * 0.5f, 0.f, 1.f);
    if (autoplay) {   // a slow sweep A -> B -> A every 12 s; adding for every second sweep
      fade = 0.5f - 0.5f * std::cos(t * 2 * 3.14159f / 12.f);
      adding = int(t / 12.f) % 2 == 1;
    }
    // the mix
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(ren, &w, &h);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    DrawFitted(ren, a.source, w, h, adding ? 0.85f : 1.f - fade, add);
    DrawFitted(ren, b.source, w, h, adding ? 0.85f : fade, add);
    ++frames;
    for (auto it = shots.begin(); it != shots.end();)
      if (t >= it->first) {
        if (SDL_Surface* img = SDL_RenderReadPixels(ren, nullptr)) {
          SDL_SaveBMP(img, it->second.c_str());
          SDL_DestroySurface(img);
          std::fprintf(stderr, "mixtest: shot %s at %.1f s (fade %.2f, %s)\n", it->second.c_str(), t, fade,
                       adding ? "adding" : "crossfade");
        }
        it = shots.erase(it);
      } else {
        ++it;
      }
    SDL_RenderPresent(ren);
    if (now - report >= 1000000000ull) {
      std::fprintf(stderr, "mixtest: %.0f s: mixer %d fps, A %llu frames, B %llu frames (%dx%d, %dx%d)\n", t, frames,
                   (unsigned long long)(a.source.Frames() - a_frames), (unsigned long long)(b.source.Frames() - b_frames),
                   a.source.Width(), a.source.Height(), b.source.Width(), b.source.Height());
      a_frames = a.source.Frames(), b_frames = b.source.Frames();
      frames = 0;
      report = now;
    }
    if (seconds > 0 && t >= seconds) running = false;
  }
  Close(&a);
  Close(&b);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
