#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "tdat/CifIO.H"
#include "tdat/CifOrder.H"
#include "tdat/CifWater.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/SymmetryOps.H"
#include "tdat/TAtm.H"
#include "tdat/TPerTab.H"
#include "tdat/PointGroup.H"
#include "util/Transformations.H"

using namespace std;

namespace {

string s_error;
vector<string> s_warnings;

struct Tok { string text; bool quoted; };

string lower(string s)
{
  for (size_t i = 0; i < s.size(); i++) s[i] = tolower((unsigned char)s[i]);
  return s;
}

// CIF tokens: bare words, 'quoted' and "quoted" (the closing quote is
// followed by white space), ;text fields; # starts a comment.
vector<Tok> tokenize(istream& in)
{
  vector<Tok> toks;
  string line;
  while (getline(in, line)) {
    if (!line.empty() && line[line.size()-1] == '\r') line.erase(line.size()-1);
    if (!line.empty() && line[0] == ';') {
      string text = line.substr(1);
      while (getline(in, line)) {
        if (!line.empty() && line[line.size()-1] == '\r')
          line.erase(line.size()-1);
        if (!line.empty() && line[0] == ';') break;
        text += "\n" + line;
      }
      toks.push_back({text, true});
      continue;
    }
    size_t i = 0, n = line.size();
    while (i < n) {
      if (isspace((unsigned char)line[i])) { i++; continue; }
      if (line[i] == '#') break;
      if (line[i] == '\'' || line[i] == '"') {
        char q = line[i];
        size_t j = i + 1;
        while (j < n && !(line[j] == q &&
               (j + 1 == n || isspace((unsigned char)line[j+1])))) j++;
        toks.push_back({line.substr(i + 1, j - i - 1), true});
        i = j + 1;
      } else {
        size_t j = i;
        while (j < n && !isspace((unsigned char)line[j])) j++;
        toks.push_back({line.substr(i, j - i), false});
        i = j;
      }
    }
  }
  return toks;
}

struct Loop { vector<string> tags; vector<string> cells; };

struct Block {
  string name;
  map<string, string> items;   // lower-case tag -> value
  vector<Loop> loops;
};

bool isTag(const Tok& t) { return !t.quoted && !t.text.empty() && t.text[0] == '_'; }
bool isKeyword(const Tok& t, const char *kw)
{
  return !t.quoted && lower(t.text).compare(0, strlen(kw), kw) == 0;
}

// Only the first data block is parsed; the count of the rest is returned.
bool parseFirstBlock(const vector<Tok>& toks, Block& blk, int& skipped)
{
  size_t i = 0, n = toks.size();
  skipped = 0;
  while (i < n && !isKeyword(toks[i], "data_")) i++;
  if (i == n) { s_error = "No data_ block found: this is not a CIF file."; return false; }
  blk.name = toks[i].text.substr(5);
  i++;
  bool inFirst = true;
  while (i < n) {
    const Tok& t = toks[i];
    if (isKeyword(t, "data_")) {
      if (inFirst) { inFirst = false; }
      skipped++;
      i++;
      continue;
    }
    if (!inFirst) { i++; continue; }
    if (!t.quoted && lower(t.text) == "loop_") {
      Loop lp;
      i++;
      while (i < n && isTag(toks[i])) lp.tags.push_back(lower(toks[i++].text));
      while (i < n && !isTag(toks[i]) && !isKeyword(toks[i], "data_") &&
             !(!toks[i].quoted && lower(toks[i].text) == "loop_"))
        lp.cells.push_back(toks[i++].text);
      if (lp.tags.empty() || lp.cells.size() % lp.tags.size() != 0) {
        s_error = "Malformed loop_ in the CIF file (the number of values is not a "
                  "multiple of the number of columns).";
        return false;
      }
      blk.loops.push_back(lp);
    } else if (isTag(t)) {
      if (i + 1 >= n || isTag(toks[i+1]) ) {
        s_error = "Malformed CIF: no value for " + t.text + ".";
        return false;
      }
      blk.items[lower(t.text)] = toks[i+1].text;
      i += 2;
    } else {
      s_error = "Malformed CIF: unexpected text '" + t.text + "'.";
      return false;
    }
  }
  return true;
}

// 5.4307(2) -> 5.4307; "?" and "." are missing.
bool number(string s, double& v)
{
  size_t p = s.find('(');
  if (p != string::npos) s.erase(p);
  if (s.empty() || s == "?" || s == ".") return false;
  char *end = 0;
  v = strtod(s.c_str(), &end);
  return end && *end == '\0';
}

// 0.3333, 0.66667, 0.6666 -> the third or sixth the file rounded (or cut off)
// to its digits: the difference is enough to hide symmetry from a plane-wave
// program.  A value with an uncertainty is refined and stays, and so do fewer
// than three digits, which say too little.
bool exactFraction(const string& s, double& v)
{
  const size_t dot = s.find('.');
  if (dot == string::npos ||
      s.find_first_not_of("0123456789", dot + 1) != string::npos) return false;
  const int digits = (int)(s.size() - dot - 1);
  if (digits < 3) return false;
  const long n = lround(v * 6);
  if (n % 3 == 0) return false;      // halves and whole numbers have no rounding
  const double unit = pow(10.0, -digits), off = n / 6.0 - v;
  const bool rounded = fabs(off) <= 0.5 * unit * (1 + 1e-6) + 1e-15;
  const bool cut = off * v > 0 && fabs(off) < unit;
  if (!rounded && !cut) return false;
  v = n / 6.0;
  return true;
}

struct SymOp { double r[3][3]; double t[3]; };

// "-x+1/2, y+1/2, -z", "x-y, x, z+1/3", "2/3+x"
bool parseSymOp(const string& text, SymOp& op)
{
  for (int a = 0; a < 3; a++) {
    op.t[a] = 0;
    for (int b = 0; b < 3; b++) op.r[a][b] = 0;
  }
  string s;
  for (size_t i = 0; i < text.size(); i++)
    if (!isspace((unsigned char)text[i])) s += tolower((unsigned char)text[i]);
  size_t pos = 0;
  for (int row = 0; row < 3; row++) {
    size_t end = s.find(',', pos);
    string comp = s.substr(pos, end == string::npos ? string::npos : end - pos);
    if ((row < 2 && end == string::npos) || comp.empty()) return false;
    pos = end + 1;
    size_t i = 0;
    while (i < comp.size()) {
      double sign = 1;
      if (comp[i] == '+') i++;
      else if (comp[i] == '-') { sign = -1; i++; }
      if (i >= comp.size()) return false;
      if (comp[i] == 'x' || comp[i] == 'y' || comp[i] == 'z') {
        op.r[row][comp[i] - 'x'] += sign;
        i++;
      } else if (isdigit((unsigned char)comp[i]) || comp[i] == '.') {
        size_t j = i;
        while (j < comp.size() && (isdigit((unsigned char)comp[j]) || comp[j] == '.')) j++;
        double v = atof(comp.substr(i, j - i).c_str());
        if (j < comp.size() && comp[j] == '/') {
          size_t k = j + 1;
          while (k < comp.size() && isdigit((unsigned char)comp[k])) k++;
          double d = atof(comp.substr(j + 1, k - j - 1).c_str());
          if (d == 0) return false;
          v /= d;
          j = k;
        }
        if (j < comp.size() && (comp[j] == 'x' || comp[j] == 'y' || comp[j] == 'z')) {
          op.r[row][comp[j] - 'x'] += sign * v;  // "2x"
          j++;
        } else {
          op.t[row] += sign * v;
        }
        i = j;
      } else {
        return false;
      }
    }
  }
  return true;
}

const Loop *findLoop(const Block& b, const string& tag)
{
  for (size_t i = 0; i < b.loops.size(); i++)
    if (find(b.loops[i].tags.begin(), b.loops[i].tags.end(), tag) != b.loops[i].tags.end())
      return &b.loops[i];
  return 0;
}

int col(const Loop& l, const string& tag)
{
  for (size_t i = 0; i < l.tags.size(); i++) if (l.tags[i] == tag) return (int)i;
  return -1;
}

// "Si4+", "O2-", "Co1", "OW" -> a symbol the periodic table knows, or "".
string element(const string& s)
{
  TPerTab pt;
  size_t i = 0;
  while (i < s.size() && !isalpha((unsigned char)s[i])) i++;
  if (i >= s.size()) return "";
  string one(1, toupper((unsigned char)s[i]));
  if (i + 1 < s.size() && isalpha((unsigned char)s[i+1])) {
    string two = one + string(1, tolower((unsigned char)s[i+1]));
    if (pt.atomicNumber(two) > 0) return two;
  }
  return pt.atomicNumber(one) > 0 ? one : "";
}

// "D", "D1+" -> true.  T is tritium only as a type symbol: T1 is the usual
// label of a tetrahedral site.
bool heavyHydrogen(const string& s, bool isType)
{
  return !s.empty() && (s[0] == 'D' || (isType && s[0] == 'T')) &&
         (s.size() == 1 || !isalpha((unsigned char)s[1]));
}

struct Site {
  string label, sym;
  double f[3];
  double occ;
  bool isotope;             // D or T, read as H
  string assembly, group;   // "" when the file gives none
  double charge = 0;        // formal, when hasCharge
  bool hasCharge = false;
  int row = 0;              // in the file's atom list, from 1: labels can repeat
  double fill = 1;          // occupancy of the position, all species together
  bool unsure = false;      // partly occupied or mixed, and nothing chosen
  bool chosen = false;      // of a disorder group that was chosen
  bool madeExact = false;   // a rounded third or sixth, see exactFraction
};

bool given(const string& s) { return !s.empty() && s != "." && s != "?"; }

string two(double v)
{
  char b[32];
  snprintf(b, sizeof b, "%.2f", v);
  return b;
}

// "disorder=A:2,B:1" -> {"disorder": "A:2,B:1"}
bool parseOptions(const string& text, map<string, string>& opts)
{
  istringstream is(text);
  string w;
  while (is >> w) {
    size_t eq = w.find('=');
    string key = w.substr(0, eq);
    if (eq == string::npos || (key != "disorder" && key != "arrangement" &&
                                key != "hydrogens")) {
      s_error = "Unknown CIF import option '" + w + "'.";
      return false;
    }
    opts[key] = w.substr(eq + 1);
  }
  return true;
}

vector<CifIO::Assembly> assembliesOf(const vector<Site>& sites)
{
  vector<CifIO::Assembly> out;
  for (size_t i = 0; i < sites.size(); i++) {
    if (sites[i].group.empty()) continue;
    size_t a = 0;
    while (a < out.size() && out[a].name != sites[i].assembly) a++;
    if (a == out.size()) { out.push_back(CifIO::Assembly()); out[a].name = sites[i].assembly; }
    vector<CifIO::Group>& g = out[a].groups;
    size_t k = 0;
    while (k < g.size() && g[k].id != sites[i].group) k++;
    if (k == g.size()) { g.push_back(CifIO::Group()); g[k].id = sites[i].group; }
    g[k].occupancy += sites[i].occ;     // the sum; the mean below
    g[k].labels.push_back(sites[i].label);
  }
  for (size_t a = 0; a < out.size(); a++) {
    vector<CifIO::Group>& g = out[a].groups;
    for (size_t k = 0; k < g.size(); k++) g[k].occupancy /= g[k].labels.size();
    for (size_t k = 1; k < g.size(); k++)
      if (g[k].occupancy > g[out[a].best].occupancy + 1e-6) out[a].best = k;
  }
  return out;
}

// Leaves one group per assembly.  The occupancies of the kept group are
// scaled to 1: the choice has settled them, so they are not partial any more.
bool keepOneGroup(vector<Site>& sites, const string& choice)
{
  vector<CifIO::Assembly> as = assembliesOf(sites);
  vector<size_t> pick(as.size());
  for (size_t a = 0; a < as.size(); a++) pick[a] = as[a].best;
  istringstream is(choice);
  string w;
  while (getline(is, w, ',')) {
    size_t colon = w.rfind(':');
    const bool named = colon != string::npos;
    string name = named ? w.substr(0, colon) : "";
    if (name == ".") name = "";
    const string id = named ? w.substr(colon + 1) : w;
    bool found = false;
    for (size_t a = 0; a < as.size(); a++) {
      if (named && as[a].name != name) continue;
      for (size_t k = 0; k < as[a].groups.size(); k++)
        if (as[a].groups[k].id == id) { pick[a] = k; found = true; }
    }
    if (!found) {
      s_error = "The CIF file has no disorder group '" + w + "'.";
      return false;
    }
  }
  vector<Site> kept;
  for (size_t i = 0; i < sites.size(); i++) {
    Site s = sites[i];
    if (!s.group.empty()) {
      size_t a = 0;
      while (as[a].name != s.assembly) a++;
      const CifIO::Group& g = as[a].groups[pick[a]];
      if (g.id != s.group) continue;
      if ((as[a].groups.size() > 1 || g.id[0] == '-') && g.occupancy > 0)
        s.occ = min(1.0, s.occ / g.occupancy);
    }
    kept.push_back(s);
  }
  for (size_t a = 0; a < as.size(); a++) {
    const vector<CifIO::Group>& g = as[a].groups;
    if (g.size() < 2) continue;
    string rest;
    for (size_t k = 0; k < g.size(); k++)
      if (k != pick[a])
        rest += (rest.empty() ? "" : ", ") + g[k].id + " (" + two(g[k].occupancy) + ")";
    s_warnings.push_back("Disorder" +
        (as[a].name.empty() ? string() : " assembly " + as[a].name) +
        ": kept group " + g[pick[a]].id + " (occupancy " +
        two(g[pick[a]].occupancy) + "), left out group " + rest + ".");
  }
  sites.swap(kept);
  return true;
}

string wrapName(const string& list, size_t max)
{
  return list.size() > max ? list.substr(0, max) + " ..." : list;
}

bool symbolCharge(const string& t, double& q);

// The rows of the atom_site loop.
bool readSites(const Block& blk, vector<Site>& sites)
{
  const Loop *al = findLoop(blk, "_atom_site_fract_x");
  if (!al) {
    s_error = "The CIF file has no _atom_site_fract_x/y/z columns (an atom_site "
              "loop with fractional coordinates).";
    return false;
  }
  int cl = col(*al, "_atom_site_label"), ct = col(*al, "_atom_site_type_symbol");
  int cx = col(*al, "_atom_site_fract_x"), cyy = col(*al, "_atom_site_fract_y");
  int cz = col(*al, "_atom_site_fract_z"), co = col(*al, "_atom_site_occupancy");
  int cg = col(*al, "_atom_site_disorder_group");
  int ca = col(*al, "_atom_site_disorder_assembly");
  if (cyy < 0 || cz < 0 || (cl < 0 && ct < 0)) {
    s_error = "The CIF atom_site loop lacks a label or one of fract_x/y/z.";
    return false;
  }
  size_t ncol = al->tags.size();
  // Oxidation numbers the file gives per type symbol.
  map<string, double> typed;
  if (const Loop *tl = findLoop(blk, "_atom_type_oxidation_number")) {
    int ts = col(*tl, "_atom_type_symbol"), to = col(*tl, "_atom_type_oxidation_number");
    for (size_t r = 0; ts >= 0 && r < tl->cells.size() / tl->tags.size(); r++) {
      double q;
      if (number(tl->cells[r * tl->tags.size() + to], q)) typed[tl->cells[r * tl->tags.size() + ts]] = q;
    }
  }
  for (size_t r = 0; r < al->cells.size() / ncol; r++) {
    const string *row = &al->cells[r * ncol];
    Site s;
    if (ct >= 0) {
      if (typed.count(row[ct])) { s.charge = typed[row[ct]]; s.hasCharge = true; }
      else s.hasCharge = symbolCharge(row[ct], s.charge);
    }
    s.label = cl >= 0 ? row[cl] : row[ct];
    s.sym = ct >= 0 ? element(row[ct]) : "";
    s.isotope = ct >= 0 ? heavyHydrogen(row[ct], true) : false;
    if (s.sym.empty() && !s.isotope) s.isotope = heavyHydrogen(s.label, false);
    if (s.isotope) s.sym = "H";
    if (s.sym.empty()) s.sym = element(s.label);
    if (s.sym.empty()) {
      s_error = "Cannot tell the element of atom '" + s.label + "' in the CIF file.";
      return false;
    }
    if (!number(row[cx], s.f[0]) || !number(row[cyy], s.f[1]) ||
        !number(row[cz], s.f[2])) {
      s_error = "Atom '" + s.label + "' has no fractional coordinates in the CIF file.";
      return false;
    }
    const int at[3] = {cx, cyy, cz};
    for (int k = 0; k < 3; k++)
      if (exactFraction(row[at[k]], s.f[k])) s.madeExact = true;
    s.row = (int)sites.size() + 1;
    s.occ = 1.0;
    if (co >= 0) number(row[co], s.occ);
    if (cg >= 0 && given(row[cg])) {
      s.group = row[cg];
      if (ca >= 0 && given(row[ca])) s.assembly = row[ca];
    }
    sites.push_back(s);
  }
  if (sites.empty()) { s_error = "The CIF atom_site loop has no atoms."; return false; }
  return true;
}

// The cell vectors (rows, Angstrom) from the six cell items.
bool readCell(const Block& blk, double v[3][3])
{
  double cell[6];
  static const char *ctags[6] = {"_cell_length_a", "_cell_length_b",
      "_cell_length_c", "_cell_angle_alpha", "_cell_angle_beta",
      "_cell_angle_gamma"};
  for (int i = 0; i < 6; i++) {
    map<string, string>::const_iterator it = blk.items.find(ctags[i]);
    if (it == blk.items.end() || !number(it->second, cell[i])) {
      s_error = string("The CIF file has no usable ") + ctags[i] +
                ", so there is no unit cell to build.";
      return false;
    }
  }
  const double rad = M_PI / 180.0;
  const double ca = cos(cell[3]*rad), cb = cos(cell[4]*rad);
  const double cg = cos(cell[5]*rad), sg = sin(cell[5]*rad);
  const double cy = (ca - cb*cg) / (sg == 0 ? 1e-12 : sg);
  const double cz2 = 1.0 - cb*cb - cy*cy;
  if (cell[0] <= 0 || cell[1] <= 0 || cell[2] <= 0 || sg <= 1e-6 || cz2 <= 0) {
    s_error = "The cell lengths and angles in the CIF file do not describe a cell.";
    return false;
  }
  const double w[3][3] = {{cell[0], 0.0, 0.0}, {cell[1]*cg, cell[1]*sg, 0.0},
                          {cell[2]*cb, cell[2]*cy, cell[2]*sqrt(cz2)}};
  for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) v[i][k] = w[i][k];
  return true;
}

// Symmetry operations: as listed, else from the space-group name (sgName).
bool readOps(const Block& blk, vector<SymOp>& ops, string& sgName)
{
  const char *optags[2] = {"_space_group_symop_operation_xyz",
                           "_symmetry_equiv_pos_as_xyz"};
  for (int t = 0; t < 2 && ops.empty(); t++) {
    const Loop *sl = findLoop(blk, optags[t]);
    if (!sl) {
      map<string, string>::const_iterator it = blk.items.find(optags[t]);
      SymOp op;
      if (it != blk.items.end() && parseSymOp(it->second, op)) ops.push_back(op);
      continue;
    }
    int c = col(*sl, optags[t]);
    size_t nc = sl->tags.size();
    for (size_t r = 0; r < sl->cells.size() / nc; r++) {
      SymOp op;
      if (!parseSymOp(sl->cells[r * nc + c], op)) {
        s_error = "Cannot read the symmetry operation '" + sl->cells[r * nc + c] +
                  "' in the CIF file.";
        return false;
      }
      ops.push_back(op);
    }
  }
  if (ops.empty()) {
    const char *ntags[2] = {"_space_group_name_h-m_alt", "_symmetry_space_group_name_h-m"};
    for (int t = 0; t < 2 && sgName.empty(); t++) {
      map<string, string>::const_iterator it = blk.items.find(ntags[t]);
      if (it != blk.items.end()) sgName = CifIO::tableName(it->second);
    }
    if (sgName.empty()) {
      s_error = "The CIF file lists no symmetry operations and no space-group name.";
      return false;
    }
    if (sgName == "P1") {
      SymOp id;
      for (int a = 0; a < 3; a++) { id.t[a] = 0; for (int b = 0; b < 3; b++) id.r[a][b] = a == b; }
      ops.push_back(id);
      sgName.clear();
    } else if (!PointGroup::isSpaceGroup(sgName)) {
      s_error = "The space group '" + sgName + "' of the CIF file is not in the "
                "space-group tables, and the file lists no symmetry operations.";
      return false;
    }
  }

  return true;
}

// "Na1+", "O2-", "Fe+3", "Cl-": the charge a type symbol carries.
bool symbolCharge(const string& t, double& q)
{
  size_t i = 0;
  while (i < t.size() && isalpha((unsigned char)t[i])) i++;
  string r = t.substr(i);
  if (r.empty()) return false;
  int sign = 0;
  string digits;
  for (size_t k = 0; k < r.size(); k++) {
    if (r[k] == '+' || r[k] == '-') { if (sign) return false; sign = r[k] == '+' ? 1 : -1; }
    else if (isdigit((unsigned char)r[k])) digits += r[k];
    else return false;
  }
  if (!sign) return false;
  q = sign * (digits.empty() ? 1 : atoi(digits.c_str()));
  return true;
}

double wrap1(double v)
{
  v -= floor(v);
  return v > 1.0 - 1.0e-8 ? 0.0 : v;
}

bool samePlace(const double* a, const double* b)
{
  for (int k = 0; k < 3; k++) {
    double d = a[k] - b[k];
    d -= floor(d + 0.5);
    if (fabs(d) > 2.0e-3) return false;
  }
  return true;
}

// What the ordering of partly occupied sites works on: the cell expanded by
// the symmetry operations (#595).  Sites of a disorder group are atoms of
// molecules, not a substitution, and stay as they are.
struct OrderPrep {
  CifOrder::Problem prob;
  vector<vector<Site> > proto;    // per mixed position, per species
  vector<Site> fixedSites;        // the unit cell without them
  string charges;                 // "Na +1, Cl -1" when ranked by charge
};

bool prepareOrder(const vector<Site>& sites, const vector<SymOp>& ops,
                  const double cv[3][3], OrderPrep& pr)
{
  struct Cluster { double f[3]; vector<Site> sp; double tot; };
  vector<Cluster> cl;
  vector<Site> plain;
  for (size_t i = 0; i < sites.size(); i++) {
    if (!sites[i].group.empty()) { plain.push_back(sites[i]); continue; }
    size_t c = 0;
    while (c < cl.size() && !samePlace(cl[c].f, sites[i].f)) c++;
    if (c == cl.size()) {
      Cluster n; for (int k = 0; k < 3; k++) n.f[k] = sites[i].f[k];
      n.tot = 0;
      cl.push_back(n);
    }
    size_t e = 0;
    while (e < cl[c].sp.size() && cl[c].sp[e].sym != sites[i].sym) e++;
    if (e == cl[c].sp.size()) cl[c].sp.push_back(sites[i]);
    else cl[c].sp[e].occ += sites[i].occ;
    cl[c].tot += sites[i].occ;
  }
  bool coulomb = true;
  vector<Site> fixedRep(plain);
  int orbit = 0;
  for (size_t c = 0; c < cl.size(); c++) {
    if (cl[c].sp.size() == 1 && cl[c].tot >= 0.99) { fixedRep.push_back(cl[c].sp[0]); continue; }
    vector<double> qs;
    for (size_t e = 0; e < cl[c].sp.size(); e++) {
      if (!cl[c].sp[e].hasCharge) coulomb = false;
      qs.push_back(cl[c].sp[e].charge);
    }
    if (cl[c].tot < 0.99) qs.push_back(0);
    for (size_t a = 0; a < qs.size(); a++)
      for (size_t b = a + 1; b < qs.size(); b++) if (qs[a] == qs[b]) coulomb = false;
    vector<vector<double> > img;
    for (size_t o = 0; o < ops.size(); o++) {
      double f[3];
      for (int a = 0; a < 3; a++) {
        double v = ops[o].t[a];
        for (int b = 0; b < 3; b++) v += ops[o].r[a][b] * cl[c].f[b];
        f[a] = wrap1(v);
      }
      bool dup = false;
      for (size_t k = 0; k < img.size() && !dup; k++) dup = samePlace(&img[k][0], f);
      if (dup) continue;
      img.push_back(vector<double>(f, f + 3));
      CifOrder::Mixed m;
      for (int a = 0; a < 3; a++) m.f[a] = f[a];
      m.orbit = orbit;
      for (size_t e = 0; e < cl[c].sp.size(); e++) {
        CifOrder::Species sp;
        sp.name = cl[c].sp[e].sym; sp.occ = cl[c].sp[e].occ; sp.charge = cl[c].sp[e].charge;
        m.sp.push_back(sp);
      }
      pr.prob.mixed.push_back(m);
      pr.proto.push_back(cl[c].sp);
    }
    orbit++;
  }
  if (pr.prob.mixed.empty()) return false;
  for (size_t i = 0; i < fixedRep.size(); i++) {
    if (!fixedRep[i].hasCharge) coulomb = false;
    for (size_t o = 0; o < ops.size(); o++) {
      Site g = fixedRep[i];
      for (int a = 0; a < 3; a++) {
        double v = ops[o].t[a];
        for (int b = 0; b < 3; b++) v += ops[o].r[a][b] * fixedRep[i].f[b];
        g.f[a] = wrap1(v);
      }
      bool dup = false;
      for (size_t k = 0; k < pr.fixedSites.size() && !dup; k++)
        dup = pr.fixedSites[k].sym == g.sym && samePlace(pr.fixedSites[k].f, g.f);
      if (!dup) pr.fixedSites.push_back(g);
    }
  }
  for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) pr.prob.cell[i][k] = cv[i][k];
  pr.prob.coulomb = coulomb;
  for (size_t i = 0; coulomb && i < pr.fixedSites.size(); i++) {
    CifOrder::Fixed f;
    for (int a = 0; a < 3; a++) f.f[a] = pr.fixedSites[i].f[a];
    f.q = pr.fixedSites[i].charge;
    pr.prob.fixed.push_back(f);
  }
  if (coulomb) {
    map<string, double> seen;
    for (size_t i = 0; i < sites.size(); i++) seen[sites[i].sym] = sites[i].charge;
    for (map<string, double>::iterator it = seen.begin(); it != seen.end(); ++it) {
      char b[48];
      snprintf(b, sizeof b, "%s %+g", it->first.c_str(), it->second);
      pr.charges += (pr.charges.empty() ? "" : ", ") + string(b);
    }
  }
  return true;
}

// Valence sum of an oxygen between water and hydroxide.
const double WATER = 0.65;
// What the last read() found, for bareOxygens().
CifIO::Choices s_found;

vector<CifWater::Atom> cellAtoms(const Fragment& frag)
{
  vector<CifWater::Atom> out;
  for (int i = 0; i < frag.numAtoms(); i++) {
    const TAtm *a = frag.atomRef(i);
    CifWater::Atom w;
    w.sym = a->atomicSymbol();
    w.label = a->siteLabel();
    for (int k = 0; k < 3; k++) w.x[k] = a->coordinates()[k];
    out.push_back(w);
  }
  return out;
}

void setSource(CifWater::Atom& a, const Site& s)
{
  a.label = s.label;
  a.source = s.row;
  a.occ = s.fill;
  a.unsure = s.unsure;
}

// The space-group helper returns bare positions.  Each oxygen, and each site
// that is not full, goes through it once more alone, to know its copies.
vector<CifWater::Atom> sourcesOf(const Fragment& frag, const vector<Site>& sites,
                                 const vector<bool>& keep, const double cv[3][3],
                                 const string& sgName)
{
  vector<CifWater::Atom> atoms = cellAtoms(frag);
  for (size_t i = 0; i < sites.size(); i++) {
    if (!keep[i] || (sites[i].sym != "O" && !sites[i].unsure)) continue;
    Fragment one;
    LatticeDef *lat = new LatticeDef(1., 1., 1., 90., 90., 90.);
    lat->assign(MPoint(cv[0][0], cv[0][1], cv[0][2]), MPoint(cv[1][0], cv[1][1], cv[1][2]),
                MPoint(cv[2][0], cv[2][1], cv[2][2]));
    one.setLattice(lat);
    double x[3];
    for (int k = 0; k < 3; k++)
      x[k] = sites[i].f[0]*cv[0][k] + sites[i].f[1]*cv[1][k] + sites[i].f[2]*cv[2][k];
    one.addAtom(new TAtm(sites[i].sym.c_str(), x), 0);
    one.pointGroup(sgName);
    SymmetryOps::generateLatticeFragment(one, 0.1);
    for (int j = 0; j < one.numAtoms(); j++)
      for (CifWater::Atom& a : atoms) {
        if (a.source || a.sym != sites[i].sym) continue;
        double d2 = 0;
        for (int k = 0; k < 3; k++) d2 += pow(one.atomRef(j)->coordinates()[k] - a.x[k], 2);
        if (d2 < 0.01) setSource(a, sites[i]);
      }
  }
  return atoms;
}

// "@3" for the copies of the site in row 3 of the file, "@3.1" and "@3.2" when
// they lie on both sides of the limit between water and hydroxide.
vector<string> siteIds(const vector<CifWater::Atom>& atoms, const vector<CifWater::Oxygen>& oxy)
{
  map<int, int> kinds;
  for (const CifWater::Oxygen& o : oxy)
    kinds[atoms[o.atom].source] |= o.valence < WATER ? 1 : 2;
  vector<string> id(atoms.size());
  for (const CifWater::Oxygen& o : oxy) {
    const int s = atoms[o.atom].source;
    id[o.atom] = "@" + to_string(s) + (kinds[s] < 3 ? "" : o.valence < WATER ? ".1" : ".2");
  }
  return id;
}

// Two groups at most, split where water ends and hydroxide begins.
vector<CifIO::Bare> groupBare(const vector<CifWater::Atom>& atoms,
                              const vector<CifWater::Oxygen>& oxy, const vector<string>& id)
{
  vector<CifIO::Bare> out;
  for (int k = 0; k < 2; k++) {
    CifIO::Bare b;
    for (const CifWater::Oxygen& o : oxy) {
      if ((o.valence < WATER ? 0 : 1) != k) continue;
      b.low = b.atoms ? min(b.low, o.valence) : o.valence;
      b.high = max(b.high, o.valence);
      b.atoms++;
      const string& l = atoms[o.atom].label;
      if (find(b.labels.begin(), b.labels.end(), l) == b.labels.end()) b.labels.push_back(l);
      if (find(b.ids.begin(), b.ids.end(), id[o.atom]) == b.ids.end()) b.ids.push_back(id[o.atom]);
    }
    if (b.atoms) out.push_back(b);
  }
  return out;
}

string bareName(const CifIO::Bare& b)
{
  string list;
  for (size_t i = 0; i < b.labels.size(); i++) list += (i ? ", " : "") + b.labels[i];
  return to_string(b.atoms) + (b.atoms == 1 ? " oxygen atom" : " oxygen atoms") +
         (list.empty() ? "" : " (" + wrapName(list, 100) + ")");
}

// One sentence for each reason not to offer hydrogens.
vector<string> doubtsOf(const vector<CifWater::Atom>& atoms, const vector<CifWater::Doubt>& doubt)
{
  static const char *why[3] = {
    "the oxygen or an atom next to it is partly occupied, or shares its position with "
    "another element. If the import offers an ordered cell, choose it.",
    "another oxygen atom lies within 2.2 \xC3\x85, so both cannot be there at once.",
    "ECCE has no bond-valence parameter for a metal next to it."};
  vector<string> out;
  for (int k = 0; k < 3; k++) {
    CifIO::Bare b;
    for (const CifWater::Doubt& d : doubt) {
      if (d.why != k) continue;
      b.atoms++;
      const string& l = atoms[d.atom].label;
      if (find(b.labels.begin(), b.labels.end(), l) == b.labels.end()) b.labels.push_back(l);
    }
    if (b.atoms) out.push_back("Hydrogens may be missing on " + bareName(b) +
                               ", but none are offered: " + why[k]);
  }
  return out;
}

// The sites a word of hydrogens= stands for: an id, or a label that fits only one.
bool siteNamed(const string& site, const vector<CifWater::Atom>& atoms,
               const vector<CifWater::Oxygen>& oxy, const vector<string>& id, string& found)
{
  for (int exact = 1; exact >= 0; exact--) {
    map<string, string> fits;
    for (const CifWater::Oxygen& o : oxy) {
      const string& l = atoms[o.atom].label;
      if (id[o.atom] == site || (exact ? l == site : lower(l) == lower(site)))
        fits.insert(make_pair(id[o.atom], l + ", valence " + two(o.valence)));
    }
    if (fits.size() == 1) { found = fits.begin()->first; return true; }
    if (fits.empty()) continue;
    string list;
    for (const pair<const string, string>& f : fits)
      list += (list.empty() ? "" : "; ") + f.first + " (" + f.second + ")";
    s_error = "Oxygen site '" + site + "' can mean several: " + list + ". Name one of these.";
    return false;
  }
  s_error = "No oxygen site '" + site + "' without hydrogens in this file.";
  for (const string& d : s_found.doubts) s_error += " " + d;
  return false;
}

// The hydrogens of option hydrogens=, and a warning for the oxygens without.
bool addWaterHydrogens(Fragment& frag, const double cv[3][3], const string& choice,
                       const vector<CifWater::Atom>& atoms)
{
  vector<CifWater::Doubt> doubt;
  const vector<CifWater::Oxygen> oxy = CifWater::bare(cv, atoms, &doubt);
  const vector<string> id = siteIds(atoms, oxy);
  s_found = CifIO::Choices();
  s_found.bare = groupBare(atoms, oxy, id);
  s_found.doubts = doubtsOf(atoms, doubt);
  map<string, int> want;                 // "" stands for every site
  istringstream is(choice);
  string w;
  while (getline(is, w, ',')) {
    const size_t c = w.rfind(':');
    const string site = c == string::npos ? "" : w.substr(0, c);
    const string kind = lower(c == string::npos ? w : w.substr(c + 1));
    if (kind != "h2o" && kind != "oh" && kind != "none") {
      s_error = "Hydrogens '" + w + "': give h2o, oh or none, or SITE:h2o.";
      return false;
    }
    string key;
    if (!site.empty() && !siteNamed(site, atoms, oxy, id, key)) return false;
    want[key] = kind == "h2o" ? 2 : kind == "oh" ? 1 : 0;
  }

  vector<int> count(atoms.size(), 0);
  vector<CifWater::Oxygen> left, water, hydroxide;
  for (const CifWater::Oxygen& o : oxy) {
    map<string, int>::const_iterator it = want.find(id[o.atom]);
    if (it == want.end()) it = want.find("");
    const int n = it == want.end() ? 0 : it->second;
    count[o.atom] = n;
    (n == 2 ? water : n == 1 ? hydroxide : left).push_back(o);
  }
  if (oxy.empty() && want.count("") && want[""] > 0)
    s_warnings.push_back("No hydrogens were added: no oxygen atom of this file lacks them.");
  vector<size_t> unplaced;
  if (!water.empty() || !hydroxide.empty()) {
    const vector<CifWater::Hydrogen> hs = CifWater::place(cv, atoms, count, unplaced);
    for (const CifWater::Hydrogen& h : hs) {
      double x[3] = {h.x[0], h.x[1], h.x[2]};
      TAtm *atom = new TAtm("H", x);
      atom->atomName("H");
      frag.addAtom(atom, 0);
    }
    for (int k = 0; k < 2; k++) {
      const vector<CifWater::Oxygen>& set = k ? hydroxide : water;
      for (const CifIO::Bare& b : groupBare(atoms, set, id))
        s_warnings.push_back("Hydrogens added to make " +
            string(k ? "hydroxide" : "water") + " of " + bareName(b) + ".");
    }
    s_warnings.push_back("The added hydrogens (" + to_string(hs.size()) + ") point to the "
        "nearest hydrogen-bond acceptors. They are a starting geometry, and they can "
        "lower the symmetry of the crystal: optimise their positions first.");
    if (!unplaced.empty())
      s_warnings.push_back(to_string(unplaced.size()) + " of these oxygen atoms got no "
          "hydrogens: there was no place at least 1.5 \xC3\x85 from all other atoms.");
  }
  for (const string& d : s_found.doubts) s_warnings.push_back(d);
  for (const CifIO::Bare& b : groupBare(atoms, left, id))
    s_warnings.push_back(bareName(b) + (b.atoms == 1 ? " has" : " have") +
        " no hydrogen and no bond to a non-metal; the metals give a valence of " + two(b.low) +
        (b.high - b.low < 0.005 ? "" : " to " + two(b.high)) + " (water is near 0 to 0.5, "
        "hydroxide near 1). No hydrogens were added: import the file again and choose "
        "water or hydroxide to add them.");
  return true;
}

// "2 x 1 x 1 cell, arrangement 1, +0.12 eV (4 equivalent)"
string describe(const CifOrder::Result& r, bool coulomb, size_t k)
{
  char b[160];
  const CifOrder::Arrangement& a = r.best[k];
  snprintf(b, sizeof b, "%d x %d x %d cell, arrangement %d, %+.2f%s (%d %s)", r.n[0], r.n[1],
           r.n[2], (int)k + 1, a.energy - r.best[0].energy, coulomb ? " eV" : "", a.count,
           r.exact ? "equivalent" : "found");
  return b;
}

}  // namespace

const string& CifIO::lastError() { return s_error; }

vector<string> CifIO::takeWarnings()
{
  vector<string> w;
  w.swap(s_warnings);
  return w;
}

string CifIO::tableName(const string& hm)
{
  vector<string> w;
  istringstream is(hm);
  string t, out;
  while (is >> t) w.push_back(t);
  for (size_t i = 0; i < w.size(); i++) {
    t = w[i];
    // 21 31 32 41 42 43 61..65: screw axes, spelled N_k in the tables.
    if (t[0] == ':') break;   // ":H" / ":R" cell-choice suffix
    {
      string res;
      for (size_t j = 0; j < t.size(); j++) {
        res += t[j];
        if (isdigit((unsigned char)t[j]) && j + 1 < t.size() &&
            isdigit((unsigned char)t[j+1]) && t[j+1] < t[j] && t[j] >= '2' &&
            (j == 0 || !isdigit((unsigned char)t[j-1]))) {
          res += '_';
        }
      }
      t = res;
    }
    out += t;
  }
  return out;
}

bool CifIO::choices(istream& in, Choices& out)
{
  s_error.clear();
  out = Choices();
  const string text((istreambuf_iterator<char>(in)), istreambuf_iterator<char>());
  istringstream first(text), again(text);
  Block blk;
  int skipped = 0;
  vector<Site> sites;
  if (!parseFirstBlock(tokenize(first), blk, skipped) || !readSites(blk, sites))
    return false;
  // For the cell as the defaults build it; read() reports an error to the user.
  bareOxygens(again, "", out);
  s_error.clear();
  out.assemblies = assembliesOf(sites);
  // Partly occupied sites of a file that lists its operations.
  double cv[3][3];
  vector<SymOp> ops;
  string sgName;
  OrderPrep pr;
  if (!readCell(blk, cv) || !readOps(blk, ops, sgName)) {
    s_error.clear();              // read() reports it
  } else if (!sgName.empty()) {
    out.orderNote = "The file gives only a space-group name, so the partly occupied sites cannot be ordered.";
  } else if (prepareOrder(sites, ops, cv, pr)) {
    CifOrder::Result res;
    if (!CifOrder::run(pr.prob, res)) out.orderNote = res.message;
    else {
      for (size_t k = 0; k < res.best.size(); k++)
        out.orderings.push_back(describe(res, pr.prob.coulomb, k));
      out.orderNote = pr.prob.coulomb ? "Ranked by point charges (" + pr.charges + ")."
          : "The charges are not known for every species: like species are spread evenly.";
    }
  }
  return true;
}

bool CifIO::bareOxygens(istream& in, const string& options, Choices& out)
{
  Fragment frag;
  s_found = Choices();
  const bool ok = read(frag, in, false, options);
  out.bare = s_found.bare;
  out.doubts = s_found.doubts;
  s_warnings.clear();
  return ok;
}

bool CifIO::read(Fragment& frag, istream& in, bool genBonds,
                 const string& options)
{
  s_error.clear();
  s_warnings.clear();
  map<string, string> opts;
  if (!parseOptions(options, opts)) return false;
  Block blk;
  int skipped = 0;
  if (!parseFirstBlock(tokenize(in), blk, skipped)) return false;
  if (skipped > 0)
    s_warnings.push_back("The CIF file has " + to_string(skipped + 1) +
        " data blocks; only the first ('" + blk.name + "') was read.");

  double cv[3][3];
  if (!readCell(blk, cv)) return false;

  vector<Site> sites;
  if (!readSites(blk, sites)) return false;
  for (const Assembly& as : assembliesOf(sites))
    for (Site& s : sites)
      if (as.groups.size() > 1 && !s.group.empty() && s.assembly == as.name) s.chosen = true;
  if (!keepOneGroup(sites, opts["disorder"])) return false;

  string exact;
  for (size_t i = 0; i < sites.size(); i++)
    if (sites[i].madeExact) exact += (exact.empty() ? "" : ", ") + sites[i].label;
  if (!exact.empty())
    s_warnings.push_back("Rounded positions such as 0.3333 were set to the exact "
        "fraction (1/3, 2/3, 1/6 or 5/6), so that the symmetry is kept: " +
        wrapName(exact, 100) + ".");

  // The atoms have no isotope that a calculation would see, so D is H.
  string heavy;
  int numHeavy = 0;
  for (size_t i = 0; i < sites.size(); i++)
    if (sites[i].isotope) {
      heavy += (numHeavy++ ? ", " : "") + sites[i].label;
    }
  if (numHeavy > 0)
    s_warnings.push_back("Deuterium or tritium was read as hydrogen (" +
        wrapName(heavy, 100) + "). Isotopes are not kept: frequencies and "
        "dynamics use the mass of ordinary hydrogen unless you set another in "
        "the calculation.");

  vector<SymOp> ops;
  string sgName;
  if (!readOps(blk, ops, sgName)) return false;
  const string arr = opts["arrangement"];
  const int pick = arr.empty() ? 0 : atoi(arr.c_str());
  if (pick > 0 && !sgName.empty()) {
    s_warnings.push_back("The file gives only a space-group name, so the partly "
        "occupied sites cannot be ordered: kept the majority species.");
  } else if (pick > 0) {
    OrderPrep pr;
    CifOrder::Result res;
    if (!prepareOrder(sites, ops, cv, pr)) {
      s_warnings.push_back("The file has no partly occupied site to order.");
    } else if (!CifOrder::run(pr.prob, res)) {
      s_warnings.push_back(res.message + " Kept the majority species.");
    } else if (pick > (int)res.best.size()) {
      s_warnings.push_back("Arrangement " + to_string(pick) + " does not exist; there are " +
          to_string(res.best.size()) + ". Kept the majority species.");
    } else {
      const CifOrder::Arrangement& a = res.best[pick - 1];
      vector<Site> out;
      for (size_t i = 0; i < res.pos.size(); i++) {
        const vector<Site>& pro = pr.proto[res.pos[i].src];
        if (a.species[i] >= (int)pro.size()) continue;       // a vacancy
        Site g = pro[a.species[i]];
        for (int k = 0; k < 3; k++) g.f[k] = res.pos[i].f[k];
        g.occ = 1;
        out.push_back(g);
      }
      for (int x = 0; x < res.n[0]; x++) for (int y = 0; y < res.n[1]; y++)
        for (int z = 0; z < res.n[2]; z++)
          for (size_t i = 0; i < pr.fixedSites.size(); i++) {
            Site g = pr.fixedSites[i];
            g.f[0] = (g.f[0] + x) / res.n[0];
            g.f[1] = (g.f[1] + y) / res.n[1];
            g.f[2] = (g.f[2] + z) / res.n[2];
            g.group.clear();
            out.push_back(g);
          }
      sites = out;
      for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) cv[i][k] *= res.n[i];
      ops.clear();
      SymOp id;
      for (int a2 = 0; a2 < 3; a2++) { id.t[a2] = 0; for (int b = 0; b < 3; b++) id.r[a2][b] = a2 == b; }
      ops.push_back(id);
      s_warnings.push_back("Partly occupied sites ordered: " + describe(res, pr.prob.coulomb, pick - 1) +
          (pr.prob.coulomb ? ", ranked by point charges (" + pr.charges + ")."
                           : ", like species spread evenly (charges not known for every species)."));
    }
  }
  // One element listed twice on a position (H and D, Fe2+ and Fe3+) fills it
  // with the sum of the occupancies.
  for (size_t i = 0; i < sites.size(); i++)
    for (size_t j = i + 1; j < sites.size(); ) {
      double d = 0;
      for (int k = 0; k < 3; k++) d += fabs(sites[i].f[k] - sites[j].f[k]);
      if (d < 1.0e-3 && sites[i].sym == sites[j].sym) {
        sites[i].occ = min(1.0, sites[i].occ + sites[j].occ);
        sites.erase(sites.begin() + j);
      } else {
        j++;
      }
    }

  // Partial occupancy: of the entries on one position keep the largest.
  vector<bool> keep(sites.size(), true);
  string partial;
  for (size_t i = 0; i < sites.size(); i++) {
    if (!keep[i]) continue;
    size_t best = i;
    bool shared = false;
    double fill = sites[i].occ;
    for (size_t j = i + 1; j < sites.size(); j++) {
      double d = 0;
      for (int k = 0; k < 3; k++) d += fabs(sites[i].f[k] - sites[j].f[k]);
      if (d < 1.0e-3) {
        shared = true;
        fill += sites[j].occ;
        if (sites[j].occ > sites[best].occ) { keep[best] = false; best = j; }
        else keep[j] = false;
      }
    }
    sites[best].fill = sites[best].chosen ? 1 : min(1.0, fill);
    sites[best].unsure = shared || sites[best].fill < 0.99;
    if (shared || sites[i].occ < 0.999) {
      if (!partial.empty()) partial += ", ";
      char b[64];
      snprintf(b, sizeof b, "%s (%.2f)", sites[best].label.c_str(), sites[best].occ);
      partial += b;
    }
  }
  if (!partial.empty())
    s_warnings.push_back("Partially occupied sites: kept the majority species "
        "on " + wrapName(partial, 200) + "; the Atom Table shows the occupancy.");


  const MPoint va(cv[0][0], cv[0][1], cv[0][2]), vb(cv[1][0], cv[1][1], cv[1][2]),
               vc(cv[2][0], cv[2][1], cv[2][2]);
  frag.clear();
  LatticeDef *lat = new LatticeDef(1., 1., 1., 90., 90., 90.);
  lat->assign(va, vb, vc);
  frag.setLattice(lat);

  // Cartesian from fractional with the cell vectors as rows.
  struct Cart {
    static void xyz(const double *f, MPoint a, MPoint b,
                    MPoint c, double *x) {
      x[0] = f[0]*a.x() + f[1]*b.x() + f[2]*c.x();
      x[1] = f[0]*a.y() + f[1]*b.y() + f[2]*c.y();
      x[2] = f[0]*a.z() + f[1]*b.z() + f[2]*c.z();
    }
  };

  vector<CifWater::Atom> waters;       // the atoms of frag, with their sites
  if (!sgName.empty()) {
    // The tables work on the asymmetric unit in the fragment.
    for (size_t i = 0; i < sites.size(); i++) {
      if (!keep[i]) continue;
      double x[3];
      Cart::xyz(sites[i].f, va, vb, vc, x);
      frag.addAtom(new TAtm(sites[i].sym.c_str(), x), 0);
    }
    try {
      frag.pointGroup(sgName);
      SymmetryOps::generateLatticeFragment(frag, 0.1);
    } catch (...) {
      s_error = "Could not generate the unit cell from space group " + sgName +
                " (the symmetry helper failed).";
      return false;
    }
    frag.pointGroup("C1");
    waters = sourcesOf(frag, sites, keep, cv, sgName);
  } else {
    // A negative group (SHELX PART -n) is disordered about a symmetry element:
    // its images overlap, and only one orientation is there at a time.  An
    // image is placed as a whole, and only clear of those already placed.
    vector<vector<bool> > skip(sites.size(), vector<bool>(ops.size(), false));
    map<string, vector<size_t> > about;
    for (size_t i = 0; i < sites.size(); i++)
      if (keep[i] && !sites[i].group.empty() && sites[i].group[0] == '-')
        about[sites[i].assembly + ":" + sites[i].group].push_back(i);
    for (map<string, vector<size_t> >::iterator m = about.begin(); m != about.end(); ++m) {
      const vector<size_t>& mem = m->second;
      vector<vector<double> > placed;
      bool left = false;
      for (size_t o = 0; o < ops.size(); o++) {
        vector<vector<double> > img;
        bool clash = false;
        for (size_t k = 0; k < mem.size(); k++) {
          vector<double> f(3);
          for (int a = 0; a < 3; a++) {
            f[a] = ops[o].t[a];
            for (int b = 0; b < 3; b++) f[a] += ops[o].r[a][b] * sites[mem[k]].f[b];
          }
          for (size_t p = 0; p < placed.size() && !clash; p++) {
            double d[3], x[3];
            for (int a = 0; a < 3; a++) {
              d[a] = f[a] - placed[p][a];
              d[a] -= floor(d[a] + 0.5);
            }
            Cart::xyz(d, va, vb, vc, x);
            clash = sqrt(x[0]*x[0] + x[1]*x[1] + x[2]*x[2]) < 1.6;
          }
          img.push_back(f);
        }
        if (clash) {
          for (size_t k = 0; k < mem.size(); k++) skip[mem[k]][o] = true;
          left = true;
        } else {
          placed.insert(placed.end(), img.begin(), img.end());
        }
      }
      if (left) for (size_t k = 0; k < mem.size(); k++) {
        sites[mem[k]].fill = 1;
        sites[mem[k]].unsure = false;
      }
      if (left)
        s_warnings.push_back("Disorder group " + sites[mem[0]].group +
            " lies about a symmetry element: one orientation was kept of the "
            "overlapping images.");
    }
    vector<Site> out;
    for (size_t i = 0; i < sites.size(); i++) {
      if (!keep[i]) continue;
      for (size_t o = 0; o < ops.size(); o++) {
        if (skip[i][o]) continue;
        Site g = sites[i];
        for (int a = 0; a < 3; a++) {
          double v = ops[o].t[a];
          for (int b = 0; b < 3; b++) v += ops[o].r[a][b] * sites[i].f[b];
          v -= floor(v);
          if (v > 1.0 - 1.0e-8) v = 0.0;
          g.f[a] = v;
        }
        bool dup = false;
        for (size_t k = 0; k < out.size() && !dup; k++) {
          if (out[k].sym != g.sym) continue;
          double d[3];
          for (int a = 0; a < 3; a++) {
            d[a] = g.f[a] - out[k].f[a];
            d[a] -= floor(d[a] + 0.5);
          }
          double x[3];
          Cart::xyz(d, va, vb, vc, x);
          dup = sqrt(x[0]*x[0] + x[1]*x[1] + x[2]*x[2]) < 0.1;
        }
        if (!dup) out.push_back(g);
      }
    }
    for (size_t i = 0; i < out.size(); i++) {
      double x[3];
      Cart::xyz(out[i].f, va, vb, vc, x);
      TAtm *atom = new TAtm(out[i].sym.c_str(), x);
      atom->atomName(out[i].label.c_str());
      atom->siteLabel(out[i].label);
      // 0 means "none given" in a TAtm; a full site stays so.
      if (out[i].occ < 0.999) atom->occupancy((float)out[i].occ);
      frag.addAtom(atom, 0);
    }
    waters = cellAtoms(frag);
    for (size_t i = 0; i < out.size(); i++) setSource(waters[i], out[i]);
  }
  if (!addWaterHydrogens(frag, cv, opts["hydrogens"], waters)) return false;
  if (genBonds && sgName.empty()) {
    frag.addCovalentBonds(true);
    frag.setEnvIndices();
  }
  for (const string& w : CifWater::checkBonds(cv, cellAtoms(frag))) s_warnings.push_back(w);

  bool hasH = false, hasON = false;
  for (int i = 0; i < frag.numAtoms(); i++) {
    string e = frag.atomRef(i)->atomicSymbol();
    if (e == "H" || e == "D") hasH = true;
    if (e == "O" || e == "N") hasON = true;
  }
  if (!hasH && hasON)
    s_warnings.push_back("The structure has no hydrogen atoms although it contains "
        "O or N; hydrogens are often missing from mineral CIF files.");
  return frag.numAtoms() > 0;
}

bool CifIO::write(Fragment& frag, ostream& out)
{
  s_error.clear();
  LatticeDef *lat = frag.getLattice();
  if (!lat) {
    s_error = "The structure has no unit cell; a CIF file needs one. "
              "Define a cell in the Periodic Builder first.";
    return false;
  }
  double a, b, c, al, be, ga;
  lat->getLattice(a, b, c, al, be, ga);
  vector<MPoint> *v = lat->toVectors();
  MPoint A = (*v)[0], B = (*v)[1], C = (*v)[2];
  delete v;
  double vol = A.dotProduct(B.crossProduct1(C));
  MPoint ra = B.crossProduct1(C), rb = C.crossProduct1(A), rc = A.crossProduct1(B);

  string name = frag.name();
  for (size_t i = 0; i < name.size(); i++)
    if (isspace((unsigned char)name[i])) name[i] = '_';
  if (name.empty()) name = "ecce";
  char buf[200];
  out << "data_" << name << "\n";
  out << "_audit_creation_method 'ECCE Builder'\n";
  snprintf(buf, sizeof buf, "_cell_length_a %.6f\n_cell_length_b %.6f\n"
           "_cell_length_c %.6f\n_cell_angle_alpha %.6f\n_cell_angle_beta %.6f\n"
           "_cell_angle_gamma %.6f\n", a, b, c, al, be, ga);
  out << buf;
  out << "_symmetry_space_group_name_H-M 'P 1'\n_symmetry_Int_Tables_number 1\n"
         "loop_\n_symmetry_equiv_pos_as_xyz\n'x, y, z'\n";
  out << "loop_\n_atom_site_label\n_atom_site_type_symbol\n_atom_site_fract_x\n"
         "_atom_site_fract_y\n_atom_site_fract_z\n_atom_site_occupancy\n";
  map<string, int> count;
  for (int i = 0; i < frag.numAtoms(); i++) {
    TAtm *at = frag.atomRef(i);
    string sym = at->atomicSymbol();
    if (sym == "Nub" || sym == "X") continue;
    const double *x = at->coordinates();
    // Coordinates are relative to the origin, as the readers and
    // dumpLatticeFrag (convertToFractionalCoords(true)) take them.
    MPoint d(x[0], x[1], x[2]);
    double f[3] = {d.dotProduct(ra) / vol, d.dotProduct(rb) / vol,
                   d.dotProduct(rc) / vol};
    snprintf(buf, sizeof buf, "%s%d %s %.8f %.8f %.8f %g\n", sym.c_str(),
             ++count[sym], sym.c_str(), f[0], f[1], f[2], at->occupancy());
    out << buf;
  }
  return out.good();
}
