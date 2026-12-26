// Hydrogens for the oxygen atoms a CIF leaves without, and the bond check that
// counts across the cell edge (#595).
// Usage: cif_water <tests/fixtures/cif>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "util/Ecce.H"
#include "tdat/CifIO.H"
#include "tdat/CifWater.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/TAtm.H"

using namespace std;

static int failures = 0;
static void check(bool ok, const string& what)
{
  cout << (ok ? "ok   " : "FAIL ") << what << endl;
  if (!ok) failures++;
}

static string dir;

struct Cell {
  bool ok = false;
  string notes;
  double v[3][3];
  vector<CifWater::Atom> at;
  int n(const string& el) const
  {
    int c = 0;
    for (const CifWater::Atom& a : at) c += a.sym == el;
    return c;
  }
};

static Cell load(const string& file, const string& options = " ")
{
  Cell c;
  ifstream in((dir + "/" + file).c_str());
  Fragment f;
  c.ok = in.good() && f.restoreCIF(in, true, 1, options, " ");
  for (const string& w : CifIO::takeWarnings()) c.notes += w + " ";
  if (!c.ok) { c.notes = CifIO::lastError(); return c; }
  vector<MPoint> *v = f.getLattice()->toVectors();
  for (int i = 0; i < 3; i++) { c.v[i][0] = (*v)[i].x(); c.v[i][1] = (*v)[i].y(); c.v[i][2] = (*v)[i].z(); }
  delete v;
  for (int i = 0; i < f.numAtoms(); i++) {
    CifWater::Atom a;
    a.sym = f.atomRef(i)->atomicSymbol();
    a.label = f.atomRef(i)->siteLabel();
    for (int k = 0; k < 3; k++) a.x[k] = f.atomRef(i)->coordinates()[k];
    c.at.push_back(a);
  }
  return c;
}

static vector<CifIO::Bare> bare(const string& file)
{
  ifstream in((dir + "/" + file).c_str());
  CifIO::Choices c;
  check(in.good() && CifIO::choices(in, c), "choices of " + file);
  return c.bare;
}

static bool has(const string& s, const char *t) { return s.find(t) != string::npos; }

// Vectors from atom i to every image of atom j shorter than r, by brute force.
static vector<vector<double> > images(const Cell& c, size_t i, size_t j, double r)
{
  vector<vector<double> > out;
  for (int a = -3; a <= 3; a++) for (int b = -3; b <= 3; b++) for (int e = -3; e <= 3; e++) {
    vector<double> d(3);
    double s = 0;
    for (int k = 0; k < 3; k++) {
      d[k] = c.at[j].x[k] - c.at[i].x[k] + a * c.v[0][k] + b * c.v[1][k] + e * c.v[2][k];
      s += d[k] * d[k];
    }
    if (s > 1e-6 && s < r * r) out.push_back(d);
  }
  return out;
}

static double angle(const vector<double>& a, const vector<double>& b)
{
  double ab = 0, aa = 0, bb = 0;
  for (int k = 0; k < 3; k++) { ab += a[k] * b[k]; aa += a[k] * a[k]; bb += b[k] * b[k]; }
  return acos(max(-1.0, min(1.0, ab / sqrt(aa * bb)))) * 180 / M_PI;
}

// Each H: one O at 0.96 A and nothing else within 1.5 A.  Each water: 104.5 deg.
static void geometry(const Cell& c, const string& name, size_t perO)
{
  bool one = true, clear = true, bend = true;
  for (size_t i = 0; i < c.at.size(); i++) {
    if (c.at[i].sym == "H") {
      int own = 0, close = 0;
      for (size_t j = 0; j < c.at.size(); j++)
        for (const vector<double>& d : images(c, i, j, 1.5)) {
          const double r = sqrt(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]);
          if (c.at[j].sym == "O" && fabs(r - 0.96) < 1e-3) own++;
          else close++;
        }
      one = one && own == 1;
      clear = clear && close == 0;
    } else if (c.at[i].sym == "O") {
      vector<vector<double> > h;
      for (size_t j = 0; j < c.at.size(); j++)
        if (c.at[j].sym == "H")
          for (const vector<double>& d : images(c, i, j, 1.1)) h.push_back(d);
      if (h.empty()) continue;
      bend = bend && h.size() == perO && (perO < 2 || fabs(angle(h[0], h[1]) - 104.5) < 0.1);
    }
  }
  // The H...H distance in water is 1.518 A, so it needs no exception.
  check(one, name + ": every H has one O at 0.96 A");
  check(clear, name + ": nothing else within 1.5 A of an H, images included");
  check(bend, name + ": hydrogens per oxygen and H-O-H angle");
}

static void gypsum()
{
  vector<CifIO::Bare> b = bare("water/gypsum_no_h.cif");
  check(b.size() == 1 && b[0].atoms == 8 && b[0].labels == vector<string>(1, "OW"),
        "gypsum: the 8 water oxygens, not the sulfate ones");
  Cell c = load("water/gypsum_no_h.cif");
  check(c.ok && c.n("H") == 0 && has(c.notes, "8 oxygen atoms (OW) have no hydrogen") &&
        has(c.notes, "No hydrogens were added"), "nothing is added unasked: " + c.notes);

  c = load("water/gypsum_no_h.cif", "hydrogens=OW:h2o");
  check(c.ok && c.n("H") == 16 && c.n("O") == 24, "gypsum: 16 H");
  check(has(c.notes, "Hydrogens added to make water of 8 oxygen atoms (OW)"), c.notes);
  geometry(c, "gypsum", 2);
  // Against the hydrogens found by neutron diffraction.
  const Cell ref = load("water/gypsum.cif");
  check(ref.n("H") == 16 && !has(ref.notes, "no hydrogen"), "gypsum with its H: nothing to add");
  double worst = 0;
  for (size_t i = 0; i < c.at.size(); i++) {
    if (c.at[i].label != "OW") continue;
    vector<vector<double> > mine, theirs;
    for (size_t j = 0; j < c.at.size(); j++)
      if (c.at[j].sym == "H") for (auto& d : images(c, i, j, 1.2)) mine.push_back(d);
    for (size_t o = 0; o < ref.at.size(); o++) {
      double d2 = 0;
      for (int k = 0; k < 3; k++) d2 += pow(ref.at[o].x[k] - c.at[i].x[k], 2);
      if (d2 > 1e-4) continue;
      for (size_t j = 0; j < ref.at.size(); j++)
        if (ref.at[j].sym == "H") for (auto& d : images(ref, o, j, 1.2)) theirs.push_back(d);
    }
    if (mine.size() != 2 || theirs.size() != 2) { worst = 180; continue; }
    worst = max(worst, min(max(angle(mine[0], theirs[0]), angle(mine[1], theirs[1])),
                           max(angle(mine[0], theirs[1]), angle(mine[1], theirs[0]))));
  }
  check(worst < 20, "gypsum: O-H within 20 degrees of the measured ones, largest " + to_string(worst));

  c = load("water/gypsum_no_h.cif", "hydrogens=O7:h2o");
  check(!c.ok && has(c.notes, "No oxygen site 'o7'"), "an unknown site is refused: " + c.notes);
  c = load("water/gypsum_no_h.cif", "hydrogens=3");
  check(!c.ok && has(c.notes, "give h2o, oh or none"), "an unknown kind is refused: " + c.notes);
}

static void oxides()
{
  check(bare("water/periclase.cif").empty(), "MgO: no offer");
  check(bare("quartz.cif").empty(), "quartz: no offer");
  check(bare("srtio3.cif").empty(), "SrTiO3: no offer");
  check(bare("nacl.cif").empty(), "NaCl: no offer");
  Cell c = load("water/periclase.cif", "hydrogens=h2o");
  check(c.ok && c.n("H") == 0 && has(c.notes, "No hydrogens were added"), "MgO: nothing added even when asked for all sites");
}

static void hydroxide()
{
  vector<CifIO::Bare> b = bare("water/brucite_no_h.cif");
  check(b.size() == 1 && b[0].atoms == 2 && b[0].low > 0.8 && b[0].high < 1.2,
        "Mg(OH)2: valence near 1" + string(b.empty() ? "" : ", " + to_string(b[0].low)));
  Cell c = load("water/brucite_no_h.cif", "hydrogens=oh");
  check(c.ok && c.n("H") == 2, "Mg(OH)2: one H for each O");
  geometry(c, "Mg(OH)2", 1);
}

static void ice()
{
  check(bare("water/ice_chain.cif").size() == 1, "chain: oxygens without any neighbour are offered");
  Cell c = load("water/ice_chain.cif", "hydrogens=h2o");
  check(c.ok && c.n("H") == 8, "chain: 8 H");
  geometry(c, "chain", 2);
  // Every O...O contact, that across the cell edge too, holds one hydrogen.
  int contacts = 0, single = 0;
  for (size_t i = 0; i < c.at.size(); i++) for (size_t j = 0; j < c.at.size(); j++) {
    if (c.at[i].sym != "O" || c.at[j].sym != "O") continue;
    for (auto& oo : images(c, i, j, 2.9)) {
      int held = 0;
      for (size_t h = 0; h < c.at.size(); h++) {
        if (c.at[h].sym != "H") continue;
        for (auto& d : images(c, i, h, 2.2)) {
          const double r = sqrt(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]);
          const double rest = sqrt(pow(oo[0]-d[0], 2) + pow(oo[1]-d[1], 2) + pow(oo[2]-d[2], 2));
          if (r + rest < sqrt(oo[0]*oo[0] + oo[1]*oo[1] + oo[2]*oo[2]) + 0.1) held++;
        }
      }
      contacts++;
      if (held == 1) single++;
    }
  }
  check(contacts == 8 && single == 8, "chain: one H on every O...O contact, " +
        to_string(single) + " of " + to_string(contacts));
}

static void cellEdge()
{
  Cell c = load("water/benzene_edge.cif");
  check(c.ok && c.n("C") == 6 && !has(c.notes, "bonds"), "benzene cut by the edges is complete: " + c.notes);
  c = load("water/benzene_edge_no_h.cif");
  check(has(c.notes, "6 C atoms have fewer bonds"), "without its H it is not: " + c.notes);
  for (const char *f : {"graphite.cif", "co2.cif", "si.cif", "quartz.cif", "water/gypsum.cif"}) {
    c = load(f);
    check(c.ok && !has(c.notes, "bonds") && !has(c.notes, "neighbour within"), string(f) + ": bonds in order " + c.notes);
  }
}

int main(int argc, char **argv)
{
  if (argc != 2) { cerr << "usage: cif_water <fixture dir>" << endl; return 2; }
  dir = argv[1];
  Ecce::initialize();
  gypsum();
  oxides();
  hydroxide();
  ice();
  cellEdge();
  cout << (failures ? "FAILED" : "PASSED") << endl;
  return failures ? 1 : 0;
}
