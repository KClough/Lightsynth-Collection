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
| 2000 | VLM-2 | Nuon DVD players | the user's Samsung DVD-N501 firmware update (nuon.zip, PE 1.3.51) | github.com/MoparStephen/VLM2-Nuon (runner, notes; MIT) | native (src/vlm2_*): bit-exact at 176 x 120, remastered on the GPU |
| 2005 | Neon | Xbox 360 dashboard | the user's dash.xex (Blades 2.0.1888) | - | neon\: static recompilation (ReXGlue) |

mwenge's index of Llamasoft sources: https://mwenge.github.io/llamaSource/. Sources are cloned to reference\ for
study (not committed).

Not in the collection (yet):
- Colourspace (1987, Atari ST): the A800 version covers it; the ST machine could run it later (no manual found).

## Releases
- v1.0 (2026-11-28): the five programs, the launcher, the Lightshow.
- v1.1 (in preparation): VLM-2 joins - native and remastered, its menu, launcher panel (firmware dropped on the
  window), the Lightshow (its stick on the viewer's right stick), icon, Steam art; programs' version info 1.1.
- v1.2 (next): Spout output (requested by a user, to mix the collection in Resolume): one Spout sender in the
  launcher - the Lightshow's mix, and the captured window of a program started from it (the Lightshow's
  Windows.Graphics.Capture already has every synth on the GPU in D3D11) - off by default. Spout SDK: BSD 2-Clause
  (a notice in licenses\). Spout is same-PC only; to another machine over the network: NDI (Spout's SpoutToNDI
  bridge, or Resolume's own NDI input).

## VLM-2: how it was done
VLM-2 lives in the Nuon player's firmware (the Presentation Engine), not on any disc. First a reference: the
user's firmware run headless in a Nuance copy (vlm2rec: deterministic frames, per-record dumps, controller /
beat / feed oracles). Then native, routine by routine, each checked against the recordings: the renderer (all 152
effects bit-exact), the controller and VLMBeat, the field feed, the renderer's kernel, the frame loop. Then the
remaster: the exact renderer notes what it drew as resolution-free commands, replayed at any size, 60 pictures a
second (previews between the N501's frames) and widescreen - on the GPU (one compute dispatch a replay, half-float
canvases) with the CPU renderer as reference and fallback. CLAUDE.md "VLM-2 (Nuon)" has the details; the
firmware-specific working notes are in Private\VLM2\HANDOFF.md (not in git).
Open:
- Effect names (as vlm_fx kNames, from contact sheets of all 152).
- 120 pictures a second (Preview takes any t already: 5 previews + the frame per 1/20 s).
- An exact engine-vs-vlm2rec test from a full snapshot (start values, effect change - VLMChangeEffect $805D8370
  not read yet); auto change modes 1 / 2 untested against the N501.

## Shared pieces
1. Music: Neon's analysis as one library (src/music.cpp: miniaudio WASAPI loopback, 2048 FFT, 20 log bands,
   bass / mid / treble, onsets, sections) with an adapter per program: Psychedelia / Colourspace / Trip-A-Tron
   are played like instruments (src/performer.cpp, src/motion.cpp); the VLM gets samples where its DSP read CD
   audio and reacts natively; VLM-2 gets the music as the N501's runner fed it (src/vlm2_feed); Neon reads the
   bands itself.
2. Looks: CRT+ / CRT++ (src/crt.cpp + shaders), played by the synths' own state in CRT++ (not VLM-2: its effects
   are trails already).
3. Host: the libretro host (src/host.cpp, lr_host.cpp), menu.cpp (one settings menu in all six), settings,
   controls, volume, the launcher's look.
4. Launcher: lightsynth.exe, the programs in date order with a history card and manual each, Add to Steam, ALSO BY
   LLAMASOFT, and the Lightshow.

## Status (2026-12-01)
Done: all six programs, the launcher, the Lightshow (director, transitions, the viewer's effects, each synth's own
touch on the right stick), one pad layout for the three 8-bit / ST synths, CRT++ played by the synths, the
photosensitivity work on Colourspace, the VLM's speed work and effect names, the trimmed Neon with a user-supplied
dash.xex, VLM-2 native and remastered with a user-supplied firmware update, Steam shortcut + art, icons, licences,
the public package (tools/package_collection.ps1 -Public).

## Ideas and open questions
- Load on low-powered PCs in the Lightshow (two synths + the mixer): smaller captures; a few slow presents when
  Neon's graphics start.
- Two unexplained 0.8-1.4 s stalls in SDL_PollEvent in early test shows (the launcher logs slow / pad / focus
  events: "launcher: S: event 0x...").
- The VLM: why bank 9 is dark here (real VLM or emulation), the edit mode (Pause), file playback / drag and drop.
- Trip-A-Tron: more KML scenes, CRT++ played by its state as in the others.
- Manuals for Psychedelia, the VLM and VLM-2 in the launcher's reader.
- The VIC-20 / C16 Psychedelia; Colourspace's preset banks (Caps); a picture without the C64 border.
- The Steam Deck: the launcher links C++/WinRT (windowsapp.lib), whose fine-grained api-ms-win-* imports may be
  missing under Proton - run it there (VLM-2's GPU picture there goes through vkd3d).
- The launcher's pinwheel icon has five blades (one per program of v1.0).
