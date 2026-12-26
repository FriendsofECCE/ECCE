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

  // Text keeps the resolution of the kJ/mol number it comes from.
  assert(textFromKJ(41.84, KJ, 2) == "41.84" && textFromKJ(41.84, KCAL, 2) == "10.00");
  assert(textFromKJ(2625.4996394799, HARTREE, 2) == "1.00000");

  // An exported table: only the energy columns change, and their names say so.
  const std::string csv = "# note, 1\nr,dG_kJ_mol,dS_J_mol_K,F_kJ/mol/nm\n\"a, b\",41.840,41.840,41.840\nc,,1,2\n\nr,Gcorr_kJ_mol\na,41.84\n";
  assert(csvFromKJ(csv, KJ) == csv);
  assert(csvFromKJ(csv, KCAL) == "# note, 1\nr,dG_kcal_mol,dS_J_mol_K,F_kJ/mol/nm\n\"a, b\",10.000,41.840,41.840\nc,,1,2\n\nr,Gcorr_kJ_mol\na,41.84\n");
  assert(csvFromKJ("x,pmf_kJ_per_mol\n1,2625.500", HARTREE) == "x,pmf_hartree\n1,1.000000");
  assert(noteFromKJ("up to 4.18 kJ/mol (8.37 kJ/mol), k = 1000 kJ/mol/nm", KCAL) ==
         "up to 1.00 kcal/mol (2.00 kcal/mol), k = 1000 kJ/mol/nm");
  assert(noteFromKJ("in kJ/mol", HARTREE) == "in kJ/mol");

  // What an MD program wrote: energies change, everything else stays.
  assert(std::fabs(shownAs("kJ/mol", KCAL).factor * 4.184 - 1) < 1e-12 && shownAs("kJ/mol", KCAL).unit == "kcal/mol");
  assert(shownAs("kJ/mol", KJ).factor == 1.0 && shownAs("kcal/mol", KCAL).factor == 1.0);
  for (const char *other : {"K", "", "kJ/mol/nm", "bar"})
    assert(!shownAs(other, KCAL).energy && shownAs(other, KCAL).unit == other && shownAs(other, KCAL).factor == 1.0);
  assert(shownLabel("Potential (kJ/mol)", HARTREE).unit == "Potential (Hartree)");
  assert(shownLabel("Time (ps)", KCAL).unit == "Time (ps)" && shownLabel("", KCAL).unit.empty());
  puts("ok");
}
