# Native Neon - working notes

Goal and survey: CLAUDE.md (Ideas: Native Neon). Step 1 = Neon's drawing on our own renderer (no Xenos emulation,
no rexgpu-xenos.dll), the CPU side still the recompiled code. Step 2 = the CPU side ported.

Notation: S = Neon's state block (pointer at 0x924A840C; lis -28085 / lwz -31732). Offsets "lis 6 / ori n" =
S + 0x60000 + n; "addis 7 / addi -n" = S + 0x70000 - n. D = the D3D device (S+0x6B16C). Floats from the image's
constant pool are at lis -28160 (0x92000000 + ...).

## The GX layer (0x92448EC0-0x9244C2A0; 0x9244C2A0 itself is the pad mapper, not GX)

GX state in S: vertex buffer S+0x6B160 (0x15540 bytes = 2730 vertices of 32 bytes), vertex count S+0x6B384, colour /
texcoord counters S+0x6B388 / +0x6B38C, in-Begin flag S+0x6B390, GX primitive S+0x6B3B8, D3D primitive S+0x6B37C,
vertices per primitive S+0x6B3AC, batch limit S+0x6B3A8, point size S+0x6B3A4, line width S+0x6B3B0, line state
S+0x6B3B4 (+ two endpoints at S+0x6B43C / +0x6B45C), current colour S+0x6B448, vertex declaration S+0x6B148,
vertex shader S+0x6B150, texture per stage S+0x6B780 + 4 stage, projection S+0x6BA20, position matrices
S+0x6B7A0 + 64 i (i < 10), current matrix index S+0x6BA60, texture matrices -> VS c4-c5 (S+0x6B4C0), c6-c7
(S+0x6B4E0), render target S+0x6B164 (+ 0x6B168 / 0x6B174..), "clear pending" S+0x6B3BC.

Vertex (32 bytes, what DrawVerticesUP gets): position xyz (0-11), colour u32 (12, ARGB rotated from GX's RGBA),
texcoord 0 s t (16, 20), texcoord 1 s t (24, 28).

Entry points (call sites from the rest of Neon in brackets):
- Begin / vertices / end:
  - 92449BC8 GX_Begin(prim, vtxfmt, count) [35]: prim 0 / 1 / 2 = points / lines / line strip (drawn as quads:
    D3D prim 6), others map to D3D primitive types; sets the batch limit (2729 or a multiple of the vertices per
    primitive). 9244A080 GX_End [31] = 92449A10(0).
  - 92449A10 Flush(keep_going): SetVertexDeclaration(S+0x6B148) 920C8750, SetVertexShader(S+0x6B150) 920C82A8,
    92449808 (vertex constants c0-c7: projection x position matrix, transposed, + the two texture-matrix pairs ->
    920C7B18 SetVertexShaderConstantF(0, 8)), then 924253B0 DrawVerticesUP(D, prim, count, S+0x6B160, stride 32).
    A full buffer flushes mid-primitive and re-primes strips / fans (D3D prims 3 / 5 / 6 copy their last vertices).
  - 9244A088 GX_Position3f32(x, y, z) [6 + via others]: points -> a 4-vertex quad of size S+0x6B3A4 with texcoords
    0 / 1; lines -> 92449698 makes a thick quad between the two ends (width S+0x6B3B0); else 92449E38.
  - 92449E38 the vertex store (position into the buffer, count, flush when full).
  - 9244A750 GX_Color1u32 [6], 9244A808 colour + position [7], 9244A830 GX_TexCoord2f32, 9244A940 GX_TexCoord2u16
    (x a constant) [12], 9244A9B8 colour + two texcoords (u16) + position [103], 9244AB90 the same with floats [15],
    9244A748 = 9244A088 [6].
- Textures:
  - 92449290 / 924492C0 / 924492F0 GX_LoadTexObj(id 1-38) to stage 0 / 1 / 2 [28 / 21 / 1]: ids 1-30 = GX texture
    objects at S+8 (0x1C each: {texture, wrap s, wrap t, filter, 1, 1, 100}), 31-38 = the region textures of bank 0
    (table S+0x1D4DC: 924490C0 / 92449160 / 924491F8 (bank, index); a missing one falls back to object 17 = yak1.jpg,
    or 1). 92448FA8 / 92449050 / 92448F30 (object) -> stage 0 / 1 / 2. All end in 9244AE98 (remember per stage) +
    920B65F0 SetTexture(D, stage, texture). 92449020(stage) sets a stage again. 92448EC0(texture, stage) direct.
  - 9244AD98 GX_InitTexObj(obj, w, h, ..., fmt 7, wrap s, wrap t, filter) [11]: 920B6128 CreateTexture(w, h, 1, 1,
    0, D3DFMT_LIN_A8R8G8B8 0x18280186, 0, 3). 9244AF78 wraps existing textures into objects (AddRef 920BC728 /
    Release 920BCCA8).
- Shaders: 92449320 creates the 27 pixel shaders (table 0x924730B0 -> 920C8548 CreatePixelShader; kept at
  0x924A8410). 92449388 SetPixelShader(n) [33]: 920C7F38, then pixel constants c0-c4 (920C7C60): two from
  S+0x6AC00 / +0x6AC04 and, when S+0x65938 is set, colours cycling with time (S+1188, sine 9243FEE0), else all 1.
- Render targets: 9244B2D0 CreateRenderTarget(w, h, out) (920B6248, 8888 linear), 9244B310(surface) /
  9244B390 (the main one, S+0x6B164) SetRenderTarget(D, 0, surface) 920B9578, 9244B330(texture) Resolve 920C1878,
  9244AD40 Clear(r, g, b, a) 920BA450 [2], 9244AD20 marks a clear pending.
- Render states (through D's setter table: bctrl on D + offset): 9244B080 GX_SetBlendMode(type, ...) [1]: +156
  blend enable, +168 / +172 source / destination factor (9244B000: GX -> D3D blend factors); 9244B188
  GX_SetZMode(enable, func, update) [1]: +136 / +140; 9244B260 GX_SetCullMode [1]: +152 (0 none, 1 -> 2, 2 -> 6).
  9243A018 (frame start): +148, +404, +280, samplers 0-2 +500 / +504 (filters) and +484 / +488 (address u / v).
  The survey saw only blend ONE + ONE, one depth / cull state.
- Line / point size: 9244B138 GX_SetLineWidth(u8) -> S+0x6B3A4 (x a constant), 9244B170 point size -> S+0x6B3B0.
- Matrices (GX_Load*): 9244BCC8 projection [5], 9244BC48 position matrix i [13], 9244BCA8 current index [1],
  9244AF20 texture matrix slot (S + (6868 + slot) x 64) [9], 9244BD18 texture matrix -> c4-c5 / c6-c7 [10].
- Matrix maths (no state; MTX library): 9244B698 look-at core, 9244C0E8 LookAt(eye, up, target) [4], 9244B780
  concat [37], 9244B8B8 copy [1], 9244B8F8 transpose, 9244B980 identity [6], 9244B9B8 frustum / ortho from l r t b n
  f [5], 9244BAD0 vector x matrix [55], 9244BB70 translate [15], 9244BBE8 scale [8], 9244BE38 / 9244BF08 rotations
  (920FD690 sincos), 9244C050 axis-angle [2], 9244C1B8 rotate about 'x' / 'y' / 'z' [27] (920FE2E0 / 920FE3B0).
- Set-up: 9244B3B8 GX_Init(w, h, ..., point size, flag) [1]: GX state, the vertex buffer (920AADF8), the render
  target. 924495E8 the error recorder. 92449660 copies a 20-word block.

## D3D below Neon: what a shim must provide

Called from Neon's block (GX + set-up): 920B3DC8 / 920B3E88 (Init / shutdown), 920B4BA8 + 920B6100
(texture lock / unlock: the texture particle system writes texels), 920B6128 CreateTexture, 920B6248
CreateRenderTarget, 920B65F0 SetTexture, 920B9578 SetRenderTarget, 920BA450 Clear, 920BC728 AddRef, 920BCCA8
Release, 920C1878 Resolve, 920C7B18 / 920C7C60 vertex / pixel shader constants, 920C7DC8 / 920C7E80 / 920C83F0
releases, 920C7F38 SetPixelShader, 920C82A8 SetVertexShader, 920C8330 CreateVertexDeclaration, 920C8548
CreatePixelShader, 920C8658 CreateVertexShader, 920C8750 SetVertexDeclaration, 924253B0 DrawVerticesUP; the
setter-table slots above. Neon's 92439620 creates the 2 vertex shaders + 2 declarations + 1 pixel shader. Plus
the driver's own (neon_driver.cpp): InitD3D, Present, the back buffer, surface desc. Textures are linear 8888
(no tiling), so their texels can be read straight from guest memory.

## Step 1 plan

1. A D3D shim: REX_HOOK_RAW each function above (and fill the device's setter table with guest addresses whose
   dispatch slots point at our handlers). Each call becomes a command for our renderer; texture / render-target
   handles are small ids written where D3D would have put its objects.
2. The renderer: SDL GPU (as vlm2.exe: D3D12, vkd3d under Proton). One pipeline per (pixel shader, blend, cull,
   target), additive by default; 512x512 targets, resolve = the target becomes a texture; 24 pixel + 2 vertex
   shaders in HLSL (src/shaders/neon_*.hlsl), keyed by Neon's shader index.
3. The app: the SDK's GPU plugin off (RuntimeConfig gpu_plugin empty, no Xenos). Then the window, presenting and
   ImGui of ReXApp go too, so neon.exe becomes an SDL program like vlm2.exe: src/menu.cpp's menu (instead of
   lsmenu + ImGui), file drop, keys, the Lightshow's options. XInput (0x920A7F90 / 98) from SDL's pad.
4. Check: frame sheets of all 100 presets, ours beside the recompiled-and-emulated neon.exe (not bit-exact).

## Step 1 status (2026-12-10; nothing of the old neon.exe changed yet)
Target neon_native (neon\CMakeLists.txt; out\build\win-amd64-release\neon_native.exe, built with the normal
neon\build.bat): an SDL program (the collection's SDL 3.4.16 from ..\build\third_party\SDL\SDL3-static.lib - run
..\build.bat first; the SDK's own SDL has no 2D renderer) + the SDK's runtime without a GPU plugin
(RuntimeConfig.input_factory = a tool-mode input system: the dashboard's start-up polls input).
- src/nd3d.*: the D3D shim (every call in the table above + the setter table) -> per-frame commands (nd3d::Frame).
  Neon's own textures are format 0x18280186 = tiled (bit 8): untiled on upload (TiledOffset, as Tools\untile.py);
  ours (yak1.jpg, 0x18280086) linear.
- src/nrender.*: plays a Frame on SDL's GPU device (pipelines per blend, samplers per address / filter, one
  command buffer per layer - copied out and sampled again inside one command buffer the layers came out wrong).
- src/native_driver.cpp: Neon's main loop on its guest thread (as neon_driver.cpp), pads from the window thread,
  frames handed over one at a time (native.h). src/neon_native.cpp: window, 60 a second pacing, picture 16:9.
  src/native_ui.*: the collection's menu (..\src\menu.cpp, pixfont, controls, settings - same files), readout (F1),
  music drop / O picker, restart (exit 75) on a render-resolution change. Menu wired but NOT tested yet.
- Shaders: src/shaders/neon_vs.vert.hlsl, neon_ps.frag.hlsl (one switch over Neon's 26 pixel shaders, written from
  what each computes; checked against logs\survey\shaders\*.ucode.frag).
- Tests: --neon_shot=F:file.bmp[,...] (the window after Neon's frame F; quits after the last), --neon_dump_frame=N
  (every command into the log + each resolve as logs\resolve_<n>_<id>.bmp + the layers / textures at the end as
  logs\layer_<id>.bmp), --neon_menu_frame=N (NEON_MENU_ALL=1).
- Result: all 100 presets draw; 0, 38, 63, 76, 79 look like the emulated build. Hues cycle over time, so shots
  from the two builds at different moments differ in colour by themselves.

## The layers' alpha (solved 2026-12-11)
The layers carry real alpha: written and blended as the colour (ONE + ONE), cleared to the Clear colour's alpha
(nrender RealAlpha; NEON_ALPHA=0 = the old alpha-1 way, tests only). Pixel shaders 3, 4, 11-17 weigh by a layer's
alpha (12-17: dot(tex1, 1) x col.z), e.g. preset 2's rings: layer 45 is black with alpha 0 at its centre, so ps 17
leaves the floor there as it is. What had looked like "alpha must be 1" (preset 2's sky black, 33 near black) was
the last step: the window drew the backbuffer texture alpha-blended, and the backbuffer's alpha is Neon's own
(0 in the sky). The picture is now drawn opaque (SDL_BLENDMODE_NONE). Emulated layer dumps agree (alpha ~ the
drawn brightness, 0 where nothing was drawn).
- Same-frame tests: --neon_fixed_step (both builds: time = frame / 60 for the fake audio and preset timing, so
  frame F is the same moment), --neon_shot=F:file in the emulated build too (the presenter's guest output after
  frame F, the guest thread held 400 ms). Tools\same_frame.ps1 -Presets .. -Frames .. [-Alpha] [-NoEmu] -Out <dir>,
  Tools\same_sweep.ps1 (all presets, one run per build, 4 s each, a shot 200 frames in), Tools\same_sheet.py
  <dir> <png>. The emulated layers: --neon_dump_frame=F --resolution_scale=1 --readback_resolve=full
  --d3d12_readback_resolve=true -> layer_1E95F000..1EF5F000.bin, Tools\untile.py (second row = alpha).
- First result (presets 2, 33, 46, 98): 2 and 33 as the emulated build, 46 / 98 close - the rest below.
- All 100 presets (Tools\same_sweep.ps1 -> logs\sweep_same2\sheet*.png, 2026-12-11): every one as the emulated
  build (mean |difference| per preset 11-29 levels, median 14 - the same as presets that look identical: fine
  detail; the busiest, 16 / 91, highest). Found on the way:
  - Shots were a frame apart: native's --neon_shot saved after the frame counter had moved on (preset 42's green
    flash at "200" was the emulated build's 199). Now named by the Neon frame shown.
  - Near-plane clipping: SDL GPU's rasterizer clamps depth by default (enable_depth_clip false); the 360 clips. The
    parts of Neon's long 3D strips between the camera and the near plane crossed whole layers (presets 0, 28, 65,
    88: 88's mean difference 70 -> 15).
  - SetTexture(null) leaves the stage's last texture (the 360's D3D writes no fetch constant for it): preset 9 draws
    its first layer with null on stage 0 and gets the yak picture; 96 too.
  - The emulated build's own bug (the shipped neon.exe): LoadYakTexture wrote yak1.jpg 4 KB before where the GPU
    reads it (the 0xE0000000 range is physical + 0x1000 in Xenia), so the yak came out wrapped with black,
    transparent bars - presets 11 and 29's black rectangles; its yak draw count was always 0. Fixed.
- Tools: same_layers.ps1 -Preset N -Frame F (both builds' layers of one frame side by side, colour + alpha;
  same_layers.py, untile_lib.py), NEON_DUMP_PHYS=<hex addr>:<hex size> (emulated --neon_dump_frame: any guest
  memory raw). same_frame / same_sweep run both builds at --resolution_scale=1 (pixel differences comparable).
- The menu (2026-12-11, logs\menu): drawn right (all sections, folded, PICTURE, "Return to launcher" with
  --neon_from_launcher), Neon plays on beside it. Driven by real keys (Tools\send_keys.ps1 -Process neon_native):
  Esc and Tab (Back; only with live pads - --neon_pad=0 reads no pads, as the emulated build) open it; the readout
  turned on is saved and shown, arrows in the menu don't reach Neon; Render resolution -> exit 75 and the new
  process at the chosen scale; the Quit item ends it (exit 0). Not tried: the music pickers, Listen to the PC.
- The Lightshow (2026-12-11, logs\show; the launcher's neon_exe set to neon_native.exe for the test): the
  launcher's Neon arguments all work as they are (--window_width / height, --resolution_scale, --neon_pad=0,
  --neon_audio + volume, --neon_showcase_pos, --neon_preset, --neon_show_pad - its help text has the phrase the
  launcher looks for). --show-only=neon,vlm: Neon off-screen at 0.3 s, captured from 2.3 s, on air twice, its
  picture whole; no late frames but the screenshots' own, never took the front. --show-play=8:lx=1: "show pad:
  the viewer moves the sticks", the scene rolls. Native needs no cloaking / frame-30 move (made hidden at its place,
  as the SDL synths).
- The trimmed build (2026-12-11): build_trimmed.bat -> out\build\trimmed\neon_native.exe (7.2 MB; imports
  rexruntime.dll + the VC runtime and Windows only - no rexgpu-xenos.dll). Tools\trim.py re-run: the kept set
  unchanged (1914 functions; nd3d's hooks are all in the traces' set already), neon_core.xex the same (sha256
  48415beb...), so installed cores stay valid. Native now links trim_trace.cpp (the safety net, --neon_trace_calls)
  and makes game\neon_core.xex from a dash.xex it finds (FindGameData, as main.cpp). All 100 presets
  (same_sweep -Bin out\build\trimmed -Kind trim): every picture pixel-identical to the full native build.
  Found: at quit the guest thread returned from main() into the C runtime's exit - a left-out function, the error
  box at every quit; the main() hook now never returns (waits for TerminateProcess). Quit from the menu and at
  --neon_exit_after: exit 0, nothing left out reached.
- Shipped (2026-12-11): package_portable.ps1 puts out\build\trimmed\neon_native.exe in as neon.exe, without
  rexgpu-xenos.dll (and glslang's licence: only that DLL had it); README (Tab / Esc = the menu, F1 the readout, no
  --neon_gpu_backend, Direct3D 12 only), the notices, the collection README's Neon lines. The settings file is the
  same (userdata\neon_settings.txt; the emulated build's gpu key is ignored). Placed for the Lightshow, nothing
  is drawn over the picture (a user's readout = 1 showed in the show). Checked from an unpacked copy outside the
  repo with only Windows on PATH: greyed panel, --drop of dash.xex -> NEON IS READY (core sha256 48415beb...),
  neon.exe at 3x 60 fps, exit 0, a Lightshow with VLM-2. -Public: scan passes (source-path warnings only).

## Step 2: off the SDK's runtime

Stage 1 (2026-12-11): neon_lite.exe - native Neon on our own runtime, no rexruntime.dll (imports only Windows and
the Visual C++ runtime; 5.0 MB). The recompiled code stays; what changes is what runs it.
- What Neon reaches without the dashboard's start-up (Tools\reach.py): roots = Neon's block, every recompiled name
  native's sources use, and the indirect-call targets after Neon's own main starts (--neon_trace_calls files carry a
  "# main" mark now; native's two traces, live / zeroed pads, all 100 presets, are in Tools\reach\: 6 targets);
  hooked functions are not descended into. 330 functions (222 Neon's, 108 the C runtime / maths / float formatting).
- The start-up (xstart) set up only the C runtime: Tools\startup_diff.py compares the image at Neon's main
  (NEON_DUMP_IMAGE=<file>) with dash_base.bin - 1439 bytes in 58 places, every one the C runtime's (heap handle,
  per-thread data and its TLS function pointers, locks, import patches); the one outside reference is the float
  control word at 0x92473970, which the start-up leaves alone. So our runtime starts Neon's thread straight at the
  main() hook and hooks the C runtime's services: GetProcessHeap 920AC290, RtlAllocateHeap 920AADF8, RtlFreeHeap
  920AB670 (our heap: first fit at 0x40000000, zeroed, coalesced) and _getptd 920AD750 (one per-thread block made as
  the C runtime makes it: rand's seed 1, the multibyte info pointer). Kernel functions left: KeBugCheck,
  RtlRaiseException (stop with a message), RtlInitAnsiString, XamEnumerate - error paths only.
- src\lite_runtime.cpp: one 4 GB reservation (image at 0x92000000 from neon_core.xex's runs, the dispatch table
  after it, heap 0x40000000, r13's block 0x6FFF0000, a 4 MB stack at 0x70000000), the thread in the SDK's float mode
  (MXCSR 1F80, logged by both builds: "host MXCSR"), our cvars and log (same line format, --log_file or
  logs\neon.log, flushed each line). src\lite\rex\ shadows the SDK's cvar / logging / hook headers; lite_rt.h is
  what the generated header calls. Tools\lite.py writes generated\lite\ (git-ignored): the reached functions'
  code, their dispatch mappings + the hooked ones, and the codegen's neon_pch.h with the runtime swapped
  (includes, indirect-call fallback = stop with the address, time base, global lock, MMIO = stop). Every kept
  function must be in generated\trimmed (neon_core.xex's code); neon_lite loads neon_core.xex. CMake: neon_lite +
  neon_lite_recomp (compiled as neon_recomp: same options, x86-64-v3, -ffp-contract=off) in the trimmed build.
- Checked: all 100 presets (same_sweep -Bin out\build\trimmed -Kind lite -Exe neon_lite.exe) pixel-identical to
  the SDK-based native build; live pads + keys (presets through the banks, A / B / X / Y ramps, both sticks, LB and
  RB layer editing, Start), the menu, Quit (exit 0); the Lightshow (off-screen, captured, the show pad's sticks).
- To redo after a codegen or trim: Tools\trim.py, then Tools\lite.py, then build_trimmed.bat. A function Neon
  calls through a pointer that the traces never saw stops it with its address: add it to a trace in Tools\reach\.

- Shipped (2026-12-11): package_portable.ps1 puts neon_lite.exe in as neon.exe (+ lite.py in its build steps);
  Neon's folder = neon.exe 5.0 MB + msvcp140 / vcruntime140; the notices list only what neon.exe links (ReXGlue's
  headers + simde, fmt, SDL 3.4.16, miniaudio, stb_image). Checked from an unpacked copy outside the repo, only
  Windows on PATH: greyed panel, dash.xex drop (core 48415beb...), neon.exe at 3x 60 fps, exit 0, a Lightshow with
  VLM-2; -Public scan passes (zip 42.5 -> 38 MB).
Next, if wanted: the port proper - the recompiled functions replaced by C++ one by one, each checked
against the recompiled one on the same state (both can run side by side on this runtime).
