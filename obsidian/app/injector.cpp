#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <atomic>
#include <mutex>
#include <cstdio>
#include <d3d9.h>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx9.h"
#include "../ui/loader_ui.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

// Set console text colors
namespace Color
{
	enum Code {
		RESET = 7,
		DARK_RED = 4,
		LIGHT_RED = 12,
		CYAN = 11,
		GREEN = 10,
		WHITE = 15,
		GREY = 8,
		YELLOW = 14
	};

	void Set(WORD color)
	{
		HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
		SetConsoleTextAttribute(hConsole, color);
	}
}

void PrintBanner()
{
	Color::Set(Color::LIGHT_RED);
	std::cout << R"(
   ____  ____   _____ _____ _____ _____          _   _ 
  / __ \|  _ \ / ____|_   _|  __ \_   _|   /\   | \ | |
 | |  | | |_) | (___   | | | |  | || |    /  \  |  \| |
 | |  | |  _ < \___ \  | | | |  | || |   / /\ \ | . ` |
 | |__| | |_) |____) |_| |_| |__| || |_ / ____ \| |\  |
  \____/|____/|_____/|_____|_____/_____/_/    \_\_| \_|
)" << "\n";
	Color::Set(Color::DARK_RED);
	std::cout << " ==========================================================================\n";
	Color::Set(Color::WHITE);
	std::cout << "        OBSIDIAN // CS:S CLIENT LOADER & INJECTOR v3.5 (x86)\n";
	Color::Set(Color::DARK_RED);
	std::cout << " ==========================================================================\n\n";
	Color::Set(Color::RESET);
}

BOOL IsUserAdmin()
{
	BOOL isAdmin = FALSE;
	PSID adminGroup = NULL;
	SID_IDENTIFIER_AUTHORITY ntAuthority = SECURITY_NT_AUTHORITY;
	if (AllocateAndInitializeSid(&ntAuthority, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup))
	{
		CheckTokenMembership(NULL, adminGroup, &isAdmin);
		FreeSid(adminGroup);
	}
	return isAdmin;
}

DWORD GetProcessIdByName(const char* processName)
{
	DWORD processId = 0;
	HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (hSnapshot != INVALID_HANDLE_VALUE)
	{
		PROCESSENTRY32 pe32;
		pe32.dwSize = sizeof(PROCESSENTRY32);
		if (Process32First(hSnapshot, &pe32))
		{
			do
			{
				if (_stricmp(pe32.szExeFile, processName) == 0)
				{
					processId = pe32.th32ProcessID;
					break;
				}
			} while (Process32Next(hSnapshot, &pe32));
		}
		CloseHandle(hSnapshot);
	}
	return processId;
}

std::string GetFullDllPath(const char* dllFilename)
{
	char currentDir[MAX_PATH];
	GetModuleFileNameA(NULL, currentDir, MAX_PATH);
	std::string path(currentDir);
	size_t pos = path.find_last_of("\\/");
	if (pos != std::string::npos)
	{
		path = path.substr(0, pos + 1);
	}
	std::string fullPath = path + dllFilename;
	DWORD attr = GetFileAttributesA(fullPath.c_str());
	if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY))
	{
		return fullPath;
	}
	fullPath = path + "..\\output\\" + dllFilename;
	return fullPath;
}

void DrawProgressBar(int percent)
{
	const int barWidth = 40;
	Color::Set(Color::DARK_RED);
	std::cout << " [";
	int pos = barWidth * percent / 100;
	for (int i = 0; i < barWidth; ++i) {
		if (i < pos) {
			Color::Set(Color::LIGHT_RED);
			std::cout << "=";
		}
		else if (i == pos) {
			Color::Set(Color::WHITE);
			std::cout << ">";
		}
		else {
			Color::Set(Color::GREY);
			std::cout << " ";
		}
	}
	Color::Set(Color::DARK_RED);
	std::cout << "] ";
	Color::Set(Color::CYAN);
	std::cout << percent << " %\r";
	std::cout.flush();
}

bool IsModuleLoaded(DWORD pid, const char* moduleName)
{
	HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
	if (hSnap == INVALID_HANDLE_VALUE) return false;
	MODULEENTRY32 me;
	me.dwSize = sizeof(me);
	bool loaded = false;
	if (Module32First(hSnap, &me))
	{
		do {
			if (_stricmp(me.szModule, moduleName) == 0) { loaded = true; break; }
		} while (Module32Next(hSnap, &me));
	}
	CloseHandle(hSnap);
	return loaded;
}

// Kiểm tra kiến trúc target: injector là x86 nên chỉ inject được process x86 (WOW64 trên OS 64-bit)
bool IsTargetCompatibleArchitecture(DWORD pid)
{
	SYSTEM_INFO si = {};
	GetNativeSystemInfo(&si);
	if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_INTEL)
		return true; // OS 32-bit

	HANDLE hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (!hProcess) return true; // để bước OpenProcess báo lỗi chi tiết
	BOOL isWow64 = FALSE;
	BOOL ok = IsWow64Process(hProcess, &isWow64);
	CloseHandle(hProcess);
	if (!ok) return true;
	return isWow64 == TRUE;
}

bool CreateDirectoriesRecursive(const std::string& dir)
{
	if (dir.empty()) return false;
	std::string current;
	for (size_t i = 0; i < dir.size(); i++)
	{
		char c = dir[i];
		current.push_back(c);
		if (c == '\\' || c == '/' || i + 1 == dir.size())
		{
			if (current.size() > 3 && current.back() != ':')
				CreateDirectoryA(current.c_str(), NULL);
		}
	}
	return true;
}

bool InjectDll(DWORD pid, const std::string& dllPath)
{
	if (pid == 0 || dllPath.empty()) return false;

	// Check tồn tại file DLL
	DWORD dllAttr = GetFileAttributesA(dllPath.c_str());
	if (dllAttr == INVALID_FILE_ATTRIBUTES || (dllAttr & FILE_ATTRIBUTE_DIRECTORY))
	{
		Color::Set(Color::LIGHT_RED);
		std::cout << "[-] obsidian.dll khong ton tai: " << dllPath << std::endl;
		return false;
	}

	// Check kiến trúc process target (x86 vs x64)
	if (!IsTargetCompatibleArchitecture(pid))
	{
		Color::Set(Color::LIGHT_RED);
		std::cout << "[-] Process target la x64, injector/DLL la x86. Hay chay hl2.exe (x86)." << std::endl;
		return false;
	}

	// Check double-inject
	if (IsModuleLoaded(pid, "obsidian.dll"))
	{
		Color::Set(Color::YELLOW);
		std::cout << "[!] obsidian.dll da duoc inject vao process nay truoc do (bo qua double-inject)." << std::endl;
		return true;
	}

	Color::Set(Color::CYAN);
	std::cout << "[*] Opening target process handle (PID: " << pid << ")..." << std::endl;
	HANDLE hProcess = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
	if (!hProcess)
	{
		Color::Set(Color::LIGHT_RED);
		std::cout << "[-] Failed to open target process. Error Code: " << GetLastError() << std::endl;
		return false;
	}

	Color::Set(Color::CYAN);
	std::cout << "[*] Allocating virtual memory in target process..." << std::endl;
	void* pAlloc = VirtualAllocEx(hProcess, NULL, dllPath.length() + 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	if (!pAlloc)
	{
		Color::Set(Color::LIGHT_RED);
		std::cout << "[-] VirtualAllocEx failed. Error Code: " << GetLastError() << std::endl;
		CloseHandle(hProcess);
		return false;
	}

	Color::Set(Color::CYAN);
	std::cout << "[*] Writing DLL path payload to allocated memory (" << (void*)pAlloc << ")..." << std::endl;
	if (!WriteProcessMemory(hProcess, pAlloc, dllPath.c_str(), dllPath.length() + 1, NULL))
	{
		Color::Set(Color::LIGHT_RED);
		std::cout << "[-] WriteProcessMemory failed. Error Code: " << GetLastError() << std::endl;
		VirtualFreeEx(hProcess, pAlloc, 0, MEM_RELEASE);
		CloseHandle(hProcess);
		return false;
	}

	void* pLoadLibrary = (void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryA");
	if (!pLoadLibrary)
	{
		Color::Set(Color::LIGHT_RED);
		std::cout << "[-] Failed to resolve LoadLibraryA address." << std::endl;
		VirtualFreeEx(hProcess, pAlloc, 0, MEM_RELEASE);
		CloseHandle(hProcess);
		return false;
	}

	Color::Set(Color::CYAN);
	std::cout << "[*] Creating remote thread to execute DllMain..." << std::endl;
	HANDLE hThread = CreateRemoteThread(hProcess, NULL, 0, (LPTHREAD_START_ROUTINE)pLoadLibrary, pAlloc, 0, NULL);
	if (!hThread)
	{
		Color::Set(Color::LIGHT_RED);
		std::cout << "[-] CreateRemoteThread failed. Error Code: " << GetLastError() << std::endl;
		VirtualFreeEx(hProcess, pAlloc, 0, MEM_RELEASE);
		CloseHandle(hProcess);
		return false;
	}

	for (int i = 0; i <= 100; i += 5)
	{
		DrawProgressBar(i);
		std::this_thread::sleep_for(std::chrono::milliseconds(25));
	}
	std::cout << std::endl;

	DWORD waitRes = WaitForSingleObject(hThread, 5000);
	DWORD exitCode = 0;
	BOOL gotCode = GetExitCodeThread(hThread, &exitCode);
	CloseHandle(hThread);
	// Chỉ giải phóng bộ nhớ khi thread đã kết thúc; nếu timeout, kernel vẫn đang đọc chuỗi DLL -> không free (tránh crash game)
	if (waitRes == WAIT_OBJECT_0)
		VirtualFreeEx(hProcess, pAlloc, 0, MEM_RELEASE);
	CloseHandle(hProcess);
	return (waitRes == WAIT_OBJECT_0 && gotCode && exitCode != 0);
}

void CopyDirectoryRecursive(const std::string& sourceDir, const std::string& destDir)
{
	std::string searchPath = sourceDir + "\\*";
	WIN32_FIND_DATAA fd;
	HANDLE hFind = FindFirstFileA(searchPath.c_str(), &fd);
	if (hFind == INVALID_HANDLE_VALUE) return;

	CreateDirectoriesRecursive(destDir);

	do {
		if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;

		std::string srcFile = sourceDir + "\\" + fd.cFileName;
		std::string dstFile = destDir + "\\" + fd.cFileName;

		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			CopyDirectoryRecursive(srcFile, dstFile);
		}
		else
		{
			CopyFileA(srcFile.c_str(), dstFile.c_str(), FALSE);
		}
	} while (FindNextFileA(hFind, &fd));
	FindClose(hFind);
}

std::string GetProcessDirectory(DWORD pid)
{
	char processPath[MAX_PATH] = { 0 };
	HANDLE hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (hProcess)
	{
		DWORD size = MAX_PATH;
		QueryFullProcessImageNameA(hProcess, 0, processPath, &size);
		CloseHandle(hProcess);
	}
	std::string path(processPath);
	size_t pos = path.find_last_of("\\/");
	if (pos != std::string::npos) path = path.substr(0, pos);
	return path;
}

void AutoSyncCustomSkins(DWORD pid)
{
	std::string gameDir = GetProcessDirectory(pid);
	if (gameDir.empty()) return;

	std::string cstrikeDir = gameDir + "\\cstrike";
	DWORD attr = GetFileAttributesA(cstrikeDir.c_str());
	if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) return;

	char injectorPath[MAX_PATH];
	GetModuleFileNameA(NULL, injectorPath, MAX_PATH);
	std::string injDir(injectorPath);
	size_t pos = injDir.find_last_of("\\/");
	if (pos != std::string::npos) injDir = injDir.substr(0, pos);

	std::vector<std::string> skinFolders = {
		injDir + "\\models",
		injDir + "\\materials",
		injDir + "\\skins",
		injDir + "\\custom",
		injDir + "\\scripts\\models"
	};

	bool copiedAny = false;
	for (const auto& folder : skinFolders)
	{
		DWORD fattr = GetFileAttributesA(folder.c_str());
		if (fattr == INVALID_FILE_ATTRIBUTES || !(fattr & FILE_ATTRIBUTE_DIRECTORY))
			continue;

		// scripts\models, skins, custom chứa skin pack subdirs (<pack>\models + <pack>\materials)
		if (folder.find("\\scripts\\models") != std::string::npos || folder.find("\\skins") != std::string::npos || folder.find("\\custom") != std::string::npos)
		{
			WIN32_FIND_DATAA fd;
			HANDLE hFind = FindFirstFileA((folder + "\\*").c_str(), &fd);
			if (hFind != INVALID_HANDLE_VALUE)
			{
				do
				{
					if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
					if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
					std::string packDir = folder + "\\" + fd.cFileName;
					std::string pModels = packDir + "\\models";
					std::string pMats = packDir + "\\materials";
					if (GetFileAttributesA(pModels.c_str()) != INVALID_FILE_ATTRIBUTES)
					{
						CopyDirectoryRecursive(pModels, cstrikeDir + "\\models");
						copiedAny = true;
					}
					if (GetFileAttributesA(pMats.c_str()) != INVALID_FILE_ATTRIBUTES)
					{
						CopyDirectoryRecursive(pMats, cstrikeDir + "\\materials");
						copiedAny = true;
					}
				} while (FindNextFileA(hFind, &fd));
				FindClose(hFind);
			}
		}
		else if (folder.find("\\models") != std::string::npos)
		{
			CopyDirectoryRecursive(folder, cstrikeDir + "\\models");
			copiedAny = true;
		}
		else if (folder.find("\\materials") != std::string::npos)
		{
			CopyDirectoryRecursive(folder, cstrikeDir + "\\materials");
			copiedAny = true;
		}
		else
		{
			CopyDirectoryRecursive(folder, cstrikeDir);
			copiedAny = true;
		}
	}

	if (copiedAny)
	{
		Color::Set(Color::GREEN);
		std::cout << "[+] Auto-Detected & Synced Custom 3D Skin Packs -> " << cstrikeDir << "\n\n";
	}
}


// ============================================================================
// GUI Injector (Neverlose v4 loader UI)
// ============================================================================
static LPDIRECT3D9              g_pID3D = nullptr;
static LPDIRECT3DDEVICE9        g_pd3dDevice = nullptr;
static D3DPRESENT_PARAMETERS    g_d3dpp = {};
static bool                     g_done = false;

static std::atomic<int>         g_stage{ ObsidianLoaderUI::STAGE_IDLE };
static std::atomic<float>       g_progress{ 0.0f };
static std::atomic<bool>        g_busy{ false };
static std::atomic<bool>        g_cancel{ false };
static std::atomic<bool>        g_injected_ok{ false };
static std::mutex               g_status_mu;
static std::string              g_status;
static bool                     g_status_error = false;
static std::thread              g_worker;

static void SetInjectStatus(const std::string& text, bool is_error = false)
{
	std::lock_guard<std::mutex> lock(g_status_mu);
	g_status = text;
	g_status_error = is_error;
}

static LRESULT WINAPI InjectorWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
		return true;
	switch (msg)
	{
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	default:
		return DefWindowProc(hWnd, msg, wParam, lParam);
	}
}

static bool CreateInjectorDevice(HWND hWnd)
{
	if ((g_pID3D = Direct3DCreate9(D3D_SDK_VERSION)) == NULL)
		return false;
	ZeroMemory(&g_d3dpp, sizeof(g_d3dpp));
	g_d3dpp.Windowed = TRUE;
	g_d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;
	g_d3dpp.BackBufferFormat = D3DFMT_UNKNOWN;
	g_d3dpp.EnableAutoDepthStencil = TRUE;
	g_d3dpp.AutoDepthStencilFormat = D3DFMT_D16;
	g_d3dpp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
	if (g_pID3D->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hWnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &g_d3dpp, &g_pd3dDevice) < 0)
		return false;
	return true;
}

static void CleanupInjectorDevice()
{
	if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
	if (g_pID3D) { g_pID3D->Release(); g_pID3D = nullptr; }
}

static void ResetInjectorDevice()
{
	ImGui_ImplDX9_InvalidateDeviceObjects();
	g_pd3dDevice->Reset(&g_d3dpp);
	ImGui_ImplDX9_CreateDeviceObjects();
}

static std::string GetInjectorExeDir()
{
	char path[MAX_PATH] = { 0 };
	GetModuleFileNameA(NULL, path, MAX_PATH);
	std::string p(path);
	size_t pos = p.find_last_of("\\/");
	return (pos == std::string::npos) ? std::string() : p.substr(0, pos + 1);
}

static void LoadInjectorFonts()
{
	ImGuiIO& io = ImGui::GetIO();
	std::string exeDir = GetInjectorExeDir();
	const char* rels[] = { "scripts\\fonts\\", "..\\scripts\\fonts\\", "..\\..\\scripts\\fonts\\", "assets\\fonts\\" };
	ImFontConfig cfg;
	cfg.OversampleH = 2;
	cfg.OversampleV = 2;
	cfg.PixelSnapH = true;
	bool loaded = false;
	for (const char* rel : rels)
	{
		std::string dir = exeDir + rel;
		std::string file = dir + "Museo500.ttf";
		FILE* f = fopen(file.c_str(), "rb");
		if (!f) continue;
		fclose(f);
		if (io.Fonts->AddFontFromFileTTF(file.c_str(), 14.0f, &cfg))
			loaded = true;
		break;
	}
	if (!loaded)
	{
		for (const char* rel : rels)
		{
			std::string file = std::string(rel) + "Museo500.ttf";
			FILE* f = fopen(file.c_str(), "rb");
			if (!f) continue;
			fclose(f);
			if (io.Fonts->AddFontFromFileTTF(file.c_str(), 14.0f, &cfg))
				loaded = true;
			break;
		}
	}
	if (!loaded)
		io.Fonts->AddFontDefault();
}

static void StartInjectionWorker()
{
	if (g_busy.exchange(true))
		return;
	g_cancel = false;
	g_injected_ok = false;
	g_stage = ObsidianLoaderUI::STAGE_VERIFYING;
	g_progress = 0.05f;
	SetInjectStatus("Checking administrator privileges...", false);

	g_worker = std::thread([]()
	{
		if (!IsUserAdmin())
		{
			g_progress = 1.0f;
			g_stage = ObsidianLoaderUI::STAGE_ERROR;
			SetInjectStatus("Run injector as Administrator!", true);
			g_busy = false;
			return;
		}

		const std::string dllPath = GetFullDllPath("obsidian.dll");
		DWORD attr = GetFileAttributesA(dllPath.c_str());
		if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY))
		{
			g_progress = 1.0f;
			g_stage = ObsidianLoaderUI::STAGE_ERROR;
			SetInjectStatus("obsidian.dll not found next to injector", true);
			g_busy = false;
			return;
		}

		g_progress = 0.15f;
		SetInjectStatus("Waiting for hl2.exe (Counter-Strike: Source)...", false);
		DWORD pid = 0;
		while (!g_cancel && (pid = GetProcessIdByName("hl2.exe")) == 0)
			Sleep(250);
		if (g_cancel)
		{
			g_busy = false;
			return;
		}

		g_stage = ObsidianLoaderUI::STAGE_SYNCING;
		g_progress = 0.4f;
		SetInjectStatus("Found hl2.exe (PID " + std::to_string(pid) + ") - syncing custom skins...", false);
		AutoSyncCustomSkins(pid);

		g_progress = 0.75f;
		SetInjectStatus("Injecting obsidian.dll...", false);
		const bool ok = InjectDll(pid, dllPath);

		g_progress = 1.0f;
		if (ok)
		{
			g_injected_ok = true;
			g_stage = ObsidianLoaderUI::STAGE_READY;
			SetInjectStatus("Injected! Press INSERT in-game to open menu.", false);
		}
		else
		{
			g_stage = ObsidianLoaderUI::STAGE_ERROR;
			SetInjectStatus("Injection failed. Check admin rights / x86 hl2.exe.", true);
		}
		g_busy = false;
	});
}

int main()
{
	// Hide the legacy console window; the Neverlose v4 GUI is the only visible UI now
	if (HWND consoleWnd = GetConsoleWindow())
		ShowWindow(consoleWnd, SW_HIDE);

	HINSTANCE hInstance = GetModuleHandle(NULL);
	WNDCLASSEX wc = {};
	wc.cbSize = sizeof(WNDCLASSEX);
	wc.style = CS_CLASSDC;
	wc.lpfnWndProc = InjectorWndProc;
	wc.hInstance = hInstance;
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);
	wc.hbrBackground = NULL;
	wc.lpszClassName = "ObsidianInjectorUIClass";
	RegisterClassEx(&wc);

	DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	RECT rc = { 0, 0, 500, 340 };
	AdjustWindowRect(&rc, style, FALSE);
	HWND hwnd = CreateWindow(wc.lpszClassName, "OBSIDIAN // CS:S Injector v3.5", style,
		CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, NULL, NULL, hInstance, NULL);
	if (!hwnd)
	{
		UnregisterClass(wc.lpszClassName, hInstance);
		return 1;
	}

	if (!CreateInjectorDevice(hwnd))
	{
		CleanupInjectorDevice();
		DestroyWindow(hwnd);
		UnregisterClass(wc.lpszClassName, hInstance);
		return 1;
	}

	ShowWindow(hwnd, SW_SHOWDEFAULT);
	UpdateWindow(hwnd);

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.IniFilename = nullptr;

	ImGui_ImplWin32_Init(hwnd);
	ImGui_ImplDX9_Init(g_pd3dDevice);
	LoadInjectorFonts();

	ObsidianLoaderUI::simulate_progress = false;
	ObsidianLoaderUI::profile_count = 1;
	ObsidianLoaderUI::profile_names[0] = "Counter-Strike: Source";
	ObsidianLoaderUI::profile_subs[0] = "SteamPipe x86  ·  v92";
	ObsidianLoaderUI::select_label = "TARGET PROCESS";
	ObsidianLoaderUI::auto_toggle_label = "Auto-close";
	ObsidianLoaderUI::opt_auto_open_menu = false; // mặc định giữ injector mở sau khi inject
	ObsidianLoaderUI::show_loader = true;
	ObsidianLoaderUI::current_stage = ObsidianLoaderUI::STAGE_IDLE;
	ObsidianLoaderUI::progress = 0.0f;
	ObsidianLoaderUI::on_launch = []() { StartInjectionWorker(); };

	auto ready_at = std::chrono::steady_clock::now();
	bool ready_timer_started = false;

	while (!g_done)
	{
		MSG msg;
		while (PeekMessage(&msg, NULL, 0U, 0U, PM_REMOVE))
		{
			TranslateMessage(&msg);
			DispatchMessage(&msg);
			if (msg.message == WM_QUIT)
				g_done = true;
		}
		if (g_done)
			break;

		// Sync worker state -> UI state
		ObsidianLoaderUI::current_stage = g_stage.load();
		ObsidianLoaderUI::progress = g_progress.load();
		{
			std::lock_guard<std::mutex> lock(g_status_mu);
			ObsidianLoaderUI::status_text = g_status;
			ObsidianLoaderUI::status_is_error = g_status_error;
		}
		if (!ObsidianLoaderUI::show_loader)
			g_done = true;

		// Optional auto-close after successful injection
		if (g_stage.load() == ObsidianLoaderUI::STAGE_READY && ObsidianLoaderUI::opt_auto_open_menu)
		{
			if (!ready_timer_started)
			{
				ready_timer_started = true;
				ready_at = std::chrono::steady_clock::now();
			}
			else if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - ready_at).count() > 1600)
			{
				g_done = true;
			}
		}

		HRESULT coop = g_pd3dDevice->TestCooperativeLevel();
		if (coop == D3DERR_DEVICELOST)
		{
			Sleep(10);
			continue;
		}
		if (coop == D3DERR_DEVICENOTRESET)
		{
			ResetInjectorDevice();
			continue;
		}

		ImGui_ImplDX9_NewFrame();
		ImGui_ImplWin32_NewFrame();
		ImGui::NewFrame();

		// Calm moody backdrop matching the Neverlose v4 preview
		ImDrawList* bg = ImGui::GetBackgroundDrawList();
		ImVec2 ds = io.DisplaySize;
		bg->AddRectFilledMultiColor(ImVec2(0, 0), ds,
			IM_COL32(16, 21, 32, 255), IM_COL32(23, 28, 41, 255),
			IM_COL32(14, 17, 24, 255), IM_COL32(18, 22, 34, 255));
		bg->AddCircleFilled(ImVec2(ds.x * 0.24f, ds.y * 0.86f), ds.x * 0.26f, IM_COL32(62, 102, 175, 42), 48);
		bg->AddCircleFilled(ImVec2(ds.x * 0.78f, ds.y * 0.72f), ds.x * 0.28f, IM_COL32(170, 138, 96, 26), 48);

		ObsidianLoaderUI::RenderLoader();
		ImGui::Render();

		g_pd3dDevice->SetRenderState(D3DRS_ZENABLE, FALSE);
		g_pd3dDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		g_pd3dDevice->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
		g_pd3dDevice->Clear(0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, D3DCOLOR_RGBA(14, 17, 24, 255), 1.0f, 0);
		if (g_pd3dDevice->BeginScene() >= 0)
		{
			ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
			g_pd3dDevice->EndScene();
		}
		g_pd3dDevice->Present(NULL, NULL, NULL, NULL);
	}

	g_cancel = true;
	if (g_worker.joinable())
		g_worker.join();

	ImGui_ImplDX9_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
	CleanupInjectorDevice();
	DestroyWindow(hwnd);
	UnregisterClass(wc.lpszClassName, hInstance);
	return 0;
}
