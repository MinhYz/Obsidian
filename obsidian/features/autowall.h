#pragma once
#include "../sdk/game_defs.h"
#include "../sdk/game_classes.h"
#include "../sdk/game_core.h"
#include "../sdk/trace_utils.h"
#include "../core/math_utils.h"
#include "../core/settings.h"
namespace rage
{
	// (c) iwebz kolo
	namespace autowall
	{
#define	CHAR_TEX_CONCRETE		'C'
#define CHAR_TEX_DIRT			'D'
#define CHAR_TEX_GRATE			'G'
#define CHAR_TEX_METAL			'M'
#define CHAR_TEX_COMPUTER		'P'
#define CHAR_TEX_TILE			'T'
#define CHAR_TEX_VENT			'V'
#define CHAR_TEX_WOOD			'W'
#define CHAR_TEX_GLASS			'Y'

		inline void GetMaterialParameters(char sMaterial, float& fPenetrationPowerModifier, float& fDamageModifier)
		{
			switch (sMaterial)
			{
			case CHAR_TEX_METAL:
				fPenetrationPowerModifier = 0.5f;
				fDamageModifier = 0.3f;
				break;
			case CHAR_TEX_DIRT:
				fPenetrationPowerModifier = 0.5f;
				fDamageModifier = 0.3f;
				break;
			case CHAR_TEX_CONCRETE:
				fPenetrationPowerModifier = 0.4f;
				fDamageModifier = 0.25f;
				break;
			case CHAR_TEX_GRATE:
				fPenetrationPowerModifier = 1.0f;
				fDamageModifier = 0.99f;
				break;
			case CHAR_TEX_VENT:
				fPenetrationPowerModifier = 0.5f;
				fDamageModifier = 0.45f;
				break;
			case CHAR_TEX_TILE:
				fPenetrationPowerModifier = 0.65f;
				fDamageModifier = 0.3f;
				break;
			case CHAR_TEX_COMPUTER:
				fPenetrationPowerModifier = 0.4f;
				fDamageModifier = 0.45f;
				break;
			case CHAR_TEX_WOOD:
				fPenetrationPowerModifier = 1.0f;
				fDamageModifier = 0.6f;
				break;
			default:
				fPenetrationPowerModifier = 1.0f;
				fDamageModifier = 0.5f;
				break;
			}
		}

		inline void scale_damage_target(int hitgroup, float& flDamage, centity* pTarget, float armor_ratio = 0.775f)
		{
			switch (hitgroup)
			{
			case hg_head:
				flDamage *= 4.0f;
				break;
			case hg_chest:
				flDamage *= 1.0f;
				break;
			case hg_stomach:
				flDamage *= 1.25f;
				break;
			case hg_leftarm:
			case hg_rightarm:
				flDamage *= 1.0f;
				break;
			case hg_leftleg:
			case hg_rightleg:
				flDamage *= 0.75f;
				break;
			default:
				break;
			}

			if (pTarget && pTarget->is_armored(hitgroup))
			{
				float flArmorBonus = 0.5f;
				float flNew = flDamage * armor_ratio;
				float flArmorLoss = (flDamage - flNew) * flArmorBonus;
				if (flArmorLoss > (float)pTarget->get_armor())
				{
					flNew = flDamage - ((float)pTarget->get_armor() / flArmorBonus);
				}
				flDamage = flNew;
			}
		}

		inline float get_armor_ratio(int weaponid)
		{
			switch (weaponid)
			{
			case weapon_awp: return 0.975f;
			case weapon_deagle: return 0.932f;
			case weapon_sg550: case weapon_g3sg1: return 0.825f;
			case weapon_scout: return 0.85f;
			case weapon_ak47: return 0.775f;
			case weapon_m4a1: case weapon_aug: case weapon_sg552: case weapon_famas: return 0.70f;
			case weapon_galil: return 0.775f;
			case weapon_m249: return 0.80f;
			case weapon_p90: return 0.69f;
			case weapon_fiveseven: return 0.91f;
			default: return 0.60f;
			}
		}

		inline float get_damage(weaponinfo_t& wiWeaponInfo, Vector vStart, Vector vEnd, centity* pTarget = nullptr, int hitgroup = hg_chest, int weaponid = weapon_none)
		{
			if (!_engine_trace || !_phys || wiWeaponInfo.iDamage <= 0)
				return 0.0f;

			trace_t trace = {};
			ctracefilternoplayer filter;
			itracefilter* pTraceFilter = &filter;
			// Filter riêng cho ClipTraceToPlayers: phải cho phép hit player (khác local)
			itracefilter clipFilter;
			clipFilter.skip = global::local;
			clipFilter.target = pTarget;

			Vector vSource = vStart, vDir = (vEnd - vStart), vClip;
			float fRange = vDir.Length();
			if (fRange <= 0.001f) return 0.0f;
			vDir.NormalizeInPlace();

			float fTmpLength = 0.0f, fSumDist = 0.0f;
			int iPenetration = wiWeaponInfo.iPenetration;
			float fCurrentDamage = (float)wiWeaponInfo.iDamage;
			float fPenetrationPower = wiWeaponInfo.fPenetrationPower;

			while (fCurrentDamage > 0.0f)
			{
				ray_t ray;
				ray.Init(vSource, vEnd);
				_engine_trace->trace_ray(ray, 0x4600400B, pTraceFilter, &trace);

				if (game::signatures::ClipTraceToPlayers)
				{
					// ClipTraceToPlayers nhận start/end của đoạn còn lại
					vClip = vSource + (vDir * ((vEnd - vSource).Length() + 40.0f));
					game::signatures::ClipTraceToPlayers(vSource, vClip, 0x4600400B, &clipFilter, &trace);
				}

				if (trace.fraction >= 1.0f)
				{
					// fSumDist đã được trừ range modifier ở các lần xuyên tường trước đó
					float remDist = (vEnd - vSource).Length();
					fCurrentDamage *= powf(wiWeaponInfo.fRangeModifier, (remDist * 0.002f));
					scale_damage_target(hitgroup, fCurrentDamage, pTarget, get_armor_ratio(weaponid));
					return fCurrentDamage;
				}

				// Nếu trace chạm trực tiếp target thì trả damage luôn (không cần xuyên tường)
				if (pTarget && trace.m_pEnt == pTarget)
				{
					// Áp dụng range falloff cho đoạn đường còn lại tới target
					float remDirect = (trace.endpos - vSource).Length();
					fCurrentDamage *= powf(wiWeaponInfo.fRangeModifier, (remDirect * 0.002f));
					scale_damage_target(hitgroup, fCurrentDamage, pTarget, get_armor_ratio(weaponid));
					return fCurrentDamage;
				}

				surfacedata_t* pSurfaceData = _phys->get_surfacedata(trace.surface.surfaceProps);
				if (!pSurfaceData) break;

				bool bGrate = (trace.contents & 0x8) != 0;
				fTmpLength = fSumDist + (max(0.0f, fRange - fSumDist) * trace.fraction);
				// Chỉ nhân range modifier cho phần khoảng cách tăng thêm (tránh nhân 2 lần)
				float deltaDist = max(0.0f, fTmpLength - fSumDist);
				fCurrentDamage *= powf(wiWeaponInfo.fRangeModifier, (deltaDist * 0.002f));

				if (fTmpLength > wiWeaponInfo.fPenetrationDistance)
					iPenetration = (iPenetration <= 0) ? iPenetration : 0;

				if (iPenetration < 0 || (iPenetration == 0 && !bGrate))
					break;

				float fPenetrationPowerModifier = 1.0f;
				float fDamageModifier = 0.5f;
				unsigned short iMaterial = pSurfaceData->game.material;
				GetMaterialParameters((char)iMaterial, fPenetrationPowerModifier, fDamageModifier);

				if (bGrate)
				{
					fPenetrationPowerModifier = 1.0f;
					fDamageModifier = 0.99f;
				}

				// Finer wall-exit march (step 6.0f instead of 24.0f) for accurate crates, doors & thin walls
				Vector vEndPos2 = trace.endpos;
				bool found_exit = false;
				float max_exit = (vEnd - trace.endpos).Length();
				if (max_exit < 1.0f) return 0.0f;
				for (float step = 6.0f; step <= 128.0f; step += 6.0f)
				{
					if (step > max_exit) break; // không march vượt quá điểm kết thúc
					vEndPos2 = trace.endpos + (vDir * step);
					if (!(_engine_trace->get_point_contents(vEndPos2, nullptr) & 0x200400B))
					{
						found_exit = true;
						break;
					}
				}
				if (!found_exit) return 0.0f;

				trace_t trace2 = {};
				ray.Init(vEndPos2, trace.endpos);
				{
					// Không truyền nullptr làm tracefilter (crash trong engine)
					itracefilter exitFilter;
					exitFilter.skip = nullptr;
					exitFilter.target = nullptr;
					_engine_trace->trace_ray(ray, 0x4600400B, &exitFilter, &trace2);
				}

				if ((trace2.m_pEnt != trace.m_pEnt) && trace2.m_pEnt)
				{
					CSimpleTraceFilter pTraceTwoFilter(trace2.m_pEnt);
					ray.Init(vEndPos2, trace.endpos);
					_engine_trace->trace_ray(ray, 0x4600400B, (itracefilter*)&pTraceTwoFilter, &trace2);
				}

				float fNewTempLength = Vector(trace2.endpos - trace.endpos).Length();
				surfacedata_t* pExitSurf = _phys->get_surfacedata(trace2.surface.surfaceProps);
				if (pExitSurf && pExitSurf->game.material == iMaterial && (iMaterial == 87 || iMaterial == 77))
					fPenetrationPowerModifier += fPenetrationPowerModifier;

				if (fPenetrationPowerModifier <= 0.0001f || fNewTempLength > (fPenetrationPower * fPenetrationPowerModifier))
					break;

				fPenetrationPower -= (fNewTempLength / fPenetrationPowerModifier);
				vSource = trace2.endpos;
				fCurrentDamage *= fDamageModifier;
				fSumDist = fTmpLength + fNewTempLength;
				--iPenetration;
			}

			return 0.0f;
		}

		inline bool is_penetrable(weaponinfo_t& wiWeaponInfo, Vector vStart, Vector vEnd, centity* pTarget = nullptr, int hitgroup = hg_chest, int weaponid = weapon_none)
		{
			float min_dmg = sets->rage.min_damage_autowall > 0.0f ? sets->rage.min_damage_autowall : 1.0f;
			float dmg = get_damage(wiWeaponInfo, vStart, vEnd, pTarget, hitgroup, weaponid);
			if (dmg <= 0.0f) return false;
			if (pTarget && pTarget->get_hp() > 0 && dmg >= (float)pTarget->get_hp()) return true;
			return dmg >= min_dmg;
		}

		/*void get_material_params(int a1, float* a2, float* a3)
		{
			//sig = E8 ? ? ? ? 8B 85 ? ? ? ? 83 C4 0C, relative call
			float* result; // eax

			switch (a1)
			{
			case 67:
				*a2 = 0.40000001;
				result = a3;
				*a3 = 0.25;
				break;
			case 68:
			case 77:
				*a2 = 0.5;
				result = a3;
				*a3 = 0.30000001;
				break;
			case 71:
				*a2 = 1.0;
				result = a3;
				*a3 = 0.99000001;
				break;
			case 80:
				*a2 = 0.40000001;
				result = a3;
				*a3 = 0.44999999;
				break;
			case 84:
				*a2 = 0.64999998;
				result = a3;
				*a3 = 0.30000001;
				break;
			case 86:
				*a2 = 0.5;
				result = a3;
				*a3 = 0.44999999;
				break;
			case 87:
				*a2 = 1.0;
				result = a3;
				*a3 = 0.60000002;
				break;
			default:
				*a2 = 1.0;
				result = a3;
				*a3 = 0.5f;
				break;
			}
		}

		/*static void traceline_ignore_two_entities(const Vector& vecAbsStart, const Vector& vecAbsEnd, unsigned int mask,
			const void* ignore, const void* ignore2, int collisionGroup, trace_t* ptr)
		{
			ray_t ray;
			ray.Init(vecAbsStart, vecAbsEnd);
			CTraceFilterSkipTwoEntities traceFilter(ignore, ignore2, collisionGroup);
			g_pEngineTrace->TraceRay(ray, mask, &traceFilter, ptr);
		}//


		// GDPR_Anonymous uc <3
		void scale_damage(int nHitGroup, float& flDamage, cweapon* pWeapon)
		{
			switch (nHitGroup)
			{
			case hg_head:
				flDamage *= 4;
				break;

			case hg_chest:
				flDamage *= 1.0;
				break;

			case hg_stomach:
				flDamage *= 1.25;
				break;

			case hg_leftarm:
			case hg_rightarm:
				flDamage *= 1.0;
				break;

			case hg_leftleg:
			case hg_rightleg:
				flDamage *= 0.75;
				break;

			default:
				break;
			}

			if (!this->is_armored(nHitGroup))
			{
				return;
			}

			float flArmorBonus = 0.5f;
			float flArmorRatio = 0.5f;
			size_t wpndata = (size_t)&pWeapon->get_data(); // ??
			flArmorRatio *= *(float*)(wpndata + 0x070C);
			float flNew = flDamage * flArmorRatio;
			float flArmor = (flDamage - flNew) * flArmorBonus;

			// Does this use more armor than we have?
			if (flArmor > this->get_armor())
			{
				//armorHit = (int)(flArmor);

				flArmor = this->get_armor();
				flArmor *= (1 / flArmorBonus);
				flNew = flDamage - flArmor;
			}

			flDamage = flNew;
		}

		bool trace_to_exit(Vector& start, Vector& dir, Vector& end, float flStepSize, float flMaxDistance)
		{
			float flDistance = 0;
			Vector last = start;

			while (flDistance <= flMaxDistance)
			{
				flDistance += flStepSize;

				end = start + Vector(flDistance, flDistance, flDistance) * dir;

				if ((_engine_trace->get_point_contents(end, nullptr) & MASK_SOLID) == 0)
				{
					return true;
				}
			}

			return false;
		}

		int get_damage(Vector source, const qangle& angles, centity* pThis, centity* pTarget, int mindmg, int maxpen, bool* bVisible = nullptr, float init_vis_distance = 0.f, int init_hitgroup = hg_generic)
		{
			cweapon* pWeapon = (cweapon*)pThis->get_weapon();
			if (!pWeapon)
			{
				return 0.f;
			}

			Vector vecDirShooting;
			anglevectors(angles, &vecDirShooting);

			float flPenetrationPower = 0.0;
			float flPenetrationDistance = 0.0;
			float flDamageModifier = 1.f;
			float flPenetrationModifier = 1.0;

			size_t wpndata = (size_t)&pWeapon->get_data();
			float flDistance = *(float*)(wpndata + 0x088C);
			int iDamage = *((int*)wpndata + 546);
			float flRangeModifier = *((float*)wpndata + 548);
			int iPenetration;
			if (maxpen == 0/*AUTOWALL_PEN_TO_MINDMG*//*) // ???
			{
				iPenetration = *((int*)wpndata + 432);
			}
			else
			{
				iPenetration = min(*((int*)wpndata + 432), maxpen);
			}
			int iBulletType = *(int*)(wpndata + 0x0894);
			int shots = *(int*)(wpndata + 549 * 4);
			if (shots <= 0)
			{
				return 0.f;
			}

			pThis->get_bullettype_parameters(iBulletType, flPenetrationPower, flPenetrationDistance);

			float fCurrentDamage = iDamage;
			float flCurrentDistance = 0.f;

			centity* lastPlayerHit = nullptr;

			if (*(int*)((size_t)pWeapon + 0x92C) == 1)
			{
				switch (pWeapon->get_weaponid())
				{
				case 2:
					fCurrentDamage = 18;
					flRangeModifier = 0.89999998;

					break;
				case 21:
					flRangeModifier = 0.94999999;
					break;
				case 16:
					fCurrentDamage = 30;
					break;
				}
			}

			//THIS ASSUMES THAT POINT IS VISIBLE TO OPTIMIZE TRACES
			if (bVisible && *bVisible && init_vis_distance > 0.f && init_hitgroup != hg_generic && init_hitgroup != hg_gear)
			{
				fCurrentDamage *= pow(flRangeModifier, init_vis_distance * 0.002f);
				pTarget->scale_damage(init_hitgroup, fCurrentDamage, pWeapon);
				return fCurrentDamage;
			}

			bool bFirstTrace = true;
			const float flTraceToExitDist = g_pSharedCon->m_pMaxTraceToExit->Value();
			const float flTraceToExitJump = g_pSharedCon->m_pTraceToExitJump->Value();

			while ((int)fCurrentDamage > mindmg)
			{
				Vector vecEnd = source + vecDirShooting * flDistance;
				trace_t tr;

				UTIL_TraceLineIgnoreTwoEntities(source, vecEnd, 1174421515, pThis, lastPlayerHit, 0 /*COLLISION_GROUP_NONE*//*, & tr);
				{
					CTraceFilterSkipTwoEntities filter(pThis, lastPlayerHit, 0 /*COLLISION_GROUP_NONE*//*);
					UTIL_ClipTraceToPlayers(source, vecEnd + vecDirShooting * 40.f, 1174421515, &filter, &tr);
				}

				if (tr.fraction == 1.f)
				{
					fCurrentDamage = 0.f;
					break;
				}

				flCurrentDistance += tr.fraction * flDistance;
				fCurrentDamage *= pow(flRangeModifier, flCurrentDistance * 0.002f);

				if (tr.m_pEnt == pTarget && tr.hitgroup != hg_generic && tr.hitgroup != hg_gear)
				{
					pTarget->scale_damage(tr.hitgroup, fCurrentDamage, pWeapon);
					if (bVisible)
					{
						*bVisible = bFirstTrace;
					}

					break;
				}

				lastPlayerHit = tr.m_pEnt;

				surfacedata_t* pSurfaceData = g_pPhysicsSurfaceProps->GetSurfaceData(tr.surface.surfaceProps);
				int iEnterMaterial = pSurfaceData->game.material;

				GetMaterialParameters(iEnterMaterial, &flPenetrationModifier, &flDamageModifier);
				bool v34 = tr.contents & CONTENTS_GRATE;
				if (v34)
				{
					flPenetrationModifier = 1.0f;
					flDamageModifier = 0.99f;
				}

				if (flCurrentDistance > flPenetrationDistance && iPenetration > 0)
					iPenetration = 0;

				if (iPenetration == 0 && !v34)
				{
					fCurrentDamage = 0.f;
					break;
				}

				if (iPenetration < 0)
				{
					fCurrentDamage = 0.f;
					break;
				}

				Vector penetrationEnd;

				if (!TraceToExit(tr.endpos, vecDirShooting, penetrationEnd, flTraceToExitJump, flTraceToExitDist))
				{
					fCurrentDamage = 0.f;
					break;
				}

				trace_t exitTr;
				UTIL_TraceLine(penetrationEnd, tr.endpos, 1174421515, 0, &exitTr);

				if (exitTr.m_pEnt != tr.m_pEnt && exitTr.m_pEnt != NULL)
				{
					UTIL_TraceLine(penetrationEnd, tr.endpos, 1174421515, exitTr.m_pEnt, COLLISION_GROUP_NONE, &exitTr);
				}

				pSurfaceData = g_pPhysicsSurfaceProps->GetSurfaceData(exitTr.surface.surfaceProps);
				int iExitMaterial = pSurfaceData->game.material;

				if (iEnterMaterial == iExitMaterial && (iExitMaterial == 87 || iExitMaterial == 77))
				{
					flPenetrationModifier *= 2.f;
				}

				float flTraceDistance = VectorLength(exitTr.endpos - tr.endpos);
				if (flTraceDistance > (flPenetrationPower * flPenetrationModifier))
				{
					fCurrentDamage = 0.f;
					break;
				}

				flPenetrationPower -= flTraceDistance / flPenetrationModifier;
				flCurrentDistance += flTraceDistance;

				source = exitTr.endpos;
				flDistance = (flDistance - flCurrentDistance) * 0.5;

				fCurrentDamage *= flDamageModifier;
				iPenetration--;
				bFirstTrace = false;
			}

			fCurrentDamage *= shots;
			return fCurrentDamage;
		}*/
	}
}