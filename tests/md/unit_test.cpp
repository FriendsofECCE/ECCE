// ecce-md library: every force and virial against finite differences of the
// energy, the lattice sums against known constants, the cell list against all
// pairs, thermostat and barostat against the exact distributions of an ideal
// gas.
#include <algorithm>
#include <cstdio>
#include <random>

#include "ensemble.hpp"
#include "ewald.hpp"
#include "integrate.hpp"
#include "units.hpp"

using namespace md;

static int failures = 0;
static void check(const char* what, double error, double limit) {
  const bool ok = error <= limit;           // false for NaN
  std::printf("%-4s %-58s %.2e (limit %.0e)\n", ok ? "ok" : "FAIL", what, error, limit);
  if (!ok) ++failures;
}

// Two charged types and one neutral on a jittered lattice.
static System mixture(bool periodic, int n = 5) {
  System s;
  s.types = {{"A", 20, 0.8, 0.25, 0.6}, {"B", 35, -0.8, 0.36, 0.4}, {"N", 40, 0.0, 0.30, 0.9}};
  s.periodic = periodic;
  const Vec3 a{0.36, 0.38, 0.41};
  if (periodic) s.box = {n * a.x, n * a.y, n * a.z};
  std::mt19937_64 rng(7);
  auto u = [&] { return (static_cast<double>(rng() >> 11) * 0x1.0p-53 - 0.5) * 0.1; };
  int c = 0;
  for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) for (int k = 0; k < n; ++k) {
    const int t = c % 5 == 4 ? 2 : (c % 5) % 2;
    ++c;
    const double dx = u(), dy = u(), dz = u();
    s.add_atom(t, {i * a.x + dx, j * a.y + dy, k * a.z + dz});
  }
  return s;
}

static double energy(System s, const ForceOptions& o) { ForceField ff(s, o); return ff.compute(s).e.total(); }

static double force_error(const System& s0, const ForceOptions& o) {
  System s = s0;
  ForceField ff(s, o);
  const std::vector<Vec3> f = ff.compute(s).f;
  double rms = 0, worst = 0;
  for (auto& a : f) rms += dot(a, a);
  rms = std::sqrt(rms / (3.0 * static_cast<double>(f.size())));
  const double h = 1e-5;
  for (size_t i = 0; i < s.size(); i += 6)
    for (int k = 0; k < 3; ++k) {
      // Fourth order, so that the step's own error stays below the limit.
      double e[4];
      const double at[4] = {-2 * h, -h, h, 2 * h};
      for (int m = 0; m < 4; ++m) { System t = s; t.x[i][k] += at[m]; e[m] = energy(t, o); }
      const double fd = -(e[0] - 8 * e[1] + 8 * e[2] - e[3]) / (12 * h);
      worst = std::max(worst, std::fabs(fd - f[i][k]) / rms);
    }
  return worst;
}

// Virial per axis = -dU/d ln(L_axis) when the atoms move with the box.
static double virial_error(const System& s0, const ForceOptions& o) {
  System s = s0;
  ForceField ff(s, o);
  const Vec3 w = ff.compute(s).virial;
  double worst = 0, size = std::sqrt(dot(w, w));
  const double h = 1e-5;
  for (int k = 0; k < 3; ++k) {
    double e[2];
    for (int m = 0; m < 2; ++m) {
      System t = s;
      const double c = 1 + (m ? h : -h);
      t.box[k] *= c;
      for (auto& x : t.x) x[k] *= c;
      e[m] = energy(t, o);
    }
    worst = std::max(worst, std::fabs(-(e[1] - e[0]) / (2 * h) - w[k]) / size);
  }
  return worst;
}

static void forces_and_virial() {
  ForceOptions o;
  o.cutoff = 0.85;
  const System s = mixture(true);
  check("forces, box, LJ shifted + Ewald", force_error(s, o), 1e-6);
  // Scaling the box moves pairs across the cutoff, where the energy jumps by
  // what the Ewald sum neglects; hence the tight accuracy.
  ForceOptions v = o;
  v.ewald_accuracy = 1e-11;
  check("virial, box, LJ shifted + Ewald", virial_error(s, v), 1e-6);
  o.mixing = Mixing::Geometric;
  o.pairs = {{0, 1, 0.31, 0.7}};
  check("forces, geometric mixing and one pair of its own", force_error(s, o), 1e-6);
  ForceOptions d;
  d.cutoff = 0;
  check("forces, no box, all pairs", force_error(mixture(false), d), 1e-6);
  d.cutoff = 0.7;
  check("forces, no box, LJ cutoff and direct Coulomb", force_error(mixture(false), d), 1e-6);
}

static void lattice_sums() {
  // NaCl: E = -N_pairs * C * M / d.
  System s;
  s.types = {{"Na", 23, 1, 0, 0}, {"Cl", 35.5, -1, 0, 0}};
  s.periodic = true;
  const double d = 0.282;
  s.box = {4 * d, 4 * d, 4 * d};
  for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) for (int k = 0; k < 4; ++k)
    s.add_atom((i + j + k) % 2, {i * d, j * d, k * d});
  ForceOptions o;
  o.cutoff = 0.56;
  o.ewald_accuracy = 1e-12;
  const double m = -energy(s, o) * d / (32 * kCoulomb);
  std::printf("     Madelung constant of NaCl %.10f\n", m);
  check("Madelung constant 1.7475645946", std::fabs(m - 1.7475645946331822), 1e-9);
  o.ewald_accuracy = 1e-5;
  check("the same at the default accuracy", std::fabs(-energy(s, o) * d / (32 * kCoulomb) - 1.7475645946331822), 1e-4);
  // Coulomb energy ~ 1/L, so the virial is the energy itself.
  o.ewald_accuracy = 1e-12;
  ForceField ff(s, o);
  const ForceResult r = ff.compute(s);
  check("Coulomb virial equals the energy", std::fabs((r.virial.x + r.virial.y + r.virial.z) / r.e.coulomb - 1), 1e-8);

  // One charge in its neutralising background (simple cubic Wigner lattice).
  System w;
  w.types = {{"X", 1, 1, 0, 0}};
  w.periodic = true;
  w.box = {2, 2, 2};
  w.add_atom(0, {0.3, 0.4, 0.5});
  o.cutoff = 1.0;
  check("charged cell: simple cubic lattice in a background",
        std::fabs(energy(w, o) / (-0.5 * kCoulomb * 2.837297479 / 2) - 1), 1e-8);
}

static void ewald_split() {
  // More atoms, so that the longest cutoff still fits the box.
  const System s = mixture(true, 7);
  double e[3];
  const double rc[3] = {0.7, 0.95, 1.25};
  for (int k = 0; k < 3; ++k) {
    ForceOptions o;
    o.cutoff = rc[k];
    o.ewald_accuracy = 1e-9;
    System t = s;
    ForceField ff(t, o);
    e[k] = ff.compute(t).e.coulomb;
  }
  const double spread = std::max(std::fabs(e[1] - e[0]), std::fabs(e[2] - e[0]));
  check("Coulomb energy independent of the cutoff", spread / std::fabs(e[0]), 1e-7);

  // alpha at the default accuracy and at 1e-12, cutoff 1 nm
  for (double alpha : {3.4, 5.3}) {
    const ErfTable t(alpha, 1.0);
    double worst = 0, slope = 0;
    for (int i = 500; i < 5000; ++i) {
      const double r = i / 5000.0, exact = std::erf(alpha * r) / r;
      double g, dg;
      t.eval(r * r, g, dg);
      worst = std::max(worst, std::fabs(g - exact) / alpha);
      const double d = (2 * alpha / std::sqrt(kPi) * std::exp(-alpha * alpha * r * r) - exact) / (2 * r * r);
      slope = std::max(slope, std::fabs(dg - d) / (alpha * alpha * alpha));
    }
    check("table of erf(alpha r)/r", worst, 1e-11);
    check("its derivative", slope, 1e-8);
  }
}

static void cell_list() {
  for (int periodic = 0; periodic < 2; ++periodic) {
    System s = mixture(periodic != 0, 11);
    for (size_t i = 0; i < s.size(); i += 7) s.x[i].x += 3 * s.box.x;   // far outside the box
    NeighborList list(0.7, 0.1);
    list.update(s);
    const MinimumImage mi(s);
    long want = 0, wrong = 0;
    std::vector<std::vector<char>> in(s.size(), std::vector<char>(s.size(), 0));
    for (size_t i = 0; i < s.size(); ++i) for (int j : list.of(i)) {
      if (in[i][j] || in[j][i]) ++wrong;     // a pair counted twice
      in[i][j] = 1;
    }
    for (size_t i = 0; i < s.size(); ++i) for (size_t j = 0; j < i; ++j) {
      const Vec3 d = mi(s.x[i], s.x[j]);
      const bool near = dot(d, d) < 0.8 * 0.8;
      want += near;
      wrong += near != (in[i][j] || in[j][i]);
    }
    std::printf("     %ld pairs of %zu atoms\n", want, s.size());
    check(periodic ? "cell list = all pairs, box" : "cell list = all pairs, no box", static_cast<double>(wrong), 0);
  }
}

static void dynamics() {
  System s = mixture(true);
  s.draw_velocities(150, 11);
  check("drawn velocities have the temperature", std::fabs(s.temperature() - 150), 1e-10);
  ForceResult none;
  const double ideal = (static_cast<double>(s.size()) - 1) * kBoltzmann * 150 / s.volume() * kBarPerPressure;
  check("ideal-gas pressure without a virial", std::fabs(pressure(s, none) / ideal - 1), 1e-12);
  ForceOptions o;
  o.cutoff = 0.85;
  ForceField ff(s, o);
  ff.compute(s);
  VelocityVerlet vv(0.001);
  double scale = 0;
  for (size_t i = 0; i < s.size(); ++i) scale += s.mass[i] * std::sqrt(dot(s.v[i], s.v[i]));
  for (int k = 0; k < 1000; ++k) vv.step(s, ff);
  const Vec3 p = s.momentum();
  // Structure-factor Ewald forces add to zero exactly, unlike a mesh's.
  check("momentum after 1000 steps, relative", std::sqrt(dot(p, p)) / scale, 1e-12);
  // Velocity Verlet is reversible: 200 steps there and back.
  const System turn = s;
  for (int k = 0; k < 200; ++k) vv.step(s, ff);
  for (auto& v : s.v) v = -1.0 * v;
  for (int k = 0; k < 200; ++k) vv.step(s, ff);
  double off = 0;
  for (size_t i = 0; i < s.size(); ++i) {
    const Vec3 d = s.unwrapped(i) - turn.unwrapped(i);
    off = std::max(off, std::sqrt(dot(d, d)));
  }
  check("back at the start after reversing the velocities, nm", off, 1e-8);
}

// Mean of a series against its exact value, in standard errors from 50 blocks.
static void check_mean(const char* what, const std::vector<double>& x, double exact) {
  const size_t nb = 50, len = x.size() / nb;
  double sum = 0, sq = 0;
  for (size_t b = 0; b < nb; ++b) {
    double m = 0;
    for (size_t i = b * len; i < (b + 1) * len; ++i) m += x[i];
    m /= static_cast<double>(len);
    sum += m;
    sq += m * m;
  }
  const double mean = sum / nb, err = std::sqrt((sq / nb - mean * mean) / (nb - 1));
  std::printf("     %s: %.5g +- %.2g, exact %.5g\n", what, mean, err, exact);
  check("  deviation in standard errors", std::fabs(mean - exact) / err, 4);
}

// Without forces both distributions are known: the kinetic energy is a gamma
// variate of shape dof/2, the volume (momentum of the whole gas zero) one of
// shape N.
static void ideal_gas() {
  const double temperature = 200, kt = kBoltzmann * temperature;
  for (int n : {3, 32}) {
    System s;
    s.types = {{"X", 10, 0, 0, 0}, {"Y", 40, 0, 0, 0}};
    s.periodic = true;
    s.box = {3, 3, 3};
    for (int i = 0; i < n; ++i) s.add_atom(i % 2, {0.09 * i, 0.05 * i, 0.07 * i});
    s.draw_velocities(20, 5);      // far too cold
    ForceOptions o;
    o.cutoff = 0.1;
    ForceField ff(s, o);
    ff.compute(s);
    const bool npt = n == 32;
    EnsembleOptions e;
    e.kind = npt ? Ensemble::NPT : Ensemble::NVT;
    e.temperature = temperature;
    e.pressure = n * kt / 27 * kBarPerPressure;    // so that the mean volume is 27
    e.compressibility = 1 / e.pressure;
    e.thermostat_tau = 0.02;
    e.barostat_tau = 0.1;
    e.barostat_every = 1;
    EnsembleVerlet run(0.002, e, 17, 0, 0);
    const double start = s.kinetic();
    std::vector<double> k, k2, v, v2, pv;
    double worst = 0;
    const int steps = 400000, equil = 2000;
    const double nf = s.dof(), k0 = 0.5 * nf * kt;
    for (int i = 0; i < steps + equil; ++i) {
      run.step(s, ff);
      if (i < equil) continue;
      const double d = s.kinetic() / k0 - 1, dv = s.volume() / 27 - 1;
      k.push_back(s.kinetic() / k0);
      k2.push_back(d * d);
      v.push_back(s.volume() / 27);
      v2.push_back(dv * dv);
      pv.push_back((pressure(s, ff.last()) - e.pressure) / kBarPerPressure * s.volume() / kt);
      worst = std::max(worst, std::fabs(s.kinetic() - run.exchanged() - start) / k0);
    }
    check_mean(npt ? "npt, kinetic energy / (dof kT/2)" : "nvt, kinetic energy / (dof kT/2)", k, 1);
    check_mean("  its variance", k2, 2 / nf);
    if (npt) {
      check_mean("volume / (N kT/P)", v, 1);
      check_mean("  its variance", v2, 1.0 / n);
      check_mean("(P - P0) V / kT", pv, -1);
    } else {
      check("nvt without forces: conserved quantity", worst, 1e-9);
    }
  }
}

int main() {
  forces_and_virial();
  lattice_sums();
  ewald_split();
  cell_list();
  dynamics();
  ideal_gas();
  std::printf("%d failure(s)\n", failures);
  return failures != 0;
}
