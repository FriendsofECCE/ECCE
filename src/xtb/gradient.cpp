// SPDX-License-Identifier: ECL-2.0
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
    const double dLevel = -m.el[a.atom]->kcn[a.index] / kHartreeInEV;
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

// The XC term, Eq. 31, has no distances: it acts through the moments only.
void addAnisotropic(const Model& m, const VectorXd& x, VectorXd& dEdCn, Matrix3Xd& g) {
  const auto mo = m.moments(x);
  const VectorXd q = m.atomCharges(x);
  for (int a = 0; a < m.mol.size(); ++a)
    for (int b = 0; b < m.mol.size(); ++b) {
      if (a == b) continue;
      const Vector3d d = m.mol.xyz.col(a) - m.mol.xyz.col(b), &ma = mo.mu[a], &mb = mo.mu[b];
      const Vector3d td = mo.th[b] * d;
      const double r = d.norm(), r0 = 0.5 * (m.r0[a] + m.r0[b]), r04 = std::pow(r0, 4);
      const double g3 = m.f3(a, b), g5 = m.f5(a, b), ad = ma.dot(d), bd = mb.dot(d);
      const double e3 = q[a] * bd;  // factors of the two damped distances
      const double e5 = q[a] * d.dot(td) + 0.5 * (ma.dot(mb) * r * r - 3 * ad * bd);
      const double dr = -3 * r * r * g3 * g3 * e3 - (5 * std::pow(r, 4) + 6 * r04) * g5 * g5 * e5;
      const double dr0 = -18 * r0 * r0 * g3 * g3 * e3 - 24 * r0 * r0 * r0 * r * g5 * g5 * e5;
      const Vector3d f = q[a] * (g3 * mb + 2 * g5 * td) +
                         g5 * (ma.dot(mb) * d - 1.5 * (bd * ma + ad * mb)) + dr / r * d;
      g.col(a) += f;
      g.col(b) -= f;
      dEdCn[a] += 0.5 * dr0 * m.dr0[a];
      dEdCn[b] += 0.5 * dr0 * m.dr0[b];
    }
}

Matrix3Xd totalGradient(const Model& m, const Density& d) {
  const int n = m.mol.size();
  Matrix3Xd g = Matrix3Xd::Zero(3, n);
  VectorXd dEdCn = VectorXd::Zero(n), v;
  MatrixXd ps;
  Energies e;
  m.evaluate(d.x, e, v);
  addRepulsion(m, g);
  addHueckel(m, d.p, ps, dEdCn, g);
  addIsotropic(m, d.x, g);
  if (m.opt.multipoles) addAnisotropic(m, d.x, dEdCn, g);
  if (m.opt.dispersion) m.disp.addGradient(m.atomCharges(d.x), g);
  if (m.field) m.field->addGradient(m.multipoleVector(d.x, m.atomCharges(d.x)), g);
  addCoordination(m, dEdCn, g);
  // The orbitals stay orthonormal: the energy-weighted density.
  const MatrixXd moment = addPotential(m, d.p, v, ps);
  ps -= d.w;
  addIntegralGradient(m.mol, m.shells, ps, d.p, m.opt.multipoles ? &moment : nullptr, g);
  return g;
}
}  // namespace eccextb
