#!/usr/bin/env python3
"""Replay GROMACS and CP2K bytes captured from the original Perl generators."""
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile

from ai_inputs_test import replay

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
PARSERS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--code', choices=('gromacs', 'cp2k'), required=True)
    parser.add_argument('--capture-perl', type=Path)
    parser.add_argument('--artifacts', type=Path)
    parser.add_argument('--golden', type=Path)
    args = parser.parse_args()
    corpus = HERE / ('fixtures/ai-' + args.code + '.json')
    golden = args.golden or HERE / ('expected/ai-' + args.code + '.json')
    inputs = json.loads(corpus.read_text())
    cases = inputs['cases']
    assert cases and all(c['code'] == args.code for c in cases), 'nonempty code corpus required'
    expected = {} if args.capture_perl else json.loads(golden.read_text())
    results, differences = {}, []
    with tempfile.TemporaryDirectory(prefix='ai-misc2-') as tmp:
        root = args.artifacts or Path(tmp) / 'artifacts'
        script = ((args.capture_perl or PARSERS) / ('ai.' + args.code)).resolve()
        if args.capture_perl:
            assert script.read_bytes().startswith(b'#!/usr/bin/env perl'), 'capture requires original Perl'
        # md.gmxtask dispatches the child through its shebang, just as the editor
        # does. Its staging files live elsewhere and are not generator outputs.
        stage = Path(tmp) / 'scripts'
        stage.mkdir()
        for name in ('md.gmxtask', 'md_parse.py', 'nwchem_parse.py', 'xtb_parse.py', 'gromacs.tpl'):
            shutil.copyfile(PARSERS / name, stage / name)
        shutil.copyfile(script, stage / script.name)
        (stage / script.name).chmod(0o755)
        for case in cases:
            case = dict(case)
            if 'files' in case:
                case['files'] = {name: inputs['blobs'][digest] for name, digest in case['files'].items()}
            if 'model' in case:
                import os
                import subprocess
                work = root / case['name']
                work.mkdir(parents=True, exist_ok=False)
                data = base64.b64decode(case['model'])
                (work / 'model.xml').write_bytes(data)
                env = dict(os.environ, ECCE_HOME=str(REPO), PYTHONPATH=str(PARSERS))
                env.pop('ECCE_AI_DEBUG', None)
                r = subprocess.run([sys.executable, str(stage / 'md.gmxtask')], input=data,
                                   cwd=str(work), env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
                observed = {'stdout': r.stdout, 'stderr': r.stderr, 'rc': ('%d\n' % r.returncode).encode()}
                for name, value in observed.items():
                    (work / ('observed-' + name)).write_bytes(value)
                result = {k: base64.b64encode(v).decode('ascii') for k, v in observed.items()}
            else:
                result = replay(case, script, root / case['name'], bool(args.capture_perl))
            # Hash every observable byte, including unchanged library files;
            # the artifacts retain the bytes themselves for cmp and inspection.
            result = {k: hashlib.sha256(base64.b64decode(v)).hexdigest() for k, v in result.items()}
            results[case['name']] = result
            answer = expected.get(case['name'], {})
            if not args.capture_perl and result != answer:
                differences.append(case['name'] + ': ' + ', '.join(k for k in sorted(set(result) | set(answer)) if result.get(k) != answer.get(k)))
        if args.capture_perl:
            golden.write_text(json.dumps(results, sort_keys=True, indent=2) + '\n')
        else:
            assert set(results) == set(expected), 'case set differs'
            assert not differences, '\n'.join(differences)
    print(('CAPTURED' if args.capture_perl else 'PASS') + ': %d %s original-Perl cases; every file, stdout, stderr and rc' % (len(cases), args.code))


if __name__ == '__main__':
    main()
