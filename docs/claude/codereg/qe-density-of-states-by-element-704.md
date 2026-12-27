---
type: pitfall
title: "QE density of states by element: projections go behind the levels in one block, and spin down counts its k-points on"
area: codereg
paths: ["scripts/gensub", "scripts/parsers/ai.qe", "scripts/parsers/qe.desc", "scripts/parsers/qe.bands", "src/apps/builder/BandPanel.C"]
issues: [704, 153]
---
With `ES.Runtype.PW.DosByElement`, `ai.qe` writes the mark `! ecce-pdos` instead of `! ecce-dos`. `gensub` then runs `projwfc.x`
after the levels and appends the projections, summed per species by awk, as `ECCE projections up|down <label> <nk> <nband>`.
- `qe.desc` opens one block at a time, and the curve needs levels and projections together. The run therefore has a header
  of its own (`ECCE projected density of states:`) and a block that ends at `ECCE projections end`. The job script writes that
  line also when `projwfc.x` failed, or the total would be lost.
- `qe.bands` weights its own curve instead of reading `projwfc.x`'s `pdos_atm` files: the shares have the energies, width and
  tetrahedra of the total. Tetrahedra use the corner weights of Bloechl et al. (1994).
- `filproj` of a spin-polarised run is two files; the k-points of `projwfc_down` count on from those of `projwfc_up` (21 to 40
  after 1 to 20), although both headers give 20. The awk program takes the first and last number found.
- Only lines with three fields are projections; the orbital's own line has six or seven (the orbital name can be blank).
- `projwfc.x`'s output stays in `qe.projwfc.out`: the job script counts `JOB DONE` in the main output, one per pw.x run.
- The labels are QE species. Atoms of one element get different ones only when their starting moments differ (`collectKinds`).
- The projections of bands that are degenerate at a k-point are not unique one by one, only in sum.
- Not tried: versions of `projwfc.x` other than 6.7, spin-orbit coupling (ECCE writes no such input), k-point pools.
- Tests: `tests/parsers/qe_pdos_test.py` (MgO, antiferromagnetic Fe against `projwfc.x`), `tests/launch/qe_bands_gensub_test.py`,
  `tests/apps/band_panel_test.py`.
- Column labels are `Element/Site/shell`, taken apart by `periodicparts::column` (`include/util/PeriodicParts.H`); older runs have the
  species alone. `ai.qe` writes the site of each atom as `! ecce-sites`, behind the `! ecce-pdos` line that gensub starts the file with.
- CP2K: `cp2k.pdos` reads the files beside the output through `cp2k.wholeout`. The site names are comments in the deck (`! ecce-site`):
  neither the output nor the header of a list file has them. An unrestricted run
  (2023.1) writes `PROJECT-ALPHA_k1-1.pdos`, `PROJECT-BETA_list2-1.pdos` and so on. `E(Fermi)` in their headers is the highest filled
  level of that spin when the occupations are whole numbers, one common level with smearing.
- ECCE-PW (`src/pw/projection.cpp`) projects on the orbitals in `PP_PSWFC`, all brought to norm 1 and made orthogonal after Loewdin.
  The share of one band of a degenerate set is arbitrary and the corner weights of a tetrahedron differ within the set, so `shares`
  gives each band the mean of its set; `davidson` finds two more bands than wanted, which completes the last set.
  Atoms that only a translation exchanges are equal to rounding only: the FFT grid can lack that operation.
  The output has a last column `none` (what no orbital holds) that `eccepw.parse` leaves out.
