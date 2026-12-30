#!/usr/bin/env python3
"""ECCE-SE host and guest in a conformer search (#1587), as CREST's.

    host_guest_test.py ecce-se [ecce-docksplit]
After the search, host and guest of the best conformer are relaxed apart; every
conformer gets E int (kcal/mol) and the depth of the guest's centre inside the
convex hull of the host's atoms (Angstrom, negative: outside), which the parser
gives as HGEINT and HGDEPTH.  Water on methanol is bound and outside; Li+ among
four waters is bound and inside.
"""
import math
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PARSERS = REPO / 'scripts/parsers'
sys.path[:0] = [str(REPO / 'tests/parsers'), str(PARSERS)]
from eccejobmonitor_sim import read_desc, replay, run_parser  # noqa: E402

failed = 0
KCAL = 627.5094740631


def check(ok, what, detail=''):
    global failed
    failed += not ok
    print('ok  ' if ok else 'FAIL', what, '' if ok else detail)


# Methanol (host, atoms 1-6) with a water (guest, 7-9) giving a hydrogen bond to its oxygen.
METHANOL_WATER = [('C', 0, 0, 0), ('O', 1.42, 0, 0), ('H', 1.75, .89, 0), ('H', -.36, 1.03, 0),
                  ('H', -.36, -.51, .89), ('H', -.36, -.51, -.89),
                  ('O', 2.9, -2.4, 0), ('H', 2.396, -1.583, 0), ('H', 3.2, -2.6, .85)]


def li_waters():
    """Li+ (atom 1) with four waters on the corners of a tetrahedron, hydrogens outward."""
    atoms = [('Li', 0.0, 0.0, 0.0)]
    for d in ((1, 1, 1), (1, -1, -1), (-1, 1, -1), (-1, -1, 1)):
        u = [c / math.sqrt(3) for c in d]
        o = [1.95 * c for c in u]
        p = [u[1], -u[0], 0.0]
        n = math.sqrt(sum(c * c for c in p))
        p = [c / n for c in p]
        atoms.append(('O', *o))
        for s in (1, -1):
            atoms.append(('H', *[o[k] + .96 * (math.cos(math.radians(52)) * u[k] + s * math.sin(math.radians(52)) * p[k])
                                 for k in range(3)]))
    return atoms


def keys(output):
    desc, found = read_desc(str(PARSERS / 'eccese.desc')), {}
    result = replay(desc, str(output))
    for entry in desc.live_entries():
        for block in result.delivered_for(entry):
            text = run_parser(str(PARSERS), entry, block)
            text = text[0] if isinstance(text, tuple) else text
            for m in re.finditer(r'^key: (\S+)\n.*?^values:\n(.*?)\n(?:units:.*?)?END$', text, re.M | re.S):
                found.setdefault(m[1], []).append(m[2].split())
    return found


def run(work, name, atoms, words):
    rows = '\n'.join('%s %.5f %.5f %.5f' % (a[0], *a[1:]) for a in atoms)
    Path(work, name + '.sein').write_text('runtype conformers\n%sgeometry\n%s\nend\n' % (words, rows))
    done = subprocess.run([sys.argv[1], name + '.sein'], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    output = Path(work, name + '.seout')
    output.write_bytes(done.stdout.replace(b'\r\n', b'\n'))
    text = output.read_text()
    check(done.returncode == 0, name + ': it runs', text[-400:])
    return text, output


def headers(text):
    """(rank, relative, eint, depth) of every conformer; eint/depth None when missing."""
    out = []
    for line in re.findall(r'^begin conformer \d+ .*$', text, re.M):
        rank = int(line.split()[2])
        rel = re.search(r'relative_kcal (\S+)', line)
        eint = re.search(r'eint_kcal (\S+)', line)
        depth = re.search(r'depth_angstrom (\S+)', line)
        out.append((rank, float(rel[1]) if rel else None,
                    float(eint[1]) if eint else None, float(depth[1]) if depth else None))
    return out


with tempfile.TemporaryDirectory(prefix='eccese_hg_') as work:
    # Water on methanol: one hydrogen bond, the guest outside.
    text, output = run(work, 'mw', METHANOL_WATER, 'conf_starts 6\nconf_window 50\nguest_atoms 7-9\nguest_charge 0\n')
    block = re.search(r'^begin host_guest.*\n([\s\S]*?)^end host_guest', text, re.M)
    parts = {l.split()[0]: l.split() for l in block.group(1).splitlines()} if block else {}
    check(parts.get('host', [''])[1:3] == ['1-6', '0'] and parts.get('guest', [''])[1:3] == ['7-9', '0'],
          'mw: the host_guest block names both parts and their charges', block.group(0) if block else text[-400:])
    confs = headers(text)
    check(confs and all(c[2] is not None and c[3] is not None for c in confs),
          'mw: every conformer has eint_kcal and depth_angstrom', confs)
    if confs and confs[0][2] is not None and len(parts) == 2:
        check(-15 < confs[0][2] < -1, 'mw: the best conformer is bound by a hydrogen bond', confs[0])
        check(confs[0][3] < 0, 'mw: the guest is outside the host', confs[0])
        table = re.search(r'^begin conformer_table.*\n([\s\S]*?)^end conformer_table', text, re.M)
        e1 = float(table.group(1).split()[1])
        want = (e1 - float(parts['host'][3]) - float(parts['guest'][3])) * KCAL
        check(abs(want - confs[0][2]) < 0.01, 'mw: E int = E(conformer) - E(host) - E(guest)', (want, confs[0][2]))
    found = keys(output)
    n = len(found.get('CONFREL', []))
    check(n >= 1 and len(found.get('HGEINT', [])) == n and len(found.get('HGDEPTH', [])) == n,
          'mw: the parser gives HGEINT and HGDEPTH for every conformer', {k: len(v) for k, v in found.items()})
    if found.get('HGEINT') and confs:
        check(abs(float(found['HGEINT'][0][0]) - confs[0][2]) < 1e-3, 'mw: HGEINT is the eint_kcal of the output',
              (found['HGEINT'][0], confs[0]))

    # Li+ among four waters: the guest sits inside the hull of the host's atoms.
    text, output = run(work, 'li', li_waters(), 'charge 1\nconf_starts 2\nguest_atoms 1\nguest_charge 1\n')
    confs = headers(text)
    if confs and confs[0][2] is not None and confs[0][3] is not None:
        check(confs[0][2] < -20, 'li: Li+ is bound strongly', confs[0])
        check(confs[0][3] > 0.3, 'li: Li+ is inside', confs[0])
    else:
        check(False, 'li: eint_kcal and depth_angstrom in the output', text[-400:])

    # The same without guest words: no host_guest block, no extra columns.
    text, output = run(work, 'plain', METHANOL_WATER, 'conf_starts 2\n')
    check('begin host_guest' not in text and 'eint_kcal' not in text, 'plain: no host and guest without guest_atoms')

    # The generator: the flag and the Builder's split make the words; the smallest molecule is the guest.
    split = sys.argv[2] if len(sys.argv) > 2 else os.environ.get('ECCE_DOCKSPLIT', '')
    if split and os.access(split, os.X_OK):
        Path(work, 'a.frag').write_text('title:\tw\ntype:\tmolecule\ncharge:\t0\nnum_atoms:\t%d\natom_info:\tsymbol cart\n'
                                        'atom_list:\n%s\n' % (len(METHANOL_WATER), '\n'.join(' %s %s %s %s' % a for a in METHANOL_WATER)))
        for flag, want in (('1', True), ('0', False)):
            Path(work, 'a.param').write_text('title:\tw\nCategory:\tSE\nTheory:\tGFN2-xTB\nRunType:\tConformer Search\n'
                                             'Charge:\t0\nES.ChemSys.Multiplicity:\t1\nES.Runtype.HostGuest.Analyse:\t%s\n'
                                             'ES.Runtype.Docking.LigandAtoms:\t\nES.Runtype.Docking.LigandCharge:\t0\n' % flag)
            made = Path(work, 'a.tpl')
            made.write_bytes((PARSERS / 'eccese.tpl').read_bytes())
            said = subprocess.run([sys.executable, str(PARSERS / 'ai.eccese'), '-p', '-f', '-n', 'a', '-t', 'a.tpl'], cwd=work,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  env=dict(os.environ, ECCE_HOME=str(REPO), ECCE_DOCKSPLIT=split,
                                           PATH=str(PARSERS) + os.pathsep + os.environ['PATH'])).stdout.decode()
            deck = made.read_text() if made.exists() else ''
            has = '\nguest_atoms 7-9\n' in deck and '\nguest_charge 0\n' in deck
            check(has == want, 'generator: guest words %s with the flag %s' % ('written' if want else 'left out', flag), deck + said)
            if want:
                Path(work, 'a.sein').write_text(deck)
                report = subprocess.run([sys.executable, str(PARSERS / 'verifyinput'), '-f', 'a.sein', '-c', 'ECCE-SE'], cwd=work,
                                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                        env=dict(os.environ, PATH=str(PARSERS) + os.pathsep + os.environ['PATH'])).stdout.decode()
                check('BAD' not in report, 'generator: the Input Checker accepts the guest words', report)
    else:
        print('skip the generator part: no ecce-docksplit')

print('%d failed' % failed)
sys.exit(1 if failed else 0)
