#!/usr/bin/env python3
"""The Input Checker's rules for an ecce-pw input (verifyinput calls check())."""
import re

from eccepw_tables import METALS, TABLES

# Compared with src/pw/input.cpp by tests/pw/ecce_input_test.py.
KEYWORDS = set('title functional dispersion pseudo_dir pseudo cutoff density_cutoff fft_grid kpoints kpoint_list kpath '
               'charge vibrations vibration_step spin start_moment total_moment path_bands dos dos_grid dos_range dos_step dos_width dos_bands bands convergence max_iterations compute_on mixing kerker symmetry smearing forces stress relax '
               'relax_energy relax_force relax_pressure pressure relax_steps smearing_width lattice atoms'.split())
BLOCKS = ('lattice', 'atoms', 'kpath', 'kpoint_list')


def number(word):
    try:
        return float(word)
    except ValueError:
        return None


def check(lines, told, finding):
    """TOLD, the atoms of the calculation, is not needed: the atoms block is counted here."""
    seen, block, opened = {}, '', 0
    elements, pseudo, own, bad, starts = [], set(), {}, 0, []

    def say(kind, n, topic, text):
        nonlocal bad
        bad += kind == 'BAD'
        finding(kind, n, topic, text)

    for n, original in enumerate(lines, 1):
        words = original.split('#')[0].split()
        if not words:
            continue
        key = words[0].lower()
        if block:
            if key == 'end':
                block = ''
            elif block == 'atoms':
                elements.append((n, words[0]))
            continue
        if key not in KEYWORDS:
            say('BAD', n, 'keywords', 'ecce-pw has no keyword "{}" and stops on it. Check the spelling.'.format(words[0]))
            continue
        if key == 'kpoints' and 'kpoints' in seen or key == 'kpoint_list' and 'kpoint_list' in seen:
            say('BAD', n, 'k-points', 'The k-points are given twice; ecce-pw accepts one grid or one list.')
        seen.setdefault(key, (n, words[1:]))
        if key in BLOCKS:
            block, opened = key, n
            if key == 'kpoint_list' and 'kpoints' in seen:
                say('BAD', n, 'k-points', 'The k-points are given twice; ecce-pw accepts one grid or one list.')
        elif key == 'pseudo' and len(words) > 1:
            pseudo.add(words[1])
            own[words[1]] = words[2] if len(words) > 2 else ''
        elif key == 'start_moment':
            starts.append((n, words[1:2]))
        elif key == 'kpoints' and len(words) >= 8 and words[4].lower() == 'shift':
            if any(number(w) not in (0.0, 0.5) for w in words[5:8]):
                say('BAD', n, 'k-points', 'A k-point shift is 0 or 0.5 of a step of the grid, not "{}".'.format(
                    ' '.join(words[5:8])))
    if block:
        say('BAD', opened, block, 'The {} block has no end line.'.format(block))
    if 'kpoints' not in seen and 'kpoint_list' not in seen:
        say('BAD', 0, 'k-points', 'There are no k-points. Add a line such as "kpoints 4 4 4" '
            'for the grid the calculation samples the crystal with.')
    elif 'kpoints' in seen and len(seen['kpoints'][1]) < 3:
        say('BAD', seen['kpoints'][0], 'k-points', 'The kpoints line needs three whole numbers, '
            'for example "kpoints 4 4 4".')
    cutoff = number(seen['cutoff'][1][0]) if seen.get('cutoff') and seen['cutoff'][1] else None
    if 'cutoff' not in seen or cutoff is None or cutoff <= 0:
        say('BAD', seen['cutoff'][0] if 'cutoff' in seen else 0, 'cutoff',
            'The plane-wave cutoff is missing or not above zero. With no plane waves there is nothing to calculate; '
            'a value from the table for your elements is the safe choice.')
    if 'pressure' in seen and (seen.get('relax', (0, ['']))[1] or [''])[0].lower() != 'cell':
        say('BAD', seen['pressure'][0], 'pressure', 'A pressure is given, but the cell is not relaxed: ecce-pw '
            'stops on that. Add "relax cell", or take the pressure line out.')
    if (seen.get('dispersion', (0, ['']))[1] or [''])[0].lower() == 'd3bj' and \
            (seen.get('functional', (0, ['']))[1] or [''])[0].lower() == 'lda':
        say('BAD', seen['dispersion'][0], 'dispersion', 'The dispersion correction D3(BJ) has parameters for PBE and '
            'none for LDA: ecce-pw stops on that. Use "functional pbe", or take the dispersion line out.')
    table = TABLES.get((seen.get('functional', (0, ['']))[1] or [''])[0].upper(), {})
    known = bool(elements)
    charge = number(seen['charge'][1][0]) if seen.get('charge') and seen['charge'][1] else 0
    if charge is None or charge != round(charge):
        # A fraction is allowed by ecce-pw with smearing; the counts below are for whole charges.
        known, charge = False, charge or 0
    charge = int(charge)
    relax = (seen.get('relax', (0, ['']))[1] or [''])[0].lower()
    if charge:
        say('UNSURE', seen['charge'][0], 'charge', 'The charge is made neutral by a uniform background: the energy '
            'depends on the size of the cell and is not that of an isolated ion or defect. Compare cells of several sizes.')
        if (seen.get('stress', (0, ['']))[1] or [''])[0].lower() == 'yes' or relax == 'cell':
            say('BAD', seen['charge'][0], 'charge', 'ecce-pw gives no stress and does not relax the cell with a '
                'charge, and stops on it. Take "stress yes" or "relax cell" out.')
    vibrations = (seen.get('vibrations', (0, ['']))[1] or [''])[0].lower() == 'yes'
    if 'vibration_step' in seen and not vibrations:
        say('BAD', seen['vibration_step'][0], 'vibrations', 'A vibration_step is given without "vibrations yes": '
            'ecce-pw stops on that.')
    for n, name in _first(elements):
        if name not in table:
            known = False
            if name not in pseudo:
                say('BAD', n, 'pseudopotential', 'ecce-pw has no pseudopotential for {} with this functional; '
                    'give one with a "pseudo {} file.upf" line or use another element.'.format(name, name))
    # A file of the user's own may need another cutoff than the one ECCE-PW brings.
    unit = seen['cutoff'][1][1:2] if 'cutoff' in seen else []
    rydberg = cutoff * {'ry': 1, 'rydberg': 1, 'ha': 2, 'hartree': 2, 'ev': 1 / 13.605693123}.get((unit or [''])[0].lower(), 0) if cutoff else 0
    needs = [(2 * table[name][1], name) for _, name in _first(elements) if name in table and
             own.get(name, name + '.upf').rsplit('/', 1)[-1] == name + '.upf']
    if needs and 0 < rydberg < 0.999 * max(needs)[0]:
        least, name = max(needs)
        say('UNSURE', seen['cutoff'][0], 'cutoff', 'The cutoff of {:g} Ry is below the lowest recommended for the '
            'pseudopotential of {}, {} Ry: energies and forces are rough.'.format(rydberg, name, least) +
            (' A relaxed cell can come out far too small or too large.' if relax == 'cell' else ''))
    grid = seen.get('kpoints', (0, []))[1]
    if len(elements) > 1 and all(name in METALS for _, name in elements) and [number(w) for w in grid[:3]] == [1, 1, 1] and \
            not any(number(w) for w in grid[4:7]):
        say('UNSURE', seen['kpoints'][0], 'k-points', 'All atoms are metals and only the Gamma point is calculated: the '
            'self-consistent field often does not converge then. More k-points help, for example "kpoints 2 2 2", '
            'and a wider smearing, for example "smearing_width 0.05 ry".')
    if known:
        count = sum(table[name][0] for _, name in elements) - charge
        if count < 1:
            say('BAD', seen['charge'][0], 'charge', 'The charge leaves the cell without valence electrons.')
        elif count % 2 and 'smearing' not in seen:
            say('BAD', 0, 'electrons', 'The cell has {} valence electrons, an odd number, so one band would be '
                'half filled. Add "smearing cold" for a metal, or change the cell.'.format(count))
    spin = (seen.get('spin', (0, ['']))[1] or [''])[0].lower() in ('yes', 'true', 'on', '1')
    for n, name in starts:
        if elements and name and name[0] not in {e for _, e in elements}:
            say('BAD', n, 'spin', 'A start moment is given for {}, but the cell has no atom called {}: '
                'ecce-pw stops on it.'.format(name[0], name[0]))
    if spin:
        total = number(seen['total_moment'][1][0]) if seen.get('total_moment') and seen['total_moment'][1] else None
        if 'dos' in seen and (seen['dos'][1] or [''])[0].lower() in ('yes', 'true', 'on', '1'):
            say('BAD', seen['dos'][0], 'spin', 'The density of states is not calculated with spin: ecce-pw '
                'stops on it. Take "dos" out or "spin yes".')
        if total is None and 'smearing' not in seen:
            say('BAD', seen['spin'][0], 'spin', 'Spin without smearing needs a "total_moment" line: the spin '
                'up and down bands are filled to fixed numbers.')
        if known and total is not None:
            count = sum(table[name][0] for _, name in elements) - charge
            if abs(total - round(total)) < 1e-9 and (round(total) - count) % 2:
                say('BAD', seen['total_moment'][0], 'spin', 'A total moment of {:g} cannot be made with {} valence '
                    'electrons (an {} number): the moment has the parity of the count.'.format(
                        total, count, 'odd' if count % 2 else 'even'))
    if not bad:
        finding('GOOD', 0, 'input', 'The keywords and blocks are those ecce-pw knows; {} atoms.'.format(len(elements)))


def _first(elements):
    seen, out = set(), []
    for n, name in elements:
        if name not in seen:
            seen.add(name)
            out.append((n, name))
    return out
