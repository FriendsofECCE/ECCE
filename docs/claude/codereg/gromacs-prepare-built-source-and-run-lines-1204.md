---
type: map
title: "GROMACS Prepare SOURCE=built: a finished system from a pack, its settings as ; ECCE-RUN lines (#1204)"
area: codereg
paths: ["packs/MARTINI/", "scripts/parsers/md.gmxprep", "scripts/gensub", "scripts/parsers/gromacs.launchpp", "tests/martini/prepare_test.py", "scripts/parsers/gmx_run_lines.py", "scripts/parsers/gmx_check.py", "src/wxgui/mdtools/MDEdBase.C", "src/dsm/edsiimpl/GromacsRunSettings.C", "src/comm/commxt/Launch.C", "tests/apps/run_settings_at_launch_test.py", "src/wxgui/mdtools/GromacsPreparePack.C"]
issues: [1204, 1205, 1206]
---
- `SOURCE=built` stages like the mineral (`topol.gmxmin`, `conf.gmxmin`), but the job adds
  no water or ions and keeps the box. `; ECCE-WATER W 4` in the topology makes the summary
  count molecules, not beads.
- `; ECCE-RUN <step> <mdp name> = <value>` lines are general. ECCE's own settings (PME, one
  temperature group, automatic list) are wrong for Martini, and grompp does not say so.
  `gmx_run_lines.py` turns them into the editor's model; `GromacsRunSettings::take` calls it, for
  the editors (`MDEdBase::takeRunSettings`) and, in the constructor of `Launch`, for every launch
  of a step that was never opened. One test of "untouched" for both: do not add a second.
- "Resume" is ticked when a Dynamics step is made, so it is left out of that test and kept. A
  step made after one that follows the topology starts from the defaults (`Session`): with the
  earlier step's settings it would look changed by its user.
- The PME grid (`GridDimensions`) is left out of that test too: `Session` stores 8 when a step is
  made and the editors guess one from the structure, so with an atomic structure in Prepare every
  Equilibrate and Dynamics looked changed and silently kept ECCE's own cut-offs. Beads store no
  PDB file, so a Martini test never shows it.
- An `.mdp` that is not what the model gives was edited by hand, and nothing is taken over
  (`tinit` is not compared: it follows the step before).
- The editor stores the model it took over: a launched task must show what it ran with. The
  mark `GmxTaken` (a hash of the serialised model) tells "untouched since" from the user's own
  settings, so a new build is followed. A code path that changes the model on opening
  (as `gromacsStructureAttached` does) makes it look like the user's.
- Temperature and groups must land in their fields, not in the extra .mdp lines: an extra
  line wins, and the field would do nothing. Hence the `group` lines.
- `source martini`: `<name>.gmxsource` in a pack's `parsers/` (label, dialog, builder) is an
  entry in Prepare's Source. The bead structure wins over atoms in the Viewer: it is
  removed when the task is saved with another source (`dropBuiltSystem`).
- `tc-grps` Membrane and Solvent exist only in `index.ndx`: each later step needs it.
- A pack without a code has no `.edml` and `.desc`; tests over all packs must allow that.
- A new job line in gensub is declared in DIVERGENCES of `gensub_parity_test.py`; a changed
  message of `md.gmxprep` changes hashes in `tests/parsers/expected/mdmisc-port.json`.
- The writer (`NWChemMDModelXMLizer.C`) leaves out values equal to NWChem's default; the reader
  then keeps the model's own. A value with another default for GROMACS must be written always
  (`all`), and its omitted value must be what `ai.gromacs` uses, or the tab shows one number
  and the run gets another.
- A `wxStaticBoxSizer` under GTK takes the width its box was last given as its minimum:
  boxes that may become narrower again use `packBox` (`GromacsPreparePack.C`).
