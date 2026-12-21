#pragma once
#include "../core/precompiled.h"
#include "../core/types.h"
#include "../core/logger.h"
#include "../core/memory_utils.h"
#include "../core/state.h"
#include "../sdk/interfaces.h"
#include "../sdk/game_defs.h"
#include "../sdk/game_core.h"
#include "../sdk/game_classes.h"
#include "d3d_render.h"
#include "../ui/menu.h"
#include "../features/legit.h"
#include "../models/model_manager.h"
#include "../features/esp.h"
#include "../features/mesh_fx.h"
#include "../features/misc.h"
#include "../features/ragebot.h"
#include "events.h"
#include "surface_draw.h"
#include "../sdk/network.h"
#include "../ui/font_data.h"
using namespace d3d;
using namespace game;

extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace hooks
{	
	wndproc o_wndproc;
	LRESULT __stdcall wndproc_hook(hwnd wnd, uint msg, wparam w_param, lparam l_param)
	{
		// global::realtime được cập nhật mỗi frame trong endscene_hook / create_move_hook

		// Toggle Menu Hotkey (Default INSERT or selected key)
		if (msg == WM_KEYDOWN && !(l_param & 0x40000000))
		{
			if (Menu::is_binding_key)
			{
				if (w_param != VK_ESCAPE)
				{
					sets->menu.menu_key = (int)w_param;
					Menu::menu_toggle_vk = (int)w_param;
				}
				Menu::is_binding_key = false;
			}
			else if (w_param == static_cast<WPARAM>(sets->menu.menu_key) || w_param == VK_INSERT)
			{
				Menu::show_menu = !Menu::show_menu;
				sets->menu.opened = Menu::show_menu;
			}
		}

		// Track input states for cheat logic (có kiểm tra biên 0..0xFE)
		switch (msg)
		{
		case WM_KILLFOCUS:
			// Alt-tab khi đang giữ phím -> tránh kẹt phím
			for (int i = 0; i <= 0xFE; i++)
			{
				global::key[i] = false;
				global::key_timer[i] = 0.f;
			}
			break;
		case WM_LBUTTONDOWN:
			global::key[VK_LBUTTON] = true;
			if (global::key_timer[VK_LBUTTON] == 0.f)
				global::key_timer[VK_LBUTTON] = (float)global::realtime;
			break;
		case WM_LBUTTONUP:
			global::key[VK_LBUTTON] = false;
			global::key_timer[VK_LBUTTON] = 0.f;
			break;
		case WM_RBUTTONDOWN:
			global::key[VK_RBUTTON] = true;
			break;
		case WM_RBUTTONUP:
			global::key[VK_RBUTTON] = false;
			break;
		case WM_MBUTTONDOWN:
			global::key[VK_MBUTTON] = true;
			break;
		case WM_MBUTTONUP:
			global::key[VK_MBUTTON] = false;
			break;
		case WM_XBUTTONDOWN:
		case WM_XBUTTONUP:
		{
			WORD xb = GET_XBUTTON_WPARAM(w_param);
			int vk = (xb == XBUTTON2) ? VK_XBUTTON2 : VK_XBUTTON1;
			global::key[vk] = (msg == WM_XBUTTONDOWN);
			break;
		}
		case WM_KEYDOWN:
			if (w_param <= 0xFE) global::key[w_param] = true;
			break;
		case WM_KEYUP:
			if (w_param <= 0xFE) global::key[w_param] = false;
			break;
		case WM_MOUSEMOVE:
			global::mouse.x = (signed short)(l_param);
			global::mouse.y = (signed short)(l_param >> 16);
			break;
		default: break;
		}

		// When menu is OPEN, pass inputs to ImGui and only swallow mouse/keyboard messages
		if (Menu::show_menu && !sets->menu.panic)
		{
			if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(wnd, msg, w_param, l_param))
				return true;
			if ((msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || (msg >= WM_KEYFIRST && msg <= WM_KEYLAST))
				return true;
		}

		// When menu is CLOSED, let all inputs pass straight to game Engine
		return CallWindowProc(o_wndproc, wnd, msg, w_param, l_param);
	}

	bool key[0xFE + 1];
	bool surf_fonts_ready = false;
	bool fonts_registered = false;
	memory::vthook* d3d9;
	inline std::atomic<bool> g_hooks_removing{ false };
	inline std::mutex g_render_mutex; // serialize endscene/reset với hooks::remove()
	inline std::string g_hook_fonts[16];
	inline int g_hook_font_count = 0;

	using endscene_fn = long(__stdcall*)(IDirect3DDevice9* device);
	endscene_fn o_endscene;
	long __stdcall endscene_hook(IDirect3DDevice9* device)
	{
		static bool once = true;

		if (!o_endscene || !device)
			return 0;

		if (g_hooks_removing.load())
			return o_endscene(device);
		// Reentrancy + unload guard: giữ lock suốt hook, remove() sẽ chờ lock này thay vì TOCTOU
		std::unique_lock<std::mutex> render_lock(g_render_mutex, std::try_to_lock);
		if (!render_lock.owns_lock() || g_hooks_removing.load())
			return o_endscene(device);

		// #40: đăng ký font GDI (FR_PRIVATE) để D3DX/ISurface nhận đúng font .ttf
		if (!fonts_registered)
		{
			fonts_registered = true;
			const char* font_files[] = {
				"cstrike\\fonts\\GothamPro.ttf", "cstrike\\fonts\\GothamPro-Medium.ttf",
				"cstrike\\fonts\\GothamPro-Black.ttf", "cstrike\\fonts\\FontAwesome.ttf",
				"cstrike\\fonts\\Museo500.ttf", "cstrike\\fonts\\Museo900.ttf",
				"cstrike\\fonts\\AstriumTabs.ttf",
				"scripts\\fonts\\GothamPro.ttf", "scripts\\fonts\\GothamPro-Medium.ttf",
				"scripts\\fonts\\GothamPro-Black.ttf", "scripts\\fonts\\FontAwesome.ttf",
				"scripts\\fonts\\Museo500.ttf", "scripts\\fonts\\Museo900.ttf",
				"scripts\\fonts\\AstriumTabs.ttf"
			};
			for (const char* ff : font_files)
			{
				if (GetFileAttributesA(ff) != INVALID_FILE_ATTRIBUTES && AddFontResourceExA(ff, FR_PRIVATE, 0))
				{
					if (g_hook_font_count < 16) g_hook_fonts[g_hook_font_count++] = ff;
				}
			}
		}

		// #21: realtime cập nhật mỗi frame kể cả khi không di chuột / dùng raw input
		global::realtime = (float)GetTickCount64() / 1000.f;

		// #41: lấy screen size từ engine (tránh viewport render-target phụ 256x256)
		if (_engine)
		{
			int ew = 0, eh = 0;
			_engine->get_screen_size(ew, eh);
			if (ew > 0 && eh > 0)
			{
				global::screen.left = 0; global::screen.top = 0;
				global::screen.right = ew; global::screen.bottom = eh;
			}
		}

		// #41: lọc double-EndScene: chỉ render overlay khi viewport trùng kích thước màn hình chính
		if (global::screen.right > 0 && global::screen.bottom > 0)
		{
			D3DVIEWPORT9 vp = {};
			if (SUCCEEDED(device->GetViewport(&vp)))
			{
				if ((int)vp.Width != global::screen.right || (int)vp.Height != global::screen.bottom)
				{
					return o_endscene(device);
				}
			}
		}

		if (once)
		{
			d3d::device = device;
			console::write_hex("/d3d/ device", (dword)device, darkgreen);
			d3d::font::setup(d3d::font::tab, "Gotham Pro Medium", 24, FW_DONTCARE);
			d3d::font::setup(d3d::font::cont, "Gotham Pro", 15, fw_medium);
			d3d::font::setup(d3d::font::hitmarker_big, "Gotham Pro Black", 30, FW_BOLD);
			d3d::font::setup(d3d::font::hitmarker_small, "Gotham Pro Medium", 19, FW_BOLD);
			d3d::font::setup(d3d::font::esp, "Gotham Pro Medium", 16, FW_DONTCARE);
			d3d::font::reset();
			if (!global::screen.right || !global::screen.bottom)
			{
				global::screen = get_screen_size();
			}

			// Initialize ImGui DX9 & Win32 Backends
			ImGui::CreateContext();
			ImGuiIO& io = ImGui::GetIO();
			io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
			io.ConfigDebugHighlightIdConflicts = false;

			// Match the macOS preview font setup exactly (same families, same pixel sizes, pixel-snapped oversampling)
			// io.IniFilename = nullptr avoids a stale imgui.ini moving the fixed Neverlose window off-screen.
			io.IniFilename = nullptr;

			const char* font_dirs[] = {
				"scripts/fonts/",
				"assets/fonts/",
				"cstrike/fonts/",
				"../scripts/fonts/",
				"../assets/fonts/",
				"../../scripts/fonts/"
			};
			auto find_font = [&](const char* file_name) -> std::string
			{
				for (const char* dir : font_dirs)
				{
					std::string path = std::string(dir) + file_name;
					FILE* f = fopen(path.c_str(), "rb");
					if (f) { fclose(f); return path; }
				}
				return std::string();
			};
			auto load_font = [&](const char* file_name, float size_px, const ImFontConfig* cfg, const ImWchar* ranges = nullptr) -> ImFont*
			{
				std::string path = find_font(file_name);
				if (path.empty()) return nullptr;
				return io.Fonts->AddFontFromFileTTF(path.c_str(), size_px, cfg, ranges);
			};

			ImFontConfig font_cfg;
			font_cfg.OversampleH = 2;
			font_cfg.OversampleV = 2;
			font_cfg.PixelSnapH = true;
			Menu::font_main = load_font("Museo500.ttf", 14.0f, &font_cfg);
			if (!Menu::font_main)
				Menu::font_main = load_font("GothamPro.ttf", 14.0f, &font_cfg);
			if (!Menu::font_main)
				Menu::font_main = io.Fonts->AddFontDefault();

			ImFontConfig brand_cfg;
			brand_cfg.OversampleH = 2;
			brand_cfg.OversampleV = 2;
			brand_cfg.PixelSnapH = true;
			Menu::font_brand_title = load_font("Museo900.ttf", 16.0f, &brand_cfg);

			ImFontConfig esp_cfg;
			esp_cfg.OversampleH = 2;
			esp_cfg.OversampleV = 2;
			esp_cfg.PixelSnapH = true;
			Menu::font_esp = load_font("GothamPro-Medium.ttf", 11.0f, &esp_cfg);
			if (!Menu::font_esp) Menu::font_esp = Menu::font_main;
			Menu::font_esp_small = load_font("GothamPro-Medium.ttf", 9.0f, &esp_cfg);
			if (!Menu::font_esp_small) Menu::font_esp_small = Menu::font_main;

			ImFontConfig skeet_cfg;
			skeet_cfg.OversampleH = 2;
			skeet_cfg.OversampleV = 2;
			skeet_cfg.PixelSnapH = true;
			static const ImWchar skeet_ranges[] = { 0x0020, 0x00FF, 0 };
			Menu::font_skeet_icons = load_font("AstriumTabs.ttf", 22.0f, &skeet_cfg, skeet_ranges);
			if (!Menu::font_skeet_icons)
			{
				skeet_cfg.FontDataOwnedByAtlas = false; // static .rdata fallback: không để ImGui free
				Menu::font_skeet_icons = io.Fonts->AddFontFromMemoryTTF((void*)assets_fonts_AstriumTabs_ttf, sizeof(assets_fonts_AstriumTabs_ttf), 22.0f, &skeet_cfg, skeet_ranges);
			}

			// Sync the Neverlose popover keybind display with the real in-game menu hotkey
			Menu::menu_toggle_vk = sets->menu.menu_key;

			ImGui_ImplWin32_Init(global::window);
			ImGui_ImplDX9_Init(device);
			Menu::SetupStyle();

			once = false;
		}

		// #40: Surface ESP font phải được khởi tạo ngay khi có _surface (kể cả inject giữa trận)
		if (!surf_fonts_ready && _surface)
		{
			surf::font::setup(surf::font::esp, "Gotham Pro", 17, fw_normal, ff_antialias | ff_dropshadow);
			surf_fonts_ready = true;
		}

		if (sets->menu.panic)
		{
			sets->menu.opened = false;
			Menu::show_menu = false; // #53: đồng bộ 1 nguồn truth
			if (ImGui::GetCurrentContext()) ImGui::GetIO().MouseDrawCursor = false;

			if (global::key[VK_NUMPAD5])
				sets->menu.panic = false;
			global::sendpacket = true;

			return o_endscene(device);
		}

		// #08: khi không còn trong game -> clear toàn bộ con trỏ entity/cmd, tránh dangling (UAF)
		if (_engine && !_engine->in_game())
		{
			{
				std::lock_guard<std::mutex> slk(global::state_mutex);
				global::local = nullptr;
				global::weapon = nullptr;
				global::local_observed = nullptr;
				global::cmd = nullptr;
			}

			if (!global::map_changed)
			{
				events::bomb_timer::defuse_time = events::bomb_timer::explosion_time = events::hitmarker::timer = events::hitmarker::kill_timer = 0.f;
				legit::backtrack::clear_all();
				{
					std::lock_guard<std::recursive_mutex> btlk(legit::backtrack::bt_mutex);
					legit::backtrack::best_record = legit::backtrack::crecord();
				}
				legit::backtrack::draw = false;
				misc::fake_ping::clear();
				{
					std::lock_guard<std::mutex> lk(server::sounds_mutex);
					server::sounds.clear();
				}
				esp::clear_effects();
				global::map_changed = true;
			}
		}

		// #41: phát hiện cạnh phím theo FPS, nhưng KHÔNG xóa key_click ở đây
		// (CreateMove sẽ consume key_click theo tickrate để không rớt phím bấm)
		for (int key_id = 0; key_id <= 0xFE; key_id++)
		{
			if (key[key_id] != (bool)global::key[key_id])
			{
				key[key_id] = (bool)global::key[key_id];
				global::key_click[key_id] = key[key_id];
				if (key[key_id]) global::key_do[key_id] = !global::key_do[key_id];
			}
		}

		/*if (_engine->is_screenshoting())
		{
			console::write("TAKING SCREENSHOT", red);
			return o_endscene(device);
		}*/

		/*if (_engine && _engine->is_connected() && _engine->in_game() && global::cmd)
		{
			auto point = cvector(10, 10, 10);
			cvector screen;
			auto result = w2s_keybode(point, screen);//_debug_overlay->screen_position(point, screen);
			//cout << "w2s result : " << result << ", screen.x : " << screen.x << ", screen.y : " << screen.y << endl;
			if (result == 1 && (obj::in_range(0, 0, screen.x, screen.y, global::screen.right, global::screen.bottom)))//w2s(point, screen))
			{
				prim::filled_box(screen.x - 5, screen.y - 5, screen.x + 5, screen.y + 5, color(255, 0, 0));
			}
		}*/

		//if (_engine->is_connected() && _engine->in_game() && global::cmd && global::cmd->command_number != 0 && global::local)
		//{
			/*cvector angle = global::cmd->viewangles;
			static auto stangle = angle;

			if (stangle != angle)
			{
				auto pmatrix = _engine->w2s_matrix();
				for (int i = 0; i < 4; i++)
					for (int j = 0; j < 4; j++)
					{
						global::w2s_matrix[i][j] = pmatrix[i][j];
						cout << "matrix[" << i << "][" << j << "] -> " << global::w2s_matrix[i][j] << ((i == 0 && j == 3) ? "\n" : ", ");
					}

				stangle = angle;
			}*/

		static bool st_crosshair = true;

		if (_engine && global::local && global::local->valid() && (sets->visuals.crosshair == 1 || (sets->visuals.crosshair == 2 && server::local.type == weap_snip)))//&& ((sets->visuals.crosshair == 1 && global::weapon->get_weaponid() != weapon_none) || (sets->visuals.crosshair == 2 && global::weapon->is_sniper())))
		{
			if (st_crosshair)
			{
				_engine->clientcmd_unrestricted("crosshair 0");
				st_crosshair = false;
			}

			int centerx = global::screen.right / 2;
			int centery = global::screen.bottom / 2;

			d3d::prim::filled_box(centerx - 5, centery, centerx + 6, centery + 1, color::lm());
			d3d::prim::filled_box(centerx, centery - 5, centerx + 1, centery + 6, color::lm());
		}
		else
		{
			if (!st_crosshair && _engine)
			{
				_engine->clientcmd_unrestricted("crosshair 1");
				st_crosshair = true;
			}
		}

		//if (sets->visuals.enabled)
		//	esp::run();
	//}

	//if (!_engine->in_game()) global::map_changed = true;

	/*if (sets->legit.enabled && (sets->legit.backtrack.enabled || (sets->legit.aim.fov > 0.f && sets->legit.aim.kill_delay > 0.f)))
	{
		static bool reset = true;

		if (reset && (!_engine->is_connected() || !_engine->in_game() || !global::local || !global::local->valid()))
		{
			ZeroMemory(legit::backtrack::records, sizeof(legit::backtrack::records));
			legit::backtrack::best_record = legit::backtrack::crecord();
			legit::backtrack::best_fov = 9999.f;
			legit::aimbot::kill_delay = 0.f;

			reset = false;
		}
		else if (!reset && _engine->is_connected() && _engine->in_game() && global::local && global::local->valid())
		{
			reset = true;
		}
	}*/

		legit::trigger::draw();

		if (sets->visuals.enabled && _engine && _engine->in_game() && global::local)
		{
			//esp::draw();
			events::on_draw();
		}

		if (Menu::show_menu != sets->menu.opened)
			sets->menu.opened = Menu::show_menu; // sync when menu closed via X button
		static bool was_menu_open = false;
		const bool menu_is_open = Menu::show_menu || sets->menu.opened;
		const bool binds_hud_on = Menu::IsKeybindsHudEnabled();
		if (menu_is_open)
		{
			was_menu_open = true;
			// Free cursor clip while menu is open (engine clips cursor in fullscreen -> chuột bị kẹt/mất)
			if (GetForegroundWindow() == (HWND)global::window.load())
				ClipCursor(nullptr);
		}
		else if (was_menu_open)
		{
			was_menu_open = false;
			if (ImGui::GetCurrentContext()) ImGui::GetIO().MouseDrawCursor = false;
			SetCursor(LoadCursorA(nullptr, (const char*)32512)); // restore system arrow after software cursor
		}
		// 3D FX overlay (head accessory / wings / magic circle) vẽ bằng ImDrawList giống preview,
		// nên cần chạy 1 frame ImGui kể cả khi menu đóng.
		const bool fx_overlay_on = sets->visuals.enabled && _engine && _engine->in_game() &&
			(sets->visuals.head_accessory > 0 || sets->visuals.energy_wings || sets->visuals.magic_circle);

		if (menu_is_open || binds_hud_on || fx_overlay_on)
		{
			// Lưu/tắt/khôi phục render state để menu không bạc màu/cháy sáng trên map HDR
			DWORD old_srgb = FALSE, old_colorwrite = 0, old_alpha = FALSE;
			device->GetRenderState(D3DRS_SRGBWRITEENABLE, &old_srgb);
			device->GetRenderState(D3DRS_COLORWRITEENABLE, &old_colorwrite);
			device->GetRenderState(D3DRS_ALPHABLENDENABLE, &old_alpha);
			device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
			device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xFFFFFFFF);

			ImGuiIO& imio = ImGui::GetIO();
			imio.MouseDrawCursor = menu_is_open; // chỉ vẽ con trỏ ImGui khi menu mở
			ImGui_ImplDX9_NewFrame();
			ImGui_ImplWin32_NewFrame();
			ImGui::NewFrame();

			if (fx_overlay_on)
				meshfx::render(ImGui::GetBackgroundDrawList());

			if (menu_is_open) Menu::Render();
			else if (binds_hud_on) Menu::RenderKeybindsHud();

			ImGui::EndFrame();
			ImGui::Render();
			ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());

			device->SetRenderState(D3DRS_SRGBWRITEENABLE, old_srgb);
			device->SetRenderState(D3DRS_COLORWRITEENABLE, old_colorwrite);
			device->SetRenderState(D3DRS_ALPHABLENDENABLE, old_alpha);
			if (ImGui::GetCurrentContext())
				ImGui::GetIO().MouseDrawCursor = false;
		}

		return o_endscene(device);
	}

	using reset_fn = long(__stdcall*)(IDirect3DDevice9 * device, D3DPRESENT_PARAMETERS * pp);
	reset_fn o_reset;
	long __stdcall reset_hook(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* pp)
	{
		if (!o_reset)
			return 0;
		std::unique_lock<std::mutex> render_lock(g_render_mutex, std::try_to_lock);
		if (!render_lock.owns_lock() || g_hooks_removing.load())
			return o_reset(device, pp);

		if (device)
			d3d::device = device;

		console::write("d3d reset", darkred);

		if (ImGui::GetCurrentContext())
			ImGui_ImplDX9_InvalidateDeviceObjects();
		d3d::font::restore();
		auto result = o_reset(device, pp);
		if (SUCCEEDED(result))
		{
			if (ImGui::GetCurrentContext())
				ImGui_ImplDX9_CreateDeviceObjects();
			if (d3d::device)
				d3d::font::reset();
			if (_surface)
			{
				surf::font::setup(surf::font::esp, "Gotham Pro", 17, fw_normal, ff_antialias | ff_dropshadow);
				surf_fonts_ready = true;
			}
			if (d3d::device)
			{
				global::screen = get_screen_size();
				if (_engine)
				{
					int ew = 0, eh = 0;
					_engine->get_screen_size(ew, eh);
					if (ew > 0 && eh > 0) { global::screen.left = 0; global::screen.top = 0; global::screen.right = ew; global::screen.bottom = eh; }
				}
			}
		}

		return result;
	}

	convar* sv_cheats = nullptr;

	memory::vthook* panel;
	using painttraverse_fn = void(__thiscall*)(void*, unsigned int vguiPanel, bool forceRepaint, bool allowForce);
	painttraverse_fn o_painttraverse;
	void __fastcall painttraverse_hook(void* ecx, void* edx, unsigned int vguiPanel, bool forceRepaint, bool allowForce)
	{
		if (o_painttraverse)
			o_painttraverse(ecx, vguiPanel, forceRepaint, allowForce);

		if (!_panel)
			return;

		static unsigned int top_panel = 0;
		auto name = _panel->get_name(vguiPanel);
		if (!name)
			return;
		//myfile << name << endl;
		if (top_panel == 0 && !strcmp(name, "MatSystemTopPanel"))
		{
			top_panel = vguiPanel;
			//surf::font::setup(surf::font::esp, "Gotham Pro Medium", 17, fw_normal, ff_antialias | ff_dropshadow);
			//surf::font::setup(surf::font::esp_big, "Gotham Pro Black", 30, fw_semibold, ff_antialias);
		}

		//if (!sv_cheats) sv_cheats = _cvar->find_var("sv_cheats");
		//else surf::font::draw(surf::font::esp_big, 100, 100, color::ptext(), null, to_str(sv_cheats->m_nValue).c_str());

		if (top_panel == 0 || top_panel != vguiPanel || !_surface || !_engine || !_engine->in_game() || sets->menu.panic) return;

		global::local_id = _engine->get_local_id();
		if (global::local_id > 0 && _ent_list)
		{
			std::lock_guard<std::mutex> slk(global::state_mutex);
			global::local = _ent_list->get_centity(global::local_id);
		}

		if (sets->misc.draw_mode == 0) misc::draw::draw();

		// FOV circle & legit draw_fov chạy độc lập với visuals.enabled
		esp::draw_screen_overlays();

		if (!sets->visuals.enabled) return;

		esp::draw();

		/*const auto matrix = _engine->w2s_matrix();
		for (int i = 0; i < 4; i++)
			for (int j = 0; j < 4; j++)
				global::w2s_matrix[i][j] = matrix[i][j];*/

		/*for (int id = 0; id < _engine->get_max_clients()/*_ent_list->get_highest_entity_index()*//*; id++)
		{
			auto entity = _ent_list->get_centity(id);
			if (!entity || !entity->valid() || entity->is_dormant()/* || entity->get_origin().IsZero()*//*) continue;

			//auto class_id = entity->get_clientnetworkable()->get_clientclass()->class_id;

			//if (class_id == CCSPlayer)
			//{
			//	server::max_players = id + 1;

				//if (entity->valid())
				//{
					auto weapon = entity->get_weapon();
					if (weapon)
					{
						auto type = weapon->get_type();
						if (type != weap_max)
						{
							if (id == global::local_id)
							{
								server::local.type = type;
							}
							else if (sets->visuals.enabled && sets->visuals.esp_filter[0] && sets->visuals.esp_show[3])
							{
								if (sets->visuals.esp_bar[3]) server::players[id].clip = weapon->get_clip1();
								server::players[id].weapon = weapon->get_name();
								server::players[id].valid = true;
							}
						}
						else
						{
							if (id == global::local_id) server::local.type = weap_max;
							else
							{
								server::players[id].clip = -1;
								server::players[id].weapon = "none";
							}
						}
					}
					//server::players[id].health = entity->get_clientnetworkable()->get_clientclass()->class_id;
				//}
			//}
			//else
			//{
			//	server::max_entity = id + 1;

			//	if (sets->visuals.enabled && sets->visuals.fancy_w2s)
			//	{
			//		server::entity[id].coord_frame = entity->get_coord_frame();
			//		server::entity[id].valid = true;
			//	}
			//}
		}*/

		/*for (int id = 0; id < min(256, _ent_list->get_highest_entity_index()); id++)
		{
			auto entity = _ent_list->get_centity(id);
			if (!entity || entity->get_origin().IsZero())
			{
				server::players[id].valid = false;
				server::entity[id].valid = false;
				continue;
			}

			//auto class_id = entity->get_clientnetworkable()->get_clientclass()->class_id;

			if (id < 32 && entity->valid())
			{
				auto weapon = entity->get_weapon();
				if (weapon)
				{
					auto type = weapon->get_type();
					if (type != weap_max)
					{
						if (id == global::local_id)
						{
							server::local.type = type;
						}
						else
						{
							server::players[id].clip = weapon->get_clip1();
							server::players[id].weapon = weapon->get_name();
							server::players[id].valid = true;
						}
					}
				}
			}
			else if (id > 32)
			{
				if (sets->visuals.enabled && sets->visuals.fancy_w2s)
				{
					server::entity[id].coord_frame = entity->get_coord_frame();
					server::entity[id].valid = true;
				}
			}
			else if (id < 32)
			{
				server::players[id].valid = false;
			}
		}*/

		// Ã¿ Ã¯Ã»Ã²Ã Ã«Ã±Ã¿, Ã­Ã® Ã­Ã¨Ã·Ã¥Ã£Ã® Ã­Ã¥ Ã¢Ã»Ã¸Ã«Ã®
		/*static unsigned int correct_vgui = NULL;
		if (correct_vgui == NULL)
		{
			const char* vguipanel_name = game::interfaces::panel->get_name(vguiPanel);

			if (strstr(vguipanel_name, "Mat"))
			{
				console::write("/painttraverse/ correct vguipanel_name => " + string(vguipanel_name), green);
				correct_vgui = vguiPanel;
				pt_hooked = true;
			}
			else
			{
				console::write("/painttraverse/ current vguipanel_name => " + string(vguipanel_name), red);
				return;
			}
		}*/

		/*
		vguiPanel
		0x
		*/

		//cout << vguiPanel << endl;

		//game::interfaces::surface->set_color(0, 255, 0, 255);
		//game::interfaces::surface->filled_rect(1, 1, 100, 200);
	}

	// thx catalinadragan22 (c) // uc
	// TODO: Ã¨Ã§Ã³Ã·Ã¨Ã²Ã¼ Ã¯Ã®Ã¤Ã°Ã®Ã¡Ã­Ã¥Ã¥
	memory::vthook* netchannel;
	CNetChan* netchannel_ptr = nullptr;
	using send_datagram_fn = int(__thiscall*)(CNetChan*, /*void*,*/ void*);
	send_datagram_fn o_send_datagram;
	int __fastcall send_datagram_hook(CNetChan* netchannel, void*, void* datagram)
	{
		if (!o_send_datagram)
			return 0;
		if (!netchannel || !_engine || !_engine->in_game())
			return o_send_datagram(netchannel, datagram);

		// #19: Fake Lag / Fake Duck choke packet thật (<= 14 tick), hoạt động với mọi datagram
		const bool lag_feature_on = sets->misc.fakelag_enabled || sets->misc.lag_factor > 0 ||
			sets->misc.fake_duck || sets->misc.fakelag_smart || sets->misc.fakelag_peek_only;
		if (!sets->menu.panic && lag_feature_on && !global::sendpacket && global::chocked_packets.load() < 14)
		{
			return 0; // thực sự không gửi packet tick này
		}

		// #20: fake_ping wrap mọi datagram
		if (sets->misc.fake_ping == 0)
			return o_send_datagram(netchannel, datagram);

		auto instate = netchannel->m_nInReliableState;
		auto in_sequencenr = netchannel->m_nInSequenceNr;

		misc::fake_ping::start(netchannel);
		misc::fake_ping::end(netchannel);

		int ret = o_send_datagram(netchannel, datagram);

		netchannel->m_nInReliableState = instate;
		netchannel->m_nInSequenceNr = in_sequencenr;

		return ret;
	}

	memory::vthook* client;
	using create_move_fn = void(__thiscall*)(void*, int sequence_number, float input_sample_frametime, bool active);
	create_move_fn o_create_move;
	void __fastcall create_move_hook(void* ecx, void* edx,
									int sequence_number,			// sequence_number of this cmd
									float input_sample_frametime,	// Frametime for mouse input sampling
									bool active)
	{
		if (!o_create_move)
			return;

		o_create_move(ecx, sequence_number, input_sample_frametime, active);

		global::cmd = nullptr;
		global::realtime = (float)GetTickCount64() / 1000.f;

		if (!_input)
		{
			return;
		}

		//Ã¢Ã»Ã§Ã»Ã¢Ã Ã¥Ã² Ã®Ã¸Ã¨Ã¡ÃªÃ³ Ã¨Ã§-Ã§Ã  Ã±Ã«Ã¨Ã¸ÃªÃ®Ã¬ Ã·Ã Ã±Ã²Ã»Ãµ Ã§Ã Ã¯Ã°Ã®Ã±Ã®Ã¢
		//cusercmd* cmd = _input->get_usercmd(sequence_number);

		/*if (global::cmd && global::cmd->command_number != 0)
		{
			cout << "global::cmd : " << global::cmd << endl;
			//cout << "global::cmd->buttons : " << global::cmd->buttons << endl;
			//if (global::cmd->buttons & IN_ATTACK)
			//	cout << "shot" << endl;
		}*/

		int cmd_index = sequence_number % MULTIPLAYER_BACKUP;
		if (cmd_index < 0) cmd_index += MULTIPLAYER_BACKUP;

		c_verified_usercmd* verified_usercmd = nullptr;
		DWORD usercmd_ptr = *(DWORD*)((DWORD)_input + USERCMDOFFSET);
		if (usercmd_ptr > 0x10000)
		{
			cusercmd* candidate = &((cusercmd*)usercmd_ptr)[cmd_index];
			if (!IsBadReadPtr(candidate, sizeof(cusercmd)))
			{
				std::lock_guard<std::mutex> slk(global::state_mutex);
				global::cmd = candidate;
			}
		}
		DWORD verified_ptr = *(DWORD*)((DWORD)_input + VERIFIEDCMDOFFSET);
		if (verified_ptr > 0x10000)
		{
			c_verified_usercmd* candidate = &((c_verified_usercmd*)verified_ptr)[cmd_index];
			if (!IsBadWritePtr(candidate, sizeof(c_verified_usercmd)))
				verified_usercmd = candidate;
		}

		// #01: ưu tiên CGlobalVars từ client.dll (CHLClient::Init), fallback server.dll nếu có
		if (_globals == nullptr)
			_globals = interfaces::resolve_globals();

		const int cmd_local_id = (_engine && _engine->is_connected() && _engine->in_game()) ? _engine->get_local_id() : 0;
		centity* cmd_local_ptr = (cmd_local_id > 0 && _ent_list) ? _ent_list->get_centity(cmd_local_id) : nullptr;
		if (!sets->menu.panic && _engine && _ent_list && _globals && _engine->is_connected() && _engine->in_game() && global::cmd && global::cmd->command_number != 0 &&
			cmd_local_id > 0 && cmd_local_ptr)
		{
			{
				std::lock_guard<std::mutex> slk(global::state_mutex);
				global::local_id = cmd_local_id;
				global::local = cmd_local_ptr;
			}
			Vector orig_angles = global::cmd->viewangles;
			global::last_real_angles = orig_angles; // góc ổn định cho radar/anti-spin

			// #08/#20: đổi map -> clear backtrack 14 tick + fake_ping; KHÔNG ghi vtable vào CNetChan đã chết
			if (global::map_changed)
			{
				legit::backtrack::clear_all();
				{
					std::lock_guard<std::recursive_mutex> btlk(legit::backtrack::bt_mutex);
					legit::backtrack::best_record = legit::backtrack::crecord();
				}
				resolver::reset_all();
				misc::fake_ping::clear();
				if (netchannel)
				{
					// CNetChan cũ đã bị destroy cùng map: chỉ hủy hook object, không động vào bộ nhớ cũ
					netchannel->abandon();
					delete netchannel;
					netchannel = nullptr;
					netchannel_ptr = nullptr;
					o_send_datagram = nullptr;
				}
			}

			const bool need_net_hook = sets->misc.fake_ping > 0 || sets->misc.fakelag_enabled || sets->misc.lag_factor > 0 ||
				sets->misc.fake_duck || sets->misc.fakelag_smart || sets->misc.fakelag_peek_only;
			if (!need_net_hook && netchannel)
			{
				if (netchannel_ptr && _clientstate && !IsBadReadPtr(_clientstate, 0x14) && _clientstate->m_NetChannel == netchannel_ptr)
					netchannel->unhook();
				netchannel->abandon();
				delete netchannel;
				netchannel = nullptr;
				netchannel_ptr = nullptr;
				o_send_datagram = nullptr;
			}
			else if (need_net_hook && _clientstate && !IsBadReadPtr(_clientstate, 0x14) && _clientstate->m_NetChannel &&
				(!netchannel || netchannel_ptr != _clientstate->m_NetChannel))
			{
				if (netchannel)
				{
					if (netchannel_ptr && _clientstate->m_NetChannel == netchannel_ptr)
						netchannel->unhook();
					netchannel->abandon();
					delete netchannel;
					netchannel = nullptr;
					o_send_datagram = nullptr;
				}
				netchannel_ptr = _clientstate->m_NetChannel;
				netchannel = new memory::vthook((dword**)netchannel_ptr);
				if (netchannel)
				{
					o_send_datagram = (send_datagram_fn)netchannel->hook_function((dword)send_datagram_hook, 46);
				}
			}

			misc::remove();
			if (global::cmd && (global::cmd->buttons & IN_ATTACK) && global::local && global::local->valid())
				esp::last_shot_eye_pos = global::local->get_eye_pos(); // #36: eye pos lúc bắn cho bullet tracer
			if (_globals == nullptr)
				_globals = interfaces::resolve_globals();
			if (_globals && _globals->interval_per_tick > 0.0f)
			{
				// Ưu tiên curtime thật của client globals; fallback tickbase * interval nếu chưa có
				if (_globals->curtime > 0.0f)
					global::curtime = _globals->curtime;
				else
					global::curtime = (float)global::local->get_tickbase() * _globals->interval_per_tick;
			}
			{
				std::lock_guard<std::mutex> slk(global::state_mutex);
				global::weapon = global::local->get_weapon();
				auto observed = global::local->get_spec_player();
				global::local_observed = (global::local->valid() || observed == nullptr || global::local->get_spec_mode() != 4) ? global::local : observed;
			}
			//weaponinfo_t w;
			//get_weapon_info(global::weapon->get_weaponid(), global::weapon->is_silenced(), w);
			//console::write(str(to_str(w.fPenetrationDistance) + " " + to_str(w.fPenetrationPower) + " " + to_str(w.iBulletType)), color::enabled());
			//cout << dec << w.fPenetrationDistance << " " << w.fPenetrationPower << " " << w.iBulletType << endl;
			
			//obj::spectators::target = global::local->valid() ? global::local : global::local->get_spec_player();
			//auto p_weapon = global::local->get_weapon();
			//auto p_data = p_weapon->get_data();
			//cout << "p_data.name : " << p_data.szClassName << endl;
			//global::weapon = p_weapon;
			//if ((global::weapon = global::local->get_weapon()))
			//	global::wpn_data = global::weapon->get_data();
			//auto id = global::weapon->GetWeaponID();
			//cout << "weapon_id : " << id << endl;
			//cout << "name : " << global::local->get_weapon()->get_data().szClassName << endl;
			//cout << "curtime : " << global::curtime << endl;
			//cout << "next_prim_attack : " << global::weapon->next_primary_attack() << endl;

			//kolonote:
			//css fix for head triggering (bbox_maxs z component is too small)
			//credits: me, wav
			// (c) iwebz kolo
			// TODO: Ã­Ã¥ Ã°Ã Ã¡Ã®Ã²Ã Ã¥Ã², Ã«Ã®Ã¬Ã Ã¥Ã²Ã±Ã¿ Ã¢Ã¨Ã§ Ã·Ã¥Ãª, Ã±ÃªÃ®Ã°Ã¥Ã¥ Ã¢Ã±Ã¥Ã£Ã® - Ã·Ã²Ã®-Ã²Ã® Ã³Ã±Ã²Ã Ã°Ã¥Ã«Ã®
			/*for (INT ax = 1; ax <= _engine->get_max_clients(); ax++)
			{
				centity* pBaseEntity = _ent_list->get_centity(ax);

				if (!pBaseEntity
					|| !pBaseEntity->valid()
					|| pBaseEntity == global::local)
					continue;

				PVOID pCollisionProperty = pBaseEntity->GetCollisionProperty();

				PFLOAT pfvecMaxsZ = (PFLOAT)((DWORD)pCollisionProperty + 0x1C);//vecMaxs.z
				PFLOAT pfvecMaxsZTwo = (PFLOAT)((DWORD)pCollisionProperty + 0x34);//vecMaxs2.z ???

				Vector vMini, vMaxi;
				pBaseEntity->get_render_bounds(vMini, vMaxi);

				if (*pfvecMaxsZ == vMaxi.z && *pfvecMaxsZTwo == vMaxi.z)
					continue;

				*pfvecMaxsZ = vMaxi.z;
				*pfvecMaxsZTwo = vMaxi.z;

				Vector vecSize;
				VectorSubtract(vMaxi, vMini, vecSize);
				float fNewRadius = vecSize.Length() * 0.5f;

				*(PFLOAT)((DWORD)pCollisionProperty + 0x38) = fNewRadius;//m_flRadius

				pBaseEntity->add_eflags(0x4000);
			}*/

			// #32: cập nhật loại vũ khí local vô điều kiện mỗi tick (autopistol cần khi tắt Legit)
			server::local.type = global::weapon ? global::weapon->get_type() : weap_max;

			if ((sets->legit.enabled && sets->legit.aim.fov > 0.f) || sets->legit.backtrack.enabled || sets->legit.knifebot || sets->legit.trigger._enabled || sets->info.opened || sets->spec.opened || (sets->visuals.enabled && ((sets->visuals.esp_filter[0] && sets->visuals.esp_show[2]) || sets->visuals.crosshair == 2)))
			{
				legit::start();

				// #32: duyệt 1..max_clients (bỏ worldspawn id 0, không bỏ sót player cuối)
				int max_cl = _engine->get_max_clients();
				for (int id = 1; id <= max_cl && id < 65; id++)
				{
					if (id == global::local_id)
					{
						//server::players[id].valid = false;
						continue;
					}

					centity* entity = _ent_list->get_centity(id);
					player_info_t pinfo;
					if (!entity || entity->is_dormant() || !_engine->get_playerinfo(id, &pinfo))
					{
						//server::players[id].valid = false;
						//ZeroMemory(legit::backtrack::records[id], sizeof(legit::backtrack::records[id]));
						continue;
					}

					legit::loop(id, entity);

					/*if (sets->visuals.enabled && sets->visuals.esp_filter[0] && sets->visuals.esp_show[3])
					{
						if (entity->valid())
						{
							auto weapon = entity->get_weapon();
							if (weapon)
							{
								auto type = weapon->get_type();
								if (type != weap_max)
								{
									if (sets->visuals.esp_bar[3]) server::players[id].clip = weapon->get_clip1();
									server::players[id].weapon = weapon->get_name();
									server::players[id].valid = true;
								}
								else
								{
									server::players[id].clip = -1;
									server::players[id].weapon = "none";
								}
							}
							else
							{
								server::players[id].clip = -1;
								server::players[id].weapon = "none";
							}
						}
					}*/

					/*server::max_players = id + 1;
					if (sets->info.opened)
					{
						auto weapon = entity->get_weapon();
						server::players[id].health = entity->get_hp();
						server::players[id].clip = weapon ? weapon->get_clip1() : -1;
						server::players[id].team = entity->get_team();
						server::players[id].lifestate = entity->get_life_state();
						server::players[id].weapon = weapon ? weapon->get_name() : "invalid";
					}
					server::players[id].name = pinfo.name;
					if (sets->spec.opened) server::players[id].spec_player = entity->get_spec_player();
					server::players[id].valid = true;*/
				}
			
				legit::end();
			}


			//auto cl_interp = _cvar->FindVar("cl_interp");
			//if (cl_interp->m_nValue > 5) _cvar->ConsoleColorPrintf(color(0, 255, 0), "cl_interp %i", cl_interp->m_nValue);
			//else _cvar->ConsoleColorPrintf(color(255, 0, 0), "cl_interp %i", cl_interp->m_nValue);
			//cout << "cl_interp " << cl_interp->m_fValue << endl;

			misc::run();
			if (sets->legit.knifebot || (sets->rage.enabled && sets->misc.auto_knife))
				legit::knifebot::run();

			bool shot_fired = false;
			if (sets->rage.enabled)
			{
				shot_fired = rage::magic_bullet(orig_angles);
			}

			if (!shot_fired && !(global::cmd->buttons & (IN_ATTACK | IN_ATTACK2)))
			{
				rage::anti_aim();
			}
			else if (!shot_fired && (global::cmd->buttons & IN_ATTACK) &&
				((sets->rage.enabled && (sets->rage.no_recoil || sets->rage.no_spread)) || sets->misc.norecoil ||
				(sets->legit.aim.standalone_rcs && !global::legit_rcs_applied)))
			{
				// #27: chỉ chạy standalone RCS khi đúng feature bật & Legit chưa trừ recoil
				rage::standalone_rcs();
			}

			rage::fix_movement(global::cmd, orig_angles);
			rage::normalize_angles(global::cmd->viewangles);
			global::last_sent_angles = global::cmd->viewangles;
			misc::draw::clear(true);
			global::map_changed = false;
		}
		else
		{
			// #08: clear con trỏ khi chết/spectate/disconnect + reset map_changed
			if (!_engine || !_engine->in_game() || !_engine->is_connected())
			{
				std::lock_guard<std::mutex> slk(global::state_mutex);
				global::local = nullptr;
				global::weapon = nullptr;
				global::local_observed = nullptr;
				global::cmd = nullptr;
			}
			// KHÔNG clear global::map_changed ở đây: endscene đặt true khi rời game và
			// block reset đầu create_move nhánh in_game mới được phép clear nó.
			global::sendpacket = true; // không để kẹt trạng thái choke khi chết/spectate
			misc::draw::clear(false);
		}

		if (!global::sendpacket)
		{
			global::chocked_packets++;
			if (global::chocked_packets > 14)
			{
				global::sendpacket = true;
				global::chocked_packets = 0;
			}
		}
		else global::chocked_packets = 0;

		if (verified_usercmd && global::cmd && !sets->menu.panic)
		{
			verified_usercmd->m_cmd = *global::cmd;
			verified_usercmd->m_crc = global::cmd->GetChecksum();
		}

		// #41: consume key_click theo tickrate sau khi đã xử lý xong (không rớt phím bấm)
		for (int k = 0; k <= 0xFE; k++)
			global::key_click[k] = false;
	}

	using frame_stage_notify_fn = void(__thiscall*)(void*, clientframestage_t stage);
	frame_stage_notify_fn o_frame_stage_notify;
	void __fastcall frame_stage_notify_hook(void* ecx, void* edx, clientframestage_t stage)
	{
		// #47: Custom 3D Player Model Changer — precache qua string table + lưu/restore model index gốc
		static std::unordered_map<int, int> saved_models;
		static int saved_models_map = -1;
		if (!_engine || !_engine->is_connected() || !_engine->in_game())
			saved_models.clear(); // map change/disconnect: model index cũ không còn hợp lệ
		auto restore_models = []()
		{
			if (!_ent_list) { saved_models.clear(); return; }
			for (auto& kv : saved_models)
			{
				centity* ent = _ent_list->get_centity(kv.first);
				if (ent && ent->valid())
					ent->set_model_index_virtual(kv.second);
			}
			saved_models.clear();
		};

		if (_engine && _engine->is_connected() && _engine->in_game() && !sets->menu.panic)
		{
			if (!sets->visuals.enable_custom_model)
			{
				restore_models();
			}
			else if (global::local && global::local->valid() && (stage == FRAME_RENDER_START || stage == FRAME_NET_UPDATE_POSTDATAUPDATE_START))
			{
				if (!ModelMgr::model_entries.empty() && _model_info)
				{
					int sel = sets->visuals.model_selection;
					if (sel >= 0 && sel < (int)ModelMgr::model_entries.size())
					{
						const char* m_path = ModelMgr::model_entries[sel].model_path.c_str();

						// Precache model vào bảng "modelprecache" để get_model_index không trả -1
						if (_string_table_container)
						{
							INetworkStringTable* tbl = _string_table_container->FindTable("modelprecache");
							if (tbl && tbl->FindStringIndex(m_path) < 0)
								tbl->AddString(false, m_path, -1, nullptr);
						}

						int custom_idx = _model_info->get_model_index(m_path);
						if (custom_idx <= 0)
						{
							std::string dl_path = "download/" + std::string(m_path);
							if (_string_table_container)
							{
								INetworkStringTable* tbl = _string_table_container->FindTable("modelprecache");
								if (tbl && tbl->FindStringIndex(dl_path.c_str()) < 0)
									tbl->AddString(false, dl_path.c_str(), -1, nullptr);
							}
							custom_idx = _model_info->get_model_index(dl_path.c_str());
						}

						if (custom_idx > 0)
						{
							int lid = global::local_id;
							if (saved_models.find(lid) == saved_models.end())
								saved_models[lid] = global::local->get_model_index();
							// Luôn áp dụng cho local nếu bật (dù local_only hay không)
							if (!IsBadWritePtr(global::local, 0x100)) global::local->set_model_index_virtual(custom_idx);

							if (!sets->visuals.custom_model_local_only && _ent_list)
							{
								for (int i = 1; i <= _engine->get_max_clients() && i < 65; i++)
								{
									if (i == lid) continue;
									centity* ent = _ent_list->get_centity(i);
									if (ent && ent->valid() && (sets->visuals.friends || ent->get_team() != global::local->get_team()))
									{
										if (saved_models.find(i) == saved_models.end())
											saved_models[i] = ent->get_model_index();
										if (!IsBadWritePtr(ent, 0x100)) ent->set_model_index_virtual(custom_idx);
									}
								}
							}
						}
					}
				}
			}
		}

		// #56: Thirdperson local Spinbot + Static Radar.
		// CS:S dùng CÙNG biến CPlayerState::v_angle (deadflag+4) cho cả hai:
		//   - C_CSPlayer::UpdateClientSideAnimation(): animstate.Update(EyeAngles()[YAW], ...) -> m_angRender (model 3rd person)
		//   - HUD radar: LocalEyeAngles() -> pl.v_angle
		// => tách theo THỜI ĐIỂM thay vì theo biến:
		//   trước o_frame_stage_notify (OnRenderStart cập nhật animation) ghi góc AA để model quay,
		//   sau khi original trả về (HUD/radar vẽ sau bước này) trả lại góc thật để radar đứng yên.
		bool restore_stable_radar_angles = false;
		if (stage == FRAME_RENDER_START && _engine && _engine->is_connected() && _engine->in_game() &&
			global::local && global::local->valid() && global::local->get_life_state() == 0 && !sets->menu.panic)
		{
			auto write_local_angles = [](const qangle& a)
			{
				if (offsets::angles && offsets::angles < 0x4000)
				{
					qangle* ang = (qangle*)((DWORD)global::local + offsets::angles);
					if (!IsBadWritePtr(ang, sizeof(qangle))) *ang = a;
				}
				if (offsets::deadflag && offsets::deadflag < 0x4000)
				{
					qangle* vangle = (qangle*)((DWORD)global::local + offsets::deadflag + 0x4);
					if (!IsBadWritePtr(vangle, sizeof(qangle))) *vangle = a;
				}
			};

			const bool aa_active = (sets->rage.anti_aim || sets->rage.spinbot || sets->rage.pitch_aa != 0 || sets->rage.yaw_aa != 0);
			qangle real_ang = global::last_real_angles;
			rage::normalize_angles(real_ang);
			qangle vis_ang = global::last_sent_angles;
			rage::normalize_angles(vis_ang);

			if (sets->visuals.thirdperson && aa_active)
			{
				// Cấp góc AA cho animstate.Update() bên trong o_frame_stage_notify -> model local quay
				write_local_angles(vis_ang);
				// Static Radar bật: sau khi animation update xong sẽ trả lại góc thật cho HUD/radar
				restore_stable_radar_angles = sets->visuals.anti_radar_spin;
			}
			else if (sets->visuals.anti_radar_spin)
			{
				// Không có thirdperson-AA: giữ góc thật để radar không quay theo AA
				write_local_angles(real_ang);
			}
		}

		// Call original AFTER setting visual angles (OnRenderStart -> UpdateClientSideAnimations)
		if (o_frame_stage_notify)
			o_frame_stage_notify(ecx, stage);

		// Trả v_angle/m_angEyeAngles về góc thật NGAY sau animation update, trước khi HUD/radar được vẽ
		if (restore_stable_radar_angles && stage == FRAME_RENDER_START && global::local)
		{
			qangle real_ang = global::last_real_angles;
			rage::normalize_angles(real_ang);
			if (offsets::angles && offsets::angles < 0x4000)
			{
				qangle* ang = (qangle*)((DWORD)global::local + offsets::angles);
				if (!IsBadWritePtr(ang, sizeof(qangle))) *ang = real_ang;
			}
			if (offsets::deadflag && offsets::deadflag < 0x4000)
			{
				qangle* vangle = (qangle*)((DWORD)global::local + offsets::deadflag + 0x4);
				if (!IsBadWritePtr(vangle, sizeof(qangle))) *vangle = real_ang;
			}
		}
	}

	memory::vthook* input;
	using get_usercmd_fn = cusercmd*(__thiscall*)(void*, int sequence_number);
	get_usercmd_fn o_get_usercmd;
	cusercmd* __fastcall get_usercmd_hook(void* ecx, void* edx, int sequence_number)
	{
		if (!_input) return nullptr;
		int idx = sequence_number % MULTIPLAYER_BACKUP;
		if (idx < 0) idx += MULTIPLAYER_BACKUP;
		cusercmd* arr = *(cusercmd**)((DWORD)_input + USERCMDOFFSET);
		if (!arr || IsBadReadPtr(&arr[idx], sizeof(cusercmd))) return nullptr;
		return &arr[idx];
	}

	memory::vthook* model_render;
	using draw_model_execute_fn = void(__thiscall*)(void*, const DrawModelState_t & state, const ModelRenderInfo_t & p_info, matrix3x4_t * p_custom_bone_to_world);
	draw_model_execute_fn o_draw_model_execute;
	void __fastcall draw_model_execute_hook(void* ecx, void* edx, const DrawModelState_t& state, const ModelRenderInfo_t& p_info, matrix3x4_t* p_custom_bone_to_world)
	{
		if (!model_render || !o_draw_model_execute)
			return;

		// #10: KHÔNG unhook/rehook vtable mỗi lần vẽ (race condition với multicore rendering)
		// models::run gọi thẳng con trỏ hàm gốc đã lưu (models::draw_orig)
		models::draw_orig = o_draw_model_execute;

		if (_engine && _ent_list && _model_info && _render_view)
			models::run(state, p_info, p_custom_bone_to_world);
		else
			o_draw_model_execute(ecx, state, p_info, p_custom_bone_to_world);
	}

	inline void bypass_cheats_thirdperson()
	{
		if (!_cvar) return;
		static bool bypassed = false;
		if (!bypassed)
		{
			auto sv_cheats = _cvar->find_var("sv_cheats");
			if (sv_cheats)
			{
				*(int*)((DWORD)sv_cheats + 0x14) &= ~FCVAR_CHEAT;
				*(int*)((DWORD)sv_cheats + 0x14) &= ~FCVAR_NOT_CONNECTED;
				*(int*)((DWORD)sv_cheats + 0x14) &= ~FCVAR_REPLICATED;
			}

			auto cmd_tp = _cvar->FindCommand("thirdperson");
			if (cmd_tp) *(int*)((DWORD)cmd_tp + 0x14) &= ~FCVAR_CHEAT;

			auto cmd_fp = _cvar->FindCommand("firstperson");
			if (cmd_fp) *(int*)((DWORD)cmd_fp + 0x14) &= ~FCVAR_CHEAT;

			auto cmd_cam = _cvar->FindCommand("cam_command");
			if (cmd_cam) *(int*)((DWORD)cmd_cam + 0x14) &= ~FCVAR_CHEAT;

			auto cam_idealdist = _cvar->find_var("cam_idealdist");
			if (cam_idealdist) *(int*)((DWORD)cam_idealdist + 0x14) &= ~FCVAR_CHEAT;

			auto cam_idealyaw = _cvar->find_var("cam_idealyaw");
			if (cam_idealyaw) *(int*)((DWORD)cam_idealyaw + 0x14) &= ~FCVAR_CHEAT;

			auto cam_idealpitch = _cvar->find_var("cam_idealpitch");
			if (cam_idealpitch) *(int*)((DWORD)cam_idealpitch + 0x14) &= ~FCVAR_CHEAT;

			auto cam_collision = _cvar->find_var("cam_collision");
			if (cam_collision) *(int*)((DWORD)cam_collision + 0x14) &= ~FCVAR_CHEAT;

			bypassed = true;
		}
	}

	memory::vthook* clientmode;
	using override_view_fn = void(__thiscall*)(void*, cviewsetup* p_setup);
	override_view_fn o_override_view;
	void __fastcall override_view_hook(void* ecx, void* edx, cviewsetup* p_setup)
	{
		if (o_override_view)
			o_override_view(ecx, p_setup);

		if (p_setup && _engine && _engine->in_game() && !sets->menu.panic)
		{
			static bool prev_tp_state = false;
			static int saved_sv_cheats = -1;
			static centity* last_tp_local = nullptr;
			if (global::local != last_tp_local)
			{
				last_tp_local = global::local;
				prev_tp_state = false; // map change / respawn / new local entity -> re-apply camera state
			}
			const bool local_ok = global::local && global::local->valid();
			if (local_ok)
			{
				if (sets->visuals.enabled && sets->visuals.fov > 0.0f && !global::local->is_scoped())
					p_setup->fov = sets->visuals.fov;

				if (sets->misc.fake_duck && sets->misc.fake_duck_bind.is() != bind_false)
				{
					p_setup->origin.z = global::local->get_origin().z + 64.0f;
				}
			}

			const bool alive = local_ok && global::local->get_life_state() == 0;
			const bool want_tp = sets->visuals.thirdperson && alive;
			bool* cam_tp = (_input && !IsBadWritePtr(_input, 0xC0)) ? _input->m_fCameraInThirdPerson() : nullptr;
			const bool engine_tp = cam_tp && *cam_tp;

			if (!want_tp)
			{
				if (prev_tp_state || engine_tp)
				{
					if (!sv_cheats && _cvar) sv_cheats = _cvar->find_var("sv_cheats");
					if (sv_cheats && saved_sv_cheats >= 0 && !IsBadWritePtr(&sv_cheats->m_nValue, sizeof(int)))
					{
						sv_cheats->m_nValue = saved_sv_cheats;
						saved_sv_cheats = -1;
					}
					if (_input && !IsBadWritePtr(_input, 0xC0)) _input->cam_to_first_person();
					_engine->clientcmd_unrestricted("firstperson");
				}
				if (cam_tp) *cam_tp = false;
				prev_tp_state = false;
			}
			else
			{
				if (!prev_tp_state || !engine_tp)
				{
					bypass_cheats_thirdperson();
					if (!sv_cheats) sv_cheats = _cvar ? _cvar->find_var("sv_cheats") : nullptr;
					if (sv_cheats && !IsBadWritePtr(&sv_cheats->m_nValue, sizeof(int)))
					{
						if (saved_sv_cheats < 0) saved_sv_cheats = sv_cheats->m_nValue;
						sv_cheats->m_nValue = 1;
					}
					if (_input && !IsBadWritePtr(_input, 0xC0)) _input->cam_to_third_person();
					_engine->clientcmd_unrestricted("thirdperson");
				}
				if (cam_tp) *cam_tp = true;
				prev_tp_state = true;
			}

			if (want_tp && local_ok)
			{
				qangle cam_angles = p_setup->angles;
				if (sets->visuals.thirdperson_reverse)
				{
					cam_angles.y += 180.0f;
				}

				Vector forward, right, up;
				AngleVectors(cam_angles, &forward, &right, &up);

				Vector eye_pos = global::local->get_eye_pos();
				float dist = sets->visuals.thirdperson_dist > 10.0f ? sets->visuals.thirdperson_dist : 120.0f;
				Vector target_pos = eye_pos - (forward * dist);

				if (_engine_trace)
				{
					trace_t tr = {};
					ray_t ray;
					ray.Init(eye_pos, target_pos, Vector(-6, -6, -6), Vector(6, 6, 6));
					itracefilter filter;
					filter.skip = global::local;
					_engine_trace->trace_ray(ray, MASK_SOLID, &filter, &tr);

					if (tr.fraction < 1.0f)
					{
						target_pos = eye_pos - (forward * (dist * tr.fraction * 0.9f));
					}
				}

				p_setup->origin = target_pos;
				p_setup->angles = cam_angles;
			}
		}
	}

	using get_vm_fov_fn = float(__thiscall*)(void*);
	get_vm_fov_fn o_get_vm_fov;
	float __fastcall get_vm_fov_hook(void* ecx, void* edx)
	{
		if (!sets->menu.panic && sets->visuals.enabled && sets->visuals.viewmodel_fov > 0.0f)
			return sets->visuals.viewmodel_fov;
		if (!sets->menu.panic && sets->visuals.enabled && cvar(vm_fov).value > 0)
			return cvar(vm_fov).value;
		return o_get_vm_fov ? o_get_vm_fov(ecx) : 68.0f;
	}

	memory::vthook* surface;
	using lock_cursor_fn = void(__fastcall*)(isurface*);
	lock_cursor_fn o_lock_cursor;
	void __fastcall lock_cursor_hook(isurface* surface, void*)
	{
		if (!surface)
			return;

		if (sets->menu.opened)
		{
			surface->unlock_cursor();//61
			if (global::lock_cursor) *global::lock_cursor = false;
		}
		else
		{
			if (global::lock_cursor) *global::lock_cursor = true;
			if (o_lock_cursor) o_lock_cursor(surface);
		}
	}

	memory::vthook* engine_sound;
	using emit_sound_fn = void(__thiscall*)(void*, irecipientfilter&, int, int, const char*, float, float, int, int, int, const Vector*, const Vector*, void*, bool, float, int);
	using emit_sound_level_fn = void(__thiscall*)(void*, irecipientfilter&, int, int, const char*, float, int, int, int, int, const Vector*, const Vector*, void*, bool, float, int);
	emit_sound_fn o_emit_sound;
	emit_sound_level_fn o_emit_sound_level;

	inline void handle_sound_event(int entity_index, const char* sample, const Vector* origin)
	{
		if (!sample || !_ent_list || !global::local || !sets->visuals.enabled) return;
		if (!(sets->visuals.sound_esp || sets->visuals.footstep_rings)) return;
		if (entity_index < 0 || entity_index >= 65 || entity_index == global::local_id) return;
		auto player = _ent_list->get_centity(entity_index);
		if (!player || !player->valid()) return;
		if (!sets->visuals.friends && player->get_team() == global::local->get_team()) return;

		server::sound snd;
		bool is_foot = (strstr(sample, "footstep") || strstr(sample, "player/footsteps"));
		if (is_foot)
		{
			snd.position = (origin && !origin->IsZero()) ? *origin : player->get_abs_origin();
			snd.time = global::curtime;
			snd.col = (player->get_team() == 2) ? color(255, 100, 50) : color(50, 150, 255);
		}
		else if (strlen(sample) >= 3 && sample[0] == ')' && sample[1] == 'w' && sample[2] == 'e')
		{
			snd.position = player->get_abs_origin();
			snd.time = global::curtime;
			snd.col = color(255, 0, 0);
		}
		else return;

		std::lock_guard<std::mutex> lk(server::sounds_mutex);
		server::sounds.push_back(snd);
		while (server::sounds.size() > 256) server::sounds.pop_front();
	}

	void __fastcall emit_sound_hook(void* ecx, void* edx, irecipientfilter& filter, int entity_index, int channel, const char* sample,
		float volume, float attenuation, int flags, int pitch, int special_dsp,
		const Vector* origin, const Vector* direction, void* shit, bool update_positions, float soundtime, int speakerentity)
	{
		if (!o_emit_sound)
			return;

		handle_sound_event(entity_index, sample, origin);
		o_emit_sound(ecx, filter, entity_index, channel, sample, volume, attenuation, flags, pitch, special_dsp, origin, direction, shit, update_positions, soundtime, speakerentity);
	}

	// #23: overload EmitSound index 5 với soundlevel_t
	void __fastcall emit_sound_level_hook(void* ecx, void* edx, irecipientfilter& filter, int entity_index, int channel, const char* sample,
		float volume, int soundlevel, int flags, int pitch, int special_dsp,
		const Vector* origin, const Vector* direction, void* shit, bool update_positions, float soundtime, int speakerentity)
	{
		if (!o_emit_sound_level)
			return;

		handle_sound_event(entity_index, sample, origin);
		o_emit_sound_level(ecx, filter, entity_index, channel, sample, volume, soundlevel, flags, pitch, special_dsp, origin, direction, shit, update_positions, soundtime, speakerentity);
	}

	memory::vthook* event_manager;
	using fire_event_clientside_fn = bool(__thiscall*)(void*, igameevent*);
	fire_event_clientside_fn o_fire_event_clientside;
	bool __fastcall fire_event_clientside_hook(void* ecx, void* edx, igameevent* p_event)
	{
		if (p_event)
		{
			const char* name = p_event->get_name();
			if (name)
			{
				if (strcmp(name, "bullet_impact") == 0)
				{
					int userid = p_event->get_int("userid");
					if (sets->visuals.enabled && (sets->visuals.bullet_tracers || sets->visuals.impact_rings) && _engine && userid >= 0 && global::local_id > 0 && _engine->get_player_for_userid(userid) == global::local_id && global::local && global::local->valid())
					{
						cvector impact_pos(p_event->get_float("x"), p_event->get_float("y"), p_event->get_float("z"));
						// #50: ưu tiên eye_pos lúc bắn (last_shot_eye_pos) thay vì vị trí hiện tại (trễ 1 RTT)
						cvector eye_pos = esp::last_shot_eye_pos.IsZero() ? global::local->get_eye_pos() : esp::last_shot_eye_pos;
						int kind = sets->visuals.bullet_tracers ? 0 : 1; // 1 = chỉ impact ring
						esp::add_bullet_tracer(eye_pos, impact_pos, sets->visuals.bullet_tracers_color, kind);
					}
				}
				else if (strcmp(name, "player_hurt") == 0)
				{
					int attacker_id = _engine ? _engine->get_player_for_userid(p_event->get_int("attacker")) : 0;
					if (sets->visuals.enabled && global::local_id > 0 && attacker_id == global::local_id)
					{
						if (sets->visuals.screen_hit_pulse)
							esp::trigger_screen_hit_pulse();
						int victim_id = _engine ? _engine->get_player_for_userid(p_event->get_int("userid")) : 0;
						centity* victim = (_ent_list && victim_id > 0) ? _ent_list->get_entity(victim_id) : nullptr;
						if (victim && sets->visuals.damage_indicator)
						{
							cvector hit_pos = victim->get_eye_pos();
							int dmg = p_event->get_int("dmg_health");
							bool head = (p_event->get_int("hitgroup") == 1);
							esp::add_damage_indicator(hit_pos, dmg, head);
						}
					}
				}
				else if (strcmp(name, "player_death") == 0)
				{
					int attacker_id = _engine ? _engine->get_player_for_userid(p_event->get_int("attacker")) : 0;
					if (sets->visuals.enabled && sets->visuals.kill_effect > 0 && global::local_id > 0 && attacker_id == global::local_id)
					{
						int victim_id = _engine ? _engine->get_player_for_userid(p_event->get_int("userid")) : 0;
						centity* victim = (_ent_list && victim_id > 0) ? _ent_list->get_entity(victim_id) : nullptr;
						if (victim)
						{
							cvector death_pos = victim->get_origin();
							esp::add_kill_effect(death_pos, sets->visuals.kill_effect, sets->visuals.kill_effect_color);
						}
					}
				}
				events::on_fire_event(p_event, name);
			}
		}

		return o_fire_event_clientside ? o_fire_event_clientside(ecx, p_event) : false;
	}

	void do_them()
	{
		if (global::window) {
			o_wndproc = reinterpret_cast<wndproc>(SetWindowLongPtr(global::window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(wndproc_hook)));
			console::write_hex("[+] o_wndproc hooked", (dword)o_wndproc, darkgreen);
		}

		if (game::signatures::d3d9_device && !IsBadReadPtr((void*)game::signatures::d3d9_device, sizeof(DWORD))) {
			d3d9 = new memory::vthook((dword**)game::signatures::d3d9_device);
			o_endscene = (endscene_fn)d3d9->hook_function((dword)endscene_hook, 42);
			o_reset = (reset_fn)d3d9->hook_function((dword)reset_hook, 16);
			console::write("[+] d3d9 hooked", darkgreen);
		}

		if (_panel && !IsBadReadPtr((void*)_panel, sizeof(DWORD))) {
			panel = new memory::vthook((dword**)_panel);
			o_painttraverse = (painttraverse_fn)panel->hook_function((dword)painttraverse_hook, 41);
			console::write("[+] panel hooked", darkgreen);
		}

		if (_surface && !IsBadReadPtr((void*)_surface, sizeof(DWORD))) {
			surface = new memory::vthook((dword**)_surface);
			o_lock_cursor = (lock_cursor_fn)surface->hook_function((dword)lock_cursor_hook, 62);
			console::write("[+] surface hooked", darkgreen);
		}

		if (_client && !IsBadReadPtr((void*)_client, sizeof(DWORD))) {
			client = new memory::vthook((dword**)_client);
			console::write("[+] client hooked", darkgreen);

			o_create_move = (create_move_fn)client->hook_function((dword)create_move_hook, 21);
			console::write("[+] create_move hooked", darkgreen);

			o_frame_stage_notify = (frame_stage_notify_fn)client->hook_function((dword)frame_stage_notify_hook, 35);
			console::write("[+] frame_stage_notify hooked", darkgreen);
		}

		if (_model_render && !IsBadReadPtr((void*)_model_render, sizeof(DWORD))) {
			model_render = new memory::vthook((dword**)_model_render);
			o_draw_model_execute = (draw_model_execute_fn)model_render->hook_function((dword)draw_model_execute_hook, 19);
			console::write("[+] model_render hooked", darkgreen);
		}

		if (_clientmode && !IsBadReadPtr((void*)_clientmode, sizeof(DWORD))) {
			clientmode = new memory::vthook((dword**)_clientmode);
			o_override_view = (override_view_fn)clientmode->hook_function((dword)override_view_hook, 16);
			o_get_vm_fov = (get_vm_fov_fn)clientmode->hook_function((dword)get_vm_fov_hook, 32);
			console::write("[+] clientmode hooked", darkgreen);
		}

		if (_engine_sound && !IsBadReadPtr((void*)_engine_sound, sizeof(DWORD))) {
			engine_sound = new memory::vthook((dword**)_engine_sound);
			o_emit_sound = (emit_sound_fn)engine_sound->hook_function((dword)emit_sound_hook, 4);
			o_emit_sound_level = (emit_sound_level_fn)engine_sound->hook_function((dword)emit_sound_level_hook, 5);
			console::write("[+] engine_sound hooked (idx 4+5)", darkgreen);
		}

		if (_event_manager && !IsBadReadPtr((void*)_event_manager, sizeof(DWORD))) {
			event_manager = new memory::vthook((dword**)_event_manager);
			// igameeventmanager2::FireEventClientSide is vtable index 8 (10 = FreeEvent)
			o_fire_event_clientside = (fire_event_clientside_fn)event_manager->hook_function((dword)fire_event_clientside_hook, 8);
			console::write("[+] event_manager hooked (idx 8)", darkgreen);
		}
	}

	void remove()
	{
		console::write("removing wndproc_hook");
		if (global::window && o_wndproc)
			SetWindowLongPtr(global::window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(o_wndproc));

		g_hooks_removing.store(true);
		console::write("removing other hooks");
		if (d3d9) { d3d9->unhook(); delete d3d9; d3d9 = nullptr; }
		if (panel) { panel->unhook(); delete panel; panel = nullptr; }
		if (surface) { surface->unhook(); delete surface; surface = nullptr; }
		if (client) { client->unhook(); delete client; client = nullptr; }
		if (input) { input->unhook(); delete input; input = nullptr; }
		if (model_render) { model_render->unhook(); delete model_render; model_render = nullptr; }
		if (clientmode) { clientmode->unhook(); delete clientmode; clientmode = nullptr; }
		if (engine_sound) { engine_sound->unhook(); delete engine_sound; engine_sound = nullptr; }
		if (event_manager) { event_manager->unhook(); delete event_manager; event_manager = nullptr; }

		if (netchannel)
		{
			if (netchannel_ptr && _clientstate && !IsBadReadPtr(_clientstate, 0x14) && _clientstate->m_NetChannel == netchannel_ptr)
				netchannel->unhook();
			netchannel->abandon();
			delete netchannel;
			netchannel = nullptr;
			netchannel_ptr = nullptr;
			o_send_datagram = nullptr;
		}

		// Chờ endscene/reset hook đang chạy xong (không TOCTOU), rồi mới dọn D3D9/ImGui
		{
			std::lock_guard<std::mutex> render_lock(g_render_mutex);
			d3d::font::restore();
			if (ImGui::GetCurrentContext())
			{
				ImGui_ImplDX9_Shutdown();
				ImGui_ImplWin32_Shutdown();
				ImGui::DestroyContext();
			}
		}
		for (int i = 0; i < g_hook_font_count; i++)
			RemoveFontResourceExA(g_hook_fonts[i].c_str(), FR_PRIVATE, 0);
		g_hook_font_count = 0;
		ClipCursor(nullptr);
	}
}
