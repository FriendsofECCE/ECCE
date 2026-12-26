#!/usr/bin/env python3
"""The Input Checker's rules for an ecce-se input (verifyinput calls check())."""
VALUES = {'method': ('gfn2-xtb',), 'runtype': ('energy', 'optimize', 'frequency', 'optfreq', 'conformers'),
          'opt_conv': ('normal', 'tight'), 'charge': None, 'multiplicity': None, 'maxsteps': None, 'scf_maxcycles': None,
          'conf_window': None, 'conf_starts': None, 'conf_seed': None,
          'electronic_temperature': None, 'cavity_scale': None, 'cavity_points': None, 'epsilon': None,
          'solvent': ('none', 'water', 'methanol', 'ethanol', 'acetonitrile', 'dmso', 'chloroform', 'toluene', 'hexane')}
SYMBOLS = ('H He Li Be B C N O F Ne Na Mg Al Si P S Cl Ar K Ca Sc Ti V Cr Mn Fe Co Ni Cu Zn Ga Ge As Se Br Kr '
           'Rb Sr Y Zr Nb Mo Tc Ru Rh Pd Ag Cd In Sn Sb Te I Xe Cs Ba La Ce Pr Nd Pm Sm Eu Gd Tb Dy Ho Er Tm '
           'Yb Lu Hf Ta W Re Os Ir Pt Au Hg Tl Pb Bi Po At Rn').split()
KRYPTON = 36
# No van der Waals radius for the solvent's cavity: Sc-Zn, Y-Cd, La-Hg (src/qm/cavity.cpp).
NO_CAVITY = set(range(21, 31)) | set(range(39, 49)) | set(range(57, 81))


def number(word):
    try:
        return float(word)
    except ValueError:
        return None


def check(lines, told, finding):
    """TOLD, the atoms of the calculation, is not needed: the geometry block is counted here."""
    keys, numbers, inside, last = {}, [], False, 1
    for n, original in enumerate(lines, 1):
        words = original.split('#')[0].split()
        if not words:
            continue
        last, key = n, words[0].lower()
        if inside:
            if key == 'end':
                inside = False
            elif words[0].capitalize() not in SYMBOLS:
                finding('BAD', n, 'geometry', '"{}" is not an element from H to Rn; ecce-se stops on it.'.format(words[0]))
            elif len(words) != 4 or None in map(number, words[1:]):
                finding('BAD', n, 'geometry', 'An atom is an element and three coordinates; ecce-se stops on this line.')
            else:
                numbers.append(SYMBOLS.index(words[0].capitalize()) + 1)
        elif key == 'geometry':
            inside = True
        elif key not in VALUES:
            finding('BAD', n, 'keywords', '"{}" is not an ecce-se keyword; ecce-se stops on it.'.format(words[0]))
        elif len(words) != 2 or (VALUES[key] and words[1].lower() not in VALUES[key]) or (
                not VALUES[key] and number(words[1]) is None):
            finding('BAD', n, 'keywords', '{} takes {}; ecce-se stops on this line.'.format(
                key, 'one of ' + ', '.join(VALUES[key]) if VALUES[key] else 'one number'))
        else:
            keys[key] = (n, words[1].lower())
    if inside:
        finding('BAD', last, 'geometry', "The geometry block is never closed by an 'end'; ecce-se stops.")
    if not numbers:
        finding('BAD', last, 'geometry', 'The input has no atoms; ecce-se stops.')
        return
    if 'multiplicity' in keys:
        n, value = keys['multiplicity']
        electrons = sum(numbers) - number(keys.get('charge', (0, '0'))[1])
        if number(value) < 1 or (electrons - number(value)) % 2 != 1:
            finding('BAD', n, 'multiplicity', 'Multiplicity {} does not fit {:g} electrons; ecce-se stops.'.format(value, electrons))
    n, run = keys.get('runtype', (1, 'energy'))
    for key in ('conf_window', 'conf_starts'):
        if key in keys and number(keys[key][1]) <= 0:
            finding('BAD', keys[key][0], key, key + ' is a number above zero; ecce-se stops on this line.')
    if run in ('frequency', 'optfreq') and max(numbers) > KRYPTON:
        finding('BAD', n, 'elements', 'ecce-se computes frequencies for the elements H to Kr only; it stops on '
                + SYMBOLS[max(numbers) - 1] + '. Energies and geometries work for H to Rn.')
    for key, least, most in (('epsilon', 1, None), ('cavity_scale', 0.5, 3), ('cavity_points', 26, 590)):
        if key in keys and (number(keys[key][1]) < least or (most and number(keys[key][1]) > most)):
            finding('BAD', keys[key][0], key, '{} is {}; ecce-se stops on this line.'.format(
                key, 'from {} to {}'.format(least, most) if most else '{} or more'.format(least)))
    if 'solvent' in keys and 'epsilon' in keys:
        finding('BAD', max(keys['solvent'][0], keys['epsilon'][0]), 'solvent',
                'The input has both solvent and epsilon; ecce-se stops. Keep one of them.')
    wet = keys.get('epsilon') or (keys.get('solvent') if keys.get('solvent', (1, 'none'))[1] != 'none' else None)
    without = sorted(NO_CAVITY.intersection(numbers))
    if wet and without and not ('epsilon' in keys and number(wet[1]) == 1):
        finding('BAD', wet[0], 'solvent', 'The solvent has no radius for ' + ', '.join(SYMBOLS[z - 1] for z in without)
                + ' (d- and f-block elements); ecce-se stops. Remove the solvent for this molecule.')
