// Semilocal effective core potentials
//   V = sum_C [ U_L(r_C) + sum_{l<L} sum_m |lm> (U_l - U_L)(r_C) <lm| ],
//   U(r) = sum_k c_k r^(n_k-2) exp(-a_k r^2),
// integrated numerically on spheres about each centre C (libcint has no ECP
// integrals).  The points move with their centre, so the gradient below is the
// exact derivative of the quadrature.
#pragma once
#include <vector>
#include "basis.hpp"
#include "common.hpp"

namespace qm {

struct EcpQuadrature {
  double step = 0.05;  // spacing of the radial points in the exponential map
  int angular = 590;   // Lebedev points on each sphere
};

// Matrix of all core potentials of the basis; zero when it has none.
Mat ecp_matrix(const Basis& b, const EcpQuadrature& q = {});

// Adds dE/dR = tr(D dV/dR) to g (3 per atom); D is the total density.
void ecp_gradient(const Basis& b, const Mat& D, std::vector<double>& g, const EcpQuadrature& q = {});

}  // namespace qm
