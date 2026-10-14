# -----------------------------------------------------------------------------
#  Moves boot_app0.bin to the otadata offset in this project's partition table.
#
#  The build adds that image to FLASH_EXTRA_IMAGES at 0xE000, the otadata offset
#  in the stock tables. In partitions_screwdriver.csv, 0xE000 is inside NVS.
#  Without this script every upload writes an OTA selector there and erases the
#  stored settings.
#
#  Setting board_upload.ota_partition_offset has no effect. The board config
#  accepts it, but on an Arduino-only build the code that assembles the image
#  list ignores it. The script reads the offset from the partition table.
# -----------------------------------------------------------------------------
Import("env")

import os
import re


def otadata_offset(csv_path):
    """The offset of the `data, ota` row, or None."""
    if not csv_path or not os.path.isfile(csv_path):
        return None
    with open(csv_path) as f:
        for line in f:
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            cols = [c.strip() for c in line.split(",")]
            if len(cols) >= 4 and cols[1] == "data" and cols[2] == "ota":
                return int(cols[3], 0)
    return None


want = otadata_offset(env.subst("$PARTITIONS_TABLE_CSV"))
if want is not None:
    fixed = []
    moved = False
    for offset, path in env.get("FLASH_EXTRA_IMAGES", []):
        if os.path.basename(str(path)) == "boot_app0.bin" and int(str(offset), 0) != want:
            print("flash_offsets: boot_app0.bin %s -> %s (otadata, from the table)"
                  % (offset, hex(want)))
            offset = hex(want)
            moved = True
        fixed.append((offset, path))
    if moved:
        env.Replace(FLASH_EXTRA_IMAGES=fixed)
