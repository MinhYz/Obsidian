#pragma once
#include "color.h"
#include <cmath>

// Bảng mode chams dùng chung cho in-game (models/model_manager.h) và preview (menu.cpp).
// 1: Flat Matte, 2: CS:S Textured, 3: Glow Rim, 4: Liquid Chrome, 5: Rainbow Prism,
// 6: Molten Lava, 7: Matrix Glitch, 8: Wireframe Mesh, 9: Ghost X-Ray, 10: 24K Gold
namespace chams_modes
{
	enum material_kind
	{
		mat_textured = 0, // dùng texture gốc của model, chỉ modulate màu
		mat_flat,         // UnlitGeneric + $flat (không đổ bóng)
		mat_shine,        // VertexLitGeneric + envmap
		mat_wireframe     // UnlitGeneric + $wireframe
	};

	inline int material_for_mode(int mode)
	{
		switch (mode)
		{
		case 1: return mat_flat;
		case 3: return mat_flat;
		case 4: return mat_shine;
		case 5: return mat_flat;
		case 6: return mat_flat;
		case 7: return mat_flat;
		case 8: return mat_wireframe;
		case 9: return mat_flat;
		case 10: return mat_shine;
		case 2:
		default: return mat_textured;
		}
	}

	inline int clamp8(float v)
	{
		return (int)(v + 0.5f) < 0 ? 0 : ((int)(v + 0.5f) > 255 ? 255 : (int)(v + 0.5f));
	}

	inline int mix8(int a, int b, float t)
	{
		return clamp8((float)a + ((float)b - (float)a) * t);
	}

	inline float fractf(float v)
	{
		return v - std::floor(v);
	}

	// Màu trung bình in-game cho từng mode, bám theo bảng màu của NLShadePreviewVertex (preview).
	// base: màu chams_t/chams_ct người dùng chọn; time: global::realtime.
	inline color color_for_mode(int mode, const color& base, float time)
	{
		switch (mode)
		{
		case 3: // Glow Rim: chams + viền neon sáng hơn
			return color(clamp8(base.r * 1.22f + 20.0f), clamp8(base.g * 1.22f + 20.0f), clamp8(base.b * 1.22f + 20.0f), base.a);
		case 4: // Liquid Chrome: trắng bạc pha 18% chams
			return color(mix8(235, base.r, 0.18f), mix8(240, base.g, 0.18f), mix8(250, base.b, 0.18f), base.a);
		case 5: // Rainbow Prism: HSV cycle
		{
			float phase = fractf(time * 0.22f);
			return color::from_hsv(phase, 0.70f, 1.0f, base.a);
		}
		case 6: // Molten Lava: cam -> vàng theo nhịp
		{
			float pulse = 0.5f + 0.5f * sinf(time * 3.0f);
			return color(255, clamp8(88.0f + 120.0f * pulse), clamp8(14.0f + 42.0f * pulse), base.a);
		}
		case 7: // Matrix Glitch: xanh matrix pha 38% chams
		{
			float pulse = 0.5f + 0.5f * sinf(time * 5.0f);
			int g = clamp8(205.0f + 50.0f * pulse);
			return color(mix8(20, base.r, 0.38f), g, mix8(92, base.b, 0.38f), base.a);
		}
		case 8: // Wireframe Mesh: dây neon màu chams (nền tối đã tô bởi trong suốt)
			return color(base.r, base.g, base.b, base.a);
		case 9: // Ghost X-Ray: chams pha 62% trắng-xanh nhạt
			return color(mix8(base.r, 235, 0.62f), mix8(base.g, 247, 0.62f), mix8(base.b, 255, 0.62f), base.a);
		case 10: // 24K Gold: vàng kim
			return color(255, clamp8(188.0f + 8.0f * sinf(time * 2.0f)), 66, base.a);
		case 1:
		case 2:
		default:
			return base;
		}
	}

	// Màu pass XQZ (through walls): tối hơn màu chính, giữ ánh màu của mode
	inline color xqz_color_for_mode(int mode, const color& base, float time)
	{
		color c = color_for_mode(mode, base, time);
		if (mode == 8) return color(c.r, c.g, c.b, 170);
		return color(clamp8(c.r * 0.52f), clamp8(c.g * 0.52f), clamp8(c.b * 0.52f), c.a);
	}
}
