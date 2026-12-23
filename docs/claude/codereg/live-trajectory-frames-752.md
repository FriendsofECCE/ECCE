---
type: map
title: "Frames of a running MD job: an append-only live file, Follow=yes, and Replace=yes so the final trajectory takes their place (#752)"
area: codereg
paths: [scripts/gensub, scripts/parsers/gromacs.desc, scripts/parsers/gromacs.livetrace, scripts/parsers/live_frames.py, src/comm/commxt/JobParser.C, src/dsm/edsiimpl/DavPropCache.C, src/dsm/edsiimpl/PropertyTask.C, tests/parsers/live_frames_test.py]
issues: [752, 949]
---
- **`ecce-parse-traj.txt` cannot be followed**: the job script rewrites it with
  another stride as the run grows. The same function adds new frames to
  `ecce-live-traj.txt`, with the stride of the *planned* run (`mdout.mdp`) and a
  size limit. Nothing is added in the last call, which may follow a killed one.
- No awk `sprintf` of a whole frame: mawk's buffer is 8 kB. Join strings.
- **`Replace=yes`** (`.desc`; both monitors only accept the key, the job store
  reads it). A `File=` block, or a followed block with offset 0, replaces the
  stored steps of the properties in its brackets. Without it steps are appended,
  and the end file would come behind the live frames. The replacement waits for
  the property's first new step, so a first block without a whole frame is safe.
- The value announced for a replaced property ends in `<?ecce-replaced?>` and
  only the last step is announced: the viewer then reads the property again
  even if the number of steps is the same.
- `live_frames.py` joins frames split between blocks; frames end in
  `ECCE-TRAJ end`. It gives the code's own script new frames only. The scripts of
  LAMMPS and ECCE-MD carry state from frame to frame (which image a molecule is
  drawn in) and a head, so they need the earlier frames as well.
