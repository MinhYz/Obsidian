# Obsidian CS:S — Tổng Hợp Kiểm Tra Lỗi Tồn Đọng (56 Bugs)

- **Branch / Commit tham chiếu**: `HEAD` (`85900d0` — *Fix CClientState pointer capture causing CreateMove crash*)
- **Ngày tổng hợp**: `2026-12-19`
- **Ghi chú về `bugs/crash_dump.dmp`**: File dump tạo lúc `19:32` (`obsidian.dll + 0x11aa7`, `0xC0000005` đọc `0x18` khi `ECX = 0x8`) là crash của build **trước** commit `85900d0` (lỗi `_clientstate->m_NetChannel`). Commit `85900d0` đã vá tạm bằng RVA cứng `0x4777B8` (xem thêm bug `#18`).

---

## Bảng Tóm Tắt Theo Nhóm

| Nhóm | Phạm vi | Số lượng | Mức độ nổi bật |
| :--- | :--- | :---: | :--- |
| **1** | Core Engine, ABI, VTable & An toàn bộ nhớ | 18 (`#01` – `#18`) | Critical / High |
| **2** | Packet, Networking & Command Pipeline | 5 (`#19` – `#23`) | Critical / High |
| **3** | Combat (Silent Aim / Rage / Legit / Backtrack / Trigger / Knife) | 13 (`#24` – `#35`, `#56`) | High / Medium |
| **4** | Movement & Misc | 3 (`#36` – `#38`) | Medium |
| **5** | Visuals, Thirdperson, ESP, Chams, Models, DX9 & Fonts | 12 (`#39` – `#50`) | High / Medium |
| **6** | UI (`menu.cpp`), Config, Injector, Preview Apps & Scripts | 5 (`#51` – `#55`) | Medium / Low |
| **Tổng** | **Toàn bộ codebase** | **56** | — |

---

## Nhóm 1 — Core Engine, ABI, VTable & Memory Safety (Crash / UB)

### `#01` [CRITICAL] `_globals` capture từ `server.dll` thay vì `client.dll`
- **Vị trí**: `obsidian/sdk/game_core.h:107`, `obsidian/hooks/hooks.h:664-690`
- **Nguyên nhân**: `pl_info_manager` capture `PlayerInfoManager002` từ **`server.dll`**.
- **Triệu chứng**: Khi chơi Coop / server bạn bè (không tự host):
  - Nếu chưa từng tạo phòng local → `server.dll` chưa load → `_globals == nullptr` → điều kiện `if (... && _globals && ...)` ở `hooks.h:667` **bỏ qua toàn bộ `CreateMove`** (chết sạch Rage, Silent, Legit, Trigger, Backtrack, Bhop, Anti-Aim, FakeLag, NoFlash, NoSmoke...).
  - Nếu từng tạo phòng local trước đó → `_globals` trỏ vào `CGlobalVars` chết của `server.dll` cũ (đóng băng `curtime`/`realtime`, sai `interval_per_tick`).
- **Hướng fix**: Lấy `CGlobalVars` từ `client.dll` (thông qua `CHLClient::Init` vtable index `0`).

### `#02` [CRITICAL] `class convar` thiếu 24 byte phần `ConCommandBase` (sai ABI)
- **Vị trí**: `obsidian/sdk/game_defs.h:867-937`, `obsidian/features/ragebot.h:65-75`, `obsidian/features/misc.h:390-398`
- **Nguyên nhân**: `convar` chỉ kế thừa `iconvar`, thiếu phần `ConCommandBase` ở đầu (`vtable`, `m_pNext`, `m_bRegistered`, `m_pszName`, `m_pszHelpString`, `m_nFlags` ở `0x14`, rồi `IConVar` mới bắt đầu ở `0x18`).
- **Triệu chứng**:
  - `rage::get_lerp_time()` đọc `c_interp->m_fValue` thực chất đang đọc `m_nFlags` (`0x14`) thay vì `m_fValue` (`0x2C`) → sai `tick_count`.
  - `misc::pure_bypass()` gọi `sv_pure->set_value(0)` nhảy nhầm vào vtable index `2` của `ConCommandBase` → **crash ngay khi bật `SV_Pure Bypass`**.
- **Hướng fix**: Sửa đầy đủ layout `ConCommandBase` + `ConVar` theo đúng ABI Source Engine CS:S v92 (và `IConVar` offset `0x18`).

### `#03` [CRITICAL] `ISurface::set_font_glyph_set` thiếu 2 tham số → lệch stack (`ESP +8`)
- **Vị trí**: `obsidian/sdk/interfaces.h:126-130`
- **Nguyên nhân**: Trong `VGUI_Surface030`, `SetFontGlyphSet` là `__thiscall` nhận **9 tham số** (`..., int flags, int nRangeMin = 0, int nRangeMax = 0`, callee dọn `0x24` byte). Wrapper hiện chỉ truyền **7 tham số** (`0x1C` byte).
- **Triệu chứng**: Mỗi lần gọi `surf::font::setup()`, engine pop thừa 8 byte khỏi stack và đọc giá trị rác làm `nRangeMin`/`nRangeMax` → crash hoặc hỏng stack.
- **Hướng fix**: Bổ sung 2 tham số mặc định `int nRangeMin = 0, int nRangeMax = 0` vào typedef và lời gọi `vfunc`.

### `#04` [CRITICAL] `IVRenderView::get_color_modulation` khai báo sai kiểu trả về (`float` thay vì `void`)
- **Vị trí**: `obsidian/sdk/interfaces.h:681-685`
- **Nguyên nhân**: Typedef `typedef float(__thiscall* get_blend_fn)(void*, float*);` trong khi hàm engine trả `void`.
- **Triệu chứng**: Trên x86, compiler sinh lệnh `fstp st(0)` sau `call`, gây x87 FPU stack underflow trên mọi lần gọi `apply_chams()`.
- **Hướng fix**: Đổi kiểu trả về của typedef và hàm thành `void`.

### `#05` [HIGH] `centity::is_player()` dùng vtable offset cũ `0x200` (CS:S v34)
- **Vị trí**: `obsidian/sdk/game_classes.h:34-38`
- **Nguyên nhân**: Offset `0x200` (index `128`) là của bản CS:S cũ (v34); bản SteamPipe / v92 đã dịch index.
- **Triệu chứng**: `ctracefilternoplayer::ShouldHitEntity` trong `autowall.h` gọi trực tiếp `entity->is_player()` trên mọi entity chạm ray → gọi nhầm hàm / crash.
- **Hướng fix**: Kiểm tra qua `get_class_id() == CCSPlayer` (hoặc resolve động tên class) thay vì vtable offset cứng.

### `#06` [MEDIUM] `cweapon::get_data()` sai chữ ký `__thiscall`
- **Vị trí**: `obsidian/sdk/game_defs.h:1019`, `obsidian/sdk/game_classes.h:498-501`
- **Nguyên nhân**: Typedef `fileweaponinfo_t& (__thiscall* get_data_fn)()` thiếu tham số `void*` cho `this` và không check null `game::signatures::get_wpn_data`.
- **Triệu chứng**: Hiện chưa được gọi, nhưng gọi tới sẽ crash ngay.
- **Hướng fix**: Sửa thành `fileweaponinfo_t* (__thiscall* get_data_fn)(void*)`, truyền `this` và null-check `get_wpn_data`.

### `#07` [LOW] `centity::get_spec_player()` thiếu ép kiểu `(dword)`
- **Vị trí**: `obsidian/sdk/game_classes.h:448`
- **Nguyên nhân**: `*(dword*)(this + offsets::obs_target)` thực hiện pointer arithmetic trên `centity*` (hiện chỉ tình cờ đúng vì `sizeof(centity) == 1`).
- **Hướng fix**: Ép kiểu `*(dword*)((dword)this + offsets::obs_target)`.

### `#08` [CRITICAL] Dangling pointers khi đổi map / disconnect (Use-After-Free)
- **Vị trí**: `obsidian/hooks/hooks.h:235-251`, `obsidian/hooks/hooks.h:311`, `obsidian/hooks/hooks.h:671-676`, `obsidian/features/misc.h:403-433`
- **Nguyên nhân**:
  - Khi `!_engine->in_game()`, `endscene_hook` không reset `global::local`, `global::weapon`, `global::local_observed`, `global::cmd` về `nullptr` → dòng `311` vẫn gọi `global::local->valid()` trên pointer `C_CSPlayer` đã bị giải phóng.
  - Khi `global::map_changed == true`, dòng `673` gọi `netchannel->unhook()` ghi vtable vào `CNetChan` cũ đã bị destroy (UAF) và không `delete netchannel` (leak).
  - `global::map_changed = false` đặt cuối `misc::run()` sau check `global::local->valid()` → kẹt `true` mỗi tick khi chết / spectate.
- **Hướng fix**: Clear toàn bộ global entity/cmd pointers khi `!in_game()`; không ghi lại vtable vào `CNetChan` đã chết; reset `map_changed` ở đầu vòng xử lý dù còn sống hay chết.

### `#09` [HIGH] `vthook` và `memory::pattern` thiếu phòng vệ
- **Vị trí**: `obsidian/core/memory_utils.h:15-18`, `obsidian/core/memory_utils.h:67-93`
- **Nguyên nhân**:
  - Constructor `vthook(DWORD**)` không zero-init members; nếu `initialize()` fail sớm sẽ để lại `class_base/newvt/oldvt/vtsize` rác.
  - Không copy RTTI pointer ở `oldvt[-1]` (`new DWORD[vtsize]` thay vì `vtsize + 1`) → crash nếu engine gọi `dynamic_cast`.
  - `memory::pattern()` không check `GetModuleHandleA` / `GetModuleInformation` trả `NULL`/`FALSE` → đọc từ địa chỉ `0`.
- **Hướng fix**: Zero-init members trong constructor, allocate `vtsize + 1` và copy `oldvt[-1]`, validate handle và `SizeOfImage` trong `pattern()`.

### `#10` [HIGH] Race condition `unhook()`/`rehook()` trong `draw_model_execute_hook`
- **Vị trí**: `obsidian/hooks/hooks.h:966-973`
- **Nguyên nhân**: Hook gọi `model_render->unhook()` rồi `rehook()` hàng trăm lần mỗi frame.
- **Triệu chứng**: Race condition / crash ngẫu nhiên khi bật multicore rendering (`mat_queue_mode 2`).
- **Hướng fix**: Gọi thẳng hàm gốc `o_draw_model_execute` thay vì tháo/lắp vtable mỗi lần vẽ.

### `#11` [CRITICAL] Ghi tràn buffer bone & xoay lặp ma trận trong `models::run`
- **Vị trí**: `obsidian/models/model_manager.h:406-434`, `obsidian/hooks/hooks.h:926-945`
- **Nguyên nhân**: Vòng `for (int b = 0; b < 128; b++)` ghi đủ 128 ma trận trực tiếp vào `p_custom_bone_to_world` dù engine chỉ cấp phát theo `studiohdr->numbones` (thường < 128).
- **Triệu chứng**: Heap/scratch buffer overflow trong `studiorender.dll`; sửa in-place khiến model bị xoay lặp nhiều lần ở các pass chams/shadow.
- **Hướng fix**: Đọc `studiohdr->numbones` (clamp `<= 128`), ghi ra bản copy local rồi truyền vào `o_draw_model_execute`.

### `#12` [HIGH] `static imaterial* model_material[32]` giữ con trỏ cũ & thiếu null check
- **Vị trí**: `obsidian/models/model_manager.h:167, 388`, `obsidian/sdk/game_classes.h:166`
- **Nguyên nhân**: Không reset `model_material[0] = nullptr` trước `get_model_materials`; `chams::other::run` dòng `167` dereference `model_material` không null-check.
- **Triệu chứng**: Có thể dùng con trỏ material cũ/dangling khi đổi map hoặc model không có material.
- **Hướng fix**: Dùng mảng local khởi tạo `{ nullptr }` và null-check trước khi gọi method trên `imaterial*`.

### `#13` [CRITICAL] Out-of-bounds, chia cho 0 và null `global::cmd` trong Backtrack
- **Vị trí**: `obsidian/models/model_manager.h:71-75`, `obsidian/features/esp.h:1229`, `obsidian/features/legit_aimbot.h:58-61, 410`, `obsidian/features/backtrack.h:92`
- **Nguyên nhân**:
  - `model_manager.h:71-75`: `records[p_info.entity_index][... % ticks]` không check `entity_index < 64` (dòng `391` gán `is_player = true` cả cho ragdoll/entity `>= 64` có tên chứa `"player"`/`"characters"`), không check `ticks > 0` và `global::cmd`.
  - `esp.h:1229`: gọi `global::cmd->tick_count` trong `painttraverse_hook` mà không null-check `global::cmd`, không check `id < 64` (server 64 slot có `id == 64`), không check `ticks > 0`.
  - `legit_aimbot.h:58-61, 410`: vòng lặp `id < sets->legit.backtrack.ticks` không clamp `<= 14` và không check `player_id < 64`.
- **Hướng fix**: Clamp `id` (`0..63`), `ticks` (`1..14`) và null-check `global::cmd` tại mọi nơi truy cập `records`.

### `#14` [HIGH] Gọi `->valid()` trên pointer có thể `nullptr` (UB dưới `/O2`)
- **Vị trí**: `obsidian/features/legit_aimbot.h:299-301`, `obsidian/features/esp.h:1348`
- **Nguyên nhân**: Check `if (this)` bên trong `centity::valid()` bị MSVC `/O2` được phép tối ưu loại bỏ vì gọi member function trên pointer null là UB.
- **Hướng fix**: Luôn kiểm tra `entity != nullptr && entity->valid()` và `global::local != nullptr && global::local->valid()` tại caller.

### `#15` [HIGH] Null pointer & biến chưa khởi tạo trong trace / `fake_ping`
- **Vị trí**: `obsidian/features/autowall.h:201`, `obsidian/features/trigger.h:46-60, 84-87`, `obsidian/features/misc.h:29-48`, `obsidian/core/utilities.h:24`
- **Nguyên nhân**:
  - `autowall.h:201`: truyền `nullptr` làm `itracefilter*` vào `trace_ray`.
  - `trigger.h:46-60, 84-87`: `trace_t trace;` không zero-init; `trace_forward` không check `_engine_trace` và có thể return sớm để lại `trace.m_pEnt` rác.
  - `misc.h:29-48`: `fake_ping` dùng `_globals->realtime` không null-check `_globals`.
  - `utilities.h:24`: `is_visible` gọi `_engine_trace->trace_ray` không null-check `_engine_trace`.
- **Hướng fix**: Truyền `itracefilter` hợp lệ, zero-init `trace_t trace = {};`, và thêm null-check `_engine_trace` / `_globals`.

### `#16` [HIGH] Tràn mảng phím & thiếu null-check `d3d_render.h`
- **Vị trí**: `obsidian/hooks/hooks.h:76-87`, `obsidian/core/settings.h:15-22`, `obsidian/hooks/d3d_render.h:137-149, 236, 341`
- **Nguyên nhân**:
  - `global::key[w_param]` và `bind_t::is()` không kiểm tra biên `0 <= key <= 0xFE`.
  - `d3d::font::draw_w()` thiếu `if (!fonts[font_id]) return;`; `filled_box()` và `get_screen_size()` thiếu check `device`.
- **Hướng fix**: Guard biên phím `0..0xFE` và null-check `device` / `fonts[font_id]`.

### `#17` [MEDIUM] Vòng lặp vô hạn, ghi vùng read-only & exception không bắt
- **Vị trí**: `obsidian/core/math_utils.h:21-28`, `obsidian/core/types.h:88-94`, `obsidian/core/local_cvars.h:121`
- **Nguyên nhân**:
  - `normalize_angle()` dùng `while` không check `std::isfinite` → treo game nếu gặp `NaN`/`Inf`.
  - `upper_to_lower()` ghi vào string literal `""` (vùng nhớ read-only → crash nếu gọi).
  - `cvar(x)` dùng `.at(x)` → throw `std::out_of_range` nếu `configs::on_inject()` chưa chạy / fail.
- **Hướng fix**: Check `std::isfinite` và dùng `remainderf`; viết lại `upper_to_lower` trả `std::string`; bảo vệ `cvar(x)` hoặc init mặc định.

### `#18` [HIGH] Offset/ID hardcode & bug `get_property` trong `offsets.h`
- **Vị trí**: `obsidian/sdk/game_core.h:189`, `obsidian/sdk/game_defs.h:104-305`, `obsidian/core/offsets.h:71-103, 199`
- **Nguyên nhân**:
  - `CClientState` đang hardcode RVA `0x4777B8` (chỉ đúng duy nhất 1 bản build `engine.dll` v92).
  - `class_ids` hardcode cứng và có 4 class bị trùng `= 0` (`CWeaponCubemap`, `CPropVehicleChoreoGeneric`, `CTeamTrainWatcher`, `CAI_BaseNPC`).
  - `offsets::get_property()` không `return` ngay khi tìm thấy prop ở subtable mà cộng dồn vào `extraOffset`.
  - `have_defuser = angles + sizeof(qangle)` đoán cứng thay vì quét Netvar `DT_CSPlayer` → `m_bHasDefuser`.
- **Hướng fix**: Pattern-scan `CClientState` (có fallback kiểm tra), resolve `class_ids` động từ `client->get_all_classes()`, sửa `get_property` return ngay khi khớp, quét Netvar `m_bHasDefuser`.

---

## Nhóm 2 — Packet, Networking & Command Pipeline

### `#19` [CRITICAL] `global::sendpacket` không được truyền ra `bSendPacket` của engine
- **Vị trí**: `obsidian/hooks/hooks.h:854-863`, `obsidian/features/misc.h:190-215, 350-388, 409`
- **Nguyên nhân**: `create_move_hook` móc `IBaseClientDLL::CreateMove` (index `21`) và chỉ sửa biến nội bộ `global::sendpacket` mà **không ghi ra `bSendPacket` trên stack của `CL_Move`** (hoặc `CreateMove` wrapper). Ngoài ra `misc.h:409` gọi `lag()` khi `lag_factor > 0`, nhưng dòng `192` lại return ngay nếu `!fakelag_enabled`.
- **Triệu chứng**: Fake Lag & Fake Duck **không hề choke packet trên mạng**, chỉ đếm giả trong RAM.
- **Hướng fix**: Hook `CL_Move` hoặc `IClientMode::CreateMove` / lấy `bool* bSendPacket` từ stack frame caller để điều khiển choke thật (giới hạn `<= 14` ticks), đồng thời đồng bộ điều kiện `fakelag_enabled` / `lag_factor`.

### `#20` [CRITICAL] Chuỗi `SendDatagram` / `fake_ping` có 4 lỗi mạng nghiêm trọng
- **Vị trí**: `obsidian/hooks/hooks.h:593-612, 671-684`, `obsidian/features/misc.h:12-49`
- **Nguyên nhân**:
  1. Không xóa `misc::fake_ping::states` khi đổi map / reconnect → ghi `in_seq`/`in_rel` cũ lên `CNetChan` mới → rớt gói / văng server.
  2. Vẫn sửa `m_nInSequenceNr` khi `datagram != nullptr` (phá luồng signon/fragment reliable).
  3. Gọi `fake_ping::start()` trong `send_datagram_hook` (outgoing) thay vì theo dõi lúc `m_nInSequenceNr` thực sự tăng → đẩy trùng nhiều bản ghi cùng sequence.
  4. Không phát hiện `m_NetChannel` đổi địa chỉ giữa chừng nếu `map_changed` chưa kịp bật.
- **Hướng fix**: So sánh địa chỉ `netchannel_ptr` hiện tại với cũ, clear `states` khi đổi map/channel, bỏ qua khi `datagram != nullptr`, và chỉ push khi `m_nInSequenceNr > last_in_seq`.

### `#21` [HIGH] `global::realtime` đóng băng khi đứng yên / bật `m_rawinput 1` & kẹt phím alt-tab
- **Vị trí**: `obsidian/hooks/hooks.h:32, 55-87`
- **Nguyên nhân**: `global::realtime` chỉ cập nhật trong `wndproc_hook`; không xử lý `WM_KILLFOCUS`.
- **Triệu chứng**: Không lắc chuột hoặc dùng Raw Input → đứng hình toàn bộ **Trail, Bullet Tracers, Damage Indicators, Kill Effects, Screen Hit Pulse, Hitmarker, 3D Halo/Wings/Magic Circle, và timer `0.2s` của Legit RCS**. Alt-tab khi đang giữ phím làm kẹt `global::key[] = true`.
- **Hướng fix**: Cập nhật `global::realtime` mỗi frame trong `endscene_hook` / `create_move_hook` và clear `global::key[]` khi nhận `WM_KILLFOCUS`.

### `#22` [HIGH] Chữ ký `global::lock_cursor` dễ trượt → khóa im toàn bộ Legit & Misc
- **Vị trí**: `obsidian/sdk/game_core.h:162-171`, `obsidian/features/legit.h:10`, `obsidian/features/misc.h:414`
- **Nguyên nhân**: Nếu pattern `lock_cursor_pat` không khớp trên bản `vguimatsurface.dll` khác, `global::lock_cursor == nullptr`.
- **Triệu chứng**: Legitbot, Backtrack, Triggerbot im hoàn toàn mà không có cảnh báo.
- **Hướng fix**: Fallback sang `!Menu::show_menu` khi `global::lock_cursor == nullptr`.

### `#23` [HIGH] Xung đột `tick_count` & thiếu hook overload `IEngineSound::EmitSound` index `5`
- **Vị trí**: `obsidian/hooks/hooks.h:817-833, 1114-1160, 1274`, `obsidian/features/misc.h:426-429`
- **Nguyên nhân**:
  - `backtrack::end()` set `cmd->tick_count` (`L817`), sau đó `misc::run()` có thể `+= 200` (`L826`), rồi `magic_bullet()` lại ghi đè (`L832`).
  - `IEngineSoundClient003` có 2 overload `EmitSound`: index `4` (`float flAttenuation`) và index `5` (`soundlevel_t iSoundlevel`). Code chỉ hook index `4`.
- **Triệu chứng**: Lệch `tick_count` khi dùng chung tính năng; Sound ESP / Footstep Rings bỏ sót nhiều tiếng bước chân / tiếng súng.
- **Hướng fix**: Tách thứ tự ưu tiên ghi `tick_count` (shot > airstuck), và hook thêm `EmitSound` overload index `5`.

---

## Nhóm 3 — Combat (Silent Aim / Ragebot / Legitbot / Backtrack / Trigger / Knife)

### `#24` [CRITICAL] Silent Aim + Auto Fire lúc bắn lúc không (check `can_shoot` & kẹt `AutoScope`)
- **Vị trí**: `obsidian/features/ragebot.h:55-63, 215-219`
- **Nguyên nhân**:
  - `can_shoot()` chỉ check `next_primary_attack <= curtime`, thiếu check `local->m_flNextAttack <= curtime` và `!weapon->m_bInReload` → snap và bấm `IN_ATTACK` vào tick server từ chối.
  - `autoscope` thấy `!is_scoped()` liền spam `IN_ATTACK2` mỗi tick; do ping mạng nên 2–5 tick sau `m_bIsScoped` vẫn `false` → zoom 2x / unscope qua lại liên tục, không chịu bắn.
- **Hướng fix**: Quét thêm Netvar `m_flNextAttack`, `m_bInReload` vào `can_shoot()`; thêm cooldown (`next_scope_time`) cho `autoscope` (chờ ~0.25s–0.3s sau mỗi lần gửi `IN_ATTACK2`).

### `#25` [CRITICAL] `SetupBones` fail, bone ID cứng `14` & lỗi `is_visible()`
- **Vị trí**: `obsidian/features/ragebot.h:248-290`, `obsidian/core/utilities.h:6-27`
- **Nguyên nhân**:
  - `SetupBones` hay trả `false` khi địch bị khuất / ngoài frustum → bỏ qua địch dù bật Autowall.
  - `hitbox_head = 14` là bone index cứng (không đọc `mstudiobbox_t`) → model T/CT/custom có bảng xương khác nhau → điểm aim lệch khỏi đầu/ngực.
  - `is_visible()` dùng `trace.fraction >= 0.98f` → nhận nhầm điểm multipoint lơ lửng sát đầu là "thấy" (bắn trượt ra không khí); đồng thời chặn kính mỏng / hàng rào / đồng đội che góc hẹp khi tắt Autowall.
- **Hướng fix**: Đọc hitbox từ `studiohdr_t` / `mstudiohitboxset_t` (`mstudiobbox_t`) để lấy đúng tâm & multipoint theo từng model; bỏ điều kiện `fraction >= 0.98f` bừa bãi cho multipoint hoặc kiểm tra `tr.m_pEnt == entity || tr.fraction == 1.0f`.

### `#26` [HIGH] No-Spread sai công thức CS:S v92, thiếu `update_acc_penalty()` & Engine Prediction
- **Vị trí**: `obsidian/features/ragebot.h:164-186`
- **Nguyên nhân**:
  - Đang dùng công thức CS:S v34 (`RandomFloat(-0.5f, 0.5f) + RandomFloat(-0.5f, 0.5f)` nhân `spread + cone`). CS:S OrangeBox / v92 đã đổi sang phân bố cực (polar circle, 4 lần `RandomFloat(0, 1)` / `RandomFloat(0, 2*PI)` tách riêng `GetInaccuracy` và `GetWeaponSpread`).
  - Không gọi `pWeapon->update_acc_penalty()` trước khi đọc `spread`/`cone`.
  - Thiếu Engine Prediction (`SetupMove` / `ProcessMovement` / `FinishMove`) → `eye_pos`, `punch`, `flags`, `inacc`, `curtime` trễ 1 tick.
  - Bù spread xấp xỉ bậc 1, bỏ qua roll khi pitch lớn.
- **Hướng fix**: Gọi `update_acc_penalty()`, triển khai đúng công thức polar spread CS:S v92 và dựng Engine Prediction cơ bản.

### `#27` [HIGH] Tự bật No-Recoil / No-Spread khi Rage TẮT & trừ recoil 2 lần
- **Vị trí**: `obsidian/hooks/hooks.h:839-842`, `obsidian/core/settings.h:149-150`
- **Nguyên nhân**: `sets->rage.no_recoil` và `no_spread` mặc định `true`, còn điều kiện ở `hooks.h:839` **không check `sets->rage.enabled`**.
- **Triệu chứng**: Tắt tab Rage vẫn bị kéo `viewangles`; khi bật Legit Aimbot thì bị trừ recoil ở `legit::aimbot::end()` (`L817`) rồi lại bị `standalone_rcs()` (`L841`) trừ thêm `punch * 2.0f` nữa → đạn cắm xuống đất.
- **Hướng fix**: Chỉ chạy `rage::standalone_rcs()` khi `(sets->rage.enabled && (sets->rage.no_recoil || sets->rage.no_spread)) || sets->misc.norecoil || sets->legit.aim.standalone_rcs` và tránh cộng dồn khi Legit đã trừ RCS.

### `#28` [HIGH] `autowall.h` nhân `fRangeModifier` 2 lần & `ClipTraceToPlayers` vô tác dụng
- **Vị trí**: `obsidian/features/autowall.h:128-222`
- **Nguyên nhân**:
  - `powf(wiWeaponInfo.fRangeModifier, ...)` bị nhân ở cả vòng xuyên tường (`L166`) lẫn lúc thoát vòng (`L156`) → hụt damage nghiêm trọng.
  - `ClipTraceToPlayers` truyền `ctracefilternoplayer` (vốn bỏ qua toàn bộ player).
  - Dùng `entity->is_player()` bị sai vtable (xem `#05`).
- **Hướng fix**: Chỉ nhân `fRangeModifier` trên phần khoảng cách tăng thêm (`deltaDist`), dùng filter hợp lệ cho `ClipTraceToPlayers`, và sửa `is_player()`.

### `#29` [HIGH] Ragebot bỏ qua Hitbox filter, `hitchance`, `silent` & không có Double Tap
- **Vị trí**: `obsidian/features/ragebot.h:199, 258-290, 344-361`, `obsidian/ui/menu.cpp:1221-1227`
- **Nguyên nhân**:
  - Không kiểm tra `rage.hitbox[0]` (Head) → tắt Head vẫn bắn Head.
  - `hitbox[3]` (Arms) và `hitbox[4]` (Legs) không có code thêm ứng viên.
  - `Chest` (`[1]`) và `Stomach` (`[2]`) gom chung bằng `||`.
  - `magic_bullet` bỏ qua `sets->rage.hitchance` và `sets->rage.silent` (luôn silent).
  - Label UI `"Magic Bullet / Double Tap"` chỉ nối vào `sets->rage.magic_bullet`, không có tickbase shift Double Tap thật.
- **Hướng fix**: Tách riêng từng filter hitbox, thêm tính `hitchance` bằng seed sampling, tôn trọng `rage.silent` (`set_viewangles` khi tắt silent), và sửa label UI đúng tính năng.

### `#30` [MEDIUM] Anti-Aim thiếu guard trạng thái & nút UI nối sai biến
- **Vị trí**: `obsidian/features/ragebot.h:379-425`, `obsidian/ui/menu.cpp:1241`
- **Nguyên nhân**:
  - Không check `MOVETYPE_LADDER`, `MOVETYPE_NOCLIP`, `IN_USE`, hoặc đang cầm lựu đạn → hỏng leo thang, gỡ bomb, ném nade.
  - Nút `"Enable Anti-Aim / Spinbot"` nối vào `&sets->rage.spinbot` thay vì `&sets->rage.anti_aim`.
- **Hướng fix**: Thêm guard movetype/`IN_USE`/grenade và gắn master switch đúng vào `sets->rage.anti_aim`.

### `#31` [HIGH] Backtrack lưu sai `tick`, bỏ qua ping mạng & clear thiếu tick
- **Vị trí**: `obsidian/features/backtrack.h:29-55, 245`, `obsidian/hooks/hooks.h:240-242`
- **Nguyên nhân**:
  - Lưu `this->tick = global::cmd->tick_count` thay vì `TIME_TO_TICKS(entity->get_simulation_time() + lerp)`.
  - Dòng `37`: `if (origin.IsZero() || angles.IsZero())` loại nhầm record khi địch nhìn hướng `(0, 0, 0)`.
  - Dòng `51`: gọi `SetupBones` lần 2 thừa trong constructor `crecord`.
  - Dòng `245`: chỉ check `fabs(sim_time - record->sim_time) < 0.2f` mà không trừ `INetChannelInfo::GetLatency`.
  - `hooks.h:240-242`: đổi map chỉ clear 10/14 tick.
- **Hướng fix**: Lưu tick theo `sim_time + lerp`, bỏ check `angles.IsZero()`, truyền sẵn `hitbox_matrix`, tính `delta_time` có latency, và gọi `legit::backtrack::clear_all()`.

### `#32` [HIGH] Vòng lặp player lệch index & `autopistol` chết khi tắt Legit
- **Vị trí**: `obsidian/hooks/hooks.h:749-755`, `obsidian/features/misc.h:98`
- **Nguyên nhân**:
  - `for (int id = 0; id < _engine->get_max_clients(); id++)` duyệt từ `0` (worldspawn) tới `max_clients - 1`, bỏ sót player cuối (`id == max_clients`).
  - `server::local.type` chỉ được cập nhật bên trong `if` của Legit/ESP (`L749-751`) → tắt Legit thì `type` kẹt `0` (`weap_misc`) nên `autopistol()` không bao giờ hoạt động.
- **Hướng fix**: Sửa vòng lặp thành `1 <= id <= max_clients` và cập nhật `server::local.type` vô điều kiện mỗi tick trong `CreateMove`.

### `#33` [HIGH] Loạt lỗi trong Legit Aimbot (`kill_delay`, `disable_flashed`, `smooth`, `sensitivity`)
- **Vị trí**: `obsidian/features/legit_aimbot.h:12, 202, 217-220, 230, 416`, `obsidian/hooks/events.h:67`, `obsidian/ui/menu.cpp:1297-1299`
- **Nguyên nhân**:
  - `kill_delay` gán bằng `global::curtime + ...` nhưng `should_aim()` lại so với `global::realtime`.
  - `disable_flashed` kiểm tra `m_flFlashDuration > 0.0f` — trong CS:S field này không tự đếm về `0` → dính 1 quả flash là khóa chết Legit Aimbot tới hết round.
  - Slider `Smooth Amount` (`0..100`) và `FOV Humanize` (`0..5`) chỉ sửa `[0]`; `[1]` (trục Y) kẹt mặc định. Công thức `1.f - smooth * 0.0199f` chạm `0.0f` khi kéo > `50.25` → aim đứng im.
  - `sensitivity` hardcode `3.4f` thay vì đọc cvar `sensitivity` thật.
  - Không có ưu tiên khi bật song song Legit + Rage.
- **Hướng fix**: Đồng nhất `curtime`, theo dõi mốc thời gian hết flash (`flash_end_time`), đồng bộ slider `smooth`/`humanize` (sửa công thức mượt), đọc cvar `sensitivity`, và cho Rage ưu tiên nếu cả 2 bật.

### `#34` [MEDIUM] Loạt lỗi trong Triggerbot
- **Vị trí**: `obsidian/features/trigger.h:20-43, 80-105`, `obsidian/hooks/hooks.h:749`
- **Nguyên nhân**:
  - Điều kiện gọi `legit::start()/end()` ở `hooks.h:749` thiếu `sets->legit.trigger._enabled`.
  - Kiểm tra `trace.hitbox` theo ID cứng thay vì `trace.hitgroup` (`1..7`) → sai trên model khác / custom model.
  - Không kiểm tra `clip1 > 0` hay lựu đạn / C4.
  - `timer` không reset lại sau khi bắn xong.
- **Hướng fix**: Thêm `sets->legit.trigger._enabled` vào `hooks.h:749`, chuyển sang `trace.hitgroup`, check vũ khí/đạn, và reset `timer` sau mỗi phát.

### `#35` [MEDIUM] Knifebot chém hụt sớm & thiếu backstab
- **Vị trí**: `obsidian/features/knifebot.h:58-95`
- **Nguyên nhân**:
  - Tầm dao thật trong CS:S là **48u (slash) / 32u (stab)**, code đang dùng `75.0f` / `65.0f` → vung dao vào không khí sớm, dính cooldown lúc áp sát.
  - Không tính góc sau lưng (backstab 1 hit 195 dmg).
  - Hardcode `body = origin + 35` lệch khi địch đang ngồi.
- **Hướng fix**: Dùng tầm đúng (`48u`/`32u` theo ray hull trace), tính dot-product hướng nhìn để ưu tiên `IN_ATTACK2` khi sau lưng, và dùng tâm hitbox ngực/bụng thật.

### `#56` [HIGH] Spinbot không hiển thị trên Thirdperson local, lỗi `Spin Speed` & bổ sung 2 mode xoay
- **Vị trí**: `obsidian/hooks/hooks.h:921-946`, `obsidian/models/model_manager.h:374, 406-434`, `obsidian/features/ragebot.h:398-425`, `obsidian/ui/menu.cpp:1254, 3527`
- **Nguyên nhân (Thirdperson không thấy quay dù bạn bè thấy)**:
  - `frame_stage_notify_hook` (`hooks.h:921-946`) ghi `global::last_sent_angles` vào `m_angEyeAngles[0]` (`offsets::angles`) và `m_angRotation` (`offsets::rotation`) sau `o_frame_stage_notify`. Trong CS:S, local player Thirdperson (`CCSPlayerAnimState` / `GetRenderAngles`) đọc góc từ `CPlayerState::v_angle` (`DT_BasePlayer` → `deadflag + 0x4`) và engine ghi đè lại `m_angRotation` trước khi render.
  - Nhánh fallback xoay 128 bone ở `models::run` (`model_manager.h:406-434`) yêu cầu `p_custom_bone_to_world != nullptr`, nhưng `DrawModelExecute` của CS:S khi vẽ player bình thường truyền `nullptr` (dùng bone cache nội bộ), nên nhánh này gần như không bao giờ chạy (và bị return sớm nếu `sets->visuals.enabled == false` ở dòng `374`).
  - Dòng `hooks.h:926` phụ thuộc `sets->visuals.thirdperson`, không chạy nếu bật thirdperson qua console.
- **Nguyên nhân (`Spin Speed` không tăng tốc)**:
  - `ragebot.h:407-411` cộng thẳng `spin_angle += speed;` mỗi tick `CreateMove` (66Hz) thay vì nhân `interval_per_tick`, trong khi `menu.cpp:1254` ghi nhầm đơn vị `"%.0f deg/s"` (`1..100`) còn NL v4 (`menu.cpp:3527`) ghi `"%.0f deg/t"` (`5..60`). Mức mặc định `25` đã là `1650°/giây`.
  - Kéo cao hơn (`30–100°/tick`) gặp trần tốc độ quay thân/chân (`m_flCurrentFeetYaw`) của `CCSPlayerAnimState` trên máy bạn bè, đồng thời dính stroboscopic aliasing với tickrate 66Hz / `cl_updaterate` (ví dụ `60°`/`90°` chỉ lặp 6 hoặc 4 hướng cố định).
  - Nhánh `if (sets->rage.yaw_aa == 1)` (`Backwards`) chạy trước `else if (sets->rage.yaw_aa == 2 || sets->rage.spinbot)` → chọn `Backwards` sẽ đè tắt `Spinbot`.
- **Hướng fix & Yêu cầu mở rộng 2 mode xoay**:
  - Sửa Thirdperson local visual: ghi `global::last_sent_angles` vào `CPlayerState::v_angle` (`deadflag + 0x4`) ở `FRAME_RENDER_START` trước khi cập nhật animation/render và bỏ đoạn xoay in-place `p_custom_bone_to_world` (liên quan `#11`, `#39`).
  - Tách Anti-Aim Spin thành 2 mode rõ ràng:
    1. **Robotic / Stepped Spin (xoay khựng từng đoạn như robot)**: giữ góc cố định khoảng 8–12 tick (~120–180ms, dài hơn `cl_interp` để bạn bè thấy rõ nhịp khựng thay vì bị nội suy mượt) rồi nhảy dứt khoát từng nấc góc cố định (`45°`/`90°`) hết vòng 360°.
    2. **Max-Speed Spin (quay max speed liên tục)**: cộng góc mỗi tick với bước góc lớn không là ước của 360° (tránh `60°`/`90°`/`120°`/`180°` để tránh aliasing đứng hình) nhằm đạt tốc độ quay mượt tối đa theo trần animation của CS:S.
  - Sửa ưu tiên `yaw_aa` vs `spinbot` và thống nhất đơn vị slider giữa các layout menu.

---

## Nhóm 4 — Movement & Misc

### `#36` [HIGH] `get_movetype()` đọc 4 byte thay vì 1 byte & AutoJump kẹt dưới nước
- **Vị trí**: `obsidian/sdk/game_classes.h:110-113`, `obsidian/core/offsets.h:36`, `obsidian/features/misc.h:135-178`
- **Nguyên nhân**: `m_MoveType` trong Source Engine là `uint8_t` (1 byte), đọc `*(int*)` dính thêm 3 byte kế bên (và hardcode offset `0x178`) → guard `movetype == 9` (ladder) / `8` (noclip) luôn sai. `autojump()` không check `FL_INWATER`.
- **Triệu chứng**: AutoJump / AutoStrafer phá leo thang & noclip; không bơi nổi lên mặt nước khi giữ Space.
- **Hướng fix**: Đổi `get_movetype()` sang `*(uint8_t*)((dword)this + offsets::move_type)` (có thể đọc Netvar `m_nRenderMode + 1` / pattern), thêm guard `FL_INWATER` và `FL_WATERJUMP`.

### `#37` [MEDIUM] AutoStrafer giật tick đầu khi nhảy & `fix_movement` lệch góc chéo
- **Vị trí**: `obsidian/features/misc.h:145-156`, `obsidian/features/ragebot.h:109-110`
- **Nguyên nhân**:
  - `misc::autostrafer()` chỉ cập nhật `static float old_yaw` khi đang trên không → tick đầu tiên ngay lúc rời đất tính `yaw_delta` với `old_yaw` của lần nhảy trước.
  - `rage::fix_movement()` clamp từng trục `forwardmove`/`sidemove` riêng lẻ ở `±450` thay vì scale đều vector → lệch hướng khi đi chéo 45° kèm góc quay lớn.
- **Hướng fix**: Cập nhật `old_yaw` cả khi `FL_ONGROUND`; scale đồng đều `(forwardmove, sidemove)` nếu max component > `450`.

### `#38` [MEDIUM] SlowWalk / FakeDuck thiếu phím giữ & `misc.antismac` lệch `cvar(antismac)`
- **Vị trí**: `obsidian/features/misc.h:335-388`, `obsidian/ui/menu.cpp:1665`, `obsidian/features/backtrack.h:221`, `obsidian/features/legit_aimbot.h:354`, `obsidian/features/trigger.h:98`
- **Nguyên nhân**:
  - SlowWalk và FakeDuck không có bind phím giữ → bật lên là ép đi chậm / nhấp nhô 100% thời gian.
  - Menu toggle `sets->misc.antismac`, nhưng các feature lại kiểm tra `cvar(antismac).value` (luôn là `0`).
- **Hướng fix**: Thêm bind hold key cho SlowWalk/FakeDuck (mặc định e.g. `VK_SHIFT` / `VK_LCONTROL` tùy chọn), và đồng nhất dùng `sets->misc.antismac`.

---

## Nhóm 5 — Visuals, Thirdperson, ESP, Chams, Models, DX9 & Fonts

### `#39` [CRITICAL] Thirdperson không hoạt động khi chơi Coop / Server bạn bè (`sv_cheats 0`)
- **Vị trí**: `obsidian/hooks/hooks.h:976-1081`, `obsidian/sdk/interfaces.h:451-465`
- **Nguyên nhân**:
  1. Engine CS:S (`CAM_ToThirdPerson` / `CAM_Think`) kiểm tra **giá trị `sv_cheats->m_nValue == 1`**, không chỉ cờ `FCVAR_CHEAT`. Trên server bạn bè `sv_cheats` vẫn là `0` → lệnh `"thirdperson"` bị từ chối.
  2. Code đã khai báo `cinput::m_fCameraInThirdPerson()` (`+0xAD`) và `m_vecCameraOffset()` (`+0xB0`) nhưng **chưa bao giờ gọi** → `ShouldDrawLocalPlayer` trả `false` (tàng hình thân mình).
  3. `static bool prev_tp_state = false;` không reset khi chết / respawn / đổi map.
- **Hướng fix**: Capture offset `m_fCameraInThirdPerson` từ `CInput::CAM_IsThirdPerson` (vtable idx `31`), set trực tiếp `m_fCameraInThirdPerson` & `m_vecCameraOffset` trong `OverrideView` (spoof local `sv_cheats` chỉ ở client hoặc dùng camera offset trực tiếp), và reset khi respawn/đổi map.

### `#40` [HIGH] Surface ESP mất chữ khi inject giữa trận & font `.ttf` chưa đăng ký GDI
- **Vị trí**: `obsidian/app/dllmain.cpp:128-149`, `obsidian/hooks/hooks.h:123-127, 235-251`
- **Nguyên nhân**:
  - `surf::font::setup(surf::font::esp, ...)` chỉ chạy khi `!_engine->in_game()` (hoặc `reset_hook`) → inject giữa trận làm `fonts[esp] == 0`, mất toàn bộ chữ ESP.
  - `AutoInstallCustomModels()` chỉ copy `GothamPro*.ttf` vào `cstrike\fonts\`, không gọi `AddFontResourceExA(..., FR_PRIVATE, 0)` → `D3DXCreateFontA` và `ISurface` không thấy font, fallback về font mặc định.
- **Hướng fix**: Đăng ký font bằng `AddFontResourceExA` lúc inject và khởi tạo `surf::font::esp` ngay lần đầu `_surface != nullptr` bất kể đã vào trận hay chưa.

### `#41` [HIGH] Lỗi Render DX9 (`sRGB`, double-`EndScene`, `key_click`, `global::screen`)
- **Vị trí**: `obsidian/hooks/hooks.h:112-381`
- **Nguyên nhân**:
  - Không lưu/khôi phục `D3DRS_SRGBWRITEENABLE` và `D3DRS_COLORWRITEENABLE` → menu ImGui bạc màu / cháy sáng trên map HDR.
  - Không lọc double-`EndScene` (CS:S gọi `EndScene` nhiều lần/frame cho reflection / render target / Steam Overlay).
  - `global::key_click` / `key_do` cập nhật theo FPS `EndScene` (200–400Hz) nhưng `CreateMove` đọc theo tickrate (66Hz) → rớt phím bấm một lần.
  - `global::screen` lấy qua `device->GetViewport()` dễ dính kích thước render target phụ (256×256) hoặc không cập nhật khi resize.
- **Hướng fix**: Lưu/tắt/restore `D3DRS_SRGBWRITEENABLE` & `COLORWRITEENABLE`; bỏ qua `EndScene` phụ (so sánh render target / return address); lấy `global::screen` từ `_engine->get_screen_size(w, h)`.

### `#42` [HIGH] Dropped ESP & Sky Beams vẽ đè vũ khí đang cầm + cắt cứng `max_ents = 512`
- **Vị trí**: `obsidian/features/esp.h:905, 1253-1404`
- **Nguyên nhân**:
  - Không kiểm tra `m_hOwnerEntity == INVALID_EHANDLE_INDEX (-1)` → vẽ box & cột sáng `item_light_beams` lên cả súng/lựu/C4 trong tay mọi người chơi.
  - `max_ents` giới hạn cứng ở `512` → map đông prop (entity index `> 512`) bị mất Bomb ESP, Bomb Timer, súng rơi, defuser.
- **Hướng fix**: Quét Netvar `m_hOwnerEntity` và skip nếu entity đang có chủ; bỏ giới hạn cứng `512` (dùng `highest_ent + 1`, clamp hợp lý e.g. `2048` + check validity).

### `#43` [MEDIUM] ESP flag `"BLIND"` luôn bật & `cbox` lộn ngược khi gần camera
- **Vị trí**: `obsidian/features/esp.h:50-72, 1199-1208`
- **Nguyên nhân**:
  - Check `flash_alpha > 50.0f` trong khi `m_flFlashMaxAlpha` mặc định của CS:S luôn là `255.0f`, `m_flFlashDuration` không đếm về `0`, và không check offset `!= 0`.
  - `cbox::construct_points()` không kiểm tra `height <= 0` hoặc tọa độ vượt biên cực lớn khi `w` tiến sát `0.001f`.
- **Hướng fix**: Kiểm tra offset `!= 0` và đọc đúng trạng thái flash (e.g. `m_flFlashDuration` mới tăng / `flash_alpha`), clamp `cbox` và skip nếu `height <= 0` hoặc vượt xa màn hình.

### `#44` [MEDIUM] Laser Sight biến mất ở Firstperson & OOF Arrow bỏ sót rìa trái/phải
- **Vị trí**: `obsidian/features/esp.h:724, 1121-1129`
- **Nguyên nhân**:
  - `w2s(eye + cvector(0, 0, -4.0f), s_start)` nằm ngay tại near-plane camera (`w <= 0.001f`) nên `w2s` trả `false` ở Firstperson.
  - `draw_oof_arrow()` chỉ gọi khi `!box.construct_points()` (địch ở hẳn sau lưng camera), không vẽ khi địch ở trước mặt phẳng camera nhưng ngoài màn hình (`screen.x < 0` hoặc `> screen.right`).
- **Hướng fix**: Trong Firstperson đặt `s_start` tại vị trí màn hình lệch góc dưới-phải hoặc tính từ `eye + fwd * 12`; gọi `draw_oof_arrow()` khi điểm nằm ngoài `[0, screen.right] x [0, screen.bottom]`.

### `#45` [MEDIUM] Phụ kiện 3D không xoay theo yaw, Cánh cắm xuống đất & Trail cắt ngang map
- **Vị trí**: `obsidian/features/esp.h:179-246, 298-477, 1068-1075`
- **Nguyên nhân**:
  - Sừng quỷ, Tai mèo, Quai Nón Lá cộng offset theo trục thế giới X/Y thay vì xoay theo `yaw` của player.
  - `draw_3d_energy_wings()` truyền cả `pitch` (`angles.x`) vào `AngleVectors` → nhìn xuống hoặc bật Pitch Down AA làm cánh đâm thẳng xuống sàn.
  - `local_trail` không clear khi `round_start` / đổi map và không ngắt đoạn khi khoảng cách 2 node > `150` unit.
- **Hướng fix**: Xoay phụ kiện đầu theo `yaw`; chỉ dùng `qangle(0, angles.y, 0)` cho cánh; clear `local_trail` khi respawn/round start và bỏ qua nối nếu dist > `150`.

### `#46` [HIGH] Loạt lỗi trong Chams (`color_modulation`, `$flat`, local skin, `hand_chams`, XQZ)
- **Vị trí**: `obsidian/models/model_manager.h:17-30, 199-241, 393-444`
- **Nguyên nhân**:
  - `models::end()` quên reset `_render_view->set_color_modulation({1, 1, 1})` → lem màu sang súng/prop vẽ sau.
  - `chams::create()` ghi cứng `"$flat" "1"`, `"$selfillum" "1"` và init KeyValues bằng `"UnlitGeneric"` cho cả `VertexLitGeneric` → mất khối sáng tối Shaded.
  - `is_local` đi qua vòng player chams → tô đè lên texture model anime Akame / Cissia của bản thân ở Thirdperson.
  - `hand_chams` khớp chuỗi `"models/weapons/v_"` → tô luôn cả súng viewmodel (chung file `v_*.mdl`), và không hỗ trợ `hand_chams == 3` (Wireframe).
  - `chams_style[0]` (XQZ xuyên tường) mặc định `false` và không có checkbox ở bất kỳ layout nào trong `menu.cpp`.
- **Hướng fix**: Reset color modulation về `{1, 1, 1}` trong `end()`, tách KeyValues/flags đúng cho `VertexLitGeneric` vs `UnlitGeneric`, thêm option bỏ qua local chams, gắn `MATERIAL_VAR_WIREFRAME` khi `hand_chams == 3`, và thêm checkbox XQZ trên UI.

### `#47` [HIGH] Custom 3D Model Changer thiếu precache, không restore & sai path `cstrike\custom`
- **Vị trí**: `obsidian/hooks/hooks.h:881-914`, `obsidian/models/model_assets.h:68-70, 105`
- **Nguyên nhân**:
  - Đã capture `_string_table_container` và `GetModelForName` nhưng chưa dùng để add model vào `modelprecache` → server chưa precache thì `get_model_index()` luôn trả `-1`.
  - Chỉ gán `m_nModelIndex` mà không gọi virtual `SetModelByIndex`.
  - Tắt checkbox không restore lại model gốc.
  - Khi tắt `custom_model_local_only`, `FRAME_RENDER_START` bỏ qua luôn local player nếu không bật `friends`.
  - `model_assets.h:68-70, 105`: quét `cstrike\custom` sinh đường dẫn `<ten_pack>/models/player/xxx.mdl` thay vì `models/player/xxx.mdl`.
- **Hướng fix**: Precache model qua `modelprecache` string table, gọi `SetModelByIndex`, lưu & restore model index gốc khi tắt, luôn áp dụng cho local nếu bật, và cắt prefix tên pack khi quét `cstrike\custom`.

### `#48` [MEDIUM] Toàn bộ Weapon Skins thiếu file texture `.vtf`/`.vmt`
- **Vị trí**: `obsidian/models/model_manager.h:265-280`
- **Nguyên nhân**: Các đường dẫn `vgui/ak47/v_adidas`, `bloodsport`, `neon_rider`, `vgui/deagle/v_kitty`, `vgui/knife/survival_bowie`, `v_karam`, `vgui/other/C4`, ... **không tồn tại trong `scripts/`**.
- **Triệu chứng**: Bật skin hiện ô caro tím-đen (missing texture).
- **Hướng fix**: Bổ sung bộ file `.vtf`/`.vmt` tương ứng hoặc kiểm tra `is_error_material()` để fallback không override khi thiếu texture.

### `#49` [MEDIUM] No Smoke thiếu `"Particle textures"`, Nightmode & `viewmodel_fov`
- **Vị trí**: `obsidian/features/misc.h:217-315, 403`, `obsidian/hooks/hooks.h:1088`
- **Nguyên nhân**:
  - No Smoke chỉ tìm trong `"ClientEffect textures"` và `"Other textures"`, thiếu `"Particle textures"` (`TEXTURE_GROUP_PARTICLE` / `nullptr`).
  - `nightmode()` nằm sau check `global::local->valid()` trong `misc::run()` → bật/tắt khi chết/spectate không ăn.
  - `asus_walls` có slider trên UI nhưng không có code modulate alpha tường.
  - `viewmodel_fov` ép `90.0f` kể cả khi đã tắt `sets->visuals.enabled`.
- **Hướng fix**: Tìm material khói với group `"Particle textures"`/`nullptr`, chuyển `nightmode()` + `asus_walls` ra ngoài check `local->valid()`, và gate `viewmodel_fov` theo `sets->visuals.enabled`.

### `#50` [HIGH] Lỗi Hitmarker, Bomb Timer, Bullet Tracers & rò rỉ RAM ở event queues
- **Vị trí**: `obsidian/hooks/events.h:74-77, 133-169`, `obsidian/features/esp.h:935`, `obsidian/hooks/hooks.h:1123-1215`
- **Nguyên nhân**:
  - `events.h:74`: `if (!sets->misc.killshot) killstreak = 0;` reset nhầm biến `killstreak` của Hitmarker mỗi frame (`killshot` dùng `killstreak2`).
  - Bomb Timer: join giữa round khi bomb đã đặt thì `planted` vẫn `false` → không hiện ESP/timer; sau khi nổ, `x` âm truyền `D3DRECT` ngược vào `device->Clear()`.
  - Bullet Tracers (`hooks.h:1178`) lấy `get_eye_pos()` lúc nhận event `bullet_impact` (trễ 1 RTT ping) → tia xuất phát lệch khi đang chạy.
  - Khi `sets->visuals.enabled == false`, `emit_sound_hook` (vì `esp_show[4]` mặc định `true`) và `fire_event_clientside_hook` vẫn `push_back` liên tục vào `server::sounds`, `bullet_tracers`, `damage_popups`, `kill_effects` nhưng `esp::draw()` không chạy để pop/clear → leak RAM vô hạn và thiếu mutex bảo vệ thread.
- **Hướng fix**: Bỏ dòng xóa nhầm `killstreak`; detect `CPlantedC4` trực tiếp không chỉ dựa vào `planted` và clamp `x >= 0`; lưu `last_shot_eye_pos` khi bắn; guard `push_back` theo `visuals.enabled`, giới hạn max size và bảo vệ bằng `std::mutex`.

---

## Nhóm 6 — UI (`menu.cpp`), Config, Injector, Preview Apps & Scripts

### `#51` [MEDIUM] Gắn nhầm index ESP, Live Preview & thiếu màu / layout trong `menu.cpp`
- **Vị trí**: `obsidian/ui/menu.cpp:722, 759, 804, 1574, 1679-1688`
- **Nguyên nhân**:
  - `menu.cpp:1574`: `"C4 Bomb ESP"` nối vào `esp_filter[3]` (lựu đạn đang bay `CBaseCSGrenadeProjectile`) thay vì `esp_filter[4]` (C4).
  - `RenderEspLivePreview`: Box (`L722`) đọc `esp_show[0]` (Name), Health/Armor Bar (`L759, 804`) đọc `esp_show[1]` (Box) thay vì `esp_bar[0]`/`esp_bar[1]`.
  - `esp_ct` không có color picker ở bất kỳ layout nào; `esp_t` chỉ có ở NL v4.
  - Combo `UI Architecture` (`L1679`) chỉ liệt kê 6 layout (`0..5`), thiếu `LAYOUT_NEVERLOSE_V4` (`6`).
- **Hướng fix**: Đổi index đúng cho C4 & Preview, thêm color picker T/CT cho ESP & Chams, thêm mục `7. Neverlose CS2 v4` vào `layout_names`.

### `#52` [MEDIUM] Lỗi Presets & Controls chết ở Neverlose 2.0 / NL v4 / Aternos / Synthetic / Fatality
- **Vị trí**: `obsidian/ui/menu.cpp:2119-2241, 2395-2405, 2553-2569, 2720-2758, 3270-3277, 3708-3727`
- **Nguyên nhân**:
  - **Neverlose 2.0** (`L2158-2241`): 3 preset HvH quên set `sets->rage.enabled = true`; preset Legit quên tắt `rage.enabled`/`pitch_aa`/`yaw_aa`; các subtab `ESP/Chams/World` và `Exploits/Movement` cùng trỏ 1 `target_tab`.
  - **Neverlose CS2 v4**: `Hand Chams` (`L3711`) chỉ có 3 mục (`0..2`) nhưng layout khác cho chọn `3` (Wireframe) → OOB index; thiếu Combo chọn `model_selection`; skin IDs cho kéo `0..10` dù chỉ có `1..3` / `1` / `1..2`; `NLSliderIntRow` (`L3275`) bỏ qua `fmt` (mất đơn vị `"ms"`, `"t"`).
  - **Aternos** (`L2395-2405`): 9 nút `Nickname/Weapon/Zoom/Bomb/HP/Money/Hit/Box/C4` chỉ toggle biến `static bool` cục bộ hoặc không có handler.
  - **Synthetic** (`L2553-2569`): popup `Keybind Config` chỉ sửa biến `static` cục bộ.
  - **Fatality** (`L2720-2758`): 8 subtab vũ khí chỉ đổi `fat_weapon_subtab` nhưng tab nội dung không đọc.
- **Hướng fix**: Sửa preset/subtab Neverlose 2.0, đồng bộ NL v4 combo/slider/format/model picker, và nối hoặc ẩn các nút giả ở layout phụ.

### `#53` [MEDIUM] Lỗi gán phím Menu (`ImGuiKey` → `VK`), Panic Mode & ~20+ control chết
- **Vị trí**: `obsidian/ui/menu.cpp:1757`, `obsidian/hooks/hooks.h:96, 225-233, 367, 1101`
- **Nguyên nhân**:
  - `menu.cpp:1757`: `else vk = k;` lưu thẳng giá trị `ImGuiKey` (`512+`) vào Win32 `VK` `sets->menu.menu_key` → không mở lại menu được nếu bấm phím ngoài bảng (Space, CapsLock, ...).
  - Lệch 2 biến `Menu::show_menu` vs `sets->menu.opened`: Panic Mode (`hooks.h:225-233`) chỉ set `sets->menu.opened = false`, không reset `Menu::show_menu = false` → tắt panic bằng `NUMPAD5` menu tự bật lại.
  - ~20+ control có trên UI nhưng chưa có logic đọc: `legit.aim.draw_fov`, `disable_in_smoke`, `enable_rcs`, `standalone_rcs`, `auto_crouch`, `other_fov`/`other_smooth`, `silent_mode`, `fov_selection`, `aim_usage`, `predicted_position`, `nospread`, `rage.override_resolver`, `misc.aj_percent`, `fast_ladder`, `circle_strafe`, `edge_jump`, `visuals.asus_walls`, `flag_scoped`, `flag_reloading`, `fov_circle`, `grenade_trajectory`, `hit_capsules`, `viewmodel_offset_*`, `health_bar_pos`/`armor_bar_pos`/`name_pos`/`weapon_pos`.
- **Hướng fix**: Map đầy đủ `ImGuiKey -> VK_*` (bỏ qua nếu không map được), dùng 1 nguồn truth cho trạng thái mở menu, và triển khai hoặc dọn gọn các control chưa nối logic.

### `#54` [MEDIUM] Config Manager lệch đường dẫn, thiếu 90+ biến & không đồng nhất profile
- **Vị trí**: `obsidian/core/config_manager.h:40-278`, `obsidian/ui/menu.cpp:1829, 1841, 2100, 3448, 3734, 3741`, `scripts/configs/default.ini`
- **Nguyên nhân**:
  - Repo có `scripts/configs/default.ini` nhưng `config_manager.h` chỉ đọc/ghi `c:/obsidian/configs/<file>.txt`.
  - Các layout lưu/đọc tên khác nhau (`global_profile` / `neverlose_profile` / `default`), Neverlose 2.0 không có nút Load.
  - `parse_configs()` trả tên file có sẵn đuôi `.txt`, nếu truyền lại vào `parse()`/`write()` sẽ thành `.txt.txt`.
  - Hơn 90 biến `sets->...` mới (`rage.*`, `thirdperson*`, `custom_model*`, `head_accessory*`, `energy_wings*`, `bullet_tracers*`, `kill_effect*`, `fake_ping`, `fakelag_*`, `fake_duck`, `slow_walk*`, `menu_key`, ...) chưa được đăng ký trong `configs::on_inject()`.
- **Hướng fix**: Thống nhất đường dẫn & đuôi file, hỗ trợ load `default.ini`, bỏ trùng đuôi `.txt`, và đăng ký đầy đủ toàn bộ biến `sets->...`.

### `#55` [LOW–MEDIUM] Injector, Batch Script, Preview Apps & Dọn dẹp nhỏ
- **Vị trí**: `obsidian/app/injector.cpp:94-240, 397`, `install_custom_skins.bat:90-140`, `obsidian/app/preview_win32.cpp:68-118`, `obsidian/app/preview_mac.cpp:101-106`, `obsidian/core/logger.h:68`, `obsidian/hooks/hooks.h:1222`, `obsidian/sdk/game_defs.h:370-374`
- **Chi tiết**:
  - `injector.cpp`: không check tồn tại `obsidian.dll`, không check double-inject, không check tiến trình x86 vs x64, vẫn gọi `VirtualFreeEx(pAlloc)` khi `WaitForSingleObject` bị `WAIT_TIMEOUT` (crash game), `CopyDirectoryRecursive` chỉ tạo 1 cấp thư mục, copy `skins`/`custom` thẳng vào `cstrike\`, ghi nhầm bấm `[F2]` dù không bind `F2`.
  - `install_custom_skins.bat`: dùng `>>` ghi trùng lệnh mỗi lần chạy, ghi cvar không tồn tại `cl_consistency 0`, chép model vào `cstrike\custom\` trùng lặp với `dllmain.cpp` & `injector.cpp`.
  - `preview_win32.cpp`: không load font nào, khởi động ẩn (`show_menu = false`), thiếu nhánh `D3DERR_DEVICENOTRESET`.
  - `preview_mac.cpp`: quên gọi `configs::on_inject()`.
  - Khác: `hooks::remove()` chưa được gọi ở đâu; `logger.h:68` (`write_hex`) thiếu `<< std::hex` và `hconsole` không được init; `hooks.h:1222` ghi log thẳng ra `C:/obsidian_log.txt`; typo tên vũ khí `"xm014"` và `"smoke_grende"`.

---

## Lộ Trình Fix Đề Xuất

1. **Giai đoạn 1 — Core, ABI & Packet Pipeline (ưu tiên cao nhất)**
   - `#01` (`_globals` từ `client.dll`), `#02` (`convar` ABI), `#03` (`SetFontGlyphSet` 9 args), `#04` (`get_color_modulation` `void`), `#05`–`#18` (an toàn bộ nhớ, `vthook`, `pattern`, `map_changed`, `class_ids`, `offsets`), `#19` (`bSendPacket` thật), `#20` (`SendDatagram`/`fake_ping`), `#21` (`global::realtime` + `WM_KILLFOCUS`), `#22` (`lock_cursor`), `#23` (`tick_count` + `EmitSound` idx 5).
2. **Giai đoạn 2 — Combat, Movement, Visuals & Models**
   - `#24`–`#35`, `#56` (Silent Aim `can_shoot` + `AutoScope` cooldown + studio hitboxes + CS:S v92 polar No-Spread + Prediction + Autowall + Anti-Aim + Spinbot Thirdperson & 2 mode xoay + Backtrack + Triggerbot + Knifebot + Legit fixes).
   - `#36`–`#38` (`m_MoveType` 1 byte + `FL_INWATER` + AutoStrafer + `fix_movement` + bind SlowWalk/FakeDuck + `antismac`).
   - `#39`–`#50` (Thirdperson `CInput` không cần host + `AddFontResourceExA` + DX9 `sRGB`/double-`EndScene` + `m_hOwnerEntity` + `max_ents` + `BLIND`/OOF/Laser + Chams/ColorMod/XQZ + Model Precache + NoSmoke + Events/Leak/Mutex).
3. **Giai đoạn 3 — UI, Config, Injector & Preview**
   - `#51`–`#55` (sửa index ESP/Preview, NL/Fatality/Aternos/Synthetic, `ImGuiKey -> VK`, đồng nhất `show_menu`/`opened`, hoàn thiện `config_manager.h`, sửa `injector.cpp`, `install_custom_skins.bat`, `preview_*.cpp`, cleanup nhỏ).


#57 [HIGH] Crash Handler (VEH) & vòng đời luồng trong dllmain.cpp


  

  
AddVectoredExceptionHandler(1, SafeCrashHandler) chạy first-chance trước SEH, dễ bị kích hoạt nhầm khi IsBadReadPtr/IsBadWritePtr kiểm tra vùng nhớ không hợp lệ và tạo dump giả.

  
Gọi std::ofstream và MiniDumpWriteDump ngay trên luồng đang lỗi (kể cả EXCEPTION_STACK_OVERFLOW), và đặt mei.ClientPointers = TRUE (sai với chuẩn MSDN là FALSE cho in-process dump).

  
Thoát timeout ở dòng 247–253 không gọi FreeConsole(); FindWindowA("Valve001", NULL) lặp vô hạn không lọc theo PID hiện tại; CreateThread (dòng 313) thiếu CloseHandle; DLL_PROCESS_DETACH không đóng g_DebugLog.

  

  

  

  

#58 [HIGH] Tràn biên mảng, UB ký tự, chia 0 & vi phạm ODR trong core headers


  

  
types.h:82-85, 129-157: change_case(char) không ép (unsigned char) trước std::isupper/std::tolower; keynames[254] / inputkeynames[254] nhỏ hơn global::key[0xFE + 1] (255 phần tử → OOB tại 0xFE), index 3 sai encoding ("Ã±ancel"), và 124..253 là nullptr.

  
math_utils.h:45, 51, 75-86: nhánh fallback RandomFloat chia cho 0 khi min == max; các hàm vectorangles, sincos, anglevectors và các hàm CRC32_* ở checksum_crc.h:78-172 định nghĩa non-inline trong .h (vi phạm ODR LNK2005).

  
vector_math.h:28, 81, 180-200, 359-375: constructor Vector() để x, y, z chưa khởi tạo; toán tử /, /= không chặn chia 0; Vector::IsValid() thiếu thân hàm; VectorAligned thiếu alignas(16) và chưa khởi tạo w.

  

  

  

  

#59 [HIGH] Data Race đa luồng, cvars.setup() lặp phần tử & sai kích thước kiểu 64-bit


  

  
state.h:12-57: trạng thái dùng chung giữa luồng render DX9, WndProc và luồng chính thiếu std::atomic / std::mutex.

  
local_cvars.h:85-102: cvars.setup() thiếu all_cvars.clear() nên nếu gọi lại sẽ nhân đôi phần tử.

  
precompiled.h:34-68, 112: nhánh non-Win32 định nghĩa DWORD/LONG là 8 byte trên macOS/Linux 64-bit thay vì 4 byte (uint32_t/int32_t), và đặt using namespace std; trong header chung.

  

  

  

  

#60 [HIGH] Format-string UB & thiếu null-check trong lớp vẽ chữ


  

  
surface_draw.h:15-29, 76-98: surf::font::setup() và surf::prim::* không kiểm tra _surface != nullptr; surf::font::size() return sớm nhưng không gán width = height = 0.

  
esp.h:618, 1174, 1385 và events.h:22, 116: truyền trực tiếp chuỗi động (.c_str()) vào tham số fmt của vsprintf_s thay vì "%s", str.

  

  

  

  

#61 [MEDIUM] Lỗi tính màu & dải vẽ cũ khi đổi vị trí đột ngột


  

  
color.h:25-31, 80-93: operator+=(int) không chặn dưới 0 khi cộng số âm và trả về theo giá trị thay vì color&; from_hsv() không chuẩn hóa h < 0 về [0, 1).

  
esp.h:179-205: local_trail không được xóa khi vị trí nhân vật nhảy đột ngột (respawn/teleport), gây vẽ đường thẳng nối qua màn hình.

  

  

  

  

#62 [MEDIUM] Lỗi hình học 3D & nhân bản dữ liệu mesh


  

  
wings_mesh.h:100-123: 2 đỉnh độ dày (base_idx + 10/11) không nối vào tam giác nào và mesh chỉ single-sided dù comment ghi Double-Sided.

  
accessories_mesh.h:227-276: GenerateCrown đặt chóp mũi trùng góc left_v (i * 2) thay vì giữa (i * 2 + 1) làm các mũi bị lệch một bên; vành trên 1.0f + h_base quên nhân sc cho 1.0f.

  
phoenix_mesh.h:6-9: dùng static const cho mảng 3265 đỉnh và 15045 chỉ số trong header .h → nhân bản ~79 KB dữ liệu ở mỗi file .cpp include nó.

  

  

  

  

#63 [HIGH] Crash giải phóng bộ nhớ tĩnh ở preview_mac.cpp & lỗi header font


  

  
preview_mac.cpp:99: gọi AddFontFromMemoryTTF((void*)assets_fonts_AstriumTabs_ttf, ...) nhưng quên đặt skeet_cfg.FontDataOwnedByAtlas = false → khi thoát ứng dụng, Dear ImGui gọi IM_FREE lên mảng tĩnh gây crash; thiếu kiểm tra gl_context == nullptr.

  
font_data.h:1: thiếu #pragma once và định nghĩa mảng toàn cục non-inline/non-static.

  
preview_win32.cpp:43-50, 94-111: dùng GetAsyncKeyState không kiểm tra cửa sổ đang focus (GetForegroundWindow() == hwnd) và thiếu check hwnd == NULL.

  

  

  

  

#64 [MEDIUM] Lỗi vẽ sai DrawList & tràn layout trong loader_legacy_ui.h


  

  
Dùng draw_list của cửa sổ cha để vẽ vào 2 child window (LeftPanel, RightPanel) thay vì ImGui::GetWindowDrawList() của từng child.

  
Nút Close và nút chính dùng IsMouseHoveringRect + IsMouseClicked(0) thay vì InvisibleButton (click xuyên khi có cửa sổ khác đè lên).

  
ImGui::SetCursorPos(ImVec2(10.0f, 106.0f)) (dòng 248) hardcode tọa độ Y khiến hộp LogScroll đè lên tiêu đề khi thanh tiến trình xuất hiện; AddLog() hardcode giờ "12:00:00".

  

  

  

  

#65 [LOW–MEDIUM] Cấu hình Build & CI


  

  
obsidian.vcxproj:48-58, 103: hardcode đường dẫn tuyệt đối DirectX SDK thay vì $(DXSDK_DIR) và biên dịch thừa imgui_demo.cpp vào bản Release.

  
build.yml:41, 57: bước cài DirectX SDK không kiểm tra ExitCode, và Compress-Archive -Path output\* nén lẫn các file trung gian/debug (.pdb, .lib, .exp).