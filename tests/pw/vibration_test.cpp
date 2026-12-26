// The orbitals of a run with symmetry, carried to the k-points of one without: they must solve the
// Hamiltonian there. A wrong phase or rotation would only cost iterations, which no frequency shows.
//   pw_vibration_test PSEUDODOJO_DIR
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "symmetry.hpp"
#include "vibration.hpp"

using namespace pw;

static int failures = 0;

struct Place { const char* element; Vector3d at; };

static void carried(const char* name, const std::string& pseudo, const Eigen::Matrix3d& rows, const std::vector<Place>& places,
                    ScfOptions o, const std::array<int, 3>& mesh, const Vector3d& shift, bool translations) {
  Crystal c;
  c.cell = Cell(rows);
  for (const Place& p : places) {
    int s = 0;
    while (s < static_cast<int>(c.species.size()) && c.species[s].name != p.element) ++s;
    if (s == static_cast<int>(c.species.size())) {
      Species one;
      one.name = p.element;
      one.pseudo = readUpf(pseudo + "/pbe/" + p.element + ".upf");
      one.form = std::make_shared<FormFactors>(one.pseudo);
      c.species.push_back(one);
    }
    c.atoms.push_back({s, c.cell.cartesian(p.at)});
  }
  o.kpoints = monkhorstPack(mesh, shift);
  o.tolerance = 1e-12;
  ScfOptions plain = o;
  o.operations = symmetryOperations(c);
  const PlaneWaveSystem with(c, o);
  plain.grid = with.options().grid;
  plain.bands = with.options().bands;
  const PlaneWaveSystem without(c, plain);
  const ScfResult r = with.run({});
  const std::vector<Eigen::MatrixXcd> psi = orbitalsAt(with, r, without);
  const PlaneWaveSystem::Potential v = without.potential(r.rho, r.magnetisation);
  double worst = 0;
  for (std::size_t k = 0; k < psi.size(); ++k) {
    Hamiltonian h = without.hamiltonian(without.kpoints()[k].f);
    h.setPotential(without.spinOf(k) ? v.vDown : v.v);
    const Eigen::MatrixXcd hpsi = h.apply(psi[k]);
    // The highest bands hold no electrons and are not converged.
    for (Eigen::Index b = 0; b < std::max<Eigen::Index>(1, psi[k].cols() / 2); ++b) {
      const double e = psi[k].col(b).dot(hpsi.col(b)).real();
      worst = std::max({worst, (hpsi.col(b) - e * psi[k].col(b)).norm(), std::fabs(psi[k].col(b).norm() - 1)});
    }
  }
  int moved = 0;
  for (const SymmetryOperation& s : with.operations()) moved += s.t.norm() > 1e-6;
  const bool ok = r.converged && worst < 1e-4 && psi.size() > with.kpoints().size() && (moved > 0) == translations;
  std::printf("%-14s %2zu operations, %2d with a translation; %zu k-points from %zu; largest residual %.1e  %s\n", name, with.operations().size(),
              moved, psi.size(), with.kpoints().size(), worst, ok ? "ok" : "FAIL");
  failures += !ok;
}

static void molecule(const char* name, const Vector3d& box, const std::vector<Vector3d>& atoms, bool expected) {
  Crystal c;
  c.cell = Cell(Eigen::Matrix3d(box.asDiagonal()));
  for (const Vector3d& r : atoms) c.atoms.push_back({0, r});
  const std::vector<Vector3d> at = freeMolecule(c);
  bool ok = at.empty() != expected;
  // Joined: every atom within 4 bohr of the first.
  for (const Vector3d& r : at) ok = ok && (r - at[0]).norm() < 4;
  std::printf("%-34s %s  %s\n", name, at.empty() ? "a crystal" : "a molecule", ok ? "ok" : "FAIL");
  failures += !ok;
}

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  const std::string pseudo = argv[1];
  const double third = 1.0 / 3, high = std::sqrt(0.75);
  const auto fcc = [](double a) { return Eigen::Matrix3d((Eigen::Matrix3d() << 0, a / 2, a / 2, a / 2, 0, a / 2, a / 2, a / 2, 0).finished()); };
  ScfOptions o;
  o.cutoff = 8;
  carried("diamond Si", pseudo, fcc(10.33), {{"Si", {0, 0, 0}}, {"Si", {0.25, 0.25, 0.25}}}, o, {3, 3, 3}, Vector3d::Zero(), true);
  // Wurtzite: a screw axis and a glide plane, no inversion.
  Eigen::Matrix3d hexagonal;
  hexagonal << 5.85, 0, 0, -5.85 / 2, 5.85 * high, 0, 0, 0, 9.55;
  o.cutoff = 12;
  carried("wurtzite SiC", pseudo, hexagonal,
          {{"Si", {third, 2 * third, 0}}, {"Si", {2 * third, third, 0.5}}, {"C", {third, 2 * third, 0.375}}, {"C", {2 * third, third, 0.875}}}, o,
          {3, 3, 2}, Vector3d(0, 0, 0.5), true);
  Eigen::Matrix3d bcc;
  bcc << -1, 1, 1, 1, -1, 1, 1, 1, -1;
  o.cutoff = 15;
  o.spin = true;
  o.startMoments = {3};
  o.smearing = Smearing::Gaussian;
  o.width = 0.01;
  carried("bcc Fe, spin", pseudo, bcc * 2.71, {{"Fe", {0, 0, 0}}}, o, {3, 3, 3}, Vector3d::Zero(), false);
  const std::vector<Vector3d> water{{0.1, 0.1, 0.1}, {0.1, 1.5, -1}, {0.1, 13.8, 14}};
  molecule("water across the border of a box", {15, 15, 15}, water, true);
  molecule("water in a tight box", {15, 15, 8}, water, false);
  molecule("a chain", {4, 20, 20}, {{0, 0, 0}, {2, 0, 0}}, false);
  molecule("two atoms far apart", {40, 20, 20}, {{0, 0, 0}, {15, 0, 0}}, false);
  return failures != 0;
}
