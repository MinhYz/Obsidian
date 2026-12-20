#pragma once
#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "imgui_internal.h"
#ifdef _WIN32
#include "imgui_impl_win32.h"
#include "imgui_impl_dx9.h"
#endif
#include "../core/settings.h"
#include "../core/config_manager.h"
namespace Menu
{
	enum UITheme
	{
		THEME_SKEET = 0,
		THEME_NEVERLOSE_V4
	};

	enum UILayout
	{
		LAYOUT_GAMESENSE = 0, // Gamesense (Skeet Classic)
		LAYOUT_NEVERLOSE_V4   // Neverlose CS2 v4 (Dark / Blue / Light + Gear Popups)
	};

	extern bool show_menu;
	bool IsKeybindsHudEnabled();
	void RenderKeybindsHud();
	extern bool is_binding_key;
	extern int menu_toggle_vk;  // Configurable VK code to toggle menu (default 0x4D = 'M')
	extern int current_tab;
	extern int current_theme;
	extern int current_layout;
	extern int nl_surface_mode; // 0: Dark, 1: Blue, 2: Violet, 3: Light
	extern int nl_custom_accent;
	struct NLBlurRect { float x, y, w, h, rounding; };
	using NLBlurCallbackFn = void(*)(ImDrawList* dl, const NLBlurRect& rect);
	extern NLBlurCallbackFn nl_blur_fn;

	struct NLModel3DParams
	{
		float x, y, w, h;
		float yaw;
		int chams_mode;          // 0=Off, 1=Flat, 2=Textured, 3=Shaded
		bool xqz;
		float chams_r, chams_g, chams_b;
		bool is_light;
		bool wings_enabled;
		float wings_size;
		float wings_r, wings_g, wings_b;
		float wings_time;
		int head_acc;            // 0..8
		float head_acc_size;
		float head_acc_height;
		float head_acc_r, head_acc_g, head_acc_b;
		int pose;                // 0: Idle, 1: Run, 2: Crouch, 3: T-Pose
		float anim_time;
		bool show_weapon;
		float chams_glow;        // 0.4..2.0 intensity multiplier
		bool weapon_chams;       // Apply active chams material to bonemerged AK-47
		int wings_style;         // 0: Demon Bat, 1: Angel Feathers, 2: Cyber Mecha, 3: Butterfly
	};
	using NLModel3DCallbackFn = void(*)(ImDrawList* dl, const NLModel3DParams& params);
	extern NLModel3DCallbackFn nl_model3d_fn;

	extern ImFont* font_skeet_icons;
	extern ImFont* font_main;
	extern ImFont* font_brand_title;
	extern ImFont* font_esp;
	extern ImFont* font_esp_small;

	void SetupStyle();
	void ApplyTheme(int theme_id);
	void Render();
}