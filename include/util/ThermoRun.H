#ifndef THERMORUN_HH
#define THERMORUN_HH

#include <string>
#include <vector>

/**
 * The thermochemistry panel and Compare Energies show numbers only from
 * ecce-thermo (#692), so the treatments are defined in one place and this
 * runs the program (--json, all treatments) and reads the answer back.
 */
struct ThermoTreatmentInfo
{
   const char *cli;       ///< as ecce-thermo names it ("qrrho-grimme:100")
   const char *label;     ///< as the GUI shows it (UTF-8)
};

// What every window and tool uses until the user chooses another: ORCA's own
// default, so an ORCA calculation shows the numbers its output has.
const char *const THERMO_DEFAULT_TREATMENT = "qrrho-grimme:100";

struct ThermoValue
{
   double H = 0, S = 0, G = 0;   ///< Hartree, J/mol/K, Hartree
   // Contributions (#1044), index 0 translational, 1 rotational,
   // 2 vibrational, 3 electronic.  U without ZPE in kJ/mol, S and Cv in J/mol/K.
   bool haveContrib = false;
   double U[4] = {0, 0, 0, 0}, Sc[4] = {0, 0, 0, 0}, Cv[4] = {0, 0, 0, 0};
   double zpe = 0;               ///< kJ/mol
   double cv = 0, cp = 0;        ///< J/mol/K
};

struct ThermoRunResult
{
   bool ok = false;
   std::string error;            ///< why not, when !ok
   std::string name;
   std::string symmetry;         ///< point group, sigma, rotor type, as one line
   double T = 0;
   std::vector<std::string> notes;
   std::vector<std::string> treatments;   ///< cli names, in order
   std::vector<ThermoValue> values;       ///< parallel to treatments
   const ThermoValue *find(const std::string& cli) const;
};

const std::vector<ThermoTreatmentInfo>& thermoTreatments();
/** Position in thermoTreatments(), -1 when there is no such treatment. */
int thermoTreatmentIndex(const std::string& cli);
/** The treatment as the GUI names it; cli itself when unknown. */
std::string thermoTreatmentLabel(const std::string& cli);

/** Runs ecce-thermo on one calculation; oneMolar selects the 1 M standard state. */
ThermoRunResult runThermo(const std::string& url, double kelvin, bool oneMolar,
                          int sigma = 0, int rotor = 0);
// sigma > 0 overrides the symmetry number; rotor 1 = linear, 2 = non-linear.

/**
 * Runs `ecce-thermo --reactions file --chosen treatment --format csv` (#709)
 * and returns its CSV; false with `error` when it could not be run.
 */
bool runThermoReactions(const std::string& file, const std::string& treatment,
                        std::string& csv, std::string& error, double kelvin = 298.15);

/**
 * G (hartree, 1 atm) of each calculation at its own temperature with the
 * treatment.  All or none: false when one has no stored frequencies, so that
 * two treatments are never mixed in a difference.
 */
bool thermoGibbs(const std::vector<std::string>& urls, const std::vector<double>& kelvin,
                 const std::string& treatment, std::vector<double>& G);

/** Hartree -> kJ/mol, the constant ecce-thermo uses. */
double thermoHartreeToKJ(double hartree);

#endif
