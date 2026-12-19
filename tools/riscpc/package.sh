#!/bin/sh
# Puts the Risc PC (RPCEmu, built from riscpc/rpcemu) into a packaged
# program folder:  sh tools/riscpc/package.sh <program folder> <built rpcemu>
# The built program becomes riscpc/rpcemu (riscpc/rpcemu.exe on Windows).
set -e
dest=$1
exe=$2
mkdir -p "$dest/riscpc/poduleroms" "$dest/roms/riscpc"
case "$exe" in
  *.exe) cp "$exe" "$dest/riscpc/rpcemu.exe" ;;
  *) cp "$exe" "$dest/riscpc/rpcemu" ;;
esac
p=riscpc/rpcemu/riscos-progs
cp "$p/HostFS/hostfs,ffa" "$p/HostFS/hostfsfiler,ffa" "$p/SyncClock/SyncClock,ffa" "$dest/riscpc/poduleroms/"
cp riscpc/Modes riscpc/cmos.ram riscpc/README.md riscpc/TESTED.md "$dest/riscpc/"
cp riscpc/rpcemu/COPYING "$dest/riscpc/COPYING-RPCEmu"
cat > "$dest/roms/riscpc/README.txt" <<'T'
Put your own Risc PC ROM here (RISC OS 3.50, 3.60, 3.70, 3.71 or 4.02),
for games that need a Risc PC. Archimedes' Box uses the newest one, or an
older one for games the game database says need it.
T
