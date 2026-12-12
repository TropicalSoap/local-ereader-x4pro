# Routine X4 Pro flashes must not rewrite bootloader, partition table, or
# otadata. Those regions already work on this unit; rewriting them is the
# main software brick risk of `pio run -t upload`.
Import("env")

if not str(env["PIOENV"]).startswith("x4pro"):
    Return()


def _drop_extra_images(source, target, env):  # pylint: disable=unused-argument
    env.Replace(FLASH_EXTRA_IMAGES=[])


env.AddPreAction("upload", _drop_extra_images)
