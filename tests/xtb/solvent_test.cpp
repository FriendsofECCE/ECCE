// SPDX-License-Identifier: ECL-2.0
// The solvent of ecce-se against what is known exactly: a charge, a dipole and
// a quadrupole in a sphere, no medium, atoms without a field, and the gradient
// against differences of the energy.
#include "gfn2.hpp"
#include "solvent.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace eccextb;
using Eigen::VectorXd;

int failures = 0;
void check(bool ok, const char* what, double value) {
  std::printf("%s %-66s %.3e\n", ok ? "ok    " : "FAILED", what, value);
  failures += !ok;
}

Molecule make(std::vector<int> z, std::vector<double> xyz, int charge) {  // angstrom
  Molecule m;
  m.z = std::move(z);
  m.xyz = Eigen::Map<Eigen::Matrix3Xd>(xyz.data(), 3, m.z.size()) / kBohrInAngstrom;
  m.charge = charge;
  return m;
}

double largestError(const Molecule& mol, Options opt, double step) {
  opt.gradient = true;
  opt.tolerance = 1e-11;
  VectorXd state;
  const Result r = singlePoint(mol, opt, &state);
  opt.gradient = false;
  double worst = r.converged ? 0 : 1;
  for (int a = 0; a < mol.size(); ++a)
    for (int k = 0; k < 3; ++k) {
      double e[2];
      for (int side = 0; side < 2; ++side) {
        Molecule m = mol;
        m.xyz(k, a) += side ? step : -step;
        VectorXd own = state;
        e[side] = singlePoint(m, opt, &own).e.total();
      }
      worst = std::max(worst, std::abs((e[1] - e[0]) / (2 * step) - r.gradient(k, a)));
    }
  return worst;
}

int main() {
  const double eps = 78.3553, f = 1 - 1 / eps;
  const Molecule sodium = make({11}, {0.3, -0.2, 0.1}, 1);
  const double R = 1.2 * qm::cavity_radius(11) / kBohrInAngstrom;
  Options gas, wet;
  wet.epsilon = eps;

  const double born = -f / (2 * R);
  const double got = singlePoint(sodium, wet).e.total() - singlePoint(sodium, gas).e.total();
  check(std::abs(got / born - 1) < 0.005, "sodium ion: Born energy (ratio - 1)", got / born - 1);

  const ReactionField field(sodium, eps, 1.2, 110, true);
  const auto energy = [&](const VectorXd& m) { return 0.5 * m.dot(field.potential(m)); };
  VectorXd m = VectorXd::Zero(10);
  m.segment<3>(1) << 0.3, 0.4, 1.2;  // 1.3 long: -f mu^2 / 2R^3
  double exact = -f * 1.69 / (2 * std::pow(R, 3));
  check(std::abs(energy(m) / exact - 1) < 0.01, "dipole in a sphere (ratio - 1)", energy(m) / exact - 1);
  m.setZero();
  m.segment<3>(4) << 0.5, 0.5, 2.0;  // axial, zz of the traceless one 1.5: -f 1.5^2 / 2R^5
  exact = -f * 2.25 / (2 * std::pow(R, 5));
  check(std::abs(energy(m) / exact - 1) < 0.02, "quadrupole in a sphere (ratio - 1)", energy(m) / exact - 1);
  m.setZero();
  m.segment<3>(4).setConstant(1);  // a trace has no field outside
  check(std::abs(energy(m)) < 1e-12, "a spherical second moment does nothing", energy(m));

  const Molecule water = make({8, 1, 1}, {0, 0, 0.1173, 0, 0.7572, -0.4692, 0, -0.7572, -0.4692}, 0);
  Options one;
  one.epsilon = 1;
  const double dry = singlePoint(water, gas).e.total();
  check(singlePoint(water, one).e.total() == dry, "epsilon 1 is the gas phase", 0);
  Options nearly;
  nearly.epsilon = 1 + 1e-7;
  check(std::abs(singlePoint(water, nearly).e.total() - dry) < 1e-8, "epsilon towards 1 is the gas phase",
        singlePoint(water, nearly).e.total() - dry);
  const Result w = singlePoint(water, wet);
  check(w.converged && w.e.total() < dry - 0.005, "water is stabilised in water (hartree)", w.e.total() - dry);

  // Atoms without charge or moments feel nothing, however many there are.
  const Molecule helium = make({2, 2, 2, 2}, {0, 0, 0, 0, 0, 6, 0, 6, 0, 6, 0, 0}, 0);
  const double he = singlePoint(helium, wet).e.solvation;
  check(std::abs(he) < 1e-7, "four helium atoms: no solvation", he);

  struct Case { const char* name; Molecule mol; };
  const std::vector<Case> cases = {
      {"gradient: water", make({8, 1, 1}, {0, 0, 0.12, 0, 0.80, -0.47, 0.1, -0.74, -0.45}, 0)},
      {"gradient: ammonium", make({7, 1, 1, 1, 1}, {0, 0, 0, 0.60, 0.60, 0.60, -0.58, -0.58, 0.61, -0.62, 0.59, -0.6, 0.6, -0.6, -0.57}, 1)},
      {"gradient: acetate", make({6, 6, 8, 8, 1, 1, 1}, {0, 0, 0, 1.54, 0.02, 0, 2.12, 1.10, 0.05, 2.15, -1.10, -0.03, -0.38, 1.02, 0.02, -0.40, -0.52, 0.88, -0.37, -0.50, -0.90}, -1)},
      {"gradient: glycine zwitterion", make({7, 6, 6, 8, 8, 1, 1, 1, 1, 1}, {-1.20, 0.60, 0.05, 0, -0.27, 0, 1.33, 0.52, 0.02, 1.28, 1.76, 0.10, 2.36, -0.17, -0.08, -1.05, 1.62, 0.12, -1.80, 0.40, 0.86, -1.76, 0.46, -0.80, -0.07, -0.92, 0.87, -0.06, -0.90, -0.89}, 0)},
      {"gradient: methanethiol", make({6, 16, 1, 1, 1, 1}, {0, 0, 0, 1.82, 0.03, 0, 2.02, 1.34, 0.10, -0.36, 1.02, 0.05, -0.38, -0.50, 0.88, -0.35, -0.55, -0.87}, 0)},
      {"gradient: bromochloromethane", make({6, 35, 17, 1, 1}, {0, 0, 0, 1.94, 0.02, 0, -0.60, 1.66, 0.03, -0.35, -0.52, 0.90, -0.34, -0.50, -0.91}, 0)},
      {"gradient: iodide and a water", make({53, 8, 1, 1}, {0, 0, 0, 3.5, 0.1, 0.05, 2.55, 0.05, 0, 3.8, 0.95, 0.2}, -1)}};
  for (const Case& c : cases) {
    const double worst = largestError(c.mol, wet, 5e-4);
    check(worst < 1e-6, c.name, worst);
  }
  std::printf("%d failures\n", failures);
  return failures != 0;
}
