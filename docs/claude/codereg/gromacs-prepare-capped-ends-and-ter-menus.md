---
type: pitfall
title: "GROMACS Prepare, capped ends: the number of 'None' in pdb2gmx's -ter menus differs, and a wrong answer hides the later menus"
area: codereg
paths: [scripts/parsers/gmx_caps.py, scripts/gensub, scripts/parsers/gromacs.launchpp, tests/gromacs_md/gmx_caps_test.py]
issues: [1508]
---
- Without `-ter`, pdb2gmx takes entry 0 (NH3+, COO-) also for ACE and NME and
  stops. "None" is 2 in GROMOS and 3 in CHARMM27 and OPLS-AA, so the menus are read
  before they are answered. AMBER has no menus: its ends are residues of their own.
- The menus of a chain come only after the chain before it was accepted
  (without `-merge all`), hence the rounds in `capAnswers` / `cap_answers`.
- The menus are on stdout and the rest on stderr: read stdout alone, a buffer
  may otherwise break a menu line.
- Cap names come from the force field's own `.rtp` (`gmx --version`, "Data
  prefix"), also for an imported force field. `NMA` is a cap or the whole
  molecule N-methylacetamide; an O atom tells them apart.
- `gmx_caps.py` holds the Python and the awk of it: change both. The test
  compares them. gensub's parity test carries the shell part as a divergence.
- GROMOS-style files name the oxygens of a free C-terminus O1 and O2; CHARMM27
  and AMBER refuse those names. That is not about caps and not handled.
