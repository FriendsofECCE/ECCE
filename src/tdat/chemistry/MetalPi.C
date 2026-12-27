#include "tdat/MetalPi.H"

#include <set>
#include <utility>
#include <vector>

#include "tdat/ElementData.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"

double metalPiLength(int z, int n)
{
  // Iron in crystal structures: ferrocene Fe-C 2.05 A (Fe to centre 1.65);
  // arene in [CpFe(arene)]+ 2.08-2.10 A (1.54-1.57; Acta Cryst. E 2008-2010);
  // a C=C 2.11 A. The covalent radius carries this to other metals:
  // Cr(C6H6)2 2.14 A (COD 1505734), Ru-Cp 2.18 (COD 7033936), Ru-arene 2.22
  // (COD 2210894), each within 0.02 A.
  double iron = n == 2 ? 2.11 : (n == 6 || n == 7) ? 2.08 : 2.05;
  // Not TPerTab's radii: those are for guessing bonds, and make the heavy
  // metals (uranium by 0.5 A) too small.
  static const ElementData elements;
  const ElementRecord *fe = elements.get(26), *own = elements.get(z);
  if (fe && own && fe->covalent > 0 && own->covalent > 0)
    iron += own->covalent - fe->covalent;
  return iron;
}

double metalPiLength(TAtm *a, TAtm *b)
{
  auto light = [](TAtm *t) { return t->atomicNumber() >= 5 && t->atomicNumber() <= 8; };
  auto other = [](TBond *bond, TAtm *t) {
    return bond->atom1() == t ? bond->atom2() : bond->atom1();
  };
  if (light(a)) std::swap(a, b);
  if (light(a) || !light(b) || a->atomicNumber() < 3) return 0;

  // The atoms of this ligand on this metal: two rings on one metal count apart.
  std::set<TAtm*> onMetal, seen;
  for (TBond *bond : a->bondList())
    if (bond->order() == TBond::Metal) onMetal.insert(other(bond, a));
  if (!onMetal.count(b)) return 0;
  std::vector<TAtm*> stack(1, b);
  seen.insert(b);
  int n = 0;
  while (!stack.empty()) {
    TAtm *t = stack.back();
    stack.pop_back();
    n += onMetal.count(t);
    for (TBond *bond : t->bondList()) {
      TAtm *next = other(bond, t);
      // A Metal bond leads to a metal, maybe the way into another ligand.
      if (next != a && bond->order() != TBond::Metal && seen.insert(next).second)
        stack.push_back(next);
    }
  }
  return metalPiLength(a->atomicNumber(), n);
}
