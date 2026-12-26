// D3(BJ) of ECCE-ML.
//   ml_dispersion_test tests/pw/d3bj_qe.txt tests/qm/d3bj_orca.txt data/d3bj_r2scan_orca.txt
// 1. Crystals: energy, forces and stress with ECCE-PW's cutoffs are those of
//    Quantum ESPRESSO; what the cutoffs of ECCE-ML change is small.
// 2. Molecules: the energies of ORCA, which are also ECCE-QM's reference.
// 3. Forces and stress against central differences of the energy.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "../dispersion.hpp"
#include "../published.hpp"
#include "d3_core.hpp"

using namespace eccml;

static const double kHartree = 27.211386245988, kBohr = 0.529177210903;
static int failures = 0;
static void check(const std::string& what, double difference, double limit) {
  const bool ok = std::fabs(difference) <= limit;
  failures += !ok;
  std::printf("  %-52s %.1e (limit %.0e)%s\n", what.c_str(), std::fabs(difference), limit, ok ? "" : "  FAIL");
}

struct Case {
  std::string name, method;
  Structure s;
  double energy = 0;   // as in the file
};

static std::vector<Case> read(const char* path, bool crystals, double unit) {
  std::ifstream in(path);
  std::vector<Case> all;
  int row = 0;
  for (std::string line; std::getline(in, line);) {
    std::istringstream l(line);
    std::string key, element;
    if (!(l >> key) || key[0] == '#') continue;
    if (key == "case") {
      all.emplace_back();
      l >> all.back().name >> all.back().method;
      if (crystals) all.back().s.periodic = {{true, true, true}};
      row = 0;
      continue;
    }
    if (all.empty()) continue;
    Structure& s = all.back().s;
    if (key == "lattice") {
      for (double& c : s.cell[row]) l >> c;
      ++row;
    } else if (key == "atom") {
      std::array<double, 3> v{}, r{};
      l >> element >> v[0] >> v[1] >> v[2];
      for (int c = 0; c < 3; ++c)
        r[c] = crystals ? v[0] * s.cell[0][c] + v[1] * s.cell[1][c] + v[2] * s.cell[2][c] : v[c] * unit;
      s.z.push_back(atomicNumber(element));
      s.x.push_back(r);
    } else if (key == "energy") {
      l >> all.back().energy;
    }
  }
  if (all.empty()) check(std::string("cases in ") + path, 1, 0);
  return all;
}

static Structure strained(Structure s, int i, int c, double h) {   // x -> (1 + e) x
  for (auto& r : s.x) r[i] += h * r[c];
  for (auto& a : s.cell) a[i] += h * a[c];
  return s;
}

static Result with(const Dispersion& d, const Structure& s) {
  Result r;
  r.forces.assign(s.z.size(), {{0, 0, 0}});
  d.add(s, r);
  return r;
}

static void derivatives(const std::string& name, const std::string& functional, const Structure& s) {
  const Dispersion d(functional, s.z);
  const Result r = with(d, s);
  check(name + ": the energy alone", r.energy - d.energy(s), 1e-12);
  double worst = 0;
  const double h = 1e-3;
  for (size_t a = 0; a < s.x.size(); ++a)
    for (int c = 0; c < 3; ++c) {
      Structure p = s, m = s;
      p.x[a][c] += h;
      m.x[a][c] -= h;
      worst = std::max(worst, std::fabs(r.forces[a][c] + (d.energy(p) - d.energy(m)) / (2 * h)));
    }
  check(name + ": forces, eV/A", worst, 1e-6);
  if (!s.periodic[0]) return;
  const auto& q = s.cell;
  const double volume = std::fabs(q[0][0] * (q[1][1] * q[2][2] - q[1][2] * q[2][1]) - q[0][1] * (q[1][0] * q[2][2] - q[1][2] * q[2][0]) +
                                  q[0][2] * (q[1][0] * q[2][1] - q[1][1] * q[2][0]));
  worst = 0;
  const double e = 2e-4;
  for (int i = 0; i < 3; ++i)
    for (int c = 0; c < 3; ++c)
      worst = std::max(worst, std::fabs(r.stress[i][c] - (d.energy(strained(s, i, c, e)) - d.energy(strained(s, i, c, -e))) / (2 * e * volume)));
  check(name + ": stress, eV/A^3", worst, 1e-6);
}

int main(int argc, char** argv) {
  if (argc != 4) return 2;
  std::printf("Crystals: Quantum ESPRESSO, and ECCE-PW's D3\n");
  for (const Case& k : read(argv[1], true, 1)) {
    const Result r = with(Dispersion("pbe", k.s.z), k.s);
    d3::Params p;
    d3::bj_params("pbe", p);
    d3::Lattice l{};
    std::vector<double> x;
    for (const auto& a : k.s.x) for (double c : a) x.push_back(c / kBohr);
    for (int i = 0; i < 3; ++i) for (int c = 0; c < 3; ++c) l.a[i][c] = k.s.cell[i][c] / kBohr;
    const double pw = d3::bj_energy(k.s.z, x, p, &l) * kHartree;   // the call of src/pw/dispersion.cpp
    check(k.name + ": ECCE-PW against QE, eV", pw - k.energy * kHartree / 2, 1e-5);
    l.pair_cutoff = l.cn_cutoff = 42;
    l.switch_width = 4;
    check(k.name + ": ECCE-ML, that D3 with a smooth cutoff, eV", r.energy - d3::bj_energy(k.s.z, x, p, &l) * kHartree, 1e-10);
    l.pair_cutoff = l.cn_cutoff = 40;
    l.switch_width = 0;
    check(k.name + ": smooth instead of sharp cutoff, eV per atom", (r.energy - d3::bj_energy(k.s.z, x, p, &l) * kHartree) / double(k.s.z.size()), 5e-5);
    check(k.name + ": cutoff 40 instead of 95 bohr, eV per atom", (r.energy - pw) / double(k.s.z.size()), 1e-3);
  }
  std::printf("Molecules: ORCA\n");
  int molecules = 0;
  for (int file = 2; file < 4; ++file) for (const Case& k : read(argv[file], false, 1)) {
    if (k.method != "pbe" && k.method != "r2scan") continue;
    ++molecules;
    check(k.name + " " + k.method + ", Hartree", Dispersion(k.method, k.s.z).energy(k.s) / kHartree - k.energy, file == 2 ? 2e-8 : 2e-7);
  }
  check("molecules read", molecules - 8, 0);
  std::printf("Derivatives\n");
  for (const Case& k : read(argv[1], true, 1)) derivatives(k.name, k.name == "skew" ? "r2scan" : "pbe", k.s);
  for (const Case& k : read(argv[2], false, 1))
    if (k.method == "pbe") derivatives(k.name, "pbe", k.s);
  std::printf("What is refused\n");
  for (int bad = 0; bad < 2; ++bad) {
    bool threw = false;
    try { Dispersion(bad ? "pbe" : "b3lyp", {bad ? 118 : 6}); } catch (const std::exception&) { threw = true; }
    check(bad ? "an element without data" : "another functional", threw ? 0 : 1, 0);
  }
  std::printf("%d failures\n", failures);
  return failures != 0;
}
