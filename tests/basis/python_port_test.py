#!/usr/bin/env python3
"""Byte/status/diagnostic references captured from the Perl exporters (#868).

No update mode: these hashes pin the Perl output, including trailing spaces.
The readable expected/*.txt files exercise the ordinary basis decisions.
"""

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
PARSERS = Path(os.environ.get('ECCE_TEST_PARSERS', str(HERE.parents[1] / 'scripts' / 'parsers')))
PERL_DIR = HERE / 'perl'
sys.path.insert(0, str(PARSERS))


def compare_references():
    refs = json.loads((HERE / 'python_port_reference.json').read_text())
    failures = []
    for ref in refs:
        data = ((HERE / 'fixtures' / ref['fixture']).read_bytes() if ref['fixture']
                else ref.get('input', '').encode('latin1'))
        command = [str(PARSERS / ('std2' + ref['code']))]
        if os.name == 'nt':
            command.insert(0, sys.executable)
        result = subprocess.run(command + ref['args'], input=data, stdout=subprocess.PIPE,
                                stderr=subprocess.PIPE, timeout=20,
                                env=dict(os.environ, ECCE_HOME=str(HERE.parents[1])))
        actual = (result.returncode, hashlib.sha256(result.stdout).hexdigest(), result.stderr)
        stderr = ref['stderr'].replace('{parsers}', str(PARSERS)).encode('latin1')
        expected = (ref['status'], ref['stdout_sha256'], stderr)
        if actual != expected:
            failures.append('%s %s %s: %r != %r' %
                            (ref['code'], ref['fixture'], ref['args'], actual, expected))
    return failures, len(refs)


def console_encoding():
    """A stray byte in a library name leaves as it came, whatever the console
    encoding: cp1252 (Windows) has no 0x81 and would re-encode the rest."""
    data = (b'NameBasis\nbasis "ao basis" spherical\n H library "x\x81\xe9"\nEND\n'
            b'EndNameBasis\nNumericalBasis\nbasis "ao basis" spherical print\n'
            b'H S\n 1.5 1.0\nEND\nEndNumericalBasis\n')
    failures = []
    for encoding in ('cp1252', 'utf-8', 'ascii'):
        result = subprocess.run([sys.executable, str(PARSERS / 'std2NWChem')], input=data,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=20,
                                env=dict(os.environ, ECCE_HOME=str(HERE.parents[1]),
                                         PYTHONIOENCODING=encoding))
        if result.returncode or b'"x\x81\xe9"' not in result.stdout:
            failures.append('std2NWChem under %s: %r %r' %
                            (encoding, result.stdout, result.stderr[-200:]))
    return failures


def reader_agreement():
    from rdStandardGBS import readStandardBS
    from wrORCAGBS import NameToBasis
    import io
    import re
    failures = []
    refs = json.loads((HERE / 'python_port_reference.json').read_text())
    inputs = {((HERE / 'fixtures' / ref['fixture']).read_text() if ref['fixture']
               else ref.get('input', '')) for ref in refs}
    compared = 0
    # A Perl-free machine, or one whose Perl has no JSON::PP, has no oracle here.
    if not shutil.which('perl') or subprocess.run(
            ['perl', '-MJSON::PP', '-e', '1'], stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL).returncode:
        print('SKIP: shared reader against Perl: no perl with JSON::PP')
    else:
        for data in inputs:
            legacy = subprocess.run(
                ['perl', '-I', str(PERL_DIR), '-MJSON::PP', '-e',
                 'require "rdStandardGBS.pm"; print JSON::PP->new->encode(readStandardBS());'],
                input=data.encode('latin1'), stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                timeout=20)
            if legacy.returncode or readStandardBS(io.StringIO(data)) != json.loads(legacy.stdout):
                failures.append('shared reader disagrees with Perl for input %r' % data[:100])
            compared += 1
    legacy_names = dict(re.findall(
        r'\$NameToBasis\{"([^"]+)"\}\s*=\s*"([^"]+)"',
        (PERL_DIR / 'wrORCAGBS.pm').read_text()))
    if NameToBasis != legacy_names:
        failures.append('ORCA export name table disagrees with the Perl importer')
    return failures, compared + 1


def main():
    failures, count = compare_references()
    reader_failures, readers = reader_agreement()
    failures += reader_failures + console_encoding()
    for failure in failures:
        print('FAIL: ' + failure)
    print('%s: %d Perl reference comparisons; %d reader/table comparisons' %
          ('FAIL' if failures else 'PASS', count, readers))
    return bool(failures)


if __name__ == '__main__':
    sys.exit(main())
