#!/usr/bin/env python3
"""Every property block a parser fixture produces has the size its class needs.

    tests/parsers/propsize_test.py [-v]

PropertyInterpreter::processSize() refuses a block whose "size:" line has
fewer numbers than the property's class has dimensions (3 for PropTSVecTable,
PropTSTable and PropVecTable, 2 for PropTable and PropTSVecVector, 1 for the
vectors), and eccejobstore drops a key the property table does not know. The
job ends normally either way and the calculation just lacks the property, so a
fixture test that reads only the numbers passes (Psi4's GEOMTRACE, #1052).

This replays every shipped fixture output through its .desc, as
eccejobmonitor does (eccejobmonitor_sim), runs the real parse scripts under
the runtypes the parser cases use (or three common ones), and checks every
emitted block against the class the property table gives its key
(data/client/config/properties, then the packs' tables, as PropFactory reads
them). A value count that differs from the size's product is reported, not
failed: the interpreter stores it as it is.
"""
import os
import re
import sys
import tempfile
import shutil
from collections import defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import cases as CASEDEFS                                          # noqa: E402
from eccejobmonitor_sim import read_desc, replay, run_parser, parse_parser_output  # noqa: E402

SCRIPTS = os.path.join(REPO, 'scripts', 'parsers')
FIXTURES = os.path.join(HERE, 'fixtures')
# As processSize counts them; any other class needs none.
WANTED = {'PropVector': 1, 'PropVecString': 1, 'PropTSVector': 1, 'PropTSVecString': 1,
          'PropTSVecVector': 2, 'PropTable': 2,
          'PropTSTable': 3, 'PropTSVecTable': 3, 'PropVecTable': 3}
# Runtypes for a fixture no parser case describes; some scripts emit only for one.
VARIANTS = [('.', 'Energy', 'SCF', 'RHF', '0'), ('.', 'Geometry', 'DFT', 'UHF', '1'),
            ('.', 'GeoVib', 'SCF', 'RHF', '0')]
SKIP_SUFFIX = ('.json', '.md', '.in', '.inp', '.psi4in', '.tpl', '.frag', '.gbs', '.xml',
               '.sh', '.py', '.data', '.mol2', '.pdb', '.xyz', '.param', '.crestin')


def classes():
    """key -> class, the install's table first, then the packs in order (PropFactory::initialize)."""
    found = {}
    tables = [os.path.join(REPO, 'data/client/config/properties')]
    tables += sorted(os.path.join(REPO, 'packs', p, 'properties/properties')
                     for p in os.listdir(os.path.join(REPO, 'packs')))
    for path in tables:
        if not os.path.exists(path):
            continue
        for line in open(path, encoding='utf-8'):
            if line.startswith('#'):
                continue
            cols = [c for c in line.rstrip('\n').split('\t') if c]
            if len(cols) >= 5:
                found.setdefault(cols[2], cols[4].split('<')[0])
    return found


def fixture_sets():
    """(label, desc path, script dir, [(fixture, parse_args variants)])."""
    case_args = defaultdict(list)
    for case in CASEDEFS.CASES:
        args = tuple(case.get('parse_args') or VARIANTS[0])
        key = (case['desc'], os.path.join(FIXTURES, case['fixture']))
        if args not in case_args[key]:
            case_args[key].append(args)

    def files(directory, pattern=None):
        out = []
        for root, _dirs, names in os.walk(directory):
            for n in sorted(names):
                if n.endswith(SKIP_SUFFIX) or n.startswith('.') or n == 'README':
                    continue
                if pattern and not re.search(pattern, n):
                    continue
                out.append(os.path.join(root, n))
        return sorted(out)

    # fixture directory (or file pattern in it) -> the .desc that reads it
    plan = [('cp2k.desc', 'cp2k', None), ('ecceqm.desc', 'ecceqm', None),
            ('ecceqm.desc', 'bondorders', None),
            ('gaussian-03.desc', 'gaussian-03', None), ('gaussian-09.desc', 'gaussian-09', None),
            ('gaussian-16.desc', 'gaussian-16', None), ('gaussian-16.desc', 'chiroptical', r'^g16_'),
            ('orca.desc', 'orca', None), ('orca.desc', 'chiroptical', r'^orca_'),
            ('gromacs.desc', 'gromacs', None), ('mopac.desc', 'mopac', None),
            ('nwchem.desc', 'nwchem', None), ('qe.desc', 'qe', None), ('xtb.desc', 'xtb', None),
            ('crest.desc', 'crest_mlp', r'^crest'), ('mlp.desc', 'crest_mlp', r'^mlp'),
            ('ecceimport0.1.desc', 'ecceimport', None), ('ecceimport0.2.desc', 'ecceimport', None),
            ('eccepw.desc', os.path.join(REPO, 'tests', 'pw', 'ecce_golden'), r'\.epwout$')]
    sets = []
    for desc, sub, pattern in plan:
        todo = [(f, case_args.get((desc, f)) or VARIANTS) for f in files(os.path.join(FIXTURES, sub), pattern)]
        sets.append((desc, os.path.join(SCRIPTS, desc), SCRIPTS, todo))
    # Cases whose fixture lies outside the directories above
    planned = {(s[0], f) for s in sets for f, _a in s[3]}
    for (desc, f), args in sorted(case_args.items()):
        if (desc, f) not in planned and os.path.exists(f):
            sets.append((desc, os.path.join(SCRIPTS, desc), SCRIPTS, [(f, args)]))
    # Code packs with their own .desc: fixtures in tests/packs/<pack, lower case>
    for pack in sorted(os.listdir(os.path.join(REPO, 'packs'))):
        pdir = os.path.join(REPO, 'packs', pack, 'parsers')
        data = os.path.join(REPO, 'tests', 'packs', pack.lower())
        if not os.path.isdir(pdir) or not os.path.isdir(data):
            continue
        for desc in sorted(d for d in os.listdir(pdir) if d.endswith('.desc')):
            sets.append(('%s/%s' % (pack, desc), os.path.join(pdir, desc), pdir,
                         [(f, VARIANTS) for f in files(data)]))
    # LAMMPS examples: their logs are what lammps.desc reads
    lmp = os.path.join(REPO, 'packs', 'LAMMPS', 'examples')
    if os.path.isdir(lmp):
        sets.append(('lammps.desc', os.path.join(SCRIPTS, 'lammps.desc'), SCRIPTS,
                     [(f, VARIANTS) for f in files(lmp, r'(^log|\.log$|\.out$)')]))
    return sets


def check_record(rec, cls):
    """A problem string, or None; second value a count note, or None."""
    key = rec['key']
    if cls is None:
        return 'UNKNOWN key (not in any property table; eccejobstore drops it)', None
    sec = rec['sections']
    if 'size' not in sec:
        return 'NO size: section', None
    dims = ' '.join(sec['size']).split()
    wanted = WANTED.get(cls, 0)
    if len(dims) < wanted:
        return ('size "%s" has %d number(s); %s needs %d (processSize refuses it)'
                % (' '.join(dims), len(dims), cls, wanted)), None
    note = None
    if wanted and 'String' not in cls and cls != 'PropVecTable' and 'values' in sec:
        try:
            expect = 1
            for d in dims[:wanted]:
                expect *= int(d)
            got = len(' '.join(sec['values']).split())
            if got != expect:
                note = 'size "%s" (%s) but %d values' % (' '.join(dims), cls, got)
        except ValueError:
            note = 'size "%s" is not numeric' % ' '.join(dims)
    return None, note


def main():
    verbose = '-v' in sys.argv
    table = classes()
    problems = defaultdict(set)   # (desc, key, script, problem) -> fixtures
    notes = defaultdict(set)
    nblocks = 0
    nfiles = 0
    for label, desc_path, script_dir, todo in fixture_sets():
        if not os.path.exists(desc_path):
            print('FAIL  %s: no such .desc' % label)
            problems[(label, '-', '-', 'missing .desc')].add('-')
            continue
        desc = read_desc(desc_path)
        for fixture, variants in todo:
            try:
                result = replay(desc, fixture, record_ambiguity=False, errors='surrogateescape')
            except Exception as exc:                 # binary or odd file: nothing a monitor would send
                if verbose:
                    print('skip  %s %s: %s' % (label, fixture, exc))
                continue
            entries = list(desc.live_entries())
            # first two and last block of each type: a script writes every frame the same way
            ordered = []
            for i, e in enumerate(entries):
                blocks = result.delivered_for(e)
                keep = blocks[:2] + blocks[-1:] if len(blocks) > 3 else blocks
                last = e.rules.get('frequency') == 'last'
                ordered += [((1 if last else 0), b.begin_line, i, e, b) for b in keep]
            if not ordered:
                continue
            nfiles += 1
            ordered.sort(key=lambda t: t[:3])
            rel = os.path.relpath(fixture, REPO)
            for args in variants:
                work = tempfile.mkdtemp(prefix='ecce-propsize-')
                try:
                    for _l, _b, _i, entry, block in ordered:
                        try:
                            out, _err, _rc = run_parser(script_dir, entry, block, args, workdir=work)
                        except FileNotFoundError as exc:
                            problems[(label, entry.type, '-', 'missing script %s' % exc)].add(rel)
                            continue
                        for rec in parse_parser_output(out):
                            nblocks += 1
                            bad, note = check_record(rec, table.get(rec['key']))
                            where = (label, rec['key'], entry.client_script)
                            if bad:
                                problems[where + (bad,)].add('%s [%s]' % (rel, args[1]))
                            if note:
                                notes[where + (note,)].add('%s [%s]' % (rel, args[1]))
                finally:
                    shutil.rmtree(work, True)
    print('%d fixture files, %d emitted blocks checked' % (nfiles, nblocks))
    for (label, key, script, why), where in sorted(notes.items()):
        print('note  %s %s (%s): %s -- e.g. %s' % (label, key, script, why, sorted(where)[0]))
    for (label, key, script, why), where in sorted(problems.items()):
        print('FAIL  %s %s (%s): %s -- %d fixture run(s), e.g. %s'
              % (label, key, script, why, len(where), sorted(where)[0]))
    print('PASS' if not problems else 'FAILED: %d mismatch(es)' % len(problems))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
