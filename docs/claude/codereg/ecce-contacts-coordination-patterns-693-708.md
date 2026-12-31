---
type: map
title: "ecce-contacts: coordination shells, H-bonds and the pattern key used to group ensembles (#693, #708)"
area: codereg
paths: ["src/apps/builder/ContactsPanel.C", "include/util/Contacts.H", "include/util/HBondRule.H", "src/viz/sgcommands/HydrogenBondsCmd.C", "src/dock/ResidueContacts.C", "tests/apps/contacts_hbond_rule_test.py", "src/util/genutil/Contacts.C", "src/apps/contacts/ecce-contacts.C", "scripts/ecce_contacts.py", "tests/contacts/parity_test.py", "tests/contacts/run_tests.py", "src/dsm/edsiimpl/ScanPoint.C", "src/apps/builder/GeomTracePropertyPanel.C"]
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
- H-bond: ONE rule, `include/util/HBondRule.H` (#693, Andy 12-31): donor N/O/F/S,
  acceptor N/O/F/S or Cl/Br without a covalent bond, D...A <= 3.5 A, H-D...A <= 30 deg,
  nearest image when a cell is known. `HBondRule::search` is the one search; the view
  (`HydrogenBondsCmd`) calls `Contacts::hbonds` with `HydrogenBondsCmd::options(sg)` (the
  user's settings, drawn bonds, cell, hidden atoms), and the Contacts panel passes the same
  options, so the table lists exactly what is drawn. Without bonds (`ecce-contacts`, the
  Python module) each H belongs to its nearest heavy atom within covalent range; the
  commands have no cell. `ResidueContacts` (docking) keeps its own donor guess but tests
  through `HBondRule::geometryOk` and the same element sets, so S accepts there too.
  Before #693 the table used H...A <= 2.01 A / D-H...A >= 120 deg, no cell, and the view
  took no S acceptor: the panel listed a different set from the one drawn.
- The H-bond row's `distance` is D...A (what the view measures); `distHA` is a column of
  its own. CLI/JSON column `angle_HDA` (was `angle`, D-H...A). Python must compute the
  angle cosine and limits in the same floating-point order as `HBondRule.H` (cos of
  `deg * pi / 180`), or parity breaks at a limit.
- `Fragment::addHydrogenBonds` (dead, 2.01 A) was removed; `SGFragment`'s backbone H-bonds
  (secondary structure) are a separate definition and were left alone.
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
