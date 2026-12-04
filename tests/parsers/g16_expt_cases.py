"""Inputs for the Gaussian 16 importer byte contract."""
import gzip
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent


REAL_OUTPUTS = (
    'data/client/examples/workflows/sn2-cl-ch3br/g16-irc/sn2_irc.out',
    'data/client/examples/workflows/sn2-cl-ch3br/g16-irc/stored/sn2_irc/Outputs/sn2_irc.out',
    'data/client/examples/workflows/sn2-cl-ch3br/g16-product/sn2_product.out',
    'data/client/examples/workflows/sn2-cl-ch3br/g16-product/stored/sn2_product/Outputs/sn2_product.out',
    'data/client/examples/workflows/sn2-cl-ch3br/g16-qst3/sn2_qst3.out',
    'data/client/examples/workflows/sn2-cl-ch3br/g16-qst3/stored/sn2_qst3/Outputs/sn2_qst3.out',
    'data/client/examples/workflows/sn2-cl-ch3br/g16-reactant/sn2_reactant.out',
    'data/client/examples/workflows/sn2-cl-ch3br/g16-reactant/stored/sn2_reactant/Outputs/sn2_reactant.out',
    'data/client/examples/workflows/sn2-cl-ch3br/g16-scan/sn2_scan.out',
    'data/client/examples/workflows/sn2-cl-ch3br/g16-scan/stored/sn2_scan/Outputs/sn2_scan.out',
    'tests/jobstore/fixtures/N2-1/g16.g16out',
    'tests/parsers/fixtures/gaussian-16/co_freq.log',
    'tests/parsers/fixtures/gaussian-16/co_pop_all.log',
    'tests/parsers/fixtures/gaussian-16/co_pop_all_nbsp_decoy.log',
    'tests/parsers/fixtures/gaussian-16/h2co_nosymm_opt.log',
    'tests/parsers/fixtures/gaussian-16/h2co_tddft.log',
    'tests/parsers/fixtures/gaussian-16/h2co_tddft_nbsp_decoy.log',
    'tests/parsers/fixtures/gaussian-16/h2co_tddft_stray_byte.log',
    'tests/parsers/fixtures/gaussian-16/h2co_tddft_stray_in_state.log',
    'tests/parsers/fixtures/gaussian-16/h2o2_dihedral_scan.log',
    'tests/parsers/fixtures/gaussian-16/h2o_anharm.log',
    'tests/parsers/fixtures/gaussian-16/h2o_ccsdt.log',
    'tests/parsers/fixtures/gaussian-16/h2o_cm5_full_mk.log',
    'tests/parsers/fixtures/gaussian-16/h2o_freq_thermo.log',
    'tests/parsers/fixtures/gaussian-16/h2o_hirshfeld_cm5.log',
    'tests/parsers/fixtures/gaussian-16/h2o_nmr.log',
    'tests/parsers/fixtures/gaussian-16/h2o_optfreq.log',
    'tests/parsers/fixtures/gaussian-16/h2o_optfreq_a_bytes.log',
    'tests/parsers/fixtures/gaussian-16/h2o_optfreq_stray_byte.log',
    'tests/parsers/fixtures/gaussian-16/h2o_pop_charges.log',
    'tests/parsers/fixtures/gaussian-16/h2o_scan_mos.log',
    'tests/parsers/fixtures/gaussian-16/h2o_smd.log',
    'tests/parsers/fixtures/gaussian-16/hcl_ccpvtz_gfinput.log',
    'tests/parsers/fixtures/gaussian-16/hcn_irc.log',
    'tests/parsers/fixtures/gaussian-16/nh3_dummy_zmat_opt.log',
    'tests/parsers/fixtures/gaussian-16/octane_pcm.log',
    'tests/parsers/fixtures/gaussian-16/oh_uhf.log',
    'tests/parsers/fixtures/gaussian-16/qperr_syntax.log',
    'tests/progress/fixtures/gaussian-16/nh3_optfreq.log',
    'tests/progress/fixtures/gaussian-16/nh3_optmax.log',
)


def cases():
    for name in REAL_OUTPUTS:
        path = REPO / name
        data = gzip.decompress(path.read_bytes()) if path.suffix == '.gz' else path.read_bytes()
        yield name, data, []
    # The same 23 fractions used by partial_replay.py (#107 part B).
    from expt_cases import CASES
    for case in CASES:
        if case['script'] != 'Gaussian-16.expt' or case.get('expect_returncode'):
            continue
        data = (HERE / 'fixtures' / case['output']).read_bytes()
        for i in range(1, 24):
            yield 'partial/%s/%02d' % (case['name'], i), data[:int(len(data) * (i / 24.0))], []
    header = (b' ******\n Gaussian 16: TEST-G16\n date\n ******\n'
              b' %Mem=100MB\n %NProc=2\n %chk=job\n Will use up to 2 processors\n unknown\n --\n')
    route = b' #p rhf/sto-3g\n --\n Leave Link 1 at Mon Jan 2 03:04:05 2020,\n --\n'
    title = b' title|raw\n Charge = 0 Multiplicity = 1\n'
    geom = (b' Standard orientation:\n --\n Center Atomic Coordinates (Angstroms)\n Number Number Type X Y Z\n --\n'
            b' 1 1 0 0.000 1.000 -2.000\n 2 8 0 0.000 0.000 0.000\n --\n')
    tail = b' Full point group C2v\n Standard basis: STO-3G (5D, 7F)\n Leave Link 2 at Tue Feb 3 04:05:06 2021,\n'
    clean = header + route + title + geom + tail
    yield 'crafted/clean', clean, []
    for name, data in [('empty', b''), ('stray', b'\xff'), ('truncated', clean[:len(clean)//2]),
                       ('bad-header', b'******\ninvalid\n'), ('bad-header-no-lf', b'******\ninvalid'),
                       ('header-eof', b'******\n'), ('qperr', b'QPErr --- route syntax\n'),
                       ('error', b'Error termination in link 1\n')]:
        yield 'crafted/' + name, data, []
    methods = [b'hf', b'mp2', b'mp3', b'mp4(sdq)', b'mp4(dq)', b'mp4', b'mp5', b'mp6',
               b'ccd', b'ccsd', b'ccsd(t)', b'ccsd(t1d)', b'ccsd(t1d,t)', b'ccx',
               b'qcisd', b'qcisd(t)', b'qcisd(t1d,tq)', b'qcisd(t1d,t)', b'cis', b'cisd', b'cix',
               b'b3lyp', b'm06', b'x3lyp', b'bp86', b'bhandh', b'vscx', b'hcth407', b'hcth147',
               b'hcth93', b'b3p86', b'b3pw91', b'b1b95', b'b1lyp', b'mpw1pw91', b'b98', b'b971',
               b'b972', b'pbe1pbe', b'bhandhlyp', b'svwn', b'xavwn5', b'blyp', b'pw91pl',
               b'mpwp86', b'g96pw91', b'pbeb95', b'opbe', b'unknown']
    for i, method in enumerate(methods):
        for suffix in (b'', b'(fc)', b'(rw)'):
            yield 'method/%02d-%s' % (i, suffix.decode() or 'full'), clean.replace(b'rhf/', method + suffix + b'/'), []
    yield 'method/exchange-s-correlation-p86', clean.replace(b'rhf/', b'sp86/'), []
    for method in (b'cndo', b'mindo3', b'indo', b'mndo', b'am1', b'pm3', b'unknown'):
        yield 'semi/' + method.decode(), clean.replace(b'rhf/sto-3g', method), []
    for method in (b'rhf', b'rohf', b'uhf', b'hf', b'cis'):
        for multi in (b'1', b'2'):
            yield 'spin/%s-%s' % (method.decode(), multi.decode()), clean.replace(b'rhf', method).replace(b'Multiplicity = 1', b'Multiplicity = ' + multi), []
    for i, kw in enumerate((b'qst2', b'qst3 freq', b'irc opt', b'opt freq', b'freq opt', b'opt', b'freq', b'polar', b'nmr', b'force', b'')):
        yield 'runtype/%02d' % i, clean.replace(b'rhf/sto-3g', b'rhf/sto-3g ' + kw), []
    for i, basis in enumerate((b'6-31g(d)', b'6-31g(d,p)', b'6-31++g*', b'd95v', b'd95', b'shc', b'cep', b'6-21g', b'missing', b'sto-3g 5d', b'sto-3g 7f', b'')):
        yield 'basis/%02d' % i, clean.replace(b'sto-3g', basis), []
    for name, data in [('terse', clean.replace(b'#p', b'#t')), ('normal', clean.replace(b'#p', b'#n')),
                       ('comment', clean.replace(b'rhf/sto-3g', b'RHF/STO-3G ! comment')),
                       ('multiline-route', clean.replace(b'rhf/sto-3g', b'rhf/sto-3g opt\n freq')),
                       ('chkbas', clean.replace(b'rhf/sto-3g', b'rhf chkbas')),
                       ('symbolic-title', clean.replace(b' title|raw\n', b' Symbolic Z-matrix:\n')),
                       ('scan-charge', clean.replace(b' Charge = 0', b' blank\n Charge = 0')),
                       ('default-charge', clean.replace(b'Charge = 0', b'No charge')),
                       ('no-geometry', header + route + title),
                       ('last-geometry', clean + geom.replace(b'1.000', b'3.000')),
                       ('partial-last', clean + geom[:-8]),
                       ('input', clean.replace(b'Standard orientation', b'Input orientation')),
                       ('zmat', clean.replace(b'Standard orientation', b'Z-Matrix orientation')),
                       ('partial-first', header + route + title + geom[:-8]),
                       ('c1', clean.replace(b'C2v', b'C1')),
                       ('dummy', clean.replace(b' 2 8 0', b' 2 0 0')),
                       ('cartesian', clean.replace(b'(5D, 7F)', b'(6D, 10F)'))]:
        yield 'crafted/' + name, data, []
    genhead = b' General basis read from cards: (5D, 7F)\n'
    groups = b' Centers: 1 2\n sto-3g\n ****\n'
    numeric = b' Centers: 1 2\n S 1 1.00\n Exponent= 1.0 Coefficients= .5\n ****\n'
    def gen(data):
        return header + route.replace(b'sto-3g', b'gen') + title + geom + genhead + data + b' 2 basis functions \n' + tail
    for name, block in [('named', groups), ('numeric', numeric), ('wrapped', groups.replace(b'1 2', b'1\n Centers: 2')),
                        ('mixed', groups + numeric), ('other', groups + b' Centers: 1\n ?? ??\n ****\n'),
                        ('unknown', groups.replace(b'sto-3g', b'absent')), ('missing-center', groups.replace(b'1 2', b'99')),
                        ('conflict', groups + b' Centers: 1\n cc-pvdz\n ****\n'),
                        ('missing-element', groups.replace(b'1 2', b'1')), ('no-centers', b'nothing\n'),
                        ('unclosed', groups.replace(b' ****\n', b'')), ('duplicate-name', groups.replace(b' ****', b' cc-pvdz\n ****')),
                        ('empty-group', b' Centers: 1\n ****\n'), ('shell', b' Centers: 1\n S 1 1.00\n ****\n')]:
        yield 'gen/' + name, gen(block), []
    for coord in (b'6D', b'10F', b'15G', b'21H', b'28I', b'5D', b'7F', b'9G', b'11H', b'13I', b'unknown'):
        yield 'gen/coords-' + coord.decode(), gen(groups).replace(b'(5D, 7F)', b'(' + coord + b')'), []
    # Site mutations distinguish raw byte passthrough from ASCII numeric syntax.
    for site, old in [('title', b'title|raw'), ('memory', b'100'), ('nproc', b'2\n %chk'),
                      ('charge', b'Charge = 0'), ('multiplicity', b'Multiplicity = 1'),
                      ('center', b'1 1 0'), ('atomic-number', b'2 8 0'), ('x', b'0.000'),
                      ('point-group', b'C2v'), ('version', b'16:'), ('architecture', b'TEST')]:
        for i, token in enumerate((b'', b'\xff', b'\xc2\xa0' + b'3', b'3x')):
            if site == 'charge': new = b'Charge = ' + token
            elif site == 'multiplicity': new = b'Multiplicity = ' + token
            elif site == 'center': new = token + b' 1 0'
            elif site == 'atomic-number': new = b'2 ' + token + b' 0'
            elif site == 'nproc': new = token + b'\n %chk'
            elif site == 'version': new = token + b':'
            else: new = token
            yield 'bytes/%s-%d' % (site, i), clean.replace(old, new), []
    for name in ('a_b_cc-pvdz.log', 'sto-3g_b_cc-pvdz.log', 'a_sto-3g_cc-pvdz.log', 'a_b_unknown.log'):
        yield 'filename/' + name, gen(groups), ['--input-name=' + name]
    for name in (b'a_b_cc-pvdz', b'sto-3g_b_x', b'a_sto-3g_x', b'a_b_x'):
        yield 'title-fallback/' + name.decode(), gen(b'').replace(b'title|raw', name), []
    yield 'gen/numeric-and-other', gen(numeric + b' Centers: 1\n ?? ??\n ****\n'), []
    yield 'crafted/group-only-input', clean.replace(b'Standard orientation', b'Input orientation').replace(b'C2v', b'C1'), []
    yield 'crafted/no-time', clean.replace(b' Leave Link', b' No link'), []
    for name, data, cli in [('replace-named', clean, ['--seed-basis']),
                            ('replace-gen-named', gen(groups), ['--seed-basis']),
                            ('replace-numeric', gen(numeric), ['--seed-basis']),
                            ('unknown-deletes-basis', clean.replace(b'sto-3g', b'unknown'), ['--seed-basis']),
                            ('missing-translator', gen(numeric), ['--without-translator']),
                            ('no-args', clean, ['--no-input-arg']),
                            ('extra-args', clean, ['extra']),
                            ('missing-input', clean, ['--missing-input'])]:
        yield 'environment/' + name, data, cli
    for cli in (['-h'], ['-v'], ['-z'], ['-hv'], ['--'], ['--help'], ['--version']):
        yield 'cli/' + cli[0], clean, cli
