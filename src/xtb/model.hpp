// SPDX-License-Identifier: ECL-2.0
// One geometry's matrices and energy terms: shared by the energy and the
// gradient, not for other users of the library.
#pragma once
#include "d4.hpp"
#include "data.hpp"
#include "gfn2.hpp"
#include "integrals.hpp"
#include "solvent.hpp"

#include <cmath>
#include <optional>
#include <stdexcept>

namespace eccextb {
using Eigen::MatrixXd;
using Eigen::Vector3d;
using Eigen::VectorXd;

inline double kShell(int l1, int l2) {  // Table 2
  static const double k[3][3] = {{1.85, 2.04, 2.0}, {2.04, 2.23, 2.0}, {2.0, 2.0, 2.23}};
  return k[l1][l2];
}

// What the density decides, and what the iterations mix: shell charges, then
// three dipole and six raw quadrupole components of every atom.
struct Model {
  const Molecule& mol;
  const Options& opt;
  std::vector<const Element*> el;
  std::vector<Shell> shells;
  std::vector<int> shellOf, atomOf;  // by orbital
  Integrals ints;
  MatrixXd h0, gamma, f3, f5;
  VectorXd third, n0, cn, level;
  VectorXd r0, dr0;  // radii of Eq. 29 and their derivative by the coordination number
  Dispersion disp;
  std::optional<ReactionField> field;  // of the solvent

  Model(const Molecule& m, const Options& o)
      : mol(m), opt(o), shells(makeShells(m)), ints(computeIntegrals(m, shells)), disp(m) {
    const int n = mol.size(), ns = int(shells.size());
    for (int z : mol.z) el.push_back(findElement(z));
    for (int s = 0; s < ns; ++s)
      for (int i = 0; i < shells[s].size(); ++i) {
        shellOf.push_back(s);
        atomOf.push_back(shells[s].atom);
      }
    if (opt.epsilon > 1) field.emplace(mol, opt.epsilon, opt.cavityScale, opt.cavityPoints, opt.multipoles);
    coordination();
    hamiltonian();
    gamma.resize(ns, ns);
    third.resize(ns);
    n0.resize(ns);
    const double gammaShell[3] = {1, 0.5, 0.25};
    const auto eta = [&](int s) {
      const Element& e = *el[shells[s].atom];
      return e.gam * e.hard[shells[s].index];
    };
    for (int s = 0; s < ns; ++s) {
      const Element& e = *el[shells[s].atom];
      third[s] = e.gam3 * gammaShell[shells[s].l];
      n0[s] = e.occupation[shells[s].index];
      for (int t = 0; t < ns; ++t) {
        const double av = 0.5 * (eta(s) + eta(t));
        const double r2 =
            (mol.xyz.col(shells[s].atom) - mol.xyz.col(shells[t].atom)).squaredNorm();
        gamma(s, t) = 1 / std::sqrt(r2 + 1 / (av * av));
      }
    }
    r0.resize(n);
    dr0 = VectorXd::Zero(n);
    for (int a = 0; a < n; ++a) {
      const double least = el[a]->rAes, span = 5.0 - least;
      r0[a] = 5.0;
      if (span <= 0) continue;
      const double x = std::exp(-4 * (cn[a] - el[a]->nVal - 1.2));
      r0[a] = least + span / (1 + x);
      dr0[a] = span * 4 * x / ((1 + x) * (1 + x));
    }
    f3 = f5 = MatrixXd::Zero(n, n);
    for (int a = 0; a < n; ++a)
      for (int b = 0; b < n; ++b) {
        if (a == b) continue;
        const double r = (mol.xyz.col(a) - mol.xyz.col(b)).norm(), x = 0.5 * (r0[a] + r0[b]) / r;
        f3(a, b) = 1 / (r * r * r * (1 + 6 * std::pow(x, 3)));
        f5(a, b) = 1 / (std::pow(r, 5) * (1 + 6 * std::pow(x, 4)));
      }
  }

  void coordination() {  // Eq. 18
    cn = VectorXd::Zero(mol.size());
    for (int a = 0; a < mol.size(); ++a)
      for (int b = 0; b < a; ++b) {
        const double r = (mol.xyz.col(a) - mol.xyz.col(b)).norm(), rc = el[a]->rCov + el[b]->rCov;
        const double c = 1 / (1 + std::exp(-10 * (rc / r - 1))) /
                         (1 + std::exp(-20 * ((rc + 2) / r - 1)));
        cn[a] += c;
        cn[b] += c;
      }
  }

  // Eqs. 16, 17 and 19 without the levels, and the derivative by the distance.
  std::pair<double, double> pairScale(const Shell& a, const Shell& b, double r) const {
    const Element &ea = *el[a.atom], &eb = *el[b.atom];
    const double za = ea.zeta[a.index], zb = eb.zeta[b.index], den = ea.en - eb.en;
    const double k = 0.5 * kShell(a.l, b.l) * std::sqrt(2 * std::sqrt(za * zb) / (za + zb)) *
                     (1 + 0.02 * den * den);
    const double x = std::sqrt(r / (ea.rMantina + eb.rMantina));
    const double pa = ea.poly[a.index], pb = eb.poly[b.index];
    return {k * (1 + pa * x) * (1 + pb * x), k * (pa + pb + 2 * pa * pb * x) * 0.5 * x / r};
  }

  void hamiltonian() {  // Eqs. 16, 17, 19
    const int ns = int(shells.size());
    h0 = ints.s;
    level.resize(ns);
    for (int s = 0; s < ns; ++s) {
      const Element& e = *el[shells[s].atom];
      const int i = shells[s].index;
      level[s] = (e.level[i] - e.kcn[i] * cn[shells[s].atom]) / kHartreeInEV;
    }
    for (int s = 0; s < ns; ++s)
      for (int t = 0; t < ns; ++t) {
        const Shell &a = shells[s], &b = shells[t];
        double f = 0;
        if (a.atom != b.atom) {
          const double r = (mol.xyz.col(a.atom) - mol.xyz.col(b.atom)).norm();
          f = (level[s] + level[t]) * pairScale(a, b, r).first;
        }
        h0.block(a.first, b.first, a.size(), b.size()) *= f;
        if (s == t) h0.block(a.first, a.first, a.size(), a.size()).diagonal().setConstant(level[s]);
      }
  }

  double repulsion() const {  // Eq. 9
    double e = 0;
    for (int a = 0; a < mol.size(); ++a)
      for (int b = 0; b < a; ++b) {
        const double r = (mol.xyz.col(a) - mol.xyz.col(b)).norm();
        const double k = mol.z[a] <= 2 && mol.z[b] <= 2 ? 1.0 : 1.5;
        e += el[a]->repb * el[b]->repb / r *
             std::exp(-std::sqrt(el[a]->repa * el[b]->repa) * std::pow(r, k));
      }
    return e;
  }

  // Eq. 27: shell charges and atomic moments of a density.
  VectorXd populations(const MatrixXd& p) const {
    const int ns = int(shells.size()), n = mol.size();
    VectorXd x = VectorXd::Zero(ns + 9 * n);
    x.head(ns) = n0;
    const VectorXd mull = p.cwiseProduct(ints.s).rowwise().sum();
    for (int i = 0; i < int(shellOf.size()); ++i) x[shellOf[i]] -= mull[i];
#pragma omp parallel for schedule(dynamic)
    for (int c = 0; c < 9; ++c) {
      const MatrixXd& m = c < 3 ? ints.dipole[c] : ints.quadrupole[c - 3];
      const VectorXd v = p.cwiseProduct(m).rowwise().sum();
      for (int i = 0; i < int(atomOf.size()); ++i) x[ns + 9 * atomOf[i] + c] -= v[i];
    }
    return x;
  }

  VectorXd atomCharges(const VectorXd& x) const {
    VectorXd q = VectorXd::Zero(mol.size());
    for (int s = 0; s < int(shells.size()); ++s) q[shells[s].atom] += x[s];
    return q;
  }

  // Energy terms that depend on charges and moments; each adds its dE/dx to v
  // or, for an atom's charge, to vq.
  void evaluate(const VectorXd& x, Energies& e, VectorXd& v) const {
    const int ns = int(shells.size());
    const VectorXd q = atomCharges(x);
    v = VectorXd::Zero(x.size());
    VectorXd vq = VectorXd::Zero(mol.size());
    isotropic(x, e, v);
    if (opt.multipoles) anisotropic(x, q, e, v, vq);
    if (opt.dispersion) e.dispersion = disp.pairEnergy(q, &vq) + disp.threeBodyEnergy();
    if (field) solvation(x, q, e, v, vq);
    for (int s = 0; s < ns; ++s) v[s] += vq[shells[s].atom];
  }

  VectorXd multipoleVector(const VectorXd& x, const VectorXd& q) const {  // as in ReactionField
    const int ns = int(shells.size()), n = mol.size();
    VectorXd m(10 * n);
    for (int a = 0; a < n; ++a) m.segment<10>(10 * a) << q[a], x.segment<9>(ns + 9 * a);
    return m;
  }

  void solvation(const VectorXd& x, const VectorXd& q, Energies& e, VectorXd& v, VectorXd& vq) const {
    const VectorXd m = multipoleVector(x, q), r = field->potential(m);
    e.solvation = 0.5 * m.dot(r);
    for (int a = 0; a < mol.size(); ++a) {
      vq[a] += r[10 * a];
      v.segment<9>(shells.size() + 9 * a) += r.segment<9>(10 * a + 1);
    }
  }

  void isotropic(const VectorXd& x, Energies& e, VectorXd& v) const {
    const int ns = int(shells.size());
    const VectorXd qs = x.head(ns);
    v.head(ns) += gamma * qs + third.cwiseProduct(qs.cwiseProduct(qs));
    e.isotropic = 0.5 * qs.dot(gamma * qs) + third.dot(qs.array().cube().matrix()) / 3;
  }

  struct Moments {  // dipoles, and quadrupoles without trace
    std::vector<Vector3d> mu;
    std::vector<Eigen::Matrix3d> th;
  };
  Moments moments(const VectorXd& x) const {
    const int ns = int(shells.size()), n = mol.size();
    Moments out{std::vector<Vector3d>(n), std::vector<Eigen::Matrix3d>(n)};
    for (int a = 0; a < n; ++a) {
      out.mu[a] = x.segment<3>(ns + 9 * a);
      const auto t = x.segment<6>(ns + 9 * a + 3);
      Eigen::Matrix3d m;
      m << t[0], t[3], t[4], t[3], t[1], t[5], t[4], t[5], t[2];
      out.th[a] = 1.5 * m - 0.5 * m.trace() * Eigen::Matrix3d::Identity();
    }
    return out;
  }

  void anisotropic(const VectorXd& x, const VectorXd& q, Energies& e, VectorXd& v,
                   VectorXd& vq) const {
    const int ns = int(shells.size()), n = mol.size();
    const Moments mo = moments(x);
    const auto &mu = mo.mu;
    const auto &th = mo.th;
    std::vector<Vector3d> vmu(n, Vector3d::Zero());
    std::vector<Eigen::Matrix3d> vth(n, Eigen::Matrix3d::Zero());
    e.anisotropic = e.anisotropicXC = 0;
    for (int a = 0; a < n; ++a) {
      const double fd = el[a]->dpol, fq = el[a]->qpol;
      e.anisotropicXC += fd * mu[a].squaredNorm() + fq * th[a].squaredNorm();
      vmu[a] += 2 * fd * mu[a];
      vth[a] += 2 * fq * th[a];
      for (int b = 0; b < n; ++b) {  // charge of a in the field of b; dipoles, half each
        if (a == b) continue;
        const Vector3d r = mol.xyz.col(a) - mol.xyz.col(b);
        const double ar = mu[a].dot(r), br = mu[b].dot(r), r2 = r.squaredNorm();
        const double g3 = f3(a, b), g5 = f5(a, b), quad = r.dot(th[b] * r);
        e.anisotropic += q[a] * (g3 * br + g5 * quad) +
                         0.5 * g5 * (mu[a].dot(mu[b]) * r2 - 3 * ar * br);
        vq[a] += g3 * br + g5 * quad;
        vmu[b] += q[a] * g3 * r;
        vth[b] += q[a] * g5 * r * r.transpose();
        vmu[a] += g5 * (mu[b] * r2 - 3 * br * r);
      }
    }
    for (int a = 0; a < n; ++a) {  // back from traceless to raw moments
      const Eigen::Matrix3d t =
          1.5 * vth[a] - 0.5 * vth[a].trace() * Eigen::Matrix3d::Identity();
      v.segment<3>(ns + 9 * a) = vmu[a];
      v.segment<6>(ns + 9 * a + 3) << t(0, 0), t(1, 1), t(2, 2), 2 * t(0, 1), 2 * t(0, 2),
          2 * t(1, 2);
    }
  }

  MatrixXd fock(const VectorXd& v) const {  // Eq. 39
    const int n = int(shellOf.size()), ns = int(shells.size());
    MatrixXd w(n, 10), half(n, n);
    for (int i = 0; i < n; ++i) {
      w(i, 9) = v[shellOf[i]];
      for (int c = 0; c < 9; ++c) w(i, c) = v[ns + 9 * atomOf[i] + c];
    }
#pragma omp parallel for schedule(static)
    for (int j = 0; j < n; ++j) {
      half.col(j) = w.col(9).cwiseProduct(ints.s.col(j));
      if (opt.multipoles)
        for (int c = 0; c < 9; ++c)
          half.col(j) += w.col(c).cwiseProduct((c < 3 ? ints.dipole[c] : ints.quadrupole[c - 3]).col(j));
    }
    return h0 - 0.5 * (half + half.transpose());
  }
};
}  // namespace eccextb
