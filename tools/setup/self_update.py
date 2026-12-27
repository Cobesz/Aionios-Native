# SPDX-License-Identifier: GPL-3.0-or-later
"""Looks for a newer release on GitHub and gets one ready beside the installed files.

This half only reads the network and fills <release folder>/.aionios-update/new. The launcher
(launcher/src-tauri/src/update.rs) puts the files in place once this program has ended, because its own Python and
scripts are among them. Nothing about the player or the PC is sent: it asks GitHub for the project's latest release.
"""
import hashlib
import json
import re
import shutil
import urllib.request
import zipfile
from pathlib import Path

API = "https://api.github.com/repos/%s/releases/latest"
DOWNLOAD = "https://github.com/%s/releases/download/%s/%s"
PAGE = "https://github.com/%s/releases/tag/%s"
FOLDER = ".aionios-update"
READY = "READY"                         # written last, holds the version: the folder is whole
NEEDED = ("Aionios.exe", "version.txt", "recomplauncher.json", "engine/xc3_setup.py",
          "runtime/xc3_rt.dll", "tools/python/python.exe")
SIZE_LIMIT = 1 << 30                    # far above any release so far (37 MB): a wrong file does not fill the disk
UNPACKED_LIMIT = 4 << 30


class UpdateError(Exception):
    """Something to tell the player, in words."""


def version_of(text):
    """(0, 1, 138) from "0.1.138" or "v0.1.138", else None."""
    m = re.fullmatch(r"v?(\d{1,6})\.(\d{1,6})\.(\d{1,6})", (text or "").strip())
    return tuple(int(x) for x in m.groups()) if m else None


def installed(app):
    """The version of the release in `app` as text."""
    try:
        text = (app / "version.txt").read_text(encoding="ascii").strip()
    except (OSError, ValueError):
        text = ""
    if not version_of(text):
        raise UpdateError("this folder is not an unpacked release (no version.txt)")
    return text


def project(app):
    """owner/name of the project, from the manifest beside the program."""
    try:
        repo = json.loads((app / "recomplauncher.json").read_text(encoding="utf-8")).get("repo")
    except (OSError, ValueError, AttributeError):
        repo = None
    if not isinstance(repo, str) or not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo):
        raise UpdateError("recomplauncher.json does not name the project")
    return repo


def _open(url, timeout):
    return urllib.request.urlopen(urllib.request.Request(url, headers={
        "User-Agent": "aionios-setup", "Accept": "application/vnd.github+json, */*"}), timeout=timeout)


def check(app):
    """What the launcher shows: the installed version, the latest one, and whether that is newer."""
    have, repo = installed(app), project(app)
    try:
        with _open(API % repo, 15) as resp:
            rel = json.loads(resp.read(8 << 20))
    except (OSError, ValueError) as e:
        raise UpdateError("GitHub could not be asked for the latest release (%s)" % e)
    tag = rel.get("tag_name") if isinstance(rel, dict) else None
    new = version_of(tag)
    if not new:
        raise UpdateError("GitHub's answer names no release")
    latest = "%d.%d.%d" % new
    out = {"current": have, "latest": latest, "newer": new > version_of(have), "page": PAGE % (repo, tag)}
    name = "Aionios-Native-v%s-Windows-x64.zip" % latest
    for asset in rel.get("assets") or []:
        if asset.get("name") != name:
            continue
        digest = re.fullmatch(r"sha256:([0-9a-f]{64})", asset.get("digest") or "")
        size = asset.get("size")
        if digest and isinstance(size, int) and 0 < size <= SIZE_LIMIT:
            out.update(size=size, sha256=digest.group(1), url=DOWNLOAD % (repo, tag, name))
    return out


def _unpack(zip_path, dest, progress):
    """The release's one folder, without that folder, into `dest`."""
    with zipfile.ZipFile(zip_path) as z:
        items = [i for i in z.infolist() if not i.is_dir()]
        tops = {i.filename.split("/", 1)[0] for i in items}
        if len(tops) != 1 or sum(i.file_size for i in items) > UNPACKED_LIMIT:
            raise UpdateError("the download is not laid out as a release")
        for n, i in enumerate(items):
            parts = i.filename.split("/")[1:]
            if not parts or any(p in ("", ".", "..") or re.search(r'[\\:*?"<>|\x00-\x1f]', p) for p in parts) \
                    or parts[0].lower() in (FOLDER, "recompdata"):
                raise UpdateError("the download holds a file that does not belong in a release: %r" % i.filename)
            dst = dest.joinpath(*parts)
            dst.parent.mkdir(parents=True, exist_ok=True)
            with z.open(i) as fi, open(dst, "wb") as fo:
                shutil.copyfileobj(fi, fo, 1 << 20)
            progress(n / len(items))


def fetch(app, report):
    """Downloads the latest release when it is newer, checks it and unpacks it. report(fraction, text).
    Returns the version that is ready, or None when there is nothing newer."""
    found = check(app)
    if not found["newer"]:
        return None
    if "url" not in found:
        raise UpdateError("version %s has no download this program can check. Get it from the release page"
                          % found["latest"])
    room = app / FOLDER
    part = room / "release.zip"
    # Files of this install that an update cut off left there must not be lost: the next start puts them back.
    if (room / "old").is_dir() and not (room / "swapped").is_file():
        raise UpdateError("the last update was cut off. Close this window, open Aionios.exe again and try once more")
    shutil.rmtree(room, ignore_errors=True)
    if room.exists():
        raise UpdateError("%s is in use. Close other Aionios windows and try again" % room)
    try:
        room.mkdir()
        h, got, size = hashlib.sha256(), 0, found["size"]
        with _open(found["url"], 60) as resp, open(part, "wb") as fo:
            while got <= size:          # never more than the file that is meant
                chunk = resp.read(1 << 18)
                if not chunk:
                    break
                fo.write(chunk)
                h.update(chunk)
                got += len(chunk)
                report(0.8 * min(1.0, got / size), "Downloading version %s (%.0f of %.0f MB)"
                       % (found["latest"], got / 1e6, size / 1e6))
        if got != size or h.hexdigest() != found["sha256"]:
            raise UpdateError("the download does not match its checksum; nothing was changed. Try again")
        new = room / "new"
        _unpack(part, new, lambda f: report(0.8 + 0.19 * f, "Unpacking version %s" % found["latest"]))
        missing = [n for n in NEEDED if not (new / n).is_file()]
        if missing or installed(new) != found["latest"]:
            raise UpdateError("the download is not a complete release; nothing was changed")
        part.unlink()
        (room / READY).write_text(found["latest"], encoding="ascii")
    except (OSError, zipfile.BadZipFile, UpdateError) as e:
        shutil.rmtree(room, ignore_errors=True)
        if isinstance(e, UpdateError):
            raise
        raise UpdateError("the update could not be fetched: %s" % e)
    return found["latest"]
