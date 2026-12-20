#pragma once
#include "types.h"
#include "settings.h"
#include "local_cvars.h"
template<typename t>
struct an_var
{
	an_var(t* value, string category, string name)
	{
		this->value = value;
		this->category = category;
		this->name = name;
	}

	void write(string path)
	{
		WritePrivateProfileStringA(category.c_str(), name.c_str(), to_str(*value).c_str()/*std::is_same<t, bool>() ? *value ? "true" : "false" : std::is_same<t, float>() ? to_str((float)*value).c_str() : to_str((int)*value).c_str()*/, path.c_str());
	}

	void parse(string path)
	{
		char sz_value[64] = { '\0' };
		GetPrivateProfileStringA(category.c_str(), name.c_str(), "", sz_value, sizeof(sz_value), path.c_str());
		if (sz_value[0] != '\0')
		{
			*value = (t)(std::is_same<t, float>() ? (float)atof(sz_value) : atoi(sz_value));
		}
	}

	t* value;
	string category, name;
};

namespace Menu
{
	extern int current_layout;
	extern int nl_surface_mode;
	extern int nl_custom_accent;
}

namespace configs
{
	inline deque<an_var<int>> ints;
	inline deque<an_var<bool>> bools;
	inline deque<an_var<float>> floats;

	inline string strip_extension(const string& file)
	{
		size_t slash = file.find_last_of("\\/");
		size_t dot = file.find_last_of('.');
		if (dot != string::npos && (slash == string::npos || dot > slash))
		{
			string ext = file.substr(dot);
			if (_stricmp(ext.c_str(), ".txt") == 0 || _stricmp(ext.c_str(), ".ini") == 0)
				return file.substr(0, dot);
		}
		return file;
	}

	inline string config_path(const string& file)
	{
		return "C:/obsidian/configs/" + strip_extension(file) + ".ini";
	}

	inline string resolve_existing_config(const string& file)
	{
		string name = strip_extension(file);
		string candidates[] = {
			"C:/obsidian/configs/" + name + ".ini",
			"C:/obsidian/configs/" + name + ".txt",
			"scripts/configs/" + name + ".ini",
			"scripts/configs/" + name + ".txt",
			"obsidian/configs/" + name + ".ini",
			"cstrike/configs/" + name + ".ini"
		};
		for (const auto& c : candidates)
		{
			if (_access(c.c_str(), 0) != -1) return c;
		}
		return "";
	}

	inline void on_inject()
	{
		CreateDirectoryA("C:/obsidian", NULL);
		CreateDirectoryA("C:/obsidian/configs", NULL);

		// Idempotent: preview/inject gọi nhiều lần không nhân đôi biến
		bools.clear();
		ints.clear();
		floats.clear();

		bools.push_back(an_var<bool>(&sets->info.opened, "information", "opened"));
		ints.push_back(an_var<int>(&sets->info.x, "information", "x"));
		ints.push_back(an_var<int>(&sets->info.y, "information", "y"));

		bools.push_back(an_var<bool>(&sets->spec.opened, "spectators", "opened"));
		ints.push_back(an_var<int>(&sets->spec.x, "spectators", "x"));
		ints.push_back(an_var<int>(&sets->spec.y, "spectators", "y"));

		bools.push_back(an_var<bool>(&sets->legit.enabled, "legit.main", "enabled"));
		bools.push_back(an_var<bool>(&sets->legit.knifebot, "legit.main", "knifebot"));

		bools.push_back(an_var<bool>(&sets->legit.backtrack.enabled, "legit.backtrack", "enabled"));
		bools.push_back(an_var<bool>(&sets->legit.backtrack.hitbox[0], "legit.backtrack", "hitbox_head"));
		bools.push_back(an_var<bool>(&sets->legit.backtrack.hitbox[1], "legit.backtrack", "hitbox_chest"));
		bools.push_back(an_var<bool>(&sets->legit.backtrack.hitbox[2], "legit.backtrack", "hitbox_pelvis"));
		bools.push_back(an_var<bool>(&sets->legit.backtrack.hitbox[3], "legit.backtrack", "hitbox_arms"));
		bools.push_back(an_var<bool>(&sets->legit.backtrack.hitbox[4], "legit.backtrack", "hitbox_legs"));
		bools.push_back(an_var<bool>(&sets->legit.backtrack.style[0], "legit.backtrack", "style_chams"));
		bools.push_back(an_var<bool>(&sets->legit.backtrack.style[1], "legit.backtrack", "style_dots"));
		bools.push_back(an_var<bool>(&sets->legit.backtrack.style[2], "legit.backtrack", "style_best"));
		bools.push_back(an_var<bool>(&sets->legit.backtrack.style[3], "legit.backtrack", "style_last"));
		ints.push_back(an_var<int>(&sets->legit.backtrack.ticks, "legit.backtrack", "ticks"));

		bools.push_back(an_var<bool>(&sets->legit.aim.hitbox[0], "legit.aim", "hitbox_head"));
		bools.push_back(an_var<bool>(&sets->legit.aim.hitbox[1], "legit.aim", "hitbox_chest"));
		bools.push_back(an_var<bool>(&sets->legit.aim.hitbox[2], "legit.aim", "hitbox_pelvis"));
		bools.push_back(an_var<bool>(&sets->legit.aim.hitbox[3], "legit.aim", "hitbox_arms"));
		bools.push_back(an_var<bool>(&sets->legit.aim.hitbox[4], "legit.aim", "hitbox_legs"));
		floats.push_back(an_var<float>(&sets->legit.aim.fov, "legit.aim", "fov"));
		floats.push_back(an_var<float>(&sets->legit.aim.smooth[0], "legit.aim", "smooth_x"));
		floats.push_back(an_var<float>(&sets->legit.aim.smooth[1], "legit.aim", "smooth_y"));
		floats.push_back(an_var<float>(&sets->legit.aim.rcs[0], "legit.aim", "rcs_x"));
		floats.push_back(an_var<float>(&sets->legit.aim.rcs[1], "legit.aim", "rcs_y"));
		floats.push_back(an_var<float>(&sets->legit.aim.humanize[0], "legit.aim", "humanize_x"));
		floats.push_back(an_var<float>(&sets->legit.aim.humanize[1], "legit.aim", "humanize_y"));
		floats.push_back(an_var<float>(&sets->legit.aim.kill_delay, "legit.aim", "kill_delay"));
		floats.push_back(an_var<float>(&sets->legit.aim.shot_delay, "legit.aim", "shot_delay"));

		bools.push_back(an_var<bool>(&sets->legit.trigger._enabled, "legit.trigger", "enabled"));
		bools.push_back(an_var<bool>(&sets->legit.trigger.bind.hold, "legit.trigger", "bind.hold"));
		ints.push_back(an_var<int>(&sets->legit.trigger.bind.key, "legit.trigger", "bind.key"));
		bools.push_back(an_var<bool>(&sets->legit.trigger.hitbox[0], "legit.trigger", "hitbox_head"));
		bools.push_back(an_var<bool>(&sets->legit.trigger.hitbox[1], "legit.trigger", "hitbox_chest"));
		bools.push_back(an_var<bool>(&sets->legit.trigger.hitbox[2], "legit.trigger", "hitbox_pelvis"));
		bools.push_back(an_var<bool>(&sets->legit.trigger.hitbox[3], "legit.trigger", "hitbox_arms"));
		bools.push_back(an_var<bool>(&sets->legit.trigger.hitbox[4], "legit.trigger", "hitbox_legs"));
		floats.push_back(an_var<float>(&sets->legit.trigger.delay, "legit.trigger", "delay"));

		//bools.push_back(an_var<bool>(&sets->rage.autoscope, "rage.other", "autoscope"));
		bools.push_back(an_var<bool>(&sets->rage.autowall, "rage.other", "autowall"));
		bools.push_back(an_var<bool>(&sets->rage.autoshoot, "rage.other", "autoshoot"));
		bools.push_back(an_var<bool>(&sets->rage.autostop, "rage.other", "autostop"));
		bools.push_back(an_var<bool>(&sets->rage.silent, "rage.other", "silent"));
		floats.push_back(an_var<float>(&sets->rage.hitchance, "rage.other", "hitchance"));

		bools.push_back(an_var<bool>(&sets->visuals.enabled, "visuals.main", "enabled"));
		bools.push_back(an_var<bool>(&sets->visuals.friends, "visuals.main", "friends"));
		ints.push_back(an_var<int>(&sets->visuals.chams, "visuals.chams", "type"));
		ints.push_back(an_var<int>(&sets->visuals.chams_t.r, "visuals.chams", "chams_t.r"));
		ints.push_back(an_var<int>(&sets->visuals.chams_t.g, "visuals.chams", "chams_t.g"));
		ints.push_back(an_var<int>(&sets->visuals.chams_t.b, "visuals.chams", "chams_t.b"));
		ints.push_back(an_var<int>(&sets->visuals.chams_t.a, "visuals.chams", "chams_t.a"));
		ints.push_back(an_var<int>(&sets->visuals.chams_ct.r, "visuals.chams", "chams_ct.r"));
		ints.push_back(an_var<int>(&sets->visuals.chams_ct.g, "visuals.chams", "chams_ct.g"));
		ints.push_back(an_var<int>(&sets->visuals.chams_ct.b, "visuals.chams", "chams_ct.b"));
		ints.push_back(an_var<int>(&sets->visuals.chams_ct.a, "visuals.chams", "chams_ct.a"));
		bools.push_back(an_var<bool>(&sets->visuals.chams_style[0], "visuals.chams", "style_invis"));
		bools.push_back(an_var<bool>(&sets->visuals.chams_style[1], "visuals.chams", "style_shine"));
		bools.push_back(an_var<bool>(&sets->visuals.chams_style[2], "visuals.chams", "style_glow"));
		bools.push_back(an_var<bool>(&sets->visuals.other_chams[0], "visuals.chams", "chams_weapon"));
		bools.push_back(an_var<bool>(&sets->visuals.other_chams[1], "visuals.chams", "chams_dropped"));
		bools.push_back(an_var<bool>(&sets->visuals.other_chams[2], "visuals.chams", "asus_props"));
		bools.push_back(an_var<bool>(&sets->visuals.other_style[0], "visuals.chams", "other_chams"));
		bools.push_back(an_var<bool>(&sets->visuals.other_style[1], "visuals.chams", "other_color"));
		bools.push_back(an_var<bool>(&sets->visuals.other_style[2], "visuals.chams", "other_invis"));
		bools.push_back(an_var<bool>(&sets->visuals.other_style[3], "visuals.chams", "other_shine"));
		bools.push_back(an_var<bool>(&sets->visuals.other_style[4], "visuals.chams", "other_glow"));
		ints.push_back(an_var<int>(&sets->visuals.crosshair, "visuals.other", "crosshair"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_filter[0], "visuals.esp", "player"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_filter[1], "visuals.esp", "dropped_weapon"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_filter[2], "visuals.esp", "drop_nade"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_filter[3], "visuals.esp", "throw_nade"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_filter[4], "visuals.esp", "bomb"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_filter[5], "visuals.esp", "defusers"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_show[0], "visuals.esp", "name"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_show[1], "visuals.esp", "box"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_show[2], "visuals.esp", "player_weapon"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_show[3], "visuals.esp", "lines"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_bar[0], "visuals.esp", "healthbar"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_bar[1], "visuals.esp", "armorbar"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_bar[2], "visuals.esp", "player_ammobar"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_bar[3], "visuals.esp", "weapon_ammobar"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_check[0], "visuals.esp", "invisible"));
		bools.push_back(an_var<bool>(&sets->visuals.defuser_only_if_need, "visuals.esp", "defuser_only_if_need"));
		ints.push_back(an_var<int>(&sets->visuals.esp_t.r, "visuals.esp", "esp_t.r"));
		ints.push_back(an_var<int>(&sets->visuals.esp_t.g, "visuals.esp", "esp_t.g"));
		ints.push_back(an_var<int>(&sets->visuals.esp_t.b, "visuals.esp", "esp_t.b"));
		ints.push_back(an_var<int>(&sets->visuals.esp_t.a, "visuals.esp", "esp_t.a"));
		ints.push_back(an_var<int>(&sets->visuals.esp_ct.r, "visuals.esp", "esp_ct.r"));
		ints.push_back(an_var<int>(&sets->visuals.esp_ct.g, "visuals.esp", "esp_ct.g"));
		ints.push_back(an_var<int>(&sets->visuals.esp_ct.b, "visuals.esp", "esp_ct.b"));
		ints.push_back(an_var<int>(&sets->visuals.esp_ct.a, "visuals.esp", "esp_ct.a"));
		bools.push_back(an_var<bool>(&sets->visuals.fade, "visuals.esp", "fade"));
		//bools.push_back(an_var<bool>(&sets->visuals.fancy_w2s, "visuals.esp", "fancy_w2s"));

		//TODO : info_style

		ints.push_back(an_var<int>(&sets->visuals.ak47_skin, "visuals.other", "ak47_skin"));
		ints.push_back(an_var<int>(&sets->visuals.deagle_skin, "visuals.other", "deagle_skin"));
		ints.push_back(an_var<int>(&sets->visuals.knife_skin, "visuals.other", "knife_skin"));
		bools.push_back(an_var<bool>(&sets->visuals.other_skins[0], "visuals.other", "skin_for_c4"));
		bools.push_back(an_var<bool>(&sets->visuals.other_skins[1], "visuals.other", "skins_for_grenades"));
		bools.push_back(an_var<bool>(&sets->visuals.hitmarker, "visuals.other", "hitmarker"));
		bools.push_back(an_var<bool>(&sets->visuals.bomb_timer, "visuals.other", "bomb_timer"));
		bools.push_back(an_var<bool>(&sets->visuals.remove[0], "visuals.other", "remove_smoke"));
		bools.push_back(an_var<bool>(&sets->visuals.remove[1], "visuals.other", "remove_flash"));

		bools.push_back(an_var<bool>(&sets->legit.aim.auto_crouch, "legit.aim", "auto_crouch"));
		bools.push_back(an_var<bool>(&sets->legit.aim.predicted_position, "legit.aim", "predicted_position"));
		bools.push_back(an_var<bool>(&sets->legit.aim.norecoil, "legit.aim", "norecoil"));
		ints.push_back(an_var<int>(&sets->legit.aim.silent_mode, "legit.aim", "silent_mode"));
		ints.push_back(an_var<int>(&sets->legit.aim.fov_selection, "legit.aim", "fov_selection"));
		ints.push_back(an_var<int>(&sets->legit.aim.aim_usage, "legit.aim", "aim_usage"));

		bools.push_back(an_var<bool>(&sets->misc.autopistol, "misc", "autopistol"));
		bools.push_back(an_var<bool>(&sets->misc.autojump, "misc", "autojump"));
		bools.push_back(an_var<bool>(&sets->misc.autostrafer, "misc", "autostrafer"));
		ints.push_back(an_var<int>(&sets->misc.aj_percent, "misc", "aj_percent"));
		bools.push_back(an_var<bool>(&sets->misc.killshot, "misc", "killshot"));

		bools.push_back(an_var<bool>(&sets->misc.pure_bypass, "misc", "pure_bypass"));
		bools.push_back(an_var<bool>(&sets->misc.fast_ladder, "misc", "fast_ladder"));
		bools.push_back(an_var<bool>(&sets->misc.antismac, "misc", "antismac"));
		bools.push_back(an_var<bool>(&sets->misc.circle_strafe, "misc", "circle_strafe"));
		bools.push_back(an_var<bool>(&sets->misc.edge_jump, "misc", "edge_jump"));
		bools.push_back(an_var<bool>(&sets->misc.fl_spam_always, "misc", "fl_spam_always"));
		bools.push_back(an_var<bool>(&sets->misc.fl_spam.hold, "misc", "fl_spam.hold"));
		ints.push_back(an_var<int>(&sets->misc.fl_spam.key, "misc", "fl_spam.key"));
		bools.push_back(an_var<bool>(&sets->misc.lag_spam.hold, "misc", "lag_spam.hold"));
		ints.push_back(an_var<int>(&sets->misc.lag_spam.key, "misc", "lag_spam.key"));
		ints.push_back(an_var<int>(&sets->misc.lag_factor, "misc", "lag_factor"));
		bools.push_back(an_var<bool>(&sets->misc.airstuck.hold, "misc", "airstuck.hold"));
		ints.push_back(an_var<int>(&sets->misc.airstuck.key, "misc", "airstuck.key"));
		bools.push_back(an_var<bool>(&sets->misc.slowmotion.hold, "misc", "slowmotion.hold"));
		ints.push_back(an_var<int>(&sets->misc.slowmotion.key, "misc", "slowmotion.key"));
		ints.push_back(an_var<int>(&sets->misc.sm_speed, "misc", "sm_speed"));

		// ---- Neverlose v4 visual style options ----
		bools.push_back(an_var<bool>(&sets->visuals.esp_local, "visuals.esp", "esp_local"));
		bools.push_back(an_var<bool>(&sets->visuals.anti_radar_spin, "visuals.esp", "anti_radar_spin"));
		ints.push_back(an_var<int>(&sets->visuals.esp_box_style, "visuals.nl", "esp_box_style"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_box_fill, "visuals.nl", "esp_box_fill"));
		bools.push_back(an_var<bool>(&sets->visuals.esp_wpn_icon, "visuals.nl", "esp_wpn_icon"));
		floats.push_back(an_var<float>(&sets->visuals.chams_glow, "visuals.nl", "chams_glow"));
		bools.push_back(an_var<bool>(&sets->visuals.wpn_chams, "visuals.nl", "wpn_chams"));
		ints.push_back(an_var<int>(&sets->visuals.last_chams, "visuals.nl", "last_chams"));
		ints.push_back(an_var<int>(&sets->visuals.last_head_acc, "visuals.nl", "last_head_acc"));
		ints.push_back(an_var<int>(&sets->visuals.wings_style, "visuals.nl", "wings_style"));
		ints.push_back(an_var<int>(&sets->visuals.circle_style, "visuals.nl", "circle_style"));

		// ---- Ragebot & Anti-Aim ----
		bools.push_back(an_var<bool>(&sets->rage.enabled, "rage.main", "enabled"));
		bools.push_back(an_var<bool>(&sets->rage.autoscope, "rage.other", "autoscope"));
		bools.push_back(an_var<bool>(&sets->rage.magic_bullet, "rage.other", "magic_bullet"));
		bools.push_back(an_var<bool>(&sets->rage.no_recoil, "rage.other", "no_recoil"));
		bools.push_back(an_var<bool>(&sets->rage.no_spread, "rage.other", "no_spread"));
		bools.push_back(an_var<bool>(&sets->rage.anti_aim, "rage.antiaim", "anti_aim"));
		bools.push_back(an_var<bool>(&sets->rage.spinbot, "rage.antiaim", "spinbot"));
		ints.push_back(an_var<int>(&sets->rage.pitch_aa, "rage.antiaim", "pitch_aa"));
		ints.push_back(an_var<int>(&sets->rage.yaw_aa, "rage.antiaim", "yaw_aa"));
		floats.push_back(an_var<float>(&sets->rage.spin_speed, "rage.antiaim", "spin_speed"));
		ints.push_back(an_var<int>(&sets->rage.spin_mode, "rage.antiaim", "spin_mode"));
		floats.push_back(an_var<float>(&sets->rage.min_damage_visible, "rage.other", "min_damage_visible"));
		floats.push_back(an_var<float>(&sets->rage.min_damage_autowall, "rage.other", "min_damage_autowall"));
		ints.push_back(an_var<int>(&sets->rage.body_aim_mode, "rage.other", "body_aim_mode"));
		for (int i = 0; i < 5; i++)
			bools.push_back(an_var<bool>(&sets->rage.hitbox[i], "rage.other", "hitbox_" + to_str(i)));

		// ---- Legit Aim extras ----
		bools.push_back(an_var<bool>(&sets->legit.aim.disable_flashed, "legit.aim", "disable_flashed"));
		bools.push_back(an_var<bool>(&sets->legit.aim.disable_in_smoke, "legit.aim", "disable_in_smoke"));
		bools.push_back(an_var<bool>(&sets->legit.aim.disable_in_jump, "legit.aim", "disable_in_jump"));
		bools.push_back(an_var<bool>(&sets->legit.aim.draw_fov, "legit.aim", "draw_fov"));
		bools.push_back(an_var<bool>(&sets->legit.aim.use_first_bullet_settings, "legit.aim", "use_first_bullet_settings"));
		floats.push_back(an_var<float>(&sets->legit.aim.other_fov, "legit.aim", "other_fov"));
		floats.push_back(an_var<float>(&sets->legit.aim.other_smooth[0], "legit.aim", "other_smooth_x"));
		floats.push_back(an_var<float>(&sets->legit.aim.other_smooth[1], "legit.aim", "other_smooth_y"));
		bools.push_back(an_var<bool>(&sets->legit.aim.enable_rcs, "legit.aim", "enable_rcs"));
		bools.push_back(an_var<bool>(&sets->legit.aim.standalone_rcs, "legit.aim", "standalone_rcs"));

		// ---- Visuals extras ----
		bools.push_back(an_var<bool>(&sets->visuals.chams_ignore_local, "visuals.chams", "chams_ignore_local"));
		ints.push_back(an_var<int>(&sets->visuals.hand_chams, "visuals.chams", "hand_chams"));
		ints.push_back(an_var<int>(&sets->visuals.hand_color.r, "visuals.chams", "hand_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.hand_color.g, "visuals.chams", "hand_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.hand_color.b, "visuals.chams", "hand_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.hand_color.a, "visuals.chams", "hand_color.a"));
		floats.push_back(an_var<float>(&sets->visuals.viewmodel_fov, "visuals.other", "viewmodel_fov"));
		floats.push_back(an_var<float>(&sets->visuals.fov, "visuals.other", "fov"));
		bools.push_back(an_var<bool>(&sets->visuals.enable_custom_model, "visuals.other", "enable_custom_model"));
		bools.push_back(an_var<bool>(&sets->visuals.custom_model_local_only, "visuals.other", "custom_model_local_only"));
		ints.push_back(an_var<int>(&sets->visuals.model_selection, "visuals.other", "model_selection"));
		bools.push_back(an_var<bool>(&sets->visuals.skeleton, "visuals.other", "skeleton"));
		bools.push_back(an_var<bool>(&sets->visuals.nightmode, "visuals.other", "nightmode"));
		floats.push_back(an_var<float>(&sets->visuals.asus_walls, "visuals.other", "asus_walls"));
		bools.push_back(an_var<bool>(&sets->visuals.offscreen_esp, "visuals.other", "offscreen_esp"));
		floats.push_back(an_var<float>(&sets->visuals.oof_size, "visuals.other", "oof_size"));
		floats.push_back(an_var<float>(&sets->visuals.oof_radius, "visuals.other", "oof_radius"));
		bools.push_back(an_var<bool>(&sets->visuals.footstep_rings, "visuals.other", "footstep_rings"));
		bools.push_back(an_var<bool>(&sets->visuals.sound_esp, "visuals.other", "sound_esp"));
		bools.push_back(an_var<bool>(&sets->visuals.flag_hk, "visuals.other", "flag_hk"));
		bools.push_back(an_var<bool>(&sets->visuals.flag_scoped, "visuals.other", "flag_scoped"));
		bools.push_back(an_var<bool>(&sets->visuals.flag_reloading, "visuals.other", "flag_reloading"));
		bools.push_back(an_var<bool>(&sets->visuals.flag_flashed, "visuals.other", "flag_flashed"));
		ints.push_back(an_var<int>(&sets->visuals.head_accessory, "visuals.hat", "head_accessory"));
		ints.push_back(an_var<int>(&sets->visuals.head_accessory_color.r, "visuals.hat", "head_accessory_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.head_accessory_color.g, "visuals.hat", "head_accessory_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.head_accessory_color.b, "visuals.hat", "head_accessory_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.head_accessory_color.a, "visuals.hat", "head_accessory_color.a"));
		floats.push_back(an_var<float>(&sets->visuals.head_accessory_size, "visuals.hat", "head_accessory_size"));
		floats.push_back(an_var<float>(&sets->visuals.head_accessory_height, "visuals.hat", "head_accessory_height"));
		bools.push_back(an_var<bool>(&sets->visuals.energy_wings, "visuals.fx", "energy_wings"));
		ints.push_back(an_var<int>(&sets->visuals.energy_wings_color.r, "visuals.fx", "energy_wings_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.energy_wings_color.g, "visuals.fx", "energy_wings_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.energy_wings_color.b, "visuals.fx", "energy_wings_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.energy_wings_color.a, "visuals.fx", "energy_wings_color.a"));
		floats.push_back(an_var<float>(&sets->visuals.energy_wings_size, "visuals.fx", "energy_wings_size"));
		bools.push_back(an_var<bool>(&sets->visuals.magic_circle, "visuals.fx", "magic_circle"));
		ints.push_back(an_var<int>(&sets->visuals.magic_circle_color.r, "visuals.fx", "magic_circle_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.magic_circle_color.g, "visuals.fx", "magic_circle_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.magic_circle_color.b, "visuals.fx", "magic_circle_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.magic_circle_color.a, "visuals.fx", "magic_circle_color.a"));
		floats.push_back(an_var<float>(&sets->visuals.magic_circle_size, "visuals.fx", "magic_circle_size"));
		bools.push_back(an_var<bool>(&sets->visuals.bullet_tracers, "visuals.fx", "bullet_tracers"));
		ints.push_back(an_var<int>(&sets->visuals.bullet_tracers_color.r, "visuals.fx", "bullet_tracers_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.bullet_tracers_color.g, "visuals.fx", "bullet_tracers_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.bullet_tracers_color.b, "visuals.fx", "bullet_tracers_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.bullet_tracers_color.a, "visuals.fx", "bullet_tracers_color.a"));
		floats.push_back(an_var<float>(&sets->visuals.bullet_tracers_duration, "visuals.fx", "bullet_tracers_duration"));
		bools.push_back(an_var<bool>(&sets->visuals.impact_rings, "visuals.fx", "impact_rings"));
		bools.push_back(an_var<bool>(&sets->visuals.laser_sight, "visuals.fx", "laser_sight"));
		ints.push_back(an_var<int>(&sets->visuals.laser_sight_color.r, "visuals.fx", "laser_sight_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.laser_sight_color.g, "visuals.fx", "laser_sight_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.laser_sight_color.b, "visuals.fx", "laser_sight_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.laser_sight_color.a, "visuals.fx", "laser_sight_color.a"));
		floats.push_back(an_var<float>(&sets->visuals.laser_sight_length, "visuals.fx", "laser_sight_length"));
		ints.push_back(an_var<int>(&sets->visuals.kill_effect, "visuals.fx", "kill_effect"));
		ints.push_back(an_var<int>(&sets->visuals.kill_effect_color.r, "visuals.fx", "kill_effect_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.kill_effect_color.g, "visuals.fx", "kill_effect_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.kill_effect_color.b, "visuals.fx", "kill_effect_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.kill_effect_color.a, "visuals.fx", "kill_effect_color.a"));
		bools.push_back(an_var<bool>(&sets->visuals.item_light_beams, "visuals.fx", "item_light_beams"));
		bools.push_back(an_var<bool>(&sets->visuals.screen_hit_pulse, "visuals.fx", "screen_hit_pulse"));
		bools.push_back(an_var<bool>(&sets->visuals.grenade_trajectory, "visuals.fx", "grenade_trajectory"));
		bools.push_back(an_var<bool>(&sets->visuals.grenade_warning, "visuals.fx", "grenade_warning"));
		bools.push_back(an_var<bool>(&sets->visuals.fov_circle, "visuals.fx", "fov_circle"));
		ints.push_back(an_var<int>(&sets->visuals.fov_circle_color.r, "visuals.fx", "fov_circle_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.fov_circle_color.g, "visuals.fx", "fov_circle_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.fov_circle_color.b, "visuals.fx", "fov_circle_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.fov_circle_color.a, "visuals.fx", "fov_circle_color.a"));
		bools.push_back(an_var<bool>(&sets->visuals.damage_indicator, "visuals.fx", "damage_indicator"));
		ints.push_back(an_var<int>(&sets->visuals.damage_indicator_color.r, "visuals.fx", "damage_indicator_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.damage_indicator_color.g, "visuals.fx", "damage_indicator_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.damage_indicator_color.b, "visuals.fx", "damage_indicator_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.damage_indicator_color.a, "visuals.fx", "damage_indicator_color.a"));
		ints.push_back(an_var<int>(&sets->visuals.health_bar_pos, "visuals.fx", "health_bar_pos"));
		ints.push_back(an_var<int>(&sets->visuals.armor_bar_pos, "visuals.fx", "armor_bar_pos"));
		ints.push_back(an_var<int>(&sets->visuals.name_pos, "visuals.fx", "name_pos"));
		ints.push_back(an_var<int>(&sets->visuals.weapon_pos, "visuals.fx", "weapon_pos"));
		ints.push_back(an_var<int>(&sets->visuals.hp_text_style, "visuals.fx", "hp_text_style"));
		bools.push_back(an_var<bool>(&sets->visuals.thirdperson, "visuals.thirdperson", "thirdperson"));
		floats.push_back(an_var<float>(&sets->visuals.thirdperson_dist, "visuals.thirdperson", "thirdperson_dist"));
		bools.push_back(an_var<bool>(&sets->visuals.thirdperson_reverse, "visuals.thirdperson", "thirdperson_reverse"));
		bools.push_back(an_var<bool>(&sets->visuals.rainbow_trail, "visuals.thirdperson", "rainbow_trail"));
		ints.push_back(an_var<int>(&sets->visuals.trail_mode, "visuals.thirdperson", "trail_mode"));
		floats.push_back(an_var<float>(&sets->visuals.trail_length, "visuals.thirdperson", "trail_length"));
		floats.push_back(an_var<float>(&sets->visuals.rainbow_trail_speed, "visuals.thirdperson", "rainbow_trail_speed"));

		// ---- Misc extras ----
		ints.push_back(an_var<int>(&sets->misc.fake_ping, "misc", "fake_ping"));
		bools.push_back(an_var<bool>(&sets->misc.fakelag_enabled, "misc", "fakelag_enabled"));
		ints.push_back(an_var<int>(&sets->misc.fakelag_limit, "misc", "fakelag_limit"));
		ints.push_back(an_var<int>(&sets->misc.fakelag_random, "misc", "fakelag_random"));
		bools.push_back(an_var<bool>(&sets->misc.slow_walk, "misc", "slow_walk"));
		floats.push_back(an_var<float>(&sets->misc.slow_walk_speed, "misc", "slow_walk_speed"));
		bools.push_back(an_var<bool>(&sets->misc.slow_walk_bind.hold, "misc", "slow_walk_bind.hold"));
		ints.push_back(an_var<int>(&sets->misc.slow_walk_bind.key, "misc", "slow_walk_bind.key"));
		bools.push_back(an_var<bool>(&sets->misc.fake_duck, "misc", "fake_duck"));
		bools.push_back(an_var<bool>(&sets->misc.fake_duck_bind.hold, "misc", "fake_duck_bind.hold"));
		ints.push_back(an_var<int>(&sets->misc.fake_duck_bind.key, "misc", "fake_duck_bind.key"));
		bools.push_back(an_var<bool>(&sets->misc.norecoil, "misc", "norecoil"));
		bools.push_back(an_var<bool>(&sets->misc.circle_strafe_bind.hold, "misc", "circle_strafe_bind.hold"));
		ints.push_back(an_var<int>(&sets->misc.circle_strafe_bind.key, "misc", "circle_strafe_bind.key"));
		bools.push_back(an_var<bool>(&sets->misc.edge_jump_bind.hold, "misc", "edge_jump_bind.hold"));
		ints.push_back(an_var<int>(&sets->misc.edge_jump_bind.key, "misc", "edge_jump_bind.key"));
		ints.push_back(an_var<int>(&sets->misc.draw_mode, "misc", "draw_mode"));
		floats.push_back(an_var<float>(&sets->misc.draw_time, "misc", "draw_time"));
		bools.push_back(an_var<bool>(&sets->misc.draw_start.hold, "misc", "draw_start.hold"));
		ints.push_back(an_var<int>(&sets->misc.draw_start.key, "misc", "draw_start.key"));
		bools.push_back(an_var<bool>(&sets->misc.draw_clear.hold, "misc", "draw_clear.hold"));
		ints.push_back(an_var<int>(&sets->misc.draw_clear.key, "misc", "draw_clear.key"));

		// ---- Extend Legit / Rage pack ----
		bools.push_back(an_var<bool>(&sets->legit.aim.sticky_aim, "legit.aim", "sticky_aim"));
		floats.push_back(an_var<float>(&sets->legit.aim.reaction_time, "legit.aim", "reaction_time"));
		ints.push_back(an_var<int>(&sets->legit.aim.smooth_curve, "legit.aim", "smooth_curve"));
		bools.push_back(an_var<bool>(&sets->legit.aim.per_weapon, "legit.aim", "per_weapon"));
		bools.push_back(an_var<bool>(&sets->legit.aim.auto_scope, "legit.aim", "auto_scope"));
		bools.push_back(an_var<bool>(&sets->legit.aim.auto_stop, "legit.aim", "auto_stop"));
		floats.push_back(an_var<float>(&sets->legit.trigger.reaction_time, "legit.trigger", "reaction_time"));
		floats.push_back(an_var<float>(&sets->legit.trigger.delay_jitter, "legit.trigger", "delay_jitter"));
		bools.push_back(an_var<bool>(&sets->legit.trigger.scope_only, "legit.trigger", "scope_only"));
		bools.push_back(an_var<bool>(&sets->legit.trigger.auto_scope, "legit.trigger", "auto_scope"));
		bools.push_back(an_var<bool>(&sets->rage.per_weapon, "rage.hvh", "per_weapon"));
		floats.push_back(an_var<float>(&sets->rage.multipoint, "rage.hvh", "multipoint"));
		bools.push_back(an_var<bool>(&sets->rage.safe_point, "rage.hvh", "safe_point"));
		bools.push_back(an_var<bool>(&sets->rage.wallbang_lethal, "rage.hvh", "wallbang_lethal"));
		// ---- HvH additions ----
		ints.push_back(an_var<int>(&sets->legit.backtrack.select_mode, "legit.backtrack", "select_mode"));
		bools.push_back(an_var<bool>(&sets->legit.backtrack.show_hud, "legit.backtrack", "show_hud"));
		ints.push_back(an_var<int>(&sets->rage.resolver_mode, "rage.hvh", "resolver_mode"));
		bools.push_back(an_var<bool>(&sets->rage.resolver_arrow, "rage.hvh", "resolver_arrow"));
		bools.push_back(an_var<bool>(&sets->rage.threat_priority, "rage.hvh", "threat_priority"));
		bools.push_back(an_var<bool>(&sets->rage.lethal_aim, "rage.hvh", "lethal_aim"));
		bools.push_back(an_var<bool>(&sets->rage.aa_jitter_random, "rage.hvh", "aa_jitter_random"));
		bools.push_back(an_var<bool>(&sets->rage.aa_disable_bind.hold, "rage.hvh", "aa_disable_bind.hold"));
		ints.push_back(an_var<int>(&sets->rage.aa_disable_bind.key, "rage.hvh", "aa_disable_bind.key"));
		bools.push_back(an_var<bool>(&sets->visuals.hvh_indicators, "visuals.hvh", "hvh_indicators"));
		bools.push_back(an_var<bool>(&sets->visuals.hvh_resolver_arrow, "visuals.hvh", "hvh_resolver_arrow"));
		bools.push_back(an_var<bool>(&sets->visuals.hvh_damage_log, "visuals.hvh", "hvh_damage_log"));
		bools.push_back(an_var<bool>(&sets->misc.fakelag_smart, "misc.hvh", "fakelag_smart"));
		bools.push_back(an_var<bool>(&sets->misc.fakelag_peek_only, "misc.hvh", "fakelag_peek_only"));
		bools.push_back(an_var<bool>(&sets->misc.auto_peek, "misc.hvh", "auto_peek"));
		bools.push_back(an_var<bool>(&sets->misc.auto_peek_bind.hold, "misc.hvh", "auto_peek_bind.hold"));
		ints.push_back(an_var<int>(&sets->misc.auto_peek_bind.key, "misc.hvh", "auto_peek_bind.key"));
		bools.push_back(an_var<bool>(&sets->misc.fast_stop, "misc.hvh", "fast_stop"));
		bools.push_back(an_var<bool>(&sets->misc.auto_knife, "misc.hvh", "auto_knife"));

		// ---- Menu ----
		bools.push_back(an_var<bool>(&sets->menu.opened, "menu", "opened"));
		ints.push_back(an_var<int>(&sets->menu.menu_key, "menu", "menu_key"));
		ints.push_back(an_var<int>(&sets->menu.cur_tab, "menu", "cur_tab"));
		ints.push_back(an_var<int>(&sets->menu.x, "menu", "x"));
		ints.push_back(an_var<int>(&sets->menu.y, "menu", "y"));
		for (int i = 0; i < 6; i++)
			bools.push_back(an_var<bool>(&sets->info.style[i], "information", "style_" + to_str(i)));
		ints.push_back(an_var<int>(&Menu::current_layout, "menu", "layout"));
		ints.push_back(an_var<int>(&Menu::nl_surface_mode, "menu", "surface_mode"));
		ints.push_back(an_var<int>(&Menu::nl_custom_accent, "menu", "custom_accent"));

		// ---- Bổ sung các field màu / phụ kiện còn thiếu ----
		ints.push_back(an_var<int>(&sets->misc.draw_color.r, "misc", "draw_color.r"));
		ints.push_back(an_var<int>(&sets->misc.draw_color.g, "misc", "draw_color.g"));
		ints.push_back(an_var<int>(&sets->misc.draw_color.b, "misc", "draw_color.b"));
		ints.push_back(an_var<int>(&sets->misc.draw_color.a, "misc", "draw_color.a"));
		ints.push_back(an_var<int>(&sets->visuals.impact_rings_color.r, "visuals.fx", "impact_rings_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.impact_rings_color.g, "visuals.fx", "impact_rings_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.impact_rings_color.b, "visuals.fx", "impact_rings_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.impact_rings_color.a, "visuals.fx", "impact_rings_color.a"));
		ints.push_back(an_var<int>(&sets->visuals.item_light_beams_color.r, "visuals.fx", "item_light_beams_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.item_light_beams_color.g, "visuals.fx", "item_light_beams_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.item_light_beams_color.b, "visuals.fx", "item_light_beams_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.item_light_beams_color.a, "visuals.fx", "item_light_beams_color.a"));
		ints.push_back(an_var<int>(&sets->visuals.screen_hit_pulse_color.r, "visuals.fx", "screen_hit_pulse_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.screen_hit_pulse_color.g, "visuals.fx", "screen_hit_pulse_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.screen_hit_pulse_color.b, "visuals.fx", "screen_hit_pulse_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.screen_hit_pulse_color.a, "visuals.fx", "screen_hit_pulse_color.a"));
		ints.push_back(an_var<int>(&sets->visuals.grenade_trajectory_color.r, "visuals.fx", "grenade_trajectory_color.r"));
		ints.push_back(an_var<int>(&sets->visuals.grenade_trajectory_color.g, "visuals.fx", "grenade_trajectory_color.g"));
		ints.push_back(an_var<int>(&sets->visuals.grenade_trajectory_color.b, "visuals.fx", "grenade_trajectory_color.b"));
		ints.push_back(an_var<int>(&sets->visuals.grenade_trajectory_color.a, "visuals.fx", "grenade_trajectory_color.a"));

		cvars.setup();
		// TODO: fix console variables saving/loading
		//for (auto cvar : cvars.all_cvars)
		//	floats.push_back(an_var<float>(&cvar.value, "console_variables", cvar.name));
	}

	inline bool write(string file)
	{
		if (file.empty()) return false;
		CreateDirectoryA("C:/obsidian", NULL);
		CreateDirectoryA("C:/obsidian/configs", NULL);
		string path = config_path(file);

		if (_access(path.c_str(), 0) == -1)
		{
			auto handle = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
			if (handle == INVALID_HANDLE_VALUE || !handle) return false;
			CloseHandle(handle);
		}

		for (auto var : bools) var.write(path);
		for (auto var : ints) var.write(path);
		for (auto var : floats) var.write(path);

		return true;
	}

	inline bool parse(string file)
	{
		if (file.empty()) return false;

		string path = resolve_existing_config(file);
		if (path.empty())
		{
			// File chưa tồn tại -> tạo mới với giá trị mặc định hiện tại
			if (!write(file)) return false;
			return false;
		}

		for (auto var : ints) var.parse(path);
		for (auto var : bools) var.parse(path);
		for (auto var : floats) var.parse(path);

		// Sync hotkey menu với biến vừa load
		extern void sync_menu_key_after_config_load();
		sync_menu_key_after_config_load();
		return true;
	}

	inline vector<string> parse_configs()
	{
		vector<string> configs;
		const char* dirs[] = { "C:/obsidian/configs/*.ini", "scripts/configs/*.ini", "obsidian/configs/*.ini" };
		for (const char* pattern : dirs)
		{
			WIN32_FIND_DATAA find_data;
			HANDLE file_handle = FindFirstFileA(pattern, &find_data);
			if (file_handle == INVALID_HANDLE_VALUE) continue;
			do
			{
				string fname(find_data.cFileName);
				string stem = strip_extension(fname);
				bool dup = false;
				for (auto& c : configs) if (_stricmp(c.c_str(), stem.c_str()) == 0) { dup = true; break; }
				if (!dup && stem != "." && stem != "..") configs.push_back(stem);
			} while (FindNextFileA(file_handle, &find_data));
			FindClose(file_handle);
		}
		return configs;
	}

}