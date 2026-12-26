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

static Cell parse(istream& in, const string& options)
{
  Cell c;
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

static Cell load(const string& file, const string& options = " ")
{
  ifstream in((dir + "/" + file).c_str());
  return parse(in, options);
}

static Cell parse(const string& cif, const string& options)
{
  istringstream in(cif);
  return parse(in, options);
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
  check(!c.ok && has(c.notes, "No oxygen site 'O7'"), "an unknown site is refused: " + c.notes);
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

// A cubic cell of side a with the given atom rows, symmetry x,y,z and more.
static string box(double a, const string& columns, const string& rows, const string& sym = "x,y,z")
{
  ostringstream o;
  o << "data_box\n";
  for (const char *l : {"a", "b", "c"}) o << "_cell_length_" << l << " " << a << "\n";
  for (const char *l : {"alpha", "beta", "gamma"}) o << "_cell_angle_" << l << " 90\n";
  if (sym[0] == 'P') o << "_symmetry_space_group_name_H-M '" << sym << "'\n";
  else o << "loop_\n_symmetry_equiv_pos_as_xyz\n" << sym << "\n";
  o << "loop_\n";
  istringstream is(columns);
  string w;
  while (is >> w) o << "_atom_site_" << w << "\n";
  o << rows;
  return o.str();
}

static const string XYZ = "fract_x fract_y fract_z ";

static CifIO::Choices found(const string& cif, const string& options = "")
{
  istringstream in(cif);
  CifIO::Choices c;
  CifIO::bareOxygens(in, options, c);
  return c;
}

static string names(const vector<CifIO::Bare>& b)
{
  string out;
  for (const CifIO::Bare& g : b) {
    out += "[";
    for (const string& i : g.ids) out += i + " ";
    for (const string& l : g.labels) out += l + " ";
    out += to_string(g.atoms) + "]";
  }
  return out;
}

// Finding: a label is not a site.
static void identity()
{
  // Water, and hydroxide on aluminium (1.75 A), without labels.
  const string rows = "O 0.5 0.5 0.5\nAl 0 0 0\nO 0.175 0 0\n";
  const string cif = box(10, "type_symbol " + XYZ, rows);
  CifIO::Choices f = found(cif);
  check(names(f.bare) == "[@1 O 1][@3 O 1]", "no labels: two sites, " + names(f.bare));
  Cell c = parse(cif, "hydrogens=@1:h2o");
  check(c.ok && c.n("H") == 2 && has(c.notes, "1 oxygen atom (O) has no hydrogen"),
        "only the chosen site gets hydrogens: " + c.notes);
  c = parse(cif, "hydrogens=@1:h2o,@3:oh");
  check(c.ok && c.n("H") == 3, "water and hydroxide keep apart, H " + to_string(c.n("H")));
  c = parse(cif, "hydrogens=O:h2o");
  check(!c.ok && has(c.notes, "can mean several: @1 (O, valence 0.00); @3 (O, valence 0.7"),
        "an ambiguous label is refused with the list: " + c.notes);
  const string two = box(10, "label type_symbol " + XYZ,
                         "O1 O 0.5 0.5 0.5\nAl1 Al 0 0 0\no1 O 0.175 0 0\n");
  c = parse(two, "hydrogens=o1:oh");
  check(c.ok && c.n("H") == 1, "O1 and o1 are two sites");

  c = parse(box(10, "label type_symbol " + XYZ, "O1 O 0.2 0.3 0.4\nO2 O 0.6 0.1 0.9\n", "P -1"),
            "hydrogens=O1:h2o");
  check(c.ok && c.n("O") == 4 && c.n("H") == 4 && has(c.notes, "2 oxygen atoms (O2) have no"),
        "sites of a file with only a space-group name: " + c.notes);
}

// Finding: the offer belongs to the structure that is imported.
static void afterChoice()
{
  const string dis = box(10, "label type_symbol " + XYZ + "occupancy disorder_group",
      "Al1 Al 0 0 0 1 .\nOW1 O 0.5 0.5 0.5 0.6 1\nOW2 O 0.175 0 0 0.4 2\n");
  check(names(found(dis).bare) == "[@2 OW1 1]", "group 1: " + names(found(dis).bare));
  const CifIO::Choices f = found(dis, "disorder=.:2");
  check(names(f.bare) == "[@3 OW2 1]" && f.bare[0].low > 0.7, "group 2: " + names(f.bare));
  Cell c = parse(dis, "disorder=.:2 hydrogens=@3:oh");
  check(c.ok && c.n("H") == 1, "group 2 gets its hydroxide");

  // Half the aluminium sites are empty: in the ordered cell one O1 of two is bare.
  const string half = box(5, "label type_symbol " + XYZ + "occupancy",
                          "Al1 Al 0 0 0 0.5\nO1 O 0.35 0 0 1\n");
  const CifIO::Choices h = found(half);
  check(h.bare.empty() && h.doubts.size() == 1 && has(h.doubts[0], "partly occupied"),
        "a half-occupied metal: no offer before an ordered cell is chosen");
  const CifIO::Choices o = found(half, "arrangement=1");
  check(names(o.bare) == "[@2.1 O1 1][@2.2 O1 1]", "ordered cell: " + names(o.bare));
  c = parse(half, "arrangement=1 hydrogens=@2.1:h2o");
  check(c.ok && c.n("H") == 2, "only the copies without a metal become water");
  c = parse(half, "arrangement=1 hydrogens=O1:h2o");
  check(!c.ok && has(c.notes, "@2.1") && has(c.notes, "@2.2"), "O1 means two kinds: " + c.notes);
}

// Finding: occupancy.
static void occupancy()
{
  const string col = "label type_symbol " + XYZ + "occupancy";
  for (const char *x : {"0.60", "0.68"}) {          // 1.0 and 1.8 A apart
    const string cif = box(10, col, string("OW1 O 0.5 0.5 0.5 0.5\nOW2 O ") + x + " 0.5 0.5 0.5\n");
    const CifIO::Choices f = found(cif);
    check(f.bare.empty() && f.doubts.size() == 1 && has(f.doubts[0], "2 oxygen atoms (OW1, OW2)"),
          string("split water oxygen, second at ") + x);
    const Cell c = parse(cif, "hydrogens=h2o");
    check(c.ok && c.n("H") == 0 && has(c.notes, "none are offered"), "never both: " + c.notes);
    check(!parse(cif, "hydrogens=OW1:h2o").ok, "nor one of them by name");
  }
  CifIO::Choices f = found(box(10, col, "O1 O 0.5 0.5 0.5 1\nO2 O 0.68 0.5 0.5 1\n"));
  check(f.bare.empty() && f.doubts.size() == 1 && has(f.doubts[0], "2.2"), "full oxygens too close");
  f = found(box(10, col, "M1 Mg 0 0 0 0.5\nM2 Mg 0.03 0 0 0.5\nO1 O 0.21 0 0 1\n"));
  check(f.bare.empty() && f.doubts.size() == 1, "split magnesium");
  // Ferropericlase: every site is full, so its oxygen is an oxide.
  f = found(box(2.12, col, "M1 Mg 0 0 0 0.8\nM2 Fe 0 0 0 0.2\nO1 O 0.5 0.5 0.5 1\n"));
  check(f.bare.empty() && f.doubts.empty(), "(Mg,Fe)O-like mixed site: no message");
}

// Finding: only a clash takes away the place.
static void crowded()
{
  // Twelve atoms at 2.3 A, on the corners of an icosahedron: every one repels,
  // yet the faces leave 1.6 A.
  double cell[3][3] = {{30, 0, 0}, {0, 30, 0}, {0, 0, 30}};
  vector<CifWater::Atom> at(1);
  at[0].sym = "O";
  for (int k = 0; k < 3; k++) at[0].x[k] = 15;
  const double g = (1 + sqrt(5.0)) / 2, r = 2.3 / sqrt(1 + g * g);
  for (int k = 0; k < 3; k++) for (int a = -1; a <= 1; a += 2) for (int b = -1; b <= 1; b += 2) {
    CifWater::Atom m;
    m.sym = "Ar";
    m.x[k] = 15; m.x[(k + 1) % 3] = 15 + a * r; m.x[(k + 2) % 3] = 15 + b * g * r;
    at.push_back(m);
  }
  vector<int> count(at.size(), 0);
  count[0] = 2;
  vector<size_t> none;
  const vector<CifWater::Hydrogen> h = CifWater::place(cell, at, count, none);
  double least = 9;
  for (const CifWater::Hydrogen& i : h) for (size_t j = 1; j < at.size(); j++) {
    double d = 0;
    for (int k = 0; k < 3; k++) d += pow(i.x[k] - at[j].x[k], 2);
    least = min(least, sqrt(d));
  }
  check(h.size() == 2 && none.empty() && least >= 1.5, "a tight place is a place, nearest " + to_string(least));
  // At 2.0 A no direction is clear.
  for (size_t j = 1; j < at.size(); j++)
    for (int k = 0; k < 3; k++) at[j].x[k] = 15 + (at[j].x[k] - 15) * 2.0 / 2.3;
  check(CifWater::place(cell, at, count, none).empty() && none.size() == 1, "a clash is refused");
}

// Finding: oxo ligands.  Tetrahedra and the linear or single M=O alone, so that
// no counter ion adds to the valence.
static void oxo()
{
  struct { const char *name, *el; double d; } t[] = {
    {"chromate", "Cr", 1.646},          // (NH4)2CrO4, mean of three, COD 2106444
    {"permanganate", "Mn", 1.60},       // KMnO4, mean, COD 1521179
    {"perrhenate", "Re", 1.723},        // KReO4, COD 2106705
    {"osmium tetroxide", "Os", 1.71},   // rounded
    {"vanadyl", "V", 1.585},            // VO(acac)2, COD 2003167
    {"uranyl", "U", 1.76},              // UO2(NO3)2.6H2O, longer of two, COD 1537048
    {"molybdate", "Mo", 1.774},         // PbMoO4, COD 9008105
    {"tungstate", "W", 1.784},          // CaWO4, COD 1570753
    {"orthovanadate", "V", 1.72},       // Li3VO4, COD 1528868
    {"longest orthovanadate", "V", 1.749}};   // Ca3(VO4)2, COD 9014364
  for (auto& m : t) {
    ostringstream rows;
    rows << "M1 " << m.el << " 0.5 0.5 0.5\n";
    const string el = m.el;
    if (string(m.name) == "vanadyl" || el == "U") {
      rows << "O1 O " << 0.5 + m.d / 10 << " 0.5 0.5\n";
      if (el == "U") rows << "O2 O " << 0.5 - m.d / 10 << " 0.5 0.5\n";
    } else {
      const double q = m.d / 10 / sqrt(3.0);
      rows << "O1 O " << .5+q << " " << .5+q << " " << .5+q << "\nO2 O " << .5-q << " " << .5-q << " " << .5+q
           << "\nO3 O " << .5-q << " " << .5+q << " " << .5-q << "\nO4 O " << .5+q << " " << .5-q << " " << .5-q << "\n";
    }
    const CifIO::Choices f = found(box(10, "label type_symbol " + XYZ, rows.str()));
    check(f.bare.empty() && f.doubts.empty(), string(m.name) + ": no offer " + names(f.bare));
  }
  // Water on Cr(III) at 1.96 A and hydroxide on Sb(V) at 1.98 A stay offered.
  check(found(box(10, "label type_symbol " + XYZ, "M1 Cr 0 0 0\nO1 O 0.196 0 0\n")).bare.size() == 1, "Cr-OH2");
  check(found(box(10, "label type_symbol " + XYZ, "M1 Sb 0 0 0\nO1 O 0.198 0 0\n")).bare.size() == 1, "Sb-OH");
  // A single V-O bond stays offered: valence 1.01 at 1.80 A.
  check(found(box(10, "label type_symbol " + XYZ, "M1 V 0 0 0\nO1 O 0.18 0 0\n")).bare.size() == 1, "V-OH");
  // Al-O has a valence near 0.7, as in a hydroxide; the sodium ions tell.
  for (const char *file : {"water/li3vo4.cif", "water/na5alo4.cif"}) {
    const vector<CifIO::Bare> b = bare(file);
    check(b.empty(), string(file) + ": no offer " + names(b));
  }
  // Silicate and phosphate: a bond to a non-metal.
  for (const char *o : {"Si 1.62", "P 1.54"}) {
    const string el = string(o).substr(0, string(o).find(' '));
    const double d = atof(o + el.size() + 1) / 10;
    check(found(box(10, "label type_symbol " + XYZ, "M1 " + el + " 0 0 0\nO1 O " + to_string(d) + " 0 0\n")).bare.empty(),
          el + "-O: no offer");
  }
  const CifIO::Choices f = found(box(10, "label type_symbol " + XYZ, "M1 Ac 0 0 0\nO1 O 0.25 0 0\n"));
  check(f.bare.empty() && f.doubts.size() == 1 && has(f.doubts[0], "no bond-valence parameter"),
        "an element without a parameter: a sentence, no offer");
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
  identity();
  afterChoice();
  occupancy();
  crowded();
  oxo();
  cellEdge();
  cout << (failures ? "FAILED" : "PASSED") << endl;
  return failures ? 1 : 0;
}
