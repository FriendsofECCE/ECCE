#!/usr/bin/env python3
"""ECCE-MD's part of the job script; gensub calls job() for the code ECCE-MD."""
import live_frames

NORMAL_END = '^ecce-md finished normally'


# eccemd.geomtrace reads this file: the input, which says what each site is, and
# at most 101 whole frames, every n-th and the last. A run that was stopped can
# end inside a frame. All frames stay in the run directory.
FRAMES = """mdStatus=$?
if [ -s eccemd.gro ]; then
  lines=$(wc -l < eccemd.gro)
  { cat @inFile@; echo; echo ECCE-TRAJ; awk -v lines="$lines" '
    NR == 1 { title = $0; next }
    NR == 2 { size = $1 + 3; n = int(lines / size); every = n > 101 ? int((n - 2) / 100) + 1 : 1
              if (n > 0) print title }
    { i = int((NR - 1) / size) }
    i < n && (i % every == 0 || i == n - 1)' eccemd.gro; } > ecce-parse-traj.txt
fi
"""

# The speeds and displacements of the Speed Distribution and Displacement panels.
# mdanalysis is ECCE's own: a host without it logs a line, and ECCE makes the file
# from the trajectory it fetches. Nothing here changes the status of the job.
ANALYSIS = """if [ "$mdStatus" -eq 0 ] && [ -s eccemd.gro ] && ! grep -q '^runtype *minimize' @inFile@; then
  [ -x "$mda" ] || mda=$(command -v ecce-mdanalysis 2>/dev/null)
  if [ -z "$mda" ] || [ ! -x "$mda" ]; then
    echo "MD analysis skipped: ECCE's mdanalysis is not installed on this host" >> @logfile@
  elif "$mda" --eccemd @inFile@ --traj eccemd.gro --out ecce-parse-md.txt > ecce_md.out 2>&1; then
    [ ! -s ecce-parse-md.txt ] || echo "MD analysis: ecce-parse-md.txt written" >> @logfile@
  else
    echo "MD analysis failed: $(tail -n 1 ecce_md.out)" >> @logfile@
    rm -f ecce-parse-md.txt
  fi
fi
"""


# The frames of the running job (#752).
LIVE = dict(
    file='eccemd.gro', countLine=2, extra=3, ready='true', head='cat @inFile@; echo; echo ECCE-TRAJ',
    planned="""awk '$1 == "runtype" { type = $2 } { v[$1] = $2 }
  END { n = type == "md" ? v["steps"] + v["equilibration_steps"] : v["min_steps"]; e = v["trajectory_every"]
        printf "%d\\n", (e ? n / e + 1 : 0) }' @inFile@""")


def job(gensub):
    # Shipped with ECCE like ecce-qm, so no CONFIG file names it; ECCE_ECCEMD
    # or an "ecce-md:" line in CONFIG.<machine> replaces the copy in bin.
    # A minimisation out of steps exits 241, as ecce-qm does.
    exe = gensub.config[gensub.v['lccode']] or gensub.v['ecceHome'] + '/bin/ecce-md'
    text = gensub.pathVar('eccemd', exe, 'ECCE_ECCEMD')
    text += gensub.t(
        'echo "Using ecce-md path: $eccemd" >> @logfile@\n'
        'rm -f eccemd.gro eccemd.rst ecce-parse-traj.txt ecce-parse-md.txt\n'
        'OMP_NUM_THREADS=@totalprocs@\nexport OMP_NUM_THREADS\n')
    command = gensub.userCmd('ecce-mdcommand')
    run = command + '\n' if command else gensub.t('"$eccemd" @inFile@ > @outFile@ 2>&1\n')
    text += gensub.t(live_frames.loop(**LIVE)) + run + live_frames.STOP
    text += gensub.t(FRAMES)
    text += gensub.pathVar('mda', gensub.v['ecceHome'] + '/bin/mdanalysis', 'ECCE_MDANALYSIS')
    return text + gensub.t(ANALYSIS) + '(exit "$mdStatus")\n'
