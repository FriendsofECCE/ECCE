// Random starts round an ion (#643).  Without arguments: the starts alone.
// With --xtb PROGRAM: Li+ with four waters ends in the tetrahedron, Mg2+ with
// six in the octahedron, from several seeds; Na+ finds the pocket of a
// polyoxometalate with GFN-FF.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include "tdat/IonStarts.H"

using namespace ionstarts;
using rotamers::Rotamer;

static int failed = 0;
static void check(bool ok, const std::string& what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failed++;
}

static double gap(const Vec& a, const Vec& b)
{ return sqrt(pow(a[0]-b[0], 2) + pow(a[1]-b[1], 2) + pow(a[2]-b[2], 2)); }

static Molecule water()
{
  Molecule m;
  m.symbols = {"O", "H", "H"};
  m.xyz = {Vec{{0, 0, 0}}, Vec{{0.757, 0.586, 0}}, Vec{{-0.757, 0.586, 0}}};
  m.bonds = {{0, 1}, {0, 2}};
  return m;
}

/// The angles O-ion-O of the nearest n oxygens, sorted.
static std::vector<double> angles(const Molecule& m, const Coords& x)
{
  const std::vector<int> o = touching(m, x, 0);
  std::vector<double> a;
  for (size_t i = 0; i < o.size(); i++)
    for (size_t j = 0; j < i; j++) {
      const double p = gap(x[o[i]], x[0]), q = gap(x[o[j]], x[0]), r = gap(x[o[i]], x[o[j]]);
      a.push_back(acos(std::max(-1.0, std::min(1.0, (p*p + q*q - r*r) / (2*p*q)))) * 180 / M_PI);
    }
  std::sort(a.begin(), a.end());
  return a;
}

static Rotamer best(const std::string& xtb, const LigandStarts& s, int charge, size_t& kinds)
{
  std::vector<Rotamer> all;
  for (const Coords& c : s.xyz) {
    std::ofstream("start.xyz") << rotamers::xyzText(s.mol, c);
    remove("xtbopt.xyz");
    const std::string run = "OMP_NUM_THREADS=1 " + xtb + " start.xyz --opt --gfn 2 --chrg " +
                            std::to_string(charge) + " > xtb.out 2>&1";
    Rotamer r;
    if (system(run.c_str()) == 0 &&
        rotamers::readXtbopt("xtbopt.xyz", c.size(), r.xyz, r.energy)) all.push_back(r);
  }
  all = rotamers::rank(s.mol, {}, all);
  kinds = all.size();
  for (const Rotamer& r : all)
    printf("       %6.1f kJ/mol  %s\n", r.energy, contacts(s.mol, r.xyz, 0).c_str());
  return all.empty() ? Rotamer() : all[0];
}

/// P4O10: tetrahedral, six bridging O and
/// four terminal ones.
static Molecule p4o10()
{
  Molecule m;
  const double a = 1.00, b = 1.80, c = a + 1.43 / sqrt(3.0);
  const double s[4][3] = {{1, 1, 1}, {1, -1, -1}, {-1, 1, -1}, {-1, -1, 1}};
  for (auto& t : s) { m.symbols.push_back("P"); m.xyz.push_back(Vec{{a*t[0], a*t[1], a*t[2]}}); }
  for (int k = 0; k < 3; k++)
    for (double sign : {1.0, -1.0}) {
      Vec v = {{0, 0, 0}};
      v[k] = sign * b;
      m.symbols.push_back("O");
      m.xyz.push_back(v);
      for (int i = 0; i < 4; i++) if (s[i][k] * sign > 0) m.bonds.push_back({i, (int)m.xyz.size() - 1});
    }
  for (int i = 0; i < 4; i++) {
    m.symbols.push_back("O");
    m.xyz.push_back(Vec{{c*s[i][0], c*s[i][1], c*s[i][2]}});
    m.bonds.push_back({i, (int)m.xyz.size() - 1});
  }
  return m;
}

/// [Mo6O19]2-: octahedral, with twelve bridging and six terminal O.
static Molecule lindqvist()
{
  Molecule m;
  auto put = [&](const char *symbol, double x, double y, double z) {
    m.symbols.push_back(symbol);
    m.xyz.push_back(Vec{{x, y, z}});
  };
  put("O", 0, 0, 0);
  for (double r : {2.32, 4.00})
    for (int k = 0; k < 3; k++)
      for (double s : {r, -r}) put(r < 3 ? "Mo" : "O", k == 0 ? s : 0, k == 1 ? s : 0, k == 2 ? s : 0);
  for (double s : {1.87, -1.87})
    for (double t : {1.87, -1.87}) {
      put("O", s, t, 0);
      put("O", s, 0, t);
      put("O", 0, s, t);
    }
  for (size_t i = 0; i < m.xyz.size(); i++)
    for (size_t j = 0; j < m.xyz.size(); j++)
      if (m.symbols[i] == "Mo" && m.symbols[j] == "O" && gap(m.xyz[i], m.xyz[j]) < 2.5)
        m.bonds.push_back({(int)i, (int)j});
  return m;
}

/// Point charges and a repulsion that keeps the ion about 2 A from an O.
static Force model(const Molecule& m, double terminal, double bridge)
{
  return [=](const Vec& at, double& e, Vec& g) {
    const double B = 0.529177210903, rho = 0.25;
    e = 0;
    g = Vec{{0, 0, 0}};
    for (size_t i = 0; i < m.xyz.size(); i++) {
      const double out = sqrt(pow(m.xyz[i][0], 2) + pow(m.xyz[i][1], 2) + pow(m.xyz[i][2], 2));
      const double q = m.symbols[i] == "Mo" ? (-2 - 6 * terminal - 13 * bridge) / 6
                                            : out > 3.5 ? terminal : bridge;
      const double r = gap(at, m.xyz[i]), wall = 0.05 * exp((1.9 - r) / rho);
      e += q * B / r + wall;
      const double slope = (-q * B / (r * r) - wall / rho) * B;       // per bohr
      for (int k = 0; k < 3; k++) g[k] += slope * (at[k] - m.xyz[i][k]) / r;
    }
    return true;
  };
}

/// GFN-FF with one shared topology and the charges set per piece.
static Force gfnff(const std::string& xtb, const Molecule& m, const std::string& ion,
                   int charge, int ionCharge)
{
  remove("gfnff_topo");
  remove("gfnff_charges");
  std::ofstream(".CHRG") << charge + ionCharge << "\n" << charge << " " << ionCharge << "\n";
  Force f = [=](const Vec& at, double& e, Vec& g) {
    const Molecule all = withIon(m, ion, at);
    std::ofstream("site.xyz") << rotamers::xyzText(all, all.xyz);
    remove("energy");
    remove("gradient");
    return system(("OMP_NUM_THREADS=1 " + xtb + " site.xyz --gfnff --grad > xtb.out 2>&1").c_str()) == 0 &&
           readXtbGradient("energy", "gradient", e, g);
  };
  double e;
  Vec g;
  check(f(farAway(m), e, g), "the shared topology was made");
  return f;
}

static void print(const SiteScan& s, const Molecule& m, const std::string& ion)
{
  printf("       starts %d settled %d away %d fused %d failed %d\n", s.starts, s.settled, s.away, s.fused, s.failed);
  for (const Site& t : s.sites) {
    const Molecule all = withIon(m, ion, t.at);
    printf("       %6.2f kJ/mol  %-9s %3d starts  %s  (%.2f %.2f %.2f)%s\n", t.energy, t.kind.c_str(),
           t.found, contacts(all, all.xyz, (int)m.xyz.size(), SITE_REACH).c_str(), t.at[0], t.at[1], t.at[2],
           t.first ? " *" : "");
  }
}

int main(int argc, char** argv)
{
  const Molecule w = water();
  check(guessDonor(w) == 0, "the donor of water is O");
  Molecule mecn;
  mecn.symbols = {"C", "C", "N", "H", "H", "H"};
  mecn.bonds = {{0, 1}, {1, 2}, {0, 3}, {0, 4}, {0, 5}};
  check(guessDonor(mecn) == 2, "the donor of acetonitrile is N");
  Molecule cl;
  cl.symbols = {"Cl"};
  cl.xyz = {Vec{{0, 0, 0}}};
  check(guessDonor(cl) == 0, "chloride itself");
  Molecule ch;
  ch.symbols = {"C", "H", "H", "H", "H"};
  ch.bonds = {{0, 1}, {0, 2}, {0, 3}, {0, 4}};
  check(guessDonor(ch) < 0, "methane has no donor");
  check(usualCharge("Na") == 1 && usualCharge("Mg") == 2 && usualCharge("La") == 3 &&
        usualCharge("O") == 0, "usual charges");

  for (int n : {1, 4, 6, 8}) {
    const LigandStarts s = ligandStarts("Mg", w, 0, n, n == 8 ? 2.5 : 2.1, 20, 7);
    bool distance = true, facing = true, apart = true;
    for (const Coords& x : s.xyz)
      for (int k = 0; k < n; k++) {
        const int o = 1 + 3 * k;
        if (fabs(gap(x[0], x[o]) - (n == 8 ? 2.5 : 2.1)) > 1.e-6) distance = false;
        if (gap(x[0], x[o + 1]) < gap(x[0], x[o]) || gap(x[0], x[o + 2]) < gap(x[0], x[o]))
          facing = false;
        for (int j = 0; j < k; j++) if (gap(x[o], x[1 + 3 * j]) < 2.0) apart = false;
      }
    const std::string which = std::to_string(n) + " waters: ";
    check(s.xyz.size() >= 18, which + std::to_string(s.xyz.size()) + " of 20 starts placed");
    check(distance && facing && apart, which + "right distance, H away, no clash");
    check((int)s.mol.bonds.size() == 2 * n && s.mol.xyz.size() == size_t(1 + 3 * n),
          which + "bonds within the waters only");
  }
  const LigandStarts a = ligandStarts("Mg", w, 0, 6, 2.1, 3, 5),
                     b = ligandStarts("Mg", w, 0, 6, 2.1, 3, 5),
                     c = ligandStarts("Mg", w, 0, 6, 2.1, 3, 6);
  check(a.xyz == b.xyz && a.xyz != c.xyz, "the seed decides");
  check(ligandStarts("Zn", cl, 0, 4, 2.3, 10, 1).xyz.size() == 10, "four chlorides placed");
  check(ligandStarts("Li", w, 0, 40, 1.9, 2, 1).xyz.empty(), "forty waters do not fit");

  if (argc > 2 && std::string(argv[1]) == "--xtb") {
    for (unsigned seed : {1u, 2u, 3u}) {
      size_t kinds = 0;
      LigandStarts s = ligandStarts("Li", w, 0, 4, 1.95, 6, seed);
      std::vector<double> t = angles(s.mol, best(argv[2], s, 1, kinds).xyz);
      check(t.size() == 6 && t[0] > 95 && t[5] < 125,
            "Li+(H2O)4, seed " + std::to_string(seed) + ": tetrahedron");
      s = ligandStarts("Mg", w, 0, 6, 2.1, 6, seed);
      t = angles(s.mol, best(argv[2], s, 2, kinds).xyz);
      check(t.size() == 15 && t[0] > 80 && t[11] < 100 && t[12] > 165,
            "Mg2+(H2O)6, seed " + std::to_string(seed) + ": octahedron");
    }
  }
  //  The octahedral cluster with model charges: every kind of place once.
  const Molecule cluster = lindqvist();
  auto go = [](int) { return true; };
  for (unsigned seed : {1u, 2u}) {
    const SiteScan three = scanSites(cluster, "Li", 200, seed, model(cluster, -0.9, -1.3), go);
    print(three, cluster, "Li");
    std::string types;
    for (const Site& t : three.sites) {
      Vec v = {{fabs(t.at[0]), fabs(t.at[1]), fabs(t.at[2])}};
      std::sort(v.begin(), v.end());
      types += v[2] - v[0] < 0.02 ? "3" : v[2] - v[1] < 0.02 && v[0] < 0.02 ? "2"
               : v[1] < 0.02 ? "4" : "?";
    }
    check(types == "324", "seed " + std::to_string(seed) +
          ": one site on each kind of symmetry axis, found " + types);
    check(three.sites.size() == 3 && three.sites[0].kind == "pocket" &&
          three.sites[0].touching.size() == 3 && three.sites[1].kind == "terminal" &&
          three.sites[1].touching.size() == 1 && three.sites[1].first &&
          !three.sites[2].first, "three O touched in the pocket, one elsewhere");
    int all = three.away + three.fused + three.failed;
    for (const Site& t : three.sites) all += t.found;
    check(all == 200 && three.settled >= 195, "every start is accounted for");
  }
  const SiteScan two = scanSites(cluster, "Li", 200, 1, model(cluster, -0.7, -0.7), go);
  print(two, cluster, "Li");
  check(two.sites.size() == 2 && two.sites[1].kind == "bridging" &&
        two.sites[1].touching.size() == 2, "two O touched at a bridging site");
  check(scanSites(cluster, "Li", 200, 1, model(cluster, -0.7, -0.7),
                  [](int i) { return i < 10; }).stopped, "the scan can be stopped");
  Molecule pair = p4o10();
  pair.symbols.insert(pair.symbols.begin(), {"Na", "Cl"});
  pair.xyz.insert(pair.xyz.begin(), {Vec{{9, 0, 0}}, Vec{{-9, 0, 0}}});
  for (auto& b : pair.bonds) { b.first += 2; b.second += 2; }
  check(pieceCharges(pair, -2) == std::vector<int>({1, -1, -2}), "charges of the pieces");

  if (argc > 2 && std::string(argv[1]) == "--xtb") {
    const Force f = gfnff(argv[2], cluster, "Na", -2, 1);
    const SiteScan s = scanSites(cluster, "Na", 20, 1, f, go);
    print(s, cluster, "Na");
    check(s.sites.size() == 1 && s.sites[0].kind == "pocket", "Na+ on [Mo6O19]2-: the pocket");
    double low = 1.e9, high = -1.e9;
    for (int k = 0; k < 8 && !s.sites.empty(); k++) {
      const double x = fabs(s.sites[0].at[0]);
      double e = 0;
      Vec g;
      f(Vec{{k & 1 ? x : -x, k & 2 ? x : -x, k & 4 ? x : -x}}, e, g);
      low = std::min(low, e);
      high = std::max(high, e);
    }
    check((high - low) * 2625.5 < 0.01, "its eight equal places have the same energy");
  }
  return failed ? 1 : 0;
}
