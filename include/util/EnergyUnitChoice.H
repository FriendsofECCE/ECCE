// The energy units every energy plot and table offers, and the conversion
// from Hartree.  Header-only and free of wx, so a test can compile it alone.
#ifndef ENERGYUNITCHOICE_HH
#define ENERGYUNITCHOICE_HH

#include <string>
#include <vector>

namespace EnergyUnitChoice {

enum Unit { HARTREE = 0, KCAL = 1, KJ = 2 };

// Same constants the Scan and IRC panels used.
const double KJ_PER_HARTREE = 2625.4996;
const double KCAL_PER_HARTREE = 627.5095;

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

// Absolute energies may be shown in all three; a relative one is a
// difference and has only the two per-mole units.
inline std::vector<Unit> absoluteChoices() { return {HARTREE, KCAL, KJ}; }
inline std::vector<Unit> relativeChoices() { return {KJ, KCAL}; }

// The unit a relative panel draws for the shared choice: Hartree means the
// absolute values elsewhere, so a relative panel keeps its own default.
inline Unit forRelative(Unit shared, Unit panelDefault)
{
  return shared == HARTREE ? panelDefault : shared;
}

inline double fromHartree(double e, Unit u) { return e * perHartree(u); }

}

#endif
