# Obsidian CS:S — Danh Sách Lỗi & Nguy Cơ Crash (Audit Mới Nhất)

- **Ngày audit:** 2026-12-20
- **Phạm vi:** Toàn bộ codebase `obsidian/` (`core/`, `sdk/`, `hooks/`, `models/`, `features/`, `ui/`, và `app/`).
- **Tổng số lỗi đã xác minh:** **51 mục** (Phần 1: **19 lỗi** Crash/UB/Logic chính | Phần 2: **21 lỗi** Sai công dụng/Wiring/Config/UI | Phần 3: **11 lỗi** Sâu Core/SDK/D3D9/Win32/App).

> Toàn bộ nội dung cũ đã được xóa và thay thế bằng các lỗi mới phát hiện từ lần audit này.

---

## P0 — Nguy cơ Crash, Memory Corruption & Undefined Behavior

### 1. Out-of-bounds trên server 64 slot (`i == 64` tràn mảng `[64]`)
- **File:**
  - `obsidian/features/ragebot.h` (dòng 307–308, 322, 396, 566–569)
  - `obsidian/core/utilities.h` (dòng 238 — `resolver::states[64]`)
  - `obsidian/features/backtrack.h` (dòng 175 — `legit::backtrack::records[64]`)
- **Nguyên nhân:** `max_clients` được clamp tới `64` và vòng lặp chạy `for (int i = 1; i <= max_clients; i++)`, trong khi cả hai mảng chỉ có index hợp lệ `0..63`.
- **Ảnh hưởng:** Khi `i == 64`, ghi `resolver::states[64].resolved_delta` và đọc `records[64][ti]` (chứa `std::vector<cvecint>`) gây hỏng heap / crash ngay lập tức.
- **Hướng sửa:** Đổi kích thước mảng lên `[65]` (index `1..64`) và luôn check `i >= 1 && i < 65` (hoặc `< 64` nếu giữ size `64`).

### 2. Use-After-Free con trỏ tên súng trong ESP
- **File:** `obsidian/features/esp.h` (dòng 1420–1428), `obsidian/sdk/game_classes.h` (dòng 847)
- **Nguyên nhân:** `const char* wname = weapon->get_name().c_str();` trỏ vào `std::string` tạm trả về theo giá trị; chuỗi tạm bị hủy ngay cuối dòng 1420 trước khi truyền `wname` vào `surf::font::draw`.
- **Ảnh hưởng:** Dangling pointer → rác chữ hoặc access violation crash.
- **Hướng sửa:** Giữ bằng `std::string wname = weapon->get_name();` rồi truyền `wname.c_str()`.

### 3. Null-pointer dereference `global::cmd` trong Backtrack ESP
- **File:**
  - `obsidian/features/esp.h` (dòng 1568–1570)
  - `obsidian/features/backtrack.h` (dòng 105–109)
  - `obsidian/hooks/hooks.h` (dòng 310, 753, 1019)
- **Nguyên nhân:** `esp.h:1568` gọi `best_record.is_valid(entity)` mà không kiểm tra `global::cmd != nullptr`. `crecord::is_valid()` deref thẳng `global::cmd->tick_count`, trong khi `hooks.h` gán `global::cmd = nullptr` ngoài `CreateMove`, khi chết hoặc disconnect.
- **Ảnh hưởng:** Crash chắc chắn trong `PaintTraverse` khi `style[2]` đang bật và `best_record.id == id` lúc `global::cmd == nullptr`.
- **Hướng sửa:** Kiểm tra `global::cmd != nullptr` trước khi gọi `is_valid()` ở cả `esp.h` và ngay đầu `crecord::is_valid()`.

### 4. Data race đa luồng (Game thread ↔ D3D9 / VGUI / `DrawModelExecute`)
- **File:**
  - `global::local / weapon / local_observed / cmd`: `obsidian/hooks/hooks.h` (dòng 307–310, 378, 553, 753, 781, 796, 845, 847, 1016–1019), `obsidian/models/model_manager.h` (dòng 73, 417, 440)
  - `backtrack::records` & `best_record` (`std::vector<cvecint>`): `obsidian/features/esp.h` (dòng 1515, 1560, 1568–1570), `obsidian/features/backtrack.h` (dòng 175–176), `obsidian/models/model_manager.h` (dòng 96, 128, 143, 149)
  - `esp::local_trail`: `obsidian/features/esp.h` (dòng 195–199 có lock `fx_mutex`, nhưng dòng 209–281 trong `draw_dynamic_trail()` không lock)
  - `events::hitmarker::text` (`std::string`) & `hvh_log`: `obsidian/hooks/events.h` (dòng 13–28, 37, 94–99, 146, 212, 230–238)
- **Nguyên nhân:** `global::state_mutex` (`state.h:21`) không được lock ở đâu; `std::string` / `std::vector` bị ghi/xóa/realloc ở game thread trong khi render thread đang copy hoặc gọi `.c_str()`.
- **Ảnh hưởng:** UAF, iterator/vector invalidation, crash ngẫu nhiên khi đổi map, disconnect hoặc bật `mat_queue_mode 2`.
- **Hướng sửa:** Bọc mutex/snapshot cho `local_trail`, `backtrack::records`/`best_record`, `hitmarker::text`/`hvh_log` và dùng snapshot an toàn hoặc lock `state_mutex` khi đọc/ghi con trỏ `global::*`.

### 5. Tự khởi tạo (Uninitialized UB) toàn bộ 5 biến hitbox của Ragebot
- **File:** `obsidian/features/ragebot.h` (dòng 243–247, 256)
- **Nguyên nhân:** `bool hb_head_on = hb_head_on;` ... `bool hb_leg_on = hb_leg_on;` và `hb_chest_on = hb_chest_on;` khởi tạo từ chính nó thay vì đọc `sets->rage.hitbox[0..4]`.
- **Ảnh hưởng:** Undefined behavior; toàn bộ cài đặt hitbox bị bỏ qua và đọc rác stack (có thể làm ragebot không bắn hoặc bắn sai hitbox).
- **Hướng sửa:** Gán trực tiếp từ `sets->rage.hitbox[0]`..`sets->rage.hitbox[4]`.

### 6. `global::map_changed` bị xóa sớm → dangling `CNetChan` hook sau khi đổi map
- **File:** `obsidian/hooks/hooks.h` (dòng 312–325, 801–838, 1011–1024)
- **Nguyên nhân:** `endscene_hook` đặt `global::map_changed = true` khi rời game (dòng 324), nhưng nhánh `else` của `create_move_hook` lập tức gán `global::map_changed = false` (dòng 1021) mỗi tick khi `!in_game()` hoặc `!global::local`. Ngoài ra dòng 830 thiếu check `_clientstate->m_NetChannel != netchannel_ptr`.
- **Ảnh hưởng:** Khi vào map mới, khối `if (global::map_changed)` (dòng 801) bị bỏ qua → `netchannel` trỏ vào `CNetChan` cũ đã bị hủy (hỏng fakelag/fake_ping, nguy cơ crash) và bỏ sót dọn backtrack/resolver/fake_ping.
- **Hướng sửa:** Chỉ clear `global::map_changed = false` sau khi đã xử lý reset thành công lúc vào map mới, và re-hook `netchannel` bất cứ khi nào `_clientstate->m_NetChannel != netchannel_ptr`.

### 7. `KeyValues` chưa khởi tạo / lệch allocator + rò rỉ tài nguyên D3D9 khi unload/reset
- **File:**
  - `obsidian/models/model_manager.h` (dòng 256–270, 383–398)
  - `obsidian/sdk/game_classes.h` (dòng 1272–1292)
  - `obsidian/hooks/hooks.h` (dòng 496–506, 1569–1596)
- **Nguyên nhân:**
  - `chams::create` và `skins::create` cấp phát `key_value` bằng CRT `malloc` (chưa zero-init). Nếu `key_values::initialize()` miss pattern, vẫn gọi `load_from_buffer` và `_mat_sys->create_material` trên vùng nhớ rác. Ngoài ra engine giải phóng `KeyValues*` bằng `KeyValuesSystem()->FreeKeyValuesMemory` (lệch heap với CRT `malloc`), và leak khi `create_material` trả về `nullptr`.
  - `hooks::remove()` không gọi `d3d::font::restore()`, `ImGui_ImplDX9_Shutdown()`, `ImGui_ImplWin32_Shutdown()`, `ImGui::DestroyContext()`, leak các `vthook` và `delete[] newvt` của `netchannel` khi còn caller.
  - `reset_hook` (dòng 499–506) tạo lại device objects, `d3d::font::reset()` và `surf::font::setup()` ngay cả khi `o_reset(device, pp)` trả về lỗi (ví dụ `D3DERR_DEVICELOST`), đồng thời set `surf_fonts_ready = true` kể cả khi `_surface == nullptr`.
- **Hướng sửa:** Dùng `KeyValuesSystem()->AllocKeyValuesMemory` (hoặc kiểm tra thành công `initialize()` + zero-init và hủy đúng allocator khi `create_material` trả về `nullptr`); chỉ recreate tài nguyên trong `reset_hook` khi `SUCCEEDED(hr)`; dọn đủ D3D9/ImGui khi `hooks::remove()`.

### 8. Thiếu kiểm tra `offset != 0`, null pointer & vtable hợp lệ
- **File & chi tiết:**
  - `obsidian/sdk/game_classes.h` (dòng 41–59, 122–131, 144–159, 175–186, 194–198, 206–214, 237–262, 383–386, 405–408, 416–419, 438–441, 461–478, 634–644, 667–689, 764–769): các hàm `set_flags`, `set_origin`, `set_velocity`, `set_angles`, `set_simulation_time` thiếu check `!this` / `!offsets::*` (nếu offset = `0` sẽ ghi đè vtable tại `this + 0x0`); `is_dormant()` (dòng 261) không check vtable của `IClientNetworkable`; `get_id()` / `get_render_bounds()` thiếu check `!this`/vtable trước inline-asm `CALL EDX`; một số getter của `cweapon` và C4 thiếu guard `offsets::* == 0`.
  - `obsidian/core/utilities.h` (dòng 44–46): `get_grenade_kind()` (gọi trên entity `0..1024`) gọi virtual trên `IClientNetworkable` không check `*(void**)networkable`.
  - `obsidian/features/backtrack.h` (dòng 10–11, 74, 80, 83, 89, 107–108, 113, 125, 159, 275) & `obsidian/models/model_manager.h` (dòng 143, 149): `time_to_ticks` chia cho `_globals->interval_per_tick` không check `_globals != nullptr` và `> 0.0f`; `crecord::set()`, `get_point()`, `is_visible()` thiếu check null cho `global::cmd/local/weapon`, `_ent_list`, `_engine`, `_engine_trace`.
  - `obsidian/hooks/hooks.h` (dòng 1457, 1467–1495) & `obsidian/hooks/events.h` (dòng 63–64, 67, 72): không guard `local_id > 0` / `victim_id > 0` → `get_entity(0)` trả về `CWorld`, rồi gọi `victim->get_eye_pos()` đọc offset `CBasePlayer` trên `CWorld`; cũng khớp nhầm `attacker_id == local_id == 0`.
  - `obsidian/hooks/hooks.h` (dòng 1053–1128): `saved_models` không clear khi đổi map/disconnect → tắt custom model ở map mới sẽ gọi `set_model_index_virtual()` bằng model index của map cũ.
  - `obsidian/hooks/surface_draw.h` (dòng 18–23, 38–41, 78–100): `surf::prim::*` thiếu check `_surface != nullptr`; `surf::font::setup` không `return` khi `create_font() == 0`; `surf::font::size` không khởi tạo `wchar_t wstr[1024]` và bỏ qua kết quả `MultiByteToWideChar`.
- **Hướng sửa:** Bổ sung null/offset/vtable guard ở từng điểm trên, clear `saved_models` khi đổi map, và `return` sớm nếu `victim_id <= 0` hoặc `_globals == nullptr || _globals->interval_per_tick <= 0.f`.

---

## P1 — Bug Logic Nặng (Tính năng hỏng hoặc sai lệch)

### 9. Backtrack selection mode 1, 2, 3 không bao giờ chọn được record
- **File:** `obsidian/features/backtrack.h` (dòng 246, 302–336)
- **Nguyên nhân:** `best_fov` khởi tạo là `9999.f` (dùng để tìm min ở mode 0). Mode 1 (Max Damage), 2 (Lethal First), 3 (Hitchance) tính `score` tối đa ~`4120` rồi so `if (score > best_fov)` (dòng 331) → luôn `false`. Dòng 325 còn truyền hitbox index `bid` (ví dụ `hitbox_head = 12`) vào `scale_damage_target(hitgroup, ...)` vốn nhận hitgroup `1..7`.
- **Ảnh hưởng:** Cả 3 chế độ chọn backtrack 1, 2, 3 hoàn toàn vô hiệu.
- **Hướng sửa:** Tách biến `best_score = -1.f` cho mode 1–3 và chuyển đổi hitbox → hitgroup trước khi gọi `scale_damage_target`.

### 10. Biến `static` lưu `global::curtime` không reset khi đổi map (đứng tính năng)
- **File:**
  - `obsidian/features/ragebot.h` (dòng 274–283 — `next_scope_time`)
  - `obsidian/features/legit_aimbot.h` (dòng 310–319 `flash_end_time`, 403–409 `next_legit_scope`, 414–422 `reaction_started`)
  - `obsidian/features/trigger.h` (dòng 96–103 — `next_scope`)
  - `obsidian/features/esp.h` (dòng 1466–1475 — `flash_start[65]`)
  - `obsidian/features/backtrack.h` (dòng 107 — `(tick_count - this->tick) <= (ticks + 1)` thiếu `abs()`)
- **Nguyên nhân:** `global::curtime` reset về ~0 khi đổi map nhưng biến `static` vẫn giữ timestamp của map cũ (ví dụ `1200.0f`). Ở `backtrack.h:107`, thiếu `abs()` khiến record cũ có `this->tick > tick_count` vẫn được coi là hợp lệ.
- **Ảnh hưởng:** Autoscope, legit aimbot khi bị flash/reaction, triggerbot sniper đứng hẳn sau khi đổi map; cờ `"BLIND"` kẹt trên ESP; backtrack nhận record lỗi thời.
- **Hướng sửa:** Reset các biến `static` khi `global::map_changed` hoặc phát hiện `curtime < last_time`; kiểm tra `delta >= 0 && delta <= ticks + 1` trong `crecord::is_valid()`.

### 11. Ragebot cộng tiên đoán vận tốc chồng lên lag-comp (`tick_count`)
- **File:** `obsidian/features/ragebot.h` (dòng 678–693, 706–718)
- **Nguyên nhân:** `magic_bullet()` đẩy `best_target_pos` về phía trước theo `vel * clamp(lat + lerp, 0, 0.25)` đồng thời gán `cmd->tick_count` về `best_target_tick` (backtrack) hoặc `sim_time + lerp`.
- **Ảnh hưởng:** Server lag-comp đã tua ngược hitbox về đúng vị trí tại tick đó; cộng thêm extrapolation làm lệch tâm tới ~62 unit phía trước địch đang chạy / backtracked.
- **Hướng sửa:** Bỏ velocity extrapolation khi gửi `tick_count` có lag compensation (hoặc chỉ dùng extrapolation khi không rewind `tick_count`).

### 12. Legit Aimbot kẹp FOV sai, double-smooth & hỏng `aim_usage`
- **File:** `obsidian/features/legit_aimbot.h` (dòng 262, 505–506, 546–553)
- **Nguyên nhân:**
  - Dòng 548 kiểm tra lại `if (fov > cur_fov_limit) return;` bằng `sets->legit.aim.fov` thô, đè mất `effective_fov(entity)` đã pass ở dòng 452 (làm hỏng dynamic/distance/per-weapon FOV).
  - Dòng 549–553 nhân `delta` với `other_smooth` sau khi dòng 505–506 đã nhân với `get_smooth()` (smooth 2 lần khi spray).
  - `should_aim()` (dòng 262) luôn yêu cầu `IN_ATTACK` (trừ khi `ragemode` + `autoshoot`), làm hỏng mode `Always` (`0`) và `On Key Hold` (`1` bằng RMB).
- **Hướng sửa:** Tái dùng `effective_fov` ở dòng 548; chọn 1 mức smooth trước khi chia `delta`; bỏ ràng buộc `IN_ATTACK` cho mode `Always` / `On Key Hold`.

---

## P2 — Bug Vừa, Config & UI

### 13. `get_predicted_accuracy` gọi `update_acc_penalty()` 2 lần mỗi tick
- **File:** `obsidian/core/utilities.h` (dòng 195–220)
- **Nguyên nhân:** `UpdateAccuracyPenalty()` làm thay đổi/decay trực tiếp `m_fAccuracyPenalty`. Gọi lần 1 với velocity/flags dự đoán (dòng 210) và lần 2 sau khi restore (dòng 218) khiến penalty bị decay kép và lệch dần mỗi tick.
- **Hướng sửa:** Backup & restore lại giá trị `m_fAccuracyPenalty` gốc thay vì gọi `update_acc_penalty()` lần 2.

### 14. `offsets::get_offset` fallback quét toàn bộ `RecvTable`
- **File:** `obsidian/core/offsets.h` (dòng 129–137)
- **Nguyên nhân:** Khi không tìm thấy netvar trong bảng yêu cầu, code quét mọi `RecvTable` khác và trả về thuộc tính trùng tên đầu tiên (ví dụ `DT_WeaponUSP` lấy nhầm offset từ `DT_WeaponM4A1`).
- **Ảnh hưởng:** Âm thầm map sai offset → đọc/ghi nhầm dữ liệu.
- **Hướng sửa:** Bỏ global fallback mù hoặc giới hạn theo chuỗi class kế thừa đúng.

### 15. Fake Duck camera bỏ qua keybind trong `override_view_hook`
- **File:** `obsidian/hooks/hooks.h` (dòng 1273–1276)
- **Nguyên nhân:** Chỉ check `if (sets->misc.fake_duck)` mà không check `sets->misc.fake_duck_bind.is() == bind_true`.
- **Ảnh hưởng:** Bật toggle Fake Duck là ngồi bình thường camera vẫn bị nâng cứng lên `+64.0f`.
- **Hướng sửa:** Thêm điều kiện `&& sets->misc.fake_duck_bind.is() == bind_true`.

### 16. `events::hitmarker::on_fire_event` ghi đè `health_left` từ người chơi khác
- **File:** `obsidian/hooks/events.h` (dòng 53, 72)
- **Nguyên nhân:** Gán `health_left = event->get_int("health");` (dòng 53) trước khi kiểm tra `attacker == global::local_id` (dòng 72).
- **Ảnh hưởng:** Mọi event `player_hurt` trên server đều làm sai chữ `"left X hp"` của hitmarker local.
- **Hướng sửa:** Chuyển dòng gán `health_left` vào sau kiểm tra `attacker == global::local_id`.

### 17. `hand_chams` làm dính flag `WIREFRAME/FLAT` sang Weapon Chams + lỗi so sánh con trỏ
- **File:** `obsidian/models/model_manager.h` (dòng 58–61, 456–465)
- **Nguyên nhân:**
  - `hand_chams` sửa `MATERIAL_VAR_WIREFRAME` / `MATERIAL_VAR_FLAT` trên material dùng chung `chams::materials[0][0][1]`, nhưng `models::end()` chỉ reset trên `model_material[0]`, làm dính flag sang weapon chams.
  - Dòng 60 trong `apply_chams` so sánh 2 con trỏ stack `model_color != fcolor` (luôn `true`) thay vì so sánh từng kênh RGB.
- **Hướng sửa:** Reset đủ flag sau khi vẽ hand chams (hoặc tách material riêng) và so sánh `fabs(model_color[i] - fcolor[i]) > ...`.

### 18. Autowall, Grenade Trajectory, Nightmode & Config trùng key
- **Autowall (`obsidian/features/autowall.h`, dòng 168–172, 203–242):** Bước march thoát tường (`step 6..128`) có thể vượt quá `vEnd` khi địch đứng sát tường mỏng khiến `(fRange - fSumDist)` âm; nhánh trúng trực tiếp (`trace.m_pEnt == pTarget`) bỏ qua `fRangeModifier` falloff đoạn cuối.
- **Grenade Trajectory (`obsidian/features/esp.h`, dòng 1003–1012):** Khi `tr.fraction < 1.0f`, dòng 1011 gán `next = tr.endpos` mà không `break` hoặc phản xạ `vel` → quỹ đạo vẽ xuyên thẳng qua tường.
- **Nightmode (`obsidian/features/misc.h`, dòng 327–338):** Khi bật `nightmode`, dòng 330 gọi `material->alpha_modulate(1.0f)`, ghi đè mất độ trong suốt của `sets->visuals.asus_walls`.
- **Config Manager (`obsidian/core/config_manager.h`, dòng 217, 354):** `sets->misc.antismac` đăng ký trùng thành `"antismac"` và `"antismac_dup"`; khi load `.ini`, giá trị `"antismac_dup"` âm thầm ghi đè `"antismac"`.

### 19. Lỗi bố cục & bind thừa trong Neverlose v4 UI (`obsidian/ui/menu.cpp`)
- Card **`ANTI-AIM`** khai báo `7` dòng (`NLBeginCard(..., 7)`) nhưng chỉ vẽ `6` dòng → dư 1 hàng trống phía dưới.
- `NLG_Rage_AADisable` đã seed trong `nl_binds_seeded` (panel `Binds`) nhưng chưa có nút/gear popup tương ứng trên UI để gán phím.

---

# Phần 2 — Lỗi Sai Công Dụng, Wiring UI ↔ In-Game & Thiếu Lưu Config (#20–#40)

### 20. 8 tùy chọn Visual của Neverlose v4 chỉ chạy ở Preview, không có tác dụng in-game & không lưu config
- **File:** `obsidian/ui/menu.cpp` (dòng 2890–2899, 5036–5037, 5061–5062, 5105–5106, 5127, 5135)
- **Nguyên nhân:** `nl_esp_box_style`, `nl_esp_box_fill`, `nl_esp_ammo_bar` (không nối `sets->visuals.esp_bar[2]`), `nl_esp_wpn_icon`, `nl_chams_glow`, `nl_wpn_chams` (không nối `sets->visuals.other_chams[0]`), `nl_wings_style`, `nl_circle_style` đều là biến `static` nội bộ trong `menu.cpp`.
- **Ảnh hưởng:** Chỉnh trong menu chỉ đổi hình minh họa preview; vào game `esp.h` và `model_manager.h` không hề đọc các tùy chọn này.
- **Hướng sửa:** Chuyển toàn bộ sang `sets->visuals.*`, đăng ký vào `config_manager.h`, và đọc thật trong `esp.h` / `model_manager.h`.

### 21. Chams mode `3..10` trên menu bị lệch hoàn toàn với in-game (`model_manager.h`)
- **File:** `obsidian/ui/menu.cpp` (dòng 1188, 2896, 5077, 5087, 5096–5101) vs `obsidian/models/model_manager.h` (dòng 99–116)
- **Nguyên nhân:** Menu có 10 mode (`1: Flat Matte` .. `10: 24K Gold`), nhưng `model_manager.h` chỉ xử lý `1` (Flat), `2` (Shine), `3` (Wireframe).
- **Ảnh hưởng:** Chọn `3: Glow Rim` vào game lại ra **Wireframe**; chọn `8: Wireframe Mesh` và `4..7, 9..10` đều rơi về solid thường. Neverlose v4 đặt mặc định `nl_last_chams = 4` (chưa implement in-game).
- **Hướng sửa:** Đồng bộ enum mode giữa menu và `model_manager.h` hoặc tạo material tương ứng cho từng mode.

### 22. Head Item `6..8` (`Samurai Kabuto`, `Kitsune Mask`, `Cyber Visor`) chết in-game — mà mặc định lại là `6`
- **File:** `obsidian/ui/menu.cpp` (dòng 2897, 5078, 5088–5089, 5113–5118) vs `obsidian/features/esp.h` (dòng 1187–1268)
- **Nguyên nhân:** `esp.h` chỉ vẽ `acc_mode == 1..5`; mode `6, 7, 8` chưa có nhánh xử lý in-game.
- **Ảnh hưởng:** Vì `nl_last_head_acc = 6`, bật công tắc **Head Item** trong Neverlose v4 sẽ **không hiện gì trong game** cho tới khi đổi về `1..5`.
- **Hướng sửa:** Bổ sung vẽ mode `6..8` trong `esp.h` và/hoặc đổi mặc định về `1..5`.

### 23. `sets->visuals.chams_ignore_local` (`Ignore Local`) bị ngược logic boolean
- **File:** `obsidian/ui/menu.cpp` (dòng 1192, 5108) vs `obsidian/models/model_manager.h` (dòng 447)
- **Nguyên nhân:** Dòng 447 kiểm tra `if (is_player && sets->visuals.chams > 0 && (!is_local || sets->visuals.chams_ignore_local))`.
- **Ảnh hưởng:** **Bật** `Ignore Local` (`true`) lại **áp Chams lên bản thân**; **tắt** (`false`) mới bỏ qua bản thân.
- **Hướng sửa:** Đổi thành `(!is_local || !sets->visuals.chams_ignore_local)`.

### 24. ~40 Keybind gear popup Neverlose v4 chỉ để trưng, thiếu popup `NLG_Msc_AutoPeek`, và Keybinds HUD tắt khi đóng menu
- **File:** `obsidian/ui/menu.cpp` (dòng 2038–2086, 4368–4376, 4817–5337, 5294, 5561), `obsidian/hooks/hooks.h` (dòng 451)
- **Nguyên nhân:**
  - Chỉ 9 bind được seed nối `bind_t*`; ~40 gear popup còn lại ghi vào `NLBindEntry::local` không có code nào poll.
  - Dòng 5294 (`NLG_Msc_AutoPeek`) thiếu `NLBeginGearPopup("NLG_Msc_AutoPeek", ...)` nên bấm nút bánh răng không mở gì.
  - `nl_show_binds_hud` nằm trong `Menu::Render()`, nhưng `hooks.h:451` chỉ gọi khi `Menu::show_menu || sets->menu.opened`.
- **Ảnh hưởng:** Đóng menu là Keybinds HUD biến mất; ~40 keybind không có tác dụng trong game.
- **Hướng sửa:** Nối các bind thật với `bind_t*`, thêm popup `NLG_Msc_AutoPeek`, và tách vẽ Keybinds HUD ra ngoài điều kiện `show_menu`.

### 25. `Spectators` (`sets->spec.opened`) và `Info Window` (`sets->info.opened`) hoàn toàn chết
- **File:** `obsidian/ui/menu.cpp` (dòng 5224–5225), `obsidian/hooks/hooks.h` (dòng 906, 960–971), `obsidian/legacy/ui_info.h`, `obsidian/legacy/ui_spectators.h`
- **Nguyên nhân:** Hai header cửa sổ legacy không bao giờ được include/gọi; vòng lặp thu thập dữ liệu ở `hooks.h:960–971` đang bị comment.
- **Ảnh hưởng:** Bật không hiện cửa sổ nào (chỉ ép vòng lặp player ở `hooks.h:906` chạy mỗi tick).
- **Hướng sửa:** Nối lại dữ liệu và hàm render hoặc ẩn khỏi menu.

### 26. `Impact Rings` không hiện nếu tắt `Bullet Tracers`
- **File:** `obsidian/hooks/hooks.h` (dòng 1457–1463), `obsidian/features/esp.h` (dòng 605–634)
- **Nguyên nhân:** `fire_event_clientside_hook` chỉ push event `bullet_impact` khi `sets->visuals.bullet_tracers == true`, trong khi `impact_rings` đọc từ chính danh sách đó.
- **Ảnh hưởng:** Bật `Impact Rings` mà tắt `Bullet Tracers` → không có vòng nào hiện.
- **Hướng sửa:** Đổi điều kiện push thành `sets->visuals.bullet_tracers || sets->visuals.impact_rings`.

### 27. `Item Light Beams` không chạy nếu tắt world ESP filters
- **File:** `obsidian/features/esp.h` (dòng 1100–1105, 1147, 1628, 1640, 1705)
- **Nguyên nhân:** `world_filters` không tính `sets->visuals.item_light_beams`, nên `max_ents` dừng ở `max_clients + 1`; ngay cả khi bật `esp_filter[1]`, dòng 1147 vẫn skip `CPlantedC4` nếu `!esp_filter[4] && !bomb_timer`.
- **Ảnh hưởng:** Bật `Item Light Beams` một mình sẽ không thấy cột sáng ở súng rơi / C4.
- **Hướng sửa:** Thêm `sets->visuals.item_light_beams` vào `world_filters` và điều kiện không skip `CPlantedC4`.

### 28. Legit `Draw FOV` bỏ qua màu đã chọn (`fov_circle_color`)
- **File:** `obsidian/ui/menu.cpp` (dòng 4902, 4946), `obsidian/features/esp.h` (dòng 954–965)
- **Nguyên nhân:** `esp.h:958` hardcode `color::lm().with_alpha(220)` thay vì đọc `sets->visuals.fov_circle_color`.
- **Ảnh hưởng:** Đổi màu ở nút `Draw FOV` không có tác dụng trong game.
- **Hướng sửa:** Truyền `sets->visuals.fov_circle_color` khi vẽ FOV của legit aimbot.

### 29. Weapon Skins trỏ tới 13 file VTF custom không tồn tại
- **File:** `obsidian/models/model_manager.h` (dòng 300–315, 363–401), `obsidian/ui/menu.cpp` (dòng 5276–5280)
- **Nguyên nhân:** Toàn bộ đường dẫn `vgui/ak47/v_adidas`, `bloodsport`, `neon_rider`, `vgui/deagle/v_kitty`, `vgui/knife/v_karam`... không có trong repo lẫn CS:S gốc.
- **Ảnh hưởng:** Kéo slider skin không đổi texture hoặc hiện ô caro lỗi.
- **Hướng sửa:** Kèm bộ VTF/VMT tương ứng hoặc kiểm tra tồn tại file trước khi hiển thị tùy chọn skin.

### 30. Tab `Models` Neverlose v4 không gọi `ModelMgr::RefreshDynamicModels()`
- **File:** `obsidian/ui/menu.cpp` (dòng 1215 vs 5245–5271)
- **Nguyên nhân:** Chỉ layout Gamesense gọi `RefreshDynamicModels()` khi mở tab ESP.
- **Ảnh hưởng:** Model mới thêm vào `cstrike/models/` không xuất hiện trong Neverlose v4.
- **Hướng sửa:** Gọi `RefreshDynamicModels()` (1 lần khi mở tab hoặc qua nút Refresh) ở Neverlose v4.

### 31. Bật `Head Item` làm rò toàn bộ ESP lên đồng đội (dù tắt `Draw Teammates`)
- **File:** `obsidian/features/esp.h` (dòng 1147, 1171)
- **Nguyên nhân:** Điều kiện skip đồng đội có thêm `!sets->visuals.head_accessory`; khi đội mũ (`> 0`), đồng đội lọt qua dòng 1147 (dòng 1171 chỉ ẩn mũ).
- **Ảnh hưởng:** Box, Name, HP/Armor/Ammo bar, Skeleton, Flags, Snaplines đều bị vẽ lên đồng đội.
- **Hướng sửa:** Bỏ `!sets->visuals.head_accessory` khỏi điều kiện skip đồng đội.

### 32. `Camera FOV` (`sets->visuals.fov`) phá zoom khi ngắm AWP/Scout/AUG/SG552
- **File:** `obsidian/hooks/hooks.h` (dòng 1270–1271)
- **Nguyên nhân:** Ghi đè `p_setup->fov = sets->visuals.fov` vô điều kiện mà không kiểm tra `global::local->is_scoped()` và `sets->visuals.enabled`.
- **Ảnh hưởng:** Đang ngắm zoom vẫn bị kéo rộng lại bằng custom FOV.
- **Hướng sửa:** Chỉ ghi đè khi `sets->visuals.enabled && !global::local->is_scoped()`.

### 33. `chams::other::run` để kẹt `MATERIAL_VAR_IGNOREZ` ở pass visible
- **File:** `obsidian/models/model_manager.h` (dòng 187–205)
- **Nguyên nhân:** Khi `other_style[0] == false` và `other_style[2] == true` (XQZ), dòng 191 bật `MATERIAL_VAR_IGNOREZ` trên `model_material` nhưng không tắt lại trước khi vẽ pass visible ở dòng 202–205.
- **Ảnh hưởng:** Pass visible vẫn bị vẽ xuyên tường.
- **Hướng sửa:** Set lại `MATERIAL_VAR_IGNOREZ = false` trước pass visible.

### 34. Banner kill Hitmarker bay ra ngoài mép trên màn hình & alpha kẹt `255`
- **File:** `obsidian/hooks/events.h` (dòng 99, 103, 124–151)
- **Nguyên nhân:** `percent` chạy từ `4.0` về `0.9`; dòng 145 tính `y = (centery / 10.f * percent) - (centery / 4.f)` bị **âm** khi `percent < 2.5`; alpha nhân lên tới `350..508` rồi clamp về `255` trong ~1.5s đầu.
- **Ảnh hưởng:** Chữ kill trôi khỏi mép trên hơn nửa thời gian hiển thị và không fade mượt.
- **Hướng sửa:** Chuẩn hóa `frac = clamp((kill_timer - realtime) / 3.f, 0.f, 1.f)` để tính `y` và `alpha` trong `0..255`.

### 35. Cờ `HK` (`flag_hk`) không kiểm tra mũ (`m_bHasHelmet`)
- **File:** `obsidian/features/esp.h` (dòng 1437–1444)
- **Nguyên nhân:** Chỉ check `if (ap_val > 0)` rồi luôn in `"HK"`.
- **Ảnh hưởng:** Địch chỉ mua giáp Kevlar (không mũ) vẫn hiện `"HK"`.
- **Hướng sửa:** Kiểm tra `m_bHasHelmet` để phân biệt `"HK"` và `"K"`.

### 36. `esp::last_shot_eye_pos` chưa bao giờ được gán giá trị
- **File:** `obsidian/features/esp.h` (dòng 191, 200), `obsidian/hooks/hooks.h` (dòng 1460–1462)
- **Nguyên nhân:** Luôn bằng `(0, 0, 0)`.
- **Ảnh hưởng:** `bullet_tracers` luôn fallback sang `global::local->get_eye_pos()` bị trễ sau khi đạn bay.
- **Hướng sửa:** Lưu `last_shot_eye_pos` ngay lúc bắn (`IN_ATTACK`) trong `CreateMove`.

### 37. `Distance Fade` (`sets->visuals.fade`) không mờ theo khoảng cách
- **File:** `obsidian/ui/menu.cpp` (dòng 5029), `obsidian/features/esp.h` (dòng 1122, 1159)
- **Nguyên nhân:** Chỉ cộng/trừ alpha `±7` mỗi frame theo trạng thái dormant/occluded (phụ thuộc FPS), không tính khoảng cách.
- **Ảnh hưởng:** Không có hiệu ứng mờ dần theo khoảng cách thật và tốc độ fade thay đổi theo FPS.
- **Hướng sửa:** Nhân theo `dist` thực tế hoặc đổi tên đúng nghĩa + nhân `frametime`.

### 38. Gamesense UI giấu slider `ASUS Walls` vào trong `if (nightmode)`
- **File:** `obsidian/ui/menu.cpp` (dòng 1338–1343), `obsidian/features/misc.h` (dòng 327–338)
- **Nguyên nhân:** Slider chỉ hiện khi `nightmode == true`, mà chính nhánh đó trong `misc::nightmode()` lại ép `alpha_modulate(1.0f)`.
- **Ảnh hưởng:** Không thể chỉnh độ trong suốt tường từ giao diện Gamesense.
- **Hướng sửa:** Đưa slider `ASUS Walls` ra ngoài `if (nightmode)` và tôn trọng alpha khi `nightmode` bật.

### 39. 4 card `NLBeginCard` bị khai báo sai số dòng trong Neverlose v4 (bên cạnh `ANTI-AIM` ở #19)
- **File:** `obsidian/ui/menu.cpp`
  - Dòng 4849 (`ACCURACY`): khai báo `5`, vẽ `4` (dư 1 dòng trống).
  - Dòng 4885 (Legit `MAIN`): khai báo `3`, vẽ `2` (dư 1 dòng trống).
  - Dòng 4979 (`BACKTRACK & MELEE`): khai báo `7`, vẽ **`8`** → **cắt mất dòng `Auto Crouch`**.
  - Dòng 5186 (`EFFECTS`): khai báo `6`, vẽ `5` (dư 1 dòng trống).
- **Hướng sửa:** Cập nhật lại tham số `row_count` khớp đúng số dòng thực tế.

### 40. Thiếu / dư trường trong `config_manager.h`
- **File:** `obsidian/core/config_manager.h` (dòng 172–173, 179, 190), `obsidian/core/settings.h` (dòng 43, 50), `obsidian/ui/menu.cpp` (dòng 2890–2899)
- **Thiếu (không được Save/Load):** 8 biến visual Neverlose v4, ~40 keybind local, `Menu::current_layout`, `nl_surface_mode`, `sets->info.style[0..5]` (còn `//TODO`), `sets->menu.x/y`, và kênh alpha `color::a` của toàn bộ màu.
- **Lưu thừa (không có code đọc):** `esp_show[4]` (`steps`), `esp_show[5]` (`shots`), `esp_check[1]` (`on_sound`).
- **Hướng sửa:** Bổ sung serialization cho các trường còn thiếu và gỡ các trường chết.

---

# Phần 3 — Audit Sâu Core / SDK / D3D9 / Win32 / App (#41–#51)

### 41. [P0] VEH `SafeCrashHandler` timeout UAF, closed-handle race & deadlock Loader/Heap lock
- **File:** `obsidian/app/dllmain.cpp` (dòng 169–173, 181–212, 215–251)
- **Nguyên nhân:**
  - `SafeCrashHandler` tạo `g_DumpDoneEvent` (dòng 236, không bao giờ wait), tạo `DumpWorkerThread` (dòng 238) và đợi `WaitForSingleObject(hThread, 5000)`. Nếu `MiniDumpWriteDump` > 5s, handler đóng `g_DumpDoneEvent`, reset `g_Dumping = 0` và return `EXCEPTION_CONTINUE_SEARCH` (hủy stack chứa `g_CrashPointers`), trong khi worker thread vẫn đọc pointer dangling và gọi `SetEvent` trên handle đã đóng.
  - Gọi `CreateThread` + wait trong VEH sẽ deadlock nếu crash xảy ra khi giữ OS Loader Lock; gọi `LogTrace()` (`std::ofstream` / `printf`) trong worker thread sẽ deadlock nếu crash xảy ra trong CRT heap lock.
- **Ảnh hưởng:** Treo cứng game (deadlock) khi crash, lỗi handle hoặc dump bị hỏng.
- **Hướng sửa:** Không cấp phát heap / `std::ofstream` / `CreateThread` trong VEH; dùng handle file Win32 mở sẵn và ghi đồng bộ trực tiếp hoặc tách crash reporter process ngoài.

### 42. [P0] Data race `g_DebugLog` & `DLL_PROCESS_DETACH` không đợi `MainInitThread`
- **File:** `obsidian/app/dllmain.cpp` (dòng 18–32, 181, 203, 205, 281–330, 399–409)
- **Nguyên nhân:** `static std::ofstream g_DebugLog` được mở/ghi/flush không mutex từ cả `MainInitThread` lẫn `DumpWorkerThread`, rồi bị đóng trong `DLL_PROCESS_DETACH` mà không báo dừng hay đợi `MainInitThread` (vốn có thể sleep/poll tới 60s).
- **Ảnh hưởng:** UB / crash khi log song song hoặc unload lúc đang khởi tạo.
- **Hướng sửa:** Bảo vệ `g_DebugLog` bằng mutex/CRITICAL_SECTION và dùng stop event để dừng `MainInitThread` sạch sẽ trước khi đóng/unload.

### 43. [P0] `memory::pattern` thiếu backtracking & đọc tràn bộ nhớ (OOB) khi kết thúc bằng `?`
- **File:** `obsidian/core/memory_utils.h` (dòng 11–48)
- **Nguyên nhân:**
  - **Thiếu backtracking (dòng 41–45):** Khi mismatch sau một đoạn khớp dở (`firstMatch != 0`), reset `pat = pattern.c_str()` nhưng vòng `for` vẫn `pCur++` thay vì quay lại `firstMatch`. Mọi pattern có tiền tố lặp (ví dụ `"55 8B EC"` trên `55 55 8B EC`) đều bị bỏ sót.
  - **OOB read (dòng 33–39):** Nếu `pat` kết thúc bằng dấu `"?"` đơn (`pat[0] == '?'`, `pat[1] == '\0'`), dòng 33 đọc `pat[2]` (vượt `'\0'`); nếu khác `0` sẽ đọc `*(WORD*)pat` và nhảy `pat += 2` vào vùng nhớ ngoài chuỗi.
- **Ảnh hưởng:** Miss signature hợp lệ hoặc access violation crash khi quét pattern kết thúc bằng `?`.
- **Hướng sửa:** Parse pattern thành mảng `(byte, mask)` trước khi quét và rewind `pCur` về `firstMatch` khi mismatch.

### 44. [P0] `vthook::initialize` Use-After-Free khi gọi lại & thiếu copy/move guard (Rule of Three)
- **File:** `obsidian/core/memory_utils.h` (dòng 65–122)
- **Nguyên nhân:** Nếu gọi `initialize(pp_class_base)` khi đang hook mà chưa `unhook()`, dòng 106–110 `delete[] newvt` trong khi `*pp_class_base` vẫn trỏ vào `&newvt[1]`; dòng 112–118 liền đọc `get_vt_count(oldvt)` và `memcpy` từ vùng nhớ đã giải phóng. Class sở hữu `newvt` nhưng không `= delete` copy constructor/assignment.
- **Ảnh hưởng:** Heap Use-After-Free khi re-init; double-free nếu copy `vthook`.
- **Hướng sửa:** Gọi `unhook()` trước khi `delete[] newvt` và `= delete` copy constructor/assignment.

### 45. [P0] `INetChannel` / `CNetChan` bị lệch vtable 1–3 slot
- **File:** `obsidian/sdk/network.h` (dòng 60–129)
- **Nguyên nhân:** 3 hàm pure virtual bị comment bỏ: `SetDemoRecorder` (dòng 72), `SendData` (dòng 90), `SendDatagram` (dòng 95). Mọi virtual method đứng sau (`SetChallengeNr`, `Reset`, `Clear`, `Shutdown`, `SendNetMsg`, `SetChoked`, `Transmit`...) đều bị dịch lên `-1`, `-2`, hoặc `-3` slot so với `CNetChan` thật của Source Engine.
- **Ảnh hưởng:** Gọi bất kỳ hàm virtual nào sau `SetTimeout` sẽ nhảy vào sai hàm engine → crash ngay lập tức.
- **Hướng sửa:** Giữ đủ 3 slot placeholder (pure virtual) đúng thứ tự vtable CS:S v92.

### 46. [P0] `d3d::font::draw` / `size` / `size_w` null dereference & lỗi ODR
- **File:** `obsidian/hooks/d3d_render.h` (dòng 40, 46, 64, 78–153, 353, 380)
- **Nguyên nhân:** `size()`, `size_w()`, `draw()`, `draw_w()` truyền `text`/`fmt` thẳng vào `vsnprintf`/`wcslen`/`vswprintf` không check null (ở `draw()`, `vsnprintf` chạy dòng 114 *trước* check `!device || !fonts[font_id]` dòng 117). 7 hàm tự do (`setup`, `reset`, `restore`, `draw`, `draw_w`, `screen_transform`, `w2s`) thiếu `inline` trong header.
- **Ảnh hưởng:** Crash ngay khi chuỗi là `nullptr`; lỗi linker `LNK2005` nếu include ở >1 file `.cpp`.
- **Hướng sửa:** Check `!fmt` / `!text` và kiểm tra `!device || !fonts[font_id]` trước `vsnprintf`; thêm `inline` cho các hàm định nghĩa trong header.

### 47. [P0] `widgets.h`: OOB read, null deref, format-string, chia 0, biến chưa khởi tạo & ODR
- **File:** `obsidian/ui/widgets.h`
  - **`keybinder` (dòng 661–665, 707):** Không kiểm tra `value.key <= 255`; các VK hợp lệ chưa map (`0x0D`, `0x7C..0xFE`) có `keynames[value.key] == nullptr` truyền thẳng làm `fmt` vào `font::draw` → crash `vsnprintf`.
  - **`combo_t` (dòng 349–378, 455, 496):** Không kẹp `*value` vào `[0, size - 1]`; mỗi constructor bỏ sót khởi tạo con trỏ kia (`value` vs `values`); early return trong `on_logic()` để `x, x1, y, y1, p_cont` chưa khởi tạo.
  - **`slider<T>` (dòng 258, 267):** Chia 0 khi `pmax == pmin`; underflow khi `T` unsigned.
  - **`pageswitcher` (dòng 715, 724–735):** Thiếu check `tab >= 0 && tab < tab_max` và `size > 0` (nếu `size == 0`, bấm `>` ra `page[tab] = -1` → OOB `names[-1]`).
  - **Format-string & thiếu null check `sets` (dòng 57, 190, 214, 273, 437, 485, 496, 503, 631, 707–708, 735, 765):** Truyền trực tiếp label làm `fmt` thay vì `"%s", ...`.
  - **ODR (dòng 21–46, 53, 125, 171, 594, 636, 713, 741, 771):** Biến toàn cục và hàm định nghĩa trong header không có `inline`.

### 48. [P1] `preview_win32.cpp`: rò `HWND`, rò bộ nhớ font ImGui & `Reset()` không kiểm tra lỗi
- **File:** `obsidian/app/preview_win32.cpp` (dòng 61–66, 126–134, 264–287)
- **Nguyên nhân:**
  - Nếu `CreateDeviceD3D(hwnd)` lỗi, không gọi `DestroyWindow(hwnd)` trước `UnregisterClass` → rò `HWND`.
  - Đặt `skeet_cfg.FontDataOwnedByAtlas = false` *trước* `AddFontFromFileTTF` → ImGui cấp phát buffer file font nhưng không bao giờ giải phóng.
  - `ResetDevice()` gọi `ImGui_ImplDX9_CreateDeviceObjects()` kể cả khi `Reset()` thất bại; `WM_SIZE` không check `w == 0 || h == 0`.
- **Hướng sửa:** Gọi `DestroyWindow(hwnd)` khi fail; giữ `FontDataOwnedByAtlas = true` cho `AddFontFromFileTTF`; chỉ recreate device objects khi `SUCCEEDED(hr)` và bỏ qua `WM_SIZE` kích thước 0.

### 49. [P1] `dllmain.cpp`: rò GDI font & stream console khi timeout
- **File:** `obsidian/app/dllmain.cpp` (dòng 150–163, 257–261, 305–307, 335–337)
- **Nguyên nhân:** `AddFontResourceExA(..., FR_PRIVATE, 0)` nạp tối đa 14 font nhưng không gọi `RemoveFontResourceExA` khi unload; nhánh timeout gọi `FreeConsole()` mà không đóng/khôi phục `stdout/stderr/stdin` đã redirect bằng `freopen_s`.
- **Ảnh hưởng:** Rò tài nguyên GDI mỗi lần reinject; dangling stream sau khi timeout.
- **Hướng sửa:** Lưu đường dẫn font đã nạp để `RemoveFontResourceExA` lúc detach và đóng/restore stdio trước `FreeConsole()`.

### 50. [P1] `trace_utils.h`: lỗi ODR, stub `DidHitWorld`/`GetEntityIndex` sai & `trace_t` chưa khởi tạo
- **File:** `obsidian/sdk/trace_utils.h` (dòng 203, 248, 255–275)
- **Nguyên nhân:** `DidHitWorld()`, `DidHitNonWorldEntity()`, `GetEntityIndex()` thiếu `inline`; `DidHitWorld()` luôn trả `false` và `GetEntityIndex()` luôn trả `-1` (khiến `DidHitNonWorldEntity()` trả `true` ngay cả khi trúng `CWorld`); constructor mặc định của `CBaseTrace`/`CGameTrace` không zero-init các field (`fraction`, `m_pEnt`, `allsolid`, `startsolid`).
- **Ảnh hưởng:** Lỗi linker đa TU, check trúng tường/địch sai nếu dùng, và UB khi đọc `trace_t` chưa ghi.
- **Hướng sửa:** Thêm `inline`, implement đúng `DidHitWorld()` / `GetEntityIndex()` dựa trên `m_pEnt`, và value-initialize các field trong constructor.

### 51. [P2] Các lỗi nhỏ cụ thể khác trong Core / SDK
- **`obsidian/sdk/interfaces.h` (dòng 252, 430–433, 634–639):** `cinput::m_fCameraInThirdPerson()` thiếu `if (!this) return nullptr;` (trả địa chỉ rác `0x8D`); `ivmodelinfo::get_model_materials` thiếu check `!ppMaterial`; `ivengineclient::is_screenshoting()` sai vtable index `77`.
- **`obsidian/core/checksum_crc.h` (dòng 93–172):** `CRC32_ProcessBuffer` thiếu check `nBuffer <= 0` / null pointer (giá trị âm loop ~`2^31` lần đọc OOB).
- **`obsidian/core/vector_math.h` (dòng 60):** Khai báo `Vector operator-(void) const;` nhưng chưa định nghĩa (lỗi linker nếu gọi).
- **`obsidian/core/local_cvars.h` (dòng 50):** Constructor `ccvar(const char* name, ...)` gán `this->name = name` không check null.
- **`obsidian/sdk/dt_recv.h` (dòng 19, 63):** `V_snprintf` chỉ khai báo, không định nghĩa; `DVariant()` để union payload chưa khởi tạo.
- **`obsidian/core/types.h` (dòng 57):** `INPUT input;` trong `send_key` chưa zero-init (`INPUT input = {};`).
