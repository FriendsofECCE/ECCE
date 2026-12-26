#!/usr/bin/env python3
"""A user of ECCE 9.7.0 upgrades to this version, in which nearly every code
is a pack that comes with ECCE: what is generated, listed and read is as
before.  No build needed; tests/apps/upgrade_97_test.py starts the programs.

    upgrade_97_test.py [PART ...] [--every N] [--show DIR]

Parts: types, decks, scripts, packs.  The 9.7.0 side is 9.7.0 itself, taken
from its commit (old_97.py), and both sides get the same input.  --every 1
runs all stored generator cases (about 4000, half an hour), the default a
sample; --show writes the pairs that differ.  Exit 77 (skip) without the
history of the repository, and on Windows.
"""
import argparse
import base64
import collections
import concurrent.futures
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import old_97                                        # noqa: E402
from packs_lib import Checker, REPO                  # noqa: E402

check = Checker()

# What 9.7.0 wrote otherwise, and why it is better now: (code, a pattern every
# changed line of that input matches, reason).  A rule nothing uses fails when
# all cases run (--every 1).
_HIRSHFELD = r'^\+ *(&HIRSHFELD|SHAPE_FUNCTION DENSITY|&END HIRSHFELD|&PRINT|&END PRINT|ECHO_INPUT)$'
INTENDED = [
    ('CP2K', _HIRSHFELD, 'Hirshfeld charges from the densities of the atoms (#669); the output repeats the input'),
    ('CP2K', r'^message [-+] *Supported: ', 'NEB and NEB-CI (#591)'),
    ('ECCE-QM', r'^\+(scan|end| +torsion .*)$', 'an Energy run with a marked scan is a rigid scan (#818)'),
    ('ECCE-QM', r"^message [-+]( *Offered: |ai.ecceqm error: (a (relaxed )?scan scans|unsupported runtype 'Bogus'))",
     'more functionals and run types'),
    ('Gaussian-16', r'^[-+]#P rhf/GEN (6D 10F )?(Pseudo\(Read\))? *NoSymm',
     'GEN alone means 5D 7F in Gaussian: Cartesian functions are now asked for (#856)'),
    *((code, r'^([-+]A 1 2 3 4 1\.0( F)?|\+A 1 2 3 4 F)$',
       'a held angle: its value and F on lines of their own, as Gaussian ignores an F after a value')
      for code in ('Gaussian-16', 'Gaussian-09', 'Gaussian-03')),
    ('ORCA', r"^message [-+]ai.orca error: (Transition State \(NEB-TS\)|The NEB run types) needs? a product",
     'NEB and NEB-CI (#471)'),
    ('ORCA', r"^message [-+]ai.orca error: unsupported runtype 'invalid'", 'NEB and NEB-CI (#471)'),
    ('QuantumESPRESSO', r'^message \+ai.qe fact: Valence electrons', 'a note in the editor (#395)'),
    ('QuantumESPRESSO', r'^message \+ai.qe hint \[(kpoints|cutoff)(-why|-value)?\]: ', 'recommended k-points and cutoff (#349)'),
]
# The output then lists the basis set, the only record of it.  Pairs of lines,
# as a pattern would let the rest of the keyword line change unseen.
PRINT_BASIS = ('ORCA', 'PrintBasis for the -3c composites (#772)')


def without_print_basis(lines):
    """The changed lines less each pair that differs by PrintBasis alone."""
    left = list(lines)
    for line in lines:
        if re.match(r'\+! .*(B97|wB97X|HF|PBEh|r2SCAN)-3c .*\bPrintBasis\b', line + ' '):
            before = '-' + line[1:].replace(' PrintBasis', '', 1)
            if before in left:
                left.remove(before)
                left.remove(line)
    return left


class Version:
    """The scripts and code files of one side, run as the programs run them."""

    def __init__(self, home):
        self.home = home
        self.packs = home / 'data/client/packs'

    def env(self, work):
        env = {k: v for k, v in os.environ.items() if not k.startswith(('ECCE', 'PERL5LIB', 'PYTHONPATH'))}
        env.update(HOME=str(work), ECCE_REALUSERHOME=str(work), ECCE_HOME=str(self.home), LC_ALL='C.UTF-8',
                   PYTHONDONTWRITEBYTECODE='1', ECCE_PACK_NO_NETWORK='1',
                   ECCE_PACK_DIRS=os.pathsep.join((str(work / 'no-user'), str(work / 'no-system'))))
        env['PYTHONPATH'] = os.pathsep.join([str(self.home / 'scripts/parsers')] +
                                            [str(p) for p in sorted(self.packs.glob('*/parsers'))])
        env['PERL5LIB'] = str(self.home / 'scripts/parsers')
        return env

    def file(self, part, name):
        """A code's file: in a pack, else where 9.7.0 had them all."""
        found = sorted(self.packs.glob('*/%s/%s' % (part, name)))
        inside = {'cap': 'data/client/cap', 'parsers': 'scripts/parsers', 'codereg': 'scripts/codereg'}[part]
        return found[0] if found else self.home / inside / name

    def edml(self, code):
        path = self.file('cap', code + '.edml')
        text = path.read_text(encoding='utf-8', errors='replace') if path.exists() else ''
        return re.sub(r'<!--.*?-->', '', text, flags=re.S)

    def generate(self, code, files, args, work):
        """(input, messages, exit code) of the code's input generator."""
        work.mkdir()
        text = self.edml(code)
        if '<InputGenerator>' not in text:
            return b'', b'%s has no input generator' % code.encode(), -1
        generator = re.search(r'<InputGenerator>\s*([^<\s]+)', text).group(1)
        template = re.search(r'<Template>\s*([^<\s]+)', text).group(1)
        for name, data in files.items():
            (work / name).write_bytes(data)
        (work / 'deck.tpl').write_bytes(self.file('parsers', template).read_bytes())
        script = self.file('parsers', generator)
        shebang = shlex.split(script.read_text(encoding='utf-8', errors='replace').split('\n', 1)[0][2:])
        proc = subprocess.run(shebang + [str(script)] + args + ['-t', 'deck.tpl'], cwd=str(work), env=self.env(work),
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
        deck = (work / 'deck.tpl').read_bytes()
        out = [d.replace(str(work).encode(), b'.').replace(str(self.home).encode(), b'$ECCE_HOME') for d in (deck, proc.stdout + proc.stderr)]
        return out[0], out[1], proc.returncode


# -- decks: every code's input, generated by both -------------------------------
def corpus():
    """The stored cases of tests/parsers: [(code, name, files, args)]."""
    codes = {'gauss16': 'Gaussian-16', 'nwchem': 'NWChem', 'orca': 'ORCA', 'ecceqm': 'ECCE-QM', 'cp2k': 'CP2K',
             'gromacs': 'GROMACS', 'qe': 'QuantumESPRESSO', 'xtb': 'xTB', 'mopac': 'MOPAC', 'crest': 'CREST',
             'mlp': 'MLP'}
    for path in sorted((REPO / 'tests/parsers/fixtures').glob('ai-*.json')):
        data = json.loads(path.read_text())
        blobs = data.get('blobs') if isinstance(data, dict) else None
        for case in data['cases'] if blobs is not None else data:
            code = codes.get(case.get('code') or path.stem[3:])
            if not code or 'files' not in case:
                continue       # Vina needs the built receptor splitter
            files = {k: base64.b64decode(blobs[v] if blobs is not None else v)
                     for k, v in case['files'].items() if not k.endswith('.tpl')}
            yield code, case['name'], files, None
            if code == 'Gaussian-16':
                yield 'Gaussian-09', case['name'], files, None
                yield 'Gaussian-03', case['name'], files, None


def from_stored():
    """The parameter files the editor writes for the stored calculations."""
    for top, meta, files in old_97.stored():
        code, structure = meta['application'], files.get('Parameters/chemsys.mvm')
        #  Its input names the pseudopotential files of this computer.
        if code == 'QuantumESPRESSO' and not os.path.isdir('/usr/share/espresso/pseudo'):
            continue
        if structure is None or code == 'Vina' or 'theory' not in meta or '/' not in meta['theory']:
            continue
        category, theory = meta['theory'].split('/', 1)
        spins = ['Singlet', 'Doublet', 'Triplet', 'Quartet', 'Quintet', 'Sextet', 'Septet']
        spin = meta.get('spinmultiplicity', 'Singlet')
        lines = ['title: ' + top.split('/')[-1], 'Category: ' + category, 'Theory: ' + theory,
                 'RunType: ' + meta.get('runtype', 'Energy'), 'Charge: 0', 'Symmetry: C1', 'NumFrozenOrbs: 0',
                 'ChemSys.Multiplicity: %d' % (spins.index(spin) + 1 if spin in spins else 1),
                 'BasisSet.Coordinates: Spherical']
        for line in (files.get('Parameters/SetupParams') or b'').decode('latin-1').split('\n'):
            part = line.split('|')
            if len(part) > 1:
                lines.append('%s: %s' % (part[0], part[1]))
        made = {'x.param': ('\n'.join(lines) + '\n').encode('latin-1'), 'x.frag': structure}
        name = re.search(rb'<Group Tag="[^"]*" Name="([^"]+)"', files.get('Parameters/BasisSet.ecce_basisset') or b'')
        #  As the editor hands it over for a set the code knows by name.
        form = {'ECCE-QM': b'basis %s\nend\n', 'ORCA': b'useRouteCard %s\n', 'Gaussian-16': b'useRouteCard %s\n'}
        if code in form:
            made['x.basis'] = form[code] % (name.group(1) if name else b'6-31G*')
        yield code, top, made, None


def arguments(files):
    base = next((n for n in files if n.endswith('.param')), 'x.param')[:-6]
    args = ['-p', '-f', '-n', base]
    return args + [flag for end, flag in (('.basis', '-b'), ('.esp', '-q'), ('.con', '-c')) if base + end in files]


def changed_lines(old, new):
    a, b = (collections.Counter(t.decode('latin-1').split('\n')) for t in (old, new))
    return ['-' + x for x in (a - b)] + ['+' + x for x in (b - a)]


def decks(old, new, work, args):
    jobs, count = [], collections.Counter()
    for case in corpus():
        count[case[0]] += 1
        if (count[case[0]] - 1) % args.every == 0:
            jobs.append(case)
    #  A calculation of a code 9.7.0 itself had retired cannot be generated by either.
    jobs += [case for case in from_stored() if '<InputGenerator>' in old.edml(case[0])]

    def both(job):
        number, (code, name, files, _none) = job
        out = []
        for side, version in (('old', old), ('new', new)):
            folder = work / ('%s-%05d' % (side, number))
            out.append(version.generate(code, files, arguments(files), folder))
            shutil.rmtree(str(folder))
        return code, name, out
    good, differ, used = collections.Counter(), collections.defaultdict(list), set()
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for code, name, (a, b) in pool.map(both, enumerate(jobs)):
            lines = changed_lines(a[0], b[0])
            lines += ['message ' + x for x in changed_lines(a[1], b[1])]
            if a[2] and b[2]:
                #  Neither writes an input: only the message counts.
                lines = ['message ' + x for x in changed_lines(a[1], b[1])]
            if a[2] != b[2]:
                lines.append('exit %d -> %d' % (a[2], b[2]))
            if a[0] != b[0] and not lines and not b[2]:
                lines = ['the same lines in another order']
            if code == PRINT_BASIS[0]:
                kept = without_print_basis(lines)
                if kept != lines:
                    used.add(PRINT_BASIS)
                    lines = kept
            for line in list(lines):
                for rule in INTENDED:
                    if rule[0] == code and re.search(rule[1], line):
                        used.add(rule)
                        lines.remove(line)
                        break
            #  A stored calculation that neither side can write tests nothing.
            #  (A QST run needs the files of its two ends, which the editor adds.)
            if name.startswith('data/') and b'QST' not in b[1] and (b[2] != 0 or re.search(rb'^##\w+##$', b[0], re.M)):
                lines.append('no input: %r' % b[1][-200:])
            if not lines:
                good[code] += 1
                continue
            differ[code].append((name, lines))
            if args.show:
                folder = Path(args.show) / code
                folder.mkdir(parents=True, exist_ok=True)
                for side, r in (('old', a), ('new', b)):
                    (folder / ('%s.%s' % (re.sub(r'\W+', '_', name)[-80:], side))).write_bytes(r[0] + b'\n--\n' + r[1])
    for code in sorted(set(good) | set(differ)):
        kinds = collections.Counter(line for _n, lines in differ[code] for line in lines)
        check(not differ[code], '%s: %d inputs are byte for byte those of 9.7.0' % (code, good[code]),
              '%d differ, first %s; lines: %s' % (len(differ[code]), [n for n, _l in differ[code][:3]],
                                                  kinds.most_common(12)))
    if args.every == 1:
        rules = set(INTENDED) | {PRINT_BASIS}
        check(used == rules, 'every intended difference still occurs', rules - used)


# -- scripts: the job scripts, the code's own step taken from its pack ------------
def scripts(old, new, work, args):
    sys.path.insert(0, str(REPO / 'tests' / 'parsers'))
    import gensub_parity_test as parity
    jobs, count = [], collections.Counter()
    for case in parity.cases():
        code = re.search(rb'^-c (\S+)', case['params'], re.M)
        code = code.group(1).decode() if code else '?'
        count[code, case['stage']] += 1
        if (count[code, case['stage']] - 1) % max(1, args.every // 4) == 0:
            jobs.append((code, case))
    #  A machine the user registered: its paths are in ~/.ECCE/CONFIG.<machine>.
    first = {}
    for code, case in jobs:
        #  The status cases lack the files some codes need.
        if not case['name'].startswith('status-'):
            first.setdefault(code, case)
    for code in sorted(set(first) & (set(old_97.CODES) | {'Gaussian-09', 'Gaussian-03'}) - {'ECCE-QM'}):
        path = "/opt/my codes/%s/bin/exe" % code
        jobs.append((code, dict(first[code], name=code + '-registered', files=dict(
            first[code]['files'], **{'user/.ECCE/CONFIG.host': ('%s: %s\n' % (code, path)).encode()}))))
    #  What is better on purpose is declared there, once, against the older Perl
    #  program: 9.7.0 has a part of it already.
    declared, none = parity.DIVERGENCES, str(work / 'none')
    good, differ = collections.Counter(), collections.defaultdict(list)

    def both(job):
        number, (_code, case) = job
        out = []
        for side, version in (('old', old), ('new', new)):
            env = dict(case['env'], ECCE_PACK_DIRS=os.pathsep.join((none, none, str(version.packs))))
            folder = work / ('%s-%05d' % (side, number))
            out.append(parity.run(dict(case, env=env), version.home / 'scripts/gensub', folder))
            shutil.rmtree(str(folder))
        return out
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for (code, case), (a, b) in zip(jobs, pool.map(both, enumerate(jobs))):
            text = b''.join(base64.b64decode(d) for d in [a['stderr']] + [f[0] for f in a['files'].values()])
            parity.DIVERGENCES = [d for d in declared if d[2] not in text]
            a = parity.diverged(case, a, set())
            if case['name'].endswith('-registered') and b'/opt/my codes/' not in text:
                check(False, code + ': the path of the user is in the job script', case['name'])
            if a == b:
                good[code] += 1
                continue
            lines = ['exit %s -> %s' % (a['rc'], b['rc'])] if a['rc'] != b['rc'] else []
            lines += changed_lines(base64.b64decode(a['stderr']), base64.b64decode(b['stderr']))
            for name in sorted(set(a['files']) | set(b['files'])):
                lines += changed_lines(*(base64.b64decode(r['files'].get(name, [''])[0]) for r in (a, b)))
            differ[code].append((case['name'], lines or ['mode, order or the set of files']))
    for code in sorted(set(good) | set(differ)):
        kinds = collections.Counter(line for _n, lines in differ[code] for line in lines)
        check(not differ[code], '%s: %d job scripts are those of 9.7.0' % (code, good[code]),
              '%d differ, first %s; lines: %s' % (len(differ[code]), [n for n, _l in differ[code][:3]],
                                                  kinds.most_common(12)))


# -- types: what stored calculations name is still there ---------------------------
def resource_types(version, name):
    """{type: (code, menu entry, .edml, icon)}, {code: list entries}, codes with a
    row in Preferences > Codes."""
    texts = [(version.home / 'data/client/config' / name).read_text(encoding='utf-8')]
    texts += [p.read_text(encoding='utf-8') for p in sorted(version.packs.glob('*/config/*.xml'))]
    types, places, rows = {}, collections.defaultdict(set), set()
    for block in re.findall(r'<ResourceType\b.*?</ResourceType>', '\n'.join(
            re.sub(r'<!--.*?-->', '', t, flags=re.S) for t in texts), re.S):
        def one(pattern):
            found = re.search(pattern, block)
            return found.group(1) if found else ''
        code = one(r'applicationType="([^"]*)"')
        types[one(r'\bname="([^"]+)"')] = (code, one(r'<MenuItem>([^<]*)'), one(r'<DescriptorFile>([^<]*)'),
                                         one(r'<Normal>([^<]*)'))
        places[code] |= set(re.findall(r'<ListPlace list="([^"]+)"', block))
        if '<CodeEntry' in block and 'noPreferences' not in block:
            rows.add(code)
    return types, places, rows


def property_keys(version):
    found = set()
    for path in [version.home / 'data/client/config/properties'] + sorted(version.packs.glob('*/properties/properties')):
        for line in path.read_text(encoding='latin-1').split('\n'):
            if line and not line.startswith('#'):
                found |= set([f for f in line.split('\t') if f][2:3])
    return found


def types(old, new, work, args):
    for name in ('ResourceDescriptor.xml', 'ResourceDescriptorRxn.xml'):
        before, after = resource_types(old, name)[0], resource_types(new, name)[0]
        lost = {k: (v, after.get(k)) for k, v in before.items() if after.get(k) != v}
        check(len(before) > 25 and not lost, '%s: the types of 9.7.0 keep code, menu entry and icon' % name, lost)
    _types, places, rows = resource_types(new, 'ResourceDescriptorRxn.xml')
    check(set(old_97.CODES) <= rows, 'Preferences > Codes has every code of 9.7.0', set(old_97.CODES) - rows)
    #  A choice made in 9.7.0 does not say which codes it was made from; the
    #  program takes those with a place of their own (CodeChoice::shownCodes).
    #  With one for a new code, that code counts as unticked by the user.
    asked = {c for c in rows if 'preferences' in places[c]}
    check(asked == set(old_97.CODES), 'and only those count as chosen or unticked in 9.7.0', asked ^ set(old_97.CODES))

    lost = property_keys(old) - property_keys(new)
    check(len(property_keys(old)) > 100 and not lost, 'every property of 9.7.0 is known', lost)
    known = property_keys(new)
    codes, missing, unknown = set(), {}, {}
    for top, meta, files in old_97.stored():
        code = meta['application']
        if old.edml(code):
            codes.add(code)
        keys = {f.split('/')[1] for f in files if f.startswith('Props/')} - {'.ecce-meta'}
        if keys - known:
            unknown[top] = sorted(keys - known)
    check(not unknown, 'every stored property is known', unknown)
    codes |= set(old_97.CODES) | {'Gaussian-09', 'Gaussian-03'}
    for code in sorted(codes):
        for tag in ('InputGenerator', 'Template', 'ParseSpecification', 'Importer'):
            want = re.findall(r'<%s>\s*([^<\s]+)' % tag, old.edml(code))
            have = re.findall(r'<%s>\s*([^<\s]+)' % tag, new.edml(code))
            if want != have or not all(new.file('parsers', f).exists() for f in have):
                missing.setdefault(code, []).append((tag, want, have))
    check(not missing, 'each code (%s) has its files, under the names of 9.7.0' % ', '.join(sorted(codes)), missing)
    #  The editor replaces a run type or theory its list lacks by another one.
    gone, found = {}, 0
    for code in sorted(codes):
        kinds = [{(c, t, r) for c, t, inside in re.findall(
            r'<Theory\s+category="([^"]+)"\s+name="([^"]+)"[^>]*>(.*?)</Theory>', v.edml(code), re.S)
                  for r in [''] + re.findall(r'<runtype[^>]*>\s*([^<]+?)\s*</runtype>', inside)} for v in (old, new)]
        found = found + 1 if kinds[0] else found
        if kinds[0] - kinds[1]:
            gone[code] = kinds[0] - kinds[1]
    check(found > 10 and not gone, 'every theory and run type of 9.7.0 is still offered', gone)
    #  Which result scripts a parse of an old output runs.
    gone = {}
    for code in sorted(codes):
        for desc in re.findall(r'[\w.-]+\.desc', old.edml(code)):
            keys = [{k for row in re.findall(r'^\[.*\]', v.file('parsers', desc).read_text(encoding='latin-1'), re.M)
                     for k in re.findall(r'\[(\w+)\]', row)} for v in (old, new)]
            if not keys[0]:
                gone[code] = 'no result named in ' + desc
            if keys[0] - keys[1]:
                gone[code] = keys[0] - keys[1]
    check(not gone, 'an output read again gives the results it gave', gone)


def main():
    parts = collections.OrderedDict((('types', types), ('decks', decks), ('scripts', scripts)))
    ap = argparse.ArgumentParser()
    ap.add_argument('parts', nargs='*')
    ap.add_argument('--every', type=int, default=20)
    ap.add_argument('--jobs', type=int, default=2)
    ap.add_argument('--show')
    args = ap.parse_args()
    if os.name == 'nt':
        print('SKIP: POSIX paths and shebangs')
        return 77
    if not old_97.available():
        print('SKIP: the commit of 9.7.0 is not in this clone')
        return 77
    with tempfile.TemporaryDirectory(prefix='ecce-upgrade-97-') as tmp:
        tmp = Path(tmp)
        old, new = Version(old_97.home(tmp / 'old')), Version(old_97.new_home(tmp / 'new'))
        for name in args.parts or parts:
            (tmp / name).mkdir()
            parts[name](old, new, tmp / name, args)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
