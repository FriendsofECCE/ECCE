#!/usr/bin/env python3
"""Counterpoise helper plans and decks against original-Perl goldens."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from ai_inputs_test import encoded

REPO = Path(__file__).resolve().parents[2]
GOLDEN = Path(__file__).with_name('expected') / 'ai-cpfrag.json'
FRAG = b'fragment\nnum_atoms: 3\nfragment_states: 2\n1 0 1\n2 0 2\natom_fragment_list:\n1\n1\n2\n'
DECK = b'! HF\n* xyz 0 2\n H 0 0 0\n H 0 0 1\n H 0 0 2\n*\n'
QMDECK = b'charge 0\nmultiplicity 2\nwrite_orbitals orbitals\nread_orbitals old\ncharges mulliken\ngeometry\n H 0 0 0\n H 0 0 1\n H 0 0 2\nend\n'
CASES = [
    ('off', {}, FRAG),
    ('wrong-run', {'RunType': 'Geometry'}, FRAG),
    ('missing-frag', {}, None),
    ('ghosts', {}, FRAG),
    ('missing-template', {}, FRAG),
    ('fractional-charge', {}, FRAG.replace(b'1 0 1\n2 0 2', b'1 0.5 0\n2 -0.5 0')),
    ('own', {'ES.Runtype.CounterpoiseOwn': '1'}, FRAG),
    ('odd-electrons', {}, FRAG.replace(b'fragment_states: 2\n1 0 1\n2 0 2\n', b'')),
    ('one-fragment', {}, FRAG.replace(b'2\n', b'1\n')),
    ('unassigned', {}, FRAG.replace(b'num_atoms: 3', b'num_atoms: 4') + b'0\n'),
    ('charge-mismatch', {'Charge': '1'}, FRAG),
    ('scan', {'ES.Runtype.CPScanGeometry': '0 0 0 0 0 2 0 0 4;0 0 0 0 0 3 0 0 6', 'ES.Runtype.CounterpoiseOwn': '1'}, FRAG),
    ('scan-trailing', {'ES.Runtype.CPScanGeometry': '0 0 0 0 0 2 0 0 4;;'}, FRAG),
    ('scan-empty', {'ES.Runtype.CPScanGeometry': ';'}, FRAG),
    ('bad-scan', {'ES.Runtype.CPScanGeometry': '0 x 0 0 0 2 0 0 4'}, FRAG),
    ('long-scan', {'ES.Runtype.CPScanGeometry': '0 0 0 0 0 2 0 0 4 5'}, FRAG),
    ('short-scan', {'ES.Runtype.CPScanGeometry': '0 0 0'}, FRAG),
]
PERL = r'''
require $ARGV[0];
my %abi; open(my $f, '<', 'abi'); while (<$f>) { chomp; my ($k,$v)=split(/:/,$_,2); $abi{$k}=$v; } close($f);
my @runs=cpPlan('x.frag', \%abi, $abi{'Charge'}, sub { 1 });
foreach my $r (@runs) { print join('|', @$r[0..2]), '|', join(',', @{$r->[3]}), "\n"; }
cpWriteDecks(\%abi, \@runs, $ARGV[1]) if (@runs);
'''
PYTHON = r'''
import sys
sys.path.insert(0, sys.argv[1])
from ai_common import GeneratorError
from cpfrag import cpPlan, cpWriteDecks
from pathlib import Path
abi = dict(line.split(b':', 1) for line in Path('abi').read_bytes().split(b'\n') if line)
try:
    runs = cpPlan('x.frag', abi, abi[b'Charge'], lambda i: 1)
    for name,q,m,mode in runs:
        sys.stdout.buffer.write(b'|'.join([name,q,m,b','.join(str(v).encode() for v in mode)]) + b'\n')
    if runs:
        cpWriteDecks(abi, runs, sys.argv[2])
except GeneratorError as exc:
    sys.stderr.buffer.write(exc.message)
    sys.exit(exc.status)
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--capture-perl', type=Path)
    parser.add_argument('--artifacts', type=Path)
    parser.add_argument('--golden', type=Path, default=GOLDEN)
    args = parser.parse_args()
    expected = {} if args.capture_perl else json.loads(args.golden.read_text())
    results = {}
    with tempfile.TemporaryDirectory(prefix='cpfrag-') as tmp:
        root = args.artifacts or Path(tmp)
        for code in ('orca', 'ecceqm'):
            for name, updates, frag in CASES:
                case = code + '-' + name
                work = root / case
                work.mkdir(parents=True)
                assert not any(work.iterdir()), 'fresh directories required'
                abi = {'RunType': 'Energy', 'Charge': '0', 'ES.Runtype.Counterpoise': '0' if name == 'off' else '1'}
                abi.update(updates)
                (work / 'abi').write_bytes(b''.join(k.encode()+b':'+v.encode()+b'\n' for k,v in abi.items()))
                if frag is not None:
                    (work / 'x.frag').write_bytes(frag)
                if name != 'missing-template':
                    (work / 'tmpfile').write_bytes(DECK if code == 'orca' else QMDECK)
                command = ['perl', '-e', PERL, str(args.capture_perl.resolve()), code] if args.capture_perl else [sys.executable, '-c', PYTHON, str(REPO / 'scripts/parsers'), code]
                result = subprocess.run(command, cwd=str(work), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
                observed = {'stdout': result.stdout, 'stderr': result.stderr, 'rc': str(result.returncode).encode()+b'\n'}
                observed.update({'file-'+p.name: p.read_bytes() for p in work.iterdir()})
                results[case] = {k: encoded(v) for k,v in observed.items()}
                for key,value in observed.items():
                    (work / ('observed-'+key)).write_bytes(value)
        if args.capture_perl:
            args.golden.write_text(json.dumps(results,sort_keys=True,indent=2)+'\n')
        else:
            assert results and set(results) == set(expected), 'case set differs'
            diffs = [name+': '+','.join(k for k in set(result)|set(expected[name]) if result.get(k) != expected[name].get(k)) for name,result in results.items() if result != expected[name]]
            assert not diffs, '\n'.join(diffs)
    print(('CAPTURED' if args.capture_perl else 'PASS') + ': %d original-Perl counterpoise cases; plans, every file, stdout, stderr and rc' % len(results))


if __name__ == '__main__':
    main()
