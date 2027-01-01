#!/usr/bin/env python3
"""Is every chain "ask for it -> write it -> read it -> show it" whole? (#125)

    tools/verify/capability_matrix.py [--code NAME] [--matrix]

Reads only files of this repository: the registration (data/client/cap), the
Details dialogs (scripts/codereg), the input writers and parsers
(scripts/parsers), the property registry and the panel list
(data/client/config) and the names the C++ asks for.  Nothing is run.

The kinds of break:

  field     a dialog field whose key nothing outside the dialogs reads
  want      a dialog field that asks for a result (WANTS) no parser reads
  offer     a key an input writer reads that no dialog or program can set
  runtype   a run type whose result (RUNTYPES) no parser of the code reads
  request   a property a parser reads, but no input writer can ask for (ASKS)
  store     a key a parser prints that is not in the property registry
  panel     a key a parser prints that no panel and no program reads
  empty     a panel none of whose keys any parser or program writes

A name put together at run time cannot be followed here.  Such a chain is
"unknown", which is counted but is not a finding: a wrong alarm would teach
people to skip the list.
"""

import argparse
import os
import re
import sys
import xml.etree.ElementTree as ET

REPO = os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__))))
PACKS = os.path.join(REPO, 'packs')
HOMES = {'parsers': 'scripts/parsers', 'codereg': 'scripts/codereg',
         'cap': 'data/client/cap'}


def find(kind, name):
    """A code's file: in the common folder, or in the pack that brings it."""
    common = os.path.join(REPO, HOMES[kind], name)
    for path in [common] + [os.path.join(PACKS, d, kind, name)
                            for d in sorted(os.listdir(PACKS))]:
        if os.path.isfile(path):
            return path
    return common

CODES = ['ECCE-QM', 'ORCA', 'Gaussian-16', 'NWChem', 'MOPAC', 'xTB',
         'GROMACS', 'QuantumESPRESSO', 'CP2K', 'LAMMPS', 'ECCE-MD', 'ECCE-PW',
         'MLP', 'Psi4', 'OpenMolcas', 'GPAW']

# What a run type is for: (name pattern, any one of these keys is the result).
RUNTYPES = [
    (r'^(Geometry|GeoVib)', 'GEOMTRACE'),
    (r'^(Vibration|GeoVib)|\+ Frequencies', 'VIB'),
    (r'^(Vibration|GeoVib)|\+ Frequencies', 'VIBFREQ'),
    (r'^(Vibration|GeoVib)|\+ Frequencies', 'EGIBBS'),
    (r'^Energy', 'TE ESCF EDFT ESE'),
    (r'^Gradient', 'EGRADVEC'),
    (r'^IRC', 'IRCENERGY'),
    (r'NEB', 'IRCENERGY'),
    (r'^Transition State', 'GEOMTRACE'),
    (r'^Magnetic', 'ISOSHIELD SHIELDTENSOR'),
    (r'^Absorbance', 'EXCIENERGY'),
    (r'^Polarizability', 'POLARIZ'),
    (r'Dynamics|Car-Parrinello|Conformer|Docking', 'GEOMTRACE'),
]

# A dialog field that asks for a result, and any one of the keys it lands in.
# No key: nothing in ECCE holds that result.
WANTS = [
    (r'Vibration\.(Use|Compute)Raman$', 'VIBRAM'),
    (r'Vibration\.ComputeVCD$', 'VIBROT'),
    (r'Vibration\.Anharmonic$', 'ANHARMFREQ'),
    (r'Vibration\.VibRot$', 'VIBALPHA'),
    (r'Vibration\.UseThermochemistry$', 'EGIBBS'),
    (r'Vibration\.Thermo$', 'ENTHALPY'),
    (r'Runtype\.Counterpoise$', 'EINTCP'),
    (r'Polar\.Method$', 'POLARIZ'),
    (r'Polar\.OptRot$', 'OPTROT'),
    (r'Property\.Efield$', 'EFIELD'),
    (r'Property\.EfieldGrad$', 'EFIELDGRAD'),
    (r'Property\.EDens$', 'EDENS'),
    (r'Property\.GIAO$', 'SHIELDTENSOR'),
    (r'Property\.Hyperfine$', 'FERMI'),
    (r'Property\.Hyperfine$', 'DIPOLETENSOR'),
    (r'Property\.SpinSpin$', 'SPINSPIN'),
    (r'ORCA\.UseCHELPG$', 'ESPFIT ESPCHARGE'),
    (r'\.ESPCharges$', 'ESPFIT ESPCHARGE MKFIT'),
    (r'\.UseHirshfeld$', 'HIRSHFELD'),
    (r'UseMBIS$', 'MBIS'),
    (r'UseNBO$|NBOVersion$', 'NPA'),
    (r'UsePolarizability$', 'POLARIZ'),
    (r'\.PrintForces$', 'EGRADVEC'),
    (r'\.PrintStress$', 'STRESS'),
    (r'\.Bands$', 'BANDS'),
    (r'\.Dos$', 'DOS'),
    (r'LAMMPS\.Stretch$', 'STRESSSTRAIN'),
    (r'ECCEQM\.Localise$', 'LOCMO'),
    (r'\.PrintMOs$', 'MO'),
    (r'TDDFT\.Use$', 'EXCIENERGY'),
    (r'NWPW\.Mulliken$', 'MULLIKEN'),
]

# Properties a code prints only when the input asks for them, and the word in
# the input writer that does (per code; a code not named here is not judged).
ASKS = {
    'ESPFIT': {'ORCA': 'CHELPG', 'Gaussian-16': '(?i)chelpg'},
    'MKFIT': {'Gaussian-16': '(?i)pop=|\\bMK\\b'},
    'HIRSHFELD': {'ORCA': 'Hirshfeld', 'Gaussian-16': 'Hirshfeld',
                  'CP2K': 'HIRSHFELD'},
    'MBIS': {'ORCA': 'MBIS'},
    'NPA': {'ORCA': 'NBO|NPA', 'Gaussian-16': 'NPA|NBO'},
    'POLARIZ': {'ORCA': '(?i)polar', 'Gaussian-16': '(?i)polar'},
    'OPTROT': {'Gaussian-16': 'OptRot', 'Psi4': 'rotation', 'NWChem': 'orbeta|velocity'},
    'VIBRAM': {'ORCA': '(?i)polar|raman', 'Gaussian-16': '(?i)raman',
               'ECCE-QM': '(?i)raman', 'NWChem': '(?i)raman'},
    'ISOSHIELD': {'ORCA': 'NMR', 'Gaussian-16': '(?i)nmr',
                  'NWChem': '(?i)shielding|giao'},
    'SPINSPIN': {'NWChem': '(?i)spinspin'},
    'EPRG': {'ORCA': '(?i)gtensor'},
    'EPRA': {'ORCA': '(?i)aiso|adip'},
    'EXCIENERGY': {'ORCA': '(?i)tddft', 'Gaussian-16': r'(?i)\btd\b|TD\(',
                   'ECCE-QM': '(?i)excit|cis|tddft'},
    'MO': {'ORCA': 'P_MOs', 'Gaussian-16': '(?i)pop', 'MOPAC': 'VECTORS',
           'xTB': 'molden', 'NWChem': '(?i)vectors|print'},
    'SOLV': {'ORCA': 'CPCM|SMD', 'Gaussian-16': '(?i)scrf',
             'MOPAC': 'EPS'},
    'EGIBBS': {'MOPAC': 'THERMO'},
    'BONDORDER': {'MOPAC': 'BONDS|MOZYME|GRAPH'},
    'STRESS': {'QuantumESPRESSO': 'tstress'},
    'BANDS': {'QuantumESPRESSO': 'bands', 'CP2K': 'BAND_STRUCTURE',
              'ECCE-PW': '(?i)bands'},
    'DOS': {'QuantumESPRESSO': '(?i)dos', 'ECCE-PW': '(?i)dos'},
    'EFIELD': {'NWChem': '(?i)efield'},
    'EFIELDGRAD': {'NWChem': '(?i)efieldgrad'},
    'EDENS': {'NWChem': '(?i)density'},
}

WORD = re.compile(r'[A-Za-z][A-Za-z0-9_]*')
KEYTEXT = re.compile(r'''key: ([A-Z][A-Z0-9_]+)(?=\\n|\\r|["'\s])''')


def text_of(path):
    try:
        with open(path, encoding='utf-8', errors='replace') as f:
            return f.read()
    except (OSError, IsADirectoryError):
        return ''


def with_modules(names):
    """The text of these scripts and of the modules beside them they use."""
    todo, seen, out = [n for n in names if n], set(), []
    while todo:
        name = todo.pop()
        if name in seen:
            continue
        seen.add(name)
        text = text_of(find('parsers', name))
        out.append(text)
        for line in re.findall(r'^\s*(?:from|import)\s+([^\n#]*)', text, re.M):
            todo += [w + '.py' for w in WORD.findall(line)
                     if os.path.exists(find('parsers', w + '.py'))]
        # a script that starts another one names it in full
        todo += [w for w in re.findall(r'''["'/]([a-z][\w-]*\.\w+)["']''', text)
                 if os.path.isfile(find('parsers', w))]
    return '\n'.join(out)


def no_comments(text):
    return re.sub(r'^\s*(#(?!#)|//).*$', '', text, flags=re.M)


def names_in(text):
    """Every whole dotted name (ES.Theory.SCF.Damping, NWPW.CellL)."""
    return {w.strip('.') for w in re.findall(r'[\w.]+', text)}


class Repo:
    def __init__(self):
        config = os.path.join(REPO, 'data', 'client', 'config')
        # A code pack may bring keys and panels of its own (packs/*/properties).
        homes = [os.path.join(PACKS, d, 'properties')
                 for d in sorted(os.listdir(PACKS))]
        self.registry = {}                     # key: (class, storage type)
        for line in '\n'.join(text_of(os.path.join(d, 'properties'))
                              for d in [config] + homes).splitlines():
            cols = [c.strip() for c in re.split(r'\t+', line)]
            if len(cols) >= 5 and not line.startswith('#'):
                self.registry[cols[2]] = (cols[0], cols[4])
        self.panels = []                       # (name, class, {keys}, open?)
        lists = [os.path.join(config, 'PropertyPanelDescriptor.xml')] + \
            [os.path.join(d, 'panels.xml') for d in homes]
        for p in [p for f in lists if os.path.exists(f)
                  for p in ET.fromstring(text_of(f).encode()).iter(
                      'PropertyPanel')]:
            keys, open_ended = set(), not p.findall('property')
            for q in p.findall('property'):
                keys |= self.matching(q.attrib)
            self.panels.append((p.findtext('name').strip(),
                                p.findtext('class').strip(), keys, open_ended))
        self.shown = set().union(*(p[2] for p in self.panels))
        # Names the programs ask for: a companion key (ORBENG beside MO) is
        # read by its panel and is in no panel's list.
        self.programs = self.tree('src', ('.C', '.H', '.py')) + \
            self.tree('include', ('.H',)) + \
            self.tree('scripts', None, skip=('parsers', 'codereg'))
        self.quoted = set(re.findall(r'"([A-Z][A-Z0-9_]+)"', self.programs))
        self.names = names_in(self.programs)
        dialogs = [os.path.join('scripts', 'codereg')] + \
            [os.path.join('packs', d, 'codereg')
             for d in sorted(os.listdir(PACKS))]
        self.settable = {n for n in self.names | names_in('\n'.join(
            self.tree(d, None) for d in dialogs)) if n.startswith('ES.')}

    @staticmethod
    def tree(top, endings, skip=()):
        out = []
        for folder, dirs, files in os.walk(os.path.join(REPO, top)):
            dirs[:] = [d for d in dirs if d not in skip]
            for name in files:
                if endings is None or name.endswith(endings):
                    out.append(no_comments(
                        text_of(os.path.join(folder, name))))
        return '\n'.join(out)

    def matching(self, want):
        if 'name' in want:
            return {want['name']}
        kinds = {'value': 'PropValue', 'tsvector': 'PropTSVector'}
        out = set()
        for key, (group, store) in self.registry.items():
            if 'class' in want and want['class'] != group:
                continue
            if 'type' in want and store.split('<')[0].lower() != \
                    kinds.get(want['type'], 'prop' + want['type']).lower():
                continue
            if 'indexedBy' in want and want['indexedBy'] not in store:
                continue
            out.add(key)
        return out


class Code:
    def __init__(self, name, repo):
        self.name, self.repo = name, repo
        edml = text_of(find('cap', name + '.edml'))
        edml = re.sub(r'<!--.*?-->', '', edml, flags=re.S)

        def tag(t):
            return [v.strip() for v in
                    re.findall(r'<%s>([^<]*)</%s>' % (t, t), edml)]
        self.runtypes = sorted(set(tag('runtype')))
        self.fields = {}
        for d in re.findall(r'(?:theory|runtype)dialog="([^"]+)"', edml):
            dialog = find('codereg', os.path.splitext(d)[0] + '.dlg')
            for m in re.finditer(r'^\s*(?!#)(\w+) name=(ES\.[\w.]+)(.*)$',
                                 text_of(dialog), re.M):
                self.fields.setdefault(m[2], m[3])
        # gensub and the launch steps read the set-up too
        writers = tag('InputGenerator') + tag('Template') + \
            tag('LaunchPreprocessor')
        self.writer = no_comments(with_modules(writers))
        self.gensub = no_comments(text_of(os.path.join(REPO,
                                                       'scripts/gensub')))
        self.own = no_comments('\n'.join(
            text_of(find('parsers', w)) for w in writers))
        # ai_common.py holds functions for several codes; a key named only
        # there may belong to another one.
        shared = names_in(no_comments(text_of(find('parsers', 'ai_common.py'))))
        own = names_in(self.own)
        self.names = names_in(self.writer + self.gensub)
        self.shared = shared - own - names_in(self.gensub)
        self.beginnings = set(re.findall(r'''["']([\w.]{4,})["'%{]''',
                                         self.writer))
        self.descs = [d for d in tag('ParseSpecification') if d]
        desc = '\n'.join(no_comments(text_of(find('parsers', d)))
                         for d in self.descs)
        self.labels, scripts = set(), set()
        for head, body in re.findall(r'^(\[(?!END)[^\n]*\])\s*\n(.*?)^\[END\]',
                                     desc, re.M | re.S):
            script = re.search(r'^Script=\s*(\S+)', body, re.M)
            # a section without its script reads nothing
            if script and os.path.exists(find('parsers', script[1])):
                scripts.add(script[1])
                self.labels |= set(re.findall(r'\[(\w+)\]', head))
        reader = no_comments(with_modules(sorted(scripts)))
        self.printed = set(KEYTEXT.findall(reader))
        # "may read": every registry key named in a parser, or a section label
        self.named = set(WORD.findall(reader)) & set(repo.registry)
        self.reads = self.printed | ((self.named | self.labels)
                                     & set(repo.registry))


def field_state(code, key, gates=()):
    """'whole', 'unknown' (the name is put together) or 'broken'."""
    text = code.writer + code.gensub
    short = re.sub(r'^ES\.(Theory|Runtype)\.', '', key)
    for name in (key, short) if '.' in short else (key,):
        if name in code.names or name in code.repo.names:
            return 'unknown' if name in code.shared and \
                name not in code.repo.names else 'whole'
    # 'ES.Runtype.ORCA.Use' + word: a quoted beginning of the name, and
    # the rest of it somewhere in the writer (or a number, or one letter)
    for name in (key, short):
        for m in code.beginnings:
            if name.startswith(m) and len(m) > len(name) // 3 and '.' in m:
                rest = name[len(m):]
                if len(rest) < 4 or re.search(
                        r'(?<![a-z])%s(?![a-z])' % re.escape(rest), text):
                    return 'unknown'
    tail = key.rsplit('.', 1)[1]
    if re.search(r'''["'#.]%s["'#]''' % re.escape(tail), text):
        return 'unknown'
    # 'Bead' + 'PressDamp'
    for n in range(3, len(tail) - 2):
        if all(re.search(r'''["']%s["']''' % w, text)
               for w in (tail[:n], tail[n:])):
            return 'unknown'
    # A check box that only switches other fields on: the writer sees those.
    for other, rest in code.fields.items():
        if other not in gates and other != key and key in re.findall(
                r'ES\.[\w.]+', ' '.join(re.findall(
                    r'(?:enable|show|export)_if="([^"]*)"', rest))):
            state = field_state(code, other, tuple(gates) + (key,))
            if state != 'broken':
                return 'unknown'
    return 'broken'


def audit(names=None):
    """(findings, counts, codes); a finding is (kind, code, what, words)."""
    repo = Repo()
    codes = [Code(n, repo) for n in (names or CODES)]
    findings, counts = [], {'whole': 0, 'unknown': 0, 'broken': 0}

    def note(state, *finding):
        counts[state] += 1
        if state == 'broken':
            findings.append(finding)

    for c in codes:
        for key in sorted(c.fields):
            note(field_state(c, key), 'field', c.name, key,
                 'no writer or program reads this dialog field')
            for pattern, keys in WANTS:
                if re.search(pattern, key):
                    note('whole' if set(keys.split()) & c.reads else 'broken',
                         'want', c.name, ('%s: %s' % (key, keys)).strip(' :'),
                         'no parser of this code reads the result')
        for key in sorted(set(re.findall(
                r'''["'](ES\.\w+\.[\w.]*\w)["']''', c.own))):
            if key not in repo.settable and not any(
                    f.startswith(key) for f in repo.settable):
                note('broken', 'offer', c.name, key,
                     'the writer reads it, but no dialog or program sets it')
        for run in c.runtypes:
            for pattern, keys in RUNTYPES:
                if re.search(pattern, run):
                    note('whole' if set(keys.split()) & c.reads else 'broken',
                         'runtype', c.name, '%s: %s' % (run, keys),
                         'no parser of this code reads the result')
        for key in sorted(c.reads):
            ask = ASKS.get(key, {}).get(c.name)
            if ask:
                note('whole' if re.search(ask, c.writer + c.gensub)
                     else 'broken',
                     'request', c.name, key,
                     'the input writer never asks for it')
        for key in sorted(c.printed | c.labels & c.named):
            if key not in repo.registry:
                note('broken', 'store', c.name, key,
                     'not in data/client/config/properties')
            else:
                note('whole' if key in repo.shown or key in repo.quoted
                     else 'broken', 'panel', c.name, key,
                     'no panel and no program reads it')
    if not names:
        written = set().union(*(c.reads for c in codes)) | repo.quoted
        for cap in sorted(os.listdir(os.path.join(REPO, 'data/client/cap'))):
            if cap.endswith('.edml') and cap[:-5] not in CODES:
                written |= Code(cap[:-5], repo).reads
        for name, cls, keys, open_ended in repo.panels:
            if open_ended:
                counts['unknown'] += 1
            else:
                note('whole' if keys & written else 'broken', 'empty', '-',
                     name, 'nothing writes ' + ' '.join(sorted(keys)))
    return findings, counts, codes, repo


def matrix(codes, repo):
    """Per code: each key, whether it is read and shown."""
    for c in codes:
        print('\n' + c.name)
        shown = [k for k in sorted(c.reads)
                 if k in repo.shown or k in repo.quoted]
        print('  run types: ' + '; '.join(c.runtypes))
        print('  read and shown: ' + ' '.join(shown))


def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument('--code', action='append', choices=CODES)
    p.add_argument('--matrix', action='store_true',
                   help='also list what each code can show')
    args = p.parse_args()
    findings, counts, codes, repo = audit(args.code)
    if args.matrix:
        matrix(codes, repo)
        print()
    for f in findings:
        print('%-8s %-16s %-45s %s' % f)
    print('%d chains checked: %d whole, %d unknown (name made at run time), '
          '%d broken' % (sum(counts.values()), counts['whole'],
                         counts['unknown'], counts['broken']))
    return 0


if __name__ == '__main__':
    sys.exit(main())
