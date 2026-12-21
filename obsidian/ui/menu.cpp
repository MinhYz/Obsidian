#include "menu.h"
#include "../core/icon_hashes.hpp"
#include "imgui_internal.h"
#include "../core/config_manager.h"
#include "../models/phoenix_mesh.h"
#include "../models/player_anim_data.h"
#include "../models/wings_mesh.h"
#include "../models/accessories_mesh.h"
#include "../models/model_assets.h"
#include <vector>
#include <string>
#include <unordered_map>
#include <cmath>
#include <algorithm>

namespace Menu
{
	bool show_menu = false;
	bool is_binding_key = false;
	int menu_toggle_vk = 0x4D; // Default 'M' (rebindable inside MinhG popover)
	int current_tab = 3; // Default to Players ESP
	int current_theme = THEME_NEVERLOSE_V4;
	int current_layout = LAYOUT_NEVERLOSE_V4; // Default to the Neverlose v4 layout in-game and in previews
	int nl_surface_mode = 0; // 0: Dark, 1: Blue, 2: Light
	NLBlurCallbackFn nl_blur_fn = nullptr;
	NLModel3DCallbackFn nl_model3d_fn = nullptr;
	ImFont* font_skeet_icons = nullptr;
	ImFont* font_main = nullptr;
	ImFont* font_brand_title = nullptr;
	ImFont* font_esp = nullptr;
	ImFont* font_esp_small = nullptr;

	// Đồng bộ pack model đang chọn với file trong cstrike/ (chỉ copy/restore khi lựa chọn thay đổi).
	static int g_pack_synced_index = -1;
	static void SyncModelPack()
	{
		int want = sets->visuals.model_pack;
		if (want < 0 || want > (int)ModelMgr::packs.size()) want = 0;
		const int effective = (sets->visuals.enable_custom_model && want > 0) ? want : 0;
		if (effective == g_pack_synced_index) return;
		g_pack_synced_index = effective;
		if (effective > 0) ModelMgr::apply_pack(effective);
		else ModelMgr::restore_vanilla();
	}

	// Global UI Customization States & Theme Tokens
	static float ui_anim_speed = 1.0f;
	static bool ui_compact_mode = true;
	static ImVec4 ui_accent_color = ImVec4(0.635f, 0.847f, 0.098f, 1.00f); // Gamesense Emerald Accent (#A2D819)

	// Helper for ImGui ColorEdit3 mapped to custom color struct
	static bool ColorEdit3Custom(const char* label, color& col)
	{
		col.r = std::max(0, std::min(col.r, 255));
		col.g = std::max(0, std::min(col.g, 255));
		col.b = std::max(0, std::min(col.b, 255));
		float c[3] = { col.r / 255.0f, col.g / 255.0f, col.b / 255.0f };
		if (ImGui::ColorEdit3(label, c, ImGuiColorEditFlags_NoInputs))
		{
			col.r = static_cast<int>(c[0] * 255.0f);
			col.g = static_cast<int>(c[1] * 255.0f);
			col.b = static_cast<int>(c[2] * 255.0f);
			return true;
		}
		return false;
	}

	// Crisp square checkbox matching active theme accent
	static bool AnimatedSwitch(const char* label, bool* v)
	{
		return ImGui::Checkbox(label, v);
	}

	// Interactive Real-Time High-Contrast 3D ESP Live Preview Renderer
	static void RenderEspLivePreview(ImVec2 size, int preview_type = 0)
	{
		ImDrawList* draw_list = ImGui::GetWindowDrawList();
		ImVec2 cursor = ImGui::GetCursorScreenPos();

		// 1. Sleek Glassmorphism Card Container Background
		draw_list->AddRectFilled(cursor, ImVec2(cursor.x + size.x, cursor.y + size.y), IM_COL32(10, 14, 24, 245), 12.0f);
		draw_list->AddRect(cursor, ImVec2(cursor.x + size.x, cursor.y + size.y), IM_COL32(0, 210, 255, 45), 12.0f, 0, 1.5f);
		draw_list->AddRect(ImVec2(cursor.x + 1.0f, cursor.y + 1.0f), ImVec2(cursor.x + size.x - 1.0f, cursor.y + size.y - 1.0f), IM_COL32(255, 255, 255, 12), 11.0f);

		// Grid Lines Accent for 3D depth feeling
		for (float gx = cursor.x + 20.0f; gx < cursor.x + size.x - 10.0f; gx += 30.0f)
			draw_list->AddLine(ImVec2(gx, cursor.y + 35.0f), ImVec2(gx, cursor.y + size.y - 10.0f), IM_COL32(20, 30, 48, 60), 1.0f);
		for (float gy = cursor.y + 40.0f; gy < cursor.y + size.y - 10.0f; gy += 30.0f)
			draw_list->AddLine(ImVec2(cursor.x + 10.0f, gy), ImVec2(cursor.x + size.x - 10.0f, gy), IM_COL32(20, 30, 48, 60), 1.0f);

		// Dynamic Header Label (uses ModelMgr::model_entries instead of hardcoded index)
		std::string model_label = "Interactive 3D Player ESP Preview";
		if (sets->visuals.enable_custom_model && sets->visuals.model_pack > 0 && sets->visuals.model_pack <= (int)ModelMgr::packs.size())
			model_label = std::string("3D Model: ") + ModelMgr::packs[sets->visuals.model_pack - 1].name;
		std::string header_txt = (preview_type == 0) ? model_label
			: (preview_type == 1 ? "Interactive 3D Weapon Preview" : "Interactive 3D C4 & Grenade Preview");
		draw_list->AddText(ImVec2(cursor.x + 16, cursor.y + 12), IM_COL32(0, 220, 255, 255), header_txt.c_str());
		draw_list->AddLine(ImVec2(cursor.x + 14, cursor.y + 32), ImVec2(cursor.x + size.x - 14, cursor.y + 32), IM_COL32(35, 50, 80, 180), 1.0f);

		float center_x = cursor.x + size.x * 0.5f;
		float center_y = cursor.y + size.y * 0.52f;

		// =========================================================================
		// TYPE 0: HIGH-CONTRAST VIBRANT 3D PLAYER MODEL ESP PREVIEW
		// =========================================================================
		if (preview_type == 0)
		{
			float model_h = size.y * 0.56f;
			float model_w = model_h * 0.44f;

			ImVec2 box_min(center_x - model_w * 0.5f, center_y - model_h * 0.5f);
			ImVec2 box_max(center_x + model_w * 0.5f, center_y + model_h * 0.5f);

			float scale = model_h / 80.0f; // Scale 3D model height to fit box

			// Smooth 3D rotation animation
			static float model_angle = 0.0f;
			model_angle += ImGui::GetIO().DeltaTime * 0.55f * ui_anim_speed;
			float cos_a = std::cos(model_angle);
			float sin_a = std::sin(model_angle);

			// Transform & Project 3D Vertices to 2D Screen Space
			static std::vector<ImVec2> projected_pts(PHOENIX_VERTEX_COUNT);
			static std::vector<float> proj_depth(PHOENIX_VERTEX_COUNT);

			for (int i = 0; i < PHOENIX_VERTEX_COUNT; i++)
			{
				const auto& v = g_phoenix_vertices[i];
				float rx = v.x * cos_a - v.y * sin_a;
				float ry = v.x * sin_a + v.y * cos_a;
				float rz = v.z;

				projected_pts[i] = ImVec2(center_x + rx * scale, center_y + (38.0f - rz) * scale);
				proj_depth[i] = ry;
			}

			// Depth-sorted Triangle Render Structure (Back-to-Front Painter's Algorithm)
			struct TriangleDraw
			{
				ImVec2 p0, p1, p2;
				float depth;
				ImU32 fill_color;
			};

			static std::vector<TriangleDraw> tri_list;
			tri_list.clear();
			tri_list.reserve(PHOENIX_INDEX_COUNT / 3);

			bool is_chams = (sets->visuals.chams > 0);

			for (int i = 0; i < PHOENIX_INDEX_COUNT; i += 3)
			{
				uint16_t i0 = g_phoenix_indices[i];
				uint16_t i1 = g_phoenix_indices[i + 1];
				uint16_t i2 = g_phoenix_indices[i + 2];

				ImVec2 p0 = projected_pts[i0];
				ImVec2 p1 = projected_pts[i1];
				ImVec2 p2 = projected_pts[i2];

				// Backface culling in 2D projection
				float cross = (p1.x - p0.x) * (p2.y - p0.y) - (p1.y - p0.y) * (p2.x - p0.x);
				if (cross > 0.0f)
				{
					float avg_depth = proj_depth[i0] + proj_depth[i1] + proj_depth[i2];
					// High-contrast vibrant lighting multiplier (0.65f to 1.15f)
					float light = ImMin(1.15f, ImMax(0.65f, cross * 0.0025f));

					ImU32 fill_col;
					if (sets->visuals.chams == 1) // 1. Flat Colored (100% Solid Flat Unshaded Vibrant Material)
					{
						fill_col = IM_COL32(sets->visuals.chams_t.r, sets->visuals.chams_t.g, sets->visuals.chams_t.b, 255);
					}
					else if (sets->visuals.chams == 2) // 2. Material Shaded (Rich 3D Phong Specular & Glossy Sheen)
					{
						float specular = powf(ImMax(0.0f, (light - 0.70f) / 0.45f), 3.0f) * 75.0f;
						int cr = ImMin(255, (int)(sets->visuals.chams_t.r * (0.60f + light * 0.50f) + specular));
						int cg = ImMin(255, (int)(sets->visuals.chams_t.g * (0.60f + light * 0.50f) + specular));
						int cb = ImMin(255, (int)(sets->visuals.chams_t.b * (0.60f + light * 0.50f) + specular));
						fill_col = IM_COL32(cr, cg, cb, 255);
					}
					else if (sets->visuals.chams == 3) // 3. Wireframe (Holographic Cyber Body)
					{
						fill_col = IM_COL32(12, 16, 24, 180);
					}
					else // 0. Disabled (Standard CS:S Phoenix 3D Textured Model)
					{
						// High-contrast crisp texture colors sampled from t_phoenix_baseColor.png
						int tex_r = (g_phoenix_vertices[i0].r + g_phoenix_vertices[i1].r + g_phoenix_vertices[i2].r) / 3;
						int tex_g = (g_phoenix_vertices[i0].g + g_phoenix_vertices[i1].g + g_phoenix_vertices[i2].g) / 3;
						int tex_b = (g_phoenix_vertices[i0].b + g_phoenix_vertices[i1].b + g_phoenix_vertices[i2].b) / 3;

						float light_mult = 0.70f + light * 0.50f;
						int cr = ImMin(255, (int)(tex_r * light_mult));
						int cg = ImMin(255, (int)(tex_g * light_mult));
						int cb = ImMin(255, (int)(tex_b * light_mult));

						fill_col = IM_COL32(cr, cg, cb, 255);
					}

					tri_list.push_back({ p0, p1, p2, avg_depth, fill_col });
				}
			}

			// 2. TRUE 3D DEMON WINGS MESH INJECTION (Depth-sorted with 3D model)
			static std::vector<WingsMesh::Vertex3D> wing_verts;
			static std::vector<WingsMesh::Triangle3D> wing_tris;
			static std::vector<ImVec2> proj_wing;
			static std::vector<float> depth_wing;

			if (sets->visuals.energy_wings)
			{
				WingsMesh::GenerateDemonWings(model_angle * 3.2f, (sets->visuals.energy_wings_size / 30.0f), wing_verts, wing_tris);
				proj_wing.resize(wing_verts.size());
				depth_wing.resize(wing_verts.size());

				const auto& spine_vert = g_phoenix_vertices[1022];

				for (size_t w = 0; w < wing_verts.size(); w++)
				{
					float wx = spine_vert.x + wing_verts[w].x;
					float wy = spine_vert.y + wing_verts[w].y;
					float wz = spine_vert.z + wing_verts[w].z;

					float rx = wx * cos_a - wy * sin_a;
					float ry = wx * sin_a + wy * cos_a;
					float rz = wz;

					proj_wing[w] = ImVec2(center_x + rx * scale, center_y + (38.0f - rz) * scale);
					depth_wing[w] = ry;
				}

				ImU32 wing_skin = IM_COL32(sets->visuals.energy_wings_color.r, sets->visuals.energy_wings_color.g, sets->visuals.energy_wings_color.b, 210);
				ImU32 wing_dark = IM_COL32(28, 8, 14, 235);

				for (size_t t = 0; t < wing_tris.size(); t++)
				{
					uint16_t i0 = wing_tris[t].i0;
					uint16_t i1 = wing_tris[t].i1;
					uint16_t i2 = wing_tris[t].i2;

					ImVec2 p0 = proj_wing[i0];
					ImVec2 p1 = proj_wing[i1];
					ImVec2 p2 = proj_wing[i2];

					float avg_depth = depth_wing[i0] + depth_wing[i1] + depth_wing[i2];
					ImU32 col = (t % 2 == 0) ? wing_skin : wing_dark;

					tri_list.push_back({ p0, p1, p2, avg_depth, col });
				}
			}

			// 3. TRUE 3D HEAD ACCESSORIES MESH INJECTION
			const auto& head_vert = g_phoenix_vertices[2674];
			static std::vector<AccessoriesMesh::Vertex3D> acc_verts;
			static std::vector<AccessoriesMesh::Triangle3D> acc_tris;
			static std::vector<ImVec2> proj_acc;
			static std::vector<float> depth_acc;

			if (sets->visuals.head_accessory == 1) // 1. 3D Asian Rice Hat
			{
				float hat_sz = sets->visuals.head_accessory_size > 0.0f ? sets->visuals.head_accessory_size : 20.0f;
				float hat_ht = sets->visuals.head_accessory_height > 0.0f ? sets->visuals.head_accessory_height : 10.0f;
				AccessoriesMesh::GenerateNonLa(hat_sz, hat_ht, acc_verts, acc_tris);
				proj_acc.resize(acc_verts.size());
				depth_acc.resize(acc_verts.size());

				for (size_t a = 0; a < acc_verts.size(); a++)
				{
					float wx = head_vert.x + acc_verts[a].x;
					float wy = head_vert.y + acc_verts[a].y;
					float wz = head_vert.z + acc_verts[a].z;

					float rx = wx * cos_a - wy * sin_a;
					float ry = wx * sin_a + wy * cos_a;
					float rz = wz;

					proj_acc[a] = ImVec2(center_x + rx * scale, center_y + (38.0f - rz) * scale);
					depth_acc[a] = ry;
				}

				color hat_col = sets->visuals.head_accessory_color;
				int base_r = (int)hat_col.r;
				int base_g = (int)hat_col.g;
				int base_b = (int)hat_col.b;

				for (size_t t = 0; t < acc_tris.size(); t++)
				{
					uint16_t i0 = acc_tris[t].i0;
					uint16_t i1 = acc_tris[t].i1;
					uint16_t i2 = acc_tris[t].i2;

					ImVec2 p0 = proj_acc[i0];
					ImVec2 p1 = proj_acc[i1];
					ImVec2 p2 = proj_acc[i2];

					float cross = (p1.x - p0.x) * (p2.y - p0.y) - (p1.y - p0.y) * (p2.x - p0.x);
					if (cross > 0.0f)
					{
						float avg_depth = depth_acc[i0] + depth_acc[i1] + depth_acc[i2];
						float light = ImClamp(0.70f + cross * 0.003f, 0.55f, 1.25f);
						ImU32 col = IM_COL32(ImMin(255, (int)(base_r * light)), ImMin(255, (int)(base_g * light)), ImMin(255, (int)(base_b * light)), 245);
						tri_list.push_back({ p0, p1, p2, avg_depth, col });
					}
				}
			}
			else if (sets->visuals.head_accessory == 2) // 2. 3D Angelic Holy Halo
			{
				AccessoriesMesh::GenerateHalo(sets->visuals.head_accessory_size, sets->visuals.head_accessory_height, model_angle, acc_verts, acc_tris);
				proj_acc.resize(acc_verts.size());
				depth_acc.resize(acc_verts.size());

				for (size_t a = 0; a < acc_verts.size(); a++)
				{
					float wx = head_vert.x + acc_verts[a].x;
					float wy = head_vert.y + acc_verts[a].y;
					float wz = head_vert.z + acc_verts[a].z;

					float rx = wx * cos_a - wy * sin_a;
					float ry = wx * sin_a + wy * cos_a;
					float rz = wz;

					proj_acc[a] = ImVec2(center_x + rx * scale, center_y + (38.0f - rz) * scale);
					depth_acc[a] = ry;
				}

				int hr = sets->visuals.head_accessory_color.r;
				int hg = sets->visuals.head_accessory_color.g;
				int hb = sets->visuals.head_accessory_color.b;

				for (size_t t = 0; t < acc_tris.size(); t++)
				{
					uint16_t i0 = acc_tris[t].i0;
					uint16_t i1 = acc_tris[t].i1;
					uint16_t i2 = acc_tris[t].i2;

					float avg_depth = depth_acc[i0] + depth_acc[i1] + depth_acc[i2];
					ImU32 col = IM_COL32(hr, hg, hb, 240);
					tri_list.push_back({ proj_acc[i0], proj_acc[i1], proj_acc[i2], avg_depth, col });
				}
			}
			else if (sets->visuals.head_accessory == 3) // 3. 3D Gothic Demon Horns
			{
				AccessoriesMesh::GenerateDevilHorns(sets->visuals.head_accessory_size, acc_verts, acc_tris);
				proj_acc.resize(acc_verts.size());
				depth_acc.resize(acc_verts.size());

				for (size_t a = 0; a < acc_verts.size(); a++)
				{
					float wx = head_vert.x + acc_verts[a].x;
					float wy = head_vert.y + acc_verts[a].y;
					float wz = head_vert.z + acc_verts[a].z;

					float rx = wx * cos_a - wy * sin_a;
					float ry = wx * sin_a + wy * cos_a;
					float rz = wz;

					proj_acc[a] = ImVec2(center_x + rx * scale, center_y + (38.0f - rz) * scale);
					depth_acc[a] = ry;
				}

				int hr = sets->visuals.head_accessory_color.r;
				int hg = sets->visuals.head_accessory_color.g;
				int hb = sets->visuals.head_accessory_color.b;

				for (size_t t = 0; t < acc_tris.size(); t++)
				{
					uint16_t i0 = acc_tris[t].i0;
					uint16_t i1 = acc_tris[t].i1;
					uint16_t i2 = acc_tris[t].i2;

					float avg_depth = depth_acc[i0] + depth_acc[i1] + depth_acc[i2];
					float u_frac = acc_verts[i0].u;
					int cr = ImMin(255, (int)(25.0f + u_frac * (float)hr));
					int cg = ImMin(255, (int)(15.0f + u_frac * (float)hg));
					int cb = ImMin(255, (int)(20.0f + u_frac * (float)hb));
					ImU32 col = IM_COL32(cr, cg, cb, 255);
					tri_list.push_back({ proj_acc[i0], proj_acc[i1], proj_acc[i2], avg_depth, col });
				}
			}
			else if (sets->visuals.head_accessory == 4) // 4. 3D Royal Gold Crown
			{
				AccessoriesMesh::GenerateCrown(sets->visuals.head_accessory_size, sets->visuals.head_accessory_height, acc_verts, acc_tris);
				proj_acc.resize(acc_verts.size());
				depth_acc.resize(acc_verts.size());

				for (size_t a = 0; a < acc_verts.size(); a++)
				{
					float wx = head_vert.x + acc_verts[a].x;
					float wy = head_vert.y + acc_verts[a].y;
					float wz = head_vert.z + acc_verts[a].z;

					float rx = wx * cos_a - wy * sin_a;
					float ry = wx * sin_a + wy * cos_a;
					float rz = wz;

					proj_acc[a] = ImVec2(center_x + rx * scale, center_y + (38.0f - rz) * scale);
					depth_acc[a] = ry;
				}

				int hr = sets->visuals.head_accessory_color.r;
				int hg = sets->visuals.head_accessory_color.g;
				int hb = sets->visuals.head_accessory_color.b;

				for (size_t t = 0; t < acc_tris.size(); t++)
				{
					uint16_t i0 = acc_tris[t].i0;
					uint16_t i1 = acc_tris[t].i1;
					uint16_t i2 = acc_tris[t].i2;

					float avg_depth = depth_acc[i0] + depth_acc[i1] + depth_acc[i2];
					ImU32 col = (t % 3 == 0) ? IM_COL32(hr, hg, hb, 255) : IM_COL32((int)(hr * 0.85f), (int)(hg * 0.85f), (int)(hb * 0.85f), 255);
					tri_list.push_back({ proj_acc[i0], proj_acc[i1], proj_acc[i2], avg_depth, col });
				}
			}
			else if (sets->visuals.head_accessory == 5) // 5. 3D Cute Neko Cat Ears
			{
				AccessoriesMesh::GenerateCatEars(sets->visuals.head_accessory_size, acc_verts, acc_tris);
				proj_acc.resize(acc_verts.size());
				depth_acc.resize(acc_verts.size());

				for (size_t a = 0; a < acc_verts.size(); a++)
				{
					float wx = head_vert.x + acc_verts[a].x;
					float wy = head_vert.y + acc_verts[a].y;
					float wz = head_vert.z + acc_verts[a].z;

					float rx = wx * cos_a - wy * sin_a;
					float ry = wx * sin_a + wy * cos_a;
					float rz = wz;

					proj_acc[a] = ImVec2(center_x + rx * scale, center_y + (38.0f - rz) * scale);
					depth_acc[a] = ry;
				}

				int hr = sets->visuals.head_accessory_color.r;
				int hg = sets->visuals.head_accessory_color.g;
				int hb = sets->visuals.head_accessory_color.b;

				for (size_t t = 0; t < acc_tris.size(); t++)
				{
					uint16_t i0 = acc_tris[t].i0;
					uint16_t i1 = acc_tris[t].i1;
					uint16_t i2 = acc_tris[t].i2;

					float avg_depth = depth_acc[i0] + depth_acc[i1] + depth_acc[i2];
					ImU32 col = (acc_tris[t].color_override != 0) ? (ImU32)acc_tris[t].color_override : IM_COL32(hr, hg, hb, 255);
					tri_list.push_back({ proj_acc[i0], proj_acc[i1], proj_acc[i2], avg_depth, col });
				}
			}

			// Painter's Algorithm: Sort All Triangles (Player + 3D Wings + 3D Accessories) Back-to-Front by Depth
			std::sort(tri_list.begin(), tri_list.end(), [](const TriangleDraw& a, const TriangleDraw& b) {
				return a.depth < b.depth;
			});

			// Render 3D Triangles
			for (const auto& tri : tri_list)
			{
				draw_list->AddTriangleFilled(tri.p0, tri.p1, tri.p2, tri.fill_color);
			}

			// Render 3D Demon Wing Structural Outlines & Fan Veins
			if (sets->visuals.energy_wings && !proj_wing.empty())
			{
				ImU32 line_col = IM_COL32(sets->visuals.energy_wings_color.r, sets->visuals.energy_wings_color.g, sets->visuals.energy_wings_color.b, 255);
				ImU32 bone_col = IM_COL32(20, 15, 24, 255);
				ImU32 claw_col = IM_COL32(255, 255, 255, 255);

				for (int s_idx = 0; s_idx < 2; s_idx++)
				{
					int b = s_idx * 12; // 12 vertices per wing
					// Main Bone Outlines
					draw_list->AddLine(proj_wing[b + 0], proj_wing[b + 1], bone_col, 3.2f);
					draw_list->AddLine(proj_wing[b + 1], proj_wing[b + 2], bone_col, 2.8f);
					draw_list->AddLine(proj_wing[b + 0], proj_wing[b + 1], line_col, 1.8f);
					draw_list->AddLine(proj_wing[b + 1], proj_wing[b + 2], line_col, 1.5f);

					// Finger Bone Rays & Scallops
					draw_list->AddLine(proj_wing[b + 1], proj_wing[b + 3], line_col, 1.8f);
					draw_list->AddLine(proj_wing[b + 3], proj_wing[b + 4], line_col, 1.5f);
					draw_list->AddLine(proj_wing[b + 4], proj_wing[b + 5], line_col, 1.5f);
					draw_list->AddLine(proj_wing[b + 5], proj_wing[b + 6], line_col, 1.5f);
					draw_list->AddLine(proj_wing[b + 6], proj_wing[b + 7], line_col, 1.5f);
					draw_list->AddLine(proj_wing[b + 7], proj_wing[b + 8], line_col, 1.5f);
					draw_list->AddLine(proj_wing[b + 8], proj_wing[b + 9], line_col, 1.5f);
					draw_list->AddLine(proj_wing[b + 9], proj_wing[b + 0], line_col, 1.2f);

					// Internal Fan Veins
					draw_list->AddLine(proj_wing[b + 1], proj_wing[b + 5], line_col, 1.2f);
					draw_list->AddLine(proj_wing[b + 1], proj_wing[b + 7], line_col, 1.2f);

					// Glowing Talon Claws
					draw_list->AddCircleFilled(proj_wing[b + 3], 2.5f, claw_col);
					draw_list->AddCircleFilled(proj_wing[b + 5], 2.5f, claw_col);
					draw_list->AddCircleFilled(proj_wing[b + 7], 2.5f, claw_col);
					draw_list->AddCircleFilled(proj_wing[b + 9], 2.5f, claw_col);
					draw_list->AddCircleFilled(proj_wing[b + 1], 3.0f, claw_col);
				}
			}

			// Mode-specific Edge Overlay
			if (sets->visuals.chams == 3) // Wireframe: Glowing Neon Polyline Mesh
			{
				for (const auto& tri : tri_list)
				{
					draw_list->AddTriangle(tri.p0, tri.p1, tri.p2, IM_COL32(sets->visuals.chams_t.r, sets->visuals.chams_t.g, sets->visuals.chams_t.b, 240), 1.2f);
				}
			}
			else if (sets->visuals.chams == 1) // Flat: Crisp silhouette borders
			{
				for (const auto& tri : tri_list)
				{
					draw_list->AddTriangle(tri.p0, tri.p1, tri.p2, IM_COL32(10, 10, 15, 60), 0.7f);
				}
			}
			else if (sets->visuals.chams == 2) // Shaded: Glossy rim highlight
			{
				for (const auto& tri : tri_list)
				{
					draw_list->AddTriangle(tri.p0, tri.p1, tri.p2, IM_COL32(255, 255, 255, 40), 0.8f);
				}
			}

			// Exact 3D Skeleton Joint Tracking anchored to actual 3D Mesh Vertices of tr_phoenix
			ImVec2 j_head = projected_pts[2709];
			ImVec2 j_neck = projected_pts[1022];
			ImVec2 j_l_shoulder = projected_pts[1792];
			ImVec2 j_r_shoulder = projected_pts[1070];
			ImVec2 j_l_elbow = projected_pts[680];
			ImVec2 j_r_elbow = projected_pts[1290];
			ImVec2 j_l_hand = projected_pts[520];
			ImVec2 j_r_hand = projected_pts[1465];
			ImVec2 j_pelvis = projected_pts[1632];
			ImVec2 j_l_knee = projected_pts[1906];
			ImVec2 j_r_knee = projected_pts[1691];
			ImVec2 j_l_foot = projected_pts[2370];
			ImVec2 j_r_foot = projected_pts[981];

			// 3D Skeleton ESP (Sleek, subtle, high-precision joint tracking)
			if (sets->visuals.skeleton)
			{
				ImU32 skel_col = IM_COL32(sets->visuals.esp_t.r, sets->visuals.esp_t.g, sets->visuals.esp_t.b, 200);
				ImU32 joint_glow = IM_COL32(255, 255, 255, 220);

				draw_list->AddLine(j_head, j_neck, skel_col, 1.5f);
				draw_list->AddLine(j_neck, j_pelvis, skel_col, 1.5f);
				draw_list->AddLine(j_neck, j_l_shoulder, skel_col, 1.2f);
				draw_list->AddLine(j_l_shoulder, j_l_elbow, skel_col, 1.2f);
				draw_list->AddLine(j_l_elbow, j_l_hand, skel_col, 1.2f);
				draw_list->AddLine(j_neck, j_r_shoulder, skel_col, 1.2f);
				draw_list->AddLine(j_r_shoulder, j_r_elbow, skel_col, 1.2f);
				draw_list->AddLine(j_r_elbow, j_r_hand, skel_col, 1.2f);
				draw_list->AddLine(j_pelvis, j_l_knee, skel_col, 1.2f);
				draw_list->AddLine(j_l_knee, j_l_foot, skel_col, 1.2f);
				draw_list->AddLine(j_pelvis, j_r_knee, skel_col, 1.2f);
				draw_list->AddLine(j_r_knee, j_r_foot, skel_col, 1.2f);

				// Subtle Joint Dots
				draw_list->AddCircleFilled(j_head, 2.5f, joint_glow);
				draw_list->AddCircleFilled(j_neck, 2.0f, joint_glow);
				draw_list->AddCircleFilled(j_l_elbow, 1.8f, joint_glow);
				draw_list->AddCircleFilled(j_r_elbow, 1.8f, joint_glow);
				draw_list->AddCircleFilled(j_l_hand, 1.8f, joint_glow);
				draw_list->AddCircleFilled(j_r_hand, 1.8f, joint_glow);
				draw_list->AddCircleFilled(j_l_knee, 1.8f, joint_glow);
				draw_list->AddCircleFilled(j_r_knee, 1.8f, joint_glow);
			}

			// 1. Natural Ground Contact Shadow
			ImVec2 floor_c(center_x, box_max.y + 3.0f);
			draw_list->AddEllipseFilled(floor_c, ImVec2(model_w * 0.42f, model_w * 0.11f), IM_COL32(0, 0, 0, 110), 0.0f, 24);

			// 3. 3D Arcane Magic Circle Runes (Ground - ONLY rendered when enabled)
			if (sets->visuals.magic_circle)
			{
				float rad = (sets->visuals.magic_circle_size * 1.3f + 15.0f) * scale;
				ImVec2 feet_pos(center_x, box_max.y + 4.0f);
				ImU32 rune_core = IM_COL32(sets->visuals.magic_circle_color.r, sets->visuals.magic_circle_color.g, sets->visuals.magic_circle_color.b, 240);
				ImU32 rune_glow = IM_COL32(sets->visuals.magic_circle_color.r, sets->visuals.magic_circle_color.g, sets->visuals.magic_circle_color.b, 75);

				// Outer Radiant Floor Bloom
				draw_list->AddEllipseFilled(feet_pos, ImVec2(rad * 1.22f, rad * 0.36f), rune_glow, 0.0f, 32);

				// Concentric Arcane Rings (Precision Astrological Dial)
				draw_list->AddEllipse(feet_pos, ImVec2(rad, rad * 0.30f), rune_core, 0.0f, 32, 2.2f);
				draw_list->AddEllipse(feet_pos, ImVec2(rad * 0.92f, rad * 0.276f), rune_core, 0.0f, 32, 1.0f);
				draw_list->AddEllipse(feet_pos, ImVec2(rad * 0.65f, rad * 0.195f), rune_core, 0.0f, 24, 1.5f);
				draw_list->AddEllipse(feet_pos, ImVec2(rad * 0.32f, rad * 0.096f), IM_COL32(255, 255, 255, 220), 0.0f, 16, 1.2f);

				// 16 Rotating Elder Futhark Runic Glyphs on Outer Ring
				int rune_pts = 16;
				for (int r = 0; r < rune_pts; r++)
				{
					float a = model_angle * 1.2f + (float)r * (2.0f * 3.14159f / (float)rune_pts);
					ImVec2 p_outer(feet_pos.x + std::cos(a) * rad, feet_pos.y + std::sin(a) * (rad * 0.30f));
					ImVec2 p_inner(feet_pos.x + std::cos(a) * (rad * 0.92f), feet_pos.y + std::sin(a) * (rad * 0.276f));
					draw_list->AddLine(p_outer, p_inner, rune_core, 1.2f);
					draw_list->AddCircleFilled(p_outer, 2.0f, IM_COL32(255, 255, 255, 240));
				}

				// Sacred Octagram (Dual Rotating Overlapping Squares - Counter Clockwise)
				int oct_pts = 8;
				std::vector<ImVec2> oct(oct_pts);
				for (int s = 0; s < oct_pts; s++)
				{
					float sa = -model_angle * 1.4f + (float)s * (2.0f * 3.14159f / 8.0f);
					oct[s] = ImVec2(feet_pos.x + std::cos(sa) * (rad * 0.65f), feet_pos.y + std::sin(sa) * (rad * 0.195f));
				}
				for (int s = 0; s < oct_pts; s++)
				{
					draw_list->AddLine(oct[s], oct[(s + 2) % oct_pts], rune_core, 1.5f);
				}

				// Floating Rune Energy Motes Rising Upward
				for (int ep = 0; ep < 6; ep++)
				{
					float ep_t = model_angle * 2.0f + (float)ep * 1.1f;
					float ep_y = std::fmod(ep_t * 20.0f, 45.0f * scale);
					float ep_x = std::sin(ep_t * 1.8f) * (rad * 0.75f);
					float ep_a = (1.0f - (ep_y / (45.0f * scale))) * 220.0f;
					draw_list->AddCircleFilled(ImVec2(center_x + ep_x, feet_pos.y - ep_y), 1.8f, IM_COL32(255, 255, 255, (int)ep_a));
				}
			}

			// 4. Subtle Silk Ribbon Chin Strap for Nón Lá (Only when Nón Lá is active)
			if (sets->visuals.head_accessory == 1)
			{
				const auto& hv = g_phoenix_vertices[2674];
				float rx = hv.x * cos_a - hv.y * sin_a;
				float rz = hv.z - 3.2f;
				ImVec2 rim_l(center_x + (rx - 16.0f) * scale, center_y + (38.0f - rz) * scale);
				ImVec2 rim_r(center_x + (rx + 16.0f) * scale, center_y + (38.0f - rz) * scale);

				ImVec2 chin_pos = projected_pts[2709]; // Under Head/Chin
				chin_pos.y += 8.0f * scale;
				float strap_swing = std::sin(model_angle * 2.8f) * 3.5f;
				ImVec2 strap_knot(chin_pos.x + strap_swing, chin_pos.y + 2.0f);

				ImU32 silk_col = IM_COL32(235, 55, 105, 240); // Soft Pink/Red Silk
				draw_list->AddLine(rim_l, strap_knot, silk_col, 2.0f);
				draw_list->AddLine(rim_r, strap_knot, silk_col, 2.0f);
				draw_list->AddCircleFilled(strap_knot, 2.8f, silk_col);
				draw_list->AddLine(strap_knot, ImVec2(strap_knot.x - 3.0f + strap_swing * 0.8f, strap_knot.y + 12.0f), silk_col, 1.8f);
				draw_list->AddLine(strap_knot, ImVec2(strap_knot.x + 4.0f + strap_swing * 0.8f, strap_knot.y + 15.0f), silk_col, 1.8f);
			}

			// 5. Weapon Laser Sight in Preview (Projecting Volumetric Neon Beam)
			if (sets->visuals.laser_sight)
			{
				ImVec2 hand_pos = projected_pts[1465]; // Right Hand
				ImVec2 laser_end(hand_pos.x + 120.0f * cos_a, hand_pos.y + 40.0f);
				ImU32 laser_c = IM_COL32(sets->visuals.laser_sight_color.r, sets->visuals.laser_sight_color.g, sets->visuals.laser_sight_color.b, 255);
				ImU32 laser_glow = IM_COL32(sets->visuals.laser_sight_color.r, sets->visuals.laser_sight_color.g, sets->visuals.laser_sight_color.b, 90);

				draw_list->AddLine(hand_pos, laser_end, laser_glow, 5.0f);
				draw_list->AddLine(hand_pos, laser_end, laser_c, 2.2f);
				draw_list->AddLine(hand_pos, laser_end, IM_COL32(255, 255, 255, 240), 1.0f);
				draw_list->AddCircleFilled(laser_end, 4.0f, laser_c);
				draw_list->AddCircleFilled(laser_end, 2.0f, IM_COL32(255, 255, 255, 255));
			}

			// --- DYNAMICALLY POSITIONED 2D ESP INDICATORS (INTERACTIVE CLICKABLE) ---
			ImU32 esp_col = IM_COL32(sets->visuals.esp_t.r, sets->visuals.esp_t.g, sets->visuals.esp_t.b, 255);
			ImVec2 mouse_pos = ImGui::GetIO().MousePos;
			bool mouse_clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);

			// Instruction banner for interactive 3D model positioning
			draw_list->AddText(ImVec2(cursor.x + 16, cursor.y + size.y - 24), IM_COL32(0, 220, 255, 220), "Click Name/HP/AP/Weapon on 3D Model to change position!");

			// 2D Bounding Box around player
			if (sets->visuals.esp_show[1])
			{
				draw_list->AddRect(box_min, box_max, esp_col, 0, 0, 1.8f);
				draw_list->AddRect(ImVec2(box_min.x - 1, box_min.y - 1), ImVec2(box_max.x + 1, box_max.y + 1), IM_COL32(0, 0, 0, 180), 0, 0, 1.0f);
			}

			// Player Name Tag (Interactive Clickable)
			if (sets->visuals.esp_show[0])
			{
				const char* p_name = "Enemy_Player [14.2m]";
				ImVec2 name_sz = ImGui::CalcTextSize(p_name);
				ImVec2 name_pos;

				if (sets->visuals.name_pos == 0) // Top
					name_pos = ImVec2(center_x - name_sz.x * 0.5f, box_min.y - name_sz.y - 4.0f);
				else if (sets->visuals.name_pos == 1) // Bottom
					name_pos = ImVec2(center_x - name_sz.x * 0.5f, box_max.y + 4.0f);
				else if (sets->visuals.name_pos == 2) // Left
					name_pos = ImVec2(box_min.x - name_sz.x - 8.0f, center_y - name_sz.y * 0.5f);
				else // Right
					name_pos = ImVec2(box_max.x + 8.0f, center_y - name_sz.y * 0.5f);

				ImRect name_bb(ImVec2(name_pos.x - 4, name_pos.y - 2), ImVec2(name_pos.x + name_sz.x + 4, name_pos.y + name_sz.y + 2));
				bool name_hovered = name_bb.Contains(mouse_pos);
				if (name_hovered)
				{
					draw_list->AddRectFilled(name_bb.Min, name_bb.Max, IM_COL32(0, 200, 255, 250), 4.0f);
					if (mouse_clicked) { sets->visuals.name_pos = (sets->visuals.name_pos + 1) % 4; }
				}
				else
				{
					draw_list->AddRectFilled(name_bb.Min, name_bb.Max, IM_COL32(12, 16, 26, 220), 4.0f);
				}
				draw_list->AddText(name_pos, IM_COL32(255, 255, 255, 255), p_name);
			}

			// Health Bar (Interactive Clickable)
			if (sets->visuals.esp_bar[0])
			{
				float hp_pct = 0.85f;
				ImU32 hp_col_top = IM_COL32(100, 255, 120, 255);
				ImU32 hp_col_bot = IM_COL32(255, 200, 40, 255);

				if (sets->visuals.health_bar_pos == 0 || sets->visuals.health_bar_pos == 1) // Left or Right
				{
					float x_off = (sets->visuals.health_bar_pos == 0) ? (box_min.x - 8.0f) : (box_max.x + 4.0f);
					ImVec2 bar_min(x_off - 4.0f, box_min.y);
					ImVec2 bar_max(x_off, box_max.y);

					ImRect hp_bb(ImVec2(bar_min.x - 4, bar_min.y - 2), ImVec2(bar_max.x + 4, bar_max.y + 2));
					bool hp_hovered = hp_bb.Contains(mouse_pos);
					if (hp_hovered && mouse_clicked) { sets->visuals.health_bar_pos = (sets->visuals.health_bar_pos + 1) % 4; }

					draw_list->AddRectFilled(bar_min, bar_max, IM_COL32(10, 12, 18, 230), 2.0f);
					draw_list->AddRect(ImVec2(bar_min.x - 1.0f, bar_min.y - 1.0f), ImVec2(bar_max.x + 1.0f, bar_max.y + 1.0f), hp_hovered ? IM_COL32(0, 255, 255, 255) : IM_COL32(0, 0, 0, 220), 2.0f, 0, 1.0f);

					float fill_h = (bar_max.y - bar_min.y) * hp_pct;
					ImVec2 fill_min(bar_min.x, bar_max.y - fill_h);
					draw_list->AddRectFilledMultiColor(fill_min, bar_max, hp_col_top, hp_col_top, hp_col_bot, hp_col_bot);

					draw_list->AddText(ImVec2(bar_min.x - 18.0f, fill_min.y - 5.0f), IM_COL32(255, 255, 255, 255), "85");
				}
				else // Top or Bottom
				{
					float y_off = (sets->visuals.health_bar_pos == 2) ? (box_min.y - 8.0f) : (box_max.y + 4.0f);
					ImVec2 bar_min(box_min.x, y_off);
					ImVec2 bar_max(box_max.x, y_off + 4.0f);

					ImRect hp_bb(ImVec2(bar_min.x - 2, bar_min.y - 4), ImVec2(bar_max.x + 2, bar_max.y + 4));
					bool hp_hovered = hp_bb.Contains(mouse_pos);
					if (hp_hovered && mouse_clicked) { sets->visuals.health_bar_pos = (sets->visuals.health_bar_pos + 1) % 4; }

					draw_list->AddRectFilled(bar_min, bar_max, IM_COL32(10, 12, 18, 230), 2.0f);
					draw_list->AddRect(ImVec2(bar_min.x - 1.0f, bar_min.y - 1.0f), ImVec2(bar_max.x + 1.0f, bar_max.y + 1.0f), hp_hovered ? IM_COL32(0, 255, 255, 255) : IM_COL32(0, 0, 0, 220), 2.0f, 0, 1.0f);

					float fill_w = (bar_max.x - bar_min.x) * hp_pct;
					ImVec2 fill_max(bar_min.x + fill_w, bar_max.y);
					draw_list->AddRectFilledMultiColor(bar_min, fill_max, hp_col_top, hp_col_top, hp_col_bot, hp_col_bot);
				}
			}

			// Armor Bar (Interactive Clickable)
			if (sets->visuals.esp_bar[1])
			{
				float ap_pct = 1.00f;
				ImU32 ap_col_top = IM_COL32(0, 200, 255, 255);
				ImU32 ap_col_bot = IM_COL32(100, 120, 255, 255);

				if (sets->visuals.armor_bar_pos == 0 || sets->visuals.armor_bar_pos == 1) // Left or Right
				{
					float x_off = (sets->visuals.armor_bar_pos == 0) ? (box_min.x - 16.0f) : (box_max.x + 12.0f);
					ImVec2 bar_min(x_off - 4.0f, box_min.y);
					ImVec2 bar_max(x_off, box_max.y);

					ImRect ap_bb(ImVec2(bar_min.x - 4, bar_min.y - 2), ImVec2(bar_max.x + 4, bar_max.y + 2));
					bool ap_hovered = ap_bb.Contains(mouse_pos);
					if (ap_hovered && mouse_clicked) { sets->visuals.armor_bar_pos = (sets->visuals.armor_bar_pos + 1) % 4; }

					draw_list->AddRectFilled(bar_min, bar_max, IM_COL32(10, 12, 18, 230), 2.0f);
					draw_list->AddRect(ImVec2(bar_min.x - 1.0f, bar_min.y - 1.0f), ImVec2(bar_max.x + 1.0f, bar_max.y + 1.0f), ap_hovered ? IM_COL32(0, 255, 255, 255) : IM_COL32(0, 0, 0, 220), 2.0f, 0, 1.0f);

					float fill_h = (bar_max.y - bar_min.y) * ap_pct;
					ImVec2 fill_min(bar_min.x, bar_max.y - fill_h);
					draw_list->AddRectFilledMultiColor(fill_min, bar_max, ap_col_top, ap_col_top, ap_col_bot, ap_col_bot);

					float badge_x = (sets->visuals.armor_bar_pos == 0) ? (bar_min.x - 14.0f) : (bar_max.x + 3.0f);
					draw_list->AddText(ImVec2(badge_x, bar_min.y - 2.0f), IM_COL32(0, 200, 255, 255), "HK");
				}
				else
				{
					float y_off = (sets->visuals.armor_bar_pos == 2) ? (box_min.y - 13.0f) : (box_max.y + 9.0f);
					ImVec2 bar_min(box_min.x, y_off);
					ImVec2 bar_max(box_max.x, y_off + 4.0f);

					ImRect ap_bb(ImVec2(bar_min.x - 2, bar_min.y - 4), ImVec2(bar_max.x + 2, bar_max.y + 4));
					bool ap_hovered = ap_bb.Contains(mouse_pos);
					if (ap_hovered && mouse_clicked) { sets->visuals.armor_bar_pos = (sets->visuals.armor_bar_pos + 1) % 4; }

					draw_list->AddRectFilled(bar_min, bar_max, IM_COL32(10, 12, 18, 230), 2.0f);
					draw_list->AddRect(ImVec2(bar_min.x - 1.0f, bar_min.y - 1.0f), ImVec2(bar_max.x + 1.0f, bar_max.y + 1.0f), ap_hovered ? IM_COL32(0, 255, 255, 255) : IM_COL32(0, 0, 0, 220), 2.0f, 0, 1.0f);

					float fill_w = (bar_max.x - bar_min.x) * ap_pct;
					ImVec2 fill_max(bar_min.x + fill_w, bar_max.y);
					draw_list->AddRectFilledMultiColor(bar_min, fill_max, ap_col_top, ap_col_top, ap_col_bot, ap_col_bot);
				}
			}

			// Active Weapon Text (Interactive Clickable)
			if (sets->visuals.esp_show[2])
			{
				const char* wpn_txt = "AK-47 | Redline [30/90]";
				ImVec2 wpn_sz = ImGui::CalcTextSize(wpn_txt);
				ImVec2 wpn_pos;

				if (sets->visuals.weapon_pos == 0) // Top
					wpn_pos = ImVec2(center_x - wpn_sz.x * 0.5f, box_min.y - wpn_sz.y - 22.0f);
				else if (sets->visuals.weapon_pos == 1) // Bottom
					wpn_pos = ImVec2(center_x - wpn_sz.x * 0.5f, box_max.y + 5.0f);
				else if (sets->visuals.weapon_pos == 2) // Left
					wpn_pos = ImVec2(box_min.x - wpn_sz.x - 14.0f, center_y + 10.0f);
				else // Right
					wpn_pos = ImVec2(box_max.x + 14.0f, center_y + 10.0f);

				ImRect wpn_bb(ImVec2(wpn_pos.x - 4, wpn_pos.y - 2), ImVec2(wpn_pos.x + wpn_sz.x + 4, wpn_pos.y + wpn_sz.y + 2));
				bool wpn_hovered = wpn_bb.Contains(mouse_pos);
				if (wpn_hovered)
				{
					draw_list->AddRectFilled(wpn_bb.Min, wpn_bb.Max, IM_COL32(255, 200, 50, 240), 4.0f);
					if (mouse_clicked) { sets->visuals.weapon_pos = (sets->visuals.weapon_pos + 1) % 4; }
				}
				else
				{
					draw_list->AddRectFilled(wpn_bb.Min, wpn_bb.Max, IM_COL32(12, 16, 26, 220), 4.0f);
				}
				draw_list->AddText(wpn_pos, IM_COL32(255, 255, 255, 255), wpn_txt);
			}

			// Snaplines
			if (sets->visuals.esp_show[3])
			{
				draw_list->AddLine(ImVec2(center_x, cursor.y + size.y - 12.0f), ImVec2(center_x, box_max.y), esp_col, 1.5f);
			}
		}

		ImGui::Dummy(size);
	}

	// =========================================================================
	// THEME DESIGN SYSTEM (AUTHENTIC TO SCREENSHOTS)
	// =========================================================================

	void ApplyTheme(int theme_id)
	{
		current_theme = theme_id;
		ImGuiStyle& style = ImGui::GetStyle();

		style.WindowPadding     = ImVec2(12.0f, 12.0f);
		style.FramePadding      = ImVec2(8.0f, 4.0f);
		style.ItemSpacing       = ImVec2(8.0f, 6.0f);
		style.ItemInnerSpacing  = ImVec2(6.0f, 6.0f);
		style.PopupBorderSize   = 1.0f;

		switch (theme_id)
		{
		case THEME_SKEET: // 2. Gamesense / Skeet (Screenshot 3)
			ui_accent_color = ImVec4(0.635f, 0.847f, 0.098f, 1.00f); // Lime Green #A2D819
			style.WindowRounding    = 4.0f;
			style.ChildRounding     = 2.0f;
			style.FrameRounding     = 2.0f;
			style.PopupRounding     = 2.0f;
			style.ScrollbarRounding = 2.0f;
			style.GrabRounding      = 1.0f;
			style.TabRounding       = 2.0f;
			style.WindowBorderSize  = 1.0f;
			style.ChildBorderSize   = 1.0f;
			style.FrameBorderSize   = 1.0f;

			style.Colors[ImGuiCol_Text]                  = ImVec4(0.92f, 0.93f, 0.95f, 1.00f);
			style.Colors[ImGuiCol_TextDisabled]          = ImVec4(0.40f, 0.42f, 0.48f, 1.00f);
			style.Colors[ImGuiCol_WindowBg]              = ImVec4(0.07f, 0.07f, 0.08f, 0.98f);
			style.Colors[ImGuiCol_ChildBg]               = ImVec4(0.09f, 0.09f, 0.10f, 0.98f);
			style.Colors[ImGuiCol_PopupBg]               = ImVec4(0.08f, 0.08f, 0.09f, 0.98f);
			style.Colors[ImGuiCol_Border]                = ImVec4(0.20f, 0.20f, 0.22f, 1.00f);
			style.Colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
			style.Colors[ImGuiCol_FrameBg]               = ImVec4(0.12f, 0.12f, 0.14f, 1.00f);
			style.Colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.16f, 0.16f, 0.18f, 1.00f);
			style.Colors[ImGuiCol_FrameBgActive]         = ImVec4(0.20f, 0.20f, 0.22f, 1.00f);
			style.Colors[ImGuiCol_TitleBg]               = ImVec4(0.07f, 0.07f, 0.08f, 1.00f);
			style.Colors[ImGuiCol_TitleBgActive]         = ImVec4(0.09f, 0.09f, 0.10f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.07f, 0.07f, 0.08f, 0.60f);
			style.Colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.16f, 0.16f, 0.18f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.22f, 0.22f, 0.24f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarGrabActive]   = ui_accent_color;
			style.Colors[ImGuiCol_CheckMark]             = ui_accent_color;
			style.Colors[ImGuiCol_SliderGrab]            = ui_accent_color;
			style.Colors[ImGuiCol_SliderGrabActive]      = ImVec4(0.75f, 0.95f, 0.20f, 1.00f);
			style.Colors[ImGuiCol_Button]                = ImVec4(0.12f, 0.12f, 0.14f, 1.00f);
			style.Colors[ImGuiCol_ButtonHovered]         = ImVec4(0.18f, 0.18f, 0.20f, 1.00f);
			style.Colors[ImGuiCol_ButtonActive]          = ui_accent_color;
			style.Colors[ImGuiCol_Header]                = ImVec4(0.14f, 0.14f, 0.16f, 1.00f);
			style.Colors[ImGuiCol_HeaderHovered]         = ImVec4(0.20f, 0.20f, 0.22f, 1.00f);
			style.Colors[ImGuiCol_HeaderActive]          = ui_accent_color;
			style.Colors[ImGuiCol_Separator]             = ImVec4(0.20f, 0.20f, 0.22f, 1.00f);
			style.Colors[ImGuiCol_SeparatorHovered]      = ui_accent_color;
			style.Colors[ImGuiCol_SeparatorActive]       = ui_accent_color;
			break;

		case THEME_NEVERLOSE_V4: // Neverlose CS2 v4 (Dark / Blue / Light)
		default:
			ui_accent_color = ImVec4(0.220f, 0.741f, 0.973f, 1.00f); // #38BDF8
			style.WindowRounding    = 10.0f;
			style.ChildRounding     = 8.0f;
			style.FrameRounding     = 5.0f;
			style.PopupRounding     = 6.0f;
			style.ScrollbarRounding = 4.0f;
			style.GrabRounding      = 4.0f;
			style.TabRounding       = 5.0f;
			style.WindowBorderSize  = 1.0f;
			style.ChildBorderSize   = 1.0f;
			style.FrameBorderSize   = 1.0f;

			style.Colors[ImGuiCol_Text]                  = ImVec4(0.945f, 0.961f, 0.976f, 1.00f); // #F1F5F9
			style.Colors[ImGuiCol_TextDisabled]          = ImVec4(0.545f, 0.584f, 0.659f, 1.00f); // #8B95A8
			style.Colors[ImGuiCol_WindowBg]              = ImVec4(0.043f, 0.051f, 0.071f, 0.99f); // #0B0D12
			style.Colors[ImGuiCol_ChildBg]               = ImVec4(0.063f, 0.078f, 0.114f, 0.98f); // #10141D
			style.Colors[ImGuiCol_PopupBg]               = ImVec4(0.067f, 0.082f, 0.118f, 0.99f); // #11151E
			style.Colors[ImGuiCol_Border]                = ImVec4(0.137f, 0.169f, 0.231f, 1.00f); // #232B3B
			style.Colors[ImGuiCol_BorderShadow]          = ImVec4(0.000f, 0.000f, 0.000f, 0.00f);
			style.Colors[ImGuiCol_FrameBg]               = ImVec4(0.086f, 0.110f, 0.157f, 1.00f); // #161C28
			style.Colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.122f, 0.157f, 0.224f, 1.00f);
			style.Colors[ImGuiCol_FrameBgActive]         = ImVec4(0.153f, 0.196f, 0.278f, 1.00f);
			style.Colors[ImGuiCol_TitleBg]               = ImVec4(0.043f, 0.051f, 0.071f, 1.00f);
			style.Colors[ImGuiCol_TitleBgActive]         = ImVec4(0.063f, 0.078f, 0.114f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.043f, 0.051f, 0.071f, 0.60f);
			style.Colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.137f, 0.169f, 0.231f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.200f, 0.251f, 0.341f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarGrabActive]   = ui_accent_color;
			style.Colors[ImGuiCol_CheckMark]             = ui_accent_color;
			style.Colors[ImGuiCol_SliderGrab]            = ui_accent_color;
			style.Colors[ImGuiCol_SliderGrabActive]      = ImVec4(0.176f, 0.831f, 0.749f, 1.00f); // #2DD4BF
			style.Colors[ImGuiCol_Button]                = ImVec4(0.090f, 0.114f, 0.165f, 1.00f);
			style.Colors[ImGuiCol_ButtonHovered]         = ImVec4(0.133f, 0.173f, 0.247f, 1.00f);
			style.Colors[ImGuiCol_ButtonActive]          = ui_accent_color;
			style.Colors[ImGuiCol_Header]                = ImVec4(0.110f, 0.145f, 0.212f, 1.00f);
			style.Colors[ImGuiCol_HeaderHovered]         = ImVec4(0.149f, 0.196f, 0.286f, 1.00f);
			style.Colors[ImGuiCol_HeaderActive]          = ui_accent_color;
			style.Colors[ImGuiCol_Separator]             = ImVec4(0.137f, 0.169f, 0.231f, 1.00f);
			style.Colors[ImGuiCol_SeparatorHovered]      = ui_accent_color;
			style.Colors[ImGuiCol_SeparatorActive]       = ui_accent_color;
			break;
		}
	}

	static void BeginGroupbox(const char* title, float height = 0.0f)
	{
		ImGui::PushID(title);
		ImGuiChildFlags flags = ImGuiChildFlags_Borders;
		if (height <= 0.0f)
			flags |= ImGuiChildFlags_AutoResizeY;
		ImGui::BeginChild("##grpbox", ImVec2(0, height), flags);
		ImGui::TextColored(ui_accent_color, "%s", title);
		ImGui::Separator();
		ImGui::Spacing();
	}

	static void EndGroupbox()
	{
		ImGui::EndChild();
		ImGui::Spacing();
		ImGui::PopID();
	}

	static void RenderRagebotTab(float tab_alpha)
	{
		float col_w = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;

		// Column 1: Aimbot Logic & Targeting
		ImGui::BeginChild("RageCol1", ImVec2(col_w, 0), false);
		{
			BeginGroupbox("Aimbot Master");
			AnimatedSwitch("Enable Ragebot##rage_main", &sets->rage.enabled);
			AnimatedSwitch("Auto Knife (Knifebot)##rage_kb", &sets->legit.knifebot);
			AnimatedSwitch("Silent Aim##rage_silent", &sets->rage.silent);
			AnimatedSwitch("Automatic Fire##rage_autoshoot", &sets->rage.autoshoot);
			AnimatedSwitch("Automatic Scope##rage_autoscope", &sets->rage.autoscope);
			AnimatedSwitch("Automatic Stop##rage_autostop", &sets->rage.autostop);
			AnimatedSwitch("Aim Through Walls##rage_autowall", &sets->rage.autowall);
			ImGui::SetNextItemWidth(170);
			ImGui::SliderFloat("Hit Chance##rage_hc", &sets->rage.hitchance, 0.0f, 100.0f, "%.0f%%");
			ImGui::SetNextItemWidth(170);
			ImGui::SliderFloat("Min Damage (Visible)", &sets->rage.min_damage_visible, 1.0f, 100.0f, "%.0f hp");
			ImGui::SetNextItemWidth(170);
			ImGui::SliderFloat("Min Damage (Autowall)", &sets->rage.min_damage_autowall, 1.0f, 100.0f, "%.0f hp");
			EndGroupbox();
		}
		ImGui::EndChild();

		ImGui::SameLine();

		// Column 2: Target Selection & Accuracy
		ImGui::BeginChild("RageCol2", ImVec2(col_w, 0), false);
		{
			BeginGroupbox("Target Selection & Accuracy");
			const char* baim_modes[] = { "Default", "Prefer Body Aim", "Force Body Aim" };
			ImGui::SetNextItemWidth(170);
			ImGui::Combo("Body Aim##rage_baim", &sets->rage.body_aim_mode, baim_modes, IM_ARRAYSIZE(baim_modes));
			AnimatedSwitch("Head Hitbox##rage_hb_head", &sets->rage.hitbox[0]);
			AnimatedSwitch("Chest Hitbox##rage_hb_chest", &sets->rage.hitbox[1]);
			AnimatedSwitch("Stomach Hitbox##rage_hb_stom", &sets->rage.hitbox[2]);
			AnimatedSwitch("Arms Hitbox##rage_hb_arms", &sets->rage.hitbox[3]);
			AnimatedSwitch("Legs Hitbox##rage_hb_legs", &sets->rage.hitbox[4]);
			AnimatedSwitch("Magic Bullet / Double Tap##rage_mb", &sets->rage.magic_bullet);
			EndGroupbox();
		}
		ImGui::EndChild();
	}

	static void RenderAntiAimTab(float tab_alpha)
	{
		float col_w = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;

		// Column 1: Unified Pitch & Yaw Angles (Spinbot)
		ImGui::BeginChild("AntiAimCol1", ImVec2(col_w, 0), false);
		{
			BeginGroupbox("Unified Anti-Aim & Spinbot");
			AnimatedSwitch("Enable Anti-Aim / Spinbot", &sets->rage.anti_aim);
			
			const char* pitch_modes[] = { "Off", "Down (Emotion 89°)", "Up (Fakeping -89°)", "Zero (0°)" };
			ImGui::SetNextItemWidth(170);
			ImGui::Combo("Pitch Angle", &sets->rage.pitch_aa, pitch_modes, IM_ARRAYSIZE(pitch_modes));

			const char* yaw_modes[] = { "Off", "Backwards (180°)", "Spinbot (360°)", "Jitter (±90°)", "Sideways (90°)", "At Target", "Away From Target", "Random Jitter" };
			ImGui::SetNextItemWidth(170);
			ImGui::Combo("Yaw Angle", &sets->rage.yaw_aa, yaw_modes, IM_ARRAYSIZE(yaw_modes));

			AnimatedSwitch("Random Jitter Amp", &sets->rage.aa_jitter_random);
			const char* res_modes[] = { "Off", "Last Angle", "Bruteforce", "Auto" };
			ImGui::SetNextItemWidth(170);
			ImGui::Combo("Resolver Mode", &sets->rage.resolver_mode, res_modes, IM_ARRAYSIZE(res_modes));
			AnimatedSwitch("Threat Priority", &sets->rage.threat_priority);
			AnimatedSwitch("Lethal Aim", &sets->rage.lethal_aim);
			if (sets->rage.yaw_aa == 2 || sets->rage.spinbot)
			{
				const char* spin_modes[] = { "Max-Speed Spin (Continuous)", "Robotic / Stepped Spin" };
				ImGui::SetNextItemWidth(170);
				ImGui::Combo("Spin Mode", &sets->rage.spin_mode, spin_modes, IM_ARRAYSIZE(spin_modes));
				ImGui::SetNextItemWidth(170);
				ImGui::SliderFloat("Spin Speed", &sets->rage.spin_speed, 5.0f, 1440.0f, "%.0f deg/s");
			}
			EndGroupbox();
		}
		ImGui::EndChild();

		ImGui::SameLine();

		// Column 2: Fake Lag & Exploits
		ImGui::BeginChild("AntiAimCol2", ImVec2(col_w, 0), false);
		{
			BeginGroupbox("Fake Lag & Exploits");
			AnimatedSwitch("Enable FakeLag Engine", &sets->misc.fakelag_enabled);
			if (sets->misc.fakelag_enabled)
			{
				ImGui::SetNextItemWidth(170);
				ImGui::SliderInt("FakeLag Limit", &sets->misc.fakelag_limit, 1, 16, "%d ticks");
				ImGui::SetNextItemWidth(170);
				ImGui::SliderInt("FakeLag Variance", &sets->misc.fakelag_random, 0, 8, "%d ticks");
			}
			AnimatedSwitch("Smart Fake Lag", &sets->misc.fakelag_smart);
			AnimatedSwitch("Peek Only", &sets->misc.fakelag_peek_only);
			AnimatedSwitch("Fake Duck (Crouch Peek)", &sets->misc.fake_duck);
			AnimatedSwitch("Auto Peek / Jiggle", &sets->misc.auto_peek);
			AnimatedSwitch("Fast Stop", &sets->misc.fast_stop);
			EndGroupbox();
		}
		ImGui::EndChild();
	}

	static void RenderLegitbotTab(float tab_alpha)
	{
		float col_w = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;

		// Column 1: Aimbot & Recoil Control (RCS)
		ImGui::BeginChild("LegitCol1", ImVec2(col_w, 0), false);
		{
			BeginGroupbox("Aim Assistance & Trigger");
			AnimatedSwitch("Enable Legitbot", &sets->legit.enabled);
			AnimatedSwitch("Auto Knife (Knifebot)", &sets->legit.knifebot);
			AnimatedSwitch("Automatic Fire (Autopistol)", &sets->misc.autopistol);
			AnimatedSwitch("Triggerbot", &sets->legit.trigger._enabled);
			ImGui::SetNextItemWidth(170);
			ImGui::SliderFloat("Trigger Delay", &sets->legit.trigger.delay, 0.0f, 1.0f, "%.2f s");
			ImGui::SetNextItemWidth(170);
			ImGui::SliderFloat("Aimbot Field of View", &sets->legit.aim.fov, 0.0f, 30.0f, "%.1f°");
			if (ImGui::SliderFloat("Smooth Amount X", &sets->legit.aim.smooth[0], 0.0f, 100.0f, "%.1f"))
				sets->legit.aim.smooth[1] = sets->legit.aim.smooth[0];
			ImGui::SetNextItemWidth(170);
			if (ImGui::SliderFloat("FOV Humanize X", &sets->legit.aim.humanize[0], 0.0f, 5.0f, "%.1fx"))
				sets->legit.aim.humanize[1] = sets->legit.aim.humanize[0];
			EndGroupbox();

			BeginGroupbox("Target Hitbox Filter");
			AnimatedSwitch("Head Hitbox", &sets->legit.aim.hitbox[0]);
			AnimatedSwitch("Chest Hitbox", &sets->legit.aim.hitbox[1]);
			AnimatedSwitch("Pelvis Hitbox", &sets->legit.aim.hitbox[2]);
			AnimatedSwitch("Arms Hitbox", &sets->legit.aim.hitbox[3]);
			AnimatedSwitch("Legs Hitbox", &sets->legit.aim.hitbox[4]);
			EndGroupbox();
		}
		ImGui::EndChild();

		ImGui::SameLine();

		// Column 2: Backtrack & RCS
		ImGui::BeginChild("LegitCol2", ImVec2(col_w, 0), false);
		{
			BeginGroupbox("Recoil Control System (RCS)");
			AnimatedSwitch("Enable RCS", &sets->legit.aim.enable_rcs);
			AnimatedSwitch("Standalone RCS", &sets->legit.aim.standalone_rcs);
			ImGui::SetNextItemWidth(170);
			ImGui::SliderFloat("RCS Pitch Mult", &sets->legit.aim.rcs[0], 0.0f, 2.0f, "%.2fx");
			ImGui::SetNextItemWidth(170);
			ImGui::SliderFloat("RCS Yaw Mult", &sets->legit.aim.rcs[1], 0.0f, 2.0f, "%.2fx");
			EndGroupbox();

			BeginGroupbox("Backtrack Engine");
			AnimatedSwitch("Enable Backtrack", &sets->legit.backtrack.enabled);
			ImGui::SetNextItemWidth(170);
			ImGui::SliderInt("Backtrack Ticks", &sets->legit.backtrack.ticks, 1, 32, "%d ticks");
			const char* bt_sel[] = { "Closest FOV", "Max Damage", "Lethal First", "Hitchance" };
			ImGui::SetNextItemWidth(170);
			ImGui::Combo("BT Select", &sets->legit.backtrack.select_mode, bt_sel, IM_ARRAYSIZE(bt_sel));
			AnimatedSwitch("Draw Backtrack Records", &sets->legit.backtrack.style[0]);
			EndGroupbox();
		}
		ImGui::EndChild();
	}

	static void RenderPlayersEspTab(float tab_alpha)
	{
		static int esp_subtab = 0;
		const char* subtab_names[] = { "Player ESP & Chams", "3D Accessories", "Combat & World FX", "Camera & Extra" };
		
		// Subtab bar with smooth styling
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
		for (int s = 0; s < IM_ARRAYSIZE(subtab_names); s++)
		{
			if (s > 0) ImGui::SameLine();
			bool active = (esp_subtab == s);
			if (active)
			{
				ImGui::PushStyleColor(ImGuiCol_Button, ui_accent_color);
				ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
			}
			else
			{
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.12f, 0.16f, 0.90f));
				ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.70f, 0.70f, 0.78f, 1.00f));
			}

			if (ImGui::Button(subtab_names[s], ImVec2((ImGui::GetContentRegionAvail().x - (3 - s) * 6.0f) / (4.0f - s), 28.0f)))
			{
				esp_subtab = s;
			}
			ImGui::PopStyleColor(2);
		}
		ImGui::PopStyleVar();
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();

		float col_w = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;

		if (esp_subtab == 0) // 1. Player ESP & Chams
		{
			// Column 1: Player Info & Flags
			ImGui::BeginChild("EspCol1", ImVec2(col_w, 0), false);
			{
				BeginGroupbox("Player ESP Overlay");
				AnimatedSwitch("Enable Visuals Engine", &sets->visuals.enabled);
				AnimatedSwitch("Draw Teammates", &sets->visuals.friends);
				AnimatedSwitch("Player Names", &sets->visuals.esp_show[0]);
				AnimatedSwitch("2D Bounding Box", &sets->visuals.esp_show[1]);
				AnimatedSwitch("Skeleton ESP (Bones)", &sets->visuals.skeleton);
				AnimatedSwitch("Health Bar", &sets->visuals.esp_bar[0]);
				AnimatedSwitch("Armor Bar", &sets->visuals.esp_bar[1]);
				AnimatedSwitch("Ammo Bar", &sets->visuals.esp_bar[2]);
				AnimatedSwitch("Active Weapon Text", &sets->visuals.esp_show[2]);
				AnimatedSwitch("Snaplines to Enemy", &sets->visuals.esp_show[3]);
				EndGroupbox();

				BeginGroupbox("Player Status Flags");
				AnimatedSwitch("Flag [HK] (Helmet/Kevlar)", &sets->visuals.flag_hk);
				AnimatedSwitch("Flag [SCOPED]", &sets->visuals.flag_scoped);
				AnimatedSwitch("Flag [RELOADING]", &sets->visuals.flag_reloading);
				AnimatedSwitch("Flag [FLASHED]", &sets->visuals.flag_flashed);
				EndGroupbox();
			}
			ImGui::EndChild();

			ImGui::SameLine();

			// Column 2: Player Chams & Custom 3D Model
			ImGui::BeginChild("EspCol2", ImVec2(col_w, 0), false);
			{
				BeginGroupbox("Player Chams");
				const char* chams_modes[] = { "Off", "Flat Matte", "CS:S Textured", "Glow Rim", "Liquid Chrome", "Rainbow Prism", "Molten Lava", "Matrix Glitch", "Wireframe Mesh", "Ghost X-Ray", "24K Gold" };
				ImGui::SetNextItemWidth(160);
				ImGui::Combo("Chams Mode", &sets->visuals.chams, chams_modes, IM_ARRAYSIZE(chams_modes));
				AnimatedSwitch("XQZ Chams (Through Walls)", &sets->visuals.chams_style[0]);
				AnimatedSwitch("Ignore Local Chams (Keep Own Skin)", &sets->visuals.chams_ignore_local);
				ColorEdit3Custom("Terrorist (T) Color", sets->visuals.chams_t);
				ColorEdit3Custom("Counter-Terrorist (CT) Color", sets->visuals.chams_ct);
				EndGroupbox();

				BeginGroupbox("Hands & Arm POV Customization");
				const char* hand_chams_modes[] = { "0. Disabled", "1. Flat Color", "2. Metallic Shaded", "3. Wireframe" };
				ImGui::SetNextItemWidth(160);
				ImGui::Combo("Hand Chams Mode", &sets->visuals.hand_chams, hand_chams_modes, IM_ARRAYSIZE(hand_chams_modes));
				if (sets->visuals.hand_chams > 0)
				{
					ColorEdit3Custom("Hand / Arm Color", sets->visuals.hand_color);
				}
				ImGui::SetNextItemWidth(160);
				ImGui::SliderFloat("Viewmodel POV (Arm Length)", &sets->visuals.viewmodel_fov, 60.0f, 150.0f, "%.0f deg");
				EndGroupbox();

				BeginGroupbox("Custom Model Pack (scripts/models)");
				AnimatedSwitch("Apply Model Pack", &sets->visuals.enable_custom_model);
				ModelMgr::scan_packs();
				{
					std::vector<const char*> pack_items;
					pack_items.push_back("Default (game gốc)");
					for (auto& pk : ModelMgr::packs) pack_items.push_back(pk.name.c_str());
					if (sets->visuals.model_pack < 0 || sets->visuals.model_pack >= (int)pack_items.size()) sets->visuals.model_pack = 0;
					ImGui::SetNextItemWidth(220);
					ImGui::Combo("Model Pack", &sets->visuals.model_pack, pack_items.data(), (int)pack_items.size());
					ImGui::TextDisabled("%d pack(s) trong scripts/models - pack gom models/ + materials/ theo path vanilla", (int)ModelMgr::packs.size());
				}
				SyncModelPack();
				EndGroupbox();

				RenderEspLivePreview(ImVec2(col_w, 220), 0);
			}
			ImGui::EndChild();
		}
		else if (esp_subtab == 1) // 2. 3D Attachments & Accessories
		{
			// Column 1: Head & Body Accessories
			ImGui::BeginChild("EspCol1", ImVec2(col_w, 0), false);
			{
				BeginGroupbox("3D Head Accessories");
				const char* head_acc_names[] = {
					"0. Disabled",
					"1. Asian Rice Hat",
					"2. Angelic Holy Halo",
					"3. Gothic Demon Horns",
					"4. Royal Imperial Crown",
					"5. Cute Neko Cat Ears"
				};
				ImGui::SetNextItemWidth(200);
				ImGui::Combo("Head Accessory", &sets->visuals.head_accessory, head_acc_names, IM_ARRAYSIZE(head_acc_names));

				if (sets->visuals.head_accessory > 0)
				{
					ColorEdit3Custom("Accessory Color", sets->visuals.head_accessory_color);
					ImGui::SetNextItemWidth(170);
					ImGui::SliderFloat("Accessory Size / Radius", &sets->visuals.head_accessory_size, 5.0f, 50.0f, "%.1f");
					if (sets->visuals.head_accessory == 1 || sets->visuals.head_accessory == 4)
					{
						ImGui::SetNextItemWidth(170);
						ImGui::SliderFloat("Cone / Crown Height", &sets->visuals.head_accessory_height, 2.0f, 30.0f, "%.1f");
					}
				}
				EndGroupbox();

				BeginGroupbox("3D Wings & Ground Runes");
				AnimatedSwitch("3D Demon Wings", &sets->visuals.energy_wings);
				if (sets->visuals.energy_wings)
				{
					ColorEdit3Custom("Wings Color", sets->visuals.energy_wings_color);
					ImGui::SetNextItemWidth(170);
					ImGui::SliderFloat("Wings Size", &sets->visuals.energy_wings_size, 10.0f, 60.0f, "%.1f");
				}

				AnimatedSwitch("3D Arcane Magic Circle", &sets->visuals.magic_circle);
				if (sets->visuals.magic_circle)
				{
					ColorEdit3Custom("Circle Color", sets->visuals.magic_circle_color);
					ImGui::SetNextItemWidth(170);
					ImGui::SliderFloat("Circle Radius", &sets->visuals.magic_circle_size, 15.0f, 60.0f, "%.1f");
				}
				EndGroupbox();
			}
			ImGui::EndChild();

			ImGui::SameLine();

			// Column 2: Live 3D Model with Accessories
			ImGui::BeginChild("EspCol2", ImVec2(col_w, 0), false);
			{
				RenderEspLivePreview(ImVec2(col_w, 380), 0);
			}
			ImGui::EndChild();
		}
		else if (esp_subtab == 2) // 3. Combat & World FX
		{
			// Column 1: Combat FX
			ImGui::BeginChild("EspCol1", ImVec2(col_w, 0), false);
			{
				BeginGroupbox("3D Combat FX");
				AnimatedSwitch("Weapon Laser Sight (Tia Laser Nong Sung)", &sets->visuals.laser_sight);
				if (sets->visuals.laser_sight)
				{
					ColorEdit3Custom("Laser Sight Color", sets->visuals.laser_sight_color);
					ImGui::SetNextItemWidth(170);
					ImGui::SliderFloat("Laser Length", &sets->visuals.laser_sight_length, 200.0f, 2500.0f, "%.0f u");
				}

				AnimatedSwitch("Bullet Laser Tracers (Tia Dan Laser)", &sets->visuals.bullet_tracers);
				if (sets->visuals.bullet_tracers)
				{
					ColorEdit3Custom("Tracer Color", sets->visuals.bullet_tracers_color);
					ImGui::SetNextItemWidth(170);
					ImGui::SliderFloat("Tracer Duration", &sets->visuals.bullet_tracers_duration, 0.5f, 5.0f, "%.1f s");
				}

				AnimatedSwitch("Bullet Impact Rings (Song Dan Cham Tuong)", &sets->visuals.impact_rings);
				if (sets->visuals.impact_rings) ColorEdit3Custom("Impact Ring Color", sets->visuals.impact_rings_color);

				AnimatedSwitch("Floating Damage Numbers (So Sat Thuong 3D)", &sets->visuals.damage_indicator);
				if (sets->visuals.damage_indicator) ColorEdit3Custom("Damage Color", sets->visuals.damage_indicator_color);

				const char* kill_fx_names[] = { "Off", "3D Lightning Strike (Set Danh)", "Blood Fountain (Phun Mau)", "Ascending Skull (Dau Lau)", "Cyber Implosion (Sap Khong Gian)" };
				ImGui::SetNextItemWidth(170);
				ImGui::Combo("Kill Visual FX", &sets->visuals.kill_effect, kill_fx_names, IM_ARRAYSIZE(kill_fx_names));
				if (sets->visuals.kill_effect > 0) ColorEdit3Custom("Kill FX Color", sets->visuals.kill_effect_color);
				EndGroupbox();
			}
			ImGui::EndChild();

			ImGui::SameLine();

			// Column 2: World & Removals
			ImGui::BeginChild("EspCol2", ImVec2(col_w, 0), false);
			{
				BeginGroupbox("World & Removals");
				AnimatedSwitch("Remove Smoke (No Smoke)", &sets->visuals.remove[0]);
				AnimatedSwitch("Remove Flash (No Flash)", &sets->visuals.remove[1]);
				AnimatedSwitch("Grenades ESP", &sets->visuals.esp_filter[2]);
				AnimatedSwitch("C4 Bomb ESP", &sets->visuals.esp_filter[4]);
				AnimatedSwitch("Nightmode (Dark Map)", &sets->visuals.nightmode);
				ImGui::SetNextItemWidth(170);
				ImGui::SliderFloat("Wall Opacity (ASUS)", &sets->visuals.asus_walls, 20.0f, 100.0f, "%.0f%%");
				EndGroupbox();
			}
			ImGui::EndChild();
		}
		else // 4. Camera & Extra FX
		{
			// Column 1: Advanced ESP
			ImGui::BeginChild("EspCol1", ImVec2(col_w, 0), false);
			{
				BeginGroupbox("Advanced Indicators");
				AnimatedSwitch("OOF Arrows (Offscreen ESP)", &sets->visuals.offscreen_esp);
				if (sets->visuals.offscreen_esp)
				{
					ImGui::SetNextItemWidth(170);
					ImGui::SliderFloat("Arrow Size", &sets->visuals.oof_size, 5.0f, 30.0f, "%.0f px");
					ImGui::SetNextItemWidth(170);
					ImGui::SliderFloat("Screen Radius", &sets->visuals.oof_radius, 40.0f, 300.0f, "%.0f px");
				}
				AnimatedSwitch("Footstep Rings", &sets->visuals.footstep_rings);
				AnimatedSwitch("Footstep Sound ESP", &sets->visuals.sound_esp);
				AnimatedSwitch("Hitmarker FX", &sets->visuals.hitmarker);
				EndGroupbox();
			}
			ImGui::EndChild();

			ImGui::SameLine();

			// Column 2: Camera & Trail FX
			ImGui::BeginChild("EspCol2", ImVec2(col_w, 0), false);
			{
				BeginGroupbox("Camera & Trail FX");
				AnimatedSwitch("Thirdperson (No sv_cheats)", &sets->visuals.thirdperson);
				if (sets->visuals.thirdperson)
				{
					ImGui::SetNextItemWidth(170);
					ImGui::SliderFloat("Camera Distance", &sets->visuals.thirdperson_dist, 30.0f, 300.0f, "%.0f u");
					AnimatedSwitch("Reverse Angle (Look Back)", &sets->visuals.thirdperson_reverse);
				}

				AnimatedSwitch("Rainbow Trail", &sets->visuals.rainbow_trail);
				if (sets->visuals.rainbow_trail)
				{
					ImGui::SetNextItemWidth(170);
					ImGui::SliderFloat("Trail Speed", &sets->visuals.rainbow_trail_speed, 0.2f, 3.0f, "%.1fx");
				}
				EndGroupbox();
			}
			ImGui::EndChild();
		}
	}

	static void RenderMiscExploitsTab(float tab_alpha)
	{
		float col_w = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;

		// Column 1: Movement & Character Exploits
		ImGui::BeginChild("MiscCol1", ImVec2(col_w, 0), false);
		{
			BeginGroupbox("Movement System");
			AnimatedSwitch("Bunnyhop (Auto-Jump)", &sets->misc.autojump);
			AnimatedSwitch("Auto Strafer", &sets->misc.autostrafer);
			AnimatedSwitch("Crouch Bhop (Air Duck)", &sets->misc.crouch_bhop);
			AnimatedSwitch("Auto Pistol", &sets->misc.autopistol);
			AnimatedSwitch("Slowwalk", &sets->misc.slow_walk);
			if (sets->misc.slow_walk)
			{
				ImGui::SetNextItemWidth(170);
				ImGui::SliderFloat("Slowwalk Speed", &sets->misc.slow_walk_speed, 10.0f, 120.0f, "%.0f u/s");
			}
			EndGroupbox();
		}
		ImGui::EndChild();

		ImGui::SameLine();

		// Column 2: Network & Server Bypasses
		ImGui::BeginChild("MiscCol2", ImVec2(col_w, 0), false);
		{
			BeginGroupbox("Network & Latency");
			ImGui::SetNextItemWidth(170);
			ImGui::SliderInt("Fake Ping Latency", &sets->misc.fake_ping, 0, 500, "%d ms");
			EndGroupbox();

			BeginGroupbox("Server Enforcement Bypasses");
			AnimatedSwitch("SV_Pure 1/2 Bypass", &sets->misc.pure_bypass);
			AnimatedSwitch("Anti-SMAC Server Bypass", &sets->misc.antismac);
			EndGroupbox();
		}
		ImGui::EndChild();
	}

	static void RenderSettingsTab(float tab_alpha)
	{
		float col_w = (ImGui::GetContentRegionAvail().x - 10.0f) * 0.5f;

		// Column 1: Structural UI Layout Presets (Gamesense & Neverlose CS2 v4 only)
		ImGui::BeginChild("SettingsCol1", ImVec2(col_w, 0), false);
		{
			BeginGroupbox("Structural UI Architecture");
			const char* layout_names[] = {
				"Gamesense (Skeet)",
				"Neverlose CS2 v4"
			};
			ImGui::SetNextItemWidth(230);
			if (ImGui::Combo("UI Architecture", &current_layout, layout_names, IM_ARRAYSIZE(layout_names)))
			{
				if (current_layout == LAYOUT_GAMESENSE)
					ApplyTheme(THEME_SKEET);
				else
					ApplyTheme(THEME_NEVERLOSE_V4);
			}
			ImGui::Spacing();
			ImGui::TextWrapped("Switch between Gamesense (Skeet) and Neverlose CS2 v4.");
			EndGroupbox();

			BeginGroupbox("Color Theme Presets");
			const char* theme_names[] = {
				"Gamesense (Skeet Emerald)",
				"Neverlose CS2 v4"
			};
			ImGui::SetNextItemWidth(190);
			if (ImGui::Combo("Color Theme", &current_theme, theme_names, IM_ARRAYSIZE(theme_names)))
			{
				ApplyTheme(current_theme);
			}
			EndGroupbox();
		}
		ImGui::EndChild();

		ImGui::SameLine();

		// Column 2: Layout Performance & Profiles
		ImGui::BeginChild("SettingsCol2", ImVec2(col_w, 0), false);
		{
			BeginGroupbox("Menu Toggle Key");
			char key_btn_text[64];
			if (is_binding_key)
			{
				snprintf(key_btn_text, sizeof(key_btn_text), "[ Press any key... ]");
				for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; k++)
				{
					if (ImGui::IsKeyPressed((ImGuiKey)k, false))
					{
						if (k != ImGuiKey_Escape)
						{
							int vk = 0; // 0 = không map được -> bỏ qua, không lưu ImGuiKey (512+) vào VK
							if (k >= ImGuiKey_F1 && k <= ImGuiKey_F12) vk = 0x70 + (k - ImGuiKey_F1);
							else if (k >= ImGuiKey_0 && k <= ImGuiKey_9) vk = 0x30 + (k - ImGuiKey_0);
							else if (k >= ImGuiKey_A && k <= ImGuiKey_Z) vk = 0x41 + (k - ImGuiKey_A);
							else if (k >= ImGuiKey_Keypad0 && k <= ImGuiKey_Keypad9) vk = 0x60 + (k - ImGuiKey_Keypad0);
							else if (k == ImGuiKey_Insert) vk = 0x2D;
							else if (k == ImGuiKey_Delete) vk = 0x2E;
							else if (k == ImGuiKey_Home) vk = 0x24;
							else if (k == ImGuiKey_End) vk = 0x23;
							else if (k == ImGuiKey_PageUp) vk = 0x21;
							else if (k == ImGuiKey_PageDown) vk = 0x22;
							else if (k == ImGuiKey_UpArrow) vk = 0x26;
							else if (k == ImGuiKey_DownArrow) vk = 0x28;
							else if (k == ImGuiKey_LeftArrow) vk = 0x25;
							else if (k == ImGuiKey_RightArrow) vk = 0x27;
							else if (k == ImGuiKey_GraveAccent) vk = 0xC0;
							else if (k == ImGuiKey_Minus) vk = 0xBD;
							else if (k == ImGuiKey_Equal) vk = 0xBB;
							else if (k == ImGuiKey_LeftBracket) vk = 0xDB;
							else if (k == ImGuiKey_RightBracket) vk = 0xDD;
							else if (k == ImGuiKey_Backslash) vk = 0xDC;
							else if (k == ImGuiKey_Semicolon) vk = 0xBA;
							else if (k == ImGuiKey_Apostrophe) vk = 0xDE;
							else if (k == ImGuiKey_Comma) vk = 0xBC;
							else if (k == ImGuiKey_Period) vk = 0xBE;
							else if (k == ImGuiKey_Slash) vk = 0xBF;
							else if (k == ImGuiKey_RightShift) vk = 0xA1;
							else if (k == ImGuiKey_LeftShift) vk = 0xA0;
							else if (k == ImGuiKey_RightCtrl) vk = 0xA3;
							else if (k == ImGuiKey_LeftCtrl) vk = 0xA2;
							else if (k == ImGuiKey_RightAlt) vk = 0xA5;
							else if (k == ImGuiKey_LeftAlt) vk = 0xA4;
							else if (k == ImGuiKey_Tab) vk = 0x09;
							else if (k == ImGuiKey_Space) vk = 0x20;
							else if (k == ImGuiKey_CapsLock) vk = 0x14;
							else if (k == ImGuiKey_Enter) vk = 0x0D;
							else if (k == ImGuiKey_Backspace) vk = 0x08;
							else if (k == ImGuiKey_MouseLeft) vk = 0x01;
							else if (k == ImGuiKey_MouseRight) vk = 0x02;
							else if (k == ImGuiKey_MouseMiddle) vk = 0x04;
							else if (k == ImGuiKey_MouseX1) vk = 0x05;
							else if (k == ImGuiKey_MouseX2) vk = 0x06;
							if (vk > 0 && vk <= 0xFE) sets->menu.menu_key = vk;
						}
						is_binding_key = false;
						break;
					}
				}
			}
			else
			{
				int vk = sets->menu.menu_key;
#ifdef _WIN32
				char win_key_name[64] = { 0 };
				UINT scanCode = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
				if (scanCode != 0 && GetKeyNameTextA(scanCode << 16, win_key_name, sizeof(win_key_name)) > 0)
				{
					snprintf(key_btn_text, sizeof(key_btn_text), "[ %s ]", win_key_name);
				}
				else
#endif
				{
					const char* kname = "INSERT";
					switch (vk)
					{
					case 0x2D: kname = "INSERT"; break;
					case 0x2E: kname = "DELETE"; break;
					case 0x24: kname = "HOME"; break;
					case 0x23: kname = "END"; break;
					case 0x21: kname = "PAGE UP"; break;
					case 0x22: kname = "PAGE DOWN"; break;
					case 0x70: kname = "F1"; break;
					case 0x71: kname = "F2"; break;
					case 0x72: kname = "F3"; break;
					case 0x73: kname = "F4"; break;
					case 0x74: kname = "F5"; break;
					case 0x75: kname = "F6"; break;
					case 0x76: kname = "F7"; break;
					case 0x77: kname = "F8"; break;
					case 0x78: kname = "F9"; break;
					case 0x79: kname = "F10"; break;
					case 0x7A: kname = "F11"; break;
					case 0x7B: kname = "F12"; break;
					case 0xC0: kname = "TILDE (~)"; break;
					case 0xA1: kname = "RIGHT SHIFT"; break;
					case 0xA0: kname = "LEFT SHIFT"; break;
					case 0xA3: kname = "RIGHT CTRL"; break;
					case 0xA2: kname = "LEFT CTRL"; break;
					case 0x09: kname = "TAB"; break;
					default:
						if (vk >= 0x41 && vk <= 0x5A) { static char b[2] = {0,0}; b[0] = (char)vk; kname = b; }
						else if (vk >= 0x30 && vk <= 0x39) { static char b[2] = {0,0}; b[0] = (char)vk; kname = b; }
						break;
					}
					snprintf(key_btn_text, sizeof(key_btn_text), "[ %s ]", kname);
				}
			}

			if (ImGui::Button(key_btn_text, ImVec2(170, 30)))
			{
				is_binding_key = !is_binding_key;
			}
			ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "Click button above & press any key");
			EndGroupbox();

			BeginGroupbox("Animation & Performance");
			ImGui::SetNextItemWidth(170);
			ImGui::SliderFloat("UI Animation Speed", &ui_anim_speed, 0.5f, 3.0f, "%.1fx");
			EndGroupbox();

			BeginGroupbox("Config Profile Management");
			if (ImGui::Button(" Save Config Profile ", ImVec2(150, 32)))
			{
				configs::write("default");
				ImGui::OpenPopup("PopupConfigSavedSettings");
			}
			if (ImGui::BeginPopup("PopupConfigSavedSettings"))
			{
				ImGui::Text("Config profile saved successfully!");
				ImGui::EndPopup();
			}

			ImGui::SameLine();
			if (ImGui::Button(" Load Config Profile ", ImVec2(150, 32)))
			{
				configs::parse("default");
			}
			EndGroupbox();
		}
		ImGui::EndChild();
	}

	// Helper to render active tab content
	static void RenderCurrentTabContent(int tab_id, float alpha = 1.0f)
	{
		switch (tab_id)
		{
		case 0: RenderRagebotTab(alpha); break;
		case 1: RenderAntiAimTab(alpha); break;
		case 2: RenderLegitbotTab(alpha); break;
		case 3: RenderPlayersEspTab(alpha); break;
		case 4: RenderMiscExploitsTab(alpha); break;
		case 5: default: RenderSettingsTab(alpha); break;
		}
	}

	// =========================================================================
	// 4 STRUCTURAL LAYOUT RENDERERS (EXACT TO SCREENSHOTS 1, 2, 3, 4, 5)
	// =========================================================================

	// LAYOUT 1: GAMESENSE / SKEET CLASSIC (SCREENSHOT 3)
	static void RenderSkeetLayout()
	{
		ImGui::SetNextWindowPos(ImVec2(100, 70), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(860, 640), ImGuiCond_FirstUseEver);
		ImGui::Begin("OBSIDIAN CS:S - Gamesense Skeet", &show_menu, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);

		ImDrawList* draw = ImGui::GetWindowDrawList();
		ImVec2 pos = ImGui::GetCursorScreenPos();
		float win_w = ImGui::GetWindowWidth();

		// Top Rainbow Accent Line (Red -> Yellow -> Green -> Cyan -> Blue -> Purple)
		draw->AddRectFilledMultiColor(pos, ImVec2(pos.x + win_w * 0.5f, pos.y + 3.0f),
			IM_COL32(255, 50, 50, 255), IM_COL32(255, 220, 0, 255),
			IM_COL32(160, 220, 20, 255), IM_COL32(0, 210, 255, 255));
		draw->AddRectFilledMultiColor(ImVec2(pos.x + win_w * 0.5f, pos.y), ImVec2(pos.x + win_w, pos.y + 3.0f),
			IM_COL32(0, 210, 255, 255), IM_COL32(140, 60, 255, 255),
			IM_COL32(255, 50, 150, 255), IM_COL32(255, 50, 50, 255));

		// Left Vertical Icon Strip Column (SenseUI / Gamesense Standard)
		ImGui::SetCursorPos(ImVec2(8, 12));
		ImGui::BeginChild("SkeetIconSidebar", ImVec2(58, 0), true);
		struct IconTabMap { const char* icon_char; const char* fallback; int tab_id; };
		const IconTabMap skeet_icons[] = {
			{ "C##tab_0", "(R)##tab_0", 0 }, // Ragebot (Gun icon in AstriumTabs)
			{ "I##tab_1", "(A)##tab_1", 1 }, // Anti-Aim / Spinbot (Spinner icon)
			{ "D##tab_2", "(L)##tab_2", 2 }, // Legitbot (Target crosshair)
			{ "E##tab_3", "(V)##tab_3", 3 }, // Visuals (Eye icon)
			{ "G##tab_4", "(M)##tab_4", 4 }, // Misc (Module/Toolbox icon)
			{ "F##tab_5", "(S)##tab_5", 5 }  // Settings (Official Gear icon in AstriumTabs)
		};

		for (int i = 0; i < IM_ARRAYSIZE(skeet_icons); i++)
		{
			ImGui::PushID(i);
			bool is_sel = (current_tab == skeet_icons[i].tab_id);
			if (is_sel)
			{
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(ui_accent_color.x * 0.25f, ui_accent_color.y * 0.25f, ui_accent_color.z * 0.25f, 0.90f));
				ImGui::PushStyleColor(ImGuiCol_Text, ui_accent_color);
			}
			else
			{
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.08f, 0.08f, 0.70f));
				ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.45f, 0.45f, 0.45f, 1.0f));
			}

			if (font_skeet_icons) ImGui::PushFont(font_skeet_icons);
			const char* label = font_skeet_icons ? skeet_icons[i].icon_char : skeet_icons[i].fallback;
			if (ImGui::Button(label, ImVec2(42, 38)))
			{
				current_tab = skeet_icons[i].tab_id;
			}
			if (font_skeet_icons) ImGui::PopFont();

			ImGui::PopStyleColor(2);
			ImGui::Spacing();
			ImGui::PopID();
		}
		ImGui::EndChild();

		ImGui::SameLine();

		// Main Content Area
		ImGui::BeginChild("SkeetMainBody", ImVec2(0, 0), true);
		RenderCurrentTabContent(current_tab, 1.0f);
		ImGui::EndChild();

		ImGui::End();
	}

	// =========================================================================
	// LAYOUT 7: NEVERLOSE CS2 v4 (PORTED FROM Fdiue/neverlose-last SPEC)
	// =========================================================================
	struct NLPalette
	{
		ImU32 shell, sidebar, sidebar_line, toolbar, toolbar_line;
		ImU32 card, card_border, divider, ctl, ctl_hover, ctl_border, selected;
		ImU32 text, text_row, text_ctl, text_dim, text_faint;
		ImU32 accent, accent_bright, badge_bg, badge_fg;
		ImU32 toggle_off, thumb_off, rail_off, popup_bg, popup_border;
		ImVec4 shell_v, card_v, ctl_v, border_v, text_v, dim_v, accent_v;
		const char* mode_name;
		bool is_light;
	};

	static ImU32 NLLerpCol(ImU32 a, ImU32 b, float t)
	{
		t = std::max(0.0f, std::min(1.0f, t));
		int ar = (a >> IM_COL32_R_SHIFT) & 0xFF, ag = (a >> IM_COL32_G_SHIFT) & 0xFF, ab = (a >> IM_COL32_B_SHIFT) & 0xFF, aa = (a >> IM_COL32_A_SHIFT) & 0xFF;
		int br = (b >> IM_COL32_R_SHIFT) & 0xFF, bg = (b >> IM_COL32_G_SHIFT) & 0xFF, bb = (b >> IM_COL32_B_SHIFT) & 0xFF, ba = (b >> IM_COL32_A_SHIFT) & 0xFF;
		return IM_COL32((int)(ar + (br - ar) * t), (int)(ag + (bg - ag) * t), (int)(ab + (bb - ab) * t), (int)(aa + (ba - aa) * t));
	}

	static float NLMotion(ImGuiID id, float target, float speed = 17.0f)
	{
		static std::unordered_map<ImGuiID, float> store;
		auto it = store.find(id);
		if (it == store.end())
		{
			store[id] = target;
			return target;
		}
		float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);
		float k = 1.0f - std::exp(-speed * dt);
		it->second += (target - it->second) * k;
		if (std::fabs(it->second - target) < 0.001f) it->second = target;
		return it->second;
	}

	int nl_custom_accent = (int)IM_COL32(75, 126, 255, 255);

	static NLPalette GetNLPalette(int mode)
	{
		NLPalette p = {};
		const ImU32 accent_u = (ImU32)nl_custom_accent;
		const int ar = (int)((accent_u >> IM_COL32_R_SHIFT) & 0xFF);
		const int ag = (int)((accent_u >> IM_COL32_G_SHIFT) & 0xFF);
		const int ab = (int)((accent_u >> IM_COL32_B_SHIFT) & 0xFF);
		p.accent        = accent_u;
		p.accent_bright = IM_COL32(std::min(255, ar + 26), std::min(255, ag + 38), std::min(255, ab + 12), 255);
		p.accent_v      = ImVec4(ar / 255.0f, ag / 255.0f, ab / 255.0f, 1.0f);

		if (mode == 3) // Light (crisp daylight frosted alabaster)
		{
			p.mode_name    = "Light";
			p.is_light     = true;
			p.shell        = IM_COL32(241, 243, 248, 248);
			p.sidebar      = IM_COL32(232, 236, 244, 252);
			p.sidebar_line = IM_COL32(212, 217, 228, 255);
			p.toolbar      = IM_COL32(247, 248, 252, 248);
			p.toolbar_line = IM_COL32(217, 222, 234, 255);
			p.card         = IM_COL32(255, 255, 255, 246);
			p.card_border  = IM_COL32(220, 225, 236, 255);
			p.divider      = IM_COL32(230, 234, 242, 255);
			p.ctl          = IM_COL32(238, 241, 247, 255);
			p.ctl_hover    = IM_COL32(226, 232, 243, 255);
			p.ctl_border   = IM_COL32(207, 214, 228, 255);
			p.selected     = IM_COL32(223, 229, 241, 255);
			p.text         = IM_COL32(17, 19, 26, 255);
			p.text_row     = IM_COL32(31, 36, 48, 255);
			p.text_ctl     = IM_COL32(63, 70, 87, 255);
			p.text_dim     = IM_COL32(98, 106, 124, 255);
			p.text_faint   = IM_COL32(124, 132, 150, 255);
			p.badge_bg     = IM_COL32(220, 233, 255, 255);
			p.badge_fg     = IM_COL32(43, 98, 232, 255);
			p.toggle_off   = IM_COL32(207, 214, 228, 255);
			p.thumb_off    = IM_COL32(255, 255, 255, 255);
			p.rail_off     = IM_COL32(211, 217, 230, 255);
			p.popup_bg     = IM_COL32(250, 252, 255, 214);
			p.popup_border = IM_COL32(198, 207, 224, 235);
			p.shell_v      = ImVec4(0.945f, 0.953f, 0.973f, 0.97f);
			p.card_v       = ImVec4(1.000f, 1.000f, 1.000f, 0.96f);
			p.ctl_v        = ImVec4(0.933f, 0.945f, 0.969f, 1.00f);
			p.border_v     = ImVec4(0.863f, 0.882f, 0.925f, 1.00f);
			p.text_v       = ImVec4(0.067f, 0.075f, 0.102f, 1.00f);
			p.dim_v        = ImVec4(0.384f, 0.416f, 0.486f, 1.00f);
		}
		else if (mode == 2) // Violet (Obsidian-Amethyst Dark)
		{
			p.mode_name    = "Violet";
			p.is_light     = false;
			p.shell        = IM_COL32(14, 11, 22, 208);
			p.sidebar      = IM_COL32(20, 16, 32, 222);
			p.sidebar_line = IM_COL32(44, 36, 64, 255);
			p.toolbar      = IM_COL32(12, 9, 20, 216);
			p.toolbar_line = IM_COL32(38, 30, 56, 255);
			p.card         = IM_COL32(23, 19, 36, 234);
			p.card_border  = IM_COL32(44, 36, 64, 255);
			p.divider      = IM_COL32(36, 29, 52, 255);
			p.ctl          = IM_COL32(31, 25, 46, 255);
			p.ctl_hover    = IM_COL32(42, 34, 62, 255);
			p.ctl_border   = IM_COL32(50, 41, 74, 255);
			p.selected     = IM_COL32(48, 37, 72, 255);
			p.text         = IM_COL32(234, 230, 244, 255);
			p.text_row     = IM_COL32(214, 209, 228, 255);
			p.text_ctl     = IM_COL32(176, 170, 194, 255);
			p.text_dim     = IM_COL32(148, 141, 168, 255);
			p.text_faint   = IM_COL32(102, 96, 124, 255);
			p.badge_bg     = IM_COL32(34, 22, 60, 255);
			p.badge_fg     = IM_COL32(186, 142, 255, 255);
			p.toggle_off   = IM_COL32(40, 33, 58, 255);
			p.thumb_off    = IM_COL32(144, 136, 166, 255);
			p.rail_off     = IM_COL32(42, 35, 60, 255);
			p.popup_bg     = IM_COL32(22, 17, 36, 196);
			p.popup_border = IM_COL32(82, 64, 118, 214);
			p.shell_v      = ImVec4(0.055f, 0.043f, 0.086f, 0.92f);
			p.card_v       = ImVec4(0.090f, 0.075f, 0.141f, 0.92f);
			p.ctl_v        = ImVec4(0.122f, 0.098f, 0.180f, 1.00f);
			p.border_v     = ImVec4(0.173f, 0.141f, 0.251f, 1.00f);
			p.text_v       = ImVec4(0.918f, 0.902f, 0.957f, 1.00f);
			p.dim_v        = ImVec4(0.580f, 0.553f, 0.659f, 1.00f);
		}
		else // Fdiue/neverlose-last Exact Dark Charcoal-Slate (0 = Dark, 1 = Subtle Blue Tint)
		{
			const bool b = (mode == 1);
			p.mode_name    = b ? "Blue" : "Dark";
			p.is_light     = false;
			p.shell        = b ? IM_COL32(10, 15, 26, 204) : IM_COL32(13, 15, 22, 204);
			p.sidebar      = b ? IM_COL32(12, 19, 34, 218) : IM_COL32(18, 21, 30, 216);
			p.sidebar_line = b ? IM_COL32(28, 39, 58, 255) : IM_COL32(30, 33, 43, 255);
			p.toolbar      = b ? IM_COL32(9, 13, 24, 214)  : IM_COL32(11, 13, 20, 212);
			p.toolbar_line = b ? IM_COL32(24, 34, 52, 255) : IM_COL32(27, 30, 39, 255);
			p.card         = b ? IM_COL32(14, 20, 33, 232) : IM_COL32(17, 19, 27, 230);
			p.card_border  = b ? IM_COL32(30, 42, 62, 255) : IM_COL32(31, 34, 44, 255);
			p.divider      = b ? IM_COL32(25, 36, 54, 255) : IM_COL32(28, 31, 40, 255);
			p.ctl          = b ? IM_COL32(20, 29, 46, 255) : IM_COL32(25, 28, 38, 255);
			p.ctl_hover    = b ? IM_COL32(28, 40, 62, 255) : IM_COL32(31, 38, 54, 255);
			p.ctl_border   = b ? IM_COL32(34, 48, 72, 255) : IM_COL32(32, 35, 46, 255);
			p.selected     = b ? IM_COL32(28, 43, 68, 255) : IM_COL32(39, 43, 54, 255);
			p.text         = IM_COL32(226, 228, 235, 255);
			p.text_row     = IM_COL32(207, 209, 218, 255);
			p.text_ctl     = IM_COL32(170, 173, 184, 255);
			p.text_dim     = IM_COL32(145, 149, 159, 255);
			p.text_faint   = IM_COL32(94, 99, 112, 255);
			p.badge_bg     = IM_COL32(8, 27, 48, 255);
			p.badge_fg     = IM_COL32(94, 185, 255, 255);
			p.toggle_off   = IM_COL32(29, 33, 43, 255);
			p.thumb_off    = IM_COL32(133, 144, 156, 255);
			p.rail_off     = IM_COL32(34, 38, 48, 255);
			p.popup_bg     = b ? IM_COL32(14, 22, 38, 188) : IM_COL32(18, 21, 31, 186);
			p.popup_border = b ? IM_COL32(58, 76, 108, 210) : IM_COL32(58, 63, 80, 210);
			p.shell_v      = b ? ImVec4(0.039f, 0.059f, 0.102f, 0.92f) : ImVec4(0.051f, 0.059f, 0.086f, 0.91f);
			p.card_v       = b ? ImVec4(0.055f, 0.078f, 0.129f, 0.91f) : ImVec4(0.067f, 0.075f, 0.106f, 0.90f);
			p.ctl_v        = b ? ImVec4(0.078f, 0.114f, 0.180f, 1.00f) : ImVec4(0.098f, 0.110f, 0.149f, 1.00f);
			p.border_v     = ImVec4(0.122f, 0.133f, 0.173f, 1.00f);
			p.text_v       = ImVec4(0.886f, 0.894f, 0.922f, 1.00f);
			p.dim_v        = ImVec4(0.569f, 0.584f, 0.624f, 1.00f);
		}
		return p;
	}

	// 3D Isometric Faceted Obsidian Emblem (Neverlose-inspired geometric crystal prism)
	static void NLDrawObsidianLogo3D(ImDrawList* dl, ImVec2 c, float r, const NLPalette& p)
	{
		const int ar = (p.accent >> IM_COL32_R_SHIFT) & 0xFF;
		const int ag = (p.accent >> IM_COL32_G_SHIFT) & 0xFF;
		const int ab = (p.accent >> IM_COL32_B_SHIFT) & 0xFF;
		auto scale_rgb = [&](float m, float lift, int a) -> ImU32 {
			int rr = ImClamp((int)(ar * m + 255.0f * lift), 0, 255);
			int gg = ImClamp((int)(ag * m + 255.0f * lift), 0, 255);
			int bb = ImClamp((int)(ab * m + 255.0f * lift), 0, 255);
			return IM_COL32(rr, gg, bb, a);
		};

		// Ambient glowing aura behind emblem
		dl->AddCircleFilled(c, r * 1.18f, scale_rgb(1.0f, 0.05f, p.is_light ? 26 : 38), 24);
		dl->AddCircleFilled(c, r * 0.92f, scale_rgb(1.0f, 0.10f, p.is_light ? 34 : 52), 20);

		// Outer isometric hexagon vertices (pointy top/bottom)
		ImVec2 h[6];
		for (int i = 0; i < 6; i++)
		{
			float a = -1.5707963f + (float)i * 1.0471976f;
			h[i] = ImVec2(c.x + std::cos(a) * r, c.y + std::sin(a) * r);
		}
		// Inner beveled hexagon (slightly raised upward-left for 3D depth)
		ImVec2 ih[6];
		for (int i = 0; i < 6; i++)
		{
			float a = -1.5707963f + (float)i * 1.0471976f;
			ih[i] = ImVec2(c.x + std::cos(a) * r * 0.62f - 0.5f, c.y + std::sin(a) * r * 0.62f - 0.6f);
		}

		// 6 beveled 3D outer facets (distinct directional studio lighting)
		ImU32 fcol[6] = {
			scale_rgb(1.05f, 0.34f, 255), // 0: top-right bright bevel
			scale_rgb(0.68f, 0.06f, 255), // 1: right mid-shadow
			scale_rgb(0.36f, 0.00f, 255), // 2: bottom-right deep shadow
			scale_rgb(0.46f, 0.02f, 255), // 3: bottom-left shadow
			scale_rgb(0.86f, 0.12f, 255), // 4: left mid-tone
			scale_rgb(1.10f, 0.44f, 255), // 5: top-left key highlight
		};
		for (int i = 0; i < 6; i++)
		{
			int ni = (i + 1) % 6;
			ImVec2 quad[4] = { h[i], h[ni], ih[ni], ih[i] };
			dl->AddConvexPolyFilled(quad, 4, fcol[i]);
		}

		// Recessed dark obsidian crystal core
		ImU32 core_top = p.is_light ? IM_COL32(28, 34, 52, 255) : IM_COL32(16, 20, 32, 255);
		ImU32 core_bot = p.is_light ? IM_COL32(14, 18, 30, 255) : IM_COL32(7, 9, 16, 255);
		dl->AddConvexPolyFilled(ih, 6, core_top);
		ImVec2 bot_tri[4] = { ih[1], ih[2], ih[3], ih[4] };
		dl->AddConvexPolyFilled(bot_tri, 4, core_bot);

		// Iconic faceted 3D slash & inner crystal diamond inside core
		ImVec2 dm[4] = {
			ImVec2(c.x - 0.5f, c.y - r * 0.44f),
			ImVec2(c.x + r * 0.34f, c.y - 0.6f),
			ImVec2(c.x - 0.5f, c.y + r * 0.38f),
			ImVec2(c.x - r * 0.36f, c.y - 0.6f)
		};
		ImVec2 dl_half[3] = { dm[0], c, dm[3] };
		ImVec2 dr_half[3] = { dm[0], dm[1], c };
		ImVec2 bl_half[3] = { dm[3], c, dm[2] };
		ImVec2 br_half[3] = { c, dm[1], dm[2] };
		dl->AddConvexPolyFilled(dl_half, 3, IM_COL32(246, 250, 255, 255));
		dl->AddConvexPolyFilled(dr_half, 3, scale_rgb(1.0f, 0.38f, 255));
		dl->AddConvexPolyFilled(bl_half, 3, scale_rgb(0.95f, 0.16f, 255));
		dl->AddConvexPolyFilled(br_half, 3, scale_rgb(0.45f, 0.00f, 255));

		// Crisp white specular ridge along top bevels
		dl->AddLine(h[5], h[0], IM_COL32(255, 255, 255, 195), 1.15f);
		dl->AddLine(h[0], h[1], IM_COL32(255, 255, 255, 130), 1.0f);
		dl->AddLine(h[5], ih[5], IM_COL32(255, 255, 255, 110), 0.9f);
		dl->AddPolyline(h, 6, scale_rgb(1.0f, 0.25f, 160), ImDrawFlags_Closed, 0.9f);
	}

	// Crisp vector icons drawn directly via ImDrawList
	static void NLDrawIcon(ImDrawList* d, int kind, ImVec2 c, ImU32 col)
	{
		switch (kind)
		{
		case 0: // Crosshair (Rage)
			d->AddCircle(c, 5.2f, col, 16, 1.3f);
			d->AddLine(ImVec2(c.x, c.y - 7.0f), ImVec2(c.x, c.y - 3.6f), col, 1.3f);
			d->AddLine(ImVec2(c.x, c.y + 3.6f), ImVec2(c.x, c.y + 7.0f), col, 1.3f);
			d->AddLine(ImVec2(c.x - 7.0f, c.y), ImVec2(c.x - 3.6f, c.y), col, 1.3f);
			d->AddLine(ImVec2(c.x + 3.6f, c.y), ImVec2(c.x + 7.0f, c.y), col, 1.3f);
			break;
		case 1: // Mouse (Legit)
			d->AddRect(ImVec2(c.x - 4.2f, c.y - 6.0f), ImVec2(c.x + 4.2f, c.y + 6.0f), col, 4.0f, 0, 1.3f);
			d->AddLine(ImVec2(c.x, c.y - 3.6f), ImVec2(c.x, c.y - 1.0f), col, 1.3f);
			break;
		case 2: // Visuals (Frame)
			d->AddRect(ImVec2(c.x - 5.8f, c.y - 4.8f), ImVec2(c.x + 5.8f, c.y + 4.8f), col, 1.8f, 0, 1.3f);
			d->AddCircleFilled(ImVec2(c.x - 2.3f, c.y - 1.6f), 1.2f, col);
			d->AddLine(ImVec2(c.x - 4.5f, c.y + 3.2f), ImVec2(c.x + 0.5f, c.y - 0.8f), col, 1.2f);
			d->AddLine(ImVec2(c.x + 0.5f, c.y - 0.8f), ImVec2(c.x + 4.5f, c.y + 3.2f), col, 1.2f);
			break;
		case 3: // Players (User)
			d->AddCircle(ImVec2(c.x, c.y - 2.4f), 2.8f, col, 12, 1.3f);
			d->AddLine(ImVec2(c.x - 4.8f, c.y + 5.2f), ImVec2(c.x - 3.0f, c.y + 2.4f), col, 1.3f);
			d->AddLine(ImVec2(c.x - 3.0f, c.y + 2.4f), ImVec2(c.x + 3.0f, c.y + 2.4f), col, 1.3f);
			d->AddLine(ImVec2(c.x + 3.0f, c.y + 2.4f), ImVec2(c.x + 4.8f, c.y + 5.2f), col, 1.3f);
			break;
		case 4: // World (Globe)
			d->AddCircle(c, 5.4f, col, 16, 1.3f);
			d->AddLine(ImVec2(c.x - 5.2f, c.y), ImVec2(c.x + 5.2f, c.y), col, 1.1f);
			d->AddEllipse(c, ImVec2(2.6f, 5.3f), col, 0.0f, 16, 1.1f);
			break;
		case 5: // Models (Layers)
			d->AddQuad(ImVec2(c.x, c.y - 5.5f), ImVec2(c.x + 5.5f, c.y - 2.2f), ImVec2(c.x, c.y + 1.0f), ImVec2(c.x - 5.5f, c.y - 2.2f), col, 1.2f);
			d->AddLine(ImVec2(c.x - 5.2f, c.y + 1.4f), ImVec2(c.x, c.y + 4.5f), col, 1.2f);
			d->AddLine(ImVec2(c.x, c.y + 4.5f), ImVec2(c.x + 5.2f, c.y + 1.4f), col, 1.2f);
			break;
		case 6: // Sliders (Misc)
			d->AddLine(ImVec2(c.x - 5.5f, c.y - 3.5f), ImVec2(c.x + 5.5f, c.y - 3.5f), col, 1.3f);
			d->AddLine(ImVec2(c.x - 5.5f, c.y), ImVec2(c.x + 5.5f, c.y), col, 1.3f);
			d->AddLine(ImVec2(c.x - 5.5f, c.y + 3.5f), ImVec2(c.x + 5.5f, c.y + 3.5f), col, 1.3f);
			d->AddCircleFilled(ImVec2(c.x - 2.2f, c.y - 3.5f), 1.8f, col);
			d->AddCircleFilled(ImVec2(c.x + 2.4f, c.y), 1.8f, col);
			d->AddCircleFilled(ImVec2(c.x - 0.8f, c.y + 3.5f), 1.8f, col);
			break;
		default: break;
		}
	}

	static void NLDrawChevron(ImDrawList* d, ImVec2 p, ImU32 col, bool down = false)
	{
		if (down)
		{
			d->AddLine(ImVec2(p.x - 3.5f, p.y - 1.5f), ImVec2(p.x, p.y + 2.0f), col, 1.3f);
			d->AddLine(ImVec2(p.x, p.y + 2.0f), ImVec2(p.x + 3.5f, p.y - 1.5f), col, 1.3f);
		}
		else
		{
			d->AddLine(ImVec2(p.x - 1.5f, p.y - 3.2f), ImVec2(p.x + 1.8f, p.y), col, 1.3f);
			d->AddLine(ImVec2(p.x + 1.8f, p.y), ImVec2(p.x - 1.5f, p.y + 3.2f), col, 1.3f);
		}
	}

	// Crisp vector gear icon (Neverlose v4 style)
	static void NLDrawGearIcon(ImDrawList* d, ImVec2 c, ImU32 col)
	{
		const int teeth = 8;
		const float r_in = 3.25f;
		const float r_out = 5.15f;
		for (int i = 0; i < teeth; i++)
		{
			float a = (float)i * (6.2831853f / (float)teeth);
			float cs = std::cos(a), sn = std::sin(a);
			d->AddLine(ImVec2(c.x + cs * r_in, c.y + sn * r_in), ImVec2(c.x + cs * r_out, c.y + sn * r_out), col, 1.8f);
		}
		d->AddCircle(c, 3.05f, col, 16, 1.55f);
	}

	// Neverlose v4 per-feature keybind registry (syncs directly with sets->... bind_t when provided)
	struct NLBindEntry
	{
		std::string id;
		std::string label;
		bind_t* ext = nullptr;
		bind_t local = { true, 0 };
		int mode = 0; // 0: Hold, 1: Toggle, 2: Always
		bool show_in_list = true;
		bool initialized = false;
	};

	static std::unordered_map<std::string, NLBindEntry> nl_bind_map;
	static std::vector<std::string> nl_bind_order;
	static std::string nl_listening_bind_id;
	static int nl_listening_start_frame = -1;
	static bool nl_show_binds_hud = false;

	static NLBindEntry& NLGetBind(const char* id, const char* label = nullptr, bind_t* ext = nullptr)
	{
		auto it = nl_bind_map.find(id);
		if (it == nl_bind_map.end())
		{
			NLBindEntry e;
			e.id = id;
			e.label = label ? label : id;
			e.ext = ext;
			if (ext) e.mode = ext->hold ? 0 : 1;
			e.initialized = true;
			nl_bind_order.push_back(e.id);
			it = nl_bind_map.emplace(e.id, std::move(e)).first;
		}
		else
		{
			if (label && it->second.label.empty()) it->second.label = label;
			if (ext && !it->second.ext)
			{
				it->second.ext = ext;
				it->second.mode = ext->hold ? 0 : 1;
			}
		}
		return it->second;
	}

	static int NLBindKey(const NLBindEntry& e)
	{
		return e.ext ? e.ext->key : e.local.key;
	}

	static void NLSetBindKey(NLBindEntry& e, int vk)
	{
		if (e.ext) e.ext->key = vk;
		else e.local.key = vk;
	}

	static void NLSetBindMode(NLBindEntry& e, int mode)
	{
		e.mode = mode;
		if (e.ext) e.ext->hold = (mode == 0);
		else e.local.hold = (mode == 0);
	}

	static const char* NLKeyName(int vk)
	{
		if (vk <= 0) return "NONE";
		switch (vk)
		{
		case 0x01: return "M1";
		case 0x02: return "M2";
		case 0x04: return "M3";
		case 0x05: return "M4";
		case 0x06: return "M5";
		case 0x08: return "BKSP";
		case 0x09: return "TAB";
		case 0x0D: return "ENT";
		case 0x14: return "CAPS";
		case 0x20: return "SPC";
		case 0x21: return "PGUP";
		case 0x22: return "PGDN";
		case 0x23: return "END";
		case 0x24: return "HOME";
		case 0x25: return "LEFT";
		case 0x26: return "UP";
		case 0x27: return "RGHT";
		case 0x28: return "DOWN";
		case 0x2D: return "INS";
		case 0x2E: return "DEL";
		case 0xA0: return "LSHF";
		case 0xA1: return "RSHF";
		case 0xA2: return "LCTL";
		case 0xA3: return "RCTL";
		case 0xA4: return "LALT";
		case 0xA5: return "RALT";
		case 0xBA: return ";";
		case 0xBB: return "=";
		case 0xBC: return ",";
		case 0xBD: return "-";
		case 0xBE: return ".";
		case 0xBF: return "/";
		case 0xC0: return "~";
		case 0xDB: return "[";
		case 0xDC: return "\\";
		case 0xDD: return "]";
		case 0xDE: return "'";
		default: break;
		}
		if (vk >= 0x70 && vk <= 0x7B)
		{
			static char fb[4];
			snprintf(fb, sizeof(fb), "F%d", vk - 0x70 + 1);
			return fb;
		}
		if (vk >= 0x60 && vk <= 0x69)
		{
			static char nb[5];
			snprintf(nb, sizeof(nb), "NUM%d", vk - 0x60);
			return nb;
		}
		if ((vk >= 0x41 && vk <= 0x5A) || (vk >= 0x30 && vk <= 0x39))
		{
			static char cb[2] = { 0, 0 };
			cb[0] = (char)vk;
			return cb;
		}
		static char hb[6];
		snprintf(hb, sizeof(hb), "0x%02X", vk);
		return hb;
	}

	// Returns: 0 = nothing, -1 = cancel (ESC), -2 = clear (BKSP/DEL), 1..0xFE = captured VK
	static int NLCapturePressedVK()
	{
		for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; k++)
		{
			if (!ImGui::IsKeyPressed((ImGuiKey)k, false))
				continue;
			if (k == ImGuiKey_Escape) return -1;
			if (k == ImGuiKey_Backspace || k == ImGuiKey_Delete) return -2;
			if (k >= ImGuiKey_F1 && k <= ImGuiKey_F12) return 0x70 + (k - ImGuiKey_F1);
			if (k >= ImGuiKey_0 && k <= ImGuiKey_9) return 0x30 + (k - ImGuiKey_0);
			if (k >= ImGuiKey_A && k <= ImGuiKey_Z) return 0x41 + (k - ImGuiKey_A);
			if (k >= ImGuiKey_Keypad0 && k <= ImGuiKey_Keypad9) return 0x60 + (k - ImGuiKey_Keypad0);
			if (k == ImGuiKey_Insert) return 0x2D;
			if (k == ImGuiKey_Home) return 0x24;
			if (k == ImGuiKey_End) return 0x23;
			if (k == ImGuiKey_PageUp) return 0x21;
			if (k == ImGuiKey_PageDown) return 0x22;
			if (k == ImGuiKey_UpArrow) return 0x26;
			if (k == ImGuiKey_DownArrow) return 0x28;
			if (k == ImGuiKey_LeftArrow) return 0x25;
			if (k == ImGuiKey_RightArrow) return 0x27;
			if (k == ImGuiKey_GraveAccent) return 0xC0;
			if (k == ImGuiKey_Minus) return 0xBD;
			if (k == ImGuiKey_Equal) return 0xBB;
			if (k == ImGuiKey_LeftBracket) return 0xDB;
			if (k == ImGuiKey_RightBracket) return 0xDD;
			if (k == ImGuiKey_Backslash) return 0xDC;
			if (k == ImGuiKey_Semicolon) return 0xBA;
			if (k == ImGuiKey_Apostrophe) return 0xDE;
			if (k == ImGuiKey_Comma) return 0xBC;
			if (k == ImGuiKey_Period) return 0xBE;
			if (k == ImGuiKey_Slash) return 0xBF;
			if (k == ImGuiKey_RightShift) return 0xA1;
			if (k == ImGuiKey_LeftShift) return 0xA0;
			if (k == ImGuiKey_RightCtrl) return 0xA3;
			if (k == ImGuiKey_LeftCtrl) return 0xA2;
			if (k == ImGuiKey_RightAlt) return 0xA5;
			if (k == ImGuiKey_LeftAlt) return 0xA4;
			if (k == ImGuiKey_Tab) return 0x09;
			if (k == ImGuiKey_Space) return 0x20;
			if (k == ImGuiKey_CapsLock) return 0x14;
			if (k == ImGuiKey_Enter) return 0x0D;
			if (k == ImGuiKey_MouseRight) return 0x02;
			if (k == ImGuiKey_MouseMiddle) return 0x04;
			if (k == ImGuiKey_MouseX1) return 0x05;
			if (k == ImGuiKey_MouseX2) return 0x06;
		}
		return 0;
	}

	static bool NLColorDot(const char* id, color& col, const NLPalette& p)
	{
		float c[3] = { col.r / 255.0f, col.g / 255.0f, col.b / 255.0f };
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
		ImGui::PushStyleColor(ImGuiCol_Border, p.border_v);
		bool changed = ImGui::ColorEdit3(id, c, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_NoTooltip);
		ImGui::PopStyleColor();
		ImGui::PopStyleVar();
		if (changed)
		{
			col.r = std::max(0, std::min(255, (int)(c[0] * 255.0f)));
			col.g = std::max(0, std::min(255, (int)(c[1] * 255.0f)));
			col.b = std::max(0, std::min(255, (int)(c[2] * 255.0f)));
		}
		return changed;
	}

	// Neverlose-last Card: uppercase eyebrow label OUTSIDE above, 13px radius, 1px border, 37px rows
	struct NLCardCtx { ImVec2 origin; float width; int row; NLPalette p; };
	static NLCardCtx nl_card_ctx = {};

	static void NLBeginCard(const char* id, const char* eyebrow, const NLPalette& p, float width, int row_count)
	{
		const float card_h = row_count * 37.0f + 2.0f;
		ImGuiWindow* win = ImGui::GetCurrentWindow();
		ImDrawList* parent_dl = win->DrawList;
		ImVec2 pos = ImGui::GetCursorScreenPos();

		// Uppercase eyebrow above card
		parent_dl->AddText(ImVec2(pos.x + 12.0f, pos.y + 1.0f), p.text_faint, eyebrow);

		ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + 18.0f));
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
		ImGui::BeginChild(id, ImVec2(width, card_h), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

		ImDrawList* dl = ImGui::GetWindowDrawList();
		ImVec2 cp = ImGui::GetWindowPos();
		dl->AddRectFilled(cp, ImVec2(cp.x + width, cp.y + card_h), p.card, 13.0f);
		dl->AddRect(cp, ImVec2(cp.x + width, cp.y + card_h), p.card_border, 13.0f, 0, 1.0f);

		nl_card_ctx = { cp, width, 0, p };
	}

	static void NLEndCard()
	{
		ImGui::EndChild();
		ImGui::PopStyleVar(1);
		ImGui::PopStyleColor(1);
	}

	static ImVec2 NLNextRow(const char* label)
	{
		const float y = nl_card_ctx.origin.y + 1.0f + nl_card_ctx.row * 37.0f;
		ImDrawList* dl = ImGui::GetWindowDrawList();
		if (nl_card_ctx.row > 0)
			dl->AddLine(ImVec2(nl_card_ctx.origin.x + 12.0f, y), ImVec2(nl_card_ctx.origin.x + nl_card_ctx.width - 12.0f, y), nl_card_ctx.p.divider, 1.0f);

		ImVec2 tsz = ImGui::CalcTextSize(label);
		dl->AddText(ImVec2(nl_card_ctx.origin.x + 13.0f, y + (37.0f - tsz.y) * 0.5f), nl_card_ctx.p.text_row, label);
		nl_card_ctx.row++;
		return ImVec2(nl_card_ctx.origin.x, y);
	}

	// Draws a crisp Gear button + optional active keybind pill badge to the left of right_x
	// Opens popup in the CALLER's ID stack so BeginPopup(gear_popup_id) matches reliably.
	static float NLDrawGearAndBadge(ImDrawList* dl, float right_x, float row_y, const NLPalette& p, const char* gear_popup_id, const char* bind_label = nullptr, bind_t* ext_bind = nullptr, bool show_badge = true)
	{
		float x = right_x - 20.0f;
		ImVec2 gpos(x, row_y + 8.5f);
		ImGui::SetCursorScreenPos(gpos);
		ImGui::PushID(gear_popup_id);
		bool clicked = ImGui::InvisibleButton("##nlgear", ImVec2(20.0f, 20.0f));
		bool gh = ImGui::IsItemHovered();
		ImGuiID gid = ImGui::GetItemID();
		ImGui::PopID();

		if (clicked)
		{
			if (bind_label) NLGetBind(gear_popup_id, bind_label, ext_bind);
			ImGui::OpenPopup(gear_popup_id);
		}
		if (gh)
			ImGui::SetTooltip("Settings & Keybind");

		bool is_open = ImGui::IsPopupOpen(gear_popup_id);
		float ga = NLMotion(gid ^ 0x4192u, (gh || is_open) ? 1.0f : 0.0f, 22.0f);
		if (ga > 0.02f)
			dl->AddCircleFilled(ImVec2(gpos.x + 10.0f, gpos.y + 10.0f), 9.5f, (p.accent & 0x00FFFFFF) | ((ImU32)(38.0f * ga) << IM_COL32_A_SHIFT), 16);

		NLBindEntry* be = nullptr;
		auto it = nl_bind_map.find(gear_popup_id);
		if (it != nl_bind_map.end()) be = &it->second;
		else if (ext_bind && ext_bind->key > 0) be = &NLGetBind(gear_popup_id, bind_label, ext_bind);

		bool has_key = (be && (NLBindKey(*be) > 0 || be->mode == 2));
		ImU32 gcol = (is_open || gh) ? p.accent : (has_key ? p.accent_bright : p.text_dim);
		NLDrawGearIcon(dl, ImVec2(gpos.x + 10.0f, gpos.y + 10.0f), gcol);

		x -= 5.0f;
		if (show_badge && be && (NLBindKey(*be) > 0 || be->mode == 2))
		{
			const char* btxt = (be->mode == 2 && NLBindKey(*be) <= 0) ? "ON" : NLKeyName(NLBindKey(*be));
			ImVec2 bsz = ImGui::GetFont()->CalcTextSizeA(10.5f, FLT_MAX, 0.0f, btxt);
			float bw = std::max(20.0f, bsz.x + 10.0f);
			float bh = 17.0f;
			x -= bw;
			ImVec2 bmin(x, row_y + 10.0f);
			ImVec2 bmax(x + bw, row_y + 10.0f + bh);
			dl->AddRectFilled(bmin, bmax, p.ctl, 4.5f);
			dl->AddRect(bmin, bmax, (p.accent & 0x00FFFFFF) | (120u << IM_COL32_A_SHIFT), 4.5f);
			dl->AddText(ImGui::GetFont(), 10.5f, ImVec2(bmin.x + (bw - bsz.x) * 0.5f, bmin.y + (bh - bsz.y) * 0.5f), p.accent_bright, btxt);
			x -= 5.0f;
		}
		return x;
	}

	// Frosted-glass panel renderer (ambient shadow + GPU backdrop blur + tint + inner highlight + border)
	static void NLDrawFrostedGlass(ImDrawList* dl, ImVec2 pos, ImVec2 sz, float rounding, ImU32 fill_col, ImU32 border_col, bool is_light)
	{
		dl->PushClipRectFullScreen();
		for (int s = 3; s >= 1; s--)
		{
			float pad = (float)s * 4.5f;
			dl->AddRectFilled(
				ImVec2(pos.x - pad, pos.y - pad + 4.0f),
				ImVec2(pos.x + sz.x + pad, pos.y + sz.y + pad + 4.0f),
				IM_COL32(0, 0, 0, is_light ? 14 : 28),
				rounding + pad * 0.45f
			);
		}
		if (nl_blur_fn)
			nl_blur_fn(dl, { pos.x, pos.y, sz.x, sz.y, rounding });
		dl->PopClipRect();

		// Without a GPU backdrop-blur callback (e.g. D3D9 in-game), raise opacity so text stays crisp over bright scenes
		if (!nl_blur_fn)
		{
			ImU32 a = (fill_col >> IM_COL32_A_SHIFT) & 0xFF;
			if (a < 238) a = 238;
			fill_col = (fill_col & 0x00FFFFFF) | (a << IM_COL32_A_SHIFT);
		}
		dl->AddRectFilled(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), fill_col, rounding);
		// Subtle top inner specular highlight
		dl->AddLine(
			ImVec2(pos.x + rounding, pos.y + 1.0f),
			ImVec2(pos.x + sz.x - rounding, pos.y + 1.0f),
			is_light ? IM_COL32(255, 255, 255, 140) : IM_COL32(255, 255, 255, 22),
			1.0f
		);
		dl->AddRect(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), border_col, rounding, 0, 1.0f);
	}

	// Clean Neverlose v4 Frosted-Glass Settings Popup
	struct NLPopupCtx { ImVec2 origin; float width; float y; int item_count; NLPalette p; };
	static NLPopupCtx nl_pop = {};
	static const char* nl_active_popup_id = nullptr;
	static NLPalette nl_active_popup_p = {};

	static float NLPopupNextRow(float row_h)
	{
		float y = nl_pop.y;
		if (nl_pop.item_count > 0)
			ImGui::GetWindowDrawList()->AddLine(
				ImVec2(nl_pop.origin.x + 14.0f, y),
				ImVec2(nl_pop.origin.x + nl_pop.width - 14.0f, y),
				nl_pop.p.divider, 1.0f
			);
		nl_pop.y += row_h;
		nl_pop.item_count++;
		return y;
	}

	static bool NLBeginGearPopup(const char* popup_id, const char* title, const NLPalette& p, bool has_bind = true, bind_t* ext_bind = nullptr)
	{
		const float pop_w = 264.0f;
		ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_Text, p.text_v);
		ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 12.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
		ImGui::SetNextWindowSize(ImVec2(pop_w, 0.0f), ImGuiCond_Always);

		if (!ImGui::BeginPopup(popup_id, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
		{
			ImGui::PopStyleVar(4);
			ImGui::PopStyleColor(3);
			if (nl_listening_bind_id == popup_id)
				nl_listening_bind_id.clear();
			return false;
		}

		nl_active_popup_id = popup_id;
		nl_active_popup_p = p;

		ImDrawList* pdl = ImGui::GetWindowDrawList();
		ImVec2 wp = ImGui::GetWindowPos();
		ImVec2 ws = ImGui::GetWindowSize();

		// Draw real frosted-glass backdrop behind popup
		NLDrawFrostedGlass(pdl, wp, ws, 12.0f, p.popup_bg, p.popup_border, p.is_light);

		// Subtle header band (36px)
		pdl->AddRectFilled(
			wp, ImVec2(wp.x + pop_w, wp.y + 36.0f),
			p.is_light ? IM_COL32(236, 240, 248, 120) : IM_COL32(255, 255, 255, 10),
			12.0f, ImDrawFlags_RoundCornersTop
		);
		NLDrawGearIcon(pdl, ImVec2(wp.x + 19.0f, wp.y + 18.0f), p.accent);
		ImVec2 tsz = ImGui::CalcTextSize(title);
		pdl->AddText(ImVec2(wp.x + 31.0f, wp.y + (36.0f - tsz.y) * 0.5f), p.text, title);

		nl_pop = { wp, pop_w, wp.y + 36.0f, 0, p };

		if (has_bind)
		{
			// Chỉ hiện Keybind khi feature thực sự có bind_t được code poll (tránh bind chết)
			auto itb = nl_bind_map.find(popup_id);
			if (!ext_bind && (itb == nl_bind_map.end() || !itb->second.ext))
				has_bind = false;
		}
		if (has_bind)
		{
			NLBindEntry& be = NLGetBind(popup_id, title, ext_bind);
			bool listening = (nl_listening_bind_id == popup_id);
			int cur_vk = NLBindKey(be);

			// Keybind capture tick (ignore frame on which button was clicked)
			if (listening && ImGui::GetFrameCount() > nl_listening_start_frame)
			{
				int cap = NLCapturePressedVK();
				if (cap == -1) // ESC cancel
				{
					nl_listening_bind_id.clear();
					listening = false;
				}
				else if (cap == -2) // Backspace/Delete clear
				{
					NLSetBindKey(be, 0);
					nl_listening_bind_id.clear();
					listening = false;
				}
				else if (cap > 0)
				{
					NLSetBindKey(be, cap);
					nl_listening_bind_id.clear();
					listening = false;
				}
			}

			// Header right action: Clear pill when bound, else subtle "BIND" tag
			if (cur_vk > 0)
			{
				const float cw = 42.0f, ch = 20.0f;
				ImVec2 cmin(wp.x + pop_w - 14.0f - cw, wp.y + 8.0f);
				ImGui::SetCursorScreenPos(cmin);
				ImGui::PushID("nl_clr");
				bool cclick = ImGui::InvisibleButton("##clr", ImVec2(cw, ch));
				bool chov = ImGui::IsItemHovered();
				ImGui::PopID();
				if (cclick)
				{
					NLSetBindKey(be, 0);
					if (listening) nl_listening_bind_id.clear();
					cur_vk = 0;
				}
				pdl->AddRectFilled(cmin, ImVec2(cmin.x + cw, cmin.y + ch), chov ? (p.accent & 0x00FFFFFF) | (46u << IM_COL32_A_SHIFT) : p.ctl, 5.0f);
				pdl->AddRect(cmin, ImVec2(cmin.x + cw, cmin.y + ch), chov ? p.accent : p.ctl_border, 5.0f);
				ImVec2 clsz = ImGui::GetFont()->CalcTextSizeA(10.5f, FLT_MAX, 0.0f, "Clear");
				pdl->AddText(ImGui::GetFont(), 10.5f, ImVec2(cmin.x + (cw - clsz.x) * 0.5f, cmin.y + (ch - clsz.y) * 0.5f), chov ? p.accent_bright : p.text_ctl, "Clear");
			}
			else
			{
				ImVec2 tgsz = ImGui::GetFont()->CalcTextSizeA(10.0f, FLT_MAX, 0.0f, "BIND");
				pdl->AddText(ImGui::GetFont(), 10.0f, ImVec2(wp.x + pop_w - 14.0f - tgsz.x, wp.y + (36.0f - tgsz.y) * 0.5f), p.text_faint, "BIND");
			}

			// Header bottom hairline
			pdl->AddLine(ImVec2(wp.x, wp.y + 36.0f), ImVec2(wp.x + pop_w, wp.y + 36.0f), p.divider, 1.0f);

			const float pad_x = 14.0f;
			const float inner_w = pop_w - pad_x * 2.0f;

			// Row 1: Keybind (34px)
			float ry1 = NLPopupNextRow(34.0f);
			ImVec2 lsz1 = ImGui::CalcTextSize("Keybind");
			pdl->AddText(ImVec2(wp.x + pad_x, ry1 + (34.0f - lsz1.y) * 0.5f), p.text_row, "Keybind");
			const float kw = 100.0f, kh = 24.0f;
			ImVec2 kmin(wp.x + pad_x + inner_w - kw, ry1 + (34.0f - kh) * 0.5f);
			ImGui::SetCursorScreenPos(kmin);
			ImGui::PushID("nl_kbtn");
			bool kclick = ImGui::InvisibleButton("##kb", ImVec2(kw, kh));
			bool khov = ImGui::IsItemHovered();
			bool krclick = ImGui::IsItemClicked(ImGuiMouseButton_Right);
			ImGui::PopID();
			if (kclick)
			{
				if (listening) nl_listening_bind_id.clear();
				else
				{
					nl_listening_bind_id = popup_id;
					nl_listening_start_frame = ImGui::GetFrameCount();
				}
			}
			if (krclick)
			{
				NLSetBindKey(be, 0);
				if (listening) nl_listening_bind_id.clear();
			}
			if (khov && !listening && cur_vk > 0)
				ImGui::SetTooltip("Click to rebind | Right-click to clear");

			const char* klabel = listening ? "Press key..." : NLKeyName(cur_vk);
			pdl->AddRectFilled(kmin, ImVec2(kmin.x + kw, kmin.y + kh), listening ? (p.accent & 0x00FFFFFF) | (48u << IM_COL32_A_SHIFT) : (khov ? p.ctl_hover : p.ctl), 6.0f);
			pdl->AddRect(kmin, ImVec2(kmin.x + kw, kmin.y + kh), listening ? p.accent : (cur_vk > 0 ? (p.accent & 0x00FFFFFF) | (140u << IM_COL32_A_SHIFT) : p.ctl_border), 6.0f);
			ImVec2 ksz = ImGui::GetFont()->CalcTextSizeA(11.5f, FLT_MAX, 0.0f, klabel);
			pdl->AddText(ImGui::GetFont(), 11.5f, ImVec2(kmin.x + (kw - ksz.x) * 0.5f, kmin.y + (kh - ksz.y) * 0.5f), listening ? p.accent_bright : (cur_vk > 0 ? p.text : p.text_dim), klabel);

			// Row 2: Mode segmented control (34px, 150x24 pill)
			float ry2 = NLPopupNextRow(34.0f);
			ImVec2 lsz2 = ImGui::CalcTextSize("Mode");
			pdl->AddText(ImVec2(wp.x + pad_x, ry2 + (34.0f - lsz2.y) * 0.5f), p.text_row, "Mode");
			static const char* modes[3] = { "Hold", "Toggle", "Always" };
			const float seg_total_w = 150.0f;
			const float seg_w = seg_total_w / 3.0f;
			const float seg_h = 24.0f;
			ImVec2 smin(wp.x + pad_x + inner_w - seg_total_w, ry2 + (34.0f - seg_h) * 0.5f);
			pdl->AddRectFilled(smin, ImVec2(smin.x + seg_total_w, smin.y + seg_h), p.ctl, 6.0f);
			pdl->AddRect(smin, ImVec2(smin.x + seg_total_w, smin.y + seg_h), p.ctl_border, 6.0f);
			for (int m = 0; m < 3; m++)
			{
				ImVec2 mmin(smin.x + m * seg_w, smin.y);
				ImGui::SetCursorScreenPos(mmin);
				ImGui::PushID(m);
				if (ImGui::InvisibleButton("##nlm", ImVec2(seg_w, seg_h)))
					NLSetBindMode(be, m);
				bool mhov = ImGui::IsItemHovered();
				ImGui::PopID();
				bool active = (be.mode == m);
				if (active)
					pdl->AddRectFilled(ImVec2(mmin.x + 2.0f, mmin.y + 2.0f), ImVec2(mmin.x + seg_w - 2.0f, mmin.y + seg_h - 2.0f), p.accent, 4.5f);
				else if (mhov)
					pdl->AddRectFilled(ImVec2(mmin.x + 2.0f, mmin.y + 2.0f), ImVec2(mmin.x + seg_w - 2.0f, mmin.y + seg_h - 2.0f), p.ctl_hover, 4.5f);
				ImVec2 msz = ImGui::GetFont()->CalcTextSizeA(10.5f, FLT_MAX, 0.0f, modes[m]);
				pdl->AddText(ImGui::GetFont(), 10.5f, ImVec2(mmin.x + (seg_w - msz.x) * 0.5f, mmin.y + (seg_h - msz.y) * 0.5f), active ? IM_COL32(250, 251, 255, 255) : p.text_ctl, modes[m]);
			}

			// Row 3: Show in Binds (34px, 29x18 switch)
			float ry3 = NLPopupNextRow(34.0f);
			ImVec2 lsz3 = ImGui::CalcTextSize("Show in Binds");
			pdl->AddText(ImVec2(wp.x + pad_x, ry3 + (34.0f - lsz3.y) * 0.5f), p.text_row, "Show in Binds");
			ImVec2 swp(wp.x + pad_x + inner_w - 29.0f, ry3 + (34.0f - 18.0f) * 0.5f);
			ImGui::SetCursorScreenPos(ImVec2(swp.x - 4.0f, swp.y - 4.0f));
			if (ImGui::InvisibleButton("##nl_showkb", ImVec2(37.0f, 26.0f)))
				be.show_in_list = !be.show_in_list;
			ImGuiID sid = ImGui::GetItemID();
			float son = NLMotion(sid ^ 0x9931u, be.show_in_list ? 1.0f : 0.0f, 20.0f);
			pdl->AddRectFilled(swp, ImVec2(swp.x + 29.0f, swp.y + 18.0f), NLLerpCol(p.toggle_off, p.accent, son), 9.0f);
			pdl->AddCircleFilled(ImVec2(swp.x + 9.0f + 11.0f * son, swp.y + 9.0f), 7.0f, NLLerpCol(p.thumb_off, IM_COL32(248, 249, 252, 255), son), 18);
		}
		else
		{
			ImVec2 tgsz = ImGui::GetFont()->CalcTextSizeA(10.0f, FLT_MAX, 0.0f, "OPTIONS");
			pdl->AddText(ImGui::GetFont(), 10.0f, ImVec2(wp.x + pop_w - 14.0f - tgsz.x, wp.y + (36.0f - tgsz.y) * 0.5f), p.text_faint, "OPTIONS");
			pdl->AddLine(ImVec2(wp.x, wp.y + 36.0f), ImVec2(wp.x + pop_w, wp.y + 36.0f), p.divider, 1.0f);
		}
		return true;
	}

	static void NLPopupDivider(const NLPalette& p)
	{
		ImDrawList* dl = ImGui::GetWindowDrawList();
		float y = nl_pop.y;
		dl->AddLine(ImVec2(nl_pop.origin.x, y), ImVec2(nl_pop.origin.x + nl_pop.width, y), p.divider, 1.0f);
		dl->AddRectFilled(
			ImVec2(nl_pop.origin.x + 1.0f, y + 1.0f),
			ImVec2(nl_pop.origin.x + nl_pop.width - 1.0f, y + 23.0f),
			p.is_light ? IM_COL32(236, 240, 248, 110) : IM_COL32(255, 255, 255, 8)
		);
		dl->AddText(ImGui::GetFont(), 10.0f, ImVec2(nl_pop.origin.x + 14.0f, y + 6.5f), p.text_faint, "SETTINGS");
		dl->AddLine(ImVec2(nl_pop.origin.x, y + 24.0f), ImVec2(nl_pop.origin.x + nl_pop.width, y + 24.0f), p.divider, 1.0f);
		nl_pop.y += 24.0f;
		nl_pop.item_count = 0;
	}

	static bool NLPopupToggle(const char* label, bool* v, const NLPalette& p)
	{
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float pad_x = 14.0f;
		const float row_h = 34.0f;
		float ry = NLPopupNextRow(row_h);
		ImVec2 lsz = ImGui::CalcTextSize(label);
		dl->AddText(ImVec2(nl_pop.origin.x + pad_x, ry + (row_h - lsz.y) * 0.5f), p.text_row, label);
		ImVec2 swp(nl_pop.origin.x + nl_pop.width - pad_x - 29.0f, ry + (row_h - 18.0f) * 0.5f);
		ImGui::SetCursorScreenPos(ImVec2(swp.x - 4.0f, swp.y - 4.0f));
		ImGui::PushID(label);
		bool pressed = ImGui::InvisibleButton("##nlpt", ImVec2(37.0f, 26.0f));
		ImGuiID iid = ImGui::GetItemID();
		ImGui::PopID();
		if (pressed) *v = !*v;
		float on = NLMotion(iid ^ 0x3211u, *v ? 1.0f : 0.0f, 20.0f);
		dl->AddRectFilled(swp, ImVec2(swp.x + 29.0f, swp.y + 18.0f), NLLerpCol(p.toggle_off, p.accent, on), 9.0f);
		dl->AddCircleFilled(ImVec2(swp.x + 9.0f + 11.0f * on, swp.y + 9.0f), 7.0f, NLLerpCol(p.thumb_off, IM_COL32(248, 249, 252, 255), on), 18);
		return pressed;
	}

	// Màu trong gear popup: swatch + hex + 3 thanh R/G/B kéo trực tiếp (không dùng nested popup
	// của ColorEdit3 vì picker lồng trong BeginPopup dễ bị đóng/không nhận click -> đổi màu không ăn).
	static bool NLPopupColor(const char* label, color& col, const NLPalette& p)
	{
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float pad_x = 14.0f;
		const float row_h = 50.0f;
		const float ry = NLPopupNextRow(row_h);
		const float inner_w = nl_pop.width - pad_x * 2.0f;

		dl->AddText(ImVec2(nl_pop.origin.x + pad_x, ry + 6.0f), p.text_row, label);

		// hex readout + swatch
		char hbuf[16];
		snprintf(hbuf, sizeof(hbuf), "#%02X%02X%02X", col.r, col.g, col.b);
		ImVec2 hsz = ImGui::GetFont()->CalcTextSizeA(10.5f, FLT_MAX, 0.0f, hbuf);
		ImVec2 sw0(nl_pop.origin.x + nl_pop.width - pad_x - 16.0f, ry + 5.0f);
		dl->AddRectFilled(sw0, ImVec2(sw0.x + 16.0f, sw0.y + 16.0f), IM_COL32(col.r, col.g, col.b, 255), 4.0f);
		dl->AddRect(sw0, ImVec2(sw0.x + 16.0f, sw0.y + 16.0f), IM_COL32(0, 0, 0, 100), 4.0f);
		dl->AddText(ImGui::GetFont(), 10.5f, ImVec2(sw0.x - 8.0f - hsz.x, ry + 7.5f), p.text_faint, hbuf);

		bool changed = false;
		int* fields[3] = { &col.r, &col.g, &col.b };
		const char* comps[3] = { "R", "G", "B" };
		const ImU32 bars[3] = { IM_COL32(255, 82, 82, 255), IM_COL32(82, 232, 120, 255), IM_COL32(96, 152, 255, 255) };
		const float seg_w = (inner_w - 16.0f) / 3.0f;
		for (int i = 0; i < 3; i++)
		{
			ImVec2 ts(nl_pop.origin.x + pad_x + i * (seg_w + 8.0f), ry + 27.0f);
			ImGui::SetCursorScreenPos(ImVec2(ts.x, ts.y - 4.0f));
			ImGui::PushID(label);
			ImGui::PushID(i);
			ImGui::InvisibleButton("##nlrgb", ImVec2(seg_w, 22.0f));
			bool act = ImGui::IsItemActive();
			ImGui::PopID();
			ImGui::PopID();
			if (act)
			{
				float frac = (ImGui::GetIO().MousePos.x - ts.x) / seg_w;
				frac = (std::max)(0.0f, (std::min)(1.0f, frac));
				int nv = (int)(frac * 255.0f + 0.5f);
				if (nv != *fields[i]) { *fields[i] = nv; changed = true; }
			}
			float tf = (float)(*fields[i]) / 255.0f;
			dl->AddRectFilled(ts, ImVec2(ts.x + seg_w, ts.y + 5.0f), p.rail_off, 2.5f);
			dl->AddRectFilled(ts, ImVec2(ts.x + seg_w * tf, ts.y + 5.0f), bars[i], 2.5f);
			dl->AddCircleFilled(ImVec2(ts.x + seg_w * tf, ts.y + 2.5f), 4.2f, bars[i], 12);
			dl->AddText(ImGui::GetFont(), 9.5f, ImVec2(ts.x, ts.y + 8.0f), p.text_faint, comps[i]);
		}
		return changed;
	}

	static bool NLPopupSliderFloat(const char* label, float* v, float vmin, float vmax, const char* fmt, const NLPalette& p)
	{
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float pad_x = 14.0f;
		const float inner_w = nl_pop.width - pad_x * 2.0f;
		const float row_h = 44.0f;
		float ry = NLPopupNextRow(row_h);

		dl->AddText(ImVec2(nl_pop.origin.x + pad_x, ry + 7.0f), p.text_row, label);
		char vb[40];
		snprintf(vb, sizeof(vb), fmt, *v);
		const float pill_w = 46.0f, pill_h = 19.0f;
		ImVec2 pmin(nl_pop.origin.x + pad_x + inner_w - pill_w, ry + 5.0f);
		dl->AddRectFilled(pmin, ImVec2(pmin.x + pill_w, pmin.y + pill_h), p.ctl, 5.0f);
		dl->AddRect(pmin, ImVec2(pmin.x + pill_w, pmin.y + pill_h), p.ctl_border, 5.0f);
		ImVec2 vsz = ImGui::GetFont()->CalcTextSizeA(11.0f, FLT_MAX, 0.0f, vb);
		dl->AddText(ImGui::GetFont(), 11.0f, ImVec2(pmin.x + (pill_w - vsz.x) * 0.5f, pmin.y + (pill_h - vsz.y) * 0.5f), p.text_ctl, vb);

		ImVec2 ts(nl_pop.origin.x + pad_x, ry + 31.0f);
		ImGui::SetCursorScreenPos(ImVec2(ts.x, ts.y - 6.0f));
		ImGui::PushID(label);
		ImGui::InvisibleButton("##nlps", ImVec2(inner_w, 15.0f));
		ImGuiID iid = ImGui::GetItemID();
		bool act = ImGui::IsItemActive();
		bool hov = ImGui::IsItemHovered();
		ImGui::PopID();
		bool changed = false;
		if (act)
		{
			float frac = std::max(0.0f, std::min(1.0f, (ImGui::GetIO().MousePos.x - ts.x) / inner_w));
			*v = vmin + frac * (vmax - vmin);
			changed = true;
		}
		float tf = (vmax > vmin) ? std::max(0.0f, std::min(1.0f, (*v - vmin) / (vmax - vmin))) : 0.0f;
		float sh = NLMotion(iid ^ 0x7712u, tf, act ? 36.0f : 18.0f);
		dl->AddRectFilled(ts, ImVec2(ts.x + inner_w, ts.y + 3.0f), p.rail_off, 2.0f);
		dl->AddRectFilled(ts, ImVec2(ts.x + inner_w * sh, ts.y + 3.0f), p.accent, 2.0f);
		ImVec2 tc(ts.x + inner_w * sh, ts.y + 1.5f);
		if (hov || act)
			dl->AddCircleFilled(tc, 7.5f, (p.accent & 0x00FFFFFF) | (64u << IM_COL32_A_SHIFT), 16);
		dl->AddCircleFilled(tc, 5.0f, IM_COL32(247, 248, 252, 255), 16);
		return changed;
	}

	static bool NLPopupSliderInt(const char* label, int* v, int vmin, int vmax, const char* fmt, const NLPalette& p)
	{
		std::string ffmt = fmt ? fmt : "%.0f";
		size_t pos = 0;
		while ((pos = ffmt.find("%d", pos)) != std::string::npos)
		{
			ffmt.replace(pos, 2, "%.0f");
			pos += 4;
		}
		float fv = (float)*v;
		bool c = NLPopupSliderFloat(label, &fv, (float)vmin, (float)vmax, ffmt.c_str(), p);
		if (c) *v = (int)(fv + 0.5f);
		return c;
	}

	static bool NLPopupCombo(const char* label, int* v, const char* const items[], int count, const NLPalette& p)
	{
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float pad_x = 14.0f;
		const float row_h = 36.0f;
		float ry = NLPopupNextRow(row_h);
		ImVec2 lsz = ImGui::CalcTextSize(label);
		dl->AddText(ImVec2(nl_pop.origin.x + pad_x, ry + (row_h - lsz.y) * 0.5f), p.text_row, label);
		const float cw = 124.0f;
		ImGui::SetCursorScreenPos(ImVec2(nl_pop.origin.x + nl_pop.width - pad_x - cw, ry + (row_h - 24.0f) * 0.5f));
		ImGui::SetNextItemWidth(cw);
		ImGui::PushStyleColor(ImGuiCol_FrameBg, p.ctl_v);
		ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4((p.ctl_hover & 0xFF) / 255.0f, ((p.ctl_hover >> 8) & 0xFF) / 255.0f, ((p.ctl_hover >> 16) & 0xFF) / 255.0f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4((p.popup_bg & 0xFF) / 255.0f, ((p.popup_bg >> 8) & 0xFF) / 255.0f, ((p.popup_bg >> 16) & 0xFF) / 255.0f, 0.96f));
		ImGui::PushStyleColor(ImGuiCol_Text, p.text_v);
		ImGui::PushStyleColor(ImGuiCol_Border, p.border_v);
		ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(p.accent_v.x, p.accent_v.y, p.accent_v.z, 0.22f));
		ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(p.accent_v.x, p.accent_v.y, p.accent_v.z, 0.34f));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 10.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 3.5f));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
		bool ch = ImGui::Combo((std::string("##nlpcb_") + label).c_str(), v, items, count);
		ImGui::PopStyleVar(4);
		ImGui::PopStyleColor(7);
		return ch;
	}

	static void NLEndGearPopup()
	{
		ImGui::SetCursorScreenPos(ImVec2(nl_pop.origin.x, nl_pop.y + 6.0f));
		ImGui::Dummy(ImVec2(nl_pop.width, 0.0f));
		ImGui::EndPopup();
		ImGui::PopStyleVar(4);
		ImGui::PopStyleColor(3);
		nl_active_popup_id = nullptr;
	}

	// Exact 29x18 Neverlose Toggle (circular 14px white thumb, animated lerp, crisp gear button & keybind badge)
	static bool NLToggleRow(const char* label, bool* v, const NLPalette& p, color* inline_col = nullptr, const char* gear_popup_id = nullptr, bind_t* ext_bind = nullptr)
	{
		ImGuiWindow* win = ImGui::GetCurrentWindow();
		if (win->SkipItems) return false;

		ImVec2 row_pos = NLNextRow(label);
		ImDrawList* dl = win->DrawList;
		float w = nl_card_ctx.width;

		ImVec2 sw_pos(row_pos.x + w - 42.0f, row_pos.y + 9.5f);
		ImGui::SetCursorScreenPos(ImVec2(sw_pos.x - 5.0f, sw_pos.y - 6.0f));
		ImGui::PushID(label);
		bool pressed = ImGui::InvisibleButton("##nlsw", ImVec2(39.0f, 30.0f));
		ImGuiID iid = ImGui::GetItemID();
		bool hov = ImGui::IsItemHovered();
		ImGui::PopID();
		if (pressed) *v = !*v;

		float on = NLMotion(iid ^ 0x55aa721u, *v ? 1.0f : 0.0f, 19.0f);
		float hv = NLMotion(iid ^ 0x118a0u, hov ? 1.0f : 0.0f, 20.0f);

		if (hv > 0.01f)
			dl->AddRectFilled(ImVec2(sw_pos.x - 1.5f, sw_pos.y - 1.5f), ImVec2(sw_pos.x + 30.5f, sw_pos.y + 19.5f), (p.accent & 0x00FFFFFF) | ((ImU32)(52.0f * hv) << IM_COL32_A_SHIFT), 10.5f);
		dl->AddRectFilled(sw_pos, ImVec2(sw_pos.x + 29.0f, sw_pos.y + 18.0f), NLLerpCol(p.toggle_off, p.accent, on), 9.0f);
		float tx = sw_pos.x + 9.0f + 11.0f * on;
		dl->AddCircleFilled(ImVec2(tx, sw_pos.y + 9.0f), 7.0f, NLLerpCol(p.thumb_off, IM_COL32(248, 249, 252, 255), on), 20);

		float extra_x = sw_pos.x - 6.0f;
		if (gear_popup_id)
			extra_x = NLDrawGearAndBadge(dl, extra_x, row_pos.y, p, gear_popup_id, label, ext_bind, true);
		if (inline_col)
		{
			extra_x -= 18.0f;
			ImGui::SetCursorScreenPos(ImVec2(extra_x, row_pos.y + 10.5f));
			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
			NLColorDot((std::string("##nlcol_") + label).c_str(), *inline_col, p);
			ImGui::PopStyleVar();
		}
		return pressed;
	}

	// Exact 1-line Neverlose Slider (label left, 80x3 track, 11px white thumb, 46x21 value pill, optional gear)
	static bool NLSliderFloatRow(const char* label, float* v, float vmin, float vmax, const char* fmt, const NLPalette& p, const char* gear_popup_id = nullptr)
	{
		ImGuiWindow* win = ImGui::GetCurrentWindow();
		if (win->SkipItems) return false;

		ImVec2 row_pos = NLNextRow(label);
		ImDrawList* dl = win->DrawList;
		float w = nl_card_ctx.width;

		float right_edge = row_pos.x + w - 13.0f;
		if (gear_popup_id)
			right_edge = NLDrawGearAndBadge(dl, right_edge, row_pos.y, p, gear_popup_id, label, nullptr, false) - 2.0f;

		const float pill_w = 46.0f, pill_h = 21.0f;
		const float track_w = gear_popup_id ? 66.0f : 78.0f;
		ImVec2 pill_min(right_edge - pill_w, row_pos.y + 8.0f);
		ImVec2 track_start(pill_min.x - 10.0f - track_w, row_pos.y + 17.0f);

		ImGui::SetCursorScreenPos(ImVec2(track_start.x - 5.0f, row_pos.y + 9.0f));
		ImGui::PushID(label);
		ImGui::InvisibleButton("##nlsl", ImVec2(track_w + 10.0f, 19.0f));
		ImGuiID iid = ImGui::GetItemID();
		bool active = ImGui::IsItemActive();
		bool hov = ImGui::IsItemHovered();
		ImGui::PopID();

		bool changed = false;
		if (active)
		{
			float frac = (ImGui::GetIO().MousePos.x - track_start.x) / track_w;
			frac = (std::max)(0.0f, (std::min)(1.0f, frac));
			*v = vmin + frac * (vmax - vmin);
			changed = true;
		}
		float target_frac = (vmax > vmin) ? std::max(0.0f, std::min(1.0f, (*v - vmin) / (vmax - vmin))) : 0.0f;
		float shown = NLMotion(iid ^ 0xa8f1u, target_frac, active ? 36.0f : 16.0f);

		dl->AddRectFilled(track_start, ImVec2(track_start.x + track_w, track_start.y + 3.0f), p.rail_off, 2.0f);
		dl->AddRectFilled(track_start, ImVec2(track_start.x + track_w * shown, track_start.y + 3.0f), p.accent, 2.0f);
		ImVec2 thumb_c(track_start.x + track_w * shown, track_start.y + 1.5f);
		if (hov || active)
			dl->AddCircleFilled(thumb_c, 8.0f, (p.accent & 0x00FFFFFF) | (64u << IM_COL32_A_SHIFT), 16);
		dl->AddCircleFilled(thumb_c, 5.2f, IM_COL32(247, 248, 252, 255), 16);

		char val_buf[48];
		snprintf(val_buf, sizeof(val_buf), fmt, *v);
		dl->AddRectFilled(pill_min, ImVec2(pill_min.x + pill_w, pill_min.y + pill_h), p.ctl, 5.0f);
		dl->AddRect(pill_min, ImVec2(pill_min.x + pill_w, pill_min.y + pill_h), p.ctl_border, 5.0f);
		ImVec2 vsz = ImGui::CalcTextSize(val_buf);
		dl->AddText(ImVec2(pill_min.x + (pill_w - vsz.x) * 0.5f, pill_min.y + (pill_h - vsz.y) * 0.5f), p.text_ctl, val_buf);
		return changed;
	}

	static bool NLSliderIntRow(const char* label, int* v, int vmin, int vmax, const char* fmt, const NLPalette& p, const char* gear_popup_id = nullptr)
	{
		std::string ffmt = fmt ? fmt : "%.0f";
		size_t pos = 0;
		while ((pos = ffmt.find("%d", pos)) != std::string::npos)
		{
			ffmt.replace(pos, 2, "%.0f");
			pos += 4;
		}
		float fv = (float)*v;
		bool c = NLSliderFloatRow(label, &fv, (float)vmin, (float)vmax, ffmt.c_str(), p, gear_popup_id);
		if (c) *v = (int)(fv + 0.5f);
		return c;
	}

	// Exact 126x23 Neverlose Select Combo (with optional gear button)
	static bool NLComboRow(const char* label, int* v, const char* const items[], int count, const NLPalette& p, const char* gear_popup_id = nullptr)
	{
		ImGuiWindow* win = ImGui::GetCurrentWindow();
		if (win->SkipItems) return false;

		ImVec2 row_pos = NLNextRow(label);
		ImDrawList* dl = win->DrawList;
		float w = nl_card_ctx.width;

		float right_edge = row_pos.x + w - 13.0f;
		if (gear_popup_id)
			right_edge = NLDrawGearAndBadge(dl, right_edge, row_pos.y, p, gear_popup_id, label, nullptr, false) - 2.0f;

		const float cw = gear_popup_id ? std::min(108.0f, w * 0.40f) : std::min(126.0f, w * 0.46f);
		ImVec2 cp(right_edge - cw, row_pos.y + 7.0f);

		ImGui::SetCursorScreenPos(cp);
		ImGui::SetNextItemWidth(cw);
		ImGui::PushStyleColor(ImGuiCol_FrameBg, p.ctl_v);
		ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4((p.ctl_hover & 0xFF) / 255.0f, ((p.ctl_hover >> 8) & 0xFF) / 255.0f, ((p.ctl_hover >> 16) & 0xFF) / 255.0f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4((p.popup_bg & 0xFF) / 255.0f, ((p.popup_bg >> 8) & 0xFF) / 255.0f, ((p.popup_bg >> 16) & 0xFF) / 255.0f, 0.96f));
		ImGui::PushStyleColor(ImGuiCol_Text, p.text_v);
		ImGui::PushStyleColor(ImGuiCol_Border, p.border_v);
		ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(p.accent_v.x, p.accent_v.y, p.accent_v.z, 0.22f));
		ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(p.accent_v.x, p.accent_v.y, p.accent_v.z, 0.34f));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 10.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 3.5f));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
		bool changed = ImGui::Combo((std::string("##nlcb_") + label).c_str(), v, items, count);
		ImGui::PopStyleVar(4);
		ImGui::PopStyleColor(7);
		return changed;
	}

	// Crisp 4-direction 1px outlined ESP text rendered at exact native logical font size
	static void NLDrawEspText(ImDrawList* dl, ImFont* font, ImVec2 pos, ImU32 col, const char* text)
	{
		if (!font) font = ImGui::GetFont();
		const float fsz = font->LegacySize * ImGui::GetIO().FontGlobalScale;
		ImVec2 p(std::floor(pos.x), std::floor(pos.y));
		ImU32 a = (col >> IM_COL32_A_SHIFT) & 0xFF;
		ImU32 out_col = IM_COL32(0, 0, 0, (ImU32)((float)a * 0.72f));
		dl->AddText(font, fsz, ImVec2(p.x - 1.0f, p.y), out_col, text);
		dl->AddText(font, fsz, ImVec2(p.x + 1.0f, p.y), out_col, text);
		dl->AddText(font, fsz, ImVec2(p.x, p.y - 1.0f), out_col, text);
		dl->AddText(font, fsz, ImVec2(p.x, p.y + 1.0f), out_col, text);
		dl->AddText(font, fsz, p, col, text);
	}

	// Neverlose v4 visual styles now live in sets->visuals (persisted + used in-game)
	#define nl_esp_box_style sets->visuals.esp_box_style
	#define nl_esp_box_fill  sets->visuals.esp_box_fill
	#define nl_esp_ammo_bar  sets->visuals.esp_bar[2]
	#define nl_esp_wpn_icon  sets->visuals.esp_wpn_icon
	#define nl_chams_glow    sets->visuals.chams_glow
	#define nl_wpn_chams     sets->visuals.wpn_chams
	#define nl_last_chams    sets->visuals.last_chams
	#define nl_last_head_acc sets->visuals.last_head_acc
	#define nl_wings_style   sets->visuals.wings_style
	#define nl_circle_style  sets->visuals.circle_style

	// Crisp 8-color Pro Chams swatch row inside gear popup
	static void NLPopupChamsPresets(color& target, const NLPalette& p)
	{
		struct ChamsPreset { const char* name; uint8_t r, g, b; };
		static const ChamsPreset kPresets[8] = {
			{ "Neverlose Blue", 75, 132, 255 },
			{ "Ice Cyan",       72, 226, 255 },
			{ "Emerald",        68, 232, 136 },
			{ "Hyper Violet",  158,  92, 255 },
			{ "Neon Pink",     255,  78, 152 },
			{ "Crimson",       255,  72,  82 },
			{ "Solar Gold",    255, 196,  64 },
			{ "Pure White",    242, 246, 255 },
		};
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const float ry = NLPopupNextRow(34.0f);
		const float pad_x = 14.0f;
		const float sw = 23.0f;
		const float gap = (nl_pop.width - pad_x * 2.0f - sw * 8.0f) / 7.0f;
		for (int i = 0; i < 8; i++)
		{
			const auto& pr = kPresets[i];
			ImVec2 sp(nl_pop.origin.x + pad_x + i * (sw + gap), ry + 5.0f);
			ImVec2 smax(sp.x + sw, sp.y + sw);
			ImGui::SetCursorScreenPos(sp);
			ImGui::PushID(720 + i);
			if (ImGui::InvisibleButton("##nlcp", ImVec2(sw, sw)))
				target = color(pr.r, pr.g, pr.b);
			bool hov = ImGui::IsItemHovered();
			ImGui::PopID();
			if (hov) ImGui::SetTooltip("%s", pr.name);
			bool act = (target.r == pr.r && target.g == pr.g && target.b == pr.b);
			dl->AddRectFilled(sp, smax, IM_COL32(pr.r, pr.g, pr.b, 255), 5.5f);
			dl->AddRect(sp, smax, IM_COL32(0, 0, 0, 90), 5.5f);
			if (act)
				dl->AddRect(ImVec2(sp.x - 1.5f, sp.y - 1.5f), ImVec2(smax.x + 1.5f, smax.y + 1.5f), p.text, 6.5f, 0, 1.5f);
			else if (hov)
				dl->AddRect(ImVec2(sp.x - 1.0f, sp.y - 1.0f), ImVec2(smax.x + 1.0f, smax.y + 1.0f), p.accent, 6.0f, 0, 1.2f);
		}
	}

	// Slim refined CS2-style vector AK-47 silhouette icon with 1px dark shadow
	static void NLDrawWeaponIconAK47(ImDrawList* dl, ImVec2 c, ImU32 col, ImU32 sh_col)
	{
		const float sc = 0.80f;
		auto pass = [&](ImVec2 o, ImU32 cc) {
			auto r = [&](float x0, float y0, float x1, float y1) {
				dl->AddRectFilled(ImVec2(o.x + x0 * sc, o.y + y0 * sc), ImVec2(o.x + x1 * sc, o.y + y1 * sc), cc);
			};
			// Slim angled wooden stock
			ImVec2 stk[4] = {
				ImVec2(o.x - 18.0f * sc, o.y - 1.2f * sc),
				ImVec2(o.x - 9.0f * sc,  o.y - 1.4f * sc),
				ImVec2(o.x - 9.0f * sc,  o.y + 0.9f * sc),
				ImVec2(o.x - 18.0f * sc, o.y + 2.6f * sc)
			};
			dl->AddConvexPolyFilled(stk, 4, cc);
			// Slim receiver & top dust cover
			r(-9.0f, -1.8f, 3.2f, 1.0f);
			r(-7.5f, -2.5f, 1.5f, -1.8f);
			// Pistol grip
			ImVec2 grp[4] = {
				ImVec2(o.x - 8.2f * sc, o.y + 1.0f * sc),
				ImVec2(o.x - 6.0f * sc, o.y + 1.0f * sc),
				ImVec2(o.x - 7.3f * sc, o.y + 4.8f * sc),
				ImVec2(o.x - 9.3f * sc, o.y + 4.5f * sc)
			};
			dl->AddConvexPolyFilled(grp, 4, cc);
			// Slim curved banana mag
			ImVec2 mag[4] = {
				ImVec2(o.x - 1.2f * sc, o.y + 1.0f * sc),
				ImVec2(o.x + 1.1f * sc, o.y + 1.0f * sc),
				ImVec2(o.x + 3.0f * sc, o.y + 5.6f * sc),
				ImVec2(o.x + 0.8f * sc, o.y + 6.2f * sc)
			};
			dl->AddConvexPolyFilled(mag, 4, cc);
			// Handguard & gas tube
			r(3.2f, -1.4f, 9.2f, 0.5f);
			r(3.6f, -2.4f, 10.2f, -1.6f);
			// Thin barrel & front sight post
			r(9.2f, -1.1f, 18.0f, -0.1f);
			r(15.8f, -3.2f, 16.8f, -1.1f);
		};
		pass(ImVec2(c.x + 1.0f, c.y + 1.0f), sh_col);
		pass(c, col);
	}

	// Exact perspective projection matching MacModel3DRenderer (OpenGL 3.2 Core)
	static ImVec2 NLProject3D(float x, float y, float z, float cos_a, float sin_a, ImVec2 vp_min, float vp_w, float vp_h)
	{
		float rx = x * cos_a - y * sin_a;
		float ry = x * sin_a + y * cos_a;
		float cy = (z - 38.9f) - 1.5f;
		float depth = std::max(10.0f, 222.0f + ry);
		float fy = 1.0f / 0.3153f;
		float fx = fy / (vp_w / std::max(vp_h, 1.0f));
		float ndc_x = (rx * fx) / depth;
		float ndc_y = (cy * fy) / depth;
		return ImVec2(vp_min.x + (ndc_x * 0.5f + 0.5f) * vp_w, vp_min.y + (0.5f - ndc_y * 0.5f) * vp_h);
	}


	// ===== Software 3D preview shading helpers (fallback when no hardware GL/DX callback is registered) =====
	struct NLVec3
	{
		float x, y, z;
		NLVec3() : x(0), y(0), z(0) {}
		NLVec3(float a, float b, float c) : x(a), y(b), z(c) {}
	};
	static inline NLVec3 nl_add(NLVec3 a, NLVec3 b) { return NLVec3(a.x + b.x, a.y + b.y, a.z + b.z); }
	static inline NLVec3 nl_sub(NLVec3 a, NLVec3 b) { return NLVec3(a.x - b.x, a.y - b.y, a.z - b.z); }
	static inline NLVec3 nl_mul(NLVec3 a, float s) { return NLVec3(a.x * s, a.y * s, a.z * s); }
	static inline NLVec3 nl_mulv(NLVec3 a, NLVec3 b) { return NLVec3(a.x * b.x, a.y * b.y, a.z * b.z); }
	static inline float nl_dot(NLVec3 a, NLVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	static inline NLVec3 nl_norm(NLVec3 a)
	{
		float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
		return l > 1e-6f ? NLVec3(a.x / l, a.y / l, a.z / l) : NLVec3(0, 1, 0);
	}
	static inline NLVec3 nl_mix(NLVec3 a, NLVec3 b, float t) { return NLVec3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }
	static inline float nl_sat(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
	static inline float nl_smooth(float e0, float e1, float x) { float t = nl_sat((x - e0) / (e1 - e0)); return t * t * (3.0f - 2.0f * t); }
	static inline float nl_fract(float x) { return x - std::floor(x); }

	static void NLDecodeDXT1RGB(const uint32_t* dxt1_words, int w, int h, std::vector<uint8_t>& rgb)
	{
		rgb.assign((size_t)w * (size_t)h * 3, 0);
		int bw = std::max(1, (w + 3) / 4);
		int bh = std::max(1, (h + 3) / 4);
		auto rgb565 = [](uint16_t c, uint8_t out[3]) {
			out[0] = (uint8_t)(((c >> 11) & 0x1F) * 255 / 31);
			out[1] = (uint8_t)(((c >> 5) & 0x3F) * 255 / 63);
			out[2] = (uint8_t)((c & 0x1F) * 255 / 31);
		};
		for (int by = 0; by < bh; ++by)
		{
			for (int bx = 0; bx < bw; ++bx)
			{
				size_t wi = (size_t)(by * bw + bx) * 2;
				uint32_t w0 = dxt1_words[wi];
				uint32_t bits = dxt1_words[wi + 1];
				uint16_t c0 = (uint16_t)(w0 & 0xFFFFu);
				uint16_t c1 = (uint16_t)((w0 >> 16) & 0xFFFFu);
				uint8_t pal[4][3];
				rgb565(c0, pal[0]);
				rgb565(c1, pal[1]);
				if (c0 > c1)
				{
					for (int k = 0; k < 3; ++k)
					{
						pal[2][k] = (uint8_t)((2 * pal[0][k] + pal[1][k]) / 3);
						pal[3][k] = (uint8_t)((pal[0][k] + 2 * pal[1][k]) / 3);
					}
				}
				else
				{
					for (int k = 0; k < 3; ++k)
					{
						pal[2][k] = (uint8_t)((pal[0][k] + pal[1][k]) / 2);
						pal[3][k] = 0;
					}
				}
				for (int ly = 0; ly < 4; ++ly)
				{
					int py = by * 4 + ly;
					if (py >= h) continue;
					for (int lx = 0; lx < 4; ++lx)
					{
						int px = bx * 4 + lx;
						if (px >= w) continue;
						int idx = (int)((bits >> (2 * (ly * 4 + lx))) & 3u);
						size_t dst = ((size_t)py * (size_t)w + (size_t)px) * 3;
						rgb[dst + 0] = pal[idx][0];
						rgb[dst + 1] = pal[idx][1];
						rgb[dst + 2] = pal[idx][2];
					}
				}
			}
		}
	}

	static const std::vector<uint8_t>& NLGetPreviewTex(int which, int* out_w, int* out_h)
	{
		static std::vector<uint8_t> player_tex, ak_tex;
		static bool decoded = false;
		if (!decoded)
		{
			decoded = true;
			NLDecodeDXT1RGB(PlayerAnim::g_player_tex_dxt1, PlayerAnim::kPlayerTexW, PlayerAnim::kPlayerTexH, player_tex);
			NLDecodeDXT1RGB(PlayerAnim::g_ak47_tex_dxt1, PlayerAnim::kAk47TexW, PlayerAnim::kAk47TexH, ak_tex);
		}
		if (which == 1) { *out_w = PlayerAnim::kAk47TexW; *out_h = PlayerAnim::kAk47TexH; return ak_tex; }
		*out_w = PlayerAnim::kPlayerTexW; *out_h = PlayerAnim::kPlayerTexH; return player_tex;
	}

	static void NLSamplePreviewTex(const std::vector<uint8_t>& tex, int w, int h, float u, float v, float out[3])
	{
		u = u - std::floor(u);
		v = v - std::floor(v);
		float fx = u * (float)w - 0.5f, fy = v * (float)h - 0.5f;
		int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
		float tx = fx - x0, ty = fy - y0;
		auto sample = [&](int x, int y) -> const uint8_t* {
			x = ((x % w) + w) % w; y = ((y % h) + h) % h;
			return &tex[((size_t)y * (size_t)w + (size_t)x) * 3];
		};
		const uint8_t* p00 = sample(x0, y0); const uint8_t* p10 = sample(x0 + 1, y0);
		const uint8_t* p01 = sample(x0, y0 + 1); const uint8_t* p11 = sample(x0 + 1, y0 + 1);
		for (int k = 0; k < 3; k++)
		{
			float a = p00[k] + (p10[k] - p00[k]) * tx;
			float b = p01[k] + (p11[k] - p01[k]) * tx;
			out[k] = (a + (b - a) * ty) / 255.0f;
		}
	}

	static ImU32 NLShadePreviewVertex(float wx, float wy, float wz, float nx, float ny, float nz, float u, float v,
	                                  bool use_tex, const std::vector<uint8_t>* tex, int tw, int th,
	                                  float vr, float vg, float vb,
	                                  int mode, bool xqz, NLVec3 chams, bool is_light, float glow, float time,
	                                  float cos_a, float sin_a)
	{
		float rx = wx * cos_a - wy * sin_a;
		float ry = wx * sin_a + wy * cos_a;
		float rz = wz - 38.9f;
		NLVec3 N = nl_norm(NLVec3(nx * cos_a - ny * sin_a, nz, -(nx * sin_a + ny * cos_a)));
		NLVec3 V = nl_norm(NLVec3(-rx, -(rz - 1.5f), 222.0f + ry));
		if (nl_dot(N, V) < 0.0f) N = nl_mul(N, -1.0f);
		NLVec3 L1 = nl_norm(NLVec3(0.55f, 0.72f, 0.85f));
		NLVec3 L2 = nl_norm(NLVec3(-0.78f, 0.35f, -0.52f));
		NLVec3 L3 = nl_norm(NLVec3(-0.25f, -0.20f, 0.90f));
		float diff1 = std::max(nl_dot(N, L1), 0.0f);
		float diff2 = std::max(nl_dot(N, L2), 0.0f);
		float diff3 = std::max(nl_dot(N, L3), 0.0f);
		float ndotv = nl_sat(nl_dot(N, V));
		float fres = std::pow(1.0f - ndotv, 2.4f);
		NLVec3 H = nl_norm(nl_add(L1, V));
		float spec = std::pow(std::max(nl_dot(N, H), 0.0f), 28.0f);
		float hemi = N.y * 0.5f + 0.5f;
		NLVec3 albedo;
		if (use_tex && tex) { float c[3]; NLSamplePreviewTex(*tex, tw, th, u, v, c); albedo = NLVec3(c[0], c[1], c[2]); }
		else albedo = NLVec3(vr, vg, vb);
		float g = std::max(glow, 0.2f);
		NLVec3 col(0, 0, 0);
		if (mode == 1) col = chams;
		else if (mode == 2)
		{
			float lum = albedo.x * 0.299f + albedo.y * 0.587f + albedo.z * 0.114f;
			float lit = 0.36f + 0.62f * diff1 + 0.24f * diff3 + 0.12f * hemi;
			col = nl_add(nl_mul(chams, (0.38f + lum * 1.15f) * lit), nl_mul(chams, fres * 0.20f));
		}
		else if (mode == 3)
		{
			NLVec3 base = nl_mul(albedo, (0.28f + 0.36f * diff1 + 0.14f * diff3) * 0.42f);
			float neon = std::pow(1.0f - ndotv, 1.8f);
			NLVec3 rim = nl_mul(nl_mix(chams, NLVec3(1, 1, 1), 0.28f * neon), neon * 2.1f * g);
			col = nl_add(base, rim);
		}
		else if (mode == 4)
		{
			NLVec3 R = nl_sub(N, nl_mul(nl_mul(N, 2.0f * nl_dot(N, V)), 1.0f));
			float ryv = R.y * 0.5f + 0.5f;
			NLVec3 sky = nl_mix(NLVec3(0.05f, 0.06f, 0.08f), NLVec3(0.96f, 0.98f, 1.0f), nl_smooth(0.32f, 0.76f, ryv));
			float band = std::exp(-std::pow((R.y - 0.06f) * 10.0f, 2.0f));
			float stripe2 = std::exp(-std::pow((R.y + 0.28f) * 14.0f, 2.0f));
			NLVec3 env = nl_add(sky, nl_add(nl_mul(NLVec3(1, 1, 1), band * 0.85f), nl_mul(NLVec3(0.55f, 0.62f, 0.72f), stripe2 * 0.45f)));
			float sp = std::pow(std::max(nl_dot(N, H), 0.0f), 96.0f);
			NLVec3 tint = nl_mix(NLVec3(0.92f, 0.94f, 0.98f), chams, 0.18f);
			col = nl_add(nl_mulv(env, tint), nl_mul(NLVec3(1, 1, 1), sp * 1.15f * g));
		}
		else if (mode == 5)
		{
			float phase = wz * 0.028f - time * 0.45f + ndotv * 0.5f;
			NLVec3 rainbow(0.5f + 0.5f * std::cos(6.28318f * (phase + 0.0f)), 0.5f + 0.5f * std::cos(6.28318f * (phase + 0.33f)), 0.5f + 0.5f * std::cos(6.28318f * (phase + 0.66f)));
			float lit = 0.42f + 0.56f * diff1 + 0.22f * diff3;
			float coat = std::pow(std::max(nl_dot(N, H), 0.0f), 72.0f);
			float rimP = std::pow(1.0f - ndotv, 2.4f);
			col = nl_add(nl_add(nl_mul(rainbow, lit), nl_mul(nl_mix(rainbow, NLVec3(1, 1, 1), 0.35f), rimP * 0.72f * g)), nl_mul(NLVec3(1, 1, 1), coat * 0.75f));
		}
		else if (mode == 6)
		{
			float n1 = std::sin(wx * 0.38f + std::sin(wz * 0.26f + time * 0.7f) * 2.2f);
			float n2 = std::cos(wz * 0.34f + std::cos(wx * 0.31f - time * 0.5f) * 2.0f);
			float n3 = std::sin((wy + wz) * 0.42f + time * 0.6f);
			float vein = 1.0f - std::fabs(n1 * n2 + n3 * 0.35f);
			float crack = nl_smooth(0.62f, 0.97f, vein);
			float core_hot = nl_smooth(0.84f, 1.0f, vein);
			NLVec3 basalt = nl_mul(NLVec3(0.06f, 0.04f, 0.04f), 0.65f + 0.75f * diff1);
			NLVec3 magma = nl_mix(NLVec3(1.0f, 0.22f, 0.02f), NLVec3(1.0f, 0.92f, 0.35f), core_hot);
			float pulse = 0.85f + 0.15f * std::sin(time * 3.0f + wz * 0.15f);
			col = nl_add(nl_add(basalt, nl_mul(magma, crack * 1.45f * pulse * g)), nl_mul(NLVec3(1.0f, 0.32f, 0.04f), std::pow(1.0f - ndotv, 2.8f) * 0.65f * g));
		}
		else if (mode == 7)
		{
			float col_id = std::floor((wx + wy * 0.5f) * 0.65f);
			float col_speed = 1.4f + nl_fract(std::sin(col_id * 12.9898f) * 43758.5453f) * 2.2f;
			float rain = nl_fract(wz * 0.08f + time * col_speed + nl_fract(std::sin(col_id * 78.233f) * 43758.5453f));
			float trail = std::pow(1.0f - rain, 4.0f);
			float head = nl_smooth(0.92f, 1.0f, 1.0f - rain);
			float scan = nl_fract(wz * 0.55f) >= 0.32f ? 1.0f : 0.0f;
			float col_mask = nl_smooth(0.18f, 0.38f, nl_fract((wx + wy * 0.5f) * 0.65f));
			NLVec3 mat_col = nl_mix(NLVec3(0.08f, 1.0f, 0.36f), chams, 0.38f);
			col = NLVec3(0.01f, 0.04f, 0.02f);
			col = nl_add(col, nl_mul(mat_col, trail * scan * col_mask * 1.35f * g));
			col = nl_add(col, nl_mul(NLVec3(0.85f, 1.0f, 0.92f), head * col_mask * 1.5f * g));
			col = nl_add(col, nl_mul(mat_col, std::pow(1.0f - ndotv, 2.6f) * 0.55f * g));
		}
		else if (mode == 8) col = nl_mul(chams, 0.08f + 0.06f * diff1);
		else if (mode == 9)
		{
			float xrim = std::pow(1.0f - ndotv, 3.0f);
			NLVec3 ghost_col = nl_mix(chams, NLVec3(0.92f, 0.97f, 1.0f), 0.62f);
			col = nl_add(nl_mul(chams, 0.025f), nl_mul(ghost_col, xrim * 2.5f * g));
		}
		else if (mode == 10)
		{
			NLVec3 R = nl_sub(N, nl_mul(N, 2.0f * nl_dot(N, V)));
			float ryv = R.y * 0.5f + 0.5f;
			float env = 0.25f + 0.75f * nl_smooth(0.10f, 0.92f, ryv) + std::exp(-std::pow((R.y - 0.1f) * 7.0f, 2.0f)) * 0.55f;
			NLVec3 deep_bronze(0.32f, 0.18f, 0.03f), gold_hi(1.0f, 0.78f, 0.24f);
			float s1 = std::pow(std::max(nl_dot(N, H), 0.0f), 64.0f);
			float s2 = std::pow(std::max(nl_dot(N, H), 0.0f), 12.0f);
			col = nl_add(nl_mix(deep_bronze, gold_hi, nl_sat(env * 0.75f + diff1 * 0.35f)), nl_mul(gold_hi, s2 * 0.35f));
			col = nl_add(col, nl_mul(NLVec3(1.0f, 0.96f, 0.78f), s1 * 1.15f * g));
		}
		else
		{
			NLVec3 amb = nl_mul(albedo, 0.36f + (0.54f - 0.36f) * hemi);
			NLVec3 key = nl_mulv(nl_mulv(albedo, NLVec3(1.02f, 1.00f, 0.96f)), NLVec3(diff1 * 0.72f, diff1 * 0.72f, diff1 * 0.72f));
			NLVec3 fill = nl_mulv(nl_mulv(albedo, NLVec3(0.92f, 0.94f, 1.00f)), NLVec3(diff3 * 0.24f, diff3 * 0.24f, diff3 * 0.24f));
			NLVec3 rim = nl_mul(nl_mix(albedo, NLVec3(1, 1, 1), 0.28f), fres * (is_light ? 0.10f : 0.16f) * (0.40f + 0.60f * diff2));
			col = nl_add(nl_add(nl_add(amb, key), fill), nl_add(rim, NLVec3(spec * 0.05f, spec * 0.05f, spec * 0.05f)));
		}
		if (xqz && mode != 0 && mode != 8)
		{
			float xqzRim = std::pow(1.0f - ndotv, 2.6f);
			float pulse = 0.90f + 0.10f * std::sin(time * 2.2f);
			col = nl_add(col, nl_mul(nl_mix(chams, NLVec3(0.66f, 0.90f, 1.0f), 0.40f), xqzRim * 0.38f * pulse * g));
		}
		if (mode != 0 && mode != 1)
		{
			col.x = std::pow(std::max(col.x, 0.0f), 0.94f);
			col.y = std::pow(std::max(col.y, 0.0f), 0.94f);
			col.z = std::pow(std::max(col.z, 0.0f), 0.94f);
		}
		int cr = (int)(nl_sat(col.x) * 255.0f + 0.5f);
		int cg = (int)(nl_sat(col.y) * 255.0f + 0.5f);
		int cb = (int)(nl_sat(col.z) * 255.0f + 0.5f);
		return IM_COL32(cr, cg, cb, 255);
	}

	// Rewritten Neverlose v4 Enemy ESP & Hardware Z-Buffered 3D Model Preview
	static void RenderNeverloseV4EspPreview(ImVec2 size, const NLPalette& p)
	{
		static float nl_pv_angle = 0.28f;     // Clean studio 3/4 stance
		static float nl_pv_vel = 0.0f;        // Drag inertia
		static bool nl_pv_auto = false;       // Optional slow turntable
		static bool nl_pv_show_ct = false;    // T vs CT preview team toggle
		static bool nl_pv_dragging = false;
		static float nl_pv_hp = 0.84f;        // Live interactive preview HP (0.01..1.0)
		static int nl_pv_pose = 0;            // 0: Idle, 1: Run, 2: Crouch, 3: T-Pose
		static float nl_pv_last_box[4] = { 0, 0, 0, 0 }; // Previous frame hit-test cache

		ImDrawList* dl = ImGui::GetWindowDrawList();
		ImFont* font = ImGui::GetFont();
		ImVec2 origin = ImGui::GetCursorScreenPos();

		// Uppercase eyebrow outside above card (matches ENEMY & MODEL & 3D FX)
		dl->AddText(ImVec2(origin.x + 12.0f, origin.y + 1.0f), p.text_faint, "PREVIEW");

		ImVec2 card_min(origin.x, origin.y + 18.0f);
		ImVec2 card_max(origin.x + size.x, origin.y + size.y);
		const float pose_h = 28.0f;
		const float bottom_h = 34.0f;
		const float ctrl_h = pose_h + bottom_h;
		const float pose_y = card_max.y - ctrl_h;
		const float bar_y = card_max.y - bottom_h;
		ImVec2 vp_min = card_min;
		ImVec2 vp_max(card_max.x, pose_y);
		float vp_w = vp_max.x - vp_min.x;
		float vp_h = vp_max.y - vp_min.y;

		// Card container
		dl->AddRectFilled(card_min, card_max, p.card, 13.0f);
		dl->AddRect(card_min, card_max, p.card_border, 13.0f, 0, 1.0f);
		dl->AddLine(ImVec2(card_min.x + 12.0f, pose_y), ImVec2(card_max.x - 12.0f, pose_y), p.divider, 1.0f);
		dl->AddLine(ImVec2(card_min.x + 12.0f, bar_y), ImVec2(card_max.x - 12.0f, bar_y), p.divider, 1.0f);

		ImGuiIO& io = ImGui::GetIO();
		ImRect vp_rect(vp_min, vp_max);
		bool in_top_switcher = (io.MousePos.y < vp_min.y + 40.0f);
		bool vp_hovered = vp_rect.Contains(io.MousePos) && !in_top_switcher && ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
		float dt = std::min(io.DeltaTime, 0.05f);

		// Capture mouse drags on the 3D preview canvas so rotating the model does not move the whole ImGui window
		{
			ImVec2 saved_cursor = ImGui::GetCursorScreenPos();
			const float canvas_top = vp_min.y + 40.0f;
			const float canvas_h = vp_max.y - canvas_top;
			if (vp_w > 1.0f && canvas_h > 1.0f)
			{
				ImGui::SetCursorScreenPos(ImVec2(vp_min.x, canvas_top));
				ImGui::PushID(0x4E4C5056);
				ImGui::InvisibleButton("##nlpv_rotate_canvas", ImVec2(vp_w, canvas_h), ImGuiButtonFlags_MouseButtonLeft);
				ImGui::PopID();
				ImGui::SetCursorScreenPos(saved_cursor);
			}
		}

		// Build interactive ESP hit rects from previous frame's tight box (always exact within 1 frame)
		float cx_mid = vp_min.x + vp_w * 0.5f;
		float cy_mid = vp_min.y + vp_h * 0.52f;
		ImVec2 hbox_min(nl_pv_last_box[0], nl_pv_last_box[1]);
		ImVec2 hbox_max(nl_pv_last_box[2], nl_pv_last_box[3]);
		if (hbox_max.x <= hbox_min.x)
		{
			hbox_min = ImVec2(cx_mid - 70.0f, cy_mid - 120.0f);
			hbox_max = ImVec2(cx_mid + 70.0f, cy_mid + 120.0f);
		}

		bool show_hp = sets->visuals.esp_bar[0];
		bool show_ap = sets->visuals.esp_bar[1];
		bool show_name = sets->visuals.esp_show[0];
		bool show_box = sets->visuals.esp_show[1];
		bool show_wpn = sets->visuals.esp_show[2];

		auto compute_esp_layout = [&](ImVec2 bmin, ImVec2 bmax, ImRect& hp_r, ImRect& hp_h, ImRect& ap_r, ImRect& ap_h,
		                              ImVec2& name_p, ImRect& name_h, ImVec2& wpn_p, ImRect& wpn_h, float& out_pad_r)
		{
			float pl = 4.0f, pr = 4.0f, pt = 4.0f, pb = 4.0f;
			float bcx = (bmin.x + bmax.x) * 0.5f;
			if (show_hp)
			{
				if (sets->visuals.health_bar_pos == 0)      { hp_r = ImRect(ImVec2(bmin.x - pl - 2.0f, bmin.y), ImVec2(bmin.x - pl, bmax.y)); pl += 6.0f; }
				else if (sets->visuals.health_bar_pos == 1) { hp_r = ImRect(ImVec2(bmax.x + pr, bmin.y), ImVec2(bmax.x + pr + 2.0f, bmax.y)); pr += 6.0f; }
				else if (sets->visuals.health_bar_pos == 2) { hp_r = ImRect(ImVec2(bmin.x, bmin.y - pt - 2.0f), ImVec2(bmax.x, bmin.y - pt)); pt += 6.0f; }
				else                                        { hp_r = ImRect(ImVec2(bmin.x, bmax.y + pb), ImVec2(bmax.x, bmax.y + pb + 2.0f)); pb += 6.0f; }
				hp_h = ImRect(ImVec2(hp_r.Min.x - 4.0f, hp_r.Min.y - 4.0f), ImVec2(hp_r.Max.x + 4.0f, hp_r.Max.y + 4.0f));
			}
			if (show_ap)
			{
				if (sets->visuals.armor_bar_pos == 0)      { ap_r = ImRect(ImVec2(bmin.x - pl - 2.0f, bmin.y), ImVec2(bmin.x - pl, bmax.y)); pl += 6.0f; }
				else if (sets->visuals.armor_bar_pos == 1) { ap_r = ImRect(ImVec2(bmax.x + pr, bmin.y), ImVec2(bmax.x + pr + 2.0f, bmax.y)); pr += 6.0f; }
				else if (sets->visuals.armor_bar_pos == 2) { ap_r = ImRect(ImVec2(bmin.x, bmin.y - pt - 2.0f), ImVec2(bmax.x, bmin.y - pt)); pt += 6.0f; }
				else                                       { ap_r = ImRect(ImVec2(bmin.x, bmax.y + pb), ImVec2(bmax.x, bmax.y + pb + 2.0f)); pb += 6.0f; }
				ap_h = ImRect(ImVec2(ap_r.Min.x - 4.0f, ap_r.Min.y - 4.0f), ImVec2(ap_r.Max.x + 4.0f, ap_r.Max.y + 4.0f));
			}
			// Reserve space for Neverlose bottom cyan ammo bar
			if (nl_esp_ammo_bar)
				pb += 6.0f;
			ImVec2 nsz = font->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, "Player");
			if (show_name)
			{
				if (sets->visuals.name_pos == 0)      { name_p = ImVec2(bcx - nsz.x * 0.5f, bmin.y - pt - nsz.y); pt += nsz.y + 3.0f; }
				else if (sets->visuals.name_pos == 1) { name_p = ImVec2(bcx - nsz.x * 0.5f, bmax.y + pb); pb += nsz.y + 3.0f; }
				else if (sets->visuals.name_pos == 2) { name_p = ImVec2(bmax.x + pr + 2.0f, bmin.y + 18.0f); }
				else                                  { name_p = ImVec2(bmin.x - pl - nsz.x - 2.0f, bmin.y + 18.0f); }
				name_h = ImRect(ImVec2(name_p.x - 3.0f, name_p.y - 2.0f), ImVec2(name_p.x + nsz.x + 3.0f, name_p.y + nsz.y + 2.0f));
			}
			ImVec2 wsz = font->CalcTextSizeA(10.0f, FLT_MAX, 0.0f, "AK-47");
			float icon_extra = nl_esp_wpn_icon ? 15.0f : 0.0f;
			if (show_wpn)
			{
				if (sets->visuals.weapon_pos == 0)      { wpn_p = ImVec2(bcx - wsz.x * 0.5f, bmin.y - pt - wsz.y); pt += wsz.y + icon_extra + 2.0f; }
				else if (sets->visuals.weapon_pos == 1) { wpn_p = ImVec2(bcx - wsz.x * 0.5f, bmax.y + pb + icon_extra); pb += wsz.y + icon_extra + 2.0f; }
				else if (sets->visuals.weapon_pos == 2) { wpn_p = ImVec2(bmax.x + pr + 2.0f, bmax.y - wsz.y - 2.0f); }
				else                                    { wpn_p = ImVec2(bmin.x - pl - wsz.x - 2.0f, bmax.y - wsz.y - 2.0f); }
				float hit_top = (nl_esp_wpn_icon && sets->visuals.weapon_pos == 1) ? (wpn_p.y - 15.0f) : (wpn_p.y - 2.0f);
				float hit_l = nl_esp_wpn_icon ? std::min(wpn_p.x - 3.0f, (sets->visuals.weapon_pos == 0 || sets->visuals.weapon_pos == 1) ? (bcx - 21.0f) : wpn_p.x - 3.0f) : (wpn_p.x - 3.0f);
				float hit_r = nl_esp_wpn_icon ? std::max(wpn_p.x + wsz.x + 3.0f, (sets->visuals.weapon_pos == 0 || sets->visuals.weapon_pos == 1) ? (bcx + 21.0f) : wpn_p.x + wsz.x + 3.0f) : (wpn_p.x + wsz.x + 3.0f);
				wpn_h = ImRect(ImVec2(hit_l, hit_top), ImVec2(hit_r, wpn_p.y + wsz.y + 2.0f));
			}
			out_pad_r = pr;
		};

		ImRect hp_rect, hp_hit, ap_rect, ap_hit, name_hit, wpn_hit;
		ImVec2 name_pos, wpn_pos;
		float pad_right = 4.0f;
		compute_esp_layout(hbox_min, hbox_max, hp_rect, hp_hit, ap_rect, ap_hit, name_pos, name_hit, wpn_pos, wpn_hit, pad_right);

		bool hov_name = show_name && vp_hovered && !nl_pv_dragging && name_hit.Contains(io.MousePos);
		bool hov_wpn  = show_wpn  && vp_hovered && !nl_pv_dragging && !hov_name && wpn_hit.Contains(io.MousePos);
		bool hov_hp   = show_hp   && vp_hovered && !nl_pv_dragging && !hov_name && !hov_wpn && hp_hit.Contains(io.MousePos);
		bool hov_ap   = show_ap   && vp_hovered && !nl_pv_dragging && !hov_name && !hov_wpn && !hov_hp && ap_hit.Contains(io.MousePos);
		bool hov_any_esp = hov_name || hov_wpn || hov_hp || hov_ap;

		bool click_l = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
		bool handled_click = false;
		if (hov_any_esp)
		{
			ImGui::SetTooltip("Click to move");
			if (click_l)
			{
				if (hov_name)    sets->visuals.name_pos = (sets->visuals.name_pos + 1) % 4;
				else if (hov_wpn) sets->visuals.weapon_pos = (sets->visuals.weapon_pos + 1) % 4;
				else if (hov_hp)  sets->visuals.health_bar_pos = (sets->visuals.health_bar_pos + 1) % 4;
				else if (hov_ap)  sets->visuals.armor_bar_pos = (sets->visuals.armor_bar_pos + 1) % 4;
				handled_click = true;
			}
		}

		// Update drag rotation & inertia BEFORE projecting this frame (zero lag)
		if (vp_hovered && !handled_click && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
		{
			nl_pv_angle = 0.28f;
			nl_pv_vel = 0.0f;
			nl_pv_dragging = false;
		}
		else if (vp_hovered && !handled_click && !hov_any_esp && click_l)
		{
			nl_pv_dragging = true;
			nl_pv_vel = 0.0f;
		}
		if (nl_pv_dragging)
		{
			if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
			{
				float dx = io.MouseDelta.x;
				nl_pv_angle += dx * 0.012f;
				nl_pv_vel = dx * 0.012f / std::max(dt, 0.008f);
			}
			else
			{
				nl_pv_dragging = false;
			}
		}
		else if (std::fabs(nl_pv_vel) > 0.005f)
		{
			nl_pv_angle += nl_pv_vel * dt;
			nl_pv_vel *= std::exp(-5.0f * dt);
		}
		else
		{
			nl_pv_vel = 0.0f;
			if (nl_pv_auto)
				nl_pv_angle += dt * 0.55f * ui_anim_speed;
		}

		float cos_a = std::cos(nl_pv_angle);
		float sin_a = std::sin(nl_pv_angle);

		// Evaluate real CS:S skeletal animation for this frame
		const float anim_time = (float)ImGui::GetTime() * ui_anim_speed;
		const bool show_wpn_3d = (nl_pv_pose != 3);
		PlayerAnim::Mat3x4 bone_world[PlayerAnim::kBoneCount];
		PlayerAnim::Mat3x4 bone_skin[PlayerAnim::kBoneCount];
		PlayerAnim::EvaluatePose(nl_pv_pose, anim_time, bone_world, bone_skin);

		// Compute dynamic tight 2D bounding box across skinned player body vertices
		float min_x = FLT_MAX, max_x = -FLT_MAX, min_y = FLT_MAX, max_y = -FLT_MAX;
		for (int i = 0; i < PlayerAnim::kPlayerVertCount; i += 6)
		{
			float sx, sy, sz, snx, sny, snz;
			PlayerAnim::SkinVertex(PlayerAnim::g_player_verts[i], bone_skin, sx, sy, sz, snx, sny, snz);
			ImVec2 sp = NLProject3D(sx, sy, sz, cos_a, sin_a, vp_min, vp_w, vp_h);
			if (sp.x < min_x) min_x = sp.x;
			if (sp.x > max_x) max_x = sp.x;
			if (sp.y < min_y) min_y = sp.y;
			if (sp.y > max_y) max_y = sp.y;
		}
		ImVec2 box_min(std::floor(min_x - 4.0f), std::floor(min_y - 3.0f));
		ImVec2 box_max(std::ceil(max_x + 4.0f), std::ceil(max_y + 3.0f));
		nl_pv_last_box[0] = box_min.x; nl_pv_last_box[1] = box_min.y;
		nl_pv_last_box[2] = box_max.x; nl_pv_last_box[3] = box_max.y;

		// Recompute exact overlay positions for THIS frame's tight box
		compute_esp_layout(box_min, box_max, hp_rect, hp_hit, ap_rect, ap_hit, name_pos, name_hit, wpn_pos, wpn_hit, pad_right);

		const float esp_alpha_mul = sets->visuals.enabled ? 1.0f : 0.28f;
		auto scale_a = [&](ImU32 col) -> ImU32 {
			ImU32 a = (ImU32)(((col >> IM_COL32_A_SHIFT) & 0xFF) * esp_alpha_mul);
			return (col & 0x00FFFFFF) | (a << IM_COL32_A_SHIFT);
		};
		const color& esp_c = nl_pv_show_ct ? sets->visuals.esp_ct : sets->visuals.esp_t;
		const color& chams_c = nl_pv_show_ct ? sets->visuals.chams_ct : sets->visuals.chams_t;
		ImU32 esp_col = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 255));

		// Clip everything inside upper card viewport
		dl->PushClipRect(ImVec2(vp_min.x + 1.0f, vp_min.y + 1.0f), ImVec2(vp_max.x - 1.0f, vp_max.y), true);

		// Studio spotlight stage backdrop (subtle vertical vignette + top-down beam + dual pedestal rings)
		ImU32 stg_top = p.is_light ? IM_COL32(255, 255, 255, 65) : IM_COL32(28, 36, 56, 70);
		ImU32 stg_bot = p.is_light ? IM_COL32(210, 218, 234, 85) : IM_COL32(8, 10, 16, 120);
		dl->AddRectFilledMultiColor(vp_min, vp_max, stg_top, stg_top, stg_bot, stg_bot);

		ImVec2 glow_c((box_min.x + box_max.x) * 0.5f, (box_min.y + box_max.y) * 0.44f);
		float glow_r = std::min(vp_w, vp_h) * 0.50f;
		ImU32 acc_rgb = p.accent & 0x00FFFFFF;
		dl->AddCircleFilled(ImVec2(glow_c.x, vp_min.y + 18.0f), glow_r * 0.95f, IM_COL32(255, 255, 255, p.is_light ? 26 : 10), 40);
		dl->AddCircleFilled(glow_c, glow_r * 1.18f, acc_rgb | ((ImU32)(p.is_light ? 6 : 12) << IM_COL32_A_SHIFT), 40);
		dl->AddCircleFilled(glow_c, glow_r * 0.72f, acc_rgb | ((ImU32)(p.is_light ? 8 : 18) << IM_COL32_A_SHIFT), 36);
		dl->AddCircleFilled(glow_c, glow_r * 0.36f, acc_rgb | ((ImU32)(p.is_light ? 12 : 24) << IM_COL32_A_SHIFT), 32);

		// Subtle 3D perspective studio pedestal rings + contact shadow (z = 0.0f)
		ImVec2 shadow_pts[32], ped_outer[40], ped_inner[36];
		for (int i = 0; i < 32; i++)
		{
			float a = (float)i * (6.2831853f / 32.0f);
			shadow_pts[i] = NLProject3D(std::cos(a) * 18.0f, std::sin(a) * 13.0f, 0.0f, cos_a, sin_a, vp_min, vp_w, vp_h);
		}
		for (int i = 0; i < 40; i++)
		{
			float a = (float)i * (6.2831853f / 40.0f);
			ped_outer[i] = NLProject3D(std::cos(a) * 32.0f, std::sin(a) * 26.0f, 0.0f, cos_a, sin_a, vp_min, vp_w, vp_h);
		}
		for (int i = 0; i < 36; i++)
		{
			float a = (float)i * (6.2831853f / 36.0f);
			ped_inner[i] = NLProject3D(std::cos(a) * 23.0f, std::sin(a) * 19.0f, 0.0f, cos_a, sin_a, vp_min, vp_w, vp_h);
		}
		dl->AddPolyline(ped_outer, 40, acc_rgb | ((ImU32)(p.is_light ? 48 : 42) << IM_COL32_A_SHIFT), ImDrawFlags_Closed, 1.0f);
		dl->AddPolyline(ped_inner, 36, acc_rgb | ((ImU32)(p.is_light ? 72 : 68) << IM_COL32_A_SHIFT), ImDrawFlags_Closed, 1.0f);
		for (int sp = 0; sp < 8; sp++)
		{
			float sa = (float)sp * (6.2831853f / 8.0f);
			ImVec2 p0 = NLProject3D(std::cos(sa) * 23.0f, std::sin(sa) * 19.0f, 0.0f, cos_a, sin_a, vp_min, vp_w, vp_h);
			ImVec2 p1 = NLProject3D(std::cos(sa) * 32.0f, std::sin(sa) * 26.0f, 0.0f, cos_a, sin_a, vp_min, vp_w, vp_h);
			dl->AddLine(p0, p1, acc_rgb | ((ImU32)(p.is_light ? 38 : 34) << IM_COL32_A_SHIFT), 1.0f);
		}
		dl->AddConvexPolyFilled(shadow_pts, 32, IM_COL32(0, 0, 0, p.is_light ? 48 : 118));

		// True 3D perspective Magic Circle on floor plane (4 distinct animated styles)
		if (sets->visuals.magic_circle)
		{
			static float rune_t = 0.0f;
			rune_t += dt * 0.90f;
			float rad = sets->visuals.magic_circle_size * 0.72f + 13.0f;
			const auto& mc = sets->visuals.magic_circle_color;
			ImU32 rc  = IM_COL32(mc.r, mc.g, mc.b, 235);
			ImU32 rc2 = IM_COL32(ImMin(255, mc.r + 50), ImMin(255, mc.g + 50), ImMin(255, mc.b + 50), 190);
			ImU32 rg  = IM_COL32(mc.r, mc.g, mc.b, 42);
			auto pf = [&](float ang, float rr, float z = 0.2f) {
				return NLProject3D(std::cos(ang) * rr, std::sin(ang) * rr, z, cos_a, sin_a, vp_min, vp_w, vp_h);
			};

			ImVec2 glow_ring[40], outer_ring[40];
			for (int i = 0; i < 40; i++)
			{
				float a = (float)i * (6.2831853f / 40.0f);
				glow_ring[i]  = pf(a, rad * 1.12f);
				outer_ring[i] = pf(a, rad);
			}
			dl->AddConvexPolyFilled(glow_ring, 40, rg);

			if (nl_circle_style == 1) // 1. Pentagram Seal (5-point glowing star + orbiting nodes + inner triangle)
			{
				dl->AddPolyline(outer_ring, 40, rc, ImDrawFlags_Closed, 1.9f);
				ImVec2 inner[36];
				for (int i = 0; i < 36; i++) inner[i] = pf((float)i * (6.2831853f / 36.0f), rad * 0.90f);
				dl->AddPolyline(inner, 36, rc2, ImDrawFlags_Closed, 1.0f);
				ImVec2 star[5];
				for (int k = 0; k < 5; k++) star[k] = pf(rune_t * 0.7f + k * (6.2831853f / 5.0f), rad * 0.89f);
				for (int k = 0; k < 5; k++)
				{
					dl->AddLine(star[k], star[(k + 2) % 5], rc, 1.55f);
					dl->AddCircleFilled(star[k], 2.5f, rc2, 10);
				}
				ImVec2 tri[3];
				for (int k = 0; k < 3; k++) tri[k] = pf(-rune_t * 1.1f + k * (6.2831853f / 3.0f), rad * 0.42f);
				dl->AddPolyline(tri, 3, rc2, ImDrawFlags_Closed, 1.2f);
			}
			else if (nl_circle_style == 2) // 2. Cyber Tech (counter-rotating segmented HUD arcs + target brackets + radar)
			{
				for (int seg = 0; seg < 6; seg++)
				{
					float a0 = rune_t * 0.9f + seg * (6.2831853f / 6.0f);
					ImVec2 arc[8];
					for (int j = 0; j < 8; j++) arc[j] = pf(a0 + j * 0.10f, rad);
					dl->AddPolyline(arc, 8, rc, 0, 2.0f);
				}
				for (int seg = 0; seg < 4; seg++)
				{
					float a0 = -rune_t * 1.4f + seg * (6.2831853f / 4.0f);
					ImVec2 arc[10];
					for (int j = 0; j < 10; j++) arc[j] = pf(a0 + j * 0.11f, rad * 0.72f);
					dl->AddPolyline(arc, 10, rc2, 0, 1.3f);
					ImVec2 b0 = pf(a0 + 0.5f, rad * 0.82f), b1 = pf(a0 + 0.5f, rad * 1.08f);
					dl->AddLine(b0, b1, rc, 1.6f);
				}
				ImVec2 c0 = pf(0.0f, 0.0f), sw = pf(rune_t * 2.2f, rad * 0.95f);
				dl->AddLine(c0, sw, rc2, 1.4f);
			}
			else if (nl_circle_style == 3) // 3. Celestial Lotus (12-petal blooming geometric lotus + outer dotted halo)
			{
				float bloom = 0.92f + 0.08f * std::sin(rune_t * 1.8f);
				for (int i = 0; i < 24; i++)
				{
					float a = rune_t * 0.45f + i * (6.2831853f / 24.0f);
					dl->AddCircleFilled(pf(a, rad * 1.02f), 1.4f, rc2, 8);
				}
				ImVec2 core_r[32];
				for (int i = 0; i < 32; i++) core_r[i] = pf((float)i * (6.2831853f / 32.0f), rad * 0.38f);
				dl->AddPolyline(core_r, 32, rc, ImDrawFlags_Closed, 1.2f);
				for (int p_i = 0; p_i < 12; p_i++)
				{
					float a = -rune_t * 0.55f + p_i * (6.2831853f / 12.0f);
					ImVec2 base_l = pf(a - 0.16f, rad * 0.40f);
					ImVec2 base_r = pf(a + 0.16f, rad * 0.40f);
					ImVec2 mid_l  = pf(a - 0.22f, rad * 0.68f * bloom);
					ImVec2 mid_r  = pf(a + 0.22f, rad * 0.68f * bloom);
					ImVec2 tip    = pf(a, rad * 0.94f * bloom);
					ImVec2 petal[5] = { base_l, mid_l, tip, mid_r, base_r };
					dl->AddPolyline(petal, 5, (p_i % 2 == 0) ? rc : rc2, 0, 1.25f);
				}
			}
			else // 0. Arcane Runes (double ring + octagram + 16 radial rune ticks)
			{
				ImVec2 inner_ring[32];
				for (int i = 0; i < 32; i++)
					inner_ring[i] = pf((float)i * (6.2831853f / 32.0f), rad * 0.68f);
				dl->AddPolyline(outer_ring, 40, rc, ImDrawFlags_Closed, 1.8f);
				dl->AddPolyline(inner_ring, 32, rc, ImDrawFlags_Closed, 1.2f);
				for (int r = 0; r < 16; r++)
				{
					float a = rune_t + (float)r * (6.2831853f / 16.0f);
					dl->AddLine(pf(a, rad), pf(a, rad * (r % 2 == 0 ? 0.84f : 0.90f)), rc, 1.2f);
				}
				ImVec2 oct[8];
				for (int s = 0; s < 8; s++)
					oct[s] = pf(-rune_t * 1.15f + (float)s * (6.2831853f / 8.0f), rad * 0.68f);
				for (int s = 0; s < 8; s++)
					dl->AddLine(oct[s], oct[(s + 2) % 8], rc2, 1.15f);
			}
		}

		// Hardware Z-buffered OpenGL 3.2 3D Model Render (smooth normals, 3-point lighting, zero seams)
		if (nl_model3d_fn)
		{
			Menu::NLModel3DParams mp = {};
			mp.x = vp_min.x; mp.y = vp_min.y; mp.w = vp_w; mp.h = vp_h;
			mp.yaw = nl_pv_angle;
			mp.chams_mode = sets->visuals.chams;
			mp.xqz = sets->visuals.chams_style[0];
			mp.chams_r = chams_c.r / 255.0f;
			mp.chams_g = chams_c.g / 255.0f;
			mp.chams_b = chams_c.b / 255.0f;
			mp.is_light = p.is_light;
			mp.wings_enabled = sets->visuals.energy_wings;
			mp.wings_size = sets->visuals.energy_wings_size;
			mp.wings_r = sets->visuals.energy_wings_color.r / 255.0f;
			mp.wings_g = sets->visuals.energy_wings_color.g / 255.0f;
			mp.wings_b = sets->visuals.energy_wings_color.b / 255.0f;
			mp.wings_time = nl_pv_angle * 2.0f + (float)ImGui::GetTime() * 1.6f;
			mp.head_acc = sets->visuals.head_accessory;
			mp.head_acc_size = sets->visuals.head_accessory_size;
			mp.head_acc_height = sets->visuals.head_accessory_height;
			mp.head_acc_r = sets->visuals.head_accessory_color.r / 255.0f;
			mp.head_acc_g = sets->visuals.head_accessory_color.g / 255.0f;
			mp.head_acc_b = sets->visuals.head_accessory_color.b / 255.0f;
			mp.pose = nl_pv_pose;
			mp.anim_time = anim_time;
			mp.show_weapon = show_wpn_3d;
			mp.chams_glow = nl_chams_glow;
			mp.weapon_chams = nl_wpn_chams;
			mp.wings_style = nl_wings_style;
			nl_model3d_fn(dl, mp);
		}
		else
		{
			// Software fallback: textured Gouraud-shaded CS:S player + AK-47 + wings + head accessories
			struct SW_Tri { ImVec2 p0, p1, p2; ImU32 c0, c1, c2; float d; };
			static std::vector<ImVec2> sw_pts(PlayerAnim::kPlayerVertCount);
			static std::vector<ImU32> sw_col(PlayerAnim::kPlayerVertCount);
			static std::vector<float> sw_dep(PlayerAnim::kPlayerVertCount);
			static std::vector<SW_Tri> sw_tris;

			const int chams_mode = sets->visuals.chams;
			const bool chams_xqz = sets->visuals.chams_style[0];
			const float glow_v = nl_chams_glow > 0.0f ? nl_chams_glow : 1.0f;
			const float model_time = nl_pv_angle * 2.0f + (float)ImGui::GetTime() * 1.6f;
			const NLVec3 chams_v3(chams_c.r / 255.0f, chams_c.g / 255.0f, chams_c.b / 255.0f);

			int ptw = 0, pth = 0;
			const std::vector<uint8_t>& ptex = NLGetPreviewTex(0, &ptw, &pth);
			sw_tris.clear();
			sw_tris.reserve((PlayerAnim::kPlayerIndexCount + PlayerAnim::kAk47IndexCount) / 3 + 1024);

			// 1. Skinned player body (real CS:S texture + smooth vertex lighting)
			for (int i = 0; i < PlayerAnim::kPlayerVertCount; i++)
			{
				const auto& sv = PlayerAnim::g_player_verts[i];
				float sx, sy, sz, snx, sny, snz;
				PlayerAnim::SkinVertex(sv, bone_skin, sx, sy, sz, snx, sny, snz);
				sw_pts[i] = NLProject3D(sx, sy, sz, cos_a, sin_a, vp_min, vp_w, vp_h);
				sw_dep[i] = sx * sin_a + sy * cos_a;
				sw_col[i] = NLShadePreviewVertex(sx, sy, sz, snx, sny, snz, sv.u, sv.v, true, &ptex, ptw, pth,
				                                 sv.r / 255.0f, sv.g / 255.0f, sv.b / 255.0f,
				                                 chams_mode, chams_xqz, chams_v3, p.is_light, glow_v, model_time, cos_a, sin_a);
			}
			for (int i = 0; i + 2 < PlayerAnim::kPlayerIndexCount; i += 3)
			{
				uint16_t i0 = PlayerAnim::g_player_indices[i];
				uint16_t i1 = PlayerAnim::g_player_indices[i + 1];
				uint16_t i2 = PlayerAnim::g_player_indices[i + 2];
				sw_tris.push_back({ sw_pts[i0], sw_pts[i1], sw_pts[i2], sw_col[i0], sw_col[i1], sw_col[i2],
				                    (sw_dep[i0] + sw_dep[i1] + sw_dep[i2]) / 3.0f });
			}

			// 2. Bonemerged AK-47
			if (show_wpn_3d)
			{
				int atw = 0, ath = 0;
				const std::vector<uint8_t>& atex = NLGetPreviewTex(1, &atw, &ath);
				static std::vector<ImVec2> wpn_pts(PlayerAnim::kAk47VertCount);
				static std::vector<ImU32> wpn_col(PlayerAnim::kAk47VertCount);
				static std::vector<float> wpn_dep(PlayerAnim::kAk47VertCount);
				const auto& wm = bone_world[PlayerAnim::kBoneWeapon];
				const int wmode = (nl_wpn_chams && chams_mode != 0) ? chams_mode : 0;
				const bool wxqz = (nl_wpn_chams && chams_mode != 0 && chams_xqz);
				for (int i = 0; i < PlayerAnim::kAk47VertCount; i++)
				{
					const auto& wv = PlayerAnim::g_ak47_verts[i];
					float wx, wy, wz, wnx, wny, wnz;
					PlayerAnim::TransformPoint(wm, wv.x, wv.y, wv.z, wx, wy, wz);
					PlayerAnim::TransformNormal(wm, wv.nx, wv.ny, wv.nz, wnx, wny, wnz);
					wpn_pts[i] = NLProject3D(wx, wy, wz, cos_a, sin_a, vp_min, vp_w, vp_h);
					wpn_dep[i] = wx * sin_a + wy * cos_a;
					wpn_col[i] = NLShadePreviewVertex(wx, wy, wz, wnx, wny, wnz, wv.u, wv.v, true, &atex, atw, ath,
					                                  wv.r / 255.0f, wv.g / 255.0f, wv.b / 255.0f,
					                                  wmode, wxqz, chams_v3, p.is_light, glow_v, model_time, cos_a, sin_a);
				}
				for (int i = 0; i + 2 < PlayerAnim::kAk47IndexCount; i += 3)
				{
					uint16_t i0 = PlayerAnim::g_ak47_indices[i];
					uint16_t i1 = PlayerAnim::g_ak47_indices[i + 1];
					uint16_t i2 = PlayerAnim::g_ak47_indices[i + 2];
					sw_tris.push_back({ wpn_pts[i0], wpn_pts[i1], wpn_pts[i2], wpn_col[i0], wpn_col[i1], wpn_col[i2],
					                    (wpn_dep[i0] + wpn_dep[i1] + wpn_dep[i2]) / 3.0f });
				}
			}

			auto sw_face = [&](float ax, float ay, float az, float bx, float by, float bz, float cx, float cy, float cz,
			                   float ox, float oy, float oz, float cr, float cg, float cb) -> SW_Tri
			{
				NLVec3 n = nl_norm(NLVec3((by - ay) * (cz - az) - (bz - az) * (cy - ay),
				                          (bz - az) * (cx - ax) - (bx - ax) * (cz - az),
				                          (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)));
				float x0 = ox + ax, y0 = oy + ay, z0 = oz + az;
				float x1 = ox + bx, y1 = oy + by, z1 = oz + bz;
				float x2 = ox + cx, y2 = oy + cy, z2 = oz + cz;
				ImVec2 p0 = NLProject3D(x0, y0, z0, cos_a, sin_a, vp_min, vp_w, vp_h);
				ImVec2 p1 = NLProject3D(x1, y1, z1, cos_a, sin_a, vp_min, vp_w, vp_h);
				ImVec2 p2 = NLProject3D(x2, y2, z2, cos_a, sin_a, vp_min, vp_w, vp_h);
				ImU32 c0 = NLShadePreviewVertex(x0, y0, z0, n.x, n.y, n.z, 0.0f, 0.0f, false, nullptr, 0, 0, cr, cg, cb,
				                                0, false, chams_v3, p.is_light, glow_v, model_time, cos_a, sin_a);
				ImU32 c1 = NLShadePreviewVertex(x1, y1, z1, n.x, n.y, n.z, 0.0f, 0.0f, false, nullptr, 0, 0, cr, cg, cb,
				                                0, false, chams_v3, p.is_light, glow_v, model_time, cos_a, sin_a);
				ImU32 c2 = NLShadePreviewVertex(x2, y2, z2, n.x, n.y, n.z, 0.0f, 0.0f, false, nullptr, 0, 0, cr, cg, cb,
				                                0, false, chams_v3, p.is_light, glow_v, model_time, cos_a, sin_a);
				return { p0, p1, p2, c0, c1, c2, ((x0 + x1 + x2) * sin_a + (y0 + y1 + y2) * cos_a) / 3.0f };
			};

			// 3. Procedural wings (4 styles)
			if (sets->visuals.energy_wings)
			{
				static std::vector<WingsMesh::Vertex3D> wv;
				static std::vector<WingsMesh::Triangle3D> wt;
				WingsMesh::GenerateWings(nl_wings_style, model_time, sets->visuals.energy_wings_size / 30.0f, wv, wt);
				float sx, sy, sz;
				PlayerAnim::TransformPoint(bone_world[PlayerAnim::kBoneSpine2], 0.0f, -5.0f, 0.0f, sx, sy, sz);
				const float wr = sets->visuals.energy_wings_color.r / 255.0f;
				const float wg = sets->visuals.energy_wings_color.g / 255.0f;
				const float wb = sets->visuals.energy_wings_color.b / 255.0f;
				for (size_t t = 0; t < wt.size(); t++)
				{
					const auto& a = wv[wt[t].i0];
					const auto& b = wv[wt[t].i1];
					const auto& c = wv[wt[t].i2];
					float cr, cg, cb;
					if (wt[t].color_override != 0)
					{
						uint32_t co = wt[t].color_override;
						cr = ((co >> 16) & 0xFF) / 255.0f; cg = ((co >> 8) & 0xFF) / 255.0f; cb = (co & 0xFF) / 255.0f;
					}
					else
					{
						float shade = 0.72f + 0.28f * a.u;
						cr = wr * shade; cg = wg * shade; cb = wb * shade;
					}
					sw_tris.push_back(sw_face(a.x, a.y, a.z, b.x, b.y, b.z, c.x, c.y, c.z, sx, sy, sz, cr, cg, cb));
				}
			}

			// 4. Procedural head accessories (8 styles)
			if (sets->visuals.head_accessory >= 1 && sets->visuals.head_accessory <= 8)
			{
				static std::vector<AccessoriesMesh::Vertex3D> av;
				static std::vector<AccessoriesMesh::Triangle3D> at;
				float hs = sets->visuals.head_accessory_size > 0.0f ? sets->visuals.head_accessory_size : 20.0f;
				float hh = sets->visuals.head_accessory_height > 0.0f ? sets->visuals.head_accessory_height : 10.0f;
				switch (sets->visuals.head_accessory)
				{
				case 1: AccessoriesMesh::GenerateNonLa(hs, hh, av, at); break;
				case 2: AccessoriesMesh::GenerateHalo(hs, hh, model_time, av, at); break;
				case 3: AccessoriesMesh::GenerateDevilHorns(hs, av, at); break;
				case 4: AccessoriesMesh::GenerateCrown(hs, hh, av, at); break;
				case 5: AccessoriesMesh::GenerateCatEars(hs, av, at); break;
				case 6: AccessoriesMesh::GenerateSamuraiKabuto(hs, hh, av, at); break;
				case 7: AccessoriesMesh::GenerateKitsuneMask(hs, hh, av, at); break;
				default: AccessoriesMesh::GenerateCyberVisor(hs, hh, av, at); break;
				}
				float hx, hy, hz;
				PlayerAnim::TransformPoint(bone_world[PlayerAnim::kBoneHead], 6.0f, 0.0f, 0.0f, hx, hy, hz);
				const float ar = sets->visuals.head_accessory_color.r / 255.0f;
				const float ag = sets->visuals.head_accessory_color.g / 255.0f;
				const float ab = sets->visuals.head_accessory_color.b / 255.0f;
				for (size_t t = 0; t < at.size(); t++)
				{
					const auto& a = av[at[t].i0];
					const auto& b = av[at[t].i1];
					const auto& c = av[at[t].i2];
					float cr = ar, cg = ag, cb = ab;
					if (at[t].color_override != 0)
					{
						uint32_t co = at[t].color_override;
						cr = ((co >> 16) & 0xFF) / 255.0f; cg = ((co >> 8) & 0xFF) / 255.0f; cb = (co & 0xFF) / 255.0f;
					}
					else if (sets->visuals.head_accessory == 3)
					{
						float u = a.u;
						cr = 0.12f + u * ar; cg = 0.08f + u * ag; cb = 0.10f + u * ab;
					}
					else if (sets->visuals.head_accessory == 2 || sets->visuals.head_accessory == 8)
					{
						cr = std::min(1.0f, cr * 1.18f + 0.12f);
						cg = std::min(1.0f, cg * 1.18f + 0.12f);
						cb = std::min(1.0f, cb * 1.18f + 0.12f);
					}
					sw_tris.push_back(sw_face(a.x, a.y, a.z, b.x, b.y, b.z, c.x, c.y, c.z, hx, hy, hz, cr, cg, cb));
				}
			}

			// Painter's algorithm (far -> near) and emit smooth per-vertex colored triangles
			std::sort(sw_tris.begin(), sw_tris.end(), [](const SW_Tri& a, const SW_Tri& b) { return a.d > b.d; });
			if (!sw_tris.empty())
			{
				dl->PrimReserve((int)sw_tris.size() * 3, (int)sw_tris.size() * 3);
				const ImVec2 uv_white = ImGui::GetFontTexUvWhitePixel();
				for (const auto& t : sw_tris)
				{
					const ImDrawIdx base = (ImDrawIdx)dl->_VtxCurrentIdx;
					dl->PrimWriteIdx(base);
					dl->PrimWriteIdx((ImDrawIdx)(base + 1));
					dl->PrimWriteIdx((ImDrawIdx)(base + 2));
					dl->PrimWriteVtx(t.p0, uv_white, t.c0);
					dl->PrimWriteVtx(t.p1, uv_white, t.c1);
					dl->PrimWriteVtx(t.p2, uv_white, t.c2);
				}
			}
		}

		// Subtle silk chin strap for Nón Lá (anchored to animated head bone)
		if (sets->visuals.head_accessory == 1)
		{
			float hx, hy, hz, cx, cy, cz;
			PlayerAnim::TransformPoint(bone_world[PlayerAnim::kBoneHead], 6.0f, 0.0f, 0.0f, hx, hy, hz);
			PlayerAnim::TransformPoint(bone_world[PlayerAnim::kBoneHead], -1.0f, 2.5f, 0.0f, cx, cy, cz);
			ImVec2 rim_l = NLProject3D(hx - 14.0f, hy, hz - 2.5f, cos_a, sin_a, vp_min, vp_w, vp_h);
			ImVec2 rim_r = NLProject3D(hx + 14.0f, hy, hz - 2.5f, cos_a, sin_a, vp_min, vp_w, vp_h);
			ImVec2 chin  = NLProject3D(cx, cy, cz, cos_a, sin_a, vp_min, vp_w, vp_h);
			ImU32 silk = IM_COL32(236, 68, 118, 225);
			dl->AddLine(rim_l, chin, silk, 1.5f);
			dl->AddLine(rim_r, chin, silk, 1.5f);
			dl->AddCircleFilled(chin, 2.0f, silk);
		}

		// Live animated 3D Skeleton (projected directly from evaluated CS:S bone_world matrices)
		if (sets->visuals.skeleton)
		{
			ImU32 sc = scale_a(IM_COL32(238, 244, 255, 175));
			ImU32 sb = scale_a(IM_COL32(0, 0, 0, 90));
			auto pj = [&](int bone_idx) {
				float bx, by, bz;
				PlayerAnim::BonePos(bone_world[bone_idx], bx, by, bz);
				return NLProject3D(bx, by, bz, cos_a, sin_a, vp_min, vp_w, vp_h);
			};
			auto bone = [&](ImVec2 a, ImVec2 b) {
				dl->AddLine(a, b, sb, 1.8f);
				dl->AddLine(a, b, sc, 1.0f);
			};
			ImVec2 head   = pj(PlayerAnim::kBoneHead);
			ImVec2 neck   = pj(PlayerAnim::kBoneNeck);
			ImVec2 chest  = pj(PlayerAnim::kBoneSpine2);
			ImVec2 pelvis = pj(PlayerAnim::kBonePelvis);
			ImVec2 l_sh   = pj(PlayerAnim::kBoneLUpperArm);
			ImVec2 r_sh   = pj(PlayerAnim::kBoneRUpperArm);
			ImVec2 l_el   = pj(PlayerAnim::kBoneLForearm);
			ImVec2 r_el   = pj(PlayerAnim::kBoneRForearm);
			ImVec2 l_hd   = pj(PlayerAnim::kBoneLHand);
			ImVec2 r_hd   = pj(PlayerAnim::kBoneRHand);
			ImVec2 l_hip  = pj(PlayerAnim::kBoneLThigh);
			ImVec2 r_hip  = pj(PlayerAnim::kBoneRThigh);
			ImVec2 l_kn   = pj(PlayerAnim::kBoneLCalf);
			ImVec2 r_kn   = pj(PlayerAnim::kBoneRCalf);
			ImVec2 l_ft   = pj(PlayerAnim::kBoneLFoot);
			ImVec2 r_ft   = pj(PlayerAnim::kBoneRFoot);

			bone(head, neck); bone(neck, chest); bone(chest, pelvis);
			bone(neck, l_sh); bone(l_sh, l_el); bone(l_el, l_hd);
			bone(neck, r_sh); bone(r_sh, r_el); bone(r_el, r_hd);
			bone(pelvis, l_hip); bone(l_hip, l_kn); bone(l_kn, l_ft);
			bone(pelvis, r_hip); bone(r_hip, r_kn); bone(r_kn, r_ft);

			// Crisp 3D head hitbox circle in 3D / Glass mode
			if (nl_esp_box_style == 2 || nl_esp_box_style == 3)
			{
				dl->AddCircle(head, 7.5f, scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 80)), 20, 1.8f);
				dl->AddCircle(head, 7.5f, scale_a(IM_COL32(255, 255, 255, 175)), 20, 1.0f);
			}
		}

		ImFont* f_esp = Menu::font_esp ? Menu::font_esp : font;
		ImFont* f_sm  = Menu::font_esp_small ? Menu::font_esp_small : font;
		const float f_esp_sz = f_esp->LegacySize * io.FontGlobalScale;
		const float f_sm_sz  = f_sm->LegacySize * io.FontGlobalScale;

		// Authentic Neverlose CS2 Enemy ESP Overlays
		// Styles: 0=Neverlose (razor-clean hairline 1px), 1=Corner, 2=3D, 3=Glass
		const bool is_glass = (nl_esp_box_style == 3);
		if (show_box)
		{
			ImU32 blk = scale_a(IM_COL32(0, 0, 0, 150));
			if (nl_esp_box_style == 0) // 0. Neverlose (hairline 1px + delicate outer dark line, no heavy inner black frame)
			{
				if (nl_esp_box_fill)
				{
					ImU32 f_top = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 13));
					ImU32 f_bot = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 0));
					dl->AddRectFilledMultiColor(box_min, box_max, f_top, f_top, f_bot, f_bot);
				}
				dl->AddRect(ImVec2(box_min.x - 1.0f, box_min.y - 1.0f), ImVec2(box_max.x + 1.0f, box_max.y + 1.0f), blk, 0.0f, 0, 1.0f);
				dl->AddRect(box_min, box_max, scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 210)), 0.0f, 0, 1.0f);
			}
			else if (nl_esp_box_style == 1) // 1. Cornered Neverlose L-corners
			{
				if (nl_esp_box_fill)
				{
					ImU32 f_top = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 14));
					ImU32 f_bot = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 0));
					dl->AddRectFilledMultiColor(box_min, box_max, f_top, f_top, f_bot, f_bot);
				}
				float cw = std::floor((box_max.x - box_min.x) * 0.24f);
				float ch = std::floor((box_max.y - box_min.y) * 0.20f);
				ImU32 c_col = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 220));
				auto corner = [&](ImVec2 c, float dx, float dy) {
					dl->AddLine(ImVec2(c.x, c.y), ImVec2(c.x + dx, c.y), blk, 2.5f);
					dl->AddLine(ImVec2(c.x, c.y), ImVec2(c.x, c.y + dy), blk, 2.5f);
					dl->AddLine(ImVec2(c.x, c.y), ImVec2(c.x + dx, c.y), c_col, 1.0f);
					dl->AddLine(ImVec2(c.x, c.y), ImVec2(c.x, c.y + dy), c_col, 1.0f);
				};
				corner(box_min, cw, ch);
				corner(ImVec2(box_max.x, box_min.y), -cw, ch);
				corner(ImVec2(box_min.x, box_max.y), cw, -ch);
				corner(box_max, -cw, -ch);
			}
			else if (nl_esp_box_style == 2) // 2. True Rotating 3D Perspective Bounding Box
			{
				const float bx = 24.0f, by = 12.0f, bz0 = 0.0f, bz1 = 78.0f;
				ImVec2 c3[8] = {
					NLProject3D(-bx, -by, bz0, cos_a, sin_a, vp_min, vp_w, vp_h),
					NLProject3D( bx, -by, bz0, cos_a, sin_a, vp_min, vp_w, vp_h),
					NLProject3D( bx,  by, bz0, cos_a, sin_a, vp_min, vp_w, vp_h),
					NLProject3D(-bx,  by, bz0, cos_a, sin_a, vp_min, vp_w, vp_h),
					NLProject3D(-bx, -by, bz1, cos_a, sin_a, vp_min, vp_w, vp_h),
					NLProject3D( bx, -by, bz1, cos_a, sin_a, vp_min, vp_w, vp_h),
					NLProject3D( bx,  by, bz1, cos_a, sin_a, vp_min, vp_w, vp_h),
					NLProject3D(-bx,  by, bz1, cos_a, sin_a, vp_min, vp_w, vp_h)
				};
				if (nl_esp_box_fill)
				{
					ImU32 side_f = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 14));
					ImVec2 bot_q[4] = { c3[0], c3[1], c3[2], c3[3] };
					ImVec2 top_q[4] = { c3[4], c3[5], c3[6], c3[7] };
					dl->AddConvexPolyFilled(bot_q, 4, side_f);
					dl->AddConvexPolyFilled(top_q, 4, side_f);
				}
				static const int edges[12][2] = {
					{0,1},{1,2},{2,3},{3,0},
					{4,5},{5,6},{6,7},{7,4},
					{0,4},{1,5},{2,6},{3,7}
				};
				ImU32 e_glow = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 50));
				for (const auto& e : edges)
				{
					dl->AddLine(c3[e[0]], c3[e[1]], e_glow, 2.4f);
					dl->AddLine(c3[e[0]], c3[e[1]], scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 215)), 1.0f);
				}
			}
			else // 3. Glass: rounded frosted box + soft outer glow + glowing brackets
			{
				if (nl_esp_box_fill)
				{
					ImU32 f_top = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 24));
					ImU32 f_bot = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 2));
					dl->AddRectFilledMultiColor(ImVec2(box_min.x + 1, box_min.y + 1), ImVec2(box_max.x - 1, box_max.y - 1), f_top, f_top, f_bot, f_bot);
				}
				dl->AddRect(ImVec2(box_min.x - 2.0f, box_min.y - 2.0f), ImVec2(box_max.x + 2.0f, box_max.y + 2.0f), scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 36)), 7.0f, 0, 2.0f);
				dl->AddRect(box_min, box_max, scale_a(IM_COL32(255, 255, 255, 38)), 6.0f, 0, 1.0f);
				const float bl = 12.0f;
				ImU32 brk_glow = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 80));
				ImU32 brk_core = scale_a(IM_COL32(ImMin(255, esp_c.r + 40), ImMin(255, esp_c.g + 40), ImMin(255, esp_c.b + 40), 245));
				auto brk = [&](ImVec2 c, float dx, float dy) {
					dl->AddLine(c, ImVec2(c.x + dx, c.y), brk_glow, 3.6f);
					dl->AddLine(c, ImVec2(c.x, c.y + dy), brk_glow, 3.6f);
					dl->AddLine(c, ImVec2(c.x + dx, c.y), brk_core, 1.5f);
					dl->AddLine(c, ImVec2(c.x, c.y + dy), brk_core, 1.5f);
				};
				brk(ImVec2(box_min.x, box_min.y), bl, bl);
				brk(ImVec2(box_max.x, box_min.y), -bl, bl);
				brk(ImVec2(box_min.x, box_max.y), bl, -bl);
				brk(ImVec2(box_max.x, box_max.y), -bl, -bl);
			}
		}

		// 2. Name (razor-sharp native font_esp with 4-way 1px outline)
		if (show_name)
		{
			if (is_glass)
			{
				const char* nm = "Obsidian";
				const char* dst = "14m";
				ImVec2 nsz = f_esp->CalcTextSizeA(f_esp_sz, FLT_MAX, 0.0f, nm);
				ImVec2 dsz = f_sm->CalcTextSizeA(f_sm_sz, FLT_MAX, 0.0f, dst);
				float pill_w = 18.0f + nsz.x + 6.0f + dsz.x + 8.0f;
				float pill_h = 19.0f;
				float px = (sets->visuals.name_pos == 0 || sets->visuals.name_pos == 1) ? ((box_min.x + box_max.x - pill_w) * 0.5f) : name_pos.x;
				float py = (sets->visuals.name_pos == 0) ? (name_pos.y - 6.0f) : ((sets->visuals.name_pos == 1) ? (name_pos.y + 2.0f) : (name_pos.y - 4.0f));
				ImVec2 pmin(px, py), pmax(px + pill_w, py + pill_h);
				ImU32 pbg = scale_a(p.is_light ? IM_COL32(246, 249, 255, 225) : IM_COL32(14, 18, 28, 215));
				ImU32 pbd = scale_a(hov_name ? p.accent : IM_COL32(esp_c.r, esp_c.g, esp_c.b, 110));
				dl->AddRectFilled(pmin, pmax, pbg, 5.5f);
				dl->AddRect(pmin, pmax, pbd, 5.5f, 0, 1.0f);
				dl->AddCircleFilled(ImVec2(pmin.x + 9.0f, pmin.y + pill_h * 0.5f), 2.8f, esp_col, 12);
				dl->AddText(f_esp, f_esp_sz, ImVec2(std::floor(pmin.x + 17.0f), std::floor(pmin.y + (pill_h - nsz.y) * 0.5f)), scale_a(p.text), nm);
				dl->AddText(f_sm, f_sm_sz, ImVec2(std::floor(pmin.x + 17.0f + nsz.x + 6.0f), std::floor(pmin.y + (pill_h - dsz.y) * 0.5f)), scale_a(p.text_dim), dst);
			}
			else
			{
				const char* nm = "Obsidian";
				ImVec2 nsz = f_esp->CalcTextSizeA(f_esp_sz, FLT_MAX, 0.0f, nm);
				float nx = (sets->visuals.name_pos == 0 || sets->visuals.name_pos == 1) ? ((box_min.x + box_max.x - nsz.x) * 0.5f) : name_pos.x;
				ImVec2 np(nx, name_pos.y);
				if (hov_name) dl->AddRect(name_hit.Min, name_hit.Max, p.accent, 3.0f, 0, 1.0f);
				NLDrawEspText(dl, f_esp, np, scale_a(IM_COL32(246, 249, 255, 248)), nm);
			}
		}

		// 3. Dynamic Neverlose Health Bar (#5CE67A -> #F0C644 -> #EC5252, crisp 1px dark outline)
		if (show_hp)
		{
			const float hp_pct = ImClamp(nl_pv_hp, 0.01f, 1.0f);
			const int hp_val = (int)std::round(hp_pct * 100.0f);
			char hp_buf[8];
			snprintf(hp_buf, sizeof(hp_buf), "%d", hp_val);

			ImU32 hp_col;
			if (hp_pct >= 0.5f)
			{
				float t = (1.0f - hp_pct) * 2.0f;
				hp_col = scale_a(NLLerpCol(IM_COL32(92, 230, 122, 255), IM_COL32(240, 198, 68, 255), t));
			}
			else
			{
				float t = (0.5f - hp_pct) * 2.0f;
				hp_col = scale_a(NLLerpCol(IM_COL32(240, 198, 68, 255), IM_COL32(236, 82, 82, 255), t));
			}
			ImU32 hp_top = hp_col;
			ImU32 hp_bot = scale_a(NLLerpCol(hp_col, IM_COL32(18, 22, 26, 255), 0.22f));
			float rad = is_glass ? 2.0f : 0.0f;

			if (is_glass)
				dl->AddRectFilled(ImVec2(hp_rect.Min.x - 2.0f, hp_rect.Min.y - 2.0f), ImVec2(hp_rect.Max.x + 2.0f, hp_rect.Max.y + 2.0f), (hp_col & 0x00FFFFFF) | (48u << IM_COL32_A_SHIFT), rad);
			dl->AddRectFilled(ImVec2(hp_rect.Min.x - 1.0f, hp_rect.Min.y - 1.0f), ImVec2(hp_rect.Max.x + 1.0f, hp_rect.Max.y + 1.0f), scale_a(IM_COL32(0, 0, 0, 175)), rad);
			dl->AddRectFilled(hp_rect.Min, hp_rect.Max, scale_a(IM_COL32(14, 16, 20, 185)), rad);

			if (sets->visuals.health_bar_pos == 0 || sets->visuals.health_bar_pos == 1)
			{
				float fh = (hp_rect.Max.y - hp_rect.Min.y) * hp_pct;
				ImVec2 fmin(hp_rect.Min.x, hp_rect.Max.y - fh);
				if (is_glass)
					dl->AddRectFilled(fmin, hp_rect.Max, hp_top, 2.0f);
				else
					dl->AddRectFilledMultiColor(fmin, hp_rect.Max, hp_top, hp_top, hp_bot, hp_bot);
				if (hp_val < 100)
				{
					ImVec2 hsz = f_sm->CalcTextSizeA(f_sm_sz, FLT_MAX, 0.0f, hp_buf);
					if (is_glass)
					{
						float bx = (sets->visuals.health_bar_pos == 0) ? (hp_rect.Min.x - hsz.x - 10.0f) : (hp_rect.Max.x + 4.0f);
						ImVec2 bmin(bx, fmin.y - 6.0f), bmax(bx + hsz.x + 6.0f, fmin.y + 7.0f);
						dl->AddRectFilled(bmin, bmax, scale_a(IM_COL32(14, 20, 22, 225)), 3.0f);
						dl->AddRect(bmin, bmax, scale_a((hp_col & 0x00FFFFFF) | (145u << IM_COL32_A_SHIFT)), 3.0f);
						dl->AddText(f_sm, f_sm_sz, ImVec2(std::floor(bmin.x + 3.0f), std::floor(bmin.y + (13.0f - hsz.y) * 0.5f)), scale_a(IM_COL32(246, 250, 255, 250)), hp_buf);
					}
					else if (sets->visuals.hp_text_style == 0)
					{
						float tx = (sets->visuals.health_bar_pos == 0) ? (hp_rect.Min.x - hsz.x - 4.0f) : (hp_rect.Max.x + 4.0f);
						NLDrawEspText(dl, f_sm, ImVec2(tx, fmin.y - hsz.y * 0.45f), scale_a(IM_COL32(248, 250, 255, 245)), hp_buf);
					}
					else if (sets->visuals.hp_text_style == 1)
						NLDrawEspText(dl, f_sm, ImVec2(hp_rect.Min.x + 1.0f - hsz.x * 0.48f, fmin.y - 1.0f), scale_a(IM_COL32(248, 250, 255, 245)), hp_buf);
					else
						NLDrawEspText(dl, f_sm, ImVec2(hp_rect.Min.x + 1.0f - hsz.x * 0.5f, hp_rect.Max.y + 2.0f), scale_a(IM_COL32(248, 250, 255, 240)), hp_buf);
				}
			}
			else
			{
				float fw = (hp_rect.Max.x - hp_rect.Min.x) * hp_pct;
				ImVec2 fmax(hp_rect.Min.x + fw, hp_rect.Max.y);
				dl->AddRectFilledMultiColor(hp_rect.Min, fmax, hp_top, hp_bot, hp_bot, hp_top);
				if (hp_val < 100 && sets->visuals.hp_text_style != 2)
				{
					ImVec2 hsz = f_sm->CalcTextSizeA(f_sm_sz, FLT_MAX, 0.0f, hp_buf);
					NLDrawEspText(dl, f_sm, ImVec2(fmax.x - hsz.x * 0.5f, hp_rect.Min.y - hsz.y - 2.0f), scale_a(IM_COL32(248, 250, 255, 245)), hp_buf);
				}
			}
			if (hov_hp) dl->AddRect(hp_hit.Min, hp_hit.Max, p.accent, 2.0f, 0, 1.0f);
		}

		// 4. Armor Bar (crisp 2px Neverlose blue gradient #48B4FF -> #2478FF)
		if (show_ap)
		{
			const float ap_pct = 0.92f;
			ImU32 ap_top = scale_a(IM_COL32(72, 180, 255, 255));
			ImU32 ap_bot = scale_a(IM_COL32(36, 120, 255, 255));
			float rad = is_glass ? 2.0f : 0.0f;
			dl->AddRectFilled(ImVec2(ap_rect.Min.x - 1.0f, ap_rect.Min.y - 1.0f), ImVec2(ap_rect.Max.x + 1.0f, ap_rect.Max.y + 1.0f), scale_a(IM_COL32(0, 0, 0, 175)), rad);
			dl->AddRectFilled(ap_rect.Min, ap_rect.Max, scale_a(IM_COL32(14, 18, 24, 185)), rad);
			if (sets->visuals.armor_bar_pos == 0 || sets->visuals.armor_bar_pos == 1)
			{
				float fh = (ap_rect.Max.y - ap_rect.Min.y) * ap_pct;
				if (is_glass) dl->AddRectFilled(ImVec2(ap_rect.Min.x, ap_rect.Max.y - fh), ap_rect.Max, ap_top, 2.0f);
				else          dl->AddRectFilledMultiColor(ImVec2(ap_rect.Min.x, ap_rect.Max.y - fh), ap_rect.Max, ap_top, ap_top, ap_bot, ap_bot);
			}
			else
			{
				float fw = (ap_rect.Max.x - ap_rect.Min.x) * ap_pct;
				dl->AddRectFilledMultiColor(ap_rect.Min, ImVec2(ap_rect.Min.x + fw, ap_rect.Max.y), ap_top, ap_bot, ap_bot, ap_top);
			}
			if (hov_ap) dl->AddRect(ap_hit.Min, ap_hit.Max, p.accent, 2.0f, 0, 1.0f);
		}

		// 4b. Iconic Neverlose Bottom Sky-Blue Ammo Bar (#4CB8FF)
		if (nl_esp_ammo_bar)
		{
			const float am_pct = 0.78f;
			float ay = box_max.y + 4.0f;
			if (show_hp && sets->visuals.health_bar_pos == 3) ay += 6.0f;
			if (show_ap && sets->visuals.armor_bar_pos == 3)  ay += 6.0f;
			ImVec2 amin(box_min.x, ay), amax(box_max.x, ay + 2.0f);
			float fw = (amax.x - amin.x) * am_pct;
			dl->AddRectFilled(ImVec2(amin.x - 1.0f, amin.y - 1.0f), ImVec2(amax.x + 1.0f, amax.y + 1.0f), scale_a(IM_COL32(0, 0, 0, 175)));
			dl->AddRectFilled(amin, amax, scale_a(IM_COL32(14, 18, 24, 185)));
			dl->AddRectFilledMultiColor(amin, ImVec2(amin.x + fw, amax.y), scale_a(IM_COL32(76, 184, 255, 255)), scale_a(IM_COL32(130, 226, 255, 255)), scale_a(IM_COL32(130, 226, 255, 255)), scale_a(IM_COL32(76, 184, 255, 255)));
		}

		// 5. Weapon (slim CS2-style vector AK-47 icon + native small uppercase label)
		if (show_wpn)
		{
			if (hov_wpn) dl->AddRect(wpn_hit.Min, wpn_hit.Max, p.accent, 3.0f, 0, 1.0f);
			const char* wt = "AK-47";
			ImVec2 wsz = f_sm->CalcTextSizeA(f_sm_sz, FLT_MAX, 0.0f, wt);
			ImVec2 wp_draw((sets->visuals.weapon_pos == 0 || sets->visuals.weapon_pos == 1) ? ((box_min.x + box_max.x - wsz.x) * 0.5f) : wpn_pos.x, wpn_pos.y);
			if (nl_esp_wpn_icon)
			{
				ImVec2 ic_c((box_min.x + box_max.x) * 0.5f, wp_draw.y - 7.0f);
				if (sets->visuals.weapon_pos == 2) ic_c = ImVec2(wp_draw.x + 15.0f, wp_draw.y - 7.0f);
				else if (sets->visuals.weapon_pos == 3) ic_c = ImVec2(wp_draw.x + 12.0f, wp_draw.y - 7.0f);
				NLDrawWeaponIconAK47(dl, ic_c, scale_a(IM_COL32(244, 247, 255, 245)), scale_a(IM_COL32(0, 0, 0, 180)));
			}
			NLDrawEspText(dl, f_sm, wp_draw, scale_a(IM_COL32(228, 234, 248, 240)), wt);
		}

		// 6. Authentic Neverlose Right-Side Flags (refined colors, 4-way 1px outline, 11px rhythm)
		float flag_x = box_max.x + pad_right + 4.0f;
		float flag_y = box_min.y;
		auto draw_flag = [&](const char* txt, ImU32 col) {
			if (is_glass)
			{
				ImVec2 tsz = f_sm->CalcTextSizeA(f_sm_sz, FLT_MAX, 0.0f, txt);
				float fw = 12.0f + tsz.x + 5.0f;
				float fh = 13.5f;
				ImVec2 fmin(flag_x, flag_y), fmax(flag_x + fw, flag_y + fh);
				dl->AddRectFilled(fmin, fmax, scale_a(p.is_light ? IM_COL32(245, 248, 255, 225) : IM_COL32(14, 18, 26, 210)), 4.0f);
				dl->AddRect(fmin, fmax, scale_a((col & 0x00FFFFFF) | (105u << IM_COL32_A_SHIFT)), 4.0f);
				dl->AddCircleFilled(ImVec2(fmin.x + 6.0f, fmin.y + fh * 0.5f), 2.0f, scale_a(col), 10);
				dl->AddText(f_sm, f_sm_sz, ImVec2(std::floor(fmin.x + 11.0f), std::floor(fmin.y + (fh - tsz.y) * 0.5f)), scale_a(p.text), txt);
				flag_y += fh + 3.0f;
			}
			else
			{
				NLDrawEspText(dl, f_sm, ImVec2(flag_x, flag_y), scale_a(col), txt);
				flag_y += 11.0f;
			}
		};
		draw_flag("$16000", IM_COL32(126, 224, 129, 245));
		if (sets->visuals.flag_hk)        draw_flag("HK",    IM_COL32(220, 228, 245, 240));
		if (sets->visuals.bomb_timer)     draw_flag("C4",    IM_COL32(255, 107, 99, 248));
		if (sets->visuals.flag_scoped)    draw_flag("ZOOM",  IM_COL32(88, 196, 255, 248));
		if (sets->visuals.flag_reloading) draw_flag("RLD",   IM_COL32(245, 200, 91, 245));
		if (sets->visuals.flag_flashed)   draw_flag("FLASH", IM_COL32(255, 120, 130, 245));

		// 7. Sleek Neverlose Double-Chevron OOF Arrows (left/right viewport edges)
		if (sets->visuals.offscreen_esp)
		{
			float sz = ImClamp(sets->visuals.oof_size * 0.62f, 7.0f, 14.0f);
			float oy = (vp_min.y + vp_max.y) * 0.5f;
			float lx = vp_min.x + 15.0f;
			float rx = vp_max.x - 15.0f;
			ImU32 oc = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 235));
			ImU32 og = scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 55));
			auto chevron = [&](float ax, float dir) {
				ImVec2 p0(ax, oy), p1(ax + dir * sz, oy - sz * 0.72f), p2(ax + dir * sz * 0.58f, oy), p3(ax + dir * sz, oy + sz * 0.72f);
				dl->AddTriangleFilled(p0, p1, p2, og);
				dl->AddTriangleFilled(p0, p2, p3, og);
				dl->AddQuadFilled(p0, p1, p2, p3, oc);
				ImVec2 q0(ax + dir * (sz * 0.78f), oy), q1(ax + dir * (sz * 1.38f), oy - sz * 0.45f), q2(ax + dir * (sz * 1.38f), oy + sz * 0.45f);
				dl->AddLine(q1, q0, scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 155)), 1.3f);
				dl->AddLine(q0, q2, scale_a(IM_COL32(esp_c.r, esp_c.g, esp_c.b, 155)), 1.3f);
			};
			chevron(lx, 1.0f);
			chevron(rx, -1.0f);
		}

		// Top compact 4-mode ESP Style Switcher (Neverlose | Corner | 3D | Glass)
		{
			static const char* style_tabs[4] = { "Neverlose", "Corner", "3D", "Glass" };
			const float st_w = std::min(284.0f, vp_w - 20.0f), st_h = 24.0f;
			const float tab_w = st_w / 4.0f;
			ImVec2 smin(vp_min.x + (vp_w - st_w) * 0.5f, vp_min.y + 10.0f);
			ImVec2 smax(smin.x + st_w, smin.y + st_h);
			dl->AddRectFilled(smin, smax, p.is_light ? IM_COL32(236, 240, 248, 225) : IM_COL32(12, 15, 22, 200), 7.0f);
			dl->AddRect(smin, smax, p.ctl_border, 7.0f);
			for (int i = 0; i < 4; i++)
			{
				ImVec2 tmin(smin.x + i * tab_w, smin.y);
				ImVec2 tmax(tmin.x + tab_w, smax.y);
				ImGui::SetCursorScreenPos(tmin);
				ImGui::PushID(400 + i);
				if (ImGui::InvisibleButton("##nl_esp_mode", ImVec2(tab_w, st_h)))
					nl_esp_box_style = i;
				bool thov = ImGui::IsItemHovered();
				ImGui::PopID();
				bool act = (nl_esp_box_style == i);
				if (act)
					dl->AddRectFilled(ImVec2(tmin.x + 2.0f, tmin.y + 2.0f), ImVec2(tmax.x - 2.0f, tmax.y - 2.0f), p.accent, 5.0f);
				else if (thov)
					dl->AddRectFilled(ImVec2(tmin.x + 2.0f, tmin.y + 2.0f), ImVec2(tmax.x - 2.0f, tmax.y - 2.0f), p.ctl_hover, 5.0f);
				ImVec2 tsz = font->CalcTextSizeA(10.0f, FLT_MAX, 0.0f, style_tabs[i]);
				dl->AddText(font, 10.0f, ImVec2(tmin.x + (tab_w - tsz.x) * 0.5f, tmin.y + (st_h - tsz.y) * 0.5f), act ? IM_COL32(250, 252, 255, 255) : p.text_ctl, style_tabs[i]);
			}
		}

		// Subtle custom-model tag top-left
		if (sets->visuals.enable_custom_model && sets->visuals.model_pack > 0 && sets->visuals.model_pack <= (int)ModelMgr::packs.size())
			dl->AddText(font, 10.5f, ImVec2(vp_min.x + 12.0f, vp_min.y + 10.0f), p.text_faint, ModelMgr::packs[sets->visuals.model_pack - 1].name.c_str());
		if (!sets->visuals.enabled)
		{
			const char* off_lbl = "ESP Disabled";
			ImVec2 osz = font->CalcTextSizeA(10.5f, FLT_MAX, 0.0f, off_lbl);
			dl->AddText(font, 10.5f, ImVec2(cx_mid - osz.x * 0.5f, vp_max.y - 22.0f), p.text_faint, off_lbl);
		}

		dl->PopClipRect();

		// Pose Switcher Strip (28px): Idle | Run | Crouch | T-Pose
		{
			static const char* pose_tabs[4] = { "Idle", "Run", "Crouch", "T-Pose" };
			const float ps_w = size.x - 18.0f;
			const float ps_h = 20.0f;
			const float ptab_w = ps_w / 4.0f;
			ImVec2 psmin(card_min.x + 9.0f, pose_y + (pose_h - ps_h) * 0.5f);
			ImVec2 psmax(psmin.x + ps_w, psmin.y + ps_h);
			dl->AddRectFilled(psmin, psmax, p.is_light ? IM_COL32(236, 240, 248, 225) : IM_COL32(12, 15, 22, 195), 6.0f);
			dl->AddRect(psmin, psmax, p.ctl_border, 6.0f);
			for (int i = 0; i < 4; i++)
			{
				ImVec2 tmin(psmin.x + i * ptab_w, psmin.y);
				ImVec2 tmax(tmin.x + ptab_w, psmax.y);
				ImGui::SetCursorScreenPos(tmin);
				ImGui::PushID(500 + i);
				if (ImGui::InvisibleButton("##nl_pose_mode", ImVec2(ptab_w, ps_h)))
					nl_pv_pose = i;
				bool thov = ImGui::IsItemHovered();
				ImGui::PopID();
				bool act = (nl_pv_pose == i);
				if (act)
					dl->AddRectFilled(ImVec2(tmin.x + 2.0f, tmin.y + 2.0f), ImVec2(tmax.x - 2.0f, tmax.y - 2.0f), p.accent, 4.5f);
				else if (thov)
					dl->AddRectFilled(ImVec2(tmin.x + 2.0f, tmin.y + 2.0f), ImVec2(tmax.x - 2.0f, tmax.y - 2.0f), p.ctl_hover, 4.5f);
				ImVec2 tsz = font->CalcTextSizeA(10.0f, FLT_MAX, 0.0f, pose_tabs[i]);
				dl->AddText(font, 10.0f, ImVec2(tmin.x + (ptab_w - tsz.x) * 0.5f, tmin.y + (ps_h - tsz.y) * 0.5f), act ? IM_COL32(250, 252, 255, 255) : p.text_ctl, pose_tabs[i]);
			}
		}

		// Minimal Bottom Control Strip (34px): left live HP slider | right C4, T/CT, Auto, Reset pills
		{
			const float sl_lbl_x = card_min.x + 10.0f;
			dl->AddText(font, 10.0f, ImVec2(sl_lbl_x, bar_y + 10.5f), p.text_faint, "HP");
			const float tr_x = sl_lbl_x + 20.0f;
			const float tr_w = 78.0f;
			const float tr_y = bar_y + 15.5f;
			ImGui::SetCursorScreenPos(ImVec2(tr_x - 3.0f, bar_y + 7.0f));
			ImGui::PushID("nlpv_hp_sl");
			ImGui::InvisibleButton("##hps", ImVec2(tr_w + 6.0f, 20.0f));
			bool hp_act = ImGui::IsItemActive();
			ImGui::PopID();
			if (hp_act)
				nl_pv_hp = ImClamp((io.MousePos.x - tr_x) / tr_w, 0.01f, 1.0f);
			ImU32 hp_scol = (nl_pv_hp >= 0.5f)
				? NLLerpCol(IM_COL32(120, 232, 82, 255), IM_COL32(245, 206, 56, 255), (1.0f - nl_pv_hp) * 2.0f)
				: NLLerpCol(IM_COL32(245, 206, 56, 255), IM_COL32(242, 72, 72, 255), (0.5f - nl_pv_hp) * 2.0f);
			dl->AddRectFilled(ImVec2(tr_x, tr_y), ImVec2(tr_x + tr_w, tr_y + 3.0f), p.rail_off, 2.0f);
			dl->AddRectFilled(ImVec2(tr_x, tr_y), ImVec2(tr_x + tr_w * nl_pv_hp, tr_y + 3.0f), hp_scol, 2.0f);
			dl->AddCircleFilled(ImVec2(tr_x + tr_w * nl_pv_hp, tr_y + 1.5f), 4.2f, IM_COL32(248, 250, 255, 255), 14);
			char hpb[8];
			snprintf(hpb, sizeof(hpb), "%d", (int)std::round(nl_pv_hp * 100.0f));
			dl->AddText(font, 10.0f, ImVec2(tr_x + tr_w + 6.0f, bar_y + 10.5f), p.text_ctl, hpb);
		}

		auto draw_pill = [&](float right_x, float w, const char* label, bool active, const char* id) -> bool {
			ImVec2 pmin(right_x - w, bar_y + 6.5f);
			ImVec2 pmax(right_x, bar_y + 27.5f);
			ImGui::SetCursorScreenPos(pmin);
			ImGui::PushID(id);
			bool clicked = ImGui::InvisibleButton("##nlpvpill", ImVec2(w, 21.0f));
			bool hov = ImGui::IsItemHovered();
			ImGui::PopID();
			dl->AddRectFilled(pmin, pmax, active ? (p.accent & 0x00FFFFFF) | (46u << IM_COL32_A_SHIFT) : (hov ? p.ctl_hover : p.ctl), 5.0f);
			dl->AddRect(pmin, pmax, active ? p.accent : (hov ? p.accent : p.ctl_border), 5.0f);
			ImVec2 lsz = font->CalcTextSizeA(10.0f, FLT_MAX, 0.0f, label);
			dl->AddText(font, 10.0f, ImVec2(pmin.x + (w - lsz.x) * 0.5f, pmin.y + (21.0f - lsz.y) * 0.5f), active ? p.accent_bright : p.text_ctl, label);
			return clicked;
		};

		float rx = card_max.x - 9.0f;
		if (draw_pill(rx, 38.0f, "Reset", false, "nlpv_reset")) { nl_pv_angle = 0.28f; nl_pv_vel = 0.0f; }
		rx -= 42.0f;
		if (draw_pill(rx, 34.0f, "Auto", nl_pv_auto, "nlpv_auto")) nl_pv_auto = !nl_pv_auto;
		rx -= 38.0f;
		if (draw_pill(rx, 24.0f, nl_pv_show_ct ? "CT" : "T", nl_pv_show_ct, "nlpv_team")) nl_pv_show_ct = !nl_pv_show_ct;
		rx -= 28.0f;
		if (draw_pill(rx, 26.0f, "C4", sets->visuals.bomb_timer, "nlpv_c4")) sets->visuals.bomb_timer = !sets->visuals.bomb_timer;

		// Reserve full card area safely in parent layout
		ImGui::SetCursorScreenPos(origin);
		ImGui::Dummy(size);
	}

	static void RenderNeverloseV4Layout()
	{
		// Page IDs matching Fdiue/neverlose-last: 0=Rage, 1=Legit, 2=Players, 3=World, 4=Models, 5=Misc
		static int nl_page = 2; // Start on Players so Obsidian's live ESP preview pops right away
		static bool nl_account_open = false;
		static bool nl_about_open = false;
		static bool nl_listening_menu_key = false;
		static char nl_toast[96] = "";
		static float nl_toast_t = 0.0f;
		static bool nl_binds_seeded = false;

		if (!nl_binds_seeded)
		{
			nl_binds_seeded = true;
			NLGetBind("NLG_Leg_Trigger", "Triggerbot", &sets->legit.trigger.bind);
			NLGetBind("NLG_Msc_SlowWalk", "Slow Walk", &sets->misc.slow_walk_bind);
			NLGetBind("NLG_Msc_FakeDuck", "Fake Duck", &sets->misc.fake_duck_bind);
			NLGetBind("NLG_Msc_FakeLag", "Fake Lag", &sets->misc.lag_spam);
			NLGetBind("NLG_Msc_Flash", "Flashlight Spam", &sets->misc.fl_spam);
			NLGetBind("NLG_Msc_CircleStrafe", "Circle Strafe", &sets->misc.circle_strafe_bind);
			NLGetBind("NLG_Msc_EdgeJump", "Edge Jump", &sets->misc.edge_jump_bind);
			NLGetBind("NLG_Msc_AutoPeek", "Auto Peek", &sets->misc.auto_peek_bind);
			NLGetBind("NLG_Rage_AA", "Disable AA", &sets->rage.aa_disable_bind);
		}

		// Sync Menu::is_binding_key so global shortcuts in preview_mac.cpp don't fire while binding
		Menu::is_binding_key = !nl_listening_bind_id.empty() || nl_listening_menu_key;

		// Capture new menu toggle key when listening inside MinhG popover
		if (nl_listening_menu_key)
		{
			int vk = NLCapturePressedVK();
			if (vk == -1)
			{
				nl_listening_menu_key = false;
			}
			else if (vk == -2)
			{
				Menu::menu_toggle_vk = 0x4D; // Reset to 'M'
				if (sets) sets->menu.menu_key = Menu::menu_toggle_vk;
				nl_listening_menu_key = false;
				snprintf(nl_toast, sizeof(nl_toast), "Menu key reset to M");
				nl_toast_t = 2.0f;
			}
			else if (vk > 0)
			{
				Menu::menu_toggle_vk = vk;
				if (sets) sets->menu.menu_key = vk; // in-game WndProc reads sets->menu.menu_key
				nl_listening_menu_key = false;
				snprintf(nl_toast, sizeof(nl_toast), "Menu key bound to %s", NLKeyName(vk));
				nl_toast_t = 2.0f;
			}
		}

		NLPalette p = GetNLPalette(nl_surface_mode);
		ui_accent_color = p.accent_v;

		const float shell_w = 820.0f;
		const float shell_h = 616.0f;
		const float sidebar_w = 166.0f;
		const float toolbar_h = 56.0f;

		ImVec2 ds = ImGui::GetIO().DisplaySize;
		ImVec2 init_pos(
			std::max(24.0f, (ds.x - shell_w - 248.0f) * 0.5f),
			std::max(54.0f, (ds.y - shell_h) * 0.5f + 14.0f)
		);
		ImGui::SetNextWindowPos(init_pos, ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(shell_w, shell_h), ImGuiCond_FirstUseEver);

		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_Text, p.text_v);
		ImGui::PushStyleColor(ImGuiCol_TextDisabled, p.dim_v);
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4((p.popup_bg & 0xFF) / 255.0f, ((p.popup_bg >> 8) & 0xFF) / 255.0f, ((p.popup_bg >> 16) & 0xFF) / 255.0f, 0.96f));
		ImGui::PushStyleColor(ImGuiCol_FrameBg, p.ctl_v);
		ImGui::PushStyleColor(ImGuiCol_Button, p.ctl_v);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4((p.ctl_hover & 0xFF) / 255.0f, ((p.ctl_hover >> 8) & 0xFF) / 255.0f, ((p.ctl_hover >> 16) & 0xFF) / 255.0f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4((p.selected & 0xFF) / 255.0f, ((p.selected >> 8) & 0xFF) / 255.0f, ((p.selected >> 16) & 0xFF) / 255.0f, 1.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));

		if (ImGui::Begin("OBSIDIAN - Neverlose v4###NLv4MainWnd", &show_menu, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
		{
			ImDrawList* dl = ImGui::GetWindowDrawList();
			ImVec2 wp = ImGui::GetWindowPos();
			ImVec2 ws = ImGui::GetWindowSize();

			// Multi-layer soft drop shadow (GPU-friendly fake ambient shadow)
			ImDrawList* bg_dl = ImGui::GetBackgroundDrawList();
			for (int s = 4; s >= 1; s--)
			{
				float pad = s * 5.0f;
				bg_dl->AddRectFilled(
					ImVec2(wp.x - pad, wp.y - pad + 6.0f),
					ImVec2(wp.x + ws.x + pad, wp.y + ws.y + pad + 6.0f),
					IM_COL32(0, 0, 0, p.is_light ? 12 : 24),
					14.0f + pad * 0.5f
				);
			}

			// Main shell background (frosted blur behind 14px rounded shell)
			if (nl_blur_fn)
				nl_blur_fn(dl, { wp.x, wp.y, ws.x, ws.y, 14.0f });
			ImU32 shell_fill = p.shell;
			if (!nl_blur_fn)
			{
				ImU32 a = (shell_fill >> IM_COL32_A_SHIFT) & 0xFF;
				if (a < 244) a = 244;
				shell_fill = (shell_fill & 0x00FFFFFF) | (a << IM_COL32_A_SHIFT);
			}
			dl->AddRectFilled(wp, ImVec2(wp.x + ws.x, wp.y + ws.y), shell_fill, 14.0f);
			// Sidebar (left 166px)
			dl->AddRectFilled(wp, ImVec2(wp.x + sidebar_w, wp.y + ws.y), p.sidebar, 14.0f, ImDrawFlags_RoundCornersLeft);
			dl->AddLine(ImVec2(wp.x + sidebar_w, wp.y), ImVec2(wp.x + sidebar_w, wp.y + ws.y), p.sidebar_line, 1.0f);
			// Toolbar (top 56px right of sidebar)
			dl->AddRectFilled(ImVec2(wp.x + sidebar_w + 1.0f, wp.y), ImVec2(wp.x + ws.x, wp.y + toolbar_h), p.toolbar, 14.0f, ImDrawFlags_RoundCornersTopRight);
			dl->AddLine(ImVec2(wp.x + sidebar_w, wp.y + toolbar_h), ImVec2(wp.x + ws.x, wp.y + toolbar_h), p.toolbar_line, 1.0f);
			// Outer hairline border
			dl->AddRect(wp, ImVec2(wp.x + ws.x, wp.y + ws.y), p.card_border, 14.0f, 0, 1.0f);

			// Sidebar 3D Faceted Obsidian Emblem + Brand Title
			ImFont* bf = Menu::font_brand_title ? Menu::font_brand_title : ImGui::GetFont();
			NLDrawObsidianLogo3D(dl, ImVec2(wp.x + 30.0f, wp.y + 28.0f), 14.5f, p);
			dl->AddText(bf, 15.5f, ImVec2(wp.x + 53.0f, wp.y + 13.0f), p.text, "Obsidian");
			dl->AddText(ImGui::GetFont(), 10.5f, ImVec2(wp.x + 53.0f, wp.y + 31.0f), p.text_faint, "CS:S v92");
			dl->AddLine(ImVec2(wp.x + 12.0f, wp.y + toolbar_h), ImVec2(wp.x + sidebar_w - 12.0f, wp.y + toolbar_h), p.divider, 1.0f);

			// Sidebar Navigation (Expandable Visuals -> Players / World)
			auto draw_nav = [&](int id, int icon_id, const char* label, float y, int target_page, bool selected, float indent = 0.0f)
			{
				ImVec2 np(wp.x + 9.0f + indent, wp.y + y);
				float nw = sidebar_w - 18.0f - indent;
				ImGui::SetCursorScreenPos(np);
				ImGui::PushID(100 + id);
				bool clicked = ImGui::InvisibleButton("##nlnav", ImVec2(nw, 30.0f));
				ImGuiID iid = ImGui::GetItemID();
				bool hov = ImGui::IsItemHovered();
				ImGui::PopID();
				if (clicked) nl_page = target_page;

				float r = NLMotion(iid ^ 0x7771u, selected ? 1.0f : (hov ? 0.52f : 0.0f), 18.0f);
				if (r > 0.01f)
					dl->AddRectFilled(np, ImVec2(np.x + nw, np.y + 30.0f), (p.selected & 0x00FFFFFF) | ((ImU32)(255.0f * r) << IM_COL32_A_SHIFT), 6.0f);
				NLDrawIcon(dl, icon_id, ImVec2(np.x + 14.0f, np.y + 15.0f), NLLerpCol(p.text_dim, p.accent, selected ? 1.0f : r * 0.6f));
				ImVec2 lsz = ImGui::CalcTextSize(label);
				dl->AddText(ImVec2(np.x + 29.0f, np.y + (30.0f - lsz.y) * 0.5f), NLLerpCol(p.text_dim, p.text, r), label);
			};

			dl->AddText(ImVec2(wp.x + 16.0f, wp.y + 68.0f), p.text_faint, "AIMBOT");
			draw_nav(0, 0, "Rage", 86.0f, 0, nl_page == 0);
			draw_nav(1, 1, "Legit", 120.0f, 1, nl_page == 1);

			dl->AddText(ImVec2(wp.x + 16.0f, wp.y + 164.0f), p.text_faint, "COMMON");
			bool visuals_open = (nl_page == 2 || nl_page == 3);
			draw_nav(2, 2, "Visuals", 182.0f, 2, visuals_open);

			float expand = NLMotion(ImGui::GetID("##nl_vis_exp"), visuals_open ? 1.0f : 0.0f, 16.0f);
			if (expand > 0.03f)
			{
				draw_nav(3, 3, "Players", 216.0f, 2, nl_page == 2, 14.0f);
				draw_nav(4, 4, "World", 250.0f, 3, nl_page == 3, 14.0f);
			}
			float shift = 68.0f * expand;
			draw_nav(5, 5, "Models", 216.0f + shift, 4, nl_page == 4);
			draw_nav(6, 6, "Miscellaneous", 250.0f + shift, 5, nl_page == 5);

			// Sidebar About Button (directly above MinhG account bar)
			ImVec2 abt_min(wp.x + 9.0f, wp.y + ws.y - 86.0f);
			ImVec2 abt_max(wp.x + sidebar_w - 9.0f, wp.y + ws.y - 56.0f);
			ImGui::SetCursorScreenPos(abt_min);
			if (ImGui::InvisibleButton("##nl_about", ImVec2(abt_max.x - abt_min.x, 30.0f)))
			{
				nl_about_open = !nl_about_open;
				if (nl_about_open) nl_account_open = false;
			}
			ImGuiID abt_id = ImGui::GetItemID();
			bool abt_hov = ImGui::IsItemHovered();
			float abt_r = NLMotion(abt_id ^ 0x4b17u, nl_about_open ? 1.0f : (abt_hov ? 0.52f : 0.0f), 18.0f);
			if (abt_r > 0.01f)
				dl->AddRectFilled(abt_min, abt_max, (p.selected & 0x00FFFFFF) | ((ImU32)(255.0f * abt_r) << IM_COL32_A_SHIFT), 6.0f);
			// Crisp vector circle-'i' info glyph
			ImVec2 ic_c(abt_min.x + 14.0f, abt_min.y + 15.0f);
			ImU32 ic_col = NLLerpCol(p.text_dim, p.accent, nl_about_open ? 1.0f : abt_r * 0.6f);
			dl->AddCircle(ic_c, 6.2f, ic_col, 18, 1.25f);
			dl->AddCircleFilled(ImVec2(ic_c.x, ic_c.y - 2.6f), 0.95f, ic_col, 10);
			dl->AddLine(ImVec2(ic_c.x, ic_c.y - 0.5f), ImVec2(ic_c.x, ic_c.y + 3.2f), ic_col, 1.3f);
			ImVec2 abt_lsz = ImGui::CalcTextSize("About");
			dl->AddText(ImVec2(abt_min.x + 29.0f, abt_min.y + (30.0f - abt_lsz.y) * 0.5f), NLLerpCol(p.text_dim, p.text, abt_r), "About");
			NLDrawChevron(dl, ImVec2(abt_max.x - 10.0f, abt_min.y + 15.0f), p.text_dim, false);
			dl->AddLine(ImVec2(wp.x + 12.0f, wp.y + ws.y - 53.0f), ImVec2(wp.x + sidebar_w - 12.0f, wp.y + ws.y - 53.0f), p.divider, 1.0f);

			// Sidebar Bottom Account Bar (click to toggle floating Account Popover)
			ImVec2 acc_min(wp.x + 9.0f, wp.y + ws.y - 49.0f);
			ImVec2 acc_max(wp.x + sidebar_w - 9.0f, wp.y + ws.y - 9.0f);
			ImGui::SetCursorScreenPos(acc_min);
			if (ImGui::InvisibleButton("##nl_account", ImVec2(acc_max.x - acc_min.x, 40.0f)))
			{
				nl_account_open = !nl_account_open;
				if (nl_account_open) nl_about_open = false;
			}
			bool acc_hov = ImGui::IsItemHovered();
			if (nl_account_open || acc_hov)
				dl->AddRectFilled(acc_min, acc_max, p.selected, 7.0f);
			dl->AddCircleFilled(ImVec2(acc_min.x + 19.0f, acc_min.y + 20.0f), 13.0f, p.badge_bg, 20);
			dl->AddCircle(ImVec2(acc_min.x + 19.0f, acc_min.y + 20.0f), 13.0f, p.accent, 20, 1.3f);
			ImVec2 mgsz = ImGui::CalcTextSize("MG");
			dl->AddText(ImVec2(acc_min.x + 19.0f - mgsz.x * 0.5f, acc_min.y + 20.0f - mgsz.y * 0.5f), p.badge_fg, "MG");
			dl->AddText(ImVec2(acc_min.x + 39.0f, acc_min.y + 5.0f), p.text, "MinhG");
			dl->AddText(ImVec2(acc_min.x + 39.0f, acc_min.y + 21.0f), p.text_faint, "Lifetime");
			NLDrawChevron(dl, ImVec2(acc_max.x - 10.0f, acc_min.y + 20.0f), p.text_dim, false);

			// Top Toolbar (Config Manager dropdown | Scope pill | Binds | Layout)
			static std::vector<std::string> nl_configs = { "default", "legit", "rage", "hvh" };
			static int nl_cfg_sel = 0;
			static char nl_cfg_new[32] = "";
			if (nl_cfg_sel < 0 || nl_cfg_sel >= (int)nl_configs.size()) nl_cfg_sel = 0;
			std::string active_cfg_label = nl_configs[nl_cfg_sel] + ".ini";

			ImVec2 cfg_min(wp.x + sidebar_w + 13.0f, wp.y + 13.0f);
			ImVec2 cfg_max(cfg_min.x + 156.0f, cfg_min.y + 30.0f);
			ImGui::SetCursorScreenPos(cfg_min);
			if (ImGui::InvisibleButton("##nl_cfg_btn", ImVec2(156.0f, 30.0f)))
				ImGui::OpenPopup("##NLConfigPopup");
			bool cfg_hov = ImGui::IsItemHovered();
			bool cfg_open = ImGui::IsPopupOpen("##NLConfigPopup");
			dl->AddRectFilled(cfg_min, cfg_max, cfg_open ? p.selected : p.card, 6.0f);
			dl->AddRect(cfg_min, cfg_max, (cfg_hov || cfg_open) ? p.accent : p.card_border, 6.0f);
			// Minimal floppy/config glyph
			dl->AddRect(ImVec2(cfg_min.x + 10.0f, cfg_min.y + 9.0f), ImVec2(cfg_min.x + 21.0f, cfg_min.y + 21.0f), p.text_ctl, 2.0f, 0, 1.3f);
			dl->AddRectFilled(ImVec2(cfg_min.x + 12.5f, cfg_min.y + 9.5f), ImVec2(cfg_min.x + 18.5f, cfg_min.y + 13.5f), p.text_ctl, 1.0f);
			dl->AddText(ImVec2(cfg_min.x + 30.0f, cfg_min.y + 7.5f), cfg_open ? p.text : p.text_ctl, active_cfg_label.c_str());
			NLDrawChevron(dl, ImVec2(cfg_max.x - 13.0f, cfg_min.y + 15.0f), p.text_dim, true);

			// Frosted-Glass Config Manager Dropdown (##NLConfigPopup)
			{
				const float cpop_w = 248.0f;
				ImGui::SetNextWindowPos(ImVec2(cfg_min.x, cfg_max.y + 6.0f), ImGuiCond_Always);
				ImGui::SetNextWindowSize(ImVec2(cpop_w, 0.0f), ImGuiCond_Always);
				ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0, 0, 0, 0));
				ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
				ImGui::PushStyleColor(ImGuiCol_Text, p.text_v);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
				ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 12.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
				if (ImGui::BeginPopup("##NLConfigPopup"))
				{
					ImDrawList* cdl = ImGui::GetWindowDrawList();
					ImVec2 cp = ImGui::GetWindowPos();
					const float list_h = (float)nl_configs.size() * 28.0f;
					const float cpop_h = 34.0f + list_h + 10.0f + 30.0f + 10.0f + 56.0f + 12.0f;
					NLDrawFrostedGlass(cdl, cp, ImVec2(cpop_w, cpop_h), 12.0f, p.popup_bg, p.popup_border, p.is_light);

					// Header
					cdl->AddText(ImGui::GetFont(), 10.0f, ImVec2(cp.x + 14.0f, cp.y + 11.0f), p.text_faint, "CONFIGS");
					ImVec2 ac_sz = ImGui::GetFont()->CalcTextSizeA(10.0f, FLT_MAX, 0.0f, active_cfg_label.c_str());
					cdl->AddText(ImGui::GetFont(), 10.0f, ImVec2(cp.x + cpop_w - 14.0f - ac_sz.x, cp.y + 11.0f), p.accent_bright, active_cfg_label.c_str());
					cdl->AddLine(ImVec2(cp.x + 12.0f, cp.y + 30.0f), ImVec2(cp.x + cpop_w - 12.0f, cp.y + 30.0f), p.divider, 1.0f);

					// Config slot list
					float cy = cp.y + 34.0f;
					for (int i = 0; i < (int)nl_configs.size(); i++)
					{
						std::string row_lbl = nl_configs[i] + ".ini";
						ImVec2 rmin(cp.x + 8.0f, cy + 1.0f), rmax(cp.x + cpop_w - 8.0f, cy + 27.0f);
						ImGui::SetCursorScreenPos(rmin);
						ImGui::PushID(1200 + i);
						if (ImGui::InvisibleButton("##nl_cfg_row", ImVec2(cpop_w - 16.0f, 26.0f)))
							nl_cfg_sel = i;
						bool rhov = ImGui::IsItemHovered();
						ImGui::PopID();
						bool rsel = (i == nl_cfg_sel);
						if (rsel) cdl->AddRectFilled(rmin, rmax, p.selected, 6.0f);
						else if (rhov) cdl->AddRectFilled(rmin, rmax, p.ctl_hover, 6.0f);
						if (rsel) cdl->AddCircleFilled(ImVec2(rmin.x + 11.0f, (rmin.y + rmax.y) * 0.5f), 2.8f, p.accent, 12);
						cdl->AddText(ImVec2(rmin.x + (rsel ? 21.0f : 11.0f), rmin.y + 5.5f), rsel ? p.text : p.text_row, row_lbl.c_str());
						cy += 28.0f;
					}

					// Create new config input + '+' button
					cy += 6.0f;
					cdl->AddLine(ImVec2(cp.x + 12.0f, cy - 2.0f), ImVec2(cp.x + cpop_w - 12.0f, cy - 2.0f), p.divider, 1.0f);
					cy += 4.0f;
					ImGui::SetCursorScreenPos(ImVec2(cp.x + 12.0f, cy + 3.0f));
					ImGui::SetNextItemWidth(cpop_w - 60.0f);
					ImGui::PushStyleColor(ImGuiCol_FrameBg, p.ctl_v);
					ImGui::PushStyleColor(ImGuiCol_Border, p.border_v);
					ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
					ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.5f));
					ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
					bool enter_add = ImGui::InputTextWithHint("##nl_new_cfg", "New config name...", nl_cfg_new, sizeof(nl_cfg_new), ImGuiInputTextFlags_EnterReturnsTrue);
					ImGui::PopStyleVar(3);
					ImGui::PopStyleColor(2);
					ImGui::SetCursorScreenPos(ImVec2(cp.x + cpop_w - 40.0f, cy + 3.0f));
					bool click_add = ImGui::Button("+##nl_cfg_add", ImVec2(28.0f, 23.0f));
					if (enter_add || click_add)
					{
						std::string clean;
						for (const char* s = nl_cfg_new; *s; ++s)
							if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '_' || *s == '-')
								clean.push_back(*s);
						if (!clean.empty())
						{
							auto it = std::find(nl_configs.begin(), nl_configs.end(), clean);
							if (it == nl_configs.end())
							{
								nl_configs.push_back(clean);
								nl_cfg_sel = (int)nl_configs.size() - 1;
							}
							else
							{
								nl_cfg_sel = (int)(it - nl_configs.begin());
							}
							configs::write(clean);
							snprintf(nl_toast, sizeof(nl_toast), "Created %s.ini", clean.c_str());
							nl_toast_t = 2.0f;
							nl_cfg_new[0] = '\0';
						}
					}

					// 2x2 Action buttons: Load | Save / Reset | Delete
					cy += 36.0f;
					const float bw2 = (cpop_w - 30.0f) * 0.5f;
					auto cfg_act_btn = [&](float bx, float by, const char* lbl, bool accent_style) -> bool {
						ImVec2 bmin(bx, by), bmax(bx + bw2, by + 24.0f);
						ImGui::SetCursorScreenPos(bmin);
						ImGui::PushID(lbl);
						bool c = ImGui::InvisibleButton("##nlcfgact", ImVec2(bw2, 24.0f));
						bool h = ImGui::IsItemHovered();
						ImGui::PopID();
						ImU32 bgc = accent_style ? (h ? p.accent_bright : p.accent) : (h ? p.ctl_hover : p.ctl);
						cdl->AddRectFilled(bmin, bmax, bgc, 6.0f);
						if (!accent_style) cdl->AddRect(bmin, bmax, h ? p.accent : p.ctl_border, 6.0f);
						ImVec2 lsz = ImGui::CalcTextSize(lbl);
						cdl->AddText(ImVec2(bmin.x + (bw2 - lsz.x) * 0.5f, bmin.y + (24.0f - lsz.y) * 0.5f),
							accent_style ? IM_COL32(250, 252, 255, 255) : p.text_row, lbl);
						return c;
					};
					if (cfg_act_btn(cp.x + 12.0f, cy, "Load", true))
					{
						configs::parse(nl_configs[nl_cfg_sel]);
						snprintf(nl_toast, sizeof(nl_toast), "Loaded %s.ini", nl_configs[nl_cfg_sel].c_str());
						nl_toast_t = 2.0f;
					}
					if (cfg_act_btn(cp.x + 18.0f + bw2, cy, "Save", false))
					{
						configs::write(nl_configs[nl_cfg_sel]);
						snprintf(nl_toast, sizeof(nl_toast), "Saved %s.ini", nl_configs[nl_cfg_sel].c_str());
						nl_toast_t = 2.0f;
					}
					if (cfg_act_btn(cp.x + 12.0f, cy + 30.0f, "Reset", false))
					{
						configs::on_inject();
						if (sets)
						{
							sets->visuals.enabled = true;
							sets->visuals.esp_show[0] = sets->visuals.esp_show[1] = sets->visuals.esp_show[2] = true;
							sets->visuals.esp_bar[0] = true;
							sets->visuals.esp_bar[1] = false;
							sets->visuals.chams = 0;
						}
						snprintf(nl_toast, sizeof(nl_toast), "Reset %s.ini", nl_configs[nl_cfg_sel].c_str());
						nl_toast_t = 2.0f;
					}
					if (cfg_act_btn(cp.x + 18.0f + bw2, cy + 30.0f, "Delete", false))
					{
						if (nl_cfg_sel > 0)
						{
							std::string del_name = nl_configs[nl_cfg_sel];
							nl_configs.erase(nl_configs.begin() + nl_cfg_sel);
							nl_cfg_sel = 0;
							snprintf(nl_toast, sizeof(nl_toast), "Deleted %s.ini", del_name.c_str());
							nl_toast_t = 2.0f;
						}
						else
						{
							snprintf(nl_toast, sizeof(nl_toast), "Cannot delete default.ini");
							nl_toast_t = 2.0f;
						}
					}

					ImGui::SetCursorScreenPos(ImVec2(cp.x, cp.y + cpop_h));
					ImGui::Dummy(ImVec2(cpop_w, 0.0f));
					ImGui::EndPopup();
				}
				ImGui::PopStyleVar(3);
				ImGui::PopStyleColor(3);
			}

			// Scope / Page pill
			static const char* page_names[] = { "Rage", "Legit", "Players", "World", "Models", "Misc" };
			ImVec2 sc_min(cfg_max.x + 10.0f, cfg_min.y);
			ImVec2 sc_max(sc_min.x + 86.0f, sc_min.y + 30.0f);
			dl->AddRectFilled(sc_min, sc_max, p.card, 6.0f);
			dl->AddRect(sc_min, sc_max, p.card_border, 6.0f);
			ImVec2 pnsz = ImGui::CalcTextSize(page_names[nl_page]);
			dl->AddText(ImVec2(sc_min.x + (86.0f - pnsz.x) * 0.5f, sc_min.y + 7.5f), p.text_ctl, page_names[nl_page]);

			// Right side: Binds button | Gamesense switch button (Theme & Colors moved inside MinhG!)
			float rx = wp.x + ws.x - 14.0f;
			rx -= 92.0f;
			ImGui::SetCursorScreenPos(ImVec2(rx, wp.y + 13.0f));
			if (ImGui::InvisibleButton("##NLNextLayout", ImVec2(92.0f, 30.0f)))
				current_layout = LAYOUT_GAMESENSE;
			bool nh = ImGui::IsItemHovered();
			dl->AddRectFilled(ImVec2(rx, wp.y + 13.0f), ImVec2(rx + 92.0f, wp.y + 43.0f), p.card, 6.0f);
			dl->AddRect(ImVec2(rx, wp.y + 13.0f), ImVec2(rx + 92.0f, wp.y + 43.0f), nh ? p.accent : p.card_border, 6.0f);
			ImVec2 nsz = ImGui::CalcTextSize("Gamesense");
			dl->AddText(ImVec2(rx + (92.0f - nsz.x) * 0.5f, wp.y + 28.0f - nsz.y * 0.5f), p.text_ctl, "Gamesense");

			int active_bind_count = 0;
			for (const auto& bid : nl_bind_order)
			{
				const NLBindEntry& be = nl_bind_map[bid];
				if (NLBindKey(be) > 0 || be.mode == 2) active_bind_count++;
			}
			char bbtn[32];
			if (active_bind_count > 0) snprintf(bbtn, sizeof(bbtn), "Binds (%d)", active_bind_count);
			else snprintf(bbtn, sizeof(bbtn), "Binds");
			float bbw = (active_bind_count > 0) ? 80.0f : 60.0f;
			rx -= (bbw + 8.0f);
			ImGui::SetCursorScreenPos(ImVec2(rx, wp.y + 13.0f));
			if (ImGui::InvisibleButton("##NLBindsToggle", ImVec2(bbw, 30.0f)))
				nl_show_binds_hud = !nl_show_binds_hud;
			bool bhv = ImGui::IsItemHovered();
			dl->AddRectFilled(ImVec2(rx, wp.y + 13.0f), ImVec2(rx + bbw, wp.y + 43.0f), nl_show_binds_hud ? p.selected : p.card, 6.0f);
			dl->AddRect(ImVec2(rx, wp.y + 13.0f), ImVec2(rx + bbw, wp.y + 43.0f), (bhv || nl_show_binds_hud) ? p.accent : p.card_border, 6.0f);
			ImVec2 bbsz = ImGui::CalcTextSize(bbtn);
			dl->AddText(ImVec2(rx + (bbw - bbsz.x) * 0.5f, wp.y + 28.0f - bbsz.y * 0.5f), nl_show_binds_hud ? p.accent_bright : p.text_ctl, bbtn);

			// Content Body (Two Columns matching Fdiue/neverlose-last)
			float bx = sidebar_w + 13.0f;
			float by = toolbar_h + 14.0f;
			float bw = ws.x - sidebar_w - 26.0f;
			float bh = ws.y - toolbar_h - 24.0f;
			float gap = 12.0f;
			float half = (bw - gap) * 0.5f;

			ImGui::SetCursorPos(ImVec2(bx, by));
			ImGui::BeginChild("##nl_content_scroll", ImVec2(bw, bh), false, ImGuiWindowFlags_None);
			ImVec2 origin = ImGui::GetCursorScreenPos();

			if (nl_page == 0) // Rage (4 cards matching neverlose-last)
			{
				static const char* baim_modes[] = { "Default", "Prefer", "Force" };
				static const char* pitch_opts[] = { "Off", "Down (89)", "Up (-89)", "Zero (0)" };
				static const char* yaw_opts[] = { "Off", "Backward", "Spinbot", "Jitter", "Sideways", "At Target", "Away", "Random Jitter" };
				static const char* resolver_opts[] = { "Off", "Last Angle", "Bruteforce", "Auto" };
				static const char* spin_opts[] = { "Max-Speed", "Stepped" };

				ImGui::BeginGroup();
				NLBeginCard("##nl_rage_main", "MAIN", p, half, 9);
				NLToggleRow("Enabled", &sets->rage.enabled, p, nullptr, "NLG_Rage_Enabled");
				NLToggleRow("Magic Bullet", &sets->rage.magic_bullet, p, nullptr, "NLG_Rage_Magic");
				NLToggleRow("Silent Aim", &sets->rage.silent, p, nullptr, "NLG_Rage_Silent");
				NLToggleRow("Automatic Fire", &sets->rage.autoshoot, p, nullptr, "NLG_Rage_AutoFire");
				NLToggleRow("Aim Through Walls", &sets->rage.autowall, p, nullptr, "NLG_Rage_Autowall");
				NLComboRow("Resolver", &sets->rage.resolver_mode, resolver_opts, 4, p);
				NLToggleRow("Per Weapon", &sets->rage.per_weapon, p);
				NLToggleRow("Threat Priority", &sets->rage.threat_priority, p);
				NLToggleRow("Lethal Aim", &sets->rage.lethal_aim, p);
				if (NLBeginGearPopup("NLG_Rage_Enabled", "Ragebot", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Rage_Magic", "Magic Bullet", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Rage_Silent", "Silent Aim", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Rage_AutoFire", "Automatic Fire", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Rage_Autowall", "Aim Through Walls", p)) NLEndGearPopup();
				NLEndCard();
				ImGui::Dummy(ImVec2(0, 12.0f));
				NLBeginCard("##nl_rage_sel", "SELECTION", p, half, 9);
				NLToggleRow("Head Hitbox", &sets->rage.hitbox[0], p);
				NLToggleRow("Chest", &sets->rage.hitbox[1], p, nullptr, "NLG_Rage_BodyHit");
				NLComboRow("Body Aim", &sets->rage.body_aim_mode, baim_modes, 3, p, "NLG_Rage_Baim");
				NLSliderFloatRow("Hit Chance", &sets->rage.hitchance, 0.0f, 100.0f, "%.0f%%", p);
				NLSliderFloatRow("Min Damage", &sets->rage.min_damage_visible, 1.0f, 100.0f, "%.0fhp", p, "NLG_Rage_MinDmg");
				NLSliderFloatRow("Wall Damage", &sets->rage.min_damage_autowall, 1.0f, 100.0f, "%.0fhp", p);
				NLSliderFloatRow("Multipoint", &sets->rage.multipoint, 0.0f, 100.0f, "%.0f%%", p);
				NLToggleRow("Safe Point", &sets->rage.safe_point, p);
				NLToggleRow("Wallbang Lethal", &sets->rage.wallbang_lethal, p);
				if (NLBeginGearPopup("NLG_Rage_BodyHit", "Extra Body Hitboxes", p, false))
				{
					NLPopupToggle("Stomach", &sets->rage.hitbox[2], p);
					NLPopupToggle("Arms", &sets->rage.hitbox[3], p);
					NLPopupToggle("Legs", &sets->rage.hitbox[4], p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Rage_Baim", "Force Body Aim", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Rage_MinDmg", "Min Damage Override", p)) NLEndGearPopup();
				NLEndCard();
				ImGui::EndGroup();

				ImGui::SameLine(0, gap);

				ImGui::BeginGroup();
				NLBeginCard("##nl_rage_oth", "ACCURACY", p, half, 4);
				NLToggleRow("No Recoil", &sets->rage.no_recoil, p, nullptr, "NLG_Rage_NoRecoil");
				NLToggleRow("No Spread", &sets->rage.no_spread, p, nullptr, "NLG_Rage_NoSpread");
				NLToggleRow("Auto Stop", &sets->rage.autostop, p, nullptr, "NLG_Rage_AutoStop");
				NLToggleRow("Auto Scope", &sets->rage.autoscope, p, nullptr, "NLG_Rage_AutoScope");
				if (NLBeginGearPopup("NLG_Rage_NoRecoil", "No Recoil", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Rage_NoSpread", "No Spread", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Rage_AutoStop", "Auto Stop", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Rage_AutoScope", "Auto Scope", p)) NLEndGearPopup();
				NLEndCard();
				ImGui::Dummy(ImVec2(0, 12.0f));
				NLBeginCard("##nl_rage_aa", "ANTI-AIM", p, half, 6);
				NLToggleRow("Enabled", &sets->rage.anti_aim, p, nullptr, "NLG_Rage_AA", &sets->rage.aa_disable_bind);
				NLComboRow("Pitch", &sets->rage.pitch_aa, pitch_opts, 4, p);
				NLComboRow("Yaw", &sets->rage.yaw_aa, yaw_opts, 8, p);
				NLToggleRow("Spinbot", &sets->rage.spinbot, p, nullptr, "NLG_Rage_Spin");
				NLComboRow("Spin Mode", &sets->rage.spin_mode, spin_opts, 2, p);
				NLSliderFloatRow("Spin Speed", &sets->rage.spin_speed, 5.0f, 1440.0f, "%.0fd/s", p);
				if (NLBeginGearPopup("NLG_Rage_AA", "Anti-Aim", p, true, &sets->rage.aa_disable_bind))
				{
					NLPopupDivider(p);
					NLPopupToggle("Random Jitter Amp", &sets->rage.aa_jitter_random, p);
					NLPopupToggle("Resolver Arrow", &sets->rage.resolver_arrow, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Rage_Spin", "Spinbot", p)) NLEndGearPopup();
				NLEndCard();
				ImGui::EndGroup();
			}
			else if (nl_page == 1) // Legit
			{
				static const char* aim_usage_opts[] = { "Always", "On Key Hold", "On Attack" };
				static const char* fov_sel_opts[] = { "Static", "Dynamic", "Distance" };
				static const char* silent_opts[] = { "Off (Visible)", "Client (Visible)", "Server (Silent)", "pSilent" };

				ImGui::BeginGroup();
				NLBeginCard("##nl_leg_main", "MAIN", p, half, 2);
				NLToggleRow("Enabled", &sets->legit.enabled, p, nullptr, "NLG_Leg_Enabled");
				NLComboRow("Silent Mode", &sets->legit.aim.silent_mode, silent_opts, 4, p);
				if (NLBeginGearPopup("NLG_Leg_Enabled", "Legitbot", p))
				{
					NLPopupDivider(p);
					NLPopupCombo("Aim Usage", &sets->legit.aim.aim_usage, aim_usage_opts, 3, p);
					NLEndGearPopup();
				}
				NLEndCard();
				ImGui::Dummy(ImVec2(0, 12.0f));
				static const char* smooth_curve_opts[] = { "Linear", "Fast Start", "Slow Start" };
				NLBeginCard("##nl_leg_aim", "AIMBOT", p, half, 9);
				NLSliderFloatRow("Field of View", &sets->legit.aim.fov, 0.5f, 25.0f, "%.1f°", p, "NLG_Leg_Fov");
				NLSliderFloatRow("Smooth X", &sets->legit.aim.smooth[0], 1.0f, 100.0f, "%.0f", p, "NLG_Leg_Smooth");
				NLSliderFloatRow("RCS Pitch", &sets->legit.aim.rcs[0], 0.0f, 2.0f, "%.1fx", p, "NLG_Leg_RCS");
				NLToggleRow("Ignore Flashed", &sets->legit.aim.disable_flashed, p, nullptr, "NLG_Leg_Cond");
				NLToggleRow("Draw FOV", &sets->legit.aim.draw_fov, p, &sets->visuals.fov_circle_color, "NLG_Leg_DrawFov");
				NLToggleRow("Standalone RCS", &sets->legit.aim.standalone_rcs, p, nullptr, "NLG_Leg_StandaloneRCS");
				NLToggleRow("Sticky Aim", &sets->legit.aim.sticky_aim, p);
				NLToggleRow("Per Weapon", &sets->legit.aim.per_weapon, p, nullptr, "NLG_Leg_PerWpn");
				NLToggleRow("Auto Stop", &sets->legit.aim.auto_stop, p);
				if (NLBeginGearPopup("NLG_Leg_Fov", "FOV Options", p, false))
				{
					NLPopupCombo("FOV Mode", &sets->legit.aim.fov_selection, fov_sel_opts, 3, p);
					NLPopupToggle("First Bullet Split", &sets->legit.aim.use_first_bullet_settings, p);
					NLPopupSliderFloat("Spray FOV", &sets->legit.aim.other_fov, 0.5f, 25.0f, "%.1f°", p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Leg_Smooth", "Smoothing & Humanize", p, false))
				{
					NLPopupSliderFloat("Smooth Y", &sets->legit.aim.smooth[1], 1.0f, 100.0f, "%.0f", p);
					NLPopupSliderFloat("Spray Smooth", &sets->legit.aim.other_smooth[0], 1.0f, 100.0f, "%.0f", p);
					NLPopupSliderFloat("Humanize X", &sets->legit.aim.humanize[0], 0.0f, 10.0f, "%.1f", p);
					NLPopupSliderFloat("Humanize Y", &sets->legit.aim.humanize[1], 0.0f, 10.0f, "%.1f", p);
					NLPopupCombo("Smooth Curve", &sets->legit.aim.smooth_curve, smooth_curve_opts, 3, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Leg_PerWpn", "Per Weapon & Reaction", p, false))
				{
					NLPopupSliderFloat("Reaction Time", &sets->legit.aim.reaction_time, 0.0f, 0.5f, "%.2fs", p);
					NLPopupToggle("Auto Scope", &sets->legit.aim.auto_scope, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Leg_RCS", "Recoil & Delays", p, false))
				{
					NLPopupToggle("Enable RCS", &sets->legit.aim.enable_rcs, p);
					NLPopupSliderFloat("RCS Yaw", &sets->legit.aim.rcs[1], 0.0f, 2.0f, "%.1fx", p);
					NLPopupSliderFloat("Kill Delay", &sets->legit.aim.kill_delay, 0.0f, 2.0f, "%.2fs", p);
					NLPopupSliderFloat("Shot Delay", &sets->legit.aim.shot_delay, 0.0f, 1.0f, "%.2fs", p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Leg_Cond", "Disable Conditions", p, false))
				{
					NLPopupToggle("Ignore Smoke", &sets->legit.aim.disable_in_smoke, p);
					NLPopupToggle("Ignore In Jump", &sets->legit.aim.disable_in_jump, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Leg_DrawFov", "Draw FOV", p))
				{
					NLPopupDivider(p);
					NLPopupColor("FOV Color", sets->visuals.fov_circle_color, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Leg_StandaloneRCS", "Standalone RCS", p))
				{
					NLPopupDivider(p);
					NLPopupSliderFloat("RCS Yaw", &sets->legit.aim.rcs[1], 0.0f, 2.0f, "%.1fx", p);
					NLEndGearPopup();
				}
				NLEndCard();
				ImGui::EndGroup();

				ImGui::SameLine(0, gap);

				ImGui::BeginGroup();
				NLBeginCard("##nl_leg_trg", "TRIGGERBOT", p, half, 3);
				NLToggleRow("Enabled", &sets->legit.trigger._enabled, p, nullptr, "NLG_Leg_Trigger", &sets->legit.trigger.bind);
				NLSliderFloatRow("Delay", &sets->legit.trigger.delay, 0.0f, 0.25f, "%.2fs", p);
				NLToggleRow("Head Only", &sets->legit.trigger.hitbox[0], p);
				if (NLBeginGearPopup("NLG_Leg_Trigger", "Triggerbot", p, true, &sets->legit.trigger.bind))
				{
					NLPopupDivider(p);
					NLPopupToggle("Chest", &sets->legit.trigger.hitbox[1], p);
					NLPopupToggle("Stomach", &sets->legit.trigger.hitbox[2], p);
					NLPopupSliderFloat("Reaction", &sets->legit.trigger.reaction_time, 0.0f, 0.5f, "%.2fs", p);
					NLPopupSliderFloat("Delay Jitter", &sets->legit.trigger.delay_jitter, 0.0f, 0.3f, "%.2fs", p);
					NLPopupToggle("Scope Only", &sets->legit.trigger.scope_only, p);
					NLPopupToggle("Auto Scope", &sets->legit.trigger.auto_scope, p);
					NLEndGearPopup();
				}
				NLEndCard();
				ImGui::Dummy(ImVec2(0, 12.0f));
				static const char* bt_select_opts[] = { "Closest FOV", "Max Damage", "Lethal First", "Hitchance" };
				NLBeginCard("##nl_leg_bt", "BACKTRACK & MELEE", p, half, 8);
				NLToggleRow("Backtrack", &sets->legit.backtrack.enabled, p, nullptr, "NLG_Leg_BT");
				NLSliderIntRow("BT Ticks", &sets->legit.backtrack.ticks, 1, 32, "%dt", p);
				NLComboRow("BT Select", &sets->legit.backtrack.select_mode, bt_select_opts, 4, p);
				NLToggleRow("BT HUD", &sets->legit.backtrack.show_hud, p);
				NLToggleRow("BT Head", &sets->legit.backtrack.hitbox[0], p);
				NLToggleRow("BT Stomach", &sets->legit.backtrack.hitbox[2], p);
				NLToggleRow("Knife Bot", &sets->legit.knifebot, p, nullptr, "NLG_Leg_Knife");
				NLToggleRow("Auto Crouch", &sets->legit.aim.auto_crouch, p, nullptr, "NLG_Leg_AutoCrouch");
				if (NLBeginGearPopup("NLG_Leg_BT", "Backtrack", p))
				{
					NLPopupDivider(p);
					NLPopupToggle("Chest", &sets->legit.backtrack.hitbox[1], p);
					NLPopupSliderInt("Max Ticks", &sets->legit.backtrack.ticks, 1, 32, "%d", p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Leg_Knife", "Knife Bot", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Leg_AutoCrouch", "Auto Crouch", p))
				{
					NLPopupDivider(p);
					NLPopupToggle("Predicted Pos", &sets->legit.aim.predicted_position, p);
					NLEndGearPopup();
				}
				NLEndCard();
				ImGui::EndGroup();
			}
			else if (nl_page == 2) // Players + Live ESP Preview
			{
				const float left_w = 296.0f;
				const float pv_w = bw - left_w - gap;
				static const char* chams_opts[] = { "Off", "Flat", "Textured", "Glass", "Glow Overlay", "Metallic", "Pearlescent", "Pulse Energy", "Hologram", "Cyber Grid" };
				static const char* head_acc[] = { "None", "Rice Hat", "Halo", "Horns", "Crown", "Cat Ears" };
				static const char* bar_pos_opts[] = { "Left", "Right", "Top", "Bottom" };
				static const char* txt_pos_opts[] = { "Top", "Bottom", "Right", "Left" };
				static const char* hp_txt_opts[] = { "Next to Bar", "Inside Bar", "Bottom Text" };

				ImVec2 pl_col_start = ImGui::GetCursorScreenPos();
				ImGui::BeginGroup();
				NLBeginCard("##nl_pl_esp", "ENEMY", p, left_w, 7);
				NLToggleRow("Enabled", &sets->visuals.enabled, p, nullptr, "NLG_Pl_Enabled");
				NLToggleRow("Bounding Box", &sets->visuals.esp_show[1], p, &sets->visuals.esp_t, "NLG_Pl_Box");
				NLToggleRow("Name", &sets->visuals.esp_show[0], p, nullptr, "NLG_Pl_Name");
				NLToggleRow("Health Bar", &sets->visuals.esp_bar[0], p, nullptr, "NLG_Pl_HP");
				NLToggleRow("Armor Bar", &sets->visuals.esp_bar[1], p, nullptr, "NLG_Pl_Armor");
				NLToggleRow("Weapon", &sets->visuals.esp_show[2], p, nullptr, "NLG_Pl_Weapon");
				NLToggleRow("Skeleton", &sets->visuals.skeleton, p, nullptr, "NLG_Pl_Skeleton");
				if (NLBeginGearPopup("NLG_Pl_Enabled", "Player ESP", p))
				{
					NLPopupDivider(p);
					NLPopupToggle("Draw Teammates", &sets->visuals.friends, p);
					NLPopupToggle("Self ESP (Draw Local)", &sets->visuals.esp_local, p);
					NLPopupToggle("Distance Fade", &sets->visuals.fade, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Pl_Box", "Bounding Box", p))
				{
					static const char* box_styles[] = { "Neverlose", "Corner", "3D", "Glass" };
					NLPopupDivider(p);
					NLPopupCombo("Box Style", &nl_esp_box_style, box_styles, 4, p);
					NLPopupToggle("Gradient Fill", &nl_esp_box_fill, p);
					NLPopupColor("T Color", sets->visuals.esp_t, p);
					NLPopupColor("CT Color", sets->visuals.esp_ct, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Pl_Name", "Name Tag", p, false))
				{
					NLPopupCombo("Position", &sets->visuals.name_pos, txt_pos_opts, 4, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Pl_HP", "Health Bar", p, false))
				{
					NLPopupCombo("Position", &sets->visuals.health_bar_pos, bar_pos_opts, 4, p);
					NLPopupCombo("Text Style", &sets->visuals.hp_text_style, hp_txt_opts, 3, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Pl_Armor", "Armor Bar", p, false))
				{
					NLPopupCombo("Position", &sets->visuals.armor_bar_pos, bar_pos_opts, 4, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Pl_Weapon", "Weapon Label", p, false))
				{
					NLPopupCombo("Position", &sets->visuals.weapon_pos, txt_pos_opts, 4, p);
					NLPopupToggle("Weapon Icon", &nl_esp_wpn_icon, p);
					NLPopupToggle("Ammo Bar", &nl_esp_ammo_bar, p);
					NLPopupToggle("Defuser If Needed", &sets->visuals.defuser_only_if_need, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Pl_Skeleton", "Skeleton & Flags", p))
				{
					NLPopupDivider(p);
					NLPopupToggle("Helmet / Kevlar", &sets->visuals.flag_hk, p);
					NLPopupToggle("Scoped Flag", &sets->visuals.flag_scoped, p);
					NLPopupToggle("Reloading Flag", &sets->visuals.flag_reloading, p);
					NLPopupToggle("Flashed Flag", &sets->visuals.flag_flashed, p);
					NLEndGearPopup();
				}
				NLEndCard();
				ImGui::Dummy(ImVec2(0, 12.0f));
				static const char* chams_styles_on[] = { "Flat Matte", "CS:S Textured", "Glow Rim", "Liquid Chrome", "Rainbow Prism", "Molten Lava", "Matrix Glitch", "Wireframe Mesh", "Ghost X-Ray", "24K Gold" };
				static const char* head_acc_on[]     = { "Rice Hat", "Angel Halo", "Demon Horns", "Royal Crown", "Cat Ears", "Samurai Kabuto", "Kitsune Mask", "Cyber Visor" };
				static const char* wings_styles[]    = { "Demon Bat", "Angel Feathers", "Cyber Mecha", "Butterfly" };
				static const char* circle_styles[]   = { "Arcane Runes", "Pentagram Seal", "Cyber Tech", "Celestial Lotus" };

				bool chams_on = (sets->visuals.chams > 0);
				bool head_on  = (sets->visuals.head_accessory > 0);

				NLBeginCard("##nl_pl_fx", "MODEL & 3D FX", p, left_w, 5);
				if (NLToggleRow("Chams", &chams_on, p, nullptr, "NLG_Pl_Chams"))
					sets->visuals.chams = chams_on ? std::max(1, std::min(10, nl_last_chams)) : 0;
				if (NLToggleRow("Head Item", &head_on, p, nullptr, "NLG_Pl_HeadItem"))
					sets->visuals.head_accessory = head_on ? std::max(1, std::min(8, nl_last_head_acc)) : 0;
				NLToggleRow("Energy Wings", &sets->visuals.energy_wings, p, nullptr, "NLG_Pl_Wings");
				NLToggleRow("Magic Circle", &sets->visuals.magic_circle, p, nullptr, "NLG_Pl_Circle");
				NLToggleRow("OOF Arrows", &sets->visuals.offscreen_esp, p, nullptr, "NLG_Pl_OOF");

				if (NLBeginGearPopup("NLG_Pl_Chams", "Player Chams", p, false))
				{
					int cidx = std::max(0, std::min(9, (sets->visuals.chams > 0 ? sets->visuals.chams : nl_last_chams) - 1));
					if (NLPopupCombo("Style", &cidx, chams_styles_on, 10, p))
					{
						nl_last_chams = cidx + 1;
						sets->visuals.chams = nl_last_chams;
					}
					NLPopupChamsPresets(sets->visuals.chams_t, p);
					NLPopupColor("T Color", sets->visuals.chams_t, p);
					NLPopupColor("CT Color", sets->visuals.chams_ct, p);
					NLPopupSliderFloat("Glow Intensity", &nl_chams_glow, 0.4f, 2.0f, "%.1fx", p);
					NLPopupToggle("Weapon Chams", &nl_wpn_chams, p);
					NLPopupToggle("XQZ (Through Wall)", &sets->visuals.chams_style[0], p);
					{
						bool self_chams = !sets->visuals.chams_ignore_local;
						if (NLPopupToggle("Self Chams", &self_chams, p))
							sets->visuals.chams_ignore_local = !self_chams;
					}
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Pl_HeadItem", "Head Accessory", p, false))
				{
					int hidx = std::max(0, std::min(7, (sets->visuals.head_accessory > 0 ? sets->visuals.head_accessory : nl_last_head_acc) - 1));
					if (NLPopupCombo("Style", &hidx, head_acc_on, 8, p))
					{
						nl_last_head_acc = hidx + 1;
						sets->visuals.head_accessory = nl_last_head_acc;
					}
					NLPopupColor("Color", sets->visuals.head_accessory_color, p);
					NLPopupSliderFloat("Size", &sets->visuals.head_accessory_size, 8.0f, 40.0f, "%.0f", p);
					NLPopupSliderFloat("Height", &sets->visuals.head_accessory_height, 0.0f, 25.0f, "%.0f", p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Pl_Wings", "Energy Wings", p))
				{
					NLPopupDivider(p);
					NLPopupCombo("Style", &nl_wings_style, wings_styles, 4, p);
					NLPopupColor("Color", sets->visuals.energy_wings_color, p);
					NLPopupSliderFloat("Size", &sets->visuals.energy_wings_size, 15.0f, 60.0f, "%.0f", p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Pl_Circle", "Magic Circle", p))
				{
					NLPopupDivider(p);
					NLPopupCombo("Style", &nl_circle_style, circle_styles, 4, p);
					NLPopupColor("Color", sets->visuals.magic_circle_color, p);
					NLPopupSliderFloat("Radius", &sets->visuals.magic_circle_size, 15.0f, 70.0f, "%.0f", p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Pl_OOF", "OOF Arrows", p))
				{
					NLPopupDivider(p);
					NLPopupSliderFloat("Arrow Size", &sets->visuals.oof_size, 6.0f, 30.0f, "%.0f px", p);
					NLPopupSliderFloat("Radius", &sets->visuals.oof_radius, 40.0f, 240.0f, "%.0f px", p);
					NLEndGearPopup();
				}
				NLEndCard();
				ImGui::EndGroup();
				float pl_left_h = std::max(460.0f, ImGui::GetItemRectMax().y - pl_col_start.y);

				ImGui::SameLine(0, gap);
				ImGui::BeginGroup();
				RenderNeverloseV4EspPreview(ImVec2(pv_w, pl_left_h), p);
				ImGui::EndGroup();
			}
			else if (nl_page == 3) // World
			{
				ImGui::BeginGroup();
				NLBeginCard("##nl_wld_cam", "VIEW & CAMERA", p, half, 9);
				NLToggleRow("Thirdperson", &sets->visuals.thirdperson, p, nullptr, "NLG_Wld_TP");
				NLToggleRow("Static Radar (Anti-Spin)", &sets->visuals.anti_radar_spin, p);
				NLToggleRow("TP Reverse", &sets->visuals.thirdperson_reverse, p, nullptr, "NLG_Wld_TPRev");
				NLSliderFloatRow("TP Distance", &sets->visuals.thirdperson_dist, 40.0f, 220.0f, "%.0fu", p);
				NLSliderFloatRow("Camera FOV", &sets->visuals.fov, 0.0f, 130.0f, "%.0f°", p);
				NLSliderFloatRow("Viewmodel FOV", &sets->visuals.viewmodel_fov, 54.0f, 120.0f, "%.0f°", p);
				NLToggleRow("HvH Indicators", &sets->visuals.hvh_indicators, p);
				NLToggleRow("Resolver Arrows", &sets->visuals.hvh_resolver_arrow, p);
				NLToggleRow("Damage Log", &sets->visuals.hvh_damage_log, p);
				if (NLBeginGearPopup("NLG_Wld_TP", "Thirdperson", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Wld_TPRev", "TP Reverse", p)) NLEndGearPopup();
				NLEndCard();
				ImGui::Dummy(ImVec2(0, 12.0f));
				NLBeginCard("##nl_wld_atm", "AMBIENCE", p, half, 4);
				NLToggleRow("Nightmode", &sets->visuals.nightmode, p, nullptr, "NLG_Wld_Night");
				NLToggleRow("Remove Smoke", &sets->visuals.remove[0], p, nullptr, "NLG_Wld_RmSmoke");
				NLToggleRow("Remove Flash", &sets->visuals.remove[1], p, nullptr, "NLG_Wld_RmFlash");
				NLSliderFloatRow("ASUS Walls", &sets->visuals.asus_walls, 20.0f, 100.0f, "%.0f%%", p);
				if (NLBeginGearPopup("NLG_Wld_Night", "Nightmode", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Wld_RmSmoke", "Remove Smoke", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Wld_RmFlash", "Remove Flash", p)) NLEndGearPopup();
				NLEndCard();
				ImGui::EndGroup();

				ImGui::SameLine(0, gap);

				ImGui::BeginGroup();
NLBeginCard("##nl_wld_fx", "EFFECTS", p, half, 5);
				NLToggleRow("Bullet Tracers", &sets->visuals.bullet_tracers, p, &sets->visuals.bullet_tracers_color, "NLG_Wld_Tracers");
				NLToggleRow("Impact Rings", &sets->visuals.impact_rings, p, &sets->visuals.impact_rings_color, "NLG_Wld_Impacts");
				{
					static const char* kill_fx_opts[] = { "Off", "Lightning", "Blood Fountain", "Ascending Skull", "Cyber Implosion" };
					NLComboRow("Kill Effect", &sets->visuals.kill_effect, kill_fx_opts, 5, p);
				}
				NLToggleRow("Footstep Rings", &sets->visuals.footstep_rings, p, nullptr, "NLG_Wld_Footsteps");
				NLToggleRow("Hitmarker", &sets->visuals.hitmarker, p, nullptr, "NLG_Wld_Hitmarker");
				if (NLBeginGearPopup("NLG_Wld_Tracers", "Bullet Tracers", p))
				{
					NLPopupDivider(p);
					NLPopupColor("Color", sets->visuals.bullet_tracers_color, p);
					NLPopupSliderFloat("Duration", &sets->visuals.bullet_tracers_duration, 0.5f, 6.0f, "%.1fs", p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Wld_Impacts", "Impact Rings", p))
				{
					NLPopupDivider(p);
					NLPopupColor("Color", sets->visuals.impact_rings_color, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Wld_Footsteps", "Footstep Rings", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Wld_Hitmarker", "Hitmarker & FX", p))
				{
					NLPopupDivider(p);
					NLPopupToggle("Screen Hit Pulse", &sets->visuals.screen_hit_pulse, p);
					NLPopupColor("Pulse Color", sets->visuals.screen_hit_pulse_color, p);
					NLPopupToggle("Damage Numbers", &sets->visuals.damage_indicator, p);
					NLPopupColor("Text Color", sets->visuals.damage_indicator_color, p);
					NLEndGearPopup();
				}
				NLEndCard();
				ImGui::Dummy(ImVec2(0, 12.0f));
				NLBeginCard("##nl_wld_hud", "HUD", p, half, 3);
				NLToggleRow("Bomb Timer", &sets->visuals.bomb_timer, p, nullptr, "NLG_Wld_Bomb");
				NLToggleRow("Sound ESP", &sets->visuals.sound_esp, p, nullptr, "NLG_Wld_Sound");
				NLToggleRow("Grenade Warning", &sets->visuals.grenade_warning, p);
				if (NLBeginGearPopup("NLG_Wld_Bomb", "Bomb & Items", p))
				{
					NLPopupDivider(p);
					NLPopupToggle("Item Light Beams", &sets->visuals.item_light_beams, p);
					NLPopupColor("Beam Color", sets->visuals.item_light_beams_color, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Wld_Sound", "Sound & Grenades", p))
				{
					NLPopupDivider(p);
					NLPopupToggle("Grenade Trajectory", &sets->visuals.grenade_trajectory, p);
					NLPopupColor("Arc Color", sets->visuals.grenade_trajectory_color, p);
					NLEndGearPopup();
				}
				NLEndCard();
				ImGui::EndGroup();
			}
			else if (nl_page == 4) // Models & Packs
			{
				static bool nl_models_refreshed = false;
				if (!nl_models_refreshed) { nl_models_refreshed = true; ModelMgr::scan_packs(true); }
				static const char* hand_opts[] = { "Off", "Solid", "Metallic", "Wireframe" };

				std::vector<const char*> pack_names;
				pack_names.reserve(ModelMgr::packs.size() + 1);
				pack_names.push_back("Default (game gốc)");
				for (const auto& pk : ModelMgr::packs) pack_names.push_back(pk.name.c_str());
				if (sets->visuals.model_pack < 0 || sets->visuals.model_pack >= (int)pack_names.size())
					sets->visuals.model_pack = 0;

				ImGui::BeginGroup();
				NLBeginCard("##nl_mdl_main", "MODEL PACKS", p, half, 3);
				NLToggleRow("Enabled", &sets->visuals.enable_custom_model, p, nullptr, "NLG_Mdl_Enabled");
				NLComboRow("Pack", &sets->visuals.model_pack, pack_names.data(), (int)pack_names.size(), p, "NLG_Mdl_Pack");
				NLComboRow("Hand Chams", &sets->visuals.hand_chams, hand_opts, 4, p, "NLG_Mdl_Hands");
				if (NLBeginGearPopup("NLG_Mdl_Enabled", "Model Packs", p))
				{
					NLPopupDivider(p);
					ImDrawList* pdl = ImGui::GetWindowDrawList();
					char info[160];
					snprintf(info, sizeof(info), "%d pack(s) trong scripts/models", (int)ModelMgr::packs.size());
					float ry = NLPopupNextRow(30.0f);
					pdl->AddText(ImVec2(nl_pop.origin.x + 14.0f, ry + 8.0f), p.text_row, info);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Mdl_Pack", "Model Pack", p))
				{
					NLPopupDivider(p);
					ImDrawList* pdl = ImGui::GetWindowDrawList();
					const char* cur = (sets->visuals.model_pack > 0 && sets->visuals.model_pack <= (int)ModelMgr::packs.size())
						? ModelMgr::packs[sets->visuals.model_pack - 1].name.c_str() : "Default (game gốc)";
					std::string curinfo = std::string("Dang chon: ") + cur;
					float ry = NLPopupNextRow(30.0f);
					pdl->AddText(ImVec2(nl_pop.origin.x + 14.0f, ry + 8.0f), p.text_row, curinfo.c_str());
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Mdl_Hands", "Hand Chams", p, false))
				{
					NLPopupColor("Hand Color", sets->visuals.hand_color, p);
					NLEndGearPopup();
				}
				NLEndCard();
				ImGui::EndGroup();

				ImGui::SameLine(0, gap);

				ImGui::BeginGroup();
				NLBeginCard("##nl_mdl_skn", "PACK FORMAT", p, half, 4);
				NLNextRow("Bỏ pack vào scripts/models/<ten_pack>/");
				NLNextRow("Trong pack: models/ + materials/ (+ sound/)");
				NLNextRow("Đúng path vanilla: t_phoenix, ct_urban, v_ak47...");
				NLNextRow("Kéo Pack về 0 = Default (file gốc)");
				NLEndCard();
				ImGui::EndGroup();

				SyncModelPack();
			}
			else // Miscellaneous
			{
				ImGui::BeginGroup();
				NLBeginCard("##nl_msc_mov", "MOVEMENT", p, half, 10);
				NLToggleRow("Bunny Hop", &sets->misc.autojump, p, nullptr, "NLG_Msc_Bhop");
				NLToggleRow("Air Strafe", &sets->misc.autostrafer, p, nullptr, "NLG_Msc_Strafe");
				NLToggleRow("Crouch Bhop (Air Duck)", &sets->misc.crouch_bhop, p, nullptr, "NLG_Msc_CrouchBhop");
				NLToggleRow("Slow Walk", &sets->misc.slow_walk, p, nullptr, "NLG_Msc_SlowWalk", &sets->misc.slow_walk_bind);
				NLSliderFloatRow("Walk Speed", &sets->misc.slow_walk_speed, 15.0f, 120.0f, "%.0fu", p);
				NLToggleRow("Fake Duck", &sets->misc.fake_duck, p, nullptr, "NLG_Msc_FakeDuck", &sets->misc.fake_duck_bind);
				NLToggleRow("Edge Jump", &sets->misc.edge_jump, p, nullptr, "NLG_Msc_EdgeJump", &sets->misc.edge_jump_bind);
				NLToggleRow("Circle Strafe", &sets->misc.circle_strafe, p, nullptr, "NLG_Msc_CircleStrafe", &sets->misc.circle_strafe_bind);
				NLToggleRow("Auto Peek / Jiggle", &sets->misc.auto_peek, p, nullptr, "NLG_Msc_AutoPeek", &sets->misc.auto_peek_bind);
				NLToggleRow("Fast Stop", &sets->misc.fast_stop, p);
				if (NLBeginGearPopup("NLG_Msc_Bhop", "Bunny Hop", p))
				{
					NLPopupDivider(p);
					NLPopupSliderInt("Hit Chance", &sets->misc.aj_percent, 10, 100, "%d%%", p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Msc_Strafe", "Air Strafe & Helpers", p))
				{
					NLPopupDivider(p);
					NLPopupToggle("Fast Ladder", &sets->misc.fast_ladder, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Msc_SlowWalk", "Slow Walk", p, true, &sets->misc.slow_walk_bind)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Msc_FakeDuck", "Fake Duck", p, true, &sets->misc.fake_duck_bind)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Msc_EdgeJump", "Edge Jump", p, true, &sets->misc.edge_jump_bind)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Msc_CircleStrafe", "Circle Strafe", p, true, &sets->misc.circle_strafe_bind)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Msc_AutoPeek", "Auto Peek / Jiggle", p, true, &sets->misc.auto_peek_bind)) NLEndGearPopup();
				NLEndCard();
				ImGui::EndGroup();

				ImGui::SameLine(0, gap);

				ImGui::BeginGroup();
				NLBeginCard("##nl_msc_net", "NETWORK & FEATURES", p, half, 10);
				NLToggleRow("Fake Lag", &sets->misc.fakelag_enabled, p, nullptr, "NLG_Msc_FakeLag", &sets->misc.lag_spam);
				NLSliderIntRow("Lag Limit", &sets->misc.fakelag_limit, 1, 14, "%dt", p);
				NLSliderIntRow("Lag Random", &sets->misc.fakelag_random, 0, 8, "%dt", p);
				NLToggleRow("Smart Fake Lag", &sets->misc.fakelag_smart, p);
				NLToggleRow("Peek Only Lag", &sets->misc.fakelag_peek_only, p);
				NLToggleRow("Auto Knife", &sets->misc.auto_knife, p);
				NLSliderIntRow("Fake Ping", &sets->misc.fake_ping, 0, 200, "%dms", p);
				NLToggleRow("Auto Pistol", &sets->misc.autopistol, p, nullptr, "NLG_Msc_AutoPistol");
				NLToggleRow("sv_pure Bypass", &sets->misc.pure_bypass, p, nullptr, "NLG_Msc_Pure");
				NLToggleRow("Flashlight Spam", &sets->misc.fl_spam_always, p, nullptr, "NLG_Msc_Flash", &sets->misc.fl_spam);
				if (NLBeginGearPopup("NLG_Msc_FakeLag", "Fake Lag", p, true, &sets->misc.lag_spam)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Msc_AutoPistol", "Auto Pistol", p)) NLEndGearPopup();
				if (NLBeginGearPopup("NLG_Msc_Pure", "sv_pure Bypass", p))
				{
					NLPopupDivider(p);
					NLPopupToggle("Anti-SMAC Mode", &sets->misc.antismac, p);
					NLEndGearPopup();
				}
				if (NLBeginGearPopup("NLG_Msc_Flash", "Flashlight Spam", p, true, &sets->misc.fl_spam)) NLEndGearPopup();
				NLEndCard();
				ImGui::EndGroup();
			}

			(void)origin;
			ImGui::EndChild();

			// Signature Floating About Popover (232x212px, radius 14px)
			float ab_open = NLMotion(ImGui::GetID("##nl_ab_open"), nl_about_open ? 1.0f : 0.0f, 18.0f);
			if (ab_open > 0.02f)
			{
				ImVec2 ab_pos(wp.x + 158.0f, wp.y + ws.y - 266.0f);
				ImVec2 ab_sz(232.0f, 212.0f);
				ImGui::SetCursorScreenPos(ab_pos);
				ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
				ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 14.0f));
				ImGui::BeginChild("##nl_about_pop", ab_sz, false, ImGuiWindowFlags_NoScrollbar);
				ImDrawList* pdl = ImGui::GetWindowDrawList();
				ImU32 ab_fill = (p.popup_bg & 0x00FFFFFF) | ((ImU32)(((p.popup_bg >> IM_COL32_A_SHIFT) & 0xFF) * ab_open) << IM_COL32_A_SHIFT);
				NLDrawFrostedGlass(pdl, ab_pos, ab_sz, 14.0f, ab_fill, p.popup_border, p.is_light);
				ImFont* ab_bf = Menu::font_brand_title ? Menu::font_brand_title : ImGui::GetFont();
				NLDrawObsidianLogo3D(pdl, ImVec2(ab_pos.x + 29.0f, ab_pos.y + 29.0f), 13.5f, p);
				pdl->AddText(ab_bf, 14.5f, ImVec2(ab_pos.x + 54.0f, ab_pos.y + 13.0f), p.text, "Obsidian");
				pdl->AddText(ImGui::GetFont(), 10.5f, ImVec2(ab_pos.x + 54.0f, ab_pos.y + 31.0f), p.text_faint, "CS:S v92 — Neverlose v4");
				pdl->AddLine(ImVec2(ab_pos.x + 12.0f, ab_pos.y + 56.0f), ImVec2(ab_pos.x + ab_sz.x - 12.0f, ab_pos.y + 56.0f), p.divider, 1.0f);

				auto ab_row = [&](float ry, const char* k, const char* v, ImU32 vcol) {
					pdl->AddText(ImGui::GetFont(), 11.5f, ImVec2(ab_pos.x + 14.0f, ab_pos.y + ry), p.text_dim, k);
					ImVec2 vsz = ImGui::GetFont()->CalcTextSizeA(11.5f, FLT_MAX, 0.0f, v);
					pdl->AddText(ImGui::GetFont(), 11.5f, ImVec2(ab_pos.x + ab_sz.x - 14.0f - vsz.x, ab_pos.y + ry), vcol, v);
				};
				char mk_buf[32];
				if (Menu::menu_toggle_vk == VK_INSERT) snprintf(mk_buf, sizeof(mk_buf), "INSERT");
				else snprintf(mk_buf, sizeof(mk_buf), "%s / INS", NLKeyName(Menu::menu_toggle_vk));
				ab_row(66.0f,  "Developer",    "MinhG",              p.accent_bright);
				ab_row(86.0f,  "Engine",       "OpenGL 3.2 + ImGui", p.text_row);
				ab_row(106.0f, "Menu Key",     mk_buf,               p.text_row);
				ab_row(126.0f, "Injector Key", "K",                  p.text_row);
				ab_row(146.0f, "Quit",         "ESC",                p.text_row);

				ImGui::SetCursorPos(ImVec2(12.0f, 172.0f));
				if (ImGui::Button("Close", ImVec2(ab_sz.x - 24.0f, 26.0f)))
					nl_about_open = false;
				ImGui::EndChild();
				ImGui::PopStyleVar(2);
				ImGui::PopStyleColor(1);
			}

			// Signature Floating Account & Theme Studio Popover (248x292px, radius 14px)
			float ap_open = NLMotion(ImGui::GetID("##nl_ap_open"), nl_account_open ? 1.0f : 0.0f, 18.0f);
			if (ap_open > 0.02f)
			{
				ImVec2 ap_pos(wp.x + 158.0f, wp.y + ws.y - 302.0f);
				ImVec2 ap_sz(248.0f, 292.0f);
				ImGui::SetCursorScreenPos(ap_pos);
				ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
				ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f);
				ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 14.0f));
				ImGui::BeginChild("##nl_acc_pop", ap_sz, false, ImGuiWindowFlags_NoScrollbar);
				ImDrawList* pdl = ImGui::GetWindowDrawList();
				ImU32 ap_fill = (p.popup_bg & 0x00FFFFFF) | ((ImU32)(((p.popup_bg >> IM_COL32_A_SHIFT) & 0xFF) * ap_open) << IM_COL32_A_SHIFT);
				NLDrawFrostedGlass(pdl, ap_pos, ap_sz, 14.0f, ap_fill, p.popup_border, p.is_light);
				pdl->AddCircleFilled(ImVec2(ap_pos.x + 31.0f, ap_pos.y + 32.0f), 17.0f, p.badge_bg, 24);
				pdl->AddCircle(ImVec2(ap_pos.x + 31.0f, ap_pos.y + 32.0f), 17.0f, p.accent, 24, 1.4f);
				pdl->AddText(ImVec2(ap_pos.x + 21.0f, ap_pos.y + 24.0f), p.badge_fg, "MG");
				pdl->AddText(ImVec2(ap_pos.x + 56.0f, ap_pos.y + 16.0f), p.text, "MinhG");
				pdl->AddText(ImVec2(ap_pos.x + 56.0f, ap_pos.y + 34.0f), p.accent_bright, "Lifetime Access");
				pdl->AddLine(ImVec2(ap_pos.x + 12.0f, ap_pos.y + 58.0f), ImVec2(ap_pos.x + ap_sz.x - 12.0f, ap_pos.y + 58.0f), p.divider, 1.0f);

				// 1. Surface Theme switcher (Dark | Blue | Violet | Light)
				pdl->AddText(ImGui::GetFont(), 10.0f, ImVec2(ap_pos.x + 14.0f, ap_pos.y + 68.0f), p.text_faint, "SURFACE THEME");
				{
					static const char* tnames[4] = { "Dark", "Blue", "Violet", "Light" };
					const float sw_tot = ap_sz.x - 28.0f;
					const float seg_w = sw_tot / 4.0f;
					ImVec2 tmin(ap_pos.x + 14.0f, ap_pos.y + 84.0f);
					ImVec2 tmax(tmin.x + sw_tot, tmin.y + 24.0f);
					pdl->AddRectFilled(tmin, tmax, p.ctl, 6.0f);
					pdl->AddRect(tmin, tmax, p.ctl_border, 6.0f);
					for (int i = 0; i < 4; i++)
					{
						ImVec2 smin(tmin.x + i * seg_w, tmin.y), smax(smin.x + seg_w, tmax.y);
						ImGui::SetCursorScreenPos(smin);
						ImGui::PushID(920 + i);
						if (ImGui::InvisibleButton("##nl_tseg", ImVec2(seg_w, 24.0f)))
							nl_surface_mode = i;
						bool hov = ImGui::IsItemHovered();
						ImGui::PopID();
						bool act = (nl_surface_mode == i);
						if (act) pdl->AddRectFilled(ImVec2(smin.x + 2, smin.y + 2), ImVec2(smax.x - 2, smax.y - 2), p.accent, 4.5f);
						else if (hov) pdl->AddRectFilled(ImVec2(smin.x + 2, smin.y + 2), ImVec2(smax.x - 2, smax.y - 2), p.ctl_hover, 4.5f);
						ImVec2 lsz = ImGui::GetFont()->CalcTextSizeA(10.5f, FLT_MAX, 0.0f, tnames[i]);
						pdl->AddText(ImGui::GetFont(), 10.5f, ImVec2(smin.x + (seg_w - lsz.x) * 0.5f, smin.y + (24.0f - lsz.y) * 0.5f),
							act ? IM_COL32(250, 252, 255, 255) : p.text_ctl, tnames[i]);
					}
				}

				// 2. Accent Color: 8 preset swatches + custom RGB color picker & hex readout
				pdl->AddText(ImGui::GetFont(), 10.0f, ImVec2(ap_pos.x + 14.0f, ap_pos.y + 119.0f), p.text_faint, "ACCENT COLOR");
				static const ImU32 swatches[8] = {
					IM_COL32(75, 126, 255, 255),
					IM_COL32(0, 184, 255, 255),
					IM_COL32(68, 224, 142, 255),
					IM_COL32(150, 96, 255, 255),
					IM_COL32(255, 86, 152, 255),
					IM_COL32(255, 76, 86, 255),
					IM_COL32(255, 194, 62, 255),
					IM_COL32(115, 214, 210, 255)
				};
				{
					const float sw = 21.0f;
					const float gap = (ap_sz.x - 28.0f - sw * 8.0f) / 7.0f;
					for (int i = 0; i < 8; i++)
					{
						ImVec2 sp(ap_pos.x + 14.0f + i * (sw + gap), ap_pos.y + 135.0f);
						ImGui::SetCursorScreenPos(sp);
						ImGui::PushID(900 + i);
						if (ImGui::InvisibleButton("##sw", ImVec2(sw, sw)))
							nl_custom_accent = (int)swatches[i];
						bool hov = ImGui::IsItemHovered();
						ImGui::PopID();
						pdl->AddRectFilled(sp, ImVec2(sp.x + sw, sp.y + sw), swatches[i], 5.5f);
						if ((ImU32)nl_custom_accent == swatches[i])
							pdl->AddRect(ImVec2(sp.x - 1.5f, sp.y - 1.5f), ImVec2(sp.x + sw + 1.5f, sp.y + sw + 1.5f), p.text, 6.5f, 0, 1.5f);
						else if (hov)
							pdl->AddRect(ImVec2(sp.x - 1.0f, sp.y - 1.0f), ImVec2(sp.x + sw + 1.0f, sp.y + sw + 1.0f), p.accent_bright, 6.0f, 0, 1.1f);
					}
				}

				// Custom Accent Color picker + live #RRGGBB hex
				{
					const ImU32 accent_u = (ImU32)nl_custom_accent;
					int ar = (int)((accent_u >> IM_COL32_R_SHIFT) & 0xFF);
					int ag = (int)((accent_u >> IM_COL32_G_SHIFT) & 0xFF);
					int ab = (int)((accent_u >> IM_COL32_B_SHIFT) & 0xFF);
					float ac[3] = { ar / 255.0f, ag / 255.0f, ab / 255.0f };
					pdl->AddText(ImGui::GetFont(), 11.0f, ImVec2(ap_pos.x + 14.0f, ap_pos.y + 169.0f), p.text_row, "Custom");
					char hex[12];
					snprintf(hex, sizeof(hex), "#%02X%02X%02X", ar, ag, ab);
					ImVec2 hsz = ImGui::GetFont()->CalcTextSizeA(10.5f, FLT_MAX, 0.0f, hex);
					pdl->AddText(ImGui::GetFont(), 10.5f, ImVec2(ap_pos.x + ap_sz.x - 42.0f - hsz.x, ap_pos.y + 170.0f), p.text_dim, hex);
					ImGui::SetCursorScreenPos(ImVec2(ap_pos.x + ap_sz.x - 36.0f, ap_pos.y + 166.0f));
					ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
					if (ImGui::ColorEdit3("##nl_custom_acc", ac, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel))
						nl_custom_accent = IM_COL32((int)(ac[0] * 255.0f + 0.5f), (int)(ac[1] * 255.0f + 0.5f), (int)(ac[2] * 255.0f + 0.5f), 255);
					ImGui::PopStyleVar();
				}

				// 3. Menu Toggle Keybind (rebindable live inside MinhG)
				pdl->AddLine(ImVec2(ap_pos.x + 12.0f, ap_pos.y + 196.0f), ImVec2(ap_pos.x + ap_sz.x - 12.0f, ap_pos.y + 196.0f), p.divider, 1.0f);
				pdl->AddText(ImGui::GetFont(), 11.0f, ImVec2(ap_pos.x + 14.0f, ap_pos.y + 207.0f), p.text_row, "Menu Key");
				{
					const char* mk_lbl = nl_listening_menu_key ? "..." : NLKeyName(Menu::menu_toggle_vk);
					ImVec2 mksz = ImGui::GetFont()->CalcTextSizeA(10.5f, FLT_MAX, 0.0f, mk_lbl);
					float bw = std::max(54.0f, mksz.x + 18.0f);
					ImVec2 bmin(ap_pos.x + ap_sz.x - 14.0f - bw, ap_pos.y + 203.0f);
					ImVec2 bmax(ap_pos.x + ap_sz.x - 14.0f, ap_pos.y + 225.0f);
					ImGui::SetCursorScreenPos(bmin);
					if (ImGui::InvisibleButton("##nl_menukey_btn", ImVec2(bw, 22.0f)))
					{
						nl_listening_menu_key = !nl_listening_menu_key;
						if (nl_listening_menu_key) nl_listening_bind_id.clear();
					}
					bool mhov = ImGui::IsItemHovered();
					pdl->AddRectFilled(bmin, bmax, nl_listening_menu_key ? p.selected : p.ctl, 5.5f);
					pdl->AddRect(bmin, bmax, (nl_listening_menu_key || mhov) ? p.accent : p.ctl_border, 5.5f);
					pdl->AddText(ImGui::GetFont(), 10.5f, ImVec2(bmin.x + (bw - mksz.x) * 0.5f, bmin.y + (22.0f - mksz.y) * 0.5f),
						nl_listening_menu_key ? p.accent_bright : p.text, mk_lbl);
					if (mhov) ImGui::SetTooltip("Click and press any key (ESC cancel, BKSP reset M)");
				}

				// 4. Menu Layout switcher (Neverlose v4 | Gamesense)
				pdl->AddLine(ImVec2(ap_pos.x + 12.0f, ap_pos.y + 232.0f), ImVec2(ap_pos.x + ap_sz.x - 12.0f, ap_pos.y + 232.0f), p.divider, 1.0f);
				pdl->AddText(ImGui::GetFont(), 10.0f, ImVec2(ap_pos.x + 14.0f, ap_pos.y + 240.0f), p.text_faint, "MENU LAYOUT");
				{
					static const char* lnames[2] = { "Neverlose v4", "Gamesense" };
					const float lw_tot = ap_sz.x - 28.0f;
					const float lseg_w = lw_tot * 0.5f;
					ImVec2 lmin(ap_pos.x + 14.0f, ap_pos.y + 256.0f);
					ImVec2 lmax(lmin.x + lw_tot, lmin.y + 24.0f);
					pdl->AddRectFilled(lmin, lmax, p.ctl, 6.0f);
					pdl->AddRect(lmin, lmax, p.ctl_border, 6.0f);
					for (int i = 0; i < 2; i++)
					{
						ImVec2 smin(lmin.x + i * lseg_w, lmin.y), smax(smin.x + lseg_w, lmax.y);
						ImGui::SetCursorScreenPos(smin);
						ImGui::PushID(940 + i);
						if (ImGui::InvisibleButton("##nl_lseg", ImVec2(lseg_w, 24.0f)))
							current_layout = (i == 0) ? LAYOUT_NEVERLOSE_V4 : LAYOUT_GAMESENSE;
						bool hov = ImGui::IsItemHovered();
						ImGui::PopID();
						bool act = (i == 0) ? (current_layout == LAYOUT_NEVERLOSE_V4) : (current_layout == LAYOUT_GAMESENSE);
						if (act) pdl->AddRectFilled(ImVec2(smin.x + 2, smin.y + 2), ImVec2(smax.x - 2, smax.y - 2), p.accent, 4.5f);
						else if (hov) pdl->AddRectFilled(ImVec2(smin.x + 2, smin.y + 2), ImVec2(smax.x - 2, smax.y - 2), p.ctl_hover, 4.5f);
						ImVec2 lsz = ImGui::GetFont()->CalcTextSizeA(10.5f, FLT_MAX, 0.0f, lnames[i]);
						pdl->AddText(ImGui::GetFont(), 10.5f, ImVec2(smin.x + (lseg_w - lsz.x) * 0.5f, smin.y + (24.0f - lsz.y) * 0.5f),
							act ? IM_COL32(250, 252, 255, 255) : p.text_ctl, lnames[i]);
					}
				}
				ImGui::SetCursorScreenPos(ImVec2(ap_pos.x, ap_pos.y + ap_sz.y));
				ImGui::Dummy(ImVec2(ap_sz.x, 0.0f));
				ImGui::EndChild();
				ImGui::PopStyleVar(2);
				ImGui::PopStyleColor(1);
			}

			// Transient toast bottom-right
			if (nl_toast_t > 0.0f)
			{
				nl_toast_t -= ImGui::GetIO().DeltaTime;
				ImVec2 tsz = ImGui::CalcTextSize(nl_toast);
				ImVec2 tmin(wp.x + ws.x - tsz.x - 36.0f, wp.y + ws.y - 42.0f);
				ImVec2 tmax(wp.x + ws.x - 16.0f, wp.y + ws.y - 16.0f);
				dl->AddRectFilled(tmin, tmax, p.popup_bg, 8.0f);
				dl->AddRect(tmin, tmax, p.accent, 8.0f);
				dl->AddText(ImVec2(tmin.x + 10.0f, tmin.y + (26.0f - tsz.y) * 0.5f), p.text, nl_toast);
			}
		}
		ImGui::End();
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor(10);

		// Authentic draggable Neverlose v4 Planted Bomb Timer HUD Card
		if (sets->visuals.bomb_timer)
		{
			static float bomb_time = 34.2f;
			bomb_time -= std::min(ImGui::GetIO().DeltaTime, 0.05f);
			if (bomb_time <= 0.0f) bomb_time = 40.0f;
			float frac = ImClamp(bomb_time / 40.0f, 0.0f, 1.0f);
			bool lethal = (bomb_time < 10.0f);

			const float bm_w = 228.0f, bm_h = 62.0f;
			ImGui::SetNextWindowPos(ImVec2(init_pos.x + shell_w + 18.0f, init_pos.y + 128.0f), ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowSize(ImVec2(bm_w, bm_h), ImGuiCond_Always);
			ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
			ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 11.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
			if (ImGui::Begin("Bomb Timer###NLv4BombHUD", &sets->visuals.bomb_timer, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse))
			{
				ImDrawList* bdl = ImGui::GetWindowDrawList();
				ImVec2 bp = ImGui::GetWindowPos();
				ImFont* bf = ImGui::GetFont();
				NLDrawFrostedGlass(bdl, bp, ImVec2(bm_w, bm_h), 11.0f, p.popup_bg, p.popup_border, p.is_light);

				// Left glowing site badge "A" (26x26)
				ImVec2 smin(bp.x + 12.0f, bp.y + 13.0f), smax(smin.x + 26.0f, smin.y + 26.0f);
				ImU32 badge_c = lethal ? IM_COL32(255, 72, 72, 255) : IM_COL32(255, 166, 62, 255);
				bdl->AddRectFilled(ImVec2(smin.x - 2.0f, smin.y - 2.0f), ImVec2(smax.x + 2.0f, smax.y + 2.0f), (badge_c & 0x00FFFFFF) | (48u << IM_COL32_A_SHIFT), 8.0f);
				bdl->AddRectFilled(smin, smax, (badge_c & 0x00FFFFFF) | (40u << IM_COL32_A_SHIFT), 6.5f);
				bdl->AddRect(smin, smax, (badge_c & 0x00FFFFFF) | (180u << IM_COL32_A_SHIFT), 6.5f);
				ImVec2 asz = bf->CalcTextSizeA(13.5f, FLT_MAX, 0.0f, "A");
				bdl->AddText(bf, 13.5f, ImVec2(smin.x + (26.0f - asz.x) * 0.5f, smin.y + (26.0f - asz.y) * 0.5f), badge_c, "A");

				// Title & damage estimate
				bdl->AddText(bf, 12.5f, ImVec2(smax.x + 10.0f, bp.y + 11.5f), p.text, "C4 Bomb");
				bdl->AddText(bf, 10.5f, ImVec2(smax.x + 10.0f, bp.y + 27.5f), lethal ? IM_COL32(255, 92, 92, 255) : p.text_dim, lethal ? "LETHAL" : "-38 HP");

				// Live countdown right-aligned
				char tbuf[16];
				snprintf(tbuf, sizeof(tbuf), "%.1fs", bomb_time);
				ImVec2 tsz = bf->CalcTextSizeA(15.0f, FLT_MAX, 0.0f, tbuf);
				bdl->AddText(bf, 15.0f, ImVec2(bp.x + bm_w - 13.0f - tsz.x, bp.y + 17.5f), lethal ? IM_COL32(255, 86, 86, 255) : p.text, tbuf);

				// Bottom 3px animated progress bar (amber -> crimson)
				ImVec2 pmin(bp.x + 12.0f, bp.y + bm_h - 11.0f), pmax(bp.x + bm_w - 12.0f, bp.y + bm_h - 8.0f);
				float fw = (pmax.x - pmin.x) * frac;
				bdl->AddRectFilled(pmin, pmax, p.rail_off, 2.0f);
				bdl->AddRectFilledMultiColor(pmin, ImVec2(pmin.x + fw, pmax.y), IM_COL32(255, 190, 62, 255), IM_COL32(255, 76, 76, 255), IM_COL32(255, 76, 76, 255), IM_COL32(255, 190, 62, 255));
			}
			ImGui::End();
			ImGui::PopStyleVar(2);
			ImGui::PopStyleColor(2);
		}
	}

	bool IsKeybindsHudEnabled() { return nl_show_binds_hud; }

	void RenderKeybindsHud()
	{
		if (!nl_show_binds_hud) return;
		NLPalette p = GetNLPalette(nl_surface_mode);
		{
			std::vector<const NLBindEntry*> shown;
			for (const auto& bid : nl_bind_order)
			{
				const NLBindEntry& be = nl_bind_map[bid];
				if (be.show_in_list && (NLBindKey(be) > 0 || be.mode == 2))
					shown.push_back(&be);
			}

			const float kb_w = 228.0f;
			const float kb_h = 38.0f + (shown.empty() ? 30.0f : (float)shown.size() * 26.0f + 6.0f);
			ImGui::SetNextWindowPos(ImVec2(60.0f, 80.0f), ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowSize(ImVec2(kb_w, kb_h), ImGuiCond_Always);
			ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
			ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 11.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
			if (ImGui::Begin("Keybinds###NLv4KeybindsHUD", &nl_show_binds_hud, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse))
			{
				ImDrawList* kdl = ImGui::GetWindowDrawList();
				ImVec2 kp = ImGui::GetWindowPos();
				NLDrawFrostedGlass(kdl, kp, ImVec2(kb_w, kb_h), 11.0f, p.popup_bg, p.popup_border, p.is_light);
				NLDrawGearIcon(kdl, ImVec2(kp.x + 17.0f, kp.y + 17.0f), p.accent);
				kdl->AddText(ImVec2(kp.x + 29.0f, kp.y + 9.5f), p.text, "Keybinds");
				kdl->AddLine(ImVec2(kp.x + 11.0f, kp.y + 33.0f), ImVec2(kp.x + kb_w - 11.0f, kp.y + 33.0f), p.divider, 1.0f);

				if (shown.empty())
				{
					kdl->AddText(ImVec2(kp.x + 12.0f, kp.y + 42.0f), p.text_faint, "Click any gear icon to bind");
				}
				else
				{
					static const char* mtag[3] = { "hold", "togg", "on" };
					float ry = kp.y + 39.0f;
					for (const NLBindEntry* be : shown)
					{
						kdl->AddText(ImVec2(kp.x + 12.0f, ry + 3.0f), p.text_row, be->label.c_str());
						const char* kn = (be->mode == 2 && NLBindKey(*be) <= 0) ? "ON" : NLKeyName(NLBindKey(*be));
						char badge[32];
						snprintf(badge, sizeof(badge), "%s [%s]", kn, mtag[std::max(0, std::min(2, be->mode))]);
						ImVec2 bsz = ImGui::GetFont()->CalcTextSizeA(10.5f, FLT_MAX, 0.0f, badge);
						float bw = bsz.x + 10.0f;
						ImVec2 bmin(kp.x + kb_w - 11.0f - bw, ry + 2.0f);
						kdl->AddRectFilled(bmin, ImVec2(bmin.x + bw, bmin.y + 18.0f), p.ctl, 4.5f);
						kdl->AddRect(bmin, ImVec2(bmin.x + bw, bmin.y + 18.0f), p.ctl_border, 4.5f);
						kdl->AddText(ImGui::GetFont(), 10.5f, ImVec2(bmin.x + 5.0f, bmin.y + (18.0f - bsz.y) * 0.5f), p.accent_bright, badge);
						ry += 26.0f;
					}
				}
			}
			ImGui::End();
			ImGui::PopStyleVar(2);
			ImGui::PopStyleColor(2);
		}

	}

	void SetupStyle()
	{
		ApplyTheme(current_theme);
	}

	void Render()
	{
		ImGui::GetIO().ConfigDebugHighlightIdConflicts = false;
		if (!show_menu) return;

		static int prev_layout = -1;
		if (current_layout != prev_layout)
		{
			prev_layout = current_layout;
			if (current_layout == LAYOUT_GAMESENSE)
			{
				ApplyTheme(THEME_SKEET);
				ui_accent_color = ImVec4(0.15f, 0.85f, 0.45f, 1.0f);
			}
			else
			{
				ApplyTheme(THEME_NEVERLOSE_V4);
				ui_accent_color = ImVec4(0.00f, 0.584f, 1.00f, 1.0f);
			}
		}

		switch (current_layout)
		{
		case LAYOUT_GAMESENSE:
			RenderSkeetLayout();
			break;
		case LAYOUT_NEVERLOSE_V4:
		default:
			RenderNeverloseV4Layout();
			break;
		}
		RenderKeybindsHud(); // hiển thị ở mọi layout (cả Gamesense)
	}
}

namespace configs
{
	void sync_menu_key_after_config_load()
	{
		Menu::menu_toggle_vk = sets ? sets->menu.menu_key : Menu::menu_toggle_vk;
	}
}
