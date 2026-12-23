// The stress against central differences of the energy with the cell strained at
// a constant set of plane waves: each term with the bands held fixed, then the
// total with every strained cell converged by itself.  Limit 0.1 kbar.
//   pw_stress_test PSEUDODOJO_DIR [CASE ...]
#include <cmath>
#include <cstdio>
#include <cstring>

#include "ewald.hpp"
#include "stress.hpp"

using namespace pw;
using Eigen::Matrix3d;

static int failures = 0;

struct Case {
  const char* name;
  Matrix3d lattice;                                       // rows, bohr
  std::vector<std::pair<const char*, Vector3d>> atoms;    // fractional
  double cutoff;                                          // Ry
  std::array<int, 3> grid;
  Smearing smearing;
  int bands;
  std::vector<int> directions;                            // of the converged differences: xx yy zz yz xz xy
  double moment = 0;           // start moment of every atom; not 0 = with spin, the total stress alone is compared
};

static const int kA[6] = {0, 1, 2, 1, 0, 0}, kB[6] = {0, 1, 2, 2, 2, 1};
static const char* const kDirection[6] = {"xx", "yy", "zz", "yz", "xz", "xy"};

static Matrix3d symmetric(int d, double size) {
  Matrix3d e = Matrix3d::Zero();
  e(kA[d], kB[d]) += size / 2;
  e(kB[d], kA[d]) += size / 2;
  return e;
}

static Crystal strained(Crystal c, const Matrix3d& e) {
  const Matrix3d m = Matrix3d::Identity() + e;
  c.cell = Cell(c.cell.a * m.transpose());
  for (Atom& a : c.atoms) a.r = m * a.r;
  return c;
}

// Energies of the bands of another run, whose coefficients are taken over.
struct Terms { double kinetic, hartree, xc, local, nonlocal, core, ewald; };
static Terms fixedBands(const PlaneWaveSystem& s, const PlaneWaveSystem& reference, const ScfResult& r) {
  const Cell& cell = s.crystal().cell;
  const double volume = cell.volume, ratio = reference.crystal().cell.volume / volume;
  Terms t{};
  const std::vector<KPoint>& k = s.options().kpoints;
  for (std::size_t i = 0; i < k.size(); ++i) {
    const Hamiltonian h = s.hamiltonian(k[i].f);
    const Eigen::VectorXd w = 2 * k[i].weight * r.occupations[i];
    t.kinetic += h.kineticEnergy(r.psi[i], w);
    t.nonlocal += h.nonlocalEnergy(r.psi[i], w);
  }
  const Eigen::VectorXcd rho = ratio * r.rho;
  const PlaneWaveSystem::Potential p = s.potential(rho);
  t.hartree = p.hartree;
  // xc with the core only spread over the new volume; the rest is the change of its shape.
  t.xc = exchangeCorrelation(s.options().functional, cell, s.fft(), s.density(), ratio * (r.rho + reference.coreDensity())).energy;
  t.core = p.xc - t.xc;
  Eigen::VectorXcd grid = Eigen::VectorXcd::Zero(static_cast<Eigen::Index>(s.fft().size()));
  for (Eigen::Index i = 0; i < rho.size(); ++i) grid[static_cast<Eigen::Index>(s.density().grid[i])] = rho[i];
  s.fft().toReal(grid.data(), &s.density().reach);
  t.local = (p.v - p.vhxc).dot(grid.real()) * volume / static_cast<double>(grid.size());
  std::vector<Vector3d> at;
  std::vector<double> z;
  for (const Atom& a : s.crystal().atoms) { at.push_back(a.r); z.push_back(s.crystal().species[a.species].pseudo.zValence); }
  t.ewald = ewaldEnergy(cell, at, z);
  return t;
}

static void run(const Case& c, const std::string& folder) {
  Crystal crystal;
  crystal.cell = Cell(c.lattice);
  for (const auto& [name, f] : c.atoms) {
    int s = 0;
    while (s < static_cast<int>(crystal.species.size()) && crystal.species[s].name != name) ++s;
    if (s == static_cast<int>(crystal.species.size())) {
      Species sp;
      sp.name = name;
      sp.pseudo = readUpf(folder + "/pbe/" + name + ".upf");
      sp.form = std::make_shared<FormFactors>(sp.pseudo);
      crystal.species.push_back(sp);
    }
    crystal.atoms.push_back({s, crystal.cell.cartesian(f)});
  }
  ScfOptions o;
  o.cutoff = c.cutoff / 2;
  o.kpoints = monkhorstPack(c.grid, Vector3d(0.5, 0.5, 0.5));
  o.smearing = c.smearing;
  o.width = 0.01;
  o.bands = c.bands;
  o.waveCell = crystal.cell;
  o.spin = c.moment != 0;
  if (o.spin) o.startMoments.assign(crystal.species.size(), c.moment);
  const PlaneWaveSystem system(crystal, o);
  const ScfResult r = system.run({});
  const Stress s = stress(system, r);
  const double volume = crystal.cell.volume, step = 1e-3;
  std::printf("%s: pressure %.3f kbar; stress in %.2f s\n", c.name, s.pressure() * kHartreeBohr3Kbar, s.seconds);

  // [term][direction], largest difference
  const char* const names[7] = {"kinetic", "Hartree", "xc", "local", "nonlocal", "core", "Ewald"};
  const Matrix3d* const parts[7] = {&s.kinetic, &s.hartree, &s.xc, &s.local, &s.nonlocal, &s.core, &s.ewald};
  double worst[7] = {}, size[7] = {};
  const double small = 1e-4;   // no noise of an SCF here
  for (int d = 0; d < 6 && !o.spin; ++d) {
    const PlaneWaveSystem up(strained(crystal, symmetric(d, small)), o), down(strained(crystal, symmetric(d, -small)), o);
    const Terms p = fixedBands(up, system, r), m = fixedBands(down, system, r);
    const double diff[7] = {p.kinetic - m.kinetic, p.hartree - m.hartree, p.xc - m.xc, p.local - m.local,
                            p.nonlocal - m.nonlocal, p.core - m.core, p.ewald - m.ewald};
    for (int t = 0; t < 7; ++t) {
      const double got = (*parts[t])(kA[d], kB[d]) * kHartreeBohr3Kbar;
      worst[t] = std::max(worst[t], std::fabs(got + diff[t] / (2 * small * volume) * kHartreeBohr3Kbar));
      size[t] = std::max(size[t], std::fabs(got));
    }
  }
  for (int t = 0; t < 7 && !o.spin; ++t) {
    const bool ok = worst[t] < 0.1;
    failures += !ok;
    std::printf("  %-9s largest %10.2f kbar, against differences with fixed bands %.1e kbar%s\n", names[t], size[t], worst[t], ok ? "" : "  FAIL");
  }
  for (const int d : c.directions) {
    double e[2];
    for (int i = 0; i < 2; ++i) {
      const PlaneWaveSystem moved(strained(crystal, symmetric(d, i ? -step : step)), o);
      const ScfResult q = moved.run({});
      if (!q.converged) ++failures;
      e[i] = q.energy.total();
    }
    const double got = s.total(kA[d], kB[d]) * kHartreeBohr3Kbar, want = -(e[0] - e[1]) / (2 * step * volume) * kHartreeBohr3Kbar;
    const bool ok = std::fabs(got - want) < 0.1;
    failures += !ok;
    std::printf("  %s stress %10.4f, difference of the energy %10.4f kbar (%+.1e)%s\n", kDirection[d], got, want, got - want, ok ? "" : "  FAIL");
  }

  // The correction for a run stopped early must bring the stress closer to the converged one.
  if (!std::strcmp(c.name, "si2")) {
    o.tolerance = 1e-5;
    const PlaneWaveSystem early(crystal, o);
    const Stress f = stress(early, early.run({}));
    const double with = (f.total - s.total).norm() * kHartreeBohr3Kbar, without = (f.total - f.scf - s.total).norm() * kHartreeBohr3Kbar;
    std::printf("  stopped early: error %.2e, without the correction %.2e kbar%s\n", with, without, with < without ? "" : "  FAIL");
    failures += !(with < without);
  }
}

int main(int argc, char** argv) {
  if (argc < 2) { std::fprintf(stderr, "usage: pw_stress_test PSEUDODOJO_DIR [CASE ...]\n"); return 2; }
  Matrix3d fcc, bcc, shear;
  fcc << 0, .5, .5, .5, 0, .5, .5, .5, 0;
  bcc << -.5, .5, .5, .5, -.5, .5, .5, .5, -.5;
  shear << 0.010, 0.015, -0.008, 0.015, -0.012, 0.020, -0.008, 0.020, 0.005;
  const Matrix3d one = Matrix3d::Identity();
  const std::vector<Case> cases = {
      {"si2", 10.33 * fcc * (one + shear), {{"Si", {0, 0, 0}}, {"Si", {0.27, 0.24, 0.255}}}, 36, {2, 2, 2}, Smearing::None, 5, {0, 1, 2, 3, 4, 5}},
      {"nacl", 10.75 * fcc, {{"Na", {0, 0, 0}}, {"Cl", {0.52, 0.49, 0.505}}}, 88, {2, 2, 2}, Smearing::None, 9, {0, 3}},
      {"al4", 7.63 * one, {{"Al", {0.02, 0.01, -0.015}}, {"Al", {0, .5, .5}}, {"Al", {.5, 0, .5}}, {"Al", {.5, .5, 0}}},
       30, {2, 2, 2}, Smearing::Cold, 12, {0, 1, 2, 3, 4, 5}},
      {"fe_spin", 5.42 * (one + shear) * bcc, {{"Fe", {0, 0, 0}}}, 80, {2, 2, 2}, Smearing::Gaussian, 14, {0, 1, 2, 3, 4, 5}, 3},
  };
  for (const Case& c : cases) {
    bool wanted = argc == 2;
    for (int i = 2; i < argc; ++i) wanted = wanted || !std::strcmp(argv[i], c.name);
    if (wanted) run(c, argv[1]);
  }
  std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
  return failures != 0;
}
