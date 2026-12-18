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
runs. Bezels without one have no light.

The picture is stretched to fill the whole window or screen. Its
see-through middle is where the game goes: the game is stretched to fill it.
Any size works (3840x2160 looks sharp on a 4K screen); 8-bit PNG, with
transparency for the middle.
