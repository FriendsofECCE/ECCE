#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>

#include "tdat/Rotamers.H"

using std::string;
using std::vector;

namespace rotamers {

namespace {

const double RAD = M_PI / 180.0;
const double KJ_PER_HARTREE = 2625.4996;

Vec sub(const Vec& a, const Vec& b) { return {{a[0]-b[0], a[1]-b[1], a[2]-b[2]}}; }
double dot(const Vec& a, const Vec& b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
Vec cross(const Vec& a, const Vec& b)
{
  return {{a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]}};
}
double norm(const Vec& a) { return sqrt(dot(a, a)); }
double dist(const Vec& a, const Vec& b) { return norm(sub(a, b)); }
double angle(const Vec& a, const Vec& b)
{
  const double n = norm(a) * norm(b);
  return n < 1.e-9 ? 0 : acos(std::max(-1.0, std::min(1.0, dot(a, b) / n))) / RAD;
}

double contactRadius(const string& s)
{
  static const std::map<string,double> r = {
    {"H",1.10},{"B",1.92},{"C",1.70},{"N",1.55},{"O",1.52},{"F",1.47},
    {"Si",2.10},{"P",1.80},{"S",1.80},{"Cl",1.75},{"Se",1.90},{"Br",1.85},
    {"I",1.98}};
  auto it = r.find(s);
  return it == r.end() ? 0.0 : it->second;     // 0: a metal, not judged
}

typedef vector<vector<int> > Neighbours;

Neighbours neighbours(const Molecule& mol)
{
  Neighbours nb(mol.symbols.size());
  for (const auto& b : mol.bonds) {
    nb[b.first].push_back(b.second);
    nb[b.second].push_back(b.first);
  }
  return nb;
}

/// Atoms on b's side of a-b, without b; empty and ring = true if a is there.
vector<int> side(const Neighbours& nb, int a, int b, bool& ring)
{
  vector<char> seen(nb.size(), 0);
  vector<int> stack(1, b), out;
  seen[b] = 1;
  ring = false;
  while (!stack.empty()) {
    const int i = stack.back();
    stack.pop_back();
    for (int j : nb[i]) {
      if (i == b && j == a) continue;
      if (j == a) { ring = true; return vector<int>(); }
      if (seen[j]) continue;
      seen[j] = 1;
      out.push_back(j);
      stack.push_back(j);
    }
  }
  return out;
}

bool flat(const Molecule& mol, const Neighbours& nb, int i)
{
  if (nb[i].size() != 3) return false;
  double sum = 0;
  for (int k = 0; k < 3; k++)
    sum += angle(sub(mol.xyz[nb[i][k]], mol.xyz[i]),
                 sub(mol.xyz[nb[i][(k + 1) % 3]], mol.xyz[i]));
  return sum > 352.0;
}

bool linear(const Molecule& mol, const Neighbours& nb, int i)
{
  return nb[i].size() == 2 &&
         angle(sub(mol.xyz[nb[i][0]], mol.xyz[i]),
               sub(mol.xyz[nb[i][1]], mol.xyz[i])) > 160.0;
}

string formula(const Molecule& mol, const Neighbours& nb, int b,
               const vector<int>& moving)
{
  auto hydrogens = [&](int i) {
    int n = 0;
    for (int j : nb[i]) if (mol.symbols[j] == "H") n++;
    return n == 0 ? string() : n == 1 ? string("H") : "H" + std::to_string(n);
  };
  string s = mol.symbols[b] + hydrogens(b);
  for (int j : moving)
    if (mol.symbols[j] != "H") s += mol.symbols[j] + hydrogens(j);
  return s;
}

void turn(Coords& xyz, const Group& g, double target)
{
  const double by = (target - torsion(xyz, g.ref, g.a, g.b, g.end)) * RAD;
  Vec u = sub(xyz[g.b], xyz[g.a]);
  const double n = norm(u);
  for (double& x : u) x /= n;
  const double c = cos(by), s = sin(by);
  for (int i : g.moving) {
    const Vec p = sub(xyz[i], xyz[g.b]);
    const Vec q = cross(u, p);
    const double k = dot(u, p) * (1 - c);
    for (int x = 0; x < 3; x++)
      xyz[i][x] = xyz[g.b][x] + p[x] * c + q[x] * s + u[x] * k;
  }
}

/// Bonds between i and all others, 4 for further away.
vector<vector<int> > bondsApart(const Neighbours& nb)
{
  vector<vector<int> > d(nb.size(), vector<int>(nb.size(), 4));
  for (size_t i = 0; i < nb.size(); i++) {
    vector<int> shell(1, (int)i);
    d[i][i] = 0;
    for (int step = 1; step < 4; step++) {
      vector<int> next;
      for (int j : shell)
        for (int k : nb[j])
          if (d[i][k] > step) { d[i][k] = step; next.push_back(k); }
      shell.swap(next);
    }
  }
  return d;
}

bool clash(const Molecule& mol, const Coords& xyz,
           const vector<vector<int> >& apart)
{
  for (size_t i = 0; i < xyz.size(); i++)
    for (size_t j = 0; j < i; j++) {
      if (apart[i][j] < 4) continue;
      const double r = contactRadius(mol.symbols[i]), s = contactRadius(mol.symbols[j]);
      if (r > 0 && s > 0 && dist(xyz[i], xyz[j]) < 0.6 * (r + s)) return true;
    }
  return false;
}

/// A start may relax into another molecule: a proton moves, a ring closes.
bool sameBonds(const Molecule& mol, const Coords& xyz,
               const vector<vector<int> >& apart)
{
  for (size_t i = 0; i < xyz.size(); i++)
    for (size_t j = 0; j < i; j++) {
      const double d = dist(xyz[i], xyz[j]);
      if (apart[i][j] == 1) {
        if (d > 1.35 * dist(mol.xyz[i], mol.xyz[j])) return false;
      } else {
        const double r = contactRadius(mol.symbols[i]), s = contactRadius(mol.symbols[j]);
        const bool h = mol.symbols[i] == "H" || mol.symbols[j] == "H";
        if (r > 0 && s > 0 && d < (h ? 0.42 : 0.5) * (r + s)) return false;
      }
    }
  return true;
}

} // namespace

double torsion(const Coords& xyz, int i, int j, int k, int l)
{
  const Vec b1 = sub(xyz[j], xyz[i]), b2 = sub(xyz[k], xyz[j]),
            b3 = sub(xyz[l], xyz[k]);
  const Vec n1 = cross(b1, b2), n2 = cross(b2, b3);
  return atan2(norm(b2) * dot(b1, n2), dot(n1, n2)) / RAD;
}

vector<Group> findGroups(const Molecule& mol)
{
  const Neighbours nb = neighbours(mol);
  vector<Group> out;
  for (const auto& bond : mol.bonds)
    for (int way = 0; way < 2; way++) {
      Group g;
      g.a = way ? bond.second : bond.first;
      g.b = way ? bond.first : bond.second;
      const string& sb = mol.symbols[g.b];
      const bool hetero = sb == "O" || sb == "S" || sb == "Se" || sb == "N";
      const bool carbonyl = sb == "C" && flat(mol, nb, g.b) && flat(mol, nb, g.a);
      if ((!hetero && !carbonyl) || nb[g.b].size() < 2 || nb[g.a].size() < 2 ||
          contactRadius(mol.symbols[g.a]) <= 0 || mol.symbols[g.a] == "H" ||
          linear(mol, nb, g.a) || linear(mol, nb, g.b)) continue;
      bool ring;
      g.moving = side(nb, g.a, g.b, ring);
      if (ring) continue;
      //  An end group: at most two heavy atoms beyond b, all bonded to b.
      int heavy = 0;
      bool end = true, metal = false, polar = false;
      for (int j : g.moving) {
        if (contactRadius(mol.symbols[j]) <= 0) metal = true;
        if (mol.symbols[j] == "H") continue;
        heavy++;
        if (mol.symbols[j] == "O" || mol.symbols[j] == "N") polar = true;
        if (std::find(nb[g.b].begin(), nb[g.b].end(), j) == nb[g.b].end())
          end = false;
      }
      if (metal || !end || heavy > 2 || (carbonyl && !polar)) continue;
      //  Both ends of HO-OH qualify; turning one of them is enough.
      bool twice = false;
      for (const Group& o : out) if (o.a == g.b && o.b == g.a) twice = true;
      if (twice) continue;

      auto heaviest = [&](int at, int skip) {
        int best = -1;
        for (int j : nb[at])
          if (j != skip && (best < 0 || (mol.symbols[best] == "H" && mol.symbols[j] != "H")))
            best = j;
        return best;
      };
      g.ref = heaviest(g.a, g.b);
      g.end = heaviest(g.b, g.a);
      if (flat(mol, nb, g.a)) g.torsions = {0, 180};
      else g.torsions = {60, 180, -60};
      g.name = formula(mol, nb, g.b, g.moving) + " (" + sb +
               std::to_string(g.b + 1) + " on " + mol.symbols[g.a] +
               std::to_string(g.a + 1) + ")";
      out.push_back(g);
    }
  return out;
}

bool sameShape(const Molecule& mol, const Coords& p, const Coords& q,
               double tolerance)
{
  std::map<string, vector<double> > a, b;
  for (size_t i = 0; i < p.size(); i++)
    for (size_t j = 0; j < i; j++) {
      const string& s = mol.symbols[i], &t = mol.symbols[j];
      const string key = s < t ? s + "-" + t : t + "-" + s;
      a[key].push_back(dist(p[i], p[j]));
      b[key].push_back(dist(q[i], q[j]));
    }
  for (auto& kv : a) {
    vector<double>& u = kv.second, &v = b[kv.first];
    std::sort(u.begin(), u.end());
    std::sort(v.begin(), v.end());
    for (size_t i = 0; i < u.size(); i++)
      if (fabs(u[i] - v[i]) > tolerance) return false;
  }
  return true;
}

Starts makeStarts(const Molecule& mol, const vector<Group>& groups, int most)
{
  Starts out;
  out.combinations = 1;
  for (const Group& g : groups) out.combinations *= g.torsions.size();
  const vector<vector<int> > apart = bondsApart(neighbours(mol));

  //  The drawn torsion of each group, moved to the nearest of its set, is
  //  choice 0; the others follow.
  vector<vector<double> > sets;
  for (const Group& g : groups) {
    const double now = torsion(mol.xyz, g.ref, g.a, g.b, g.end);
    vector<double> t = g.torsions;
    std::sort(t.begin(), t.end(), [now](double x, double y) {
      return fabs(remainder(x - now, 360)) < fabs(remainder(y - now, 360));
    });
    sets.push_back(t);
  }
  const size_t n = groups.size();
  //  Tried combinations are bounded too: each costs a check of all pairs.
  const int tries = 20 * std::max(1, most);
  int tried = 0;
  vector<int> choice(n, 0);
  std::function<bool(size_t, size_t)> visit = [&](size_t from, size_t left) -> bool {
    if (left == 0) {
      if ((int)out.xyz.size() >= most || tried++ >= tries) {
        out.limited = true;
        return false;
      }
      Coords xyz = mol.xyz;
      for (size_t i = 0; i < n; i++) turn(xyz, groups[i], sets[i][choice[i]]);
      if (clash(mol, xyz, apart)) { out.clashing++; return true; }
      for (const Coords& o : out.xyz)
        if (sameShape(mol, xyz, o, 0.02)) { out.duplicate++; return true; }
      out.xyz.push_back(xyz);
      return true;
    }
    for (size_t i = from; i + left <= n; i++)
      for (size_t c = 1; c < sets[i].size(); c++) {
        choice[i] = (int)c;
        const bool on = visit(i + 1, left - 1);
        choice[i] = 0;
        if (!on) return false;
      }
    return true;
  };
  for (size_t turned = 0; turned <= n; turned++)
    if (!visit(0, turned)) break;
  return out;
}

vector<Rotamer> rank(const Molecule& mol, const vector<Group>& groups,
                     vector<Rotamer> relaxed)
{
  const vector<vector<int> > apart = bondsApart(neighbours(mol));
  std::stable_sort(relaxed.begin(), relaxed.end(),
                   [](const Rotamer& a, const Rotamer& b) { return a.energy < b.energy; });
  vector<Rotamer> out;
  for (Rotamer& r : relaxed) {
    if (!std::isfinite(r.energy) || !sameBonds(mol, r.xyz, apart)) continue;
    bool known = false;
    for (const Rotamer& o : out)
      if (fabs(o.energy - r.energy) < 0.5 && sameShape(mol, o.xyz, r.xyz, 0.15))
        known = true;
    if (known) continue;
    r.torsions.clear();
    for (const Group& g : groups)
      r.torsions.push_back(torsion(r.xyz, g.ref, g.a, g.b, g.end));
    out.push_back(r);
  }
  for (size_t i = out.size(); i-- > 0; ) out[i].energy -= out[0].energy;
  return out;
}

string describe(const vector<Group>& groups, const Rotamer& r)
{
  string s;
  for (size_t i = 0; i < groups.size() && i < r.torsions.size(); i++) {
    int t = (int)lround(r.torsions[i]);
    if (t == -180) t = 180;
    s += (i ? ", " : "") + groups[i].name + " " + std::to_string(t) + "\xC2\xB0";
  }
  return s;
}

string xyzText(const Molecule& mol, const Coords& xyz)
{
  string s = std::to_string(xyz.size()) + "\n\n";
  char line[120];
  for (size_t i = 0; i < xyz.size(); i++) {
    snprintf(line, sizeof line, "%-2s %14.8f %14.8f %14.8f\n",
             mol.symbols[i].c_str(), xyz[i][0], xyz[i][1], xyz[i][2]);
    s += line;
  }
  return s;
}

bool readXtbopt(const string& path, size_t atoms, Coords& xyz, double& kJ)
{
  std::ifstream in(path.c_str());
  string line;
  bool found = false;
  while (std::getline(in, line)) {
    size_t n = 0;
    std::istringstream(line) >> n;
    if (n != atoms || !std::getline(in, line)) return found;
    const size_t at = line.find("energy:");
    if (at == string::npos) return found;
    double e = 0;
    if (!(std::istringstream(line.substr(at + 7)) >> e)) return found;
    Coords c(n);
    string el;
    for (size_t i = 0; i < n; i++)
      if (!std::getline(in, line) ||
          !(std::istringstream(line) >> el >> c[i][0] >> c[i][1] >> c[i][2]))
        return found;
    xyz = c;
    kJ = e * KJ_PER_HARTREE;
    found = true;
  }
  return found;
}

} // namespace rotamers
