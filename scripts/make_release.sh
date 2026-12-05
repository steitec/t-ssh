#!/bin/sh
# Builds a release image for T-Boot: release-<tag>/t-ssh-<tag>-app.bin + SHA256SUMS
# Usage: scripts/make_release.sh v0.1.0   (in a git checkout the tag is built in a temporary worktree)
set -e
TAG="$1"
[ -n "$TAG" ] || { echo "usage: $0 vX.Y.Z" >&2; exit 1; }
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PIO="${PIO:-$HOME/.platformio/penv/bin/pio}"
OUT="$ROOT/release-$TAG"

if git -C "$ROOT" rev-parse --git-dir >/dev/null 2>&1 && git -C "$ROOT" rev-parse "$TAG" >/dev/null 2>&1; then
    WT="$(mktemp -d)"
    trap 'git -C "$ROOT" worktree remove --force "$WT"' EXIT
    git -C "$ROOT" worktree add --detach "$WT" "$TAG"
    SRC="$WT"
else
    echo "note: no git tag $TAG, building the working tree" >&2
    SRC="$ROOT"
fi

"$PIO" run -d "$SRC" -e t-deck
mkdir -p "$OUT"
cp "$SRC/.pio/build/t-deck/firmware.bin" "$OUT/t-ssh-$TAG-app.bin"
(cd "$OUT" && sha256sum "t-ssh-$TAG-app.bin" > SHA256SUMS)
cat "$OUT/SHA256SUMS"
