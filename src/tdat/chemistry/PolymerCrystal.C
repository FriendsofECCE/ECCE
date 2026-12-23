#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <numeric>
#include <sstream>
  using namespace std;

#include "tdat/CifIO.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/PolymerCrystal.H"
#include "tdat/TAtm.H"
#include "tdat/TPerTab.H"

namespace {

struct Vec { double v[3]; };
struct Shift {
  int s[3];
  bool zero() const { return !s[0] && !s[1] && !s[2]; }
};
Shift add(const Shift& a, const Shift& b, int sign = 1)
{
  Shift r;
  for (int k = 0; k < 3; k++) r.s[k] = a.s[k] + sign * b.s[k];
  return r;
}

// Atom j of the cell moved by s is bonded to atom i.
struct Edge { int i, j; Shift s; double length; };
// Donor d with its hydrogen h, and acceptor x moved by s.
struct Hbond { int d, h, x; Shift ds, s; double length; };

struct Component {
  vector<int> atoms;
  int rank = 0;            // directions it is endless in
  Shift period = {{0, 0, 0}};
  int cut = -1;            // edge that opens the chain, -1: none
};

struct Net {
  Vec a[3];
  vector<string> sym;
  vector<int> z;
  vector<Vec> f;           // fractional
  vector<Edge> edges;
  vector<vector<int> > at; // edges of each atom
  vector<Component> comps;
  vector<Hbond> hbonds;
  double hbond = 0;
  int tooClose = 0;

  Vec cart(const Vec& p) const
  {
    Vec r;
    for (int k = 0; k < 3; k++)
      r.v[k] = p.v[0]*a[0].v[k] + p.v[1]*a[1].v[k] + p.v[2]*a[2].v[k];
    return r;
  }
  Vec place(int i, const Shift& s) const
  {
    Vec p = f[i];
    for (int k = 0; k < 3; k++) p.v[k] += s.s[k];
    return cart(p);
  }
};

double norm(const Vec& p)
{
  return sqrt(p.v[0]*p.v[0] + p.v[1]*p.v[1] + p.v[2]*p.v[2]);
}

Vec cross(const Vec& a, const Vec& b)
{
  Vec r;
  for (int k = 0; k < 3; k++)
    r.v[k] = a.v[(k+1)%3]*b.v[(k+2)%3] - a.v[(k+2)%3]*b.v[(k+1)%3];
  return r;
}

double volume(const Vec a[3])
{
  const Vec c = cross(a[1], a[2]);
  return fabs(a[0].v[0]*c.v[0] + a[0].v[1]*c.v[1] + a[0].v[2]*c.v[2]);
}

// Shift of every atom reached from start without edge `without`; the
// closures are the lattice vectors by which the piece repeats itself.
int walk(const Net& n, int start, int without, map<int, Shift>& at,
         vector<Shift>& closures)
{
  at.clear();
  closures.clear();
  vector<int> todo(1, start);
  at[start] = Shift{{0, 0, 0}};
  for (size_t q = 0; q < todo.size(); q++) {
    const int i = todo[q];
    for (int e : n.at[i]) {
      if (e == without) continue;
      const Edge& b = n.edges[e];
      // An edge of an atom to its own image is seen from both sides.
      for (int side = 0; side < 2; side++) {
        if ((side ? b.j : b.i) != i) continue;
        const int j = side ? b.i : b.j;
        const Shift s = add(at[i], b.s, side ? -1 : 1);
        auto it = at.find(j);
        if (it == at.end()) { at[j] = s; todo.push_back(j); }
        else if (!add(s, it->second, -1).zero())
          closures.push_back(add(s, it->second, -1));
      }
    }
  }
  return (int)todo.size();
}

// Number of independent directions, and for one direction the shortest
// repeat vector (closures may be multiples: a helix through two cells).
int directions(const vector<Shift>& c, Shift& period)
{
  period = Shift{{0, 0, 0}};
  if (c.empty()) return 0;
  const Shift& p = c[0];
  bool plane = false;
  Vec normal = {{0, 0, 0}};
  for (const Shift& q : c) {
    const Vec x = cross(Vec{{(double)p.s[0], (double)p.s[1], (double)p.s[2]}},
                        Vec{{(double)q.s[0], (double)q.s[1], (double)q.s[2]}});
    if (norm(x) > 0.5) { plane = true; normal = x; }
  }
  if (plane) {
    for (const Shift& q : c)
      if (fabs(normal.v[0]*q.s[0] + normal.v[1]*q.s[1] +
               normal.v[2]*q.s[2]) > 0.5) return 3;
    return 2;
  }
  const int g = gcd(gcd(abs(p.s[0]), abs(p.s[1])), abs(p.s[2]));
  Shift prim;
  for (int k = 0; k < 3; k++) prim.s[k] = p.s[k] / g;
  int k = prim.s[2] ? 2 : prim.s[1] ? 1 : 0;
  int m = 0;
  for (const Shift& q : c) m = gcd(m, abs(q.s[k] / prim.s[k]));
  if (prim.s[k] < 0) m = -m;
  for (int l = 0; l < 3; l++) period.s[l] = m * prim.s[l];
  return 1;
}

bool analyse(const Fragment& frag, Net& n, string& err)
{
  const LatticeDef *lat = frag.getLattice();
  const int na = (int)frag.numAtoms();
  if (!lat || na == 0) {
    err = "There is no unit cell with atoms to work on.";
    return false;
  }
  if (na > 5000) {
    err = "The unit cell has more than 5000 atoms; give one unit cell, not "
          "a supercell.";
    return false;
  }
  unique_ptr<vector<MPoint> > av(lat->toVectors());
  for (int i = 0; i < 3; i++)
    n.a[i] = Vec{{(*av)[i].x(), (*av)[i].y(), (*av)[i].z()}};
  const double vol = volume(n.a);
  if (!(vol > 1e-3)) {
    err = "The cell has no volume; check its lengths and angles.";
    return false;
  }
  Vec rec[3];
  for (int i = 0; i < 3; i++) {
    rec[i] = cross(n.a[(i+1)%3], n.a[(i+2)%3]);
    const double d = rec[i].v[0]*n.a[i].v[0] + rec[i].v[1]*n.a[i].v[1] +
                     rec[i].v[2]*n.a[i].v[2];
    for (int k = 0; k < 3; k++) rec[i].v[k] /= d;
  }

  TPerTab tpt;
  vector<double> radius(na);
  double longest = 2.6;                    // also the hydrogen-bond search
  for (int i = 0; i < na; i++) {
    const TAtm *atom = frag.atomRef(i);
    const double *x = atom->coordinates();
    Vec p;
    for (int k = 0; k < 3; k++)
      p.v[k] = x[0]*rec[k].v[0] + x[1]*rec[k].v[1] + x[2]*rec[k].v[2];
    n.f.push_back(p);
    n.sym.push_back(atom->atomicSymbol());
    n.z.push_back(tpt.atomicNumber(atom->atomicSymbol()));
    radius[i] = tpt.covalentRadius(n.z[i]) *
                tpt.covalentRadiusTolerance(n.z[i]);
    longest = max(longest, 2 * radius[i]);
  }

  n.at.assign(na, vector<int>());
  struct Contact { int h, x; Shift s; double d; };
  vector<Contact> contacts;
  for (int i = 0; i < na; i++) {
    for (int j = i; j < na; j++) {
      int lo[3], hi[3];
      for (int k = 0; k < 3; k++) {
        // |rec| is one over the distance between the cell faces.
        const double d = n.f[j].v[k] - n.f[i].v[k], w = longest*norm(rec[k]);
        lo[k] = (int)ceil(-d - w);
        hi[k] = (int)floor(-d + w);
      }
      Shift s;
      for (s.s[0] = lo[0]; s.s[0] <= hi[0]; s.s[0]++)
      for (s.s[1] = lo[1]; s.s[1] <= hi[1]; s.s[1]++)
      for (s.s[2] = lo[2]; s.s[2] <= hi[2]; s.s[2]++) {
        if (i == j) {                      // itself, and each image once
          const int lead = s.s[0] ? s.s[0] : s.s[1] ? s.s[1] : s.s[2];
          if (lead <= 0) continue;
        }
        Vec d;
        for (int k = 0; k < 3; k++) d.v[k] = n.f[j].v[k] + s.s[k] - n.f[i].v[k];
        const double r = norm(n.cart(d));
        const bool bothH = n.z[i] == 1 && n.z[j] == 1;
        if (r < (bothH ? 1.2 : 0.65 * (radius[i] + radius[j]))) n.tooClose++;
        if (!bothH && r <= radius[i] + radius[j]) {
          n.at[i].push_back((int)n.edges.size());
          if (j != i) n.at[j].push_back((int)n.edges.size());
          n.edges.push_back(Edge{i, j, s, r});
        } else if (r < 2.6) {
          if (n.z[i] == 1 && (n.z[j] == 7 || n.z[j] == 8))
            contacts.push_back(Contact{i, j, s, r});
          else if (n.z[j] == 1 && (n.z[i] == 7 || n.z[i] == 8))
            contacts.push_back(Contact{j, i, add(Shift{{0, 0, 0}}, s, -1), r});
        }
      }
    }
  }
  for (const Contact& c : contacts) {
    // H on N or O, and not the 1,3 distance inside one group.
    bool polar = false, near13 = false;
    Hbond b{-1, c.h, c.x, Shift{{0, 0, 0}}, c.s, c.d};
    for (int e : n.at[c.h]) {
      const int d = n.edges[e].i == c.h ? n.edges[e].j : n.edges[e].i;
      if (n.z[d] == 7 || n.z[d] == 8) {
        polar = true;
        b.d = d;
        b.ds = add(Shift{{0, 0, 0}}, n.edges[e].s, n.edges[e].i == c.h ? 1 : -1);
      }
      for (int e2 : n.at[d])
        if (n.edges[e2].i == c.x || n.edges[e2].j == c.x) near13 = true;
    }
    if (!polar || near13) continue;
    if (n.hbond == 0 || c.d < n.hbond) n.hbond = c.d;
    n.hbonds.push_back(b);
  }

  vector<bool> seen(na, false);
  for (int i = 0; i < na; i++) {
    if (seen[i]) continue;
    Component c;
    map<int, Shift> at;
    vector<Shift> closures;
    walk(n, i, -1, at, closures);
    for (const auto& p : at) { c.atoms.push_back(p.first); seen[p.first] = true; }
    c.rank = directions(closures, c.period);
    if (c.rank == 1) {
      double best = -1;
      for (int k : c.atoms) {
        for (int e : n.at[k]) {
          const Edge& b = n.edges[e];
          if (b.i != k || n.z[b.i] == 1 || n.z[b.j] == 1) continue;
          const bool cc = n.z[b.i] == 6 && n.z[b.j] == 6;
          double score = b.length + (cc ? 10 : 0);
          if (cc && n.at[b.i].size() == 4 && n.at[b.j].size() == 4) score += 5;
          if (score <= best + 1e-6) continue;
          map<int, Shift> open;
          vector<Shift> left;
          if (walk(n, b.i, e, open, left) == (int)c.atoms.size() && left.empty()) {
            best = score;
            c.cut = e;
          }
        }
      }
    }
    n.comps.push_back(c);
  }
  return true;
}

void setAtoms(Fragment& frag, const vector<string>& sym, const vector<Vec>& x,
              const vector<pair<int, int> >& bonds, LatticeDef *lattice)
{
  frag.clear();
  frag.setLattice(lattice);
  for (size_t i = 0; i < sym.size(); i++) {
    double p[3] = {x[i].v[0], x[i].v[1], x[i].v[2]};
    frag.addAtom(new TAtm(sym[i].c_str(), p), 0);
  }
  for (const auto& b : bonds) frag.addBond(b.first, b.second, 1.0);
  frag.setEnvIndices();
}

// One line for each kind of hydrogen bond.  move: the cell each atom was
// put in, so that a bond to the next cell is one that leaves its own chain.
void listHbonds(const Net& n, const vector<Shift>& move, polymer::Report& rep)
{
  map<string, int> kinds;
  for (const Hbond& b : n.hbonds) {
    const Vec h = n.f[b.h];
    Vec d = n.f[b.d], x = n.f[b.x];
    for (int k = 0; k < 3; k++) {
      d.v[k] += b.ds.s[k] - h.v[k];
      x.v[k] += b.s.s[k] - h.v[k];
    }
    const Vec hd = n.cart(d), hx = n.cart(x);
    Vec dx;
    double cosine = 0;
    for (int k = 0; k < 3; k++) {
      dx.v[k] = hx.v[k] - hd.v[k];
      cosine += hd.v[k] * hx.v[k];
    }
    const double angle = acos(max(-1., min(1., cosine / norm(hd) / norm(hx)))) *
                         180 / M_PI;
    if (angle < 110) continue;
    Shift to = add(add(b.s, move[b.h]), move[b.x], -1);
    const int lead = to.s[0] ? to.s[0] : to.s[1] ? to.s[1] : to.s[2];
    if (lead < 0) to = add(Shift{{0, 0, 0}}, to, -1);
    char line[200], where[60] = "inside the cell";
    if (!to.zero())
      snprintf(where, sizeof where, "to the next cell along [%d %d %d]",
               to.s[0], to.s[1], to.s[2]);
    snprintf(line, sizeof line, "%s-H...%s: H to %s %.2f Å, %s to %s %.2f Å, "
             "%.0f°, %s", n.sym[b.d].c_str(), n.sym[b.x].c_str(),
             n.sym[b.x].c_str(), b.length, n.sym[b.d].c_str(),
             n.sym[b.x].c_str(), norm(dx), angle, where);
    kinds[line]++;
  }
  for (const auto& k : kinds)
    rep.hbonds.push_back(k.first + " (" + to_string(k.second) + " in a cell)");
}

void describe(const Net& n, polymer::Report& rep)
{
  int sheets = 0;
  for (const Component& c : n.comps) {
    if (c.rank > 1) sheets = max(sheets, c.rank);
    if (c.rank != 1) continue;
    if (!rep.chains) {
      for (int k = 0; k < 3; k++) rep.along[k] = c.period.s[k];
      rep.repeat = norm(n.cart(Vec{{(double)c.period.s[0],
                       (double)c.period.s[1], (double)c.period.s[2]}}));
    }
    // A chain that repeats after m cells passes through each cell m times.
    rep.chains += gcd(gcd(abs(c.period.s[0]), abs(c.period.s[1])),
                      abs(c.period.s[2]));
  }
  rep.hbond = n.hbond;
  if (n.tooClose)
    rep.warnings.push_back(to_string(n.tooClose) + " pairs of atoms are much "
        "too close to each other. Check the coordinates, the cell and the "
        "symmetry.");
  if (sheets)
    rep.warnings.push_back("Atoms are bonded in " + to_string(sheets) +
        " directions, not along a chain only. Chains may be too close to each "
        "other: check the cell.");
  else if (!rep.chains)
    rep.warnings.push_back("No endless chain: the repeat unit is not bonded to "
        "itself in the next cell. Check the cell length along the chain and "
        "the coordinates.");
  int crowded = 0;
  for (size_t i = 0; i < n.z.size(); i++)
    if ((n.z[i] == 6 && n.at[i].size() > 4) || (n.z[i] == 1 && n.at[i].size() > 1))
      crowded++;
  if (crowded)
    rep.warnings.push_back(to_string(crowded) + " C or H atoms have too many "
        "bonds.");
}

// "1/4", "0.25", "-.5"
bool fraction(const string& t, double& v)
{
  char *end = 0;
  v = strtod(t.c_str(), &end);
  if (end == t.c_str()) return false;
  if (*end == '/') {
    const char *q = end + 1;
    const double d = strtod(q, &end);
    if (end == q || d == 0) return false;
    v /= d;
  }
  return *end == 0 && isfinite(v);
}

}  // namespace


string polymer::Report::text() const
{
  ostringstream o;
  char b[200];
  if (chains && density > 0) {
    snprintf(b, sizeof b, "%d endless chain%s along [%d %d %d], repeat %.3f Å.\n",
             chains, chains == 1 ? "" : "s", along[0], along[1], along[2], repeat);
    o << b;
  }
  if (crossing) {
    snprintf(b, sizeof b, "%d bond%s through the cell faces, %.3f to %.3f Å "
             "(not drawn).\n", crossing, crossing == 1 ? "" : "s", crossMin,
             crossMax);
    o << b;
  }
  if (density > 0) {
    snprintf(b, sizeof b, "Density %.3f g/cm³.\n", density);
    o << b;
  }
  if (hbond > 0 && density > 0) {
    snprintf(b, sizeof b, "Shortest hydrogen bond H to N or O: %.2f Å.\n", hbond);
    o << b;
  }
  for (size_t i = 0; i < hbonds.size() && i < 12; i++) o << hbonds[i] << "\n";
  if (hbonds.size() > 12)
    o << "and " << hbonds.size() - 12 << " more kinds of hydrogen bond\n";
  if (!ends.empty()) o << "H added at the ends, on: " << ends << ".\n";
  for (const string& w : warnings) o << "Warning: " << w << "\n";
  return o.str();
}


bool polymer::readCell(const string& text, Fragment& frag,
                       vector<string>& warnings, string& err)
{
  string cif = text;
  if (text.find("_cell_length_a") == string::npos) {
    vector<string> cell, ops, atoms;
    string group, line;
    istringstream in(text);
    TPerTab tpt;
    for (int no = 1; getline(in, line); no++) {
      line = line.substr(0, line.find('#'));
      istringstream ls(line);
      string key, rest;
      if (!(ls >> key)) continue;
      const string where = "Line " + to_string(no) + ": ";
      string low = key;
      for (char& c : low) c = (char)tolower((unsigned char)c);
      double v;
      if (low == "cell") {
        cell.clear();
        while (ls >> rest) {
          if (!fraction(rest, v) || v <= 0) {
            err = where + "'" + rest + "' is not a cell length or angle.";
            return false;
          }
          cell.push_back(rest);
        }
        if (cell.size() != 6) {
          err = where + "cell needs a b c (Å) and alpha beta gamma (degrees).";
          return false;
        }
      } else if (low == "spacegroup" || low == "symmetry") {
        getline(ls, rest);
        const size_t b = rest.find_first_not_of(" \t\r");
        if (b == string::npos || rest.find_first_of("'\"") != string::npos) {
          err = where + "nothing usable after " + low + ".";
          return false;
        }
        rest = rest.substr(b, rest.find_last_not_of(" \t\r") - b + 1);
        if (low == "symmetry") ops.push_back(rest);
        else group = rest;
      } else {
        // C1, O2: a label is an element with a number
        const string el = key.substr(0, key.find_first_of("0123456789"));
        string row = key + " " + el, extra;
        const int z = tpt.atomicNumber(el.c_str());
        bool good = z > 0 && z <= 118;
        for (int k = 0; k < 3 && good; k++) {
          good = (ls >> rest) && fraction(rest, v);
          char num[40];
          snprintf(num, sizeof num, " %.8f", v);
          row += num;
        }
        if (!good || (ls >> extra)) {
          err = where + "expected an element and three fractional coordinates, "
                "for example: C 0.038 0.065 1/4";
          return false;
        }
        atoms.push_back(row);
      }
    }
    if (cell.empty()) { err = "Give the cell: cell a b c alpha beta gamma."; return false; }
    if (atoms.empty()) { err = "Give the atoms of the repeat unit, one on each line."; return false; }
    static const char *tag[6] = {"length_a", "length_b", "length_c",
                                 "angle_alpha", "angle_beta", "angle_gamma"};
    ostringstream o;
    o << "data_repeat\n";
    for (int k = 0; k < 6; k++) o << "_cell_" << tag[k] << " " << cell[k] << "\n";
    if (group.empty() && ops.empty()) group = "P1";
    if (!group.empty()) o << "_symmetry_space_group_name_H-M '" << group << "'\n";
    if (!ops.empty()) {
      o << "loop_\n_symmetry_equiv_pos_as_xyz\n";
      for (const string& s : ops) o << "'" << s << "'\n";
    }
    o << "loop_\n_atom_site_label\n_atom_site_type_symbol\n_atom_site_fract_x\n"
         "_atom_site_fract_y\n_atom_site_fract_z\n";
    for (const string& s : atoms) o << s << "\n";
    cif = o.str();
  }
  istringstream in(cif);
  const bool ok = CifIO::read(frag, in, false);
  for (const string& w : CifIO::takeWarnings()) warnings.push_back(w);
  if (!ok) err = CifIO::lastError();
  if (!ok && err.empty()) err = "No atoms could be read.";
  return ok;
}


bool polymer::buildCrystal(Fragment& cell, int na, int nb, int nc, Report& rep,
                           string& err)
{
  rep = Report();
  const int rep3[3] = {na, nb, nc};
  if (na < 1 || nb < 1 || nc < 1) {
    err = "The numbers of cells must be 1 or more.";
    return false;
  }
  if ((double)cell.numAtoms() * na * nb * nc > 100000) {
    err = "The crystal would have more than 100000 atoms.";
    return false;
  }
  Net n;
  if (!analyse(cell, n, err)) return false;
  describe(n, rep);

  // Each chain and molecule in one piece, its middle in the cell.
  vector<Shift> move(n.f.size());
  for (const Component& c : n.comps) {
    map<int, Shift> at;
    vector<Shift> closures;
    walk(n, c.cut >= 0 ? n.edges[c.cut].j : c.atoms[0], c.cut, at, closures);
    int home[3];
    for (int k = 0; k < 3; k++) {
      double mid = 0;
      for (const auto& p : at) mid += n.f[p.first].v[k] + p.second.s[k];
      home[k] = (int)floor(mid / at.size() + 1e-6);
    }
    for (const auto& p : at)
      for (int k = 0; k < 3; k++) move[p.first].s[k] = p.second.s[k] - home[k];
  }

  listHbonds(n, move, rep);

  TPerTab tpt;
  const int m = (int)n.f.size();
  vector<string> sym;
  vector<Vec> x;
  vector<pair<int, int> > bonds;
  double mass = 0;
  for (int u = 0; u < na; u++)
  for (int v = 0; v < nb; v++)
  for (int w = 0; w < nc; w++) {
    for (int i = 0; i < m; i++) {
      sym.push_back(n.sym[i]);
      x.push_back(n.place(i, add(move[i], Shift{{u, v, w}})));
      mass += tpt.atomicWeight(n.z[i]);
    }
    for (const Edge& e : n.edges) {
      const Shift s = add(add(add(e.s, move[e.i]), move[e.j], -1),
                          Shift{{u, v, w}});
      bool inside = true;
      for (int k = 0; k < 3; k++)
        if (s.s[k] < 0 || s.s[k] >= rep3[k]) inside = false;
      if (inside) {
        bonds.push_back(make_pair(((u*nb + v)*nc + w)*m + e.i,
                                  ((s.s[0]*nb + s.s[1])*nc + s.s[2])*m + e.j));
      } else {
        rep.crossMin = rep.crossing ? min(rep.crossMin, e.length) : e.length;
        rep.crossMax = max(rep.crossMax, e.length);
        rep.crossing++;
      }
    }
  }
  rep.chains = 0;
  for (const Component& c : n.comps) {
    if (c.rank != 1) continue;
    // Copies joined end to end are one chain; it passes through the
    // supercell as often as its period is a multiple of the supercell's.
    const int cells = na * nb * nc;
    Shift p = c.period;
    int len = 1;
    while (p.s[0]*len % na || p.s[1]*len % nb || p.s[2]*len % nc) len++;
    rep.chains += cells / len *
                  gcd(gcd(abs(p.s[0])*len / na, abs(p.s[1])*len / nb),
                      abs(p.s[2])*len / nc);
  }
  Vec big[3];
  for (int i = 0; i < 3; i++)
    for (int k = 0; k < 3; k++) big[i].v[k] = rep3[i] * n.a[i].v[k];
  rep.density = mass / volume(big) * 1.66053907;

  LatticeDef *lat = new LatticeDef(1., 1., 1., 90., 90., 90.);
  lat->assign(MPoint(big[0].v[0], big[0].v[1], big[0].v[2]),
              MPoint(big[1].v[0], big[1].v[1], big[1].v[2]),
              MPoint(big[2].v[0], big[2].v[1], big[2].v[2]));
  setAtoms(cell, sym, x, bonds, lat);
  return true;
}


bool polymer::cutOligomer(Fragment& cell, int count, Report& rep, string& err)
{
  rep = Report();
  if (count < 1 || (double)count * cell.numAtoms() > 100000) {
    err = "The number of repeat units must be 1 or more, and the chain at "
          "most 100000 atoms.";
    return false;
  }
  Net n;
  if (!analyse(cell, n, err)) return false;
  const Component *chain = 0;
  bool endless = false;
  for (const Component& c : n.comps) {
    if (c.rank == 1 && c.cut >= 0 && !chain) chain = &c;
    if (c.rank == 1) endless = true;
  }
  if (!chain) {
    if (endless) {
      err = "The chain has no single bond whose cut opens it (a ladder of "
            "rings), so no oligomer can be made.";
    } else {
      describe(n, rep);
      err = rep.warnings.empty() ? "There is no chain in this cell."
                                 : rep.warnings.back();
    }
    return false;
  }
  describe(n, rep);
  rep.hbond = 0;

  const Edge cut = n.edges[chain->cut];
  map<int, Shift> at;
  vector<Shift> closures;
  walk(n, cut.i, chain->cut, at, closures);
  const Shift step = add(add(at[cut.i], cut.s), at[cut.j], -1);
  auto unit = [&](int k) {
    Shift s;
    for (int l = 0; l < 3; l++) s.s[l] = k * step.s[l];
    return s;
  };

  const int m = (int)at.size();
  map<int, int> index;
  for (const auto& p : at) { const int k = (int)index.size(); index[p.first] = k; }
  vector<string> sym;
  vector<Vec> x;
  vector<pair<int, int> > bonds;
  for (int k = 0; k < count; k++) {
    for (const auto& p : at) {
      sym.push_back(n.sym[p.first]);
      x.push_back(n.place(p.first, add(p.second, unit(k))));
    }
    for (size_t e = 0; e < n.edges.size(); e++) {
      const Edge& b = n.edges[e];
      if ((int)e == chain->cut) {
        if (k + 1 < count)
          bonds.push_back(make_pair(k*m + index[cut.i], (k+1)*m + index[cut.j]));
      } else if (at.count(b.i)) {
        bonds.push_back(make_pair(k*m + index[b.i], k*m + index[b.j]));
      }
    }
  }
  auto cap = [&](int on, const Vec& towards, const string& el) {
    const Vec from = x[on];
    const double r = el == "O" ? 0.96 : el == "N" ? 1.01 : el == "C" ? 1.09
                   : 0.31 + TPerTab().covalentRadius(TPerTab().atomicNumber(el.c_str()));
    Vec d, h;
    for (int k = 0; k < 3; k++) d.v[k] = towards.v[k] - from.v[k];
    const double len = norm(d);
    for (int k = 0; k < 3; k++) h.v[k] = from.v[k] + d.v[k] * r / len;
    bonds.push_back(make_pair(on, (int)x.size()));
    sym.push_back("H");
    x.push_back(h);
  };
  cap(index[cut.j], n.place(cut.i, add(at[cut.i], unit(-1))), n.sym[cut.j]);
  cap((count-1)*m + index[cut.i], n.place(cut.j, add(at[cut.j], unit(count))),
      n.sym[cut.i]);
  rep.ends = n.sym[cut.j] + ", " + n.sym[cut.i];
  setAtoms(cell, sym, x, bonds, 0);
  cell.generateBondOrders();
  return true;
}
