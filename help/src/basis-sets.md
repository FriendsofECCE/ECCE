# Basis sets

A basis set describes the orbitals a calculation may use. You choose it in
the Calculation Editor, in the **Basis Set** panel. A basis set can be given
to one of three kinds of target.

- **The whole molecule.** One set for every atom. This is the usual choice
  and the right one unless you have a reason to do otherwise.
- **An element.** All atoms of one element get the same set, for example
  def2-TZVP on O and def2-SVP on H. Every element in the molecule needs a
  set; if you leave one out, ECCE says so.
- **A single atom.** Type the atom's name (H1, O2, ...) as the target. That
  atom gets its own set; the other atoms of its element keep the element's
  set.

## When a mixed basis makes sense

- Diffuse functions on the atom that carries a negative charge, for example
  the oxygen of an anion, where the extra electron is spread far from the
  nucleus. The other atoms do not need them.
- A larger set on the atoms where the reaction happens, and a smaller one on
  the spectators.

Use a mixed basis only for such a reason. Do not mix sets to save time
without checking that the result you want does not change.

## Never compare energies of different sets

An energy depends on the basis set. Two energies are comparable only when
the calculations used the same set on every atom. Compare energy
differences (a reaction energy, a barrier) between calculations that share
one basis setup, never total energies from different sets.

## Where the basis sets come from

The list of basis sets comes with ECCE and is read from the ECCE installed on
your own computer, also when your calculations are on a central server. When
ECCE is updated on your computer, the list is updated too.

Each calculation stores the exponents and coefficients of its basis set. So a
calculation made with a set that is new in a later ECCE still opens in an older
one, with its basis set. Only the list to choose from lacks the new name.
Basis sets you import are stored in the calculation too, and an update of ECCE
does not change them.

For the person who runs a central server: versions of ECCE from before this
change read the server's copy of the list. After an update of the server, run
`ecce-dataserver-start` once; it renews the copy, also while the server is
running. A list of your own belongs in another folder on the server, with its
address as `<BasisSet>` in each client's `DataServers` file. ECCE then uses
that one.

## What ECCE keeps with a single-atom set

The set is stored with the atom's number and element. When you change the
molecule, the set stays with its atom. If that atom is deleted or becomes
another element, the set is dropped, and the editor's notes say whose set it
was. It is never given to another atom. Calculations saved before the atom
was stored are matched by the atom's name, and the notes tell you when
several atoms have that name.

Single-atom sets are written into the input for NWChem, Gaussian 16 and
ORCA. For the other codes ECCE writes no input and says so.

For Gaussian 16 the input always says whether d and f functions are spherical
(5D 7F) or Cartesian (6D 10F), also for a set Gaussian already has by name, so
that the energy does not depend on a default of Gaussian's.

If one atom's set has an effective core potential and the other atoms of that
element have none, or the other way round, use ORCA or Gaussian 16. NWChem
would give the potential to all atoms of the element, so ECCE writes no input
and names the atom. Give all atoms of the element a potential, or none.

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
