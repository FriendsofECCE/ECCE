// Area and volume of the two molecular surfaces (#969), against exact
// formulas and, for benzene, "gmx sasa" (2021 and later) with the same radii.
#include "dock/MolSurface.H"
#include <cmath>
#include <cstdio>
#include <string>
using std::vector;

static int failures = 0;

static void check(const char *what, double got, double want, double percent)
{
  const double off = 100 * (got - want) / want;
  const bool ok = std::fabs(off) <= percent;
  printf("%-4s %-38s %9.3f, expected %9.3f (%+.2f %%)\n", ok ? "ok" : "FAIL", what, got, want, off);
  if (!ok) failures++;
}

int main()
{
  const double r = 1.7, p = 1.4, d = 3.0, R = r + p, h = 0.2;
  const auto run = [&](const vector<double>& c, const vector<double>& rad, MolSurface::Kind kind) {
    return MolSurface::measured(c, rad, kind, p, h);
  };
  const vector<double> one{0.03, 0.07, -0.05}, two{0, 0, 0, d * 0.6, 0, d * 0.8};
  MolSurface::Mesh m = run(one, {r}, MolSurface::EXCLUDED);
  check("sphere, excluded: area", m.area, 4 * M_PI * r * r, 0.5);
  check("sphere, excluded: volume", m.volume, 4 * M_PI * r * r * r / 3, 1.0);
  m = run(one, {r}, MolSurface::ACCESSIBLE);
  check("sphere, accessible: area", m.area, 4 * M_PI * R * R, 0.5);
  check("sphere, accessible: volume", m.volume, 4 * M_PI * R * R * R / 3, 0.5);

  // Each sphere less the cap beyond the plane halfway.
  double cap = R - d / 2;
  m = run(two, {r, r}, MolSurface::ACCESSIBLE);
  check("two spheres, accessible: area", m.area, 2 * (4 * M_PI * R * R - 2 * M_PI * R * cap), 0.5);
  check("two spheres, accessible: volume", m.volume,
        2 * (4 * M_PI * R * R * R / 3 - M_PI * cap * cap * (3 * R - cap) / 3), 0.5);

  // The rolling probe leaves a saddle: part of a torus of ring radius t.
  const double sa = d / 2 / R, a = std::asin(sa), t = std::sqrt(R * R - d * d / 4);
  double neck = 0;
  const int steps = 20000;
  for (int i = 0; i < steps; i++) {
    const double f = -a + (i + 0.5) * 2 * a / steps, w = t - p * std::cos(f);
    neck += M_PI * w * w * p * std::cos(f) * 2 * a / steps;
  }
  cap = r - r * sa;
  m = run(two, {r, r}, MolSurface::EXCLUDED);
  check("two spheres, excluded: area", m.area,
        2 * (4 * M_PI * r * r - 2 * M_PI * r * cap) + 4 * M_PI * p * (t * a - p * sa), 1.0);
  check("two spheres, excluded: volume", m.volume,
        2 * (4 * M_PI * r * r * r / 3 - M_PI * cap * cap * (3 * r - cap) / 3) + neck, 1.0);

  vector<double> benzene, radii;
  for (int i = 0; i < 6; i++)
    for (double q : {1.397, 2.481}) {
      benzene.insert(benzene.end(), {q * std::cos(i * M_PI / 3), q * std::sin(i * M_PI / 3), 0});
      radii.push_back(q < 2 ? 1.7 : 1.2);
    }
  m = run(benzene, radii, MolSurface::ACCESSIBLE);
  check("benzene, accessible: area", m.area, 244.3, 0.7);
  check("benzene, accessible: volume", m.volume, 326, 0.7);
  m = run(benzene, radii, MolSurface::EXCLUDED);
  printf("     benzene, excluded: %.2f, %.2f\n", m.area, m.volume);
  return failures ? 1 : 0;
}
