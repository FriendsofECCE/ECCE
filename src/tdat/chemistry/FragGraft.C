#include "tdat/FragGraft.H"
#include "tdat/Smiles.H"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <queue>
#include <sstream>

using namespace std;

namespace FragGraft {

namespace {

const double PI = 3.14159265358979323846;

Vec sub(const Vec& a, const Vec& b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
Vec add(const Vec& a, const Vec& b) { return {a[0]+b[0], a[1]+b[1], a[2]+b[2]}; }
Vec mul(const Vec& a, double s) { return {a[0]*s, a[1]*s, a[2]*s}; }
double dot(const Vec& a, const Vec& b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
Vec cross(const Vec& a, const Vec& b)
{
   return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
}
double norm(const Vec& a) { return sqrt(dot(a, a)); }
Vec unit(const Vec& a) { double n = norm(a); return n > 0 ? mul(a, 1/n) : a; }

// Rodrigues rotation of p about the axis through o along unit k.
Vec rotate(const Vec& p, const Vec& o, const Vec& k, double ang)
{
   Vec v = sub(p, o);
   double c = cos(ang), s = sin(ang);
   Vec r = add(add(mul(v, c), mul(cross(k, v), s)), mul(k, dot(k, v)*(1-c)));
   return add(o, r);
}

vector<vector<int> > adjacency(size_t n, const vector<Bond>& bonds)
{
   vector<vector<int> > adj(n);
   for (const Bond& b : bonds) {
      adj[b.a].push_back(b.b);
      adj[b.b].push_back(b.a);
   }
   return adj;
}

}


bool smilesTo3D(const string& smiles, Mol& mol, string& err)
{
   string smi = smiles;
   smi.erase(remove_if(smi.begin(), smi.end(), [](char c) {
      return c == '"' || c == '\n' || c == '\r'; }), smi.end());
   Smiles::Graph g;
   if (!Smiles::parse(smi, g, err)) return false;
   Smiles::Built b;
   if (!Smiles::build3D(g, b, err)) return false;
   mol = Mol();
   mol.el = b.el;
   mol.charge = b.charge;
   mol.dummy = b.dummy;
   for (const auto& x : b.xyz) mol.xyz.push_back({x[0], x[1], x[2]});
   for (const auto& bd : b.bonds) mol.bonds.push_back({bd.a, bd.b, bd.order});
   return true;
}


Vec placeBeside(const vector<Vec>& existing, const vector<Vec>& addv, double gap)
{
   if (existing.empty() || addv.empty()) return {0, 0, 0};
   double hiX = existing[0][0], loX = addv[0][0];
   Vec c = {0, 0, 0};
   for (const Vec& p : existing) hiX = max(hiX, p[0]);
   for (const Vec& p : addv) loX = min(loX, p[0]);
   for (const Vec& p : existing) c = add(c, p);
   c = mul(c, 1.0 / existing.size());
   Vec cn = {0, 0, 0};
   for (const Vec& p : addv) cn = add(cn, p);
   cn = mul(cn, 1.0 / addv.size());
   // Along x past the existing atoms, centred on the same y and z.
   return {hiX + gap - loX, c[1] - cn[1], c[2] - cn[2]};
}


double torsionDeg(const Vec& a, const Vec& b, const Vec& c, const Vec& d)
{
   Vec b1 = sub(b, a), b2 = sub(c, b), b3 = sub(d, c);
   Vec n1 = cross(b1, b2), n2 = cross(b2, b3);
   double y = dot(cross(n1, n2), unit(b2)), x = dot(n1, n2);
   return atan2(y, x) * 180.0 / PI;
}


bool groupBehind(const vector<vector<int> >& adj, int A, int G, vector<int>& group)
{
   group.clear();
   vector<char> seen(adj.size(), 0);
   queue<int> q;
   q.push(G);
   seen[G] = 1;
   seen[A] = 1;
   while (!q.empty()) {
      int i = q.front();
      q.pop();
      group.push_back(i);
      for (int j : adj[i]) {
         if (j == A && i != G) return false;     // back to A: a ring
         if (!seen[j]) { seen[j] = 1; q.push(j); }
      }
   }
   return true;
}


bool chooseAttachment(const vector<vector<int> >& adj, int G, int& A)
{
   size_t best = 0;
   bool tie = false, found = false;
   for (int a : adj[G]) {
      vector<int> g;
      if (!groupBehind(adj, a, G, g)) continue;
      if (!found || g.size() < best) { best = g.size(); A = a; found = true; tie = false; }
      else if (g.size() == best) tie = true;
   }
   return found && !tie;
}


void extendTorsions(Mol& mol)
{
   const size_t n = mol.el.size();
   vector<vector<int> > adj = adjacency(n, mol.bonds);
   auto heavy = [&](int i) { return mol.el[i] != "H"; };
   // Breadth-first from atom 0, so each bond is met before the bonds
   // beyond it.
   vector<int> order, depth(n, -1);
   queue<int> q;
   if (n) { q.push(0); depth[0] = 0; }
   while (!q.empty()) {
      int i = q.front();
      q.pop();
      order.push_back(i);
      for (int j : adj[i]) if (depth[j] < 0) { depth[j] = depth[i] + 1; q.push(j); }
   }
   for (int p : order) {
      for (int o : adj[p]) {
         if (depth[o] != depth[p] + 1 && !(depth[o] == depth[p] && o > p)) continue;
         if (!heavy(p) || !heavy(o)) continue;
         double ord = 0;
         for (const Bond& b : mol.bonds)
            if ((b.a == p && b.b == o) || (b.a == o && b.b == p)) ord = b.order;
         if (ord != 1.0) continue;
         vector<int> far;
         if (!groupBehind(adj, p, o, far)) continue;      // ring bond
         int ra = -1, rd = -1;
         for (int j : adj[p]) if (j != o && heavy(j)) { ra = j; break; }
         for (int j : adj[o]) if (j != p && heavy(j)) { rd = j; break; }
         if (ra < 0 || rd < 0) continue;
         double phi = torsionDeg(mol.xyz[ra], mol.xyz[p], mol.xyz[o], mol.xyz[rd]);
         double delta = (180.0 - phi) * PI / 180.0;
         Vec k = unit(sub(mol.xyz[o], mol.xyz[p]));
         for (int i : far) mol.xyz[i] = rotate(mol.xyz[i], mol.xyz[p], k, delta);
      }
   }
}


vector<Vec> graft(const vector<Vec>& frag, int attach, int dummy,
                  const Vec& anchor, const Vec& u, double L,
                  const vector<Vec>& rest, double stepDeg,
                  double *bestAngle, double *bestMinDist)
{
   // Turn (attach - dummy) onto u: rotation about their cross product.
   const Vec from = unit(sub(frag[attach], frag[dummy]));
   const Vec to = unit(u);
   Vec axis = cross(from, to);
   double s = norm(axis), c = dot(from, to);
   vector<Vec> out(frag.size());
   const Vec target = add(anchor, mul(to, L));
   for (size_t i = 0; i < frag.size(); i++) {
      Vec v = sub(frag[i], frag[attach]);
      if (s > 1e-9) v = rotate(v, {0, 0, 0}, mul(axis, 1/s), atan2(s, c));
      else if (c < 0) {                 // opposite: half turn about any normal
         Vec perp = fabs(from[0]) < 0.9 ? Vec{1, 0, 0} : Vec{0, 1, 0};
         v = rotate(v, {0, 0, 0}, unit(cross(from, perp)), PI);
      }
      out[i] = add(target, v);
   }
   double bestA = 0, bestD = -1;
   const int steps = max(1, (int)floor(360.0 / stepDeg + 0.5));
   for (int k = 0; k < steps; k++) {
      double ang = 2 * PI * k / steps, dmin = 1e30;
      for (size_t i = 0; i < out.size(); i++) {
         if ((int)i == dummy || (int)i == attach) continue;
         Vec p = rotate(out[i], target, to, ang);
         for (const Vec& r : rest) dmin = min(dmin, norm(sub(p, r)));
      }
      if (dmin > bestD + 1e-9) { bestD = dmin; bestA = ang; }
   }
   for (size_t i = 0; i < out.size(); i++) out[i] = rotate(out[i], target, to, bestA);
   if (bestAngle) *bestAngle = bestA * 180.0 / PI;
   if (bestMinDist) *bestMinDist = bestD;
   return out;
}

string molToText(const Mol& m)
{
   ostringstream os;
   os.precision(10);
   for (size_t i = 0; i < m.el.size(); i++)
      os << m.el[i] << ' ' << (i < m.charge.size() ? m.charge[i] : 0) << ' '
         << m.xyz[i][0] << ' ' << m.xyz[i][1] << ' ' << m.xyz[i][2] << '\n';
   for (const Bond& b : m.bonds) os << "b " << b.a << ' ' << b.b << ' ' << b.order << '\n';
   os << "h " << m.dummy << '\n';
   return os.str();
}


bool molFromText(const string& text, Mol& m, string& err)
{
   m = Mol();
   istringstream in(text);
   string line;
   while (getline(in, line)) {
      istringstream ls(line);
      string w;
      if (!(ls >> w)) continue;
      if (w == "b") {
         Bond b;
         if (!(ls >> b.a >> b.b >> b.order)) { err = "bad bond line"; return false; }
         m.bonds.push_back(b);
      } else if (w == "h") {
         if (!(ls >> m.dummy)) { err = "bad join line"; return false; }
      } else {
         int q; Vec v;
         if (!(ls >> q >> v[0] >> v[1] >> v[2])) { err = "bad atom line"; return false; }
         m.el.push_back(w); m.charge.push_back(q); m.xyz.push_back(v);
      }
   }
   const int n = (int)m.el.size();
   for (const Bond& b : m.bonds)
      if (b.a < 0 || b.b < 0 || b.a >= n || b.b >= n) { err = "bond outside the atoms"; return false; }
   if (m.dummy < 0 || m.dummy >= n || m.el[m.dummy] != "H") {
      err = "the join must be a hydrogen";
      return false;
   }
   return true;
}


vector<int> joinHydrogens(const Mol& m)
{
   vector<int> nb(m.el.size(), 0);
   for (const Bond& b : m.bonds) { nb[b.a]++; nb[b.b]++; }
   vector<int> out;
   for (size_t i = 0; i < m.el.size(); i++)
      if (m.el[i] == "H" && nb[i] == 1) out.push_back((int)i);
   return out;
}


int defaultJoinHydrogen(const Mol& m)
{
   const vector<int> hs = joinHydrogens(m);
   if (hs.empty()) return -1;
   for (int h : hs)
      for (const Bond& b : m.bonds) {
         int o = b.a == h ? b.b : (b.b == h ? b.a : -1);
         if (o >= 0 && m.el[o] == "C") return h;
      }
   return hs[0];
}


bool cutGroup(const Mol& w, int first, Mol& f, vector<int>& removed, int& join,
              double& order, string& err)
{
   const int n = (int)w.el.size();
   f = Mol();
   removed.clear();
   join = -1;
   order = 0;
   if (first < 0 || first >= n) { err = "There is no such atom."; return false; }
   const vector<vector<int> > adj = adjacency(n, w.bonds);
   if (adj[first].empty()) {
      err = "That atom is not bonded to anything.";
      return false;
   }
   const bool chosen = chooseAttachment(adj, first, join);
   // A ring CH can only be cut at its hydrogen, which leaves no fragment.
   if (!chosen || (w.el[join] == "H" && adj[join].size() == 1 && adj[first].size() > 1)) {
      bool cuts = false;
      vector<int> g;
      for (int a : adj[first]) cuts = cuts || (w.el[a] != "H" && groupBehind(adj, a, first, g));
      err = cuts ? "The molecule can be cut on two sides of that atom, with equal "
                   "groups. Choose an atom at the end of the molecule."
                 : "That atom is in a ring, so it is not a group that can be removed. "
                   "Choose a hydrogen or the first atom of a side group.";
      join = -1;
      return false;
   }
   groupBehind(adj, join, first, removed);
   for (const Bond& b : w.bonds)
      if ((b.a == first && b.b == join) || (b.b == first && b.a == join)) order = b.order;
   vector<int> keep, map(n, -1);
   groupBehind(adj, first, join, keep);
   sort(keep.begin(), keep.end());
   for (int i : keep) {
      map[i] = (int)f.el.size();
      f.el.push_back(w.el[i]);
      f.xyz.push_back(w.xyz[i]);
      f.charge.push_back(i < (int)w.charge.size() ? w.charge[i] : 0);
   }
   for (const Bond& b : w.bonds)
      if (map[b.a] >= 0 && map[b.b] >= 0) f.bonds.push_back({map[b.a], map[b.b], b.order});
   f.dummy = (int)f.el.size();
   f.el.push_back("H");
   f.xyz.push_back(w.xyz[first]);
   f.charge.push_back(0);
   f.bonds.push_back({map[join], f.dummy, 1.0});
   return true;
}


int atomNamed(const vector<string>& el, const string& text, string& err)
{
   string sym, num;
   for (char c : text) {
      if (isspace((unsigned char)c)) continue;
      if (isdigit((unsigned char)c)) num += c;
      else if (isalpha((unsigned char)c) && num.empty())
         sym += sym.empty() ? toupper((unsigned char)c) : tolower((unsigned char)c);
      else { num.clear(); break; }
   }
   const long i = num.empty() || num.size() > 7 ? 0 : atol(num.c_str());
   if (i < 1) { err = "Give the atom as in the picture, for example H5."; return -1; }
   if (i > (long)el.size()) {
      err = "There is no atom " + num + ": the structure has " +
            to_string(el.size()) + " atoms.";
      return -1;
   }
   if (!sym.empty() && sym != el[i-1]) {
      err = "Atom " + num + " is " + el[i-1] + num + ", not " + sym + num + ".";
      return -1;
   }
   return (int)i - 1;
}

}
