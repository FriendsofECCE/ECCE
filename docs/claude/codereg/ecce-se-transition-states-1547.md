---
type: map
title: "ECCE-SE transition states, IRC and scans (#1547): ECCE-QM's library, ECCE-SE's own driver"
area: codereg
paths: ["src/xtb/run.cpp", "src/xtb/input.cpp", "src/qm/geom.cmake", "src/qm/geomout.cpp", "scripts/parsers/ai.eccese", "scripts/parsers/eccese.tpl", "scripts/codereg/ecceseruntype.dlg", "tests/xtb/ts_test.py"]
issues: [1547]
---
* **Shared code.** `tspath.cpp`, `tscheck.cpp`, `irc.cpp` and the scan, path and IRC
  writers live in `eccegeom` (geom.cmake), built into both engines. The sequence
  around them (path energies, restart off a higher-order saddle, saddle check) is
  written twice: `src/qm/main.cpp` and `src/xtb/run.cpp`. A change of that sequence
  in one belongs in the other.
* **ECCE-QM byte check.** Compare outputs with `OMP_NUM_THREADS=1`: with 4 threads two
  runs of the same ecce-qm binary already differ in the last digits of `dE`.
* **Hessian.** ECCE-SE has no analytic Hessian; the TS search takes a finite-difference
  one (6N gradients) at every step up to 40 atoms, else only at the start
  (`ts_hessian_every`).
* **Find: Transition State** is `ES.Runtype.GeomOpt.SearchFor` (Gaussian's key), so a
  reaction study's TS step sets it; ai.eccese turns Geometry/GeoVib into `runtype ts`.
* **Old inputs unchanged.** `eccese.tpl` has `##GeometryHeader##` (geometry or
  reactant) and `##EndBlocks##`, which sets `self.line = b''` when it has nothing:
  the line is then dropped, not left blank.
