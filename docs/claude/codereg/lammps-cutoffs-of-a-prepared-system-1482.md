---
type: pitfall
title: "LAMMPS theory Molecular: whose cutoffs, and what a continued run keeps (#1482, #1483)"
area: codereg
paths: ["scripts/parsers/ai.lammps", "scripts/parsers/md_forcefield.py", "scripts/parsers/lammps_molecules.py", "scripts/parsers/lammps_check.py", "tests/lammps/prepared_test.py"]
issues: [1482, 1483]
---
- A GROMACS default run has 0.9 or 1.0 nm, `Potential-shift` and no `DispCorr`; the Range box has
  10 A with the correction. `PreparedCutoffs` takes the `.mdp`; a missing key means the old behaviour, as a
  calculation stored before must not change by itself. Opening Theory Details sends the default of every key
  the calculation lacks, and the next save keeps it: a new key whose default is a new behaviour needs
  `restored` with `default_if` in the `.dlg` (and the same in the `.py`), as here. What cannot be taken over is a comment
  `# not as in GROMACS, ...`, which `lammps_check.py` shows. Warn, never refuse.
- `read_mdp(path, left)` is the lenient reader. GROMACS' `coulombtype = cut-off` is a reaction field with
  epsilon-rf 1 under Verlet, not `coul/cut`: atoms get PME and a warning.
- Compare a deck with stored GROMACS energies with `Constraints = none`: fix shake takes the held bonds out of PotEng.
- GROMACS' own `h-bonds` goes by the first letter of the atom name and leaves 1HB flexible (checked with
  `gmx dump`); ECCE goes by element, so the LAMMPS run has more constraints for such names.
  No `.rtp` of GROMACS has such names, so a Prepare with those force fields never makes them; a molecule's own `.itp` can.
- A restart file has the pair style with its cutoffs, correction and coefficients. The deck gives `pair_style`,
  `pair_modify` and every `pair_coeff` again after `read_restart`, or a change in the continued run is ignored;
  not `bond_style` and the like, which would forget their coefficients. The comments must stay too: a Martini
  run's `# molecules` and `# bead` lines are how the frames get their names.
- **Springs**: LAMMPS stores the places of `fix spring/self` in the restart file under the fix's name, so a
  continued run keeps them. Atoms that were free are stored at the origin; hence the name made from the atoms for `never`.
