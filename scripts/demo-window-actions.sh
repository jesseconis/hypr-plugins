#!/usr/bin/env bash
# Realistic nested-desktop showcase for all new window management action effects
# in hyprshaders-transitions.
#
# Launches an isolated nested Hyprland session styled like your real desktop:
#   - Active wallpaper rendered via swaybg (auto-detected from awww, no flat gray!)
#   - No "not launched by start-hyprland" warning (misc.disable_watchdog_warning = true)
#   - Matching rounded corners, blur, shadows, violet-cyan borders & snappy curves
#   - Rich colorful mock app windows (Neovim / Telemetry / Shell) for easy visual review
#
# Usage:
#   ./scripts/demo-window-actions.sh                 # Full review showcase (all 13 effects)
#   ./scripts/demo-window-actions.sh --fast          # Faster pacing
#   ./scripts/demo-window-actions.sh --slow          # Slower durations (0.65s) to inspect shader detail
#   ./scripts/demo-window-actions.sh --only open     # Filter: open | close | focus | fullscreen | float | move
#   ./scripts/demo-window-actions.sh --wallpaper IMG # Custom wallpaper image path
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SO="${ROOT_DIR}/plugins/hyprshaders-transitions/build/hyprshaders-transitions.so"

MODE_PACE="normal"
FILTER="all"
WALLPAPER=""

while [ $# -gt 0 ]; do
    case "$1" in
        --fast) MODE_PACE="fast"; shift ;;
        --slow) MODE_PACE="slow"; shift ;;
        --only)
            FILTER="${2:-all}"
            shift 2
            ;;
        --wallpaper)
            WALLPAPER="${2:-}"
            shift 2
            ;;
        -h|--help)
            sed -n '2,18p' "$0"
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 2
            ;;
    esac
done

if [ ! -f "$SO" ]; then
    echo "Plugin not built yet: $SO" >&2
    echo "Run ./scripts/build-plugin.sh first." >&2
    exit 1
fi

if [ -z "${XDG_RUNTIME_DIR:-}" ] || [ -z "${WAYLAND_DISPLAY:-}" ]; then
    echo "Need an active WAYLAND_DISPLAY to host the nested Hyprland showcase window." >&2
    exit 1
fi

HOST_WL_SOCK="${XDG_RUNTIME_DIR}/${WAYLAND_DISPLAY}"
if [ ! -S "$HOST_WL_SOCK" ]; then
    echo "Parent Wayland socket not found: $HOST_WL_SOCK" >&2
    exit 1
fi

# Auto-detect the user's active wallpaper from awww, falling back to ~/Pictures/wallpapers
if [ -z "$WALLPAPER" ] && command -v awww >/dev/null 2>&1; then
    WALLPAPER="$(awww query 2>/dev/null | sed -n 's/^.*image:[[:space:]]*//p' | head -n 1 || true)"
fi
if [ -z "$WALLPAPER" ] || [ ! -f "$WALLPAPER" ]; then
    for candidate in \
        "$HOME/Pictures/wallpapers/neon-city-futuristic-city-cyber-city-cyberpunk-cityscape-5k-5120x2160-8801.jpg" \
        "$HOME/Pictures/wallpapers/"*.jpg \
        "$HOME/Pictures/wallpapers/"*.png; do
        if [ -f "$candidate" ]; then
            WALLPAPER="$candidate"
            break
        fi
    done
fi

# Pick a comfortable nested window size scaled to the host monitor
NESTED_W=1920
NESTED_H=1000
if command -v hyprctl >/dev/null 2>&1; then
    MON_RES="$(hyprctl monitors 2>/dev/null | awk '/^[[:space:]]+[0-9]+x[0-9]+@/ {print $1; exit}' || true)"
    if [[ "$MON_RES" =~ ^([0-9]+)x([0-9]+)@ ]]; then
        HOST_W="${BASH_REMATCH[1]}"
        HOST_H="${BASH_REMATCH[2]}"
        if [ "$HOST_W" -ge 3000 ]; then
            NESTED_W=2320
            NESTED_H=1160
        elif [ "$HOST_W" -ge 2400 ]; then
            NESTED_W=1920
            NESTED_H=1080
        else
            NESTED_W=$(( HOST_W * 82 / 100 ))
            NESTED_H=$(( HOST_H * 82 / 100 ))
        fi
    fi
fi

case "$MODE_PACE" in
    fast)
        EFF_DUR="0.32"
        PAUSE_BANNER=0.55
        PAUSE_ACTION=0.55
        PAUSE_BETWEEN=0.50
        ;;
    slow)
        EFF_DUR="0.65"
        PAUSE_BANNER=1.10
        PAUSE_ACTION=1.15
        PAUSE_BETWEEN=1.00
        ;;
    *)
        EFF_DUR="0.42"
        PAUSE_BANNER=0.95
        PAUSE_ACTION=0.90
        PAUSE_BETWEEN=0.80
        ;;
esac

TDIR="/tmp/ht-window-demo-$$"
mkdir -p "$TDIR"
chmod 700 "$TDIR"
ln -s "$HOST_WL_SOCK" "$TDIR/parent-wl"

HPID=""
BG_PID=""
WIN_PIDS=()

cleanup() {
    trap - EXIT INT TERM
    for pid in "${WIN_PIDS[@]:-}"; do
        [ -n "$pid" ] && kill "$pid" 2>/dev/null || true
    done
    [ -n "$BG_PID" ] && kill "$BG_PID" 2>/dev/null || true
    if [ -n "$HPID" ] && kill -0 "$HPID" 2>/dev/null; then
        env -u DISPLAY XDG_RUNTIME_DIR="$TDIR" HYPRLAND_INSTANCE_SIGNATURE="${SIG:-}" hyprctl eval 'hl.dispatch(hl.dsp.exit())' >/dev/null 2>&1 || true
        sleep 0.15
        kill "$HPID" 2>/dev/null || true
        wait "$HPID" 2>/dev/null || true
    fi
    rm -rf "$TDIR"
}
trap cleanup EXIT INT TERM

# Create rich mock-application viewer script for realistic colorful desktop windows
cat > "$TDIR/mock-app.sh" <<'EOF'
#!/usr/bin/env bash
KIND="${1:-code}"
TITLE="${2:-Workspace}"
printf '\033[?25l\033[2J\033[H'

C_VIOLET='\033[38;2;167;139;250m'
C_CYAN='\033[38;2;56;189;248m'
C_PINK='\033[38;2;244;114;182m'
C_GREEN='\033[38;2;74;222;128m'
C_AMBER='\033[38;2;251;191;36m'
C_DIM='\033[38;2;115;125;155m'
C_WHITE='\033[38;2;234;242;250m'
C_RESET='\033[0m'
C_BOLD='\033[1m'

case "$KIND" in
    code)
        printf "${C_VIOLET}${C_BOLD}  NEOVIM ${C_DIM}│${C_CYAN} plugin/src/TransitionShaders.hpp ${C_DIM}│${C_GREEN} GLSL ES 3.00 ${C_DIM}│${C_AMBER} %s${C_RESET}\n" "$TITLE"
        printf "${C_DIM}  ──────────────────────────────────────────────────────────────────────────${C_RESET}\n"
        printf "${C_DIM}   1 │${C_PINK} vec4${C_CYAN} renderChromaticPortal${C_WHITE}(vec2 uv, float p) {\n"
        printf "${C_DIM}   2 │${C_WHITE}     float dist   = length((uv - 0.5) * vec2(aspect, 1.0));\n"
        printf "${C_DIM}   3 │${C_WHITE}     float radius = mix(-0.08, maxR, easeInOutCubic(p));\n"
        printf "${C_DIM}   4 │${C_WHITE}     float wave   = exp(-pow((dist - radius) / 0.065, 2.0));\n"
        printf "${C_DIM}   5 │${C_VIOLET}     // Refractive RGB split + violet-cyan caustic shockwave${C_RESET}\n"
        printf "${C_DIM}   6 │${C_WHITE}     vec3  glow   = mix(${C_VIOLET}vec3(0.655, 0.545, 0.980)${C_WHITE}, ${C_CYAN}vec3(0.22, 0.74, 0.97)${C_WHITE}, radial.x);\n"
        printf "${C_DIM}   7 │${C_WHITE}     return vec4(mix(oldCol, newCol, reveal) + glow * rim, 1.0);\n"
        printf "${C_DIM}   8 │${C_WHITE} }\n"
        printf "${C_DIM}   9 │${C_RESET}\n"
        printf "${C_DIM}  10 │${C_PINK} vec4${C_CYAN} renderEmberVaporize${C_WHITE}(vec2 px, vec4 box, float p) {\n"
        printf "${C_DIM}  11 │${C_WHITE}     float n      = fbm(winUV * vec2(7.5, 6.0) + vec2(1.3, u_time));\n"
        printf "${C_DIM}  12 │${C_WHITE}     float thresh = mix(-0.14, 1.14, p);\n"
        printf "${C_DIM}  13 │${C_WHITE}     float core   = exp(-pow((grad - thresh) / 0.02, 2.0));\n"
        printf "${C_DIM}  14 │${C_WHITE}     return vec4(src.rgb * keep + moltenGlow + risingSparks, alpha);\n"
        printf "${C_DIM}  15 │${C_WHITE} }\n"
        printf "${C_DIM}  ──────────────────────────────────────────────────────────────────────────${C_RESET}\n"
        printf "${C_GREEN}  NORMAL ${C_DIM}│${C_WHITE} main* ${C_DIM}│${C_CYAN} 0 errors · 0 warnings ${C_DIM}│${C_VIOLET} 120 FPS${C_RESET}\n"
        ;;
    telemetry)
        printf "${C_CYAN}${C_BOLD}  SYSTEM TELEMETRY ${C_DIM}│${C_VIOLET} HYPRLAND 0.57.2 ${C_DIM}│${C_GREEN} GPU ACCELERATED${C_RESET}\n"
        printf "${C_DIM}  ──────────────────────────────────────────────────────────────────────────${C_RESET}\n"
        printf "${C_WHITE}  GPU Frame Time   ${C_GREEN}0.42 ms  ${C_CYAN}████████████████████${C_DIM}░░░░░░  ${C_WHITE}120 Hz${C_RESET}\n"
        printf "${C_WHITE}  Shader Pipeline  ${C_VIOLET}GLES 3.2 ${C_VIOLET}████████████████████████${C_DIM}░░  ${C_WHITE}FP16 HDR${C_RESET}\n"
        printf "${C_WHITE}  VRAM Pool        ${C_AMBER}38.4 MB  ${C_AMBER}██████████${C_DIM}░░░░░░░░░░░░░░░░  ${C_WHITE}6 FBOs${C_RESET}\n"
        printf "${C_WHITE}  Idle Damage      ${C_GREEN}0.00 %%   ${C_GREEN}█${C_DIM}░░░░░░░░░░░░░░░░░░░░░░░░░  ${C_WHITE}Zero Idle${C_RESET}\n\n"
        printf "${C_VIOLET}${C_BOLD}  ACTIVE SHADER MODULES${C_RESET}\n"
        printf "  ${C_GREEN}●${C_WHITE} Window Launch   ${C_DIM}→${C_CYAN} holo-materialize │ warp-bloom │ ember-ignite${C_RESET}\n"
        printf "  ${C_GREEN}●${C_WHITE} Window Kill     ${C_DIM}→${C_PINK} ember-vaporize │ singularity-collapse │ phase-shatter${C_RESET}\n"
        printf "  ${C_GREEN}●${C_WHITE} Window Focus    ${C_DIM}→${C_VIOLET} pulse-halo │ prism-sweep${C_RESET}\n"
        printf "  ${C_GREEN}●${C_WHITE} Fullscreen      ${C_DIM}→${C_CYAN} shockwave-expand │ prism-flash${C_RESET}\n"
        printf "  ${C_GREEN}●${C_WHITE} Float / Tile    ${C_DIM}→${C_VIOLET} levitate-ripple │ phase-ring${C_RESET}\n"
        printf "  ${C_GREEN}●${C_WHITE} Move Workspace  ${C_DIM}→${C_AMBER} portal-eject${C_RESET}\n"
        ;;
    shell)
        printf "${C_PINK}${C_BOLD}  HYPERSHELL ${C_DIM}│${C_CYAN} ~/gh/jesseconis/hyprshaders ${C_DIM}│${C_VIOLET} %s${C_RESET}\n" "$TITLE"
        printf "${C_DIM}  ──────────────────────────────────────────────────────────────────────────${C_RESET}\n"
        printf "${C_VIOLET}❯${C_CYAN} ./scripts/build-plugin.sh${C_RESET}\n"
        printf "${C_GREEN}  [100%%] Built target hyprshaders-transitions${C_RESET}\n"
        printf "${C_GREEN}  All transition, special, window-action, and flame-wrap unit tests passed.${C_RESET}\n\n"
        printf "${C_VIOLET}❯${C_CYAN} hyprctl hyprshaders-transitions${C_RESET}\n"
        printf "${C_WHITE}  effect=${C_VIOLET}chromatic-portal  ${C_WHITE}special=${C_PINK}ember-dissolve${C_RESET}\n"
        printf "${C_WHITE}  accent=${C_VIOLET}#a78bfa           ${C_WHITE}secondary=${C_CYAN}#38bdf8${C_RESET}\n\n"
        printf "${C_VIOLET}❯${C_DIM} ready for live window management showcase...${C_RESET}\n"
        ;;
esac
sleep 300
EOF
chmod +x "$TDIR/mock-app.sh"

cat > "$TDIR/kitty.conf" <<'EOF'
font_size 11.5
window_padding_width 14
background #0b0d18
foreground #eaf2fa
background_opacity 0.86
confirm_os_window_close 0
enable_audio_bell no
EOF

cat > "$TDIR/hyprland.lua" <<EOF
hl.monitor({
    output = "WAYLAND-1",
    mode = "${NESTED_W}x${NESTED_H}@60",
    position = "0x0",
    scale = 1,
})

hl.config({
    general = {
        border_size = 3,
        gaps_in = 8,
        gaps_out = 18,
        col = {
            active_border = "rgba(a78bfaee) rgba(38bdf8ee) 45deg",
            inactive_border = "rgba(3b3f5caa)",
        },
    },
    decoration = {
        rounding = 16,
        active_opacity = 1.0,
        inactive_opacity = 0.88,
        fullscreen_opacity = 1.0,
        shadow = {
            enabled = true,
            range = 24,
            render_power = 3,
        },
        blur = {
            enabled = true,
            size = 5,
            passes = 3,
            ignore_opacity = true,
            new_optimizations = true,
        },
    },
    animations = {
        enabled = true,
    },
    misc = {
        disable_hyprland_logo = true,
        disable_splash_rendering = true,
        disable_watchdog_warning = true,
        enable_anr_dialog = false,
    },
    debug = {
        disable_logs = false,
    },
})

hl.curve("snappy", { type = "bezier", points = { { 0.25, 1.0 }, { 0.25, 1.0 } } })
hl.curve("popOut", { type = "bezier", points = { { 0.5, 0.0 }, { 0.75, 0.0 } } })

hl.animation({ leaf = "windows", enabled = true, speed = 3, bezier = "snappy", style = "popin 85%" })
hl.animation({ leaf = "windowsIn", enabled = true, speed = 2, bezier = "snappy", style = "popin 95%" })
hl.animation({ leaf = "windowsOut", enabled = true, speed = 3, bezier = "popOut", style = "popin 85%" })
hl.animation({ leaf = "windowsMove", enabled = true, speed = 3, bezier = "snappy" })
hl.animation({ leaf = "fade", enabled = true, speed = 3, bezier = "snappy" })
hl.animation({ leaf = "workspaces", enabled = true, speed = 3, bezier = "snappy", style = "fade" })
EOF

echo "=================================================================="
echo " hyprshaders-transitions — Window Management Actions Review Demo"
echo " Nested Desktop: ${NESTED_W}x${NESTED_H} | Pace: ${MODE_PACE} (${EFF_DUR}s)"
echo " Wallpaper:      ${WALLPAPER:-<none found>}"
echo " Filter:         ${FILTER}"
echo " Press Ctrl+C anytime to exit cleanly."
echo "=================================================================="

if command -v start-hyprland >/dev/null 2>&1; then
    env -u HYPRLAND_INSTANCE_SIGNATURE -u DISPLAY \
        XDG_RUNTIME_DIR="$TDIR" \
        WAYLAND_DISPLAY="parent-wl" \
        HYPRLAND_NO_SD_NOTIFY=1 \
        HYPRLAND_NO_SD_VARS=1 \
        HYPRLAND_NO_SD_TARGET=1 \
        start-hyprland -- -c "$TDIR/hyprland.lua" >"$TDIR/out.log" 2>&1 &
else
    env -u HYPRLAND_INSTANCE_SIGNATURE -u DISPLAY \
        XDG_RUNTIME_DIR="$TDIR" \
        WAYLAND_DISPLAY="parent-wl" \
        HYPRLAND_NO_SD_NOTIFY=1 \
        HYPRLAND_NO_SD_VARS=1 \
        HYPRLAND_NO_SD_TARGET=1 \
        Hyprland -c "$TDIR/hyprland.lua" >"$TDIR/out.log" 2>&1 &
fi
HPID=$!

SIG=""
for _ in $(seq 1 80); do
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

NESTED_WL=""
for _ in $(seq 1 40); do
    NESTED_WL="$(ls "$TDIR"/wayland-* 2>/dev/null | grep -v '\.lock$' | head -n 1 || true)"
    NESTED_WL="${NESTED_WL##*/}"
    [ -n "$NESTED_WL" ] && break
    sleep 0.05
done

hctl() {
    env -u DISPLAY XDG_RUNTIME_DIR="$TDIR" HYPRLAND_INSTANCE_SIGNATURE="$SIG" hyprctl "$@"
}

# Float, resize, and center the nested Hyprland preview window on the host monitor
# so it looks like a proper widescreen desktop instead of a narrow tiled sliver.
if command -v hyprctl >/dev/null 2>&1; then
    HOST_AQ_ADDR=""
    for _ in $(seq 1 30); do
        HOST_AQ_ADDR="$(hyprctl clients 2>/dev/null | awk '
            /^Window / { addr = "0x" $2 }
            /class: aquamarine/ { print addr; exit }
        ' || true)"
        [ -n "$HOST_AQ_ADDR" ] && break
        sleep 0.05
    done
    if [ -n "$HOST_AQ_ADDR" ]; then
        hyprctl --batch "dispatch setfloating address:${HOST_AQ_ADDR}; dispatch resizewindowpixel exact ${NESTED_W} ${NESTED_H},address:${HOST_AQ_ADDR}; dispatch centerwindow 1" >/dev/null 2>&1 || true
        sleep 0.25
    fi
fi

# Start real wallpaper inside nested Hyprland (replaces dark gray background!)
if [ -n "$WALLPAPER" ] && [ -f "$WALLPAPER" ] && command -v swaybg >/dev/null 2>&1; then
    env -u DISPLAY XDG_RUNTIME_DIR="$TDIR" WAYLAND_DISPLAY="$NESTED_WL" \
        swaybg -i "$WALLPAPER" -m fill >/dev/null 2>&1 &
    BG_PID=$!
    sleep 0.35
fi

# Load plugin
hctl plugin load "$SO" >/dev/null
sleep 0.25

set_cfg() {
    hctl eval "hl.config({ plugin = { hyprshaders_transitions = { $1 } } })" >/dev/null
}

banner() {
    local step="$1"
    local title="$2"
    local desc="$3"
    local color="${4:-rgb(a78bfa)}"
    printf '\n[%s] %s — %s\n' "$step" "$title" "$desc"
    hctl notify -1 3200 "$color" "fontsize:17 [${step}] ${title} — ${desc}" >/dev/null 2>&1 || true
}

spawn_app() {
    local kind="$1"
    local title="$2"
    env -u DISPLAY XDG_RUNTIME_DIR="$TDIR" WAYLAND_DISPLAY="$NESTED_WL" \
        kitty --config "$TDIR/kitty.conf" --title "$title" "$TDIR/mock-app.sh" "$kind" "$title" >/dev/null 2>&1 &
    local pid=$!
    WIN_PIDS+=("$pid")
    # Wait until client appears in Hyprland
    for _ in $(seq 1 40); do
        if hctl clients 2>/dev/null | grep -q "title: ${title}"; then
            break
        fi
        sleep 0.05
    done
    echo "$pid"
}

close_active() {
    hctl eval 'hl.dispatch(hl.dsp.window.close())' >/dev/null
}

should_run() {
    [ "$FILTER" = "all" ] || [ "$FILTER" = "$1" ]
}

# Configure base shared accents & turn off unrelated effects until each section demos them
set_cfg "enabled = true, window_effect = \"none\", window_accent = \"#a78bfa\", window_accent_secondary = \"#38bdf8\", window_open_duration = ${EFF_DUR}, window_close_duration = ${EFF_DUR}, window_focus_duration = ${EFF_DUR}, window_fullscreen_duration = ${EFF_DUR}, window_float_duration = ${EFF_DUR}, window_move_ws_duration = ${EFF_DUR}"

# Open 2 anchor windows quietly first so the desktop looks inhabited & tiled right away
set_cfg 'window_open_effect = "none", window_close_effect = "none", window_focus_effect = "none", window_fullscreen_effect = "none", window_float_effect = "none", window_move_ws_effect = "none"'
ANCHOR_1="$(spawn_app code "Editor")"
ANCHOR_2="$(spawn_app telemetry "Telemetry")"
sleep 0.45

# ==============================================================================
# 1. TOP-LEVEL: WINDOW LAUNCH / OPEN (3 options)
# ==============================================================================
if should_run "open"; then
    for spec in \
        "1/13|WINDOW OPEN · holo-materialize|Holographic laser scanline + blueprint phase-in|holo-materialize|rgb(38bdf8)" \
        "2/13|WINDOW OPEN · warp-bloom|Refractive RGB chromatic shockwave bloom|warp-bloom|rgb(a78bfa)" \
        "3/13|WINDOW OPEN · ember-ignite|Organic FBM molten violet-cyan edge materialize|ember-ignite|rgb(c084fc)"; do
        IFS='|' read -r step title desc eff col <<<"$spec"
        set_cfg "window_open_effect = \"${eff}\", window_close_effect = \"none\", window_focus_effect = \"none\""
        banner "$step" "$title" "$desc" "$col"
        sleep "$PAUSE_BANNER"

        spawn_app shell "Launch-${eff}" >/dev/null
        sleep "$EFF_DUR"
        sleep "$PAUSE_ACTION"
        close_active
        sleep "$PAUSE_BETWEEN"
    done
fi

# ==============================================================================
# 2. TOP-LEVEL: WINDOW KILL / CLOSE (SUPER + Q) (3 options)
# ==============================================================================
if should_run "close"; then
    for spec in \
        "4/13|WINDOW KILL · ember-vaporize|Organic FBM plasma burn-away + rising sparks|ember-vaporize|rgb(c084fc)" \
        "5/13|WINDOW KILL · singularity-collapse|Swirling chromatic gravitational vortex implosion|singularity-collapse|rgb(a78bfa)" \
        "6/13|WINDOW KILL · phase-shatter|Fluid holographic horizontal light-filament de-rez|phase-shatter|rgb(38bdf8)"; do
        IFS='|' read -r step title desc eff col <<<"$spec"
        set_cfg "window_open_effect = \"none\", window_close_effect = \"${eff}\", window_focus_effect = \"none\""
        banner "$step" "$title" "$desc" "$col"
        spawn_app shell "Kill-${eff}" >/dev/null
        sleep "$PAUSE_BANNER"

        close_active
        sleep "$EFF_DUR"
        sleep "$PAUSE_ACTION"
    done
fi

# ==============================================================================
# 3. TOP-LEVEL: WINDOW FOCUS SWITCH (SUPER + Arrows / ALT+Tab) (2 options)
# ==============================================================================
if should_run "focus"; then
    for spec in \
        "7/13|WINDOW FOCUS · pulse-halo|Kinetic outward shockwave ring + crisp border flare|pulse-halo|rgb(a78bfa)" \
        "8/13|WINDOW FOCUS · prism-sweep|Diagonal holographic sheen + synchronized edge glint|prism-sweep|rgb(38bdf8)"; do
        IFS='|' read -r step title desc eff col <<<"$spec"
        set_cfg "window_focus_effect = \"${eff}\""
        banner "$step" "$title" "$desc" "$col"
        sleep "$PAUSE_BANNER"

        hctl eval 'hl.dispatch(hl.dsp.focus({ direction = "l" }))' >/dev/null
        sleep "$EFF_DUR"
        sleep "$PAUSE_BETWEEN"
        hctl eval 'hl.dispatch(hl.dsp.focus({ direction = "r" }))' >/dev/null
        sleep "$EFF_DUR"
        sleep "$PAUSE_ACTION"
    done
    set_cfg 'window_focus_effect = "none"'
fi

# ==============================================================================
# 4. SUB-LEVEL: WINDOW MAXIMIZE / FULLSCREEN TOGGLE (SUPER + F) (2 options)
# ==============================================================================
if should_run "fullscreen"; then
    for spec in \
        "9/13|FULLSCREEN · shockwave-expand|Chromatic triple-ring surge (expand on FS, contract on restore)|shockwave-expand|rgb(38bdf8)" \
        "10/13|FULLSCREEN · prism-flash|Twin racing plasma arcs converging around the window border|prism-flash|rgb(a78bfa)"; do
        IFS='|' read -r step title desc eff col <<<"$spec"
        set_cfg "window_fullscreen_effect = \"${eff}\""
        banner "$step" "$title" "$desc" "$col"
        sleep "$PAUSE_BANNER"

        # Maximize / Fullscreen ON
        hctl eval 'hl.dispatch(hl.dsp.window.fullscreen())' >/dev/null
        sleep "$EFF_DUR"
        sleep "$PAUSE_ACTION"

        # Restore OFF
        hctl eval 'hl.dispatch(hl.dsp.window.fullscreen())' >/dev/null
        sleep "$EFF_DUR"
        sleep "$PAUSE_BETWEEN"
    done
    set_cfg 'window_fullscreen_effect = "none"'
fi

# ==============================================================================
# 5. SUB-LEVEL: WINDOW TILE / FLOAT TOGGLE (SUPER + SHIFT + F) (2 options)
# ==============================================================================
if should_run "float"; then
    for spec in \
        "11/13|TILE / FLOAT · levitate-ripple|Anti-gravity ripples on float / magnetic snap-in on tile|levitate-ripple|rgb(38bdf8)" \
        "12/13|TILE / FLOAT · phase-ring|Harmonic RGB chromatic phase-shift contour wave|phase-ring|rgb(a78bfa)"; do
        IFS='|' read -r step title desc eff col <<<"$spec"
        set_cfg "window_float_effect = \"${eff}\""
        banner "$step" "$title" "$desc" "$col"
        sleep "$PAUSE_BANNER"

        # Toggle Float ON
        hctl eval 'hl.dispatch(hl.dsp.window.float())' >/dev/null
        sleep "$EFF_DUR"
        sleep "$PAUSE_ACTION"

        # Toggle back to Tiled
        hctl eval 'hl.dispatch(hl.dsp.window.float())' >/dev/null
        sleep "$EFF_DUR"
        sleep "$PAUSE_BETWEEN"
    done
    set_cfg 'window_float_effect = "none"'
fi

# ==============================================================================
# 6. SUB-LEVEL: WINDOW SEND TO WORKSPACE (SUPER + CTRL + <n>) (1 option)
# ==============================================================================
if should_run "move"; then
    set_cfg 'window_open_effect = "none", window_move_ws_effect = "portal-eject"'
    banner "13/13" "MOVE TO WORKSPACE · portal-eject" "Localized chromatic aperture rift warping window to workspace 2" "rgb(c084fc)"
    spawn_app shell "Portal-Target" >/dev/null
    sleep "$PAUSE_BANNER"

    # Send active window silently to workspace 2 so you see the portal departure rift right here
    hctl eval 'hl.dispatch(hl.dsp.window.move({ workspace = 2, follow = false }))' >/dev/null
    sleep "$EFF_DUR"
    sleep "$PAUSE_ACTION"
fi

# Print status summary & review checklist
echo ""
echo "=================================================================="
echo " Plugin telemetry: $(hctl hyprshaders-transitions)"
echo "=================================================================="
echo " Review Checklist (let me know which ones to keep / drop!):"
echo ""
echo " TOP-LEVEL ACTIONS:"
echo "   window_open_effect       : holo-materialize | warp-bloom | ember-ignite"
echo "   window_close_effect      : ember-vaporize   | singularity-collapse | phase-shatter"
echo "   window_focus_effect      : pulse-halo       | prism-sweep"
echo ""
echo " SUB-LEVEL ACTIONS:"
echo "   window_fullscreen_effect : shockwave-expand | prism-flash"
echo "   window_float_effect      : levitate-ripple  | phase-ring"
echo "   window_move_ws_effect    : portal-eject"
echo "=================================================================="

banner "DONE" "Showcase Complete" "Review checklist printed to terminal" "rgb(4ade80)"
sleep 1.4
