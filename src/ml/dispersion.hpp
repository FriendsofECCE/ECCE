#pragma once
// D3(BJ) on top of a MACE potential.  The published models are trained on PBE
// or r2SCAN energies without a dispersion correction.  The formulas and
// reference data are those of ECCE-QM and ECCE-PW (src/qm/d3).
#include <string>
#include <vector>

#include "evaluator.hpp"

namespace eccml {

class Dispersion {
 public:
  // functional: "pbe" or "r2scan", that of the model's training data.  Throws
  // for another one and for an element without reference data.
  Dispersion(const std::string& functional, const std::vector<int>& elements);

  // Adds energy, forces and, for a crystal, the stress.  In a crystal atoms
  // count up to about kCutoff apart, fading out from 2 bohr before to 2 bohr after
  // it: no jump of the energy when a pair crosses it.  In a molecule there is no limit.
  void add(const Structure& s, Result& r) const;
  double energy(const Structure& s) const;   // eV

  std::string describe() const;   // "D3(BJ), parameters of PBE"

  // mace_mp's value for the energy and the coordination numbers, so that the
  // setting means the same with ECCE-ML and with the Python environment.
  static constexpr double kCutoff = 40.0;   // bohr

 private:
  std::string functional_;
};

}  // namespace eccml
