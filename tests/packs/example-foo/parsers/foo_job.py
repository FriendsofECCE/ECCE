"""The lines of the job script that run foo; gensub calls job()."""

NORMAL_END = 'Foo ends normally'     # printed only by a run that succeeded


def job(gensub):
    path = gensub.config[gensub.v['lccode']]
    return gensub.pathVar('foo', path, 'ECCE_FOO') + gensub.t('"$foo" $inFile > $outFile 2>&1\n')
