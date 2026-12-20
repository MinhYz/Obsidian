#pragma once
#include "../sdk/game_core.h"
namespace surf
{
	namespace font
	{
		enum e_font : int
		{
			esp,
			max_fonts
		};

		inline unsigned long fonts[max_fonts] = {};

		inline void setup(e_font font_id, const char* name, int tall, int weight, int flags)
		{
			if (!_surface || font_id < 0 || font_id >= max_fonts) return;
			fonts[font_id] = _surface->create_font();
			if (!fonts[font_id])
			{
				console::write("/surface/ failed to create fonts[" + to_str(font_id) + "]", red);
				return;
			}
			if (!_surface->set_font_glyph_set(fonts[font_id], name, tall, weight, null, null, flags))
				console::write("/surface/ failed to set font glyph set for fonts[" + to_str(font_id) + "]", red);
			
			console::write_hex("/surface/ fonts[" + to_str(font_id) + "]", fonts[font_id], green);
		}

		inline void size(e_font font_id, int& width, int& height, const char* text, ...)
		{
			width = 0; height = 0;
			if (!_surface || font_id < 0 || font_id >= max_fonts || fonts[font_id] == 0 || !text) return;
			char buf[1024] = { '\0' };
			va_list va_alist;
			va_start(va_alist, text);
			vsnprintf(buf, sizeof(buf), text, va_alist);
			va_end(va_alist);

			wchar_t wstr[1024] = {};
			if (MultiByteToWideChar(CP_UTF8, 0, buf, -1, wstr, 1024) <= 0) return;

			_surface->get_text_size(fonts[font_id], wstr, width, height);
		}

		inline void draw(e_font font_id, int x, int y, color p_color, DWORD flag, const char* fmt, ...)
		{
			if (!_surface || font_id < 0 || font_id >= max_fonts || fonts[font_id] == 0 || !fmt) return;
			char buf[1024] = { '\0' };
			va_list va_alist;
			va_start(va_alist, fmt);
			vsnprintf(buf, sizeof(buf), fmt, va_alist);
			va_end(va_alist);

			wchar_t wstr[1024] = {};
			int wchars_num = MultiByteToWideChar(CP_UTF8, 0, buf, -1, wstr, 1024);
			if (wchars_num <= 0) return;

			int p_x = x, p_y = y;

			if (flag != null)
			{
				int sx = 0, sy = 0; 
				_surface->get_text_size(fonts[font_id], wstr, sx, sy);
				if (flag & DT_CENTER) p_x -= sx / 2;
				if (flag & DT_VCENTER) p_y -= sy / 2;
				if (flag & DT_RIGHT)  p_x -= sx;
				if (flag & DT_BOTTOM) p_y -= sy;
			}

			_surface->set_text_color(p_color.r, p_color.g, p_color.b, p_color.a);
			_surface->set_font(fonts[font_id]);
			_surface->set_text_pos(p_x, p_y);
			_surface->print_text(wstr, wcslen(wstr));
		}
	}

	namespace prim
	{
		inline void filled_box(int x, int y, int x1, int y1, color p_color)
		{
			if (!_surface) return;
			_surface->set_color(p_color.r, p_color.g, p_color.b, p_color.a);
			_surface->filled_rect(x, y, x1, y1);
		}

		inline void bordered_box(int x, int y, int x1, int y1, color p_color)
		{
			if (!_surface) return;
			_surface->set_color(p_color.r, p_color.g, p_color.b, p_color.a);
			_surface->outlined_rect(x, y, x1, y1);
		}

		inline void line(int x, int y, int x1, int y1, color p_color)
		{
			if (!_surface) return;
			_surface->set_color(p_color.r, p_color.g, p_color.b, p_color.a);
			_surface->line(x, y, x1, y1);
		}

		inline void polyline(int* px, int* py, int num, color p_color)
		{
			if (!_surface || !px || !py || num <= 0) return;
			_surface->set_color(p_color.r, p_color.g, p_color.b, p_color.a);
			_surface->polyline(px, py, num);
		}
	}
}