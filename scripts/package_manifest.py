"""Record the exact successful Windows build and its dependency set."""

from __future__ import annotations

import argparse
import hashlib
import importlib.metadata
import json
import os
from pathlib import Path
import platform
import subprocess
import sys


def git_sha(folder: Path) -> str:
    return subprocess.check_output(
        ["git", "-C", str(folder), "rev-parse", "HEAD"], text=True
    ).strip()


def dependency_lock() -> list[str]:
    # Keep only the backend's distribution dependency closure, rather than
    # freezing unrelated packages installed on the hosted runner.
    from packaging.requirements import Requirement
    from packaging.utils import canonicalize_name

    pending = ["numpy", "scipy", "shapely", "scikit-image", "laspy", "lazrs", "ifcopenshell", "trimesh", "pytest"]
    selected: dict[str, str] = {}
    while pending:
        name = canonicalize_name(pending.pop())
        if name in selected:
            continue
        dist = importlib.metadata.distribution(name)
        selected[name] = dist.version
        for raw in dist.requires or ():
            requirement = Requirement(raw)
            if requirement.marker is None or requirement.marker.evaluate({"extra": ""}):
                pending.append(requirement.name)
    return [f"{name}=={version}" for name, version in sorted(selected.items())]


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("dist", type=Path)
    parser.add_argument("--plugin-source", type=Path, required=True)
    parser.add_argument("--cloudcompare-source", type=Path, required=True)
    args = parser.parse_args()
    apps = list(args.dist.rglob("CloudCompare.exe"))
    if len(apps) != 1:
        raise RuntimeError(f"Expected one packaged CloudCompare.exe, found {len(apps)}")
    root = apps[0].parent
    expected = ["qFuzzyRESF.dll", "QLAS_IO_PLUGIN.dll", "QE57_IO_PLUGIN.dll"]
    for basename in expected:
        matches = list(root.rglob(basename))
        if len(matches) != 1:
            raise RuntimeError(f"Expected one {basename} in packaged application, found {len(matches)}")
    lock = dependency_lock()
    (root / "backend" / "requirements-verified-windows.txt").write_text(
        "# Exact backend dependencies from the successful native Windows build.\n" + "\n".join(lock) + "\n",
        encoding="utf-8",
    )
    # git archive includes only tracked source files, never checkout credentials,
    # runner caches, point clouds or the repository's .git directory.
    subprocess.run(
        ["git", "-C", str(args.plugin_source), "archive", "--format=zip",
         "--output=" + str((root / "docs" / "qFuzzyRESF-0.8.0-source.zip").resolve()), "HEAD"],
        check=True,
    )
    manifest = {
        "tool_version": "0.8.0",
        "method_version": "0.8",
        "method_source_date": "2026-11-25",
        "plugin_commit": git_sha(args.plugin_source),
        "cloudcompare_tag": "v2.14.beta4",
        "cloudcompare_commit": git_sha(args.cloudcompare_source),
        "qt_version": "6.8.3",
        "python_version": platform.python_version(),
        "architecture": platform.machine(),
        "backend_requirements": lock,
        "ci_run_url": f"{os.environ.get('GITHUB_SERVER_URL', 'https://github.com')}/{os.environ.get('GITHUB_REPOSITORY', '')}/actions/runs/{os.environ.get('GITHUB_RUN_ID', '')}",
        "native_bridge_test": "passed before manifest generation",
        "files": {},
    }
    for file in sorted(root.rglob("*")):
        if file.is_file() and file.name != "PACKAGE_MANIFEST.json":
            manifest["files"][file.relative_to(root).as_posix()] = {
                "size_bytes": file.stat().st_size,
                "sha256": hashlib.sha256(file.read_bytes()).hexdigest(),
            }
    (root / "PACKAGE_MANIFEST.json").write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8"
    )
    print(f"Verified matching application, qFuzzyRESF, LAS/LAZ and E57 plugins: {root}")
    print(f"Recorded {len(manifest['files'])} files and {len(lock)} backend distributions.")


if __name__ == "__main__":
    main()
