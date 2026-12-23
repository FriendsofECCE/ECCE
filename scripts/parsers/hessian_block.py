"""The HESSIAN result: upper triangle of the Cartesian Hessian, one number per line group.

Shared by the readers of each code (orca.hessian, gaussian-16.hessian, ecceqm.parse).
"""
import sys

# A larger system would put hundreds of thousands of values into every
# calculation, for an analysis that is meant for molecules of this size.
MAX_ATOMS = 200
UNITS = "Hartree/Bohr**2"


def emit(upper, n3):
    # upper: n3*(n3+1)/2 numbers as text, row by row: (0,0) (0,1) .. (0,n3-1) (1,1) ..
    if n3 <= 0 or n3 % 3 or n3 // 3 > MAX_ATOMS or len(upper) != n3 * (n3 + 1) // 2:
        return
    out = ["key: HESSIAN", "size:", str(len(upper)), "values:"]
    for i in range(0, len(upper), 10):
        out.append(" " + " ".join(upper[i:i + 10]))
    out += ["units:", UNITS, "END"]
    sys.stdout.write("\n".join(out) + "\n")


def upper_from_lower(lower, n3):
    # lower: row-wise lower triangle (1,1) (2,1) (2,2) (3,1) ..; the same numbers
    # taken column-wise are the upper triangle taken row-wise.
    upper = []
    for i in range(n3):
        for j in range(i, n3):
            upper.append(lower[j * (j + 1) // 2 + i])
    return upper


def upper_from_full(full, n3):
    # full: rows of the n3 x n3 matrix; a code writes it with rounding noise
    # below the symmetry, so the two halves are averaged.
    return ["%.10E" % ((float(full[i][j]) + float(full[j][i])) / 2)
            for i in range(n3) for j in range(i, n3)]
