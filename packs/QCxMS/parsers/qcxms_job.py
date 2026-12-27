"""The lines of the job script that run QCxMS; gensub calls job().

QCxMS runs in three programs: qcxms samples the ground state and prepares one
folder per trajectory (TMPQCXMS/TMP.n), `qcxms --prod` runs each trajectory,
plotms turns the collected results into the spectrum.  plotms is looked for
beside qcxms unless ECCE_PLOTMS names it.
"""

NORMAL_END = 'ECCE: mass spectrum written'


def job(gensub):
    text = gensub.pathVar('qcxms', gensub.config[gensub.v['lccode']], 'ECCE_QCXMS')
    text += 'plotms=${ECCE_PLOTMS:-`dirname "$qcxms"`/plotms}\n'
    # Trajectories run side by side, one thread each.
    text += 'OMP_NUM_THREADS=1; export OMP_NUM_THREADS\n'
    # The input is qcxms.in followed by a $coord block, which goes to coord.
    text += "sed -n '/^\\$coord/q;p' $inFile > qcxms.in\n"
    text += "sed -n '/^\\$coord/,/^\\$end/p' $inFile > coord\n"
    text += 'rm -rf TMPQCXMS tmpqcxms.res qcxms.mspec\n'
    text += '"$qcxms" > $outFile 2>&1\n'
    text += gensub.t('ls -d TMPQCXMS/TMP.* 2>/dev/null | xargs -P @totalprocs@ -I{} '
                     '''sh -c 'cd "$1" && "$0" --prod > qcxms.out 2>&1' "$qcxms" {}\n''')
    text += 'cat TMPQCXMS/TMP.*/qcxms.res > tmpqcxms.res 2>/dev/null\n'
    text += '"$plotms" >> $outFile 2>&1\n'
    # The spectrum's file name differs between versions; the parser reads either form.
    text += 'for f in result.jdx result.csv; do\n'
    text += '  if [ -s $f ]; then cp $f qcxms.mspec; echo "%s ($f)" >> $outFile; break; fi\n' % NORMAL_END
    text += 'done\n'
    return text
