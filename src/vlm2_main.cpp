// vlm2.exe: VLM-2 (Nuon, 2000) running natively (src/vlm2_engine) on the PC's music. Needs the player's Samsung
// DVD-N501 firmware update (the zip as downloaded, or the NUON.CD in it) or a flash dump: --firmware=<file>, else
// nuon.zip / NUON.CD / any zip or .cd holding it next to the exe, in game\, or Private\VLM2\ up the tree.
// Controls: left / right (d-pad, LB / RB) effect, up / down ten effects, Y / R random, Start / A auto change
// (off / power / 30 s), X / B beat detection (off / RAQ 1 / RAQ 2), left stick = VLM-2's stick, F11 fullscreen,
// Esc / Back quit.
// Tests: --headless --frames=N --music=<file> --effect=E --shot=F:<bmp> (F = frame, 20 a second).
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "music.h"
#include "vlm2_engine.h"
#include "vlm2_firmware.h"
#include "vlm2_state.h"

namespace fs = std::filesystem;

namespace {

bool Arg(const char* a, const char* name, std::string& v) {
  const size_t n = strlen(name);
  if (strncmp(a, name, n)) return false;
  if (a[n] == '=') { v = a + n + 1; return true; }
  if (!a[n]) { v.clear(); return true; }
  return false;
}

fs::path ExeDir() {
  const char* b = SDL_GetBasePath();
  return b ? fs::u8path(b) : fs::current_path();
}

fs::path FindFirmware() {
  const char* names[] = {"nuon.zip", "NUON.CD"};
  const fs::path exe = ExeDir();
  for (const fs::path& d : {exe, exe / "game"})
    for (const char* n : names)
      if (fs::exists(d / n)) return d / n;
  // any other zip / .cd beside it (a browser's "nuon (1).zip", another name): the first that holds the firmware
  for (const fs::path& d : {exe, exe / "game"}) {
    std::error_code ec;
    for (auto& e : fs::directory_iterator(d, ec)) {
      std::string ext = e.path().extension().string();
      for (char& c : ext) c = char(tolower(c));
      if (ext != ".zip" && ext != ".cd") continue;
      if (fs::file_size(e.path(), ec) > 64u << 20) continue;
      vlm2::Firmware fw;
      std::string err;
      if (vlm2::LoadFirmware(e.path(), fw, err)) return e.path();
    }
  }
  for (fs::path d = exe; !d.empty(); d = d.parent_path()) {
    for (const char* n : names)
      if (fs::exists(d / "Private" / "VLM2" / n)) return d / "Private" / "VLM2" / n;
    if (d == d.parent_path()) break;
  }
  return {};
}

void SaveBmp(const fs::path& path, const uint8_t* rgb, int w, int h) {
  SDL_Surface* s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGB24, const_cast<uint8_t*>(rgb), w * 3);
  if (s) { SDL_SaveBMP(s, reinterpret_cast<const char*>(path.u8string().c_str())); SDL_DestroySurface(s); }
}

const char* kAutoNames[] = {"AUTO OFF", "AUTO: THE MUSIC", "AUTO: EVERY 30 S"};

}  // namespace

int main(int argc, char** argv) {
  std::string firmware, music_file, v;
  bool headless = false;
  int frames = -1, effect = -1;
  std::map<int, std::string> shots;
  for (int i = 1; i < argc; ++i) {
    if (Arg(argv[i], "--firmware", v)) firmware = v;
    else if (Arg(argv[i], "--music", v)) music_file = v;
    else if (Arg(argv[i], "--headless", v)) headless = true;
    else if (Arg(argv[i], "--frames", v)) frames = atoi(v.c_str());
    else if (Arg(argv[i], "--effect", v)) effect = atoi(v.c_str());
    else if (Arg(argv[i], "--shot", v)) {
      const size_t c = v.find(':');
      if (c != std::string::npos) shots[atoi(v.substr(0, c).c_str())] = v.substr(c + 1);
    }
  }

  vlm2::Engine eng;
  std::string err;
  const fs::path fw = firmware.empty() ? FindFirmware() : fs::u8path(firmware);
  const bool loaded = !fw.empty() && eng.Load(fw, err);
  if (!loaded) {
    if (fw.empty()) err = "no firmware: put the Samsung DVD-N501 update (nuon.zip) next to vlm2.exe";
    fprintf(stderr, "vlm2: %s\n", err.c_str());
    if (headless) return 1;
  }
  eng.rate = 48000;
  if (effect >= 0) eng.SetEffect(effect);
  else if (loaded) eng.SetEffect(int(SDL_rand(eng.EffectCount())));

  if (!music_file.empty()) music::StartTestFile(music_file);
  else music::StartLoopback();

  std::vector<uint8_t> rgb(size_t(vlm2::kViewW) * vlm2::kViewH * 3);
  std::vector<int16_t> buf;
  int made = 0;
  // one 60 Hz field: the music's share, the engine's field
  auto field = [&]() -> bool {
    music::Analyse(1.0 / 60);
    buf.resize(800 * 2);
    music::PullStereo(buf.data(), 800, 48000);
    eng.Push(buf.data(), 800);
    if (!eng.Field()) return false;
    ++made;
    return true;
  };

  if (headless) {
    if (frames < 0) frames = 200;
    while (made < frames) {
      if (!field()) continue;
      if (auto s = shots.find(made); s != shots.end()) {
        eng.PictureRgb(rgb.data());
        SaveBmp(fs::u8path(s->second), rgb.data(), vlm2::kViewW, vlm2::kViewH);
      }
    }
    printf("vlm2: %d frames, effect %d\n", made, eng.Effect());
    return 0;
  }

  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;
  SDL_Window* win = SDL_CreateWindow("VLM-2", 960, 720, SDL_WINDOW_RESIZABLE);
  SDL_Renderer* ren = SDL_CreateRenderer(win, nullptr);
  SDL_SetRenderVSync(ren, 1);
  SDL_SetRenderLogicalPresentation(ren, 640, 480, SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_Texture* tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, vlm2::kViewW,
                                       vlm2::kViewH);
  SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
  SDL_Gamepad* pad = nullptr;

  int auto_mode = 0;
  std::string toast;
  uint64_t toast_until = 0;
  auto say = [&](const std::string& s) { toast = s; toast_until = SDL_GetTicks() + 2500; };
  auto show_effect = [&]() {
    char b[64];
    snprintf(b, sizeof b, "EFFECT %d", eng.Effect());
    say(b);
  };
  auto step = [&](int d) {
    if (!loaded) return;
    const int n = eng.EffectCount();
    eng.SetEffect(((eng.Effect() + d) % n + n) % n);
    show_effect();
  };
  auto random = [&]() {
    if (!loaded) return;
    eng.SetEffect(int(SDL_rand(eng.EffectCount())));
    show_effect();
  };
  auto cycle_auto = [&]() {
    auto_mode = (auto_mode + 1) % 3;
    eng.SetAutoChange(auto_mode);
    say(kAutoNames[auto_mode]);
  };
  auto cycle_raq = [&]() {  // as the N501's runner: off -> RAQ 1 -> RAQ 2 -> off
    static const char* names[] = {"BEAT DETECTION OFF", "RAQ 1", "RAQ 2"};
    const int m = (eng.BeatMode() + 1) % 3;
    eng.SetBeatMode(m);
    say(names[m]);
  };
  if (loaded) show_effect();

  const uint64_t field_ns = SDL_NS_PER_SECOND / 60;
  uint64_t next = SDL_GetTicksNS();
  bool fullscreen = false, run = true;
  int last_effect = eng.Effect();
  while (run) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      switch (e.type) {
        case SDL_EVENT_QUIT: run = false; break;
        case SDL_EVENT_GAMEPAD_ADDED: if (!pad) pad = SDL_OpenGamepad(e.gdevice.which); break;
        case SDL_EVENT_GAMEPAD_REMOVED:
          if (pad && SDL_GetGamepadID(pad) == e.gdevice.which) { SDL_CloseGamepad(pad); pad = nullptr; }
          break;
        case SDL_EVENT_KEY_DOWN:
          switch (e.key.key) {
            case SDLK_ESCAPE: run = false; break;
            case SDLK_RIGHT: step(1); break;
            case SDLK_LEFT: step(-1); break;
            case SDLK_UP: step(10); break;
            case SDLK_DOWN: step(-10); break;
            case SDLK_R: case SDLK_SPACE: random(); break;
            case SDLK_A: case SDLK_RETURN: cycle_auto(); break;
            case SDLK_B: cycle_raq(); break;
            case SDLK_F11: fullscreen = !fullscreen; SDL_SetWindowFullscreen(win, fullscreen); break;
            default: break;
          }
          break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
          switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: step(1); break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: step(-1); break;
            case SDL_GAMEPAD_BUTTON_DPAD_UP: step(10); break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: step(-10); break;
            case SDL_GAMEPAD_BUTTON_NORTH: random(); break;
            case SDL_GAMEPAD_BUTTON_START: case SDL_GAMEPAD_BUTTON_SOUTH: cycle_auto(); break;
            case SDL_GAMEPAD_BUTTON_WEST: cycle_raq(); break;
            case SDL_GAMEPAD_BUTTON_BACK: run = false; break;
            default: break;
          }
          break;
        default: break;
      }
    }
    if (pad) {
      auto ax = [&](SDL_GamepadAxis a) { return int(SDL_GetGamepadAxis(pad, a)) / 256; };  // -128..127
      const int y = -ax(SDL_GAMEPAD_AXIS_LEFTY);  // up = positive
      eng.SetStick(ax(SDL_GAMEPAD_AXIS_LEFTX), y > 127 ? 127 : y);
    }

    // the fields due (VLM-2 keeps its own 60 Hz clock; a long stall skips ahead)
    const uint64_t now = SDL_GetTicksNS();
    if (now - next > SDL_NS_PER_SECOND / 4 && now > next) next = now;
    bool fresh = false;
    while (loaded && next <= now) {
      fresh |= field();
      next += field_ns;
    }
    if (eng.Effect() != last_effect) { last_effect = eng.Effect(); show_effect(); }
    if (fresh) {
      eng.PictureRgb(rgb.data());
      SDL_UpdateTexture(tex, nullptr, rgb.data(), vlm2::kViewW * 3);
    }

    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    if (loaded) SDL_RenderTexture(ren, tex, nullptr, nullptr);
    const uint64_t t = SDL_GetTicks();
    SDL_SetRenderDrawColor(ren, 255, 140, 220, 255);
    if (!loaded) {
      SDL_RenderDebugText(ren, 16, 220, "VLM-2 NEEDS THE SAMSUNG DVD-N501 FIRMWARE UPDATE");
      SDL_RenderDebugText(ren, 16, 236, "DOWNLOAD IT FROM www.nuon-dome.com/n501firmware.html");
      SDL_RenderDebugText(ren, 16, 252, "AND PUT THE ZIP NEXT TO vlm2.exe (NO NEED TO UNZIP IT)");
      SDL_RenderDebugText(ren, 16, 268, err.substr(0, 76).c_str());
    } else if (t < toast_until) {
      SDL_RenderDebugText(ren, 16, 456, toast.c_str());
    }
    SDL_RenderPresent(ren);
  }
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
