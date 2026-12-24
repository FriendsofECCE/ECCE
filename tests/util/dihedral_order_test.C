/* A dihedral scan from 180 to 540 degrees is shown from -180 to 180. */
#include <cstdio>
#include "util/DihedralOrder.H"

static int failures = 0;
static void check(bool ok, const char *what)
{
  printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  failures += !ok;
}

int main()
{
  std::vector<double> c;
  std::vector<size_t> order;
  for (int i = 0; i <= 36; i++) c.push_back(180.0 + 10 * i);
  check(dihedralOrder(c, order), "180..540 is reordered");
  bool even = c.size() == 37;
  for (size_t i = 0; even && i < c.size(); i++) even = std::fabs(c[i] - (-180.0 + 10 * i)) < 1e-9;
  check(even, "it becomes -180..180 in steps of 10");
  check(c[18] == 0 && order[18] == 18, "360 (step 19) is 0");

  c = {90, 150, 210, 270, 330, 390};
  dihedralOrder(c, order);
  check(c == std::vector<double>({-150, -90, -30, 30, 90, 150}) &&
        order == std::vector<size_t>({2, 3, 4, 5, 0, 1}),
        "a scan from 90: the angles rise, the steps are kept");

  c = {180, 90, 0, -90, -180};
  const std::vector<double> was = c;
  check(!dihedralOrder(c, order) && c == was, "a scan within -180..180 is left alone");
  //  Whatever the order asked for, each place keeps the angle of its own step,
  //  and joining does not move the ends of a full turn.
  for (const std::vector<double>& scan : { std::vector<double>({540, 450, 360, 270, 180}),
       std::vector<double>({180, 270, 360, 450, 540}), std::vector<double>({60, 0, -60}) })
    for (bool degrees : { false, true }) {
      std::vector<double> plain = scan, joined = scan;
      const std::vector<size_t> p = curveOrder(plain, degrees, false), j = curveOrder(joined, degrees, true);
      bool same = true, rises = true;
      for (size_t i = 0; i < scan.size(); i++) {
        same = same && std::fabs(std::remainder(plain[i] - scan[p[i]], 360)) < 1e-9 &&
               std::fabs(std::remainder(joined[i] - scan[j[i]], 360)) < 1e-9;
        rises = rises && (i == 0 || joined[i] > joined[i - 1]);
      }
      check(same, "each place has the angle of its step");
      check(rises, "a joined curve rises");
      if (degrees && std::fabs(scan[0]) >= 180) check(plain == joined && p == j, "joined or not: the same ends");
    }
  std::vector<double> d = {540, 450, 360, 270, 180};
  check(curveOrder(d, true, true) == std::vector<size_t>({0, 3, 2, 1, 4}) && d[0] == -180 && d[4] == 180,
        "a descending turn: step 1 at -180, step 5 at 180");
  return failures ? 1 : 0;
}
