#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The RadioFoundry Authors
"""d878_nand_survey: what each block of an AT-D878UV's SPI NAND holds, to choose blocks for RadioFoundry's storage. Reads
only, over the debug link of a running RadioFoundry (boards/d878uv/nand_survey.h).

    d878_nand_survey.py -o FILE.json [--first N] [--count N]    survey the chip, print the runs, keep the summaries
    d878_nand_survey.py --show FILE.json [--was OLD.json]       print them again, and the blocks changed since OLD
    d878_nand_survey.py --peek ADDR [--len N]                   bytes at a physical address
    d878_nand_survey.py --self-test                             no radio

A block is blank (all 0xFF), fmark (the factory's ten 0x55 at its start, nothing else), marker (nothing but the stock
firmware's block marker in its last 8 bytes), data, or bad (the factory's bad-block mark).
"""
import argparse
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

BLOCKS, BLOCK = 2048, 0x20000
CHIP = 12


def parse(b):
    bad, pages, first, last, ecc = b[:5]
    n, h = struct.unpack_from("<II", b, 8)
    return {"bad": bad, "pages": pages, "first": first, "last": last, "ecc": ecc, "bytes": n, "hash": h,
            "head": bytes(b[16:24]).hex(), "tail": bytes(b[24:32]).hex()}


def kind(s):
    if s["bad"]:
        return "bad"
    if s["bytes"] == 0:
        return "blank"
    if s["bytes"] == 10 and s["pages"] == 1 and s["first"] == 0 and s["head"] == "55" * 8:
        return "fmark"
    in_tail = sum(1 for x in bytes.fromhex(s["tail"]) if x != 0xFF)
    if s["bytes"] == in_tail and any(m in s["tail"] for m in ("5555aaaa", "aaaa5555")):
        return "marker"
    return "data"


def runs(blocks):
    """[(first, last, kind)] of consecutive blocks of a kind; blocks: {number: summary}"""
    out = []
    for n in sorted(blocks):
        k = kind(blocks[n])
        if out and out[-1][2] == k and out[-1][1] == n - 1:
            out[-1] = (out[-1][0], n, k)
        else:
            out.append((n, n, k))
    return out


def show(blocks, was=None):
    total = {}
    for n in blocks:
        total[kind(blocks[n])] = total.get(kind(blocks[n]), 0) + 1
    print("%d blocks: %s" % (len(blocks), ", ".join("%d %s" % (v, k) for k, v in sorted(total.items()))))
    for a, b, k in runs(blocks):
        print("  %4d-%-4d %5d  0x%08X  %s" % (a, b, b - a + 1, a * BLOCK, k))
    if was is not None:
        ch = [n for n in sorted(blocks) if n in was and blocks[n]["hash"] != was[n]["hash"]]
        print("changed since: %s" % (", ".join("%d (%s, was %s)" % (n, kind(blocks[n]), kind(was[n])) for n in ch) or "none"))


def load(path):
    with open(path) as f:
        return {int(k): v for k, v in json.load(f).items()}


def self_test():
    def s(**kw):
        return dict({"bad": 0, "pages": 0, "first": 255, "last": 255, "ecc": 0, "bytes": 0, "hash": 1, "head": "ff" * 8,
                     "tail": "ff" * 8}, **kw)
    mark = s(bytes=10, pages=1, first=0, last=0, head="55" * 8)
    end = s(bytes=4, pages=1, first=63, last=63, tail="ffffffff5555aaaa")
    assert [kind(x) for x in (s(), mark, end, s(bad=1))] == ["blank", "fmark", "marker", "bad"]
    # More than the mark alone is data, wherever it is
    assert kind(dict(mark, bytes=11)) == "data" and kind(dict(end, bytes=5)) == "data"
    assert kind(s(bytes=1, pages=1, first=9, last=9)) == "data"
    assert runs({0: end, 1: end, 2: s(), 4: s()}) == [(0, 1, "marker"), (2, 2, "blank"), (4, 4, "blank")]
    raw = bytes([0, 2, 1, 63, 3, 0, 0, 0]) + struct.pack("<II", 300, 0xDEADBEEF) + b"\x55" * 8 + b"\xaa" * 8
    got = parse(raw)
    assert (got["pages"], got["first"], got["last"], got["ecc"], got["bytes"], got["hash"]) == (2, 1, 63, 3, 300, 0xDEADBEEF)
    print("d878_nand_survey self-test passed")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--port")
    ap.add_argument("-o", "--out", help="where the summaries go (JSON)")
    ap.add_argument("--first", type=int, default=0)
    ap.add_argument("--count", type=int)
    ap.add_argument("--show", metavar="FILE")
    ap.add_argument("--was", metavar="OLD")
    ap.add_argument("--peek", type=lambda x: int(x, 0), metavar="ADDR")
    ap.add_argument("--len", type=lambda x: int(x, 0), default=32)
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    was = load(a.was) if a.was else None
    if a.show:
        return show(load(a.show), was)
    import rfoundry_debug as rd
    if a.peek is None and not a.out:
        ap.error("-o FILE.json, --show, --peek or --self-test")
    link = rd.DebugLink(rd.pick_port(a.port), timeout=5.0)
    if a.peek is not None:
        for at in range(a.peek, a.peek + a.len, 32):
            b = link.chip_reg_write_bytes(CHIP, 0, struct.pack(">I", at))[:a.peek + a.len - at]
            print("%08x  %s  %s" % (at, b.hex(" "), "".join(chr(c) if 32 <= c < 127 else "." for c in b)))
        return None
    end = min(BLOCKS, a.first + (a.count or BLOCKS))
    blocks = {}
    for n in range(a.first, end):
        blocks[n] = parse(link.chip_reg_bytes(CHIP, n & 0xFF, 32, page=n >> 8))
        if n % 128 == 127:
            print("%d of %d" % (n + 1 - a.first, end - a.first), file=sys.stderr, flush=True)
    with open(a.out, "w") as f:
        json.dump(blocks, f, indent=0)
    return show(blocks, was)


if __name__ == "__main__":
    sys.exit(main())
