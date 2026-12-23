#!/usr/bin/env python3
"""Replay original-Perl ORCA decks, streams, status and all side files."""
import argparse
import json
import os
from pathlib import Path
import tempfile

from ai_inputs_test import replay

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
CORPUS = HERE / 'fixtures/ai-orca.json'
GOLDEN = HERE / 'expected/ai-orca.json'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--capture-perl', type=Path)
    parser.add_argument('--artifacts', type=Path)
    parser.add_argument('--golden', type=Path, default=GOLDEN)
    args = parser.parse_args()
    cases = json.loads(CORPUS.read_text())
    assert cases, 'empty corpus'
    assert all(case['code'] == 'orca' for case in cases), 'ORCA cases required'
    expected = {} if args.capture_perl else json.loads(args.golden.read_text())
    results, differences = {}, []
    with tempfile.TemporaryDirectory(prefix='ai-orca-') as tmp:
        root = args.artifacts or Path(tmp)
        for case in cases:
            script = ((args.capture_perl or Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')) / 'ai.orca').resolve()
            if args.capture_perl:
                assert script.read_bytes().startswith(b'#!/usr/bin/env perl'), 'capture requires original Perl'
            result = replay(case, script, root / case['name'], bool(args.capture_perl))
            results[case['name']] = result
            if not args.capture_perl and result != expected.get(case['name']):
                differences.append(case['name'] + ': ' + ', '.join(k for k in set(result) | set(expected.get(case['name'], {})) if result.get(k) != expected.get(case['name'], {}).get(k)))
        if args.capture_perl:
            args.golden.write_text(json.dumps(results, sort_keys=True, indent=2) + '\n')
        else:
            assert set(results) == set(expected), 'case set differs'
            assert not differences, '\n'.join(differences)
    print(('CAPTURED' if args.capture_perl else 'PASS') + ': %d ORCA original-Perl cases; every file, stdout, stderr and rc' % len(cases))


if __name__ == '__main__':
    main()
