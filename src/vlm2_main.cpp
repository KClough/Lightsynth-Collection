// vlm2.exe: VLM-2 (Nuon, 2000) running natively (src/vlm2_engine) on the PC's music. Needs the player's Samsung
// DVD-N501 firmware update (the zip as downloaded, or the NUON.CD in it) or a flash dump: --firmware=<file>, else
// nuon.zip / NUON.CD / any zip or .cd holding it next to the exe, in game\, or Private\VLM2\ up the tree.
// Controls: left / right (d-pad, LB / RB) effect, up / down ten effects, Y / R random, Start / A auto change
// (off / power / 30 s), X / B beat detection (off / RAQ 1 / RAQ 2), left stick = VLM-2's stick, H high resolution /
// the N501's own pixels, D the N501's softening on / off, F 60 / 20 pictures a second, W widescreen (the picture
// reaches out to the window's sides) / 4:3, F11 fullscreen, Esc / Back quit.
// High resolution (src/vlm2_hd): the picture drawn at the window's size, up to --hd-max=<rows> (default 2160 on the
// GPU, 1080 on the CPU); --hd=0 starts with the N501's 176 x 120. Drawn on the GPU (src/vlm2_gpu, through SDL's GPU
// renderer's device) when it can, else on the CPU; --hd-cpu = the CPU. 60 a second (--fps=20 for the N501's 20): previews between its frames
// (HdRenderer::Preview); its frames themselves stay as they are.
// Tests: --headless --frames=N --music=<file> --effect=E --shot=F:<bmp> (F = frame, 20 a second) [--hd=WxH: the
// shots at that size].
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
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
#include "vlm2_hd.h"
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
  int frames = -1, effect = -1, hd_max = 0, hd_w = 0, hd_h = 0;
  bool hd_on = true, hd_cpu = false;
  int hd_steps = 3;  // 3: 60 pictures a second, 1: the N501's 20
  bool wide = true;  // in HD the picture fills the window's width (the N501's 4:3 reaching out to its sides)
  std::map<int, std::string> shots;
  for (int i = 1; i < argc; ++i) {
    if (Arg(argv[i], "--firmware", v)) firmware = v;
    else if (Arg(argv[i], "--music", v)) music_file = v;
    else if (Arg(argv[i], "--headless", v)) headless = true;
    else if (Arg(argv[i], "--frames", v)) frames = atoi(v.c_str());
    else if (Arg(argv[i], "--effect", v)) effect = atoi(v.c_str());
    else if (Arg(argv[i], "--hd-max", v)) hd_max = std::max(120, atoi(v.c_str()));
    else if (Arg(argv[i], "--hd-cpu", v)) hd_cpu = true;
    else if (Arg(argv[i], "--fps", v)) hd_steps = atoi(v.c_str()) == 20 ? 1 : 3;
    else if (Arg(argv[i], "--wide", v)) wide = v != "0";
    else if (Arg(argv[i], "--hd", v)) {
      if (v == "0") hd_on = false;
      else sscanf(v.c_str(), "%dx%d", &hd_w, &hd_h);
    }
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
  vlm2::HdRenderer hd;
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
    std::vector<uint8_t> rgba;
    if (hd_w > 0 && hd_h > 0) {
      if (!hd_cpu) hd.UseGpu(nullptr);
      hd.Configure(hd_w, hd_h);
      eng.SetHd(&hd, hd_steps);
      rgba.resize(size_t(hd_w) * hd_h * 4);
    }
    while (made < frames) {
      if (!field()) continue;
      if (auto s = shots.find(made); s != shots.end()) {
        if (!rgba.empty()) {
          hd.Rgba(rgba.data(), hd_w * 4);
          SDL_Surface* sf = SDL_CreateSurfaceFrom(hd_w, hd_h, SDL_PIXELFORMAT_RGBA32, rgba.data(), hd_w * 4);
          if (sf) { SDL_SaveBMP(sf, s->second.c_str()); SDL_DestroySurface(sf); }
        } else {
          eng.PictureRgb(rgb.data());
          SaveBmp(fs::u8path(s->second), rgb.data(), vlm2::kViewW, vlm2::kViewH);
        }
      }
    }
    printf("vlm2: %d frames, effect %d\n", made, eng.Effect());
    return 0;
  }

  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;
  SDL_Window* win = SDL_CreateWindow("VLM-2", 1280, 720, SDL_WINDOW_RESIZABLE);
  // SDL's GPU renderer (D3D12; DXIL shaders): its device draws the HD picture too, straight into a texture it shows
  SDL_Renderer* ren = nullptr;
  {
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_RENDERER_CREATE_WINDOW_POINTER, win);
    SDL_SetStringProperty(props, SDL_PROP_RENDERER_CREATE_NAME_STRING, "gpu");
    SDL_SetBooleanProperty(props, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_DXIL_BOOLEAN, true);
    if (!hd_cpu) ren = SDL_CreateRendererWithProperties(props);
    SDL_DestroyProperties(props);
  }
  if (!ren) ren = SDL_CreateRenderer(win, nullptr);
  SDL_SetRenderVSync(ren, 1);
  if (SDL_GPUDevice* dev = hd_cpu ? nullptr : SDL_GetGPURendererDevice(ren)) hd.UseGpu(dev);
  fprintf(stderr, "vlm2: renderer %s, HD picture on the %s\n", SDL_GetRendererName(ren), hd.OnGpu() ? "GPU" : "CPU");
  if (!hd_max) hd_max = hd.OnGpu() ? 2160 : 1080;
  SDL_GPUTexture* hd_gpu_tex = nullptr;  // what hd_tex wraps (GPU)
  SDL_Texture* tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, vlm2::kViewW,
                                       vlm2::kViewH);
  SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
  SDL_Texture* hd_tex = nullptr;  // the HD canvas, remade when its size changes
  bool diffuse = true;
  // The picture's place: 4:3 as big as fits the window - or, widescreen in HD, the window's whole width (up to 4:1).
  // In HD the canvas is that size (rows capped by --hd-max).
  SDL_FRect pic{};
  double hd_aspect = 0;
  auto place = [&]() {
    int ow = 0, oh = 0;
    SDL_GetRenderOutputSize(ren, &ow, &oh);
    const double aspect = hd_on && wide && oh > 0 ? std::clamp(double(ow) / oh, 4.0 / 3.0, 4.0) : 4.0 / 3.0;
    const float s = std::min(ow / float(aspect), float(oh));
    pic = {(ow - float(aspect) * s) / 2, (oh - s) / 2, float(aspect) * s, s};
    if (!hd_on) return;
    int h = std::min(int(pic.h), hd_max) & ~1;
    if (h < 120) h = 120;
    const int w = int(h * aspect) & ~1;
    if (hd.Width() != w || hd.Height() != h || hd_aspect != aspect) {
      hd_aspect = aspect;
      hd.Configure(w, h, aspect);
      if (hd_tex) SDL_DestroyTexture(hd_tex);
      hd_tex = nullptr;
      hd_gpu_tex = nullptr;
      if (!hd.OnGpu()) {
        hd_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, w, h);
        SDL_SetTextureScaleMode(hd_tex, SDL_SCALEMODE_LINEAR);
      }
    }
    eng.SetHd(&hd, hd_steps);
  };
  place();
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
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: place(); break;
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
            case SDLK_H:
              hd_on = !hd_on;
              if (!hd_on) eng.SetHd(nullptr);
              place();
              say(hd_on ? "HIGH RESOLUTION" : "THE N501'S OWN PIXELS");
              break;
            case SDLK_W:
              wide = !wide;
              place();
              say(wide ? "WIDESCREEN" : "4:3, AS THE N501");
              break;
            case SDLK_F:
              hd_steps = hd_steps == 3 ? 1 : 3;
              if (hd_on) eng.SetHd(&hd, hd_steps);
              say(hd_steps == 3 ? "60 PICTURES A SECOND" : "20 PICTURES A SECOND, AS THE N501");
              break;
            case SDLK_D:
              diffuse = !diffuse;
              hd.SetDiffuse(diffuse);
              say(diffuse ? "SOFTENING AS THE N501" : "SHARP TRAILS");
              break;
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
    bool fresh = false, fresh_hd = false;
    while (loaded && next <= now) {
      fresh |= field();
      fresh_hd |= eng.HdFresh();
      next += field_ns;
    }
    if (eng.Effect() != last_effect) { last_effect = eng.Effect(); show_effect(); }
    if (fresh_hd && hd_on && hd.OnGpu()) {
      SDL_GPUTexture* t = hd.GpuPicture();
      if (t && t != hd_gpu_tex) {  // a new size: wrap the GPU's texture for the renderer
        if (hd_tex) SDL_DestroyTexture(hd_tex);
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_RGBA32);
        SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, SDL_TEXTUREACCESS_STATIC);
        SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, hd.Width());
        SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, hd.Height());
        SDL_SetPointerProperty(props, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, t);
        hd_tex = SDL_CreateTextureWithProperties(ren, props);
        SDL_DestroyProperties(props);
        if (hd_tex) SDL_SetTextureScaleMode(hd_tex, SDL_SCALEMODE_LINEAR);
        else fprintf(stderr, "vlm2: wrapping the GPU picture: %s\n", SDL_GetError());
        hd_gpu_tex = t;
      }
    } else if (fresh_hd && hd_on && hd_tex) {
      void* px = nullptr;
      int pitch = 0;
      if (SDL_LockTexture(hd_tex, nullptr, &px, &pitch)) {
        hd.Rgba(static_cast<uint8_t*>(px), pitch);
        SDL_UnlockTexture(hd_tex);
      }
    } else if (fresh && !hd_on) {
      eng.PictureRgb(rgb.data());
      SDL_UpdateTexture(tex, nullptr, rgb.data(), vlm2::kViewW * 3);
    }

    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    if (loaded) SDL_RenderTexture(ren, hd_on && hd_tex ? hd_tex : tex, nullptr, &pic);
    const uint64_t t = SDL_GetTicks();
    // text on a 480-row grid over the picture
    const float ts = pic.h / 480;
    SDL_SetRenderScale(ren, ts, ts);
    const float tx = pic.x / ts, ty = pic.y / ts;
    SDL_SetRenderDrawColor(ren, 255, 140, 220, 255);
    if (!loaded) {
      SDL_RenderDebugText(ren, tx + 16, ty + 220, "VLM-2 NEEDS THE SAMSUNG DVD-N501 FIRMWARE UPDATE");
      SDL_RenderDebugText(ren, tx + 16, ty + 236, "DOWNLOAD IT FROM www.nuon-dome.com/n501firmware.html");
      SDL_RenderDebugText(ren, tx + 16, ty + 252, "AND PUT THE ZIP NEXT TO vlm2.exe (NO NEED TO UNZIP IT)");
      SDL_RenderDebugText(ren, tx + 16, ty + 268, err.substr(0, 76).c_str());
    } else if (t < toast_until) {
      SDL_RenderDebugText(ren, tx + 16, ty + 456, toast.c_str());
    }
    SDL_SetRenderScale(ren, 1, 1);
    SDL_RenderPresent(ren);
  }
  if (hd_tex) SDL_DestroyTexture(hd_tex);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
