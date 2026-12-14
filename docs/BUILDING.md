# Building ArcPlay

ArcPlay uses Arculator's autotools build. Every push is also built
automatically by GitHub Actions (see `.github/workflows/build.yml`), and the
Windows build is uploaded as a downloadable artifact.

> Because ArcPlay adds new source files, always run `autoreconf -fi` before
> `./configure` after pulling changes to any `Makefile.am`.

## Windows (MSYS2, UCRT64)

1. Install [MSYS2](https://www.msys2.org/) and open the **MSYS2 UCRT64** shell.
2. Install the toolchain and libraries:

   ```sh
   pacman -S --needed git make autoconf automake libtool \
     mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-make mingw-w64-ucrt-x86_64-pkgconf \
     mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-wxwidgets3.2-msw \
     mingw-w64-ucrt-x86_64-zlib
   ```

3. Build:

   ```sh
   autoreconf -fi
   ./configure --enable-release-build --disable-podules
   mingw32-make -j$(nproc)
   ```

   This produces `arculator.exe` in the top folder. To run it outside the
   MSYS2 shell, copy the DLLs it needs next to it (the CI workflow shows how
   with `ldd`).

`src/Makefile.mingw` is Arculator's legacy hand-written Windows makefile. It
is kept in step (it includes `arcplay.o`) but expects wxWidgets at a fixed
path; the MSYS2 route above is the supported one.

> **Status:** the Windows CI job has not run yet, so the first run may need
> small fixes. The Linux build below is verified.

## Linux (Ubuntu/Debian)

```sh
sudo apt install build-essential autoconf automake libtool pkg-config \
  libsdl2-dev libwxgtk3.2-dev zlib1g-dev libasound2-dev
autoreconf -fi
./configure --enable-release-build
make -j$(nproc)
./arculator --help
```

## Unit tests

ArcPlay's launcher code (`src/arcplay.c`) has standalone tests that need no
libraries:

```sh
make -C tests check
```
