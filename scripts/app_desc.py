# PlatformIO post-script: name and version in the app descriptor (esp_app_desc_t), so that
# T-Boot and "esptool.py image_info" show "t-SSH <version>" instead of "arduino-lib-builder".
import struct

Import("env")

MAGIC = struct.pack("<I", 0xABCD5432)
NAME = b"t-SSH"


def patch_app_desc(source, target, env):
    elf = str(source[0])
    data = bytearray(open(elf, "rb").read())
    # esp_app_desc_t: magic, secure_version, reserv1[2], version[32] (+16), project_name[32] (+48)
    pos = data.find(MAGIC)
    while pos >= 0 and data[pos + 48:pos + 48 + 32].split(b"\0")[0] not in (b"arduino-lib-builder", NAME):
        pos = data.find(MAGIC, pos + 4)
    if pos < 0:
        print("app_desc.py: esp_app_desc_t not found, name not set")
        return
    version = env.get("TSSH_VERSION", "0.1.0").encode()[:31]
    data[pos + 16:pos + 48] = version.ljust(32, b"\0")
    data[pos + 48:pos + 80] = NAME.ljust(32, b"\0")
    open(elf, "wb").write(data)
    print("app descriptor: %s %s" % (NAME.decode(), version.decode()))


env.AddPreAction("$BUILD_DIR/${PROGNAME}.bin", patch_app_desc)
