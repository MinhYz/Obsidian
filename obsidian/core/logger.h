#pragma once
#include "precompiled.h"
#include "types.h"
#include "color.h"
//#define DEBUG_LOG

inline std::ofstream myfile;

// TODO: ñäåëàòü ýòî äåðüìî þçàáåëüíûì
namespace console
{
	// òèï êîíñîëè
	enum console_type : int
	{
		window,
		con_menu
	};
	inline int type = window;

	// öâåòà // TODO: äîáàâèòü àäàïòàöèþ öâåòîâ ïîä ingame êîíñîëü
	#define darkgreen 2
	#define darkred 12
	#define darkwhite 7
	#define green 10
	#define red 4
	const int defcolor = 11;

	struct console_line
	{
		console_line(string text, color ccolor)
		{
			this->text = text;
			this->ccolor = ccolor;
		}
		
		string text;
		color ccolor;
	};

	inline string cur_text = str("no text");
	inline color cur_color;
	inline deque<console_line> lines;

	inline handle hconsole = nullptr, herror = nullptr;

	inline void set_color(int color = -1)
	{
		if (color == -1)
		{
			SetConsoleTextAttribute(hconsole, defcolor);
		}
		else
		{
			SetConsoleTextAttribute(hconsole, color);
		}
	}

	inline void write(string text, int color = -1)
	{
		set_color(color);
		cout << text << endl;
		myfile << text << endl;
	}

	inline void write_hex(string text, DWORD val, int color = -1)
	{
		set_color(color);
		cout << text << " : " << "0x" << std::hex << val << std::dec << endl;
		myfile << text << " : " << "0x" << std::hex << val << std::dec << endl;
	}

	inline void add_line()
	{
		lines.push_back(console_line(cur_text, cur_color));
	}

	inline void write(string text, color ccolor, int ctype = con_menu)
	{
		cur_text = text;
		cur_color = ccolor;
		add_line();
	}

	inline void create(string name)
	{
		if (type == window)
		{
			AllocConsole();
			FILE* fp = nullptr;
			freopen_s(&fp, "CONIN$", "r", stdin);
			freopen_s(&fp, "CONOUT$", "w", stdout);
			freopen_s(&fp, "CONOUT$", "w", stderr);

			SetConsoleTitleA(name.c_str()); // óñòàíîâêà èìåíè

			hconsole = GetStdHandle(STD_OUTPUT_HANDLE); // õåíäë ïîòîêà âûâîäà
			herror = GetStdHandle(STD_ERROR_HANDLE); // õåíäë ïîòîêà îøèáîê

			SetConsoleTextAttribute(hconsole, defcolor);
			SetConsoleTextAttribute(herror, red);

			write("obsidian injected\nconsole created");
		}
	}

	inline void remove()
	{
		if (hconsole == NULL || herror == NULL) return;

		console::write("removing console");
		FreeConsole();
		hconsole = nullptr;
		herror = nullptr;
	}
}