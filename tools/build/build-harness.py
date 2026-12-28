#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Stage the pinned Ryubing sources (if missing) and publish the shader harness for a release.

    python tools/build/build-harness.py --out work/harness [--rid linux-x64] [--dotnet /path/to/dotnet]

The harness is the repository's own harness code (third_party/fefw-recomp/tools/shaders/harness) linked with
Ryujinx's MIT translator. The source archive is pinned in tools/setup/deps.lock.json; the staged directory is
git-ignored. Needs a .NET 10 SDK on PATH or via --dotnet. No game data is involved.
"""
import argparse
import hashlib
import json
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
RYUBING_DEST = REPO / "third_party" / "fefw-recomp" / "tools" / "shaders" / "third_party" / "ryubing"
LOCK = REPO / "tools" / "setup" / "deps.lock.json"


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def ryubing_archive(entry, downloads):
    # Keep previously verified downloads usable offline. The upstream archive
    # endpoint is gone. Git can reproduce the tar, but gzip varies by platform.
    legacy = downloads / "ryubing.tar.gz"
    if legacy.is_file() and sha256(legacy) == entry["legacy_gzip_sha256"]:
        return legacy
    cache = downloads / "ryubing.tar"
    if cache.is_file() and sha256(cache) == entry["sha256"]:
        return cache
    downloads.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=downloads) as tmp:
        archive = Path(tmp).resolve() / "source.tar"
        git = ["git", "-C", tmp]
        subprocess.run(git + ["init", "--quiet", "--bare"], check=True)
        subprocess.run(git + ["fetch", "--no-tags", "--depth=1", entry["url"], entry["commit"]],
                       check=True, timeout=180)
        subprocess.run(git + ["-c", "tar.umask=0002", "archive", "--format=tar", "--prefix=ryubing/",
                              "-o", str(archive), entry["commit"]], check=True)
        if sha256(archive) != entry["sha256"]:
            raise SystemExit("checksum mismatch for the Ryubing archive")
        archive.replace(cache)
    return cache


def stage_ryubing():
    if (RYUBING_DEST / "src" / "Ryujinx.Common").is_dir():
        return
    lock = json.loads(LOCK.read_text(encoding="utf-8"))
    entry = next(s for s in lock["sources"] if s["name"] == "ryubing")
    cache = ryubing_archive(entry, REPO / "work" / "dl")
    with tempfile.TemporaryDirectory() as tmp:
        with tarfile.open(cache, "r:*") as t:
            t.extractall(tmp, filter="data")
        roots = [p for p in Path(tmp).iterdir() if (p / "src" / "Ryujinx.Common").is_dir()]
        if not roots:
            raise SystemExit("the Ryubing archive has no src/Ryujinx.Common")
        root = roots[0]
        dest = RYUBING_DEST
        if dest.exists():
            shutil.rmtree(dest)
        for part in ("Ryujinx.Common", "Spv.Generator", "Ryujinx.Graphics.Shader"):
            shutil.copytree(root / "src" / part, dest / "src" / part,
                            ignore=shutil.ignore_patterns("obj", "bin"))
        for f in ("Directory.Build.props", "Directory.Packages.props", "global.json", "nuget.config", "LICENSE.txt"):
            src = root / f
            if src.is_file():
                dest.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, dest / f)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", default=str(REPO / "work" / "harness"))
    ap.add_argument("--rid", default="linux-x64")
    ap.add_argument("--dotnet", default="dotnet")
    ap.add_argument("--stage-only", action="store_true", help="prepare sources for the Windows publish step")
    a = ap.parse_args(argv)
    stage_ryubing()
    if a.stage_only:
        return 0
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    proj = REPO / "third_party" / "fefw-recomp" / "tools" / "shaders" / "harness" / "SpirvHarness.csproj"
    cmd = [a.dotnet, "publish", str(proj), "-c", "Release", "-r", a.rid, "--self-contained", "true",
           "-p:PublishSingleFile=false", "-p:DebugType=none", "-p:DebugSymbols=false",
           "-p:ContinuousIntegrationBuild=true", "-p:Deterministic=true", "-o", str(out)]
    print("run:", " ".join(cmd))
    r = subprocess.run(cmd)
    if r.returncode != 0:
        raise SystemExit("dotnet publish failed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
