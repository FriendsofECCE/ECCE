---
type: pitfall
title: "Asking for a missing scan or IRC property copies and parses the whole results.h5 (#1299)"
area: services
paths: ["src/apps/organizer/CompareEnergiesGather.C", "src/dsm/edsiimpl/PropertyTask.C", "src/dsm/edsiimpl/SftpEDSI.C", "src/tdat/chemistry/ResultsFromCalc.C", "tests/apps/ssh_folder_table_test.py"]
issues: [1299, 883, 928]
---
- `PropertyTask::getProperty` of a missing IRC*, SCAN*, GEOMTRACE, TEVEC or
  VIB* key falls back to `results.h5` (#883). The folder table's Total energy
  asks every calculation for IRCENERGY, IRCCOORD and SCANENERGY, so each
  ordinary calculation had its whole file copied (one round trip each in an
  SSH folder, on the window's thread) and parsed, also in a local folder.
- `finalEnergyOf` therefore lists the stored names once
  (`PropertyTask::storedPropertyNames`) and reads only those. It opens the
  file only where a path can be in it alone: run type IRC, or no GEOMTRACE
  and TEVEC stored and a run type that is not a single structure.
- Rule: code run for every row must not call `getProperty` for a key that is
  usually absent; ask `storedPropertyNames` first.
- The names are kept for a finished calculation on a server, until
  its metadata is read again, its state changes or its property cache is
  flushed; a table redrawn outside the folder's listing would otherwise
  cost a script per row.
- Each SftpEDSI operation writes a scratch copy of the directory tree, so a
  call answered from the Batch cache is not free: a known calculation is
  mirrored once, and VDoc uses one metadata read for its names and values.
- Test: `apps_ssh_folder_table` (60 calculations through `fakessh`): copies
  and scripts counted, energies compared, a calculation finishing while shown.
