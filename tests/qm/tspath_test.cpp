// qm_ts_path: the path between a reactant and a product (#1480), geometry only.
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <sstream>
#include "input.hpp"
#include "tspath.hpp"

using namespace qm;

static int fails = 0;
static void check(bool ok, const std::string& what, double val = 0) {
  std::cout << (ok ? "ok    " : "FAIL  ") << what << "  " << val << "\n";
  if (!ok) ++fails;
}

static Molecule mol(const std::vector<int>& Z, const std::vector<std::array<double, 3>>& ang) {
  Molecule m;
  for (size_t i = 0; i < Z.size(); ++i) {
    Atom a;
    a.Z = Z[i];
    for (int k = 0; k < 3; ++k) a.x[k] = ang[i][k] * kAngstromToBohr;
    m.atoms.push_back(a);
  }
  return m;
}

static double dist(const Molecule& m, int i, int j) {
  double s = 0;
  for (int k = 0; k < 3; ++k) s += std::pow(m.atoms[i].x[k] - m.atoms[j].x[k], 2);
  return std::sqrt(s) * kBohrToAngstrom;
}

static Molecule turned(Molecule m, double a, double b) {
  for (Atom& t : m.atoms) {
    const double x = std::cos(a) * t.x[0] - std::sin(a) * t.x[1], y = std::sin(a) * t.x[0] + std::cos(a) * t.x[1], z = t.x[2];
    t.x[0] = x + 3;
    t.x[1] = std::cos(b) * y - std::sin(b) * z - 2;
    t.x[2] = std::sin(b) * y + std::cos(b) * z + 1;
  }
  return m;
}

static std::string parse_error(const std::string& text) {
  std::istringstream in(text);
  try { parse_input(in); } catch (const std::exception& e) { return e.what(); }
  return "";
}

static void spacing(const TsPath& p, const std::string& what) {
  double lo = 1e9, hi = 0;
  for (size_t k = 1; k < p.s.size(); ++k) {
    lo = std::min(lo, p.s[k] - p.s[k - 1]);
    hi = std::max(hi, p.s[k] - p.s[k - 1]);
  }
  check(hi < 1.3 * lo, what + ": points evenly spaced", hi / lo);
}

int main() {
  const Molecule hcn = mol({6, 7, 1}, {{0, 0, 0}, {1.15, 0, 0}, {-1.07, 0, 0}});
  const Molecule hnc = mol({6, 7, 1}, {{0, 0, 0}, {1.17, 0, 0}, {2.16, 0, 0}});
  const double h = 0.30, q = 0.94;   // ammonia, height and radius of the hydrogens
  auto nh3 = [&](double z) {
    return mol({7, 1, 1, 1}, {{0, 0, z}, {q, 0, 0}, {-q / 2, q * std::sqrt(0.75), 0}, {-q / 2, -q * std::sqrt(0.75), 0}});
  };

  check(straight_length(hcn, superpose(hcn, turned(hcn, 1.1, 0.7))) < 1e-8, "a turned copy is laid back on the original");
  {
    // four different neighbours: the mirror image must not fit
    const Molecule c = mol({6, 1, 9, 17, 35}, {{0, 0, 0}, {.6, .6, .6}, {-.8, -.8, .8}, {-1, 1, -1}, {1.1, -1.1, -1.1}});
    Molecule d = c;
    for (Atom& a : d.atoms) a.x[2] = -a.x[2];
    check(straight_length(c, superpose(c, d)) > 0.5, "no reflection", straight_length(c, superpose(c, d)));
  }

  // On a line the straight path leads through the nuclei; whatever the
  // orientation, the hydrogen must go round.
  for (int t = 0; t < 10; ++t) {
    const TsPath p = interpolate_path(turned(hcn, 0.61 * t, 1.7 * t), turned(hnc, 2.3 * t, 0.9 * t), 9);
    double near = 9, cn = 0;
    for (const Molecule& m : p.images) {
      near = std::min(near, std::min(dist(m, 0, 2), dist(m, 1, 2)));
      cn = std::max(cn, std::fabs(dist(m, 0, 1) - 1.16));
    }
    check(near > 0.9 && cn < 0.15, "HCN to HNC " + std::to_string(t) + ": hydrogen goes round", near);
    spacing(p, "HCN to HNC " + std::to_string(t));
  }

  {
    const TsPath p = interpolate_path(nh3(h), turned(nh3(-h), 0.4, 1.9), 9);
    spacing(p, "ammonia");
    // height of N over the plane of the hydrogens, middle point
    const Molecule& m = p.images[4];
    double nh = 0;
    for (int i = 1; i < 4; ++i) nh = std::max(nh, std::fabs(dist(m, 0, i) - dist(nh3(h), 0, 1)));
    check(nh < 0.08, "ammonia: the N-H bonds keep their length", nh);
    check(numbering_warning(nh3(h), nh3(-h)).empty(), "an inversion is not taken for wrong numbering");
    Eigen::Vector3d x[4];
    for (int i = 0; i < 4; ++i) x[i] = Eigen::Vector3d(m.atoms[i].x[0], m.atoms[i].x[1], m.atoms[i].x[2]);
    const double z = (x[2] - x[1]).cross(x[3] - x[1]).normalized().dot(x[0] - x[1]);
    check(std::fabs(z) < 0.05, "ammonia: the middle point is planar", z);
    Vec umbrella = Vec::Zero(12), stretch = Vec::Zero(12);
    umbrella(2) = 1;
    for (int i = 1; i < 4; ++i) umbrella(3 * i + 2) = -14.0 / 3;
    stretch(3) = 1;
    check(mode_overlap(nh3(h), nh3(-h), nh3(0), umbrella) > 0.9, "ammonia: the umbrella mode leads to the product",
          mode_overlap(nh3(h), nh3(-h), nh3(0), umbrella));
    check(mode_overlap(nh3(h), nh3(-h), nh3(0), stretch) < 0.3, "ammonia: a stretch does not",
          mode_overlap(nh3(h), nh3(-h), nh3(0), stretch));
  }

  {
    TsPath p;
    std::vector<double> e;
    // energy -(s-1.3)^2 at uneven points: the parabola is exact
    for (double s : {0.0, 0.7, 1.5, 2.6}) {
      p.images.push_back(mol({1, 1}, {{0, 0, 0}, {1 + s * kBohrToAngstrom, 0, 0}}));
      p.s.push_back(s);
      e.push_back(-(s - 1.3) * (s - 1.3));
    }
    const PathTop t = path_top(p, e);
    check(t.barrier && t.highest == 2 && std::fabs(t.s - 1.3) < 1e-10, "top of the parabola", t.s);
    check(std::fabs(dist(t.mol, 0, 1) - 1 - 1.3 * kBohrToAngstrom) < 1e-10 && std::fabs(t.tangent(3) - 1) < 1e-10,
          "structure and direction at the top", t.tangent(3));
    check(!path_top(p, {0, 1, 2, 3}).barrier && !path_top(p, {3, 2, 1, 0}).barrier, "no barrier when an end is highest");
  }

  {
    // H2 + HCl-like chain: the product with its two hydrogens exchanged
    const Molecule r = mol({17, 1, 9, 1}, {{0, 0, 0}, {1.3, 0, 0}, {4, 0, 0}, {4.9, 0, 0}});
    const Molecule good = mol({17, 1, 9, 1}, {{0, 0, 0}, {1.35, 0, 0}, {4, 0, 0}, {4.95, 0, 0}});
    const Molecule bad = mol({17, 1, 9, 1}, {{0, 0, 0}, {4.95, 0, 0}, {4, 0, 0}, {1.35, 0, 0}});
    check(numbering_warning(r, good).empty(), "right numbering is silent");
    check(numbering_warning(r, bad).find("H2 and H4") != std::string::npos, "exchanged hydrogens are named");
  }

  {
    // Cl- + CH3Cl: superposable only with the chlorines exchanged
    const double c = 1.03, d = c * std::sqrt(0.75);
    const std::vector<int> Z = {17, 6, 17, 1, 1, 1};
    const Molecule r = mol(Z, {{0, 0, 0}, {0, 0, 3.2}, {0, 0, 5.0}, {c, 0, 2.86}, {-c / 2, d, 2.86}, {-c / 2, -d, 2.86}});
    const Molecule p = mol(Z, {{0, 0, 0}, {0, 0, 1.8}, {0, 0, 5.0}, {c, 0, 2.14}, {-c / 2, d, 2.14}, {-c / 2, -d, 2.14}});
    check(straight_length(r, superpose(r, p)) > 1, "a symmetric exchange has two different ends", straight_length(r, superpose(r, p)));
    check(numbering_warning(r, p).empty(), "a symmetric exchange is not taken for wrong numbering");
    const TsPath t = interpolate_path(r, turned(p, 0.8, 2.1), 9);
    spacing(t, "exchange");
    check(std::fabs(dist(t.images[4], 0, 1) - dist(t.images[4], 1, 2)) < 0.05, "exchange: the middle point is symmetric",
          dist(t.images[4], 0, 1) - dist(t.images[4], 1, 2));
  }

  const std::string a = "runtype ts\nreactant\nC 0 0 0\nN 1.15 0 0\nH -1.07 0 0\nend\n";
  check(parse_error(a + "product\nC 0 0 0\nN 1.17 0 0\nH 2.16 0 0\nend\n").empty(), "two ends are read");
  check(parse_error(a + "product\nC 0 0 0\nH 2.16 0 0\nN 1.17 0 0\nend\n").find("atom 2 is N in the reactant and H in the product") !=
            std::string::npos, "another order is refused with the first atom that differs");
  check(parse_error(a + "product\nC 0 0 0\nN 1.17 0 0\nend\n").find("atom 3 is only in the reactant") != std::string::npos,
        "a missing atom is refused");
  check(parse_error(a).find("product is missing") != std::string::npos, "one end alone is refused");
  check(parse_error(a + "product\nC 1 0 0\nN 2.15 0 0\nH -.07 0 0\nend\n").find("same structure") != std::string::npos,
        "equal ends are refused");
  return fails ? 1 : 0;
}
