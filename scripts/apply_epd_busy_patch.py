"""Apply the 15s EpdBus BUSY give-up onto the pinned freeink-sdk checkout.

The timeout lives in the submodule worktree. The gitlink stays at deb62ab.
A second run is a no-op when `git apply --reverse --check` succeeds.
"""

Import("env")  # noqa: F821 (SCons-injected global)
import os
import subprocess
import sys

PATCH = os.path.join(env["PROJECT_DIR"], "patches", "epd-busy-15s.patch")  # noqa: F821
SDK = os.path.join(env["PROJECT_DIR"], "freeink-sdk")  # noqa: F821


def apply_epd_busy_patch(env):
    target = os.path.join(SDK, "libs", "display", "FreeInkDisplay", "src", "bus", "EpdBus.cpp")
    if not os.path.isfile(target) or not os.path.isfile(PATCH):
        print("apply_epd_busy_patch: missing EpdBus.cpp or patches/epd-busy-15s.patch")
        sys.exit(1)
    if subprocess.run(["git", "apply", "--check", "--reverse", PATCH], cwd=SDK).returncode == 0:
        return
    if subprocess.run(["git", "apply", "--check", PATCH], cwd=SDK).returncode != 0:
        print("apply_epd_busy_patch: patch does not apply")
        sys.exit(1)
    applied = subprocess.run(["git", "apply", PATCH], cwd=SDK)
    if applied.returncode != 0:
        sys.exit(applied.returncode)


apply_epd_busy_patch(env)
