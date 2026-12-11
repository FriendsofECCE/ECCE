#include "util/ConvexHull.H"

#include <algorithm>
#include <cmath>
#include <set>

namespace {

typedef ConvexHull::Point P;

P sub(const P& a, const P& b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
double dot(const P& a, const P& b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
P cross(const P& a, const P& b)
{
  return {a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0]};
}

// The points `on` in the plane with unit normal n, as a convex polygon
// counter-clockwise seen from +n; interior and edge-midpoint points dropped.
std::vector<int> polygon(const std::vector<P>& pts, const std::vector<int>& on,
                         const P& n, double tol)
{
  // u, w, n right-handed, so counter-clockwise in (u, w) is seen from +n.
  P a = std::fabs(n[0]) < 0.9 ? P{1, 0, 0} : P{0, 1, 0};
  P u = cross(a, n);
  double lu = std::sqrt(dot(u, u));
  for (double& x : u) x /= lu;
  P w = cross(n, u);
  struct Q { double x, y; int i; };
  std::vector<Q> q;
  for (int i : on) q.push_back({dot(pts[i], u), dot(pts[i], w), i});
  std::sort(q.begin(), q.end(), [](const Q& l, const Q& r) {
    return l.x < r.x || (l.x == r.x && l.y < r.y);
  });
  // Andrew's monotone chain; a turn within tol (as a distance) is straight.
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

}  // namespace

namespace ConvexHull {

std::vector<std::vector<int>> faces(const std::vector<Point>& pts, double tol)
{
  const int n = (int)pts.size();
  std::vector<std::vector<int>> out;
  if (n < 3) return out;
  std::set<std::vector<int>> seen;
  std::vector<std::pair<std::vector<int>, P>> planes;
  for (int i = 0; i < n; i++)
    for (int j = i + 1; j < n; j++)
      for (int k = j + 1; k < n; k++) {
        P nrm = cross(sub(pts[j], pts[i]), sub(pts[k], pts[i]));
        double len = std::sqrt(dot(nrm, nrm));
        // Near-collinear triples give an ill-defined plane; another triple
        // spans the same face.
        double span = std::max(std::sqrt(dot(sub(pts[j], pts[i]), sub(pts[j], pts[i]))),
                               std::sqrt(dot(sub(pts[k], pts[i]), sub(pts[k], pts[i]))));
        if (len < tol * span) continue;
        for (double& x : nrm) x /= len;
        double d = dot(nrm, pts[i]);
        bool above = false, below = false;
        std::vector<int> on;
        for (int m = 0; m < n; m++) {
          double s = dot(nrm, pts[m]) - d;
          if (s > tol) above = true;
          else if (s < -tol) below = true;
          else on.push_back(m);
        }
        if (above && below) continue;
        if (above) for (double& x : nrm) x = -x;   // outward
        if ((int)on.size() == n) {
          // Planar: one face, drawn from whichever side.
          std::vector<int> poly = polygon(pts, on, nrm, tol);
          if (!poly.empty()) out.push_back(poly);
          return out;
        }
        if (seen.insert(on).second) planes.push_back({on, nrm});
      }
  // With a tolerance, a facet's point set can sit inside a larger one.
  for (size_t a = 0; a < planes.size(); a++) {
    bool sub_ = false;
    for (size_t b = 0; b < planes.size() && !sub_; b++)
      sub_ = b != a && planes[b].first.size() > planes[a].first.size() &&
             std::includes(planes[b].first.begin(), planes[b].first.end(),
                           planes[a].first.begin(), planes[a].first.end());
    if (sub_) continue;
    std::vector<int> poly = polygon(pts, planes[a].first, planes[a].second, tol);
    if (!poly.empty()) out.push_back(poly);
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
