"""Regenerates the small zip fixtures used by test_abox.c.
Run from the tests folder: python3 make_fixtures.py"""
import zipfile, os
os.makedirs("fixtures", exist_ok=True)
disc1 = bytes(range(256)) * 100       # stand-in disc contents (not real games)
disc2 = b"second disc" * 500
with zipfile.ZipFile("fixtures/stored.zip", "w", zipfile.ZIP_STORED) as z:
    z.writestr("Game.adf", disc1)
with zipfile.ZipFile("fixtures/deflated.zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("readme.txt", "hello")
    z.writestr("Game Folder/Disc 2.adf", disc2)
    z.writestr("Game Folder/Disc 1.adf", disc1)
with zipfile.ZipFile("fixtures/nogame.zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("readme.txt", "no disc here")
with zipfile.ZipFile("fixtures/slip.zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("../../escape.adf", disc1)
# A zipped CD-ROM image (as the Archimedes Archive shares them): 20 sectors
with zipfile.ZipFile("fixtures/cd.zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("Collection.iso", (b"\0" * 2048 * 16) + b"\1CD001" + b"\0" * (2048 * 4 - 6))
# A zip whose stored data no longer matches its CRC
with zipfile.ZipFile("fixtures/corrupt.zip", "w", zipfile.ZIP_STORED) as z:
    z.writestr("Game.adf", disc1)
data = bytearray(open("fixtures/corrupt.zip", "rb").read())
i = data.index(disc1[:16]); data[i + 100] ^= 0xFF
open("fixtures/corrupt.zip", "wb").write(bytes(data))

# Fake RISC OS ROMs for the ROM-import tests. NOT real ROMs: 2 MB of filler
# that starts with an ARM branch (as a real ROM does) and holds a
# "RISC OS 3.11" version string, split into four 512 KB "chips".
os.makedirs("fixtures/roms", exist_ok=True)
fake = bytearray(2 * 1024 * 1024)
fake[0:4] = bytes([0x69, 0x00, 0xe0, 0xea])
s311 = b"RISC OS\t\t3.11 (fake test ROM)"
fake[0x90000:0x90000 + len(s311)] = s311
chips = {"IC%d.ROM" % (24 + n): bytes(fake[n * 512 * 1024:(n + 1) * 512 * 1024]) for n in range(4)}
with zipfile.ZipFile("fixtures/roms/fake311.zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("RISC OS 3.11 (ROM)/readme.txt", "test")
    for name, data in chips.items():
        z.writestr("RISC OS 3.11 (ROM)/" + name, data)
fake310 = bytearray(fake)
s310 = b"RISC OS  3.10 (fake test ROM)"
fake310[0x90000:0x90000 + len(s311)] = b"\0" * len(s311)
fake310[0x90000:0x90000 + len(s310)] = s310
with zipfile.ZipFile("fixtures/roms/fake310.zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("riscos310.rom", bytes(fake310))
with zipfile.ZipFile("fixtures/roms/notrom.zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("junk.bin", b"\x00" * 300000)
try:
    import py7zr  # optional: pip install py7zr
    with py7zr.SevenZipFile("fixtures/roms/fake311.7z", "w") as z:
        z.writestr(b"test", "RISC OS 3.11 (ROM)/Abzone.txt")
        for name, data in chips.items():
            z.writestr(data, "RISC OS 3.11 (ROM)/" + name)
except ImportError:
    print("py7zr not installed: fixtures/roms/fake311.7z not regenerated")
print("fixtures written")
