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
#
#  After each build it also writes $BUILD_DIR/flasher: the four images and a
#  manifest.json for the site's browser flasher, with the same offsets.
# -----------------------------------------------------------------------------
Import("env")

import json
import os
import re
import shutil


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


def flasher_files(source, target, env):
    """Write the images and an ESP Web Tools manifest to $BUILD_DIR/flasher.

    The manifest lists the bootloader, the partition table, boot_app0 and the
    app as separate parts. The merged factory image also covers NVS, so
    flashing it erases the stored settings.
    """
    out = env.subst("$BUILD_DIR/flasher")
    os.makedirs(out, exist_ok=True)
    images = [(offset, env.subst(str(path)))
              for offset, path in env.get("FLASH_EXTRA_IMAGES", [])]
    images.append((env.subst("$ESP32_APP_OFFSET") or "0x10000",
                   env.subst("$BUILD_DIR/${PROGNAME}.bin")))
    parts = []
    for offset, path in images:
        name = os.path.basename(path)
        shutil.copyfile(path, os.path.join(out, name))
        parts.append({"path": name, "offset": int(str(offset), 0)})

    with open(os.path.join(env.subst("$PROJECT_SRC_DIR"), "core", "Version.h")) as f:
        version = re.search(r'kVersion\[\] = "([^"]+)"', f.read()).group(1)
    manifest = {
        "name": "StickDriver",
        "version": version,
        # The installer erases the whole device unless this key lets the user
        # choose. An update must keep NVS and the notes.
        "new_install_prompt_erase": True,
        "builds": [{"chipFamily": "ESP32-S3", "parts": parts}],
    }
    with open(os.path.join(out, "manifest.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", flasher_files)
