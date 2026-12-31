#!/usr/bin/env python3
"""ECCE-SE bond orders: the Mayer bond orders of the final density, in the
block of ECCE-QM, so that the Viewer's Bond Orders panel shows them.

    bond_orders_test.py ecce-se
With xtb on the PATH its bond orders (file wbo) of the same molecules are
compared as well; without it that part is skipped.
"""
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
PARSERS = ROOT / 'scripts' / 'parsers'
sys.path[:0] = [str(ROOT / 'tests' / 'parsers'), str(PARSERS)]
from eccejobmonitor_sim import read_desc, replay, run_parser, parse_parser_output  # noqa: E402
from propsize_test import classes, check_record  # noqa: E402
failed = 0


def check(ok, what, detail=''):
    global failed
    ok = bool(ok)
    failed += not ok
    print('ok  ' if ok else 'FAIL', what, '' if ok else detail)
    return ok


def atoms_of(name):
    rows = (HERE / 'molecules' / (name + '.xyz')).read_text().splitlines()[2:]
    return [(r.split()[0], [float(x) for x in r.split()[1:4]]) for r in rows if r.strip()]


def run(name, work):
    rows = '\n'.join('%s %r %r %r' % (s, *p) for s, p in atoms_of(name))
    Path(work, name + '.sein').write_text('runtype energy\ngeometry\n%s\nend\n' % rows)
    done = subprocess.run([sys.argv[1], name + '.sein'], cwd=work, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, timeout=120)
    text = done.stdout.decode().replace('\r\n', '\n')
    check(done.returncode == 0, name + ': it runs', text[-300:])
    return text


def orders(text):
    """{(i, j): (distance, order)}, atoms counted from 1."""
    block = re.search(r'^begin bond_orders mayer\b.*\n([\s\S]*?)^end bond_orders', text, re.M)
    if not block:
        return None
    out = {}
    for line in block.group(1).splitlines():
        f = line.split()
        out[(int(f[0]) + 1, int(f[1]) + 1)] = (float(f[4]), float(f[5]))
    return out


def monitor(text):
    """What the job monitor sends for this output with the BONDORDER entry of eccese.desc."""
    work = tempfile.mkdtemp(prefix='eccese-bondorder-')
    try:
        entry = re.search(r'^(?:\[\w+\])*\[BONDORDER\](?:\[\w+\])*\n.*?^\[END\]\n',
                          (PARSERS / 'eccese.desc').read_text(), re.M | re.S)
        if not entry:
            return ''
        script = re.search(r'^Script=(.*)$', entry[0], re.M)[1]
        shutil.copy(PARSERS / script, work)
        Path(work, 't.desc').write_text(entry[0])
        Path(work, 'w.seout').write_text(text)
        out = os.path.join(work, 'out')
        subprocess.run([sys.executable, str(ROOT / 'scripts' / 'eccejobmonitor'),
                        '-commType', 'stdio', '-monitoringMode', 'post', '-jobOutputFile', 'w.seout',
                        '-parseDescriptorFile', 't.desc', '-parseTypes', 'ALL', '-outputFile', out,
                        '-calcName', 'p', '-logFile', os.path.join(work, 'log'), '-filesToTransfer', '',
                        '-importDir', work + os.sep, '-timePauseReadLine', '1', '-timePauseJobExist', '1',
                        '-timePauseFileExist', '1', '-timePauseFileExistStat', '1'],
                       cwd=work, stdin=subprocess.DEVNULL, capture_output=True, timeout=100)
        with open(out, 'rb') as f:
            return f.read().decode('utf-8', 'replace').replace('\002', '\n')
    finally:
        shutil.rmtree(work, ignore_errors=True)


def xtb_orders(name, work):
    d = Path(work, 'xtb-' + name)
    d.mkdir()
    subprocess.run(['xtb', str(HERE / 'molecules' / (name + '.xyz')), '--gfn', '2', '--norestart'],
                   cwd=d, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    out = {}
    if (d / 'wbo').exists():
        for line in (d / 'wbo').read_text().splitlines():
            f = line.split()
            if len(f) == 3:
                out[tuple(sorted((int(f[0]), int(f[1]))))] = float(f[2])
    return out


NAMES = ['h2', 'water', 'formaldehyde', 'benzene', 'glycine']
with tempfile.TemporaryDirectory(prefix='eccese_bo_') as work:
    texts = {n: run(n, work) for n in NAMES}
    got = {n: orders(t) for n, t in texts.items()}
    for n in NAMES:
        check(got[n] is not None, n + ': a bond_orders block', texts[n][-300:])
    if any(g is None for g in got.values()):
        sys.exit(1)

    for n in NAMES:
        atoms = atoms_of(n)
        check(all(abs(d - math.dist(atoms[i - 1][1], atoms[j - 1][1])) < 1e-4 for (i, j), (d, _) in got[n].items()),
              n + ': distances of the geometry')
        check(all(o > 0.1 for _, o in got[n].values()), n + ': only orders above 0.1 are listed')

    # One orbital on each atom and two electrons: exactly one bond.
    check(list(got['h2']) == [(1, 2)] and abs(got['h2'][(1, 2)][1] - 1) < 1e-3, 'H2: order 1', got['h2'])
    w = got['water']
    check(set(w) == {(1, 2), (1, 3)} and abs(w[(1, 2)][1] - w[(1, 3)][1]) < 2e-4 and 0.85 < w[(1, 2)][1] < 1.0,
          'water: two equal O-H single bonds, no H-H', w)
    f = got['formaldehyde']
    co = [o for (i, j), (_, o) in f.items() if {atoms_of('formaldehyde')[i - 1][0], atoms_of('formaldehyde')[j - 1][0]} == {'C', 'O'}]
    check(len(co) == 1 and 1.6 < co[0] < 2.2, 'formaldehyde: a C=O double bond', f)
    b = got['benzene']
    sym = [s for s, _ in atoms_of('benzene')]
    cc = [o for (i, j), (_, o) in b.items() if sym[i - 1] == sym[j - 1] == 'C']
    ch = [o for (i, j), (_, o) in b.items() if {sym[i - 1], sym[j - 1]} == {'C', 'H'}]
    check(len(cc) >= 6 and sorted(cc)[-6] > 1.3 and max(cc) < 1.5 and max(cc) - sorted(cc)[-6] < 0.01,
          'benzene: six aromatic C-C bonds of order about 1.4', cc)
    check(len(ch) == 6 and all(0.9 < o < 1.0 for o in ch), 'benzene: six C-H single bonds', ch)

    # The monitor forwards the raw block; the client runs ecceqm.parse on it (JobParser::storeProperty).
    # Message fields are NUL-separated (MSG_SEP); only the block's own lines end in newlines.
    sent = monitor(texts['water'])
    check(re.search(r'\0BONDORDER\0\d+\0begin bond_orders mayer\b.*\n0 1 O H [\d.]+ [\d.]+\n0 2 O H [\d.]+ [\d.]+\n'
                    r'end bond_orders', sent),
          'eccese.desc: the job monitor sends the water bond_orders block as BONDORDER', sent[:400].replace('\0', '|'))
    seout = Path(work, 'water-client.seout')
    seout.write_text(texts['water'])
    desc = read_desc(str(PARSERS / 'eccese.desc'))
    result = replay(desc, str(seout))
    recs = [r for e in desc.live_entries() if e.type == 'BONDORDER' for b in result.delivered_for(e)
            for r in parse_parser_output(run_parser(str(PARSERS), e, b)[0])]
    if check(len(recs) == 1 and recs[0]['key'] == 'BONDORDER', 'client: ecceqm.parse makes one BONDORDER record', recs):
        rec = recs[0]
        bad, note = check_record(rec, classes().get('BONDORDER'))
        check(not bad and not note, 'client: BONDORDER size fits its property class', (bad, note, rec['sections']))
        check(' '.join(rec['sections'].get('size', [])).split() == ['2', '2']
              and ' '.join(rec['sections'].get('rowlabels', [])).split() == ['O1-H2', 'O1-H3'],
              'client: water rows O1-H2 and O1-H3, two columns', rec['sections'])

    if shutil.which('xtb'):
        for n in NAMES:
            ref = {k: o for k, o in xtb_orders(n, work).items() if o > 0.1}
            mine = {k: o for k, (_, o) in got[n].items()}
            check(ref and all(k in mine and abs(mine[k] - o) < 2e-3 for k, o in ref.items()),
                  n + ': as xtb', {k: (o, mine.get(k)) for k, o in ref.items()})
    else:
        print('skip comparison with xtb: not on the PATH')

print('%d failed' % failed)
sys.exit(1 if failed else 0)
