//  The dots of an orbital cloud (#786) against closed integrals of |psi|^2:
//  hydrogen 1s and 2pz, lengths in bohr.
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

#include "tdat/DotCloud.H"

using std::vector;

static int failures = 0;

static void check(const char *what, double found, double expected, double tol)
{
  const bool ok = std::fabs(found - expected) <= tol;
  std::printf("%s %s: %.4f, expected %.4f +- %.4f\n", ok ? "ok  " : "FAIL",
              what, found, expected, tol);
  if (!ok) failures++;
}

struct Grid {
  int dims[3];
  double origin[3], corner[3];
  vector<float> f;
};

//  Unequal edges, so a mix-up of the axes shows.
static Grid make(int nx, int ny, int nz, double half,
                 std::function<double(double, double, double)> psi)
{
  Grid g = {{nx, ny, nz}, {-half, -half, -half}, {half, half, half}, {}};
  for (int k = 0; k < nz; k++)
    for (int j = 0; j < ny; j++)
      for (int i = 0; i < nx; i++)
        g.f.push_back(float(psi(-half + 2*half*i/(nx - 1),
                                -half + 2*half*j/(ny - 1),
                                -half + 2*half*k/(nz - 1))));
  return g;
}

static double fraction(const vector<float>& p, int total,
                       std::function<bool(double, double, double)> in)
{
  int n = 0;
  for (size_t i = 0; i + 2 < p.size(); i += 3) n += in(p[i], p[i+1], p[i+2]);
  return double(n) / total;
}

static double within(double r, double x, double y, double z)
{ return x*x + y*y + z*z < r*r; }

int main()
{
  const int N = 40000;
  //  Four standard deviations of a fraction, plus the grid's own error.
  auto tol = [&](double p) { return 4*std::sqrt(p*(1 - p)/N) + 0.004; };

  Grid s = make(101, 111, 121, 9.0, [](double x, double y, double z) {
    return std::exp(-std::sqrt(x*x + y*y + z*z)); });
  DotCloud::Cloud c = DotCloud::sample(s.f.data(), s.dims, s.origin, s.corner, true, N);
  check("1s: dots drawn", c.positive.size()/3.0, N, 0);
  check("1s: dots of the other sign", c.negative.size(), 0, 0);
  for (double r : {1.0, 2.0, 3.0}) {
    const double p = 1 - std::exp(-2*r)*(1 + 2*r + 2*r*r);
    check("1s: inside a sphere", fraction(c.positive, N,
          [r](double x, double y, double z) { return within(r, x, y, z); }), p, tol(p));
  }
  check("1s: x > 0", fraction(c.positive, N,
        [](double x, double, double) { return x > 0; }), 0.5, tol(0.5));

  //  The density itself: |rho| and not its square.
  Grid d = make(101, 111, 121, 9.0, [](double x, double y, double z) {
    return std::exp(-2*std::sqrt(x*x + y*y + z*z)); });
  DotCloud::Cloud cd = DotCloud::sample(d.f.data(), d.dims, d.origin, d.corner, false, N);
  const double p2 = 1 - std::exp(-4.0)*13;
  check("1s density: inside 2 bohr", fraction(cd.positive, N,
        [](double x, double y, double z) { return within(2, x, y, z); }), p2, tol(p2));

  //  An even number of points along z: the nodal plane lies inside a cell.
  for (int nz : {100, 101}) {
    Grid p = make(81, 91, nz, 18.0, [](double x, double y, double z) {
      return z*std::exp(-0.5*std::sqrt(x*x + y*y + z*z)); });
    DotCloud::Cloud cp = DotCloud::sample(p.f.data(), p.dims, p.origin, p.corner, true, N);
    check("2p: dots drawn", (cp.positive.size() + cp.negative.size())/3.0, N, 0);
    check("2p: positive share", cp.positive.size()/3.0/N, 0.5, tol(0.5));
    check("2p: positive dots below the plane", fraction(cp.positive, N,
          [](double, double, double z) { return z < 0; }), 0, 0);
    check("2p: negative dots above the plane", fraction(cp.negative, N,
          [](double, double, double z) { return z > 0; }), 0, 0);
    vector<float> all = cp.positive;
    all.insert(all.end(), cp.negative.begin(), cp.negative.end());
    //  Radial part r^4 e^-r/24; the angle gives a cone |cos| > c 1 - c^3.
    double q = 0, term = 1;
    for (int k = 0; k <= 4; k++) { q += term; term *= 5.0/(k + 1); }
    const double in5 = 1 - std::exp(-5.0)*q;
    check("2p: inside 5 bohr", fraction(all, N,
          [](double x, double y, double z) { return within(5, x, y, z); }), in5, tol(in5));
    check("2p: within 60 degrees of the axis", fraction(all, N,
          [](double x, double y, double z) {
            return z*z > 0.25*(x*x + y*y + z*z); }), 0.875, tol(0.875));
    //  |psi|^2 = z^2 e^-r/(32 pi), so the thin slab |z| < a holds
    //  (2 a^3/3)(2 pi)/(32 pi) = a^3/24 of the electron.
    const double a = 0.36, thin = a*a*a/24;
    const double seen = fraction(all, N,
          [a](double, double, double z) { return std::fabs(z) < a; });
    check("2p: dots at the nodal plane", seen, thin, 0.001);
  }

  DotCloud::Cloud again = DotCloud::sample(s.f.data(), s.dims, s.origin, s.corner, true, N);
  check("same seed, same dots", again.positive == c.positive, 1, 0);
  vector<float> zero(8, 0.0f);
  const int two[3] = {2, 2, 2};
  check("zero field: no dots", DotCloud::sample(zero.data(), two, s.origin,
        s.corner, true, N).positive.size(), 0, 0);
  std::printf("%d failures\n", failures);
  return failures ? 1 : 0;
}
