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
import urllib.request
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


def stage_ryubing():
    if (RYUBING_DEST / "src" / "Ryujinx.Common").is_dir():
        return
    lock = json.loads(LOCK.read_text(encoding="utf-8"))
    entry = next(s for s in lock["sources"] if s["name"] == "ryubing")
    cache = REPO / "work" / "dl" / "ryubing.tar.gz"
    cache.parent.mkdir(parents=True, exist_ok=True)
    if not cache.is_file() or sha256(cache) != entry["sha256"]:
        print("fetch:", entry["url"])
        req = urllib.request.Request(entry["url"], headers={"User-Agent": "aionios-build"})
        with urllib.request.urlopen(req, timeout=180) as r, open(cache, "wb") as f:
            shutil.copyfileobj(r, f)
        if sha256(cache) != entry["sha256"]:
            cache.unlink()
            raise SystemExit("checksum mismatch for the Ryubing archive")
    with tempfile.TemporaryDirectory() as tmp:
        with tarfile.open(cache, "r:gz") as t:
            t.extractall(tmp)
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
    a = ap.parse_args(argv)
    stage_ryubing()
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
