#define IMGUI_DEFINE_MATH_OPERATORS
#include <iostream>
#include <cstdio>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <SDL.h>
#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#else
#include <SDL_opengl.h>
#endif
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"
#include "../ui/menu.h"
#include "../core/config_manager.h"
#include "../ui/font_data.h"
#include "../ui/loader_legacy_ui.h"
#include "../ui/loader_ui.h"
#include "../models/phoenix_mesh.h"
#include "../models/player_anim_data.h"
#include "../models/wings_mesh.h"
#include "../models/accessories_mesh.h"

#if defined(__APPLE__)
namespace MacFrostedBlur
{
	static constexpr int kMaxRects = 16;
	static Menu::NLBlurRect s_rects[kMaxRects];
	static int s_rect_count = 0;

	static bool s_ready = false;
	static int s_fb_w = 0, s_fb_h = 0;
	static int s_half_w = 0, s_half_h = 0;
	static float s_dpi = 1.0f;

	static GLuint s_fbo[2] = { 0, 0 };
	static GLuint s_tex[2] = { 0, 0 };
	static GLuint s_vao = 0;
	static GLuint s_prog_blur = 0;
	static GLuint s_prog_comp = 0;

	static GLint s_blur_tex = -1;
	static GLint s_blur_dir = -1;
	static GLint s_comp_tex = -1;
	static GLint s_comp_screen = -1;
	static GLint s_comp_center = -1;
	static GLint s_comp_half = -1;
	static GLint s_comp_radius = -1;

	static GLuint CompileShader(GLenum type, const char* src)
	{
		GLuint sh = glCreateShader(type);
		glShaderSource(sh, 1, &src, nullptr);
		glCompileShader(sh);
		GLint ok = 0;
		glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
		if (!ok)
		{
			char log[512];
			glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
			std::cerr << "[MacFrostedBlur] Shader error: " << log << std::endl;
			glDeleteShader(sh);
			return 0;
		}
		return sh;
	}

	static GLuint LinkProgram(const char* vs_src, const char* fs_src)
	{
		GLuint vs = CompileShader(GL_VERTEX_SHADER, vs_src);
		GLuint fs = CompileShader(GL_FRAGMENT_SHADER, fs_src);
		if (!vs || !fs)
		{
			if (vs) glDeleteShader(vs);
			if (fs) glDeleteShader(fs);
			return 0;
		}
		GLuint prog = glCreateProgram();
		glAttachShader(prog, vs);
		glAttachShader(prog, fs);
		glLinkProgram(prog);
		glDeleteShader(vs);
		glDeleteShader(fs);
		GLint ok = 0;
		glGetProgramiv(prog, GL_LINK_STATUS, &ok);
		if (!ok)
		{
			char log[512];
			glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
			std::cerr << "[MacFrostedBlur] Link error: " << log << std::endl;
			glDeleteProgram(prog);
			return 0;
		}
		return prog;
	}

	static bool EnsureInitialized()
	{
		if (s_ready) return true;

		static const char* kVert = R"(#version 150
out vec2 vUV;
void main()
{
	vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
	vUV = pos * 0.5 + 0.5;
	gl_Position = vec4(pos, 0.0, 1.0);
}
)";

		static const char* kBlurFrag = R"(#version 150
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uTex;
uniform vec2 uDir;
void main()
{
	vec3 col = texture(uTex, vUV).rgb * 0.227027;
	col += texture(uTex, vUV + uDir * 1.384615).rgb * 0.316216;
	col += texture(uTex, vUV - uDir * 1.384615).rgb * 0.316216;
	col += texture(uTex, vUV + uDir * 3.230769).rgb * 0.070270;
	col += texture(uTex, vUV - uDir * 3.230769).rgb * 0.070270;
	FragColor = vec4(col, 1.0);
}
)";

		static const char* kCompFrag = R"(#version 150
out vec4 FragColor;
uniform sampler2D uTex;
uniform vec2 uScreenSize;
uniform vec2 uRectCenter;
uniform vec2 uRectHalf;
uniform float uRadius;
float sdRoundBox(vec2 p, vec2 b, float r)
{
	vec2 q = abs(p) - b + r;
	return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}
void main()
{
	vec2 fc = gl_FragCoord.xy;
	float d = sdRoundBox(fc - uRectCenter, uRectHalf, uRadius);
	float alpha = smoothstep(1.0, -1.0, d);
	if (alpha <= 0.001) discard;
	vec3 rgb = texture(uTex, fc / uScreenSize).rgb;
	FragColor = vec4(rgb, alpha);
}
)";

		s_prog_blur = LinkProgram(kVert, kBlurFrag);
		s_prog_comp = LinkProgram(kVert, kCompFrag);
		if (!s_prog_blur || !s_prog_comp) return false;

		s_blur_tex    = glGetUniformLocation(s_prog_blur, "uTex");
		s_blur_dir    = glGetUniformLocation(s_prog_blur, "uDir");
		s_comp_tex    = glGetUniformLocation(s_prog_comp, "uTex");
		s_comp_screen = glGetUniformLocation(s_prog_comp, "uScreenSize");
		s_comp_center = glGetUniformLocation(s_prog_comp, "uRectCenter");
		s_comp_half   = glGetUniformLocation(s_prog_comp, "uRectHalf");
		s_comp_radius = glGetUniformLocation(s_prog_comp, "uRadius");

		glGenVertexArrays(1, &s_vao);
		glGenFramebuffers(2, s_fbo);
		glGenTextures(2, s_tex);
		s_ready = true;
		return true;
	}

	static void EnsureFBOs(int hw, int hh)
	{
		if (hw == s_half_w && hh == s_half_h) return;
		s_half_w = hw;
		s_half_h = hh;
		for (int i = 0; i < 2; i++)
		{
			glBindTexture(GL_TEXTURE_2D, s_tex[i]);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, s_half_w, s_half_h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

			glBindFramebuffer(GL_FRAMEBUFFER, s_fbo[i]);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_tex[i], 0);
		}
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}

	static void BeginFrame(int fb_w, int fb_h, float dpi)
	{
		s_rect_count = 0;
		s_fb_w = fb_w;
		s_fb_h = fb_h;
		s_dpi = dpi;
		if (s_ready && fb_w > 0 && fb_h > 0)
			EnsureFBOs(std::max(1, fb_w / 2), std::max(1, fb_h / 2));
	}

	static void RenderCallback(const ImDrawList*, const ImDrawCmd* cmd)
	{
		if (!EnsureInitialized() || s_fb_w <= 0 || s_fb_h <= 0) return;
		int idx = (int)(intptr_t)cmd->UserCallbackData;
		if (idx < 0 || idx >= s_rect_count) return;
		const Menu::NLBlurRect& r = s_rects[idx];
		EnsureFBOs(std::max(1, s_fb_w / 2), std::max(1, s_fb_h / 2));

		GLint prev_fbo = 0, prev_prog = 0, prev_vao = 0, prev_tex = 0, prev_active_tex = 0;
		GLint prev_vp[4] = { 0, 0, 0, 0 };
		GLboolean prev_scissor = glIsEnabled(GL_SCISSOR_TEST);
		GLboolean prev_blend = glIsEnabled(GL_BLEND);
		GLboolean prev_depth = glIsEnabled(GL_DEPTH_TEST);
		GLboolean prev_cull = glIsEnabled(GL_CULL_FACE);
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
		glGetIntegerv(GL_VIEWPORT, prev_vp);
		glGetIntegerv(GL_CURRENT_PROGRAM, &prev_prog);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prev_vao);
		glGetIntegerv(GL_ACTIVE_TEXTURE, &prev_active_tex);
		glActiveTexture(GL_TEXTURE0);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex);

		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glDisable(GL_BLEND);

		// Downsample backbuffer into fbo[0]
		glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_fbo[0]);
		glBlitFramebuffer(0, 0, s_fb_w, s_fb_h, 0, 0, s_half_w, s_half_h, GL_COLOR_BUFFER_BIT, GL_LINEAR);

		glBindVertexArray(s_vao);
		glUseProgram(s_prog_blur);
		glUniform1i(s_blur_tex, 0);
		glViewport(0, 0, s_half_w, s_half_h);

		// Two passes of separable 9-tap Gaussian blur (soft frosted glass)
		for (int pass = 0; pass < 2; pass++)
		{
			const float step = (pass == 0) ? 1.5f : 2.3f;
			glBindFramebuffer(GL_FRAMEBUFFER, s_fbo[1]);
			glBindTexture(GL_TEXTURE_2D, s_tex[0]);
			glUniform2f(s_blur_dir, step / (float)s_half_w, 0.0f);
			glDrawArrays(GL_TRIANGLES, 0, 3);

			glBindFramebuffer(GL_FRAMEBUFFER, s_fbo[0]);
			glBindTexture(GL_TEXTURE_2D, s_tex[1]);
			glUniform2f(s_blur_dir, 0.0f, step / (float)s_half_h);
			glDrawArrays(GL_TRIANGLES, 0, 3);
		}

		// Composite rounded-rect SDF blurred region back to screen FBO
		glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
		glViewport(0, 0, s_fb_w, s_fb_h);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

		float px = r.x * s_dpi;
		float py = r.y * s_dpi;
		float pw = r.w * s_dpi;
		float ph = r.h * s_dpi;
		float cx = px + pw * 0.5f;
		float cy = (float)s_fb_h - (py + ph * 0.5f);

		glUseProgram(s_prog_comp);
		glBindTexture(GL_TEXTURE_2D, s_tex[0]);
		glUniform1i(s_comp_tex, 0);
		glUniform2f(s_comp_screen, (float)s_fb_w, (float)s_fb_h);
		glUniform2f(s_comp_center, cx, cy);
		glUniform2f(s_comp_half, pw * 0.5f, ph * 0.5f);
		glUniform1f(s_comp_radius, r.rounding * s_dpi);
		glDrawArrays(GL_TRIANGLES, 0, 3);

		// Restore GL state
		glUseProgram((GLuint)prev_prog);
		glBindVertexArray((GLuint)prev_vao);
		glBindTexture(GL_TEXTURE_2D, (GLuint)prev_tex);
		glActiveTexture((GLenum)prev_active_tex);
		glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
		glViewport(prev_vp[0], prev_vp[1], prev_vp[2], prev_vp[3]);
		if (prev_scissor) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
		if (prev_blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
		if (prev_depth) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
		if (prev_cull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
	}

	static void Emit(ImDrawList* dl, const Menu::NLBlurRect& r)
	{
		if (s_rect_count >= kMaxRects || r.w <= 1.0f || r.h <= 1.0f) return;
		int idx = s_rect_count++;
		s_rects[idx] = r;
		dl->AddCallback(RenderCallback, (void*)(intptr_t)idx);
		dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
	}

	static void Shutdown()
	{
		if (!s_ready) return;
		glDeleteFramebuffers(2, s_fbo);
		glDeleteTextures(2, s_tex);
		glDeleteVertexArrays(1, &s_vao);
		glDeleteProgram(s_prog_blur);
		glDeleteProgram(s_prog_comp);
		s_ready = false;
	}
}

namespace MacModel3DRenderer
{
	struct GLVertex { float x, y, z, nx, ny, nz, r, g, b, u, v; };

	static constexpr int kMaxCalls = 4;
	static Menu::NLModel3DParams s_calls[kMaxCalls];
	static int s_call_count = 0;

	static bool s_ready = false;
	static int s_fb_w = 0, s_fb_h = 0;
	static float s_dpi = 1.0f;

	static GLuint s_prog_mesh = 0;
	static GLuint s_prog_blit = 0;
	static GLuint s_vao_phx = 0, s_vbo_phx = 0, s_ebo_phx = 0;
	static GLuint s_vao_dyn = 0, s_vbo_dyn = 0;
	static GLuint s_tex_player = 0, s_tex_ak47 = 0;
	static GLuint s_vao_quad = 0;
	static GLuint s_msaa_fbo = 0, s_msaa_color_rb = 0, s_msaa_depth_rb = 0;
	static GLuint s_fbo = 0, s_color_tex = 0, s_depth_rb = 0;
	static int s_fbo_w = 0, s_fbo_h = 0;
	static int s_msaa_samples = 4;

	// Uniforms
	static GLint u_yaw_cos = -1, u_yaw_sin = -1, u_fx = -1, u_fy = -1, u_near = -1, u_far = -1, u_breath = -1, u_time = -1;
	static GLint u_mode = -1, u_xqz = -1, u_chams_col = -1, u_is_light = -1, u_albedo_tex = -1, u_use_tex = -1, u_glow = -1;
	static GLint u_blit_tex = -1, u_blit_rect = -1, u_blit_screen = -1;

	static GLuint CreateDXT1Texture(const uint32_t* dxt1_words, int w, int h)
	{
		std::vector<uint8_t> rgb((size_t)w * (size_t)h * 3, 0);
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
		GLuint tex = 0;
		glGenTextures(1, &tex);
		glBindTexture(GL_TEXTURE_2D, tex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
		glGenerateMipmap(GL_TEXTURE_2D);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		return tex;
	}

	static void ComputeFaceNormal(float ax, float ay, float az, float bx, float by, float bz, float cx, float cy, float cz, float& nx, float& ny, float& nz)
	{
		float e1x = bx - ax, e1y = by - ay, e1z = bz - az;
		float e2x = cx - ax, e2y = cy - ay, e2z = cz - az;
		nx = e1y * e2z - e1z * e2y;
		ny = e1z * e2x - e1x * e2z;
		nz = e1x * e2y - e1y * e2x;
	}

	static bool EnsureInitialized()
	{
		if (s_ready) return true;

		static const char* kMeshVS = R"(#version 150
in vec3 aPos;
in vec3 aNorm;
in vec3 aCol;
in vec2 aUV;

uniform float uCos;
uniform float uSin;
uniform float uFx;
uniform float uFy;
uniform float uNear;
uniform float uFar;
uniform float uBreath;

out vec3 vNormal;
out vec3 vViewPos;
out vec3 vColor;
out vec2 vUV;
out vec3 vWorldPos;
out float vWorldZ;

void main()
{
	float breathMask = clamp((aPos.z - 36.0) / 36.0, 0.0, 1.0);
	float bz = aPos.z + uBreath * breathMask;
	float rx = aPos.x * uCos - aPos.y * uSin;
	float ry = aPos.x * uSin + aPos.y * uCos;
	float rz = bz - 38.9;

	vec3 pCam = vec3(rx, rz - 1.5, -222.0 - ry);
	float rnx = aNorm.x * uCos - aNorm.y * uSin;
	float rny = aNorm.x * uSin + aNorm.y * uCos;
	vNormal = vec3(rnx, aNorm.z, -rny);
	vViewPos = pCam;
	vColor = aCol;
	vUV = aUV;
	vWorldPos = vec3(aPos.x, aPos.y, bz);
	vWorldZ = bz;

	float A = -(uFar + uNear) / (uFar - uNear);
	float B = -(2.0 * uFar * uNear) / (uFar - uNear);
	gl_Position = vec4(pCam.x * uFx, pCam.y * uFy, A * pCam.z + B, -pCam.z);
}
)";

		static const char* kMeshFS = R"(#version 150
in vec3 vNormal;
in vec3 vViewPos;
in vec3 vColor;
in vec2 vUV;
in vec3 vWorldPos;
in float vWorldZ;

uniform int uMode;
uniform int uXQZ;
uniform vec3 uChamsCol;
uniform int uIsLight;
uniform float uTime;
uniform float uGlow;
uniform sampler2D uAlbedoTex;
uniform int uUseTex;

out vec4 FragColor;

void main()
{
	vec3 N = normalize(vNormal);
	if (!gl_FrontFacing) N = -N;
	vec3 V = normalize(-vViewPos);

	vec3 L1 = normalize(vec3(0.55, 0.72, 0.85));  // Warm studio key
	vec3 L2 = normalize(vec3(-0.78, 0.35, -0.52)); // Soft rim light
	vec3 L3 = normalize(vec3(-0.25, -0.20, 0.90)); // Soft fill

	float diff1 = max(dot(N, L1), 0.0);
	float diff2 = max(dot(N, L2), 0.0);
	float diff3 = max(dot(N, L3), 0.0);
	float ndotv = clamp(dot(N, V), 0.0, 1.0);
	float fres = pow(1.0 - ndotv, 2.4);
	vec3 H = normalize(L1 + V);
	float spec = pow(max(dot(N, H), 0.0), 28.0);
	float hemi = N.y * 0.5 + 0.5;
	vec3 albedo = (uUseTex != 0) ? texture(uAlbedoTex, vUV).rgb : vColor;
	float g = max(uGlow, 0.2);

	vec3 col;
	if (uMode == 1) // 1. Flat Matte (100% pure vivid unshaded solid color)
	{
		col = uChamsCol;
	}
	else if (uMode == 2) // 2. CS:S Textured (crisp clothing luminance tinted in uChamsCol)
	{
		float lum = dot(albedo, vec3(0.299, 0.587, 0.114));
		float lit = 0.36 + 0.62 * diff1 + 0.24 * diff3 + 0.12 * hemi;
		col = uChamsCol * (0.38 + lum * 1.15) * lit + uChamsCol * fres * 0.20;
	}
	else if (uMode == 3) // 3. Glow Rim (darkened real CS:S texture + blazing neon Fresnel outline)
	{
		vec3 base = albedo * (0.28 + 0.36 * diff1 + 0.14 * diff3) * 0.42;
		float neon = pow(1.0 - ndotv, 1.8);
		vec3 rim = mix(uChamsCol, vec3(1.0), 0.28 * neon) * neon * 2.1 * g;
		col = base + rim;
	}
	else if (uMode == 4) // 4. Liquid Chrome (mirror-bright silver mercury reflection)
	{
		vec3 R = reflect(-V, N);
		float ry = R.y * 0.5 + 0.5;
		vec3 sky = mix(vec3(0.05, 0.06, 0.08), vec3(0.96, 0.98, 1.0), smoothstep(0.32, 0.76, ry));
		float band = exp(-pow((R.y - 0.06) * 10.0, 2.0));
		float stripe2 = exp(-pow((R.y + 0.28) * 14.0, 2.0));
		vec3 env = sky + vec3(1.0) * band * 0.85 + vec3(0.55, 0.62, 0.72) * stripe2 * 0.45;
		float sp = pow(max(dot(N, H), 0.0), 96.0);
		vec3 tint = mix(vec3(0.92, 0.94, 0.98), uChamsCol, 0.18);
		col = env * tint + vec3(1.0) * sp * 1.15 * g;
	}
	else if (uMode == 5) // 5. Rainbow Prism (full 360-deg animated RGB rainbow + glossy clearcoat)
	{
		float phase = vWorldZ * 0.028 - uTime * 0.45 + ndotv * 0.5;
		vec3 rainbow = 0.5 + 0.5 * cos(6.28318 * (phase + vec3(0.0, 0.33, 0.67)));
		float lit = 0.42 + 0.56 * diff1 + 0.22 * diff3;
		float coat = pow(max(dot(N, H), 0.0), 72.0);
		float rimP = pow(1.0 - ndotv, 2.4);
		col = rainbow * lit + mix(rainbow, vec3(1.0), 0.35) * rimP * 0.72 * g + vec3(1.0) * coat * 0.75;
	}
	else if (uMode == 6) // 6. Molten Lava (pitch-black basalt + blazing orange-yellow magma cracks)
	{
		float n1 = sin(vWorldPos.x * 0.38 + sin(vWorldZ * 0.26 + uTime * 0.7) * 2.2);
		float n2 = cos(vWorldZ * 0.34 + cos(vWorldPos.x * 0.31 - uTime * 0.5) * 2.0);
		float n3 = sin((vWorldPos.y + vWorldZ) * 0.42 + uTime * 0.6);
		float vein = 1.0 - abs(n1 * n2 + n3 * 0.35);
		float crack = smoothstep(0.62, 0.97, vein);
		float core_hot = smoothstep(0.84, 1.00, vein);
		vec3 basalt = vec3(0.06, 0.04, 0.04) * (0.65 + 0.75 * diff1);
		vec3 magma = mix(vec3(1.0, 0.22, 0.02), vec3(1.0, 0.92, 0.35), core_hot);
		float pulse = 0.85 + 0.15 * sin(uTime * 3.0 + vWorldZ * 0.15);
		col = basalt + magma * crack * 1.45 * pulse * g + vec3(1.0, 0.32, 0.04) * pow(1.0 - ndotv, 2.8) * 0.65 * g;
	}
	else if (uMode == 7) // 7. Matrix Glitch (dark cyber core + falling vertical digital columns & scanlines)
	{
		float col_id = floor((vWorldPos.x + vWorldPos.y * 0.5) * 0.65);
		float col_speed = 1.4 + fract(sin(col_id * 12.9898) * 43758.5453) * 2.2;
		float rain = fract(vWorldZ * 0.08 + uTime * col_speed + fract(sin(col_id * 78.233) * 43758.5453));
		float trail = pow(1.0 - rain, 4.0);
		float head = smoothstep(0.92, 1.0, 1.0 - rain);
		float scan = step(0.32, fract(vWorldZ * 0.55));
		float col_mask = smoothstep(0.18, 0.38, fract((vWorldPos.x + vWorldPos.y * 0.5) * 0.65));
		vec3 mat_col = mix(vec3(0.08, 1.0, 0.36), uChamsCol, 0.38);
		col = vec3(0.01, 0.04, 0.02) + mat_col * trail * scan * col_mask * 1.35 * g
		    + vec3(0.85, 1.0, 0.92) * head * col_mask * 1.5 * g
		    + mat_col * pow(1.0 - ndotv, 2.6) * 0.55 * g;
	}
	else if (uMode == 8) // 8. Wireframe Mesh (solid pass draws dark matte base; GL_LINE pass draws bright uChamsCol)
	{
		col = uChamsCol * (0.08 + 0.06 * diff1);
	}
	else if (uMode == 9) // 9. Ghost X-Ray (hollow pitch-dark center + razor-sharp white-hot ethereal rim)
	{
		float xrim = pow(1.0 - ndotv, 3.0);
		vec3 ghost_col = mix(uChamsCol, vec3(0.92, 0.97, 1.0), 0.62);
		col = uChamsCol * 0.025 + ghost_col * xrim * 2.5 * g;
	}
	else if (uMode == 10) // 10. 24K Gold (brushed metallic gold with deep bronze shadows)
	{
		vec3 R = reflect(-V, N);
		float ry = R.y * 0.5 + 0.5;
		float env = 0.25 + 0.75 * smoothstep(0.10, 0.92, ry) + exp(-pow((R.y - 0.1) * 7.0, 2.0)) * 0.55;
		vec3 deep_bronze = vec3(0.32, 0.18, 0.03);
		vec3 gold_hi     = vec3(1.0, 0.78, 0.24);
		float s1 = pow(max(dot(N, H), 0.0), 64.0);
		float s2 = pow(max(dot(N, H), 0.0), 12.0);
		col = mix(deep_bronze, gold_hi, clamp(env * 0.75 + diff1 * 0.35, 0.0, 1.0))
		    + gold_hi * s2 * 0.35 + vec3(1.0, 0.96, 0.78) * s1 * 1.15 * g;
	}
	else // 0. Off (True CS:S texture colors with neutral studio lighting)
	{
		vec3 amb = albedo * mix(vec3(0.36, 0.36, 0.38), vec3(0.54, 0.54, 0.54), hemi);
		vec3 key = albedo * vec3(1.02, 1.00, 0.96) * diff1 * 0.72;
		vec3 fill = albedo * vec3(0.92, 0.94, 1.00) * diff3 * 0.24;
		vec3 rim = mix(albedo, vec3(1.0), 0.28) * fres * (uIsLight != 0 ? 0.10 : 0.16) * (0.40 + 0.60 * diff2);
		vec3 spc = vec3(1.0) * spec * 0.05;
		col = amb + key + fill + rim + spc;
	}

	if (uXQZ != 0 && uMode != 0 && uMode != 8)
	{
		float xqzRim = pow(1.0 - ndotv, 2.6);
		float pulse = 0.90 + 0.10 * sin(uTime * 2.2);
		col += mix(uChamsCol, vec3(0.66, 0.90, 1.0), 0.40) * xqzRim * 0.38 * pulse * g;
	}

	if (uMode != 0 && uMode != 1)
		col = pow(max(col, vec3(0.0)), vec3(0.94));
	FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)";

		static const char* kBlitVS = R"(#version 150
out vec2 vUV;
void main()
{
	vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
	vUV = pos * 0.5 + 0.5;
	gl_Position = vec4(pos, 0.0, 1.0);
}
)";

		static const char* kBlitFS = R"(#version 150
out vec4 FragColor;
uniform sampler2D uTex;
uniform vec4 uRect;    // (x0, y0_bottom, w, h) in framebuffer pixels
uniform vec2 uScreen;
void main()
{
	vec2 uv = (gl_FragCoord.xy - uRect.xy) / uRect.zw;
	if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) discard;
	vec4 c = texture(uTex, uv);
	if (c.a <= 0.002) discard;
	FragColor = c;
}
)";

		s_prog_mesh = MacFrostedBlur::LinkProgram(kMeshVS, kMeshFS);
		s_prog_blit = MacFrostedBlur::LinkProgram(kBlitVS, kBlitFS);
		if (!s_prog_mesh || !s_prog_blit) return false;

		glBindAttribLocation(s_prog_mesh, 0, "aPos");
		glBindAttribLocation(s_prog_mesh, 1, "aNorm");
		glBindAttribLocation(s_prog_mesh, 2, "aCol");
		glBindAttribLocation(s_prog_mesh, 3, "aUV");
		glLinkProgram(s_prog_mesh);

		u_yaw_cos    = glGetUniformLocation(s_prog_mesh, "uCos");
		u_yaw_sin    = glGetUniformLocation(s_prog_mesh, "uSin");
		u_fx         = glGetUniformLocation(s_prog_mesh, "uFx");
		u_fy         = glGetUniformLocation(s_prog_mesh, "uFy");
		u_near       = glGetUniformLocation(s_prog_mesh, "uNear");
		u_far        = glGetUniformLocation(s_prog_mesh, "uFar");
		u_breath     = glGetUniformLocation(s_prog_mesh, "uBreath");
		u_time       = glGetUniformLocation(s_prog_mesh, "uTime");
		u_mode       = glGetUniformLocation(s_prog_mesh, "uMode");
		u_xqz        = glGetUniformLocation(s_prog_mesh, "uXQZ");
		u_chams_col  = glGetUniformLocation(s_prog_mesh, "uChamsCol");
		u_is_light   = glGetUniformLocation(s_prog_mesh, "uIsLight");
		u_albedo_tex = glGetUniformLocation(s_prog_mesh, "uAlbedoTex");
		u_use_tex    = glGetUniformLocation(s_prog_mesh, "uUseTex");
		u_glow       = glGetUniformLocation(s_prog_mesh, "uGlow");
		u_blit_tex   = glGetUniformLocation(s_prog_blit, "uTex");
		u_blit_rect  = glGetUniformLocation(s_prog_blit, "uRect");
		u_blit_screen = glGetUniformLocation(s_prog_blit, "uScreen");

		// Decode & upload authentic CS:S DXT1 diffuse textures
		s_tex_player = CreateDXT1Texture(PlayerAnim::g_player_tex_dxt1, PlayerAnim::kPlayerTexW, PlayerAnim::kPlayerTexH);
		s_tex_ak47   = CreateDXT1Texture(PlayerAnim::g_ak47_tex_dxt1, PlayerAnim::kAk47TexW, PlayerAnim::kAk47TexH);

		// Allocate dynamic VBO & static EBO for real skinned CS:S t_phoenix mesh
		glGenVertexArrays(1, &s_vao_phx);
		glBindVertexArray(s_vao_phx);
		glGenBuffers(1, &s_vbo_phx);
		glBindBuffer(GL_ARRAY_BUFFER, s_vbo_phx);
		glBufferData(GL_ARRAY_BUFFER, PlayerAnim::kPlayerVertCount * sizeof(GLVertex), nullptr, GL_DYNAMIC_DRAW);
		glGenBuffers(1, &s_ebo_phx);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_ebo_phx);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, PlayerAnim::kPlayerIndexCount * sizeof(uint16_t), PlayerAnim::g_player_indices, GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GLVertex), (void*)0);
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GLVertex), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(2);
		glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(GLVertex), (void*)(6 * sizeof(float)));
		glEnableVertexAttribArray(3);
		glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(GLVertex), (void*)(9 * sizeof(float)));

		glGenVertexArrays(1, &s_vao_dyn);
		glBindVertexArray(s_vao_dyn);
		glGenBuffers(1, &s_vbo_dyn);
		glBindBuffer(GL_ARRAY_BUFFER, s_vbo_dyn);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GLVertex), (void*)0);
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GLVertex), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(2);
		glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(GLVertex), (void*)(6 * sizeof(float)));
		glEnableVertexAttribArray(3);
		glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(GLVertex), (void*)(9 * sizeof(float)));

		glGenVertexArrays(1, &s_vao_quad);
		glGenFramebuffers(1, &s_msaa_fbo);
		glGenRenderbuffers(1, &s_msaa_color_rb);
		glGenRenderbuffers(1, &s_msaa_depth_rb);
		glGenFramebuffers(1, &s_fbo);
		glGenTextures(1, &s_color_tex);
		glGenRenderbuffers(1, &s_depth_rb);
		GLint max_s = 1;
		glGetIntegerv(GL_MAX_SAMPLES, &max_s);
		s_msaa_samples = std::max(1, std::min(4, (int)max_s));
		glBindVertexArray(0);
		s_ready = true;
		return true;
	}

	static void EnsureFBO(int w, int h)
	{
		if (w == s_fbo_w && h == s_fbo_h) return;
		s_fbo_w = w;
		s_fbo_h = h;

		// 4x MSAA render target for crisp anti-aliased edges
		glBindRenderbuffer(GL_RENDERBUFFER, s_msaa_color_rb);
		if (s_msaa_samples > 1)
			glRenderbufferStorageMultisample(GL_RENDERBUFFER, s_msaa_samples, GL_RGBA8, w, h);
		else
			glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);

		glBindRenderbuffer(GL_RENDERBUFFER, s_msaa_depth_rb);
		if (s_msaa_samples > 1)
			glRenderbufferStorageMultisample(GL_RENDERBUFFER, s_msaa_samples, GL_DEPTH_COMPONENT24, w, h);
		else
			glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);

		glBindFramebuffer(GL_FRAMEBUFFER, s_msaa_fbo);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, s_msaa_color_rb);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, s_msaa_depth_rb);

		// Single-sample resolve target texture
		glBindTexture(GL_TEXTURE_2D, s_color_tex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

		glBindRenderbuffer(GL_RENDERBUFFER, s_depth_rb);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);

		glBindFramebuffer(GL_FRAMEBUFFER, s_fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_color_tex, 0);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, s_depth_rb);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}

	static void BeginFrame(int fb_w, int fb_h, float dpi)
	{
		s_call_count = 0;
		s_fb_w = fb_w;
		s_fb_h = fb_h;
		s_dpi = dpi;
	}

	static void RenderCallback(const ImDrawList*, const ImDrawCmd* cmd)
	{
		if (!EnsureInitialized() || s_fb_w <= 0 || s_fb_h <= 0) return;
		int idx = (int)(intptr_t)cmd->UserCallbackData;
		if (idx < 0 || idx >= s_call_count) return;
		const Menu::NLModel3DParams& pr = s_calls[idx];

		int rw = std::max(1, (int)std::round(pr.w * s_dpi));
		int rh = std::max(1, (int)std::round(pr.h * s_dpi));
		int rx = (int)std::round(pr.x * s_dpi);
		int ry_bottom = s_fb_h - (int)std::round((pr.y + pr.h) * s_dpi);

		EnsureFBO(rw, rh);

		// Save GL state
		GLint prev_fbo = 0, prev_prog = 0, prev_vao = 0, prev_vbo = 0, prev_ebo = 0, prev_tex = 0, prev_active = 0;
		GLint prev_vp[4] = { 0, 0, 0, 0 };
		GLboolean prev_scissor = glIsEnabled(GL_SCISSOR_TEST);
		GLboolean prev_blend = glIsEnabled(GL_BLEND);
		GLboolean prev_depth = glIsEnabled(GL_DEPTH_TEST);
		GLboolean prev_cull = glIsEnabled(GL_CULL_FACE);
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
		glGetIntegerv(GL_VIEWPORT, prev_vp);
		glGetIntegerv(GL_CURRENT_PROGRAM, &prev_prog);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prev_vao);
		glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prev_vbo);
		glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &prev_ebo);
		glGetIntegerv(GL_ACTIVE_TEXTURE, &prev_active);
		glActiveTexture(GL_TEXTURE0);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex);

		// Render 3D scene into 4x MSAA hardware depth-buffered FBO
		glBindFramebuffer(GL_FRAMEBUFFER, s_msaa_fbo);
		glViewport(0, 0, rw, rh);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_CULL_FACE); // Two-sided normal lighting handles non-uniform mesh winding cleanly
		glEnable(GL_DEPTH_TEST);
		glEnable(GL_MULTISAMPLE);
		glDepthFunc(GL_LESS);
		glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

		float cos_a = std::cos(pr.yaw);
		float sin_a = std::sin(pr.yaw);
		float aspect = pr.w / std::max(pr.h, 1.0f);
		float fy = 1.0f / 0.3153f;
		float fx = fy / aspect;

		// Evaluate CS:S skeletal pose & skin all player vertices on CPU (~0.15ms)
		PlayerAnim::Mat3x4 bone_world[PlayerAnim::kBoneCount];
		PlayerAnim::Mat3x4 bone_skin[PlayerAnim::kBoneCount];
		PlayerAnim::EvaluatePose(pr.pose, pr.anim_time, bone_world, bone_skin);

		static std::vector<GLVertex> skinned_verts;
		if ((int)skinned_verts.size() != PlayerAnim::kPlayerVertCount)
			skinned_verts.resize(PlayerAnim::kPlayerVertCount);
		for (int i = 0; i < PlayerAnim::kPlayerVertCount; i++)
		{
			const auto& sv = PlayerAnim::g_player_verts[i];
			GLVertex& gv = skinned_verts[i];
			PlayerAnim::SkinVertex(sv, bone_skin, gv.x, gv.y, gv.z, gv.nx, gv.ny, gv.nz);
			gv.r = sv.r / 255.0f;
			gv.g = sv.g / 255.0f;
			gv.b = sv.b / 255.0f;
			gv.u = sv.u;
			gv.v = sv.v;
		}

		glUseProgram(s_prog_mesh);
		glUniform1f(u_yaw_cos, cos_a);
		glUniform1f(u_yaw_sin, sin_a);
		glUniform1f(u_fx, fx);
		glUniform1f(u_fy, fy);
		glUniform1f(u_near, 10.0f);
		glUniform1f(u_far, 450.0f);
		glUniform1f(u_breath, 0.0f); // Driven by real CS:S skeletal animation
		glUniform1f(u_time, pr.wings_time);
		glUniform1i(u_mode, pr.chams_mode);
		glUniform1i(u_xqz, pr.xqz ? 1 : 0);
		glUniform3f(u_chams_col, pr.chams_r, pr.chams_g, pr.chams_b);
		glUniform1f(u_glow, pr.chams_glow > 0.0f ? pr.chams_glow : 1.0f);
		glUniform1i(u_is_light, pr.is_light ? 1 : 0);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, s_tex_player);
		glUniform1i(u_albedo_tex, 0);
		glUniform1i(u_use_tex, 1);

		glBindVertexArray(s_vao_phx);
		glBindBuffer(GL_ARRAY_BUFFER, s_vbo_phx);
		glBufferSubData(GL_ARRAY_BUFFER, 0, skinned_verts.size() * sizeof(GLVertex), skinned_verts.data());
		glDrawElements(GL_TRIANGLES, PlayerAnim::kPlayerIndexCount, GL_UNSIGNED_SHORT, nullptr);
		if (pr.chams_mode == 8) // Real 2-pass hardware GL_LINE wireframe mesh!
		{
			glEnable(GL_POLYGON_OFFSET_LINE);
			glPolygonOffset(-1.0f, -1.0f);
			glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
			glUniform1i(u_mode, 1);
			glUniform1i(u_xqz, 0);
			glUniform3f(u_chams_col,
			            std::min(1.0f, pr.chams_r * 1.15f + 0.12f),
			            std::min(1.0f, pr.chams_g * 1.15f + 0.12f),
			            std::min(1.0f, pr.chams_b * 1.15f + 0.12f));
			glDrawElements(GL_TRIANGLES, PlayerAnim::kPlayerIndexCount, GL_UNSIGNED_SHORT, nullptr);
			glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
			glDisable(GL_POLYGON_OFFSET_LINE);
			glUniform3f(u_chams_col, pr.chams_r, pr.chams_g, pr.chams_b);
		}

		// Bonemerged 3D AK-47 with authentic CS:S wood & steel texture (or active chams if weapon_chams)
		if (pr.show_weapon)
		{
			static std::vector<GLVertex> wpn_xform;
			static std::vector<GLVertex> wpn_tris;
			if ((int)wpn_xform.size() != PlayerAnim::kAk47VertCount)
				wpn_xform.resize(PlayerAnim::kAk47VertCount);
			wpn_tris.clear();
			const auto& wm = bone_world[PlayerAnim::kBoneWeapon];
			for (int i = 0; i < PlayerAnim::kAk47VertCount; i++)
			{
				const auto& wv = PlayerAnim::g_ak47_verts[i];
				GLVertex& gv = wpn_xform[i];
				PlayerAnim::TransformPoint(wm, wv.x, wv.y, wv.z, gv.x, gv.y, gv.z);
				PlayerAnim::TransformNormal(wm, wv.nx, wv.ny, wv.nz, gv.nx, gv.ny, gv.nz);
				gv.r = wv.r / 255.0f;
				gv.g = wv.g / 255.0f;
				gv.b = wv.b / 255.0f;
				gv.u = wv.u;
				gv.v = wv.v;
			}
			for (int i = 0; i + 2 < PlayerAnim::kAk47IndexCount; i += 3)
			{
				wpn_tris.push_back(wpn_xform[PlayerAnim::g_ak47_indices[i]]);
				wpn_tris.push_back(wpn_xform[PlayerAnim::g_ak47_indices[i + 1]]);
				wpn_tris.push_back(wpn_xform[PlayerAnim::g_ak47_indices[i + 2]]);
			}
			glBindTexture(GL_TEXTURE_2D, s_tex_ak47);
			glUniform1i(u_mode, (pr.weapon_chams && pr.chams_mode != 0) ? pr.chams_mode : 0);
			glUniform1i(u_xqz, (pr.weapon_chams && pr.chams_mode != 0 && pr.xqz) ? 1 : 0);
			glUniform1i(u_use_tex, 1);
			glBindVertexArray(s_vao_dyn);
			glBindBuffer(GL_ARRAY_BUFFER, s_vbo_dyn);
			glBufferData(GL_ARRAY_BUFFER, wpn_tris.size() * sizeof(GLVertex), wpn_tris.data(), GL_STREAM_DRAW);
			glDrawArrays(GL_TRIANGLES, 0, (GLsizei)wpn_tris.size());
			if (pr.weapon_chams && pr.chams_mode == 8)
			{
				glEnable(GL_POLYGON_OFFSET_LINE);
				glPolygonOffset(-1.0f, -1.0f);
				glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
				glUniform1i(u_mode, 1);
				glUniform1i(u_xqz, 0);
				glUniform3f(u_chams_col,
				            std::min(1.0f, pr.chams_r * 1.15f + 0.12f),
				            std::min(1.0f, pr.chams_g * 1.15f + 0.12f),
				            std::min(1.0f, pr.chams_b * 1.15f + 0.12f));
				glDrawArrays(GL_TRIANGLES, 0, (GLsizei)wpn_tris.size());
				glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
				glDisable(GL_POLYGON_OFFSET_LINE);
			}
		}

		// Remade Procedural Wings (4 styles) & Head Accessories (8 styles) in same Z-buffered pass
		static std::vector<GLVertex> dyn_verts;
		dyn_verts.clear();

		if (pr.wings_enabled)
		{
			static std::vector<WingsMesh::Vertex3D> wv;
			static std::vector<WingsMesh::Triangle3D> wt;
			WingsMesh::GenerateWings(pr.wings_style, pr.wings_time, pr.wings_size / 30.0f, wv, wt);
			float sx, sy, sz;
			PlayerAnim::TransformPoint(bone_world[PlayerAnim::kBoneSpine2], 0.0f, -5.0f, 0.0f, sx, sy, sz);
			for (size_t t = 0; t < wt.size(); t++)
			{
				const auto& a = wv[wt[t].i0];
				const auto& b = wv[wt[t].i1];
				const auto& c = wv[wt[t].i2];
				float nx, ny, nz;
				ComputeFaceNormal(a.x, a.y, a.z, b.x, b.y, b.z, c.x, c.y, c.z, nx, ny, nz);
				float cr, cg, cb;
				if (wt[t].color_override != 0)
				{
					uint32_t co = wt[t].color_override;
					cr = ((co >> 16) & 0xFF) / 255.0f;
					cg = ((co >> 8) & 0xFF) / 255.0f;
					cb = (co & 0xFF) / 255.0f;
				}
				else
				{
					float shade = 0.72f + 0.28f * a.u;
					cr = pr.wings_r * shade;
					cg = pr.wings_g * shade;
					cb = pr.wings_b * shade;
				}
				dyn_verts.push_back({ sx + a.x, sy + a.y, sz + a.z, nx, ny, nz, cr, cg, cb, 0.0f, 0.0f });
				dyn_verts.push_back({ sx + b.x, sy + b.y, sz + b.z, nx, ny, nz, cr, cg, cb, 0.0f, 0.0f });
				dyn_verts.push_back({ sx + c.x, sy + c.y, sz + c.z, nx, ny, nz, cr, cg, cb, 0.0f, 0.0f });
			}
		}

		if (pr.head_acc >= 1 && pr.head_acc <= 8)
		{
			static std::vector<AccessoriesMesh::Vertex3D> av;
			static std::vector<AccessoriesMesh::Triangle3D> at;
			float hs = (pr.head_acc_size > 0.0f) ? pr.head_acc_size : 20.0f;
			float hh = (pr.head_acc_height > 0.0f) ? pr.head_acc_height : 10.0f;
			if (pr.head_acc == 1)      AccessoriesMesh::GenerateNonLa(hs, hh, av, at);
			else if (pr.head_acc == 2) AccessoriesMesh::GenerateHalo(hs, hh, pr.wings_time, av, at);
			else if (pr.head_acc == 3) AccessoriesMesh::GenerateDevilHorns(hs, av, at);
			else if (pr.head_acc == 4) AccessoriesMesh::GenerateCrown(hs, hh, av, at);
			else if (pr.head_acc == 5) AccessoriesMesh::GenerateCatEars(hs, av, at);
			else if (pr.head_acc == 6) AccessoriesMesh::GenerateSamuraiKabuto(hs, hh, av, at);
			else if (pr.head_acc == 7) AccessoriesMesh::GenerateKitsuneMask(hs, hh, av, at);
			else                       AccessoriesMesh::GenerateCyberVisor(hs, hh, av, at);

			float hx, hy, hz;
			PlayerAnim::TransformPoint(bone_world[PlayerAnim::kBoneHead], 6.0f, 0.0f, 0.0f, hx, hy, hz);
			for (size_t t = 0; t < at.size(); t++)
			{
				const auto& a = av[at[t].i0];
				const auto& b = av[at[t].i1];
				const auto& c = av[at[t].i2];
				float nx, ny, nz;
				ComputeFaceNormal(a.x, a.y, a.z, b.x, b.y, b.z, c.x, c.y, c.z, nx, ny, nz);
				float cr = pr.head_acc_r, cg = pr.head_acc_g, cb = pr.head_acc_b;
				if (at[t].color_override != 0)
				{
					uint32_t co = at[t].color_override;
					cr = ((co >> 16) & 0xFF) / 255.0f;
					cg = ((co >> 8) & 0xFF) / 255.0f;
					cb = (co & 0xFF) / 255.0f;
				}
				else if (pr.head_acc == 3)
				{
					float u = a.u;
					cr = 0.12f + u * pr.head_acc_r;
					cg = 0.08f + u * pr.head_acc_g;
					cb = 0.10f + u * pr.head_acc_b;
				}
				else if (pr.head_acc == 2 || pr.head_acc == 8)
				{
					// Subtle emissive lift for Angel Halo & Cyber Visor
					cr = std::min(1.0f, cr * 1.18f + 0.12f);
					cg = std::min(1.0f, cg * 1.18f + 0.12f);
					cb = std::min(1.0f, cb * 1.18f + 0.12f);
				}
				dyn_verts.push_back({ hx + a.x, hy + a.y, hz + a.z, nx, ny, nz, cr, cg, cb, 0.0f, 0.0f });
				dyn_verts.push_back({ hx + b.x, hy + b.y, hz + b.z, nx, ny, nz, cr, cg, cb, 0.0f, 0.0f });
				dyn_verts.push_back({ hx + c.x, hy + c.y, hz + c.z, nx, ny, nz, cr, cg, cb, 0.0f, 0.0f });
			}
		}

		if (!dyn_verts.empty())
		{
			glUniform1i(u_mode, 0); // Natural studio shading for wings & accessories
			glUniform1i(u_xqz, 0);
			glUniform1i(u_use_tex, 0);
			glBindVertexArray(s_vao_dyn);
			glBindBuffer(GL_ARRAY_BUFFER, s_vbo_dyn);
			glBufferData(GL_ARRAY_BUFFER, dyn_verts.size() * sizeof(GLVertex), dyn_verts.data(), GL_STREAM_DRAW);
			glDrawArrays(GL_TRIANGLES, 0, (GLsizei)dyn_verts.size());
		}

		// Resolve 4x MSAA FBO into single-sample texture FBO
		glBindFramebuffer(GL_READ_FRAMEBUFFER, s_msaa_fbo);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_fbo);
		glBlitFramebuffer(0, 0, rw, rh, 0, 0, rw, rh, GL_COLOR_BUFFER_BIT, GL_NEAREST);

		// Composite resolved texture back onto screen FBO inside viewport rect
		glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
		glViewport(prev_vp[0], prev_vp[1], prev_vp[2], prev_vp[3]);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_SCISSOR_TEST);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

		glUseProgram(s_prog_blit);
		glBindVertexArray(s_vao_quad);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, s_color_tex);
		glUniform1i(u_blit_tex, 0);
		glUniform4f(u_blit_rect, (float)rx, (float)ry_bottom, (float)rw, (float)rh);
		glUniform2f(u_blit_screen, (float)s_fb_w, (float)s_fb_h);
		glDrawArrays(GL_TRIANGLES, 0, 3);

		// Restore GL state
		glUseProgram((GLuint)prev_prog);
		glBindVertexArray((GLuint)prev_vao);
		glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prev_vbo);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint)prev_ebo);
		glBindTexture(GL_TEXTURE_2D, (GLuint)prev_tex);
		glActiveTexture((GLenum)prev_active);
		glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
		if (prev_scissor) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
		if (prev_blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
		if (prev_depth) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
		if (prev_cull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
	}

	static void Emit(ImDrawList* dl, const Menu::NLModel3DParams& params)
	{
		if (s_call_count >= kMaxCalls || params.w <= 1.0f || params.h <= 1.0f) return;
		int idx = s_call_count++;
		s_calls[idx] = params;
		dl->AddCallback(RenderCallback, (void*)(intptr_t)idx);
		dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
	}

	static void Shutdown()
	{
		if (!s_ready) return;
		glDeleteFramebuffers(1, &s_msaa_fbo);
		glDeleteRenderbuffers(1, &s_msaa_color_rb);
		glDeleteRenderbuffers(1, &s_msaa_depth_rb);
		glDeleteFramebuffers(1, &s_fbo);
		glDeleteTextures(1, &s_color_tex);
		glDeleteRenderbuffers(1, &s_depth_rb);
		glDeleteBuffers(1, &s_vbo_phx);
		glDeleteBuffers(1, &s_ebo_phx);
		glDeleteVertexArrays(1, &s_vao_phx);
		glDeleteBuffers(1, &s_vbo_dyn);
		glDeleteVertexArrays(1, &s_vao_dyn);
		glDeleteVertexArrays(1, &s_vao_quad);
		glDeleteProgram(s_prog_mesh);
		glDeleteProgram(s_prog_blit);
		if (s_tex_player) { glDeleteTextures(1, &s_tex_player); s_tex_player = 0; }
		if (s_tex_ak47) { glDeleteTextures(1, &s_tex_ak47); s_tex_ak47 = 0; }
		s_ready = false;
	}
}
#endif

int main(int argc, char* argv[])
{
	(void)argc;
	(void)argv;

	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0)
	{
		std::cerr << "Error: SDL_Init failed: " << SDL_GetError() << std::endl;
		return -1;
	}

#if defined(__APPLE__)
	const char* glsl_version = "#version 150";
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
#else
	const char* glsl_version = "#version 130";
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#endif

	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
	SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

	SDL_WindowFlags window_flags = (SDL_WindowFlags)(SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
	SDL_Window* window = SDL_CreateWindow("Obsidian CS:S — Neverlose v4 UI Preview", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 780, window_flags);
	if (!window)
	{
		std::cerr << "Error: SDL_CreateWindow failed: " << SDL_GetError() << std::endl;
		SDL_Quit();
		return -1;
	}

	SDL_GLContext gl_context = SDL_GL_CreateContext(window);
	if (!gl_context)
	{
		std::cerr << "Error: SDL_GL_CreateContext failed: " << SDL_GetError() << std::endl;
		SDL_DestroyWindow(window);
		SDL_Quit();
		return -1;
	}
	SDL_GL_MakeCurrent(window, gl_context);
	SDL_GL_SetSwapInterval(1);
#if defined(__APPLE__)
	Menu::nl_blur_fn = MacFrostedBlur::Emit;
	Menu::nl_model3d_fn = MacModel3DRenderer::Emit;
#endif

	// Initialize config defaults & bindings for real sets->... preview state
	configs::on_inject();

	// Modern Neverlose v4 showcase defaults for the standalone preview window
	if (sets)
	{
		sets->visuals.enabled = true;
		sets->visuals.esp_show[0] = true; // Name
		sets->visuals.esp_show[1] = true; // Bounding Box
		sets->visuals.esp_show[2] = true; // Weapon
		sets->visuals.esp_bar[0]  = true;  // Health Bar
		sets->visuals.esp_bar[1]  = false; // Armor Bar off for clean Neverlose right-side flags
		sets->visuals.skeleton    = false; // Clean showcase default (toggle on to inspect aligned skeleton)
		sets->visuals.chams       = 0;     // Off — showcase authentic CS:S textured t_phoenix & AK-47
		sets->visuals.chams_style[0] = true; // XQZ Rim Glow
		sets->visuals.esp_t   = color(220, 230, 248);
		sets->visuals.chams_t = color(75, 132, 255);
		sets->visuals.chams_ct = color(80, 224, 232);
		sets->visuals.bomb_timer = true;
	}

	// Compute Retina HiDPI scale for crisp text rasterization
	int win_w = 0, win_h = 0, fb_w = 0, fb_h = 0;
	SDL_GetWindowSize(window, &win_w, &win_h);
	SDL_GL_GetDrawableSize(window, &fb_w, &fb_h);
	float dpi_scale = (win_w > 0 && fb_w > 0) ? ((float)fb_w / (float)win_w) : 1.0f;
	if (dpi_scale < 1.0f) dpi_scale = 1.0f;

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.IniFilename = nullptr; // Avoid stale dragged window positions clipping off-screen
	io.FontGlobalScale = 1.0f / dpi_scale;

	ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
	ImGui_ImplOpenGL3_Init(glsl_version);

	// Resolve font paths relative to the executable directory (works when launched from Finder or ~)
	std::string base_dir;
	if (char* sdl_base = SDL_GetBasePath())
	{
		base_dir = sdl_base;
		SDL_free(sdl_base);
	}
	auto load_font_safe = [&](const char* rel_path, float size_px, const ImFontConfig* cfg, const ImWchar* ranges = nullptr) -> ImFont*
	{
		std::string candidates[2] = { base_dir + rel_path, std::string(rel_path) };
		for (const std::string& path : candidates)
		{
			if (FILE* f = std::fopen(path.c_str(), "rb"))
			{
				std::fclose(f);
				return io.Fonts->AddFontFromFileTTF(path.c_str(), size_px, cfg, ranges);
			}
		}
		return nullptr;
	};

	// Crisp HiDPI fonts from repository assets
	ImFontConfig font_cfg;
	font_cfg.OversampleH = 2;
	font_cfg.OversampleV = 2;
	font_cfg.PixelSnapH = true;
	Menu::font_main = load_font_safe("scripts/fonts/Museo500.ttf", 14.0f * dpi_scale, &font_cfg);
	if (!Menu::font_main)
		Menu::font_main = load_font_safe("scripts/fonts/GothamPro.ttf", 14.0f * dpi_scale, &font_cfg);
	if (!Menu::font_main)
		Menu::font_main = io.Fonts->AddFontDefault();

	ImFontConfig brand_cfg;
	brand_cfg.OversampleH = 2;
	brand_cfg.OversampleV = 2;
	brand_cfg.PixelSnapH = true;
	Menu::font_brand_title = load_font_safe("scripts/fonts/Museo900.ttf", 16.0f * dpi_scale, &brand_cfg);

	ImFontConfig esp_cfg;
	esp_cfg.OversampleH = 2;
	esp_cfg.OversampleV = 2;
	esp_cfg.PixelSnapH = true;
	Menu::font_esp = load_font_safe("scripts/fonts/GothamPro-Medium.ttf", 11.0f * dpi_scale, &esp_cfg);
	if (!Menu::font_esp) Menu::font_esp = Menu::font_main;
	Menu::font_esp_small = load_font_safe("scripts/fonts/GothamPro-Medium.ttf", 9.0f * dpi_scale, &esp_cfg);
	if (!Menu::font_esp_small) Menu::font_esp_small = Menu::font_main;

	ImFontConfig skeet_cfg;
	skeet_cfg.OversampleH = 2;
	skeet_cfg.OversampleV = 2;
	skeet_cfg.PixelSnapH = true;
	static const ImWchar skeet_ranges[] = { 0x0020, 0x00FF, 0 };
	Menu::font_skeet_icons = load_font_safe("scripts/fonts/AstriumTabs.ttf", 22.0f * dpi_scale, &skeet_cfg, skeet_ranges);
	if (!Menu::font_skeet_icons)
	{
		skeet_cfg.FontDataOwnedByAtlas = false; // static .rdata fallback
		Menu::font_skeet_icons = io.Fonts->AddFontFromMemoryTTF((void*)assets_fonts_AstriumTabs_ttf, sizeof(assets_fonts_AstriumTabs_ttf), 22.0f * dpi_scale, &skeet_cfg, skeet_ranges);
	}

	// Default to Neverlose v4 layout
	Menu::current_layout = Menu::LAYOUT_NEVERLOSE_V4;
	Menu::current_theme = Menu::THEME_NEVERLOSE_V4;
	Menu::nl_surface_mode = 0; // Fdiue/neverlose-last dark charcoal-slate
	Menu::SetupStyle();
	Menu::show_menu = true;
	if (sets) sets->menu.opened = true;

	ObsidianLoaderUI::show_loader = false;
	FatalityLoaderUI::show_loader = false;

	bool done = false;
	while (!done)
	{
		auto sdl_key_to_vk = [](SDL_Keycode sym) -> int {
			if (sym >= SDLK_a && sym <= SDLK_z) return 0x41 + (sym - SDLK_a);
			if (sym >= SDLK_0 && sym <= SDLK_9) return 0x30 + (sym - SDLK_0);
			if (sym >= SDLK_F1 && sym <= SDLK_F12) return 0x70 + (sym - SDLK_F1);
			switch (sym)
			{
			case SDLK_INSERT:    return 0x2D;
			case SDLK_DELETE:    return 0x2E;
			case SDLK_HOME:      return 0x24;
			case SDLK_END:       return 0x23;
			case SDLK_PAGEUP:    return 0x21;
			case SDLK_PAGEDOWN:  return 0x22;
			case SDLK_TAB:       return 0x09;
			case SDLK_SPACE:     return 0x20;
			case SDLK_LSHIFT:    return 0xA0;
			case SDLK_RSHIFT:    return 0xA1;
			case SDLK_LCTRL:     return 0xA2;
			case SDLK_RCTRL:     return 0xA3;
			case SDLK_LALT:      return 0xA4;
			case SDLK_RALT:      return 0xA5;
			case SDLK_BACKQUOTE: return 0xC0;
			default:             return 0;
			}
		};

		SDL_Event event;
		while (SDL_PollEvent(&event))
		{
			ImGui_ImplSDL2_ProcessEvent(&event);
			if (event.type == SDL_QUIT)
				done = true;
			if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE && event.window.windowID == SDL_GetWindowID(window))
				done = true;
			if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE && !Menu::show_menu && !ObsidianLoaderUI::show_loader && !Menu::is_binding_key)
				done = true;
			if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_k && !Menu::is_binding_key && !io.WantTextInput)
			{
				ObsidianLoaderUI::show_loader = !ObsidianLoaderUI::show_loader;
				if (ObsidianLoaderUI::show_loader) ObsidianLoaderUI::ResetSimulation();
			}
			if (event.type == SDL_KEYDOWN && (sdl_key_to_vk(event.key.keysym.sym) == Menu::menu_toggle_vk || event.key.keysym.sym == SDLK_INSERT) && !Menu::is_binding_key && !io.WantTextInput)
			{
				Menu::show_menu = !Menu::show_menu;
				if (sets) sets->menu.opened = Menu::show_menu;
			}
		}

		if (ObsidianLoaderUI::on_attached_open_menu)
		{
			Menu::show_menu = true;
			ObsidianLoaderUI::show_loader = false;
			if (sets) sets->menu.opened = true;
			ObsidianLoaderUI::on_attached_open_menu = false;
		}

		SDL_GetWindowSize(window, &win_w, &win_h);
		SDL_GL_GetDrawableSize(window, &fb_w, &fb_h);
		dpi_scale = (win_w > 0 && fb_w > 0) ? ((float)fb_w / (float)win_w) : 1.0f;
		if (dpi_scale < 1.0f) dpi_scale = 1.0f;
		io.FontGlobalScale = 1.0f / dpi_scale;
#if defined(__APPLE__)
		MacFrostedBlur::BeginFrame(fb_w, fb_h, dpi_scale);
		MacModel3DRenderer::BeginFrame(fb_w, fb_h, dpi_scale);
#endif

		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplSDL2_NewFrame();
		ImGui::NewFrame();

		// Calm moody scene backdrop matching Fdiue/neverlose-last aesthetic
		ImDrawList* bg = ImGui::GetBackgroundDrawList();
		ImVec2 ds = io.DisplaySize;
		bg->AddRectFilledMultiColor(
			ImVec2(0, 0), ds,
			IM_COL32(16, 21, 32, 255), IM_COL32(23, 28, 41, 255),
			IM_COL32(14, 17, 24, 255), IM_COL32(18, 22, 34, 255)
		);
		// Subtle warm/cool atmospheric depth spots
		bg->AddCircleFilled(ImVec2(ds.x * 0.24f, ds.y * 0.86f), ds.x * 0.26f, IM_COL32(62, 102, 175, 42), 48);
		bg->AddCircleFilled(ImVec2(ds.x * 0.78f, ds.y * 0.72f), ds.x * 0.28f, IM_COL32(170, 138, 96, 26), 48);
		bg->AddCircleFilled(ImVec2(ds.x * 0.56f, ds.y * 0.18f), ds.x * 0.24f, IM_COL32(45, 72, 128, 30), 48);

		// Minimal top shortcut bar
		char hint[160];
		std::snprintf(hint, sizeof(hint), "OBSIDIAN CS:S   |   Neverlose v4 (C++ ImGui)   |   %.0f FPS   |   [M / INSERT] Menu   [K] Injector   [ESC] Quit", io.Framerate);
		ImVec2 hsz = ImGui::CalcTextSize(hint);
		ImVec2 hmin((ds.x - hsz.x) * 0.5f - 14.0f, 14.0f);
		ImVec2 hmax(hmin.x + hsz.x + 28.0f, 40.0f);
		bg->AddRectFilled(hmin, hmax, IM_COL32(13, 15, 22, 210), 8.0f);
		bg->AddRect(hmin, hmax, IM_COL32(31, 34, 44, 255), 8.0f);
		bg->AddText(ImVec2(hmin.x + 14.0f, hmin.y + (26.0f - hsz.y) * 0.5f), IM_COL32(170, 173, 184, 255), hint);

		ObsidianLoaderUI::RenderLoader();
		Menu::Render();

		ImGui::Render();
		glViewport(0, 0, fb_w, fb_h); // dùng đúng framebuffer size, không cắt phần lẻ HiDPI
		glClearColor(0.04f, 0.04f, 0.06f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
		SDL_GL_SwapWindow(window);
	}

	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplSDL2_Shutdown();
	ImGui::DestroyContext();

#if defined(__APPLE__)
	MacFrostedBlur::Shutdown();
	MacModel3DRenderer::Shutdown();
#endif
	SDL_GL_DeleteContext(gl_context);
	SDL_DestroyWindow(window);
	SDL_Quit();
	return 0;
}
