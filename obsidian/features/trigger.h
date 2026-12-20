#pragma once
#include "../sdk/game_core.h"
#include "../sdk/game_defs.h"
#include "../sdk/game_classes.h"
#include "../hooks/d3d_render.h"
#include "../hooks/surface_draw.h"
using namespace surf;
using namespace d3d;
#include "../core/math_utils.h"
#include "../sdk/trace_utils.h"
#include "../core/settings.h"
namespace legit
{
	namespace trigger
	{
		bool undo = false;
		float timer = 0.f;

		// Dùng trace.hitgroup (1..7) thay vì hitbox ID cứng để đúng trên mọi model
		bool valid_hitbox(int hitgroup)
		{
			switch (hitgroup)
			{
			case 1: /* head */
				return sets->legit.trigger.hitbox[0];
			case 2: /* chest */
				return sets->legit.trigger.hitbox[1];
			case 3: /* stomach */
				return sets->legit.trigger.hitbox[2];
			case 4: case 5: /* arms */
				return sets->legit.trigger.hitbox[3];
			case 6: case 7: /* legs */
				return sets->legit.trigger.hitbox[4];
			}
			return false;
		}

		// ÿ íå çíàþ êàê ýòî íàçâàòü
		void trace_forward(qangle viewangle, cvector position, centity* skip, trace_t* trace, float distance, unsigned int mask = 0x46004003)
		{
			if (!trace) return;
			*trace = trace_t();
			if (!_engine_trace) return;

			cvector pos(0.f, 0.f, 0.f);
			anglevectors(viewangle, &pos);
			if (pos.IsZero()) return;
			pos *= distance;
			pos += position;

			itracefilter filter;
			filter.skip = skip;

			ray_t ray; ray.Init(position, pos);

			_engine_trace->trace_ray(ray, /*MASK_SOLID*/mask, &filter, trace);
		}

		inline bool weapon_can_trigger()
		{
			if (!global::weapon) return false;
			int id = global::weapon->get_weaponid();
			if (id == weapon_none || id == weapon_knife || id == weapon_c4 ||
				id == weapon_he_grenade || id == weapon_flashbang || id == weapon_smoke_grenade)
				return false;
			return global::weapon->get_clip1() > 0;
		}

		void start()
		{
			if (!sets->legit.trigger._enabled || !weapon_can_trigger())
				return;

			if (undo)
			{
				send_mouse(0, 0, MOUSEEVENTF_LEFTUP);
				undo = false;
			}

			//if (timer <= global::curtime)
			//	timer = 0.f;
		}

		// TODO: óëó÷øèòü distance (ðàçíàÿ äàëüíîñòü ïîðàæåíèÿ ó êàæäîãî îðóæèÿ)
		void end()
		{
			short bind = sets->legit.trigger.bind.is();
			if (!sets->legit.trigger._enabled || !global::local || !global::cmd || !weapon_can_trigger() || (bind != bind_no_key && bind != bind_true) || global::weapon->next_primary_attack() > global::curtime)
				return;

			const bool is_sniper = global::weapon && global::weapon->get_type() == weap_snip;
			if (sets->legit.trigger.scope_only && is_sniper && !global::local->is_scoped())
				return;
			if (sets->legit.trigger.auto_scope && is_sniper && !global::local->is_scoped())
			{
				static float next_scope = 0.0f;
				static float last_scope_curtime = 0.0f;
				if (global::curtime < last_scope_curtime) next_scope = 0.0f;
				last_scope_curtime = global::curtime;
				if (global::curtime >= next_scope)
				{
					global::cmd->buttons |= IN_ATTACK2;
					next_scope = global::curtime + 0.25f;
				}
				return;
			}

			trace_t trace = {};
			trace_forward(global::cmd->viewangles + (global::local->get_punch() * 2.f), global::local->get_eye_pos(), global::local, &trace, 8192.f);

			static DWORD last_target = 0;
			static float target_seen_at = 0.0f;
			static float last_trg_curtime = 0.0f;
			if (global::curtime < last_trg_curtime) { last_target = 0; target_seen_at = 0.0f; } // map change
			last_trg_curtime = global::curtime;

			if (!trace.m_pEnt || !trace.m_pEnt->valid() || trace.m_pEnt->get_class_id() != get_ccsplayer_class_id() || (trace.m_pEnt->get_team() == global::local->get_team()) || trace.allsolid || !valid_hitbox(trace.hitgroup))
			{
				timer = 0.f;
				last_target = 0;
				return;
			}

			DWORD cur_target = (DWORD)trace.m_pEnt;
			if (cur_target != last_target)
			{
				last_target = cur_target;
				target_seen_at = global::curtime;
			}
			if (sets->legit.trigger.reaction_time > 0.0f && (global::curtime - target_seen_at) < sets->legit.trigger.reaction_time)
				return;

			if (timer == 0.f)
			{
				float d = sets->legit.trigger.delay;
				if (sets->legit.trigger.delay_jitter > 0.0f)
					d += ((float)(rand() % 1001) / 1000.0f - 0.5f) * sets->legit.trigger.delay_jitter;
				if (d > 0.0f) timer = global::curtime + d;
			}

			if (timer <= global::curtime)
			{
				if (sets->misc.antismac)
				{
					send_mouse(0, 0, MOUSEEVENTF_LEFTDOWN);
					undo = true;
				}
				else global::cmd->buttons |= IN_ATTACK;
				timer = 0.f; // reset sau mỗi phát
			}
		}

		void draw()
		{
			short bind = sets->legit.trigger.bind.is();
			if (!sets->legit.trigger._enabled || (bind != bind_no_key && bind != bind_true))
				return;

			d3d::font::draw(d3d::font::hitmarker_big, global::screen.right - 5, 35, color(255, 0, 0), DT_TOP | DT_RIGHT, "TRIGGER");
		}
	}
}