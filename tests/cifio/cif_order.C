// Ordered cells for partly occupied sites (#595): the Ewald potential and the
// ranking.  Needs no ECCE library.  Build: g++ -std=c++17 -Iinclude cif_order.C src/tdat/chemistry/CifOrder.C
#include <cmath>
#include <iostream>
#include <string>

#include "tdat/CifOrder.H"

using namespace std;
using namespace CifOrder;

static int failures = 0;
static void check(bool ok, const string& what)
{
  cout << (ok ? "ok   " : "FAIL ") << what << endl;
  if (!ok) failures++;
}

static Problem cubic(double a)
{
  Problem p;
  for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) p.cell[i][k] = i == k ? a : 0;
  return p;
}

static Mixed site(double x, double y, double z, int orbit, const string& n1, double o1,
                  double q1, const string& n2 = "", double o2 = 0, double q2 = 0)
{
  Mixed m;
  m.f[0] = x; m.f[1] = y; m.f[2] = z;
  m.orbit = orbit;
  Species s1; s1.name = n1; s1.occ = o1; s1.charge = q1;
  m.sp.push_back(s1);
  if (o2 > 0) { Species s2; s2.name = n2; s2.occ = o2; s2.charge = q2; m.sp.push_back(s2); }
  return m;
}

// Madelung constant: the potential at a +1 ion of unit charges, times r0.
static double madelung(double a, double r0, const double (*pos)[4], int n)
{
  double cell[3][3] = {{a, 0, 0}, {0, a, 0}, {0, 0, a}};
  double v = 0;
  for (int j = 0; j < n; j++) {
    double r[3] = {(pos[j][0] - pos[0][0]) * a, (pos[j][1] - pos[0][1]) * a,
                   (pos[j][2] - pos[0][2]) * a};
    v += pos[j][3] * potential(cell, r);
  }
  return -v * r0;
}

int main()
{
  const double nacl[8][4] = {{0,0,0,1},{.5,.5,0,1},{.5,0,.5,1},{0,.5,.5,1},
                             {.5,0,0,-1},{0,.5,0,-1},{0,0,.5,-1},{.5,.5,.5,-1}};
  const double cscl[2][4] = {{0,0,0,1},{.5,.5,.5,-1}};
  double m1 = madelung(5.0, 2.5, nacl, 8), m2 = madelung(4.0, 4.0 * sqrt(3.0) / 2, cscl, 2);
  cout << "NaCl " << m1 << "  CsCl " << m2 << endl;
  check(fabs(m1 - 1.747565) < 2e-5, "Madelung constant of NaCl");
  check(fabs(m2 - 1.762675) < 2e-5, "Madelung constant of CsCl");

  {   // one site at 50 %: a cell of two
    Problem p = cubic(4);
    p.mixed.push_back(site(0, 0, 0, 0, "A", .5, 1, "B", .5, -1));
    Result r;
    check(run(p, r) && r.n[0] * r.n[1] * r.n[2] == 2 && r.best.size() == 1 && r.best[0].count == 2,
          "one site 50/50: 2 cells, one energy");
  }
  {   // four equivalent sites at 50 %: the cell itself, six arrangements of one energy
    Problem p = cubic(4);
    p.coulomb = false;
    double s[4][3] = {{0,0,0},{0,.5,.5},{.5,0,.5},{.5,.5,0}};
    for (auto& x : s) p.mixed.push_back(site(x[0], x[1], x[2], 0, "A", .5, 0, "B", .5, 0));
    Result r;
    check(run(p, r) && r.n[0] * r.n[1] * r.n[2] == 1 && r.best.size() == 1 && r.best[0].count == 6,
          "fcc sites at 50 %: 1 cell, 6 arrangements of equal energy");
  }
  {   // 25 % vacancies
    Problem p = cubic(4);
    p.mixed.push_back(site(0, 0, 0, 0, "A", .75, 0));
    Result r;
    check(run(p, r) && r.n[0] * r.n[1] * r.n[2] == 4 && r.pos.size() == 4, "25 % vacancies: 4 cells");
    p.mixed[0].sp[0].occ = 0.97;
    check(!run(p, r) && !r.message.empty(), "97 %: refused with a message");
    cout << "     " << r.message << endl;
  }
  {   // eight sites at +-1: the best is the rock-salt checkerboard, found two ways
    Problem p = cubic(4);
    p.coulomb = true;
    for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) for (int k = 0; k < 2; k++)
      p.mixed.push_back(site(i * .5, j * .5, k * .5, 0, "A", .5, 1, "B", .5, -1));
    Result r;
    bool ok = run(p, r);
    check(ok && r.exact && r.best.size() >= 2 && r.best[0].count == 2, "checkerboard: 2 lowest, exact");
    // Cell of 8 ions, rock salt, a = 4: E = -4 M e^2 / r0 ; the self-image part is left out of the energy
    double zero[3] = {0, 0, 0};
    double cell[3][3] = {{4,0,0},{0,4,0},{0,0,4}};
    double e = ok ? r.best[0].energy : 0;
    double expect = (-4 * 1.747565 / 2 - 4 * potential(cell, zero)) * 14.39964;
    check(ok && fabs(e - expect) < 1e-3, "energy of the checkerboard equals the Madelung energy");
    if (ok && r.best.size() > 1) check(r.best[1].energy > r.best[0].energy + 0.1, "the next is higher");
    // Random starts reach the same minimum.
    p.maxExact = 10;
    Result q;
    check(run(p, q) && !q.exact && fabs(q.best[0].energy - e) < 1e-6, "random starts find it too");
  }
  cout << (failures ? "FAILED" : "all ok") << endl;
  return failures != 0;
}
