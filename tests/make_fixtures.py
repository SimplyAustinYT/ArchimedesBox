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
# A zip whose stored data no longer matches its CRC
with zipfile.ZipFile("fixtures/corrupt.zip", "w", zipfile.ZIP_STORED) as z:
    z.writestr("Game.adf", disc1)
data = bytearray(open("fixtures/corrupt.zip", "rb").read())
i = data.index(disc1[:16]); data[i + 100] ^= 0xFF
open("fixtures/corrupt.zip", "wb").write(bytes(data))
print("fixtures written")
