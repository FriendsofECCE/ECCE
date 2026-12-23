---
type: pitfall
title: "QE molecular dynamics: FRAMETIME is stashed at the time line and published by qe.geomtrace; a .desc entry cannot span the blocks that follow it"
area: codereg
section: "How a property gets from disk into the Properties menu"
paths: ["scripts/parsers/qe.desc", "scripts/parsers/qe.frametime", "scripts/parsers/qe.geomtrace", "tests/parsers/qe_md_test.py"]
issues: [153]
---
- pw.x prints `time = 0.0010 pico-seconds` a few lines before the
  `ATOMIC_POSITIONS` of the frame (once per frame; 4 decimals).
  `FrameTimes.H` drops **all** times when `FRAMETIME` and `GEOMTRACE` differ in
  count, so they have to be published together.
- The monitor matches no `Begin` while a block is open
  (`eccejobmonitor`, `JobOutputGet`). A `FRAMETIME` entry with `Lines=14`
  swallowed the `ATOMIC_POSITIONS` and `kinetic energy (Ekin)` lines inside its
  window: for 8 atoms no frame of the trace was delivered at all. Keep it at
  `Lines=1`.
- `qe.frametime` therefore only writes `qeStash.FRAMETIME`; `qe.geomtrace`
  (md only) prints the stashed record after its frame and removes the file. A
  run stopped between the time line and the end of the positions block leaves
  no time without a frame (`qe_md_test.py` cuts the output at four places).
- The 19 frames seen in ECCE for a 20-step run were not reproduced by the
  replay: pw.x prints 20 position blocks and 20 temperatures, and the replay
  delivers 20 `GEOMTRACE` blocks. The first temperature is the starting state,
  not printed as positions.
