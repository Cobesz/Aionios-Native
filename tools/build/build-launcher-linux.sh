#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Build the Linux Tauri launcher (Aionios) with builder paths stripped from panic messages.
#   bash tools/build/build-launcher-linux.sh [appdir]
set -euo pipefail
repo="$(cd "$(dirname "$0")/../.." && pwd)"
appdir="$(cd "${1:-$repo}" && pwd)"
python3 "$repo/tools/build/gen_launcher_manifest.py"
cargo_home="${CARGO_HOME:-$HOME/.cargo}"
rustup_home="${RUSTUP_HOME:-$HOME/.rustup}"
# CARGO_ENCODED_RUSTFLAGS uses 0x1f between flags, so paths with spaces survive.
export CARGO_ENCODED_RUSTFLAGS
CARGO_ENCODED_RUSTFLAGS="$(printf '%s\037%s\037%s\037%s' \
    "--remap-path-prefix=$cargo_home=cargo" \
    "--remap-path-prefix=$rustup_home=rustup" \
    "--remap-path-prefix=$repo=aionios" \
    "--remap-path-prefix=$HOME=home")"
cd "$repo/launcher"
[ -d node_modules ] || npm ci
npm run tauri build -- --no-bundle
echo "Aionios: $repo/launcher/src-tauri/target/release/Aionios"
