#!/usr/bin/env python3
"""Did a Build run leave every package it should have (#1321)?

    expected_artifacts.py --event EVENT [--only JOB] [--macos-arch ARCH] < names

NAMES are the artifacts the run has, one per line.  The Windows and Intel macOS
jobs are allowed to fail, and a job can end well without its package, so the
run's own colour does not say.  Prints the wanted and the found names; exit 1
when one is missing.  A run started for one platform (the workflow's `only`
and `macos_arch` inputs) wants only that platform's.  Test logs and the like
are not packages and are not asked for.
"""
import argparse
import sys

MACOS = {arch: ['ECCE-macos-dmg-' + arch] for arch in ('arm64', 'x86_64', 'x86_64-1013')}
# Job of build.yml -> its packages.  Test: tests/tools/expected_artifacts_test.py.
PACKAGES = {
    'debian': ['ecce-debian-trixie-deb', 'ecce-code-packs'],
    'ubuntu': ['ecce-ubuntu-26.04-deb'],
    'rocky': ['ecce-rockylinux9-rpm'],
    'fedora': ['ecce-fedora-latest-rpm'],
    'vendored-inventor': [],            # builds only
    'windows': ['ECCE-windows-msi', 'ECCE-windows-zip'],
    'macos': [name for names in MACOS.values() for name in names],
}


def expected(event, only='', arch=''):
    """The names wanted; ValueError for a job or architecture there is not,
    for which the workflow skips every job and ends green with nothing."""
    if event != 'workflow_dispatch':
        only, arch = '', ''
    arch = arch or 'all'
    if only and only not in PACKAGES:
        raise ValueError("there is no job '%s' (%s)" % (only, ', '.join(PACKAGES)))
    if arch != 'all' and arch not in MACOS:
        raise ValueError("there is no macOS architecture '%s' (all, %s)" % (arch, ', '.join(MACOS)))
    wanted = []
    for job, names in PACKAGES.items():
        if only in ('', job):
            wanted += MACOS[arch] if job == 'macos' and arch != 'all' else names
    return wanted


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--event', required=True)
    ap.add_argument('--only', default='')
    ap.add_argument('--macos-arch', default='')
    args = ap.parse_args(argv)
    found = {line.strip() for line in sys.stdin if line.strip()}
    try:
        wanted = expected(args.event, args.only, args.macos_arch)
    except ValueError as error:
        print('Expected packages: %s; nothing was built.' % error)
        return 1
    missing = [name for name in wanted if name not in found]
    print('Packages wanted from this run: %s' % (', '.join(wanted) or 'none'))
    for name in wanted:
        print('  %s %s' % ('found  ' if name in found else 'MISSING', name))
    print('Artifacts the run has: %s' % (', '.join(sorted(found)) or 'none'))
    if missing:
        print('MISSING: %s. The run is not complete, whatever colour its jobs have.' % ', '.join(missing))
    return 1 if missing else 0


if __name__ == '__main__':
    sys.exit(main())
