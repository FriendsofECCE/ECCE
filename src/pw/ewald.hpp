// Electrostatic energy of point charges in a uniform neutralising background.
#pragma once
#include "cell.hpp"

namespace pw {

struct EwaldDerivatives {
  std::vector<Vector3d> forces;    // Hartree/bohr
  Eigen::Matrix3d strain;          // dE/d(strain), Hartree
};
// Per cell, in Hartree.  splitting is the exponent of the Gaussian charges, 0 =
// chosen from the volume; the energy does not depend on it.
double ewaldEnergy(const Cell& cell, const std::vector<Vector3d>& cartesian, const std::vector<double>& charge,
                   double splitting = 0, EwaldDerivatives* derivatives = nullptr);

}  // namespace pw
