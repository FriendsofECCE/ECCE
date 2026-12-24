---
type: map
title: "Example import copies a pre-parsed calculation; the parse is the fallback"
area: codereg
paths: ["data/client/examples", "src/dsm/edsiimpl/StoredCalcCopy.C", "src/dsm/edsiimpl/StoredFiles.C", "tools/examples/pack_stored.py", "src/apps/organizer/CalcMgr.C", "tools/examples/preparse.py", "tests/apps/examples_preparsed_test.py"]
issues: [448, 444, 1434, 569]
---
Each file-output example holds `<[topic/]example>/stored/<calc>/` (the calculation
folder as the data layer writes it: files plus `.ecce-meta` sidecars) and
`<example>/stored/stamp` (`<format> <FNV-1a-64 of the output> <size>`).
`CalcMgr::openExampleSet` copies it through the EDSI (`StoredCalcCopy::copy`:
PUT per file, PROPPATCH per resource, so data server and local mode alike)
when the stamp matches the shipped output, and calls the importer otherwise.
`ECCE_NO_PREPARSED=1` forces the parse. The GROMACS example is a directory and
always parses.

- The copy leaves out what belongs to the importing session (`kSkip`: owner,
  dates, job path, launch host); the target's own are set by `createChild`.
  Keep `kSkip` and `VOLATILE` in `examples_preparsed_test.py` equal.
- The stored files are generated: change an example or a parser, install, run
  `tools/examples/preparse.py`, commit. A stale copy is not silent:
  a changed output falls back to the parse (stamp), but a changed parser keeps
  its old stored result until `apps_examples_preparsed` (parse arm against copy
  arm in fresh states) fails.
- Bump `kFormatId` in `StoredCalcCopy.C` and `stamp()` in `preparse.py`
  together when the copy or the stored layout changes.
- An install has no `stored/` folders: the build packs them into
  `<set>/stored.zip` (`example_archives` target, uncompressed because the
  packages compress better over the whole) and `install()` leaves the folders
  out (#569). Read `stored/` only through `StoredFiles`, never with
  `ifstream`/`stat`. The archive wins over a folder, which may be left from an
  older install: to change an installed example by hand, unpack the archive
  and delete it (`isolate.unpackStored`). Tests take stored calculations from
  the source tree.
- `preparse.py` runs the install in `ECCE_TEST_HOME` (else /opt/ecce) and
  exits 1 when its Version or an imported calculation's `createdWith` is not
  the tree's: another version parses with its own parsers and stamps the
  copies with its version (#1323).
- `preparse.py` refuses a set whose stored copy is a launched run (Inputs/ or
  non-zero `launch_nodes`; today only Docking): its generic path replaces the
  run with a parse. Changing a Docking `.out` alone also turns its stamp stale,
  so `apps_examples_preparsed` fails until the stored run arm is re-launched
  through ECCE (#1393, #1348).
- A top-up replaces a shipped example whose `ecce:exampleStamp` is not the
  current `stored/stamp` (copies from before #1434 have none), so re-storing an
  example reaches existing users; bump `kExampleSetVersion` with it, or only
  File > Open Example Calculations triggers the top-up. Only when the stored
  copy is current (a parse fallback would repeat at every top-up); an
  annotation the user changed keeps the old copy.
