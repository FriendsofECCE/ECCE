// SPDX-License-Identifier: ECL-2.0
#include "solvent.hpp"

#include <cmath>
#include <vector>

namespace eccextb {
namespace {
using Eigen::Matrix3d;
using Eigen::Vector3d;
using Eigen::VectorXd;

Vector3d from(const qm::Molecule& mol, int atom, const std::array<double, 3>& p) {
  const double* x = mol.atoms[atom].x;
  return {p[0] - x[0], p[1] - x[1], p[2] - x[2]};
}
}  // namespace

ReactionField::ReactionField(const Molecule& mol, double eps, double scale, int points, bool multipoles)
    : mol_(toQm(mol)), cavity_(mol_, eps, scale, qm::even_points(mol_, points)), multipoles_(multipoles) {
  const int n = cavity_.size(), na = mol.size();
  t_ = Eigen::MatrixXd::Zero(n, 10 * na);
#pragma omp parallel for schedule(static)
  for (int a = 0; a < na; ++a)
    for (int k = 0; k < n; ++k) {
      const Vector3d r = from(mol_, a, cavity_.points()[k]);
      const double r2 = r.squaredNorm(), r1 = std::sqrt(r2), r3 = r1 * r2, r5 = r3 * r2;
      t_(k, 10 * a) = 1 / r1;
      if (!multipoles) continue;
      for (int c = 0; c < 3; ++c) {
        t_(k, 10 * a + 1 + c) = r[c] / r3;
        t_(k, 10 * a + 4 + c) = (1.5 * r[c] * r[c] - 0.5 * r2) / r5;
      }
      t_(k, 10 * a + 7) = 3 * r[0] * r[1] / r5;
      t_(k, 10 * a + 8) = 3 * r[0] * r[2] / r5;
      t_(k, 10 * a + 9) = 3 * r[1] * r[2] / r5;
    }
}

VectorXd ReactionField::potential(const VectorXd& m) const {
  return t_.transpose() * cavity_.charges(t_ * m);
}

// The energy is stationary in the surface charges q, so with A q = -f V only
// q.dV/dx and q.(dA/dx).q/(2f) are left. A point moves with its atom.
void ReactionField::addGradient(const VectorXd& m, Eigen::Matrix3Xd& g) const {
  const VectorXd q = cavity_.charges(t_ * m);
  std::vector<double> surface(g.size(), 0.0);
  cavity_.add_surface_gradient(mol_, q, surface);
  g += Eigen::Map<const Eigen::Matrix3Xd>(surface.data(), 3, g.cols());
  for (int a = 0; a < int(g.cols()); ++a) {
    const auto x = m.segment<10>(10 * a);
    const Vector3d mu = x.segment<3>(1);
    Matrix3d th;
    th << x[4], x[7], x[8], x[7], x[5], x[9], x[8], x[9], x[6];
    th = (1.5 * th - 0.5 * th.trace() * Matrix3d::Identity()).eval();
    for (int k = 0; k < cavity_.size(); ++k) {
      if (cavity_.atom_of(k) == a) continue;
      const Vector3d r = from(mol_, a, cavity_.points()[k]);
      const double r2 = r.squaredNorm(), r3 = r2 * std::sqrt(r2), r5 = r3 * r2;
      Vector3d d = -x[0] / r3 * r;
      if (multipoles_) {
        const Vector3d tr = th * r;
        d += mu / r3 - 3 * mu.dot(r) / r5 * r + 2 * tr / r5 - 5 * r.dot(tr) / (r5 * r2) * r;
      }
      g.col(cavity_.atom_of(k)) += q[k] * d;
      g.col(a) -= q[k] * d;
    }
  }
}
}  // namespace eccextb
