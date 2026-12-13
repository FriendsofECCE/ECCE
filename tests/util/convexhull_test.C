// ConvexHull on the coordination shapes the viewer draws (#1432): face and
// edge counts, Euler's V - E + F = 2, a closed two-manifold (every edge on
// two faces, once in each direction), every face turned outward and convex.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <map>
#include <utility>
#include <vector>
#include "util/ConvexHull.H"

using ConvexHull::Point;
static int fails = 0;
static void check(bool ok, const char *what)
{
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) fails++;
}

// Closed, consistently oriented surface, and V - E + F = 2.
static bool closed(const std::vector<Point>& p, const std::vector<std::vector<int>>& f,
                   std::string& why)
{
  std::map<std::pair<int, int>, int> dir;
  for (auto& face : f)
    for (size_t i = 0; i < face.size(); i++)
      dir[{face[i], face[(i + 1) % face.size()]}]++;
  for (auto& kv : dir)
    if (kv.second != 1 || !dir.count({kv.first.second, kv.first.first})) {
      why = "edge " + std::to_string(kv.first.first) + "-" +
            std::to_string(kv.first.second) + " not shared by two faces";
      return false;
    }
  std::vector<bool> used(p.size(), false);
  for (auto& face : f) for (int i : face) used[i] = true;
  int v = 0;
  for (bool u : used) v += u;
  int e = (int)dir.size() / 2, euler = v - e + (int)f.size();
  if (euler != 2) { why = "V - E + F = " + std::to_string(euler); return false; }
  // Outward: the centroid is behind each face's (Newell) normal.
  Point c = {0, 0, 0};
  for (auto& q : p) for (int k = 0; k < 3; k++) c[k] += q[k] / p.size();
  for (auto& face : f) {
    double n[3] = {0, 0, 0}, s = 0;
    for (size_t i = 0; i < face.size(); i++) {
      const Point &a = p[face[i]], &b = p[face[(i + 1) % face.size()]];
      n[0] += (a[1] - b[1]) * (a[2] + b[2]);
      n[1] += (a[2] - b[2]) * (a[0] + b[0]);
      n[2] += (a[0] - b[0]) * (a[1] + b[1]);
    }
    for (int k = 0; k < 3; k++) s += n[k] * (p[face[0]][k] - c[k]);
    if (s <= 0) { why = "a face turned inward"; return false; }
    // Convex: no reflex turn seen along the face's normal.
    for (size_t i = 0; i < face.size(); i++) {
      const Point &a = p[face[i]], &b = p[face[(i + 1) % face.size()]],
                  &d = p[face[(i + 2) % face.size()]];
      double u[3] = {b[0]-a[0], b[1]-a[1], b[2]-a[2]}, w[3] = {d[0]-b[0], d[1]-b[1], d[2]-b[2]};
      double x[3] = {u[1]*w[2]-u[2]*w[1], u[2]*w[0]-u[0]*w[2], u[0]*w[1]-u[1]*w[0]};
      double lu = std::sqrt(u[0]*u[0]+u[1]*u[1]+u[2]*u[2]), lw = std::sqrt(w[0]*w[0]+w[1]*w[1]+w[2]*w[2]);
      double ln = std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
      if (lu > 0 && lw > 0 && (x[0]*n[0]+x[1]*n[1]+x[2]*n[2]) / (lu*lw*ln) < -0.02) {
        why = "a concave face";
        return false;
      }
    }
  }
  return true;
}

static void shape(const char *name, const std::vector<Point>& p, int nf, int ne)
{
  auto f = ConvexHull::faces(p);
  auto e = ConvexHull::edges(f);
  char msg[200];
  snprintf(msg, sizeof msg, "%s: %d faces (want %d), %d edges (want %d)",
           name, (int)f.size(), nf, (int)e.size(), ne);
  check((int)f.size() == nf && (int)e.size() == ne, msg);
  if (nf < 2) return;
  std::string why;
  bool ok = closed(p, f, why);
  snprintf(msg, sizeof msg, "%s: closed and outward %s", name, why.c_str());
  check(ok, msg);
}

static double jitter(double a) { return a * (2.0 * rand() / RAND_MAX - 1); }

int main()
{
  char msg[240];
  const double r = 1.95;
  std::vector<Point> oct = {{r,0,0},{-r,0,0},{0,r,0},{0,-r,0},{0,0,r},{0,0,-r}};
  shape("octahedron", oct, 8, 12);
  std::vector<Point> tet = {{1,1,1},{1,-1,-1},{-1,1,-1},{-1,-1,1}};
  shape("tetrahedron", tet, 4, 6);
  std::vector<Point> cube;
  for (int i = 0; i < 8; i++) cube.push_back({i & 1 ? 1.4 : -1.4, i & 2 ? 1.4 : -1.4, i & 4 ? 1.4 : -1.4});
  shape("cube (square faces merged)", cube, 6, 12);
  std::vector<Point> cubo;   // cuboctahedron: 12-coordinate (perovskite A site)
  for (int a = 0; a < 3; a++)
    for (int s1 : {-1, 1}) for (int s2 : {-1, 1}) {
      Point q = {0, 0, 0};
      q[(a + 1) % 3] = 2.76 * s1 / std::sqrt(2.0);
      q[(a + 2) % 3] = 2.76 * s2 / std::sqrt(2.0);
      cubo.push_back(q);
    }
  shape("cuboctahedron", cubo, 14, 24);
  const double g = (1 + std::sqrt(5.0)) / 2;
  std::vector<Point> ico;
  for (int s1 : {-1, 1}) for (int s2 : {-1, 1}) {
    ico.push_back({0, (double)s1, s2 * g});
    ico.push_back({(double)s1, s2 * g, 0});
    ico.push_back({s1 * g, 0, (double)s2});
  }
  shape("icosahedron", ico, 20, 30);
  // A distorted octahedron (Jahn-Teller and a small tilt) stays 8 triangles.
  std::vector<Point> jt = {{2.0,0.05,0},{-1.9,0,0.03},{0,2.05,0},{0.02,-2.0,0},{0,0,2.3},{0,-0.04,-2.25}};
  shape("distorted octahedron", jt, 8, 12);
  // Square-planar ML4 with the centre's position given as a fifth point
  // inside: one face, the inner point not a vertex.
  std::vector<Point> sq = {{2,0,0},{-2,0,0},{0,2,0},{0,-2,0},{0,0,0}};
  auto f = ConvexHull::faces(sq);
  check(f.size() == 1 && f[0].size() == 4, "square planar: one face of four vertices");
  std::vector<Point> line = {{0,0,0},{1,0,0},{2,0,0},{3,0,0}};
  check(ConvexHull::faces(line).empty(), "collinear points: no face");
  // A hexagonal pyramid with its base puckered by up to 0.023 A, just over
  // the tolerance: faces merged by one triangle's plane must not overlap.
  std::vector<Point> hp = {{2,0,0.023},{1,1.7321,-0.006},{-1,1.7321,-0.0173},
                           {-2,0,0.0129},{-1,-1.7321,0.0012},{1,-1.7321,-0.0063},{0,0,2.0}};
  {
    std::string why;
    bool ok = closed(hp, ConvexHull::faces(hp), why);
    check(ok, ("puckered hexagonal pyramid: closed and outward " + why).c_str());
  }
  // Random puckering of pyramids, rings, octahedra and clouds on a sphere.
  srand(1432);
  int bad = 0, runs = 0;
  char what[120] = "";
  for (int t = 0; t < 2000; t++) {
    std::vector<Point> q;
    const double amp = 0.01 + 0.03 * (t % 4) / 3.0;
    if (t % 4 == 0) {          // hexagonal pyramid
      for (int i = 0; i < 6; i++)
        q.push_back({2 * std::cos(i * 1.0471976), 2 * std::sin(i * 1.0471976), jitter(amp)});
      q.push_back({0, 0, 2.0});
    } else if (t % 4 == 1) {   // hexagonal bipyramid
      for (int i = 0; i < 6; i++)
        q.push_back({2 * std::cos(i * 1.0471976) + jitter(amp),
                     2 * std::sin(i * 1.0471976) + jitter(amp), jitter(amp)});
      q.push_back({0, 0, 2.0});
      q.push_back({jitter(amp), jitter(amp), -2.0});
    } else if (t % 4 == 2) {   // octahedron
      for (const Point& o : oct) q.push_back({o[0] + jitter(amp), o[1] + jitter(amp), o[2] + jitter(amp)});
    } else {                   // 4-14 points on a sphere
      int n = 4 + t % 11;
      for (int i = 0; i < n; i++) {
        double z = 2.0 * rand() / RAND_MAX - 1, ph = 6.2831853 * rand() / RAND_MAX;
        double r = std::sqrt(1 - z*z);
        q.push_back({2.1 * r * std::cos(ph), 2.1 * r * std::sin(ph), 2.1 * z});
      }
    }
    auto ff = ConvexHull::faces(q);
    if (ff.size() < 2) continue;   // flat within the tolerance: one face
    runs++;
    std::string why;
    if (!closed(q, ff, why)) {
      if (!bad) snprintf(what, sizeof what, "case %d: %s", t, why.c_str());
      bad++;
    }
  }
  snprintf(msg, sizeof msg, "random puckered shells: %d of %d not closed %s", bad, runs, what);
  check(bad == 0 && runs > 1500, msg);
  // Shells with exactly coplanar points (face centres, cube corners),
  // turned at random and rounded to 6 decimals as a CIF gives them, or
  // moved by 1e-9: one rounding in the visibility test tears these.
  {
    const double h = 1.9525;
    std::vector<Point> cubeoct;   // SrTiO3 Ti, cut-off 3.5: 6 O + 8 Sr
    for (int k = 0; k < 3; k++) for (int sg : {-1, 1}) {
      Point q = {0, 0, 0}; q[k] = sg * h; cubeoct.push_back(q);
    }
    for (int i = 0; i < 8; i++) cubeoct.push_back({i & 1 ? h : -h, i & 2 ? h : -h, i & 4 ? h : -h});
    std::vector<Point> twenty = cubeoct;   // + 6 more on the cube's edges
    for (int k = 0; k < 3; k++) for (int sg : {-1, 1}) {
      Point q = {h, h, h}; q[k] = 0; q[(k + 1) % 3] *= sg; twenty.push_back(q);
    }
    std::vector<Point> cubo;   // cuboctahedron, 12 edge midpoints
    for (int k = 0; k < 3; k++) for (int a : {-1, 1}) for (int b : {-1, 1}) {
      Point q = {0, 0, 0}; q[(k + 1) % 3] = a * h; q[(k + 2) % 3] = b * h; cubo.push_back(q);
    }
    struct { const char *name; const std::vector<Point> *pts; } sets[] = {
      {"cube + octahedron (14)", &cubeoct}, {"20-point cube shell", &twenty},
      {"cuboctahedron", &cubo}};
    for (auto& set : sets)
      for (int mode = 0; mode < 2; mode++) {
        int nbad = 0;
        std::string first;
        for (int t = 0; t < 500; t++) {
          // A random rotation from a random unit quaternion.
          double q[4], l = 0;
          for (double& x : q) { x = jitter(1); l += x * x; }
          l = std::sqrt(l);
          for (double& x : q) x /= l;
          double w = q[0], x = q[1], y = q[2], z = q[3];
          double m[3][3] = {{1-2*(y*y+z*z), 2*(x*y-w*z), 2*(x*z+w*y)},
                            {2*(x*y+w*z), 1-2*(x*x+z*z), 2*(y*z-w*x)},
                            {2*(x*z-w*y), 2*(y*z+w*x), 1-2*(x*x+y*y)}};
          std::vector<Point> r;
          for (const Point& p0 : *set.pts) {
            Point o;
            for (int i = 0; i < 3; i++) {
              o[i] = m[i][0]*p0[0] + m[i][1]*p0[1] + m[i][2]*p0[2];
              o[i] = mode == 0 ? std::round(o[i] * 1e6) / 1e6 : o[i] + jitter(1e-9);
            }
            r.push_back(o);
          }
          // Shuffled: the insertion order must not matter.
          for (size_t i = r.size(); i > 1; i--) std::swap(r[i - 1], r[rand() % i]);
          std::string why;
          if (!closed(r, ConvexHull::faces(r), why)) { if (!nbad++) first = why; }
        }
        snprintf(msg, sizeof msg, "%s, 500 rotations %s: %d torn %s", set.name,
                 mode == 0 ? "rounded to 1e-6" : "moved by 1e-9", nbad, first.c_str());
        check(nbad == 0, msg);
      }
    // The faces must be the polyhedron's: 6 squares of the cube (the face
    // centres and edge midpoints lie on them), 8+6 for the cuboctahedron.
    auto f14 = ConvexHull::faces(cubeoct), f20 = ConvexHull::faces(twenty),
         fco = ConvexHull::faces(cubo);
    snprintf(msg, sizeof msg, "cube shells: 14 points %d faces, 20 points %d faces; cuboctahedron %d",
             (int)f14.size(), (int)f20.size(), (int)fco.size());
    check(f14.size() == 6 && f20.size() == 6 && fco.size() == 14, msg);
  }
  // A face merged across a reflex turn would be drawn folded: no merged
  // face may be concave. The first shell holds a quad that would be.
  {
    std::vector<Point> boom = {{0.8604,1.7452,-0.6161},{-0.6771,1.2165,-1.3759},
                               {-0.5604,1.1780,-1.5280},{-1.2396,1.3241,-0.7498}};
    int nbad = 0, runs = 0;
    std::string first;
    for (int t = 0; t < 1000; t++) {
      std::vector<Point> q = t == 0 ? boom : std::vector<Point>();
      int nv = 8 + t % 17;
      while ((int)q.size() < nv) {
        double z = 2.0 * rand() / RAND_MAX - 1, ph = 6.2831853 * rand() / RAND_MAX;
        double rr = 2.0 + jitter(0.05), s2 = std::sqrt(1 - z*z);
        q.push_back({rr * s2 * std::cos(ph), rr * s2 * std::sin(ph), rr * z});
      }
      runs++;
      std::string why;
      if (!closed(q, ConvexHull::faces(q), why)) { if (!nbad++) first = why; }
    }
    snprintf(msg, sizeof msg, "1000 near-spherical shells of 8-24 (one with a concave quad): %d bad %s",
             nbad, first.c_str());
    check(nbad == 0, msg);
  }
  // A planar six-ring puckered within the tolerance is one face.
  std::vector<Point> ring;
  for (int i = 0; i < 6; i++)
    ring.push_back({2 * std::cos(i * 1.0471976), 2 * std::sin(i * 1.0471976), i % 2 ? 0.008 : -0.008});
  auto rf = ConvexHull::faces(ring);
  check(rf.size() == 1 && rf[0].size() == 6, "six-ring puckered by 0.008 A: one face of six");
  // A large shell: the hull is O(n^2), so 300 points take milliseconds.
  std::vector<Point> big;
  for (int i = 0; i < 300; i++) {
    double z = 2.0 * rand() / RAND_MAX - 1, ph = 6.2831853 * rand() / RAND_MAX;
    double r = std::sqrt(1 - z*z);
    big.push_back({8 * r * std::cos(ph), 8 * r * std::sin(ph), 8 * z});
  }
  {
    std::string why;
    bool ok = closed(big, ConvexHull::faces(big), why);
    check(ok, ("300 points on a sphere: closed " + why).c_str());
  }
  // Near-planar shells. All points within the tolerance of one plane but
  // of no hull facet's (a puckered pentagon): one face. A rim just under
  // the tolerance with an apex well over it: its thin walls are faces, not
  // swallowed into the base.
  {
    const double hgt[5] = {.010, -.006, .012, -.012, -.011};
    std::vector<Point> pent;
    for (int i = 0; i < 5; i++)
      pent.push_back({2 * std::cos(i * 1.2566371), 2 * std::sin(i * 1.2566371), hgt[i]});
    auto pf = ConvexHull::faces(pent);
    check(pf.size() == 1 && pf[0].size() == 5,
          "pentagon puckered by up to 0.012 A: one face of five");
    // Points weighted to one side of the slab: its middle, not the
    // centroid, is the plane they are within tol of.
    std::vector<Point> lid;
    for (int i = 0; i < 5; i++)
      lid.push_back({2 * std::cos(i * 1.2566371), 2 * std::sin(i * 1.2566371), 0.0});
    lid.push_back({0, 0, 0.025});
    auto lf = ConvexHull::faces(lid);
    check(lf.size() == 1 && lf[0].size() == 5,
          "pentagon with a point 0.025 A above its centre: one face of five");
    std::vector<Point> rim;
    for (double z : {0.0, 0.015})
      for (int i = 0; i < 5; i++)
        rim.push_back({2 * std::cos(i * 1.2566371), 2 * std::sin(i * 1.2566371), z});
    rim.push_back({0, 0, 0.03});
    auto rmf = ConvexHull::faces(rim);
    snprintf(msg, sizeof msg, "pentagon with a 0.015 A rim and a point at 0.03: %d faces "
             "(want one face of five)", (int)rmf.size());
    check(rmf.size() == 1 && rmf[0].size() == 5, msg);
    for (double apex : {2.0, 0.05, 0.03}) {
      std::vector<Point> pyr = {{2,0,0},{0,2,0},{-2,0,0},{0,-2,0},
                                {2,0,0.015},{0,2,0.015},{-2,0,0.015},{0,-2,0.015},{0,0,apex}};
      auto f = ConvexHull::faces(pyr);
      std::string why;
      bool ok = closed(pyr, f, why);
      snprintf(msg, sizeof msg, "square with a 0.015 A rim, apex at %.2f: %d faces, closed %s",
               apex, (int)f.size(), why.c_str());
      // At 0.03 every point is within 0.015 A of the plane z = 0.015: flat.
      check(apex == 0.03 ? f.size() == 1 && f[0].size() == 4
                         : ok && (apex < 1 || f.size() == 9), msg);
    }
    int nbad = 0, runs = 0;
    std::string first;
    for (int t = 0; t < 5000; t++) {
      // A puckered n-gon and its copy a little above: a thin prism.
      int m = 3 + t % 6;
      double hh = 0.005 + 0.045 * rand() / RAND_MAX;
      std::vector<Point> q;
      for (int lid = 0; lid < 2; lid++)
        for (int i = 0; i < m; i++)
          q.push_back({2 * std::cos(i * 6.2831853 / m) + jitter(0.01),
                       2 * std::sin(i * 6.2831853 / m) + jitter(0.01),
                       lid * hh + jitter(0.005)});
      auto f = ConvexHull::faces(q);
      if (f.size() < 2) continue;
      runs++;
      std::string why;
      if (!closed(q, f, why)) { if (!nbad++) first = why; }
    }
    snprintf(msg, sizeof msg, "5000 thin puckered prisms: %d of %d bad %s", nbad, runs,
             first.c_str());
    check(nbad == 0 && runs > 1000, msg);
  }
  printf(fails ? "FAILED: %d\n" : "PASSED\n", fails);
  return fails ? 1 : 0;
}
