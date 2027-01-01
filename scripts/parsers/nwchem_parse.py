"""Byte-preserving operations for the NWChem property and MD readers."""
import os
import re
import sys

from xtb_parse import configure_streams, number

WS = b" \t\n\r\f\v"


def match(pattern, value, flags=0):
    return re.search(pattern, value, flags | re.ASCII)


def numeric(value, integer=False):
    return number(value.decode("utf-8", "replace"), integer)


def raw(value):
    return str(value).encode("ascii")


def write(value):
    sys.stdout.buffer.write(value)


def chomp(value):
    return value[:-1] if value.endswith(b"\n") else value


def split_spaces(value):
    # split(/ +/) keeps the leading empty field, unlike split(' ').
    result = re.split(b" +", value, flags=re.ASCII) if value else []
    while result and result[-1] == b"":
        result.pop()
    return result


def at(values, index):
    return values[index] if -len(values) <= index < len(values) else b""


def group(pattern, value, index=1):
    found = match(pattern, value)
    return found.group(index) if found else b""


def sequence(values, width, prefix=b"", suffix=b" "):
    for i, value in enumerate(values, 1):
        write(prefix + value + suffix)
        if i % width == 0:
            write(b"\n")
    if len(values) % width:
        write(b"\n")


def emit(key, value, units=None):
    write(b"key: " + key + b"\nsize:\n1\nvalues:\n" + value + b"\n")
    if units is not None:
        write(b"units:\n" + units + b"\n")
    write(b"END\n")


def vector(kind, source):
    label = source.readline()
    pattern = {"orbsym": rb"%(\d+)%int", "vibfreq": rb"encies%(\d+)%",
               "vibir": rb"%(\d+)%double"}.get(kind, rb"%(\d+)%double")
    size = group(pattern, label)
    count = numeric(size, True)
    key = kind.upper().encode("ascii")
    if kind in ("orbeng", "orbocc") and b"beta" in label:
        key += b"BETA"
    values = []
    for line in source:
        stop = {"orbeng": rb"end|^task", "orbocc": rb"task", "orbsym": rb"task",
                "vibfreq": rb"freq", "vibir": rb"end"}[kind]
        if match(stop, line):
            break
        line = chomp(line)
        values.extend([line] if kind in ("orbsym", "vibfreq") else split_spaces(line))
    write(b"key: " + key + b"\nsize:\n" + size + b"\nrowlabels:\n")
    if kind == "orbsym":
        write(b"".join(b" " + raw(i) + b" " for i in range(1, count + 1)))
        write(b"\nvalues:\n" + b" ".join(values) + b"\nEND\n")
        return
    sequence([raw(i) for i in range(1, count + 1)], 10, b" ")
    write(b"values:\n")
    sequence(values, 10, b" ", b"")
    units = {"orbeng": b"Hartree", "vibfreq": b"cm-1", "vibir": b"KM/Mole"}
    if kind in units:
        write(b"units:\n" + units[kind] + b"\n")
    write(b"END\n")


def mo(source):
    label = source.readline()
    nbas = group(rb"%(\d+)\s+(\d+)%double", label)
    nmo = group(rb"%(\d+)\s+(\d+)%double", label, 2)
    key = b"MOBETA" if b"beta" in label else b"MO"
    write(b"key: " + key + b"\nsize:\n" + nmo + b" " + nbas + b"\nrowlabels:\n")
    for i in range(1, numeric(nmo, True) + 1):
        write(b"MO-" + raw(i) + b" ")
        if i % 8 == 0:
            write(b"\n")
    write(b"\ncolumnlabels:\n")
    for i in range(1, numeric(nbas, True) + 1):
        write(b"BasFun-" + raw(i) + b" ")
        if i % 6 == 0:
            write(b"\n")
    write(b"\nvalues:\n")
    for line in source:
        if match(rb"end|^task", line):
            break
        if b"*" not in line:
            write(line)
            continue
        count = 0
        for value in split_spaces(line[:-1].strip(b" ")):
            zeros = match(rb"(\d+)\*0\.0", value)
            expanded = [b"0.0"] * numeric(zeros[1], True) if zeros else [value]
            for item in expanded:
                write(item + b" ")
                count += 1
                if count == 10:
                    write(b"\n")
                    count = 0
        if count:
            write(b" \n")
    write(b"END\n")


def vib(source):
    label = source.readline()
    rows = group(rb"modes%(\d+)\s+(\d+)%", label)
    vectors = group(rb"modes%(\d+)\s+(\d+)%", label, 2)
    atoms = numeric(rows) / 3
    values = []
    for line in source:
        if match(rb"proj|^task", line):
            break
        values.extend(split_spaces(chomp(line)))
    write(b"key: VIB\nsize:\n" + vectors + b" " + raw(format(atoms, ".15g")) + b" 3\nvectorlabels:\n")
    for i in range(1, numeric(vectors, True) + 1):
        write(b" NA ")
        if i % 10 == 0:
            write(b"\n")
    write(b"\nrowlabels:\n")
    for i in range(1, int(atoms) + 1):
        write(b" " + raw(i) + b" ")
        if i % 10 == 0:
            write(b"\n")
    write(b"\ncolumnlabels:\nX Y Z\nvalues:\n")
    # Perl printf capitalises an overflowing numeric prefix as Inf.
    sequence([raw(format(numeric(v), ".15e").replace("inf", "Inf")) for v in values], 3)
    write(b"units:\nAngstrom\nEND\n")


def scalar(source, runtype, directory=""):
    label = source.readline()
    key, unit = b"", None
    entries = ((b"begin%gradient norm", b"EGRAD", b"Hartree/Bohr"),
               (b"orbital gradient norm", b"DEWVEC", None),
               (b"all tasks cpu time", b"CPUSEC", None),
               (b"all tasks wall time", b"ETIME", None),
               (b"nuclear repulsion", b"NNREPUL", b"Hartree"),
               (b"iterative total energy difference", b"DELTAE", b"Hartree"),
               (b"rms error", b"RESIDNORM", None),
               (b"one-electron", b"ONEELEC", b"Hartree"),
               (b"two-electron", b"TWOELEC", b"Hartree"),
               (b"correlation energy", b"CORRELTN", b"Hartree"),
               (b"coulomb energy", b"COULOMB", b"Hartree"),
               (b"exchange energy", b"EXCHANGE", b"Hartree"),
               (b"S^2", b"S2", None))
    for text, name, units in entries:
        if text in label:
            key, unit = name, units
            break
    if key == b"EGRAD" and runtype not in ("Geometry", "GeoVib"):
        return
    if key in (b"DELTAE", b"DEWVEC") and "Geo" in runtype and match(rb" (dft|scf)%", label):
        with open(os.path.join(directory, "parseScf"), "ab") as count:
            count.write(b".")
    emit(key, source.readline(), unit)


def scf_step(directory, converged):
    # One geometry step: every SCF iteration since the last gradient, the line
    # search included.  The trace has no total, so scalar() counts them (#706).
    try:
        count = os.path.getsize(os.path.join(directory, "parseScf"))
        os.remove(os.path.join(directory, "parseScf"))
    except OSError:
        return
    emit(b"SCFITERVEC", raw(count), b"NA")
    emit(b"SCFCONVVEC", raw(converged), b"NA")


def scffailed(source, directory):
    # "failed" is repeated by every caller of the SCF; only the SCF's own counts.
    source.readline()
    if match(rb" (dft|scf)%end%exit", source.readline()):
        scf_step(directory, 0)


def te(source, runtype, directory=""):
    source.readline()
    value = source.readline()[:-1]
    geometry = "Geo" in runtype
    emit(b"TE", value + (b"\n" if geometry else b""), b"Hartree")
    if geometry:
        emit(b"TEVEC", value + b"\n", b"Hartree")
        scf_step(directory, 1)


def symmetry(source):
    value = source.readline()[:-1].strip(WS)
    if value:
        write(b"key: PNTGRP\nsize: \n1\nvalues: \n" + value + b"\nEND\n")


def symlab(source, directory):
    source.readline()
    values = [line[:-1].strip(WS) for line in source if b"end%group irrep names" not in line]
    with open(os.path.join(directory, "parseSym"), "wb") as target:
        for value in values:
            target.write(value + b"\n")


def molab(source, directory):
    try:
        with open(os.path.join(directory, "parseSym"), "rb") as aux:
            labels = [line[:-1] for line in aux]
    except OSError:
        return
    beta = match(rb"beta", source.readline(), re.IGNORECASE)
    values, valid = [], True
    for line in source:
        if b"orbital symmetries" in line:
            continue
        for token in re.findall(rb"\S+", line[:-1].strip(WS), re.ASCII):
            value = numeric(token)
            if 0 < value <= len(labels):
                values.append(token)
            else:
                valid = False
    if values:
        write(b"key: " + (b"ORBSYMBETA" if beta else b"ORBSYM") + b"\nsize: " + raw(len(values)) + b"\nvalues:\n")
        for i, token in enumerate(values, 1):
            write(at(labels, int(numeric(token) - 1) if valid else -1) + b" ")
            if i % 8 == 0:
                write(b"\n")
        write(b"\nEND\n")


def tensor_vector(key, atoms, values, suffixes, label_width, value_width, units):
    write(b"key: " + key + b"\nsize:\n" + raw(len(atoms) * len(suffixes)) + b"\nrowlabels:\n")
    labels = [atom + b"-" + raw(i) + suffix for i, atom in enumerate(atoms, 1) for suffix in suffixes]
    sequence(labels, label_width)
    write(b"values:\n")
    sequence(values, value_width)
    write(b"units:\n" + units + b"\nEND\n")


def tensors(kind, source):
    atoms, tensors_, eigen, iso, aniso = [], [], [], [], []
    dipole = kind == "spindipole"
    prefix = b"^task_property spin-dipole%begin%" if dipole else b"nmr%begin%"
    end = rb"spin-dipole%end%exit" if dipole else rb"nmr%begin%exit%2"
    tensor = b"spin-dipole tensor" if dipole else b"shielding tensor"
    eigenvalues = b"spin-dipole eigenvalues" if dipole else b"shielding eigenvalues"
    line = source.readline()
    while line and not match(end, line):
        if match(prefix + b"atom name", line):
            line = source.readline()
            atoms.append(line.strip(WS))
        if match(prefix + tensor, line):
            for _ in range(3):
                line = source.readline()
                fields = split_spaces(line)
                tensors_.extend(at(fields, i) for i in range(3))
        if not dipole and match(prefix + b"shielding isotropic", line):
            line = source.readline()
            iso.append(line.strip(WS))
        if not dipole and match(prefix + b"shielding anisotropy", line):
            line = source.readline()
            aniso.append(line.strip(WS))
        if match(prefix + eigenvalues, line):
            line = source.readline()
            fields = split_spaces(line)
            eigen.extend(at(fields, i) for i in range(3))
        line = source.readline()
    suffixes = (b"-XX", b"-YX", b"-ZX", b"-XY", b"-YY", b"-ZY", b"-XZ", b"-YZ", b"-ZZ")
    units = b"au" if dipole else b"ppm"
    tensor_vector(b"DIPOLETENSOR" if dipole else b"SHIELDTENSOR", atoms, tensors_, suffixes, 9, 9, units)
    if not dipole:
        for key, values in ((b"ISOSHIELD", iso), (b"ANISOSHIELD", aniso)):
            write(b"key: " + key + b"\nsize:\n" + raw(len(atoms)) + b"\nrowlabels:\n")
            sequence(atoms, 10)
            write(b"values:\n")
            sequence([at(values, i) for i in range(len(atoms))], 10)
            write(b"units:\nppm\nEND\n")
    tensor_vector(b"DIPOLEEIGVAL" if dipole else b"SHIELDEIGVAL", atoms, eigen, (b"-1", b"-2", b"-3"), 10, 3, units)


def spinspin(source):
    one, two, tensor, iso = [], [], [], []
    prefix = b"^task_property spinspin%begin%"
    line = source.readline()
    while line and not match(b"spinspin%end%exit", line):
        for text, values in ((b"index atom one", one), (b"index atom two", two)):
            if match(prefix + text, line):
                line = source.readline()
                values.append(line.strip(WS))
        if match(prefix + b"spinspin tensor", line):
            for _ in range(3):
                line = source.readline()
                fields = split_spaces(line)
                tensor.extend(at(fields, i) for i in range(3))
        if match(prefix + b"spinspin isotropic", line):
            line = source.readline()
            iso.append(line.strip(WS))
        line = source.readline()
    # Collect these matrices into a table: nine elements per atom-atom pair.
    # Find pairs that are used twice.
    seen, mask = set(), []
    for i, atom in enumerate(one):
        other = at(two, i)
        keep = other + b"-" + atom not in seen
        mask.append(keep)
        if keep:
            seen.add(atom + b"-" + other)
    size = raw(sum(mask))

    def labels():
        count = 0
        for i, atom in enumerate(one):
            if mask[i]:
                count += 1
                write(atom + b"-" + at(two, i) + (b"\n" if count % 10 == 0 else b" "))
        if count % 10:
            write(b"\n")

    write(b"key: SPINSPIN\nsize:\n" + size + b" 9\nrowlabels:\n")
    labels()
    write(b"\ncolumnlabels:\nXX YX ZX XY YY ZY XZ YZ ZZ\nvalues:\n")
    for i, keep in enumerate(mask):
        if keep:
            write(b"".join(b" " + at(tensor, 9 * i + j) for j in range(9)) + b"\n")
    write(b"units:\nHertz\nEND\n\nkey: SSISOTROPY\nsize:\n" + size + b"\nrowlabels:\n")
    labels()
    write(b"values:\n")
    count = 0
    for i, keep in enumerate(mask):
        if keep:
            write(at(iso, i) + b" ")
            count += 1
        if count % 10 == 0:
            write(b"\n")
            count = 0
    if count:
        write(b"\n")
    write(b"units:\nHertz\nEND\n")


MD_NAMES = (b"Temperature", b"Pressure", b"Energy total", b"Energy potential",
            b"Energy kinetic", b"Energy vdw", b"Energy electrostatic", b"Volume")


def mdheader(source, directory):
    indices = [-1] * 8
    patterns = (rb"^Temperature\s*K", rb"^Pressure\s*Pa", b"^Energy total",
                b"^Energy potential", b"^Energy kinetic", b"^Energy van der Waals",
                b"^Energy electrostatic", b"^Volume")
    source.readline()
    for index, line in enumerate(source):
        for i, pattern in enumerate(patterns):
            if match(pattern, line):
                indices[i] = index
    with open(os.path.join(directory, "parseMD"), "wb") as target:
        for name, index in zip(MD_NAMES, indices):
            target.write(name + b" : " + raw(index) + b"\n")


def mdout(source):
    for line in source:
        for name, key in ((b"Energy total", b"TE"), (b"Energy electrostatic", b"COULOMB"),
                          (b"Energy potential", b"PE"), (b"Energy van der Waals", b"VDW")):
            value = match(name + rb"\s*(\S+)", line)
            if value:
                emit(key, value[1], b"kJoule/Mole")


def mdprop(source, directory):
    indices = [-1] * 8
    try:
        with open(os.path.join(directory, "parseMD"), "rb") as aux:
            for line in aux:
                for i, name in enumerate(MD_NAMES):
                    found = match(name + rb" :\s*(\d*)", line)
                    if found:
                        indices[i] = numeric(found[1], True)
    except OSError:
        return
    source.readline()
    values = []
    field = rb"(-?\d+\.\d+E[+\-]?\d\d)"
    for _ in range(10):
        found = match(rb"\s*".join([field] * 4), source.readline())
        if found:
            values.extend(found.groups())
    keys = (b"TMPRTRVEC", b"PRSSRVEC", b"TEMDVEC", b"PEMDVEC", b"KEMDVEC",
            b"VDWEMDVEC", b"ELEMDVEC", b"VMDVEC")
    units = (b"Kelvin", b"N/m**2", b"kJoule/Mole", b"kJoule/Mole", b"kJoule/Mole",
             b"kJoule/Mole", b"kJoule/Mole", b"nm**3")
    for i in (0, 1, 2, 3, 5, 6, 4, 7):
        # The old reader gates VDW/electrostatic on PE and tests VDW's
        # NaN against element zero; preserve its stored property contract.
        gate = 3 if i in (5, 6) else i
        value = at(values, indices[i])
        nan_value = at(values, 0) if i == 5 else value
        if indices[gate] >= 0 and not match(b"inf", value, re.IGNORECASE) and not match(b"nan", nan_value, re.IGNORECASE):
            emit(keys[i], value, units[i])


# NWChem's bsse task runs the complex, then each monomer in its own basis and
# among the partner's ghosts. Its own "BSSE error" line held only the first
# monomer's term in a 7.2.3 run, so the properties come from the energies.
def counterpoise(monomers, totals, done):
    names = {name for name, _ in totals}
    if not done or monomers < 2 or len(totals) != 1 + 2 * monomers or len(names) != 1 \
            or names - {b"DFT", b"SCF"}:
        return
    e = [numeric(value) for _, value in totals]
    own, ghost = sum(e[1::2]), sum(e[2::2])
    cp, raw_ = e[0] - ghost, e[0] - own
    for key, value in ((b"EINTCP", cp), (b"EINTRAW", raw_), (b"EBSSE", cp - raw_)):
        emit(key, raw(format(value, ".10f")), b"Hartree")
    cells = ["%s %.2f kJ/mol (%.2f kcal/mol)" % (label, v * 2625.499638, v * 627.5094740631)
             for label, v in (("dE_raw", raw_), ("BSSE", cp - raw_), ("dE_CP", cp))]
    emit(b"CPTABLE", "; ".join(cells).encode("ascii"), b"NA")


# Standard atomic weights for Z = 1..54, as data/client/config/AtomicElements;
# heavier elements take the mass NWChem prints for them.
WEIGHTS = (1.0079, 4.0026, 6.941, 9.01218, 10.81, 12.011, 14.0067, 15.9994, 18.9984, 20.179,
           22.9898, 24.305, 26.9815, 28.0855, 30.9738, 32.06, 35.453, 39.948, 39.0983, 40.08,
           44.9559, 47.9, 50.9415, 51.996, 54.938, 55.847, 58.9332, 58.7, 63.546, 65.38,
           69.72, 72.59, 74.9216, 78.96, 79.904, 83.8, 85.4768, 87.62, 88.9059, 91.22,
           92.9064, 95.94, 98, 101.07, 102.906, 106.4, 107.868, 112.41, 114.82, 118.69,
           121.75, 127.6, 126.905, 131.3)
HARTREE_CM = 219474.6313705


class OptRot:
    """[alpha] from the optical rotation tensor beta of NWChem's aoresponse:
    [alpha] = 1.343e-4 * beta * nu^2 / M (beta in au, nu in cm-1, M in g/mol).
    "velocity" gives the modified velocity gauge: the static response is
    solved too and taken off."""

    def __init__(self):
        self.omega, self.velocity, self.giao, self.beta = None, False, False, None
        self.atoms, self.masses, self.table, self.state = [], {}, None, False

    def line(self, line):
        found = match(rb"^\s*frequency in a\.u\.:\s+(\S+)", line)
        if found:
            self.omega = numeric(found[1].replace(b"D", b"E"))
        if b"Dipole Velocity Gauge" in line:
            self.velocity = True
        elif b"Dipole Length Gauge" in line:
            self.velocity = False
        if b"perturbed MO vectors (GIAO)" in line:
            self.giao = True
        if match(rb"^\s*Output coordinates in angstroms", line):
            self.atoms, self.table = [], "geom"
            return
        if match(rb"^\s*Atomic Mass\s*$", line):
            self.table = "mass"
            return
        if self.table == "geom":
            found = match(rb"^\s*\d+\s+(\S+)\s+(\d+\.\d+)\s+-?\d", line)
            if found:
                self.atoms.append((found[1], numeric(found[2])))
            elif self.atoms:
                self.table = None
        elif self.table == "mass":
            found = match(rb"^\s*(\S+)\s+(\d+\.\d+)\s*$", line)
            if found:
                self.masses[found[1]] = numeric(found[2])
            elif self.masses:
                self.table = None
        if match(rb"^\s*Optical rotation tensor Beta", line):
            self.state = True
        found = match(rb"^\s*average:\s+(-?\d+\.\d+)", line)
        if found and self.state:
            self.beta, self.state = numeric(found[1]), False

    def mass(self):
        total = 0.0
        for tag, charge in self.atoms:
            z = int(round(charge))
            if z == 0:
                continue
            if z <= len(WEIGHTS):
                total += WEIGHTS[z - 1]
            else:
                symbol = match(rb"^[A-Za-z]+", tag)
                weight = self.masses.get(symbol[0] if symbol else tag)
                if weight is None:
                    return None
                total += weight
        return total or None

    def emit(self):
        mass = self.mass()
        if self.beta is None or not self.omega or not mass:
            return
        nu = self.omega * HARTREE_CM
        alpha = 1.343e-4 * self.beta * nu * nu / mass
        label = b"%gnm" % round(1e7 / nu, 1)
        gauge = b"MVG" if self.velocity else b"length,GIAO" if self.giao else b"length"
        write(b"key: OPTROT\nsize:\n1 1\nrowlabels:\n" + label + b"\ncolumnlabels:\n[alpha](" + gauge
              + b")\nvalues:\n" + raw(format(alpha, ".2f")) + b"\nunits:\ndeg*mL/(dm*g)\nEND\n")


def thermo(source):
    data, tce = {}, {}
    hessian = False
    monomers, totals, bsse_done = None, [], False
    optrot = OptRot()
    patterns = (
        ("temp", rb"^\s*Temperature\s+=\s+(\d+\.\d+)K"),
        ("zpe", rb"Zero-Point correction to Energy\s+=.*\(\s*(-?\d+\.\d+)\s+au\)"),
        ("de", rb"Thermal correction to Energy\s+=.*\(\s*(-?\d+\.\d+)\s+au\)"),
        ("dh", rb"Thermal correction to Enthalpy\s+=.*\(\s*(-?\d+\.\d+)\s+au\)"),
        ("s", rb"^\s*Total Entropy\s+=\s+(-?\d+\.\d+)\s+cal/mol-K"),
        ("eps", rb"^\s*dielectric constant -eps-\s+=\s+(\d+\.\d+)"),
        ("name", rb"^\s*solvname_long:\s+(\S.*?)\s*$"),
        ("gas", rb"^\s*gas phase energy\s+=\s+(-?\d+\.\d+)"),
        ("sol", rb"^\s*sol phase energy\s+=\s+(-?\d+\.\d+)"))
    for line in source:
        optrot.line(line)
        found = match(rb"^\s*(CCSD\(T\)|CCSD\[T\]|CCSD|MBPT\(2\))\s+(total|correlation) energy / hartree\s+=\s+(-?\d+\.\d+)", line)
        if found:
            tce[found[1] + b" " + found[2]] = found[3]
        if b"NWChem Nuclear Hessian and Frequency Analysis" in line:
            hessian = True
        found = match(rb"^\s+Total [\w()\-. ]*? energy\s+=\s+(-?\d+\.\d+)\s*$", line)
        if b"Input BSSE Module" in line:
            monomers, totals = 0, []
        elif monomers is not None:
            count = match(rb"^\s*number of monomers\s*=\s*(\d+)", line)
            if count:
                monomers = int(count[1])
            total = match(rb"^\s+Total ([\w()\-. ]*?) energy\s+=\s+(-?\d+\.\d+)\s*$", line)
            if total:
                totals.append((total[1], total[2]))
            if match(rb"^\s*Corrected energy\s*=", line):
                bsse_done = True
        if hessian and "e" not in data and found:
            data["e"] = found[1]
        for key, pattern in patterns:
            found = match(pattern, line)
            if found:
                data[key] = found[1]
                break
    if all(key in data for key in ("e", "de", "dh", "s", "temp")):
        ts = numeric(data["s"]) * numeric(data["temp"]) / 1000.0 / 627.5094740631
        if "zpe" in data:
            emit(b"EZEROPT", data["zpe"], b"Hartree")
        e, de, dh = (numeric(data[key]) for key in ("e", "de", "dh"))
        for key, value in ((b"ETHERM", e + de), (b"ENTHALPY", e + dh),
                           (b"ENTROPY", ts), (b"EGIBBS", e + dh - ts)):
            emit(key, raw(format(value, ".8f")), b"Hartree")
        emit(b"THERMOTEMP", data["temp"], b"Kelvin")
    if "gas" in data and "sol" in data:
        emit(b"ESOLV", raw(format(numeric(data["sol"]) - numeric(data["gas"]), ".10f")), b"Hartree")
    if "eps" in data:
        name = data.get("name")
        if name is not None and name.lower() != b"unknown":
            text = name.lower()
            text = text[:1].upper() + text[1:]
        else:
            text = b"\xce\xb5 = " + raw(format(numeric(data["eps"]), ".1f"))
        emit(b"SOLVMODEL", b"COSMO, " + text, b"NA")
    for key, name in ((b"EMP2", b"MBPT(2) total"), (b"ECCSD", b"CCSD total"),
                      (b"ECCSDTPERT", b"CCSD(T) total"), (b"ECCSDTPERT2", b"CCSD[T] total")):
        if name in tce:
            emit(key, tce[name], b"Hartree")
    for name in (b"CCSD correlation", b"MBPT(2) correlation"):
        if name in tce:
            emit(b"CORRELTN", tce[name], b"Hartree")
            break
    if monomers is not None:
        counterpoise(monomers, totals, bsse_done)
    optrot.emit()


def main(kind):
    configure_streams()
    source = sys.stdin.buffer
    directory = sys.argv[1] if len(sys.argv) > 1 else ""
    runtype = sys.argv[2] if len(sys.argv) > 2 else ""
    if kind in ("orbeng", "orbocc", "orbsym", "vibfreq", "vibir"):
        vector(kind, source)
    elif kind in ("nmr", "spindipole"):
        tensors(kind, source)
    elif kind in ("symlab", "molab", "mdheader", "mdprop", "scffailed"):
        globals()[kind](source, directory)
    elif kind in ("scalar", "te"):
        globals()[kind](source, runtype, directory)
    elif kind == "version":
        value = next((line for line in source if b"begin" not in line), b"")
        emit(b"VERSION", value)
    else:
        globals()[kind](source)
