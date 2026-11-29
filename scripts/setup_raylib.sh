#!/usr/bin/env bash
# Fetches raylib 5.5 into external/raylib (used by the Makefile).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="$ROOT/external/raylib"
if [ -f "$DEST/src/raylib.h" ]; then echo "raylib already present in $DEST"; exit 0; fi
mkdir -p "$ROOT/external"
git clone --depth 1 --branch 5.5 https://github.com/raysan5/raylib.git "$DEST"
echo "raylib 5.5 ready in $DEST"
