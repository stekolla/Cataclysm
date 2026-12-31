#!/usr/bin/env python3
"""Optimize copies of the release PNGs before Emscripten generates package offsets."""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def main(packager, oxipng, package, *mounts):
    with tempfile.TemporaryDirectory(prefix=f"{package}-") as directory:
        staged_mounts = []
        pngs = []
        for index, mount in enumerate(mounts):
            source, virtual = mount.split("@", 1)
            staged = Path(directory) / str(index)
            shutil.copytree(source, staged, ignore=shutil.ignore_patterns("*.md", ".*"))
            staged_mounts.append(f"{staged}@{virtual}")
            pngs.extend(path for path in staged.rglob("*.png") if path.is_file())

        if pngs:
            subprocess.run([oxipng, "-o", "2", "--quiet", *sorted(pngs)], check=True)
        subprocess.run(
            [sys.executable, packager, f"{package}.data", "--preload", *staged_mounts,
             f"--js-output={package}.js", "--no-node"],
            check=True,
        )


if __name__ == "__main__":
    main(*sys.argv[1:])
