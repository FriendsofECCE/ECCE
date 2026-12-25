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

void addHueckel(const Model& m, const MatrixXd& p, MatrixXd& ps, VectorXd& dEdCn, Matrix3Xd& g) {
  const auto& sh = m.shells;
  ps = MatrixXd::Zero(p.rows(), p.cols());
  for (int s = 0; s < int(sh.size()); ++s) {
    const Shell& a = sh[s];
    const double dLevel = -0.1 * m.el[a.atom]->kcn[a.index] / kHartreeInEV;
    dEdCn[a.atom] += dLevel * p.block(a.first, a.first, a.size(), a.size()).trace();
    for (int t = 0; t < int(sh.size()); ++t) {
      const Shell& b = sh[t];
      if (a.atom == b.atom) continue;
      const double r = (m.mol.xyz.col(a.atom) - m.mol.xyz.col(b.atom)).norm();
      const auto [k, dk] = m.pairScale(a, b, r);
      const double levels = m.level[s] + m.level[t];
      const auto pab = p.block(a.first, b.first, a.size(), b.size());
      const double overlap = pab.cwiseProduct(m.ints.s.block(a.first, b.first, a.size(), b.size())).sum();
      ps.block(a.first, b.first, a.size(), b.size()) = k * levels * pab;
      dEdCn[a.atom] += 2 * k * dLevel * overlap;  // once more as the column, t = s
      if (t < s) addPair(m, a.atom, b.atom, r, 2 * dk * levels * overlap, g);
    }
  }
}

MatrixXd addPotential(const Model& m, const MatrixXd& p, const VectorXd& v, MatrixXd& ps) {
  const int ns = int(m.shells.size()), n = m.mol.size();
  VectorXd w(p.rows());
  for (int i = 0; i < w.size(); ++i) w[i] = v[m.shellOf[i]];
  ps -= w.asDiagonal() * p;
  return -Eigen::Map<const MatrixXd>(v.data() + ns, 9, n);
}

void addIsotropic(const Model& m, const VectorXd& x, Matrix3Xd& g) {
  for (int s = 0; s < int(m.shells.size()); ++s)
    for (int t = 0; t < s; ++t) {
      const int a = m.shells[s].atom, b = m.shells[t].atom;
      if (a == b) continue;
      const double r = (m.mol.xyz.col(a) - m.mol.xyz.col(b)).norm();
      addPair(m, a, b, r, -x[s] * x[t] * r * std::pow(m.gamma(s, t), 3), g);
    }
}
}  // namespace eccextb
