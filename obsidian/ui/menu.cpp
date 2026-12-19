#include "menu.h"
#include "../core/icon_hashes.hpp"
#include "imgui_internal.h"
#include "../core/config_manager.h"
#include "../models/phoenix_mesh.h"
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
	int current_tab = 3; // Default to Players ESP
	int current_theme = THEME_SKEET;
	int current_layout = LAYOUT_GAMESENSE;
	int nl_surface_mode = 0; // 0: Dark, 1: Blue, 2: Light
	ImFont* font_skeet_icons = nullptr;
	ImFont* font_main = nullptr;
	ImFont* font_brand_title = nullptr;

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

	// Modern Dynamic Checkbox / Animated Switch
	static bool AnimatedSwitch(const char* label, bool* v)
	{
		if (current_layout != LAYOUT_NEVERLOSE && current_layout != LAYOUT_OBSIDIAN)
		{
			// Authentic crisp square checkbox with custom theme accent
			return ImGui::Checkbox(label, v);
		}

		// Authentic Neverlose Switch for LAYOUT_NEVERLOSE
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		if (window->SkipItems) return false;

		ImGuiContext& g = *GImGui;
		const ImGuiStyle& style = g.Style;
		const ImGuiID id = window->GetID(label);
		const ImVec2 label_size = ImGui::CalcTextSize(label, NULL, true);

		const float height = 18.0f;
		const float width = 36.0f;
		const float radius = height * 0.5f;

		const ImVec2 pos = window->DC.CursorPos;
		const ImRect total_bb(pos, ImVec2(pos.x + width + (label_size.x > 0 ? style.ItemInnerSpacing.x + label_size.x : 0.0f), pos.y + ImMax(label_size.y, height)));
		ImGui::ItemSize(total_bb, style.FramePadding.y);
		if (!ImGui::ItemAdd(total_bb, id)) return false;

		bool hovered, held;
		bool pressed = ImGui::ButtonBehavior(total_bb, id, &hovered, &held);
		if (pressed) *v = !*v;

		static std::unordered_map<ImGuiID, float> anim_map;
		float& anim_t = anim_map[id];
		float target_t = *v ? 1.0f : 0.0f;
		float dt = std::min(std::min(ImGui::GetIO().DeltaTime, 0.05f) * 16.0f * ui_anim_speed, 1.0f);
		anim_t += (target_t - anim_t) * dt;
		if (std::abs(target_t - anim_t) < 0.001f) anim_t = target_t;

		ImU32 bg_off = IM_COL32(22, 28, 42, 240);
		ImU32 bg_on = IM_COL32((int)(ui_accent_color.x * 255), (int)(ui_accent_color.y * 255), (int)(ui_accent_color.z * 255), 255);
		if (hovered && !*v) {
			bg_off = IM_COL32(32, 42, 64, 255);
		}

		int cr = (int)((1.0f - anim_t) * ((bg_off >> 0) & 0xFF) + anim_t * ((bg_on >> 0) & 0xFF));
		int cg = (int)((1.0f - anim_t) * ((bg_off >> 8) & 0xFF) + anim_t * ((bg_on >> 8) & 0xFF));
		int cb = (int)((1.0f - anim_t) * ((bg_off >> 16) & 0xFF) + anim_t * ((bg_on >> 16) & 0xFF));
		ImU32 bg_col = IM_COL32(cr, cg, cb, 255);

		const ImRect switch_bb(pos, ImVec2(pos.x + width, pos.y + height));
		window->DrawList->AddRectFilled(switch_bb.Min, switch_bb.Max, bg_col, radius);
		window->DrawList->AddRect(switch_bb.Min, switch_bb.Max, IM_COL32(255, 255, 255, 20), radius);

		if (anim_t > 0.01f)
		{
			window->DrawList->AddRect(
				ImVec2(switch_bb.Min.x - 1.5f, switch_bb.Min.y - 1.5f),
				ImVec2(switch_bb.Max.x + 1.5f, switch_bb.Max.y + 1.5f),
				IM_COL32(cr, cg, cb, (int)(110 * anim_t)), radius + 1.5f, 0, 1.5f
			);
		}

		float knob_x = pos.x + radius + anim_t * (width - radius * 2.0f);
		window->DrawList->AddCircleFilled(ImVec2(knob_x, pos.y + radius), radius - 2.5f, IM_COL32(255, 255, 255, 255));

		if (label_size.x > 0.0f)
			ImGui::RenderText(ImVec2(pos.x + width + style.ItemInnerSpacing.x + 2.0f, pos.y + (height - label_size.y) * 0.5f), label);

		return pressed;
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
		if (sets->visuals.enable_custom_model && !ModelMgr::model_entries.empty())
		{
			int ms = sets->visuals.model_selection;
			if (ms >= 0 && ms < (int)ModelMgr::model_entries.size())
				model_label = std::string("3D Model: ") + ModelMgr::model_entries[ms].display_name;
		}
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

			if (sets->visuals.head_accessory == 1 || sets->visuals.asian_hat) // 1. 3D Asian Rice Hat
			{
				float hat_sz = (sets->visuals.head_accessory_size > 0.0f) ? sets->visuals.head_accessory_size : sets->visuals.asian_hat_size;
				float hat_ht = (sets->visuals.head_accessory_height > 0.0f) ? sets->visuals.head_accessory_height : sets->visuals.asian_hat_height;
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

				color hat_col = (sets->visuals.head_accessory_color.r != 0 || sets->visuals.head_accessory_color.g != 0) ? sets->visuals.head_accessory_color : sets->visuals.asian_hat_color;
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
			if (sets->visuals.head_accessory == 1 || sets->visuals.asian_hat)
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
			if (sets->visuals.esp_show[0])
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
			if (sets->visuals.esp_show[1])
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
			if (sets->visuals.esp_show[1])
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

		case THEME_CYBERPUNK: // 3. Onetap v4 (Screenshot 4)
			ui_accent_color = ImVec4(1.00f, 0.25f, 0.25f, 1.00f); // Onetap Red / Orange Accent
			style.WindowRounding    = 8.0f;
			style.ChildRounding     = 6.0f;
			style.FrameRounding     = 4.0f;
			style.PopupRounding     = 6.0f;
			style.ScrollbarRounding = 4.0f;
			style.GrabRounding      = 3.0f;
			style.TabRounding       = 4.0f;
			style.WindowBorderSize  = 1.0f;
			style.ChildBorderSize   = 1.0f;
			style.FrameBorderSize   = 0.0f;

			style.Colors[ImGuiCol_Text]                  = ImVec4(0.90f, 0.92f, 0.95f, 1.00f);
			style.Colors[ImGuiCol_TextDisabled]          = ImVec4(0.45f, 0.48f, 0.52f, 1.00f);
			style.Colors[ImGuiCol_WindowBg]              = ImVec4(0.08f, 0.09f, 0.11f, 0.98f);
			style.Colors[ImGuiCol_ChildBg]               = ImVec4(0.11f, 0.12f, 0.14f, 0.95f);
			style.Colors[ImGuiCol_PopupBg]               = ImVec4(0.10f, 0.11f, 0.13f, 0.98f);
			style.Colors[ImGuiCol_Border]                = ImVec4(0.18f, 0.19f, 0.22f, 1.00f);
			style.Colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
			style.Colors[ImGuiCol_FrameBg]               = ImVec4(0.14f, 0.15f, 0.18f, 1.00f);
			style.Colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.18f, 0.20f, 0.24f, 1.00f);
			style.Colors[ImGuiCol_FrameBgActive]         = ImVec4(0.22f, 0.25f, 0.30f, 1.00f);
			style.Colors[ImGuiCol_TitleBg]               = ImVec4(0.08f, 0.09f, 0.11f, 1.00f);
			style.Colors[ImGuiCol_TitleBgActive]         = ImVec4(0.11f, 0.12f, 0.14f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.08f, 0.09f, 0.11f, 0.60f);
			style.Colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.18f, 0.20f, 0.24f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.24f, 0.26f, 0.30f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarGrabActive]   = ui_accent_color;
			style.Colors[ImGuiCol_CheckMark]             = ui_accent_color;
			style.Colors[ImGuiCol_SliderGrab]            = ui_accent_color;
			style.Colors[ImGuiCol_SliderGrabActive]      = ImVec4(1.00f, 0.40f, 0.40f, 1.00f);
			style.Colors[ImGuiCol_Button]                = ImVec4(0.14f, 0.15f, 0.18f, 1.00f);
			style.Colors[ImGuiCol_ButtonHovered]         = ImVec4(0.20f, 0.22f, 0.26f, 1.00f);
			style.Colors[ImGuiCol_ButtonActive]          = ui_accent_color;
			style.Colors[ImGuiCol_Header]                = ImVec4(0.16f, 0.18f, 0.22f, 1.00f);
			style.Colors[ImGuiCol_HeaderHovered]         = ImVec4(0.22f, 0.24f, 0.28f, 1.00f);
			style.Colors[ImGuiCol_HeaderActive]          = ui_accent_color;
			style.Colors[ImGuiCol_Separator]             = ImVec4(0.18f, 0.19f, 0.22f, 1.00f);
			style.Colors[ImGuiCol_SeparatorHovered]      = ui_accent_color;
			style.Colors[ImGuiCol_SeparatorActive]       = ui_accent_color;
			break;

		case THEME_ONYX: // 4. Fatality.win (Screenshot 5)
			ui_accent_color = ImVec4(0.96f, 0.20f, 0.38f, 1.00f); // Fatality Crimson Pink #F53361
			style.WindowRounding    = 8.0f;
			style.ChildRounding     = 6.0f;
			style.FrameRounding     = 4.0f;
			style.PopupRounding     = 6.0f;
			style.ScrollbarRounding = 4.0f;
			style.GrabRounding      = 3.0f;
			style.TabRounding       = 4.0f;
			style.WindowBorderSize  = 1.0f;
			style.ChildBorderSize   = 1.0f;
			style.FrameBorderSize   = 0.0f;

			style.Colors[ImGuiCol_Text]                  = ImVec4(0.94f, 0.94f, 0.96f, 1.00f);
			style.Colors[ImGuiCol_TextDisabled]          = ImVec4(0.45f, 0.45f, 0.48f, 1.00f);
			style.Colors[ImGuiCol_WindowBg]              = ImVec4(0.08f, 0.08f, 0.09f, 0.98f);
			style.Colors[ImGuiCol_ChildBg]               = ImVec4(0.10f, 0.10f, 0.11f, 0.96f);
			style.Colors[ImGuiCol_PopupBg]               = ImVec4(0.09f, 0.09f, 0.10f, 0.98f);
			style.Colors[ImGuiCol_Border]                = ImVec4(0.16f, 0.16f, 0.18f, 1.00f);
			style.Colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
			style.Colors[ImGuiCol_FrameBg]               = ImVec4(0.12f, 0.12f, 0.14f, 1.00f);
			style.Colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.16f, 0.16f, 0.18f, 1.00f);
			style.Colors[ImGuiCol_FrameBgActive]         = ImVec4(0.20f, 0.20f, 0.22f, 1.00f);
			style.Colors[ImGuiCol_TitleBg]               = ImVec4(0.08f, 0.08f, 0.09f, 1.00f);
			style.Colors[ImGuiCol_TitleBgActive]         = ImVec4(0.10f, 0.10f, 0.11f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.08f, 0.08f, 0.09f, 0.60f);
			style.Colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.16f, 0.16f, 0.18f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.22f, 0.22f, 0.24f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarGrabActive]   = ui_accent_color;
			style.Colors[ImGuiCol_CheckMark]             = ui_accent_color;
			style.Colors[ImGuiCol_SliderGrab]            = ui_accent_color;
			style.Colors[ImGuiCol_SliderGrabActive]      = ImVec4(1.00f, 0.35f, 0.50f, 1.00f);
			style.Colors[ImGuiCol_Button]                = ImVec4(0.12f, 0.12f, 0.14f, 1.00f);
			style.Colors[ImGuiCol_ButtonHovered]         = ImVec4(0.18f, 0.18f, 0.20f, 1.00f);
			style.Colors[ImGuiCol_ButtonActive]          = ui_accent_color;
			style.Colors[ImGuiCol_Header]                = ImVec4(0.14f, 0.14f, 0.16f, 1.00f);
			style.Colors[ImGuiCol_HeaderHovered]         = ImVec4(0.20f, 0.20f, 0.22f, 1.00f);
			style.Colors[ImGuiCol_HeaderActive]          = ui_accent_color;
			style.Colors[ImGuiCol_Separator]             = ImVec4(0.16f, 0.16f, 0.18f, 1.00f);
			style.Colors[ImGuiCol_SeparatorHovered]      = ui_accent_color;
			style.Colors[ImGuiCol_SeparatorActive]       = ui_accent_color;
			break;

		case THEME_NEVERLOSE:
			ui_accent_color = ImVec4(0.35f, 0.50f, 0.98f, 1.00f); // Neverlose Royal Blue #5980FA
			style.WindowRounding    = 14.0f;
			style.ChildRounding     = 10.0f;
			style.FrameRounding     = 6.0f;
			style.PopupRounding     = 8.0f;
			style.ScrollbarRounding = 6.0f;
			style.GrabRounding      = 5.0f;
			style.TabRounding       = 6.0f;
			style.WindowBorderSize  = 1.0f;
			style.ChildBorderSize   = 1.0f;
			style.FrameBorderSize   = 0.0f;

			style.Colors[ImGuiCol_Text]                  = ImVec4(0.92f, 0.94f, 0.98f, 1.00f);
			style.Colors[ImGuiCol_TextDisabled]          = ImVec4(0.44f, 0.48f, 0.56f, 1.00f);
			style.Colors[ImGuiCol_WindowBg]              = ImVec4(0.09f, 0.10f, 0.13f, 0.98f);
			style.Colors[ImGuiCol_ChildBg]               = ImVec4(0.11f, 0.13f, 0.17f, 0.95f);
			style.Colors[ImGuiCol_PopupBg]               = ImVec4(0.10f, 0.12f, 0.15f, 0.98f);
			style.Colors[ImGuiCol_Border]                = ImVec4(0.16f, 0.18f, 0.23f, 1.00f);
			style.Colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
			style.Colors[ImGuiCol_FrameBg]               = ImVec4(0.14f, 0.16f, 0.21f, 1.00f);
			style.Colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.18f, 0.21f, 0.28f, 1.00f);
			style.Colors[ImGuiCol_FrameBgActive]         = ImVec4(0.22f, 0.26f, 0.34f, 1.00f);
			style.Colors[ImGuiCol_TitleBg]               = ImVec4(0.09f, 0.10f, 0.13f, 1.00f);
			style.Colors[ImGuiCol_TitleBgActive]         = ImVec4(0.11f, 0.13f, 0.17f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.09f, 0.10f, 0.13f, 0.60f);
			style.Colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.18f, 0.21f, 0.28f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.24f, 0.28f, 0.36f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarGrabActive]   = ui_accent_color;
			style.Colors[ImGuiCol_CheckMark]             = ui_accent_color;
			style.Colors[ImGuiCol_SliderGrab]            = ui_accent_color;
			style.Colors[ImGuiCol_SliderGrabActive]      = ImVec4(0.45f, 0.65f, 1.00f, 1.00f);
			style.Colors[ImGuiCol_Button]                = ImVec4(0.14f, 0.16f, 0.21f, 1.00f);
			style.Colors[ImGuiCol_ButtonHovered]         = ImVec4(0.20f, 0.24f, 0.32f, 1.00f);
			style.Colors[ImGuiCol_ButtonActive]          = ui_accent_color;
			style.Colors[ImGuiCol_Header]                = ImVec4(0.16f, 0.19f, 0.26f, 1.00f);
			style.Colors[ImGuiCol_HeaderHovered]         = ImVec4(0.22f, 0.26f, 0.35f, 1.00f);
			style.Colors[ImGuiCol_HeaderActive]          = ui_accent_color;
			style.Colors[ImGuiCol_Separator]             = ImVec4(0.16f, 0.18f, 0.23f, 1.00f);
			style.Colors[ImGuiCol_SeparatorHovered]      = ui_accent_color;
			style.Colors[ImGuiCol_SeparatorActive]       = ui_accent_color;
			break;

		case THEME_OBSIDIAN: // Obsidian Studio v4.0 (Matte Dark / Ice Cyan #38BDF8)
		case THEME_NEVERLOSE_V4: // Neverlose CS2 v4 (Dark / Blue / Light)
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

		case THEME_FATALITY:
		default: // Fatality.win Official (Deep Crimson Magenta #F8004F)
			ui_accent_color = ImVec4(0.97f, 0.00f, 0.31f, 1.00f); // Fatality Magenta Pink #F8004F
			style.WindowRounding    = 6.0f;
			style.ChildRounding     = 4.0f;
			style.FrameRounding     = 3.0f;
			style.PopupRounding     = 4.0f;
			style.ScrollbarRounding = 3.0f;
			style.GrabRounding      = 2.0f;
			style.TabRounding       = 4.0f;
			style.WindowBorderSize  = 1.0f;
			style.ChildBorderSize   = 1.0f;
			style.FrameBorderSize   = 1.0f;

			style.Colors[ImGuiCol_Text]                  = ImVec4(0.88f, 0.86f, 0.92f, 1.00f);
			style.Colors[ImGuiCol_TextDisabled]          = ImVec4(0.48f, 0.45f, 0.55f, 1.00f);
			style.Colors[ImGuiCol_WindowBg]              = ImVec4(0.067f, 0.059f, 0.090f, 0.98f);
			style.Colors[ImGuiCol_ChildBg]               = ImVec4(0.086f, 0.075f, 0.122f, 0.96f);
			style.Colors[ImGuiCol_PopupBg]               = ImVec4(0.080f, 0.070f, 0.110f, 0.98f);
			style.Colors[ImGuiCol_Border]                = ImVec4(0.160f, 0.140f, 0.220f, 1.00f);
			style.Colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
			style.Colors[ImGuiCol_FrameBg]               = ImVec4(0.110f, 0.094f, 0.153f, 1.00f);
			style.Colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.160f, 0.135f, 0.220f, 1.00f);
			style.Colors[ImGuiCol_FrameBgActive]         = ImVec4(0.220f, 0.180f, 0.290f, 1.00f);
			style.Colors[ImGuiCol_TitleBg]               = ImVec4(0.067f, 0.059f, 0.090f, 1.00f);
			style.Colors[ImGuiCol_TitleBgActive]         = ImVec4(0.086f, 0.075f, 0.122f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.067f, 0.059f, 0.090f, 0.60f);
			style.Colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.160f, 0.135f, 0.220f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.240f, 0.190f, 0.320f, 1.00f);
			style.Colors[ImGuiCol_ScrollbarGrabActive]   = ui_accent_color;
			style.Colors[ImGuiCol_CheckMark]             = ui_accent_color;
			style.Colors[ImGuiCol_SliderGrab]            = ui_accent_color;
			style.Colors[ImGuiCol_SliderGrabActive]      = ImVec4(1.00f, 0.20f, 0.45f, 1.00f);
			style.Colors[ImGuiCol_Button]                = ImVec4(0.120f, 0.100f, 0.165f, 1.00f);
			style.Colors[ImGuiCol_ButtonHovered]         = ImVec4(0.180f, 0.140f, 0.240f, 1.00f);
			style.Colors[ImGuiCol_ButtonActive]          = ui_accent_color;
			style.Colors[ImGuiCol_Header]                = ImVec4(0.140f, 0.115f, 0.190f, 1.00f);
			style.Colors[ImGuiCol_HeaderHovered]         = ImVec4(0.200f, 0.155f, 0.260f, 1.00f);
			style.Colors[ImGuiCol_HeaderActive]          = ui_accent_color;
			style.Colors[ImGuiCol_Separator]             = ImVec4(0.160f, 0.140f, 0.220f, 1.00f);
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
			AnimatedSwitch("Override Resolver##rage_res", &sets->rage.override_resolver);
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
			AnimatedSwitch("Enable Anti-Aim / Spinbot", &sets->rage.spinbot);
			
			const char* pitch_modes[] = { "Off", "Down (Emotion 89°)", "Up (Fakeping -89°)", "Zero (0°)" };
			ImGui::SetNextItemWidth(170);
			ImGui::Combo("Pitch Angle", &sets->rage.pitch_aa, pitch_modes, IM_ARRAYSIZE(pitch_modes));

			const char* yaw_modes[] = { "Off", "Backwards (180°)", "Spinbot (360°)", "Jitter (±90°)", "Sideways (90°)" };
			ImGui::SetNextItemWidth(170);
			ImGui::Combo("Yaw Angle", &sets->rage.yaw_aa, yaw_modes, IM_ARRAYSIZE(yaw_modes));

			if (sets->rage.yaw_aa == 2 || sets->rage.spinbot)
			{
				ImGui::SetNextItemWidth(170);
				ImGui::SliderFloat("Spin Speed", &sets->rage.spin_speed, 1.0f, 100.0f, "%.0f deg/s");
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
			AnimatedSwitch("Fake Duck (Crouch Peek)", &sets->misc.fake_duck);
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
			ImGui::SetNextItemWidth(170);
			ImGui::SliderFloat("Smooth Amount", &sets->legit.aim.smooth[0], 0.0f, 100.0f, "%.1f");
			ImGui::SetNextItemWidth(170);
			ImGui::SliderFloat("FOV Humanize", &sets->legit.aim.humanize[0], 0.0f, 5.0f, "%.1fx");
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
			ImGui::SliderInt("Backtrack Ticks", &sets->legit.backtrack.ticks, 1, 14, "%d ticks");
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
				const char* chams_modes[] = { "Disabled", "Flat Colored", "Material Shaded", "Wireframe" };
				ImGui::SetNextItemWidth(160);
				ImGui::Combo("Chams Mode", &sets->visuals.chams, chams_modes, IM_ARRAYSIZE(chams_modes));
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

				BeginGroupbox("Custom 3D Player Model");
				AnimatedSwitch("Add / Apply Custom 3D Model", &sets->visuals.enable_custom_model);
				if (sets->visuals.enable_custom_model)
				{
					AnimatedSwitch("Local Player Only (Only You)", &sets->visuals.custom_model_local_only);
				}
				ModelMgr::RefreshDynamicModels();
				std::vector<const char*> custom_models_items;
				for (auto& item : ModelMgr::model_entries)
				{
					custom_models_items.push_back(item.display_name.c_str());
				}
				ImGui::SetNextItemWidth(220);
				if (!custom_models_items.empty())
				{
					ImGui::Combo("Character Model", &sets->visuals.model_selection, custom_models_items.data(), (int)custom_models_items.size());
				}

				ImGui::Spacing();
				ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "Direct Custom .MDL Path:");
				ImGui::SetNextItemWidth(220);
				ImGui::InputText("##CustomPathInput", sets->visuals.custom_model_path_input, sizeof(sets->visuals.custom_model_path_input));
				if (ImGui::Button("+ Load & Apply Custom Path", ImVec2(220, 24)))
				{
					if (strlen(sets->visuals.custom_model_path_input) > 0)
					{
						std::string p = sets->visuals.custom_model_path_input;
						std::string name = p;
						size_t slash = name.find_last_of("/\\");
						if (slash != std::string::npos) name = name.substr(slash + 1);
						if (name.length() > 4 && name.substr(name.length() - 4) == ".mdl")
							name = name.substr(0, name.length() - 4);

						ModelMgr::model_entries.push_back({ "[Custom] " + name, p });
						sets->visuals.model_selection = (int)ModelMgr::model_entries.size() - 1;
						sets->visuals.enable_custom_model = true;
					}
				}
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
				if (ImGui::Combo("Head Accessory", &sets->visuals.head_accessory, head_acc_names, IM_ARRAYSIZE(head_acc_names)))
				{
					sets->visuals.asian_hat = (sets->visuals.head_accessory == 1);
				}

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
				AnimatedSwitch("C4 Bomb ESP", &sets->visuals.esp_filter[3]);
				AnimatedSwitch("Nightmode (Dark Map)", &sets->visuals.nightmode);
				if (sets->visuals.nightmode)
				{
					ImGui::SetNextItemWidth(170);
					ImGui::SliderFloat("Wall Opacity (ASUS)", &sets->visuals.asus_walls, 0.0f, 100.0f, "%.0f%%");
				}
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

		// Column 1: Structural UI Layout Presets (Gamesense, Neverlose, Aternos, Synthetic, Fatality)
		ImGui::BeginChild("SettingsCol1", ImVec2(col_w, 0), false);
		{
			BeginGroupbox("Structural UI Architecture");
			const char* layout_names[] = {
				"1. Gamesense (Skeet Classic)",
				"2. Neverlose (Official HUD)",
				"3. [Release 16] Imgui Aternos (3D Skeleton Visualizer)",
				"4. [Release 19] Synthetic (Space Galaxy Honeycomb)",
				"5. [Fatality.win] Deep Crimson / Cyber Pink Native HUD",
				"6. [Obsidian v4.0] Modern Glass Studio HUD"
			};
			ImGui::SetNextItemWidth(230);
			if (ImGui::Combo("UI Architecture", &current_layout, layout_names, IM_ARRAYSIZE(layout_names)))
			{
				if (current_layout == LAYOUT_GAMESENSE)
					ApplyTheme(THEME_SKEET);
				else if (current_layout == LAYOUT_NEVERLOSE)
					ApplyTheme(THEME_NEVERLOSE);
				else if (current_layout == LAYOUT_ATERNOS)
					ApplyTheme(THEME_ONYX);
				else if (current_layout == LAYOUT_SYNTHETIC)
					ApplyTheme(THEME_CYBERPUNK);
				else if (current_layout == LAYOUT_OBSIDIAN)
					ApplyTheme(THEME_OBSIDIAN);
				else
					ApplyTheme(THEME_FATALITY);
			}
			ImGui::Spacing();
			ImGui::TextWrapped("Select between Gamesense, Neverlose, Aternos 3D, Synthetic, Fatality.win, and Obsidian v4.0!");
			EndGroupbox();

			BeginGroupbox("Color Theme Presets");
			const char* theme_names[] = {
				"Gamesense (Skeet Emerald)",
				"Cyberpunk (Neon Pink)",
				"Onyx Stealth (Crimson OLED)",
				"Neverlose (Electric Cyan)",
				"Fatality (Deep Crimson #F8004F)",
				"Obsidian (Ice Cyan #38BDF8)"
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
							int vk = 0x2D;
							if (k >= ImGuiKey_F1 && k <= ImGuiKey_F12) vk = 0x70 + (k - ImGuiKey_F1);
							else if (k >= ImGuiKey_0 && k <= ImGuiKey_9) vk = 0x30 + (k - ImGuiKey_0);
							else if (k >= ImGuiKey_A && k <= ImGuiKey_Z) vk = 0x41 + (k - ImGuiKey_A);
							else if (k == ImGuiKey_Insert) vk = 0x2D;
							else if (k == ImGuiKey_Delete) vk = 0x2E;
							else if (k == ImGuiKey_Home) vk = 0x24;
							else if (k == ImGuiKey_End) vk = 0x23;
							else if (k == ImGuiKey_PageUp) vk = 0x21;
							else if (k == ImGuiKey_PageDown) vk = 0x22;
							else if (k == ImGuiKey_GraveAccent) vk = 0xC0;
							else if (k == ImGuiKey_RightShift) vk = 0xA1;
							else if (k == ImGuiKey_LeftShift) vk = 0xA0;
							else if (k == ImGuiKey_RightCtrl) vk = 0xA3;
							else if (k == ImGuiKey_LeftCtrl) vk = 0xA2;
							else if (k == ImGuiKey_Tab) vk = 0x09;
							else vk = k; // fallback
							sets->menu.menu_key = vk;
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
				configs::write("global_profile");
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
				configs::parse("global_profile");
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
	// AUTHENTIC NEVERLOSE 2.0 / 3.0 UI ENGINE (FULLY FUNCTIONAL & RESPONSIVE)
	// =========================================================================
	struct NL_Color {
		float r, g, b, a;
		ImColor to_im_color(float alpha = 1.f) const {
			return ImColor(r, g, b, (a * ImGui::GetStyle().Alpha) * alpha);
		}
		ImVec4 to_vec4(float alpha = 1.f) const {
			return ImVec4(r, g, b, (a * ImGui::GetStyle().Alpha) * alpha);
		}
	};

	struct NL_Gui {
		float m_anim = 1.0f;
		int m_preset = 0;

		NL_Color accent_color = { 0.00f, 0.82f, 1.00f, 1.00f }; // Neverlose Cyan #00D2FF
		NL_Color text = { 1.00f, 1.00f, 1.00f, 1.00f };
		NL_Color text_disabled = { 0.51f, 0.52f, 0.56f, 1.00f };
		NL_Color border = { 1.00f, 1.00f, 1.00f, 0.08f };
		NL_Color frame_inactive = { 0.023f, 0.039f, 0.070f, 1.00f };
		NL_Color frame_active = { 0.043f, 0.070f, 0.137f, 1.00f };
		NL_Color button = { 0.031f, 0.035f, 0.058f, 1.00f };
		NL_Color group_box_bg = { 0.019f, 0.035f, 0.062f, 1.00f };

		void group_title(const char* name) {
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10);
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.00f, 0.82f, 1.00f, 0.70f));
			ImGui::Text("%s", name);
			ImGui::PopStyleColor();
		}

		bool tab(const char* icon, const char* label, bool selected) {
			auto window = ImGui::GetCurrentWindow();
			auto id = window->GetID(label);
			auto label_size = ImGui::CalcTextSize(label, 0, true);
			auto pos = window->DC.CursorPos;
			auto draw = window->DrawList;

			ImRect bb(pos, ImVec2(pos.x + ImGui::GetWindowWidth() - 14, pos.y + 34));
			ImGui::ItemAdd(bb, id);
			ImGui::ItemSize(bb, ImGui::GetStyle().FramePadding.y);

			bool hovered, held;
			bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);

			static std::unordered_map<ImGuiID, float> values;
			auto it = values.find(id);
			if (it == values.end()) {
				values.insert({ id, 0.f });
				it = values.find(id);
			}
			it->second = ImLerp(it->second, (selected ? 1.f : (hovered ? 0.35f : 0.f)), 0.12f);

			if (it->second > 0.01f) {
				draw->AddRectFilled(bb.Min, bb.Max, frame_active.to_im_color(0.85f * it->second), 5);
				if (selected) {
					draw->AddRectFilled(bb.Min, ImVec2(bb.Min.x + 3.5f, bb.Max.y), accent_color.to_im_color(), 2);
				}
			}

			draw->AddText(ImVec2(bb.Min.x + 10, bb.GetCenter().y - label_size.y * 0.5f), accent_color.to_im_color(selected ? 1.0f : 0.70f), icon);
			draw->AddText(ImVec2(bb.Min.x + 36, bb.GetCenter().y - label_size.y * 0.5f), selected ? text.to_im_color() : text_disabled.to_im_color(), label);

			return pressed;
		}

		bool subtab(const char* label, bool selected, int count, ImDrawFlags flags = 0) {
			auto window = ImGui::GetCurrentWindow();
			auto id = window->GetID(label);
			auto label_size = ImGui::CalcTextSize(label, 0, true);
			auto pos = window->DC.CursorPos;
			auto draw = window->DrawList;

			ImRect bb(pos, ImVec2(pos.x + ImGui::GetWindowWidth() / (float)count, pos.y + ImGui::GetWindowHeight()));
			ImGui::ItemAdd(bb, id);
			ImGui::ItemSize(bb, ImGui::GetStyle().FramePadding.y);

			bool hovered, held;
			bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);

			static std::unordered_map<ImGuiID, float> values;
			auto it = values.find(id);
			if (it == values.end()) {
				values.insert({ id, 0.f });
				it = values.find(id);
			}
			it->second = ImLerp(it->second, (selected ? 1.f : (hovered ? 0.35f : 0.f)), 0.12f);

			if (it->second > 0.01f) {
				draw->AddRectFilled(bb.Min, bb.Max, frame_active.to_im_color(0.95f * it->second), 4, flags);
			}

			draw->AddText(ImVec2(bb.GetCenter().x - label_size.x * 0.5f, bb.GetCenter().y - label_size.y * 0.5f), selected ? accent_color.to_im_color() : text_disabled.to_im_color(), label);
			return pressed;
		}
	};
	static NL_Gui nl_gui;

	// LAYOUT 1: NEVERLOSE 2.0 / 3.0 (AUTHENTIC)
	static void RenderNeverloseLayout()
	{
		ImGui::SetNextWindowPos(ImVec2(100, 70), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(940, 660), ImGuiCond_FirstUseEver);
		ImGui::Begin("OBSIDIAN CS:S - Neverlose 2.0", &show_menu, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);

		auto window = ImGui::GetCurrentWindow();
		auto draw = window->DrawList;
		auto pos = window->Pos;
		auto size = window->Size;

		nl_gui.m_anim = ImLerp(nl_gui.m_anim, 1.0f, 0.08f);

		// 1. Left Sidebar Navigation (Neverlose-last styling)
		ImGui::SetCursorPos(ImVec2(10, 10));
		ImGui::BeginChild("LeftSidebarNL", ImVec2(175, size.y - 20), true);

		// Neverlose Logo with glow and Museo900 font
		draw->AddText(font_brand_title ? font_brand_title : ImGui::GetFont(), 20.0f, ImVec2(pos.x + 24, pos.y + 14), nl_gui.accent_color.to_im_color(), "NEVERLOSE");
		draw->AddText(font_brand_title ? font_brand_title : ImGui::GetFont(), 20.0f, ImVec2(pos.x + 23, pos.y + 14), ImGui::GetColorU32(ImGuiCol_Text), "NEVERLOSE");

		ImGui::SetCursorPos(ImVec2(6, 45));
		ImGui::BeginChild("##nltabs", ImVec2(163, size.y - 120), false);

		nl_gui.group_title("AIMBOT");
		if (nl_gui.tab(ICON_FA_CROSSHAIRS, "Ragebot", current_tab == 0)) { current_tab = 0; nl_gui.m_anim = 0.f; }
		if (nl_gui.tab(ICON_FA_GHOST, "Anti-Aim", current_tab == 1)) { current_tab = 1; nl_gui.m_anim = 0.f; }
		if (nl_gui.tab(ICON_FA_MOUSE, "Legitbot", current_tab == 2)) { current_tab = 2; nl_gui.m_anim = 0.f; }

		ImGui::Spacing(); ImGui::Spacing();
		nl_gui.group_title("VISUALS");
		if (nl_gui.tab(ICON_FA_USER, "Players ESP", current_tab == 3)) { current_tab = 3; nl_gui.m_anim = 0.f; }

		ImGui::Spacing(); ImGui::Spacing();
		nl_gui.group_title("MISCELLANEOUS");
		if (nl_gui.tab(ICON_FA_HAMMER, "Main Exploits", current_tab == 4)) { current_tab = 4; nl_gui.m_anim = 0.f; }
		if (nl_gui.tab(ICON_FA_COG, "Settings", current_tab == 5)) { current_tab = 5; nl_gui.m_anim = 0.f; }

		ImGui::EndChild();

		// User Profile Banner at bottom (Neverlose-last)
		ImVec2 prof_pos = ImVec2(pos.x + 10, pos.y + size.y - 52);
		draw->AddLine(prof_pos, ImVec2(prof_pos.x + 175, prof_pos.y), nl_gui.border.to_im_color(0.5f));
		draw->AddCircleFilled(ImVec2(prof_pos.x + 22, prof_pos.y + 26), 14.0f, nl_gui.frame_active.to_im_color());
		draw->AddCircleFilled(ImVec2(prof_pos.x + 32, prof_pos.y + 34), 4.0f, IM_COL32(30, 220, 100, 255)); // Online indicator
		draw->AddText(ImVec2(prof_pos.x + 44, prof_pos.y + 16), nl_gui.text.to_im_color(), "MinhYz");
		draw->AddText(ImVec2(prof_pos.x + 44, prof_pos.y + 30), nl_gui.text_disabled.to_im_color(), "Till: ");
		draw->AddText(ImVec2(prof_pos.x + 44 + ImGui::CalcTextSize("Till: ").x, prof_pos.y + 30), nl_gui.accent_color.to_im_color(), "Lifetime");

		ImGui::EndChild();

		ImGui::SameLine();

		// 2. Right Main Panel
		ImGui::BeginChild("NeverloseMainBody", ImVec2(0, 0), true);

		// Top Subtabs Bar & Presets
		ImGui::SetCursorPos(ImVec2(12, 10));
		static bool config_saved_notify = false;
		static float notify_timer = 0.0f;
		if (ImGui::Button(ICON_FA_SAVE " Save Config", ImVec2(115, 26)))
		{
			configs::write("neverlose_profile");
			config_saved_notify = true;
			notify_timer = (float)ImGui::GetTime() + 3.0f;
		}
		if (config_saved_notify && (float)ImGui::GetTime() < notify_timer)
		{
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(0.0f, 0.9f, 0.5f, 1.0f), ICON_FA_CHECK " Saved!");
		}

		ImGui::SameLine();

		// Responsive Dynamic Subtabs based on active domain
		struct SubtabDef { const char* name; int target_tab; };
		std::vector<SubtabDef> active_subtabs;
		if (current_tab <= 2) // Aimbot Domain
		{
			active_subtabs = { { "Ragebot", 0 }, { "Anti-Aim", 1 }, { "Legitbot", 2 } };
		}
		else if (current_tab == 3) // Visuals Domain
		{
			active_subtabs = { { "ESP", 3 }, { "Chams", 3 }, { "World", 3 } };
		}
		else // Misc / Settings Domain
		{
			active_subtabs = { { "Exploits", 4 }, { "Movement", 4 }, { "Settings", 5 } };
		}

		ImGui::BeginChild("##nl_subtabs", ImVec2(290, 26), false);
		ImVec2 sub_pos = ImGui::GetWindowPos();
		ImVec2 sub_sz = ImGui::GetWindowSize();
		draw->AddRectFilled(sub_pos, ImVec2(sub_pos.x + sub_sz.x, sub_pos.y + sub_sz.y), nl_gui.button.to_im_color(), 4);
		draw->AddRect(sub_pos, ImVec2(sub_pos.x + sub_sz.x, sub_pos.y + sub_sz.y), nl_gui.border.to_im_color(), 4);

		for (int i = 0; i < (int)active_subtabs.size(); i++) {
			bool is_active_sub = (current_tab == active_subtabs[i].target_tab);
			if (nl_gui.subtab(active_subtabs[i].name, is_active_sub, (int)active_subtabs.size(),
				i == 0 ? ImDrawFlags_RoundCornersLeft : i == (int)active_subtabs.size() - 1 ? ImDrawFlags_RoundCornersRight : 0))
			{
				current_tab = active_subtabs[i].target_tab;
				nl_gui.m_anim = 0.f;
			}
			if (i < (int)active_subtabs.size() - 1) ImGui::SameLine();
		}
		ImGui::EndChild();

		// Interactive Preset Combo Selector
		ImGui::SameLine(ImGui::GetWindowWidth() - 280);
		const char* nl_presets[] = {
			"1. Balance HvH (Optimal)",
			"2. Legit Aimbot (Closet)",
			"3. Full Rage HvH (Aggressive)",
			"4. Scout & AWP God"
		};
		ImGui::SetNextItemWidth(265);
		if (ImGui::Combo("##nl_preset_sel", &nl_gui.m_preset, nl_presets, IM_ARRAYSIZE(nl_presets)))
		{
			// Instant complete preset configuration setup
			if (nl_gui.m_preset == 0) // 1. Balance HvH (Neverlose)
			{
				sets->legit.enabled = false;
				sets->rage.autoshoot = true;
				sets->rage.autoscope = true;
				sets->rage.autostop = true;
				sets->rage.silent = true;
				sets->rage.autowall = true;
				sets->rage.hitchance = 78.0f;
				sets->rage.min_damage_visible = 40.0f;
				sets->rage.min_damage_autowall = 28.0f;
				sets->rage.hitbox[0] = true; sets->rage.hitbox[1] = true; sets->rage.hitbox[2] = true; sets->rage.hitbox[3] = true;
				sets->rage.body_aim_mode = 1; // Prefer body aim
				sets->rage.spinbot = true;
				sets->rage.spin_speed = 35.0f;
				sets->rage.pitch_aa = 1;
				sets->rage.yaw_aa = 2;
				sets->legit.backtrack.enabled = true;
				sets->legit.backtrack.ticks = 12;
				sets->visuals.enabled = true;
				sets->visuals.skeleton = true;
				sets->visuals.chams = 2; // Material shaded chams
				sets->visuals.nightmode = true;
				sets->misc.autojump = true;
				sets->misc.autostrafer = true;
			}
			else if (nl_gui.m_preset == 1) // 2. Legit Aimbot (Closet)
			{
				sets->rage.autoshoot = false;
				sets->rage.silent = false;
				sets->rage.spinbot = false;
				sets->rage.autowall = false;
				sets->rage.autostop = false;
				sets->legit.enabled = true;
				sets->legit.aim.fov = 2.8f;
				sets->legit.aim.smooth[0] = 32.0f; sets->legit.aim.smooth[1] = 36.0f;
				sets->legit.aim.rcs[0] = 2.0f; sets->legit.aim.rcs[1] = 2.0f;
				sets->legit.aim.enable_rcs = true;
				sets->legit.aim.humanize[0] = 1.8f; sets->legit.aim.humanize[1] = 1.4f;
				sets->legit.aim.hitbox[0] = true; sets->legit.aim.hitbox[1] = true; sets->legit.aim.hitbox[2] = true;
				sets->legit.backtrack.enabled = true;
				sets->legit.backtrack.ticks = 8;
				sets->visuals.enabled = true;
				sets->visuals.chams = 1; // Flat clean chams
				sets->visuals.nightmode = false;
				sets->misc.autojump = true;
				sets->misc.autostrafer = false;
			}
			else if (nl_gui.m_preset == 2) // 3. Full Rage HvH
			{
				sets->legit.enabled = false;
				sets->rage.autoshoot = true;
				sets->rage.autoscope = true;
				sets->rage.autostop = true;
				sets->rage.silent = true;
				sets->rage.autowall = true;
				sets->rage.hitchance = 88.0f;
				sets->rage.min_damage_visible = 90.0f;
				sets->rage.min_damage_autowall = 55.0f;
				sets->rage.body_aim_mode = 2; // Force body aim
				sets->rage.spinbot = true;
				sets->rage.spin_speed = 50.0f;
				sets->visuals.enabled = true;
				sets->visuals.chams = 2;
				sets->visuals.nightmode = true;
			}
			else // 4. Scout & AWP God
			{
				sets->legit.enabled = false;
				sets->rage.autoshoot = true;
				sets->rage.autoscope = true;
				sets->rage.autostop = true;
				sets->rage.silent = true;
				sets->rage.autowall = true;
				sets->rage.hitchance = 94.0f;
				sets->rage.min_damage_visible = 100.0f;
				sets->rage.min_damage_autowall = 85.0f;
				sets->rage.hitbox[0] = true; sets->rage.hitbox[2] = true;
				sets->rage.spinbot = true;
				sets->rage.spin_speed = 40.0f;
				sets->visuals.enabled = true;
				sets->visuals.chams = 3; // Wireframe chams
			}
		}

		ImGui::Separator();
		ImGui::Spacing();

		// Animated Main Tab Content Area
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, nl_gui.m_anim);
		RenderCurrentTabContent(current_tab, nl_gui.m_anim);
		ImGui::PopStyleVar();

		ImGui::EndChild();

		ImGui::End();
	}

	// =========================================================================
	// 21 DYNAMIC CUSTOM LAYOUTS FROM IMGUIMENU-S (RELEASES 1 - 21)
	// =========================================================================
	struct ImGuiReleaseMeta {
		const char* title;
		const char* brand_tag;
		ImVec4 primary_accent;
		ImVec4 bg_color;
		bool is_horizontal_topbar;
	};

	static const ImGuiReleaseMeta imgui_release_styles[] = {
		{ "1.rar: Orange Ember Dark", "EMBER", ImVec4(1.00f, 0.47f, 0.00f, 1.0f), ImVec4(0.09f, 0.08f, 0.07f, 1.0f), true },          // 1.rar
		{ "2.rar: 1011 Cyber Lime", "1011", ImVec4(0.64f, 0.90f, 0.21f, 1.0f), ImVec4(0.08f, 0.08f, 0.09f, 1.0f), false },            // 2.rar
		{ "3.rar: Ev0m Glass Blue", "EV0M", ImVec4(0.22f, 0.74f, 0.97f, 1.0f), ImVec4(0.05f, 0.08f, 0.14f, 0.92f), false },           // 3.rar
		{ "4.rar: Clean Pure White", "LIGHT", ImVec4(0.39f, 0.40f, 0.95f, 1.0f), ImVec4(0.96f, 0.97f, 0.98f, 1.0f), false },          // 4.rar
		{ "5.rar: Byman Crimson Red", "BYMAN.RED", ImVec4(0.94f, 0.27f, 0.27f, 1.0f), ImVec4(0.08f, 0.05f, 0.05f, 1.0f), false },      // 5.rar
		{ "6.rar: Byman Azure Blue", "BYMAN.BLU", ImVec4(0.23f, 0.51f, 0.96f, 1.0f), ImVec4(0.05f, 0.07f, 0.11f, 1.0f), true },        // 6.rar
		{ "7.rar: ImGui Masters Dark", "MASTERS", ImVec4(0.80f, 0.80f, 0.85f, 1.0f), ImVec4(0.08f, 0.08f, 0.09f, 1.0f), false },       // 7.rar
		{ "8.rar: Phobia Rose Pink", "PHOBIA", ImVec4(0.90f, 0.60f, 0.61f, 1.0f), ImVec4(0.10f, 0.10f, 0.10f, 1.0f), false },          // 8.rar
		{ "9.rar: Forest Green & Pink", "FOREST", ImVec4(0.13f, 0.77f, 0.37f, 1.0f), ImVec4(0.06f, 0.09f, 0.07f, 1.0f), true },        // 9.rar
		{ "10.rar: DirectX11 Blue Slate", "DX11.SLATE", ImVec4(0.38f, 0.65f, 0.98f, 1.0f), ImVec4(0.07f, 0.08f, 0.10f, 1.0f), true },  // 10.rar
		{ "11.rar: Pandora Uno Purple", "PANDORA", ImVec4(0.66f, 0.33f, 0.97f, 1.0f), ImVec4(0.07f, 0.05f, 0.10f, 1.0f), false },       // 11.rar
		{ "12.rar: Neverlose V2 Blue", "NEVERLOSE", ImVec4(0.01f, 0.52f, 0.78f, 1.0f), ImVec4(0.03f, 0.05f, 0.09f, 1.0f), false },      // 12.rar
		{ "13.rar: Dark Slate Blue", "SLATE", ImVec4(0.20f, 0.55f, 0.95f, 1.0f), ImVec4(0.08f, 0.09f, 0.12f, 1.0f), false },           // 13.rar
		{ "14.rar: Frameless Modern", "MODERN", ImVec4(0.00f, 0.70f, 1.00f, 1.0f), ImVec4(0.07f, 0.07f, 0.09f, 1.0f), false },          // 14.rar
		{ "15.rar: Squadbounce Model", "SQUAD", ImVec4(0.55f, 0.36f, 0.96f, 1.0f), ImVec4(0.09f, 0.07f, 0.12f, 1.0f), false },          // 15.rar
		{ "16.rar: Aternos 3D Skeleton", "ATERNOS", ImVec4(0.02f, 0.71f, 0.83f, 1.0f), ImVec4(0.06f, 0.07f, 0.10f, 1.0f), false },      // 16.rar
		{ "17.rar: Weave Free Orange", "WEAVE", ImVec4(0.98f, 0.57f, 0.24f, 1.0f), ImVec4(0.08f, 0.08f, 0.08f, 1.0f), true },          // 17.rar
		{ "18.rar: Acidtech Toxic Lime", "ACIDTECH", ImVec4(0.52f, 0.80f, 0.09f, 1.0f), ImVec4(0.07f, 0.09f, 0.06f, 1.0f), true },       // 18.rar
		{ "19.rar: Space Galaxy Stars", "GALAXY", ImVec4(0.39f, 0.40f, 0.95f, 1.0f), ImVec4(0.05f, 0.04f, 0.08f, 1.0f), false },        // 19.rar
		{ "20.rar: Catrine Minimal", "CATRINE", ImVec4(0.22f, 0.74f, 0.97f, 1.0f), ImVec4(0.08f, 0.08f, 0.09f, 1.0f), false },          // 20.rar
		{ "21.rar: Yzs / d0td Hot Pink", "YZS.GLOW", ImVec4(0.96f, 0.25f, 0.37f, 1.0f), ImVec4(0.07f, 0.04f, 0.09f, 1.0f), false }     // 21.rar
	};

	static void RenderPhobiaLayout();

	// =========================================================================
	// 16. IMGUI ATERNOS (Release 16 - 100% Matching Screenshot 1)
	// =========================================================================
	static void RenderAternosLayout()
	{
		ImGui::SetNextWindowPos(ImVec2(40, 70), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(760, 520), ImGuiCond_FirstUseEver);

		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.06f, 0.08f, 0.10f, 0.98f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.12f, 0.16f, 0.20f, 1.00f));
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.10f, 0.13f, 1.00f));
		ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(0.00f, 0.87f, 0.72f, 1.00f)); // Mint/Cyan #00DFB8
		ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.00f, 0.87f, 0.72f, 1.00f));
		ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0.20f, 1.00f, 0.85f, 1.00f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);

		ImGui::Begin("OBSIDIAN CS:S - Aternos###AternosWnd", &show_menu, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);

		auto draw = ImGui::GetWindowDrawList();
		ImVec2 pos = ImGui::GetWindowPos();
		ImVec2 size = ImGui::GetWindowSize();

		// Left Sidebar (200px)
		draw->AddRectFilled(pos, ImVec2(pos.x + 195, pos.y + size.y), IM_COL32(11, 14, 18, 255), 8.0f, ImDrawFlags_RoundCornersLeft);
		draw->AddLine(ImVec2(pos.x + 195, pos.y), ImVec2(pos.x + 195, pos.y + size.y), IM_COL32(24, 30, 38, 255), 1.0f);

		struct AternosTab { const char* icon; const char* title; const char* desc; int id; };
		const AternosTab at_tabs[] = {
			{ ICON_FA_CROSSHAIRS, "Aimbot", "Shooting is more accur...", 0 },
			{ ICON_FA_EYE, "Visuals", "Changing the look and...", 1 },
			{ ICON_FA_PAINT_BRUSH, "Skins", "Changing characters, w...", 2 },
			{ ICON_FA_COG, "Configs", "Function customization...", 3 },
			{ ICON_FA_SLIDERS_H, "Settings", "Changing the paramet...", 4 }
		};

		static int at_selected_tab = 0;
		ImGui::SetCursorPos(ImVec2(10, 15));
		for (int i = 0; i < (int)IM_ARRAYSIZE(at_tabs); i++)
		{
			bool is_sel = (at_selected_tab == i);
			ImVec2 cur = ImGui::GetCursorScreenPos();

			if (is_sel)
			{
				draw->AddRectFilled(cur, ImVec2(cur.x + 175, cur.y + 54), IM_COL32(16, 26, 32, 255), 6.0f);
				draw->AddRect(cur, ImVec2(cur.x + 175, cur.y + 54), IM_COL32(0, 223, 184, 180), 6.0f);
			}

			// Draw icon inside small box
			draw->AddRectFilled(ImVec2(cur.x + 8, cur.y + 12), ImVec2(cur.x + 38, cur.y + 42), is_sel ? IM_COL32(0, 223, 184, 40) : IM_COL32(20, 25, 32, 255), 6.0f);
			draw->AddText(ImVec2(cur.x + 16, cur.y + 19), is_sel ? IM_COL32(0, 223, 184, 255) : IM_COL32(110, 120, 135, 255), at_tabs[i].icon);

			// Title & Desc
			draw->AddText(ImVec2(cur.x + 46, cur.y + 12), is_sel ? IM_COL32(255, 255, 255, 255) : IM_COL32(140, 150, 165, 255), at_tabs[i].title);
			draw->AddText(ImVec2(cur.x + 46, cur.y + 30), IM_COL32(90, 100, 115, 255), at_tabs[i].desc);

			if (ImGui::InvisibleButton(at_tabs[i].title, ImVec2(175, 54)))
			{
				at_selected_tab = i;
				current_tab = (i == 0) ? 0 : ((i == 1) ? 3 : ((i == 2) ? 4 : 5));
			}
			ImGui::Spacing();
		}

		// Main Content Area
		ImGui::SetCursorPos(ImVec2(210, 15));
		ImGui::BeginChild("AtMainBody", ImVec2(size.x - 225, size.y - 30), false);
		RenderCurrentTabContent(current_tab, 1.0f);
		ImGui::EndChild();

		ImGui::End();

		// Separate Window: ESP PREVIEW (Exact match to Screenshot 1)
		ImGui::SetNextWindowPos(ImVec2(815, 70), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(310, 520), ImGuiCond_FirstUseEver);
		ImGui::Begin("OBSIDIAN CS:S - ESP Preview###AtEspPreviewWnd", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);
		{
			auto esp_draw = ImGui::GetWindowDrawList();
			ImVec2 ep = ImGui::GetWindowPos();
			ImVec2 es = ImGui::GetWindowSize();

			// Header Title
			esp_draw->AddText(font_brand_title ? font_brand_title : ImGui::GetFont(), 18.0f, ImVec2(ep.x + 18, ep.y + 16), IM_COL32(255, 255, 255, 255), "ESP PREVIEW");

			// 3D Player Mannequin Representation
			RenderEspLivePreview(ImVec2(es.x - 30, 360), 0);

			// ESP Overlay Labels around Player
			esp_draw->AddText(ImVec2(ep.x + 50, ep.y + 60), IM_COL32(74, 222, 128, 255), "95%");
			esp_draw->AddText(ImVec2(ep.x + 130, ep.y + 60), IM_COL32(255, 255, 255, 255), "Nickname");
			esp_draw->AddText(ImVec2(ep.x + 245, ep.y + 80), IM_COL32(239, 68, 68, 255), "Bomb");
			esp_draw->AddText(ImVec2(ep.x + 245, ep.y + 105), IM_COL32(250, 204, 21, 255), "50$");
			esp_draw->AddText(ImVec2(ep.x + 245, ep.y + 130), IM_COL32(249, 115, 22, 255), "C4");
			esp_draw->AddText(ImVec2(ep.x + 245, ep.y + 155), IM_COL32(0, 223, 184, 255), "HIT");

			// Bottom filter pill buttons
			ImGui::SetCursorPos(ImVec2(15, 410));
			ImGui::BeginGroup();
			{
				ImGui::TextColored(ImVec4(0.6f, 0.7f, 0.8f, 1.0f), "  Zoomed       Weapon");
				static bool btn_nick = false, btn_wep = false, btn_zoom = true, btn_bomb = true, btn_hp = false;
				if (ImGui::Button("Nickname", ImVec2(60, 22))) btn_nick = !btn_nick; ImGui::SameLine();
				if (ImGui::Button("Weapon", ImVec2(55, 22))) btn_wep = !btn_wep; ImGui::SameLine();
				if (ImGui::Button("Zoom", ImVec2(45, 22))) btn_zoom = !btn_zoom; ImGui::SameLine();
				if (ImGui::Button("Bomb", ImVec2(45, 22))) btn_bomb = !btn_bomb; ImGui::SameLine();
				if (ImGui::Button("HP", ImVec2(35, 22))) btn_hp = !btn_hp;
				ImGui::Spacing();
				ImGui::Button("Money", ImVec2(50, 22)); ImGui::SameLine();
				ImGui::Button("Hit", ImVec2(35, 22)); ImGui::SameLine();
				ImGui::Button("Box", ImVec2(35, 22)); ImGui::SameLine();
				ImGui::Button("C4", ImVec2(35, 22));
			}
			ImGui::EndGroup();
		}
		ImGui::End();

		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor(6);
	}

	// =========================================================================
	// 19. SYNTHETIC / SPACE GALAXY (Release 19 - 100% Matching Screenshot 2)
	// =========================================================================
	// =========================================================================
	// 19. SYNTHETIC / SPACE GALAXY (Release 19 - 100% Interactive & Matching Screenshot 2)
	// =========================================================================
	static int synth_active_tab = 0;
	static bool synth_keybind_popup = false;
	static const char* synth_keybind_target = "Enable ragebot";

	static void RenderSyntheticGalaxyLayout()
	{
		auto draw_bg = ImGui::GetBackgroundDrawList();
		ImVec2 screen_sz = ImGui::GetIO().DisplaySize;

		// 1. Top Right Status Watermark Pill
		draw_bg->AddRectFilled(ImVec2(screen_sz.x - 370, 16), ImVec2(screen_sz.x - 20, 46), IM_COL32(18, 16, 24, 230), 15.0f);
		draw_bg->AddRect(ImVec2(screen_sz.x - 370, 16), ImVec2(screen_sz.x - 20, 46), IM_COL32(45, 40, 60, 200), 15.0f);
		draw_bg->AddText(ImVec2(screen_sz.x - 355, 22), IM_COL32(255, 255, 255, 255), "SYNTHETIC");
		draw_bg->AddText(ImVec2(screen_sz.x - 265, 22), IM_COL32(130, 120, 150, 255), "•  Server  •  144FPS  •  65PING  •  12:15PM");

		// 2. Top Left Honeycomb Selection Window (7 Hexagons: 2 - 3 - 2)
		ImGui::SetNextWindowPos(ImVec2(15, 60), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(180, 200), ImGuiCond_FirstUseEver);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
		ImGui::Begin("OBSIDIAN CS:S - Synthetic Selection###SynthSelectionWnd", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground);
		{
			auto sel_draw = ImGui::GetWindowDrawList();
			auto RenderHexButton = [&](const char* icon, const char* id_name, int id, ImVec2 cur_pos) {
				ImGui::SetCursorPos(cur_pos);
				ImVec2 sp = ImGui::GetCursorScreenPos();
				ImVec2 center(sp.x + 22, sp.y + 22);
				float r = 20.0f;
				bool is_sel = (synth_active_tab == id);

				ImVec2 pts[6];
				for (int i = 0; i < 6; i++)
				{
					float angle = (i * 60.0f) * 3.14159265f / 180.0f;
					pts[i] = ImVec2(center.x + r * cosf(angle), center.y + r * sinf(angle));
				}

				ImGui::InvisibleButton(id_name, ImVec2(44, 44));
				bool hovered = ImGui::IsItemHovered();
				if (ImGui::IsItemClicked()) synth_active_tab = id;

				sel_draw->AddConvexPolyFilled(pts, 6, is_sel ? IM_COL32(45, 28, 70, 255) : (hovered ? IM_COL32(32, 26, 44, 255) : IM_COL32(18, 16, 24, 255)));
				sel_draw->AddPolyline(pts, 6, is_sel ? IM_COL32(168, 85, 247, 255) : (hovered ? IM_COL32(130, 90, 180, 255) : IM_COL32(45, 38, 55, 255)), ImDrawFlags_Closed, is_sel ? 2.0f : 1.5f);
				sel_draw->AddText(ImVec2(center.x - 7, center.y - 7), is_sel ? IM_COL32(235, 205, 255, 255) : IM_COL32(140, 125, 160, 255), icon);
			};

			// 7 Hexagons arranged in authentic Honeycomb formation
			RenderHexButton(ICON_FA_SKULL, "##HexRage", 0, ImVec2(34, 5));
			RenderHexButton(ICON_FA_SHIELD_ALT, "##HexAA", 1, ImVec2(82, 5));

			RenderHexButton(ICON_FA_CROSSHAIRS, "##HexLegit", 2, ImVec2(10, 48));
			RenderHexButton(ICON_FA_COMPACT_DISC, "##HexVis", 3, ImVec2(58, 48));
			RenderHexButton(ICON_FA_FOLDER, "##HexMisc", 4, ImVec2(106, 48));

			RenderHexButton(ICON_FA_CHART_BAR, "##HexCfg", 5, ImVec2(34, 91));
			RenderHexButton(ICON_FA_COG, "##HexSet", 6, ImVec2(82, 91));
		}
		ImGui::End();
		ImGui::PopStyleColor(2);

		// 3. Center Cheat Window (780 x 540)
		ImGui::SetNextWindowPos(ImVec2((screen_sz.x - 780) * 0.5f, 70), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(780, 540), ImGuiCond_FirstUseEver);

		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.06f, 0.05f, 0.08f, 0.98f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.18f, 0.14f, 0.24f, 1.00f));
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.07f, 0.11f, 1.00f));
		ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(0.66f, 0.33f, 0.97f, 1.00f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);

		ImGui::Begin("OBSIDIAN CS:S - Synthetic###SyntheticWnd", &show_menu, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);

		auto draw = ImGui::GetWindowDrawList();
		ImVec2 pos = ImGui::GetWindowPos();
		ImVec2 size = ImGui::GetWindowSize();

		// Vertical Left Strip with Logo and "S Y N T H E T I C"
		draw->AddLine(ImVec2(pos.x + 55, pos.y), ImVec2(pos.x + 55, pos.y + size.y), IM_COL32(35, 28, 48, 255), 1.0f);
		draw->AddText(ImVec2(pos.x + 22, pos.y + 80), IM_COL32(140, 120, 160, 255), "S\n\nY\n\nN\n\nT\n\nH\n\nE\n\nT\n\nI\n\nC");
		draw->AddText(font_brand_title ? font_brand_title : ImGui::GetFont(), 32.0f, ImVec2(pos.x + 12, pos.y + 240), IM_COL32(168, 85, 247, 255), ICON_FA_INFINITY);

		// Helper to draw Fully Interactive Equalizer Bars Slider
		auto DrawEqualizerSlider = [&](const char* label, float* val, float min_v, float max_v, const char* fmt) {
			ImGui::TextColored(ImVec4(0.88f, 0.88f, 0.92f, 1.0f), "%s", label);
			ImGui::SameLine(175);
			char val_buf[32];
			snprintf(val_buf, sizeof(val_buf), fmt, *val);
			ImGui::TextColored(ImVec4(0.70f, 0.40f, 1.00f, 1.0f), "%s", val_buf);
			ImGui::SameLine(225);

			ImVec2 cur = ImGui::GetCursorScreenPos();
			ImGui::InvisibleButton((std::string("##eq_") + label).c_str(), ImVec2(80, 18));

			bool active = ImGui::IsItemActive();
			if (active && ImGui::GetIO().MouseDown[0])
			{
				float mouse_x = ImGui::GetIO().MousePos.x;
				float frac = ImClamp((mouse_x - cur.x) / 80.0f, 0.0f, 1.0f);
				*val = min_v + frac * (max_v - min_v);
			}

			float current_frac = ImClamp((*val - min_v) / (max_v - min_v), 0.0f, 1.0f);
			for (int b = 0; b < 11; b++)
			{
				float b_frac = (float)b / 11.0f;
				bool lit = (b_frac <= current_frac);
				float h = 6.0f + ((b * 3) % 7);
				draw->AddRectFilled(ImVec2(cur.x + b * 7, cur.y + 14 - h), ImVec2(cur.x + b * 7 + 4, cur.y + 14), lit ? IM_COL32(168, 85, 247, 255) : IM_COL32(40, 32, 50, 255), 1.0f);
			}
			ImGui::NewLine();
		};

		// Helper to render Gear Button
		auto RenderGearBtn = [&](const char* target_name) {
			ImGui::SameLine(280);
			if (ImGui::Button((std::string(ICON_FA_COG "##gear_") + target_name).c_str(), ImVec2(24, 22)))
			{
				synth_keybind_target = target_name;
				synth_keybind_popup = true;
			}
		};

		// Honeycomb Tab Routing to full functional tab bodies
		ImGui::SetCursorPos(ImVec2(75, 20));
		ImGui::BeginChild("SynthBodyPanel", ImVec2(size.x - 90, size.y - 40), false);
		int target_subtab = (synth_active_tab == 0) ? 0 : ((synth_active_tab == 1) ? 1 : ((synth_active_tab == 2) ? 2 : ((synth_active_tab == 3) ? 3 : ((synth_active_tab == 4) ? 4 : 5))));
		RenderCurrentTabContent(target_subtab, 1.0f);
		ImGui::EndChild();

		// Floating Keybind Popup Window (When clicking [gear])
		if (synth_keybind_popup)
		{
			ImGui::SetNextWindowSize(ImVec2(240, 160));
			ImGui::SetNextWindowPos(ImVec2(pos.x + size.x * 0.5f - 120, pos.y + size.y * 0.5f - 80));
			ImGui::Begin("Keybind Config###SynthKeybindModal", &synth_keybind_popup, ImGuiWindowFlags_NoCollapse);
			{
				ImGui::TextColored(ImVec4(0.7f, 0.4f, 1.0f, 1.0f), "Bind: %s", synth_keybind_target);
				ImGui::Separator();
				static int bind_mode = 0;
				ImGui::RadioButton("Toggle", &bind_mode, 0); ImGui::SameLine();
				ImGui::RadioButton("Hold", &bind_mode, 1);
				static bool show_in_binds = true;
				ImGui::Checkbox("Show in Keybinds list", &show_in_binds);
				if (ImGui::Button("Close", ImVec2(220, 24))) synth_keybind_popup = false;
			}
			ImGui::End();
		}

		ImGui::End();
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor(4);
	}

	// =========================================================================
	// LAYOUT 5: FATALITY.WIN OFFICIAL HUD (CYBER PINK / CRIMSON AESTHETIC)
	// =========================================================================
	static void RenderFatalityLayout()
	{
		static int fat_tab = 0; // 0: Rage, 1: Legit, 2: Visuals, 3: Misc, 4: Skins, 5: Configs, 6: Scripts
		static int fat_weapon_subtab = 0; // 0: Auto, 1: Scout, 2: AWP, 3: Deagle, 4: Pistols, 5: Rifles, 6: SMG, 7: Heavy

		ImGui::SetNextWindowPos(ImVec2(80, 50), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(860, 680), ImGuiCond_FirstUseEver);

		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.067f, 0.059f, 0.090f, 0.98f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.180f, 0.140f, 0.250f, 1.00f));
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.086f, 0.075f, 0.122f, 0.96f));
		ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(0.97f, 0.00f, 0.31f, 1.00f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);

		ImGui::Begin("FATALITY.WIN - OBSIDIAN###FatalityMainWnd", &show_menu, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);

		ImDrawList* draw = ImGui::GetWindowDrawList();
		ImVec2 win_pos = ImGui::GetWindowPos();
		ImVec2 win_size = ImGui::GetWindowSize();

		// 1. Fatality Background Particle System (Drifting glowing pink/crimson cubes & particles)
		struct Particle
		{
			float x, y, vx, vy, sz, alpha, rot;
		};
		static std::vector<Particle> particles;
		if (particles.empty())
		{
			for (int i = 0; i < 48; i++)
			{
				particles.push_back({
					(float)(rand() % 860),
					(float)(rand() % 680),
					((rand() % 100) - 50) * 0.25f,
					-((rand() % 60) + 20) * 0.35f,
					(float)((rand() % 5) + 3),
					(float)((rand() % 60) + 20) / 255.0f,
					(float)(rand() % 360)
				});
			}
		}

		float dt = ImGui::GetIO().DeltaTime;
		for (auto& p : particles)
		{
			p.x += p.vx * dt;
			p.y += p.vy * dt;
			p.rot += 30.0f * dt;
			if (p.y < 0) { p.y = win_size.y; p.x = (float)(rand() % (int)win_size.x); }
			if (p.x < 0) p.x = win_size.x;
			if (p.x > win_size.x) p.x = 0;

			ImU32 pcol = IM_COL32(248, 0, 79, (int)(p.alpha * 120));
			draw->AddRectFilled(
				ImVec2(win_pos.x + p.x, win_pos.y + p.y),
				ImVec2(win_pos.x + p.x + p.sz, win_pos.y + p.y + p.sz),
				pcol, 1.0f
			);
		}

		// 2. Glowing Gradient Line Across Window Top
		draw->AddRectFilledMultiColor(
			win_pos,
			ImVec2(win_pos.x + win_size.x, win_pos.y + 3.5f),
			IM_COL32(248, 0, 79, 255), IM_COL32(166, 0, 53, 255),
			IM_COL32(248, 0, 79, 255), IM_COL32(166, 0, 53, 255)
		);

		// 3. Top Header Bar (Height: 52px)
		// Left: Glitch Logo "FATALITY" + "OBSIDIAN"
		static float glitch_timer = 0.0f;
		glitch_timer += dt;
		float glitch_offset = (std::sin(glitch_timer * 12.0f) > 0.85f) ? 1.5f : 0.0f;

		// Chromatic Aberration Red/Cyan Shadow
		draw->AddText(ImGui::GetFont(), 20.0f, ImVec2(win_pos.x + 22 - glitch_offset, win_pos.y + 14), IM_COL32(0, 220, 255, 120), "FATALITY");
		draw->AddText(ImGui::GetFont(), 20.0f, ImVec2(win_pos.x + 22 + glitch_offset, win_pos.y + 14), IM_COL32(248, 0, 79, 255), "FATALITY");
		draw->AddText(ImGui::GetFont(), 10.0f, ImVec2(win_pos.x + 115, win_pos.y + 20), IM_COL32(180, 160, 200, 200), "OBSIDIAN CS:S");

		// Header Separator Line
		draw->AddLine(
			ImVec2(win_pos.x, win_pos.y + 48),
			ImVec2(win_pos.x + win_size.x, win_pos.y + 48),
			IM_COL32(32, 26, 46, 255), 1.0f
		);

		// Horizontal Primary Navigation Tabs (Pills)
		const char* tabs[] = { "RAGE", "ANTI-AIM", "LEGIT", "VISUALS", "MISC", "SETTINGS" };
		float tab_start_x = 220.0f;
		float tab_w = 78.0f;
		float tab_h = 28.0f;

		for (int i = 0; i < IM_ARRAYSIZE(tabs); i++)
		{
			bool active = (fat_tab == i);
			ImVec2 btn_pos(win_pos.x + tab_start_x + i * (tab_w + 6), win_pos.y + 10);
			ImRect tab_bb(btn_pos, ImVec2(btn_pos.x + tab_w, btn_pos.y + tab_h));

			ImGui::SetCursorScreenPos(btn_pos);
			if (ImGui::InvisibleButton((std::string("##FatTab_") + tabs[i]).c_str(), ImVec2(tab_w, tab_h)))
			{
				fat_tab = i;
			}

			bool hovered = ImGui::IsItemHovered();
			if (active)
			{
				draw->AddRectFilled(tab_bb.Min, tab_bb.Max, IM_COL32(248, 0, 79, 45), 4.0f);
				draw->AddRect(tab_bb.Min, tab_bb.Max, IM_COL32(248, 0, 79, 180), 4.0f, 0, 1.0f);
				draw->AddRectFilled(ImVec2(tab_bb.Min.x + 10, tab_bb.Max.y - 2), ImVec2(tab_bb.Max.x - 10, tab_bb.Max.y), IM_COL32(248, 0, 79, 255), 1.0f);
			}
			else if (hovered)
			{
				draw->AddRectFilled(tab_bb.Min, tab_bb.Max, IM_COL32(255, 255, 255, 12), 4.0f);
			}

			ImVec2 txt_sz = ImGui::CalcTextSize(tabs[i]);
			draw->AddText(
				ImVec2(tab_bb.GetCenter().x - txt_sz.x * 0.5f, tab_bb.GetCenter().y - txt_sz.y * 0.5f),
				active ? IM_COL32(255, 255, 255, 255) : (hovered ? IM_COL32(220, 210, 235, 255) : IM_COL32(140, 130, 155, 255)),
				tabs[i]
			);
		}

		// User Profile Status Badge (Right)
		char status_buf[64];
		snprintf(status_buf, sizeof(status_buf), "LO | %.0f FPS", ImGui::GetIO().Framerate);
		ImVec2 stat_sz = ImGui::CalcTextSize(status_buf);
		draw->AddRectFilled(
			ImVec2(win_pos.x + win_size.x - stat_sz.x - 30, win_pos.y + 12),
			ImVec2(win_pos.x + win_size.x - 14, win_pos.y + 36),
			IM_COL32(20, 16, 28, 200), 12.0f
		);
		draw->AddCircleFilled(ImVec2(win_pos.x + win_size.x - stat_sz.x - 18, win_pos.y + 24), 3.5f, IM_COL32(248, 0, 79, 255));
		draw->AddText(ImVec2(win_pos.x + win_size.x - stat_sz.x - 8, win_pos.y + 17), IM_COL32(210, 200, 225, 255), status_buf);

		// 4. Secondary Sub-Tab Navigation Bar (Weapon Groups for Rage / Legit)
		float content_y = 56.0f;
		if (fat_tab == 0 || fat_tab == 2)
		{
			const char* weapons[] = { "AUTO", "SCOUT", "AWP", "DEAGLE", "PISTOLS", "RIFLES", "SMG", "HEAVY" };
			float sub_w = 68.0f;
			float sub_h = 24.0f;
			float sub_start_x = 20.0f;

			for (int w = 0; w < IM_ARRAYSIZE(weapons); w++)
			{
				bool sub_active = (fat_weapon_subtab == w);
				ImVec2 sub_pos(win_pos.x + sub_start_x + w * (sub_w + 4), win_pos.y + 54);
				ImRect sub_bb(sub_pos, ImVec2(sub_pos.x + sub_w, sub_pos.y + sub_h));

				ImGui::SetCursorScreenPos(sub_pos);
				if (ImGui::InvisibleButton((std::string("##FatSub_") + weapons[w]).c_str(), ImVec2(sub_w, sub_h)))
				{
					fat_weapon_subtab = w;
				}

				bool sub_hov = ImGui::IsItemHovered();
				if (sub_active)
				{
					draw->AddRectFilled(sub_bb.Min, sub_bb.Max, IM_COL32(40, 25, 55, 255), 3.0f);
					draw->AddRect(sub_bb.Min, sub_bb.Max, IM_COL32(248, 0, 79, 160), 3.0f, 0, 1.0f);
				}
				else if (sub_hov)
				{
					draw->AddRectFilled(sub_bb.Min, sub_bb.Max, IM_COL32(28, 22, 38, 200), 3.0f);
				}

				ImVec2 txt_sz = ImGui::CalcTextSize(weapons[w]);
				draw->AddText(
					ImVec2(sub_bb.GetCenter().x - txt_sz.x * 0.5f, sub_bb.GetCenter().y - txt_sz.y * 0.5f),
					sub_active ? IM_COL32(248, 0, 79, 255) : (sub_hov ? IM_COL32(210, 200, 225, 255) : IM_COL32(120, 110, 135, 255)),
					weapons[w]
				);
			}

			content_y = 86.0f;
		}

		// 5. Main Body Container
		ImGui::SetCursorPos(ImVec2(16, content_y));
		ImGui::BeginChild("FatalityContentContainer", ImVec2(win_size.x - 32, win_size.y - content_y - 14), false);
		{
			switch (fat_tab)
			{
			case 0: RenderRagebotTab(1.0f); break;
			case 1: RenderAntiAimTab(1.0f); break;
			case 2: RenderLegitbotTab(1.0f); break;
			case 3: RenderPlayersEspTab(1.0f); break;
			case 4: RenderMiscExploitsTab(1.0f); break;
			case 5: default: RenderSettingsTab(1.0f); break;
			}
		}
		ImGui::EndChild();

		ImGui::End();
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor(4);
	}

	// =========================================================================
	// LAYOUT 6: OBSIDIAN STUDIO v4.0 (MATTE DARK / ICE CYAN & TEAL)
	// =========================================================================
	static void RenderObsidianLayout()
	{
		static int obs_tab = 3; // Default to Players & ESP so user sees 3D preview right away
		static float nav_indicator_y = -1.0f;

		const ImU32 col_sidebar = IM_COL32(13, 17, 24, 255);
		const ImU32 col_header  = IM_COL32(14, 18, 26, 255);
		const ImU32 col_card    = IM_COL32(17, 21, 30, 255);
		const ImU32 col_border  = IM_COL32(35, 43, 59, 255);
		const ImU32 col_cyan    = IM_COL32(56, 189, 248, 255);
		const ImU32 col_teal    = IM_COL32(45, 212, 191, 255);
		const ImU32 col_green   = IM_COL32(16, 185, 129, 255);
		const ImU32 col_bright  = IM_COL32(241, 245, 249, 255);
		const ImU32 col_dim     = IM_COL32(139, 149, 168, 255);

		ImGui::SetNextWindowPos(ImVec2(320, 120), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(920, 620), ImGuiCond_FirstUseEver);

		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.043f, 0.051f, 0.071f, 0.99f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.137f, 0.169f, 0.231f, 1.00f));
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.063f, 0.078f, 0.114f, 0.98f));
		ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(0.220f, 0.741f, 0.973f, 1.00f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));

		if (ImGui::Begin("OBSIDIAN Studio###ObsidianMainWnd", &show_menu, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar))
		{
			ImDrawList* dl = ImGui::GetWindowDrawList();
			ImVec2 win_pos = ImGui::GetWindowPos();
			ImVec2 win_size = ImGui::GetWindowSize();
			float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);

			const float sidebar_w = 196.0f;
			const float header_h = 52.0f;

			// Top gradient accent strip (2.5px)
			dl->AddRectFilledMultiColor(
				win_pos,
				ImVec2(win_pos.x + win_size.x, win_pos.y + 3.0f),
				col_cyan, col_teal, col_teal, col_cyan
			);

			// Sidebar background & divider
			dl->AddRectFilled(
				ImVec2(win_pos.x, win_pos.y + 3.0f),
				ImVec2(win_pos.x + sidebar_w, win_pos.y + win_size.y),
				col_sidebar
			);
			dl->AddLine(
				ImVec2(win_pos.x + sidebar_w, win_pos.y + 3.0f),
				ImVec2(win_pos.x + sidebar_w, win_pos.y + win_size.y),
				col_border, 1.0f
			);

			// Header background & divider
			dl->AddRectFilled(
				ImVec2(win_pos.x + sidebar_w + 1.0f, win_pos.y + 3.0f),
				ImVec2(win_pos.x + win_size.x, win_pos.y + header_h),
				col_header
			);
			dl->AddLine(
				ImVec2(win_pos.x + sidebar_w, win_pos.y + header_h),
				ImVec2(win_pos.x + win_size.x, win_pos.y + header_h),
				col_border, 1.0f
			);

			// Brand header inside sidebar
			ImVec2 pc(win_pos.x + 28.0f, win_pos.y + 30.0f);
			ImVec2 prism_outer[3] = {
				ImVec2(pc.x, pc.y - 12.0f),
				ImVec2(pc.x + 12.0f, pc.y + 9.0f),
				ImVec2(pc.x - 12.0f, pc.y + 9.0f)
			};
			dl->AddConvexPolyFilled(prism_outer, 3, IM_COL32(56, 189, 248, 36));
			dl->AddPolyline(prism_outer, 3, col_cyan, ImDrawFlags_Closed, 1.8f);
			dl->AddLine(ImVec2(pc.x, pc.y - 12.0f), ImVec2(pc.x, pc.y + 9.0f), col_teal, 1.2f);
			dl->AddCircleFilled(ImVec2(pc.x, pc.y + 2.0f), 2.5f, col_bright);

			if (font_brand_title)
				dl->AddText(font_brand_title, 16.0f, ImVec2(win_pos.x + 48.0f, win_pos.y + 15.0f), col_bright, "OBSIDIAN");
			else
				dl->AddText(ImVec2(win_pos.x + 48.0f, win_pos.y + 16.0f), col_bright, "OBSIDIAN");
			dl->AddText(ImVec2(win_pos.x + 48.0f, win_pos.y + 33.0f), col_teal, "OBSIDIAN v4.0");
			dl->AddLine(ImVec2(win_pos.x + 14.0f, win_pos.y + 56.0f), ImVec2(win_pos.x + sidebar_w - 14.0f, win_pos.y + 56.0f), col_border, 1.0f);

			struct NavItem { int id; const char* name; const char* desc; const char* tag; };
			const NavItem combat_items[] = {
				{ 0, "Ragebot", "Hitscan, autowall, recoil & spread control", "R" },
				{ 1, "Anti-Aim", "Pitch/yaw desync & spinbot configuration", "A" },
				{ 2, "Legitbot", "Smooth aimbot, backtrack & triggerbot", "L" }
			};
			const NavItem visual_items[] = {
				{ 3, "Players & ESP", "2D/3D overlays, chams, models & accessories", "V" }
			};
			const NavItem system_items[] = {
				{ 4, "Misc & Exploits", "Movement helpers, fakelag & bypasses", "M" },
				{ 5, "Settings & UI", "Layout switcher, themes, keybinds & configs", "S" }
			};

			const char* active_title = "Players & ESP";
			const char* active_desc = "2D/3D overlays, chams, models & accessories";
			float target_indicator_y = win_pos.y + 84.0f;

			auto DrawNavSection = [&](const char* section_label, const NavItem* items, int count, float& cur_y) {
				dl->AddText(ImVec2(win_pos.x + 18.0f, cur_y), IM_COL32(96, 108, 128, 255), section_label);
				cur_y += 18.0f;

				for (int i = 0; i < count; i++)
				{
					const auto& it = items[i];
					bool active = (obs_tab == it.id);
					ImVec2 btn_min(win_pos.x + 12.0f, cur_y);
					ImVec2 btn_max(win_pos.x + sidebar_w - 12.0f, cur_y + 34.0f);

					ImGui::SetCursorScreenPos(btn_min);
					if (ImGui::InvisibleButton((std::string("##ObsNav_") + it.name).c_str(), ImVec2(sidebar_w - 24.0f, 34.0f)))
					{
						obs_tab = it.id;
					}
					bool hov = ImGui::IsItemHovered();

					if (active)
					{
						dl->AddRectFilled(btn_min, btn_max, IM_COL32(25, 35, 52, 255), 6.0f);
						dl->AddRect(btn_min, btn_max, IM_COL32(56, 189, 248, 95), 6.0f);
						active_title = it.name;
						active_desc = it.desc;
						target_indicator_y = btn_min.y + 7.0f;
					}
					else if (hov)
					{
						dl->AddRectFilled(btn_min, btn_max, IM_COL32(22, 28, 40, 220), 6.0f);
					}

					// Minimalist icon chip
					ImVec2 ic_min(btn_min.x + 9.0f, btn_min.y + 8.0f);
					ImVec2 ic_max(ic_min.x + 18.0f, ic_min.y + 18.0f);
					dl->AddRectFilled(ic_min, ic_max, active ? IM_COL32(56, 189, 248, 45) : IM_COL32(30, 38, 52, 200), 4.0f);
					ImVec2 tsz = ImGui::CalcTextSize(it.tag);
					dl->AddText(ImVec2((ic_min.x + ic_max.x - tsz.x) * 0.5f, (ic_min.y + ic_max.y - tsz.y) * 0.5f), active ? col_cyan : col_dim, it.tag);

					dl->AddText(ImVec2(btn_min.x + 35.0f, btn_min.y + 10.0f), active ? col_bright : (hov ? IM_COL32(210, 220, 235, 255) : col_dim), it.name);
					cur_y += 40.0f;
				}
				cur_y += 10.0f;
			};

			float nav_y = win_pos.y + 70.0f;
			DrawNavSection("COMBAT", combat_items, IM_ARRAYSIZE(combat_items), nav_y);
			DrawNavSection("VISUALS", visual_items, IM_ARRAYSIZE(visual_items), nav_y);
			DrawNavSection("SYSTEM", system_items, IM_ARRAYSIZE(system_items), nav_y);

			// Smooth animated left accent indicator
			if (nav_indicator_y < 0.0f) nav_indicator_y = target_indicator_y;
			nav_indicator_y += (target_indicator_y - nav_indicator_y) * std::min(dt * 18.0f, 1.0f);
			dl->AddRectFilled(
				ImVec2(win_pos.x + 12.0f, nav_indicator_y),
				ImVec2(win_pos.x + 15.5f, nav_indicator_y + 20.0f),
				col_cyan, 2.0f
			);

			// Sidebar Bottom Footer Card
			ImVec2 ft_min(win_pos.x + 12.0f, win_pos.y + win_size.y - 56.0f);
			ImVec2 ft_max(win_pos.x + sidebar_w - 12.0f, win_pos.y + win_size.y - 12.0f);
			dl->AddRectFilled(ft_min, ft_max, col_card, 8.0f);
			dl->AddRect(ft_min, ft_max, col_border, 8.0f);
			dl->AddCircleFilled(ImVec2(ft_min.x + 18.0f, ft_min.y + 22.0f), 11.0f, IM_COL32(56, 189, 248, 36));
			dl->AddCircle(ImVec2(ft_min.x + 18.0f, ft_min.y + 22.0f), 11.0f, col_cyan, 20, 1.2f);
			dl->AddText(ImVec2(ft_min.x + 11.0f, ft_min.y + 15.0f), col_bright, "MG");
			dl->AddText(ImVec2(ft_min.x + 36.0f, ft_min.y + 8.0f), col_bright, "MinhG  •  VIP");
			char fps_line[48];
			std::snprintf(fps_line, sizeof(fps_line), "%.0f FPS", ImGui::GetIO().Framerate);
			dl->AddCircleFilled(ImVec2(ft_min.x + 40.0f, ft_min.y + 30.0f), 3.0f, col_green);
			dl->AddText(ImVec2(ft_min.x + 48.0f, ft_min.y + 23.0f), col_dim, fps_line);

			// Top Header Bar Content
			dl->AddText(ImVec2(win_pos.x + sidebar_w + 18.0f, win_pos.y + 11.0f), col_bright, active_title);
			dl->AddText(ImVec2(win_pos.x + sidebar_w + 18.0f, win_pos.y + 29.0f), col_dim, active_desc);

			// Right side status pill + Next Layout button
			const char* env_pill = "CS:S v92  •  66T";
			ImVec2 ep_sz = ImGui::CalcTextSize(env_pill);
			float ep_w = ep_sz.x + 26.0f;
			ImVec2 ep_min(win_pos.x + win_size.x - 14.0f - 104.0f - 10.0f - ep_w, win_pos.y + 15.0f);
			ImVec2 ep_max(ep_min.x + ep_w, ep_min.y + 24.0f);
			dl->AddRectFilled(ep_min, ep_max, IM_COL32(20, 26, 38, 255), 12.0f);
			dl->AddRect(ep_min, ep_max, col_border, 12.0f);
			dl->AddCircleFilled(ImVec2(ep_min.x + 11.0f, ep_min.y + 12.0f), 3.5f, col_teal);
			dl->AddText(ImVec2(ep_min.x + 20.0f, ep_min.y + 5.0f), col_bright, env_pill);

			ImVec2 nl_pos(win_pos.x + win_size.x - 118.0f, win_pos.y + 15.0f);
			ImGui::SetCursorScreenPos(nl_pos);
			if (ImGui::InvisibleButton("##ObsNextLayout", ImVec2(104.0f, 24.0f)))
			{
				current_layout = (current_layout + 1) % 7;
			}
			bool nl_hov = ImGui::IsItemHovered();
			dl->AddRectFilled(nl_pos, ImVec2(nl_pos.x + 104.0f, nl_pos.y + 24.0f), nl_hov ? IM_COL32(56, 189, 248, 55) : IM_COL32(22, 28, 40, 255), 6.0f);
			dl->AddRect(nl_pos, ImVec2(nl_pos.x + 104.0f, nl_pos.y + 24.0f), nl_hov ? col_cyan : col_border, 6.0f);
			ImVec2 nl_sz = ImGui::CalcTextSize("Next Layout");
			dl->AddText(ImVec2(nl_pos.x + (104.0f - nl_sz.x) * 0.5f, nl_pos.y + (24.0f - nl_sz.y) * 0.5f), nl_hov ? col_bright : col_cyan, "Next Layout");

			// Main Body Area
			ImGui::SetCursorPos(ImVec2(sidebar_w + 14.0f, header_h + 12.0f));
			ImGui::BeginChild("ObsidianContent", ImVec2(win_size.x - sidebar_w - 28.0f, win_size.y - header_h - 24.0f), false);
			{
				switch (obs_tab)
				{
				case 0: RenderRagebotTab(1.0f); break;
				case 1: RenderAntiAimTab(1.0f); break;
				case 2: RenderLegitbotTab(1.0f); break;
				case 3: RenderPlayersEspTab(1.0f); break;
				case 4: RenderMiscExploitsTab(1.0f); break;
				case 5: default: RenderSettingsTab(1.0f); break;
				}
			}
			ImGui::EndChild();
		}
		ImGui::End();
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor(4);
	}

	// =========================================================================
	// LAYOUT 7: NEVERLOSE CS2 v4 (DARK / BLUE / LIGHT + CUSTOM IMDRAWLIST)
	// =========================================================================
	struct NLPalette
	{
		ImU32 win, sidebar, header, card, elev, border, border_strong, divider;
		ImU32 text, text_dim, accent, accent2, switch_off, thumb_off, track_off;
		ImVec4 win_v, card_v, elev_v, border_v, text_v, dim_v, accent_v;
		const char* mode_name;
	};

	static NLPalette GetNLPalette(int mode)
	{
		NLPalette p = {};
		if (mode == 1) // Classic Neverlose Blue
		{
			p.mode_name     = "Blue";
			p.win           = IM_COL32(7, 16, 30, 248);
			p.sidebar       = IM_COL32(5, 11, 22, 252);
			p.header        = IM_COL32(9, 20, 38, 245);
			p.card          = IM_COL32(12, 24, 42, 245);
			p.elev          = IM_COL32(18, 34, 58, 255);
			p.border        = IM_COL32(120, 175, 255, 28);
			p.border_strong = IM_COL32(120, 175, 255, 58);
			p.divider       = IM_COL32(120, 175, 255, 20);
			p.text          = IM_COL32(234, 242, 255, 255);
			p.text_dim      = IM_COL32(123, 147, 184, 255);
			p.accent        = IM_COL32(0, 180, 255, 255);
			p.accent2       = IM_COL32(0, 119, 230, 255);
			p.switch_off    = IM_COL32(30, 48, 76, 255);
			p.thumb_off     = IM_COL32(157, 182, 218, 255);
			p.track_off     = IM_COL32(30, 48, 76, 255);
			p.win_v         = ImVec4(0.027f, 0.063f, 0.118f, 0.97f);
			p.card_v        = ImVec4(0.047f, 0.094f, 0.165f, 0.97f);
			p.elev_v        = ImVec4(0.071f, 0.133f, 0.227f, 1.00f);
			p.border_v      = ImVec4(0.471f, 0.686f, 1.000f, 0.12f);
			p.text_v        = ImVec4(0.918f, 0.949f, 1.000f, 1.00f);
			p.dim_v         = ImVec4(0.482f, 0.576f, 0.722f, 1.00f);
			p.accent_v      = ImVec4(0.000f, 0.706f, 1.000f, 1.00f);
		}
		else if (mode == 2) // Neverlose Light
		{
			p.mode_name     = "Light";
			p.win           = IM_COL32(244, 246, 250, 252);
			p.sidebar       = IM_COL32(234, 238, 246, 255);
			p.header        = IM_COL32(249, 250, 253, 255);
			p.card          = IM_COL32(255, 255, 255, 255);
			p.elev          = IM_COL32(240, 243, 249, 255);
			p.border        = IM_COL32(15, 23, 42, 24);
			p.border_strong = IM_COL32(15, 23, 42, 46);
			p.divider       = IM_COL32(15, 23, 42, 16);
			p.text          = IM_COL32(17, 24, 39, 255);
			p.text_dim      = IM_COL32(100, 116, 139, 255);
			p.accent        = IM_COL32(0, 119, 230, 255);
			p.accent2       = IM_COL32(0, 88, 196, 255);
			p.switch_off    = IM_COL32(203, 213, 225, 255);
			p.thumb_off     = IM_COL32(255, 255, 255, 255);
			p.track_off     = IM_COL32(203, 213, 225, 255);
			p.win_v         = ImVec4(0.957f, 0.965f, 0.980f, 0.99f);
			p.card_v        = ImVec4(1.000f, 1.000f, 1.000f, 1.00f);
			p.elev_v        = ImVec4(0.941f, 0.953f, 0.976f, 1.00f);
			p.border_v      = ImVec4(0.059f, 0.090f, 0.165f, 0.10f);
			p.text_v        = ImVec4(0.067f, 0.094f, 0.153f, 1.00f);
			p.dim_v         = ImVec4(0.392f, 0.455f, 0.545f, 1.00f);
			p.accent_v      = ImVec4(0.000f, 0.467f, 0.902f, 1.00f);
		}
		else // Neverlose CS2 v4 Dark (Default)
		{
			p.mode_name     = "Dark";
			p.win           = IM_COL32(11, 13, 18, 248);
			p.sidebar       = IM_COL32(8, 10, 14, 252);
			p.header        = IM_COL32(13, 16, 22, 245);
			p.card          = IM_COL32(17, 20, 28, 245);
			p.elev          = IM_COL32(23, 27, 38, 255);
			p.border        = IM_COL32(255, 255, 255, 17);
			p.border_strong = IM_COL32(255, 255, 255, 34);
			p.divider       = IM_COL32(255, 255, 255, 12);
			p.text          = IM_COL32(230, 236, 245, 255);
			p.text_dim      = IM_COL32(121, 132, 153, 255);
			p.accent        = IM_COL32(0, 149, 255, 255);
			p.accent2       = IM_COL32(0, 112, 224, 255);
			p.switch_off    = IM_COL32(38, 42, 54, 255);
			p.thumb_off     = IM_COL32(154, 165, 184, 255);
			p.track_off     = IM_COL32(34, 38, 49, 255);
			p.win_v         = ImVec4(0.043f, 0.051f, 0.071f, 0.98f);
			p.card_v        = ImVec4(0.067f, 0.078f, 0.110f, 0.98f);
			p.elev_v        = ImVec4(0.090f, 0.106f, 0.149f, 1.00f);
			p.border_v      = ImVec4(1.000f, 1.000f, 1.000f, 0.07f);
			p.text_v        = ImVec4(0.902f, 0.925f, 0.961f, 1.00f);
			p.dim_v         = ImVec4(0.475f, 0.518f, 0.600f, 1.00f);
			p.accent_v      = ImVec4(0.000f, 0.584f, 1.000f, 1.00f);
		}
		return p;
	}

	static ImU32 NLLerpCol(ImU32 a, ImU32 b, float t)
	{
		t = std::max(0.0f, std::min(1.0f, t));
		int ar = (a >> IM_COL32_R_SHIFT) & 0xFF, ag = (a >> IM_COL32_G_SHIFT) & 0xFF, ab = (a >> IM_COL32_B_SHIFT) & 0xFF, aa = (a >> IM_COL32_A_SHIFT) & 0xFF;
		int br = (b >> IM_COL32_R_SHIFT) & 0xFF, bg = (b >> IM_COL32_G_SHIFT) & 0xFF, bb = (b >> IM_COL32_B_SHIFT) & 0xFF, ba = (b >> IM_COL32_A_SHIFT) & 0xFF;
		return IM_COL32((int)(ar + (br - ar) * t), (int)(ag + (bg - ag) * t), (int)(ab + (bb - ab) * t), (int)(aa + (ba - aa) * t));
	}

	static void NLBeginCard(const char* id, const char* title, const char* badge, const NLPalette& p, float width, float height)
	{
		ImGui::PushStyleColor(ImGuiCol_ChildBg, p.card_v);
		ImGui::PushStyleColor(ImGuiCol_Border, p.border_v);
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
		ImGui::BeginChild(id, ImVec2(width, height), true);
		ImDrawList* dl = ImGui::GetWindowDrawList();
		ImVec2 cp = ImGui::GetCursorScreenPos();
		float inner_w = ImGui::GetContentRegionAvail().x;
		dl->AddText(ImVec2(cp.x, cp.y + 1.0f), p.text_dim, title);
		if (badge && badge[0])
		{
			ImVec2 bs = ImGui::CalcTextSize(badge);
			ImVec2 bmin(cp.x + inner_w - bs.x - 10.0f, cp.y - 1.0f);
			ImVec2 bmax(cp.x + inner_w, cp.y + bs.y + 3.0f);
			ImU32 badge_bg = (p.accent & 0x00FFFFFF) | (32u << IM_COL32_A_SHIFT);
			dl->AddRectFilled(bmin, bmax, badge_bg, 4.0f);
			dl->AddText(ImVec2(bmin.x + 5.0f, bmin.y + 2.0f), p.accent, badge);
		}
		ImGui::Dummy(ImVec2(inner_w, 20.0f));
		dl->AddLine(ImVec2(cp.x, cp.y + 20.0f), ImVec2(cp.x + inner_w, cp.y + 20.0f), p.border, 1.0f);
		ImGui::Dummy(ImVec2(0, 4.0f));
	}

	static void NLEndCard()
	{
		ImGui::EndChild();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(2);
	}

	static bool NLColorDot(const char* id, color& col, const NLPalette& p)
	{
		float c[3] = { col.r / 255.0f, col.g / 255.0f, col.b / 255.0f };
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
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

	// Custom 32x16 Neverlose CS2 v4 toggle row (optional inline color dot & gear popup)
	static bool NLToggleRow(const char* label, bool* v, const NLPalette& p, color* inline_col = nullptr, const char* gear_popup_id = nullptr)
	{
		ImGuiWindow* win = ImGui::GetCurrentWindow();
		if (win->SkipItems) return false;

		ImDrawList* dl = win->DrawList;
		float row_w = ImGui::GetContentRegionAvail().x;
		const float row_h = 24.0f;
		ImVec2 pos = ImGui::GetCursorScreenPos();
		ImVec2 text_sz = ImGui::CalcTextSize(label);
		dl->AddText(ImVec2(pos.x, pos.y + (row_h - text_sz.y) * 0.5f), p.text, label);

		float sw_w = 32.0f, sw_h = 16.0f;
		float right_x = pos.x + row_w;

		ImGuiID id = win->GetID(label);
		ImVec2 sw_pos(right_x - sw_w, pos.y + (row_h - sw_h) * 0.5f);
		ImGui::SetCursorScreenPos(sw_pos);
		bool pressed = ImGui::InvisibleButton((std::string("##nlsw_") + label).c_str(), ImVec2(sw_w, sw_h));
		if (pressed) *v = !*v;
		bool hov = ImGui::IsItemHovered();

		static std::unordered_map<ImGuiID, float> nl_anim;
		float& t = nl_anim[id];
		float dt = std::min(std::min(ImGui::GetIO().DeltaTime, 0.05f) * 18.0f, 1.0f);
		t += ((*v ? 1.0f : 0.0f) - t) * dt;
		if (std::abs((*v ? 1.0f : 0.0f) - t) < 0.005f) t = *v ? 1.0f : 0.0f;

		ImU32 bg = NLLerpCol(hov ? p.elev : p.switch_off, p.accent, t);
		dl->AddRectFilled(sw_pos, ImVec2(sw_pos.x + sw_w, sw_pos.y + sw_h), bg, sw_h * 0.5f);
		dl->AddRect(sw_pos, ImVec2(sw_pos.x + sw_w, sw_pos.y + sw_h), p.border, sw_h * 0.5f);
		float kx = sw_pos.x + 8.0f + t * (sw_w - 16.0f);
		dl->AddCircleFilled(ImVec2(kx, sw_pos.y + 8.0f), 5.2f, NLLerpCol(p.thumb_off, IM_COL32(255, 255, 255, 255), t));

		float extra_x = sw_pos.x - 8.0f;
		if (gear_popup_id)
		{
			extra_x -= 20.0f;
			ImGui::SetCursorScreenPos(ImVec2(extra_x, pos.y + 2.0f));
			if (ImGui::InvisibleButton((std::string("##nlgr_") + label).c_str(), ImVec2(20.0f, 20.0f)))
				ImGui::OpenPopup(gear_popup_id);
			bool gh = ImGui::IsItemHovered();
			if (gh)
				dl->AddRectFilled(ImVec2(extra_x, pos.y + 2.0f), ImVec2(extra_x + 20.0f, pos.y + 22.0f), (p.accent & 0x00FFFFFF) | (35u << 24), 4.0f);
			// Crisp drawn gear icon
			ImVec2 gc(extra_x + 10.0f, pos.y + 12.0f);
			ImU32 gcol = gh ? p.accent : p.text_dim;
			dl->AddCircle(gc, 4.2f, gcol, 12, 1.4f);
			for (int k = 0; k < 6; k++)
			{
				float a = k * 1.0471975f;
				dl->AddLine(ImVec2(gc.x + cosf(a) * 4.5f, gc.y + sinf(a) * 4.5f), ImVec2(gc.x + cosf(a) * 6.5f, gc.y + sinf(a) * 6.5f), gcol, 1.5f);
			}
			extra_x -= 4.0f;
		}
		if (inline_col)
		{
			extra_x -= 18.0f;
			ImGui::SetCursorScreenPos(ImVec2(extra_x, pos.y + 3.0f));
			NLColorDot((std::string("##nlcol_") + label).c_str(), *inline_col, p);
		}

		// Subtle divider + advance cursor
		dl->AddLine(ImVec2(pos.x, pos.y + row_h), ImVec2(right_x, pos.y + row_h), p.divider, 1.0f);
		ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + row_h + 2.0f));
		return pressed;
	}

	static bool NLSliderFloatRow(const char* label, float* v, float vmin, float vmax, const char* fmt, const NLPalette& p)
	{
		ImGuiWindow* win = ImGui::GetCurrentWindow();
		if (win->SkipItems) return false;
		ImDrawList* dl = win->DrawList;
		float row_w = ImGui::GetContentRegionAvail().x;
		ImVec2 pos = ImGui::GetCursorScreenPos();

		char val_buf[48];
		snprintf(val_buf, sizeof(val_buf), fmt, *v);
		ImVec2 vsz = ImGui::CalcTextSize(val_buf);
		dl->AddText(pos, p.text, label);
		ImVec2 pmin(pos.x + row_w - std::max(44.0f, vsz.x + 12.0f), pos.y - 1.0f);
		ImVec2 pmax(pos.x + row_w, pos.y + vsz.y + 3.0f);
		dl->AddRectFilled(pmin, pmax, p.elev, 4.0f);
		dl->AddRect(pmin, pmax, p.border, 4.0f);
		dl->AddText(ImVec2(pmin.x + (pmax.x - pmin.x - vsz.x) * 0.5f, pos.y + 1.0f), p.text, val_buf);

		float track_y = pos.y + 22.0f;
		ImGui::SetCursorScreenPos(ImVec2(pos.x, track_y - 6.0f));
		ImGui::InvisibleButton((std::string("##nlsl_") + label).c_str(), ImVec2(row_w, 12.0f));
		bool changed = false;
		if (ImGui::IsItemActive())
		{
			float frac = (ImGui::GetIO().MousePos.x - pos.x) / std::max(1.0f, row_w);
			frac = std::max(0.0f, std::min(1.0f, frac));
			*v = vmin + frac * (vmax - vmin);
			changed = true;
		}
		float frac = (vmax > vmin) ? ((*v - vmin) / (vmax - vmin)) : 0.0f;
		frac = std::max(0.0f, std::min(1.0f, frac));
		dl->AddRectFilled(ImVec2(pos.x, track_y - 1.5f), ImVec2(pos.x + row_w, track_y + 1.5f), p.track_off, 2.0f);
		dl->AddRectFilled(ImVec2(pos.x, track_y - 1.5f), ImVec2(pos.x + row_w * frac, track_y + 1.5f), p.accent, 2.0f);
		dl->AddCircleFilled(ImVec2(pos.x + row_w * frac, track_y), 5.5f, IM_COL32(255, 255, 255, 255));
		dl->AddCircle(ImVec2(pos.x + row_w * frac, track_y), 5.5f, p.accent, 16, 2.0f);

		dl->AddLine(ImVec2(pos.x, pos.y + 32.0f), ImVec2(pos.x + row_w, pos.y + 32.0f), p.divider, 1.0f);
		ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + 35.0f));
		return changed;
	}

	static bool NLSliderIntRow(const char* label, int* v, int vmin, int vmax, const char* fmt, const NLPalette& p)
	{
		float fv = (float)*v;
		bool c = NLSliderFloatRow(label, &fv, (float)vmin, (float)vmax, "%.0f", p);
		if (c) *v = (int)(fv + 0.5f);
		(void)fmt;
		return c;
	}

	static bool NLComboRow(const char* label, int* v, const char* const items[], int count, const NLPalette& p)
	{
		float row_w = ImGui::GetContentRegionAvail().x;
		ImVec2 pos = ImGui::GetCursorScreenPos();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		ImVec2 tsz = ImGui::CalcTextSize(label);
		dl->AddText(ImVec2(pos.x, pos.y + (24.0f - tsz.y) * 0.5f), p.text, label);
		float combo_w = std::min(150.0f, row_w * 0.52f);
		ImGui::SetCursorScreenPos(ImVec2(pos.x + row_w - combo_w, pos.y + 1.0f));
		ImGui::SetNextItemWidth(combo_w);
		ImGui::PushStyleColor(ImGuiCol_FrameBg, p.elev_v);
		ImGui::PushStyleColor(ImGuiCol_PopupBg, p.card_v);
		ImGui::PushStyleColor(ImGuiCol_Text, p.text_v);
		ImGui::PushStyleColor(ImGuiCol_Border, p.border_v);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6, 3));
		bool changed = ImGui::Combo((std::string("##nlcb_") + label).c_str(), v, items, count);
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(4);
		dl->AddLine(ImVec2(pos.x, pos.y + 26.0f), ImVec2(pos.x + row_w, pos.y + 26.0f), p.divider, 1.0f);
		ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + 28.0f));
		return changed;
	}

	static void RenderNeverloseV4Layout()
	{
		static int nl_tab = 3; // Players & ESP default so Live 3D Preview is visible right away
		static int nl_subtab[7] = { 0, 0, 0, 1, 0, 0, 0 }; // ESP defaults to 3D FX
		static char nl_toast[96] = "";
		static float nl_toast_t = 0.0f;

		NLPalette p = GetNLPalette(nl_surface_mode);
		ui_accent_color = p.accent_v;

		ImGui::SetNextWindowPos(ImVec2(170, 92), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(940, 600), ImGuiCond_FirstUseEver);

		ImGui::PushStyleColor(ImGuiCol_WindowBg, p.win_v);
		ImGui::PushStyleColor(ImGuiCol_Border, p.border_v);
		ImGui::PushStyleColor(ImGuiCol_Text, p.text_v);
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_PopupBg, p.card_v);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));

		if (ImGui::Begin("OBSIDIAN - Neverlose CS2 v4###NLv4MainWnd", &show_menu, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar))
		{
			ImDrawList* dl = ImGui::GetWindowDrawList();
			ImVec2 wp = ImGui::GetWindowPos();
			ImVec2 ws = ImGui::GetWindowSize();
			const float sidebar_w = 192.0f;
			const float header_h = 50.0f;

			// Sidebar & Topbar fills
			dl->AddRectFilled(wp, ImVec2(wp.x + sidebar_w, wp.y + ws.y), p.sidebar, 10.0f, ImDrawFlags_RoundCornersLeft);
			dl->AddLine(ImVec2(wp.x + sidebar_w, wp.y), ImVec2(wp.x + sidebar_w, wp.y + ws.y), p.border, 1.0f);
			dl->AddRectFilled(ImVec2(wp.x + sidebar_w + 1.0f, wp.y), ImVec2(wp.x + ws.x, wp.y + header_h), p.header, 10.0f, ImDrawFlags_RoundCornersTopRight);
			dl->AddLine(ImVec2(wp.x + sidebar_w, wp.y + header_h), ImVec2(wp.x + ws.x, wp.y + header_h), p.border, 1.0f);

			// Wordmark
			ImVec2 logo_min(wp.x + 14.0f, wp.y + 13.0f);
			dl->AddRectFilled(logo_min, ImVec2(logo_min.x + 26.0f, logo_min.y + 26.0f), (p.accent & 0x00FFFFFF) | (38u << 24), 6.0f);
			dl->AddRect(logo_min, ImVec2(logo_min.x + 26.0f, logo_min.y + 26.0f), p.accent, 6.0f);
			dl->AddLine(ImVec2(logo_min.x + 6, logo_min.y + 19), ImVec2(logo_min.x + 6, logo_min.y + 7), p.accent, 2.2f);
			dl->AddLine(ImVec2(logo_min.x + 6, logo_min.y + 7), ImVec2(logo_min.x + 13, logo_min.y + 15), p.accent, 2.2f);
			dl->AddLine(ImVec2(logo_min.x + 13, logo_min.y + 15), ImVec2(logo_min.x + 20, logo_min.y + 7), p.accent, 2.2f);
			dl->AddLine(ImVec2(logo_min.x + 20, logo_min.y + 7), ImVec2(logo_min.x + 20, logo_min.y + 19), p.accent, 2.2f);
			dl->AddText(ImVec2(wp.x + 48.0f, wp.y + 11.0f), p.text, "OBSIDIAN");
			dl->AddText(ImVec2(wp.x + 48.0f, wp.y + 27.0f), p.text_dim, "CS:S v92  •  NL v4");
			dl->AddLine(ImVec2(wp.x + 14.0f, wp.y + 50.0f), ImVec2(wp.x + sidebar_w - 14.0f, wp.y + 50.0f), p.border, 1.0f);

			// Grouped Navigation
			struct NavDef { const char* group; int id; const char* name; const char* sub0; const char* sub1; };
			static const NavDef navs[7] = {
				{ "AIMBOT",        0, "Ragebot",        "General",  "Accuracy"  },
				{ nullptr,         1, "Anti-Aim",       "Angles",   "Exploits"  },
				{ nullptr,         2, "Legitbot",       "Aim",      "Backtrack" },
				{ "VISUALS",       3, "Players & ESP",  "Main",     "3D FX"     },
				{ nullptr,         4, "World & FX",     "Camera",   "Effects"   },
				{ "MISCELLANEOUS", 5, "Movement & Net", "Movement", "Network"   },
				{ "CONFIGS",       6, "Configs & Models","Models",  "Profiles"  }
			};

			float ny = wp.y + 62.0f;
			for (int i = 0; i < 7; i++)
			{
				if (navs[i].group)
				{
					if (i > 0) ny += 8.0f;
					dl->AddText(ImVec2(wp.x + 16.0f, ny), p.text_dim, navs[i].group);
					ny += 18.0f;
				}
				ImVec2 bmin(wp.x + 10.0f, ny);
				ImVec2 bmax(wp.x + sidebar_w - 10.0f, ny + 30.0f);
				ImGui::SetCursorScreenPos(bmin);
				if (ImGui::InvisibleButton((std::string("##nlnav_") + navs[i].name).c_str(), ImVec2(bmax.x - bmin.x, 30.0f)))
					nl_tab = navs[i].id;
				bool act = (nl_tab == navs[i].id);
				bool hov = ImGui::IsItemHovered();
				if (act)
				{
					dl->AddRectFilled(bmin, bmax, (p.accent & 0x00FFFFFF) | (32u << 24), 6.0f);
					dl->AddRectFilled(ImVec2(bmin.x, bmin.y + 6.0f), ImVec2(bmin.x + 3.0f, bmax.y - 6.0f), p.accent, 2.0f);
				}
				else if (hov)
				{
					dl->AddRectFilled(bmin, bmax, p.elev, 6.0f);
				}
				dl->AddCircleFilled(ImVec2(bmin.x + 15.0f, bmin.y + 15.0f), 3.0f, act ? p.accent : p.text_dim);
				ImVec2 tsz = ImGui::CalcTextSize(navs[i].name);
				dl->AddText(ImVec2(bmin.x + 26.0f, bmin.y + (30.0f - tsz.y) * 0.5f), act ? p.text : p.text_dim, navs[i].name);
				ny += 33.0f;
			}

			// Bottom User Footer Card
			ImVec2 uc_min(wp.x + 12.0f, wp.y + ws.y - 56.0f);
			ImVec2 uc_max(wp.x + sidebar_w - 12.0f, wp.y + ws.y - 12.0f);
			dl->AddLine(ImVec2(wp.x, wp.y + ws.y - 68.0f), ImVec2(wp.x + sidebar_w, wp.y + ws.y - 68.0f), p.border, 1.0f);
			dl->AddRectFilled(uc_min, uc_max, p.card, 7.0f);
			dl->AddRect(uc_min, uc_max, p.border, 7.0f);
			dl->AddCircleFilled(ImVec2(uc_min.x + 20.0f, uc_min.y + 22.0f), 13.0f, (p.accent & 0x00FFFFFF) | (45u << 24));
			dl->AddCircle(ImVec2(uc_min.x + 20.0f, uc_min.y + 22.0f), 13.0f, p.accent, 20, 1.2f);
			dl->AddText(ImVec2(uc_min.x + 11.0f, uc_min.y + 15.0f), p.accent, "MG");
			dl->AddCircleFilled(ImVec2(uc_min.x + 30.0f, uc_min.y + 31.0f), 4.0f, IM_COL32(16, 185, 129, 255));
			dl->AddText(ImVec2(uc_min.x + 40.0f, uc_min.y + 7.0f), p.text, "MinhG");
			dl->AddText(ImVec2(uc_min.x + 40.0f, uc_min.y + 23.0f), p.accent, "Lifetime • 66T");

			// Top Header Bar: Title + 2 Subtabs + Theme Cycle + Save + Next Layout
			const NavDef& cur = navs[nl_tab];
			dl->AddText(ImVec2(wp.x + sidebar_w + 16.0f, wp.y + 18.0f), p.text, cur.name);
			float sx = wp.x + sidebar_w + 16.0f + ImGui::CalcTextSize(cur.name).x + 16.0f;
			dl->AddLine(ImVec2(sx - 8.0f, wp.y + 16.0f), ImVec2(sx - 8.0f, wp.y + 34.0f), p.border_strong, 1.0f);

			const char* subs[2] = { cur.sub0, cur.sub1 };
			for (int si = 0; si < 2; si++)
			{
				float sw = ImGui::CalcTextSize(subs[si]).x + 20.0f;
				ImVec2 smin(sx, wp.y + 13.0f);
				ImVec2 smax(sx + sw, wp.y + 37.0f);
				ImGui::SetCursorScreenPos(smin);
				if (ImGui::InvisibleButton((std::string("##nlsub_") + subs[si]).c_str(), ImVec2(sw, 24.0f)))
					nl_subtab[nl_tab] = si;
				bool sact = (nl_subtab[nl_tab] == si);
				dl->AddRectFilled(smin, smax, sact ? p.elev : IM_COL32(0, 0, 0, 0), 5.0f);
				if (sact) dl->AddRect(smin, smax, p.border_strong, 5.0f);
				ImVec2 ssz = ImGui::CalcTextSize(subs[si]);
				dl->AddText(ImVec2(smin.x + (sw - ssz.x) * 0.5f, smin.y + (24.0f - ssz.y) * 0.5f), sact ? p.text : p.text_dim, subs[si]);
				sx += sw + 6.0f;
			}

			// Right Header Controls: Next Layout | Theme Cycle | Save
			float rx = wp.x + ws.x - 14.0f;
			// Next Layout
			rx -= 88.0f;
			ImGui::SetCursorScreenPos(ImVec2(rx, wp.y + 13.0f));
			if (ImGui::InvisibleButton("##NLNextLayout", ImVec2(88.0f, 24.0f)))
				current_layout = (current_layout + 1) % 7;
			bool nh = ImGui::IsItemHovered();
			dl->AddRectFilled(ImVec2(rx, wp.y + 13.0f), ImVec2(rx + 88.0f, wp.y + 37.0f), nh ? (p.accent & 0x00FFFFFF) | (40u << 24) : p.elev, 5.0f);
			dl->AddRect(ImVec2(rx, wp.y + 13.0f), ImVec2(rx + 88.0f, wp.y + 37.0f), nh ? p.accent : p.border, 5.0f);
			ImVec2 nsz = ImGui::CalcTextSize("Next Layout");
			dl->AddText(ImVec2(rx + (88.0f - nsz.x) * 0.5f, wp.y + 25.0f - nsz.y * 0.5f), p.text, "Next Layout");

			// Save Button
			rx -= 62.0f;
			ImGui::SetCursorScreenPos(ImVec2(rx, wp.y + 13.0f));
			if (ImGui::InvisibleButton("##NLSaveCfg", ImVec2(54.0f, 24.0f)))
			{
				configs::write("default");
				snprintf(nl_toast, sizeof(nl_toast), "Saved default.txt");
				nl_toast_t = 2.0f;
			}
			dl->AddRectFilled(ImVec2(rx, wp.y + 13.0f), ImVec2(rx + 54.0f, wp.y + 37.0f), p.accent, 5.0f);
			ImVec2 svsz = ImGui::CalcTextSize("Save");
			dl->AddText(ImVec2(rx + (54.0f - svsz.x) * 0.5f, wp.y + 25.0f - svsz.y * 0.5f), IM_COL32(255, 255, 255, 255), "Save");

			// Surface Theme Toggle (Dark -> Blue -> Light)
			rx -= 66.0f;
			ImGui::SetCursorScreenPos(ImVec2(rx, wp.y + 13.0f));
			if (ImGui::InvisibleButton("##NLThemeMode", ImVec2(58.0f, 24.0f)))
				nl_surface_mode = (nl_surface_mode + 1) % 3;
			dl->AddRectFilled(ImVec2(rx, wp.y + 13.0f), ImVec2(rx + 58.0f, wp.y + 37.0f), p.elev, 5.0f);
			dl->AddRect(ImVec2(rx, wp.y + 13.0f), ImVec2(rx + 58.0f, wp.y + 37.0f), p.border, 5.0f);
			ImVec2 msz = ImGui::CalcTextSize(p.mode_name);
			dl->AddText(ImVec2(rx + (58.0f - msz.x) * 0.5f, wp.y + 25.0f - msz.y * 0.5f), p.text, p.mode_name);

			// Main Landscape Content Body (2 columns or ESP + Live 3D Preview)
			float body_x = sidebar_w + 14.0f;
			float body_y = header_h + 14.0f;
			float body_w = ws.x - sidebar_w - 28.0f;
			float body_h = ws.y - header_h - 28.0f;
			float col_gap = 12.0f;
			float half_w = (body_w - col_gap) * 0.5f;
			int st = nl_subtab[nl_tab];

			ImGui::SetCursorPos(ImVec2(body_x, body_y));
			if (nl_tab == 0) // Ragebot
			{
				if (st == 0)
				{
					NLBeginCard("##nl_rage_main", "MAIN ENGINE", "ACTIVE", p, half_w, body_h);
					NLToggleRow("Enable Ragebot", &sets->rage.enabled, p);
					NLToggleRow("Magic Bullet", &sets->rage.magic_bullet, p);
					NLToggleRow("Silent Aim", &sets->rage.silent, p);
					NLToggleRow("Automatic Fire", &sets->rage.autoshoot, p);
					NLToggleRow("Bullet Penetration (Autowall)", &sets->rage.autowall, p);
					NLEndCard();
					ImGui::SameLine(0, col_gap);
					NLBeginCard("##nl_rage_tgt", "TARGET SELECTION", "SCAN", p, half_w, body_h);
					static const char* baim_modes[] = { "Default", "Prefer", "Force" };
					NLToggleRow("Hitbox: Head", &sets->rage.hitbox[0], p);
					NLToggleRow("Hitbox: Chest / Stomach", &sets->rage.hitbox[1], p);
					NLToggleRow("Auto Scope (Snipers)", &sets->rage.autoscope, p);
					NLToggleRow("Target Teammates", &sets->rage.friends, p);
					NLComboRow("Body Aim Mode", &sets->rage.body_aim_mode, baim_modes, 3, p);
					NLEndCard();
				}
				else
				{
					NLBeginCard("##nl_rage_acc", "SPREAD & RECOIL", "100%", p, half_w, body_h);
					NLToggleRow("No Recoil Compensation", &sets->rage.no_recoil, p);
					NLToggleRow("No Spread Compensation", &sets->rage.no_spread, p);
					NLToggleRow("Auto Counter-Strafe", &sets->rage.autostop, p);
					NLToggleRow("Override Resolver", &sets->rage.override_resolver, p);
					NLEndCard();
					ImGui::SameLine(0, col_gap);
					NLBeginCard("##nl_rage_thr", "DAMAGE & HITCHANCE", "HITSCAN", p, half_w, body_h);
					NLSliderFloatRow("Min Damage (Visible)", &sets->rage.min_damage_visible, 1.0f, 100.0f, "%.0f hp", p);
					NLSliderFloatRow("Min Damage (Autowall)", &sets->rage.min_damage_autowall, 1.0f, 100.0f, "%.0f hp", p);
					NLSliderFloatRow("Hit Chance", &sets->rage.hitchance, 0.0f, 100.0f, "%.0f%%", p);
					NLEndCard();
				}
			}
			else if (nl_tab == 1) // Anti-Aim
			{
				if (st == 0)
				{
					static const char* pitch_opts[] = { "Off", "Down (89)", "Up (-89)", "Zero (0)" };
					static const char* yaw_opts[] = { "Off", "Backward (180)", "Spinbot (360)", "Jitter (+/-90)", "Sideways (90)" };
					NLBeginCard("##nl_aa_ang", "PITCH & YAW", "ANGLES", p, half_w, body_h);
					NLToggleRow("Enable Anti-Aim", &sets->rage.anti_aim, p);
					NLComboRow("Pitch Angle", &sets->rage.pitch_aa, pitch_opts, 4, p);
					NLComboRow("Yaw Angle", &sets->rage.yaw_aa, yaw_opts, 5, p);
					NLEndCard();
					ImGui::SameLine(0, col_gap);
					NLBeginCard("##nl_aa_spin", "SPINBOT SETTINGS", "360", p, half_w, body_h);
					NLToggleRow("Spinbot Rotation", &sets->rage.spinbot, p);
					NLSliderFloatRow("Spin Speed", &sets->rage.spin_speed, 5.0f, 60.0f, "%.0f deg/t", p);
					NLEndCard();
				}
				else
				{
					NLBeginCard("##nl_aa_exp", "DUCK & CHOKE", "EXPLOITS", p, half_w, body_h);
					NLToggleRow("Fake Duck (14-tick)", &sets->misc.fake_duck, p);
					NLToggleRow("Fake Lag Engine", &sets->misc.fakelag_enabled, p);
					NLSliderIntRow("Fake Lag Limit", &sets->misc.fakelag_limit, 1, 14, "%d t", p);
					NLEndCard();
					ImGui::SameLine(0, col_gap);
					NLBeginCard("##nl_aa_misc", "LATENCY ASSIST", "NET", p, half_w, body_h);
					NLSliderIntRow("Fake Ping Spike", &sets->misc.fake_ping, 0, 200, "%d ms", p);
					NLSliderIntRow("Fake Lag Random", &sets->misc.fakelag_random, 0, 8, "%d t", p);
					NLEndCard();
				}
			}
			else if (nl_tab == 2) // Legitbot
			{
				if (st == 0)
				{
					NLBeginCard("##nl_leg_aim", "HUMANIZED AIMBOT", "LEGIT", p, half_w, body_h);
					NLToggleRow("Enable Legitbot", &sets->legit.enabled, p);
					NLSliderFloatRow("Aimbot FOV", &sets->legit.aim.fov, 0.5f, 25.0f, "%.1f deg", p);
					NLSliderFloatRow("Smooth X", &sets->legit.aim.smooth[0], 1.0f, 100.0f, "%.0f", p);
					NLSliderFloatRow("RCS Pitch", &sets->legit.aim.rcs[0], 0.0f, 2.0f, "%.1fx", p);
					NLEndCard();
					ImGui::SameLine(0, col_gap);
					NLBeginCard("##nl_leg_chk", "TRIGGER & CHECKS", "SAFETY", p, half_w, body_h);
					NLToggleRow("Enable Triggerbot", &sets->legit.trigger._enabled, p);
					NLSliderFloatRow("Trigger Delay", &sets->legit.trigger.delay, 0.0f, 0.25f, "%.2fs", p);
					NLToggleRow("Disable When Flashed", &sets->legit.aim.disable_flashed, p);
					NLToggleRow("Disable In Smoke", &sets->legit.aim.disable_in_smoke, p);
					NLToggleRow("Draw Legit FOV Circle", &sets->legit.aim.draw_fov, p);
					NLEndCard();
				}
				else
				{
					NLBeginCard("##nl_leg_bt", "LAG COMPENSATION", "14T MAX", p, half_w, body_h);
					NLToggleRow("Enable Backtrack", &sets->legit.backtrack.enabled, p);
					NLSliderIntRow("Backtrack Ticks", &sets->legit.backtrack.ticks, 1, 14, "%d t", p);
					NLToggleRow("BT Hitbox: Head", &sets->legit.backtrack.hitbox[0], p);
					NLToggleRow("BT Hitbox: Stomach", &sets->legit.backtrack.hitbox[2], p);
					NLEndCard();
					ImGui::SameLine(0, col_gap);
					NLBeginCard("##nl_leg_melee", "MELEE & HELPERS", "ASSIST", p, half_w, body_h);
					NLToggleRow("Auto Knife (Knifebot)", &sets->legit.knifebot, p);
					NLToggleRow("Auto Crouch", &sets->legit.aim.auto_crouch, p);
					NLToggleRow("Standalone RCS", &sets->legit.aim.standalone_rcs, p);
					NLToggleRow("Aim NoRecoil", &sets->legit.aim.norecoil, p);
					NLEndCard();
				}
			}
			else if (nl_tab == 3) // Players & ESP + Docked Live 3D Preview
			{
				float preview_w = 320.0f;
				float left_w = body_w - preview_w - col_gap;
				if (st == 0)
				{
					NLBeginCard("##nl_esp_main", "2D OVERLAYS & CHAMS", "ESP", p, left_w, body_h);
					NLToggleRow("Master ESP Enable", &sets->visuals.enabled, p);
					NLToggleRow("Bounding Box", &sets->visuals.esp_show[1], p, &sets->visuals.esp_t);
					NLToggleRow("Player Name", &sets->visuals.esp_show[0], p);
					NLToggleRow("Health Bar", &sets->visuals.esp_bar[0], p);
					NLToggleRow("Armor Bar", &sets->visuals.esp_bar[1], p);
					NLToggleRow("Active Weapon", &sets->visuals.esp_show[2], p);
					NLToggleRow("Skeleton Bones", &sets->visuals.skeleton, p);
					NLToggleRow("Tactical Flag: HK", &sets->visuals.flag_hk, p);
					NLToggleRow("Tactical Flag: Scoped", &sets->visuals.flag_scoped, p);
					NLToggleRow("Out-of-FOV Arrows", &sets->visuals.offscreen_esp, p);
					static const char* chams_modes[] = { "Off", "Flat", "Textured", "Shaded" };
					NLComboRow("Player Chams", &sets->visuals.chams, chams_modes, 4, p);
					NLEndCard();
				}
				else
				{
					NLBeginCard("##nl_esp_fx", "3D HEAD, BODY & GROUND FX", "LIVE", p, left_w, body_h);
					static const char* head_acc[] = { "None", "Asian Rice Hat", "Angel Halo", "Devil Horns", "Royal Crown", "Cyber Cat Ears" };
					NLComboRow("Head Accessory", &sets->visuals.head_accessory, head_acc, 6, p);
					NLSliderFloatRow("Head FX Size", &sets->visuals.head_accessory_size, 8.0f, 40.0f, "%.0f", p);
					NLToggleRow("3D Energy Wings", &sets->visuals.energy_wings, p, &sets->visuals.energy_wings_color, "NLGearWings");
					NLToggleRow("Ground Magic Circle", &sets->visuals.magic_circle, p, &sets->visuals.magic_circle_color, "NLGearCircle");
					NLToggleRow("Footstep Ripple Rings", &sets->visuals.footstep_rings, p);
					NLToggleRow("Bullet Laser Tracers", &sets->visuals.bullet_tracers, p, &sets->visuals.bullet_tracers_color);

					// Gear Popups (Neverlose v4 style)
					if (ImGui::BeginPopup("NLGearWings"))
					{
						ImGui::TextColored(p.accent_v, "3D Wings Options");
						ImGui::Separator();
						NLColorDot("Wings Color", sets->visuals.energy_wings_color, p);
						ImGui::SameLine(); ImGui::Text("Color");
						ImGui::SliderFloat("Size##w", &sets->visuals.energy_wings_size, 15.0f, 60.0f, "%.0f");
						ImGui::EndPopup();
					}
					if (ImGui::BeginPopup("NLGearCircle"))
					{
						ImGui::TextColored(p.accent_v, "Ground Seal Options");
						ImGui::Separator();
						NLColorDot("Circle Color", sets->visuals.magic_circle_color, p);
						ImGui::SameLine(); ImGui::Text("Color");
						ImGui::SliderFloat("Radius##c", &sets->visuals.magic_circle_size, 15.0f, 70.0f, "%.0f");
						ImGui::EndPopup();
					}
					NLEndCard();
				}
				ImGui::SameLine(0, col_gap);
				RenderEspLivePreview(ImVec2(preview_w, body_h), 0);
			}
			else if (nl_tab == 4) // World & FX
			{
				if (st == 0)
				{
					NLBeginCard("##nl_wld_cam", "THIRDPERSON & FOV", "CAMERA", p, half_w, body_h);
					NLToggleRow("Thirdperson Camera", &sets->visuals.thirdperson, p);
					NLToggleRow("Thirdperson Reverse", &sets->visuals.thirdperson_reverse, p);
					NLSliderFloatRow("Thirdperson Distance", &sets->visuals.thirdperson_dist, 40.0f, 220.0f, "%.0f u", p);
					NLSliderFloatRow("Camera FOV Override", &sets->visuals.fov, 0.0f, 130.0f, "%.0f deg", p);
					NLSliderFloatRow("Viewmodel FOV", &sets->visuals.viewmodel_fov, 54.0f, 120.0f, "%.0f deg", p);
					NLEndCard();
					ImGui::SameLine(0, col_gap);
					NLBeginCard("##nl_wld_atm", "ATMOSPHERE & WORLD", "SKY / LIGHT", p, half_w, body_h);
					NLToggleRow("Nightmode World Tint", &sets->visuals.nightmode, p);
					NLToggleRow("Remove Smoke", &sets->visuals.remove[0], p);
					NLToggleRow("Remove Flash", &sets->visuals.remove[1], p);
					NLSliderFloatRow("ASUS Walls", &sets->visuals.asus_walls, 20.0f, 100.0f, "%.0f%%", p);
					NLEndCard();
				}
				else
				{
					NLBeginCard("##nl_wld_fx", "TRACERS & IMPACTS", "3D FX", p, half_w, body_h);
					NLToggleRow("Bullet Tracers", &sets->visuals.bullet_tracers, p, &sets->visuals.bullet_tracers_color);
					NLToggleRow("Impact Rings", &sets->visuals.impact_rings, p);
					NLToggleRow("Hitmarker", &sets->visuals.hitmarker, p);
					NLToggleRow("Bomb Timer", &sets->visuals.bomb_timer, p);
					NLEndCard();
					ImGui::SameLine(0, col_gap);
					NLBeginCard("##nl_wld_snd", "SOUND & OVERLAYS", "HUD", p, half_w, body_h);
					NLToggleRow("Sound ESP", &sets->visuals.sound_esp, p);
					NLToggleRow("Footstep Rings", &sets->visuals.footstep_rings, p);
					NLToggleRow("Spectator List", &sets->spec.opened, p);
					NLToggleRow("Info Window", &sets->info.opened, p);
					NLEndCard();
				}
			}
			else if (nl_tab == 5) // Movement & Net
			{
				if (st == 0)
				{
					NLBeginCard("##nl_msc_mov", "MOVEMENT HELPERS", "PHYSICS", p, half_w, body_h);
					NLToggleRow("Perfect Bunnyhop", &sets->misc.autojump, p);
					NLToggleRow("Auto-Strafer", &sets->misc.autostrafer, p);
					NLToggleRow("Auto Pistol", &sets->misc.autopistol, p);
					NLToggleRow("No Recoil (Misc)", &sets->misc.norecoil, p);
					NLEndCard();
					ImGui::SameLine(0, col_gap);
					NLBeginCard("##nl_msc_slw", "SLOWWALK & DUCK", "CONTROL", p, half_w, body_h);
					NLToggleRow("Slowwalk", &sets->misc.slow_walk, p);
					NLSliderFloatRow("Slowwalk Speed", &sets->misc.slow_walk_speed, 15.0f, 120.0f, "%.0f u/s", p);
					NLToggleRow("Fake Duck", &sets->misc.fake_duck, p);
					NLEndCard();
				}
				else
				{
					NLBeginCard("##nl_msc_net", "PACKET & LAG", "NETCODE", p, half_w, body_h);
					NLToggleRow("Fake Lag Engine", &sets->misc.fakelag_enabled, p);
					NLSliderIntRow("Fake Lag Limit", &sets->misc.fakelag_limit, 1, 14, "%d t", p);
					NLSliderIntRow("Fake Ping Spike", &sets->misc.fake_ping, 0, 200, "%d ms", p);
					NLEndCard();
					ImGui::SameLine(0, col_gap);
					NLBeginCard("##nl_msc_saf", "SERVER & BYPASS", "UTILITY", p, half_w, body_h);
					NLToggleRow("sv_pure Bypass", &sets->misc.pure_bypass, p);
					NLToggleRow("Flashlight Spam", &sets->misc.fl_spam_always, p);
					NLToggleRow("Panic Mode", &sets->menu.panic, p);
					NLEndCard();
				}
			}
			else // Configs & Models
			{
				if (st == 0)
				{
					NLBeginCard("##nl_cfg_mdl", "CUSTOM 3D MODELS", "MODELS", p, half_w, body_h);
					NLToggleRow("Enable Custom Model", &sets->visuals.enable_custom_model, p);
					NLToggleRow("Local Player Only", &sets->visuals.custom_model_local_only, p);
					static const char* hand_opts[] = { "Disabled", "Solid Color", "Metallic Shaded" };
					NLComboRow("Hand Chams", &sets->visuals.hand_chams, hand_opts, 3, p);
					{
						ImVec2 hp = ImGui::GetCursorScreenPos();
						float hw = ImGui::GetContentRegionAvail().x;
						ImGui::GetWindowDrawList()->AddText(ImVec2(hp.x, hp.y + 4.0f), p.text, "Hand Chams Color");
						ImGui::SetCursorScreenPos(ImVec2(hp.x + hw - 22.0f, hp.y + 3.0f));
						NLColorDot("##nl_hand_col", sets->visuals.hand_color, p);
						ImGui::SetCursorScreenPos(ImVec2(hp.x, hp.y + 26.0f));
					}
					NLEndCard();
					ImGui::SameLine(0, col_gap);
					NLBeginCard("##nl_cfg_skn", "WEAPON SKINS", "SKINS", p, half_w, body_h);
					NLSliderIntRow("AK-47 Skin ID", &sets->visuals.ak47_skin, 0, 10, "%d", p);
					NLSliderIntRow("Deagle Skin ID", &sets->visuals.deagle_skin, 0, 10, "%d", p);
					NLSliderIntRow("Knife Skin ID", &sets->visuals.knife_skin, 0, 10, "%d", p);
					NLEndCard();
				}
				else
				{
					NLBeginCard("##nl_cfg_prof", "PROFILE MANAGEMENT", "INI / TXT", p, half_w, body_h);
					if (ImGui::Button("Save default.txt", ImVec2(ImGui::GetContentRegionAvail().x, 28.0f)))
					{
						configs::write("default");
						snprintf(nl_toast, sizeof(nl_toast), "Saved default.txt");
						nl_toast_t = 2.0f;
					}
					ImGui::Dummy(ImVec2(0, 4.0f));
					if (ImGui::Button("Load default.txt", ImVec2(ImGui::GetContentRegionAvail().x, 28.0f)))
					{
						configs::parse("default");
						snprintf(nl_toast, sizeof(nl_toast), "Loaded default.txt");
						nl_toast_t = 2.0f;
					}
					NLEndCard();
					ImGui::SameLine(0, col_gap);
					NLBeginCard("##nl_cfg_thm", "APPEARANCE", "NL v4", p, half_w, body_h);
					static const char* mode_opts[] = { "Dark (CS2 v4)", "Blue (Classic)", "Light" };
					NLComboRow("Surface Theme", &nl_surface_mode, mode_opts, 3, p);
					NLEndCard();
				}
			}

			// Transient toast inside window bottom-right
			if (nl_toast_t > 0.0f)
			{
				nl_toast_t -= ImGui::GetIO().DeltaTime;
				ImVec2 tsz = ImGui::CalcTextSize(nl_toast);
				ImVec2 tmin(wp.x + ws.x - tsz.x - 36.0f, wp.y + ws.y - 42.0f);
				ImVec2 tmax(wp.x + ws.x - 16.0f, wp.y + ws.y - 16.0f);
				dl->AddRectFilled(tmin, tmax, p.card, 6.0f);
				dl->AddRect(tmin, tmax, p.accent, 6.0f);
				dl->AddText(ImVec2(tmin.x + 10.0f, tmin.y + (26.0f - tsz.y) * 0.5f), p.text, nl_toast);
			}
		}
		ImGui::End();
		ImGui::PopStyleVar(3);
		ImGui::PopStyleColor(5);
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
			else if (current_layout == LAYOUT_NEVERLOSE)
			{
				ApplyTheme(THEME_NEVERLOSE);
				ui_accent_color = ImVec4(0.00f, 0.82f, 1.00f, 1.0f);
			}
			else if (current_layout == LAYOUT_ATERNOS)
			{
				ApplyTheme(THEME_ONYX);
				ui_accent_color = ImVec4(0.00f, 0.87f, 0.72f, 1.0f);
			}
			else if (current_layout == LAYOUT_SYNTHETIC)
			{
				ApplyTheme(THEME_CYBERPUNK);
				ui_accent_color = ImVec4(0.66f, 0.33f, 0.97f, 1.0f);
			}
			else if (current_layout == LAYOUT_OBSIDIAN)
			{
				ApplyTheme(THEME_OBSIDIAN);
				ui_accent_color = ImVec4(0.22f, 0.74f, 0.97f, 1.0f);
			}
			else if (current_layout == LAYOUT_NEVERLOSE_V4)
			{
				ApplyTheme(THEME_NEVERLOSE_V4);
				ui_accent_color = ImVec4(0.00f, 0.584f, 1.00f, 1.0f);
			}
			else
			{
				ApplyTheme(THEME_FATALITY);
				ui_accent_color = ImVec4(0.97f, 0.00f, 0.31f, 1.0f);
			}
		}

		switch (current_layout)
		{
		case LAYOUT_GAMESENSE:
			RenderSkeetLayout();
			break;
		case LAYOUT_NEVERLOSE:
			RenderNeverloseLayout();
			break;
		case LAYOUT_ATERNOS:
			RenderAternosLayout();
			break;
		case LAYOUT_SYNTHETIC:
			RenderSyntheticGalaxyLayout();
			break;
		case LAYOUT_OBSIDIAN:
			RenderObsidianLayout();
			break;
		case LAYOUT_NEVERLOSE_V4:
			RenderNeverloseV4Layout();
			break;
		case LAYOUT_FATALITY:
		default:
			RenderFatalityLayout();
			break;
		}
	}
}
