#include "gradient.hpp"

namespace eccextb {
namespace {
// Adds a force along the line between two atoms, from dE/dr.
void addPair(const Model& m, int a, int b, double r, double dEdr, Matrix3Xd& g) {
  const Vector3d d = (m.mol.xyz.col(a) - m.mol.xyz.col(b)) * (dEdr / r);
  g.col(a) += d;
  g.col(b) -= d;
}
}  // namespace

void addRepulsion(const Model& m, Matrix3Xd& g) {
  for (int a = 0; a < m.mol.size(); ++a)
    for (int b = 0; b < a; ++b) {
      const double r = (m.mol.xyz.col(a) - m.mol.xyz.col(b)).norm();
      const double k = m.mol.z[a] <= 2 && m.mol.z[b] <= 2 ? 1.0 : 1.5;
      const double c = std::sqrt(m.el[a]->repa * m.el[b]->repa) * std::pow(r, k);
      const double e = m.el[a]->repb * m.el[b]->repb / r * std::exp(-c);
      addPair(m, a, b, r, -e * (1 + k * c) / r, g);
    }
}

void addCoordination(const Model& m, const VectorXd& dEdCn, Matrix3Xd& g) {
  for (int a = 0; a < m.mol.size(); ++a)
    for (int b = 0; b < a; ++b) {
      const double r = (m.mol.xyz.col(a) - m.mol.xyz.col(b)).norm();
      const double rc = m.el[a]->rCov + m.el[b]->rCov;
      const double e1 = std::exp(-10 * (rc / r - 1)), e2 = std::exp(-20 * ((rc + 2) / r - 1));
      const double c = 1 / ((1 + e1) * (1 + e2));
      const double dc = -c * (10 * rc * e1 / (1 + e1) + 20 * (rc + 2) * e2 / (1 + e2)) / (r * r);
      addPair(m, a, b, r, dc * (dEdCn[a] + dEdCn[b]), g);
    }
}
}  // namespace eccextb
