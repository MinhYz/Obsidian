#pragma once
#include "../sdk/game_core.h"
#include "../sdk/game_defs.h"
#include "../sdk/game_classes.h"
#include "../core/settings.h"
#include "../features/legit_aimbot.h"
#include "surface_draw.h"
#include "d3d_render.h"
namespace events
{
	namespace hvh_log
	{
		struct entry_t { char text[96]; float time; bool incoming; };
		inline entry_t entries[8];
		inline int count = 0;
		inline std::mutex log_mutex;

		inline void add(bool incoming, int dmg, int hitgroup, const char* weapon)
		{
			std::lock_guard<std::mutex> lk(log_mutex);
			if (count >= 8)
			{
				for (int i = 1; i < 8; i++) entries[i - 1] = entries[i];
				count = 7;
			}
			const char* hg = hitgroup == 1 ? "HEAD" : (hitgroup == 2 ? "CHEST" : (hitgroup == 3 ? "STOM" : (hitgroup >= 4 && hitgroup <= 5 ? "ARM" : "LEG")));
			entry_t& e = entries[count++];
			snprintf(e.text, sizeof(e.text), "%s %d (%s) [%s]", incoming ? "IN " : "OUT", dmg, hg, weapon ? weapon : "");
			e.time = global::realtime;
			e.incoming = incoming;
		}
	}

	namespace hitmarker
	{
		inline int damage_did = 0;
		inline int health_left = 0;
		inline int killstreak = 0;
		inline int killstreak2 = 0;
		inline str text = "KILLED";
		inline std::mutex text_mutex;
		inline float timer = 0.f;
		inline float kill_timer = 0.f;

		inline void draw_box(int pos_x, int pos_y, string text_str, int alpha)
		{
			d3d::font::draw(d3d::font::hitmarker_small, pos_x, pos_y, color(20, 255, 20, alpha), DT_CENTER | DT_VCENTER, "%s", text_str.c_str());
		}

		inline void on_fire_event(igameevent* event, const char* name)
		{
			if (!event || !name || strcmp(name, "player_hurt") != 0)
				return;
			if (!_engine)
				return;

			int att_id = _engine->get_player_for_userid(event->get_int("attacker"));
			int vic_id = _engine->get_player_for_userid(event->get_int("userid"));
			if (sets->visuals.enabled && sets->visuals.hvh_damage_log)
			{
				int dmg_hp = event->get_int("dmg_health");
				int hg_id = event->get_int("hitgroup");
				const char* wpn = event->get_string("weapon");
				if (dmg_hp > 0 && global::local_id > 0)
				{
					if (att_id == global::local_id && vic_id > 0 && vic_id != global::local_id) hvh_log::add(false, dmg_hp, hg_id, wpn);
					else if (vic_id > 0 && vic_id == global::local_id) hvh_log::add(true, dmg_hp, hg_id, wpn);
				}
			}
			if (global::local_id > 0 && vic_id == global::local_id && event->get_int("health") == 0)
			{
				killstreak = 0;
			}

			if (global::local_id <= 0 || att_id != global::local_id)
				return;

			health_left = event->get_int("health");

			if (sets->misc.killshot && health_left == 0)
			{
				killstreak2++;
				_engine->clientcmd_unrestricted(str("say Streak Of " + to_str(killstreak2) + "!").c_str());
			}

			if (sets->visuals.enabled && sets->visuals.hitmarker)
			{
				damage_did += event->get_int("dmg_health");
			}

			if (health_left == 0)
			{
				if (sets->visuals.enabled && sets->visuals.hitmarker)
				{
					killstreak++;
					const char* weapon = event->get_string("weapon");
					if (!weapon)
						weapon = "";
					str new_text;
					if (strstr(weapon, "knife")) new_text = "KNIFED";
					else if (event->get_int("hitgroup") == 1) new_text = "HEADSHOT";
					else if (strstr(weapon, "grenade") || strstr(weapon, "flash")) new_text = "GRENADE";
					else new_text = "KILLED";
					if (killstreak > 1) new_text += " X" + std::to_string(killstreak);
					{
						std::lock_guard<std::mutex> lk(text_mutex);
						text = new_text;
					}
					kill_timer = global::realtime + 3.f;
				}
				legit::aimbot::kill_delay = sets->legit.aim.kill_delay != 0.f ? global::curtime + sets->legit.aim.kill_delay : 0.f;
			}
			timer = global::realtime + 4.f;
		}
		
		inline void on_draw()
		{
			// killstreak thuộc Hitmarker (reset trong round_start), killshot dùng killstreak2
			if (!sets->visuals.hitmarker)
			{
				damage_did = 0;
				health_left = 0;
				killstreak = 0;
				timer = 0.f;
				kill_timer = 0.f;
				return;
			}

			if (timer == 0.f && kill_timer == 0.f) return;

			int centerx = global::screen.right / 2;
			int centery = global::screen.bottom / 2;

			if ((timer - global::realtime + 1.f) > 0.f)
			{
				float percent = timer - global::realtime + 1.f;
				int alpha = (int)(70.f * percent);
				string s_did = "did " + to_string(damage_did) + " hp";
				string s_left = "left " + to_string(health_left) + " hp";
				draw_box(centerx - 150, centery, s_did, alpha);
				draw_box(centerx + 150, centery, s_left, alpha);
			}
			else
			{
				damage_did = 0;
				health_left = 0;
				killstreak = 0;
				timer = 0.f;
			}

			if ((kill_timer - global::realtime) > 0.f)
			{
				// frac: 1.0 lúc vừa kill -> 0.0 khi hết 3s, dùng cho cả vị trí bay lên và alpha
				float frac = max(0.0f, min(1.0f, (kill_timer - global::realtime) / 3.f));
				int alpha = (int)(255.f * frac);
				float yf = (float)centery - (centery * 0.25f) * (1.0f - frac) * 0.35f; // trôi nhẹ lên trên, không ra mép
				int y = (int)yf;
				str text_snapshot;
				{
					std::lock_guard<std::mutex> lk(text_mutex);
					text_snapshot = text;
				}
				d3d::font::draw(d3d::font::hitmarker_big, centerx, y, color(255, 20, 20, alpha), DT_CENTER | DT_VCENTER, "%s", text_snapshot.c_str());
			}
			else
			{
				kill_timer = 0.f;
			}
		}
	}

	namespace bomb_timer
	{
		inline bool planted = false;
		inline float explosion_time = 0.f;
		inline float defuse_time = 0.f;
		inline float f_exp_time = 0.f;
		inline float f_def_time = 0.f;

		inline void on_fire_event(igameevent* event, const char* name)
		{
			if (!event || !name) return;
			if (strcmp(name, "bomb_planted") == 0) {
				planted = true;
				explosion_time = 0.f;
				defuse_time = 0.f;
			} else if (strcmp(name, "bomb_exploded") == 0 || strcmp(name, "bomb_defused") == 0) {
				planted = false;
				explosion_time = 0.f;
				defuse_time = 0.f;
			} else if (strcmp(name, "bomb_begindefuse") == 0) {
				f_def_time = event->get_bool("haskit") ? 5.f : 10.f;
				defuse_time = global::curtime + f_def_time;
			} else if (strcmp(name, "bomb_abortdefuse") == 0) {
				defuse_time = 0.f;
			}
		}

		inline void on_draw()
		{
			if (!sets->visuals.enabled || !sets->visuals.bomb_timer || explosion_time == 0.f || !planted || f_exp_time <= 0.f) return;

			float percent = max(0.0f, min(1.0f, ((explosion_time - global::curtime) / f_exp_time)));
			int x = max(0, (int)(global::screen.right * percent));
			int exp_alpha = (explosion_time - global::curtime) > 0.f ? 255 : 0;

			d3d::prim::filled_box(0, 0, x, 20, color((int)(255.f - (255.f * percent)), (int)(255.f * percent), 0));
			if (exp_alpha > 0)
				d3d::font::draw(d3d::font::hitmarker_small, x + 5, 20, color((int)(255.f * percent), (int)(255.f - (255.f * percent)), 0), DT_CENTER, "%.1f", (explosion_time - global::curtime));
			
			if (defuse_time == 0.f || f_def_time <= 0.f) return;

			float percent2 = max(0.0f, min(1.0f, ((defuse_time - global::curtime) / f_def_time)));
			percent = max(0.0f, min(1.0f, ((defuse_time - global::curtime) / f_exp_time)));
			x = max(0, (int)(global::screen.right * percent));

			d3d::prim::filled_box(0, 0, x, 20, color(0, (int)(255.f - (255.f * percent2)), (int)(255.f * percent2)));
			d3d::font::draw(d3d::font::hitmarker_small, x + 5, 10, color(0, (int)(255.f * percent2), (int)(255.f - (255.f * percent2))), DT_CENTER | DT_VCENTER, "%.1f", (defuse_time - global::curtime));
		}
	}

	inline void on_fire_event(igameevent* event, const char* name)
	{
		if (!event || !name) return;
		if (strcmp(name, "round_start") == 0)
		{
			hitmarker::killstreak = 0;
			hitmarker::killstreak2 = 0;
			hitmarker::timer = hitmarker::kill_timer = bomb_timer::defuse_time = bomb_timer::explosion_time = legit::aimbot::kill_delay = 0.f;
			bomb_timer::planted = false;
			{
				std::lock_guard<std::mutex> lk(hvh_log::log_mutex);
				hvh_log::count = 0;
			}
			{
				std::lock_guard<std::mutex> lk(server::sounds_mutex);
				server::sounds.clear();
			}
		}

		hitmarker::on_fire_event(event, name);
		bomb_timer::on_fire_event(event, name);
	}

	inline void on_draw()
	{
		hitmarker::on_draw();
		bomb_timer::on_draw();
		if (sets->visuals.enabled && sets->visuals.hvh_indicators && sets->visuals.hvh_damage_log)
		{
			int y = 240;
			hvh_log::entry_t snapshot[8];
			int snap_count = 0;
			{
				std::lock_guard<std::mutex> lk(hvh_log::log_mutex);
				snap_count = hvh_log::count < 8 ? hvh_log::count : 8;
				for (int i = 0; i < snap_count; i++) snapshot[i] = hvh_log::entries[i];
			}
			for (int i = 0; i < snap_count; i++)
			{
				float age = global::realtime - snapshot[i].time;
				if (age < 0.0f || age > 4.0f) continue;
				int alpha = (int)(255.0f * max(0.0f, 1.0f - age / 4.0f));
				color c = snapshot[i].incoming ? color(255, 80, 80, alpha) : color(120, 255, 140, alpha);
				d3d::font::draw(d3d::font::hitmarker_small, 20, y, c, NULL, "%s", snapshot[i].text);
				y += 18;
			}
		}
	}
}