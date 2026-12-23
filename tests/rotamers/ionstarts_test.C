// Random starts round an ion (#643).  Without arguments: the starts alone.
// With --xtb PROGRAM: Li+ with four waters ends in the tetrahedron, Mg2+ with
// six in the octahedron, from several seeds.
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
  return failed ? 1 : 0;
}
