# names for module+0xrva: the nearest symbol of nm, or of the export table
import re, subprocess, sys, bisect, os
root, log = sys.argv[1], open(sys.argv[2]).read().splitlines()
tab = {}
def load(m):
    f = os.path.join(root, m)
    if m in tab: return tab[m]
    t = []
    if os.path.exists(f):
        d = subprocess.run(["objdump", "-p", f], capture_output=True, text=True, errors="replace").stdout
        base = int(re.search(r"ImageBase\s+([0-9a-f]+)", d).group(1), 16)
        r = subprocess.run(["nm", "-C", f], capture_output=True, text=True, errors="replace").stdout
        for l in r.splitlines():
            q = re.match(r"([0-9a-f]+) [tTwW] (.*)", l)
            if q: t.append((int(q.group(1), 16) - base, q.group(2)))
        if len(t) < 50:
            names = {}; addr = {}
            for l in d.splitlines():
                q = re.match(r"\s*\[\s*(\d+)\] \+base\[\s*\d+\]\s+([0-9a-f]+) (.*)", l)
                if not q: continue
                if "Export RVA" in l: addr[int(q.group(1))] = int(q.group(2), 16)
                else: names[int(q.group(1))] = l.split()[-1]
            t = [(a, names.get(i, "#%d" % i)) for i, a in addr.items()]
        t.sort()
    print("--", m, len(t), "symbols")
    tab[m] = t
    return t
out = []
for l in log:
    q = re.search(r"([\w.+-]+)\+0x([0-9a-f]+)", l)
    s = ""
    if q:
        t = load(q.group(1)); a = int(q.group(2), 16)
        i = bisect.bisect(t, (a, "\xff")) - 1
        if t and i >= 0: s = "%s+0x%x" % (t[i][1], a - t[i][0])
    out.append(l + "  " + s)
p = subprocess.run(["c++filt"], input="\n".join(out), capture_output=True, text=True)
print(p.stdout)
