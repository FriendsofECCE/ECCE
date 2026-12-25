# tests/symmetry — are the character tables right?

```
tests/symmetry/run_tests.py       check every table
tests/symmetry/run_tests.py -v    show each check
```

Exit 0 if every table is sound, 1 otherwise. No build, no display, no
chemistry codes.

## Why

`data/client/config/CharacterTables` is a hand-entered grid of small
integers — exactly the kind of data a transcription slip survives in. A
wrong sign in one cell gives a table that still *looks* like a character
table and silently misassigns one irrep, which would then propagate into
every MO symmetry label built on it (#132).

It does not have to be checked by eye. The great orthogonality theorem
makes the data self-verifying.

## What is checked

| | |
|---|---|
| class counts sum to the group order | catches a missing or duplicated class |
| squared dimensions sum to the group order | catches a wrong dimension |
| every irrep's own norm equals the order | catches most single-cell errors |
| distinct irreps are orthogonal | catches the rest |
| distinct classes are orthogonal, normalised | independent of the row checks |
| as many irreps as classes | catches a whole row left out |
| **(x, y, z) reduces to the recorded irreps** | catches a row **swap** |

## The one orthogonality cannot catch

Swapping two whole rows leaves **every** orthogonality relation intact —
it is a relabelling, so the table stays perfectly self-consistent while
two irreps wear each other's names. That was confirmed, not assumed: the
Td T₁/T₂ swap passed the orthogonality checks cleanly.

The fix is to tie a label to something physical. The character of the
3-D Cartesian representation follows from the class *names* alone —
1+2cos θ for a proper rotation, −1+2cos θ for an improper one, 1 for a
mirror, −3 for inversion — so reducing it and comparing against the
`translations:` line is an independent constraint. In Td it must come
out T₂, in Oh T₁ᵤ, in D3h E′+A₂″.

Every check here was self-tested by introducing the error and watching
it fail: a flipped sign, a row swap, a renamed irrep, a g/u mislabel.

## Complex irreps

C3-C6, Cnh, S4/S6/S8, T and Th have complex-conjugate irrep pairs. Each
pair is one real 2-D row (`2cos(2 pi k j/n)`) on a `separable:` line, with
norm 2h. The checks count such a row as two irreps, halve its squared
dimension, expect norm 2h, and test columns through each class's inverse
(taken from the class names). `reduce()` divides its raw sum by 2h; the
C++ test reduces the Cartesian representation and known reducible ones
(atom orbits) per new group.

## The C++ loader

`CharacterTable` reads the same file and provides the reduction formula,
`n_i = (1/h) Σ_c n_c χ_i(c) χ(c)`. It is checked separately, because the
data being sound says nothing about the parser: one that drops a row, or
goes off by one between `classes` and `counts`, leaves a table that is
still internally consistent and simply describes a different group.

It is checked against the same oracle — what (x, y, z) spans, computed
from the class names — so the check does not come from the numbers being
read.

The parsing deliberately has no ECCE runtime dependency (`loadFile()`
takes a path; only the convenience `lookup()` consults `$ECCE_HOME`), so
the test compiles with plain g++ and needs no build tree.

A reduction that comes out negative or non-integral is **refused, not
rounded**. That case means the characters handed in are not a
representation of the group, and the likeliest cause is a wrong frame —
rounding would turn that into a plausible answer.

## The symmetry operations

`symops` (`src/apps/symmetry/symops.f`) prints the operation matrices for
a named point group. It is a wrapper, not a new algorithm: `gensym` has
always turned a group name into exactly these matrices — `spgen` holds
the generators, `gensym` multiplies them out — and `cleansym`, `genmol`,
`genmollat` and `getfrag` all use them to build and clean structures.
Nothing ever made them available to the rest of ECCE, which needs them to
decide how a set of atomic orbitals transforms (#132).

**`gensym` does not return the identity.** It hands back the other h−1
operations, which is what the structure tools need and is not a complete
group. Checked rather than assumed: for all thirteen groups it returns
exactly one fewer than the group order. `symops` writes the identity
first, so its count *is* the group order.

That makes the count a cross-check between **two unrelated sources** —
PNNL's Fortran generator tables and a hand-entered character table,
neither derived from the other. They agree for every group, and so do
two deeper facts:

- the number of **conjugacy classes** equals the number of irreps
- the **class sizes** match the `counts:` line

And the matrices are checked to be a group at all: every determinant
±1, the identity present, and **closure** under multiplication — the
check that would catch a generator table producing a plausible but
incomplete set. Self-tested by corrupting one operation and watching
closure fail.

Skipped with a message when `symops` is not built, so the suite still
runs in the no-build CI job. `ECCE_TEST_SYMOPS` points at it elsewhere.

## The C++ autosym

`src/apps/symmetry/autosym.cpp` is the C++ port of `autosym.f`, and what ECCE
runs by default: the same group and the same standard frame, atom by atom,
unless the group's operations do not hold there.
The comment at its top gives the rules of the frame. Run the threshold checks
against it with:

```sh
cmake --build build-cmake --target autosym_cpp
ECCE_TEST_AUTOSYM="$PWD/build-cmake/autosym_cpp" tests/symmetry/run_tests.py
```

Those checks pin water (`C2V` at 0.01 Å and `CS` at 0.05 Å), ammonia
(`C3V` at 0.01 Å), methane (`TD` at 0.01 Å), and Builder geometries for
benzene (`D6H`) and cyclohexane (`D3D`). The latter catch nearly collinear
anchor vectors and distinguish `Dnd` from `Dnh`. B(OH)3 (`C3H`) is pinned
at 0.05 Å, the tolerance needed by its rounded Builder geometry. Without
`ECCE_TEST_AUTOSYM` they run the Fortran executable.

The same reference corpus checks the C++ `cleansym` migration. Build both
implementations, then run the baseline and opt-in C++ cleaner against the same
reference cases:

```sh
cmake --build build-cmake --target autosym autosym_cpp cleansym cleansym_cpp getfrag getfrag_cpp genmol genmol_cpp genmollat genmollat_cpp symops symops_cpp
python3 tests/symmetry/reference/run_tests.py --only cleansym --quiet
ECCE_CXX_SYMMETRY=1 python3 tests/symmetry/reference/run_tests.py --only cleansym --quiet
ECCE_CXX_SYMMETRY=1 python3 tests/symmetry/reference/run_tests.py --only getfrag --quiet
ECCE_CXX_SYMMETRY=1 python3 tests/symmetry/reference/run_tests.py --only genmol --quiet
ECCE_CXX_SYMMETRY=1 python3 tests/symmetry/reference/run_tests.py --only genmollat --quiet
ECCE_CXX_SYMMETRY=1 python3 tests/symmetry/reference/run_tests.py --only symops --quiet
python3 tests/symmetry/reference/compare_periodic_tables.py \
  --fortran build-cmake/genmollat --cpp build-cmake/genmollat_cpp
```

The C++ programs take the 46 molecular point groups' generators from the same
recipe tables as the periodic groups and expand them in the order of
`gensym.f`, which decides the order of the atoms genmol writes.
`reference/compare_random.py --fortran DIR --cpp DIR` compares genmol, symops and
autosym, and Find, Clean and Generate in sequence, on random atoms in every
group. Where the operations of the Fortran's group do not map the molecule onto
itself within three thresholds, the C++ must give a group for which they do;
everywhere else it must give the Fortran's answer or a larger group that holds,
and for an undistorted molecule at least the group it was made with.
`reference/expected_cxx/` has the corpus cases in which the C++ finds a larger
group; `reference/point_groups_test.py --impl DIR` turns some twenty molecules of
the common point groups at random, a few of them with only a lower symmetry.
`reference/wrong_axes_test.py --impl DIR` runs Find and Clean on five such
molecules (`wrong_axes.txt`), and checks that Clean refuses to move an atom by
more than ten thresholds (at least 0.1 Å). `reference/cubic_molecules_test.py
--impl DIR` turns cubic molecules (adamantane, cubane, C60 and others) at random;
the Fortran gives C1 for some of the orientations. The cleaner performs the same nearest-atom orbit averaging as `sym_avg.f`. This keeps
the full `spgen` molecular coverage without linking the Fortran module/runtime
into the C++ executable.

At runtime, `SymmetryOps` reads `ECCE_CXX_SYMMETRY` when the application
starts. Unset or `1`, all run the C++; `0` selects the Fortran for all. The reference-test runner takes all the ports under
`1`, as in the ctest `symmetry_reference_cxx`.

The C++ fragment tools share ports of `findfrag.f` and `dosymops.f`, including
the greedy irreducible-fragment selection, orbit expansion, duplicate removal,
and original-atom ordering. The complete 230 space-group, 80 layer-group, and
99 line-group tables are now present in the C++ generator path. `spgen_periodic.cpp`
resolves their packed recipes into Seitz generators, applies origin shifts and
centering vectors, then expands the operators in the same order as `gensym.f`.
`genmollat_cpp` uses those operators directly and has no runtime Fortran
fallback. Its periodic input/output behavior is covered by the reference cases.

`reference/getfrag_test.py --impl DIR` checks `getfrag_cpp` against stored
answers of the Fortran, with all digits of the coordinates: which of several
equivalent atoms is kept depends on the last one.

## Scope

The first migration targets common groups for AH_n and ML_n, including C1,
Cs, Ci, C2, C2v, C3v, C4v, C2h, D2h, D3h, D3d, D4h, D6h, Td, and Oh.

Only **real** characters. The cyclic groups Cn with n > 2 have complex
characters for their E irreps; none of the above is one, and a group
that needs them must not be added without extending the format rather
than rounding them.
