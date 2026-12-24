#!/usr/bin/env python3
"""Bond orders of Structure Library files from connectivity and coordinates.

    tests/structlib/assign_orders.py [-w] file.mvm...

Prints the files whose stored orders differ; -w writes the new ones.  Only
the multiplicities change: which atoms are bonded is taken from the file.

Exact search (dynamic programming over the open valences, atom by atom) for the
Lewis structure with the fewest open valences, then the fewest formal charges,
then the shortest multiple bonds.  Greedy ring-first assignment is not enough:
it left the carbonyl O of quinones and fumaric acid with a single bond.
"""
import collections
import math
import os
import re
import sys

METALS = {"Na", "K", "Mg", "Ca", "Fe", "Co", "Cu", "Zn", "Mn", "Ni", "Pt"}
OPEN, CHARGE = 1000.0, 50.0   # cost of an open valence, of a formal charge
# typical double bond lengths: the tie-break compares each bond with its own kind
DOUBLE = {"CC": 1.34, "CN": 1.29, "CO": 1.22, "NN": 1.25, "NO": 1.22, "CS": 1.61,
          "OS": 1.44, "NS": 1.53, "OP": 1.48, "PS": 1.94, "OO": 1.21}


def options(sym, nbrs, term_o):
    """[(extra bonds beyond the single ones, cost)] an atom may take."""
    deg = len(nbrs)
    if sym == "C":
        return [(4 - deg, 0)] if deg < 4 else [(0, 0)]
    if sym == "N":
        if deg == 3:
            return [(1, 0)] if term_o >= 2 else [(0, 0), (1, CHARGE)]
        if deg > 3:
            return [(0, 0)]
        o = [(3 - deg, 0), (4 - deg, CHARGE)]
        return o + [(2 - deg, CHARGE)]
    if sym == "O":
        return [(1, 0), (0, CHARGE)] if deg == 1 else [(0, 0), (1, 1.5 * CHARGE)]
    if sym == "S":
        if deg == 1:
            return [(1, 0), (0, CHARGE)]
        if deg == 2:
            return [(0, 0), (1, 1.5 * CHARGE)]
        return [(min(deg - 2, term_o), 0)] if term_o else [(0, 0)]
    if sym == "P":
        return [(1, 0)] if deg == 4 else [(0, 0)]
    return [(0, 0)]


def assign(sym, pos, bonds):
    """Order of each bond (i, j) of the list."""
    n = len(sym)
    real = [(i, j) for i, j in bonds
            if not {sym[i], sym[j]} & METALS]
    nbr = collections.defaultdict(list)
    for i, j in real:
        nbr[i].append(j)
        nbr[j].append(i)
    opts = []
    for a in range(n):
        t = sum(sym[b] == "O" and len(nbr[b]) == 1 for b in nbr[a])
        opts.append(options(sym[a], nbr[a], t) if nbr[a] else [(0, 0)])

    def allowed(i, j):
        for a, b in ((i, j), (j, i)):
            if sym[a] in "PS" and len(nbr[a]) > 2 and not (
                    sym[b] in "OS" and len(nbr[b]) == 1):
                return False
        return max(o for o, _ in opts[i]) > 0 and max(o for o, _ in opts[j]) > 0

    edges = [e for e in real if allowed(*e)]
    adj = collections.defaultdict(list)
    for k, (i, j) in enumerate(edges):
        adj[i].append((j, k))
        adj[j].append((i, k))

    def length_cost(k):
        i, j = edges[k]
        return math.dist(pos[i], pos[j]) - DOUBLE.get("".join(sorted(sym[i] + sym[j])), 1.4)

    order = [0] * len(edges)
    seen = set()
    for start in range(n):
        if start in seen or not adj[start]:
            continue
        comp, queue = [], [start]
        seen.add(start)
        while queue:
            a = queue.pop(0)
            comp.append(a)
            for b, _ in adj[a]:
                if b not in seen:
                    seen.add(b)
                    queue.append(b)
        # state: extra bonds already placed on each atom the front has reached
        states = {(): (0.0, ())}
        rank = {a: r for r, a in enumerate(comp)}
        for a in comp:
            later = [(b, k) for b, k in adj[a] if rank[b] > rank[a]]
            new = {}
            for st, (cost, chosen) in states.items():
                have = dict(st)
                base = have.pop(a, 0)
                partial = [(base, have, cost, chosen)]
                for b, k in later:
                    grown = []
                    for u, h, c, ch in partial:
                        for x in (0, 1, 2):
                            if (u + x > max(o for o, _ in opts[a])
                                    or h.get(b, 0) + x > max(o for o, _ in opts[b])):
                                break
                            if x == 0:
                                grown.append((u, h, c, ch))
                            else:
                                g = dict(h)
                                g[b] = g.get(b, 0) + x
                                grown.append((u + x, g, c + x * length_cost(k) * 3,
                                              ch + ((k, x),)))
                    partial = grown
                for u, h, c, ch in partial:
                    c += min(w + OPEN * (o - u) for o, w in opts[a] if o >= u)
                    key = tuple(sorted(h.items()))
                    if key not in new or c < new[key][0] - 1e-9:
                        new[key] = (c, ch)
            states = new
        for k, x in states[()][1]:
            order[k] = x
    extra = {frozenset(e): x for e, x in zip(edges, order)}
    return [1 + extra.get(frozenset(b), 0) for b in bonds]


def process(path, write):
    lines = open(path, encoding="latin-1").read().split("\n")
    key = [l.strip() for l in lines]
    n = int(re.search(r"^num_atoms:\s*(\d+)", "\n".join(lines), re.M).group(1))
    m = re.search(r"^num_bonds:\s*(\d+)", "\n".join(lines), re.M)
    if not m or not int(m.group(1)):
        return False
    a0 = key.index("atom_list:") + 1
    b0 = key.index("bond_list:") + 1
    f = [l.split() for l in lines[a0:a0 + n]]
    sym = [re.sub(r"[^A-Za-z].*", "", x[0]).capitalize() for x in f]
    pos = [tuple(map(float, x[1:4])) for x in f]
    rows = [l.split() for l in lines[b0:b0 + int(m.group(1))]]
    bonds = [(int(r[0]) - 1, int(r[1]) - 1) for r in rows]
    old = [float(r[2]) if len(r) > 2 else 1.0 for r in rows]
    new = assign(sym, pos, bonds)
    if new == old:
        return False
    if write:
        lines[b0:b0 + len(rows)] = [" %d  %d  %.5f" % (i + 1, j + 1, o)
                                    for (i, j), o in zip(bonds, new)]
        if not any(k.startswith("bond_info:") for k in key):
            lines.insert(b0 - 1, "bond_info:     order")
        open(path, "w", encoding="latin-1").write("\n".join(lines))
    print("%s: %+d multiple-bond units, %d bonds changed"
          % (os.path.basename(path), sum(new) - sum(old), sum(a != b for a, b in zip(new, old))))
    return True


if __name__ == "__main__":
    files = [a for a in sys.argv[1:] if a != "-w"]
    changed = sum([process(p, "-w" in sys.argv) for p in files])
    print("%d files, %d differ" % (len(files), changed))
