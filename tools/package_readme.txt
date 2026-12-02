LIGHTSYNTH COLLECTION
Jeff Minter's light synthesisers, 1984 - 2005, on the PC - each one playing along to whatever music the PC plays.

Start LightsynthCollection.exe.

The programs aren't code-signed, so the first time one starts Windows may say "Windows protected your PC" (unknown
publisher): choose More info, then Run anyway. Or unblock the zip before unpacking it (right-click it, Properties,
tick Unblock, OK) and no program will ask. The source is at https://github.com/jedeyesniv-art/Lightsynth-Collection.

Microsoft Defender may flag the zip or a program with a name ending in "!ml" (for example
Trojan:Script/Wacatac.H!ml). "!ml" means a machine-learning guess in the cloud, not a match with known malware. It
often falls on new, unsigned programs such as emulators. It's a false positive: everything here is built from the
source above, and the zip contains no scripts. To allow it: Windows Security > Virus & threat protection >
Protection history, pick the item, Actions > Restore (or Allow). A false-positive report to Microsoft
(https://www.microsoft.com/wdsi/filesubmission) helps clear it for everyone.

  Left / Right (d-pad, stick, LB / RB)   choose
  A / Enter                              start
  X / H                                  the program's history card (Up / Down scroll)
  Y / M                                  the program's manual (Colourspace, Trip-A-Tron, Neon): Up / Down or the left
                                         stick scroll, Left / Right a page, LB / RB ten pages, Home / End
  Back / Esc                             settings (fullscreen, background motion, backgrounds play the music,
                                         Add to Steam)
  S (keyboard)                           Add to Steam: the collection as a non-Steam game with its library art
                                         (Steam closes for a moment and starts again; already in Steam - on the
                                         Steam Deck always - it sets the art: Steam shows it after a restart)
  B                                      quit
  F11                                    fullscreen on / off

The programs
  Psychedelia (1984, Commodore 64)    psychedelia.exe - the original disk on an emulated C64 (VICE)
  Colourspace (1985, Atari 800)       colourspace.exe - the original disk on an emulated Atari 800 (Atari800)
  Trip-A-Tron (1988, Atari ST)        Trip-A-Tron\tripatron.exe - the original on an emulated Atari ST
  Virtual Light Machine (1995, Jaguar CD)   vlm.exe - the VLM core on an emulated Jaguar (Virtual Jaguar)
  VLM-2 (2000, Nuon DVD players)      VLM-2\vlm2.exe - VLM-2 rebuilt natively, remastered (high resolution, 60 a
                                      second, widescreen; its settings turn that off for the Nuon's own picture)
  Neon (2005, Xbox 360)               Neon\neon.exe - Neon, native on the PC
  Lightshow                           all of them mixed live like a TV vision mixer, the changes chosen by the music

Neon needs one file you supply: dash.xex of the Xbox 360 "Blades" dashboard, version 2.0.1888. The Internet
Archive has it: https://archive.org/details/xbox360dashboardxexformat - download "Xbox 360 Dashboard.zip" (607
MB) and drop it on the launcher's window (or just its Dashboards\Blades\dash.xex). The launcher takes out only
the part Neon needs (Neon\game\neon_core.xex, 1.3 MB); nothing else from the zip is kept, and the zip can go.
Until then Neon's panel is greyed out and the Lightshow plays without it.

VLM-2 needs the Samsung DVD-N501's firmware update, which you supply: download nuon.zip from
http://www.nuon-dome.com/n501firmware.html and drop it on the launcher's window (no need to unzip it). VLM-2 reads
its effects straight from it (a copy goes in VLM-2\game\). Until then its panel is greyed out.

In the Lightshow (play with it any time; let go and it springs back)
  Left stick left / right    smaller (mirrored tiles, a kaleidoscope) / bigger
  Left stick up / down       glow / echo trails
  RT                         pulses of light on the beat (by how far it is pressed)
  LT                         jitter on the beat
  A / Space                  hold this synth on screen; again: move on
  X / F                      freeze the effects as they are; again: let them go
  B / Back / Esc / a click   end the show (keys: arrows = the left stick, E = RT, Q = LT)
  Right stick                each synth's own touch:
                               Psychedelia / Colourspace: right pulse, left slow-mo, up rush, down shrink
                               Trip-A-Tron: places the light (spirograph); in a starfield, flies it
                               Virtual Light Machine: its Hyperdelic Interactor (about half the effects follow it)
                               VLM-2: its joystick (nearly every effect follows it)
  While Neon is on air both sticks are its own camera: left = zoom (up / down) and roll (left / right), right =
  tumble the scene; let go and Neon's automatic camera squares it up again.

Each listens to the PC's sound output (whatever is playing: Spotify, YouTube, a music player...). Play some music,
then start one. Psychedelia, Colourspace, the VLM and VLM-2 return to the launcher from their menus (Back / Esc:
Return to launcher); Trip-A-Tron through its menu's Quit; Neon with Esc twice (or Start + Back).

In a program
  Psychedelia, Colourspace and Trip-A-Tron share one pad layout: left stick moves the light, RT paints (half
  pressed: pulses), R3 locks it on, LB / RB presets (Trip: palettes), d-pad up / down symmetry, left / right shape
  (Trip: effect), A surprise me, B an accent (burst / strobe; Trip: the number row), LT preset bank (Trip: the
  other demo), Start the music mode (full / pulse / off), Back the menu. Right stick: Psychedelia / Colourspace
  push the live settings out from the preset (pulse, slow-mo, rush, shrink); Trip-A-Tron's places the light
  (spirograph). The PC keyboard is the machine's keyboard (F10 menu).
  VLM: d-pad effect and bank, Y random, Start automatic changes, A B X = the Jaguar's A B C, Back the menu.
  VLM-2: d-pad effect (up / down ten at a time), both sticks its joystick (added together: further when they agree,
  cancelling when they don't), Y random, A / Start automatic changes, X beat detection, B remaster on / off, Back
  the menu (resolution for slower PCs, widescreen, change timer in 10 s steps).
  Trip-A-Tron also: hold LB / RB for the effect / symmetry wheels, Y the Control Panel (held: the plot stages),
  X stops the patterns, L3 held the right mouse button. Its menu lists every control.
  Neon: d-pad preset and bank, Back the readout, drop music files on its window to play them.

Folders
  Psychedelia\, Colourspace\, Virtual Light Machine\, VLM-2\, Trip-A-Tron\, Neon\
               one folder per program: its exe, game\ (its disk: Psychedelia's .d64, Colourspace A.atr,
               VirtualLightMachine.jag, Trip-A-Tron's; VLM-2's nuon.zip and Neon's neon_core.xex once you supply
               them),
               licenses\, userdata\
  art\         the launcher's panels
  steam_art\   Steam library art for Add to Steam (capsule, wide, hero, logo; by hand: right-click the
               collection in Steam > Manage > Set custom artwork)
  manuals\     the manuals as text: Colourspace (Jeff's, from Antic's disk B), Trip-A-Tron (typed up by James "Piku"
               Grimwood in 2003), Neon (the Xbox 360 manual from Llamasoft's minotaurproject.co.uk)
  system\      (in Psychedelia\ and Colourspace\) the emulators' own files, written by them
  userdata\    the launcher's settings (launcher_settings.txt) and the Lightshow's; each program keeps its own
  licenses\    our licence and THIRD-PARTY-NOTICES.txt (every part, its licence, where its source is); each
               program's folder has its own licenses\ for what it contains

Licences
  Our code is under the MIT No Attribution licence. vlm.exe contains Virtual Jaguar and is under the GPL version 3
  as a whole; the emulator cores (VICE, Atari800) are GPL-2 programs of their own. Their source - and ours - is in
  the Lightsynth Collection's repository, https://github.com/jedeyesniv-art/Lightsynth-Collection
  (licenses\THIRD-PARTY-NOTICES.txt has the details). The light synths are Jeff Minter's / Llamasoft's, included
  with the blessing of Jeff Minter and Giles. Each program's folder has its own licenses\ (Neon's third-party
  notices are in Neon\licenses\).

This is a local copy: Neon's file and VLM-2's firmware in it come from your own copies. Don't share it.
