---
type: map
title: "ORCA GOAT: gensub finds xtb and appends the ensemble, the lowest conformer last; stored like CREST's (#1533)"
area: codereg
paths: [scripts/parsers/ai.orca, scripts/parsers/orca.desc, scripts/parsers/orca.goat, scripts/gensub, scripts/codereg/orcaruntype.py, scripts/codereg/orcaruntype.dlg, scripts/codereg/orcatheory.py, scripts/codereg/orcatheory.dlg, data/client/cap/ORCA.edml, src/apps/builder/EnsemblePropertyPanel.C, src/apps/organizer/WorkflowSteps.C, src/util/genutil/JobProgress.C]
issues: [1533]
---
Run type `Conformer Search (GOAT)`. The dialogs hold kJ/mol, `%goat MaxEn` is in
kcal/mol; `ai.orca` (`GoatBlock`) converts.

- **The ensemble is a file.** gensub appends `<input>.finalensemble.xyz` to the
  output as `ECCE-ORCA-CONFORMER` blocks, which `orca.goat` turns into GEOMTRACE
  and CONFREL. The lowest conformer is written last, because the last frame of
  an ORCA trace is the final structure; CREST's frames are lowest first. Rank by
  CONFREL, never by position.
- gensub recognises the job by `GOAT` on a `!` line. All its extra lines are
  inside that test, so other ORCA job scripts stay byte for byte the same.
- **GFN2-xTB and GFN-FF are run through xtb**: `otool_xtb` beside `orca`, else
  `XTBEXE`, else the machine's xTB path, else `xtb` on PATH.
- The main output holds the orbitals and charges of the first optimisation only,
  not of the lowest conformer. `ai.orca` therefore switches their printing off and
  the dialog hides the charge and property boxes.
- Populations use degeneracy 1, as ORCA's own table does.
- Progress counts the workers of a round; the number of rounds is not known in
  advance, so no time left is shown.
- The run type name is compared as a string in `EnsemblePropertyPanel.C` and
  `WorkflowSteps.C`; a new conformer run type must be added in both.
- The file name was seen with an input called `ecce.inp`; that of a job
  launched by ECCE (`orca.orcain`) is inferred from the NEB files.

Test: `tests/parsers/orca_goat_test.py`, on a real 1-propanol run.
