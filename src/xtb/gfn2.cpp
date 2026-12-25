// SPDX-License-Identifier: LGPL-3.0-or-later
#include "gfn2.hpp"
#include "gradient.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <stdexcept>

namespace eccextb {
namespace {
using Eigen::MatrixXd;
using Eigen::Vector3d;
using Eigen::VectorXd;

const double kBoltzmann = 3.166808578545117e-6;  // hartree/K

// Occupations of one spin (Eq. 11); returns -T S of it.
double occupy(const VectorXd& eps, double electrons, double kt, VectorXd& f) {
  const int n = int(eps.size());
  f = VectorXd::Zero(n);
  if (electrons <= 0) return 0;
  if (electrons >= n) {
    f.setOnes();
    return 0;
  }
  double lo = eps[0] - 1, hi = eps[n - 1] + 1;
  for (int it = 0; it < 200 && hi - lo > 1e-15; ++it) {
    const double mu = 0.5 * (lo + hi);
    for (int i = 0; i < n; ++i) f[i] = 1 / (1 + std::exp(std::min(500.0, (eps[i] - mu) / kt)));
    (f.sum() < electrons ? lo : hi) = mu;
  }
  double g = 0;
  for (int i = 0; i < n; ++i)
    if (f[i] > 1e-14 && f[i] < 1 - 1e-14)
      g += f[i] * std::log(f[i]) + (1 - f[i]) * std::log(1 - f[i]);
  return kt * g;
}

// Anderson's mixing over the last few pairs of input and residual.
VectorXd mix(std::deque<VectorXd>& xs, std::deque<VectorXd>& rs, double damp) {
  const int m = int(xs.size()) - 1;
  VectorXd x = xs.back(), r = rs.back();
  if (m > 0) {
    MatrixXd dr(r.size(), m), dx(r.size(), m);
    for (int i = 0; i < m; ++i) {
      dr.col(i) = rs.back() - rs[i];
      dx.col(i) = xs.back() - xs[i];
    }
    const VectorXd c = dr.completeOrthogonalDecomposition().solve(r);
    x -= dx * c;
    r -= dr * c;
  }
  return x + damp * r;
}
}  // namespace

Result iterate(const Model& model, Density& d) {
  const Molecule& mol = model.mol;
  const Options& opt = model.opt;
  const int nelec = int(std::lround(model.n0.sum())) - mol.charge;
  const int unpaired = mol.unpaired < 0 ? std::abs(nelec) % 2 : mol.unpaired;
  if (nelec < 0 || unpaired > nelec || (nelec - unpaired) % 2 || (nelec + unpaired) / 2 > model.h0.rows())
    throw std::runtime_error("this charge and number of unpaired electrons do not fit the molecule");

  Result res;
  res.e.repulsion = model.repulsion();
  const double kt = opt.temperature * kBoltzmann;
  VectorXd x = VectorXd::Zero(model.shells.size() + 9 * mol.size()), v;
  std::deque<VectorXd> xs, rs;
  while (res.iterations < opt.maxIterations && !res.converged) {
    ++res.iterations;
    Energies unused;
    model.evaluate(x, unused, v);
    const Eigen::GeneralizedSelfAdjointEigenSolver<MatrixXd> eig(model.fock(v), model.ints.s);
    if (eig.info() != Eigen::Success) throw std::runtime_error("the orbitals could not be found");
    VectorXd fa, fb;
    res.orbitalEnergies = eig.eigenvalues();
    const double ha = 0.5 * (nelec + unpaired), hb = 0.5 * (nelec - unpaired);
    res.e.entropy = occupy(res.orbitalEnergies, ha, kt, fa) + occupy(res.orbitalEnergies, hb, kt, fb);
    const MatrixXd& c = eig.eigenvectors();
    const MatrixXd p = c * (fa + fb).asDiagonal() * c.transpose();
    const VectorXd out = model.populations(p);
    res.converged = (out - x).cwiseAbs().maxCoeff() < opt.tolerance;
    // The energy of the density just found: its error is of second order in
    // what is left to converge.
    if (res.converged || res.iterations == opt.maxIterations) {
      model.evaluate(out, res.e, v);
      d.p = p;
      d.w = c * (fa + fb).cwiseProduct(res.orbitalEnergies).asDiagonal() * c.transpose();
      d.x = out;
      res.e.hueckel = p.cwiseProduct(model.h0).sum();
      res.charges = model.atomCharges(out);
      const int homo = int(ha) - 1;
      if (homo >= 0 && homo + 1 < p.rows())
        res.gap = res.orbitalEnergies[homo + 1] - res.orbitalEnergies[homo];
      break;
    }
    xs.push_back(x);
    rs.push_back(out - x);
    if (xs.size() > 8) xs.pop_front(), rs.pop_front();
    x = mix(xs, rs, 0.4);
  }
  return res;
}

Result singlePoint(const Molecule& mol, const Options& opt) {
  if (mol.size() == 0) throw std::runtime_error("no atoms");
  Density d;
  const Model model(mol, opt);
  Result res = iterate(model, d);
  if (opt.gradient) res.gradient = totalGradient(model, d);
  return res;
}
}  // namespace eccextb
