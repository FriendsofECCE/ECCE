#!/usr/bin/env python3
"""Perl-vs-Python byte parity tests for retired .expt importers.

When perl is available, runs both the unmodified Perl original under
tests/parsers/perl/ and the Python port under scripts/parsers/ on every case
and asserts byte-for-byte identity of stdout, stderr, exit code and every
written file. When perl is absent, checks Python against SHA-256 hashes
captured from the Perl original in tests/parsers/expected/retired-expt-bytes.json.
"""
import argparse
from concurrent.futures import ProcessPoolExecutor
import hashlib
import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
# The pack tests (tests/packs) point this at a folder where a pack supplies a code's files.
SCRIPTS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')
PERL_DIR = HERE / 'perl'
GOLDEN = HERE / 'expected/retired-expt-bytes.json'

CODES = {
    'g09': 'Gaussian-09.expt',
    'g03': 'Gaussian-03.expt',
    'g98': 'Gaussian-98.expt',
    'g94': 'Gaussian-94.expt',
    'gamess-uk': 'GAMESS-UK.expt',
}

REAL_GAUSSIAN = (
    'tests/parsers/fixtures/gaussian-16/h2o_optfreq.log',
    'tests/parsers/fixtures/gaussian-16/co_freq.log',
    'tests/parsers/fixtures/gaussian-16/oh_uhf.log',
    'tests/parsers/fixtures/gaussian-16/h2o_nmr.log',
    'tests/parsers/fixtures/gaussian-16/h2o_ccsdt.log',
    'tests/parsers/fixtures/gaussian-16/hcl_ccpvtz_gfinput.log',
    'tests/parsers/fixtures/gaussian-16/nh3_dummy_zmat_opt.log',
    'tests/parsers/fixtures/gaussian-16/qperr_syntax.log',
)

REAL_NWCHEM_EPRINT = (
    'tests/parsers/fixtures/nwchem/h2o_opt.eprint',
    'tests/parsers/fixtures/nwchem/h2o_freq.eprint',
    'tests/parsers/fixtures/nwchem/h2o_ccsdt.eprint',
    'tests/parsers/fixtures/nwchem/h2o_mp2ccsd.eprint',
    'tests/parsers/fixtures/nwchem/h2o_sym_optfreq.eprint',
    'tests/parsers/fixtures/nwchem/oh_uhf.eprint',
    'tests/parsers/fixtures/nwchem/oh_udft.eprint',
    'tests/parsers/fixtures/nwchem/h2o_prop.eprint',
)


def gaussian_cases(code):
    five_col = (code == 'g94')
    for rel in REAL_GAUSSIAN:
        data = (REPO / rel).read_bytes()
        yield 'real/' + Path(rel).name, data, []

    header = (b' ******\n Gaussian 09: TEST-G09\n date\n ******\n'
              b' %Mem=100MB\n %NProc=2\n %chk=job\n Will use up to 2 processors\n unknown\n --\n')
    route = b' #p rhf/sto-3g\n --\n Leave Link 1 at Mon Jan 2 03:04:05 2020,\n --\n'
    title = b' title|raw\n Charge = 0 Multiplicity = 1\n'
    if five_col:
        geom = (b' Standard orientation:\n --\n Center Atomic Coordinates (Angstroms)\n Number Number X Y Z\n --\n'
                b' 1 1 0.000 1.000 -2.000\n 2 8 0.000 0.000 0.000\n --\n')
    else:
        geom = (b' Standard orientation:\n --\n Center Atomic Coordinates (Angstroms)\n Number Number Type X Y Z\n --\n'
                b' 1 1 0 0.000 1.000 -2.000\n 2 8 0 0.000 0.000 0.000\n --\n')
    tail = b' Full point group C2v\n Standard basis: STO-3G (5D, 7F)\n Leave Link 2 at Tue Feb 3 04:05:06 2021,\n'
    clean = header + route + title + geom + tail
    yield 'crafted/clean', clean, []

    for name, data in [
        ('empty', b''),
        ('stray', b'\xff'),
        ('truncated', clean[:len(clean) // 2]),
        ('bad-header', b'******\ninvalid\n'),
        ('bad-header-no-lf', b'******\ninvalid'),
        ('header-eof', b'******\n'),
        ('qperr', b'QPErr --- route syntax\n'),
        ('error', b'Error termination in link 1\n'),
        ('single-dash-start', clean.replace(b' Leave Link 1 at Mon Jan 2 03:04:05 2020,\n --\n',
                                            b' - single dash\n Leave Link 1 at Mon Jan 2 03:04:05 2020,\n --\n')),
    ]:
        yield 'crafted/' + name, data, []

    methods = [
        b'hf', b'mp2', b'mp3', b'mp4(sdq)', b'mp4(dq)', b'mp4', b'mp5', b'mp6',
        b'ccd', b'ccsd', b'ccsd(t)', b'ccsd(t1d)', b'ccsd(t1d,t)', b'ccx',
        b'qcisd', b'qcisd(t)', b'qcisd(t1d,tq)', b'qcisd(t1d,t)', b'cis', b'cisd', b'cix',
        b'b3lyp', b'm06', b'x3lyp', b'bp86', b'bhandh', b'vscx', b'hcth407', b'hcth147',
        b'hcth93', b'b3p86', b'b3pw91', b'b1b95', b'b1lyp', b'mpw1pw91', b'b98', b'b971',
        b'b972', b'pbe1pbe', b'bhandhlyp', b'svwn', b'xavwn5', b'blyp', b'pw91pl',
        b'mpwp86', b'g96pw91', b'pbeb95', b'opbe', b'sp86', b'unknown',
    ]
    for i, method in enumerate(methods):
        for suffix in (b'', b'(fc)', b'(rw)'):
            yield 'method/%02d-%s' % (i, suffix.decode() or 'full'), clean.replace(b'rhf/', method + suffix + b'/'), []

    for method in (b'cndo', b'mindo3', b'indo', b'mndo', b'am1', b'pm3', b'unknown'):
        yield 'semi/' + method.decode(), clean.replace(b'rhf/sto-3g', method), []

    for method in (b'rhf', b'rohf', b'uhf', b'hf', b'cis'):
        for multi in (b'1', b'2'):
            yield 'spin/%s-%s' % (method.decode(), multi.decode()), clean.replace(b'rhf', method).replace(b'Multiplicity = 1', b'Multiplicity = ' + multi), []

    for i, kw in enumerate((b'qst2', b'qst3 freq', b'irc opt', b'opt freq', b'freq opt', b'opt', b'freq', b'polar', b'nmr', b'force', b'')):
        yield 'runtype/%02d' % i, clean.replace(b'rhf/sto-3g', b'rhf/sto-3g ' + kw), []

    for i, basis in enumerate((b'6-31g(d)', b'6-31g(d,p)', b'6-31++g*', b'6-31++g**', b'd95v', b'd95',
                               b'shc', b'cep', b'6-21g', b'midix', b'midi!', b'sadlejpvtz',
                               b'sbkjcvdzecp', b'sbkjcvdzexp', b'dzvp(dftorbital)', b'dsvp(dftorbital)',
                               b'missing', b'sto-3g 5d', b'sto-3g 7f', b'')):
        yield 'basis/%02d' % i, clean.replace(b'sto-3g', basis), []

    dummy_row = b' 2 0 0.000 0.000 0.000' if five_col else b' 2 0 0 0.000 0.000 0.000'
    real_row = b' 2 8 0.000 0.000 0.000' if five_col else b' 2 8 0 0.000 0.000 0.000'
    only_dummy = geom.replace(b' 1 1 ', b' 1 0 ').replace(real_row, dummy_row)
    empty_table = b' Standard orientation:\n --\n Center\n Number\n --\n --\n'

    for name, data in [
        ('terse', clean.replace(b'#p', b'#t')),
        ('normal', clean.replace(b'#p', b'#n')),
        ('comment', clean.replace(b'rhf/sto-3g', b'RHF/STO-3G ! comment')),
        ('multiline-route', clean.replace(b'rhf/sto-3g', b'rhf/sto-3g opt\n freq')),
        ('chkbas', clean.replace(b'rhf/sto-3g', b'rhf chkbas')),
        ('symbolic-title', clean.replace(b' title|raw\n', b' Symbolic Z-matrix:\n')),
        ('scan-charge', clean.replace(b' Charge = 0', b' blank\n Charge = 0')),
        ('default-charge', clean.replace(b'Charge = 0', b'No charge')),
        ('no-geometry', header + route + title),
        ('only-dummy', header + route + title + only_dummy + tail),
        ('last-geometry', clean + geom.replace(b'1.000', b'3.000')),
        ('second-empty-table', clean + empty_table),
        ('partial-last', clean + geom[:-8]),
        ('input', clean.replace(b'Standard orientation', b'Input orientation')),
        ('zmat', clean.replace(b'Standard orientation', b'Z-Matrix orientation')),
        ('partial-first', header + route + title + geom[:-8]),
        ('dummy', clean.replace(real_row, dummy_row)),
        ('cartesian', clean.replace(b'(5D, 7F)', b'(6D, 10F)')),
        ('no-time', clean.replace(b' Leave Link', b' No link')),
    ]:
        yield 'crafted/' + name, data, []

    genhead = b' General basis read from cards: (5D, 7F)\n'
    groups = b' Centers: 1 2\n sto-3g\n ****\n'
    numeric = b' Centers: 1 2\n S 1 1.00\n Exponent= 1.0 Coefficients= .5\n ****\n'

    def gen(data):
        return header + route.replace(b'sto-3g', b'gen') + title + geom + genhead + data + b' 2 basis functions \n' + tail

    for name, block in [
        ('named', groups),
        ('numeric', numeric),
        ('wrapped', groups.replace(b'1 2', b'1\n Centers: 2')),
        ('mixed', groups + numeric),
        ('other', groups + b' Centers: 1\n ?? ??\n ****\n'),
        ('unknown', groups.replace(b'sto-3g', b'absent')),
        ('missing-center', groups.replace(b'1 2', b'99')),
        ('conflict', groups + b' Centers: 1\n cc-pvdz\n ****\n'),
        ('missing-element', groups.replace(b'1 2', b'1')),
        ('no-centers', b'nothing\n'),
        ('unclosed', groups.replace(b' ****\n', b'')),
        ('duplicate-name', groups.replace(b' ****', b' cc-pvdz\n ****')),
        ('empty-group', b' Centers: 1\n ****\n'),
        ('shell', b' Centers: 1\n S 1 1.00\n ****\n'),
    ]:
        yield 'gen/' + name, gen(block), []

    for coord in (b'6D', b'10F', b'15G', b'21H', b'28I', b'5D', b'7F', b'9G', b'11H', b'13I', b'unknown'):
        yield 'gen/coords-' + coord.decode(), gen(groups).replace(b'(5D, 7F)', b'(' + coord + b')'), []

    center_old = b'1 1 0.000' if five_col else b'1 1 0'
    atom_old = b'2 8 0.000' if five_col else b'2 8 0'
    for site, old in [
        ('title', b'title|raw'),
        ('memory', b'100'),
        ('nproc', b'2\n %chk'),
        ('charge', b'Charge = 0'),
        ('multiplicity', b'Multiplicity = 1'),
        ('center', center_old),
        ('atomic-number', atom_old),
        ('x', b'0.000'),
        ('version', b'09:'),
        ('architecture', b'TEST'),
    ]:
        for i, token in enumerate((b'', b'\xff', b'\xc2\xa0' + b'3', b'3x')):
            if site == 'charge':
                new = b'Charge = ' + token
            elif site == 'multiplicity':
                new = b'Multiplicity = ' + token
            elif site == 'center':
                new = token + (b' 1 0.000' if five_col else b' 1 0')
            elif site == 'atomic-number':
                new = b'2 ' + token + (b' 0.000' if five_col else b' 0')
            elif site == 'nproc':
                new = token + b'\n %chk'
            elif site == 'version':
                new = token + b':'
            else:
                new = token
            yield 'bytes/%s-%d' % (site, i), clean.replace(old, new), []

    for name in ('a_b_cc-pvdz.log', 'sto-3g_b_cc-pvdz.log', 'a_sto-3g_cc-pvdz.log', 'a_b_unknown.log'):
        yield 'filename/' + name, gen(groups), ['--input-name=' + name]
    for name in (b'a_b_cc-pvdz', b'sto-3g_b_x', b'a_sto-3g_x', b'a_b_x'):
        yield 'title-fallback/' + name.decode(), gen(b'').replace(b'title|raw', name), []

    for name, data, cli in [
        ('replace-named', clean, ['--seed-basis']),
        ('replace-gen-named', gen(groups), ['--seed-basis']),
        ('replace-numeric', gen(numeric), ['--seed-basis']),
        ('unknown-deletes-basis', clean.replace(b'sto-3g', b'unknown'), ['--seed-basis']),
        ('missing-translator', gen(numeric), ['--without-translator']),
        ('no-args', clean, ['--no-input-arg']),
        ('extra-args', clean, ['extra']),
        ('missing-input', clean, ['--missing-input']),
    ]:
        yield 'environment/' + name, data, cli

    for cli in (['-h'], ['-v'], ['-z'], ['-hv'], ['--'], ['--help'], ['--version']):
        yield 'cli/' + cli[0], clean, cli


def gamess_uk_cases():
    for rel in REAL_NWCHEM_EPRINT:
        data = (REPO / rel).read_bytes()
        yield 'real/' + Path(rel).name, data, []

    def deck(body):
        return b'%begin%input file\n' + body + b'bas_input%end\n'

    clean = deck(
        b'title "water|test"\n'
        b'charge 0\n'
        b'geometry units angstroms\n'
        b'  # comment\n'
        b'\n'
        b'  O 0.0 0.0 0.0\n'
        b'  H1 0.0 0.75 -0.5\n'
        b'  H 0.0 -0.75 -0.5\n'
        b'end\n'
        b'basis "ao basis" spherical\n'
        b'  * library "sto-3g"\n'
        b'  O library 6-31g*\n'
        b'end\n'
        b'scf\n  rhf\n  singlet\nend\n'
        b'task scf energy\n'
    )
    yield 'crafted/clean', clean, []
    yield 'crafted/empty', b'', []
    yield 'crafted/no-begin', b'title ignored\ntask scf energy\n', []
    yield 'crafted/stray', clean + b'\xff\xc2\xa0junk\n', []
    yield 'crafted/no-charge', clean.replace(b'charge 0\n', b''), []

    for unit in (b'bohr', b'units au', b'nanometers', b'units nm', b'picometers', b'units pm'):
        yield 'units/' + unit.decode().replace(' ', '_'), clean.replace(b'units angstroms', unit), []

    yield 'geom/sym-c1', deck(b'geometry\n symmetry c1\n H 0 0 0\nend\ntask scf energy\n'), []
    yield 'geom/zmat', deck(b'geometry\n zmatrix\n  H\n end\n H 0 0 0\nend\ntask scf energy\n'), []
    yield 'geom/zmat-trailing', deck(b'geometry\n zmat\n  H\n end extra\n H 0 0 0\nend\ntask scf energy\n'), []
    yield 'geom/non-alpha-sym', deck(b'geometry\n 123 1 2 3\n H 0 0 0\nend\ntask scf energy\n'), []

    # Symmetry != c1 bails out to trace fallback coordinates + tags.
    fallback = (
        b'%begin%input file\n'
        b'title fallback\n'
        b'geometry\n  symmetry c2v\n  O 0 0 0\nend\n'
        b'task scf energy\n'
        b'bas_input%end\n'
        b'begin%cartesian coordinates\n'
        b'  0.0 0.0 0.0\n'
        b'  0.0 0.7 0.5\n'
        b'  0.0 -0.7 0.5\n'
        b'  1.0 1.0 1.0\n'
        b'end%cartesian coordinates\n'
        b'begin%atomic tags\n'
        b'  O\n'
        b'  Cl1\n'
        b'  H_a\n'
        b'  Zz9\n'
        b'end%atomic tags\n'
        b'trailing line\n'
    )
    yield 'geom/fallback-trace', fallback, []

    # Basis variants: numerical, mixed named+numerical, non-ao warning, cartesian.
    yield 'basis/numerical', deck(
        b'geometry\n H 0 0 0\nend\n'
        b'basis "ao basis" cartesian\n'
        b'  H s\n    1.0 1.0\n'
        b'end\ntask scf energy\n'
    ), []
    yield 'basis/mixed-named-numeric', deck(
        b'geometry\n H 0 0 0\n O 0 0 1\nend\n'
        b'basis "ao basis"\n'
        b'  H library sto-3g\n'
        b'  O s\n    1.0 1.0\n'
        b'end\ntask scf energy\n'
    ), []
    yield 'basis/other-name', deck(
        b'geometry\n H 0 0 0\nend\n'
        b'basis "aux basis"\n  H library sto-3g\nend\n'
        b'task scf energy\n'
    ), []
    yield 'basis/star-ao', deck(
        b'geometry\n H 0 0 0\nend\n'
        b'basis*"ao basis"\n  H library sto-3g\nend\n'
        b'task scf energy\n'
    ), []

    # SCF multiplicity and spin options.
    for opt in (b'nopen 2', b'singlet', b'doublet', b'triplet', b'quartet', b'quintet', b'sextet', b'septet', b'octet'):
        yield 'scf/' + opt.decode().replace(' ', '_'), deck(b'geometry\n H 0 0 0\nend\nscf\n ' + opt + b'\nend\ntask scf energy\n'), []
    for spin in (b'rhf', b'rohf', b'uhf'):
        yield 'scf/spin-' + spin.decode(), deck(b'geometry\n H 0 0 0\nend\nscf\n ' + spin + b'\nend\ntask scf energy\n'), []

    # DFT mult, odft/dft, and every xc functional.
    for dft_body, label in [
        (b'mult 1\ndft\nxc b3lyp\n', 'mult1-b3lyp'),
        (b'mult 3\ndft\nxc svwn_5\n', 'mult3-svwn5'),
        (b'odft\nxc svwn_1_rpa\n', 'odft-svwn1rpa'),
        (b'xc blyp\n', 'blyp'),
        (b'xc adiabatic\n', 'adiabatic'),
        (b'xc beckehnh\n', 'beckehnh'),
        (b'xc slater vwn_1\n', 'slater-vwn1'),
        (b'xc becke88 vwn_2\n', 'becke88-vwn2'),
        (b'xc HFexch vwn_3\n', 'hfexch-vwn3'),
        (b'xc becke3 vwn_4\n', 'becke3-vwn4'),
        (b'xc slater vwn_5\n', 'slater-vwn5'),
        (b'xc slater vwn_1_rpa\n', 'slater-vwn1rpa'),
        (b'xc slater perdew81\n', 'slater-perdew81'),
        (b'xc slater pw91lda\n', 'slater-pw91lda'),
        (b'xc slater lyp\n', 'slater-lyp'),
        (b'xc slater perdew86\n', 'slater-perdew86'),
        (b'xc slater perdew91\n', 'slater-perdew91'),
        (b'xc slater\n', 'exchange-only'),
        (b'xc lyp\n', 'corr-only'),
    ]:
        yield 'dft/' + label, deck(b'geometry\n O 0 0 0\n H 0 1 0\n H 0 -1 0\nend\ndft\n' + dft_body + b'end\ntask dft energy\n'), []

    # MP2 and CCSD frozen orbitals (with/without heavy elements for core electrons).
    heavy = b'geometry\n He 0 0 0\n O 1 0 0\n Cl 2 0 0\n Br 3 0 0\n I 4 0 0\n Pb 5 0 0\n U 6 0 0\nend\n'
    for label, block, task in [
        ('mp2-default', b'mp2\n freeze atomic\nend\n', b'task mp2 energy\n'),
        ('mp2-core-virt', b'mp2\n freeze core 2 virtual 3\nend\n', b'task mp2 energy\n'),
        ('mp2-num', b'mp2\n freeze 4\nend\n', b'task direct_mp2 energy\n'),
        ('mp2-before-geom', b'mp2\n freeze atomic\nend\n', b'task mp2 energy\n'),
        ('ccsd-default', b'ccsd\n freeze atomic\nend\n', b'task ccsd energy\n'),
        ('ccsd-t', b'ccsd\n freeze core 2\nend\n', b'task ccsd(t) energy\n'),
        ('ccsd-pt', b'ccsd\n freeze virtual 1\nend\n', b'task ccsd+t(ccsd) energy\n'),
        ('ccsd-num', b'ccsd\n freeze 3\nend\n', b'task ccsd energy\n'),
    ]:
        body = (block + task) if label == 'mp2-before-geom' else (heavy + block + task)
        yield 'frozen/' + label, deck(body), []

    # Tasks, runtypes, leading whitespace, odd/even electrons, unsupported categories.
    for label, body in [
        ('odd-scf', b'geometry\n H 0 0 0\nend\ntask scf energy\n'),
        ('odd-dft', b'geometry\n H 0 0 0\nend\ntask dft energy\n'),
        ('grad', b'geometry\n H 0 0 0\nend\ntask scf gradient\n'),
        ('opt', b'geometry\n H 0 0 0\nend\ntask scf optimize\n'),
        ('saddle', b'geometry\n H 0 0 0\nend\ntask scf saddle\n'),
        ('freq', b'geometry\n H 0 0 0\nend\ntask scf freq\n'),
        ('frequencies', b'geometry\n H 0 0 0\nend\ntask scf frequencies\n'),
        ('geovib', b'geometry\n H 0 0 0\nend\ntask scf optimize\ntask scf freq\n'),
        ('dynamics', b'geometry\n H 0 0 0\nend\ntask scf dynamics\n'),
        ('md', b'geometry\n H 0 0 0\nend\ntask scf md\n'),
        ('thermo', b'geometry\n H 0 0 0\nend\ntask scf thermodynamics\n'),
        ('prop', b'geometry\n H 0 0 0\nend\ntask scf property\n'),
        ('energyprop', b'geometry\n H 0 0 0\nend\ntask scf energy\ntask scf property\n'),
        ('unknown-task', b'geometry\n H 0 0 0\nend\ntask foo bar\n'),
        ('leading-ws-task', b'geometry\n H 0 0 0\nend\n  task scf energy\n'),
        ('task-underscore', b'geometry\n H 0 0 0\nend\ntask_ignore scf energy\n'),
        ('no-task', b'geometry\n H 0 0 0\nend\n'),
        ('rimp2', b'geometry\n H 0 0 0\nend\ntask rimp2 energy\n'),
        ('rimp2-fc', b'geometry\n O 0 0 0\nend\nmp2\n freeze core 1\nend\ntask rimp2 energy\n'),
        ('mcscf', b'geometry\n H 0 0 0\nend\ntask mcscf energy\n'),
        ('selci', b'geometry\n H 0 0 0\nend\ntask selci energy\n'),
        ('gapss', b'geometry\n H 0 0 0\nend\ntask gapss energy\n'),
    ]:
        yield 'task/' + label, deck(body), []
    yield 'task/mcscf-eof', b'%begin%input file\ngeometry\n H 0 0 0\nend\ntask mcscf energy\n', []

    for name, cli in [
        ('no-args', ['--no-input-arg']),
        ('extra-args', ['extra']),
        ('missing-input', ['--missing-input']),
        ('h', ['-h']),
        ('v', ['-v']),
        ('z', ['-z']),
    ]:
        yield 'cli/' + name, clean, cli


def canonical(files, code):
    if code != 'gamess-uk':
        return files
    result = dict(files)
    for name, value in files.items():
        if name.endswith('.gbs') and value.startswith(b'NameBasis\n'):
            end_marker = b'  END\nEndNameBasis\n'
            pos = value.find(end_marker)
            assert pos != -1, name
            head_block = value[:pos + len(end_marker)]
            tail = value[pos + len(end_marker):]
            lines = head_block.splitlines(keepends=True)
            result[name] = b''.join(lines[:2] + sorted(lines[2:-2]) + lines[-2:]) + tail
    return result


# Getopt::Std's --help/--version banner names the interpreter and module
# versions; those differ between machines, so compare them as placeholders.
BANNER_VERSIONS = ((re.compile(rb'\(version [0-9.]+ \[paranoid\]\)'), b'(version X [paranoid])'),
                   (re.compile(rb'running under Perl version [0-9.]+\.'), b'running under Perl version X.'))


def banner_normalised(data):
    for pattern, text in BANNER_VERSIONS:
        data = pattern.sub(text, data)
    return data


def run_one(script_path, data, args, directory, perl=False):
    directory.mkdir(parents=True)
    filename = 'job.log'
    if args and args[0].startswith('--input-name='):
        filename, args = args[0].split('=', 1)[1], args[1:]
    (directory / filename).write_bytes(data)
    env = dict(os.environ, ECCE_HOME=str(REPO), PYTHONDONTWRITEBYTECODE='1')
    # Copy script under its canonical basename so $0 / sys.argv[0] matches
    # identically between Perl and Python in die/error messages.
    local_script = directory / script_path.name
    shutil.copyfile(str(script_path), str(local_script))
    env['PYTHONPATH'] = str(SCRIPTS)
    env['PERL5LIB'] = str(PERL_DIR)
    # No :crlf layer on Strawberry Perl, or its output differs by line ending.
    env['PERLIO'] = 'perlio'
    if args and args[0] == '--seed-basis':
        (directory / (Path(filename).stem + '.gbs')).write_bytes(b'old basis\n')
        args = args[1:]
    if args and args[0] == '--without-translator':
        env['ECCE_HOME'] = str(directory)
        args = args[1:]
    input_arg = [filename]
    if args and args[0] in ('--no-input-arg', '--missing-input'):
        input_arg = [] if args[0] == '--no-input-arg' else ['missing']
        args = args[1:]
    cmd = (['perl'] if perl else [sys.executable]) + [script_path.name] + list(args) + input_arg
    proc = subprocess.run(cmd, cwd=str(directory), env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
    out = {
        p.name: p.read_bytes()
        for p in sorted(directory.iterdir())
        if p.is_file() and p.name not in (filename, script_path.name)
    }
    out['stdout'] = banner_normalised(proc.stdout)
    out['stderr'] = banner_normalised(proc.stderr)
    out['rc'] = str(proc.returncode).encode('ascii')
    return out


def digest(products):
    return {k: hashlib.sha256(v).hexdigest() for k, v in sorted(products.items())}


def _worker(job):
    code, idx, name, data, cli, base_dir, has_perl, self_test = job
    script_name = CODES[code]
    case_dir = Path(base_dir) / ('%04d' % idx)
    got = run_one(SCRIPTS / script_name, data, cli, case_dir / 'py', perl=False)
    if self_test and idx == 0:
        got['stdout'] += b'X'
    got = canonical(got, code)
    if has_perl:
        want = canonical(run_one(PERL_DIR / script_name, data, cli, case_dir / 'pl', perl=True), code)
        if got != want:
            diffs = []
            for key in sorted(set(got) | set(want)):
                if got.get(key) != want.get(key):
                    diffs.append('FAIL: %s %s %s\n  Perl:   %r\n  Python: %r'
                                 % (script_name, name, key, want.get(key), got.get(key)))
            return name, None, '\n'.join(diffs)
        return name, digest(want), None
    return name, digest(got), None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--code', choices=sorted(CODES) + ['all'], default='all')
    parser.add_argument('--capture', action='store_true', help='record Perl-origin hashes into golden')
    parser.add_argument('--self-test', action='store_true', help='verify a 1-byte mutation fails')
    args = parser.parse_args()

    selected = sorted(CODES) if args.code == 'all' else [args.code]
    has_perl = bool(shutil.which('perl'))
    if args.capture and not has_perl:
        parser.error('--capture requires perl')

    golden = {}
    if GOLDEN.exists():
        golden = json.loads(GOLDEN.read_text(encoding='ascii'))
    elif not has_perl:
        raise RuntimeError('no perl and no golden file: ' + str(GOLDEN))

    recorded = dict(golden)
    total = 0
    workers = min(4, os.cpu_count() or 1)
    for code in selected:
        script_name = CODES[code]
        py_script = SCRIPTS / script_name
        perl_script = PERL_DIR / script_name
        assert py_script.read_bytes().startswith(b'#!/usr/bin/env python3'), py_script
        if has_perl:
            assert perl_script.read_bytes().startswith(b'#!/usr/bin/env perl'), perl_script

        code_cases = list(gamess_uk_cases() if code == 'gamess-uk' else gaussian_cases(code))
        assert code_cases, code
        code_hashes = {}
        with tempfile.TemporaryDirectory(prefix='retired-expt-') as tmp:
            jobs = [(code, idx, name, data, cli, tmp, has_perl, args.self_test)
                    for idx, (name, data, cli) in enumerate(code_cases)]
            with ProcessPoolExecutor(max_workers=workers) as pool:
                for name, hashes, error in pool.map(_worker, jobs):
                    if error is not None:
                        print(error)
                        return 1
                    if not has_perl:
                        want_hashes = golden.get(code, {}).get(name)
                        if hashes != want_hashes:
                            print('FAIL (golden): %s %s\n  expected: %r\n  got:      %r'
                                  % (script_name, name, want_hashes, hashes))
                            return 1
                    code_hashes[name] = hashes
                    total += 1
        if args.capture:
            recorded[code] = code_hashes
        elif not has_perl:
            assert set(code_hashes) == set(golden.get(code, {})), code
        mode = 'live Perl vs Python' if has_perl else 'golden'
        print('PASS: %s (%d cases, %s)' % (script_name, len(code_cases), mode))

    if args.capture:
        GOLDEN.write_text(json.dumps(recorded, sort_keys=True, indent=2) + '\n', encoding='ascii')
        print('CAPTURED: %d total cases into %s' % (total, GOLDEN.relative_to(REPO)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
