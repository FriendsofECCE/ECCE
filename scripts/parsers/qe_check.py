#!/usr/bin/env python3
"""Input Checker rules for a pw.x input (verifyinput's espresso() calls check()).

Keyword lists are those of pw.x 6.x and 7.x.  An unknown word is only UNSURE
(versions differ); a known word in the wrong namelist is BAD, because pw.x
stops on it.  Everything here warns; the deck is never refused.
"""
import math
import os
import re

from pw_grid import EMPTY, INSULATOR, METAL
from qe_sssp import CUTOFFS

DECK = ''          # path of the deck, set by verifyinput, to find pseudo_dir

KINDS = {'i': 'an integer', 'r': 'a number', 'l': '.true. or .false.', 's': 'text in quotes'}
NAMELISTS = {
    'control': dict(
        i='nstep iprint nberrycyc gdir nppstr ndr ndw', r='dt max_seconds etot_conv_thr forc_conv_thr',
        l='tstress tprnfor tefield dipfield lelfield lorbm lberry lfcp gate wf_collect tqmmm lkpoint_dir saverho',
        s='calculation title verbosity restart_mode outdir wfcdir prefix disk_io pseudo_dir '
          'input_xml_schema_file trism'),
    'system': dict(
        i='ibrav nat ntyp nbnd nr1 nr2 nr3 nr1s nr2s nr3s nspin edir space_group origin_choice nqx1 nqx2 nqx3 '
          'lda_plus_u_kind dftd3_version nextffield esm_nfit ensemble_energies',
        r='celldm a b c cosab cosac cosbc tot_charge starting_charge tot_magnetization starting_magnetization '
          'ecutwfc ecutrho ecutfock degauss ecfixed qcutz q2sigma exx_fraction screening_parameter ecutvcut '
          'localization_thr hubbard_u hubbard_j0 hubbard_alpha hubbard_beta hubbard_j hubbard_u_back '
          'hubbard_alpha_back hubbard_v hubbard_parameters starting_ns_eigenvalue emaxpos eopreg eamp angle1 '
          'angle2 lambda london_s6 london_c6 london_rvdw london_rcut ts_vdw_econv_thr xdm_a1 xdm_a2 esm_w '
          'esm_efield fcp_mu zgate block_1 block_2 block_height starting_spin_angle degauss_cond nelec_cond',
        l='nosym nosym_evc noinv no_t_rev force_symmorphic use_all_frac noncolin ace x_gamma_extrapolation '
          'lda_plus_u lforcet constrained_magnetization report lspinorb london ts_vdw xdm uniqueb rhombohedral '
          'relaxz block one_atom_occupations dmft backall lback l1back reserv reserv_back hub_pot_fix lgcscf '
          'dftd3_threebody',
        s='occupations smearing input_dft exxdiv_treatment u_projection_type fixed_magnetization assume_isolated '
          'esm_bc vdw_corr dmft_prefix'),
    'electrons': dict(
        i='electron_maxstep exx_maxstep mixing_ndim diago_cg_maxiter diago_ppcg_maxiter diago_david_ndim',
        r='conv_thr conv_thr_init conv_thr_multi mixing_beta diago_thr_init efield efield_cart efield_phase',
        l='scf_must_converge adaptive_thr diago_full_acc tqr real_space',
        s='mixing_mode diagonalization startingpot startingwfc'),
    'ions': dict(
        i='nraise bfgs_ndim fire_nmin',
        r='tempw tolp delta_t upscale trust_radius_max trust_radius_min trust_radius_ini w_1 w_2 fire_alpha_init '
          'fire_falpha fire_f_inc fire_f_dec fire_dtmax',
        l='refold_pos remove_rigid_rot',
        s='ion_positions ion_velocities ion_dynamics pot_extrapolation wfc_extrapolation ion_temperature'),
    'cell': dict(
        r='press wmass cell_factor press_conv_thr temph fnoseh', l='',
        s='cell_dynamics cell_dofree cell_temperature'),
}
# Namelists of pw.x that are left alone here.
OTHER = {'fcp', 'rism', 'bands', 'wannier', 'ensemble', 'press_ai'}
WHERE, KIND = {}, {}
for _nl, _kinds in NAMELISTS.items():
    for _kind, _words in _kinds.items():
        for _w in _words.split():
            WHERE[_w], KIND[_w] = _nl, _kind

NUM = r'[-+]?(?:\d+\.?\d*|\.\d+)(?:[eEdD][-+]?\d+)?'
CARDS = ('ATOMIC_SPECIES', 'ATOMIC_POSITIONS', 'K_POINTS', 'CELL_PARAMETERS', 'OCCUPATIONS', 'CONSTRAINTS',
         'ATOMIC_FORCES', 'ADDITIONAL_K_POINTS', 'HUBBARD', 'ATOMIC_VELOCITIES', 'PLOT_WANNIER', 'AUTOPILOT',
         'SOLVENTS', 'REF_CELL_PARAMETERS')
METALS = set('Li Be Na Mg Al K Ca Sc Ti V Cr Mn Fe Co Ni Cu Zn Ga Rb Sr Y Zr Nb Mo Tc Ru Rh Pd Ag Cd In Sn Cs Ba '
             'La Hf Ta W Re Os Ir Pt Au Hg Tl Pb Bi'.split())


def valueOk(kind, value):
    v = value.strip()
    if kind == 'i':
        return re.fullmatch(r'[-+]?\d+', v) is not None
    if kind == 'r':
        return re.fullmatch(NUM, v) is not None
    if kind == 'l':
        return re.fullmatch(r'\.?(true|false|t|f)\.?', v, re.I) is not None
    return True


def bare(value):
    return re.sub(r'''^['"]|['"]$''', '', value.strip())


def number(text):
    try:
        return float(text.replace('d', 'e').replace('D', 'e'))
    except (ValueError, AttributeError):
        return None


def split(lines):
    """The pw.x inputs of the file: (first line number - 1, lines).  ECCE appends the band
    structure and density of states runs after '! ecce-bands' and '! ecce-dos' lines."""
    parts, start = [], 0
    for i, line in enumerate(lines):
        if re.match(r'\s*!\s*ecce-(?:bands|p?dos)\b', line):
            parts.append((start, lines[start:i]))
            start = i + 1
    parts.append((start, lines[start:]))
    return [p for p in parts if any(re.search(r'\S', x) for x in p[1])]


def valence(path):
    try:
        with open(path, 'rb') as handle:
            text = handle.read(20000).decode('latin-1')
    except OSError:
        return None
    m = re.search(r'z_valence\s*=\s*"\s*([^"\s]+)', text) or re.search(r'^\s*(\S+)\s+Z valence', text, re.M)
    return number(m.group(1)) if m else None


def suggestedCutoff(path, kind='wfc'):
    """The cutoff (Ry) for the wavefunctions ('wfc') or the charge density ('rho'): the
    tested one of an SSSP file, else what the head of the .UPF file suggests, or None."""
    tested = CUTOFFS.get(os.path.basename(path).lower())
    if tested and os.path.exists(path):
        return float(tested[kind == 'rho'])
    return headCutoff(path, kind)


def headCutoff(path, kind='wfc'):
    """What the head of the .UPF file suggests, or None."""
    try:
        with open(path, 'rb') as handle:
            text = handle.read(20000).decode('latin-1')
    except OSError:
        return None
    word, column = ('wavefunctions', r'(\S+)\s+\S+') if kind == 'wfc' else ('charge density', r'\S+\s+(\S+)')
    m = re.search(kind + r'_cutoff\s*=\s*"\s*([^"\s]+)', text) or \
        re.search(r'Suggested minimum cutoff for ' + word + r':\s*(\S+?)\.?\s*Ry', text) or \
        re.search(r'^\s*' + column + r'\s+Suggested cutoff for wfc', text, re.M)
    return number(m.group(1)) if m else None


BOHR = 0.529177


def geometry(cell, positions):
    """Lengths of the cell axes in angstrom, and along each the widest layer without
    atoms.  None when the cards are not in a form read here."""
    scale = {'angstrom': 1.0, 'bohr': BOHR}
    try:
        f = scale[cell['option']]
        a = [[float(x) * f for x in w[:3]] for _, w in cell['rows'][:3]]
        xyz = [[float(x) for x in w[1:4]] for _, w in positions['rows']]
        if len(a) != 3 or not xyz or positions['option'] not in ('angstrom', 'bohr', 'crystal'):
            return None
        cross = [[a[(i + 1) % 3][(k + 1) % 3] * a[(i + 2) % 3][(k + 2) % 3] -
                  a[(i + 1) % 3][(k + 2) % 3] * a[(i + 2) % 3][(k + 1) % 3] for k in range(3)] for i in range(3)]
        volume = sum(a[0][k] * cross[0][k] for k in range(3))
        out = []
        for i in range(3):
            if positions['option'] == 'crystal':
                t = [p[i] % 1.0 for p in xyz]
            else:
                g = scale[positions['option']]
                t = [sum(p[k] * g * cross[i][k] for k in range(3)) / volume % 1.0 for p in xyz]
            t.sort()
            gap = max(y - x for x, y in zip(t, t[1:] + [t[0] + 1.0]))
            height = abs(volume) / math.sqrt(sum(c * c for c in cross[i]))
            out.append((math.sqrt(sum(x * x for x in a[i])), gap * height))
        return out
    except (KeyError, ValueError, IndexError, ZeroDivisionError):
        return None


def part(lines, base, finding):
    out = []
    notes = {}                       # line number -> a problem was reported on it

    def say(level, n, topic, text):
        if level != 'GOOD':
            notes[n if isinstance(n, int) else 0] = True
        finding(level, n, topic, text)

    nl, order, cur, nlStart, closed = {}, [], None, 0, {}
    cards, current = {}, None
    clean = [re.sub(r'[!#].*', '', x) for x in lines]
    lineKeys = {}
    for i, line in enumerate(clean):
        n = base + i + 1
        m = re.match(r'\s*&(\w+)', line)
        if m:
            cur, current = m.group(1).lower(), None
            nl.setdefault(cur, {})
            order.append((cur, n))
            line = line[m.end():]    # Fortran allows settings on the same line
            if not line.strip():
                continue
        if re.match(r'\s*/\s*$', line):
            cur = None
            continue
        c = re.match(r'\s*(' + '|'.join(CARDS) + r')\b(.*)', line, re.I)
        if c and cur is None:
            current = c.group(1).upper()
            cards[current] = dict(line=n, option=c.group(2).strip().strip('{}()').lower(), rows=[])
            continue
        if cur is None:
            if current and re.search(r'\S', line):
                cards[current]['rows'].append((n, line.split()))
            continue
        if cur not in NAMELISTS:
            if cur not in OTHER:
                say('UNSURE', n, 'keywords', 'The namelist &{} is not one pw.x 6.x/7.x reads; check the spelling.'.format(cur.upper()))
            continue
        # A slash outside quotes ends the namelist, also behind a setting.
        end = re.match(r'''((?:[^'"/]|'[^']*'|"[^"]*")*)/''', line)
        if end:
            line = end[1]
        table, cur = cur, None if end else cur
        items = re.findall(r'''([A-Za-z_]\w*)\s*(\([^)]*\))?\s*=\s*('[^']*'|"[^"]*"|[^,\s]+)''', line)
        if re.search(r'\S', line) and not items:
            say('BAD', n, 'keywords', 'This line is not "keyword = value"; pw.x stops on it.')
        for word, index, value in items:
            key = word.lower()
            nl[table].setdefault(key, (bare(value), n))
            lineKeys.setdefault(n, []).append(key)
            if key not in WHERE:
                say('UNSURE', n, 'keywords', '"{}" is not a keyword of pw.x 6.x/7.x that this check knows; pw.x stops on '
                    'a word it does not know, so check the spelling.'.format(word))
            elif WHERE[key] != table:
                say('BAD', n, 'keywords', '"{}" belongs in &{}, not in &{}; pw.x stops on it here.'.format(
                    word, WHERE[key].upper(), table.upper()))
            elif not valueOk(KIND[key], value):
                say('BAD', n, 'values', '{} must be {}, not {}.'.format(word, KINDS[KIND[key]], value))
    for n, keys in sorted(lineKeys.items()):
        if n not in notes:
            finding('GOOD', n, 'keywords', 'Known pw.x keyword{} with a valid value.'.format('s' if len(keys) > 1 else ''))

    control, system = nl.get('control', {}), nl.get('system', {})

    def val(table, key, default=None):
        return table[key][0].lower() if key in table else default

    def at(table, key, default=0):
        return table[key][1] if key in table else default

    calc = val(control, 'calculation', 'scf')
    first = order[0][1] if order else base + 1

    # nat, ntyp and the cards
    species = cards.get('ATOMIC_SPECIES', {}).get('rows', [])
    pos = cards.get('ATOMIC_POSITIONS', {}).get('rows', [])
    labels = {}
    for n, w in species:
        if len(w) < 3:
            say('BAD', n, 'species', 'A species line needs a label, a mass and the pseudopotential file: "Si 28.0855 Si.UPF".')
        else:
            labels[w[0].lower()] = w
    if species:
        want = system.get('ntyp')
        if want and valueOk('i', want[0]) and int(want[0]) != len(species):
            say('BAD', want[1], 'ntyp', 'ntyp = {} but ATOMIC_SPECIES lists {} species.'.format(want[0], len(species)))
        elif want:
            finding('GOOD', species[0][0] if len(species) == 1 else '{}-{}'.format(species[0][0], species[-1][0]),
                    'ntyp', 'ntyp matches the {} species of ATOMIC_SPECIES.'.format(len(species)))
    if pos and 'space_group' not in system:
        want = system.get('nat')
        if want and valueOk('i', want[0]) and int(want[0]) != len(pos):
            say('BAD', want[1], 'nat', 'nat = {} but ATOMIC_POSITIONS lists {} atoms.'.format(want[0], len(pos)))
        elif want:
            finding('GOOD', '{}-{}'.format(pos[0][0], pos[-1][0]) if len(pos) > 1 else pos[0][0], 'nat',
                    'nat matches the {} atoms of ATOMIC_POSITIONS.'.format(len(pos)))
    for key in ('nat', 'ntyp', 'ibrav'):
        if system and key not in system and not (key == 'nat' and 'space_group' in system):
            say('BAD', order[[o[0] for o in order].index('system')][1], key,
                '{} is not set in &SYSTEM; pw.x stops without it.'.format(key))
    missing = []
    for n, w in pos:
        if w and w[0].lower() not in labels and w[0].lower() not in missing and species:
            missing.append(w[0].lower())
            say('BAD', n, 'pseudopotential', 'Atom "{}" has no pseudopotential: it is not in ATOMIC_SPECIES, so pw.x '
                'cannot know which .UPF file to use.'.format(w[0]))
    if 'ATOMIC_POSITIONS' not in cards and system:
        say('BAD', first, 'positions', 'There is no ATOMIC_POSITIONS card.')

    # cutoffs
    sysAt = [o[1] for o in order if o[0] == 'system']
    wfc = number(val(system, 'ecutwfc'))
    if system and wfc is None and 'ecutwfc' not in system:
        say('BAD', sysAt[0], 'cutoff', 'ecutwfc (the plane-wave cutoff in Ry) is not set; pw.x stops without it.')
    elif wfc is not None:
        if wfc <= 0:
            say('BAD', at(system, 'ecutwfc'), 'cutoff', 'ecutwfc must be positive.')
        elif wfc < 10:
            say('UNSURE', at(system, 'ecutwfc'), 'cutoff', 'ecutwfc = {:g} Ry is far below what any pseudopotential asks '
                'for (usually 25 to 80); the energies will not be converged.'.format(wfc))
        rho = number(val(system, 'ecutrho'))
        if rho is not None and wfc > 0 and rho < 4 * wfc - 1e-9:
            say('UNSURE', at(system, 'ecutrho'), 'cutoff', 'ecutrho = {:g} is below 4 x ecutwfc = {:g}; the density '
                'cutoff must be at least 4 x ecutwfc.'.format(rho, 4 * wfc))

    folder = control.get('pseudo_dir', ('', 0))[0]
    if folder and wfc is not None and wfc >= 10:
        if not folder.startswith('/'):
            folder = os.path.join(os.path.dirname(DECK or '.'), folder)
        # A warning needs a cutoff low by the tested value and by the head of the file:
        # they differ both ways (Si 30 and 44 Ry, Cu 90 and 45).
        asks = []
        for path, label in [(os.path.join(folder, w[2]), w[0]) for _, w in species if len(w) > 2]:
            best = suggestedCutoff(path) or 0
            if wfc < 0.65 * min(best, headCutoff(path) or best):
                asks.append((best, label))
        if asks:
            say('UNSURE', at(system, 'ecutwfc'), 'cutoff', 'ecutwfc = {:g} Ry is low for {}: {:g} Ry is recommended for '
                'its pseudopotential file.  Raise it, or check that the result no longer changes with a higher one.'.format(
                    wfc, max(asks)[1], max(asks)[0]))

    # occupations and electrons
    occ = val(system, 'occupations', 'fixed')
    nspin = val(system, 'nspin', '1')
    if occ in ('smearing',) and number(val(system, 'degauss', '0')) in (None, 0.0) and 'degauss' not in system:
        say('BAD', at(system, 'occupations'), 'occupations', "occupations = 'smearing' needs degauss (the width, e.g. 0.02 Ry); pw.x stops without it.")
    if occ == 'fixed' and nspin == '2' and 'tot_magnetization' not in system and 'occupations' in system or \
            occ == 'fixed' and nspin == '2' and 'tot_magnetization' not in system and 'nspin' in system:
        say('BAD', at(system, 'nspin'), 'occupations', "Fixed occupations with nspin = 2 need tot_magnetization (e.g. 2 for "
            "two unpaired electrons), or use occupations = 'smearing'.")
    if nspin in ('2',) and not any(k.startswith('starting_magnetization') for k in system) and \
            'tot_magnetization' not in system:
        say('UNSURE', at(system, 'nspin'), 'spin', 'nspin = 2 without starting_magnetization(i): the calculation starts '
            'non-magnetic and usually stays so.')
    elems = [re.sub(r'[\d_].*', '', w[0]).capitalize() for _, w in species if w]
    if elems and occ == 'fixed' and all(e in METALS for e in elems) and 'occupations' not in system:
        say('UNSURE', at(system, 'nat', first), 'occupations', "Only metals here and no smearing: occupations = 'fixed' "
            "fails or converges badly for a metal; add occupations = 'smearing', smearing and degauss.")
    pseudoDir = control.get('pseudo_dir', ('', 0))[0]
    if species and occ == 'fixed' and nspin == '1' and 'noncolin' not in system and pseudoDir and pos:
        folder = pseudoDir if pseudoDir.startswith('/') else os.path.join(os.path.dirname(DECK or '.'), pseudoDir)
        total, count = 0.0, {}
        for _, w in pos:
            count[w[0].lower()] = count.get(w[0].lower(), 0) + 1
        for lab, nAtoms in count.items():
            z = valence(os.path.join(folder, labels[lab][2])) if lab in labels and len(labels[lab]) > 2 else None
            if z is None:
                total = None
                break
            total += z * nAtoms
        if total is not None:
            total -= number(val(system, 'tot_charge', '0')) or 0
            if round(total) % 2 and abs(total - round(total)) < 1e-6:
                say('UNSURE', at(system, 'nat', first), 'occupations', 'The electron count is odd ({:g}) with fixed '
                    'occupations and nspin = 1: a closed-shell run needs an even number.  Use smearing, or nspin = 2 '
                    'with tot_magnetization.'.format(total))

    # K_POINTS
    kp = cards.get('K_POINTS')
    if not kp:
        if system:
            say('BAD', first, 'k-points', 'There is no K_POINTS card; pw.x stops without one.')
    else:
        option, rows = kp['option'], kp['rows']
        if option in ('gamma',):
            finding('GOOD', kp['line'], 'k-points', 'K_POINTS gamma: a single k-point.')
        elif option == 'automatic':
            ok = rows and len(rows[0][1]) >= 6 and all(re.fullmatch(r'\d+', x) for x in rows[0][1][:6])
            if not ok:
                say('BAD', rows[0][0] if rows else kp['line'], 'k-points', 'K_POINTS automatic needs six integers: '
                    'the grid nk1 nk2 nk3 and the shift k1 k2 k3 (e.g. "4 4 4 0 0 0").')
            elif any(int(x) < 1 for x in rows[0][1][:3]):
                say('BAD', rows[0][0], 'k-points', 'A k-point grid of zero points in one direction is empty: use at least 1.')
            else:
                finding('GOOD', '{}-{}'.format(kp['line'], rows[0][0]), 'k-points', 'A {} k-point grid.'.format(
                    'x'.join(rows[0][1][:3])))
        else:
            want = rows and re.fullmatch(r'\d+', rows[0][1][0] or '')
            if not want or int(rows[0][1][0]) < 1:
                say('BAD', rows[0][0] if rows else kp['line'], 'k-points', 'The first line of a K_POINTS list is the number of k-points.')
            elif len(rows) - 1 != int(rows[0][1][0]):
                say('BAD', rows[0][0], 'k-points', 'The list says {} k-points but has {} lines.'.format(rows[0][1][0], len(rows) - 1))
            else:
                finding('GOOD', '{}-{}'.format(kp['line'], rows[-1][0]), 'k-points', '{} k-points listed.'.format(rows[0][1][0]))

    # cell
    ibrav = val(system, 'ibrav')
    cell = cards.get('CELL_PARAMETERS')
    if ibrav is not None and re.fullmatch(r'[-+]?\d+', ibrav):
        if int(ibrav) == 0 and not cell:
            say('BAD', at(system, 'ibrav'), 'cell', 'ibrav = 0 takes the cell from a CELL_PARAMETERS card, and there is none.')
        elif int(ibrav) != 0 and cell:
            say('BAD', cell['line'], 'cell', 'CELL_PARAMETERS together with ibrav = {}: pw.x stops with "redundant data '
                'for cell parameters". Use ibrav = 0, or remove the card.'.format(ibrav))
        elif int(ibrav) != 0 and 'celldm' not in ' '.join(k.split('(')[0] for k in system) and 'a' not in system \
                and not any(re.match(r'celldm', k) for k in system):
            say('BAD', at(system, 'ibrav'), 'cell', 'ibrav = {} needs the cell size: celldm(1) (in bohr) or A (in angstrom).'.format(ibrav))
        elif cell:
            finding('GOOD', '{}-{}'.format(cell['line'], cell['rows'][-1][0]) if cell['rows'] else cell['line'], 'cell',
                    'The cell is given by CELL_PARAMETERS (ibrav = 0).')
        else:
            finding('GOOD', at(system, 'ibrav'), 'cell', 'The cell comes from ibrav = {}.'.format(ibrav))

    # The k-point grid and the empty space against the size of the cell.  Surface energies are
    # converged with 10 A of vacuum and 50 A / length k-points for metals (Tran et al., Sci. Data
    # 2016, 3, 160080); 8 A leaves room for a molecule in a box of 10 A.
    axes = geometry(cell, cards['ATOMIC_POSITIONS']) if cell and 'ATOMIC_POSITIONS' in cards else None
    if axes:
        near = ['{} ({:.1f} \u00c5)'.format('abc'[i], x[1]) for i, x in enumerate(axes) if EMPTY < x[1] < 8]
        if near and 'assume_isolated' not in system:
            say('UNSURE', cell['line'], 'vacuum', 'The empty space along {} is less than 8 \u00c5: if it is meant as vacuum '
                'round a molecule or a slab, the copies still feel each other.  About 10 \u00c5 is enough.'.format(
                    ' and '.join(near)))
        grid = None
        if kp and kp['option'] == 'gamma':
            grid, where = [1, 1, 1], kp['line']
        elif kp and kp['option'] == 'automatic' and kp['rows'] and len(kp['rows'][0][1]) >= 3 and \
                all(re.fullmatch(r'[1-9]\d*', x) for x in kp['rows'][0][1][:3]):
            grid, where = [int(x) for x in kp['rows'][0][1][:3]], kp['rows'][0][0]
        if grid:
            # Smearing alone does not make a metal: quartz is often run with it.
            metal = occ == 'smearing' and elems and all(e in METALS for e in elems)
            target = METAL if metal else INSULATOR
            # A metal: coarser than 0.30/A, the "fast" protocol for tests in Nascimento et al.,
            # npj Comput. Mater. 2026, 12, 272.  Warned only well below the recommendation.
            least = 21.0 if metal else 12.5
            coarse = ['{} ({} x {:.1f} \u00c5)'.format('abc'[i], n, x[0]) for i, (n, x) in enumerate(zip(grid, axes))
                      if x[1] <= EMPTY and n * x[0] < least]
            if coarse:
                say('UNSURE', where, 'k-points', 'Few k-points for this cell along {}: points times cell length should '
                    'be about {:.0f} \u00c5 ({}).  Compare with a finer grid.'.format(', '.join(coarse), target,
                    'metals' if metal else 'insulators'))

    # relax needs the ions namelists
    if calc in ('relax', 'md', 'vc-relax', 'vc-md') and 'ions' not in nl:
        say('BAD', at(control, 'calculation'), 'ions', "calculation = '{}' needs an &IONS namelist (it may be empty: "
            "&IONS followed by /); pw.x stops without it.".format(calc))
    if calc in ('vc-relax', 'vc-md') and 'cell' not in nl:
        say('BAD', at(control, 'calculation'), 'cell', "calculation = '{}' needs a &CELL namelist (it may be empty); "
            "pw.x stops without it.".format(calc))


PATH = {'string_method': 's', 'restart_mode': 's', 'nstep_path': 'i', 'num_of_images': 'i', 'opt_scheme': 's',
        'ci_scheme': 's', 'first_last_opt': 'l', 'minimum_image': 'l', 'temp_req': 'r', 'ds': 'r', 'k_max': 'r',
        'k_min': 'r', 'path_thr': 'r', 'use_masses': 'l', 'use_freezing': 'l', 'lfcp': 'l', 'fcp_mu': 'r',
        'fcp_thr': 'r', 'fcp_scheme': 's'}
CHOICES = {'string_method': ('neb', 'smd'), 'restart_mode': ('from_scratch', 'restart'),
           'opt_scheme': ('quick-min', 'broyden', 'broyden2', 'sd', 'langevin'), 'ci_scheme': ('no-ci', 'auto', 'manual')}


def neb(lines, finding):
    """The neb.x parts of the file.  Returns the pw.x input in it, on the same line
    numbers, with the positions of the first image only."""
    clean = [re.sub(r'[!#].*', '', x) for x in lines]
    engine, images, values = [''] * len(lines), [], {}
    section, bad = None, False
    for i, line in enumerate(clean):
        word = (line.split() or [''])[0].upper()
        if word in ('BEGIN', 'END', 'BEGIN_PATH_INPUT', 'END_PATH_INPUT', 'END_ENGINE_INPUT'):
            section = 'path' if word == 'BEGIN_PATH_INPUT' else None
        elif word in ('BEGIN_ENGINE_INPUT', 'END_POSITIONS'):
            section = 'engine'
        elif word == 'BEGIN_POSITIONS':
            section = 'positions'
        elif word in ('FIRST_IMAGE', 'INTERMEDIATE_IMAGE', 'LAST_IMAGE'):
            images.append(dict(name=word, line=i + 1, rows=[]))
            section = 'image'
        elif section == 'engine':
            engine[i] = lines[i]
        elif section == 'image':
            if len(images) == 1:
                engine[i] = lines[i]
            if word != 'ATOMIC_POSITIONS' and len(line.split()) >= 4:
                images[-1]['rows'].append(line.split())
        elif section == 'path':
            for key, value in re.findall(r"([A-Za-z_]\w*)\s*=\s*('[^']*'|\"[^\"]*\"|[^,\s/]+)", line):
                low = key.lower()
                values[low] = (bare(value), i + 1)
                if low not in PATH:
                    finding('UNSURE', i + 1, 'keywords', '"{}" is not a keyword of &PATH that this check knows; '
                            'neb.x stops on an unknown keyword.'.format(key))
                elif not valueOk(PATH[low], value):
                    bad = True
                    finding('BAD', i + 1, 'values', '{} must be {}, not {}.'.format(key, KINDS[PATH[low]], value))
                elif low in CHOICES and bare(value).lower() not in CHOICES[low]:
                    bad = True
                    finding('BAD', i + 1, 'values', '{} must be one of {}.'.format(key, ', '.join(CHOICES[low])))
                else:
                    finding('GOOD', i + 1, 'keywords', 'Known neb.x keyword with a valid value.')
    names = [image['name'] for image in images]
    if names[:1] != ['FIRST_IMAGE'] or names[-1:] != ['LAST_IMAGE'] or len(names) < 2:
        finding('BAD', images[0]['line'] if images else 0, 'path', 'A path needs a FIRST_IMAGE and a LAST_IMAGE block, in this order.')
        return engine
    symbols = [[re.match(r'[A-Za-z]{0,2}', row[0])[0].capitalize() for row in image['rows']] for image in images]
    for image, own in zip(images[1:], symbols[1:]):
        if own != symbols[0]:
            finding('BAD', image['line'], 'path', '{} does not have the atoms of FIRST_IMAGE: every image needs the same '
                    'atoms in the same order.'.format(image['name']))
            return engine
    ends = [[[number(x) for x in row[1:4]] for row in image['rows']] for image in (images[0], images[-1])]
    if ends[0] == ends[1]:
        finding('BAD', images[-1]['line'], 'path', 'The first and the last image are the same structure.')
        return engine
    if bad:
        return engine
    count = values.get('num_of_images')
    if not count or int(count[0]) < max(3, len(images)):
        finding('BAD', count[1] if count else 0, 'path', 'num_of_images counts both ends and must be at least {}.'.format(max(3, len(images))))
    low, high = (number(values.get(key, ('0.1', 0))[0]) for key in ('k_min', 'k_max'))
    if low is not None and high is not None and low > high:
        finding('BAD', values['k_min' if 'k_min' in values else 'k_max'][1], 'path', 'k_min is larger than k_max.')
    finding('GOOD', '{}-{}'.format(images[0]['line'], images[-1]['line']), 'path',
            '{} structures given, each with the same {} atoms.'.format(len(images), len(symbols[0])))
    return engine


def check(lines, told, finding):
    """LINES of the whole file; every pw.x input in it is checked on its own."""
    if any(re.match(r'\s*BEGIN_(?:PATH|ENGINE)_INPUT\b', x, re.I) for x in lines):
        lines = neb(lines, finding)
    for base, chunk in split(lines):
        part(chunk, base, finding)
