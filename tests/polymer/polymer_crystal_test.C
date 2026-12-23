// Polymer crystals from a repeat unit (#694), without a window.
// Usage: polymer_crystal_test data/client/polymers
//
// Polyethylene: cell and carbon position from C. W. Bunn, Trans. Faraday
// Soc. 35, 482 (1939); the hydrogens are placed at C-H 1.09 A, H-C-H 107 deg.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
  using namespace std;

#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/PolymerCrystal.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"

static int failed = 0;
static void check(bool ok, const string& what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failed++;
}
// The text is made after the condition, which may set the messages in it.
#define CHECK(cond, what) do { const bool ok_ = (cond); check(ok_, what); } while (0)
static void near(double got, double want, double tol, const string& what)
{
  char b[80];
  snprintf(b, sizeof b, ": %.4f (expected %.4f)", got, want);
  check(fabs(got - want) <= tol, what + b);
}
static bool load(const string& text, Fragment& f, string& err)
{
  vector<string> warn;
  err.clear();
  return polymer::readCell(text, f, warn, err);
}
static int count(const Fragment& f, const string& el)
{
  int n = 0;
  for (size_t i = 0; i < f.numAtoms(); i++)
    if (f.atomRef(i)->atomicSymbol() == el) n++;
  return n;
}
// Neighbours of atom i as difference vectors, over all periodic images,
// by a search of its own: elements el closer than rmax.
static vector<vector<double> > around(const Fragment& f, int i,
                                      const string& el, double rmax)
{
  vector<vector<double> > out;
  unique_ptr<vector<MPoint> > a(f.getLattice()->toVectors());
  const double *x = f.atomRef(i)->coordinates();
  for (size_t j = 0; j < f.numAtoms(); j++) {
    if (f.atomRef(j)->atomicSymbol() != el) continue;
    const double *y = f.atomRef(j)->coordinates();
    for (int u = -2; u <= 2; u++)
    for (int v = -2; v <= 2; v++)
    for (int w = -2; w <= 2; w++) {
      const vector<double> d = {
        y[0]-x[0] + u*(*a)[0].x() + v*(*a)[1].x() + w*(*a)[2].x(),
        y[1]-x[1] + u*(*a)[0].y() + v*(*a)[1].y() + w*(*a)[2].y(),
        y[2]-x[2] + u*(*a)[0].z() + v*(*a)[1].z() + w*(*a)[2].z()};
      const double r = sqrt(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]);
      if (r > 0.01 && r < rmax) out.push_back(d);
    }
  }
  return out;
}
static double angle(const vector<double>& p, const vector<double>& q)
{
  double pq = 0, pp = 0, qq = 0;
  for (int k = 0; k < 3; k++) { pq += p[k]*q[k]; pp += p[k]*p[k]; qq += q[k]*q[k]; }
  return acos(pq / sqrt(pp*qq)) * 180 / M_PI;
}
static double longestBond(const Fragment& f)
{
  double r = 0;
  unique_ptr<vector<TBond*> > b(f.bonds());
  for (TBond *t : *b) {
    const double *p = t->atom1()->coordinates(), *q = t->atom2()->coordinates();
    r = max(r, sqrt(pow(p[0]-q[0], 2) + pow(p[1]-q[1], 2) + pow(p[2]-q[2], 2)));
  }
  return r;
}

int main(int argc, char **argv)
{
  if (argc < 2) return 2;
  ifstream in(string(argv[1]) + "/polyethylene.txt");
  stringstream ss;
  ss << in.rdbuf();
  const string pe = ss.str();
  string err;
  polymer::Report r;

  Fragment f;
  CHECK(load(pe, f, err), "polyethylene is read " + err);
  CHECK(polymer::buildCrystal(f, 1, 1, 1, r, err), "unit cell " + err);
  CHECK(f.numAtoms() == 12 && count(f, "C") == 4, "cell holds 2 C2H4");
  CHECK(r.chains == 2 && !r.along[0] && !r.along[1] && r.along[2] == 1,
        "two chains, endless along c only");
  CHECK(r.crossing == 2, "one bond of each chain leaves the cell");
  CHECK(f.numBonds() == 10, "the other 10 bonds are in the cell");
  near(r.repeat, 2.534, 1e-3, "identity period");
  near(r.crossMin, 1.53, 0.01, "C-C through the cell face");
  near(r.density, 1.00, 0.01, "density");
  CHECK(r.warnings.empty(), "no warnings " + r.text());
  bool two = true;
  for (int i = 0; i < 12; i++) {
    if (string(f.atomRef(i)->atomicSymbol()) != "C") continue;
    const auto c = around(f, i, "C", 1.7), h = around(f, i, "H", 1.2);
    two = two && c.size() == 2 && h.size() == 2 &&
          fabs(angle(c[0], c[1]) - 112) < 0.5 &&
          fabs(angle(h[0], h[1]) - 107) < 0.5;
  }
  CHECK(two, "every C has 2 C at 112 deg and 2 H, images included");

  load(pe, f, err);
  CHECK(polymer::buildCrystal(f, 2, 3, 4, r, err), "2 x 3 x 4 cells " + err);
  CHECK(f.numAtoms() == 288 && r.chains == 12 && r.crossing == 12,
        "288 atoms in 12 chains, one bond of each through the face");
  CHECK(f.numBonds() == 288 - 12, "all other bonds are made");
  near(longestBond(f), 1.527, 0.01, "longest drawn bond");
  near(r.density, 1.00, 0.01, "density of the supercell");
  double a, b, c, al, be, ga;
  f.getLattice()->getLattice(a, b, c, al, be, ga);
  CHECK(fabs(a - 14.8) < 1e-3 && fabs(b - 14.79) < 1e-3 &&
        fabs(c - 10.136) < 1e-3, "cell of the supercell");

  load(pe, f, err);
  CHECK(polymer::cutOligomer(f, 3, r, err), "oligomer " + err);
  CHECK(count(f, "C") == 6 && count(f, "H") == 14, "3 units are hexane");
  CHECK(f.numBonds() == 19 && !f.getLattice(), "19 bonds, no cell");
  near(longestBond(f), 1.527, 0.01, "longest bond of hexane");
  CHECK(r.ends == "C, C", "H on both end carbons");
  CHECK(f.openBondSites().empty() || f.openBondsText().empty(), "no open bonds");

  // The same crystal by space-group name, chain along b.
  CHECK(load("cell 7.40 2.534 4.93 90 90 90\nspacegroup P n m a\n"
             "C1 0.038 1/4 0.065\nH1 0.1848 0.25 0.0467\nH2 0.0068 .25 0.2811\n",
             f, err), "space group by name " + err);
  CHECK(polymer::buildCrystal(f, 1, 1, 1, r, err) && f.numAtoms() == 12 &&
        r.chains == 2 && r.along[1] == 1 && !r.along[2], "chain along b " + err);

  // One zigzag chain along the [1 0 1] of a triclinic cell: c' = c - a.
  CHECK(load("cell 5 6 5.6054 90 153.1229 90\n"
             "C 0.25 0.05 0.25\nC 0.75 -0.0918 0.75\n", f, err), "oblique " + err);
  CHECK(polymer::buildCrystal(f, 2, 1, 2, r, err) && r.along[0] == 1 &&
        !r.along[1] && r.along[2] == 1, "chain along [1 0 1] " + r.text());
  CHECK(r.chains == 2, "2 x 1 x 2 cells hold 2 such chains");

  // Poly(p-phenylene), ideal rings: the cut must not open a ring.
  const string ppp = "cell 8 6 4.28 90 90 90\n"
    "C 0 0 0.324766\nC 0 0 -0.324766\nC 0.150475 0 0.162383\n"
    "C 0.150475 0 -0.162383\nC -0.150475 0 0.162383\nC -0.150475 0 -0.162383\n"
    "H 0.2675 0 0.288668\nH 0.2675 0 -0.288668\nH -0.2675 0 0.288668\n"
    "H -0.2675 0 -0.288668\n";
  load(ppp, f, err);
  CHECK(polymer::buildCrystal(f, 1, 1, 1, r, err) && r.chains == 1 &&
        f.numBonds() == 10, "phenylene chain, ring whole " + err);
  load(ppp, f, err);
  CHECK(polymer::cutOligomer(f, 2, r, err) && count(f, "C") == 12 &&
        count(f, "H") == 10 && f.numBonds() == 23, "2 units are biphenyl " + err);

  // A sheet is built with a warning and gives no oligomer.
  const string sheet = "cell 2.46 2.46 6.7 90 90 120\nC 0 0 0\nC 1/3 2/3 0\n";
  load(sheet, f, err);
  CHECK(polymer::buildCrystal(f, 1, 1, 1, r, err) && r.chains == 0 &&
        r.warnings.size() == 1, "a sheet is no chain: " + r.text());
  load(sheet, f, err);
  CHECK(!polymer::cutOligomer(f, 2, r, err) && !err.empty(), "no oligomer: " + err);

  // Hydrogen bond through a cell face; the 1,3 distance does not count.
  load("cell 4.8 9 9 90 90 90\nN 0.05 0.5 0.5\nH -0.16 0.5 0.5\nO 0.45 0.5 0.5\n",
       f, err);
  polymer::buildCrystal(f, 1, 1, 1, r, err);
  near(r.hbond, 1.872, 0.002, "H...O through the face");

  CHECK(!load("cell 7 5 2.5 90 90\nC 0 0 0\n", f, err) && err.find("Line 1") == 0, err);
  CHECK(!load("cell 7 5 2.5 90 90 90\nC 0 0\n", f, err) && err.find("Line 2") == 0, err);
  CHECK(!load("cell 7 5 2.5 90 90 90\nXx 0 0 0\n", f, err), err);
  CHECK(!load("C 0 0 0\n", f, err), err);

  printf("%d failed\n", failed);
  return failed ? 1 : 0;
}
