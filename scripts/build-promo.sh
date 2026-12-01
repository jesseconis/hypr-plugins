#!/usr/bin/env bash
# Reproducible code-driven promo video builder for hyprshaders-transitions.
#
# Automatically stitches every effect in plugins/hyprshaders-transitions/src/EffectRegistry.hpp (1/N .. N/N)
# into a single crisp 60fps H.264 MP4 with native resolution rendering (no cropping!),
# intro/outro cards, and a frosted-glass bottom-right HUD overlay showing:
#   Category · Effect Name · Config Key · Counter (e.g. 07 / 20)
#
# Defaults to native 9:16 portrait (1080x1920@60fps) optimized for TikTok / Reels /
# YouTube Shorts using dedicated vertical stacked desktop fixtures.
#
# Usage:
#   ./scripts/build-promo.sh                       # Native 1080x1920 portrait promo (all effects)
#   ./scripts/build-promo.sh --landscape           # Native 1280x720 landscape promo (all effects)
#   ./scripts/build-promo.sh --tier top-level      # Top-level actions only
#   ./scripts/build-promo.sh --filter window-close # Single category cut
#   ./scripts/build-promo.sh --refresh-fixtures    # Regenerate fixtures from current wallpaper
#   ./scripts/build-promo.sh --out path/to/out.mp4 # Custom output MP4 path
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/plugins/hyprshaders-transitions/build"
SHOWCASE_DIR="${ROOT_DIR}/docs/showcase"
PROMO_DIR="${SHOWCASE_DIR}/promo"

PORTRAIT=1
TIER="all"
FILTER="all"
REFRESH_FIXTURES=0
NO_INTRO=0
FPS=60
OUT_MP4=""
SAVE_PREVIEW=""

while [ $# -gt 0 ]; do
    case "$1" in
        --portrait) PORTRAIT=1; shift ;;
        --landscape) PORTRAIT=0; shift ;;
        --tier) TIER="${2:-all}"; shift 2 ;;
        --filter) FILTER="${2:-all}"; shift 2 ;;
        --fps) FPS="${2:-60}"; shift 2 ;;
        --refresh-fixtures) REFRESH_FIXTURES=1; shift ;;
        --no-intro) NO_INTRO=1; shift ;;
        --out) OUT_MP4="${2:-}"; shift 2 ;;
        --save-preview) SAVE_PREVIEW="${2:-}"; shift 2 ;;
        -h|--help)
            sed -n '2,20p' "$0"
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 2
            ;;
    esac
done

if [ "$PORTRAIT" -eq 1 ]; then
    FIXTURES_DIR="${SHOWCASE_DIR}/fixtures-portrait"
    HUD_DIR="${PROMO_DIR}/huds-portrait"
    DEFAULT_OUT="${PROMO_DIR}/hyprshaders-promo-portrait.mp4"
    ASPECT_FLAG=("--portrait")
else
    FIXTURES_DIR="${SHOWCASE_DIR}/fixtures"
    HUD_DIR="${PROMO_DIR}/huds-landscape"
    DEFAULT_OUT="${PROMO_DIR}/hyprshaders-promo-landscape.mp4"
    ASPECT_FLAG=()
fi
OUT_MP4="${OUT_MP4:-$DEFAULT_OUT}"

echo "==> 1/4 Building render_showcase & refreshing manifest.json..."
"${ROOT_DIR}/scripts/build-plugin.sh" >/dev/null
"${BUILD_DIR}/test_timeline"
"${BUILD_DIR}/render_showcase" --out "${SHOWCASE_DIR}" --manifest-only

echo ""
echo "==> 2/4 Ensuring native $([ "$PORTRAIT" -eq 1 ] && echo "1080x1920 portrait" || echo "1280x720 landscape") fixtures..."
if [ "$REFRESH_FIXTURES" -eq 1 ] || [ ! -f "${FIXTURES_DIR}/workspace_a.png" ]; then
    python3 "${ROOT_DIR}/scripts/generate-fixtures.py" --out "${FIXTURES_DIR}" "${ASPECT_FLAG[@]}"
else
    echo "[fixtures] Using existing fixtures in ${FIXTURES_DIR}"
fi

echo ""
echo "==> 3/4 Generating dynamic glassmorphic bottom-right HUD overlays & title cards..."
rm -rf "${HUD_DIR}"
python3 "${ROOT_DIR}/scripts/generate-promo-overlays.py" \
    --manifest "${SHOWCASE_DIR}/manifest.json" \
    --fixtures "${FIXTURES_DIR}" \
    --out "${HUD_DIR}" \
    --tier "${TIER}" \
    --filter "${FILTER}" \
    "${ASPECT_FLAG[@]}"

echo ""
echo "==> 4/4 Rendering stitched 60fps H.264 promo video via headless EGL/GLES3..."
EXTRA_ARGS=()
[ "$NO_INTRO" -eq 1 ] && EXTRA_ARGS+=("--no-intro")
[ -n "$SAVE_PREVIEW" ] && EXTRA_ARGS+=("--save-preview" "$SAVE_PREVIEW")

"${BUILD_DIR}/render_showcase" \
    --fixtures "${FIXTURES_DIR}" \
    --hud-dir "${HUD_DIR}" \
    --promo-out "${OUT_MP4}" \
    --tier "${TIER}" \
    --filter "${FILTER}" \
    --fps "${FPS}" \
    "${ASPECT_FLAG[@]}" \
    "${EXTRA_ARGS[@]}"

echo ""
echo "=================================================================="
echo " Promo Video Ready: ${OUT_MP4}"
echo " Size: $(du -h "${OUT_MP4}" | awk '{print $1}')"
echo "=================================================================="
