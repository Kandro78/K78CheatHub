import ctypes, ctypes.wintypes as w, struct, sys
k = ctypes.WinDLL("kernel32", use_last_error=True); ps = ctypes.WinDLL("psapi", use_last_error=True)
k.OpenProcess.restype = w.HANDLE
k.ReadProcessMemory.argtypes = [w.HANDLE, ctypes.c_uint64, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
ps.EnumProcessModules.argtypes = [w.HANDLE, ctypes.POINTER(ctypes.c_uint64), w.DWORD, ctypes.POINTER(w.DWORD)]
import subprocess
pid = int(subprocess.check_output('powershell -NoProfile -Command "(Get-Process G1R-Win64-Shipping | ? MainWindowTitle | select -First 1).Id"', shell=True))
h = k.OpenProcess(0x0410, False, pid)
mods = (ctypes.c_uint64 * 1)(); need = w.DWORD(); ps.EnumProcessModules(h, mods, 8, ctypes.byref(need)); BASE = mods[0]
SIZE = 0xAB19000; END = BASE + SIZE
def rd(a, n):
    b = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
    if not k.ReadProcessMemory(h, a, b, n, ctypes.byref(got)) or got.value != n: return None
    return b.raw
def q(a):
    b = rd(a, 8); return struct.unpack("<Q", b)[0] if b else None
POOL = 0x9dffd80; OBJS = 0x9eb6bd0; ISZ = 0x18
blocks = {}
def name(idx):
    bi, off = idx >> 16, (idx & 0xFFFF) * 2
    if bi not in blocks:
        p = q(BASE + POOL + 0x10 + bi * 8); blocks[bi] = rd(p, 0x20000) if p else None
    blk = blocks[bi]
    if not blk: return "?"
    hd = struct.unpack_from("<H", blk, off)[0]; ln = hd >> 6
    if hd & 1: return blk[off+2:off+2+ln*2].decode("utf-16le", "replace")
    return blk[off+2:off+2+ln].decode("latin1")
def fname(a):
    b = rd(a, 8)
    if not b: return "?"
    i, n = struct.unpack("<Ii", b); s = name(i)
    return s if n == 0 else "%s_%d" % (s, n - 1)
Objects, Pre, MaxE, NumE, MaxC, NumC = struct.unpack("<QQiiii", rd(BASE + OBJS, 0x20))
chunks = {}
def all_objs():
    for ci in range(NumC):
        c = q(Objects + ci * 8); n = min(0x10000, NumE - ci * 0x10000)
        blk = rd(c, n * ISZ)
        for j in range(n):
            o = struct.unpack_from("<Q", blk, j * ISZ)[0]
            if o: yield o
def oname(o): return fname(o + 0x18)
def cls(o): return q(o + 0x10)
def outer(o): return q(o + 0x20)
def full(o):
    parts = []
    while o: parts.append(oname(o)); o = outer(o)
    return ".".join(reversed(parts))
def isobj(p):
    if not p or p < 0x10000 or p >> 47 or p & 7: return False
    vt = q(p); return bool(vt and BASE <= vt < END)
def dump(a, n):
    b = rd(a, n)
    for i in range(0, n, 8):
        v = struct.unpack_from("<Q", b, i)[0]; note = ""
        if BASE <= v < END: note = "exe+%x" % (v - BASE)
        elif isobj(v): note = "obj? " + oname(v)
        print("  +%03x %016x %s" % (i, v, note))
def props(st):
    p = q(st + 0x50); r = []
    while p:
        b = rd(p, 0x48)
        if not b: break
        fc = struct.unpack_from("<Q", b, 8)[0]
        dim, es, pf = struct.unpack_from("<iiQ", b, 0x30); off = struct.unpack_from("<i", b, 0x44)[0]
        r.append((fname(p + 0x20), fname(fc), off, es, pf)); p = struct.unpack_from("<Q", b, 0x18)[0]
    return r
def sig(fn):
    b = rd(fn + 0xB0, 0x30); fl, npar, psz, ret = struct.unpack_from("<IBHH", b[:9] + b"\0" * 8) if False else (struct.unpack_from("<I", b)[0], b[4], struct.unpack_from("<H", b, 6)[0], struct.unpack_from("<H", b, 8)[0])
    func = struct.unpack_from("<Q", b, 0x28)[0]
    ps = ", ".join("%s %s@%x%s" % (c.replace("Property", ""), n, o, "[ret]" if f & 0x400 else ("[out]" if f & 0x100 else "")) for n, c, o, e, f in props(fn))
    return "%s(%s) flags %08x size %x func exe+%x" % (oname(fn), ps, fl, psz, func - BASE if BASE <= func < END else func)
def supers(c):
    r = []
    while c: r.append(oname(c)); c = q(c + 0x40)
    return r
