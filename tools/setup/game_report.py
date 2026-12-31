# SPDX-License-Identifier: GPL-3.0-or-later
"""One F1 preview, one optional send. The preview and upload share an immutable snapshot."""
import base64
import gzip
import hashlib
import http.client
import io
import ipaddress
import json
import os
from pathlib import Path
import re
import ssl
import stat
import sys

MIB = 1024 * 1024
# The inbox takes the same: 12 MiB of picture, 16 MiB compressed, 24 MiB unpacked (what its virus scanner reads in one piece).
PICTURE = 12 * MIB
PLAY = re.compile(r"play-\d{8}-\d{6}\.log", re.ASCII)
MARK = re.compile(rb"F8: BUG MARK reports/marks/(mark-\d{8}-\d{6}) ")
HOST = "puddz.org"
ROUTE = "/aionios-reports/v1/reports"
TITLES = ("Game issue", "Crash on previous launch", "Steam button / overlay crash",
          "Graphics", "Sound", "Controls", "Performance")
SENSITIVE = re.compile(
    r"(?i)(?:[a-z]:[\\/]|\\\\|(?:^|[\s=\"'(:])/(?=[^\s/])|https?://|@[\w.-]+\.[\w.-]+"
    r"|\b(?:\d{1,3}\.){3}\d{1,3}\b|"
    r"\b(?:authorization|bearer|password|passwd|cookie|secret|token|api[_-]?key)\b"
    r"|(?:gh[pousr]_|github_pat_)\w+|\b7656119\d{10}\b)"
)


COUNTER = re.compile(r"(?<=\] report: )@\d+\.\d+(?=\s|$)", re.ASCII)
IPV6 = re.compile(r"(?<![\w:])[a-fA-F0-9:]{2,}(?![\w:])")


def private_line(line):
    # Exempt only the numeric log counter. Still check everything else on that line.
    if SENSITIVE.search(COUNTER.sub("", line)):
        return True
    if line.count(":") >= 2:
        for token in IPV6.findall(line):
            if token.count(":") < 2:
                continue
            try:
                ipaddress.IPv6Address(token)
                return True
            except ValueError:
                pass  # C++ scopes and timestamps can also contain multiple colons.
    return False


def build_details(root):
    """Hash only fixed package components. No game files or generated executables."""
    platform = "Windows" if os.name == "nt" else "Linux"
    version = read_file(root / "version.txt", 64, False).decode("ascii").strip()
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        raise ValueError("version")
    runtime = "runtime/xc3_rt.dll" if os.name == "nt" else "runtime/libxc3_rt.so"
    digest = hashlib.sha256(b"aionios-report-v1\n")
    for name in ("engine/game_report.py", "engine/xc3_setup.py", runtime):
        path = root / name
        info = path.lstat()
        if not stat.S_ISREG(info.st_mode) or info.st_size > 256*MIB or path.resolve() != path:
            raise ValueError("component")
        component = hashlib.sha256()
        with path.open("rb") as f:
            if not os.path.samestat(info, os.fstat(f.fileno())):
                raise ValueError("component")
            for chunk in iter(lambda: f.read(MIB), b""):
                component.update(chunk)
        digest.update(name.encode("ascii") + b"\0" + component.digest())
    return {"version": version, "platform": platform, "fingerprint": digest.hexdigest()}


def redact(text):
    # Drop whole sensitive lines, including paths with spaces. Never pass terminal control codes.
    text = re.sub(r"[\x00-\x08\x0b-\x1f\x7f-\x9f\u200b-\u200f\u202a-\u202e\u2060-\u206f\ufeff\U000e0000-\U000e007f]", "", text)
    user = os.environ.get("USERNAME" if os.name == "nt" else "USER", "")
    if len(user) >= 3:
        text = re.sub(re.escape(user), "[user]", text, flags=re.I)
    return "\n".join("[private line removed]" if private_line(line) else line
                     for line in text.splitlines())


def read_file(path, limit, tail=True):
    # No arbitrary paths, links, devices or excessive reads, including in modified installs.
    info = path.lstat()
    if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or path.resolve() != path:
        raise ValueError("unsafe")
    with path.open("rb") as f:
        opened = os.fstat(f.fileno())
        if not os.path.samestat(info, opened):
            raise ValueError("changed")
        if opened.st_size <= limit:
            return f.read(limit)
        if not tail:
            raise ValueError("size")
        head = f.read(limit // 4).rpartition(b"\n")[0]
        f.seek(-3 * limit // 4, 2)
        return head + b"\n[... middle omitted for size ...]\n" + f.read(limit).partition(b"\n")[2]


def prepare(root, current, previous, flags, category, note):
    root = root.resolve()
    data = {"consent": True, "title": TITLES[category], "description": redact(note)}
    preview = [data["title"], data["description"] or "(no note)"]
    manifest = []
    if not PLAY.fullmatch(current) or previous == current:
        raise ValueError("launch")
    mark = None
    for bit, field, name in ((1, "previousLog", previous), (2, "currentLog", current)):
        if not flags & bit:
            continue
        if not PLAY.fullmatch(name):
            raise ValueError("missing")
        raw = read_file(root / "logs" / name, 1500 * 1024)
        if bit == 2:
            marks = MARK.findall(raw)
            if marks:
                mark = root / "reports" / "marks" / marks[-1].decode("ascii")
        text = redact(raw.decode("utf-8", "replace"))
        if not text.strip():
            raise ValueError("empty")
        data[field] = text
        manifest.append(field + " / " + name)
        preview += ["--- " + field + " / " + name + " ---", text]
    if not flags & 3:
        raise ValueError("missing")
    if flags & 16:
        details = build_details(Path(__file__).resolve().parents[1])
        data.update(details)
        manifest.extend(key + " / " + value for key, value in details.items())
    if flags & 12:
        if not mark or not flags & 2:
            raise ValueError("mark")
        if flags & 4:
            data["markText"] = redact(read_file(mark.with_suffix(".txt"), 512 * 1024).decode("utf-8", "replace"))
            manifest.append("F8 / " + mark.name + ".txt")
            preview += ["--- " + mark.name + ".txt ---", data["markText"]]
        if flags & 8:
            picture = mark.with_suffix(".png")
            if picture.lstat().st_size > PICTURE:   # F8 leaves a half size copy beside one that is too large, as at 4K
                picture = mark.with_suffix(".small.png")
            png = read_file(picture, PICTURE, False)
            if not png.startswith(b"\x89PNG\r\n\x1a\n") or not png.endswith(b"IEND\xaeB\x60\x82"):
                raise ValueError("image")
            data["screenshotConsent"] = True
            data["screenshotPng"] = base64.b64encode(png).decode("ascii")
            manifest.append("F8 / %s (%d bytes)" % (picture.name, len(png)))
    if len(data["description"].encode()) > 4096:
        raise ValueError("size")
    raw = json.dumps(data, ensure_ascii=False, separators=(",", ":")).encode()
    body = gzip.compress(raw, compresslevel=3)
    display = ("\n".join(manifest) + "\n\n" + "\n\n".join(preview)).encode()
    if len(body) > 16*MIB or len(raw) > 24*MIB or len(display) > 5*MIB:
        raise ValueError("size")
    return display, body


def send(body):
    # Fixed endpoint. No redirects, local proxy settings, cookies, or automatic retries.
    # The timeout holds for each block, so a slow line has time for a large report.
    conn = http.client.HTTPSConnection(HOST, timeout=60, context=ssl.create_default_context(), blocksize=65536)
    try:
        conn.request("POST", ROUTE, io.BytesIO(body), {"Content-Type": "application/json", "Content-Encoding": "gzip",
                                                       "Content-Length": str(len(body))})
        response = conn.getresponse()
        if response.status != 201:
            return "error " + str(response.status)
        receipt = json.loads(response.read(256))["id"]
        return "sent " + receipt if re.fullmatch("[a-f0-9]{32}", receipt) else "error receipt"
    finally:
        conn.close()


def run(inp, out):
    line = inp.readline(2048)
    if not line.endswith(b"\n"):
        return
    flags, category, note = line[:-1].decode().split(" ", 2)
    try:
        preview, body = prepare(Path.cwd(), os.environ["AIONIOS_LOG_NOW"], os.environ.get("AIONIOS_LOG_PREV", ""),
                                int(flags), int(category), note)
    except (ValueError, OSError) as exc:
        reason = str(exc) if str(exc) in ("mark", "size", "image", "missing", "empty") else "prepare"
        out.write(b"error " + reason.encode() + b"\0")
        return
    out.write(b"review " + preview + b"\0")
    out.flush()
    if inp.readline(8) == b"SEND\n":
        out.write(send(body).encode() + b"\0")


if __name__ == "__main__":
    try:
        run(sys.stdin.buffer, sys.stdout.buffer)
    except Exception:
        sys.stdout.buffer.write(b"error unavailable\0")
