#!/usr/bin/env python3
"""gmx_run_lines.py: the settings a topology asks for reach the .mdp through the
editor's model, for Martini and for an atomistic force field, and a run with
other settings is told (#1206).  Needs no GROMACS."""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PARSERS = REPO / 'scripts/parsers'
sys.path.insert(0, str(PARSERS))
import gmx_check                                                # noqa: E402
import gmx_run_lines as rl                                      # noqa: E402

TASKS = {'optimize': 'ecceMdOptimize', 'equilibrate': 'ecceMdEquilibrate', 'dynamics': 'ecceMdDynamics',
         'energy': 'ecceMdEnergy'}
CHARMM = '''; ECCE-RUN source = CHARMM36
; ECCE-RUN all coulombtype = PME
; ECCE-RUN all rcoulomb = 1.2
; ECCE-RUN all rvdw = 1.2
; ECCE-RUN all rvdw-switch = 1.0
; ECCE-RUN all vdw-modifier = Force-switch
; ECCE-RUN all DispCorr = no
; ECCE-RUN all constraints = h-bonds
#include "x.itp"
'''
bad = 0


def check(ok, what, more=''):
    global bad
    bad += not ok
    print(('ok    ' if ok else 'FAIL  ') + what + ('' if ok else ': %s' % (more,)))


def model(task):
    """The defaults of an editor: a stored file without what its user had chosen."""
    name = 'minimise.xml' if task == 'optimize' else 'equilibrate.xml'
    text = (REPO / 'tests/lab_inputs/md' / name).read_text()
    text = re.sub(r'(?m)^ *<(Gmx\w+|ShortRangeCutoff|ShortListUpdateFrequency)>.*\n', '', text)
    return re.sub(r'<TaskType>\w+', '<TaskType>' + TASKS[task], text)


def take(folder, task, top):
    (folder / 'model.xml').write_text(model(task))
    new = folder / 'new.xml'
    if new.exists():
        new.unlink()
    r = subprocess.run([sys.executable, PARSERS / 'gmx_run_lines.py', folder / 'model.xml', top, new],
                       text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return r.returncode, r.stdout, new.read_text() if new.exists() else ''


def mdp(folder, xml):
    r = subprocess.run([sys.executable, PARSERS / 'md.gmxtask'], input=xml, text=True, stdout=subprocess.PIPE,
                       env=dict(os.environ, ECCE_HOME=str(REPO)))
    (folder / 'x.mdp').write_text(r.stdout)
    return gmx_check.read_mdp(folder / 'x.mdp')


def reaches(folder, task, top):
    code, said, xml = take(folder, task, top)
    check(code == 0 and 'taken over' in said, '%s: said' % task, said)
    got = mdp(folder, xml)
    wrong = {}
    for name, value in rl.Lines(top.read_text()).step(task).items():
        has = got.get(name, rl.DEFAULTS.get(name, ''))
        if rl.plain(has) != rl.plain(value) and not (name == 'comm-mode' and task == 'optimize'):
            wrong[name] = (value, has)
    check(not wrong, '%s: every setting is in the .mdp' % task, wrong)
    source, other = rl.differences(got, top.read_text())
    check(not other, '%s: nothing differs' % task, other)
    return xml, got


def main():
    with tempfile.TemporaryDirectory() as name:
        folder = Path(name)
        (folder / 'values').write_text('Lipid1=POPC\nShare1=70\nLipid2=CHOL\nShare2=30\nTemperature=303.15\n')
        subprocess.run([sys.executable, REPO / 'packs/MARTINI/parsers/martini_source.py', folder / 'values',
                        folder / 'built'], stdout=subprocess.DEVNULL, check=True)
        top = folder / 'built/topol.top'
        for task in ('optimize', 'equilibrate', 'dynamics'):
            xml, got = reaches(folder, task, top)
        check('<NVTTemperature>303.15<' in xml and 'ref-t' not in xml and 'tc-grps' not in xml,
              'temperature and groups are in their fields, not among the extra lines')
        check(got['tau-t'] == '1 1' and got['tc-grps'] == 'Membrane Solvent', 'one value for each group', got.get('tau-t'))
        default = mdp(folder, model('dynamics'))
        text = ' '.join(t for t, _ in gmx_check.force_field_checks(default, top))
        check('Martini 3' in text and 'coulombtype is usually reaction-field, this run has PME' in text,
              'the default settings are told', text)
        check(all(not stop for _, stop in gmx_check.force_field_checks(default, top)), 'as a warning, not an error')
        slow = dict(got, dt='0.01', nsteps='500', **{'ref-t': '330 330'})
        check(not rl.differences(slow, top.read_text())[1], 'a shorter step, run or another temperature is the user\'s choice')
        check(rl.differences(dict(got, dt='0.03'), top.read_text())[1], 'a longer step is told')

        top = folder / 'charmm.top'
        top.write_text(CHARMM)
        for task in ('energy', 'optimize', 'dynamics'):
            xml, got = reaches(folder, task, top)
        check('<DataSteps> 50000<' in xml and '<TimeStep> 0.002<' in xml, 'what the topology does not name stays')

        plain = folder / 'plain.top'
        plain.write_text('; a topology\n[ system ]\nx\n')
        code, said, xml = take(folder, 'dynamics', plain)
        check(code == 0 and not said and not xml, 'without the lines nothing changes', said)
        check(not gmx_check.force_field_checks(default, plain), 'nor is anything told')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
