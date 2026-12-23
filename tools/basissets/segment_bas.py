"""Split the zero-padded general contractions bse2bas.py writes for segmented
sets into one segmented contraction per column.

BSE stores x2c-*all and SARC sets as general contractions with zeros where a
primitive is not used; ECCE's writers and the Basis Set Tool expect segmented
shells.  A contraction in which any primitive is nonzero in two columns is
truly general and is left alone.

usage: segment_bas.py IN.BAS > OUT.BAS
"""
import sys

def flush(head, rows, out):
    if head is None:
        return
    letters = head.split("shell=")[1].split()[0]
    ncol = int(head.split("num_coefficients=")[1])
    vals = [[float(x.replace("D", "E")) for x in r.split()[1:]] for r in rows]
    if ncol == 1 or any(sum(v != 0 for v in row) > 1 for row in vals):
        out.append(head); out.extend(rows); return
    for c in range(ncol):
        idx = [i for i, row in enumerate(vals) if row[c] != 0]
        out.append("contraction shell=%s num_primitives=%d num_coefficients=1"
                   % (letters[c], len(idx)))
        for i in idx:
            out.append("%s %s" % (rows[i].split()[0], rows[i].split()[1 + c]))

out, head, rows = [], None, []
for line in open(sys.argv[1]):
    line = line.rstrip("\n")
    if line.startswith("contraction"):
        flush(head, rows, out); head, rows = line, []
    elif line.startswith("atom="):
        flush(head, rows, out); head, rows = None, []; out.append(line)
    elif line.strip():
        rows.append(line)
flush(head, rows, out)
print("\n".join(out))
