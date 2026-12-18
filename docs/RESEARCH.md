# Research notes

Background research behind Archimedes' Box's design (December 2026). Update this file
when new findings change a decision.

## Existing emulators

| Project | Licence | Notes for Archimedes' Box |
|---|---|---|
| [Arculator](https://github.com/sarah-walker-pcem/arculator) | GPL v2 | **Our base.** Best Archimedes accuracy (A3xx to A5000, A4, ARM2/250/3). v2.2 added HFE v3/SCP images and a debugger. Emulates GamesPad, RTFM and Serial Port/Vertical Twist joysticks. Has HostFS. Upstream refuses AI-generated or AI-assisted contributions. |
| [Archimedes Live](https://archi.medes.live) | n/a | Arculator compiled to WebAssembly. Auto-boots by writing a `!Boot` Obey file to HostFS and fast-forwards past startup; this only works on RISC OS 3. The model for Milestone 1. |
| [kieranhj/arculator-libretro](https://github.com/kieranhj/arculator-libretro) | GPL v2 (Arculator) | libretro core for handhelds. Boots RISC OS from HostFS with a generated `!Boot` that Filer_Runs the floppy's first `!` application. Points to `arc.h` (`arc_*`) as the clean core/interface boundary. |
| [Nyarlathotep7777/arculator-retroarch](https://github.com/Nyarlathotep7777/arculator-retroarch) | GPL v2 (Arculator) | libretro core; builds for Windows, Linux and macOS. Picks A3000/A4000/A5000 automatically from the content; M3U multi-disc; Core Options v2. Reference for profiles and disc swapping. |
| [Clock Signal (CLK)](https://github.com/TomHarte/CLK) | MIT | Designed for single-click media loading; Archimedes support still "less rounded"; no Windows build listed. |
| MAME (`aa310` etc.) | GPL/BSD mix | Works but fiddly (BIOS sets, software lists). `jfd_dsk.cpp` is a BSD-3 JFD reader we could learn from. |
| ArcEm | GPL v2 | Last full release 1.50 (2012). Not used. |
| RPCEmu | GPL | Emulates Risc PC/A7000, the wrong machines for most games. Not used. |

## Disc formats

- ADF is the common format. APD and JFD come from the JASPP preservation
  project; JFD keeps copy-protection detail and was designed for use with
  !ADFFS inside RISC OS.
- Arculator's loaders: SSD, DSD, ADF (three sizes), ADL, FDI, APD, HFE, SCP.
  `disc_jfd.c` exists but **its loader entry is commented out** in `disc.c`.

## CD-ROMs

- RISC OS before 3.6 has no CD support of its own: CDFS "was typically
  supplied in a ROM on the SCSI card used to interface to a SCSI-based
  CD-ROM drive" (PRM 5a, chapter 113). So a CD needs a card *and* its ROM.
- CDFS reads Mode 1 / Mode 2 Form 1 data sectors of an ISO 9660 disc
  (Acorn's CDFS 3.00 specification). An `.iso` file is exactly that data
  track as 2048-byte sectors, so `podules/common/cdrom/cdrom-image.c`
  presents it as a disc with one data track from sector 0 and a lead-out
  after the last sector (addresses in MSF start 2 seconds, 150 frames, in).
  Arculator's cards only read real host drives before this.
- Raw CD dumps (`.bin` + `.cue`) store each sector as 2352 bytes: a
  12-byte sync pattern (00, ten FFs, 00), a 4-byte header (minute, second,
  frame in BCD, then the mode), the 2048 data bytes, then error correction.
  Mode 2 Form 1 sectors have an 8-byte subheader before the data (data at
  24). The cue sheet's `TRACK nn MODE1/2352` gives the type and `INDEX 01
  mm:ss:ff` where the track starts in the file (75 frames a second). The
  CD image reader reads the first data track and stops at the next track.
- Card ROMs as found (December 2026): Arculator's readme says the AKA32 ROM
  "includes the CDFS modules" and the Oak ROM doesn't. The AKA35
  (`aka35_scsi_cdfs.bin`, CDFS 2.20, SCSIFS 1.10) works in the AKA32 slot. A
  file circulating as `AKA32.ROM` (crc32 65d74620) is a bad dump: its 2KB
  pages read 0,0,2,2,4,4... (an address line stuck when it was read), so
  RISC OS sees the card's name (in page 0) but none of its modules: "CDFS:
  not present". Blank pages repeat in good ROMs too, so the check ignores
  them. The HCCS Ultimate ROM (`ultimatecdrom.rom`, 128KB) has its own CDFS
  and works.
- The A3010 has only a mini-podule slot; the AKA32, AKA35 and Ultimate are
  full-size cards, so CDs play on the A5000 (4 slots, RISC OS 3.11).
- CDFS does not start if no drives are configured. The number of drives is
  CMOS byte &8A (`CDROMFSCMOS`) bits 0-4, with the buffer size in bits 5-7
  (0 none, then 8K doubling to 512K); RISC OS's own default is &60, no
  drives and 32K (RISC OS 3.71 `Kernel/s/NewReset`; Acorn's &A1 for "1 CD
  drive, 128K buffer"). Auto-start sets the drive count to 1.
- Arculator's SCSI cards read each device from `deviceN_type` (`cd`) and
  `deviceN_fn` in a section named after the card and slot (`[aka32.0]`);
  the Ultimate CD-ROM card reads `drive_path`. The CD is put on SCSI ID 4.

## ROMs

- Archimedes' Box cannot ship RISC OS ROMs; users supply their own (as Arculator,
  DuckStation and others do).
- Batocera's wiki lists an MD5 for RISC OS 3.11 (`ROM311`):
  `b7e46ab8c832d720942fcd2c8a66c294`. This is a starting point for a
  checksum table; every entry must be verified before use.

## Game identification

- TOSEC publishes Acorn Archimedes DAT files (checksums) for ADF, JFD and SCP
  games, demos, coverdisks and public-domain libraries.
- Archimedes Live has a software catalogue with auto-boot commands.
- ScreenScraper's API is free for free, distributed applications. Archimedes
  coverage is thin: one RetroPie user matched about 35 of 415 MAME
  software-list files.

## Controls

- The Archimedes had no joystick port as standard (except the A3010).
  Third-party interfaces: RTFM (Econet sockets), Serial Port (printer port),
  and others. Many games are keyboard-only.
- [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB):
  community controller mappings loaded at runtime with SDL2 or SDL3.

## Display

- [librashader](https://github.com/SnowflakePowered/librashader): RetroArch
  slang shader runtime with a C API; OpenGL 3.3+, Vulkan, D3D11 and D3D12.

## Front-end model

- DuckStation's "Big Picture" full-screen UI (Dear ImGui) is fully
  controller-navigable and asks for a BIOS on first launch. Its code is
  GPL-3.0 or CC-BY-NC-ND, so it is a **design reference only**: build our
  own with Dear ImGui (MIT).

## The name and icon

"Archimedes' Box" (*loculus Archimedius*) is a Latin name for the Stomachion,
the 14-piece square dissection puzzle described in manuscripts attributed to
Archimedes, with every corner on a 12×12 grid (Wolfram MathWorld,
"Stomachion"). The icon and logo are the historical pieces: the construction
in the Arabic manuscript, whose piece areas are 3, 3, 6, 6, 6, 6, 9, 12, 12,
12, 12, 12, 21 and 24 out of 144 (NYU Courant Institute, "Stomachion:
Construction"; coordinates as plotted in John Burkardt's `stomachion.plot`,
checked against those areas by `tools/make_icon.py`). The puzzle is over
2,000 years old, so the shape is free to use; the colours are our own. It is
turned a quarter clockwise and has no background or frame. Its source is
`assets/archimedesbox-icon.svg`, made by `tools/make_icon.py`.

## Front ends

Command-line conventions checked against each launcher's documented
placeholders: LaunchBox appends the quoted ROM path to the emulator's
parameters; Playnite uses `{ImagePath}` and `{EmulatorDir}`; ES-DE uses
`%ROM%` with `%EMULATOR_<NAME>%` find rules in `custom_systems`; Pegasus uses
`{file.path}`; Steam ROM Manager uses `${filePath}`.

## Auto-boot (implemented in 0.2.0-dev)

- **Method:** Archimedes Live and kieranhj/arculator-libretro (both GPL v2)
  configure the CMOS to boot from HostFS and put an Obey file `!Boot,feb` in
  the HostFS root containing `desktop filer_run adfs::0.$.!*`, which runs the
  first `!` item on the floppy.
- **CMOS layout** (from Archimedes Live's `frontend/worker/cmos.js`):
  logical 0x00-0xBF are physical 0x40-0xFF, and logical 0xC0-0xEF are
  physical 0x10-0x3F. FileSystem is logical 5 (HostFS = 153); the Boot flag
  is logical 16 bit 4. RISC OS 3's checksum at logical 0xEF is the low byte
  of 1 plus the sum of logical 0x00-0xEE. We checked this against
  Arculator's shipped `cmos/riscos3_old` and `riscos3_new` images: the
  stored checksum (0x6D) matches.
- **Our version:** the libretro core hard-codes the checksum byte, which is
  only right for Arculator's default image. We recalculate it, so a player's
  own saved settings keep working.
- **Measured fast-forward:** about 9× real time for an A3000 on the 2-core
  build machine, so the default 15 s of start-up takes under 2 s.

## JFD

- Arculator's `disc_jfd.c` is marked "preliminary" in its v2.0 changelog,
  and its `loaders[]` entry is commented out in upstream and in all three
  forks checked (pdjstone, kieranhj, Nyarlathotep7777).
- kieranhj's core lists `.jfd` among its extensions, but its Arculator still
  has the loader disabled.
- Archimedes Live treats `.jfd` as a RISC OS file (type `&FCE`) to be opened
  with JASPP's ADFFS inside the emulated machine.

### The start-up file inside each JFD (December 2026)

- A JFD (version 2.20 here) carries an Obey file at the end of the image, its
  length at byte 312 of the header. ADFFS runs it to start the disc. It holds
  the way JASPP got each game going: the directory, memory settings, and often
  `MEMORYA` patches for the copy protection (Bubble Fair, Cartoon Line) or
  fixes (Rockfall's "Remove Voice handlers hardcoded check").
- The flags word at byte 304 says what the disc needs (write protect, CMOS or
  module protection, Shift-Break, ARM3...). The MAME JFD loader documents
  the header and the sector header bits.
- Its lines test `ADFFS$OSVersion` (&35000 and up means a Risc PC) and
  `ADFFS$CPUID` (&A10 and up means ADFFS's ARM3 JIT). Archimedes' Box decides
  those IF lines itself: RISC OS 3.11 (&31100) and no JIT (&200), so it takes
  the lines JASPP wrote for an ARM2 machine. `MEMORYA`, `BREAKSET`, `GOS` and
  `CONTINUE` are the RISC OS Debugger's own commands and work as they are.
- ADFFS's own commands (`ADFRemapVideoMemory`, `ADFEmulateRISCOS`,
  `GOARM3JIT`, `JITMEMORYA`, `ADFHideHourglass`, `ADFPause`, `RMAFree`...)
  are left out; `RAMFSSize` becomes `ChangeDynamicArea -RamFsSize`;
  `ScreenSize` is left out (RISC OS 3 grows the screen when the game changes
  mode, and refusing a size would stop the file).
- Lines loading ADFFS's own files (`<ADFFS$Dir>.trackers...`) can't work. Where
  JASPP put ADFFS's copy of a module in place of one on the disc (`MusMod2`
  for Manchester United's `MusMod`), the disc's own is loaded instead.
- A line that runs a file whose type has no run action without ADFFS (a tune,
  type &CC5) is left out, as RISC OS would stop the whole file at it.
- Discs whose file calls ADFFS's SWIs (`SYS &CD100`, its decompressor) are
  started the usual way: Bubble Fair is one; its plain ADF from TOSEC works.
- Result: Rockfall ("Please ensure that the original disc is in drive 0"
  before), Tactic and Cartoon Line (both stopped at a `*` prompt) now start.

### High-density JFDs that FileCore can't read (Exodus, BotKiller 2, Flying High)

These JFDs are 1.6MB high-density discs (sector headers carry density 4, ten
1024-byte sectors a track). Their track 0 has no sectors 1 and 2, so the
disc's map can't be read by FileCore on any machine ("FileCore does not
understand this disc"). JASPP's start-up files for them run under ADFFS,
which presents the disc its own way, so they need ADFFS itself; the emulator
can't start them from the plain disc. `ABOX_LOG_DISC=1` prints every sector
the machine asks a JFD for, which is how this was found.

## RISC OS 2's "*CH." and sample-voice modules (December 2026)

Many 1988-89 games load David Fell's "Sample Voice RM" modules (EXPLODE,
GAMEOVER and so on) and then pick the voice with `*CH.1 12`. On RISC OS 2
`CH.` was the short form of ChannelVoice; RISC OS 3 added ChangeDynamicArea,
which comes first alphabetically, so the same line stops with "Bad
parameters" (found in Confusion, line 221 of its loader). Command
abbreviations are matched against aliases first, so for discs that contain
`*CH.` the auto-start file sets `Alias$CHVoice` to ChannelVoice, which makes
`*CH.` mean what it did on RISC OS 2. (Set for every game, the alias made
Super Snail stop with an address exception, so it is kept to those discs.) The modules themselves load fine on RISC OS 3.11 (checked by
loading all four and listing `*Voices`); outside the desktop they need a
bigger module area, which the database gives with `rma_kb`.

## JFD discs: missing sectors, L-format order and ADFFS's names (December 2026)

- **Missing sectors.** A real 1772 gives up on a sector it can't find after
  five turns of the disc ("record not found"). Arculator's JFD reader kept
  looking for ever, so a game that reads a sector its JFD doesn't have hung
  the whole machine. It now counts index pulses and reports "not found" after
  five. Formula 2000's protection check (track 79) and Command Ship now get
  past it.
- **L-format discs.** Old ADFS L-format discs (16 sectors of 256 bytes) are
  used side by side: tracks 0-79 on side 0, then 80-159 on side 1. Their JFDs
  keep the tracks in that order, but the reader took entry n as alternating
  sides, so RISC OS found nothing past the first few tracks ("FileCore in
  use"). L-format JFDs are now read in disc order. Minotaur is the only one in
  the collection.
- **ADFFS's disc names.** JASPP's start-up files name the floppy the way ADFFS
  names it ("ADFS::FlyingH1.$"). The plain disc has no such name, so the first
  disc's name is now drive 0. ADFFS-only commands and settings (StoreCSD,
  RestoreCSD, ADFFS$LCDGM tests) are left out or taken as false.
- **Swapping discs in tests.** Swap only after the game asks: a swap while the
  first disc is still loading looks like a missing file (Sensible Soccer's
  "titlemus not found" was this, not a fault in the game or the emulator).

## Disc swaps and the current directory (December 2026)

- **`$` follows a disc name, not a drive.** FileCore stores the current
  directory by disc name: after `*Dir :0.$` with "Fred_07" in the drive, `$`
  means "the disc called Fred_07". Our start-up used to run `Dir :0.$` before
  starting every desktop game. Son of Gyrinus keeps its levels on a second
  disc (named "Fred_06") and loads them as `adfs:$.!Gyrn2Mapz...`. After the
  swap FileCore still wanted Fred_07, and as that disc wasn't in the drive the
  `*Load` failed without even reading the drive. The game showed its "Insert
  disk TWO" screen again.
- **What a real machine does.** Starting a game by double-clicking it in the
  Filer doesn't set a current directory, so `adfs:$` is the root of the
  default drive, whatever disc is in it. Desktop starts now use
  `Drive 0` + `NoDir`. Disc boots (Shift-Break) and unknown formats keep
  `Dir :0.$`, as `*Mount` and UIM's leaf-name start need it.
- **Its prompt reads Space once a frame.** "Insert disk TWO then press SPACE"
  polls INKEY(-99) once per game frame (it redraws the whole screen each time),
  so a very quick tap can be missed; holding Space for a moment always works.
- **The A3010's floppy controller** is an 82C711 (PC-style), not a 1772.
  RISC OS reads its disc-change register only once at start-up; it notices
  disc swaps because the motor has stopped since the last access.

## RISC OS 2 only: Sound_InstallVoice 0 (December 2026)

- X-Run (1990) finds its sample voices by reading every voice slot's name
  with `Sound_InstallVoice` R0=0, R1=slot, and only accepts a slot when R1 is
  0 on exit. RISC OS 3 documents R1 as preserved, so the search never matches
  and it stops with "sound initialisation error [3]". It was found by dumping
  the unpacked program from memory (ABOX_DUMP_APP), since the RunImage is
  compressed on the disc. Games like this need the RISC OS 2 machine.
- RISC OS 2 has no HostFS (it lives in the extension ROM only RISC OS 3
  loads), so it can't run our start-up file. The emulator types the start
  command at the desktop's F12 command line instead. On Arculator's keyboard
  mapping ":" is Shift+";" and "$"/"!" are Shift+4/Shift+1.



## Disc swaps: how a game asks for its other disc

- **FileCore asks by name.** When a path names a disc that isn't in the
  drive (`ADFS::Fred_08.$.Data`), FileCore calls OS_UpCall 1
  (MediumNotPresent) or 2 (MediumNotKnown): r2 points to the disc's name
  and r4 counts the tries. It keeps calling until the disc is there or the
  user cancels. The desktop's "Please insert disc" box comes from this.
- **Disc names on the image.** New map (E, F) discs keep the name at bytes
  22-31 of the disc record. Old map (L, D) discs split it across the map:
  even letters at &F7-&FB of sector 0 and odd letters at &F6-&FA of sector 1.
- **Games with their own prompt** (Son of Gyrinus) show "insert disc two",
  wait for a key, then run `*Load <Gyr2Mapz$Dir>.Level1.Level1 9600`. The
  variable points at the application on disc 2 (`!Gyrn2Mapz`). Seeing that
  OS_File name on entry, and finding it only on disc 2, is enough to swap
  before FileSwitch reads the disc.


## How a game says the machine is too small

- `*WimpSlot -min 1500K` in a !Run file fails with "Application needs at
  least 1500K to start up". The desktop shows that through
  Wimp_ReportError (SWI &400DF), with r0 pointing to the error block (number,
  then text). Errors a program raises itself go through OS_GenerateError (&2B).
- SWI numbers are 24 bits (bits 0-23 of the instruction; bit 17 is the X
  flag), so a check on only the low 17 bits misses module SWIs like
  Wimp_ReportError and MessageTrans_ErrorLookup (&41506).
