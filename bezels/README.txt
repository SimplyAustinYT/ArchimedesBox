Bezels for Archimedes' Box
==========================

Put PNG pictures in this folder to frame the game. Turn them on and choose
one in the game menu (Guide button or Ctrl+End > Picture > Bezel), or in the
library's Options.

In full screen a bezel is shown only on a screen of its own shape (16:9 for
a 3840x2160 picture), so it never looks squashed; otherwise the game is shown
without it.

A disc light: a text file with the picture's name and .cfg (for example
"Acorn A3010.cfg") can hold

  disk_light = x y radius red green blue

(in the picture's own pixels). That spot then glows while the disc drive
runs. Bezels without one have no light. A bezel can also have a picture of
its light lit: "<name>.disk.png" (for example "Acorn Risc PC.disk.png"),
placed with

  disk_light_image = x y

(its top left corner in the bezel's pixels). It fades in over the bezel,
which shows the light off, while the drive runs.

A Caps Lock light works the same way, lit while Caps Lock is on:

  caps_light = x y radius red green blue
  caps_light_image = x y      ("<name>.caps.png")

and a power light that is always on (drawn lit in the picture) can have the
same glow, so every light shines alike:

  power_light = x y radius red green blue

Three come with Archimedes' Box, made for it: "Acorn A3010", "Acorn Risc PC"
(POWER green, DISK amber) and "BBC Micro" (its red lights: DISC, CAPS and
POWER). With bezels on, Risc PC games are framed by "Acorn Risc PC" and BBC
Micro games played through !65Host by "BBC Micro", whichever bezel you
chose for Archimedes games.

The picture is stretched to fill the whole window or screen. Its
see-through middle is where the game goes: the game is stretched to fill it.
Any size works (3840x2160 looks sharp on a 4K screen); 8-bit PNG, with
transparency for the middle.
