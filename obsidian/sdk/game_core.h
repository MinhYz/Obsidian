#pragma once
#include "../core/precompiled.h"
#include "../core/types.h"
#include "../core/memory_utils.h"
#include "../core/logger.h"
#include "interfaces.h"
namespace game
{
	namespace interfaces
	{
		ivpanel* panel;
		isurface* surface;
		icliententitylist* ent_list;
		ivengineclient* engine; // client
		ibaseclientdll* client; // base client dll
		ivdebugoverlay* debug_overlay;
		imaterialsystem* mat_sys;
		ivmodelrender* model_render;
		ivmodelinfo* model_info; // client
		ivrenderview* render_view;
		iplayerinfomanager* pl_info_manager;
		ienginetrace* engine_trace;
		ienginesound* engine_sound;
		igameeventmanager* event_manager;
		icvar* cvar;
		cglobalvars* globals;
		cinput* input;
		iphysicssurfaceprops* physics;
		INetworkStringTableContainer* string_table_container;

		template<typename T>
		T* CaptureInterface(const char* moduleName, const char* interfaceName)
		{
			T* ptr = memory::pinterface<T>(moduleName, interfaceName);
			if (!ptr)
			{
				console::write("[-] ERROR: Failed to capture interface '" + std::string(interfaceName) + "' from '" + std::string(moduleName) + "'", darkred);
			}
			else
			{
				console::write_hex("[+] " + std::string(interfaceName), (dword)ptr, darkgreen);
			}
			return ptr;
		}

		inline bool globals_look_valid(cglobalvars* g)
		{
			if (!g || IsBadReadPtr(g, sizeof(cglobalvars))) return false;
			return std::isfinite(g->interval_per_tick) && g->interval_per_tick > 0.0005f && g->interval_per_tick < 0.25f
				&& std::isfinite(g->realtime) && g->realtime >= 0.0f
				&& g->maxClients >= 0 && g->maxClients <= 128 && g->tickcount >= 0;
		}

		// Lấy CGlobalVarsBase* từ client.dll thông qua CHLClient::Init (vtable idx 0):
		// Init(appSystemFactory, physicsFactory, pGlobals) lưu pGlobals vào một biến toàn cục
		// trong client.dll. Quét lệnh mov [imm32], reg / mov eax, [esp+..]; mov [imm32], eax.
		inline cglobalvars* resolve_globals_from_client()
		{
			if (!client) return nullptr;
			DWORD* vmt = *(DWORD**)client;
			if (!vmt || IsBadReadPtr(vmt, sizeof(DWORD))) return nullptr;
			DWORD init_addr = vmt[0];
			if (!init_addr || IsBadReadPtr((void*)init_addr, 0x100)) return nullptr;
			BYTE* p = (BYTE*)init_addr;
			for (int i = 0; i < 0xFC; i++)
			{
				DWORD addr = 0;
				if (p[i] == 0xA3) // mov [addr], eax
				{
					addr = *(DWORD*)(p + i + 1);
				}
				else if (p[i] == 0x89 && (p[i + 1] & 0xC7) == 0x05) // mov [addr], r32
				{
					addr = *(DWORD*)(p + i + 2);
				}
				else if (p[i] == 0xC7 && (p[i + 1] & 0xC7) == 0x05) // mov dword ptr [addr], imm32
				{
					addr = *(DWORD*)(p + i + 2);
				}
				if (!addr || IsBadReadPtr((void*)addr, sizeof(DWORD))) continue;
				DWORD val = *(DWORD*)addr;
				if (!val || IsBadReadPtr((void*)val, sizeof(cglobalvars))) continue;
				cglobalvars* g = (cglobalvars*)val;
				if (globals_look_valid(g))
				{
					console::write_hex("[+] CGlobalVars (client.dll Init)", (dword)g, darkgreen);
					return g;
				}
			}
			return nullptr;
		}

		inline cglobalvars* resolve_globals()
		{
			if (cglobalvars* g = resolve_globals_from_client())
				return g;
			// Fallback: server.dll (chỉ dùng khi DLL server đã load - coop/local host)
			if (pl_info_manager)
			{
				cglobalvars* g = pl_info_manager->get_globalvars();
				if (globals_look_valid(g))
				{
					console::write_hex("[+] CGlobalVars (server fallback)", (dword)g, darkgreen);
					return g;
				}
			}
			return nullptr;
		}

		void find_them()
		{
			panel = CaptureInterface<ivpanel>("vgui2.dll", "VGUI_Panel009");
			surface = CaptureInterface<isurface>("vguimatsurface.dll", "VGUI_Surface030");
			ent_list = CaptureInterface<icliententitylist>("client.dll", "VClientEntityList003");
			engine = CaptureInterface<ivengineclient>("engine.dll", "VEngineClient014");
			client = CaptureInterface<ibaseclientdll>("client.dll", "VClient017");

			if (client)
			{
				console::write_hex("/function/ client->get_all_classes()", (dword)client->get_all_classes(), darkgreen);

				// Capture CInput (g_pInput) from CHLClient::CreateMove (vtable index 21) or pattern fallback
				DWORD* client_vmt = *(DWORD**)client;
				if (client_vmt && !IsBadReadPtr(&client_vmt[21], sizeof(DWORD)))
				{
					DWORD cm_addr = client_vmt[21];
					if (cm_addr && !IsBadReadPtr((void*)(cm_addr + 0x2), sizeof(DWORD)))
					{
						// Common x86 pattern inside CreateMove / IN_ActivateMouse: mov ecx, g_pInput
						for (DWORD off = 0; off < 0x40; off++)
						{
							BYTE* b = (BYTE*)(cm_addr + off);
							if (IsBadReadPtr(b, 6)) break;
							if (b[0] == 0x8B && b[1] == 0x0D)
							{
								DWORD ptr = *(DWORD*)(b + 2);
								if (ptr && !IsBadReadPtr((void*)ptr, sizeof(DWORD)))
								{
									cinput* cand = *(cinput**)ptr;
									if (cand && !IsBadReadPtr(cand, sizeof(DWORD)))
									{
										input = cand;
										console::write_hex("[+] g_pInput (vtable)", (dword)input, darkgreen);
										break;
									}
								}
							}
						}
					}
				}
				if (!input)
				{
					dword pat_in = memory::pattern("client.dll", "B9 ? ? ? ? FF 60 38");
					if (pat_in && !IsBadReadPtr((void*)(pat_in + 0x1), sizeof(DWORD)))
					{
						DWORD ptr = *(DWORD*)(pat_in + 0x1);
						if (ptr && !IsBadReadPtr((void*)ptr, sizeof(DWORD)))
						{
							input = *(cinput**)ptr;
							if (input) console::write_hex("[+] g_pInput (pattern)", (dword)input, darkgreen);
						}
					}
				}
			}

			debug_overlay = CaptureInterface<ivdebugoverlay>("engine.dll", "VDebugOverlay003");
			mat_sys = CaptureInterface<imaterialsystem>("materialsystem.dll", "VMaterialSystem080");
			model_render = CaptureInterface<ivmodelrender>("engine.dll", "VEngineModel016");
			model_info = CaptureInterface<ivmodelinfo>("engine.dll", "VModelInfoClient006");
			render_view = CaptureInterface<ivrenderview>("engine.dll", "VEngineRenderView014");
			pl_info_manager = CaptureInterface<iplayerinfomanager>("server.dll", "PlayerInfoManager002");
			engine_trace = CaptureInterface<ienginetrace>("engine.dll", "EngineTraceClient003");
			cvar = CaptureInterface<icvar>("vstdlib.dll", "VEngineCvar004");
			engine_sound = CaptureInterface<ienginesound>("engine.dll", "IEngineSoundClient003");
			event_manager = CaptureInterface<igameeventmanager>("engine.dll", "GAMEEVENTSMANAGER002");
			physics = CaptureInterface<iphysicssurfaceprops>("vphysics.dll", "VPhysicsSurfaceProps001");
			string_table_container = CaptureInterface<INetworkStringTableContainer>("engine.dll", "VEngineClientStringTable001");
			globals = resolve_globals();
		}
	}

	namespace signatures
	{
		dword d3d9_device;
		dword clientmode;
		dword bullet_params;
		get_data_fn get_wpn_data;
		cclientstate* clientstate;

		typedef void (*ClipTraceToPlayers_t)(const Vector&, const Vector&, unsigned int, itracefilter*, trace_t*);
		ClipTraceToPlayers_t  ClipTraceToPlayers;

		typedef model_t* (*GetModelForName_t)(const char* name, int referencetype);
		GetModelForName_t GetModelForName = nullptr;

		void find_them()
		{
			dword pat_d3d = memory::pattern("shaderapidx9.dll", "A1 ? ? ? ? 8D 53 08");
			if (pat_d3d && !IsBadReadPtr((void*)(pat_d3d + 0x1), sizeof(DWORD)))
			{
				DWORD ptr1 = *(DWORD*)(pat_d3d + 0x1);
				if (ptr1 && !IsBadReadPtr((void*)ptr1, sizeof(DWORD)))
				{
					d3d9_device = *(DWORD*)ptr1;
					console::write_hex("[+] d3d9_device", d3d9_device, darkgreen);
				}
			}

			dword pat_cm = memory::pattern("client.dll", "8B 0D ? ? ? ? 8B 01 5D FF 60 28 CC");
			if (pat_cm && !IsBadReadPtr((void*)(pat_cm + 0x2), sizeof(DWORD)))
			{
				DWORD ptr2 = *(DWORD*)(pat_cm + 0x2);
				if (ptr2 && !IsBadReadPtr((void*)ptr2, sizeof(DWORD)))
				{
					clientmode = *(DWORD*)ptr2;
					console::write_hex("[+] clientmode", clientmode, darkgreen);
				}
			}

			bullet_params = memory::pattern("client.dll", "55 8B EC 56 8B 75 08 68 ? ? ? ? 56 E8 ? ? ? ? 83 C4 08 84 C0");
			console::write_hex("[+] bullet_params", bullet_params, darkgreen);

			dword weapon_data = memory::pattern("client.dll", "0F B7 81 ? ? ? ? 50 E8 ? ? ? ? 83 C4 04 C3");
			console::write_hex("[+] weapon_data", weapon_data, darkgreen);
			if (weapon_data) get_wpn_data = (get_data_fn)(weapon_data);

			// vguimatsurface.dll v92: "A3 xx xx xx xx C6 05 <imm32> 00"
			// imm32 tại hit+7 chính là ĐỊA CHỈ biến bool cursor-locked (không phải pointer-to-pointer).
			// Disasm thực tế: mov [0x..],eax; mov byte ptr [0x1013875c],0 -> getter mov al,[0x1013875c]; ret
			if (HMODULE hSurface = GetModuleHandleA("vguimatsurface.dll"))
			{
				(void)hSurface;
				dword lock_cursor_pat = memory::pattern("vguimatsurface.dll", "A3 ? ? ? ? C6 05 ? ? ? ? 00");
				if (lock_cursor_pat && !IsBadReadPtr((void*)(lock_cursor_pat + 0xA), 1))
				{
					dword lock_cursor_addr = *(dword*)(lock_cursor_pat + 0x7);
					if (lock_cursor_addr && !IsBadWritePtr((void*)lock_cursor_addr, sizeof(bool)))
					{
						global::lock_cursor = (bool*)lock_cursor_addr;
						console::write_hex("[+] lock_cursor", (dword)global::lock_cursor, darkgreen);
					}
				}
			}

			dword cliptracetoplayers = memory::pattern("client.dll", "53 8B DC 83 EC 08 83 E4 F0 83 C4 04 55 8B 6B 04 89 6C 24 04 8B EC 81 EC ? ? ? ? 8B 43 18");
			if (cliptracetoplayers)
			{
				ClipTraceToPlayers = (ClipTraceToPlayers_t)(cliptracetoplayers);
				console::write_hex("[+] ClipTraceToPlayers", (dword)ClipTraceToPlayers, darkgreen);
			}

			dword pat_gmfn = memory::pattern("engine.dll", "55 8B EC 56 8B 75 08 85 F6 74");
			if (pat_gmfn)
			{
				GetModelForName = (GetModelForName_t)(pat_gmfn);
				console::write_hex("[+] GetModelForName", (dword)GetModelForName, darkgreen);
			}

			// CClientState là object static trong engine.dll.
			// Ưu tiên pattern-scan (tự thích ứng nhiều bản build), fallback RVA v92 đã biết.
			auto validate_clientstate = [](cclientstate* cs) -> bool
			{
				if (!cs || IsBadReadPtr(cs, 0x2C0)) return false;
				// m_nSignonState (0x130) nằm trong [0..7], m_nMaxClients (0x2B0) trong [0..128]
				if (cs->m_nSignonState < 0 || cs->m_nSignonState > 7) return false;
				if (cs->m_nMaxClients < 0 || cs->m_nMaxClients > 128) return false;
				if (cs->m_NetChannel && IsBadReadPtr(cs->m_NetChannel, sizeof(void*))) return false;
				return true;
			};

			HMODULE hEngine = GetModuleHandleA("engine.dll");
			if (hEngine)
			{
				// Pattern đã verify trên engine.dll v92 của game:
				// 0x57ea2: B9 <imm32 CClientState> E8 .. 83 F8 FF 5E 0F 95 ... (mov ecx, CClientState; call GetSignonState...)
				const char* cs_patterns[] = {
					"B9 ? ? ? ? E8 ? ? ? ? 83 F8 FF 5E 0F 95",
				};
				for (const char* pat : cs_patterns)
				{
					dword hit = memory::pattern("engine.dll", pat);
					if (!hit || IsBadReadPtr((void*)(hit + 1), sizeof(DWORD))) continue;
					BYTE* hp = (BYTE*)hit;
					DWORD ptr = 0;
					if (hp[0] == 0xB9) // mov ecx, imm32 -> imm32 là địa chỉ object
						ptr = *(DWORD*)(hp + 1);
					else if (hp[0] == 0x8B && hp[1] == 0x0D) // mov ecx,[imm32] -> imm32 chứa pointer tới object
					{
						DWORD slot = *(DWORD*)(hp + 2);
						if (slot && !IsBadReadPtr((void*)slot, sizeof(DWORD)))
							ptr = *(DWORD*)slot;
					}
					cclientstate* cs = (cclientstate*)ptr;
					if (validate_clientstate(cs))
					{
						clientstate = cs;
						console::write_hex("[+] clientstate (pattern)", (dword)clientstate, darkgreen);
						break;
					}
				}

				if (!clientstate)
				{
					constexpr DWORD kClientStateRva = 0x4777B8;
					cclientstate* cs = (cclientstate*)((DWORD)hEngine + kClientStateRva);
					if (validate_clientstate(cs))
					{
						clientstate = cs;
						console::write_hex("[+] clientstate (rva fallback)", (dword)clientstate, darkgreen);
					}
					else
					{
						console::write("[-] clientstate: pattern & RVA fallback deu that bai", darkred);
					}
				}
			}
		}
	}

	void find()
	{
		interfaces::find_them();
		signatures::find_them();
	}
}

#define _panel game::interfaces::panel
#define _surface game::interfaces::surface
#define _ent_list game::interfaces::ent_list
#define _engine game::interfaces::engine
#define _client game::interfaces::client
#define _debug_overlay game::interfaces::debug_overlay
#define _mat_sys game::interfaces::mat_sys
#define _model_render game::interfaces::model_render
#define _model_info game::interfaces::model_info
#define _render_view game::interfaces::render_view
#define _engine_trace game::interfaces::engine_trace
#define _engine_sound game::interfaces::engine_sound
#define _event_manager game::interfaces::event_manager
#define _cvar game::interfaces::cvar
#define _globals game::interfaces::globals
#define _input game::interfaces::input
#define _clientmode game::signatures::clientmode
#define _phys game::interfaces::physics
#define _clientstate game::signatures::clientstate
#define _string_table_container game::interfaces::string_table_container