#!/bin/sh
# Framecheck sweep over all 90 effects, N frames each (default 100); $1 = music file, $2 = frames per effect.
music=${1:-logs/test120.wav}; n=${2:-100}
a=""; for i in $(seq 1 89); do a="$a --cmd=$((i*n)):next"; done
VLM_BLITCHECK=1 build/vlmcheck.exe --engine=emulated --headless --plain-blit=0 --frames=$((90*n)) --music=$music --userdata=logs/ud \
  --set=fx_bank=0 --set=fx_effect=1 --set=auto_fx=0 $a 2>&1 | grep "^framecheck"
