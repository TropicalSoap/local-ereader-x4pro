"""Bluetooth build helpers for the x4pro_blesync env: BT include paths and a memory-type lib guard.

pioarduino's component manager prunes the "bt" CPPPATH entries from the cached
esp32s3 pioarduino-build.py while the base profile ignores the BLE library, so
the stock script cannot compile the Arduino BLE library even though the
prebuilt core ships NimBLE and its headers. flags/includes in the same package
still lists every directory, so read the bt entries from there instead of
editing the shared framework cache.
"""
from pathlib import Path

Import("env")


def add_bt_includes(env):
    sdk = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32-libs")) / "esp32s3"
    tokens = (sdk / "flags" / "includes").read_text(encoding="utf-8").split()
    dirs = []
    for flag, value in zip(tokens, tokens[1:]):
        if flag == "-iwithprefixbefore" and (value.startswith("bt/") or value.startswith("esp_bt")):
            path = sdk / "include" / value
            if path.is_dir():
                dirs.append(str(path))
    env.Append(CPPPATH=dirs)


def check_memory_type_libs(env):
    """Fail if a custom_sdkconfig rebuild left memory-type libs in esp32s3/lib.

    pioarduino links esp32s3/lib before esp32s3/<memory_type>. A custom-SDK
    rebuild (for example env:sticky) writes libesp_psram.a, libesp_system.a and
    friends into lib/, built from its own sdkconfig. Those then shadow the
    dio_opi copies for every later x4pro build in the same core dir, while the
    compile still uses dio_opi/include/sdkconfig.h. With CONFIG_SPIRAM_BOOT_INIT
    on in the header but off in the linked libs, nobody initializes PSRAM and
    the reader boots with 0 bytes of it.
    """
    sdk = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32-libs")) / "esp32s3"
    memory_type = env.BoardConfig().get("build.arduino.memory_type", "")
    if not memory_type:
        return
    shadowed = sorted(p.name for p in (sdk / memory_type).glob("*.a") if (sdk / "lib" / p.name).exists())
    if shadowed:
        raise RuntimeError(
            "esp32s3/lib holds rebuilt memory-type libs that shadow " + memory_type + ": " + ", ".join(shadowed)
            + ". Use a core dir with a pristine framework-arduinoespressif32-libs (PLATFORMIO_CORE_DIR).")


check_memory_type_libs(env)
add_bt_includes(env)
