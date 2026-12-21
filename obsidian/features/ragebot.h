#pragma once
#include "../sdk/game_defs.h"
#include "../sdk/game_core.h"
#include "../core/settings.h"
#include "../core/state.h"
#include "../core/math_utils.h"
#include "autowall.h"
#include "backtrack.h"
#include "../core/utilities.h"
#include "../sdk/network.h"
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

	// ===== CS:S spread prediction (khớp vstdlib ran1 + FX_FireBullets / CSBaseGunFire) =====
	// Bản sao CUniformRandomStream của Source (set_seed + generate), KHÔNG đụng RNG toàn cục của game.
	struct cs_rng
	{
		static constexpr int IA = 16807;
		static constexpr int IM = 2147483647;
		static constexpr int IQ = 127773;
		static constexpr int IR = 2836;
		static constexpr int NTAB = 32;
		static constexpr int NDIV = (1 + (IM - 1) / NTAB);

		int idum = 0;
		int iy = 0;
		int iv[NTAB] = {};

		void set_seed(int seed)
		{
			idum = (seed < 0) ? seed : -seed;
			iy = 0;
		}

		int gen()
		{
			if (idum <= 0 || !iy)
			{
				if (-idum < 1) idum = 1;
				else idum = -idum;
				for (int j = NTAB + 7; j >= 0; j--)
				{
					int k = idum / IQ;
					idum = IA * (idum - k * IQ) - IR * k;
					if (idum < 0) idum += IM;
					if (j < NTAB) iv[j] = idum;
				}
				iy = iv[0];
			}
			int k = idum / IQ;
			idum = IA * (idum - k * IQ) - IR * k;
			if (idum < 0) idum += IM;
			int j = iy / NDIV;
			if (j >= NTAB || j < 0) j &= NTAB - 1;
			iy = iv[j];
			iv[j] = idum;
			return iy;
		}

		float random_float(float lo, float hi)
		{
			const float RNMX = 1.0f - 1.2e-7f;
			float fl = (1.0f / (float)IM) * (float)gen();
			if (fl > RNMX) fl = RNMX;
			return fl * (hi - lo) + lo;
		}
	};

	// Tái tạo đúng 4 lần RandomFloat trong FX_FireBullets:
	//   iSeed = (cmd->random_seed & 255); iSeed++ (trong FX_FireBullets) -> RandomSeed(iSeed)
	//   theta0 = RandomFloat(0, 2pi); r0 = RandomFloat(0, inacc); theta1 = RandomFloat(0, 2pi); r1 = RandomFloat(0, spread)
	//   x = r0*cos(theta0) + r1*cos(theta1); y = r0*sin(theta0) + r1*sin(theta1)
	// Bullet hướng = forward + x*right + y*up (đơn vị tan góc), tính từ vAngles = cmd->viewangles + 2*punch.
	inline void compute_spread_offset(cusercmd* cmd, float inacc, float spread, float& out_x, float& out_y)
	{
		out_x = 0.0f;
		out_y = 0.0f;
		if (!cmd || (inacc <= 0.0f && spread <= 0.0f)) return;
		const int raw_seed = cmd->random_seed != 0 ? cmd->random_seed : (int)md5_pseudo_random((unsigned int)cmd->command_number);
		cs_rng rng;
		rng.set_seed((raw_seed & 255) + 1);
		const float two_pi = 6.28318530718f;
		const float theta0 = rng.random_float(0.0f, two_pi);
		const float radius0 = rng.random_float(0.0f, inacc);
		const float theta1 = rng.random_float(0.0f, two_pi);
		const float radius1 = rng.random_float(0.0f, spread);
		out_x = radius0 * cosf(theta0) + radius1 * cosf(theta1);
		out_y = radius0 * sinf(theta0) + radius1 * sinf(theta1);
	}

	// Bù spread: xoay cmd->viewangles ngược lại đúng vector (x,y) để forward + x*right + y*up trùng hướng aim.
	// Iterate 2 lần vì right/up phụ thuộc góc sau khi bù (hội tụ ngay lần 1, sai số O(x^3)).
	inline void apply_spread_compensation(qangle& angles, cusercmd* cmd, cweapon* weapon, centity* local)
	{
		if (!cmd || !weapon || !local) return;
		float inacc = 0.0f, spread = 0.0f;
		get_predicted_accuracy(local, cmd, weapon, inacc, spread);
		if (!std::isfinite(inacc) || !std::isfinite(spread)) return;
		// Chặn giá trị bất thường (vfunc lỗi / weapon chưa sẵn sàng) để không phá aim
		inacc = max(0.0f, min(inacc, 0.25f));
		spread = max(0.0f, min(spread, 0.25f));
		float x = 0.0f, y = 0.0f;
		compute_spread_offset(cmd, inacc, spread, x, y);
		if (!std::isfinite(x) || !std::isfinite(y)) return;
		if (fabsf(x) + fabsf(y) < 1e-6f) return;

		Vector desired;
		AngleVectors(angles, &desired, nullptr, nullptr);
		Vector solved = angles;
		for (int it = 0; it < 2; it++)
		{
			Vector f, r, u;
			AngleVectors(solved, &f, &r, &u);
			Vector w = desired - r * x - u * y;
			if (VectorNormalize(w) < 1e-4f) return;
			VectorAngles(w, solved);
		}
		angles = solved;
	}

	inline bool is_gun_weapon(cweapon* w)
	{
		if (!w) return false;
		int id = w->get_weaponid();
		return !(id == weapon_none || id == weapon_knife || id == weapon_c4 ||
			id == weapon_he_grenade || id == weapon_flashbang || id == weapon_smoke_grenade);
	}

	// Chỉ dùng để quyết định có bấm IN_ATTACK (autoshoot) — KHÔNG dùng để chặn tìm target / RCS.
	inline bool can_shoot(cweapon* w)
	{
		if (!w || w->get_clip1() <= 0 || !is_gun_weapon(w)) return false;
		if (w->is_reloading()) return false;
		float tol = (_globals && _globals->interval_per_tick > 0.0005f) ? _globals->interval_per_tick * 0.5f : 0.008f;
		float now = global::curtime + tol;
		// m_flNextAttack của local player (server sẽ từ chối IN_ATTACK nếu còn cooldown)
		if (global::local && global::local->valid() && global::local->get_next_attack() > now)
			return false;
		return w->next_primary_attack() <= now;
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

		// Scale đồng đều vector (giữ đúng hướng chéo 45°) thay vì clamp từng trục
		float max_comp = max(fabsf(cmd->forwardmove), fabsf(cmd->sidemove));
		if (max_comp > 450.0f)
		{
			float scale = 450.0f / max_comp;
			cmd->forwardmove *= scale;
			cmd->sidemove *= scale;
		}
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
		if (!pWeapon || !is_gun_weapon(pWeapon) || pWeapon->get_clip1() <= 0) return;

		if (!(pCmd->buttons & IN_ATTACK)) return;

		qangle currentAngles = pCmd->viewangles;

		// 1. NO RECOIL — chỉ khi feature tương ứng thực sự bật, tránh trừ recoil 2 lần
		bool rage_rc = sets->rage.enabled && sets->rage.no_recoil;
		bool misc_rc = sets->misc.norecoil;
		bool legit_rc = sets->legit.aim.norecoil && !global::legit_rcs_applied &&
			(sets->legit.aim.standalone_rcs || !sets->legit.enabled);
		if (rage_rc || misc_rc || legit_rc)
		{
			qangle punchAngle = pLocal->get_punch();
			currentAngles.x -= punchAngle.x * 2.0f;
			currentAngles.y -= punchAngle.y * 2.0f;
			currentAngles.z = 0.0f;
		}

		// 2. NO SPREAD: bù đúng vector spread của phát bắn này (theo seed + inaccuracy/spread dự đoán)
		//    để forward + x*right + y*up của server trùng hướng đang ngắm — bắn trúng cả khi đang chạy.
		if (sets->rage.enabled && sets->rage.no_spread)
			apply_spread_compensation(currentAngles, pCmd, pWeapon, pLocal);

		normalize_angles(currentAngles);
		pCmd->viewangles = currentAngles;
	}

	inline void standalone_rcs()
	{
		apply_nospread_norecoil(global::cmd, global::local);
	}

	inline bool magic_bullet(Vector orig_angles)
	{
		if (!sets->rage.enabled)
			return false;

		if (!global::cmd || !global::local || !global::local->valid() || !_ent_list || !_engine)
			return false;

		if (global::cmd->buttons & IN_RELOAD)
			return false;

		auto weapon = global::local->get_weapon();
		// Chỉ cần có súng + còn đạn để aim; việc bấm cò (autoshoot) mới cần can_shoot()
		if (!weapon || !is_gun_weapon(weapon) || weapon->get_clip1() <= 0)
			return false;

		int weap_id = weapon->get_weaponid();

		// Per-weapon profile overrides (local only)
		bool hb_head_on = sets->rage.hitbox[0] != 0;
		bool hb_chest_on = sets->rage.hitbox[1] != 0;
		bool hb_stom_on = sets->rage.hitbox[2] != 0;
		bool hb_arm_on = sets->rage.hitbox[3] != 0;
		bool hb_leg_on = sets->rage.hitbox[4] != 0;
		int baim_mode_local = sets->rage.body_aim_mode;
		bool want_autoscope = sets->rage.autoscope;
		const bool wpn_is_sniper = weapon->get_type() == weap_snip;
		if (sets->rage.per_weapon)
		{
			if (wpn_is_sniper)
			{
				hb_head_on = true;
				hb_chest_on = hb_chest_on;
				hb_arm_on = false;
				hb_leg_on = false;
				want_autoscope = true;
			}
			else if (weapon->get_type() == weap_pistol)
			{
				if (!hb_head_on && !hb_chest_on) hb_chest_on = true;
			}
			else if (weapon->get_type() == weap_sub || weapon->get_type() == weap_rifle)
			{
				if (!hb_head_on && !hb_chest_on && !hb_stom_on) hb_chest_on = true;
			}
		}
		const float mp_ratio = max(0.0f, min(1.0f, sets->rage.multipoint * 0.01f));
		const float safe_hitchance = sets->rage.safe_point ? max(sets->rage.hitchance, 95.0f) : sets->rage.hitchance;

		// Auto-Scope for Snipers có cooldown ~0.3s để tránh spam IN_ATTACK2 gây zoom qua lại
		static float next_scope_time = 0.0f;
		static float last_scope_curtime = 0.0f;
		if (global::curtime < last_scope_curtime) next_scope_time = 0.0f; // map change -> curtime reset
		last_scope_curtime = global::curtime;
		if (want_autoscope && weapon->get_type() == weap_snip && !global::local->is_scoped())
		{
			if (global::curtime >= next_scope_time)
			{
				global::cmd->buttons |= IN_ATTACK2;
				next_scope_time = global::curtime + 0.30f;
			}
			return false;
		}

		bool is_attacking = (global::cmd->buttons & IN_ATTACK) != 0;
		if (!is_attacking && !sets->rage.autoshoot)
			return false;

		// Dùng đúng eye position hiện tại (khớp origin server dùng để bắn/autowall).
		// Không predict 1 tick nữa vì sẽ lệch hướng bắn, đặc biệt khi wallbang.
		cvector local_eye = global::local->get_eye_pos();
		if (local_eye.IsZero()) return false;

		int max_clients = _engine->get_max_clients();

		centity* best_target = nullptr;
		cvector best_target_pos(0, 0, 0);
		float best_priority = -999999.0f;
		int best_target_tick = -1;

		weaponinfo_t winfo = {};
		get_weapon_info(weap_id, weapon->is_silenced(), winfo);

		float min_dmg_vis = sets->rage.min_damage_visible > 0.0f ? sets->rage.min_damage_visible : 1.0f;
		float min_dmg_aw = sets->rage.min_damage_autowall > 0.0f ? sets->rage.min_damage_autowall : 1.0f;

		if (max_clients > 64) max_clients = 64;
		for (int i = 1; i <= max_clients; i++)
		{
			if (i == global::local_id) continue;
			centity* enemy = _ent_list->get_centity(i);
			if (!enemy || IsBadReadPtr(enemy, sizeof(centity)) || !enemy->valid() || enemy->is_dormant()) continue;
			if (enemy->get_team() == global::local->get_team()) continue; // never target teammates

			resolver::update_state(i, enemy);
			matrix3x4_t matrix[128];
			if (!enemy->get_hitbox_matrix(matrix, global::curtime)) continue;

			// ===== HvH Phase 1: Resolver / Bruteforce yaw =====
			if (sets->rage.resolver_mode != 0)
			{
				resolver::state_t& rst = resolver::states[i];
				qangle eye = resolver::get_eye_angles(enemy);
				cvector eorg = enemy->get_origin();
				float base_delta = resolver::yaw_norm(rst.last_valid_yaw - eye.y);
				float face_delta = resolver::yaw_norm(calc_angle(eorg, local_eye).y - eye.y);
				float chosen_delta = 0.0f;
				bool use_brute = (sets->rage.resolver_mode == 2) || (sets->rage.resolver_mode == 3 && rst.aa_detected);
				if (sets->rage.resolver_mode == 1)
				{
					if (fabsf(base_delta) > 4.0f) chosen_delta = base_delta;
				}
				else if (use_brute)
				{
					float deltas[12]; int nd = 0;
					deltas[nd++] = 0.0f;
					if (fabsf(base_delta) > 4.0f) deltas[nd++] = base_delta;
					deltas[nd++] = face_delta;
					deltas[nd++] = resolver::yaw_norm(face_delta + 180.0f);
					const float bf[] = { 29.f, -29.f, 58.f, -58.f, 90.f, -90.f, 180.f };
					for (float d : bf) if (nd < 12) deltas[nd++] = d;

					matrix3x4_t tmp[128];
					float best_score = -1.0f, best_delta = 0.0f;
					for (int di = 0; di < nd; di++)
					{
						float d = deltas[di];
						memcpy(tmp, matrix, sizeof(tmp));
						resolver::rotate_matrix_yaw(tmp, 128, eorg, d);
						float ds = -fabsf(d) * 0.08f;
						auto test_pt = [&](const cvector& p, int hg)
						{
							if (p.IsZero()) return;
							bool vis = is_visible(enemy, p);
							float dmg = 0.0f;
							if (vis)
							{
								dmg = (float)winfo.iDamage;
								if (dmg <= 0.0f) dmg = 20.0f;
								autowall::scale_damage_target(hg, dmg, enemy, autowall::get_armor_ratio(weap_id));
							}
							else if (sets->rage.autowall)
								dmg = autowall::get_damage(winfo, local_eye, p, enemy, hg, weap_id);
							else
								return;
							float sc = dmg * 2.5f + (vis ? 150.0f : 0.0f) + (hg == hg_head ? 60.0f : 0.0f);
							if (sc > ds) ds = sc;
						};
						centity::studiohitbox_t hbs[64];
						int nhb = enemy->get_studio_hitboxes(tmp, hbs, 64);
						if (nhb > 0)
						{
							for (int hi = 0; hi < nhb; hi++)
							{
								int hg = hbs[hi].group;
								if (hg == hg_head || hg == hg_chest || hg == hg_stomach)
									test_pt(hbs[hi].center, hg);
							}
						}
						else
						{
							test_pt(enemy->get_hitbox(hitbox_head, tmp), hg_head);
							test_pt(enemy->get_hitbox(hitbox_chest, tmp), hg_chest);
							test_pt(enemy->get_hitbox(hitbox_stomach, tmp), hg_stomach);
						}
						if (ds > best_score) { best_score = ds; best_delta = d; }
					}
					chosen_delta = best_score > 0.0f ? best_delta : 0.0f;
				}
				else if (sets->rage.resolver_mode == 3 && fabsf(base_delta) > 4.0f)
				{
					chosen_delta = base_delta;
				}
				if (fabsf(chosen_delta) > 0.05f)
					resolver::rotate_matrix_yaw(matrix, 128, eorg, chosen_delta);
				rst.resolved_delta = chosen_delta;
			}

			struct HitboxCandidate {
				cvector pos;
				int hitgroup;
				float score_bonus;
				int tick = -1;
			};

			std::vector<HitboxCandidate> candidates;

			bool force_baim = (baim_mode_local == 2);
			bool used_studio_hitboxes = false;

			// #25: ưu tiên hitbox thật từ studiohdr_t / mstudiobbox_t (đúng cho model custom)
			{
				const size_t cand_before = candidates.size();
				centity::studiohitbox_t hbs[64];
				int nhb = enemy->get_studio_hitboxes(matrix, hbs, 64);
				if (nhb > 0)
				{
					for (int hi = 0; hi < nhb; hi++)
					{
						const centity::studiohitbox_t& hb = hbs[hi];
						int hg = hb.group; // 1=head,2=chest,3=stomach,4/5=arms,6/7=legs
						bool allow = false;
						float bonus = 0.0f;
						if (hg == hg_head)
						{
							allow = (!force_baim && hb_head_on);
							bonus = 200.0f;
						}
						else if (hg == hg_chest)
						{
							allow = (hb_chest_on || baim_mode_local > 0);
							bonus = (baim_mode_local >= 1) ? 240.0f : 70.0f;
						}
						else if (hg == hg_stomach)
						{
							allow = (hb_stom_on || baim_mode_local > 0);
							bonus = (baim_mode_local >= 1) ? 240.0f : 65.0f;
						}
						else if (hg == hg_leftarm || hg == hg_rightarm)
						{
							allow = hb_arm_on;
							bonus = 45.0f;
						}
						else if (hg == hg_leftleg || hg == hg_rightleg)
						{
							allow = hb_leg_on;
							bonus = 40.0f;
						}
						if (!allow) continue;

						// Tâm hitbox + multipoint theo bán trục thật (không lơ lửng ngoài model)
						candidates.push_back({ hb.center, hg, bonus, -1 });
						if (!sets->rage.safe_point && mp_ratio > 0.01f)
						{
							const float ratios[] = { mp_ratio, -mp_ratio };
							for (float r : ratios)
							{
								candidates.push_back({ hb.center + hb.axis_x * r, hg, bonus - 15.0f, -1 });
								candidates.push_back({ hb.center + hb.axis_z * r, hg, bonus - 20.0f, -1 });
							}
							if (hg != hg_head)
							{
								for (float r : ratios)
									candidates.push_back({ hb.center + hb.axis_y * r, hg, bonus - 15.0f, -1 });
							}
						}
					}
				}
				// Chỉ coi là "đã dùng studio hitbox" nếu thực sự thêm được candidate;
				// nếu bị lọc hết (group/allow) thì fallback về hitbox theo bone như bản gốc.
				used_studio_hitboxes = candidates.size() > cand_before;
			}

			if (!used_studio_hitboxes && !force_baim && hb_head_on)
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

			if (!used_studio_hitboxes && (hb_chest_on || baim_mode_local > 0))
			{
				float baim_bonus = (baim_mode_local >= 1) ? 240.0f : 60.0f;
				cvector upper_chest = enemy->get_hitbox(hitbox_upper_chest, matrix);
				if (!upper_chest.IsZero()) candidates.push_back({ upper_chest, hg_chest, baim_bonus });

				cvector chest = enemy->get_hitbox(hitbox_chest, matrix);
				if (!chest.IsZero()) candidates.push_back({ chest, hg_chest, baim_bonus - 10.0f });
			}

			if (!used_studio_hitboxes && (hb_stom_on || baim_mode_local > 0))
			{
				float baim_bonus = (baim_mode_local >= 1) ? 240.0f : 60.0f;
				cvector stomach = enemy->get_hitbox(hitbox_stomach, matrix);
				if (!stomach.IsZero()) candidates.push_back({ stomach, hg_stomach, baim_bonus + 10.0f });

				cvector pelvis = enemy->get_hitbox(hitbox_pelvis, matrix);
				if (!pelvis.IsZero()) candidates.push_back({ pelvis, hg_stomach, baim_bonus - 20.0f });
			}

			if (!used_studio_hitboxes && hb_arm_on)
			{
				const int arm_boxes[] = { hitbox_l_up_arm, hitbox_l_low_arm, hitbox_r_up_arm, hitbox_r_low_arm };
				for (int ab : arm_boxes)
				{
					cvector p = enemy->get_hitbox(ab, matrix);
					if (!p.IsZero()) candidates.push_back({ p, ab == hitbox_l_up_arm || ab == hitbox_l_low_arm ? hg_leftarm : hg_rightarm, 45.0f });
				}
			}

			if (!used_studio_hitboxes && hb_leg_on)
			{
				const int leg_boxes[] = { hitbox_l_up_leg, hitbox_l_low_leg, hitbox_r_up_leg, hitbox_r_low_leg };
				for (int lb : leg_boxes)
				{
					cvector p = enemy->get_hitbox(lb, matrix);
					if (!p.IsZero()) candidates.push_back({ p, lb == hitbox_l_up_leg || lb == hitbox_l_low_leg ? hg_leftleg : hg_rightleg, 40.0f });
				}
			}

			// ===== HvH: ghi & quét Backtrack records cho ragebot =====
			if (sets->legit.backtrack.enabled && sets->legit.backtrack.ticks > 0)
			{
				vector<legit::backtrack::cvecint> rec_points;
				auto push_bt = [&](bool on, int hb_id) {
					if (!on) return;
					cvector p = enemy->get_hitbox(hb_id, matrix);
					if (!p.IsZero()) rec_points.push_back({ p, hb_id });
				};
				if (sets->legit.backtrack.hitbox[0]) push_bt(true, hitbox_head);
				if (sets->legit.backtrack.hitbox[1]) { push_bt(true, hitbox_upper_chest); push_bt(true, hitbox_chest); }
				if (sets->legit.backtrack.hitbox[2]) { push_bt(true, hitbox_stomach); push_bt(true, hitbox_pelvis); }
				if (sets->legit.backtrack.hitbox[3])
				{
					push_bt(true, hitbox_l_up_arm); push_bt(true, hitbox_l_low_arm);
					push_bt(true, hitbox_r_up_arm); push_bt(true, hitbox_r_low_arm);
				}
				if (sets->legit.backtrack.hitbox[4])
				{
					push_bt(true, hitbox_l_up_leg); push_bt(true, hitbox_l_low_leg); push_bt(true, hitbox_r_up_leg); push_bt(true, hitbox_r_low_leg);
				}
				if (!rec_points.empty())
					legit::backtrack::add(i, enemy, rec_points, enemy->get_origin(), matrix);

				auto hb_to_hg = [](int hb_id) -> int {
					if (hb_id == hitbox_head) return hg_head;
					if (hb_id == hitbox_neck || hb_id == hitbox_upper_chest || hb_id == hitbox_chest) return hg_chest;
					if (hb_id == hitbox_stomach || hb_id == hitbox_pelvis) return hg_stomach;
					if (hb_id == hitbox_l_up_arm || hb_id == hitbox_l_low_arm) return hg_leftarm;
					if (hb_id == hitbox_r_up_arm || hb_id == hitbox_r_low_arm) return hg_rightarm;
					if (hb_id == hitbox_l_up_leg || hb_id == hitbox_l_low_leg) return hg_leftleg;
					if (hb_id == hitbox_r_up_leg || hb_id == hitbox_r_low_leg) return hg_rightleg;
					return hg_chest;
				};
				int max_bt = max(1, min(legit::backtrack::kMaxTicks, sets->legit.backtrack.ticks));
				int cur_tick = global::cmd ? global::cmd->tick_count : 0;
				{
					std::lock_guard<std::recursive_mutex> btlk(legit::backtrack::bt_mutex);
					for (int ti = 0; ti < legit::backtrack::kMaxTicks; ti++)
					{
						const legit::backtrack::crecord& rec = legit::backtrack::records[i][ti];
						if (!rec.valid || rec.points.empty()) continue;
						if (abs(cur_tick - rec.tick) > max_bt + 1) continue;
						for (const auto& rp : rec.points)
						{
							if (rp.vector.IsZero()) continue;
							int hg2 = hb_to_hg(rp.id);
							candidates.push_back({ rp.vector, hg2, 100.0f, rec.tick });
						}
					}
				}
			}

			float enemy_hp = (float)enemy->get_hp();
			cvector found_target_pos(0, 0, 0);
			float found_score = -999999.0f;
			int found_tick = -1;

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
				else if (sets->rage.autowall && !sets->rage.safe_point)
				{
					dmg = autowall::get_damage(winfo, local_eye, cand.pos, enemy, cand.hitgroup, weap_id);
					if (dmg < min_dmg_aw && dmg < enemy_hp) continue;
					if (sets->rage.wallbang_lethal && dmg < enemy_hp) continue;
				}
				else
				{
					continue;
				}

				// Hit chance bằng seed sampling (CS:S v92 polar spread) khi bật hitchance
				if (safe_hitchance > 0.0f)
				{
					float dist = (cand.pos - local_eye).Length();
					if (dist > 1.0f)
					{
						float inacc = 0.0f, spread = 0.0f;
						get_predicted_accuracy(global::local, global::cmd, weapon, inacc, spread);
						float radius = (cand.hitgroup == hg_head) ? 4.0f : ((cand.hitgroup == hg_chest || cand.hitgroup == hg_stomach) ? 9.0f : 3.5f);
						float max_ang = atanf(radius / dist);
						qangle aim_ang = calc_angle(local_eye, cand.pos);
						Vector fwd, right, up;
						AngleVectors(aim_ang, &fwd, &right, &up);
						int raw_seed = global::cmd->random_seed != 0 ? global::cmd->random_seed : (int)md5_pseudo_random((unsigned int)global::cmd->command_number);
						const int samples = 48;
						int hits = 0;
						const float pi2 = 6.28318530718f;
						for (int si = 0; si < samples; si++)
						{
							RandomSeed(((raw_seed + si * 7919) & 255) + 1);
							float r1 = RandomFloat(0.0f, 1.0f), r2 = RandomFloat(0.0f, 1.0f);
							float t1 = RandomFloat(0.0f, pi2), t2 = RandomFloat(0.0f, pi2);
							float ox = (cosf(t1) * r1 * inacc) + (cosf(t2) * r2 * spread);
							float oy = (sinf(t1) * r1 * inacc) + (sinf(t2) * r2 * spread);
							Vector dir = fwd + right * ox + up * oy;
							VectorNormalize(dir);
							float cosang = max(-1.0f, min(1.0f, dir.Dot(fwd)));
							if (acosf(cosang) <= max_ang) hits++;
						}
						float hc = (float)hits * 100.0f / (float)samples;
						if (hc < safe_hitchance) continue;
					}
				}

				// Pick highest damage + hitbox priority (plus lethal bonus) instead of breaking on 1 HP
				float lethal_bonus = (dmg >= enemy_hp) ? (sets->rage.lethal_aim ? 1800.0f : 500.0f) : (sets->rage.lethal_aim ? -120.0f : 0.0f);
				float score = cand.score_bonus + dmg * 2.5f + lethal_bonus + (vis ? 120.0f : 0.0f);
				if (score > found_score)
				{
					found_score = score;
					found_target_pos = cand.pos;
					found_tick = cand.tick;
				}
			}

			if (found_target_pos.IsZero()) continue;

			float dist = (found_target_pos - local_eye).Length();
			float threat_bonus = 0.0f;
			if (sets->rage.threat_priority)
			{
				qangle eeye = resolver::get_eye_angles(enemy);
				cvector efwd;
				anglevectors(eeye, &efwd);
				cvector to_me = local_eye - enemy->get_eye_pos();
				VectorNormalize(to_me);
				float aim_dot = efwd.Dot(to_me);
				if (aim_dot > 0.45f) threat_bonus = 180.0f + aim_dot * 180.0f;
				if (enemy->is_scoped()) threat_bonus += 60.0f;
			}
			float priority = found_score - (dist * 0.15f) - (enemy_hp * 1.5f) + threat_bonus;

			if (priority > best_priority)
			{
				best_priority = priority;
				best_target = enemy;
				best_target_pos = found_target_pos;
				best_target_tick = found_tick;
			}
		}

		if (best_target && !best_target_pos.IsZero())
		{
			// Không cộng thêm velocity extrapolation ở đây: tick_count phía dưới đã gửi vị trí
			// cho server lag-comp rewind về đúng hitbox tại tick đó (tránh lệch kép).
			qangle aim_angle = calc_angle(local_eye, best_target_pos);
			normalize_angles(aim_angle);

			global::cmd->viewangles = aim_angle;

			// Chỉ bấm cò khi: user đang tự giữ chuột, hoặc autoshoot và súng thực sự sẵn sàng bắn.
			// Việc aim (set viewangles) phía trên KHÔNG phụ thuộc can_shoot().
			const bool holding_attack = (global::cmd->buttons & IN_ATTACK) != 0;
			if (holding_attack || (sets->rage.autoshoot && can_shoot(weapon)))
				global::cmd->buttons |= IN_ATTACK;
			else
				global::cmd->buttons &= ~IN_ATTACK;

			// Tôn trọng sets->rage.silent: nếu tắt silent thì cập nhật viewangles phía client
			if (!sets->rage.silent && _engine)
				_engine->set_viewangles(aim_angle);

			// Lag compensation: CHỈ ghi đè tick_count khi thực sự bắn vào backtrack record
			// (rec.tick giờ lưu theo cmd->tick_count gốc). Không override cho shot hiện tại.
			if (best_target_tick > 0)
			{
				global::cmd->tick_count = best_target_tick;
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

		if (sets->rage.aa_disable_bind.key > 0 && sets->rage.aa_disable_bind.is() == bind_true)
			return;
		if (global::cmd->buttons & (IN_ATTACK | IN_USE | IN_RELOAD))
			return;

		// Không phá leo thang / noclip / ném lựu đạn
		int mt = global::local->get_movetype();
		if (mt == movetype_ladder || mt == movetype_noclip)
			return;
		if (global::weapon)
		{
			int wid = global::weapon->get_weaponid();
			if (wid == weapon_he_grenade || wid == weapon_flashbang || wid == weapon_smoke_grenade || wid == weapon_c4)
				return;
		}

		// 1. Pitch Anti-Aim
		if (sets->rage.pitch_aa == 1) // Down / Emotion (89°)
			global::cmd->viewangles.x = 89.0f;
		else if (sets->rage.pitch_aa == 2) // Up (-89°)
			global::cmd->viewangles.x = -89.0f;
		else if (sets->rage.pitch_aa == 3) // Zero (0°)
			global::cmd->viewangles.x = 0.0f;

		// 2. Yaw Anti-Aim — ưu tiên Spinbot trước Backwards để không bị đè tắt
		static float spin_angle = 0.0f;
		static int step_ticks = 0;
		static int last_spin_mode = -1;

		if (sets->rage.yaw_aa == 2 || sets->rage.spinbot) // Spinbot: 2 mode
		{
			if (last_spin_mode != sets->rage.spin_mode)
			{
				last_spin_mode = sets->rage.spin_mode;
				step_ticks = 0;
				spin_angle = global::cmd->viewangles.y;
			}
			float speed = sets->rage.spin_speed > 0.f ? sets->rage.spin_speed : 540.0f; // deg/s
			if (sets->rage.spin_mode == 1)
			{
				// Robotic / Stepped Spin: giữ góc cố định ~8 tick (~120ms) rồi nhảy nấc 90°
				if (++step_ticks >= 8)
				{
					step_ticks = 0;
					spin_angle += 90.0f;
					if (spin_angle > 180.0f) spin_angle -= 360.0f;
				}
				global::cmd->viewangles.y = spin_angle;
			}
			else
			{
				// Max-Speed Spin: cộng theo deg/s * interval_per_tick, tránh bước chia hết 360 (aliasing)
				float dt = (_globals && _globals->interval_per_tick > 0.0005f) ? _globals->interval_per_tick : 0.015f;
				float step = speed * dt;
				const float bad_steps[] = { 30.0f, 45.0f, 60.0f, 72.0f, 90.0f, 120.0f, 180.0f };
				for (float b : bad_steps)
				{
					float near_step = roundf(step / b) * b;
					if (fabsf(step - near_step) < 1.5f) { step = near_step + 7.3f; break; }
				}
				spin_angle += step;
				spin_angle = remainderf(spin_angle, 360.0f);
				global::cmd->viewangles.y = spin_angle;
			}
		}
		else if (sets->rage.yaw_aa == 1) // Backward (180°)
		{
			global::cmd->viewangles.y += 180.0f;
		}
		else if (sets->rage.yaw_aa == 3) // Jitter
		{
			static bool jitter_flip = false;
			jitter_flip = !jitter_flip;
			float amp = 90.0f;
			if (sets->rage.aa_jitter_random)
			{
				amp = 45.0f + (float)(rand() % 46); // 45..90 deg random amplitude
			}
			global::cmd->viewangles.y += jitter_flip ? amp : -amp;
		}
		else if (sets->rage.yaw_aa == 4) // Sideways (90°)
		{
			global::cmd->viewangles.y += 90.0f;
		}
		else if (sets->rage.yaw_aa == 7) // Random Jitter (đổi hướng + biên độ ngẫu nhiên mỗi 1-4 tick)
		{
			static float rand_jitter = 0.0f;
			static int rand_ticks = 0;
			if (--rand_ticks <= 0)
			{
				rand_ticks = 1 + (rand() % 4);
				float amp = 35.0f + (float)(rand() % 56);
				rand_jitter = (rand() & 1) ? amp : -amp;
			}
			global::cmd->viewangles.y += rand_jitter;
		}
		else if (sets->rage.yaw_aa == 5 || sets->rage.yaw_aa == 6) // At target / Away from target
		{
			// Tìm địch gần nhất còn sống
			centity* nearest = nullptr;
			float best_d2 = 1e18f;
			cvector my_org = global::local->get_origin();
			int max_cl = _engine ? _engine->get_max_clients() : 0;
			if (max_cl > 64) max_cl = 64;
			for (int i = 1; i <= max_cl && _ent_list; i++)
			{
				if (i == global::local_id) continue;
				centity* e = _ent_list->get_centity(i);
				if (!e || !e->valid() || e->is_dormant()) continue;
				if (e->get_team() == global::local->get_team()) continue;
				cvector d = e->get_origin() - my_org;
				float d2 = d.LengthSqr();
				if (d2 < best_d2) { best_d2 = d2; nearest = e; }
			}
			float yaw = global::cmd->viewangles.y;
			if (nearest)
			{
				cvector d = nearest->get_origin() - my_org;
				yaw = atan2f(d.y, d.x) * 57.2957795f;
				if (sets->rage.yaw_aa == 6) yaw += 180.0f;
			}
			global::cmd->viewangles.y = yaw;
		}
		else if (sets->rage.yaw_aa == 7) // Random jitter
		{
			static bool flip = false;
			flip = !flip;
			float amp = 40.0f + (float)(rand() % 50); // 40..90
			global::cmd->viewangles.y += flip ? amp : -amp;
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