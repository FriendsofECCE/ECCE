#!/usr/bin/env python3
"""The ORCA IRC end-point step: gensub's IRC_PY (run when the compute host has
python3 3.6+) against IRC_PERL (the shipped fallback), and the grep that strips
%pal against the Perl one-liner it replaced."""
import ast
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
GOLDEN = HERE/'ircend_expected.json'   # what the Perl original produced

CASES = {
    'plain': b'! B3LYP IRC\n%irc\n MaxIter 20\nend\n* xyz 0 1\nC 0 0 0\n*\n',
    'one-line-irc': b'! HF\n%irc MaxIter 5 end\n* xyzfile -1 2 old.xyz\n',
    'irc-word-in-comment': b'! IRC irc IRC\n# IRC kept\n!another IRC IRC\n* int 0 1\nC\n',
    'two-irc-blocks': b'%irc\nA\nend\n%irc\nB\n END junk\n* gzmt 2 3\n',
    'no-geometry': b'! HF\n%irc\nend\n',
    'empty': b'',
    'crlf': b'! IRC\r\n%irc\r\nend\r\n* xyz 0 1\r\nH 0 0 0\r\n',
    'raw-bytes': b'! \xff IRC \xc2\xa0\n* xyz 0 1\n\xe9 0 0 0\n',
    'no-final-newline': b'! IRC\n* xyz 0 1',
    'space-after-star': b'  *  XYZ   +0 1\n',
    'star-bad-charge': b'! IRC\n* xyz +1 1\n',
    'ends-no-newline': b'%irc\nx\nend',
}
ARGS = [('gbw', 'job_IRC_B.gbw', 'job_IRC_B.xyz'),
        ('odd', 'a b"c.gbw', "x'y\xe9.xyz")]


def gensub_text(name):
    for node in ast.parse((REPO/'scripts/gensub').read_text(encoding='latin-1')).body:
        if isinstance(node, ast.Assign) and node.targets[0].id == name:
            return ast.literal_eval(node.value)
    raise RuntimeError(name+' not found')


def run(command, cwd, argv):
    proc = subprocess.run(command+argv, cwd=str(cwd), stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, timeout=30)
    out = cwd/'out.inp'
    return proc.returncode, out.read_bytes() if out.exists() else None


def digest(result):
    rc, out = result
    return [rc, None if out is None else hashlib.sha256(out).hexdigest()]


def tools(tmp, have_perl):
    py = ('python', [sys.executable, str(tmp/'ircend.py')])
    return ((('perl', ['perl', str(tmp/'ircend.pl')]), py) if have_perl else (py,))


def main():
    if os.name == 'nt':
        print('SKIP needs POSIX')
        return 77
    # Without perl only the Python side runs (it must not crash on any deck)
    # and the %pal filter is checked against its Python regex.
    have_perl = bool(shutil.which('perl'))
    if not have_perl:
        print('SKIPPED (partly): perl not found, so the shipped Perl fallback ecce_ircend.pl is NOT compared')
    failures = 0
    golden = json.loads(GOLDEN.read_text()) if GOLDEN.exists() else {}
    fresh = {}
    with tempfile.TemporaryDirectory(prefix='.ircend-', dir=str(REPO)) as tmp:
        tmp = Path(tmp)
        (tmp/'ircend.py').write_text(gensub_text('IRC_PY'))
        (tmp/'ircend.pl').write_text(gensub_text('IRC_PERL'))
        for name, deck in CASES.items():
            for label, gbw, xyz in ARGS:
                got = {}
                for tool, command in tools(tmp, have_perl):
                    work = tmp/(tool+'-'+name+'-'+label)
                    work.mkdir()
                    (work/'in.inp').write_bytes(deck)
                    argv = [str(work/'in.inp'), os.fsdecode(gbw.encode('latin-1')),
                            os.fsdecode(xyz.encode('latin-1')), 'out.inp']
                    got[tool] = run(command, work, argv)
                key = name+'|'+label
                if have_perl:
                    fresh[key] = digest(got['perl'])
                    if got['perl'] != got['python']:
                        failures += 1
                        print('FAIL ircend', name, label, got)
                # With or without perl, the Python step must give what the
                # Perl original gave when the goldens were made.
                if golden.get(key) != digest(got['python']):
                    failures += 1
                    print('FAIL ircend vs stored Perl result', key,
                          golden.get(key), digest(got['python']))
        # Missing input: both must fail with no output file.
        for tool, command in tools(tmp, have_perl):
            work = tmp/(tool+'-missing')
            work.mkdir()
            rc, out = run(command, work, ['absent', 'g', 'x', 'out.inp'])
            if rc != 1 or out is not None:
                failures += 1
                print('FAIL ircend missing input', tool, rc, out)
        # %pal removal: the grep in gensub's ORCA step vs the Perl line filter.
        deck = (b'%pal nprocs 4 end\n  %PAL\n%palette x\n%pal_x\n! HF\n\t%pal\nx %pal\n'
                b'%pal-1\n%pal\r\n')
        if have_perl:
            want = subprocess.run(['perl', '-ne', 'print unless /^\\s*%pal\\b/i'], input=deck,
                                  stdout=subprocess.PIPE).stdout
        else:
            want = b''.join(l for l in deck.splitlines(True)
                            if not re.match(rb'\s*%pal\b', l, re.I | re.A))
        have = subprocess.run(['grep', '-viE', '^[[:space:]]*%pal([^[:alnum:]_]|$)'], input=deck,
                              stdout=subprocess.PIPE, env=dict(os.environ, LC_ALL='C')).stdout
        if want != have:
            failures += 1
            print('FAIL %pal filter', want, have)
    if have_perl and os.environ.get('IRCEND_WRITE_GOLDEN') == '1':
        GOLDEN.write_text(json.dumps(fresh, indent=1, sort_keys=True)+'\n')
        print('wrote', GOLDEN)
    elif have_perl and fresh != golden:
        failures += 1
        print('FAIL stored ircend results are stale; rerun with IRCEND_WRITE_GOLDEN=1')
    if failures:
        return 1
    print('PASS ircend parity: %d decks x %d argument sets, missing input, %%pal filter'
          % (len(CASES), len(ARGS)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
