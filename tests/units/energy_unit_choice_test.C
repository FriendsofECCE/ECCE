#include "util/EnergyUnitChoice.H"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace EnergyUnitChoice;
int main()
{
  Unit u = KJ;
  assert(!parse("", u) && u == KJ);
  assert(parse("kcal/mol", u) && u == KCAL);
  assert(parse("Hartree", u) && u == HARTREE);
  assert(std::fabs(fromHartree(1.0, KJ) - 2625.4996) < 1e-9);
  assert(std::fabs(fromHartree(2.0, HARTREE) - 2.0) < 1e-12);
  assert(forRelative(HARTREE, KJ) == KJ && forRelative(KCAL, KJ) == KCAL);
  assert(relativeChoices().size() == 2 && absoluteChoices().size() == 3);
  puts("ok");
}
