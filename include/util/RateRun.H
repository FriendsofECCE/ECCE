#ifndef RATERUN_HH
#define RATERUN_HH

#include <string>
#include <vector>
#include "util/ThermoRun.H"

/**
 * Runs `ecce-rate ... --json` (#872) and reads its answer.  The GUI draws
 * what the CLI computed; no formula is repeated here.  Absent values
 * (no Eckart, no product) are NaN.
 */
struct RateRequest
{
   std::vector<std::string> reactants;   ///< calculation folders
   std::string ts;
   std::vector<std::string> products;    ///< may be empty
   std::string temperatures = "298.15";  ///< --T: 298.15, or LOW:HIGH:STEP
   std::string treatment = THERMO_DEFAULT_TREATMENT;
   std::string standardState = "1M";
   std::string csvFile;                  ///< --csv: also write the table there
};

struct RateRow
{
   double T = 0, dG = 0, dH = 0, dS = 0;            ///< activation, kJ/mol, J/mol/K
   double kappaWigner = 0, kappaEckart = 0;
   double k = 0, kWigner = 0, kEckart = 0;          ///< no tunnelling, Wigner, Eckart
   double dGrxn = 0, dGreverse = 0, Keq = 0;        ///< with a product
   double kRev = 0, kRevWigner = 0, kRevEckart = 0;
};

struct RateFit
{
   std::string method;                              ///< TST, Wigner, Eckart
   double A = 0, Ea = 0, dH = 0, dS = 0;
};

/** One method in the Arrhenius plot: 1000 K / T against ln k. */
struct RateCurve
{
   std::string method;                              ///< TST, Wigner, Eckart
   std::vector<double> x, y;
   std::vector<double> fitX, fitY;                  ///< the fitted line's ends, or empty
};

struct RateResult
{
   bool ok = false;
   std::string error;                               ///< ecce-rate's own message when !ok
   std::vector<std::string> notes;
   std::string unit, unitReverse, treatment, standardState;
   bool hasProduct = false;
   double nu = 0;                                   ///< imaginary frequency, cm-1
   double barrier = 0;                              ///< ZPE-corrected, kJ/mol
   std::vector<RateRow> rows;
   std::vector<RateFit> fits;
   std::vector<RateCurve> curves;
};

RateResult runRate(const RateRequest& req);

/**
 * Runs `ecce-morse <calc> --json` (#858), the Morse fit of a bond scan; it
 * shares ecce-rate's JSON reader.  `report` is the CLI's own text.
 */
struct MorseResult
{
   bool ok = false;
   std::string error;
   std::string report, bond, windowMode;
   double De_eV = 0, De_kJ = 0, a = 0, re = 0;      ///< eV, kJ/mol, 1/A, A
   double omega = 0, omegaX = 0;                    ///< cm-1
   double D0_eV = 0, D0_kJ = 0, rms = 0, window = 0; ///< rms, window: kJ/mol
   int used = 0, total = 0;
   std::vector<double> curveR, curveE;              ///< A, Hartree
};

/** windowKj <= 0: every bound point. */
MorseResult runMorse(const std::string& calcFolder, double windowKj);

/**
 * Runs `ecce-isotopes FORMULA --json` (#1225): the isotope pattern of a
 * formula.  `error` is the command's own sentence when the formula cannot be read.
 */
struct IsotopeResult
{
   bool ok = false;
   std::string error;
   std::string formula;                    ///< Hill order, isotopes in brackets
   int charge = 0;
   double monoMz = 0, mostAbundantMz = 0, averageMass = 0;
   std::vector<double> mz, intensity;      ///< sticks, intensity in % of the highest
   std::vector<double> envX, envY;         ///< Gaussian envelope, empty without a width
};

/** charge is added to one in the formula; resolution 0: exact masses; fwhm in Da (0: none). */
IsotopeResult runIsotopes(const std::string& formula, int charge, const std::string& adduct,
                          double resolution, double fwhm);

/** The folder of a stored calculation URL; empty for a remote (server) one. */
std::string rateLocalPath(const std::string& url);

#endif
