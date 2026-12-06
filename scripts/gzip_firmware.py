# PlatformIO post-build step:
# - gzip firmware.bin into firmware.bin.gz;
# - fail the build if firmware.bin.gz is too big for the first install over Tasmota.
#
# Tasmota 8.2+ (core 2.7+) accepts gzip and writes the compressed image into
# Update.begin((ESP.getFreeSketchSpace() - 0x1000) & ~0xFFF). A full Tasmota build on a 1 MB
# ESP8266 typically reports about 384 KB free: (393216 - 4096) & ~0xFFF = 389120 bytes.
# Check "Free Program Space" (Tasmota Information page) on the switch itself before installing;
# if it is smaller than firmware.bin.gz, upload tasmota-minimal.bin.gz first (README.md).
import gzip
import os
import shutil

Import("env")  # noqa: F821  (provided by PlatformIO)

TASMOTA_MAX_GZ = 389120


def gzip_bin(source, target, env):
    src = str(target[0])
    dst = src + ".gz"
    with open(src, "rb") as f_in, gzip.open(dst, "wb", compresslevel=9) as f_out:
        shutil.copyfileobj(f_in, f_out)
    size = os.path.getsize(dst)
    spare = TASMOTA_MAX_GZ - size
    print(f"Compressed {src} -> {dst}: {size} bytes; a full Tasmota on 1 MB takes up to {TASMOTA_MAX_GZ} ({spare} spare)")
    if spare < 0:
        raise Exception("firmware.bin.gz is too big for the first install over Tasmota (see README.md)")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", gzip_bin)  # noqa: F821
