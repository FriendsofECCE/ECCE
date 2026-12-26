---
type: map
title: "ecce-contacts: coordination shells, H-bonds and the pattern key used to group ensembles (#693, #708)"
area: codereg
paths: ["src/apps/builder/ContactsPanel.C", "include/util/Contacts.H", "src/util/genutil/Contacts.C", "src/apps/contacts/ecce-contacts.C", "scripts/ecce_contacts.py", "tests/contacts/parity_test.py", "tests/contacts/run_tests.py", "src/dsm/edsiimpl/ScanPoint.C", "src/apps/builder/GeomTracePropertyPanel.C"]
issues: [693, 708, 682]
---
The rules are in `src/util/genutil/Contacts.C` (no wx), shared by the C++ command
`ecce-contacts`, the ensemble grouping and the Contacts panel.
`scripts/ecce_contacts.py` stays as the module `ecce-ensemble` and `ecce-si-export` use
(installed as `bin/ecce_contacts.py`); `tests/contacts/parity_test.py` compares the output
of the two byte for byte, so a rule is changed in both.
Input: xyz (multi-frame; `energy: <Eh> relative: <kcal>` or a leading energy in the
comment) or pdb (MODEL frames). Output text/CSV/JSON; `--group` gives one lowest-energy
representative per pattern with count; `--hbonds` lists D-H...A (and adds them to the key
in an ensemble).
- Shell cutoff r_cov(M)+r_cov(X)+0.5 A; donors N,O,F,P,S,Cl,Se,Br,I; ligand = connected
  component of the non-metal atoms (covalent bond r+r+0.4); denticity = donors from one ligand.
- Key: `Na: 4×O(H2O), 1×O2(ClO4, bidentate)`; tokens sorted, so atom order is irrelevant.
- H-bond: H...A <= 2.01 A (Builder's limit) and D-H...A >= 120 deg; the Builder's own
  angle test (>= 60 deg) accepts almost everything and was not reused.
- `ScanPoint::ensemblePatterns` (src/dsm/edsiimpl/ScanPoint.C) calls `Contacts::patternKey`
  and `Contacts::group`; the Geometry Trace panel table and the Workflow "one per pattern"
  step (`WorkflowSteps::createPatterns`) both use it. Test:
  `tests/apps/ensemble_patterns_test.py`.
- `ecce-contacts` in an ensemble, and the `pattern` of its JSON, ignore `--cutoff-extra`.
- Molecules come from a cell grid, not from all pairs: a solvated box is analysed per frame.
- The Contacts panel (`ContactsPanel`) reads the scene's fragment, not the stored trace, and
  finds a new frame, an edit or a pick in `wxEVT_IDLE` by a hash of the atoms: no single
  event covers stepping, playback, editing and ensembles. A slow table is made at most every
  fifth of the time, with a timer for the last frame. Its measure is an ordinary
  `AtomMeasureDist` separator under `getTopLabel()`, held by reference together with that
  group, because *Measure > Clear* or the end of the scene may remove it first. A marked row
  selects two atoms, so "Selected atom" takes a new centre only from a selection of one.
