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
  snprintf(line, sizeof line, "The atomic orbitals hold %.0f %% of the filled states; the rest belongs to no atom.", 100 * share);
  return line;
}

static bool invert(const double m[3][3], double out[3][3])
{
  const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                     m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
  if (!(std::fabs(det) > 1e-9)) return false;
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) {
      const int a = (j + 1) % 3, b = (j + 2) % 3, c = (i + 1) % 3, d = (i + 2) % 3;
      out[i][j] = (m[a][c] * m[b][d] - m[a][d] * m[b][c]) / det;
    }
  return true;
}

static bool fractions(const Cell& cell, vector<std::array<double, 3>>& out)
{
  double m[3][3], inv[3][3];
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) m[i][j] = cell.rows[i][j];
  if (!invert(m, inv)) return false;
  for (const Atom& atom : cell.atoms) {
    std::array<double, 3> f = {{0, 0, 0}};
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) f[i] += atom.xyz[j] * inv[j][i];
    out.push_back(f);
  }
  return true;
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
  vector<std::array<double, 3>> fa, fb;
  if (!fractions(a, fa) || !fractions(b, fb)) { d.problem = "Both calculations need a unit cell."; return d; }
  double mean[3][3];
  for (int i = 0; i < 3; i++) {
    double la = 0, lb = 0, dot = 0;
    for (int j = 0; j < 3; j++) {
      mean[i][j] = 0.5 * (a.rows[i][j] + b.rows[i][j]);
      la += a.rows[i][j] * a.rows[i][j];
      lb += b.rows[i][j] * b.rows[i][j];
      dot += a.rows[i][j] * b.rows[i][j];
    }
    // Another setting or a supercell has other fractions for the same atoms.
    if (std::fabs(std::sqrt(la / lb) - 1) > 0.15 || dot < 0.95 * std::sqrt(la * lb)) {
      d.problem = "The unit cells differ too much: the same axes with lengths within 15 % are needed.";
      return d;
    }
  }
  vector<Pair> near;
  for (size_t i = 0; i < fa.size(); i++)
    for (size_t j = 0; j < fb.size(); j++) {
      if (a.atoms[i].element != b.atoms[j].element) continue;
      double f[3], best = 1e30;
      for (int k = 0; k < 3; k++) { f[k] = fb[j][k] - fa[i][k]; f[k] -= std::floor(f[k] + 0.5); }
      // In a skewed cell the nearest image can be a neighbour of the rounded one.
      for (int n = 0; n < 27; n++) {
        const double g[3] = {f[0] + n % 3 - 1, f[1] + n / 3 % 3 - 1, f[2] + n / 9 - 1};
        double r2 = 0;
        for (int k = 0; k < 3; k++) {
          const double x = g[0] * mean[0][k] + g[1] * mean[1][k] + g[2] * mean[2][k];
          r2 += x * x;
        }
        best = std::min(best, r2);
      }
      best = std::sqrt(best);
      if (best <= tolerance) near.push_back(Pair{(int)i, (int)j, best, b.atoms[j].charge - a.atoms[i].charge});
    }
  std::stable_sort(near.begin(), near.end(), [](const Pair& x, const Pair& y) { return x.distance < y.distance; });
  vector<bool> usedA(fa.size()), usedB(fb.size());
  for (const Pair& p : near) {
    if (usedA[p.a] || usedB[p.b]) continue;
    usedA[p.a] = usedB[p.b] = true;
    d.pairs.push_back(p);
  }
  std::sort(d.pairs.begin(), d.pairs.end(), [](const Pair& x, const Pair& y) { return x.a < y.a; });
  for (const Pair& p : d.pairs) {
    add(d.elements, a.atoms[p.a].element, "", p.change);
    add(d.sites, a.atoms[p.a].element, a.atoms[p.a].site, p.change);
  }
  for (size_t i = 0; i < fa.size(); i++) if (!usedA[i]) d.onlyA.push_back((int)i);
  for (size_t j = 0; j < fb.size(); j++) if (!usedB[j]) d.onlyB.push_back((int)j);
  if (d.pairs.empty()) d.problem = "No atom has a partner within the tolerance.";
  return d;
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
  string s = "Site       Atom          A         B     B - A   Moved (A)\n";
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
  string s = "{\"ok\": true, \"atoms\": [";
  char out[300];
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
