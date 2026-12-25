// SPDX-License-Identifier: LGPL-3.0-or-later
// gradient_terms FILE.xyz [CHARGE]: each part of the gradient against central
// differences of the same part of the energy, at a fixed density.
#include "gradient.hpp"

#include <algorithm>
#include <cstdio>
#include <functional>

using namespace eccextb;

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  Molecule mol = readXyz(argv[1]);
  if (argc > 2) mol.charge = std::stoi(argv[2]);
  const int n = mol.size();
  const Options opt;
  const Model m0(mol, opt);

  Density d;
  if (!iterate(m0, d).converged) return 2;
  const MatrixXd none = MatrixXd::Zero(d.p.rows(), d.p.cols());

  const VectorXd q = m0.atomCharges(d.x);
  const auto addThroughDensity = [&](const VectorXd& v, Matrix3Xd& g) {
    MatrixXd ps = none;
    const MatrixXd moment = addPotential(m0, d.p, v, ps);
    addIntegralGradient(mol, m0.shells, ps, d.p, &moment, g);
  };

  struct Term {
    const char* name;
    std::function<double(const Model&)> energy;
    std::function<void(Matrix3Xd&)> gradient;
  };
  VectorXd weights(n);  // any numbers, all different
  for (int a = 0; a < n; ++a) weights[a] = std::sin(1.0 + 2.3 * a);
  const std::vector<Term> terms = {
      {"repulsion", [](const Model& m) { return m.repulsion(); },
       [&](Matrix3Xd& g) { addRepulsion(m0, g); }},
      {"coordination", [&](const Model& m) { return weights.dot(m.cn); },
       [&](Matrix3Xd& g) { addCoordination(m0, weights, g); }},
      {"overlap", [&](const Model& m) { return d.w.cwiseProduct(m.ints.s).sum(); },
       [&](Matrix3Xd& g) { addIntegralGradient(mol, m0.shells, d.w, none, nullptr, g); }},
      {"H0", [&](const Model& m) { return d.p.cwiseProduct(m.h0).sum(); },
       [&](Matrix3Xd& g) {
         MatrixXd ps;
         VectorXd cn = VectorXd::Zero(n);
         addHueckel(m0, d.p, ps, cn, g);
         addIntegralGradient(mol, m0.shells, ps, none, nullptr, g);
         addCoordination(m0, cn, g);
       }},
      {"isotropic",
       [&](const Model& m) {
         Energies e;
         VectorXd v = VectorXd::Zero(d.x.size());
         m.isotropic(m.populations(d.p), e, v);
         return e.isotropic;
       },
       [&](Matrix3Xd& g) {
         Energies e;
         VectorXd v = VectorXd::Zero(d.x.size());
         m0.isotropic(d.x, e, v);
         addIsotropic(m0, d.x, g);
         addThroughDensity(v, g);
       }},
      {"anisotropic",
       [&](const Model& m) {
         Energies e;
         VectorXd v = VectorXd::Zero(d.x.size()), vq = VectorXd::Zero(n);
         const VectorXd x = m.populations(d.p);
         m.anisotropic(x, m.atomCharges(x), e, v, vq);
         return e.anisotropic + e.anisotropicXC;
       },
       [&](Matrix3Xd& g) {
         Energies e;
         VectorXd v = VectorXd::Zero(d.x.size()), vq = VectorXd::Zero(n), cn = vq;
         m0.anisotropic(d.x, m0.atomCharges(d.x), e, v, vq);
         for (int s = 0; s < int(m0.shells.size()); ++s) v[s] += vq[m0.shells[s].atom];
         addAnisotropic(m0, d.x, cn, g);
         addCoordination(m0, cn, g);
         addThroughDensity(v, g);
       }},
      {"D4 three-body", [&](const Model& m) { return m.disp.threeBodyEnergy(); },
       [&](Matrix3Xd& g) { m0.disp.addGradient(q, g, false); }},
      {"D4 at fixed q",
       [&](const Model& m) { return m.disp.pairEnergy(q, nullptr) + m.disp.threeBodyEnergy(); },
       [&](Matrix3Xd& g) { m0.disp.addGradient(q, g); }},
      {"D4",
       [&](const Model& m) {
         return m.disp.pairEnergy(m.atomCharges(m.populations(d.p)), nullptr) + m.disp.threeBodyEnergy();
       },
       [&](Matrix3Xd& g) {
         VectorXd v = VectorXd::Zero(d.x.size()), vq = VectorXd::Zero(n);
         m0.disp.pairEnergy(q, &vq);
         for (int s = 0; s < int(m0.shells.size()); ++s) v[s] += vq[m0.shells[s].atom];
         m0.disp.addGradient(q, g);
         addThroughDensity(v, g);
       }},
      {"total, relaxed",
       [&](const Model& m) {
         Density own;
         return iterate(m, own).e.total();
       },
       [&](Matrix3Xd& g) { g = totalGradient(m0, d); }},
  };

  std::vector<Matrix3Xd> numeric(terms.size(), Matrix3Xd::Zero(3, n));
  const double h = 2e-4;
  for (int i = 0; i < 3 * n; ++i)
    for (const int sign : {1, -1}) {
      Molecule moved = mol;
      moved.xyz(i % 3, i / 3) += sign * h;
      const Model m(moved, opt);
      for (size_t t = 0; t < terms.size(); ++t)
        numeric[t](i % 3, i / 3) += sign * terms[t].energy(m) / (2 * h);
    }
  bool good = true;
  for (size_t t = 0; t < terms.size(); ++t) {
    Matrix3Xd g = Matrix3Xd::Zero(3, n);
    terms[t].gradient(g);
    const double diff = (g - numeric[t]).cwiseAbs().maxCoeff();
    // Relative as well: the whole three-body term is only about 1e-6.
    const bool ok = diff < std::min(1e-7, 1e-12 + 1e-5 * g.cwiseAbs().maxCoeff());
    good = good && ok;
    std::printf("%-4s %-14s largest %.1e, difference %.1e\n", ok ? "ok" : "FAIL", terms[t].name,
                g.cwiseAbs().maxCoeff(), diff);
  }
  return !good;
}
