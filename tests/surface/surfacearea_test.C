// SurfaceArea (#1332): accessible area and volume per atom against the exact
// formulas for spheres, convergence with the number of points, polar atoms.
#include "tdat/SurfaceArea.H"
#include <cmath>
#include <cstdio>
#include <stdexcept>
using std::vector;

static int failures = 0;

static void ok(const char *what, bool good)
{
  printf("%-4s %s\n", good ? "ok" : "FAIL", what);
  if (!good) failures++;
}

static void near(const char *what, double got, double want, double percent)
{
  const double off = want ? 100 * (got - want) / want : got;
  printf("%-4s %-44s %10.4f, expected %10.4f (%+.3f %%)\n", std::fabs(off) <= percent ? "ok" : "FAIL",
         what, got, want, off);
  if (!(std::fabs(off) <= percent)) failures++;
}

int main()
{
  const double p = 1.4, ra = 1.7, rb = 1.2, d = 2.0;
  using SurfaceArea::accessible;
  SurfaceArea::Areas a = accessible({5, -3, 2}, {ra}, p);
  near("one sphere: area", a.area, 4 * M_PI * 3.1 * 3.1, 1e-6);
  near("one sphere: volume", a.volume, 4 * M_PI * std::pow(3.1, 3) / 3, 1e-6);

  // Two unequal spheres: each loses the cap beyond the plane they meet in.
  const double A = ra + p, B = rb + p, xa = (d * d + A * A - B * B) / (2 * d), xb = d - xa;
  const double areaA = 2 * M_PI * A * (A + xa), areaB = 2 * M_PI * B * (B + xb);
  const auto cut = [](double R, double x) { return M_PI * (R + x) * (R + x) * (2 * R - x) / 3; };
  const vector<double> two{1, 1, 1, 1 + d * 0.6, 1, 1 + d * 0.8};
  a = accessible(two, {ra, rb}, p);
  near("two spheres: area of the first", a.atom[0], areaA, 0.5);
  near("two spheres: area of the second", a.atom[1], areaB, 0.5);
  near("two spheres: volume", a.volume, cut(A, xa) + cut(B, xb), 0.5);
  near("two spheres: atoms add up", a.atom[0] + a.atom[1], a.area, 1e-9);
  // One direction can be lucky: the error is the root mean square over many.
  double rms[3];
  const int points[3] = {100, 1000, 10000}, directions = 200;
  for (int i = 0; i < 3; i++) {
    double sum = 0, bias = 0;
    for (int k = 0; k < directions; k++) {
      const double z = 1 - (2 * k + 1.0) / directions, r = std::sqrt(1 - z * z), f = 2.4 * k;
      const double off = 100 * (accessible({0, 0, 0, d * r * std::cos(f), d * r * std::sin(f), d * z},
                                           {ra, rb}, p, points[i]).area / (areaA + areaB) - 1);
      sum += off * off / directions;
      bias += off / directions;
    }
    rms[i] = std::sqrt(sum);
    printf("     %5d points: error of the area %.4f %%, mean %.4f %%\n", points[i], rms[i], bias);
  }
  ok("ten times the points, less than a third of the error", rms[1] < rms[0] / 3 && rms[2] < rms[1] / 3);
  ok("1000 points are good to 0.5 %", rms[1] < 0.5);

  a = accessible({0, 0, 0, 40, 0, 0}, {ra, rb}, p);
  near("two spheres far apart: area", a.area, 4 * M_PI * (A * A + B * B), 1e-6);
  near("two spheres far apart: volume", a.volume, 4 * M_PI * (A * A * A + B * B * B) / 3, 1e-6);
  //  A pair and a third sphere: moving the third changes nothing.
  const double by = accessible({0, 0, 0, 1.5, 0, 0, 10, 0, 0}, {ra, ra, ra}, p).volume;
  near("a third sphere 10 A off: volume", by, accessible({0, 0, 0, 1.5, 0, 0}, {ra, ra}, p).volume +
       4 * M_PI * A * A * A / 3, 1e-6);
  near("a third sphere 100000 A off: volume", accessible({0, 0, 0, 1.5, 0, 0, 100000, 0, 0}, {ra, ra, ra}, p).volume,
       by, 1e-6);
  a = accessible({0, 0, 0, 0, 0, 0}, {ra, ra}, p);
  near("the same sphere twice counts once", a.area, 4 * M_PI * A * A, 1e-6);
  a = accessible({0, 0, 0, 0.1, 0, 0}, {ra, 0.5}, p);
  near("a sphere inside another has no area", a.atom[1], 0, 0);
  near("and takes none", a.atom[0], 4 * M_PI * A * A, 1e-6);
  ok("no atoms give no area", accessible({}, {}, p).area == 0 && SurfaceArea::excluded({}, {}, p).area == 0);
  bool refused = false;
  try { accessible({0, 0, 0}, {ra, rb}, p); } catch (const std::invalid_argument&) { refused = true; }
  ok("coordinates and radii of different length are refused", refused);

  a = SurfaceArea::excluded({5, -3, 2}, {ra}, p);
  near("one sphere, excluded: area", a.area, 4 * M_PI * ra * ra, 0.5);
  near("one sphere, excluded: volume", a.volume, 4 * M_PI * ra * ra * ra / 3, 1);
  a = SurfaceArea::excluded({0, 0, 0, 1.5, 0, 0}, {ra, ra}, p);
  near("two equal spheres, excluded: halves", a.atom[0], a.area / 2, 1);

  // Methanol: O and its H are polar, C and its H are not.
  const vector<bool> polar = SurfaceArea::polarAtoms(
      {6, 8, 1, 1, 1, 1}, {0, 0, 0, 1.42, 0, 0, 1.74, 0.9, 0, -0.36, 1.03, 0, -0.36, -0.51, 0.89, -0.36, -0.51, -0.89});
  ok("methanol: O and the H on it are polar", polar == vector<bool>({false, true, true, false, false, false}));
  return failures ? 1 : 0;
}
