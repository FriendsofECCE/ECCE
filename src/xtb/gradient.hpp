// The derivative of each energy term by the atoms' positions (hartree/bohr), all
// added to g. Separate functions, so that the test can compare each of them with
// differences of its own energy.
#pragma once
#include "model.hpp"

namespace eccextb {
using Eigen::Matrix3Xd;

struct Density {  // what the last iteration leaves
  MatrixXd p;     // density matrix
  MatrixXd w;     // the same weighted with the orbital energies
  VectorXd x;     // shell charges and moments of p
};

void addRepulsion(const Model& m, Matrix3Xd& g);
// Through the coordination numbers, for a given dE/dCN.
void addCoordination(const Model& m, const VectorXd& dEdCn, Matrix3Xd& g);
}  // namespace eccextb
