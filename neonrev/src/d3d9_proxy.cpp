// d3d9_proxy.cpp - Neon Rev: Neon, the light-synth engine inside Gridrunner Revolution (Steam app 27810, Llamasoft
// 2010), run alone - its own light-synth scenes, no game - following whatever music the PC plays, steered with a pad.
// Bring your own Revolution: nothing of the game is in this repository; this DLL goes next to the user's
// GridRunnerRev_PC.exe (as d3d9.dll) only while Neon Rev runs - start_neonrev.bat / the launcher put it there and
// put back what was there before when the game closes.
//
// From the Gridrunner Collection's Revolution helper (C:\Gridrunner src/grrev/d3d9_proxy.cpp, itself from the Tempest
// Collection's Space Giraffe helper), cut down to Neon (handed over 2026-12-05). How every piece was found: NOTES.md
// in this folder. In short: Neon's start-up runs, the game's title logic is skipped, only Neon's own render targets
// reach the screen, the game's soundtrack is silenced, our 20-band music analysis feeds the band history and drives
// each chain's colour gains, the pad changes scenes and steers the scenes' feedback (MIXER) layers.
//
// Built 32-bit as d3d9.dll (neonrev/build.bat -> neonrev/build/d3d9.dll). It forwards Direct3D 9 to the system DLL.
// The exe is Steam-DRM wrapped: nothing patched on disk; code is patched in memory once it is decrypted.
// Settings: neonrev.txt next to the game's exe (key = value lines; written with the defaults when missing), re-read
// when it changes; the settings menu (Back / Esc: lsmenu.cpp, drawn over the frame - MenuFrame) writes it:
//   neon_music = 60   (how strongly the scenes follow the music, 0-200 %)
//   neon_steer = 100  (how fast the sticks fly through the scene, 0-1000 %)
//   auto_change = off (timer: a new scene every auto_seconds = 60 of music; auto_order = random | next)
//   show_scene = 1    (the scene's number on screen when it changes)
//   menu_at = 0       (tests: the menu opens, every section, this many seconds after the first frame)
//   borderless = 1    (window without a frame covering the monitor; 0 = the game's own mode)
//   vsync = 1         (present once per display refresh; 0 = as fast as possible; -1 = the game's)
//   max_fps = 60      (frame cap; 0 = none - the engine steps once a frame)
//   hide_button = 6   (a pad button the game never sees - Back; -1 = none)
//   loopback = 1      (the engine's own capture hears what the PC plays, not the microphone)
//   sony_layout = 1   (a PlayStation pad read as an Xbox pad)
//   pad_blocks_mouse = 1 (no mouse input / pointer while a pad is in use)
//   input_log = 0     (1: log each pad button press with its index)
//   dpi_aware = 1
//   dump_image = 0    (investigation modes - see NOTES.md: 8 scene stepping + state dumps, 10 stick test, 11 music
//                     pulse, 12 / 15 parameter tests, 13 composite probe + frame capture, 14 composite constants)
//   neon_ox = <path>  (investigation: the Xbox 360 dashboard's modules.ox handed to the engine instead - NOTES.md)
// Controls (first pad): RB / d-pad right = next scene, LB / d-pad left = previous, d-pad up / down = ten on / back
// (repeating while held); right stick up / down = fly in / out, left / right = turn; left stick = drift; Y (or R) = a
// random scene; Back (or Esc) = the settings menu. B / Start / L3 / R3 are kept from the game (nothing to pause). A and X reach the game: Neon's own pad play (button timers some
// scenes' mod programs read - each scene its own way, many none).
// Steam Deck / Proton: launch option  WINEDLLOVERRIDES="d3d9=n,b" %command%
// Log: neonrev.log next to the exe.
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include <mmsystem.h>
#include <dsound.h>
#include <mmdeviceapi.h>
#include <audioclient.h>

#include <intrin.h>
#include <tlhelp32.h>

#include <cctype>
#include <cstdarg>
#include <unordered_set>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>
#include <algorithm>
#include <complex>

#include "lsmenu.h"
#include "nr_pixfont.h"
#include "nr_settings.h"
#include "../../src/show_pad.h"   // (the Lightshow's stick block: the collection's show_pad.cpp, built in)

namespace {

HMODULE g_real = nullptr;
FILE* g_log = nullptr;

int g_borderless = 1;
int g_vsync = 1;
int g_dpi_aware = 1;
int g_max_fps = 60;   // (the game steps once a frame: faster above 60 - owner)
int g_esc_button = 1;    // the pad button that presses Esc instead (DirectInput index: B on an Xbox pad); -1 = none
int g_hide_button = 6;   // a pad button the game doesn't see (Back: the launcher's menu); -1 = none
int g_loopback = 1;      // the music visualiser hears what the PC plays (WASAPI loopback), not the microphone
extern volatile LONG g_music_steps;   // (investigation, dump_image 11)
int g_neon_music = 60;   // Neon PC: how strongly the scenes follow the music, in % (neon_music)
int g_neon_steer_pct = 100;   // Neon PC: how fast the sticks fly, in % (neon_steer)
bool g_neon = true;   // Neon's scenes alone, no game (always: this is Neon Rev)
char g_neon_ox[MAX_PATH] = "";   // (investigation: another modules.ox handed to Neon's LoadModules; empty = the game's)
int g_sony_layout = 1;   // PlayStation pads rearranged into the Xbox layout the game expects
int g_crisp_sprites = 0;   // (the game helper's nearest-pixel sprites: always off here)
int g_pad_blocks_mouse = 1;   // no mouse input to the game while a pad is in use
int g_input_log = 0;     // log each pad button press (its index; 1 to find a pad's numbers)
int g_dump_image = 0;    // investigation: dump the decrypted exe image + log the pad's callers / properties
int g_auto_timer = 0;    // auto_change = timer: a new scene every g_auto_seconds of music
int g_auto_seconds = 60;
int g_auto_random = 1;   // auto_order: random / next
int g_show_scene = 1;    // the scene's number on screen when it changes
int g_view_test = 0;    // (tests: the 3D turned in phases by time, no pad)
int g_test_scene = 5;   // (tests: dump_image 10's scene)
int g_menu_at = 0;      // (tests: open the menu, every section, this many seconds after the first frame)
int g_show_probe = 0;    // (tests: every N s the back buffer saved as grrev_shot_*.bmp, the scene and the steering logged)

HWND g_window = nullptr;

LARGE_INTEGER g_freq{}, g_start{};   // (log lines: seconds since the helper loaded)

void Log(const char* fmt, ...) {
  if (!g_log) return;
  LARGE_INTEGER now;
  QueryPerformanceCounter(&now);
  std::fprintf(g_log, "%7.2f ", g_freq.QuadPart ? double(now.QuadPart - g_start.QuadPart) / double(g_freq.QuadPart) : 0.0);
  va_list ap;
  va_start(ap, fmt);
  std::vfprintf(g_log, fmt, ap);
  va_end(ap);
  std::fflush(g_log);
}

std::wstring ExeDir() {
  wchar_t path[MAX_PATH];
  GetModuleFileNameW(nullptr, path, MAX_PATH);
  if (wchar_t* slash = wcsrchr(path, L'\\')) slash[1] = 0;
  return path;
}

// The Lightshow (2026-12-06): the launcher writes neonrev_show.txt beside the game before asking Steam for it -
//   launcher = <pid>  pos = X,Y  size = W,H  pad = <its stick block's name>
// Then Neon Rev is a showcase: its window that size at that place (on a screen behind the show, captured there), not
// activated, out of the taskbar; no menu, no text, no pad or keys; the block's right stick flies and turns; a random
// scene at the start, a new one each time it has been off air a while, and every 30 s on air (not while held). It
// closes itself if the launcher is gone. Only while that launcher runs (a file left by a cut-short show is ignored).
bool g_show = false;
DWORD g_show_launcher = 0;
POINT g_show_pos{};
int g_show_w = 1280, g_show_h = 720;
std::string g_show_pad;
float g_show_rx = 0, g_show_ry = 0;   // the block's right stick while on air

bool ProcessAlive(DWORD pid) {
  const HANDLE h = pid ? OpenProcess(SYNCHRONIZE, FALSE, pid) : nullptr;
  if (!h) return false;
  const bool alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
  CloseHandle(h);
  return alive;
}

void ReadShowConfig() {
  FILE* f = _wfopen((ExeDir() + L"neonrev_show.txt").c_str(), L"r");
  if (!f) return;
  char line[256], name[200];
  bool pos = false;
  while (std::fgets(line, sizeof line, f)) {
    unsigned long pid = 0;
    long x = 0, y = 0;
    if (std::sscanf(line, " launcher = %lu", &pid) == 1) g_show_launcher = pid;
    else if (std::sscanf(line, " pos = %ld , %ld", &x, &y) == 2) g_show_pos = {x, y}, pos = true;
    else if (std::sscanf(line, " size = %ld , %ld", &x, &y) == 2 && x > 0 && y > 0) g_show_w = int(x), g_show_h = int(y);
    else if (std::sscanf(line, " pad = %199s", name) == 1) g_show_pad = name;
  }
  std::fclose(f);
  g_show = pos && ProcessAlive(g_show_launcher);
}

void LoadSettings() {
  FILE* f = _wfopen((ExeDir() + L"neonrev.txt").c_str(), L"r");
  if (f) {
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
      char key[64] = {}, val[128] = {};
      if (line[0] == '#' || std::sscanf(line, " %63[a-z_] = %127s", key, val) != 2) continue;
      if (!std::strcmp(key, "borderless")) g_borderless = std::atoi(val);
      else if (!std::strcmp(key, "vsync")) g_vsync = std::atoi(val);
      else if (!std::strcmp(key, "dpi_aware")) g_dpi_aware = std::atoi(val);
      else if (!std::strcmp(key, "max_fps")) g_max_fps = std::atoi(val);
      else if (!std::strcmp(key, "hide_button")) g_hide_button = std::atoi(val);
      else if (!std::strcmp(key, "input_log")) g_input_log = std::atoi(val);
      else if (!std::strcmp(key, "pad_blocks_mouse")) g_pad_blocks_mouse = std::atoi(val);
      else if (!std::strcmp(key, "sony_layout")) g_sony_layout = std::atoi(val);
      else if (!std::strcmp(key, "loopback")) g_loopback = std::atoi(val);
      else if (!std::strcmp(key, "dump_image")) g_dump_image = std::atoi(val);
      else if (!std::strcmp(key, "neon_music")) g_neon_music = std::max(0, std::min(200, std::atoi(val)));
      else if (!std::strcmp(key, "neon_steer")) g_neon_steer_pct = std::max(0, std::min(1000, std::atoi(val)));
      else if (!std::strcmp(key, "neon_ox")) std::snprintf(g_neon_ox, sizeof g_neon_ox, "%s", val);
      else if (!std::strcmp(key, "auto_change")) g_auto_timer = !std::strcmp(val, "timer");
      else if (!std::strcmp(key, "auto_seconds")) g_auto_seconds = std::max(10, std::atoi(val));
      else if (!std::strcmp(key, "auto_order")) g_auto_random = std::strcmp(val, "next") != 0;
      else if (!std::strcmp(key, "show_scene")) g_show_scene = std::atoi(val);
      else if (!std::strcmp(key, "menu_at")) g_menu_at = std::atoi(val);
      else if (!std::strcmp(key, "test_scene")) g_test_scene = std::atoi(val);
      else if (!std::strcmp(key, "view_test")) g_view_test = std::atoi(val);
      else if (!std::strcmp(key, "show_probe")) g_show_probe = std::atoi(val);
    }
    std::fclose(f);
  }
  g_esc_button = -1;   // (no menus to back out of)
  if (g_show) {   // (the Lightshow: paced by our cap, never the menu's tests)
    if (g_max_fps <= 0 || g_max_fps > 60) g_max_fps = 60;
    g_menu_at = 0;
  }
  Log("settings%s: borderless %d, vsync %d, dpi_aware %d, max_fps %d, hide_button %d, input_log %d, loopback %d, "
      "dump_image %d, neon_music %d, neon_steer %d, sony_layout %d, pad_blocks_mouse %d, auto %s %d s %s, "
      "show_scene %d\n",
      f ? "" : " (no neonrev.txt: defaults)", g_borderless, g_vsync, g_dpi_aware, g_max_fps, g_hide_button,
      g_input_log, g_loopback, g_dump_image, g_neon_music, g_neon_steer_pct, g_sony_layout, g_pad_blocks_mouse,
      g_auto_timer ? "timer" : "off", g_auto_seconds, g_auto_random ? "random" : "next", g_show_scene);
}

// The settings again whenever neonrev.txt changes (the launcher writes it when its Neon Rev settings
// change - our menu over the game: applied as it resumes). Display settings (borderless, vsync, dpi) take effect only
// at the game's next start; the controls ones at once.
DWORD WINAPI SettingsWatchThread(void*) {
  const std::wstring path = ExeDir() + L"neonrev.txt";
  FILETIME last{};
  WIN32_FILE_ATTRIBUTE_DATA a{};
  if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) last = a.ftLastWriteTime;
  for (;;) {
    Sleep(500);
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) continue;
    if (CompareFileTime(&a.ftLastWriteTime, &last) == 0) continue;
    last = a.ftLastWriteTime;
    Sleep(100);   // (the writer done)
    Log("neonrev.txt changed: settings read again\n");
    nr_settings::Load(path);   // (the menu shows the file as it is now)
    LoadSettings();
  }
}

// A d3d9.dll of ours left behind (2026-12-11, reported with the Gridrunner Collection's helper in the game folder: the
// launcher's put-back didn't happen, so every later start of Revolution - from Steam, from the Gridrunner Collection -
// was Neon Rev). The swap's markers (d3d9.dll.before-neonrev = the folder's own DLL, -none = there was none) are still
// there, but nobody owns the run: no live launcher in neonrev_launcher.txt / neonrev_show.txt, no start_neonrev.bat
// (neonrev_bat.txt). Then we put the folder back ourselves - a DLL in use can be renamed, so ours goes aside as
// d3d9.dll.neonrev-old and the kept one returns as d3d9.dll - and this run is the game as it would have been: through
// the folder's own DLL (loaded from a copy, d3d9.dll.neonrev-chain: the loader would hand back us for d3d9.dll's
// path) or the system's. The two side files stay in use until the game ends; the launcher removes them later.
bool g_plain = false;      // a leftover's run: no Neon Rev, every call forwarded
HMODULE g_chain = nullptr;  // the folder's own d3d9.dll (the Gridrunner Collection's helper), when there was one

bool FileThere(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

// Written in the last 20 s. The launcher writes neonrev_launcher.txt again every 2 s while the run is its own: on the
// Steam Deck the game runs in Steam's Proton prefix for it, where the launcher's process id means nothing (2026-12-12:
// every Deck run was taken for a leftover - the Gridrunner Collection's helper put back, the plain game ran).
bool FileFresh(const std::wstring& path) {
  WIN32_FILE_ATTRIBUTE_DATA a{};
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) return false;
  FILETIME now{};
  GetSystemTimeAsFileTime(&now);
  const auto ticks = [](const FILETIME& t) { return (uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
  const int64_t age = int64_t(ticks(now) - ticks(a.ftLastWriteTime));   // 100 ns
  return age > -50000000ll && age < 200000000ll;   // (5 s of clock slack the other way)
}

bool LauncherFileAlive(const std::wstring& path, const char* fmt) {
  FILE* f = _wfopen(path.c_str(), L"r");
  if (!f) return false;
  char line[256];
  unsigned long pid = 0;
  while (!pid && std::fgets(line, sizeof line, f))
    if (std::sscanf(line, fmt, &pid) != 1) pid = 0;
  std::fclose(f);
  return pid && (ProcessAlive(DWORD(pid)) || FileFresh(path));
}

void RepairLeftover() {
  const std::wstring dir = ExeDir(), live = dir + L"d3d9.dll", kept = live + L".before-neonrev",
                     none = kept + L"-none", old = live + L".neonrev-old", chain = live + L".neonrev-chain";
  const bool have_kept = FileThere(kept), have_none = FileThere(none);
  if (!have_kept && !have_none) return;   // (no swap: put here by hand - ours to run)
  if (FileThere(dir + L"neonrev_bat.txt") || LauncherFileAlive(dir + L"neonrev_launcher.txt", " %lu") ||
      LauncherFileAlive(dir + L"neonrev_show.txt", " launcher = %lu"))
    return;   // (a run someone will put back)
  DeleteFileW(old.c_str());   // (an earlier repair's, no longer in use)
  DeleteFileW(chain.c_str());
  if (!MoveFileExW(live.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) {
    Log("leftover: could not move our d3d9.dll aside (error %lu) - Neon Rev as usual\n", GetLastError());
    return;
  }
  if (have_kept) {
    if (!MoveFileExW(kept.c_str(), live.c_str(), MOVEFILE_REPLACE_EXISTING)) {
      Log("leftover: could not put d3d9.dll.before-neonrev back (error %lu) - Neon Rev as usual\n", GetLastError());
      MoveFileExW(old.c_str(), live.c_str(), MOVEFILE_REPLACE_EXISTING);
      return;
    }
    if (CopyFileW(live.c_str(), chain.c_str(), FALSE)) g_chain = LoadLibraryW(chain.c_str());
    Log("leftover: the game folder's own d3d9.dll put back; this run through it: %s\n", g_chain ? "yes" : "no (system's)");
  } else {
    DeleteFileW(none.c_str());
    Log("leftover: the game folder put back (it had no d3d9.dll); this run: the system's\n");
  }
  DeleteFileW((dir + L"neonrev_launcher.txt").c_str());
  DeleteFileW((dir + L"neonrev_show.txt").c_str());
  g_plain = true;
}

HMODULE Real() {
  if (!g_real && g_chain) g_real = g_chain;
  if (!g_real) {
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);   // 32-bit process: SysWOW64
    g_real = LoadLibraryW((std::wstring(sys) + L"\\d3d9.dll").c_str());
    if (!g_real) Log("real d3d9.dll not loaded (error %lu)\n", GetLastError());
  }
  return g_real;
}

// ---- Direct3D ----

void** Vtbl(void* com) { return *static_cast<void***>(com); }

void PatchVtbl(void* com, int index, void* hook, void** real) {
  void** v = Vtbl(com);
  if (v[index] == hook) return;
  DWORD old = 0;
  VirtualProtect(&v[index], sizeof(void*), PAGE_READWRITE, &old);
  *real = v[index];
  v[index] = hook;
  VirtualProtect(&v[index], sizeof(void*), old, &old);
}

RECT MonitorRect(HWND w) {
  MONITORINFO mi{sizeof(mi)};
  GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTOPRIMARY), &mi);
  return mi.rcMonitor;
}

void LogParams(const char* what, const D3DPRESENT_PARAMETERS* p) {
  Log("%s: %ux%u fmt %d count %u ms %d swap %d win %p windowed %d depth %d/%d flags %lx rate %u interval %x\n", what,
      p->BackBufferWidth, p->BackBufferHeight, p->BackBufferFormat, p->BackBufferCount, p->MultiSampleType,
      p->SwapEffect, p->hDeviceWindow, p->Windowed, p->EnableAutoDepthStencil, p->AutoDepthStencilFormat, p->Flags,
      p->FullScreen_RefreshRateInHz, p->PresentationInterval);
}

void Adjust(D3DPRESENT_PARAMETERS* p, HWND focus) {
  HWND w = p->hDeviceWindow ? p->hDeviceWindow : focus;
  if (w) g_window = w;
  if (g_show && g_window) {   // the Lightshow: behind the show, not activated, not in the taskbar
    SetWindowLongA(g_window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    SetWindowLongA(g_window, GWL_EXSTYLE, WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE);
    SetWindowPos(g_window, HWND_BOTTOM, g_show_pos.x, g_show_pos.y, g_show_w, g_show_h,
                 SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOACTIVATE);
    p->Windowed = TRUE;
    p->FullScreen_RefreshRateInHz = 0;
    p->BackBufferWidth = UINT(g_show_w);
    p->BackBufferHeight = UINT(g_show_h);
    Log("showcase: window %dx%d at %ld,%ld\n", g_show_w, g_show_h, g_show_pos.x, g_show_pos.y);
  } else if (g_borderless && g_window) {
    const RECT m = MonitorRect(g_window);
    SetWindowLongA(g_window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    SetWindowLongA(g_window, GWL_EXSTYLE, 0);
    SetWindowPos(g_window, HWND_TOP, m.left, m.top, m.right - m.left, m.bottom - m.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    // To the front: started by Steam, the game is not the foreground program (the launcher allows any to take it).
    const BOOL front = SetForegroundWindow(g_window);
    Log("to the front: %s\n", front ? "ok" : "refused");
    p->Windowed = TRUE;
    p->FullScreen_RefreshRateInHz = 0;
    // The picture at the window's own size (the game may ask for a mode the monitor doesn't have).
    p->BackBufferWidth = UINT(m.right - m.left);
    p->BackBufferHeight = UINT(m.bottom - m.top);
    Log("borderless: window %ldx%ld at %ld,%ld\n", m.right - m.left, m.bottom - m.top, m.left, m.top);
  }
  if (g_vsync >= 0) p->PresentationInterval = g_vsync ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
  // (the Lightshow: no wait on a display it isn't on - our frame cap paces it; LoadSettings keeps max_fps > 0 there)
  if (g_show) p->PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
}

using ResetFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
using CreateDeviceFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3D9*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS*,
                                                   IDirect3DDevice9**);
ResetFn g_reset = nullptr;
PresentFn g_present = nullptr;
CreateDeviceFn g_create = nullptr;

// Logged every 5 s: textures made, render targets switched, the frames' own work time (before the cap's wait).
// (2026-12-01, "preparing graphics" seemed slow with the cap: the game spends ONE frame of ~7.3 s on it, as it was
// too - borderless 0 / vsync -1 / max_fps 0 measured the same - then the title at ~10 s; the cap only waits when a
// frame is quicker than 1/60 s. A minute-long load seen once was a cold start.)
int g_textures = 0, g_rt_switches = 0;
using CreateTextureFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL,
                                                    IDirect3DTexture9**, HANDLE*);
using SetRenderTargetFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD, IDirect3DSurface9*);
CreateTextureFn g_create_texture = nullptr;
SetRenderTargetFn g_set_rt = nullptr;
// ---- audit (owner 2026-12-01: "any effects missing that I'm not picking up on"): every failed Direct3D call the
// game makes - the first 3 of each logged with the error, counts in the 5 s line. A refused texture, render target,
// shader or draw = something not shown.
struct FailCount {
  const char* name;
  int count;
};
FailCount g_fails[24];
int g_fail_kinds = 0, g_fails_new = 0;
HRESULT Check(const char* name, HRESULT hr) {
  if (SUCCEEDED(hr)) return hr;
  int i = 0;
  for (; i < g_fail_kinds && std::strcmp(g_fails[i].name, name) != 0; ++i) {}
  if (i == g_fail_kinds && g_fail_kinds < 24) g_fails[g_fail_kinds++] = {name, 0};
  if (i < 24 && ++g_fails[i].count <= 3) Log("FAILED: %s -> %08lx\n", name, hr);
  ++g_fails_new;
  return hr;
}
std::string FailSummary() {
  std::string out;
  for (int i = 0; i < g_fail_kinds; ++i) out += std::string(out.empty() ? "" : ", ") + g_fails[i].name + " x" +
                                                std::to_string(g_fails[i].count);
  return out;
}

// ---- One frame's drawing, logged (investigation, dump_image = 5: F10 in the game; the next frame is logged whole,
// its textures saved as grrev_tex_*.bmp and the frame as grrev_shot_*.bmp; F11 switches crisp_sprites):
// render targets (size), textures bound (size, ours = a render target), filters, draws, StretchRects, shaders.
bool g_cap = false;
int g_cap_lines = 0;
void CapLog(const char* fmt, ...) {
  if (!g_cap || ++g_cap_lines > 4000) return;
  char buf[512];
  va_list a;
  va_start(a, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, a);
  va_end(a);
  Log("cap %s", buf);
}
std::string SurfDesc(IDirect3DSurface9* s) {
  if (!s) return "null";
  D3DSURFACE_DESC d{};
  if (FAILED(s->GetDesc(&d))) return "?";
  char b[64];
  std::snprintf(b, sizeof b, "%ux%u f%d u%lx", d.Width, d.Height, d.Format, d.Usage);
  return b;
}
std::string TexDesc(IDirect3DBaseTexture9* t) {
  if (!t) return "null";
  char b[96];
  if (t->GetType() == D3DRTYPE_TEXTURE) {
    D3DSURFACE_DESC d{};
    static_cast<IDirect3DTexture9*>(t)->GetLevelDesc(0, &d);
    std::snprintf(b, sizeof b, "%p %ux%u f%d u%lx lv%lu", static_cast<void*>(t), d.Width, d.Height, d.Format, d.Usage,
                  t->GetLevelCount());
  } else {
    std::snprintf(b, sizeof b, "%p type %d", static_cast<void*>(t), t->GetType());
  }
  return b;
}

// ---- Crisp sprites (crisp_sprites; owner 2026-12-04: "a kind of ugly filter on sprites to smooth them out ...
// have them in their crispy glory as an option"). The game samples its textures with linear filtering. It binds
// them mostly without SetTexture (a frame logged with F10: ~875 draws, no SetTexture / SetSamplerState - state
// blocks), so the filter is set at each draw: the texture really bound on stages 0 and 1 (GetTexture); one of its
// own (not a render target: sprites - mostly point sprites -, fonts, pictures) is drawn with POINT MIN / MAG, the
// game's values put back after the draw. Its render targets (512x512: glow, trails, the screen's effects) keep
// their filtering. A first try at SetTexture only made the text crisp (owner: "the ship and sheep ... still
// appear bilinear filtered").
std::unordered_set<void*> g_rt_textures;   // the game's render-target textures
std::vector<void*> g_rt_order;   // (investigation: the same, in creation order)
using SetTextureFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD, IDirect3DBaseTexture9*);   // 65
using SetSamplerFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD, D3DSAMPLERSTATETYPE, DWORD);  // 69
SetTextureFn g_set_texture = nullptr;
SetSamplerFn g_set_sampler = nullptr;

struct CrispDraw {
  IDirect3DDevice9* dev;
  bool changed[2] = {};
  DWORD saved[2][2] = {};
  explicit CrispDraw(IDirect3DDevice9* d) : dev(d) {
    if (!g_crisp_sprites || !g_set_sampler) return;
    for (DWORD st = 0; st < 2; ++st) {
      IDirect3DBaseTexture9* t = nullptr;
      if (FAILED(dev->GetTexture(st, &t)) || !t) continue;
      const bool rt = g_rt_textures.count(t) != 0;
      t->Release();
      if (rt) continue;
      if (FAILED(dev->GetSamplerState(st, D3DSAMP_MAGFILTER, &saved[st][0]))) saved[st][0] = D3DTEXF_LINEAR;
      if (FAILED(dev->GetSamplerState(st, D3DSAMP_MINFILTER, &saved[st][1]))) saved[st][1] = D3DTEXF_LINEAR;
      if (saved[st][0] == D3DTEXF_POINT && saved[st][1] == D3DTEXF_POINT) continue;
      g_set_sampler(dev, st, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
      g_set_sampler(dev, st, D3DSAMP_MINFILTER, D3DTEXF_POINT);
      changed[st] = true;
    }
  }
  ~CrispDraw() {
    for (DWORD st = 0; st < 2; ++st) {
      if (!changed[st]) continue;
      g_set_sampler(dev, st, D3DSAMP_MAGFILTER, saved[st][0]);
      g_set_sampler(dev, st, D3DSAMP_MINFILTER, saved[st][1]);
    }
  }
};
void LogStackCallers(const char* what);
HRESULT STDMETHODCALLTYPE HookSetTexture(IDirect3DDevice9* dev, DWORD stage, IDirect3DBaseTexture9* tex) {
  if (g_cap) CapLog("  tex %lu %s\n", stage, TexDesc(tex).c_str());
  if (g_dump_image == 9 && tex && tex->GetType() == D3DRTYPE_TEXTURE) {   // (investigation: who draws the title logo)
    static int logged = 0;
    D3DSURFACE_DESC d{};
    if (logged < 3 && SUCCEEDED(static_cast<IDirect3DTexture9*>(tex)->GetLevelDesc(0, &d)) && d.Height == 256 &&
        (d.Width == 1084 || d.Width == 2048)) {
      ++logged;
      LogStackCallers("logo SetTexture");
    }
  }
  return g_set_texture(dev, stage, tex);
}
HRESULT STDMETHODCALLTYPE HookSetSampler(IDirect3DDevice9* dev, DWORD stage, D3DSAMPLERSTATETYPE type, DWORD value) {
  if (g_cap && (type == D3DSAMP_MAGFILTER || type == D3DSAMP_MINFILTER))
    CapLog("  filter %lu %s %lu\n", stage, type == D3DSAMP_MAGFILTER ? "mag" : "min", value);
  return g_set_sampler(dev, stage, type, value);
}
// (capture: each texture of its own the frame draws, saved once as grrev_tex_<address>.bmp in the game's folder -
// level 0, A8R8G8B8 / X8R8G8B8 only; the alpha kept in a 32-bit BMP)
std::unordered_set<void*> g_tex_dumped;
void DumpTexture(IDirect3DBaseTexture9* base) {
  if (!base || base->GetType() != D3DRTYPE_TEXTURE || g_rt_textures.count(base) || !g_tex_dumped.insert(base).second) return;
  auto* t = static_cast<IDirect3DTexture9*>(base);
  D3DSURFACE_DESC d{};
  if (FAILED(t->GetLevelDesc(0, &d)) || (d.Format != D3DFMT_A8R8G8B8 && d.Format != D3DFMT_X8R8G8B8)) return;
  D3DLOCKED_RECT lr{};
  if (FAILED(t->LockRect(0, &lr, nullptr, D3DLOCK_READONLY))) {
    Log("cap (texture %p: not lockable)\n", static_cast<void*>(base));
    return;
  }
  wchar_t name[64];
  std::swprintf(name, 64, L"grrev_tex_%p.bmp", static_cast<void*>(base));
  if (FILE* f = _wfopen((ExeDir() + name).c_str(), L"wb")) {
    const DWORD row = d.Width * 4, size = row * d.Height;
    BITMAPFILEHEADER fh{};
    BITMAPINFOHEADER ih{};
    fh.bfType = 0x4d42;
    fh.bfOffBits = sizeof fh + sizeof ih;
    fh.bfSize = fh.bfOffBits + size;
    ih.biSize = sizeof ih;
    ih.biWidth = static_cast<LONG>(d.Width);
    ih.biHeight = -static_cast<LONG>(d.Height);
    ih.biPlanes = 1;
    ih.biBitCount = 32;
    std::fwrite(&fh, sizeof fh, 1, f);
    std::fwrite(&ih, sizeof ih, 1, f);
    for (UINT y = 0; y < d.Height; ++y) std::fwrite(static_cast<BYTE*>(lr.pBits) + y * lr.Pitch, row, 1, f);
    std::fclose(f);
  }
  t->UnlockRect(0);
}
// (investigation, dump_image = 4: the pictures copied into its video-memory textures - UpdateTexture /
// UpdateSurface from a readable copy - saved as grrev_upd_<n>_<w>x<h>.bmp)
void SaveSurfaceBmp(IDirect3DSurface9* src, const wchar_t* tag) {
  D3DSURFACE_DESC d{};
  if (!src || FAILED(src->GetDesc(&d))) return;
  if (d.Format != D3DFMT_A8R8G8B8 && d.Format != D3DFMT_X8R8G8B8) {
    Log("upd: %ux%u format %d (not saved)\n", d.Width, d.Height, d.Format);
    return;
  }
  D3DLOCKED_RECT lr{};
  if (FAILED(src->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
    Log("upd: %ux%u not lockable\n", d.Width, d.Height);
    return;
  }
  static int n = 0;
  wchar_t name[96];
  std::swprintf(name, 96, L"grrev_upd_%02d_%ux%u%s.bmp", n++, d.Width, d.Height, tag);
  if (FILE* f = _wfopen((ExeDir() + name).c_str(), L"wb")) {
    const DWORD row = d.Width * 4, size = row * d.Height;
    BITMAPFILEHEADER fh{};
    BITMAPINFOHEADER ih{};
    fh.bfType = 0x4d42;
    fh.bfOffBits = sizeof fh + sizeof ih;
    fh.bfSize = fh.bfOffBits + size;
    ih.biSize = sizeof ih;
    ih.biWidth = static_cast<LONG>(d.Width);
    ih.biHeight = -static_cast<LONG>(d.Height);
    ih.biPlanes = 1;
    ih.biBitCount = 32;
    std::fwrite(&fh, sizeof fh, 1, f);
    std::fwrite(&ih, sizeof ih, 1, f);
    for (UINT y = 0; y < d.Height; ++y) std::fwrite(static_cast<BYTE*>(lr.pBits) + y * lr.Pitch, row, 1, f);
    std::fclose(f);
  }
  src->UnlockRect();
}
using UpdSurfFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DSurface9*, const RECT*, IDirect3DSurface9*,
                                              const POINT*);   // 30
using UpdTexFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DBaseTexture9*, IDirect3DBaseTexture9*);  // 31
UpdSurfFn g_upd_surf = nullptr;
UpdTexFn g_upd_tex = nullptr;
HRESULT STDMETHODCALLTYPE HookUpdSurf(IDirect3DDevice9* dev, IDirect3DSurface9* src, const RECT* r, IDirect3DSurface9* dst,
                                      const POINT* p) {
  if (g_dump_image == 4) SaveSurfaceBmp(src, L"_s");
  return g_upd_surf(dev, src, r, dst, p);
}
HRESULT STDMETHODCALLTYPE HookUpdTex(IDirect3DDevice9* dev, IDirect3DBaseTexture9* src, IDirect3DBaseTexture9* dst) {
  if (g_dump_image == 4 && src && src->GetType() == D3DRTYPE_TEXTURE) {
    IDirect3DSurface9* lvl = nullptr;
    if (SUCCEEDED(static_cast<IDirect3DTexture9*>(src)->GetSurfaceLevel(0, &lvl))) {
      SaveSurfaceBmp(lvl, L"_t");
      lvl->Release();
    }
  }
  return g_upd_tex(dev, src, dst);
}
void CapDrawTex(IDirect3DDevice9* dev) {
  if (!g_cap) return;
  if (g_dump_image == 13) {   // (investigation: each draw's matrix rows c0-c3 and stream stride - 3D vs flat copies)
    float c[16];
    dev->GetVertexShaderConstantF(0, c, 4);
    IDirect3DVertexBuffer9* vb = nullptr;
    UINT off = 0, stride = 0;
    dev->GetStreamSource(0, &vb, &off, &stride);
    if (vb) vb->Release();
    IDirect3DVertexShader9* v = nullptr;
    dev->GetVertexShader(&v);
    CapLog("    c0 %.3f %.3f %.3f %.3f | c1 %.3f %.3f %.3f %.3f | c2 %.3f %.3f %.3f %.3f | c3 %.3f %.3f %.3f %.3f "
           "stride %u vs %p\n", c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8], c[9], c[10], c[11], c[12], c[13],
           c[14], c[15], stride, static_cast<void*>(v));
    if (v) v->Release();
  }
  IDirect3DBaseTexture9* t = nullptr;
  DWORD mag = 99, mn = 99;
  dev->GetTexture(0, &t);
  dev->GetSamplerState(0, D3DSAMP_MAGFILTER, &mag);
  dev->GetSamplerState(0, D3DSAMP_MINFILTER, &mn);
  IDirect3DPixelShader9* ps = nullptr;
  IDirect3DVertexShader9* vs = nullptr;
  dev->GetPixelShader(&ps);
  dev->GetVertexShader(&vs);
  DWORD psize = 0, sprite = 0;
  dev->GetRenderState(D3DRS_POINTSPRITEENABLE, &sprite);
  dev->GetRenderState(D3DRS_POINTSIZE, &psize);
  CapLog("    uses %s%s mag %lu min %lu ps %p vs %p sprite %lu size %.1f\n", TexDesc(t).c_str(),
         t && g_rt_textures.count(t) ? " (RT)" : "", mag, mn, static_cast<void*>(ps), static_cast<void*>(vs), sprite,
         *reinterpret_cast<float*>(&psize));
  if (ps) ps->Release();
  if (vs) vs->Release();
  DumpTexture(t);
  if (t) t->Release();
}

HRESULT STDMETHODCALLTYPE HookCreateTexture(IDirect3DDevice9* dev, UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT fmt,
                                            D3DPOOL pool, IDirect3DTexture9** tex, HANDLE* shared) {
  ++g_textures;
  const HRESULT hr = g_create_texture(dev, w, h, levels, usage, fmt, pool, tex, shared);
  if (SUCCEEDED(hr) && tex && *tex) {
    if (usage & D3DUSAGE_RENDERTARGET) {
      g_rt_textures.insert(*tex);
      g_rt_order.push_back(*tex);
      Log("render-target texture %p %ux%u format %d levels %u\n", static_cast<void*>(*tex), w, h, fmt, levels);
    }
    else g_rt_textures.erase(*tex);   // (an address used again)
  }
  if (FAILED(hr)) Log("  (texture %ux%u levels %u usage %lx format %d pool %d)\n", w, h, levels, usage, fmt, pool);
  else if (g_dump_image == 4 && tex && *tex)
    Log("texture %p %ux%u levels %u usage %lx format %d pool %d\n", static_cast<void*>(*tex), w, h, levels, usage, fmt, pool);
  return Check("CreateTexture", hr);
}
// Neon PC (neon_ox set): Neon draws its layers into 512x512 render-target textures and composites them onto the
// backbuffer; everything the game draws on the backbuffer after that from any other texture (or none) is its own
// overlay - the title's logo, badges, text, fades, menus - and is skipped.
bool g_rt_on_backbuffer = true;
DWORD g_neon_screen_chains = 0;   // (investigation, dump_image 8)

// Neon PC: the sticks fly through the scene. Revolution's scenes have no 3D camera: their depth and motion come from
// MIXER layers, which draw the previous frame back twice, each copy with its own per-frame zoom (1 + f0, 1 + f1 /
// 1 + f5, 1 + f6), turn (f4 / f9, radians) and drift (f2, f3 / f7, f8) - its code, 0x41e5a0 (VLM_MIXER). So the
// sticks add to those per-frame values: held, the feedback keeps zooming / turning / drifting, which is flying
// through the effect; let go, the scene's own values are back. (A transform of the finished picture instead - the
// first try - only moved a flat, mirrored picture: "tracking a grid of the same effect", owner 2026-12-05.)
// Right stick up / down: fly in / out; right stick left / right: turn; left stick: drift. Eased.
float RawAxis(LONG idx);
extern volatile LONG g_raw_valid;
float g_neon_steer[4] = {};   // eased: drift x, drift y, turn, fly (-1..1)
struct View {   // the sticks' turn of the 3D layers (NeonViewApply): radians, scales
  float yaw = 0, pitch = 0, roll = 0, zoom = 1, wide = 1, tall = 1;
};
View g_view;
int g_view_calls[3] = {};   // (tests: the wrapped draws so far - cube, shape, tunnel)

void NeonCameraUpdate() {
  static ULONGLONG last = 0;
  const ULONGLONG now = GetTickCount64();
  float dt = last ? (now - last) / 1000.0f : 0.0f;
  last = now;
  if (dt > 0.1f) dt = 0.1f;
  auto stick = [](LONG idx) {   // deadzone 0.15, then a squared response
    const float v = g_raw_valid ? RawAxis(idx) : 0.0f;
    const float a = std::fabs(v);
    if (a < 0.15f) return 0.0f;
    const float k = (a - 0.15f) / 0.85f;
    return (v < 0 ? -1.0f : 1.0f) * k * k;
  };
  auto shaped = [](float v) {   // (the Lightshow's block: the same deadzone and response; up = +)
    const float a = std::fabs(v);
    if (a < 0.15f) return 0.0f;
    const float k = std::min(1.0f, (a - 0.15f) / 0.85f);
    return (v < 0 ? -1.0f : 1.0f) * k * k;
  };
  // MIXER feedback: right stick turn (x) / fly (y). (The left stick drifted it until 2026-12-06: now it turns the 3D.)
  float want[4] = {0, 0, stick(3), -stick(4)};
  if (g_show) want[2] = shaped(g_show_rx), want[3] = shaped(g_show_ry);
  const float ease = std::min(1.0f, dt * 6.0f);
  for (int i = 0; i < 4; ++i) {
    g_neon_steer[i] += (want[i] - g_neon_steer[i]) * ease;
    if (std::fabs(g_neon_steer[i]) < 1e-4f && want[i] == 0) g_neon_steer[i] = 0;
  }
  // The 3D (NeonView): left stick turns it - held, it keeps turning (yaw x, pitch y); right stick x rolls it too, y
  // pulls it in / pushes it out; the triggers stretch it (one wide, the other tall). Let go and it stays; 5 s later it
  // drifts slowly back to the scene's own view (as the Xbox 360 Neon's camera). The Lightshow: its right stick turns it (x yaw,
  // y pitch) as well as flying the feedback.
  const float k = g_neon_steer_pct / 100.0f;
  float yaw_in = stick(0), pitch_in = -stick(1), roll_in = stick(3), zoom_in = -stick(4), z = stick(2);
  if (g_show) yaw_in = shaped(g_show_rx), pitch_in = shaped(g_show_ry), roll_in = 0, zoom_in = 0, z = 0;
  if (g_view_test) {   // (tests, no pad needed: from 15 s, 5 s each - then let go)
    static ULONGLONG first = 0;
    if (!first) first = now;
    const int phase = static_cast<int>((now - first) / 5000) - 3;
    static const char* names[] = {"turn right", "turn up", "roll", "nearer", "further", "wide", "tall", "let go"};
    static int logged = -1;
    if (phase >= 0 && phase < 8) {
      yaw_in = phase == 0, pitch_in = phase == 1, roll_in = phase == 2, zoom_in = phase == 3 ? 1.0f : phase == 4 ? -1.0f : 0.0f;
      z = phase == 5 ? 1.0f : phase == 6 ? -1.0f : 0.0f;
      if (logged != phase) {
        Log("view test: %s (view yaw %.2f pitch %.2f roll %.2f zoom %.2f wide %.2f tall %.2f; draws cube %d shape %d tunnel %d)\n",
            names[phase], g_view.yaw, g_view.pitch, g_view.roll, g_view.zoom, g_view.wide, g_view.tall, g_view_calls[0],
            g_view_calls[1], g_view_calls[2]);
        logged = phase;
      }
    }
  }
  // Everything stays where it is let go (owner, 2026-12-06: "more like 360 Neon"): only after 5 s without any 3D
  // input does it drift back to the scene's own view, slowly (time constant 3 s: most of the way in ~10 s).
  static float idle = 0, log_zoom = 0, stretch = 0;   // zoom = 2^log_zoom; stretch > 0 wide, < 0 tall
  const bool touched = yaw_in != 0 || pitch_in != 0 || roll_in != 0 || zoom_in != 0 || z != 0;
  idle = touched ? 0 : idle + dt;
  const float back = idle > 5.0f ? 1.0f - std::exp(-dt / 3.0f) : 0.0f;
  auto spin = [&](float& a, float in, float rate) {
    a += in * rate * k * dt;
    a = std::remainder(a, 6.2831853f);   // (so the way back is the short way)
    a -= a * back;
    if (std::fabs(a) < 1e-4f) a = 0;
  };
  spin(g_view.yaw, yaw_in, 1.8f);
  spin(g_view.pitch, pitch_in, 1.4f);
  spin(g_view.roll, roll_in, 1.6f);
  log_zoom = std::clamp(log_zoom + zoom_in * 0.8f * k * dt, -1.6f, 2.0f);   // (x 0.33 .. x 4)
  stretch = std::clamp(stretch + z * 0.6f * k * dt, -1.0f, 1.0f);
  log_zoom -= log_zoom * back;
  stretch -= stretch * back;
  if (std::fabs(log_zoom) < 1e-4f) log_zoom = 0;
  if (std::fabs(stretch) < 1e-4f) stretch = 0;
  g_view.zoom = std::exp2(log_zoom);
  g_view.wide = 1.0f + 1.6f * std::max(0.0f, stretch);
  g_view.tall = 1.0f + 1.6f * std::max(0.0f, -stretch);
}

// The sticks' turn of the 3D layers (2026-12-06): Revolution's ENEMY_SHAPE (in nearly every scene: the shapes the
// feedback trails), CUBE (the cards) and TUNNEL (the Xbox 360-style tubes) draw through the view matrix the runner
// hands them (0x587a80; the CAMERA layer, where a scene has one, multiplies its own into it). Their calls are wrapped
// (PatchNeonView): the matrix becomes V . A, A = a turn / zoom / stretch in VIEW space about the point the view looks
// at (0, 0, depth of the world's origin) - so the shapes, cards and tubes turn and stretch while TEXCON's flat picture
// (the same matrix, not wrapped) stays put and the MIXER feedback trails them.
void NeonViewApply(float* v, bool inside = false) {   // inside: the tunnel - turned about the eye
  const View& s = g_view;
  if (s.yaw == 0 && s.pitch == 0 && s.roll == 0 && std::fabs(s.zoom - 1) < 1e-3f && std::fabs(s.wide - 1) < 1e-3f &&
      std::fabs(s.tall - 1) < 1e-3f)
    return;
  // Shapes and cards orbit a point ahead (the depth of the world's origin). A tube is turned about the eye - about a
  // point ahead the eye swung out through its wall and the tube showed from outside, black round it (2026-12-06);
  // there zoom stretches its length (a uniform scale about the eye wouldn't show) and wide / tall its cross-section.
  const float depth = inside ? 0.0f : std::fabs(v[14]) > 1e-3f ? std::fabs(v[14]) : 100.0f;
  // A (row vectors, p . A): to the pivot, turn (yaw about y, pitch about x, roll about z), zoom, stretch, back.
  const float cy = std::cos(s.yaw), sy = std::sin(s.yaw), cp = std::cos(s.pitch), sp = std::sin(s.pitch);
  const float cr = std::cos(s.roll), sr = std::sin(s.roll);
  float ry[16] = {cy, 0, -sy, 0, 0, 1, 0, 0, sy, 0, cy, 0, 0, 0, 0, 1};
  float rx[16] = {1, 0, 0, 0, 0, cp, sp, 0, 0, -sp, cp, 0, 0, 0, 0, 1};
  float rz[16] = {cr, sr, 0, 0, -sr, cr, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  auto mul = [](const float* a, const float* b, float* out) {
    float r[16];
    for (int i = 0; i < 4; ++i)
      for (int j = 0; j < 4; ++j)
        r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + a[i * 4 + 3] * b[12 + j];
    std::memcpy(out, r, sizeof r);
  };
  float a[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, -depth, 1};   // to the pivot
  mul(a, ry, a);
  mul(a, rx, a);
  mul(a, rz, a);
  const float xy = inside ? 1.0f : s.zoom, zz = inside ? 1.0f / s.zoom : s.zoom;
  const float sc[16] = {xy * s.wide, 0, 0, 0, 0, xy * s.tall, 0, 0, 0, 0, zz, 0, 0, 0, 0, 1};
  mul(a, sc, a);
  const float back[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, depth, 1};
  mul(a, back, a);
  mul(v, a, v);
}
struct Mat16 {
  float m[16];
};
int __cdecl NeonCubeStub(void* layer, Mat16 m, int a, int b) {   // 0x42142b: call 0x4894f0 (layer, view by value, ..)
  NeonViewApply(m.m);
  ++g_view_calls[0];
  return reinterpret_cast<int(__cdecl*)(void*, Mat16, int, int)>(0x4894f0)(layer, m, a, b);
}
int __cdecl NeonTunnelStub(void* layer, Mat16 m, int a, int b, int c) {   // 0x421750: call 0x483ff0
  NeonViewApply(m.m, true);
  ++g_view_calls[2];
  return reinterpret_cast<int(__cdecl*)(void*, Mat16, int, int, int)>(0x483ff0)(layer, m, a, b, c);
}
int __cdecl NeonShapeStub(void* layer, const float* view) {   // 0x421460: call 0x4747b0 (layer, &view)
  static Mat16 ring[32];   // (kept a while, should the shape keep the pointer for a later draw)
  static int next = 0;
  Mat16& m = ring[next++ & 31];
  std::memcpy(m.m, view, sizeof m.m);
  NeonViewApply(m.m);
  ++g_view_calls[1];
  return reinterpret_cast<int(__cdecl*)(void*, const float*)>(0x4747b0)(layer, m.m);
}

// Per MIXER layer, once a frame (from NeonMusicDrive): its floats plus the steering. What we added last frame is taken
// off first when the value is still ours, so the scene's own values (and any routing that rewrites them) carry on.
struct NeonSteered {
  BYTE* layer;
  float wrote[10], added[10];
};
std::vector<NeonSteered> g_neon_steered;
float g_neon_fly = 0.024f, g_neon_turn = 0.07f, g_neon_drift = 0.016f;   // per frame at full stick, neon_steer 100 % (half as much was too faint; 8x of that, dump_image 10: streaks, spirals, stretch)
void NeonSteerMixer(BYTE* layer) {
  NeonSteered* st = nullptr;
  for (NeonSteered& x : g_neon_steered)
    if (x.layer == layer) st = &x;
  if (!st) {
    g_neon_steered.push_back({layer, {}, {}});
    st = &g_neon_steered.back();
    for (int i = 0; i < 10; ++i) st->wrote[i] = std::nanf("");
  }
  const float k = g_neon_steer_pct / 100.0f;
  const float fly = g_neon_steer[3] * g_neon_fly * k, turn = g_neon_steer[2] * g_neon_turn * k;
  const float dx = g_neon_steer[0] * g_neon_drift * k, dy = g_neon_steer[1] * g_neon_drift * k;
  const float add[10] = {fly, fly, dx, dy, turn, fly, fly, dx, dy, turn};
  float* f = reinterpret_cast<float*>(layer + 0x8e4);
  for (int i = 0; i < 10; ++i) {
    const float own = f[i] == st->wrote[i] ? f[i] - st->added[i] : f[i];
    if (add[i] == 0 && st->added[i] == 0) continue;
    f[i] = own + add[i];
    st->wrote[i] = f[i];
    st->added[i] = add[i];
  }
  if (g_dump_image == 10) {   // (investigation: does the feedback keep what we add?)
    static ULONGLONG last = 0;
    if (GetTickCount64() - last >= 1000) {
      last = GetTickCount64();
      Log("steer: %p steer %.2f %.2f %.2f %.2f f %.4f %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f %.4f\n", layer,
          g_neon_steer[0], g_neon_steer[1], g_neon_steer[2], g_neon_steer[3], f[0], f[1], f[2], f[3], f[4], f[5], f[6],
          f[7], f[8], f[9]);
    }
  }
}
bool NeonSkipsDraw(IDirect3DDevice9* dev) {
  if (!g_neon || !g_rt_on_backbuffer) return false;
  IDirect3DBaseTexture9* t = nullptr;
  dev->GetTexture(0, &t);
  const bool neon = t && g_rt_textures.count(t);
  if (neon && g_dump_image == 8) {   // (investigation: which render targets reach the screen, by creation order)
    for (size_t i = 0; i < g_rt_order.size() && i < 32; ++i)
      if (g_rt_order[i] == t) g_neon_screen_chains |= 1u << i;
  }
  if (t) t->Release();
  return !neon;
}
HRESULT STDMETHODCALLTYPE HookSetRenderTarget(IDirect3DDevice9* dev, DWORD index, IDirect3DSurface9* surface) {
  ++g_rt_switches;
  if (index == 0 && surface) {
    IDirect3DTexture9* owner = nullptr;
    g_rt_on_backbuffer = FAILED(surface->GetContainer(__uuidof(IDirect3DTexture9),reinterpret_cast<void**>(&owner)));
    if (owner) owner->Release();
  }
  if (g_cap) CapLog("RT %lu %p %s\n", index, static_cast<void*>(surface), SurfDesc(surface).c_str());
  return Check("SetRenderTarget", g_set_rt(dev, index, surface));
}

// The rest of the audited device calls (vtable indices: IDirect3DDevice9).
#define DEV IDirect3DDevice9* dev
using TestCoopFn = HRESULT(STDMETHODCALLTYPE*)(DEV);                                                     // 3
using CreateVBFn = HRESULT(STDMETHODCALLTYPE*)(DEV, UINT, DWORD, DWORD, D3DPOOL, IDirect3DVertexBuffer9**, HANDLE*);  // 26
using CreateIBFn = HRESULT(STDMETHODCALLTYPE*)(DEV, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DIndexBuffer9**, HANDLE*);  // 27
using CreateRTFn = HRESULT(STDMETHODCALLTYPE*)(DEV, UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, BOOL,
                                               IDirect3DSurface9**, HANDLE*);                           // 28, 29
using StretchFn = HRESULT(STDMETHODCALLTYPE*)(DEV, IDirect3DSurface9*, const RECT*, IDirect3DSurface9*, const RECT*,
                                              D3DTEXTUREFILTERTYPE);                                     // 34
using SceneFn = HRESULT(STDMETHODCALLTYPE*)(DEV);                                                        // 41, 42
using DrawFn = HRESULT(STDMETHODCALLTYPE*)(DEV, D3DPRIMITIVETYPE, UINT, UINT);                          // 81
using DrawIdxFn = HRESULT(STDMETHODCALLTYPE*)(DEV, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);      // 82
using DrawUPFn = HRESULT(STDMETHODCALLTYPE*)(DEV, D3DPRIMITIVETYPE, UINT, const void*, UINT);           // 83
using DrawIdxUPFn = HRESULT(STDMETHODCALLTYPE*)(DEV, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void*, D3DFORMAT,
                                                const void*, UINT);                                     // 84
using CreateVSFn = HRESULT(STDMETHODCALLTYPE*)(DEV, const DWORD*, IDirect3DVertexShader9**);            // 91
using CreatePSFn = HRESULT(STDMETHODCALLTYPE*)(DEV, const DWORD*, IDirect3DPixelShader9**);             // 106
TestCoopFn g_test_coop = nullptr;
CreateVBFn g_create_vb = nullptr;
CreateIBFn g_create_ib = nullptr;
CreateRTFn g_create_rt = nullptr, g_create_ds = nullptr;
StretchFn g_stretch = nullptr;
SceneFn g_begin_scene = nullptr, g_end_scene = nullptr;
DrawFn g_draw = nullptr;
DrawIdxFn g_draw_idx = nullptr;
DrawUPFn g_draw_up = nullptr;
DrawIdxUPFn g_draw_idx_up = nullptr;
CreateVSFn g_create_vs = nullptr;
CreatePSFn g_create_ps = nullptr;
HRESULT STDMETHODCALLTYPE HookTestCoop(DEV) {
  const HRESULT hr = g_test_coop(dev);
  static HRESULT last = S_OK;
  if (hr != last) Log("device state: %08lx%s\n", hr, hr == D3DERR_DEVICELOST ? " (lost)" : hr == D3DERR_DEVICENOTRESET
                                                                                            ? " (needs a reset)" : "");
  last = hr;
  return hr;
}
HRESULT STDMETHODCALLTYPE HookCreateVB(DEV, UINT len, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9** out,
                                       HANDLE* sh) {
  return Check("CreateVertexBuffer", g_create_vb(dev, len, usage, fvf, pool, out, sh));
}
HRESULT STDMETHODCALLTYPE HookCreateIB(DEV, UINT len, DWORD usage, D3DFORMAT fmt, D3DPOOL pool, IDirect3DIndexBuffer9** out,
                                       HANDLE* sh) {
  return Check("CreateIndexBuffer", g_create_ib(dev, len, usage, fmt, pool, out, sh));
}
HRESULT STDMETHODCALLTYPE HookCreateRT(DEV, UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE ms, DWORD q, BOOL lock,
                                       IDirect3DSurface9** out, HANDLE* sh) {
  return Check("CreateRenderTarget", g_create_rt(dev, w, h, f, ms, q, lock, out, sh));
}
HRESULT STDMETHODCALLTYPE HookCreateDS(DEV, UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE ms, DWORD q, BOOL discard,
                                       IDirect3DSurface9** out, HANDLE* sh) {
  return Check("CreateDepthStencilSurface", g_create_ds(dev, w, h, f, ms, q, discard, out, sh));
}
HRESULT STDMETHODCALLTYPE HookStretch(DEV, IDirect3DSurface9* src, const RECT* sr, IDirect3DSurface9* dst, const RECT* dr,
                                      D3DTEXTUREFILTERTYPE filter) {
  if (g_cap) CapLog("StretchRect %s -> %s filter %d\n", SurfDesc(src).c_str(), SurfDesc(dst).c_str(), filter);
  return Check("StretchRect", g_stretch(dev, src, sr, dst, dr, filter));
}
HRESULT STDMETHODCALLTYPE HookBeginScene(DEV) { return Check("BeginScene", g_begin_scene(dev)); }
HRESULT STDMETHODCALLTYPE HookEndScene(DEV) { return Check("EndScene", g_end_scene(dev)); }
// (investigation, dump_image 13: Neon PC's final composite - the draw on the backbuffer from a Neon render target -
// once: its shaders' versions, vertex declaration, stream and vertex data)
void ProbeComposite(IDirect3DDevice9* dev, UINT start, UINT count) {
  static bool done = false;
  if (done || !g_neon || !g_rt_on_backbuffer || g_dump_image != 13) return;
  IDirect3DBaseTexture9* t = nullptr;
  dev->GetTexture(0, &t);
  const bool neon = t && g_rt_textures.count(t);
  if (t) t->Release();
  if (!neon) return;
  done = true;
  IDirect3DPixelShader9* ps = nullptr;
  IDirect3DVertexShader9* vs = nullptr;
  dev->GetPixelShader(&ps);
  dev->GetVertexShader(&vs);
  DWORD tok_ps = 0, tok_vs = 0;
  if (ps) {
    UINT n = 0;
    ps->GetFunction(nullptr, &n);
    std::vector<DWORD> code(n / 4 + 1);
    if (n && SUCCEEDED(ps->GetFunction(code.data(), &n))) tok_ps = code[0];
    ps->Release();
  }
  if (vs) {
    UINT n = 0;
    vs->GetFunction(nullptr, &n);
    std::vector<DWORD> code(n / 4 + 1);
    if (n && SUCCEEDED(vs->GetFunction(code.data(), &n))) {
      tok_vs = code[0];
      if (FILE* f = std::fopen("grrev_vs_composite.bin", "wb")) {   // (for reading how it uses c4 / c5)
        std::fwrite(code.data(), 1, n, f);
        std::fclose(f);
      }
    }
    vs->Release();
  }
  DWORD fvf = 0;
  dev->GetFVF(&fvf);
  Log("composite: draw start %u count %u; ps version %08lx vs version %08lx fvf %lx\n", start, count, tok_ps, tok_vs, fvf);
  IDirect3DVertexDeclaration9* decl = nullptr;
  if (SUCCEEDED(dev->GetVertexDeclaration(&decl)) && decl) {
    D3DVERTEXELEMENT9 el[MAXD3DDECLLENGTH + 1];
    UINT n = MAXD3DDECLLENGTH + 1;
    if (SUCCEEDED(decl->GetDeclaration(el, &n)))
      for (UINT i = 0; i < n && el[i].Stream != 0xff; ++i)
        Log("composite:   element stream %u offset %u type %u usage %u index %u\n", el[i].Stream, el[i].Offset,
            el[i].Type, el[i].Usage, el[i].UsageIndex);
    decl->Release();
  }
  IDirect3DVertexBuffer9* vb = nullptr;
  UINT offset = 0, stride = 0;
  if (SUCCEEDED(dev->GetStreamSource(0, &vb, &offset, &stride)) && vb) {
    D3DVERTEXBUFFER_DESC d{};
    vb->GetDesc(&d);
    Log("composite:   stream 0 offset %u stride %u; buffer %u bytes usage %lx pool %d fvf %lx\n", offset, stride, d.Size,
        d.Usage, d.Pool, d.FVF);
    void* data = nullptr;
    if (SUCCEEDED(vb->Lock(offset + start * stride, stride * 6, &data, D3DLOCK_READONLY)) && data) {
      for (UINT v = 0; v < 6 && stride; ++v) {
        const float* f = reinterpret_cast<const float*>(static_cast<const BYTE*>(data) + v * stride);
        char line[512];
        int m = std::snprintf(line, sizeof line, "composite:   v%u", v);
        for (UINT k = 0; k < stride / 4 && k < 16; ++k) m += std::snprintf(line + m, sizeof line - m, " %.3f", f[k]);
        Log("%s\n", line);
      }
      vb->Unlock();
    } else Log("composite:   (vertex buffer not lockable)\n");
    vb->Release();
  }
  float c[16 * 4];
  if (SUCCEEDED(dev->GetVertexShaderConstantF(0, c, 16))) {
    for (int r = 0; r < 16; ++r)
      Log("composite:   vs c%d %.4f %.4f %.4f %.4f\n", r, c[r * 4], c[r * 4 + 1], c[r * 4 + 2], c[r * 4 + 3]);
  }
  D3DVIEWPORT9 vp{};
  dev->GetViewport(&vp);
  DWORD au = 0, av = 0;
  dev->GetSamplerState(0, D3DSAMP_ADDRESSU, &au);
  dev->GetSamplerState(0, D3DSAMP_ADDRESSV, &av);
  Log("composite:   viewport %lu,%lu %lux%lu; sampler 0 address %lu %lu\n", vp.X, vp.Y, vp.Width, vp.Height, au, av);
}
HRESULT STDMETHODCALLTYPE HookDraw(DEV, D3DPRIMITIVETYPE t, UINT a, UINT b) {
  if (g_cap) CapLog("  draw t%d n%u\n", t, b);
  if (NeonSkipsDraw(dev)) return D3D_OK;
  ProbeComposite(dev, a, b);
  if (g_neon && g_dump_image == 14 && g_rt_on_backbuffer) {   // (investigation: is c4 / c5 the composite's texcoord
    // matrix? from 15 s, 3 s each: c4.w += 0.3, c4.z += 0.3, c4.x = 2, c5.w += 0.3)
    IDirect3DBaseTexture9* tex = nullptr;
    dev->GetTexture(0, &tex);
    const bool neon = tex && g_rt_textures.count(tex);
    if (tex) tex->Release();
    static ULONGLONG first = 0;
    if (!first) first = GetTickCount64();
    const ULONGLONG ms = GetTickCount64() - first;
    const int phase = ms < 15000 ? -1 : static_cast<int>((ms - 15000) / 3000);
    if (neon && phase >= 0 && phase < 4) {
      float c[8];
      dev->GetVertexShaderConstantF(4, c, 2);
      float m[8];
      std::memcpy(m, c, sizeof m);
      if (phase == 0) m[3] += 0.3f;
      if (phase == 1) m[2] += 0.3f;
      if (phase == 2) m[0] = 2.0f;
      if (phase == 3) m[7] += 0.3f;
      dev->SetVertexShaderConstantF(4, m, 2);
      const HRESULT hr = g_draw(dev, t, a, b);
      dev->SetVertexShaderConstantF(4, c, 2);
      static int logged = -1;
      if (logged != phase) {
        logged = phase;
        Log("c4 test: phase %d\n", phase);
      }
      return hr;
    }
  }
  CapDrawTex(dev);
  CrispDraw crisp(dev);
  return Check("DrawPrimitive", g_draw(dev, t, a, b)); }
HRESULT STDMETHODCALLTYPE HookDrawIdx(DEV, D3DPRIMITIVETYPE t, INT a, UINT b, UINT c, UINT d, UINT e) {
  if (g_cap) CapLog("  drawidx t%d verts %u n%u\n", t, c, e);
  if (NeonSkipsDraw(dev)) return D3D_OK;
  CapDrawTex(dev);
  CrispDraw crisp(dev);
  return Check("DrawIndexedPrimitive", g_draw_idx(dev, t, a, b, c, d, e));
}
HRESULT STDMETHODCALLTYPE HookDrawUP(DEV, D3DPRIMITIVETYPE t, UINT n, const void* v, UINT stride) {
  if (g_cap) {
    const float* f = static_cast<const float*>(v);
    const float* g2 = reinterpret_cast<const float*>(static_cast<const BYTE*>(v) + stride * 2);
    CapLog("  drawUP t%d n%u stride %u v0 %.1f %.1f %.2f v2 %.1f %.1f %.2f\n", t, n, stride, f[0], f[1], f[2], g2[0], g2[1],
           g2[2]);
  }
  if (NeonSkipsDraw(dev)) return D3D_OK;
  CapDrawTex(dev);
  CrispDraw crisp(dev);
  return Check("DrawPrimitiveUP", g_draw_up(dev, t, n, v, stride));
}
HRESULT STDMETHODCALLTYPE HookDrawIdxUP(DEV, D3DPRIMITIVETYPE t, UINT a, UINT b, UINT c, const void* i, D3DFORMAT f,
                                        const void* v, UINT stride) {
  if (NeonSkipsDraw(dev)) return D3D_OK;
  CrispDraw crisp(dev);
  return Check("DrawIndexedPrimitiveUP", g_draw_idx_up(dev, t, a, b, c, i, f, v, stride));
}
HRESULT STDMETHODCALLTYPE HookCreateVS(DEV, const DWORD* code, IDirect3DVertexShader9** out) {
  return Check("CreateVertexShader", g_create_vs(dev, code, out));
}
HRESULT STDMETHODCALLTYPE HookCreatePS(DEV, const DWORD* code, IDirect3DPixelShader9** out) {
  return Check("CreatePixelShader", g_create_ps(dev, code, out));
}
#undef DEV

// ---- the music visualiser's input (audit): the game listens to the Windows default RECORDING device through
// DirectSound capture (its readme) - not its own music. What it gets is measured where it reads the buffer (Unlock:
// the region it just read): bytes, peak and RMS of the 16-bit samples, in the 5 s line. Near 0 while music plays =
// its music-reactive effects hear nothing.
double g_cap_sumsq = 0;
long long g_cap_samples = 0;
int g_cap_peak = 0;
long long g_cap_bytes = 0;
bool g_cap_16bit = true;
void Measure(const void* p, DWORD bytes) {
  if (!p || !bytes) return;
  g_cap_bytes += bytes;
  if (!g_cap_16bit) return;
  const auto* v = static_cast<const short*>(p);
  for (DWORD i = 0; i < bytes / 2; ++i) {
    const int a = v[i] < 0 ? -v[i] : v[i];
    if (a > g_cap_peak) g_cap_peak = a;
    g_cap_sumsq += double(v[i]) * v[i];
  }
  g_cap_samples += bytes / 2;
}

// ---- loopback (owner 2026-12-01, after the audit: the visualiser got pure silence from the headset microphone): a
// thread records what the PC plays on its default output (WASAPI loopback - the game's own music among it, as "Stereo
// Mix" gave it in 2010), converted to the game's capture format (its rate, 2 channels, 16 bit) into a 1 s ring; each
// Lock of the game's capture buffer gets the ring's latest samples written into the region before the game reads it.
CRITICAL_SECTION g_ring_lock;
short g_ring[2 * 96000];   // stereo frames (up to 96 kHz a second)
long long g_ring_written = 0;   // frames written in all
int g_ring_frames = 44100;
int g_out_rate = 44100;
bool g_loop_started = false;

void RingPut(short l, short r) {
  const int i = int(g_ring_written % g_ring_frames);
  g_ring[2 * i] = l, g_ring[2 * i + 1] = r;
  ++g_ring_written;
}

// The latest `frames` frames into `out` (16-bit, `channels` 1 or 2).
void RingTake(short* out, DWORD frames, int channels) {
  EnterCriticalSection(&g_ring_lock);
  const long long have = g_ring_written < g_ring_frames ? g_ring_written : g_ring_frames;
  for (DWORD k = 0; k < frames; ++k) {
    const long long back = (long long)frames - k;   // k = 0 is the oldest of them
    short l = 0, r = 0;
    if (back <= have) {
      const int i = int((g_ring_written - back) % g_ring_frames);
      l = g_ring[2 * i], r = g_ring[2 * i + 1];
    }
    if (channels == 2) out[2 * k] = l, out[2 * k + 1] = r;
    else out[k] = short((l + r) / 2);
  }
  LeaveCriticalSection(&g_ring_lock);
}

DWORD WINAPI LoopbackThread(LPVOID) {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  for (int attempt = 0;; ++attempt) {   // (again after the output device changes or goes away)
    IMMDeviceEnumerator* en = nullptr;
    IMMDevice* dev = nullptr;
    IAudioClient* client = nullptr;
    IAudioCaptureClient* cap = nullptr;
    WAVEFORMATEX* mix = nullptr;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                                  reinterpret_cast<void**>(&en));
    if (SUCCEEDED(hr)) hr = en->GetDefaultAudioEndpoint(eRender, eConsole, &dev);
    if (SUCCEEDED(hr)) hr = dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&client));
    if (SUCCEEDED(hr)) hr = client->GetMixFormat(&mix);
    if (SUCCEEDED(hr)) hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 2000000, 0, mix,
                                               nullptr);
    if (SUCCEEDED(hr)) hr = client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void**>(&cap));
    if (SUCCEEDED(hr)) hr = client->Start();
    bool is_float = false;
    if (SUCCEEDED(hr)) {
      const WORD tag = mix->wFormatTag == WAVE_FORMAT_EXTENSIBLE
                           ? WORD(reinterpret_cast<WAVEFORMATEXTENSIBLE*>(mix)->SubFormat.Data1)
                           : mix->wFormatTag;
      is_float = tag == WAVE_FORMAT_IEEE_FLOAT && mix->wBitsPerSample == 32;
      const bool ok = is_float || (tag == WAVE_FORMAT_PCM && mix->wBitsPerSample == 16);
      Log("loopback: the PC's output, %lu Hz, %u ch, %u bit %s%s\n", mix->nSamplesPerSec, mix->nChannels,
          mix->wBitsPerSample, is_float ? "float" : "PCM", ok ? "" : " - a format we don't read: off");
      if (!ok) hr = E_FAIL;
    } else {
      Log("loopback: not started (%08lx)%s\n", hr, attempt ? "" : " - the visualiser stays on the microphone");
    }
    // Resampling: the output's frames to g_out_rate, linear between neighbours.
    double pos = 0;
    float prev_l = 0, prev_r = 0;
    const double step = SUCCEEDED(hr) ? double(mix->nSamplesPerSec) / g_out_rate : 1;
    while (SUCCEEDED(hr)) {
      Sleep(10);
      UINT32 packet = 0;
      hr = cap->GetNextPacketSize(&packet);
      while (SUCCEEDED(hr) && packet) {
        BYTE* data = nullptr;
        UINT32 frames = 0;
        DWORD flags = 0;
        hr = cap->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
        if (FAILED(hr)) break;
        EnterCriticalSection(&g_ring_lock);
        for (UINT32 f = 0; f < frames; ++f) {
          float l = 0, r = 0;
          if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
            const int ch = mix->nChannels;
            if (is_float) {
              const float* v = reinterpret_cast<const float*>(data) + size_t(f) * ch;
              l = v[0], r = ch > 1 ? v[1] : v[0];
            } else {
              const short* v = reinterpret_cast<const short*>(data) + size_t(f) * ch;
              l = v[0] / 32768.f, r = (ch > 1 ? v[1] : v[0]) / 32768.f;
            }
          }
          // emit the output frames that fall between the previous input frame and this one
          while (pos <= 1.0) {
            const float a = float(pos);
            const float ol = prev_l + (l - prev_l) * a, orr = prev_r + (r - prev_r) * a;
            auto clip = [](float x) { return short(x > 1.f ? 32767 : x < -1.f ? -32768 : int(x * 32767.f)); };
            RingPut(clip(ol), clip(orr));
            pos += step;
          }
          pos -= 1.0;
          prev_l = l, prev_r = r;
        }
        LeaveCriticalSection(&g_ring_lock);
        cap->ReleaseBuffer(frames);
        hr = cap->GetNextPacketSize(&packet);
      }
    }
    if (client) client->Stop();
    if (cap) cap->Release();
    if (client) client->Release();
    if (dev) dev->Release();
    if (en) en->Release();
    if (mix) CoTaskMemFree(mix);
    if (attempt < 3) Log("loopback: stopped (%08lx) - trying again in 2 s\n", hr);
    Sleep(2000);
  }
}

void StartLoopback(int rate) {
  if (!g_loopback || g_loop_started) return;
  g_loop_started = true;
  g_out_rate = rate > 8000 && rate <= 96000 ? rate : 44100;
  g_ring_frames = g_out_rate;
  InitializeCriticalSection(&g_ring_lock);
  if (HANDLE t = CreateThread(nullptr, 0, LoopbackThread, nullptr, 0, nullptr)) CloseHandle(t);
}

// ---- Neon PC's music (neon_ox): the dashboard's presets read a history of 20 spectrum bands a frame, 0..1, low to
// high (the dashboard fed them from the Xbox's music player). Revolution's engine fills that history (the loop at
// 0x41ac57, 20 floats from G+0x56c) from its own 4-channel beat analysis instead; with neon_ox the loop reads
// g_neon_bands: the Lightsynth Collection's Neon analysis (C:\Lightsynth\neon\src\audio.cpp, the same numbers) of
// the newest 2048 samples of the loopback ring - Hann window, 20 log bands 50 Hz - 16 kHz, each against its own peak
// (falling 6 dB/s, never more than 24 dB under the loudest), a 30 dB range, instant rise, 0.12 s fall.
constexpr int kNeonBands = 20, kNeonFft = 2048;
float g_neon_bands[kNeonBands] = {};
void NeonFft(std::complex<float>* a, int n) {
  for (int i = 1, j = 0; i < n; ++i) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) std::swap(a[i], a[j]);
  }
  for (int len = 2; len <= n; len <<= 1) {
    const float angle = -2.0f * 3.14159265358979f / float(len);
    const std::complex<float> step(std::cos(angle), std::sin(angle));
    for (int i = 0; i < n; i += len) {
      std::complex<float> w(1.0f, 0.0f);
      for (int k = 0; k < len / 2; ++k) {
        const std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
        a[i + k] = u + v;
        a[i + k + len / 2] = u - v;
        w *= step;
      }
    }
  }
}
void NeonAnalyse() {
  static float window[kNeonFft], peak_db[kNeonBands], level[kNeonBands];
  static int band_lo[kNeonBands], band_hi[kNeonBands], rate = 0;
  static short mono[kNeonFft];
  static std::complex<float> spectrum[kNeonFft];
  static LARGE_INTEGER freq{}, last{};
  if (!g_loop_started) return;
  if (rate != g_out_rate) {
    rate = g_out_rate;
    for (int i = 0; i < kNeonFft; ++i)
      window[i] = 0.5f - 0.5f * std::cos(2.0f * 3.14159265358979f * float(i) / float(kNeonFft - 1));
    const double lo_hz = 50.0, hi_hz = std::min(16000.0, rate * 0.45);
    for (int b = 0; b < kNeonBands; ++b) {
      const double f0 = lo_hz * std::pow(hi_hz / lo_hz, double(b) / kNeonBands);
      const double f1 = lo_hz * std::pow(hi_hz / lo_hz, double(b + 1) / kNeonBands);
      band_lo[b] = std::max(1, int(f0 * kNeonFft / rate));
      band_hi[b] = std::max(band_lo[b] + 1, int(f1 * kNeonFft / rate));
      peak_db[b] = -60.0f;
      level[b] = 0.0f;
    }
  }
  LARGE_INTEGER now;
  QueryPerformanceCounter(&now);
  if (!freq.QuadPart) QueryPerformanceFrequency(&freq), last = now;
  const double dt = std::min(std::max(double(now.QuadPart - last.QuadPart) / double(freq.QuadPart), 0.0), 0.1);
  last = now;
  RingTake(mono, kNeonFft, 1);
  double sum_squares = 0.0;
  for (int i = 0; i < kNeonFft; ++i) {
    const float s = mono[i] / 32768.0f;
    sum_squares += double(s) * s;
    spectrum[i] = std::complex<float>(s * window[i], 0.0f);
  }
  const bool silent = std::sqrt(sum_squares / kNeonFft) < 1e-4;   // below -80 dBFS
  NeonFft(spectrum, kNeonFft);
  constexpr float RangeDb = 30.0f, PeakFallDbPerSecond = 6.0f, MaxBelowLoudestDb = 24.0f;
  float db[kNeonBands], loudest = -200.0f;
  for (int b = 0; b < kNeonBands; ++b) {
    double power = 0.0;
    for (int k = band_lo[b]; k < band_hi[b]; ++k) power += std::norm(spectrum[k]);
    db[b] = float(10.0 * std::log10(power / (band_hi[b] - band_lo[b]) + 1e-12));
    peak_db[b] = std::max(db[b], peak_db[b] - float(PeakFallDbPerSecond * dt));
    loudest = std::max(loudest, peak_db[b]);
  }
  const float release = float(std::exp(-dt / 0.12));
  for (int b = 0; b < kNeonBands; ++b) {
    const float reference = std::max(peak_db[b], loudest - MaxBelowLoudestDb);
    const float target = silent ? 0.0f : std::min(std::max((db[b] - (reference - RangeDb)) / RangeDb, 0.0f), 1.0f);
    level[b] = target >= level[b] ? target : target + (level[b] - target) * release;
    g_neon_bands[b] = level[b];
  }
}

int g_cap_channels = 2;
using CapLockFn = HRESULT(STDMETHODCALLTYPE*)(IDirectSoundCaptureBuffer*, DWORD, DWORD, void**, DWORD*, void**, DWORD*,
                                              DWORD);   // 8
CapLockFn g_cap_lock = nullptr;
void LogStackCallers(const char* what);

HRESULT STDMETHODCALLTYPE HookCapLock(IDirectSoundCaptureBuffer* b, DWORD offset, DWORD bytes, void** p1, DWORD* n1,
                                      void** p2, DWORD* n2, DWORD flags) {
  const HRESULT hr = g_cap_lock(b, offset, bytes, p1, n1, p2, n2, flags);
  if (g_dump_image == 7) {   // (investigation: who reads the music - once, 12 s after the first capture read)
    static ULONGLONG first = 0;
    static bool logged = false;
    if (!first) first = GetTickCount64();
    if (!logged && GetTickCount64() - first > 12000) {
      logged = true;
      LogStackCallers("capture Lock");
    }
  }
  if (SUCCEEDED(hr) && g_loop_started && g_cap_16bit) {   // the game is about to read these: the PC's sound in them
    const int frame_bytes = 2 * g_cap_channels;
    const DWORD f1 = p1 && n1 && *p1 ? *n1 / frame_bytes : 0, f2 = p2 && n2 && *p2 ? *n2 / frame_bytes : 0;
    static short tmp[2 * 96000];
    const DWORD total = f1 + f2 <= 96000 ? f1 + f2 : 0;
    if (total) {
      RingTake(tmp, total, g_cap_channels);
      if (f1) std::memcpy(*p1, tmp, size_t(f1) * frame_bytes);
      if (f2) std::memcpy(*p2, tmp + size_t(f1) * g_cap_channels, size_t(f2) * frame_bytes);
    }
  }
  return hr;
}

using CapUnlockFn = HRESULT(STDMETHODCALLTYPE*)(IDirectSoundCaptureBuffer*, void*, DWORD, void*, DWORD);   // 11
using CapCreateBufFn = HRESULT(STDMETHODCALLTYPE*)(IDirectSoundCapture*, LPCDSCBUFFERDESC, IDirectSoundCaptureBuffer**,
                                                   IUnknown*);   // 3
CapUnlockFn g_cap_unlock = nullptr;
CapCreateBufFn g_cap_create_buf = nullptr;
HRESULT STDMETHODCALLTYPE HookCapUnlock(IDirectSoundCaptureBuffer* b, void* p1, DWORD n1, void* p2, DWORD n2) {
  Measure(p1, n1);
  Measure(p2, n2);
  return g_cap_unlock(b, p1, n1, p2, n2);
}
HRESULT STDMETHODCALLTYPE HookCapCreateBuf(IDirectSoundCapture* c, LPCDSCBUFFERDESC d, IDirectSoundCaptureBuffer** out,
                                           IUnknown* outer) {
  const HRESULT hr = g_cap_create_buf(c, d, out, outer);
  if (d && d->lpwfxFormat) {
    const WAVEFORMATEX* f = d->lpwfxFormat;
    g_cap_16bit = f->wBitsPerSample == 16;
    g_cap_channels = f->nChannels == 1 ? 1 : 2;
    if (g_cap_16bit && f->nChannels <= 2) StartLoopback(int(f->nSamplesPerSec));
    Log("capture buffer: %lu bytes, %u ch, %lu Hz, %u bit -> %08lx\n", d->dwBufferBytes, f->nChannels, f->nSamplesPerSec,
        f->wBitsPerSample, hr);
  }
  if (SUCCEEDED(hr) && out && *out)
    PatchVtbl(*out, 11, reinterpret_cast<void*>(&HookCapUnlock), reinterpret_cast<void**>(&g_cap_unlock));
  if (SUCCEEDED(hr) && out && *out && g_loopback)
    PatchVtbl(*out, 8, reinterpret_cast<void*>(&HookCapLock), reinterpret_cast<void**>(&g_cap_lock));
  return hr;
}
void ListCaptureDevices();
void HookCapture(IDirectSoundCapture* c, const GUID* device) {
  ListCaptureDevices();   // (here, not in DllMain: no library loading under the loader lock)
  Log("DirectSound capture created (device: %s)\n", device ? "a chosen one" : "the Windows default recording device");
  PatchVtbl(c, 3, reinterpret_cast<void*>(&HookCapCreateBuf), reinterpret_cast<void**>(&g_cap_create_buf));
}
using DSCCreateFn = HRESULT(WINAPI*)(LPCGUID, LPDIRECTSOUNDCAPTURE*, LPUNKNOWN);
using DSCCreate8Fn = HRESULT(WINAPI*)(LPCGUID, LPDIRECTSOUNDCAPTURE8*, LPUNKNOWN);
DSCCreateFn g_dsc_create = nullptr;
DSCCreate8Fn g_dsc_create8 = nullptr;
HRESULT WINAPI HookDSCCreate(LPCGUID g, LPDIRECTSOUNDCAPTURE* out, LPUNKNOWN outer) {
  const HRESULT hr = g_dsc_create(g, out, outer);
  if (SUCCEEDED(hr) && out && *out) HookCapture(*out, g);
  return hr;
}
HRESULT WINAPI HookDSCCreate8(LPCGUID g, LPDIRECTSOUNDCAPTURE8* out, LPUNKNOWN outer) {
  const HRESULT hr = g_dsc_create8(g, out, outer);
  if (SUCCEEDED(hr) && out && *out) HookCapture(*out, g);
  return hr;
}
BOOL CALLBACK ListCaptureDevice(LPGUID guid, LPCSTR desc, LPCSTR, LPVOID) {
  Log("  recording device: %s%s\n", desc, guid ? "" : " (the default)");
  return TRUE;
}
void ListCaptureDevices() {
  HMODULE ds = LoadLibraryW(L"dsound.dll");
  using EnumFn = HRESULT(WINAPI*)(LPDSENUMCALLBACKA, LPVOID);
  auto e = ds ? reinterpret_cast<EnumFn>(GetProcAddress(ds, "DirectSoundCaptureEnumerateA")) : nullptr;
  if (e) e(ListCaptureDevice, nullptr);
}

HRESULT STDMETHODCALLTYPE HookReset(IDirect3DDevice9* dev, D3DPRESENT_PARAMETERS* p) {
  LogParams("Reset (game)", p);
  Adjust(p, nullptr);
  LogParams("Reset (used)", p);
  const HRESULT hr = g_reset(dev, p);
  Log("Reset -> %08lx\n", hr);
  return hr;
}

// Frame cap (max_fps): each present waits until 1 / max_fps after the previous one's slot (Sleep to ~1 ms before,
// then spin). Windowed Direct3D 9 refuses an interval of two refreshes, so this is how a lower rate is had.
void Cap() {
  if (g_max_fps <= 0) return;
  static LARGE_INTEGER freq{}, next{};
  if (!freq.QuadPart) {
    QueryPerformanceFrequency(&freq);
    timeBeginPeriod(1);
  }
  const LONGLONG period = freq.QuadPart / g_max_fps;
  LARGE_INTEGER now;
  QueryPerformanceCounter(&now);
  if (!next.QuadPart || now.QuadPart - next.QuadPart > period) next.QuadPart = now.QuadPart;   // first, or fell behind
  for (;;) {
    QueryPerformanceCounter(&now);
    const LONGLONG left = next.QuadPart - now.QuadPart;
    if (left <= 0) break;
    const LONGLONG ms = left * 1000 / freq.QuadPart;
    if (ms >= 2) Sleep(DWORD(ms - 1)); else YieldProcessor();
  }
  next.QuadPart += period;
}

// (capture: the frame as drawn, saved as grrev_shot_<n>_crisp<0|1>.bmp - 24-bit)
void SaveBackBuffer(IDirect3DDevice9* dev) {
  IDirect3DSurface9* bb = nullptr;
  if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) return;
  D3DSURFACE_DESC d{};
  bb->GetDesc(&d);
  IDirect3DSurface9* sys = nullptr;
  if (SUCCEEDED(dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) &&
      SUCCEEDED(dev->GetRenderTargetData(bb, sys))) {
    D3DLOCKED_RECT lr{};
    if (SUCCEEDED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
      static int n = 0;
      wchar_t name[64];
      std::swprintf(name, 64, L"grrev_shot_%d_crisp%d.bmp", n++, g_crisp_sprites);
      if (FILE* f = _wfopen((ExeDir() + name).c_str(), L"wb")) {
        const DWORD row = d.Width * 4, size = row * d.Height;
        BITMAPFILEHEADER fh{};
        BITMAPINFOHEADER ih{};
        fh.bfType = 0x4d42;
        fh.bfOffBits = sizeof fh + sizeof ih;
        fh.bfSize = fh.bfOffBits + size;
        ih.biSize = sizeof ih;
        ih.biWidth = static_cast<LONG>(d.Width);
        ih.biHeight = -static_cast<LONG>(d.Height);
        ih.biPlanes = 1;
        ih.biBitCount = 32;
        std::fwrite(&fh, sizeof fh, 1, f);
        std::fwrite(&ih, sizeof ih, 1, f);
        for (UINT y = 0; y < d.Height; ++y) std::fwrite(static_cast<BYTE*>(lr.pBits) + y * lr.Pitch, row, 1, f);
        std::fclose(f);
        Log("cap: frame saved (%ux%u format %d)\n", d.Width, d.Height, d.Format);
      }
      sys->UnlockRect();
    }
  } else {
    Log("cap: frame not saved\n");
  }
  if (sys) sys->Release();
  bb->Release();
}

// (investigation, dump_image 8) the back buffer at a quarter of its size (every 4th pixel): neon_scene_<n>.bmp.
void SaveBackBufferSmall(IDirect3DDevice9* dev, int n) {
  IDirect3DSurface9* bb = nullptr;
  if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) return;
  D3DSURFACE_DESC d{};
  bb->GetDesc(&d);
  IDirect3DSurface9* sys = nullptr;
  if (SUCCEEDED(dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) &&
      SUCCEEDED(dev->GetRenderTargetData(bb, sys))) {
    D3DLOCKED_RECT lr{};
    if (SUCCEEDED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
      const UINT w = d.Width / 4, h = d.Height / 4;
      std::vector<DWORD> px(size_t(w) * h);
      for (UINT y = 0; y < h; ++y)
        for (UINT x = 0; x < w; ++x)
          px[size_t(y) * w + x] = reinterpret_cast<const DWORD*>(static_cast<BYTE*>(lr.pBits) + y * 4 * lr.Pitch)[x * 4];
      wchar_t name[64];
      std::swprintf(name, 64, L"neon_scene_%d.bmp", n);
      if (FILE* f = _wfopen((ExeDir() + name).c_str(), L"wb")) {
        BITMAPFILEHEADER fh{};
        BITMAPINFOHEADER ih{};
        fh.bfType = 0x4d42;
        fh.bfOffBits = sizeof fh + sizeof ih;
        fh.bfSize = fh.bfOffBits + DWORD(px.size() * 4);
        ih.biSize = sizeof ih;
        ih.biWidth = LONG(w);
        ih.biHeight = -LONG(h);
        ih.biPlanes = 1;
        ih.biBitCount = 32;
        std::fwrite(&fh, sizeof fh, 1, f);
        std::fwrite(&ih, sizeof ih, 1, f);
        std::fwrite(px.data(), 4, px.size(), f);
        std::fclose(f);
      }
      sys->UnlockRect();
    }
  }
  if (sys) sys->Release();
  bb->Release();
}

void DumpImage();
// Neon PC: the music in Revolution's own scenes. Their routing barely reads the music (see NOTES.md: TEXCON's two
// music routes sit on group-4 layers, which the runner skips; the rest is oscillators and play), so the helper drives
// chosen layer parameters itself: each frame it walks the running bank ([G+0x155650]: 16 chain pointers from +8; a
// chain: count +0, layers from +8; a layer: type +0, ints +0x824, floats +0x8e4), keeps each layer's settings as
// they were when its scene started (keyed by chain / layer / type; again on every scene change, G+0x151ffc) and
// writes base + music to the parameters in g_neon_tweaks. A parameter the scene's own routing drives is rewritten by
// the runner anyway (it then simply doesn't follow the music).
struct NeonTweak {
  int type;     // layer type (7 TEXCON, 12 CAMERA, ...)
  int param;    // 0-15 ints, 16-31 floats, 32-47 floats added to (base + amount * level)
  int band;     // 0 bass, 1 mid, 2 treble, 3 all
  float amount; // float: base * (1 + amount * level); int: base + amount * level
};
std::vector<NeonTweak> g_neon_tweaks;
float g_neon_levels[4] = {};   // bass, mid, treble, all (0-1, smoothed)
int g_neon_tweak_test = -1;    // (investigation, dump_image 12: one tweak at full strength, -1 none)

struct NeonBase {
  const BYTE* layer;
  int chain, index, type;
  int ints[16];
  float floats[16];
};

void NeonLevels() {
  // our 20 bands (50 Hz - 16 kHz): bass 0-3, mid 4-11, treble 12-19. Each band is already scaled against its own
  // recent peak, so it sits high: the drive is the onset instead - how far the level jumps above its own ~1 s
  // average (x3, 0-1), with an instant attack and a ~0.15 s fall.
  float raw[4] = {};
  for (int b = 0; b < kNeonBands; ++b) raw[b < 4 ? 0 : b < 12 ? 1 : 2] += g_neon_bands[b];
  raw[0] /= 4.0f;
  raw[1] /= 8.0f;
  raw[2] /= 8.0f;
  raw[3] = (raw[0] + raw[1] + raw[2]) / 3.0f;
  static float slow[4] = {};
  for (int i = 0; i < 4; ++i) {
    slow[i] += (raw[i] - slow[i]) * 0.03f;   // (~1 s at 60 frames a second)
    const float onset = std::min(1.0f, std::max(0.0f, (raw[i] - slow[i]) * 3.0f));
    g_neon_levels[i] = onset > g_neon_levels[i] ? onset : g_neon_levels[i] * 0.9f;
  }
}

void NeonMusicDrive() {
  BYTE* G = *reinterpret_cast<BYTE**>(0x54d54c);
  if (!G) return;
  BYTE* bank = *reinterpret_cast<BYTE**>(G + 0x155650);
  if (!bank) return;
  static std::vector<NeonBase> bases;
  static int scene = -1;
  static const BYTE* last_bank = nullptr;
  const int now_scene = *reinterpret_cast<const int*>(G + 0x151ffc);
  if (now_scene != scene || bank != last_bank) {
    scene = now_scene;
    last_bank = bank;
    bases.clear();
    g_neon_steered.clear();
  }
  for (int c = 0; c < 16; ++c) {
    BYTE* chain = *reinterpret_cast<BYTE**>(bank + 8 + c * 4);
    if (!chain) continue;
    const int count = *reinterpret_cast<const int*>(chain);
    for (int k = 0; k < count && k < 32; ++k) {
      BYTE* layer = *reinterpret_cast<BYTE**>(chain + 8 + k * 4);
      if (!layer) continue;
      const int type = *reinterpret_cast<const int*>(layer);
      NeonBase* base = nullptr;
      for (NeonBase& b : bases)
        if (b.chain == c && b.index == k && b.type == type && b.layer == layer) base = &b;
      if (!base) {
        bases.push_back({layer, c, k, type, {}, {}});
        base = &bases.back();
        std::memcpy(base->ints, layer + 0x824, sizeof base->ints);
        std::memcpy(base->floats, layer + 0x8e4, sizeof base->floats);
      }
      for (int t = 0; t < static_cast<int>(g_neon_tweaks.size()); ++t) {
        const NeonTweak& tw = g_neon_tweaks[t];
        if (tw.type != type) continue;
        float level = g_neon_levels[tw.band & 3];
        if (g_neon_tweak_test >= -1 && (g_dump_image == 12 || g_dump_image == 15))
          level = t == g_neon_tweak_test ? 1.0f : 0.0f;
        if (tw.param >= 32)
          *reinterpret_cast<float*>(layer + 0x8e4 + (tw.param - 32) * 4) =
              base->floats[tw.param - 32] + tw.amount * level;
        else if (tw.param < 16)
          *reinterpret_cast<int*>(layer + 0x824 + tw.param * 4) =
              base->ints[tw.param] + static_cast<int>(tw.amount * level);
        else
          *reinterpret_cast<float*>(layer + 0x8e4 + (tw.param - 16) * 4) =
              base->floats[tw.param - 16] * (1.0f + tw.amount * level);
      }
      if (type == 9) NeonSteerMixer(layer);
    }
  }
}
void InstallNeonOx();

// (investigation, dump_image = 7) the game's return addresses on the stack here: every dword that points into the
// exe's code just after a call instruction (direct E8, or FF /2 indirect), innermost first.
__declspec(noinline) void LogStackCallers(const char* what) {
  const DWORD* sp = reinterpret_cast<const DWORD*>(_AddressOfReturnAddress());
  MEMORY_BASIC_INFORMATION mi{};
  VirtualQuery(sp, &mi, sizeof mi);
  const DWORD* end = reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(mi.BaseAddress) + mi.RegionSize);
  char line[1024];
  int n = std::snprintf(line, sizeof line, "%s callers:", what), found = 0;
  for (const DWORD* p = sp; p < end && p < sp + 0x1000 && found < 24; ++p) {
    const DWORD v = *p;
    if (v < 0x401006 || v >= 0x4bc000) continue;
    const BYTE* c = reinterpret_cast<const BYTE*>(v);
    const bool call = c[-5] == 0xe8 || (c[-6] == 0xff && c[-5] == 0x15) || (c[-2] == 0xff && (c[-1] & 0xf8) == 0xd0) ||
                      (c[-3] == 0xff && (c[-2] & 0x38) == 0x10) || (c[-6] == 0xff && (c[-5] & 0x38) == 0x10);
    if (!call) continue;
    n += std::snprintf(line + n, sizeof line - n, " %lx", v);
    ++found;
  }
  Log("%s\n", line);
}

// ---- Neon Rev's settings menu (stage 4, 2026-12-06): the Lightsynth Collection's menu (lsmenu.cpp - Neon's copy of
// src/menu.cpp) drawn over Neon's frame just before it is presented: nr_pixfont makes a list of coloured triangles,
// drawn here with the real Direct3D 9 calls (not our hooks: they would filter or count them) on the back buffer, the
// game's state saved and put back with a state block. No textures or buffers of ours, so a device Reset needs
// nothing. Back on the first pad or Esc opens it; while it is open the game sees no pad and no keys (HookGetState,
// HookGetData, HookPeekMessageA) and Neon keeps running behind it. Settings: neonrev.txt (nr_settings), applied by
// LoadSettings after each change. Also here: the scene's number on screen when it changes (show_scene) and the
// timed scene change (auto_change).
bool GameInFront();
volatile LONG g_pad_bits = 0;     // the first pad as HookGetState read it: 1 up 2 down 4 left 8 right 16 A 32 B 64 Back
volatile LONG g_menu_open = 0;    // the game sees no pad / keys while set
constexpr float kAccent[3] = {190 / 255.f, 1.f, 70 / 255.f};   // Neon Rev's colour (lime; the launcher's panel too)

void SelectScene(int n) { reinterpret_cast<void(__cdecl*)(int)>(0x41b370)(n); }
// Y on the pad / R on the keyboard (as Y in the collection's other programs): any scene but the one on.
void RandomScene() {
  const BYTE* G = *reinterpret_cast<BYTE* const*>(0x54d54c);
  if (!G) return;
  const int count = *reinterpret_cast<const int*>(G + 0x151f98), scene = *reinterpret_cast<const int*>(G + 0x151ffc);
  if (count < 2) return;
  int next = std::rand() % (count - 1);
  if (next >= scene) ++next;
  Log("neon: random: scene %d -> %d\n", scene, next);
  SelectScene(next);
}

// Started by the Lightsynth Collection's launcher: it writes its process id to neonrev_launcher.txt beside the
// game while Neon Rev runs (and removes it after); the launcher still running = it is waiting for us.
// (On the Deck the pid can't be checked from the game's prefix: a file the launcher keeps writing counts - FileFresh.)
bool FromLauncher() {
  const bool alive = LauncherFileAlive(ExeDir() + L"neonrev_launcher.txt", " %lu");
  Log("started by the launcher: %s\n", alive ? "yes" : "no");
  return alive;
}

void BuildMenu() {
  lsmenu::Page p;
  p.Button("Resume", lsmenu::kClose, true);
  p.Header("SCENES");
  p.Choice("Change scene by itself", "auto_change", {"off", "timer"}, {"Off", "On a timer"});
  auto timer = [] { return nr_settings::Str("auto_change", "off") == "timer"; };
  p.Number("Change every", "auto_seconds", 10, 600, 10, "%.0f s", 60)->when = timer;
  p.Choice("The timer picks", "auto_order", {"random", "next"}, {"At random", "The next one"})->when = timer;
  p.Choice("Show the scene number", "show_scene", {"1", "0"}, {"Yes", "No"});
  p.Header("MUSIC");
  p.Number("Follow the music", "neon_music", 0, 200, 10, "%.0f %%", 60);
  p.Header("PICTURE");
  p.Choice("Frames a second", "max_fps", {"60", "120", "144", "0"},
           {"60", "120 (Neon runs faster)", "144 (Neon runs faster)", "No limit (Neon runs faster)"});
  p.Choice("Borderless window", "borderless", {"1", "0"}, {"On (next start)", "Off (next start)"});
  p.Choice("Wait for the display", "vsync", {"1", "0"}, {"On (next start)", "Off (next start)"});
  p.Header("CONTROLS");
  p.Info("RB / LB, d-pad", "Next / previous scene");
  p.Info("D-pad up / down", "Ten scenes on / back");
  p.Info("Y / R", "A random scene");
  p.Info("A, X", "Neon's own play (some scenes)");
  p.Info("Left stick", "Turn the 3D (held: keeps turning)");
  p.Info("Right stick up / down", "Fly in / out, the 3D nearer");
  p.Info("Right stick left / right", "Turn, the 3D rolls");
  p.Info("LT / RT", "Stretch the 3D wide / tall");
  p.Number("Stick speed", "neon_steer", 0, 500, 10, "%.0f %%", 100);
  p.Choice("PlayStation pads", "sony_layout", {"1", "0"}, {"Read as Xbox pads", "As they are"});
  p.Info("Back / Esc", "This menu");
  p.Header("");
  p.Button(FromLauncher() ? "Return to launcher" : "Quit Neon Rev", lsmenu::kQuit, true);
  lsmenu::SetPage("NEON REV - SETTINGS", std::move(p));
  lsmenu::SetAccent(kAccent[0], kAccent[1], kAccent[2]);
  lsmenu::SetPausedNote(false);   // (Neon keeps running)
}

DWORD WINAPI QuitThread(void*) {
  Sleep(3000);
  Log("quit: the game is still running 3 s after WM_CLOSE - ended\n");
  TerminateProcess(GetCurrentProcess(), 0);
  return 0;
}
void QuitGame() {
  Log("menu: quit\n");
  if (g_window) PostMessageA(g_window, WM_CLOSE, 0, 0);
  CloseHandle(CreateThread(nullptr, 0, &QuitThread, nullptr, 0, nullptr));
}

// The scene's number when it changes (show_scene), and the timer (auto_change = timer: every auto_seconds of music -
// a quiet PC doesn't count, nor time in the menu; any change, by hand too, starts the count again).
void SceneWatch(uint64_t now_ns) {
  const BYTE* G = *reinterpret_cast<BYTE* const*>(0x54d54c);
  if (!G) return;
  const int count = *reinterpret_cast<const int*>(G + 0x151f98);
  if (count <= 0) return;
  const int scene = *reinterpret_cast<const int*>(G + 0x151ffc);
  static int last = -1;
  static double music_s = 0;
  static uint64_t prev_ns = 0;
  const double dt = prev_ns ? std::min(0.25, (now_ns - prev_ns) / 1e9) : 0.0;
  prev_ns = now_ns;
  if (scene != last) {
    if (last >= 0 && g_show_scene) {
      char text[48];
      std::snprintf(text, sizeof text, "Scene %d of %d", scene + 1, count);
      lsmenu::Toast(text, now_ns);
    }
    last = scene;
    music_s = 0;
  }
  bool music = false;
  for (int b = 0; b < kNeonBands; ++b) music |= g_neon_bands[b] > 0.05f;
  if (!g_auto_timer || !music || g_menu_open) return;
  music_s += dt;
  if (music_s < g_auto_seconds) return;
  music_s = 0;
  int next = (scene + 1) % count;
  if (g_auto_random && count > 1) {
    next = std::rand() % (count - 1);
    if (next >= scene) ++next;
  }
  Log("neon: timer: scene %d -> %d\n", scene, next);
  SelectScene(next);
}

// The Lightshow's frame instead of the menu's (g_show): the stick block, the scene changes, the launcher's watch.
void ShowFrame() {
  g_menu_open = 1;   // (the game never sees the pad or keys)
  static bool opened = false;
  if (!opened) opened = show_pad::Open(g_show_pad);
  show_pad::Block b{};
  const bool on = show_pad::Read(&b);
  g_show_rx = on ? b.rx : 0.f;
  g_show_ry = on ? b.ry : 0.f;
  const ULONGLONG now = GetTickCount64();
  static ULONGLONG off_since = 0, on_since = 0, last_check = 0;
  static bool started = false, changed_off = true;
  const BYTE* G = *reinterpret_cast<BYTE* const*>(0x54d54c);
  const bool scenes = G && *reinterpret_cast<const int*>(G + 0x151f98) > 1;
  if (scenes && !started) {   // a random scene to begin with (seeded: MenuFrame, which seeds it, never runs here)
    started = true;
    std::srand(static_cast<unsigned>(now ^ GetCurrentProcessId()));
    RandomScene();
  }
  if (on) {
    if (!on_since) on_since = now, Log("showcase: on air\n");
    off_since = 0;
    changed_off = false;
    if (scenes && !b.held && now - on_since >= 30000) {   // (on air a long while: a new scene, as VLM-2's 30 s)
      on_since = now;
      RandomScene();
    }
  } else {
    if (on_since) Log("showcase: off air\n");
    on_since = 0;
    if (!off_since) off_since = now;
    // off air 6 s (the longest way out is over): a new scene for its next turn, warmed up by then
    if (scenes && !changed_off && now - off_since >= 6000) {
      changed_off = true;
      RandomScene();
    }
  }
  if (g_show_launcher && now - last_check >= 1000) {   // the launcher gone (closed, crashed): no show to be in
    last_check = now;
    if (!ProcessAlive(g_show_launcher)) {
      Log("showcase: the launcher is gone: closing\n");
      g_show_launcher = 0;
      QuitGame();
    }
  }
}

// The menu's frame: input, the menu, the scene watch, then the drawing over the back buffer.
void MenuFrame(IDirect3DDevice9* dev) {
  if (g_show) {
    ShowFrame();
    return;
  }
  static bool ready = false;
  static ULONGLONG first_ms = 0;
  if (!ready) {
    ready = true;
    first_ms = GetTickCount64();
    std::srand(static_cast<unsigned>(first_ms));
    BuildMenu();
  }
  const uint64_t now = lsmenu::NowNs();
  const LONG bits = g_pad_bits;
  const bool front = GameInFront();
  auto key = [&](int vk) { return front && (GetAsyncKeyState(vk) & 0x8000) != 0; };
  lsmenu::Nav nav;
  nav.up = (bits & 1) || key(VK_UP);
  nav.down = (bits & 2) || key(VK_DOWN);
  nav.left = (bits & 4) || key(VK_LEFT);
  nav.right = (bits & 8) || key(VK_RIGHT);
  nav.ok = (bits & 16) || key(VK_RETURN) || key('Z');
  nav.back = (bits & 32) || (bits & 64) || key(VK_ESCAPE) || key(VK_BACK);
  nav.cancel = (bits & 64) || key(VK_ESCAPE);
  static bool opener_was = true;   // (held at the start: not a press)
  const bool opener = (bits & 64) || key(VK_ESCAPE);
  if (!lsmenu::IsOpen()) {
    if (opener && !opener_was) {
      lsmenu::Open(false);
      Log("menu: open\n");
    }
  } else if (lsmenu::Update(nav, now) == lsmenu::kQuit) {
    QuitGame();
  }
  opener_was = opener;
  static bool r_was = true;   // R: a random scene (as Y)
  const bool r = key('R');
  if (r && !r_was && !lsmenu::IsOpen()) RandomScene();
  r_was = r;
  static bool test_opened = false;   // (tests: menu_at = S opens it, every section, S s after the first frame)
  if (g_menu_at > 0 && !test_opened && GetTickCount64() - first_ms >= ULONGLONG(g_menu_at) * 1000) {
    test_opened = true;
    lsmenu::Open(true);
    Log("menu: open (menu_at)\n");
  }
  static bool was_open = false;
  if (was_open && !lsmenu::IsOpen()) Log("menu: closed\n");
  was_open = lsmenu::IsOpen();
  g_menu_open = lsmenu::IsOpen() ? 1 : 0;
  static int applied = 0;
  if (nr_settings::Version() != applied) {   // a change in the menu: into effect now
    applied = nr_settings::Version();
    LoadSettings();
  }
  SceneWatch(now);

  IDirect3DSurface9* bb = nullptr;
  if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) return;
  D3DSURFACE_DESC desc{};
  bb->GetDesc(&desc);
  pixfont::BeginFrame();
  if (lsmenu::Shown()) lsmenu::Draw(int(desc.Width), int(desc.Height));
  lsmenu::DrawToast(int(desc.Width), int(desc.Height), now);
  pixfont::EndFrame();
  const std::vector<pixfont::Vertex>& v = pixfont::Vertices();
  if (v.empty()) {
    bb->Release();
    return;
  }
  IDirect3DStateBlock9* sb = nullptr;
  const HRESULT sh = dev->CreateStateBlock(D3DSBT_ALL, &sb);
  if (FAILED(sh) || !sb) {
    static bool logged = false;
    if (!logged) logged = true, Log("menu: CreateStateBlock failed (%08lx): not drawn\n", sh);
    bb->Release();
    return;
  }
  IDirect3DSurface9 *old_rt = nullptr, *old_ds = nullptr;
  dev->GetRenderTarget(0, &old_rt);
  dev->GetDepthStencilSurface(&old_ds);
  g_set_rt(dev, 0, bb);
  dev->SetDepthStencilSurface(nullptr);
  const D3DVIEWPORT9 vp{0, 0, desc.Width, desc.Height, 0.f, 1.f};
  dev->SetViewport(&vp);
  dev->SetVertexShader(nullptr);
  dev->SetPixelShader(nullptr);
  dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
  dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
  dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
  dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
  dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
  dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
  dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
  dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
  dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
  dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
  dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
  dev->SetRenderState(D3DRS_LIGHTING, FALSE);
  dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
  dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
  dev->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
  dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
  dev->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
  dev->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
  dev->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
  g_set_texture(dev, 0, nullptr);
  dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
  dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
  dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
  dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
  dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
  if (SUCCEEDED(g_begin_scene(dev))) {
    constexpr size_t kChunk = 3 * 20000;
    for (size_t i = 0; i < v.size(); i += kChunk) {
      const size_t n = std::min(kChunk, v.size() - i);
      g_draw_up(dev, D3DPT_TRIANGLELIST, UINT(n / 3), &v[i], sizeof(pixfont::Vertex));
    }
    g_end_scene(dev);
  }
  g_set_rt(dev, 0, old_rt);
  dev->SetDepthStencilSurface(old_ds);
  sb->Apply();
  sb->Release();
  if (old_rt) old_rt->Release();
  if (old_ds) old_ds->Release();
  bb->Release();
}

HRESULT STDMETHODCALLTYPE HookPresent(IDirect3DDevice9* dev, const RECT* src, const RECT* dst, HWND w, const RGNDATA* rgn) {
  {
    static bool f10 = false;
    // (dump_image 13: one frame captured 15 s in, without a key - Neon PC's composite draws)
    static ULONGLONG cap_first = 0;
    if (!cap_first) cap_first = GetTickCount64();
    const bool timed = g_dump_image == 13 && GetTickCount64() - cap_first > 15000 && GetTickCount64() - cap_first < 15100;
    static bool cap_scene = false;   // (scene 5 - ribbons, rings - picked at 10 s)
    if (g_dump_image == 13 && !cap_scene && GetTickCount64() - cap_first > 10000) {
      cap_scene = true;
      reinterpret_cast<void(__cdecl*)(int)>(0x41b370)(5);
    }
    const bool down = (g_dump_image == 5 && (GetAsyncKeyState(VK_F10) & 0x8000) != 0) || timed;
    if (g_cap) {
      g_cap = false;
      Log("cap end of frame (%d lines)\n", g_cap_lines);
      SaveBackBuffer(dev);
    } else if (down && !f10) {
      g_cap = true;
      g_cap_lines = 0;
      Log("cap frame start\n");
    }
    f10 = down;
  }
  if (g_show_probe > 0) {   // (tests: what the game draws over time - the back buffer before it is shown)
    static ULONGLONG probe_last = 0;
    const ULONGLONG now = GetTickCount64();
    if (now - probe_last >= ULONGLONG(g_show_probe) * 1000) {
      probe_last = now;
      const BYTE* G = *reinterpret_cast<BYTE* const*>(0x54d54c);
      Log("probe: scene %d, steer %.3f %.3f %.3f %.3f, %zu mixers\n", G ? *reinterpret_cast<const int*>(G + 0x151ffc) : -1,
          g_neon_steer[0], g_neon_steer[1], g_neon_steer[2], g_neon_steer[3], g_neon_steered.size());
      for (const NeonSteered& m : g_neon_steered) {
        const float* f = reinterpret_cast<const float*>(m.layer + 0x8e4);
        Log("probe:   mixer %p f %.4f %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f %.4f\n", static_cast<void*>(m.layer),
            f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9]);
      }
      SaveBackBuffer(dev);
    }
  }
  if (g_neon) {   // Neon PC: the game's soundtrack silenced (the scenes follow what the PC plays - its loopback)
    // 0x4134c0 plays it straight from the wave bank [0x564bb0] (IXACT3WaveBank::Play, vtable 5), keeps the playing
    // IXACT3Wave in [0x56593c] and sets its volume (IXACT3Wave::SetVolume, vtable 6) from the float [0x56592c], all
    // under the critical section 0x5657b8. Waves played that way ignore category volumes (silencing "Music", then
    // "Global", left it playing - owner, 2026-12-05): so the float set to 0, and the playing wave's volume, every
    // second from 5 s after the first frame (XACT starts after Neon).
    static ULONGLONG first = 0, last = 0;
    const ULONGLONG now_ms = GetTickCount64();
    if (!first) first = now_ms;
    if (now_ms - first >= 5000 && now_ms - last >= 1000) {
      last = now_ms;
      auto* lock = reinterpret_cast<CRITICAL_SECTION*>(0x5657b8);
      EnterCriticalSection(lock);
      *reinterpret_cast<float*>(0x56592c) = 0.0f;
      void* wave = *reinterpret_cast<void**>(0x56593c);
      using SetVolumeFn = HRESULT(STDMETHODCALLTYPE*)(void*, float);
      const HRESULT hr = wave ? reinterpret_cast<SetVolumeFn>(Vtbl(wave)[6])(wave, 0.0f) : S_FALSE;
      LeaveCriticalSection(lock);
      static void* logged = nullptr;
      if (wave != logged) {
        logged = wave;
        Log("neon: the game's soundtrack silenced (wave %p) -> %08lx\n", wave, hr);
      }
    }
  }
  if (g_neon) {   // Neon PC: this frame's bands (read by the next frame's history loop)
    NeonAnalyse();
    NeonLevels();
    if (g_neon_tweaks.empty()) {
      // The wiring (2026-12-05): TEXCON f4 / f5 / f6 are the red / green / blue gains of each chain's final picture
      // (a test at full strength, dump_image 12: f4 x1.8 floods it red, f6 violet-blue, f5 adds green; f12, f9, f0,
      // f1 and CAMERA f4 showed nothing in scene 10). Bass -> red, mid -> green, treble -> blue; strength neon_music
      // (60 %: 0.9 was "a little strong" - owner, 2026-12-05).
      const float k = g_neon_music / 100.0f;
      g_neon_tweaks = {{7, 20, 0, k}, {7, 21, 1, k}, {7, 22, 2, k}};
    }
    if (g_dump_image != 15)   // (neon_music changed in the menu: at once)
      for (NeonTweak& t : g_neon_tweaks) t.amount = g_neon_music / 100.0f;
    NeonCameraUpdate();
    NeonMusicDrive();
    if (g_dump_image == 11) {   // (investigation: a pulse instead of the music - all bands 1 for 250 ms, 0 for 250 ms)
      const bool on = (GetTickCount64() / 250) % 2 == 0;
      for (int b = 0; b < kNeonBands; ++b) g_neon_bands[b] = on ? 1.0f : 0.0f;
    }
    static ULONGLONG last_log = 0;
    if (GetTickCount64() - last_log > 5000) {
      last_log = GetTickCount64();
      // ours, and the game's own (G+0x56c on, what the history loop 0x41ac57 read before the patch) for comparison
      char digits[kNeonBands + 1] = {}, game[kNeonBands + 1] = {};
      const BYTE* G = *reinterpret_cast<BYTE* const*>(0x54d54c);
      for (int b = 0; b < kNeonBands; ++b) {
        digits[b] = char('0' + std::min(9, std::max(0, int(g_neon_bands[b] * 10.0f))));
        const float v = G ? *reinterpret_cast<const float*>(G + 0x56c + 4 * b) : 0.0f;
        game[b] = char('0' + std::min(9, std::max(0, int(v * 10.0f))));
      }
      Log("neon bands %s (the game's own %s)\n", digits, game);
    }
  }
  if (g_neon && g_dump_image == 15) {   // (investigation: MIXER's floats, one at a time, on scene 5)
    g_neon_tweaks = {{9, 32, 3, 0.02f}, {9, 33, 3, 0.02f}, {9, 18, 3, 4.0f}, {9, 36, 3, 0.5f}, {9, 37, 3, 0.3f},
                     {9, 38, 3, 0.3f}, {9, 39, 3, 0.3f}, {9, 40, 3, 0.3f}, {9, 41, 3, 0.5f}};
  }
  if (g_neon && (g_dump_image == 12 || g_dump_image == 15)) {   // (investigation: which parameters show - one tweak
    // at full strength for 3 s, then 3 s of none, from 14 s; scene 10 (15: scene 5) from 10 s)
    static ULONGLONG first = 0;
    if (!first) first = GetTickCount64();
    const ULONGLONG t = GetTickCount64() - first;
    static bool picked = false;
    if (!picked && t > 10000) {
      picked = true;
      reinterpret_cast<void(__cdecl*)(int)>(0x41b370)(g_dump_image == 15 ? 5 : 10);
      Log("tweak test: scene %d\n", g_dump_image == 15 ? 5 : 10);
    }
    int want = -1;
    if (t >= 14000) {
      const int phase = static_cast<int>((t - 14000) / 3000);
      if (phase % 2 == 1 && phase / 2 < static_cast<int>(g_neon_tweaks.size())) want = phase / 2;
    }
    if (want != g_neon_tweak_test) {
      g_neon_tweak_test = want;
      if (want >= 0) Log("tweak test: %d (type %d param %d)\n", want, g_neon_tweaks[want].type, g_neon_tweaks[want].param);
      else Log("tweak test: none\n");
    }
  }
  if (g_neon && g_dump_image == 11) {   // (investigation: does the band history reach the layers? see the pulse)
    static ULONGLONG first = 0, last_slot = 0;
    if (!first) first = GetTickCount64();
    const ULONGLONG now_ms = GetTickCount64(), t = now_ms - first;
    BYTE* G = *reinterpret_cast<BYTE**>(0x54d54c);
    static int picked = 0;
    if (G && picked == 0 && t > 10000) { picked = 1; reinterpret_cast<void(__cdecl*)(int)>(0x41b370)(5); Log("pulse test: scene 5\n"); }
    if (G && picked == 1 && t > 20000) { picked = 2; reinterpret_cast<void(__cdecl*)(int)>(0x41b370)(10); Log("pulse test: scene 10\n"); }
    static ULONGLONG last_sum = 0;
    if (G && now_ms - last_sum >= 1000) {
      last_sum = now_ms;
      double bands = 0, ring = 0, block = 0;
      for (int i = 0; i < 512 * 28; ++i) bands += std::fabs(reinterpret_cast<const float*>(G + 0x143d50)[i]);
      for (int i = 0; i < 512 * 144; ++i) ring += std::fabs(reinterpret_cast<const float*>(G + 0x310f0)[i]);
      for (int i = 0; i < 144; ++i) block += std::fabs(reinterpret_cast<const float*>(G + 0x30df0)[i]);
      // the mod programs' switch: 0x41b5f0 runs a layer's program only if [[[G+0x790f0] + 8] + 0x9a8] != 0 (the
      // runner 0x420d54 passes [[G+0x790f0] + 8]) - a pointer, not a flag: forcing it to 1 broke the game
      BYTE* gbank = *reinterpret_cast<BYTE**>(G + 0x790f0);
      BYTE* gfirst = gbank ? *reinterpret_cast<BYTE**>(gbank + 8) : nullptr;
      int* mod_on = gfirst ? reinterpret_cast<int*>(gfirst + 0x9a8) : nullptr;
      const int was = mod_on ? *mod_on : -1;
      Log("pulse test: music steps %ld, mode %d, totals: band history %.4g, music ring %.4g, block %.4g; switch %p -> %p +0x9a8 = %d%s\n",
          g_music_steps, *reinterpret_cast<const int*>(G + 0x30dec), bands, ring, block, static_cast<void*>(gbank),
          static_cast<void*>(gfirst), was, t > 20000 ? " (after 20 s)" : "");
    }
    const ULONGLONG slot = (now_ms + 125) / 250;   // mid-phase
    const bool window = (t > 15000 && t < 19000) || (t > 25000 && t < 29000);
    if (G && window && slot != last_slot && (now_ms + 125) % 250 < 40) {
      last_slot = slot;
      const bool on = (now_ms / 250) % 2 == 0;
      char line[8192];
      int n = std::snprintf(line, sizeof line, "pulse %s: music block", on ? "ON " : "off");
      const float* blk = reinterpret_cast<const float*>(G + 0x30df0);
      for (int i = 0; i < 144 && n < 1000; ++i)
        if (blk[i] != 0.0f) n += std::snprintf(line + n, sizeof line - n, " %d:%.2g", i, blk[i]);
      n += std::snprintf(line + n, sizeof line - n, " | history now");
      const int frame = *reinterpret_cast<const int*>(G + 0x153544) & 0x1ff;   // (the loop's frame index; rows of 28 floats: 0x2e43 * 0x70 = 0x143d50)
      for (int b = 0; b < 24; ++b)
        n += std::snprintf(line + n, sizeof line - n, " %.2g",
                           *reinterpret_cast<const float*>(G + 0x143d50 + 112 * frame + 4 * b));
      Log("%s\n", line);
      const BYTE* bank = *reinterpret_cast<BYTE* const*>(G + 0x155650);
      for (int c = 0; bank && c < 16; ++c) {
        const BYTE* chain = *reinterpret_cast<BYTE* const*>(bank + 8 + c * 4);
        if (!chain) continue;
        const int count = *reinterpret_cast<const int*>(chain);
        for (int k = 0; k < count && k < 32; ++k) {
          const BYTE* layer = *reinterpret_cast<BYTE* const*>(chain + 8 + k * 4);
          if (!layer) continue;
          int m = std::snprintf(line, sizeof line, "pulse %s:   c%d l%d type %d a %d i", on ? "ON " : "off", c, k,
                                *reinterpret_cast<const int*>(layer), *reinterpret_cast<const int*>(layer + 4));
          for (int i = 0; i < 16; ++i) m += std::snprintf(line + m, sizeof line - m, " %d", *reinterpret_cast<const int*>(layer + 0x824 + i * 4));
          m += std::snprintf(line + m, sizeof line - m, " f");
          for (int i = 0; i < 16; ++i) m += std::snprintf(line + m, sizeof line - m, " %.4g", *reinterpret_cast<const float*>(layer + 0x8e4 + i * 4));
          // the layer's mod program (0x41b5f0): outputs layer+0xae0 (8 rows x 4 lanes) and the copies at +0xa60; its
          // bytes from layer+0xce0 (flags -0x3f, inputs -0x1f, codes 0 / +1 around layer+0xd1f)
          m += std::snprintf(line + m, sizeof line - m, " mod");
          for (int i = 0; i < 32; ++i) m += std::snprintf(line + m, sizeof line - m, " %.4g", *reinterpret_cast<const float*>(layer + 0xae0 + i * 4));
          m += std::snprintf(line + m, sizeof line - m, " copy");
          for (int i = 0; i < 32; ++i) m += std::snprintf(line + m, sizeof line - m, " %.4g", *reinterpret_cast<const float*>(layer + 0xa60 + i * 4));
          // the layer's live routing (as the runner 0x420ee6 reads it): count +0x90, groups of 0xa0 from +0x94 (entry
          // count +0), entries of 0x8c from group+0x64 (kind -0x48, word count +0, 16 words +4, first parameter byte
          // +0x24): "kind/first:source.op" for every word with a source
          m += std::snprintf(line + m, sizeof line - m, " routes");
          const int groups = *reinterpret_cast<const int*>(layer + 0x90);
          for (int gi = 0; gi < groups && gi < 16; ++gi) {
            const BYTE* grp = layer + 0x94 + gi * 0xa0;
            const int entries = *reinterpret_cast<const int*>(grp);
            for (int e = 0; e < entries && e < 4; ++e) {
              const BYTE* ent = grp + 0x64 + e * 0x8c;
              const int kind = *reinterpret_cast<const int*>(ent - 0x48), words = *reinterpret_cast<const int*>(ent);
              const int first = ent[0x24] & 0x3f;
              for (int w = 0; w < words && w < 16; ++w) {
                const WORD word = *reinterpret_cast<const WORD*>(ent + 4 + 2 * w);
                const int src = word & 0xff;
                if (src && src != 0xff)
                  m += std::snprintf(line + m, sizeof line - m, " %d/%d:%d.%d", kind, first + w, src, (word >> 8) & 3);
              }
            }
          }
          m += std::snprintf(line + m, sizeof line - m, " prog");
          for (int i = 0; i < 0x80; ++i) m += std::snprintf(line + m, sizeof line - m, "%02x", layer[0xce0 + i]);
          Log("%s\n", line);
        }
      }
    }
  }
  if (g_neon && g_dump_image == 10) {   // (investigation: Neon's pad play - scene 5 from 10 s; every second the
    // gate flags and the stick block G+0x1535bc (HookGetState sets the sticks in phases from 15 s))
    static ULONGLONG first = 0, last = 0;
    if (!first) first = last = GetTickCount64();
    const ULONGLONG now_ms = GetTickCount64();
    BYTE* G = *reinterpret_cast<BYTE**>(0x54d54c);
    static bool picked = false;
    if (G && !picked && now_ms - first > 10000) {
      picked = true;
      reinterpret_cast<void(__cdecl*)(int)>(0x41b370)(g_test_scene);
      Log("neon test: scene %d\n", *reinterpret_cast<const int*>(G + 0x151ffc));
    }
    if (G && now_ms - last >= 1000) {
      last = now_ms;
      const float* st = reinterpret_cast<const float*>(G + 0x1535bc);
      Log("neon test: gate %d flag %d g554 %d new %d stick block %g %g %g %g | %g %g %g %g | %g %g %g %g\n",
          *reinterpret_cast<const int*>(0x54d3c8), *reinterpret_cast<const int*>(G + 0x152144),
          *reinterpret_cast<const int*>(G + 0x554), *reinterpret_cast<const int*>(G + 0x1535b8), st[0], st[1],
          st[2], st[3], st[4], st[5], st[6], st[7], st[8], st[9], st[10], st[11]);
      // (the per-frame source block G+0x30df0, 144 floats: Neon's sources from 37 up; non-zero entries)
      char line[2048];
      int n = std::snprintf(line, sizeof line, "neon test: buttons %08lx %08lx mode %d block",
                            *reinterpret_cast<const DWORD*>(G + 0x152118),
                            *reinterpret_cast<const DWORD*>(G + 0x15211c), *reinterpret_cast<const int*>(G + 0x152020));
      const float* blk = reinterpret_cast<const float*>(G + 0x30df0);
      for (int i = 0; i < 144 && n < 1900; ++i)
        if (blk[i] != 0.0f) n += std::snprintf(line + n, sizeof line - n, " %d:%.3g", i, blk[i]);
      Log("%s\n", line);
      // (each layer's source values from 37 up: layer + 0x7e0 + 16 * source + 4 * group - non-zero ones, sources
      // 37-63, for every layer in the running bank)
      const BYTE* bank = *reinterpret_cast<BYTE* const*>(G + 0x155650);
      for (int c = 0; bank && c < 16; ++c) {
        const BYTE* chain = *reinterpret_cast<BYTE* const*>(bank + 8 + c * 4);
        if (!chain) continue;
        const int count = *reinterpret_cast<const int*>(chain);
        for (int k = 0; k < count && k < 32; ++k) {
          const BYTE* layer = *reinterpret_cast<BYTE* const*>(chain + 8 + k * 4);
          if (!layer) continue;
          int m = std::snprintf(line, sizeof line, "neon test:   chain %d layer %d type %d a %d src", c, k,
                                *reinterpret_cast<const int*>(layer), *reinterpret_cast<const int*>(layer + 4));
          bool any = false;
          for (int src = 37; src < 64 && m < 1900; ++src)
            for (int g = 0; g < 4; ++g) {
              const float v = *reinterpret_cast<const float*>(layer + 0x7e0 + 16 * src + 4 * g);
              if (v != 0.0f) {
                m += std::snprintf(line + m, sizeof line - m, " %d.%d:%.3g", src, g, v);
                any = true;
              }
            }
          if (any) Log("%s\n", line);
        }
      }
    }
  }
  if (g_neon && g_dump_image == 8) {   // (investigation: Neon's presets - Next (0x41b440) every 4 s from 10 s)
    static ULONGLONG first = 0, last = 0;
    if (!first) first = last = GetTickCount64();
    const ULONGLONG now_ms = GetTickCount64();
    static ULONGLONG dumped = 0;
    if (now_ms - first > 10000 && now_ms - last >= 2000 && dumped != last) {
      // (investigation: the live layers 2 s into each preset, as the Lightsynth Neon's --neon_dump_state: the bank
      // 0x41bf10 runs ([G+0x155650]) - 16 chain pointers from +8; a chain: count +0, layers from +8; a layer: type
      // +0, a +4, ints +0x824, floats +0x8e4, on +0x9b8)
      dumped = last;
      const BYTE* G = *reinterpret_cast<BYTE* const*>(0x54d54c);
      const int preset = *reinterpret_cast<const int*>(G + 0x151ffc);
      char path[MAX_PATH];
      std::snprintf(path, sizeof path, "neon_state_%d.txt", preset);
      if (FILE* f = std::fopen(path, "w")) {
        const BYTE* bank = *reinterpret_cast<BYTE* const*>(G + 0x155650);
        std::fprintf(f, "revolution preset %d bank %p out %d\n", preset, static_cast<const void*>(bank),
                     bank ? *reinterpret_cast<const int*>(bank + 4) : -1);
        for (int c = 0; bank && c < 16; ++c) {
          const BYTE* chain = *reinterpret_cast<BYTE* const*>(bank + 8 + c * 4);
          if (!chain) continue;
          const int count = *reinterpret_cast<const int*>(chain);
          std::fprintf(f, "chain %d: %d layers\n", c, count);
          for (int k = 0; k < count && k < 32; ++k) {
            const BYTE* layer = *reinterpret_cast<BYTE* const*>(chain + 8 + k * 4);
            if (!layer) continue;
            std::fprintf(f, "  type %d a %d on %d i", *reinterpret_cast<const int*>(layer),
                         *reinterpret_cast<const int*>(layer + 4), *reinterpret_cast<const int*>(layer + 0x9b8));
            for (int i = 0; i < 16; ++i) std::fprintf(f, " %d", *reinterpret_cast<const int*>(layer + 0x824 + i * 4));
            std::fprintf(f, " f");
            for (int i = 0; i < 16; ++i) std::fprintf(f, " %g", *reinterpret_cast<const float*>(layer + 0x8e4 + i * 4));
            std::fprintf(f, "\n");
          }
        }
        std::fclose(f);
      }
      SaveBackBufferSmall(dev, preset);   // (and what it looks like: neon_scene_<n>.bmp, a quarter size)
    }
    if (now_ms - first > 10000 && now_ms - last > 4000) {
      last = now_ms;
      const BYTE* G = *reinterpret_cast<BYTE* const*>(0x54d54c);
      Log("neon preset %d: chain textures on screen %08lx\n", *reinterpret_cast<const int*>(G + 0x151ffc),
          g_neon_screen_chains);
      g_neon_screen_chains = 0;
      const int at_end = reinterpret_cast<int(__cdecl*)()>(0x41b440)();
      Log("neon preset: next -> %d of %d (slot %d bank %d)%s\n", *reinterpret_cast<const int*>(G + 0x151ffc),
          *reinterpret_cast<const int*>(G + 0x151f98), *reinterpret_cast<const int*>(G + 0x151d88),
          *reinterpret_cast<const int*>(G + 0x151d8c), at_end ? " (at the end)" : "");
    }
  }
  if (g_dump_image == 7) {   // (investigation: who presents - 12 s and 13 s after the first present)
    static ULONGLONG first = 0;
    static int logged = 0;
    if (!first) first = GetTickCount64();
    const ULONGLONG ms = GetTickCount64() - first;
    if ((logged == 0 && ms > 12000) || (logged == 1 && ms > 13000)) {
      ++logged;
      LogStackCallers("Present");
    }
  }
  if (g_dump_image == 6) {   // (investigation: the image dump without a pad - 15 s after the first present)
    static ULONGLONG first = 0;
    static bool dumped = false;
    if (!first) first = GetTickCount64();
    if (!dumped && GetTickCount64() - first > 15000) {
      dumped = true;
      DumpImage();
    }
  }
  static LARGE_INTEGER freq, t0, last_end;
  static int frames = 0;
  static double work = 0, work_max = 0;   // the frames' own time (from the last present's return to this call), ms
  if (!freq.QuadPart) { QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&t0); }
  ++frames;
  LARGE_INTEGER now;
  QueryPerformanceCounter(&now);
  if (last_end.QuadPart) {
    const double ms = double(now.QuadPart - last_end.QuadPart) * 1000.0 / double(freq.QuadPart);
    work += ms;
    if (ms > work_max) work_max = ms;
  }
  const double s = double(now.QuadPart - t0.QuadPart) / double(freq.QuadPart);
  if (s >= 5.0) {
    Log("%.1f presents/s, textures made %d, render target switches %d, frame work %.1f ms (max %.1f)\n", frames / s,
        g_textures, g_rt_switches, frames ? work / frames : 0.0, work_max);
    if (g_cap_bytes || g_cap_create_buf)
      Log("  visualiser input: %.0f bytes/s, peak %.1f%%, rms %.2f%%\n", g_cap_bytes / s, g_cap_peak * 100.0 / 32768,
          g_cap_samples ? std::sqrt(g_cap_sumsq / double(g_cap_samples)) * 100.0 / 32768 : 0.0);
    if (g_fails_new) Log("  failed calls so far: %s\n", FailSummary().c_str());
    frames = 0, work = work_max = 0, g_textures = g_rt_switches = 0;
    g_cap_bytes = 0, g_cap_peak = 0, g_cap_sumsq = 0, g_cap_samples = 0, g_fails_new = 0;
    t0 = now;
  }
  MenuFrame(dev);
  Cap();
  const HRESULT hr = g_present(dev, src, dst, w, rgn);
  QueryPerformanceCounter(&last_end);
  return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateDevice(IDirect3D9* d3d, UINT adapter, D3DDEVTYPE type, HWND focus, DWORD flags,
                                           D3DPRESENT_PARAMETERS* p, IDirect3DDevice9** out) {
  LogParams("CreateDevice (game)", p);
  Adjust(p, focus);
  LogParams("CreateDevice (used)", p);
  const HRESULT hr = g_create(d3d, adapter, type, focus, flags, p, out);
  Log("CreateDevice -> %08lx\n", hr);
  static bool neon_ox = false;
  if (!neon_ox) {
    neon_ox = true;
    InstallNeonOx();
  }
  if (SUCCEEDED(hr) && out && *out) {
    PatchVtbl(*out, 16, reinterpret_cast<void*>(&HookReset), reinterpret_cast<void**>(&g_reset));
    PatchVtbl(*out, 17, reinterpret_cast<void*>(&HookPresent), reinterpret_cast<void**>(&g_present));
    PatchVtbl(*out, 23, reinterpret_cast<void*>(&HookCreateTexture), reinterpret_cast<void**>(&g_create_texture));
    PatchVtbl(*out, 65, reinterpret_cast<void*>(&HookSetTexture), reinterpret_cast<void**>(&g_set_texture));
    PatchVtbl(*out, 30, reinterpret_cast<void*>(&HookUpdSurf), reinterpret_cast<void**>(&g_upd_surf));
    PatchVtbl(*out, 31, reinterpret_cast<void*>(&HookUpdTex), reinterpret_cast<void**>(&g_upd_tex));
    PatchVtbl(*out, 69, reinterpret_cast<void*>(&HookSetSampler), reinterpret_cast<void**>(&g_set_sampler));
    PatchVtbl(*out, 37, reinterpret_cast<void*>(&HookSetRenderTarget), reinterpret_cast<void**>(&g_set_rt));
    PatchVtbl(*out, 3, reinterpret_cast<void*>(&HookTestCoop), reinterpret_cast<void**>(&g_test_coop));
    PatchVtbl(*out, 26, reinterpret_cast<void*>(&HookCreateVB), reinterpret_cast<void**>(&g_create_vb));
    PatchVtbl(*out, 27, reinterpret_cast<void*>(&HookCreateIB), reinterpret_cast<void**>(&g_create_ib));
    PatchVtbl(*out, 28, reinterpret_cast<void*>(&HookCreateRT), reinterpret_cast<void**>(&g_create_rt));
    PatchVtbl(*out, 29, reinterpret_cast<void*>(&HookCreateDS), reinterpret_cast<void**>(&g_create_ds));
    PatchVtbl(*out, 34, reinterpret_cast<void*>(&HookStretch), reinterpret_cast<void**>(&g_stretch));
    PatchVtbl(*out, 41, reinterpret_cast<void*>(&HookBeginScene), reinterpret_cast<void**>(&g_begin_scene));
    PatchVtbl(*out, 42, reinterpret_cast<void*>(&HookEndScene), reinterpret_cast<void**>(&g_end_scene));
    PatchVtbl(*out, 81, reinterpret_cast<void*>(&HookDraw), reinterpret_cast<void**>(&g_draw));
    PatchVtbl(*out, 82, reinterpret_cast<void*>(&HookDrawIdx), reinterpret_cast<void**>(&g_draw_idx));
    PatchVtbl(*out, 83, reinterpret_cast<void*>(&HookDrawUP), reinterpret_cast<void**>(&g_draw_up));
    PatchVtbl(*out, 84, reinterpret_cast<void*>(&HookDrawIdxUP), reinterpret_cast<void**>(&g_draw_idx_up));
    PatchVtbl(*out, 91, reinterpret_cast<void*>(&HookCreateVS), reinterpret_cast<void**>(&g_create_vs));
    PatchVtbl(*out, 106, reinterpret_cast<void*>(&HookCreatePS), reinterpret_cast<void**>(&g_create_ps));
  }
  return hr;
}

// The first pad's raw axes, as the game reads them (GetDeviceState hook below): lX lY lZ lRx lRy lRz, range
// -1000..1000 (the game sets it). The sticks' steering reads them.
volatile LONG g_raw_axes[6] = {};
volatile LONG g_raw_valid = 0;

float RawAxis(LONG idx) {
  float v = static_cast<float>(g_raw_axes[idx]) / 1000.0f;
  return v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v;
}

bool PatchCode(DWORD addr, const BYTE* expect, const BYTE* with, size_t n, const char* what);

// ---- (investigation, neon_ox = <path>) Neon inside Revolution: the start-up (0x404c40) calls LoadModules 0x40ad30
// (&ctx, data, size, 2, textures[2], device) at 0x406a6f with modules3.ox from chunk.chunk; this hands it another
// .ox (the Xbox 360 dashboard's) instead, to see whether the PC engine runs those presets. ----
typedef int(__cdecl* LoadModulesFn)(void**, const void*, DWORD, int, void*, void*);
// The music routing of each layer type: which parameter follows which music source. Both engines copy it from the
// type's table (0x53be30 here) into every layer they make; Revolution's 2009 tables mostly route nothing - its own
// presets bring their routing - while the dashboard's 2005 presets rely on the type's own. tools/neon_ox_convert.py
// writes the dashboard's as <neon_ox>.routes ("type kind first count w0..w15", hex words): put into Revolution's
// tables (+0x90 group count; groups of 0xa0 from +0x94: entry count, entries of 0x8c from +0x64: kind at -0x48,
// count +0, 16 source words +4, first parameter byte +0x24). Kind 4: one word per parameter (first + i: 0-15 ints,
// 16-31 floats); kinds 2 / 9 (two words a parameter): copied when the dashboard has one at the same first parameter.
void ApplyDashboardRoutes() {
  char path[MAX_PATH + 8];
  std::snprintf(path, sizeof path, "%s.routes", g_neon_ox);
  FILE* f = std::fopen(path, "r");
  if (!f) {
    Log("neon_ox: no %s - Revolution's own music routing\n", path);
    return;
  }
  struct Route { int kind, first, count; WORD words[16]; };
  std::vector<Route> routes[35];
  char line[256];
  while (std::fgets(line, sizeof line, f)) {
    int ty = 0;
    Route r{};
    unsigned w[16] = {};
    if (std::sscanf(line, "%d %d %d %d %x %x %x %x %x %x %x %x %x %x %x %x %x %x %x %x", &ty, &r.kind, &r.first,
                    &r.count, &w[0], &w[1], &w[2], &w[3], &w[4], &w[5], &w[6], &w[7], &w[8], &w[9], &w[10], &w[11],
                    &w[12], &w[13], &w[14], &w[15]) == 20 && ty >= 0 && ty < 35) {
      for (int i = 0; i < 16; ++i) r.words[i] = static_cast<WORD>(w[i]);
      routes[ty].push_back(r);
    }
  }
  std::fclose(f);
  static const int kNeonTypes[] = {0, 1, 2, 4, 6, 7, 8, 9, 11, 12, 15, 19, 22, 23, 26, 27, 30, 31, 32};
  int changed = 0;
  for (int ty : kNeonTypes) {
    WORD by_param[32] = {};
    for (const Route& r : routes[ty])
      if (r.kind == 4)
        for (int i = 0; i < r.count && i < 16; ++i)
          if (r.first + i < 32) by_param[r.first + i] = r.words[i];
    BYTE* table = *reinterpret_cast<BYTE**>(0x53be30 + ty * 4);
    if (!table) continue;
    DWORD old = 0;
    VirtualProtect(table, 0xf84, PAGE_READWRITE, &old);
    const int groups = *reinterpret_cast<int*>(table + 0x90);
    for (int g = 0; g < groups && g < 16; ++g) {
      BYTE* group = table + 0x94 + g * 0xa0;
      const int entries = *reinterpret_cast<int*>(group);
      for (int e = 0; e < entries && e < 4; ++e) {
        BYTE* entry = group + 0x64 + e * 0x8c;
        const int kind = *reinterpret_cast<int*>(entry - 0x48), count = *reinterpret_cast<int*>(entry);
        const int first = entry[0x24] & 0x3f;
        auto* words = reinterpret_cast<WORD*>(entry + 4);
        if (kind == 4) {
          for (int i = 0; i < count && i < 16; ++i) {
            const WORD w = first + i < 32 ? by_param[first + i] : 0;
            if (words[i] != w) words[i] = w, ++changed;
          }
        } else if (kind == 2 || kind == 9) {
          for (const Route& r : routes[ty])
            if (r.kind == kind && r.first == first)
              for (int i = 0; i < count && i < 16; ++i)
                if (words[i] != r.words[i]) words[i] = r.words[i], ++changed;
        }
      }
    }
    VirtualProtect(table, 0xf84, old, &old);
  }
  Log("neon_ox: the dashboard's music routing (%s): %d source words changed\n", path, changed);
}

int __cdecl LoadModulesStub(void** ctx, const void* data, DWORD size, int mode, void* tex, void* dev) {
  static std::vector<BYTE> ox;
  if (FILE* f = std::fopen(g_neon_ox, "rb")) {
    std::fseek(f, 0, SEEK_END);
    ox.resize(std::ftell(f));
    std::fseek(f, 0, SEEK_SET);
    ox.resize(std::fread(ox.data(), 1, ox.size(), f));
    std::fclose(f);
  }
  Log("LoadModules: game's .ox %lu bytes, mode %d; %s: %u bytes\n", size, mode, g_neon_ox,
      static_cast<unsigned>(ox.size()));
  if (!ox.empty()) {
    data = ox.data();
    size = static_cast<DWORD>(ox.size());
  }
  ApplyDashboardRoutes();
  // Neon's two picture textures: Revolution gives llamasoft.jpg (0) and yak1.jpg (1), the dashboard yak1.jpg (0)
  // and none (1) - its presets that draw texture 1 show nothing there. As the dashboard: the yak first, black second.
  // (The game releases both at exit: each slot holds its own reference.)
  auto** texs = static_cast<IDirect3DTexture9**>(tex);
  auto* device = *reinterpret_cast<IDirect3DDevice9**>(0x54d390);   // the game's device
  if (texs && texs[0] && texs[1] && device) {
    IDirect3DTexture9* black = nullptr;
    if (SUCCEEDED(device->CreateTexture(64, 64, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &black, nullptr))) {
      D3DLOCKED_RECT lr;
      if (SUCCEEDED(black->LockRect(0, &lr, nullptr, 0))) {
        for (int y = 0; y < 64; ++y) std::memset(static_cast<BYTE*>(lr.pBits) + y * lr.Pitch, 0, 64 * 4);
        black->UnlockRect(0);
      }
      texs[0]->Release();
      texs[0] = texs[1];
      texs[0]->AddRef();
      texs[1]->Release();
      texs[1] = black;
      Log("neon_ox: textures as the dashboard's (yak, black)\n");
    }
  }
  const int r = reinterpret_cast<LoadModulesFn>(0x40ad30)(ctx, data, size, mode, tex, dev);
  Log("LoadModules -> %08x, ctx %p\n", r, ctx ? *ctx : nullptr);
  return r;
}

// The scene loader 0x419a00's old-format path (record version <= 3; 0 = the dashboard's) reads its record base
// [esp+0x30] at 0x419c23 without ever setting it (its sister 0x42ce20 and the dashboard's own reader 0x92438308 use
// the header's record pointer, here in esi since 0x419b45): set it at the path's start (0x419bf9, mov ecx,[esp+0x138]).
// The same variable is read again for each layer's record at 0x419e25, by which time the compiler has given its
// slot to another (it was never assigned): there the base comes from g_old_ox_base.
DWORD g_old_ox_base = 0;
// (investigation, dump_image 11: how often the music step 0x41a8a0 runs - the call at 0x43bb05 goes through here)
volatile LONG g_music_steps = 0;
__declspec(naked) void MusicStepCountStub() {
  __asm {
    lock inc g_music_steps
    mov eax, 0x41a8a0
    jmp eax
  }
}
__declspec(naked) void OldOxBaseStub() {
  __asm {
    mov dword ptr [esp + 0x30], esi
    mov g_old_ox_base, esi
    mov ecx, dword ptr [esp + 0x138]
    push 0x419c00
    ret
  }
}
__declspec(naked) void OldOxPresetStub() {   // 0x419c1d: imul esi, esi, 0x8c / add esi, [esp+0x30] (each preset)
  __asm {
    imul esi, esi, 0x8c
    add esi, g_old_ox_base
    push 0x419c27
    ret
  }
}
__declspec(naked) void OldOxLayerStub() {   // 0x419e1f: imul eax, eax, 0x8c / add eax, [esp+0x30]
  __asm {
    imul eax, eax, 0x8c
    add eax, g_old_ox_base
    push 0x419e29
    ret
  }
}

void InstallNeonOx() {
  if (g_neon_ox[0]) g_neon = true;
  if (!g_neon) return;
  if (g_neon_ox[0]) {   // (investigation: the dashboard's modules.ox - see NOTES.md)
    static const BYTE base_old[7] = {0x8b, 0x8c, 0x24, 0x38, 0x01, 0x00, 0x00};
    BYTE base_new[7] = {0xe9, 0, 0, 0, 0, 0x90, 0x90};
    const DWORD rel_base = reinterpret_cast<DWORD>(&OldOxBaseStub) - (0x419bf9 + 5);
    std::memcpy(base_new + 1, &rel_base, 4);
    if (PatchCode(0x419bf9, base_old, base_new, 7, "neon_ox (old-format base)")) Log("neon_ox: old-format base fixed\n");
    static const BYTE layer_old[10] = {0x69, 0xc0, 0x8c, 0x00, 0x00, 0x00, 0x03, 0x44, 0x24, 0x30};
    BYTE layer_new[10] = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90};
    const DWORD rel_layer = reinterpret_cast<DWORD>(&OldOxLayerStub) - (0x419e1f + 5);
    std::memcpy(layer_new + 1, &rel_layer, 4);
    if (PatchCode(0x419e1f, layer_old, layer_new, 10, "neon_ox (old-format layers)")) Log("neon_ox: old-format layers fixed\n");
    static const BYTE preset_old[10] = {0x69, 0xf6, 0x8c, 0x00, 0x00, 0x00, 0x03, 0x74, 0x24, 0x30};
    BYTE preset_new[10] = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90};
    const DWORD rel_preset = reinterpret_cast<DWORD>(&OldOxPresetStub) - (0x419c1d + 5);
    std::memcpy(preset_new + 1, &rel_preset, 4);
    if (PatchCode(0x419c1d, preset_old, preset_new, 10, "neon_ox (old-format presets)")) Log("neon_ox: old-format presets fixed\n");
    // Records older than version 3 (the dashboard's are version 0) hold each layer's 16 dwords and 16 floats as
    // offsets from its type's defaults: 0x419fb3 adds table[type]+0x824 to the dwords, 0x41a01c table[type]+0x8e4 to
    // the floats (the table 0x53be30; the stack slot [esp+0x30] = 0x824 - (esp + 0x6c) makes the dword address).
    // But 0x41a123 adds 0x600 to that slot after every layer (it is the version 5 path's record step), so every
    // layer after the first took its dword defaults from the wrong place - the washed-out presets. Removed.
    static const BYTE step_old[8] = {0x81, 0x44, 0x24, 0x30, 0x00, 0x06, 0x00, 0x00};
    static const BYTE step_new[8] = {0x8d, 0x74, 0x26, 0x00, 0x8d, 0x74, 0x26, 0x00};   // two 4-byte nops (lea)
    if (PatchCode(0x41a123, step_old, step_new, 8, "neon_ox (layer defaults)")) Log("neon_ox: layer defaults fixed\n");
    // Each float is then clamped to Revolution's range (table+0x924 / +0x964), which cut the dashboard's values:
    // TEXCON's depth (f12, 400 -> 1) and angles (f9-f11, +-pi -> 0..1)... The clamp skipped (jnp -> jmp).
    static const BYTE clamp_old[1] = {0x7b}, clamp_new[1] = {0xeb};
    if (PatchCode(0x41a0bb, clamp_old, clamp_new, 1, "neon_ox (float clamps)")) Log("neon_ox: float clamps off\n");
  }
  // Neon PC: the scene function 0x43b8a0's title branch (0x43bebd) draws Neon's slots (0x41bf10), then calls the
  // front end 0x4310c0 (the title's logo, text and menu logic; other states call it too - stubbing it whole left the
  // screen black): that one call skipped, so the game sits on its title with only Neon drawn.
  static const BYTE title_old[5] = {0xe8, 0xf5, 0x51, 0xff, 0xff};   // call 0x4310c0
  static const BYTE title_new[5] = {0x31, 0xc0, 0x90, 0x90, 0x90};   // xor eax, eax
  if (PatchCode(0x43bec6, title_old, title_new, 5, "neon (title)")) Log("neon: title off\n");
  // (The music step 0x41a8a0 - the band history - runs on the title: the game's mode G+0x30dec is 0 there, so the
  // scene function's check at 0x43bafd passes.)
  if (g_dump_image == 11) {
    static const BYTE step_call_old[5] = {0xe8, 0x96, 0xed, 0xfd, 0xff};   // 0x43bb05: call 0x41a8a0
    BYTE step_call_new[5] = {0xe8, 0, 0, 0, 0};
    const DWORD rel_step = reinterpret_cast<DWORD>(&MusicStepCountStub) - (0x43bb05 + 5);
    std::memcpy(step_call_new + 1, &rel_step, 4);
    PatchCode(0x43bb05, step_call_old, step_call_new, 5, "neon (music step count)");
  }
  // the scenes' band history (G+0x143d50) from our analysis: lea ecx, [edi+0x570] -> mov ecx, g_neon_bands + 1 (the
  // loop reads [ecx-4] .. [ecx+0x20], then [ecx+0x24] ..). Revolution's own scenes too: with the game's analysis
  // they moved by themselves and didn't follow the PC's music (owner, 2026-12-05).
  static const BYTE bands_old[6] = {0x8d, 0x8f, 0x70, 0x05, 0x00, 0x00};
  BYTE bands_new[6] = {0xb9, 0, 0, 0, 0, 0x90};
  const DWORD bands_at = reinterpret_cast<DWORD>(&g_neon_bands[1]);
  std::memcpy(bands_new + 1, &bands_at, 4);
  if (PatchCode(0x41ac57, bands_old, bands_new, 6, "neon (bands)")) Log("neon: bands from our analysis\n");
  // the 3D layers' draws through NeonViewApply (the sticks turn the 3D): the layer runner's calls for CUBE,
  // ENEMY_SHAPE and TUNNEL go to our stubs, which call the originals
  struct Call {
    DWORD at;
    BYTE old[5];
    const void* stub;
    const char* what;
  };
  const Call calls[] = {{0x42142b, {0xe8, 0xc0, 0x80, 0x06, 0x00}, reinterpret_cast<const void*>(&NeonCubeStub), "CUBE"},
                        {0x421460, {0xe8, 0x4b, 0x33, 0x05, 0x00}, reinterpret_cast<const void*>(&NeonShapeStub), "ENEMY_SHAPE"},
                        {0x421750, {0xe8, 0x9b, 0x28, 0x06, 0x00}, reinterpret_cast<const void*>(&NeonTunnelStub), "TUNNEL"}};
  int wrapped = 0;
  for (const Call& c : calls) {
    BYTE now[5] = {0xe8};
    const DWORD rel = reinterpret_cast<DWORD>(c.stub) - (c.at + 5);
    std::memcpy(now + 1, &rel, 4);
    wrapped += PatchCode(c.at, c.old, now, 5, c.what) ? 1 : 0;
  }
  Log("neon: %d of 3 3D layer draws steered by the sticks\n", wrapped);
  if (!g_neon_ox[0]) return;   // Revolution's own scenes: its own .ox
  static const BYTE old_call[5] = {0xe8, 0xbc, 0x42, 0x00, 0x00};   // call 0x40ad30
  BYTE new_call[5] = {0xe8, 0, 0, 0, 0};
  const DWORD rel = reinterpret_cast<DWORD>(&LoadModulesStub) - (0x406a6f + 5);
  std::memcpy(new_call + 1, &rel, 4);
  if (PatchCode(0x406a6f, old_call, new_call, 5, "neon_ox")) Log("neon_ox: LoadModules redirected (%s)\n", g_neon_ox);
}

bool PatchCode(DWORD addr, const BYTE* expect, const BYTE* with, size_t n, const char* what) {
  auto* p = reinterpret_cast<BYTE*>(addr);
  if (std::memcmp(p, expect, n) != 0) {
    Log("%s: code at %lx is not as expected - not patched\n", what, addr);
    return false;
  }
  DWORD old = 0;
  VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old);
  std::memcpy(p, with, n);
  VirtualProtect(p, n, old, &old);
  FlushInstructionCache(GetCurrentProcess(), p, n);
  return true;
}

// ---- the pad (DirectInput 8: the game polls GetDeviceState; from the Space Giraffe helper's investigation hooks) ----
// B presses Esc (owner 2026-12-01: in the game's menus any button confirms, so there was no way back on the pad): the
// esc_button is cleared from what the game reads and an Esc key is sent instead (SendInput, scan code 1: the game sees
// it whether it reads the keyboard through DirectInput or messages) while the game's window is in front. The
// hide_button (Back: the launcher's menu over the game) is cleared too, so it confirms nothing. The vtable is shared
// by the game's devices (keyboard, mouse, pads): only the joysticks' states are touched (by device).
// Vtable indices: IDirectInput8 CreateDevice 3; IDirectInputDevice8 GetDeviceState 9, SetDataFormat 11.

void* g_joys[8] = {};   // the game's joystick devices
void* g_kbd_dev = nullptr;   // the game's DirectInput keyboard (Esc kept from it: our menu's key)
bool g_joy_sony[8] = {};   // a PlayStation pad (USB vendor 054C)
int g_joy_count = 0;

// A PlayStation pad as an Xbox pad (owner 2026-12-04: "the dualsense doesn't work in this game ... without steam
// input"). The game gives every pad its Xbox profile (logged: axes 0 1 3 4 = lX lY lRx lRy; buttons 0..7 = A B X Y
// LB RB Back Start). DirectInput's DualSense (and DualShock 4): the right stick on lZ / lRz, the triggers on lRx /
// lRy (resting at -1000: read as rotation held), buttons Square 0 Cross 1 Circle 2 Triangle 3 L1 4 R1 5 L2 6 R2 7
// Create 8 Options 9 L3 10 R3 11 PS 12 touchpad 13 (owner's presses, in that order). So: Square confirmed, Cross
// backed out, R2 paused (Start), L2 turned the ship, the right stick did nothing. Rearranged here, first thing on
// each read: buttons A <- Cross, B <- Circle, X <- Square, Y <- Triangle, LB / RB <- L1 / R1, Back <- Create,
// Start <- Options, LS / RS <- L3 / R3 (L2 / R2 clicks, PS and touchpad dropped); lRx / lRy <- the right stick, lZ
// <- the triggers as the Xbox pad gives them (L - R, resting at 0), lRz 0. Everything after (B = Esc, Back hidden,
// the analog rotation) sees an Xbox pad.
void SonyAsXbox(BYTE* state) {
  auto* axes = reinterpret_cast<LONG*>(state);   // lX lY lZ lRx lRy lRz (the game's range: -1000..1000)
  BYTE* b = state + 48;
  const LONG right_x = axes[2], right_y = axes[5];
  const LONG l2 = (axes[3] + 1000) / 2, r2 = (axes[4] + 1000) / 2;   // 0..1000
  axes[2] = l2 - r2;
  axes[3] = right_x;
  axes[4] = right_y;
  axes[5] = 0;
  BYTE in[14];
  std::memcpy(in, b, sizeof in);
  static const int kFrom[10] = {1, 2, 0, 3, 4, 5, 8, 9, 10, 11};   // Xbox button k <- Sony button kFrom[k]
  for (int k = 0; k < 10; ++k) b[k] = in[kFrom[k]];
  for (int k = 10; k < 14; ++k) b[k] = 0;
}
bool g_esc_down = false;
using CreateDevFn = HRESULT(STDMETHODCALLTYPE*)(void*, REFGUID, void**, void*);
using GetStateFn = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*);
using SetFmtFn = HRESULT(STDMETHODCALLTYPE*)(void*, const void*);
using SetPropFn = HRESULT(STDMETHODCALLTYPE*)(void*, REFGUID, const void*);
using GetDataFn = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*, DWORD*, DWORD);
SetPropFn g_di_setprop = nullptr;
GetDataFn g_di_getdata = nullptr;
CreateDevFn g_di_create = nullptr;
GetStateFn g_di_getstate = nullptr;
SetFmtFn g_di_setfmt = nullptr;

const GUID kSysKeyboard = {0x6F1D2B61, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID kSysMouse = {0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};

int JoySlot(void* dev) {
  for (int i = 0; i < g_joy_count; ++i)
    if (g_joys[i] == dev) return i;
  return -1;
}

void SendEsc(bool down) {
  INPUT in{};
  in.type = INPUT_KEYBOARD;
  in.ki.wVk = VK_ESCAPE;
  in.ki.wScan = 0x01;
  in.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP);
  SendInput(1, &in, sizeof(in));
}

bool GameInFront() {
  DWORD pid = 0;
  const HWND fg = GetForegroundWindow();
  if (fg) GetWindowThreadProcessId(fg, &pid);
  return pid == GetCurrentProcessId();
}

// (investigation, dump_image) the exe's image as it is in memory - SteamStub has decrypted it by the first pad read -
// written whole to grrev_image.bin (unreadable pages as zeros) for disassembly; base and size logged.
void DumpImage() {
  auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
  auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
  const DWORD size = nt->OptionalHeader.SizeOfImage;
  FILE* f = _wfopen((ExeDir() + L"grrev_image.bin").c_str(), L"wb");
  if (!f) return;
  static BYTE zero[4096];
  for (DWORD off = 0; off < size; off += 4096) {
    MEMORY_BASIC_INFORMATION mi{};
    const bool ok = VirtualQuery(base + off, &mi, sizeof mi) && mi.State == MEM_COMMIT &&
                    !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD));
    std::fwrite(ok ? base + off : zero, 1, 4096, f);
  }
  std::fclose(f);
  Log("image dumped: base %p size %lx -> grrev_image.bin\n", static_cast<void*>(base), size);
  const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
  for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i)
    Log("  section %.8s rva %lx size %lx\n", sec[i].Name, sec[i].VirtualAddress, sec[i].Misc.VirtualSize);
}

// (investigation, dump_image = 2) who reads the pad's move / rotate values in play: hardware data breakpoints
// (DR0-3, read / write, 4 bytes) on every game thread; a vectored handler logs each new instruction that touched
// one (the address after it - data breakpoints are traps) and its exe rva.
// Watched (G = [0x54d54c], the engine's globals; pad 0): G+0x1535bc move X, +0x1535c4 rotate X (after the
// engine's smoothing), +0x1535cc move X, +0x1535d4 rotate X (as read).
const DWORD kWatchOffsets[4] = {0x1535bc, 0x1535c4, 0x1535cc, 0x1535d4};
DWORD_PTR g_watch[4] = {};
volatile LONG g_watch_hits[4][32] = {};
void* volatile g_watch_eip[4][32] = {};

LONG CALLBACK WatchHandler(EXCEPTION_POINTERS* ep) {
  if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
  CONTEXT* c = ep->ContextRecord;
  const DWORD dr6 = static_cast<DWORD>(c->Dr6);
  if (!(dr6 & 0xf)) return EXCEPTION_CONTINUE_SEARCH;
  void* eip = ep->ExceptionRecord->ExceptionAddress;
  for (int w = 0; w < 4; ++w) {
    if (!(dr6 & (1u << w))) continue;
    for (int i = 0; i < 32; ++i) {
      void* cur = g_watch_eip[w][i];
      if (cur == eip) {
        InterlockedIncrement(&g_watch_hits[w][i]);
        break;
      }
      if (!cur && InterlockedCompareExchangePointer(const_cast<void**>(&g_watch_eip[w][i]), eip, nullptr) == nullptr) {
        InterlockedIncrement(&g_watch_hits[w][i]);
        break;
      }
    }
  }
  c->Dr6 = 0;
  return EXCEPTION_CONTINUE_EXECUTION;
}

DWORD WINAPI WatchThread(void*) {
  const DWORD self = GetCurrentThreadId();
  for (int round = 0; round < 3; ++round) {   // again later: threads the game starts after the first pad read
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te{sizeof te};
    int set = 0;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
      if (te.th32OwnerProcessID != GetCurrentProcessId() || te.th32ThreadID == self) continue;
      HANDLE t = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
      if (!t) continue;
      if (SuspendThread(t) != static_cast<DWORD>(-1)) {
        CONTEXT c{};
        c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
        if (GetThreadContext(t, &c)) {
          c.Dr0 = g_watch[0];
          c.Dr1 = g_watch[1];
          c.Dr2 = g_watch[2];
          c.Dr3 = g_watch[3];
          c.Dr6 = 0;
          // L0-L3 enabled, each RW = 11 (read or write), LEN = 11 (4 bytes)
          c.Dr7 = 0x55 | (0xfu << 16) | (0xfu << 20) | (0xfu << 24) | (0xfu << 28);
          if (SetThreadContext(t, &c)) ++set;
        }
        ResumeThread(t);
      }
      CloseHandle(t);
    }
    CloseHandle(snap);
    Log("watch: breakpoints set on %d threads\n", set);
    Sleep(5000);
  }
  // then report every 10 s
  const auto base = reinterpret_cast<ULONG_PTR>(GetModuleHandleW(nullptr));
  for (;;) {
    Sleep(10000);
    for (int w = 0; w < 4; ++w)
      for (int i = 0; i < 32 && g_watch_eip[w][i]; ++i)
        Log("watch G+%lx: after rva %lx (%p) x%ld\n", kWatchOffsets[w],
            static_cast<unsigned long>(reinterpret_cast<ULONG_PTR>(g_watch_eip[w][i]) - base), g_watch_eip[w][i],
            g_watch_hits[w][i]);
  }
}

// (investigation, dump_image = 3) memory snapshots on F9 while the game is in front: the exe's .data (0x514000,
// 0xa05000 bytes) and the engine's globals block (G = [0x54d54c], 0x160000 bytes) -> grrev_snapN_data.bin /
// grrev_snapN_g.bin, for finding the high-score name entry by comparing them.
bool GameInFront();
void WriteRegion(const wchar_t* name, const BYTE* p, DWORD size) {
  FILE* f = _wfopen((ExeDir() + name).c_str(), L"wb");
  if (!f) return;
  static BYTE zero[4096];
  for (DWORD off = 0; off < size; off += 4096) {
    MEMORY_BASIC_INFORMATION mi{};
    const bool ok = VirtualQuery(p + off, &mi, sizeof mi) && mi.State == MEM_COMMIT &&
                    !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD));
    std::fwrite(ok ? p + off : zero, 1, size - off < 4096 ? size - off : 4096, f);
  }
  std::fclose(f);
}

DWORD WINAPI SnapThread(void*) {
  int n = 0;
  bool was = false;
  for (;;) {
    Sleep(30);
    const bool down = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
    if (down && !was && GameInFront()) {
      ++n;
      wchar_t name[64];
      std::swprintf(name, 64, L"grrev_snap%d_data.bin", n);
      WriteRegion(name, reinterpret_cast<BYTE*>(0x514000), 0xa05000);
      const DWORD_PTR g = *reinterpret_cast<DWORD_PTR*>(0x54d54c);
      std::swprintf(name, 64, L"grrev_snap%d_g.bin", n);
      if (g) WriteRegion(name, reinterpret_cast<BYTE*>(g), 0x160000);
      Log("snapshot %d (G = %lx)\n", n, static_cast<unsigned long>(g));
      MessageBeep(MB_OK);   // (heard: the snapshot is taken)
    }
    was = down;
  }
}

void StartWatch() {
  const DWORD_PTR g = *reinterpret_cast<DWORD_PTR*>(0x54d54c);
  for (int w = 0; w < 4; ++w) g_watch[w] = g + kWatchOffsets[w];
  Log("watch: G = %lx\n", static_cast<unsigned long>(g));
  AddVectoredExceptionHandler(1, &WatchHandler);
  CloseHandle(CreateThread(nullptr, 0, &WatchThread, nullptr, 0, nullptr));
}

void LogCaller(const char* what, void* ret) {
  static void* seen[16];
  static int count = 0;
  for (int i = 0; i < count; ++i)
    if (seen[i] == ret) return;
  if (count < 16) seen[count++] = ret;
  const auto base = reinterpret_cast<ULONG_PTR>(GetModuleHandleW(nullptr));
  Log("%s called from %p (exe rva %lx)\n", what, ret, static_cast<unsigned long>(reinterpret_cast<ULONG_PTR>(ret) - base));
}

HRESULT STDMETHODCALLTYPE HookSetProp(void* dev, REFGUID prop, const void* hdr) {
  const HRESULT hr = g_di_setprop(dev, prop, hdr);
  if (g_dump_image >= 1 && g_dump_image <= 3 && JoySlot(dev) >= 0) {
    const auto* h = static_cast<const DWORD*>(hdr);   // DIPROPHEADER: size, header size, obj, how; then data
    const ULONG_PTR id = reinterpret_cast<ULONG_PTR>(&prop);   // DIPROP_* are MAKEDIPROP(n): small numbers
    Log("pad SetProperty %lu obj %lu how %lu data %ld %ld -> %08lx\n", static_cast<unsigned long>(id < 0x10000 ? id : 0),
        h[2], h[3], h[0] > 16 ? static_cast<long>(h[4]) : 0, h[0] > 20 ? static_cast<long>(h[5]) : 0, hr);
    LogCaller("pad SetProperty", _ReturnAddress());
  }
  return hr;
}

HRESULT STDMETHODCALLTYPE HookGetData(void* dev, DWORD size, void* data, DWORD* count, DWORD flags) {
  if (g_dump_image >= 1 && g_dump_image <= 3 && JoySlot(dev) >= 0) LogCaller("pad GetDeviceData", _ReturnAddress());
  const HRESULT hr = g_di_getdata(dev, size, data, count, flags);
  if (dev == g_kbd_dev && SUCCEEDED(hr) && data && count && size >= 4 && !(flags & 1 /* DIGDD_PEEK */)) {
    // the keyboard's buffered events (DIDEVICEOBJECTDATA, `size` bytes each, the key's DIK code first): none while
    // the menu is open, never Esc (our menu's key)
    BYTE* p = static_cast<BYTE*>(data);
    DWORD kept = 0;
    for (DWORD i = 0; i < *count; ++i) {
      const DWORD ofs = *reinterpret_cast<const DWORD*>(p + i * size);
      if (g_menu_open || ofs == 1) continue;
      if (kept != i) std::memmove(p + kept * size, p + i * size, size);
      ++kept;
    }
    *count = kept;
  }
  return hr;
}

HRESULT STDMETHODCALLTYPE HookSetFmt(void* dev, const void* fmt) {
  const auto* f = static_cast<const DWORD*>(fmt);   // DIDATAFORMAT: size, objsize, flags, datasize, numobjs, objs
  if (JoySlot(dev) >= 0) Log("pad data format: %lu bytes (buttons from byte 48)\n", f[3]);
  return g_di_setfmt(dev, fmt);
}

// ---- No mouse while a pad is in use (owner 2026-12-04: "the cursor interferes with level select, and using it
// combined with the stick causes the ship to jump to the last mouse position ... if a pad is active, then no mouse
// control. if no pad, then mouse is OK"). The game reads the mouse only from window messages (no GetCursorPos, raw
// input or DirectInput mouse; its imports): PeekMessageA (its message loop) is hooked and a client-area mouse message
// (WM_MOUSEFIRST..WM_MOUSELAST: moves, buttons, wheel) it fetches becomes WM_NULL while a pad is active - one of the
// game has a joystick (from its CreateDevice: before the long first load - it reads the pad only after it) and its
// last read of it succeeded. Unplugged (its reads fail) = the mouse is back.
// The bee pointer (owner: "visible throughout the load screens"): a Windows cursor (the exe's cursor resource 0x90)
// that the game makes its window class's cursor (0x405340) and sets once (0x40720d). While a pad is in use the class
// cursor is cleared and SetCursor(NULL) called (on the game's thread: from its PeekMessageA / DirectInput calls), and
// its own SetCursor calls are held back; when no pad is in use the bee is put back.
// Parked (owner, same day: with every mouse message held back "a single level in the centre of screen is highlighted
// and we can't select with the dpad" - the game keeps the mouse's place from its messages, so it stayed at the
// centre, over the level grid, which takes the d-pad's place; the owner's idea: "hide the mouse in the top corner"):
// when a pad comes into use one WM_MOUSEMOVE to the window's top-left corner (0,0) is posted and let through, so the
// game sees the mouse off the grid; every other mouse message is still held back (a real move passed on as the
// corner could throw the ship there in play - it follows the mouse when the mouse moves).
bool g_pad_present = false;   // a joystick created and its last read succeeded
bool g_mouse_blocked_logged = false;

bool PadActive() { return g_pad_blocks_mouse && g_pad_present; }

using SetCursorFn = HCURSOR(WINAPI*)(HCURSOR);
SetCursorFn g_set_cursor = nullptr;
HCURSOR g_game_cursor = nullptr;      // the cursor the game last asked for
HCURSOR g_class_cursor = nullptr;     // its window class's, set aside while hidden
bool g_cursor_hidden = false;
bool g_park_pending = false;          // a parking move posted, to be let through as (0,0)

void ApplyCursor() {   // (call on the game's thread)
  if (!g_window || !g_set_cursor) return;
  const bool hide = PadActive();
  if (hide == g_cursor_hidden) return;
  g_cursor_hidden = hide;
  if (hide) {
    g_class_cursor = reinterpret_cast<HCURSOR>(SetClassLongPtrA(g_window, GCLP_HCURSOR, 0));
    if (!g_game_cursor) g_game_cursor = g_class_cursor;
    g_set_cursor(nullptr);
    g_park_pending = PostMessageA(g_window, WM_MOUSEMOVE, 0, 0) != 0;
  } else {
    if (g_class_cursor) SetClassLongPtrA(g_window, GCLP_HCURSOR, reinterpret_cast<LONG_PTR>(g_class_cursor));
    g_set_cursor(g_game_cursor ? g_game_cursor : g_class_cursor);
  }
  Log("pointer %s (pad %s)\n", hide ? "hidden" : "shown", hide ? "in use" : "not in use");
}

HCURSOR WINAPI HookSetCursor(HCURSOR c) {
  g_game_cursor = c;
  if (PadActive()) return g_set_cursor(nullptr);
  return g_set_cursor(c);
}

// The Lightshow (g_show): the game's windows never activate - its own first window took the front for the 9 s it
// loads, and the launcher, taking it back (AttachThreadInput to the busy game), froze the show that long (first test,
// 2026-12-06). So from creation: at the show's place (behind it) and size, WS_EX_NOACTIVATE + WS_EX_TOOLWINDOW;
// shown without activating; its own moves / sizes keep our place and size.
using CreateWindowExAFn = HWND(WINAPI*)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
using ShowWindowFn = BOOL(WINAPI*)(HWND, int);
using SetWindowPosFn = BOOL(WINAPI*)(HWND, HWND, int, int, int, int, UINT);
CreateWindowExAFn g_create_window = nullptr;
ShowWindowFn g_show_window = nullptr;
SetWindowPosFn g_set_window_pos = nullptr;
HWND WINAPI HookCreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h, HWND parent,
                                HMENU menu, HINSTANCE inst, LPVOID param) {
  if (g_show && !parent) {
    ex |= WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    style = (style & WS_VISIBLE) | WS_POPUP;
    x = g_show_pos.x, y = g_show_pos.y, w = g_show_w, h = g_show_h;
  }
  const HWND hwnd = g_create_window(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
  if (g_show && !parent) Log("showcase: window %p made in the show's place\n", static_cast<void*>(hwnd));
  return hwnd;
}
BOOL WINAPI HookShowWindow(HWND w, int cmd) {
  if (g_show && !GetParent(w) && cmd != SW_HIDE && cmd != SW_MINIMIZE)
    cmd = cmd == SW_SHOWNA || cmd == SW_SHOWNOACTIVATE ? cmd : SW_SHOWNOACTIVATE;
  return g_show_window(w, cmd);
}
BOOL WINAPI HookSetWindowPos(HWND w, HWND after, int x, int y, int cx, int cy, UINT flags) {
  if (g_show && !GetParent(w)) {
    flags = (flags | SWP_NOACTIVATE) & ~UINT(SWP_NOMOVE | SWP_NOSIZE);
    after = HWND_BOTTOM;
    x = g_show_pos.x, y = g_show_pos.y, cx = g_show_w, cy = g_show_h;
  }
  return g_set_window_pos(w, after, x, y, cx, cy, flags);
}

using PeekFn = BOOL(WINAPI*)(MSG*, HWND, UINT, UINT, UINT);
PeekFn g_peek = nullptr;

BOOL WINAPI HookPeekMessageA(MSG* msg, HWND w, UINT lo, UINT hi, UINT remove) {
  ApplyCursor();
  const BOOL got = g_peek(msg, w, lo, hi, remove);
  if (got && msg && msg->message >= WM_KEYFIRST && msg->message <= WM_KEYLAST &&
      (g_menu_open || msg->wParam == VK_ESCAPE)) {   // (Esc is our menu's; no keys while it is open)
    msg->message = WM_NULL;
    return got;
  }
  if (got && msg && g_pad_blocks_mouse && msg->message >= WM_MOUSEFIRST && msg->message <= WM_MOUSELAST &&
      PadActive()) {
    if (msg->message == WM_MOUSEMOVE && g_park_pending && (remove & PM_REMOVE)) {
      g_park_pending = false;
      msg->wParam = 0;
      msg->lParam = 0;   // (the corner)
      Log("mouse parked in the corner for the game\n");
      return got;
    }
    if (msg->message == WM_MOUSEMOVE && g_park_pending) {   // (only peeked: show it as the corner too)
      msg->wParam = 0;
      msg->lParam = 0;
      return got;
    }
    if (!g_mouse_blocked_logged) {
      g_mouse_blocked_logged = true;
      Log("mouse input held back: a pad is in use\n");
    }
    msg->message = WM_NULL;
  }
  return got;
}

// Neon PC (neon = 1): scene controls on the first pad - RB or the d-pad's right: the next scene; LB or left: the
// previous one (Revolution's own Next 0x41b440 / Prev 0x41b400 - each returns 1 at its end: then round to the other
// end with Select 0x41b370). The buttons used are hidden from the game; the sticks pass (Neon's own pad play).
void NeonPadControls(BYTE* buttons, DWORD* pov) {
  const DWORD p = *pov;
  const bool pov_on = LOWORD(p) != 0xFFFF;
  const bool right = (buttons[5] & 0x80) || (pov_on && p >= 4500 && p <= 13500);
  const bool left = (buttons[4] & 0x80) || (pov_on && p >= 22500 && p <= 31500);
  static bool was_right = false, was_left = false;
  const BYTE* G = *reinterpret_cast<BYTE* const*>(0x54d54c);
  if (G && *reinterpret_cast<const int*>(G + 0x151f98) > 0) {
    const int count = *reinterpret_cast<const int*>(G + 0x151f98);
    if (right && !was_right && reinterpret_cast<int(__cdecl*)()>(0x41b440)())
      reinterpret_cast<void(__cdecl*)(int)>(0x41b370)(0);
    if (left && !was_left && reinterpret_cast<int(__cdecl*)()>(0x41b400)())
      reinterpret_cast<void(__cdecl*)(int)>(0x41b370)(count - 1);
    if ((right && !was_right) || (left && !was_left))
      Log("neon: scene %d of %d\n", *reinterpret_cast<const int*>(G + 0x151ffc), count);
  }
  was_right = right;
  was_left = left;
  // d-pad up / down: ten scenes on / back (round past either end), repeating while held (0.4 s, then every 0.15 s) -
  // through the 113 quickly, as VLM-2's d-pad
  const bool up = pov_on && (p >= 31500 || p <= 4500), down = pov_on && p >= 13500 && p <= 22500;
  static int held_dir = 0;
  static ULONGLONG next_step = 0;
  const int dir = up ? 1 : down ? -1 : 0;
  const ULONGLONG now = GetTickCount64();
  bool step = false;
  if (dir != held_dir) {
    held_dir = dir;
    step = dir != 0;
    next_step = now + 400;
  } else if (dir && now >= next_step) {
    step = true;
    next_step = now + 150;
  }
  if (step && G) {
    const int count = *reinterpret_cast<const int*>(G + 0x151f98);
    if (count > 0) {
      const int scene = *reinterpret_cast<const int*>(G + 0x151ffc);
      const int to = ((scene + 10 * dir) % count + count) % count;
      SelectScene(to);
      Log("neon: scene %d of %d (ten %s)\n", to, count, dir > 0 ? "on" : "back");
    }
  }
  const bool y = (buttons[3] & 0x80) != 0;   // Y: a random scene (A and X stay Neon's own pad play)
  static bool was_y = false;
  if (y && !was_y) RandomScene();
  was_y = y;
  buttons[3] = 0;
  buttons[4] = buttons[5] = 0;
  buttons[1] = buttons[7] = 0;   // B (the Esc button) and Start paused the game: nothing to pause in Neon mode
  buttons[8] = buttons[9] = 0;   // (L3 / R3: kept from the game too)
  if (pov_on) *pov = 0xFFFFFFFF;
}

HRESULT STDMETHODCALLTYPE HookGetState(void* dev, DWORD size, void* data) {
  const HRESULT hr = g_di_getstate(dev, size, data);
  if (dev == g_kbd_dev && SUCCEEDED(hr) && data && size >= 256) {   // Esc is our menu's; nothing while it is open
    BYTE* keys = static_cast<BYTE*>(data);
    keys[1] = 0;   // (DIK_ESCAPE)
    if (g_menu_open) std::memset(keys, 0, size);
    return hr;
  }
  const int slot = JoySlot(dev);
  if (slot >= 0) {
    g_pad_present = SUCCEEDED(hr);
    ApplyCursor();
  }
  if (SUCCEEDED(hr) && slot >= 0 && size >= 80 && g_joy_sony[slot] && g_sony_layout) SonyAsXbox(static_cast<BYTE*>(data));
  if (FAILED(hr) || slot < 0 || size < 80) {
    if (slot == 0) g_pad_bits = 0;
    return hr;
  }
  if (slot == 0) {   // the menu's input (Xbox layout: A 0, B 1, Back 6; the d-pad or the left stick)
    const auto* axes = static_cast<const LONG*>(data);
    const DWORD pov = *reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(data) + 32);
    const BYTE* b = static_cast<const BYTE*>(data) + 48;
    const bool pov_on = LOWORD(pov) != 0xFFFF;
    LONG bits = 0;
    if ((pov_on && (pov >= 31500 || pov <= 4500)) || axes[1] < -500) bits |= 1;
    if ((pov_on && pov >= 13500 && pov <= 22500) || axes[1] > 500) bits |= 2;
    if ((pov_on && pov >= 22500 && pov <= 31500) || axes[0] < -500) bits |= 4;
    if ((pov_on && pov >= 4500 && pov <= 13500) || axes[0] > 500) bits |= 8;
    if (b[0] & 0x80) bits |= 16;
    if (b[1] & 0x80) bits |= 32;
    if (b[6] & 0x80) bits |= 64;
    g_pad_bits = bits;
  }
  if (g_menu_open) {   // the menu has the pad: the game (and Neon's steering) sees it at rest
    auto* axes = static_cast<LONG*>(data);
    for (int a = 0; a < 6; ++a) axes[a] = 0;
    if (slot == 0)
      for (int a = 0; a < 6; ++a) g_raw_axes[a] = 0;
    for (int p = 0; p < 4; ++p) reinterpret_cast<DWORD*>(static_cast<BYTE*>(data) + 32)[p] = 0xFFFFFFFF;
    std::memset(static_cast<BYTE*>(data) + 48, 0, size >= 272 ? 128 : 32);
    return hr;
  }
  if (slot == 0) {
    static bool profile_logged = false;
    if (!profile_logged) {
      profile_logged = true;
      if (const DWORD_PTR g = *reinterpret_cast<DWORD_PTR*>(0x54d54c)) {
        const LONG* prof = reinterpret_cast<const LONG*>(g + 0x155328);   // pad 0's profile (0x70 bytes)
        Log("pad 0 profile: buttons %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx %lx; axes %ld %ld %ld %ld\n",
            prof[0], prof[1], prof[2], prof[3], prof[4], prof[5], prof[6], prof[7], prof[8], prof[9], prof[10],
            prof[11], prof[12], prof[13], prof[14], prof[15], prof[16], prof[17], prof[18], prof[19]);
      }
    }
    const auto* axes = static_cast<const LONG*>(data);
    for (int a = 0; a < 6; ++a) g_raw_axes[a] = axes[a];
    g_raw_valid = 1;
  }
  if (g_dump_image >= 1 && g_dump_image <= 3) {   // (4: the texture dump, at the device)
    static bool dumped = false;
    if (!dumped) {
      dumped = true;
      if (g_dump_image == 2) StartWatch();
      else if (g_dump_image == 3) CloseHandle(CreateThread(nullptr, 0, &SnapThread, nullptr, 0, nullptr));
      else DumpImage();
    }
    LogCaller("pad GetDeviceState", _ReturnAddress());
  }
  if (g_input_log) {   // the axes as they change (DIJOYSTATE: lX lY lZ lRx lRy lRz, then sliders, POVs)
    static LONG last_axes[8][6];
    const auto* axes = static_cast<const LONG*>(data);
    bool moved = false;
    for (int a = 0; a < 6; ++a) moved |= axes[a] != last_axes[slot][a];
    if (moved) {
      Log("pad %d axes X %ld Y %ld Z %ld RX %ld RY %ld RZ %ld\n", slot, axes[0], axes[1], axes[2], axes[3], axes[4],
          axes[5]);
      std::memcpy(last_axes[slot], axes, sizeof last_axes[slot]);
    }
  }
  BYTE* buttons = static_cast<BYTE*>(data) + 48;   // DIJOYSTATE / DIJOYSTATE2: rgbButtons
  const int count = size >= 272 ? 128 : 32;
  if (g_neon && slot == 0) NeonPadControls(buttons, reinterpret_cast<DWORD*>(static_cast<BYTE*>(data) + 32));
  if (g_neon && slot == 0 && g_dump_image == 10) {   // (investigation: the sticks in phases of 5 s from 15 s)
    static ULONGLONG first = 0;
    if (!first) first = GetTickCount64();
    const int phase = static_cast<int>((GetTickCount64() - first) / 5000) - 3;
    static const char* names[] = {"left stick right", "left stick down", "right stick right", "right stick down",
                                  "trigger one way", "trigger the other"};
    static int logged = -1;
    if (phase >= 0 && phase < 6) {
      auto* axes = static_cast<LONG*>(data);
      static const int axis[] = {0, 1, 3, 4, 2, 2};
      axes[axis[phase]] = phase == 5 ? 0 : 65535;
      g_raw_axes[axis[phase]] = phase == 5 ? -1000 : 1000;   // (the camera reads these; the game's range -1000..1000)
      if (logged != phase) Log("neon test: %s\n", names[logged = phase]);
    }
  }
  if (g_neon && slot != 0) buttons[1] = buttons[7] = 0;
  if (g_input_log) {   // each press (its index), for setting esc_button / hide_button
    static BYTE last[8][128];
    for (int b = 0; b < count; ++b) {
      const bool now = (buttons[b] & 0x80) != 0, was = (last[slot][b] & 0x80) != 0;
      if (now && !was)
        Log("pad %d: button %d pressed%s\n", slot, b,
            b == g_esc_button ? " (-> Esc)" : b == g_hide_button ? " (hidden: the launcher's menu)" : "");
      last[slot][b] = buttons[b];
    }
  }
  if (g_esc_button >= 0 && g_esc_button < count) {
    const bool pressed = (buttons[g_esc_button] & 0x80) != 0;
    if (pressed != g_esc_down && (!pressed || GameInFront())) {
      SendEsc(pressed);
      g_esc_down = pressed;
    }
    buttons[g_esc_button] = 0;
  }
  if (g_hide_button >= 0 && g_hide_button < count) buttons[g_hide_button] = 0;
  return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateDev(void* di, REFGUID guid, void** out, void* outer) {
  const HRESULT hr = g_di_create(di, guid, out, outer);
  const bool kb = IsEqualGUID(guid, kSysKeyboard), mouse = IsEqualGUID(guid, kSysMouse);
  Log("DirectInput CreateDevice %s -> %08lx dev %p\n", kb ? "keyboard" : mouse ? "mouse" : "joystick", hr,
      out ? *out : nullptr);
  if (SUCCEEDED(hr) && out && *out) {
    if (kb) g_kbd_dev = *out;
    if (!kb && !mouse && g_joy_count < 8) {
      // which pad (its name and USB vendor / product: GetDeviceInfo, vtable 15; DIDEVICEINSTANCEA)
      struct {
        DWORD size;
        GUID inst, product;
        DWORD type;
        char inst_name[260], product_name[260];
        GUID ff;
        WORD usage_page, usage;
      } info{};
      info.size = sizeof info;
      using InfoFn = HRESULT(STDMETHODCALLTYPE*)(void*, void*);
      const HRESULT ih = reinterpret_cast<InfoFn>(Vtbl(*out)[15])(*out, &info);
      // (DirectInput's product GUID: Data1 = PID << 16 | VID for HID pads)
      Log("  pad %d: \"%s\" type %08lx vid %04lx pid %04lx (%08lx)\n", g_joy_count, SUCCEEDED(ih) ? info.product_name : "?",
          info.type, info.product.Data1 & 0xffff, info.product.Data1 >> 16, ih);
      g_joy_sony[g_joy_count] = SUCCEEDED(ih) && (info.product.Data1 & 0xffff) == 0x054c;
      if (g_joy_sony[g_joy_count]) Log("  a PlayStation pad: read as an Xbox pad (sony_layout %d)\n", g_sony_layout);
      g_joys[g_joy_count++] = *out;
      g_pad_present = true;   // (a pad found: no mouse from here on, the first load included)
      ApplyCursor();
    }
    PatchVtbl(*out, 9, reinterpret_cast<void*>(&HookGetState), reinterpret_cast<void**>(&g_di_getstate));
    PatchVtbl(*out, 11, reinterpret_cast<void*>(&HookSetFmt), reinterpret_cast<void**>(&g_di_setfmt));
    PatchVtbl(*out, 6, reinterpret_cast<void*>(&HookSetProp), reinterpret_cast<void**>(&g_di_setprop));
    PatchVtbl(*out, 10, reinterpret_cast<void*>(&HookGetData), reinterpret_cast<void**>(&g_di_getdata));
  }
  return hr;
}

using DI8CreateFn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, void**, void*);
DI8CreateFn g_di8_create = nullptr;

HRESULT WINAPI HookDirectInput8Create(HINSTANCE inst, DWORD ver, REFIID iid, void** out, void* outer) {
  const HRESULT hr = g_di8_create(inst, ver, iid, out, outer);
  Log("DirectInput8Create(%lx) -> %08lx\n", ver, hr);
  if (SUCCEEDED(hr) && out && *out)
    PatchVtbl(*out, 3, reinterpret_cast<void*>(&HookCreateDev), reinterpret_cast<void**>(&g_di_create));
  return hr;
}

bool HookImport(const char* dll, const char* name, void* hook, void** real, WORD ordinal = 0) {
  auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
  auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
  const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  for (auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name; ++imp) {
    if (_stricmp(reinterpret_cast<char*>(base + imp->Name), dll) != 0) continue;
    auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk
                                                                                       : imp->FirstThunk));
    auto* slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
    for (; names->u1.AddressOfData; ++names, ++slots) {
      if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) {
        if (!ordinal || IMAGE_ORDINAL(names->u1.Ordinal) != ordinal) continue;
      } else {
        auto* by_name = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
        if (std::strcmp(reinterpret_cast<char*>(by_name->Name), name) != 0) continue;
      }
      DWORD old = 0;
      VirtualProtect(&slots->u1.Function, sizeof(slots->u1.Function), PAGE_READWRITE, &old);
      *real = reinterpret_cast<void*>(slots->u1.Function);
      slots->u1.Function = reinterpret_cast<ULONG_PTR>(hook);
      VirtualProtect(&slots->u1.Function, sizeof(slots->u1.Function), old, &old);
      Log("%s hooked\n", name);
      return true;
    }
  }
  Log("%s import not found\n", name);
  return false;
}

}  // namespace

extern "C" {

IDirect3D9* WINAPI Direct3DCreate9(UINT sdk) {
  using Fn = IDirect3D9*(WINAPI*)(UINT);
  static auto f = Real() ? reinterpret_cast<Fn>(GetProcAddress(Real(), "Direct3DCreate9")) : nullptr;
  IDirect3D9* d3d = f ? f(sdk) : nullptr;
  Log("Direct3DCreate9(%u) -> %p%s\n", sdk, static_cast<void*>(d3d), g_plain ? " (passed through)" : "");
  if (d3d && !g_plain) PatchVtbl(d3d, 16, reinterpret_cast<void*>(&HookCreateDevice), reinterpret_cast<void**>(&g_create));
  return d3d;
}

// Everything else the system d3d9.dll exports by name, forwarded by jump stubs (same arguments, same stack): D3DX
// looks some up at run time (Direct3DShaderValidatorCreate9 when it assembles shaders - missing, a Neon game's engine
// set-up fails: Space Giraffe's "Impossible to initialise the Neon engine").
#define GR_FORWARDS(X) X(Direct3DCreate9Ex) X(Direct3DCreate9On12) X(Direct3DCreate9On12Ex) \
  X(Direct3DShaderValidatorCreate9) X(Direct3D9EnableMaximizedWindowedModeShim) X(DebugSetLevel) X(DebugSetMute) \
  X(PSGPError) X(PSGPSampleTexture) X(D3DPERF_BeginEvent) X(D3DPERF_EndEvent) X(D3DPERF_GetStatus) \
  X(D3DPERF_QueryRepeatFrame) X(D3DPERF_SetMarker) X(D3DPERF_SetOptions) X(D3DPERF_SetRegion)
#define GR_PTR(n) void* g_fwd_##n = nullptr;
GR_FORWARDS(GR_PTR)
#define GR_STUB(n) __declspec(naked) void fwd_##n() { __asm { jmp dword ptr [g_fwd_##n] } }
GR_FORWARDS(GR_STUB)

void ResolveForwards() {
  if (!Real()) return;
  wchar_t sys[MAX_PATH];
  GetSystemDirectoryW(sys, MAX_PATH);
  const HMODULE system = g_chain ? LoadLibraryW((std::wstring(sys) + L"\\d3d9.dll").c_str()) : nullptr;
  // (through the folder's own DLL: what it doesn't export, from the system's)
#define GR_RESOLVE(n) g_fwd_##n = reinterpret_cast<void*>(GetProcAddress(Real(), #n)); \
  if (!g_fwd_##n && system) g_fwd_##n = reinterpret_cast<void*>(GetProcAddress(system, #n));
  GR_FORWARDS(GR_RESOLVE)
}

}  // extern "C"

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(inst);
    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_start);
    g_log = _wfopen((ExeDir() + L"neonrev.log").c_str(), L"w");
    RepairLeftover();
    if (g_plain) {   // (the game as it would have been: nothing of Neon Rev)
      ResolveForwards();
      return TRUE;
    }
    nr_settings::Load(ExeDir() + L"neonrev.txt");   // (missing: written with the defaults, for the menu)
    ReadShowConfig();   // (before the settings: the Lightshow's overrides)
    if (g_show) Log("showcase: for the Lightshow (launcher %lu, stick block %s)\n", g_show_launcher, g_show_pad.c_str());
    LoadSettings();
    CloseHandle(CreateThread(nullptr, 0, &SettingsWatchThread, nullptr, 0, nullptr));
    // Not DPI aware on its own: with display scaling it would see a scaled-down desktop.
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    using SetCtx = BOOL(WINAPI*)(HANDLE);
    auto set_process = reinterpret_cast<SetCtx>(GetProcAddress(u32, "SetProcessDpiAwarenessContext"));
    if (g_dpi_aware) Log("DPI aware: %s\n", set_process && set_process(reinterpret_cast<HANDLE>(-4)) ? "yes" : "no");
    ResolveForwards();
    HookImport("DINPUT8.dll", "DirectInput8Create", reinterpret_cast<void*>(&HookDirectInput8Create),
               reinterpret_cast<void**>(&g_di8_create));
    if (g_show) {   // (the Lightshow: its windows never activate, in the show's place from the start)
      HookImport("USER32.dll", "CreateWindowExA", reinterpret_cast<void*>(&HookCreateWindowExA),
                 reinterpret_cast<void**>(&g_create_window));
      HookImport("USER32.dll", "ShowWindow", reinterpret_cast<void*>(&HookShowWindow),
                 reinterpret_cast<void**>(&g_show_window));
      HookImport("USER32.dll", "SetWindowPos", reinterpret_cast<void*>(&HookSetWindowPos),
                 reinterpret_cast<void**>(&g_set_window_pos));
    }
    HookImport("USER32.dll", "PeekMessageA", reinterpret_cast<void*>(&HookPeekMessageA),
               reinterpret_cast<void**>(&g_peek));
    HookImport("USER32.dll", "SetCursor", reinterpret_cast<void*>(&HookSetCursor),
               reinterpret_cast<void**>(&g_set_cursor));
    // (audit) the music visualiser's recording device
    HookImport("DSOUND.dll", "DirectSoundCaptureCreate", reinterpret_cast<void*>(&HookDSCCreate),
               reinterpret_cast<void**>(&g_dsc_create), 6);
    HookImport("DSOUND.dll", "DirectSoundCaptureCreate8", reinterpret_cast<void*>(&HookDSCCreate8),
               reinterpret_cast<void**>(&g_dsc_create8), 12);
  }
  return TRUE;
}
