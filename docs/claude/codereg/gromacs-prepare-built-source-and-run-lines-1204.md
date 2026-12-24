---
type: map
title: "GROMACS Prepare SOURCE=built: a finished system from a pack, its settings as ; ECCE-RUN lines (#1204)"
area: codereg
paths: ["packs/MARTINI/", "scripts/parsers/md.gmxprep", "scripts/gensub", "scripts/parsers/gromacs.launchpp", "tests/martini/prepare_test.py"]
issues: [1204, 1205]
---
- `SOURCE=built` stages like the mineral (`topol.gmxmin`, `conf.gmxmin`), but the job adds
  no water or ions and keeps the box. `; ECCE-WATER W 4` in the topology makes the summary
  count molecules, not beads.
- `; ECCE-RUN <step> <mdp name> = <value>` lines are general. ECCE's own settings (PME, one
  temperature group, automatic list) are wrong for Martini, and grompp does not say so.
  The task editors do not read the lines yet.
- `tc-grps` Membrane and Solvent exist only in `index.ndx`: each later step needs it.
- A pack without a code has no `.edml` and `.desc`; tests over all packs must allow that.
- A new job line in gensub is declared in DIVERGENCES of `gensub_parity_test.py`; a changed
  message of `md.gmxprep` changes hashes in `tests/parsers/expected/mdmisc-port.json`.
