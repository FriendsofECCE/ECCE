---
type: pitfall
title: "Windows: a file another program is reading cannot be replaced, so a state change can be lost"
area: services
paths: ["include/util/PosixCompat.H", "src/dsm/edsiimpl/FileEDSI.C", "src/comm/commxt/JobStore.C", "tests/filedsi/renameReplaceTest.C", "tests/windows/ecceqm_win.py"]
issues: [1479]
---
A calculation in a local folder keeps its state in `.ecce-meta`. `saveStore`
writes a temporary file and renames it over the old one. `MoveFileEx` refuses
that (error 5) while any process has the target open through the C runtime
(`ifstream`, Python's `open`): it shares reading and writing, not deletion.

The job store wrote the end state once, in `cleanup()`, and did not look at
`setState`'s result (now it does: job-store-write-failures-1479.md). A reader at that moment (the Organizer, `launchjob state`)
therefore left a finished job "running" for good; the store still exits 0 and
its log folder is removed, so nothing shows why. `renameReplace` now tries
again for up to 5 s. The rename on Linux and macOS never had the problem, and
a data server's properties do not go through it.

- `ctest -R rename_replace` (also in the Windows CI) holds the target open.
- State does not depend on the broker: the store writes the file itself, the
  message only tells windows to read it.
- The monitor logs to `eccejobmonitor.log.<pid>` in the run directory, on
  Windows too. The store's and the master's logs are in
  `$ECCE_TMPDIR/ecce_<user>/jobs/<calculation>__*`, kept after a normal end
  only with `ECCE_JOB_LOGMODE=yes`.
