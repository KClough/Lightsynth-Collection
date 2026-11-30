# Lightsynth Collection - plan and status

Goal: a historical record of Jeff Minter's light synths, each running smoothly on modern PC hardware, every one
reacting to the music the PC plays (Neon's analysis, shared), with the CRT+ / CRT++ looks. Same toolchain and
spirit as the Tempest Collection and Llamasoft on the ST. Disks, firmware and the Xbox dashboard are never in git.

## The programs
| Year | Program | Platform | Disk / file | Source reference | How it runs here |
|------|---------|----------|-------------|------------------|------------------|
| 1984 | Psychedelia | C64 | Psychedelia (1984)(Llamasoft).d64 | github.com/mwenge/psychedelia (6502, commented) | VICE x64 libretro core |
| 1985 | Colourspace | Atari 800 | Colourspace A.atr (Antic) | github.com/mwenge/psychedelia (COLORSPACE.md, src) | Atari800 libretro core |
| 1988 | Trip-A-Tron | Atari ST | TRIP1.TOS + RUN_ME.PRG | - | tripatron\: our own ST machine |
| 1995 | Virtual Light Machine | Jaguar CD | VirtualLightMachine.jag | github.com/mwenge/vlm (68K + GPU / DSP) | Virtual Jaguar (vendored, third_party\virtualjaguar) |
| 2005 | Neon | Xbox 360 dashboard | the user's dash.xex (Blades 2.0.1888) | - | neon\: static recompilation (ReXGlue) |

mwenge's index of Llamasoft sources: https://mwenge.github.io/llamaSource/. Sources are cloned to reference\ for
study (not committed).

Not in the collection (yet):
- Colourspace (1987, Atari ST): the A800 version covers it; the ST machine could run it later (no manual found).
- VLM-2 (2000, Nuon DVD players): lives in the Nuon player firmware ("pe", the playback engine; the Samsung
  DVD-N501 update, BIOS 1.3.52), not on any game disc. NUONDroid (github.com/RetroPortLab/NUONDroid, patch
  0008-vlm-host.patch -> NuanceResurrection src/vlmhost.cpp) runs it in a Nuance fork: loads "pe" onto MPE3, calls
  its jump table (PE_INIT, VLM_LOAD_FX, PE_MODE_PLAYER, VLM_ENTER), answers the comm bus (VDG, misc-IO timers,
  DMA), feeds a 256-point spectrum + 64-frame waveform + onsets, picks effects via VLM_EFFECT; picture 175x119
  YCrCb at ~20 fps. Its licence is not chosen yet: read it for understanding, re-implement rather than copy. Ours
  on top would be the loopback analysis, upscaling, CRT++ trails, pad controls. Needs the firmware file.
  2026-11-30: going native instead (as native T3K) - the user supplies the N501 update (nuon.zip, PE 1.3.51);
  MoparStephen's VLM2-Nuon (MIT) is the reference. Done: headless deterministic reference recorder (vlm2rec),
  firmware loader + bank parser (vlm2core), renderer test harness (vlm2test --pairs). Next: CPU renderer routines
  5 / 7 / 6 bit-exact, then the programs + analysis, then a GPU renderer. CLAUDE.md "VLM-2 (Nuon)"; the working
  handoff (firmware-specific details) is Private\VLM2\HANDOFF.md.

## Shared pieces
1. Music: Neon's analysis as one library (src/music.cpp: miniaudio WASAPI loopback, 2048 FFT, 20 log bands,
   bass / mid / treble, onsets, sections) with an adapter per program: Psychedelia / Colourspace / Trip-A-Tron
   are played like instruments (src/performer.cpp, src/motion.cpp); the VLM gets samples where its DSP read CD
   audio and reacts natively; Neon reads the bands itself.
2. Looks: CRT+ / CRT++ (src/crt.cpp + shaders), played by the synths' own state in CRT++.
3. Host: the libretro host (src/host.cpp, lr_host.cpp), menu.cpp (one settings menu in all five), settings,
   controls, volume, the launcher's look.
4. Launcher: lightsynth.exe, the programs in date order with a history card and manual each, Add to Steam, ALSO BY
   LLAMASOFT, and the Lightshow.

## Status (2026-11-28)
Done: all five programs, the launcher, the Lightshow (director, transitions, the viewer's effects, each synth's own
touch on the right stick), one pad layout for the three 8-bit / ST synths, CRT++ played by the synths, the
photosensitivity work on Colourspace, the VLM's speed work and effect names, the trimmed Neon with a user-supplied
dash.xex, Steam shortcut + art, icons, licences, the public package (tools/package_collection.ps1 -Public).

## Ideas and open questions
- Load on low-powered PCs in the Lightshow (two synths + the mixer): smaller captures; a few slow presents when
  Neon's graphics start.
- Two unexplained 0.8-1.4 s stalls in SDL_PollEvent in early test shows (the launcher logs slow / pad / focus
  events: "launcher: S: event 0x...").
- The VLM: why bank 9 is dark here (real VLM or emulation), the edit mode (Pause), file playback / drag and drop.
- Trip-A-Tron: more KML scenes, CRT++ played by its state as in the others.
- Manuals for Psychedelia and the VLM in the launcher's reader.
- The VIC-20 / C16 Psychedelia; Colourspace's preset banks (Caps); a picture without the C64 border.
- The Steam Deck: the launcher links C++/WinRT (windowsapp.lib), whose fine-grained api-ms-win-* imports may be
  missing under Proton - run it there.
