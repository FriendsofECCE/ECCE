// The smallest cell of a crystal (tdat/PrimitiveCell.H, #1523).  With --print
// the cells made of silicon, aluminium, iron, salt and polonium, for bandpath_test.py.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "tdat/PrimitiveCell.H"

using primitivecell::Atom;
using primitivecell::Result;

static int failures = 0;

static void check(bool ok, const std::string& what)
{
  if (!ok) { failures++; std::printf("FAIL %s\n", what.c_str()); }
}

struct Crystal {
  double cell[3][3];
  std::vector<Atom> atoms;
};

struct Site { const char *kind; double f[3]; };

static Crystal make(double a, double b, double c, double alpha, double beta, double gamma,
                    const std::vector<Site>& sites, int na = 1, int nb = 1, int nc = 1)
{
  const double D = std::acos(-1.0) / 180;
  Crystal x = {{{ a, 0, 0 }, { b * std::cos(gamma * D), b * std::sin(gamma * D), 0 }, { 0, 0, 0 }}, {}};
  x.cell[2][0] = c * std::cos(beta * D);
  x.cell[2][1] = c * (std::cos(alpha * D) - std::cos(beta * D) * std::cos(gamma * D)) / std::sin(gamma * D);
  x.cell[2][2] = std::sqrt(c*c - x.cell[2][0]*x.cell[2][0] - x.cell[2][1]*x.cell[2][1]);
  for (int i = 0; i < na; i++) for (int j = 0; j < nb; j++) for (int k = 0; k < nc; k++)
    for (const Site& s : sites) {
      Atom t;
      t.kind = s.kind;
      for (int m = 0; m < 3; m++)
        t.xyz[m] = (s.f[0] + i) * x.cell[0][m] + (s.f[1] + j) * x.cell[1][m] + (s.f[2] + k) * x.cell[2][m];
      x.atoms.push_back(t);
    }
  const int n[3] = { na, nb, nc };
  for (int i = 0; i < 3; i++) for (int m = 0; m < 3; m++) x.cell[i][m] *= n[i];
  return x;
}

static Result run(const Crystal& x) { return primitivecell::find(x.cell, x.atoms); }

static std::vector<double> shape(const double c[3][3])   // a b c alpha beta gamma
{
  auto d = [&](int i, int j) { return c[i][0]*c[j][0] + c[i][1]*c[j][1] + c[i][2]*c[j][2]; };
  const double l[3] = { std::sqrt(d(0, 0)), std::sqrt(d(1, 1)), std::sqrt(d(2, 2)) };
  const double R = 180 / std::acos(-1.0);
  return { l[0], l[1], l[2], R * std::acos(d(1, 2) / l[1] / l[2]), R * std::acos(d(0, 2) / l[0] / l[2]),
           R * std::acos(d(0, 1) / l[0] / l[1]) };
}

static double volume(const double c[3][3])
{
  return c[0][0] * (c[1][1]*c[2][2] - c[1][2]*c[2][1]) - c[0][1] * (c[1][0]*c[2][2] - c[1][2]*c[2][0])
       + c[0][2] * (c[1][0]*c[2][1] - c[1][1]*c[2][0]);
}

// The number of neighbours of each kept atom at each distance is that of the
// atom it was: the crystal is the same one, not only the right size.
static std::vector<double> shells(const double c[3][3], const std::vector<Atom>& atoms, const double at[3],
                                  double reach)
{
  std::vector<double> out;
  for (const Atom& a : atoms)
    for (int i = -4; i <= 4; i++) for (int j = -4; j <= 4; j++) for (int k = -4; k <= 4; k++) {
      double r = 0;
      for (int m = 0; m < 3; m++) {
        const double d = a.xyz[m] + i*c[0][m] + j*c[1][m] + k*c[2][m] - at[m];
        r += d * d;
      }
      // Kinds apart by a large number, so that one list compares both.
      if (r < reach * reach) out.push_back(std::sqrt(r) + 1000 * a.kind[0] + 100000 * a.kind[1]);
    }
  std::sort(out.begin(), out.end());
  return out;
}

static void expect(const std::string& name, const Crystal& x, size_t atoms, const std::vector<double>& cell)
{
  const Result r = run(x);
  check(r.smaller, name + ": a smaller cell");
  check(r.kept.size() == atoms, name + ": " + std::to_string(r.kept.size()) + " atoms");
  if (!r.smaller) return;
  const std::vector<double> s = shape(r.cell);
  for (int i = 0; i < 6; i++)
    check(std::fabs(s[i] - cell[i]) < 2e-3, name + ": cell value " + std::to_string(i) + " is " + std::to_string(s[i]));
  check(volume(r.cell) > 0, name + ": right-handed");
  check(std::fabs(volume(r.cell) * x.atoms.size() / atoms - std::fabs(volume(x.cell))) < 1e-6 * std::fabs(volume(x.cell)),
        name + ": volume per atom");
  std::vector<Atom> kept;
  for (size_t i = 0; i < r.kept.size(); i++) {
    kept.push_back(x.atoms[r.kept[i]]);
    for (int m = 0; m < 3; m++) kept.back().xyz[m] = r.xyz[i][m];
  }
  const double reach = 1.3 * *std::min_element(s.begin(), s.begin() + 3) + 0.0371;
  for (size_t i = 0; i < kept.size(); i++) {
    const std::vector<double> p = shells(x.cell, x.atoms, x.atoms[r.kept[i]].xyz, reach);
    const std::vector<double> q = shells(r.cell, kept, kept[i].xyz, reach);
    bool same = p.size() == q.size() && p.size() > 1;
    for (size_t k = 0; same && k < p.size(); k++) same = std::fabs(p[k] - q[k]) < 0.05;
    check(same, name + ": the neighbours of atom " + std::to_string(i));
  }
}

int main(int argc, char **argv)
{
  const std::vector<Site> fcc = {{ "Al", { 0, 0, 0 } }, { "Al", { 0, .5, .5 } }, { "Al", { .5, 0, .5 } }, { "Al", { .5, .5, 0 } }};
  std::vector<Site> diamond, salt;
  for (const Site& s : fcc) {
    diamond.push_back({ "Si", { s.f[0], s.f[1], s.f[2] } });
    salt.push_back({ "Na", { s.f[0], s.f[1], s.f[2] } });
  }
  for (const Site& s : fcc) {
    diamond.push_back({ "Si", { s.f[0] + .25, s.f[1] + .25, s.f[2] + .25 } });
    salt.push_back({ "Cl", { s.f[0] + .5, s.f[1], s.f[2] } });
  }
  const std::vector<Site> bcc = {{ "Fe", { 0, 0, 0 } }, { "Fe", { .5, .5, .5 } }};
  const Crystal si = make(5.43, 5.43, 5.43, 90, 90, 90, diamond), al = make(4.05, 4.05, 4.05, 90, 90, 90, fcc),
      fe = make(2.866, 2.866, 2.866, 90, 90, 90, bcc), nacl = make(5.64, 5.64, 5.64, 90, 90, 90, salt),
      po = make(3.34, 3.34, 3.34, 90, 90, 90, {{ "Po", { 0, 0, 0 } }}, 2, 2, 2);
  const std::vector<Site> wurtzite = {{ "Zn", { 1/3., 2/3., 0 } }, { "Zn", { 2/3., 1/3., .5 } },
                                      { "O", { 1/3., 2/3., .382 } }, { "O", { 2/3., 1/3., .882 } }};
  if (argc > 1 && !std::strcmp(argv[1], "--print")) {
    const struct { const char *name; Crystal x; } all[] = {
      { "face-centred cubic", si }, { "face-centred cubic", al }, { "face-centred cubic", nacl },
      { "body-centred cubic", fe }, { "simple cubic", po },
      { "hexagonal", make(3.25, 3.25, 5.21, 90, 90, 120, wurtzite, 2, 2, 1) } };
    for (const auto& a : all) {
      const Result r = run(a.x);
      std::printf("%s;%d", a.name, (int)r.smaller);
      for (int i = 0; i < 9; i++) std::printf(" %.10f", r.cell[i / 3][i % 3]);
      std::printf("\n");
    }
    return 0;
  }

  expect("silicon", si, 2, { 3.8396, 3.8396, 3.8396, 60, 60, 60 });
  // The coordinates the help used to ask for.
  const Result two = run(si);
  if (two.xyz.size() == 2) {
    const double want[2][3] = {{ 0, 0, 0 }, { 1.920, 1.108, 0.784 }};
    for (int i = 0; i < 6; i++)
      check(std::fabs(two.xyz[i / 3][i % 3] - want[i / 3][i % 3]) < 1e-3, "silicon: coordinate " + std::to_string(two.xyz[i / 3][i % 3]));
  }
  expect("aluminium", al, 1, { 2.8638, 2.8638, 2.8638, 60, 60, 60 });
  expect("sodium chloride", nacl, 2, { 3.9881, 3.9881, 3.9881, 60, 60, 60 });
  expect("iron", fe, 1, { 2.4820, 2.4820, 2.4820, 109.4712, 109.4712, 109.4712 });
  expect("polonium 2 x 2 x 2", po, 1, { 3.34, 3.34, 3.34, 90, 90, 90 });
  expect("zinc blende 2 x 1 x 3", make(5.43, 5.43, 5.43, 90, 90, 90, diamond, 2, 1, 3), 2,
         { 3.8396, 3.8396, 3.8396, 60, 60, 60 });

  const std::vector<Site> graphite = {{ "C", { 0, 0, .25 } }, { "C", { 1/3., 2/3., .25 } },
                                      { "C", { 0, 0, .75 } }, { "C", { 2/3., 1/3., .75 } }};
  check(!run(make(3.25, 3.25, 5.21, 90, 90, 120, wurtzite)).smaller, "zinc oxide is left alone");
  check(!run(make(2.46, 2.46, 6.71, 90, 90, 120, graphite)).smaller, "graphite is left alone");
  expect("zinc oxide 3 x 2 x 2", make(3.25, 3.25, 5.21, 90, 90, 120, wurtzite, 3, 2, 2), 4,
         { 3.25, 3.25, 5.21, 90, 90, 120 });
  // Magnesium in its rectangular cell.
  expect("magnesium", make(3.21, 3.21 * std::sqrt(3.0), 5.21, 90, 90, 90,
         {{ "Mg", { 0, 0, 0 } }, { "Mg", { .5, .5, 0 } }, { "Mg", { .5, 1/6., .5 } }, { "Mg", { 0, 2/3., .5 } }}), 2,
         { 3.21, 3.21, 5.21, 90, 90, 120 });
  // Rhombohedral, from its hexagonal cell.
  expect("bismuth", make(4.546, 4.546, 11.862, 90, 90, 120,
         {{ "Bi", { 0, 0, .234 } }, { "Bi", { 0, 0, .766 } }, { "Bi", { 2/3., 1/3., .5673333 } },
          { "Bi", { 2/3., 1/3., .0993333 } }, { "Bi", { 1/3., 2/3., .9006667 } }, { "Bi", { 1/3., 2/3., .4326667 } }}), 2,
         { 4.7459, 4.7459, 4.7459, 57.2334, 57.2334, 57.2334 });
  // An orthorhombic cell twice along b keeps its axes in their order.
  expect("a repeated cell", make(9, 4, 6, 90, 90, 90, {{ "Mg", { .1, .2, .3 } }, { "O", { .4, .35, .8 } }}, 1, 2, 1), 2,
         { 9, 4, 6, 90, 90, 90 });
  expect("a repeated triclinic cell", make(5, 6, 7, 80, 95, 103, {{ "Mg", { .1, .2, .3 } }, { "O", { .4, .35, .8 } }}, 2, 3, 1), 2,
         { 5, 6, 7, 80, 95, 103 });

  Crystal bent = si;
  bent.atoms[3].xyz[0] += 0.06;
  check(!run(bent).smaller, "one silicon moved by 0.06 A keeps the cube");
  bent = si;
  bent.atoms[3].xyz[0] += 0.004;
  check(run(bent).kept.size() == 2, "rounding of 0.004 A does not matter");
  Crystal ordered = al;
  ordered.atoms[0].kind = "Cu";
  check(!run(ordered).smaller, "another element at the corner keeps the cube");
  Crystal vacancy = make(4.05, 4.05, 4.05, 90, 90, 90, fcc, 3, 3, 3);
  vacancy.atoms.pop_back();
  check(!run(vacancy).smaller, "a vacancy keeps the large cell");

  // Two molecules a centring apart, listed atom type by atom type: the atoms
  // kept are of one molecule, which stays in one piece across the face.
  Crystal co = make(6, 7, 8, 90, 90, 90, {{ "C", { .95, .5, .5 } }, { "C", { .45, 0, .5 } },
                                          { "O", { .55, 0, .6 } }, { "O", { 1.05, .5, .6 } }});
  co.atoms[0].group = co.atoms[3].group = 1;
  co.atoms[1].group = co.atoms[2].group = 2;
  const Result one = run(co);
  check(one.kept == std::vector<int>({ 0, 3 }), "one whole molecule is kept");
  if (one.xyz.size() == 2) {
    double r = 0;
    for (int m = 0; m < 3; m++) r += std::pow(one.xyz[0][m] - one.xyz[1][m], 2);
    check(std::fabs(std::sqrt(r) - 1.0) < 1e-3, "the molecule is in one piece");
  }

  std::mt19937 rng(5);
  std::uniform_real_distribution<double> u(0, 1);
  std::vector<Site> random;
  for (int i = 0; i < 200; i++) random.push_back({ "Si", { u(rng), u(rng), u(rng) } });
  const Crystal glass = make(16, 16, 16, 90, 90, 90, random);
  const auto start = std::chrono::steady_clock::now();
  check(!run(glass).smaller, "200 atoms without a translation");
  const Crystal large = make(5.43, 5.43, 5.43, 90, 90, 90, diamond, 8, 8, 8);
  check(run(large).kept.size() == 2, "4096 atoms become 2");
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  check(s < 5, "quick: " + std::to_string(s) + " s");
  std::printf("%d failures, large cells in %.2f s\n", failures, s);
  return failures != 0;
}
