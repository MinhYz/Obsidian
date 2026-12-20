#pragma once
#include "../sdk/game_core.h"
#include "../sdk/dt_recv.h"
//ofstream myfile;

namespace offsets
{
	inline vector<RecvTable*> tables;

	inline dword health = 0;
	inline dword flags = 0;
	inline dword life_state = 0;
	inline dword team = 0;
	inline dword active_weapon = 0;
	inline dword clip1 = 0;
	inline dword next_prim_attack = 0;
	inline dword next_sec_attack = 0;
	inline dword tickbase = 0;
	inline dword origin = 0;
	inline dword view_offset = 0;
	inline dword velocity = 0;
	inline dword angles = 0;
	inline dword sim_time = 0;
	inline dword account = 0; // money
	inline dword aimpunch = 0;
	inline dword shots_fired = 0;
	inline dword obs_target = 0;
	inline dword obs_mode = 0;
	inline dword armor = 0;
	inline dword helmet = 0;
	inline dword c4_blow = 0;
	inline dword c4_timer = 0;
	inline dword model_index = 0x9C; // verified: C_BaseEntity::GetModelIndex idx74 đọc [ecx+0x9C]
	inline dword rotation = 0xCC;
	inline dword pose_parameters = 0x510;
	//dword coord_frame;
	inline dword move_type = 0x178;
	inline dword have_defuser = 0;
	//dword c4_defuse;
	inline dword usp_silencer = 0;
	inline dword m4a1_silencer = 0;
	inline dword flash_duration = 0;
	inline dword flash_max_alpha = 0;
	inline dword is_scoped = 0;
	inline dword deadflag = 0;
	inline dword owner_entity = 0; // m_hOwnerEntity
	inline dword fov = 0;          // m_iFOV (DT_BasePlayer) — dùng detect scope nếu không có m_bIsScoped
	inline dword next_attack = 0; // m_flNextAttack (DT_BasePlayer)
	inline dword in_reload = 0;   // m_bInReload (DT_BaseCombatWeapon / DT_CSPlayer)

	// TODO : ïåðåðàáîòàòü cout â console::write
	inline const char* initialize_tables()
	{
		tables.clear(); // î÷èñòêà ìàññèâà

		auto p_client = game::interfaces::client;

		if (!p_client)
			return "/fail/ failed to get client";
		
		auto p_class = p_client->get_all_classes(); // âñå êëèåíòñêèå êëàññû
		if (!p_class)
			return "/fail/ failed to get classes";

		while (p_class)
		{
			auto table = p_class->recv_table; // òàáëèöà êëàññà
			tables.push_back(table); // äîáàâëÿåì â ñïèñîê òàáëèöó

			p_class = p_class->next; // ïåðåõîäèì ê ñëåäóþùåìó êëàññó
		}

		return "/tables/ succesfull";
	}

	//TODO : ïîíÿòü êàê ðàáîòàåò ýòà ðåêóðñèâíàÿ ôóíêöèÿ
	inline dword get_property(RecvTable* table, const char* property_name, RecvProp** property = NULL)
	{
		if (!table || !property_name)
			return 0;
		for (int i = 0; i < table->m_nProps; ++i)
		{
			RecvProp* recvProp = &table->m_pProps[i];
			if (!recvProp->m_pVarName)
				continue;

			if (_stricmp(recvProp->m_pVarName, property_name) == 0)
			{
				if (property)
					*property = recvProp;
				return recvProp->m_Offset;
			}

			RecvTable* child = recvProp->m_pDataTable;
			if (child && (child->m_nProps > 0))
			{
				dword tmp = get_property(child, property_name, property);
				if (tmp)
					return recvProp->m_Offset + tmp;
			}
		}

		return 0;
	}

	inline dword get_offset(const char* table_name, const char* property_name)
	{
		if (!table_name || !property_name || tables.empty())
			return 0x0;

		RecvTable* p_table = NULL;

		for (auto table : tables)
		{
			if (!table || !table->m_pNetTableName)
				continue;

			if (_stricmp(table->m_pNetTableName, table_name) == 0)
			{
				p_table = table;
				break;
			}
		}

		dword offset = 0;
		if (p_table)
			offset = get_property(p_table, property_name);

		// Fallback: chỉ quét các bảng cha hợp lệ của table được yêu cầu (không quét mù toàn bộ)
		if (!offset && table_name)
		{
			static const char* const kParents[][6] = {
				{ "DT_CSPlayer", "DT_BasePlayer", "DT_BaseCombatCharacter", "DT_BaseAnimatingOverlay", "DT_BaseAnimating", "DT_BaseEntity" },
				{ "DT_BasePlayer", "DT_BaseCombatCharacter", "DT_BaseAnimatingOverlay", "DT_BaseAnimating", "DT_BaseEntity", nullptr },
				{ "DT_BaseCombatWeapon", "DT_BaseAnimating", "DT_BaseEntity", nullptr, nullptr, nullptr },
				{ "DT_WeaponUSP", "DT_BaseCombatWeapon", "DT_BaseAnimating", "DT_BaseEntity", nullptr, nullptr },
				{ "DT_WeaponM4A1", "DT_BaseCombatWeapon", "DT_BaseAnimating", "DT_BaseEntity", nullptr, nullptr },
				{ "DT_PlantedC4", "DT_BaseAnimating", "DT_BaseEntity", nullptr, nullptr, nullptr },
				{ "DT_BaseAnimating", "DT_BaseEntity", nullptr, nullptr, nullptr, nullptr },
			};
			for (int ci = 0; ci < (int)(sizeof(kParents) / sizeof(kParents[0])) && !offset; ci++)
			{
				if (_stricmp(kParents[ci][0], table_name) != 0) continue;
				for (int pi = 1; pi < 6 && kParents[ci][pi]; pi++)
				{
					for (auto t : tables)
					{
						if (!t || !t->m_pNetTableName) continue;
						if (_stricmp(t->m_pNetTableName, kParents[ci][pi]) == 0)
						{
							offset = get_property(t, property_name);
							break;
						}
					}
					if (offset) break;
				}
			}
		}

		if (offset) console::write_hex(string("/offset/ ") + table_name + string(" | ") + property_name, offset, green);
		else console::write(string("/offset/ ") + table_name + string(" | ") + property_name + string(" wasn't found"), red);

		return offset;
	}

	// TODO : äîðàáîòàòü
	inline void dump()
	{
		for (auto table : tables)
		{
			if (!table) continue;

			for (int i = 0; i < table->m_nProps; ++i)
			{
				RecvProp* recvProp = &table->m_pProps[i];

				//myfile << table->m_pNetTableName << " | " << recvProp->m_pVarName << endl;

				RecvTable* child = recvProp->m_pDataTable;
				if (child && (child->m_nProps > 0))
				{
					for (int j = 0; j < child->m_nProps; j++)
					{
						//myfile << table->m_pNetTableName << " | " << child->m_pNetTableName << " | " << child->m_pProps[j].m_pVarName << endl;
					}
				}
			}
		}
	}

	inline void find_them()
	{
		auto result = initialize_tables();
		cout << result << endl;

		//dump();

		health = get_offset("DT_CSPlayer", "m_iHealth");
		flags = get_offset("DT_CSPlayer", "m_fFlags");
		life_state = get_offset("DT_BasePlayer", "m_LifeState");
		team = get_offset("DT_CSPlayer", "m_iTeamNum");
		active_weapon = get_offset("DT_CSPlayer", "m_hActiveWeapon");
		clip1 = get_offset("DT_BaseCombatWeapon", "m_iClip1");
		next_prim_attack = get_offset("DT_BaseCombatWeapon", "m_flNextPrimaryAttack");
		next_sec_attack = get_offset("DT_BaseCombatWeapon", "m_flNextSecondaryAttack");
		tickbase = get_offset("DT_CSPlayer", "m_nTickBase");
		origin = get_offset("DT_BasePlayer", "m_vecOrigin");
		view_offset = get_offset("DT_CSPlayer", "m_vecViewOffset[0]");
		velocity = get_offset("DT_CSPlayer", "m_vecVelocity[0]");
		angles = get_offset("DT_CSPlayer", "m_angEyeAngles[0]"); // m_angRotation ?
		sim_time = get_offset("DT_CSPlayer", "m_flSimulationTime");
		account = get_offset("DT_CSPlayer", "m_iAccount");
		aimpunch = get_offset("DT_CSPlayer", "m_vecPunchAngle");
		shots_fired = get_offset("DT_CSPlayer", "m_iShotsFired");
		obs_target = get_offset("DT_CSPlayer", "m_hObserverTarget");
		obs_mode = get_offset("DT_CSPlayer", "m_iObserverMode");
		armor = get_offset("DT_CSPlayer", "m_ArmorValue"); // TODO: ðÿäîì åñòü m_iFrags è m_iDeaths, äîáàâèòü â info
		c4_blow = get_offset("DT_PlantedC4", "m_flC4Blow");
		c4_timer = get_offset("DT_PlantedC4", "m_flTimerLength");
		dword dyn_model_idx = get_offset("DT_BaseEntity", "m_nModelIndex");
		if (dyn_model_idx) model_index = dyn_model_idx;
		dword dyn_rot = get_offset("DT_BaseEntity", "m_angRotation");
		if (dyn_rot) rotation = dyn_rot;
		dword dyn_pose = get_offset("DT_BaseAnimating", "m_flPoseParameter");
		if (dyn_pose) pose_parameters = dyn_pose;
		//coord_frame = get_offset("DT_CSPlayer", "m_fFlags") - sizeof(Vector) - sizeof(Vector) - sizeof(matrix3x4_t);
		have_defuser = get_offset("DT_CSPlayer", "m_bHasDefuser");
		if (!have_defuser) have_defuser = get_offset("DT_BasePlayer", "m_bHasDefuser");
		helmet = get_offset("DT_CSPlayer", "m_bHasHelmet");
		if (!helmet) helmet = get_offset("DT_BasePlayer", "m_bHasHelmet");
		//c4_defuse = get_offset("DT_PlantedC4", "m_flDefuseCountDown");
		usp_silencer = get_offset("DT_WeaponUSP", "m_bSilencerOn");
		m4a1_silencer = get_offset("DT_WeaponM4A1", "m_bSilencerOn");
		flash_duration = get_offset("DT_CSPlayer", "m_flFlashDuration");
		flash_max_alpha = get_offset("DT_CSPlayer", "m_flFlashMaxAlpha");
		is_scoped = get_offset("DT_CSPlayer", "m_bIsScoped");
		deadflag = get_offset("DT_BasePlayer", "deadflag");
		owner_entity = get_offset("DT_BaseEntity", "m_hOwnerEntity");
		fov = get_offset("DT_BasePlayer", "m_iFOV");
		next_attack = get_offset("DT_BasePlayer", "m_flNextAttack");
		if (!next_attack) next_attack = get_offset("DT_CSPlayer", "m_flNextAttack");
		in_reload = get_offset("DT_BaseCombatWeapon", "m_bInReload");
		if (!in_reload) in_reload = get_offset("DT_CSPlayer", "m_bInReload");
	}
}