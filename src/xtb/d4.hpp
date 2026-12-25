// Charge-dependent D4 dispersion as GFN2-xTB uses it (Eqs. 32-38 of
// doi 10.1021/acs.jctc.8b01176; model: doi 10.1063/1.5090222).
#pragma once
#include "molecule.hpp"

#include <utility>

namespace eccextb {

// The factor of Eq. 36 and its derivative with respect to the charge q.
std::pair<double, double> chargeScale(double hardness, double zeff, double qref, double q);

class Dispersion {
 public:
  explicit Dispersion(const Molecule& mol);
  // Two-body energy; adds its derivative with respect to the charges.
  double pairEnergy(const Eigen::VectorXd& q, Eigen::VectorXd* dEdq) const;
  double threeBodyEnergy() const { return e3_; }
  const Eigen::VectorXd& coordination() const { return cn_; }

 private:
  struct Reference {
    int atom;
    double weight, qref;
  };
  std::vector<Reference> refs_;
  std::vector<double> hardness_, zeff_;
  Eigen::MatrixXd m_;  // C6 of two references times the damped distances
  Eigen::VectorXd cn_;
  double e3_ = 0;
};
}  // namespace eccextb
