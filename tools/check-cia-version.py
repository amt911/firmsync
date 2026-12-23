#!/usr/bin/env python3
"""Check that a built CIA carries the title version its VERSION asks for, and asks a New 3DS for its full speed.

    check-cia-version.py FILE MAJOR MINOR MICRO
    check-cia-version.py --selftest

AM refuses a CIA whose title version is not above the installed one (0xC8E083FC), so a wrong
title version silently blocks every later update. makerom 0.19.0 drops the minor number
(docs/FINDINGS.md); `make cia` runs this check on every CIA it builds.
The title version is (major << 10) | (minor << 4) | micro, in both the TMD and the ticket.

The speed is resources/app.rsf's CpuSpeed and EnableL2Cache: without them a New 3DS runs the CIA at 268 MHz with the L2
cache off. makerom puts them in the extended header of the first content (3dbrew, NCCH/Extended Header, "flag1").
"""
import struct
import sys

SIG_BODY = {0x10003: 4 + 0x200 + 0x3C, 0x10004: 4 + 0x100 + 0x3C, 0x10005: 4 + 0x3C + 0x40}
TMD_VERSION = 0x9C  # offsets inside the signed body
TIK_VERSION = 0xA6
NCCH_MAGIC = 0x100    # in the content: the NCCH header is 0x200 bytes, then the extended header
SPEED_FLAGS = 0x200 + 0x200 + 0x0C  # ... whose ARM11 local capabilities start at 0x200
L2_CACHE, CPU_804MHZ = 1, 2


def align(x):
    return (x + 63) & ~63


def title_version(major, minor, micro):
    if not (0 <= major <= 63 and 0 <= minor <= 63 and 0 <= micro <= 15):
        raise ValueError(f"version {major}.{minor}.{micro} does not fit a title version (63.63.15 at most)")
    return (major << 10) | (minor << 4) | micro


def body(d, off, what):
    if off + 4 > len(d):
        raise ValueError(f"{what} starts past the end of the file")
    sig = struct.unpack_from(">I", d, off)[0]
    if sig not in SIG_BODY:
        raise ValueError(f"{what}: unknown signature type 0x{sig:x}")
    return off + SIG_BODY[sig]


def versions(d):
    """(tmd version, ticket version) of a CIA."""
    if len(d) < 0x20:
        raise ValueError("too short for a CIA header")
    hdr, _, _, cert, tik, tmd = struct.unpack_from("<IHHIII", d, 0)
    tik_off = align(hdr) + align(cert)
    tmd_off = tik_off + align(tik)
    tik_body = body(d, tik_off, "ticket")
    tmd_body = body(d, tmd_off, "TMD")
    if tik_body + TIK_VERSION + 2 > tik_off + tik or tmd_body + TMD_VERSION + 2 > tmd_off + tmd or tmd_off + tmd > len(d):
        raise ValueError("ticket or TMD shorter than its header")
    return struct.unpack_from(">H", d, tmd_body + TMD_VERSION)[0], struct.unpack_from(">H", d, tik_body + TIK_VERSION)[0]


def speed_errors(d):
    hdr, _, _, cert, tik, tmd = struct.unpack_from("<IHHIII", d, 0)
    content = align(hdr) + align(cert) + align(tik) + align(tmd)
    if content + SPEED_FLAGS >= len(d) or d[content + NCCH_MAGIC:content + NCCH_MAGIC + 4] != b"NCCH":
        raise ValueError("the first content is not an NCCH")
    flags = d[content + SPEED_FLAGS]
    return [f"New 3DS speed: {what}" for bit, what in ((L2_CACHE, "L2 cache off"), (CPU_804MHZ, "CPU at 268 MHz")) if not flags & bit]


def check(d, major, minor, micro):
    want = title_version(major, minor, micro)
    tmd, tik = versions(d)
    errors = [f"{name} title version {got} ({got >> 10}.{(got >> 4) & 63}.{got & 15}), expected {want} ({major}.{minor}.{micro})"
              for name, got in (("TMD", tmd), ("ticket", tik)) if got != want]
    return errors + speed_errors(d)


def planted(tmd_ver, tik_ver, sig=0x10004, speed=L2_CACHE | CPU_804MHZ, magic=b"NCCH"):
    hdr, cert, tik, tmd = 0x2020, 0x40, 0x350, 0xB34
    content = align(hdr) + align(cert) + align(tik) + align(tmd)
    d = bytearray(content + 0x600)
    d[content + NCCH_MAGIC:content + NCCH_MAGIC + 4] = magic
    d[content + 0x40C] = speed
    struct.pack_into("<IHHIII", d, 0, hdr, 0, 0, cert, tik, tmd)
    tik_off = align(hdr) + align(cert)
    tmd_off = tik_off + align(tik)
    struct.pack_into(">I", d, tik_off, sig)
    struct.pack_into(">I", d, tmd_off, 0x10004)
    if sig in SIG_BODY:
        struct.pack_into(">H", d, tik_off + SIG_BODY[sig] + TIK_VERSION, tik_ver)
    struct.pack_into(">H", d, tmd_off + SIG_BODY[0x10004] + TMD_VERSION, tmd_ver)
    return bytes(d)


def selftest():
    assert title_version(0, 5, 2) == 82 and title_version(1, 0, 0) == 1024 and title_version(0, 3, 4) == 52
    assert check(planted(82, 82), 0, 5, 2) == []
    assert len(check(planted(2, 82), 0, 5, 2)) == 1  # makerom 0.19.0: minor dropped from the TMD
    assert len(check(planted(82, 2), 0, 5, 2)) == 1
    assert len(check(planted(1, 1), 0, 5, 1)) == 2  # the real v0.5.1 release CIA
    assert check(planted(82, 82, speed=3), 0, 5, 2) == []
    assert check(planted(82, 82, speed=7), 0, 5, 2) == []  # other bits are not ours to judge
    assert check(planted(82, 82, speed=2), 0, 5, 2) == ["New 3DS speed: L2 cache off"]
    assert check(planted(82, 82, speed=1), 0, 5, 2) == ["New 3DS speed: CPU at 268 MHz"]
    assert check(planted(82, 82, speed=0), 0, 5, 2) == ["New 3DS speed: L2 cache off", "New 3DS speed: CPU at 268 MHz"]
    for bad in (lambda: check(planted(82, 82, magic=b"????"), 0, 5, 2), lambda: check(planted(82, 82)[:-0x200], 0, 5, 2), lambda: check(planted(82, 82, sig=0x1234), 0, 5, 2), lambda: check(planted(82, 82)[:0x2100], 0, 5, 2),
                lambda: check(b"\0" * 8, 0, 5, 2), lambda: title_version(0, 64, 0), lambda: title_version(0, 0, 16)):
        try:
            bad()
        except ValueError:
            continue
        raise AssertionError("a bad input was accepted")
    print("check-cia-version: selftest OK")


def main(argv):
    if argv == ["--selftest"]:
        selftest()
        return 0
    if len(argv) != 4:
        print(__doc__.strip().splitlines()[2], file=sys.stderr)
        return 2
    try:
        with open(argv[0], "rb") as f:
            errors = check(f.read(), *(int(x) for x in argv[1:]))
    except (OSError, ValueError) as e:
        print(f"check-cia-version: {argv[0]}: {e}", file=sys.stderr)
        return 1
    for e in errors:
        print(f"check-cia-version: {argv[0]}: {e}", file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
