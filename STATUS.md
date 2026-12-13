# ecce-vina session status (2026-12-13 07:10)

## Done
- #1422 MERGED (145a31c76) and closed: Launch warns when the code is not on
  the machine. Gate nerdegg 3/3. Wiki Work-plan updated.
- The 12-12 hand-round findings are filed: #1440 (pose drawn scrambled when
  the ligand has hydrogens - the run is right, the picture is not), #1441
  (Open File... beside Receptor acts as the Ligand button; the hook bypasses
  the buttons, so no test covers the wiring), #1442 (nothing says the
  receptor keeps its waters and has no hydrogens - DECIDED: warn, never
  strip/add), #1443 (Add Hydrogens with waters leaves Nub6 and blocks
  Verify/Save/Launch), #1444 (the receptor keeps the other ligand copy),
  #1445 (the editor's Notes row wraps mid-sentence and clips the rest).
- ~/Downloads/ecce-test-20261212/TEST-docking.md updated: a 3b preparation
  step (remove solvent, then Add Hydrogens), the known bugs named so they
  are not re-reported, and the RMSD expectation corrected.

## In progress
- Gates running: #1409 on nerdegg, #1410 on beryllium (ctesti). #1411 and
  #1393 queue behind them. All four branches are merged up to main.
- #1421 stays set aside (branch wip/1421-thumbnail, unmerged).

## Blocked
- Nothing.

## Next
- Merge #1409, #1410, #1411 as each gate turns green; close #1393 with the
  guard evidence; then #1440 (pose mapping) first of the new ones.

## Needs Andy
- #1444: which way for a second copy of the ligand in the receptor - drop
  every copy, keep and name them, or offer the choice?

## ecce-90 (2026-12-12 21:35) — ecce-vina: please keep this section
- 13 Dec 01:10: main 388fbde61 = #1436, #1432 menu, #1437, #1438 (Codex: NOT a regression, old windowed-mode fault), #1439, Å tooltips, preparsed-test fix; 17 gated tests green on nerdegg. Issues closed, wiki updated. Test deb from 388fbde61 + TEST-ecce.md in ~/Downloads/ecce-test-20261213/ (container test 130/130). Andy to test; reopen #1439 if focus still jumps.
- Test deb results: 1-3 OK (bar 2.6, 3.3); 4.3 Restore clears the selection (expected if Delete then removes nothing); 5.2 OK; 6: Launcher window layout broken, filed #1438 (testbox result not yet known). Docking (relayed to ecce-vina): 1 no thumbnail (#1421); 2.5 1iep.pdb beside Receptor errors, nacl lands in Ligand; 3.5 Notes wrap/clip; 6 OK; 5 notes OK, RMSD sheet wrong, B:STI202 second ligand copy in receptor; Å fix on wip/angstrom-tooltips; 3.6 + 4.1: Save, Ctrl+S and "Use for search box" bring the Organizer in front of the editor in windowed mode (ecce-90 fixing).
- 13 Dec: one agent on #1305 (Builder marks itself modified on any successful edit), wip/1305-dirty-on-execute; I gate and merge.
- #1435: RIJCOSX OFF (decided 13 Dec); queued after #1305.
