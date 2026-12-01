#!/usr/bin/env bash
# Optional helper: captures real desktop screenshots from your live Hyprland
# session via `grim` + `awww` and refreshes docs/showcase/fixtures/ so the
# headless EGL renderer and WebGL2 studio reflect your exact live desktop.
#
# Usage:
#   ./scripts/capture-fixtures.sh               # Re-build fixtures using your active awww wallpaper
#   ./scripts/capture-fixtures.sh --live-ws     # Also capture current workspace as workspace_a.png
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FIX_DIR="${ROOT_DIR}/docs/showcase/fixtures"
mkdir -p "${FIX_DIR}"

LIVE_WS=0
for arg in "$@"; do
    case "$arg" in
        --live-ws) LIVE_WS=1 ;;
        -h|--help)
            sed -n '2,9p' "$0"
            exit 0
            ;;
    esac
done

python3 "${ROOT_DIR}/scripts/generate-fixtures.py" --out "${FIX_DIR}"

if [ "$LIVE_WS" -eq 1 ]; then
    if ! command -v grim >/dev/null 2>&1; then
        echo "grim not found; cannot capture live workspace." >&2
        exit 1
    fi
    TMP_SHOT="$(mktemp /tmp/ht-live-ws.XXXXXX.png)"
    trap 'rm -f "$TMP_SHOT"' EXIT
    grim "$TMP_SHOT"
    python3 - "$TMP_SHOT" "${FIX_DIR}/workspace_a.png" <<'PY'
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert("RGBA")
im = im.resize((1280, 720), Image.Resampling.LANCZOS)
im.save(sys.argv[2])
print("[capture-fixtures] Updated workspace_a.png from live desktop screenshot.")
PY
fi

echo "[capture-fixtures] Fixtures ready in ${FIX_DIR}"
echo "Next: ./scripts/build-showcase.sh to re-render static assets & update the WebGL2 studio."
