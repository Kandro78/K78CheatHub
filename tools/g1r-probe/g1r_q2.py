from g1r_lib import *
import collections, sys
objs = list(all_objs()); print(len(objs))
info = {}
for o in objs:
    b = rd(o, 0x28)
    vt, fl, ii, c, ni, nn, ou = struct.unpack("<QIiQIiQ", b); info[o] = (c, ni, nn, ou, vt)
cn = collections.Counter(oname(c) for c, *_ in info.values())
print("top classes:", cn.most_common(25))
print("class kinds:", [(k, v) for k, v in cn.items() if "Class" in k or "Function" in k or "Angel" in k or k.startswith("AS")])
for o, (c, ni, nn, ou, vt) in info.items():
    if oname(c) == "Function" and oname(ou) in sys.argv[1:]: print(" ", oname(ou), "::", sig(o))
# classes deriving from CheatCommandBase
n = 0
for o, (c, ni, nn, ou, vt) in info.items():
    if "Class" in oname(c):
        s = supers(o)
        if "CheatCommandBase" in s[1:]:
            n += 1
            if n <= 200: print("cmd", s[0], "<", s[1], "| class kind", oname(c), "| outer", full(ou))
print("commands", n)
for o, (c, ni, nn, ou, vt) in info.items():
    nm = name(ni)
    if nm in ("CMMenu", "CMBridge", "CMPagePlayer") or nm.startswith("Default__CMB"): print("mod obj", nm, "class", oname(c), "outer", full(ou), "vt exe+%x" % (vt - BASE))
