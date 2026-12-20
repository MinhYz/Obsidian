#pragma once
#include "precompiled.h"
#include "types.h"
#include "color.h"
#include "vector_math.h"
class cusercmd;
class centity;
class cweapon;

namespace global
{
	// Trạng thái dùng chung giữa luồng DX9 / WndProc / CreateMove → bảo vệ bằng atomic
	inline std::atomic<hwnd> window{ nullptr };
	inline std::atomic<hmodule> dll{ nullptr };
	inline std::atomic<bool> key[0xFE + 1];
	inline std::atomic<bool> key_do[0xFE + 1];
	inline std::atomic<bool> key_click[0xFE + 1];
	inline std::atomic<float> key_timer[0xFE + 1];
	inline point mouse{};
	inline rect screen{};
	inline std::mutex state_mutex;
	inline cusercmd* cmd = nullptr;
	inline std::atomic<bool> map_changed{ false };
	inline bool* lock_cursor = nullptr;
	inline std::atomic<bool> sendpacket{ false };
	inline std::atomic<int> chocked_packets{ 0 };
	inline std::atomic<int> local_id{ 0 };
	// Các con trỏ entity chỉ được ghi/đọc dưới global::state_mutex hoặc trên luồng CreateMove
	inline centity* local = nullptr;
	inline cweapon* weapon = nullptr;
	inline centity* local_observed = nullptr;
	inline std::atomic<float> curtime{ 0.0f };
	inline std::atomic<float> realtime{ 0.0f };
	inline std::atomic<bool> unhook{ false };
	inline qangle last_sent_angles = qangle(0, 0, 0);
	inline qangle last_real_angles = qangle(0, 0, 0); // viewangles trước aimbot/AA (ổn định cho radar)
	inline bool legit_rcs_applied = false;
}

namespace server
{
	inline int max_players = 0;

	struct sound
	{
		cvector position;
		float time;
		color col;
	};

	inline std::mutex sounds_mutex;
	inline deque<sound> sounds;

	struct local_struct
	{
		std::atomic<int> type{ 0 };
	};
	inline local_struct local;

	struct player_struct
	{
	};
	inline player_struct players[64];
}