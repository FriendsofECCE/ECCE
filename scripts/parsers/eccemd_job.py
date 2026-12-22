#!/usr/bin/env python3
"""ECCE-MD's part of the job script; gensub calls job() for the code ECCE-MD."""

NORMAL_END = '^ecce-md finished normally'


def job(gensub):
    # Shipped with ECCE like ecce-qm, so no CONFIG file names it; ECCE_ECCEMD
    # or an "ecce-md:" line in CONFIG.<machine> replaces the copy in bin.
    # A minimisation out of steps exits 241, as ecce-qm does.
    exe = gensub.config[gensub.v['lccode']] or gensub.v['ecceHome'] + '/bin/ecce-md'
    text = gensub.pathVar('eccemd', exe, 'ECCE_ECCEMD')
    text += gensub.t(
        'echo "Using ecce-md path: $eccemd" >> @logfile@\n'
        'rm -f eccemd.gro eccemd.rst\n'
        'OMP_NUM_THREADS=@totalprocs@\nexport OMP_NUM_THREADS\n')
    command = gensub.userCmd('ecce-mdcommand')
    return text + (command + '\n' if command else gensub.t('"$eccemd" @inFile@ > @outFile@ 2>&1\n'))
