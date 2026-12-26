#ifndef COMPAREENERGIES_HH
#define COMPAREENERGIES_HH

#include <string>
#include <utility>
#include <vector>

#include "tdat/EnergySums.H"

class PropertyTask;

/**
 * The final energy of a calculation as the Organizer's summary shows it
 * (#352).  No wx: the dialog only gathers the terms of the two sides and
 * shows what sumEnergies() (tdat/EnergySums) makes of them (#573, #612).
 */
struct FinalEnergy
{
   bool found = false;
   double value = 0;
   std::string units;     ///< as stored ("Hartree", "kcal/Mole", "NA")
   bool scanned = false;  ///< last point of a relaxed scan
   bool heat = false;     ///< MOPAC heat of formation, not a total energy
   bool ts = false;       ///< IRC: the energy of the transition state
   std::string none;      ///< found=false: why, where more is known than "none"
};

/**
 * Calculation names in the order the dialog lists them: alphabetical, case
 * ignored, a run of digits compared as a number (C2 before C10).
 */
bool calcNameLess(const std::string& a, const std::string& b);

/**
 * The point of a stored path whose energy is the calculation's: an IRC's at
 * coordinate 0 (the TS), of an NEB's images the highest between the ends
 * (bandTopImage(); their coordinate is the image number, so 0 is the
 * reactant), PATH_NO_BARRIER when there is none.  -1 for NEB-TS, whose
 * optimised transition state is none of the images: its total energy counts.
 */
enum { PATH_NO_BARRIER = -2 };
int pathResultPoint(const std::string& runtype, const std::vector<double>& coord,
                    const std::vector<double>& energy);

/** The energy the summary names the final energy; found=false if none. */
FinalEnergy finalEnergyOf(PropertyTask *task);

/** Hartree for a stored energy; false if the unit is not one we know. */
bool finalEnergyHartree(const FinalEnergy& e, double *hartree);

/**
 * One calculation as a term of a side: energy, thermochemistry, settings and
 * atoms.  state.problem says why there is no energy (cannot be read, none).
 */
EnergyTerm gatherEnergyTerm(const std::string& url, int coeff);

/** The calculations (name, url) directly in a project. */
std::vector<std::pair<std::string, std::string> >
calculationsIn(const std::string& projectUrl);

/** A side as typed in the script hook: "[-][N*]url,[-][N*]url". */
std::vector<std::pair<std::string, int> > parseSide(const std::string& spec);
std::vector<EnergyTerm> gatherSide(const std::string& spec);

/**
 * G for the chosen low-frequency treatment (#692), from ecce-thermo, and the
 * spread of the delta G over all treatments, in the G row of r.  treatment
 * is an ecce-thermo name, or empty to keep the code's own G (the spread is
 * still added).  Returns "" or why nothing was changed.
 */
std::string applyThermoTreatments(SumResult& r,
                                  const std::vector<EnergyTerm>& a,
                                  const std::vector<EnergyTerm>& b,
                                  const std::string& treatment,
                                  double kelvin = 0);
// kelvin > 0 and other than the frequency calculations' temperature (#1044):
// the H and G rows are recomputed by ecce-thermo at kelvin, with the chosen
// treatment or, for "the code's own", Grimme qRRHO (100 cm-1).

/**
 * The programs' own delta G (kJ/mol, with its temperature) of a reaction with
 * sides "[N*]calc, [N*]calc", calc a URL or a path.  False when a calculation
 * has none.
 */
bool ownDeltaG(const std::string& a, const std::string& b, double& kJ, double& kelvin);

#endif
