#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BIN="$ROOT_DIR/build/NominalGain_artefacts/Release/Standalone/NominalGain"

if [[ ! -x "$BIN" ]]; then
    "$ROOT_DIR/build.sh"
fi

exec "$BIN" "$@"
