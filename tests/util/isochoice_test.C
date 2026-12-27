/* Starting isovalues from the grid (#1559): the enclosed fraction holds on
 * a finer grid, and the bond value lies just below the density between two
 * bonded atoms. */
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>
#include "util/IsoChoice.H"

static int failures = 0;
static void check(bool ok, const char *what)
{
  printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  failures += !ok;
}

struct Grid {
  int dims[3];
  double origin[3], corner[3];
  std::vector<float> f;
};

static Grid fill(double half, double h, const std::function<double(double, double, double)>& fn)
{
  Grid g;
  const int n = int(std::lround(2 * half / h)) + 1;
  for (int k = 0; k < 3; k++) {
    g.dims[k] = n;
    g.origin[k] = -half;
    g.corner[k] = half;
  }
  g.f.resize(size_t(n) * n * n);
  for (int z = 0; z < n; z++)
    for (int y = 0; y < n; y++)
      for (int x = 0; x < n; x++)
        g.f[x + size_t(n) * (y + size_t(n) * z)] =
            float(fn(-half + x * h, -half + y * h, -half + z * h));
  return g;
}

int main()
{
  //  A p-like orbital, z exp(-r): two lobes of opposite sign.
  auto orb = [](double x, double y, double z) {
    return z * std::exp(-std::sqrt(x * x + y * y + z * z));
  };
  Grid coarse = fill(10.0, 0.25, orb), fine = fill(10.0, 0.125, orb);
  const double v = IsoChoice::enclosing(coarse.f.data(), coarse.f.size(), 0.90, true);
  const double onCoarse = IsoChoice::enclosedFraction(coarse.f.data(), coarse.f.size(), v, true);
  const double onFine = IsoChoice::enclosedFraction(fine.f.data(), fine.f.size(), v, true);
  printf("orbital: iso %.5f encloses %.4f (grid), %.4f (finer grid)\n", v, onCoarse, onFine);
  check(v > 0 && std::fabs(onCoarse - 0.90) < 0.005, "orbital: 90 % on its own grid");
  check(std::fabs(onFine - 0.90) < 0.01, "orbital: 0.90 +- 0.01 on a grid twice as fine");

  //  Two "atoms" 4 bohr apart: rho = exp(-2|r-a|) + exp(-2|r-b|).
  const double a[3] = {0, 0, -2}, b[3] = {0, 0, 2};
  auto rho = [&](double x, double y, double z) {
    return std::exp(-2 * std::sqrt(x * x + y * y + (z - a[2]) * (z - a[2]))) +
           std::exp(-2 * std::sqrt(x * x + y * y + (z - b[2]) * (z - b[2])));
  };
  Grid dens = fill(8.0, 0.2, rho);
  const double rv = IsoChoice::enclosing(dens.f.data(), dens.f.size(), 0.95, false);
  check(std::fabs(IsoChoice::enclosedFraction(dens.f.data(), dens.f.size(), rv, false) - 0.95) < 0.005,
        "density: 95 % of the electrons");
  const double lo = IsoChoice::segmentMinimum(dens.f.data(), dens.dims, dens.origin,
                                              dens.corner, a, b);
  const double mid = 2 * std::exp(-4.0);
  printf("bond: lowest %.6f, midpoint %.6f\n", lo, mid);
  check(std::fabs(lo - mid) / mid < 0.03, "bond: the lowest density is the midpoint's");
  const double bondIso = IsoChoice::BOND_SHARE * lo;
  bool joined = true;
  for (int s = 0; s <= 100; s++) joined = joined && rho(0, 0, -2 + 0.04 * s) > bondIso;
  check(joined, "bond: every point of the bond lies inside the surface");

  const double node[3] = {dens.origin[0] + 0.2 * 3, dens.origin[1] + 0.2 * 5, dens.origin[2] + 0.2 * 7};
  check(std::fabs(IsoChoice::sample(dens.f.data(), dens.dims, dens.origin, dens.corner, node) -
                  dens.f[3 + dens.dims[0] * (5 + dens.dims[1] * 7)]) < 1e-6,
        "sample: a grid node gives its own value");

  const float none[4] = {0, 0, 0, 0};
  check(IsoChoice::enclosing(none, 4, 0.9, true) == 0.0, "an empty grid gives 0");
  return failures ? 1 : 0;
}
