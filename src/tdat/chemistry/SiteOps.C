#include "tdat/SiteOps.H"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <random>
#include <sstream>

using std::string;
using std::vector;

namespace siteops {
namespace {

double dot(const double* a, const double* b)
{ return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }

void cross(const double* a, const double* b, double* c)
{
  c[0] = a[1]*b[2] - a[2]*b[1];
  c[1] = a[2]*b[0] - a[0]*b[2];
  c[2] = a[0]*b[1] - a[1]*b[0];
}

// r = f0 v0 + f1 v1 + f2 v2  ->  f = r inv
double invert(const double v[3][3], double inv[3][3])
{
  double c[3][3];
  cross(v[1], v[2], c[0]);
  cross(v[2], v[0], c[1]);
  cross(v[0], v[1], c[2]);
  const double det = dot(v[0], c[0]);
  for (int i = 0; i < 3; i++)
    for (int k = 0; k < 3; k++)
      inv[k][i] = fabs(det) > 1e-12 ? c[i][k] / det : 0;
  return fabs(det);
}

void toFrac(const double inv[3][3], const double* r, double* f)
{
  for (int i = 0; i < 3; i++)
    f[i] = r[0]*inv[0][i] + r[1]*inv[1][i] + r[2]*inv[2][i];
}

void toCart(const double v[3][3], const double* f, double* r)
{
  for (int k = 0; k < 3; k++)
    r[k] = f[0]*v[0][k] + f[1]*v[1][k] + f[2]*v[2][k];
}

bool fail(string* err, const string& text)
{
  if (err) *err = text;
  return false;
}

string trimmed(const string& s)
{
  const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
  return a == string::npos ? "" : s.substr(a, b - a + 1);
}

string lower(string s)
{
  for (char& c : s) c = tolower((unsigned char)c);
  return s;
}

vector<string> words(string s)
{
  std::replace(s.begin(), s.end(), ',', ' ');
  std::istringstream in(s);
  vector<string> out;
  for (string w; in >> w;) out.push_back(w);
  return out;
}

bool isNub(const Atom& a) { return lower(a.symbol) == "nub"; }

// Distance to the nearest surface.
double clearance(const vector<Atom>& atoms, const Metric& m, const double* x)
{
  double best = 1e30;
  for (const Atom& a : atoms)
    if (!isNub(a)) best = std::min(best, m.distance(x, a.xyz) - a.radius);
  return best;
}

// Solve the 4x4 system by elimination; false when it is singular.
bool solve4(double a[4][5], double* x)
{
  for (int c = 0; c < 4; c++) {
    int p = c;
    for (int r = c + 1; r < 4; r++) if (fabs(a[r][c]) > fabs(a[p][c])) p = r;
    if (fabs(a[p][c]) < 1e-9) return false;
    for (int k = 0; k < 5; k++) std::swap(a[c][k], a[p][k]);
    for (int r = 0; r < 4; r++) {
      if (r == c) continue;
      const double f = a[r][c] / a[c][c];
      for (int k = c; k < 5; k++) a[r][k] -= f * a[c][k];
    }
  }
  for (int i = 0; i < 4; i++) x[i] = a[i][4] / a[i][i];
  return true;
}

// The largest clearance about x: a shrinking local grid, then the point at
// the same clearance from every atom it touches (the grid alone stalls on
// the ridges between two atoms).  Images are atoms of their own here: in a
// small cell a void touches several images of one atom.
double refine(const vector<Atom>& all, const Metric& m, double* x, double step)
{
  struct Ball { double c[3], r; };
  vector<Ball> balls;
  // Only what can touch while x moves by at most 3 steps.
  const double reach = clearance(all, m, x) + 6 * step;
  vector<double> v;
  for (const Atom& a : all) {
    if (isNub(a)) continue;
    m.images(x, a.xyz, reach + a.radius, v);
    for (size_t i = 0; i + 2 < v.size(); i += 3)
      balls.push_back({{x[0] + v[i], x[1] + v[i+1], x[2] + v[i+2]}, a.radius});
  }
  auto gap = [&](const Ball& a, const double* p, double* d) {
    for (int q = 0; q < 3; q++) d[q] = p[q] - a.c[q];
    return sqrt(dot(d, d));
  };
  auto clear = [&](const double* p) {
    double least = 1e30, d[3];
    for (const Ball& a : balls) least = std::min(least, gap(a, p, d) - a.r);
    return least;
  };
  double best = clear(x);
  const double x0[3] = {x[0], x[1], x[2]};
  for (double h = step / 2; h > 1e-4;) {
    double c[3] = {x[0], x[1], x[2]};
    bool moved = false;
    for (int i = -2; i <= 2; i++)
      for (int j = -2; j <= 2; j++)
        for (int k = -2; k <= 2; k++) {
          double t[3] = {c[0] + i*h, c[1] + j*h, c[2] + k*h}, d[3];
          for (int q = 0; q < 3; q++) d[q] = t[q] - x0[q];
          if (dot(d, d) > 9 * step * step) continue;
          const double g = clear(t);
          if (g > best + 1e-9) {
            best = g;
            for (int q = 0; q < 3; q++) x[q] = t[q];
            moved = true;
          }
        }
    if (!moved) h *= 0.5;
  }
  for (double tol : {0.01, 0.03, 0.1, 0.2}) {
    double y[3] = {x[0], x[1], x[2]};
    bool ok = true;
    for (int it = 0; it < 12 && ok; it++) {
      double n[4][5] = {{0}}, R = clear(y);
      for (const Ball& a : balls) {
        double w[3];
        const double d = gap(a, y, w);
        if (d - a.r > R + tol || d < 1e-6) continue;
        const double row[5] = {w[0]/d, w[1]/d, w[2]/d, -1, R - (d - a.r)};
        for (int i = 0; i < 4; i++)
          for (int k = 0; k < 5; k++) n[i][k] += row[i] * row[k];
      }
      double s[4];
      ok = solve4(n, s) && dot(s, s) < step * step;
      for (int q = 0; ok && q < 3; q++) y[q] += s[q];
      if (ok && dot(s, s) < 1e-20) break;
    }
    double off[3] = {y[0] - x0[0], y[1] - x0[1], y[2] - x0[2]};
    if (!ok || dot(off, off) > 9 * step * step) continue;
    const double g = clear(y);
    if (g > best - 1e-9) {
      best = g;
      for (int q = 0; q < 3; q++) x[q] = y[q];
    }
  }
  return best;
}

}  // namespace

Metric::Metric(const double cell[3][3])
{
  for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) p_v[i][k] = cell[i][k];
  p_volume = invert(p_v, p_inv);
  p_safe = 0;
  if (!valid()) return;
  // Short vectors of the same lattice: then the nearest image is at most one
  // vector away from the wrapped one, however skewed the cell was given.
  for (int it = 0; it < 1000; it++) {
    bool changed = false;
    for (int j = 0; j < 3; j++) {
      const int a = (j + 1) % 3, b = (j + 2) % 3;
      double best[3] = {p_v[j][0], p_v[j][1], p_v[j][2]};
      const double was = dot(best, best);
      for (int p = -1; p <= 1; p++)
        for (int q = -1; q <= 1; q++) {
          double t[3];
          for (int k = 0; k < 3; k++) t[k] = p_v[j][k] + p*p_v[a][k] + q*p_v[b][k];
          if (dot(t, t) < dot(best, best) - 1e-9 * was)
            for (int k = 0; k < 3; k++) best[k] = t[k];
        }
      if (dot(best, best) < was - 1e-9 * was) {
        for (int k = 0; k < 3; k++) p_v[j][k] = best[k];
        changed = true;
      }
    }
    if (!changed) break;
  }
  invert(p_v, p_inv);
  p_safe = 0.5 * sqrt(std::min({dot(p_v[0], p_v[0]), dot(p_v[1], p_v[1]),
                                dot(p_v[2], p_v[2])}));
}

double Metric::distance(const double a[3], const double b[3], double* vec) const
{
  double r[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, f[3], w[3];
  toFrac(p_inv, r, f);
  for (int k = 0; k < 3; k++) f[k] -= floor(f[k] + 0.5);
  toCart(p_v, f, w);
  double best[3] = {w[0], w[1], w[2]}, d2 = dot(w, w);
  // Within half the shortest lattice vector no image can be nearer.
  if (d2 > p_safe * p_safe)
    for (int i = -1; i <= 1; i++)
      for (int j = -1; j <= 1; j++)
        for (int k = -1; k <= 1; k++) {
          double t[3];
          for (int q = 0; q < 3; q++)
            t[q] = w[q] + i*p_v[0][q] + j*p_v[1][q] + k*p_v[2][q];
          const double e = dot(t, t);
          if (e < d2) {
            d2 = e;
            for (int q = 0; q < 3; q++) best[q] = t[q];
          }
        }
  if (vec) for (int q = 0; q < 3; q++) vec[q] = best[q];
  return sqrt(d2);
}

void Metric::images(const double a[3], const double b[3], double reach,
                    vector<double>& out) const
{
  out.clear();
  double w[3], c[3];
  distance(a, b, w);
  if (dot(w, w) > reach * reach) return;
  int n[3];
  for (int i = 0; i < 3; i++) {
    cross(p_v[(i+1) % 3], p_v[(i+2) % 3], c);
    n[i] = (int)ceil(2 * reach * sqrt(dot(c, c)) / p_volume);
  }
  for (int i = -n[0]; i <= n[0]; i++)
    for (int j = -n[1]; j <= n[1]; j++)
      for (int k = -n[2]; k <= n[2]; k++) {
        double t[3];
        for (int q = 0; q < 3; q++)
          t[q] = w[q] + i*p_v[0][q] + j*p_v[1][q] + k*p_v[2][q];
        if (dot(t, t) <= reach * reach) out.insert(out.end(), t, t + 3);
      }
}

bool matches(const Atom& a, const string& list)
{
  if (isNub(a)) return false;
  const string sym = lower(a.symbol), label = lower(trimmed(a.label)).substr(0, 4);
  for (const string& given : words(list)) {
    const string w = lower(given);
    if (w == "any" || w == "*" || w == sym) return true;
    if (!label.empty() && w.substr(0, 4) == label) return true;
  }
  return false;
}

bool select(const vector<Atom>& atoms, const double cell[3][3], const Rule& rule,
            vector<int>& out, string* err)
{
  out.clear();
  const Metric m(cell);
  if (!m.valid()) return fail(err, "The structure has no cell.");
  if (words(rule.what).empty())
    return fail(err, "Name the sites: a site label (Al1) or an element (Al).");
  const bool ruled = !words(rule.near).empty();
  if (ruled && rule.dmax > 0 && rule.dmax < rule.dmin)
    return fail(err, "The largest distance is smaller than the smallest one.");
  vector<int> refs;
  int named = 0;
  for (size_t i = 0; ruled && i < atoms.size(); i++)
    if (matches(atoms[i], rule.near)) refs.push_back((int)i);
  if (ruled && refs.empty())
    return fail(err, "The structure has no atom " + trimmed(rule.near) +
                     " to measure the distance to.");
  for (size_t i = 0; i < atoms.size(); i++) {
    if (!matches(atoms[i], rule.what)) continue;
    named++;
    double d = 1e30;
    for (int r : refs)
      if (r != (int)i) d = std::min(d, m.distance(atoms[i].xyz, atoms[r].xyz));
    if (ruled && (d < rule.dmin || (rule.dmax > 0 && d > rule.dmax))) continue;
    out.push_back((int)i);
  }
  if (!named)
    return fail(err, "The structure has no site " + trimmed(rule.what) + ".");
  if (out.empty())
    return fail(err, "None of the " + std::to_string(named) + " sites " +
                     trimmed(rule.what) + " fits the distance rule.");
  return true;
}

bool countOf(const string& text, int available, int& n, string* err)
{
  const string t = lower(trimmed(text));
  if (t.empty() || t == "all") {
    n = available;
    return true;
  }
  char* end = 0;
  const double v = strtod(t.c_str(), &end);
  const string rest = trimmed(end);
  if (end == t.c_str() || !std::isfinite(v) || v <= 0 ||
      (rest != "" && rest != "%") || (rest.empty() && v != floor(v)))
    return fail(err, "How many: a whole number, a percentage (25%) or all.");
  if ((rest.empty() && v > available) || (rest == "%" && v > 100))
    return fail(err, "Only " + std::to_string(available) + " sites fit.");
  n = rest == "%" ? (int)floor(available * v / 100 + 0.5) : (int)v;
  if (n < 1)
    return fail(err, "That percentage of " + std::to_string(available) +
                     " sites is less than one site.");
  return true;
}

vector<int> pick(const vector<Atom>& atoms, const double cell[3][3],
                 const vector<int>& cand, int n, bool spread, unsigned seed,
                 double* closest)
{
  const Metric m(cell);
  const int M = (int)cand.size();
  n = std::max(0, std::min(n, M));
  std::mt19937 rng(seed);
  // Own shuffle: std::shuffle differs between standard libraries.
  vector<int> order(M);
  for (int i = 0; i < M; i++) order[i] = i;
  for (int i = M - 1; i > 0; i--) std::swap(order[i], order[rng() % (i + 1)]);

  auto dist = [&](int i, int j) {
    return m.distance(atoms[cand[i]].xyz, atoms[cand[j]].xyz);
  };
  auto least = [&](const vector<int>& s) {
    double d = 1e30;
    for (size_t i = 0; i < s.size(); i++)
      for (size_t j = 0; j < i; j++) d = std::min(d, dist(s[i], s[j]));
    return s.size() < 2 ? 0 : d;
  };
  vector<int> best(order.begin(), order.begin() + n);
  if (spread && n > 1 && n < M) {
    // Pair repulsion (d0/d)^12: its minimum has the largest smallest
    // distance, and it tells apart arrangements that share that distance.
    const bool table = M <= 3000;
    const double d0 = cbrt(m.volume() / n);
    auto repel = [&](int i, int j) {
      const double d = std::max(1e-3, dist(i, j)) / d0;
      return (float)std::min(1e30, pow(d, -12));
    };
    vector<float> u(table ? (size_t)M * M : 0, 0.f);
    for (int i = 0; table && i < M; i++)
      for (int j = 0; j < i; j++)
        u[(size_t)i*M + j] = u[(size_t)j*M + i] = repel(i, j);
    const int starts = !table ? 1 : std::min(M, M <= 300 ? 60 : 6);
    double bestE = 1e300;
    for (int s = 0; s < starts; s++) {
      vector<int> set(1, order[s]);
      vector<char> in(M, 0);
      vector<double> d(M, 1e30);
      in[order[s]] = 1;
      while ((int)set.size() < n) {          // farthest point next
        int far = -1;
        for (int o = 0; o < M; o++) {
          const int i = order[o];
          if (in[i]) continue;
          d[i] = std::min(d[i], dist(i, set.back()));
          if (far < 0 || d[i] > d[far] + 1e-6) far = i;
        }
        set.push_back(far);
        in[far] = 1;
      }
      if (!table) {
        best = set;
        break;
      }
      vector<double> pot(M, 0);
      for (int i = 0; i < M; i++) for (int j : set) pot[i] += u[(size_t)i*M + j];
      for (int sweep = 0; sweep < 50; sweep++) {   // move one at a time
        bool moved = false;
        for (int& a : set) {
          int to = -1;
          double gain = 1e-7 * (1 + pot[a]);
          for (int i = 0; i < M; i++) {
            if (in[i]) continue;
            const double g = pot[a] - (pot[i] - u[(size_t)i*M + a]);
            if (g > gain) { gain = g; to = i; }
          }
          if (to < 0) continue;
          for (int i = 0; i < M; i++)
            pot[i] += (double)u[(size_t)i*M + to] - u[(size_t)i*M + a];
          in[a] = 0;
          in[to] = 1;
          a = to;
          moved = true;
        }
        if (!moved) break;
      }
      double e = 0;
      for (int a : set) for (int b : set) e += a == b ? 0 : u[(size_t)a*M + b];
      if (e < bestE * (1 - 1e-6)) {
        bestE = e;
        best = set;
      }
    }
  }
  if (closest) *closest = least(best);
  vector<int> out;
  for (int i : best) out.push_back(cand[i]);
  std::sort(out.begin(), out.end());
  return out;
}

bool findVoids(const vector<Atom>& given, const double cell[3][3],
               double minRadius, vector<Void>& out, string* err, double* gridStep)
{
  out.clear();
  const Metric m(cell);
  if (!m.valid()) return fail(err, "The structure has no cell.");
  vector<Atom> atoms;
  vector<int> index;
  for (size_t i = 0; i < given.size(); i++)
    if (!isNub(given[i])) {
      atoms.push_back(given[i]);
      index.push_back((int)i);
    }
  if (atoms.empty()) return fail(err, "The structure has no atoms.");

  const double step = std::max(0.25, cbrt(m.volume() / 1e6));
  if (gridStep) *gridStep = step;
  int n[3];
  double inv[3][3];
  invert(cell, inv);
  for (int i = 0; i < 3; i++)
    n[i] = std::max(4, (int)ceil(sqrt(dot(cell[i], cell[i])) / step));
  const size_t total = (size_t)n[0] * n[1] * n[2];
  vector<float> g(total);
  // From one grid point to the next a distance changes by at most the step
  // taken, so an atom is measured again only when it could be the nearest.
  const size_t N = atoms.size();
  vector<double> low(N, -1e30);
  double path = 0, last[3] = {0, 0, 0};
  size_t nearest = 0;
  for (int i = 0; i < n[0]; i++)
    for (int jj = 0; jj < n[1]; jj++)
      for (int kk = 0; kk < n[2]; kk++) {
        const int j = i % 2 ? n[1] - 1 - jj : jj;
        const int k = (i * n[1] + jj) % 2 ? n[2] - 1 - kk : kk;
        const double f[3] = {(double)i/n[0], (double)j/n[1], (double)k/n[2]};
        double x[3];
        toCart(cell, f, x);
        path += sqrt((x[0]-last[0])*(x[0]-last[0]) + (x[1]-last[1])*(x[1]-last[1]) +
                     (x[2]-last[2])*(x[2]-last[2]));
        for (int q = 0; q < 3; q++) last[q] = x[q];
        double best = m.distance(x, atoms[nearest].xyz) - atoms[nearest].radius;
        for (size_t a = 0; a < N; a++) {
          if (low[a] - path > best) continue;
          const double c = m.distance(x, atoms[a].xyz) - atoms[a].radius;
          low[a] = c + path;
          if (c < best) { best = c; nearest = a; }
        }
        g[((size_t)i*n[1] + j)*n[2] + k] = (float)best;
      }

  struct Seed { double g; int c[3]; };
  vector<Seed> seeds;
  double diag = 0;       // a maximum is at most half a grid cell away
  for (int i = 0; i < 3; i++) diag += sqrt(dot(cell[i], cell[i])) / n[i] / 2;
  for (int i = 0; i < n[0]; i++)
    for (int j = 0; j < n[1]; j++)
      for (int k = 0; k < n[2]; k++) {
        const float here = g[((size_t)i*n[1] + j)*n[2] + k];
        if (here < minRadius - diag) continue;
        bool top = true;
        for (int a = -1; a <= 1 && top; a++)
          for (int b = -1; b <= 1 && top; b++)
            for (int c = -1; c <= 1 && top; c++)
              top = g[((size_t)((i+a+n[0]) % n[0])*n[1] + (j+b+n[1]) % n[1])*n[2]
                      + (k+c+n[2]) % n[2]] <= here;
        if (top) seeds.push_back({here, {i, j, k}});
      }
  std::sort(seeds.begin(), seeds.end(),
            [](const Seed& a, const Seed& b) { return a.g > b.g; });
  if (seeds.size() > 2000) seeds.resize(2000);

  vector<Void> all;
  for (const Seed& s : seeds) {
    Void v;
    double f[3];
    for (int q = 0; q < 3; q++) f[q] = (double)s.c[q] / n[q];
    toCart(cell, f, v.xyz);
    v.radius = refine(atoms, m, v.xyz, step);
    if (v.radius < minRadius) continue;
    toFrac(inv, v.xyz, v.frac);
    for (int q = 0; q < 3; q++) {
      v.frac[q] -= floor(v.frac[q]);
      if (v.frac[q] > 1 - 1e-6) v.frac[q] = 0;
    }
    toCart(cell, v.frac, v.xyz);
    all.push_back(v);
  }
  // Equal voids in the order of their positions, so the list is the same
  // whichever grid point found them.
  std::sort(all.begin(), all.end(), [](const Void& a, const Void& b) {
    const long ra = lround(a.radius * 1e4), rb = lround(b.radius * 1e4);
    if (ra != rb) return ra > rb;
    for (int q = 0; q < 3; q++) {
      const long fa = lround(a.frac[q] * 1e4), fb = lround(b.frac[q] * 1e4);
      if (fa != fb) return fa < fb;
    }
    return false;
  });
  for (Void& v : all) {
    bool inside = false;
    for (const Void& o : out)
      if (m.distance(o.xyz, v.xyz) < 1.0) { inside = true; break; }
    if (inside) continue;
    v.nearest = 1e30;
    for (size_t a = 0; a < N; a++) {
      const double d = m.distance(v.xyz, atoms[a].xyz);
      v.nearest = std::min(v.nearest, d);
      if (d - atoms[a].radius < v.radius + 0.02) v.touching.push_back(index[a]);
    }
    out.push_back(v);
  }
  if (out.empty())
    return fail(err, "No void takes a sphere of that radius.");
  return true;
}

string groupHead(const string& group, int* hydrogens)
{
  const string t = trimmed(group);
  size_t p = 0;
  if (t.empty() || !isupper((unsigned char)t[0])) return "";
  p = 1;
  if (p < t.size() && islower((unsigned char)t[p])) p++;
  const string head = t.substr(0, p);
  int h = 0;
  if (p < t.size()) {
    if (t[p] != 'H') return "";
    h = 1;
    if (++p < t.size()) {
      if (t[p] < '1' || t[p] > '3' || p + 1 != t.size()) return "";
      h = t[p] - '0';
    }
  }
  if (hydrogens) *hydrogens = h;
  return head;
}

double xhLength(const string& symbol)
{
  return symbol == "O" ? 0.96 : symbol == "N" ? 1.01 : symbol == "C" ? 1.09
       : symbol == "F" ? 0.92 : symbol == "Si" ? 1.48 : symbol == "S" ? 1.34
       : symbol == "Al" ? 1.60 : symbol == "P" ? 1.42 : 1.6;
}

bool attach(const vector<Atom>& atoms, const double cell[3][3], int i,
            const string& group, double bond, vector<Atom>& added, string* err)
{
  added.clear();
  const Metric m(cell);
  if (!m.valid()) return fail(err, "The structure has no cell.");
  int nh = 0;
  const string head = groupHead(group, &nh);
  if (head.empty())
    return fail(err, "A group is an element with up to three H: H, F, OH, OH2, NH3, CH3.");
  auto room = [&](const double* x) {       // to every atom but the site's own
    double d = 1e30;
    for (size_t a = 0; a < atoms.size(); a++)
      if ((int)a != i && !isNub(atoms[a])) d = std::min(d, m.distance(x, atoms[a].xyz));
    return d;
  };
  const double* site = atoms[i].xyz;
  const int S = 2000;
  double best = -1, dir[3] = {0, 0, 1};
  for (int s = 0; s < S; s++) {
    const double z = 1 - (2*s + 1.0)/S, r = sqrt(1 - z*z), a = 2.399963229728653 * s;
    const double u[3] = {r*cos(a), r*sin(a), z};
    const double x[3] = {site[0] + bond*u[0], site[1] + bond*u[1], site[2] + bond*u[2]};
    const double d = room(x);
    if (d > best + 1e-9) {
      best = d;
      for (int q = 0; q < 3; q++) dir[q] = u[q];
    }
  }
  Atom x;
  x.symbol = head;
  for (int q = 0; q < 3; q++) x.xyz[q] = site[q] + bond*dir[q];
  added.push_back(x);
  if (!nh) return true;
  // The hydrogens of the head atom, tetrahedral to the new bond, turned to
  // where they have most room.
  double e1[3], e2[3];
  const double ax[3] = {fabs(dir[0]) < 0.8 ? 1.0 : 0.0, fabs(dir[0]) < 0.8 ? 0.0 : 1.0, 0};
  cross(dir, ax, e1);
  const double l = sqrt(dot(e1, e1));
  for (double& c : e1) c /= l;
  cross(dir, e1, e2);
  const double b = xhLength(head), along = b / 3, side = b * sqrt(8.0) / 3;
  vector<Atom> hs;
  best = -1;
  for (int t = 0; t < 72; t++) {
    vector<Atom> trial;
    double least = 1e30;
    for (int h = 0; h < nh; h++) {
      const double a = 2 * M_PI * (t / 72.0 + h / 3.0);
      Atom y;
      y.symbol = "H";
      for (int q = 0; q < 3; q++)
        y.xyz[q] = x.xyz[q] + along*dir[q] + side*(cos(a)*e1[q] + sin(a)*e2[q]);
      least = std::min(least, room(y.xyz));
      trial.push_back(y);
    }
    if (least > best + 1e-9) {
      best = least;
      hs = trial;
    }
  }
  added.insert(added.end(), hs.begin(), hs.end());
  return true;
}

}  // namespace siteops
