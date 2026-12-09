#!/usr/bin/env python3
"""
Build a read-only file image ("QVFS") for the MRAM of RISC-V VP++.

The image is mapped at 0x40000000 with --mram-root-image and read by bsp/mramfs.c.
NOTE: VP++ truncates/extends the image file to the MRAM size and writes into it,
so always pass a generated image, never original game files.

Layout (little endian):
    header  : magic "QVFS", u32 version (1), u32 count, u32 reserved
    entries : count x { char name[120] (NUL-terminated, lower case), u32 offset, u32 size }
    data    : file contents, each aligned to 64 bytes

Usage:
    scripts/mkimage.py out.img id1/pak0.pak=/path/to/PAK0.PAK [quake.args=@"-mem 32 +map e1m1"] ...

A source starting with '@' is used as literal file content.
"""
import struct
import sys

MAGIC = b"QVFS"
VERSION = 1
NAME_LEN = 120
ALIGN = 64


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 1
    out = argv[1]
    files = []
    for spec in argv[2:]:
        name, sep, src = spec.partition("=")
        if not sep:
            raise SystemExit(f"bad spec (expected name=source): {spec}")
        name = name.lower().lstrip("./")
        if len(name.encode()) >= NAME_LEN:
            raise SystemExit(f"name too long: {name}")
        if src.startswith("@"):
            data = src[1:].encode()
        else:
            with open(src, "rb") as f:
                data = f.read()
        files.append((name, data))

    header_size = 16 + len(files) * (NAME_LEN + 8)
    offset = (header_size + ALIGN - 1) // ALIGN * ALIGN
    entries = []
    for name, data in files:
        entries.append((name, offset, len(data)))
        offset = (offset + len(data) + ALIGN - 1) // ALIGN * ALIGN

    with open(out, "wb") as f:
        f.write(MAGIC + struct.pack("<III", VERSION, len(files), 0))
        for name, off, size in entries:
            f.write(struct.pack(f"<{NAME_LEN}sII", name.encode(), off, size))
        for (name, data), (_, off, _) in zip(files, entries):
            f.seek(off)
            f.write(data)
        total = offset
        f.truncate(total)

    for name, off, size in entries:
        print(f"  {off:#010x} {size:>10}  {name}")
    print(f"{out}: {len(files)} files, {total} bytes ({total / 2**20:.1f} MiB)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
