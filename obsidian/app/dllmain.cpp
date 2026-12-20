#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include <windows.h>
#include <dbghelp.h>
#include "../core/precompiled.h"
#include "../core/types.h"
#include "../core/state.h"
#include "../core/logger.h"
#include "../hooks/hooks.h"
#include "../sdk/game_core.h"
#include "../core/offsets.h"
#include "../models/model_manager.h"
#include "../hooks/events.h"
#include "../core/config_manager.h"
#pragma comment(lib, "dbghelp.lib")

static std::ofstream g_DebugLog;
static std::mutex g_LogMutex;
static HANDLE g_InitStopEvent = nullptr;
static HANDLE g_InitThread = nullptr;
static std::atomic<bool> g_InitFinished{ false };
static std::atomic<DWORD> g_InitThreadId{ 0 };
struct InitFinishGuard { ~InitFinishGuard() { g_InitFinished.store(true); } };
static const int kMaxLoadedFonts = 32;
static std::string g_LoadedFonts[kMaxLoadedFonts];
static int g_LoadedFontCount = 0;

void LogTrace(const std::string& msg)
{
	std::lock_guard<std::mutex> lk(g_LogMutex);
	printf("%s\n", msg.c_str());
	if (!g_DebugLog.is_open())
	{
		g_DebugLog.open("obsidian_debug.txt", std::ios::app);
	}
	if (g_DebugLog.is_open())
	{
		g_DebugLog << msg << std::endl;
		g_DebugLog.flush(); // BẮT BUỘC: Unbuffered write to guarantee log line saved on crash
	}
}

static bool InitShouldStop()
{
	return g_InitStopEvent && WaitForSingleObject(g_InitStopEvent, 0) == WAIT_OBJECT_0;
}

static void SleepInterruptible(DWORD ms)
{
	if (!g_InitStopEvent) { Sleep(ms); return; }
	WaitForSingleObject(g_InitStopEvent, ms);
}

static void CloseDebugConsole()
{
	// try_lock: tránh deadlock nếu DllMain detach chạy khi thread khác đang giữ log mutex
	{
		std::unique_lock<std::mutex> lk(g_LogMutex, std::try_to_lock);
		if (lk.owns_lock() && g_DebugLog.is_open()) g_DebugLog.close();
	} // destructor tự unlock nếu owns_lock (không gọi unlock() vô điều kiện -> tránh std::terminate)
	// Reopen stdio về NUL (không fclose trực tiếp để stream không bị treo/dangling)
	FILE* f = nullptr;
	freopen_s(&f, "NUL", "r", stdin);
	freopen_s(&f, "NUL", "w", stdout);
	freopen_s(&f, "NUL", "w", stderr);
	FreeConsole();
}

static void CreateDirectoryRecursive(const std::string& path)
{
	size_t pos = 0;
	while ((pos = path.find_first_of("\\/", pos + 1)) != std::string::npos)
	{
		std::string sub = path.substr(0, pos);
		CreateDirectoryA(sub.c_str(), NULL);
	}
	CreateDirectoryA(path.c_str(), NULL);
}

static void CopyDirRecursive(const std::string& sourceDir, const std::string& targetDir)
{
	CreateDirectoryRecursive(targetDir);
	std::string searchPath = sourceDir + "\\*.*";
	WIN32_FIND_DATAA fd;
	HANDLE hFind = FindFirstFileA(searchPath.c_str(), &fd);
	if (hFind == INVALID_HANDLE_VALUE) return;

	do
	{
		if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0)
			continue;

		std::string src = sourceDir + "\\" + fd.cFileName;
		std::string dst = targetDir + "\\" + fd.cFileName;

		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			CopyDirRecursive(src, dst);
		}
		else
		{
			CopyFileA(src.c_str(), dst.c_str(), FALSE);
		}
	} while (FindNextFileA(hFind, &fd));

	FindClose(hFind);
}

static PVOID g_VehHandle = nullptr;

static void AutoInstallCustomModels()
{
	char dllPath[MAX_PATH] = { 0 };
	std::string cheatDir = "";
	if (GetModuleFileNameA((HMODULE)global::dll, dllPath, MAX_PATH))
	{
		std::string p(dllPath);
		size_t pos = p.find_last_of("\\/");
		if (pos != std::string::npos)
		{
			cheatDir = p.substr(0, pos + 1);
		}
	}

	const char* model_packs[] = { "cissia_zzz", "akame" };
	for (const char* pack : model_packs)
	{
		std::vector<std::string> model_sources = {
			cheatDir + "scripts\\models\\" + pack,
			cheatDir + "assets\\models\\" + pack,
			cheatDir + "..\\scripts\\models\\" + pack,
			cheatDir + "..\\assets\\models\\" + pack,
			std::string("scripts\\models\\") + pack,
			std::string("assets\\models\\") + pack,
			std::string("..\\scripts\\models\\") + pack,
			std::string("..\\assets\\models\\") + pack
		};

		for (const auto& src : model_sources)
		{
			DWORD attr = GetFileAttributesA(src.c_str());
			if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))
			{
				std::string srcModels = src + "\\models";
				std::string srcMaterials = src + "\\materials";

				if (GetFileAttributesA(srcModels.c_str()) != INVALID_FILE_ATTRIBUTES)
				{
					CopyDirRecursive(srcModels, "cstrike\\models");
					LogTrace("[+] Auto-Installed Custom 3D Models into 'cstrike\\models' from: " + src);
				}

				if (GetFileAttributesA(srcMaterials.c_str()) != INVALID_FILE_ATTRIBUTES)
				{
					CopyDirRecursive(srcMaterials, "cstrike\\materials");
					LogTrace("[+] Auto-Installed Custom Materials into 'cstrike\\materials' from: " + src);
				}
				break;
			}
		}
	}

	std::vector<std::string> font_sources = {
		cheatDir + "scripts\\fonts",
		cheatDir + "assets\\fonts",
		cheatDir + "..\\scripts\\fonts",
		cheatDir + "..\\assets\\fonts",
		"scripts\\fonts",
		"assets\\fonts",
		"..\\scripts\\fonts",
		"..\\assets\\fonts"
	};

	for (const auto& src : font_sources)
	{
		DWORD attr = GetFileAttributesA(src.c_str());
		if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))
		{
			CopyDirRecursive(src, "cstrike\\fonts");
			LogTrace("[+] Auto-Installed HD UI Fonts into 'cstrike\\fonts' from: " + src);
			break;
		}
	}

	// Đăng ký toàn bộ font .ttf với GDI (FR_PRIVATE) để D3DX / ISurface thấy font ngay khi inject
	const char* font_files[] = {
		"cstrike\\fonts\\GothamPro.ttf", "cstrike\\fonts\\GothamPro-Medium.ttf",
		"cstrike\\fonts\\GothamPro-Black.ttf", "cstrike\\fonts\\FontAwesome.ttf",
		"cstrike\\fonts\\Museo500.ttf", "cstrike\\fonts\\Museo900.ttf", "cstrike\\fonts\\AstriumTabs.ttf",
		"scripts\\fonts\\GothamPro.ttf", "scripts\\fonts\\GothamPro-Medium.ttf",
		"scripts\\fonts\\GothamPro-Black.ttf", "scripts\\fonts\\FontAwesome.ttf",
		"scripts\\fonts\\Museo500.ttf", "scripts\\fonts\\Museo900.ttf", "scripts\\fonts\\AstriumTabs.ttf"
	};
	for (const char* ff : font_files)
	{
		if (GetFileAttributesA(ff) != INVALID_FILE_ATTRIBUTES && AddFontResourceExA(ff, FR_PRIVATE, 0))
		{
			if (g_LoadedFontCount < kMaxLoadedFonts)
				g_LoadedFonts[g_LoadedFontCount++] = ff;
		}
	}
}

// 2. DLL Core: Vectored Exception Handler (VEH) & Minidump Generator
// Ghi dump đồng bộ trực tiếp trong VEH — không CreateThread / ofstream / heap allocation
// (tránh UAF, closed-handle race và deadlock Loader/Heap lock khi crash).
static volatile LONG g_Dumping = 0;

LONG WINAPI SafeCrashHandler(PEXCEPTION_POINTERS pExceptionInfo)
{
	if (!pExceptionInfo || !pExceptionInfo->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
	DWORD code = pExceptionInfo->ExceptionRecord->ExceptionCode;

	// Chỉ dump các exception chí mạng; bỏ qua first-chance C++ / RPC / debug / guard-page
	// Không dump khi stack overflow (stack đã cạn, gọi MiniDumpWriteDump sẽ chết theo)
	if (code != EXCEPTION_ACCESS_VIOLATION &&
		code != EXCEPTION_ILLEGAL_INSTRUCTION &&
		code != EXCEPTION_INT_DIVIDE_BY_ZERO)
		return EXCEPTION_CONTINUE_SEARCH;

	// Bỏ qua AV phát sinh bên trong ntdll/kernelbase (IsBadReadPtr/IsBadWritePtr dùng SEH nội bộ).
	// Nếu không, VEH (chạy trước frame SEH) sẽ tưởng đây là crash thật và freeze game để dump.
	PVOID addr = pExceptionInfo->ExceptionRecord->ExceptionAddress;
	if (code == EXCEPTION_ACCESS_VIOLATION && addr)
	{
		MEMORY_BASIC_INFORMATION mbi = {};
		if (VirtualQuery(addr, &mbi, sizeof(mbi)) && mbi.AllocationBase)
		{
			HMODULE mods[3] = { GetModuleHandleA("ntdll.dll"), GetModuleHandleA("kernelbase.dll"), GetModuleHandleA("kernel32.dll") };
			for (int i = 0; i < 3; i++)
			{
				if (mods[i] && mbi.AllocationBase == (PVOID)mods[i])
					return EXCEPTION_CONTINUE_SEARCH; // AV từ probe của IsBadReadPtr/IsBadWritePtr -> để SEH xử lý
			}
		}
	}

	// Chống tái nhập (exception trong lúc đang dump)
	if (InterlockedCompareExchange(&g_Dumping, 1, 0) != 0)
		return EXCEPTION_CONTINUE_SEARCH;

	HANDLE hDumpFile = CreateFileA("crash_dump.dmp", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (hDumpFile != INVALID_HANDLE_VALUE)
	{
		MINIDUMP_EXCEPTION_INFORMATION mei = {};
		mei.ThreadId = GetCurrentThreadId();
		mei.ExceptionPointers = pExceptionInfo;
		mei.ClientPointers = FALSE;

		MiniDumpWriteDump(
			GetCurrentProcess(),
			GetCurrentProcessId(),
			hDumpFile,
			(MINIDUMP_TYPE)(MiniDumpNormal | MiniDumpWithIndirectlyReferencedMemory),
			&mei,
			NULL,
			NULL
		);
		CloseHandle(hDumpFile);
	}
	InterlockedExchange(&g_Dumping, 0); // cho phép dump các crash sau (không khóa vĩnh viễn)
	return EXCEPTION_CONTINUE_SEARCH;
}

// 4. DLL Lifecycle & Module Synchronization
DWORD WINAPI MainInitThread(LPVOID lpParam)
{
	InitFinishGuard init_guard;
	g_InitThreadId.store(GetCurrentThreadId());
	// 3. Console & File Realtime Logger
	AllocConsole();
	FILE* fp = nullptr;
	freopen_s(&fp, "CONOUT$", "w", stdout);
	freopen_s(&fp, "CONOUT$", "w", stderr);
	freopen_s(&fp, "CONIN$", "r", stdin);
	SetConsoleTitleA("[DEBUG CONSOLE] Obsidian Diagnostic Trace");

	LogTrace("=============================================================");
	LogTrace("   OBSIDIAN CS:S DEEP DIAGNOSTIC TRACE INITIALIZED        ");
	LogTrace("=============================================================");

	// Polling loop for game module availability (Timeout 30s)
	const char* requiredModules[] = {
		"client.dll",
		"engine.dll",
		"vguimatsurface.dll",
		"shaderapidx9.dll",
		"tier0.dll"
	};

	LogTrace("[+] Waiting for game modules to settle...");
	DWORD startTime = GetTickCount();
	bool allModulesLoaded = false;

	while (GetTickCount() - startTime < 30000)
	{
		bool missingModule = false;
		for (const char* mod : requiredModules)
		{
			if (!GetModuleHandleA(mod))
			{
				missingModule = true;
				break;
			}
		}

		if (!missingModule)
		{
			allModulesLoaded = true;
			break;
		}

		SleepInterruptible(200);
		if (InitShouldStop()) return 0;
	}

	if (!allModulesLoaded)
	{
		LogTrace("[-] ERROR: Timed out waiting for game modules to load (30s). Cancelling injection.");
		CloseDebugConsole();
		FreeLibraryAndExitThread(global::dll, 0);
		return 0;
	}

	LogTrace("[+] All required game modules present. Waiting 1000ms for VTables to settle...");
	SleepInterruptible(1000);
	if (InitShouldStop()) return 0;

	// Tìm đúng cửa sổ Valve001 của PID hiện tại (không bám cửa sổ game khác), có timeout
	{
		DWORD winWaitStart = GetTickCount();
		HWND found = NULL;
		while (GetTickCount() - winWaitStart < 30000)
		{
			HWND h = FindWindowA("Valve001", NULL);
			while (h)
			{
				DWORD wpid = 0;
				GetWindowThreadProcessId(h, &wpid);
				if (wpid == GetCurrentProcessId()) { found = h; break; }
				h = FindWindowExA(NULL, h, "Valve001", NULL);
			}
			if (found) break;
			SleepInterruptible(200);
			if (InitShouldStop()) return 0;
		}
		global::window = found;
		if (!global::window)
		{
			LogTrace("[-] ERROR: Timed out waiting for game window (Valve001) of current process (30s).");
			CloseDebugConsole();
			FreeLibraryAndExitThread(global::dll, 0);
			return 0;
		}
	}

	LogTrace("[+] Found game window (Valve001): 0x" + std::to_string((DWORD_PTR)global::window.load()));

	try {
		LogTrace("[1/5] Capturing Source Engine Interfaces...");
		game::find();
		LogTrace("[+] Interfaces captured successfully!");

		LogTrace("[2/5] Scanning Netvar Offsets & Signatures...");
		offsets::find_them();
		LogTrace("[+] Netvar offsets scanned successfully!");

		LogTrace("[3/5] Initializing Models & Materials...");
		AutoInstallCustomModels();
		models::on_inject();
		LogTrace("[+] Models initialized!");

		LogTrace("[4/5] Initializing Cheat Configurations...");
		configs::on_inject();
		LogTrace("[+] Configs initialized!");

		LogTrace("[5/5] Hooking VMT Game Functions...");
		hooks::do_them();
		LogTrace("[+] ALL HOOKS INSTALLED SUCCESSFULLY!");
	}
	catch (const std::exception& e) {
		LogTrace(std::string("[!] C++ Exception during initialization: ") + e.what());
	}
	catch (...) {
		LogTrace("[!] Unknown exception caught during initialization!");
	}

	legit::backtrack::clear_all();
	LogTrace("\n=============================================================");
	LogTrace("   OBSIDIAN CS:S LOADED SAFELY WITH FULL CRASH PROTECTION  ");
	LogTrace("   PRESS [INSERT] IN-GAME TO TOGGLE THE IMGUI MENU            ");
	LogTrace("=============================================================\n");

	global::unhook = false;
	return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	if (ul_reason_for_call == DLL_PROCESS_ATTACH)
	{
		DisableThreadLibraryCalls(hModule);
		global::dll = hModule;

		// 2. Register Vectored Exception Handler (first = 0: gọi SAU các VEH khác, hạn chế dump giả)
		g_VehHandle = AddVectoredExceptionHandler(0, SafeCrashHandler);

		// 4. Spawn background thread safely detached from DllMain Loader Lock
		g_InitStopEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
		g_InitThread = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)MainInitThread, NULL, 0, NULL);

		return TRUE;
	}
	else if (ul_reason_for_call == DLL_PROCESS_DETACH)
	{
		if (g_VehHandle)
		{
			RemoveVectoredExceptionHandler(g_VehHandle);
			g_VehHandle = nullptr;
		}
		// KHÔNG WaitForSingleObject trong DllMain (Loader Lock):
		// - nếu detach do chính MainInitThread gọi FreeLibraryAndExitThread -> self-wait 3s
		// - nếu detach do thread khác -> MainInitThread không thể thoát khi bị Loader Lock chặn
		// Chỉ signal stop event; thread tự thoát ở điểm dừng kế tiếp (SleepInterruptible).
		if (g_InitStopEvent) SetEvent(g_InitStopEvent);
		// Nếu init thread đã kết thúc (hoặc detach do chính nó gọi) -> dọn font/handle an toàn
		if (g_InitFinished.load() || g_InitThreadId.load() == GetCurrentThreadId())
		{
			for (int i = 0; i < g_LoadedFontCount; i++)
				RemoveFontResourceExA(g_LoadedFonts[i].c_str(), FR_PRIVATE, 0);
			g_LoadedFontCount = 0;
			if (g_InitThread) { CloseHandle(g_InitThread); g_InitThread = nullptr; }
			if (g_InitStopEvent) { CloseHandle(g_InitStopEvent); g_InitStopEvent = nullptr; }
		}
		CloseDebugConsole(); // đóng console + log sạch (try_lock, không chờ thread)
		return TRUE;
	}
	return TRUE;
}