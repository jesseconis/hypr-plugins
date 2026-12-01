#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PLUGIN_DIR="${ROOT_DIR}/plugins/hyprshaders-transitions"
BUILD_DIR="${PLUGIN_DIR}/build"

cmake -S "${PLUGIN_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
# Unlink any existing .so before relinking so a live Hyprland session's mmap'd
# inode is never truncated in place.
rm -f "${BUILD_DIR}/hyprshaders-transitions.so"
cmake --build "${BUILD_DIR}" -j

BASE_SO="${BUILD_DIR}/hyprshaders-transitions.so"
HASH="$(sha256sum "${BASE_SO}" | cut -c1-8)"
VERSIONED_SO="${BUILD_DIR}/hyprshaders-transitions-${HASH}.so"
if [ ! -f "${VERSIONED_SO}" ]; then
    TMP_SO="$(mktemp "${BUILD_DIR}/.tmp-build.XXXXXX.so")"
    cp "${BASE_SO}" "${TMP_SO}"
    chmod 0755 "${TMP_SO}"
    mv -f "${TMP_SO}" "${VERSIONED_SO}"
fi

echo ""
echo "Built:  ${BASE_SO}"
echo "Reload: ${VERSIONED_SO} (unique path bypasses glibc dlopen cache)"
echo ""
echo "Load:   hyprctl plugin load \"${VERSIONED_SO}\""
echo "Status: hyprctl hyprshaders-transitions"
echo "Unload: hyprctl plugin unload \"${VERSIONED_SO}\""
