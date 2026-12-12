"""Apply Aurelius-only stubs onto the fetched crosspoint-simulator checkout.

PlatformIO owns .pio/libdeps and will replace it on a clean fetch. This script
re-applies simulator/patches/*.patch before every simulator build. The patches
add fork HAL methods the official simulator does not declare. Device envs do
not run this script.
"""

Import("env")  # noqa: F821 (SCons-injected global)
import os
import subprocess
import sys


def _patch_files(patch_dir):
    return [
        os.path.join(patch_dir, name)
        for name in sorted(os.listdir(patch_dir))
        if name.endswith(".patch")
    ]


def _apply_one(repo, patch):
    reverse = subprocess.run(
        ["git", "apply", "--check", "--reverse", patch],
        cwd=repo,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    if reverse.returncode == 0:
        return
    forward = subprocess.run(
        ["git", "apply", "--check", patch],
        cwd=repo,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    if forward.returncode != 0:
        sys.stderr.write(
            "patch_simulator_fork: %s does not apply to %s\n%s\n"
            % (patch, repo, forward.stdout)
        )
        sys.exit(1)
    applied = subprocess.run(
        ["git", "apply", patch],
        cwd=repo,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    if applied.returncode != 0:
        sys.stderr.write(applied.stdout)
        sys.exit(applied.returncode)


def patch_simulator_fork(env):
    project_dir = env["PROJECT_DIR"]
    patch_dir = os.path.join(project_dir, "simulator", "patches")
    if not os.path.isdir(patch_dir):
        return
    libdeps = os.path.join(project_dir, ".pio", "libdeps", env["PIOENV"], "simulator")
    if not os.path.isdir(os.path.join(libdeps, ".git")):
        # Dependencies are fetched before pre-scripts on later runs. The first
        # configure can reach this hook earlier; the next build applies it.
        return
    for patch in _patch_files(patch_dir):
        _apply_one(libdeps, patch)


patch_simulator_fork(env)  # noqa: F821
