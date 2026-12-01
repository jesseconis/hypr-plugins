-- HyprShaders.lua — Typed Lua configuration module for `hyprshaders-transitions`.
--
-- LuaLS completions, hover docs (`K`), and go-to-definition (`gd`) on every option
-- are provided via `plugins/hyprshaders-transitions/stubs/hyprshaders_transitions.meta.lua` (loaded through
-- `~/.config/hypr/.luarc.json`). If Neovim was already open before `.luarc.json`
-- changed, run `:LspRestart` once.

local M = {}

local PLUGIN_NAME = "hyprshaders-transitions"
local PLUGIN_SO = "/home/jesse/gh/jesseconis/hyprshaders/plugins/hyprshaders-transitions/build/hyprshaders-transitions.so"

--- Identity helper that binds every field inside `{ ... }` to
--- `HL.ConfigOpt.Plugin.HyprshadersTransitions` so LuaLS provides full
--- completions, hover docs (`K`), and go-to-definition (`gd`) on every key.
---@param opts HL.ConfigOpt.Plugin.HyprshadersTransitions
---@return HL.ConfigOpt.Plugin.HyprshadersTransitions
local function preset(opts)
	return opts
end

--- Check whether `hyprshaders-transitions` is already loaded in Hyprland.
---@return boolean
function M.is_loaded()
	local ok, plugins = pcall(hl.get_loaded_plugins)
	if not ok or type(plugins) ~= "table" then
		return false
	end
	for _, p in ipairs(plugins) do
		if p.name == PLUGIN_NAME then
			return true
		end
	end
	return false
end

--- Declare the plugin to Hyprland (skipped during `Hyprland --verify-config`).
--- NOTE: `hl.plugin.load` in Hyprland 0.57+ is declarative — it MUST be called on
--- every config evaluation, otherwise `CPluginSystem::updateConfigPlugins` will
--- think the plugin was removed from config and unload it in a reload loop.
---@param so_path? string Optional override path to the compiled `.so`
---@return boolean loaded Whether the plugin is already loaded in this pass
function M.ensure_loaded(so_path)
	if os.getenv("HYPRLAND_CONFIG_VERIFY") == "1" then
		return false
	end
	local path = so_path or PLUGIN_SO
	pcall(hl.plugin.load, path)
	return M.is_loaded()
end

--------------------------------------------------------------------------------
-- 1. Workspace Transition Presets
--------------------------------------------------------------------------------

M.workspace_presets = {
	chromatic_portal = preset({
		effect = "chromatic-portal", -- zoom-through | zoom-out | bend | chromatic-portal
		scope = "full", -- windows (windows only) | workspace (wallpaper+windows) | full (entire output)
		duration = 0.35, -- total transition seconds (0.05..5.0)
		reverse_on_prev = true, -- reverse transition direction when switching to a lower workspace ID
	}),

	zoom_through = preset({
		effect = "zoom-through",
		scope = "full",
		duration = 0.45,
		blur = 8.0, -- peak Gaussian blur in CSS px (0.0..64.0)
		old_scale = 2.5, -- outgoing target scale (0.1..10.0)
		new_scale = 0.5, -- incoming start scale (0.05..5.0)
		overlap = 0.2727, -- overlap delay fraction, 0.15 / 0.55 (0.0..0.7)
		reverse_on_prev = true,
		live_new = false,
	}),

	zoom_through_windows = preset({
		effect = "zoom-through",
		scope = "windows", -- wallpaper + top bar stay steady
		duration = 0.35,
		blur = 8.0,
		old_scale = 2.5,
		new_scale = 0.5,
		overlap = 0.2727,
		reverse_on_prev = true,
	}),

	zoom_out = preset({
		effect = "zoom-out",
		scope = "full",
		duration = 0.40,
		zoom_out_scale = 0.3, -- outgoing shrink target (0.05..1.0)
		reverse_on_prev = true,
	}),

	bend = preset({
		effect = "bend", -- 3D perspective cube-face hinge fold
		scope = "full",
		duration = 0.55,
		reverse_on_prev = true,
	}),
}

--------------------------------------------------------------------------------
-- 2. Special Workspace Reveal & Hide Presets (`SUPER + U`)
--------------------------------------------------------------------------------

M.special_presets = {
	ember_dissolve = preset({
		special_effect = "ember-dissolve", -- particle-scroll | ember-dissolve | none
		special_duration = 0.35, -- seconds (0.05..5.0)
		special_accent = "#a78bfa", -- molten edge hex color
	}),

	particle_scroll = preset({
		special_effect = "particle-scroll",
		special_duration = 0.50,
		special_accent = "#a78bfa",
	}),

	off = preset({
		special_effect = "none",
	}),
}

--------------------------------------------------------------------------------
-- 3. Window Management Action Presets (Top-Level & Sub-Level)
--------------------------------------------------------------------------------

M.window_open_presets = {
	holo_materialize = preset({ window_open_effect = "holo-materialize", window_open_duration = 0.30 }),
	warp_bloom = preset({ window_open_effect = "warp-bloom", window_open_duration = 0.30 }),
	ember_ignite = preset({ window_open_effect = "ember-ignite", window_open_duration = 0.30 }),
	off = preset({ window_open_effect = "none" }),
}

M.window_close_presets = {
	ember_vaporize = preset({ window_close_effect = "ember-vaporize", window_close_duration = 0.30 }),
	singularity_collapse = preset({ window_close_effect = "singularity-collapse", window_close_duration = 0.32 }),
	phase_shatter = preset({ window_close_effect = "phase-shatter", window_close_duration = 0.30 }),
	off = preset({ window_close_effect = "none" }),
}

M.window_focus_presets = {
	pulse_halo = preset({ window_focus_effect = "pulse-halo", window_focus_duration = 0.28 }),
	prism_sweep = preset({ window_focus_effect = "prism-sweep", window_focus_duration = 0.30 }),
	off = preset({ window_focus_effect = "none" }),
}

M.window_fullscreen_presets = {
	shockwave_expand = preset({ window_fullscreen_effect = "shockwave-expand", window_fullscreen_duration = 0.32 }),
	prism_flash = preset({ window_fullscreen_effect = "prism-flash", window_fullscreen_duration = 0.32 }),
	off = preset({ window_fullscreen_effect = "none" }),
}

M.window_float_presets = {
	levitate_ripple = preset({ window_float_effect = "levitate-ripple", window_float_duration = 0.32 }),
	phase_ring = preset({ window_float_effect = "phase-ring", window_float_duration = 0.32 }),
	off = preset({ window_float_effect = "none" }),
}

M.window_move_ws_presets = {
	portal_eject = preset({ window_move_ws_effect = "portal-eject", window_move_ws_duration = 0.30 }),
	off = preset({ window_move_ws_effect = "none" }),
}

M.window_action_bundles = {
	-- Balanced futuristic suite (fast, fluid, violet + cyan palette)
	cyber_fluid = preset({
		window_open_effect = "holo-materialize",
		window_open_duration = 0.30,
		window_close_effect = "ember-vaporize",
		window_close_duration = 0.30,
		window_focus_effect = "pulse-halo",
		window_focus_duration = 0.28,
		window_fullscreen_effect = "shockwave-expand",
		window_fullscreen_duration = 0.32,
		window_float_effect = "levitate-ripple",
		window_float_duration = 0.32,
		window_move_ws_effect = "portal-eject",
		window_move_ws_duration = 0.30,
		window_accent = "#a78bfa",
		window_accent_secondary = "#38bdf8",
	}),

	-- Portal / optical refraction focus
	chromatic_suite = preset({
		window_open_effect = "warp-bloom",
		window_open_duration = 0.30,
		window_close_effect = "singularity-collapse",
		window_close_duration = 0.32,
		window_focus_effect = "prism-sweep",
		window_focus_duration = 0.30,
		window_fullscreen_effect = "prism-flash",
		window_fullscreen_duration = 0.32,
		window_float_effect = "phase-ring",
		window_float_duration = 0.32,
		window_move_ws_effect = "portal-eject",
		window_move_ws_duration = 0.30,
		window_accent = "#a78bfa",
		window_accent_secondary = "#38bdf8",
	}),
}

--------------------------------------------------------------------------------
-- 4. Flame Wrap Presets (Notifications / Overlays / Focused Window)
--------------------------------------------------------------------------------

M.flame_presets = {
	-- Dynamic electric-blue top flames (#4f8aff) with tight sides & bottom halo
	canvasui_blue = preset({
		window_effect = "flame-wrap", -- flame-wrap | none (master switch)
		flame_target = "layer", -- layer | window | both | none
		flame_layer_regex = "^quickshell-notifications$", -- ECMAScript regex matching layer namespace
		flame_color = "#4f8aff",
		flame_intensity = 1.15,
		flame_spread = 10.0,
		flame_height = 115.0,
		flame_scale = 0.55,
		flame_speed = 0.95,
		flame_radius = 10.0,
		flame_ember = 1.00,
		flame_smoke = 0.0,
		flame_scorch = 0.0,
		flame_rim = 0.0,
		flame_turbulence = 0.60,
		flame_turbulence_scale = 1.60,
		flame_turbulence_reach = 5.0,
		flame_sparks = 0.0,
		flame_spark_speed = 1.00,
		flame_spark_density = 1.00,
		flame_spark_size = 0.35,
	}),

	-- Electric violet (#a78bfa) with rising sparks
	canvasui_violet = preset({
		window_effect = "flame-wrap",
		flame_target = "layer",
		flame_layer_regex = "^quickshell-notifications$",
		flame_color = "#a78bfa",
		flame_intensity = 0.45,
		flame_spread = 10.0,
		flame_height = 95.0,
		flame_scale = 0.50,
		flame_speed = 0.85,
		flame_radius = 10.0,
		flame_ember = 1.05,
		flame_smoke = 0.0,
		flame_scorch = 0.0,
		flame_rim = 0.0,
		flame_turbulence = 0.45,
		flame_turbulence_scale = 1.60,
		flame_turbulence_reach = 5.0,
		flame_sparks = 1.65,
		flame_spark_speed = 0.65,
		flame_spark_density = 2.20,
		flame_spark_size = 0.65,
	}),

	notifications_and_osd = preset({
		window_effect = "flame-wrap",
		flame_target = "layer",
		flame_layer_regex = "^quickshell-(notifications|osd|media)$",
	}),

	focused_window = preset({
		window_effect = "flame-wrap",
		flame_target = "window",
	}),

	off = preset({
		window_effect = "none",
		flame_target = "none",
	}),
}

M.flame_presets.notifications = M.flame_presets.canvasui_violet

--------------------------------------------------------------------------------
-- 5. Composable Apply & Keybind Helpers
--------------------------------------------------------------------------------

--- Merge one or more partial `HL.ConfigOpt.Plugin.HyprshadersTransitions` tables
--- and apply them via `hl.config(...)`.
---@param ... HL.ConfigOpt.Plugin.HyprshadersTransitions
function M.apply(...)
	if not M.is_loaded() then
		return
	end
	---@type HL.ConfigOpt.Plugin.HyprshadersTransitions
	local merged = {}
	for i = 1, select("#", ...) do
		local tbl = select(i, ...)
		if type(tbl) == "table" then
			for k, v in pairs(tbl) do
				merged[k] = v
			end
		end
	end
	hl.config({
		plugin = {
			hyprshaders_transitions = merged,
		},
	})
end

local EFFECT_ORDER = {
	"chromatic_portal",
	"zoom_through",
	"zoom_out",
	"bend",
}
local current_effect_idx = 1

--- Cycle to the next workspace transition preset (great for a keybind!).
function M.cycle_effect()
	if not M.is_loaded() then
		return
	end
	current_effect_idx = (current_effect_idx % #EFFECT_ORDER) + 1
	local key = EFFECT_ORDER[current_effect_idx]
	local p = M.workspace_presets[key]
	M.apply(p)
	pcall(
		hl.exec_cmd,
		string.format('notify-send -t 1800 "Workspace Transition" "%s (%s)"', p.effect, p.scope or "full")
	)
end

--- Toggle Flame Wrap on notifications on/off.
function M.toggle_flame()
	if not M.is_loaded() then
		return
	end
	local cur = hl.get_config("plugin.hyprshaders_transitions.flame_target")
	if cur == "none" then
		M.apply(M.flame_presets.notifications)
	else
		M.apply(M.flame_presets.off)
	end
end

--- Master toggle for all plugin effects.
function M.toggle_enabled()
	if not M.is_loaded() then
		return
	end
	local cur = hl.get_config("plugin.hyprshaders_transitions.enabled")
	M.apply({ enabled = not cur })
end

--------------------------------------------------------------------------------
-- 6. Default Startup Setup
--------------------------------------------------------------------------------

if M.ensure_loaded() then
	M.apply(
		{ enabled = true },
		M.workspace_presets.chromatic_portal,
		M.special_presets.ember_dissolve,
		M.window_action_bundles.cyber_fluid,
		M.flame_presets.notifications
	)
end

-- Example optional keybinds (uncomment or place in UserConfigs/UserKeybinds.lua):
-- hl.bind("SUPER + ALT + T", M.cycle_effect, { description = "Cycle workspace transition effect" })
-- hl.bind("SUPER + ALT + F", M.toggle_flame, { description = "Toggle notification Flame Wrap" })

return M
