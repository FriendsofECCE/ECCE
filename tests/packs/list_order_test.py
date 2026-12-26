#!/usr/bin/env python3
"""The order of the codes in ECCE's lists comes from the <ListPlace> entries of
their resource types (#475): it is what it was when the names stood in C++,
with MOPAC built in or as a pack, and LAMMPS stands with GROMACS.
usage: list_order_test.py --program LISTORDERTEST"""
import argparse
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tools/packs'))
import build_pack  # noqa: E402

CONFIG = REPO / 'data/client/config'
FILES = ('ResourceDescriptor.xml', 'ResourceDescriptorRxn.xml')

# The order before #475 moved it out of C++; "|" is a separator or heading.
NEW = ('project workflow | ecceqm_es gaussian16_es nwchem_es orca_es | '
       'eccese_es crest_es mopac_es xtb_es | eccepw_es cp2k_es qe_es | '
       'eccemd_es gromacs_md_study gromacs_md_run nwchem_md_study | mlp_es vina_es')
EDITOR = ('ecceqm_es gaussian16_es orca_es nwchem_es | '
          'eccese_es mopac_es xtb_es crest_es vina_es | eccepw_es qe_es cp2k_es mlp_es | eccemd_es')
WORKFLOW = ('eccese_es xtb_es crest_es vina_es orca_es ecceqm_es gaussian16_es cp2k_es '
            'eccepw_es qe_es mlp_es nwchem_es mopac_es eccemd_es gromacs_md_run')
PREFERENCES = ('ecceqm_es orca_es gaussian16_es xtb_es crest_es '
               'gromacs_md_study cp2k_es nwchem_es mopac_es qe_es mlp_es vina_es | '
               'eccepw_es | eccemd_es')
# Every list a user sees with LAMMPS installed; last in Workflows (a step like the others)
# and Preferences.
NEW_LAMMPS = NEW.replace('gromacs_md_run', 'gromacs_md_run lammps_es')
EDITOR_LAMMPS = EDITOR + ' lammps_es'
WORKFLOW_LAMMPS = WORKFLOW + ' lammps_es'
PREFERENCES_LAMMPS = PREFERENCES + ' lammps_es'

failures = []


def check(what, got, want):
    if got == want:
        print('ok   ' + what)
    else:
        failures.append(what)
        print('FAIL %s\n  got  %s\n  want %s' % (what, got, want))


def types(root):
    return {t.get('name'): t for t in root.iter('ResourceType')}


def places(element):
    return [(p.get('list', ''), p.get('group', ''), p.get('order', ''))
            for p in element.iter('ListPlace')]


def order(program, name, members, have):
    lines = []
    for m in members:
        entries = places(have[m]) if m in have else []
        lines += [';'.join((m,) + e) for e in entries] or [m]
    return subprocess.run([program, name], input='\n'.join(lines) + '\n', text=True,
                          stdout=subprocess.PIPE, check=True).stdout.strip()


def merged(path, fragments):
    """The types and the project's members, packs last as ResourceDescriptor.C adds them."""
    have = types(ET.parse(str(path)).getroot())
    members = [c.get('name') for c in have['project'].iter('ContainsResource')]
    for text in fragments:
        for name, block in types(ET.fromstring(text)).items():
            have[name] = block
            if any(p.get('name') == 'project' for p in block.iter('ContainedByResource')):
                members.append(name)
    return have, members


def editor(program, have):
    # The code bar takes the codes with an .edml; any order will do.
    codes = sorted(n for n, t in have.items()
                   if t.get('contentType') == 'ecceCalculation' and
                   (REPO / 'data/client/cap' / (t.get('applicationType') + '.edml')).is_file())
    return order(program, 'editor', reversed(codes), have)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--program', required=True)
    program = parser.parse_args().program

    mopac = build_pack.read_spec(REPO / 'packs/MOPAC/pack.txt')
    lammps = build_pack.read_spec(REPO / 'packs/LAMMPS/pack.txt')
    psi4 = build_pack.read_spec(REPO / 'packs/Psi4/pack.txt')
    fragment = {s['pack']: build_pack.fragment(s) for s in (mopac, lammps, psi4)}
    # Codes whose block has left the two descriptors; every install has them.
    moved = [build_pack.fragment(s) for s in map(build_pack.read_spec, sorted(REPO.glob('packs/*/pack.txt')))
             if (s['folder'] / 'resource.xml').exists() and not s['pack_only']]

    both = [{n: places(t) for n, t in types(ET.parse(str(CONFIG / f)).getroot()).items()
             if places(t)} for f in FILES]
    check('the two descriptors give the same places', both[0], both[1])

    with tempfile.TemporaryDirectory(dir=str(Path(program).resolve().parent)) as tmp:
        build_pack.descriptors([mopac], tmp)
        for f in FILES:
            cases = (
                ('MOPAC built in', CONFIG / f, [], NEW, EDITOR),
                ('MOPAC a pack', Path(tmp) / f, [fragment['MOPAC']], NEW, EDITOR),
                ('LAMMPS and MOPAC packs', Path(tmp) / f,
                 [fragment['LAMMPS'], fragment['MOPAC']], NEW_LAMMPS, EDITOR_LAMMPS),
            )
            for what, path, packs, new, bar in cases:
                have, members = merged(path, moved + packs)
                what = '%s, %s: ' % (f, what)
                step, row = ((WORKFLOW_LAMMPS, PREFERENCES_LAMMPS) if 'lammps_es' in have
                             else (WORKFLOW, PREFERENCES))
                check(what + 'New', order(program, 'new', members, have), new)
                check(what + 'editor', editor(program, have), bar)
                check(what + 'Workflows',
                      order(program, 'workflow', sorted(step.replace('|', '').split()), have), step)
                check(what + 'Preferences',
                      order(program, 'preferences', sorted(row.replace('|', '').split()), have), row)

    # A user's own pack: with a number, with a group alone, with nothing.
    def own(entry):
        return re.sub(rb'<ListPlace[^>]*/>', entry, fragment['LAMMPS'])
    for what, entry, want in (
            ('number', b'<ListPlace group="solids" order="15"/>',
             NEW.replace('cp2k_es', 'cp2k_es lammps_es')),
            ('group alone', b'<ListPlace group="solids"/>', NEW.replace('qe_es', 'qe_es lammps_es')),
            ('no key', b'', NEW.replace('orca_es', 'orca_es lammps_es'))):
        have, members = merged(CONFIG / FILES[1], moved + [own(entry)])
        check('a pack with ' + what, order(program, 'new', members, have), want)

    # Psi4 (#1052): after the other codes, before the built-in PW and MD in Preferences.
    have, members = merged(CONFIG / FILES[0], moved + [fragment['Psi4']])
    for name, codes, want in (
            ('new', members, NEW.replace('orca_es', 'orca_es psi4_es')),
            ('workflow', sorted(WORKFLOW.split() + ['psi4_es']), WORKFLOW + ' | psi4_es'),
            ('preferences', sorted(PREFERENCES.replace('|', '').split() + ['psi4_es']),
             PREFERENCES.replace('vina_es |', 'vina_es | psi4_es |'))):
        check('Psi4 pack: ' + name, order(program, name, codes, have), want)

    print('%d failed' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
