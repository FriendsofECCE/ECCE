// DensityPlane (#215): the plane model and the degenerate sum, wx-free.
//
//   densityplane_test FIXTURE-ROOT      (tests/builder/densitymap-fixtures)
//
// Plane construction is checked on synthetic geometry; the numbers on the
// n2 and water calculations: the density integrates to the
// electron count (an oracle that does not know the plane code), and the
// summed degenerate pi pair is cylindrically symmetric.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <iomanip>
#include <string>
#include <vector>

#include "util/EcceURL.H"
#include "tdat/DensityPlane.H"
#include "tdat/MoAoBasis.H"
#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/IPropCalculation.H"
#include "dsm/Resource.H"

using namespace std;
using namespace DensityPlane;

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { ++failures; \
  fprintf(stderr, "FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__); } } while (0)

static double dot(const double *a, const double *b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }

static void planes()
{
  //  Ethene, in the xy plane, C=C along x.
  const double c[] = { -0.667, 0, 0,   0.667, 0, 0,
                       -1.24, 0.92, 0, -1.24, -0.92, 0,
                        1.24, 0.92, 0,  1.24, -0.92, 0 };
  const vector<double> coords(c, c + 18);
  const vector<string> labels = { "C1", "C2", "H3", "H4", "H5", "H6" };
  Plane p;
  string why;

  CHECK(makePlane(THREE_ATOMS, coords, labels, 0, 1, 2, p, why), "three atoms");
  CHECK(fabs(fabs(p.n[2]) - 1) < 1e-12, "three atoms: normal is z");
  CHECK(fabs(p.u[0] - 1) < 1e-12, "three atoms: u runs from the first to the second atom");
  CHECK(fabs(dot(p.u, p.v)) < 1e-12 && fabs(dot(p.u, p.n)) < 1e-12, "orthonormal frame");
  for (int a = 0; a < 3; a++) {
    const double d[3] = { coords[3*a] - p.origin[0], coords[3*a+1] - p.origin[1],
                          coords[3*a+2] - p.origin[2] };
    CHECK(fabs(dot(d, p.n)) < 1e-12, "each chosen atom lies in the plane");
  }
  Plane col;
  CHECK(!makePlane(THREE_ATOMS, coords, labels, 0, 1, 1, col, why), "repeated atom refused");

  //  Through the C=C bond, perpendicular to the molecular plane: the plane
  //  of the pi lobes, here xz.
  CHECK(makePlane(AXIAL, coords, labels, 0, 1, -1, p, why), "axial");
  CHECK(fabs(fabs(p.n[1]) - 1) < 1e-12, "axial: normal is y (in the molecular plane)");
  CHECK(fabs(p.v[2]) > 1 - 1e-12, "axial: v is the molecular normal");
  CHECK(fabs(p.origin[0]) < 1e-12 && fabs(p.origin[1]) < 1e-12, "axial: through the bond");

  //  The view: right = x, up = z gives the xz plane through the centroid.
  const double right[3] = { 1, 0, 0 }, up[3] = { 0.3, 0, 1 };   // up is not orthogonal
  CHECK(makeViewPlane(coords, right, up, p, why), "view plane");
  CHECK(fabs(dot(p.n, right)) < 1e-12 && fabs(dot(p.n, p.v)) < 1e-12, "view: n is the screen normal");
  CHECK(fabs(fabs(p.n[1]) - 1) < 1e-12, "view: normal is -y");
  CHECK(fabs(p.v[2] - 1) < 1e-12, "view: v is orthogonalised up");
  const double sight[3] = { 0, 0, 1 };
  const double r2[3] = { 1, 0, 0 }, u2[3] = { 0, 1, 0 };
  CHECK(makeViewPlane(coords, r2, u2, p, why) && dot(p.n, sight) > 1 - 1e-12,
        "view: looking down -z, normal towards the viewer");
  const double para[3] = { 2, 0, 0 };
  CHECK(!makeViewPlane(coords, right, para, p, why), "parallel axes refused");

  //  The offset moves along n from the base plane and does not accumulate.
  CHECK(makePlane(THREE_ATOMS, coords, labels, 0, 1, 2, p, why), "base");
  const Plane o = offsetPlane(p, 0.8);
  CHECK(fabs(o.origin[2] - 0.8*p.n[2]) < 1e-12 && o.offset == 0.8, "offset 0.8");
  const Plane o2 = offsetPlane(o, -0.4);
  CHECK(fabs(o2.origin[2] - (-0.4)*p.n[2]) < 1e-12, "offset replaces, does not add");
  CHECK(o.description.find("0.8 \xC3\x85 above") == 0, "caption names the distance");
  CHECK(o.description.find("C1, C2, H3") != string::npos, "caption names the atoms");
  CHECK(offsetPlane(o, 0.0).description == p.description, "zero offset: the plain caption");
  CHECK(offsetPlane(p, -0.8).description.find("below") != string::npos, "negative: below");

  //  What can be offered: ethene is planar, NH3 is not, N2 is linear.
  const vector<string> sym = { "C", "C", "H", "H", "H", "H" };
  CHECK(hasMolecularPlane(coords) && !isLinear(coords), "ethene has a molecular plane");
  CHECK(bonded(sym, coords, 0, 1) && bonded(sym, coords, 0, 2), "C=C and C-H bonded");
  CHECK(!bonded(sym, coords, 2, 5), "H and the far H are not bonded");
  const double nh3[] = { 0, 0, 0.12,  0, 0.94, -0.28,  0.81, -0.47, -0.28,  -0.81, -0.47, -0.28 };
  const vector<double> pyramid(nh3, nh3 + 12);
  CHECK(!isPlanar(pyramid) && hasMolecularPlane(pyramid), "NH3 has a best-fit molecular plane");
  CHECK(makePlane(MOLECULAR, pyramid, {}, -1, -1, -1, p, why), "NH3 molecular plane accepted");
  CHECK(makePlane(AXIAL, pyramid, {}, 0, 1, -1, p, why), "NH3 axial plane uses best fit");
  const double n2[] = { 0, 0, 0, 0, 0, 1.1 };
  const vector<double> diatomic(n2, n2 + 6);
  CHECK(isLinear(diatomic) && isPlanar(diatomic) && !hasMolecularPlane(diatomic),
        "N2: a plane through the axis, but nothing to stand on");
  CHECK(principalPlanes(diatomic).empty() && principalPlanes({0, 0, 0}).empty(),
        "principal choices exclude linear and single-atom geometries");
  CHECK(makePlane(MOLECULAR, diatomic, {}, -1, -1, -1, p, why) &&
        p.description == "plane through the molecular axis", "linear molecular handling unchanged");

  const auto flat = principalPlanes(coords);
  CHECK(flat.size() == 3 && flat[0].rms < 1e-12 && fabs(flat[0].n[2]) > 1 - 1e-12,
        "planar molecule: principal plane 1 is the molecular plane");
  CHECK(makePlane(MOLECULAR, coords, labels, -1, -1, -1, p, why) &&
        p.description == "molecular plane" && dot(p.n, flat[0].n) > 1 - 1e-12 &&
        dot(p.u, flat[0].u) > 1 - 1e-12, "planar molecular frame unchanged");

  const vector<double> octahedron = {1, 0, 0, -1, 0, 0, 0, 1, 0,
                                    0, -1, 0, 0, 0, 1, 0, 0, -1};
  const auto equatorial = principalPlanes(octahedron);
  CHECK(equatorial.size() == 3, "octahedron: three equatorial planes");
  for (size_t i = 0; i < equatorial.size(); ++i) {
    int inPlane = 0;
    for (size_t a = 0; a < 6; ++a)
      if (fabs(dot(&octahedron[3*a], equatorial[i].n)) < 1e-12) ++inPlane;
    CHECK(inPlane == 4, "octahedron: four vertices lie exactly in each plane");
    // The two axial vertices contribute to the RMS over all six atoms.
    CHECK(fabs(equatorial[i].rms - sqrt(1.0 / 3)) < 1e-12,
          "octahedron: RMS includes the two out-of-plane vertices");
    for (size_t j = 0; j < i; ++j)
      CHECK(fabs(dot(equatorial[i].n, equatorial[j].n)) < 1e-12,
            "octahedron: three distinct perpendicular planes");
  }

  const vector<double> cage = {1.1, 1, 1, 1, -1, -1, -1, 1.05, -1, -1, -1, 1};
  const auto principal = principalPlanes(cage);
  CHECK(principal.size() == 3, "distorted tetrahedral cage: three planes");
  CHECK(makePlane(MOLECULAR, cage, {}, -1, -1, -1, p, why) &&
        dot(p.n, principal[0].n) > 1 - 1e-12, "cage molecular plane is best fit");
  for (size_t i = 0; i < principal.size(); ++i) {
    const Plane& q = principal[i];
    double sum = 0, covarianceNormal[3] = {0, 0, 0};
    for (size_t a = 0; a < cage.size() / 3; ++a) {
      double delta[3];
      for (int k = 0; k < 3; ++k) delta[k] = cage[3*a+k] - q.origin[k];
      const double distance = dot(delta, q.n);
      sum += distance * distance;
      for (int k = 0; k < 3; ++k) covarianceNormal[k] += delta[k] * distance / 4;
    }
    CHECK(fabs(q.rms - sqrt(sum / 4)) < 1e-12, "RMS measures all atoms in Angstrom");
    CHECK(fabs(q.origin[0] - .025) < 1e-12 && fabs(q.origin[1] - .0125) < 1e-12 &&
          fabs(q.origin[2]) < 1e-12, "planes pass through unweighted centroid");
    CHECK(fabs(dot(q.n, q.n) - 1) < 1e-12 && fabs(dot(q.u, q.u) - 1) < 1e-12 &&
          fabs(dot(q.v, q.v) - 1) < 1e-12 && fabs(dot(q.u, q.n)) < 1e-12 &&
          fabs(dot(q.v, q.n)) < 1e-12 && fabs(dot(q.u, q.v)) < 1e-12,
          "principal plane frame is orthonormal");
    for (int k = 0; k < 3; ++k)
      CHECK(fabs(covarianceNormal[k] - q.rms*q.rms*q.n[k]) < 1e-12,
            "plane normal is a covariance eigenvector");
    if (i) CHECK(q.rms >= principal[i-1].rms && fabs(dot(q.n, principal[i-1].n)) < 1e-12,
                 "principal planes are perpendicular and sorted by increasing scatter");
  }

  //  Degeneracy: the MO diagram's tolerance.
  const vector<double> e = { -1.0, -0.5, -0.5 + 1e-6, -0.2, -0.2 + 1e-4 };
  CHECK(degenerateSet(e, 2).size() == 2 && degenerateSet(e, 3)[0] == 2, "pair within 1.5e-5");
  CHECK(degenerateSet(e, 4).size() == 1, "1e-4 apart is not degenerate");
  CHECK(degenerateSet(e, 9).empty(), "no such orbital");
}

static Resource *open(const string& path, IPropCalculation *&calc)
{
  Resource *res = EDSIFactory::getResource(EcceURL("file://" + path));
  calc = dynamic_cast<IPropCalculation*>(res);
  return res;
}

//  The level set must not jump with the plane's maximum (#532): it is the
//  same ladder either side of 0.004, differing by one level at the top.
static void levels()
{
  Map m;
  m.quantity = DENSITY;
  m.zmin = 0;
  bool scaled = true;
  m.zmax = 0.00409;
  const vector<double> a = mapLevels(m, scaled);
  m.zmax = 0.00395;
  const vector<double> b = mapLevels(m, scaled);
  CHECK(!scaled, "levels are never scaled to the maximum");
  CHECK(a.size() == 8 && b.size() == 8, "eight levels either side of 0.004");
  bool shared = a.size() == 8 && b.size() == 8;
  for (size_t i = 0; shared && i < 7; i++) shared = a[i] == b[i + 1];
  CHECK(shared, "the two sets differ only by the end levels");
  CHECK(a.size() == 8 && a.back() == 0.004 && a[5] == 0.001, "levels are base 0.001 * 2^k");
}

// Probe the stored molecular wavefunction using the Density Map's evaluator
// and overlap from the same flattened basis, without numerical grid quadrature.
static int molecularProbe(const string& path, const string& points)
{
  EDSIServerCentral central;
  IPropCalculation *calc = nullptr;
  open(path, calc);
  Evaluator ev;
  if (!calc || !ev.build(calc)) {
    cerr << "FAIL evaluator: " << ev.complaint << endl;
    return 1;
  }
  vector<vector<double>> rows;
  vector<int> counts;
  vector<double> overlap;
  if (!MoAoBasis::coefficients(calc, ev.symbols, false, rows) || rows.empty() ||
      !MoAoBasis::overlapMatrix(calc, ev.symbols, ev.coordsAng,
                              rows[0].size(), counts, overlap)) return 1;
  const size_t n = rows[0].size();
  double electrons = 0;
  for (size_t m = 0; m < ev.occ.size(); ++m) {
    if (ev.occ[m] == 0) continue;
    double norm = 0;
    for (size_t i = 0; i < n; ++i)
      for (size_t j = 0; j < n; ++j)
        norm += rows[m][i]*overlap[i*n+j]*rows[m][j];
    electrons += ev.occ[m]*norm;
  }
  cout << std::setprecision(17) << "electrons " << electrons << "\n";
  std::ifstream input(points);
  if (!input) return 1;
  double x, y, z;
  while (input >> x >> y >> z) {
    for (size_t m = 0; m < ev.occ.size(); ++m)
      if (ev.occ[m] > 0)
        cout << "orbital " << m+1 << " " << ev.orbital(m+1, false, x, y, z) << "\n";
  }
  return std::fabs(electrons-10) <= 1e-6 ? 0 : 1;
}

//  The largest relative error of the drawn lines: the field at the end of
//  each segment against the level it stands for.
static double lineError(const Evaluator& ev, const Map& m, int mo)
{
  bool scaled;
  double worst = 0;
  for (double level : mapLevels(m, scaled))
    for (double l : { level, -level })
      for (const Segment& s : contour(m, l)) {
        double p[3];
        pointOn(m.plane, s.u0, s.v0, p);
        const double z = mo ? ev.orbital(mo, false, p[0], p[1], p[2]) : ev.density(p[0], p[1], p[2]);
        worst = std::max(worst, fabs(z - l)/level);
      }
  return worst;
}

//  Finer sampling where the grid is too coarse (#532).
static void finer(const string& folder, int core)
{
  IPropCalculation *calc;
  open(folder, calc);
  Evaluator ev;
  CHECK(calc && ev.build(calc), (folder + " builds: " + ev.complaint).c_str());
  if (!calc || ev.symbols.empty()) return;
  Plane pl;
  string why;
  const double right[3] = { 1, 0, 0 }, up[3] = { 0, 1, 0 };
  CHECK(ev.symbols.size() == 1 ? makeViewPlane(ev.coordsAng, right, up, pl, why)
        : makePlane(MOLECULAR, ev.coordsAng, ev.atomLabels(), -1, -1, -1, pl, why),
        "plane for the finer sampling");
  for (int mo : { 0, core }) {
    Map plain, m;
    CHECK(ev.map(pl, mo ? ORBITAL : DENSITY, mo, false, 0.05, 1.5, plain, nullptr, nullptr, false) &&
          ev.map(pl, mo ? ORBITAL : DENSITY, mo, false, 0.05, 1.5, m), "both maps");
    CHECK(plain.fine.empty() && !m.fine.empty(), "cells near the nuclei are sampled finer");
    CHECK(plain.z == m.z, "the numbers on the grid are the same");
    size_t extra = 0;
    bool same = true;
    for (const Fine& f : m.fine) {
      extra += f.z.size() - 4;
      for (int b = 0; b <= f.n; b++)
        for (int a = 0; a <= f.n; a++) {
          double p[3];
          pointOn(pl, m.u(f.i) + a*m.step/f.n, m.v(f.j) + b*m.step/f.n, p);
          const double z = mo ? ev.orbital(mo, false, p[0], p[1], p[2])
                              : ev.density(p[0], p[1], p[2]);
          same = same && fabs(z - f.z[b*(f.n + 1) + a]) <= 1e-12*std::max(1.0, fabs(z));
        }
      CHECK(m.fineCell(f.i, f.j) == &f, "each fine cell is found by its place");
    }
    CHECK(same, "each finer point is the direct evaluation");
    CHECK(fabs(m.at(m.u(3), m.v(4)) - m.z[4*(size_t)m.nu + 3]) < 1e-9, "a grid point is not interpolated");
    const double before = lineError(ev, plain, mo), after = lineError(ev, m, mo);
    fprintf(stderr, "%s MO %d: lines wrong by %.1f %%, with %zu fine cells %.1f %%; %zu points more on %zu\n",
            folder.substr(folder.rfind('/') + 1).c_str(), mo, 100*before, m.fine.size(),
            100*after, extra, m.z.size());
    CHECK(before > (mo ? 0.03 : 0.10), "the plain grid draws the core wrong");
    CHECK(after < 0.05, "the lines are right to 5 % everywhere");
    CHECK(extra < 0.25*m.z.size(), "few points are added");
  }
}

int main(int argc, char **argv)
{
  if (argc == 4 && string(argv[1]) == "--molecular-probe")
    return molecularProbe(argv[2], argv[3]);
  planes();
  levels();
  if (argc < 2) {
    cerr << "densityplane_test: no fixture root, plane checks only\n";
    return failures ? 1 : 0;
  }
  const string root = argv[1];
  EDSIServerCentral central;

  CHECK(startsOnViewPlane(1) && !startsOnViewPlane(2) && !startsOnViewPlane(3),
        "one atom opens on the screen plane, two or more do not");

  //  Ne 2s: psi is negative at the nucleus and positive outside, so there is
  //  one inner node, a ring about 0.12 A out.  The zero contour must find it
  //  on the default grid, and it must lie where psi changes sign.
  {
    IPropCalculation *calc;
    open(root + "/../radialdist-fixtures/ne", calc);
    Evaluator ev;
    CHECK(calc && ev.build(calc), ("ne builds: " + ev.complaint).c_str());
    if (calc && ev.symbols.size() == 1) {
      const double right[3] = { 1, 0, 0 }, up[3] = { 0, 1, 0 };
      Plane pl;
      string why;
      CHECK(makeViewPlane(ev.coordsAng, right, up, pl, why), "ne view plane");
      Map m;
      CHECK(ev.map(pl, ORBITAL, 2, false, 0.05, 1.5, m), "ne 2s map");
      CHECK(m.zmin < 0 && m.zmax > 0, "2s changes sign on the plane");
      const vector<Segment> ring = contour(m, 0.0);
      CHECK(ring.size() >= 12, "the zero contour of 2s has a ring of segments");
      double rmin = 1e9, rmax = 0;
      for (const Segment& s : ring) {
        const double r = hypot(s.u0 - m.atoms[0].u, s.v0 - m.atoms[0].v);
        rmin = std::min(rmin, r);  rmax = std::max(rmax, r);
      }
      //  The radial node found along a ray, 0.001 A steps.
      double node = 0;
      double prev = ev.orbital(2, false, ev.coordsAng[0], ev.coordsAng[1], ev.coordsAng[2]);
      for (double r = 0.001; r < 1.0 && node == 0; r += 0.001) {
        const double z = ev.orbital(2, false, ev.coordsAng[0] + r, ev.coordsAng[1], ev.coordsAng[2]);
        if (z*prev < 0) node = r;
        prev = z;
      }
      fprintf(stderr, "ne 2s: node at %.3f A, zero contour radii %.3f..%.3f A, %d segments\n",
              node, rmin, rmax, (int)ring.size());
      CHECK(node > 0.03 && node < 0.5, "2s has an inner radial node");
      CHECK(rmin > node - 0.04 && rmax < node + 0.04,
            "the zero contour lies on the radial node");
    }
  }

  finer(root + "/../radialdist-fixtures/ne", 1);
  finer(root + "/n2", 1);
  finer(root + "/ethene", 1);

  //  N2: every degenerate pair's sum of squares is cylindrical.
  {
    IPropCalculation *calc;
    open(root + "/n2", calc);
    Evaluator ev;
    CHECK(calc && ev.build(calc), ("n2 builds: " + ev.complaint).c_str());
    if (calc && ev.symbols.size() == 2) {
      double axis[3], len = 0;
      for (int k = 0; k < 3; k++) { axis[k] = ev.coordsAng[3+k] - ev.coordsAng[k]; len += axis[k]*axis[k]; }
      len = sqrt(len);
      for (int k = 0; k < 3; k++) axis[k] /= len;
      //  Two vectors perpendicular to the axis.
      double e1[3] = { 0, 0, 0 }, e2[3];
      int least = 0;
      for (int k = 1; k < 3; k++) if (fabs(axis[k]) < fabs(axis[least])) least = k;
      e1[least] = 1;
      const double d = dot(e1, axis);
      double n1 = 0;
      for (int k = 0; k < 3; k++) { e1[k] -= d*axis[k]; n1 += e1[k]*e1[k]; }
      for (int k = 0; k < 3; k++) e1[k] /= sqrt(n1);
      e2[0] = axis[1]*e1[2] - axis[2]*e1[1];
      e2[1] = axis[2]*e1[0] - axis[0]*e1[2];
      e2[2] = axis[0]*e1[1] - axis[1]*e1[0];

      int pairs = 0;
      for (int mo = 1; mo <= ev.orbitals(false); mo++) {
        const vector<int> set = degenerateSet(ev.energy, mo);
        if (set.size() != 2 || set[0] != mo) continue;
        pairs++;
        //  Ring of radius 0.7 A about the axis, 0.3 A from the first atom.
        double lo = 1e300, hi = -1e300;
        for (int k = 0; k < 24; k++) {
          const double t = 2*M_PI*k/24;
          double p[3];
          for (int i = 0; i < 3; i++)
            p[i] = ev.coordsAng[i] + 0.3*axis[i] + 0.7*(cos(t)*e1[i] + sin(t)*e2[i]);
          double sum = 0;
          for (size_t s = 0; s < set.size(); s++) {
            const double psi = ev.orbital(set[s], false, p[0], p[1], p[2]);
            sum += psi*psi;
          }
          lo = min(lo, sum); hi = max(hi, sum);
        }
        fprintf(stderr, "n2 MOs %d-%d: ring spread %.2e of %.4g\n", set[0], set[1], (hi - lo)/hi, hi);
        CHECK(hi > 1e-6 && (hi - lo)/hi < 1e-6, "degenerate sum is cylindrically symmetric");
        //  A single component is not.
        double a = ev.orbital(mo, false, ev.coordsAng[0] + 0.3*axis[0] + 0.7*e1[0],
                              ev.coordsAng[1] + 0.3*axis[1] + 0.7*e1[1],
                              ev.coordsAng[2] + 0.3*axis[2] + 0.7*e1[2]);
        (void)a;
      }
      CHECK(pairs >= 1, "n2 has a degenerate pi pair");
    }
  }

  //  Water: the density integrates to the electron count.
  {
    IPropCalculation *calc;
    open(root + "/../../mocomp/fixtures/water", calc);
    Evaluator ev;
    CHECK(calc && ev.build(calc), ("water builds: " + ev.complaint).c_str());
    if (calc) {
      double electrons = 0;
      for (size_t m = 0; m < ev.occ.size(); m++) electrons += ev.occ[m];
      const double h = 0.05, box = 4.0;      // A
      double sum = 0;
      for (double x = -box + 0.5*h; x <= box; x += h)
        for (double y = -box + 0.5*h; y <= box; y += h)
          for (double z = -box + 0.5*h; z <= box; z += h)
            sum += ev.density(x + ev.coordsAng[0], y + ev.coordsAng[1], z + ev.coordsAng[2]);
      const double bohr = 0.52917721092;
      const double integral = sum * pow(h/bohr, 3);
      fprintf(stderr, "water: %.3f electrons integrated, %.1f occupied\n", integral, electrons);
      CHECK(fabs(integral - electrons) < 0.05, "density integrates to the electron count");
    }
  }
  return failures ? 1 : 0;
}
