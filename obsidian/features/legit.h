#pragma once
#include "knifebot.h"
#include "backtrack.h"
#include "legit_aimbot.h"
#include "trigger.h"
namespace legit
{
	// #22: nếu pattern lock_cursor trượt thì fallback theo trạng thái menu (không khóa im Legit/Misc)
	inline bool cursor_locked()
	{
		if (global::lock_cursor) return *global::lock_cursor;
		return !sets->menu.opened && !sets->menu.panic;
	}

	inline bool can_run()
	{
		// Chạy khi BẤT KỲ feature Legit nào bật (aimbot / trigger / backtrack), không bắt buộc master Legit
		const bool any_feature = sets->legit.enabled || sets->legit.trigger._enabled || sets->legit.backtrack.enabled;
		return any_feature && cursor_locked() && global::local && global::local->valid() && global::weapon &&
			(server::local.type != weap_max && (server::local.type != weap_misc || global::weapon->get_weaponid() == weapon_knife));
	}

	inline void start()
	{
		global::legit_rcs_applied = false;
		if (!can_run()) return;

		backtrack::start();
		if (sets->legit.enabled) aimbot::start();
		knifebot::start();
		trigger::start();
	}

	inline void loop(int id, centity* entity)
	{
		if (!can_run()) return;

		if (!entity || !entity->valid())
		{
			backtrack::clear_player(id);
			return;
		}

		if (entity->get_team() == global::local->get_team())
			return; // never target teammates

		matrix3x4_t hitbox_matrix[128];
		if (!entity->get_hitbox_matrix(hitbox_matrix, global::curtime))
		{
			backtrack::clear_player(id);
			return;
		}

		backtrack::loop(id, entity, hitbox_matrix);
		if (sets->legit.enabled) aimbot::loop(id, entity, hitbox_matrix);
	}

	inline void end()
	{
		if (!can_run())
		{
			backtrack::draw = false;
			return;
		}

		if (sets->legit.enabled) aimbot::end();
		backtrack::end();
		knifebot::end();
		trigger::end();
	}
}
