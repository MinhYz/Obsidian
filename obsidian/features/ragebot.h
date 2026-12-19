#pragma once
#include "../sdk/game_defs.h"
#include "../sdk/game_core.h"
#include "../core/settings.h"
#include "../core/state.h"
#include "../core/math_utils.h"
#include "autowall.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace rage
{
	inline unsigned int md5_pseudo_random(unsigned int nSeed)
	{
		// Lightweight deterministic RFC 1321 MD5 pseudo-random matching Source Engine cmd random_seed
		auto rotl = [](uint32_t x, uint32_t c) -> uint32_t { return (x << c) | (x >> (32 - c)); };
		static const uint32_t k[64] = {
			0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
			0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
			0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
			0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
			0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
			0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
			0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
			0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391
		};
		static const uint32_t s[64] = {
			7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
			5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,
			4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
			6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
		};
		uint32_t msg[16] = { 0 };
		msg[0] = nSeed;
		msg[1] = 0x00000080u;
		msg[14] = 32;
		uint32_t a0 = 0x67452301u, b0 = 0xefcdab89u, c0 = 0x98badcfeu, d0 = 0x10325476u;
		uint32_t a = a0, b = b0, c = c0, d = d0;
		for (uint32_t i = 0; i < 64; i++)
		{
			uint32_t f, g;
			if (i < 16)      { f = (b & c) | ((~b) & d); g = i; }
			else if (i < 32) { f = (d & b) | ((~d) & c); g = (5 * i + 1) & 15; }
			else if (i < 48) { f = b ^ c ^ d;            g = (3 * i + 5) & 15; }
			else             { f = c ^ (b | (~d));       g = (7 * i) & 15; }
			uint32_t tmp = d; d = c; c = b;
			b = b + rotl(a + f + k[i] + msg[g], s[i]);
			a = tmp;
		}
		b0 += b;
		return (unsigned int)(b0 & 0x7FFFFFFFu);
	}

	inline bool can_shoot(cweapon* w)
	{
		if (!w || w->get_clip1() <= 0) return false;
		int id = w->get_weaponid();
		if (id == weapon_none || id == weapon_knife || id == weapon_c4 ||
			id == weapon_he_grenade || id == weapon_flashbang || id == weapon_smoke_grenade)
			return false;
		return w->next_primary_attack() <= global::curtime;
	}

	inline float get_lerp_time()
	{
		if (!_cvar) return 0.03f;
		auto c_interp = _cvar->find_var("cl_interp");
		auto c_ratio = _cvar->find_var("cl_interp_ratio");
		auto c_upd = _cvar->find_var("cl_updaterate");
		float interp = c_interp ? c_interp->m_fValue : 0.015f;
		float ratio = c_ratio ? c_ratio->m_fValue : 1.0f;
		float upd = (c_upd && c_upd->m_fValue > 1.0f) ? c_upd->m_fValue : 66.0f;
		return max(interp, ratio / upd);
	}

	inline void normalize_angles(Vector& angles)
	{
		if (!std::isfinite(angles.x)) angles.x = 0.0f;
		if (!std::isfinite(angles.y)) angles.y = 0.0f;
		angles.x = max(-89.0f, min(89.0f, angles.x));
		angles.y = remainderf(angles.y, 360.0f);
		angles.z = 0.0f;
	}

	inline void fix_movement(cusercmd* cmd, Vector old_angles)
	{
		if (!cmd) return;

		Vector forward, right, up;
		AngleVectors(old_angles, &forward, &right, &up);
		forward.z = 0.f; right.z = 0.f;
		VectorNormalize(forward); VectorNormalize(right);

		Vector fwd_new, right_new, up_new;
		AngleVectors(cmd->viewangles, &fwd_new, &right_new, &up_new);
		fwd_new.z = 0.f; right_new.z = 0.f;
		VectorNormalize(fwd_new); VectorNormalize(right_new);

		Vector wish_dir = (forward * cmd->forwardmove) + (right * cmd->sidemove);
		float fwd_scale = (fwd_new.x * fwd_new.x + fwd_new.y * fwd_new.y);
		float right_scale = (right_new.x * right_new.x + right_new.y * right_new.y);

		if (fwd_scale > 0.0001f)
			cmd->forwardmove = (wish_dir.x * fwd_new.x + wish_dir.y * fwd_new.y) / fwd_scale;
		if (right_scale > 0.0001f)
			cmd->sidemove = (wish_dir.x * right_new.x + wish_dir.y * right_new.y) / right_scale;

		cmd->forwardmove = (cmd->forwardmove < -450.0f) ? -450.0f : ((cmd->forwardmove > 450.0f) ? 450.0f : cmd->forwardmove);
		cmd->sidemove = (cmd->sidemove < -450.0f) ? -450.0f : ((cmd->sidemove > 450.0f) ? 450.0f : cmd->sidemove);
	}

	inline void autostop(cusercmd* cmd, Vector orig_angles)
	{
		if (!cmd || !global::local || !global::local->valid()) return;

		// Only autostop when on ground, do not kill mid-air bunnyhopping speed
		if (!(global::local->get_flags() & FL_ONGROUND)) return;

		cvector vel = global::local->get_velocity();
		float speed = vel.Length2D();

		if (speed > 15.0f)
		{
			qangle move_ang;
			VectorAngles(vel * -1.0f, move_ang);
			move_ang.y = orig_angles.y - move_ang.y;

			Vector forward;
			AngleVectors(move_ang, &forward, nullptr, nullptr);
			Vector stop_dir = forward * 450.0f;

			cmd->forwardmove = (stop_dir.x < -450.0f) ? -450.0f : ((stop_dir.x > 450.0f) ? 450.0f : stop_dir.x);
			cmd->sidemove = (stop_dir.y < -450.0f) ? -450.0f : ((stop_dir.y > 450.0f) ? 450.0f : stop_dir.y);
		}
		else
		{
			cmd->forwardmove = 0.0f;
			cmd->sidemove = 0.0f;
		}
	}

	inline void apply_nospread_norecoil(cusercmd* pCmd, centity* pLocal)
	{
		if (!pCmd || !pLocal || !pLocal->valid()) return;

		auto pWeapon = pLocal->get_weapon();
		if (!can_shoot(pWeapon)) return;

		if (!(pCmd->buttons & IN_ATTACK)) return;

		qangle currentAngles = pCmd->viewangles;

		// 1. NO RECOIL (gated by settings so disabling NoRecoil actually works)
		if (sets->rage.no_recoil || sets->misc.norecoil || sets->legit.aim.norecoil)
		{
			qangle punchAngle = pLocal->get_punch();
			currentAngles.x -= punchAngle.x * 2.0f;
			currentAngles.y -= punchAngle.y * 2.0f;
			currentAngles.z = 0.0f;
		}

		// 2. NO SPREAD (compute deterministic MD5 random_seed when engine hasn't populated it yet)
		if (sets->rage.no_spread)
		{
			int raw_seed = pCmd->random_seed != 0 ? pCmd->random_seed : (int)md5_pseudo_random((unsigned int)pCmd->command_number);
			int seed = (raw_seed & 255) + 1;
			RandomSeed(seed);

			float x = RandomFloat(-0.5f, 0.5f) + RandomFloat(-0.5f, 0.5f);
			float y = RandomFloat(-0.5f, 0.5f) + RandomFloat(-0.5f, 0.5f);

			float flSpread = pWeapon->get_spread() + pWeapon->get_cone();
			if (flSpread > 0.0001f)
			{
				Vector forward, right, up;
				AngleVectors(currentAngles, &forward, &right, &up);

				Vector spreadDir = forward + (right * (-x * flSpread)) + (up * (-y * flSpread));
				VectorNormalize(spreadDir);

				qangle compensatedAngles;
				VectorAngles(spreadDir, compensatedAngles);
				currentAngles = compensatedAngles;
			}
		}

		normalize_angles(currentAngles);
		pCmd->viewangles = currentAngles;
	}

	inline void standalone_rcs()
	{
		apply_nospread_norecoil(global::cmd, global::local);
	}

	inline bool magic_bullet(Vector orig_angles)
	{
		if (!sets->rage.enabled && !sets->rage.magic_bullet)
			return false;

		if (!global::cmd || !global::local || !global::local->valid() || !_ent_list || !_engine)
			return false;

		if (global::cmd->buttons & IN_RELOAD)
			return false;

		auto weapon = global::local->get_weapon();
		if (!can_shoot(weapon))
			return false;

		int weap_id = weapon->get_weaponid();

		// Auto-Scope for Snipers (respect sets->rage.autoscope toggle)
		if (sets->rage.autoscope && weapon->get_type() == weap_snip && !global::local->is_scoped())
		{
			global::cmd->buttons |= IN_ATTACK2;
			return false;
		}

		bool is_attacking = (global::cmd->buttons & IN_ATTACK) != 0;
		if (!is_attacking && !sets->rage.autoshoot)
			return false;

		cvector local_eye = global::local->get_eye_pos();
		if (local_eye.IsZero()) return false;

		int max_clients = _engine->get_max_clients();

		centity* best_target = nullptr;
		cvector best_target_pos(0, 0, 0);
		float best_priority = -999999.0f;

		weaponinfo_t winfo = {};
		get_weapon_info(weap_id, weapon->is_silenced(), winfo);

		float min_dmg_vis = sets->rage.min_damage_visible > 0.0f ? sets->rage.min_damage_visible : 1.0f;
		float min_dmg_aw = sets->rage.min_damage_autowall > 0.0f ? sets->rage.min_damage_autowall : 1.0f;

		for (int i = 1; i <= max_clients; i++)
		{
			if (i == global::local_id) continue;
			centity* enemy = _ent_list->get_centity(i);
			if (!enemy || IsBadReadPtr(enemy, sizeof(centity)) || !enemy->valid() || enemy->is_dormant()) continue;
			if (!sets->rage.friends && enemy->get_team() == global::local->get_team()) continue;

			matrix3x4_t matrix[128];
			if (!enemy->get_hitbox_matrix(matrix, global::curtime)) continue;

			struct HitboxCandidate {
				cvector pos;
				int hitgroup;
				float score_bonus;
			};

			std::vector<HitboxCandidate> candidates;

			bool force_baim = (sets->rage.body_aim_mode == 2);
			if (!force_baim)
			{
				cvector head_center = enemy->get_hitbox(hitbox_head, matrix);
				if (!head_center.IsZero())
				{
					candidates.push_back({ head_center, hg_head, 200.0f });
					candidates.push_back({ head_center + cvector(0, 0, 2.8f), hg_head, 180.0f });
					candidates.push_back({ head_center + cvector(0, 0, -1.6f), hg_head, 170.0f });
					candidates.push_back({ head_center + cvector(1.6f, 0, 0), hg_head, 150.0f });
					candidates.push_back({ head_center + cvector(-1.6f, 0, 0), hg_head, 150.0f });
					candidates.push_back({ head_center + cvector(0, 1.6f, 0), hg_head, 150.0f });
					candidates.push_back({ head_center + cvector(0, -1.6f, 0), hg_head, 150.0f });
				}
				cvector neck = enemy->get_hitbox(hitbox_neck, matrix);
				if (!neck.IsZero()) candidates.push_back({ neck, hg_head, 130.0f });
			}

			if (sets->rage.hitbox[1] || sets->rage.hitbox[2] || sets->rage.body_aim_mode > 0)
			{
				float baim_bonus = (sets->rage.body_aim_mode >= 1) ? 240.0f : 60.0f;
				cvector upper_chest = enemy->get_hitbox(hitbox_upper_chest, matrix);
				if (!upper_chest.IsZero()) candidates.push_back({ upper_chest, hg_chest, baim_bonus });

				cvector chest = enemy->get_hitbox(hitbox_chest, matrix);
				if (!chest.IsZero()) candidates.push_back({ chest, hg_chest, baim_bonus - 10.0f });

				cvector stomach = enemy->get_hitbox(hitbox_stomach, matrix);
				if (!stomach.IsZero()) candidates.push_back({ stomach, hg_stomach, baim_bonus + 10.0f });

				cvector pelvis = enemy->get_hitbox(hitbox_pelvis, matrix);
				if (!pelvis.IsZero()) candidates.push_back({ pelvis, hg_stomach, baim_bonus - 20.0f });
			}

			float enemy_hp = (float)enemy->get_hp();
			cvector found_target_pos(0, 0, 0);
			float found_score = -999999.0f;

			for (const auto& cand : candidates)
			{
				bool vis = is_visible(enemy, cand.pos);
				float dmg = 0.0f;
				if (vis)
				{
					dmg = (float)winfo.iDamage;
					autowall::scale_damage_target(cand.hitgroup, dmg, enemy, autowall::get_armor_ratio(weap_id));
					if (dmg < min_dmg_vis && dmg < enemy_hp) continue;
				}
				else if (sets->rage.autowall)
				{
					dmg = autowall::get_damage(winfo, local_eye, cand.pos, enemy, cand.hitgroup, weap_id);
					if (dmg < min_dmg_aw && dmg < enemy_hp) continue;
				}
				else
				{
					continue;
				}

				// Pick highest damage + hitbox priority (plus lethal bonus) instead of breaking on 1 HP
				float lethal_bonus = (dmg >= enemy_hp) ? 500.0f : 0.0f;
				float score = cand.score_bonus + dmg * 2.5f + lethal_bonus + (vis ? 120.0f : 0.0f);
				if (score > found_score)
				{
					found_score = score;
					found_target_pos = cand.pos;
				}
			}

			if (found_target_pos.IsZero()) continue;

			float dist = (found_target_pos - local_eye).Length();
			float priority = found_score - (dist * 0.15f) - (enemy_hp * 1.5f);

			if (priority > best_priority)
			{
				best_priority = priority;
				best_target = enemy;
				best_target_pos = found_target_pos;
			}
		}

		if (best_target && !best_target_pos.IsZero())
		{
			qangle aim_angle = calc_angle(local_eye, best_target_pos);
			normalize_angles(aim_angle);

			global::cmd->viewangles = aim_angle;
			global::cmd->buttons |= IN_ATTACK;

			// Lag compensation backtrack tick count using real cvar lerp
			float sim_time = best_target->get_simulation_time();
			if (sim_time > 0.0f && _globals && _globals->interval_per_tick > 0.0f)
			{
				float lerp = get_lerp_time();
				global::cmd->tick_count = (int)(0.5f + (sim_time + lerp) / _globals->interval_per_tick);
			}

			if (sets->rage.autostop)
			{
				autostop(global::cmd, orig_angles);
			}

			apply_nospread_norecoil(global::cmd, global::local);
			global::last_sent_angles = global::cmd->viewangles;
			return true;
		}

		return false;
	}

	inline void norecoil()
	{
		if ((!sets->misc.norecoil && !sets->legit.aim.norecoil) || !global::local || !global::cmd) return;
		if (global::cmd->buttons & IN_ATTACK)
		{
			qangle punch = global::local->get_punch();
			global::cmd->viewangles.x -= punch.x * 2.0f;
			global::cmd->viewangles.y -= punch.y * 2.0f;
		}
	}

	inline void anti_aim()
	{
		if (!sets->rage.anti_aim && !sets->rage.spinbot && sets->rage.pitch_aa == 0 && sets->rage.yaw_aa == 0)
			return;

		if (!global::cmd || !global::local || !global::local->valid())
			return;

		if (global::cmd->buttons & IN_ATTACK)
			return;

		// 1. Pitch Anti-Aim
		if (sets->rage.pitch_aa == 1) // Down / Emotion (89°)
			global::cmd->viewangles.x = 89.0f;
		else if (sets->rage.pitch_aa == 2) // Up (-89°)
			global::cmd->viewangles.x = -89.0f;
		else if (sets->rage.pitch_aa == 3) // Zero (0°)
			global::cmd->viewangles.x = 0.0f;

		// 2. Yaw Anti-Aim (1: Backwards 180°, 2: Spinbot 360°, 3: Jitter ±90°, 4: Sideways 90°)
		static float spin_angle = 0.0f;

		if (sets->rage.yaw_aa == 1) // Backward (180°)
		{
			global::cmd->viewangles.y += 180.0f;
		}
		else if (sets->rage.yaw_aa == 2 || sets->rage.spinbot) // Spinbot (Continuous 360° rotation)
		{
			float speed = sets->rage.spin_speed > 0.f ? sets->rage.spin_speed : 25.0f;
			spin_angle += speed;
			if (spin_angle > 180.0f) spin_angle -= 360.0f;
			if (spin_angle < -180.0f) spin_angle += 360.0f;
			global::cmd->viewangles.y = spin_angle;
		}
		else if (sets->rage.yaw_aa == 3) // Jitter
		{
			static bool jitter_flip = false;
			jitter_flip = !jitter_flip;
			global::cmd->viewangles.y += jitter_flip ? 90.0f : -90.0f;
		}
		else if (sets->rage.yaw_aa == 4) // Sideways (90°)
		{
			global::cmd->viewangles.y += 90.0f;
		}

		normalize_angles(global::cmd->viewangles);
	}

	namespace aimbot
	{
		inline int best_id = -1;
		inline float best_fov = 180.f;
		
		inline void start()
		{

		}

		inline void loop(int id, centity* entity)
		{

		}

		inline void end()
		{

		}
	}
}