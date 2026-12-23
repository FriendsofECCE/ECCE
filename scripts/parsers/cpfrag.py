"""Counterpoise fragment planning and complex/monomer deck expansion."""
import errno
from pathlib import Path
import re

from ai_common import GeneratorError, numeric, scalar


# The runs follow '# ecce-run <name>' comments; gensub splits the single deck.
# mode per atom: 0 real, 1 ghost, 2 left out. name_of supplies atomic numbers
# for electron parity when the Builder has not stored fragment states.
def cpPlan(frag_file, abi, total_charge, name_of):
    if abi.get(b'ES.Runtype.Counterpoise') != b'1':
        return []
    def fail(message, status=255):
        raise GeneratorError(b'ai.counterpoise error: ' + message + b'\n', status)
    if abi.get(b'RunType') != b'Energy':
        fail(b'the counterpoise correction is for Energy runs')
    try:
        lines = iter(Path(frag_file).read_bytes().split(b'\n'))
    except OSError as exc:
        fail(b'cannot read ' + str(frag_file).encode(), exc.errno)
    natoms, ids, state = 0, [], {}
    for line in lines:
        match = re.match(rb'num_atoms:\s*(\d+)', line)
        states = re.match(rb'fragment_states:\s*(\d+)', line)
        if match:
            natoms = int(match[1])
        elif states:
            for _ in range(int(states[1])):
                row = next(lines, b'').split()
                row += [b''] * (3 - len(row))
                state[row[0]] = row[1:3]
        elif line.startswith(b'atom_fragment_list:'):
            ids.extend(re.sub(rb'\s+', b'', next(lines, b'')) for _ in range(natoms))
    order = []
    for ident in ids:
        if numeric(ident) != 0 and ident not in order:
            order.append(ident)
    if len(order) < 2:
        fail(b'the counterpoise correction needs at least two fragments; define them in the Builder (fragments auto)')
    unassigned = sum(numeric(ident) == 0 for ident in ids)
    if unassigned:
        fail(str(unassigned).encode() + b' atom(s) belong to no fragment')
    charge = 0
    for ident in order:
        q, m = state.get(ident, [b'0', b'0'])
        if m in (b'', b'0'):
            n = sum(name_of(i) for i, atom in enumerate(ids) if numeric(atom) == numeric(ident))
            m = b'2' if int(n - numeric(q)) % 2 else b'1'
        state[ident] = [q, m]
        charge += numeric(q)
    if charge != numeric(total_charge):
        fail(b'the fragment charges add up to ' + scalar(charge) + b", the calculation's charge is " + total_charge)
    runs = []
    for pass_number in ([1, 2] if abi.get(b'ES.Runtype.CounterpoiseOwn') == b'1' else [1]):
        for ident in order:
            mode = [0 if numeric(atom) == numeric(ident) else pass_number for atom in ids]
            runs.append([b'fragment-' + ident + (b'-own' if pass_number == 2 else b''), *state[ident], mode])
    return runs


# Expand a stored geometry through the same complex/monomer template. Point
# indices in names keep the job and parser from reordering the scan.
def cpWriteDecks(abi, runs, code):
    try:
        data = Path('tmpfile').read_bytes()
        rows = data.split(b'\n')
        base = [row + b'\n' for row in rows[:-1]] + ([rows[-1]] if rows[-1] else [])
    except OSError as exc:
        raise GeneratorError(b'Cannot read counterpoise template\n', exc.errno)
    snapshot = abi.get(b'ES.Runtype.CPScanGeometry', b'')
    points = snapshot.split(b';') if snapshot else [b'']
    stored = snapshot and abi.get(b'ES.Runtype.CPScanOrbitals') == b'1'
    if snapshot:
        while points and not points[-1]:
            points.pop()
    try:
        out = open('tmpfile', 'wb')
    except OSError as exc:
        raise GeneratorError(b'Cannot write counterpoise decks\n', exc.errno)
    with out:
        if snapshot:
            out.write(b'# ecce-cp-points %d\n' % len(points))
        for point, coordinates in enumerate(points):
            xyz = coordinates.split()
            prefix = b'point-%06d-' % (point + 1) if snapshot else b''
            for name, q, m, mode in [[b'complex', None, None, None]] + runs:
                if point != 0 or name != b'complex':
                    out.write(b'# ecce-run ' + prefix + name + b'\n')
                geom, atom = False, 0
                for line in base:
                    if code == 'ecceqm' and (mode or snapshot) and re.match(rb'(write_orbitals|read_orbitals|charges|excited_states|excited_spin)\b', line):
                        # The complex starts from the scan point's own orbitals:
                        # a fresh guess can end in another SCF state (#1109).
                        if stored and mode is None and line.startswith(b'write_orbitals'):
                            out.write(b'read_orbitals guess-point-%06d.qmorbin\n' % (point + 1))
                        continue
                    if geom:
                        if re.match(rb'end\s*$' if code == 'ecceqm' else rb'\*\s*$', line):
                            geom = False
                            if snapshot and len(xyz) != 3 * atom:
                                raise GeneratorError(b'Counterpoise scan geometry atom count differs\n')
                        else:
                            mo = mode[atom] if mode and atom < len(mode) else 0
                            if snapshot:
                                symbol = line.split()[0]
                                values = xyz[3*atom:3*atom+3]
                                if len(values) != 3 or any(not re.match(rb'^[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?$', v) for v in values):
                                    raise GeneratorError(b'Invalid counterpoise scan geometry\n')
                                line = b' ' + symbol + b' ' + b' '.join(values) + b'\n'
                            atom += 1
                            if mo == 2:
                                continue
                            if mo == 1:
                                line = re.sub(rb'^(\s*)(\S+)', rb'\1\2:', line) if code == 'orca' else line.rstrip(b'\n') + b' ghost\n'
                    elif code == 'ecceqm':
                        if mode:
                            line = re.sub(rb'^charge .*', b'charge ' + q, line)
                            line = re.sub(rb'^multiplicity .*', b'multiplicity ' + m, line)
                        geom = bool(re.match(rb'geometry\s*$', line))
                    elif re.match(rb'\*\s*xyz\s', line, re.I):
                        if mode:
                            line = b'* xyz ' + q + b' ' + m + b'\n'
                        geom = True
                    out.write(line)
