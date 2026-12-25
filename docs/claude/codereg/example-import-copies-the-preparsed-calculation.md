---
type: map
title: "Example import copies a pre-parsed calculation; the parse is the fallback"
area: codereg
paths: ["data/client/examples", "src/dsm/edsiimpl/StoredCalcCopy.C", "src/apps/organizer/CalcMgr.C", "tools/examples/preparse.py", "tests/apps/examples_preparsed_test.py", "tests/filedsi/exampleCopyTest.C"]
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
- Packaging needs nothing: `data/client` is installed as a whole, dot-files
  included (deb, rpm, MSI and dmg alike).
- `preparse.py` refuses a set whose stored copy is a launched run (Inputs/ or
  non-zero `launch_nodes`; today only Docking): its generic path replaces the
  run with a parse. Changing a Docking `.out` alone also turns its stamp stale,
  so `apps_examples_preparsed` fails until the stored run arm is re-launched
  through ECCE (#1393, #1348).
- A top-up replaces a shipped example whose `ecce:exampleStamp` is not the
  current `stored/stamp`, so re-storing an example reaches existing users; bump
  `kExampleSetVersion` with it, or only File > Open Example Calculations
  triggers the top-up. Only when the stored copy is current (a parse fallback
  would repeat at every top-up) and `StoredCalcCopy::untouched` says the user's
  copy is still ECCE's: stamped, no launch data, annotation, input and output
  files the same as the shipped ones, nothing added, the name in the same case.
  A copy stored anew from the same output has the same stamp and would reach
  nobody who has the old one: write a number behind it (`1 <hash> <size> 2`).
  In doubt it is kept and named in the message, so an example whose INPUT or
  output was re-made, one from before #1434 (no stamp) and a workflow step with
  an attached Hessian are not refreshed (#569).
- `StoredCalcCopy::copy` builds `<calc>-example-new` (marked
  `ecce:exampleUnfinished`) and renames it when complete; a replaced one goes
  aside as `<calc>-example-old` first and is removed last. Never remove the old
  calculation before the copy. Test: `ctest -R example_copy` (no GUI).
