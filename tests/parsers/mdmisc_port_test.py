#!/usr/bin/env python3
"""Byte contracts for the MD generators and remaining launch helpers.

--capture-perl TREE regenerates the golden only with the original Perl.
--original TREE additionally compares the live Perl; --artifacts keeps each
stream and side file for independent cmp and sha256sum checks.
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
SCRIPTS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')
HERE = Path(__file__).resolve().parent
FIX = HERE / 'fixtures/mdmisc'
GOLDEN = HERE / 'expected/mdmisc-port.json'
SITES = HERE / 'fixtures/mdmisc/sites.json'
MUTATIONS = [('nbsp', b'\xc2\xa0'), ('digit', b'\xd9\xa3'), ('word', b'\xc3\x85'),
             ('overflow', b'*****'), ('prefix', b'3x'), ('empty', b''), ('stray', b'\xff')]


def xml(fields, section=b''):
    body = b''.join(b'<' + k + b'>' + v + b'</' + k + b'>\n' for k, v in fields.items())
    return b'<' + section + b'>\n' + body + b'</' + section + b'>\n' if section else body


def cases(work):
    sites = json.loads(SITES.read_text())
    for script in ('md.nwprep', 'md.nwtask', 'md.gmxtask'):
        groups = sites[script]
        baseline = {section: {k.encode('ascii'): v.encode('ascii') for k, v in values.items()}
                    for section, values in groups.items()}

        def model(mapping):
            data = b''.join(xml(fields, section.encode('ascii')) for section, fields in mapping.items())
            if script == 'md.nwprep':
                data += xml({b'Ion': b'  counter Na'}, b'CounterIons')
            return data

        yield script + '/full', script, model(baseline), [], {}
        yield script + '/empty', script, b'', [], {}
        for section, fields in baseline.items():
            for key in fields:
                for label, token in MUTATIONS + [('zero', b'0'), ('two', b'2'), ('three', b'3')]:
                    modified = {s: dict(f) for s, f in baseline.items()}
                    modified[section][key] = token
                    if script == 'md.nwtask' and section == 'Interaction':
                        if key in (b'GridDimensions', b'EwaldConvergence', b'BSplineOrder', b'AdvancedFFT', b'FFTOption', b'FFTNodes', b'ChargeGridOption'):
                            modified[section][b'InteractionOption'] = b'0'
                        elif key in (b'FirstOrderOption', b'MaxPolarizationIterations', b'PolarizationTolerance'):
                            modified[section][b'InteractionOption'] = b'2'
                    if script == 'md.gmxtask' and section == 'Optimize':
                        modified[''][b'TaskType'] = b'ecceMdOptimize'
                    yield script + '/' + section + '/' + key.decode('ascii') + '/' + label, script, model(modified), [], {}
                # A non-ASCII leading byte is not XML whitespace in Perl.
                clean = model(baseline)
                decoy = b'\xc2\xa0<' + key + b'>999</' + key + b'>\n'
                yield script + '/' + section + '/' + key.decode('ascii') + '/decoy', script, clean + decoy, [], {}
        if script == 'md.nwprep':
            for container, tag, content in ((b'CoordCommands', b'Command', b'  center'), (b'PmfSelections', b'PmfSelection', b'group 1'), (b'PmfDirectives', b'PmfDirective', b'distance 1 2'), (b'AtomLinks', b'Link', b'  link 1 2'), (b'CounterIons', b'Ion', b'  counter Na'), (b'ForceFieldFiles', b'File', b'/force/a.prm'), (b'ForceFieldDirectories', b'Directory', b'/force/')):
                for label, token in [('clean', content)] + MUTATIONS:
                    data = model(baseline) + xml({tag: token}, container)
                    yield script + '/list/' + container.decode('ascii') + '/' + label, script, data, [], {}
        else:
            for task in ('ecceMdEnergy', 'ecceMdOptimize', 'ecceMdEquilibrate', 'ecceMdDynamics'):
                modified = {s: dict(f) for s, f in baseline.items()}
                modified[''][b'TaskType'] = task.encode('ascii')
                yield script + '/' + task, script, model(modified), [], {}
    for section in ('Optimize', 'Dynamics', 'Thermodynamics', ''):
        fields = {b'SystemName': b'water', b'CalcId': b'task'}
        data = xml(fields)
        if section:
            data += xml({b'UseTherm': b'1'}, section.encode('ascii'))
        data += b'<Constraints>\n<FixAtomCmds>\n<Command>fix atom 1</Command>\n<Command>fix atom 2</Command>\n</FixAtomCmds>\n</Constraints>\n'
        yield 'md.nwtask/sections/' + section, 'md.nwtask', data, [], {}
    # Real prepare output is fed through the same descriptor entry.
    result = replay(read_desc(str(SCRIPTS / 'gromacs.desc')), str(HERE / 'fixtures/gromacs/prepare.gmxlog'))
    real = [b for b in result.blocks if b.delivered and b.entry.script == 'gromacs.prepare']
    assert real
    for i, block in enumerate(real):
        yield 'prepare/real/' + str(i), 'gromacs.prepare', block.text.encode('utf-8'), [], {}
    defaults = dict(SOURCE=b'protein', FF=b'amber99sb-ildn', WATER=b'tip3p', HIS=b'auto', IGNH=b'1', MERGE=b'1', BOX=b'dodecahedron', DIST=b'1', CENTER=b'', SIZE=b'', CONC=b'0.15', RMIN=b'0.6', NEUT=b'1', PNAME=b'NA', NNAME=b'CL')
    xmlkeys = dict(zip(defaults, ('Source ForceField WaterModel Histidine IgnoreHydrogens MergeChains BoxType BoxDistance BoxCenter BoxSize IonConcentration IonMinDistance Neutralise PositiveIon NegativeIon').split()))
    yield 'gmxprep/default', 'md.gmxprep', b'', [], {}
    for key in defaults:
        for label, token in MUTATIONS:
            yield 'gmxprep/kv/' + key + '/' + label, 'md.gmxprep', key.encode('ascii') + b'=' + token + b'\n', [], {}
            yield 'gmxprep/xml/' + key + '/' + label, 'md.gmxprep', xml({xmlkeys[key].encode('ascii'): token}, b'GromacsPrepareModel'), [], {}
    for value in (b'SOURCE=minff\n', b'SOURCE=minff\nPNAME=Ca\nWATER=spc\n', b'SOURCE=minff\nWATER=bad\n', b'SOURCE=minff\nPNAME=bad\n', b'SOURCE=minff\nNNAME=bad\n', b'DIST=0\n', b'BOGUS=value\n', b'no equals\n', b'<Other>\n', b'CENTER=1 2 -3\nSIZE=2 3 4\n'):
        yield 'gmxprep/branch/' + value.hex(), 'md.gmxprep', value, [], {}
    for filename in ('prepare-clean.out', 'prepare-decoy.out'):
        # Bridge through Latin-1 so the replayer can return the exact input bytes.
        bridge = work / 'bridge'
        bridge.write_text((FIX / filename).read_bytes().decode('latin1'), encoding='utf-8')
        blocks = [b for b in replay(read_desc(str(SCRIPTS / 'gromacs.desc')), str(bridge)).blocks
                  if b.delivered and b.entry.script == 'gromacs.prepare']
        assert len(blocks) == 1, (filename, len(blocks))
        yield filename, 'gromacs.prepare', blocks[0].text.encode('latin1'), ['NATOMS', 'Prepare', '', ''], {}
    for key in 'atoms residues waters pos neg charge0 charge1 a b c alpha beta gamma'.split():
        for label, token in MUTATIONS:
            data = b'ECCE-PREPARE system ' + key.encode('ascii') + b'=' + token + b'\n'
            yield 'prepare/' + key + '/' + label, 'gromacs.prepare', data, [], {}
    for label, token in MUTATIONS:
        for side in ('prefix', 'suffix'):
            key = token + b'atoms' if side == 'prefix' else b'atoms' + token
            yield 'prepare/key/' + side + '/' + label, 'gromacs.prepare', b'ECCE-PREPARE system ' + key + b'=3\n', [], {}
        yield 'gmxprep/key/' + label, 'md.gmxprep', token + b'=value\n', [], {}
        yield 'gmxprep/tag/' + label, 'md.gmxprep', b'<GromacsPrepareModel>\n<ForceField' + token + b'>special</ForceField' + token + b'>\n</GromacsPrepareModel>\n', [], {}
    for label, token in [('clean', b'')] + MUTATIONS:
        data = token + b'# comment\n' + b'1 2\n3 4\n'
        yield 'pmf/comment/' + label, 'meta.pmf', data, [], {}
    yield 'pmf/initial-blank', 'meta.pmf', b'\n \t\n# comment\n1 2\n3 4\n', [], {}
    yield 'md.nwprep/directory-merge', 'md.nwprep', b'<ForceFieldFiles>\n<File>/force/a.prm</File>\n<File>/force/b.prm</File>\n</ForceFieldFiles>\n<ForceFieldDirectories>\n<Directory>/force/</Directory>\n<Directory>/other/</Directory>\n</ForceFieldDirectories>\n', [], {}
    for dimensions in (1, 2):
        clean = b'1 2\n3 4\n' if dimensions == 1 else b'1 2 3\n2 2 4\n\n1 3 5\n2 3 6\n\n'
        yield 'pmf/' + str(dimensions), 'meta.pmf', clean, [], {}
        for column in range(dimensions + 1):
            for label, token in MUTATIONS:
                row = [b'1', b'2', b'3'][:dimensions + 1]
                row[column] = token
                yield 'pmf/{}/{}/{}'.format(dimensions, column, label), 'meta.pmf', b' '.join(row) + b'\n' + clean, [], {}
    # POLYRATE tables are retired; crafted from the original regexes and prints.
    for section in ('Forward rates', 'Reverse rates', 'Equilibrium constants'):
        for width in ((2, 5) if section != 'Equilibrium constants' else (2,)):
            for col in range(width):
                for label, token in [('clean', b'300')] + MUTATIONS:
                    row = [b'300', b'2', b'x', b'y', b'1'][:width]
                    row[col] = token
                    data = section.encode('ascii') + b'\nh1\nh2\nh3\n' + b' '.join(row) + b'\n\n***\n'
                    yield 'poly/{}/{}/{}/{}'.format(section, width, col, label), 'poly.rates', data, [], {}
    rates = b'Forward rates\nh1\nh2\nh3\n300 2 x y 1\n400 4 x y 2\n\nReverse rates\nh1\nh2\nh3\n300 2 x y 1\n\nEquilibrium constants\nh1\nh2\nh3\n300 2\n\n***\n'
    for basis, cat, func in (('6-31++G**', 'DFT', 'Mod. Perdew-Wang 1K (hybrid)'), ('6-31++G**', 'DFT', 'B3LYP (hybrid)'), ('6-31++G**', 'DFT', 'BB1K (hybrid)'), ('6-31++G**', 'MP', ''), ('aug-cc-pVTZ', 'CC', ''), ('', '', '')):
        yield 'poly/factors/' + func + cat, 'poly.rates', rates, ['key', basis, cat, '', func], {}
        yield 'poly/factors-tst/' + func + cat, 'poly.rates', rates.replace(b' x y 1', b'').replace(b' x y 2', b''), ['key', basis, cat, '', func], {}
    many = b'Forward rates\nh1\nh2\nh3\n' + b'300 2 x y 1\n' * 9 + b'\nReverse rates\nh1\nh2\nh3\n' + b'300 2\n' * 9 + b'\nEquilibrium constants\nh1\nh2\nh3\n' + b'300 2\n' * 9 + b'\n***\n'
    yield 'poly/wrapped-mixed', 'poly.rates', many, [], {}
    for script in ('nwchem.launchpp', 'qe.launchpp'):
        params = b'inputFile: input\nscratchDir: /scratch/run\nrunDir: /run dir\npseudoDir: /pseudo///\n'
        inputs = [b'start water\necce_print /old/water.ecce\nscratch_dir old\n', b'ecce_print water.ecce\n', b'&CONTROL\n prefix = "water"\n outdir = "old"\n pseudo_dir = "old/"\n/\n']
        if script == 'nwchem.launchpp':
            inputs += [(HERE / 'fixtures/nwchem' / name).read_bytes() for name in ('h2o_opt.nw', 'h2o_freq.nw')]
        if script == 'qe.launchpp':
            inputs += [(HERE / 'fixtures/qe' / name).read_bytes() for name in ('si_scf.pwin', 'si_md.pwin', 'h2o_relax.pwin')]
        for i, data in enumerate(inputs):
            yield script + '/input/' + str(i), script, b'', ['-p', 'params'], {'params': params, 'input': data}
            for label, token in MUTATIONS:
                for site, original in (('prefix', b'water'), ('outdir', b'old'), ('leader', b'')):
                    mutated = token + data if site == 'leader' else data.replace(original, token)
                    yield '{}/input/{}/{}/{}'.format(script, i, site, label), script, b'', ['-p', 'params'], {'params': params, 'input': mutated}
        for key in (b'inputFile', b'scratchDir', b'runDir', b'pseudoDir'):
            if key == b'inputFile':
                continue
            for label, token in MUTATIONS:
                p = params + key + b': ' + token + b'\n'
                yield script + '/params/' + key.decode('ascii') + '/' + label, script, b'', ['-p', 'params'], {'params': p, 'input': inputs[2]}
        for label, token in MUTATIONS:
            commented = b'inputFile: input\n scratchDir : C:\\run dir\\' + token + b' ! comment\nrunDir: C:\\run dir\n'
            yield script + '/comments/' + label, script, b'', ['-p', 'params'], {'params': commented, 'input': inputs[2]}
        yield script + '/version', script, b'', ['-v'], {}
        for option in ('--help', '--version'):
            yield script + '/long-option/' + option, script, b'', [option], {}
        yield script + '/missing-params', script, b'', ['-p', 'absent'], {}
        yield script + '/missing-input', script, b'', ['-p', 'params'], {'params': b'inputFile: absent\nscratchDir: /scratch\n'}
    pwparams = {k.encode('ascii'): v.encode('ascii') for k, v in sites['pw.metadyn'].items()}
    frag = b'num_atoms: 2\nlattice_vectors:\n10 0 0\n0 10 0\n0 0 10\nfragment_attributes:\nfirst_solvent_atom_index: 0\nsolvent_num_atoms: 2\nend_fragment_attributes\natom_list:\nH 0 0 0\nO 1 2 3\natom_type_list:\nH   \nOw  \n'
    met = b'<MetaPotentialModel>\n<MetaPotential type="Bond">\n<Group>1 2</Group>\n<Values>0.1 0.2</Values>\n</MetaPotential>\n<MetaPotential type="Angle">\n<Group>1 2 3</Group>\n<Values>0.3 0.4</Values>\n</MetaPotential>\n</MetaPotentialModel>\n'
    qmmm = b'<QMMMModel>\n' + b''.join(b'<QMMMParams>\n<Type>' + t + b'</Type>\n<Atoms>H</Atoms>\n<Values>1 2</Values>\n</QMMMParams>\n' for t in (b'su_vdw', b'sv_vdw', b'pseud_pot', b'bond_set', b'angle_set')) + b'</QMMMModel>\n'

    def pwfiles(params):
        return {'model.param': b''.join(k + b':' + v + b'\n' for k, v in params.items()), 'model.frag': frag, 'model.meta': met, 'model.qmmm': qmmm}

    for flag in ('', '-c'):
        yield 'pw/full/' + flag, 'pw.metadyn', b'', ['-n', 'model', '-fpmq'] + ([flag] if flag else []), pwfiles(pwparams)
    files = pwfiles(pwparams)
    files['model.qmmm'] = qmmm.replace(b'</QMMMModel>', b'<QMMMParams>\n<Type>shake</Type>\n<Atoms>1 2 3</Atoms>\n<Values>1.0 1.63 1.0</Values>\n</QMMMParams>\n</QMMMModel>')
    yield 'pw/shake', 'pw.metadyn', b'', ['-n', 'model', '-fpmq'], files
    yield 'pw/empty', 'pw.metadyn', b'', [], {}
    for option in ('--help', '--version', '-x', '-nmodel', '-n'):
        yield 'pw/option/' + option, 'pw.metadyn', b'', [option], {}
    for key in pwparams:
        for label, token in MUTATIONS + [('zero', b'0')]:
            p = dict(pwparams); p[key] = token
            yield 'pw/param/' + key.decode('ascii') + '/' + label, 'pw.metadyn', b'', ['-n', 'model', '-fpmq'], pwfiles(p)
    for file, sites_ in (('model.frag', (b'num_atoms: 2', b'10 0 0', b'0 10 0', b'0 0 10', b'first_solvent_atom_index: 0', b'solvent_num_atoms: 2', b'H 0 0 0', b'H   ', b'Ow  ')), ('model.meta', (b'1 2</Group>', b'0.1 0.2', b'1 2 3', b'0.3 0.4')), ('model.qmmm', (b'<Type>su_vdw', b'<Atoms>H', b'1 2'))):
        for i, site in enumerate(sites_):
            for label, token in MUTATIONS:
                files = pwfiles(pwparams)
                files[file] = files[file].replace(site, token, 1)
                yield 'pw/{}/{}/{}'.format(file, i, label), 'pw.metadyn', b'', ['-n', 'model', '-fpmq'], files

    for prefix, old in ((b'num_atoms: ', b'2'), (b'first_solvent_atom_index: ', b'0'), (b'solvent_num_atoms: ', b'2')):
        for label, token in MUTATIONS:
            files = pwfiles(pwparams)
            files['model.frag'] = frag.replace(prefix + old, prefix + token, 1)
            yield 'pw/frag-field/' + prefix.decode('ascii') + '/' + label, 'pw.metadyn', b'', ['-n', 'model', '-fpmq'], files
    for vector in (b'10 0 0', b'0 10 0', b'0 0 10', b'H 0 0 0'):
        for column in range(1 if vector.startswith(b'H') else 0, len(vector.split(b' '))):
            for label, token in MUTATIONS:
                row = vector.split(b' '); row[column] = token
                files = pwfiles(pwparams)
                files['model.frag'] = frag.replace(vector, b' '.join(row), 1)
                yield 'pw/vector/{}/{}/{}'.format(vector.hex(), column, label), 'pw.metadyn', b'', ['-n', 'model', '-fpmq'], files
    for label, token in MUTATIONS:
        files = pwfiles(pwparams)
        files['model.frag'] = frag.replace(b'H   ', token.ljust(4, b' '), 1)
        yield 'pw/atom-type/' + label, 'pw.metadyn', b'', ['-n', 'model', '-fpmq'], files
        for filename, tag, old in (('model.meta', b'Group', b'1 2'), ('model.meta', b'Values', b'0.1 0.2'), ('model.qmmm', b'Atoms', b'H'), ('model.qmmm', b'Values', b'1 2'), ('model.qmmm', b'Type', b'su_vdw')):
            files = pwfiles(pwparams)
            files[filename] = files[filename].replace(b'<' + tag + b'>' + old, b'<' + tag + b'>' + token, 1)
            yield 'pw/xml-field/{}/{}/{}'.format(filename, tag.decode('ascii'), label), 'pw.metadyn', b'', ['-n', 'model', '-fpmq'], files

    # Serialized by the real editors during the umbrella integration workflow.
    for script, filename in (('md.gmxprep', 'gromacs-umbrella-prepare.xml'), ('md.gmxtask', 'gromacs-umbrella-optimize.xml')):
        yield script + '/real-model/' + filename, script, (FIX / filename).read_bytes(), [], {}

    # Keep surrounding syntax valid so each mutation reaches its field site.
    for key in ('CENTER', 'SIZE'):
        for column in range(3):
            for label, token in MUTATIONS:
                coords = [b'1', b'2', b'3']; coords[column] = token
                yield 'md.gmxprep/site/triple/{}/{}/{}'.format(key, column, label), 'md.gmxprep', key.encode('ascii') + b'=' + b' '.join(coords) + b'\n', [], {}
    for label, token in MUTATIONS:
        yield 'md.gmxprep/site/comment/' + label, 'md.gmxprep', token + b'# comment\nFF=amber99sb-ildn\n', [], {}
        top = xml({b'TaskType': b'ecceMdDynamics'})
        data = top + token + b'<Interaction>\n<GmxDefines>-DTEST</GmxDefines>\n</Interaction>\n'
        yield 'md.gmxtask/site/open-section/' + label, 'md.gmxtask', data, [], {}
        data = top + b'<Interaction>\n' + token + b'</Interaction>\n<TaskType>ecceMdEnergy</TaskType>\n<Dynamics>\n<UseNVT>1</UseNVT>\n<DataSteps>10</DataSteps>\n</Dynamics>\n'
        yield 'md.gmxtask/site/close-section/' + label, 'md.gmxtask', data, [], {}
        for part, path in (('file', b'/force/' + token + b'leaf.prm'), ('directory', b'/' + token + b'/leaf.prm')):
            data = xml({b'File': path}, b'ForceFieldFiles')
            yield 'md.nwprep/site/path/' + part + '/' + label, 'md.nwprep', data, [], {}
        data = b'<ForceFieldFiles>\n<File>/force/clean.prm</File>\n' + token + b'<File>/force/decoy.prm</File>\n</ForceFieldFiles>\n'
        yield 'md.nwprep/site/file-row/' + label, 'md.nwprep', data, [], {}
        data = b'<Constraints>\n' + xml({b'Command': token}, b'FixAtomCmds') + b'</Constraints>\n'
        yield 'md.nwtask/site/command-value/' + label, 'md.nwtask', data, [], {}
        data = b'<Constraints>\n<FixAtomCmds>\n<Command>fix atom 1</Command>\n' + token + b'<Command>fix atom 2</Command>\n</FixAtomCmds>\n</Constraints>\n'
        yield 'md.nwtask/site/command-row/' + label, 'md.nwtask', data, [], {}
    yield 'meta.pmf/site/empty-grid-row', 'meta.pmf', b'1 2 3\n2 2 4\n\n\n', [], {}
    for fourth in (b'\n', b'fourth-header\n'):
        data = b'Forward rates\nh1\nh2\nh3\n' + fourth + b'300 2 x y 1\n\n***\n'
        yield 'poly.rates/site/fourth-header/' + fourth.hex(), 'poly.rates', data, [], {}
    for row in (b'10 0 0', b'0 10 0', b'0 0 10', b'H 0 0 0'):
        for label, token in MUTATIONS:
            files = pwfiles(pwparams)
            files['model.frag'] = frag.replace(row, token + row, 1)
            yield 'pw.metadyn/site/row-prefix/' + row.hex() + '/' + label, 'pw.metadyn', b'', ['-n', 'model', '-fpmq'], files
    for label, token in MUTATIONS:
        for tag, old in ((b'Group', b'1 2'), (b'Values', b'0.1 0.2')):
            files = pwfiles(pwparams)
            files['model.meta'] = met.replace(b'<' + tag + b'>' + old, b'<' + tag + b'>1' + token + b'2', 1)
            yield 'pw.metadyn/site/meta-separator/' + tag.decode('ascii') + '/' + label, 'pw.metadyn', b'', ['-n', 'model', '-fpmq'], files
        files = pwfiles(pwparams)
        files['model.param'] += token + b'Charge: 999\n'
        yield 'pw.metadyn/site/param-key/' + label, 'pw.metadyn', b'', ['-n', 'model', '-fpmq'], files
        params = b'inputFile: input\nscratchDir: /scratch/run///\npseudoDir: /pseudo///\n'
        data = token + b'&CONTROL\n prefix = "water"\n pseudo_dir = "old/"\n/\n'
        yield 'qe.launchpp/site/insert-outdir/' + label, 'qe.launchpp', b'', ['-p', 'params'], {'params': params, 'input': data}
    yield 'qe.launchpp/site/scratch-slashes', 'qe.launchpp', b'', ['-p', 'params'], {'params': params, 'input': b'&CONTROL\n prefix = "water"\n outdir = "old"\n/\n'}

    for kind in ('prepare', 'optimize', 'energy', 'dynamics'):
        script = 'md.nwprep' if kind == 'prepare' else 'md.nwtask'
        filename = 'nwchem-walk-' + kind + '.xml'
        yield script + '/real-model/' + filename, script, (FIX / filename).read_bytes(), [], {}


def run(script, data, args, seeds, original, work):
    work.mkdir(parents=True, exist_ok=True)
    source = (original / 'scripts/parsers' if original else SCRIPTS)
    for name in (script, 'ai.gromacs', 'gromacs.tpl'):
        shutil.copyfile(source / name, work / name)
        (work / name).chmod(0o755)
    for name, value in seeds.items():
        (work / name).write_bytes(value)
    env = dict(os.environ, PYTHONPATH=str(SCRIPTS), ECCE_HOME=str(original or REPO),
               PYTHONDONTWRITEBYTECODE='1', PERL_HASH_SEED='0', PERL_PERTURB_KEYS='0')
    command = (['perl'] if original else [sys.executable]) + ['./' + script] + args
    result = subprocess.run(command, input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            cwd=str(work), env=env, timeout=15)
    # Launch helpers are also called on relaunch; capture the second rewrite.
    first = {}
    if script.endswith('.launchpp') and result.returncode == 0 and 'input' in seeds:
        first['first-input'] = (work / 'input').read_bytes()
        again = subprocess.run(command, input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               cwd=str(work), env=env, timeout=15)
        assert again.returncode == result.returncode
        assert again.stdout == result.stdout and again.stderr == result.stderr
    out = result.stdout
    if script == 'md.gmxprep' and not original:
        # The force field's own run settings (#1507) are newer than the Perl; the
        # rest must stay as it was.  run_lines_test.py checks these lines.
        out = b''.join(line for line in out.splitlines(True) if not line.startswith(b'RUN='))
    streams = {'stdout': out, 'stderr': result.stderr, 'rc': str(result.returncode).encode('ascii') + b'\n'}
    streams.update(first)
    streams.update({'file-' + p.name: p.read_bytes() for p in work.iterdir()
                    if p.is_file() and p.name not in (script, 'ai.gromacs', 'gromacs.tpl')})
    return streams


def digest(streams):
    return {k: hashlib.sha256(v).hexdigest() for k, v in sorted(streams.items())}


def main():
    parser = argparse.ArgumentParser(__doc__)
    parser.add_argument('--original', type=Path)
    parser.add_argument('--capture-perl', type=Path)
    parser.add_argument('--artifacts', type=Path)
    parser.add_argument('--limit', type=int)
    parser.add_argument('--only')
    parser.add_argument('--golden', type=Path, default=GOLDEN)
    opts = parser.parse_args()
    if opts.capture_perl:
        assert (opts.capture_perl / 'scripts/parsers/md.nwprep').read_bytes().startswith(b'#!/usr/bin/env perl')
    expected = {} if opts.capture_perl else json.loads(opts.golden.read_text())
    if expected:
        assert expected['prepare-clean.out'] == expected['prepare-decoy.out']
        assert expected['prepare-clean.out']['stdout'] != hashlib.sha256(b'').hexdigest()
    if not opts.capture_perl:
        sys.path.insert(0, str(SCRIPTS))
        from md_parse import raw
        # This answer is anchored in the Perl formatter probe in evidence.md.
        assert b' '.join(raw(v) for v in (-0.0, -0.0 / 1e5, -0.0 * 1.889725989)) == b'0 0 0'
    captured, failures = {}, []
    with tempfile.TemporaryDirectory(prefix='.mdmisc-port-', dir=str(REPO)) as tmp:
        tmp = Path(tmp)
        generated = list(cases(tmp))
        assert len(generated) > 1000
        if opts.only:
            assert not opts.capture_perl
            generated = [case for case in generated if opts.only in case[0]]
            assert generated, 'selection matched no cases'
        if opts.limit:
            generated = generated[:opts.limit]
        for index, (case, script, data, args, seeds) in enumerate(generated):
            caseid = '{:04d}'.format(index)
            base = (opts.artifacts / caseid if opts.artifacts else tmp / 'case')
            if base.exists():
                assert not opts.artifacts, 'artifact directory already exists'
                shutil.rmtree(str(base))
            if opts.capture_perl:
                streams = run(script, data, args, seeds, opts.capture_perl, base / 'work')
                captured[case] = digest(streams)
                if opts.artifacts:
                    for k, value in streams.items():
                        (base / k).write_bytes(value)
            else:
                streams = run(script, data, args, seeds, None, base / 'python-work')
                if case not in expected or digest(streams) != expected[case]:
                    failures.append(case)
                    if len(failures) <= 25:
                        print('FAIL:', case, [k for k in streams if expected.get(case, {}).get(k) != digest(streams)[k]])
                        if streams['stderr']:
                            print(repr(streams['stderr']))
                if opts.original:
                    anchor = run(script, data, args, seeds, opts.original, base / 'perl-work')
                    if anchor != streams and case not in failures:
                        failures.append(case)
                        print('FAIL: live Perl', case)
                if opts.artifacts:
                    (base / 'case.txt').write_text(case + '\n')
                    for language, result in [('python', streams)] + ([('perl', anchor)] if opts.original else []):
                        target = base / language; target.mkdir()
                        for k, value in result.items():
                            (target / k).write_bytes(value)
        if opts.capture_perl:
            opts.golden.write_text(json.dumps(captured, indent=2, sort_keys=True) + '\n')
            print('PASS: captured', len(captured), 'original Perl cases')
        else:
            assert opts.limit or opts.only or set(expected) == {case[0] for case in generated}, 'case manifest differs'
            print(('FAIL:' if failures else 'PASS:'), len(generated), 'MD helper cases;', len(failures), 'failures')
            return bool(failures)
    return 0


if __name__ == '__main__':
    sys.exit(main())
