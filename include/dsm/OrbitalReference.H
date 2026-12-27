#ifndef ORBITALREFERENCE_HH
#define ORBITALREFERENCE_HH

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "dsm/ICalculation.H"
#include "tdat/PropVector.H"
#include "tdat/SpinMult.H"

//  Restricted (R), restricted open-shell (RO) or unrestricted (U) orbitals,
//  read from the stored results so that every code is read alike: a beta
//  orbital list means U; one list with singly occupied orbitals means RO; one
//  list for a singlet means R.  Whether the orbitals are one list or two
//  decides how the MOs table and the MO diagram are read.
namespace OrbitalReference {

//  "R", "RO", "U", or "" when the stored results do not say.
inline std::string fromResults(ICalculation *calc)
{
  if (calc == 0) return std::string();
  const std::vector<std::string> names = calc->propertyNames();
  auto has = [&names](const char *name) {
    return std::find(names.begin(), names.end(), name) != names.end();
  };
  if (has("ORBENGBETA") || has("MOBETA")) return "U";
  if (!has("ORBENG")) return std::string();
  const SpinMult::SpinMultEnum mult = calc->spinMultiplicity();
  if (mult == SpinMult::singlet) return "R";
  if (mult == SpinMult::unknown || !has("ORBOCC")) return std::string();
  // An open shell with one list is RO only when that list says so: a code
  // that stored the alpha orbitals alone would otherwise read as RO.
  PropVector *occ = dynamic_cast<PropVector*>(calc->getProperty("ORBOCC"));
  if (occ)
    for (int i = 0; i < occ->rows(); i++)
      if (std::fabs(occ->value(i) - 1.0) < 1e-3) return "RO";
  return std::string();
}

//  The stored "category/name" with the reference in front of a bare "DFT" or
//  "HF" ("DFT/DFT" -> "RODFT", "SCF/HF" -> "UHF"); a name that already
//  carries it ("DFT/RDFT") is the code's own and stays.  Unknown: "DFT/DFT"
//  reads "DFT", anything else is unchanged.
inline std::string theoryLabel(const std::string& theory, const std::string& ref)
{
  const size_t slash = theory.find('/');
  const std::string category = slash == std::string::npos ? theory : theory.substr(0, slash);
  const std::string name = slash == std::string::npos ? std::string() : theory.substr(slash + 1);
  if (name != "DFT" && name != "HF") return theory;
  if (!ref.empty()) return ref + name;
  return name == category ? name : theory;
}

//  The Kohn-Sham or Hartree-Fock name of the same choice, for a tooltip.
inline std::string conventionalName(const std::string& label)
{
  static const char *const pairs[][2] = {
    {"RDFT", "RKS"}, {"RODFT", "ROKS"}, {"UDFT", "UKS"},
    {"RHF", "RHF"}, {"ROHF", "ROHF"}, {"UHF", "UHF"}};
  const std::string head = label.substr(0, label.find(' '));
  for (auto& p : pairs)
    if (head == p[0]) {
      const std::string orbitals = head[0] == 'U' ? "one set of orbitals for each spin"
                                 : head[1] == 'O' ? "one set of orbitals for both spins, singly occupied ones for the unpaired electrons"
                                 : "one set of orbitals, each doubly occupied or empty";
      return std::string(p[1]) + ": " + orbitals + ".";
    }
  return std::string();
}

}

#endif
