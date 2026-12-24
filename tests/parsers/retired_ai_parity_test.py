#!/usr/bin/env python3
"""Perl-vs-Python byte parity tests for retired ai.* input generators.

When perl is available, runs both the unmodified Perl original under
tests/parsers/perl/ and the Python port under scripts/parsers/ on every case
and asserts byte-for-byte identity of stdout, stderr, exit code and every
written file. When perl is absent, checks Python against SHA-256 hashes
captured from the Perl original in tests/parsers/expected/retired-ai-bytes.json.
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
GOLDEN = HERE / 'expected/retired-ai-bytes.json'

CODES = {
    'gauss09': ('ai.gauss09', 'g09.tpl'),
    'gauss03': ('ai.gauss03', 'g03.tpl'),
    'gauss98': ('ai.gauss98', 'g98.tpl'),
    'gamess-uk': ('ai.gamess-uk', 'gamess-uk.tpl'),
}

WATER_FRAG = (
    b'# MVM\n'
    b'title: water_test\n'
    b'type: molecule\n'
    b'num_atoms: 3\n'
    b'atom_info: symbol cart\n'
    b'atom_list:\n'
    b'O 0.0 0.0 0.117\n'
    b'H 0.0 0.757 -0.469\n'
    b'H 0.0 -0.757 -0.469\n'
)

ROUTE_BASIS = b'useRouteCard 6-31G* false\n'

EXPLICIT_BASIS = (
    b'O 0\nS 3 1.00\n 130.7 0.154\n****\n'
    b'D 1 1.00\n 0.8 1.0\n****\n'
    b'F 1 1.00\n 1.2 1.0\n****\n'
    b'H 0\nS 3 1.00\n 3.425 0.154\n****\n'
)

EXPLICIT_ECP_BASIS = EXPLICIT_BASIS + b'\nECP\nO 0\nO-ECP 2 10\n****\n'

CONSTRAINTS = (
    b'<Constraints>\n'
    b'  <Constraint Type="bond">\n'
    b'    <Value>1.05</Value>\n'
    b'    <Group>0 1</Group>\n'
    b'  </Constraint>\n'
    b'  <Constraint Type="angle">\n'
    b'    <Value>105</Value>\n'
    b'    <Group>1 0 2</Group>\n'
    b'  </Constraint>\n'
    b'  <Constraint Type="torsion">\n'
    b'    <Value></Value>\n'
    b'    <Group>0 1 2 0</Group>\n'
    b'  </Constraint>\n'
    b'  <Constraint Type="fixed">\n'
    b'    <Value>9.9</Value>\n'
    b'    <Group>0</Group>\n'
    b'  </Constraint>\n'
    b'  <Constraint>\n'
    b'    <Group>1</Group>\n'
    b'  </Constraint>\n'
    b'</Constraints>\n'
)


def param_bytes(items):
    return b''.join(k + b': ' + v + b'\n' for k, v in items)


def gauss_cases(code):
    _, tpl_name = CODES[code]
    tpl = (SCRIPTS / tpl_name).read_bytes()
    base_params = [
        (b'title', b'water_calc'),
        (b'annotation', b'Water test'),
        (b'MemorySize', b'2'),
        (b'Category', b'SCF'),
        (b'Theory', b'RHF'),
        (b'RunType', b'Energy'),
        (b'Charge', b'0'),
        (b'ChemSys.Multiplicity', b'1'),
        (b'ES.Theory.UseSymmetry', b'1'),
        (b'Symmetry', b'C2v'),
    ]

    def case(name, extra_params=(), frag=WATER_FRAG, basis=ROUTE_BASIS,
             con=None, template=tpl, args=None, debug=False):
        files = {'deck.tpl': template}
        if extra_params is not None:
            files['x.param'] = param_bytes(base_params + list(extra_params))
        if frag is not None:
            files['x.frag'] = frag
        if basis is not None:
            files['x.basis'] = basis
        if con is not None:
            files['x.con'] = con
        if args is None:
            args = ['-n', 'x', '-p', '-f', '-b', '-t', 'deck.tpl']
            if con is not None:
                args.insert(-2, '-c')
        return name, files, args, debug

    yield case('basic/rhf-route')
    yield case('basic/rhf-route-spherical', args=['-n', 'x', '-p', '-f', '-b', '-s', '-t', 'deck.tpl'])
    yield case('basic/rhf-explicit-df', basis=EXPLICIT_BASIS)
    yield case('basic/rhf-explicit-df-spherical', basis=EXPLICIT_BASIS, args=['-n', 'x', '-p', '-f', '-b', '-s', '-t', 'deck.tpl'])
    yield case('basic/rhf-explicit-ecp', basis=EXPLICIT_ECP_BASIS)
    yield case('basic/rhf-debug', extra_params=[(b'CreateCheckpoint', b'1')], debug=True)
    yield case('basic/checkpoint', extra_params=[(b'CreateCheckpoint', b'1')])
    yield case('basic/bq-atoms', frag=WATER_FRAG + b'atom_behavior_list:\nNORMAL\nBQX\nNORMAL\n')
    yield case('basic/non-symbol-frag', frag=b'# MVM\ntitle: num\nnum_atoms: 1\natom_info: number cart\natom_list:\n8 0 0 0\n')
    yield case('basic/empty-frag', frag=b'# MVM\ntitle: empty\nnum_atoms: 0\natom_info: symbol cart\natom_list:\n')

    # SCF / MP / CC / CI / MCSCF / SE / Bad category theories
    for label, cat, theory, extra in [
        ('rohf', b'SCF', b'ROHF', []),
        ('uhf', b'SCF', b'UHF', [(b'ChemSys.Multiplicity', b'3')]),
        ('bad-scf', b'SCF', b'BOGUS', []),
        ('rmp2', b'MP', b'RMP2', [(b'ES.Theory.MP.Direct', b'Semi-Direct')]),
        ('rmp2-fc-default', b'MP', b'RMP2(FC)', [(b'FrozenCoreValue', b'1'), (b'ES.Theory.MP.Direct', b'Direct')]),
        ('rmp2-rw-core', b'MP', b'RMP2(FC)', [(b'FrozenCoreValue', b'2'), (b'ExcludedVirtualValue', b'3'), (b'ES.Theory.MP.Direct', b'Full-Direct')]),
        ('rmp2-rw-virt-only', b'MP', b'RMP2', [(b'ExcludedVirtualValue', b'2'), (b'ES.Theory.MP.Direct', b'In Core')]),
        ('rmp4-sdq-fc', b'MP', b'RMP4(SDQ)(FC)', [(b'ES.Theory.UseFrozenCores', b'1')]),
        ('rmp4-full', b'MP', b'RMP4', []),
        ('romp2', b'MP', b'ROMP2', []),
        ('bad-mp', b'MP', b'BADMP', []),
        ('rccsd', b'CC', b'RCCSD', [(b'CC.ConvergenceIterations', b'50')]),
        ('uccsd-t-fc', b'CC', b'UCCSD(T)(FC)', [(b'FrozenCoreValue', b'1'), (b'CC.ConvergenceEnergy.Value', b'1e-6')]),
        ('rqcisd-t', b'CC', b'RQCISD(T)', []),
        ('bad-cc', b'CC', b'BADCC', []),
        ('cis', b'CI', b'CIS', [(b'CI.ConvergenceStates', b'5'), (b'CI.ConvergenceIterations', b'40')]),
        ('cisd-fc', b'CI', b'CISD(FC)', [(b'FrozenCoreValue', b'2'), (b'CI.ConvergenceEnergy.Value', b'1e-7')]),
        ('ci-other', b'CI', b'CIBOGUS', []),
        ('mcscf-cas', b'MCSCF', b'CASSCF', [(b'MCSCF.ConvergenceGradient.Value', b'1e-5'), (b'MCSCF.ConvergenceIterations', b'30')]),
        ('mcscf-bad', b'MCSCF', b'BADMC', []),
        ('se-am1', b'SE', b'AM1', []),
        ('bad-cat', b'BOGUSCAT', b'RHF', []),
    ]:
        yield case('theory/' + label,
                   extra_params=[(b'Category', cat), (b'Theory', theory)] + extra,
                   basis=None if cat == b'SE' else ROUTE_BASIS,
                   args=['-n', 'x', '-p', '-f', '-t', 'deck.tpl'] if cat == b'SE' else None)

    # DFT combined functionals (including G09/G03 extensions, G98 subset, MPW1K/BB1K IOp, None, unmatched)
    for label, theory, xc in [
        ('b3lyp', b'RDFT', b'B3LYP (hybrid)'),
        ('svwn', b'UDFT', b'SVWN 1/RPA (local)'),
        ('svwn5', b'RODFT', b'SVWN 5 (local)'),
        ('blyp', b'RDFT', b'BLYP (nonlocal)'),
        ('bhandh', b'RDFT', b'Becke Half and Half (hybrid)'),
        ('m06', b'RDFT', b'M06 (hybrid)'),
        ('mpw1k', b'RDFT', b'MPW1K (hybrid)'),
        ('bb1k', b'RDFT', b'BB1K (hybrid)'),
        ('m11', b'RDFT', b'M11 (range)'),
        ('wb97xd', b'RDFT', b'wB97XD (range)'),
        ('tpssh', b'RDFT', b'TPSSh (hybrid)'),
        ('thcthhyb', b'RDFT', b'tHCTHhyb (hybrid)'),
        ('bhandhlyp', b'RDFT', b'Becke Half and LYP Half (hybrid)'),
        ('unmatched-xc', b'RDFT', b'MN15 (hybrid)'),
        ('bad-dft', b'BADDFT', b'B3LYP (hybrid)'),
    ]:
        yield case('dft-xc/' + label,
                   extra_params=[(b'Category', b'DFT'), (b'Theory', theory), (b'XCFunctionals', xc)],
                   debug=(label == 'unmatched-xc'))

    for label, exch, corr in [
        ('slater-vwn', b'Slater (local)', b'VWN 1/RPA (local)'),
        ('xa-vwn5', b'X-Alpha (local)', b'VWN 5 (local)'),
        ('b-lyp', b'Becke88 (nonlocal)', b'Lee-Yang-Parr (nonlocal)'),
        ('pw91-p86', b'Perdew-Wang 91', b'Perdew 1986 (nonlocal)'),
        ('mpw-pw91', b'Modified Perdew-Wang 91', b'Perdew 1991 (nonlocal)'),
        ('g96-b95', b'Gill 96', b'Becke95 (nonlocal)'),
        ('pbe-pbe', b'PBE 96', b'PBE 96 (nonlocal)'),
        ('o-tpss', b'OPTX', b'TPSS'),
        ('tpss-revtpss', b'TPSS', b'RevTPSS'),
        ('revtpss-kcis', b'RevTPSS', b'KCIS'),
        ('brx-brc', b'Becke89', b'BRC'),
        ('pkzb-pkzb', b'PKZB', b'PKZB'),
        ('wpbeh-pl', b'wPBEh', b'Perdew 1981 (local)'),
        ('pbeh-bad', b'PBEh', b'UnknownCorr'),
    ]:
        yield case('dft-split/' + label,
                   extra_params=[(b'Category', b'DFT'), (b'Theory', b'RDFT'),
                                 (b'XCFunctionals', b'None'),
                                 (b'ExchangeFunctionals', exch),
                                 (b'CorrelationFunctionals', corr)],
                   debug=(label == 'pbeh-bad'))

    # Runtypes
    for label, rt, extra, con in [
        ('geom-min', b'Geometry', [(b'SearchFor', b'Minimum'), (b'ES.Runtype.GeomOpt.ConvergenceGradient', b'Tight'), (b'ES.Runtype.GeomOpt.MaximumStepsValue', b'45'), (b'InitialHessian', b'Calculate'), (b'ES.Theory.UseCartesian', b'1')], None),
        ('geom-ts-con', b'Geometry', [(b'SearchFor', b'Transition State'), (b'ES.Runtype.GeomOpt.ConvergenceGradient', b'Very Tight')], CONSTRAINTS),
        ('geom-con-c1', b'Geometry', [(b'Symmetry', b'C1'), (b'ES.Runtype.GeomOpt.ConvergenceGradient', b'Loose')], CONSTRAINTS),
        ('geom-med-unmatched', b'Geometry', [(b'ES.Runtype.GeomOpt.ConvergenceGradient', b'Medium')], None),
        ('grad-fd', b'Gradient', [(b'ES.Runtype.Gradient.Method', b'Finite Difference'), (b'ES.Runtype.Gradient.FiniteStepSize', b'0.0025')], None),
        ('vib-num2', b'Vibration', [(b'ES.Runtype.Vibration.Method', b'Numerical 2nd Derivative'), (b'ES.Runtype.Vibration.FiniteStepSize', b'0.005')], None),
        ('vib-num12', b'Vibration', [(b'ES.Runtype.Vibration.Method', b'Numerical 1st and 2nd Derivative')], None),
        ('geovib', b'GeoVib', [(b'SearchFor', b'Minimum'), (b'ES.Runtype.Vibration.FiniteStepSize', b'0.001')], None),
        ('irc', b'IRC', [], None),
        ('polar-analytic-num', b'Polarizability', [(b'ES.Runtype.Polar.Method', b'Numerical Polariz.'), (b'EFieldStepSize', b'0.001')], None),
        ('polar-grad-enonly', b'Polarizability', [(b'Theory', b'ROHF'), (b'ES.Runtype.Polar.Method', b'Numerical Polariz. + Hyperpol.'), (b'EFieldStepSize', b'0.002')], None),
        ('polar-energy-only', b'Polarizability', [(b'Category', b'CC'), (b'Theory', b'RCCSD'), (b'EFieldStepSize', b'0.003')], None),
        ('mag-giao', b'Magnetic', [(b'Magnetic.Method', b'Gauge-Independent Atomic Orbitals')], None),
        ('mag-csgt', b'Magnetic', [(b'Magnetic.Method', b'Continuous Set of Gauge Transformations')], None),
        ('mag-igaim', b'Magnetic', [(b'Magnetic.Method', b'Atoms-In-Molecules Gauge')], None),
        ('mag-single', b'Magnetic', [(b'Magnetic.Method', b'Single Origin')], None),
        ('mag-default', b'Magnetic', [], None),
        ('localize', b'localizeMO', [], None),
        ('bad-rt', b'InvalidRunType', [], None),
    ]:
        yield case('runtype/' + label, extra_params=[(b'RunType', rt)] + extra, con=con)

    # Symmetry, SCF, SCRF, Grid, Guess, Dispersion, NBO, Mayer, AIM, DiskSize
    for label, extra in [
        ('nosymm', [(b'ES.Theory.UseSymmetry', b'0')]),
        ('sym-cstarv', [(b'Symmetry', b'C*V')]),
        ('sym-dstarh', [(b'Symmetry', b'D*H')]),
        ('sym-dinfh', [(b'Symmetry', b'D(inf)h')]),
        ('sym-unknown', [(b'Symmetry', b'Unknown')]),
        ('scf-all', [(b'SCF.ConvergenceIterations', b'128'), (b'SCF.LevelShiftSize', b'0.25'), (b'ES.Theory.SCF.Direct', b'In Core'), (b'SCF.ConvergenceAlgorithm', b'Quadratic'), (b'SCF.ConvergenceDensity.Value', b'1e-8'), (b'DiskSize', b'50')]),
        ('scf-disk-nodis', [(b'ES.Theory.SCF.Direct', b'To Disk'), (b'SCF.ConvergenceAlgorithm', b'Iterative SCF')]),
        ('scf-sd', [(b'SCF.ConvergenceAlgorithm', b'Steepest Descent')]),
        ('scf-diis', [(b'SCF.ConvergenceAlgorithm', b'DIIS')]),
        ('scf-bad-log', [(b'SCF.ConvergenceDensity.Value', b'0')]),
        ('scrf-default', [(b'ES.Theory.SCF.UseSCRF', b'1')]),
        ('scrf-cpcm-water', [(b'ES.Theory.SCF.UseSCRF', b'1'), (b'ES.Theory.SCF.SCRF', b'CPCM'), (b'ES.Theory.SCF.Solvent', b'Ethanol')]),
        ('scrf-manual-eps', [(b'ES.Theory.SCF.UseSCRF', b'1'), (b'ES.Theory.SCF.Solvent', b'Manual'), (b'ES.Theory.SCF.Dielectric', b'42.5')]),
        ('scrf-manual-noeps', [(b'ES.Theory.SCF.UseSCRF', b'1'), (b'ES.Theory.SCF.Solvent', b'Manual')]),
        ('grid-coarse', [(b'ES.Theory.DFT.GridDensity', b'Coarse')]),
        ('grid-fine', [(b'ES.Theory.DFT.GridDensity', b'Fine')]),
        ('grid-ultrafine', [(b'ES.Theory.DFT.GridDensity', b'Ultra Fine')]),
        ('grid-superfine', [(b'ES.Theory.DFT.GridDensity', b'Super Fine')]),
        ('guess-core', [(b'SCF.InitialGuess', b'Core Hamiltonian')]),
        ('guess-gauss', [(b'SCF.InitialGuess', b'Gaussian Guess')]),
        ('guess-g98', [(b'SCF.InitialGuess', b'Gaussian-98 Guess')]),
        ('guess-huckel', [(b'SCF.InitialGuess', b'Extended Huckel')]),
        ('disp-d2', [(b'ES.Theory.DFT.Dispersion', b'Grimme D2')]),
        ('disp-d3bj', [(b'ES.Theory.DFT.Dispersion', b'Grimme D3(BJ)')]),
        ('disp-pfd', [(b'ES.Theory.DFT.Dispersion', b'Petersson-Frisch')]),
        ('disp-old-gd3bj', [(b'ES.Theory.DFT.UseGD3BJ', b'1')]),
        ('nbo-mayer-aim', [(b'UseNBO', b'1'), (b'UseMayer', b'1'), (b'UseAIM', b'1')]),
    ]:
        yield case('opts/' + label, extra_params=extra)

    # Custom template exercising auxiliary resolvers
    aux_tpl = (
        b'##AIMOptions##\n'
        b'##DFTOptions##\n'
        b'##ConvergenceEnergy##\n'
        b'##GeomOpt.ConvergenceEnergy##\n'
        b'##ConvergenceGradient##\n'
        b'##GeomOpt.ConvergenceGradient##\n'
        b'##ConvergenceAlgorithm##\n'
        b'##Tolerance.Energy##\n'
        b'##Tolerance.Gradient##\n'
        b'##SearchFor##\n'
        b'##ChargeDensityFit##\n'
        b'##ExchangeCorrelationFit##\n'
        b'##oldbasis##\n'
        b'##dumpData##\n'
    )
    yield case('aux/resolvers',
               extra_params=[
                   (b'ES.Theory.AIM.UseAIM', b'1'),
                   (b'ES.Theory.AIM.AIM', b'Charges'),
                   (b'SCF.LevelShiftSize', b'0.5'),
                   (b'ConvergenceTolerance', b'1e-6'),
                   (b'ConvergenceAlgorithm', b'iscf'),
                   (b'Tolerance', b'1e-5'),
                   (b'SearchFor', b'Minimum'),
                   (b'ChargeDensityFit', b'TRUE'),
                   (b'ExchangeCorrelationFit', b'TRUE'),
               ],
               basis=b'Basis "6-31G*"\n',
               template=aux_tpl)

    # CLI & error paths
    yield case('cli/help', args=['-h'])
    yield case('cli/version', args=['-v'])
    yield case('cli/no-template', args=['-n', 'x', '-p', '-f'])
    yield case('cli/missing-param', extra_params=None)
    yield case('cli/missing-frag', frag=None)
    yield case('cli/missing-basis', basis=None)
    yield case('cli/missing-con', args=['-n', 'x', '-p', '-f', '-b', '-c', '-t', 'deck.tpl'])


def gamess_uk_cases():
    tpl = (SCRIPTS / 'gamess-uk.tpl').read_bytes()
    guk_basis = (
        b'basis\n'
        b'  O library sto-3g\n'
        b'  H library sto-3g\n'
        b'end\n'
    )
    guk_explicit_basis = (
        b'basis\n'
        b'O s\n  130.7 0.154\n'
        b'O p\n  5.0 0.2\n'
        b'H s\n  3.425 0.154\n'
        b'end\n'
        b'ecp\n'
        b'O nelec 2\n  1 1.0 1.0\n'
        b'end\n'
    )
    base_params = [
        (b'annotation', b'GAMESS-UK water'),
        (b'ES.Theory.MemorySize', b'2'),
        (b'Category', b'SCF'),
        (b'Theory', b'RHF'),
        (b'RunType', b'Energy'),
        (b'Charge', b'0'),
        (b'ChemSys.Multiplicity', b'1'),
        (b'ES.Theory.UseSymmetry', b'1'),
    ]

    def case(name, extra_params=(), frag=WATER_FRAG, basis=guk_basis,
             con=None, template=tpl, args=None, debug=False):
        files = {'deck.tpl': template}
        if extra_params is not None:
            files['x.param'] = param_bytes(base_params + list(extra_params))
        if frag is not None:
            files['x.frag'] = frag
        if basis is not None:
            files['x.basis'] = basis
        if con is not None:
            files['x.con'] = con
        if args is None:
            args = ['-n', 'x', '-p', '-f', '-b', '-t', 'deck.tpl']
            if con is not None:
                args.insert(-2, '-c')
        return name, files, args, debug

    yield case('basic/rhf')
    yield case('basic/rhf-nosym', extra_params=[(b'ES.Theory.UseSymmetry', b'0')])
    yield case('basic/rhf-debug', extra_params=[(b'ES.Theory.SCF.UseDIIS', b'0')], debug=True)
    yield case('basic/mem-fractional', extra_params=[(b'ES.Theory.MemorySize', b'0.5')])
    yield case('basic/empty-frag', frag=b'# MVM\ntitle: empty\nnum_atoms: 0\natom_info: symbol cart\natom_list:\n')
    yield case('basic/non-symbol-frag', frag=b'# MVM\ntitle: num\nnum_atoms: 1\natom_info: number cart\natom_list:\n8 0 0 0\n')
    yield case('basic/suffix-and-point',
               frag=WATER_FRAG + b'suffix_list:\n_1\n_2\n_3\natom_behavior_list:\nnormal\npoint\nnormal\nattr_list:\n0.5\n-0.25\n0.0\n')
    yield case('basic/bqx-library',
               frag=WATER_FRAG + b'atom_behavior_list:\nnormal\nbqx\nnormal\n',
               basis=guk_basis)
    yield case('basic/bqx-explicit-ecp',
               frag=WATER_FRAG + b'atom_behavior_list:\nbqx\nbqx\nnormal\n',
               basis=guk_explicit_basis)

    # RunTypes & Geometry search options & Constraints
    for label, extra, con in [
        ('grad', [(b'RunType', b'Gradient')], None),
        ('geom-opt', [(b'RunType', b'Geometry'), (b'ES.Runtype.GeomOpt.SearchAlgorithm', b'Optimise'),
                      (b'ES.Runtype.GeomOpt.MaxSteps', b'50'), (b'ES.Runtype.GeomOpt.Convergence', b'Tight'),
                      (b'StepSizeMax', b'0.3')], CONSTRAINTS),
        ('geom-optxyz', [(b'RunType', b'Geometry'), (b'ES.Runtype.GeomOpt.SearchAlgorithm', b'Optxyz'),
                         (b'ES.Runtype.GeomOpt.Convergence', b'Loose')], None),
        ('geom-saddle', [(b'RunType', b'Geometry'), (b'ES.Runtype.GeomOpt.SearchAlgorithm', b'Saddle'),
                         (b'ES.Runtype.GeomOpt.Convergence', b'Default')], None),
        ('geom-explicit-tol', [(b'RunType', b'Geometry'), (b'ES.Runtype.GeomOpt.Convergence', b'Explicit'),
                               (b'ES.Runtype.GeomOpt.StepSizeTol', b'0.001')], None),
        ('geom-bad-conv', [(b'RunType', b'Geometry'), (b'ES.Runtype.GeomOpt.Convergence', b'Weird')], None),
        ('vib-rhf', [(b'RunType', b'Vibration'), (b'Theory', b'RHF')], None),
        ('vib-uhf', [(b'RunType', b'Vibration'), (b'Theory', b'UHF')], None),
        ('prop', [(b'RunType', b'Property')], None),
        ('esp', [(b'RunType', b'ESP')], None),
        ('unknown-rt', [(b'RunType', b'Bogus')], None),
    ]:
        yield case('runtype/' + label, extra_params=extra, con=con)

    # SCF / MP / CC / DFT scfType, Direct, LevelShift, DIIS, Threshold, Guess, FrozenOrbitals
    for label, extra in [
        ('rohf-direct', [(b'Theory', b'ROHF'), (b'ES.Theory.SCF.Direct', b'Direct')]),
        ('uhf-level', [(b'Theory', b'UHF'), (b'ES.Theory.SCF.LevelShiftSize1', b'0.5'),
                       (b'ES.Theory.SCF.LevelShiftIter', b'10')]),
        ('rhf-level2', [(b'ES.Theory.SCF.LevelShiftSize1', b'0.5'),
                        (b'ES.Theory.SCF.LevelShiftSize2', b'0.2'),
                        (b'ES.Theory.SCF.LevelShiftIter', b'10')]),
        ('scf-thresh-diis', [(b'ES.Theory.SCF.ConvGradient', b'1e-6'),
                             (b'ES.Theory.SCF.UseDIIS', b'0'),
                             (b'SCF.ConvIterations', b'80')]),
        ('scf-bad-thresh', [(b'ES.Theory.SCF.ConvGradient', b'0')]),
        ('scf-neg-thresh', [(b'ES.Theory.SCF.ConvGradient', b'-1')]),
        ('guess-atoms', [(b'ES.Theory.SCF.InitGuess', b'Atomic Guess')]),
        ('guess-hcore', [(b'ES.Theory.SCF.InitGuess', b'Core Hamiltonian')]),
        ('guess-vec-rhf', [(b'ES.Theory.SCF.InitGuess', b'Vectors'), (b'ES.Theory.SCF.InitVector1', b'1')]),
        ('guess-vec-uhf', [(b'Theory', b'UHF'), (b'ES.Theory.SCF.InitGuess', b'Vectors'),
                           (b'ES.Theory.SCF.InitVector1', b'1'), (b'ES.Theory.SCF.InitVector2', b'2')]),
        ('rmp2-frozen', [(b'Category', b'MP'), (b'Theory', b'RMP2'),
                         (b'NumOccupiedOrbs', b'5'), (b'NumVirtualOrbs', b'10'),
                         (b'ES.Theory.PostHF.UseFrozenCore', b'1'), (b'ES.Theory.PostHF.NumFrozenCore', b'1'),
                         (b'ES.Theory.PostHF.UseFrozenVirt', b'1'), (b'ES.Theory.PostHF.NumFrozenVirt', b'2')]),
        ('rmp2-frozen-ok', [(b'Category', b'MP'), (b'Theory', b'RMP2'), (b'SCF.ConvIterations', b'50'),
                            (b'NumOccupiedOrbs', b'5'), (b'NumVirtualOrbs', b'10'),
                            (b'ES.Theory.PostHF.UseFrozenCore', b'1'), (b'ES.Theory.PostHF.NumFrozenCore', b'1'),
                            (b'ES.Theory.PostHF.UseFrozenVirt', b'1'), (b'ES.Theory.PostHF.NumFrozenVirt', b'2')]),
        ('ump2-frozen-zero', [(b'Category', b'MP'), (b'Theory', b'UMP2'),
                              (b'ES.Theory.PostHF.UseFrozenCore', b'1'), (b'ES.Theory.PostHF.NumFrozenCore', b'1')]),
        ('ump2-frozen-zero-ok', [(b'Category', b'MP'), (b'Theory', b'UMP2'), (b'SCF.ConvIterations', b'50'),
                                 (b'ES.Theory.PostHF.UseFrozenCore', b'1'), (b'ES.Theory.PostHF.NumFrozenCore', b'1')]),
        ('frozen-numeric-theory', [(b'ES.Theory', b'5')]),
    ]:
        yield case('scf/' + label, extra_params=extra)

    # DFT combined functionals, separate exchange/correlation, GridDensity, GridWeights
    for label, xc in [
        ('svwn', b'SVWN (LDA)'), ('blyp', b'BLYP (GGA)'), ('edf1', b'EDF1 (GGA)'),
        ('ft97', b'Filatov-Thiel 1997 (GGA)'), ('hcth93', b'HCTH93 (GGA)'),
        ('hcth120', b'HCTH120 (GGA)'), ('hcth147', b'HCTH147 (GGA)'),
        ('hcth407', b'HCTH407 (GGA)'), ('pb86', b'PB86 (GGA)'),
        ('pbe', b'PBE (GGA)'), ('pw91', b'PW91 (GGA)'), ('b3lyp', b'B3LYP (hybrid)'),
        ('b97', b'Becke 1997 (hybrid)'), ('b97-1', b'Becke 1997-1 (hybrid)'),
        ('b97-2', b'Becke 1997-2 (hybrid)'), ('b1b95', b'B1B95 (meta-GGA)'),
        ('bb1k', b'BB1K (meta-GGA)'), ('bb95', b'BB95 (meta-GGA)'),
        ('none', b'None'), ('bad', b'UnknownXC'),
    ]:
        yield case('dft-xc/' + label,
                   extra_params=[(b'Category', b'DFT'), (b'Theory', b'RDFT'),
                                 (b'ES.Theory.DFT.XCFunctionals', xc)])

    for label, exch, corr in [
        ('none-none', b'None', b'None'),
        ('hf-pz81', b'Hartree-Fock', b'Perdew-Zunger 1981 (LDA)'),
        ('lda-pw92', b'Slater (LDA)', b'Perdew-Wang 1992 (LDA)'),
        ('b88-vwn5', b'Becke 1988 (GGA)', b'Vosko-Wilk-Nusair (LDA)'),
        ('edf1-vwn5rpa', b'EDF1 (GGA)', b'Vosko-Wilk-Nusair 5-RPA (LDA)'),
        ('ft97-edf1', b'Filatov-Thiel 1997 (GGA)', b'EDF1 (GGA)'),
        ('ft97a-ft97', b'Filatov-Thiel 1997 A (GGA)', b'Filatov-Thiel 1997 (GGA)'),
        ('pbe-lyp', b'Perdew-Burke-Ernzerhof (GGA)', b'Lee-Yang-Parr (GGA)'),
        ('pw91-pbe', b'Perdew-Wang 1991 (GGA)', b'Perdew-Burke-Ernzerhof (GGA)'),
        ('b3-p86', b'Becke 3 (hybrid)', b'Perdew 1986 (GGA)'),
        ('b97-p91', b'Becke 1997 (hybrid)', b'Perdew 1991 (GGA)'),
        ('lda-pw91', b'Slater (LDA)', b'Perdew-Wang 1991 (GGA)'),
        ('lda-b95', b'Slater (LDA)', b'Becke 1995 (meta-GGA)'),
        ('bad-bad', b'BadX', b'BadC'),
    ]:
        yield case('dft-split/' + label,
                   extra_params=[(b'Category', b'DFT'), (b'Theory', b'UDFT'),
                                 (b'ES.Theory.DFT.XCFunctionals', b'None'),
                                 (b'ES.Theory.DFT.XFunctionals', exch),
                                 (b'ES.Theory.DFT.CFunctionals', corr)])

    for label, grid, weight in [
        ('low-becke', b'Low', b'Becke'),
        ('med-ssf', b'Medium', b'Stratmann-Scuseria-Frisch (SSF)'),
        ('high-mhl', b'High', b'Murray-Handy-Laming (MHL)'),
        ('vhigh-mhl4', b'Very High', b'MHL4SSF'),
        ('bad-mhl8', b'BadGrid', b'MHL8SSF'),
        ('low-badw', b'Low', b'BadWeight'),
    ]:
        yield case('dft-grid/' + label,
                   extra_params=[(b'Category', b'DFT'), (b'Theory', b'RDFT'),
                                 (b'ES.Theory.DFT.GridAccuracy', grid),
                                 (b'ES.Theory.DFT.GridPartition', weight)])

    # removeUnusedSections when Category != DFT but dft directives exist
    yield case('sections/scf-with-dft-lines',
               extra_params=[(b'Category', b'SCF'), (b'Theory', b'RHF'),
                             (b'ES.Theory.DFT.XCFunctionals', b'B3LYP (hybrid)')])

    # Auxiliary resolvers via custom template
    aux_tpl = (
        b'##SCFTheory##\n'
        b'##UseFrozenCoreValue##\n'
        b'##Nopen##\n'
        b'##SCF##\n'
        b'##dumpData##\n'
    )
    yield case('aux/scf',
               extra_params=[(b'Category', b'SCF'), (b'Theory', b'RHF'), (b'SCF', b'RHF'),
                             (b'ES.Theory.UseFrozenCores', b'1'),
                             (b'ES.Theory.CorrelOrb.FrozenCoreValue', b'2'),
                             (b'ChemSys.Multiplicity', b'3')],
               template=aux_tpl)
    yield case('aux/dft',
               extra_params=[(b'Category', b'DFT'), (b'Theory', b'UDFT'), (b'SCF', b'UHF')],
               template=aux_tpl)
    yield case('aux/bad-cat-scf',
               extra_params=[(b'Category', b'MP'), (b'Theory', b'RMP2'), (b'SCF', b'RHF')],
               template=aux_tpl)

    # CLI & missing file errors
    yield case('cli/help', args=['-h'])
    yield case('cli/version', args=['-v'])
    yield case('cli/no-template', args=['-n', 'x', '-p', '-f'])
    yield case('cli/missing-param', extra_params=None)
    yield case('cli/missing-frag', frag=None)
    yield case('cli/missing-basis', basis=None)
    yield case('cli/no-b-flag', basis=None, args=['-n', 'x', '-p', '-f', '-t', 'deck.tpl'])


# Getopt::Std's --help/--version banner names the interpreter and module
# versions; those differ between machines, so compare them as placeholders.
BANNER_VERSIONS = ((re.compile(rb'\(version [0-9.]+ \[paranoid\]\)'), b'(version X [paranoid])'),
                   (re.compile(rb'running under Perl version [0-9.]+\.'), b'running under Perl version X.'))


def banner_normalised(data):
    for pattern, text in BANNER_VERSIONS:
        data = pattern.sub(text, data)
    return data


# The one wanted difference: the Perl held a value with 'B 1 2 1.5 F', which
# Gaussian reads as a value without a hold; the port writes two lines.
HELD = re.compile(rb'^([BADX]?(?: \d+)+) (\S+)\n\1 F$', re.M)


def run_one(script_path, files, args, debug, directory, perl=False):
    directory.mkdir(parents=True)
    for name, body in files.items():
        (directory / name).write_bytes(body)
    env = dict(os.environ, ECCE_HOME=str(REPO), PYTHONDONTWRITEBYTECODE='1')
    env.pop('ECCE_AI_DEBUG', None)
    if debug:
        env['ECCE_AI_DEBUG'] = '1'
    local_script = directory / script_path.name
    shutil.copyfile(str(script_path), str(local_script))
    env['PYTHONPATH'] = str(SCRIPTS)
    env['PERL5LIB'] = str(PERL_DIR)
    # No :crlf layer on Strawberry Perl, or its output differs by line ending.
    env['PERLIO'] = 'perlio'
    cmd = (['perl'] if perl else [sys.executable]) + [script_path.name] + list(args)
    proc = subprocess.run(cmd, cwd=str(directory), env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
    out = {
        p.name: p.read_bytes()
        for p in sorted(directory.iterdir())
        if p.is_file() and p.name != script_path.name
    }
    if not perl:
        out = {name: HELD.sub(rb'\1 \2 F', data) for name, data in out.items()}
    out['stdout'] = banner_normalised(proc.stdout)
    out['stderr'] = banner_normalised(proc.stderr)
    out['rc'] = str(proc.returncode).encode('ascii')
    return out


def digest(products):
    return {k: hashlib.sha256(v).hexdigest() for k, v in sorted(products.items())}


def _worker(job):
    code, idx, name, files, args, debug, base_dir, has_perl, self_test = job
    script_name = CODES[code][0]
    case_dir = Path(base_dir) / ('%04d' % idx)
    got = run_one(SCRIPTS / script_name, files, args, debug, case_dir / 'py', perl=False)
    if self_test and idx == 0:
        got['stdout'] += b'X'
    if has_perl:
        want = run_one(PERL_DIR / script_name, files, args, debug, case_dir / 'pl', perl=True)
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
        script_name = CODES[code][0]
        py_script = SCRIPTS / script_name
        perl_script = PERL_DIR / script_name
        assert py_script.read_bytes().startswith(b'#!/usr/bin/env python3'), py_script
        if has_perl:
            assert perl_script.read_bytes().startswith(b'#!/usr/bin/env perl'), perl_script

        code_cases = list(gamess_uk_cases() if code == 'gamess-uk' else gauss_cases(code))
        assert code_cases, code
        code_hashes = {}
        with tempfile.TemporaryDirectory(prefix='retired-ai-') as tmp:
            jobs = [(code, idx, name, files, cargs, debug, tmp, has_perl, args.self_test)
                    for idx, (name, files, cargs, debug) in enumerate(code_cases)]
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
