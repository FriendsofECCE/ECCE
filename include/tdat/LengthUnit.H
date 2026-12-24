#ifndef LENGTHUNIT_H
#define LENGTHUNIT_H

#include <string>

/** Angstrom per unit of a stored structure table; 0 for a unit not known. */
inline double angstromPer(const std::string& u)
{
  //  No unit: some parsers write none, and ECCE's coordinates are Angstrom.
  //  "Hartree": the Gaussian 98 to 09 parsers put it on Angstrom coordinates.
  if (u.empty() || u == "NA" || u == "Angstrom" || u == "angstrom" || u == "Hartree") return 1.0;
  if (u == "Bohr" || u == "bohr") return 0.52917724924;
  if (u == "nm") return 10.0;
  return 0.0;
}

#endif // LENGTHUNIT_H
