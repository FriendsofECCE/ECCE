"""The lines of the job script that run Psi4; gensub calls job()."""

NORMAL_END = 'Psi4 exiting successfully'


def job(gensub):
    text = gensub.pathVar('psi4', gensub.config[gensub.v['lccode']], 'ECCE_PSI4')
    # Its large files stay in the run directory unless the site says where.
    text += 'PSI_SCRATCH=${PSI_SCRATCH:-$PWD}\nexport PSI_SCRATCH\n'
    return text + gensub.t('"$psi4" -n @totalprocs@ -i $inFile -o $outFile 2>&1\n')
