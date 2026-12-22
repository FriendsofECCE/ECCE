#!/usr/bin/env python3
"""Byte contracts for the Gaussian 16 part B client parsers.

Capture only from an original Perl tree with --capture-perl TREE; normal runs
compare with that frozen digest manifest. --artifacts retains every stream,
return code and written file so cmp/sha256sum can independently check them.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from eccejobmonitor_sim import read_desc, replay

REPO = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
SCRIPTS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')
FIX = HERE / 'fixtures/gaussian-16'
GOLDEN = HERE / 'expected/g16-b-bytes.json'
NAMES = ('anharm', 'scangeom', 'scanmos', 'launchpp', 'shieldtensor', 'mo', 'orbocc')
VARIANTS = (('nbsp', b'\xc2\xa0'), ('digit', b'\xd9\xa3'), ('word', b'\xc3\x85'),
            ('overflow', b'*****'), ('prefix', b'3x'), ('empty', b''), ('stray', b'\xff'))
ARGS = ['.', 'Geometry', 'SCF', 'RHF', '0']


def real_cases():
    desc = read_desc(str(SCRIPTS / 'gaussian-16.desc'))
    # Pin the corpus so an unrelated fixture addition does not change a golden.
    logs = ('h2o_anharm.log', 'h2o_nmr.log', 'h2o_scan_mos.log',
            'h2o2_dihedral_scan.log', 'oh_uhf.log', 'co_pop_all.log',
            'h2o_optfreq.log', 'hcn_irc.log', 'h2co_nosymm_opt.log')
    sources = [(name, FIX / name) for name in logs]
    sources += [('jobstore-N2', REPO / 'tests/jobstore/fixtures/N2-1/g16.g16out'),
                ('example-sn2-scan', REPO / 'data/client/examples/workflows/sn2-cl-ch3br/g16-scan/sn2_scan.out')]
    for name, source in sources:
        for block in replay(desc, str(source)).blocks:
            script = block.entry.script
            if block.delivered and script in ('gaussian-16.anharm', 'gaussian-16.shieldtensor', 'gaussian-16.orbocc'):
                yield ('real/' + name + '/' + str(block.begin_line), script.split('.')[-1],
                       block.text.encode('utf-8'), ARGS, {})
        if 'scan' in name:
            for script in ('scangeom', 'scanmos'):
                yield ('real/' + name + '/' + script, script, source.read_bytes(), ARGS, {})
    for name in ('h2o_mo_popfull.fort7', 'h2o_scan_mos.fort7', 'hcn_irc_mo.fort7', 'nh3_opt_nopopfull.fort7'):
        yield ('real/' + name, 'mo', (FIX / name).read_bytes(), ARGS, {})
    for nodes, procs in ((b'1', b'1'), (b'1', b'3'), (b'2', b'3')):
        param = b'inputFile: deck.gjf\nnumNodes: ' + nodes + b'\nnumProcs: ' + procs + b'\n'
        yield ('real/launch-' + nodes.decode() + '-' + procs.decode(), 'launchpp', b'', ['-p', 'postParams'],
               {'postParams': param, 'deck.gjf': (FIX / 'h2o_anharm.gjf').read_bytes()})


def sites():
    anharm = b'E(anharm)\n 1(1) 4350.934 4236.821 60.22482556 56.53615267\n\n'
    for name, token in (('header', b'E(anharm)'), ('row-prefix', b' 1('), ('mode', b'1('),
                        ('multiplicity', b'(1)'), ('harmonic', b'4350.934'),
                        ('frequency', b'4236.821'), ('harmonic-ir', b'60.22482556'),
                        ('intensity', b'56.53615267'), ('blank', b'\n\n')):
        yield 'anharm', name, anharm, token, ARGS, {}
    geom = (b' ! R1 Scan !\nInput orientation:\n 1 8 0 0.000 1.000 -2.000\n'
            b'Standard orientation:\nOptimization completed\n')
    for name, token in (('scan', b'Scan'), ('scan-prefix', b' !'), ('input', b'Input'),
                        ('standard', b'Standard'), ('done', b'Optimization'),
                        ('row-prefix', b' 1 8'), ('centre', b'1 8'), ('atomic', b'8'),
                        ('type', b'0 0.000'), ('x', b'0.000'), ('y', b'1.000'), ('z', b'-2.000')):
        yield 'scangeom', name, geom, token, ARGS, {}
    for end in (b'Z-Matrix orientation:', b'Rotational constants'):
        yield 'scangeom', end.decode().split()[0], geom.replace(b'Standard orientation:', end), end, ARGS, {}
    mos = (b' ! R1 Scan !\n Molecular Orbital Coefficients:\n     1 2\n     O V\n'
           b' Eigenvalues -- -1.00000 0.50000\n'
           b'    1 1 H 1S         1.00000 0.00000\n'
           b'    2   H 2S         0.00000 1.00000\n Density Matrix\nOptimization completed\n')
    for name, token in (('scan', b'Scan'), ('scan-prefix', b' !'), ('header', b'Molecular'),
                        ('columns', b'1 2'), ('occupation', b'O V'), ('occupied', b'O'), ('virtual', b'V'),
                        ('eigen-header', b'Eigenvalues'), ('eigen-number', b'-1.00000'),
                        ('ao-index', b'1 1 H'), ('ao-label', b'H'), ('coefficient', b'         1.00000'),
                        ('finish', b'Density Matrix'), ('done', b'Optimization')):
        yield 'scanmos', name, mos, token, ARGS, {}
    for spin in (b'Alpha ', b'Beta '):
        yield 'scanmos', spin.decode().strip(), mos.replace(b' Molecular', b' ' + spin + b'Molecular'), spin, ARGS, {}
    for spin in (b'', b'Alpha ', b'Beta '):
        for occ in (b'(A1)--O (B1)--V', b'(DLTU)--O (SG)--V'):
            data = mos.replace(b' Molecular', b' ' + spin + b'Molecular').replace(b'O V', occ)
            yield 'scanmos', 'sym-' + spin.decode().strip() + occ.decode().split()[0], data, occ, ARGS, {}
    punch = (b'archive\n(5D15.8)\n 1 Alpha MO OE= -0.500D+00\n 1.000D+00 0.000D+00\n'
             b' 2 Alpha MO OE= 0.100D+00\n 0.000D+00 1.000D+00\n\x01\n')
    for name, token in (('format', b'(5D15.8)'), ('format-count', b'5D'), ('format-width', b'15.8'),
                        ('header-index', b'1 Alpha'), ('spin', b'Alpha'), ('label', b'MO'),
                        ('energy', b'-0.500D+00'), ('exponent', b'D+00'),
                        ('coefficient', b'1.000D+00'), ('second-energy', b'0.100D+00'),
                        ('last-coefficient', b'0.000D+00 1.000D+00'), ('sentinel', b'\x01')):
        yield 'mo', name, punch, token, ARGS, {}
    yield 'mo', 'digit-format', punch.replace(b'(5D15.8)', b' 1 '), b' 1 ', ARGS, {}
    yield 'mo', 'skip-format', punch.replace(b' 1 Alpha', b'(ignored)\n 1 Alpha'), b'(ignored)', ARGS, {}
    yield 'mo', 'beta', punch.replace(b' 2 Alpha', b' 2 Beta'), b'Beta', ARGS, {}
    shield = (b'Magnetic shielding\n 1 H Isotropic = 30.000 Anisotropy = 5.000\n'
              b' XX= 1.000 YX= 2.000 ZX= 3.000\n XY= 4.000 YY= 5.000 ZY= 6.000\n'
              b' XZ= 7.000 YZ= 8.000 ZZ= 9.000\n Eigenvalues: 1.000 5.000 9.000\n Leave\n')
    for name, token in (('index', b'1 H'), ('label', b'H'), ('isotropic', b'30.000'),
                        ('anisotropy', b'5.000'), ('xx', b'1.000'), ('yx', b'2.000'),
                        ('zx', b'3.000'), ('xy', b'4.000'), ('yy', b'YY= 5.000'),
                        ('zy', b'6.000'), ('xz', b'7.000'), ('yz', b'8.000'), ('zz', b'9.000'),
                        ('eigenvalue', b'Eigenvalues: 1.000'), ('end', b'Leave')):
        yield 'shieldtensor', name, shield, token, ARGS, {}
    yield 'shieldtensor', 'eigenvector', shield.replace(b' Leave', b' Eigenvector\n a\n b\n c\n Leave'), b'Eigenvector', ARGS, {}
    yield 'shieldtensor', 'next-atom', shield.replace(b' Leave\n', shield.split(b'\n', 1)[1]), b'Isotropic', ARGS, {}
    occ = (b'Orbital symmetries\n Alpha Orbitals\n Occupied (A1) (DLTU)\n (SG)\n'
           b' Virtual (B1)\n (PI)\n electronic\n Molecular Orbital Coefficients\n')
    for name, token in (('header', b'Orbital symmetries'), ('alpha', b'Alpha'), ('occupied', b'Occupied'),
                        ('continuation', b'(SG)'), ('virtual', b'Virtual'), ('other', b'(PI)'),
                        ('electronic', b'electronic'), ('mo-header', b'Molecular'),
                        ('symmetry', b'(A1)'), ('delta', b'(DLTU)'),
                        ('occupied-prefix', b' Occupied'), ('virtual-prefix', b' Virtual')):
        yield 'orbocc', name, occ, token, ARGS, {}
    beta = occ.replace(b' electronic', b' Beta Orbitals\n Occupied (A1)\n Virtual (B1)\n electronic')
    yield 'orbocc', 'beta', beta, b'Beta', ARGS, {}
    rawocc = (b'Molecular Orbital Coefficients\n (A1)--O (B1)--V\n O V\n O V O\n O V O V\n'
              b' O V O V O\n (DLTU)--\n Beta Molecular Orbital Coefficients\n O V\n DENSITY\n')
    for name, token in (('occ-label', b'(A1)--O'), ('virt-label', b'(B1)--V'), ('one', b' O V\n'),
                        ('three', b' O V O\n'), ('four', b' O V O V\n'), ('five', b' O V O V O\n'),
                        ('delta-label', b'(DLTU)--'), ('beta-header', b'Beta'), ('density', b'DENSITY')):
        yield 'orbocc', name, rawocc, token, ARGS, {}
    yield 'orbocc', 'single', rawocc.replace(b' O V\n', b' O\n'), b' O\n', ARGS, {}
    yield 'orbocc', 'unrestricted', rawocc, b'Beta', ['.', 'Geometry', 'SCF', 'UHF', '1'], {}
    yield 'orbocc', 'rohf', rawocc, b'O', ['.', 'Geometry', 'SCF', 'ROHF', '1'], {}
    for script in ('scangeom', 'scanmos'):
        yield script, 'runtype', geom if script == 'scangeom' else mos, None, ARGS, {}
    yield 'orbocc', 'openshells', rawocc, None, ['.', 'Geometry', 'SCF', 'ROHF', '1'], {}
    yield 'orbocc', 'theory-unrestricted', rawocc, None, ['.', 'Geometry', 'SCF', 'UHF', '1'], {}
    yield 'orbocc', 'theory-rohf', rawocc, None, ['.', 'Geometry', 'SCF', 'ROHF', '1'], {}
    for name, token in (('comment', b'! comment'), ('colon', b'numNodes:'), ('key-space', b' numNodes'),
                        ('node-number', b'1 !'), ('proc-number', b'3\n'), ('key', b'numProcs')):
        param = b'inputFile: deck.gjf\n numNodes: 1 ! comment\nnumProcs: 3\n'
        yield 'launchpp', name, param, token, ['-p', 'postParams'], {'deck.gjf': b'%nproc=8\n# HF\n\nTitle\n\n0 1\nH 0 0 0\n\n'}
    yield 'launchpp', 'strip-first', b'%nproc=8\n# HF\n', b'nproc', ['-p', 'postParams'], {'postParams': b'inputFile: deck.gjf\nnumNodes: 1\nnumProcs: 1\n'}


def crafted_cases():
    for script, site, data, token, args, files in sites():
        for variant, value in (('clean', token),) + VARIANTS:
            args, files = list(args), dict(files)
            changed = data
            if token is None:
                if variant != 'clean':
                    index = 4 if site == 'openshells' else (3 if site.startswith('theory-') else 1)
                    args[index] = os.fsdecode(value)
            else:
                assert token in data, (script, site, token)
                if site in ('occupied-prefix', 'virtual-prefix') and variant != 'clean':
                    value = b' ' + value + token.lstrip(b' ')
                changed = data.replace(token, value, 1)
            if script == 'launchpp':
                files['deck.gjf' if site == 'strip-first' else 'postParams'] = changed
                changed = b''
            yield 'site/' + script + '/' + site + '/' + variant, script, changed, args, files
    # Clean sibling and the byte/ASCII decoy share identical property values.
    desc = read_desc(str(SCRIPTS / 'gaussian-16.desc'))
    blocks = [b for b in replay(desc, str(FIX / 'h2o_anharm.log')).blocks
              if b.delivered and b.entry.script == 'gaussian-16.anharm']
    assert len(blocks) == 1
    data = blocks[0].text.encode('utf-8')
    header = next(line for line in data.split(b'\n') if b'E(anharm)' in line)
    decoy = header + b'\n\xff\n\xc2\xa0 9(1) 900 800 7 6'
    yield 'decoy/clean', 'anharm', data, ARGS, {}
    yield 'decoy/stray-nbsp', 'anharm', data.replace(header, decoy, 1), ARGS, {}
    yield 'launch/version', 'launchpp', b'', ['-v'], {}
    yield 'launch/no-params', 'launchpp', b'', ['-p', 'absent'], {}
    yield 'launch/no-input', 'launchpp', b'', ['-p', 'postParams'], {'postParams': b'inputFile: absent\n'}
    for name in ('scangeom', 'scanmos', 'mo', 'orbocc'):
        case = next(c for c in real_cases() if c[1] == name)
        for cut in (1, len(case[2]) // 2, len(case[2]) - 1):
            yield 'partial/' + name + '/' + str(cut), name, case[2][:cut], ARGS, {}
    for name, theory in (('rhf', 'RHF'), ('uhf', 'UHF'), ('rohf', 'ROHF')):
        data = b'Molecular Orbital Coefficients\n (A1)--O (B1)--O (B2)--V\nDENSITY\n'
        yield 'occupation/' + name, 'orbocc', data, ['.', 'Energy', 'SCF', theory, '1'], {}
    for name in ('Alpha', 'Beta'):
        data = b'Molecular Orbital Coefficients\n ' + name.encode() + b' Molecular Orbital Coefficients\n O V\nDENSITY\n'
        yield 'occupation/' + name, 'orbocc', data, ARGS, {}



def execute(case, tree, perl, artifacts):
    name, script, data, args, files = case
    with tempfile.TemporaryDirectory(prefix='g16-b-') as tmp:
        work = Path(tmp)
        parsers = work / 'scripts/parsers'
        parsers.mkdir(parents=True)
        source = SCRIPTS if tree == REPO else tree / 'scripts/parsers'
        helpers = ['pertab.pl'] if perl else ['pertab.py', 'xtb_parse.py']
        for filename in ['gaussian-16.' + n for n in NAMES] + helpers:
            if (source / filename).exists():
                shutil.copyfile(str(source / filename), str(parsers / filename))
        for filename, body in files.items():
            (work / filename).write_bytes(body)
        command = ['perl' if perl else sys.executable, 'scripts/parsers/gaussian-16.' + script] + args
        env = dict(os.environ, ECCE_HOME=str(work))
        proc = subprocess.run(command, input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              cwd=str(work), env=env, timeout=30)
        result = {'stdout': proc.stdout, 'stderr': proc.stderr, 'rc': ('%d\n' % proc.returncode).encode('ascii')}
        result.update({'files/' + p.name: p.read_bytes() for p in work.iterdir() if p.is_file()})
        if artifacts:
            target = artifacts / name
            target.mkdir(parents=True, exist_ok=True)
            (target / 'stdin').write_bytes(data)
            for filename, body in result.items():
                path = target / filename
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(body)
        return {key: hashlib.sha256(body).hexdigest() for key, body in sorted(result.items())}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--capture-perl', type=Path)
    ap.add_argument('--artifacts', type=Path)
    ap.add_argument('--golden', type=Path, default=GOLDEN)
    args = ap.parse_args()
    cases = list(real_cases()) + list(crafted_cases())
    assert len(cases) > 700 and len({c[0] for c in cases}) == len(cases), 'empty, partial or duplicate corpus'
    actual = {}
    for case in cases:
        actual[case[0]] = execute(case, args.capture_perl or REPO, bool(args.capture_perl), args.artifacts)
    if args.capture_perl:
        args.golden.write_text(json.dumps(actual, sort_keys=True, indent=2) + '\n')
        print('PASS: captured %d cases from original Perl' % len(actual))
    else:
        expected = json.loads(args.golden.read_text())
        failed = [name for name in sorted(set(actual) | set(expected)) if actual.get(name) != expected.get(name)]
        for name in failed[:20]:
            print('FAIL:', name, 'expected', expected.get(name), 'got', actual.get(name))
        assert not failed, '%d byte contracts differ' % len(failed)
        assert actual['decoy/clean']['stdout'] == actual['decoy/stray-nbsp']['stdout'], 'decoy changed values'
        print('PASS: %d Perl-anchored byte contracts (stdout, stderr, rc, every file)' % len(actual))


if __name__ == '__main__':
    main()
