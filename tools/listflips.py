#!/usr/bin/env python3
"""listflips.py [--from SECONDS] LISTS.bin ... -- the new pictures in a frame
plugin's lists: how many in all, and how many in each second.

A plugin with double-buffered names (lib/nescv, the menu's Game Boy mode)
writes a picture's names out of sight, then shows it by writing VDP
register 2, the name table's address, in a list's blank part (command
`3 v $82`). Each write that changes register 2 is a new picture on the
TV: a flip. This counts them in the lists a plugin sent, as the models
(test/host/host.c) and mame_compare.h's mc_list() write them, by the
time each list was sent. Register 2 starts at 6 (names at $1800), as the
frame kernel sets it.

    python3 tools/listflips.py "${TMPDIR:-/tmp}/parrotcart-test/myplugin/lists.bin"
    python3 tools/listflips.py --from 5 out/lists.bin      # leave out the first 5 seconds

It prints the flips, the lists and the seconds, the flips a second over
the run and the fewest and most in a whole second, then each second's
count, ten to a line. --from leaves out the lists sent before that many
seconds (a plugin's menu, a game's loading).

A plugin that writes the names the TV shows in place (lib/arcade's
screen, lib/tms9918's mirror, examples/frames) has no flips, and this
says so.

--self-test checks the tool on made-up lists, and exits.
"""
import os
import struct
import sys
import tempfile

R2_START = 6                    # gbkernel.asm's vdp_regs: names at $1800


def records(data):
    """(ms, flags, list) for each frame list ('F') in a lists.bin, or None
    if data isn't one"""
    out, i = [], 0
    while i + 9 <= len(data):
        kind, ln = data[i], data[i + 3] | data[i + 4] << 8
        if kind not in (0x46, 0x4B) or i + 9 + ln > len(data):
            return None
        if kind == 0x46:
            ms = data[i + 5] | data[i + 6] << 8 | data[i + 7] << 16
            out.append((ms, data[i + 8], data[i + 9:i + 9 + ln]))
        i += 9 + ln
    return out if i == len(data) else None


def r2_writes(b):
    """the values a list writes to register 2, in order (its blank part's
    register commands)"""
    out, i, blank = [], 0, True
    while i < len(b):
        op = b[i]
        if op == 1 and i + 3 < len(b):
            i += 4 + b[i + 3]
        elif op == 2 and i + 1 < len(b):
            i += 2 + b[i + 1]
        elif op == 3 and blank and i + 2 < len(b):
            if b[i + 2] & 7 == 2:
                out.append(b[i + 1])
            i += 3
        elif op == 0 and blank:
            blank = False
            i += 1
        else:
            break
    return out


def flips(recs, start_ms=0):
    """(flip times in ms, lists counted, first ms, last ms) for the lists
    sent from start_ms on. Register 2 follows every list, those before
    start_ms too."""
    r2, times, n, first, last = R2_START, [], 0, None, None
    for ms, _flags, b in recs:
        counted = ms >= start_ms
        if counted:
            n += 1
            first = ms if first is None else first
            last = ms
        for v in r2_writes(b):
            if v != r2 and counted:
                times.append(ms)
            r2 = v
    return times, n, first, last


def report(path, recs, start_ms, out=print):
    times, n, first, last = flips(recs, start_ms)
    if not n:
        out(f"{path}: no frame lists" + (f" from {start_ms / 1000:g} s" if start_ms else ""))
        return
    span = (last - first) / 1000
    if not times:
        out(f"{path}: no flips in {n} lists over {span:.1f} s (register 2 never changes: the names are "
            "written where the TV shows them, or there are no pictures)")
        return
    lo, hi = first // 1000, last // 1000
    per = [0] * (hi - lo + 1)
    for t in times:
        per[t // 1000 - lo] += 1
    # whole seconds: the ones the lists cover from start to end
    whole = [per[s - lo] for s in range(-(-first // 1000), hi)]
    rate = len(times) / span if span > 0 else float("nan")
    w = f"; each whole second {min(whole)} to {max(whole)}" if whole else ""
    what = "flip (new picture)" if len(times) == 1 else "flips (new pictures)"
    out(f"{path}: {len(times)} {what} in {n} lists over {span:.1f} s: {rate:.1f} a second{w}")
    for k in range(0, len(per), 10):
        row = " ".join(f"{c:3d}" for c in per[k:k + 10])
        out(f"  from {lo + k:4d} s: {row}")


def list_bytes(r2=None, flip_in_second_part=False, psg=0, vram=0):
    """a frame list: a register 2 write (or none), sound bytes and a VRAM run"""
    b = bytearray()
    if r2 is not None and not flip_in_second_part:
        b += bytes([3, r2, 0x82])
    if vram:
        b += bytes([1, 0x00, 0x58, vram]) + bytes(vram)
    b += bytes([0])
    if psg:
        b += bytes([2, psg]) + bytes(psg)
    if r2 is not None and flip_in_second_part:
        b += bytes([3, r2, 0x82])   # (not a command after the blank: the list ends there)
    b += bytes([0])
    return bytes(b)


def record(kind, ms, b, flags=0):
    return struct.pack("<BBBH", ord(kind), 0, 0, len(b)) + bytes([ms & 255, ms >> 8 & 255, ms >> 16 & 255, flags]) + b


def self_test():
    fails = []

    def check(ok, what):
        if not ok:
            fails.append(what)

    # 3.5 s of lists, one each 16.683 ms from 250 ms: a flip each third list
    # in seconds 1 and 2, none in the first second but a write of 6 (no change)
    # each list; a screen kernel record between, which isn't counted
    data = bytearray()
    r2, nflips, t = 6, 0, 250.0
    want = {0: 0, 1: 0, 2: 0, 3: 0}
    k = 0
    while t < 3750:
        ms = int(t)
        if ms < 1000:
            b = list_bytes(6, psg=3)
        elif k % 3 == 0:
            r2 ^= 1
            b = list_bytes(r2, vram=4)
            want[ms // 1000] += 1
            nflips += 1
        else:
            b = list_bytes(None, psg=5, vram=2)
        data += record("F", ms, b, 1 if k % 2 else 0)
        if k == 10:
            data += record("K", ms, bytes([0x80, 1, 2]))
        k += 1
        t += 16.683
    recs = records(bytes(data))
    check(recs is not None and len(recs) == k, f"records: {None if recs is None else len(recs)}, not {k}")
    times, n, first, last = flips(recs)
    check(len(times) == nflips and n == k, f"flips {len(times)} in {n} lists, not {nflips} in {k}")
    lines = []
    report("x", recs, 0, out=lines.append)
    per = [int(v) for v in lines[1].split(":", 1)[1].split()]
    check(per == [want[0], want[1], want[2], want[3]], f"each second: {per}, not {list(want.values())}")
    check(f"each whole second {min(want[1], want[2])} to {max(want[1], want[2])}" in lines[0],
          f"whole seconds 1 and 2 only: {lines[0]}")
    # --from 2: register 2 still follows the lists before
    times2, n2, _, _ = flips(recs, 2000)
    check(len(times2) == want[2] + want[3], f"from 2 s: {len(times2)} flips, not {want[2] + want[3]}")
    # a register 2 write after the blank part isn't a command, and a list with none
    check(r2_writes(list_bytes(7, flip_in_second_part=True)) == [] and r2_writes(list_bytes(None)) == [],
          "register 2 outside the blank part, or no write")
    # no flips: says so
    lines = []
    report("y", records(record("F", 0, list_bytes(6)) + record("F", 17, list_bytes(None, vram=8))), 0, out=lines.append)
    check(len(lines) == 1 and "no flips in 2 lists" in lines[0], f"no flips: {lines}")
    # not a lists.bin
    check(records(b"F\x00\x00\xff\xff" + bytes(10)) is None and records(b"hello world") is None, "a file that isn't one")
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, "lists.bin")
        with open(p, "wb") as f:
            f.write(bytes(data))
        lines = []
        check(main_files([p], 0, out=lines.append) == 0 and lines and lines[0].startswith(p + ": "), f"a file: {lines}")
    if fails:
        for f in fails:
            print("listflips self-test: FAIL:", f)
        return 1
    print("listflips self-test: all passed")
    return 0


def main_files(paths, start_ms, out=print):
    status = 0
    for p in paths:
        try:
            with open(p, "rb") as f:
                recs = records(f.read())
        except OSError as e:
            out(f"{p}: {e.strerror}")
            status = 1
            continue
        if recs is None:
            out(f"{p}: not a lists.bin of test/host's records (kind 'F' or 'K', then 8 bytes and the list)")
            status = 1
            continue
        report(p, recs, start_ms, out)
    return status


def main():
    args = sys.argv[1:]
    if not args or args[0] in ("-h", "--help"):
        print(__doc__)
        return 2
    if args == ["--self-test"]:
        return self_test()
    start_ms = 0
    if "--from" in args:
        i = args.index("--from")
        try:
            start_ms = int(round(float(args[i + 1]) * 1000))
        except (IndexError, ValueError):
            print("listflips.py: --from SECONDS")
            return 2
        del args[i:i + 2]
    return main_files(args, start_ms)


if __name__ == "__main__":
    sys.exit(main())
