#!/usr/bin/env python3
"""ECCE-PW's part of the job script; gensub calls job() for the code ECCE-PW."""

NORMAL_END = '^ecce-pw finished normally'

# The files go next to the input, which names them without a folder: the run
# directory then has all that the calculation used.
FILES = """for pwfile in $(awk '$1 == "pseudo" { print $3 }' @inFile@); do
  cp "$pseudodojo/$(awk '$1 == "functional" { print $2 }' @inFile@)/$pwfile" . || exit 1
done
"""


def job(gensub):
    # Shipped with ECCE like ecce-md: ECCE_ECCEPW or an "ecce-pw:" line in
    # CONFIG.<machine> replaces the copy in bin.
    home = gensub.v['ecceHome']
    exe = gensub.config[gensub.v['lccode']] or home + '/bin/ecce-pw'
    text = gensub.pathVar('eccepw', exe, 'ECCE_ECCEPW')
    text += gensub.pathVar('pseudodojo', home + '/data/client/pseudodojo', 'ECCE_PSEUDODOJO')
    text += gensub.t(
        'echo "Using ecce-pw path: $eccepw" >> @logfile@\n' + FILES +
        'OMP_NUM_THREADS=@totalprocs@\nexport OMP_NUM_THREADS\n')
    command = gensub.userCmd('ecce-pwcommand')
    return text + (command + '\n' if command else gensub.t('"$eccepw" @inFile@ > @outFile@ 2>&1\n'))
