# Neon Rev - findings

Handed over from the Gridrunner Collection on 2026-12-05 (C:\Gridrunner NOTES.md, "Gridrunner Revolution"). The text
below is the investigation as it was written there, oldest first. Names in it from that project:
- "Neon PC", "neon = 1" = this program (now Neon Rev: always Neon, settings in neonrev.txt instead of the game
  helper's grrev_helper.txt).
- "the helper", src/grrev/d3d9_proxy.cpp = this folder's src/d3d9_proxy.cpp.
- tools/neon_ox_convert.py = this folder's tools/; scratchpad scripts (dis_vs.py, routes.py, statediff.py) are
  copied into tools/ too.
- tools/neon_rev.bat = start_neonrev.bat (it now swaps the DLL in and back out instead of switching a setting).

Where things stand (2026-12-05): Revolution's own 113 scenes alone, no game; the soundtrack silenced; our 20-band
music analysis feeding the engine and driving each chain's red / green / blue gains (neon_music); RB / LB and the
d-pad change scenes; the sticks steer the scenes' MIXER feedback (neon_steer); tested, working. Next (2026-12-05): these settings in the Lightsynth launcher (or an overlay); a name or number for
each scene, shown on screen with a setting to turn it off; a panel in the launcher that starts it.

In the Lightsynth Collection (2026-12-06): builds here (neonrev\build.bat, VS 18 vcvars32, no warnings); the game
folder has the Gridrunner Collection's own helper d3d9.dll back. First run from here (tools/run_test.ps1, 2026-12-06,
logs\neonrev\handover.log): runs as before - Neon mode, 60 presents/s, 0.4 ms frame work, a scene on screen at 30 s
(black at 22 s: scene 0 starts black); the game folder put back. No music playing (bands 0), no pad. Not yet run
from here: start_neonrev.bat. Settings keep their names
(neon_music, neon_steer, dump_image ...), read from neonrev.txt. tools/routes.py, sheet.py, statediff.py still have
the investigation's fixed paths (C:/Lightsynth/Private/Neon, neon/logs, the game folder).

- Neon inside Revolution (2026-12-05: pull Neon out of it for the Lightsynth Collection, C:\Lightsynth\neon =
  the Xbox 360 dashboard's Neon, recompiled). First look: Revolution IS the Neon engine (x86, D3D9), not a cousin.
  Image dumped with dump_image = 6 (new: 15 s after the first frame, no pad needed; 1 waits for a pad read).
  - Same API order as the dashboard's glue, at start-up 0x404c40: Media\modules3.ox (Shader 3.0; modules2.ox for
    2.0) read from chunk.chunk -> textures 0 / 1 = llamasoft.jpg / yak1.jpg (yak1.jpg = the dashboard's, byte for
    byte) -> 0x40ad30 LoadModules(&ctx 0x54d3d0, data, size, 2, textures 0x54cab8, device): allocs 0x156974 bytes
    (dashboard 0x6C8D0), magic 0x0F10551E, copies the .ox to ctx+4 -> 0x40da80 Neon_Init (ctx, device, sizes,
    "LevelsName.txt", ...). Engine globals G = [0x54d54c] (the same block the pad / rotation work used).
  - Layer runner 0x420ae0: switch on the layer type (table 0x421bcc, 0..34): 0 CONTROL 1 POB 2 GRAPH 3 EXAMPLE
    4 PSYCH 5 CONVOLVER 6 FEEDBACK 7 TEXCON 8 EDGER 9 MIXER 10 SURF1 11 CUBE 12 CAMERA 13 SIDEGUN 14 BULL 15 TUNNEL
    16 ENEMY_SHAPE 17 BULLGLOW 18 SURF1_DRAW 19 FLOWER 20 SCORE 21 TITLE 22 PARTICLEY 23 SLITSCAN 24 BR 26 BOINGY
    27 STAR 30 REPLICATION 31 OBDRAW 32 PRIMITIVE 33 RENDER 34 SPLINES. The game's own parts are layer types.
  - chunk.chunk: u32 count (89), then {name offset, data offset, packed, unpacked} x count; each entry zlib.
  - .ox: the same big-endian format as the dashboard's modules.ox (64-byte name, then size, 0x50, an entry count:
    dashboard 101, Revolution 115 (14.1 MB: it carries D3D9 shader bytecode the dashboard's doesn't)), then up to 16
    layer chains of type bytes (ff = end of chain, fe = end). Dashboard's chains: FEEDBACK>CAMERA>TUNNEL,
    CUBE>BOINGY, PARTICLEY, GRAPH...; Revolution's: FEEDBACK / MIXER only. Per-preset loader 0x42ce20 (version at
    +0x98: <= 3 old 0x8c-byte layer records, >= 5 16 chains).
  - Container (parser 0x4844a0): 0x50-byte header {name[0x40], total size, data offset (0x50), item count}, all
    big-endian; ONE record at 0x50 (its version = BE dword at +0x98; Revolution's: 5, name "default" at +0x9e;
    the dashboard's: 0). The game's scene loader 0x419a00(slots, index) (from the first-frame set-up 0x43b8a0)
    reads the record from G+4 (the context's copy of the .ox).
  - Test (helper neon_ox = <path>: the call at 0x406a6f to LoadModules redirected to another .ox): with the
    dashboard's modules.ox, LoadModules OK and ALL of Neon_Init OK ("YO all Neon engine is UP!", 92 shaders,
    tunnels, InitVLM) - then a crash in the first frame at 0x419c30 (rep movsd of a 0x8c-byte layer record in
    0x419a00's version <= 3 path).
  - Cause: a bug in Revolution - that path's record base (a local, [esp+0x30]) is never assigned, and the compiler
    gives its slot to another variable inside the layer loop. The format itself is the same as the dashboard's:
    its reader sub_92438308 (C:\Lightsynth\neon\generated) = header parser, base = header +0x4c (the first record),
    0x8c-byte records in order - a preset record (chains at +0, bank +0x4c, slot +0x4d), then one record per
    layer, then the next preset. Version 0 sets two fields and joins the <= 3 path (0x419fd4).
  - Fix (helper, with neon_ox only): the record pointer (esi at 0x419bf9) kept in g_old_ox_base and used at the
    two record-address sums 0x419c1d (each preset) and 0x419e1f (each layer). RESULT: Revolution runs on the
    dashboard's modules.ox - title screen at 60 presents/s, frame work 0.5 ms, Neon's tunnel / feedback behind the
    game's logo (its own title is a dark purple swirl). So the 2005 presets run on the 2009 PC engine.
  - Neon PC, the API (2026-12-05; helper dump_image = 7 logs the stack's return addresses at Present / the capture
    Lock): the main loop (in 0x404c40) per frame: ProcessCapturedData 0x402b10 (capture buffer -> the audio
    struct 0x54c5b8) -> SetAudio 0x40aad0(0x54c5b8; null = Neon's no-music fallback: 0.6 everywhere) -> pad apply
    0x40aab0(&pad) (-> 0x442a80) -> SetFrame 0x40ac70(n) (G+0x548) -> RenderFrame 0x40aa00(0) (game logic
    0x40a270, drawing 0x40a520, 0x4282c0) -> Present (device [0x54d390], vtable +0x44, called by the loop itself).
    Presets (as the dashboard's 0x924393F8...): Select 0x41b370(n) (clamped; index G+0x151ffc, slot / bank
    G+0x151d88 / +0x151d8c from the list of bank<<8|slot words at G+0x151d98, count G+0x151f98), SetSlotBank
    0x41b3d0(slot, bank), Prev 0x41b400, Next 0x41b440 (return 1 at the ends), Current 0x41b480.
    Test (dump_image = 8 with neon_ox: Next every 4 s from 10 s): "1 of 100 (slot 0 bank 1)" ... - ALL 100 dashboard
    presets listed, each a different light synth on screen, 60 presents/s, frame work 0.6-0.7 ms. The game's title
    logo / version text still draw over them (the game's own layer).
  - Neon-only frames (stage 1, 2026-12-05): the frame capture (dump_image = 5, F10) on the title with the
    dashboard's presets: Neon draws its layers into 512x512 render-target textures, composites them onto the
    backbuffer, then the game draws its overlay there from ordinary textures (logo 1084x256, badges 256x256,
    LlamaClassic 1024x256, avatars 48x48, the AlphaVille font 928x768) - the logo texture is bound only then, never
    by the title code's own path we tried first. Two changes, with neon_ox: (1) on the backbuffer, a draw whose
    stage-0 texture is not one of the game's render-target textures (or none: fades) is skipped (NeonSkipsDraw;
    the render target is "backbuffer" when its surface has no texture container); (2) the scene function 0x43b8a0's
    title branch (0x43bebd: Neon's slots 0x41bf10, then the front end) has its call 0x43bec6 -> 0x4310c0 replaced
    by xor eax, eax: no menu logic, the game sits on its title. (Stubbing 0x4310c0 itself gave a black screen:
    other states (0x438788, 0x43893b, 0x43aa4f) need it to move on to the title.) RESULT: Neon alone, full screen,
    60 presents/s, 0.6 ms a frame. Several presets look washed out (to check with our own audio, stage 2).
  - Music (stage 2, 2026-12-05): Revolution's analysis is NOT the dashboard's. Its thread-free analysis 0x408ca0
    (main loop 0x4073c7, struct 0x54c5b8) runs 4 band filters (0x408c40, parameters at +0x7c..+0x90) and fills
    +0..+0xc averages, +0x10..+0x1c levels, +0x20..+0x2c level - average, +0x30..+0x38 extremes, +0x40..+0x48 three
    onset detectors (0x408510); +0x39c / +0x3a0 = sample buffers (length +0x3bc) handed to Neon as waveform.
    SetAudio copies 24 floats to G+0x793c + those scalars to G+0x154be8... The engine (0x41a8a0...): no music
    ([G+0x558]) -> sine-table fakes; else 4 beat channels from inputs 9, 16, 17, 18 (table at 0x41a8be) whose
    state is G+0x56c[0..3]; and the presets' history (512 frames x 28 floats at G+0x143d50) takes 20 floats a frame
    from G+0x56c (loop 0x41ac57). With neon_ox that loop reads g_neon_bands: the Lightsynth Neon's analysis
    (2048 Hann FFT of the loopback ring, 20 log bands 50 Hz - 16 kHz, own-peak normalised, 30 dB range, 0.12 s
    fall), run each Present; logged every 5 s as digits ("neon bands 99877666655543421000" with music at 11% rms).
    The washed-out presets look THE SAME with our bands: not the music. Suspects: render-target precision (the
    game's RTs are A8R8G8B8; feedback presets may need the Xbox's wider formats), texture slots (Revolution passes
    llamasoft.jpg / yak1.jpg as textures 0 / 1, the dashboard yak1.jpg / none), or they look like that on the
    dashboard too - compare with C:\Lightsynth\neon's neon.exe on the same presets.
  - Compared (2026-12-05): neon.exe (Tools\test_run.ps1 -Extra "--neon_preset=3 --neon_preset_seconds=4"; its
    log's "bank b slot s" is 1-based, the index n is the same as Revolution's Select(n)) vs Revolution on presets
    3, 5, 7, 9, 11, 13: the dashboard draws dark, detailed, symmetric pictures (tunnels, starbursts,
    kaleidoscopes); Revolution draws them washed to white, blocky, with the wrong content (preset 11: a textured
    picture). NOT precision - Revolution's version <= 3 reader turns the dashboard's layer records into the wrong
    parameters (the same unfinished path that never set its record base). Its per-layer copy goes through the
    table 0x53be30 (per layer type: which 16-bit fields of the old 0x8c-byte record go where). Next: compare one
    preset's loaded layers (Revolution: slot tables at G+0x151fa0, 0x4349c bytes a slot; the dashboard: 0x2254
    bytes a slot, sub_92438308) field by field, or follow the dashboard's own reader sub_92438308 into its
    per-layer parameter copy and check 0x419a00's against it.
  - Found (2026-12-05), two faults:
    1. Layer values are OFFSETS from per-type defaults in the dashboard's file (FEEDBACK -238, MIXER -122...): the
       dashboard adds them when a preset is applied (sub_92437F00: ints + table[type]+832, floats +
       table[type]+1024; table of type pointers 0x92473120). Revolution's version <= 3 path adds ITS defaults at
       load (0x419fb3 ints + table[type]+0x824, 0x41a01c floats + table[type]+0x8e4; table 0x53be30; the stack
       slot [esp+0x30] = 0x824 - (esp+0x6c) makes the int address) - but 0x41a123 adds 0x600 to that slot after
       every layer (the version 5 path's step), so every layer after a chain's first got garbage defaults. Patched
       out (neon_ox). Copying straight (no defaults) draws black.
    2. The two programs' defaults differ for most types (FEEDBACK ints dash 0,240,1,0,255,0 / Rev
       0,240,26,0,255,3; GRAPH, TEXCON, EDGER, POB, FLOWER, SLITSCAN, OBDRAW...). tools/neon_ox_convert.py rewrites
       each value as stored + dash default - Rev default (needs dash_base.bin and the Revolution image dump; for
       the real thing the Lightsynth launcher would convert when it extracts modules.ox from dash.xex).
    Result: real Neon pictures (rings, ribbons, particles, feedback) instead of white - but not yet the
    dashboard's (no kaleidoscope symmetry; preset 11 still shows the yak texture; 3 / 7 still pale).
    Layer type numbers are the same (the dashboard's switch, sub_92444E30, handles 0-2, 4, 6-9, 11, 12, 15, 19,
    22, 23, 26, 27, 30-32; Revolution's extra types are its game layers). Preset record (dashboard reader):
    +0x40 byte -> slot+0x204c, a layer on-mask for chain 0 only - always "all of chain 0", harmless; +0x48 dword
    (1-7) -> slot+4; +0x50 -> slot+8 (the bank, x40). Revolution's old path takes slot+4 from +0x54 (always 0)
    and the eight bytes slot+0x408c.. from +0x4c.. (bank / slot / zeros; Rev v4/v5: record+0x80, per chain).
    Giving slot+4 the dashboard's +0x48 (0x419d22: [esp+0xb4] -> [esp+0xa8]) CRASHED (0x43edaa, a texture
    lookup G+0x306b0+i*4 with a bad index) - slot+4 means something else in Revolution; not mapped yet.
    Next suspects: slot+4 / the per-chain bytes 0x408c (what Revolution's v5 presets hold there), the per-float
    clamps (table+0x924 min / +0x964 max, Revolution's ranges) cutting dashboard values, and the layer a / b
    fields (record +4 / +8 -> layer+4 / +0x9a4).
  - Suspects checked (2026-12-05):
    - slot+4: both programs copy it to the bank's +4 when a preset is applied (dash sub_92437F00 end; Rev
      0x41916c). Revolution compares each chain index with it to keep that chain's mesh output (G+0x151ff4,
      0x418a7e) - it is the chain the GAME's ships are drawn on, not the shown chain. Not the fault; left 0.
      The bytes slot+0x408c..: no runtime reader found (only the loaders and 0x42c9fc / 0x42d46e, editor code?).
    - Clamps (0x41a09b: every float to [table+0x924, table+0x964] unless the max is 46.0): they cut CONTROL f0
      (Revolution's BPM, 10..400; the dashboard has none, its runner hard-codes 140 - sub_92444E30's 140 x 1/60,
      60 / that) and TEXCON f9-f12 (both handlers - dash sub_92444B90, Rev 0x420780 - read ints 0, 1, 7 and
      floats 9-12 the same way: rotate z / x / y by f9 / f10 / f11 radians, scale 200, translate z by f12 -
      Revolution's by f12 x 4; ranges 0..1). Fixed: clamps off on the old path (0x41a0bb jnp -> jmp), and
      neon_ox_convert.py sets CONTROL f0 = 140 and divides TEXCON f12 by 4. Other out-of-range values are rare
      (PARTICLEY f7 / f10, a few STAR, BOINGY, MIXER, POB, FLOWER, REPLICATION).
    - Textures: the stub now hands Neon the dashboard's pair (texture 0 = yak1.jpg, 1 = black; Revolution's
      were llamasoft.jpg, yak1.jpg; the array is 0x54cab8, made at 0x4067e2 / 0x4068f1).
    Result (sheet_tex.png): Neon structures, colours and motion, but still not the dashboard's pictures - no
    kaleidoscope symmetry, preset 11 still shows the yak (now as texture 0, where the dashboard has it too), 3 and 7
    pale. dump_image 8 now also logs which render targets (by creation order) reach the screen: two per preset,
    changing (e.g. preset 3: 11 + 12; 11: 9 + 11).
    - Layer "a" (record +4 -> layer+4): NOT a target - in both runners it picks the music-history group the
      layer follows (0-3; 4 = none; forced to 4 while the ships are on: dash [G+1196], Rev [G+0x554]). Revolution
      0x420dd0..0x420ee6 copies history G+0x31100 (512 frames x 0x90 bytes, frame - layer b x tempo) for groups
      0-3 into a per-layer block G+0x31034.
  - State dumps (2026-12-05): C:\Lightsynth\neon's neon.exe --neon_dump_state (test-only, uncommitted there;
    logs\state_<n>.txt: bank state+0x1D4D4, chains from +8, layer type/a/on/ints +832/floats +1024) and the
    helper's dump_image 8 (neon_state_<n>.txt in the game folder: bank [G+0x155650], 16 chains, layer
    +0x824/+0x8e4/+0x9b8), 2 s into each preset; compared with scratchpad statediff.py. Result: chains, layer
    types, counts, a, on flags and every unmodulated value MATCH (bar the known CONTROL f0 = BPM and TEXCON f12 / 4,
    by design). Every difference is in layers with a = 0-3: the dashboard writes its music modulation INTO the
    layer's values - the same numbers in every preset at that moment (CAMERA f4 63.75, f6 -pi; PSYCH f3 140.25,
    f4 / f5 1.1, f10 400; TUNNEL i13 140, i2 6553600; MIXER i1 140; BOINGY f11 140.25...), the a = 4 layers keep
    their base values - while Revolution keeps the base values in the layer (CAMERA f4 165 / 200) and moves others
    on its own (FEEDBACK f4 1.96, -6.28; PSYCH f3 75..255). So: the remaining fault is the modulation path - how
    the history groups drive parameters (Revolution: a separate block G+0x31034 fed from ITS 4-band history
    G+0x31100, not our 20 bands, which only feed G+0x143d50) - not the presets' data.
    (Preset 0's Revolution dump came from before the dashboard file's preset was applied - ignore it.)
  - Music routing (2026-12-05): each layer type's table holds its routing - groups of entries (kind, count, 16
    source words: low byte = music channel 1-36 (0 none, 255 n/a, >= 37 Revolution's own non-music sources such
    as 0x2e / 0x2f), bits 8-9 an operation, bits 12+ a scale; first parameter: 0-15 ints, 16-31 floats).
    Dashboard: table +104, groups of 60 from +108 (entries of 56 from +8: kind -4, count +0, words +4, first +36
    16-bit BE); Revolution: +0x90, groups of 0xa0 from +0x94 (entries of 0x8c from +0x64: kind -0x48, words +4,
    first byte +0x24) - the runners read them the same way (dash sub_92444E30 from 0x924451F4; Rev 0x420ee6).
    The contents differ for most types (scratchpad routes.py): Revolution's 2009 defaults route little or nothing
    (MIXER: dash 8, 0x2a, 2 -> Rev none; CAMERA: dash channels 2, 8, 11 -> Rev 0x12f / 0x12e / 0x32e), its own
    presets presumably bringing their routing. neon_ox_convert.py now writes <out>.routes (the dashboard's kind
    2 / 4 / 9 entries) and the helper puts them into Revolution's tables before LoadModules
    (ApplyDashboardRoutes: 75 source words changed). Visually no clear change (sheet_route.png); the state dumps
    can't show it either - the dashboard writes modulated values into the layer (constant across presets at
    that moment: CAMERA f4 63.75, f6 -pi...), Revolution keeps them elsewhere. Kept, unverified.
  - DECIDED (2026-12-05): option 2 - Neon PC shows Revolution's OWN scenes (its modules3.ox, 113 entries),
    built for this engine; the dashboard's 100 presets stay with the Lightsynth Collection's neon.exe. The
    dashboard-file work (neon_ox, neon_ox_convert.py, the routes) is kept as investigation only.
    neon = 1 (grrev_helper.txt): Neon mode on the game's own .ox - the title call skipped and the overlay
    filter (only Neon's render targets reach the screen); the game's own music analysis (the 20-band patch and
    the dashboard-file patches only with neon_ox). First look (scratchpad own_sheet.png, scenes 1-31, dump_image 8
    stepping every 4 s): all draw properly - dark, moody ribbons, tunnels, particle glows, plasma; scene 0 black
    at the start; scene 30 includes the game's GRIDRUNNER logo (drawn inside Neon's targets, so the filter keeps
    it). Not yet seen: scenes 32-112 (some are surely the game's level backgrounds).
    (Old next step for the dashboard file: the modulation path - the dashboard's history groups (what fills them from the 20 bands, and which
    parameter each group channel drives, per type) against Revolution's G+0x31100 / G+0x31034 and its handlers.)
    Stage 3 controls (2026-12-05): NeonPadControls in HookGetState (pad 0, neon mode) - RB or the d-pad's right:
    Next 0x41b440, LB or left: Prev 0x41b400, wrapping round with Select 0x41b370; those inputs are hidden from the
    game, the sticks pass. Tested: scene switching works; B and Start paused the game - now hidden too in
    neon mode (B = our esc_button 1, Start 7; on every pad). The sticks "didn't appear to do anything" (the
    dashboard's Neon is a virtual space: turn around, field of view).
    The game's soundtrack silenced in neon mode (the scenes then follow what the PC plays). XACT category volumes
    (engine [0x565934]: GetCategory 17 / SetVolume 19 on "Music", then "Global") did NOT silence it - tested
    twice: 0x4134c0 plays it straight from the wave bank [0x564bb0] (Play, vtable 5) as IXACT3Wave [0x56593c], volume
    from the float [0x56592c], under the critical section 0x5657b8. Now: that float 0 and the wave's SetVolume
    (vtable 6) 0, every second from 5 s, under the same lock. ([0x565938] is the IXAudio2 handed to XACT - calling
    GetCategory there crashed the game.)
    Music and Revolution's own scenes (2026-12-05: at first the music had no effect, the scenes moved
    independently). Our 20 bands now feed the band history in neon mode too (the 0x41ac57 patch; the log shows ours
    and the game's own G+0x56c bands every 5 s - both follow the PC's music). Pulse test (dump_image = 11: all bands
    1 / 0 every 250 ms, scenes 5 and 10, every live layer logged 4 times a second; tools in the scratchpad):
    - the band history G+0x143d50 (rows of 28 floats, 0x2e43 * 0x70) fills; 0x41a8a0 writes it (and the oscillators
      G+0x7940 from the sine table G+0x8618) - it runs on the title (mode G+0x30dec is 0 there).
    - band getters 0x410b60.. 0x410c40 (-> 0x410ae0: one band at a delay) are inputs of each layer's mod program
      0x41b5f0 (from the runner 0x420e56; a table of input functions - bands, oscillators, pad values - picked by the
      program bytes around layer+0xd1f). Its outputs: layer+0xae0, 8 rows x 4 lanes = sources 48-55 (layer + 0x7e0 +
      16 * source + 4 * group), copies at +0xa60 (sources 40-47). Row 4 (source 52) follows the music exactly in
      every layer (0.7 / -0.5); nothing else does.
    - the music block G+0x30df0 -> ring G+0x310f0 -> sources 1-36 (read at G+0x3102c) stays 0: 0x41b5f0 writes it
      only under a pad-play condition (G+0x1522f0 + 16 * group).
    - the scenes' live routing (scene 5 and 10): TEXCON f9 / f11 <- sources 2 and 5 (music) but on layers of group
      4, which the runner skips for sources < 37; everything else <- 40-42 (oscillator copies) and 46 / 47. No route
      reads source 52. So Revolution's scenes are backdrops driven by oscillators and play, not music visualisers.
    - ([[G+0x790f0] + 8] + 0x9a8, the mod programs' "switch" at 0x41b63b, is a pointer: forcing it to 1 broke the
      game.)
    Music wiring (option 1, 2026-12-05): the helper drives layer parameters itself (NeonMusicDrive:
    each frame it walks the running bank, keeps each layer's settings from its scene's start - again on every scene
    change - and writes base * (1 + amount * level) to the parameters in g_neon_tweaks). Not through the engine's
    routing: most layers are group 4 (music sources skipped) and the music row (source 52) lands on the wrong lane
    for them. Levels (NeonLevels): bass bands 0-3, mid 4-11, treble 12-19 of our 20; the drive is the onset (level
    minus its ~1 s average, x3, 0-1; instant attack, ~0.15 s fall) - the bands themselves sit high (each is scaled to
    its own recent peak). Which parameters show (dump_image = 12, scene 10, one at full strength for 3 s; scratchpad
    tweak_sheet.png): TEXCON f4 / f5 / f6 = red / green / blue gain of the chain's final picture (f4 x1.8 floods it
    red, f6 violet-blue); TEXCON f12, f9, f0, f1 and CAMERA f4 showed nothing. First wiring: bass -> TEXCON f4, mid ->
    f5, treble -> f6. Tested: works well, a little strong at 0.9 -> now the setting
    neon_music (%, default 60, 0-200; now in neonrev.txt). Later maybe motion (MIXER, CAMERA in scenes that show it,
    BULL / ENEMY_SHAPE sizes).
    Sticks (2026-12-05). First try: a 2D transform of the finished picture (the composite draw's vs_3_0 takes the
    picture coordinate from c4 / c5 - kept as investigation, dump_image 13 / 14) - it only moved a grid of
    the same effect, not around inside it. The scenes have no 3D camera (a captured frame: only full-screen
    quads; their chains are ENEMY_SHAPE / MIXER / TEXCON). Their depth is MIXER feedback: 0x41e5a0 (VLM_MIXER) draws
    the previous frame back twice, each copy with a per-frame zoom (1 + f0, 1 + f1 / 1 + f5, 1 + f6), turn (f4 / f9,
    radians, about z) and drift (f2, f3 / f7, f8, divided by the zoom). So NeonSteerMixer adds the sticks to those, on
    every MIXER layer, once a frame (after the music tweaks): right stick up / down = fly in / out (f0 f1 f5 f6),
    right stick x = turn (f4 f9), left stick = drift (f2 f3 f7 f8); eased; what it added last frame comes off first
    while the value is still ours (routes rewrite some, e.g. f9 turning on its own in scene 5), so letting go gives
    the scene its own motion back. Strength neon_steer (%, default 100 = 0.024 / 0.07 rad / 0.016 per frame).
    Checked with dump_image 10 (log "steer:" + scratchpad fly3_sheet.png at 800 %): values held, the feedback
    streaks, spirals and stretches.
    Starting it (as it was in Gridrunner; now start_neonrev.bat swaps our DLL in and the old one back - see
    CLAUDE.md): tools/neon_rev.bat (2026-12-05) - copies build/grrev/d3d9.dll into the game folder, adds "neon = 1"
    to grrev_helper.txt, starts steam://rungameid/27810, waits for GridRunnerRev_PC.exe to close, removes the line
    again (GRREV_DIR = another game folder). Why: the collection's launcher installs ITS helper (the play folder's
    grrev/d3d9.dll) on every Revolution start - an older one ignores neon, and a permanent "neon = 1" would make the
    launcher's Revolution start as Neon PC.
    Revolution's Neon pad play, as far as mapped (dump_image = 10: scene 5, sticks set in 5 s phases from 15 s, a
    log every second): the main loop builds a pad record and calls 0x40aab0 -> 0x442a80 when [0x54d3c8] == 0 and
    G+0x152144 == 0 - both 0 in neon mode, so it runs. It writes per pad (4): button bits G+0x152118, stick values
    G+0x152034.. 0x152094 (16-byte rows), and pad 0's sticks also into G+0x1535bc.. (LX, LY, RX, RY - confirmed
    1 / -1 with the sticks held; read only by getters 0x40d750 / 0x40d760, no direct callers). 0x41bb40 (from the
    bank runner 0x41bf10 every frame) turns button bits into timers (G+0x1522f0.., 0x152470.., 0x1524f0..) and
    copies the music block G+0x30df0 (144 floats, 0 at the title) into the history ring G+0x310f0 + 0x240 * (frame
    & 511). Layer sources 37+ are read from layer + 0x7e0 + 16 * source + 4 * group: there they are running
    oscillators (40-43: sin / cos values), 37 holds NaNs - no stick-driven value identified. Revolution's CAMERA
    defaults route sources 0x2e / 0x2f. Next idea: drive the CAMERA layer (type 12: f0 / f6 angles, f4 distance
    165, f5 10024) from the sticks ourselves, as the dashboard's pad play did.
    Remaining: stage 4 our Back menu / settings; then the Lightsynth launcher starts it.
  - Stage 4, the settings menu (2026-12-06, in the Lightsynth Collection): the collection's menu (lsmenu.cpp = Neon's
    copy of src/menu.cpp) drawn over Neon's frame in HookPresent (MenuFrame): nr_pixfont makes coloured triangles
    (XYZRHW + DIFFUSE), drawn through the REAL SetRenderTarget / SetTexture / BeginScene / DrawPrimitiveUP / EndScene
    (our hooks would filter or count them) on back buffer 0, the game's state kept in a D3DSBT_ALL state block and
    its render target / depth surface put back; nothing of ours lives across a Reset. Back (pad 0, button 6, already
    hidden from the game) or Esc opens it; while open the game's pad reads come back at rest (axes 0, POVs centred,
    no buttons; g_raw_axes 0 so the steering stops), the DirectInput keyboard (state and buffered data) and key
    messages are emptied; Esc never reaches the game. Settings in neonrev.txt (nr_settings, written with the defaults
    when missing); after each change LoadSettings applies them at once - neon_music now updates the TEXCON tweaks'
    amounts every frame. New: show_scene (a toast "Scene N of M", 1-based, on each change), auto_change = timer
    (auto_seconds of music - any band > 0.05 - not while the menu is open; random or next; Select 0x41b370), Quit
    (WM_CLOSE, TerminateProcess after 3 s). Accent lime (190, 255, 70). Test: menu_at = S (opens, every section).
    run_test.ps1 now DPI-aware (with display scaling its shots were the screen's top-left quarter) at 1280x720.
    Tested with the pad: works.
  - Design (2026-12-05: a mod that doesn't interfere with a live product): Neon PC runs IN the player's own Revolution (Steam starts it; our d3d9.dll takes
    the frame over after Neon_Init) - never a separate exe loading the decrypted image (that would be DRM removal).
