#!/usr/bin/env python3
"""QE levels: the SCF's and those along a band path, against the same Si from ecce-pw (#153)."""
import re
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(HERE))
from eccejobmonitor_sim import read_desc, replay, run_parser  # noqa: E402

QE = HERE / 'fixtures' / 'qe'
PARSERS = REPO / 'scripts' / 'parsers'
failures = []


def check(ok, what, detail=''):
    print('  %s %s %s' % ('ok  ' if ok else 'FAIL', what, '' if ok else detail))
    if not ok:
        failures.append(what)


def properties(output, desc='qe.desc', runtype='Energy'):
    """{key: [(numbers, row labels, units)]} in the order of the output."""
    desc, found = read_desc(str(PARSERS / desc)), {}
    result = replay(desc, str(output))
    blocks = sorted(((b.begin_line, e, b) for e in desc.live_entries() for b in result.delivered_for(e)),
                    key=lambda row: row[0])
    with tempfile.TemporaryDirectory() as work:
        for _, entry, block in blocks:
            out = run_parser(str(PARSERS), entry, block, ('.', runtype, 'PW', 'PW', '0'), work)[0]
            for m in re.finditer(r'^key: (\S+)\n(.*?)^END$', out, re.M | re.S):
                values = re.search(r'values:\n(.*?)(?=^units:|\Z)', m[2], re.M | re.S)[1].split()
                rows = re.search(r'rowlabels:\n(.*)', m[2])
                units = re.search(r'units:\n(.*)', m[2])
                found.setdefault(m[1], []).append((values, rows[1].split() if rows else [], units[1] if units else ''))
    return found


def numbers(found, key):
    return [float(v) for v in found[key][-1][0]] if key in found else []


def far(a, b):
    return max(abs(x - y) for x, y in zip(a, b)) if a and len(a) == len(b) else 1e9


def main():
    with tempfile.TemporaryDirectory() as name:
        work = Path(name)
        si, al = properties(QE / 'si_bands.pwout'), properties(QE / 'al_bands.pwout')
        pw = properties(REPO / 'tests/pw/ecce_golden/si-bands.epwout', 'eccepw.desc')
        for key, limit in (('BANDS', 2e-4), ('BANDPATH', 2e-5), ('BANDFILL', 0), ('BANDGAP', 2e-4)):
            check(far(numbers(si, key), numbers(pw, key)) <= limit, 'Si: %s is that of ecce-pw' % key,
                  far(numbers(si, key), numbers(pw, key)))
            check(si[key][-1][1:] == pw[key][-1][1:], 'Si: labels and units of %s' % key)
        check(abs(numbers(si, 'BANDGAP')[0] - 0.596) < 5e-4, 'Si: gap 0.596 eV', numbers(si, 'BANDGAP'))
        check(len(numbers(si, 'KPOINTS')) == 8 * 4 and len(numbers(si, 'KEIGEN')) == 8 * 4, 'Si: 8 k, 4 bands in the SCF')
        k = numbers(si, 'KPOINTS')
        check(abs(sum(k[3::4]) - 1) < 1e-5 and all(abs(4 * v - round(4 * v)) < 1e-5 for i, v in enumerate(k) if i % 4 != 3),
              'Si: k-points of the 4 x 4 x 4 grid, weights 1 in all', k)
        check(numbers(al, 'EFERMI') == [8.3013] and 'BANDS' in al and not {'BANDFILL', 'BANDGAP'} & set(al),
              'Al: Fermi level, no filled count, no gap')

        for name, both in (('si', si), ('al', al)):
            text = (QE / (name + '_bands.pwout')).read_text()
            alone = work / (name + '.pwout')
            alone.write_text(text[:text.index('ECCE band structure:')])
            scf = properties(alone)
            same = {key: both[key] for key in both if key not in ('BANDS', 'BANDPATH', 'BANDFILL', 'BANDGAP', 'CPUSEC', 'ETIME')}
            check(same == {key: scf[key] for key in scf if key not in ('CPUSEC', 'ETIME')} and 'TE' in scf,
                  name + ': the band run leaves the results of the SCF as they are')
            wall = [float(v) for v in re.findall(r'PWSCF +:.*CPU +(\S+)s WALL', text)]
            check(len(wall) == 2 and abs(numbers(both, 'ETIME')[0] - sum(wall)) < 1e-9, name + ': the time is that of both runs')

        text = (QE / 'si_bands.pwout').read_text()
        cut = work / 'cut.pwout'
        cut.write_text(text[:text.rindex('     Writing output data file')])
        check(not {'BANDS', 'BANDPATH', 'BANDGAP'} & set(properties(cut)), 'a band run that stops gives no bands')
        cut.write_text(re.sub(r'^     highest occupied.*\n', '', text, flags=re.M))
        found = properties(cut)
        check(found.get('TE') == si['TE'] and found.get('KEIGEN') == si['KEIGEN'],
              'without a highest level in the output the energy is still read')
        # pw.x 7.x closes a run with other words; the band block must still end there.
        cut.write_text(text.replace('     Writing output data file ./si.save/',
                                    '     Writing all to output data dir ./si.save/ :'))
        found = properties(cut)
        check(all(found.get(key) == si[key] for key in ('BANDS', 'BANDPATH', 'BANDGAP')),
              'pw.x 7.x: the bands are read', sorted(found))
        spin = properties(QE / 'nio_u.pwout')
        check('KEIGEN' not in spin and 'TE' in spin and numbers(spin, 'EFERMI') == [14.5512], 'spin-polarized: energy and Fermi level only')
    print('FAILED: %s' % '; '.join(failures) if failures else 'PASSED')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
