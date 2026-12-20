#pragma once
#include "../core/state.h"
//#include "console.h"
#include "../core/offsets.h"
#include "game_defs.h"
#include "game_core.h"
#include "../core/checksum_crc.h"
class cweapon; // forward declaration meme
// Resolve class_id động từ client->get_all_classes() để tránh hardcode sai build
inline int resolve_class_id_by_name(const char* name, int fallback)
{
	if (!name || !game::interfaces::client) return fallback;
	clientclass* cc = game::interfaces::client->get_all_classes();
	for (; cc; cc = cc->next)
	{
		if (cc->name && _stricmp(cc->name, name) == 0)
			return cc->class_id;
	}
	return fallback;
}

inline int get_ccsplayer_class_id()
{
	static int cached = -2;
	if (cached == -2) cached = resolve_class_id_by_name("CCSPlayer", CCSPlayer);
	return cached;
}

inline int get_plantedc4_class_id()
{
	static int cached = -2;
	if (cached == -2) cached = resolve_class_id_by_name("CPlantedC4", CPlantedC4);
	return cached;
}


class centity
{
public:
	// (c) interwebz css kolo <3
	int get_id()
	{
		int id = 0;
		if (!this || IsBadReadPtr(this, 0x10)) return id;
		{
			if (IsBadReadPtr((void*)((DWORD)this + 0x8), sizeof(void*))) return id;
			void* netvt = *(void**)((DWORD)this + 0x8);
			if (!netvt || IsBadReadPtr(netvt, 0x28)) return id;
			// vtable[9] = offset 0x24: phải là con trỏ hàm non-null
			if (!*(void**)((DWORD)netvt + 0x24)) return id;
		}
#ifdef _MSC_VER
		PVOID entity = (PVOID)this;

		__asm
		{
			MOV ECX, entity
			MOV EAX, DWORD PTR DS : [ECX + 0x8]
			MOV EDX, DWORD PTR DS : [EAX + 0x24]
			LEA ESI, DWORD PTR DS : [ECX + 0x8]
			MOV ECX, ESI
			CALL EDX
			MOV id, EAX
		}
#endif
		return id;
	}

	bool is_player() // (c) iwebz kolo <3 — dùng class_id động thay vtable offset 0x200 cũ
	{
		if (!this || IsBadReadPtr(this, 0x10)) return false;
		int cid = get_class_id();
		if (cid < 0) return false;
		return cid == get_ccsplayer_class_id();
	}

	int get_hp()
	{
		if (!this || !offsets::health || IsBadReadPtr(this, 0x10)) return 0;
		return *(int*)((dword)this + offsets::health);
	}

	int get_armor()
	{
		if (!this || !offsets::armor || IsBadReadPtr(this, 0x10)) return 0;
		return *(int*)((dword)this + offsets::armor);
	}

	// GDPR_Anonymous uc <3
	bool is_armored(int hitgroup)
	{
		if (get_armor() > 0)
		{
			switch (hitgroup)
			{
			case hg_generic:
			case hg_chest:
			case hg_stomach:
			case hg_leftarm:
			case hg_rightarm:
				return true;
				break;
			case hg_head:
				if (offsets::helmet && !IsBadReadPtr(this, 0x10))
					return *(bool*)((dword)this + offsets::helmet);
				return false;
				break;
			default:
				break;
			}
		}

		return false;
	}

	int get_team()
	{
		if (!this || !offsets::team || IsBadReadPtr(this, 0x10)) return 0;
		return *(int*)((dword)this + offsets::team);
	}

	int get_flags()
	{
		if (!this || !offsets::flags || IsBadReadPtr(this, 0x10)) return 0;
		return *(int*)((dword)this + offsets::flags);
	}
	
	void set_flags(int flags)
	{
		if (!this || !offsets::flags || IsBadReadPtr(this, 0x10)) return;
		*(int*)((dword)this + offsets::flags) = flags;
	}

	void add_eflags(DWORD dwFlags) // (c) iwebz kolo and mr-nv <3
	{
		if (!this || IsBadReadPtr(this, 0x178)) return;
		PINT piEFlags = (PINT)((DWORD)this + 0x174);
		*piEFlags |= dwFlags;
	}

	//void get_bullet_type(int a1, float* a2, float* a3)
	//{
	//	game::signatures::get_bullet_type(this, a1, a2, a3);
	//}

	int get_tickbase()
	{
		if (!this || !offsets::tickbase || IsBadReadPtr(this, 0x10)) return 0;
		return *(int*)((dword)this + offsets::tickbase);
	}

	int get_movetype()
	{
		// m_MoveType / m_nMoveType là uint8_t (1 byte) trong Source Engine
		if (!this || !offsets::move_type || IsBadReadPtr(this, 0x10)) return movetype_none;
		return (int)*(unsigned char*)((dword)this + offsets::move_type);
	}

	int get_model_index()
	{
		if (!this || !offsets::model_index || IsBadReadPtr(this, 0x10)) return 0;
		return *(int*)((dword)this + offsets::model_index);
	}

	void set_model_index(int index)
	{
		if (!this || !offsets::model_index || IsBadReadPtr(this, 0x10)) return;
		*(int*)((dword)this + offsets::model_index) = index;
	}

	// C_BaseEntity::SetModelIndex virtual (vtable idx 75, RVA 0x91B70 — verified từ client.dll)
	void set_model_index_virtual(int index)
	{
		if (!this || index < 0 || IsBadReadPtr(this, 4) || IsBadReadPtr(*(void**)this, sizeof(DWORD) * 76)) return;
		typedef void(__thiscall* set_model_index_fn)(void*, int);
		vfunc< set_model_index_fn >(this, 75)(this, index);
	}

	int get_money()
	{
		if (!this || !offsets::account || IsBadReadPtr(this, 0x10)) return 0;
		return *(int*)((dword)this + offsets::account);
	}

	bool is_scoped()
	{
		if (!this || IsBadReadPtr(this, 0x10)) return false;
		if (offsets::is_scoped)
			return *(bool*)((dword)this + offsets::is_scoped);
		// CS:S v92 không có netvar m_bIsScoped -> dùng m_iFOV < 90 (sniper zoom)
		if (offsets::fov)
		{
			int f = *(int*)((dword)this + offsets::fov);
			return f > 0 && f < 90;
		}
		return false;
	}

	int get_shots()
	{
		if (!this || !offsets::shots_fired || IsBadReadPtr(this, 0x10)) return 0;
		return *(int*)((dword)this + offsets::shots_fired);
	}

	float get_next_attack()
	{
		if (!this || !offsets::next_attack || IsBadReadPtr(this, 0x10)) return 0.0f;
		return *(float*)((dword)this + offsets::next_attack);
	}
	
	char get_life_state() // e_ls
	{
		if (!this || !offsets::life_state || IsBadReadPtr(this, 0x10)) return life_dead;
		return *(char*)((dword)this + offsets::life_state);
	}

	float get_c4_blow_time()
	{
		if (!this || !offsets::c4_blow || IsBadReadPtr(this, 0x10)) return 0.0f;
		return *(float*)((dword)this + offsets::c4_blow);
	}

	float get_c4_timer_length()
	{
		if (!this || !offsets::c4_timer || IsBadReadPtr(this, 0x10)) return 0.0f;
		return *(float*)((dword)this + offsets::c4_timer);
	}

	/*float get_c4_defuse_time()
	{
		return *(char*)((dword)this + offsets::c4_defuse);
	}*/

	float get_alpha()
	{
		if (!this || !_model_info) return -1.f;
		auto model = this->get_model();
		if (!model) return -1.f;

		imaterial* material[32] = { nullptr };
		_model_info->get_model_materials(model, 1, material);
		if (material[0])
			return material[0]->get_alpha_modulation();

		return -1.f;
	}

	// (c) interwebz css kolo <3
	// òîê ÷å òî íå ðàáîòàåò íèõóÿ
	bool is_dormant()
	{
		if (!this || IsBadReadPtr(this, 0x10)) return true;
		/*return true;
		bool dormant;

		PVOID entity = (PVOID)this;

		__asm
		{
			MOV ECX, entity
			MOV EAX, DWORD PTR DS : [ECX + 0x8]
			MOV EDX, DWORD PTR DS : [EAX + 0x20]
			LEA ESI, DWORD PTR DS : [ECX + 0x8]
			MOV ECX, ESI
			CALL EDX
			MOV dormant, AL
		}

		return dormant;*/

		const auto networkable = this->get_clientnetworkable();
		if (!networkable || IsBadReadPtr(networkable, 0x10) || IsBadReadPtr(*(void**)networkable, sizeof(DWORD) * 4)) return true;

		return networkable->is_dormant();
	}

	// ===== #25: Hitbox thật từ studiohdr_t / mstudiohitboxset_t / mstudiobbox_t =====
	struct studiohitbox_t
	{
		cvector center;     // tâm bbox trong world space
		cvector axis_x;     // vector bán trục X (world) đã nhân half-extent
		cvector axis_y;
		cvector axis_z;
		int group;
		int bone;
	};

	const studiohdr_t* get_studiohdr()
	{
		if (!this || IsBadReadPtr(this, 0x10) || !_model_info) return nullptr;
		const model_t* model = this->get_model();
		if (!model) return nullptr;
		return get_studiohdr_from_model(model);
	}

	int get_studio_hitboxes(const matrix3x4_t* matrix, studiohitbox_t* out, int max_out, int set_index = 0)
	{
		if (!this || !matrix || !out || max_out <= 0) return 0;
		const studiohdr_t* hdr = get_studiohdr();
		if (!hdr) return 0;

		if (set_index < 0 || set_index >= hdr->numhitboxsets) set_index = 0;
		const int set_off = hdr->hitboxsetindex + set_index * (int)sizeof(mstudiohitboxset_t);
		if (set_off <= 0 || IsBadReadPtr((const unsigned char*)hdr + set_off, sizeof(mstudiohitboxset_t))) return 0;
		const mstudiohitboxset_t* set = (const mstudiohitboxset_t*)((const unsigned char*)hdr + set_off);
		if (set->numhitboxes <= 0 || set->numhitboxes > 64) return 0;
		const unsigned char* hb_base = (const unsigned char*)set + set->hitboxindex;
		if (IsBadReadPtr(hb_base, (size_t)set->numhitboxes * sizeof(mstudiobbox_t))) return 0;

		int count = 0;
		for (int i = 0; i < set->numhitboxes && count < max_out; i++)
		{
			const mstudiobbox_t* hb = (const mstudiobbox_t*)(hb_base + i * sizeof(mstudiobbox_t));
			if (hb->bone < 0 || hb->bone >= 128 || hb->bone >= hdr->numbones) continue;
			if (hb->group < 1 || hb->group > 7) continue;

			const matrix3x4_t& m = matrix[hb->bone];
			const cvector local_center = (hb->bbmin + hb->bbmax) * 0.5f;
			cvector world_center;
			vector_transform(local_center, m, world_center);
			if (!world_center.IsValid() || world_center.IsZero()) continue;

			const cvector half = (hb->bbmax - hb->bbmin) * 0.5f;
			// Các cột của ma trận bone chính là trục local X/Y/Z trong world space
			const cvector col_x(m[0][0], m[1][0], m[2][0]);
			const cvector col_y(m[0][1], m[1][1], m[2][1]);
			const cvector col_z(m[0][2], m[1][2], m[2][2]);

			studiohitbox_t& o = out[count++];
			o.center = world_center;
			o.axis_x = col_x * half.x;
			o.axis_y = col_y * half.y;
			o.axis_z = col_z * half.z;
			o.group = hb->group;
			o.bone = hb->bone;
		}
		return count;
	}

	// Tâm đầu thật theo studio hitbox (group 1), fallback bone hitbox_head cho model mặc định
	cvector get_head_center(const matrix3x4_t* matrix)
	{
		if (matrix)
		{
			studiohitbox_t hbs[32];
			int n = get_studio_hitboxes(matrix, hbs, 32);
			for (int i = 0; i < n; i++)
				if (hbs[i].group == hg_head) return hbs[i].center;
		}
		return get_hitbox(hitbox_head, const_cast<matrix3x4_t*>(matrix));
	}

	int get_class_id()
	{
		if (!this || IsBadReadPtr(this, 0x10)) return -1;
		const auto networkable = this->get_clientnetworkable();
		if (!networkable || IsBadReadPtr(networkable, 0x10)) return -1;
		clientclass* client_class = nullptr;
		if (!IsBadReadPtr(*(void**)networkable, sizeof(DWORD) * 4) && *(void**)networkable)
			client_class = networkable->get_clientclass();
		if (!client_class || IsBadReadPtr(client_class, sizeof(clientclass))) return -1;

		return client_class->class_id;
	}

	bool valid()
	{
		if (this && this->get_hp() > 0 && (int)this->get_life_state() == life_alive && (this->get_team() == 2 || this->get_team() == 3) /*&& (this->get_id() == global::local_id || !this->is_dormant())*/)
			return true;

		return false;
	}

	bool have_defuser()
	{
		if (!this || !offsets::have_defuser || IsBadReadPtr(this, 0x10)) return false;
		return *(bool*)((dword)this + offsets::have_defuser);
	}

	cvector get_origin()
	{
		if (!this || !offsets::origin || IsBadReadPtr(this, 0x10)) return cvector(0.0f, 0.0f, 0.0f);
		return *(cvector*)((dword)this + offsets::origin);
	}

	const cvector& get_abs_origin() // (c) iwebz kolo and mr-nv <3
	{
		static const cvector zero(0.0f, 0.0f, 0.0f);
		if (!this || IsBadReadPtr(this, sizeof(DWORD))) return zero;
		DWORD* vt = *(DWORD**)this;
		if (!vt || IsBadReadPtr(vt, sizeof(DWORD) * 10)) return zero;
		typedef const Vector& (__thiscall* GetAbsOrg_t)(PVOID);
		return ((GetAbsOrg_t)(vt[9]))(this);
	}

	void set_origin(cvector origin)
	{
		if (!this || !offsets::origin || IsBadReadPtr(this, 0x10)) return;
		*(cvector*)((dword)this + offsets::origin) = origin;
	}

	cvector get_view_offset()
	{
		if (!this || !offsets::view_offset || IsBadReadPtr(this, 0x10)) return cvector(0.0f, 0.0f, 0.0f);
		return *(cvector*)((dword)this + offsets::view_offset);
	}

	cvector get_eye_pos()
	{
		return (get_origin() + get_view_offset());
	}

	cvector get_velocity()
	{
		if (!this || !offsets::velocity || IsBadReadPtr(this, 0x10)) return cvector(0.0f, 0.0f, 0.0f);
		return *(cvector*)((dword)this + offsets::velocity);
	}

	void set_velocity(cvector velocity)
	{
		if (!this || !offsets::velocity || IsBadReadPtr(this, 0x10)) return;
		*(cvector*)((dword)this + offsets::velocity) = velocity;
	}

	qangle get_angles()
	{
		if (!this || !offsets::angles || IsBadReadPtr(this, 0x10)) return qangle(0.0f, 0.0f, 0.0f);
		return *(qangle*)((dword)this + offsets::angles);
	}

	void set_angles(cvector angles)
	{
		if (!this || !offsets::angles || IsBadReadPtr(this, 0x10)) return;
		*(cvector*)((dword)this + offsets::angles) = angles;
	}

	qangle get_punch()
	{
		if (!this || !offsets::aimpunch || IsBadReadPtr(this, 0x10)) return qangle(0.0f, 0.0f, 0.0f);
		return *(qangle*)((dword)this + offsets::aimpunch);
	}

	qangle get_aimpunch()
	{
		return get_punch();
	}

	float get_simulation_time()
	{
		if (!this || !offsets::sim_time || IsBadReadPtr(this, 0x10)) return 0.0f;
		return *(float*)((dword)this + offsets::sim_time);
	}

	void set_simulation_time(float sim_time)
	{
		if (!this || !offsets::sim_time || IsBadReadPtr(this, 0x10)) return;
		*(float*)((dword)this + offsets::sim_time) = sim_time;
	}

	icollideable* get_collideable()
	{
		if (!this || IsBadReadPtr(this, sizeof(DWORD))) return nullptr;
		DWORD* vt = *(DWORD**)this;
		if (!vt || IsBadReadPtr(vt, sizeof(DWORD) * 4)) return nullptr;
		typedef icollideable*(__thiscall* get_collideable_fn)(void*);
		return vfunc< get_collideable_fn>(this, 3)(this);
	}

	PVOID get_collision_property() // C_BaseEntity vtable idx 3 trả ecx+0x19C (verified)
	{
		if (!this) return nullptr;
		return (PVOID)((DWORD)this + 0x19c);
	}

	iclientnetworkable* get_clientnetworkable() { return this ? (iclientnetworkable*)((dword)this + 0x8) : nullptr; }

	iclientrenderable* get_clientrenderable() { return this ? (iclientrenderable*)((dword)this + 0x4) : nullptr; }

	void get_render_bounds(Vector& vMins, Vector& vMaxs) // (c) iwebz kolo
	{
		if (!this || IsBadReadPtr(this, 0x10)) return;
		{
			if (IsBadReadPtr((void*)((DWORD)this + 0x4), sizeof(void*))) return;
			void* rendvt = *(void**)((DWORD)this + 0x4);
			if (!rendvt || IsBadReadPtr(rendvt, 0x54)) return;
			// vtable slot +0x50 phải là con trỏ hàm non-null
			if (!*(void**)((DWORD)rendvt + 0x50)) return;
		}
#ifdef _MSC_VER
		PVOID pEnt = (PVOID)this;

		_asm
		{
			PUSH vMaxs
			PUSH vMins
			MOV ECX, pEnt
			MOV EAX, DWORD PTR DS : [ECX + 0x4]
			MOV EDX, DWORD PTR DS : [EAX + 0x50]
			LEA ESI, DWORD PTR DS : [ECX + 0x4]
			MOV ECX, ESI
			CALL EDX
		}
#endif
	}

	/*const matrix3x4_t& get_coord_frame()
	{
		//const auto collideable = this->get_collideable();
		//if (!collideable) return nullptr;

		return this->get_collideable()->collision_to_world_transform();
		//return *(matrix3x4_t*)((dword)this + offsets::coord_frame);
	}*/

	//ìàêñèìóì 128 êîñòåé
	//BONE_USED_BY_HITBOX 0x00000100
	bool get_hitbox_matrix(matrix3x4_t* bone_to_world_out, float current_time = global::curtime)
	{
		if (!this || !bone_to_world_out || IsBadReadPtr(this, 0x10)) return false;
		auto renderable = get_clientrenderable();
		if (!renderable || IsBadReadPtr(renderable, sizeof(DWORD))) return false;
		DWORD* rvt = *(DWORD**)renderable;
		if (!rvt || IsBadReadPtr(rvt, sizeof(DWORD) * 17)) return false;
		return renderable->setup_bones(bone_to_world_out, 128, 0x100, current_time);
	}

	cvector get_hitbox(int hitbox_id, matrix3x4_t* matrix = nullptr, float curtime = global::curtime)
	{
		if (!matrix) return cvector(0.f, 0.f, 0.f);
		if (hitbox_id < 0 || hitbox_id >= 128) return cvector(0.f, 0.f, 0.f);

		return cvector(matrix[hitbox_id][0][3], matrix[hitbox_id][1][3], matrix[hitbox_id][2][3]);
	}

	//bool visible(cvector to)
	//{
	//	return visibility_check(global::local_observed, this, to);
		/*if (to.IsZero()) return false;

		cvector from = global::local_observed->get_eye_pos();
		if (from.IsZero()) return false;

		itracefilter filter;
		filter.skip = global::local_observed;

		ray_t ray; ray.Init(from, to);

		trace_t trace;

		_engine_trace->trace_ray(ray, MASK_SOLID /*MASK_ALL, &filter, &trace);

		return (trace.m_pEnt == this && !trace.allsolid);*/
	//}

	//bool hitbox_visible(int id = 0, matrix3x4_t* matrix = nullptr)
	//{
	//	return this->visible(this->get_hitbox(id, matrix, global::curtime));
	//}

	cweapon* get_weapon()
	{
		if (!this || !_ent_list || !offsets::active_weapon) return nullptr;
		dword weapon_handle = *(dword*)((dword)this + offsets::active_weapon);
		if (weapon_handle == 0x0 || weapon_handle == 0xFFFFFFFF) return nullptr;
		cweapon* weapon = (cweapon*)_ent_list->get_centity_from_handle(weapon_handle);
		return weapon;
	}

	//AUTOWALL: ôèêñ îøèáîê
	/*void get_bullettype_parameters(
		int iBulletType,
		float& fPenetrationPower,
		float& flPenetrationDistance)
	{
		//MIKETODO: make ammo types come from a script file.
		if (IsAmmoType(iBulletType, BULLET_PLAYER_50AE))
		{
			fPenetrationPower = 30;
			flPenetrationDistance = 1000.0;
		}
		else if (IsAmmoType(iBulletType, BULLET_PLAYER_762MM))
		{
			fPenetrationPower = 39;
			flPenetrationDistance = 5000.0;
		}
		else if (IsAmmoType(iBulletType, BULLET_PLAYER_556MM) ||
			IsAmmoType(iBulletType, BULLET_PLAYER_556MM_BOX))
		{
			fPenetrationPower = 35;
			flPenetrationDistance = 4000.0;
		}
		else if (IsAmmoType(iBulletType, BULLET_PLAYER_338MAG))
		{
			fPenetrationPower = 45;
			flPenetrationDistance = 8000.0;
		}
		else if (IsAmmoType(iBulletType, BULLET_PLAYER_9MM))
		{
			fPenetrationPower = 21;
			flPenetrationDistance = 800.0;
		}
		else if (IsAmmoType(iBulletType, BULLET_PLAYER_BUCKSHOT))
		{
			fPenetrationPower = 0;
			flPenetrationDistance = 0.0;
		}
		else if (IsAmmoType(iBulletType, BULLET_PLAYER_45ACP))
		{
			fPenetrationPower = 15;
			flPenetrationDistance = 500.0;
		}
		else if (IsAmmoType(iBulletType, BULLET_PLAYER_357SIG))
		{
			fPenetrationPower = 25;
			flPenetrationDistance = 800.0;
		}
		else if (IsAmmoType(iBulletType, BULLET_PLAYER_57MM))
		{
			fPenetrationPower = 30;
			flPenetrationDistance = 2000.0;
		}
		else
		{
			// What kind of ammo is this?
			Assert(false);
			fPenetrationPower = 0;
			flPenetrationDistance = 0.0;
		}
	}*/

	centity* get_spec_player()
	{
		if (!this || !_ent_list || !offsets::obs_target) return nullptr;
		auto spec_handler = *(dword*)((dword)this + offsets::obs_target);
		if (spec_handler == 0x0 || spec_handler == 0xFFFFFFFF) return nullptr;
		return _ent_list->get_centity_from_handle(spec_handler);
	}

	const model_t* get_model()
	{
		if (!this || IsBadReadPtr(this, 0x10)) return nullptr;
		const auto renderable = this->get_clientrenderable();
		if (!renderable || IsBadReadPtr(renderable, sizeof(DWORD))) return nullptr;
		DWORD* rvt = *(DWORD**)renderable;
		if (!rvt || IsBadReadPtr(rvt, sizeof(DWORD) * 10)) return nullptr;
		return renderable->get_model();
	}

	int get_spec_mode()
	{
		if (!this || !offsets::obs_mode || IsBadReadPtr(this, 0x10)) return 0;
		return *(int*)((dword)this + offsets::obs_mode);
	}

	int get_move_type()
	{
		return get_movetype();
	}

	float get_flash_duration()
	{
		if (!this || !offsets::flash_duration || IsBadReadPtr(this, 0x10)) return 0.0f;
		return *(float*)((dword)this + offsets::flash_duration);
	}

	float get_flash_alpha()
	{
		if (!this || !offsets::flash_max_alpha || IsBadReadPtr(this, 0x10)) return 0.0f;
		return *(float*)((dword)this + offsets::flash_max_alpha);
	}
};

typedef struct
{
	int iBulletType;//CSS only
	int iPenetration;//CSS only
	int iDamage;
	float fMaxRange;
	float fRangeModifier;
	float fPenetrationPower;
	float fPenetrationDistance;//CSS only
} weaponinfo_t;

class cweapon
{
public:
	fileweaponinfo_t* get_data()
	{
		if (!this || !game::signatures::get_wpn_data) return nullptr;
		return game::signatures::get_wpn_data(this);
	}

	bool is_silenced()
	{
		if (!this || IsBadReadPtr(this, 0x10)) return false;
		
		if (this->get_weaponid() == weapon_usp && offsets::usp_silencer) return *(bool*)((dword)this + offsets::usp_silencer);
		else if (this->get_weaponid() == weapon_m4a1 && offsets::m4a1_silencer) return *(bool*)((dword)this + offsets::m4a1_silencer);

		return false;
	}

	float next_primary_attack()
	{
		if (!this || !offsets::next_prim_attack || this->get_weaponid() == weapon_none) return (float)INT_MAX;

		return *(float*)((dword)this + offsets::next_prim_attack);
	}

	float next_secondary_attack()
	{
		if (!this || !offsets::next_sec_attack || this->get_weaponid() == weapon_none) return (float)INT_MAX;

		return *(float*)((dword)this + offsets::next_sec_attack);
	}

	bool is_reloading()
	{
		if (!this || !offsets::in_reload) return false;
		return *(bool*)((dword)this + offsets::in_reload) != 0;
	}

	// TODO: ïåðåðàáîòàòü âñå ýòè is_%weapon_name% â îäèí get_type, à ëó÷øå íàéòè vfunc
	//
	//õç ÷òî ñ íàçâàíèåì, íî êàæäûé ðàç â íà÷àëå íåïîíÿòíûå ñèìâîëû (2-6 øòóê)
	// q??weapon_%name%
	//bool is_pistol(/*fileweaponinfo_t& p_data*/)
	/*{
		if (!this) return false;

		//auto name = global::wpn_data.szClassName;
		auto id = this->get_weaponid();

		//if (string(name).empty()) return false;

		return (id == weapon_glock || id == weapon_usp || id == weapon_deagle ||
				id == weapon_elites || id == weapon_fiveseven || id == weapon_p228);	

		//return (global::wpn_data.m_WeaponType == weapontype_pistol);
	}*/

	/*bool is_misc()
	{
		if (!this) return false;

		auto id = this->get_weaponid();

		return (id == weapon_c4 || id == weapon_smoke_grenade || id == weapon_flashbang || id == weapon_he_grenade || id == weapon_knife || id == weapon_none);
	}*/

	/*bool is_sniper()
	{
		if (!this) return false;

		auto id = this->get_weaponid();

		return (id == weapon_scout || id == weapon_awp || id == weapon_g3sg1 || id == weapon_sg550);
	}*/
	//
	//

	weap_type get_type()
	{
		if (!this || this->get_weaponid() == weapon_none) return weap_max;

		const auto id = this->get_weaponid();

		switch (id)
		{
		case weapon_glock: case weapon_usp: case weapon_deagle:
		case weapon_elites: case weapon_fiveseven: case weapon_p228:
			return weap_pistol;
		case weapon_scout: case weapon_awp: case weapon_g3sg1: case weapon_sg550:
			return weap_snip;
		case weapon_famas: case weapon_galil: case weapon_ak47: case weapon_m4a1: 
		case weapon_aug: case weapon_sg552: 
			return weap_rifle;
		case weapon_mac10: case weapon_tmp: case weapon_mp5: case weapon_ump: case weapon_p90:
			return weap_sub;
		case weapon_m3: case weapon_xm1014: 
			return weap_shot;
		case weapon_m249:
			return weap_heavy;
		default: return weap_misc;
		}

		return weap_max;
	}

	int get_clip1()
	{
		if (!this || !offsets::clip1 || this->get_weaponid() == weapon_none) return -1;

		return *(int*)((dword)this + offsets::clip1);
	}

	// ïîñêîëüêó wpndata åáíóòàÿ áóäåò òàê
	int get_maxclip1()
	{
		if (!this || this->get_weaponid() == weapon_none || this->get_type() == weap_misc) return -1;

		switch (this->get_weaponid())
		{
		case weapon_ak47: case weapon_m4a1: case weapon_elites:
		case weapon_aug: case weapon_sg550: case weapon_tmp:
		case weapon_mac10: case weapon_mp5:
			return 30;
		case weapon_ump: case weapon_famas: return 25;
		case weapon_galil: return 35;
		case weapon_m249: return 100;
		case weapon_g3sg1: case weapon_glock: case weapon_fiveseven: return 20;
		case weapon_awp: case weapon_scout: return 10;
		case weapon_sg552: return 30;
		case weapon_usp: return 12;
		case weapon_xm1014: case weapon_deagle: return 7;
		case weapon_m3: return 8;
		case weapon_p228: return 13;
		case weapon_p90: return 50;
		}

		return -1;
	}

	/*
	// start 195
	weaponid 365
	inaccuracy 376
	spread 377
	accuracypenalty 378
	*/
	int get_weaponid()
	{
		if (!this) return weapon_none;

		typedef int(__thiscall* get_weaponid_fn)(void*);
		//GetWeaponID_t GetWeaponIDFunction = (GetWeaponID_t)(this + 365);
		return vfunc< get_weaponid_fn >(this, 365)(this);

		//return ((GetWeaponID_t)(*(PDWORD)(*(PDWORD)(this) + WEAPONIDOFFSET)))(this);		
	}

	void update_acc_penalty()
	{
		if (!this) return;
		typedef void(__thiscall* update_acc_penalty_fn)(void*);
		vfunc< update_acc_penalty_fn >(this, 378)(this);
	}

	void update_accuracy_penalty()
	{
		update_acc_penalty();
	}

	float get_spread()
	{
		if (!this) return 0.f;
		typedef float(__thiscall* update_acc_penalty_fn)(void*);
		return vfunc< update_acc_penalty_fn >(this, 377)(this);
	}

	float get_inacc()
	{
		if (!this) return 0.f;
		typedef float(__thiscall* update_acc_penalty_fn)(void*);
		return vfunc< update_acc_penalty_fn >(this, 376)(this);
	}

	float get_cone()
	{
		return get_inacc();
	}

	string get_name()
	{
		if (!this) return "none";

		const auto id = this->get_weaponid();
		if (id <= 0 || id >= 30) return "none";

		return weapon_names[id];
	}
};

// iwebz kolo (c)
inline void get_weapon_info(int weaponid, bool silencer, weaponinfo_t& winfo)
{
	weaponinfo_t wiInfo = {};
	wiInfo.iBulletType = -1;
	wiInfo.iPenetration = 0;
	wiInfo.iDamage = 0;
	wiInfo.fMaxRange = 4096.0f;
	wiInfo.fRangeModifier = 0.90f;
	switch (weaponid)
	{
	case weapon_ak47:
	{
		wiInfo.iBulletType = 2;
		wiInfo.iPenetration = 2;
		wiInfo.iDamage = 36;
		wiInfo.fMaxRange = 8192.0f;
		wiInfo.fRangeModifier = 0.98f;
		break;
	}

	case weapon_aug:
	{
		wiInfo.iBulletType = 2;
		wiInfo.iPenetration = 2;
		wiInfo.iDamage = 32;
		wiInfo.fMaxRange = 8192.0f;
		wiInfo.fRangeModifier = 0.96f;
		break;
	}

	case weapon_awp:
	{
		wiInfo.iBulletType = 5;
		wiInfo.iPenetration = 3;
		wiInfo.iDamage = 115;
		wiInfo.fMaxRange = 8192.0f;
		wiInfo.fRangeModifier = 0.99f;
		break;
	}

	case weapon_deagle:
	{
		wiInfo.iBulletType = 1;
		wiInfo.iPenetration = 2;
		wiInfo.iDamage = 54;
		wiInfo.fMaxRange = 4096.0f;
		wiInfo.fRangeModifier = 0.81f;
		break;
	}

	case weapon_elites:
	{
		wiInfo.iBulletType = 6;
		wiInfo.iPenetration = 1;
		wiInfo.iDamage = 45;
		wiInfo.fMaxRange = 4096.0f;
		wiInfo.fRangeModifier = 0.75f;
		break;
	}

	case weapon_famas:
	{
		wiInfo.iBulletType = 3;
		wiInfo.iPenetration = 2;
		wiInfo.iDamage = 30;
		wiInfo.fMaxRange = 8192.0f;
		wiInfo.fRangeModifier = 0.96f;
		break;
	}

	case weapon_fiveseven:
	{
		wiInfo.iBulletType = 10;
		wiInfo.iPenetration = 1;
		wiInfo.iDamage = 25;
		wiInfo.fMaxRange = 4096.0f;
		wiInfo.fRangeModifier = 0.885f;
		break;
	}

	case weapon_g3sg1:
	{
		wiInfo.iBulletType = 2;
		wiInfo.iPenetration = 3;
		wiInfo.iDamage = 80;
		wiInfo.fMaxRange = 8192.0f;
		wiInfo.fRangeModifier = 0.98f;
		break;
	}

	case weapon_galil:
	{
		wiInfo.iBulletType = 3;
		wiInfo.iPenetration = 2;
		wiInfo.iDamage = 30;
		wiInfo.fMaxRange = 8192.0f;
		wiInfo.fRangeModifier = 0.98f;
		break;
	}

	case weapon_glock:
	{
		wiInfo.iBulletType = 6;
		wiInfo.iPenetration = 1;
		wiInfo.iDamage = 25;
		wiInfo.fMaxRange = 4096.0f;
		wiInfo.fRangeModifier = 0.75f;
		break;
	}

	case weapon_m249:
	{
		wiInfo.iBulletType = 4;
		wiInfo.iPenetration = 2;
		wiInfo.iDamage = 32;
		wiInfo.fMaxRange = 8192.0f;
		wiInfo.fRangeModifier = 0.97f;
		break;
	}

	case weapon_m4a1:
	{
		wiInfo.iBulletType = 3;
		wiInfo.iPenetration = 2;
		wiInfo.iDamage = 33;
		wiInfo.fMaxRange = 8192.0f;
		wiInfo.fRangeModifier = (silencer ? 0.95f : 0.97f);
		break;
	}

	case weapon_mac10:
	{
		wiInfo.iBulletType = 8;
		wiInfo.iPenetration = 1;
		wiInfo.iDamage = 29;
		wiInfo.fMaxRange = 4096.0f;
		wiInfo.fRangeModifier = 0.82f;
		break;
	}

	case weapon_mp5:
	{
		wiInfo.iBulletType = 6;
		wiInfo.iPenetration = 1;
		wiInfo.iDamage = 26;
		wiInfo.fMaxRange = 4096.0f;
		wiInfo.fRangeModifier = 0.84f;
		break;
	}

	case weapon_p228:
	{
		wiInfo.iBulletType = 9;
		wiInfo.iPenetration = 1;
		wiInfo.iDamage = 40;
		wiInfo.fMaxRange = 4096.0f;
		wiInfo.fRangeModifier = 0.8f;
		break;
	}

	case weapon_p90:
	{
		wiInfo.iBulletType = 10;
		wiInfo.iPenetration = 1;
		wiInfo.iDamage = 26;
		wiInfo.fMaxRange = 4096.0f;
		wiInfo.fRangeModifier = 0.84f;
		break;
	}

	case weapon_scout:
	{
		wiInfo.iBulletType = 2;
		wiInfo.iPenetration = 1;
		wiInfo.iDamage = 75;
		wiInfo.fMaxRange = 8192.0f;
		wiInfo.fRangeModifier = 0.98f;
		break;
	}

	case weapon_sg550:
	{
		wiInfo.iBulletType = 3;
		wiInfo.iPenetration = 2;
		wiInfo.iDamage = 70;
		wiInfo.fMaxRange = 8192.0f;
		wiInfo.fRangeModifier = 0.98f;
		break;
	}

	case weapon_sg552:
	{
		wiInfo.iBulletType = 3;
		wiInfo.iPenetration = 2;
		wiInfo.iDamage = 33;
		wiInfo.fMaxRange = 8192.0f;
		wiInfo.fRangeModifier = 0.955f;
		break;
	}

	case weapon_tmp:
	{
		wiInfo.iBulletType = 6;
		wiInfo.iPenetration = 1;
		wiInfo.iDamage = 26;
		wiInfo.fMaxRange = 4096.0f;
		wiInfo.fRangeModifier = 0.84f;
		break;
	}

	case weapon_ump:
	{
		wiInfo.iBulletType = 8;
		wiInfo.iPenetration = 1;
		wiInfo.iDamage = 30;
		wiInfo.fMaxRange = 4096.0f;
		wiInfo.fRangeModifier = 0.82f;
		break;
	}

	case weapon_usp:
	{
		wiInfo.iBulletType = 8;
		wiInfo.iPenetration = 1;
		wiInfo.fMaxRange = 4096.0f;
		wiInfo.fRangeModifier = 0.79f;
		wiInfo.iDamage = (silencer ? 30 : 34);
		break;
	}
	case weapon_xm1014:
	{
		wiInfo.iBulletType = 7;
		wiInfo.iPenetration = 1;
		wiInfo.iDamage = 22;
		wiInfo.fRangeModifier = 0.7f;
		wiInfo.fMaxRange = 3000.0f;
		break;
	}
	case weapon_m3:
	{
		wiInfo.iBulletType = 7;
		wiInfo.iPenetration = 1;
		wiInfo.iDamage = 26;
		wiInfo.fRangeModifier = 0.7f;
		wiInfo.fMaxRange = 3000.0f;
		break;
	}
	default:
	{
		break;
	}
	}

	float fPenDist = 0.0f;
	float fPenPow = 0.0f;

	// Exact CS:S v92 GetBulletTypeParameters table (avoids unsafe unguarded inline ASM)
	switch (wiInfo.iBulletType)
	{
	case 1:  fPenPow = 30.0f; fPenDist = 1000.0f; break; // .50 AE (Deagle)
	case 2:  fPenPow = 39.0f; fPenDist = 5000.0f; break; // 7.62mm (AK47/AUG/G3/Scout)
	case 3:  fPenPow = 35.0f; fPenDist = 4000.0f; break; // 5.56mm (M4/FAMAS/Galil/SG)
	case 4:  fPenPow = 35.0f; fPenDist = 4000.0f; break; // 5.56mm Box (M249)
	case 5:  fPenPow = 45.0f; fPenDist = 8000.0f; break; // .338 Mag (AWP)
	case 6:  fPenPow = 21.0f; fPenDist = 800.0f;  break; // 9mm (Glock/Elites/MP5/TMP)
	case 7:  fPenPow = 0.0f;  fPenDist = 0.0f;    break; // Buckshot (M3/XM1014)
	case 8:  fPenPow = 15.0f; fPenDist = 500.0f;  break; // .45 ACP (USP/MAC10/UMP)
	case 9:  fPenPow = 25.0f; fPenDist = 800.0f;  break; // .357 SIG (P228)
	case 10: fPenPow = 30.0f; fPenDist = 2000.0f; break; // 5.7mm (Five-SeveN/P90)
	default: fPenPow = 0.0f;  fPenDist = 0.0f;    break;
	}

	wiInfo.fPenetrationDistance = fPenDist;
	wiInfo.fPenetrationPower = fPenPow;

	winfo = wiInfo;
}

class cusercmd
{
public:
	/*cusercmd& operator =(const cusercmd& src)
	{
		if (this == &src)
			return *this;

		command_number = src.command_number;
		tick_count = src.tick_count;
		viewangles = src.viewangles;
		forwardmove = src.forwardmove;
		sidemove = src.sidemove;
		upmove = src.upmove;
		buttons = src.buttons;
		impulse = src.impulse;
		weaponselect = src.weaponselect;
		weaponsubtype = src.weaponsubtype;
		random_seed = src.random_seed;
		mousedx = src.mousedx;
		mousedy = src.mousedy;

		hasbeenpredicted = src.hasbeenpredicted;

		return *this;
	}

	cusercmd(const cusercmd& src)
	{
		*this = src;
	}*/

	CRC32_t GetChecksum(void) const
	{
		CRC32_t crc;

		CRC32_Init(&crc);
		CRC32_ProcessBuffer(&crc, &command_number, sizeof(command_number));
		CRC32_ProcessBuffer(&crc, &tick_count, sizeof(tick_count));
		CRC32_ProcessBuffer(&crc, &viewangles, sizeof(viewangles));
		CRC32_ProcessBuffer(&crc, &forwardmove, sizeof(forwardmove));
		CRC32_ProcessBuffer(&crc, &sidemove, sizeof(sidemove));
		CRC32_ProcessBuffer(&crc, &upmove, sizeof(upmove));
		CRC32_ProcessBuffer(&crc, &buttons, sizeof(buttons));
		CRC32_ProcessBuffer(&crc, &impulse, sizeof(impulse));
		CRC32_ProcessBuffer(&crc, &weaponselect, sizeof(weaponselect));
		CRC32_ProcessBuffer(&crc, &weaponsubtype, sizeof(weaponsubtype));
		CRC32_ProcessBuffer(&crc, &random_seed, sizeof(random_seed));
		CRC32_ProcessBuffer(&crc, &mousedx, sizeof(mousedx));
		CRC32_ProcessBuffer(&crc, &mousedy, sizeof(mousedy));
		CRC32_Final(&crc);

		return crc;
	}

	BYTE u1[4];

	// For matching server and client commands for debugging
	int		command_number;

	// the tick the client created this command
	int		tick_count;

	// Player instantaneous view angles.
	qangle	viewangles;
	// Intended velocities
	//	forward velocity.
	float	forwardmove;
	//  sideways velocity.
	float	sidemove;
	//  upward velocity.
	float	upmove;
	// Attack button states
	int		buttons;
	// Impulse command issued.
	byte    impulse;
	// Current weapon id
	int		weaponselect;
	int		weaponsubtype;

	int		random_seed;	// For shared random functions

	short	mousedx;		// mouse accum in x from create move
	short	mousedy;		// mouse accum in y from create move

	// Client only, tracks whether we've predicted this command at least once
	bool	hasbeenpredicted;
};

class c_verified_usercmd
{
public:
	cusercmd			m_cmd;
	unsigned long		m_crc;
};

/////////////////////////////////////////////////////////
//		   very big thanks to catalindragan22
//https://www.unknowncheats.me/forum/2648983-post198.html
class key_value
{
public:
	int m_iKeyName;
	char* m_sValue;
	wchar_t* m_wsValue;

	union
	{
		int m_iValue;
		float m_flValue;
		void* m_pValue;
		unsigned char m_Color[4];
	};

	char	m_iDataType;
	char	m_bHasEscapeSequences;
	char	m_bEvaluateConditionals;
	char	unused[1];

	key_value* m_pPeer;
	key_value* m_pSub;
	key_value* m_pChain;
};

class ifile_system;

class key_values
{
public:
	// Dùng allocator của engine (vstdlib!KeyValuesSystem->AllocKeyValuesMemory) để khớp heap khi engine free
	static void* alloc_keyvalue(size_t size)
	{
		typedef void*(__cdecl* kvsfn_t)();
		static kvsfn_t fn = (kvsfn_t)GetProcAddress(GetModuleHandleA("vstdlib.dll"), "KeyValuesSystem");
		if (fn)
		{
			void** ks = (void**)fn();
			if (ks)
			{
				void** vt = *(void***)ks;
				if (vt && vt[1])
				{
					typedef void*(__thiscall* allocfn_t)(void*, int);
					void* p = ((allocfn_t)vt[1])(ks, (int)size);
					if (p) { memset(p, 0, size); return p; }
				}
			}
		}
		return calloc(1, size);
	}

	static void free_keyvalue(void* p)
	{
		if (!p) return;
		typedef void*(__cdecl* kvsfn_t)();
		static kvsfn_t fn = (kvsfn_t)GetProcAddress(GetModuleHandleA("vstdlib.dll"), "KeyValuesSystem");
		if (fn)
		{
			void** ks = (void**)fn();
			if (ks)
			{
				void** vt = *(void***)ks;
				if (vt && vt[2])
				{
					typedef void(__thiscall* freefn_t)(void*, void*);
					((freefn_t)vt[2])(ks, p);
					return;
				}
			}
		}
		free(p);
	}

	static key_values* singleton()
	{
		static key_values* instance = new key_values;
		return instance;
	}

	bool load_from_buffer(key_value* key_valuez, char const* resource_name, const char* buffer, ifile_system* file_system = nullptr, const char* path_id = NULL)
	{
		if (!key_valuez || !resource_name || !buffer) return false;
		using originalfn = int(__thiscall*)(key_value*, const char*, const char*, ifile_system*, const char*);
		static originalfn load_from_the_buffer = (originalfn)memory::pattern("engine.dll", "55 8B EC 83 EC 38 53 8B 5D 0C"); // scan 1 lần duy nhất
		if (!load_from_the_buffer) return false;
		return load_from_the_buffer(key_valuez, resource_name, buffer, file_system, path_id);
	}

	key_value* initialize(key_value* key_valuez, char* name)
	{
		if (!key_valuez || !name) return nullptr;
		using originalfn = key_value * (__thiscall*)(key_value*, char*);
		static originalfn initialize = []() -> originalfn
		{
			uint64_t signature = memory::pattern("engine.dll", "FF 15 ? ? ? ? 83 C4 08 89 06 8B C6");
			if (!signature) return nullptr;
			return (originalfn)(signature - 0x42);
		}();
		if (!initialize) return nullptr;
		return initialize(key_valuez, name);
	}
};
/////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////
/////////////////////////////////////////////////////////