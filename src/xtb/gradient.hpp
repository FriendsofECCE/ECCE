// SPDX-License-Identifier: LGPL-3.0-or-later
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

Result iterate(const Model& m, Density& d);  // the self-consistent cycle, in gfn2.cpp

void addRepulsion(const Model& m, Matrix3Xd& g);
// Through the coordination numbers, for a given dE/dCN.
void addCoordination(const Model& m, const VectorXd& dEdCn, Matrix3Xd& g);
// Tr(P H0): writes P times the factor of each block of H0 into ps, for the
// integral part, and adds the rest: the distance factors to g, the levels to dEdCn.
void addHueckel(const Model& m, const MatrixXd& p, MatrixXd& ps, VectorXd& dEdCn, Matrix3Xd& g);
// The charges and moments follow the integrals at fixed P: adds this for the
// potential v = dE/dx to ps and returns the factors of the moment integrals.
MatrixXd addPotential(const Model& m, const MatrixXd& p, const VectorXd& v, MatrixXd& ps);
void addIsotropic(const Model& m, const VectorXd& x, Matrix3Xd& g);  // at fixed x
void addAnisotropic(const Model& m, const VectorXd& x, VectorXd& dEdCn, Matrix3Xd& g);

Matrix3Xd totalGradient(const Model& m, const Density& d);
}  // namespace eccextb
