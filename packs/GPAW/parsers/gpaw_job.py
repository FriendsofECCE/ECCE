"""The lines of the job script that run GPAW; gensub calls job()."""

# The last line ai.gpaw writes into the script; GPAW's log ends alike after a failure.
NORMAL_END = '^ECCE: GPAW script finished'


def job(gensub):
    text = gensub.pathVar('gpaw', gensub.config[gensub.v['lccode']], 'ECCE_GPAW')
    if float(gensub.v['totalprocs']) > 1:
        return text + gensub.t('"$gpaw" -P @totalprocs@ python $inFile > $outFile 2>&1\n')
    return text + gensub.t('"$gpaw" python $inFile > $outFile 2>&1\n')
