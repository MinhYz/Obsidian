#pragma once
#include "../sdk/game_classes.h"
#include "../sdk/trace_utils.h"
#define MASK_SHOT_CSS (0x46004003)

inline bool is_visible(centity* entity, cvector to)
{
	if (to.IsZero() || !entity || !_engine_trace) return false;
	if (!entity->valid()) return false;

	centity* local_ent = (global::local && global::local->valid()) ? global::local : global::local_observed;
	if (!local_ent || !local_ent->valid()) return false;

	cvector from = local_ent->get_eye_pos();
	if (from.IsZero()) return false;

	itracefilter filter;
	filter.skip = local_ent;
	filter.target = entity;

	ray_t ray;
	ray.Init(from, to);

	trace_t trace = {};
	_engine_trace->trace_ray(ray, MASK_SHOT_CSS, &filter, &trace);

	if (trace.allsolid) return false;
	if (trace.m_pEnt == entity) return true;
	// Không chặn bởi vật thể nào (kính mỏng / vùng trong suốt sẽ được trace xuyên qua)
	return trace.fraction >= 1.0f && !trace.startsolid;
}

inline bool is_hitbox_visible(centity* entity, int id = 0, matrix3x4_t* matrix = nullptr)
{
	if (!entity) return false;
	return is_visible(entity, entity->get_hitbox(id, matrix, global::curtime));
}

// ===== Nhận dạng lựu đạn (HE / flash / smoke) cho smoke-check & grenade warning =====
// 0: không phải, 1: HE, 2: flash, 3: smoke
inline int get_grenade_kind(centity* entity)
{
	if (!entity || !_ent_list || IsBadReadPtr(entity, 0x10)) return 0;
	auto net = entity->get_clientnetworkable();
	if (!net || IsBadReadPtr(net, 0x10) || IsBadReadPtr(*(void**)net, sizeof(DWORD) * 4)) return 0;
	clientclass* cc = net->get_clientclass();
	if (!cc) return 0;
	static int he_id = -2, flash_id = -2, smoke_id = -2, proj_id = -2;
	if (he_id == -2)
	{
		he_id = resolve_class_id_by_name("CHEGrenade", -1);
		if (he_id < 0) he_id = resolve_class_id_by_name("C_HEGrenade", CHEGrenade);
	}
	if (flash_id == -2)
	{
		flash_id = resolve_class_id_by_name("CFlashbang", -1);
		if (flash_id < 0) flash_id = resolve_class_id_by_name("C_Flashbang", CFlashbang);
	}
	if (smoke_id == -2)
	{
		smoke_id = resolve_class_id_by_name("CSmokeGrenade", -1);
		if (smoke_id < 0) smoke_id = resolve_class_id_by_name("C_SmokeGrenade", CSmokeGrenade);
	}
	if (proj_id == -2) proj_id = resolve_class_id_by_name("CBaseCSGrenadeProjectile", CBaseCSGrenadeProjectile);
	int cid = cc->class_id;
	if (cid == he_id) return 1;
	if (cid == flash_id) return 2;
	if (cid == smoke_id) return 3;
	if (cid != proj_id) return 0;

	const model_t* model = entity->get_model();
	const char* mname = (_model_info && model) ? _model_info->get_model_name(model) : nullptr;
	if (!mname) return 0;
	if (strstr(mname, "smoke")) return 3;
	if (strstr(mname, "flash")) return 2;
	if (strstr(mname, "frag") || strstr(mname, "hegrenade")) return 1;
	return 0;
}

// Kiểm tra local (hoặc pos) có đang đứng trong khói smoke đang tỏa không.
// Smoke entity đứng yên sau khi nổ (velocity ~ 0), bán kính khói CS:S ~ 150u.
inline bool is_in_smoke(const cvector& pos)
{
	if (!_ent_list || !_model_info || !_engine || pos.IsZero()) return false;
	int highest = _ent_list->get_highest_entity_index();
	if (highest > 1024) highest = 1024;
	for (int id = 0; id <= highest; id++)
	{
		centity* ent = _ent_list->get_centity(id);
		if (!ent || IsBadReadPtr(ent, 0x10)) continue;
		cvector origin = ent->get_origin();
		if (origin.IsZero()) continue;
		float dx = origin.x - pos.x, dy = origin.y - pos.y, dz = origin.z - pos.z;
		if (dx * dx + dy * dy > 170.0f * 170.0f || fabsf(dz) > 140.0f) continue;
		if (get_grenade_kind(ent) != 3) continue;
		if (ent->get_velocity().LengthSqr() > 2500.0f) continue; // vẫn đang bay
		return true;
	}
	return false;
}

// ===== #26: Engine Prediction cơ bản (mô phỏng 1 tick movement của local player) =====
// Dùng cho aimbot khi hook CreateMove chạy SAU original: origin/velocity/view_offset của entity
// còn là state tick trước, nên predict thêm 1 tick theo cmd hiện tại.
struct local_prediction_t
{
	cvector eye;
	cvector origin;
	cvector velocity;
	int flags;
};

inline local_prediction_t predict_local_state(centity* local, cusercmd* cmd)
{
	local_prediction_t out = {};
	if (!local) return out;
	out.origin = local->get_origin();
	out.velocity = local->get_velocity();
	cvector voff = local->get_view_offset();
	out.flags = local->get_flags();
	out.eye = out.origin + voff;
	if (!cmd) return out;

	const float dt = (_globals && _globals->interval_per_tick > 0.0005f) ? _globals->interval_per_tick : 0.015f;
	bool onground = (out.flags & FL_ONGROUND) != 0;
	if (onground && (cmd->buttons & IN_JUMP))
	{
		// Source: jump impulse = sqrt(2 * gravity 800 * jumpheight 45)
		out.velocity.z = 268.328f;
		out.flags &= ~FL_ONGROUND;
		onground = false;
	}

	if (onground)
	{
		// Friction (sv_friction 4, sv_stopspeed 100)
		float spd = out.velocity.Length2D();
		if (spd > 0.5f)
		{
			float control = spd < 100.0f ? 100.0f : spd;
			float drop = control * 4.0f * dt;
			float newspeed = max(0.0f, spd - drop);
			float scale = newspeed / spd;
			out.velocity.x *= scale;
			out.velocity.y *= scale;
		}
		// Accelerate theo wishdir (xấp xỉ sv_accelerate 5, maxspeed 250)
		Vector fwd, right;
		AngleVectors(cmd->viewangles, &fwd, &right, nullptr);
		Vector wish = (fwd * cmd->forwardmove) + (right * cmd->sidemove);
		wish.z = 0.0f;
		float wishspd = wish.Length();
		if (wishspd > 0.1f)
		{
			float capped = min(wishspd, 250.0f);
			Vector wd = wish / wishspd;
			float current = out.velocity.x * wd.x + out.velocity.y * wd.y;
			float add = capped - current;
			if (add > 0.0f)
			{
				float accelspeed = 250.0f * 5.0f * dt;
				accelspeed = min(accelspeed, add);
				out.velocity.x += wd.x * accelspeed;
				out.velocity.y += wd.y * accelspeed;
			}
		}
		// Nếu không giữ nhảy thì z về 0 trên mặt đất
		out.velocity.z = 0.0f;
	}
	else
	{
		out.velocity.z -= 800.0f * dt * 0.5f; // trọng lực nửa bước Euler
	}

	// Ngồi: hạ eye height ~18u (64 -> 46) + set cờ FL_DUCKING (không trừ lặp nếu đã ngồi)
	if (cmd->buttons & IN_DUCK)
	{
		if (voff.z > 0.1f && voff.z > 47.0f) voff.z = 46.0f;
		out.flags |= FL_DUCKING;
	}
	else
	{
		out.flags &= ~FL_DUCKING;
		if (voff.z > 0.1f && voff.z < 60.0f)
			voff.z = 64.0f;
	}

	out.origin = out.origin + out.velocity * dt;
	out.eye = out.origin + voff;
	if (!out.eye.IsValid()) out.eye = local->get_eye_pos();
	return out;
}

// #26: lấy inaccuracy/spread của weapon theo state local đã predict (thay vì trễ 1 tick)
inline void get_predicted_accuracy(centity* local, cusercmd* cmd, cweapon* weapon, float& inacc, float& spread)
{
	inacc = 0.0f; spread = 0.0f;
	if (!local || !weapon) return;
	local_prediction_t pred = predict_local_state(local, cmd);
	const bool can_write = (offsets::velocity != 0 && offsets::flags != 0);
	cvector old_vel(0, 0, 0);
	int old_flags = 0;
	if (can_write)
	{
		old_vel = local->get_velocity();
		old_flags = local->get_flags();
		local->set_velocity(pred.velocity);
		local->set_flags(pred.flags);
	}
	// Chỉ đọc inaccuracy/spread (const-like vfunc) — KHÔNG gọi update_acc_penalty() ở đây
	// vì hàm đó mutate/decay m_fAccuracyPenalty; engine đã tự gọi mỗi frame.
	inacc = weapon->get_inacc();
	spread = weapon->get_spread();
	if (can_write)
	{
		local->set_velocity(old_vel);
		local->set_flags(old_flags);
	}
}

// ===== HvH Phase 1: Resolver helpers =====
namespace resolver
{
	struct state_t
	{
		bool initialized = false;
		float last_sim = -1.0f;
		float last_yaw = 0.0f;
		float last_valid_yaw = 0.0f;
		int fake_score = 0;
		bool aa_detected = false;
		int aa_type = 0; // 1 pitch, 2 spin/jitter, 3 mixed
		float resolved_delta = 0.0f;
		qangle eye_angles = qangle(0.0f, 0.0f, 0.0f);
	};

	inline state_t states[65];

	inline float yaw_norm(float y)
	{
		if (!std::isfinite(y)) return 0.0f;
		float r = remainderf(y, 360.0f);
		if (r > 180.0f) r -= 360.0f;
		else if (r < -180.0f) r += 360.0f;
		return r;
	}

	inline qangle get_eye_angles(centity* e)
	{
		if (!e || !offsets::angles) return qangle(0.0f, 0.0f, 0.0f);
		if (IsBadReadPtr((void*)((DWORD)e + offsets::angles), sizeof(qangle))) return qangle(0.0f, 0.0f, 0.0f);
		return *(qangle*)((DWORD)e + offsets::angles);
	}

	inline void rotate_matrix_yaw(matrix3x4_t* bones, int count, const Vector& origin, float delta_deg)
	{
		if (!bones || count <= 0 || fabsf(delta_deg) < 0.01f) return;
		const float rad = delta_deg * 0.017453292519943295f;
		const float c = cosf(rad), s = sinf(rad);
		for (int i = 0; i < count; i++)
		{
			float px = bones[i].m_flMatVal[0][3] - origin.x;
			float py = bones[i].m_flMatVal[1][3] - origin.y;
			bones[i].m_flMatVal[0][3] = origin.x + px * c - py * s;
			bones[i].m_flMatVal[1][3] = origin.y + px * s + py * c;
			for (int j = 0; j < 3; j++)
			{
				float bx = bones[i].m_flMatVal[0][j];
				float by = bones[i].m_flMatVal[1][j];
				bones[i].m_flMatVal[0][j] = bx * c - by * s;
				bones[i].m_flMatVal[1][j] = bx * s + by * c;
			}
		}
	}

	inline void update_state(int id, centity* e)
	{
		if (id < 0 || id >= 65 || !e) return;
		state_t& st = states[id];
		qangle eye = get_eye_angles(e);
		float sim = e->get_simulation_time();
		if (!st.initialized)
		{
			st.initialized = true;
			st.last_sim = sim;
			st.last_yaw = eye.y;
			st.last_valid_yaw = eye.y;
			st.eye_angles = eye;
			return;
		}
		if (sim == st.last_sim) return;
		float dy = yaw_norm(eye.y - st.last_yaw);
		float pitch = eye.x;
		bool susp_pitch = fabsf(pitch) > 75.0f;
		bool susp_yaw = fabsf(dy) > 35.0f;
		bool susp = susp_pitch || susp_yaw;
		if (susp) st.fake_score = min(12, st.fake_score + 2);
		else if (st.fake_score > 0) st.fake_score--;
		st.aa_detected = st.fake_score >= 2;
		if (st.aa_detected)
		{
			if (susp_pitch && susp_yaw) st.aa_type = 3;
			else if (susp_pitch) st.aa_type = 1;
			else st.aa_type = 2;
		}
		else st.aa_type = 0;
		if (!susp && fabsf(dy) < 20.0f) st.last_valid_yaw = eye.y;
		st.last_yaw = eye.y;
		st.last_sim = sim;
		st.eye_angles = eye;
	}

	inline void reset_all()
	{
		for (int i = 0; i < 65; i++) states[i] = state_t();
	}
}
