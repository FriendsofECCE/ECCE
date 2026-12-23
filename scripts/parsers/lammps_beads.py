#!/usr/bin/env python3
"""A melt of bead-spring chains (Kremer and Grest, J. Chem. Phys. 1990, 92, 5057).

Everything is in reduced Lennard-Jones units: epsilon, sigma and the bead mass
are 1.  Beads repel each other (the Lennard-Jones term cut at its minimum),
bonds are FENE springs with k = 30 and R0 = 1.5.  The chains start as random
walks through each other; a soft repulsion pushes them apart before the run.
"""
import math
import random

BOND = 0.97              # the mean bond length of the model
CUTOFF = 2 ** (1 / 6)
PUSH_STEPS = 10000


def melt(chains, length, density, seed):
    """(box edge, [[x, y, z] ...]) of the walks, chain by chain, unwrapped."""
    rng = random.Random(seed)
    edge = (chains * length / density) ** (1 / 3)

    def direction():
        z, phi = rng.uniform(-1, 1), rng.uniform(0, 2 * math.pi)
        s = math.sqrt(1 - z * z)
        return [BOND * s * math.cos(phi), BOND * s * math.sin(phi), BOND * z]
    beads = []
    for _ in range(chains):
        chain = [[rng.uniform(0, edge) for _ in range(3)]]
        while len(chain) < length:
            new = [a + b for a, b in zip(chain[-1], direction())]
            # Next-nearest beads must not start on top of each other.
            if len(chain) < 2 or math.dist(new, chain[-2]) > 1.02:
                chain.append(new)
        beads += chain
    return edge, beads


def commands(temperature, step, steps, damp, seed, thermo, frames):
    """The LAMMPS commands after read_data, and the ones before it."""
    before = ['units lj', 'atom_style bond', 'boundary p p p', 'special_bonds fene',
              'pair_style soft %.6f' % CUTOFF, 'bond_style fene']
    after = ['pair_coeff * * 0.0 %.6f' % CUTOFF,
             'bond_coeff 1 30.0 1.5 1.0 1.0 # k, R0, epsilon, sigma',
             'neighbor 0.4 bin', 'comm_modify cutoff 2.0', 'neigh_modify delay 0 every 1 check yes',
             'velocity all create %g %d mom yes rot no dist gaussian' % (temperature, seed),
             '# Push the overlapping chains apart: a soft repulsion that grows.',
             'variable push equal ramp(0,60)',
             'fix grow all adapt 1 pair soft a * * v_push',
             'fix integrate all nve/limit 0.05',
             'fix bath all langevin %g %g 0.5 %d' % (temperature, temperature, seed),
             'timestep 0.005', 'thermo_style custom step temp', 'thermo %d' % (PUSH_STEPS // 5), 'run %d' % PUSH_STEPS,
             'unfix grow', 'unfix integrate', 'unfix bath', 'reset_timestep 0',
             '# The Kremer-Grest melt.',
             'pair_style lj/cut %.6f' % CUTOFF, 'pair_modify shift yes', 'pair_coeff 1 1 1.0 1.0',
             'fix integrate all nve',
             'fix bath all langevin %g %g %g %d' % (temperature, temperature, damp, seed + 1),
             'timestep %g' % step,
             'thermo_style custom step time temp pe ke etotal press vol density lx ly lz xy xz yz pxx pyy pzz pxy pxz pyz',
             'thermo_modify format float %.10g flush yes', 'thermo %d' % thermo,
             'dump trajectory all custom %d lammps.lammpstrj id mol type xu yu zu' % frames,
             'dump_modify trajectory sort id first yes format float %.5f', 'run %d' % steps]
    return before, after


def data(chains, length, edge, beads):
    text = ['LAMMPS data file written by ECCE: %d chains of %d beads' % (chains, length), '',
            '%d atoms' % len(beads), '%d bonds' % (chains * (length - 1)), '1 atom types', '1 bond types', '']
    text += ['0.0 %.10f %slo %shi' % (edge, n, n) for n in 'xyz']
    text += ['', 'Masses', '', '1 1.0 # bead', '', 'Atoms # bond', '']
    text += ['%d %d 1 %.6f %.6f %.6f' % ((i + 1, i // length + 1) + tuple(r)) for i, r in enumerate(beads)]
    text += ['', 'Bonds', '']
    pairs = [(i, i + 1) for i in range(1, len(beads)) if i % length]
    return text + ['%d 1 %d %d' % (n, i, j) for n, (i, j) in enumerate(pairs, 1)]
