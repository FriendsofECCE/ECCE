#!/usr/bin/env python3
"""A Martini 3 membrane from the settings of its dialog in GROMACS Prepare (#1204).

    martini_source.py VALUES OUT

VALUES has a line name=value for each setting (martini_membrane.dlg); Seed places
the water and ions differently, and the lipids too with Start=random mixture.  OUT gets
conf.gro, topol.top with what it includes, index.ndx, and summary.txt, the text
Prepare shows.  The first lines of topol.top say how the system must be run,
for any force field that needs settings of its own:
    ; ECCE-RUN <all|optimize|equilibrate|dynamics> <.mdp name> = <value>
    ; ECCE-RUN group <name> = mol:<molecule> ...
    ; ECCE-WATER <molecule> <water molecules it stands for>
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import martini_bilayer as mb          # noqa: E402

NONE = '(none)'
ROWS = 4
OPTIMIZE_STEPS = 3000
FRAMES = 300
EQUILIBRATE = (0.01, 100000)      # ps, steps: 1 ns
DYNAMICS = (0.02, 1500000)        # 30 ns
#  A random mixture: a short time step while the loose box closes, then long enough for
#  a bilayer, with more frames, as the first clusters come within a few ns.
SETTLE = (0.002, 50000)           # 100 ps
ASSEMBLE = (0.02, 7500000)        # 150 ns
ASSEMBLE_FRAMES = 750
#  ns per day of 3072 beads on two cores of a desktop computer, for the time told.
SPEED = 2400 * 3072
CITE = ('Cite for the force field: P. C. T. Souza et al., Nat. Methods 2021, 18, 382, doi:10.1038/s41592-021-01098-3.',
        'For the lipids: K. B. Pedersen et al., ACS Cent. Sci. 2025, doi:10.1021/acscentsci.5c00755.')
CITE_STEROL = 'For cholesterol: L. Borges-Araujo et al., 2023, doi:10.26434/chemrxiv-2023-lh7bq.'


def pairs(text):
    out = []
    for line in text.splitlines():
        name, equals, value = line.partition('=')
        if equals:
            out.append((name.strip(), value.strip()))
    return out


def number(values, name, kind, default):
    try:
        return kind(float(values.get(name) or default))
    except ValueError:
        raise mb.BuildError('%s: "%s" is not a number' % (name, values[name])) from None


def leaflet(values, side, lipids):
    """[(lipid, number)] of one leaflet from its shares, and a note when they were
    not 100 %.  Largest remainder: the numbers always add up to `lipids`."""
    shares = {}
    for row in range(1, ROWS + 1):
        #  The choice may explain itself: "POPC (one saturated, one unsaturated tail)".
        name = (values.get('%sLipid%d' % (side, row)) or NONE).split(' ')[0]
        share = number(values, '%sShare%d' % (side, row), float, 0)
        if name != NONE and share > 0:
            shares[name] = shares.get(name, 0) + share
    total = sum(shares.values())
    if not total:
        raise mb.BuildError('choose at least one lipid and its share')
    exact = {n: s / total * lipids for n, s in shares.items()}
    counts = {n: int(x) for n, x in exact.items()}
    for name in sorted(exact, key=lambda n: counts[n] - exact[n])[:lipids - sum(counts.values())]:
        counts[name] += 1
    lost = [n for n in counts if not counts[n]]
    note = []
    if abs(total - 100) > 0.05:
        note.append('The shares add up to %g %%; they are taken as parts of the whole.' % total)
    if lost:
        note.append('Too small a share for one lipid among %d, left out: %s.' % (lipids, ', '.join(lost)))
    return [(n, c) for n, c in counts.items() if c], note


def run_lines(temperature, sterol, system, assembly=False):
    """What every step after Prepare must use, from the authors' own .mdp.  The groups
    are those of index.ndx, named so that the editors show them as groups.  The bilayer
    of a random mixture may form along any side, so its box stays a cube."""
    def lines(step, text):
        return ['; ECCE-RUN %s %s = %s' % (step, name, value) for name, value in pairs(text)]
    couple = {}
    for name, value in pairs(mb.dynamics_mdp('', *EQUILIBRATE, temperature, 1, 10, False, sterol,
                                               'isotropic' if assembly else 'semiisotropic')):
        couple[name] = value
    keep = ('tcoupl', 'nsttcouple', 'tc-grps', 'tau_t', 'ref_t', 'pcoupl', 'pcoupltype', 'nstpcouple', 'tau_p', 'ref_p',
            'compressibility', 'comm-mode', 'nstcomm', 'comm-grps', 'nstcalcenergy', 'lincs-order', 'lincs-iter')
    moving = '\n'.join('%s = %s' % (n, couple[n]) for n in keep if n in couple)
    out = ['; ECCE-RUN source = Martini 3'] + lines('all', mb.FORCES)
    for name, members in (('Membrane', True), ('Solvent', False)):
        out.append('; ECCE-RUN group %s = %s' % (name, ' '.join(dict.fromkeys(
            'mol:' + mol.name for mol, _ in system['molecules'] if (mol.name in system['lipids']) == members))))
    out += lines('optimize', 'integrator = steep\nnsteps = %d\nemtol = 100\nemstep = 0.01\n%s' % (
        OPTIMIZE_STEPS, 'define = -DFLEXIBLE\n' if sterol else ''))
    first, then, frames = (SETTLE, ASSEMBLE, ASSEMBLE_FRAMES) if assembly else (EQUILIBRATE, DYNAMICS, FRAMES)
    for step, (dt, count) in (('equilibrate', first), ('dynamics', then)):
        out += lines(step, 'integrator = md\ndt = %g\nnsteps = %d\nnstxout-compressed = %d\n%s' % (dt, count, max(100, count // frames // 100 * 100), moving))
    return out


def assembly_notes(beads):
    length = ASSEMBLE[0] * ASSEMBLE[1] / 1000
    hours = length * beads / SPEED * 24
    return ['The lipids start at random and assemble themselves in the Dynamics task: %g ns, roughly %s on two processor '
            'cores of a desktop computer' % (length, '%.0f hours' % hours if hours >= 1.5 else 'one hour' if hours > 0.75 else 'less than an hour'),
            'Not every start ends in a bilayer: a hole or a bridge of lipids may stay.  Run longer, or build again with '
            'another number of the start',
            'The box stays a cube, so its area per lipid is not that of a membrane at rest; for area and thickness use '
            'a ready bilayer']


def make(values, out):
    lipids = number(values, 'LipidsPerLeaflet', int, 64)
    water = number(values, 'WaterPerLipid', int, 15)
    salt = number(values, 'Salt', float, 0.15)
    temperature = number(values, 'Temperature', float, 310)
    if temperature <= 0:
        raise mb.BuildError('the temperature must be above 0 K')
    upper, said = leaflet(values, '', lipids)
    lower = upper
    assembly = values.get('Start', '').startswith('random')
    if values.get('Leaflets', '').startswith('each') and not assembly:
        lower, more = leaflet(values, 'Lower', lipids)
        said += [n for n in more if n not in said]
    system = (mb.build_random if assembly else mb.build)(mb.FORCEFIELD, upper, water, salt, number(values, 'Seed', int, 1), lower)
    files, _, _ = mb.topology(system, mb.FORCEFIELD)
    sterol = any(mb.is_sterol(mol) for mol, _ in system['molecules'])
    files['topol.top'] = '\n'.join(run_lines(temperature, sterol, system, assembly) + ['; ECCE-WATER W %d' % mb.WATERS_PER_BEAD, '']) + '\n' + files['topol.top']
    files['conf.gro'] = mb.gro(system, 'Martini 3 %s of ' % ('mixture' if assembly else 'bilayer') + ' '.join(system['lipids']))
    files['index.ndx'] = mb.index(system)

    counts = dict(system['counts'])
    beads = sum(len(mol.beads) * len(copies) for mol, copies in system['molecules'])
    text = ['Box %.1f x %.1f x %.1f nm, %d beads.' % (system['box'] + (beads,))]
    same = upper == lower
    if assembly:
        text.append('Lipids, at random: %s.' % ', '.join('%d %s' % (2 * n, name) for name, n in upper))
    for title, one in () if assembly else (('Each leaflet', upper),) if same else (('Upper leaflet', upper), ('Lower leaflet', lower)):
        text.append('%s: %s.' % (title, ', '.join('%d %s' % (n, name) for name, n in one)))
    text.append('Water: %d beads (%d water molecules).' % (counts['W'], counts['W'] * mb.WATERS_PER_BEAD))
    ions = ', '.join('%d %s' % (counts[k], word) for k, word in (('NA', 'sodium'), ('CL', 'chloride')) if counts.get(k))
    text.append('Ions: %s.' % (ions or 'none'))
    said += ['%s%s.' % (n[0].upper(), n[1:]) for n in mb.notes(mb.FORCEFIELD, system, [upper, lower], temperature)]
    if assembly:
        said += [n + '.' for n in assembly_notes(beads)]
    text += ['Note: ' + n for n in said]
    text += [''] + list(CITE) + ([CITE_STEROL] if sterol else [])
    files['summary.txt'] = '\n'.join(text) + '\n'
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    for name, content in files.items():
        (out / name).write_text(content, encoding='utf-8', newline='\n')
    return files['summary.txt']


def main():
    if len(sys.argv) != 3:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    try:
        print(make(dict(pairs(Path(sys.argv[1]).read_text(encoding='utf-8'))), sys.argv[2]), end='')
    except mb.BuildError as exc:
        text = str(exc)
        print(text[0].upper() + text[1:] + '.', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
