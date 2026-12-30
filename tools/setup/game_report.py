# SPDX-License-Identifier: GPL-3.0-or-later
"""One F1 preview, one optional send. The preview and upload share an immutable snapshot."""
import base64
import gzip
import http.client
import json
import os
from pathlib import Path
import re
import ssl
import stat
import sys

MIB = 1024 * 1024
PLAY = re.compile(r"play-\d{8}-\d{6}\.log", re.ASCII)
MARK = re.compile(rb"F8: BUG MARK reports/marks/(mark-\d{8}-\d{6}) ")
HOST = "puddz.org"
ROUTE = "/aionios-reports/v1/reports"
TITLES = ("Game issue", "Crash on previous launch", "Steam button / overlay crash",
          "Graphics", "Sound", "Controls", "Performance")
SENSITIVE = re.compile(
    r"(?i)(?:[a-z]:[\\/]|\\\\|(?:^|[\s=\"'(:])/(?=[^\s/])|https?://|@[\w.-]+\.[\w.-]+"
    r"|\b(?:\d{1,3}\.){3}\d{1,3}\b|(?:[0-9a-f]{0,4}:){2,}[0-9a-f]+|"
    r"\b(?:authorization|bearer|password|passwd|cookie|secret|token|api[_-]?key)\b"
    r"|(?:gh[pousr]_|github_pat_)\w+|\b7656119\d{10}\b)"
)


def redact(text):
    # Drop whole sensitive lines, including paths with spaces. Never pass terminal control codes.
    text = re.sub(r"[\x00-\x08\x0b-\x1f\x7f\u200b-\u200f\u202a-\u202e\u2060-\u206f\ufeff]", "", text)
    user = os.environ.get("USERNAME" if os.name == "nt" else "USER", "")
    if len(user) >= 3:
        text = re.sub(re.escape(user), "[user]", text, flags=re.I)
    return "\n".join("[private line removed]" if SENSITIVE.search(line) else line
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
    if flags & 12:
        if not mark or not flags & 2:
            raise ValueError("mark")
        if flags & 4:
            data["markText"] = redact(read_file(mark.with_suffix(".txt"), 512 * 1024).decode("utf-8", "replace"))
            manifest.append("F8 / " + mark.name + ".txt")
            preview += ["--- " + mark.name + ".txt ---", data["markText"]]
        if flags & 8:
            png = read_file(mark.with_suffix(".png"), 3 * MIB, False)
            if not png.startswith(b"\x89PNG\r\n\x1a\n") or not png.endswith(b"IEND\xaeB\x60\x82"):
                raise ValueError("image")
            data["screenshotConsent"] = True
            data["screenshotPng"] = base64.b64encode(png).decode("ascii")
            manifest.append("F8 / %s.png (%d bytes)" % (mark.name, len(png)))
    if len(data["description"].encode()) > 4096:
        raise ValueError("size")
    raw = json.dumps(data, ensure_ascii=False, separators=(",", ":")).encode()
    body = gzip.compress(raw, compresslevel=3)
    display = ("\n".join(manifest) + "\n\n" + "\n\n".join(preview)).encode()
    if len(body) > 5*MIB or len(raw) > 12*MIB or len(display) > 5*MIB:
        raise ValueError("size")
    return display, body


def send(body):
    # Fixed endpoint. No redirects, local proxy settings, cookies, or automatic retries.
    conn = http.client.HTTPSConnection(HOST, timeout=20, context=ssl.create_default_context())
    try:
        conn.request("POST", ROUTE, body, {"Content-Type": "application/json", "Content-Encoding": "gzip"})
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
