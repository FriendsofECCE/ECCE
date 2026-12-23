#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <numeric>
#include <sstream>
  using namespace std;

#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/PolymerChain.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "tdat/TPerTab.H"

namespace {

const double PI = 3.14159265358979323846, DEG = PI / 180;
const double TORSION_LIMIT = 5, ANGLE_LIMIT = 3;    // degrees, for closure
const int MOST_UNITS = 15;

struct V {
  double x = 0, y = 0, z = 0;
  V operator+(const V& o) const { return V{x + o.x, y + o.y, z + o.z}; }
  V operator-(const V& o) const { return V{x - o.x, y - o.y, z - o.z}; }
  V operator*(double s) const { return V{x * s, y * s, z * s}; }
};
double dot(const V& a, const V& b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
V cross(const V& a, const V& b)
{
  return V{a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}
double len(const V& a) { return sqrt(dot(a, a)); }
V unitOf(const V& a) { return a * (1 / max(len(a), 1e-12)); }
V anyNormal(const V& a)
{
  return unitOf(cross(a, fabs(a.x) < 0.7 * len(a) ? V{1, 0, 0} : V{0, 1, 0}));
}
double angleOf(const V& a, const V& b, const V& c)
{
  const V p = a - b, q = c - b;
  return atan2(len(cross(p, q)), dot(p, q));
}
double torsionOf(const V& a, const V& b, const V& c, const V& d)
{
  const V n1 = cross(b - a, c - b), n2 = cross(c - b, d - c);
  return atan2(dot(cross(n1, n2), unitOf(c - b)), dot(n1, n2));
}
double wrap(double a) { return remainder(a, 2 * PI); }

struct Quat { double w = 1; V v; };
V rotate(const Quat& q, const V& p)
{
  const V t = cross(q.v, p) * 2;
  return p + t * q.w + cross(q.v, t);
}
Quat about(const V& axis, double angle)
{
  return Quat{cos(angle / 2), unitOf(axis) * sin(angle / 2)};
}
Quat mul(const Quat& a, const Quat& b)
{
  return Quat{a.w*b.w - dot(a.v, b.v), b.v*a.w + a.v*b.w + cross(a.v, b.v)};
}

struct Atom { string sym; int z; };

// The drawn unit.  path is the previous unit's last backbone atom, the
// backbone, the next unit's first; the two outer ones stand on the ends.
struct Unit {
  vector<Atom> atom;
  vector<V> x;
  vector<vector<int> > at;
  vector<int> path;
  int m() const { return (int)path.size() - 2; }

  vector<bool> side(int from, int without) const
  {
    vector<bool> in(x.size(), false);
    vector<int> todo(1, from);
    in[from] = true;
    while (!todo.empty()) {
      const int i = todo.back();
      todo.pop_back();
      for (int j : at[i])
        if (!in[j] && !(i == from && j == without)) {
          in[j] = true;
          todo.push_back(j);
        }
    }
    return in;
  }
  // The bond path[i]-path[i+1] can turn: it is in no ring.
  bool turns(int i) const { return !side(path[i+1], path[i])[path[i]]; }
};

bool carbonyl(const Unit& u, int i)
{
  if (u.atom[i].z != 6 || u.at[i].size() != 3) return false;
  for (int j : u.at[i])
    if (u.atom[j].z == 8 && u.at[j].size() == 1) return true;
  return false;
}

double joinLength(const Unit& u, int i, int j)
{
  int zi = u.atom[i].z, zj = u.atom[j].z;
  if (carbonyl(u, j)) { swap(i, j); swap(zi, zj); }
  if (carbonyl(u, i) && zj == 7) return 1.33;
  if (carbonyl(u, i) && zj == 8) return 1.34;
  if ((zi == 14 && zj == 8) || (zi == 8 && zj == 14)) return 1.64;
  TPerTab tpt;
  double r = 0;
  for (int k : {i, j}) {
    const int z = u.atom[k].z;
    r += z == 6 ? (u.at[k].size() == 4 ? 0.765 : 0.74) : z == 7 ? 0.70 :
         z == 8 ? 0.66 : tpt.covalentRadius(z);
  }
  return r;
}

// The drawn end stands at an H: a chain needs its own length and angles.
void setEnds(Unit& u)
{
  const int m = u.m(), a = u.path[1], b = u.path[m];
  const double l = joinLength(u, a, b);
  u.x[u.path[0]] = u.x[a] + unitOf(u.x[u.path[0]] - u.x[a]) * l;
  u.x[u.path[m+1]] = u.x[b] + unitOf(u.x[u.path[m+1]] - u.x[b]) * l;
}

struct Model {
  const Unit *u;
  vector<int> tors, ang;          // path positions that can change
  vector<vector<bool> > down;     // for each path bond i: atoms beyond it
  vector<vector<bool> > beside;   // side groups of path atom i

  explicit Model(const Unit& unit) : u(&unit)
  {
    const int m = u->m();
    down.resize(m + 1);
    beside.resize(m + 1);
    vector<bool> free(m + 1);
    for (int i = 0; i <= m; i++) {
      free[i] = u->turns(i);
      down[i] = u->side(u->path[i+1], u->path[i]);
      if (i && free[i]) tors.push_back(i);
    }
    for (int i = 1; i <= m; i++) {
      if (!free[i-1] || !free[i]) continue;
      ang.push_back(i);
      beside[i] = down[i-1];
      for (size_t k = 0; k < beside[i].size(); k++)
        if (down[i][k]) beside[i][k] = false;
      beside[i][u->path[i]] = false;
    }
  }
  size_t size() const { return tors.size() + ang.size(); }

  // p: the torsions, then the angles, in radians.
  vector<V> place(const vector<double>& p) const
  {
    vector<V> x = u->x;
    const vector<int>& b = u->path;
    for (size_t k = 0; k < ang.size(); k++) {
      const int i = ang[k];
      const V o = x[b[i]];
      const double d = p[tors.size() + k] - angleOf(x[b[i-1]], o, x[b[i+1]]);
      V n = cross(x[b[i-1]] - o, x[b[i+1]] - o);
      if (len(n) < 1e-6) n = anyNormal(x[b[i+1]] - o);
      const Quat full = about(n, d), half = about(n, d / 2);
      for (size_t a = 0; a < x.size(); a++)
        if (down[i][a]) x[a] = o + rotate(full, x[a] - o);
        else if (beside[i][a]) x[a] = o + rotate(half, x[a] - o);
    }
    for (size_t k = 0; k < tors.size(); k++) {
      const int i = tors[k];
      if (i == u->m()) continue;                 // in the step to the next unit
      const V o = x[b[i]];
      const Quat q = about(x[b[i+1]] - o, p[k] -
          torsionOf(x[b[i-1]], o, x[b[i+1]], x[b[i+2]]));
      for (size_t a = 0; a < x.size(); a++)
        if (down[i][a]) x[a] = o + rotate(q, x[a] - o);
    }
    return x;
  }

  // Next unit = q (this unit) + t.
  void step(const vector<V>& x, double torsion, Quat& q, V& t) const
  {
    const vector<int>& b = u->path;
    const int m = u->m();
    const V p0 = x[b[0]], p1 = x[b[1]], p2 = x[b[2]];
    const V b0 = x[b[m]], b1 = x[b[m+1]];
    const V axis = b1 - b0;
    // Turn p0->p1 onto b0->b1, then about it until the torsion is right.
    const V from = unitOf(p1 - p0), to = unitOf(axis);
    const V half = unitOf(from + to);
    const Quat r = dot(from, to) < -1 + 1e-9 ? Quat{0, anyNormal(from)}
                                             : Quat{dot(from, half), cross(from, half)};
    const double now = torsionOf(x[b[m-1]], b0, b1, b1 + rotate(r, p2 - p1));
    q = mul(about(axis, torsion - now), r);
    t = b1 - rotate(q, p1);
  }
  void step(const vector<V>& x, const vector<double>& p, Quat& q, V& t) const
  {
    step(x, p[tors.size() - 1], q, t);
  }
};

struct Closure {
  int n = 0, k = 0;
  vector<double> p;
  double torsion = 0, angle = 0, cost = 1e9, rise = 0;
};

double riseOf(const Quat& q, const V& t)
{
  return len(q.v) < 1e-5 ? len(t) : fabs(dot(t, unitOf(q.v)));
}

// Smallest changes that make n steps k whole turns.
bool closeChain(const Model& mod, const vector<double>& start, int n, int k,
                Closure& c)
{
  const size_t np = start.size(), nt = mod.tors.size();
  const int nr = n == 1 ? 3 : 1;
  vector<double> weight(np);
  for (size_t i = 0; i < np; i++) weight[i] = i < nt ? 16 : 2.25;
  Quat ref;
  V t;
  mod.step(mod.place(start), start, ref, t);
  if (ref.w < 0) ref = Quat{-ref.w, ref.v * -1};
  auto rest = [&](const vector<double>& p, double *r, double *rise) {
    Quat q;
    V d;
    mod.step(mod.place(p), p, q, d);
    // One continuous sign, also where a half turn takes w through 0.
    if (q.w*ref.w + dot(q.v, ref.v) < 0) q = Quat{-q.w, q.v * -1};
    if (n == 1) { r[0] = q.v.x; r[1] = q.v.y; r[2] = q.v.z; }
    else r[0] = q.w - cos(PI * k / n);
    if (rise) *rise = riseOf(q, d);
  };
  vector<double> p = start;
  double r[3] = {0, 0, 0};
  for (int round = 0; round < 40; round++) {
    rest(p, r, &c.rise);
    if (sqrt(r[0]*r[0] + r[1]*r[1] + r[2]*r[2]) < 1e-9) {
      c.n = n;
      c.k = k;
      c.p = p;
      c.torsion = c.angle = 0;
      for (size_t i = 0; i < np; i++) {
        double& most = i < nt ? c.torsion : c.angle;
        most = max(most, fabs(wrap(p[i] - start[i])) / DEG);
      }
      c.cost = max(c.torsion / TORSION_LIMIT, c.angle / ANGLE_LIMIT);
      return true;
    }
    vector<V> jac(np);
    for (size_t i = 0; i < np; i++) {
      vector<double> s = p;
      double r2[3] = {0, 0, 0};
      s[i] += 1e-5;
      rest(s, r2, 0);
      jac[i] = V{(r2[0]-r[0]) * 1e5, (r2[1]-r[1]) * 1e5, (r2[2]-r[2]) * 1e5};
    }
    // The change of least weighted size from start that meets the rest.
    double a[3][4] = {{0}};
    V want = V{r[0], r[1], r[2]} * -1;
    for (size_t i = 0; i < np; i++) want = want + jac[i] * (p[i] - start[i]);
    for (size_t i = 0; i < np; i++) {
      const double g[3] = {jac[i].x, jac[i].y, jac[i].z};
      for (int u = 0; u < 3; u++)
        for (int v = 0; v < 3; v++) a[u][v] += weight[i] * g[u] * g[v];
    }
    a[0][3] = want.x; a[1][3] = want.y; a[2][3] = want.z;
    for (int u = 0; u < 3; u++) a[u][u] += u < nr ? 1e-10 : 1;
    for (int u = 0; u < 3; u++)
      for (int v = 0; v < 3; v++) {
        if (v == u) continue;
        const double f = a[v][u] / a[u][u];
        for (int w = u; w < 4; w++) a[v][w] -= f * a[u][w];
      }
    const V y{a[0][3]/a[0][0], a[1][3]/a[1][1], a[2][3]/a[2][2]};
    for (size_t i = 0; i < np; i++) {
      const double next = start[i] + weight[i] * dot(jac[i], y);
      p[i] += max(-0.2, min(0.2, next - p[i]));
      if (fabs(p[i] - start[i]) > 1) return false;
    }
  }
  return false;
}

// --- packing ------------------------------------------------------------

struct Site { V x; int z; int kind; };     // kind 1 H on N or O, 2 acceptor

struct Packing {
  vector<Site> s;
  double c, area, radius;
  int chains;
  bool anti;

  static double size(int z)
  {
    return z == 1 ? 1.2 : z == 6 ? 1.75 : z == 7 ? 1.6 : z == 8 ? 1.55 :
           z == 9 ? 1.5 : 1.9;
  }
  // p: b/a, then for one chain gamma, setting angle, z of a, z of b;
  // for two chains the setting angles, and the height and place along b of
  // the second, which stands at half a: 1/2 packs rods, 0 joins sheets.
  void cell(const double *p, V& a, V& b) const
  {
    const double g = chains == 1 ? p[1] : PI / 2;
    const double la = sqrt(area / (p[0] * sin(g)));
    a = V{la, 0, chains == 1 ? p[3] : 0};
    b = V{la * p[0] * cos(g), la * p[0] * sin(g), chains == 1 ? p[4] : 0};
  }
  vector<V> turned(double angle, bool flip) const
  {
    vector<V> o;
    const double ca = cos(angle), sa = sin(angle);
    for (const Site& q : s) {
      const V x = flip ? V{q.x.x, -q.x.y, -q.x.z} : q.x;
      o.push_back(V{ca*x.x - sa*x.y, sa*x.x + ca*x.y, x.z});
    }
    return o;
  }
  double between(const vector<V>& p, const vector<V>& q, const V& d) const
  {
    if (hypot(d.x, d.y) > 2 * radius + 5) return 0;
    double e = 0;
    for (size_t i = 0; i < p.size(); i++)
      for (size_t j = 0; j < q.size(); j++) {
        const V r = q[j] + d - p[i];
        const double xy = r.x*r.x + r.y*r.y;
        if (xy > 25) continue;
        const bool h = s[i].kind && s[j].kind && s[i].kind != s[j].kind;
        const double best = h ? 1.95 : 1.06 * (size(s[i].z) + size(s[j].z));
        const double deep = h ? 6 : s[i].z == 1 || s[j].z == 1 ? 0.04 : 0.1;
        for (double z = r.z - c * floor((r.z + 5) / c); z < 5; z += c) {
          const double k = min(best*best / (xy + z*z + 1e-9), 3.);
          const double k3 = k * k * k;
          e += deep * (k3*k3 - 2*k3);
        }
      }
    return e;
  }
  static V second(const double *p, const V& a, const V& b)
  {
    return a * 0.5 + b * p[4] + V{0, 0, p[3]};
  }
  double energy(const double *p) const
  {
    V a, b;
    cell(p, a, b);
    if (min(a.x, len(V{b.x, b.y, 0})) < 2.5) return 1e6;
    const vector<V> one = turned(chains == 1 ? p[2] : p[1], false);
    double e = 0;
    vector<V> two;
    if (chains == 2) two = turned(p[2], anti);
    for (int u = -2; u <= 2; u++)
      for (int v = -2; v <= 2; v++) {
        const V d = a * u + b * v;
        if (u > 0 || (u == 0 && v > 0)) {
          e += between(one, one, d);
          if (chains == 2) e += between(two, two, d);
        }
        if (chains == 2)
          e += between(one, two, d + second(p, a, b));
      }
    return e;
  }
  // A fixed sequence of starts, so the same input gives the same crystal.
  void best(double *out) const
  {
    const int np = 5;
    const double lo1[5] = {0.6, 60*DEG, 0, -c/2, -c/2};
    const double hi1[5] = {1.7, 120*DEG, 2*PI, c/2, c/2};
    const double lo2[5] = {0.35, 0, 0, -c/2, 0};
    const double hi2[5] = {2.5, 2*PI, 2*PI, c/2, 0.5};
    const double *lo = chains == 1 ? lo1 : lo2, *hi = chains == 1 ? hi1 : hi2;
    unsigned seed = 694;
    vector<pair<double, vector<double> > > found;
    for (int i = 0; i < 2500; i++) {
      vector<double> p(5, 0);
      for (int k = 0; k < np; k++) {
        seed = seed * 1664525u + 1013904223u;
        p[k] = lo[k] + (hi[k] - lo[k]) * (seed >> 8) / 16777216.;
      }
      found.push_back(make_pair(energy(p.data()), p));
    }
    sort(found.begin(), found.end());
    found.resize(12);
    for (auto& f : found) {
      double w = 0.08;
      while (w > 2e-4) {
        bool better = false;
        for (int k = 0; k < np; k++)
          for (int sign = -1; sign <= 1; sign += 2) {
            vector<double> p = f.second;
            p[k] += sign * w * (hi[k] - lo[k]);
            if (k == 0 || (k == 1 && chains == 1) || (k == 4 && chains == 2))
              p[k] = max(lo[k], min(hi[k], p[k]));
            const double e = energy(p.data());
            if (e < f.first - 1e-9) { f.first = e; f.second = p; better = true; }
          }
        if (!better) w /= 2;
      }
    }
    sort(found.begin(), found.end());
    copy(found[0].second.begin(), found[0].second.end(), out);
  }
};

string number(double v, const char *format)
{
  char b[40];
  snprintf(b, sizeof b, format, v);
  return b;
}

// Reads frag; the two ends become the atoms next to the unit.
bool readUnit(const Fragment& frag, vector<int> ends, Unit& u, string& err)
{
  const int na = (int)frag.numAtoms();
  if (!na) { err = "Draw the repeat unit in the window first."; return false; }
  if (na > 500) { err = "The repeat unit has more than 500 atoms."; return false; }
  if (ends.empty())
    for (int i = 0; i < na; i++)
      if (frag.atomRef(i)->isNub()) ends.push_back(i);
  if (ends.size() != 2 || ends[0] == ends[1] || min(ends[0], ends[1]) < 0 ||
      max(ends[0], ends[1]) >= na) {
    err = "Select the two hydrogen atoms where the next units go, or leave "
          "two open ends in the drawing.";
    return false;
  }
  if (ends[0] > ends[1]) swap(ends[0], ends[1]);
  TPerTab tpt;
  u.at.resize(na);
  for (int i = 0; i < na; i++) {
    const TAtm *a = frag.atomRef(i);
    const double *x = a->coordinates();
    u.atom.push_back(Atom{a->atomicSymbol(), tpt.atomicNumber(a->atomicSymbol())});
    u.x.push_back(V{x[0], x[1], x[2]});
    for (int j = 0; j < i; j++)
      if (frag.bond(j, i)) { u.at[i].push_back(j); u.at[j].push_back(i); }
  }
  if (u.at[ends[0]].size() != 1 || u.at[ends[1]].size() != 1) {
    err = "Each of the two end atoms must have one bond.";
    return false;
  }
  // The shortest way from end to end is the backbone.
  vector<int> from(na, -1);
  vector<int> todo(1, ends[0]);
  from[ends[0]] = ends[0];
  for (size_t k = 0; k < todo.size(); k++)
    for (int j : u.at[todo[k]])
      if (from[j] < 0) { from[j] = todo[k]; todo.push_back(j); }
  if (from[ends[1]] < 0 || u.at[ends[0]][0] == ends[1]) {
    err = "The two end atoms are not joined by a chain of atoms.";
    return false;
  }
  if ((int)todo.size() != na) {
    err = "The window holds more than one molecule. Draw one repeat unit.";
    return false;
  }
  for (int i = ends[1]; i != ends[0]; i = from[i]) u.path.push_back(i);
  u.path.push_back(ends[0]);
  reverse(u.path.begin(), u.path.end());
  return true;
}

// count units in one, joined trans; the torsions are set later.
Unit repeated(const Unit& u, int count)
{
  if (count == 1) return u;
  const Model mod(u);
  Quat q, all;
  V t, shift;
  mod.step(u.x, PI, q, t);
  Unit r;
  const int prev = u.path.front(), next = u.path.back(), m = u.m();
  int last = -1;
  r.path.push_back(0);
  for (int k = 0; k < count; k++) {
    map<int, int> now;
    for (int i = 0; i < (int)u.x.size(); i++) {
      if ((i == prev && k) || (i == next && k + 1 < count)) continue;
      now[i] = (int)r.x.size();
      r.atom.push_back(u.atom[i]);
      r.x.push_back(rotate(all, u.x[i]) + shift);
      r.at.push_back(vector<int>());
      for (int j : u.at[i])
        if (now.count(j)) {
          r.at[now[i]].push_back(now[j]);
          r.at[now[j]].push_back(now[i]);
        }
    }
    if (!k) r.path[0] = now[prev];
    for (int i = 1; i <= m; i++) r.path.push_back(now[u.path[i]]);
    const int first = now[u.path[1]];
    if (last >= 0) { r.at[first].push_back(last); r.at[last].push_back(first); }
    last = now[u.path[m]];
    if (k + 1 == count) r.path.push_back(now[next]);
    shift = rotate(all, t) + shift;
    all = mul(all, q);
  }
  return r;
}

}  // namespace


string polymer::ChainResult::text() const
{
  ostringstream o;
  o << "Backbone of the repeat unit: " << backbone << ".\n";
  if (units == 1)
    o << "The chain repeats after 1 unit";
  else
    o << "Helix " << units << "/" << turns << ": " << units << " units in "
      << turns << (turns == 1 ? " turn" : " turns");
  o << ", c = " << number(repeat, "%.3f") << " Å (" << number(rise, "%.3f")
    << " Å for each unit).\n";
  if (torsionChange < 0.005 && angleChange < 0.005)
    o << "No torsion or bond angle had to be changed.\n";
  else
    o << "To close the chain, torsions were changed by up to "
      << number(torsionChange, "%.2f") << "° and bond angles by up to "
      << number(angleChange, "%.2f") << "°.\n";
  o << "Cell from the density: a = " << number(cell[0], "%.2f") << ", b = "
    << number(cell[1], "%.2f") << ", c = " << number(cell[2], "%.2f")
    << " Å; alpha = " << number(cell[3], "%.1f") << "°, beta = "
    << number(cell[4], "%.1f") << "°, gamma = " << number(cell[5], "%.1f")
    << "°.\n";
  for (const string& w : warnings) o << "Warning: " << w << "\n";
  return o.str();
}


bool polymer::buildFromTorsions(Fragment& frag, const ChainSpec& spec,
                                ChainResult& res, string& err)
{
  res = ChainResult();
  if (spec.torsions.empty()) {
    err = "Type the backbone torsions in degrees, such as 180 60.";
    return false;
  }
  if (!(spec.density > 0.05 && spec.density < 25)) {
    err = "The density must be between 0.05 and 25 g/cm³.";
    return false;
  }
  if (spec.chains < 1 || spec.chains > 2) {
    err = "The cell can have one or two chains.";
    return false;
  }
  Unit one;
  if (!readUnit(frag, spec.ends, one, err)) return false;
  for (int i = 1; i <= one.m(); i++)
    res.backbone += (i > 1 ? " " : "") + one.atom[one.path[i]].sym +
                    to_string(one.path[i] + 1);
  setEnds(one);

  // One torsion for each bond that can turn.
  const int bonds = (int)Model(one).tors.size(), given = (int)spec.torsions.size();
  if (given % bonds && bonds % given) {
    err = "The repeat unit has " + to_string(bonds) + " backbone bond" +
          (bonds == 1 ? "" : "s") + " that can turn (" + res.backbone +
          ", and the bond to the next unit), but " + to_string(given) +
          " torsions were given.";
    return false;
  }
  const int copies = max(1, given / bonds);
  if (copies * one.x.size() > 1000) {
    err = "The repeating part of the chain has more than 1000 atoms.";
    return false;
  }
  Unit u = repeated(one, copies);
  const Model mod(u);
  vector<double> start;
  for (size_t i = 0; i < mod.tors.size(); i++)
    start.push_back(spec.torsions[i % given] * DEG);
  const int m = u.m();
  for (int i : mod.ang) {
    const int a = u.path[i];
    double v = angleOf(u.x[u.path[i-1]], u.x[a], u.x[u.path[i+1]]);
    // Where a unit ends the drawing has the angle of an H, not of a chain.
    const int in = (i - 1) % one.m();
    if (in == 0 || in == one.m() - 1) {
      const int b = u.path[in == 0 ? (i == 1 ? m : i - 1) : (i == m ? 1 : i + 1)];
      if (u.atom[a].z == 6 && u.at[a].size() == 4) {
        int fluorine = 0;                      // CF2 opens the chain more
        for (int f : u.at[a]) fluorine += u.atom[f].z == 9;
        v = max(v, (fluorine == 2 ? 116 : 112.5) * DEG);
      }
      if (u.atom[a].z == 7 && u.at[a].size() == 3 && carbonyl(u, b)) {
        v = 122 * DEG;
        for (int h : u.at[a])                 // an amide N is flat
          if (h != u.path[i-1] && h != u.path[i+1]) {
            const vector<bool> g = u.side(h, a);
            const V o = u.x[a], was = unitOf(u.x[h] - o);
            const V flat = unitOf(unitOf(u.x[u.path[i-1]] - o) +
                                  unitOf(u.x[u.path[i+1]] - o)) * -1;
            const V mid = unitOf(was + flat);
            const Quat r{dot(was, mid), cross(was, mid)};
            for (size_t k = 0; k < g.size(); k++)
              if (g[k]) u.x[k] = o + rotate(r, u.x[k] - o);
          }
      }
    }
    start.push_back(v);
  }

  Quat q;
  V t;
  mod.step(mod.place(start), start, q, t);
  const double turn = 2 * atan2(len(q.v), fabs(q.w)), freeRise = riseOf(q, t);
  Closure best;
  double score = 1e9;
  const bool forced = spec.units > 0;
  for (int n = forced ? spec.units : 1; n <= (forced ? spec.units : MOST_UNITS); n++)
    for (int k = n == 1 ? 0 : 1; 2 * k <= n; k++) {
      if (gcd(n, k) != 1 || fabs(2 * PI * k / n - turn) > 1) continue;
      Closure c;
      if (!closeChain(mod, start, n, k, c)) continue;
      // Units that go round without getting on make a ring, not a chain.
      if (c.rise * n < 1.5 || c.rise < 0.15 * len(t)) continue;
      const double now = c.cost + 0.04 * n;
      if (c.cost <= (forced ? 3 : 1) && now < score) { score = now; best = c; }
    }
  if (!best.n) {
    err = "With these torsions the chain does not close along c" +
          (forced ? " after " + to_string(spec.units) + " units" :
                    " within " + to_string(MOST_UNITS) + " units") +
          ", also not when torsions change by up to " +
          number(TORSION_LIMIT * (forced ? 3 : 1), "%.0f") + "° and bond angles by up to " +
          number(ANGLE_LIMIT * (forced ? 3 : 1), "%.0f") + "°. One unit turns the chain by " +
          number(turn / DEG, "%.1f") + "° and moves it by " +
          number(freeRise, "%.2f") + " Å along the axis.";
    return false;
  }
  if (best.cost > 1)
    res.warnings.push_back("The chain had to be changed much to close after " +
                           to_string(best.n) + " units.");

  // The chain axis becomes z.
  vector<V> x = mod.place(best.p);
  mod.step(x, best.p, q, t);
  double w = 2 * PI * best.k / best.n;
  V axis = best.k ? unitOf(q.v * (q.w < 0 ? -1 : 1)) : unitOf(t);
  double rise = dot(t, axis);
  V centre;
  if (best.k) {
    const V flat = t - axis * rise;
    centre = flat * 0.5 + cross(axis, flat) * (0.5 / tan(w / 2));
  } else {
    int count = 0;
    for (size_t i = 0; i < x.size(); i++)
      if ((int)i != u.path.front() && (int)i != u.path.back()) {
        centre = centre + x[i];
        count++;
      }
    centre = centre * (1. / count);
  }
  if (rise < 0) { rise = -rise; axis = axis * -1; w = -w; }
  const V half = unitOf(axis + V{0, 0, 1});
  const Quat up = axis.z < -1 + 1e-9 ? Quat{0, V{1, 0, 0}} :
                  Quat{dot(axis, half), cross(axis, half)};
  for (V& p : x) p = rotate(up, p - centre);

  Packing pack;
  pack.c = rise * best.n;
  pack.chains = spec.chains;
  pack.anti = spec.antiparallel;
  pack.radius = 0;
  TPerTab tpt;
  double mass = 0;
  vector<int> kind(x.size(), 0);
  for (size_t i = 0; i < x.size(); i++) {
    if (u.atom[i].z != 7 && u.atom[i].z != 8) continue;
    // The N of an amide gives its lone pair to the C=O, also without an H.
    bool accepts = u.atom[i].z == 8 || u.at[i].size() < 4;
    for (int j : u.at[i])
      if (u.atom[j].z == 1 && j != u.path.front() && j != u.path.back()) {
        kind[j] = 1;
        if (u.atom[i].z == 7) accepts = false;
      } else if (u.atom[i].z == 7 && carbonyl(u, j)) {
        accepts = false;
      }
    if (accepts) kind[i] = 2;
  }
  vector<int> own;                              // atom of the unit
  for (int k = 0; k < best.n; k++) {
    const Quat turnZ = about(V{0, 0, 1}, w * k);
    for (size_t i = 0; i < x.size(); i++) {
      if ((int)i == u.path.front() || (int)i == u.path.back() ||
          u.atom[i].z <= 0) continue;
      const V p = rotate(turnZ, x[i]) + V{0, 0, rise * k};
      pack.s.push_back(Site{p, u.atom[i].z, kind[i]});
      pack.radius = max(pack.radius, hypot(p.x, p.y));
      mass += tpt.atomicWeight(u.atom[i].z);
      own.push_back((int)i);
    }
  }
  if (pack.s.size() * spec.chains > 5000) {
    err = "The unit cell would have more than 5000 atoms.";
    return false;
  }

  // A chain that runs into itself: atoms more than three bonds apart.
  double close = 1e9;
  string who;
  const int span = min(12, (int)ceil(4 / rise) + 1);
  for (size_t i = 0; i < x.size(); i++) {
    if ((int)i == u.path.front() || (int)i == u.path.back()) continue;
    map<pair<int, int>, int> bondsTo;           // (atom, unit) within 3 bonds
    vector<pair<int, int> > todo(1, make_pair((int)i, 0));
    bondsTo[todo[0]] = 0;
    for (size_t k = 0; k < todo.size(); k++) {
      const pair<int, int> now = todo[k];
      if (bondsTo[now] == 3) continue;
      for (int j : u.at[now.first]) {
        pair<int, int> to(j, now.second);
        if (j == u.path.front()) to = make_pair(u.path[m], now.second - 1);
        if (j == u.path.back()) to = make_pair(u.path[1], now.second + 1);
        if (bondsTo.count(to)) continue;
        bondsTo[to] = bondsTo[now] + 1;
        todo.push_back(to);
      }
    }
    for (int k = 0; k <= span; k++) {
      const Quat turnZ = about(V{0, 0, 1}, w * k);
      for (size_t j = 0; j < x.size(); j++) {
        if ((int)j == u.path.front() || (int)j == u.path.back() ||
            bondsTo.count(make_pair((int)j, k))) continue;
        const double need = 0.75 * (Packing::size(u.atom[i].z) + Packing::size(u.atom[j].z));
        const double d = len(rotate(turnZ, x[j]) + V{0, 0, rise * k} - x[i]);
        if (d < need && d < close) {
          close = d;
          who = u.atom[i].sym + " and " + u.atom[j].sym;
        }
      }
    }
  }
  if (close < 1e9)
    res.warnings.push_back("The chain runs into itself: " + who + " atoms are " +
        number(close, "%.2f") + " Å apart. Try the torsions with the other "
        "sign, or select the other hydrogen atom.");

  double p[5];
  pack.area = spec.chains * mass * 1.66053907 / (spec.density * pack.c);
  pack.best(p);
  V a, b;
  pack.cell(p, a, b);
  if (spec.chains == 1) {                        // the least oblique cell
    b = b - a * round(b.x / a.x);
    for (V *e : {&a, &b}) e->z -= pack.c * round(e->z / pack.c);
  }
  frag.clear();
  LatticeDef *lat = new LatticeDef(1., 1., 1., 90., 90., 90.);
  lat->assign(MPoint(a.x, a.y, a.z), MPoint(b.x, b.y, b.z), MPoint(0, 0, pack.c));
  frag.setLattice(lat);
  for (int k = 0; k < spec.chains; k++) {
    const vector<V> at = pack.turned(p[spec.chains == 1 ? 2 : k + 1],
                                     k && spec.antiparallel);
    V move = spec.chains == 1 ? (a + b) * 0.5 : (a + b) * 0.25;
    if (k) move = move + Packing::second(p, a, b);
    for (size_t i = 0; i < at.size(); i++) {
      const V y = at[i] + move;
      double xyz[3] = {y.x, y.y, y.z};
      frag.addAtom(new TAtm(u.atom[own[i]].sym.c_str(), xyz), 0);
    }
  }
  frag.setEnvIndices();

  const V c{0, 0, pack.c}, o;
  const double cell[6] = {len(a), len(b), pack.c, angleOf(b, o, c) / DEG,
                          angleOf(a, o, c) / DEG, angleOf(a, o, b) / DEG};
  copy(cell, cell + 6, res.cell);
  res.units = best.n;
  res.turns = best.k;
  res.rise = rise;
  res.repeat = pack.c;
  res.torsionChange = best.torsion;
  res.angleChange = best.angle;
  return true;
}
