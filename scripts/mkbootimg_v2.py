#!/usr/bin/env python3
"""Minimal Android boot image (header v2) packer.

Blossom only needs the plain v2 layout (kernel + ramdisk + dtb, no recovery
dtbo, no signature), so this script exists to keep ./build.sh usable on hosts
without AOSP's mkbootimg. It writes exactly the same header layout, which is
easy to check with `unpackbootimg` from the same AOSP tree.

usage: mkbootimg_v2.py --kernel K --ramdisk R --dtb D --output O
                       [--cmdline C] [--base A] [--kernel_offset A] ...
"""

import argparse
import os
import struct
import sys

PAGE = 2048
BOOT_MAGIC = b"ANDROID!"
# sizeof(boot_img_hdr_v2) in AOSP's bootimg.h, magic included.
HEADER_V2_SIZE = 1660


def _pad(data, page=PAGE):
    rem = len(data) % page
    return data + b"\0" * (page - rem) if rem else data


def _file(path):
    with open(path, "rb") as handle:
        return handle.read()


def build(args):
    kernel = _file(args.kernel)
    ramdisk = _file(args.ramdisk)
    second = _file(args.second) if args.second else b""
    dtb = _file(args.dtb) if args.dtb else b""

    cmdline = args.cmdline.encode()[:511] + b"\0"
    extra_cmdline = args.extra_cmdline.encode()[:1023] + b"\0"
    name = args.board.encode()[:15] + b"\0"

    kernel_addr = args.base + args.kernel_offset
    ramdisk_addr = args.base + args.ramdisk_offset
    second_addr = args.base + args.second_offset
    tags_addr = args.base + args.tags_offset
    dtb_addr = args.base + args.dtb_offset

    header = struct.pack(
        "<8I I I 16s 512s 8I 1024s I Q I I Q",
        len(kernel),
        kernel_addr,
        len(ramdisk),
        ramdisk_addr,
        len(second),
        second_addr,
        tags_addr,
        args.page_size,
        args.header_version,
        args.os_version,
        name,
        cmdline,
        *([0] * 8),  # id: SHA-1 digest is optional for header v2
        extra_cmdline,
        0,  # recovery_dtbo_size
        0,  # recovery_dtbo_offset
        HEADER_V2_SIZE,
        len(dtb),
        dtb_addr,
    )
    assert len(BOOT_MAGIC) + len(header) == HEADER_V2_SIZE, len(header)

    image = bytearray(_pad(BOOT_MAGIC + header))
    for blob in (kernel, ramdisk, second, dtb):
        if blob:
            image += _pad(blob)
    return bytes(image)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--kernel", required=True)
    parser.add_argument("--ramdisk", required=True)
    parser.add_argument("--second")
    parser.add_argument("--dtb")
    parser.add_argument("--cmdline", default="")
    parser.add_argument("--extra-cmdline", default="")
    parser.add_argument("--board", default="")
    parser.add_argument("--base", type=lambda v: int(v, 0), default=0)
    parser.add_argument("--kernel_offset", type=lambda v: int(v, 0), default=0x00008000)
    parser.add_argument("--ramdisk_offset", type=lambda v: int(v, 0), default=0x01000000)
    parser.add_argument("--second_offset", type=lambda v: int(v, 0), default=0x00F00000)
    parser.add_argument("--tags_offset", type=lambda v: int(v, 0), default=0x00000100)
    parser.add_argument("--dtb_offset", type=lambda v: int(v, 0), default=0x01F00000)
    parser.add_argument("--header_version", type=int, default=2)
    parser.add_argument("--os_version", type=int, default=0)
    parser.add_argument("--page_size", type=lambda v: int(v, 0), default=PAGE)
    parser.add_argument("-o", "--output", required=True)
    args = parser.parse_args()

    if args.header_version != 2:
        sys.exit("only header version 2 is implemented")

    image = build(args)
    with open(args.output, "wb") as handle:
        handle.write(image)
    print("%s: %d bytes" % (os.path.basename(args.output), len(image)))


if __name__ == "__main__":
    main()
