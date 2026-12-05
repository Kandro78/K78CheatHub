# Reads the running G1R process from outside (no injection): finds FNamePool and GUObjectArray in .data.
import ctypes, ctypes.wintypes as w, struct, sys, subprocess, json, os
k = ctypes.WinDLL("kernel32", use_last_error=True); ps = ctypes.WinDLL("psapi", use_last_error=True)
k.OpenProcess.restype = w.HANDLE
k.ReadProcessMemory.argtypes = [w.HANDLE, ctypes.c_uint64, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
ps.EnumProcessModules.argtypes = [w.HANDLE, ctypes.POINTER(ctypes.c_uint64), w.DWORD, ctypes.POINTER(w.DWORD)]
pid = int(sys.argv[1])
h = k.OpenProcess(0x0410, False, pid)
assert h, ctypes.get_last_error()
mods = (ctypes.c_uint64 * 1)(); need = w.DWORD()
assert ps.EnumProcessModules(h, mods, 8, ctypes.byref(need))
BASE = mods[0]

def rd(a, n):
    b = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
    if not k.ReadProcessMemory(h, a, b, n, ctypes.byref(got)) or got.value != n: return None
    return b.raw
def q(a):
    b = rd(a, 8); return struct.unpack("<Q", b)[0] if b else None
def d32(a):
    b = rd(a, 4); return struct.unpack("<i", b)[0] if b else None

hdr = rd(BASE, 0x1000); pe = struct.unpack_from("<I", hdr, 0x3c)[0]
stamp = struct.unpack_from("<I", hdr, pe + 8)[0]; size = struct.unpack_from("<I", hdr, pe + 24 + 56)[0]
nsec = struct.unpack_from("<H", hdr, pe + 6)[0]; o = pe + 24 + struct.unpack_from("<H", hdr, pe + 20)[0]
secs = {}
for i in range(nsec):
    name = hdr[o:o+8].rstrip(b"\0").decode(); vs, va = struct.unpack_from("<II", hdr, o + 8); secs[name] = (va, vs); o += 40
print("base %x stamp %08X size %X" % (BASE, stamp, size))
dva, dvs = secs[".data"]
data = b"".join(rd(BASE + dva + i, min(0x10000, dvs - i)) or b"\0" * min(0x10000, dvs - i) for i in range(0, dvs, 0x10000))
END = BASE + size
out = {"stamp": "%08X" % stamp, "size": size}

# FNamePool: Blocks[0] points at the entry "None" (2-byte header, then the text).
pool = None
for i in range(0, len(data) - 8, 8):
    p = struct.unpack_from("<Q", data, i)[0]
    if p < 0x10000 or p >> 47 or BASE <= p < END or p & 1: continue
    b = rd(p, 8)
    if b and b[2:6] == b"None":
        pool = dva + i - 0x10; print("name block0 ptr at .data rva %x -> pool rva %x, header %s" % (dva + i, pool, b[:2].hex())); break
out["pool"] = pool
blocks = {}
def name(idx):
    bi, off = idx >> 16, (idx & 0xFFFF) * 2
    if bi not in blocks:
        p = q(BASE + pool + 0x10 + bi * 8); blocks[bi] = rd(p, 0x20000) if p else None
    blk = blocks[bi]
    if not blk: return "?"
    hd = struct.unpack_from("<H", blk, off)[0]; ln = hd >> 6
    if hd & 1: return blk[off+2:off+2+ln*2].decode("utf-16le", "replace")
    return blk[off+2:off+2+ln].decode("latin1")
print("names 0..3:", [name(0)], "len of None hdr ok")

# GUObjectArray: a pointer to a chunk table whose first items point at objects with InternalIndex 0,1,2.
arr = None
for i in range(0, len(data) - 8, 8):
    p = struct.unpack_from("<Q", data, i)[0]
    if p < 0x10000 or p >> 47 or BASE <= p < END or p & 7: continue
    c = q(p)
    if not c or c < 0x10000 or c >> 47 or c & 7: continue
    for isz in (0x18, 0x20):
        ok = True
        for j in range(3):
            ob = q(c + j * isz)
            if not ob or d32(ob + 0xC) != j: ok = False; break
            vt = q(ob)
            if not vt or not (BASE <= vt < END): ok = False; break
        if ok: arr = (dva + i, isz); break
    if arr: break
print("ObjObjects.Objects at .data rva %x item size %x" % arr)
objs_rva, ISZ = arr
raw = rd(BASE + objs_rva, 0x20); print("ObjObjects raw", raw.hex())
Objects, Pre, MaxE, NumE, MaxC, NumC = struct.unpack("<QQiiii", raw)
print("max %d num %d maxchunks %d numchunks %d" % (MaxE, NumE, MaxC, NumC))
out.update(objects=objs_rva, item=ISZ)
CH = 0x10000
def obj(i):
    c = q(Objects + (i // CH) * 8)
    return q(c + (i % CH) * ISZ) if c else None
def oname(o):
    b = rd(o + 0x18, 8)
    if not b: return "?"
    i, n = struct.unpack("<Ii", b); s = name(i)
    return s if n == 0 else "%s_%d" % (s, n - 1)
def cls(o): return q(o + 0x10)
def full(o):
    parts = []
    while o:
        parts.append(oname(o)); o = q(o + 0x20)
    return ".".join(reversed(parts))

want = sys.argv[2:] or ["CheatModeHelper"]
vtables = {}
found = {}
count = 0
for i in range(NumE):
    o = obj(i)
    if not o: continue
    count += 1
    b = rd(o, 0x28)
    if not b: continue
    vt, fl, ii, c, ni, nn, outer = struct.unpack("<QIiQIiQ", b)
    n = name(ni)
    for wnt in want:
        if wnt.lower() in n.lower():
            found.setdefault(wnt, []).append((i, o, n, oname(c) if c else "?", full(outer) if outer else ""))
print("objects alive", count)
for wnt, l in found.items():
    print("==", wnt, len(l))
    for i, o, n, cn, ou in l[:60]: print("  #%d %x %s  (%s)  in %s" % (i, o, n, cn, ou))
json.dump(out, open(os.path.join(os.path.dirname(__file__), "g1r_ext.json"), "w"))
