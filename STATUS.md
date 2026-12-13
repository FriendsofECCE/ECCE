# ecce-vina session status (2026-12-13 13:40)

## 9.7.0 release plan (Wed 16 Dec) - agreed with ecce-87/ecce-90
- FREEZE Mon 14 Dec 23:59: after it only release-blocking fixes reach main.
- Mine by the freeze: #1409, #1410 (both gating), wip/1441-1442-setup
  (#1441 + #1442 waters/hydrogens warning + #1444 ligand-copies question),
  then #1443. #1393 and #1411 go in if green by Mon evening, else 9.7.1.
- Theirs: #1305, #868 helpers, #1435 reruns if Kebnekaise finishes; plus all
  release mechanics (Tue 15: integration deb, central_server_test,
  tests/teaching, round W1-W6, test deb + TEST-ecce.md for Andy that
  evening; Wed 16: fixes only, bump, tag, CI MSI/dmg, notes, wiki).
- Mine to write Mon night: the docking section of the release notes and the
  docking part of TEST-ecce.md.
- Hosts: beryllium is mine, nerdegg theirs, niobium untouched.
- For Andy on Tue: a docking hand round matters more than usual - set-up
  gained two questions (split, and the other ligand copies).

## Done today
- #1422 merged (145a31c76), closed, wiki updated.
- #1440 closed as not a bug: the stored pose is exact; the weird picture was
  #1409 deriving nine protein atoms as the ligand.
- #1442 and #1444 implemented (warn, never act; ask, recommend removing);
  #1441 test now presses the real buttons; #1443 hook + test written.
- Codex (beryllium) and agy reviews of the setup branch running.

## Next
- Merge #1409/#1410 when green, gate wip/1441-1442-setup on beryllium,
  fix #1443 from its test's first run, then #1393 and #1411.

## Needs Andy
- Nothing open.
