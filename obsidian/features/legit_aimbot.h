#pragma once
#include "legit_utils.h"
#include "backtrack.h"
#include "autowall.h"
namespace legit
{
	namespace aimbot
	{
// TODO : çàìåíèòü íà êâàðû êññ
#define m_yaw 0.022f
#define m_pitch 0.022f

		inline float read_sensitivity()
		{
			if (_cvar)
			{
				auto cv = _cvar->find_var("sensitivity");
				if (cv && cv->m_fValue > 0.01f) return cv->m_fValue;
			}
			return 3.4f;
		}

		vector<int> points;
		qangle old_punch(0.f, 0.f, 0.f);
		float kill_delay = 0.f;
		float shot_delay = 0.f;
		float best_fov = 180.f;
		//int best_bone = -1;
		int best_id = -1;
		int sticky_target_id = -1;
		bool undo = false;
		//bool smac_delay = false;

		short get_priority(int hitbox)
		{
			switch (hitbox)
			{
			case hitbox_head: return 5; break;
			case hitbox_upper_chest: case hitbox_chest: return 4; break;
			case hitbox_pelvis: return 3; break;
			case hitbox_r_up_leg: case hitbox_l_up_leg:
			case hitbox_r_low_leg: case hitbox_l_low_leg:
				return 2; break;
			case hitbox_l_up_arm: case hitbox_r_up_arm:
			case hitbox_l_low_arm: case hitbox_r_low_arm:
				return 1; break;
			}

			return -1;
		}

		void drop()
		{
			old_punch = qangle();
			best_fov = cvar(ragemode).value ? 9999.f : 180.f;
			shot_delay = 0.f;
			//best_bone = -1;
			best_id = -1;
			//smac_delay = false;
			if (cvar(ragemode).value && sets->rage.autoshoot && undo)
				send_mouse(0, 0, MOUSEEVENTF_LEFTUP);
		}

		void check_backtrack(int player_id, bool check_visibility, bool check_penetration, float* fov, int* bone_id, int* tick, centity* entity, qangle* angle, short* best_priority, cvector* point)
		{
			if (player_id < 0 || player_id >= 65 || !global::cmd) return;
			int max_ticks = max(1, min(backtrack::kMaxTicks, sets->legit.backtrack.ticks));
			if (sets->legit.backtrack.enabled && !points.empty() && !sets->misc.antismac)
			{
				std::lock_guard<std::recursive_mutex> btlk(backtrack::bt_mutex);
				// records lưu theo slot rec_tick % 14 -> quét đủ 14 slot, lọc theo ticks
				for (int id = 0; id < backtrack::kMaxTicks; id++)
				{
					if (!backtrack::records[player_id][id].valid) continue;
					auto record = &backtrack::records[player_id][id];
					if (abs(global::cmd->tick_count - record->tick) > (max_ticks + 1) ||
						fabs(entity->get_simulation_time() - record->sim_time) >= 0.2f || record->points.empty()) continue;
					float p_fov = -1.f;
					int p_bone = -1;
					qangle p_angle(0.f, 0.f, 0.f);
					auto p_point = record->get_point(check_visibility, check_penetration, entity, &p_fov, &p_bone, &p_angle);
					auto priority = get_priority(p_bone);
					if (priority > *best_priority)
					{
						*point = p_point;
						*fov = p_fov;
						*bone_id = p_bone;
						*tick = id;

						if (angle != nullptr) *angle = p_angle;

						*best_priority = priority;
					}
				}
			}
		}

		inline cvector predict_target_point(centity* entity, const cvector& point)
		{
			if (!sets->legit.aim.predicted_position || !entity) return point;
			float lat = 0.0f;
			if (_clientstate && !IsBadReadPtr(_clientstate, 0x14) && _clientstate->m_NetChannel)
			{
				INetChannelInfo* ni = (INetChannelInfo*)_clientstate->m_NetChannel;
				lat = ni->GetAvgLatency(0) * 0.5f;
			}
			lat = max(0.0f, min(0.25f, lat + 0.015f));
			cvector vel = entity->get_velocity();
			if (vel.LengthSqr() > 250000.0f || vel.LengthSqr() < 1.0f) return point; // bỏ teleport / đứng yên
			cvector out = point + vel * lat;
			return out.IsValid() && !out.IsZero() ? out : point;
		}

		inline float effective_fov(centity* entity)
		{
			float base = sets->legit.aim.fov;
			if (base <= 0.0f) return base;
			if (sets->legit.aim.fov_selection == 1) // Dynamic: giảm nhẹ khi đứng yên, mở rộng khi di chuyển
			{
				float spd = global::local ? global::local->get_velocity().Length2D() : 0.0f;
				base *= 0.7f + 0.6f * min(1.0f, spd / 250.0f);
			}
			else if (sets->legit.aim.fov_selection == 2 && entity && global::local) // Distance-based
			{
				float dist = (entity->get_origin() - global::local->get_origin()).Length();
				base *= 1.0f + min(1.0f, dist / 2000.0f) * 0.5f;
			}
			if (sets->legit.aim.per_weapon && global::weapon)
			{
				int wt = global::weapon->get_type();
				if (wt == weap_snip) base *= 0.80f;
				else if (wt == weap_pistol) base *= 1.25f;
				else if (wt == weap_sub) base *= 1.08f;
			}
			return base;
		}

		cvector get_point(int player_id, bool check_visibility, bool check_penetration, vector<int> check_points, centity* entity, float* fov, int* bone_id, int* tick, matrix3x4_t hitbox_matrix[128], qangle* angle = nullptr)
		{
			cvector point(0.f, 0.f, 0.f);
			const auto viewangle = global::cmd->viewangles + global::local->get_punch() * 2.f;
			// #26: eye position dự đoán 1 tick
			local_prediction_t lpred = predict_local_state(global::local, global::cmd);
			const auto eye_pos = lpred.eye.IsZero() ? global::local->get_eye_pos() : lpred.eye;

			if (check_points.size() == 1)
			{
				point = entity->get_hitbox(check_points.at(0), hitbox_matrix, global::curtime);
				if (!point.IsZero()) point = predict_target_point(entity, point);
				if (point.IsZero())
				{
					point = cvector(0.f, 0.f, 0.f);
					if (cvar(ragemode).value)
					{
						short best_priority = -1;
						check_backtrack(player_id, check_visibility, check_penetration, fov, bone_id, tick, entity, angle, &best_priority, &point);
					}
					return point;
				}

				bool visible = is_visible(entity, point);
				bool penetrable = false;
				if (check_penetration && !visible && global::weapon)
				{
					weaponinfo_t w;
					get_weapon_info(global::weapon->get_weaponid(), global::weapon->is_silenced(), w);
					penetrable = rage::autowall::is_penetrable(w, eye_pos, point);
				}
				if ((check_visibility && !visible) && !penetrable)
				{
					point = cvector(0.f, 0.f, 0.f);
					if (cvar(ragemode).value)
					{
						short best_priority = -1;
						check_backtrack(player_id, check_visibility, check_penetration, fov, bone_id, tick, entity, angle, &best_priority, &point);
					}
					return point;
				}
				auto calced = calc_angle(eye_pos, point);
				*fov = get_fov(viewangle, calced);
				*bone_id = check_points.at(0);
				if (angle != nullptr) *angle = calced;
				if (cvar(ragemode).value)
				{
					short best_priority = get_priority(*bone_id);
					check_backtrack(player_id, check_visibility, check_penetration, fov, bone_id, tick, entity, angle, &best_priority, &point);
				}
			}
			else if (cvar(ragemode).value)
			{
				short best_priority = -1;

				for (auto id : check_points)
				{
					auto p_point = entity->get_hitbox(id, hitbox_matrix, global::curtime);
					if (p_point.IsZero()) continue;
					p_point = predict_target_point(entity, p_point);

					bool visible = is_visible(entity, p_point);
					bool penetrable = false;
					if (check_penetration && !visible && global::weapon)
					{
						weaponinfo_t w;
						get_weapon_info(global::weapon->get_weaponid(), global::weapon->is_silenced(), w);
						penetrable = rage::autowall::is_penetrable(w, eye_pos, p_point);
					}
					
					if ((check_visibility && !visible) &&
						!penetrable/*entity->visible(p_point)*/) continue;

					auto calced = calc_angle(eye_pos, p_point);
					auto p_fov = get_fov(viewangle, calced);

					auto priority = get_priority(id);
					if (priority > best_priority)
					{
						point = p_point;
						*fov = p_fov;
						*bone_id = id;
						*tick = -1;

						if (angle != nullptr) *angle = calced;

						best_priority = priority;
					}
				}

				check_backtrack(player_id, check_visibility, check_penetration, fov, bone_id, tick, entity, angle, &best_priority, &point);
			}
			else
			{
				float best_dist = 180.f;
				for (auto id : check_points)
				{
					auto p_point = entity->get_hitbox(id, hitbox_matrix, global::curtime);
					if (p_point.IsZero()) continue;
					p_point = predict_target_point(entity, p_point);

					if (check_visibility && !is_visible(entity, p_point)/*entity->visible(p_point)*/) continue;

					auto calced = calc_angle(eye_pos, p_point);
					auto p_fov = get_fov(viewangle, calced);

					if (p_fov < best_dist)
					{
						point = p_point;
						best_dist = p_fov;
						*fov = best_dist;
						*bone_id = id;

						if (angle != nullptr) *angle = calced;
					}
				}
			}

			return point;
		}

		inline bool get_smooth_ready();

		inline bool should_aim()
		{
			const bool hold_key = (sets->legit.aim.aim_usage == 1) && (global::key[VK_LBUTTON] || global::key[VK_RBUTTON]);
			const bool usage_allows = (sets->legit.aim.aim_usage == 0) || hold_key || ((global::cmd && (global::cmd->buttons & IN_ATTACK)) != 0);
			return (!points.empty() && global::weapon && global::cmd && global::local && global::weapon->get_weaponid() != weapon_knife && ((cvar(ragemode).value && sets->rage.autoshoot) || usage_allows) && best_id != -1 && get_smooth_ready() && global::weapon->get_clip1() > 0);
		}

		inline bool aim_allowed_by_usage()
		{
			if (sets->legit.aim.aim_usage == 1) return global::key[VK_LBUTTON] || global::key[VK_RBUTTON];
			if (sets->legit.aim.aim_usage == 2) return (global::cmd && (global::cmd->buttons & IN_ATTACK));
			return true;
		}

		float humanize(int axis)
		{
			if (sets->legit.aim.humanize[axis] <= 0.01f) return 0.f;
			// jitter nhỏ ± theo % humanize, không làm triệt tiêu smoothing
			float mag = fmin(0.05f, sets->legit.aim.humanize[axis] * 0.002f);
			float rnd = (float)(rand() % 2001) / 1000.f - 1.f; // [-1..1]
			return rnd * mag;
		}

		inline float get_smooth(int axis)
		{
			float sm = fmin(fmax(sets->legit.aim.smooth[axis], 0.f), 100.f);
			// 0..100 -> hệ số (0.02..1.0), không bao giờ chạm 0
			float base = 1.f - (sm / 101.f);
			base = fmax(0.02f, base + humanize(axis));
			if (sets->legit.aim.smooth_curve == 1) base = powf(base, 0.70f); // Fast start (ease-out)
			else if (sets->legit.aim.smooth_curve == 2) base = powf(base, 1.35f); // Slow start (ease-in)
			return fmin(fmax(base, 0.02f), 1.f);
		}

		inline bool get_smooth_ready()
		{
			// kill_delay dùng chung mốc global::curtime
			return kill_delay <= global::curtime;
		}

		inline qangle angle_to_screen(qangle angle)
		{
			float sens = read_sensitivity();
			return qangle(-(angle.y / (sens * m_yaw)), angle.x / (sens * m_pitch), 0.f);
		}

		void start()
		{

			// Theo dõi flash bằng mốc thời gian kết thúc (m_flFlashDuration không tự giảm trong CS:S)
			static float last_flash_dur = 0.0f;
			static float flash_end_time = 0.0f;
			static float last_flash_curtime = 0.0f;
			if (global::curtime < last_flash_curtime) { last_flash_dur = 0.0f; flash_end_time = 0.0f; } // map change
			last_flash_curtime = global::curtime;
			if (global::local)
			{
				float dur = global::local->get_flash_duration();
				if (dur > 0.01f && fabsf(dur - last_flash_dur) > 0.01f)
					flash_end_time = global::curtime + min(dur, 5.0f);
				last_flash_dur = dur;
			}
			if (sets->legit.aim.disable_flashed && global::local && global::curtime < flash_end_time)
			{
				drop();
				return;
			}
			if (sets->legit.aim.disable_in_jump && global::local && !(global::local->get_flags() & FL_ONGROUND))
			{
				drop();
				return;
			}
			if (sets->legit.aim.disable_in_smoke && global::local && is_in_smoke(global::local->get_eye_pos()))
			{
				drop();
				return;
			}
			if (!aim_allowed_by_usage())
			{
				drop();
				return;
			}

			if (sets->legit.aim.fov > 0.f)
			{
				misc::set_points(points, sets->legit.aim.hitbox);

				if (cvar(ragemode).value || global::curtime >= kill_delay || sets->legit.aim.kill_delay == 0.f)
					kill_delay = 0.f;

				if (!should_aim())
					drop();
			}
		}

		void loop(int id, centity* entity, matrix3x4_t hitbox_matrix[128])
		{
			if (sets->rage.enabled || sets->legit.aim.fov == 0.f || points.empty() || should_aim())
				return;

			float fov = 180.f;
			float dist = 9999.f;
			int bone_id = -1;
			int tick = -1;
			auto point = get_point(id, true, cvar(ragemode).value && sets->rage.autowall, points, entity, &fov, &bone_id, &tick, hitbox_matrix);

			if (point.IsZero() || bone_id == -1) return;

			if (id == best_id && fov > effective_fov(entity))
			{
				best_id = -1;
				best_fov = 180.f;
			}

			float fov_lim = effective_fov(entity);
			float fov_eff = fov;
			if (sets->legit.aim.sticky_aim && id == sticky_target_id && fov <= fov_lim * 1.25f)
				fov_eff *= 0.55f;
			if (!cvar(ragemode).value && fov <= fov_lim && fov_eff <= best_fov)
			{
				best_fov = fov_eff;
				best_id = id;
			}
			else if (cvar(ragemode).value && fov <= fov_lim && (dist = (point - global::local->get_origin()).Length()) <= best_fov)
			{
				best_fov = dist;
				best_id = id;
			}
		}

		void end()
		{
			//if (global::key_click[VK_NUMPAD9])
			//	send_mouse(10, 0, MOUSEEVENTF_MOVE);
			//if (global::key_click[VK_NUMPAD8])
			//	send_mouse(0, 10, MOUSEEVENTF_MOVE);

			// TODO : ñäåëàé ôèêñ ëó÷øå, ÷åì viewangles.x < -87.f || viewangles.x > 87.f
			// P.S. : èñïîëüçîâàòü trace_forward äëÿ ïðîâåðêè íà âðàãà ïîä ïðèöåëîì
			// P.P.S: ïðè÷èíà - íà÷èíàåò íååñòåñòâåííî âåðòåòüñÿ
			if (sets->legit.aim.fov <= 0.f || points.empty() || !should_aim() || (!cvar(ragemode).value && (global::cmd->viewangles.x < -87.f || global::cmd->viewangles.x > 87.f))) return;

			// Không gọi update_acc_penalty() thủ công: engine đã cập nhật mỗi frame (tránh decay kép)

			if (sets->legit.aim.auto_scope && global::weapon && global::weapon->get_type() == weap_snip && global::local && !global::local->is_scoped())
			{
				static float next_legit_scope = 0.0f;
				static float last_scope_curtime = 0.0f;
				if (global::curtime < last_scope_curtime) next_legit_scope = 0.0f;
				last_scope_curtime = global::curtime;
				if (global::curtime >= next_legit_scope)
				{
					global::cmd->buttons |= IN_ATTACK2;
					next_legit_scope = global::curtime + 0.25f;
				}
				return;
			}
			if (best_id < 0 || best_id >= 65 || !_ent_list || !_engine) { drop(); return; }

			// Reaction time & sticky target
			static int reaction_target = -1;
			static float reaction_started = 0.0f;
			static float last_react_curtime = 0.0f;
			if (global::curtime < last_react_curtime) { reaction_target = -1; reaction_started = 0.0f; }
			last_react_curtime = global::curtime;
			if (reaction_target != best_id)
			{
				reaction_target = best_id;
				reaction_started = global::curtime;
			}
			if (sets->legit.aim.reaction_time > 0.0f && (global::curtime - reaction_started) < sets->legit.aim.reaction_time)
				return;

			centity* entity = _ent_list->get_centity(best_id);
			player_info_t pinfo;
			if (!entity || !entity->valid() || !_engine->get_playerinfo(best_id, &pinfo))
			{
				drop();
				return;
			}
			if (sets->legit.aim.sticky_aim) sticky_target_id = best_id;

			matrix3x4_t hitbox_matrix[128];

			if (!entity->get_hitbox_matrix(hitbox_matrix, global::curtime)) return;

			qangle angle(0.f, 0.f, 0.f);
			float fov = 180.f;
			int bone_id = -1;
			int tick = -1;
			//bool visible = entity->hitbox_visible(best_bone, hitbox_matrix);
			//auto point = visible ? 
			//			 entity->get_hitbox(best_bone, hitbox_matrix, global::curtime) :
			//			 get_point(entity, &fov, &best_bone, hitbox_matrix, &angle);
			auto point = get_point(best_id, true, cvar(ragemode).value && sets->rage.autowall, points, entity, &fov, &bone_id, &tick, hitbox_matrix, &angle);
			//if (point.IsZero() || bone_id == -1) return;

			//if (visible) angle = calc_angle(global::local->get_eye_pos(), point);
			//if (angle.IsZero()) return;

			//if (visible) fov = get_fov(global::cmd->viewangles + global::local->get_punch() * 2.f, angle);
			if (fov > effective_fov(entity) || point.IsZero() || bone_id == -1 || angle.IsZero())
			{
				drop();
				return;
			}

			auto punch = global::local->get_punch();
			//auto punch_delta = (punch - old_punch);
			//punch_delta.x *= sets->legit.aim.rcs[0];
			//punch_delta.y *= sets->legit.aim.rcs[1];

			bool rcs_enabled = cvar(ragemode).value || (sets->legit.aim.enable_rcs && sets->legit.aim.rcs[0] > 0.01f && sets->legit.aim.rcs[1] > 0.01f);
			if (!punch.IsZero() && punch.Length() < 150.f && rcs_enabled && (cvar(ragemode).value ||
				(server::local.type != weap_pistol && server::local.type != weap_snip && global::local->get_shots() > 2 &&
				global::key_timer[VK_LBUTTON] != 0.f && (global::realtime - global::key_timer[VK_LBUTTON]) > 0.2f)))
			{
				angle.x -= punch.x * (cvar(ragemode).value ? 2.f : sets->legit.aim.rcs[0]);
				angle.y -= punch.y * (cvar(ragemode).value ? 2.f : sets->legit.aim.rcs[1]);
				global::legit_rcs_applied = true;
			}

			if (sets->legit.aim.auto_crouch && global::local && (global::local->get_flags() & FL_ONGROUND))
				global::cmd->buttons |= IN_DUCK;
			if (sets->legit.aim.auto_stop && global::local && (global::local->get_flags() & FL_ONGROUND) && (global::cmd->buttons & IN_ATTACK))
			{
				cvector lv = global::local->get_velocity();
				float spd = lv.Length2D();
				if (spd < 5.0f) { global::cmd->forwardmove = 0.0f; global::cmd->sidemove = 0.0f; }
				else
				{
					cvector dir = lv * (-1.0f / spd);
					Vector fwd, right, up;
					AngleVectors(global::cmd->viewangles, &fwd, &right, &up);
					fwd.z = 0.0f; right.z = 0.0f;
					VectorNormalize(fwd); VectorNormalize(right);
					global::cmd->forwardmove = max(-450.0f, min(450.0f, (fwd.x * dir.x + fwd.y * dir.y) * 450.0f));
					global::cmd->sidemove = max(-450.0f, min(450.0f, (right.x * dir.x + right.y * dir.y) * 450.0f));
				}
			}
			//old_punch = punch;
			// Silent aim: ghi thẳng góc aim vào usercmd (server nhận) nhưng không xoay camera client
			if (sets->legit.aim.silent_mode >= 2 && !cvar(ragemode).value)
			{
				global::cmd->viewangles = angle;
				normalize_angle(global::cmd->viewangles);
				return;
			}
			auto delta = angle - global::cmd->viewangles;

			normalize_angle(delta);

			if (delta.IsZero()) return;

			float smx = get_smooth(0), smy = get_smooth(1);
			const bool use_other_smooth = !cvar(ragemode).value && !sets->legit.aim.use_first_bullet_settings &&
				sets->legit.aim.other_fov > 0.f && global::local && global::local->get_shots() > 0;
			if (use_other_smooth)
			{
				if (sets->legit.aim.other_smooth[0] > 0.f) smx = 1.f - min(100.f, sets->legit.aim.other_smooth[0]) / 101.f;
				if (sets->legit.aim.other_smooth[1] > 0.f) smy = 1.f - min(100.f, sets->legit.aim.other_smooth[1]) / 101.f;
			}
			delta.x *= cvar(ragemode).value ? 1.f : smx;
			delta.y *= cvar(ragemode).value ? 1.f : smy;

			if (sets->misc.antismac)
			{
				auto screen = angle_to_screen(delta);

				//if (!cvar(ragemode).value || (sets->rage.autoshoot && (global::weapon->next_primary_attack() - global::curtime) <= 0.f))
				send_mouse((int)screen.x, (int)screen.y, MOUSEEVENTF_MOVE);

				if (cvar(ragemode).value)
				{
					//if (sets->rage.autoscope) send_key(VK_RBUTTON, true);
					if (sets->rage.autoshoot)
					{
						if (global::weapon->next_primary_attack() <= global::curtime && !undo)
						{
							send_mouse(0, 0, MOUSEEVENTF_LEFTDOWN);
							undo = true;
						}
						else
						{
							send_mouse(0, 0, MOUSEEVENTF_LEFTUP);
							undo = false;
						}
					}

					if (sets->rage.autostop)
					{
						send_key(0x57, false);
						send_key(0x41, false);
						send_key(0x53, false);
						send_key(0x44, false);
					}
				}
			}
			else
			{
				if (!cvar(ragemode).value && shot_delay == 0.f && sets->legit.aim.shot_delay != 0.f)
					shot_delay = global::curtime + sets->legit.aim.shot_delay;

				bool use_other = !sets->legit.aim.use_first_bullet_settings && sets->legit.aim.other_fov > 0.f && global::local->get_shots() > 0;
				float cur_fov_limit = use_other ? sets->legit.aim.other_fov : sets->legit.aim.fov;
				// Chỉ áp dụng giới hạn other_fov khi thực sự dùng other settings;
				// còn lại đã được kiểm tra bằng effective_fov(entity) ở trên (dynamic/distance/per-weapon).
				if (use_other && fov > cur_fov_limit) return;
				if (shot_delay > global::curtime && global::local->get_shots() == 0) global::cmd->buttons &= ~IN_ATTACK;

				float pred_inacc = 0.0f, pred_spread = 0.0f;
				get_predicted_accuracy(global::local, global::cmd, global::weapon, pred_inacc, pred_spread);
				float pred_hitchance = 1.f - (pred_spread * pred_inacc * 10000.f);
				if (!cvar(ragemode).value || ((global::weapon->next_primary_attack() - global::curtime) <= 0 &&
					cvar(ragemode).value && pred_hitchance >= sets->rage.hitchance))
					global::cmd->viewangles += delta;

				normalize_angle(global::cmd->viewangles);

				if (cvar(ragemode).value)
				{
					//if (sets->rage.autoscope) global::cmd->buttons |= IN_ATTACK2;
					if (cvar(ragemode).value && 
						pred_hitchance >= sets->rage.hitchance && sets->rage.autoshoot && 
						(global::weapon->next_primary_attack() - global::curtime) <= 0.f)
						global::cmd->buttons |= IN_ATTACK;
					{
						std::lock_guard<std::recursive_mutex> btlk(backtrack::bt_mutex);
						backtrack::best_record = (tick < 0 || tick >= backtrack::kMaxTicks || best_id < 0 || best_id >= 65) ? backtrack::crecord() : backtrack::records[best_id][tick];
					}
					if (sets->rage.autostop) global::cmd->sidemove = global::cmd->forwardmove = global::cmd->upmove = 0;
					if (!sets->rage.silent) _engine->set_viewangles(global::cmd->viewangles);
				}
				else _engine->set_viewangles(global::cmd->viewangles);

				global::cmd->mousedx -= static_cast<short>(delta.y / 0.0748f);
				global::cmd->mousedy += static_cast<short>(delta.x / 0.0748f);
			}
		}
	}
}