---
type: map
title: Batch=yes in a .desc hands a script many blocks in one input
area: codereg
paths: [src/comm/commxt/JobStore.C, src/comm/commxt/JobParser.C, src/dsm/xml/JCode.C, src/dsm/edsiimpl/DavPropCache.C, scripts/parsers/gromacs.desc, scripts/parsers/lammps.desc, scripts/parsers/eccemd.desc]
issues: [545]
---
A script run costs ~22 ms, so 10001 GROMACS frames (energies and times) were
20000 runs, over 7 minutes. The job store collects the blocks of a `Batch=yes`
parse type while the monitor has more to send (at most 2000 blocks or 4 MB)
and stores them after 200 ms without input or before any other result.

- The script must loop over its input and give per block what it gives for one
  block alone: `tests/parsers/batch_test.py`. Only `Frequency=all` gains.
- Every frame is stored; nothing is thinned.
- The restart bookmark moves only when the waiting blocks are stored.
- `DavPropCache::flush` appends the steps of one property in one write, keeps
  only the last value of a scalar, and announces only the last step: a viewer
  that sees a gap reads the property again (`PropertyTask::updateProperty`).
