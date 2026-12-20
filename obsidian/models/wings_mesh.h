#pragma once
#include <cstdint>
#include <vector>
#include <cmath>
#include <algorithm>
#include "imgui.h"

// Procedural High-Fidelity 3D Wings Mesh Generator (4 Distinct Styles)
// Coordinate system: X = lateral, Y = backward (+Y behind character's back), Z = up
namespace WingsMesh
{
	struct Vertex3D
	{
		float x, y, z;       // 3D coordinates relative to spine attachment
		float nx, ny, nz;    // Surface normal (recomputed per face in GL pass)
		float u, v;          // Gradient / parameter coordinates
	};

	struct Triangle3D
	{
		uint16_t i0, i1, i2;
		float normal_z;
		uint32_t color_override = 0; // 0 = use user wings color, else 0xAARRGGBB
	};

	inline void PushTri(std::vector<Triangle3D>& out_t, uint16_t a, uint16_t b, uint16_t c, uint32_t col = 0)
	{
		out_t.push_back({ a, b, c, 1.0f, col });
	}

	inline void PushQuad(std::vector<Vertex3D>& out_v, std::vector<Triangle3D>& out_t,
	                     const Vertex3D& a, const Vertex3D& b, const Vertex3D& c, const Vertex3D& d,
	                     uint32_t col = 0)
	{
		uint16_t base = (uint16_t)out_v.size();
		out_v.push_back(a);
		out_v.push_back(b);
		out_v.push_back(c);
		out_v.push_back(d);
		PushTri(out_t, base, base + 1, base + 2, col);
		PushTri(out_t, base, base + 2, base + 3, col);
	}

	inline void PushBoneSeg(std::vector<Vertex3D>& out_v, std::vector<Triangle3D>& out_t,
	                        float ax, float ay, float az, float bx, float by, float bz,
	                        float r0, float r1, uint32_t col)
	{
		float dx = bx - ax, dy = by - ay, dz = bz - az;
		float len = std::sqrt(dx * dx + dy * dy + dz * dz);
		if (len < 1e-4f) return;
		dx /= len; dy /= len; dz /= len;
		float ux = 0.0f, uy = 0.0f, uz = 1.0f;
		if (std::fabs(dz) > 0.9f) { ux = 0.0f; uy = 1.0f; uz = 0.0f; }
		float px = dy * uz - dz * uy, py = dz * ux - dx * uz, pz = dx * uy - dy * ux;
		float pl = std::sqrt(px * px + py * py + pz * pz);
		px /= pl; py /= pl; pz /= pl;
		float qx = dy * pz - dz * py, qy = dz * px - dx * pz, qz = dx * py - dy * px;

		const int seg = 6;
		uint16_t base = (uint16_t)out_v.size();
		for (int i = 0; i < seg; i++)
		{
			float ang = (float)i * (6.2831853f / seg);
			float ca = std::cos(ang), sa = std::sin(ang);
			float nx = px * ca + qx * sa, ny = py * ca + qy * sa, nz = pz * ca + qz * sa;
			out_v.push_back({ ax + nx * r0, ay + ny * r0, az + nz * r0, nx, ny, nz, 0.0f, 0.0f });
			out_v.push_back({ bx + nx * r1, by + ny * r1, bz + nz * r1, nx, ny, nz, 1.0f, 0.0f });
		}
		for (int i = 0; i < seg; i++)
		{
			int ni = (i + 1) % seg;
			uint16_t i0 = base + i * 2, i1 = i0 + 1, i2 = base + ni * 2, i3 = i2 + 1;
			PushTri(out_t, i0, i2, i3, col);
			PushTri(out_t, i0, i3, i1, col);
		}
	}

	// Style 0: Demon Bat — Curved 3D bone arm + 5 talons + subdivided scalloped membranes sweeping back (+Y)
	inline void GenerateDemonBat(float flap_time, float sc, std::vector<Vertex3D>& out_v, std::vector<Triangle3D>& out_t)
	{
		out_v.clear(); out_t.clear();
		float cyc = std::sin(flap_time * 1.15f);
		float spread = 0.72f + 0.28f * cyc;
		float sweep = std::cos(flap_time * 1.15f) * 3.0f;
		const uint32_t kBoneDark = 0xFF28222C;

		for (int side = -1; side <= 1; side += 2)
		{
			float s = (float)side;
			float rx = s * 3.2f * sc, ry = 1.5f * sc, rz = 2.0f * sc;
			float j1x = s * (13.0f + 6.0f * spread) * sc, j1y = (6.5f + sweep * 0.5f) * sc, j1z = (13.0f + cyc * 4.5f) * sc;
			float j2x = s * (25.0f + 10.0f * spread) * sc, j2y = (11.0f + sweep) * sc, j2z = (18.0f + cyc * 8.0f) * sc;

			// 5 Talon tips (high thumb spike + 4 wing fingers)
			float tip_x[5] = {
				j2x + s * 4.0f * sc,
				s * (42.0f + 14.0f * spread) * sc,
				s * (46.0f + 12.0f * spread) * sc,
				s * (38.0f + 9.0f * spread) * sc,
				s * (25.0f + 5.0f * spread) * sc
			};
			float tip_y[5] = {
				j2y + 2.0f * sc,
				(15.0f + sweep * 1.2f) * sc,
				(13.0f + sweep * 0.9f) * sc,
				(9.5f + sweep * 0.6f) * sc,
				(6.0f + sweep * 0.3f) * sc
			};
			float tip_z[5] = {
				j2z + (10.0f + cyc * 3.0f) * sc,
				(26.0f + cyc * 11.0f) * sc,
				(7.0f + cyc * 8.0f) * sc,
				(-8.0f + cyc * 5.0f) * sc,
				(-21.0f + cyc * 2.0f) * sc
			};

			// Curved bone arm + finger ribs
			PushBoneSeg(out_v, out_t, rx, ry, rz, j1x, j1y, j1z, 1.8f * sc, 1.35f * sc, kBoneDark);
			PushBoneSeg(out_v, out_t, j1x, j1y, j1z, j2x, j2y, j2z, 1.35f * sc, 1.05f * sc, kBoneDark);
			PushBoneSeg(out_v, out_t, j2x, j2y, j2z, tip_x[0], tip_y[0], tip_z[0], 0.9f * sc, 0.25f * sc, kBoneDark);
			for (int f = 1; f < 5; f++)
				PushBoneSeg(out_v, out_t, j2x, j2y, j2z, tip_x[f], tip_y[f], tip_z[f], 0.85f * sc, 0.22f * sc, kBoneDark);

			// Subdivided scalloped curved membranes between fingers 1..4
			for (int f = 1; f < 4; f++)
			{
				const int sub = 4;
				for (int k = 0; k < sub; k++)
				{
					float t0 = (float)k / sub, t1 = (float)(k + 1) / sub;
					auto arch = [&](float t, float& ox, float& oy, float& oz) {
						float sag = std::sin(t * 3.14159265f);
						ox = tip_x[f] + (tip_x[f + 1] - tip_x[f]) * t - s * sag * 4.5f * sc;
						oy = tip_y[f] + (tip_y[f + 1] - tip_y[f]) * t + sag * 2.2f * sc;
						oz = tip_z[f] + (tip_z[f + 1] - tip_z[f]) * t + sag * 3.2f * sc;
					};
					float ax, ay, az, bx, by, bz;
					arch(t0, ax, ay, az);
					arch(t1, bx, by, bz);
					uint16_t base = (uint16_t)out_v.size();
					out_v.push_back({ j2x, j2y, j2z, 0, 1, 0, 0.1f, 0.5f });
					out_v.push_back({ ax, ay, az, 0, 1, 0, 0.95f, t0 });
					out_v.push_back({ bx, by, bz, 0, 1, 0, 0.95f, t1 });
					PushTri(out_t, base, base + 1, base + 2, 0);
				}
			}
			// Inner membrane from root -> elbow -> wrist -> finger 4 tip
			{
				uint16_t b = (uint16_t)out_v.size();
				out_v.push_back({ rx, ry, rz, 0, 1, 0, 0.0f, 0.5f });
				out_v.push_back({ j1x, j1y, j1z, 0, 1, 0, 0.35f, 0.2f });
				out_v.push_back({ j2x, j2y, j2z, 0, 1, 0, 0.7f, 0.2f });
				out_v.push_back({ tip_x[4], tip_y[4], tip_z[4], 0, 1, 0, 0.9f, 0.9f });
				out_v.push_back({ (rx + tip_x[4]) * 0.45f, ry + 1.5f * sc, (rz + tip_z[4]) * 0.5f + 2.0f * sc, 0, 1, 0, 0.5f, 0.9f });
				PushTri(out_t, b, b + 1, b + 2, 0);
				PushTri(out_t, b, b + 2, b + 3, 0);
				PushTri(out_t, b, b + 3, b + 4, 0);
			}
		}
	}

	// Style 1: Angel Feathers — 2-tier sculpted 3D feathered wings (10 primary + 7 secondary feathers per side)
	inline void GenerateAngelFeathers(float flap_time, float sc, std::vector<Vertex3D>& out_v, std::vector<Triangle3D>& out_t)
	{
		out_v.clear(); out_t.clear();
		float cyc = std::sin(flap_time * 0.95f);

		auto push_feather = [&](float rx, float ry, float rz, float tx, float ty, float tz,
		                        float width, float side_s, float u_tint, uint32_t col) {
			float dx = tx - rx, dy = ty - ry, dz = tz - rz;
			float len = std::sqrt(dx * dx + dy * dy + dz * dz);
			if (len < 1e-4f) return;
			// Feather blade normal roughly points back/sideways, width roughly perpendicular to direction
			float wx = -dz / len * side_s, wy = 0.25f, wz = dx / len * side_s;
			float wl = std::sqrt(wx * wx + wy * wy + wz * wz);
			wx /= wl; wy /= wl; wz /= wl;
			float mx = (rx + tx) * 0.5f, my = (ry + ty) * 0.5f + 1.6f * sc, mz = (rz + tz) * 0.5f;
			uint16_t b = (uint16_t)out_v.size();
			out_v.push_back({ rx, ry, rz, 0, 1, 0, u_tint * 0.5f, 0.0f });
			out_v.push_back({ mx + wx * width, my + wy * width, mz + wz * width, 0, 1, 0, u_tint, 0.5f });
			out_v.push_back({ tx, ty, tz, 0, 1, 0, 1.0f, 1.0f });
			out_v.push_back({ mx - wx * width, my - wy * width, mz - wz * width, 0, 1, 0, u_tint, 0.5f });
			PushTri(out_t, b, b + 1, b + 2, col);
			PushTri(out_t, b, b + 2, b + 3, col);
		};

		for (int side = -1; side <= 1; side += 2)
		{
			float s = (float)side;
			// Upper wing arch backbone (hidden inside feathers)
			for (int i = 0; i < 10; i++)
			{
				float t = (float)i / 9.0f;
				float wave = std::sin(flap_time * 0.95f - t * 0.6f);
				float rx = s * (4.0f + t * 24.0f) * sc;
				float ry = (2.5f + t * 7.5f + wave * 2.5f) * sc;
				float rz = (4.0f + std::sin(t * 2.2f) * 14.0f + wave * 5.0f) * sc;

				float flen = (18.0f + (1.0f - std::fabs(t - 0.35f)) * 16.0f) * sc;
				float ang = -0.35f + t * 1.45f; // Fan from upper-out to lower-down
				float tx = rx + s * std::cos(ang * 0.85f) * flen;
				float ty = ry + (3.5f + wave * 3.0f) * sc;
				float tz = rz + std::sin(0.85f - ang) * flen * 0.95f - 8.0f * sc;

				uint32_t col = (i % 3 == 0) ? 0xFFF2F5FF : 0; // Subtle luminous white + user tint feathers
				push_feather(rx, ry, rz, tx, ty, tz, 3.6f * sc, s, 0.65f + t * 0.35f, col);
			}
			// Tier 2: shorter sculpted covert feathers near shoulders
			for (int i = 0; i < 7; i++)
			{
				float t = (float)i / 6.0f;
				float wave = std::sin(flap_time * 0.95f - t * 0.4f);
				float rx = s * (3.5f + t * 14.0f) * sc;
				float ry = (3.4f + t * 4.5f + wave * 1.6f) * sc;
				float rz = (5.0f + std::sin(t * 2.1f) * 9.0f + wave * 3.0f) * sc;
				float flen = (11.0f + (1.0f - t) * 7.0f) * sc;
				float tx = rx + s * (0.75f + t * 0.25f) * flen;
				float ty = ry + 2.4f * sc;
				float tz = rz + (0.35f - t * 0.95f) * flen * 0.8f;
				push_feather(rx, ry, rz, tx, ty, tz, 3.2f * sc, s, 0.85f, 0xFFE6EDFF);
			}
			(void)cyc;
		}
	}

	// Style 2: Cyber Mecha — Angular dark gunmetal thruster frames + floating pulsing energy blades
	inline void GenerateCyberMecha(float flap_time, float sc, std::vector<Vertex3D>& out_v, std::vector<Triangle3D>& out_t)
	{
		out_v.clear(); out_t.clear();
		float hover = std::sin(flap_time * 2.0f) * 2.2f;
		const uint32_t kFrame = 0xFF222834;
		const uint32_t kJoint = 0xFF3A4458;

		for (int side = -1; side <= 1; side += 2)
		{
			float s = (float)side;
			// Central dorsal stabilizer hub
			PushBoneSeg(out_v, out_t, s * 2.0f * sc, 2.0f * sc, 3.0f * sc, s * 10.0f * sc, 8.0f * sc, 9.0f * sc, 2.6f * sc, 1.8f * sc, kJoint);

			// 4 Sharp swept mecha wing-blades per side
			struct Blade { float y_off, z0, z1, span, width, drop; };
			const Blade blades[4] = {
				{ 7.5f,  10.0f, 16.0f, 44.0f, 4.6f,  8.0f },
				{ 9.0f,   5.5f,  8.0f, 39.0f, 4.0f, -2.0f },
				{ 8.0f,   0.5f,  1.0f, 32.0f, 3.4f, -11.0f },
				{ 6.5f,  -4.0f, -5.0f, 23.0f, 2.8f, -19.0f },
			};
			for (int b = 0; b < 4; b++)
			{
				const Blade& bl = blades[b];
				float gap = (1.8f + b * 0.4f + hover * 0.35f) * sc;
				float x0 = s * (11.0f + b * 1.2f) * sc;
				float y0 = (bl.y_off + hover * 0.4f) * sc;
				float z0 = (bl.z0 + hover * (0.4f + b * 0.1f)) * sc;
				float x1 = s * (bl.span) * sc;
				float y1 = (bl.y_off + 7.5f + b * 1.0f) * sc;
				float z1 = (bl.z1 + bl.drop + hover * 0.6f) * sc;

				// Dark gunmetal spine strut
				PushBoneSeg(out_v, out_t, x0, y0, z0, x0 + (x1 - x0) * 0.55f, y0 + (y1 - y0) * 0.55f, z0 + (z1 - z0) * 0.55f, 1.3f * sc, 0.7f * sc, kFrame);

				// Glowing angular energy fin (user wings color)
				float hw = bl.width * sc;
				PushQuad(out_v, out_t,
					{ x0, y0 + gap * 0.2f, z0 + hw * 0.6f, 0, 1, 0, 0.0f, 0.0f },
					{ x0 + (x1 - x0) * 0.72f, y0 + (y1 - y0) * 0.72f, z0 + (z1 - z0) * 0.72f + hw, 0, 1, 0, 0.7f, 0.0f },
					{ x1, y1, z1, 0, 1, 0, 1.0f, 0.5f },
					{ x0 + (x1 - x0) * 0.18f, y0 + 2.0f * sc, z0 - hw * 0.6f, 0, 1, 0, 0.2f, 1.0f },
					0);
			}
		}
	}

	// Style 3: Butterfly — Dual-lobe sculpted 3D forewing & hindwing with rapid gentle flutter
	inline void GenerateButterfly(float flap_time, float sc, std::vector<Vertex3D>& out_v, std::vector<Triangle3D>& out_t)
	{
		out_v.clear(); out_t.clear();
		float flutter = std::sin(flap_time * 3.4f);
		float fold = 0.35f + 0.32f * flutter; // sweeps between wide open & gently folded back
		const uint32_t kVein = 0xFF1A1E2A;

		for (int side = -1; side <= 1; side += 2)
		{
			float s = (float)side;
			float cx = std::cos(fold), sy = std::sin(fold);

			auto lobe = [&](float a0, float a1, int segs, float rx_len, float rz_len, float z_off, float phase) {
				uint16_t center = (uint16_t)out_v.size();
				out_v.push_back({ s * 2.5f * sc, 2.2f * sc, z_off * sc, 0, 1, 0, 0.0f, 0.5f });
				uint16_t prev = 0;
				for (int i = 0; i <= segs; i++)
				{
					float t = (float)i / segs;
					float ang = a0 + (a1 - a0) * t;
					float scallop = 0.88f + 0.12f * std::sin(t * 3.14159265f * 3.0f + phase);
					float lx = std::cos(ang) * rx_len * scallop * sc;
					float lz = (std::sin(ang) * rz_len * scallop + z_off) * sc;
					float wx = s * (2.5f * sc + lx * cx);
					float wy = 2.2f * sc + lx * sy;
					uint16_t cur = (uint16_t)out_v.size();
					out_v.push_back({ wx, wy, lz, 0, 1, 0, 1.0f, t });
					if (i > 0)
						PushTri(out_t, center, prev, cur, (i % 4 == 0) ? kVein : 0);
					prev = cur;
				}
			};
			// Large swept upper forewing
			lobe(-0.18f, 1.18f, 12, 34.0f, 26.0f, 2.0f, 0.0f);
			// Rounded graceful lower hindwing
			lobe(-1.28f, -0.05f, 10, 23.0f, 22.0f, -1.0f, 1.0f);
		}
	}

	inline void GenerateWings(int style, float flap_time, float wing_scale,
	                          std::vector<Vertex3D>& out_vertices, std::vector<Triangle3D>& out_triangles)
	{
		switch (style)
		{
		case 1:  GenerateAngelFeathers(flap_time, wing_scale, out_vertices, out_triangles); break;
		case 2:  GenerateCyberMecha(flap_time, wing_scale, out_vertices, out_triangles); break;
		case 3:  GenerateButterfly(flap_time, wing_scale, out_vertices, out_triangles); break;
		default: GenerateDemonBat(flap_time, wing_scale, out_vertices, out_triangles); break;
		}
	}

	// Backwards-compatible wrapper
	inline void GenerateDemonWings(float flap_time, float wing_scale,
	                               std::vector<Vertex3D>& out_vertices, std::vector<Triangle3D>& out_triangles)
	{
		GenerateWings(0, flap_time, wing_scale, out_vertices, out_triangles);
	}
}
