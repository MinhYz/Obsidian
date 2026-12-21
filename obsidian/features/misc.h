#pragma once
#include "../sdk/game_core.h"
#include "../sdk/game_classes.h"
#include "../sdk/game_defs.h"
#include "../core/settings.h"
#include "../sdk/network.h"
#include "../core/utilities.h"
#include "sv_pure.h"
#include "misc_draw.h"
//ofstream myfile;

namespace misc
{
	namespace fake_ping
	{
		struct state_t
		{
			state_t(int in_seq, int in_rel, float time)
			{
				this->in_seq = in_seq;
				this->in_rel = in_rel;
				this->time = time;
			}

			int in_seq, in_rel;
			float time;
		};

		inline deque<state_t> states;
		inline CNetChan* last_channel = nullptr;
		inline int last_in_seq = -1;
		inline std::mutex states_mutex;

		inline void clear()
		{
			std::lock_guard<std::mutex> lock(states_mutex);
			states.clear();
			last_channel = nullptr;
			last_in_seq = -1;
		}

		// Chỉ push khi m_nInSequenceNr thực sự tăng; reset khi netchannel/address đổi
		void start(CNetChan* netchannel)
		{
			if (!netchannel || !_globals) return;
			std::lock_guard<std::mutex> lock(states_mutex);
			if (last_channel != netchannel)
			{
				states.clear();
				last_channel = netchannel;
				last_in_seq = -1;
			}
			int seq = netchannel->m_nInSequenceNr;
			if (last_in_seq >= 0 && seq <= last_in_seq) return;
			last_in_seq = seq;
			states.push_front({ seq, netchannel->m_nInReliableState, _globals->realtime });
			if (states.size() > 2048) states.pop_back();
		}

		void end(CNetChan* netchannel)
		{
			if (!netchannel || !_globals) return;
			std::lock_guard<std::mutex> lock(states_mutex);
			for (auto state : states)
			{
				if ((_globals->realtime - state.time) > (float)((float)sets->misc.fake_ping / 1000.f))
				{
					netchannel->m_nInSequenceNr = state.in_seq;
					netchannel->m_nInReliableState = state.in_rel;
					break;
				}
			}
		}
	}

	void autopistol()
	{
		/*if (sets->misc.antismac)
		{
			return;
			if (!global::weapon->is_pistol())
				return;

			static bool last_shot = false;
			static bool should_fake = false;
			static bool disable = false;

			if (!last_shot && should_fake)
			{
				should_fake = false;
				disable = true;
				_engine->clientcmd_unrestricted("+attack");
			}
			else if (global::cmd->buttons & IN_ATTACK && global::key[VK_LBUTTON])
			{
				if (global::curtime >= global::weapon->next_primary_attack() &&
					(cvar(ap_percent).value >= 97 || ((rand() % 100) >= (100 - cvar(ap_percent).value))))
				{
					last_shot = true;
					should_fake = true;
				}
				else
				{
					global::cmd->buttons &= ~IN_ATTACK;
					last_shot = false;
				}

				disable = true;
			}
			else if (disable)
			{
				last_shot = false;
				should_fake = false;
				disable = false;
				_engine->clientcmd_unrestricted("-attack");
			}
		}
		else
		{*/

		static bool undo = false;

		if (!global::cmd || !(global::cmd->buttons & IN_ATTACK) || !global::weapon || server::local.type != weap_pistol || global::curtime >= global::weapon->next_primary_attack() || (sets->misc.antismac && undo))
		{
			//if (undo)
			//{
			//	send_mouse(MOUSEEVENTF_RIGHTUP);
			//	undo = false;
			//}
			return;
		}

		//mouse_input(MOUSEEVENTF_LEFTUP);
		const auto id = global::weapon->get_weaponid();
		if (sets->misc.antismac /*&& id != weapon_usp && id != weapon_glock*/)
		{
			//unpress_left_mouse_key();

			//send_key(VK_LBUTTON, false);
			//send_mouse(MOUSEEVENTF_RIGHTDOWN);
			//undo = true;

			//if (global::weapon->get_weaponid() != weapon_usp && global::weapon->get_weaponid() != weapon_glock)
				//send_key(VK_RBUTTON, true);
		}
		else
		{
			global::cmd->buttons &= ~IN_ATTACK;
		}

		//global::cmd->command_number -= 1;
		//global::cmd->buttons &= ~IN_ATTACK;
		//}
	}

	// Silent air-strafe: tự tính hướng wish tối ưu cho air-accel (gần vuông góc với vận tốc),
	// rồi chiếu vào forward/right của view hiện tại -> KHÔNG xoay view (không đụng AA / Silent Aim).
	// Chọn phía strafe theo phím A/D user đang giữ (mặc định trái), giữ phía đó suốt lần bay.
	inline void autostrafer()
	{
		if (!global::cmd || !global::local || !global::local->valid()) return;

		int movetype = global::local->get_movetype();
		if (movetype == movetype_ladder || movetype == movetype_noclip) return;

		int flags = global::local->get_flags();
		if (flags & (FL_ONGROUND | FL_INWATER | FL_WATERJUMP)) return;

		cvector velocity = global::local->get_velocity();
		float speed = velocity.Length2D();
		if (speed < 1.0f) return;

		// Giữ phía strafe theo phím trái/phải; nếu không bấm gì thì mặc định trái (+1)
		static int side = 1;
		const bool key_a = global::key['A'].load();
		const bool key_d = global::key['D'].load();
		if (key_a && !key_d) side = 1;        // A -> strafe trái (yaw tăng)
		else if (key_d && !key_a) side = -1;  // D -> strafe phải

		// Wishdir gần vuông góc với vận tốc (88°): AirAccelerate cap wishspeed = 30 u/s
		// nên chỉ cần đủ lớn (450) và gần vuông góc để mỗi tick cộng tối đa ~ air_accel*30*dt.
		const float vel_yaw = atan2f(velocity.y, velocity.x) * 57.2957795f;
		const float wish_yaw = vel_yaw + (float)side * 88.0f;
		const float rad = wish_yaw * 0.0174532925f;
		const float wx = cosf(rad), wy = sinf(rad);

		Vector fwd, right, up;
		AngleVectors(global::cmd->viewangles, &fwd, &right, &up);
		fwd.z = 0.0f; right.z = 0.0f;
		VectorNormalize(fwd); VectorNormalize(right);

		float fm = (fwd.x * wx + fwd.y * wy) * 450.0f;
		float sm = (right.x * wx + right.y * wy) * 450.0f;
		global::cmd->forwardmove = max(-450.0f, min(450.0f, fm));
		global::cmd->sidemove = max(-450.0f, min(450.0f, sm));
	}

	// Auto jump thật: tự bấm IN_JUMP khi ở mặt đất, nhả khi trên không (CheckJumpButton cần
	// IN_JUMP của cmd này bật và cmd trước tắt - "don't pogo stick") -> KHÔNG cần user giữ Space.
	inline void autojump()
	{
		if (!global::cmd || !global::local || !global::local->valid()) return;

		int movetype = global::local->get_movetype();
		if (movetype == movetype_ladder || movetype == movetype_noclip) return;

		int flags = global::local->get_flags();
		// Không chặn nhảy khi đang bơi dưới nước (mất khả năng nổi lên mặt nước)
		if (flags & (FL_INWATER | FL_WATERJUMP)) return;

		if (flags & FL_ONGROUND)
		{
			// Hit Chance (%): roll khi chạm đất, thất bại thì chờ ngắn rồi thử lại
			int chance = max(0, min(100, sets->misc.aj_percent));
			if (chance >= 100)
			{
				global::cmd->buttons |= IN_JUMP;
			}
			else
			{
				static float retry_at = 0.0f;
				if (global::realtime < retry_at)
				{
					global::cmd->buttons &= ~IN_JUMP;
					return;
				}
				if (chance <= 0 || (rand() % 100) >= chance)
				{
					retry_at = global::realtime + 0.05f;
					global::cmd->buttons &= ~IN_JUMP;
				}
				else
				{
					global::cmd->buttons |= IN_JUMP;
				}
			}
		}
		else
		{
			// Trên không: nhả jump để tick chạm đất sau jump được (và tránh pogo khi đang bấm giữ)
			global::cmd->buttons &= ~IN_JUMP;
		}
	}

	// Crouch Bhop (Air Duck): trên không giữ IN_DUCK (hitbox duck nhỏ, air không mất tốc độ),
	// tick chạm đất nhả IN_DUCK để autojump nhảy trước Friction với đủ đà.
	inline void crouch_bhop()
	{
		if (!sets->misc.crouch_bhop || !global::cmd || !global::local || !global::local->valid()) return;

		int movetype = global::local->get_movetype();
		if (movetype == movetype_ladder || movetype == movetype_noclip) return;

		int flags = global::local->get_flags();
		if (!(flags & FL_ONGROUND))
		{
			global::cmd->buttons |= IN_DUCK;
		}
		else if (sets->misc.autojump)
		{
			// Chỉ nhả duck trên mặt đất khi đang bhop (autojump bật); không bhop thì tôn trọng Ctrl của user
			global::cmd->buttons &= ~IN_DUCK;
		}
	}

	inline bool shooting()
	{
		if (!global::cmd) return false;
		if ((global::weapon && global::weapon->get_weaponid() != weapon_none) &&
			((global::cmd->buttons & IN_ATTACK && global::weapon->next_primary_attack() <= global::curtime) ||
			(global::weapon->get_weaponid() == weapon_knife && global::cmd->buttons & IN_ATTACK2 && global::weapon->next_secondary_attack() <= global::curtime)))
			return true;

		return false;
	}

	inline bool enemy_sees_local()
	{
		if (!_engine_trace || !_ent_list || !_engine || !global::local || !global::local->valid()) return false;
		cvector local_eye = global::local->get_eye_pos();
		int max_cl = _engine->get_max_clients();
		for (int i = 1; i <= max_cl; i++)
		{
			if (i == global::local_id) continue;
			centity* e = _ent_list->get_centity(i);
			if (!e || !e->valid() || e->is_dormant()) continue;
			if (e->get_team() == global::local->get_team()) continue;
			cvector from = e->get_eye_pos();
			if (from.IsZero()) continue;
			if ((from - local_eye).LengthSqr() > 3000.0f * 3000.0f) continue;
			itracefilter filter;
			filter.skip = e;
			filter.target = global::local;
			ray_t ray; ray.Init(from, local_eye);
			trace_t tr = {};
			_engine_trace->trace_ray(ray, MASK_SOLID, &filter, &tr);
			if (!tr.allsolid && (tr.fraction >= 0.99f || tr.m_pEnt == global::local))
				return true;
		}
		return false;
	}

	void lag()
	{
		if (!sets->misc.fakelag_enabled && sets->misc.lag_factor <= 0)
		{
			global::sendpacket = true;
			return;
		}

		static int choked_ticks = 0;
		// Smart fake lag: chỉ choke khi địch có thể thấy / đang peek
		if (sets->misc.fakelag_smart || sets->misc.fakelag_peek_only)
		{
			if (!shooting() && !enemy_sees_local())
			{
				choked_ticks = 0;
				global::sendpacket = true;
				return;
			}
		}
		int limit = sets->misc.fakelag_enabled ? (sets->misc.fakelag_limit > 0 ? sets->misc.fakelag_limit : 14) : sets->misc.lag_factor;
		int target_choke = max(1, min(14, limit));
		if (sets->misc.fakelag_random > 0)
		{
			target_choke = max(1, target_choke - (rand() % (sets->misc.fakelag_random + 1)));
		}

		if (shooting() || choked_ticks >= target_choke)
		{
			choked_ticks = 0;
			global::sendpacket = true;
		}
		else
		{
			global::sendpacket = false;
			choked_ticks++;
		}
	}

	void nightmode()
	{
		static bool in_nm = false;
		static float last_asus = 100.0f;
		float want_asus = sets->visuals.asus_walls;
		bool asus_changed = fabsf(want_asus - last_asus) > 0.5f;
		if (in_nm != sets->visuals.nightmode || asus_changed || global::map_changed)
		{
			in_nm = sets->visuals.nightmode;
			last_asus = want_asus;
			if (!_mat_sys) return;

			for (auto handle = _mat_sys->first_material(); handle != _mat_sys->invalid_material(); handle = _mat_sys->next_material(handle))
			{
				auto material = _mat_sys->get_material(handle);
				if (!material || IsBadReadPtr(material, sizeof(imaterial))) continue;

				auto group = material->get_texture_group_name();
				if (!group || IsBadReadPtr((void*)group, 1)) continue;

				if (strstr(group, "World") || strstr(group, "StaticProp") || strstr(group, "SkyBox"))
				{
					if (in_nm)
					{
						material->colour_modulate(0.15f, 0.15f, 0.25f);
						// Tôn trọng ASUS Walls alpha kể cả khi bật nightmode
						material->alpha_modulate(max(0.05f, min(1.0f, want_asus / 100.0f)));
					}
					else
					{
						material->colour_modulate(1.0f, 1.0f, 1.0f);
						// ASUS walls: giảm alpha tường theo % (0..100), 100 = bình thường
						float a = max(0.05f, min(1.0f, want_asus / 100.0f));
						material->alpha_modulate(a);
					}
				}
			}
		}
	}

	void remove()
	{
		// 1. Instant 100% No Flash via NetVars (restore alpha when toggled OFF)
		if (global::local && global::local->valid() && offsets::flash_max_alpha)
		{
			if (sets->visuals.remove[1])
			{
				*(float*)((DWORD)global::local + offsets::flash_max_alpha) = 0.0f;
				if (offsets::flash_duration)
					*(float*)((DWORD)global::local + offsets::flash_duration) = 0.0f;
			}
			else
			{
				*(float*)((DWORD)global::local + offsets::flash_max_alpha) = 255.0f;
			}
		}

		// 2. Comprehensive No Smoke Material System
		static bool st_smoke = false;
		if (st_smoke != sets->visuals.remove[0] || global::map_changed)
		{
			const char* smoke_materials[] = {
				"particle/vistasmokev1/vistasmokev1",
				"particle/vistasmokev1/vistasmokev1_fire",
				"particle/vistasmokev1/vistasmokev1_nearcull",
				"particle/vistasmokev1/vistasmokev1_nearcull_nodepth",
				"particle/vistasmokev1/vistasmokev1_emods",
				"particle/vistasmokev1/vistasmokev1_emods_impactdust",
				"particle/smokesprites_0001",
				"particle/smokesprites_0002",
				"particle/smokesprites_0003",
				"particle/smokesprites_0004",
				"particle/smokesprites_0005",
				"particle/smokesprites_0006",
				"particle/smokesprites_0007",
				"particle/smokesprites_0008",
				"particle/smokesprites_0009",
				"particle/smokesprites_0010",
				"particle/smokesprites_0011",
				"particle/smokesprites_0012",
				"particle/smokesprites_0013",
				"particle/smokesprites_0014",
				"particle/smokesprites_0015",
				"particle/smokesprites_0016",
				"particle/particle_smokegrenade",
				"particle/particle_smokegrenade1",
				"particle/particle_smokegrenade2",
				"particle/particle_smokegrenade3"
			};

			const char* smoke_groups[] = { "ClientEffect textures", "Other textures", "Particle textures", nullptr };
			for (const char* mat_name : smoke_materials)
			{
				if (!_mat_sys) continue;
				for (const char* grp : smoke_groups)
				{
					auto mat = _mat_sys->find_material(mat_name, grp);
					if (mat && !IsBadReadPtr(mat, sizeof(DWORD)))
					{
						mat->set_materialvar_flag(MATERIAL_VAR_NO_DRAW, sets->visuals.remove[0]);
						mat->set_materialvar_flag(MATERIAL_VAR_WIREFRAME, sets->visuals.remove[0]);
					}
				}
			}
			st_smoke = sets->visuals.remove[0];
		}

		// 3. Flash overlay materials
		static bool st_flash = false;
		if (st_flash != sets->visuals.remove[1] || global::map_changed)
		{
			if (_mat_sys)
			{
				auto material = _mat_sys->find_material("effects/flashbang", "ClientEffect textures");
				auto material2 = _mat_sys->find_material("effects/flashbang_white", "ClientEffect textures");

				if (material && !IsBadReadPtr(material, sizeof(DWORD)))
					material->set_materialvar_flag(MATERIAL_VAR_NO_DRAW, sets->visuals.remove[1]);
				if (material2 && !IsBadReadPtr(material2, sizeof(DWORD)))
					material2->set_materialvar_flag(MATERIAL_VAR_NO_DRAW, sets->visuals.remove[1]);
			}
			st_flash = sets->visuals.remove[1];
		}
	}

	void slow_walk()
	{
		if (!sets->misc.slow_walk || !global::cmd || !global::local || !global::local->valid())
			return;
		if (sets->misc.slow_walk_bind.is() == bind_false)
			return;

		float speed = sets->misc.slow_walk_speed > 0.0f ? sets->misc.slow_walk_speed : 35.0f;
		float move_len = sqrtf(global::cmd->forwardmove * global::cmd->forwardmove + global::cmd->sidemove * global::cmd->sidemove);
		if (move_len > speed)
		{
			float ratio = speed / move_len;
			global::cmd->forwardmove *= ratio;
			global::cmd->sidemove *= ratio;
		}
	}

	inline void auto_peek()
	{
		if (!sets->misc.auto_peek || !global::cmd || !global::local || !global::local->valid()) return;
		if (sets->misc.auto_peek_bind.is() == bind_false) return; // chưa bind key (no_key) vẫn chạy như toggle
		if (!(global::local->get_flags() & FL_ONGROUND)) return;
		int mt = global::local->get_movetype();
		if (mt == movetype_ladder || mt == movetype_noclip) return;
		static int dir = 1;
		static float last_flip = 0.0f;
		if (global::realtime - last_flip > 0.35f)
		{
			last_flip = global::realtime;
			dir = -dir;
		}
		global::cmd->forwardmove = 0.0f;
		global::cmd->sidemove = (float)(dir * 450);
	}

	inline void fast_stop()
	{
		if (!sets->misc.fast_stop || !global::cmd || !global::local || !global::local->valid()) return;
		if (!(global::local->get_flags() & FL_ONGROUND)) return;
		if (!shooting()) return;
		cvector vel = global::local->get_velocity();
		float spd = vel.Length2D();
		if (spd < 5.0f)
		{
			global::cmd->forwardmove = 0.0f;
			global::cmd->sidemove = 0.0f;
			return;
		}
		cvector dir = vel * (-1.0f / spd);
		Vector fwd, right, up;
		AngleVectors(global::cmd->viewangles, &fwd, &right, &up);
		fwd.z = 0.0f; right.z = 0.0f;
		VectorNormalize(fwd); VectorNormalize(right);
		float fm = fwd.x * dir.x + fwd.y * dir.y;
		float sm = right.x * dir.x + right.y * dir.y;
		global::cmd->forwardmove = max(-450.0f, min(450.0f, fm * 450.0f));
		global::cmd->sidemove = max(-450.0f, min(450.0f, sm * 450.0f));
	}

	inline void fake_duck()
	{
		if (!sets->misc.fake_duck || !global::cmd || !global::local || !global::local->valid())
			return;
		if (sets->misc.fake_duck_bind.is() == bind_false)
			return;
		// Không chạy chung với bhop/crouch-bhop (fake_duck bật/tắt IN_DUCK + choke packet làm mất đà)
		if (sets->misc.autojump || sets->misc.crouch_bhop)
			return;

		if (!(global::local->get_flags() & FL_ONGROUND))
			return;

		// Compensate movement speed
		if (global::cmd->forwardmove != 0.0f || global::cmd->sidemove != 0.0f)
		{
			float move_len = sqrtf(global::cmd->forwardmove * global::cmd->forwardmove + global::cmd->sidemove * global::cmd->sidemove);
			if (move_len > 0.0f && move_len < 400.0f)
			{
				float scale = 450.0f / move_len;
				global::cmd->forwardmove *= scale;
				global::cmd->sidemove *= scale;
			}
		}

		// Stable Fake Duck Choking without bouncing
		if (global::chocked_packets >= 14)
		{
			global::sendpacket = true;
			global::cmd->buttons |= IN_DUCK;
		}
		else
		{
			global::sendpacket = false;
			if (global::chocked_packets < 7)
			{
				global::cmd->buttons &= ~IN_DUCK;
			}
			else
			{
				global::cmd->buttons |= IN_DUCK;
			}
		}
	}

	inline void fast_ladder()
	{
		if (!sets->misc.fast_ladder || !global::cmd || !global::local || !global::local->valid()) return;
		if (global::local->get_movetype() != movetype_ladder) return;
		if (global::cmd->buttons & IN_FORWARD) global::cmd->forwardmove = 450.0f;
		else if (global::cmd->buttons & IN_BACK) global::cmd->forwardmove = -450.0f;
		if (global::cmd->buttons & IN_MOVELEFT) global::cmd->sidemove = -450.0f;
		else if (global::cmd->buttons & IN_MOVERIGHT) global::cmd->sidemove = 450.0f;
	}

	inline void circle_strafe()
	{
		if (!sets->misc.circle_strafe || !global::cmd || !global::local || !global::local->valid()) return;
		if (sets->misc.circle_strafe_bind.is() == bind_false) return;
		if (global::local->get_movetype() == movetype_ladder || global::local->get_movetype() == movetype_noclip) return;
		// Giữ tốc độ tối đa theo phương ngang và xoay góc nhìn dần tạo quỹ đạo tròn
		global::cmd->forwardmove = 0.0f;
		global::cmd->sidemove = 450.0f;
		global::cmd->viewangles.y += 0.45f;
	}

	inline void edge_jump()
	{
		if (!sets->misc.edge_jump || !global::cmd || !global::local || !global::local->valid() || !_engine_trace) return;
		if (sets->misc.edge_jump_bind.is() == bind_false) return; // chưa bind key (no_key) vẫn chạy như toggle
		int flags = global::local->get_flags();
		if (!(flags & FL_ONGROUND)) return;
		if (flags & (FL_INWATER | FL_WATERJUMP)) return;
		cvector vel = global::local->get_velocity();
		float speed = vel.Length2D();
		if (speed < 50.0f) return;
		cvector origin = global::local->get_origin();
		cvector dir = vel * (1.0f / speed);
		cvector ahead = origin + dir * max(20.0f, speed * 0.12f);
		ray_t ray;
		ray.Init(ahead + cvector(0, 0, 8), ahead - cvector(0, 0, 64));
		itracefilter filter;
		filter.skip = global::local;
		trace_t tr = {};
		_engine_trace->trace_ray(ray, MASK_SOLID, &filter, &tr);
		// Không còn mặt đất phía trước theo hướng di chuyển -> nhảy
		if (tr.fraction >= 1.0f)
			global::cmd->buttons |= IN_JUMP;
	}

	void pure_bypass()
	{
		// Patch thật trong engine.dll: bỏ qua đăng ký pure whitelist (xem features/sv_pure.h).
		// Tự bật/tắt đúng theo sets->misc.pure_bypass (set cvar phía client như bản cũ không có tác dụng).
		svpure::apply(sets->misc.pure_bypass);
	}

	void run()
	{
		if (sets->misc.pure_bypass || svpure::g_applied) pure_bypass();

		// Nightmode / ASUS walls chạy cả khi chết hoặc spectate
		nightmode();

		// reset map_changed ở đầu vòng xử lý dù local còn sống hay không
		if (!global::local || !global::local->valid())
		{
			global::map_changed = false;
			return;
		}

		if (sets->misc.fl_spam_always || sets->misc.fl_spam.is() == bind_true)
			_engine->clientcmd_unrestricted("impulse 100");

		short lag_bind = sets->misc.lag_spam.is();
		if ((sets->misc.fakelag_enabled || sets->misc.lag_factor > 0) && (lag_bind == bind_no_key || lag_bind == bind_true))
			lag();
		else
			global::sendpacket = true;

		bool locked = global::lock_cursor ? *global::lock_cursor : (!sets->menu.opened && !sets->menu.panic);
		if (!locked) { global::map_changed = false; return; }

		if (sets->misc.autopistol) autopistol();

		if (sets->misc.autojump) autojump();

		if (sets->misc.autostrafer) autostrafer();

		if (sets->misc.crouch_bhop) crouch_bhop();

		if (sets->misc.fast_ladder) fast_ladder();

		if (sets->misc.circle_strafe) circle_strafe();

		if (sets->misc.edge_jump) edge_jump();

		if (sets->misc.auto_peek) auto_peek();

		if (sets->misc.slow_walk) slow_walk();

		if (sets->misc.fast_stop) fast_stop();

		if (sets->misc.fake_duck) fake_duck();
		
		if ((sets->misc.airstuck.is() == bind_true ||
			(sets->misc.slowmotion.is() == bind_true && sets->misc.sm_speed > 0 && ((GetTickCount64() % sets->misc.sm_speed) == 0))) &&
			!shooting()) 
			global::cmd->tick_count += 200;

		misc::draw::run();
		global::map_changed = false;
	}
}