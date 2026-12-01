#!/usr/bin/env bash
# Interactive showcase for hyprshaders-transitions (workspace transitions,
# special-workspace reveal/hide, and Flame Wrap on notifications/overlays).
#
# Runs through every effect with natural user-like pacing, then cleanly
# restores your original workspace, special workspace state, and plugin/config
# state (unloading the plugin if it was not loaded before running).
#
# Usage:
#   ./scripts/demo-transitions.sh                # Full natural-paced showcase
#   ./scripts/demo-transitions.sh --fast         # Shorter pauses
#   ./scripts/demo-transitions.sh --keep-loaded  # Keep plugin loaded after demo
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/plugins/hyprshaders-transitions/build"
BASE_SO="${BUILD_DIR}/hyprshaders-transitions.so"

FAST=0
KEEP_LOADED=0
for arg in "$@"; do
    case "$arg" in
        --fast) FAST=1 ;;
        --keep-loaded) KEEP_LOADED=1 ;;
        -h|--help)
            sed -n '2,12p' "$0"
            exit 0
            ;;
        *)
            echo "Unknown option: $arg" >&2
            exit 2
            ;;
    esac
done

if [ ! -f "$BASE_SO" ]; then
    echo "Plugin not built yet: $BASE_SO" >&2
    echo "Run ./scripts/build-plugin.sh first." >&2
    exit 1
fi

if ! hyprctl version >/dev/null 2>&1; then
    echo "hyprctl cannot reach a running Hyprland session." >&2
    exit 1
fi

if [ "$FAST" -eq 1 ]; then
    PAUSE_BEFORE=0.6
    PAUSE_DWELL=0.9
    PAUSE_BETWEEN=0.7
    PAUSE_FLAME=2.0
else
    PAUSE_BEFORE=1.1
    PAUSE_DWELL=1.6
    PAUSE_BETWEEN=1.2
    PAUSE_FLAME=3.5
fi

notify() {
    local title="$1"
    local body="$2"
    local ms="${3:-2600}"
    printf '\n==> %s — %s\n' "$title" "$body"
    if command -v notify-send >/dev/null 2>&1; then
        notify-send -a "hyprshaders-transitions" -t "$ms" "$title" "$body" >/dev/null 2>&1 || true
    fi
}

ORIG_WS="$(hyprctl activeworkspace | awk 'NR==1 {print $2}')"
ORIG_MON="$(hyprctl activeworkspace | awk 'NR==1 {gsub(/:$/, "", $NF); print $NF}')"
ORIG_SPECIAL="$(hyprctl monitors | awk -v mon="$ORIG_MON" '
    $1 == "Monitor" && $2 == mon { in_mon = 1; next }
    $1 == "Monitor" { in_mon = 0 }
    in_mon && /special workspace:/ {
        sub(/^.*special workspace:[[:space:]]*/, "")
        sub(/[[:space:]]*\(.*$/, "")
        print
        exit
    }
')"

ALT_WS="$(hyprctl workspaces | awk -v mon="$ORIG_MON" -v orig="$ORIG_WS" '
    $1 == "workspace" {
        ws = $2
        m = $NF
        sub(/:$/, "", m)
        if (m == mon && ws ~ /^[0-9]+$/ && ws != orig) {
            print ws
            exit
        }
    }
')"
if [ -z "$ALT_WS" ]; then
    if [ "$ORIG_WS" -gt 1 ] 2>/dev/null; then
        ALT_WS=$((ORIG_WS - 1))
    else
        ALT_WS=$((ORIG_WS + 1))
    fi
fi

WAS_LOADED=0
if hyprctl plugins list | grep -q "Plugin hyprshaders-transitions"; then
    WAS_LOADED=1
fi

declare -A SAVED_STR=()
declare -A SAVED_FLOAT=()
declare -A SAVED_BOOL=()
declare -A SAVED_INT=()

save_existing_config() {
    local opt raw
    for opt in effect scope special_effect special_accent window_effect flame_target flame_layer_regex flame_color; do
        raw="$(hyprctl -j getoption "plugin:hyprshaders_transitions:${opt}" 2>/dev/null || true)"
        if [ -n "$raw" ]; then
            SAVED_STR["$opt"]="$(python3 -c 'import sys,json; d=json.loads(sys.argv[1]); print(d.get("str",""))' "$raw" 2>/dev/null || true)"
        fi
    done
    for opt in duration blur old_scale new_scale zoom_out_scale overlap special_duration; do
        raw="$(hyprctl -j getoption "plugin:hyprshaders_transitions:${opt}" 2>/dev/null || true)"
        if [ -n "$raw" ]; then
            SAVED_FLOAT["$opt"]="$(python3 -c 'import sys,json; d=json.loads(sys.argv[1]); print(d.get("float",""))' "$raw" 2>/dev/null || true)"
        fi
    done
    for opt in enabled reverse_on_prev live_new; do
        raw="$(hyprctl -j getoption "plugin:hyprshaders_transitions:${opt}" 2>/dev/null || true)"
        if [ -n "$raw" ]; then
            SAVED_BOOL["$opt"]="$(python3 -c 'import sys,json; d=json.loads(sys.argv[1]); print("true" if d.get("bool") else "false")' "$raw" 2>/dev/null || true)"
        fi
    done
}

if [ "$WAS_LOADED" -eq 1 ]; then
    save_existing_config
fi

# Only prepare a versioned copy if we actually need to load the plugin.
# Never overwrite an existing .so in place (cp -f truncates an mmap'd inode in Hyprland!).
HASH="$(sha256sum "$BASE_SO" | cut -c1-8)"
DEMO_SO="${BUILD_DIR}/hyprshaders-transitions-${HASH}.so"
if [ "$WAS_LOADED" -eq 0 ] && [ ! -f "$DEMO_SO" ]; then
    TMP_SO="$(mktemp "${BUILD_DIR}/.tmp-demo.XXXXXX.so")"
    cp "$BASE_SO" "$TMP_SO"
    mv -f "$TMP_SO" "$DEMO_SO"
fi

LOADED_BY_DEMO=0
SPECIAL_OPENED=0

set_cfg() {
    hyprctl eval "hl.config({ plugin = { hyprshaders_transitions = { $1 } } })" >/dev/null
}

focus_ws() {
    hyprctl eval "hl.dispatch(hl.dsp.focus({ workspace = $1 }))" >/dev/null
}

toggle_special() {
    hyprctl eval 'hl.dispatch(hl.dsp.workspace.toggle_special(""))' >/dev/null
}

cleanup() {
    trap - EXIT INT TERM
    echo ""
    echo "==> Restoring original workspace, special workspace, and plugin state..."

    if [ "$SPECIAL_OPENED" -eq 1 ] && [ -z "$ORIG_SPECIAL" ]; then
        toggle_special 2>/dev/null || true
        sleep 0.45
    fi

    local cur_ws
    cur_ws="$(hyprctl activeworkspace 2>/dev/null | awk 'NR==1 {print $2}' || true)"
    if [ -n "$ORIG_WS" ] && [ "$cur_ws" != "$ORIG_WS" ]; then
        focus_ws "$ORIG_WS" 2>/dev/null || true
        sleep 0.55
    fi

    if [ "$WAS_LOADED" -eq 1 ]; then
        local parts=()
        local k v
        for k in "${!SAVED_STR[@]}"; do
            v="${SAVED_STR[$k]}"
            [ -n "$v" ] && parts+=("${k} = \"${v}\"")
        done
        for k in "${!SAVED_FLOAT[@]}"; do
            v="${SAVED_FLOAT[$k]}"
            [ -n "$v" ] && parts+=("${k} = ${v}")
        done
        for k in "${!SAVED_BOOL[@]}"; do
            v="${SAVED_BOOL[$k]}"
            [ -n "$v" ] && parts+=("${k} = ${v}")
        done
        for k in "${!SAVED_INT[@]}"; do
            v="${SAVED_INT[$k]}"
            [ -n "$v" ] && parts+=("${k} = ${v}")
        done
        if [ "${#parts[@]}" -gt 0 ]; then
            local joined
            joined="$(IFS=', '; echo "${parts[*]}")"
            hyprctl eval "hl.config({ plugin = { hyprshaders_transitions = { ${joined} } } })" >/dev/null 2>&1 || true
        fi
        echo "Restored previous hyprshaders-transitions configuration."
    elif [ "$LOADED_BY_DEMO" -eq 1 ] && [ "$KEEP_LOADED" -eq 0 ]; then
        hyprctl plugin unload "$DEMO_SO" >/dev/null 2>&1 || true
        echo "Unloaded hyprshaders-transitions plugin."
    fi
    echo "Done."
}
trap cleanup EXIT INT TERM

echo "============================================================"
echo " hyprshaders-transitions Live Showcase"
echo " Monitor: ${ORIG_MON} | Workspaces: ${ORIG_WS} <-> ${ALT_WS}"
echo " Press Ctrl+C anytime to abort and restore cleanly."
echo "============================================================"

if [ "$WAS_LOADED" -eq 0 ]; then
    hyprctl plugin load "$DEMO_SO" >/dev/null
    LOADED_BY_DEMO=1
    sleep 0.3
fi

if ! hyprctl hyprshaders-transitions | grep -q "flame_target="; then
    echo "Notice: an older hyprshaders-transitions build is currently loaded." >&2
    echo "Unload it first, then re-run this demo:" >&2
    echo "  hyprctl plugin unload <old-path> && $0" >&2
    exit 1
fi

set_cfg 'enabled = true, window_effect = "flame-wrap", flame_target = "layer", flame_layer_regex = "^quickshell-notifications$"'
notify "1/9 · Flame Wrap (Notifications)" "Dynamic flames on quickshell-notifications — windows stay calm" 3600
sleep "$PAUSE_FLAME"

demo_ws() {
    local step="$1"
    local label="$2"
    local effect="$3"
    local scope="$4"
    local duration="$5"
    local extra="${6:-}"

    local cfg="effect = \"${effect}\", scope = \"${scope}\", duration = ${duration}, reverse_on_prev = true"
    if [ -n "$extra" ]; then
        cfg="${cfg}, ${extra}"
    fi
    set_cfg "$cfg"
    notify "${step} · ${label}" "scope=${scope} · ${duration}s (forward & reverse)" 2200
    sleep "$PAUSE_BEFORE"

    focus_ws "$ALT_WS"
    sleep "$duration"
    sleep "$PAUSE_DWELL"

    focus_ws "$ORIG_WS"
    sleep "$duration"
    sleep "$PAUSE_BETWEEN"
}

demo_ws "2/7" "Zoom Through (Full)"     "zoom-through"     "full"    "0.55" "blur = 8.0"
demo_ws "3/7" "Zoom Through (Windows)"  "zoom-through"     "windows" "0.55" "blur = 8.0"
demo_ws "4/7" "Zoom Out"                "zoom-out"         "full"    "0.40"
demo_ws "5/7" "Bend (3D Hinge Fold)"    "bend"             "full"    "0.55"
demo_ws "6/7" "Chromatic Portal"        "chromatic-portal" "full"    "0.55"

set_cfg 'special_effect = "particle-scroll", special_duration = 0.55'
notify "7/7 · Special Workspace" "Particle Scroll (reveal & hide), then Ember Dissolve" 2400
sleep "$PAUSE_BEFORE"

toggle_special
SPECIAL_OPENED=1
sleep 0.65
sleep "$PAUSE_DWELL"
toggle_special
SPECIAL_OPENED=0
sleep 0.65
sleep "$PAUSE_BETWEEN"

set_cfg 'special_effect = "ember-dissolve", special_duration = 0.55'
notify "Bonus · Ember Dissolve" "Organic violet burn-in & burn-out on special workspace" 2200
sleep "$PAUSE_BEFORE"

toggle_special
SPECIAL_OPENED=1
sleep 0.65
sleep "$PAUSE_DWELL"
toggle_special
SPECIAL_OPENED=0
sleep 0.65

notify "Demo Complete" "Restoring your previous Hyprland state" 1800
sleep 1.2
