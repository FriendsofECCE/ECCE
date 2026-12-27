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

  // One cell of a periodic solid (#1551): the atom's images make the surface,
  // pieces of it in the cell add up to one atom's share, area and volume per cell.
  const auto inCell = [&](const vector<double>& c, double rad, const MolSurface::Cell& cell,
                          MolSurface::Kind kind) {
    vector<double> ic, ir;
    vector<int> image;
    MolSurface::cellImages(c, {rad}, cell, p, h, ic, ir, image);
    return MolSurface::measuredInCell(ic, ir, cell, kind, p, h);
  };
  const auto isZero = [](const char *what, double got, double slack) {
    const bool ok = std::fabs(got) <= slack;
    printf("%-4s %-38s %9.3f, expected     0.000\n", ok ? "ok" : "FAIL", what, got);
    if (!ok) failures++;
  };
  // Spheres apart: a whole sphere per cell, though the atom sits on the corner.
  MolSurface::Cell wide{{0, 0, 0}, {8, 0, 0, 0, 8, 0, 0, 0, 8}};
  m = inCell({0, 0, 0}, r, wide, MolSurface::ACCESSIBLE);
  check("cubic cell 8 A, accessible: area", m.area, 4 * M_PI * R * R, 0.7);
  check("cubic cell 8 A, accessible: volume", m.volume, 4 * M_PI * R * R * R / 3, 1.0);
  m = inCell({0, 0, 0}, r, wide, MolSurface::EXCLUDED);
  check("cubic cell 8 A, excluded: area", m.area, 4 * M_PI * r * r, 1.0);
  check("cubic cell 8 A, excluded: volume", m.volume, 4 * M_PI * r * r * r / 3, 1.5);
  MolSurface::Cell hex{{-1, 2, 0.5}, {8, 0, 0, 4, 4 * std::sqrt(3.0), 0, 0, 0, 8}};
  m = inCell({3, 3, 3}, r, hex, MolSurface::ACCESSIBLE);
  check("hexagonal cell 8 A, accessible: area", m.area, 4 * M_PI * R * R, 0.7);
  check("hexagonal cell 8 A, accessible: volume", m.volume, 4 * M_PI * R * R * R / 3, 1.0);
  // Spheres that overlap their six neighbours: each loses six caps.
  MolSurface::Cell tight{{-1, -1, -1}, {5, 0, 0, 0, 5, 0, 0, 0, 5}};
  cap = R - 2.5;
  m = inCell({0.3, 0.2, 0.1}, r, tight, MolSurface::ACCESSIBLE);
  check("cubic cell 5 A, accessible: area", m.area, 4 * M_PI * R * R - 6 * 2 * M_PI * R * cap, 0.7);
  check("cubic cell 5 A, accessible: volume", m.volume,
        4 * M_PI * R * R * R / 3 - 6 * M_PI * cap * cap * (3 * R - cap) / 3, 1.0);
  // Simple cubic polonium: the probe cannot enter, so no surface and a full
  // cell, where the atom alone gives a sphere of 4 pi (r + p)^2.
  const double po_a = 3.359;
  MolSurface::Cell po{{0, 0, 0}, {po_a, 0, 0, 0, po_a, 0, 0, 0, po_a}};
  for (MolSurface::Kind kind : {MolSurface::ACCESSIBLE, MolSurface::EXCLUDED}) {
    const char *k = kind == MolSurface::ACCESSIBLE ? "accessible" : "excluded";
    m = inCell({0, 0, 0}, 2.0, po, kind);
    isZero((std::string("simple cubic Po, ") + k + ": area").c_str(), m.area, 0.5);
    check((std::string("simple cubic Po, ") + k + ": volume").c_str(), m.volume, po_a * po_a * po_a, 1.5);
  }
  return failures ? 1 : 0;
}
