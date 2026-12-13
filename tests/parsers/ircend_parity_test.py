#!/usr/bin/env python3
"""The ORCA IRC end-point step (gensub's IRC_PY) against the Perl it replaced,
and the grep that strips %pal against the Perl one-liner it replaced."""
import ast
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
PERL = HERE/'ircend.original.pl'
PAL_PERL = r"/^\s*%pal\b/i"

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


def py_source():
    for node in ast.parse((REPO/'scripts/gensub').read_text(encoding='latin-1')).body:
        if isinstance(node, ast.Assign) and node.targets[0].id == 'IRC_PY':
            return ast.literal_eval(node.value)
    raise RuntimeError('IRC_PY not found')


def run(command, cwd, argv):
    proc = subprocess.run(command+argv, cwd=str(cwd), stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, timeout=30)
    out = cwd/'out.inp'
    return proc.returncode, out.read_bytes() if out.exists() else None


def main():
    if os.name == 'nt' or not shutil.which('perl'):
        print('SKIP needs perl and POSIX')
        return 77
    failures = 0
    with tempfile.TemporaryDirectory(prefix='.ircend-', dir=str(REPO)) as tmp:
        tmp = Path(tmp)
        (tmp/'ircend.py').write_text(py_source())
        for name, deck in CASES.items():
            for label, gbw, xyz in ARGS:
                got = {}
                for tool, command in (('perl', ['perl', str(PERL)]),
                                      ('python', [sys.executable, str(tmp/'ircend.py')])):
                    work = tmp/(tool+'-'+name+'-'+label)
                    work.mkdir()
                    (work/'in.inp').write_bytes(deck)
                    argv = [str(work/'in.inp'), os.fsdecode(gbw.encode('latin-1')),
                            os.fsdecode(xyz.encode('latin-1')), 'out.inp']
                    got[tool] = run(command, work, argv)
                if got['perl'] != got['python']:
                    failures += 1
                    print('FAIL ircend', name, label, got)
        # Missing input: both must fail with no output file.
        for tool, command in (('perl', ['perl', str(PERL)]), ('python', [sys.executable, str(tmp/'ircend.py')])):
            work = tmp/(tool+'-missing')
            work.mkdir()
            rc, out = run(command, work, ['absent', 'g', 'x', 'out.inp'])
            if rc != 1 or out is not None:
                failures += 1
                print('FAIL ircend missing input', tool, rc, out)
        # %pal removal: the grep in gensub's ORCA step vs the Perl line filter.
        deck = (b'%pal nprocs 4 end\n  %PAL\n%palette x\n%pal_x\n! HF\n\t%pal\nx %pal\n'
                b'%pal-1\n%pal\r\n')
        want = subprocess.run(['perl', '-ne', 'print unless /^\\s*%pal\\b/i'], input=deck,
                              stdout=subprocess.PIPE).stdout
        have = subprocess.run(['grep', '-viE', '^[[:space:]]*%pal([^[:alnum:]_]|$)'], input=deck,
                              stdout=subprocess.PIPE, env=dict(os.environ, LC_ALL='C')).stdout
        if want != have:
            failures += 1
            print('FAIL %pal filter', want, have)
    if failures:
        return 1
    print('PASS ircend parity: %d decks x %d argument sets, missing input, %%pal filter'
          % (len(CASES), len(ARGS)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
