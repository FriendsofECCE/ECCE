#!/usr/bin/env python3
"""Replay original-Perl NWChem decks, all files, streams and exit statuses.

Only --capture-perl writes answers; it requires the original Perl script.
The four constraint cases with symmetry are the port's own answers: the Perl left autosym on
beside held values, and NWChem then lets go of them (#1514).
--artifacts preserves fresh run directories for independent cmp/sha256sum.
"""
import os
import argparse
import json
from pathlib import Path
import tempfile

from ai_inputs_test import REPO, replay

HERE = Path(__file__).resolve().parent
CORPUS = HERE / 'fixtures' / 'ai-nwchem.json'
GOLDEN = HERE / 'expected' / 'ai-nwchem.json'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--capture-perl', type=Path)
    parser.add_argument('--artifacts', type=Path)
    parser.add_argument('--golden', type=Path, default=GOLDEN)
    args = parser.parse_args()
    cases = json.loads(CORPUS.read_text())
    assert cases and len({c['name'] for c in cases}) == len(cases), 'empty or duplicate corpus'
    expected = {} if args.capture_perl else json.loads(args.golden.read_text())
    script = (args.capture_perl or Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')) / 'ai.nwchem'
    if args.capture_perl:
        assert script.read_bytes().startswith(b'#!/usr/bin/env perl'), 'capture requires original Perl'
    results, differences = {}, []
    with tempfile.TemporaryDirectory(prefix='ai-nwchem-') as tmp:
        root = args.artifacts or Path(tmp)
        for case in cases:
            name = case['name']
            results[name] = replay(case, script, root / name, bool(args.capture_perl))
            if not args.capture_perl:
                for field in sorted(set(results[name]) | set(expected.get(name, {}))):
                    if results[name].get(field) != expected.get(name, {}).get(field):
                        differences.append(name + ': ' + field)
        if args.capture_perl:
            args.golden.write_text(json.dumps(results, sort_keys=True, indent=2) + '\n')
        else:
            if set(results) != set(expected): differences.append('case set differs')
            assert not differences, '\n' + '\n'.join(differences)
    print(('CAPTURED' if args.capture_perl else 'PASS') + ': %d NWChem original-Perl cases; every file, stdout, stderr and rc' % len(cases))


if __name__ == '__main__':
    main()
