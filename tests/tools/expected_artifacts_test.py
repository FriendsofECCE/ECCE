#!/usr/bin/env python3
"""tools/ci/expected_artifacts.py, the last job of build.yml (#1321).

A run with a package missing must fail and name it; a run started for one
platform must not ask for the others; and the script's list must be the packages
build.yml uploads, so a renamed one cannot be forgotten here.
"""
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SCRIPT = REPO / 'tools/ci/expected_artifacts.py'
sys.path.insert(0, str(SCRIPT.parent))
import expected_artifacts as ea    # noqa: E402

ALL = [name for names in ea.PACKAGES.values() for name in names]
LOGS = ['windows-run', 'macos-run-arm64', 'windows-test-drivers']
failures = 0


def check(ok, what, detail=''):
    global failures
    print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        failures += 1
        print('      ' + str(detail).strip().replace('\n', '\n      '))
    return ok


def run(found, *args):
    done = subprocess.run([sys.executable, str(SCRIPT)] + list(args), input='\n'.join(found) + '\n',
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return done.returncode, done.stdout


def main():
    push = ('--event', 'push')
    hand = ('--event', 'workflow_dispatch')
    rc, out = run(ALL + LOGS, *push)
    check(rc == 0 and len(ALL) == 10, 'a push with all ten packages passes', out)
    for name in ALL:
        rc, out = run([n for n in ALL if n != name] + LOGS, *push)
        check(rc == 1 and 'MISSING: %s.' % name in out, 'a push without %s fails and names it' % name, out)
    rc, out = run(LOGS, *push)
    check(rc == 1 and all('MISSING ' + n in out for n in ALL), 'logs alone are no packages', out)
    rc, out = run([], *push)
    check(rc == 1 and 'the run has: none' in out, 'a run without artifacts fails', out)

    for job, names in ea.PACKAGES.items():
        rc, out = run(names, *hand, '--only', job)
        check(rc == 0, 'only=%s wants only its own' % job, out)
        if names:
            rc, out = run([n for n in ALL if n not in names], *hand, '--only', job)
            check(rc == 1 and names[0] in out, 'only=%s without its package fails' % job, out)
    rc, out = run(['ECCE-macos-dmg-x86_64'], *hand, '--only', 'macos', '--macos-arch', 'x86_64')
    check(rc == 0, 'one macOS architecture wants one dmg', out)
    rc, out = run(['ECCE-macos-dmg-arm64'], *hand, '--only', 'macos', '--macos-arch', 'x86_64')
    check(rc == 1 and 'MISSING: ECCE-macos-dmg-x86_64.' in out, 'and not another one', out)
    rc, out = run([n for n in ALL if 'x86_64' not in n], *hand, '--macos-arch', 'arm64')
    check(rc == 0, 'all jobs with one macOS architecture', out)
    rc, out = run(ALL, *hand, '--only', 'windwos')
    check(rc == 1 and "no job 'windwos'" in out, 'a misspelt job, which skips them all, fails', out)
    rc, out = run(ALL[:1], '--event', 'push', '--only', 'debian')
    check(rc == 1, 'the inputs count for a run started by hand only', out)

    text = (REPO / '.github/workflows/build.yml').read_text()
    jobs = re.split(r'(?m)^  ([a-z][a-z-]*):\n', text[text.index('\njobs:\n'):])
    bodies = dict(zip(jobs[1::2], jobs[2::2]))
    last = bodies.pop('packages')
    check(set(bodies) == set(ea.PACKAGES), 'the script knows every job of build.yml', set(bodies) ^ set(ea.PACKAGES))
    needs = re.search(r'needs: \[(.*)\]', last).group(1).split(', ')
    check(sorted(needs) == sorted(bodies), 'the last job waits for all of them', needs)
    arches = re.search(r'macos_arch:.*?options: \[(.*?)\]', text, re.S).group(1).split(', ')
    check(arches == ['all'] + list(ea.MACOS), 'the macOS architectures are the input\'s', arches)
    for job, body in bodies.items():
        names = re.findall(r'name: (\S.*)\n +path: \S+\.(?:deb|rpm|dmg|msi|zip)\n', body)
        names = [n.replace('${{ matrix.tag || matrix.arch }}', arch) for n in names
                 for arch in (ea.MACOS if 'matrix.' in n else [''])]
        check(names == ea.PACKAGES[job], 'the packages of %s are those it uploads' % job, (names, ea.PACKAGES[job]))
    matrix = (REPO / 'tests/packaging/install_matrix.py').read_text()
    check(not re.search(r'art="', matrix) and matrix.count('art=PACKAGES[') == 4,
          'the install matrix takes its artifact names from this list')
    print('%d failed' % failures if failures else 'all passed')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
