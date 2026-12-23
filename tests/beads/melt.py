"""A melt as chemsys.mvm text: chains of beads by random walk in a periodic box."""
import math
import random


def mvm(chains, length, density=0.85, seed=1, types=(("A", 0.5, 1.0, "#3070c0"),)):
    rnd = random.Random(seed)
    n = chains * length
    box = (n / density) ** (1 / 3)
    atoms, bonds, kinds = [], [], []
    for c in range(chains):
        r = [rnd.random() * box for _ in range(3)]
        for i in range(length):
            if i:
                z, a = 2 * rnd.random() - 1, 2 * math.pi * rnd.random()
                s = math.sqrt(1 - z * z)
                r = [r[0] + 0.97 * s * math.cos(a), r[1] + 0.97 * s * math.sin(a), r[2] + 0.97 * z]
                bonds.append((len(atoms), len(atoms) + 1))
            atoms.append(r)
            kinds.append(1 + (i % len(types)))
    out = ["title: melt", "type: molecule", "length_unit: sigma", "num_atoms: %d" % n,
           "lattice: ", "%.6f %.6f %.6f 90 90 90" % (box, box, box),
           "atom_info: symbol cart", "atom_list: "]
    out += ["X %.6f %.6f %.6f" % tuple(r) for r in atoms]
    out += ["num_bonds: %d" % len(bonds), "bond_list: "] + ["%d %d 1" % b for b in bonds]
    out += ["bead_types: %d" % len(types)] + ["%g %g %s %s" % (r, m, c, t) for t, r, m, c in types]
    out += ["bead_list:"] + [str(k) for k in kinds]
    return "\n".join(out) + "\n"
