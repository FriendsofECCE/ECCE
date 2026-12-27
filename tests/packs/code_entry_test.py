#!/usr/bin/env python3
"""What ECCE's lists say about a code comes from its <CodeEntry> (#475): the
label, short label, colour, text and state are what they were when they stood
in C++, a code without the element gets its name, and no C++ table is back.
usage: code_entry_test.py --program CODEENTRYTEST"""
import argparse
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
CONFIG = REPO / 'data/client/config'
GREY = '#868e96'

# type: (workflow button, row in Preferences > Codes, name in window titles)
WANT = {
    'xtb_es': ('xtb #7a4fa3', 'xTB|Fast semi-empirical tight-binding energies, geometries and '
               'frequencies.|', 'xTB'),
    'crest_es': ('CREST #5a3f8f', 'CREST|Conformer and rotamer search with xTB.|', 'CREST'),
    'vina_es': ('Vina #0f7c7c', 'AutoDock Vina|Protein-ligand docking.|experimental', 'Vina'),
    'orca_es': ('ORCA #1f6fb2', 'ORCA|DFT, wavefunction methods and spectroscopy.|', 'ORCA'),
    'ecceqm_es': ('ECCE-QM #2b8a3e', 'ECCE-QM|Built-in quantum chemistry engine; nothing to '
                  'install.|', 'ECCE-QM'),
    'gaussian16_es': ('G16 #b35c00', 'Gaussian 16|Molecular quantum chemistry: optimisations, '
                      'scans, transition states, IRC.|', 'Gaussian-16'),
    'cp2k_es': ('CP2K #8a1c1c', 'CP2K|Periodic DFT and ab initio MD for solids and surfaces.|', 'CP2K'),
    'qe_es': ('QE #5c6b73', 'Quantum ESPRESSO|Plane-wave periodic DFT.|experimental',
              'QuantumESPRESSO'),
    'mlp_es': ('MLP #3a7d5e', 'MLP (MACE)|Machine-learned potential energies and forces.|'
               'experimental', 'MLP (MACE)'),
    'nwchem_es': ('NWChem #9c36b5', 'NWChem|Molecular and periodic quantum chemistry.|experimental',
                  'NWChem'),
    'mopac_es': ('MOPAC #a66a00', 'MOPAC|Semi-empirical molecular orbital methods.|experimental',
                 'MOPAC'),
    'gromacs_md_study': ('-', 'GROMACS|Classical molecular dynamics of liquids, solids and '
                         'biomolecules.|', 'GROMACS'),
    # A run from files is a workflow step, not a row of its own in Preferences.
    'gromacs_md_run': ('GROMACS ' + GREY, '-', 'GROMACS'),
    # New with the element: LAMMPS had neither; ECCE-MD and -PW have no old place in Preferences.
    'lammps_es': ('LAMMPS #c2185b', 'LAMMPS|Classical and reactive molecular dynamics and '
                  'minimisation with many force fields.|experimental', 'LAMMPS'),
    'psi4_es': ('Psi4 #2f6f5e', 'Psi4|Interaction energies split into their parts (SAPT); HF, DFT and MP2.|',
                'Psi4'),
    'openmolcas_es': ('OpenMolcas #5b4a8a', 'OpenMolcas|CASSCF and CASPT2 for molecules one configuration cannot '
                      'describe: excited states, bonds breaking.|', 'OpenMolcas'),
    'eccemd_es': ('ECCE-MD #0b7285', 'ECCE-MD|Built-in molecular dynamics for teaching: noble gases, '
                  'water, salt, small molecules; nothing to install.|', 'ECCE-MD'),
    'eccese_es': ('ECCE-SE #8a4b08', 'ECCE-SE|Built-in GFN2-xTB: fast energies, geometries and frequencies '
                  'of molecules, H to Rn; nothing to install.|', 'ECCE-SE'),
    'eccepw_es': ('ECCE-PW #5c940d', 'ECCE-PW|Built-in plane-wave DFT for teaching: crystals of a few '
                  'atoms; nothing to install.|', 'ECCE-PW'),
}
KEYS = {'label', 'short', 'title', 'colour', 'state', 'text', 'noWorkflow', 'noPreferences', 'mdTrajectory'}
failures = []


def check(what, got, want):
    if got == want:
        print('ok   ' + what)
    else:
        failures.append(what)
        print('FAIL %s\n  got  %s\n  want %s' % (what, got, want))


def shown(program, types):
    """{type: facts} as ECCE reads them, for the types in a list."""
    lines = []
    for t in types:
        entry = t.find('CodeEntry')
        keys = {} if entry is None else entry.attrib
        check(t.get('name') + ': known keys', sorted(set(keys) - KEYS), [])
        lines.append('\t'.join([t.get('name'), t.get('applicationType'), t.get('contentType'),
                                '0' if entry is None else '1'] +
                               ['%s=%s' % kv for kv in keys.items()]))
    out = subprocess.run([program], input='\n'.join(lines) + '\n', text=True,
                         stdout=subprocess.PIPE, check=True).stdout
    rows = [line.split('\t') for line in out.splitlines()]
    return {r[0]: tuple(r[1:]) for r in rows if r[1:3] != ['-', '-'] or r[0] in WANT}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--program', required=True)
    program = parser.parse_args().program

    apart = sorted(REPO.glob('packs/*/resource.xml'))
    for name in ('ResourceDescriptor.xml', 'ResourceDescriptorRxn.xml'):
        types = [t for f in [CONFIG / name] + apart for t in ET.parse(str(f)).getroot().iter('ResourceType')
                 if t.get('applicationType') and
                 any(p.get('name') == 'project' for p in t.iter('ContainedByResource'))]
        check(name + ': what the lists say', shown(program, types), WANT)

    bare = ET.Element('ResourceType', name='own_es', applicationType='OwnCode',
                      contentType='ecceCalculation')
    check('a code without the element', shown(program, [bare]),
          {'own_es': ('OwnCode ' + GREY, 'OwnCode||', 'OwnCode')})
    ET.SubElement(bare, 'CodeEntry', colour='red', noPreferences='a test')
    check('a colour that is none, no row', shown(program, [bare]),
          {'own_es': ('OwnCode ' + GREY, '-', 'OwnCode')})

    # A colour or a text of the lists in C++ would be a second copy.
    facts = {w[1].split('|')[1] for w in WANT.values() if '|' in w[1]}
    facts |= {w[1].split('|')[0] for w in WANT.values() if ' ' in w[1].split('|')[0]}
    # Register Machines looks for this text in the program's own output.
    facts.discard('AutoDock Vina')
    colours = [r'0x%s,\s*0x%s,\s*0x%s' % (c[1:3], c[3:5], c[5:7])
               for c in (w[0].split()[-1] for w in WANT.values()) if c != '-']
    table = re.compile('|'.join(['"%s"' % re.escape(f) for f in sorted(facts)] + colours))
    hits = [str(f.relative_to(REPO)) for d in ('src', 'include') for f in sorted((REPO / d).rglob('*.[CH]'))
            if table.search(re.sub(r'//.*', '', f.read_text(encoding='latin-1')))]
    check('no C++ file repeats them', hits, [])

    print('%d failed' % len(failures))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
