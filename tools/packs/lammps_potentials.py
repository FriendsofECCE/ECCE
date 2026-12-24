#!/usr/bin/env python3
"""List the EAM, MEAM, Tersoff, Stillinger-Weber, SNAP and ACE files of a LAMMPS (#1481).

lammps_potentials.py [FOLDER]          tell what differs from the lists in the tree (exit 1)
lammps_potentials.py --write [FOLDER]  write them: scripts/parsers/lammps_potentials.json
                                       and the choices of lammpstheory.dlg and .py

FOLDER is LAMMPS's folder of potentials, /usr/share/lammps/potentials of Debian's
lammps-data if not given. The ReaxFF entries of the list are kept as they are.
"""
import json
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'scripts/parsers'))
import lammps_metals as metals                                  # noqa: E402
import lammps_ml                                                # noqa: E402
from lammps_reaxff import CHOOSE, LIST, OWN, PotentialError     # noqa: E402

FOLDER = '/usr/share/lammps/potentials'
DIALOG = REPO / 'scripts/codereg/lammpstheory'
# Both hold only the part of a potential that has charges as its other half,
# which the four theories do not set up.
SKIP = ('AlO.eam.alloy', 'NiO.eam.fs')
ENDINGS = (('.eam', 'EAM'), ('.eam.alloy', 'EAM'), ('.eam.fs', 'EAM'), ('.tersoff', 'Tersoff'),
           ('.tersoff.mod', 'Tersoff'), ('.tersoff.modc', 'Tersoff'), ('.tersoff.zbl', 'Tersoff'),
           ('.sw', 'StillingerWeber'))


def short(source):
    """'Foiles 1986' of a citation."""
    year = re.search(r'\b(?:19|20)\d\d\b', source)
    words = re.split(r'\s+et al|,|\s+and\s', source)[0].split()
    return '%s %s' % (words[-1], year.group(0)) if year and words else 'no paper named'


PACKAGES = {'meam': 'MEAM', 'snap': 'ML-SNAP', 'pace': 'ML-PACE'}
# Their citations have no year or no author.
CALLED = {'Cu-PBE-core-rep.ace': 'Lysogorskiy 2021', 'W_2940_2017_2.snapcoeff': 'Wood 2017'}


def finish(entry, text, source=''):
    units, paper = metals.header(text)
    paper = source or paper
    entry.update(package=PACKAGES.get(entry['pair_style'], 'MANYBODY'), units=units or 'metal',
                 source=paper or 'no paper named in the file', origin='LAMMPS potentials folder',
                 licence='GPL-2.0, as LAMMPS')
    entry['use'] = CALLED.get(entry['file']) or short(entry['source'])
    return entry


def meam(folder):
    """The parameter files, each with its library and the names in it."""
    libraries = {p.name: metals.library(p.read_text(encoding='latin-1')) for p in sorted(folder.glob('library*.meam'))}
    for path in sorted(folder.glob('*.meam')):
        text = path.read_text(encoding='latin-1')
        if path.name in libraries:
            continue
        name = 'library_2nn.meam' if 'library_2nn' in text else 'library.meam'
        rows = {n: e for e, n, _ in libraries[name]}
        told = re.search(r'use with (.*) from library|library_2nn ((?:[A-Z][a-z]? )+)', text)
        stem = path.name.split('.')[0]
        names = (told.group(1) or told.group(2)).split() if told else \
            [stem] if stem in rows else re.findall('[A-Z][a-z]?', stem)
        if any(n not in rows for n in names):
            print('left out: %s, whose library entries %s are not in %s' % (path.name, names, name))
            continue
        yield finish({'file': path.name, 'pair_style': 'meam', 'elements': [rows[n] for n in names],
                      'library': name, 'names': [[rows[n], n] for n in names], 'parameters': path.name}, text)
    pure = [[e, n] for e, n, lattice in libraries.get('library.meam', []) if e == n and lattice != 'dim']
    if pure:
        text = (folder / 'library.meam').read_text(encoding='latin-1')
        entry = finish({'file': 'library.meam', 'pair_style': 'meam', 'elements': [e for e, _ in pure],
                        'library': 'library.meam', 'names': pure, 'single': True}, text)
        entry['use'] = 'one element at a time, ' + entry['use']
        yield entry


def learned(folder):
    """The linear SNAP potentials and the ACE one.  The .snap file beside a SNAP
    potential tells whether a ZBL repulsion belongs to it; without that the
    energies are wrong."""
    for path in sorted(folder.glob('*.snap')):
        text = path.read_text(encoding='latin-1')
        if 'quadratic' in path.name or '_He_' in path.name:
            continue
        coeff = path.with_suffix('.snapcoeff')
        entry = lammps_ml.read(coeff.read_text(encoding='latin-1'), coeff.name)
        entry['parameters'] = path.with_suffix('.snapparam').name
        zbl = re.findall(r'variable zblcut(?:inner|outer) \w+ ([\d.]+)', text)
        if zbl:
            entry['zbl'] = [float(x) for x in zbl]
        source = metals.header(text)[1] or entry['source']
        yield finish(entry, coeff.read_text(encoding='latin-1'), source)
    for path in sorted(folder.glob('*.ace')):
        text = path.read_text(encoding='latin-1')
        yield finish(lammps_ml.read(text, path.name), text)


def entries(folder):
    found, universal = [], {}
    for path in sorted(folder.iterdir()):
        ending = next((t for e, t in ENDINGS if path.name.endswith(e) and path.name.count('.') == e.count('.')), None)
        if not ending or path.name in SKIP:
            continue
        text = path.read_text(encoding='latin-1')
        try:
            entry = metals.read(text, path.name, ending)
        except PotentialError as exc:       # SiCGe.tersoff has two kinds of Si
            print('left out: %s: %s' % (path.name, exc))
            continue
        finish(entry, text)
        if not entry['missing']:
            del entry['missing']
        if path.name.endswith('_u3.eam'):
            universal[entry['elements'][0]] = entry
        else:
            found.append(entry)
    if universal:
        # One set of functions made to be mixed: any alloy of its metals.
        entry = dict(next(iter(universal.values())), file='*_u3.eam', elements=list(universal),
                     each={e: u['file'] for e, u in universal.items()})
        entry['use'] = 'and their alloys, ' + entry['use']
        found.insert(0, entry)
    return found + list(meam(folder)) + list(learned(folder))


def theory_of(entry):
    return next(t for t, styles in metals.STYLES.items() if entry['pair_style'] in styles)


def wanted(folder):
    """{path: text} of the three files."""
    rows = json.loads(Path(LIST).read_text(encoding='utf-8'))
    new = entries(folder)
    kept = [r for r in rows if r['pair_style'] == 'reaxff']
    out = {Path(LIST): '[\n' + ',\n'.join(' ' + json.dumps(r) for r in kept + new) + '\n]\n'}
    dlg, py = (DIALOG.with_suffix(s).read_text(encoding='utf-8') for s in ('.dlg', '.py'))
    for theory in metals.STYLES:
        choices = [CHOOSE] + [metals.label(e) for e in new if theory_of(e) == theory] + [OWN]
        dlg = re.sub(r'(box [^\n]* when="theory==%s"\ncombo [^\n]*? choices=")[^"]*' % theory,
                     lambda m: m.group(1) + '|'.join(choices), dlg)
        lines = ''.join('        %s,\n' % json.dumps(c) for c in choices)
        py = re.sub(r'(?s)(\n    "%s": \[\n).*?(    \],\n)' % theory, lambda m: m.group(1) + lines + m.group(2), py)
    out[DIALOG.with_suffix('.dlg')], out[DIALOG.with_suffix('.py')] = dlg, py
    return out


def main(args):
    write = '--write' in args
    folder = Path(([a for a in args if a != '--write'] or [FOLDER])[0])
    if not folder.is_dir():
        sys.exit('%s: no such folder' % folder)
    status = 0
    for path, text in wanted(folder).items():
        if path.read_text(encoding='utf-8') == text:
            continue
        if write:
            path.write_text(text, encoding='utf-8')
        print('%s %s' % ('written:' if write else 'differs from the files in the folder:', path.relative_to(REPO)))
        status = 0 if write else 1
    return status


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
