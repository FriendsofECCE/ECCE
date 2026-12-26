// The lowest bands of one k-point by the block Davidson method.
#pragma once
#include "hamiltonian.hpp"

namespace pw {

struct DavidsonResult {
  int applications = 0;     // H on one band
  double worst = 0;         // largest |residual|^2 of the occupied bands
  bool converged = false;
};

// psi: starting vectors, at least bands columns, linearly independent; on
// return the bands, orthonormal.  An occupied band is done when |H psi - e psi|^2
// < tolerance, which bounds the error of its energy (Hartree) once the gap to
// the bands above is not small; empty bands stop at a looser value.
// single: in single precision, for tolerances of 1e-10 and more; what does not
// converge there goes on in double precision.
DavidsonResult davidson(const Hamiltonian& h, Eigen::Index bands, Eigen::Index occupied, double tolerance,
                        int maxIterations, Eigen::MatrixXcd& psi, Eigen::VectorXd& energies, bool single = false);

}  // namespace pw
