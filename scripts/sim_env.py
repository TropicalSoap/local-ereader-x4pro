"""PlatformIO hook for the headless host simulator.

The project library include paths are applied by LDF only on the cloned
project env. Simulator sources are compiled from this script's env, so the
header directories have to be listed here as well.
"""

import os

Import("env")  # noqa: F821  # SCons builtin

project_dir = env["PROJECT_DIR"]  # noqa: F821


def header_dirs(root):
    found = []
    if not os.path.isdir(root):
        return found
    skip = {"test", "tests", "examples", "example", "docs", ".git"}
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [name for name in dirnames if name not in skip]
        if any(name.endswith(".h") or name.endswith(".hpp") for name in filenames):
            found.append(dirpath)
    return found


include_paths = [
    os.path.join(project_dir, "sim", "compat", "include"),
    os.path.join(project_dir, "src"),
    os.path.join(project_dir, "freeink-sdk", "libs", "ui", "FreeInkUI", "include"),
    os.path.join(project_dir, "freeink-sdk", "libs", "assets", "Icons", "include"),
]
include_paths.extend(header_dirs(os.path.join(project_dir, "src")))
include_paths.extend(header_dirs(os.path.join(project_dir, "lib")))

env.Prepend(CPPPATH=include_paths)  # noqa: F821
env.BuildSources(  # noqa: F821
    os.path.join("$BUILD_DIR", "sim"),
    os.path.join(project_dir, "sim"),
    src_filter=["+<*.cpp>"],
)
env.BuildSources(  # noqa: F821
    os.path.join("$BUILD_DIR", "simhal"),
    os.path.join(project_dir, "lib", "hal", "host"),
    src_filter=["+<*.cpp>"],
)
env.BuildSources(  # noqa: F821
    os.path.join("$BUILD_DIR", "freeinkui"),
    os.path.join(project_dir, "freeink-sdk", "libs", "ui", "FreeInkUI", "src"),
    src_filter=["+<FreeInkUI.cpp>"],
)
env.Append(LIBS=["pthread", "z"])  # noqa: F821
