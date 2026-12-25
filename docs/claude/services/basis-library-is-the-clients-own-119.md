---
type: rule
title: "Every session reads the installed basis set library; the server's copy is for older clients"
area: services
section: "The two background services (\"the server\")"
paths: ["src/dsm/edsiimpl/EDSIServerCentral.C", "src/apps/davutils/load_tgbs.C", "packaging/dataserver/ecce-dataserver-start", "tests/filedsi/run_tests.py"]
issues: [119, 216]
---
`EDSIServerCentral::getDefaultBasisSetLibrary()` is the one place that decides.
It answers the installed `data/admin/basissets` unless `<BasisSet>` has a
non-standard path or the installation has no library. `verifyinput`, gensub
and ECCE-QM always read the installed one, so a stale server copy made Verify
report a potential that choosing the set again did not cure.

- Do not compare versions with the server there: `ICalcUtils` calls it from a
  static initializer, before any login.
- The server's copy changes only when `ecce-dataserver-start` runs; a package
  update does not run it. Keep the copy: clients before this change read it.
- To write to the server's library use `getConfiguredBasisSetLibrary()`.
- `checkServerSetup()` asks its server connection only for addresses of that
  same kind; a `file://` URL on the DAV connection fails the whole start.
