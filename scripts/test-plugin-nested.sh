#!/usr/bin/env bash
# Runs an automated load / workspace-transitions / special-workspace / flame-wrap /
# rapid-switch / unload stress test of hyprshaders-transitions.so inside an isolated
# nested Hyprland process. Never touches the primary Hyprland session.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SO="${ROOT_DIR}/plugins/hyprshaders-transitions/build/hyprshaders-transitions.so"

if [ ! -f "$SO" ]; then
    echo "Plugin not built yet: $SO" >&2
    echo "Run ./scripts/build-plugin.sh first." >&2
    exit 1
fi

if [ -z "${XDG_RUNTIME_DIR:-}" ] || [ -z "${WAYLAND_DISPLAY:-}" ]; then
    echo "Need an active WAYLAND_DISPLAY to host the isolated nested Hyprland window." >&2
    exit 1
fi

HOST_WL_SOCK="${XDG_RUNTIME_DIR}/${WAYLAND_DISPLAY}"
if [ ! -S "$HOST_WL_SOCK" ]; then
    echo "Parent Wayland socket not found: $HOST_WL_SOCK" >&2
    exit 1
fi

TDIR="/tmp/ht-nested-$$"
mkdir -p "$TDIR"
chmod 700 "$TDIR"
ln -s "$HOST_WL_SOCK" "$TDIR/parent-wl"

HPID=""
cleanup() {
    if [ -n "$HPID" ] && kill -0 "$HPID" 2>/dev/null; then
        kill "$HPID" 2>/dev/null || true
        wait "$HPID" 2>/dev/null || true
    fi
    rm -rf "$TDIR"
}
trap cleanup EXIT

cat > "$TDIR/hyprland.lua" <<'EOF'
hl.config({
    animations = { enabled = true },
    misc = {
        disable_hyprland_logo = true,
        disable_splash_rendering = true,
        disable_watchdog_warning = true,
    },
    debug = {
        disable_logs = false,
    },
})
EOF

env -u HYPRLAND_INSTANCE_SIGNATURE -u DISPLAY \
    XDG_RUNTIME_DIR="$TDIR" \
    WAYLAND_DISPLAY="parent-wl" \
    HYPRLAND_NO_SD_NOTIFY=1 \
    HYPRLAND_NO_SD_VARS=1 \
    HYPRLAND_NO_SD_TARGET=1 \
    Hyprland -c "$TDIR/hyprland.lua" >"$TDIR/out.log" 2>&1 &
HPID=$!

SIG=""
for _ in $(seq 1 60); do
    SIG="$(ls "$TDIR/hypr" 2>/dev/null | head -n 1 || true)"
    if [ -n "$SIG" ] && [ -S "$TDIR/hypr/$SIG/.socket.sock" ]; then
        break
    fi
    sleep 0.1
done

if [ -z "$SIG" ] || [ ! -S "$TDIR/hypr/$SIG/.socket.sock" ]; then
    echo "Nested Hyprland failed to start. Log:" >&2
    tail -n 30 "$TDIR/out.log" >&2
    exit 1
fi

hctl() {
    env -u DISPLAY XDG_RUNTIME_DIR="$TDIR" HYPRLAND_INSTANCE_SIGNATURE="$SIG" hyprctl "$@"
}

echo "[nested] Up: PID=$HPID SIG=$SIG"
hctl plugin load "$SO" >/dev/null
echo "[nested] Loaded: $(hctl hyprshaders-transitions)"

# 1. Exercise all 4 workspace transitions (forward & reverse)
for eff in zoom-through zoom-out bend chromatic-portal; do
    hctl eval "hl.config({ plugin = { hyprshaders_transitions = { effect = \"$eff\", scope = \"full\", duration = 0.35 } } })" >/dev/null
    hctl eval 'hl.dispatch(hl.dsp.focus({ workspace = 2 }))' >/dev/null
    sleep 0.10
    st="$(hctl hyprshaders-transitions)"
    echo "[nested] ws ($eff, fwd): $st"
    grep -q "active_ws=1" <<<"$st"
    sleep 0.32

    hctl eval 'hl.dispatch(hl.dsp.focus({ workspace = 1 }))' >/dev/null
    sleep 0.10
    st="$(hctl hyprshaders-transitions)"
    echo "[nested] ws ($eff, rev): $st"
    grep -q "active_ws=1" <<<"$st"
    grep -q "last=started-reverse" <<<"$st"
    sleep 0.32
done

# 2. Exercise special workspace reveal & hide for both particle-scroll and ember-dissolve
for speff in particle-scroll ember-dissolve; do
    hctl eval "hl.config({ plugin = { hyprshaders_transitions = { special_effect = \"$speff\", special_duration = 0.35 } } })" >/dev/null
    hctl eval 'hl.dispatch(hl.dsp.workspace.toggle_special(""))' >/dev/null
    sleep 0.10
    st="$(hctl hyprshaders-transitions)"
    echo "[nested] special ($speff, reveal): $st"
    grep -q "active_special=1" <<<"$st"
    grep -q "last=special-reveal" <<<"$st"
    sleep 0.32

    hctl eval 'hl.dispatch(hl.dsp.workspace.toggle_special(""))' >/dev/null
    sleep 0.10
    st="$(hctl hyprshaders-transitions)"
    echo "[nested] special ($speff, hide): $st"
    grep -q "active_special=1" <<<"$st"
    grep -q "last=special-hide" <<<"$st"
    sleep 0.32
done

# 3. Verify Flame Wrap + all new window management actions on real nested windows
hctl eval 'hl.config({ plugin = { hyprshaders_transitions = { flame_target = "window", window_open_effect = "holo-materialize", window_close_effect = "ember-vaporize", window_focus_effect = "pulse-halo", window_fullscreen_effect = "shockwave-expand", window_float_effect = "levitate-ripple", window_move_ws_effect = "portal-eject", window_open_duration = 0.25, window_close_duration = 0.25, window_focus_duration = 0.25, window_fullscreen_duration = 0.25, window_float_duration = 0.25, window_move_ws_duration = 0.25 } } })' >/dev/null
NESTED_WL="$(ls "$TDIR"/wayland-* 2>/dev/null | grep -v '\.lock$' | head -n 1 || true)"
NESTED_WL="${NESTED_WL##*/}"
if [ -n "$NESTED_WL" ] && command -v kitty >/dev/null 2>&1; then
    cat > "$TDIR/kitty.conf" <<'KCONF'
confirm_os_window_close 0
enable_audio_bell no
KCONF
    env -u DISPLAY XDG_RUNTIME_DIR="$TDIR" WAYLAND_DISPLAY="$NESTED_WL" kitty --config "$TDIR/kitty.conf" --title win-test-1 -e sleep 10 >/dev/null 2>&1 &
    KP1=$!
    sleep 0.45
    st="$(hctl hyprshaders-transitions)"
    echo "[nested] window open (holo-materialize): $st"
    grep -q "win_started=[1-9]" <<<"$st"
    grep -q "last=win-open:holo-materialize" <<<"$st"

    env -u DISPLAY XDG_RUNTIME_DIR="$TDIR" WAYLAND_DISPLAY="$NESTED_WL" kitty --config "$TDIR/kitty.conf" --title win-test-2 -e sleep 10 >/dev/null 2>&1 &
    KP2=$!
    sleep 0.45

    # Exercise focus switch
    hctl eval 'hl.dispatch(hl.dsp.focus({ direction = "l" }))' >/dev/null
    sleep 0.12
    st="$(hctl hyprshaders-transitions)"
    echo "[nested] window focus (pulse-halo): $st"

    # Exercise fullscreen toggle
    hctl eval 'hl.dispatch(hl.dsp.window.fullscreen())' >/dev/null
    sleep 0.12
    st="$(hctl hyprshaders-transitions)"
    echo "[nested] window fullscreen (shockwave-expand): $st"
    grep -q "last=win-fullscreen:shockwave-expand:on" <<<"$st"
    hctl eval 'hl.dispatch(hl.dsp.window.fullscreen())' >/dev/null
    sleep 0.30

    # Exercise float/tile toggle
    hctl eval 'hl.dispatch(hl.dsp.window.float())' >/dev/null
    sleep 0.12
    st="$(hctl hyprshaders-transitions)"
    echo "[nested] window float (levitate-ripple): $st"
    grep -q "last=win-float:levitate-ripple:float" <<<"$st"
    hctl eval 'hl.dispatch(hl.dsp.window.float())' >/dev/null
    sleep 0.30

    # Exercise move to workspace (portal-eject) — disable focus so last= reflects portal-eject cleanly
    hctl eval 'hl.config({ plugin = { hyprshaders_transitions = { window_focus_effect = "none" } } })' >/dev/null
    hctl eval 'hl.dispatch(hl.dsp.window.move({ workspace = 2, follow = false }))' >/dev/null
    sleep 0.12
    st="$(hctl hyprshaders-transitions)"
    echo "[nested] window move-ws (portal-eject): $st"
    grep -q "last=win-move-ws:portal-eject" <<<"$st"
    sleep 0.30

    # Exercise window close (ember-vaporize) — kitty handles xdg_toplevel.close async
    hctl eval 'hl.dispatch(hl.dsp.window.close())' >/dev/null
    sleep 0.30
    st="$(hctl hyprshaders-transitions)"
    echo "[nested] window close (ember-vaporize): $st"
    grep -q "last=win-close:ember-vaporize" <<<"$st"
    sleep 0.25

    kill "$KP1" "$KP2" 2>/dev/null || true
    wait "$KP1" "$KP2" 2>/dev/null || true
fi
hctl eval 'hl.config({ plugin = { hyprshaders_transitions = { flame_target = "layer", flame_layer_regex = "^quickshell-notifications$" } } })' >/dev/null
echo "[nested] flame-wrap (layer default): $(hctl hyprshaders-transitions)"

# 4. Unload / reload / mid-transition unload stress test
hctl plugin unload "$SO" >/dev/null
hctl plugin load "$SO" >/dev/null
hctl eval 'hl.dispatch(hl.dsp.focus({ workspace = 2 }))' >/dev/null
sleep 0.10
hctl plugin unload "$SO" >/dev/null
echo "[nested] Unload + reload + mid-transition unload passed."

if grep -iE "Shader compile failed|Program link failed|glCheckFramebufferStatus|getConvertedColor: failed" "$TDIR/hypr/$SIG/hyprland.log"; then
    echo "[nested] Unexpected shader/FBO error in nested log!" >&2
    exit 1
fi

hctl eval 'hl.dispatch(hl.dsp.exit())' >/dev/null 2>&1 || kill "$HPID" 2>/dev/null || true
wait "$HPID" 2>/dev/null || true
echo "[nested] ALL CHECKS PASSED."
