#!/usr/bin/env python3
"""Writes src/abox_ro_sprites.h: a few RISC OS 3.11 desktop sprites (the
icon bar acorn, folders, discs, !Configure...) as colour-index grids, read
from a RISC OS 3.11 ROM image (the four IC24-IC27 chips, or one 2MB file).
Developer tool only: the header is committed, nothing is read at run time.

usage: ro_sprites.py ROM_DIR_OR_FILE > src/abox_ro_sprites.h"""
import os, struct, sys

WANT = ["switcher", "directory", "application", "floppydisc", "harddisc",
        "romapps", "palette", "!configure", "!help", "error", "small_dir", "small_app"]
# pixel size of each mode, in screen pixels at the desktop's 2x2 OS units
MODES = {12: (4, 1, 2), 9: (4, 2, 2), 20: (4, 1, 1), 27: (4, 1, 1)}  # bpp, xmul, ymul


def load(path):
    if os.path.isdir(path):
        return b"".join(open(os.path.join(path, "IC%d.ROM" % n), "rb").read() for n in (24, 25, 26, 27))
    return open(path, "rb").read()


def find(rom, name):
    i = rom.find(name.encode() + b"\0")
    while i >= 0:
        o = i - 4
        w, h, fb, lb, img, msk, mode = struct.unpack("<IIIIIII", rom[o + 16:o + 44])
        if w < 20 and h < 100 and mode in MODES and img >= 44:
            return o, w + 1, h + 1, fb, lb, img, msk, mode
        i = rom.find(name.encode() + b"\0", i + 1)
    raise SystemExit("no sprite " + name)


def grid(rom, name):
    o, W, H, fb, lb, img, msk, mode = find(rom, name)
    bpp, xm, ym = MODES[mode]
    px = (W * 32 - fb - (31 - lb)) // bpp
    rows = []
    for y in range(H):
        r = ""
        for x in range(px):
            bit = fb + x * bpp
            v = (rom[o + img + y * W * 4 + (bit >> 3)] >> (bit & 7)) & 15
            m = 1 if msk == img else (rom[o + msk + y * W * 4 + (bit >> 3)] >> (bit & 7)) & 15
            r += "%x" % v if m else "."
        rows.append(r)
    return rows, xm, ym


def main():
    rom = load(sys.argv[1])
    out = ["/*RISC OS 3.11 desktop sprites (Wimp and Task Manager), made by",
           "  tools/ro_sprites.py. RISC OS is Copyright Acorn Computers Ltd and",
           "  successors, released by RISC OS Developments Ltd under the Apache",
           "  License 2.0 (licenses/RISC-OS-Apache-2.0.txt).",
           "  Each row is a string of Wimp colour numbers in hex, '.' transparent.*/",
           "#pragma once", "",
           "struct abox_ro_sprite { const char *name; int w, h, xmul, ymul; const char *const *rows; };", ""]
    names = []
    for n in WANT:
        rows, xm, ym = grid(rom, n)
        c = "spr_" + n.replace("!", "app_")
        out.append("static const char *const %s[] = {" % c)
        out += ['\t"%s",' % r for r in rows]
        out.append("};")
        names.append('\t{ "%s", %d, %d, %d, %d, %s },' % (n, len(rows[0]), len(rows), xm, ym, c))
    out += ["", "static const struct abox_ro_sprite abox_ro_sprites[] = {"] + names + ["};", ""]
    print("\n".join(out))


main()
