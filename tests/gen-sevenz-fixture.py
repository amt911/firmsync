#!/usr/bin/env python3
"""Writes tests/sevenz_fixture.h (needs 7-Zip's `7z`): small synthetic archives for tests/test_sevenz.c. Run by hand only when
a case is added: python3 -I tests/gen-sevenz-fixture.py. No third-party content; the test rebuilds every byte it expects."""
import os, struct, subprocess, sys, tempfile, zlib

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sevenz_fixture.h")
QUIET = ["-mtm=off", "-mtc=off", "-mta=off"]


def add(archive, *args):
    subprocess.run(["7z", "a", *QUIET, archive, *args], check=True, stdout=subprocess.DEVNULL)


def without_crc(z):
    """The archive (one file, plain header) with its file's CRC marked as not defined."""
    size = struct.unpack("<Q", z[20:28])[0]
    off = 32 + struct.unpack("<Q", z[12:20])[0]
    head = z[off:off + size]
    at = head.index(b"\x08\x0a\x01")  # SubStreamsInfo, CRC, all defined
    head = head[:at] + b"\x08\x0a\x00\x00" + head[at + 7:]
    start = z[12:20] + struct.pack("<QI", len(head), zlib.crc32(head))
    return z[:8] + struct.pack("<I", zlib.crc32(start)) + start + z[32:off] + head


def main():
    with tempfile.TemporaryDirectory() as d:
        os.chdir(d)
        os.makedirs("3ds/App")
        words = [0xEB000000 | ((i * 37) & 0xFFFFFF) if i % 3 == 0 else 0xE1A00000 + i % 16 for i in range(600)]
        for name, data in {"prog.firm": struct.pack("<600I", *words), "README.md": b"read me, " * 20, "3ds/App/a.bin": bytes(i % 7 for i in range(500)),
                           "3ds/App/empty": b"", "zeros.bin": bytes(16 * 1024 * 1024 + 1), "a\u00f1o.txt": b"x", "t.txt": b"text"}.items():
            with open(name, "wb") as f:
                f.write(data)
        add("main.7z", "-m0=LZMA:d=64k", "-mf=ARM", "prog.firm")
        add("main.7z", "-m0=PPMd:mem=1m:o=8", "-mf=off", "README.md")
        add("main.7z", "-m0=LZMA2:d=64k", "-mf=off", "3ds")
        add("big.7z", "-m0=PPMd:mem=1m:o=32", "-mf=off", "zeros.bin")
        add("name.7z", "-m0=Copy", "a\u00f1o.txt")
        add("aes.7z", "-m0=Copy", "-psecret", "t.txt")
        add("plain.7z", "-m0=Copy", "-mhc=off", "t.txt")
        read = lambda n: open(n, "rb").read()
        arrays = [("FX_7Z", "prog.firm (LZMA + ARM filter, as open_agb_firm's), README.md (PPMd), 3ds/App/a.bin (LZMA2), 3ds/App/empty, folders", read("main.7z")),
                  ("FX_BIG", "zeros.bin: one block of 16 MiB + 1", read("big.7z")),
                  ("FX_NAME", "a file name with an accent", read("name.7z")),
                  ("FX_AES", "t.txt, encrypted", read("aes.7z")),
                  ("FX_NOCRC", "t.txt, its CRC marked as not defined", without_crc(read("plain.7z")))]
    with open(OUT, "w", encoding="ascii") as o:
        o.write("/* Written by tests/gen-sevenz-fixture.py. */\n")
        for name, what, z in arrays:
            o.write("/* %s */\nstatic const unsigned char %s[] = {\n" % (what, name))
            for i in range(0, len(z), 24):
                o.write("    " + " ".join("%d," % c for c in z[i:i + 24]) + "\n")
            o.write("};\n")
            print(name, len(z))


sys.exit(main())
