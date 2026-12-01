#!/usr/bin/env bash
# Single-command builder for the Option 4 Dual Showcase Pipeline:
#   1. Builds hyprshaders-transitions.so, test_timeline, and headless EGL render_showcase
#   2. Runs unit + EffectRegistry consistency tests
#   3. Generates desktop fixtures (auto-using your active awww wallpaper)
#   4. Renders static 60fps .webm loops, 5-frame -strip.png filmstrips, posters,
#      and exports docs/showcase/manifest.json (with verbatim C++ GLSL ES 3.00 shaders)
#   5. Optionally serves docs/showcase/ locally for instant interactive WebGL2 review
#
# Usage:
#   ./scripts/build-showcase.sh                    # Full build + render all 22 effects
#   ./scripts/build-showcase.sh --serve            # Build + render + start local HTTP server
#   ./scripts/build-showcase.sh --manifest-only    # Fast manifest + GLSL export only (no video re-render)
#   ./scripts/build-showcase.sh --filter open      # Render only one category/id (e.g. window-open, warp-bloom)
#   ./scripts/build-showcase.sh --refresh-fixtures # Force regenerate fixtures from active wallpaper
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/plugins/hyprshaders-transitions/build"
SHOWCASE_DIR="${ROOT_DIR}/docs/showcase"
FIXTURES_DIR="${SHOWCASE_DIR}/fixtures"

SERVE=0
REFRESH_FIXTURES=0
RENDER_ARGS=()
PORT=8765

while [ $# -gt 0 ]; do
    case "$1" in
        --serve) SERVE=1; shift ;;
        --port) PORT="${2:-8765}"; shift 2 ;;
        --refresh-fixtures) REFRESH_FIXTURES=1; shift ;;
        --manifest-only) RENDER_ARGS+=("--manifest-only"); shift ;;
        --no-video) RENDER_ARGS+=("--no-video"); shift ;;
        --filter) RENDER_ARGS+=("--filter" "${2:-all}"); shift 2 ;;
        --fps) RENDER_ARGS+=("--fps" "${2:-60}"); shift 2 ;;
        -h|--help)
            sed -n '2,16p' "$0"
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 2
            ;;
    esac
done

echo "==> 1/4 Building plugin + test_timeline + headless EGL render_showcase..."
"${ROOT_DIR}/scripts/build-plugin.sh"

echo ""
echo "==> 2/4 Running timeline & EffectRegistry tests..."
"${BUILD_DIR}/test_timeline"

echo ""
echo "==> 3/4 Ensuring desktop scene fixtures..."
if [ "$REFRESH_FIXTURES" -eq 1 ] || [ ! -f "${FIXTURES_DIR}/workspace_a.png" ]; then
    python3 "${ROOT_DIR}/scripts/generate-fixtures.py" --out "${FIXTURES_DIR}"
else
    echo "[fixtures] Using existing fixtures in ${FIXTURES_DIR} (pass --refresh-fixtures to regenerate)"
fi

echo ""
echo "==> 4/4 Rendering static showcase assets & exporting WebGL2 manifest..."
"${BUILD_DIR}/render_showcase" --fixtures "${FIXTURES_DIR}" --out "${SHOWCASE_DIR}" "${RENDER_ARGS[@]}"

echo ""
echo "=================================================================="
echo " Showcase Ready!"
echo "   Interactive WebGL2 Studio : ${SHOWCASE_DIR}/index.html"
echo "   Static Assets + Manifest  : ${SHOWCASE_DIR}/manifest.json"
echo "   Serve locally             : python3 -m http.server ${PORT} --directory \"${SHOWCASE_DIR}\""
echo "=================================================================="

if [ "$SERVE" -eq 1 ]; then
    echo "Serving at http://127.0.0.1:${PORT}/  (Ctrl+C to stop)"
    exec python3 -m http.server "${PORT}" --bind 127.0.0.1 --directory "${SHOWCASE_DIR}"
fi
