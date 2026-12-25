#!/usr/bin/env python3
"""ECCE-SE's part of the job script; gensub calls job() for the code ECCE-SE."""

NORMAL_END = '^end_of_output'


def job(gensub):
    # Shipped with ECCE like ecce-qm: ECCE_ECCESE or an "ecce-se:" line in
    # CONFIG.<machine> replaces the copy in bin.
    exe = gensub.config[gensub.v['lccode']] or gensub.v['ecceHome'] + '/bin/ecce-se'
    text = gensub.pathVar('eccese', exe, 'ECCE_ECCESE')
    text += gensub.t(
        'echo "Using ecce-se path: $eccese" >> @logfile@\n'
        'OMP_NUM_THREADS=@totalprocs@\nexport OMP_NUM_THREADS\n')
    command = gensub.userCmd('ecce-secommand')
    return text + (command + '\n' if command else gensub.t('"$eccese" @inFile@ > @outFile@ 2>&1\n'))
