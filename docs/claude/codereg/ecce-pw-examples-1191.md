---
type: checklist
title: "ECCE-PW examples (Al, Si, NaCl bands): made by make_pw_bands.py, stored by preparse.py; metals with fixed occupations (#1191)"
area: codereg
paths: ["tools/examples/make_pw_bands.py", "data/client/examples/genchem/metals-semiconductors-insulators", "tools/examples/preparse.py", "scripts/parsers/ai.eccepw", "src/util/genutil/BandPlot.C"]
issues: [1191, 1190, 1032]
---
1. `tools/examples/make_pw_bands.py ECCE_PW [NAME]`: input by `ai.eccepw`, run, output and
   a new `stored/stamp` (the Organizer finds an `.epwout` by the stamp only).
2. `ECCE_TEST_HOME=<installed tree> tools/examples/preparse.py genchem`; keep only the changed
   example from the result. A new example needs an empty `stored/<calc>/` folder in the installed
   tree first (git keeps none): without it the Organizer does not list the `.epwout`, and
   preparse.py waits 15 minutes and stores nothing.

- The three must stay comparable: one path (all face-centred cubic), one opening window. The
  window begins at a multiple of 5 eV, at the lowest -15 (`BandPlot::defaultRange`).
- **Metals.** An odd number of electrons with fixed occupations is refused by `ai.eccepw`, before
  the spin is looked at: the editor makes such a cell a doublet, and the user otherwise reads about
  spin. An even number (Al4, hcp Mg) runs and is wrong (Al4: 0.3 eV per atom too high), so
  `ai.eccepw` warns for cells of `METALS` only. CsAu is excepted: a semiconductor.
- The DOS grid (twice the SCF's) and the SCF give two Fermi levels; for Al at 8 x 8 x 8 they
  differ by 0.08 eV, at 16 x 16 x 16 by 0.02 eV.
