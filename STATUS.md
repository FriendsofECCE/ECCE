# 9.7.0 release plan (Wed 16 Dec; AGREED ecce-90 + ecce-vina 13 Dec) - both sessions: keep this block
- FREEZE Mon 14 Dec 23:59: after that only release-blocking fixes reach main.
- ecce-vina lands: #1409, #1410 (merged), #1441/#1442/#1444, #1443; Vina Perl -> Python (ai.vina, dock.poses, vina.launchpp); #1393, #1411 if green Mon evening, else 9.7.1.
- ecce-90 lands: #1305; ALL other Perl out of runtime (Andy): agy helpers, agy jobmonitor, agy retired (Codex reviewing), wip/868-last-perl (one agent), then Strawberry Perl out of the Windows bundle; #1435 example reruns.
- Hosts: beryllium = ecce-vina, nerdegg = ecce-90, niobium only after midnight.
- Mon night: ecce-vina hands ecce-90 the docking release notes + docking part of TEST-ecce.
- Tue 15: integration deb, central_server_test, tests/teaching, release round W1-W6; test deb + TEST-ecce.md in ~/Downloads for Andy Tue evening (docking hand round needed: set-up dialog gained 2 questions).
- Wed 16: fixes from Andy's test only; 9.7.0 tag on main, CI MSI/dmg, release notes, README, wiki (ecce-90).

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

## ecce-90 (2026-12-13 13:30) - ecce-vina: please keep this section
- Done: main 388fbde61 (#1436-#1439, polyhedra menu, Å). #1435 reruns done: energies equal to 1e-7 Eh, MOs now printed; on wip/1435-mos (stored/ copies still to regenerate).
- In progress: gate of wip/integ-97a (#1305 + agy helpers) on nerdegg. Codex reviews of agy jobmonitor/retired: 2 small findings each, agent fixing them (wip/868-jobmonitor-fix, wip/868-retired-fix); wip/868-last-perl pushed, to gate.
- Next: merge integ-97a if green; gate jobmonitor/retired/last-perl; preparse #1435 + MOs test; Strawberry Perl out of the Windows bundle.
