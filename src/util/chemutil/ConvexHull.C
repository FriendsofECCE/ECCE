#include "util/ConvexHull.H"

#include <algorithm>
#include <cmath>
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

struct Tri { int v[3]; P n; double d; bool alive; };

Tri makeTri(const std::vector<P>& p, int a, int b, int c)
{
  Tri t{{a, b, c}, cross(sub(p[b], p[a]), sub(p[c], p[a])), 0.0, true};
  double l = norm(t.n);
  if (l > 0) for (double& x : t.n) x /= l;
  t.d = dot(t.n, p[a]);
  return t;
}

// Triangulated hull by the incremental (beneath-beyond) method: every edge
// is shared by exactly two triangles, so merging them afterwards cannot
// leave a crack or an overlap. Empty when the points span no volume.
std::vector<Tri> triangulate(const std::vector<P>& p, double eps)
{
  const int n = (int)p.size();
  int i0 = 0, i1 = -1, i2 = -1, i3 = -1;
  double best = eps;
  for (int i = 1; i < n; i++) {
    double d = norm(sub(p[i], p[i0]));
    if (d > best) { best = d; i1 = i; }
  }
  if (i1 < 0) return {};
  best = eps;
  for (int i = 0; i < n; i++) {
    double d = norm(cross(sub(p[i1], p[i0]), sub(p[i], p[i0]))) / norm(sub(p[i1], p[i0]));
    if (d > best) { best = d; i2 = i; }
  }
  if (i2 < 0) return {};
  Tri base = makeTri(p, i0, i1, i2);
  best = eps;
  for (int i = 0; i < n; i++) {
    double d = std::fabs(dot(base.n, p[i]) - base.d);
    if (d > best) { best = d; i3 = i; }
  }
  if (i3 < 0) return {};
  if (dot(base.n, p[i3]) - base.d > 0) std::swap(i1, i2);
  std::vector<Tri> t = {makeTri(p, i0, i1, i2), makeTri(p, i0, i3, i1),
                        makeTri(p, i1, i3, i2), makeTri(p, i2, i3, i0)};
  for (int q = 0; q < n; q++) {
    if (q == i0 || q == i1 || q == i2 || q == i3) continue;
    std::vector<int> visible;
    for (int f = 0; f < (int)t.size(); f++)
      if (t[f].alive && dot(t[f].n, p[q]) - t[f].d > eps) visible.push_back(f);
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
  for (const Tri& x : t) if (x.alive) out.push_back(x);
  return out;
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

  std::vector<Tri> tri = triangulate(pts, eps);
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
  // Within tol of one plane (a slightly puckered square-planar ML4).
  for (const Tri& t : tri) {
    bool flat = true;
    for (const P& q : pts)
      if (std::fabs(dot(t.n, q) - t.d) > tol) { flat = false; break; }
    if (flat) {
      std::vector<int> poly = polygon(pts, allOf(n), t.n, tol);
      if (!poly.empty()) out.push_back(poly);
      return out;
    }
  }

  // Merge neighbouring triangles into one face while every vertex of the
  // group stays within tol of the plane of the triangle that started it.
  std::map<std::pair<int, int>, int> owner;   // directed edge -> triangle
  for (int f = 0; f < (int)tri.size(); f++)
    for (int e = 0; e < 3; e++)
      owner[{tri[f].v[e], tri[f].v[(e + 1) % 3]}] = f;
  std::vector<int> group(tri.size(), -1);
  for (int seed = 0; seed < (int)tri.size(); seed++) {
    if (group[seed] >= 0) continue;
    const Tri& s = tri[seed];
    std::vector<int> members(1, seed), stack(1, seed);
    group[seed] = seed;
    while (!stack.empty()) {
      int f = stack.back();
      stack.pop_back();
      for (int e = 0; e < 3; e++) {
        auto it = owner.find({tri[f].v[(e + 1) % 3], tri[f].v[e]});
        if (it == owner.end() || group[it->second] >= 0) continue;
        const Tri& g = tri[it->second];
        bool coplanar = dot(g.n, s.n) > 0.9;
        for (int k = 0; k < 3 && coplanar; k++)
          coplanar = std::fabs(dot(s.n, pts[g.v[k]]) - s.d) <= tol;
        if (!coplanar) continue;
        group[it->second] = seed;
        members.push_back(it->second);
        stack.push_back(it->second);
      }
    }
    // The group's outline, as one loop; a group that is not a disc stays
    // as its triangles.
    std::map<int, int> next;
    bool simple = true;
    for (int f : members)
      for (int e = 0; e < 3; e++) {
        int a = tri[f].v[e], b = tri[f].v[(e + 1) % 3];
        auto it = owner.find({b, a});
        if (it != owner.end() && group[it->second] == seed) continue;
        if (next.count(a)) simple = false;
        next[a] = b;
      }
    std::vector<int> loop;
    if (simple && !next.empty()) {
      int start = next.begin()->first, v = start;
      do {
        loop.push_back(v);
        auto it = next.find(v);
        if (it == next.end() || loop.size() > next.size()) { simple = false; break; }
        v = it->second;
      } while (v != start);
      if (loop.size() != next.size()) simple = false;
    }
    if (simple && loop.size() >= 3) {
      out.push_back(loop);
    } else {
      for (int f : members)
        out.push_back({tri[f].v[0], tri[f].v[1], tri[f].v[2]});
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
