# usage: g1r_pipe.py <pid> [inject] msg | wait:<s> | until:<text>:<s> ...   (prints every line the module sends)
import sys, time, subprocess, os, ctypes, msvcrt
sys.stdout.reconfigure(encoding="utf-8", errors="replace"); sys.stderr = sys.stdout
allseen = []
pid = sys.argv[1]; rest = sys.argv[2:]
if rest and rest[0].startswith("@"): rest = [l.strip() for l in open(rest[0][1:]) if l.strip()]
sp = os.path.join(os.path.dirname(os.path.abspath(__file__)), "g1rprobe")
if rest and rest[0] == "inject":
    rest = rest[1:]
    mod = "G:/Modding stuff/Trainer App/src/Games/G1R/out/x64/G1R.Module.dll".replace("/", os.sep)
    with open(os.path.join(sp, "x64", "inject.txt"), "w", newline="\r\n") as c:
        c.write("\n".join([mod, "native", "trainer_start", "TrainerApp-" + pid]) + "\n")
    r = subprocess.run([os.path.join(sp, "Injector64.exe"), pid, os.path.join(sp, "x64", "Bootstrap.dll")], capture_output=True, text=True)
    print("injector", r.returncode, r.stdout.strip(), flush=True)
f = None
for i in range(40):
    try:
        f = open(os.sep * 2 + "." + os.sep + "pipe" + os.sep + "TrainerApp-" + pid, "r+b", buffering=0); break
    except OSError:
        time.sleep(0.5)
if not f:
    print("NO PIPE"); sys.exit(1)
k = ctypes.WinDLL("kernel32"); hnd = msvcrt.get_osfhandle(f.fileno()); buf = b""
NL = bytes([10])
last_state = ''
import json, re
def value_of(cid):
    m = re.search('"Id":"' + re.escape(cid) + '".*?"Value":(-?[0-9.]+)', last_state)
    return float(m.group(1)) if m else None

def pump(sec):
    global buf
    end = time.time() + sec; seen = []
    while time.time() < end:
        av = ctypes.c_ulong(0)
        if not k.PeekNamedPipe(ctypes.c_void_p(hnd), None, 0, None, ctypes.byref(av), None):
            print(time.strftime("%H:%M:%S"), "PIPE CLOSED", flush=True); sys.exit(2)
        if av.value:
            buf += f.read(av.value)
            while NL in buf:
                line, buf = buf.split(NL, 1); t = line.decode("utf-8", "replace").strip()
                if '"Type":"state"' in t:
                    global last_state
                    last_state = t
                    continue
                seen.append(t); allseen.append(t); print(time.strftime("%H:%M:%S"), "<-", t[:300], flush=True)
        else:
            time.sleep(0.1)
    return seen

picked = {}
def pump_quiet(sec):  # like pump, without printing; stops at the list answer
    global buf, last_state
    end = time.time() + sec; seen = []
    while time.time() < end:
        av = ctypes.c_ulong(0)
        if not k.PeekNamedPipe(ctypes.c_void_p(hnd), None, 0, None, ctypes.byref(av), None): print("PIPE CLOSED", flush=True); sys.exit(2)
        if not av.value: time.sleep(0.05); continue
        buf += f.read(av.value)
        while NL in buf:
            line, buf = buf.split(NL, 1); t = line.decode("utf-8", "replace").strip()
            if '"Type":"state"' in t: last_state = t; continue
            seen.append(t)
            if '"Type":"list"' in t or '"Type":"error"' in t: return seen
    return seen

pump(3)
for m in rest:
    if m.startswith("wait:"):
        pump(float(m[5:])); continue
    if m.startswith("until:"):
        w, t = m[6:].split(":"); end = time.time() + float(t); ok = any(w in x for x in allseen)
        while time.time() < end and not ok: ok = any(w in x for x in pump(1))
        print("until", w, "->", ok, flush=True); continue
    if m.startswith("bump:"):
        _, cid, d = m.split(":"); v = value_of(cid)
        print("bump", cid, "current", v, flush=True)
        if v is None: continue
        for nv in (v + float(d), v):
            msg = json.dumps({"Type": "set", "CheatId": cid, "Value": nv}, separators=(",", ":"))
            print(time.strftime("%H:%M:%S"), "->", msg, flush=True); f.write(msg.encode() + NL); pump(3)
            print("  now", value_of(cid), flush=True)
        continue
    if m.startswith("pick:"):  # pick:<list id>:<has|not|first>:<text>:<var>  keeps the key of the first matching entry
        _, cid, mode, text, var = m.split(":"); f.write(json.dumps({"Type": "list", "CheatId": cid, "Key": None}).encode() + NL)
        items = []
        for x in pump_quiet(6):
            if '"Type":"list"' in x: items = json.loads(x).get("Items") or []
        hit = [i for i in items if mode == "first" or (text in i) == (mode == "has")]
        picked[var] = hit[0].split(chr(9))[0] if hit else ""
        print("pick", cid, mode, text, "->", repr(hit[0]) if hit else "NONE", "of", len(items), flush=True); continue
    if m.startswith("find:"):  # find:<list id>:<var>  prints that key's entry now
        _, cid, var = m.split(":"); f.write(json.dumps({"Type": "list", "CheatId": cid, "Key": None}).encode() + NL)
        items = []
        for x in pump_quiet(6):
            if '"Type":"list"' in x: items = json.loads(x).get("Items") or []
        print("find", cid, picked.get(var), "->", [i for i in items if i.split(chr(9))[0] == picked.get(var)] or "GONE", "of", len(items), flush=True); continue
    for pk, pv in picked.items(): m = m.replace("{" + pk + "}", pv)
    if m.startswith("show:"):
        print("values", {c: value_of(c) for c in m[5:].split(",")}, "broken:", re.findall('"Id":"([^"]+)"[^{}]*?"Broken":true', last_state), flush=True); continue
    print(time.strftime("%H:%M:%S"), "->", m, flush=True); f.write(m.encode() + NL); pump(2)
pump(2)
