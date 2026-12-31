"""Writes the icon of a Windows program (its first group of icons) to an .ico file.

    python -I tools\\icon.py <program.exe> <out.ico>
"""
import struct
import sys
from pathlib import Path

import pefile

pe = pefile.PE(sys.argv[1])
kinds = {e.id: e.directory.entries for e in pe.DIRECTORY_ENTRY_RESOURCE.entries}


def data(entry) -> bytes:
    d = entry.directory.entries[0].data.struct
    return pe.get_data(d.OffsetToData, d.Size)


images = {e.id: e for e in kinds[pefile.RESOURCE_TYPE["RT_ICON"]]}
group = data(kinds[pefile.RESOURCE_TYPE["RT_GROUP_ICON"]][0])
count = struct.unpack_from("<H", group, 4)[0]
head, body, at = group[:6], b"", 6 + 16 * count
for i in range(count):
    entry = group[6 + 14 * i:20 + 14 * i]
    image = data(images[struct.unpack_from("<H", entry, 12)[0]])
    head += entry[:8] + struct.pack("<II", len(image), at + len(body))
    body += image
Path(sys.argv[2]).write_bytes(head + body)
print(f"{sys.argv[2]}: {count} pictures")
