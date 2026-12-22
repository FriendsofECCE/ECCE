//  A small melt for the bead tests: chains of beads along x in a periodic
//  box, the later chains crossing its face.
#ifndef TESTS_BEADS_MELT_H
#define TESTS_BEADS_MELT_H

#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <utility>

#include "tdat/BeadTypes.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"

static const double BOX = 12.0, BOND = 0.97;

static int failures = 0;
static void check(bool ok, const std::string& what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) ++failures;
}

static void fillMelt(Fragment& f, int chains, int length)
{
  const BeadType a = { "A", 0.5, "#3070c0", 1.0 };
  const BeadType end = { "chain-end", 0.55, "#c03020", 1.5 };
  const int ta = BeadTypes::add(a), te = BeadTypes::add(end);
  for (int c = 0; c < chains; c++)
    for (int i = 0; i < length; i++) {
      const double x[3] = { c + 0.4 + i * BOND, 1.0 + 1.3 * c, 2.0 + (c % 3) };
      f.addAtom("X", x);
      f.atomRef(f.numAtoms() - 1)->bead(i == 0 || i == length - 1 ? te : ta);
      if (i > 0) f.addBond(f.numAtoms() - 2, f.numAtoms() - 1, 1.0);
    }
  f.lengthUnit(Fragment::REDUCED);
  f.setLattice(new LatticeDef(BOX, BOX, BOX, 90., 90., 90.));
}

typedef std::set<std::pair<int, int> > Pairs;
static Pairs pairs(const Fragment& f)
{
  Pairs p;
  std::vector<TBond*>* bonds = f.bonds();
  for (TBond* b : *bonds) {
    const int i = const_cast<Fragment&>(f).atomIndex(*b->atom1());
    const int j = const_cast<Fragment&>(f).atomIndex(*b->atom2());
    p.insert(std::make_pair(std::min(i, j), std::max(i, j)));
  }
  delete bonds;
  return p;
}

static double longest(const Fragment& f)
{
  double most = 0;
  std::vector<TBond*>* bonds = f.bonds();
  for (TBond* b : *bonds) most = std::max(most, b->length());
  delete bonds;
  return most;
}

//  Every bond of `copies` melts is there, none is stretched, all are beads.
static bool intact(const Fragment& f, int chains, int length, int copies = 1)
{
  const int n = chains * length;
  Pairs want;
  for (int k = 0; k < copies; k++)
    for (int c = 0; c < chains; c++)
      for (int i = 1; i < length; i++)
        want.insert(std::make_pair(k*n + c*length + i - 1, k*n + c*length + i));
  return f.numAtoms() == (size_t)(n * copies) && f.numBeads() == n * copies &&
         pairs(f) == want && longest(f) < BOND + 1e-6;
}

#endif
