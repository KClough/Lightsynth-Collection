#!/bin/sh
# Stress test for the program's own key taps (2026-11-21: a lost key left Colourspace's trail length at 0):
# Colourspace in its interlace screen mode (busy, slow main loop), the right stick swept up and down, symmetry and
# lightform steps mashed. Prints the "play:" log lines and the trail length at the end (must be 1-64).
# Usage: tools/stress_keys.sh <exe> <out dir>
EXE="$1"; OUT="$2"
mkdir -p "$OUT"
ARGS="--headless --frames=2400 --music=logs/silence.wav --userdata=$OUT/ud --set=music_mode=0 --title=colourspace"
ARGS="$ARGS --pad=200:lock --joy=200:r:2000"
f=300; for i in 1 2 3 4 5 6; do ARGS="$ARGS --pad=$f:look"; f=$((f+3)); done
f=400
while [ $f -lt 2200 ]; do
  ARGS="$ARGS --pad=$f:ry=1 --pad=$((f+7)):sym+ --pad=$((f+9)):shape+ --pad=$((f+20)):ry=-1 --pad=$((f+25)):sym- --pad=$((f+40)):ry=0.3 --pad=$((f+55)):ry=0"
  f=$((f+70))
done
ARGS="$ARGS --ramdump=2390:$OUT/end.bin --shot=2390:$OUT/end.bmp"
"$EXE" $ARGS > "$OUT/log.txt" 2>&1; grep -E "^play:" "$OUT/log.txt" | head -20
python -I -c "
r=open('$OUT/end.bin','rb').read()
print('end: mode=%d trail=%d (1-64) sym=%d lightform=%d' % (r[0x4B08], r[0xF7], r[0xED], r[0xEA]))"
