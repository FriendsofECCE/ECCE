"""Shared ai.* dictionary, fragment and single-tag-per-line template contract.

Dictionary and template values stay bytes: Perl's byte whitespace and verbatim
passthrough are part of the deck format. Only numeric fields are interpreted.
Resolvers return bytes, or set ``line``/write to ``output`` and return b''.
"""
import errno
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

from pertab import number_to_symbol
from xtb_parse import number, options

WS = b' \t\r\n\f\v'
SYMBOLS = {str(k).encode(): v.encode() for k, v in number_to_symbol.items()}


def numeric(value):
    return number(value.decode('latin1'))


def no_amount(value):
    """True for an amount left empty or 0 (0.0, -0): the user lets the
    code choose, so the directive is left out rather than asking for 0."""
    return re.fullmatch(rb'\s*[+-]?(0+\.?0*|\.0+)?\s*', value or b'') is not None


def scalar(value):
    return ('%.15g' % value).encode('ascii')


def matches(pattern, value):
    return re.search(pattern, value) is not None


def ranges(atoms):
    """Atom numbers from 1, sorted and compressed: b'1-5,9'."""
    out, i, atoms = [], 0, sorted(atoms)
    while i < len(atoms):
        j = i
        while j + 1 < len(atoms) and atoms[j + 1] == atoms[j] + 1:
            j += 1
        out.append(b'%d' % (atoms[i] + 1) + (b'-%d' % (atoms[j] + 1) if j > i else b''))
        i = j + 1
    return b','.join(out)


class GeneratorError(Exception):
    def __init__(self, message, status=errno.ENOTTY):
        # Perl retains the stream ioctl errno when a resolver dies.
        self.message, self.status = message, status


# Generic ##tag## substitution engine -- identical to ai.orca's/ai.gauss16's
# modifyInputFile. Walks the template line by line, replaces ##key## with
# either &key(value) if such a sub exists, else the raw dictionary value,
# else (no match at any level of the dot-separated key) drops the line.
# CONTRACT (same as ai.gauss16's CheckpointFile / ai.orca's ORCABlocks): a
# resolver that wants to emit nothing must set line = b'' itself, because the
# engine only overwrites line when the sub's return value is non-empty.
# Verbose troubleshooting output for the ##tag## substitution engine.
# Every silent-failure bug this project has chased through the input
# generators has one shape: a tag resolves to the empty string, its line is
# dropped, and the setting the user picked is simply not in the deck.  Nothing
# says so -- the script exits 0 and the job runs with different settings than
# the dialog showed.  (The NWChem BP86 case: the dialog offered "BP86 (GGA)",
# the resolver only matched "BP86 (hybrid)", and every such job silently ran
# on the default LDA instead.)
# Set ECCE_AI_DEBUG=1 for one line per tag on STDERR saying what it resolved
# to and, crucially, when it resolved to nothing.  An environment variable
# rather than a switch because these scripts are invoked with a fixed argument
# list from C++, so this needs no C++ change to turn on.
class Generator:
    def __init__(self, code):
        self.code = code
        self.d = {}
        self.atoms = []
        self.count_text = b'0'
        self.cell = []
        self.line = b''

    def value(self, key):
        return self.d.get(key.encode('ascii') if isinstance(key, str) else key, b'')

    def error(self, message, status=errno.ENOTTY):
        raise GeneratorError(b'ai.' + self.code.encode() + b' error: ' + message + b'\n', status)

    def debug(self, message):
        if os.environ.get('ECCE_AI_DEBUG') not in (None, '', '0'):
            sys.stderr.buffer.write(b'[ecce-ai] ' + message + b'\n')

    def read_dict(self, data, dialect=None):
        for line in data.split(b"\n"):
            if dialect == 'gromacs':
                # GROMACS keeps colons and exclamation marks in user MDP
                # lines, and the first dotted suffix wins.
                if re.match(rb'^\s*(?:#|$)', line):
                    continue
            else:
                line = re.sub(rb'\s*!.*$', b'', line)
            if b':' not in line:
                continue
            parts = line.split(b':', 1) if dialect == 'gromacs' else line.split(b':')
            key, value = parts[0].strip(WS), parts[1].strip(WS)
            full = key
            while key:
                if dialect != 'gromacs' or key == full or key not in self.d:
                    self.d[key] = value
                key = key.partition(b'.')[2]

    # The full dictionary from the dialogs and Calculation Editor is logged
    # once at startup: wrong-settings reports need both what was asked for
    # and what reached the deck. read_dict stores every dotted SUFFIX, so a
    # setting appears four or five times. Print only the longest form: a key
    # no other key ends with, or the dump is mostly noise.
    def debug_dict(self):
        if os.environ.get('ECCE_AI_DEBUG') in (None, '', '0'):
            return
        keys = sorted(self.d)
        self.debug(b'dictionary as read from the .param file:')
        for key in keys:
            if not any(other != key and other.endswith(b'.' + key) for other in keys):
                self.debug(b'    %-46s = \'%s\'' % (key, self.d[key]))

    # In a fragment beads (#1202) are dummy atoms with a type of their own; a
    # generator that knows none must not write them as dummies.
    takes_beads = False

    # A generator that writes the periodic cell sets this; the others never see it.
    reads_cell = False

    def check_beads(self, data):
        self.has_beads = re.search(rb'^bead_list:', data, re.M) is not None
        if self.has_beads and not self.takes_beads:
            self.error(b'the structure is made of beads, not atoms, and this code cannot take them')

    def read_frag(self, data):
        self.check_beads(data)
        lines = iter(data.split(b'\n'))
        next(lines, b'')
        symbols, count = False, 0
        for line in lines:
            if line.startswith(b'num_atoms:'):
                self.count_text = line.split()[1]
                count = int(numeric(self.count_text))
            elif line.startswith(b'atom_info:'):
                symbols = b'symbol' in line
            elif line.startswith(b'lattice_vectors:') and self.reads_cell:
                # Fragment::dumpMVM writes these three rows in Angstrom,
                # before num_atoms whenever the fragment has a LatticeDef.
                self.cell = [next(lines, b'').split()[:3] for _ in range(3)]
            elif line.startswith(b'atom_list:'):
                for _ in range(count):
                    row = next(lines, b'').split()
                    row += [b''] * (4 - len(row))
                    symbol = row[0] if symbols else SYMBOLS.get(row[0], b'')
                    self.atoms.append((symbol, row[1:4]))
            elif line.startswith(b'site_label_list:'):
                self.site_labels = [next(lines, b'').strip() for _ in range(count)]

    # b'Element/Site' for every atom: the CIF's label where the structure has
    # one, otherwise element and number.  Many sites would make tables with
    # hundreds of columns, so such a cell keeps its elements only.
    def sites(self, limit=24):
        given = getattr(self, 'site_labels', [])
        given += [b''] * (len(self.atoms) - len(given))
        names = [re.sub(rb'[^A-Za-z0-9_.+*-]', b'_', label) if label not in (b'', b'-') else symbol + b'%d' % (i + 1)
                 for i, ((symbol, _), label) in enumerate(zip(self.atoms, given))]
        if len(set(zip(names, (symbol for symbol, _ in self.atoms)))) > limit:
            names = [symbol for symbol, _ in self.atoms]
        return [symbol + b'/' + name for (symbol, _), name in zip(self.atoms, names)]

    # A resolver that returns b'' is not automatically a bug. A resolver
    # producing several lines either sets line itself or writes straight to
    # output and returns b''. Four outcomes must be distinguished; only the
    # first two are trouble:
    #   line still holds ##tag##: nothing replaced it; literal tag text is
    #                            about to be written into the input deck.
    #   nothing written at all: the line is dropped. Intentional for an optional
    #                            setting, and a silent failure when it is not;
    #                            the message names the setting that vanished.
    #   bytes went to output: the resolver wrote its own output (chemsys and
    #                         friends do this); fine.
    #   line became something else: likewise fine.
    # The output byte count separates dropped lines from output written another
    # way; without it every multiline resolver looks like a silent drop.
    # If a dialog offers a value its resolver has no case for, returning empty
    # can make a job run without the setting. The dictionary and per-tag logs
    # provide both halves of a report: what was asked for and what was emitted.
    # Resolver errors must escape: accepting an incomplete deck hides errors.
    def modify(self, template, dialect=None):
        self.output = open('tmpfile', 'wb')
        newlines = template.count(b'\n')
        with self.output:
            for lineno, line in enumerate(template.split(b'\n')[:-1] if template.endswith(b'\n') else template.split(b'\n'), 1):
                # Preserve a missing final LF on lines the resolver leaves alone.
                self.line = line + (b'\n' if lineno <= newlines else b'')
                tag = re.search(rb'([^#]*)##([^#]*)##(.*)', self.line)
                if dialect == 'gromacs':
                    # This generator replaces the whole line and resolves
                    # only named subs, never dictionary or parent tags.
                    found = re.search(rb'##(\S+)##', self.line)
                    tag = None
                    if found:
                        name = found[1].replace(b'.', b'_').decode('latin1')
                        method = getattr(self, name, None)
                        self.line = (method() or b'') + b'\n' if method else b''
                        if self.line == b'\n':
                            self.line = b''
                if tag:
                    prefix, original, postfix = tag.groups()
                    key = original
                    self.debug(b'tag ##' + key + b'## (template line ' + str(lineno).encode() + b')')
                    while True:
                        name = key.replace(b'.', b'_')
                        method = getattr(self, name.decode('latin1'), None)
                        before = self.output.tell()
                        if method is not None:
                            result = self.resolve(name, method, key)
                            if result is None:
                                if key in self.d:
                                    self.line = self.line.replace(b'##' + original + b'##', self.d[key], 1)
                                elif b'.' in key:
                                    key = key.rsplit(b'.', 1)[0]
                                    self.debug(b'  no &' + name + b'; retrying as ##' + key + b'##')
                                    continue
                                else:
                                    self.debug(b'  ##' + original + b'##: no dictionary value and no resolver -- LINE REMOVED')
                                    self.line = b''
                                break
                            if result:
                                self.debug(b"  ##" + original + b"## -> '" + result + b"'")
                                self.line = prefix + result + postfix + b'\n'
                            else:
                                if b'##' + original + b'##' in self.line:
                                    msg = b'returned EMPTY and nothing replaced the tag -- the literal ##' + original + b'## text will appear in the input file'
                                elif self.output.tell() > before:
                                    msg = b'wrote ' + str(self.output.tell() - before).encode() + b' bytes to the input directly'
                                elif not self.line:
                                    msg = b'returned EMPTY and wrote nothing -- the line was dropped; if that setting was chosen in the GUI, it is NOT in the generated input'
                                else:
                                    msg = b'replaced the line itself'
                                self.debug(b'  ##' + original + b'##: &' + name + b' ' + msg)
                            break
                        if key in self.d:
                            self.line = self.line.replace(b'##' + original + b'##', self.d[key], 1)
                            break
                        if b'.' in key:
                            key = key.rsplit(b'.', 1)[0]
                            self.debug(b'  no &' + name + b'; retrying as ##' + key + b'##')
                        else:
                            self.debug(b'  ##' + original + b'##: no dictionary value and no resolver -- LINE REMOVED')
                            self.line = b''
                            break
                self.output.write(self.line)

    # Perl's undefined resolver return falls back to the raw dictionary value;
    # an empty byte string instead leaves the resolver's line edits intact.
    def resolve(self, name, method, key):
        return method(self.d[key]) if key in self.d else method()

    def flag(self, key, default=0):
        value = self.value(key)
        return default if not value else int(value.lower() in (b'1', b'true', b'yes', b'on'))

    # The solvent menu is the ALPB list; GBSA has fewer solvents and its own
    # spellings, so a solvent it lacks is refused here rather than by xtb.
    def _solvent_options(self):
        model = self.value('ES.Theory.Solvent.Model')
        qcg = self.code == 'crest' and self.value('RunType') == b'Solvation Shell'
        if qcg and not model:
            model = b'ALPB'
        if model in (b'', b'None'):
            return []
        solvent = (self.SolventName() if qcg else self.value('ES.Theory.Solvent.Name')).lower() or b'water'
        if model == b'ALPB':
            return [b'--alpb', solvent]
        if model == b'GBSA':
            gbsa = {s: s for s in (b'acetone', b'acetonitrile', b'benzene', b'ch2cl2', b'chcl3', b'cs2', b'dmf', b'dmso', b'ether', b'methanol', b'thf', b'toluene')}
            gbsa.update({b'water': b'h2o', b'hexane': b'n-hexane'})
            if solvent not in gbsa:
                self.error(b'GBSA has no parameters for ' + solvent + b'; choose ALPB or another solvent')
            if self.code == 'xtb' and gbsa[solvent] in (b'dmf', b'n-hexane') and self.value('Theory') == b'GFN1-xTB':
                self.error(b'GBSA ' + solvent + b' is not parametrized for GFN1-xTB')
            return [b'--gbsa', gbsa[solvent]]
        self.error(b"unknown solvent model '" + model + b"'")

    def SolventOptions(self, *args):
        options = self._solvent_options()
        return options[-1] if options else b''

    def Charge(self, *args):
        return self.value('Charge') or b'0'

    # xTB and CREST count unpaired electrons, the multiplicity minus one.
    def Unpaired(self, *args):
        match = re.search(rb'(\d+)', self.value('ChemSys.Multiplicity'))
        return str(int(match.group(1)) - 1 if match else 0).encode()

    def TitleLine(self, *args):
        return self.value('title').strip(WS) or b'ECCE ' + self.code.encode() + b' calculation'

    def CountLine(self, *args):
        return self.count_text + b'\n' + self.TitleLine()

    # The receptor/ligand split is ecce-docksplit's (#1335), for xtb's
    # docking and CREST's host and guest.  It reads the same .frag this
    # script does and prints the receptor's, then the ligand's, atom ranges;
    # the residue rules do not apply (--no-residues).
    # Checked before the open so the message names the binary; Windows
    # installs it with an .exe the configured path leaves off.
    def dockSplit(self, *args):
        spec = self.value('ES.Runtype.Docking.LigandAtoms')
        prog = os.path.basename(sys.argv[0])
        exe = os.environ.get('ECCE_DOCKSPLIT') or os.path.join(os.environ.get('ECCE_HOME', ''), 'bin', 'ecce-docksplit')
        if os.name == 'nt' and not os.path.exists(exe):
            exe += '.exe'
        if not os.access(exe, os.X_OK):
            self.error(os.fsencode(exe) + b' is missing or not executable', 2)
        try:
            result = subprocess.run([exe, '--frag', self.fragfile, '--atoms', os.fsdecode(spec), '--print', 'both', '--prog', prog, '--no-residues'], stdout=subprocess.PIPE)
        except OSError:
            self.error(b'cannot run ' + os.fsencode(exe))
        if result.returncode:
            # Preserve the splitter's failure status for the Input Checker.
            self.error(b'the receptor/ligand split failed' + (b' (see above)' if result.stdout else b''), result.returncode if result.returncode > 0 else 255)
        lists = []
        for line in result.stdout.splitlines():
            atoms = []
            for part in line.split(b','):
                lo, _, hi = part.partition(b'-')
                atoms.extend(range(int(lo) - 1, int(hi or lo)))
            lists.append(atoms)
        return lists

    def chemsys(self, *args):
        if not self.atoms:
            self.error(b'Fragment has no atoms!')
        for symbol, coords in self.atoms:
            if symbol == b'X':
                self.error(b'the potential has no dummy atom' if self.code == 'mlp' else self.code.encode() + b' has no dummy atom')
            self.output.write(b'%-2s  %14.9f  %14.9f  %14.9f\n' % ((symbol,) + tuple(numeric(c) for c in coords)))
        self.line = b''
        return b''

    def _prepare(self):
        pass

    def run(self):
        values = {}
        flags, _ = options(':n:t:pfbcqeshv', sys.argv[1:], values)
        if 'h' in flags or not values.get('t') and 'v' not in flags:
            sys.stdout.buffer.write(('Usage: ai.%s -p -f -n <basename> -t <template>\nOptions:    -h        this help\n            -v        version\n' % self.code).encode())
            return
        if 'v' in flags:
            sys.stdout.buffer.write(b'Revision: 1 \n')
            return
        base = values.get('n') or ''
        self.fragfile = base + '.frag' if 'f' in flags else ''
        self.confile = base + '.con' if 'c' in flags else ''
        files = [base + '.param' if 'p' in flags else '', self.fragfile]
        data = []
        for filename in files:
            try:
                if not filename:
                    raise FileNotFoundError(errno.ENOENT, os.strerror(errno.ENOENT))
                data.append(Path(filename).read_bytes())
            except OSError as exc:
                # xTB's original open diagnostic names MOPAC too.
                code = self.code
                self.code = 'mopac' if code == 'xtb' else code
                self.error(b"Couldn't open " + os.fsencode(filename), exc.errno)
        self.read_dict(data[0])
        self.debug_dict()
        self.read_frag(data[1])
        self._prepare()
        try:
            template = Path(values['t']).read_bytes()
        except OSError:
            template = b''
        self.modify(template)
        # Close the source before replacing it, including on Windows.
        if self.code in ('mopac', 'qe', 'cp2k'):
            target = Path(values['t'])
            if target.is_dir():
                target = target / 'tmpfile'
            try:
                shutil.copyfile('tmpfile', str(target))
            except OSError as exc:
                raise GeneratorError(b'Input generator error: Could not write generated input ' + os.fsencode(values['t']) + b': ' + os.strerror(exc.errno).encode() + b'\n', exc.errno)
            try:
                os.unlink('tmpfile')
            except OSError as exc:
                raise GeneratorError(b'Input generator error: Could not remove temporary input tmpfile: ' + os.strerror(exc.errno).encode() + b'\n', exc.errno)
        else:
            try:
                os.replace('tmpfile', values['t'])
            except OSError:
                pass


def main(generator):
    try:
        generator.run()
    except GeneratorError as exc:
        sys.stderr.buffer.write(exc.message)
        sys.exit(exc.status)
