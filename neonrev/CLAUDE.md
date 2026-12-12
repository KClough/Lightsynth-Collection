# Neon Rev - Neon from Gridrunner Revolution, alone

Gridrunner Revolution (Steam 27810, Llamasoft 2010) runs on Neon, the light-synth engine of the Xbox 360 dashboard
(..\neon = that one, recompiled). Neon Rev runs the user's own Revolution with our d3d9.dll beside it and shows only
Neon: its own 113 scenes, following the PC's music, steered with a pad. Handed over from the Gridrunner Collection
(C:\Gridrunner) on 2026-12-05.

- Bring your own Revolution: it is on sale (Steam), so nothing of it is ever in git or a package - only our DLL.
  Neon Rev runs INSIDE the user's own copy, started by Steam (a mod that doesn't interfere with a live product); never a separate exe loading the game's decrypted code (that would be getting round its DRM).
- src/d3d9_proxy.cpp (+ .def): the DLL. build.bat -> build\d3d9.dll (32-bit, cl; build\ is git-ignored).
  The settings menu (Back / Esc; MenuFrame in d3d9_proxy.cpp): lsmenu.cpp/.h = neon\src\lsmenu.* as they are (keep
  alike with src/menu.cpp), nr_pixfont.* = neon_pixfont with a triangle list drawn through the real D3D9 calls,
  nr_settings.* = neon_settings on neonrev.txt. Accent lime (190, 255, 70). Test: menu_at = S.
- start_neonrev.bat: keeps the game folder's own d3d9.dll (the Gridrunner Collection's helper, or none) as
  d3d9.dll.before-neonrev, puts ours there, starts the game through Steam, waits for it to close, puts the old one
  back. GRREV_DIR = another Revolution folder. The Lightsynth launcher's Neon Rev panel does the same (ls_launcher.cpp
  NeonRevInstall / NeonRevRestore, same file names) and also writes neonrev_launcher.txt (its pid) beside the game:
  the menu then says "Return to launcher" (FromLauncher). start_neonrev.bat marks its runs with neonrev_bat.txt.
- Leftovers (2026-12-11, RepairLeftover in DllMain): the swap's markers there but no owner (no live pid in
  neonrev_launcher.txt / neonrev_show.txt - or such a file written in the last 20 s, FileFresh: on the Deck the
  launcher's pid can't be seen from the game's Proton prefix, so the launcher writes neonrev_launcher.txt every 2 s
  while the run is its own - no neonrev_bat.txt) = a put-back that never happened. The DLL renames
  itself to d3d9.dll.neonrev-old (allowed while loaded), moves the kept DLL back (or removes the -none marker), and
  this run is plain (g_plain: no hooks, every call forwarded) through a copy of the kept DLL (d3d9.dll.neonrev-chain -
  LoadLibrary of d3d9.dll's own path would return us) or the system's. Tested with a 32-bit loader in a scratch
  folder: helper kept / none / a live owner left alone.
- The Lightshow (2026-12-06): the launcher also writes neonrev_show.txt (launcher pid, pos, size, pad = the show's
  stick block) before asking Steam; with that launcher alive the DLL is a showcase (ReadShowConfig, g_show): the
  game's windows at that place (the primary screen's corner, behind the show: D3D9 draws nothing off every screen -
  the capture was white) and size, never activated (CreateWindowExA / ShowWindow / SetWindowPos
  hooked; Adjust sizes the device), present immediate + max_fps <= 60, ShowFrame instead of the menu (no menu, text,
  pad or keys; the block's right stick flies / turns; a random scene at the start, 6 s after each turn off air, and
  every 30 s on air unless held), and it closes itself once the launcher is gone. NeonRevRestore removes the file.
  Test setting show_probe = N: the back buffer saved every N s (grrev_shot_*.bmp), the scene and MIXER values logged.
- The sticks and the 3D (2026-12-06): the layer runner's draw calls for CUBE (0x42142b -> 0x4894f0), ENEMY_SHAPE
  (0x421460 -> 0x4747b0) and TUNNEL (0x421750 -> 0x483ff0) go through our stubs, which multiply the view matrix
  (0x587a80, row vectors) by NeonViewApply's turn / zoom / stretch in view space - shapes and cards about a point
  ahead (the world origin's depth), the tunnel about the eye (about a point ahead the eye left the tube: black round
  it). TEXCON (the flat picture) is not wrapped, so the MIXER feedback trails what turns. Left stick turns (held:
  keeps turning), right stick x rolls / y zoom, LT / RT stretch; it all stays when let go and drifts back slowly after
  5 s idle (like the 360's Neon). Survey of 82 scenes (dump_image 8 + quarter-size pictures): ENEMY_SHAPE in 75,
  TUNNEL 11 (31, 32, 45, 63, 73, 94, 104, 105, 85 / 92 / 99), CUBE 8 (37, 44, 51, 58, 65, 72, 88, 112). Tests:
  dump_image = 10 + test_scene = N (its scene), view_test = 1 (the 3D turned in 5 s steps by time, no pad needed; logs
  the view and the wrapped draws). The d-pad up / down = ten scenes on / back.
- Settings: neonrev.txt next to GridRunnerRev_PC.exe (the list is at the top of d3d9_proxy.cpp); log neonrev.log there.
- NOTES.md: everything found so far (addresses, the engine's layers, music, the pad, what didn't work).
- tools/ (Python needs capstone + Pillow):
  - run_test.ps1: one scripted run - DLL swapped in and back, extra neonrev.txt settings for the run (e.g.
    "dump_image = 10"), foreground-only screenshots, log copied to logs\neonrev\<tag>.log. (Rewritten for Neon Rev at
    the handover; first run 2026-12-06: works, the game folder put back.)
  - dis_x86.py <image> <hex address> [hex length]: disassembles the decrypted game (strings shown);
    xref.py <image> "string" ...: which code uses a string, in which function; chunk.py: unpacks chunk.chunk;
    ox.py / oxdump.py: read a modules.ox; dis_vs.py: shader-model-3 disassembler; sheet.py: a contact sheet;
    neon_ox_convert.py / routes.py / statediff.py: the dashboard-presets investigation (old scratch paths inside).
- Private\NeonRev\ (not in git - made from a local copy of the game and dashboard; never publish):
  grrev_image.bin = the game's code as decrypted in memory (base 0x400000; dump_image = 6 makes it again, as
  grrev_image.bin in the game folder), all.txt = its whole disassembly (dis_x86.py over 0x401000-0x4bc000), runner.txt
  / mixer_fn.txt / f419a00.txt = the layer runner, VLM_MIXER and the preset loader; dash_*.txt = the same parts of the
  dashboard's recompiled Neon (..\neon\generated); vs_composite.bin = the final draw's vertex shader; chunk\ = the
  game's chunk.chunk unpacked (Media\modules3.ox = the scenes); ox\ = the dashboard's modules.ox (+ converted).
- Test runs start the game on the user's screen: ask first. Screenshots only while the game is in front. The game's
  first frame comes ~9 s after Steam is asked; the test modes pick their scene at 10 s and act from ~15 s.
- Edit C++ with the Edit / Write tools (shell heredocs have turned "\n" in C++ strings into real newlines). From
  PowerShell never pipe a script into "python -": it opens the interactive prompt and hangs; use a .py file.
