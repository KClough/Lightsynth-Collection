// music_kml.h - our own KML programs for the music (2026-11-23: the more advanced Trip features,
// looking like the VLM): SillyScope lasers, starfields and colour flow, written in Trip-A-Tron's own
// language after the manual and Jeff's demo 2 (DEMO2.KML: tools\kml.py dis), driven by the music through global
// variables that tripatron.cpp writes every frame:
//   GB bass, GD mids, GE treble, GF fullness, GL loudness (0..100), GK the beat's kick (its strength x 100 on a
//   beat, falling back over ~0.3 s), GJ beats so far, GI 1 while a strike draws its line;
//   GM, GN the scene's shape (the lasers' sweeps), GW a symmetry (bits), GV the plot stages (FXENABLE bits);
//   GX the conductor's heartbeat, GY / GZ a channel and a program for the conductor to start.
// (GA and GS are the demos' own: not used here.) The cursor (CX / CY) is the light our gestures move (motion.h),
// so whatever follows the cursor follows the music's gestures too.
// Channels: 2 a laser, 3 a starfield, 4 colour flow, 5 the second laser, 6 the lasers' symmetry, 7 the plot
// stages, 8 the conductor.
#pragma once

namespace trip {

constexpr const char* kMusicKml = R"KML(
#boot
PARALLEL 8, @conductor

#conductor
SET 0, GZ
LOOP
  IFNOT_EQUAL 0, GZ
    PARALLEL GY, GZ
    SET 0, GZ
  ENDIF
  ADD 1, GX
  AND 4095, GX
  WAIT 1
FOREVER

#nop
WAIT 1

#scope_off
SCOPE 0, 0
WAIT 1

#laser2_off
SCOPE -1, 0
WAIT 1

#stars_off
STARFIELD 0
WAIT 8

; a symmetry for the lasers: they take the pre-symmetry (the manual: change it with the traces off)
#laser_sym
SSTATE A, B
SCOPE 0, 0
WAIT 1
SYM 0, GW
SCOPE A, B

; the plot routine's stages (bit 0 pre-sym, 1 remap, 2 cube, 3 shear, 4 resize, 5 post-sym), screen cleared;
; all three cube faces (none chosen draws nothing at all)
#plot_fx
CUBE 1, 1, 1
FXENABLE GV
CLS

; ---- starfields ----
#stars_reset
STARFIELD 0
WAIT 8
STARFIELD -1
SET 1, SCLOW
SET 15, SCHIGH
SET 0, SCMODE
SET 6, SCRATE
SET 0, SVX
SET 0, SVY
SET 0, SVZ
SET 1, INRATE
SET 0, INX
SET 0, INY
SET 0, INZ
SET 0, ANG_VELOCITY
SET 0, ABS_ANGLE
SET 5000, ZCLIP
SET -1024, PROJECT_DEPTH
SET 0, TRAIL
SET 0, ROZ
SET 0, AN1
SET 0, AN2
RETURN

; a warp through stars: faster with the bass and on every beat, spinning with the mids, about the light
#stars_warp
ROUTINE @stars_reset
SET 4000, ZCLIP
SET 3999, INZ
SET -1, INX
SET -1, INY
SET 1, INRATE
SET 4, TRAIL
STARFIELD 1
LOOP
  SET GB, A
  ADD GK, A
  ADD 30, A
  SET A, SVZ
  SET GD, B
  SUBTRACT 40, B
  DIVIDE 12, B
  SET B, ANG_VELOCITY
  SET CX, ROX
  SET CY, ROY
  WAIT 1
FOREVER

; stars born on a ring round the light (Jeff's #7), the ring as wide as the bass, rushing in on the beats
#stars_vortex
ROUTINE @stars_reset
SET 1, INRATE
SET 5000, INZ
SET 120, SVZ
SET 6, TRAIL
STARFIELD 1
SET 0, C
LOOP
  SET GB, R
  ADD 40, R
  MULTIPLY 3, R
  SINE C, R, X
  COSINE C, R, Y
  ADD CX, X
  ADD CY, Y
  SET X, INX
  SET Y, INY
  SET GD, A
  DIVIDE 12, A
  SET A, ANG_VELOCITY
  SET CX, ROX
  SET CY, ROY
  SET GK, V
  ADD 80, V
  SET V, SVZ
  ADD 16, C
  AND 255, C
  WAIT 1
FOREVER

; a ring of stars launched far away on every beat (wider for a harder beat), flying out at you: beat rings; a
; thin field of stars between them (at 120 bpm a ring alone crossed in ~16 frames and the screen went empty)
#stars_rings
ROUTINE @stars_reset
SET 4, INRATE
SET -1, INX
SET -1, INY
SET 4000, ZCLIP
SET 3900, INZ
SET 3, TRAIL
STARFIELD 1
SET GJ, L
LOOP
  SET GB, V
  ADD GK, V
  DIVIDE 2, V
  ADD 25, V
  SET V, SVZ
  SET CX, ROX
  SET CY, ROY
  SET GD, B
  SUBTRACT 40, B
  DIVIDE 15, B
  SET B, ANG_VELOCITY
  IFNOT_EQUAL L, GJ
    SET GJ, L
    SET GK, R
    ADD 60, R
    MULTIPLY 5, R
    SET 0, K
    LOOP
      SINE K, R, X
      COSINE K, R, Y
      ADD 160, X
      ADD 100, Y
      SET X, INX
      SET Y, INY
      ISTAR
      ADD 8, K
    UEQUAL 256, K
    SET -1, INX
    SET -1, INY
  ENDIF
  WAIT 1
FOREVER

; a horizon (Jeff's #1): the light tilts it and sets its height, the bass drives it
#stars_horizon
ROUTINE @stars_reset
SET 1, INRATE
SET 7, TRAIL
SET -1, INX
SET 2000, INZ
STARFIELD 1
LOOP
  SET CX, A
  SUBTRACT 160, A
  DIVIDE 3, A
  AND 255, A
  SET A, ABS_ANGLE
  SET CY, L
  ADD CY, L
  SET L, INY
  SET GB, V
  ADD GK, V
  ADD 20, V
  SET V, SVZ
  WAIT 1
FOREVER

; ---- lasers (the SillyScope) ----
; a Lissajous figure in laser lines: sweeps GM : GN, as big as the bass and the beat, turning with the mids,
; drawn about the light
#laser_lissa
SCOPE 0, -1
WAIT 1
LASER 1, 1
XWAVE 1, 1
YWAVE 1, 1
XSWEEP 1, -1, GM, 0, 0
YSWEEP 1, -1, GN, 0, 0
YPHASE 1, -1, 0, 0, 0
SCTRAIL 1, -1, 3, 0, 0
COLOUR 1, 1, 0, 16, 7
SCOPE 1, -1
SET 0, P
LOOP
  SET GB, A
  ADD GK, A
  DIVIDE 2, A
  ADD 30, A
  SET GF, F
  DIVIDE 4, F
  ADD F, A
  XAMPLITUDE 1, -1, A, 0, 0
  SET A, B
  MULTIPLY 3, B
  DIVIDE 4, B
  YAMPLITUDE 1, -1, B, 0, 0
  SET GD, S
  DIVIDE 12, S
  ADD 1, S
  ADD S, P
  AND 255, P
  XPHASE 1, -1, P, 0, 0
  SET CX, X
  SUBTRACT 160, X
  DIVIDE 2, X
  XCENTRE 1, -1, X, 0, 0
  SET CY, Y
  SUBTRACT 100, Y
  DIVIDE 2, Y
  YCENTRE 1, -1, Y, 0, 0
  WAIT 1
FOREVER

; a polygon or star in laser lines (equal sweeps GM, the y wave a quarter turn on: a circle drawn in GM steps),
; spinning with the mids, breathing with the bass, jolting bigger on the beats
#laser_poly
SCOPE 0, -1
WAIT 1
LASER 1, 1
XWAVE 1, 1
YWAVE 1, 1
XSWEEP 1, -1, GM, 0, 0
YSWEEP 1, -1, GM, 0, 0
SCTRAIL 1, -1, 2, 0, 0
COLOUR 1, 1, 0, 8, 7
SCOPE 1, -1
SET 0, P
LOOP
  SET GB, A
  ADD GK, A
  DIVIDE 2, A
  ADD 40, A
  XAMPLITUDE 1, -1, A, 0, 0
  SET A, B
  MULTIPLY 3, B
  DIVIDE 4, B
  YAMPLITUDE 1, -1, B, 0, 0
  SET GD, S
  DIVIDE 15, S
  ADD 1, S
  ADD S, P
  AND 255, P
  XPHASE 1, -1, P, 0, 0
  SET P, Q
  ADD 64, Q
  AND 255, Q
  YPHASE 1, -1, Q, 0, 0
  SET CX, X
  SUBTRACT 160, X
  DIVIDE 3, X
  XCENTRE 1, -1, X, 0, 0
  SET CY, Y
  SUBTRACT 100, Y
  DIVIDE 3, Y
  YCENTRE 1, -1, Y, 0, 0
  WAIT 1
FOREVER

; the second trace in dots (Jeff's #45 shape): wide with the treble, tall with the bass, mirrored across the
; screen from the light
#laser_bloom
SCOPE -1, 0
WAIT 1
LASER 2, 0
XWAVE 2, 1
YWAVE 2, 1
XSWEEP 2, -1, 3, 0, 0
YSWEEP 2, -1, 6, 0, 0
XPHASE 2, 1, 0, 1, 28
YPHASE 2, 1, 0, 2, 128
SCTRAIL 2, -1, 1, 0, 0
COLOUR 2, 1, 0, 33, 7
SCOPE -1, 1
LOOP
  SET GE, A
  ADD GK, A
  ADD 40, A
  XAMPLITUDE 2, -1, A, 0, 0
  SET GB, B
  ADD 30, B
  YAMPLITUDE 2, -1, B, 0, 0
  SET 160, X
  SUBTRACT CX, X
  DIVIDE 2, X
  XCENTRE 2, -1, X, 0, 0
  SET 100, Y
  SUBTRACT CY, Y
  DIVIDE 2, Y
  YCENTRE 2, -1, Y, 0, 0
  WAIT 1
FOREVER

; ---- colour flow: the palette turning (a step every 20 frames in quiet music .. every 3 in full), three steps
; on every beat ----
#colour_flow
SET GJ, L
SET 0, T
LOOP
  SET GF, U
  DIVIDE 4, U
  ADD 5, U
  ADD U, T
  IFGREATER_THAN 99, T   ; (true when T > 99: the manual's order)
    SUBTRACT 100, T
    ROTATE_PALETTE 1, 15, 1
  ENDIF
  IFNOT_EQUAL L, GJ
    SET GJ, L
    ROTATE_PALETTE 1, 15, 3
  ENDIF
  WAIT 1
FOREVER
;
; ======== the composer's programs (2026-12-11: tripatron.cpp Compose) ========
; More globals, set by the composer: GP / GQ the laser's X / Y system waves (1-8), GR 1 lines / 0 dots, GT its trail,
; GO the Y phase's offset, GU the size (0..100), GH the spin (phase steps a frame, signed), GC the colour's speed.
; GM / GN are morphed by the composer every frame for laser_any; for qix they are fixed for the section.

; any laser: waves GP x GQ, sweeps GM : GN (morphing), phase offset GO, spinning by GH, as big as GU + the bass and
; the beat, about the light
#laser_any
SCOPE 0, -1
WAIT 1
LASER 1, GR
XWAVE 1, GP
YWAVE 1, GQ
SCTRAIL 1, -1, GT, 0, 0
COLOUR 1, 1, 0, GC, 7
SCOPE 1, -1
SET 0, P
LOOP
  XSWEEP 1, -1, GM, 0, 0
  YSWEEP 1, -1, GN, 0, 0
  SET GB, A
  ADD GK, A
  DIVIDE 2, A
  ADD GU, A
  XAMPLITUDE 1, -1, A, 0, 0
  SET A, B
  MULTIPLY 3, B
  DIVIDE 4, B
  YAMPLITUDE 1, -1, B, 0, 0
  ADD GH, P
  AND 255, P
  XPHASE 1, -1, P, 0, 0
  SET P, Q
  ADD GO, Q
  AND 255, Q
  YPHASE 1, -1, Q, 0, 0
  SET CX, X
  SUBTRACT 160, X
  DIVIDE 2, X
  XCENTRE 1, -1, X, 0, 0
  SET CY, Y
  SUBTRACT 100, Y
  DIVIDE 2, Y
  YCENTRE 1, -1, Y, 0, 0
  WAIT 1
FOREVER

; the second trace as the first one's echo: the same waves, the figure turned on its side (sweeps swapped), in dots,
; spinning the other way, mirrored across the screen from the light, wide with the treble
#laser_echo
SCOPE -1, 0
WAIT 1
LASER 2, 0
XWAVE 2, GQ
YWAVE 2, GP
SCTRAIL 2, -1, 1, 0, 0
COLOUR 2, 1, 128, GC, 7
SCOPE -1, 1
SET 128, P
LOOP
  XSWEEP 2, -1, GN, 0, 0
  YSWEEP 2, -1, GM, 0, 0
  SET GE, A
  ADD GK, A
  DIVIDE 2, A
  ADD GU, A
  ADD 15, A
  XAMPLITUDE 2, -1, A, 0, 0
  MULTIPLY 3, A
  DIVIDE 4, A
  YAMPLITUDE 2, -1, A, 0, 0
  SUBTRACT GH, P
  AND 255, P
  XPHASE 2, -1, P, 0, 0
  SET P, Q
  ADD GO, Q
  AND 255, Q
  YPHASE 2, -1, Q, 0, 0
  SET 160, X
  SUBTRACT CX, X
  DIVIDE 2, X
  XCENTRE 2, -1, X, 0, 0
  SET 100, Y
  SUBTRACT CY, Y
  DIVIDE 2, Y
  YCENTRE 2, -1, Y, 0, 0
  WAIT 1
FOREVER

; ---- line art: ALINE (Line-A lines straight into the screen, no symmetry of Trip's), each line taken out again
; a few steps later, mirrored four ways by hand ----
; mystify: a line between two points on Lissajous paths (speeds GM and GN, fixed for the section), as wide as GU;
; drawn each step in the colour of the moment, erased 8 steps later (the steps' times kept: exact); the beat
; hurries it on
#qix
SET GU, R
ADD 40, R
SET R, S
MULTIPLY 3, S
DIVIDE 5, S
SET 0, T
SET 0, D
SET 0, E
SET 0, F
SET 0, H
SET 0, I
SET 0, J
SET 0, L
SET 0, M
LOOP
  SET M, U
  SET 0, C
  ROUTINE @qix_draw
  SET L, M
  SET J, L
  SET I, J
  SET H, I
  SET F, H
  SET E, F
  SET D, E
  SET T, D
  SET T, U
  SET T, C
  DIVIDE 2, C
  AND 14, C
  ADD 1, C
  ROUTINE @qix_draw
  SET GK, V
  DIVIDE 30, V
  ADD 1, V
  ADD V, T
  AND 4095, T
  WAIT 1
FOREVER

; (qix's line at time U in colour C, four ways)
#qix_draw
SET U, A
MULTIPLY GM, A
AND 255, A
SINE A, R, W
ADD 64, A
SET U, B
MULTIPLY GN, B
AND 255, B
COSINE B, S, Z
SET U, A
MULTIPLY GN, A
ADD 90, A
AND 255, A
SINE A, R, X
SET U, B
MULTIPLY GM, B
ADD 40, B
AND 255, B
COSINE B, S, Y
SET W, N
ADD 160, N
SET Z, O
ADD 100, O
SET X, P
ADD 160, P
SET Y, Q
ADD 100, Q
ALINE N, O, P, Q, C
SET 160, N
SUBTRACT W, N
SET 160, P
SUBTRACT X, P
ALINE N, O, P, Q, C
SET 100, O
SUBTRACT Z, O
SET 100, Q
SUBTRACT Y, Q
ALINE N, O, P, Q, C
SET W, N
ADD 160, N
SET X, P
ADD 160, P
ALINE N, O, P, Q, C
RETURN

; a radar fan from the light, mirrored four ways about the middle: a line swept round (3 + 2 GH a step, the beat
; jolting it on), each taken out again 8 steps later. Every 8th step it moves to where the light is now (all its
; lines taken out first), so it travels with the light's gestures. As long as GU + 20.
#fan
SET GU, R
ADD 20, R
SET 0, K
SET 0, D
SET 0, E
SET 0, F
SET 0, H
SET 0, I
SET 0, J
SET 0, L
SET 0, M
SET 0, S
SET CX, W
SET CY, Z
LOOP
  ADD 1, S
  IFGREATER_THAN 7, S
    SET 0, S
    SET 0, C
    SET D, U
    ROUTINE @fan_draw
    SET E, U
    ROUTINE @fan_draw
    SET F, U
    ROUTINE @fan_draw
    SET H, U
    ROUTINE @fan_draw
    SET I, U
    ROUTINE @fan_draw
    SET J, U
    ROUTINE @fan_draw
    SET L, U
    ROUTINE @fan_draw
    SET M, U
    ROUTINE @fan_draw
    SET CX, W
    SET CY, Z
    SET K, D
    SET K, E
    SET K, F
    SET K, H
    SET K, I
    SET K, J
    SET K, L
    SET K, M
  ENDIF
  SET M, U
  SET 0, C
  ROUTINE @fan_draw
  SET L, M
  SET J, L
  SET I, J
  SET H, I
  SET F, H
  SET E, F
  SET D, E
  SET K, D
  SET K, U
  SET K, C
  DIVIDE 4, C
  AND 14, C
  ADD 1, C
  ROUTINE @fan_draw
  SET GK, V
  DIVIDE 8, V
  ADD GH, V
  ADD GH, V
  ADD 3, V
  ADD V, K
  AND 255, K
  WAIT 1
FOREVER

; (the fan's line at angle U from (W, Z) in colour C, four ways about the middle)
#fan_draw
SINE U, R, X
COSINE U, R, Y
SET W, A
SET Z, B
SET X, P
ADD W, P
SET Y, Q
ADD Z, Q
ALINE A, B, P, Q, C
SET 320, A
SUBTRACT W, A
SET A, P
SUBTRACT X, P
ALINE A, B, P, Q, C
SET 200, B
SUBTRACT Z, B
SET B, Q
SUBTRACT Y, Q
ALINE A, B, P, Q, C
SET W, A
SET X, P
ADD W, P
ALINE A, B, P, Q, C
RETURN

; ---- more starfields ----
; a thin field drifting past slowly, turning with GH (calm music: the patterns may paint over it)
#stars_drift
ROUTINE @stars_reset
SET 1, INRATE
SET -1, INX
SET -1, INY
SET 3000, INZ
SET 10, TRAIL
STARFIELD 1
LOOP
  SET GB, V
  DIVIDE 4, V
  ADD 8, V
  SET V, SVZ
  SET GH, B
  DIVIDE 2, B
  SET B, ANG_VELOCITY
  SET CX, ROX
  SET CY, ROY
  WAIT 1
FOREVER

; a burst of stars from the light on every beat (more for a harder one), none between: the light pulses out into
; space
#stars_burst
ROUTINE @stars_reset
SET 0, INRATE
SET 4000, ZCLIP
SET 3800, INZ
SET 3, TRAIL
STARFIELD 1
SET GJ, L
LOOP
  SET GB, V
  ADD GK, V
  DIVIDE 2, V
  ADD 30, V
  SET V, SVZ
  SET CX, ROX
  SET CY, ROY
  SET GH, B
  DIVIDE 3, B
  SET B, ANG_VELOCITY
  IFNOT_EQUAL L, GJ
    SET GJ, L
    SET GK, N
    DIVIDE 6, N
    ADD 6, N
    LOOP
      RND 48, X
      SUBTRACT 24, X
      ADD CX, X
      RND 36, Y
      SUBTRACT 18, Y
      ADD CY, Y
      SET X, INX
      SET Y, INY
      ISTAR
      SUBTRACT 1, N
    UEQUAL 0, N
    SET -1, INX
    SET -1, INY
  ENDIF
  WAIT 1
FOREVER

; just a clear screen (line art left behind)
#clear
CLS
WAIT 1
)KML";

}  // namespace trip
