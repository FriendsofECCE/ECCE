---
type: pitfall
title: "Windows uninstall: a windowless ECCE program left running stops it at a question; RemoveFolderEx removes every file twice"
area: services
paths: ["packaging/windows/make-msi.ps1", "tests/windows/msi-test.ps1", "src/apps/vizthumbnail/VizThumbnailApp.C"]
issues: [815, 356]
---
- **Waiting, not working.** An uninstall of 9.7.1 with `/qb` stood for 84 min
  and ended with 1603. The Application event log (provider
  `Microsoft-Windows-RestartManager`, event 10005, read it as XML) named the
  one program in the way: `vizthumbnail.exe`, whose ECCE had closed before
  sending its request. It now ends by itself after 2 min without a request, and
  the MSI stops it before `InstallValidate`. Any new program without a
  window needs both. ECCE's own windows and running jobs are not stopped:
  there Windows' question is right.
- **Twice per file.** `util:RemoveFolderEx` adds a `*` row for each folder;
  the wildcard matches the installed files as well, so the verbose log has two
  `FileRemove` operations per file. The second is cheap (0.5 ms).
- **The removal itself**: 20 ms a file on a managed Windows 11 machine with two
  antivirus programs (312 s for 15 292 files, evenly over all types), 1 ms on
  CI; that the antivirus is the cause is likely, not proven. So CI's time says little
  about a user's. A deferred `rmdir /S /Q` before `RemoveFiles` clears the
  folder first, and the file pass then finds nothing. Its gain is not yet
  measured on such a machine. It is not undone if the removal fails later.
- **Rollback copies** are deleted in one silent block at the end (`op: End`,
  a fifth of the time on CI). Rollback is off for an uninstall, on for an upgrade.
- An upgrade runs the *old* package's removal, so the gain shows from the
  second upgrade on.
- `msiexec` logs of every CI build: artifact `windows-run`, `msi-run/*.log`.
