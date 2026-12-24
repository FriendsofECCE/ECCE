// Fractional coordinates and formula units per cell (#992); needs no ECCE
// library.  Build: g++ -std=c++17 -Iinclude cell_sites.C src/tdat/chemistry/CellSites.C
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "tdat/CellSites.H"

using namespace std;
typedef vector<pair<string, double> > Atoms;

static int failures = 0;
static void check(bool ok, const string& what)
{
  cout << (ok ? "ok   " : "FAIL ") << what << endl;
  if (!ok) failures++;
}

static void add(Atoms& a, const string& s, double occ, int n) { for (int i = 0; i < n; i++) a.push_back(make_pair(s, occ)); }

int main()
{
  // Triclinic-ish cell: the round trip must give the point back.
  const double b[3][3] = {{5, 0, 0}, {1, 4, 0}, {0.5, 0.3, 6}};
  const double r[3] = {2.1, -1.3, 4.4};
  double f[3], r2[3];
  check(CellSites::toFractional(b, r, f), "fractional of a point in a skew cell");
  CellSites::toCartesian(b, f, r2);
  check(fabs(r2[0] - r[0]) + fabs(r2[1] - r[1]) + fabs(r2[2] - r[2]) < 1e-12, "round trip");
  const double cube[3][3] = {{5.6402, 0, 0}, {0, 5.6402, 0}, {0, 0, 5.6402}};
  const double h[3] = {2.8201, 0, 5.6402};
  CellSites::toFractional(cube, h, f);
  check(fabs(f[0] - 0.5) < 1e-12 && f[1] == 0 && fabs(f[2] - 1) < 1e-12, "x/a = 0.5, z/c = 1 in a cube");
  const double flat[3][3] = {{1, 0, 0}, {2, 0, 0}, {0, 0, 1}};
  check(!CellSites::toFractional(flat, r, f), "a cell without volume is refused");

  // NaCl conventional cell, atoms listed once: Na 4, Cl 4.
  Atoms a;
  add(a, "Na", 1, 4); add(a, "Cl", 1, 4);
  CellSites::Units u = CellSites::formulaUnits(a);
  check(u.whole && u.z == 4 && u.reduced == "NaCl" && u.text == "NaCl, Z = 4", "NaCl: " + u.text);

  // The same cell with every atom of the faces, edges and corners drawn:
  // Na on 8 corners (1/8) and 6 faces (1/2), Cl on 12 edges (1/4) and the centre.
  Atoms d;
  add(d, "Na", 0.125, 8); add(d, "Na", 0.5, 6); add(d, "Cl", 0.25, 12); add(d, "Cl", 1.0, 1);
  u = CellSites::formulaUnits(d);
  check(u.whole && u.z == 4 && u.reduced == "NaCl", "faces/edges/corners by occupancy: " + u.text);

  // An atom with occupancy 0 (none in the file) counts as 1.
  Atoms z; add(z, "Mg", 0, 4); add(z, "O", 0, 4);
  u = CellSites::formulaUnits(z);
  check(u.z == 4 && u.reduced == "MgO", "occupancy 0 counts as 1: " + u.text);

  // Corundum, Z = 6 for Al2O3 in the hexagonal cell: Al 12, O 18.
  Atoms c; add(c, "Al", 1, 12); add(c, "O", 1, 18);
  u = CellSites::formulaUnits(c);
  check(u.z == 6 && u.reduced == "Al2O3", "Al2O3: " + u.text);

  // A 2 x 2 x 2 supercell of NaCl is Z = 32.
  Atoms s; add(s, "Na", 1, 32); add(s, "Cl", 1, 32);
  u = CellSites::formulaUnits(s);
  check(u.z == 32 && u.reduced == "NaCl", "supercell: " + u.text);

  {
    // Two decimals of a PDB file: 8 x 0.12 is one atom, one site at 0.96 is not.
    Atoms a, b;
    add(a, "Na", 0.12, 8); add(a, "Na", 0.5, 6); add(a, "Cl", 1.0, 4);
    add(b, "Na", 0.96, 1); add(b, "Na", 1.0, 3); add(b, "Cl", 1.0, 4);
    check(CellSites::formulaUnits(a).z == 4, "eighths written as 0.12: " + CellSites::formulaUnits(a).text);
    check(!CellSites::formulaUnits(b).whole, "one site at 0.96 is a vacancy: " + CellSites::formulaUnits(b).text);
  }
  // Half occupied sites that do not add up are said so, not rounded.
  Atoms p; add(p, "Na", 0.5, 7); add(p, "Cl", 1, 4);
  u = CellSites::formulaUnits(p);
  check(!u.whole && u.z == 0 && u.text.find("not a whole number") != string::npos, "3.5 Na: " + u.text);

  check(CellSites::formulaUnits(Atoms()).text.empty(), "no atoms, no text");
  cout << (failures ? "FAILED" : "all passed") << endl;
  return failures != 0;
}
