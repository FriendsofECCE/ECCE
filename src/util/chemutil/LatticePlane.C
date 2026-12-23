#include "util/LatticePlane.H"

#include <algorithm>
#include <cmath>

namespace LatticePlane {

static Vec cross(const Vec& a, const Vec& b) {
  return {a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0]};
}
static double dot(const Vec& a, const Vec& b) {
  return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}
static Vec sub(const Vec& a, const Vec& b) {
  return {a[0]-b[0], a[1]-b[1], a[2]-b[2]};
}

double volume(const Cell& c) { return dot(c[0], cross(c[1], c[2])); }

// The plane's normal h a* + k b* + l c* with a* = (b x c)/V and so on.
static Vec gvec(const Cell& c, int h, int k, int l) {
  const double v = volume(c);
  Vec g = {0, 0, 0};
  const Vec ax[3] = {cross(c[1], c[2]), cross(c[2], c[0]), cross(c[0], c[1])};
  const int idx[3] = {h, k, l};
  for (int i = 0; i < 3; i++)
    for (int x = 0; x < 3; x++) g[x] += idx[i] * ax[i][x] / v;
  return g;
}

double dSpacing(const Cell& c, int h, int k, int l) {
  if (std::fabs(volume(c)) < 1e-9) return 0.0;
  Vec g = gvec(c, h, k, l);
  double n = std::sqrt(dot(g, g));
  return n > 0 ? 1.0 / n : 0.0;
}

Polygon clip(const Cell& c, int h, int k, int l, int offset) {
  Polygon poly;
  poly.offset = offset;
  if (std::fabs(volume(c)) < 1e-9 || (h == 0 && k == 0 && l == 0)) return poly;
  const double hk[3] = {double(h), double(k), double(l)};
  // Where the plane crosses the 12 edges of the unit cube (fractional).
  std::vector<std::array<double, 3>> f;
  const double eps = 1e-9;
  for (int axis = 0; axis < 3; axis++) {
    const int a = (axis + 1) % 3, b = (axis + 2) % 3;
    for (int ia = 0; ia < 2; ia++)
      for (int ib = 0; ib < 2; ib++) {
        if (hk[axis] == 0) continue;
        double rest = hk[a]*ia + hk[b]*ib;
        double t = (offset - rest) / hk[axis];
        if (t < -eps || t > 1 + eps) continue;
        std::array<double, 3> p;
        p[axis] = std::min(1.0, std::max(0.0, t));
        p[a] = ia;
        p[b] = ib;
        bool dup = false;
        for (const auto& q : f)
          if (std::fabs(q[0]-p[0]) < 1e-7 && std::fabs(q[1]-p[1]) < 1e-7 &&
              std::fabs(q[2]-p[2]) < 1e-7) dup = true;
        if (!dup) f.push_back(p);
      }
  }
  // An edge lying in the plane (h or k or l zero and the edge on it) gives
  // its two ends from the neighbouring axes' crossings, so they are here.
  if (f.size() < 3) return poly;
  std::vector<Vec> pts;
  for (const auto& q : f) {
    Vec r = {0, 0, 0};
    for (int i = 0; i < 3; i++)
      for (int x = 0; x < 3; x++) r[x] += q[i] * c[i][x];
    pts.push_back(r);
  }
  Vec mid = {0, 0, 0};
  for (const auto& p : pts)
    for (int x = 0; x < 3; x++) mid[x] += p[x] / pts.size();
  Vec n = gvec(c, h, k, l);
  double nn = std::sqrt(dot(n, n));
  for (int x = 0; x < 3; x++) n[x] /= nn;
  // Two in-plane axes, then sort by angle around the middle.
  Vec u = sub(pts[0], mid);
  double un = std::sqrt(dot(u, u));
  if (un < 1e-12) return poly;
  for (int x = 0; x < 3; x++) u[x] /= un;
  Vec w = cross(n, u);
  std::vector<std::pair<double, int>> ang;
  for (size_t i = 0; i < pts.size(); i++) {
    Vec d = sub(pts[i], mid);
    ang.push_back({std::atan2(dot(d, w), dot(d, u)), (int)i});
  }
  std::sort(ang.begin(), ang.end());
  double area = 0;
  for (const auto& a : ang) poly.corners.push_back(pts[a.second]);
  Vec s = {0, 0, 0};
  for (size_t i = 0; i < poly.corners.size(); i++) {
    Vec cr = cross(poly.corners[i], poly.corners[(i + 1) % poly.corners.size()]);
    for (int x = 0; x < 3; x++) s[x] += cr[x];
  }
  area = 0.5 * std::fabs(dot(s, n));
  if (area < 1e-9) {
    poly.corners.clear();
    return poly;
  }
  poly.area = area;
  return poly;
}

std::vector<Polygon> planes(const Cell& c, int h, int k, int l, bool family) {
  std::vector<Polygon> out;
  const int lo = std::min(0, h) + std::min(0, k) + std::min(0, l);
  const int hi = std::max(0, h) + std::max(0, k) + std::max(0, l);
  for (int m = lo; m <= hi; m++) {
    Polygon p = clip(c, h, k, l, m);
    if (p.corners.empty()) continue;
    out.push_back(p);
    if (!family) break;
  }
  // The single plane is the first through the inside: skip a face when
  // there is an inner plane (100 has only faces and keeps the first).
  if (!family && (hi - lo) >= 2) {
    out.clear();
    Polygon p = clip(c, h, k, l, lo + 1);
    if (!p.corners.empty()) out.push_back(p);
  }
  return out;
}

}  // namespace LatticePlane
