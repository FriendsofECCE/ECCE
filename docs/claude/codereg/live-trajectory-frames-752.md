---
type: map
title: "Frames of a running MD job: an append-only live file, Follow=yes, and Replace=yes so the final trajectory takes their place (#752)"
area: codereg
paths: [scripts/gensub, scripts/parsers/gromacs.desc, scripts/parsers/gromacs.livetrace, scripts/parsers/live_frames.py, scripts/parsers/lammps_job.py, scripts/parsers/eccemd_job.py, scripts/parsers/lammps.livetrace, scripts/parsers/eccemd.livetrace, src/comm/commxt/JobParser.C, src/dsm/edsiimpl/DavPropCache.C, src/dsm/edsiimpl/PropertyTask.C, tests/parsers/live_frames_test.py, tests/parsers/live_frames_md_test.py, tests/launch/live_store_test.py]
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
  `ECCE-TRAJ end`. For GROMACS it gives the code's own script new frames only.
  The scripts of LAMMPS and ECCE-MD carry state from frame to frame (which image
  a molecule is drawn in) and need the head: with `carries=True` they get the
  whole text each time and only the output behind what was printed is passed on.
- **`live_frames.py` stays in the install, `<code>.livetrace` and
  `<code>.geomtrace` are in the pack**: look for the script in the folder of
  `sys.argv[0]`, not of `live_frames.py`.
- `live_frames.loop()` is the sh part of LAMMPS and ECCE-MD. It reads only what is
  new, up to the size measured first, so a half-written line is never taken.
  LAMMPS' head needs the first row of the table, which comes behind the first frame.
- In awk, `printf "%d", a > b ? c : d` writes to a file named after b.
- `ecce-live-traj.state` is replaced only after the frames are appended to
  `ecce-live-traj.txt` (awk writes `.next`, `mv` after `cat`). Written by awk's END
  directly, a busy machine showed a state naming frames the file did not have
  yet (live_frames_md_test's slow `cat` reproduces it).
