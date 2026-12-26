---
type: map
title: "ECCE-MD beads: units lj, chain and scatter, one term for pairs and FENE bonds (#1519)"
area: codereg
paths: ["src/md/beads.hpp", "src/md/beads.cpp", "src/md/input.hpp", "src/md/input.cpp", "src/md/output.cpp", "src/util/mdanalysis/MdAnalysis.C", "src/util/mdanalysis/MdTopology.C", "scripts/ecce_gmxanalysis.py", "tests/md/bead_tests.py"]
issues: [1519]
---
- Input: `model kremer-grest`, `chain polymer bead 16`, `scatter polymer 32`,
  `box density 0.85`; every keyword is listed in `src/md/input.hpp`. `units lj`
  (the model brings it) must come before anything with a unit: it sets defaults.
- **Reduced numbers carry no physical unit.** `System::kb`, `bar` and
  `density_unit` are 1 then, and `output.cpp` replaces the unit words of its
  formats. New code must use these members, not the constants of `units.hpp`.
  A reader that looks for "kJ/mol" finds "epsilon".
- `BeadTerm` adds the repulsion of bonded pairs with the bond, and the list
  leaves them out (`exclude 1`), as LAMMPS does with `special_bonds fene`. So
  "bonds" in the output holds only the FENE part, "lj" all repulsion.
- The random start goes through a soft repulsion growing to 60 (`push_steps`,
  not part of the steps of the run). Pushing amplifies the last bits: runs with
  different numbers of threads part ways there. Compare from a restart file.
- With `thermostat langevin` the centre of mass is not held: `removed_dof` is 0.
- `spring` is a bond that does not exclude its pair, and `attraction` the cosine
  well; `model cooke-lipid` uses both and agrees with LAMMPS to 1e-11 (`md_beads`).
- From `scatter` a flat bilayer is likely only in a small box: 164 lipids in
  10 x 10 x 16 gave a bilayer for three seeds of three within 250 tau, 320 in
  14 x 14 x 14 for one of three. The others stayed tilted across the box or
  branched for 1500 tau; steps do not mend that. Measure: order of the lipids along
  the normal 0.75 and height of the tails 1.1 sigma, as in a bilayer laid by hand;
  one cluster alone says nothing, the branched ones are one too.
- `temperature` in the output reads low by the square of the time step: velocities
  at the end of a step are too small in the stiff bonds. Lipid 1.087 for 1.1 at 0.01
  and 1.097 at 0.005; melt 0.996 for 1 at 0.005 and 0.999 at 0.0025. The kinetic
  part of the pressure follows: melt 5.066(2) against 5.072(3) of LAMMPS at 0.005,
  5.064(4) against 5.062(3) at 0.0025.
- In ECCE they are theories (`KremerGrest`, `CookeLipid`), as in LAMMPS, for the run type
  dialog knows the theory but no setting of Theory Details. `eccemd_beads.py` is a file of
  its own: `lammps_beads.py` belongs to the LAMMPS pack, which may be missing.
- A row of a reduced run ends with the density and the number of beads, a whole number.
  `eccemd.desc` tells the two kinds of rows apart by that, `eccemd.thermo` counts from the
  end; a new column goes before these two.
- `# ecce-beads` marks a run as reduced for `readEcceMd` (`MdTopology.C`) and `EcceMd` in
  `ecce_gmxanalysis.py`; `# ecce-type` gives the masses. Any new view of an ECCE-MD run
  takes its units from there.
- **A chain can be longer than half the box**: make it whole by the image counts of the
  .gro file, not by nearest images around its first atom. That folded the default melt and
  made the displacement up to seven times too large (`MdAnalysis.C`).
