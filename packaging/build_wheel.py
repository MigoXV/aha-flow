"""Wrap one tested CPack archive for pip. Python is only used at build time."""

import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path


def build(archive: Path, run: str, stage: Path) -> None:
    match = re.fullmatch(r"aha-flow-(\d+\.\d+\.\d+)-(ubuntu24\.04-x86_64\.tar\.gz|Windows-AMD64\.zip)", archive.name)
    if not match or not run.isdecimal():
        raise ValueError("Expected an aha-flow CPack archive and a numeric workflow run number")
    version = f"{match[1]}.post{run}"
    windows = archive.suffix == ".zip"
    tag = "win_amd64" if windows else "manylinux_2_39_x86_64"
    extracted = stage / "extracted"
    if windows:
        shutil.unpack_archive(archive, extracted)
    else:
        with tarfile.open(archive) as package:
            package.extractall(extracted, filter="data")
    root, = extracted.iterdir()
    wheel = stage / "wheel"
    name = f"aha_flow-{version}"
    scripts = wheel / f"{name}.data" / "scripts"
    runtime = scripts / "aha_flow_runtime"
    # Keep Qt, plugins and the native launcher together in a private directory.
    # Wheels cannot store symlinks. Install the SONAME entries without duplicating
    # their versioned targets (which would nearly double the Linux wheel size).
    targets = {p.resolve() for p in (root / "lib").glob("*.so.*") if p.is_symlink()}
    shutil.copytree(root, runtime, ignore=lambda base, files: [
        f for f in files if Path(base) / f in targets and not (Path(base) / f).is_symlink()
    ])
    if windows:
        (scripts / "aha-flow.cmd").write_bytes(b'@"%~dp0aha_flow_runtime\\bin\\aha-flow.exe" %*\r\n')
    else:
        launcher = scripts / "aha-flow"
        launcher.write_text('#!/bin/sh\nexec "$(dirname "$(readlink -f "$0")")/aha_flow_runtime/aha-flow" "$@"\n')
        launcher.chmod(0o755)
    info = wheel / f"{name}.dist-info"
    info.mkdir()
    (info / "WHEEL").write_text(
        f"Wheel-Version: 1.0\nGenerator: aha-flow\nRoot-Is-Purelib: false\nTag: py3-none-{tag}\n"
    )
    (info / "METADATA").write_text(
        f"Metadata-Version: 2.1\nName: aha-flow\nVersion: {version}\n"
        "Summary: Native Qt desktop speech transcription client\n"
        "Project-URL: Source, https://github.com/MigoXV/aha-flow\n"
        "Description-Content-Type: text/markdown\n\n" + Path("README.md").read_text(encoding="utf-8"),
        encoding="utf-8",
    )
    Path("dist").mkdir(exist_ok=True)
    subprocess.run([sys.executable, "-m", "wheel", "pack", str(wheel), "-d", "dist"], check=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        build(Path(sys.argv[1]), sys.argv[2], Path(tmp))
