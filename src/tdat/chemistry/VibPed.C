#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cmath>
#include <map>
#include <set>
#include <sstream>

#include "tdat/TPerTab.H"
#include "tdat/VibPed.H"
#include "util/VibFrequency.H"

using std::map;
using std::set;

namespace {

typedef vector<double> Vec;
typedef vector<Vec> Mat;

const char *DASH = "\xe2\x80\x93";
//  sqrt(hartree/(bohr^2 amu)) as a wavenumber.
const double TO_CM = 5140.4871;
const double LINEAR_DEG = 170.0;

double dot(const Vec& a, const Vec& b)
{
   double s = 0.0;
   for (size_t i = 0; i < a.size(); i++) s += a[i]*b[i];
   return s;
}

string num(double v, int decimals)
{
   std::ostringstream o;
   o.setf(std::ios::fixed);
   o.precision(decimals);
   o << v;
   return o.str();
}

struct V3 { double c[3]; };
V3 sub(const V3& a, const V3& b)
{ V3 r; for (int k = 0; k < 3; k++) r.c[k] = a.c[k]-b.c[k]; return r; }
double dot3(const V3& a, const V3& b)
{ return a.c[0]*b.c[0]+a.c[1]*b.c[1]+a.c[2]*b.c[2]; }
double len(const V3& a) { return sqrt(dot3(a, a)); }
V3 cross3(const V3& a, const V3& b)
{
   V3 r = {{ a.c[1]*b.c[2]-a.c[2]*b.c[1], a.c[2]*b.c[0]-a.c[0]*b.c[2],
             a.c[0]*b.c[1]-a.c[1]*b.c[0] }};
   return r;
}

//  Eigenvalues (ascending) and eigenvectors (rows of v) of a symmetric matrix.
void jacobi(Mat a, Vec& w, Mat& v)
{
   const size_t n = a.size();
   v.assign(n, Vec(n, 0.0));
   for (size_t i = 0; i < n; i++) v[i][i] = 1.0;
   double scale = 0.0;
   for (size_t i = 0; i < n; i++) scale += dot(a[i], a[i]);
   for (int sweep = 0; sweep < 60; sweep++) {
      double off = 0.0;
      for (size_t i = 0; i < n; i++)
         for (size_t j = 0; j < i; j++) off += a[i][j]*a[i][j];
      if (off <= 1e-26*scale) break;
      for (size_t p = 0; p + 1 < n; p++)
         for (size_t q = p + 1; q < n; q++) {
            if (a[p][q] == 0.0) continue;
            const double th = (a[q][q]-a[p][p])/(2*a[p][q]);
            const double t = (th >= 0 ? 1.0 : -1.0)/(fabs(th)+sqrt(th*th+1));
            const double c = 1/sqrt(t*t+1), s = t*c;
            for (size_t k = 0; k < n; k++) {
               const double x = a[k][p], y = a[k][q];
               a[k][p] = c*x-s*y; a[k][q] = s*x+c*y;
            }
            for (size_t k = 0; k < n; k++) {
               const double x = a[p][k], y = a[q][k];
               a[p][k] = c*x-s*y; a[q][k] = s*x+c*y;
            }
            for (size_t k = 0; k < n; k++) {
               const double x = v[p][k], y = v[q][k];
               v[p][k] = c*x-s*y; v[q][k] = s*x+c*y;
            }
         }
   }
   vector< pair<double, size_t> > order;
   for (size_t i = 0; i < n; i++) order.push_back(std::make_pair(a[i][i], i));
   std::sort(order.begin(), order.end());
   Mat u(n);
   w.assign(n, 0.0);
   for (size_t i = 0; i < n; i++) { w[i] = order[i].first; u[i] = v[order[i].second]; }
   v.swap(u);
}

double wavenumber(double lambda)
{
   return lambda < 0 ? -TO_CM*sqrt(-lambda) : TO_CM*sqrt(lambda);
}

struct Row { string name; Vec b; };
typedef map<int, double> Combo;      // ligand -> coefficient

//  Finds the coordinates.  fail holds the sentence when there is no set.
class Builder
{
  public:
   Builder(const VibInput& in, const vector<int>& z) : p_in(in), p_z(z), p_n(z.size()) {}
   vector<Row> rows;
   string fail;

   bool build(const TPerTab& pt);
   bool wholeLinear() const { return p_wholeLinear; }

  private:
   const VibInput& p_in;
   const vector<int>& p_z;
   int p_n;
   vector< vector<int> > p_nbr;
   vector< pair<int,int> > p_bonds;
   vector< vector<int> > p_rings;
   vector< vector<int> > p_ringsOf;     // per atom
   vector<bool> p_linear;               // two bonds in one line
   Vec p_score;
   bool p_wholeLinear;

   V3 at(int a) const
   { V3 r = {{ p_in.coords[3*a], p_in.coords[3*a+1], p_in.coords[3*a+2] }}; return r; }
   //  The \x01 marks an atom number: VibPed::compute strips it from the names
   //  and, with the digits, from the kinds under which equivalent rows add up.
   string nm(int a) const
   { std::ostringstream o; o << p_in.elements[a] << '\x01' << a+1; return o.str(); }
   string nm(int a, int b) const { return nm(std::min(a,b)) + DASH + nm(std::max(a,b)); }
   //  The hydrogen last: C2-H5, whichever comes first in the structure.
   string arm(int centre, int a) const { return nm(centre) + DASH + nm(a); }
   string nm(int a, int c, int b) const
   { return nm(std::min(a,b)) + DASH + nm(c) + DASH + nm(std::max(a,b)); }

   double angle(int a, int c, int b) const
   {
      const V3 u = sub(at(a), at(c)), v = sub(at(b), at(c));
      return acos(std::max(-1.0, std::min(1.0, dot3(u,v)/(len(u)*len(v)))))*180/M_PI;
   }
   bool tied(int a, int b) const { return fabs(p_score[a]-p_score[b]) < 2e-3; }

   void add(const string& name, const Vec& b) { Row r; r.name = name; r.b = b; rows.push_back(r); }
   static void put(Vec& b, int a, const V3& v, double f)
   { for (int k = 0; k < 3; k++) b[3*a+k] += f*v.c[k]; }
   void bend(Vec& b, int a, int c, int d, double f) const;
   void torsion(Vec& b, int i, int j, int k, int l, double f) const;
   void outOfPlane(Vec& b, int c, const vector<int>& l) const;

   bool connect(const TPerTab& pt);
   bool findRings();
   vector<int> canonical(vector<int> a) const;
   bool centre(int c);
   void three(int c);
   void four(int c);
   void linearCentre(int c);
   void ring(size_t r);
   void fusions();
   void torsions();
   //  CH2, NO2, CO2-: named as a group.
   bool pairOfEnds(int a, int b) const
   { return p_z[a] == p_z[b] && p_nbr[a].size() == 1 && p_nbr[b].size() == 1; }
   int cls(int a) const { return 100*p_z[a] + (int)p_nbr[a].size(); }
   bool sameRing(int a, int b, int c) const;
   string group(int c, const vector<int>& y) const;
};

void Builder::bend(Vec& b, int a, int c, int d, double f) const
{
   V3 u = sub(at(a), at(c)), v = sub(at(d), at(c));
   const double lu = len(u), lv = len(v);
   for (int k = 0; k < 3; k++) { u.c[k] /= lu; v.c[k] /= lv; }
   const double cs = dot3(u, v), sn = sqrt(std::max(1e-12, 1-cs*cs));
   for (int k = 0; k < 3; k++) {
      const double da = (cs*u.c[k]-v.c[k])/(lu*sn), dd = (cs*v.c[k]-u.c[k])/(lv*sn);
      b[3*a+k] += f*da; b[3*d+k] += f*dd; b[3*c+k] -= f*(da+dd);
   }
}

//  j and k need not be bonded: over a linear chain they are its two ends.
void Builder::torsion(Vec& b, int i, int j, int k, int l, double f) const
{
   const V3 F = sub(at(i), at(j)), G = sub(at(j), at(k)), H = sub(at(l), at(k));
   const V3 A = cross3(F, G), B = cross3(H, G);
   const double g = len(G), a2 = dot3(A, A), b2 = dot3(B, B);
   const double fg = dot3(F, G), hg = dot3(H, G);
   put(b, i, A, -f*g/a2);
   put(b, l, B, f*g/b2);
   put(b, j, A, f*(g/a2 + fg/(a2*g)));
   put(b, j, B, -f*hg/(b2*g));
   put(b, k, B, f*(hg/(b2*g) - g/b2));
   put(b, k, A, -f*fg/(a2*g));
}

//  Height of the centre over the plane of its three neighbours: the same
//  coordinate for a planar centre (out-of-plane) and a pyramidal one
//  (umbrella), so nothing jumps between the two.
void Builder::outOfPlane(Vec& b, int c, const vector<int>& l) const
{
   const V3 u = sub(at(l[1]), at(l[0])), v = sub(at(l[2]), at(l[0])), h = sub(at(c), at(l[0]));
   V3 n = cross3(u, v);
   const double a = len(n);
   for (int k = 0; k < 3; k++) n.c[k] /= a;
   //  The foot of the centre in barycentric coordinates of the triangle.
   const double w1 = dot3(cross3(h, v), n)/a, w2 = dot3(cross3(u, h), n)/a;
   put(b, c, n, 1.0);
   put(b, l[1], n, -w1);
   put(b, l[2], n, -w2);
   put(b, l[0], n, -(1-w1-w2));
}

bool Builder::connect(const TPerTab& pt)
{
   vector<VibBond> bonds = p_in.bonds;
   if (bonds.empty())
      for (int a = 0; a < p_n; a++)
         for (int b = a+1; b < p_n; b++)
            if (len(sub(at(a), at(b))) <
                1.2*(pt.covalentRadius(p_z[a]) + pt.covalentRadius(p_z[b]))) {
               VibBond v = { a, b, 1.0 };
               bonds.push_back(v);
            }
   set< pair<int,int> > seen;
   p_nbr.assign(p_n, vector<int>());
   for (size_t i = 0; i < bonds.size(); i++) {
      const int a = std::min(bonds[i].a, bonds[i].b), b = std::max(bonds[i].a, bonds[i].b);
      if (a < 0 || b >= p_n || a == b) continue;
      if (bonds[i].order > 0 && bonds[i].order < 0.9) continue;     // hydrogen bonds
      if (!seen.insert(std::make_pair(a, b)).second) continue;
      p_bonds.push_back(std::make_pair(a, b));
      p_nbr[a].push_back(b); p_nbr[b].push_back(a);
   }
   vector<int> part(p_n, -1);
   int parts = 0;
   for (int s = 0; s < p_n; s++) {
      if (part[s] >= 0) continue;
      vector<int> todo(1, s);
      part[s] = parts;
      while (!todo.empty()) {
         const int a = todo.back(); todo.pop_back();
         for (size_t i = 0; i < p_nbr[a].size(); i++)
            if (part[p_nbr[a][i]] < 0) { part[p_nbr[a][i]] = parts; todo.push_back(p_nbr[a][i]); }
      }
      parts++;
   }
   if (parts > 1) {
      std::ostringstream o;
      o << "the structure is " << parts << " molecules without bonds between them";
      fail = o.str();
      return false;
   }
   return true;
}

//  The smallest rings, one for each closed loop of bonds.
bool Builder::findRings()
{
   p_ringsOf.assign(p_n, vector<int>());
   const int want = (int)p_bonds.size() - p_n + 1;
   if (want <= 0) return true;
   vector< vector<int> > found;
   set< vector<int> > seen;
   for (size_t e = 0; e < p_bonds.size(); e++) {
      const int a = p_bonds[e].first, b = p_bonds[e].second;
      vector<int> dist(p_n, -1), queue(1, a);
      dist[a] = 0;
      for (size_t i = 0; i < queue.size(); i++)
         for (size_t k = 0; k < p_nbr[queue[i]].size(); k++) {
            const int q = p_nbr[queue[i]][k];
            if ((queue[i] == a && q == b) || dist[q] >= 0) continue;
            dist[q] = dist[queue[i]] + 1;
            queue.push_back(q);
         }
      if (dist[b] < 0) continue;
      //  One shortest way back is enough where a set exists at all: in
      //  systems with several, ring() and fusions() refuse the structure.
      vector<int> path(1, b);
      while (path.back() != a) {
         const int c = path.back();
         for (size_t k = 0; k < p_nbr[c].size(); k++) {
            const int q = p_nbr[c][k];
            if (dist[q] == dist[c]-1 && !(c == b && q == a)) { path.push_back(q); break; }
         }
      }
      vector<int> key = path;
      std::sort(key.begin(), key.end());
      if (seen.insert(key).second) found.push_back(path);
   }
   if ((int)found.size() != want) {
      fail = "its rings form a cage or share more than one bond";
      return false;
   }
   p_rings = found;
   for (size_t r = 0; r < p_rings.size(); r++)
      for (size_t i = 0; i < p_rings[r].size(); i++) p_ringsOf[p_rings[r][i]].push_back((int)r);
   for (int a = 0; a < p_n; a++)
      if (p_ringsOf[a].size() > 2) {
         fail = "atom " + nm(a) + " belongs to more than two rings";
         return false;
      }
   return true;
}

//  An order that does not depend on the numbering: by element and
//  surroundings, first an atom that has no equivalent among them (it lies on
//  the local symmetry plane or axis).
vector<int> Builder::canonical(vector<int> a) const
{
   for (size_t i = 0; i < a.size(); i++)
      for (size_t k = i+1; k < a.size(); k++)
         if (tied(a[i], a[k]) ? a[k] < a[i] : p_score[a[k]] > p_score[a[i]]) std::swap(a[i], a[k]);
   for (size_t i = 0; i < a.size(); i++) {
      bool alone = true;
      for (size_t k = 0; k < a.size(); k++) if (k != i && tied(a[i], a[k])) alone = false;
      if (alone) { std::rotate(a.begin(), a.begin()+i, a.begin()+i+1); break; }
   }
   return a;
}

bool Builder::sameRing(int a, int b, int c) const
{
   for (size_t i = 0; i < p_ringsOf[c].size(); i++) {
      const vector<int>& r = p_rings[p_ringsOf[c][i]];
      if (std::find(r.begin(), r.end(), a) != r.end() &&
          std::find(r.begin(), r.end(), b) != r.end()) return true;
   }
   return false;
}

//  "CH3 (C1)", "CF2 (C4)"; for unlike ligands the atoms themselves.
string Builder::group(int c, const vector<int>& y) const
{
   bool same = true;
   for (size_t i = 1; i < y.size(); i++) if (p_z[y[i]] != p_z[y[0]]) same = false;
   std::ostringstream o;
   if (same) o << p_in.elements[c] << p_in.elements[y[0]] << y.size() << " (" << nm(c) << ")";
   else {
      o << nm(c) << "(";
      for (size_t i = 0; i < y.size(); i++) o << (i ? "," : "") << nm(y[i]);
      o << ")";
   }
   return o.str();
}

void Builder::three(int c)
{
   vector<int> l = canonical(p_nbr[c]);
   //  The arm against which the other two bend: the ring substituent, the
   //  only hydrogen, the ligand unlike the other two, a terminal atom.
   int axis = -1, ringPair = 0;
   for (int i = 0; i < 3; i++)
      if (sameRing(l[(i+1)%3], l[(i+2)%3], c)) { ringPair++; axis = i; }
   if (ringPair > 1) return;            // two fused rings: nothing left at this atom
   if (axis < 0) {
      int nh = 0, h = -1;
      for (int i = 0; i < 3; i++) if (p_z[l[i]] == 1) { nh++; h = i; }
      if (nh == 1) axis = h;
      for (int i = 0; i < 3 && axis < 0; i++)
         if (cls(l[(i+1)%3]) == cls(l[(i+2)%3]) && cls(l[i]) != cls(l[(i+1)%3])) axis = i;
      const bool same = cls(l[0]) == cls(l[1]) && cls(l[1]) == cls(l[2]);
      for (int i = 0; i < 3 && axis < 0 && !same; i++) if (p_nbr[l[i]].size() == 1) axis = i;
      if (same) {
         const string g = group(c, l) + " bend";
         Vec d(3*p_n, 0.0), e(3*p_n, 0.0), o(3*p_n, 0.0);
         bend(d, l[1], c, l[2], 2); bend(d, l[0], c, l[1], -1); bend(d, l[0], c, l[2], -1);
         bend(e, l[0], c, l[1], 1); bend(e, l[0], c, l[2], -1);
         add(g, d); add(g, e);
         outOfPlane(o, c, l);
         const double sum = angle(l[0],c,l[1])+angle(l[1],c,l[2])+angle(l[0],c,l[2]);
         add(group(c, l) + (sum > 350 ? " out-of-plane bend" : " umbrella"), o);
         return;
      }
      if (axis < 0) axis = 0;
   }
   const int x = l[axis], y1 = l[(axis+1)%3], y2 = l[(axis+2)%3];
   if (!ringPair) {
      Vec s(3*p_n, 0.0);
      bend(s, y1, c, y2, 2); bend(s, x, c, y1, -1); bend(s, x, c, y2, -1);
      const bool h2 = pairOfEnds(y1, y2);
      vector<int> y; y.push_back(y1); y.push_back(y2);
      add(h2 ? group(c, y) + " scissor" : nm(y1, c, y2) + " bend", s);
   }
   Vec r(3*p_n, 0.0), o(3*p_n, 0.0);
   bend(r, x, c, y1, 1); bend(r, x, c, y2, -1);
   outOfPlane(o, c, l);
   const double sum = angle(x,c,y1)+angle(y1,c,y2)+angle(x,c,y2);
   const bool planar = sum > 350;
   if (pairOfEnds(y1, y2)) {
      vector<int> y; y.push_back(y1); y.push_back(y2);
      add(group(c, y) + " rock", r);
      add(group(c, y) + " wag", o);
   } else {
      add(arm(c, x) + (planar ? " in-plane bend" : " bend"), r);
      add(arm(c, x) + (planar ? " out-of-plane bend" : " wag"), o);
   }
}

void Builder::four(int c)
{
   const vector<int> l = canonical(p_nbr[c]);
   int nh = 0;
   for (int i = 0; i < 4; i++) if (p_z[l[i]] == 1) nh++;

   vector< pair<int,int> > ringPairs;
   for (int i = 0; i < 4; i++)
      for (int k = i+1; k < 4; k++)
         if (sameRing(l[i], l[k], c)) ringPairs.push_back(std::make_pair(i, k));

   const bool same = cls(l[0])==cls(l[1]) && cls(l[1])==cls(l[2]) && cls(l[2])==cls(l[3]);
   if (ringPairs.empty() && same) {
      static const int pair[3][4] = { {0,1,2,3}, {0,2,1,3}, {0,3,1,2} };
      const string g = group(c, l) + " bend";
      Vec e1(3*p_n, 0.0), e2(3*p_n, 0.0);
      for (int s = 0; s < 3; s++) {
         const int *p = pair[s];
         Vec t(3*p_n, 0.0);
         bend(t, l[p[0]], c, l[p[1]], 1); bend(t, l[p[2]], c, l[p[3]], -1);
         add(g, t);
         for (int h = 0; h < 2; h++) {
            bend(e1, l[p[2*h]], c, l[p[2*h+1]], s == 0 ? 2 : -1);
            if (s) bend(e2, l[p[2*h]], c, l[p[2*h+1]], s == 1 ? 1 : -1);
         }
      }
      add(g, e1); add(g, e2);
      return;
   }

   //  One ligand against three: a methyl group and its axis, or the only
   //  hydrogen and the rest.
   int axis = -1;
   vector<int> y, x;
   if (ringPairs.size() == 2 &&
       ringPairs[0].first != ringPairs[1].first && ringPairs[0].first != ringPairs[1].second &&
       ringPairs[0].second != ringPairs[1].first && ringPairs[0].second != ringPairs[1].second) {
      y.push_back(l[ringPairs[0].first]); y.push_back(l[ringPairs[0].second]);     // spiro
   } else if (ringPairs.size() >= 2) {
      //  A carbon shared by two rings: the ligand outside both rings, whose
      //  two bends are all that is left here.
      for (int i = 0; i < 4; i++) {
         bool in = false;
         for (size_t k = 0; k < ringPairs.size(); k++)
            if (ringPairs[k].first == i || ringPairs[k].second == i) in = true;
         if (!in) axis = i;
      }
   } else if (ringPairs.size() == 1) {
      for (int i = 0; i < 4; i++)
         if (i != ringPairs[0].first && i != ringPairs[0].second) y.push_back(l[i]);
   } else if (nh == 1 || nh == 3) {
      for (int i = 0; i < 4; i++) if ((p_z[l[i]] == 1) == (nh == 1)) axis = i;
   } else if (nh == 2) {
      for (int i = 0; i < 4; i++) if (p_z[l[i]] == 1) y.push_back(l[i]);
   } else {
      map<int, vector<int> > k;
      for (int i = 0; i < 4; i++) k[cls(l[i])].push_back(i);
      for (map<int, vector<int> >::iterator it = k.begin(); it != k.end(); ++it) {
         if (it->second.size() == 3)
            for (int i = 0; i < 4; i++) if (cls(l[i]) != it->first) axis = i;
         if (it->second.size() == 2 && y.empty())
            for (int i = 0; i < 2; i++) y.push_back(l[it->second[i]]);
      }
      if (axis < 0 && y.empty()) axis = k.begin()->second[0];
   }

   if (axis >= 0) {
      const int a = l[axis];
      vector<int> t;
      for (int i = 0; i < 4; i++) if (i != axis) t.push_back(l[i]);
      t = canonical(t);
      Vec r1(3*p_n, 0.0), r2(3*p_n, 0.0);
      bend(r1, a, c, t[0], 2); bend(r1, a, c, t[1], -1); bend(r1, a, c, t[2], -1);
      bend(r2, a, c, t[1], 1); bend(r2, a, c, t[2], -1);
      const bool methyl = p_z[t[0]] == p_z[t[1]] && p_z[t[1]] == p_z[t[2]] &&
                          p_nbr[t[0]].size() == 1 && p_nbr[t[1]].size() == 1 &&
                          p_nbr[t[2]].size() == 1;
      if (ringPairs.empty()) {
         Vec s(3*p_n, 0.0), d1(3*p_n, 0.0), d2(3*p_n, 0.0);
         for (int i = 0; i < 3; i++) {
            const int j = (i+1)%3, k = (i+2)%3;
            bend(s, t[j], c, t[k], 1); bend(s, a, c, t[i], -1);
            bend(d1, t[j], c, t[k], i == 0 ? 2 : -1);
            if (i) bend(d2, t[j], c, t[k], i == 1 ? 1 : -1);
         }
         const string g = group(c, t);
         add(g + " umbrella", s);
         add(g + (methyl ? " deformation" : " bend"), d1);
         add(g + (methyl ? " deformation" : " bend"), d2);
      }
      const string rn = methyl ? group(c, t) + " rock" : arm(c, a) + " bend";
      add(rn, r1); add(rn, r2);
      return;
   }

   //  Two against two.
   for (int i = 0; i < 4; i++) if (l[i] != y[0] && l[i] != y[1]) x.push_back(l[i]);
   const string g = group(c, y);
   if (ringPairs.size() < 2) {
      Vec s(3*p_n, 0.0);
      bend(s, y[0], c, y[1], 1);
      add(pairOfEnds(y[0], y[1]) ? g + " scissor" : nm(y[0], c, y[1]) + " bend", s);
   }
   if (ringPairs.empty()) {
      Vec s(3*p_n, 0.0);
      bend(s, x[0], c, x[1], 1);
      add(nm(x[0], c, x[1]) + " bend", s);
   }
   static const char *what[3] = { " rock", " wag", " twist" };
   static const int sign[3][4] = { {1,1,-1,-1}, {1,-1,1,-1}, {1,-1,-1,1} };
   for (int k = 0; k < 3; k++) {
      Vec b(3*p_n, 0.0);
      for (int i = 0; i < 2; i++)
         for (int j = 0; j < 2; j++) bend(b, y[i], c, x[j], sign[k][2*i+j]);
      add(g + what[k], b);
   }
}

//  Two bends at right angles.  Their directions follow the shape of the rest
//  of the molecule (in the plane of ketene and out of it), not the frame.
void Builder::linearCentre(int c)
{
   const int a = p_nbr[c][0], d = p_nbr[c][1];
   V3 u = sub(at(d), at(a));
   const double lu = len(u);
   for (int k = 0; k < 3; k++) u.c[k] /= lu;
   V3 e = {{ 0, 0, 0 }};
   int m = 0;
   for (int k = 1; k < 3; k++) if (fabs(u.c[k]) < fabs(u.c[m])) m = k;
   e.c[m] = 1;
   V3 p = cross3(u, e);
   const double lp = len(p);
   for (int k = 0; k < 3; k++) p.c[k] /= lp;
   V3 q = cross3(u, p);
   double pp = 0, qq = 0, pq = 0;
   for (int i = 0; i < p_n; i++) {
      const V3 r = sub(at(i), at(c));
      const double x = dot3(r, p), y = dot3(r, q);
      pp += p_z[i]*x*x; qq += p_z[i]*y*y; pq += p_z[i]*x*y;
   }
   const double th = 0.5*atan2(2*pq, pp-qq);
   const double la = len(sub(at(a), at(c))), ld = len(sub(at(d), at(c)));
   for (int k = 0; k < 2; k++) {
      const double cs = k ? -sin(th) : cos(th), sn = k ? cos(th) : sin(th);
      V3 w;
      for (int t = 0; t < 3; t++) w.c[t] = cs*p.c[t] + sn*q.c[t];
      Vec b(3*p_n, 0.0);
      put(b, a, w, 1/la); put(b, d, w, 1/ld); put(b, c, w, -(1/la+1/ld));
      add(nm(a, c, d) + " linear bend", b);
   }
}

bool Builder::centre(int c)
{
   const vector<int>& l = p_nbr[c];
   if (l.size() < 2) return true;
   if (l.size() > 4) {
      std::ostringstream o;
      o << "atom " << nm(c) << " has " << l.size() << " bonds, and the coordinates are"
        << " only defined for up to four";
      fail = o.str();
      return false;
   }
   if (p_linear[c]) { linearCentre(c); return true; }
   for (size_t i = 0; i < l.size(); i++)
      for (size_t k = i+1; k < l.size(); k++)
         if (angle(l[i], c, l[k]) > LINEAR_DEG) {
            fail = "two of the bonds of atom " + nm(c) + " lie in one line";
            return false;
         }
   if (l.size() == 2) {
      if (!sameRing(l[0], l[1], c)) {
         Vec b(3*p_n, 0.0);
         bend(b, l[0], c, l[1], 1);
         add(nm(l[0], c, l[1]) + " bend", b);
      }
   } else if (l.size() == 3) three(c);
   else four(c);
   return true;
}

//  n-3 in-plane and n-3 torsional combinations of an n-membered ring.
void Builder::ring(size_t r)
{
   vector<int> a = p_rings[r];
   const int n = (int)a.size();
   if (n < 4) return;
   const int start = canonical(a)[0];
   std::rotate(a.begin(), std::find(a.begin(), a.end(), start), a.end());
   string where = "ring";
   if (p_rings.size() > 1) {
      where = "ring ";
      vector<int> s = a;
      std::sort(s.begin(), s.end());
      for (int i = 0; i < n; i++) where += (i ? "," : "") + nm(s[i]);
   }
   for (int m = 2; 2*m <= n; m++)
      for (int part = 0; part < (2*m == n ? 1 : 2); part++) {
         Vec b(3*p_n, 0.0), t(3*p_n, 0.0);
         for (int i = 0; i < n; i++) {
            const double pb = 2*M_PI*m*i/n, pt = 2*M_PI*m*(i+0.5)/n;
            const int i0 = a[(i+n-1)%n], i1 = a[i], i2 = a[(i+1)%n], i3 = a[(i+2)%n];
            bend(b, i0, i1, i2, part ? sin(pb) : cos(pb));
            torsion(t, i0, i1, i2, i3, (part || 2*m == n) ? sin(pt) : cos(pt));
         }
         add(where + " deformation", b);
         add(where + " torsion", t);
      }
}

//  Two rings folding about the bond they share.
void Builder::fusions()
{
   for (size_t e = 0; e < p_bonds.size(); e++) {
      const int f = p_bonds[e].first, g = p_bonds[e].second;
      vector<int> shared;
      for (size_t i = 0; i < p_ringsOf[f].size(); i++)
         if (std::count(p_ringsOf[g].begin(), p_ringsOf[g].end(), p_ringsOf[f][i]))
            shared.push_back(p_ringsOf[f][i]);
      if (shared.size() != 2) continue;
      int end[2][2] = { {-1,-1}, {-1,-1} };         // [ring][at f, at g]
      for (int r = 0; r < 2; r++) {
         const vector<int>& a = p_rings[shared[r]];
         const int n = (int)a.size();
         for (int i = 0; i < n; i++)
            for (int s = 0; s < 2; s++) {
               const int q = a[(i + (s ? 1 : n-1))%n];
               if (a[i] == f && q != g) end[r][0] = q;
               if (a[i] == g && q != f) end[r][1] = q;
            }
      }
      Vec b(3*p_n, 0.0);
      torsion(b, end[0][0], f, g, end[1][1], 1);
      torsion(b, end[1][0], f, g, end[0][1], -1);
      add(nm(f, g) + " fold between rings", b);
   }
}

void Builder::torsions()
{
   for (int j = 0; j < p_n; j++) {
      if (p_linear[j] || p_nbr[j].size() < 2) continue;
      for (size_t t = 0; t < p_nbr[j].size(); t++) {
         //  Over linear atoms to the next bent one: one torsion for the chain.
         int before = j, k = p_nbr[j][t];
         const int first = k;
         while (p_linear[k]) {
            const int next = p_nbr[k][0] == before ? p_nbr[k][1] : p_nbr[k][0];
            before = k; k = next;
         }
         if (k <= j || p_nbr[k].size() < 2) continue;
         bool inRing = false;
         for (size_t i = 0; i < p_ringsOf[j].size(); i++)
            if (std::count(p_ringsOf[k].begin(), p_ringsOf[k].end(), p_ringsOf[j][i])) inRing = true;
         if (inRing) continue;
         Vec b(3*p_n, 0.0);
         for (size_t i = 0; i < p_nbr[j].size(); i++)
            for (size_t l = 0; l < p_nbr[k].size(); l++)
               if (p_nbr[j][i] != first && p_nbr[k][l] != before)
                  torsion(b, p_nbr[j][i], j, k, p_nbr[k][l], 1);
         add(nm(j, k) + " torsion", b);
      }
   }
}

bool Builder::build(const TPerTab& pt)
{
   if (!connect(pt) || !findRings()) return false;
   p_score.assign(p_n, 0.0);
   for (int a = 0; a < p_n; a++) {
      p_score[a] = 1000.0*p_z[a];
      for (int b = 0; b < p_n; b++)
         if (b != a) p_score[a] += 10.0*p_z[b]/(1 + len(sub(at(a), at(b))));
   }
   p_linear.assign(p_n, false);
   p_wholeLinear = true;
   for (int a = 0; a < p_n; a++) {
      if (p_nbr[a].size() == 2 && angle(p_nbr[a][0], a, p_nbr[a][1]) > LINEAR_DEG) {
         p_linear[a] = true;
         if (!p_ringsOf[a].empty()) {
            fail = "the ring through atom " + nm(a) + " is straight there";
            return false;
         }
      }
      if (p_nbr[a].size() > 1 && !p_linear[a]) p_wholeLinear = false;
   }
   for (size_t i = 0; i < p_bonds.size(); i++) {
      const int a = p_bonds[i].first, b = p_bonds[i].second;
      Vec v(3*p_n, 0.0);
      V3 u = sub(at(a), at(b));
      const double l = len(u);
      put(v, a, u, 1/l); put(v, b, u, -1/l);
      //  The hydrogen, then the lighter atom, last.
      const bool swap = p_z[a] == 1 && p_z[b] != 1;
      add((swap ? arm(b, a) : arm(a, b)) + " stretch", v);
   }
   for (int c = 0; c < p_n; c++) if (!centre(c)) return false;
   for (size_t r = 0; r < p_rings.size(); r++) ring(r);
   fusions();
   torsions();
   return true;
}

//  The mass-weighted translations and rotations, orthonormal.
Mat rigidMotions(const Vec& x, const Vec& m)
{
   const size_t N = m.size();
   double com[3] = { 0, 0, 0 }, M = 0;
   for (size_t a = 0; a < N; a++) {
      M += m[a];
      for (int k = 0; k < 3; k++) com[k] += m[a]*x[3*a+k];
   }
   Mat r;
   for (int k = 0; k < 6; k++) {
      Vec v(3*N, 0.0);
      for (size_t a = 0; a < N; a++)
         if (k < 3) v[3*a+k] = sqrt(m[a]);
         else {
            const int i = (k-3+1)%3, j = (k-3+2)%3;
            v[3*a+j] = sqrt(m[a])*(x[3*a+i]-com[i]/M);
            v[3*a+i] = -sqrt(m[a])*(x[3*a+j]-com[j]/M);
         }
      const double before = sqrt(dot(v, v));
      for (int pass = 0; pass < 2; pass++)
         for (size_t j = 0; j < r.size(); j++) {
            const double p = dot(v, r[j]);
            for (size_t i = 0; i < 3*N; i++) v[i] -= p*r[j][i];
         }
      const double l = sqrt(dot(v, v));
      if (l < 1e-6 || l < 0.02*before) continue;
      for (size_t i = 0; i < 3*N; i++) v[i] /= l;
      r.push_back(v);
   }
   return r;
}

bool refuse(VibPedResult& out, const string& why)
{
   out = VibPedResult();
   out.ncoords = 0;
   out.message = "No potential energy distribution: " + why + ".";
   return false;
}

}  // namespace

vector< pair<string, double> > VibPedResult::merged(size_t mode, double minPercent) const
{
   vector< pair<string, double> > r;
   if (mode >= modes.size()) return r;
   const vector<double>& p = modes[mode].percent;
   vector<string> order;
   map<string, double> sum;
   map<string, int> rows;
   for (size_t i = 0; i < p.size(); i++) {
      if (!sum.count(kinds[i])) order.push_back(kinds[i]);
      sum[kinds[i]] += p[i];
      if (fabs(p[i]) > 1e-9) rows[kinds[i]]++;
   }
   for (size_t i = 0; i < order.size(); i++) {
      if (fabs(sum[order[i]]) < minPercent) continue;
      string n = order[i];
      if (rows[order[i]] > 1) { std::ostringstream o; o << " (x" << rows[order[i]] << ")"; n += o.str(); }
      r.push_back(std::make_pair(n, sum[order[i]]));
   }
   std::stable_sort(r.begin(), r.end(),
      [](const pair<string,double>& a, const pair<string,double>& b)
      { return fabs(a.second) > fabs(b.second); });
   return r;
}

static string percentText(double v)
{
   char b[32];
   if (fabs(v) < 1.0) return v < 0 ? "<0 %" : "<1 %";
   snprintf(b, sizeof b, "%.0f %%", v);
   return b;
}

string VibPedResult::item(const pair<string, double>& part)
{
   return part.first + " " + percentText(part.second);
}

string VibPedResult::cell(size_t mode) const
{
   string t;
   const vector< pair<string, double> > p = merged(mode, 1.0);
   for (size_t i = 0; i < p.size() && i < 2; i++)
      t += (i ? "; " : "") + item(p[i]);
   return t;
}

string VibPedResult::rest(size_t mode) const
{
   string t;
   const vector< pair<string, double> > p = merged(mode, 1.0);
   for (size_t i = 2; i < p.size(); i++)
      t += (t.empty() ? "" : "; ") + item(p[i]);
   if (mode < modes.size() && !modes[mode].rigid && fabs(modes[mode].cross) > 10) {
      char b[96];
      snprintf(b, sizeof b, "%scross terms %.0f %%", t.empty() ? "" : "; ", modes[mode].cross);
      t += b;
   }
   return t;
}

bool VibPed::selectionShare(const VibPedResult& r, const vector<int>& atoms, vector<double>& share)
{
   share.assign(r.modes.size(), 0.0);
   if (atoms.size() < 2) return false;
   vector<bool> in;
   for (size_t i = 0; i < r.names.size(); i++) {
      bool all = !r.atoms[i].empty();
      for (size_t k = 0; k < r.atoms[i].size() && all; k++)
         all = std::find(atoms.begin(), atoms.end(), r.atoms[i][k]) != atoms.end();
      in.push_back(all);
   }
   for (size_t m = 0; m < r.modes.size(); m++) {
      if (r.modes[m].rigid) continue;
      for (size_t i = 0; i < in.size(); i++) if (in[i]) share[m] += r.modes[m].percent[i];
   }
   return true;
}

vector< pair<string, double> > VibPedResult::parts(size_t mode, double minPercent) const
{
   vector< pair<string, double> > r;
   if (mode >= modes.size()) return r;
   const vector<double>& p = modes[mode].percent;
   for (size_t i = 0; i < p.size(); i++)
      if (fabs(p[i]) >= minPercent) r.push_back(std::make_pair(names[i], p[i]));
   std::stable_sort(r.begin(), r.end(),
      [](const pair<string,double>& a, const pair<string,double>& b)
      { return fabs(a.second) > fabs(b.second); });
   return r;
}

bool VibPed::compute(const VibInput& in, const vector<double>& masses,
                     const vector<double>& hessian, VibPedResult& out)
{
   const size_t N = in.elements.size(), D = 3*N;
   if (N < 2 || in.coords.size() != D) return refuse(out, "the structure is incomplete");
   const bool triangle = hessian.size() == D*(D+1)/2;
   if (!triangle && hessian.size() != D*D)
      return refuse(out, "the force constants stored do not belong to this number of atoms");
   if (!masses.empty() && masses.size() != N) return refuse(out, "the masses are incomplete");
   TPerTab pt(true);
   vector<int> z(N);
   Vec m(N);
   for (size_t a = 0; a < N; a++) {
      z[a] = pt.atomicNumber(in.elements[a]);
      m[a] = masses.empty() ? pt.atomicWeight(z[a]) : masses[a];
      if (z[a] <= 0 || !(m[a] > 0)) return refuse(out, "an atom has no element or mass");
   }

   Builder q(in, z);
   if (!q.build(pt)) return refuse(out, q.fail);
   const Mat rigid = rigidMotions(in.coords, m);
   const size_t n = q.rows.size();
   const string failed = "no complete set of internal coordinates was found for this structure";
   if (n != D - rigid.size() || q.wholeLinear() != (rigid.size() == 5)) return refuse(out, failed);

   //  Mass-weighted B, rows of unit length: a coordinate's scale does not
   //  change its share, and equal lengths make the rank test meaningful.
   Mat B(n);
   for (size_t i = 0; i < n; i++) {
      B[i] = q.rows[i].b;
      for (size_t k = 0; k < D; k++) B[i][k] /= sqrt(m[k/3]);
      const double l = sqrt(dot(B[i], B[i]));
      if (!(l > 1e-8)) return refuse(out, failed);
      for (size_t k = 0; k < D; k++) B[i][k] /= l;
   }
   Mat G(n, Vec(n)), V;
   Vec w;
   for (size_t i = 0; i < n; i++) for (size_t j = 0; j < n; j++) G[i][j] = dot(B[i], B[j]);
   jacobi(G, w, V);
   if (!(w[0] > 1e-5)) return refuse(out, failed);

   //  G = C C^T; W = C^-1 B is an orthonormal basis of the vibrations.
   Mat C(n, Vec(n, 0.0)), W(n);
   for (size_t i = 0; i < n; i++)
      for (size_t j = 0; j <= i; j++) {
         double v = G[i][j];
         for (size_t k = 0; k < j; k++) v -= C[i][k]*C[j][k];
         C[i][j] = i == j ? sqrt(v) : v/C[j][j];
      }
   for (size_t i = 0; i < n; i++) {
      W[i] = B[i];
      for (size_t k = 0; k < i; k++)
         for (size_t t = 0; t < D; t++) W[i][t] -= C[i][k]*W[k][t];
      for (size_t t = 0; t < D; t++) W[i][t] /= C[i][i];
   }

   Mat H(D, Vec(D)), HW(n, Vec(D)), S(n, Vec(n));
   for (size_t i = 0; i < D; i++)
      for (size_t j = i; j < D; j++) {
         const double h = triangle ? hessian[i*D - i*(i+1)/2 + j]
                                   : 0.5*(hessian[i*D+j]+hessian[j*D+i]);
         H[i][j] = H[j][i] = h/sqrt(m[i/3]*m[j/3]);
      }
   for (size_t i = 0; i < n; i++) for (size_t t = 0; t < D; t++) HW[i][t] = dot(W[i], H[t]);
   for (size_t i = 0; i < n; i++) for (size_t j = 0; j < n; j++) S[i][j] = dot(HW[i], W[j]);
   Vec lam;
   Mat Y;
   jacobi(S, lam, Y);

   //  The same frequencies straight from the Cartesian Hessian: they agree
   //  only if the coordinates describe every vibration.
   {
      Mat P = H;
      for (size_t r = 0; r < rigid.size(); r++)
         for (int side = 0; side < 2; side++)
            for (size_t i = 0; i < D; i++) {
               double p = 0;
               for (size_t j = 0; j < D; j++) p += rigid[r][j]*(side ? P[i][j] : P[j][i]);
               for (size_t j = 0; j < D; j++) (side ? P[i][j] : P[j][i]) -= p*rigid[r][j];
            }
      //  The rigid motions go far above every vibration.
      double top = 1.0;
      for (size_t i = 0; i < D; i++) top += fabs(H[i][i]);
      for (size_t r = 0; r < rigid.size(); r++)
         for (size_t i = 0; i < D; i++)
            for (size_t j = 0; j < D; j++) P[i][j] += top*rigid[r][i]*rigid[r][j];
      Vec cart;
      Mat U;
      jacobi(P, cart, U);
      //  Below 1 cm-1 a wavenumber is the square root of rounding noise.
      for (size_t k = 0; k < n; k++) {
         const double a = wavenumber(cart[k]), b = wavenumber(lam[k]);
         if (!(fabs(a-b) <= 0.1) && !(fabs(a) < 1 && fabs(b) < 1)) return refuse(out, failed);
      }
   }

   //  F = C^-T S C^-1; only its diagonal is needed.
   Vec Fii(n);
   Mat Ci(n, Vec(n, 0.0));
   for (size_t c = 0; c < n; c++)
      for (size_t i = c; i < n; i++) {
         double v = i == c ? 1.0 : 0.0;
         for (size_t k = c; k < i; k++) v -= C[i][k]*Ci[k][c];
         Ci[i][c] = v/C[i][i];
      }
   for (size_t c = 0; c < n; c++) {
      double f = 0;
      for (size_t i = c; i < n; i++)
         for (size_t j = c; j < n; j++) f += Ci[i][c]*S[i][j]*Ci[j][c];
      Fii[c] = f;
   }

   out = VibPedResult();
   out.ncoords = (int)n;
   vector<int> rowOf(n);
   for (size_t i = 0; i < n; i++) {
      string shown, kind;
      const string& raw = q.rows[i].name;
      for (size_t c = 0; c < raw.size(); c++) {
         if (raw[c] == '\x01') {
            while (c + 1 < raw.size() && isdigit((unsigned char)raw[c+1])) shown += raw[++c];
            continue;
         }
         shown += raw[c]; kind += raw[c];
      }
      size_t k = 0;
      while (k < out.names.size() && out.names[k] != shown) k++;
      if (k == out.names.size()) {
         out.names.push_back(shown); out.kinds.push_back(kind);
         out.members.push_back(0); out.atoms.push_back(vector<int>());
      }
      out.members[k]++;
      rowOf[i] = (int)k;
      for (size_t t = 0; t < q.rows[i].b.size(); t++)
         if (fabs(q.rows[i].b[t]) > 1e-8) {
            const int a = (int)(t/3);
            if (std::find(out.atoms[k].begin(), out.atoms[k].end(), a) == out.atoms[k].end())
               out.atoms[k].push_back(a);
         }
   }

   //  Which of our vibrations each listed mode is: both by ascending
   //  frequency, the listed translations and rotations left out.
   vector<int> ours;
   if (in.freqs.empty()) for (size_t k = 0; k < n; k++) ours.push_back((int)k);
   else {
      ours.assign(in.freqs.size(), -1);
      vector< pair<double, size_t> > f;
      for (size_t i = 0; i < in.freqs.size(); i++)
         if (!VibFrequency::isZero(in.freqs[i])) f.push_back(std::make_pair(fabs(in.freqs[i]), i));
      std::sort(f.begin(), f.end());
      if (f.size() > n) f.erase(f.begin(), f.begin() + (f.size()-n));
      if (f.size() != n)
         return refuse(out, "the calculation does not list all the vibrations of the molecule");
      for (size_t i = 0; i < n; i++) f[i].first = in.freqs[f[i].second];
      std::sort(f.begin(), f.end());
      for (size_t k = 0; k < n; k++) {
         const double here = wavenumber(lam[k]), there = f[k].first;
         if (fabs(here-there) > std::max(5.0, 0.01*fabs(there)))
            return refuse(out, "the stored force constants give " + num(here, 1) +
                          " cm\xe2\x81\xbb\xc2\xb9 where the calculation lists " +
                          num(there, 1) + " cm\xe2\x81\xbb\xc2\xb9");
         ours[f[k].second] = (int)k;
      }
   }

   for (size_t i = 0; i < ours.size(); i++) {
      VibPedMode o;
      o.freq = in.freqs.empty() ? 0.0 : in.freqs[i];
      o.imaginary = false;
      o.rigid = ours[i] < 0;
      o.cross = 0.0;
      if (!o.rigid) {
         const size_t k = ours[i];
         o.freq = wavenumber(lam[k]);
         o.imaginary = lam[k] < 0;
         //  Degenerate modes can be combined in any way; take the
         //  combination the calculation lists, which is the one drawn.
         Vec y = Y[k];
         if (i < in.modes.size() && in.modes[i].size() == D) {
            Vec d = in.modes[i], c(n, 0.0);
            for (size_t t = 0; t < D; t++) d[t] *= sqrt(m[t/3]);
            for (size_t j = 0; j < n; j++) {
               if (fabs(wavenumber(lam[j])-o.freq) > 0.5) continue;
               double p = 0;
               for (size_t s = 0; s < n; s++) p += Y[j][s]*dot(W[s], d);
               for (size_t s = 0; s < n; s++) c[s] += p*Y[j][s];
            }
            const double l = sqrt(dot(c, c));
            if (l > 0.5*sqrt(dot(d, d))) for (size_t s = 0; s < n; s++) y[s] = c[s]/l;
         }
         double sum = 0.0;
         o.percent.assign(out.names.size(), 0.0);
         for (size_t c = 0; c < n; c++) {
            double L = 0;
            for (size_t s = 0; s <= c; s++) L += C[c][s]*y[s];
            const double p = 100*Fii[c]*L*L/lam[k];
            o.percent[rowOf[c]] += p;
            sum += p;
         }
         o.cross = 100 - sum;
      }
      out.modes.push_back(o);
   }
   return true;
}
