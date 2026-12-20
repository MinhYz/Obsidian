#pragma once
#include "../sdk/game_core.h"
#include "../sdk/game_defs.h"
#include "../sdk/game_classes.h"
#include "../sdk/model_defs.h"
#include "../core/settings.h"
#include "../core/chams_modes.h"
#include "../features/backtrack.h"
#include "model_assets.h"
//ofstream myfile;

using namespace legit::backtrack;

namespace models
{
	using draw_execute_fn_t = void(__thiscall*)(void*, const DrawModelState_t&, const ModelRenderInfo_t&, matrix3x4_t*);
	inline draw_execute_fn_t draw_orig = nullptr;
	inline float base_alpha = 1.f;

	namespace chams
	{
		inline imaterial* materials[2][2][2] = {};
		inline void reset_flags();
	}

	// Gọi trực tiếp hàm gốc (không unhook/rehook vtable mỗi lần vẽ -> hết race condition)
	inline void draw_execute(const DrawModelState_t& state, const ModelRenderInfo_t& p_info, matrix3x4_t* p_custom_bone_to_world)
	{
		if (draw_orig) draw_orig(_model_render, state, p_info, p_custom_bone_to_world);
		else if (_model_render) _model_render->draw_model_execute(state, p_info, p_custom_bone_to_world);
	}

	void end(imaterial* model_material, const DrawModelState_t& state, const ModelRenderInfo_t& p_info, matrix3x4_t* p_custom_bone_to_world)
	{
		draw_execute(state, p_info, p_custom_bone_to_world);
		if (_model_render) _model_render->forced_material_override(NULL);

		// Luôn khôi phục color modulation & blend để không lem màu sang súng/prop vẽ sau
		if (_render_view)
		{
			float white[3] = { 1.0f, 1.0f, 1.0f };
			float cur[3] = { 1.0f, 1.0f, 1.0f };
			_render_view->get_color_modulation(cur);
			if (cur[0] != 1.0f || cur[1] != 1.0f || cur[2] != 1.0f)
				_render_view->set_color_modulation(white);
			if (_render_view->get_blend() != base_alpha) _render_view->set_blend(base_alpha);
		}

		if (model_material && !model_material->is_error_material())
		{
			model_material->set_materialvar_flag(MATERIAL_VAR_IGNOREZ, false);
			model_material->set_materialvar_flag(MATERIAL_VAR_WIREFRAME, false);
			model_material->set_materialvar_flag(MATERIAL_VAR_ENVMAPMODE, false);
		}
		chams::reset_flags(); // clear per-pass flags on shared chams/hand materials after drawing
	}

	namespace chams
	{
		inline bool show_records = false;

		inline void reset_flags()
		{
			for (int z = 0; z < 2; z++)
				for (int f = 0; f < 2; f++)
					for (int sh = 0; sh < 2; sh++)
					{
						imaterial* m = materials[z][f][sh];
						if (m && !m->is_error_material())
						{
							m->set_materialvar_flag(MATERIAL_VAR_WIREFRAME, false);
							m->set_materialvar_flag(MATERIAL_VAR_FLAT, false);
							m->set_materialvar_flag(MATERIAL_VAR_IGNOREZ, false);
						}
					}
		}

		void apply_chams(imaterial* material, color p_color)
		{
			if (sets && sets->visuals.chams_glow > 0.01f && fabsf(sets->visuals.chams_glow - 1.0f) > 0.01f)
			{
				float g = max(0.4f, min(2.0f, sets->visuals.chams_glow));
				p_color.r = (int)max(0, min(255, (int)(p_color.r * g)));
				p_color.g = (int)max(0, min(255, (int)(p_color.g * g)));
				p_color.b = (int)max(0, min(255, (int)(p_color.b * g)));
			}
			auto fcolor = p_color.divide();
			float model_color[4] = { 1.0f, 1.0f, 1.0f, 1.0f }; // get_color_modulation chỉ ghi 3 float (RGB)
			_render_view->get_color_modulation(model_color);
			float alpha = _render_view->get_blend();
			bool color_diff = fabsf(model_color[0] - fcolor[0]) > 0.001f || fabsf(model_color[1] - fcolor[1]) > 0.001f ||
				fabsf(model_color[2] - fcolor[2]) > 0.001f;
			if (color_diff)
				_render_view->set_color_modulation(fcolor);
			if (fabsf(fcolor[3] * base_alpha - alpha) > 0.001f)
				_render_view->set_blend(fcolor[3] * base_alpha);

			// material == nullptr: dùng texture/material gốc của model (mode CS:S Textured)
			if (_model_render)
				_model_render->forced_material_override(material && !material->is_error_material() ? material : nullptr);
		}

		namespace players
		{
			void run(imaterial* model_material, centity* entity, const DrawModelState_t& state, const ModelRenderInfo_t& p_info, matrix3x4_t* p_custom_bone_to_world)
			{
				const int cmode = sets->visuals.chams;
				const float now = global::realtime;
				const bool is_t = (entity->get_team() == 2);
				color base = (is_t ? sets->visuals.chams_t : sets->visuals.chams_ct)
					.with_alpha(sets->visuals.chams_style[2] ? 180 : 255);

				// Cùng bảng mode/màu với preview (core/chams_modes.h)
				color vis = chams_modes::color_for_mode(cmode, base, now);
				color invis = chams_modes::xqz_color_for_mode(cmode, base, now)
					.with_alpha(sets->visuals.chams_style[2] ? 160 : 255);

				crecord record;
				crecord best_record; // snapshot an toàn dưới mutex
				cvector origin(0, 0, 0);

				{
					std::lock_guard<std::recursive_mutex> btlk(legit::backtrack::bt_mutex);
					best_record = legit::backtrack::best_record;
					if (legit::backtrack::draw && sets->legit.backtrack.style[0] && global::cmd &&
						p_info.entity_index >= 0 && p_info.entity_index < 65 && sets->legit.backtrack.ticks > 0 && offsets::tickbase)
					{
						origin = entity->get_origin();
						int ticks_clamped = max(1, min(kMaxTicks, sets->legit.backtrack.ticks));
						int slot = ((global::cmd->tick_count % kMaxTicks) - ticks_clamped + 1) % kMaxTicks;
						if (slot < 0) slot += kMaxTicks;
						record = records[p_info.entity_index][slot];
					}
				}

				// Map 10 mode menu -> material kind giống bảng chung chams_modes
				const int kind = chams_modes::material_for_mode(cmode);
				const bool is_wireframe = (kind == chams_modes::mat_wireframe);
				const bool is_flat = (kind == chams_modes::mat_flat) || is_wireframe;
				const bool is_shine = (kind == chams_modes::mat_shine);
				const bool is_textured = (kind == chams_modes::mat_textured);
				int flat_idx = is_flat ? 1 : 0;
				int shine_idx = is_shine ? 1 : ((!is_textured && sets->visuals.chams_style[1]) ? 1 : 0);

				imaterial* invis_mat = is_textured ? materials[1][1][0] : materials[1][flat_idx][shine_idx];
				imaterial* vis_mat = is_textured ? nullptr : materials[0][flat_idx][shine_idx];
				imaterial* bt_vis_mat = vis_mat ? vis_mat : materials[0][1][0];

				if (vis_mat)
				{
					vis_mat->set_materialvar_flag(MATERIAL_VAR_WIREFRAME, is_wireframe);
					vis_mat->set_materialvar_flag(MATERIAL_VAR_FLAT, is_flat);
				}
				if (invis_mat)
				{
					invis_mat->set_materialvar_flag(MATERIAL_VAR_WIREFRAME, is_wireframe && !is_textured);
					invis_mat->set_materialvar_flag(MATERIAL_VAR_FLAT, is_flat && !is_textured);
				}

				//invis
				if (sets->visuals.chams_style[0] && invis_mat)
				{
					invis_mat->set_materialvar_flag(MATERIAL_VAR_IGNOREZ, true);
					apply_chams(invis_mat, invis);

					draw_execute(state, p_info, p_custom_bone_to_world);

					if (legit::backtrack::draw && sets->legit.backtrack.style[0])
					{
						if (sets->legit.backtrack.style[2] && best_record.id == p_info.entity_index && best_record.valid && best_record.have_matrix && best_record.hitbox_matrix && cvector(origin - best_record.origin).Length() > 1.f)
						{
							apply_chams(invis_mat, color(15, 205, 15, 120));
							draw_execute(state, p_info, best_record.hitbox_matrix);
						}
						else if (sets->legit.backtrack.style[3] && record.valid && record.have_matrix && record.hitbox_matrix && cvector(origin - record.origin).Length() > 1.f)
						{
							apply_chams(invis_mat, color(220, 120, 25, 70));
							draw_execute(state, p_info, record.hitbox_matrix);
						}
					}
				}

				if (legit::backtrack::draw && sets->legit.backtrack.style[0])
				{					
					if (sets->legit.backtrack.style[2] && best_record.is_valid(entity) && best_record.id == p_info.entity_index && best_record.have_matrix && best_record.hitbox_matrix && cvector(origin - best_record.origin).Length2D() > 1.f)
					{
						apply_chams(bt_vis_mat, color(30, 255, 30, 140));
						draw_execute(state, p_info, best_record.hitbox_matrix);
					}

					if (record.is_valid(entity) && (record.id != best_record.id || record.tick != best_record.tick || !sets->legit.backtrack.style[2]) && sets->legit.backtrack.style[3] && record.have_matrix && record.hitbox_matrix && cvector(origin - record.origin).Length2D() > 1.f)
					{
						apply_chams(bt_vis_mat, color(255, 167, 25, 100));
						draw_execute(state, p_info, record.hitbox_matrix);
					}
				}

				// vis_mat == nullptr (mode CS:S Textured): giữ texture gốc, chỉ modulate màu chams
				apply_chams(vis_mat, vis);
			}
		}

		namespace other
		{
			void run(string name, imaterial* model_material, const DrawModelState_t& state, const ModelRenderInfo_t& p_info, matrix3x4_t* p_custom_bone_to_world)
			{
				const bool want_wpn_chams = sets->visuals.other_chams[0] || sets->visuals.wpn_chams; // #14 wire Neverlose Weapon Chams
				if (strstr(name.c_str(), "models/weapons/") && ((want_wpn_chams && sets->visuals.other_chams[1]) ||
					((strstr(name.c_str(), "/v_") && want_wpn_chams) || (sets->visuals.other_chams[1] && strstr(name.c_str(), "/w_")))))
				{
					// v_ => â ðóêå | w_ => â ïðîñòðàíñòâå
					bool in_hand = strstr(name.c_str(), "/v_");

					if (sets->visuals.other_style[0] || sets->visuals.other_style[1])
					{
						// glow
						/*if (sets->visuals.other_style[5])
						{
							apply_chams(materials[1][1][1][0], color(255, 0, 0));

							draw_execute(state, p_info, p_custom_bone_to_world);
						}*/

						/*if (!sets->visuals.other_style[0])
						{
							if (!model_material->get_materialvar_flag(MATERIAL_VAR_ENVMAPMODE) && sets->visuals.other_style[5])
								model_material->set_materialvar_flag(MATERIAL_VAR_ENVMAPMODE, true);
						}*/

						// invis
						if (sets->visuals.other_style[2] && !in_hand)
						{
							if (model_material && !model_material->get_materialvar_flag(MATERIAL_VAR_IGNOREZ))
							{
								model_material->set_materialvar_flag(MATERIAL_VAR_IGNOREZ, true);
							}

							imaterial* m = sets->visuals.other_style[0] ? materials[1][0][sets->visuals.other_style[3]] : model_material;
							if (m)
							{
								apply_chams(m, color(75 * (!sets->visuals.other_style[0] + 1), 0, 0, sets->visuals.other_style[4] ? 170 : 255));
								draw_execute(state, p_info, p_custom_bone_to_world);
							}
						}

						if (model_material && !model_material->is_error_material())
							model_material->set_materialvar_flag(MATERIAL_VAR_IGNOREZ, false); // visible pass không được xuyên tường
						imaterial* vm = sets->visuals.other_style[0] ? materials[0][0][sets->visuals.other_style[3]] : model_material;
						if (vm)
							apply_chams(vm, color(25 *
								(!sets->visuals.other_style[0] + 1), 25 * (!sets->visuals.other_style[0] + 1), 112 * (!sets->visuals.other_style[0] + 1), sets->visuals.other_style[4] ? 170 : 255));
					}
					else if (sets->visuals.other_style[4] && model_material)
					{
						apply_chams(model_material, color(255, 255, 255, 170));
					}
				}
				else if (sets->visuals.other_chams[2] && strstr(name.c_str(), "prop"))
				{
					if (_render_view->get_blend() != 0.51f) _render_view->set_blend(0.51f);
				}
			}
		}

		imaterial* create(bool ignorez, bool flat, bool add_shine)
		{
			if (!_mat_sys) return nullptr;

			static int id = 0;

			// Flat/wireframe dùng UnlitGeneric (không đổ bóng); shaded dùng VertexLitGeneric
			const char* baseType = flat ? "UnlitGeneric" : "VertexLitGeneric";
			char material[1024];

			char flat_block[256] = "";
			if (flat)
				snprintf(flat_block, sizeof(flat_block), "\n\t\"$flat\" \"1\"\n\t\"$selfillum\" \"1\"");

			const char* tmp =
				"\"%s\""
				"\n{"
				"\n\t\"$basetexture\" \"vgui/white_additive\""
				"\n\t\"$envmap\" \"%s\""
				"\n\t\"$normalmapalphaenvmapmask\" \"%i\""
				"\n\t\"$envmapcontrast\" \"%i\""
				"\n\t\"$model\" \"1\""
				"%s"
				"\n\t\"$nocull\" \"0\""
				"\n\t\"$halflambert\" \"1\""
				"\n\t\"$nofog\" \"0\""
				"\n\t\"$ignorez\" \"%i\""
				"\n\t\"$znearer\" \"0\""
				"\n\t\"$wireframe\" \"0\""
				"\n}\n";

			snprintf(material, sizeof(material), tmp, baseType, add_shine ? "env_cubemap" : "", add_shine ? 1 : 0, add_shine ? 1 : 0, flat_block, ignorez ? 1 : 0);

			char name[512];
			snprintf(name, sizeof(name), "#textured_cham_material%i.vmt", id);
			id++;

			key_value* keyvalues = (key_value*)key_values::alloc_keyvalue(sizeof(key_value));
			if (!keyvalues) return nullptr;
			if (!key_values::singleton()->initialize(keyvalues, (char*)baseType)) { key_values::free_keyvalue(keyvalues); return nullptr; }
			if (!key_values::singleton()->load_from_buffer(keyvalues, name, material)) { key_values::free_keyvalue(keyvalues); return nullptr; }

			imaterial* created_material = _mat_sys->create_material(name, (void*)keyvalues);
			if (!created_material) {
				key_values::free_keyvalue(keyvalues);
				return nullptr;
			}
			created_material->increment_reference_count();
			if (created_material->is_error_material())
			{
				created_material->decrement_reference_count();
				return nullptr;
			}

			created_material->set_materialvar_flag(MATERIAL_VAR_IGNOREZ, ignorez);
			created_material->set_materialvar_flag(MATERIAL_VAR_FLAT, flat);
			created_material->set_materialvar_flag(MATERIAL_VAR_WIREFRAME, false);

			return created_material;
		}
	}

	namespace skins
	{
		enum e_material
		{
			v_ak47_adidas,
			w_ak47_adidas,
			ak47_bloodsport,
			ak47_neon_rider,
			v_kitty_deagle,
			w_kitty_deagle,
			survival_bowie,
			v_karam,
			w_karam,
			bomb,
			flashbang,
			fraggrenade,
			smokegrenade,
			material_max
		};

		inline const char* s_material[material_max]
		{
			"vgui/ak47/v_adidas",
			"vgui/ak47/w_adidas",
			"vgui/ak47/bloodsport",
			"vgui/ak47/neon_rider",
			"vgui/deagle/v_kitty",
			"vgui/deagle/w_kitty",
			"vgui/knife/survival_bowie",
			"vgui/knife/v_karam",
			"vgui/knife/w_karam",
			"vgui/other/C4",
			"vgui/other/flashbang",
			"vgui/other/fraggrenade",
			"vgui/other/smokegrenade"
		};

		inline imaterial* materials[material_max] = {};

		void run(string name)
		{
			imaterial* p_material = nullptr;
			
			if (!strstr(name.c_str(), "models/weapons/")) return;

			if (strstr(name.c_str(), "ak47"))
			{
				switch (sets->visuals.ak47_skin)
				{
				case 1: p_material = strstr(name.c_str(), "/v_") ? materials[v_ak47_adidas] : materials[w_ak47_adidas]; break;
				case 2: p_material = materials[ak47_bloodsport]; break;
				case 3: p_material = materials[ak47_neon_rider]; break;
				}
			}
			else if (strstr(name.c_str(), "deagle"))
			{
				switch (sets->visuals.deagle_skin)
				{
				case 1: p_material = strstr(name.c_str(), "/v_") ? materials[v_kitty_deagle] : materials[w_kitty_deagle]; break;
				}
			}
			else if (strstr(name.c_str(), "knife"))
			{
				switch (sets->visuals.knife_skin)
				{
				case 1: p_material = materials[survival_bowie]; break;
				case 2: p_material = strstr(name.c_str(), "/v_") ? materials[v_karam] : materials[w_karam]; break;
				}
			}
			else if (strstr(name.c_str(), "c4") && sets->visuals.other_skins[0])
			{
				p_material = materials[bomb];
			}
			else if (sets->visuals.other_skins[1])
			{
				if (strstr(name.c_str(), "flash")) p_material = materials[flashbang];
				else if (strstr(name.c_str(), "smoke")) p_material = materials[smokegrenade];
				else if (strstr(name.c_str(), "frag")) p_material = materials[fraggrenade];
			}

			if (p_material && !p_material->is_error_material()) _model_render->forced_material_override(p_material);
		}

		imaterial* create(string path)
		{
			if (!_mat_sys) return nullptr;

			static int id = 0;

			static const char tmp[] = {
				"\"VertexLitGeneric\"\
			\n{\
			\n\t\"$basetexture\" \"%s\"\
			\n}\n"
			};

			char material[512];
			sprintf_s(material, sizeof(material), tmp, path.c_str());

			char name[512];
			sprintf_s(name, sizeof(name), "#skin_material%i.vmt", id);
			id++;

			key_value* keyvalues = (key_value*)key_values::alloc_keyvalue(sizeof(key_value));
			if (!keyvalues) return nullptr;
			if (!key_values::singleton()->initialize(keyvalues, (char*)"VertexLitGeneric")) { key_values::free_keyvalue(keyvalues); return nullptr; }
			if (!key_values::singleton()->load_from_buffer(keyvalues, name, material)) { key_values::free_keyvalue(keyvalues); return nullptr; }

			imaterial* created_material = _mat_sys->create_material(name, (void*)keyvalues);
			if (!created_material) {
				key_values::free_keyvalue(keyvalues);
				return nullptr;
			}
			created_material->increment_reference_count();
			// Texture thiếu -> fallback không override (tránh ô caro tím-đen)
			if (created_material->is_error_material())
			{
				created_material->decrement_reference_count();
				return nullptr;
			}

			return created_material;
		}
	}

	void on_inject()
	{
		for (int ignorez = 0; ignorez < 2; ignorez++)
			for (int flat = 0; flat < 2; flat++)
				for (int add_shine = 0; add_shine < 2; add_shine++)
					chams::materials[ignorez][flat][add_shine] = chams::create(ignorez, flat, add_shine);

		for (int id = 0; id < skins::material_max; id++)
			skins::materials[id] = skins::create(skins::s_material[id]);
	}

	void run(const DrawModelState_t& state, const ModelRenderInfo_t& p_info, matrix3x4_t* p_custom_bone_to_world)
	{
		if (sets->menu.panic || !sets->visuals.enabled || !_engine->is_connected() || !_engine->in_game() || !global::cmd || global::cmd->command_number == 0 || !global::local)
		{
			end(nullptr, state, p_info, p_custom_bone_to_world);
			return;
		}

		centity* entity = _ent_list->get_centity(p_info.entity_index);

		if (!entity || entity->is_dormant())
		{
			end(nullptr, state, p_info, p_custom_bone_to_world);
			return;
		}

		if (!_model_info) { end(nullptr, state, p_info, p_custom_bone_to_world); return; }
		imaterial* model_material[32] = { nullptr };
		_model_info->get_model_materials(p_info.pModel, 1, model_material);
		base_alpha = _render_view->get_blend();
		auto name = _model_info->get_model_name(p_info.pModel);
		if (!name) name = "";
		const auto is_player = (p_info.entity_index >= 1 && p_info.entity_index <= 64) || (strstr(name, "player") || strstr(name, "characters"));
		
		bool is_local = (entity == global::local || p_info.entity_index == global::local_id);
		if (is_player && !is_local && (!entity->valid() || (!sets->visuals.friends && entity->get_team() == global::local->get_team())))
		{
			end(nullptr, state, p_info, p_custom_bone_to_world);
			return;
		}

		// Bỏ qua local chams mặc định để không tô đè texture model anime ở Thirdperson
		if (is_player && sets->visuals.chams > 0 && (!is_local || !sets->visuals.chams_ignore_local))
		{
			chams::players::run(model_material[0], entity, state, p_info, p_custom_bone_to_world);
		}

		// Lưu ý: spinbot local ở Thirdperson được xử lý qua CPlayerState::v_angle trong FRAME_RENDER_START
		// (không xoay in-place p_custom_bone_to_world để tránh tràn buffer & xoay lặp ở các pass chams)

		// Custom Hand & Arm Color Chams (không tô viewmodel súng v_*.mdl)
		if (!is_player && sets->visuals.hand_chams > 0 && name && (strstr(name, "arms") || strstr(name, "hands") || strstr(name, "v_hands") || strstr(name, "v_sleeve")))
		{
			imaterial* hand_mat = (sets->visuals.hand_chams == 1) ? chams::materials[0][0][0] : chams::materials[0][0][1];
			if (hand_mat)
			{
				hand_mat->set_materialvar_flag(MATERIAL_VAR_WIREFRAME, sets->visuals.hand_chams == 3);
				hand_mat->set_materialvar_flag(MATERIAL_VAR_FLAT, sets->visuals.hand_chams == 3);
				chams::apply_chams(hand_mat, sets->visuals.hand_color);
			}
		}

		if (!is_player && (sets->visuals.other_chams[0] || sets->visuals.other_chams[1] || sets->visuals.other_chams[2] || sets->visuals.wpn_chams))
		{
			chams::other::run(name, model_material[0], state, p_info, p_custom_bone_to_world);
		}

		if (!is_player && (sets->visuals.ak47_skin > 0 || sets->visuals.deagle_skin > 0 || sets->visuals.knife_skin > 0 || sets->visuals.other_skins[0] || sets->visuals.other_skins[1]))
		{
			skins::run(name);
		}

		end(model_material[0], state, p_info, p_custom_bone_to_world);
	}
}