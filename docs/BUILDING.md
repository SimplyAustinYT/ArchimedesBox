# Building Archimedes' Box

Archimedes' Box uses Arculator's autotools build. Every push is also built
automatically by GitHub Actions (see `.github/workflows/build.yml`), and the
Windows build is uploaded as a downloadable artifact.

> Because Archimedes' Box adds new source files, always run `autoreconf -fi` before
> `./configure` after pulling changes to any `Makefile.am`.

## Windows (MSYS2, UCRT64)

1. Install [MSYS2](https://www.msys2.org/) and open the **MSYS2 UCRT64** shell.
2. Install the toolchain and libraries:

   ```sh
   pacman -S --needed git make autoconf automake libtool \
     mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-make mingw-w64-ucrt-x86_64-pkgconf \
     mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-wxwidgets3.2-msw \
     mingw-w64-ucrt-x86_64-zlib mingw-w64-ucrt-x86_64-libarchive
   ```

3. Build:

   ```sh
   autoreconf -fi
   ./configure --enable-release-build --disable-podules
   mingw32-make -j$(nproc)
   ```

   This produces `archimedesbox.exe` in the top folder (the CI package
   renames it `ArchimedesBox.exe`). To run it outside the MSYS2 shell, copy
   the DLLs it needs next to it. The CI workflow's Package step shows how.
   Note that MSYS2's SDL2 is *sdl2-compat*, which loads **`SDL3.dll` at run
   time**: `ldd` doesn't list it, so copy it yourself or the program stops
   with "Failed loading SDL3 library".

`src/Makefile.mingw` is Arculator's legacy hand-written Windows makefile. It
is kept in step (it includes the Archimedes' Box files) but expects wxWidgets at a fixed
path; the MSYS2 route above is the supported one.

> **Status:** verified. Both the Windows (MSYS2) and Linux builds pass in CI.

## Linux (Ubuntu/Debian)

```sh
sudo apt install build-essential autoconf automake libtool pkg-config \
  libsdl2-dev libwxgtk3.2-dev zlib1g-dev libarchive-dev libasound2-dev
autoreconf -fi
./configure --enable-release-build
make -j$(nproc)
./archimedesbox --help
```

## Unit tests

The core code (`src/abox.c`) has standalone tests that need no
libraries:

```sh
make -C tests check
```
