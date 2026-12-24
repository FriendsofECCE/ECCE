"""Stretching or shearing the cell of a molecular dynamics run, for every MD code ECCE writes.

A code's ai.* gives its key prefix ("ES.Runtype.LAMMPS.") and writes the
deformation in its own language; its parser script gives strain and stress.
What the settings mean, the curve and the modulus are decided here only."""
from collections import namedtuple

# axis is 0, 1 or 2, and 3, 4, 5 for a shear: xy moves the top of y along x, and
# so xz and yz; rate is the change of the length per ps as a fraction of
# the length production starts with; free: the other two directions are kept at
# zero pressure (for a shear all three), otherwise at their lengths.  A shear
# strain is the tangent of the angle.
AXES = (b'x', b'y', b'z', b'xy', b'xz', b'yz')
Stretch = namedtuple('Stretch', 'axis rate free')
# The modulus is the slope up to this strain; the property's name states it.
FIRST_PART = 0.01


def read(ai, prefix, ensemble, box, lean, picoseconds):
    """The stretching AI's settings ask for in a production of ENSEMBLE
    that takes PICOSECONDS, or None.  BOX: is there a periodic cell; LEAN(axis): would stretching the cell's
    length along AXIS also turn its other edges."""
    if not ai.flag(prefix + 'Stretch'):
        return None
    name = ai.choice(prefix + 'StretchAxis', b'x', AXES)
    axis = AXES.index(name)
    if not box:
        ai.error(b'stretching needs a periodic cell; add one in the Periodic Builder')
    if ensemble == b'NPT':
        ai.error(b'the barostat of NPT would work against the stretching along ' + name + b'; choose NVT as the ensemble '
                 b'(with the other directions free, those two are kept at zero pressure)')
    if axis < 3 and lean(axis):
        ai.error(b'the cell leans along ' + name + b', so changing its length there would also shear it; '
                 b'use a cell with right angles, or an axis no edge leans along')
    free = ai.choice(prefix + 'StretchSides', b'free', (b'free', b'fixed')) == b'free'
    if ai.choice(prefix + 'StretchBy', b'final strain', (b'final strain', b'rate')) == b'rate':
        rate = signed(ai, prefix + 'StretchRate', b'0.001', b'the stretching rate')
    else:
        rate = signed(ai, prefix + 'StretchStrain', b'3.0', b'the final strain') / 100 / picoseconds
    if axis > 2 and abs(rate * picoseconds) > 0.5:
        ai.error(b'the run would shear the cell by more than 50 %; use fewer steps, or a smaller rate or strain')
    if axis < 3 and rate * picoseconds <= -0.5:
        ai.error(b'the run would press the cell to less than half its length; use fewer steps, or a smaller rate or strain')
    return Stretch(axis, rate, free)


def signed(ai, key, default, what):
    text = ai.value(key).strip() or default
    try:
        number = float(text)
    except ValueError:
        number = 0.0
    if not 0 < abs(number) < float('inf'):
        ai.error(what + b" must be a number other than 0 (negative: compression), not '" + text + b"'")
    return number


def slope(points):
    """Slope of the least-squares line through POINTS up to FIRST_PART, None
    with too few of them.  The line need not pass through zero: a cell that was
    not relaxed starts with a stress."""
    first = [(e, s) for e, s in points if abs(e) <= FIRST_PART * (1 + 1e-9)]
    if len(first) < 5:
        return None
    me, ms = (sum(p[k] for p in first) / len(first) for k in (0, 1))
    spread = sum((e - me) ** 2 for e, _ in first)
    return sum((e - me) * (s - ms) for e, s in first) / spread if spread else None


def show(points, free, shear=False):
    """Print the properties of a curve: POINTS are (strain, stress in GPa), the
    stress positive when the cell pulls back."""
    if len(points) < 2:
        return
    print('key: STRESSSTRAIN\nsize:\n%d 1\nrowlabels:\n%s\ncolumnlabels:\nStress\nvalues:' % (
        len(points), ' '.join('%.6g' % (100 * e) for e, _ in points)))
    print('\n'.join('%.6g' % s for _, s in points) + '\nEND')
    modulus = slope(points)
    if modulus is not None:
        # With the sides held the slope is a stiffness (C11 of a cubic crystal
        # along its edge), which is larger than Young's modulus.
        print('key: %s\nsize:\n1\nvalues:\n%.5g\nEND' % ('MDSHEAR' if shear else 'MDYOUNG' if free else 'MDSTIFF', modulus))
