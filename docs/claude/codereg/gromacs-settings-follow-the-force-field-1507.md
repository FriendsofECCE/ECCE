---
type: map
title: "GROMACS run settings that follow the force field: one table, two families used (#1507)"
area: codereg
paths: ["scripts/parsers/gmx_force_fields.ini", "scripts/parsers/gmx_run_lines.py", "scripts/parsers/gmx_check.py", "scripts/parsers/md.gmxprep", "scripts/parsers/md.gmxtask", "scripts/gensub", "src/wxgui/mdtools/ConstraintPanel.C", "tests/gromacs_md/force_field_test.py"]
issues: [1507]
---
- `gmx_force_fields.ini` is the only place with values. `use = no` keeps a family as
  information: its published cut-offs differ between papers. Do not switch one on without
  a source, and expect the stored examples (OPLS, ff99SB-ILDN at 0.9 nm) to be warned then.
- Path of a value: `md.gmxprep` writes `RUN=` lines in the recipe, the Prepare job puts them
  before the topology as `; ECCE-RUN`, the editor takes them over (#1204).
- Two comparisons: a topology that includes a used family's `.ff` goes through `cutoff_differs`
  (van der Waals only, 0.05 nm of play, also for imported topologies); any other topology with
  `ECCE-RUN` lines, Martini for example, through the strict `differences`.
- All bonds are `<AllBonds>1` beside `<UseSHAKE>1`, written only when chosen: an older file, and
  an older ECCE, read bonds with hydrogen. `GmxTaken` hashes the serialised model, so a
  tag written always would have made every stored task look changed by its user.
- An extra .mdp line wins in the run. `MDPanelHelper::extraMdpValue` lets a page show that
  value instead of its own; use it for any other field an extra line can replace.
- The GROMOS warning of grompp (twin range) comes with every cut-off; it is let through.
