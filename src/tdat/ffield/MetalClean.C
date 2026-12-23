#include "tdat/MetalClean.H"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "tdat/TPerTab.H"

using std::set;
using std::string;
using std::vector;

static const double DEG = M_PI / 180;
// Contacts below this part of the van der Waals distance count as a clash.
static const double CONTACT = 0.85;
static const double TOO_CLOSE = 0.72;
// A bend of 10 degrees at the metal costs about 2 kcal/mol, in kcal/mol/rad^2.
static const double HOLD = 150.0;

// Above this the pairs cost too much, and it is a protein or a solid: only the
// angles at the metal are held.
static const int MAX_ATOMS = 600;

static bool isTransitionMetal(int z)
{
  return (z >= 21 && z <= 30) || (z >= 39 && z <= 48) || (z >= 57 && z <= 80) ||
         (z >= 89 && z <= 112);
}

static double contactRadius(const string& e)
{
  static const std::map<string, double> r = {
    {"H", 1.10}, {"C", 1.70}, {"N", 1.55}, {"O", 1.52}, {"F", 1.47},
    {"P", 1.80}, {"S", 1.80}, {"Cl", 1.75}, {"Br", 1.85}, {"I", 1.98}};
  std::map<string, double>::const_iterator it = r.find(e);
  return it == r.end() ? 1.9 : it->second;
}

static double cosAngle(const double* a, const double* o, const double* b)
{
  double u = 0, v = 0, uv = 0;
  for (int k = 0; k < 3; k++) {
    double p = a[k] - o[k], q = b[k] - o[k];
    u += p * p;
    v += q * q;
    uv += p * q;
  }
  if (u < 1e-8 || v < 1e-8) return 1;
  return std::max(-1.0, std::min(1.0, uv / sqrt(u * v)));
}

MetalClean::MetalClean(const vector<TAtm*>& atoms, const vector<bool>& mask)
{
  int n = atoms.size();
  bool any = false;
  for (int i = 0; i < n && !any; i++) any = isTransitionMetal(atoms[i]->atomicNumber());
  if (!any) return;

  TPerTab tab;
  vector<vector<double> > order(n);
  p_nb.resize(n);
  for (int i = 0; i < n; i++) {
    int z = atoms[i]->atomicNumber();
    bool atom = z > 0 && z != tab.nubAtom();
    p_symbol.push_back(atoms[i]->atomicSymbol());
    p_covalent.push_back(atom ? tab.covalentRadius(z) : 0);
    p_radius.push_back(atom && !isTransitionMetal(z) ? contactRadius(p_symbol[i]) : 0);
    vector<TBond*> list = atoms[i]->bondList();
    for (size_t b = 0; b < list.size(); b++) {
      if (list[b]->order() > 0 && list[b]->order() < 0.3) continue;   // H bond
      int j = list[b]->atom1()->index();
      if (j == i) j = list[b]->atom2()->index();
      p_nb[i].push_back(j);
      order[i].push_back(list[b]->order());
    }
  }
  for (int i = 0; i < n; i++) {
    if (!isTransitionMetal(atoms[i]->atomicNumber())) continue;
    Metal m = {i, vector<int>(), true};
    for (size_t b = 0; b < p_nb[i].size(); b++)
      if (order[i][b] >= 1.0) m.donors.push_back(p_nb[i][b]);
      else m.held = false;              // a pi ligand: no polyhedron to name
    if (m.donors.size() >= 2) p_metals.push_back(m);
  }
  if (p_metals.empty()) return;
  findPolyhedra(atoms);
  if (n > MAX_ATOMS) return;
  findTurns(order, mask);
  findRings();
  findContacts();
}

set<int> MetalClean::heldMetals() const
{
  set<int> s;
  for (const Metal& m : p_metals) if (m.held) s.insert(m.atom);
  return s;
}

/**
 * The angles to hold: those of the ideal polyhedron nearest to the drawing,
 * or the drawn ones when it resembles none (more than six donors, eta2 pairs).
 */
void MetalClean::findPolyhedra(const vector<TAtm*>& atoms)
{
  typedef vector<vector<double> > Dirs;
  const double t = 1 / sqrt(3.0), h = sqrt(0.75), pr = sqrt(3.0 / 7), pz = sqrt(4.0 / 7);
  const vector<Dirs> shapes = {
    {{1, 0, 0}, {-1, 0, 0}},
    {{1, 0, 0}, {-0.5, h, 0}, {-0.5, -h, 0}},
    {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}},
    {{t, t, t}, {t, -t, -t}, {-t, t, -t}, {-t, -t, t}},
    {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}},
    {{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-0.5, h, 0}, {-0.5, -h, 0}},
    {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}},
    {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}},
    {{pz, 0, pr}, {-0.5 * pz, h * pz, pr}, {-0.5 * pz, -h * pz, pr},
     {pz, 0, -pr}, {-0.5 * pz, h * pz, -pr}, {-0.5 * pz, -h * pz, -pr}}};
  const double origin[3] = {0, 0, 0};

  for (const Metal& m : p_metals) {
    if (!m.held) continue;
    int n = m.donors.size();
    const double* o = atoms[m.atom]->coordinates();
    vector<vector<double> > drawn(n, vector<double>(n, 0)), best;
    for (int i = 0; i < n; i++)
      for (int j = 0; j < n; j++)
        if (i != j)
          drawn[i][j] = acos(cosAngle(atoms[m.donors[i]]->coordinates(), o,
                                      atoms[m.donors[j]]->coordinates()));
    best = drawn;
    double least = pow(25 * DEG, 2) * n * (n - 1) / 2;
    for (const Dirs& s : shapes) {
      if ((int)s.size() != n) continue;
      vector<vector<double> > a(n, vector<double>(n, 0));
      for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++)
          if (i != j) a[i][j] = acos(cosAngle(&s[i][0], origin, &s[j][0]));
      vector<int> perm(n);
      for (int i = 0; i < n; i++) perm[i] = i;
      do {
        double sum = 0;
        for (int i = 0; i < n && sum < least; i++)
          for (int j = 0; j < i; j++) sum += pow(a[perm[i]][perm[j]] - drawn[i][j], 2);
        if (sum >= least) continue;
        least = sum;
        for (int i = 0; i < n; i++)
          for (int j = 0; j < n; j++) best[i][j] = a[perm[i]][perm[j]];
      } while (std::next_permutation(perm.begin(), perm.end()));
    }
    for (int i = 0; i < n; i++)
      for (int j = 0; j < i; j++)
        p_angles.push_back({m.donors[i], m.atom, m.donors[j], best[i][j]});
  }
}

/// The atoms reached from `to` without the bond from-to; empty in a ring.
vector<int> MetalClean::side(int from, int to) const
{
  vector<bool> seen(p_nb.size(), false);
  vector<int> list(1, to);
  seen[to] = true;
  for (size_t k = 0; k < list.size(); k++)
    for (int j : p_nb[list[k]]) {
      if (j == from) {
        if (list[k] != to) return vector<int>();
        continue;
      }
      if (!seen[j]) { seen[j] = true; list.push_back(j); }
    }
  return list;
}

/// Single bonds near a metal that a ligand, or a part of one, can turn about.
void MetalClean::findTurns(const vector<vector<double> >& order, const vector<bool>& mask)
{
  // Three bonds out from the metal: M-P, P-C and, in a carbene, N-C.
  set<std::pair<int, int> > done;
  for (const Metal& m : p_metals) {
    vector<int> shell(1, m.atom);
    set<int> seen(shell.begin(), shell.end());
    for (int depth = 0; depth < 3; depth++) {
      vector<int> next;
      for (int from : shell)
        for (size_t b = 0; b < p_nb[from].size(); b++) {
          int to = p_nb[from][b];
          if (seen.insert(to).second) next.push_back(to);
          if (!done.insert({from, to}).second || done.count({to, from})) continue;
          double o = order[from][b];
          if (o < 1.0 || (depth && o > 1.2) || p_nb[to].size() < 2) continue;
          Turn t = {from, to, side(from, to)};
          bool free = t.moving.size() > 1;
          for (int i : t.moving) {
            if (!mask.empty() && !mask[i]) free = false;
            for (const Metal& other : p_metals) if (other.atom == i) free = false;
          }
          if (free) p_turns.push_back(t);
        }
      shell = next;
    }
  }
}

/// Rings of up to seven atoms, each once.
void MetalClean::findRings()
{
  set<vector<int> > found;
  for (int a = 0; a < (int)p_nb.size(); a++)
    for (int b : p_nb[a]) {
      if (b < a || p_radius[a] == 0 || p_radius[b] == 0) continue;
      std::map<int, int> back;                   // shortest way from b to a
      vector<int> list(1, b);
      vector<int> level(1, 1);
      back[b] = -1;
      bool closed = false;
      for (size_t k = 0; k < list.size() && level[k] < 7 && !closed; k++)
        for (int j : p_nb[list[k]]) {
          if ((list[k] == b && j == a) || back.count(j) || p_radius[j] == 0) continue;
          back[j] = list[k];
          list.push_back(j);
          level.push_back(level[k] + 1);
          if (j == a) { closed = true; break; }
        }
      if (!closed) continue;
      vector<int> ring;
      for (int j = a; j >= 0; j = back[j]) ring.push_back(j);
      vector<int> key(ring);
      std::sort(key.begin(), key.end());
      if (found.insert(key).second) p_rings.push_back(ring);
    }
}

/**
 * Pairs that must keep apart. The sites after the atoms are the ring centres:
 * without them a bond through a ring is a minimum of the repulsion.
 */
void MetalClean::findContacts()
{
  int n = p_nb.size(), m = p_rings.size();
  for (int i = 0; i < n; i++) {
    if (p_radius[i] == 0) continue;
    set<int> near;
    near.insert(i);
    for (int step = 0; step < 3; step++) {
      set<int> more(near);
      for (int k : near) more.insert(p_nb[k].begin(), p_nb[k].end());
      near.swap(more);
    }
    for (int j = i + 1; j < n; j++)
      if (p_radius[j] > 0 && !near.count(j))
        p_contacts.push_back({i, j, pow(CONTACT * (p_radius[i] + p_radius[j]), 2)});
    for (int r = 0; r < m; r++) {
      bool apart = true;
      for (int k : p_rings[r]) if (near.count(k)) apart = false;
      if (apart) p_contacts.push_back({i, n + r, pow(p_symbol[i] == "H" ? 2.3 : 3.0, 2)});
    }
  }
}

double MetalClean::clash(const vector<double>& s, const vector<Pair>& pairs, double limit) const
{
  double e = 0;
  for (const Pair& p : pairs) {
    const double *a = &s[3 * p.i], *b = &s[3 * p.j];
    double x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    double d2 = x * x + y * y + z * z;
    if (d2 >= p.reach2) continue;
    double f = 1 - d2 / p.reach2;
    e += f * f;
    if (e >= limit) break;
  }
  return e;
}

static void rotate(vector<double>& s, const vector<int>& moving, int from, int to, double angle)
{
  double u[3], o[3], l = 0;
  for (int k = 0; k < 3; k++) {
    o[k] = s[3 * to + k];
    u[k] = o[k] - s[3 * from + k];
    l += u[k] * u[k];
  }
  if (l < 1e-8) return;
  l = sqrt(l);
  for (int k = 0; k < 3; k++) u[k] /= l;
  double c = cos(angle), sn = sin(angle);
  for (int i : moving) {
    double* p = &s[3 * i];
    double v[3] = {p[0] - o[0], p[1] - o[1], p[2] - o[2]};
    double d = (v[0] * u[0] + v[1] * u[1] + v[2] * u[2]) * (1 - c);
    double w[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2],
                   u[0] * v[1] - u[1] * v[0]};
    for (int k = 0; k < 3; k++) p[k] = o[k] + c * v[k] + sn * w[k] + d * u[k];
  }
}

/**
 * One bond at a time is turned to where the repulsion is least, from the
 * drawing and, while atoms still collide, from other fixed starts. The work is
 * counted in pairs, not seconds, so that the result is the same everywhere.
 */
void MetalClean::untangle(double* xyz) const
{
  int n = p_nb.size(), m = p_rings.size();
  vector<double> s(xyz, xyz + 3 * n);
  s.resize(3 * (n + m), 0.0);
  for (int r = 0; r < m; r++)
    for (int i : p_rings[r])
      for (int k = 0; k < 3; k++) s[3 * (n + r) + k] += xyz[3 * i + k] / p_rings[r].size();

  // Only what a turn moves against the rest changes with it.
  vector<Turn> turns(p_turns);
  vector<vector<Pair> > pairs(turns.size());
  vector<bool> any(p_contacts.size(), false);
  for (size_t t = 0; t < turns.size(); t++) {
    vector<bool> in(n + m, false);
    for (int i : p_turns[t].moving) in[i] = true;
    for (int r = 0; r < m; r++)
      if (in[p_rings[r][0]] && in[p_rings[r][1]]) {
        in[n + r] = true;
        turns[t].moving.push_back(n + r);
      }
    for (size_t p = 0; p < p_contacts.size(); p++)
      if (in[p_contacts[p].i] != in[p_contacts[p].j]) {
        pairs[t].push_back(p_contacts[p]);
        any[p] = true;
      }
  }
  vector<Pair> all;
  for (size_t p = 0; p < p_contacts.size(); p++) if (any[p]) all.push_back(p_contacts[p]);

  const double GOOD = 0.05, NONE = 1e30;       // GOOD: one contact 10 % short
  double best = clash(s, all, NONE);
  if (best < GOOD) return;
  vector<double> start(s), found(s);
  double work = 0;
  unsigned long state = 305;
  for (int round = 0; round < 40 && best >= GOOD && work < 2.5e8; round++) {
    s = start;
    if (round)
      for (const Turn& t : turns) {
        state = (state * 1103515245UL + 12345UL) & 0x7fffffffUL;
        rotate(s, t.moving, t.from, t.to, 2 * M_PI * (state >> 8) / (0x7fffffffUL >> 8));
      }
    double e = clash(s, all, NONE), before;
    do {
      before = e;
      for (size_t t = 0; t < turns.size(); t++) {
        double here = clash(s, pairs[t], NONE), low = here, move = 0;
        if (here == 0) continue;
        vector<double> trial(s);
        for (int k = 1; k < 24; k++) {
          rotate(trial, turns[t].moving, turns[t].from, turns[t].to, 15 * DEG);
          double c = clash(trial, pairs[t], low);
          if (c < low) { low = c; move = 15 * DEG * k; }
        }
        for (double step = 5 * DEG; step > 1.5 * DEG; step /= 2) {
          double centre = move;
          for (int sign = -1; sign <= 1; sign += 2) {
            trial = s;
            rotate(trial, turns[t].moving, turns[t].from, turns[t].to, centre + sign * step);
            double c = clash(trial, pairs[t], low);
            if (c < low) { low = c; move = centre + sign * step; }
          }
        }
        work += 28.0 * pairs[t].size();
        if (move != 0) rotate(s, turns[t].moving, turns[t].from, turns[t].to, move);
        e += low - here;
      }
    } while (before - e > 0.02 * before && e >= GOOD && work < 2.5e8);
    if (e < best) { best = e; found = s; }
  }
  std::copy(found.begin(), found.begin() + 3 * n, xyz);
}

double MetalClean::energy(const double* xyz) const
{
  double e = 0;
  for (const Held& h : p_angles) {
    double d = acos(cosAngle(xyz + 3 * h.a, xyz + 3 * h.metal, xyz + 3 * h.b)) - h.theta;
    e += 0.5 * HOLD * d * d;
  }
  return e;
}

void MetalClean::forces(const double* xyz, vector<double>& force) const
{
  for (const Held& h : p_angles) {
    const double *a = xyz + 3 * h.a, *o = xyz + 3 * h.metal, *b = xyz + 3 * h.b;
    double u[3], v[3], lu = 0, lv = 0;
    for (int k = 0; k < 3; k++) {
      u[k] = a[k] - o[k];
      v[k] = b[k] - o[k];
      lu += u[k] * u[k];
      lv += v[k] * v[k];
    }
    lu = sqrt(lu);
    lv = sqrt(lv);
    if (lu < 1e-4 || lv < 1e-4) continue;
    double c = cosAngle(a, o, b), t = acos(c);
    // At 180 degrees sin is 0, but so is the bend of a trans pair.
    double g = HOLD * (t - h.theta) / std::max(sin(t), 1e-3);
    for (int k = 0; k < 3; k++) {
      double fa = g * (v[k] / lv - c * u[k] / lu) / lu;
      double fb = g * (u[k] / lu - c * v[k] / lv) / lv;
      force[3 * h.a + k] += fa;
      force[3 * h.b + k] += fb;
      force[3 * h.metal + k] -= fa + fb;
    }
  }
}

/// Bonds that pass through the middle of a ring of another part.
int MetalClean::threaded(const double* xyz) const
{
  int hits = 0;
  for (const vector<int>& ring : p_rings) {
    double mid[3] = {0, 0, 0}, nrm[3] = {0, 0, 0};
    int n = ring.size();
    for (int i : ring) for (int k = 0; k < 3; k++) mid[k] += xyz[3 * i + k] / n;
    double radius = 0;
    for (int j = 0; j < n; j++) {
      const double *p = xyz + 3 * ring[j], *q = xyz + 3 * ring[(j + 1) % n];
      double r = 0;
      for (int k = 0; k < 3; k++) {
        int x = (k + 1) % 3, y = (k + 2) % 3;
        nrm[k] += (p[x] - mid[x]) * (q[y] - mid[y]) - (p[y] - mid[y]) * (q[x] - mid[x]);
        r += pow(p[k] - mid[k], 2);
      }
      radius += sqrt(r) / n;
    }
    double l = sqrt(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
    if (l < 1e-6) continue;
    for (int i = 0; i < (int)p_nb.size(); i++)
      for (int j : p_nb[i]) {
        if (j < i || p_radius[i] == 0 || p_radius[j] == 0 ||
            std::count(ring.begin(), ring.end(), i) ||
            std::count(ring.begin(), ring.end(), j)) continue;
        double a = 0, b = 0, d2 = 0;
        for (int k = 0; k < 3; k++) {
          a += (xyz[3 * i + k] - mid[k]) * nrm[k] / l;
          b += (xyz[3 * j + k] - mid[k]) * nrm[k] / l;
        }
        if (a * b >= 0) continue;
        for (int k = 0; k < 3; k++)
          d2 += pow(xyz[3 * i + k] + a / (a - b) * (xyz[3 * j + k] - xyz[3 * i + k]) - mid[k], 2);
        if (d2 < 0.8 * radius * radius) hits++;
      }
  }
  return hits;
}

string MetalClean::crowdedNote(const double* xyz) const
{
  int n = p_nb.size();
  for (const Metal& m : p_metals) {
    // The ligands of this metal only: a clash elsewhere is not its doing.
    vector<bool> mine(n, false);
    double longest = 0;
    int atMetal = 0;
    for (int d : m.donors) {
      if (p_covalent[d] == 0) continue;
      atMetal++;
      // side() is empty for a chelate, so walk without crossing the metal.
      vector<int> part(1, d);
      mine[d] = true;
      for (size_t k = 0; k < part.size(); k++)
        for (int j : p_nb[part[k]])
          if (j != m.atom && !mine[j]) { mine[j] = true; part.push_back(j); }
      double r = 0;
      for (int k = 0; k < 3; k++) r += pow(xyz[3 * d + k] - xyz[3 * m.atom + k], 2);
      longest = std::max(longest, sqrt(r) / (p_covalent[d] + p_covalent[m.atom]));
    }
    if (atMetal < 2) continue;
    double closest = 1e9;
    int ci = -1, cj = -1;
    for (const Pair& p : p_contacts) {
      if (p.j >= n || !mine[p.i] || !mine[p.j]) continue;
      double d2 = 0;
      for (int k = 0; k < 3; k++) d2 += pow(xyz[3 * p.i + k] - xyz[3 * p.j + k], 2);
      if (d2 / p.reach2 < closest) { closest = d2 / p.reach2; ci = p.i; cj = p.j; }
    }
    bool close = ci >= 0 && sqrt(closest) * CONTACT < TOO_CLOSE;
    // A long bond alone may be the element's own; with contacts it is not.
    bool stretched = longest >= 1.2 && closest < 1;
    if (!close && !stretched && !threaded(xyz)) continue;
    char s[400];
    string why = "";
    if (close) {
      double d2 = 0;
      for (int k = 0; k < 3; k++) d2 += pow(xyz[3 * ci + k] - xyz[3 * cj + k], 2);
      snprintf(s, sizeof s, " (%s%d and %s%d are only %.2f \xC3\x85 apart)", p_symbol[ci].c_str(),
               ci + 1, p_symbol[cj].c_str(), cj + 1, sqrt(d2));
      why = s;
    } else if (stretched) {
      why = " (its bonds are stretched)";
    }
    snprintf(s, sizeof s, "%s%d is overcrowded: its %d ligands do not fit around it%s, and this "
             "is the best structure Clean found. ", p_symbol[m.atom].c_str(), m.atom + 1,
             atMetal, why.c_str());
    return s;
  }
  return "";
}
