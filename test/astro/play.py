#!/usr/bin/env python3
"""play.py START FRAMES [SEED] -- an input script for test/astro/compare.sh:
the keys in START, then made-up play to FRAMES: both hand controllers'
sticks and triggers, and their knobs turned, from a seeded random walk.

START is words FRAME:NAME=HEX (a key pressed for 6 frames), as
"100:kp3=10 200:kp1=04 240:kp1=04 400:kp0=20". The names are
astrocde.desc's (p1 p2 knob1 knob2 kp0-kp3)."""
import random
import sys


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    start, frames = sys.argv[1], int(sys.argv[2])
    rnd = random.Random(int(sys.argv[3]) if len(sys.argv) > 3 else 1)
    ev = []
    last = 0
    for w in start.split():
        f, rest = w.split(':')
        name, val = rest.split('=')
        f = int(f)
        ev.append((f, name, int(val, 16)))
        ev.append((f + 6, name, 0))
        last = max(last, f + 6)
    f = last + 60
    knob = [127, 127]
    while f < frames:
        for p in (1, 2):
            stick = rnd.choice([0, 0, 1, 2, 4, 8, 5, 6, 9, 10])
            trig = 0x10 if rnd.random() < 0.4 else 0
            ev.append((f, 'p%d' % p, stick | trig))
            knob[p - 1] = max(0, min(255, knob[p - 1] + rnd.randint(-40, 40)))
            ev.append((f, 'knob%d' % p, knob[p - 1]))
        f += rnd.randint(5, 40)
    ev.sort(key=lambda e: e[0])
    for e in ev:
        print('%d %s %x' % e)


main()
