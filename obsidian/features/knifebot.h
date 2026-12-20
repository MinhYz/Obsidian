#pragma once
#include "../sdk/game_core.h"
#include "../sdk/game_classes.h"
#include "../core/math_utils.h"
#include "../core/settings.h"
#include "../core/state.h"
#include "../core/utilities.h"
namespace legit
{
	namespace knifebot
	{
		inline int get_attack(centity* entity)
		{
			if (!entity) return IN_ATTACK2;
			int hp = entity->get_hp();
			int armor = entity->get_armor();

			if (armor == 0)
			{
				if (hp <= 20)
					return IN_ATTACK;
				else
					return IN_ATTACK2;
			}
			else
			{
				if (hp <= 17)
					return IN_ATTACK;
				else
					return IN_ATTACK2;
			}
		}

		inline void start()
		{
		}

		inline void end()
		{
		}

		inline void run()
		{
			const bool auto_knife = sets->misc.auto_knife; // độc lập với Rage master
			if ((!sets->legit.knifebot && !auto_knife) || !global::cmd || !global::local || !global::local->valid())
				return;

			auto weapon = global::local->get_weapon();
			if (!weapon || weapon->get_weaponid() != weapon_knife)
				return;

			if (!_ent_list) return;
			cvector local_eye = global::local->get_eye_pos();
			cvector local_origin = global::local->get_abs_origin();
			int max_clients = _engine ? _engine->get_max_clients() : 0;

			for (int id = 1; id <= max_clients; id++)
			{
				if (id == global::local_id) continue;
				centity* entity = _ent_list->get_centity(id);
				if (!entity || IsBadReadPtr(entity, sizeof(centity)) || !entity->valid() || entity->is_dormant()) continue;
				if (entity->get_team() == global::local->get_team()) continue;

				// Tâm ngực/bụng thật từ hitbox matrix thay vì origin + 35 cứng (lệch khi ngồi)
				matrix3x4_t matrix[128];
				cvector body = entity->get_abs_origin() + cvector(0.0f, 0.0f, 40.0f);
				if (entity->get_hitbox_matrix(matrix, global::curtime))
				{
					cvector chest = entity->get_hitbox(hitbox_chest, matrix);
					cvector stomach = entity->get_hitbox(hitbox_stomach, matrix);
					if (!chest.IsZero() && !stomach.IsZero()) body = (chest + stomach) * 0.5f;
					else if (!chest.IsZero()) body = chest;
					else if (!stomach.IsZero()) body = stomach;
				}

				float dist = (body - local_eye).Length();
				if (dist > 48.0f || !is_visible(entity, body)) continue;

				// Backstab: local ở sau lưng địch (dot hướng nhìn địch với hướng từ địch tới local < -0.5)
				Vector enemy_fwd, tmp_ang = entity->get_angles();
				anglevectors(tmp_ang, &enemy_fwd);
				Vector to_local = local_origin - entity->get_origin();
				to_local.z = 0.0f;
				VectorNormalize(to_local);
				enemy_fwd.z = 0.0f;
				VectorNormalize(enemy_fwd);
				bool backstab = enemy_fwd.Dot(to_local) < -0.5f;

				qangle aim_angle = calc_angle(local_eye, body);
				normalize_angle(aim_angle);

				// CS:S: stab (IN_ATTACK2) tầm 32u, slash (IN_ATTACK) tầm 48u
				bool can_stab = weapon->next_secondary_attack() <= global::curtime && dist <= 32.0f;
				bool can_slash = weapon->next_primary_attack() <= global::curtime && dist <= 48.0f;

				if (can_stab && (backstab || get_attack(entity) == IN_ATTACK2))
				{
					global::cmd->viewangles = aim_angle;
					global::cmd->buttons |= IN_ATTACK2;
					break;
				}
				else if (can_slash)
				{
					global::cmd->viewangles = aim_angle;
					global::cmd->buttons |= IN_ATTACK;
					break;
				}
			}
		}
	}
}