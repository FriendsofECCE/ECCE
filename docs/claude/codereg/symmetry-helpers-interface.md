---
type: map
title: "The Fortran symmetry helpers: how ECCE calls them, and which parts of their output are contract (#422)"
area: codereg
paths: ["src/apps/symmetry/", "src/tdat/chemistry/SymmetryOps.C", "src/tdat/chemistry/Fragment.C", "src/tdat/chemistry/MoFragments.C", "tests/symmetry/reference/"]
issues: [422, 1458, 1475, 1478, 1489]
---
**Any port of `autosym`, `cleansym`, `symops`, `genmol`, `getfrag`,
`genmollat` must keep this interface; `tests/symmetry/reference/run_tests.py
--impl <dir-or-prefix>` checks it** (corpus `corpus/`, Fortran goldens
`expected/`; `make_corpus.py` and `generate_goldens.py` rebuild them;
`generate_goldens.py --check-determinism` shows the Fortran is deterministic).
It lives in `reference/` because `tests/symmetry/run_tests.py` is the MO-diagram
suite. All programs are separate processes resolved by `Ecce::ecceBinCommand`.

## Which implementation runs (#1458)
Unset or `1`, `ECCE_CXX_SYMMETRY` gives the C++ (`*_cpp`); `0` is all Fortran.
The switch is `SymmetryOps::helperCommand`, also used by `Fragment.C`; only
symops in `MoFragments.C` always runs the Fortran.

**getfrag keeps one of several equivalent atoms by the last bit** of their
distances, so `findIrreducible` compares square roots (squares break ties that
the root leaves), gives a tie to the atom kept first and then the first in the
list, and takes an image strictly nearer than the threshold; `<=` and squares
gave other atoms in 1 % of random molecules. The corpus has six digits and
cannot show it: `reference/getfrag_test.py` has stored cases with all digits.
Only wanted difference: no atoms give 0, not atom 1.

**autosym's frame** (rules at the top of `autosym.cpp`) follows the input: the
first atom off the unique axis, the first pair of like atoms that gives cubic
axes. With equal moments the axes come from the Fortran's own diagonalisation,
so a library routine gives another, equivalent frame, and for a molecule lying
exactly on the axes the choice can hang on the last bit: with fused
multiply-add 12 of the 234 reference cases came back in another frame. Both
versions are therefore built with `-ffp-contract=off`; keep it.
Three faults of the Fortran, the only deliberate differences:
- three equal moments and no axes found: it answers C1 and returns two atoms
  moved outwards by 1 %. Real cubic molecules get this in some orientations
  (adamantane, P4O6, cubane; most often shells of 12 or more atoms), because the
  first two axes that pass may be one axis twice or not at right angles. The C++
  then takes the highest cubic group that holds (`searchCubic`), else C1 with the
  molecule unchanged: also for an accidental spherical top of lower symmetry.
- a group whose operations do not map the molecule onto itself, most often a
  cubic molecule with wrong twofold axes (as T, TH or even its true group),
  because the first two axes that pass are taken and elements are ignored;
  Clean then moved atoms by up to 1 A. The C++ checks its answer with the
  operations of `gensym` (`checkedGroup`, 3 x threshold) and only then searches
  again (#1475). Right answers must stay the Fortran's, frame included.
- a group that holds but is **too low** in some orientations and atom orders
  (#1478), about one in five random molecules. y goes through the first atom off
  the axis and vertical planes are only looked for on x and y ((CH3)3CCl as C3);
  twofold axes are searched in steps of 0.5 degrees (D3 as C3); the order of an
  axis comes from a sum that must exceed 100 thresholds, so a small molecule
  loses its axis (D5h as Cs); inversion counts as an axis S2 in every direction,
  which gives C2h the name `D1D`. `searchLarger` takes planes and axes from
  equivalent atoms, tests the orders on the atoms, and then names and places the
  molecule with the same code, so the frame conventions are the old ones. It
  replaces the answer only by a group with more operations, all within
  3 x threshold and each permuting the atoms with its own period: without the
  last, a small ring of seven passed for D8h at a threshold of 0.1 A.
  30 of the 234 corpus cases have a larger group; `reference/expected_cxx/` has
  their results, `expected/` stays the Fortran's.

Still too low: molecules with three equal moments but no cubic group (C1),
and an axis above C10, whose name has no digit (`D H`).

**I and Ih, and groups without a table** (#1478). `checkedGroup` searches a
spherical top that came out as TH, T or C1 for I and IH. `anyGroupOperations`
in `gensym.cpp` generates C7V, C7H, D7(H,D), C8V, C8H, D8, D8D, the C9/D9 and
C10/D10 groups and S10, in any case (ECCE writes `D7h`); autosym checks with it, and cleansym, genmol and getfrag_cpp accept
them. `molecularGroups()` keeps the 46 of the Fortran, so symops, the Fortran
getfrag and the group menu do not know the generated ones. I and IH
have character tables, D8H and the generated ones have none: the MO diagram
says so and is drawn in C1.
**NWChem stops at `autosym` for a group outside its 46** ("autosym: invalid
group"), so `ai.nwchem` writes `noautosym` and a message; Ih runs there as Th.
For Gaussian see [gaussian-pg-needs-two-digits](gaussian-pg-needs-two-digits.md).
With `ECCE_CXX_SYMMETRY=0` Clean, Generate and irreducible stop at these groups.

`cleansym_cpp` exits 4, writing nothing, when an atom would move by more than
10 thresholds or 0.1 A, whichever is larger; after a right Find it is below 2.

**The order of the operations is the order of the generated atoms**, so
`gensym.cpp` walks generator by generator as `gensym.f`, from the full
generator recipes; a plain closure of the group gives the same set and other
files. `genmol` also counts an input atom as an image of an earlier one by the
SUM of the three differences (3 x threshold), but compares images per axis.
`reference/compare_random.py` compares genmol and symops in order on random
fragments (ctest `symmetry_random_cxx`); the corpus alone had no atoms in
general positions before `genmol/general.*`.

## Calls (stdin and stdout; no file arguments)
All but `symops` read `N`, the threshold (C `%G`), then atoms, from stdin and
write to stdout; the caller drops ghost atoms `X` first and puts the
non-zero exit status in the exception text.

| program | stdin after `N` / threshold | stdout | called from |
|---|---|---|---|
| autosym | per atom: tag line (`%-16s`), then `Z x y z` | group name (a8, upper case), then N lines of 3 x `e24.14` | `SymmetryOps::find` (threshold: Symmetry panel field, default 0.01; MO diagram and `VibAnalysis` use 0.01) |
| cleansym | group (`%-8s`, upper case), then N lines `x y z` | N, then N lines `x y z` | `SymmetryOps::clean`; reads only the N coordinate lines |
| getfrag | group, then tag + `Z x y z` per atom | K, then K 1-based atom numbers to KEEP | `findIrreducible`, `Fragment::generateIrreducibleFragment` (0.01) |
| genmol | as getfrag | N', blank line, then N' lines `a16 tag` + 3 x `e24.14` | `generateFragment`, `Fragment::generateFullMolecule` (0.01) |
| genmollat | group, then `a b c alpha beta gamma`, then atoms with FRACTIONAL coordinates | as genmol, fractional | `generateLatticeFragment` (0.1, Builder Generate and structure read) |
| symops | none; group name is `argv[1]` (stdin only if absent), 2>/dev/null | count, then per operation 3 lines `r1 r2 r3 t` | `MoFragments::symmetryOperations` |

Exit status: 0 ok; 1 reported as "failed to execute"; 2 more than 2000
atoms (symops: unknown group); 3 group not one of the 46 names (cleansym,
genmol, getfrag: `C*V`/`D*H` land here); 4 Clean refused (cleansym_cpp); 255 genmollat cannot match the
group name (message on stdout, not stderr); 127/signal values are reported
as a crash. A non-zero status must stay non-zero.

## What the consumers depend on (compared exactly) 
- **autosym**: group name; the coordinates come back in **the same atom
  order as the input**, centred on the centre of mass and **in the group's
  standard frame**, which is the frame `symops`/gensym matrices are written
  in. The MO diagram, `alignFrames` and genmol rely on the frame, not just
  the geometry, so coordinates are compared atom by atom (1e-6 A); a second
  line says if only the frame differs. The name is lower-cased and
  capitalised by `readSymmetry`.
- **symops**: count equals the group order, the **identity is first**, the
  other operations are used as a set (no consumer indexes into them), so the
  runner compares them order-free (1e-9). Translation column is 0.
- **genmol / genmollat**: atom order is the original atoms first, then the
  generated ones in generation order, tags verbatim; compared in order
  (1e-6 A; fractional 1e-8). An already complete molecule comes back
  unchanged ([genmol-is-handed-the-whole-molecule](genmol-is-handed-the-whole-molecule.md)).
- **getfrag**: the exact list of kept atoms, in file order.
- **cleansym**: coordinates per atom, input order.

## Behaviours the goldens pin (all current, several are bugs; a port must
decide deliberately, not by accident)
- **Threshold works backwards** (Fortran only since #1478): a looser threshold
  finds LOWER symmetry (0.001 H2O C2v, 0.05 Cs). See the corpus `*.t0.001/0.05/0.1` cases.
- **Distortion around 0.003-0.02 A per axis finds odd groups**: C4, C5, C4H,
  C6H, even `D1D`, not only a lower real subgroup. Several are absent from
  the 46 names, so a following `cleansym`/`genmol` exits 3.
- **Linear molecules**: C4V (HCN, CO, HCl) and D4H (N2, CO2, C2H2).
- **Icosahedral B12H12 comes back TH, not IH**.
- **genmollat normalises the name it is given like its tables** (spaces and
  underscores removed), so the Builder's `P2_1/c` (from
  `data/client/config/SpaceGroups`) and `P21/c` give the same structure. A
  port must keep that; the corpus has both spellings and their goldens are
  identical.
- genmollat compares group names case-sensitively; genmol/cleansym upper-case.

Nothing about operation ORDER of symops, the numbers' printed width, or
trailing blanks is depended on.
