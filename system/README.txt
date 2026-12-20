RISC OS System resources
========================

RISC-OS-Open-System-resources.zip is RISC OS Open's "System resources"
archive (the !System modules for RISC OS 3.1 to 4), exactly as RISC OS Open
publishes it. It is released under the Apache License 2.0: the licence is
inside the archive (LICENSE), and also in licenses/RISC-OS-Apache-2.0.txt.

Archimedes' Box merges it into user/hostfs/!System the first time it starts
(and again when an update brings a newer archive), so games that need newer
RISC OS modules (ABCLib, CLib, FilterMgr, DrawFile, the Toolbox and others)
start without you having to find a !System yourself.

Source: https://www.riscosopen.org/content/downloads/common
RISC OS is a trademark of RISC OS Developments Ltd.

Archimedes' Box's own modules
=============================

Archimedes-Box-System-modules.zip holds modules written for Archimedes' Box
that aren't in RISC OS Open's archive. It is added to the same !System.

  MemAlloc  the *ScreenSize, *SpriteSize, *RMASize, *FontSize, *RAMFSSize,
            *SystemSize, *RMAFree, *SpriteFree and *FontFree commands many
            games of the time call from their !Run files to make room.
            An area that can't shrink all the way shrinks as far as it
            can, as games asking for 0 expect.
            Written from scratch from the commands' documented behaviour
            (no Acorn code). Built by tools/sysmodules/memalloc.py.
  RO31Compat  two RISC OS 3.5 behaviours on RISC OS 3.1: the OS_ScreenMode
            call (choosing a screen mode by its size and colours), for
            programs built with later libraries that stop with "SWI &65 not
            known", and desktop programs that ask for a newer window manager
            ("Bad version number passed to Wimp_Initialise"). Loaded only on
            RISC OS 3.1. Written from the documented behaviour (no Acorn
            code); built by tools/sysmodules/ro31compat.py. It also answers
            Wimp_ReadSysInfo 8 (the desktop font) as RISC OS 3.5 does, with
            0 for the system font (Desdemona asks).

Both are GPL v2.0 like the rest of Archimedes' Box.

GCCSDK shared libraries
=======================

GCCSDK-shared-libraries.zip holds two modules that many games ported from
Linux (the Unix Porting Project's SDL games, for example) load from !System:

  SharedULib  SharedUnixLibrary 1.16, the shared part of UnixLib. Revised
              BSD licence; see licenses/SharedUnixLibrary.txt in the zip.
  DRenderer   DRenderer 0.56, the sound module SDL games play through.
              GNU GPL v2.0; see licenses/DRenderer.txt in the zip.

Both are the GCCSDK developers' builds, unchanged, from their RISC OS
package index. Their source is at http://gccsdk.riscos.info/ (the GCCSDK
autobuilder), and Archimedes' Box will send a copy of DRenderer's source on
request, as the GPL asks.
