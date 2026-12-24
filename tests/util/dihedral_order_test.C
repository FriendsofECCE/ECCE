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
  return failures ? 1 : 0;
}
