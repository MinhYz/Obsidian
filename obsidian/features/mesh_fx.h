#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>
#include "imgui.h"
#include "../core/state.h"
#include "../core/settings.h"
#include "../core/vector_math.h"
#include "../sdk/game_core.h"
#include "../sdk/game_defs.h"
#include "../sdk/game_classes.h"
#include "../hooks/d3d_render.h"
#include "../models/wings_mesh.h"
#include "../models/accessories_mesh.h"

// In-game 3D FX (head accessory / energy wings / magic circle) rendered with ImDrawList
// using the SAME procedural meshes + lighting formula + bone anchors as the menu preview.
namespace meshfx
{
	struct Tri
	{
		ImVec2 p0, p1, p2;
		ImU32 c0, c1, c2;
		float depth;
	};

	struct Scratch
	{
		std::vector<AccessoriesMesh::Vertex3D> av;
		std::vector<AccessoriesMesh::Triangle3D> at;
		std::vector<WingsMesh::Vertex3D> wv;
		std::vector<WingsMesh::Triangle3D> wt;
		std::vector<Tri> tris;
		inline Scratch() { at.reserve(2048); av.reserve(4096); wt.reserve(512); wv.reserve(1024); tris.reserve(2048); }
	};

	inline bool project(const cvector& w, ImVec2& out)
	{
		cvector s;
		if (!d3d::w2s(w, s)) return false;
		if (!std::isfinite(s.x) || !std::isfinite(s.y) || fabsf(s.x) > 20000.0f || fabsf(s.y) > 20000.0f) return false;
		out = ImVec2(s.x, s.y);
		return true;
	}

	inline cvector bone_point(const matrix3x4_t& m, float x, float y, float z)
	{
		return cvector(
			x * m[0][0] + y * m[0][1] + z * m[0][2] + m[0][3],
			x * m[1][0] + y * m[1][1] + z * m[1][2] + m[1][3],
			x * m[2][0] + y * m[2][1] + z * m[2][2] + m[2][3]);
	}

	inline void rotate_yaw(const cvector& local, float yaw_deg, float& ox, float& oy, float& oz)
	{
		const float r = yaw_deg * (float)M_PI / 180.0f;
		const float c = cosf(r), s = sinf(r);
		ox = local.x * c - local.y * s;
		oy = local.x * s + local.y * c;
		oz = local.z;
	}

	// Lighting formula identical to NLShadePreviewVertex (mode 0 branch) in ui/menu.cpp
	inline ImU32 shade_vertex(float nx, float ny, float nz, float cr, float cg, float cb)
	{
		// World normal -> preview view basis (x = right, y = up, z = toward viewer)
		if (_engine)
		{
			const auto& wm = _engine->w2s_matrix();
			const float right = wm[0][0] * nx + wm[0][1] * ny + wm[0][2] * nz;
			const float down = wm[1][0] * nx + wm[1][1] * ny + wm[1][2] * nz;
			const float fwd = wm[2][0] * nx + wm[2][1] * ny + wm[2][2] * nz;
			nx = right; ny = -down; nz = fwd;
		}
		float len = sqrtf(nx * nx + ny * ny + nz * nz);
		if (len > 1e-5f) { nx /= len; ny /= len; nz /= len; } else { nx = 0.0f; ny = 1.0f; nz = 0.0f; }
		// V = (0,0,1) (preview camera looks almost straight at the model)
		if (nz < 0.0f) { nx = -nx; ny = -ny; nz = -nz; }

		auto dot3 = [](float ax, float ay, float az, float bx, float by, float bz) { return ax * bx + ay * by + az * bz; };
		const float L1x = 0.4517f, L1y = 0.5913f, L1z = 0.6980f; // normalize(0.55, 0.72, 0.85)
		const float L2x = -0.7867f, L2y = 0.3530f, L2z = -0.5244f; // normalize(-0.78, 0.35, -0.52)
		const float L3x = -0.2611f, L3y = -0.2089f, L3z = 0.9401f; // normalize(-0.25, -0.20, 0.90)
		const float diff1 = (std::max)(dot3(nx, ny, nz, L1x, L1y, L1z), 0.0f);
		const float diff2 = (std::max)(dot3(nx, ny, nz, L2x, L2y, L2z), 0.0f);
		const float diff3 = (std::max)(dot3(nx, ny, nz, L3x, L3y, L3z), 0.0f);
		const float ndotv = (std::max)(0.0f, (std::min)(1.0f, nz));
		const float fres = powf(1.0f - ndotv, 2.4f);
		// H = normalize(L1 + V)
		float hx = L1x, hy = L1y, hz = L1z + 1.0f;
		float hl = sqrtf(hx * hx + hy * hy + hz * hz);
		if (hl > 1e-5f) { hx /= hl; hy /= hl; hz /= hl; }
		const float spec = powf((std::max)(dot3(nx, ny, nz, hx, hy, hz), 0.0f), 28.0f);
		const float hemi = ny * 0.5f + 0.5f;

		const float amb = 0.36f + 0.18f * hemi;
		float r = cr * amb + cr * 1.02f * (diff1 * 0.72f) + cr * 0.92f * (diff3 * 0.24f);
		float g = cg * amb + cg * 1.00f * (diff1 * 0.72f) + cg * 0.94f * (diff3 * 0.24f);
		float b = cb * amb + cb * 0.96f * (diff1 * 0.72f) + cb * 1.00f * (diff3 * 0.24f);
		const float rimk = fres * 0.16f * (0.40f + 0.60f * diff2);
		r += (cr + (1.0f - cr) * 0.28f) * rimk + spec * 0.05f;
		g += (cg + (1.0f - cg) * 0.28f) * rimk + spec * 0.05f;
		b += (cb + (1.0f - cb) * 0.28f) * rimk + spec * 0.05f;
		const int ir = (int)((std::max)(0.0f, (std::min)(1.0f, r)) * 255.0f + 0.5f);
		const int ig = (int)((std::max)(0.0f, (std::min)(1.0f, g)) * 255.0f + 0.5f);
		const int ib = (int)((std::max)(0.0f, (std::min)(1.0f, b)) * 255.0f + 0.5f);
		return IM_COL32(ir, ig, ib, 255);
	}

	inline void push_face(std::vector<Tri>& tris, const cvector& a, const cvector& b, const cvector& c, float cr, float cg, float cb)
	{
		ImVec2 p0, p1, p2;
		if (!project(a, p0) || !project(b, p1) || !project(c, p2)) return;
		const float ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z;
		const float vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
		float nx = uy * vz - uz * vy;
		float ny = uz * vx - ux * vz;
		float nz = ux * vy - uy * vx;
		const float nl = sqrtf(nx * nx + ny * ny + nz * nz);
		if (nl < 1e-6f) return;
		nx /= nl; ny /= nl; nz /= nl;

		float depth = 0.0f;
		if (_engine)
		{
			const auto& wm = _engine->w2s_matrix();
			const float cx = (a.x + b.x + c.x) * 0.3333f, cy = (a.y + b.y + c.y) * 0.3333f, cz = (a.z + b.z + c.z) * 0.3333f;
			depth = wm[2][0] * cx + wm[2][1] * cy + wm[2][2] * cz + wm[2][3];
		}
		tris.push_back({ p0, p1, p2,
			shade_vertex(nx, ny, nz, cr, cg, cb),
			shade_vertex(nx, ny, nz, cr, cg, cb),
			shade_vertex(nx, ny, nz, cr, cg, cb), depth });
	}

	inline void emit_triangles(ImDrawList* dl, std::vector<Tri>& tris)
	{
		if (!dl || tris.empty()) return;
		std::sort(tris.begin(), tris.end(), [](const Tri& a, const Tri& b) { return a.depth > b.depth; });
		dl->PrimReserve((int)tris.size() * 3, (int)tris.size() * 3);
		const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
		for (const auto& t : tris)
		{
			const ImDrawIdx base = (ImDrawIdx)dl->_VtxCurrentIdx;
			dl->PrimWriteIdx(base);
			dl->PrimWriteIdx((ImDrawIdx)(base + 1));
			dl->PrimWriteIdx((ImDrawIdx)(base + 2));
			dl->PrimWriteVtx(t.p0, uv, t.c0);
			dl->PrimWriteVtx(t.p1, uv, t.c1);
			dl->PrimWriteVtx(t.p2, uv, t.c2);
		}
	}

	inline float entity_yaw(centity* e, int id)
	{
		if (id == global::local_id)
		{
			if (sets->visuals.thirdperson && (sets->rage.anti_aim || sets->rage.spinbot || sets->rage.yaw_aa != 0))
				return global::last_sent_angles.y;
			if (_engine)
			{
				qangle va;
				_engine->get_viewangles(va);
				return va.y;
			}
		}
		return e->get_angles().y;
	}

	inline void build_head_accessory(centity* e, const matrix3x4_t* matrix, bool has_matrix, float yaw, Scratch& sc)
	{
		const int style = sets->visuals.head_accessory;
		if (style < 1) return;
		const float hs = sets->visuals.head_accessory_size > 0.0f ? sets->visuals.head_accessory_size : 20.0f;
		const float hh = sets->visuals.head_accessory_height > 0.0f ? sets->visuals.head_accessory_height : 10.0f;
		const float t = global::realtime;

		sc.av.clear(); sc.at.clear();
		switch (style)
		{
		case 1: AccessoriesMesh::GenerateNonLa(hs, hh, sc.av, sc.at); break;
		case 2: AccessoriesMesh::GenerateHalo(hs, hh, t, sc.av, sc.at); break;
		case 3: AccessoriesMesh::GenerateDevilHorns(hs, sc.av, sc.at); break;
		case 4: AccessoriesMesh::GenerateCrown(hs, hh, sc.av, sc.at); break;
		case 5: AccessoriesMesh::GenerateCatEars(hs, sc.av, sc.at); break;
		case 6: AccessoriesMesh::GenerateSamuraiKabuto(hs, hh, sc.av, sc.at); break;
		case 7: AccessoriesMesh::GenerateKitsuneMask(hs, hh, sc.av, sc.at); break;
		default: AccessoriesMesh::GenerateCyberVisor(hs, hh, sc.av, sc.at); break;
		}
		if (sc.at.empty()) return;

		// Anchor: bone đầu (index 14 = head bone giống PlayerAnim::kBoneHead) + local (6,0,0) như preview
		const cvector anchor = (has_matrix && matrix) ? bone_point(matrix[14], 6.0f, 0.0f, 0.0f)
			: (e->get_eye_pos() + cvector(0.0f, 0.0f, 4.0f));

		const color base = sets->visuals.head_accessory_color;
		const float ar = base.r / 255.0f, ag = base.g / 255.0f, ab = base.b / 255.0f;

		for (size_t ti = 0; ti < sc.at.size(); ti++)
		{
			const auto& tr = sc.at[ti];
			const auto& va = sc.av[tr.i0];
			const auto& vb = sc.av[tr.i1];
			const auto& vc = sc.av[tr.i2];

			float cr = ar, cg = ag, cb = ab;
			if (tr.color_override != 0)
			{
				const uint32_t co = tr.color_override;
				cr = ((co >> 16) & 0xFF) / 255.0f; cg = ((co >> 8) & 0xFF) / 255.0f; cb = (co & 0xFF) / 255.0f;
			}
			else if (style == 3)
			{
				const float u = va.u;
				cr = 0.12f + u * ar; cg = 0.08f + u * ag; cb = 0.10f + u * ab;
			}
			else if (style == 2 || style == 8)
			{
				cr = (std::min)(1.0f, cr * 1.18f + 0.12f);
				cg = (std::min)(1.0f, cg * 1.18f + 0.12f);
				cb = (std::min)(1.0f, cb * 1.18f + 0.12f);
			}

			float ax, ay, az, bx, by, bz, cx, cy, cz;
			rotate_yaw(cvector(va.x, va.y, va.z), yaw, ax, ay, az);
			rotate_yaw(cvector(vb.x, vb.y, vb.z), yaw, bx, by, bz);
			rotate_yaw(cvector(vc.x, vc.y, vc.z), yaw, cx, cy, cz);
			push_face(sc.tris, anchor + cvector(ax, ay, az), anchor + cvector(bx, by, bz), anchor + cvector(cx, cy, cz), cr, cg, cb);
		}
	}

	inline void build_wings(centity* e, const matrix3x4_t* matrix, bool has_matrix, float yaw, Scratch& sc)
	{
		const float scale = sets->visuals.energy_wings_size / 30.0f;
		const float t = global::realtime;
		sc.wv.clear(); sc.wt.clear();
		WingsMesh::GenerateWings(sets->visuals.wings_style, t * 2.2f, scale, sc.wv, sc.wt);
		if (sc.wt.empty()) return;

		// Anchor: spine2 bone (index 11 = PlayerAnim::kBoneSpine2) + local (0,-5,0) như preview
		const cvector anchor = (has_matrix && matrix) ? bone_point(matrix[11], 0.0f, -5.0f, 0.0f)
			: (e->get_abs_origin() + cvector(0.0f, 0.0f, 42.0f));

		const color wc = sets->visuals.energy_wings_color;
		const float wr = wc.r / 255.0f, wg = wc.g / 255.0f, wb = wc.b / 255.0f;

		for (size_t ti = 0; ti < sc.wt.size(); ti++)
		{
			const auto& tr = sc.wt[ti];
			const auto& va = sc.wv[tr.i0];
			const auto& vb = sc.wv[tr.i1];
			const auto& vc = sc.wv[tr.i2];
			float cr, cg, cb;
			if (tr.color_override != 0)
			{
				const uint32_t co = tr.color_override;
				cr = ((co >> 16) & 0xFF) / 255.0f; cg = ((co >> 8) & 0xFF) / 255.0f; cb = (co & 0xFF) / 255.0f;
			}
			else
			{
				const float shade = 0.72f + 0.28f * va.u;
				cr = wr * shade; cg = wg * shade; cb = wb * shade;
			}
			float ax, ay, az, bx, by, bz, cx, cy, cz;
			rotate_yaw(cvector(va.x, va.y, va.z), yaw, ax, ay, az);
			rotate_yaw(cvector(vb.x, vb.y, vb.z), yaw, bx, by, bz);
			rotate_yaw(cvector(vc.x, vc.y, vc.z), yaw, cx, cy, cz);
			push_face(sc.tris, anchor + cvector(ax, ay, az), anchor + cvector(bx, by, bz), anchor + cvector(cx, cy, cz), cr, cg, cb);
		}
	}

	// 4 magic-circle styles identical to the preview (menu.cpp RenderNeverloseV4EspPreview)
	inline void draw_magic_circle(ImDrawList* dl, centity* e)
	{
		const float rune_t = global::realtime * 0.90f;
		const float rad = sets->visuals.magic_circle_size * 0.72f + 13.0f;
		const color mc = sets->visuals.magic_circle_color;
		const ImU32 rc = IM_COL32(mc.r, mc.g, mc.b, 235);
		const ImU32 rc2 = IM_COL32((std::min)(255, mc.r + 50), (std::min)(255, mc.g + 50), (std::min)(255, mc.b + 50), 190);
		const ImU32 rg = IM_COL32(mc.r, mc.g, mc.b, 42);
		const cvector c = e->get_abs_origin() + cvector(0.0f, 0.0f, 1.0f);

		auto pf = [&](float ang, float rr, ImVec2& out) -> bool
		{
			cvector w(c.x + cosf(ang) * rr, c.y + sinf(ang) * rr, c.z);
			return project(w, out);
		};

		ImVec2 outer[40];
		bool ok_outer = true;
		for (int i = 0; i < 40; i++) { if (!pf((float)i * (6.2831853f / 40.0f), rad, outer[i])) { ok_outer = false; break; } }
		if (!ok_outer) return;

		// glow fill
		{
			ImVec2 glow[40];
			bool ok = true;
			for (int i = 0; i < 40; i++) { if (!pf((float)i * (6.2831853f / 40.0f), rad * 1.12f, glow[i])) { ok = false; break; } }
			if (ok) dl->AddConvexPolyFilled(glow, 40, rg);
		}

		const int style = sets->visuals.circle_style;
		if (style == 1) // Pentagram Seal
		{
			dl->AddPolyline(outer, 40, rc, ImDrawFlags_Closed, 1.9f);
			ImVec2 inner[36];
			for (int i = 0; i < 36; i++) if (!pf((float)i * (6.2831853f / 36.0f), rad * 0.90f, inner[i])) return;
			dl->AddPolyline(inner, 36, rc2, ImDrawFlags_Closed, 1.0f);
			ImVec2 star[5];
			for (int k = 0; k < 5; k++) if (!pf(rune_t * 0.7f + k * (6.2831853f / 5.0f), rad * 0.89f, star[k])) return;
			for (int k = 0; k < 5; k++)
			{
				dl->AddLine(star[k], star[(k + 2) % 5], rc, 1.55f);
				dl->AddCircleFilled(star[k], 2.5f, rc2, 10);
			}
			ImVec2 tri[3];
			for (int k = 0; k < 3; k++) if (!pf(-rune_t * 1.1f + k * (6.2831853f / 3.0f), rad * 0.42f, tri[k])) return;
			dl->AddPolyline(tri, 3, rc2, ImDrawFlags_Closed, 1.2f);
		}
		else if (style == 2) // Cyber Tech
		{
			for (int seg = 0; seg < 6; seg++)
			{
				const float a0 = rune_t * 0.9f + seg * (6.2831853f / 6.0f);
				ImVec2 arc[8];
				for (int j = 0; j < 8; j++) if (!pf(a0 + j * 0.10f, rad, arc[j])) return;
				dl->AddPolyline(arc, 8, rc, 0, 2.0f);
			}
			for (int seg = 0; seg < 4; seg++)
			{
				const float a0 = -rune_t * 1.4f + seg * (6.2831853f / 4.0f);
				ImVec2 arc[10];
				for (int j = 0; j < 10; j++) if (!pf(a0 + j * 0.11f, rad * 0.72f, arc[j])) return;
				dl->AddPolyline(arc, 10, rc2, 0, 1.3f);
				ImVec2 b0, b1;
				if (!pf(a0 + 0.5f, rad * 0.82f, b0) || !pf(a0 + 0.5f, rad * 1.08f, b1)) return;
				dl->AddLine(b0, b1, rc, 1.6f);
			}
			ImVec2 c0, c1;
			if (pf(0.0f, 0.0f, c0) && pf(rune_t * 2.2f, rad * 0.95f, c1))
				dl->AddLine(c0, c1, rc2, 1.4f);
		}
		else if (style == 3) // Celestial Lotus
		{
			const float bloom = 0.92f + 0.08f * sinf(rune_t * 1.8f);
			for (int i = 0; i < 24; i++)
			{
				ImVec2 d;
				if (pf(rune_t * 0.45f + i * (6.2831853f / 24.0f), rad * 1.02f, d))
					dl->AddCircleFilled(d, 1.4f, rc2, 8);
			}
			ImVec2 core_r[32];
			for (int i = 0; i < 32; i++) if (!pf((float)i * (6.2831853f / 32.0f), rad * 0.38f, core_r[i])) return;
			dl->AddPolyline(core_r, 32, rc, ImDrawFlags_Closed, 1.2f);
			for (int pi = 0; pi < 12; pi++)
			{
				const float a = -rune_t * 0.55f + pi * (6.2831853f / 12.0f);
				ImVec2 petal[5];
				if (!pf(a - 0.16f, rad * 0.40f, petal[0]) ||
					!pf(a - 0.22f, rad * 0.68f * bloom, petal[1]) ||
					!pf(a, rad * 0.94f * bloom, petal[2]) ||
					!pf(a + 0.22f, rad * 0.68f * bloom, petal[3]) ||
					!pf(a + 0.16f, rad * 0.40f, petal[4])) return;
				dl->AddPolyline(petal, 5, (pi % 2 == 0) ? rc : rc2, 0, 1.25f);
			}
		}
		else // 0. Arcane Runes
		{
			ImVec2 inner_ring[32];
			for (int i = 0; i < 32; i++) if (!pf((float)i * (6.2831853f / 32.0f), rad * 0.68f, inner_ring[i])) return;
			dl->AddPolyline(outer, 40, rc, ImDrawFlags_Closed, 1.8f);
			dl->AddPolyline(inner_ring, 32, rc, ImDrawFlags_Closed, 1.2f);
			for (int r = 0; r < 16; r++)
			{
				const float a = rune_t + (float)r * (6.2831853f / 16.0f);
				ImVec2 p0, p1;
				if (pf(a, rad, p0) && pf(a, rad * (r % 2 == 0 ? 0.84f : 0.90f), p1))
					dl->AddLine(p0, p1, rc, 1.2f);
			}
			ImVec2 oct[8];
			for (int s = 0; s < 8; s++) if (!pf(-rune_t * 1.15f + (float)s * (6.2831853f / 8.0f), rad * 0.68f, oct[s])) return;
			for (int s = 0; s < 8; s++)
				dl->AddLine(oct[s], oct[(s + 2) % 8], rc2, 1.15f);
		}
	}

	inline void render(ImDrawList* dl)
	{
		if (!dl || !_engine || !_ent_list || !sets->visuals.enabled || sets->menu.panic) return;
		if (!_engine->in_game() || !_engine->is_connected()) return;
		if (sets->visuals.head_accessory <= 0 && !sets->visuals.energy_wings && !sets->visuals.magic_circle) return;

		const bool local_alive = (global::local && global::local->valid());
		const int local_team = global::local ? global::local->get_team() : 0;
		int max_cl = _engine->get_max_clients();
		if (max_cl > 64) max_cl = 64;

		static Scratch sc;
		for (int id = 1; id <= max_cl; id++)
		{
			centity* e = _ent_list->get_centity(id);
			if (!e || !e->valid() || e->get_origin().IsZero()) continue;

			if (id == global::local_id)
			{
				if (!sets->visuals.thirdperson) continue;
			}
			else if (local_alive && local_team > 1 && e->get_team() == local_team && !sets->visuals.friends)
			{
				continue;
			}

			matrix3x4_t matrix[128];
			const bool has_matrix = e->get_hitbox_matrix(matrix, global::curtime);
			const float yaw = entity_yaw(e, id);

			if (sets->visuals.head_accessory > 0)
			{
				sc.tris.clear();
				build_head_accessory(e, matrix, has_matrix, yaw, sc);
				emit_triangles(dl, sc.tris);
			}
			if (sets->visuals.energy_wings)
			{
				sc.tris.clear();
				build_wings(e, matrix, has_matrix, yaw, sc);
				emit_triangles(dl, sc.tris);
			}
			if (sets->visuals.magic_circle)
			{
				draw_magic_circle(dl, e);
			}
		}
	}
}
