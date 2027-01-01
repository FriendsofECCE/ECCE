---
type: map
title: "Example import copies a pre-parsed calculation; the parse is the fallback"
area: codereg
paths: [tools/examples/earlier_copies.py, data/client/examples/earlier-copies.txt, "data/client/examples", "src/dsm/edsiimpl/StoredCalcCopy.C", "src/dsm/edsiimpl/StoredFiles.C", "tools/examples/pack_stored.py", "src/apps/organizer/CalcMgr.C", "tools/examples/preparse.py", "tests/apps/examples_preparsed_test.py", "tests/filedsi/exampleCopyTest.C"]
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
  current `stored/stamp`, so re-storing an example reaches existing users; bump
  `kExampleSetVersion` with it. When only the stored copy changed and the
  output did not, the hash is the same: write a number behind it by hand
  (`1 <hash> <size> 2`, next time 3); `preparse.py` keeps that number. The
  user's old copy is replaced only if its files in Parameters/ and Outputs/
  equal the new ones or are absent, so a changed SetupParams does not get
  through. Without the higher `kExampleSetVersion` only File > Open Example Calculations
  triggers the top-up. Only when the stored copy is current (a parse fallback
  would repeat at every top-up) and `StoredCalcCopy::untouched` says the user's
  copy is still ECCE's: stamped, no launch data, annotation, input and output
  files the same as the shipped ones, nothing added, the name in the same case.
  In doubt it is kept and named in the message, so an example whose INPUT or
  output was re-made, one from before #1434 (no stamp) and a workflow step with
  an attached Hessian are not refreshed (#569).
- "Untouched" is decided against what the copy was made FROM, not against
  the new shipped example: `copy` records `ecce:exampleFingerprint`
  (`StoredCalcCopy::fingerprint`: the example's identity
  `<set>/<example folders>/<calc>`, so a renamed copy is not another
  example's; top properties without ECCE's bookkeeping, `reviewed`/
  `reviewedDate` included, which opening sets; every file by path and
  CRC-32:size, results too, with no name excluded but the top
  `Thumbnail.jpeg` the viewer renders; the user's properties of every file
  and folder, annotations included; the top annotation hashed apart).
  `CalcMgr` takes it again with `StoredCalcCopy::seal` after the Organizer's
  note and the workflow join, so a note the user clears is a change. A
  recorded fingerprint that differs is final: keep. A copy of an earlier
  release (the list) matches a line whole (its note then, which that
  release's stored copies carry too; #1434: 9.8 rewrote eight diatomics'
  notes and kept every 9.7 copy of them while it demanded today's note),
  or by its files with today's note. A hidden file in a local
  copy (FileEDSI does not list dot names, removal takes them) keeps it too.
  Copies of 9.4.0 to 9.8.0-beta.1 have none and are looked up in
  `data/client/examples/earlier-copies.txt`, written by
  `tools/examples/earlier_copies.py` from the release tags (regenerate it
  whenever the fingerprint changes). Change what the
  fingerprint covers and every recorded one goes stale (all copies kept):
  change both implementations together; `example_copy` compares them and
  `example_copy_earlier` copies the 9.7.4 examples where they were shipped
  (one name is in several examples). The old full comparison remains for
  stamped copies with neither; it compares contents and properties of
  every file, results included. A server copy whose XML-valued property
  comes back reformatted by DavEDSI does not match the list and is kept.
  A kept copy is named to the user once per shipped stamp
  (`ecce:exampleKept`), after that only on stderr.
- `StoredCalcCopy::copy` builds `<calc>-example-new` (marked
  `ecce:exampleUnfinished`) and renames it when complete; a replaced one goes
  aside as `<calc>-example-old` first and is removed last. Never remove the old
  calculation before the copy. Test: `ctest -R example_copy` (no GUI).
- `ecce:exampleSet` on a set's project holds the version only when everything
  is in it; during the import it says `unfinished`, or `unfinished <topic>/<calc>`
  while something is parsed (a GROMACS run, the fallback), which is made in its
  final place. The next start finishes such a set and makes that calculation
  anew. A finished set, or one whose project is gone, is left alone: what the
  user deleted stays away. Not covered: a parse still reading results after the
  import has ended, and two Organizers importing for one user at once.
- A `.ecce-meta` that is there but cannot be read (`StoredFiles::exists` yes,
  `read` no) fails the copy, which then falls back to the parse; only a missing
  one means "no properties". Without that the copy would be stamped as current
  and lack them for good.
- Every name of an archive is checked in one place, `StoredFiles::badName`,
  before anything is read from it, and one bad name refuses the whole archive
  (reason on stderr and from `StoredFiles::refused`). It judges `X.gz` as `X`
  too, since `...gz` is unpacked as `..`. It is as strict on Linux as on
  Windows: no `\`, `:`, device names, end dots, non-ASCII letters or names that
  differ only in case, so an example must not be stored under such a name.
  `tests/dsm/zipWriter.H` makes bad archives for the tests.
- `StoredFiles` keeps an archive's index, not the open file, and looks at the
  archive's size and time at each access: one may be added, replaced or removed
  while ECCE runs. It reads plain and DEFLATE entries and skips folder entries.
  Test: `ctest -R stored_files` (no GUI).

- **An example a later set drops** (9.8 dropped topic Lewis structures and
  resonance, #577): the top-up removes its untouched copy. There is no
  stored source to compare with, so the list
  `data/client/examples/dropped-examples.txt` (`<topic folder> <calc>
  <identity>`, identity as the last shipping release gave it) names the
  candidates and `StoredCalcCopy::unchangedSinceCopied` decides: no launch
  data, and the recorded fingerprint, or a whole line of `earlier-copies.txt`
  (no note of "today" is allowed for, so a copy with any added note is kept).
  A removal goes through the EDSI like the copy does; an emptied topic folder
  (listCollection empty) is removed, anything left keeps it. Add a line there
  whenever an example or topic leaves a set. Tests: `example_copy`,
  `apps_genchem_open_upgrade` and `_upgrade_96` (a changed copy and its
  folder stay), `apps_genchem_open_upgrade_untouched` (nothing changed: all
  six Lewis copies and the folder go).
