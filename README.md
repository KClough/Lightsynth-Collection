# Lightsynth Collection

Jeff Minter's light synthesisers, 1984 - 2005, on the PC - each one playing along to whatever music your PC plays.

I am pleased to present here the latest in a series of projects aimed to bring life back into the classic games of
Llamasoft with modern enhancements. This Lightsynth Collection brings together all of Jeff Minter's rarest and most
exotic software for the first time since release in a package that respects and enhances the originals with some
unique additions.

The Lightsynths contained here are Psychedelia (1984, C64), ColourSpace (1985, Atari 800), Trip A Tron (1988, Atari
ST), Atari Jaguar's VLM1 (1995), the Nuon's VLM2 (2000) and XBOX360's legendary Neon (2005). As a bonus mode, we
have added a Lightshow which mixes random, autoplaying effects from all six lightsynths, synced to any local music
and with the ability to affect the output with your controller.

The addition of VLM2 to the collection marks a major milestone in the preservation of Llamasoft's Lightsynths. While
Neon was widely available in the XBOX360, VLM2 was originally only included within select Nuon DVD players and long
thought unobtainable. A dump of this has only just been recovered by user MoparStephen here:
https://github.com/MoparStephen/VLM2-Nuon. This combined with Frogacuda's work on our Tempest 3000 port has given an
understanding of Nuon's workings to enable VLM2 to be run standalone on PC for the first time ever. Also including
high resolutions and an unlocked framerate. It has to be seen to be believed.

All Lightsynths contain their original controls on the keyboard along with a controller interpretation. The
original controls will give greatest control, but I believe the controller adaptation is good to play with in
general and allows for a lot of expressivity. While VLM and Neon could react to music, the early Lightsynths were
not designed with this in mind. This collection includes modes where these synths too will autoplay along to music,
allowing you to affect their output in realtime or take over entirely if you wish.

Where possible we've included docs and manuals so you can learn the real intricacies of the software. If you have
any gaps in this collection, please get in touch and let me know.

To enhance the look of the vintage synths, I have included my psychedelic CRT++ on by default, with enhancements for
this collection. You can see the original look of the synths by turning this option off in any game, or tweak it to
your liking.

This project was coded by AI but curated by a human. Detailed notes from Claude follow:

## The light synths

| Year | Program | Originally on | How it runs here |
|------|---------|---------------|------------------|
| 1984 | **Psychedelia** | Commodore 64 | the original disk on an emulated C64 (VICE) |
| 1985 | **Colourspace** | Atari 800 | the original disk on an emulated Atari 800 (Atari800) |
| 1988 | **Trip-A-Tron** | Atari ST | the original on our own Atari ST machine |
| 1995 | **Virtual Light Machine** | Atari Jaguar CD | the VLM core on an emulated Jaguar (Virtual Jaguar) |
| 2000 | **VLM-2** | Nuon DVD players | rebuilt natively, every effect as the player drew it, then remastered - you supply the player's firmware, see below |
| 2005 | **Neon** | Xbox 360 dashboard | native on the PC (static recompilation) - you supply one file, see below |

## Features

- **Every synth listens to your PC.** Spotify, YouTube, a music player: whatever is playing, each program hears it
  (WASAPI loopback) and reacts. The original programs never heard music this way (except the VLM, which listened to
  CD audio): the 8-bit and ST synths are *played* by the music like instruments - gestures that grow with the music's
  fullness, straight-line strikes on isolated beats, new presets, symmetries and shapes at drops, breakdowns and
  phrase changes. The VLM gets the music where its DSP read the CD; VLM-2 gets it as the Nuon player fed it; Neon
  reads it as it did on the Xbox 360.
- **VLM-2, native and remastered.** All 152 effects rebuilt from what the Samsung DVD-N501's firmware does - frame
  for frame identical to the player's own 176 x 120 picture - then drawn again on the GPU at your screen's
  resolution, 60 pictures a second and widescreen. One switch in its menu turns it back into the Nuon's own picture.
  Both sticks play VLM-2's joystick, which moves nearly every effect.
- **The Lightshow.** All six run at once, off-screen, captured live on the GPU and mixed like a TV vision mixer:
  cuts, crossfades, bursts, wipes, duets, chosen by the music's sections. Play with it any time without breaking it:
  kaleidoscope tiles, glow, echo trails, light pulses, jitter, freeze, hold - and each synth's own touch on the
  right stick (Neon's camera, VLM-2's joystick, the VLM's Hyperdelic Interactor, Trip-A-Tron's spirograph and
  starfields).
- **Instruments on a pad.** Psychedelia, Colourspace and Trip-A-Tron share one pad layout: the left stick moves the
  light, RT paints (half pressed: pulses), A surprises you, B adds an accent, the right stick pushes each program's
  live settings out from the preset (pulse, slow-mo, rush, shrink). Readouts beside the picture show what is on.
- **One launcher** with cover panels, each program's history, its manual (Colourspace, Trip-A-Tron, Neon) and a
  background light synth of its own that plays your music too. Add to Steam (with library art) from its settings.
- **One settings menu** in all six programs: controls, picture, sound, return to the launcher.
- **CRT+ and CRT++ looks**: a CRT shader with halation and an aperture grille, and CRT++'s feedback trails, which
  stream from the light, take the synth's own colours and follow the right stick.
- **Safer to watch**: Colourspace's full-screen stroboscopics are replaced by a beat pulse, and a flash guard
  keeps the 8-bit synths under the WCAG general flash threshold. Light synths still flash and pulse: take care if
  you are sensitive to flashing light.
- **The Virtual Light Machine, faster**: all 90 effects (named), at under 3 ms a frame.

## Playing

Download the release zip, unpack it anywhere and start `LightsynthCollection.exe`. Play some music first. The
package includes the disks for Psychedelia, Colourspace, Trip-A-Tron and the Virtual Light Machine. Its README.txt
lists every control.

**Neon** needs one file you supply: `dash.xex` of the Xbox 360 "Blades" dashboard, version 2.0.1888. The Internet
Archive has it: https://archive.org/details/xbox360dashboardxexformat - download "Xbox 360 Dashboard.zip" and drop
it (or just its `Dashboards\Blades\dash.xex`) on the launcher's window. The launcher keeps only the part Neon needs
(1.3 MB); until then Neon's panel is greyed out and the Lightshow plays without it.

**VLM-2** needs the Samsung DVD-N501's firmware update, which you supply: download `nuon.zip` from
http://www.nuon-dome.com/n501firmware.html and drop it on the launcher's window - no need to unzip it. VLM-2 reads
its effects straight from it; until then its panel is greyed out.

Requirements: 64-bit Windows 10 or 11; for Neon a Direct3D 12 (or Vulkan) GPU; for VLM-2's high-resolution picture a
Direct3D 12 GPU (without one it draws on the processor, at up to 1080 rows); for the Lightshow Direct3D 11.

**Windows SmartScreen**: the programs aren't code-signed, so the first time you start one Windows may say "Windows
protected your PC" (unknown publisher). Choose **More info**, then **Run anyway**. You can also unblock the zip
before unpacking it: right-click it, Properties, tick **Unblock**, OK. The source of every program is in this
repository if you'd rather build it yourself.

**Microsoft Defender / antivirus warnings**: Defender sometimes flags the zip or one of the programs with a name
ending in **!ml**, such as `Trojan:Script/Wacatac.H!ml`. The `!ml` means the verdict came from a machine-learning
guess in the cloud, not from a match with any known malware. These guesses often fall on new, unsigned programs
that few people have downloaded yet, especially emulators and recompiled code, which look unusual to a heuristic.
It's a false positive: every program is built from the source in this repository, and the release zip contains no
scripts. If you'd rather check for yourself, upload the zip to https://www.virustotal.com, or build it from source.
To get past the warning, restore the file from Windows Security > Virus & threat protection > Protection history
(Actions > Restore or Allow), or add the collection's folder as an exclusion. Each false-positive report sent to
Microsoft (https://www.microsoft.com/wdsi/filesubmission) helps clear it for everyone.

## Sources and thanks

- The light synths are Jeff Minter's / Llamasoft's, included with permission.
- mwenge's Llamasoft Source Code Project, https://mwenge.github.io/llamaSource/, made much of this possible:
  - Psychedelia and Colourspace: https://github.com/mwenge/psychedelia (commented disassembly; Colourspace in its
    COLORSPACE.md and src)
  - Virtual Light Machine: https://github.com/mwenge/vlm (reconstructed source; the VirtualLightMachine.jag in the
    package is its build)
- VLM-2: MoparStephen's VLM2-Nuon, https://github.com/MoparStephen/VLM2-Nuon - its firmware research and runner
  (our field feed is ported from it, MIT) made the native VLM-2 possible.
- Trip-A-Tron's manual was typed up by James "Piku" Grimwood in 2003; Colourspace's is Jeff's own, from Antic's
  disk; Neon's is Jeff's guide from minotaurproject.co.uk.
- Emulation and libraries: VICE, Atari800, Virtual Jaguar (our fork is in `third_party/virtualjaguar`), Musashi,
  SDL 3, miniaudio, miniz, the ReXGlue SDK. `licenses/THIRD-PARTY-NOTICES.txt` lists every part, its licence and its source.

## Building

Windows, Visual Studio 2026 (18) with its clang and CMake, Ninja, Git Bash, Python 3 with Pillow (for the art
scripts). The repository has no disks, firmware or dashboard files: put them in `Private\` (see CLAUDE.md "Layout").

1. `third_party\SDL` (SDL 3.4.16 source) and `third_party\miniaudio` (0.11.21); `tripatron\third_party\musashi`
   (https://github.com/kstenerud/Musashi) and `tripatron\third_party\miniaudio`.
2. The libretro cores: `tools/build_cores.sh` in Git Bash with a MinGW-w64 gcc / make (`MINGW=<its folder>`).
3. `build.bat` -> `build\` (the launcher, Psychedelia, Colourspace, the VLM, VLM-2); `tripatron\build.bat`.
4. Neon: the ReXGlue SDK (https://github.com/rexglue/rexglue-sdk, with the patches named in
   `neon/patches/rexglue-sdk`) installed to `neon\third_party\rexglue-sdk\win-amd64`, `dash.xex` in
   `Private\Neon\`, then `neon\build_trimmed.bat` / `neon\Tools\package_portable.ps1`.
5. `tools\package_collection.ps1 -Public` -> `dist\public\LightsynthCollection-<version>.zip`.

CLAUDE.md (and `tripatron/CLAUDE.md`, `neon/CLAUDE.md`) are the working notes: how each part works, the addresses
and patches, test options. PLAN.md has the status and ideas.

## Licence

Our code is under the MIT No Attribution licence (LICENSE). `vlm.exe` contains Virtual Jaguar and is under the GNU
GPL version 3 as a whole; the emulator cores (VICE, Atari800) are GPL-2 programs of their own. See
`licenses/THIRD-PARTY-NOTICES.txt`.
