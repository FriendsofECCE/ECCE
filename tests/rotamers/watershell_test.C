// Completing the shell of a bound ion with water (#643).
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "tdat/WaterShell.H"

using namespace watershell;

static int failed = 0;
static void check(bool ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failed++;
}
static double gap(const Vec& a, const Vec& b)
{
  return sqrt(pow(a[0]-b[0], 2) + pow(a[1]-b[1], 2) + pow(a[2]-b[2], 2));
}
static double angle(const Vec& a, const Vec& m, const Vec& b)
{
  const double p = gap(a, m), q = gap(b, m), r = gap(a, b);
  return acos(std::max(-1.0, std::min(1.0, (p*p + q*q - r*r) / (2*p*q)))) * 180 / M_PI;
}

int main()
{
  const Vec m = {{1, 2, 3}};
  auto at = [&](double x, double y, double z) { return Vec{{m[0]+x, m[1]+y, m[2]+z}}; };
  bool tight = false;

  //  fac-Mg(NH...)3, H left out: three waters, each trans to one N.
  std::vector<std::string> el = {"Mg", "N", "N", "N"};
  std::vector<Vec> xyz = {m, at(2.1, 0, 0), at(0, 2.1, 0), at(0, 0, 2.1)};
  std::vector<int> d = donors(el, xyz, {{0,1},{0,2}}, 0);
  check(d.size() == 3, "donors: two bonded and one only near");
  std::vector<Water> w = complete(el, xyz, 0, d, 3, 2.08, tight);
  bool trans = w.size() == 3, length = true, away = true, water = true;
  for (int i = 1; i <= 3; i++) {
    double widest = 0;
    for (const Water& x : w) widest = std::max(widest, angle(x.o, m, xyz[i]));
    if (widest < 179) trans = false;
  }
  for (const Water& x : w) {
    if (fabs(gap(x.o, m) - 2.08) > 1.e-6) length = false;
    if (fabs(gap(x.h1, m) - gap(x.h2, m)) > 1.e-6 || gap(x.h1, m) < 2.6) away = false;
    if (fabs(gap(x.o, x.h1) - 0.96) > 1.e-6 || fabs(angle(x.h1, x.o, x.h2) - 104.5) > 0.01)
      water = false;
  }
  for (const Water& x : w)
    printf("     N-Mg-O %.1f %.1f %.1f\n", angle(x.o, m, xyz[1]), angle(x.o, m, xyz[2]),
           angle(x.o, m, xyz[3]));
  check(trans, "three waters, each trans to a donor");
  check(length, "at the distance asked for");
  check(away && water, "H point away from the ion; O-H 0.96, H-O-H 104.5");
  check(!tight, "with room");

  //  One free place of an octahedron.
  xyz = {m, at(2, 0, 0), at(-2, 0, 0), at(0, 2, 0), at(0, -2, 0), at(0, 0, 2)};
  el = {"Ni", "O", "O", "O", "O", "O"};
  w = complete(el, xyz, 0, donors(el, xyz, {}, 0), 1, 2.06, tight);
  check(w.size() == 1 && angle(w[0].o, m, xyz[5]) > 179.5, "the sixth place is found");

  //  A methyl group in that place: the water goes there, and it is said.
  el.push_back("C");
  xyz.push_back(at(0, 0, -2.9));
  complete(el, xyz, 0, donors(el, xyz, {}, 0), 1, 2.06, tight);
  check(tight, "no room is told");

  //  A bare ion: 6 an octahedron, 4 a tetrahedron.
  el = {"Fe"};
  xyz = {m};
  w = complete(el, xyz, 0, {}, 6, 2.1, tight);
  double least = 180;
  for (size_t i = 0; i < w.size(); i++)
    for (size_t j = 0; j < i; j++) least = std::min(least, angle(w[i].o, m, w[j].o));
  check(w.size() == 6 && least > 89, "bare ion, 6: octahedron");
  w = complete(el, xyz, 0, {}, 4, 2.1, tight);
  least = 180;
  for (size_t i = 0; i < w.size(); i++)
    for (size_t j = 0; j < i; j++) least = std::min(least, angle(w[i].o, m, w[j].o));
  check(w.size() == 4 && least > 109, "bare ion, 4: tetrahedron");
  check(isMetal("La") && !isMetal("N") && !isMetal("Nub"), "what an ion is");
  if (failed) printf("%d failed\n", failed);
  return failed ? 1 : 0;
}
