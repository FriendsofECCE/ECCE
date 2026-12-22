#!/usr/bin/env python3
"""Replay original-Perl QE decks, side files, streams and exit status."""
import argparse
import base64
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
CORPUS = Path(__file__).with_name('fixtures') / 'ai-qe.json'
GOLDEN = Path(__file__).with_name('expected') / 'ai-qe.json'


def encoded(data):
    return base64.b64encode(data).decode('ascii')


def replay(case, script, directory, original=None):
    directory.mkdir(parents=True)
    for name, data in case['files'].items():
        path = directory / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(base64.b64decode(data))
    env = dict(os.environ, ECCE_HOME=str(original or REPO))
    env.pop('ECCE_AI_DEBUG', None)
    if case.get('debug'):
        env['ECCE_AI_DEBUG'] = '1'
    if case.get('functions'):
        names = [os.fsdecode(base64.b64decode(n)) for n in case['functions']]
        if original:
            command = ['perl', '-I' + str(script.parent), '-MQEFunctional', '-e',
                       'my $n = shift @ARGV; for (1..$n) { print QEFunctional::canonical(shift @ARGV), "\\n"; } '
                       'for (@ARGV) { print QEFunctional::ofFile($_), "\\n"; }', str(len(names))]
        else:
            command = [sys.executable, '-c',
                       'import os,sys; sys.path.insert(0,sys.argv.pop(1)); '
                       'from qe_functional import canonical,of_file; n=int(sys.argv[1]); '
                       'sys.stdout.buffer.write(b"".join(canonical(os.fsencode(s))+b"\\n" for s in sys.argv[2:2+n])+'
                       'b"".join(of_file(p)+b"\\n" for p in sys.argv[2+n:]))', str(script.parent), str(len(names))]
        command += names + case['headers']
    elif case.get('helper_defaults'):
        if original:
            command = ['perl', '-e',
                       'local $/; open(my $f,"<",shift @ARGV) or die $!; my $s=<$f>; '
                       '$s=substr($s,index($s,"\\nsub aiDebug {")); eval $s; die $@ if $@; '
                       'loadMasses(); print join("\\n",pseudoDir(),normalizeSymbol("  sI1  "),'
                       'atomicMass("Xx"),pseudoType("unknown.UPF"),pseudoTypePreference(),'
                       'Prefix(),FortranLogical("unset",1),numOr("unset","D"),intOr("unset",3)),"\\n";', str(script)]
        else:
            command = [sys.executable, '-c',
                       'import runpy,sys; sys.path.insert(0,sys.argv[1]); '
                       'q=runpy.run_path(sys.argv[2])["Qe"](); '
                       'sys.stdout.buffer.write(b"\\n".join([q.pseudoDir(),q.normalizeSymbol(b"  sI1  "),'
                       'b"%.15g" % q.atomicMass(b"Xx"),q.pseudoType(b"unknown.UPF"),q.pseudoTypePreference(),'
                       'q.Prefix(),q.FortranLogical("unset",1),q.numOr("unset",b"D"),'
                       'str(q.intOr("unset",3)).encode()])+b"\\n")', str(script.parent), str(script)]
    else:
        command = (['perl'] if original else []) + [str(script)] + case.get('args', ['-p', '-f', '-n', 'x', '-t', 'deck.tpl'])
    result = subprocess.run(command, cwd=str(directory), env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    observed = {'stdout': result.stdout, 'stderr': result.stderr, 'rc': str(result.returncode).encode() + b'\n'}
    observed.update({'file-' + str(p.relative_to(directory)): p.read_bytes() for p in directory.rglob('*') if p.is_file()})
    for name, data in observed.items():
        path = directory / 'observed' / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    return {name: encoded(data) for name, data in observed.items()}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--original', type=Path, help='original tree, capture Perl goldens')
    ap.add_argument('--golden', type=Path, default=GOLDEN)
    ap.add_argument('--artifacts', type=Path)
    args = ap.parse_args()
    cases = json.loads(CORPUS.read_text())
    assert cases and len({c['name'] for c in cases}) == len(cases), 'empty or duplicate corpus'
    expected = {} if args.original else json.loads(args.golden.read_text())
    script = (args.original / 'scripts/parsers' if args.original else
              Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')) / 'ai.qe'
    if args.original:
        assert script.read_bytes().startswith(b'#!/usr/bin/env perl'), 'capture requires original Perl'
    results, differences = {}, []
    with tempfile.TemporaryDirectory(prefix='ai-qe-') as tmp:
        root = args.artifacts or Path(tmp)
        for case in cases:
            name = case['name']
            results[name] = replay(case, script, root / name, args.original)
            if not args.original:
                for field in sorted(set(results[name]) | set(expected.get(name, {}))):
                    if results[name].get(field) != expected.get(name, {}).get(field):
                        differences.append(name + ': ' + field)
        if args.original:
            args.golden.write_text(json.dumps(results, sort_keys=True, indent=2) + '\n')
        else:
            assert set(results) == set(expected), 'case set differs'
            assert not differences, '\n' + '\n'.join(differences)
    print(('CAPTURED' if args.original else 'PASS') + ': %d original-Perl QE cases; every file, stdout, stderr and rc' % len(cases))


if __name__ == '__main__':
    main()
