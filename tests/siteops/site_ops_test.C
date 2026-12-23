// Site operations (#699) against geometry known in closed form.
#include "tdat/SiteOps.H"

#include <cmath>
#include <cstdio>
#include <ctime>

using namespace siteops;
using std::string;
using std::vector;

static int bad = 0;
static void check(bool ok, const char* what)
{
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) bad++;
}
static bool near(double a, double b, double t = 1e-4) { return fabs(a - b) < t; }

static Atom at(const char* sym, const char* label, const double c[3][3],
               double x, double y, double z, double radius = 0)
{
  Atom a;
  a.symbol = sym;
  a.label = label;
  a.radius = radius;
  for (int k = 0; k < 3; k++) a.xyz[k] = x*c[0][k] + y*c[1][k] + z*c[2][k];
  return a;
}

int main()
{
  string err;

  // Rock salt, 2 x 2 x 2 of the cubic cell: 32 Na.
  const double a0 = 5.64, A = 2 * a0;
  const double cube[3][3] = {{A, 0, 0}, {0, A, 0}, {0, 0, A}};
  vector<Atom> salt;
  for (int i = 0; i < 4; i++)
    for (int j = 0; j < 4; j++)
      for (int k = 0; k < 4; k++)
        salt.push_back((i+j+k) % 2 ? at("Cl", "Cl1 ", cube, i/4., j/4., k/4.)
                                   : at("Na", "Na1 ", cube, i/4., j/4., k/4.));
  Rule r;
  r.what = "Na1";
  vector<int> na;
  check(select(salt, cube, r, na, &err) && na.size() == 32, "32 sites Na1");
  int n = 0;
  check(countOf("25%", 32, n, &err) && n == 8, "25% of 32 is 8");
  check(countOf("all", 32, n, &err) && n == 32, "all");
  check(!countOf("33", 32, n, &err) && !countOf("1.5", 32, n, &err) &&
        !countOf("x", 32, n, &err) && !countOf("1%", 32, n, &err), "bad counts refused");
  // One in four of the face-centred sites: no choice has its nearest pair
  // farther apart than the cube edge.
  double d = 0;
  for (unsigned seed : {1u, 2u, 7u}) {
    vector<int> p = pick(salt, cube, na, 8, true, seed, &d);
    check(p.size() == 8 && near(d, a0), "1 in 4 Na: a apart, whatever the seed");
  }
  pick(salt, cube, na, 2, true, 1, &d);
  check(near(d, A * sqrt(3.) / 2) || near(d, a0 * sqrt(3.)), "2 of 32: half the body diagonal");
  check(pick(salt, cube, na, 5, false, 3) == pick(salt, cube, na, 5, false, 3),
        "at random: same seed, same choice");
  // Distance rules: the 12 Na neighbours of a Ti, through the cell faces.
  salt[0].symbol = "Ti";
  r.what = "Na";
  r.near = "Ti";
  r.dmax = 4.0;
  vector<int> s;
  check(select(salt, cube, r, s, &err) && s.size() == 12, "12 Na within 4 A of the Ti");
  r.dmin = 4.0;
  r.dmax = 0;
  check(select(salt, cube, r, s, &err) && s.size() == 19, "19 Na beyond 4 A of it");
  r.dmin = 50;
  check(!select(salt, cube, r, s, &err), "a rule nothing fits says so");
  r.near = "Xx";
  check(!select(salt, cube, r, s, &err), "an absent reference says so");

  // SrTiO3 without its Sr: the largest void is the A site at the centre.
  const double p = 3.905;
  const double pc[3][3] = {{p, 0, 0}, {0, p, 0}, {0, 0, p}};
  vector<Atom> per = {at("Ti", "Ti1", pc, 0, 0, 0, 0.6), at("O", "O1", pc, .5, 0, 0, 1.4),
                      at("O", "O1", pc, 0, .5, 0, 1.4), at("O", "O1", pc, 0, 0, .5, 1.4)};
  vector<Void> v;
  check(findVoids(per, pc, 0.5, v, &err) && near(v[0].frac[0], .5) &&
        near(v[0].frac[1], .5) && near(v[0].frac[2], .5), "perovskite: A site");
  check(!v.empty() && near(v[0].radius, p / sqrt(2.) - 1.4) &&
        near(v[0].nearest, p / sqrt(2.)) && v[0].touching.size() == 3,
        "its radius is a/sqrt(2) - r(O)");

  // One atom in a triclinic cell: the largest void is the largest
  // circumsphere of the lattice; checked against a brute-force metric.
  const double tri[3][3] = {{5, 0, 0}, {-2.1, 6.2, 0}, {8.3, 3.9, 7.1}};
  const Metric m(tri);
  bool same = true;
  for (int t = 0; t < 400; t++) {
    double f[3] = {fmod(t * .618034, 1), fmod(t * .414214, 1), fmod(t * .732051, 1)};
    double x[3], o[3] = {0, 0, 0}, least = 1e9;
    for (int k = 0; k < 3; k++) x[k] = f[0]*tri[0][k] + f[1]*tri[1][k] + f[2]*tri[2][k];
    for (int i = -5; i <= 5; i++) for (int j = -5; j <= 5; j++) for (int k = -5; k <= 5; k++) {
      double e = 0;
      for (int q = 0; q < 3; q++) {
        const double c = x[q] + i*tri[0][q] + j*tri[1][q] + k*tri[2][q];
        e += c * c;
      }
      least = std::min(least, sqrt(e));
    }
    if (!near(least, m.distance(o, x), 1e-9)) same = false;
  }
  check(same, "triclinic: distances equal a search over 11 x 11 x 11 images");
  vector<Atom> one = {at("Ar", "Ar1", tri, 0, 0, 0)};
  check(findVoids(one, tri, 0.5, v, &err), "triclinic: a void");
  if (!v.empty()) {
    // Fine scan of the same function: nothing larger, and four or more
    // images at one distance.
    double top = 0;
    const int G = 90;
    for (int i = 0; i < G; i++) for (int j = 0; j < G; j++) for (int k = 0; k < G; k++) {
      double x[3];
      for (int q = 0; q < 3; q++)
        x[q] = (i*tri[0][q] + j*tri[1][q] + k*tri[2][q]) / G;
      top = std::max(top, m.distance(one[0].xyz, x));
    }
    check(v[0].radius >= top - 1e-9 && v[0].radius < top + 0.1, "it is the largest one");
    int eq = 0;
    for (int i = -4; i <= 4; i++) for (int j = -4; j <= 4; j++) for (int k = -4; k <= 4; k++) {
      double e = 0;
      for (int q = 0; q < 3; q++) {
        const double c = v[0].xyz[q] + i*tri[0][q] + j*tri[1][q] + k*tri[2][q];
        e += c * c;
      }
      if (near(sqrt(e), v[0].radius, 1e-6)) eq++;
    }
    check(eq >= 4, "it touches four images");
  }

  // H on a bridging O points away from both neighbours, in their plane.
  const double big[3][3] = {{12, 0, 0}, {0, 12, 0}, {0, 0, 12}};
  vector<Atom> br = {at("O", "O1", big, .5, .5, .5)};
  for (int q = -1; q <= 1; q += 2) {
    Atom si = br[0];
    si.symbol = "Si";
    si.xyz[0] += q * 1.61 * sin(72 * M_PI / 180);
    si.xyz[1] -= 1.61 * cos(72 * M_PI / 180);
    br.push_back(si);
  }
  vector<Atom> add;
  check(attach(br, big, 0, "H", 0.96, add, &err) && add.size() == 1 &&
        fabs(add[0].xyz[1] - 6.96) < 0.01, "H on a bridging O");
  check(attach(br, big, 1, "NH3", 1.8, add, &err) && add.size() == 4 &&
        near(m.volume(), 5*6.2*7.1, 1e-6), "NH3 on Si: four atoms");
  const Metric mb(big);
  check(add.size() == 4 && near(mb.distance(add[0].xyz, add[1].xyz), 1.01) &&
        near(mb.distance(add[1].xyz, add[2].xyz), 1.01 * sqrt(8. / 3)), "tetrahedral NH3");
  check(!attach(br, big, 0, "C6H5", 1.5, add, &err), "an unknown group says so");

  // A cell of the size of a real zeolite supercell answers at once.
  vector<Atom> many;
  const double L = 25, bc[3][3] = {{L, 0, 0}, {0, L, 0}, {0, 0, L}};
  for (int i = 0; i < 1000; i++)
    many.push_back(at("O", "O1", bc, fmod(i*.7548777, 1), fmod(i*.5698403, 1), fmod(i*.3247180, 1), 1.4));
  const clock_t t0 = clock();
  findVoids(many, bc, 0.3, v, &err);
  const double sec = double(clock() - t0) / CLOCKS_PER_SEC;
  printf("      1000 atoms: %zu voids in %.1f s\n", v.size(), sec);
  check(sec < 60, "1000 atoms in under a minute");
  return bad ? 1 : 0;
}
