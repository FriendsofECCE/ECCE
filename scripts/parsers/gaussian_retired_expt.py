"""Shared importer implementation for retired Gaussian 94/98/03/09 outputs.

Each version-specific Gaussian-*.expt script supplies its own NAME_TO_BASIS
table and a small version-config dict so the retired scripts keep their exact
legacy byte contracts without duplicating the parser body four times.
"""
import os
import re
import subprocess
import sys

from nwchem_parse import WS, at, chomp, match, numeric, write
from pertab import atomicSymbol
from xtb_parse import options


def usage():
    write(b'Usage: gaussian-94.expt <logfile>\nOptions:    -h        this help\n'
          b'            -v        version\n')
    return 1


class RetiredGaussianImporter:
    def __init__(self, source, filename, name_to_basis, config):
        self.source = source
        self.filename = filename
        self.name_to_basis = name_to_basis
        self.cfg = config
        self.method = self.basis = self.basisData = b''
        self.sphericalBasis = b''
        self.charge = self.multiplicity = None
        self.title = None
        self.guiDict = b''
        self.theoryCat = b''
        self.atomList = set()
        self.centerSymbols = {}
        self.genNamedBasis = {}
        self.useNameBasis = 0
        self.natoms = 0
        self.molecule = b''

    # The stars also occur in GEN basis data and population analysis. Validate
    # the first header before trusting any of the later sections.
    def skip_header(self):
        for line in self.source:
            if b'******' in line:
                line = self.source.readline()
                found = match(rb'Gaussian (\d\d):\s+([^-]+)-', line)
                if not found:
                    return line
                self.version, self.architecture = found.groups()
                self.source.readline()
                self.source.readline()
                break
        return None

    # LINK 0 ends at the root-command dash bar, which is consumed.
    def link0(self):
        ignore_nproc_ack = self.cfg['ignore_will_use_up_to']
        for line in self.source:
            if line.startswith(b' --'):
                break
            mem = match(rb'%Mem=(\d+)(..)?', line, re.I)
            proc = match(rb'%(N|n)(P|p)roc=(\d+)', line)
            if mem:
                self.memory = mem[1]
            elif proc:
                self.numProc = proc[3]
            elif match(rb'chk', line, re.I):
                pass
            elif ignore_nproc_ack and b'Will use up to' in line:
                pass
            else:
                write(b'Unknown LINK 0 Command: ' + line)

    def route(self):
        remainder = b''
        for line in self.source:
            if line.startswith(b' --'):
                break
            line = re.sub(rb'![^!]*$', b'', line).lower()
            if match(rb'\s*#(t|p|n)?\s*([^\s]*)\s*', line):
                flag = match(rb'\s*#(t|p|n)?', line)
                line = line[:flag.start()] + line[flag.end():]
                if flag[1] == b't':
                    write(b'Warning: Terse Output Will Reduce Parsability=\n'
                          b'         Please Specify #P in the Future\n')
                if b'/' in line:
                    self.method, remainder = line.split(b'/', 1)
                    found = match(rb'\s*([^\s]*)\s*', remainder)
                    self.basis = found[1]
                    basistype = match(rb'\s*([^\s]*)\s*([^\s]*)\s*', remainder)[2]
                    remainder = remainder[found.end():]
                    self.sphericalBasis = b'true' if match(rb'5d|7f', basistype, re.I) else b'false'
                elif match(rb'chkbas', line, re.I):
                    self.method = match(rb'(.*)chkbas(.*)', line)[1]
                    found = match(rb'\s*([^\s])\s*', line)
                    self.basis = found[1] if found else b''
                    remainder = b'1' if found else b''
                else:
                    self.method = remainder = line
            self.method = self.method.lstrip(WS)
            self.other_options(remainder)

    def other_options(self, line):
        self.runType = b'Energy'
        for pattern, kind in [(rb'opt.*freq|freq.*opt', b'GeoVib'), (b'opt', b'Geometry'),
                              (b'freq', b'Vibration'), (b'pol', b'Polarizability'),
                              (b'nmr', b'Magnetic'), (b'force', b'Gradient')]:
            if match(pattern, line, re.I):
                self.runType = kind
                break

    def times(self, start=False):
        dash = self.cfg['start_time_dash']
        for line in self.source:
            if start and line.startswith(dash):
                break
            if match(rb's*Leave\s+Link', line):
                found = match(rb'\s+at\s+([^,]*),', line)
                parts = (found[1] if found else b'').split()
                date = at(parts, 1) + b' ' + at(parts, 2) + b', ' + at(parts, 4)
                setattr(self, 'startDate' if start else 'endDate', date)
                setattr(self, 'startTime' if start else 'endTime', at(parts, 3))

    def title_charge(self):
        for line in self.source:
            if match(rb'Symbolic (z|Z)-matrix:', line):
                if self.title is None:
                    self.title = self.filename
                break
            if self.title is None:
                self.title = line.strip(WS)
                break
        self.read_charge(self.source.readline())

    def read_charge(self, line):
        found = match(rb'Charge\s*=\s*(-?\d+)\s+Multiplicity\s*=\s*(\d+)', line)
        if found:
            self.charge, self.multiplicity = found.groups()
            return True
        return False

    def scan_charge(self):
        pos = self.source.tell()
        for line in self.source:
            if self.read_charge(line):
                break
        self.source.seek(pos)

    # Prefer Standard, then Input, then Z-Matrix orientation. Unlike Gaussian 16,
    # the retired importers do not parse Full point group or Standard basis, and
    # keep partial tables without rollback.
    def geometry(self):
        atom_section = b''
        resume = None
        found_geometry = False
        center_num = b''
        use_natoms = self.cfg['count_atoms_with_natoms']
        five_col = self.cfg['g94_five_col_geom']
        xyz_indices = (2, 3, 4) if five_col else (3, 4, 5)
        for orientation in (b'Standard orientation', b'Input orientation', b'Z-Matrix orientation'):
            if orientation != b'Standard orientation':
                self.source.seek(0)
            for line in self.source:
                if orientation not in line:
                    continue
                for _ in range(4):
                    self.source.readline()
                self.molecule = b'title:\t' + (self.title or b'') + b'\ntype:\tmolecule\ncharge:\t' + self.charge + b'\n'
                atom_section = b'atom_info:\tsymbol cart\natom_list:\n'
                if use_natoms:
                    self.natoms = 0
                for row in self.source:
                    if row.startswith(b' --'):
                        break
                    parts = row.lstrip(WS).split()
                    center_num = at(parts, 0)
                    number = numeric(at(parts, 1))
                    if number > 0:
                        symbol = at(atomicSymbol, int(number)).encode('ascii')
                        self.centerSymbols[numeric(center_num, True)] = symbol
                        if use_natoms:
                            self.natoms += 1
                        atom_section += b' ' + symbol + b' ' + b' '.join(at(parts, i) for i in xyz_indices) + b'\n'
                        self.atomList.add(symbol)
                found_geometry = True
                if resume is None:
                    resume = self.source.tell()
            if resume is not None:
                self.source.seek(resume)
            if found_geometry:
                break
        if use_natoms:
            count_text = b'%d' % self.natoms if found_geometry else b''
        else:
            count_text = center_num
        self.molecule += b'num_atoms:\t' + count_text + b'\n' + atom_section

    def general_basis(self):
        started = any_centers = False
        groups = []
        current = None
        self.useNameBasis = 0
        self.genNamedBasis = {}
        for line in self.source:
            if b' basis functions ' in line:
                break
            found = match(rb'General basis read from cards:\s*\((.*)\)\s*', line)
            if found:
                started = True
                self.basisData = line
                if match(rb'(6D|10F|15G|21H|28I)', found[1]):
                    self.sphericalBasis = b'false'
                elif match(rb'(5D|7F|9G|11H|13I)', found[1]):
                    self.sphericalBasis = b'true'
            elif started:
                if b'Centers:' in line:
                    any_centers = True
                self.basisData += line
                found = match(rb'^\s*Centers:\s*(.*?)\s*$', line)
                if found:
                    if current is None:
                        current = dict(centers=[], name=None, numeric=False, other=False)
                    current['centers'].extend(found[1].split())
                elif b'****' in line:
                    if current is not None:
                        groups.append(current)
                    current = None
                elif current is not None:
                    if b'Exponent=' in line or b'Coefficients=' in line:
                        current['numeric'] = True
                    elif match(rb'^\s*(\S+)\s*$', line):
                        if current['name'] is not None:
                            current['other'] = True
                        else:
                            current['name'] = match(rb'^\s*(\S+)\s*$', line)[1]
                    elif match(rb'^\s*\S+\s+\d+\s+[\d.]+\s*$', line):
                        current['numeric'] = True
                    else:
                        current['other'] = True
        if not any_centers:
            self.basisData = b''
            return
        named = sum(not g['other'] and not g['numeric'] and g['name'] is not None for g in groups)
        if not named:
            return
        if named != len(groups):
            write(b'Basis: The GEN basis specification mixes named basis set library references with explicit primitive data (or with cards this parser does not recognize).  ECCE cannot represent that combination, so no basis set was imported.\n')
            self.basisData = b''
            return
        elements = {}
        for group in groups:
            name = group['name']
            library = self.name_to_basis.get(name.lower().strip(WS))
            if library is None:
                write(b'Basis: The GEN basis specification references basis set "' + name + b'", which is not in the ECCE basis set library.  No basis set was imported.\n')
                self.basisData = b''
                return
            for center in group['centers']:
                symbol = self.centerSymbols.get(numeric(center, True))
                if symbol is None:
                    write(b'Basis: The GEN basis specification assigns a basis set to center ' + center + b', which has no matching atom in the parsed geometry.  No basis set was imported.\n')
                    self.basisData = b''
                    return
                if symbol in elements and elements[symbol] != library:
                    write(b'Basis: The GEN basis specification assigns more than one basis set (' + elements[symbol] + b' and ' + library + b') to element ' + symbol + b'.  ECCE assigns basis sets per element, not per atom, so no basis set was imported.\n')
                    self.basisData = b''
                    return
                elements[symbol] = library
        for symbol in sorted(self.atomList):
            if symbol not in elements:
                write(b'Basis: The GEN basis specification does not assign a basis set to element ' + symbol + b'.  No basis set was imported.\n')
                self.basisData = b''
                return
        self.genNamedBasis = elements
        self.useNameBasis = 2

    def convert_basis(self):
        found = None
        if b'gen' in self.basis:
            found = match(rb'_?([^_]+)?_?([^_]+)_([^(_|\.log|\.out)]+)(\.(log|out)$)?', self.filename)
            if not found and not self.basisData:
                found = match(rb'_?([^_]+)?_?([^_]+)_([^_]+)', self.title or b'')
        if found:
            choices = [found[i] or b'' for i in (1, 2, 3)]
            write(b'Could Convert Basis To "' + b'" or "'.join(choices) + b'"\n')
            for choice in choices:
                if choice in self.name_to_basis:
                    self.basis = self.name_to_basis[choice]
                    break
        elif match(rb'^shc|^cep|^6-21', self.basis):
            write(b'Basis: Basis Set ' + self.basis + b' Not in EMSL Data Set\n')
            self.basis = b''
        else:
            self.basis = re.sub(rb'^[Dd]95[Vv]', b'sv (dunning-hay)', self.basis)
            self.basis = re.sub(rb'^[Dd]95', b'dz (dunning)', self.basis)
            self.basis = self.basis.replace(b'(d)', b'*', 1).replace(b'(d,p)', b'**', 1)

    def save(self):
        root = re.sub(rb'\.[^.]*$', b'', self.filename)
        if self.title is not None:
            self.title = self.title.replace(b'|', b' ')
        with open(root + b'.param', 'wb') as out:
            for key, name, free in [('title', 'title', True), ('version', 'version', False),
                    ('architecture', 'architecture', False), ('memory', 'memory', False),
                    ('nproc', 'numProc', False), ('Category', 'theoryCat', False),
                    ('Theory', 'theory', False), ('RunType', 'runType', False),
                    ('charge', 'charge', False), ('ES.ChemSys.Multiplicity', 'multiplicity', False),
                    ('StartDate', 'startDate', True), ('StartTime', 'startTime', True),
                    ('EndDate', 'endDate', True), ('EndTime', 'endTime', True)]:
                value = getattr(self, name, None)
                if value is not None and (name != 'theoryCat' or value):
                    out.write(key.encode('ascii') + b':\t' + (b'\\|' if free else b'') + (value.replace(b'|', b' ') if free else value) + b'\n')
            if self.guiDict:
                out.write(self.guiDict + b'\n')
            if self.sphericalBasis == b'true':
                out.write(b'SphericalBasis:\tTRUE\n')
        with open(root + b'.frag', 'wb') as out:
            out.write(self.molecule)
        if not self.basisData:
            return
        if self.useNameBasis == 0:
            translator = os.path.join(os.fsencode(os.environ.get('ECCE_HOME', '')), b'scripts/parsers/gaussian-942std')
            if os.access(translator, os.R_OK):
                with open(root + b'.gbs.tmp', 'wb') as out:
                    out.write(self.basisData)
                # No shell: the install folder can hold a space.
                sys.stdout.flush()
                with open(root + b'.gbs', 'wb') as out:
                    subprocess.call([sys.executable, os.fsdecode(translator), os.fsdecode(root) + '.frag',
                                     os.fsdecode(root) + '.gbs.tmp', 'import'], stdout=out)
            return
        if os.path.isfile(root + b'.gbs'):
            os.remove(root + b'.gbs')
        if self.useNameBasis == 2:
            elements = self.genNamedBasis
            prefix = b''
        else:
            name = self.basisData.strip(WS).lower()
            if self.cfg['normalize_named_basis_parens']:
                name = name.replace(b'(d,p)', b'**', 1).replace(b'(d)', b'*', 1)
            if name not in self.name_to_basis:
                return
            elements = {symbol: self.name_to_basis[name] for symbol in self.atomList}
            prefix = b'  '
        kind = b'spherical' if self.sphericalBasis == b'true' else b'cartesian'
        with open(root + b'.gbs', 'wb') as out:
            out.write(b'NameBasis\nbasis "ao basis" ' + kind + b'\n')
            for symbol in sorted(elements):
                out.write(prefix + symbol + b' library "' + elements[symbol] + b'"\n')
            out.write(b'END\nEndNameBasis\n')

    def input_line_count(self):
        pos = self.source.tell()
        self.source.seek(0)
        data = self.source.read(pos)
        self.source.seek(pos)
        return data.count(b'\n') + (1 if data and not data.endswith(b'\n') else 0)

    def run(self):
        bad_header = self.skip_header()
        if bad_header is not None:
            message = b'Apparently not a Gaussian log file. Failed at ' + bad_header
            if not message.endswith(b'\n'):
                message += (b' at ' + os.fsencode(sys.argv[0]) + b' line '
                            + str(self.cfg['header_die_line']).encode('ascii')
                            + b', <INPUT> line ' + str(self.input_line_count()).encode('ascii') + b'.\n')
            sys.stderr.buffer.write(message)
            return 255 if not bad_header.endswith(b'\n') else 25
        self.link0()
        self.route()
        self.times(start=True)
        self.title_charge()
        if self.charge is None:
            self.scan_charge()
        if self.charge is None:
            self.charge, self.multiplicity = b'0', b'1'
        self.geometry()
        if self.cfg['exit_on_empty_geom'] and not self.natoms:
            self.source.seek(0)
            why = b'no reason found in the output file'
            for line in self.source:
                found = match(rb'QPErr --- (.*)', line)
                if found:
                    why = found[1]
                    break
                if b'Error termination' in line:
                    why = chomp(line)
                    break
            write(b'No molecular geometry found in ' + self.filename + b' -- Gaussian reported: ' + why + b'\n')
            return 1
        if match(rb'gen', self.basis, re.I):
            self.general_basis()
        elif self.cfg['always_name_basis_else'] or not match(rb'^\s*$', self.basis):
            self.useNameBasis = 1
            self.basisData = self.basis
        self.convert_method()
        self.convert_basis()
        self.times()
        self.save()
        return 0

    def convert_method(self):
        method, multiplicity, basis = self.method, self.multiplicity, self.basis
        tmptheory = b'unknown'
        if basis != b'':
            if match(b'hf', method):
                tmptheory = b'hf'
                self.theoryCat = b'SCF'
            elif match(b'mp', method):
                if match(b'mp2', method):
                    tmptheory = b'mp2'
                elif match(b'mp3', method):
                    tmptheory = b'mp3'
                elif match(b'mp4', method):
                    if match(b'sdq', method):
                        tmptheory = b'mp4(sdq)'
                    elif match(b'dq', method) and not match(b'sdq', method):
                        tmptheory = b'mp4(dq)'
                    else:
                        tmptheory = b'mp4'
                elif match(b'mp5', method):
                    tmptheory = b'mp5'
                if match(b'fc', method) or match(b'rw', method):
                    tmptheory = tmptheory + b'(fc)'
                self.theoryCat = b'MP'
            elif match(b'cc', method):
                if match(b'ccd', method):
                    tmptheory = b'ccd'
                elif match(b'ccsd', method):
                    if (match(b't', method) and not match(b't1d', method)) or (match(b't1d', method) and match(b't.*t', method)):
                        tmptheory = b'ccsd(t)'
                    else:
                        tmptheory = b'ccsd'
                if match(b'fc', method) or match(b'rw', method):
                    tmptheory = tmptheory + b'(fc)'
                self.theoryCat = b'CC'
            elif match(b'qc', method):
                if (match(b't', method) and not (match(b't1d', method) and match(b'tq', method))) or (match(b't1d', method) and match(b't.*t', method) and not match(b'tq', method)):
                    tmptheory = b'qcisd(t)'
                else:
                    tmptheory = b'qcisd'
                if match(b'fc', method) or match(b'rw', method):
                    tmptheory = tmptheory + b'(fc)'
                self.theoryCat = b'CC'
            elif match(b'ci', method) and not match(b'qc', method):
                if match(b'cis', method) and not match(b'cisd', method):
                    tmptheory = b'cis'
                elif match(b'cisd', method):
                    tmptheory = b'cisd'
                if match(b'fc', method) or match(b'rw', method):
                    tmptheory = tmptheory + b'(fc)'
                self.theoryCat = b'CI'
            else:
                exchange, correlation = b'', b''
                extended = self.cfg['extended_dft']
                if extended:
                    hybrid_guard = (
                        match(b'b.*3lyp', method) or match(b'm06', method)
                        or match(b'x3lyp', method) or match(b'bp86', method)
                        or match(b'bhandh', method) or match(b'vscx', method)
                        or match(b'hcth407', method) or match(b'hcth147', method)
                        or match(b'hcth93', method) or match(b'b3p86', method)
                        or match(b'b3pw91', method) or match(b'b1b95', method)
                        or match(b'b1lyp', method) or match(b'mpw1pw91', method)
                        or match(b'b98', method) or match(b'b971', method)
                        or match(b'b972', method) or match(b'pbe1pbe', method)
                        or match(b'bhandhlyp', method)
                    )
                else:
                    hybrid_guard = match(b'b.*3lyp', method) or match(b'bhandh', method)
                if hybrid_guard:
                    if match(b'b.*3lyp', method):
                        tmptheory = b'dft'
                        self.guiDict += b'\nES.Theory.DFT.XCFunctionals:\tB3LYP (hybrid)'
                    elif match(b'bhandh', method):
                        tmptheory = b'dft'
                        self.guiDict += b'\nES.Theory.DFT.XCFunctionals:\tBecke Half and Half (hybrid)'
                    elif extended:
                        for pattern, label in [
                            (b'vscx', b'VSXC (nonlocal)'),
                            (b'hcth407', b'HCTH/407 (nonlocal)'),
                            (b'hcth147', b'HCTH/147 (nonlocal)'),
                            (b'hcth93', b'HCTH/93 (nonlocal)'),
                            (b'b3p86', b'B3P86 (hybrid)'),
                            (b'b3pw91', b'B3PW91 (hybrid)'),
                            (b'b1b95', b'B1B95 (hybrid)'),
                            (b'b1lyp', b'B1LYP (hybrid)'),
                            (b'mpw1pw91', b'MPW1PW91 (hybrid)'),
                            (b'b98', b'Becke98 (hybrid)'),
                            (b'b971', b'Becke97 (1) (hybrid)'),
                            (b'b972', b'Becke97 (2) (hybrid)'),
                            (b'pbe1pbe', b'PBE1PBE (hybrid)'),
                            (b'bhandhlyp', b'Becke Half and LYP Half (hybrid)'),
                        ]:
                            if match(pattern, method):
                                tmptheory = b'dft'
                                self.guiDict += b'\nES.Theory.DFT.XCFunctionals:\t' + label
                                break
                    self.theoryCat = b'DFT'
                else:
                    dftvar = re.sub(rb'\s*(r|u)', b'', method, count=1)
                    if match(b'^s', dftvar):
                        exchange = b's'
                        self.guiDict += b'\nES.Theory.DFT.ExchangeFunctionals:\tSlater (local)'
                    elif match(b'^xa', dftvar):
                        exchange = b'xa'
                        self.guiDict += b'\nES.Theory.DFT.ExchangeFunctionals:\tX-Alpha (local)'
                    elif match(b'^b', dftvar):
                        exchange = b'b'
                        self.guiDict += b'\nES.Theory.DFT.ExchangeFunctionals:\tBecke88 (nonlocal)'
                    elif extended:
                        for pattern, key, label in [
                            (b'^pw91', b'pw91', b'Perdew-Wang 91'),
                            (b'^mpw', b'mpw', b'Modified Perdew-Wang 91'),
                            (b'^g96', b'g96', b'Gill 96'),
                            (b'^pbe', b'pbe', b'PBE 96'),
                            (b'^o', b'o', b'OPTX'),
                        ]:
                            if match(pattern, dftvar):
                                exchange = key
                                self.guiDict += b'\nES.Theory.DFT.ExchangeFunctionals:\t' + label
                                break
                    if match(b'vwn', method) and not match(b'vwn5', method):
                        correlation = b'vwn'
                        self.guiDict += b'\nES.Theory.DFT.CorrelationFunctionals:\tVWN 1/RPA (local)'
                    elif match(b'vwn5', method):
                        correlation = b'vwn5'
                        self.guiDict += b'\nES.Theory.DFT.CorrelationFunctionals:\t' + self.cfg['vwn5_label']
                    elif match(b'lyp', method):
                        correlation = b'lyp'
                        self.guiDict += b'\nES.Theory.DFT.CorrelationFunctionals:\tLee-Yang-Parr (nonlocal)'
                    elif match(b'pl', method):
                        correlation = b'pl'
                        self.guiDict += b'\nES.Theory.DFT.CorrelationFunctionals:\tPerdew 1981 (local)'
                    elif match(b'p86', method):
                        correlation = b'p86'
                        self.guiDict += b'\nES.Theory.DFT.CorrelationFunctionals:\tPerdew 1986 (nonlocal)'
                    elif match(b'pw91', method):
                        correlation = b'pw91'
                        self.guiDict += b'\nES.Theory.DFT.CorrelationFunctionals:\tPerdew 1991 (nonlocal)'
                    elif extended and match(b'b95', method):
                        correlation = b'b95'
                        self.guiDict += b'\nES.Theory.DFT.CorrelationFunctionals:\tBecke95 (nonlocal)'
                    elif extended and match(b'pbe', method):
                        correlation = b'pbe'
                        self.guiDict += b'\nES.Theory.DFT.CorrelationFunctionals:\tPBE 96 (nonlocal)'
                    if exchange != b'' and correlation != b'':
                        tmptheory = b'dft'
                        self.theoryCat = b'DFT'
        else:
            if match(b'cndo', method):
                tmptheory = b'cndo'
            elif match(b'mindo3', method):
                tmptheory = b'mindo3'
            elif match(b'indo', method) and not match(b'mindo3', method):
                tmptheory = b'indo'
            elif match(b'mndo', method):
                tmptheory = b'mndo'
            elif match(b'am1', method):
                tmptheory = b'am1'
            elif match(b'pm3', method):
                tmptheory = b'pm3'
            self.theoryCat = b'SE'
        if match(b'^r', method) and not match(b'^ro', method):
            tmptheory = b'r' + tmptheory
        elif match(b'^ro', method):
            tmptheory = b'ro' + tmptheory
        elif match(b'^u', method):
            tmptheory = b'u' + tmptheory
        elif self.theoryCat == b'CI':
            pass
        elif numeric(multiplicity) > 1:
            tmptheory = b'u' + tmptheory
        else:
            tmptheory = b'r' + tmptheory
        method = tmptheory
        if match(b'unknown', method):
            method = b'unknown'
        self.theory = method.upper()


def run_main(name_to_basis, config):
    flags, args = options(':hv', sys.argv[1:])
    if 'h' in flags:
        return usage()
    if 'v' in flags:
        write(b'Revision: ' + config['revision'] + b' \n')
        return 1
    if len(args) != 1:
        return usage()
    try:
        source = open(args[0], 'rb')
    except OSError:
        sys.stderr.buffer.write(b"Can't locate log file " + os.fsencode(args[0]) + b' at ' + os.fsencode(sys.argv[0]) + b' line 54.\n')
        return 2
    with source:
        return RetiredGaussianImporter(source, os.fsencode(args[0]), name_to_basis, config).run()
