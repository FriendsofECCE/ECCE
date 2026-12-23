---
type: map
title: "What the job store does when the calculation cannot be written"
area: services
section: "Pitfalls"
paths: ["src/comm/commxt/JobStore.C", "src/dsm/edsiimpl/FileEDSI.C", "src/dsm/edsiimpl/DavPropCache.C", "src/comm/commxt/JobParser.C", "src/tdat/chemistry/ResultsFromCalc.C", "src/comm/commxt/JobCatchUp.C", "tests/launch/store_write_fails_test.py"]
issues: [1479]
---
Every write goes through EDSI and returns false (or throws `DavException`
from `VDoc`) with the reason in `messages()`: FileEDSI for a folder, SftpEDSI
for an SSH folder, DavEDSI for a data server.

| write | call | when it fails |
|---|---|---|
| end state and dates | `endStateStore` in `cleanup` | tried again for 60 s (`ECCE_STORE_RETRY_SECONDS`), pauses 1, 2, 4, 8, 15 s |
| earlier states | `calcUpdateState` | one try, logged |
| properties | `DavPropCache::flush` | stay queued; `storePending` tries each once more at the end |
| output files | `calcPutOutFileName` | one try, logged |
| results.h5 | `ResultsFromCalc::store(.., &refused)` | one try, logged; "no orbitals" is not a failure |
| progress, queue wait, status reason, run log | `addProps`, `appendJobLog` | not checked; the log also goes to stderr |

- **State not stored**: the store exits 5 (3 for an import), so eccejobmaster
  does not restart it and keeps the folder with `eccejobstore.log`; the URL
  stays in `~/.ECCE/waiting`, so the next session start, or Reconnect, reads
  the job's files again. The user still sees "running" until then.
- **Something else not stored** (`gNotStored`): Completed becomes
  Unsuccessful with the names in `runStatusReason`, as for an incomplete
  output (#732). An import stays Loaded with the text as a warning; a
  re-parse reports "failed" and changes no state.
- `flush()` stops at the first property that fails, so one bad property used
  to hold back all later ones for good.
- `FileEDSI::putDataSet` writes `.ecce-meta.put.<pid>.<n>` beside the file
  and renames it, so a full disk leaves the earlier version, or no file. It
  follows a link, and writes in place (putting the old contents back after a
  failure) only for a device or a folder that takes no new files. A failed
  append puts the cut-off end back, since each retry of a time-step property
  would cut another piece off.
- **An output is stored twice** when its primary and parse file are the same
  (ECCE-QM, for one): the last try decides whether it is reported. The
  full-disk test links the output to `/dev/full`; the link must survive the
  first try, or the second writes a whole file to the real disk.
- `JobCatchUp::run` drops a record only when the calculation is gone, not
  when its data server does not answer.
- Not covered: a DAV append whose answer is lost may be stored twice.
- Tests: `ctest -R 'launch_store_write_fails|^filedsi$'`.
