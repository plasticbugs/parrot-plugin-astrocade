#!/bin/sh
# test/astro/compare.sh GAME FRAMES [SCRIPT] -- the Astrocade machine
# (src/astro.c) against MAME 0.288's astrocde, frame by frame: the screen
# RAM, the data chip's registers, the Z80's, every I/O write and its time,
# and a picture every 60 frames (tools/mame-compare).
#
#   GAME    a cartridge (.bin), or "none" for the built-in games
#   FRAMES  frames to run
#   SCRIPT  inputs, tools/mame-compare's "frame name hex" lines, with the
#           names in astrocde.desc (p1 p2 knob1 knob2 kp0-kp3)
#
# ASTRO_BIOS names MAME's astrocde.zip (it holds astro.bin, the '3159'
# BIOS); it never goes in the repository. Output in $OUT (default
# $TMPDIR/astro-compare/NAME). MAME runs headless (mame-dump.sh).
set -e
here=$(cd "$(dirname "$0")" && pwd)
kit=$(cd "$here/../.." && pwd)
[ $# -ge 2 ] || { echo "usage: compare.sh GAME|none FRAMES [SCRIPT]" >&2; exit 2; }
game=$1; frames=$2; script=${3:-}
[ -n "${ASTRO_BIOS:-}" ] && [ -f "$ASTRO_BIOS" ] || { echo "compare.sh: ASTRO_BIOS names MAME's astrocde.zip" >&2; exit 2; }
name=$( [ "$game" = none ] && echo bios || basename "$game" .bin | tr -c 'A-Za-z0-9\n' _)
out=${OUT:-${TMPDIR:-/tmp}/astro-compare/$name}
rm -rf "$out"; mkdir -p "$out"
host=$out/astro_host
cc -std=c11 -O2 -g -Wall -Wextra -Wno-missing-field-initializers -DASTRO_HOOKS -I"$kit/src" -I"$kit/lib" \
    -I"$kit/tools/mame-compare" "$kit/src/astro.c" "$here/host.c" -o "$host" -lm
unzip -p "$ASTRO_BIOS" astro.bin > "$out/astro.bin"
media="-media ctrl2 joy"
cart=
if [ "$game" != none ]; then          # (a copy: names with spaces)
    cp "$game" "$out/game.bin"; media="$media -media cart $out/game.bin"; cart="-cart $out/game.bin"
fi
sargs=; [ -z "$script" ] || { cp "$script" "$out/script.txt"; sargs="-script $out/script.txt"; }
# shellcheck disable=SC2086
"$kit/tools/mame-compare/mame-dump.sh" "$here/astrocde.desc" "$out" -roms "$ASTRO_BIOS" $media -frames "$frames" \
    -pixevery 60 $sargs > "$out/mame-dump.txt" 2>&1 || { tail -5 "$out/mame-dump.txt"; exit 1; }
# shellcheck disable=SC2086
"$host" -bios "$out/astro.bin" $cart -frames "$frames" $sargs -dump "$out/model.dump" -pix "$out/model.pix" \
    -pixevery 60 -taps "$out/model.taps"
python3 "$kit/tools/mame-compare/compare.py" "$here/astrocde.desc" "$out/mame.dump" "$out/model.dump" \
    "$out/mame.pix" "$out/model.pix" --taps "$out/mame.taps" "$out/model.taps"
