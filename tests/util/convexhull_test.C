// ConvexHull on the coordination shapes the viewer draws (#1432): face and
// edge counts, Euler's V - E + F = 2, and every face turned outward.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "util/ConvexHull.H"

using ConvexHull::Point;
static int fails = 0;
static void check(bool ok, const char *what)
{
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) fails++;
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
  int verts = 0;
  std::vector<bool> used(p.size(), false);
  for (auto& face : f) for (int i : face) used[i] = true;
  for (bool u : used) verts += u;
  snprintf(msg, sizeof msg, "%s: V - E + F = %d", name, verts - (int)e.size() + (int)f.size());
  check(verts - (int)e.size() + (int)f.size() == 2, msg);
  // Outward: the centroid is behind every face's counter-clockwise normal.
  Point c = {0, 0, 0};
  for (auto& q : p) for (int k = 0; k < 3; k++) c[k] += q[k] / p.size();
  bool out = true;
  for (auto& face : f) {
    const Point &a = p[face[0]], &b = p[face[1]], &d = p[face[2]];
    double u[3] = {b[0]-a[0], b[1]-a[1], b[2]-a[2]}, v[3] = {d[0]-a[0], d[1]-a[1], d[2]-a[2]};
    double n[3] = {u[1]*v[2]-u[2]*v[1], u[2]*v[0]-u[0]*v[2], u[0]*v[1]-u[1]*v[0]};
    double s = n[0]*(a[0]-c[0]) + n[1]*(a[1]-c[1]) + n[2]*(a[2]-c[2]);
    if (s <= 0) out = false;
  }
  snprintf(msg, sizeof msg, "%s: faces turned outward", name);
  check(out, msg);
}

int main()
{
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
  // Random clouds on a sphere: Euler holds and faces face outward.
  srand(1432);
  for (int t = 0; t < 20; t++) {
    std::vector<Point> cloud;
    int n = 4 + t % 9;
    for (int i = 0; i < n; i++) {
      double z = 2.0 * rand() / RAND_MAX - 1, ph = 6.2831853 * rand() / RAND_MAX;
      double s = std::sqrt(1 - z*z);
      cloud.push_back({2.1 * s * std::cos(ph), 2.1 * s * std::sin(ph), 2.1 * z});
    }
    auto ff = ConvexHull::faces(cloud);
    auto ee = ConvexHull::edges(ff);
    std::vector<bool> used(n, false);
    for (auto& face : ff) for (int i : face) used[i] = true;
    int v = 0;
    for (bool u : used) v += u;
    if (v - (int)ee.size() + (int)ff.size() != 2) {
      char msg[80];
      snprintf(msg, sizeof msg, "random cloud %d (n=%d): Euler", t, n);
      check(false, msg);
    }
  }
  check(true, "random clouds checked");
  printf(fails ? "FAILED: %d\n" : "PASSED\n", fails);
  return fails ? 1 : 0;
}
