# Basis sets

## "This calculation has a wrong effective core potential from an older ECCE"

In ECCE 9.7.0 and earlier, the effective core potentials of LANL2TZ, LANL2TZ+,
LANL2TZ(f), LANL08 and modified LANL2DZ were wrong in NWChem inputs. So were
the entries def2-...-ecp in the list of effective core potentials, if you chose
one there yourself. Choosing def2-SVP or def2-TZVP as the basis set was right.

A calculation keeps the potential it was made with, and so does a copy of it.
**Verify** reports such an input:

- **Not run yet:** choose the basis set again, then save. The new input has the
  right potential.
- **Already run:** ECCE does not change it. Its energies, geometry and
  frequencies are wrong. Make a copy, choose the basis set again and run it.
