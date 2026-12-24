#!/usr/bin/env python3
"""The run settings a topology asks for, for the GROMACS task editors and the checks.

    gmx_run_lines.py MODEL TOPOLOGY NEWMODEL

A force field with settings of its own has them as comments in the topology:
    ; ECCE-RUN source = <name for the user>
    ; ECCE-RUN <all|optimize|equilibrate|dynamics> <.mdp name> = <value>
    ; ECCE-RUN group <name> = <residues or mol:molecule ...>
    ; ECCE-RUN note = <a sentence for the user>
gmx_force_fields.ini has them for the force fields of pdb2gmx; Prepare writes those
into the topology (for_prepare), the checks also know the force field of a topology
without such lines (known).
MODEL is the editor's model with its default settings; NEWMODEL gets it with those
of the topology, each in the field the user sees, the rest as extra .mdp lines.
Prints one line for the message area; without such lines prints nothing and
writes nothing.  Values are in GROMACS's own units.
"""
import configparser
import re
import sys
from fnmatch import fnmatchcase
from pathlib import Path
from xml.sax.saxutils import escape

STEPS = {'ecceMdOptimize': 'optimize', 'ecceMdEquilibrate': 'equilibrate', 'ecceMdDynamics': 'dynamics'}
LINE = re.compile(r'^\s*;\s*ECCE-RUN\s+(?:(all|optimize|equilibrate|dynamics|group)\s+)?([^\s=]+)\s*=\s*(.*?)\s*$')

#  What GROMACS does without a line; these need no extra line either.
DEFAULTS = {'cutoff-scheme': 'verlet', 'pbc': 'xyz', 'vdwtype': 'cut-off', 'vdw-modifier': 'potential-shift',
            'epsilon-r': '1', 'epsilon-rf': '0', 'verlet-buffer-tolerance': '0.005', 'rlist': '1', 'nstlist': '10',
            'coulombtype': 'cut-off', 'coulomb-modifier': 'potential-shift', 'rcoulomb': '1', 'rvdw': '1',
            'constraints': 'none', 'comm-mode': 'linear', 'tcoupl': 'no', 'pcoupl': 'no', 'pcoupltype': 'isotropic',
            'dispcorr': 'no', 'rvdw-switch': '0', 'rcoulomb-switch': '0', 'tc-grps': 'system', 'dt': '0.001',
            'lincs-order': '4', 'lincs-iter': '1'}
#  The force field's own; the rest (length, temperature, output) is the user's choice.
CHECKED = ('coulombtype', 'coulomb-modifier', 'rcoulomb', 'rcoulomb-switch', 'epsilon-r', 'epsilon-rf', 'vdwtype',
           'vdw-modifier', 'rvdw', 'rvdw-switch', 'dispcorr', 'rlist', 'verlet-buffer-tolerance', 'constraints',
           'lincs-order', 'lincs-iter', 'pcoupltype', 'tc-grps', 'dt')
SAME = {'cutoff': 'cut-off', 'potential-shift-verlet': 'potential-shift', 'hbonds': 'h-bonds', 'allbonds': 'all-bonds', 'none': 'none'}


def key(name):
    return name.lower().replace('_', '-')


def plain(value):
    """For comparing: numbers by value, words in any case."""
    out = []
    for word in value.lower().split():
        try:
            out.append('%.6g' % float(word))
        except ValueError:
            out.append(SAME.get(word, word))
    return ' '.join(out)


class Lines:
    """The ; ECCE-RUN lines of a topology."""
    def __init__(self, text):
        self.source, self.note, self.groups, self.steps = '', '', [], {}
        for line in text.splitlines():
            m = LINE.match(line)
            if not m:
                continue
            step, name, value = m.groups()
            if step == 'group':
                self.groups.append((name, value))
            elif step:
                self.steps.setdefault(step, {})[key(name)] = value
            elif name == 'source':
                self.source = value
            elif name == 'note':
                self.note = value

    def step(self, name):
        return dict(self.steps.get('all', {}), **self.steps.get(name, {}))


TABLE = Path(__file__).resolve().parent / 'gmx_force_fields.ini'
TEXTS = ('name', 'use', 'note', 'source', 'not found')
INCLUDE = re.compile(r'(?m)^\s*#include\s+["<](?:[^">]*/)?([^"/>]+)\.ff/forcefield\.itp[">]')


def for_prepare(ff):
    """What follows "; ECCE-RUN " in the topology of a force field, named as pdb2gmx does;
    [] if the table does not have it or keeps it as information only."""
    table = configparser.ConfigParser(interpolation=None, delimiters=('=',))
    table.optionxform = str
    table.read(TABLE, encoding='utf-8')
    for section in table.sections():
        if not any(fnmatchcase(ff.lower(), pattern) for pattern in section.split()):
            continue
        own = table[section]
        if not own.getboolean('use'):
            return []
        out = ['source = ' + own['name'].replace('{set}', re.sub('^gromos', '', ff.lower()).upper())]
        if own.get('note'):
            out.append('note = ' + own['note'])
        for name, value in own.items():
            if name == 'constraints':       # a minimisation is not what the papers describe
                out += ['%s %s = %s' % (step, name, value) for step in ('equilibrate', 'dynamics')]
            elif name not in TEXTS:
                out.append('all %s = %s' % (name, value))
        return out
    return []


def cutoff_differs(mdp, text):
    """For a topology that includes a force field of our table: (its name, [what a run has
    and what the force field was made with]); None for any other topology.  Only the van
    der Waals cut-off and its switch count: with PME the electrostatic cut-off moves work
    from one sum to the other, and the rest is the user's choice."""
    m = INCLUDE.search(text)
    if not m:
        return None
    lines = Lines(''.join('; ECCE-RUN %s\n' % line for line in for_prepare(m[1])))
    asked = lines.step('all')
    if 'rvdw' not in asked:
        return None
    out = []
    has, wanted = one(mdp.get('rvdw', DEFAULTS['rvdw'])), float(asked['rvdw'])
    if has is not None and abs(has - wanted) > 0.0501:
        out.append('it was made for a van der Waals cut-off of %g nm, this run has %g nm' % (wanted, has))
    if 'rvdw-switch' in asked and plain(mdp.get('vdw-modifier', '')) not in ('force-switch', 'potential-switch') \
            and plain(mdp.get('vdwtype', '')) not in ('switch', 'shift'):
        out.append('its van der Waals force is switched off from %s nm on (vdw-modifier = %s), in this run it is not'
                   % (asked['rvdw-switch'], asked['vdw-modifier']))
    return lines.source, out


class Model:
    """The editor's XML: a section of tags, one line each, a tag missing for a default."""
    def __init__(self, text):
        self.text = text

    def set(self, section, tag, value):
        m = re.search(r'(?s)<%s>.*?</%s>' % (section, section), self.text)
        if not m:
            return
        line = '    <%s>%s</%s>\n' % (tag, escape(str(value)).replace('\n', '&#10;'), tag)
        part = re.sub(r'[ \t]*<%s>[^<]*</%s>[ \t]*\n?' % (tag, tag), '', m[0])
        end = part.rindex('</')
        end = part.rindex('\n', 0, end) + 1
        self.text = self.text[:m.start()] + part[:end] + line + part[end:] + self.text[m.end():]


def one(value):
    """The number a setting has for every group or direction, or None."""
    words = value.split()
    if len(words) == 6 and all(float(w) == 0 for w in words[3:]):
        words = words[:3]
    try:
        return float(words[0]) if words and len({float(w) for w in words}) == 1 else None
    except ValueError:
        return None


def take(model, lines, step):
    """Put the settings where the user sees them."""
    left = lines.step(step)
    moving = step in ('equilibrate', 'dynamics')

    def pull(name, *accepted):
        """The value if the field can hold it; it is then no extra line."""
        value = left.get(name)
        if value is None or (accepted and plain(value) not in accepted):
            return None
        return left.pop(name)

    def number(name, section, tag, factor=1):
        value = one(left[name]) if name in left else None
        if value is not None:
            del left[name]
            model.set(section, tag, '%.10g' % (value * factor))

    pull('integrator')
    kind = pull('coulombtype', 'pme', 'reaction-field')
    if kind:
        model.set('Interaction', 'InteractionOption', 0 if kind.lower() == 'pme' else 1)
    cut = {plain(left[n]) for n in ('rcoulomb', 'rvdw') if n in left}
    if len(cut) == 1 and 'rcoulomb' in left:
        model.set('Interaction', 'ShortRangeCutoff', plain(left.pop('rcoulomb')))
        left.pop('rvdw', None)
    number('nstlist', 'Interaction', 'ShortListUpdateFrequency')
    bonds = pull('constraints', 'none', 'h-bonds', 'all-bonds')
    if bonds:
        model.set('Constraints', 'UseSHAKE', 0 if plain(bonds) == 'none' else 1)
        if plain(bonds) == 'all-bonds':
            model.set('Constraints', 'AllBonds', 1)
    if 'define' in left:
        model.set('Interaction', 'GmxDefines', left.pop('define'))
    if step == 'optimize':
        number('nsteps', 'Optimize', 'SDMaxIterations')
        number('emtol', 'Optimize', 'SDTolerance')
        number('emstep', 'Optimize', 'SDInitialStepSize')
    if moving:
        number('dt', 'Dynamics', 'TimeStep')
        if 'nsteps' in left:
            model.set('Dynamics', 'EquilibrationSteps', 0)
            number('nsteps', 'Dynamics', 'DataSteps')
        if 'nstxout-compressed' in left:
            every = left.pop('nstxout-compressed')
            model.set('Files', 'WriteTrajectory', 1)
            for tag in ('CoordinatesSoluteFreq', 'CoordinatesSolventFreq'):
                model.set('Files', tag, every)
        names = ' '.join(name for name, _ in lines.groups)
        if lines.groups:
            model.set('Interaction', 'GmxGroups', '\n'.join('%s = %s' % g for g in lines.groups))
        for setting, tag in (('tc-grps', 'GmxTcGroups'), ('comm-grps', 'GmxComGroups')):
            if lines.groups and left.get(setting, '').split() == names.split():
                del left[setting]
                model.set('Interaction', tag, 1)
        coupling = pull('tcoupl', 'v-rescale', 'no')
        if coupling:
            model.set('Dynamics', 'UseNVT', 0 if coupling.lower() == 'no' else 1)
        #  With groups the fields cannot name, all three stay together.
        if 'tc-grps' not in left:
            number('ref-t', 'Dynamics', 'NVTTemperature')
            number('tau-t', 'Dynamics', 'SolventRxTime')
        barostat = pull('pcoupl', 'c-rescale', 'berendsen', 'parrinello-rahman', 'no')
        if barostat:
            kinds = ('c-rescale', 'berendsen', 'parrinello-rahman')
            on = barostat.lower() in kinds
            model.set('Dynamics', 'UseNPT', 1 if on else 0)
            if on:
                model.set('Interaction', 'GmxBarostat', kinds.index(barostat.lower()))
        shape = pull('pcoupltype', 'isotropic', 'semiisotropic', 'anisotropic')
        if shape:
            model.set('Interaction', 'GmxPcoupltype',
                      ('isotropic', 'semiisotropic', 'anisotropic').index(shape.lower()))
        number('nstpcouple', 'Interaction', 'GmxNstpcouple')
        number('ref-p', 'Dynamics', 'NPTPressure', 1e5)          # the model has Pa
        number('tau-p', 'Dynamics', 'NPTRxTime')
        number('compressibility', 'Dynamics', 'Compressibility', 1e-5)
        if 'nstcomm' in left:
            model.set('Dynamics', 'RemoveCM', 1)
            number('nstcomm', 'Dynamics', 'RemoveCMFreq')
    extra = ['%s = %s' % (name, value) for name, value in left.items()
             if name not in DEFAULTS or plain(value) != plain(DEFAULTS[name])]
    if extra:
        model.set('Interaction', 'GmxExtraMdp', '\n'.join(extra))


def differences(mdp, text):
    """What a run (its .mdp as {name: value}) does otherwise than its topology asks:
    (the force field, [(setting, value, wanted)]).  The .mdp does not name its task,
    so a setting on which Equilibrate and Dynamics differ is right as either."""
    lines = Lines(text)
    if not lines.steps:
        return lines.source, []
    minimise = plain(mdp.get('integrator', 'md')) in ('steep', 'cg', 'l-bfgs')
    names = ('optimize',) if minimise else ('equilibrate', 'dynamics')
    if not minimise and plain(mdp.get('nsteps', '0')) == '0':
        names = ('energy',)
    wanted = [lines.step(name) for name in names]
    out = []
    for name in CHECKED:
        asked = [w[name] for w in wanted if name in w]
        if not asked:
            continue
        has = mdp.get(name, DEFAULTS.get(name, ''))
        if name == 'rvdw-switch' and plain(mdp.get('vdw-modifier', '')) not in ('force-switch', 'potential-switch') \
                and plain(mdp.get('vdwtype', '')) not in ('switch', 'shift'):
            continue                        # not used, and the modifier is named already
        if name == 'dt':
            longest = max(asked, key=float)
            if float(plain(has) or 0) > float(longest) * 1.001:
                out.append((name, has, 'at most ' + longest))
        elif plain(has) not in [plain(a) for a in asked]:
            out.append((name, has, asked[-1]))
    return lines.source, out


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    text = Path(sys.argv[1]).read_text(encoding='utf-8').rstrip('\0')
    lines = Lines(Path(sys.argv[2]).read_text(encoding='latin-1'))
    if not lines.steps and not lines.groups:
        return
    task = re.search(r'<TaskType>\s*(\w+)', text)
    model = Model(text)
    take(model, lines, STEPS.get(task[1] if task else '', 'all'))
    Path(sys.argv[3]).write_text(model.text, encoding='utf-8')
    print('The settings for %s were taken over from the topology. They are shown on the tabs, and you can change them.%s'
          % (lines.source or 'this force field', ' ' + lines.note if lines.note else ''))


if __name__ == '__main__':
    main()
