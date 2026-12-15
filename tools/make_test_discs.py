"""Builds small synthetic ADFS floppy images for the auto-start tests
(tests/discs/). They hold no game data, just the directory layouts
real game discs use.

    python3 tools/make_test_discs.py
"""
import os

OUT = os.path.join(os.path.dirname(__file__), "..", "tests", "discs")
TYPED = lambda t: 0xFFF00000 | (t << 8)


def u32(v):
    return v.to_bytes(4, "little")


class Disc:
    """fmt: 'L' (old map, old dirs), 'D' (old map, new dirs), 'E' (new map)"""

    def __init__(self, fmt, boot_option=0):
        self.fmt = fmt
        self.size = 655360 if fmt == "L" else 819200
        self.d = bytearray(self.size)
        self.boot_option = boot_option
        if fmt == "E":
            self.next_frag = 3
            self.frags = [(2, 32)]  # map + root: 32 bits * 128 = 4K
            self.next_addr = 0x1000
        else:
            self.next_addr = 0x200 + 1280 if fmt == "L" else 0x400 + 2048

    def alloc(self, length):
        """Returns (disc address, indirect address) for a new object."""
        if self.fmt == "E":
            bits = max(16, -(-length // 128))
            frag = self.next_frag
            self.next_frag += 1
            addr = self.next_addr
            self.frags.append((frag, bits))
            self.next_addr += bits * 128
            return addr, frag << 8
        addr = self.next_addr
        self.next_addr += -(-length // 256) * 256
        return addr, addr // 256

    def dirsize(self):
        return 1280 if self.fmt == "L" else 2048

    def write_dir(self, addr, entries):
        size = self.dirsize()
        name = b"Nick" if self.fmt == "E" else b"Hugo"
        self.d[addr + 1:addr + 5] = name
        self.d[addr + size - 5:addr + size - 1] = name
        for i, (n, load, exe, length, ind, is_dir) in enumerate(entries):
            e = addr + 5 + i * 26
            raw = bytearray(n.encode().ljust(10, b"\r")[:10])
            if self.fmt == "L":
                if is_dir:
                    raw[3] |= 0x80
            self.d[e:e + 10] = raw
            self.d[e + 10:e + 14] = u32(load)
            self.d[e + 14:e + 18] = u32(exe)
            self.d[e + 18:e + 22] = u32(length)
            self.d[e + 22:e + 25] = ind.to_bytes(3, "little")
            if self.fmt != "L":
                self.d[e + 25] = 0x08 if is_dir else 0x03

    def tree(self, addr, spec):
        """spec: list of (name, content). content: dict = directory,
        bytes = file (typed Obey/text by tuple (type, bytes) or untyped)."""
        entries = []
        for name, content in spec:
            if isinstance(content, list):
                sub, ind = self.alloc(self.dirsize())
                self.tree(sub, content)
                entries.append((name, 0, 0, self.dirsize(), ind, True))
            else:
                ftype, data, exe = content
                faddr, ind = self.alloc(len(data))
                self.d[faddr:faddr + len(data)] = data
                load = TYPED(ftype) if ftype is not None else 0x8000
                entries.append((name, load, exe, len(data), ind, False))
        self.write_dir(addr, entries)

    def build(self, root_spec):
        root = {"L": 0x200, "D": 0x400, "E": 0x800}[self.fmt]
        self.tree(root, root_spec)
        if self.fmt == "E":
            # disc record after the 4-byte zone header
            dr = bytearray(60)
            dr[0] = 10        # 1K sectors
            dr[1] = 5         # sectors per track
            dr[2] = 2         # heads
            dr[3] = 2         # double density
            dr[4] = 15        # idlen
            dr[5] = 7         # 128 bytes per map bit
            dr[7] = self.boot_option
            dr[9] = 1         # zones
            spare = 1312
            dr[10:12] = spare.to_bytes(2, "little")
            dr[12:16] = u32(0x203)
            dr[16:20] = u32(self.size)
            self.d[4:64] = dr
            bit = 512
            for frag, bits in self.frags:
                for k in range(15):
                    if frag >> k & 1:
                        self.d[(bit + k) >> 3] |= 1 << ((bit + k) & 7)
                end = bit + bits - 1
                self.d[end >> 3] |= 1 << (end & 7)
                bit += bits
        else:
            self.d[0x1FD] = self.boot_option
        return bytes(self.d)


def obey(text):
    return (0xFEB, text.encode(), 0)


def textfile(text):
    return (0xFFF, text.encode(), 0)


def program():
    return (None, b"\x00" * 300, 0x8000)


def app(run="Run <Obey$Dir>.!RunImage\n"):
    return [("!Run", obey(run)), ("!RunImage", (0xFF8, b"\x00" * 64, 0))]


DISCS = {
    # A demo disc: the top application only opens a folder (like Xenon 2's)
    "e_launcher.adf": ("E", 0, [
        ("!Demo", [("!Run", obey("| !Run file\n|\nFiler_OpenDir <Obey$Dir>.Game\n")),
                   ("Game", [("!!ReadMe!!", textfile("hello")), ("!Game", app())])]),
    ]),
    # Boot option *Run with a !BOOT using a short name (like E-Type's)
    "e_bootopt.adf": ("E", 2, [
        ("!BOOT", obey("QUIT\rRUN !GAME\r")),
        ("!GAME", app()),
        ("!README", textfile("hi")),
    ]),
    # A "!" text file sorting first, and a resource folder
    "e_readme.adf": ("E", 0, [
        ("!!ReadMe", textfile("read me")),
        ("!Speedball", app()),
        ("!System", [("Modules", [])]),
    ]),
    # D format: an Arthur-era program file, no applications
    "d_program.adf": ("D", 0, [
        ("!Scrap", [("Dummy", textfile("x"))]),
        ("Zarch", program()),
    ]),
    # Recognised by its programs (the database knows !Chess3D)
    "e_chess.adf": ("E", 0, [
        ("!ReadMe", textfile("x")),
        ("!Chess3D", app()),
        ("!System", [("Modules", [])]),
    ]),
    # L format: nothing to run
    "l_nothing.adf": ("L", 0, [
        ("ReadMe", textfile("x")),
        ("Data", []),
    ]),
    # L format, boot option Exec
    "l_bootexec.adf": ("L", 3, [
        ("!Boot", textfile("RUN Game\r")),
        ("Game", program()),
    ]),
}

if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for name, (fmt, opt, spec) in DISCS.items():
        with open(os.path.join(OUT, name), "wb") as f:
            f.write(Disc(fmt, opt).build(spec))
        print("wrote", name)
