---
type: pitfall
title: "GROMACS COM pull: grompp wants a pbc atom for chain-sized groups, the distance cannot pass half the box, and 0.1 nm/ps drags a chain nowhere"
area: codereg
paths: [src/wxgui/mdtools/GromacsPreparePanel.C, include/dsm/GromacsPrepareModel.H, scripts/parsers/md.gmxprep, scripts/parsers/ai.gromacs, scripts/parsers/md.gmxtask, scripts/parsers/gromacs.pull, scripts/parsers/gromacs.desc, scripts/gensub, src/wxgui/mdtools/GromacsRunPanel.C, src/apps/builder/PullPanel.C, tests/gromacs_md/pull_test.py]
issues: [410, 1345, 1501, 1502]
---
- Settings live in `GromacsRun` (`GmxPull*` tags) -> `md.gmxtask`
  (`ES.Runtype.MD.Pull*`) -> `GMXPull` in `ai.gromacs`; dynamics tasks only.
  The two group names are index groups from the "Groups by residue name" box
  (`Chain_A = mol:Protein_chain_A`). A reference chain held in place is the
  existing Restrain positions with `POSRES_A`.
- grompp 2025.2 refuses a group larger than a quarter of the box without a
  `pull-groupN-pbcatom`, even with `pull-pbc-ref-prev-step-com = yes` (a
  2BEG strand in a 1.5 nm-margin box). `gromacs.mkndx`, which already has the
  groups and the staged conf.gro at launch, appends the atom nearest each
  pull group's centre to the staged .mdp unless the user gave one. A
  user-attached .ndx skips mkndx, so then the pbc atom is the user's job.
- `gromacs.mkndx` counts `[ atoms ]` only in the `#ifdef` branch grompp
  reads (defines from the .mdp `define` line and `#define`): GROMOS
  `spc.itp` lists SOL twice (HEAVY_H), which made every chain group fail with
  "the topology's molecules hold N atoms" on gromos53a6 + SPC.
- Room in the box for a pull along one axis: GROMACS Prepare's Box size
  (x y z, nm; `BoxSize` -> md.gmxprep `SIZE` -> gensub `editconf -bt
  triclinic -box`) with the solute centre near one end, as in the usual
  umbrella-sampling setup. It replaces the distance to edge and the box
  type; a solute that reaches past it (from the task's structure) is a
  warning in the editor, never a block.
- With `geometry = distance` the distance is a minimum-image one: a pull that
  starts at d and runs at rate r for t ps stalls at half the shortest box
  vector, with the force still rising. Leave room in the box.
- 0.1 nm/ps is 100 m/s: Stokes drag on a 20-residue chain is then several
  hundred kJ/mol/nm and a 1000 kJ/mol/nm^2 spring lags by most of the
  reference's travel. The tutorial's 0.01 nm/ps is not a typo. The test uses
  0.03 nm/ps with k = 5000.
- Checking a pull rate (#1345): the COM distance in pullx.xvg is not the
  rate. With pullf = -k (x - ref), x = ref - f/k, so its slope is
  rate - (df/dt)/k; in a 4 ps run of 1L2Y in water the drag swings by
  hundreds of kJ/mol/nm and the fitted slope ranged 0.003-0.049 nm/ps for
  0.03 set. `x + f/k` is the spring's reference, start + rate*t to the
  printed digits: `pull_test.py` fits that and bounds the slope by the
  rounding alone; a wrong k shows as residuals. `--rate R` runs with
  another rate and must fail.
- pullx.xvg / pullf.xvg are joined by gensub into `ecce-parse-pull.txt`
  (a File= parse like the trajectory) and become PULLTIME, PULLDIST,
  PULLFORCE for the Pull Force panel.
- The spring is at init + rate * t, t being the run's clock, and grompp's
  `start = yes` adds the present distance without subtracting rate * tinit. So
  a new pull needs tinit = 0, and one that goes on with a pull needs that
  pull's reference at t = 0 as `pull-coord1-init` with `start = no`: x + f/k -
  rate * t of a stored point (#1501, `md.gmxtask`; `pull_clock_test.py`).
- GROMACS's clock is tinit + (init-step + step) * dt. `tinit` and `init-step`
  both set to the provider's end count its time twice (gmx 2025: tinit 20 and
  init-step 10000 at 2 fs start at 40 ps). ECCE writes tinit alone (#1502,
  `chain_clock_test.py`). Older stored runs have both and keep their times, so
  `providerClockXml` counts init-step and the next run joins their axis.
- `annealing-time` is on that clock too: `md.gmxtask` adds the run's initial
  time to the panel's times, which count from the start of the run. So is `-b`
  of `gmx wham`: one time for all windows on the clock in their files, so
  `ecce_umbrella.py --begin` gives it copies of `pullf.xvg` that start at 0
  (#1503, `wham_begin_test.py`).
