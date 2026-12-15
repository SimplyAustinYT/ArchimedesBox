Archimedes' Box - shaders
=========================

Shaders change how the picture looks (CRT screen effects and the like).
Pick one in the library ("Shader") or in the in-game menu (Guide button,
"Shader"). They need OpenGL 3.3 graphics, which almost every PC has.

To add more: copy RetroArch slang presets (.slangp files) into this folder,
with the shader files they use, keeping the folder paths the preset names.
RetroArch's full set is at https://github.com/libretro/slang-shaders -
copying that whole repository's contents into a "shaders_slang" folder here
makes most of its presets work when their .slangp is put in this folder
with its paths starting "shaders_slang/".

Included
--------
Archimedes CRT.slangp - the recommended CRT look for Archimedes games: an
Acorn colour monitor of the time, with clear scanlines and a light shadow
mask. crt-guest-advanced (the standard version: the HD version is meant for
high-resolution pictures). Best played fullscreen.

Archimedes CRT (curved).slangp - the same with a curved screen and rounded
corners.

Simple CRT (fast).slangp - crt-geom with scanlines and a light mask, for
slower PCs or built-in graphics.

CRT Beam.slangp - CRT look: crt-guest-advanced-hd with glow, bloom, afterglow
and colour LUTs, then the CRT beam simulator. The beam simulator is made for
120Hz or faster screens; on a 60Hz screen the picture still works but the
flicker reduction it's designed for doesn't apply.

Shader files are from libretro's slang-shaders repository
(https://github.com/libretro/slang-shaders, commit 3f4b8a35):
- shaders_slang/crt/shaders/guest/hd/*.slang,
  shaders_slang/crt/shaders/guest/advanced/*.slang and the LUT images in
  shaders_slang/crt/shaders/guest/advanced/lut: Copyright (C) 2018-2025
  guest(r), GNU General Public License version 2 or later (see each file).
- shaders_slang/crt/shaders/crt-geom.slang: Copyright (C) 2010-2012 cgwg,
  Themaister and DOLLS, GNU General Public License version 2 or later.
- shaders_slang/subframe-bfi/shaders/crt-beam-simulator.slang:
  Copyright 2024 Mark Rejhon (@BlurBusters) & Timothy Lottes, MIT License
  (see the file).

Shaders are run by librashader (librashader.dll next to the program),
https://github.com/SnowflakePowered/librashader, Mozilla Public License 2.0
(or GPL 3). Its source is at that address; see licenses/librashader.txt.
