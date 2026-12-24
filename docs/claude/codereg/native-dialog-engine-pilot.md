---
type: map
title: "Native ecce-dialog engine (pilot): a .dlg file per Details dialog, same wire protocol as the Python dialog"
area: codereg
paths: ["src/apps/codereg-dialog/ecce-dialog.cpp", "src/wxgui/details", "scripts/codereg/ecceqmtheory.dlg", "scripts/codereg/ecceqmtheory.py", "src/dsm/xml/JCode.C", "tests/dialogs/native_test.py", "scripts/codereg/xtbtheory.dlg", "scripts/codereg/xtbruntype.dlg", "scripts/codereg/ecceqmruntype.dlg"]
issues: [294]
---
`bin/ecce-dialog <file.dlg> <the usual 17 argv fields>` is a wx-only C++ program (the engine is `src/wxgui/details`, the line format is in `dlg-grammar.md`)
that reads a dialog description and speaks the Python dialogs' protocol: the
same restore file in, the same `name|value|unit|enabled|export|kind` lines and
`#STARTED/#INITIALIZED/#CLOSING` over UDP out. `JCode::getTheoryRunTypeEditorNames`
returns it instead of `python3 <x>.py` by default (since #1148; `ECCE_PYTHON_DIALOGS=1` or the old `ECCE_NATIVE_DIALOGS=0` bring the Python one back), when `<x>.dlg` sits next to `<x>.py` and `bin/ecce-dialog` exists; otherwise the
Python dialog runs, so every dialog without a .dlg is unaffected. Every code, the retired
ones included (#1154), has a .dlg for both dialogs and a `dialogs_native_*` ctest. The only
one without is MetaDyn (`metathry.py`, `metartyp.py`): nothing offers it any more, and its
total steps and time are products, which the .dlg grammar cannot say.

ECCE-QM Theory and Runtype, xTB Theory and Runtype, ORCA Theory and Runtype and Gaussian 16 Theory and Runtype, and Vina Runtype (`vinaruntype.dlg`, #1277: no native_test case, its ligand list reads editor side files) have a .dlg (also embedded in the Set-up tab, #983) (`orcatheory.dlg`,
`orcaruntype.dlg`, `ged16theory.dlg`, `ged16runtype.dlg`, `ecceqmruntype.dlg`, `xtbtheory.dlg`, `xtbruntype.dlg`: ctests `dialogs_native_orcatheory`/`_orcaruntype`; the NEB
pickers are `calcpick`, the product/guess warnings `status`). Keep each in step
with its .py: the
functional list and the dependency (`enable_if="mult>1"`) are written twice, and
`tests/dialogs/native_test.py` (ctest `dialogs_native`) is what notices drift. It
compares the lines both programs send over every context the .edml opens the
dialog in, the 29 hand-picked pilot cases and the pixels of two windows, and
diffs the widget inventories. Two details it pins that are easy to lose: the Python
combo/number widgets send their line again when a restore changes their enabled
state (the native engine repeats that), and the radio pair always exports
(`export=1`), whatever the default.

The G16 Runtype dialog opens in 349 contexts, too many to replay every restore
case (hours). `native_test.py --dedupe` (used for the ged16 ctests) still diffs
the inventory of every context and variant, but replays the restore cases once per
group of contexts whose Python inventories are identical. The Python dialog is
the oracle and has moved on before (Solvent "Custom", RefractiveIndex, TDDFT,
IRC box, Hessian choices, no QST pickers): when `ged16*.py` changes, change the
.dlg in the same commit. `--case CAT/THEORY/RUN` narrows the contexts too, and
`ECCE_TEST_XDISPLAY_BASE` moves the test's own Xvfb off display 90.

Window size: a `note`, or an entry with `show_if`, that appears makes the window
grow to its content, at most to the screen (then the settings scroll); it never
shrinks by itself. `DetailsPanel::growFrame` does it from `layoutChanged`,
`EccePanel.GrowToContent` in templates.py does the same after `CheckDependency`.
Embedded in the Set-up tab there is no frame of its own: `onLayout` lets
`SetupArea::fitBody` set the new scroll height. Sizes come from
`GetSizer()->GetMinSize()`, not `CalcMin()`, which ignores the .dlg's minimum
width. ctest `details_grow` checks all of these except `SetupArea` itself.
