#pragma once
#include <string>
#include <vector>
#include <algorithm>
#ifdef _WIN32
#include <windows.h>
#endif

// ===== Pack system (an toàn, không đụng entity/string table) =====
// Mỗi pack là 1 thư mục trong scripts/models/<ten_pack>/ chứa models/ + materials/ (+ sound/ tuỳ chọn)
// theo ĐÚNG đường dẫn vanilla mà server precache (vd: models/player/t_phoenix.mdl, models/weapons/v_ak47.mdl...).
// Khi bật: file gốc trong cstrike/ được backup sang cstrike/_obsidian_backup/ rồi copy file pack đè lên.
// Khi tắt / chọn Default: restore toàn bộ file gốc từ backup.
namespace ModelMgr
{
	struct PackEntry
	{
		std::string name;       // tên hiển thị = tên thư mục
		std::string source_dir; // scripts\models\<name>
	};

	inline std::vector<PackEntry> packs;

#ifdef _WIN32
	inline std::string exe_dir()
	{
		char buf[MAX_PATH] = { 0 };
		HMODULE hm = nullptr;
		if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&exe_dir, &hm) && hm)
		{
			if (GetModuleFileNameA(hm, buf, MAX_PATH))
			{
				std::string p(buf);
				size_t pos = p.find_last_of("\\/");
				if (pos != std::string::npos) return p.substr(0, pos + 1);
			}
		}
		return "";
	}

	inline bool dir_exists(const std::string& p)
	{
		DWORD a = GetFileAttributesA(p.c_str());
		return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
	}

	inline bool file_exists(const std::string& p)
	{
		DWORD a = GetFileAttributesA(p.c_str());
		return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0;
	}

	inline void create_dirs(const std::string& path)
	{
		for (size_t i = 1; i < path.size(); i++)
		{
			if (path[i] == '\\' || path[i] == '/')
			{
				if (i > 2) CreateDirectoryA(path.substr(0, i).c_str(), NULL);
			}
		}
		CreateDirectoryA(path.c_str(), NULL);
	}

	inline void collect_files(const std::string& base, const std::string& rel, std::vector<std::pair<std::string, std::string>>& out)
	{
		std::string dir = rel.empty() ? base : (base + "\\" + rel);
		std::string spec = dir + "\\*";
		WIN32_FIND_DATAA fd;
		HANDLE h = FindFirstFileA(spec.c_str(), &fd);
		if (h == INVALID_HANDLE_VALUE) return;
		do
		{
			if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
			std::string r = rel.empty() ? std::string(fd.cFileName) : (rel + "\\" + fd.cFileName);
			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				collect_files(base, r, out);
			else
				out.push_back({ base + "\\" + r, r });
		} while (FindNextFileA(h, &fd));
		FindClose(h);
	}

	inline void delete_tree(const std::string& dir)
	{
		std::string spec = dir + "\\*";
		WIN32_FIND_DATAA fd;
		HANDLE h = FindFirstFileA(spec.c_str(), &fd);
		if (h != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
				std::string p = dir + "\\" + fd.cFileName;
				if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				{
					delete_tree(p);
					RemoveDirectoryA(p.c_str());
				}
				else
				{
					SetFileAttributesA(p.c_str(), FILE_ATTRIBUTE_NORMAL);
					DeleteFileA(p.c_str());
				}
			} while (FindNextFileA(h, &fd));
			FindClose(h);
		}
		RemoveDirectoryA(dir.c_str());
	}

	inline const char* backup_dir() { return "cstrike\\_obsidian_backup"; }
	inline const char* manifest_path() { return "cstrike\\_obsidian_backup\\manifest.txt"; }
	inline const char* applied_path() { return "cstrike\\_obsidian_backup\\applied.txt"; }

	// Quét các thư mục con trong scripts/models/ (cạnh exe hoặc thư mục làm việc)
	inline void scan_packs(bool force = false)
	{
		static bool scanned = false;
		if (scanned && !force) return;
		scanned = true;
		packs.clear();

		std::string exe = exe_dir();
		std::vector<std::string> roots = {
			exe + "scripts\\models",
			exe + "assets\\models",
			exe + "..\\scripts\\models",
			exe + "..\\assets\\models",
			std::string("scripts\\models"),
			std::string("assets\\models"),
			std::string("..\\scripts\\models"),
			std::string("..\\assets\\models")
		};
		for (const auto& root : roots)
		{
			if (!dir_exists(root)) continue;
			std::string spec = root + "\\*";
			WIN32_FIND_DATAA fd;
			HANDLE h = FindFirstFileA(spec.c_str(), &fd);
			if (h == INVALID_HANDLE_VALUE) continue;
			do
			{
				if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
				if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
				std::string dir = root + "\\" + fd.cFileName;
				if (!dir_exists(dir + "\\models") && !dir_exists(dir + "\\materials")) continue;
				bool dup = false;
				for (const auto& p : packs) if (p.name == fd.cFileName) { dup = true; break; }
				if (!dup) packs.push_back({ fd.cFileName, dir });
			} while (FindNextFileA(h, &fd));
			FindClose(h);
			if (!packs.empty()) break;
		}
		std::sort(packs.begin(), packs.end(), [](const PackEntry& a, const PackEntry& b) { return a.name < b.name; });
	}

	inline void restore_vanilla()
	{
		FILE* f = fopen(manifest_path(), "r");
		if (f)
		{
			char line[1024];
			while (fgets(line, sizeof(line), f))
			{
				size_t len = strlen(line);
				while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
				if (len < 4 || line[1] != '\t') continue;
				const char kind = line[0];
				const std::string rel = line + 2;
				const std::string dest = std::string("cstrike\\") + rel;
				if (kind == 'B')
				{
					const std::string bak = std::string(backup_dir()) + "\\" + rel;
					if (file_exists(bak))
					{
						create_dirs(dest);
						SetFileAttributesA(dest.c_str(), FILE_ATTRIBUTE_NORMAL);
						if (!CopyFileA(bak.c_str(), dest.c_str(), FALSE) || GetLastError() == ERROR_SHARING_VIOLATION)
						{
							// File đang bị game giữ: thử xoá dest rồi copy lại (MoveFileEx sẽ ghi đè khi khởi động)
							DeleteFileA(dest.c_str());
							CopyFileA(bak.c_str(), dest.c_str(), FALSE);
						}
					}
				}
				else if (kind == 'A')
				{
					SetFileAttributesA(dest.c_str(), FILE_ATTRIBUTE_NORMAL);
					DeleteFileA(dest.c_str());
				}
			}
			fclose(f);
		}
		delete_tree(backup_dir());
	}

	inline bool apply_pack(int pack_index, std::string* log_out = nullptr)
	{
		restore_vanilla();
		if (pack_index <= 0) return true;
		scan_packs();
		if (pack_index > (int)packs.size()) return false;

		const std::string base = packs[pack_index - 1].source_dir;
		std::vector<std::pair<std::string, std::string>> files;
		collect_files(base, "models", files);
		collect_files(base, "materials", files);
		collect_files(base, "sound", files);
		if (files.empty()) return false;

		std::string manifest;
		for (const auto& f : files)
		{
			const std::string& src = f.first;
			const std::string& rel = f.second;
			const std::string dest = std::string("cstrike\\") + rel;
			const std::string bak = std::string(backup_dir()) + "\\" + rel;
			if (!file_exists(bak))
			{
				if (file_exists(dest))
				{
					create_dirs(bak);
					if (!CopyFileA(dest.c_str(), bak.c_str(), TRUE))
						continue; // không backup được thì không ghi đè file gốc
					manifest += "B\t" + rel + "\n";
				}
				else
				{
					manifest += "A\t" + rel + "\n";
				}
			}
			create_dirs(dest);
			SetFileAttributesA(dest.c_str(), FILE_ATTRIBUTE_NORMAL);
			CopyFileA(src.c_str(), dest.c_str(), FALSE);
		}
		create_dirs(backup_dir());
		FILE* mf = fopen(manifest_path(), "w");
		if (mf)
		{
			fputs(manifest.c_str(), mf);
			fclose(mf);
		}
		FILE* af = fopen(applied_path(), "w");
		if (af)
		{
			fputs(packs[pack_index - 1].name.c_str(), af);
			fclose(af);
		}
		if (log_out) *log_out = manifest;
		return true;
	}
#else
	inline void scan_packs(bool = false) {}
	inline void restore_vanilla() {}
	inline bool apply_pack(int, std::string* = nullptr) { return false; }
#endif
}
