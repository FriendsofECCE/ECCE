// The ties of each crystal system (tdat/CrystalSystem.H, #345).
#include <cstdio>
#include <string>

#include "tdat/CrystalSystem.H"

using namespace CrystalSystem;

static int failures = 0;

static void check(bool ok, const std::string& what)
{
  if (!ok) { failures++; std::printf("FAIL %s\n", what.c_str()); }
}

static bool exact(const Cell& p, const Cell& q) { return same(p, q, 0, 0); }

int main()
{
  // Every value different, so a missing tie shows.
  const Cell odd = {{ 4, 5, 6, 70, 80, 100 }};
  const struct { System s; Cell to; } expected[] = {
    { TRICLINIC,    {{ 4, 5, 6, 70, 80, 100 }} },
    { MONOCLINIC,   {{ 4, 5, 6, 90, 80, 90 }} },
    { ORTHORHOMBIC, {{ 4, 5, 6, 90, 90, 90 }} },
    { TETRAGONAL,   {{ 4, 4, 6, 90, 90, 90 }} },
    { HEXAGONAL,    {{ 4, 4, 6, 90, 90, 120 }} },
    { RHOMBOHEDRAL, {{ 4, 4, 4, 70, 70, 70 }} },
    { CUBIC,        {{ 4, 4, 4, 90, 90, 90 }} } };
  for (const auto& e : expected) {
    const std::string n = name(e.s);
    check(exact(applied(e.s, odd), e.to), n + ": the tied values");
    check(fits(e.s, e.to), n + ": its own cell fits");
    check(suggest(e.to) == e.s, n + ": suggested from its own cell");
    check(fits(e.s, odd) == (e.s == TRICLINIC), n + ": the odd cell");
    check(changes(e.s, e.to).empty(), n + ": nothing to change");
    System back = COUNT;
    check(fromName(n, back) && back == e.s, n + ": by name");
  }
  System none;
  check(!fromName("quasicrystal", none), "an unknown name");

  check(isTied(TETRAGONAL, B) && !isTied(TETRAGONAL, C) && isTied(TETRAGONAL, GAMMA)
        && !isTied(TETRAGONAL, A), "tetragonal: b and the angles are tied, a and c free");
  check(!isTied(RHOMBOHEDRAL, ALPHA) && isTied(RHOMBOHEDRAL, BETA),
        "rhombohedral: alpha is typed, beta follows");
  check(!isTied(MONOCLINIC, BETA), "monoclinic: beta is typed");

  // The tolerance: rounding fits, a real distortion does not.
  const Cell rounded = {{ 4.594, 4.5941, 2.959, 90, 90.01, 90 }};
  check(suggest(rounded) == TETRAGONAL, "a rounded tetragonal cell");
  const Cell distorted = {{ 4.594, 4.614, 2.959, 90, 90, 90 }};
  check(suggest(distorted) == ORTHORHOMBIC, "b 0.02 longer than a");
  const Cell tilted = {{ 4.594, 4.594, 2.959, 90, 90.5, 90 }};
  check(suggest(tilted) == MONOCLINIC, "beta 90.5");
  // The primitive cell of an fcc crystal.
  const Cell fcc = {{ 3.84, 3.84, 3.84, 60, 60, 60 }};
  check(suggest(fcc) == RHOMBOHEDRAL, "primitive fcc cell");

  check(changes(TETRAGONAL, distorted) == "b: 4.614 to 4.594 Å\n",
        "the change in words: " + changes(TETRAGONAL, distorted));

  const struct { int n; System s; } groups[] = {
    { 1, TRICLINIC }, { 2, TRICLINIC }, { 3, MONOCLINIC }, { 15, MONOCLINIC },
    { 16, ORTHORHOMBIC }, { 74, ORTHORHOMBIC }, { 75, TETRAGONAL },
    { 142, TETRAGONAL }, { 143, HEXAGONAL }, { 194, HEXAGONAL },
    { 195, CUBIC }, { 230, CUBIC }, { 0, TRICLINIC }, { 231, TRICLINIC } };
  for (const auto& g : groups)
    check(ofSpaceGroup(g.n, false) == g.s, "space group " + std::to_string(g.n));
  check(ofSpaceGroup(166, true) == TRICLINIC, "R-3m ties nothing");

  // Undo and Redo bring back the choice with the cell.
  Memory memory;
  const Cell before = {{ 10, 12, 14, 90, 90, 90 }}, tied = {{ 10, 10, 14, 90, 90, 90 }},
             freed = {{ 10, 13, 14, 90, 90, 90 }};
  check(memory.of(before, TETRAGONAL) == TRICLINIC, "an unknown cell drops the choice");
  check(memory.of(tied, TETRAGONAL) == TETRAGONAL, "or keeps it when it fits");
  memory.keep(before, TRICLINIC);
  memory.keep(tied, TETRAGONAL);
  check(memory.of(before, TETRAGONAL) == TRICLINIC, "undo of the choice");
  check(memory.of(tied, TRICLINIC) == TETRAGONAL, "redo of the choice");
  memory.keep(tied, TRICLINIC);
  memory.keep(freed, TRICLINIC);
  check(memory.of(tied, CUBIC) == TRICLINIC, "the last choice for a cell counts");
  for (int i = 0; i < 100; i++) memory.keep({{ 20.0 + i, 5, 6, 90, 90, 90 }}, ORTHORHOMBIC);
  check(memory.of(tied, TETRAGONAL) == TETRAGONAL, "the oldest cells are forgotten");

  std::printf(failures ? "%d failure(s)\n" : "crystal systems: all correct\n", failures);
  return failures != 0;
}
