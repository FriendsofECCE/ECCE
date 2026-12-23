// PDB (CRYST1) and CIF files of rock-salt crystals open with their cells (#992).
// Small files are written from the space group Fm-3m (fcc centring, cation at
// 0 0 0, anion at 1/2 1/2 1/2) and read back.
// Cell lengths: Wyckoff, Crystal Structures 1 (1963), room temperature, as
// tabulated in textbooks.  The test checks that a file keeps what it was
// given, not the values themselves.
// Usage: cell_files <work directory>
#include <cmath>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "util/Ecce.H"
#include "tdat/CellSites.H"
#include "tdat/CifIO.H"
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

struct Site { string sym; double f[3]; double occ; };

struct Salt { const char *name, *cation, *anion; double a; int n; };

// n x n x n cells of the conventional cell.
static vector<Site> rocksalt(const Salt& s)
{
  static const double t[4][3] = {{0, 0, 0}, {0, .5, .5}, {.5, 0, .5}, {.5, .5, 0}};
  vector<Site> out;
  for (int i = 0; i < s.n; i++) for (int j = 0; j < s.n; j++) for (int k = 0; k < s.n; k++)
    for (int q = 0; q < 4; q++)
      for (int ion = 0; ion < 2; ion++) {
        Site x;
        x.sym = ion ? s.anion : s.cation;
        x.occ = 1;
        const double o[3] = {(double)i, (double)j, (double)k};
        for (int m = 0; m < 3; m++) x.f[m] = (o[m] + t[q][m] + (ion ? 0.5 : 0.0)) / s.n;
        out.push_back(x);
      }
  return out;
}

static string pdbText(const Salt& s, const vector<Site>& sites)
{
  string o;
  char b[120];
  const double a = s.a * s.n;
  snprintf(b, sizeof b, "CRYST1%9.3f%9.3f%9.3f%7.2f%7.2f%7.2f P 1           1\n", a, a, a, 90., 90., 90.);
  o += b;
  for (size_t i = 0; i < sites.size(); i++) {
    snprintf(b, sizeof b, "ATOM  %5d %-4s %3s  %4d    %8.3f%8.3f%8.3f%6.2f%6.2f          %2s\n",
             (int)i + 1, sites[i].sym.c_str(), "ION", (int)i + 1, sites[i].f[0] * a,
             sites[i].f[1] * a, sites[i].f[2] * a, sites[i].occ, 0.0, sites[i].sym.c_str());
    o += b;
  }
  return o + "END\n";
}

static string cifText(const Salt& s, const vector<Site>& sites)
{
  char b[200];
  const double a = s.a * s.n;
  snprintf(b, sizeof b, "data_%s\n_cell_length_a %.4f\n_cell_length_b %.4f\n_cell_length_c %.4f\n"
           "_cell_angle_alpha 90\n_cell_angle_beta 90\n_cell_angle_gamma 90\n", s.name, a, a, a);
  string o = b;
  o += "_symmetry_space_group_name_H-M 'P 1'\nloop_\n_symmetry_equiv_pos_as_xyz\n'x,y,z'\n"
       "loop_\n_atom_site_label\n_atom_site_type_symbol\n_atom_site_fract_x\n"
       "_atom_site_fract_y\n_atom_site_fract_z\n_atom_site_occupancy\n";
  for (size_t i = 0; i < sites.size(); i++) {
    snprintf(b, sizeof b, "%s%d %s %.6f %.6f %.6f %g\n", sites[i].sym.c_str(), (int)i + 1,
             sites[i].sym.c_str(), sites[i].f[0], sites[i].f[1], sites[i].f[2], sites[i].occ);
    o += b;
  }
  return o;
}

static void cellOf(Fragment& f, double c[6]) { f.getLattice()->getLattice(c[0], c[1], c[2], c[3], c[4], c[5]); }

static string units(Fragment& f)
{
  vector<pair<string, double> > at;
  for (int i = 0; i < f.numAtoms(); i++)
    at.push_back(make_pair(f.atomRef(i)->atomicSymbol(), (double)f.atomRef(i)->occupancy()));
  return CellSites::formulaUnits(at).text;
}

static void one(const string& dir, const Salt& s)
{
  vector<Site> sites = rocksalt(s);
  const double a = s.a * s.n;
  const int z = 4 * s.n * s.n * s.n;
  const string label = string(s.name) + (s.n > 1 ? " supercell" : "");
  const string want = string(s.cation) + s.anion + ", Z = " + to_string(z);
  for (int kind = 0; kind < 2; kind++) {
    string path = dir + "/" + s.name + (s.n > 1 ? "_super" : "") + (kind ? ".cif" : ".pdb");
    { ofstream o(path.c_str()); o << (kind ? cifText(s, sites) : pdbText(s, sites)); }
    ifstream in(path.c_str());
    Fragment f;
    bool ok = kind ? f.restoreCIF(in, false, 1, "", " ")
                   : f.restorePDB(in, 1.0, false, 1, " ", true, false, " ", true);
    const string tag = label + (kind ? " CIF" : " PDB") + ": ";
    check(ok && f.getLattice() != 0, tag + "opens with a cell");
    if (!ok || !f.getLattice()) continue;
    double c[6];
    cellOf(f, c);
    check(fabs(c[0] - a) < 2e-3 && fabs(c[1] - a) < 2e-3 && fabs(c[2] - a) < 2e-3 &&
          fabs(c[3] - 90) < 1e-3 && fabs(c[4] - 90) < 1e-3 && fabs(c[5] - 90) < 1e-3,
          tag + "cell lengths and angles");
    check(f.numAtoms() == 8 * s.n * s.n * s.n, tag + "atoms");
    check(units(f) == want, tag + units(f) + " (want " + want + ")");
  }
}

int main(int argc, char **argv)
{
  if (argc < 2) { cerr << "usage: cell_files <work directory>" << endl; return 2; }
  const string dir = argv[1];
  const Salt salts[] = {
    {"NaCl", "Na", "Cl", 5.6402, 1}, {"KCl", "K", "Cl", 6.2931, 1}, {"LiCl", "Li", "Cl", 5.1398, 1},
    {"NaBr", "Na", "Br", 5.9770, 1}, {"MgO", "Mg", "O", 4.2112, 1}, {"NaCl", "Na", "Cl", 5.6402, 2}};
  for (const Salt& s : salts) one(dir, s);

  // A PDB drawing every atom of the NaCl cell with its share: faces 1/2, edges 1/4, corners 1/8.
  string o = "CRYST1    5.640    5.640    5.640  90.00  90.00  90.00 P 1           1\n";
  int n = 0;
  char b[120];
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) {
    // Positions 0, 1/2, 1 per axis: Na on the 8 corners (1/8) and 6 face
    // centres (1/2), Cl on the 12 edge centres (1/4) and the centre.
    int half = (i == 1) + (j == 1) + (k == 1);
    string sym; double occ = 0;
    if (half == 0) { sym = "Na"; occ = 0.125; }
    else if (half == 1) { sym = "Cl"; occ = 0.25; }
    else if (half == 2) { sym = "Na"; occ = 0.5; }
    else { sym = "Cl"; occ = 1.0; }
    snprintf(b, sizeof b, "ATOM  %5d %-4s %3s  %4d    %8.3f%8.3f%8.3f%6.2f%6.2f          %2s\n",
             ++n, sym.c_str(), "ION", n, i * 2.82, j * 2.82, k * 2.82, occ, 0.0, sym.c_str());
    o += b;
  }
  string path = dir + "/nacl_shares.pdb";
  { ofstream w(path.c_str()); w << o << "END\n"; }
  ifstream in(path.c_str());
  Fragment f;
  bool ok = f.restorePDB(in, 1.0, false, 1, " ", true, false, " ", true);
  check(ok && f.numAtoms() == 27, "shares PDB: 27 drawn atoms");
  check(units(f) == "NaCl, Z = 4", "shares PDB (occupancy 1/8, 1/4, 1/2): " + units(f));
  cout << (failures ? "FAILED" : "all passed") << endl;
  return failures != 0;
}
