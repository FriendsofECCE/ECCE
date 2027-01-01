// SPDX-License-Identifier: ECL-2.0
#include "gfn2.hpp"
#include "gradient.hpp"
#include "orbitals.hpp"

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

// c f c^T, from the columns that hold electrons.
MatrixXd density(const MatrixXd& c, const VectorXd& f) {
  int n = int(f.size());
  while (n > 0 && std::abs(f[n - 1]) < 1e-17) --n;
  const MatrixXd half = c.leftCols(n) * f.head(n).asDiagonal();
  return half * c.leftCols(n).transpose();
}

// Mayer, Chem. Phys. Lett. 1983, 97, 270: 2 sum (PS)(PS) of each spin over
// the orbitals of two atoms; for a closed shell, sum (PS)(PS) of the whole density.
MatrixXd mayerBondOrders(const Model& model, const MatrixXd& pa, const MatrixXd& pb) {
  const MatrixXd a = pa * model.ints.s, b = pb * model.ints.s;
  const MatrixXd w = 2.0 * (a.cwiseProduct(a.transpose()) + b.cwiseProduct(b.transpose()));
  const int n = model.mol.size();
  MatrixXd out = MatrixXd::Zero(n, n);
  for (int i = 0; i < w.rows(); ++i)
    for (int j = 0; j < w.cols(); ++j)
      if (model.atomOf[i] < model.atomOf[j]) out(model.atomOf[i], model.atomOf[j]) += w(i, j);
  return out;
}

// GFN2 keeps the 4f shell of La-Lu in the core, filled as in the trivalent
// ion (4f^(Z-57)); its unpaired electrons (Hund's rule) are not in the model.
int coreUnpaired(const Molecule& mol) {
  int n = 0;
  for (int z : mol.z)
    if (z >= 57 && z <= 71) n += z - 57 <= 7 ? z - 57 : 71 - z;
  return n;
}
}  // namespace

Result iterate(const Model& model, Density& d) {
  const Molecule& mol = model.mol;
  const Options& opt = model.opt;
  const int nelec = int(std::lround(model.n0.sum())) - mol.charge;
  // The charge and spin given are those of all the electrons. A core can hold
  // an odd number (Ce, Gd, ...), so the check counts every electron, and the
  // model carries the unpaired ones its cores do not.
  int total = -mol.charge;
  for (int z : mol.z) total += z;
  const int given = mol.unpaired < 0 ? std::abs(total) % 2 : mol.unpaired;
  const int unpaired = std::max(0, given - coreUnpaired(mol));
  if (nelec < 0 || total < 0 || given > total || (total - given) % 2 || unpaired > nelec ||
      (nelec - unpaired) % 2 || (nelec + unpaired) / 2 > model.h0.rows())
    throw std::runtime_error("this charge and number of unpaired electrons do not fit the molecule");

  Result res;
  res.e.repulsion = model.repulsion();
  const double kt = opt.temperature * kBoltzmann;
  VectorXd x = VectorXd::Zero(model.shells.size() + 9 * mol.size()), v;
  if (d.x.size() == x.size()) x = d.x;
  std::deque<VectorXd> xs, rs;
  Orbitals orbitals(model.ints.s);
  // Whether the last diagonalisation left the frontier orbitals so far apart
  // that every occupation is 0 or 1 and only the occupied space matters.
  bool gapped = false;
  double change = 1;
  int turns = 0;
  while (res.iterations < opt.maxIterations && !res.converged) {
    ++res.iterations;
    Energies unused;
    model.evaluate(x, unused, v);
    const double ha = 0.5 * (nelec + unpaired), hb = 0.5 * (nelec - unpaired);
    const int homo = int(ha) - 1;
    const MatrixXd f = model.fock(v);
    // Turning follows the occupied orbitals even when others have become lower,
    // so a diagonalisation comes first, last and now and then between.
    const bool turned = gapped && change < 0.1 && change > opt.tolerance && turns < 8 &&
                        res.iterations < opt.maxIterations && orbitals.turn(f, homo + 1, 1e-3 * change);
    turns = turned ? turns + 1 : 0;
    VectorXd fa, fb;
    if (turned) {
      fa = VectorXd::Zero(f.rows());
      fa.head(homo + 1).setOnes();
      fb = fa;
    } else {
      orbitals.diagonalise(f);
      res.orbitalEnergies = orbitals.energies();
      res.e.entropy = occupy(res.orbitalEnergies, ha, kt, fa) + occupy(res.orbitalEnergies, hb, kt, fb);
      gapped = unpaired == 0 && homo >= 0 && homo + 1 < f.rows() &&
               res.orbitalEnergies[homo + 1] - res.orbitalEnergies[homo] > 50 * kt;
    }
    const MatrixXd& c = orbitals.c();
    const MatrixXd p = density(c, fa + fb);
    const VectorXd out = model.populations(p);
    change = (out - x).cwiseAbs().maxCoeff();
    res.converged = !turned && change < opt.tolerance;
    // The energy of the density just found: its error is of second order in
    // what is left to converge.
    if (res.converged || res.iterations == opt.maxIterations) {
      model.evaluate(out, res.e, v);
      d.p = p;
      d.w = density(c, (fa + fb).cwiseProduct(res.orbitalEnergies));
      d.x = out;
      res.e.hueckel = p.cwiseProduct(model.h0).sum();
      res.charges = model.atomCharges(out);
      res.occupations = fa + fb;
      if (opt.bondOrders) res.bondOrders = mayerBondOrders(model, density(c, fa), density(c, fb));
      res.dipole = mol.xyz * res.charges;
      for (int a = 0; a < mol.size(); ++a) res.dipole += out.segment<3>(model.shells.size() + 9 * a);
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

Result singlePoint(const Molecule& mol, const Options& opt, VectorXd* state) {
  if (mol.size() == 0) throw std::runtime_error("no atoms");
  Density d;
  if (state) d.x = *state;
  const Model model(mol, opt);
  Result res = iterate(model, d);
  if (opt.gradient) res.gradient = totalGradient(model, d);
  if (state) *state = std::move(d.x);
  return res;
}
}  // namespace eccextb
