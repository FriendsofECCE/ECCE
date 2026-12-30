"""Observe dialog choices through generators' shebang commands, never source maps."""
import base64
import concurrent.futures
import functools
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

import codes

REPO = Path(codes.REPO)
PARSERS = Path(codes.PARSERS)
SENTINEL = '__ecce_probe__'
PORTS = {
    'cp2k': '02a2ea03b', 'ecceqm': 'a85ebf289',
    'gauss16': 'cbce48252', 'nwchem': '9788badbf',
    'orca': 'b2e3e7e3c', 'qe': '5b3e70b6f',
    'crest': '6d04daf5e', 'xtb': '6d04daf5e',
    'mopac': '6d04daf5e', 'mlp': '6d04daf5e',
    'pw.metadyn': 'd48686ad1',
    'gauss09': 'b0736b06f', 'gauss03': 'b0736b06f',
    'gauss98': 'b0736b06f', 'gamess-uk': '94965438e',
}


@functools.lru_cache(maxsize=None)
def fixture(code, special=''):
    short = code.generator.replace('ai.', '')
    source = {'gauss03': 'gauss16', 'gauss09': 'gauss16',
              'gauss98': 'gauss16', 'gamess-uk': 'nwchem'}.get(short, short)
    files = None
    for path in sorted((REPO / 'tests/parsers/fixtures').glob('ai-*.json')):
        corpus = json.loads(path.read_text())
        for case in corpus.get('cases', []) if isinstance(corpus, dict) else corpus:
            if special and case.get('name') != special:
                continue
            if case.get('code', path.stem[3:]) == source:
                files = {k: base64.b64decode(corpus['blobs'][v] if isinstance(corpus, dict) else v)
                         for k, v in case['files'].items()}
                break
        if files is not None:
            break
    if files is None:
        if short not in ('pw.metadyn', 'vina', 'lammps', 'eccemd', 'eccepw', 'eccese') or special:
            raise RuntimeError('%s: no deck fixture for %s' % (code.name, special or source))
        # Same minimal molecule contract as tests/inputgen/title_test.py.
        files = {'x.frag': b'title: water\nnum_atoms: 3\natom_info: symbol cart\natom_list:\nO 0 0 0\nH 0 .76 .59\nH 0 -.76 .59\n',
                 'x.param': b'title: probe\nCharge: 0\nChemSys.Multiplicity: 1\n'}
    if short == 'pw.metadyn':
        params = json.loads((REPO / 'tests/parsers/fixtures/mdmisc/sites.json').read_text())[short]
        files['x.param'] = ''.join('%s: %s\n' % item for item in params.items()).encode('ascii')
        files['x.frag'] = (b'num_atoms: 2\nlattice_vectors:\n10 0 0\n0 10 0\n0 0 10\n'
                           b'fragment_attributes:\nfirst_solvent_atom_index: 0\nsolvent_num_atoms: 2\n'
                           b'end_fragment_attributes\natom_list:\nH 0 0 0\nO 1 2 3\natom_type_list:\nH   \nOw  \n')
    if short == 'lammps':
        # Cell settings need a cell.
        files['x.frag'] = files['x.frag'].replace(b'num_atoms', b'lattice_vectors:\n9 0 0\n0 9 0\n0 0 9\nnum_atoms')
    if short == 'eccepw':
        files['x.frag'] = (b'title: silicon\nlattice_vectors:\n0 2.733 2.733\n2.733 0 2.733\n2.733 2.733 0\n'
                           b'num_atoms: 2\natom_info: symbol cart\natom_list:\nSi 0 0 0\nSi 1.3665 1.3665 1.3665\n')
    if short == 'vina':
        # The explicit split is the six-atom fixture in vina_boxmark_test.py.
        files['x.param'] += b'ES.Runtype.Docking.LigandAtoms: 4-6\n'
        files['x.frag'] = (b'title: probe\nnum_atoms: 6\natom_info: symbol cart\natom_list:\n'
                           b'C 0 0 0\nC 1.5 0 0\nO 2.2 1.1 0\nC 0 0 6\nC 1.5 0 6\nO 2.2 1.1 6\n')
    # Use the shipped template, including tags absent from the byte-test seed.
    template = re.search(r'<Template>\s*([^<\s]+)', Path(code.edml).read_text()).group(1)
    files = {k.replace('w.', 'x.'): v for k, v in files.items()
             if not k.endswith('.tpl')}
    files['deck.tpl'] = (PARSERS / template).read_bytes()
    return files


def parameters(data):
    return dict((k.strip(), v.strip()) for k, sep, v in
                (line.partition(':') for line in data.decode('latin1').splitlines()) if sep)


def product(frag):
    """An .xyz of a .frag's atoms, the first moved by 0.1 Angstrom."""
    atoms = re.findall(rb'^[ \t]*([A-Z][a-z]?)[ \t]+(-?[\d.]+)[ \t]+(-?[\d.]+)[ \t]+(-?[\d.]+)',
                       frag, re.M)
    assert atoms, 'no atoms in the .frag'
    atoms[0] = (atoms[0][0], b'%.4f' % (float(atoms[0][1]) + 0.1)) + atoms[0][2:]
    return b'%d\n\n' % len(atoms) + b''.join(b' '.join(a) + b'\n' for a in atoms)


def setup(code, offer, context):
    special = ('stored-sn2_qst3' if 'Transition State (QST)' in context else
               'neb-Yes-true' if 'Transition State (NEB' in context else
               'pseudo-type-paw' if offer.key == 'ES.Theory.PW.PseudoType' else '')
    #  CP2K and Quantum ESPRESSO have no stored path deck: its first deck, and the same atoms as product.
    path = special == 'neb-Yes-true' and code.generator in ('ai.cp2k', 'ai.qe')
    files = dict(fixture(code, '' if path else special))
    if path:
        frag = next(v for k, v in files.items() if k.endswith('.frag'))
        files['neb_product.xyz'] = product(frag)
    param_name = next(k for k in files if k.endswith('.param'))
    values = parameters(files.pop(param_name))
    category, theory, *run = context.split('/')
    values.update(offer.samples[context])
    values.update(Category=category, Theory=theory, RunType=run[0] if run else 'Energy')
    if code.name == 'ECCE-MD':
        # Flexible water is refused at the dialog's 2 fs.
        values['ES.Runtype.ECCEMD.TimeStep'] = '0.5'
    if code.name == 'LAMMPS':
        # The dialog's empty default is refused: every element needs parameters.
        values['ES.Theory.LAMMPS.LJParameters'] = 'O 0.1554 3.1655; H 0 0'
        values['ES.Theory.LAMMPS.Charges'] = 'O -0.82; H 0.41'
    return files, param_name, values


def activate(key, values, files):
    """Turn on the owning panel's switches before varying its child control."""
    changes = {}
    # Library defaults refer to the host; probes must use the staged fixtures.
    for directory in ('ES.Theory.PW.PseudoDir', 'ES.Theory.GPW.LibraryDir'):
        if directory in values:
            changes[directory] = '.'
    if key.endswith(('ExchangeFunctionals', 'CorrelationFunctionals',
                     '.XFunctionals', '.CFunctionals')):
        changes['ES.Theory.DFT.XCFunctionals'] = 'None'
    if key == 'ES.Theory.Solvent.Name':
        changes['ES.Theory.Solvent.Model'] = 'ALPB'
    if key in ('ES.Theory.SCF.Solvent', 'ES.Theory.SCF.SCRF',
               'ES.Theory.SCF.SolvationModel'):
        for toggle in ('UseCosmo', 'UseSCRF', 'UseSolvation'):
            name = 'ES.Theory.SCF.' + toggle
            if name in values:
                changes[name] = '1'
        if (key.endswith('.Solvent') and 'ES.Theory.SCF.SolvationModel' in values
                and 'ES.Theory.SCF.UseSolvation' not in values):
            changes['ES.Theory.SCF.SolvationModel'] = 'COSMO'
    if key in ('ES.Theory.TDDFT.Spin', 'ES.Theory.ECCEQM.ExcitedMethod'):
        changes['ES.Theory.TDDFT.Use'] = '1'
    if key == 'ES.Theory.NBOVersion':
        changes['ES.Theory.UseNBO'] = '1'
    if key == 'ES.Theory.SCF.RIJCOSXAuxBasis':
        changes['ES.Theory.SCF.RIMode'] = 'RIJCOSX'
    # The wavelength and gauge of the optical rotation count only while it is on.
    if key in ('ES.Runtype.Polar.OptRotWavelength', 'ES.Runtype.Polar.OptRotGauge'):
        changes['ES.Runtype.Polar.OptRot'] = '1'
    if key == 'ES.Runtype.NEB.PreoptEnds':
        changes['ES.Runtype.NEB.LevelsDiffer'] = 'false'
    if key.endswith('.EquilibrationEnsemble'):
        changes[key.rsplit('.', 1)[0] + '.StageEquilibrate'] = '1'
    # The details of a stretched cell count only while it is stretched.
    if key.rsplit('.', 1)[-1] in ('StretchAxis', 'StretchBy', 'StretchSides'):
        changes[key.rsplit('.', 1)[0] + '.Stretch'] = '1'
    # A restraint is released at the end of a stage; the dialog says so when none is on.
    if key.rsplit('.', 1)[-1] in ('RestrainAtoms', 'RestrainRelease'):
        prefix = key.rsplit('.', 1)[0] + '.'
        changes.update({prefix + 'Restrain': '1', prefix + 'StageEquilibrate': '1'})
        changes[prefix + 'RestrainNumbers'] = '1-2'
    # The heat flux at equilibrium is refused for charges; the dialog says so.
    if key == 'ES.Runtype.LAMMPS.Heat':
        changes['ES.Theory.LAMMPS.Charges'] = 'none'
    if key == 'ES.Theory.PW.Smearing':
        changes['ES.Theory.PW.Occupations'] = 'Smearing (metal)'
    if key in ('ES.Theory.SCF.LinearAlgorithm', 'ES.Theory.SCF.MixingAlgorithm',
               'ES.Theory.SCF.MixingField'):
        changes['ES.Theory.SCF.SCFTogValue'] = '1'
    if re.search(r'\.PW\.Magnetization(Atoms)?\d$', key):
        changes['ES.Theory.PW.SpinType'] = 'Unrestricted'
        changes['ES.Theory.PW.MagnetizationAtoms' + key[-1]] = '1'
        changes['ES.Theory.PW.Magnetization' + key[-1]] = '-0.7'
    if '.Hubbard' in key:
        prefix = key.rsplit('.', 1)[0] + '.'
        slot = key[-1] if key[-1].isdigit() else '1'
        fragment = next(v for k, v in files.items() if k.endswith('.frag'))
        element = re.search(rb'atom_list:\s*\n\s*([A-Za-z]+)', fragment).group(1).decode('ascii')
        changes[prefix + 'HubbardElement' + slot] = element
        changes[prefix + 'HubbardU' + slot] = '4.0'
        if '.PW.HubbardOrbital' in key:
            changes[prefix + 'HubbardSyntax'] = 'QE 7.1 or later (HUBBARD card)'
    values.update(changes)
    return changes


def run(script, files, param_name, values):
    with tempfile.TemporaryDirectory(prefix='dialogs-probe-', dir=REPO / '.test-cache') as work:
        root = Path(work)
        for name, data in files.items():
            (root / name).write_bytes(data)
        (root / param_name).write_bytes((''.join('%s: %s\n' % item for item in sorted(values.items()))).encode('latin1'))
        command = shlex.split(script.read_text().splitlines()[0][2:]) + [str(script)]
        command += ['-p', '-f', '-n', param_name[:-6]]
        for suffix, flag in (('.basis', '-b'), ('.esp', '-q'), ('.con', '-c')):
            if param_name[:-6] + suffix in files:
                command.append(flag)
        if script.name != 'pw.metadyn':
            command += ['-t', 'deck.tpl']
        env = dict(os.environ, ECCE_HOME=str(REPO), PYTHONDONTWRITEBYTECODE='1')
        env.update(HOME=work, ECCE_REALUSERHOME=work)
        env['PERL5LIB'] = str(script.parent) + os.pathsep + env.get('PERL5LIB', '')
        if script.name == 'ai.vina':
            # ctest passes the built tool; a tree built elsewhere has no build-cmake/.
            env.setdefault('ECCE_DOCKSPLIT', str(REPO / 'build-cmake/ecce-docksplit'))
        for key in ('ECCE_AI_DEBUG', 'ECCEQM_EXTRA'):
            env.pop(key, None)
        result = subprocess.run(command, cwd=work, env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.PIPE, timeout=15)
        deck = result.stdout if script.name == 'pw.metadyn' else (root / 'deck.tpl').read_bytes()
        return deck, result.stderr, result.returncode


def check(code, offers, script=None, only_key=None, only_value=None):
    script = Path(script or code.generatorPath).resolve()
    jobs = [(key, offer) for key, offer in sorted(offers.items())
            if only_key is None or key == only_key]
    if not jobs:
        raise RuntimeError('%s: no dialog choices were collected' % code.name)
    (REPO / '.test-cache').mkdir(exist_ok=True)

    def compare(job):
        key, offer = job
        rows, misses = [], {}
        for value in offer.choices:
            if only_value is not None and value != only_value:
                continue
            observations = []
            for context in dict.fromkeys(offer.contexts[value]):
                files, name, values = setup(code, offer, context)
                changes = activate(key, values, files)
                values[key] = value
                have = run(script, files, name, values)
                if context not in misses:
                    values[key] = SENTINEL
                    misses[context] = run(script, files, name, values)
                miss = misses[context]
                if have[2] != 0:
                    raise RuntimeError('%s %s %r [%s]: generator exited %s: %s' %
                                       (code.name, key, value, context, have[2], have[1].decode('latin1')))
                identical = have[:2] == miss[:2]
                observations.append({'context': context, 'settings': changes, 'unmapped': identical})
                if not identical:
                    break
            if not observations:
                raise RuntimeError('%s %s %r: no panel context' % (code.name, key, value))
            rows.append({'key': key, 'value': value,
                         'unmapped': all(o['unmapped'] for o in observations),
                         'contexts': observations})
        return rows

    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        rows = [row for group in pool.map(compare, jobs) for row in group]
    if not rows:
        raise RuntimeError('%s: no selected dialog choices' % code.name)
    return rows


def original_script(code, directory):
    short = code.generator.replace('ai.', '')
    port = PORTS.get(short)
    if port is None:
        script = Path(code.generatorPath)
        if not script.read_bytes().startswith(b'#!/usr/bin/env perl'):
            raise RuntimeError('%s: missing original-Perl port ref' % code.name)
        return script, 'unchanged Perl'
    target = directory / code.generator
    target.write_bytes(subprocess.check_output(
        ['git', 'show', port + '^:scripts/parsers/' + code.generator], cwd=str(REPO)))
    if not target.read_bytes().startswith(b'#!/usr/bin/env perl'):
        raise RuntimeError('%s is not original Perl' % target.name)
    if short == 'qe':
        (directory / 'QEFunctional.pm').write_bytes(subprocess.check_output(
            ['git', 'show', port + '^:scripts/parsers/QEFunctional.pm'], cwd=str(REPO)))
    return target, port + '^'


def main():
    import argparse
    import time
    import harness
    import inventory
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--code', action='append')
    parser.add_argument('--key')
    parser.add_argument('--value')
    parser.add_argument('--proof', action='store_true', help='also run pre-port Perl from git')
    parser.add_argument('--output', type=Path, required=True, help='JSON verdicts and contexts')
    args = parser.parse_args()
    selected = [c for c in codes.checkableCodes() if not args.code or c.name in args.code]
    if not selected:
        parser.error('no codes selected')
    started, output, errors = time.monotonic(), {}, 0
    (REPO / '.test-cache').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='dialogs-original-', dir=REPO / '.test-cache') as work:
        with harness.Display() as display:
            for code in selected:
                print(code.name, flush=True)
                try:
                    offers, failures, _names, blanks = inventory.collect(display, code)
                    if failures:
                        raise RuntimeError(repr(failures))
                    current = check(code, offers, only_key=args.key, only_value=args.value)
                    row = {'rows': current, 'dialog_blanks': blanks}
                    if args.proof:
                        old, ref = original_script(code, Path(work))
                        before = check(code, offers, old, args.key, args.value)
                        if [(r['key'], r['value']) for r in current] != [(r['key'], r['value']) for r in before]:
                            raise RuntimeError('original/current probe selections differ')
                        differences = [(a, b) for a, b in zip(current, before)
                                       if a['unmapped'] != b['unmapped']]
                        row.update(original=before, ref=ref, differences=differences)
                        errors += bool(differences)
                    output[code.name] = row
                    print('  %d values, %d UNMAPPED%s' %
                          (len(current), sum(r['unmapped'] for r in current),
                           ', %d disagreements' % len(row['differences']) if args.proof else ''), flush=True)
                except (RuntimeError, OSError, ValueError, subprocess.SubprocessError) as exc:
                    output[code.name] = {'error': str(exc)}
                    errors += 1
                    print('FAIL: %s' % exc, flush=True)
                args.output.write_text(json.dumps(output, indent=2, sort_keys=True) + '\n')
    print('%s: %d codes in %.2fs' % ('FAIL' if errors else 'PASS', len(selected), time.monotonic() - started))
    return 1 if errors else 0


if __name__ == '__main__':
    raise SystemExit(main())
