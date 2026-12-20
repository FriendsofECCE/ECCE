#!/usr/bin/env python3
"""Replay byte decks, streams, status and side files captured from original Perl.

--capture-perl names a directory holding the unmodified ai.* scripts. It is the
only mode that writes answers. --artifacts retains all observable bytes for cmp.
"""
import argparse
import base64
import json
import os
import shutil
from pathlib import Path
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
CORPUS = Path(__file__).with_name('fixtures') / 'ai-inputs.json'
GOLDEN = Path(__file__).with_name('expected') / 'ai-inputs.json'
SCRIPTS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')


def encoded(data):
    return base64.b64encode(data).decode('ascii')


def replay(case, script, directory, perl=False, docksplit=None):
    directory.mkdir(parents=True, exist_ok=True)
    assert not any(directory.iterdir()), 'artifact directory must be fresh: ' + str(directory)
    for name, data in case['files'].items():
        (directory / name).write_bytes(base64.b64decode(data))
    env = dict(os.environ, ECCE_HOME=str(REPO))
    env.pop('ECCE_AI_DEBUG', None)
    env['ECCE_DOCKSPLIT'] = str(docksplit or REPO / 'build-cmake/ecce-docksplit') if case.get('docksplit') else 'absent-docksplit'
    if case.get('debug'):
        env['ECCE_AI_DEBUG'] = '1'
    if case.get('relative_script'):
        local = directory / 'generator'
        local.mkdir()
        shutil.copyfile(str(script), str(local / script.name))
        env['PYTHONPATH'] = str(script.parent)
        script = Path('generator') / script.name
    command = (['perl'] if perl else [sys.executable]) + [str(script)] + case.get('args', ['-p', '-f', '-n', 'x', '-t', 'deck.tpl'])
    result = subprocess.run(command, cwd=str(directory), env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    observed = {'stdout': result.stdout, 'stderr': result.stderr, 'rc': str(result.returncode).encode() + b'\n'}
    for path in directory.iterdir():
        if path.is_file():
            observed['file-' + path.name] = path.read_bytes()
    for name, data in observed.items():
        (directory / ('observed-' + name)).write_bytes(data)
    return {name: encoded(data) for name, data in observed.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--capture-perl', type=Path)
    parser.add_argument('--artifacts', type=Path)
    parser.add_argument('--docksplit', type=Path)
    parser.add_argument('--only', metavar='CODE', help='replay only this generator\'s cases')
    args = parser.parse_args()
    cases = json.loads(CORPUS.read_text())
    assert cases, 'empty corpus'
    assert {case['code'] for case in cases} == {'xtb', 'crest', 'mlp', 'mopac', 'vina'}, 'five generators required'
    expected = {} if args.capture_perl else json.loads(GOLDEN.read_text())
    assert not (args.only and args.capture_perl), 'a capture writes the whole golden'
    if args.only:
        cases = [case for case in cases if case['code'] == args.only]
        expected = {case['name']: expected.get(case['name'], {}) for case in cases}
    results = {}
    differences = []
    with tempfile.TemporaryDirectory(prefix='ai-inputs-') as tmp:
        root = args.artifacts or Path(tmp)
        for case in cases:
            name = case['name']
            script = (args.capture_perl or SCRIPTS) / ('ai.' + case['code'])
            if args.capture_perl:
                assert script.read_bytes().startswith(b'#!/usr/bin/env perl'), 'capture requires original Perl'
            results[name] = replay(case, script, root / name, bool(args.capture_perl), args.docksplit)
            if not args.capture_perl:
                answer = expected.get(name, {})
                for field in sorted(set(results[name]) | set(answer)):
                    if results[name].get(field) != answer.get(field):
                        differences.append(name + ': ' + field)
        if args.capture_perl:
            GOLDEN.write_text(json.dumps(results, sort_keys=True, indent=2) + '\n')
        else:
            if set(results) != set(expected):
                differences.append('case set differs')
            assert not differences, '\n' + '\n'.join(differences)
    print(('CAPTURED' if args.capture_perl else 'PASS') + ': {} original-Perl input generator cases; every file, stdout, stderr and rc'.format(len(cases)))


if __name__ == '__main__':
    main()
