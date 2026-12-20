#pragma once
#include "precompiled.h"
#include "types.h"
#define INRANGE(x,a,b)    (x >= a && x <= b)
#define getBits( x )    (INRANGE((x&(~0x20)),'A','F') ? ((x&(~0x20)) - 'A' + 0xa) : (INRANGE(x,'0','9') ? x - '0' : 0))
#define getByte( x )    (getBits(x[0]) << 4 | getBits(x[1]))

namespace memory
{
#ifdef _WIN32
	inline dword pattern(std::string moduleName, std::string pattern)
	{
		if (pattern.empty()) return 0;
		struct pat_token { BYTE byte; BYTE mask; };
		pat_token tokens[512];
		int ntok = 0;
		for (size_t i = 0; i < pattern.size() && ntok < 512; )
		{
			char c = pattern[i];
			if (c == ' ' || c == '\t') { i++; continue; }
			if (c == '?')
			{
				tokens[ntok].byte = 0; tokens[ntok].mask = 0; ntok++;
				i++;
				if (i < pattern.size() && pattern[i] == '?') i++;
				continue;
			}
			if (i + 1 >= pattern.size()) break;
			tokens[ntok].byte = (BYTE)((getBits(pattern[i]) << 4) | getBits(pattern[i + 1]));
			tokens[ntok].mask = 0xFF; ntok++;
			i += 2;
		}
		if (ntok == 0) return 0;
		HMODULE hModule = GetModuleHandleA(moduleName.c_str());
		if (!hModule) return 0;
		DWORD rangeStart = (DWORD)hModule;
		MODULEINFO miModInfo = {};
		if (!GetModuleInformation(GetCurrentProcess(), hModule, &miModInfo, sizeof(MODULEINFO)) || miModInfo.SizeOfImage == 0)
			return 0;
		DWORD rangeEnd = rangeStart + miModInfo.SizeOfImage;
		for (DWORD pCur = rangeStart; pCur + (DWORD)ntok <= rangeEnd; pCur++)
		{
			bool match = true;
			for (int k = 0; k < ntok; k++)
			{
				if (tokens[k].mask && *(const BYTE*)(pCur + k) != tokens[k].byte) { match = false; break; }
			}
			if (match) return pCur;
		}
		return 0;
	}

	template< typename T >
	T* pinterface(std::string strModule, std::string strInterface)
	{
		typedef T* (*CreateInterfaceFn)(const char* szName, int iReturn);
		HMODULE hModule = GetModuleHandleA(strModule.c_str());
		if (!hModule) return nullptr;
		CreateInterfaceFn CreateInterface = (CreateInterfaceFn)GetProcAddress(hModule, "CreateInterface");
		return CreateInterface ? CreateInterface(strInterface.c_str(), 0) : nullptr;
	}
#else
	inline dword pattern(std::string moduleName, std::string pattern) { return 0; }
	template< typename T >
	T* pinterface(std::string strModule, std::string strInterface) { return nullptr; }
#endif

	class vthook
	{
	public:
		vthook()
		{
			class_base = nullptr;
			newvt = nullptr;
			oldvt = nullptr;
			vtsize = 0;
		}

		vthook(DWORD** ppdwClassBase)
		{
			class_base = nullptr;
			newvt = nullptr;
			oldvt = nullptr;
			vtsize = 0;
			initialize(ppdwClassBase);
		}

		~vthook()
		{
			unhook();
			if (newvt)
			{
				delete[] newvt;
				newvt = nullptr;
			}
		}

		vthook(const vthook&) = delete;
		vthook& operator=(const vthook&) = delete;

		// Bỏ hook mà không ghi lại vtable vào object (dùng khi object đã bị destroy)
		void abandon()
		{
			class_base = nullptr;
			oldvt = nullptr;
			vtsize = 0;
		}

		bool initialize(DWORD** pp_class_base)
		{
			if (!pp_class_base || !*pp_class_base) return false;
			if (newvt)
			{
				unhook(); // restore old vtable before freeing newvt so *pp_class_base never dangles
				delete[] newvt;
				newvt = nullptr;
			}
			class_base = nullptr;
			oldvt = *pp_class_base;
			vtsize = get_vt_count(*pp_class_base);
			if (vtsize == 0) return false;
			// Chỉ đọc oldvt[-1] (RTTI) nếu trang trước đó đọc được (COM vtable có thể không có RTTI)
			DWORD rtti = 0;
#ifdef _WIN32
			{
				MEMORY_BASIC_INFORMATION mr = {};
				if (VirtualQuery((LPCVOID)&oldvt[-1], &mr, sizeof(mr)) && mr.State == MEM_COMMIT &&
					!(mr.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
					rtti = oldvt[-1];
			}
#endif
			newvt = new DWORD[vtsize + 1];
			newvt[0] = rtti;
			memcpy(&newvt[1], oldvt, sizeof(DWORD) * vtsize);
			class_base = pp_class_base;
			*pp_class_base = &newvt[1];
			return true;
		}

		void unhook()
		{
			if (class_base && oldvt && newvt)
			{
				*class_base = oldvt;
			}
		}

		void rehook()
		{
			if (class_base && oldvt && newvt)
			{
				*class_base = &newvt[1];
			}
		}

		int get_func_count()
		{
			return (int)vtsize;
		}

		DWORD get_func_address(int Index)
		{
			if (Index >= 0 && Index < (int)vtsize && oldvt != NULL)
			{
				return oldvt[Index];
			}
			return 0;
		}

		DWORD* get_oldvt()
		{
			return oldvt;
		}

		DWORD hook_function(DWORD dwNewFunc, unsigned int iIndex)
		{
			if (newvt && oldvt && iIndex < vtsize)
			{
				newvt[iIndex + 1] = dwNewFunc;
				return oldvt[iIndex];
			}
			return 0;
		}

	private:
		DWORD get_vt_count(DWORD* vmt)
		{
			DWORD dwIndex = 0;
#ifdef _WIN32
			if (!vmt) return 0;
			for (dwIndex = 0; dwIndex < 8192; dwIndex++)
			{
				// Kiểm tra chính slot vtable đọc được (tránh AV ở biên trang)
				const DWORD* slot = &vmt[dwIndex];
				MEMORY_BASIC_INFORMATION ms = {};
				if (!VirtualQuery((LPCVOID)slot, &ms, sizeof(ms)) || ms.State != MEM_COMMIT ||
					(ms.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(ms.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
					break;
				DWORD fn = *slot;
				if (!fn) break;
				MEMORY_BASIC_INFORMATION mbi = {};
				if (!VirtualQuery((LPCVOID)fn, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT ||
					(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
					!(mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
					break;
			}
#endif
			return dwIndex;
		}

		DWORD** class_base;
		DWORD *newvt, *oldvt;
		DWORD vtsize;
	};
}

template< typename T >
T vfunc(void* vTable, int iIndex)
{
	return (*(T**)vTable)[iIndex];
}