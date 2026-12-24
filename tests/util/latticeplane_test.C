// Lattice planes clipped by a cell (#992). No arguments: cubic cases with
// known areas. With "a1..c3 h k l offset": prints "area d corners" for
// latticeplane_numpy_test.py to check against numpy.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "util/LatticePlane.H"

using namespace LatticePlane;
static int fails = 0;
static void check(bool ok, const char *what)
{
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) fails++;
}
static bool near(double a, double b) { return std::fabs(a - b) < 1e-9 * (1 + std::fabs(b)); }

int main(int argc, char **argv)
{
  if (argc == 14) {
    Cell c;
    for (int i = 0; i < 9; i++) c[i / 3][i % 3] = atof(argv[1 + i]);
    int h = atoi(argv[10]), k = atoi(argv[11]), l = atoi(argv[12]), m = atoi(argv[13]);
    LatticePlane::Polygon p = clip(c, h, k, l, m);
    printf("%.12g %.12g %d\n", p.area, dSpacing(c, h, k, l), (int)p.corners.size());
    return 0;
  }
  const double a = 4.0;
  Cell cube = {{{a, 0, 0}, {0, a, 0}, {0, 0, a}}};
  auto one = [&](int h, int k, int l) { return planes(cube, h, k, l, false); };
  check(one(1, 0, 0).size() == 1 && near(one(1, 0, 0)[0].area, a*a), "100 is a face, a^2");
  check(one(1, 0, 0)[0].corners.size() == 4, "100 has 4 corners");
  check(near(one(1, 1, 0)[0].area, a*a*std::sqrt(2.0)), "110 diagonal plane, a^2 sqrt2");
  check(one(1, 1, 0)[0].corners.size() == 4, "110 is a rectangle");
  check(near(one(1, 1, 1)[0].area, a*a*std::sqrt(3.0)/2), "111 triangle, a^2 sqrt3/2");
  check(one(1, 1, 1)[0].corners.size() == 3, "111 has 3 corners");
  check(near(one(2, 0, 0)[0].area, a*a), "200 plane at a/2, a^2");
  check(near(one(-1, 0, 0)[0].area, a*a), "-100 is a face");
  check(near(one(-1, -1, -1)[0].area, a*a*std::sqrt(3.0)/2), "-1-1-1 as 111");
  check(near(one(1, -1, 1)[0].area, a*a*std::sqrt(3.0)/2), "1-11 triangle");
  check(near(one(0, 1, 1)[0].area, a*a*std::sqrt(2.0)), "h = 0: 011 rectangle");
  check(planes(cube, 1, 0, 0, true).size() == 2, "family 100: both faces");
  check(planes(cube, 2, 0, 0, true).size() == 3, "family 200: x = 0, 1/2, 1");
  check(planes(cube, 1, 1, 0, true).size() == 1, "family 110: one plane x+y=1");
  check(planes(cube, 1, 1, 1, true).size() == 2, "family 111: x+y+z = 1, 2");
  check(planes(cube, 2, 2, 0, true).size() == 3, "family 220: x+y=1/2,1,3/2");
  check(near(dSpacing(cube, 1, 0, 0), a), "d100 = a");
  check(near(dSpacing(cube, 1, 1, 0), a/std::sqrt(2.0)), "d110 = a/sqrt2");
  check(near(dSpacing(cube, 1, 1, 1), a/std::sqrt(3.0)), "d111 = a/sqrt3");
  check(near(dSpacing(cube, -2, 1, 0), a/std::sqrt(5.0)), "d(-210) = a/sqrt5");
  check(dSpacing(cube, 0, 0, 0) == 0.0, "d000 = 0");
  // Family area times d times count = volume.
  double sum = 0;
  for (auto& p : planes(cube, 1, 1, 1, true)) sum += p.area;
  check(near(sum, a*a*std::sqrt(3.0)), "family 111 area, two triangles");
  return fails ? 1 : 0;
}
