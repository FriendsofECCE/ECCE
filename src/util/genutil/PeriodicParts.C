#include "util/PeriodicParts.H"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace periodicparts {

using std::string;
using std::vector;

Column column(const string& label)
{
  Column c;
  const size_t one = label.find('/');
  if (one == string::npos) {
    c.element = label.substr(0, label.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"));
    c.site = label;
    return c;
  }
  const size_t two = label.find('/', one + 1);
  c.element = label.substr(0, one);
  c.site = label.substr(one + 1, two == string::npos ? two : two - one - 1);
  if (two != string::npos) c.shell = label.substr(two + 1);
  return c;
}

vector<Group> groups(const vector<string>& labels, Split split, const string& element)
{
  vector<Group> out;
  for (size_t i = 0; i < labels.size(); i++) {
    const Column c = column(labels[i]);
    if (!element.empty() && c.element != element) continue;
    if (split == SHELL && c.shell.empty()) return vector<Group>();
    const string& name = split == ELEMENT ? c.element : split == SITE ? c.site : c.shell;
    auto at = std::find_if(out.begin(), out.end(), [&](const Group& g) { return g.name == name; });
    if (at == out.end()) at = out.insert(out.end(), Group{name, {}});
    at->columns.push_back((int)i);
  }
  return out;
}

double held(const vector<double>& energy, const vector<double>& total, const vector<double>& parts, double upTo)
{
  double all = 0, sum = 0;
  for (size_t i = 0; i < energy.size() && i < total.size() && i < parts.size(); i++) {
    if (energy[i] > upTo) break;
    all += total[i];
    sum += parts[i];
  }
  return all > 1e-9 ? sum / all : -1;
}

string heldWords(double share)
{
  if (share < 0 || share >= 0.99) return "";
  char line[160];
  snprintf(line, sizeof line, "The atomic orbitals hold %.0f %% of the filled states; the other %.0f %% are in the total only.",
           floor(100 * share + 0.5), 100 - floor(100 * share + 0.5));
  return line;
}

typedef std::array<double, 3> Vec;
typedef std::array<Vec, 3> Mat;

static bool invert(const Mat& m, Mat& out)
{
  double size = 1, det = 0;
  for (int i = 0; i < 3; i++) {
    const int a = (i + 1) % 3, b = (i + 2) % 3;
    det += m[0][i] * (m[1][a] * m[2][b] - m[1][b] * m[2][a]);
    size *= std::sqrt(m[i][0] * m[i][0] + m[i][1] * m[i][1] + m[i][2] * m[i][2]);
  }
  if (!(std::fabs(det) > 1e-6 * size)) return false;
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) {
      const int a = (j + 1) % 3, b = (j + 2) % 3, c = (i + 1) % 3, d = (i + 2) % 3;
      out[i][j] = (m[a][c] * m[b][d] - m[a][d] * m[b][c]) / det;
    }
  return true;
}

static bool fractions(const Cell& cell, vector<Vec>& out)
{
  Mat inv;
  if (!invert(cell.rows, inv)) return false;
  for (const Atom& atom : cell.atoms) {
    Vec f = {{0, 0, 0}};
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) f[i] += atom.xyz[j] * inv[j][i];
    out.push_back(f);
  }
  return true;
}

static double wrapped(double x) { return x - std::floor(x + 0.5); }

namespace {

/** Distances between the atoms of both cells for a common shift of the second one. */
struct Match {
  const Cell &a, &b;
  vector<Vec> fa, fb;
  Mat metric;               // mean of both cells: distances do not depend on how a cell is turned in space
  double tolerance;
  bool images = false;      // the nearest image can be another one than the rounded one

  Vec apart(int i, int j, const Vec& shift) const
  {
    Vec f;
    for (int k = 0; k < 3; k++) f[k] = wrapped(fb[j][k] - fa[i][k] - shift[k]);
    if (!images) return f;
    Vec best = f;
    for (int n = 0; n < 27; n++) {
      const Vec g = {{f[0] + n % 3 - 1, f[1] + n / 3 % 3 - 1, f[2] + n / 9 - 1}};
      if (square(g) < square(best)) best = g;
    }
    return best;
  }
  double square(const Vec& f) const
  {
    double r2 = 0;
    for (int k = 0; k < 3; k++) for (int l = 0; l < 3; l++) r2 += f[k] * metric[k][l] * f[l];
    return r2;
  }
};

struct Fit { Vec shift; double cost; vector<Pair> pairs; };

}

/** Hungarian method (shortest augmenting paths) for n rows and n columns: the column of each row. */
static vector<int> assign(const vector<vector<double>>& cost)
{
  const int n = (int)cost.size();
  vector<double> u(n + 1), v(n + 1);
  vector<int> row(n + 1), way(n + 1), out(n);
  for (int i = 1; i <= n; i++) {
    row[0] = i;
    int at = 0;
    vector<double> least(n + 1, 1e30);
    vector<bool> used(n + 1);
    do {
      used[at] = true;
      const int r = row[at];
      double delta = 1e30;
      int next = 0;
      for (int j = 1; j <= n; j++) {
        if (used[j]) continue;
        const double c = cost[r - 1][j - 1] - u[r] - v[j];
        if (c < least[j]) { least[j] = c; way[j] = at; }
        if (least[j] < delta) { delta = least[j]; next = j; }
      }
      for (int j = 0; j <= n; j++) {
        if (used[j]) { u[row[j]] += delta; v[j] -= delta; }
        else least[j] -= delta;
      }
      at = next;
    } while (row[at]);
    for (; at; at = way[at]) row[at] = row[way[at]];
  }
  for (int j = 1; j <= n; j++) out[row[j] - 1] = j - 1;
  return out;
}

/** The most pairs within the tolerance, of these the ones with the least sum of squares. */
static vector<Pair> bestPairs(const Match& m, const Vec& shift)
{
  const int na = (int)m.fa.size(), nb = (int)m.fb.size();
  const double reach = m.tolerance * m.tolerance;
  vector<vector<std::pair<int, double>>> near(na);
  vector<vector<int>> back(nb);
  for (int i = 0; i < na; i++)
    for (int j = 0; j < nb; j++) {
      if (m.a.atoms[i].element != m.b.atoms[j].element) continue;
      const double r2 = m.square(m.apart(i, j, shift));
      if (r2 <= reach) { near[i].push_back({j, r2}); back[j].push_back(i); }
    }
  vector<Pair> out;
  vector<bool> seenA(na), seenB(nb);
  for (int start = 0; start < na; start++) {
    if (seenA[start] || near[start].empty()) continue;
    // Atoms that compete for each other; mostly one of each.
    vector<int> as{start}, bs;
    seenA[start] = true;
    for (size_t n = 0; n < as.size(); n++)
      for (const auto& to : near[as[n]]) {
        if (seenB[to.first]) continue;
        seenB[to.first] = true;
        bs.push_back(to.first);
        for (int i : back[to.first]) if (!seenA[i]) { seenA[i] = true; as.push_back(i); }
      }
    const size_t size = std::max(as.size(), bs.size());
    const double none = 1 + reach * (double)(size + 1);      // one more pair always pays
    vector<vector<double>> cost(size, vector<double>(size, none));
    for (size_t i = 0; i < as.size(); i++)
      for (const auto& to : near[as[i]])
        cost[i][std::find(bs.begin(), bs.end(), to.first) - bs.begin()] = to.second;
    const vector<int> column = assign(cost);
    for (size_t i = 0; i < as.size(); i++)
      if (cost[i][column[i]] < none) {
        const int x = as[i], y = bs[column[i]];
        out.push_back(Pair{x, y, std::sqrt(cost[i][column[i]]), m.b.atoms[y].charge - m.a.atoms[x].charge});
      }
  }
  std::sort(out.begin(), out.end(), [](const Pair& x, const Pair& y) { return x.a < y.a; });
  return out;
}

/** The pairs at a shift, and the shift that leaves these pairs no common drift. */
static Fit refine(const Match& m, Vec shift)
{
  Fit fit{shift, 0, bestPairs(m, shift)};
  for (int turn = 0; turn < 8 && !fit.pairs.empty(); turn++) {
    Vec mean = {{0, 0, 0}};
    for (const Pair& p : fit.pairs) {
      const Vec f = m.apart(p.a, p.b, fit.shift);
      for (int k = 0; k < 3; k++) mean[k] += f[k] / fit.pairs.size();
    }
    Vec moved;
    for (int k = 0; k < 3; k++) moved[k] = wrapped(fit.shift[k] + mean[k]);
    vector<Pair> pairs = bestPairs(m, moved);
    if (pairs.size() < fit.pairs.size()) break;
    fit.shift = moved;
    fit.pairs.swap(pairs);
    if (m.square(mean) < 1e-10) break;
  }
  for (const Pair& p : fit.pairs) fit.cost += p.distance * p.distance / fit.pairs.size();
  return fit;
}

/** Shifts worth a full assignment: none first, then those that lay an atom of A on one of B. */
static vector<Vec> shifts(const Match& m)
{
  const int na = (int)m.fa.size(), nb = (int)m.fb.size();
  const size_t keep = 12;
  const int stride = 1 + na / 200;
  const double reach = m.tolerance * m.tolerance;
  vector<std::pair<double, Vec>> best;
  std::vector<std::pair<string, int>> tried;
  for (int i = 0; i < na; i++) {
    const string& element = m.a.atoms[i].element;
    auto t = std::find_if(tried.begin(), tried.end(), [&](const std::pair<string, int>& e) { return e.first == element; });
    if (t == tried.end()) t = tried.insert(tried.end(), {element, 0});
    if (++t->second > 3) continue;      // an atom can be absent in B or displaced; three of an element are not
    for (int j = 0; j < nb; j++) {
      if (m.b.atoms[j].element != element) continue;
      const Vec shift = m.apart(i, j, Vec{{0, 0, 0}});
      const double limit = best.size() < keep ? 1e30 : best.back().first;
      double cost = 0;
      for (int x = 0; x < na && cost < limit; x += stride) {
        double least = reach;
        for (int y = 0; y < nb; y++)
          if (m.a.atoms[x].element == m.b.atoms[y].element) least = std::min(least, m.square(m.apart(x, y, shift)));
        cost += least;
      }
      if (cost >= limit) continue;
      auto same = std::find_if(best.begin(), best.end(), [&](const std::pair<double, Vec>& o) {
        Vec f;
        for (int k = 0; k < 3; k++) f[k] = wrapped(o.second[k] - shift[k]);
        return m.square(f) < 0.25 * reach;
      });
      if (same != best.end()) { if (same->first <= cost) continue; *same = {cost, shift}; }
      else best.push_back({cost, shift});
      std::stable_sort(best.begin(), best.end(), [](const std::pair<double, Vec>& x, const std::pair<double, Vec>& y) { return x.first < y.first; });
      if (best.size() > keep) best.pop_back();
    }
  }
  vector<Vec> out{Vec{{0, 0, 0}}};
  for (const auto& b : best) out.push_back(b.second);
  return out;
}

static void add(vector<Sum>& sums, const string& element, const string& site, double change)
{
  for (Sum& s : sums)
    if (s.element == element && s.site == site) { s.count++; s.change += change; return; }
  sums.push_back(Sum{element, site, 1, change});
}

Difference chargeDifference(const Cell& a, const Cell& b, double tolerance)
{
  Difference d;
  Match m{a, b, {}, {}, {}, tolerance};
  if (!fractions(a, m.fa) || !fractions(b, m.fb)) { d.problem = "Both calculations need a unit cell."; return d; }
  if (a.atoms.empty() || b.atoms.empty()) { d.problem = "A calculation has no atoms."; return d; }
  Mat ga, gb, inverse;
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) {
      ga[i][j] = gb[i][j] = 0;
      for (int k = 0; k < 3; k++) { ga[i][j] += a.rows[i][k] * a.rows[j][k]; gb[i][j] += b.rows[i][k] * b.rows[j][k]; }
      m.metric[i][j] = 0.5 * (ga[i][j] + gb[i][j]);
    }
  // Another setting or a supercell has other fractions for the same atoms.
  for (int i = 0; i < 3; i++) {
    const int j = (i + 1) % 3;
    const double angle = std::acos(ga[i][j] / std::sqrt(ga[i][i] * ga[j][j])) - std::acos(gb[i][j] / std::sqrt(gb[i][i] * gb[j][j]));
    if (std::fabs(std::sqrt(ga[i][i] / gb[i][i]) - 1) > 0.15 || !(std::fabs(angle) < 0.175)) {
      d.problem = "The unit cells differ too much: the same axes with lengths within 15 % and angles within 10 degrees are needed.";
      return d;
    }
  }
  if (!invert(m.metric, inverse)) { d.problem = "Both calculations need a unit cell."; return d; }
  // Within half the height of the cell the rounded image is the nearest one.
  for (int k = 0; k < 3; k++) if (2 * tolerance * std::sqrt(inverse[k][k]) >= 1) m.images = true;

  vector<Fit> fits;
  for (const Vec& shift : shifts(m)) fits.push_back(refine(m, shift));
  // A crystal lies on itself after many shifts: of equal ones none is preferred, then the smallest.
  // A larger margin for none pairs the wrong atoms where two halves of a cell are nearly the same.
  size_t best = 0;
  auto rms = [&](size_t n) { return std::sqrt(fits[n].cost); };
  for (size_t n = 1; n < fits.size(); n++) {
    const size_t x = fits[n].pairs.size(), y = fits[best].pairs.size();
    const double gain = rms(best) - rms(n);
    const bool closer = gain > 0.01;
    const bool shorter = best != 0 && std::fabs(gain) <= 0.01 && m.square(fits[n].shift) < m.square(fits[best].shift) - 1e-6;
    if (x > y || (x == y && (closer || shorter))) best = n;
  }
  const Fit& fit = fits[best];
  const size_t smaller = std::min(a.atoms.size(), b.atoms.size());
  if (3 * fit.pairs.size() < 2 * smaller) {
    char out[260];
    snprintf(out, sizeof out, "The frameworks differ: with the best common shift, %d of %d atoms have an atom of the same element within %.2f %s in the other "
             "calculation; two thirds are needed.", (int)fit.pairs.size(), (int)smaller, tolerance, "Å");
    d.problem = out;
    return d;
  }
  if (best && fits[0].pairs.size() == fit.pairs.size() && rms(0) - rms(best) < 0.05) d.unshifted = rms(0) - rms(best);
  if (best)
    for (size_t n = 1; n < fits.size(); n++) {
      Vec f;
      for (int k = 0; k < 3; k++) f[k] = wrapped(fits[n].shift[k] - fit.shift[k]);
      if (n != best && fits[n].pairs.size() == fit.pairs.size() && std::fabs(rms(n) - rms(best)) <= 0.01 && m.square(f) > 0.01) d.ambiguous = true;
    }
  for (int k = 0; k < 3; k++)
    for (int i = 0; i < 3; i++) d.shift[k] += fit.shift[i] * a.rows[i][k];
  d.pairs = fit.pairs;
  vector<bool> usedA(a.atoms.size()), usedB(b.atoms.size());
  for (const Pair& p : d.pairs) {
    usedA[p.a] = usedB[p.b] = true;
    d.largest = std::max(d.largest, p.distance);
    add(d.elements, a.atoms[p.a].element, "", p.change);
    add(d.sites, a.atoms[p.a].element, a.atoms[p.a].site, p.change);
  }
  for (size_t i = 0; i < usedA.size(); i++) if (!usedA[i]) d.onlyA.push_back((int)i);
  for (size_t j = 0; j < usedB.size(); j++) if (!usedB[j]) d.onlyB.push_back((int)j);
  return d;
}

string shiftWords(const Difference& d)
{
  char out[400];
  const double* s = d.shift.data();
  snprintf(out, sizeof out, "Common shift of B (Å): %.3f %.3f %.3f. Largest distance of a pair after the shift: %.3f Å.%s",
           s[0] + 0.0, s[1] + 0.0, s[2] + 0.0, d.largest,
           d.ambiguous ? " Other shifts fit equally well, so equivalent sites can be exchanged; the smallest shift is used." : "");
  string words = out;
  if (d.unshifted > 0) {
    snprintf(out, sizeof out, " Without a shift the atoms fit almost as well (%.3f Å more on average): other atoms are then paired, so look at both structures.", d.unshifted);
    words += out;
  }
  return words;
}

static string line(const char *form, const string& a, const string& b, double x, double y, double z, double r)
{
  char out[300];
  snprintf(out, sizeof out, form, a.c_str(), b.c_str(), x, y, z, r);
  return out;
}

string text(const Difference& d, const Cell& a, const Cell& b)
{
  if (!d.problem.empty()) return d.problem + "\n";
  string s = shiftWords(d) + "\n\nSite       Atom          A         B     B - A   Moved (A)\n";
  for (const Pair& p : d.pairs)
    s += line("%-10s %-6s %+9.4f %+9.4f %+9.4f %9.3f\n", a.atoms[p.a].site, a.atoms[p.a].element + std::to_string(p.a + 1),
              a.atoms[p.a].charge, b.atoms[p.b].charge, p.change, p.distance);
  char out[200];
  for (const vector<Sum>* sums : {&d.elements, &d.sites}) {
    s += sums == &d.elements ? "\nSum by element\n" : "\nSum by site label\n";
    for (const Sum& e : *sums) {
      snprintf(out, sizeof out, "%-10s %3d atoms %+9.4f\n", (e.site.empty() ? e.element : e.site).c_str(), e.count, e.change);
      s += out;
    }
  }
  for (int which = 0; which < 2; which++) {
    const vector<int>& only = which ? d.onlyB : d.onlyA;
    if (only.empty()) continue;
    s += which ? "\nOnly in B\n" : "\nOnly in A\n";
    for (int i : only) {
      const Atom& atom = (which ? b : a).atoms[i];
      snprintf(out, sizeof out, "%-10s %s%d %+9.4f\n", atom.site.c_str(), atom.element.c_str(), i + 1, atom.charge);
      s += out;
    }
  }
  return s;
}

string csv(const Difference& d, const Cell& a, const Cell& b)
{
  string s = "Element,Site,Atom in A,Atom in B,Charge A,Charge B,B - A,Moved (Angstrom)\n";
  char out[300];
  for (const Pair& p : d.pairs) {
    const Atom &x = a.atoms[p.a], &y = b.atoms[p.b];
    snprintf(out, sizeof out, "%s,%s,%d,%d,%.6f,%.6f,%.6f,%.4f\n", x.element.c_str(), x.site.c_str(), p.a + 1, p.b + 1,
             x.charge, y.charge, p.change, p.distance);
    s += out;
  }
  for (int i : d.onlyA) {
    snprintf(out, sizeof out, "%s,%s,%d,,%.6f,,,\n", a.atoms[i].element.c_str(), a.atoms[i].site.c_str(), i + 1, a.atoms[i].charge);
    s += out;
  }
  for (int i : d.onlyB) {
    snprintf(out, sizeof out, "%s,%s,,%d,,%.6f,,\n", b.atoms[i].element.c_str(), b.atoms[i].site.c_str(), i + 1, b.atoms[i].charge);
    s += out;
  }
  return s;
}

static string quoted(const string& s)
{
  string out = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    out += (unsigned char)c < 32 ? ' ' : c;
  }
  return out + "\"";
}

string json(const Difference& d, const Cell& a, const Cell& b)
{
  if (!d.problem.empty()) return "{\"ok\": false, \"problem\": " + quoted(d.problem) + "}\n";
  string s = "{\"ok\": true, ";
  char out[300];
  snprintf(out, sizeof out, "\"shift_angstrom\": [%.4f, %.4f, %.4f], \"largest_distance_angstrom\": %.4f, \"other_shifts_fit\": %s, \"atoms\": [",
           d.shift[0], d.shift[1], d.shift[2], d.largest, d.ambiguous ? "true" : "false");
  s += out;
  bool first = true;
  for (const Pair& p : d.pairs) {
    snprintf(out, sizeof out, ", \"a\": %d, \"b\": %d, \"charge_a\": %.6f, \"charge_b\": %.6f, \"change\": %.6f, \"moved_angstrom\": %.4f}",
             p.a + 1, p.b + 1, a.atoms[p.a].charge, b.atoms[p.b].charge, p.change, p.distance);
    s += string(first ? "" : ", ") + "{\"element\": " + quoted(a.atoms[p.a].element) + ", \"site\": " + quoted(a.atoms[p.a].site) + out;
    first = false;
  }
  for (const vector<Sum>* sums : {&d.elements, &d.sites}) {
    s += sums == &d.elements ? "], \"by_element\": [" : "], \"by_site\": [";
    for (size_t i = 0; i < sums->size(); i++) {
      const Sum& e = (*sums)[i];
      snprintf(out, sizeof out, ", \"atoms\": %d, \"change\": %.6f}", e.count, e.change);
      s += string(i ? ", " : "") + "{\"element\": " + quoted(e.element) + (e.site.empty() ? "" : ", \"site\": " + quoted(e.site)) + out;
    }
  }
  for (int which = 0; which < 2; which++) {
    s += which ? "], \"only_b\": [" : "], \"only_a\": [";
    const vector<int>& only = which ? d.onlyB : d.onlyA;
    for (size_t i = 0; i < only.size(); i++) {
      const Atom& atom = (which ? b : a).atoms[only[i]];
      snprintf(out, sizeof out, ", \"atom\": %d, \"charge\": %.6f}", only[i] + 1, atom.charge);
      s += string(i ? ", " : "") + "{\"element\": " + quoted(atom.element) + ", \"site\": " + quoted(atom.site) + out;
    }
  }
  return s + "]}\n";
}

}
