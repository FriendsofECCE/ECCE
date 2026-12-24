// The energy units every energy plot and table offers, and the conversion
// from Hartree.  Header-only and free of wx, so a test can compile it alone.
#ifndef ENERGYUNITCHOICE_HH
#define ENERGYUNITCHOICE_HH

#include <string>
#include <vector>

namespace EnergyUnitChoice {

enum Unit { HARTREE = 0, KCAL = 1, KJ = 2 };

// CODATA 2018; the only place these factors are written for the windows.
const double KJ_PER_HARTREE = 2625.4996394799;
const double KCAL_PER_HARTREE = KJ_PER_HARTREE / 4.184;

// What a user who never chose a unit sees.
const Unit DEFAULT_UNIT = KJ;

inline const char *name(Unit u)
{
  return u == HARTREE ? "Hartree" : u == KCAL ? "kcal/mol" : "kJ/mol";
}

inline double perHartree(Unit u)
{
  return u == HARTREE ? 1.0 : u == KCAL ? KCAL_PER_HARTREE : KJ_PER_HARTREE;
}

// Parses a stored name; false leaves u alone (empty: no choice ever made).
inline bool parse(const std::string& s, Unit& u)
{
  for (int i = 0; i < 3; i++)
    if (s == name((Unit)i)) { u = (Unit)i; return true; }
  return false;
}

// Every panel offers the same units in the same order, so one choice fits all.
inline std::vector<Unit> choices() { return {KJ, KCAL, HARTREE}; }

// Decimals for a difference in a table or a readout: 0.001 kJ/mol is about
// the sixth decimal in Hartree.
inline int decimals(Unit u) { return u == HARTREE ? 6 : 3; }

// The value of a script command's unit word: absent or unknown is kJ/mol,
// whatever the user's setting, so a script always gets the same numbers.
inline Unit fromWord(const std::string& w)
{
  return w == "kcal" ? KCAL : w == "hartree" ? HARTREE : KJ;
}

inline double fromHartree(double e, Unit u) { return e * perHartree(u); }

inline double convert(double e, Unit from, Unit to)
{
  return e / perHartree(from) * perHartree(to);
}

}

#endif
