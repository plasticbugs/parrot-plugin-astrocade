#!/usr/bin/env python3
"""mkcolours.py -- src/colours.h: each of the Astrocade's 256 colours as the
console's (TMS9918A colours 1-15), the four nearest of each in order, with
how far each is.

The Astrocade's colours are MAME 0.288's (astrocade_palette() in
astrocde_v.cpp: 32 hues, 8 brightnesses). The console's are the kit's
(lib/tms9918_rgb.h, the values the simulator and the models draw with).
Distance is CIE76 in Lab (sRGB, D65): how far apart two colours look, so a
dark blue goes to dark blue and not to black, and a grey to black, grey or
white rather than to a colour that has its brightness.

    python3 tools/astro/mkcolours.py > src/colours.h
"""
import math
import re
import os

here = os.path.dirname(os.path.abspath(__file__))
kit = os.path.dirname(os.path.dirname(here))


def astro_rgb(c):
    # astrocade_palette(), in single precision as MAME has it (near enough
    # for a nearest colour: the Mac model checks the exact values)
    color, luma = c >> 3, (c & 7) * 2
    angle = (color / 32.0) * 2.0 * math.pi
    ry = 0.75 * math.sin(angle) if color else 0.0
    by = 1.15 * math.cos(angle) if color else 0.0
    y = luma / 15.0
    r = (ry + y) * 255
    g = ((y - 0.299 * (ry + y) - 0.114 * (by + y)) / 0.587) * 255
    b = (by + y) * 255
    return tuple(max(0, min(255, int(v))) for v in (r, g, b))


def tms_rgb():
    src = open(os.path.join(kit, 'lib', 'tms9918_rgb.h')).read()
    body = src[src.index('tms9918_rgb[16][3]'):]
    nums = [int(n) for n in re.findall(r'\{(\d+),\s*(\d+),\s*(\d+)\}', body) for n in n]
    return [tuple(nums[i * 3:i * 3 + 3]) for i in range(16)]


def lab(rgb):
    def lin(v):
        v /= 255.0
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    r, g, b = (lin(v) for v in rgb)
    x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047
    y = 0.2126 * r + 0.7152 * g + 0.0722 * b
    z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883

    def f(t):
        return t ** (1 / 3) if t > 216 / 24389 else (24389 / 27 * t + 16) / 116
    fx, fy, fz = f(x), f(y), f(z)
    return (116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz))


def main():
    tms = tms_rgb()
    tlab = [lab(tms[i]) for i in range(16)]
    print('// colours.h -- made by tools/astro/mkcolours.py (which says how): each')
    print('// Astrocade colour\'s four nearest console colours (1-15), nearest first,')
    print('// and how far each is (CIE76 in Lab, rounded).')
    print('#pragma once')
    print('#include <stdint.h>')
    print('')
    cands, dists = [], []
    for c in range(256):
        a = lab(astro_rgb(c))
        d = sorted((math.dist(a, tlab[t]), t) for t in range(1, 16))[:4]
        cands.append([t for _, t in d])
        dists.append([min(255, int(round(v))) for v, _ in d])
    print('static const uint8_t astro_tms[256][4] = {')
    for c in range(0, 256, 8):
        print('    ' + ' '.join('{%s},' % ','.join('%2d' % t for t in cands[c + i]) for i in range(8)))
    print('};')
    print('static const uint8_t astro_tms_far[256][4] = {')
    for c in range(0, 256, 8):
        print('    ' + ' '.join('{%s},' % ','.join('%3d' % t for t in dists[c + i]) for i in range(8)))
    print('};')


main()
