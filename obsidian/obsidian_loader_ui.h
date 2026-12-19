#pragma once
#include "imgui.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

namespace ObsidianLoaderUI
{
	enum Stage
	{
		STAGE_IDLE = 0,
		STAGE_VERIFYING = 1,
		STAGE_SYNCING = 2,
		STAGE_LOADING = 3,
		STAGE_ATTACHED = 4
	};

	struct LogEntry
	{
		std::string time;
		std::string tag;
		std::string text;
		ImU32 color;
	};

	inline bool show_loader = true;
	inline int current_stage = STAGE_IDLE;
	inline float progress = 0.0f;
	inline float stage_timer = 0.0f;
	inline bool sim_process_found = true;
	inline int selected_target = 0;
	inline bool opt_sync_models = true;
	inline bool opt_safe_mode = true;
	inline bool opt_auto_open_menu = true;
	inline bool on_attached_open_menu = false;
	inline std::string username = "MinhG";
	inline std::string subscription = "LIFETIME VIP";
	inline std::vector<LogEntry> logs;

	inline std::string NowTimestamp()
	{
		std::time_t now = std::time(nullptr);
		std::tm local_tm{};
#ifdef _WIN32
		localtime_s(&local_tm, &now);
#else
		localtime_r(&now, &local_tm);
#endif
		char buf[16];
		std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec);
		return std::string(buf);
	}

	inline void AddLog(const std::string& tag, const std::string& text, ImU32 col)
	{
		logs.push_back({ NowTimestamp(), tag, text, col });
		if (logs.size() > 80)
			logs.erase(logs.begin());
	}

	inline void EnsureInitialLogs()
	{
		if (!logs.empty()) return;
		AddLog("BOOT", "Obsidian Client UI v4.0 initialized (Preview Mode).", IM_COL32(139, 149, 168, 255));
		AddLog("AUTH", "Session validated for MinhG [LIFETIME VIP].", IM_COL32(16, 185, 129, 255));
		AddLog("ENV", "HWID status: SYNCED (simulation only).", IM_COL32(56, 189, 248, 255));
		AddLog("SCAN", "Simulated target process ready: hl2.exe (x86).", IM_COL32(45, 212, 191, 255));
	}

	inline void StartSimulation()
	{
		progress = 0.0f;
		stage_timer = 0.0f;
		current_stage = STAGE_VERIFYING;
		AddLog("RUN", "Starting visual launch sequence...", IM_COL32(56, 189, 248, 255));
		AddLog("CHK", "Checking profile configuration & UI assets...", IM_COL32(139, 149, 168, 255));
	}

	inline bool DrawToggleRow(const char* id, const char* label, bool* value, ImU32 accent)
	{
		ImGuiWindow* win = ImGui::GetCurrentWindow();
		if (win->SkipItems) return false;

		ImDrawList* dl = win->DrawList;
		ImVec2 pos = ImGui::GetCursorScreenPos();
		float w = ImGui::GetContentRegionAvail().x;
		float h = 24.0f;

		ImGui::SetCursorScreenPos(pos);
		bool pressed = ImGui::InvisibleButton(id, ImVec2(w, h));
		bool hovered = ImGui::IsItemHovered();
		if (pressed) *value = !*value;

		const ImU32 text_col = *value ? IM_COL32(241, 245, 249, 255) : (hovered ? IM_COL32(203, 213, 225, 255) : IM_COL32(139, 149, 168, 255));
		dl->AddText(ImVec2(pos.x, pos.y + (h - ImGui::GetTextLineHeight()) * 0.5f), text_col, label);

		float sw_w = 30.0f;
		float sw_h = 16.0f;
		ImVec2 sw_min(pos.x + w - sw_w, pos.y + (h - sw_h) * 0.5f);
		ImVec2 sw_max(sw_min.x + sw_w, sw_min.y + sw_h);

		ImU32 bg = *value ? accent : (hovered ? IM_COL32(42, 51, 68, 255) : IM_COL32(30, 37, 51, 255));
		dl->AddRectFilled(sw_min, sw_max, bg, sw_h * 0.5f);
		dl->AddRect(sw_min, sw_max, *value ? IM_COL32(255, 255, 255, 35) : IM_COL32(55, 65, 85, 255), sw_h * 0.5f);

		float knob_x = *value ? (sw_max.x - sw_h * 0.5f) : (sw_min.x + sw_h * 0.5f);
		dl->AddCircleFilled(ImVec2(knob_x, sw_min.y + sw_h * 0.5f), 5.5f, IM_COL32(248, 250, 252, 255));
		return pressed;
	}

	inline void RenderLoader(bool* p_open = nullptr)
	{
		if (!show_loader) return;

		EnsureInitialLogs();

		ImGuiIO& io = ImGui::GetIO();
		float dt = std::min(io.DeltaTime, 0.05f);
		float time = (float)ImGui::GetTime();

		// Obsidian Palette
		const ImU32 col_card      = IM_COL32(17, 21, 30, 255);  // #11151E
		const ImU32 col_elevated  = IM_COL32(23, 28, 40, 255);  // #171C28
		const ImU32 col_border    = IM_COL32(35, 43, 59, 255);  // #232B3B
		const ImU32 col_cyan      = IM_COL32(56, 189, 248, 255);// #38BDF8
		const ImU32 col_teal      = IM_COL32(45, 212, 191, 255);// #2DD4BF
		const ImU32 col_green     = IM_COL32(16, 185, 129, 255);// #10B981
		const ImU32 col_amber     = IM_COL32(245, 158, 11, 255);// #F59E0B
		const ImU32 col_bright    = IM_COL32(241, 245, 249, 255);// #F1F5F9
		const ImU32 col_dim       = IM_COL32(139, 149, 168, 255);// #8B95A8

		// Advance simulated stages smoothly
		if (current_stage >= STAGE_VERIFYING && current_stage <= STAGE_LOADING)
		{
			stage_timer += dt;
			progress = std::min(1.0f, progress + dt * 0.38f);

			if (current_stage == STAGE_VERIFYING && progress >= 0.30f)
			{
				current_stage = STAGE_SYNCING;
				AddLog("OK", "Profile verification passed.", col_green);
				if (opt_sync_models)
					AddLog("SYNC", "Preview assets & font atlas synced.", col_teal);
				else
					AddLog("SKIP", "Asset sync skipped by user toggle.", col_amber);
			}
			else if (current_stage == STAGE_SYNCING && progress >= 0.68f)
			{
				current_stage = STAGE_LOADING;
				if (opt_safe_mode)
					AddLog("DIAG", "Diagnostic safe mode enabled (simulation).", col_cyan);
				AddLog("LOAD", "Preparing Obsidian client workspace...", col_cyan);
			}
			else if (current_stage == STAGE_LOADING && progress >= 1.0f)
			{
				current_stage = STAGE_ATTACHED;
				AddLog("DONE", "Preview launch complete. Client UI is ready!", col_green);
				if (opt_auto_open_menu)
					on_attached_open_menu = true;
			}
		}

		ImGui::SetNextWindowPos(ImVec2(40, 88), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(740, 480), ImGuiCond_FirstUseEver);

		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.043f, 0.051f, 0.071f, 0.99f)); // #0B0D12
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.137f, 0.169f, 0.231f, 1.0f));    // #232B3B
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);

		ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse;
		if (ImGui::Begin("ObsidianLoaderWindow", p_open, flags))
		{
			ImDrawList* dl = ImGui::GetWindowDrawList();
			ImVec2 pos = ImGui::GetWindowPos();
			ImVec2 size = ImGui::GetWindowSize();

			// Top gradient accent bar (2.5px)
			dl->AddRectFilledMultiColor(
				pos,
				ImVec2(pos.x + size.x, pos.y + 3.0f),
				col_cyan, col_teal, col_teal, col_cyan
			);

			// Custom Header Bar
			const float header_h = 52.0f;
			dl->AddRectFilled(
				ImVec2(pos.x, pos.y + 3.0f),
				ImVec2(pos.x + size.x, pos.y + header_h),
				IM_COL32(14, 17, 25, 255)
			);
			dl->AddLine(
				ImVec2(pos.x, pos.y + header_h),
				ImVec2(pos.x + size.x, pos.y + header_h),
				col_border, 1.0f
			);

			// Geometric diamond emblem
			ImVec2 c(pos.x + 26.0f, pos.y + header_h * 0.5f + 1.0f);
			ImVec2 diamond[4] = {
				ImVec2(c.x, c.y - 10.0f),
				ImVec2(c.x + 10.0f, c.y),
				ImVec2(c.x, c.y + 10.0f),
				ImVec2(c.x - 10.0f, c.y)
			};
			dl->AddConvexPolyFilled(diamond, 4, IM_COL32(56, 189, 248, 45));
			dl->AddPolyline(diamond, 4, col_cyan, ImDrawFlags_Closed, 1.8f);
			dl->AddCircleFilled(c, 3.0f, col_teal);

			dl->AddText(ImVec2(pos.x + 44.0f, pos.y + 18.0f), col_bright, "OBSIDIAN");

			// "CLIENT v4.0" badge
			ImVec2 badge_min(pos.x + 142.0f, pos.y + 17.0f);
			ImVec2 badge_max(badge_min.x + 84.0f, badge_min.y + 19.0f);
			dl->AddRectFilled(badge_min, badge_max, IM_COL32(56, 189, 248, 28), 4.0f);
			dl->AddRect(badge_min, badge_max, IM_COL32(56, 189, 248, 120), 4.0f);
			dl->AddText(ImVec2(badge_min.x + 8.0f, badge_min.y + 2.5f), col_cyan, "CLIENT v4.0");

			// Live status pill
			const char* status_text = "WAITING";
			ImU32 status_col = col_amber;
			if (current_stage == STAGE_ATTACHED) { status_text = "READY"; status_col = col_green; }
			else if (current_stage >= STAGE_VERIFYING) { status_text = "LAUNCHING"; status_col = col_cyan; }
			else if (sim_process_found) { status_text = "PROCESS OK"; status_col = col_teal; }

			float pill_w = 104.0f;
			ImVec2 pill_min(pos.x + size.x - 46.0f - pill_w, pos.y + 15.0f);
			ImVec2 pill_max(pill_min.x + pill_w, pill_min.y + 24.0f);
			dl->AddRectFilled(pill_min, pill_max, IM_COL32(20, 26, 38, 255), 12.0f);
			dl->AddRect(pill_min, pill_max, col_border, 12.0f);
			float pulse = 0.6f + 0.4f * std::sin(time * 4.0f);
			dl->AddCircleFilled(ImVec2(pill_min.x + 12.0f, pill_min.y + 12.0f), 4.0f, (status_col & 0x00FFFFFF) | ((ImU32)(pulse * 255.0f) << 24));
			dl->AddText(ImVec2(pill_min.x + 22.0f, pill_min.y + 5.0f), status_col, status_text);

			// Close button
			ImVec2 close_pos(pos.x + size.x - 36.0f, pos.y + 14.0f);
			ImGui::SetCursorScreenPos(close_pos);
			if (ImGui::InvisibleButton("##ObsidianLoaderClose", ImVec2(24, 24)))
			{
				show_loader = false;
				if (p_open) *p_open = false;
			}
			bool close_hov = ImGui::IsItemHovered();
			dl->AddRectFilled(close_pos, ImVec2(close_pos.x + 24, close_pos.y + 24), close_hov ? IM_COL32(239, 68, 68, 220) : col_elevated, 5.0f);
			dl->AddText(ImVec2(close_pos.x + 8.0f, close_pos.y + 5.0f), col_bright, "X");

			// Body padding
			ImGui::SetCursorPos(ImVec2(16.0f, header_h + 14.0f));

			// Left Column (235px)
			ImGui::BeginChild("ObsidianLoaderLeft", ImVec2(235.0f, size.y - header_h - 30.0f), false);
			{
				ImDrawList* ldl = ImGui::GetWindowDrawList();

				// 1. User Profile Card
				ImVec2 p_min = ImGui::GetCursorScreenPos();
				ImVec2 p_max(p_min.x + 235.0f, p_min.y + 92.0f);
				ldl->AddRectFilled(p_min, p_max, col_card, 8.0f);
				ldl->AddRect(p_min, p_max, col_border, 8.0f);

				ImVec2 av(p_min.x + 34.0f, p_min.y + 38.0f);
				ldl->AddCircleFilled(av, 21.0f, IM_COL32(56, 189, 248, 28));
				ldl->AddCircle(av, 21.0f, col_cyan, 28, 1.8f);
				ldl->AddText(ImVec2(av.x - 10.0f, av.y - 7.0f), col_bright, "MG");
				ldl->AddCircleFilled(ImVec2(av.x + 15.0f, av.y + 15.0f), 5.0f, col_green);

				ldl->AddText(ImVec2(p_min.x + 66.0f, p_min.y + 18.0f), col_bright, username.c_str());

				ImVec2 vip_min(p_min.x + 66.0f, p_min.y + 39.0f);
				ImVec2 vip_max(vip_min.x + 96.0f, vip_min.y + 18.0f);
				ldl->AddRectFilled(vip_min, vip_max, IM_COL32(45, 212, 191, 28), 4.0f);
				ldl->AddText(ImVec2(vip_min.x + 7.0f, vip_min.y + 2.0f), col_teal, subscription.c_str());

				ldl->AddText(ImVec2(p_min.x + 14.0f, p_min.y + 68.0f), col_dim, "HWID:");
				ldl->AddText(ImVec2(p_min.x + 56.0f, p_min.y + 68.0f), col_green, "SYNCED");
				ldl->AddText(ImVec2(p_min.x + 132.0f, p_min.y + 68.0f), col_dim, "BUILD: 4.0");

				ImGui::Dummy(ImVec2(0, 104.0f));

				// 2. Target Profile Selector
				ImVec2 t_min = ImGui::GetCursorScreenPos();
				ImVec2 t_max(t_min.x + 235.0f, t_min.y + 154.0f);
				ldl->AddRectFilled(t_min, t_max, col_card, 8.0f);
				ldl->AddRect(t_min, t_max, col_border, 8.0f);
				ldl->AddText(ImVec2(t_min.x + 12.0f, t_min.y + 10.0f), col_dim, "TARGET PROFILE");

				const char* target_names[2] = { "Counter-Strike: Source", "CS:S SteamPipe v92" };
				const char* target_subs[2]  = { "x86 (32-bit) • Legacy", "x86 (32-bit) • Modern" };

				for (int i = 0; i < 2; i++)
				{
					ImVec2 c_min(t_min.x + 10.0f, t_min.y + 34.0f + i * 56.0f);
					ImVec2 c_max(t_max.x - 10.0f, c_min.y + 48.0f);
					ImGui::SetCursorScreenPos(c_min);
					if (ImGui::InvisibleButton((std::string("##TargetCard") + std::to_string(i)).c_str(), ImVec2(215.0f, 48.0f)))
					{
						selected_target = i;
						AddLog("CFG", std::string("Selected profile: ") + target_names[i], col_cyan);
					}
					bool active = (selected_target == i);
					bool hov = ImGui::IsItemHovered();
					ldl->AddRectFilled(c_min, c_max, active ? IM_COL32(25, 36, 52, 255) : (hov ? col_elevated : IM_COL32(13, 16, 24, 255)), 6.0f);
					ldl->AddRect(c_min, c_max, active ? col_cyan : col_border, 6.0f, 0, active ? 1.4f : 1.0f);
					if (active)
						ldl->AddRectFilled(ImVec2(c_min.x, c_min.y + 10.0f), ImVec2(c_min.x + 3.0f, c_max.y - 10.0f), col_cyan, 1.5f);
					ldl->AddText(ImVec2(c_min.x + 12.0f, c_min.y + 8.0f), active ? col_bright : col_dim, target_names[i]);
					ldl->AddText(ImVec2(c_min.x + 12.0f, c_min.y + 26.0f), active ? col_teal : IM_COL32(100, 110, 130, 255), target_subs[i]);
				}

				ImGui::SetCursorScreenPos(ImVec2(t_min.x, t_max.y + 12.0f));

				// 3. Pre-Launch Toggles Card
				ImVec2 o_min = ImGui::GetCursorScreenPos();
				ImVec2 o_max(o_min.x + 235.0f, o_min.y + 122.0f);
				ldl->AddRectFilled(o_min, o_max, col_card, 8.0f);
				ldl->AddRect(o_min, o_max, col_border, 8.0f);
				ldl->AddText(ImVec2(o_min.x + 12.0f, o_min.y + 10.0f), col_dim, "PRE-LAUNCH OPTIONS");

				ImGui::SetCursorScreenPos(ImVec2(o_min.x + 12.0f, o_min.y + 32.0f));
				ImGui::BeginChild("ObsidianPreLaunchToggles", ImVec2(211.0f, 82.0f), false);
				DrawToggleRow("##opt_sync", "Auto-Sync Models", &opt_sync_models, col_cyan);
				ImGui::Dummy(ImVec2(0, 2.0f));
				DrawToggleRow("##opt_safe", "Diagnostic Mode", &opt_safe_mode, col_teal);
				ImGui::Dummy(ImVec2(0, 2.0f));
				DrawToggleRow("##opt_open", "Auto-Open Menu", &opt_auto_open_menu, col_green);
				ImGui::EndChild();
			}
			ImGui::EndChild();

			ImGui::SameLine(0, 14.0f);

			// Right Column (fill)
			float right_w = size.x - 16.0f - 235.0f - 14.0f - 16.0f;
			ImGui::BeginChild("ObsidianLoaderRight", ImVec2(right_w, size.y - header_h - 30.0f), false);
			{
				ImDrawList* rdl = ImGui::GetWindowDrawList();

				// 1. 4-Step Pipeline Stepper Card
				ImVec2 s_min = ImGui::GetCursorScreenPos();
				ImVec2 s_max(s_min.x + right_w, s_min.y + 94.0f);
				rdl->AddRectFilled(s_min, s_max, col_card, 8.0f);
				rdl->AddRect(s_min, s_max, col_border, 8.0f);

				rdl->AddText(ImVec2(s_min.x + 14.0f, s_min.y + 10.0f), col_dim, "LAUNCH PIPELINE");
				char pct_buf[16];
				std::snprintf(pct_buf, sizeof(pct_buf), "%d%%", (int)(progress * 100.0f));
				rdl->AddText(ImVec2(s_max.x - 42.0f, s_min.y + 10.0f), current_stage == STAGE_ATTACHED ? col_green : col_cyan, pct_buf);

				const char* step_labels[4] = { "Verify", "Sync", "Load", "Ready" };
				float pad_x = 46.0f;
				float span = right_w - pad_x * 2.0f;
				float cy = s_min.y + 46.0f;

				for (int i = 0; i < 3; i++)
				{
					float x1 = s_min.x + pad_x + span * (i / 3.0f) + 12.0f;
					float x2 = s_min.x + pad_x + span * ((i + 1) / 3.0f) - 12.0f;
					bool done_line = (current_stage > i + 1) || (current_stage == STAGE_ATTACHED);
					rdl->AddLine(ImVec2(x1, cy), ImVec2(x2, cy), done_line ? col_cyan : col_border, 2.0f);
				}

				for (int i = 0; i < 4; i++)
				{
					float cx = s_min.x + pad_x + span * (i / 3.0f);
					bool step_done = (current_stage > i + 1) || (current_stage == STAGE_ATTACHED);
					bool step_active = (current_stage == i + 1);
					ImU32 node_col = step_done ? col_green : (step_active ? col_cyan : IM_COL32(45, 55, 72, 255));
					rdl->AddCircleFilled(ImVec2(cx, cy), 11.0f, step_done ? IM_COL32(16, 185, 129, 40) : (step_active ? IM_COL32(56, 189, 248, 45) : col_elevated));
					rdl->AddCircle(ImVec2(cx, cy), 11.0f, node_col, 24, 1.8f);
					char idx[4];
					std::snprintf(idx, sizeof(idx), "%d", i + 1);
					ImVec2 num_sz = ImGui::CalcTextSize(idx);
					rdl->AddText(ImVec2(cx - num_sz.x * 0.5f, cy - num_sz.y * 0.5f), step_done ? col_green : (step_active ? col_bright : col_dim), idx);

					ImVec2 lbl_sz = ImGui::CalcTextSize(step_labels[i]);
					rdl->AddText(ImVec2(cx - lbl_sz.x * 0.5f, cy + 15.0f), (step_done || step_active) ? col_bright : col_dim, step_labels[i]);
				}

				// Progress bar along bottom of stepper card
				ImVec2 bar_min(s_min.x + 14.0f, s_max.y - 11.0f);
				ImVec2 bar_max(s_max.x - 14.0f, s_max.y - 6.0f);
				rdl->AddRectFilled(bar_min, bar_max, IM_COL32(28, 35, 48, 255), 3.0f);
				if (progress > 0.0f)
				{
					float fill_x = bar_min.x + (bar_max.x - bar_min.x) * progress;
					rdl->AddRectFilledMultiColor(bar_min, ImVec2(fill_x, bar_max.y), col_cyan, col_teal, col_teal, col_cyan);
				}

				ImGui::Dummy(ImVec2(0, 106.0f));

				// 2. Interactive Target Process Card
				ImVec2 pr_min = ImGui::GetCursorScreenPos();
				ImVec2 pr_max(pr_min.x + right_w, pr_min.y + 52.0f);
				rdl->AddRectFilled(pr_min, pr_max, col_card, 8.0f);
				rdl->AddRect(pr_min, pr_max, col_border, 8.0f);

				ImU32 proc_dot = sim_process_found ? col_green : col_amber;
				rdl->AddCircleFilled(ImVec2(pr_min.x + 20.0f, pr_min.y + 26.0f), 5.0f, proc_dot);
				rdl->AddText(ImVec2(pr_min.x + 34.0f, pr_min.y + 10.0f), col_bright, "hl2.exe  (Simulated Target)");
				rdl->AddText(
					ImVec2(pr_min.x + 34.0f, pr_min.y + 28.0f),
					sim_process_found ? col_teal : col_amber,
					sim_process_found ? "Process detected  •  PID: 4820 (Preview)" : "Waiting for hl2.exe process..."
				);

				ImVec2 tog_pos(pr_max.x - 122.0f, pr_min.y + 13.0f);
				ImGui::SetCursorScreenPos(tog_pos);
				if (ImGui::InvisibleButton("##ToggleProcSim", ImVec2(110.0f, 26.0f)))
				{
					sim_process_found = !sim_process_found;
					if (sim_process_found)
						AddLog("SCAN", "Simulated process hl2.exe detected.", col_green);
					else
					{
						if (current_stage != STAGE_ATTACHED) current_stage = STAGE_IDLE;
						AddLog("SCAN", "Simulated process detached (waiting state).", col_amber);
					}
				}
				bool tog_hov = ImGui::IsItemHovered();
				rdl->AddRectFilled(tog_pos, ImVec2(tog_pos.x + 110.0f, tog_pos.y + 26.0f), tog_hov ? IM_COL32(36, 46, 66, 255) : col_elevated, 5.0f);
				rdl->AddRect(tog_pos, ImVec2(tog_pos.x + 110.0f, tog_pos.y + 26.0f), col_border, 5.0f);
				ImVec2 tog_sz = ImGui::CalcTextSize("Toggle Process");
				rdl->AddText(ImVec2(tog_pos.x + (110.0f - tog_sz.x) * 0.5f, tog_pos.y + (26.0f - tog_sz.y) * 0.5f), col_bright, "Toggle Process");

				ImGui::SetCursorScreenPos(ImVec2(pr_min.x, pr_max.y + 12.0f));

				// 3. Primary CTA Button
				ImVec2 cta_min = ImGui::GetCursorScreenPos();
				ImVec2 cta_max(cta_min.x + right_w, cta_min.y + 48.0f);
				const bool is_running = (current_stage >= STAGE_VERIFYING && current_stage <= STAGE_LOADING);
				const bool can_click = sim_process_found && !is_running;

				ImGui::SetCursorScreenPos(cta_min);
				if (ImGui::InvisibleButton("##ObsidianCTA", ImVec2(right_w, 48.0f)) && can_click)
				{
					StartSimulation();
				}
				bool cta_hov = ImGui::IsItemHovered() && can_click;

				if (!sim_process_found && !is_running)
				{
					rdl->AddRectFilled(cta_min, cta_max, IM_COL32(28, 34, 46, 255), 8.0f);
					rdl->AddRect(cta_min, cta_max, col_border, 8.0f);
				}
				else if (current_stage == STAGE_ATTACHED)
				{
					rdl->AddRectFilled(cta_min, cta_max, cta_hov ? IM_COL32(22, 198, 138, 255) : col_green, 8.0f);
				}
				else
				{
					ImU32 c1 = cta_hov ? IM_COL32(82, 206, 255, 255) : col_cyan;
					ImU32 c2 = cta_hov ? IM_COL32(66, 228, 207, 255) : col_teal;
					rdl->AddRectFilledMultiColor(cta_min, cta_max, c1, c2, c2, c1);
				}

				const char* cta_label = "LAUNCH CLIENT PREVIEW";
				if (!sim_process_found && !is_running) cta_label = "WAITING FOR HL2.EXE...";
				else if (is_running) cta_label = "INITIALIZING...";
				else if (current_stage == STAGE_ATTACHED) cta_label = "REPLAY PREVIEW";

				ImVec2 cta_sz = ImGui::CalcTextSize(cta_label);
				ImU32 cta_text_col = (!sim_process_found && !is_running) ? col_dim : IM_COL32(9, 13, 20, 255);
				rdl->AddText(ImVec2(cta_min.x + (right_w - cta_sz.x) * 0.5f, cta_min.y + (48.0f - cta_sz.y) * 0.5f), cta_text_col, cta_label);

				ImGui::SetCursorScreenPos(ImVec2(cta_min.x, cta_max.y + 12.0f));

				// 4. Diagnostic Log Console Card
				float term_h = (size.y - header_h - 30.0f) - (106.0f + 64.0f + 60.0f);
				ImVec2 tr_min = ImGui::GetCursorScreenPos();
				ImVec2 tr_max(tr_min.x + right_w, tr_min.y + term_h);
				rdl->AddRectFilled(tr_min, tr_max, IM_COL32(10, 13, 19, 255), 8.0f);
				rdl->AddRect(tr_min, tr_max, col_border, 8.0f);
				rdl->AddRectFilled(tr_min, ImVec2(tr_max.x, tr_min.y + 26.0f), col_card, 8.0f, ImDrawFlags_RoundCornersTop);
				rdl->AddLine(ImVec2(tr_min.x, tr_min.y + 26.0f), ImVec2(tr_max.x, tr_min.y + 26.0f), col_border, 1.0f);
				rdl->AddText(ImVec2(tr_min.x + 12.0f, tr_min.y + 6.0f), col_dim, "DIAGNOSTIC CONSOLE");

				ImVec2 clr_pos(tr_max.x - 58.0f, tr_min.y + 4.0f);
				ImGui::SetCursorScreenPos(clr_pos);
				if (ImGui::InvisibleButton("##ClearObsidianLogs", ImVec2(48.0f, 18.0f)))
				{
					logs.clear();
					AddLog("SYS", "Console cleared.", col_dim);
				}
				rdl->AddText(ImVec2(clr_pos.x + 6.0f, clr_pos.y + 2.0f), ImGui::IsItemHovered() ? col_bright : col_dim, "Clear");

				ImGui::SetCursorScreenPos(ImVec2(tr_min.x + 10.0f, tr_min.y + 32.0f));
				ImGui::BeginChild("ObsidianLogScroll", ImVec2(right_w - 20.0f, term_h - 40.0f), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
				{
					for (const auto& entry : logs)
					{
						ImGui::TextColored(ImVec4(0.39f, 0.45f, 0.55f, 1.0f), "%s", entry.time.c_str());
						ImGui::SameLine(0, 6.0f);
						ImGui::PushStyleColor(ImGuiCol_Text, entry.color);
						ImGui::Text("[%s]", entry.tag.c_str());
						ImGui::SameLine(0, 6.0f);
						ImGui::TextUnformatted(entry.text.c_str());
						ImGui::PopStyleColor();
					}
					if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
						ImGui::SetScrollHereY(1.0f);
				}
				ImGui::EndChild();
			}
			ImGui::EndChild();
		}
		ImGui::End();

		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor(2);
	}
}
