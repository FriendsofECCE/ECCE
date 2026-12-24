#!/usr/bin/env python3
"""A Batch=yes script given many blocks at once stores what it stores when it
is run once per block (#545), for every code and every such entry."""
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
SCRIPTS = HERE.parents[1] / 'scripts/parsers'
sys.path.insert(0, str(HERE))
import eccejobmonitor_sim as sim  # noqa: E402

THERMO = {
    'lammps': [('MD', '%d 0.5 300.1 -12.5 3.25 -9.25 1.5 1000.0 0.9 0 0 0 0 0 0\n'),
               ('Geometry', '%d 0.5 300.1 -12.5 3.25 -9.25 1.5 1000.0 0.9 0 0 0 0 0 0\n')],
    'eccemd': [('MD', '%d 0.2000 300.1000 -12.500000 3.250000 -9.250000 0.000000 0.000000 1.5000 0 27.1 0.997\n'),
               ('Geometry', '%d -12.500000 3.100000\n')],
}
fails = 0


def run(script, data, runtype, folder):
    # the job store passes: key, run type, ...
    out = subprocess.run([sys.executable, str(SCRIPTS / script), folder, runtype, runtype],
                         input=data, capture_output=True, cwd=folder)
    assert out.returncode == 0, out.stderr
    return out.stdout


def check(name, script, blocks, runtype='MD', folder=None):
    global fails
    with tempfile.TemporaryDirectory(dir=str(HERE)) as tmp:
        Path(tmp, 'lammpsUnits').write_text('real\n')
        single = b''.join(run(script, b, runtype, tmp) for b in blocks)
        ok = single == run(script, b''.join(blocks), runtype, tmp) and single
    print('%s  %s: %d blocks' % ('ok  ' if ok else 'FAIL', name, len(blocks)))
    fails += not ok


batched = set()
for code in ('gromacs', 'lammps', 'eccemd'):
    desc = sim.read_desc(str(SCRIPTS / (code + '.desc')))
    for entry in desc.entries:
        if entry.rules.get('batch') == 'yes':
            batched.add(entry.script)
assert batched == {'gromacs.energy', 'gromacs.time', 'lammps.thermo', 'eccemd.thermo'}, batched

desc = sim.read_desc(str(SCRIPTS / 'gromacs.desc'))
long_blocks = {}
for log in ('water_md', 'water_em', 'water_npt'):
    result = sim.replay(desc, str(HERE / 'fixtures/gromacs' / (log + '.log')))
    for script in ('gromacs.energy', 'gromacs.time'):
        blocks = [b.text.encode('utf-8', 'surrogateescape') for b in result.blocks if b.entry.script == script]
        if script == 'gromacs.time' or blocks:
            check(log + ' ' + script, script, blocks)
        long_blocks[script] = blocks
for code, rows in THERMO.items():
    for runtype, row in rows:
        check('%s %s' % (code, runtype), code + '.thermo', [(row % n).encode() for n in range(4)], runtype)

with tempfile.TemporaryDirectory(dir=str(HERE)) as tmp:
    start = time.time()
    for script, blocks in long_blocks.items():
        out = run(script, (b''.join(blocks) * (10001 // len(blocks) + 1)), 'MD', tmp)
        n = out.count(b'key: TEVEC\n') + out.count(b'key: TIMEVEC\n')
        if n < 10001:
            print('FAIL  %s: %d of 10001 frames' % (script, n))
            fails += 1
    print('      10001 frames, energies and times: %.2f s' % (time.time() - start))

# The job store's own batch and entry reader, with a script that fails.
with tempfile.TemporaryDirectory(dir=str(HERE)) as tmp:
    exe = str(Path(tmp, 'batchstore'))
    try:
        built = subprocess.run(['g++', '-std=c++17', '-I' + str(HERE.parents[1] / 'include'),
                                '-o', exe, str(HERE / 'batchstore.C')]).returncode == 0
    except FileNotFoundError:
        built = None
        print('skip  batchstore: no g++')
    if built is not None and (not built or subprocess.run([exe, tmp]).returncode):
        fails += 1
print('%d failure(s)' % fails)
sys.exit(1 if fails else 0)
