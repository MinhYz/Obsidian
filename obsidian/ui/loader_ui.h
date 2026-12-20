#pragma once
#include "imgui.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <functional>

namespace ObsidianLoaderUI
{
	enum Stage
	{
		STAGE_IDLE = 0,
		STAGE_VERIFYING = 1,
		STAGE_SYNCING = 2,
		STAGE_READY = 3,
		STAGE_ERROR = 4
	};

	inline bool show_loader = true;
	inline int current_stage = STAGE_IDLE;
	inline float progress = 0.0f;
	inline int selected_target = 0;
	inline bool opt_auto_open_menu = true;
	inline bool on_attached_open_menu = false;
	inline std::string username = "MinhG";
	inline std::string subscription = "Lifetime access";

	// Real-injector hooks (preview keeps defaults and runs the simulated progress)
	inline bool simulate_progress = true;
	inline std::function<void()> on_launch = nullptr;
	inline std::string status_text = "";
	inline bool status_is_error = false;
	inline int profile_count = 2;
	inline const char* profile_names[2] = { "Counter-Strike: Source", "CS:S Local Preview" };
	inline const char* profile_subs[2]  = { "SteamPipe x86  ·  v92", "Standalone UI layout" };
	inline const char* select_label = "SELECT PROFILE";
	inline const char* auto_toggle_label = "Auto-open";

	inline ImU32 LerpCol(ImU32 a, ImU32 b, float t)
	{
		t = std::max(0.0f, std::min(1.0f, t));
		int ar = (a >> IM_COL32_R_SHIFT) & 0xFF, ag = (a >> IM_COL32_G_SHIFT) & 0xFF, ab = (a >> IM_COL32_B_SHIFT) & 0xFF, aa = (a >> IM_COL32_A_SHIFT) & 0xFF;
		int br = (b >> IM_COL32_R_SHIFT) & 0xFF, bg = (b >> IM_COL32_G_SHIFT) & 0xFF, bb = (b >> IM_COL32_B_SHIFT) & 0xFF, ba = (b >> IM_COL32_A_SHIFT) & 0xFF;
		return IM_COL32((int)(ar + (br - ar) * t), (int)(ag + (bg - ag) * t), (int)(ab + (bb - ab) * t), (int)(aa + (ba - aa) * t));
	}

	inline void StartSimulation()
	{
		progress = 0.0f;
		current_stage = STAGE_VERIFYING;
	}

	inline void ResetSimulation()
	{
		progress = 0.0f;
		current_stage = STAGE_IDLE;
	}

	inline void RenderLoader(bool* p_open = nullptr)
	{
		if (!show_loader) return;

		ImGuiIO& io = ImGui::GetIO();
		float dt = std::min(io.DeltaTime, 0.05f);

		// Fdiue/neverlose-last exact palette
		const ImU32 col_shell    = IM_COL32(13, 15, 22, 236);
		const ImU32 col_sidebar  = IM_COL32(18, 21, 30, 244);
		const ImU32 col_card     = IM_COL32(17, 19, 27, 238);
		const ImU32 col_elev     = IM_COL32(31, 38, 54, 255);
		const ImU32 col_border   = IM_COL32(31, 34, 44, 255);
		const ImU32 col_divider  = IM_COL32(28, 31, 40, 255);
		const ImU32 col_accent   = IM_COL32(75, 126, 255, 255);
		const ImU32 col_btn      = IM_COL32(59, 105, 224, 255);
		const ImU32 col_btn_hov  = IM_COL32(75, 126, 255, 255);
		const ImU32 col_badge_bg = IM_COL32(8, 27, 48, 255);
		const ImU32 col_badge_fg = IM_COL32(94, 185, 255, 255);
		const ImU32 col_text     = IM_COL32(226, 228, 235, 255);
		const ImU32 col_muted    = IM_COL32(146, 150, 162, 255);
		const ImU32 col_faint    = IM_COL32(94, 99, 112, 255);
		const ImU32 col_sw_off   = IM_COL32(29, 33, 43, 255);
		const ImU32 col_th_off   = IM_COL32(133, 144, 156, 255);
		const ImU32 col_ok       = IM_COL32(4, 120, 87, 255);

		if (simulate_progress && (current_stage == STAGE_VERIFYING || current_stage == STAGE_SYNCING))
		{
			progress = std::min(1.0f, progress + dt * 0.75f);
			if (current_stage == STAGE_VERIFYING && progress >= 0.45f)
				current_stage = STAGE_SYNCING;
			if (progress >= 1.0f)
			{
				current_stage = STAGE_READY;
				if (opt_auto_open_menu)
					on_attached_open_menu = true;
			}
		}

		const float win_w = 460.0f;
		const float win_h = 300.0f;
		const float rail_w = 158.0f;

		ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - win_w) * 0.5f, (io.DisplaySize.y - win_h) * 0.5f), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(win_w, win_h), ImGuiCond_Always);

		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));

		ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar;
		if (ImGui::Begin("ObsidianLauncherWindow", p_open, flags))
		{
			ImDrawList* dl = ImGui::GetWindowDrawList();
			ImVec2 wp = ImGui::GetWindowPos();

			// Multi-layer soft ambient shadow
			ImDrawList* bg_dl = ImGui::GetBackgroundDrawList();
			for (int s = 4; s >= 1; s--)
			{
				float pad = s * 5.0f;
				bg_dl->AddRectFilled(ImVec2(wp.x - pad, wp.y - pad + 6.0f), ImVec2(wp.x + win_w + pad, wp.y + win_h + pad + 6.0f), IM_COL32(0, 0, 0, 26), 14.0f + pad * 0.5f);
			}

			// Shell + Left Rail
			dl->AddRectFilled(wp, ImVec2(wp.x + win_w, wp.y + win_h), col_shell, 14.0f);
			dl->AddRectFilled(wp, ImVec2(wp.x + rail_w, wp.y + win_h), col_sidebar, 14.0f, ImDrawFlags_RoundCornersLeft);
			dl->AddLine(ImVec2(wp.x + rail_w, wp.y), ImVec2(wp.x + rail_w, wp.y + win_h), col_border, 1.0f);
			dl->AddRect(wp, ImVec2(wp.x + win_w, wp.y + win_h), col_border, 14.0f, 0, 1.0f);

			// Brand badge (OB)
			ImVec2 bm(wp.x + 14.0f, wp.y + 14.0f);
			dl->AddRectFilled(bm, ImVec2(bm.x + 30.0f, bm.y + 32.0f), col_badge_bg, 7.0f);
			ImVec2 ob_sz = ImGui::CalcTextSize("OB");
			dl->AddText(ImVec2(bm.x + (30.0f - ob_sz.x) * 0.5f, bm.y + (32.0f - ob_sz.y) * 0.5f), col_badge_fg, "OB");
			dl->AddText(ImVec2(wp.x + 52.0f, wp.y + 15.0f), col_text, "Obsidian");
			dl->AddText(ImVec2(wp.x + 52.0f, wp.y + 31.0f), col_faint, "CS:S v92");

			// Left rail bottom user info + Auto-open switch (29x18)
			dl->AddLine(ImVec2(wp.x + 12.0f, wp.y + win_h - 86.0f), ImVec2(wp.x + rail_w - 12.0f, wp.y + win_h - 86.0f), col_divider, 1.0f);
			ImVec2 av(wp.x + 28.0f, wp.y + win_h - 60.0f);
			dl->AddCircleFilled(av, 14.0f, col_badge_bg, 20);
			dl->AddCircle(av, 14.0f, col_accent, 20, 1.3f);
			ImVec2 mgsz = ImGui::CalcTextSize("MG");
			dl->AddText(ImVec2(av.x - mgsz.x * 0.5f, av.y - mgsz.y * 0.5f), col_badge_fg, "MG");
			dl->AddText(ImVec2(wp.x + 48.0f, wp.y + win_h - 74.0f), col_text, username.c_str());
			dl->AddText(ImVec2(wp.x + 48.0f, wp.y + win_h - 58.0f), col_faint, subscription.c_str());

			// Auto-open toggle row
			float ty = wp.y + win_h - 32.0f;
			dl->AddText(ImVec2(wp.x + 14.0f, ty + 2.0f), col_muted, auto_toggle_label);
			ImVec2 sw_pos(wp.x + rail_w - 43.0f, ty);
			ImGui::SetCursorScreenPos(ImVec2(sw_pos.x - 4.0f, sw_pos.y - 4.0f));
			if (ImGui::InvisibleButton("##lc_auto_open", ImVec2(37.0f, 26.0f)))
				opt_auto_open_menu = !opt_auto_open_menu;
			static float sw_anim = 1.0f;
			sw_anim += ((opt_auto_open_menu ? 1.0f : 0.0f) - sw_anim) * std::min(dt * 18.0f, 1.0f);
			dl->AddRectFilled(sw_pos, ImVec2(sw_pos.x + 29.0f, sw_pos.y + 18.0f), LerpCol(col_sw_off, col_accent, sw_anim), 9.0f);
			dl->AddCircleFilled(ImVec2(sw_pos.x + 9.0f + 11.0f * sw_anim, sw_pos.y + 9.0f), 7.0f, LerpCol(col_th_off, IM_COL32(248, 249, 252, 255), sw_anim), 18);

			// Right body
			float rx = wp.x + rail_w + 16.0f;
			float rw = win_w - rail_w - 32.0f;
			dl->AddText(ImVec2(rx, wp.y + 16.0f), col_faint, select_label);

			// Close button
			ImVec2 cb(wp.x + win_w - 34.0f, wp.y + 12.0f);
			ImGui::SetCursorScreenPos(cb);
			if (ImGui::InvisibleButton("##lc_close", ImVec2(22.0f, 22.0f)))
			{
				show_loader = false;
				if (p_open) *p_open = false;
			}
			bool chov = ImGui::IsItemHovered();
			if (chov) dl->AddRectFilled(cb, ImVec2(cb.x + 22.0f, cb.y + 22.0f), col_elev, 5.0f);
			ImU32 xcol = chov ? col_text : col_muted;
			dl->AddLine(ImVec2(cb.x + 7.0f, cb.y + 7.0f), ImVec2(cb.x + 15.0f, cb.y + 15.0f), xcol, 1.6f);
			dl->AddLine(ImVec2(cb.x + 15.0f, cb.y + 7.0f), ImVec2(cb.x + 7.0f, cb.y + 15.0f), xcol, 1.6f);

			// Profile cards
			for (int i = 0; i < profile_count && i < 2; i++)
			{
				ImVec2 cmin(rx, wp.y + 42.0f + i * 64.0f);
				ImVec2 cmax(rx + rw, cmin.y + 54.0f);
				ImGui::SetCursorScreenPos(cmin);
				ImGui::PushID(i);
				if (ImGui::InvisibleButton("##lc_prof", ImVec2(rw, 54.0f)))
					selected_target = i;
				bool phov = ImGui::IsItemHovered();
				ImGui::PopID();
				bool act = (selected_target == i);
				dl->AddRectFilled(cmin, cmax, act ? IM_COL32(23, 33, 56, 238) : (phov ? col_elev : col_card), 10.0f);
				dl->AddRect(cmin, cmax, act ? col_accent : col_border, 10.0f, 0, 1.0f);
				dl->AddText(ImVec2(cmin.x + 12.0f, cmin.y + 11.0f), col_text, profile_names[i]);
				dl->AddText(ImVec2(cmin.x + 12.0f, cmin.y + 29.0f), col_muted, profile_subs[i]);

				ImVec2 rc(cmax.x - 18.0f, cmin.y + 27.0f);
				dl->AddCircle(rc, 6.5f, act ? col_accent : col_th_off, 16, 1.4f);
				if (act) dl->AddCircleFilled(rc, 3.2f, col_accent, 14);
			}

			// Progress bar
			const char* st_text = "Ready to preview";
			if (!status_text.empty()) st_text = status_text.c_str();
			else if (current_stage == STAGE_VERIFYING) st_text = "Verifying profile...";
			else if (current_stage == STAGE_SYNCING) st_text = "Loading UI assets...";
			else if (current_stage == STAGE_READY) st_text = "Ready";
			else if (current_stage == STAGE_ERROR) st_text = "Error";
			const ImU32 status_col = status_is_error ? IM_COL32(235, 82, 82, 255) : col_muted;

			float py = wp.y + 206.0f;
			dl->AddText(ImVec2(rx, py), status_col, st_text);
			char pct_buf[16];
			std::snprintf(pct_buf, sizeof(pct_buf), "%d%%", (int)(progress * 100.0f));
			ImVec2 psz = ImGui::CalcTextSize(pct_buf);
			dl->AddText(ImVec2(rx + rw - psz.x, py), col_muted, pct_buf);
			dl->AddRectFilled(ImVec2(rx, py + 20.0f), ImVec2(rx + rw, py + 24.0f), col_sw_off, 2.0f);
			if (progress > 0.0f)
				dl->AddRectFilled(ImVec2(rx, py + 20.0f), ImVec2(rx + rw * progress, py + 24.0f), col_accent, 2.0f);

			// Action button
			ImVec2 bmin(rx, wp.y + win_h - 48.0f);
			ImVec2 bmax(rx + rw, wp.y + win_h - 14.0f);
			bool busy = (current_stage == STAGE_VERIFYING || current_stage == STAGE_SYNCING);
			ImGui::SetCursorScreenPos(bmin);
			if (ImGui::InvisibleButton("##lc_launch", ImVec2(rw, 34.0f)) && !busy)
			{
				if (on_launch) on_launch();
				else StartSimulation();
			}
			bool bhov = ImGui::IsItemHovered() && !busy;
			ImU32 bcol = (current_stage == STAGE_READY) ? col_ok : ((current_stage == STAGE_ERROR) ? IM_COL32(150, 44, 52, 255) : (bhov ? col_btn_hov : col_btn));
			dl->AddRectFilled(bmin, bmax, bcol, 8.0f);
			const char* blbl = busy ? (on_launch ? "Injecting..." : "Launching...") : (current_stage == STAGE_READY ? (on_launch ? "Injected" : "Replay Preview") : (current_stage == STAGE_ERROR ? "Retry" : "Launch"));
			ImVec2 bsz = ImGui::CalcTextSize(blbl);
			dl->AddText(ImVec2(bmin.x + (rw - bsz.x) * 0.5f, bmin.y + (34.0f - bsz.y) * 0.5f), IM_COL32(255, 255, 255, 255), blbl);
		}
		ImGui::End();
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor(2);
	}
}
