// The neighbour list kept between steps, and the evaluator for graphics cards.
//   ml_card_test list         the kept list against every pair and image, over random walks
//   ml_card_test kept MODEL   energy, forces, stress with a kept list against a fresh evaluator
//   ml_card_test host MODEL   the card's kernels, run on the processor, against double precision
//   ml_card_test card MODEL   the same on the graphics card; 77 without one
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>

#include "device.hpp"
#include "evaluator.hpp"

using namespace eccml;
using V3 = std::array<double, 3>;

static int failed = 0;
static void check(const std::string& what, bool good) {
  std::printf("%-4s %s\n", good ? "ok" : "FAIL", what.c_str());
  failed += !good;
}
static std::mt19937 rng(1);
static double uniform(double a, double b) { return a + (b - a) * (rng() / 4294967296.0); }
static double dot(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static V3 cross(const V3& a, const V3& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }

struct Case { const char* name; int atoms; std::array<V3, 3> cell; std::array<bool, 3> periodic; };
// The cutoff is 5: cells shorter than it, longer than it, skewed, and open ones.
static const std::vector<Case> cases = {
  {"small cube", 3, {{{2.9, 0, 0}, {0, 2.9, 0}, {0, 0, 2.9}}}, {{true, true, true}}},
  {"one atom", 1, {{{2.4, 0, 0}, {0, 2.6, 0}, {0, 0, 3.1}}}, {{true, true, true}}},
  {"large cube", 60, {{{13, 0, 0}, {0, 13, 0}, {0, 0, 13}}}, {{true, true, true}}},
  {"triclinic", 8, {{{4.1, 0.3, 0}, {-1.9, 5.2, 0.4}, {1.7, -2.2, 6.3}}}, {{true, true, true}}},
  {"flat triclinic, left-handed", 6, {{{4, 0, 0}, {7.1, 3.2, 0}, {3, 9, -4.5}}}, {{true, true, true}}},
  {"slab", 7, {{{3.8, 0, 0}, {1.9, 3.3, 0}, {0, 0, 0}}}, {{true, true, false}}},
  {"slab along x with a vector in the open direction", 7, {{{30, 0, 0}, {0, 3.6, 0.5}, {0, 0, 5.4}}}, {{false, true, true}}},
  {"chain", 5, {{{0, 0, 0}, {1, 2.5, 0.5}, {0, 0, 0}}}, {{false, true, false}}},
  {"molecule", 25, {}, {{false, false, false}}},
};
static V3 image(const Case& c, const Structure& s, const V3& x, int d, int n) {
  V3 y = x;
  if (c.periodic[size_t(d)]) for (size_t k = 0; k < 3; ++k) y[k] += n * s.cell[size_t(d)][k];
  return y;
}
static Structure start(const Case& c) {
  Structure s;
  s.cell = c.cell; s.periodic = c.periodic;
  for (int i = 0; i < c.atoms; ++i) {
    V3 x{{0, 0, 0}};
    for (size_t d = 0; d < 3; ++d) for (size_t k = 0; k < 3; ++k) x[k] += c.periodic[d] ? uniform(-0.2, 1.2) * c.cell[d][k] : k == d ? uniform(0, 7) : 0;
    s.x.push_back(x);
    s.z.push_back(rng() % 2 ? 14 : 1);
  }
  return s;
}

// Every pair and every image, without cells, bins or wrapping.  How many
// images: the distance between lattice planes, from the volume of the cell
// completed by unit vectors at right angles.
static std::string compare(const Structure& s, double rc, const std::vector<Edge>& edges, const std::vector<int>& first, const std::vector<int>* order) {
  const int n = int(s.x.size());
  if (first.size() != size_t(n) + 1 || first[size_t(n)] != int(edges.size())) return "the first edges are wrong";
  for (int i = 0; i < n; ++i) for (int e = first[size_t(i)]; e < first[size_t(i) + 1]; ++e) {
    if (edges[size_t(e)].to != i) return "not sorted by receiver";
    if (order && e > first[size_t(i)] && (*order)[size_t(edges[size_t(e) - 1].from)] > (*order)[size_t(edges[size_t(e)].from)]) return "not sorted by the order";
  }
  int range[3] = {0, 0, 0};
  for (size_t d = 0; d < 3; ++d) if (s.periodic[d]) {
    // The part of vector d at right angles to the other periodic ones.
    V3 v = s.cell[d], a{}, b{};
    if (s.periodic[(d + 1) % 3]) a = s.cell[(d + 1) % 3];
    if (s.periodic[(d + 2) % 3]) b = s.cell[(d + 2) % 3];
    const V3 c = cross(a, b);
    double height;
    if (dot(c, c) > 0) height = std::abs(dot(v, c)) / std::sqrt(dot(c, c));
    else {
      const V3 w = dot(a, a) > 0 ? a : b;
      height = dot(w, w) > 0 ? std::sqrt(dot(v, v) - dot(v, w) * dot(v, w) / dot(w, w)) : std::sqrt(dot(v, v));
    }
    double span = 0;
    for (const V3& p : s.x) for (const V3& q : s.x) span = std::max(span, std::sqrt(dot(V3{p[0] - q[0], p[1] - q[1], p[2] - q[2]}, V3{p[0] - q[0], p[1] - q[1], p[2] - q[2]})));
    range[d] = int((rc + span) / height) + 1;
  }
  std::vector<char> used(edges.size(), 0);
  size_t found = 0;
  for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j)
    for (int a = -range[0]; a <= range[0]; ++a) for (int b = -range[1]; b <= range[1]; ++b) for (int c = -range[2]; c <= range[2]; ++c) {
      if (i == j && !a && !b && !c) continue;
      V3 v;
      for (size_t k = 0; k < 3; ++k) v[k] = s.x[size_t(i)][k] - s.x[size_t(j)][k] - (s.periodic[0] ? a * s.cell[0][k] : 0) - (s.periodic[1] ? b * s.cell[1][k] : 0) - (s.periodic[2] ? c * s.cell[2][k] : 0);
      const double r = std::sqrt(dot(v, v));
      if (r >= rc + 1e-9) continue;
      bool there = false;
      for (int e = first[size_t(i)]; e < first[size_t(i) + 1] && !there; ++e) {
        const Edge& g = edges[size_t(e)];
        there = !used[size_t(e)] && g.from == j && std::abs(g.r[0] - v[0]) + std::abs(g.r[1] - v[1]) + std::abs(g.r[2] - v[2]) < 1e-9;
        if (there) used[size_t(e)] = 1, ++found;
      }
      if (!there && r < rc - 1e-9) return "a pair at " + std::to_string(r) + " Angstrom is missing";
    }
  return found == edges.size() ? "" : "the list has a pair that is none";
}

static void walks() {
  const double rc = 5;
  for (const Case& c : cases) for (int ordered = 0; ordered < 2; ++ordered) {
    Structure s = start(c);
    NeighbourList list;
    std::string wrong;
    int calls = 0, t = 0;
    V3 drift{{uniform(-0.03, 0.03), uniform(-0.03, 0.03), uniform(-0.03, 0.03)}};
    for (; t < 400 && wrong.empty(); ++t) {
      const int event = t % 20 == 19 ? int(rng() % 8) : -1;
      const size_t some = rng() % s.x.size();
      for (V3& x : s.x) for (size_t k = 0; k < 3; ++k) x[k] += drift[k] + uniform(-0.02, 0.02);
      if (event == 0) for (V3& x : s.x) x = image(c, s, x, int(rng() % 3), int(rng() % 3) - 1);  // wrapped into the cell
      if (event == 1) s.x[some] = image(c, s, s.x[some], int(rng() % 3), 1);
      if (event == 2) for (size_t k = 0; k < 3; ++k) s.x[some][k] += uniform(-3, 3);
      if (event == 3 || event == 4) {  // a new cell, with the atoms (barostat, cell optimisation) or alone
        double m[3][3];
        for (int a = 0; a < 3; ++a) for (int b = 0; b < 3; ++b) m[a][b] = (a == b) + uniform(-0.02, 0.02);
        const auto strain = [&](V3& v) { const V3 o = v; for (size_t a = 0; a < 3; ++a) v[a] = m[a][0] * o[0] + m[a][1] * o[1] + m[a][2] * o[2]; };
        for (V3& h : s.cell) strain(h);
        if (event == 3) for (V3& x : s.x) strain(x);
      }
      if (event == 5 && s.x.size() > 1) { s.x.erase(s.x.begin() + long(some)); s.z.erase(s.z.begin() + long(some)); }
      if (event == 6) { V3 x = s.x[some]; for (double& q : x) q += uniform(0.7, 1.5); s.x.push_back(x); s.z.push_back(14); }
      if (event == 7) { const size_t other = rng() % s.x.size(); std::swap(s.x[some], s.x[other]); if (rng() % 2) std::swap(s.z[some], s.z[other]); }
      std::vector<int> order;
      for (int z : s.z) order.push_back(z == 14);
      if (t > 200) for (int& o : order) o = 1 - o;
      const auto& e = list.update(s, rc, ordered ? &order : nullptr);
      ++calls;
      wrong = compare(s, rc, e, list.first(), ordered ? &order : nullptr);
    }
    check(std::string(c.name) + (ordered ? ", sorted by element" : "") + ": " + std::to_string(calls) + " structures, " + std::to_string(list.built) + " searches" + (wrong.empty() ? "" : ": step " + std::to_string(t) + ", " + wrong),
          wrong.empty() && list.built < calls / 2);
  }
  // A cell that changes in every step, and the first steps after it.
  Structure s = start(cases[3]);
  NeighbourList list;
  std::string wrong;
  for (int t = 0; t < 40 && wrong.empty(); ++t) {
    if (t < 20) for (V3& h : s.cell) for (double& q : h) q *= 1.002;
    for (V3& x : s.x) x[1] += 0.01;
    wrong = compare(s, rc, list.update(s, rc), list.first(), nullptr);
  }
  check("a cell that changes in every step " + wrong, wrong.empty());
  // Two atoms just inside half the margin, towards each other.
  Structure two;
  two.z = {1, 1}; two.x = {{{0, 0, 0}}, {{5.499, 0, 0}}};
  NeighbourList near;
  near.update(two, rc); near.update(two, rc);
  two.x[0][0] += 0.2499; two.x[1][0] -= 0.2499;
  check("both atoms moved by nearly half the margin", near.update(two, rc).size() == 2 && near.built == 2);
  two.x[1][0] = two.x[0][0];
  bool told = false;
  try { near.update(two, rc); } catch (const std::exception& e) { told = std::string(e.what()).find("same place") != std::string::npos; }
  check("two atoms at the same place are named", told);
  // Dense enough for the cutoff, too dense for the wide list.
  Structure dense;
  dense.z = {1}; dense.x = {{{0, 0, 0}}}; dense.periodic = {{true, true, true}};
  for (size_t d = 0; d < 3; ++d) dense.cell[d][d] = 0.225;
  NeighbourList tight;
  size_t first = tight.update(dense, rc).size(), second = 0;
  try { second = tight.update(dense, rc).size(); } catch (const std::exception& e) { std::printf("     %s\n", e.what()); }
  check("a structure accepted once is accepted again", first > 0 && first == second);
}

struct Off { double energy = 0, force = 0, stress = 0; };
static void worst(Off& o, const Result& a, const Result& b) {
  o.energy = std::max(o.energy, std::abs(a.energy - b.energy) / double(b.forces.size()));
  for (size_t i = 0; i < b.forces.size(); ++i) for (size_t k = 0; k < 3; ++k) o.force = std::max(o.force, std::abs(a.forces[i][k] - b.forces[i][k]));
  for (size_t i = 0; i < 3; ++i) for (size_t k = 0; k < 3; ++k) o.stress = std::max(o.stress, std::abs(a.stress[i][k] - b.stress[i][k]));
}
// Atoms about a lattice, so that none meet: steps, wrapping, a new cell.
static void structures(int steps, const std::function<void(const Structure&, bool)>& take) {
  const std::vector<Case> some = {
    {"cell shorter than the cutoff", 2, {{{0, 2.7, 2.7}, {2.7, 0, 2.7}, {2.7, 2.7, 0}}}, {{true, true, true}}},
    {"triclinic", 8, {{{5.4, 0, 0}, {1.2, 5.6, 0}, {-0.8, 0.9, 5.2}}}, {{true, true, true}}},
    {"slab", 8, {{{5.4, 0, 0}, {1.2, 5.6, 0}, {0, 0, 0}}}, {{true, true, false}}},
    {"molecule", 8, {{{5.4, 0, 0}, {0, 5.4, 0}, {0, 0, 5.4}}}, {{false, false, false}}},
  };
  for (const Case& c : some) {
    Structure s;
    s.cell = c.cell; s.periodic = c.periodic;
    for (int i = 0; i < c.atoms; ++i) {
      const double f[3] = {c.atoms == 2 ? 0.25 * i : 0.5 * (i & 1), c.atoms == 2 ? 0.25 * i : 0.5 * (i >> 1 & 1), c.atoms == 2 ? 0.25 * i : 0.5 * (i >> 2)};
      V3 x{{0, 0, 0}};
      for (size_t d = 0; d < 3; ++d) for (size_t k = 0; k < 3; ++k) x[k] += f[d] * (c.cell[d][d] || c.atoms == 2 ? c.cell[d][k] : k == d ? 5.4 : 0.0);
      s.x.push_back(x); s.z.push_back(i % 3 == 1 ? 1 : 14);
    }
    const Structure site = s;
    for (int t = 0; t < steps; ++t) {
      for (size_t i = 0; i < s.x.size(); ++i) for (size_t k = 0; k < 3; ++k) s.x[i][k] += uniform(-0.03, 0.03) - 0.02 * (s.x[i][k] - site.x[i][k]) * (t < steps / 2);
      if (t == steps / 2) for (V3& x : s.x) x = image(c, s, x, int(rng() % 3), 1);
      if (t == 3 * steps / 4) { for (V3& h : s.cell) for (double& q : h) q *= 1.01; for (V3& x : s.x) for (double& q : x) q *= 1.01; }
      take(s, t == 0);
    }
  }
}

// The small models have less channels than the card's program takes, or than
// published models have.  The same model with C channels and K hidden radial
// functions: numbers of the same size at random, for both evaluators.
static std::shared_ptr<const Model> widened(const Model& from, int C, int K) {
  Model m = from;
  const int old = from.channels, k = int(from.interactions[0].net.w.back().cols());
  const auto fill = [&](auto& w, Eigen::Index rows, Eigen::Index cols, Eigen::Index terms, Eigen::Index termsOld) {
    const double size = std::sqrt(w.squaredNorm() / double(w.size()) * double(termsOld) / double(terms));
    w.resize(rows, cols);
    for (Eigen::Index q = 0; q < w.size(); ++q) w.data()[q] = size * uniform(-1.7, 1.7);
  };
  m.channels = C;
  fill(m.embedding, C, m.embedding.cols(), 1, 1);
  for (Interaction& I : m.interactions) {
    for (Mat& w : I.up) fill(w, C, C, C, old);
    for (Mat& w : I.linear) fill(w, C, w.cols() / old * C, C, old);
    for (auto& l : I.skip) for (Mat& w : l) fill(w, C, C, C, old);
    fill(I.net.w.back(), I.net.w.back().rows() / old * C, K, K, k);
    Mat& before = I.net.w[I.net.w.size() - 2];
    fill(before, K, before.cols(), 1, 1);
  }
  for (Product& p : m.products) {
    for (Mat& w : p.contraction.coef) fill(w, C, w.cols(), 1, 1);
    for (Mat& w : p.linear) fill(w, C, C, C, old);
  }
  for (Readout& r : m.readouts) {
    if (r.linear.size()) fill(r.linear, C, 1, C, old);
    if (r.hidden.size()) fill(r.hidden, r.hidden.rows(), C, C, old);
  }
  return std::make_shared<const Model>(std::move(m));
}

int main(int argc, char** argv) {
  const std::string mode = argc > 1 ? argv[1] : "";
  if (mode == "list") { walks(); return failed ? 1 : 0; }
  if (argc != 3) return 2;
  const auto m = std::make_shared<const Model>(argv[2]);
  Off o;
  if (mode == "kept") {
    const auto kept = Evaluator::create(m, false), single = Evaluator::create(m, true);
    Off f;
    structures(24, [&](const Structure& s, bool) {
      const Result fresh = Evaluator::create(m, false)->compute(s, true);
      worst(o, kept->compute(s, true), fresh);
      worst(f, single->compute(s, true), fresh);
    });
    std::printf("     double %.1e eV %.1e eV/A %.1e eV/A^3, single %.1e %.1e %.1e\n", o.energy, o.force, o.stress, f.energy, f.force, f.stress);
    check("a kept list gives the numbers of a fresh evaluator", o.energy < 1e-11 && o.force < 1e-10 && o.stress < 1e-11);
    check("also in single precision", f.energy < 2e-6 && f.force < 5e-5 && f.stress < 1e-6);
    return failed ? 1 : 0;
  }
  const auto original = m;
  const std::vector<std::pair<int, int>> sizes = {{8, 8}, {24, 16}, {64, 64}, {128, 64}};
  for (const auto& size : sizes) {
    const auto w = widened(*original, size.first, size.second);
    std::unique_ptr<Evaluator> card;
    try {
      card = createOnCard(w, mode == "host");
    } catch (const eccegpu::Error& e) {
      std::printf("%s\n", e.what());
      return e.absent ? 77 : 1;
    }
    const auto exact = Evaluator::create(w, false);
    double net = 0, top = 0;
    o = Off();
    structures(mode == "host" ? 8 : 16, [&](const Structure& s, bool) {
      const Result r = card->compute(s, true), x = exact->compute(s, true);
      worst(o, r, x);
      o.energy = std::max(o.energy, std::abs(card->compute(s, false).energy - x.energy) / double(s.x.size()));
      for (size_t k = 0; k < 3; ++k) { double q = 0; for (const V3& f : r.forces) q += f[k], top = std::max(top, std::abs(f[k])); net = std::max(net, std::abs(q)); }
    });
    std::printf("     %s, %d channels, %d radial functions: errors %.1e eV per atom, %.1e eV/A, %.1e eV/A^3; forces up to %.1e, their sum %.1e\n",
                card->simd(), size.first, size.second, o.energy, o.force, o.stress, top, net);
    check("energy, forces and stress of double precision", top > 1e-4 && o.energy < 5e-7 && o.force < 1e-5 * top && o.stress < 1e-6 * top);
    check("the forces sum to zero", net < 1e-10 * top);
  }
  return failed ? 1 : 0;
}
