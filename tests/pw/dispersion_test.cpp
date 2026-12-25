// The D3(BJ) dispersion correction of ecce-pw.
//   pw_dispersion_test PSEUDODOJO_DIR d3bj_qe.txt d3bj_orca.txt
// 1. Energy, forces and stress of crystals against stored Quantum ESPRESSO values.
// 2. Forces and stress against central differences of the energy.
// 3. A doubled cell and atoms moved by lattice vectors give the same crystal.
// 4. Molecules in a box wider than the cutoff against the molecular D3(BJ) that
//    ECCE-QM uses, and against the ORCA values of ECCE-QM's test.
// 5. A whole calculation: energy, forces and stress with D3(BJ) less those
//    without are the ones of D3(BJ) alone.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>

#include "d3_core.hpp"
#include "dispersion.hpp"
#include "forces.hpp"
#include "stress.hpp"

using namespace pw;
using Eigen::Matrix3d;

static int failures = 0;
static void check(const std::string& what, double difference, double limit) {
  const bool ok = std::fabs(difference) <= limit;
  failures += !ok;
  std::printf("  %-52s %.1e (limit %.0e)%s\n", what.c_str(), std::fabs(difference), limit, ok ? "" : "  FAIL");
}

static void addAtom(Crystal& c, const std::string& element, const Vector3d& r) {
  std::size_t s = 0;
  while (s < c.species.size() && c.species[s].name != element) ++s;
  if (s == c.species.size()) {
    c.species.emplace_back();
    c.species[s].name = c.species[s].pseudo.element = element;
  }
  c.atoms.push_back({static_cast<int>(s), r});
}

static Crystal strained(Crystal c, const Matrix3d& e) {
  const Matrix3d m = Matrix3d::Identity() + e;
  c.cell = Cell(c.cell.a * m.transpose());
  for (Atom& a : c.atoms) a.r = m * a.r;
  return c;
}

struct Reference {
  std::string name, method;
  Crystal crystal;
  double energy = 0;
  std::vector<Vector3d> forces;
  Matrix3d stress;
};

static std::vector<Reference> read(const std::string& path, bool molecules) {
  std::ifstream in(path);
  if (!in) throw Error("cannot read " + path);
  std::vector<Reference> all;
  Matrix3d lattice = Matrix3d::Identity() * 200;   // bohr, for the molecules
  int row = 0;
  std::string line, key, element;
  while (std::getline(in, line)) {
    std::istringstream l(line);
    if (!(l >> key) || key[0] == '#') continue;
    if (key == "case") {
      all.emplace_back();
      l >> all.back().name >> all.back().method;
      if (molecules) all.back().crystal.cell = Cell(lattice);
      row = 0;
    } else if (key == "lattice") {
      for (int c = 0; c < 3; ++c) l >> lattice(row, c);
      if (++row == 3) all.back().crystal.cell = Cell(Matrix3d(lattice / kBohrAngstrom));
    } else if (key == "atom") {
      Vector3d x, f;
      l >> element >> x[0] >> x[1] >> x[2] >> f[0] >> f[1] >> f[2];
      Crystal& c = all.back().crystal;
      addAtom(c, element, molecules ? Vector3d(x / kBohrAngstrom) : c.cell.cartesian(x));
      all.back().forces.push_back(molecules ? Vector3d(-f) : Vector3d(f / 2));   // a gradient there, Ry here
    } else if (key == "energy") l >> all.back().energy;
    else if (key == "stress")
      for (int i = 0; i < 9; ++i) l >> all.back().stress(i / 3, i % 3);
  }
  return all;
}

static double largest(const std::vector<Vector3d>& a, const std::vector<Vector3d>& b) {
  double worst = a.size() == b.size() ? 0 : 1e9;
  for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) worst = std::max(worst, (a[i] - b[i]).cwiseAbs().maxCoeff());
  return worst;
}

static double energy(const Crystal& c) { return dispersionEnergy(c, Functional::PBE); }

static void crystals(const std::string& path) {
  for (const Reference& q : read(path, false)) {
    DispersionDerivatives d;
    const auto start = std::chrono::steady_clock::now();
    const double e = dispersionEnergy(q.crystal, Functional::PBE, &d);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const double volume = q.crystal.cell.volume;
    std::printf("%s: %.8f Hartree in %.1f ms\n", q.name.c_str(), e, ms);
    check("energy against Quantum ESPRESSO, Ry", 2 * e - q.energy, 1.1e-8);
    check("forces against Quantum ESPRESSO, Ry/bohr", 2 * largest(d.forces, q.forces), 1.1e-8);
    check("stress against Quantum ESPRESSO, kbar", (-d.strain / volume * kHartreeBohr3Kbar - q.stress).cwiseAbs().maxCoeff(), 0.0051);

    const double step = 1e-5;   // small: a pair that crosses the cutoff in between is a jump in the energy
    double worst = 0;
    for (std::size_t a = 0; a < q.crystal.atoms.size(); ++a)
      for (int c = 0; c < 3; ++c) {
        Crystal up = q.crystal, down = q.crystal;
        up.atoms[a].r[c] += step;
        down.atoms[a].r[c] -= step;
        worst = std::max(worst, std::fabs(d.forces[a][c] + (energy(up) - energy(down)) / (2 * step)));
      }
    check("forces against differences, Hartree/bohr", worst, 1e-8);
    worst = 0;
    for (int i = 0; i < 3; ++i)
      for (int k = 0; k <= i; ++k) {
        Matrix3d s = Matrix3d::Zero();
        s(i, k) += step / 2;
        s(k, i) += step / 2;
        worst = std::max(worst, std::fabs(d.strain(i, k) - (energy(strained(q.crystal, s)) - energy(strained(q.crystal, -s))) / (2 * step)));
      }
    // Pairs that cross the cutoff in the strained cells are the difference that is left.
    check("stress against differences, kbar", worst / volume * kHartreeBohr3Kbar, 0.03);

    Crystal twice = q.crystal;
    Matrix3d a = q.crystal.cell.a;
    a.row(0) *= 2;
    twice.cell = Cell(a);
    for (const Atom& at : q.crystal.atoms) twice.atoms.push_back({at.species, at.r + q.crystal.cell.a.row(0).transpose()});
    check("a doubled cell, Hartree", energy(twice) - 2 * e, 1e-12);
    Crystal moved = q.crystal;
    moved.atoms.back().r += q.crystal.cell.cartesian(Vector3d(2, -1, 3));
    check("an atom moved by lattice vectors, Hartree", energy(moved) - e, 1e-12);
  }
}

static void moleculesInABox(const std::string& path) {
  static const std::vector<std::pair<std::string, int>> kNumbers = {
      {"H", 1}, {"He", 2}, {"C", 6}, {"N", 7}, {"O", 8}, {"F", 9}, {"Ne", 10}, {"Na", 11}, {"Cl", 17}, {"Ar", 18}, {"Br", 35}, {"I", 53}};
  int count = 0;
  double inBox = 0, inBoxForce = 0, orca = 0, orcaForce = 0;
  for (const Reference& q : read(path, true)) {
    if (q.method != "pbe") continue;
    ++count;
    std::vector<int> z;
    std::vector<double> x;
    for (const Atom& a : q.crystal.atoms) {
      for (const auto& [symbol, number] : kNumbers)
        if (symbol == q.crystal.species[a.species].name) z.push_back(number);
      for (int c = 0; c < 3; ++c) x.push_back(a.r[c]);
    }
    if (z.size() != q.crystal.atoms.size()) throw Error("an element of " + q.name + " is not in the list of this test");
    d3::Params p;
    d3::bj_params("pbe", p);
    d3::Derivatives m;
    const double molecular = d3::bj_energy(z, x, p, nullptr, &m);
    DispersionDerivatives d;
    const double e = dispersionEnergy(q.crystal, Functional::PBE, &d);
    std::vector<Vector3d> f;
    for (std::size_t a = 0; a < z.size(); ++a) f.push_back(-Vector3d(m.gradient[3 * a], m.gradient[3 * a + 1], m.gradient[3 * a + 2]));
    inBox = std::max(inBox, std::fabs(e - molecular));
    inBoxForce = std::max(inBoxForce, largest(d.forces, f));
    orca = std::max(orca, std::fabs(e - q.energy));
    orcaForce = std::max(orcaForce, largest(d.forces, q.forces));
  }
  std::printf("%d molecules in a box of 200 bohr\n", count);
  if (count < 4) ++failures;
  check("energy against ECCE-QM, Hartree", inBox, 1e-14);
  check("forces against ECCE-QM, Hartree/bohr", inBoxForce, 1e-14);
  check("energy against ORCA, Hartree", orca, 2e-9);
  check("forces against ORCA, Hartree/bohr", orcaForce, 2e-9);
}

static void wholeCalculation(const std::string& folder) {
  Crystal c;
  Matrix3d a;
  a << 6, 0.4, 0, 0, 7, 0.3, 0.2, 0, 8;
  c.cell = Cell(a);
  Species h;
  h.name = "H";
  h.pseudo = readUpf(folder + "/pbe/H.upf");
  h.form = std::make_shared<FormFactors>(h.pseudo);
  c.species.push_back(h);
  c.atoms = {{0, Vector3d(0.1, 0.2, 0)}, {0, Vector3d(0.3, 0.1, 1.45)}};
  ScfOptions o;
  o.cutoff = 6;
  o.kpoints = monkhorstPack({1, 1, 1}, Vector3d::Zero());
  const PlaneWaveSystem plain(c, o);
  o.dispersion = true;
  const PlaneWaveSystem corrected(c, o);
  const ScfResult p = plain.run({}), q = corrected.run({});
  DispersionDerivatives d;
  const double e = dispersionEnergy(c, Functional::PBE, &d);
  std::printf("H2 molecules in a small cell, D3(BJ) %.8f Hartree\n", e);
  if (!p.converged || !q.converged || p.energy.dispersion != 0) ++failures;
  check("total energy, Hartree", q.energy.total() - p.energy.total() - e, 1e-12);
  check("energy from the bands, Hartree", q.harris - p.harris - e, 1e-12);
  const Forces fp = forces(plain, p), fq = forces(corrected, q);
  std::vector<Vector3d> difference;
  for (std::size_t i = 0; i < c.atoms.size(); ++i) difference.push_back(fq.total[i] - fp.total[i]);
  check("forces, Hartree/bohr", largest(difference, d.forces), 1e-12);
  check("stress, kbar", (stress(corrected, q).total - stress(plain, p).total + d.strain / c.cell.volume).cwiseAbs().maxCoeff() * kHartreeBohr3Kbar, 1e-6);
}

int main(int argc, char** argv) {
  if (argc != 4) return 2;
  try {
    crystals(argv[2]);
    moleculesInABox(argv[3]);
    wholeCalculation(argv[1]);
  } catch (const std::exception& e) {
    std::printf("%s\n", e.what());
    ++failures;
  }
  std::printf("%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}
