#!/usr/bin/env python3
"""
GameBanana CS:S model/skin helper.

API: https://gamebanana.com/apiv11  (Counter-Strike: Source game id = 2)

Commands:
  search "<query>" [--limit N]          Tìm mod CS:S (model/skin/knife/gun/player...)
  info <mod_id|url>                     Xem thông tin + danh sách file tải
  install <mod_id|url> [--pack NAME]    Tải + giải nén + chuẩn hoá vào scripts/models/<pack>/
          [--file N] [--slot SLOT]      --slot: đổi tên model player thành slot vanilla (vd t_phoenix, ct_urban)
  list                                  Liệt kê các pack đang có trong scripts/models/

Ví dụ:
  python3 scripts/gamebanana.py search "knife"
  python3 scripts/gamebanana.py install 212356 --pack knife_elemental
  python3 scripts/gamebanana.py install https://gamebanana.com/mods/432376 --pack vanessa --slot t_phoenix
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.parse
import urllib.request
import zipfile

GAME_ID = 2
API = "https://gamebanana.com/apiv11"
UA = "Mozilla/5.0 (ObsidianCS-helper)"


def http_get(url, binary=False, timeout=60):
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        data = r.read()
    return data if binary else data.decode("utf-8", errors="replace")


def http_json(url):
    return json.loads(http_get(url))


def parse_mod_id(arg):
    m = re.search(r"(\d+)", str(arg))
    if not m:
        raise SystemExit(f"Không đọc được mod id từ: {arg}")
    return int(m.group(1))


def script_models_dir():
    here = os.path.dirname(os.path.abspath(__file__))
    return os.path.join(here, "models")


def cmd_search(args):
    q = urllib.parse.quote(args.query)
    url = f"{API}/Util/Search/Results?_sSearchString={q}&_nPage=1&_idGameRow={GAME_ID}&_sModelName=Mod&_sSort=default"
    d = http_json(url)
    recs = d.get("_aRecords", [])[: args.limit]
    if not recs:
        print("Không tìm thấy kết quả.")
        return
    for r in recs:
        sub = (r.get("_aSubCategory") or {}).get("_sName", "?")
        print(f"{r.get('_idRow'):>7} | {r.get('_sName', '')[:48]:<48} | {sub:<16} | like {r.get('_nLikeCount')} | {r.get('_sProfileUrl')}")


def cmd_info(args):
    mid = parse_mod_id(args.mod)
    d = http_json(f"{API}/Mod/{mid}/ProfilePage")
    cat = (d.get("_aCategory") or {}).get("_sName", "?")
    print(f"[{mid}] {d.get('_sName')}  ({cat})")
    print(f"URL: {d.get('_sProfileUrl')}")
    print(f"Likes: {d.get('_nLikeCount')} | Downloads: {d.get('_nDownloadCount')}")
    desc = re.sub(r"<[^>]+>", "", d.get("_sText") or "").replace("\n", " ")
    if desc.strip():
        print("Desc:", desc.strip()[:300])
    print("Files:")
    for i, f in enumerate(d.get("_aFiles") or []):
        print(f"  [{i}] {f.get('_sFile')}  ({f.get('_nFilesize', 0)} bytes)  {f.get('_sDownloadUrl')}")


def extract_archive(path, outdir):
    low = path.lower()
    if low.endswith(".zip") or zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as z:
            z.extractall(outdir)
        return True
    if low.endswith(".rar") or low.endswith(".7z"):
        for tool in (["bsdtar", "-xf", path, "-C", outdir], ["7z", "x", "-y", f"-o{outdir}", path], ["unrar", "x", "-o+", path, outdir + "/"]):
            if shutil.which(tool[0]):
                if subprocess.run(tool, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0:
                    return True
        print("  [!] Không giải nén được .rar/.7z (cài bsdtar/7z/unrar).")
        return False
    return False


def cmd_install(args):
    mid = parse_mod_id(args.mod)
    d = http_json(f"{API}/Mod/{mid}/ProfilePage")
    files = d.get("_aFiles") or []
    if not files:
        raise SystemExit("Mod không có file tải.")
    fi = args.file if args.file is not None else 0
    if fi < 0 or fi >= len(files):
        raise SystemExit(f"--file {fi} ngoài phạm vi (0..{len(files) - 1})")
    f = files[fi]
    dl_url = f.get("_sDownloadUrl")
    fname = f.get("_sFile") or f"mod_{mid}.zip"
    pack = args.pack or re.sub(r"[^a-zA-Z0-9_]+", "_", d.get("_sName", f"mod_{mid}")).strip("_").lower()
    pack_dir = os.path.join(script_models_dir(), pack)
    if os.path.isdir(pack_dir) and not args.force:
        raise SystemExit(f"Pack '{pack}' đã tồn tại: {pack_dir} (dùng --force để ghi đè)")

    tmp = tempfile.mkdtemp(prefix="gb_")
    try:
        arc = os.path.join(tmp, fname)
        print(f"Tải {fname} từ {dl_url} ...")
        with open(arc, "wb") as fp:
            fp.write(http_get(dl_url, binary=True, timeout=180))
        ex = os.path.join(tmp, "x")
        os.makedirs(ex, exist_ok=True)
        if not extract_archive(arc, ex):
            raise SystemExit("Không giải nén được archive.")
        # Nếu bên trong còn nested archive (zip/rar) thì giải nén tiếp 1 cấp
        for root, _, fs in os.walk(ex):
            for fn in fs:
                if fn.lower().endswith((".zip", ".rar", ".7z")):
                    sub = os.path.join(root, os.path.splitext(fn)[0] + "_x")
                    os.makedirs(sub, exist_ok=True)
                    if extract_archive(os.path.join(root, fn), sub):
                        print("  nested:", fn)

        # Gom mọi thư mục models/ materials/ sound/ tìm được
        collected = []  # (abs_file, rel_path_from_models_dir)
        seen = set()
        for root, dirs, fs in os.walk(ex):
            base = os.path.basename(root).lower()
            if base in ("models", "materials", "sound"):
                # Bỏ qua nếu thư mục cha cũng là 1 trong 3 (tránh lặp)
                parent = os.path.basename(os.path.dirname(root)).lower()
                if parent in ("models", "materials", "sound"):
                    continue
                for r2, _, f2 in os.walk(root):
                    for fn in f2:
                        src = os.path.join(r2, fn)
                        relfromroot = os.path.relpath(src, os.path.dirname(root))  # base/...
                        rel = os.path.join(base, os.path.relpath(src, root))
                        key = rel.replace("\\", "/").lower()
                        if key in seen:
                            continue
                        seen.add(key)
                        collected.append((src, rel))

        if not collected:
            raise SystemExit("Không tìm thấy models/ materials/ sound/ trong archive.")

        # --slot: đổi tên file model player thành slot vanilla (vd t_phoenix)
        def map_rel(rel):
            if not args.slot:
                return rel
            norm = rel.replace("\\", "/")
            m = re.match(r"models/player/(?:.+/)?([^/]+)\.(mdl|vvd|vtx|phy|vtx32)$", norm, re.I)
            if m:
                ext = m.group(2).lower()
                if ext == "vtx":
                    ext = "dx90.vtx"  # hiếm; archive chuẩn thường đã có dx80/dx90
                return f"models/player/{args.slot}.{ext}"
            m = re.match(r"models/player/(?:.+/)?([^/]+)\.(dx80\.vtx|dx90\.vtx|sw\.vtx)$", norm, re.I)
            if m:
                return f"models/player/{args.slot}.{m.group(2).lower()}"
            return rel

        if os.path.isdir(pack_dir):
            shutil.rmtree(pack_dir)
        total = 0
        for src, rel in collected:
            # Bỏ file rác không cần cho game
            low = rel.lower()
            if any(low.endswith(x) for x in (".smd", ".qc", ".jpg", ".jpeg", ".png", ".txt", ".md", ".cache", ".bz2")):
                continue
            rel2 = map_rel(rel)
            dst = os.path.join(pack_dir, rel2)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copyfile(src, dst)
            total += 1
            print("  +", rel2.replace("\\", "/"))
        print(f"[OK] Pack '{pack}' -> {pack_dir} ({total} file). Chọn pack này trong menu Models (hoặc chép vào cstrike/ thủ công).")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def cmd_list(args):
    d = script_models_dir()
    if not os.path.isdir(d):
        print("Chưa có scripts/models")
        return
    for name in sorted(os.listdir(d)):
        p = os.path.join(d, name)
        if os.path.isdir(p) and (os.path.isdir(os.path.join(p, "models")) or os.path.isdir(os.path.join(p, "materials"))):
            files = sum(len(fs) for _, _, fs in os.walk(p))
            print(f"  {name:<24} ({files} files)")


def main():
    ap = argparse.ArgumentParser(description="GameBanana CS:S model pack helper")
    sub = ap.add_subparsers(dest="cmd", required=True)

    s = sub.add_parser("search")
    s.add_argument("query")
    s.add_argument("--limit", type=int, default=15)
    s.set_defaults(fn=cmd_search)

    i = sub.add_parser("info")
    i.add_argument("mod")
    i.set_defaults(fn=cmd_info)

    ins = sub.add_parser("install")
    ins.add_argument("mod")
    ins.add_argument("--pack", default=None)
    ins.add_argument("--file", type=int, default=None)
    ins.add_argument("--slot", default=None, help="đổi tên model player sang slot vanilla (vd t_phoenix, ct_urban)")
    ins.add_argument("--force", action="store_true")
    ins.set_defaults(fn=cmd_install)

    l = sub.add_parser("list")
    l.set_defaults(fn=cmd_list)

    args = ap.parse_args()
    args.fn(args)


if __name__ == "__main__":
    main()
