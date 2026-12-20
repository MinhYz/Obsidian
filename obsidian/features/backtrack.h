#pragma once
#include "../sdk/game_core.h"
#include "../core/state.h"
#include "legit_utils.h"
#include "autowall.h"
#include "../sdk/network.h"
//#include "aimbot.h"
 // TODO: ñäåëàòü ïàïêó äëÿ legit, ñäåëàòü ôàéë misc äëÿ set_points/get_point

inline float tick_interval()
{
	return (_globals && _globals->interval_per_tick > 0.0001f) ? _globals->interval_per_tick : (1.0f / 66.0f);
}
inline int time_to_ticks(float dt)
{
	return (int)(0.5f + dt / tick_interval());
}

namespace legit
{
	//CPLAYERINFOMANAGER -> IPLAYERINFO -> CPLAYERINFO -> ABSORIGIN | ABSANGLES//
	namespace backtrack
	{
		inline constexpr int kMaxTicks = 32;
		inline std::recursive_mutex bt_mutex; // bảo vệ records/best_record giữa game thread & render thread
		inline vector<int> points;

		struct cvecint
		{
			cvector vector;
			int id;
		};

		inline float get_lerp_time_backtrack()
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

		struct crecord
		{
			crecord() { this->valid = false; this->tick = 0; this->id = -1; this->sim_time = 0.f; this->flags = 0; this->have_matrix = false; }

			crecord(int id, centity* entity, vector<cvecint> points, cvector origin, int tick, matrix3x4_t* matrix = nullptr)
			{
				this->origin = origin; // GetAbsOrigin
				this->velocity = entity->get_velocity(); // GetAbsVelocity
				this->points = points;
				this->angles = entity->get_angles(); // GetAbsAngles

				// Không loại record khi angles == (0,0,0) — đó là hướng nhìn hợp lệ
				if (origin.IsZero())
				{
					this->valid = false;
					return;
				}

				this->tick = tick;
				this->flags = entity->get_flags();
				this->id = id;
				this->sim_time = entity->get_simulation_time();
				this->have_matrix = false;

				if (matrix)
				{
					memcpy(this->hitbox_matrix, matrix, sizeof(this->hitbox_matrix));
					this->have_matrix = true;
				}

				this->valid = true;
			}
			
			void set()
			{
				if (!global::cmd || !_ent_list || !_engine || !sets || this->id < 0 || this->id >= 65)
				{
					*this = crecord();
					return;
				}
				if (abs(global::cmd->tick_count - this->tick) > sets->legit.backtrack.ticks)
				{
					*this = crecord();
					return;
				}

				auto entity = _ent_list->get_centity(this->id);

				player_info_t pinfo;
				if (!entity || entity->is_dormant() || !entity->valid() || !_engine->get_playerinfo(this->id, &pinfo))
				{
					*this = crecord();
					return;
				}

				if (time_to_ticks(fabs(entity->get_simulation_time() - this->sim_time)) > sets->legit.backtrack.ticks)
				{
					*this = crecord();
					return;
				}

				// (c) mr-nv <3
				/*entity->set_origin(this->origin); // SetAbsOrigin
				entity->set_velocity(this->velocity); // SetAbsVelocity
				entity->set_flags(this->flags); // ìá ñìåíèòü íà ôîðñ àíèìàöèé èëè îêîëî òîãî? õç
				entity->set_simulation_time(this->sim_time); // SetSimulationTime
				entity->set_angles(this->angles); // SetAbsAngles*/

				global::cmd->tick_count = this->tick;
			}

			inline bool is_valid(centity* entity)
			{
				if (!this->valid || !entity || !global::cmd || !sets) return false;
				int delta = global::cmd->tick_count - this->tick;
				if (delta < 0 || delta > sets->legit.backtrack.ticks + 1) return false;
				return time_to_ticks(fabs(entity->get_simulation_time() - this->sim_time)) <= sets->legit.backtrack.ticks;
			}

			cvector get_point(bool check_visibility, bool check_penetration, centity* entity, float* fov, int* bone_id, qangle* angle = nullptr)
			{
				if (!global::cmd || !global::local || !entity || !fov || !bone_id) return cvector(0.f, 0.f, 0.f);
				const auto viewangle = global::cmd->viewangles + global::local->get_punch() * 2.f;
				const auto eye_pos = global::local->get_eye_pos();

				for (auto p_point : this->points)
				{
					if (p_point.vector.IsZero()) continue;

					bool visible = this->is_visible(entity, p_point.vector);
					bool penetrable = false;
					if (check_penetration && !visible && global::weapon)
					{
						weaponinfo_t w;
						get_weapon_info(global::weapon->get_weaponid(), global::weapon->is_silenced(), w);
						penetrable = rage::autowall::is_penetrable(w, eye_pos, p_point.vector);
					}
					if (check_visibility && !visible && !penetrable) continue;

					auto calced = calc_angle(eye_pos, p_point.vector);
					auto p_fov = get_fov(viewangle, calced);

					*fov = p_fov;
					*bone_id = p_point.id;

					if (angle != nullptr) *angle = calced;
					return p_point.vector;
				}

				return cvector(0.f, 0.f, 0.f);
			}

		private:
			bool is_visible(centity* entity, cvector to)
			{
				if (to.IsZero() || !global::local_observed || !_engine_trace) return false;

				cvector from = global::local_observed->get_eye_pos();
				if (from.IsZero()) return false;

				itracefilter filter;
				filter.skip = global::local_observed;
				filter.target = entity;

				ray_t ray; ray.Init(from, to);

				trace_t trace;

				_engine_trace->trace_ray(ray, MASK_SOLID/*MASK_ALL*/, &filter, &trace);

				return (!trace.allsolid && (trace.m_pEnt == entity || trace.endpos.DistToSqr(from) > to.DistToSqr(from)));
			}

		public:
			vector<cvecint> points;
			cvector origin, velocity;
			qangle angles;
			int tick, flags, id;
			float sim_time;
			matrix3x4_t hitbox_matrix[128];
			bool have_matrix = false;
			bool valid = false;
		};

		inline crecord records[65][kMaxTicks];
		inline crecord best_record = crecord();
		inline float best_fov = 180.f;
		inline float best_score = -1.f;

		inline int hitbox_to_hitgroup(int hb_id)
		{
			if (hb_id == hitbox_head) return hg_head;
			if (hb_id == hitbox_neck || hb_id == hitbox_upper_chest || hb_id == hitbox_chest) return hg_chest;
			if (hb_id == hitbox_stomach || hb_id == hitbox_pelvis) return hg_stomach;
			if (hb_id == hitbox_l_up_arm || hb_id == hitbox_l_low_arm) return hg_leftarm;
			if (hb_id == hitbox_r_up_arm || hb_id == hitbox_r_low_arm) return hg_rightarm;
			if (hb_id == hitbox_l_up_leg || hb_id == hitbox_l_low_leg) return hg_leftleg;
			if (hb_id == hitbox_r_up_leg || hb_id == hitbox_r_low_leg) return hg_rightleg;
			return hg_chest;
		}
		inline bool draw = false;

		inline void clear_player(int id)
		{
			std::lock_guard<std::recursive_mutex> lk(bt_mutex);
			if (id < 0 || id >= 65) return;
			for (int t = 0; t < kMaxTicks; t++)
			{
				records[id][t].points.clear();
				records[id][t].valid = false;
				records[id][t].have_matrix = false;
				records[id][t].tick = 0;
				records[id][t].sim_time = 0.0f;
			}
		}

		inline void clear_all()
		{
			std::lock_guard<std::recursive_mutex> lk(bt_mutex);
			for (int id = 0; id < 65; id++)
				clear_player(id);
		}

		void get_points(centity* entity, matrix3x4_t hitbox_matrix[128], vector<cvecint>& p_points)
		{
			for (auto id : points)
			{
				p_points.push_back({ entity->get_hitbox(id, hitbox_matrix, global::curtime), id });
			}
		}

		void/*cvector*/ get_point(centity* entity, vector<cvecint> p_points, float* fov, cvector eye_pos, qangle viewangle)
		{
			//cvector best_point = cvector();

			for (auto point : p_points)
			{
				auto p_fov = get_fov(viewangle, calc_angle(eye_pos, point.vector));

				if (p_fov < *fov)
				{
					//best_point = point;
					*fov = p_fov;
				}
			}

			//return best_point;
		}

		void add(int id, centity* entity, vector<cvecint> p_points, cvector origin, matrix3x4_t* matrix = nullptr)
		{
			std::lock_guard<std::recursive_mutex> lk(bt_mutex);
			if (id < 0 || id >= 65 || !global::cmd || !entity || !sets || sets->legit.backtrack.ticks <= 0) return;
			if (!_globals || _globals->interval_per_tick <= 0.0f) return;
			int max_t = max(1, min(kMaxTicks, sets->legit.backtrack.ticks));
			// Tick ước lượng theo sim_time + lerp (đúng lag compensation) thay vì cmd->tick_count
			float sim = entity->get_simulation_time();
			int rec_tick = (int)(0.5f + (sim + get_lerp_time_backtrack()) / _globals->interval_per_tick);
			crecord new_record(id, entity, p_points, origin, rec_tick, matrix);
			if (!new_record.valid) return;
			int slot = rec_tick % kMaxTicks;
			if (slot < 0) slot += kMaxTicks;
			records[id][slot] = new_record;
		}

		void start()
		{
			std::lock_guard<std::recursive_mutex> lk(bt_mutex);
			if (sets->legit.backtrack.enabled && !sets->misc.antismac)
			{
				misc::set_points(points, sets->legit.backtrack.hitbox);
				backtrack::best_record.valid = false;
				backtrack::best_fov = 9999.f;
				backtrack::best_score = -1.f;
			}
		}

		void find(int id, centity* entity, cvector eye_pos, qangle viewangle)
		{
			std::lock_guard<std::recursive_mutex> lk(bt_mutex);
			if (id < 0 || id >= 65 || !global::cmd || !global::weapon || !entity || !sets || sets->legit.backtrack.ticks <= 0) return;
			int max_t = max(1, min(kMaxTicks, sets->legit.backtrack.ticks));
			// records được ghi theo slot = rec_tick % kMaxTicks, quét đủ slot rồi lọc theo ticks
			for (int tick = 0; tick < kMaxTicks; tick++)
			{
				if (!records[id][tick].valid) continue;

				auto* record = &records[id][tick];

				if (abs(global::cmd->tick_count - record->tick) > (max_t + 1))
				{
					*record = crecord();
					continue;
				}

				// Trừ latency mạng để không loại nhầm record còn hợp lệ theo ping
				float latency = 0.0f;
				if (_clientstate && !IsBadReadPtr(_clientstate, 0x14) && _clientstate->m_NetChannel)
				{
					INetChannelInfo* ni = (INetChannelInfo*)_clientstate->m_NetChannel;
					latency = ni->GetLatency(0);
				}
				float delta_time = fabsf(entity->get_simulation_time() - record->sim_time) - latency;
				if (delta_time > 0.0f && time_to_ticks(delta_time) > max_t)
				{
					*record = crecord();
					continue;
				}

				if (!global::local) continue;
				if (global::weapon->get_weaponid() == weapon_knife)
				{
					auto distance = cvector(global::local->get_origin() - record->origin).Length2D();

					if (distance <= best_fov)
					{
						best_fov = distance;
						best_record = *record;
					}
				}
				else
				{
					if (record->points.empty())
					{
						*record = crecord();
						continue;
					}

					float fov = 180.f;
					get_point(entity, record->points, &fov, eye_pos, viewangle);

					if (sets->legit.backtrack.select_mode == 0)
					{
						if (fov <= best_fov)
						{
							best_fov = fov;
							best_record = *record;
						}
					}
					else if (!record->points.empty())
					{
						// Selection modes: score record by visible/damage/lethal/hitchance-ish
						cvector test_pt = record->points[0].vector;
						float f2 = 180.f; int bid = -1; qangle ang;
						cvector pt = record->get_point(false, false, entity, &f2, &bid, &ang);
						if (!pt.IsZero()) test_pt = pt;
						bool vis = is_visible(entity, test_pt);
						float dmg = 0.0f;
						if (vis && global::weapon)
						{
							weaponinfo_t wi = {};
							get_weapon_info(global::weapon->get_weaponid(), global::weapon->is_silenced(), wi);
							dmg = (float)wi.iDamage;
							if (dmg <= 0.0f) dmg = 20.0f;
							rage::autowall::scale_damage_target(hitbox_to_hitgroup(bid), dmg, entity, rage::autowall::get_armor_ratio(global::weapon->get_weaponid()));
						}
						float score = (vis ? 1000.0f : 0.0f) + dmg;
						if (sets->legit.backtrack.select_mode == 2 && dmg >= (float)entity->get_hp()) score += 2000.0f;
						if (sets->legit.backtrack.select_mode == 3) score += (180.0f - fov) * 4.0f;
						score -= fabsf(global::cmd->tick_count - record->tick) * 0.5f;
						if (score > best_score)
						{
							best_score = score;
							best_record = *record;
						}
					}
				}
			}
		}

		void loop(int id, centity* entity, matrix3x4_t hitbox_matrix[128])
		{
			std::lock_guard<std::recursive_mutex> lk(bt_mutex);
			if (!sets->legit.backtrack.enabled || points.empty() || sets->misc.antismac)
				return;

			//auto hitbox = entity->get_hitbox(hitbox_head, hitbox_matrix, global::curtime);
			const auto eye_pos = global::local->get_eye_pos();
			const auto viewangle = global::cmd->viewangles + global::local->get_punch() * 2.f;
			float fov = 180.f;
			//int bone_id = -1;
			vector<cvecint> p_points;

			if (global::weapon->get_weaponid() != weapon_knife)
			{
				get_points(entity, hitbox_matrix, p_points);
				get_point(entity, p_points, &fov, eye_pos, viewangle);
			}

			const auto origin = entity->get_origin();

			backtrack::add(id, entity, p_points, origin, hitbox_matrix);
			backtrack::find(id, entity, eye_pos, viewangle);

			if (sets->legit.backtrack.select_mode == 0)
			{
				const float new_best_fov = global::weapon->get_weaponid() == weapon_knife ? cvector(global::local->get_origin() - origin).Length2D() : fov;
				if (new_best_fov <= backtrack::best_fov)
				{
					best_record = crecord();
					best_fov = new_best_fov;
				}
			}
		}

		void end()//ïèñüêà
		{
			std::lock_guard<std::recursive_mutex> lk(bt_mutex);
			if (!sets->legit.backtrack.enabled || points.empty() || sets->misc.antismac)
			{
				draw = false;
				return;
			}

			draw = sets->legit.backtrack.style[0] || sets->legit.backtrack.style[1];

			if (!best_record.valid) return;

			if (global::weapon->get_weaponid() == weapon_knife)
			{
				if (!(global::cmd->buttons & IN_ATTACK) || global::weapon->next_primary_attack() > global::curtime)
					if (!(global::cmd->buttons & IN_ATTACK2) || global::weapon->next_secondary_attack() > global::curtime)
						return;
			}
			else if (global::weapon->get_clip1() <= 0 ||  !(global::cmd->buttons & IN_ATTACK) || global::weapon->next_primary_attack() > global::curtime)
				return;

			best_record.set();
		}
	}
}