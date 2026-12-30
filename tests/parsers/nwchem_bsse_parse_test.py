#!/usr/bin/env python3
"""NWChem counterpoise results reach the Energies panel (#178).

nwchem.thermo reads the primary output (File=nwch.nwout) and, after the
"Input BSSE Module", takes the supermolecule and each monomer's own-basis and
ghost-basis energies (NWChem's order: complex, then per monomer own, ghost).
It emits EINTCP, EINTRAW, EBSSE and CPTABLE as the other codes do.  The
fixture is a real NWChem 7.2.3 water-dimer B3LYP/def2-SVP run of the deck
ai.nwchem writes.  NWChem's own "BSSE error" line in that run holds only the
first monomer's term (0.000720 Eh), so it is not the value used.
"""
from pathlib import Path
import re
import subprocess
import sys

REPO = Path(__file__).resolve().parent.parent.parent
PARSERS = REPO / 'scripts/parsers'
FIXTURE = REPO / 'tests/data/nwchem_water_dimer_bsse.out'
failures = []


def check(ok, what):
    print('  %s %s' % ('ok  ' if ok else 'FAIL', what), flush=True)
    if not ok:
        failures.append(what)


def parse(text):
    r = subprocess.run([sys.executable, str(PARSERS / 'nwchem.thermo')], input=text.encode(),
                       capture_output=True)
    check(r.returncode == 0, 'nwchem.thermo exits 0 (%s)' % r.stderr.decode()[-200:])
    out = {}
    for m in re.finditer(r'key: (\w+)\nsize:\n1\nvalues:\n(.*)\n(?:units:\n(.*)\n)?END', r.stdout.decode()):
        out[m.group(1)] = (m.group(2), m.group(3))
    return out


def main():
    text = FIXTURE.read_text()
    complex_ = -152.727614113821
    own = -76.358240588526 + -76.358113085725
    ghost = -76.358960919038 + -76.362844051682
    want = {'EINTRAW': complex_ - own, 'EINTCP': complex_ - ghost, 'EBSSE': own - ghost}
    got = parse(text)
    for key, value in want.items():
        v = got.get(key)
        check(v is not None and v[1] == 'Hartree' and abs(float(v[0]) - value) < 1e-9,
              '%s = %.10f Hartree (%s)' % (key, value, v))
    table = got.get('CPTABLE', ('', ''))[0]
    check('kJ/mol' in table and 'kcal/mol' in table and '-3.65 kcal/mol' in table,
          'CPTABLE in kJ/mol and kcal/mol, dE_CP -3.65 kcal/mol (%s)' % table)
    check(abs(want['EBSSE'] - 0.000720330512) > 1e-4, "the BSSE is both monomers' terms, not NWChem's line")
    # A job stopped before the summary publishes nothing.
    cut = parse(text[:text.index('BSSE error =')])
    check(not set(cut) & set(want), 'an unfinished BSSE run gives no counterpoise properties')
    # Correlated runs print SCF and MP2 totals per step: not a DFT/SCF series.
    mixed = re.sub(r'^(\s*Total DFT energy =\s*\S+\n)', r'\1         Total MP2 energy =   -1.0\n',
                   text, flags=re.M)
    check(not set(parse(mixed)) & set(want), 'mixed SCF/MP2 totals give no counterpoise properties')
    plain = parse(text[:text.index('Input BSSE Module')])
    check(not set(plain) & set(want), 'no BSSE module: no counterpoise properties')
    head = (PARSERS / 'nwchem.desc').read_text()
    entry = re.search(r'^(\[.*\])\nScript=nwchem\.thermo$', head, re.M)
    check(entry is not None and all('[%s]' % k in entry.group(1) for k in list(want) + ['CPTABLE']),
          'nwchem.desc gives nwchem.thermo the counterpoise keys')
    if failures:
        print('FAIL %d: %s' % (len(failures), '; '.join(failures)))
        return 1
    print('PASS NWChem counterpoise parser: EINTCP, EINTRAW, EBSSE, CPTABLE')
    return 0


if __name__ == '__main__':
    sys.exit(main())
