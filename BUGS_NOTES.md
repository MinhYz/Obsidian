# BUGS NOTES — Obsidian CS:S (Final Sweep 2026-12-20)

> **Tổng quan:**
> - Đã rà soát toàn bộ codebase sau đợt fix lớn (cả 20 file vừa sửa lẫn 13 file còn lại).
> - **macOS preview** (`obsidian/app/preview_mac.cpp` + `obsidian/ui/menu.cpp`) syntax-check bằng `clang++ -std=c++17` pass sạch (**0 lỗi, 0 warning**).
> - Gần như toàn bộ lỗi P0 cũ đã được xử lý; hiện chỉ còn **1 lỗi P0** (sửa 1 dòng là xong), cùng **7 nhóm P1** (threading, hang, unload, vtable) và **5 nhóm P2** (UI/config wiring, leaks, edge cases, ODR).

---

## Phần 1 — P0 (Crash chắc chắn / cần sửa đầu tiên)

### #1. [`obsidian/app/dllmain.cpp:55-57`] `std::terminate()` khi detach DLL
- **Vấn đề:** `lk.unlock()` được gọi vô điều kiện dù dùng `std::try_to_lock`:
  ```cpp
  std::unique_lock<std::mutex> lk(g_LogMutex, std::try_to_lock);
  if (lk.owns_lock() && g_DebugLog.is_open()) g_DebugLog.close();
  lk.unlock();
  ```
  Nếu `owns_lock() == false`, `unlock()` ném `std::system_error(operation_not_permitted)` ngay trong `DLL_PROCESS_DETACH` → crash `std::terminate()`.
- **Hướng sửa:** Chỉ gọi `lk.unlock()` bên trong `if (lk.owns_lock())` (hoặc bỏ hẳn dòng `lk.unlock();` để destructor tự nhả).

---

## Phần 2 — P1 (Crash rủi ro cao / Data race / Hang / Unload)

### #2. Data race: `bt_mutex` còn sót 5 điểm & `global::state_mutex` chưa dùng
- **`bt_mutex` chưa lock tại:**
  - `obsidian/features/ragebot.h:567-578`: Duyệt `legit::backtrack::records[i][ti]` và `rec.points` (`std::vector`) không lock `bt_mutex` → có thể iterator invalidation / UAF nếu `reset()` chạy đồng thời.
  - `obsidian/hooks/hooks.h:325` (`endscene_hook`) và `obsidian/hooks/hooks.h:820` (`create_move_hook`): Gán `legit::backtrack::best_record = legit::backtrack::crecord();` không lock.
  - `obsidian/features/legit_aimbot.h:73-80` (`check_backtrack`) đọc `records` và `L580` (`end`) ghi `best_record` không lock.
- **`global::state_mutex` (`obsidian/core/state.h:21`)** vẫn chưa được lock ở bất kỳ hook nào đọc/ghi `global::local`, `global::weapon`, `global::local_observed`, `global::cmd`.

### #3. [`obsidian/core/utilities.h:239-244`] Vòng lặp vô hạn (treo game thread) trong `resolver::yaw_norm`
- **Vấn đề:** Dùng `while (y > 180.0f) y -= 360.0f;` và `while (y < -180.0f) y += 360.0f;` mà không kiểm tra `std::isfinite(y)` hoặc dùng `remainderf`. Nếu eye yaw của entity là `±inf` hoặc `|y| >= ~6e9f` (khi `y - 360.0f == y` ở float32), game thread sẽ bị treo vĩnh viễn.

### #4. [`obsidian/core/memory_utils.h:124, 183-191`] Rủi ro Access Violation ở biên trang bộ nhớ trong `vthook`
- `get_vt_count` (`L183-191`): Chỉ gọi `IsBadReadPtr` trên `vmt[0]`; các lần đọc `vmt[dwIndex]` tiếp theo trong vòng lặp không kiểm tra (dễ AV gần cuối trang). Ngoài ra kiểm tra `mbi.Protect & (PAGE_EXECUTE...)` mà không check `mbi.State == MEM_COMMIT` hay loại trừ `PAGE_GUARD`.
- `initialize` (`L124`): Đọc `oldvt[-1]` (RTTI pointer) mà không xác minh khả năng đọc (AV nếu `oldvt` nằm đầu trang và trang trước chưa map, hoặc COM vtable không có RTTI).

### #5. [`obsidian/app/dllmain.cpp:193-197, 221-232, 403-422`] VEH filter hẹp & leak handle/GDI font khi detach
- **VEH AV filter (`L221-232`):** Chỉ check `ntdll.dll` và `kernelbase.dll` với size cứng `0x200000` (2 MB). Trên x86/WoW64, `IsBadReadPtr` thường fault trong `kernel32.dll` (chưa check), và `kernelbase.dll` trên Windows mới thường > 2 MB.
- **Resource leaks:** `g_LoadedFonts` (`L193-197`) chưa được gọi `RemoveFontResourceExA` khi detach; `g_InitStopEvent` / `g_InitThread` (`L403-404`) chưa `CloseHandle`.
- **Unload race:** `FreeLibrary` từ thread ngoài vẫn có thể unmap code DLL khi `MainInitThread` chưa kịp thoát sau `SetEvent(g_InitStopEvent)` (`L419`).

### #6. [`obsidian/hooks/hooks.h:497-535, 1608, 1632-1641`] TOCTOU & bỏ qua cleanup trong `hooks::remove()`
- `if (!g_endscene_busy.load())` vẫn có cửa sổ TOCTOU ngắn với `endscene_hook` (có thể pass `g_hooks_removing.load()` ngay trước khi `remove()` set cờ).
- Nếu đúng lúc `g_endscene_busy == true`, `remove()` bỏ qua luôn `d3d::font::restore()` và `ImGui::DestroyContext()`.
- `reset_hook` (`L497-535`) chưa kiểm tra `g_hooks_removing` / `g_endscene_busy`.

### #7. [`obsidian/models/model_manager.h:299-307, 427-435`] `KeyValues` heap mismatch
- Cả `chams::create` và `skins::create` vẫn cấp phát `key_value` bằng CRT `calloc`/`free` thay vì `KeyValuesSystem()->AllocKeyValuesMemory` (lệch heap khi engine giải phóng).

### #8. [`obsidian/sdk/game_classes.h:46-47, 480-481`] Vtable guard kiểm tra sai tầng
- Trong `get_id()` (`L46-47`) và `get_render_bounds()` (`L480-481`), `net` và `rend` đã là con trỏ vtable rồi nên `IsBadReadPtr(*(void**)net, 0x28)` và `IsBadReadPtr(*(void**)rend, 0x54)` đang probe vùng code tại `vtable[0]` thay vì kiểm tra con trỏ hàm tại slot `+0x24` / `+0x50` khác null.

---

## Phần 3 — P2 (Wiring UI/Config, Resource Leaks, Edge Cases & ODR)

### #9. UI / Keybinds HUD / Config còn thiếu
- `esp_wpn_icon` là field duy nhất trong 7 field visual Neverlose v4 chưa được đọc ở `obsidian/features/esp.h:1560-1571` (6 field kia đã nối xong).
- `Menu::RenderKeybindsHud()` chưa được gọi khi mở Gamesense layout (`obsidian/ui/menu.cpp:5687-5718`) hoặc trong `obsidian/app/preview_win32.cpp:203` khi đóng menu; ~40 gear keybind vẫn ghi vào biến local chưa poll.
- `obsidian/core/config_manager.h` chưa lưu `Menu::current_layout`, `Menu::nl_surface_mode`, `nl_custom_accent`, kênh alpha `.a` của các struct `color`.
- Spectator/Info collection trong `obsidian/hooks/hooks.h:987-999` vẫn đang comment out.

### #10. [`obsidian/app/preview_mac.cpp:1074-1092, 1125-1129, 1235-1237, 1351`] Resource leaks & HiDPI viewport
- `MacModel3DRenderer::Shutdown` (`L1074-1092`): Leak 2 GL texture `s_tex_player` và `s_tex_ak47` (chưa gọi `glDeleteTextures`).
- `L1235-1237`: Đặt `skeet_cfg.FontDataOwnedByAtlas = false` trước `load_font_safe` (`AddFontFromFileTTF`), làm leak buffer `ImFileLoadToMemory` khi `AstriumTabs.ttf` có sẵn trên đĩa.
- `L1351`: `glViewport` ép `(int)dpi_scale` làm cắt phần lẻ trên màn hình HiDPI (nên dùng `fb_w, fb_h`).
- `L1125-1129`: Return sớm khi `SDL_CreateWindow` lỗi quên gọi `SDL_Quit()`.

### #11. Edge cases nhỏ ở Features, Core & SDK
- `obsidian/features/trigger.h:121-128`: `target_seen_at` chưa reset khi `global::curtime` tụt lúc đổi map (khác với `last_scope_curtime` ở `L97-99`).
- `obsidian/features/autowall.h:128-129, 259`: `is_penetrable` trả `true` khi `dmg == 0.0f` và target HP `== 0`; C-style cast `ctracefilternoplayer*` → `itracefilter*` không kế thừa (strict-aliasing UB).
- `obsidian/hooks/surface_draw.h:101`: `prim::polyline` chưa kiểm tra `px && py && num > 0`.
- `obsidian/models/model_manager.h:344-359, 439-443`: 13 đường dẫn VTF skin custom vẫn chưa có file thực tế.
- `obsidian/features/esp.h:1034-1040`: `misc::enemy_sees_local()` vẫn chạy `TraceRay` từ `PaintTraverse` (dù đã throttle 0.15s).
- `obsidian/core/settings.h:363`: `inline settings* sets = new settings();` cấp phát heap khi static init nhưng chưa `delete` khi unload DLL.
- `obsidian/sdk/interfaces.h:251, 432, 623, 630, 637, 740-752`: `if (!this)` là UB trong C++17 (trình biên dịch có thể tối ưu bỏ qua); `cbaseviewmodel` khai báo virtual không thuần nhưng không có định nghĩa.
- `obsidian/core/utilities.h:249-250`: `(DWORD)e` sẽ cắt cụt con trỏ nếu biên dịch 64-bit (an toàn trên Windows x86).

### #12. `obsidian/ui/widgets.h` (chỉ dùng cho `legacy/`)
- Thiếu `if (!sets) return;` ở các widget lẻ (`L176, 226, 386, 409, 605, 647, 725, 755`).
- Format-string trong `font::size` (`L193, 446`) chưa truyền `"%s"`.
- `combo_t::on_draw()` (`L505`) chưa clamp `*value` nếu bị đổi sau khi khởi tạo.

### #13. ODR (`inline`) & phụ thuộc thứ tự include (rủi ro LNK2005 nếu thêm `.cpp`)
- Thiếu `inline` ở một số hàm/biến header trong `hooks.h`, `model_manager.h`, `esp.h`, `misc.h`, `backtrack.h`, `legit_aimbot.h`, `trigger.h` (kèm `using namespace` ở file-scope trong `trigger.h:7-8` và `model_manager.h:11`).
- `obsidian/features/esp.h:1665, 1711, 1719, 1721` dùng `crecord` / `records` / `best_record` chưa ghi `legit::backtrack::` (phụ thuộc `model_manager.h` include trước).
- `obsidian/hooks/d3d_render.h:352-394` dùng `Vector`, `cvector`, `_engine`, `global::screen` chưa tự include header tương ứng.
