#!/usr/bin/env python3
"""Extract the DTB out of boot-uefi.img and dump the key/gpio related nodes."""
import struct, sys

IMG = "boot-uefi.img"
DTB_OFF = 0x7B3840
DTB_LEN = 127044

with open(IMG, "rb") as f:
    f.seek(DTB_OFF)
    blob = f.read(DTB_LEN)

if blob[:4] != b"\xd0\x0d\xfe\xed":
    sys.exit("bad dtb magic: %r" % blob[:4])

(magic, totalsize, off_struct, off_strings, off_rsvmap, version,
 last_comp, boot_cpu, size_strings, size_struct) = struct.unpack(">10I", blob[:40])

strings = blob[off_strings:off_strings + size_strings]


def s(off):
    end = strings.index(b"\x00", off)
    return strings[off:end].decode("ascii", "replace")


def propval(name, data):
    if name == "compatible" or name in ("label", "linux,code", "status", "reg-names"):
        return repr(data.split(b"\x00"))
    if len(data) % 4 == 0 and len(data) <= 64:
        vals = struct.unpack(">%dI" % (len(data) // 4), data)
        return " ".join("0x%x" % v for v in vals)
    return data.hex()


pos = off_struct
path = []
while True:
    tag = struct.unpack(">I", blob[pos:pos + 4])[0]
    pos += 4
    if tag == 1:  # BEGIN_NODE
        end = blob.index(b"\x00", pos)
        name = blob[pos:end].decode("ascii", "replace")
        path.append(name if name else "/")
        pos = (end + 4) & ~3
    elif tag == 2:  # END_NODE
        path.pop()
    elif tag == 3:  # PROP
        ln, nameoff = struct.unpack(">II", blob[pos:pos + 8])
        pos += 8
        data = blob[pos:pos + ln]
        pos = (pos + ln + 3) & ~3
        pname = s(nameoff)
        full = "/".join(x for x in path if x != "/")
        if full.count("/") <= 2:
            print("%-46s %-18s %s" % (full, pname, propval(pname, data)))
    elif tag == 4:
        pass
    elif tag == 9:
        break
    else:
        sys.exit("bad tag %d at %#x" % (tag, pos - 4))
