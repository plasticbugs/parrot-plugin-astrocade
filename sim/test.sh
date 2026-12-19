#!/bin/sh
# sim/test.sh [NAME...] -- the simulator, checked headless: the kit's
# examples and the template's plugin, each built with sim/run.sh and run
# with --headless and a script of inputs, as test/run.sh runs them on the
# models alone. No window opens and nothing plays.
#
# For each: the log must say what test/run.sh's does; the picture must be a
# 256x192 screenshot; and where test/run.sh has run first (its pictures in
# $TMPDIR/parrotcart-test, or PARROTCART_TEST_OUT), the simulator's picture and log must be the
# same as its. Beyond that, what only the simulator does: the Sound
# example's scale, in tune in the WAV; the SD card as a folder, the save
# landing in it as a file; a file opened with --open.
#
#   sim/test.sh                 everything
#   sim/test.sh sound sd-card   just those
#   sim/test.sh --plugin        the plugin's own (its part below)
#
# The names: hello screen sound usb-gamepad usb-keyboard-mouse usb-midi-out
# sd-card open-file frames samples two-controllers psram lua vdp usb
# midi-timed font timers leave vendor. Pictures and logs: build-sim/test/.
set -e
# (on Windows, in Git Bash or MSYS2: C:/... paths throughout, and the shell
# told not to turn the card's "/NOTES/..." into a path on this computer)
kit=$(cd "$(dirname "$0")/.." && { pwd -W 2>/dev/null || pwd; })
export MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL='*'
out=$kit/build-sim/test
host=${PARROTCART_TEST_OUT:-${TMPDIR:-/tmp}/parrotcart-test}
mkdir -p "$out"
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy  # (the simulator insists, headless, anyway)
py=
for p in python3 python; do "$p" -c 'import sys' >/dev/null 2>&1 && { py=$p; break; }; done
[ -n "$py" ] || { echo "sim/test.sh: needs Python 3"; exit 2; }
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) windows=1 ;; *) windows=0 ;; esac
status=0
# the tests, as test/run.sh finds them: each name given to wanted as a
# command; --plugin, the ones in the plugin's part
test_names() {
    grep -v '^[[:space:]]*#' | grep -oE '(^|[;&|{!]|then|do|if)[[:space:]]*wanted[[:space:]]+["'"'"']?[A-Za-z0-9_-]+' |
        sed 's/.*wanted[[:space:]][[:space:]]*["'"'"']*//' | sort -u
}
names=$(test_names < "$0")
plugin_names=$(sed -n '/^# ---- the plugin in src\//,/^# ---- the examples ----/p' "$0" | test_names)
asked=
for want in "$@"; do
    if [ "$want" = --plugin ]; then
        [ -n "$plugin_names" ] || { echo "sim/test.sh: --plugin, but the plugin's part has no tests" >&2; exit 2; }
        asked="$asked $plugin_names"; continue
    fi
    printf '%s\n' "$names" | grep -qx -- "$want" || {
        echo "sim/test.sh: no test called \"$want\". The tests:" $names >&2
        exit 2
    }
    asked="$asked $want"
done
ONLY=$(echo $asked)
wanted() { [ -z "$ONLY" ] && return 0; case " $ONLY " in *" $1 "*) return 0 ;; esac; return 1; }
fail() { echo "  FAIL: $*"; status=1; }
compared=0

# run NAME DIR [simulator options] -- the plugin in DIR, headless; o= its
# output, $out/NAME. A run clears that folder only if a run made it (it holds
# .sim-test, or run.txt from an older sim/test.sh), so a card folder with the
# test's name is left alone and the test fails.
run() {
    name=$1; dir=$2; shift 2
    o=$out/$name
    echo "$name"
    skip=
    if [ -e "$o" ] && [ ! -f "$o/.sim-test" ] && [ ! -f "$o/run.txt" ] && [ -n "$(ls -A "$o" 2>/dev/null)" ]; then
        fail "$o isn't a test's output, so it stays: give the test or that folder another name"
        skip=1; return 0
    fi
    rm -rf "$o"; mkdir -p "$o"; : > "$o/.sim-test"
    [ -d "$dir" ] || { echo "  (not here: $dir)"; skip=1; return 0; }
    if "$kit/sim/run.sh" "$dir" --headless --out "$o" "$@" >"$o/run.txt" 2>&1; then :; else
        fail "the simulator stopped with an error:"; sed 's/^/    /' "$o/run.txt" | tail -15
    fi
    # (warnings fail the check, as in test/run.sh; not MSVC's, about code written for GCC)
    if grep -q 'compiler warnings' "$o/run.txt"; then
        if [ $windows = 1 ]; then grep 'compiler warnings' "$o/run.txt"; else fail "$(grep 'compiler warnings' "$o/run.txt")"; fi
    fi
    grep '^  [0-9]* ms' "$o/run.txt" || true
    [ -f "$o/screen.png" ] && { "$py" -I "$kit/tools/png256.py" check "$o/screen.png" >/dev/null || fail "screen.png isn't a 256x192 screenshot"; }
    same_as "$name"
}

# midi_log FILE LINE... -- what --midi-log wrote: these lines, no others
midi_log() {
    [ -z "$skip" ] || return 0
    f=$1; shift
    printf '%s\n' "$@" > "$f.want"
    cmp -s "$f" "$f.want" || { fail "$f isn't what the plugin should have sent:"; diff "$f.want" "$f" | head -8 | sed 's/^/    /'; }
}

# same_as NAME [picture] -- the last run's picture and log against test/run.sh's
# NAME, if it has run (the picture only: a card folder isn't macOS's image, so
# its sector reads, and the log's times, differ)
same_as() {
    [ -z "$skip" ] && [ -f "$host/$1/screen.png" ] || return 0
    compared=$((compared + 1))
    if "$py" -I "$kit/tools/png256.py" same "$o/screen.png" "$host/$1/screen.png" >"$o/same.txt" 2>&1; then
        echo "  test/host: the same picture"
    else fail "the picture isn't test/host's $1: $(cat "$o/same.txt")"; fi
    if [ "$2" != picture ] && [ -f "$host/$1/log.txt" ] && ! cmp -s "$o/log.txt" "$host/$1/log.txt"; then
        fail "the log isn't test/host's $1:"; diff "$host/$1/log.txt" "$o/log.txt" | head -8 | sed 's/^/    /'
    fi
}

# expect PATTERN... -- in the last run's log (grep -E); one that starts
# with ! must not be in it
expect() {
    [ -z "$skip" ] || return 0
    for want in "$@"; do
        case $want in
        !*) ! grep -Eq -- "${want#!}" "$o/log.txt" || fail "$o/log.txt has: ${want#!}" ;;
        *) grep -Eq -- "$want" "$o/log.txt" || fail "nothing in $o/log.txt matches: $want" ;;
        esac
    done
}

# save_check FILE MAGIC RUNS -- a save file a plugin wrote in a card folder:
# 512 bytes, starting with MAGIC, a run count at byte 8 (as test/run.sh's
# card_check reads it on a card image)
save_check() {
    got=$("$py" -I -c 'import struct,sys; d=open(sys.argv[1],"rb").read(); print(len(d), d[:len(sys.argv[2])].decode(), struct.unpack_from("<I", d, 8)[0])' "$1" "$2" 2>&1) || true
    if [ "$got" = "512 $2 $3" ]; then echo "  the folder: $(basename "$1") is 512 bytes, run $3"
    else fail "$1: $got (wanted run $3)"; fi
}

# a card, as a folder: test/run.sh's tree
tree() {
    rm -rf "$1"
    mkdir -p "$1/NOTES" "$1/PLUGINS"
    printf 'Hello from the card.\nThis is the first file.\n' > "$1/A first file.txt"
    i=1; : > "$1/NOTES/Long story.txt"
    while [ $i -le 60 ]; do echo "Line $i of a story long enough to scroll, and to wrap around the screen's 30 columns." >> "$1/NOTES/Long story.txt"; i=$((i + 1)); done
}

# ---- the plugin in src/ (tools/new-plugin.py rewrites this part) ----
# Each run fails on any rule the models see (test/host/host.c). With expect,
# add what your plugin's log must show, as grep -E patterns:
# its note ('note "Saved"'), PSG bytes ('psg 9F'), MIDI ('midi 90 3C'). A
# pattern that starts with ! must not show ('!psg.* F0').
# The Astrocade's BIOS: ASTRO_BIOS (test/run.sh says), or the runs that
# need it are skipped.
astro_bios=
if [ -n "${ASTRO_BIOS:-}" ] && [ -f "$ASTRO_BIOS" ]; then
    astro_bios=$out/astro.bin
    case $ASTRO_BIOS in *.zip) unzip -p "$ASTRO_BIOS" astro.bin > "$astro_bios" ;; *) cp "$ASTRO_BIOS" "$astro_bios" ;; esac
fi
# (a card folder's reads take other times than test/run.sh's card image,
# so the runs have their own names and match test/run.sh's in picture only)
if wanted astro-nobios; then
    tree "$out/card-nobios"
    run astrosim-nobios "$kit/src" --card "$out/card-nobios" --ms 2500 --script "2000:snap=nobios"
    expect 'note "Astrocade: NO BIOS' 'back to the menu'
    same_as astro-nobios picture
fi
if wanted astro; then
    if [ -z "$astro_bios" ]; then echo "astrosim"; echo "  (skipped: ASTRO_BIOS names no BIOS)"; else
        tree "$out/card-astro"
        mkdir -p "$out/card-astro/BIOS"
        cp "$astro_bios" "$out/card-astro/BIOS/astro.bin"
        run astrosim "$kit/src" --card "$out/card-astro" --need /BIOS/astro.bin --ms 9000 --script "1500:snap=menu
            2000:key=1 2150:key= 3400:key=9 3550:key= 4000:key=9 4150:key= 4600:key=# 4750:key=
            6000:joy=right 6600:joy=right+fire 6700:joy= 7000:joy2=left+fire 7200:joy2= 7400:joy=fire2+left 7800:joy=
            8500:snap=gunfight"
        expect 'note "Astrocade: built-in games' 'psg 8' 'back to the menu'
        same_as astro picture
    fi
fi
# ---- the examples ----
# (left out with examples/: tools/new-plugin.py --examples keeps them)

[ $compared = 0 ] && echo "(no test/host pictures to compare with: test/run.sh hasn't run here)"
[ $status = 0 ] && echo "all simulator checks passed (pictures: $out/*/screen.png)"
exit $status
