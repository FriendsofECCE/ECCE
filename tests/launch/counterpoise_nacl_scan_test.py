#!/usr/bin/env python3
"""Counterpoise points of a stretched NaCl scan stay in the scan's state (#1109).

    tests/launch/counterpoise_nacl_scan_test.py [--build build-cmake] [--png DIR]

ECCE-QM B3LYP/STO-3G, Na-Cl 2.5 to 9.5 A in 8 points.  From a fresh guess the
SCF of the ion pair does not converge beyond about 5 A.  Checked:
  * a scan with stored point orbitals: each complex reads its point's, the job
    completes and every complex energy is the scan's own; no note in the panel;
  * a complex energy moved by 0.01 Eh at three points: the panel names them;
  * the same scan without stored orbitals: the job fails and the panel says so.
Exit status 77 (skip) without Xvfb or the built programs.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
sys.path[:0] = [str(HERE), str(REPO / 'tests/apps')]
import counterpoise_scan_test as cps
import counterpoise_test as cp
import ecceqm_point_orbitals_test as orb
import ecceqm_test as q
import builder_overlay_test as bo
import harness
import scan_panel_test as sp
import xdisplay

FRAGMENTS = '\nfragment_states: 2\n1 1 1\n2 -1 1\natom_fragment_list:\n1\n2\n'


def makeDeck(work):
    """ai.ecceqm's deck for the ion pair, turned into the scan."""
    (work / 'scan.frag').write_text(
        'fragment\ntitle: scan\nnum_atoms: 2\natom_info: symbol\natom_list:\n'
        'Na 0.0 0.0 0.0\nCl 0.0 0.0 2.5\n')
    (work / 'scan.param').write_text('\n'.join(
        ['Category: DFT', 'Theory: DFT', 'RunType: Energy', 'Charge: 0', 'ChemSys.Multiplicity: 1',
         'ES.Theory.DFT.XCFunctionals: B3LYP']) + '\n')
    q.writeGbs(str(work / 'scan.gbs'), ['Na', 'Cl'], 'STO-3G')
    deck = cp.generate(str(work), 'scan', 'ecceqm')
    assert deck
    return deck.replace('runtype energy', 'runtype optimize') + 'scan\nbond 1 2 2.5 9.5 8\nend\n'


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--build', help='the build tree (default: $ECCE_TEST_BUILD, else build-cmake)')
    ap.add_argument('--png')
    args = ap.parse_args()
    build = Path(harness.buildtree.find(args.build))
    harness.prerequisites(str(build), ())
    qm = build / 'src/qm/ecce-qm'
    if not Path(harness.buildtree.exe(str(qm))).is_file():
        harness.buildtree.missing('ecce-qm is not built in %s' % build)
    if not shutil.which('Xvfb'):
        harness.skip('Xvfb is not installed')
    s = harness.Session(str(build), 'cpnacl', {'ecce-qm': str(qm)}, local=True)
    display = None
    try:
        for exe in bo.GUI:
            harness.link(str(build / exe), os.path.join(s.home, 'bin', exe))
        harness.link(str(qm), os.path.join(s.home, 'bin', 'ecce-qm'))
        wrappers = Path(s.state) / 'wrappers'
        shutil.copytree(build / 'wrappers', wrappers)
        for entry in wrappers.iterdir():
            entry.chmod(0o755)
        assert s.services(True), 'services did not start'
        work = Path(s.state) / 'work'
        work.mkdir()
        inp = work / 'scan.qmin'
        inp.write_text(makeDeck(work))
        output = q.importFromOutput(s.env({'OMP_NUM_THREADS': '2'}), str(work), 'scan', str(qm), str(inp))
        text = Path(output).read_text()

        def feed(block):
            return orb.parsed(subprocess.run([sys.executable, orb.PARSE], input=block, text=True,
                                             capture_output=True, check=True).stdout)
        table = feed(orb.blocks(text, 'scan_table')[-1])
        coord, energy = ([float(v) for v in table[k][0]['values'][0].split()] for k in ('SCANCOORD', 'SCANENERGY'))
        frames = [[[float(v) for v in row.split()] for row in feed(b)['SCANGEOM'][0]['values']]
                  for b in orb.blocks(text, 'scan_geometry')]
        ptorb = [orb.numbers(feed(b)['PTORB'][0]) for b in orb.blocks(text, 'point_orbitals')]
        ptmo = [orb.numbers(feed(b)['PTMO'][0]) for b in orb.blocks(text, 'point_mo_coefficients')]
        n = len(ptorb[0]) // 2
        assert len(coord) == len(frames) == len(ptorb) == len(ptmo) == 8 and n == 18, (len(coord), n)

        jobs = Path(s.state) / 'jobs'
        jobs.mkdir(exist_ok=True)
        rc, out = s.driver('create', s.userUrl(), 'nacl-scan', q.RESOURCE, str(inp), 'ecceqm.qmin',
                           'localhost', str(jobs), s.user())
        assert rc == 0, out
        url = out.strip().splitlines()[-1]
        rc, out = s.driver('setup', url, str(work), Path(output).name)
        assert rc == 0, out
        calc = Path(url[len('file://'):].rstrip('/'))
        meta = calc / '.ecce-meta'
        meta.write_text(re.sub(r'(:state\t\t)[^\n]+', r'\g<1>Complete', meta.read_text()))
        molecule = calc / 'Parameters/chemsys.mvm'
        molecule.write_text(molecule.read_text() + FRAGMENTS)
        cps.vector(calc / 'Props/SCANCOORD', 'SCANCOORD', coord, 'Angstrom')
        cps.vector(calc / 'Props/SCANENERGY', 'SCANENERGY', energy, 'Hartree')
        (calc / 'Props/SCANGEOM').write_text(sp.tsvector(frames))
        for name in ('PTORB', 'PTMO'):
            if (calc / 'Props' / name).exists():
                (calc / 'Props' / name).unlink()
        bare = calc.with_name('nacl-bare')
        shutil.copytree(calc, bare)
        (calc / 'Props/PTORB').write_text(orb.tsDoc('PTORB', n, 2, 'Energy Occupation', ptorb, 'NA'))
        (calc / 'Props/PTMO').write_text(orb.tsDoc('PTMO', n, n, orb.labels(n, 'BasFun'), ptmo, 'Electrons'))

        display = xdisplay.Display().__enter__()
        env = s.env({'DISPLAY': display.name, 'GTK_THEME': 'Adwaita',
                     'PATH': str(wrappers) + os.pathsep + s.env()['PATH']})
        png = Path(args.png).resolve() if args.png else Path(s.state) / 'png'
        png.mkdir(parents=True, exist_ok=True)

        def builder(folder, lines, tag):
            log, _ = bo.runScript(s, display, env, str(wrappers), ['-context', folder.as_uri() + '/'],
                                  ['wait 4000', 'background 1 1 1'] + lines + ['quit'], str(png), tag,
                                  {'ECCE_OPEN_PANEL': 'Relaxed Scan'})
            (png / (tag + '.log')).write_text(log)
            assert 'segmentation' not in log.lower(), log
            return log

        def run(folder, tag):
            log = builder(folder, ['scan cpsingle'], tag)
            made = re.search(r'BUILDER: scan cpsingle url=(\S+)', log)
            assert made, log[-3000:]
            child = Path(made[1][len('file://'):].rstrip('/'))
            assert s.driver('launch', made[1], timeout=300)[0] == 0
            return child, s.waitState(made[1], seconds=900)

        child, state = run(calc, 'prepare')
        deck = (child / 'Inputs/ecceqm.qmin').read_text()
        reads = re.findall(r'^read_orbitals (\S+)$', deck, re.M)
        assert reads == ['guess-point-%06d.qmorbin' % (i + 1) for i in range(8)], reads
        assert state == 'completed', state
        total = cps.values(child, 'SCANCPTOTAL')
        off = max(abs(a - b) for a, b in zip(total, energy))
        harness.say('largest difference between complex and scan energy: %.1e Eh' % off)
        assert off < 1e-6, list(zip(coord, total, energy))
        log = builder(calc, ['scan cpcolumn'], 'good')
        assert len(re.findall(r'^\d \S+ -?\d\S+ -?\d\S+$', log, re.M)) == 8, log[-3000:]
        assert '\nnote ' not in log, log[-3000:]
        harness.say('PASS: every complex starts from its scan point and ends at the scan energy')

        wrong = list(total)
        for i, d in ((3, 0.01), (5, 0.002), (6, 0.03)):
            wrong[i] += d
        cps.vector(child / 'Props/SCANCPTOTAL', 'SCANCPTOTAL', wrong, 'Hartree')
        log = builder(calc, ['scan cpcolumn', 'scanview table', 'wait 1000', 'shot counterpoise-note'], 'other-state')
        note = re.search(r'^note (.*)$', log, re.M)
        assert note and 'points 4, 6, 7 ' in note[1] and '78.8 kJ/mol higher' in note[1], log[-3000:]
        harness.say('PASS: the panel names the points in another state: ' + note[1])

        child, state = run(bare, 'prepare-bare')
        assert 'read_orbitals' not in (child / 'Inputs/ecceqm.qmin').read_text()
        log = builder(bare, ['scan cpcolumn'], 'failed')
        note = re.search(r'^note (.*)$', log, re.M)
        if state == 'completed':
            # An engine that finds the state from its own guess needs no note.
            total = cps.values(child, 'SCANCPTOTAL')
            assert bool(note) == any(abs(a - b) > 4e-5 for a, b in zip(total, energy)), log[-3000:]
        else:
            assert note and 'did not finish normally' in note[1], log[-3000:]
        harness.say('PASS: without stored orbitals the job ends %s, note: %s' % (state, note and note[1]))
        return 0
    except (AssertionError, OSError, subprocess.SubprocessError, ET.ParseError):
        import traceback
        traceback.print_exc()
        harness.say('FAIL')
        return 1
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()


if __name__ == '__main__':
    sys.exit(main())
