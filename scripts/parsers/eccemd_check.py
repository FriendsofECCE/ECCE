#!/usr/bin/env python3
"""The Input Checker's rules for an ecce-md input (verifyinput calls check())."""
from eccemd_molecules import TYPES

# Compared with src/md/input.cpp by tests/md/ecce_input_test.py.
KEYWORDS = set('title runtype box cutoff skin lj_cutoff mixing ewald_accuracy timestep steps temperature velocities '
               'ensemble thermostat_tau pressure barostat_tau barostat_every compressibility seed remove_momentum '
               'minimizer min_fmax min_steps min_move thermo_every trajectory trajectory_every trajectory_decimals '
               'write_restart restart_every read_restart print_forces types pairs model molecule atoms fill '
               'minimize_first minimise_first equilibration_steps equilibration_ensemble equilibration_tau '
               'units chain scatter push_steps attraction thermostat'.split())
# Beads (#1519): their models, in reduced units, with the types and molecules they bring.
BEADS = {'kremer-grest': ('bead',), 'cooke-lipid': ('head', 'tail')}
BLOCKS = ('types', 'pairs', 'molecule', 'atoms')
MOLECULES = {'water': ('OW', 'HW', 'HW'), 'ethane': ('CH3', 'CH3'), 'propane': ('CH3', 'CH2', 'CH3'),
             'methanol': ('CM', 'OM', 'HM')}


def number(word):
    try:
        return float(word)
    except ValueError:
        return None


def check(lines, told, finding):
    """TOLD, the atoms of the calculation, says nothing here: a molecule may have
    fewer sites than atoms, and fill makes copies."""
    value, charge, own = {}, {}, {}
    block, opened, name = '', 0, ''
    sites, net, bad, read = 0, 0.0, 0, False
    for n, original in enumerate(lines, 1):
        words = original.split('#')[0].split()
        if not words:
            continue
        key = words[0].lower()
        if block:
            if key == 'end':
                block = ''
            elif block == 'types' and len(words) == 5 and number(words[2]) is not None:
                charge[words[0]] = float(words[2])
            elif block == 'molecule' and key == 'atom' and len(words) > 1:
                own[name] += (words[1],)
            elif block == 'atoms':
                if len(words) not in (4, 7) or None in [number(w) for w in words[1:]]:
                    finding('BAD', n, 'atoms', 'This is not an atom (type and three coordinates, then three '
                            'velocities if wanted): "{}".'.format(original.strip()[:43]))
                    bad += 1
                elif words[0] not in charge:
                    finding('BAD', n, 'atoms', 'Atom type "{}" is in no model or types block above.'.format(words[0]))
                    bad += 1
                else:
                    sites += 1
                    net += charge[words[0]]
            continue
        if key not in KEYWORDS:
            finding('BAD', n, 'keywords', 'ecce-md has no keyword "{}" and stops on it.'.format(words[0]))
            bad += 1
            continue
        value[key] = (n, words[1:])
        if key in BLOCKS:
            block, opened, name = key, n, ' '.join(words[1:2])
            if key == 'molecule':
                own[name] = ()
        elif key == 'model':
            if name_of(words) in BEADS:
                charge.update({t: 0.0 for t in BEADS[name_of(words)]})
                own.update({'lipid': ('head', 'tail', 'tail')} if name_of(words) == 'cooke-lipid' else {})
                value['units'] = (n, ['lj'])
            elif name_of(words) not in TYPES:
                finding('BAD', n, 'model', 'ecce-md has no model "{}" ({}).'.format(
                    name_of(words), ', '.join(list(TYPES) + list(BEADS))))
                bad += 1
            else:
                charge.update({t: q for t, (_, q) in TYPES[name_of(words)].items()})
        elif key == 'chain' and len(words) in (4, 6) and words[3].isdigit():
            own[words[1]] = (words[2],) * int(words[3])
        elif key == 'read_restart':
            read = True
        elif key in ('fill', 'scatter'):
            what = own.get(name_of(words)) or MOLECULES.get(name_of(words)) or (name_of(words),)
            if len(words) != 3 or not words[2].isdigit() or any(t not in charge for t in what):
                finding('BAD', n, key, key + ' needs a molecule or atom type of the lines above and a number.')
                bad += 1
            else:
                sites += len(what) * int(words[2])
                net += sum(charge[t] for t in what) * int(words[2])
    if block:
        finding('BAD', opened, block, 'The {} block has no end line.'.format(block))
        bad += 1
    if not sites and not read:
        finding('BAD', 0, 'atoms', 'There are no atoms: no atoms block, fill or scatter line.')
        bad += 1
    edges = [number(w) for w in value.get('box', (0, []))[1] if w != 'density']
    # The cutoff of beads follows from their model.
    cutoff = None if 'units' in value else number(' '.join(value.get('cutoff', (0, ['1.0']))[1]))
    if edges and None not in edges and cutoff and min(edges) < 2 * cutoff:
        finding('BAD', value['box'][0], 'box', 'The shortest box edge is {:g} nm, less than twice the cutoff of '
                '{:g} nm.'.format(min(edges), cutoff))
        bad += 1
    if edges and None not in edges and abs(net) > 5e-3:
        finding('UNSURE', value['box'][0], 'charge',
                'The box has a net charge of {:.3f} e; ecce-md runs it with a neutralising background.'.format(net))
    if not bad:
        finding('GOOD', 0, 'input', 'The keywords and blocks are those ecce-md knows; {} interaction sites.'.format(sites))


def name_of(words):
    return words[1] if len(words) > 1 else ''
