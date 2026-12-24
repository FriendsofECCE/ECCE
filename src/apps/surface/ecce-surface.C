// ecce-surface: solvent-accessible and solvent-excluded area and volume (#1332).
// Reads structure files and calculation folders; see usage().
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "tdat/Fragment.H"
#include "tdat/LengthUnit.H"
#include "tdat/LigandSelect.H"
#include "tdat/Residue.H"
#include "tdat/SurfaceArea.H"
#include "tdat/TAtm.H"
#include "tdat/TPerTab.H"

using namespace std;

namespace {

struct Options {
  SurfaceArea::RadiusSet set = SurfaceArea::ECCE;
  double probe = 1.4, spacing = 0;
  int points = 960;
  bool keepWater = false, perAtom = false, perResidue = false, sasOnly = false, json = false;
  string select;
};

struct Structure {
  vector<int> z, number;               // number: 1-based place in the file
  vector<double> xyz, radius;
  vector<string> residue;
  vector<bool> polar;
  map<string, pair<double, bool>> used;    // element: radius, guessed
  int waters = 0, dummies = 0;
};

int usage()
{
  cerr << "usage: ecce-surface FILE|CALCULATION... [--radii ecce|bondi] [--probe A]\n"
          "         [--points N] [--spacing A] [--select 1-12,15] [--keep-water]\n"
          "         [--atoms] [--residues] [--sas-only] [--json]\n"
          "Files: .pdb .ent .cif .xyz .mvm .car .gro. A calculation folder gives its last geometry.\n";
  return 2;
}

bool number(const char *text, double& value)
{
  char *end = 0;
  value = strtod(text, &end);
  return end != text && !*end && std::isfinite(value);
}

string slurp(const string& path)
{
  ifstream in(path, ios::binary);
  stringstream s;
  s << in.rdbuf();
  return s.str();
}

/// The last frame of Props/GEOMTRACE over the atoms of the start structure.
void lastGeometry(const string& folder, Fragment& frag)
{
  const string text = slurp(folder + "/Props/GEOMTRACE");
  if (text.empty()) return;            // not run yet: the structure as set up
  size_t open = text.rfind("<step"), close = string::npos;
  if (open == string::npos) open = text.rfind("<matrix");
  if (open != string::npos) open = text.find('>', open);
  if (open != string::npos) close = text.find('<', open);
  if (close == string::npos) throw runtime_error("its geometry trace cannot be read");
  istringstream in(text.substr(open + 1, close - open - 1));
  vector<double> v;
  for (double x; in >> x;) v.push_back(x);
  if (v.size() != 3 * frag.numAtoms())
    throw runtime_error("its geometry trace has another number of atoms than its structure");
  const size_t unit = text.find(" units=\"");
  string units;
  if (unit < open) units = text.substr(unit + 8, text.find('"', unit + 8) - unit - 8);
  const double f = angstromPer(units);
  if (f == 0) throw runtime_error("its geometry trace is in an unknown unit (" + units + ")");
  for (double& x : v) x *= f;
  for (size_t a = 0; a < frag.numAtoms(); a++)
    frag.atomRef((int)a)->coordinates(v[3 * a], v[3 * a + 1], v[3 * a + 2]);
}

void readFragment(string path, Fragment& frag)
{
  struct stat st;
  if (stat(path.c_str(), &st) != 0) throw runtime_error("no such file or folder");
  const bool folder = S_ISDIR(st.st_mode);
  const string file = folder ? path + "/Parameters/chemsys.mvm" : path;
  string ext = file.substr(file.rfind('.') + 1);
  transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
  ifstream in(file);
  bool ok = false;
  if (!in) throw runtime_error(folder ? "not a calculation with a structure" : "cannot be opened");
  if (ext == "pdb" || ext == "ent") ok = frag.restorePDB(in, 1.0, false, 1, " ", true, false, " ", false);
  else if (ext == "cif") ok = frag.restoreCIF(in, false);
  else if (ext == "xyz") ok = frag.restoreXYZ(in, 1.0, false);
  else if (ext == "mvm") ok = frag.restoreMVM(in, 1.0, false);
  else if (ext == "car") ok = frag.restoreCAR(in, 1.0, false);
  else if (ext == "gro") ok = frag.restoreGRO(in, false);
  else throw runtime_error("unknown kind of file");
  if (!ok || !frag.numAtoms()) throw runtime_error("no structure could be read");
  if (folder) lastGeometry(path, frag);
}

Structure read(const string& path, const Options& o)
{
  Fragment frag;
  readFragment(path, frag);
  Structure s;
  TPerTab table;
  unique_ptr<vector<TAtm*>> all(frag.atoms());
  for (size_t i = 0; i < all->size(); i++) {
    TAtm *t = (*all)[i];
    const int z = t->atomicNumber();
    if (z <= 0) { s.dummies++; continue; }
    string res;
    if (Residue *r = t->getResidue()) {
      string name = r->name();
      name.erase(remove(name.begin(), name.end(), ' '), name.end());
      if (!o.keepWater && LigandSelect::residueClass(r->name()) == LigandSelect::RES_WATER) {
        s.waters++;
        continue;
      }
      if (!name.empty()) {
        res = name + to_string(r->number());
        if (r->chain() > ' ') res = string(1, r->chain()) + ":" + res;
      }
    }
    const SurfaceArea::Radius rad = SurfaceArea::radius(z, o.set);
    s.used[table.atomicSymbol(z)] = {rad.value, rad.guessed};
    s.z.push_back(z);
    s.number.push_back((int)i + 1);
    s.radius.push_back(rad.value);
    s.residue.push_back(res);
    const double *x = t->coordinates();
    s.xyz.insert(s.xyz.end(), x, x + 3);
  }
  if (s.z.empty()) throw runtime_error("no atoms are left to calculate a surface for");
  s.polar = SurfaceArea::polarAtoms(s.z, s.xyz);
  return s;
}

/// "1-12,15" against the numbering of the file.
vector<bool> chosen(const string& list, const Structure& s)
{
  vector<bool> in(s.z.size());
  stringstream parts(list);
  bool any = false;
  for (string part; getline(parts, part, ',');) {
    int from = 0, to = 0;
    char extra;
    const int n = sscanf(part.c_str(), "%d-%d%c", &from, &to, &extra);
    if (n == 1 && part.find_first_not_of("0123456789") == string::npos) to = from;
    else if (n != 2) throw runtime_error("--select takes atom numbers, as in 1-12,15");
    for (size_t a = 0; a < in.size(); a++)
      if (s.number[a] >= from && s.number[a] <= to) in[a] = any = true;
  }
  if (!any) throw runtime_error("--select names no atom of the structure");
  return in;
}

string jsonString(const string& s)
{
  string q = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') (q += '\\') += c;
    else if ((unsigned char)c < 32) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); q += b; }
    else q += c;
  }
  return q + "\"";
}

string fixed(double v, int digits) { char b[40]; snprintf(b, sizeof b, "%.*f", digits, v); return b; }

string perElement(const Structure& s, const SurfaceArea::Areas& a, bool json)
{
  TPerTab table;
  map<string, double> sum;
  for (size_t i = 0; i < s.z.size(); i++) sum[table.atomicSymbol(s.z[i])] += a.atom[i];
  string out;
  for (const auto& e : sum)
    out += json ? (out.empty() ? "" : ", ") + jsonString(e.first) + ": " + fixed(e.second, 3)
                : "  " + e.first + " " + fixed(e.second, 2);
  return out;
}

void report(const string& path, const Options& o, bool first)
{
  const Structure s = read(path, o);
  const SurfaceArea::Areas sas = SurfaceArea::accessible(s.xyz, s.radius, o.probe, o.points);
  SurfaceArea::Areas ses;
  const double spacing = o.spacing > 0 ? o.spacing : MolSurface::fittingSpacing(s.xyz, s.radius, o.probe);
  if (!o.sasOnly) ses = SurfaceArea::excluded(s.xyz, s.radius, o.probe, spacing);
  double inside = 0, alone = 0;
  if (!o.select.empty()) {
    const vector<bool> in = chosen(o.select, s);
    inside = sas.of(in);
    vector<double> xyz, radius;
    for (size_t a = 0; a < in.size(); a++) if (in[a]) {
      xyz.insert(xyz.end(), &s.xyz[3 * a], &s.xyz[3 * a] + 3);
      radius.push_back(s.radius[a]);
    }
    alone = SurfaceArea::accessible(xyz, radius, o.probe, o.points).area;
  }
  // Residues in the order of the file.
  vector<pair<string, double>> residues;
  if (o.perResidue)
    for (size_t a = 0; a < s.z.size(); a++) {
      if (residues.empty() || residues.back().first != s.residue[a]) residues.push_back({s.residue[a], 0});
      residues.back().second += sas.atom[a];
    }
  TPerTab table;
  string radii, guessed;
  for (const auto& e : s.used) {
    if (o.json) radii += (radii.empty() ? "" : ", ") + jsonString(e.first) + ": " + fixed(e.second.first, 3);
    else radii += " " + e.first + " " + fixed(e.second.first, 2);
    if (e.second.second)
      guessed += o.json ? (guessed.empty() ? "" : ", ") + jsonString(e.first) : " " + e.first;
  }
  if (o.json) {
    printf("%s\n  {\"path\": %s, \"atoms\": %d, \"radii_set\": \"%s\", \"radii\": {%s}, \"radii_guessed\": [%s],\n"
           "   \"probe\": %.3f, \"points\": %d, \"waters_left_out\": %d,\n"
           "   \"sas\": {\"area\": %.3f, \"polar\": %.3f, \"apolar\": %.3f, \"volume\": %.3f, \"elements\": {%s}}",
           first ? "" : ",", jsonString(path).c_str(), (int)s.z.size(), SurfaceArea::name(o.set), radii.c_str(),
           guessed.c_str(), o.probe, o.points, s.waters, sas.area, sas.of(s.polar),
           sas.area - sas.of(s.polar), sas.volume, perElement(s, sas, true).c_str());
    if (!o.sasOnly)
      printf(",\n   \"ses\": {\"spacing\": %.3f, \"area\": %.3f, \"polar\": %.3f, \"apolar\": %.3f, \"volume\": %.3f, \"elements\": {%s}}",
             spacing, ses.area, ses.of(s.polar), ses.area - ses.of(s.polar), ses.volume, perElement(s, ses, true).c_str());
    if (!o.select.empty())
      printf(",\n   \"selection\": {\"in_structure\": %.3f, \"alone\": %.3f}", inside, alone);
    if (o.perResidue) {
      printf(",\n   \"residues\": [");
      for (size_t r = 0; r < residues.size(); r++)
        printf("%s[%s, %.3f]", r ? ", " : "", jsonString(residues[r].first).c_str(), residues[r].second);
      printf("]");
    }
    if (o.perAtom) {
      printf(",\n   \"per_atom\": [");
      for (size_t a = 0; a < s.z.size(); a++) {
        printf("%s\n    {\"atom\": %d, \"element\": %s, \"polar\": %s, \"sas\": %.3f", a ? "," : "",
               s.number[a], jsonString(table.atomicSymbol(s.z[a])).c_str(), s.polar[a] ? "true" : "false", sas.atom[a]);
        if (!o.sasOnly) printf(", \"ses\": %.3f", ses.atom[a]);
        printf("}");
      }
      printf("]");
    }
    printf("}");
    return;
  }
  printf("%s: %d atoms, probe %.2f Å, radii %s (Å):%s\n", path.c_str(), (int)s.z.size(), o.probe,
         SurfaceArea::name(o.set), radii.c_str());
  if (!guessed.empty()) printf("  WARNING: the set has no radius for%s: covalent radius + 0.8 Å, or 1.8 Å, used\n", guessed.c_str());
  if (s.waters) printf("  %d water atoms left out (--keep-water keeps them)\n", s.waters);
  if (s.dummies) printf("  %d dummy atoms left out\n", s.dummies);
  const auto line = [&](const char *what, const SurfaceArea::Areas& a) {
    printf("  %-18s area %.2f Å² (polar %.2f, apolar %.2f), volume %.2f Å³\n    by element:%s\n", what,
           a.area, a.of(s.polar), a.area - a.of(s.polar), a.volume, perElement(s, a, false).c_str());
  };
  line("solvent-accessible", sas);
  if (!o.sasOnly) {
    line("solvent-excluded", ses);
    printf("    grid %.2f Å%s\n", spacing, spacing > 0.25 ?
           ": coarse for a structure of this size, the excluded area can be several % too small" : "");
  }
  if (!o.select.empty())
    printf("  selected atoms, accessible: %.2f Å² in the structure, %.2f Å² alone, %.2f Å² buried\n",
           inside, alone, alone - inside);
  for (const auto& r : residues) printf("  %-10s %9.2f\n", r.first.empty() ? "-" : r.first.c_str(), r.second);
  if (o.perAtom) {
    printf("  atom element polar accessible%s\n", o.sasOnly ? "" : " excluded");
    for (size_t a = 0; a < s.z.size(); a++) {
      printf("  %4d %-7s %-5s %10.3f", s.number[a], table.atomicSymbol(s.z[a]).c_str(), s.polar[a] ? "yes" : "no", sas.atom[a]);
      if (!o.sasOnly) printf(" %8.3f", ses.atom[a]);
      printf("\n");
    }
  }
}

}  // namespace

int main(int argc, char **argv)
{
  Options o;
  vector<string> paths;
  for (int i = 1; i < argc; i++) {
    const string a = argv[i];
    const char *next = i + 1 < argc ? argv[i + 1] : 0;
    double v = 0;
    if (a == "--radii" && next) {
      const string set = argv[++i];
      if (set == "bondi") o.set = SurfaceArea::BONDI;
      else if (set != "ecce") return usage();
    }
    else if (a == "--probe" && next && number(next, v) && v >= 0 && v <= 10) { o.probe = v; i++; }
    else if (a == "--points" && next && number(next, v) && v >= 12 && v <= 1e6) { o.points = (int)v; i++; }
    else if (a == "--spacing" && next && number(next, v) && v >= 0.1 && v <= 1) { o.spacing = v; i++; }
    else if (a == "--select" && next) o.select = argv[++i];
    else if (a == "--keep-water") o.keepWater = true;
    else if (a == "--atoms") o.perAtom = true;
    else if (a == "--residues") o.perResidue = true;
    else if (a == "--sas-only") o.sasOnly = true;
    else if (a == "--json") o.json = true;
    else if (a[0] != '-') paths.push_back(a);
    else { cerr << "ecce-surface: unknown, incomplete or out of range: " << a << "\n"; return usage(); }
  }
  if (paths.empty()) return usage();
  int failed = 0, done = 0;
  if (o.json) printf("[");
  for (const string& p : paths) {
    try { report(p, o, !done); done++; }
    catch (const exception& e) { cerr << "ecce-surface: " << p << ": " << e.what() << "\n"; failed++; }
  }
  if (o.json) printf("\n]\n");
  return failed ? 1 : 0;
}
