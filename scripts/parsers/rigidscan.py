"""Structures of a rigid scan (#818): one coordinate stepped, the rest of the
molecule carried along as it is. The same move as set_coordinate_rigid in
src/qm/optimizer.cpp, so every code scans the same structures."""
import math

# Covalent radii in angstrom, H to Ar; enough to tell which atoms hang together.
_RADIUS = [0.31, 0.28, 1.28, 0.96, 0.84, 0.76, 0.71, 0.66, 0.57, 0.58,
           1.66, 1.41, 1.21, 1.11, 1.07, 1.05, 1.02, 1.06]


def _radius(z):
    return _RADIUS[z - 1] if 1 <= z <= len(_RADIUS) else 1.4


def _sub(a, b):
    return [a[i] - b[i] for i in range(3)]


def _add(a, b):
    return [a[i] + b[i] for i in range(3)]


def _dot(a, b):
    return sum(a[i] * b[i] for i in range(3))


def _cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def _unit(a):
    n = math.sqrt(_dot(a, a))
    return [x / n for x in a]


def _rotate(v, axis, a):
    c, s, k = math.cos(a), math.sin(a), _dot(axis, v) * (1 - math.cos(a))
    cr = _cross(axis, v)
    return [v[i] * c + cr[i] * s + axis[i] * k for i in range(3)]


def value(kind, xyz, atoms):
    """Angstrom or degrees; the torsion is in (-180, 180]."""
    p = [xyz[i] for i in atoms]
    if kind == 'bond':
        return math.sqrt(_dot(_sub(p[1], p[0]), _sub(p[1], p[0])))
    if kind == 'angle':
        u, w = _unit(_sub(p[0], p[1])), _unit(_sub(p[2], p[1]))
        return math.degrees(math.acos(max(-1.0, min(1.0, _dot(u, w)))))
    b1, b2, b3 = _sub(p[1], p[0]), _sub(p[2], p[1]), _sub(p[3], p[2])
    n1, n2 = _cross(b1, b2), _cross(b2, b3)
    m = _cross(n1, _unit(b2))
    return math.degrees(math.atan2(_dot(m, n2), _dot(n1, n2)))


def far_side(zs, xyz, behind, start):
    """Atoms reached from `start` without crossing the bond start-behind."""
    seen, todo = {start}, [start]
    while todo:
        a = todo.pop()
        for b in range(len(xyz)):
            if b in seen or (a == start and b == behind) or zs[b] == 0:
                continue
            d = _sub(xyz[a], xyz[b])
            cut = 1.3 * (_radius(zs[a]) + _radius(zs[b]))
            if _dot(d, d) < cut * cut:
                seen.add(b)
                todo.append(b)
    return seen


def set_coordinate(kind, zs, xyz, atoms, target):
    """A copy of xyz with the coordinate at `target`; the atoms on the far
    side of it move rigidly. When the coordinate has no far side of its own
    (a ring), only its last atom moves."""
    n = len(atoms)
    now = value(kind, xyz, atoms)
    mover = atoms[2] if kind == 'torsion' else atoms[-1]
    behind = atoms[1] if kind == 'torsion' else atoms[-2]
    far = far_side(zs, xyz, behind, mover)
    if behind in far or any(a != mover and a in far for a in atoms[:n - 1]) or (kind == 'torsion' and atoms[3] not in far):
        far = {atoms[-1]}
    out = [list(p) for p in xyz]
    at = lambda i: xyz[i]
    if kind == 'bond':
        d = _unit(_sub(at(atoms[1]), at(atoms[0])))
        for i in far:
            out[i] = _add(at(i), [x * (target - now) for x in d])
    elif kind == 'angle':
        o = at(atoms[1])
        nrm = _cross(_sub(at(atoms[0]), o), _sub(at(atoms[2]), o))
        if _dot(nrm, nrm) < 1e-14:
            raise ValueError('the angle of the scan is linear: no plane to turn in')
        nrm = _unit(nrm)
        for i in far:
            out[i] = _add(o, _rotate(_sub(at(i), o), nrm, math.radians(target - now)))
    else:
        o = at(atoms[1])
        axis = _unit(_sub(at(atoms[2]), o))
        d = (target - now + 180) % 360 - 180
        best = None
        for sign in (1, -1):
            y = [list(p) for p in xyz]
            for i in far:
                y[i] = _add(o, _rotate(_sub(at(i), o), axis, math.radians(sign * d)))
            err = abs((value(kind, y, atoms) - target + 180) % 360 - 180)
            if best is None or err < best[0]:
                best = (err, y)
        out = best[1]
    return out


def structures(kind, zs, xyz, atoms, start, step, points):
    """`points` structures, the coordinate at start + k * step."""
    return [set_coordinate(kind, zs, xyz, atoms, start + k * step) for k in range(points)]


def find_scan(constraints):
    """The scanned coordinate of a constraint file (bytes): (kind, atoms
    counted from 0, start, step, points) or None. More than one is a ValueError."""
    import re
    found = []
    rows = iter(constraints.split(b'\n'))
    for row in rows:
        m = re.search(rb'<Constraint\s[^>]*type\s*=\s*"\s*(\S*)\s*"', row, re.I)
        if not m:
            continue
        kind, start, group, steps, step = m[1].lower().decode(), None, [], 0, 0.0
        for row in rows:
            if re.search(rb'</Constraint>', row, re.I):
                break
            v = re.search(rb'<Value>\s*(\S*)\s*</Value>', row, re.I)
            g = re.search(rb'<Group>(.*)</Group>', row, re.I)
            s = re.search(rb'<Scan\s+steps="(\d+)"\s+step="([^"]+)"', row, re.I)
            if v and v[1]:
                start = float(v[1])
            if g:
                group = [int(float(x)) for x in g[1].split()]
            if s:
                steps, step = int(s[1]), float(s[2])
        if kind in ('bond', 'angle', 'torsion') and steps > 0 and start is not None:
            found.append((kind, group, start, step, steps + 1))
    if len(found) > 1:
        raise ValueError('a scan scans one coordinate; %d are marked in the Builder' % len(found))
    return found[0] if found else None
