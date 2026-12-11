Neon - the Xbox 360 dashboard's light synth, native on PC
=========================================================

Jeff Minter's Neon light synth from the original Xbox 360 "Blades" dashboard, running natively on the PC.
100 presets, 60 fps, rendered at your screen's
resolution, reacting to whatever your PC is playing.

Setup
  Neon needs one file of the dashboard it came from, which is not included: dash.xex from the "Blades"
  dashboard, version 2.0.1888 (SHA-256 38f9d594b923d2aaee0a0b79cc2a511172c6b8ed48d6ad4f243d8d05033f3ad1).
  The Internet Archive has it: https://archive.org/details/xbox360dashboardxexformat
  ("Xbox 360 Dashboard.zip", 607 MB; the file is Dashboards\Blades\dash.xex inside it). Or just that file:
  https://archive.org/download/xbox360dashboardxexformat/Xbox%20360%20Dashboard.zip/Xbox%20360%20Dashboard%2FDashboards%2FBlades%2Fdash.xex
  In the Lightsynth Collection: drop dash.xex, or the whole zip, on the launcher's window. On its own:
  put dash.xex in game\ next to neon.exe, or run neon.exe --neon_install="<dash.xex or the zip>".
  Either way Neon keeps only the part it needs, game\neon_core.xex (1.3 MB); the zip and dash.xex can go.
  Then run neon.exe. No installation is needed; the whole folder can be moved or copied.

Music
  By default Neon listens to whatever the PC is playing: start Spotify, YouTube, a media player or anything
  else, before or after Neon. It hears the default output device (where your sound is going).
  To have Neon play music files itself instead:
    neon.exe --neon_audio="D:\Music\Some Album"      (a folder: plays every WAV / MP3 / FLAC / OGG, looping)
    neon.exe --neon_audio="D:\Music\song.mp3"        (one file)
    --neon_audio_volume=50                           (playback volume, percent)
  Or choose music while Neon runs (it switches from whatever it was playing or listening to):
    drag music files or folders onto the window      (several at once: played in the order dropped)
    press O                                          (the Windows file picker; pick one or more files)
    press Shift+O                                    (pick a folder)

Controls (controller / keyboard)
  D-pad left / right     Left / Right arrows    previous / next preset in the bank
  D-pad up / down        Up / Down arrows       previous / next bank (8 banks of up to 16 presets)
  Left stick             W A S D                shape the picture (what it changes depends on the preset)
  Right stick            I J K L                shape the picture
  A / B (hold)           Space / B              ramp effects up while held (depends on the preset)
  X / Y                  X / Y                  with LB: pick which layer parameters the D-pad edits
  LB (hold)              Q                      D-pad and sticks edit the preset's layers instead
  RB (hold)              E                      changes how layers are set up (depends on the preset)
  Start                  Enter                  reset layer parameters to the preset's defaults
  Back                   Tab / Esc              the settings menu (readout, music, picture, quit)
  Start + Back           Enter + Tab            quit
                         F1                     show / hide the readout (preset, music, frames a second)
                         F11 or Alt+Enter       fullscreen on / off
                         O / Shift+O            choose music files / a music folder (see Music)
  More controllers can be connected: presets can give layers to controllers 2-4.

Display
  Neon renders at your main display's resolution (a whole multiple of 1280x720) and fills the screen; the
  console kept a few percent of TV-safe border, which is trimmed.

Options (on the command line or in a shortcut, e.g. neon.exe --fullscreen=true)
  --fullscreen=true                    start fullscreen
  --neon_preset=<n>                    start on preset n (0-99)
  --neon_preset_seconds=<s>            move to the next preset every s seconds
  --resolution_scale=<1-4>             render scale (default: chosen from the display; 1 = the console's 720p)
  --neon_fill_screen=false             keep the console's TV-safe border
  --neon_pad=0                         ignore controllers (Neon then plays by itself)
  --log_file=neon.log                  write a log

Files
  neon.exe             the program
  *.dll                the Visual C++ runtime it uses
  game\neon_core.xex   the part of your dashboard file Neon uses (made from your dash.xex; see Setup)
  userdata\            created on first run: the settings menu's choices (neon_settings.txt)
  logs\                created on first run: the last run's log (neon.log) and the one before
  licenses\            third-party licences (start with THIRD-PARTY-NOTICES.txt)

Requirements
  64-bit Windows 10 or 11 with a Direct3D 12 graphics card.
