#include "util/EnergyUnitChoice.H"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace EnergyUnitChoice;
int main()
{
  // Factors from the SI values, not from the header: E_h in J, N_A, and the
  // thermochemical calorie.
  const double kj = 4.3597447222071e-18 * 6.02214076e23 / 1000.0;
  assert(std::fabs(fromHartree(1.0, KJ) / kj - 1) < 1e-10);
  assert(std::fabs(fromHartree(1.0, KCAL) / (kj / 4.184) - 1) < 1e-10);
  assert(fromHartree(2.0, HARTREE) == 2.0);
  assert(std::fabs(convert(10.0, KCAL, KJ) - 41.84) < 1e-9);
  assert(std::fabs(convert(convert(7.0, KJ, HARTREE), HARTREE, KJ) - 7.0) < 1e-12);

  // A new user, then stored names; an unknown name changes nothing.
  Unit u = DEFAULT_UNIT;
  assert(u == KJ && !parse("", u) && u == KJ);
  assert(parse("kcal/mol", u) && u == KCAL);
  assert(!parse("furlong", u) && u == KCAL);
  assert(parse("Hartree", u) && u == HARTREE);

  // A script that names no unit gets kJ/mol, whatever the setting.
  assert(fromWord("") == KJ && fromWord("kcal") == KCAL && fromWord("hartree") == HARTREE);
  assert(choices().size() == 3 && choices()[0] == KJ);
  puts("ok");
}
