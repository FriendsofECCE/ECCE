#!/usr/bin/env python3
"""The Input Checker's rules for an ecce-se input (verifyinput calls check())."""
import re

VALUES = {'method': ('gfn2-xtb',), 'runtype': ('energy', 'optimize', 'frequency', 'optfreq', 'conformers', 'protonate', 'tautomerize', 'solvate', 'ts', 'irc'),
          'ts_images': None, 'ts_mode': None, 'ts_hessian_every': None, 'irc_step': None, 'irc_max_points': None,
          'irc_hessian_every': None, 'irc_direction': ('both', 'forward', 'backward'),
          'opt_conv': ('normal', 'tight'), 'charge': None, 'multiplicity': None, 'maxsteps': None, 'scf_maxcycles': None,
          'conf_window': None, 'conf_starts': None, 'conf_seed': None, 'guest_atoms': 'ranges', 'guest_charge': None, 'prot_window': None, 'taut_window': None,
          'shell_solvent': ('water', 'methanol', 'acetonitrile'), 'nsolv': None,
          'electronic_temperature': None, 'cavity_scale': None, 'cavity_points': None, 'epsilon': None,
          'solvent': ('none', 'water', 'methanol', 'ethanol', 'acetonitrile', 'dmso', 'chloroform', 'toluene', 'hexane')}
SYMBOLS = ('H He Li Be B C N O F Ne Na Mg Al Si P S Cl Ar K Ca Sc Ti V Cr Mn Fe Co Ni Cu Zn Ga Ge As Se Br Kr '
           'Rb Sr Y Zr Nb Mo Tc Ru Rh Pd Ag Cd In Sn Sb Te I Xe Cs Ba La Ce Pr Nd Pm Sm Eu Gd Tb Dy Ho Er Tm '
           'Yb Lu Hf Ta W Re Os Ir Pt Au Hg Tl Pb Bi Po At Rn').split()
KRYPTON = 36
ATOM_BLOCKS = ('geometry', 'reactant', 'product')
# Entries of the constraints and scan blocks: the number of atoms they name.
COORDINATES = {'bond': 2, 'angle': 3, 'torsion': 4, 'dihedral': 4}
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
    blocks, entries = {}, []   # atoms per atom block; (line, block, words) of constraints and scan
    for n, original in enumerate(lines, 1):
        words = original.split('#')[0].split()
        if not words:
            continue
        last, key = n, words[0].lower()
        if inside in ('constraints', 'scan'):
            if key == 'end':
                inside = False
            else:
                entries.append((n, inside, [w.lower() for w in words]))
        elif inside:
            if key == 'end':
                inside = False
            elif words[0].capitalize() not in SYMBOLS:
                finding('BAD', n, 'geometry', '"{}" is not an element from H to Rn; ecce-se stops on it.'.format(words[0]))
            elif len(words) != 4 or None in map(number, words[1:]):
                finding('BAD', n, 'geometry', 'An atom is an element and three coordinates; ecce-se stops on this line.')
            else:
                blocks.setdefault(inside, []).append(SYMBOLS.index(words[0].capitalize()) + 1)
        elif key in ATOM_BLOCKS + ('constraints', 'scan'):
            inside = key
            blocks.setdefault(key, [])
        elif key == 'ts_follow':
            kind = words[1].lower() if len(words) > 1 else ''
            if kind not in COORDINATES or len(words) != COORDINATES[kind] + 2:
                finding('BAD', n, 'ts_follow', 'ts_follow is bond, angle or torsion and its atom numbers; ecce-se stops on this line.')
            else:
                entries.append((n, 'ts_follow', [w.lower() for w in words[1:]]))
        elif key not in VALUES:
            finding('BAD', n, 'keywords', '"{}" is not an ecce-se keyword; ecce-se stops on it.'.format(words[0]))
        elif key == 'guest_atoms':
            if len(words) != 2 or not re.fullmatch(r'\d+(-\d+)?(,\d+(-\d+)?)*', words[1]):
                finding('BAD', n, 'keywords', 'guest_atoms takes atom numbers and ranges such as 7-9 or 1-5,9; ecce-se stops on this line.')
            else:
                keys[key] = (n, words[1])
        elif len(words) != 2 or (VALUES[key] and words[1].lower() not in VALUES[key]) or (
                not VALUES[key] and number(words[1]) is None):
            finding('BAD', n, 'keywords', '{} takes {}; ecce-se stops on this line.'.format(
                key, 'one of ' + ', '.join(VALUES[key]) if VALUES[key] else 'one number'))
        else:
            keys[key] = (n, words[1].lower())
    if inside:
        finding('BAD', last, inside, "The {} block is never closed by an 'end'; ecce-se stops.".format(inside))
    numbers = blocks.get('geometry') or blocks.get('reactant') or []
    n, run = keys.get('runtype', (1, 'energy'))
    if 'reactant' in blocks or 'product' in blocks:
        if run != 'ts':
            finding('BAD', n, 'runtype', 'Reactant and product blocks need runtype ts; ecce-se stops.')
        elif not blocks.get('reactant') or not blocks.get('product'):
            finding('BAD', n, 'reactant', 'A search from two ends needs both a reactant and a product block; ecce-se stops.')
        else:
            for other in ('product', 'geometry'):
                if other in blocks and blocks[other] != blocks['reactant']:
                    finding('BAD', n, other, 'The {} has other atoms than the reactant, or in another order; ecce-se stops.'.format(other))
    for line, block, words in entries:
        kind, count = words[0], COORDINATES.get(words[0], 1 if words[0] == 'fix' and block == 'constraints' else 0)
        atoms = words[1:1 + count]
        if not count or len(words) - 1 - count not in ((3,) if block == 'scan' else (0,) if block == 'ts_follow' or kind == 'fix' else (0, 1)):
            finding('BAD', line, block, '"{}" is not a {} entry ecce-se reads; it stops on this line.'.format(' '.join(words), block))
        elif not all(a.isdigit() and 1 <= int(a) <= len(numbers) for a in atoms) or len(set(atoms)) != len(atoms):
            finding('BAD', line, block, 'The atom numbers must be different atoms from 1 to {}; ecce-se stops on this line.'.format(len(numbers)))
        elif None in map(number, words[1 + count:]):
            finding('BAD', line, block, 'The values must be numbers; ecce-se stops on this line.')
    held = [e for e in entries if e[1] == 'constraints']
    scans = [e for e in entries if e[1] == 'scan']
    if len(scans) > 1:
        finding('BAD', scans[1][0], 'scan', 'A scan scans one coordinate; ecce-se stops.')
    if scans and run not in ('optimize', 'energy'):
        finding('BAD', scans[0][0], 'scan', 'A scan needs runtype optimize (relaxed) or energy (rigid); ecce-se stops.')
    if held and run in ('ts', 'irc', 'conformers', 'protonate', 'tautomerize', 'solvate', 'optfreq'):
        finding('BAD', held[0][0], 'constraints', 'Runtype {} takes no held coordinates; ecce-se stops.'.format(run))
    if not numbers:
        finding('BAD', last, 'geometry', 'The input has no atoms; ecce-se stops.')
        return
    if 'multiplicity' in keys:
        n, value = keys['multiplicity']
        electrons = sum(numbers) - number(keys.get('charge', (0, '0'))[1])
        if number(value) < 1 or (electrons - number(value)) % 2 != 1:
            finding('BAD', n, 'multiplicity', 'Multiplicity {} does not fit {:g} electrons; ecce-se stops.'.format(value, electrons))
    if ('guest_atoms' in keys or 'guest_charge' in keys) and run != 'conformers':
        finding('BAD', (keys.get('guest_atoms') or keys['guest_charge'])[0], 'guest_atoms',
                'Guest atoms and guest charge need runtype conformers; ecce-se stops.')
    elif 'guest_charge' in keys and 'guest_atoms' not in keys:
        finding('BAD', keys['guest_charge'][0], 'guest_charge', 'guest_charge needs guest_atoms; ecce-se stops.')
    elif 'guest_atoms' in keys:
        guest, rising = set(), True
        for part in keys['guest_atoms'][1].split(','):
            low, _, high = part.partition('-')
            rising = rising and int(low) <= int(high or low)
            guest.update(range(int(low), int(high or low) + 1))
        if not rising or min(guest) < 1 or max(guest) > len(numbers) or len(guest) == len(numbers):
            finding('BAD', keys['guest_atoms'][0], 'guest_atoms',
                    'The guest is atoms from 1 to {} in rising ranges, and not all of them; ecce-se stops.'.format(len(numbers)))
    for key in ('conf_window', 'conf_starts', 'prot_window', 'taut_window', 'nsolv'):
        if key in keys and number(keys[key][1]) <= 0:
            finding('BAD', keys[key][0], key, key + ' is a number above zero; ecce-se stops on this line.')
    if run in ('frequency', 'optfreq', 'ts', 'irc') and max(numbers) > KRYPTON:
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
