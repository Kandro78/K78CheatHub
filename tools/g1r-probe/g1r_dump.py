from g1r_lib import *
import collections
objs = list(all_objs())
head = {}
for o in objs:
    b = rd(o, 0x28)
    if b: head[o] = struct.unpack("<QIiQIiQ", b)
cname = {}
def cn(c):
    if c not in cname: cname[c] = oname(c) if c else "?"
    return cname[c]
nf = nc = 0
with open("g1r_funcs.txt", "w", encoding="utf-8") as f, open("g1r_classes.txt", "w", encoding="utf-8") as g:
    for o, (vt, fl, ii, c, ni, nn, ou) in head.items():
        k = cn(c)
        if "Function" in k and ou:
            try: f.write("%s :: %s  [%s]\n" % (oname(ou), sig(o), k)); nf += 1
            except Exception as e: f.write("%s :: %s ERR %s\n" % (oname(ou), name(ni), e))
        elif k in ("Class", "ASClass"):
            g.write("%s < %s  [%s] props: %s\n" % (name(ni), " < ".join(supers(o)[1:4]), k, "; ".join("%s %s@%x" % (pc.replace("Property",""), pn, po) for pn, pc, po, pe, pf in props(o)[:60]))); nc += 1
print("functions", nf, "classes", nc)
