---
type: map
title: "One force field description for GROMACS and LAMMPS: md_forcefield.py, read from grompp -pp, written by lammps_molecules.py (#1482)"
area: codereg
paths: ["scripts/parsers/md_forcefield.py", "scripts/parsers/lammps_martini.py", "tests/lammps/martini_test.py", "scripts/parsers/lammps_molecules.py", "scripts/parsers/lammps_topology.py", "tests/lammps/molecules_test.py", "tests/lammps/prepared_test.py", "scripts/parsers/ai.lammps", "scripts/parsers/lammps.launchpp", "packs/LAMMPS/pack.txt"]
issues: [1482, 1172, 1207]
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
| cmap 1 | fix cmap |
| dihedral 4 / 2 | improper cvff / harmonic |
| SETTLE, h-bonds | fix shake; water bonds and angle with K = 0 |
| PME, DispCorr | pppm, pair_modify tail |

- **1-4 terms**: when every 1-4 pair is in `[ pairs ]` and its LJ term is one
  fixed fraction of the ordinary one (AMBER, GAFF, OPLS), `special_bonds`.
  Otherwise (CHARMM) one `dihedral charmm` of K = 0 per pair, which takes its
  parameters from `lj/charmm/coul/charmm 0.1 0.2` in a `hybrid/overlay`: with a
  cutoff below any distance that style is only a table; its weight multiplies LJ and Coulomb, so epsilon14 is divided by
  fudgeQQ.
- **CMAP**: `fix cmap`; its file `lammps.cmap` must hold exactly six 24 x 24 maps
  (zeros fill up), and travels in the deck as an `# ecce-file`.
- **Switching**: `lj/gromacs` is GROMACS' force switch and `lj/mdf` its potential
  switch, exactly; `lj/charmm` is neither.
- **Hybrid styles**: `pair hybrid` mixes no pair of types for which one style has a
  line of its own, so every pair is written. A restart file has no coefficients
  of any hybrid (pair, angle, dihedral): they stand after `read_data` in the
  input, which a restart reads again.
- **Debian's lmp has no EXTRA-MOLECULE**: no dihedral fourier, nharmonic or
  quadratic. Hence whole-degree phases and no C5.
- **Four-site water**: `merged()` drops the site and puts its charge on O; `lj/cut/tip4p/long`
  (`tip4p/long` beside a switched LJ) and `pppm/tip4p` place it from the distance a (OH1 + OH2).
  So the deck has fewer atoms than the .gro: take atoms from `molecules` and `kept()`, never from `ff.molecules`.
  **GROMACS uses the site of the .gro as it is at step 0** (`continuation = yes`); its three
  decimals moved the Coulomb energy of 216 waters by 33 kJ/mol. Place it exactly before comparing;
  `continuation = no` does not help, as SETTLE then moves the atoms.
- **Methane, ammonium**: fix shake and rattle hold three bonds on an atom; `held()` leaves these
  flexible (`loose`), and `ai.lammps` refuses more than 1 fs.
- **Forces**: fix shake moves the atoms at the end of its setup, so a second `run 0` has other positions.
  `molecules_test` reads the system again without it.
- **Refused by name**: any other function,
  five-site water and other virtual sites, `[ constraints ]`, position restraints,
  Buckingham, a second state, impropers with a minimum other than 0,
  exclusions that are not "three bonds or fewer", all-bonds, reaction field.
- **Where the programs differ**: GROMACS' dispersion correction uses one mean
  C6 and no r^-12 part (0.5 % for decane); with 1-4 terms through `special_bonds`
  a shift or switch moves those too (a constant, noted in the input, not tested).
- **Comparing**: `md.log` has six digits, too few for the Coulomb terms: use
  `gmx energy`. LAMMPS' `pppm 1e-5` alone moves decane's Coulomb energy by
  0.4 kJ/mol; the test uses 1e-8.
- `md_forcefield.py` stays in the install (9.8.0): the GROMACS pack
  (`gmx_beads.py`, `gromacs.mkndx`) and the LAMMPS pack both import it, and
  a pack may not import a module that only another pack has (packs_preinstalled).

`lammps_molecules` compares every term with stored GROMACS numbers for water,
decane, Trp-cage, a CHARMM tryptophan, a CHARMM peptide in water (also with force
switch, potential switch and shift), four-site waters alone and around both proteins, and a file with the remaining functions.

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
- **Mean energies of dynamics differ from GROMACS at 2 fs, and that is no fault of the deck.**
  GROMACS `md` takes the temperature at half steps, LAMMPS at whole steps, where it is lower
  (term in dt^2): 2.9 K for TIP3P, 3.3 K for TIP4P-Ew. At the same 300 K the potential of
  LAMMPS is 156 and 208 kJ/mol higher (1000 waters). Compare with `integrator = md-vv`, which
  measures as LAMMPS does: 13 +- 19 and -40 +- 36. `tests/lammps/dynamics_compare.py`
  has both, and `frames` takes the same frames through both programs (1.5 kJ/mol, the mesh).

## Martini beads: lammps_martini.py (#1207)

`field()` picks `MartiniField` when the settings have a reaction field; `ai.lammps` when `ForceField.beads()`.

- **Reaction field, exactly**: with epsilon_rf infinite it is `coul/dsf 0` plus
  `harmonic/cut` with K = C qi qj / (2 eps_r c^3); the terms linear in r cancel. Hence
  one LAMMPS type per bead type and charge. LAMMPS keeps the shift of `coul/dsf`
  for excluded pairs (its neighbour list holds them for that style), so an excluded
  pair of charges needs only a harmonic bond of the same K with its minimum at c.
- **Columns**: E_vdwl includes `harmonic/cut`, E_bond those bonds; E_coul has a constant
  -q^2/c per charge in its own field, GROMACS -3q^2/(4c). `martini_test.py` puts them back.
- **Cholesterol**: triangle and sites in `fix rigid/small molecule` (a group of types
  of their own; sites weigh 0.001). Bonds with K = 0 make the exclusions and get K only during a
  minimisation, where fix rigid does nothing (`hold()`). `placed()` restores lengths and sites, which .gro rounds.
- **Not in Debian's lmp**: `fix temp/csvr`, `cosine/squared/restricted`. Restricted bending and torsions
  with a minimum other than 0 are tables in `lammps.tables`, one more `# ecce-file` the job script must know.
- **Beads for the drawing** travel in the deck as comments (`# bead`, `# bonds drawn:`, `# molecules:`);
  the trajectory has the element X, which `lammps.geomtrace` stores as BEADTRACE in Angstrom.
