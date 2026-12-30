# SPDX-License-Identifier: GPL-3.0-or-later
"""Refuse a release that carries the builder's own details.

    python tools/build/check_package_private.py <package folder> [--needle TEXT ...]

Searches every file in the folder (binaries included, as ASCII/UTF-8 and UTF-16LE, case-insensitive) for:
the user profile folder, the user name, the checkout folder and its parent, and the git user.email - plus any
--needle given. Public identifiers include the declared report domain in the helper and disclosure, and the "repo" value of the package's
recomplauncher.json (owner/name of the project's repository), which can hold the same word as the user name. Compilers record such paths in assert messages, panic messages and debug-file references, so a
clean source tree is not enough. Exit 1 and a list of hits when anything is found.
"""
import argparse
import json
import os
import subprocess
import sys


def needles(repo, extra):
    out = set(extra)
    prof = os.environ.get("USERPROFILE", "")
    user = os.environ.get("USERNAME", "")
    if prof:
        out.add(prof)
    if len(user) >= 4:                      # a very short name would match ordinary text
        out.add(user)
    for d in (repo, os.path.dirname(repo)):
        if len(d) > 3:                      # not a bare drive root
            out.add(d)
    try:
        mail = subprocess.run(["git", "-C", repo, "config", "user.email"], capture_output=True, text=True).stdout.strip()
        if mail:
            out.add(mail)
    except OSError:
        pass
    pats = set()
    for n in out:
        for v in {n, n.replace("\\", "/")}:
            pats.add(v.lower().encode("utf-8"))
            pats.add(v.lower().encode("utf-16-le"))
    return sorted(out), sorted(pats, key=len, reverse=True)


def declared_repo(manifest):
    """The manifest's "repo" value as the bytes to leave out of the search, or None."""
    try:
        with open(manifest, encoding="utf-8") as fh:
            repo = json.load(fh).get("repo")
    except (OSError, ValueError):
        return None
    return repo.lower().encode("utf-8") if isinstance(repo, str) and repo else None


def outside_report_domain(rel, data):
    """Mask only the public DNS label at the three declared sites for the username check."""
    rel = rel.replace(os.sep, "/")
    if rel in ("engine/game_report.py", "usr/share/aionios/engine/game_report.py"):
        sites = [b'host = "puddz.org"']
    elif rel in ("runtime/xc3_rt.dll", "usr/share/aionios/runtime/libxc3_rt.so"):
        sites = [b"private inbox at puddz.org. reports expire after 7 days.",
                 "仅点击发送才会上传至 puddz.org 的项目维护者私人收件箱".encode()]
    else:
        return data
    for site in sites:
        data = data.replace(site, site.replace(b"puddz.org", b"<domain>"), 1)
    return data


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("folder")
    ap.add_argument("--needle", action="append", default=[])
    a = ap.parse_args()
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    names, pats = needles(repo, a.needle)
    manifest = os.path.normcase(os.path.join(a.folder, "recomplauncher.json"))
    public = declared_repo(manifest)
    hits = []
    for root, _, files in os.walk(a.folder):
        for f in files:
            p = os.path.join(root, f)
            with open(p, "rb") as fh:
                data = fh.read().lower()
            if public and os.path.normcase(p) == manifest:
                data = data.replace(public, b"")
            found = [x for x in pats if x in data]
            if (b"puddz" in found and os.environ.get("USERNAME", "").lower() == "puddz"
                    and "puddz" not in [n.lower() for n in a.needle]
                    and b"puddz" not in outside_report_domain(os.path.relpath(p, a.folder), data)):
                found.remove(b"puddz")
            if found:
                hits.append((os.path.relpath(p, a.folder), len(found)))
    if hits:
        print("private details found in the package (searched for %d strings):" % len(names))
        for p, n in hits[:50]:
            print("  %s (%d pattern(s))" % (p, n))
        if len(hits) > 50:
            print("  ... and %d more file(s)" % (len(hits) - 50))
        return 1
    print("no private details in the package (%d strings checked)" % len(names))
    return 0


if __name__ == "__main__":
    sys.exit(main())
