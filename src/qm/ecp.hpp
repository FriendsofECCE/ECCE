// Semilocal effective core potentials
//   V = sum_C [ U_L(r_C) + sum_{l<L} sum_m |lm> (U_l - U_L)(r_C) <lm| ],
//   U(r) = sum_k c_k r^(n_k-2) exp(-a_k r^2),  n = 0, 1, 2.
// U_L is analytic (libcint's three-centre overlaps), the projected part is
// integrated on spheres about each centre C.
#pragma once
#include <vector>
#include "basis.hpp"
#include "common.hpp"

namespace qm {

// Quadrature of the projected part.
struct EcpQuadrature {
  double step = 0.025;  // spacing of the radial points in the exponential map
  int polar = 16;      // points per panel of the angle from the axis to a function's atom
};

// Matrix of all core potentials of the basis; zero when it has none.
Mat ecp_matrix(const Basis& b, const EcpQuadrature& q = {});

// Adds dE/dR = tr(D dV/dR) to g (3 per atom); D is the total density.
void ecp_gradient(const Basis& b, const Mat& D, std::vector<double>& g, const EcpQuadrature& q = {});

// Integrals of the potential on atom C with differentiated functions, over all
// pairs of AOs: d1[a](i, j) = (grad_a i|V_C|j), ii[3a+b] = (grad_a grad_b i|V_C|j)
// and ij[3a+b] = (grad_a i|V_C|grad_b j).
struct EcpDerivatives {
  std::vector<Mat> d1, ii, ij;
};
EcpDerivatives ecp_derivatives(const Basis& b, int C, const EcpQuadrature& q = {});

}  // namespace qm
