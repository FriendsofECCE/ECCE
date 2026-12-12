#include "util/ConvexHull.H"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <set>

namespace {

typedef ConvexHull::Point P;

P sub(const P& a, const P& b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
double dot(const P& a, const P& b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
P cross(const P& a, const P& b)
{
  return {a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0]};
}
double norm(const P& a) { return std::sqrt(dot(a, a)); }

// The points `on` in the plane with unit normal n, as a convex polygon
// counter-clockwise seen from +n; interior and edge-midpoint points dropped.
std::vector<int> polygon(const std::vector<P>& pts, const std::vector<int>& on,
                         const P& n, double tol)
{
  // u, w, n right-handed, so counter-clockwise in (u, w) is seen from +n.
  P a = std::fabs(n[0]) < 0.9 ? P{1, 0, 0} : P{0, 1, 0};
  P u = cross(a, n);
  double lu = norm(u);
  for (double& x : u) x /= lu;
  P w = cross(n, u);
  struct Q { double x, y; int i; };
  std::vector<Q> q;
  for (int i : on) q.push_back({dot(pts[i], u), dot(pts[i], w), i});
  std::sort(q.begin(), q.end(), [](const Q& l, const Q& r) {
    return l.x < r.x || (l.x == r.x && l.y < r.y);
  });
  auto turn = [tol](const Q& o, const Q& a, const Q& b) {
    double ax = a.x - o.x, ay = a.y - o.y, bx = b.x - o.x, by = b.y - o.y;
    double len = std::sqrt(bx*bx + by*by);
    return len < tol ? 0.0 : (ax*by - ay*bx) / len;
  };
  std::vector<Q> h(2 * q.size());
  size_t k = 0;
  for (size_t i = 0; i < q.size(); i++) {
    while (k >= 2 && turn(h[k-2], h[k-1], q[i]) <= tol) k--;
    h[k++] = q[i];
  }
  for (size_t i = q.size() - 1, t = k + 1; i-- > 0; ) {
    while (k >= t && turn(h[k-2], h[k-1], q[i]) <= tol) k--;
    h[k++] = q[i];
  }
  std::vector<int> out;
  for (size_t i = 0; i + 1 < k; i++) out.push_back(h[i].i);
  return out.size() >= 3 ? out : std::vector<int>();
}

struct Tri { int v[3]; P n; double d, area; bool alive, degenerate; };

Tri makeTri(const std::vector<P>& p, int a, int b, int c)
{
  Tri t{{a, b, c}, cross(sub(p[b], p[a]), sub(p[c], p[a])), 0.0, 0.0, true, false};
  double l = norm(t.n);
  t.area = l / 2;
  if (l > 0) for (double& x : t.n) x /= l;
  t.d = dot(t.n, p[a]);
  return t;
}

// The hull is decided on the points snapped to a grid of scale/2^18, with
// exact integer orientation tests: with rounding in the test, a point a
// hair off a flat face (CIF coordinates, rotated shells) can see one of the
// face's triangles but not its coplanar twin, and the surface tears.
// Snapped coordinates are within 2^18 + 1 of the first point's, so a
// difference is below 2^20, each of the determinant's three terms below
// 2 x 2^60, and their sum below 2^63.
const int GRID_BITS = 18;
static_assert(3 * 2 * (1.0 * (1 << (GRID_BITS + 2))) * (1 << (GRID_BITS + 2)) *
              (1 << (GRID_BITS + 2)) < 9.2e18, "orient() overflows int64_t");
typedef std::array<int64_t, 3> I;
int orient(const I& a, const I& b, const I& c, const I& q)
{
  int64_t u[3], v[3], w[3];
  for (int k = 0; k < 3; k++) { u[k] = b[k] - a[k]; v[k] = c[k] - a[k]; w[k] = q[k] - a[k]; }
  int64_t det = u[0] * (v[1] * w[2] - v[2] * w[1]) -
                 u[1] * (v[0] * w[2] - v[2] * w[0]) +
                 u[2] * (v[0] * w[1] - v[1] * w[0]);
  return det > 0 ? 1 : det < 0 ? -1 : 0;
}
bool collinear(const I& a, const I& b, const I& c)
{
  int64_t u[3] = {b[0]-a[0], b[1]-a[1], b[2]-a[2]}, v[3] = {c[0]-a[0], c[1]-a[1], c[2]-a[2]};
  return u[1]*v[2] == u[2]*v[1] && u[2]*v[0] == u[0]*v[2] && u[0]*v[1] == u[1]*v[0];
}

// Triangulated hull by the incremental (beneath-beyond) method: every edge
// is shared by exactly two triangles, so merging them afterwards cannot
// leave a crack or an overlap. Empty when the points span no volume.
std::vector<Tri> triangulate(const std::vector<P>& p, double scale)
{
  const int n = (int)p.size();
  const double grid = scale / (1 << GRID_BITS);
  std::vector<I> g(n);
  for (int i = 0; i < n; i++)
    for (int k = 0; k < 3; k++) g[i][k] = std::llround((p[i][k] - p[0][k]) / grid);
  int i0 = 0, i1 = -1, i2 = -1, i3 = -1;
  double best = 0;
  for (int i = 1; i < n; i++) {
    double d = norm(sub(p[i], p[i0]));
    if (g[i] != g[i0] && d > best) { best = d; i1 = i; }
  }
  if (i1 < 0) return {};
  best = 0;
  for (int i = 0; i < n; i++) {
    double d = norm(cross(sub(p[i1], p[i0]), sub(p[i], p[i0])));
    if (!collinear(g[i0], g[i1], g[i]) && d > best) { best = d; i2 = i; }
  }
  if (i2 < 0) return {};
  Tri base = makeTri(p, i0, i1, i2);
  best = 0;
  for (int i = 0; i < n; i++) {
    double d = std::fabs(dot(base.n, p[i]) - base.d);
    if (orient(g[i0], g[i1], g[i2], g[i]) != 0 && d >= best) { best = d; i3 = i; }
  }
  if (i3 < 0) return {};
  if (orient(g[i0], g[i1], g[i2], g[i3]) > 0) std::swap(i1, i2);
  std::vector<Tri> t = {makeTri(p, i0, i1, i2), makeTri(p, i0, i3, i1),
                        makeTri(p, i1, i3, i2), makeTri(p, i2, i3, i0)};
  for (int q = 0; q < n; q++) {
    if (q == i0 || q == i1 || q == i2 || q == i3) continue;
    std::vector<int> visible;
    for (int f = 0; f < (int)t.size(); f++)
      if (t[f].alive && orient(g[t[f].v[0]], g[t[f].v[1]], g[t[f].v[2]], g[q]) > 0)
        visible.push_back(f);
    if (visible.empty()) continue;   // inside, or on the surface
    // The horizon: edges of visible triangles whose twin is not visible.
    std::set<std::pair<int, int>> edges;
    for (int f : visible)
      for (int e = 0; e < 3; e++)
        edges.insert({t[f].v[e], t[f].v[(e + 1) % 3]});
    for (int f : visible) t[f].alive = false;
    for (const auto& e : edges)
      if (!edges.count({e.second, e.first}))
        t.push_back(makeTri(p, e.first, e.second, q));
  }
  std::vector<Tri> out;
  for (Tri x : t)
    if (x.alive) {
      x.degenerate = collinear(g[x.v[0]], g[x.v[1]], g[x.v[2]]);
      out.push_back(x);
    }
  return out;
}

// Unit normal of the least-squares plane of `pts` (smallest eigenvector of
// the scatter matrix, by Jacobi rotations) and its offset.
void fittedPlane(const std::vector<P>& pts, P& nrm, double& d)
{
  P c = {0, 0, 0};
  for (const P& q : pts) for (int k = 0; k < 3; k++) c[k] += q[k] / pts.size();
  double a[3][3] = {{0}}, v[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  for (const P& q : pts)
    for (int i = 0; i < 3; i++)
      for (int j = 0; j < 3; j++) a[i][j] += (q[i] - c[i]) * (q[j] - c[j]);
  for (int sweep = 0; sweep < 50; sweep++) {
    double off = std::fabs(a[0][1]) + std::fabs(a[0][2]) + std::fabs(a[1][2]);
    if (off < 1e-30) break;
    for (int p = 0; p < 2; p++)
      for (int q = p + 1; q < 3; q++) {
        if (std::fabs(a[p][q]) < 1e-300) continue;
        double th = (a[q][q] - a[p][p]) / (2 * a[p][q]);
        double t = (th >= 0 ? 1 : -1) / (std::fabs(th) + std::sqrt(th * th + 1));
        double cs = 1 / std::sqrt(t * t + 1), sn = t * cs;
        for (int k = 0; k < 3; k++) {   // a = J^T a J, v = v J
          double akp = a[k][p], akq = a[k][q];
          a[k][p] = cs * akp - sn * akq;
          a[k][q] = sn * akp + cs * akq;
        }
        for (int k = 0; k < 3; k++) {
          double apk = a[p][k], aqk = a[q][k];
          a[p][k] = cs * apk - sn * aqk;
          a[q][k] = sn * apk + cs * aqk;
        }
        for (int k = 0; k < 3; k++) {
          double vkp = v[k][p], vkq = v[k][q];
          v[k][p] = cs * vkp - sn * vkq;
          v[k][q] = sn * vkp + cs * vkq;
        }
      }
  }
  int m = 0;
  for (int k = 1; k < 3; k++) if (a[k][k] < a[m][m]) m = k;
  nrm = {v[0][m], v[1][m], v[2][m]};
  double l = norm(nrm);
  for (double& x : nrm) x /= l;
  d = dot(nrm, c);
}

// The outline of a group of triangles as one counter-clockwise loop, or
// empty when the group is not a disc.
std::vector<int> outline(const std::vector<Tri>& tri, const std::vector<int>& members,
                         const std::set<int>& in,
                         const std::map<std::pair<int, int>, int>& owner)
{
  std::map<int, int> next;
  for (int f : members)
    for (int e = 0; e < 3; e++) {
      int a = tri[f].v[e], b = tri[f].v[(e + 1) % 3];
      auto it = owner.find({b, a});
      if (it != owner.end() && in.count(it->second)) continue;
      if (next.count(a)) return {};
      next[a] = b;
    }
  std::vector<int> loop;
  if (next.empty()) return loop;
  int start = next.begin()->first, v = start;
  do {
    loop.push_back(v);
    auto it = next.find(v);
    if (it == next.end() || loop.size() > next.size()) return {};
    v = it->second;
  } while (v != start);
  if (loop.size() != next.size()) return {};
  return loop;
}

// No reflex turn, seen along n: the face is drawn as a convex polygon.
bool convex(const std::vector<P>& p, const std::vector<int>& loop, const P& n)
{
  const size_t m = loop.size();
  for (size_t i = 0; i < m; i++) {
    const P &a = p[loop[i]], &b = p[loop[(i + 1) % m]], &c = p[loop[(i + 2) % m]];
    P u = sub(b, a), w = sub(c, b);
    double lu = norm(u), lw = norm(w);
    if (lu == 0 || lw == 0) continue;
    if (dot(cross(u, w), n) / (lu * lw) < -0.01) return false;
  }
  return true;
}

std::vector<int> allOf(int n)
{
  std::vector<int> all(n);
  for (int i = 0; i < n; i++) all[i] = i;
  return all;
}

}  // namespace

namespace ConvexHull {

std::vector<std::vector<int>> faces(const std::vector<Point>& pts, double tol)
{
  const int n = (int)pts.size();
  std::vector<std::vector<int>> out;
  if (n < 3) return out;
  double scale = 0;
  for (const P& q : pts) scale = std::max(scale, norm(sub(q, pts[0])));
  if (scale <= 0) return out;
  const double eps = 1e-9 * scale;

  std::vector<Tri> tri = triangulate(pts, scale);
  if (tri.empty()) {
    // In one plane exactly, or on a line.
    P nrm = {0, 0, 0};
    for (int i = 1; i < n; i++)
      for (int j = i + 1; j < n; j++) {
        P c = cross(sub(pts[i], pts[0]), sub(pts[j], pts[0]));
        if (norm(c) > norm(nrm)) nrm = c;
      }
    double l = norm(nrm);
    if (l < eps * scale) return out;
    for (double& x : nrm) x /= l;
    std::vector<int> poly = polygon(pts, allOf(n), nrm, tol);
    if (!poly.empty()) out.push_back(poly);
    return out;
  }
  // Within tol of one plane (a slightly puckered square-planar ML4): the
  // fitted plane, or one of the hull's.
  {
    P fn;
    double fd;
    fittedPlane(pts, fn, fd);
    bool flat = true;
    for (const P& q : pts)
      if (std::fabs(dot(fn, q) - fd) > tol) { flat = false; break; }
    if (flat) {
      std::vector<int> poly = polygon(pts, allOf(n), fn, tol);
      if (!poly.empty()) out.push_back(poly);
      return out;
    }
  }
  for (const Tri& t : tri) {
    if (t.area <= eps * scale) continue;   // a sliver has no plane
    bool flat = true;
    for (const P& q : pts)
      if (std::fabs(dot(t.n, q) - t.d) > tol) { flat = false; break; }
    if (flat) {
      std::vector<int> poly = polygon(pts, allOf(n), t.n, tol);
      if (!poly.empty()) out.push_back(poly);
      return out;
    }
  }

  // Merge neighbouring triangles into one face while every vertex stays
  // within tol of the plane of the (largest) triangle that started it. A
  // sliver of snapping size (points snapped onto a face or an edge) has no
  // reliable normal, and joins by distance alone. A group whose outline is not one convex loop
  // is cut into convex pieces, grown the same way.
  std::map<std::pair<int, int>, int> owner;   // directed edge -> triangle
  std::vector<int> order(tri.size());
  for (int f = 0; f < (int)tri.size(); f++) {
    order[f] = f;
    for (int e = 0; e < 3; e++)
      owner[{tri[f].v[e], tri[f].v[(e + 1) % 3]}] = f;
  }
  std::sort(order.begin(), order.end(),
            [&](int l, int r) { return tri[l].area > tri[r].area; });
  // Grow from `seed` over unused triangles allowed by `ok`; with `convexOnly`
  // a triangle joins only if the outline stays one convex loop.
  const double grid = scale / (1 << GRID_BITS);
  std::vector<bool> used(tri.size(), false);
  auto grow = [&](int seed, const std::function<bool(int)>& ok, bool convexOnly,
                  std::vector<int>& members) {
    const Tri& s = tri[seed];
    members.assign(1, seed);
    std::set<int> in = {seed};
    used[seed] = true;
    // Until nothing more joins: a triangle refused because it pinched the
    // outline may fit once its neighbours are in.
    for (bool grew = true; grew; ) {
      grew = false;
      for (size_t m = 0; m < members.size(); m++)
        for (int e = 0; e < 3; e++) {
          const Tri& f = tri[members[m]];
          auto it = owner.find({f.v[(e + 1) % 3], f.v[e]});
          if (it == owner.end() || used[it->second] || !ok(it->second)) continue;
          const int gi = it->second;
          const Tri& g = tri[gi];
          double longest = 0;
          for (int k = 0; k < 3; k++)
            longest = std::max(longest, norm(sub(pts[g.v[k]], pts[g.v[(k + 1) % 3]])));
          // Altitude within a few grid steps: its normal is noise.
          const bool sliver = g.degenerate || g.area < 4 * grid * longest;
          bool coplanar = sliver || dot(g.n, s.n) > 0.9;
          for (int k = 0; k < 3 && coplanar; k++)
            coplanar = std::fabs(dot(s.n, pts[g.v[k]]) - s.d) <= tol;
          if (!coplanar) continue;
          if (convexOnly) {
            members.push_back(gi);
            in.insert(gi);
            std::vector<int> l = outline(tri, members, in, owner);
            members.pop_back();
            in.erase(gi);
            if (l.size() < 3 || !convex(pts, l, s.n)) continue;
          }
          members.push_back(gi);
          in.insert(gi);
          used[gi] = true;
          grew = true;
        }
    }
    return std::set<int>(members.begin(), members.end());
  };
  for (int seed : order) {
    if (used[seed]) continue;
    std::vector<int> members;
    std::set<int> in = grow(seed, [](int) { return true; }, false, members);
    std::vector<int> loop = outline(tri, members, in, owner);
    if (loop.size() >= 3 && convex(pts, loop, tri[seed].n)) {
      out.push_back(loop);
      continue;
    }
    for (int f : members) used[f] = false;
    for (int piece : order) {
      if (!in.count(piece) || used[piece]) continue;
      std::vector<int> part;
      std::set<int> pin = grow(piece, [&](int f) { return in.count(f) > 0; }, true, part);
      std::vector<int> l = outline(tri, part, pin, owner);
      if (l.size() >= 3) out.push_back(l);
      else out.push_back({tri[piece].v[0], tri[piece].v[1], tri[piece].v[2]});
    }
  }
  return out;
}

std::vector<std::array<int, 2>> edges(const std::vector<std::vector<int>>& faces)
{
  std::set<std::array<int, 2>> s;
  for (const auto& f : faces)
    for (size_t i = 0; i < f.size(); i++) {
      int a = f[i], b = f[(i + 1) % f.size()];
      s.insert({std::min(a, b), std::max(a, b)});
    }
  return std::vector<std::array<int, 2>>(s.begin(), s.end());
}

}  // namespace ConvexHull
