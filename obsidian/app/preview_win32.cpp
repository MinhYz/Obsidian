#include <windows.h>
#include <cstdio>
#include <string>
#include <tchar.h>
#include <d3d9.h>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx9.h"
#include "../ui/menu.h"
#include "../core/config_manager.h"
#include "../ui/font_data.h"
// Direct3D Data Globals
static LPDIRECT3D9              g_pD3D = nullptr;
static LPDIRECT3DDEVICE9        g_pd3dDevice = nullptr;
static D3DPRESENT_PARAMETERS    g_d3dpp = {};

// Forward declarations
bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void ResetDevice();
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// External ImGui Win32 handler declaration
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
	// Create application window class
	WNDCLASSEX wc = {
		sizeof(WNDCLASSEX),
		CS_CLASSDC,
		WndProc,
		0L,
		0L,
		GetModuleHandle(NULL),
		NULL,
		NULL,
		NULL,
		NULL,
		_T("ObsidianUIClass"),
		NULL
	};
	RegisterClassEx(&wc);

	// Create application window
	HWND hwnd = CreateWindow(
		wc.lpszClassName,
		_T("obsidian_css - ImGui Overlay & UI Preview"),
		WS_OVERLAPPEDWINDOW,
		100, 100, 1280, 800,
		NULL, NULL, wc.hInstance, NULL
	);

	if (!hwnd)
	{
		UnregisterClass(wc.lpszClassName, wc.hInstance);
		return 1;
	}

	// Initialize Direct3D
	if (!CreateDeviceD3D(hwnd))
	{
		CleanupDeviceD3D();
		DestroyWindow(hwnd);
		UnregisterClass(wc.lpszClassName, wc.hInstance);
		return 1;
	}

	// Show window
	ShowWindow(hwnd, SW_SHOWDEFAULT);
	UpdateWindow(hwnd);

	// Initialize Config System & Settings Bindings
	configs::on_inject();

	// Setup Dear ImGui context
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO(); (void)io;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.IniFilename = nullptr;

	// Setup ImGui Win32 & DX9 backends
	ImGui_ImplWin32_Init(hwnd);
	ImGui_ImplDX9_Init(g_pd3dDevice);

	// Load the exact same font families/sizes as preview_mac.cpp
	{
		auto load_font = [&](const char* rel_path, float size_px, const ImFontConfig* cfg, const ImWchar* ranges = nullptr) -> ImFont*
		{
			const char* dirs[] = { "scripts/fonts/", "../scripts/fonts/", "assets/fonts/", "../assets/fonts/" };
			for (const char* d : dirs)
			{
				std::string path = std::string(d) + rel_path;
				if (FILE* f = fopen(path.c_str(), "rb"))
				{
					fclose(f);
					return io.Fonts->AddFontFromFileTTF(path.c_str(), size_px, cfg, ranges);
				}
			}
			return nullptr;
		};

		ImFontConfig font_cfg;
		font_cfg.OversampleH = 2;
		font_cfg.OversampleV = 2;
		font_cfg.PixelSnapH = true;
		Menu::font_main = load_font("Museo500.ttf", 14.0f, &font_cfg);
		if (!Menu::font_main) Menu::font_main = load_font("GothamPro.ttf", 14.0f, &font_cfg);
		if (!Menu::font_main) Menu::font_main = io.Fonts->AddFontDefault();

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
			skeet_cfg.FontDataOwnedByAtlas = false; // dữ liệu static .rdata: ImGui không được free
			Menu::font_skeet_icons = io.Fonts->AddFontFromMemoryTTF((void*)assets_fonts_AstriumTabs_ttf, sizeof(assets_fonts_AstriumTabs_ttf), 22.0f, &skeet_cfg, skeet_ranges);
		}
	}
	Menu::current_layout = Menu::LAYOUT_NEVERLOSE_V4;
	Menu::current_theme = Menu::THEME_NEVERLOSE_V4;
	Menu::nl_surface_mode = 0;
	Menu::menu_toggle_vk = sets ? sets->menu.menu_key : VK_INSERT;
	Menu::show_menu = true;
	if (sets) sets->menu.opened = true;

	// Setup custom dark style
	Menu::SetupStyle();

	// Main Application Loop
	bool done = false;
	while (!done)
	{
		MSG msg;
		while (PeekMessage(&msg, NULL, 0U, 0U, PM_REMOVE))
		{
			TranslateMessage(&msg);
			DispatchMessage(&msg);
			if (msg.message == WM_QUIT)
				done = true;
		}
		if (done)
			break;

		// Handle key toggles — chỉ đọc phím khi cửa sổ đang focus
		bool focused = (GetForegroundWindow() == hwnd);
		static bool insert_was_down = false;
		bool insert_is_down = focused && ((GetAsyncKeyState(Menu::menu_toggle_vk) & 0x8000) != 0 || (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0);
		if (insert_is_down && !insert_was_down)
		{
			Menu::show_menu = !Menu::show_menu;
			if (sets) sets->menu.opened = Menu::show_menu;
		}
		insert_was_down = insert_is_down;

		// Handle ESC to exit if menu is hidden or pressed explicitly
		static bool esc_was_down = false;
		bool esc_is_down = focused && (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
		if (esc_is_down && !esc_was_down && !Menu::show_menu)
		{
			done = true;
		}
		esc_was_down = esc_is_down;

		// Handle D3D device loss / reset
		HRESULT coop = g_pd3dDevice->TestCooperativeLevel();
		if (coop == D3DERR_DEVICELOST)
		{
			Sleep(10);
			continue;
		}
		if (coop == D3DERR_DEVICENOTRESET)
		{
			ResetDevice();
			continue;
		}

		// Start ImGui frame
		ImGui_ImplDX9_NewFrame();
		ImGui_ImplWin32_NewFrame();
		ImGui::NewFrame();

		// Render Menu UI (và Keybinds HUD kể cả khi menu đóng)
		Menu::Render();
		if (!Menu::show_menu) Menu::RenderKeybindsHud();

		// End Frame & Render DirectX 9 Scene
		ImGui::EndFrame();
		g_pd3dDevice->SetRenderState(D3DRS_ZENABLE, FALSE);
		g_pd3dDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		g_pd3dDevice->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
		
		D3DCOLOR clear_col = D3DCOLOR_RGBA(18, 18, 22, 255);
		g_pd3dDevice->Clear(0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, clear_col, 1.0f, 0);

		if (g_pd3dDevice->BeginScene() >= 0)
		{
			ImGui::Render();
			ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
			g_pd3dDevice->EndScene();
		}
		
		HRESULT result = g_pd3dDevice->Present(NULL, NULL, NULL, NULL);
		if (result == D3DERR_DEVICELOST || result == D3DERR_DEVICENOTRESET)
		{
			HRESULT coop2 = g_pd3dDevice->TestCooperativeLevel();
			if (coop2 == D3DERR_DEVICENOTRESET)
				ResetDevice();
		}
	}

	// Cleanup ImGui & D3D
	ImGui_ImplDX9_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();

	CleanupDeviceD3D();
	DestroyWindow(hwnd);
	UnregisterClass(wc.lpszClassName, wc.hInstance);

	return 0;
}

bool CreateDeviceD3D(HWND hWnd)
{
	if ((g_pD3D = Direct3DCreate9(D3D_SDK_VERSION)) == NULL)
		return false;

	ZeroMemory(&g_d3dpp, sizeof(g_d3dpp));
	g_d3dpp.Windowed = TRUE;
	g_d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;
	g_d3dpp.BackBufferFormat = D3DFMT_UNKNOWN;
	g_d3dpp.EnableAutoDepthStencil = TRUE;
	g_d3dpp.AutoDepthStencilFormat = D3DFMT_D16;
	g_d3dpp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;

	if (g_pD3D->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hWnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &g_d3dpp, &g_pd3dDevice) < 0)
		return false;

	return true;
}

void CleanupDeviceD3D()
{
	if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
	if (g_pD3D) { g_pD3D->Release(); g_pD3D = nullptr; }
}

void ResetDevice()
{
	ImGui_ImplDX9_InvalidateDeviceObjects();
	HRESULT hr = g_pd3dDevice->Reset(&g_d3dpp);
	if (SUCCEEDED(hr))
		ImGui_ImplDX9_CreateDeviceObjects();
}

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
		return true;

	switch (msg)
	{
	case WM_SIZE:
		if (g_pd3dDevice != NULL && wParam != SIZE_MINIMIZED)
		{
			int nw = LOWORD(lParam), nh = HIWORD(lParam);
			if (nw <= 0 || nh <= 0) return 0; // bỏ qua minimize / kích thước 0
			g_d3dpp.BackBufferWidth = nw;
			g_d3dpp.BackBufferHeight = nh;
			ResetDevice();
		}
		return 0;
	case WM_SYSCOMMAND:
		if ((wParam & 0xfff0) == SC_KEYMENU)
			return 0;
		break;
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProc(hWnd, msg, wParam, lParam);
}
