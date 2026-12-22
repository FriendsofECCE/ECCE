#!/usr/bin/env python3
"""ECCE-MD's part of the job script; gensub calls job() for the code ECCE-MD."""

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
(exit "$mdStatus")
"""


def job(gensub):
    # Shipped with ECCE like ecce-qm, so no CONFIG file names it; ECCE_ECCEMD
    # or an "ecce-md:" line in CONFIG.<machine> replaces the copy in bin.
    # A minimisation out of steps exits 241, as ecce-qm does.
    exe = gensub.config[gensub.v['lccode']] or gensub.v['ecceHome'] + '/bin/ecce-md'
    text = gensub.pathVar('eccemd', exe, 'ECCE_ECCEMD')
    text += gensub.t(
        'echo "Using ecce-md path: $eccemd" >> @logfile@\n'
        'rm -f eccemd.gro eccemd.rst ecce-parse-traj.txt\n'
        'OMP_NUM_THREADS=@totalprocs@\nexport OMP_NUM_THREADS\n')
    command = gensub.userCmd('ecce-mdcommand')
    text += command + '\n' if command else gensub.t('"$eccemd" @inFile@ > @outFile@ 2>&1\n')
    return text + gensub.t(FRAMES)
