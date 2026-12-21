#pragma once
#include "../core/precompiled.h"
#include "../core/types.h"
#include "../core/memory_utils.h"
#include "../core/logger.h"

extern void LogTrace(const std::string& msg);

// sv_pure 1/2 bypass thật ở phía client engine:
// - Client engine nhận whitelist từ server startup table ("PureServerWhitelist")
//   trong CL_CheckForPureServerWhitelist() -> CL_HandlePureServerWhitelist() -> g_pFileSystem->RegisterFileWhitelist().
// - Trong Source 2013 (nền CS:S v92), phần client gửi CRC file lên server đã bị comment out
//   (client.cpp "Removed the CRC functionality ... only supported pure server mode is trusted source"),
//   nên chỉ cần không đăng ký whitelist vào filesystem là client load được file sửa từ đĩa mà server không biết.
// - Cách làm: tìm chuỗi "PureServerWhitelist" trong engine.dll -> xref (push imm32) -> lùi về đầu hàm
//   CL_CheckForPureServerWhitelist (qua padding 0xCC hoặc prologue) -> patch byte đầu thành 0xC3 (ret)
//   khi bật, restore byte gốc khi tắt.
namespace svpure
{
	inline bool g_attempted = false;
	inline bool g_found = false;
	inline bool g_applied = false;
	inline DWORD g_func = 0;
	inline BYTE* g_target = nullptr;
	inline BYTE g_original = 0;
	inline DWORD g_ref = 0;

#ifdef _WIN32
	inline bool page_readable(DWORD a)
	{
		MEMORY_BASIC_INFORMATION mbi = {};
		if (!VirtualQuery((LPCVOID)a, &mbi, sizeof(mbi))) return false;
		if (mbi.State != MEM_COMMIT) return false;
		if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
		return (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
	}

	inline bool page_executable(DWORD a)
	{
		MEMORY_BASIC_INFORMATION mbi = {};
		if (!VirtualQuery((LPCVOID)a, &mbi, sizeof(mbi))) return false;
		if (mbi.State != MEM_COMMIT) return false;
		if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
		return (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
	}

	inline DWORD find_cstring_in_module(const char* needle, DWORD base, DWORD end)
	{
		if (!needle || !*needle) return 0;
		const size_t nlen = strlen(needle) + 1;
		for (DWORD page = base; page + nlen < end; )
		{
			MEMORY_BASIC_INFORMATION mbi = {};
			if (!VirtualQuery((LPCVOID)page, &mbi, sizeof(mbi)) || mbi.RegionSize == 0) break;
			DWORD region_end = (DWORD)mbi.BaseAddress + (DWORD)mbi.RegionSize;
			if (mbi.State == MEM_COMMIT && page_readable(page))
			{
				DWORD scan_end = (region_end < end) ? region_end : end;
				BYTE* cur = (BYTE*)page;
				while ((DWORD)cur + nlen <= scan_end)
				{
					void* hit = memchr(cur, needle[0], scan_end - (DWORD)cur - nlen + 1);
					if (!hit) break;
					DWORD addr = (DWORD)hit;
					if (memcmp(hit, needle, nlen) == 0) return addr;
					cur = (BYTE*)addr + 1;
				}
			}
			if (region_end <= page) break;
			page = region_end;
		}
		return 0;
	}

	inline DWORD find_xref_in_code(DWORD target, DWORD base, DWORD end, DWORD* out_ref = nullptr)
	{
		for (DWORD page = base; page + 4 < end; )
		{
			MEMORY_BASIC_INFORMATION mbi = {};
			if (!VirtualQuery((LPCVOID)page, &mbi, sizeof(mbi)) || mbi.RegionSize == 0) break;
			DWORD region_end = (DWORD)mbi.BaseAddress + (DWORD)mbi.RegionSize;
			if (mbi.State == MEM_COMMIT && page_executable(page))
			{
				DWORD scan_end = (region_end < end) ? region_end : end;
				for (DWORD p = page; p + 4 <= scan_end; p++)
				{
					if (*(const DWORD*)p != target) continue;
					// Ưu tiên push imm32 (68 xx xx xx xx) hoặc mov reg, imm32 (B8+r)
					BYTE prev = *(const BYTE*)(p - 1);
					if (prev == 0x68 || (prev >= 0xB8 && prev <= 0xBF))
					{
						if (out_ref) *out_ref = p;
						return p;
					}
				}
			}
			if (region_end <= page) break;
			page = region_end;
		}
		// fallback: bất kỳ xref nào trong code
		for (DWORD page = base; page + 4 < end; )
		{
			MEMORY_BASIC_INFORMATION mbi = {};
			if (!VirtualQuery((LPCVOID)page, &mbi, sizeof(mbi)) || mbi.RegionSize == 0) break;
			DWORD region_end = (DWORD)mbi.BaseAddress + (DWORD)mbi.RegionSize;
			if (mbi.State == MEM_COMMIT && page_executable(page))
			{
				DWORD scan_end = (region_end < end) ? region_end : end;
				for (DWORD p = page; p + 4 <= scan_end; p++)
				{
					if (*(const DWORD*)p == target)
					{
						if (out_ref) *out_ref = p;
						return p;
					}
				}
			}
			if (region_end <= page) break;
			page = region_end;
		}
		return 0;
	}

	// Lùi về đầu hàm chứa ref (padding CC/90 hoặc prologue 55 8B EC)
	inline DWORD find_function_start(DWORD ref, DWORD base)
	{
		if (!ref) return 0;
		DWORD lo = (ref > base + 0x1000) ? (ref - 0x1000) : base;
		// 1) Padding CC/90 ngay trước hàm
		for (DWORD a = ref - 1; a > lo; --a)
		{
			if (*(const BYTE*)a == 0xCC)
			{
				DWORD c = a + 1;
				while (c < ref && (*(const BYTE*)c == 0xCC || *(const BYTE*)c == 0x90)) c++;
				if (c < ref && page_executable(c)) return c;
			}
		}
		// 2) Prologue 55 8B EC
		for (DWORD a = ref - 3; a > lo; --a)
		{
			if (*(const BYTE*)a == 0x55 && *(const BYTE*)(a + 1) == 0x8B && *(const BYTE*)(a + 2) == 0xEC)
				return a;
		}
		return 0;
	}

	inline void init()
	{
		if (g_attempted) return;
		g_attempted = true;
		HMODULE hEngine = GetModuleHandleA("engine.dll");
		if (!hEngine) { LogTrace("[-] sv_pure bypass: engine.dll not found"); return; }
		MODULEINFO mi = {};
		if (!GetModuleInformation(GetCurrentProcess(), hEngine, &mi, sizeof(mi)) || !mi.SizeOfImage)
		{
			LogTrace("[-] sv_pure bypass: GetModuleInformation failed");
			return;
		}
		const DWORD base = (DWORD)hEngine;
		const DWORD end = base + mi.SizeOfImage;

		const char* needles[] = { "PureServerWhitelist", "The server is using sv_pure" };
		for (const char* needle : needles)
		{
			DWORD strAddr = find_cstring_in_module(needle, base, end);
			if (!strAddr) continue;
			DWORD ref = 0;
			find_xref_in_code(strAddr, base, end, &ref);
			if (!ref) continue;
			DWORD fn = find_function_start(ref, base);
			if (!fn) continue;
			BYTE first = *(const BYTE*)fn;
			if (first == 0xCC || first == 0x00) continue;
			g_func = fn;
			g_target = (BYTE*)fn;
			g_original = first;
			g_ref = ref;
			g_found = true;
			char buf[192];
			snprintf(buf, sizeof(buf), "[+] sv_pure bypass: found CL pure-whitelist handler @ engine.dll+0x%X (xref \"%s\" @ +0x%X)",
				(unsigned)(fn - base), needle, (unsigned)(ref - base));
			LogTrace(buf);
			console::write_hex("[+] sv_pure bypass target", fn, darkgreen);
			return;
		}
		LogTrace("[-] sv_pure bypass: pure-whitelist handler NOT found (signature mismatch?)");
	}

	inline void apply(bool enable)
	{
		if (!g_attempted) init();
		if (!g_found || !g_target) return;
		if (enable == g_applied) return;

		DWORD oldProtect = 0;
		if (!VirtualProtect(g_target, 1, PAGE_EXECUTE_READWRITE, &oldProtect))
		{
			LogTrace("[-] sv_pure bypass: VirtualProtect failed");
			return;
		}
		if (enable)
		{
			*g_target = 0xC3; // ret: bỏ qua hoàn toàn việc đăng ký whitelist vào filesystem
			g_applied = true;
			char b[96];
			snprintf(b, sizeof(b), "[+] sv_pure bypass ENABLED (patched ret @ engine.dll+0x%X)",
				(unsigned)(g_func - (DWORD)GetModuleHandleA("engine.dll")));
			LogTrace(b);
		}
		else
		{
			*g_target = g_original;
			g_applied = false;
			LogTrace("[*] sv_pure bypass DISABLED (restored)");
		}
		VirtualProtect(g_target, 1, oldProtect, &oldProtect);
		FlushInstructionCache(GetCurrentProcess(), g_target, 1);
	}
#else
	inline void init() {}
	inline void apply(bool) {}
#endif
}
