#!/usr/bin/env python3
################################################################################
#
# Purpose:
# Parses ORCA's "MOLECULAR ORBITALS" block into MO/ORBENG/ORBOCC (and, for
# UHF/UDFT, MOBETA/ORBENGBETA/ORBOCCBETA). Requires ai.orca's unconditional
# "%output\n  Print[P_MOs] 1\nend\n" block -- without it ORCA only prints
# orbital energies/occupations (truncated to the first 10 virtuals) and
# leaves the coefficient matrix in the binary .gbw file.
#
# Real ORCA 6.1.1 shape (RHF/STO-3G H2O and UHF/STO-3G O2 test runs, this
# session), one "column-group" of up to 6 orbitals at a time, repeated
# until all orbitals are covered, e.g.:
#
#                       0         1         2         3         4         5
#                  -20.24383  -1.26327  -0.61112  -0.45287  -0.39092   0.59535
#                    2.00000   2.00000   2.00000   2.00000   2.00000   0.00000
#                   --------  --------  --------  --------  --------  --------
#   0O   1s        -0.994158 -0.233196 -0.000000  0.102896 -0.000000  0.130544
#   ...
#                       6
#                    0.72749
#                    0.00000
#                   --------
#   0O   1s         0.000000
#   ...
#
# Column-groups within one spin channel are NOT separated by a blank line;
# a blank line only appears between the alpha and beta channels for UHF/UDFT
# (confirmed: RHF prints one unbroken run of groups, UHF prints alpha
# groups, one blank line, then beta groups with different eigenvalues)
# -- so splitting the whole block on blank lines cleanly separates spins.
#
# ORCA's own row order is NOT sorted by angular momentum for a NAMED
# basis: a def2-SVP transition metal prints e.g. "S,S,S,S,S,P,P,D,D,P,F"
# (a polarization p shell after the d shells), because ORCA prints
# shells in its internal library order, not grouped by l. ECCE's own
# basis storage (TGBSConfig, and everything that enumerates it --
# BasisFlatten::flatten, ComputeMoCmd, MoCoeffs, MoDiagramPanel,
# MullikenPanel) is always l-sorted per atom. Left unreordered, the
# coefficient columns are silently assigned to the wrong basis function
# from the D shell onward for any such element: MOs no longer satisfy
# cT S c = 1 (issue: CrO/Cr(CO)6 norms 0.7-105 before this fix). Each
# row carries its own AO label (e.g. "1s", "2pz", "1dxy", "1f+3"), which
# is enough to recover the angular momentum and do a per-atom, STABLE
# sort by l -- "stable" so shells of the same l keep ORCA's relative
# order, which is what makes this match ECCE's own order (verified by
# re-parsing and checking cT S c on real jobs, not assumed).
#
################################################################################

import re
import sys
from xtb_parse import configure_streams, number


def numeric(value):
    return number(value.decode("utf-8", "replace"), integer=True)


# Coefficients are copied, not recalculated: even a damaged token must keep
# its original bytes. Numeric coercions use permissive text decoding.
# ORCA's fixed-width fields can run together: "0.452636-11.266403" or
# "11.344124150.444498". Values share a decimal count; the last token's
# tail supplies that count when a token contains more than one point.
def split_fixed(text):
    tokens = re.findall(rb"[^ \t\n\r\f\v]+", text, re.ASCII)
    if not any(t.count(b".") > 1 for t in tokens):
        return tokens
    match = re.search(rb"\.(\d+)$", tokens[-1], re.ASCII)
    decimals = len(match[1]) if match else 0
    if not decimals:
        return tokens
    return re.findall(rb"-?\d*\.\d{" + str(decimals).encode("ascii") + rb"}", text, re.ASCII)


# Angular momentum letter -> l for the AO label (1s/2pz/1dxy/1f+3/...).
L_OF_LETTER = {letter: i for i, letter in enumerate(b"spdfghi")}


def canonical_row_order(meta):
    # Group by contiguous atom, then sort stably by l within each atom.
    # Shells sharing l keep ORCA's own order, matching ECCE basis storage.
    order = []
    start = 0
    while start < len(meta):
        atom = numeric(meta[start][0])
        end = start
        while end < len(meta) and numeric(meta[end][0]) == atom:
            end += 1
        def angular(i):
            match = re.search(rb"^\d*([A-Za-z])", meta[i][1], re.ASCII)
            return L_OF_LETTER.get(match[1].lower()[0], 0) if match else 0
        order.extend(sorted(range(start, end), key=angular))
        start = end
    return order


def parse_segment(lines):
    energy, occ, coeff, meta = {}, {}, {}, []
    nmo = nbas = i = 0
    order = None  # computed once from the first column-group's rows
    def at(i):
        return lines[i] if i < len(lines) else b""
    while i < len(lines):
        # Header line: only integers and whitespace.
        if not re.search(rb"^\s*\d+(\s+\d+)*\s*$", lines[i], re.ASCII):
            break
        idx = re.findall(rb"[^ \t\n\r\f\v]+", lines[i], re.ASCII)
        en, occupations = split_fixed(at(i + 1)), split_fixed(at(i + 2))
        i += 4  # discard the dashed separator
        row = 0
        while i < len(lines):
            match = re.search(rb"^\s*(\d+)([A-Za-z]+)\s+(\S+)\s+(.+)$", lines[i], re.ASCII)
            if not match:
                break
            vals = split_fixed(match[4])
            for j, col in enumerate(idx):
                coeff[col, row] = vals[j] if j < len(vals) else b""
            if order is None:
                meta.append((match[1], match[3]))
            row += 1
            i += 1
        nbas = max(nbas, row)
        if order is None:
            order = canonical_row_order(meta)
        for j, col in enumerate(idx):
            m = numeric(col)
            nmo = max(nmo, m + 1)
            energy[m] = en[j] if j < len(en) else b""
            occ[m] = occupations[j] if j < len(occupations) else b""
    if order is not None and nbas > 0:
        coeff = {(col, new): coeff.get((col, old), b"")
                 for col in {col for col, _ in coeff}
                 for new, old in enumerate(order)}
    return ([energy.get(m, b"") for m in range(nmo)],
            [occ.get(m, b"") for m in range(nmo)], coeff, nbas)


def labels(n, prefix):
    return [prefix + str(i).encode("ascii") for i in range(1, n + 1)]


def emit(text):
    sys.stdout.buffer.write(text)


def print_mo(mo, eng, occupation, energy, occ, coeff, nbas):
    nmo = len(energy)
    if not nmo or not nbas:
        return False
    for key, values, units in ((eng, energy, b"Hartree"), (occupation, occ, b"electrons")):
        emit(b"key: %s\nsize:\n%d\nvalues:\n%s\nunits:\n%s\nEND\n" %
             (key, nmo, b" ".join(values), units))
    emit(b"key: %s\nsize:\n%d %d\nrowlabels:\n" % (mo, nmo, nbas))
    for i, label in enumerate(labels(nmo, b"MO-"), 1):
        emit(label + b" " + (b"\n" if i % 8 == 0 else b""))
    emit(b"\ncolumnlabels:\n")
    for i, label in enumerate(labels(nbas, b"BasFun-"), 1):
        emit(label + b" " + (b"\n" if i % 6 == 0 else b""))
    emit(b"\nvalues:\n")
    for m in range(nmo):
        emit(b"".join(coeff.get((str(m).encode("ascii"), b), b"") + b" "
                      for b in range(nbas)) + b"\n")
    emit(b"END\n")
    return True


# Point tables share the coefficient parser and AO ordering with final MOs.
# orca.ptmo selects tables only for converged scans or available IRC sets.
def print_point_tables(mo, orb, energy, occ, coeff, nbas):
    nmo = len(energy)
    if not nmo or not nbas:
        return
    rowlabels = b" ".join(labels(nmo, b"MO-"))
    emit(b"key: %s\nsize:\n1 %d 2\nrowlabels:\n%s\ncolumnlabels:\nEnergy Occupation\nvalues:\n" %
         (orb, nmo, rowlabels))
    for e, o in zip(energy, occ):
        emit(e + b" " + o + b"\n")
    emit(b"units:\nNA\nEND\n")
    emit(b"key: %s\nsize:\n1 %d %d\nrowlabels:\n%s\ncolumnlabels:\n%s\nvalues:\n" %
         (mo, nmo, nbas, rowlabels, b" ".join(labels(nbas, b"BasFun-"))))
    for m in range(nmo):
        emit(b" ".join(coeff.get((str(m).encode("ascii"), b), b"")
                       for b in range(nbas)) + b"\n")
    emit(b"units:\nElectrons\nEND\n")


def main(point_only=False):
    configure_streams()
    runtype = sys.argv[2] if len(sys.argv) > 2 else ""
    segments, current = [], []
    # Perl chomp removes LF only. Blank lines separate alpha and beta;
    # trailing empty segments before the following section are dropped.
    for line in sys.stdin.buffer:
        line = line.rstrip(b"\n")
        if re.search(rb"^\s*$", line, re.ASCII):
            if current:
                segments.append(current)
            current = []
        else:
            current.append(line)
    if current:
        segments.append(current)
    printed = False
    for spin, segment in enumerate(segments[:2]):
        parsed = parse_segment(segment)
        suffix = b"BETA" if spin else b""
        if not point_only:
            printed |= print_mo(b"MO" + suffix, b"ORBENG" + suffix, b"ORBOCC" + suffix, *parsed)
        elif re.search(r"IRC|Geo", runtype, re.ASCII | re.I):
            print_point_tables(b"PTMO" + suffix, b"PTORB" + suffix, *parsed)
    # MoAoOrder::reorderToNative() must know the columns are canonical
    # (atom, l, shell-of-that-l). Older/other-code data means native order.
    if printed:
        emit(b"key: MOAOORDER\nsize:\n1\nvalues:\nangular-momentum\nEND\n")


if __name__ == "__main__":
    main()
