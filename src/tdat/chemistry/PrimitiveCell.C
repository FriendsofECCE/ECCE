#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

#include "tdat/PrimitiveCell.H"

namespace primitivecell {
namespace {

// Lengths and cosines that count as equal, relative.  The k-paths of the band
// structures (parsers/pw_lattice.py) accept 2e-3.
const double ALIKE = 1e-3;

struct Vec {
  double v[3];
  double& operator[](int i) { return v[i]; }
  double operator[](int i) const { return v[i]; }
};

double dot(const Vec& a, const Vec& b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
double length(const Vec& a) { return std::sqrt(dot(a, a)); }
Vec cross(const Vec& a, const Vec& b)
{
  return {{ a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0] }};
}
Vec plus(const Vec& a, const Vec& b, double times = 1)
{
  return {{ a[0] + times*b[0], a[1] + times*b[1], a[2] + times*b[2] }};
}
double cosine(const Vec& a, const Vec& b) { return dot(a, b) / (length(a) * length(b)); }
bool alike(double p, double q) { return std::fabs(p - q) <= ALIKE * std::max(1.0, std::fabs(p)); }

struct Basis {
  Vec r[3];
  double volume() const { return dot(r[0], cross(r[1], r[2])); }
  Vec cartesian(const Vec& f) const
  {
    return plus(plus({{ f[0]*r[0][0], f[0]*r[0][1], f[0]*r[0][2] }}, r[1], f[1]), r[2], f[2]);
  }
  Vec reciprocal(int i) const
  {
    const double w = 1 / volume();
    const Vec c = cross(r[(i + 1) % 3], r[(i + 2) % 3]);
    return {{ w*c[0], w*c[1], w*c[2] }};
  }
  Vec fractional(const Vec& x) const
  {
    return {{ dot(x, reciprocal(0)), dot(x, reciprocal(1)), dot(x, reciprocal(2)) }};
  }
};

double wrapped(double f) { return f - std::floor(f); }

// Atoms by place, so that "is there one here" doesn't look at all of them.
class Places {
 public:
  Places(const Basis& cell, const std::vector<Vec>& f, const std::vector<int>& kind, double tolerance)
    : p_cell(cell), p_f(f), p_kind(kind), p_tolerance(tolerance),
      p_n(std::max(1, (int)std::cbrt((double)f.size()))), p_bins(p_n * p_n * p_n)
  {
    for (int k = 0; k < 3; k++) p_reach[k] = tolerance * length(cell.reciprocal(k));
    for (size_t i = 0; i < f.size(); i++) {
      int b[3];
      for (int k = 0; k < 3; k++) b[k] = std::min(p_n - 1, (int)(wrapped(f[i][k]) * p_n));
      p_bins[(b[0] * p_n + b[1]) * p_n + b[2]].push_back((int)i);
    }
  }
  // The nearest atom of the kind within the tolerance of f, or -1.
  int at(const Vec& f, int kind) const
  {
    int best = -1;
    double nearest = p_tolerance;
    visit(f, kind, [&](int j, double r) { if (r <= nearest) { nearest = r; best = j; } });
    return best;
  }
  template <class Use> void visit(const Vec& f, int kind, Use use) const
  {
    int lo[3], hi[3];
    for (int k = 0; k < 3; k++) {
      lo[k] = (int)std::floor((f[k] - p_reach[k]) * p_n);
      hi[k] = std::min(lo[k] + p_n - 1, (int)std::floor((f[k] + p_reach[k]) * p_n));
    }
    for (int x = lo[0]; x <= hi[0]; x++)
      for (int y = lo[1]; y <= hi[1]; y++)
        for (int z = lo[2]; z <= hi[2]; z++)
          for (int j : p_bins[(turn(x) * p_n + turn(y)) * p_n + turn(z)]) {
            if (p_kind[j] != kind) continue;
            Vec d;
            for (int k = 0; k < 3; k++) {
              d[k] = f[k] - p_f[j][k];
              d[k] -= std::floor(d[k] + 0.5);
            }
            const double r = length(p_cell.cartesian(d));
            if (r <= p_tolerance) use(j, r);
          }
  }

 private:
  int turn(int b) const { return ((b % p_n) + p_n) % p_n; }
  const Basis& p_cell;
  const std::vector<Vec>& p_f;
  const std::vector<int>& p_kind;
  double p_tolerance, p_reach[3];
  int p_n;
  std::vector<std::vector<int> > p_bins;
};

// The translations found so far, as whole numbers of 1/g of the cell's
// vectors: a triangular basis, so membership is exact and nothing drifts.
class Translations {
 public:
  explicit Translations(long g) : p_g(g)
  {
    for (int i = 0; i < 3; i++)
      for (int k = 0; k < 3; k++) p_row[i][k] = i == k ? g : 0;
  }
  bool has(const long t[3]) const
  {
    long v[3] = { t[0], t[1], t[2] };
    for (int i = 0; i < 3; i++) {
      if (v[i] % p_row[i][i]) return false;
      const long q = v[i] / p_row[i][i];
      for (int k = i; k < 3; k++) v[k] -= q * p_row[i][k];
    }
    return true;
  }
  void add(const long t[3])
  {
    long v[3] = { t[0], t[1], t[2] };
    for (int i = 0; i < 3; i++) {
      while (v[i] != 0) {
        const long q = p_row[i][i] / v[i];
        for (int k = i; k < 3; k++) {
          p_row[i][k] -= q * v[k];
          std::swap(p_row[i][k], v[k]);
        }
      }
      if (p_row[i][i] < 0) for (int k = i; k < 3; k++) p_row[i][k] = -p_row[i][k];
      // Every g of a vector is a translation, so the numbers can stay small.
      for (int k = i + 1; k < 3; k++) { p_row[i][k] %= p_g; v[k] %= p_g; }
    }
  }
  long count() const { return p_g / p_row[0][0] * (p_g / p_row[1][1]) * (p_g / p_row[2][2]); }
  Vec fraction(int i) const
  {
    return {{ (double)p_row[i][0] / p_g, (double)p_row[i][1] / p_g, (double)p_row[i][2] / p_g }};
  }
  // The shortest translation along vector i of the cell, as a part of it.
  double along(int i) const
  {
    for (long n = 1; n < p_g; n++) {
      long t[3] = { 0, 0, 0 };
      t[i] = n;
      if (p_g % n == 0 && has(t)) return (double)n / p_g;
    }
    return 1;
  }

 private:
  long p_g, p_row[3][3];
};

// Shortest vectors first; what is left cannot be shortened by the others.
void reduce(Basis& b)
{
  for (int round = 0; round < 1000; round++) {
    std::sort(b.r, b.r + 3, [](const Vec& p, const Vec& q) { return dot(p, p) < dot(q, q); });
    Vec best = b.r[1];
    best = plus(best, b.r[0], -std::round(dot(best, b.r[0]) / dot(b.r[0], b.r[0])));
    if (dot(best, best) < dot(b.r[1], b.r[1]) * (1 - 1e-9)) { b.r[1] = best; continue; }
    // The nearest point of the net of the first two is within one step of the
    // rounded one.
    const Vec n = cross(b.r[0], b.r[1]);
    const double w = dot(n, n);
    const double p = std::round(dot(cross(b.r[2], b.r[1]), n) / w);
    const double q = std::round(dot(cross(b.r[0], b.r[2]), n) / w);
    best = b.r[2];
    for (int i = -1; i <= 1; i++)
      for (int j = -1; j <= 1; j++) {
        const Vec c = plus(plus(b.r[2], b.r[0], i - p), b.r[1], j - q);
        if (dot(c, c) < dot(best, best) * (1 - 1e-9)) best = c;
      }
    if (dot(best, best) >= dot(b.r[2], b.r[2]) * (1 - 1e-9)) return;
    b.r[2] = best;
  }
}

// The vectors a textbook would take for this lattice.
Basis usual(Basis b, const Basis& old)
{
  reduce(b);
  const double volume = std::fabs(b.volume());
  const Vec diagonal = plus(plus(old.r[0], old.r[1]), old.r[2]);

  // Three alike vectors at one angle: face-centred cubic (60 degrees),
  // body-centred cubic (109.47), rhombohedral.
  std::vector<Vec> all;
  for (int i = -2; i <= 2; i++)
    for (int j = -2; j <= 2; j++)
      for (int k = -2; k <= 2; k++)
        if (i || j || k) all.push_back(b.cartesian({{ (double)i, (double)j, (double)k }}));
  std::sort(all.begin(), all.end(), [](const Vec& p, const Vec& q) { return dot(p, p) < dot(q, q); });
  Basis found;
  double shortest = 0, most = 0;
  for (size_t i = 0; i < all.size(); i++) {
    const double li = length(all[i]);
    if (shortest > 0 && !alike(li / shortest, 1)) break;
    for (size_t j = i + 1; j < all.size() && alike(length(all[j]) / li, 1); j++) {
      const double c = cosine(all[i], all[j]);
      for (size_t k = j + 1; k < all.size() && alike(length(all[k]) / li, 1); k++) {
        if (!alike(c, cosine(all[i], all[k])) || !alike(c, cosine(all[j], all[k]))) continue;
        Basis t = {{ all[i], all[j], all[k] }};
        if (!alike(std::fabs(t.volume()) / volume, 1)) continue;
        // Of the equivalent choices the one towards the old cell's diagonal.
        const double towards = dot(plus(plus(all[i], all[j]), all[k]), diagonal);
        if (shortest > 0 && towards <= most + 1e-6 * std::fabs(most)) continue;
        if (t.volume() < 0) std::swap(t.r[1], t.r[2]);
        found = t;
        shortest = li;
        most = towards;
      }
    }
  }
  if (shortest > 0) return found;

  // Two alike vectors across a third: that one is c, and 60 becomes 120.
  for (int c = 0; c < 3; c++) {
    Vec p = b.r[(c + 1) % 3], q = b.r[(c + 2) % 3], z = b.r[c];
    if (!alike(length(p) / length(q), 1) || std::fabs(cosine(p, z)) > ALIKE
        || std::fabs(cosine(q, z)) > ALIKE) continue;
    const bool hexagonal = alike(std::fabs(cosine(p, q)), 0.5);
    if (hexagonal && cosine(p, q) > 0) q = plus(q, p, -1);
    if (dot(p, old.r[0]) < 0)
      for (int k = 0; k < 3; k++) { p[k] = -p[k]; q[k] = -q[k]; }
    Basis t = {{ p, q, z }};
    if (t.volume() < 0) for (int k = 0; k < 3; k++) t.r[2][k] = -z[k];
    return t;
  }

  // Any other: all angles acute, or none.
  const double sign = dot(b.r[0], b.r[1]) * dot(b.r[0], b.r[2]) * dot(b.r[1], b.r[2]);
  const double want = sign > 1e-6 * volume * volume ? 1 : -1;
  Basis best = b;
  double most_ok = -1e300;
  for (int flip = 0; flip < 4; flip++) {
    Basis t = b;
    for (int k = 0; k < 3; k++) {
      if (flip & 1) t.r[1][k] = -t.r[1][k];
      if (flip & 2) t.r[2][k] = -t.r[2][k];
    }
    double worst = 1e300;
    for (int i = 0; i < 3; i++) worst = std::min(worst, want * cosine(t.r[i], t.r[(i + 1) % 3]));
    if (worst > most_ok + 1e-9) { most_ok = worst; best = t; }
  }
  // Turning all three keeps the angles.
  if (best.volume() < 0)
    for (Vec& v : best.r) for (int k = 0; k < 3; k++) v[k] = -v[k];
  return best;
}

// The same shape with a along x and b in the xy plane.
Basis standard(const Basis& b)
{
  const double la = length(b.r[0]);
  const double bx = dot(b.r[1], b.r[0]) / la, by = std::sqrt(dot(b.r[1], b.r[1]) - bx*bx);
  const double cx = dot(b.r[2], b.r[0]) / la, cy = (dot(b.r[1], b.r[2]) - bx*cx) / by;
  return {{ {{ la, 0, 0 }}, {{ bx, by, 0 }}, {{ cx, cy, b.volume() / (la * by) }} }};
}

}  // namespace

Result find(const double cell[3][3], const std::vector<Atom>& atoms, double tolerance)
{
  Result out;
  Basis old;
  for (int i = 0; i < 3; i++)
    for (int k = 0; k < 3; k++) old.r[i][k] = out.cell[i][k] = cell[i][k];
  const int n = (int)atoms.size();
  if (n < 2 || !(std::fabs(old.volume()) > 1e-6)) return out;

  std::map<std::string, int> names;
  std::vector<int> kind(n), count;
  std::vector<Vec> f(n);
  for (int i = 0; i < n; i++) {
    kind[i] = names.emplace(atoms[i].kind, (int)names.size()).first->second;
    if (kind[i] == (int)count.size()) count.push_back(0);
    count[kind[i]]++;
    f[i] = old.fractional({{ atoms[i].xyz[0], atoms[i].xyz[1], atoms[i].xyz[2] }});
  }
  // The number of small cells in this one divides the number of each kind.
  long g = 0;
  for (int c : count) g = std::gcd(g, (long)c);
  if (g < 2) return out;
  const int rare = (int)(std::min_element(count.begin(), count.end()) - count.begin());
  const int first = (int)(std::find(kind.begin(), kind.end(), rare) - kind.begin());

  const Places places(old, f, kind, tolerance);
  Translations group(g);
  for (int j = 0; j < n; j++) {
    if (kind[j] != rare || j == first) continue;
    for (long m = 2; m <= g; m++) {
      if (g % m) continue;
      long t[3];
      Vec exact, off;
      for (int k = 0; k < 3; k++) {
        const double d = f[j][k] - f[first][k];
        const long whole = std::lround(d * m);
        t[k] = whole * (g / m);
        exact[k] = (double)whole / m;
        off[k] = d - exact[k];
      }
      if (length(old.cartesian(off)) > tolerance) continue;
      if (group.has(t)) break;
      bool maps = true;
      for (int i = 0; i < n && maps; i++) maps = places.at(plus(f[i], exact), kind[i]) >= 0;
      if (maps) { group.add(t); break; }
    }
  }
  const long times = group.count();
  if (times < 2 || n % times) return out;

  // A cell that was only repeated: the same directions, shorter.
  Basis small = old;
  double part = 1;
  for (int i = 0; i < 3; i++) {
    const double s = group.along(i);
    part *= s;
    for (int k = 0; k < 3; k++) small.r[i][k] *= s;
  }
  Basis placed = small;
  if (!alike(part * times, 1) || small.volume() < 0) {
    Basis raw;
    for (int i = 0; i < 3; i++) raw.r[i] = old.cartesian(group.fraction(i));
    small = usual(raw, old);
    placed = standard(small);
  }

  // Whole molecules first, so that the atoms kept belong together.
  std::vector<Vec> s(n);
  for (int i = 0; i < n; i++)
    s[i] = small.fractional({{ atoms[i].xyz[0], atoms[i].xyz[1], atoms[i].xyz[2] }});
  std::map<int, int> begins;
  for (int i = 0; i < n; i++) begins.emplace(atoms[i].group, i);
  std::vector<int> order(n);
  std::iota(order.begin(), order.end(), 0);
  std::stable_sort(order.begin(), order.end(), [&](int p, int q) {
    return begins[atoms[p].group] < begins[atoms[q].group]; });
  const Places inSmall(small, s, kind, 2 * tolerance);
  std::vector<int> stands(n, -1);
  std::map<int, int> members, keptOf;
  for (int i : order) {
    members[atoms[i].group]++;
    if (stands[i] >= 0) continue;
    keptOf[atoms[i].group]++;
    out.kept.push_back(i);
    inSmall.visit(s[i], kind[i], [&](int j, double) { if (stands[j] < 0) stands[j] = i; });
  }
  if ((long)out.kept.size() * times != n) { out.kept.clear(); return out; }
  std::sort(out.kept.begin(), out.kept.end());

  // A molecule kept whole moves as one; other atoms are folded one by one.
  std::map<int, Vec> centre;
  for (int i : out.kept) {
    Vec& c = centre.emplace(atoms[i].group, Vec{{ 0, 0, 0 }}).first->second;
    c = plus(c, s[i], 1.0 / members[atoms[i].group]);
  }
  for (int i : out.kept) {
    const int m = atoms[i].group;
    const Vec& by = members[m] == keptOf[m] ? centre[m] : s[i];
    Vec at = s[i];
    // An atom on a face belongs to the lower one, whatever the rounding.
    for (int k = 0; k < 3; k++)
      at[k] -= std::floor(by[k] + tolerance * length(small.reciprocal(k)));
    const Vec x = placed.cartesian(at);
    out.xyz.push_back({ x[0], x[1], x[2] });
  }
  for (int i = 0; i < 3; i++)
    for (int k = 0; k < 3; k++) out.cell[i][k] = placed.r[i][k];
  out.smaller = true;
  return out;
}

}
