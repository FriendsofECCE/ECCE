// ecce-md library: every force and virial against finite differences of the
// energy, the lattice sums against known constants, the cell list against all
// pairs, thermostat and barostat against the exact distributions of an ideal
// gas; for molecules also the exclusions, the constraints and the molecular
// pressure.
#include <algorithm>
#include <cstdio>
#include <random>
#include <sstream>

#include "constraints.hpp"
#include "ensemble.hpp"
#include "ewald.hpp"
#include "input.hpp"
#include "integrate.hpp"
#include "output.hpp"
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
  for (size_t i = 0; i < s.size(); i += 7)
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

static Input read(const std::string& text) {
  std::istringstream is(text);
  return parse_input(is);
}

// Every kind of term at once; the chain's ends interact (1-4).
static const char* kMixed =
    "box 1.35 1.4 1.45\ncutoff 0.6\nmodel spce\ntypes\nP 12 0.3 0.30 0.3\nQ 14 -0.5 0.28 0.4\nend\n"
    "molecule chain\natom P 0 0 0\natom Q 0.12 0 0\natom P 0.17 0.11 0\natom Q 0.29 0.12 0.03\n"
    "bond 1 2 0.12 9e4\nbond 2 3 0.121 rigid\nbond 3 4 0.125 7e4\nangle 1 2 3 112 400\nangle 2 3 4 109 350\nend\n"
    "fill water 40\nfill chain 8\nfill Q 2\n";

static double farthest_from_rigid(const System& s) {
  double worst = 0;
  for (auto& m : s.molecules)
    if (m.kind >= 0)
      for (auto& c : s.kinds[m.kind].constraints) {
        const Vec3 r = s.inside(m.first + c.a, m.first + c.b);
        worst = std::max(worst, std::fabs(std::sqrt(dot(r, r)) / c.d - 1));
      }
  return worst;
}

static void molecules() {
  Input in = read(kMixed);
  System& s = in.system;
  {
    ForceField ff(s, in.force);
    MinimizeOptions m;
    m.fmax = 3000;                 // only the worst overlaps
    const MinimizeResult r = minimize(s, ff, m, [](int, double) {});
    check("minimiser with rigid molecules converged", !r.converged, 0);
    check("  their lengths afterwards, relative", farthest_from_rigid(s), 1e-12);
  }
  check("forces, molecules in a box", force_error(s, in.force), 1e-6);
  ForceOptions tight = in.force;
  tight.ewald_accuracy = 1e-11;
  check("virial, molecules in a box", virial_error(s, tight), 1e-6);

  // The molecular pressure is -dE/dV with only the centres moving.
  {
    ForceField ff(s, tight);
    ff.compute(s);
    const Vec3 w = (s.volume() / kBarPerPressure) * pressure_diagonal(s, ff.last());
    double worst = 0;
    const double h = 1e-5;
    for (int k = 0; k < 3; ++k) {
      double e[2];
      for (int q = 0; q < 2; ++q) {
        System t = s;
        const double c = q ? h : -h;
        for (auto& m : s.molecules) {
          const double at = s.unwrapped(m.first)[k] + s.centre(m)[k];
          for (int i = m.first; i < m.first + m.count; ++i) {
            t.x[i][k] = s.unwrapped(i)[k] + c * at;
            t.image[i].k[k] = 0;
          }
        }
        t.box[k] *= 1 + c;
        e[q] = energy(t, tight);
      }
      worst = std::max(worst, std::fabs(-(e[1] - e[0]) / (2 * h) - w[k]) / std::sqrt(dot(w, w)));
    }
    check("molecular pressure against the energy", worst, 1e-6);

    // The same atoms, each folded into the box on its own.
    System t = s, u = s;
    for (auto& x : t.x) x += Vec3{0.14, 0.15, 0.16};
    t.wrap();
    u.clear_atoms();
    int broken = 0;
    for (auto& m : t.molecules) {
      const std::vector<Vec3> p(t.x.begin() + m.first, t.x.begin() + m.first + m.count);
      for (int i = 0; i < m.count; ++i)
        for (int k = 0; k < 3; ++k) if (t.image[m.first + i].k[k] != t.image[m.first].k[k]) { ++broken; i = m.count; break; }
      if (m.kind < 0) u.add_atom(t.type[m.first], p[0]);
      else u.add_molecule(m.kind, p, std::vector<Vec3>(p.size()));
    }
    std::printf("     %d molecules cut by the box edge\n", broken);
    check("  there are some", broken < 5, 0);
    // A frame of the trajectory: x + n * box is the path of every atom (#1485).
    std::ostringstream frame;
    write_frame(frame, t, "frame", 0, 6);
    std::istringstream rows(frame.str());
    std::string row;
    std::getline(rows, row);
    std::getline(rows, row);
    double off = 0;
    for (size_t i = 0; i < t.size() && std::getline(rows, row); ++i) {
      double p[6];
      long n[3];
      if (std::sscanf(row.c_str() + 20, "%lf %lf %lf %lf %lf %lf %ld %ld %ld", p, p + 1, p + 2, p + 3, p + 4, p + 5, n, n + 1, n + 2) != 9) off = 1;
      else for (int k = 0; k < 3; ++k) off = std::max(off, std::fabs(p[k] + n[k] * t.box[k] - t.unwrapped(i)[k]));
    }
    check("a saved frame gives the path back", off, 1e-6);
    ForceField fu(u, tight);
    fu.compute(u);
    check("  energy from the folded atoms", std::fabs(fu.last().e.total() / ff.last().e.total() - 1), 1e-12);
    check("  and pressure", std::fabs(pressure(u, fu.last()) / pressure(s, ff.last()) - 1), 1e-11);
  }

  // Without a box: excluded pairs out of the direct sum.
  Input one = read("types\nP 12 0.3 0.30 0.3\nQ 14 -0.5 0.28 0.4\nend\nmolecule chain\natom P 0 0 0\natom Q 0.12 0 0\n"
                   "atom P 0.17 0.11 0\natom Q 0.29 0.12 0.03\nbond 1 2 0.12 9e4\nbond 2 3 0.121 5e4\nbond 3 4 0.125 7e4\nend\n"
                   "atoms chain\nP 0 0 0\nQ 0.12 0 0\nP 0.17 0.11 0\nQ 0.29 0.12 0.03\nend\n");
  ForceField ff(one.system, one.force);
  const Vec3 d{0.29, 0.12, 0.03};
  const double r = std::sqrt(dot(d, d)), s6 = std::pow(0.29 / r, 6);
  ff.compute(one.system);
  check("no box: Coulomb of the 1-4 pair only", std::fabs(ff.last().e.coulomb / (kCoulomb * -0.15 / r) - 1), 1e-12);
  check("no box: and Lennard-Jones", std::fabs(ff.last().e.lj / (4 * std::sqrt(0.12) * (s6 * s6 - s6)) - 1), 1e-12);
  check("forces, no box, one molecule", force_error(one.system, one.force), 1e-6);

  // A rigid body turning freely: the constraint forces are the centripetal
  // ones, sum r.g = -2 E_rot.
  Input w = read("model spce\natoms water\nOW 0 0 0\nHW 0.0816 0 0.0577\nHW -0.0816 0 0.0577\nend\n");
  System& f = w.system;
  f.v = {{0, 0.1, 0}, {0.3, 0.7, 0.2}, {-0.4, 0.2, 0.9}};
  constrain_velocities(f);
  f.remove_momentum();
  const Vec3 g = constraint_virial(f, std::vector<Vec3>(3));
  check("constraint virial of a free rotor", std::fabs((g.x + g.y + g.z) / (2 * f.kinetic()) + 1), 1e-12);
  check("  degrees of freedom", std::abs(f.dof() - 3), 0);

  // Dynamics: lengths and velocities along them, momentum, and back again.
  s.draw_velocities(300, 3);
  // Constraint forces and turning cancel the forces inside a rigid molecule.
  {
    Input liquid = read("box 1.5\ncutoff 0.7\nmodel spce\nfill water 100\n");
    System& q = liquid.system;
    q.draw_velocities(300, 4);
    ForceField fq(q, liquid.force);
    fq.compute(q);
    check("rigid molecules: pressure over atoms = over centres",
          std::fabs(atomic_pressure(q, fq.last()) / pressure(q, fq.last()) - 1), 1e-10);
  }
  const double t0 = s.temperature();
  check("drawn velocities have the temperature", std::fabs(t0 - 300), 1e-9);
  in.force.lj = LJCutoff::Shift;
  ForceField fd(s, in.force);
  fd.compute(s);
  VelocityVerlet vv(0.0005);
  for (int k = 0; k < 400; ++k) vv.step(s, fd);
  const System turn = s;
  for (int k = 0; k < 100; ++k) vv.step(s, fd);
  for (auto& v : s.v) v = -1.0 * v;
  for (int k = 0; k < 100; ++k) vv.step(s, fd);
  double off = 0;
  for (size_t i = 0; i < s.size(); ++i) {
    const Vec3 e = s.unwrapped(i) - turn.unwrapped(i);
    off = std::max(off, std::sqrt(dot(e, e)));
  }
  check("rigid lengths after 600 steps, relative", farthest_from_rigid(s), 1e-12);
  check("back after reversing the velocities, nm", off, 1e-8);
  System still = s;
  constrain_velocities(still);
  double along = 0;
  for (size_t i = 0; i < s.size(); ++i) { const Vec3 e = still.v[i] - s.v[i]; along = std::max(along, std::sqrt(dot(e, e))); }
  check("velocities along rigid lengths, nm/ps", along, 1e-12);
}

// Drawn velocities: every degree of freedom has its kT/2, the turning of a
// rigid molecule too.
static void drawn() {
  System s = read("box 3\nmodel spce\nfill water 20\n").system;
  std::vector<double> t;
  for (int k = 0; k < 4000; ++k) {
    s.draw_velocities(300, 1000 + k);
    const Vec3 c = s.centre_kinetic_diagonal();
    const double inside = 2 * s.kinetic() - (c.x + c.y + c.z);
    t.push_back(inside / (60 * kBoltzmann * 300));
  }
  check_mean("drawn, rotation / (3 N kT/2)", t, 1);
}

// Rigid molecules without interactions under the barostat: the volume follows
// the number of molecules, not of atoms.  Nothing exchanges energy between
// turning and flying here, so velocities are drawn anew now and then.
static void rigid_gas() {
  const double kt = kBoltzmann * 200;
  const int n = 24;
  System s = read("box 3\nmodel spce\ntypes\nO 16 0 0 0\nH 1 0 0 0\nend\nmolecule w\natom O 0 0 0\natom H 0.1 0 0\natom H 0 0.1 0\n"
                  "bond 1 2 0.1 rigid\nbond 1 3 0.1 rigid\nangle 2 1 3 90 rigid\nend\nfill w 24\n").system;
  s.draw_velocities(200, 5);
  ForceOptions o;
  o.cutoff = 0.1;
  ForceField ff(s, o);
  ff.compute(s);
  EnsembleOptions e;
  e.kind = Ensemble::NPT;
  e.temperature = 200;
  e.pressure = n * kt / 27 * kBarPerPressure;
  e.compressibility = 1 / e.pressure;
  e.thermostat_tau = 0.02;
  e.barostat_tau = 0.1;
  e.barostat_every = 1;
  EnsembleVerlet run(0.002, e, 23, 0, 0);
  StepRandom rng(77, 0, 9);
  std::vector<double> v, v2, pm, pa;
  const double kbar = e.pressure;
  for (int i = 0; i < 202000; ++i) {
    if (i % 25 == 0) {
      for (size_t a = 0; a < s.size(); ++a)
        for (int k = 0; k < 3; ++k) s.v[a][k] = std::sqrt(kt / s.mass[a]) * rng.normal();
      constrain_velocities(s);
      s.remove_momentum();
    }
    run.step(s, ff);
    if (i < 2000) continue;
    const double q = s.volume() / 27;
    v.push_back(q);
    v2.push_back((q - 1) * (q - 1));
    pm.push_back((pressure(s, ff.last()) - kbar) / kBarPerPressure * s.volume() / kt);
    pa.push_back((atomic_pressure(s, ff.last()) - kbar) / kBarPerPressure * s.volume() / kt);
  }
  check_mean("rigid gas, volume / (N kT/P)", v, 1);
  check_mean("  its variance", v2, 1.0 / n);
  check_mean("(P - P0) V / kT, centres", pm, -1);
  check_mean("(P - P0) V / kT, atoms and constraint forces", pa, -1);
  check("rigid gas: lengths, relative", farthest_from_rigid(s), 1e-12);
}

int main() {
  forces_and_virial();
  lattice_sums();
  ewald_split();
  cell_list();
  dynamics();
  ideal_gas();
  molecules();
  drawn();
  rigid_gas();
  std::printf("%d failure(s)\n", failures);
  return failures != 0;
}
