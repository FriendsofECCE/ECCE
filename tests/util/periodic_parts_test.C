// #704: columns of the split density of states, atoms of two cells matched by position.
#include "util/PeriodicParts.H"
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <random>
using namespace periodicparts;
static int bad = 0;
static void check(bool ok, const char *what) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }

typedef std::array<double, 3> Vec;
static std::mt19937 engine(704);
static double pick(double lo, double hi) { return std::uniform_real_distribution<double>(lo, hi)(engine); }

static Vec place(const Cell& c, const Vec& f)
{
  Vec x{};
  for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) x[k] += f[i] * c.rows[i][k];
  return x;
}

static double gap(const Cell& c, const Vec& f, const Vec& g)
{
  double best = 1e30;
  for (int n = 0; n < 27; n++) {
    const int im[3] = {n % 3 - 1, n / 3 % 3 - 1, n / 9 - 1};
    Vec h;
    for (int k = 0; k < 3; k++) { h[k] = f[k] - g[k]; h[k] += im[k] - std::floor(h[k] + 0.5); }
    const Vec x = place(c, h);
    best = std::min(best, std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]));
  }
  return best;
}

/** A cell and what becomes of it: other axes, origin, order and images, moved atoms, ions put in. */
static bool recovered(int atoms, int extra, double displacement, bool turned, bool shifted, std::string& why)
{
  Cell a, b;
  const double edge = std::cbrt(14.0 * atoms);
  a.rows = {{{{edge * pick(0.8, 1.2), 0, 0}}, {{edge * pick(-0.4, 0.4), edge, 0}}, {{edge * pick(-0.3, 0.3), edge * pick(-0.3, 0.3), edge}}}};
  std::vector<Vec> at;
  for (int tries = 0; (int)at.size() < atoms + extra && tries < 100000; tries++) {
    const Vec f = {{pick(0, 1), pick(0, 1), pick(0, 1)}};
    if (std::all_of(at.begin(), at.end(), [&](const Vec& g) { return gap(a, f, g) > 1.3; })) at.push_back(f);
  }
  const char *names[] = {"O", "Si", "O", "Al"};
  for (int i = 0; i < atoms; i++) a.atoms.push_back(Atom{names[i % 4], names[i % 4] + std::to_string(i + 1), place(a, at[i]), pick(-1, 1)});
  b.rows = a.rows;
  for (auto& row : b.rows) { const double s = pick(0.97, 1.03); for (double& x : row) x *= s; }
  const Vec shift = shifted ? Vec{{pick(0, 1), pick(0, 1), pick(0, 1)}} : Vec{};
  const double c = turned ? std::cos(0.7) : 1, s = turned ? std::sin(0.7) : 0;
  auto turn = [&](const Vec& x) { return Vec{{c * x[0] - s * x[1], s * x[0] + c * x[1], x[2]}}; };
  std::vector<int> order(at.size());
  for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
  std::shuffle(order.begin(), order.end(), engine);
  for (int i : order) {
    Vec f = at[i];
    for (int k = 0; k < 3; k++) f[k] += shift[k] + (int)pick(-2, 2);
    Vec x = place(b, f);
    for (double& v : x) v += pick(-displacement, displacement);
    b.atoms.push_back(Atom{i < atoms ? a.atoms[i].element : "Na", "x", turn(x), i < atoms ? a.atoms[i].charge - 0.01 * i : 0.9});
  }
  for (auto& row : b.rows) row = turn(row);
  const Difference d = chargeDifference(a, b, 0.8);
  why = d.problem.empty() ? shiftWords(d) : d.problem;
  if (!d.problem.empty() || (int)d.pairs.size() != atoms || (int)d.onlyB.size() != extra || !d.onlyA.empty()) return false;
  for (const Pair& p : d.pairs) if (order[p.b] != p.a || std::fabs(p.change + 0.01 * p.a) > 1e-9) return false;
  return d.largest < 2 * std::sqrt(3.0) * displacement + 0.01 * edge;
}

int main()
{
  const std::vector<std::string> labels = {"Mg/Mg1/s", "Mg/Mg1/p", "O/O1/s", "O/O1/p", "O/O2/p"};
  auto g = groups(labels, ELEMENT, "");
  check(g.size() == 2 && g[1].name == "O" && g[1].columns.size() == 3, "one curve per element");
  g = groups(labels, SITE, "O");
  check(g.size() == 2 && g[0].name == "O1" && g[1].columns == std::vector<int>{4}, "sites of one element");
  g = groups(labels, SHELL, "");
  check(g.size() == 2 && g[1].name == "p" && g[1].columns.size() == 3, "shells of all");
  check(groups({"Fe1", "Fe2"}, SITE, "Fe").size() == 2 && groups({"Fe1"}, SHELL, "").empty(), "labels without a shell");
  check(heldWords(held({0, 1, 2}, {1, 1, 5}, {0.9, 0.9, 0}, 1)).find("90 %") != std::string::npos && heldWords(1).empty(),
        "what the parts hold of the filled states");

  // MgO against the same cell 1 % longer, in another order, across the border, with one Na.
  Cell a, b;
  a.rows = {{{{4.21, 0, 0}}, {{0, 4.21, 0}}, {{0, 0, 4.21}}}};
  b.rows = {{{{4.25, 0, 0}}, {{0, 4.25, 0}}, {{0, 0, 4.25}}}};
  a.atoms = {{"Mg", "Mg1", {{0, 0, 0}}, 1.0}, {"O", "O1", {{2.105, 0, 0}}, -1.0}, {"O", "O2", {{0, 2.105, 0}}, -1.0}};
  b.atoms = {{"Na", "Na1", {{1, 1, 1}}, 0.8}, {"O", "x", {{0, 2.125, 4.24}}, -1.3}, {"O", "y", {{2.125, 0, 0}}, -1.1}, {"Mg", "z", {{4.2, 0, 0}}, 0.6}};
  Difference d = chargeDifference(a, b, 0.5);
  check(d.pairs.size() == 3 && d.pairs[0].b == 3 && d.pairs[1].b == 2 && d.pairs[2].b == 1 && d.pairs[0].distance < 0.06, "matched through the border");
  check(d.onlyA.empty() && d.onlyB == std::vector<int>{0}, "the added ion apart");
  check(d.elements.size() == 2 && std::fabs(d.elements[1].change + 0.4) < 1e-9 && d.sites.size() == 3, "sums by element and site");
  check(json(d, a, b).find("\"only_b\": [{\"element\": \"Na\"") != std::string::npos, "JSON");
  b.rows[0][0] = 8.5;
  check(!chargeDifference(a, b, 0.5).problem.empty(), "a supercell is refused");

  struct { int atoms, extra; double displacement; bool turned, shifted; const char *what; } kinds[] = {
    {12, 0, 0, false, true, "another origin"}, {12, 0, 0.15, false, false, "displaced atoms, the same origin"},
    {24, 3, 0.12, false, true, "another origin, displaced atoms and added ions"}, {16, 2, 0.12, true, true, "the cell turned in space as well"},
    {120, 8, 0.1, false, true, "120 atoms"}};
  for (const auto& k : kinds) {
    int good = 0;
    const int runs = k.atoms > 100 ? 5 : 60;
    std::string why, last;
    for (int n = 0; n < runs; n++) if (recovered(k.atoms, k.extra, k.displacement, k.turned, k.shifted, why)) good++; else last = why;
    printf("    %d of %d %s\n", good, runs, last.c_str());
    check(good == runs, k.what);
  }

  // Two oxygens in a row, both moved the same way: the nearest pair first would leave two atoms over.
  Cell p, q;
  p.rows = q.rows = {{{{9, 0, 0}}, {{0, 9, 0}}, {{0, 0, 9}}}};
  p.atoms = {{"Al", "Al1", {{0, 0, 0}}, 0}, {"Al", "Al2", {{4, 1, 0}}, 0}, {"Al", "Al3", {{1, 5, 3}}, 0}, {"Al", "Al4", {{6, 3, 5}}, 0},
             {"O", "O1", {{2, 2, 2}}, 0}, {"O", "O2", {{3, 2, 2}}, 0}};
  q = p;
  q.atoms[4].xyz[0] = 2.7;
  q.atoms[5].xyz[0] = 3.7;
  d = chargeDifference(p, q, 0.8);
  check(d.pairs.size() == 6 && d.pairs[4].b == 4 && d.pairs[5].b == 5, "atoms close together are paired as a whole");

  // Another structure of the same atoms in the same cell.
  int refused = 0;
  for (int n = 0; n < 20; n++) {
    Cell x, y;
    x.rows = y.rows = {{{{9, 0, 0}}, {{0, 9, 0}}, {{0, 0, 9}}}};
    for (int i = 0; i < 40; i++) {
      x.atoms.push_back(Atom{i % 2 ? "O" : "Si", "s", {{pick(0, 9), pick(0, 9), pick(0, 9)}}, 0});
      y.atoms.push_back(Atom{i % 2 ? "O" : "Si", "s", {{pick(0, 9), pick(0, 9), pick(0, 9)}}, 0});
    }
    const std::string problem = chargeDifference(x, y, 0.8).problem;
    refused += problem.find("The frameworks differ") == 0;
    if (!n) printf("    %s\n", problem.c_str());
  }
  check(refused == 20, "other frameworks are refused with the reason");

  // Two halves of a cell that differ by little: the shift that fits better by 0.02 to 0.2 decides, not "none".
  for (int shifted = 0; shifted < 2; shifted++)
    for (double apart : {0.06, 0.15, 0.30}) {
      int wrong = 0, said = 0;
      for (int turn = 0; turn < 20; turn++) {
        Cell p, q;
        p.rows = {{{{8, 0, 0}}, {{0, 5, 0}}, {{0, 0, 6}}}};
        std::normal_distribution<double> normal(0, 1);
        for (int half = 0; half < 2; half++)
          for (int i = 0; i < 8; i++) {
            Atom atom{i % 2 ? "O" : "Si", "s", {{4.0 * half + (i & 1) * 2.0 + 0.3 * (i >> 2), (i >> 1 & 1) * 2.5, (i >> 2) * 2.6}}, 0};
            for (double& v : atom.xyz) v += apart * normal(engine) / std::sqrt(6.0);
            p.atoms.push_back(atom);
          }
        q = p;
        for (Atom& atom : q.atoms) {
          for (double& v : atom.xyz) v += 0.7 * apart * normal(engine) / std::sqrt(3.0);
          if (shifted) atom.xyz[0] += 4;
        }
        const Difference e = chargeDifference(p, q, 0.8);
        bool same = e.pairs.size() == 16;
        for (const Pair& x : e.pairs) same = same && x.a == x.b;
        wrong += !same;
        said += shiftWords(e).find("almost as well") != std::string::npos;
      }
      printf("       halves %.2f apart, shifted %d: %d wrong, %d said to be close\n", apart, shifted, wrong, said);
      check(wrong == 0 && (!shifted || apart > 0.06 || said > 15), shifted ? "halves nearly the same: the true shift is found" : "halves nearly the same: no shift is kept");
    }
  // Rock salt moved by a quarter: several shifts are equivalent, and this is said.
  Cell r;
  r.rows = {{{{4, 0, 0}}, {{0, 4, 0}}, {{0, 0, 4}}}};
  for (int i = 0; i < 8; i++) {
    const int x = i & 1, y = i >> 1 & 1, z = i >> 2;
    r.atoms.push_back(Atom{(x + y + z) % 2 ? "O" : "Mg", "s", {{2.0 * x, 2.0 * y, 2.0 * z}}, 0});
  }
  Cell moved = r;
  for (Atom& atom : moved.atoms) atom.xyz[0] += 1.0;
  d = chargeDifference(r, r, 0.8);
  check(d.problem.empty() && !d.ambiguous && d.pairs[3].b == 3, "a cell against itself stays where it is");
  d = chargeDifference(r, moved, 0.8);
  check(d.pairs.size() == 8 && d.ambiguous && std::fabs(d.shift[0] - 1) < 1e-6 && std::fabs(d.shift[1]) < 1e-6, "equivalent shifts are named, the smallest is used");
  return bad;
}
