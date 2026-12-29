#!/usr/bin/env python3
"""Perl-anchored byte contract for the finished-output importers."""
import argparse
import base64
import gzip
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SCRIPTS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')
CODES = {'g16': 'Gaussian-16', 'ecceqm': 'ECCE-QM', 'mopac': 'MOPAC', 'qe': 'QuantumESPRESSO', 'orca': 'ORCA', 'nwchem': 'NWChem'}
TOKENS = [('nbsp', b'\xc2\xa0'), ('digit', b'\xd9\xa3'), ('word', b'\xc3\x85'),
          ('overflow', b'*****'), ('prefix', b'3x'), ('empty', b''), ('stray', b'\xff')]


def ecceqm_cases():
    # Fixtures made after the Perl was retired have no Perl golden.
    newer = {'h2o_opt_scf.qmout', 'h2o_optfreq_early.qmout', 'h2co_tda.qmout',
             'nh2_tda.qmout', 'h2o_full.qmout', 'h2o_refine.qmout'}
    paths = sorted(p for p in (HERE / 'fixtures/ecceqm').glob('*.qmout') if p.name not in newer)
    paths += sorted((REPO / 'data/client/examples').rglob('*.qmout'))
    paths += sorted((REPO / 'data/client/examples').rglob('*.qmout.gz'))
    assert paths, 'no real outputs found'
    for path in paths:
        data = gzip.decompress(path.read_bytes()) if path.suffix == '.gz' else path.read_bytes()
        yield str(path.relative_to(REPO)), data, []
    clean = (b'method hf\nreference rhf\nbasis sto-3g\nruntype energy\ncharge 0\n'
             b'multiplicity 1\nbegin atoms\n1 H 1 0.000 1.000 -2.000\nend atoms\n')
    yield 'crafted/clean', clean, []
    yield 'crafted/stray-decoy', clean + b'\xc2\xa0charge 99\n\xff junk\n', []
    for value in (b'svwn', b'pbe', b'b3lyp', b'pbe0', b'other'):
        yield 'crafted/method-' + value.decode(), clean.replace(b'method hf', b'method ' + value), []
    for value in (b'gradient', b'optimize', b'frequency', b'optfreq', b'other'):
        yield 'crafted/runtype-' + value.decode(), clean.replace(b'runtype energy', b'runtype ' + value), []
    yield 'crafted/custom', clean.replace(b'basis sto-3g', b'basis custom'), []
    yield 'crafted/unrestricted', clean.replace(b'reference rhf', b'reference uhf'), []
    yield 'crafted/missing-fields', b'begin atoms\n1 H 1 0 0 0\nend atoms\n', []
    yield 'crafted/no-geometry', b'', []
    yield 'crafted/sorted-elements', clean.replace(b'end atoms', b'2 C 6 1 2 3\n3 H 1 3 2 1\nend atoms'), []
    # Each regex, split field and passthrough value is independently poisoned.
    sites = [('begin', b'begin atoms'), ('end', b'end atoms'), ('kv-key', b'method'),
             ('kv-space', b'method hf'), ('kv-value', b'hf'), ('kv-trailing', b'rhf'),
             ('reference', b'rhf'), ('basis', b'sto-3g'), ('runtype', b'energy'),
             ('charge', b'charge 0'), ('multiplicity', b'multiplicity 1'),
             ('row-prefix', b'1 H'), ('index', b'1 H 1'), ('symbol', b'H'),
             ('atomic-number', b'H 1'), ('x', b'0.000'), ('y', b'1.000'), ('z', b'-2.000')]
    for site, old in sites:
        for name, value in TOKENS:
            if site == 'row-prefix':
                replacement = value + old
            elif site == 'kv-space':
                replacement = b'method' + value + b'hf'
            elif site == 'kv-trailing':
                replacement = old + value
            elif site == 'charge':
                replacement = b'charge ' + value
            elif site == 'multiplicity':
                replacement = b'multiplicity ' + value
            elif site == 'index':
                replacement = value + b' H 1'
            elif site == 'atomic-number':
                replacement = b'H ' + value
            else:
                replacement = value
            assert old in clean, site
            yield 'site/' + site + '/' + name, clean.replace(old, replacement, 1), []
    for arg in (['-h'], ['-v'], ['-z']):
        yield 'cli/' + arg[0], clean, arg


def mopac_cases():
    paths = sorted((HERE / 'fixtures/mopac').glob('*.out'))
    paths += sorted((REPO / 'data/client/examples').rglob('*.out'))
    real = 0
    for path in paths:
        data = path.read_bytes()
        if b'MOPAC' not in data[:10000]:
            continue
        real += 1
        yield str(path.relative_to(REPO)), data, []
    assert real, 'no real MOPAC outputs found'
    clean = (b'MOPAC v23.1\n * PM7 - method\n * SINGLET spin\n'
             b'CHARGE ON SYSTEM = 0\nMOLECULAR POINT GROUP : C2v\n'
             b' CARTESIAN COORDINATES\n\n NO. ATOM\n 1 H 0.000 1.000 -2.000\n\n')
    yield 'crafted/clean', clean, []
    yield 'crafted/stray-decoy', clean + b'\xc2\xa0CARTESIAN COORDINATES\n\xff junk\n', []
    sites = [('version', b'23.1'), ('version-regex', b'MOPAC v'),
             ('method', b'PM7'), ('method-prefix', b' * PM7'),
             ('uhf', b' * SINGLET'), ('charge-header', b'CHARGE ON SYSTEM'),
             ('charge', b'= 0'), ('spin', b'SINGLET'), ('spin-space', b'SINGLET '),
             ('group-header', b'MOLECULAR POINT GROUP'), ('group', b'C2v'),
             ('spin-line', b' * SINGLET spin'), ('header', b' CARTESIAN COORDINATES'),
             ('blank', b'\n\n NO.'), ('columns', b' NO. ATOM'), ('row-prefix', b' 1 H'),
             ('index', b'1 H'), ('symbol', b'H 0.000'), ('x', b'0.000'),
             ('y', b'1.000'), ('z', b'-2.000'), ('row-end', b'-2.000\n')]
    for site, old in sites:
        for name, value in TOKENS:
            replacement = value
            if site == 'row-prefix':
                replacement = value + old
            elif site == 'charge':
                replacement = b'= ' + value
            elif site == 'index':
                replacement = value + b' H'
            elif site == 'symbol':
                replacement = value + b' 0.000'
            elif site == 'row-end':
                replacement = b'-2.000' + value + b'\n'
            elif site == 'blank':
                replacement = b'\n' + value + b'\n NO.'
            assert old in clean, site
            yield 'site/' + site + '/' + name, clean.replace(old, replacement, 1), []
    for method in (b'PM6', b'PM3', b'AM1', b'RM1', b'MNDO'):
        yield 'crafted/method-' + method.decode(), clean.replace(b'PM7', method), []
    for name, extra in [('uhf-banner', b' * UHF - spin\n'), ('uhf-text', b'UHF CALCULATION\n'),
                        ('doublet', b' * DOUBLET spin\n'), ('triplet', b' * TRIPLET spin\n'),
                        ('opt', b'Geometry optimization using EF\n'), ('vib', b' * FORCE - freq\n'),
                        ('grad', b' * GRADIENTS - grad\n'),
                        ('opt-vib', b'Geometry optimization using EF\n * FORCE - freq\n')]:
        yield 'crafted/' + name, extra + clean, []
        for token, value in TOKENS:
            yield 'site/' + name + '/' + token, value + extra + clean, []
    yield 'crafted/no-geometry', b'', []
    yield 'crafted/group-c1', clean.replace(b'C2v', b'C1'), []
    yield 'crafted/last-geometry', clean + clean.replace(b'0.000', b'3.000'), []
    yield 'crafted/truncated', clean.rstrip(b'\n'), []
    for arg in (['-h'], ['-v'], ['-z']):
        yield 'cli/' + arg[0], clean, arg


def qe_cases():
    # The outputs with bands are newer than the Perl script.
    paths = sorted(p for p in (HERE / 'fixtures/qe').glob('*.pwout') if not p.stem.endswith(('_bands', '_dos', '_scf_failed')))
    paths += sorted((REPO / 'data/client/examples').rglob('*.pwout'))
    assert paths, 'no real QE outputs found'
    for path in paths:
        yield str(path.relative_to(REPO)), path.read_bytes(), []
    clean = (b'Program PWSCF v.7.1\n celldm(1)= 2.000000\n'
             b' kinetic-energy cutoff = 30.0 Ry\n number of electrons = 1.0\n'
             b' 1 gaussian smearing, width\n atomic species valence mass\n H 1.0 1.0 H.UPF\n\n'
             b' crystal axes: (cart. coord. in units of alat)\n'
             b' a(1) = ( 1.0 0.0 0.0 )\n a(2) = ( 0.0 1.0 0.0 )\n a(3) = ( 0.0 0.0 1.0 )\n'
             b' site n. atom positions (alat units)\n 1 H tau( 1) = ( 0.1 0.2 0.3 )\n\n')
    cell = b'CELL_PARAMETERS (angstrom)\n2.0 0.0 0.0\n0.0 2.0 0.0\n0.0 0.0 2.0\n'
    pos = b'ATOMIC_POSITIONS (crystal)\nH 0.4 0.5 0.6\n\n'
    yield 'crafted/clean', clean, []
    yield 'crafted/stray-decoy', clean + b'\xc2\xa0ATOMIC_POSITIONS (crystal)\n\xff junk\n', []
    yield 'crafted/final-cell', clean + cell + pos, []
    sites = [('version-header', b'Program PWSCF'), ('version', b'7.1'),
             ('alat-header', b'celldm(1)'), ('alat', b'2.000000'),
             ('cutoff-header', b'kinetic-energy cutoff'), ('cutoff', b'30.0'),
             ('electron-header', b'number of electrons'), ('electrons', b'= 1.0'),
             ('smear-index', b'1 gaussian'), ('smear', b'gaussian'),
             ('species-header', b' atomic species valence mass'),
             ('species-prefix', b' H 1.0'), ('species-symbol', b'H 1.0'),
             ('valence', b'1.0 1.0 H.UPF'), ('mass', b'1.0 H.UPF'),
             ('axes-header', b'crystal axes:'), ('axes-index', b'a(1)'),
             ('axis-x', b'1.0 0.0 0.0'), ('axis-y', b'0.0 0.0 )'), ('axis-z', b'0.0 )'),
             ('sites-header', b' site n. atom'), ('site-prefix', b' 1 H tau'),
             ('site-index', b'1 H tau'), ('site-species', b'H tau'), ('tau-index', b'tau( 1)'),
             ('site-x', b'0.1'), ('site-y', b'0.2'), ('site-z', b'0.3')]
    for site, old in sites:
        for name, value in TOKENS:
            replacement = value
            if site.endswith('prefix'):
                replacement = value + old
            elif site == 'electrons':
                replacement = b'= ' + value
            elif site == 'smear-index':
                replacement = value + b' gaussian'
            elif site == 'species-symbol':
                replacement = value + b' 1.0'
            elif site == 'valence':
                replacement = value + b' 1.0 H.UPF'
            elif site == 'mass':
                replacement = value + b' H.UPF'
            elif site == 'axes-index':
                replacement = b'a(' + value + b')'
            elif site == 'axis-x':
                replacement = value + b' 0.0 0.0'
            elif site == 'axis-y':
                replacement = value + b' 0.0 )'
            elif site == 'axis-z':
                replacement = value + b' )'
            elif site == 'site-index':
                replacement = value + b' H tau'
            elif site == 'site-species':
                replacement = value + b' tau'
            elif site == 'tau-index':
                replacement = b'tau( ' + value + b')'
            assert old in clean, site
            yield 'site/' + site + '/' + name, clean.replace(old, replacement, 1), []
    for section, block, sites in (
            ('cell', cell, [('header', b'CELL_PARAMETERS'), ('unit', b'angstrom'),
                            ('x', b'2.0'), ('y', b'0.0 0.0'), ('z', b'0.0\n'),
                            ('prefix', b'2.0 0.0 0.0')]),
            ('positions', pos, [('header', b'ATOMIC_POSITIONS'), ('unit', b'crystal'),
                                ('symbol', b'H'), ('x', b'0.4'), ('y', b'0.5'),
                                ('z', b'0.6'), ('prefix', b'H 0.4')])):
        for site, old in sites:
            for name, value in TOKENS:
                replacement = value + old if site == 'prefix' else value
                yield 'site/' + section + '-' + site + '/' + name, clean + block.replace(old, replacement, 1), []
    for unit in (b'bohr', b'alat', b'alat=3.0', b'unknown'):
        yield 'crafted/cell-' + unit.decode(), clean + cell.replace(b'angstrom', unit) + pos, []
        for name, value in TOKENS:
            yield 'site/cell-scale-' + unit.decode() + '/' + name, clean + cell.replace(b'angstrom', b'alat=' + value) + pos, []
    for unit in (b'bohr', b'alat', b'angstrom', b'unknown'):
        yield 'crafted/positions-' + unit.decode(), clean + pos.replace(b'crystal', unit), []
    lattice = clean.replace(b'celldm(1)= 2.000000', b'lattice parameter (alat) = 2.0000 a.u.')
    yield 'crafted/lattice-alat', lattice, []
    for name, value in TOKENS:
        yield 'site/lattice-alat/' + name, lattice.replace(b'2.0000', value), []
    for extra in (b'End of molecular dynamics calculation', b'new unit-cell volume'):
        yield 'crafted/' + extra.decode().split()[0], clean + extra, []
        for name, value in TOKENS:
            yield 'site/' + extra.decode().split()[0] + '/' + name, clean + extra.replace(b' ', value, 1), []
    for smear in (b'marzari-vanderbilt', b'methfessel-paxton', b'fermi-dirac', b'unknown'):
        yield 'crafted/smear-' + smear.decode(), clean.replace(b'gaussian', smear), []
    for variant, data in [('no-geometry', b''), ('missing-alat', clean.replace(b' celldm(1)= 2.000000\n', b'')),
                          ('missing-nel', clean.replace(b' number of electrons = 1.0\n', b'')),
                          ('species-suffix', clean.replace(b'H', b'H1')),
                          ('cell-cut-short', clean + b'CELL_PARAMETERS (bohr)\n1 2\n')]:
        yield 'crafted/' + variant, data, []
    for arg in (['-h'], ['-v'], ['-z']):
        yield 'cli/' + arg[0], clean, arg


def orca_cases():
    # Fixtures made after the Perl was retired have no Perl golden.
    newer = {'h2o_opt_scf_failed.out', 'h2_scan_mos.out', 'hcn_nebci.out', 'nebts.out',
             'h2_rigid_scan.out'}
    paths = sorted(p for p in (HERE / 'fixtures/orca').glob('*.out') if p.name not in newer)
    paths += sorted((REPO / 'data/client/examples').rglob('*.out'))
    paths += sorted((REPO / 'data/client/examples').rglob('*.out.gz'))
    real = 0
    for path in paths:
        data = gzip.decompress(path.read_bytes()) if path.suffix == '.gz' else path.read_bytes()
        if b'Program Version' not in data[:10000]:
            continue
        real += 1
        yield str(path.relative_to(REPO)), data, []
    assert real, 'no real ORCA outputs found'
    clean = (b'Program Version 6.1.1 - RELEASE -\n'
             b'Your calculation utilizes the basis: STO-3G\n'
             b'Your calculation utilizes the auxiliary basis: def2/J\n'
             b' INPUT FILE\n========\nNAME = job.inp\n'
             b'| 1> ! HF STO-3G Opt Freq\n| 2> * xyz 0 1\n'
             b'| 3> %geom Calc_Hess true Recalc_Hess 5 Convergence tight end\n'
             b'| 4> %irc MaxIter 12 Direction both InitHess calc_numfreq end\n'
             b'| 5> GuessMix 75\n****END OF INPUT****\n'
             b' Total Charge Charge .... 0\n Multiplicity Mult .... 1\n'
             b' RI-approximation to the Coulomb term is turned on\n RIJ-COSX .... on\n'
             b'Auto-detected point group .... C2v\nPoint Group: Cs, sigma=1\n'
             b'CARTESIAN COORDINATES (ANGSTROEM)\n----------\n H 0.000 1.000 -2.000\n\n')
    yield 'crafted/clean', clean, []
    yield 'crafted/stray-decoy', clean + b'\xc2\xa0CARTESIAN COORDINATES (ANGSTROEM)\n\xff junk\n', []
    sites = [('version-header', b'Program Version'), ('version', b'6.1.1'),
             ('reported-basis-header', b'Your calculation utilizes the basis:'),
             ('reported-basis', b'basis: STO-3G'), ('aux-header', b'Your calculation utilizes the auxiliary basis:'),
             ('aux', b'def2/J'), ('input-header', b' INPUT FILE'), ('echo-index', b'| 1>'),
             ('echo-space', b'> !'), ('keyword-prefix', b'! HF'), ('keyword-space', b'HF STO-3G'),
             ('keyword-basis', b'STO-3G Opt'), ('xyz-header', b'* xyz'), ('charge', b'xyz 0'),
             ('multiplicity', b'xyz 0 1'), ('geom-block', b'%geom'), ('block-space', b'%geom '),
             ('calc-hess', b'Calc_Hess true'), ('calc-space', b'Calc_Hess '),
             ('recalc-header', b'Recalc_Hess'), ('recalc-number', b'Recalc_Hess 5'),
             ('convergence', b'Convergence tight'), ('irc-block', b'%irc'),
             ('irc-iterations', b'MaxIter 12'), ('irc-direction', b'Direction both'),
             ('irc-hess', b'InitHess calc_numfreq'), ('block-end', b'tight end'),
             ('guess', b'GuessMix'), ('echo-end', b'END OF INPUT'),
             ('charge-header', b' Total Charge Charge'), ('charge-number', b'Charge .... 0'),
             ('mult-header', b' Multiplicity Mult'), ('mult-number', b'Mult .... 1'),
             ('rijonx', b' RI-approximation to the Coulomb term is turned on'),
             ('rijcosx', b' RIJ-COSX .... on'), ('sym-header', b'Auto-detected point group'),
             ('sym-group', b'C2v'), ('thermo-header', b'Point Group:'), ('thermo-group', b'Cs'),
             ('geometry-header', b'CARTESIAN COORDINATES (ANGSTROEM)'),
             ('row-prefix', b' H 0.000'), ('symbol', b'H 0.000'),
             ('x', b'0.000'), ('y', b'1.000'), ('z', b'-2.000')]
    for site, old in sites:
        for name, value in TOKENS:
            replacement = value
            if site == 'row-prefix':
                replacement = value + old
            elif site == 'reported-basis':
                replacement = b'basis: ' + value
            elif site == 'echo-index':
                replacement = b'| ' + value + b'>'
            elif site == 'echo-space':
                replacement = b'>' + value + b'!'
            elif site == 'keyword-space':
                replacement = b'HF' + value + b'STO-3G'
            elif site == 'keyword-basis':
                replacement = value + b' Opt'
            elif site == 'symbol':
                replacement = value + b' 0.000'
            elif site == 'charge':
                replacement = b'xyz ' + value
            elif site == 'multiplicity':
                replacement = b'xyz 0 ' + value
            elif site in ('recalc-number', 'irc-iterations', 'irc-direction', 'irc-hess', 'convergence', 'calc-hess'):
                replacement = old.split()[0] + b' ' + value
            elif site in ('charge-number', 'mult-number'):
                replacement = old.rsplit(b' ', 1)[0] + b' ' + value
            assert old in clean, site
            yield 'site/' + site + '/' + name, clean.replace(old, replacement, 1), []
    tokens = (b'HF RHF UHF RKS UKS CCSD CCSD(T) RIJCOSX RIJONX NORI DEF2/J DEF2/JK SARC/J '
              b'R2SCAN-3C B97-3C PBEH-3C WB97X-3C HF-3C B3LYP PBE0 PBE BP86 BLYP TPSS M06L M06 '
              b'OPT LOOSEOPT NORMALOPT TIGHTOPT VERYTIGHTOPT OPTTS LOOSESCF NORMALSCF TIGHTSCF VERYTIGHTSCF '
              b'D3BJ D3ZERO D3 D4 DEFGRID1 DEFGRID2 DEFGRID3 FREQ NUMFREQ ANFREQ ENGRAD NMR IRC SCANTS').split()
    for token in tokens:
        data = clean.replace(b'! HF STO-3G Opt Freq', b'! ' + token + b' STO-3G')
        yield 'crafted/keyword-' + token.decode().replace('/', '_'), data, []
        for name, value in TOKENS:
            yield ('site/keyword-' + token.decode().replace('/', '_') + '/' + name,
                   data.replace(b'! ' + token + b' ', b'! ' + value + b' '), [])
        if token in (b'IRC', b'OPTTS'):
            for name, value in TOKENS:
                for field in (b'Recalc_Hess 5', b'MaxIter 12', b'Direction both', b'InitHess calc_numfreq'):
                    yield ('site/active-' + token.decode() + '-' + field.split()[0].decode() + '/' + name,
                           data.replace(field, field.split()[0] + b' ' + value), [])
    for key, data in [('no-geometry', b''), ('truncated', clean.rstrip(b'\n')),
                      ('last-complete', clean + b'CARTESIAN COORDINATES (ANGSTROEM)\n--\n H 3.000 2.000 1.000'),
                      ('no-keywords', clean.replace(b'! HF STO-3G Opt Freq', b'')),
                      ('mult-3', clean.replace(b'Mult .... 1', b'Mult .... 3')),
                      ('analytic-irc', clean.replace(b'Opt Freq', b'IRC').replace(b'calc_numfreq', b'calc_anfreq')),
                      ('thermo-group', clean.replace(b'Auto-detected point group', b'ignored')),
                      ('group-c1', clean.replace(b'C2v', b'C1'))]:
        yield 'crafted/' + key, data, []
    for arg in (['-h'], ['-v'], ['-z']):
        yield 'cli/' + arg[0], clean, arg


def nwchem_cases():
    paths = sorted((HERE / 'fixtures/nwchem').glob('*.out'))
    paths += sorted((HERE / 'fixtures/nwchem').glob('*.nwout'))
    # Fixtures made after the Perl was retired have no Perl golden.
    newer = {'h2o_dft_optfreq.eprint', 'h2o_opt_scf_failed.eprint'}
    paths += sorted(p for p in (HERE / 'fixtures/nwchem').glob('*.eprint') if p.name not in newer)
    paths += sorted((REPO / 'data/client/examples').rglob('*.eprint'))
    paths += sorted((REPO / 'data/client/examples').glob('**/nwchem-*/*.out'))
    paths += sorted((REPO / 'data/client/examples').glob('**/nwchem-*/stored/*/Outputs/*.out'))
    assert paths, 'no real NWChem outputs found'
    for path in paths:
        yield str(path.relative_to(REPO)), path.read_bytes(), []
    clean = (b'echo of input deck\ntitle "water|test"\ncharge 0\ngeometry units angstrom\n'
             b'O 0.000 1.000 -2.000\nH1 1.000 2.000 3.000\nend\n'
             b'basis "ao basis" spherical\nO library "sto-3g"\nH library "6-31g"\nend\n'
             b'scf\nnopen 0\nrhf\nend\ntask scf energy\n==========\n'
             b' open shells = 0\n Group name C2v\n')
    yield 'crafted/clean', clean, []
    yield 'crafted/stray-decoy', clean + b'\xc2\xa0Group name D9h\n\xff junk\n', []
    sites = [('echo', b'echo of input deck'), ('echo-end', b'=========='),
             ('title-key', b'title'), ('title', b'"water|test"'), ('charge-key', b'charge'),
             ('charge', b'charge 0'), ('geom-key', b'geometry'), ('units', b'angstrom'),
             ('row-prefix', b'O 0.000'), ('symbol', b'O 0.000'), ('suffix', b'H1'),
             ('x', b'0.000'), ('y', b'1.000 -2.000'), ('z', b'-2.000'), ('geom-end', b'end\nbasis'),
             ('basis-header', b'basis "ao basis"'), ('spherical', b'spherical'),
             ('basis-comment', b'O library'), ('library-key', b'library'),
             ('library-symbol', b'O library'), ('library-name', b'"sto-3g"'),
             ('basis-end', b'end\nscf'), ('scf-key', b'scf\nnopen'), ('nopen', b'nopen 0'),
             ('restriction', b'rhf'), ('scf-end', b'end\ntask'), ('task-key', b'task'),
             ('task-theory', b'task scf'), ('task-runtype', b'energy'),
             ('open-header', b'open shells'), ('open-number', b'shells = 0'),
             ('point-group-header', b' Group name'), ('point-group', b'C2v')]
    for site, old in sites:
        for name, value in TOKENS:
            replacement = value
            if site == 'row-prefix':
                replacement = value + old
            elif site == 'symbol':
                replacement = value + b' 0.000'
            elif site == 'charge':
                replacement = b'charge ' + value
            elif site == 'y':
                replacement = value + b' -2.000'
            elif site == 'nopen':
                replacement = b'nopen ' + value
            elif site == 'library-symbol':
                replacement = value + b' library'
            elif site == 'task-theory':
                replacement = b'task ' + value
            elif site == 'open-number':
                replacement = b'shells = ' + value
            elif site in ('geom-end', 'basis-end', 'scf-end'):
                replacement = value + b'\n' + old.split(b'\n')[1]
            assert old in clean, site
            yield 'site/' + site + '/' + name, clean.replace(old, replacement, 1), []
    for unit in (b'bohr', b'au', b'nanometers', b'nm', b'picometers', b'pm'):
        yield 'crafted/unit-' + unit.decode(), clean.replace(b'angstrom', unit), []
        for token, value in TOKENS:
            yield 'site/unit-' + unit.decode() + '/' + token, clean.replace(b'angstrom', unit + value), []
    for mult in (b'singlet', b'doublet', b'triplet', b'quartet', b'quintet', b'sextet', b'septet', b'octet'):
        yield 'crafted/spin-' + mult.decode(), clean.replace(b'nopen 0', mult), []
        for name, value in TOKENS:
            yield 'site/spin-' + mult.decode() + '/' + name, clean.replace(b'nopen 0', value + mult), []
    for theory in (b'scf', b'dft', b'mp2', b'direct_mp2', b'ccsd', b'ccsd(t)', b'ccsd+t(ccsd)',
                   b'rimp2', b'mcscf', b'selci', b'gapss', b'pspw', b'unknown'):
        yield 'crafted/theory-' + theory.decode(), clean.replace(b'task scf', b'task ' + theory), []
    for task in (b'gradient', b'optimize', b'saddle', b'frequencies', b'freq', b'dynamics', b'md', b'thermodynamics',
                 b'property', b'energyproperty', b'energyesp', b'energycar-parrinello', b'unknown'):
        yield 'crafted/task-' + task.decode(), clean.replace(b'energy', task), []
    for tasks in (b'task scf optimize\ntask scf freq\ntask scf property\n', b'task scf\n', b'task_ignored\n', b'task scf optimize'):
        yield 'crafted/tasks-' + tasks.hex(), clean.replace(b'task scf energy\n', tasks), []
    dft = b'dft\nmult 3\nodft\nxc slater vwn_5\nend\n'
    mp = b'mp2\nfreeze core 1 virtual 2\nend\n'
    cc = b'ccsd\nfreeze\nend\n'
    numerical = b'basis "ao basis" cartesian\n# skip\nO S\n 1.0 0.2\nend\n'
    crystal = (b'geometry units bohr\nsystem crystal\nlat_a 1.0D+00\nlat_b 2.0\nlat_c 3.0\n'
               b'alpha 90\nbeta 90\ngamma 90\nend\nO 0.1 0.2 0.3\nend\n')
    variants = [('dft', b'scf\nnopen 0\nrhf\nend\n', dft),
                ('mp', b'scf\nnopen 0\nrhf\nend\n', mp),
                ('cc', b'scf\nnopen 0\nrhf\nend\n', cc),
                ('numerical', b'basis "ao basis" spherical\nO library "sto-3g"\nH library "6-31g"\nend\n', numerical),
                ('crystal', b'geometry units angstrom\nO 0.000 1.000 -2.000\nH1 1.000 2.000 3.000\nend\n', crystal)]
    for section, old, block in variants:
        data = clean.replace(old, block)
        yield 'crafted/' + section, data, []
        # Poison each whitespace-delimited token in each auxiliary section,
        # retaining row position so every regex/numeric site is exercised.
        offset = 0
        for i, word in enumerate(block.split()):
            start = block.index(word, offset)
            end = start + len(word)
            offset = end
            for name, value in TOKENS:
                mutated = block[:start] + value + block[end:]
                yield 'site/' + section + '-' + str(i) + '/' + name, clean.replace(old, mutated), []
    for xc in (b'svwn_5', b'svwn_1_rpa', b'blyp', b'adiabatic', b'b3lyp', b'beckehnh', b'slater', b'becke88',
               b'HFexch', b'becke3', b'vwn_1', b'vwn_2', b'vwn_3', b'vwn_4', b'vwn_5', b'vwn_1_rpa',
               b'perdew81', b'pw91lda', b'lyp', b'perdew86', b'perdew91'):
        yield 'crafted/xc-' + xc.decode(), clean.replace(b'scf\nnopen 0\nrhf\nend', b'dft\nxc ' + xc + b'\nend'), []
    final = (b'Output coordinates in angstroms\n\nNo Tag Charge X Y Z\n-----\n'
             b' 1 O 8.0 4.0 5.0 6.0\n\n')
    yield 'crafted/final-geometry', clean + final, []
    for i, word in enumerate((b'Output coordinates in angstroms', b' 1 O', b'O 8.0', b'8.0', b'4.0', b'5.0', b'6.0')):
        for name, value in TOKENS:
            yield 'site/final-' + str(i) + '/' + name, clean + final.replace(word, value), []
    trace = (b'%begin%input file\ntitle trace\ngeometry\nsymmetry c2v\n'
             b'bas_input%end\nbegin%cartesian coordinates\n1 2 3\n4 5 6\nend%cartesian coordinates\n'
             b'begin%atomic tags\nO\nH1\nend%atomic tags\nend\n')
    yield 'crafted/trace', trace, []
    for i, word in enumerate((b'%begin%input file', b'bas_input%end', b'begin%cartesian coordinates',
                              b'1 2 3', b'end%cartesian coordinates', b'begin%atomic tags', b'O', b'H1', b'end%atomic tags')):
        for name, value in TOKENS:
            yield 'site/trace-' + str(i) + '/' + name, trace.replace(word, value, 1), []
    order_basis = b'basis "ao basis" spherical\n' + b''.join(
        sym + b' library "sto-3g"\n' for sym in (b'O', b'H', b'C', b'N', b'F', b'S')) + b'end\n'
    for name, data in [('empty', b''), ('no-charge', clean.replace(b'charge 0\n', b'')),
                       ('basis-order', clean.replace(b'basis "ao basis" spherical\nO library "sto-3g"\nH library "6-31g"\nend\n', order_basis)),
                       ('dft-inner', clean.replace(b'scf\nnopen 0\nrhf\nend', b'dft\nmult 3\ndft\nend')),
                       ('freeze-default', clean.replace(b'scf\nnopen 0\nrhf\nend', b'mp2\nfreeze\nend')),
                       ('freeze-number', clean.replace(b'scf\nnopen 0\nrhf\nend', b'mp2\nfreeze 1\nend')),
                       ('rimp-frozen', clean.replace(b'scf\nnopen 0\nrhf\nend', b'mp2\nfreeze 1\nend').replace(b'task scf', b'task rimp2')),
                       ('wildcard', clean.replace(b'O library', b'* library')),
                       ('unquoted-basis', clean.replace(b'"sto-3g"', b'sto-3g')),
                       ('byatom-basis', clean.replace(b'O library "sto-3g"', b'O1 S\n 1 1')),
                       ('fortran-coordinate', clean.replace(b'0.000', b'1.0D+00')),
                       ('vectors', clean.replace(b'O 0.000 1.000 -2.000', b'system crystal\nlattice_vectors\n1 0 0\n0 1 0\n0 0 1\nend\nO 0 0 0')),
                       ('zmat', clean.replace(b'O 0.000 1.000 -2.000', b'zmatrix\nO\nend')),
                       ('comment', clean.replace(b'O 0.000', b'# comment\n\n symmetry c1\nO 0.000')),
                       ('rohf', clean.replace(b'rhf', b'rohf')), ('uhf', clean.replace(b'rhf', b'uhf'))]:
        yield 'crafted/' + name, data, []
    for sym in (b'He', b'Ne', b'Ar', b'Kr', b'Xe', b'Rn', b'Ha'):
        yield 'crafted/core-' + sym.decode(), clean.replace(b'O 0.000', sym + b' 0.000').replace(
            b'scf\nnopen 0\nrhf\nend', b'mp2\nfreeze\nend'), []
    for arg in (['-h'], ['-v'], ['-z']):
        yield 'cli/' + arg[0], clean, arg


def g16_cases():
    from g16_expt_cases import cases
    return cases()


def canonical(files, code):
    result = dict(files)
    if code == 'nwchem':
        for name, value in files.items():
            if name.endswith('.gbs') and value.startswith(b'NameBasis\n'):
                lines = value.splitlines(keepends=True)
                assert lines[-2:] == [b'  END\n', b'EndNameBasis\n']
                result[name] = b''.join(lines[:2] + sorted(lines[2:-2]) + lines[-2:])
    return result


def run(script, data, args, directory, perl=False):
    directory.mkdir(parents=True)
    filename = 'job.qmout'
    if args and args[0].startswith('--input-name='):
        filename, args = args[0].split('=', 1)[1], args[1:]
    (directory / filename).write_bytes(data)
    env = dict(os.environ, ECCE_HOME=str(REPO))
    if script.name == 'Gaussian-16.expt':
        shutil.copyfile(str(script), str(directory / script.name))
        env['PYTHONPATH'] = str(SCRIPTS)
        script = Path(script.name)
    if args and args[0] == '--seed-basis':
        (directory / (Path(filename).stem + '.gbs')).write_bytes(b'old basis\n')
        args = args[1:]
    if args and args[0] == '--without-translator':
        env['ECCE_HOME'] = str(directory)
        env['PERL5LIB'] = str(HERE / 'perl')
        args = args[1:]
    input_arg = [filename]
    if args and args[0] in ('--no-input-arg', '--missing-input'):
        input_arg = [] if args[0] == '--no-input-arg' else ['missing']
        args = args[1:]
    command = (['perl'] if perl else [sys.executable]) + [str(script)] + args + input_arg
    result = subprocess.run(command, cwd=str(directory), env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
    files = {p.name: p.read_bytes() for p in directory.iterdir() if p.name not in (filename, 'Gaussian-16.expt')}
    files.update(stdout=result.stdout, stderr=result.stderr, rc=str(result.returncode).encode('ascii'))
    return files


def encode(files):
    return {key: base64.b64encode(value).decode('ascii') for key, value in files.items()}


def main():
    parser = argparse.ArgumentParser(__doc__)
    parser.add_argument('--code', choices=sorted(CODES), default='ecceqm')
    parser.add_argument('--oracle-dir', type=Path)
    parser.add_argument('--capture', type=Path)
    parser.add_argument('--artifacts', type=Path)
    parser.add_argument('--golden', type=Path)
    parser.add_argument('--self-test', action='store_true')
    args = parser.parse_args()
    args.golden = args.golden or HERE / ('expected/expt-' + args.code + '-bytes.json')
    script = CODES[args.code] + '.expt'
    if args.capture and not args.oracle_dir:
        parser.error('--capture requires original Perl --oracle-dir')
    root = args.artifacts or Path(tempfile.mkdtemp(prefix='expt-byte-test-'))
    expected = json.loads(args.golden.read_text()) if not args.capture else {}
    count = 0
    try:
        for name, data, cli in globals()[args.code + '_cases']():
            work = root / name
            if args.oracle_dir:
                want = run(args.oracle_dir / script, data, cli, work / 'perl', True)
            else:
                assert name in expected, 'missing golden: ' + name
                want = {k: base64.b64decode(v) for k, v in expected[name].items()}
            got = run(SCRIPTS / script, data, cli, work / 'python')
            if args.code == 'nwchem':
                for key, value in got.items():
                    if key.endswith('.gbs') and value.startswith(b'NameBasis\n'):
                        symbols = [line[4:].partition(b' library ')[0] for line in value.splitlines()[2:-2]]
                        assert symbols == sorted(symbols), name + ': Python named basis is not sorted by element'
            if args.artifacts:
                for version, products in (('perl', want), ('python', got)):
                    for key, value in products.items():
                        target = work / (version + '-raw-products') / key
                        target.parent.mkdir(parents=True, exist_ok=True)
                        target.write_bytes(value)
            want = canonical(want, args.code)
            got = canonical(got, args.code)
            if args.capture:
                expected[name] = encode(want)
            if args.self_test and count == 0:
                got['stdout'] += b'BROKEN'
            if got != want:
                for key in sorted(set(got) | set(want)):
                    if got.get(key) != want.get(key):
                        print('FAIL: {} {}\nPerl: {!r}\nPython: {!r}'.format(name, key, want.get(key), got.get(key)))
                raise AssertionError('byte mismatch: ' + name)
            if args.artifacts:
                for version, products in (('perl', want), ('python', got)):
                    for key, value in products.items():
                        target = work / (version + '-products') / key
                        target.parent.mkdir(parents=True, exist_ok=True)
                        target.write_bytes(value)
                for key in sorted(want):
                    left = work / 'perl-products' / key
                    right = work / 'python-products' / key
                    command = ['cmp', str(left), str(right)]
                    print('$ ' + ' '.join(shlex.quote(v) for v in command), flush=True)
                    subprocess.run(command, check=True)
                    print('cmp rc=0', flush=True)
                    command = ['sha256sum', str(left), str(right)]
                    print('$ ' + ' '.join(shlex.quote(v) for v in command), flush=True)
                    subprocess.run(command, check=True)
            count += 1
        assert count == len(expected), 'case count drift: {} != {}'.format(count, len(expected))
        if args.capture:
            args.capture.write_text(json.dumps(expected, indent=2, sort_keys=True) + '\n')
        note = '; NameBasis .gbs element lines canonicalised' if args.code == 'nwchem' else ''
        print('PASS: {} {} cases; stdout/stderr/rc and every written file byte-identical{}'.format(script, count, note))
    finally:
        if not args.artifacts:
            shutil.rmtree(str(root))


if __name__ == '__main__':
    main()
