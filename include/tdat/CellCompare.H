#ifndef CELLCOMPARE_HH
#define CELLCOMPARE_HH

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "tdat/CellSites.H"
#include "util/EnergyUnitChoice.H"

// A cell against a reference cell: differences, also when the two are in
// different settings (primitive, conventional, supercell), and values per
// formula unit (#702).  No wx and no calculation in here.
namespace CellCompare {

// Angstrom, degree, Angstrom^3.
struct Cell { double a = 0, b = 0, c = 0, alpha = 0, beta = 0, gamma = 0, volume = 0; };

typedef double Matrix[3][3];   // rows are the cell vectors

inline double dot(const double *p, const double *q)
{
  return p[0]*q[0] + p[1]*q[1] + p[2]*q[2];
}

inline double det(const Matrix& v)
{
  return v[0][0]*(v[1][1]*v[2][2] - v[1][2]*v[2][1])
       - v[0][1]*(v[1][0]*v[2][2] - v[1][2]*v[2][0])
       + v[0][2]*(v[1][0]*v[2][1] - v[1][1]*v[2][0]);
}

inline double angle(const double *p, const double *q)
{
  const double x = dot(p, q) / std::sqrt(dot(p, p) * dot(q, q));
  return std::acos(std::max(-1.0, std::min(1.0, x))) * 180.0 / M_PI;
}

inline Cell fromVectors(const Matrix& v)
{
  Cell c;
  c.a = std::sqrt(dot(v[0], v[0]));
  c.b = std::sqrt(dot(v[1], v[1]));
  c.c = std::sqrt(dot(v[2], v[2]));
  if (!(c.a > 0 && c.b > 0 && c.c > 0)) return Cell();
  c.alpha = angle(v[1], v[2]);
  c.beta = angle(v[0], v[2]);
  c.gamma = angle(v[0], v[1]);
  c.volume = std::fabs(det(v));
  return c;
}

inline void toVectors(const Cell& c, Matrix& v)
{
  const double r = M_PI / 180.0;
  const double ca = std::cos(c.alpha*r), cb = std::cos(c.beta*r),
               cg = std::cos(c.gamma*r), sg = std::sin(c.gamma*r);
  const double y = (ca - cb*cg) / sg;
  const double z = std::sqrt(std::max(0.0, 1.0 - cb*cb - y*y));
  const Matrix m = {{c.a, 0, 0}, {c.b*cg, c.b*sg, 0}, {c.c*cb, c.c*y, c.c*z}};
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) v[i][j] = m[i][j];
}

// From three lengths and three angles; false when they make no cell.
inline bool fromLengths(double a, double b, double c, double alpha, double beta,
                        double gamma, Cell& out)
{
  for (double x : {a, b, c}) if (!(x > 0 && x < 1e5)) return false;
  for (double x : {alpha, beta, gamma}) if (!(x > 0 && x < 180)) return false;
  Cell q;
  q.a = a; q.b = b; q.c = c; q.alpha = alpha; q.beta = beta; q.gamma = gamma;
  Matrix v;
  toVectors(q, v);
  q.volume = std::fabs(det(v));
  if (!(q.volume > 1e-3 * a * b * c)) return false;
  out = q;
  return true;
}

// Six numbers, or one length for a cubic cell, or three lengths (90 degrees).
inline bool parse(const std::string& text, Cell& out)
{
  std::string s = text;
  for (char& ch : s) if (ch == ',' || ch == ';') ch = ' ';
  double x[7];
  int n = std::sscanf(s.c_str(), "%lf %lf %lf %lf %lf %lf %lf",
                      x, x+1, x+2, x+3, x+4, x+5, x+6);
  // A word among the numbers is a mistake, not the end of the list.
  if (s.find_first_not_of("0123456789.+-eE \t") != std::string::npos) return false;
  if (n == 1) return fromLengths(x[0], x[0], x[0], 90, 90, 90, out);
  if (n == 3) return fromLengths(x[0], x[1], x[2], 90, 90, 90, out);
  if (n == 6) return fromLengths(x[0], x[1], x[2], x[3], x[4], x[5], out);
  return false;
}

// One side of the comparison.
struct Side {
  std::string label;
  Cell cell;
  std::vector<std::pair<std::string, double> > atoms;  // element, occupancy
  double mass = 0;            // of the cell, in u; 0 = not known
  bool hasEnergy = false;
  double energy = 0;          // Hartree per cell
};

inline double density(double mass, double volume)   // g/cm^3
{
  return volume > 0 ? mass * 1.66053906660 / volume : 0;
}

inline double atomCount(const Side& s)
{
  double n = 0;
  for (const auto& a : s.atoms) n += a.second > 0 ? a.second : 1.0;
  return n;
}

// Do two cells hold the same substance, whatever the number of formula units?
inline bool sameSubstance(const Side& p, const Side& q)
{
  std::map<std::string, double> f, g;
  const double np = atomCount(p), nq = atomCount(q);
  if (!(np > 0 && nq > 0)) return false;
  for (const auto& a : p.atoms) f[a.first] += (a.second > 0 ? a.second : 1.0) / np;
  for (const auto& a : q.atoms) g[a.first] += (a.second > 0 ? a.second : 1.0) / nq;
  if (f.size() != g.size()) return false;
  for (const auto& x : f)
    if (!g.count(x.first) || std::fabs(g[x.first] - x.second) > 0.005) return false;
  return true;
}

// An insertion host at two contents of the guest (graphite and LiC6, or CoO2 and
// Li0.5CoO2): the same composition once the guest is left out.  Volumes are then
// compared per formula unit of the host.  Only ions that batteries use are
// guests; any element would make TiO2 and Ti2O3 a pair.
struct Host { std::string guest, formula; double now = 0, ref = 0; };   // formula units per cell

inline bool sameHost(const Side& p, const Side& q, Host& out)
{
  for (const char *guest : {"Li", "Na", "K", "Mg", "Ca", "Zn", "Al"}) {
    Side a = p, b = q;
    for (Side *s : {&a, &b}) {
      std::vector<std::pair<std::string, double> > left;
      for (const auto& x : s->atoms) if (x.first != guest) left.push_back(x);
      s->atoms = left;
    }
    if (!sameSubstance(a, b)) continue;
    const CellSites::Units u = CellSites::formulaUnits(a.atoms);
    if (!u.whole || u.z < 1) continue;
    out = {guest, u.reduced, (double)u.z, u.z * atomCount(b) / atomCount(a)};
    return true;
  }
  return false;
}

// How far two cells are apart: the largest of the length differences over 15 %
// and the angle differences over 5 degrees.  Below 1 they are the same setting.
inline double distance(const Cell& p, const Cell& q)
{
  const double l[3][2] = {{p.a, q.a}, {p.b, q.b}, {p.c, q.c}};
  const double g[3][2] = {{p.alpha, q.alpha}, {p.beta, q.beta}, {p.gamma, q.gamma}};
  double worst = 0;
  for (int i = 0; i < 3; i++) {
    worst = std::max(worst, std::fabs(l[i][0] - l[i][1]) / (0.15 * l[i][1]));
    worst = std::max(worst, std::fabs(g[i][0] - g[i][1]) / 5.0);
  }
  return worst;
}

// The cell of `small`'s lattice with `times` its volume that looks like
// `target`: its vectors are sums of whole multiples of the small cell's.
// This is what turns a primitive cell into the conventional one.
inline bool inSettingOf(const Cell& small, const Cell& target, int times, Cell& out)
{
  if (times < 1 || times > 64) return false;
  Matrix v;
  toVectors(small, v);
  struct Try { int n[3]; double r[3]; };
  std::vector<Try> near[3];
  const double want[3] = {target.a, target.b, target.c};
  const int top = 4;
  for (int i = -top; i <= top; i++)
    for (int j = -top; j <= top; j++)
      for (int k = -top; k <= top; k++) {
        Try t = {{i, j, k}, {0, 0, 0}};
        for (int m = 0; m < 3; m++) t.r[m] = i*v[0][m] + j*v[1][m] + k*v[2][m];
        const double len = std::sqrt(dot(t.r, t.r));
        for (int s = 0; s < 3; s++)
          if (std::fabs(len - want[s]) < 0.15 * want[s]) near[s].push_back(t);
      }
  double best = 1.0;
  bool found = false;
  for (const Try& p : near[0])
    for (const Try& q : near[1]) {
      if (std::fabs(angle(p.r, q.r) - target.gamma) >= 5.0) continue;
      for (const Try& r : near[2]) {
        const int d = p.n[0]*(q.n[1]*r.n[2] - q.n[2]*r.n[1])
                    - p.n[1]*(q.n[0]*r.n[2] - q.n[2]*r.n[0])
                    + p.n[2]*(q.n[0]*r.n[1] - q.n[1]*r.n[0]);
        if (std::abs(d) != times) continue;
        Matrix m;
        for (int x = 0; x < 3; x++) { m[0][x] = p.r[x]; m[1][x] = q.r[x]; m[2][x] = r.r[x]; }
        const Cell c = fromVectors(m);
        const double far = distance(c, target);
        if (far < best - 1e-9) { best = far; out = c; found = true; }
      }
    }
  return found;
}

struct Row { std::string name; double value, ref; int decimals; };

struct Result {
  bool refused = false;       // nothing could be compared; `note` says why
  std::vector<Row> rows;      // the value and the reference, in the same terms
  std::string note;           // one sentence on how the settings were matched
};

// `z`: formula units in the cell of `now` (the user's number).  `zref`: those
// of the reference; used only when the reference holds no atoms.
inline Result compare(const Side& now, const Side& ref, double z, double zref)
{
  Result out;
  if (!(now.cell.volume > 0 && ref.cell.volume > 0)) {
    out.refused = true;
    out.note = "There is no cell to compare.";
    return out;
  }
  const bool known = !ref.atoms.empty() && !now.atoms.empty();
  Host host;
  if (known && !sameSubstance(now, ref) && sameHost(now, ref, host)) {
    out.rows = {{"Volume per " + host.formula + " (Å³)", now.cell.volume / host.now,
                 ref.cell.volume / host.ref, 3}};
    out.note = "The cells differ in their content of " + host.guest + ". The last column is the "
               "volume change of the host " + host.formula + "; the axes are not compared.";
    return out;
  }
  if (known && !sameSubstance(now, ref)) {
    const std::string f = CellSites::formulaUnits(now.atoms).reduced,
                      g = CellSites::formulaUnits(ref.atoms).reduced;
    out.refused = true;
    out.note = "The reference is another substance (" + g + ", here " + f +
               "), so the cells are not compared.";
    return out;
  }
  if (!(z > 0)) z = 1;
  double times = known ? atomCount(ref) / atomCount(now) : zref / z;
  if (!(times > 0)) times = 1;
  zref = times * z;

  Cell p = now.cell, q = ref.cell;
  bool lengths = false, converted = false;
  char text[240];
  const double up = times >= 1 ? times : 1 / times;
  const int whole = (int)std::lround(up);
  const bool isWhole = std::fabs(up - whole) < 0.02;
  if (whole == 1 && isWhole && distance(p, q) < 1) {
    lengths = true;
  } else if (isWhole) {
    Cell made;
    if (times >= 1 && inSettingOf(p, q, whole, made)) {
      p = made;
      lengths = converted = true;
      snprintf(text, sizeof text, whole == 1
               ? "This cell was turned into the setting of the reference (other axes, same volume)."
               : "This cell was turned into the setting of the reference, which is %d times as large.", whole);
      out.note = text;
    } else if (times < 1 && inSettingOf(q, p, whole, made)) {
      q = made;
      lengths = converted = true;
      snprintf(text, sizeof text, "The reference was turned into the setting of this cell, "
               "which is %d times as large.", whole);
      out.note = text;
    }
  }
  if (!lengths)
    out.note = "The two cells are in settings that do not match, so a, b, c and the angles "
               "are not compared; the values per formula unit are.";
  if (lengths) {
    out.rows = {{"a (Å)", p.a, q.a, 4}, {"b (Å)", p.b, q.b, 4},
                {"c (Å)", p.c, q.c, 4}, {"α (°)", p.alpha, q.alpha, 3},
                {"β (°)", p.beta, q.beta, 3}, {"γ (°)", p.gamma, q.gamma, 3},
                {"Volume (Å³)", p.volume, q.volume, 3}};
  }
  out.rows.push_back({"Volume per formula unit (Å³)",
                      now.cell.volume / z, ref.cell.volume / zref, 3});
  if (now.mass > 0) {
    // Typed values have no atoms: the same substance is meant.
    const double mass = ref.mass > 0 ? ref.mass : now.mass * times;
    out.rows.push_back({"Density (g/cm³)", density(now.mass, now.cell.volume),
                        density(mass, ref.cell.volume), 4});
  }
  return out;
}

// Characters on the screen (UTF-8).
inline int length(const std::string& s)
{
  int n = 0;
  for (unsigned char ch : s) if ((ch & 0xC0) != 0x80) n++;
  return n;
}

// Pad to `width` characters on the screen (UTF-8).
inline std::string pad(const std::string& s, int width, bool left)
{
  const std::string fill(std::max(0, width - length(s)), ' ');
  return left ? s + fill : fill + s;
}

inline std::string number(double x, int decimals, bool sign = false)
{
  char b[64];
  snprintf(b, sizeof b, sign ? "%+.*f" : "%.*f", decimals, x);
  // A difference that rounds to nothing has no sign.
  if (sign && std::string(b).find_first_not_of("+-0.") == std::string::npos)
    snprintf(b, sizeof b, "%.*f", decimals, 0.0);
  return b;
}

// Columns as wide as their longest entry, so that the table fits a narrow panel.
// A first cell longer than the first column gets a line of its own.
inline std::string columns(const std::vector<std::vector<std::string> >& rows, int first)
{
  std::vector<int> width;
  for (const std::vector<std::string>& r : rows)
    for (size_t i = 0; i < r.size(); i++) {
      if (width.size() <= i) width.push_back(0);
      width[i] = std::max(width[i], length(r[i]) + 1);
    }
  if (!width.empty()) width[0] = std::min(width[0], first);
  std::string t;
  for (const std::vector<std::string>& r : rows) {
    for (size_t i = 0; i < r.size(); i++) {
      if (i == 0 && length(r[0]) > width[0]) t += r[0] + "\n" + pad("", width[0], true);
      else t += pad(r[i], width[i], i == 0);
    }
    t += "\n";
  }
  return t;
}

// Sentences broken at spaces: the panel's text area does not wrap its tables.
inline std::string wrap(const std::string& s, int width = 46)
{
  std::istringstream in(s);
  std::string word, t;
  int n = 0;
  while (in >> word) {
    if (n && n + 1 + length(word) > width) { t += "\n"; n = 0; }
    if (n) { t += " "; n++; }
    t += word;
    n += length(word);
  }
  return t;
}

inline std::string format(const Result& r)
{
  std::string t;
  if (!r.refused) {
    std::vector<std::vector<std::string> > rows = {{"", "This", "Ref.", "Change", "%"}};
    for (const Row& x : r.rows)
      rows.push_back({x.name, number(x.value, x.decimals), number(x.ref, x.decimals),
                      number(x.value - x.ref, x.decimals, true),
                      x.ref != 0 ? number(100 * (x.value - x.ref) / x.ref, 2, true) : ""});
    t = columns(rows, 16);
  }
  if (!r.note.empty()) t += wrap(r.note) + "\n";
  return t;
}

// The energy per formula unit, and against a reference that has one.
inline std::string energyText(const Side& now, const Side& ref, double z,
                              EnergyUnitChoice::Unit unit)
{
  if (!now.hasEnergy || !(z > 0)) return std::string();
  const double e = now.energy / z;
  std::string t = "Energy per formula unit: " + number(e, 6) + " Hartree\n";
  if (ref.hasEnergy && sameSubstance(now, ref)) {
    const double f = ref.energy / (z * atomCount(ref) / atomCount(now));
    t += "  against the reference: " +
         number(EnergyUnitChoice::fromHartree(e - f, unit), EnergyUnitChoice::decimals(unit), true) +
         " " + EnergyUnitChoice::name(unit) +
         "\n" + wrap("(it means something only when both runs used the same program, "
                     "method and settings)") + "\n";
  }
  return t;
}

}  // namespace CellCompare

#endif
