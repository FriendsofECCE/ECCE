#!/usr/bin/env python3
"""Replay original-Perl Gaussian 16 decks, streams, status and all files."""
import argparse
import base64
import json
import os
import re
from pathlib import Path
import tempfile

from ai_inputs_test import replay

# The one wanted difference: the Perl held a value with 'B 1 2 1.5 F', which
# Gaussian reads as a value without a hold; the port writes two lines.
HELD = re.compile(rb'^(.*?)([BADX]?(?: \d+)+) (\S+)\n\1\2 F$', re.M)


# The Perl wrote the step of a finite difference for analytic forces too, where
# Gaussian does not take one; the port leaves it out.
ANALYTIC_STEP = re.compile(rb'Force=\(StepSize = \d+\)')

DUMMY = b'cannot constrain a Cartesian dummy atom'


def perlHold(result):
    """The result with a held value on one line, as the Perl wrote it."""
    data = {k: base64.b64decode(v) for k, v in result.items()}
    held = {k: HELD.sub(rb'\1\2 \3 F', v) for k, v in data.items()}
    longer = max((len(data[k]) - len(held[k]) for k in data if k.startswith('file-deck')), default=0)
    # the debug text counts the bytes
    held['stderr'] = re.sub(rb'(&chemsys wrote )(\d+)( bytes)',
                            lambda m: m[1] + b'%d' % (int(m[2]) - longer) + m[3], held['stderr'])
    return {k: base64.b64encode(v).decode('ascii') for k, v in held.items()}


HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
CORPUS = HERE / 'fixtures/ai-gauss16.json'
GOLDEN = HERE / 'expected/ai-gauss16.json'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--capture-perl', type=Path)
    parser.add_argument('--artifacts', type=Path)
    parser.add_argument('--golden', type=Path, default=GOLDEN)
    args = parser.parse_args()
    cases = json.loads(CORPUS.read_text())
    assert cases, 'empty corpus'
    assert all(case['code'] == 'gauss16' for case in cases), 'Gaussian 16 cases required'
    expected = {} if args.capture_perl else json.loads(args.golden.read_text())
    results, differences = {}, []
    with tempfile.TemporaryDirectory(prefix='ai-gauss16-') as tmp:
        root = args.artifacts or Path(tmp)
        for case in cases:
            script = ((args.capture_perl or Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')) /
                      'ai.gauss16').resolve()
            if args.capture_perl:
                assert script.read_bytes().startswith(b'#!/usr/bin/env perl'), 'capture requires original Perl'
            result = replay(case, script, root / case['name'], bool(args.capture_perl))
            if not args.capture_perl:
                result = perlHold(result)
                if DUMMY in base64.b64decode(expected.get(case['name'], {}).get('stderr', '')):
                    # The Perl warned and then held the next real atom instead.
                    refused = b'involves a dummy atom' in base64.b64decode(result['stderr'])
                    if not refused or base64.b64decode(result['rc']) == b'0\n':
                        differences.append(case['name'] + ': a held dummy atom is not refused')
                    results[case['name']] = result
                    continue
            results[case['name']] = result
            deck = base64.b64decode(expected.get(case['name'], {}).get('file-deck.tpl', ''))
            if ANALYTIC_STEP.search(deck):
                # The shorter route line may wrap elsewhere: compare the words.
                wanted = ANALYTIC_STEP.sub(b'Force=()', deck)
                if base64.b64decode(result['file-deck.tpl']).split() == wanted.split():
                    result['file-deck.tpl'] = expected[case['name']]['file-deck.tpl']
            if not args.capture_perl and result != expected.get(case['name']):
                differences.append(case['name'] + ': ' + ', '.join(sorted(k for k in set(result) | set(expected.get(case['name'], {})) if result.get(k) != expected.get(case['name'], {}).get(k))))
        if args.capture_perl:
            args.golden.write_text(json.dumps(results, sort_keys=True, indent=2) + '\n')
        else:
            assert set(results) == set(expected), 'case set differs'
            assert not differences, '\n'.join(differences)
    print(('CAPTURED' if args.capture_perl else 'PASS') + ': %d Gaussian 16 original-Perl cases; every file, stdout, stderr and rc' % len(cases))


if __name__ == '__main__':
    main()
