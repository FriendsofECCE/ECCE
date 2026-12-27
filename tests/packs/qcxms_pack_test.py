#!/usr/bin/env python3
"""The QCxMS pack (#1224): it builds; ai.qcxms writes tests/packs/qcxms/*.qcxmsin
(--write renews them) and refuses a charged molecule; qcxms.spectrum reads the
made-up spectra there (JCAMP-DX and two columns); the job lines split the input.
QCxMS itself is not run.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from packs_lib import Checker, REPO         # noqa: E402

PACK = REPO / 'packs/QCxMS'
DATA = REPO / 'tests/packs/qcxms'
ENV = dict(os.environ, PYTHONPATH=str(REPO / 'scripts/parsers'))
WATER = 'O 0.0 0.0 0.1173\nH 0.0 0.7572 -0.4692\nH 0.0 -0.7572 -0.4692\n'
# name: (theory, charge, settings)
CASES = {
    'water_gfn2': ('GFN2-xTB', '0', {}),
    'water_gfn1_settings': ('GFN1-xTB', '0', {'ES.Theory.QCxMS.Trajectories': '50', 'ES.Theory.QCxMS.MaxTime': '10',
                                              'ES.Theory.QCxMS.ImpactEnergy': '40', 'ES.Theory.QCxMS.EnergyPerAtom': '0.8'}),
}
check = Checker()


def generate(work, theory, charge, more):
    values = dict({'title': 'test', 'Charge': charge, 'Category': 'SE', 'Theory': theory,
                   'RunType': 'Mass Spectrum (EI)'}, **more)
    (work / 'c.param').write_text(''.join('%s: %s\n' % v for v in values.items()))
    (work / 'c.frag').write_text('title: test\nnum_atoms: 3\natom_info: symbol cart\natom_list:\n' + WATER)
    (work / 'c.qcxmsin').write_text((PACK / 'parsers/qcxms.tpl').read_text())
    done = subprocess.run([sys.executable, str(PACK / 'parsers/ai.qcxms'), '-p', '-f', '-n', 'c', '-t', 'c.qcxmsin'],
                          cwd=str(work), env=ENV, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return done.returncode, done.stdout, (work / 'c.qcxmsin').read_text()


def spectrum(path):
    out = subprocess.run([sys.executable, str(PACK / 'parsers/qcxms.spectrum')], input=path.read_text(),
                         stdout=subprocess.PIPE, universal_newlines=True, check=True).stdout.split('\n')
    labels = out[out.index('rowlabels:') + 1].split()
    values = out[out.index('values:') + 1:out.index('END')]
    return out[0], {int(m): float(v) for m, v in zip(labels, values)}


class Gensub:
    """What job() uses of gensub."""
    v = {'lccode': 'qcxms'}
    config = {'qcxms': '/opt/qcxms/bin/qcxms'}

    @staticmethod
    def pathVar(var, path, env):
        return '%s=%s\n' % (var, path)

    @staticmethod
    def t(text):
        return text.replace('@totalprocs@', '4')


def main():
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        for name, case in CASES.items():
            rc, out, deck = generate(work, *case)
            if '--write' in sys.argv:
                (DATA / (name + '.qcxmsin')).write_text(deck)
            check(rc == 0 and deck == (DATA / (name + '.qcxmsin')).read_text(), 'input of ' + name, out + deck)
        if '--write' in sys.argv:
            return 0
        rc, out, deck = generate(work, 'GFN2-xTB', '1', {})
        check(rc != 0 and 'neutral' in out, 'a charged molecule is refused with the reason', out)

        out = subprocess.run([sys.executable, str(REPO / 'tools/packs/build_pack.py'), str(PACK / 'pack.txt'), folder],
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        check(out.returncode == 0 and (work / 'QCxMS-0.1.0.zip').exists(), 'the pack builds', out.stdout)

        key, sticks = spectrum(DATA / 'made_up.jdx')
        check(key == 'key: MSSPECTRUM' and min(sticks) == 15 and max(sticks) == 86 and len(sticks) == 72,
              'JCAMP-DX: a row per m/z from the lightest to the heaviest peak', str(sticks))
        check(sticks[43] == 100.0 and sticks[29] == 15.0 and sticks[86] == 20.0 and sticks[44] == 0.0,
              'JCAMP-DX: peaks within one m/z add up, base peak 100, 0 between', str(sticks))
        key, sticks = spectrum(DATA / 'made_up.csv')
        check(sticks[58] == 100.0 and sticks[43] == 50.0 and sticks[86] == 25.0, 'two columns with a header line',
              str(sticks))

        sys.path.insert(0, str(PACK / 'parsers'))
        import qcxms_job
        text = qcxms_job.job(Gensub())
        check('xargs -P 4' in text and '--prod' in text and qcxms_job.NORMAL_END in text, 'job lines', text)
        # The two sed lines split the deck into qcxms.in and coord.
        split = [l for l in text.splitlines() if l.startswith('sed ')]
        (work / 'run').mkdir()
        (work / 'run/in').write_text((DATA / 'water_gfn2.qcxmsin').read_text())
        subprocess.run(['sh', '-c', 'inFile=in\n' + '\n'.join(split)], cwd=str(work / 'run'), check=True)
        qin, coord = (work / 'run/qcxms.in').read_text(), (work / 'run/coord').read_text()
        check(qin.split() == ['xtb2', 'ei', 'tmax', '5', 'eimp0', '70', 'ieeatm', '0.6'], 'qcxms.in', qin)
        check(coord.startswith('$coord\n') and coord.rstrip().endswith('$end') and coord.count('\n') == 5,
              'coord', coord)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
