---
type: map
title: "One force field description for GROMACS and LAMMPS: md_forcefield.py, read from grompp -pp, written by lammps_molecules.py (#1482)"
area: codereg
paths: ["scripts/parsers/md_forcefield.py", "scripts/parsers/lammps_molecules.py", "scripts/parsers/lammps_topology.py", "tests/lammps/molecules_test.py", "tests/lammps/prepared_test.py", "scripts/parsers/ai.lammps", "scripts/parsers/lammps.launchpp", "packs/LAMMPS/pack.txt"]
issues: [1482, 1172]
---
`md_forcefield.ForceField` holds atom types (LJ, charge, mass), overrides per
pair of types, the combination rule, fudge factors and, per molecule, atoms,
bonded terms with a named form, 1-4 pairs, exclusions and rigid water.
`Settings` holds cutoffs, PME, dispersion correction and constraints. Units and
force constants are GROMACS' own (nm, kJ/mol, k/2 x^2); a writer converts.
Own Python, as nothing in the tree covered more than ClayFF/MINFF and no
dependency was wanted.

- **Source**: `gmx grompp -pp processed.top` (one file, macros expanded) and
  the .mdp. GROMACS runs from that topology as it is; writing GROMACS files
  from another source is not there yet.
- **LAMMPS**: units real, `lammps.data` and the lines around `read_data`.

| GROMACS | LAMMPS |
|---|---|
| bond 1, angle 1 / 5 | harmonic / charmm |
| dihedral 1, 9 | charmm, weight 0 |
| dihedral 3 / 5 | multi/harmonic (odd powers change sign) / opls |
| dihedral 4 / 2 | improper cvff / harmonic |
| SETTLE, h-bonds | fix shake; water bonds and angle with K = 0 |
| PME, DispCorr | pppm, pair_modify tail |

- **1-4 terms**: when every 1-4 pair is in `[ pairs ]` and its LJ term is one
  fixed fraction of the ordinary one (AMBER, GAFF, OPLS), `special_bonds`.
  Otherwise (CHARMM) `lj/charmm/coul/long` with one `dihedral charmm` of K = 0
  per pair; its weight multiplies LJ and Coulomb, so epsilon14 is divided by
  fudgeQQ.
- **Debian's lmp has no EXTRA-MOLECULE**: no dihedral fourier, nharmonic or
  quadratic. Hence whole-degree phases and no C5.
- **Refused by name**: any other function, `[ cmap ]` (so CHARMM proteins),
  virtual sites (4-site water), `[ constraints ]`, position restraints,
  Buckingham, a second state, impropers with a minimum other than 0,
  exclusions that are not "three bonds or fewer", more than three constrained
  bonds on an atom (methane), all-bonds, reaction field.
- **Where the programs differ**: GROMACS' dispersion correction uses one mean
  C6 and no r^-12 part (0.5 % for decane); `pair_modify shift` also shifts the
  1-4 terms (a constant); the LJ switching functions are not the same. The last
  two are written as a note into the input and are not covered by the test.
- **Comparing**: `md.log` has six digits, too few for the Coulomb terms: use
  `gmx energy`. LAMMPS' `pppm 1e-5` alone moves decane's Coulomb energy by
  0.4 kJ/mol; the test uses 1e-8.
- `md_forcefield.py` travels in the LAMMPS pack, the only user now. When
  GROMACS uses it, take it out of `pack.txt` and raise the pack's `min_ecce`.

`lammps_molecules` compares every term with stored GROMACS numbers for water,
decane, Trp-cage, a CHARMM tryptophan and a file with the remaining functions.

## Theory Molecular

- `ai.lammps` reads the folder (`md_forcefield.prepared()`) on the ECCE machine;
  `lammps.launchpp` writes its atoms to `ecce-structure.mvm` and
  `Launch::adoptMadeStructure` stores them, without residue names.
- **Never minimise under `fix shake`.** LAMMPS then imitates the constraints by
  springs: Trp-cage in water went to +1.8e8 kcal/mol, a water box stopped after 3
  steps, and LAMMPS still ended normally. `minimise()` takes the fix off and
  puts it back before dynamics. The water's bond and angle constants act only there.
- Step-0 comparison with GROMACS needs `vdw-modifier=None` and
  `coulomb-modifier=None`: GROMACS shifts both terms by default, the deck does not.
