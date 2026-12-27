// The minimiser on functions with a known minimum, then the relaxed cell of Si
// against the energies of strained cells with the same plane waves.
//   pw_relax_test PSEUDODOJO_DIR
#include <cmath>
#include <cstdio>
#include <string>

#include "relax.hpp"

using namespace pw;

static int failures = 0;
static void check(const char* what, bool ok) {
  std::printf("%-60s %s\n", what, ok ? "ok" : "FAIL");
  if (!ok) ++failures;
}

// Without the cubic symmetry of the k-points nothing but the energy says where the minimum is.
// full: also that the end is the minimum.
static void constantSet(const std::string& pseudo, double a, bool full) {
  Crystal c;
  Eigen::Matrix3d rows;
  rows << 0, a / 2, a / 2, a / 2, 0, a / 2, a / 2, a / 2, 0;
  c.cell = Cell(rows);
  Species si;
  si.name = "Si";
  si.pseudo = readUpf(pseudo + "/pbe/Si.upf");
  si.form = std::make_shared<FormFactors>(si.pseudo);
  c.species.push_back(si);
  for (const double f : {0.0, 0.25}) c.atoms.push_back({0, c.cell.cartesian(Vector3d(f, f, f))});
  ScfOptions o;
  o.cutoff = 8;
  o.kpoints = monkhorstPack({2, 2, 2}, Vector3d(0.5, 0.5, 0.5));
  o.tolerance = 1e-11;
  RelaxOptions options;
  options.atoms = options.cell = true;
  options.energy = 1e-8;
  options.force = 1e-6;
  options.pressure = 0.005 / kHartreeBohr3Kbar;
  options.target = 20 / kHartreeBohr3Kbar;
  Crystal best;
  const Relaxation r = relax(std::make_unique<PlaneWaveSystem>(c, o), o, options, {{}, {}, [&](const RelaxStep& s) {
    if (s.accepted) best = *s.crystal;
  }});
  std::printf("Si at 20 kbar from a = %.3f: %d steps, volume %.4f from %.4f bohr^3\n", a, r.steps, best.cell.volume, c.cell.volume);
  if (!r.trouble.empty()) std::printf("  %s\n", r.trouble.c_str());
  check("the cell relaxes", r.converged && r.fresh);
  if (!full) return;
  auto enthalpy = [&](const Eigen::Matrix3d& e) {
    Crystal x = best;
    const Eigen::Matrix3d m = Eigen::Matrix3d::Identity() + e;
    x.cell = Cell(best.cell.a * m);
    for (Atom& at : x.atoms) at.r = m.transpose() * at.r;
    ScfOptions same = o;
    same.waveCell = c.cell;
    return PlaneWaveSystem(x, same).run({}).energy.total() + options.target * x.cell.volume;
  };
  const double h = 0.004, middle = enthalpy(Eigen::Matrix3d::Zero());
  check("its energy is that of a run from scratch", std::fabs(middle - r.constantSet - options.target * best.cell.volume) < 1e-9);
  // Vertex of the parabola through -h, 0, h along a volume strain, a stretch and a shear.
  double worst = 0;
  for (int k = 0; k < 3; ++k) {
    Eigen::Matrix3d e = Eigen::Matrix3d::Zero();
    if (k == 0) e = Eigen::Matrix3d::Identity() * h;
    else if (k == 1) e(2, 2) = h;
    else e(0, 1) = e(1, 0) = h;
    const double up = enthalpy(e), down = enthalpy(-e);
    const double vertex = h * (down - up) / (2 * (up + down - 2 * middle));
    std::printf("  strain %d: minimum of three energies at %+.1e\n", k, vertex);
    worst = std::max(worst, std::fabs(vertex));
  }
  check("no strained cell with the same waves is lower", worst < 1e-4);
}

// The energy must be smooth where a cell is all but symmetric: the waves of a shell then have
// nearly equal lengths, and each needs the value at its own.
static void almostSymmetric() {
  const double a = 10.2;
  Eigen::Matrix3d rows;
  rows << 0, a / 2, a / 2, a / 2, 0, a / 2, a / 2, a / 2, 0;
  const Cell cubic(rows);
  const Fft fft(fftDimensions(cubic, 8));
  double worst = 0;
  for (const double strain : {0.0, 1e-13, 1e-11, 1e-10, 2e-10, 1e-9, 1e-8}) {
    Eigen::Matrix3d m = Eigen::Matrix3d::Identity();
    m(2, 2) += strain;
    m(0, 1) = m(1, 0) = strain / 2;
    const PlaneWaves g(Cell(rows * m), fft, Vector3d::Zero(), 8, cubic);
    const auto f = [](double q) { return 100 * std::exp(-q * q / 4); };
    const Eigen::VectorXd v = onShells(g, f);
    for (Eigen::Index i = 0; i < v.size(); ++i) worst = std::max(worst, std::fabs(v[i] - f(std::sqrt(g.q2[i]))));
  }
  std::printf("a cell all but symmetric: values wrong by up to %.1e\n", worst);
  check("every wave has the value at its own length", worst < 1e-11);
}

// Water with the oxygen held. The net force comes from the FFT grid; with an atom held it
// belongs to the slope of the energy, and without it a tight limit is never reached.
static void heldAtom(const std::string& pseudo) {
  Crystal c;
  c.cell = Cell(Eigen::Matrix3d(12 * Eigen::Matrix3d::Identity()));
  for (const char* name : {"O", "H"}) {
    Species s;
    s.name = name;
    s.pseudo = readUpf(pseudo + "/pbe/" + name + ".upf");
    s.form = std::make_shared<FormFactors>(s.pseudo);
    c.species.push_back(s);
  }
  c.atoms = {{0, {6, 6, 6}}, {1, {7.45, 6, 7.1}}, {1, {4.55, 6, 7.15}}};
  ScfOptions o;
  o.cutoff = 18;
  o.kpoints = monkhorstPack({1, 1, 1}, Vector3d::Zero());
  o.tolerance = 1e-12;
  const PlaneWaveSystem system(c, o);
  const Forces f = forces(system, system.run({}), true);
  const double h = 0.005;
  auto energy = [&](double by) {
    Crystal moved = c;
    moved.atoms[1].r[2] += by;
    return PlaneWaveSystem(moved, o).run({}).energy.total();
  };
  const double slope = (8 * (energy(h) - energy(-h)) - energy(2 * h) + energy(-2 * h)) / (12 * h);
  std::printf("Water, oxygen held: force %.8f, from the energy %.8f, net force %.1e Hartree/bohr\n", f.total[1][2], -slope, f.net.norm());
  check("the force on a free atom is the slope of the energy", std::fabs(f.total[1][2] + slope) < 3e-6 && !f.netRemoved);
  RelaxOptions options;
  options.atoms = true;
  options.energy = 1e-8;
  options.force = 1e-6;
  options.fixed = {true, false, false};
  o.tolerance = 1e-11;
  for (const double x : {1.392, 1.5225}) {
    c.atoms[1].r[0] = 6 + x;
    c.atoms[2].r[0] = 6 - x;
    const Relaxation r = relax(std::make_unique<PlaneWaveSystem>(c, o), o, options, {});
    check("with an atom held the others relax", r.converged && !r.forces.netRemoved);
  }
}

// A relaxation that ends with the cell squashed or atoms on top of each other is
// usually a wrong start or setting, not chemistry: the output must say so.
static void collapse() {
  Crystal c;
  c.cell = Cell(Eigen::Matrix3d(10 * Eigen::Matrix3d::Identity()));
  Species si;
  si.name = "Si";
  c.species.push_back(si);
  c.atoms = {{0, {1, 1, 1}}, {0, {5, 5, 5}}};
  check("an unchanged structure gives no warning", collapseWarnings(c, c).empty());

  Crystal near = c;
  near.atoms[1].r = Vector3d(4.6, 4.6, 4.6);
  check("a contact 10 % shorter gives no warning", collapseWarnings(c, near).empty());

  Crystal small = c;
  small.cell = Cell(Eigen::Matrix3d(7 * Eigen::Matrix3d::Identity()));
  for (Atom& a : small.atoms) a.r *= 0.7;
  const auto volume = collapseWarnings(c, small);
  check("a cell shrunk to a third is named", volume.size() == 1 && volume[0].find("volume") != std::string::npos);

  Crystal big = c;
  big.cell = Cell(Eigen::Matrix3d(14 * Eigen::Matrix3d::Identity()));
  check("a cell grown to almost three times is named", collapseWarnings(c, big).size() == 1);

  Crystal close = c;
  close.atoms[1].r = Vector3d(1.5, 1, 1);
  const auto pair = collapseWarnings(c, close);
  check("two atoms 0.26 Å apart are named", pair.size() == 1 && pair[0].find("Si 1 and Si 2") != std::string::npos);

  // Through the face of the cell: 0.4 bohr apart, not 9.6.
  Crystal across = c;
  across.atoms[0].r = Vector3d(0.2, 5, 5);
  across.atoms[1].r = Vector3d(9.8, 5, 5);
  check("two atoms close through the cell face are named", collapseWarnings(c, across).size() == 1);
}

int main(int argc, char** argv) {
  if (argc != 2) { std::fprintf(stderr, "usage: pw_relax_test PSEUDODOJO_DIR\n"); return 2; }
  {
    // A curved valley: many rejected steps, a model that must not lose its convexity.
    TrustBfgs m(Eigen::Vector2d(-1.2, 1), Eigen::Vector2d(1, 1), 0.3, 0.6, 1e-14);
    int steps = 0;
    double best = 1e300, last = 0;
    bool falls = true;
    for (; steps < 200; ++steps) {
      const Eigen::Vector2d x = m.trial();
      const double u = x[1] - x[0] * x[0], v = 1 - x[0];
      last = 100 * u * u + v * v;
      const bool better = m.report(last, Eigen::Vector2d(-400 * x[0] * u - 2 * v, 200 * u));
      if (better) { falls = falls && last <= best + 1e-14; best = last; }
      if (best < 1e-16) break;
    }
    std::printf("Rosenbrock: %d steps, %.1e\n", steps, best);
    check("Rosenbrock's valley is followed to its end", best < 1e-16 && falls);
  }
  {
    TrustBfgs m(Eigen::Vector3d(0.1, 0, 0.2), Eigen::Vector3d(0.3, 0.3, 0.3), 0.3, 0.6, 1e-14);
    Eigen::Vector3d x;
    int steps = 0;
    for (; steps < 30; ++steps) {
      x = m.trial();
      const Eigen::Vector3d g(2 * (x[0] - 1), 0, 0.02 * x[2]);
      if (g.norm() < 1e-8) break;
      m.report((x[0] - 1) * (x[0] - 1) + 0.01 * x[2] * x[2], g);
    }
    std::printf("Quadratic: %d steps\n", steps);
    check("a stiff and a soft direction", steps < 30 && std::fabs(x[0] - 1) < 1e-7);
    check("a direction without force is never moved", x[1] == 0);
  }
  {
    // At the minimum energy and gradient are noise: no reason to go back.
    TrustBfgs m(Eigen::VectorXd::Zero(1), Eigen::VectorXd::Ones(1), 0.3, 0.6, 1e-10);
    m.report(0, Eigen::VectorXd::Constant(1, 1e-8), true);
    const double radius = m.radius();
    check("noise at the minimum is not a step uphill", m.report(5e-12, Eigen::VectorXd::Constant(1, 2e-8), true) && m.radius() == radius);
    check("a step uphill is", !m.report(1e-9, Eigen::VectorXd::Constant(1, 1e-8), true));
  }
  collapse();
  almostSymmetric();
  heldAtom(argv[1]);
  // The last three once ended in a refused step at the minimum.
  for (const double a : {10.45, 10.44, 10.51, 10.57}) constantSet(argv[1], a, a == 10.45);
  return failures ? 1 : 0;
}
