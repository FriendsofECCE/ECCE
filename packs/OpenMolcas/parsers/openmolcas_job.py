"""The lines of the job script that run OpenMolcas; gensub calls job()."""

NORMAL_END = 'Happy landing!'


def job(gensub):
    text = gensub.pathVar('pymolcas', gensub.config[gensub.v['lccode']], 'ECCE_OPENMOLCAS')
    # Its scratch files stay in the run directory unless the site says where.
    # pymolcas creates only $MOLCAS_WORKDIR/<project>, not $MOLCAS_WORKDIR itself.
    text += ('MOLCAS_WORKDIR=${MOLCAS_WORKDIR:-$PWD/molcas-scratch}\nexport MOLCAS_WORKDIR\n'
             'mkdir -p "$MOLCAS_WORKDIR"\n'
             'OMP_NUM_THREADS=@totalprocs@\nexport OMP_NUM_THREADS\n')
    return text + gensub.t('"$pymolcas" $inFile > $outFile 2>&1\n')
