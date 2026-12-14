"""Builds src/TrainerApp/Lang/Maps/Skyrim Special Edition.json and copies relief JPEGs
from Skyrim Mod Sources/CheatMenu so K78 Cheat Hub's Interactive Map works offline too.
"""
import json
import pathlib
import re
import shutil
import struct
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
MOD = ROOT.parent / "Skyrim Mod Sources" / "CheatMenu"
GAME_DATA = pathlib.Path(r"G:\SteamLibrary\steamapps\common\Skyrim Special Edition\Data")

FILES = ["Skyrim.esm", "Update.esm", "Dawnguard.esm", "Dragonborn.esm"]
STR_PREFIX = ["skyrim", "update", "dawnguard", "dragonborn"]

COLL_LABELS = {
    0: "Stones of Barenziah",
    1: "Crimson Nirnroots",
    2: "Jiub's Opus Pages",
    3: "East Empire Strongboxes",
    4: "Black Books",
    5: "Standing Stones",
    6: "Word Walls",
    7: "Treasure Maps & Chests",
}


def load_bsa_strings(bsa_path: pathlib.Path) -> dict[str, dict[int, str]]:
    data = bsa_path.read_bytes()
    _, ver, folder_off, arch_flags, folder_cnt, file_cnt, _, _, _ = struct.unpack_from("<4sIIIIIIII", data, 0)
    assert ver == 105
    rec_size = 24  # hash(8), count(4), unk(4), offset(8)
    folders = []
    for i in range(folder_cnt):
        _, cnt, _, off = struct.unpack_from("<QIIQ", data, folder_off + i * rec_size)
        folders.append((cnt, off))
    pos = folder_off + folder_cnt * rec_size
    file_entries = []
    for cnt, _ in folders:
        name_len = data[pos]
        fname = data[pos + 1: pos + name_len].decode("latin1", "replace").lower().replace("\\", "/")
        pos += 1 + name_len
        for _ in range(cnt):
            _, size_flags, offset = struct.unpack_from("<QII", data, pos)
            pos += 16
            file_entries.append((fname, size_flags, offset))
    names = data[pos:].split(b"\x00")
    out: dict[str, dict[int, str]] = {}
    for idx, (folder, size_flags, offset) in enumerate(file_entries):
        name = names[idx].decode("latin1", "replace").lower()
        full = f"{folder}/{name}"
        if not full.startswith("strings/") or not full.endswith("_english.strings"):
            continue
        prefix = name.replace("_english.strings", "")
        raw_size = size_flags & 0x3FFFFFFF
        blob = data[offset: offset + raw_size]
        count, _ = struct.unpack_from("<II", blob, 0)
        table_base = 8 + count * 8
        table: dict[int, str] = {}
        for i in range(count):
            sid, soff = struct.unpack_from("<II", blob, 8 + i * 8)
            end = blob.find(b"\x00", table_base + soff)
            if end < 0:
                end = len(blob)
            table[sid] = blob[table_base + soff: end].decode("utf-8", "replace")
        out[prefix] = table
    return out


def parse_subs(buf: bytes):
    p = 0
    n = len(buf)
    ext = 0
    while p + 6 <= n:
        st = buf[p: p + 4]
        sz = struct.unpack_from("<H", buf, p + 4)[0]
        p += 6
        if st == b"XXXX" and sz == 4:
            ext = struct.unpack_from("<I", buf, p)[0]
            p += 4
            continue
        if ext:
            sz = ext
            ext = 0
        yield st, buf[p: p + sz]
        p += sz


def iter_records(path: pathlib.Path, want: set[bytes]):
    buf = path.read_bytes()
    n = len(buf)

    def walk(start: int, end: int, cur_wrld: int):
        p = start
        while p + 24 <= end:
            rt = buf[p: p + 4]
            if rt == b"GRUP":
                gsz, label, gtype = struct.unpack_from("<III", buf, p + 4)
                w = label if gtype == 1 else cur_wrld
                yield from walk(p + 24, p + gsz, w)
                p += gsz
            else:
                dsz, flags, fid = struct.unpack_from("<III", buf, p + 4)
                if rt in want and not (flags & 0x20):
                    raw = buf[p + 24: p + 24 + dsz]
                    if flags & 0x00040000:
                        raw = zlib.decompress(raw[4:])
                    yield rt, flags, fid, raw, cur_wrld
                p += 24 + dsz

    yield from walk(0, n, 0)


def resolve_fid(fid: int, masters: list[str], self_name: str) -> tuple[int, int]:
    idx = (fid >> 24) & 0xFF
    mname = masters[idx] if idx < len(masters) else self_name
    fidx = FILES.index(mname) if mname in FILES else 0
    return fidx, fid & 0x00FFFFFF


def read_full(sb: bytes, localized: bool, str_table: dict[int, str]) -> str:
    if localized and len(sb) == 4:
        return str_table.get(struct.unpack_from("<I", sb, 0)[0], "")
    return sb.rstrip(b"\x00").decode("utf-8", "replace")


def main():
    # 1. Copy JPEGs
    maps_dst = ROOT / "src" / "TrainerApp" / "Images" / "Maps" / "Skyrim Special Edition"
    maps_dst.mkdir(parents=True, exist_ok=True)
    for name in ("tamriel.jpg", "solstheim.jpg", "blackreach.jpg", "soulcairn.jpg", "forgottenvale.jpg", "sovngarde.jpg"):
        shutil.copy2(MOD / "tools" / "maps" / name, maps_dst / name)

    # 2. Parse worlds and collectibles from MapData.inl
    inl = (MOD / "src" / "MapData.inl").read_text(encoding="utf-8")
    worlds = []
    world_keys: dict[tuple[int, int], int] = {}
    for idx, m in enumerate(re.finditer(
        r'\{\s*"(\w+)",\s*"([^"]+)",\s*(\d+),\s*(0x[0-9A-Fa-f]+),\s*([-\d.]+)f,\s*([-\d.]+)f,\s*([-\d.]+)f,\s*([-\d.]+)f,\s*(\d+),\s*(\d+)\s*\}',
        inl,
    )):
        slug, name, fidx, fid, minx, maxx, miny, maxy, iw, ih = m.groups()
        worlds.append({
            "index": idx, "slug": slug, "name": name,
            "fileIdx": int(fidx), "formId": int(fid, 16),
            "minX": float(minx), "maxX": float(maxx), "minY": float(miny), "maxY": float(maxy),
            "w": int(iw), "h": int(ih),
        })
        world_keys[(int(fidx), int(fid, 16))] = idx

    def to_uv(widx: int, x: float, y: float) -> tuple[float, float]:
        w = worlds[widx]
        u = (x - w["minX"]) / max(1.0, w["maxX"] - w["minX"])
        v = (w["maxY"] - y) / max(1.0, w["maxY"] - w["minY"])
        return round(u, 5), round(v, 5)

    # 3. Read localized strings & forms for clean offline names
    strings = load_bsa_strings(GAME_DATA / "Skyrim - Interface.bsa")
    base_names: dict[tuple[int, int], str] = {}
    area_names: dict[tuple[int, int], str] = {}
    word_names: dict[tuple[int, int], str] = {}
    wrld_parents: dict[tuple[int, int], tuple[tuple[int, int] | None, tuple[float, float, float]]] = {}
    map_markers: dict[tuple[int, int], tuple[int, float, float, str]] = {}

    want = {b"TES4", b"WRLD", b"CELL", b"WOOP", b"BOOK", b"ACTI", b"CONT", b"MISC", b"FLORA", b"FLOR", b"REFR"}
    for fidx, fname in enumerate(FILES):
        stbl = strings.get(STR_PREFIX[fidx], {})
        masters: list[str] = []
        localized = False
        for rt, flags, fid, raw, grp_wrld in iter_records(GAME_DATA / fname, want):
            if rt == b"TES4":
                localized = bool(flags & 0x80)
                for st, sb in parse_subs(raw):
                    if st == b"MAST":
                        masters.append(sb.rstrip(b"\x00").decode("latin1", "replace"))
                continue
            rkey = resolve_fid(fid, masters, fname)
            if rt == b"WRLD":
                parent = None
                onam = (1.0, 0.0, 0.0)
                full = ""
                for st, sb in parse_subs(raw):
                    if st == b"FULL":
                        full = read_full(sb, localized, stbl)
                    elif st == b"WNAM" and len(sb) == 4:
                        parent = resolve_fid(struct.unpack_from("<I", sb, 0)[0], masters, fname)
                    elif st == b"ONAM" and len(sb) >= 12:
                        sc, ox, oy = struct.unpack_from("<fff", sb, 0)
                        onam = (1.0 if (sc == 0.0 and ox == 0.0 and oy == 0.0) else sc, ox, oy)
                if full:
                    area_names[rkey] = full
                prev_p, prev_o = wrld_parents.get(rkey, (None, (1.0, 0.0, 0.0)))
                wrld_parents[rkey] = (parent or prev_p, onam if parent else prev_o)
            elif rt == b"CELL":
                for st, sb in parse_subs(raw):
                    if st == b"FULL":
                        nm = read_full(sb, localized, stbl)
                        if nm:
                            area_names[rkey] = nm
            elif rt == b"WOOP":
                full = ""
                tnam = ""
                for st, sb in parse_subs(raw):
                    if st == b"FULL":
                        full = read_full(sb, localized, stbl)
                    elif st == b"TNAM":
                        tnam = read_full(sb, localized, stbl)
                if full:
                    word_names[rkey] = f"{full} ({tnam})" if tnam else full
            elif rt in (b"BOOK", b"ACTI", b"CONT", b"MISC", b"FLOR"):
                for st, sb in parse_subs(raw):
                    if st == b"FULL":
                        nm = read_full(sb, localized, stbl)
                        if nm:
                            base_names[rkey] = nm
            elif rt == b"REFR" and grp_wrld:
                is_marker = False
                mname = ""
                pos = None
                base_id = 0
                for st, sb in parse_subs(raw):
                    if st == b"NAME" and len(sb) == 4:
                        base_id = struct.unpack_from("<I", sb, 0)[0] & 0x00FFFFFF
                    elif st == b"FNAM":
                        is_marker = True
                    elif st == b"FULL":
                        mname = read_full(sb, localized, stbl)
                    elif st == b"DATA" and len(sb) >= 12:
                        pos = struct.unpack_from("<fff", sb, 0)
                if (is_marker or base_id == 0x10) and mname and pos and not (flags & 0x800):
                    wk = resolve_fid(grp_wrld, masters, fname)
                    x, y = pos[0], pos[1]
                    for _ in range(4):
                        if wk in world_keys:
                            widx = world_keys[wk]
                            u, v = to_uv(widx, x, y)
                            if 0.0 <= u <= 1.0 and 0.0 <= v <= 1.0:
                                map_markers[rkey] = (widx, u, v, mname)
                            break
                        pinfo = wrld_parents.get(wk)
                        if not pinfo or not pinfo[0] or pinfo[1][0] < 0.0:
                            break
                        sc, ox, oy = pinfo[1]
                        x = x * sc + ox
                        y = y * sc + oy
                        wk = pinfo[0]

    # 4. Build offline pins per world: [[id, layer, color, u, v, name, sub], ...]
    pins_by_world: list[list] = [[] for _ in worlds]
    for idx, (_, (widx, u, v, mname)) in enumerate(sorted(map_markers.items(), key=lambda kv: kv[1][3])):
        pins_by_world[widx].append([1000000 + idx, 0, 0xE6EDF3, u, v, mname, "Map Location"])

    coll_section = inl.split("kStaticCollectibles")[1]
    for idx, m in enumerate(re.finditer(
        r"\{\s*(\d+),\s*(\d+),\s*(0x[0-9A-Fa-f]+),\s*(\d+),\s*(0x[0-9A-Fa-f]+),\s*(\d+),\s*(0x[0-9A-Fa-f]+),\s*(true|false),\s*([-\d.]+)f,\s*([-\d.]+)f,\s*([-\d.]+)f,\s*(\d+),\s*([-\d.]+)f,\s*([-\d.]+)f,\s*(\d+),\s*(0x[0-9A-Fa-f]+)\s*\}",
        coll_section,
    )):
        kind = int(m.group(1))
        bkey = (int(m.group(4)), int(m.group(5), 16))
        akey = (int(m.group(6)), int(m.group(7), 16))
        widx = int(m.group(12))
        mx, my = float(m.group(13)), float(m.group(14))
        wkey = (int(m.group(15)), int(m.group(16), 16))
        if widx < 0 or widx >= len(worlds):
            continue
        u, v = to_uv(widx, mx, my)
        if not (0.0 <= u <= 1.0 and 0.0 <= v <= 1.0):
            continue
        cat = COLL_LABELS.get(kind, "Collectible")
        name = word_names.get(wkey, "") if kind == 6 and wkey[1] else base_names.get(bkey, "")
        if not name:
            name = cat.rstrip("s")
        loc = area_names.get(akey, worlds[widx]["name"])
        sub = f"{cat} ({loc})" if loc and loc != name else cat
        pins_by_world[widx].append([2000000 + idx, 1, 0xF59E0B, u, v, name, sub])

    out_doc = {
        "worlds": [{"index": w["index"], "slug": w["slug"], "name": w["name"], "w": w["w"], "h": w["h"]} for w in worlds],
        "pins": pins_by_world,
    }
    out_file = ROOT / "src" / "TrainerApp" / "Lang" / "Maps" / "Skyrim Special Edition.json"
    out_file.parent.mkdir(parents=True, exist_ok=True)
    out_file.write_text(json.dumps(out_doc, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
    print("wrote", out_file, "worlds:", [(w["name"], len(pins_by_world[w["index"]])) for w in worlds])


if __name__ == "__main__":
    main()
