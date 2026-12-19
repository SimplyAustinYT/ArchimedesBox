#!/usr/bin/env python3
"""Writes riscpc/Modes, the monitor definition file Archimedes' Box loads on
its Risc PC (RISC OS 3.5 and later read screen modes from one of these, and
a game can only pick a mode the monitor file lists).

Our own file: VGA and VESA timings (640x480 at 25.175 MHz, 800x600 at 40 MHz,
1024x768 at 65 MHz, 1280x1024 at 108 MHz), and the lower resolutions games
use put in the same 31 kHz frame (half the dot clock for 320 to 400 pixels
across, lines under 480 centred with blank lines above and below), the way
Acorn's own VGA monitor files show the Archimedes modes.

    python3 tools/riscpc/make_modes.py > riscpc/Modes
"""

# (width, height): lists with every mode a Risc PC game was seen to ask
# for, plus the Archimedes' own screen sizes
SIZES = [
    (320, 200), (320, 240), (320, 250), (320, 256), (320, 400), (320, 480),
    (352, 240), (352, 256), (360, 480), (384, 288), (400, 300),
    (480, 352), (512, 384),
    (640, 200), (640, 240), (640, 250), (640, 256), (640, 352), (640, 400), (640, 480), (640, 512),
    (768, 288), (800, 600), (896, 352), (1024, 768), (1056, 250), (1056, 256), (1280, 1024),
]

# name: (pixel rate kHz, h timings for 640 width, v timings for 480 lines)
VGA = (25175, (96, 48, 0, 640, 0, 16), (2, 33, 0, 480, 0, 10))
VESA = {
    (800, 600): (40000, (128, 88, 0, 800, 0, 40), (4, 23, 0, 600, 0, 1)),
    (1024, 768): (65000, (136, 160, 0, 1024, 0, 24), (6, 29, 0, 768, 0, 3)),
    (1280, 1024): (108000, (112, 248, 0, 1280, 0, 48), (3, 38, 0, 1024, 0, 1)),
}


# frame rates (Hz) every mode is listed at
RATES = [50, 56, 60, 70, 72, 75, 85, 100]
# the Risc PC's VIDC20 tops out around 110 MHz
MAX_PIXEL_KHZ = 110000


def even(v):
    v = int(round(v))
    return v + (v & 1)


def timings(w, h):
    if (w, h) in VESA:
        return VESA[(w, h)]
    rate, ht, vt = VGA
    # the 640-pixel line scaled to this width (half the dot clock for
    # 320 to 400 pixels across)
    total = 800 * w / 640.0 if w > 400 else 400 * w / 320.0
    sync, back, front = even(96 * total / 800), even(48 * total / 800), even(16 * total / 800)
    left = right = 0
    used = sync + back + front + w
    total = even(total)
    left = (total - used) // 2
    right = total - used - left
    if left < 0:
        left = right = 0
        total = used
    pixel = int(round(25175 * total / 800.0))
    if h <= 480:
        frame, vs, vb, vf = 525, 2, 33, 10
        top = (480 - h) // 2
        bottom = 480 - h - top
    else:
        # taller than VGA: more lines in the frame
        frame, vs, vb, vf = h + 45, 3, 32, 10
        top = bottom = 0
    return pixel, (sync, back, left, w, right, front), (vs, vb, top, h, bottom, vf)


def main():
    out = ["# Monitor definition file for Archimedes' Box's Risc PC",
           "# Written by tools/riscpc/make_modes.py: VGA and VESA timings",
           "",
           "file_format:1",
           "monitor_title:Archimedes' Box",
           "DPMS_state:0",
           ""]
    for w, h in SIZES:
        pixel, ht, vt = timings(w, h)
        lines = sum(ht) * sum(vt)
        # The same mode at each frame rate games ask for: a program that
        # names one (Blurp asks for 352 x 240 at 100 Hz) only gets a mode
        # listed at that rate
        for rate in RATES:
            p = int(round(lines * rate / 1000.0))
            if p > MAX_PIXEL_KHZ:
                continue
            out += ["# %d x %d, %d Hz" % (w, h, rate), "startmode", "mode_name:%d x %d" % (w, h),
                    "x_res:%d" % w, "y_res:%d" % h, "pixel_rate:%d" % p,
                    "h_timings:%s" % ",".join(str(v) for v in ht),
                    "v_timings:%s" % ",".join(str(v) for v in vt),
                    "sync_pol:%d" % (0 if (w, h) in VESA else 3), "endmode", ""]
    print("\n".join(out))


if __name__ == "__main__":
    main()
