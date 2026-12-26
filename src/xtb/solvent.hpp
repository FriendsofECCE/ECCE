// SPDX-License-Identifier: ECL-2.0
// The conductor-like continuum of ecce-qm (src/qm/cavity.hpp) around the charge
// distribution of GFN2-xTB: atomic charges, dipoles and quadrupoles, the same
// moments that interact in Eqs. 20 and 25. Outside the cavity they are not
// damped, as every surface point lies beyond the van der Waals radius.
#pragma once
#include "../qm/cavity.hpp"
#include "molecule.hpp"

namespace eccextb {

class ReactionField {
 public:
  // points: of the surface on carbon, others in proportion. Without multipoles only the
  // atomic charges act on the medium.
  ReactionField(const Molecule& mol, double eps, double scale, int points, bool multipoles);
  // m: charge, dipole (3) and raw quadrupole (xx yy zz xy xz yz) of every atom.
  // The energy is m.v/2, and its derivative by m is v.
  Eigen::VectorXd potential(const Eigen::VectorXd& m) const;
  // Adds dE/dx at fixed moments.
  void addGradient(const Eigen::VectorXd& m, Eigen::Matrix3Xd& g) const;
  int points() const { return cavity_.size(); }

 private:
  qm::Molecule mol_;
  qm::Cpcm cavity_;
  bool multipoles_;
  Eigen::MatrixXd t_;  // points x 10 atoms: the potential of unit moments
};
}  // namespace eccextb
