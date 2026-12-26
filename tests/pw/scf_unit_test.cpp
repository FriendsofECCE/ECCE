// The parts of the SCF of ecce-pw against closed forms and dense algebra.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

#include "ewald.hpp"
#include "forces.hpp"
#include "scf.hpp"

using namespace pw;

static int failures = 0;
static void check(const char* what, double got, double want, double limit) {
  const bool ok = std::fabs(got - want) <= limit;
  std::printf("%-56s %18.10g  expected %18.10g%s\n", what, got, want, ok ? "" : "  FAIL");
  failures += !ok;
}

static Eigen::Matrix3d rows(std::initializer_list<double> v) {
  Eigen::Matrix3d m;
  std::copy(v.begin(), v.end(), m.data());
  return m.transpose();
}

static void ewald() {
  // Madelung constants: energy per ion pair = -constant / nearest distance.
  const Cell fcc(rows({0, 1, 1, 1, 0, 1, 1, 1, 0})), cube(rows({1, 0, 0, 0, 1, 0, 0, 0, 1}));
  check("Ewald, NaCl", ewaldEnergy(fcc, {{0, 0, 0}, {1, 0, 0}}, {1, -1}), -1.747564594633, 1e-10);
  check("Ewald, CsCl", ewaldEnergy(cube, {{0, 0, 0}, {.5, .5, .5}}, {1, -1}) * std::sqrt(0.75), -1.762674773070, 1e-10);
  const Cell skew(rows({5, 0.4, 0, 1.2, 6, 0.3, -0.7, 2, 7}));
  const std::vector<Vector3d> r{{0.1, 0.2, 0.3}, {2.5, 3, 1}, {-9, 4, 5}};
  const double e = ewaldEnergy(skew, r, {4, 6, 1});
  check("Ewald, charged skew cell, other splitting", ewaldEnergy(skew, r, {4, 6, 1}, 0.3), e, 1e-9);
}

static void fft() {
  const Fft f({12, 15, 10});
  std::mt19937 random(1);
  auto number = [&] { return static_cast<double>(random()) / 4294967296.0 - 0.5; };
  const std::array<int, 3> reach{3, 5, 4};
  std::vector<cplx> a(f.size(), 0), b;
  for (int i = -3; i <= 3; ++i) for (int j = -5; j <= 5; ++j) for (int k = -4; k <= 4; ++k) a[f.index(i, j, k)] = cplx(number(), number());
  b = a;
  std::vector<cplx> whole = a;
  f.toReal(b.data(), &reach);
  f.toReal(whole.data());
  double worst = 0, back = 0;
  for (std::size_t i = 0; i < a.size(); ++i) worst = std::max(worst, std::abs(b[i] - whole[i]));
  f.toReciprocal(b.data(), &reach);
  for (int i = -3; i <= 3; ++i) for (int j = -5; j <= 5; ++j) for (int k = -4; k <= 4; ++k)
    back = std::max(back, std::abs(b[f.index(i, j, k)] - a[f.index(i, j, k)]));
  check("FFT, lines of zeros skipped", worst, 0, 1e-12);
  check("FFT, there and back", back, 0, 1e-13);
}

static void harmonics() {
  const Vector3d p(0.3, -0.7, 0.2), q(1.1, 0.4, -0.9);
  const double x = p.dot(q) / (p.norm() * q.norm());
  const double legendre[] = {1, x, (3 * x * x - 1) / 2, (5 * x * x * x - 3 * x) / 2};
  for (int l = 0; l < 4; ++l) {
    double sum = 0;
    for (int m = 0; m <= 2 * l; ++m) sum += realHarmonic(l, m, p) * realHarmonic(l, m, q);
    check("harmonics, addition theorem", sum, (2 * l + 1) / (4 * kPi) * legendre[l], 1e-13);
  }
}

static void kpoints() {
  auto count = [](std::array<int, 3> n, Vector3d s, double points) {
    const auto k = monkhorstPack(n, s);
    double w = 0;
    for (const KPoint& p : k) w += p.weight;
    check("k-points, number", static_cast<double>(k.size()), points, 0);
    check("k-points, weight", w, 1, 1e-14);
  };
  count({4, 4, 4}, Vector3d::Zero(), 36);                 // (64 + 8 that are their own -k) / 2
  count({4, 4, 4}, Vector3d(.5, .5, .5), 32);
  count({3, 2, 1}, Vector3d(0, .5, 0), 3);
}

static Crystal silicon(const std::string& folder) {
  Crystal c;
  c.cell = Cell(rows({7.1, 0.3, -0.2, 2.9, 6.8, 0.4, 3.3, 2.1, 6.5}));
  Species s;
  s.name = "Si";
  s.pseudo = readUpf(folder + "/pbe/Si.upf");
  s.form = std::make_shared<FormFactors>(s.pseudo);
  c.species.push_back(s);
  c.atoms = {{0, {0.1, 0.3, -0.2}}, {0, {3.4, 2.4, 2.1}}};
  return c;
}

static void functionalDerivative(const Crystal& c) {
  // v(r) is the derivative of the energy as computed on the grid.
  for (Functional f : {Functional::PBE, Functional::LDA_PW, Functional::LDA_PZ}) {
    const Fft grid(fftDimensions(c.cell, 20));
    const PlaneWaves g(c.cell, grid, Vector3d::Zero(), 20);
    const Eigen::Index n = static_cast<Eigen::Index>(g.size());
    Eigen::VectorXcd rho = Eigen::VectorXcd::Zero(n), step = rho;
    auto wave = [&](Eigen::VectorXcd& to, Vector3i i, cplx a) {
      for (Eigen::Index k = 0; k < n; ++k) {
        if (g.index[k] == i) to[k] += a;
        if (g.index[k] == -i) to[k] += std::conj(a);
      }
    };
    rho[0] = 0.05;
    wave(rho, {1, 0, 0}, {0.008, 0.002});
    wave(rho, {1, -2, 1}, {-0.004, 0.003});
    wave(step, {1, 0, 0}, {0.6, 0.1});
    wave(step, {0, 1, 1}, {0.7, -0.2});
    wave(step, {1, -2, 1}, {0.3, 0.4});
    const double h = 1e-5;
    const double numeric = (exchangeCorrelation(f, c.cell, grid, g, rho + h * step).energy -
                            exchangeCorrelation(f, c.cell, grid, g, rho - h * step).energy) / (2 * h);
    Eigen::VectorXcd s = Eigen::VectorXcd::Zero(static_cast<Eigen::Index>(grid.size()));
    for (Eigen::Index k = 0; k < n; ++k) s[static_cast<Eigen::Index>(g.grid[k])] = step[k];
    grid.toReal(s.data());
    const double v = exchangeCorrelation(f, c.cell, grid, g, rho).v.dot(s.real()) * c.cell.volume / static_cast<double>(grid.size());
    check("xc potential against a finite difference", v, numeric, 1e-6 * std::fabs(numeric));
  }
}

static void bands(const Crystal& c) {
  ScfOptions o;
  o.cutoff = 5;
  o.kpoints = monkhorstPack({1, 1, 2}, Vector3d(0, 0, .5));
  const PlaneWaveSystem system(c, o);
  const ScfResult r = system.run(nullptr);
  Hamiltonian h = system.hamiltonian(o.kpoints[0].f);
  h.setPotential(r.potential);
  const Eigen::Index n = h.kinetic().size();
  const Eigen::MatrixXcd dense = h.apply(Eigen::MatrixXcd::Identity(n, n));
  check("H is Hermitian", (dense - dense.adjoint()).cwiseAbs().maxCoeff(), 0, 1e-13);
  const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXcd> es(dense);
  Eigen::MatrixXcd psi = system.startingBands(h, 7);
  Eigen::VectorXd e;
  const DavidsonResult d = davidson(h, 7, 7, 1e-14, 100, psi, e);
  check("Davidson converged", d.converged, 1, 0);
  check("Davidson against dense, 7 bands", (e - es.eigenvalues().head(7)).cwiseAbs().maxCoeff(), 0, 1e-11);
  check("Davidson, bands orthonormal", (psi.adjoint() * psi - Eigen::MatrixXcd::Identity(7, 7)).cwiseAbs().maxCoeff(), 0, 1e-12);
  check("electrons", r.rho[0].real() * c.cell.volume, 8, 1e-10);
  check("SCF, energy from bands", r.harris, r.energy.total(), 1e-9);
}

// The SCF waits until every k-point says "converged": at the finest accuracy that must come
// for any number of bands, also when the last one is cut from a degenerate set or no wave is left over.
static void bandsAlwaysConverge(const Crystal& c) {
  for (const double cutoff : {1.5, 5.0}) for (const bool free : {false, true}) {
    ScfOptions o;
    o.cutoff = cutoff;
    o.kpoints = monkhorstPack({1, 1, 1}, Vector3d::Zero());
    const PlaneWaveSystem system(c, o);
    Hamiltonian h = system.hamiltonian(Vector3d::Zero());
    const ScfResult r = system.run(nullptr);
    const Eigen::VectorXd potential = (free ? 1e-9 : 1.0) * r.potential;   // free: nearly degenerate shells
    h.setPotential(potential);
    const Eigen::Index n = h.kinetic().size();
    int most = 0, never = 0, tried = 0;
    std::mt19937 random(3);
    for (Eigen::Index b = 1; b <= n; b += b < 24 || b + 4 > n ? 1 : 29) for (const bool single : {false, true}) {
      Eigen::MatrixXcd psi(n, b);
      for (Eigen::Index i = 0; i < psi.size(); ++i) psi.data()[i] = cplx(random() / 4294967296.0 - .5, random() / 4294967296.0 - .5);
      Eigen::VectorXd e;
      int calls = 1;   // as the iterations of the SCF: each goes on from the bands before
      while (calls < 6 && !davidson(h, b, b, 1e-14, 40, psi, e, single).converged) ++calls;
      never += calls == 6;
      most = std::max(most, calls);
      ++tried;
    }
    std::printf("cutoff %g Hartree, %d waves, %d cases: at most %d calls of 40 iterations\n", cutoff, static_cast<int>(n), tried, most);
    check(free ? "bands of nearly free electrons converge" : "bands of silicon converge", never, 0, 0);
  }
}

// The functions of x must belong together, and to their stated order.
static void smearing() {
  for (const Smearing s : {Smearing::Gaussian, Smearing::Cold, Smearing::MethfesselPaxton}) {
    double worst = 0, moment = 0;
    const double d = 1e-4;
    for (double x = -5; x <= 5; x += 0.37) {
      // The occupations minimise the energy only if g' = x f'.
      const double df = (occupation(s, x + d) - occupation(s, x - d)) / (2 * d);
      const double dg = (smearingEnergy(s, x + d) - smearingEnergy(s, x - d)) / (2 * d);
      worst = std::max(worst, std::fabs(dg - x * df));
    }
    check("smearing, energy and occupation belong together", worst, 0, 1e-6);
    // The moments of the broadened step below the order vanish, that of the order does not.
    for (int n = 1; n <= smearingOrder(s); ++n) {
      moment = 0;
      for (double x = -9; x <= 9; x += 1e-3)
        moment += std::pow(x, n) * (occupation(s, x + 5e-4) - occupation(s, x - 5e-4));
      if (n < smearingOrder(s)) check("smearing, vanishing moment", moment, 0, 1e-6);
      else check("smearing, order", std::fabs(moment) > 0.1, 1, 0);
    }
    std::vector<Eigen::VectorXd> e{Eigen::Vector3d(-0.2, 0.01, 0.03), Eigen::Vector3d(-0.1, -0.005, 0.2)};
    std::vector<KPoint> k(2);
    k[0].weight = 0.25;
    k[1].weight = 0.75;
    const double mu = fermiLevel(s, 0.02, e, k, 3);
    double n = 0;
    for (int i = 0; i < 2; ++i) for (int b = 0; b < 3; ++b) n += 2 * k[i].weight * occupation(s, (mu - e[i][b]) / 0.02);
    check("Fermi level holds the electrons", n, 3, 1e-10);
    const std::vector<Eigen::VectorXd> gap{Eigen::Vector2d(-0.1, 0.3), Eigen::Vector2d(-0.3, 0.4)};
    check("Fermi level in the middle of a gap", fermiLevel(s, 0.005, gap, k, 2), 0.1, 1e-3);
  }
}

// Forces of a run stopped early, with and without the correction, against a converged run.
static void earlyForces(const Crystal& c) {
  ScfOptions o;
  o.cutoff = 10;
  o.kpoints = monkhorstPack({2, 2, 2}, Vector3d(0.5, 0.5, 0.5));
  const PlaneWaveSystem full(c, o);
  const Forces exact = forces(full, full.run({}));
  o.tolerance = 1e-5;
  const PlaneWaveSystem early(c, o);
  const Forces f = forces(early, early.run({}));
  double with = 0, without = 0;
  for (std::size_t a = 0; a < c.atoms.size(); ++a) {
    with = std::max(with, (f.total[a] - exact.total[a]).norm());
    without = std::max(without, (f.total[a] - f.scf[a] - exact.total[a]).norm());
  }
  std::printf("forces of a run stopped early: error %.2e, without the correction %.2e\n", with, without);
  check("correction halves the error at least", with < 0.5 * without, 1, 0);
}

// Bands with little charge count too: none of it may be left out of the density.
static void electronsOfAMetal(const std::string& folder) {
  Crystal c;
  const double a = 5.87;
  c.cell = Cell(rows({a, 0, 0, -a / 2, a * std::sqrt(3) / 2, 0, 0, 0, 1.6 * a}));
  Species s;
  s.name = "Mg";
  s.pseudo = readUpf(folder + "/pbe/Mg.upf");
  s.form = std::make_shared<FormFactors>(s.pseudo);
  c.species.push_back(s);
  c.atoms = {{0, c.cell.cartesian({1 / 3., 2 / 3., .25})}, {0, c.cell.cartesian({2 / 3., 1 / 3., .75})}};
  ScfOptions o;
  o.cutoff = 10;
  o.smearing = Smearing::Cold;
  o.width = 0.02;
  o.kpoints = monkhorstPack({4, 4, 2}, Vector3d(0, 0, 0.5));
  const PlaneWaveSystem system(c, o);
  check("electrons in the density of a metal", system.run({}).rho[0].real() * c.cell.volume, c.electrons(), 1e-11);
}

int main(int argc, char** argv) {
  if (argc != 2) { std::fprintf(stderr, "usage: pw_scf_unit_test PSEUDODOJO_DIR\n"); return 2; }
  ewald();
  fft();
  harmonics();
  kpoints();
  smearing();
  electronsOfAMetal(argv[1]);
  const Crystal c = silicon(argv[1]);
  functionalDerivative(c);
  bands(c);
  bandsAlwaysConverge(c);
  earlyForces(c);
  std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
  return failures != 0;
}
