#!/usr/bin/env python3
"""The packs that come with ECCE in an install folder with spaces ("C:/Program
Files/ECCE", "/Applications/ECCE 9.app", #475).  gensub (and the job script it
writes, with stand-in programs), the launch step, the parse scripts and the
importers must give there what they give in an install folder without spaces."""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / 'parsers')]
from packs_lib import Sandbox, Checker, REPO         # noqa: E402
from eccejobmonitor_sim import read_desc, replay      # noqa: E402
sys.path.insert(0, str(REPO / 'tools' / 'packs'))
import build_pack                                    # noqa: E402

check = Checker()
FIXTURES = REPO / 'tests/parsers/fixtures'
# Code, its pack, input file, an output to parse, its importer and its output.
CASES = (
    ('MOPAC', 'MOPAC', 'ch4.mop', 'PM7\nmethane\n\nH 0 0 0\nH 0 0 0.74\n', 'mopac/ch4_opt.out', 'MOPAC.expt'),
    ('ORCA', 'ORCA', 'h2o.inp', '! HF def2-SVP\n* xyz 0 1\nH 0 0 0\nH 0 0 0.74\n*\n', 'orca/h2o_opt.out', 'ORCA.expt'),
    ('QuantumESPRESSO', 'QuantumESPRESSO', 'si.pwin', None, 'qe/si_scf.pwout', 'QuantumESPRESSO.expt'),
    ('GROMACS', 'GROMACS', 'md.mdp', 'integrator = md\nnsteps = 10\n', None, None),
)
# Prints its arguments and leaves what the scripts look for after a run.
PROGRAM = '#!/bin/sh\necho "RUN $# $*" >> ran.txt\necho "RUN $# $*"\nexit 0\n'


def install(home):
    """What a package lays down: the tree without the packs' files, and the packs."""
    ignore = shutil.ignore_patterns('__pycache__')
    shutil.copytree(str(REPO / 'scripts'), str(home / 'scripts'), ignore=ignore)
    shutil.copytree(str(REPO / 'siteconfig'), str(home / 'siteconfig'), ignore=ignore)
    for part in ('cap', 'config'):
        shutil.copytree(str(REPO / 'data/client' / part), str(home / 'data/client' / part), ignore=ignore)
    for name in build_pack.preinstalled():
        for _, path in build_pack.tree_files(build_pack.read_spec(REPO / 'packs' / name / 'pack.txt')):
            copy = home / Path(path).relative_to(REPO)
            if copy.exists():
                copy.unlink()
    build_pack.unpacked(home / 'data/client/packs')
    (home / 'siteconfig/Machines').write_text('host\thost\tUNSPECIFIED\tUNSPECIFIED\tUNSPECIFIED\n')
    program = home / 'codes/run it'
    if ' ' not in str(home):
        program = home / 'codes/run'
    program.parent.mkdir()
    program.write_text(PROGRAM)
    program.chmod(0o755)
    shutil.copy(str(program), str(program.parent / 'gmx'))
    (home / 'siteconfig/CONFIG.host').write_text(
        ''.join('%s: %s\n' % (code, program) for code, *_ in CASES))


def outcome(home, work, sb):
    """{what: result} of every step for the install in home, run below work."""
    env = {k: v for k, v in sb.env(ECCE_HOME=str(home)).items() if not k.startswith('ECCE_QM')}
    parsers = home / 'scripts/parsers'
    env.update(PYTHONPATH=str(parsers), PYTHONDONTWRITEBYTECODE='1', LC_ALL='C',
               PATH=str(home / 'codes') + os.pathsep + str(parsers) + os.pathsep + env['PATH'])
    said = {}

    def run(what, argv, cwd, data=None):
        proc = subprocess.run([str(a) for a in argv], cwd=str(cwd), env=env, input=data, timeout=600,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        text = proc.stdout.decode('utf-8', 'backslashreplace')
        for path, word in ((home / 'codes/run it', 'PROGRAM'), (home / 'codes/run', 'PROGRAM'),
                           (work, 'WORK'), (home, 'HOME')):
            text = text.replace(str(path), word)
        said[what] = (proc.returncode, text)

    for code, pack, name, deck, output, importer in CASES:
        folder = home / 'data/client/packs' / pack / 'parsers'
        cwd = work / code
        cwd.mkdir(parents=True)
        (cwd / name).write_text(deck or (FIXTURES / 'qe/si_scf.pwin').read_text())
        if code == 'GROMACS':
            for extra in ('conf.gro', 'topol.top'):
                (cwd / extra).write_text('x\n')
        (cwd / 'params').write_text('-H host\n-Q Shell\n-c %s\n-n 2\n-N 1\n-r %s\n-i %s\n-o output.out\n'
                                    '-f submit__host\n' % (code, cwd, name))
        run(code + ': gensub', [sys.executable, home / 'scripts/gensub', '-p', 'params'], cwd)
        run(code + ': the job script', ['sh', './submit__host'], cwd)
        ran = cwd / 'ran.txt'
        said[code + ': the program ran'] = (0 if ran.exists() else 1, '')
        (cwd / 'post').write_text('inputFile: %s\nnumProcs: 2\nnumNodes: 1\nrunDir: %s\nscratchDir: \n'
                                  'machineName: host\n' % (cwd / name, cwd))
        run(code + ': the launch step', [folder / (code_desc(folder) + '.launchpp'), '-p', 'post'], cwd)
        said[code + ': the input after it'] = (0, (cwd / name).read_text())
        blocks = replay(read_desc(str(folder / (code_desc(folder) + '.desc'))),
                        str(FIXTURES / (output or 'gromacs/water_md.log')), errors='surrogateescape').blocks
        for i, block in enumerate(blocks):
            run('%s: %s %d' % (code, block.entry.script, i),
                [folder / block.entry.script, '.', 'Geometry', 'DFT', 'RDFT', '0'], cwd,
                block.text.encode('utf-8', 'surrogateescape'))
        said[code + ': has blocks to parse'] = (0 if blocks else 1, '')
        if importer:
            imported = work / ('import ' + code if ' ' in str(work) else 'import' + code)
            run_import(said, run, imported, folder / importer, FIXTURES / output, code)
    folder = home / 'data/client/packs/G16/parsers'
    run_import(said, run, work / ('import G16' if ' ' in str(work) else 'importG16'), folder / 'Gaussian-16.expt',
               FIXTURES / 'gaussian-16/hcl_ccpvtz_gfinput.log', 'G16')
    return said


def code_desc(folder):
    return next(folder.glob('*.desc')).stem


def run_import(said, run, folder, importer, output, code):
    folder.mkdir()
    shutil.copy(str(output), str(folder))
    run(code + ': the importer', [importer, output.name], folder)
    for path in sorted(folder.iterdir()):
        said['%s: imported %s' % (code, path.name)] = (0, path.read_bytes().decode('latin-1'))


def main():
    if os.name == 'nt':
        print('SKIP: runs job scripts with sh')
        return 77
    sb = Sandbox()
    try:
        plain = sb.root / 'plain'
        install(plain)
        want = outcome(plain, sb.root / 'jobs', sb)
        bad = {k: v for k, v in want.items() if v[0]}
        check(not bad, 'without spaces every step works (%d)' % len(want), bad)
        for name in ('Program Files/ECCE', "Applications/ECCE 9.app", "O'Neil & co/ECCE"):
            home = sb.root / name
            install(home)
            got = outcome(home, sb.root / ('jobs of ' + name.split('/')[0]), sb)
            for code in [c[0] for c in CASES] + ['G16']:
                keys = [k for k in sorted(set(want) | set(got)) if k.startswith(code + ':')]
                bad = {k: (want.get(k), got.get(k)) for k in keys if want.get(k) != got.get(k)}
                check(not bad, '"%s": %s as without spaces (%d results)' % (name, code, len(keys)), bad)
    finally:
        shutil.rmtree(str(sb.root), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
