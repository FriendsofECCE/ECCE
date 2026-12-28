#!/usr/bin/env python3
"""A new broken chain (ask, write, read, show) fails; the known ones have a reason (#125)."""

import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(REPO, 'tools', 'verify'))
import capability_matrix as cm

OLD_KEY = 'an old name of the setting, still read so that saved calculations keep it'
RATES = 'panels of the old rate-constant program (POLYRATE); no registered code fills them'
ELECTRONS = 'only the count of active electrons; the output file has it'

# (kind, code, what): why it is left.  Remove an entry when the gap is closed.
KNOWN = {
    ('want', 'Gaussian-16', 'ES.Runtype.Vibration.VibRot'):
        'the vibration-rotation constants are in the output file only; no property holds them',
    ('panel', 'Gaussian-16', 'ESPDIM'): 'the potential on a grid has no viewer; surfaces are made by ECCE',
    ('panel', 'Gaussian-16', 'ESPVEC'): 'see ESPDIM',
    ('offer', 'Gaussian-16', 'ES.Theory.AIM.AIM'):
        'the dialog\'s "Do AIM CP" is written another way (ES.Theory.UseAIM)',
    ('offer', 'Gaussian-16', 'ES.Theory.AIM.UseAIM'): 'see ES.Theory.AIM.AIM',
    ('offer', 'Gaussian-16', 'ES.Theory.DFT.UseGD3BJ'): OLD_KEY,
    ('offer', 'ORCA', 'ES.Theory.SCF.UseSymmetry'): OLD_KEY,
    ('panel', 'ECCE-QM', 'SCANBSSE'):
        'the scan panel draws the raw and the corrected curve; the BSSE is their difference',
    ('panel', 'ORCA', 'SCANBSSE'): 'as for ECCE-QM',
    ('runtype', 'MLP', 'Vibration: EGIBBS'):
        'the program gives the frequencies only; most of its structures are crystals',
    ('panel', 'NWChem', 'NALPHAE'): ELECTRONS,
    ('panel', 'NWChem', 'NBETAE'): ELECTRONS,
    ('panel', 'NWChem', 'TGRADCPVEC'):
        'forces of a Car-Parrinello run, kept under a key of their own that no panel lists',
    ('runtype', 'MOPAC', 'Vibration: EGIBBS'):
        'on purpose: MOPAC has no absolute energy, see mopac.thermo; the Energies panel has the rest',
    ('runtype', 'MOPAC', 'GeoVib: EGIBBS'): 'as for Vibration',
    ('runtype', 'ECCE-PW', 'Vibration: EGIBBS'):
        'frequencies at the zone centre only; a crystal needs the whole phonon band for its free energy',
    ('runtype', 'ECCE-PW', 'GeoVib: EGIBBS'): 'as for Vibration',
    ('empty', '-', 'Energy Gradient Norm Vector'): 'no code prints a norm per atom',
    ('empty', '-', 'Forward Rate Constant'): RATES,
    ('empty', '-', 'Reverse Rate Constant'): RATES,
    ('empty', '-', 'Equilibrium Constant'): RATES,
    ('empty', '-', 'Equilibrium Constant Plot'): RATES,
}


def found():
    findings, counts = cm.audit()[:2]
    return {f[:3]: f[3] for f in findings}, counts


def with_change(filename, old, new):
    """The findings if this file read differently."""
    real = cm.text_of

    def changed(path):
        text = real(path)
        if os.path.basename(path) != filename:
            return text
        assert old in text, '%s has no %r' % (filename, old)
        return text.replace(old, new)
    cm.text_of = changed
    try:
        return found()[0]
    finally:
        cm.text_of = real


def main():
    failures = []
    broken, counts = found()
    for key in sorted(set(broken) - set(KNOWN)):
        failures.append('NEW gap: %s %s %s: %s' % (key + (broken[key],)))
    for key in sorted(set(KNOWN) - set(broken)):
        failures.append('no longer a gap, take it out of KNOWN: %s %s %s' % key)
    if counts['whole'] < 900:
        failures.append('only %d whole chains: the files are not read as '
                        'they should be' % counts['whole'])

    # The breaks this is for: each must be seen when it is put in.
    for change, expected in [
            (('ai.orca', 'CHELPG', 'X'), ('request', 'ORCA', 'ESPFIT')),
            (('ai.xtb', 'ES.Runtype.MD.Shake', 'ES.Other'),
             ('field', 'xTB', 'ES.Runtype.MD.Shake')),
            (('PropertyPanelDescriptor.xml', '"VIBRAMDEPOL"', '"OTHER"'),
             ('panel', 'ORCA', 'VIBRAMDEPOL')),
            (('orca.desc', 'Script=orca.excited', 'Script=orca.none'),
             ('want', 'ORCA', 'ES.Theory.TDDFT.Use: EXCIENERGY')),
    ]:
        if expected not in with_change(*change):
            failures.append('not seen when put in: %s %s %s' % expected)

    for f in failures:
        print('FAIL ' + f)
    print('%d chains, %d known gaps, %d failures'
          % (sum(counts.values()), len(KNOWN), len(failures)))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
