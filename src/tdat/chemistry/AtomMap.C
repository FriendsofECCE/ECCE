#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <utility>

#include "tdat/AtomMap.H"
#include "tdat/MoFragments.H"

using std::map;
using std::pair;
using std::set;

AtomAlignment::AtomAlignment() : rmsdBefore(0.0), rmsdAfter(0.0)
{
   for (int i = 0; i < 9; i++) R[i] = (i % 4 == 0) ? 1.0 : 0.0;
   t[0] = t[1] = t[2] = 0.0;
}

// ---- Hungarian algorithm (shortest augmenting paths, potentials) ----

vector<int> AtomMap::assign(const vector<double>& cost, int n)
{
   const double INF = 1e300;
   vector<double> u(n+1, 0.0), v(n+1, 0.0);
   vector<int> p(n+1, 0), way(n+1, 0);
   for (int i = 1; i <= n; i++) {
      p[0] = i;
      int j0 = 0;
      vector<double> minv(n+1, INF);
      vector<char> used(n+1, 0);
      do {
         used[j0] = 1;
         const int i0 = p[j0];
         double delta = INF;
         int j1 = 0;
         for (int j = 1; j <= n; j++) {
            if (used[j]) continue;
            const double cur = cost[(i0-1)*n + (j-1)] - u[i0] - v[j];
            if (cur < minv[j]) { minv[j] = cur; way[j] = j0; }
            if (minv[j] < delta) { delta = minv[j]; j1 = j; }
         }
         for (int j = 0; j <= n; j++) {
            if (used[j]) { u[p[j]] += delta; v[j] -= delta; }
            else minv[j] -= delta;
         }
         j0 = j1;
      } while (p[j0] != 0);
      do {
         const int j1 = way[j0];
         p[j0] = p[j1];
         j0 = j1;
      } while (j0);
   }
   vector<int> result(n, 0);
   for (int j = 1; j <= n; j++) if (p[j]) result[p[j]-1] = j-1;
   return result;
}

// ---- symmetric eigenproblems (cyclic Jacobi), n = 3 or 4 ----

// Eigenvalues end up on the diagonal of a, eigenvectors in the columns of v.
static void jacobi(double* a, double* v, int n)
{
   for (int i = 0; i < n; i++)
      for (int j = 0; j < n; j++) v[i*n+j] = (i == j) ? 1.0 : 0.0;
   for (int sweep = 0; sweep < 60; sweep++) {
      double off = 0.0;
      for (int i = 0; i < n; i++)
         for (int j = i+1; j < n; j++) off += a[i*n+j]*a[i*n+j];
      if (off < 1e-30) break;
      for (int p = 0; p < n-1; p++) {
         for (int r = p+1; r < n; r++) {
            if (fabs(a[p*n+r]) < 1e-300) continue;
            const double th = (a[r*n+r] - a[p*n+p]) / (2.0*a[p*n+r]);
            const double t = (th >= 0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th*th + 1.0));
            const double c = 1.0/sqrt(t*t + 1.0), s = t*c;
            for (int k = 0; k < n; k++) {
               const double x = a[k*n+p], y = a[k*n+r];
               a[k*n+p] = c*x - s*y;
               a[k*n+r] = s*x + c*y;
            }
            for (int k = 0; k < n; k++) {
               const double x = a[p*n+k], y = a[r*n+k];
               a[p*n+k] = c*x - s*y;
               a[r*n+k] = s*x + c*y;
            }
            for (int k = 0; k < n; k++) {
               const double x = v[k*n+p], y = v[k*n+r];
               v[k*n+p] = c*x - s*y;
               v[k*n+r] = s*x + c*y;
            }
         }
      }
   }
}

static double rmsdOf(const vector<double>& ref, const vector<double>& mov,
                     const vector<int>& map)
{
   double s = 0.0;
   for (size_t i = 0; i < map.size(); i++)
      for (int k = 0; k < 3; k++) {
         const double d = mov[3*i+k] - ref[3*map[i]+k];
         s += d*d;
      }
   return map.empty() ? 0.0 : sqrt(s/map.size());
}

// Weighted Kabsch; weight[i] == 0 leaves atom i out of the fit.
static AtomAlignment alignWeighted(const vector<double>& ref,
                                   const vector<double>& mov,
                                   const vector<int>& map,
                                   const vector<double>& weight)
{
   AtomAlignment al;
   const size_t n = map.size();
   if (n == 0) return al;
   al.rmsdBefore = rmsdOf(ref, mov, map);

   double cm[3] = {0,0,0}, cr[3] = {0,0,0}, wsum = 0.0;
   for (size_t i = 0; i < n; i++) {
      wsum += weight[i];
      for (int k = 0; k < 3; k++) {
         cm[k] += weight[i]*mov[3*i+k];
         cr[k] += weight[i]*ref[3*map[i]+k];
      }
   }
   for (int k = 0; k < 3; k++) { cm[k] /= wsum; cr[k] /= wsum; }

   double S[3][3] = {{0,0,0},{0,0,0},{0,0,0}};   // S[a][b] = sum m_a r_b
   for (size_t i = 0; i < n; i++)
      for (int a = 0; a < 3; a++)
         for (int b = 0; b < 3; b++)
            S[a][b] += weight[i] * (mov[3*i+a]-cm[a]) * (ref[3*map[i]+b]-cr[b]);

   double N[16] = {
      S[0][0]+S[1][1]+S[2][2], S[1][2]-S[2][1], S[2][0]-S[0][2], S[0][1]-S[1][0],
      S[1][2]-S[2][1], S[0][0]-S[1][1]-S[2][2], S[0][1]+S[1][0], S[2][0]+S[0][2],
      S[2][0]-S[0][2], S[0][1]+S[1][0], -S[0][0]+S[1][1]-S[2][2], S[1][2]+S[2][1],
      S[0][1]-S[1][0], S[2][0]+S[0][2], S[1][2]+S[2][1], -S[0][0]-S[1][1]+S[2][2] };
   double V[16];
   jacobi(N, V, 4);
   int best = 0;
   for (int i = 1; i < 4; i++) if (N[i*4+i] > N[best*4+best]) best = i;
   double q[4];
   double nq = 0.0;
   for (int i = 0; i < 4; i++) { q[i] = V[i*4+best]; nq += q[i]*q[i]; }
   nq = sqrt(nq);
   for (int i = 0; i < 4; i++) q[i] /= nq;
   const double w = q[0], x = q[1], y = q[2], z = q[3];
   const double R[9] = {
      w*w+x*x-y*y-z*z, 2*(x*y-w*z),     2*(x*z+w*y),
      2*(x*y+w*z),     w*w-x*x+y*y-z*z, 2*(y*z-w*x),
      2*(x*z-w*y),     2*(y*z+w*x),     w*w-x*x-y*y+z*z };
   for (int i = 0; i < 9; i++) al.R[i] = R[i];
   for (int a = 0; a < 3; a++)
      al.t[a] = cr[a] - (R[3*a]*cm[0] + R[3*a+1]*cm[1] + R[3*a+2]*cm[2]);

   vector<double> moved(mov);
   AtomMap::apply(al, moved);
   al.rmsdAfter = rmsdOf(ref, moved, map);
   return al;
}

AtomAlignment AtomMap::align(const vector<double>& ref,
                             const vector<double>& mov,
                             const vector<int>& map)
{
   return alignWeighted(ref, mov, map, vector<double>(map.size(), 1.0));
}

// Masses for the mass-weighted fallback: only the ratios matter.
static double massOf(const string& el)
{
   static const char* sym[] = {"H","He","Li","Be","B","C","N","O","F","Ne",
      "Na","Mg","Al","Si","P","S","Cl","Ar","K","Ca","Sc","Ti","V","Cr","Mn",
      "Fe","Co","Ni","Cu","Zn","Ga","Ge","As","Se","Br","Kr"};
   static const double m[] = {1.008,4.003,6.94,9.012,10.81,12.011,14.007,
      15.999,18.998,20.18,22.99,24.305,26.982,28.085,30.974,32.06,35.45,
      39.948,39.098,40.078,44.956,47.867,50.942,51.996,54.938,55.845,58.933,
      58.693,63.546,65.38,69.723,72.63,74.922,78.971,79.904,83.798};
   for (size_t i = 0; i < sizeof(sym)/sizeof(sym[0]); i++)
      if (el == sym[i]) return m[i];
   return 100.0;   // heavier than anything tabulated; rare in these inputs
}

AtomAlignment AtomMap::alignHeavy(const vector<double>& ref,
                                  const vector<double>& mov,
                                  const vector<int>& map,
                                  const vector<string>& movEl)
{
   vector<double> w(map.size());
   int heavy = 0;
   for (size_t i = 0; i < map.size(); i++) {
      const bool h = (movEl[i] == "H" || movEl[i] == "D" || movEl[i] == "T");
      w[i] = h ? 0.0 : 1.0;
      heavy += !h;
   }
   if (heavy < 3)
      for (size_t i = 0; i < map.size(); i++) w[i] = massOf(movEl[i]);
   return alignWeighted(ref, mov, map, w);
}

void AtomMap::apply(const AtomAlignment& a, vector<double>& c)
{
   for (size_t i = 0; i + 2 < c.size(); i += 3) {
      const double x = c[i], y = c[i+1], z = c[i+2];
      for (int r = 0; r < 3; r++)
         c[i+r] = a.R[3*r]*x + a.R[3*r+1]*y + a.R[3*r+2]*z + a.t[r];
   }
}

vector<double> AtomMap::renumber(const vector<double>& c, const vector<int>& m)
{
   vector<double> out(c.size());
   for (size_t i = 0; i < m.size(); i++)
      for (int k = 0; k < 3; k++) out[3*m[i]+k] = c[3*i+k];
   return out;
}

vector<string> AtomMap::renumber(const vector<string>& e, const vector<int>& m)
{
   vector<string> out(e.size());
   for (size_t i = 0; i < m.size(); i++) out[m[i]] = e[i];
   return out;
}

// ---- mapping ----

static double dist2(const vector<double>& a, int i, const vector<double>& b, int j)
{
   double s = 0.0;
   for (int k = 0; k < 3; k++) {
      const double d = a[3*i+k] - b[3*j+k];
      s += d*d;
   }
   return s;
}

namespace {

struct Problem {
   const vector<string>* refEl;
   const vector<string>* movEl;
   const vector<double>* ref;
   const vector<double>* mov;
   vector< vector<int> > refNb, movNb;
   vector<string> refSig, movSig;
   map<string, vector<int> > refBy, movBy;   // element -> atom indices
   // Weights (A^2) of the bonded-neighbour tie-breakers: small against a real
   // displacement, large against numerical noise between equivalent atoms.
   double wSig, wNb;
};

void neighbours(const vector<string>& el, const vector<double>& c,
                vector< vector<int> >& nb, vector<string>& sig)
{
   vector< pair<int,int> > bonds;
   MoFragments::covalentBonds(c, el, bonds);
   nb.assign(el.size(), vector<int>());
   for (size_t b = 0; b < bonds.size(); b++) {
      nb[bonds[b].first].push_back(bonds[b].second);
      nb[bonds[b].second].push_back(bonds[b].first);
   }
   sig.assign(el.size(), string());
   for (size_t i = 0; i < el.size(); i++) {
      vector<string> s;
      for (size_t k = 0; k < nb[i].size(); k++) s.push_back(el[nb[i][k]]);
      std::sort(s.begin(), s.end());
      for (size_t k = 0; k < s.size(); k++) sig[i] += s[k] + ",";
   }
}

// One assignment, per element, with the movers already placed in the
// reference frame.  `prev` (may be empty) is the mapping the neighbour
// consistency term is judged against.
vector<int> assignStep(const Problem& P, const vector<double>& placed,
                       const vector<int>& prev)
{
   vector<int> out(P.movEl->size(), 0);
   for (map<string, vector<int> >::const_iterator e = P.movBy.begin();
        e != P.movBy.end(); ++e) {
      const vector<int>& mi = e->second;
      const vector<int>& ri = P.refBy.find(e->first)->second;
      const int m = (int)mi.size();
      vector<double> cost((size_t)m*m);
      for (int a = 0; a < m; a++) {
         for (int b = 0; b < m; b++) {
            double c = dist2(placed, mi[a], *P.ref, ri[b]);
            if (P.movSig[mi[a]] != P.refSig[ri[b]]) c += P.wSig;
            if (!prev.empty()) {
               set<int> rn(P.refNb[ri[b]].begin(), P.refNb[ri[b]].end());
               for (size_t k = 0; k < P.movNb[mi[a]].size(); k++)
                  if (!rn.count(prev[P.movNb[mi[a]][k]])) c += P.wNb;
            }
            cost[(size_t)a*m + b] = c;
         }
      }
      const vector<int> sol = AtomMap::assign(cost, m);
      for (int a = 0; a < m; a++) out[mi[a]] = ri[sol[a]];
   }
   return out;
}

double sumSq(const vector<double>& ref, const vector<double>& mov,
             const vector<int>& map)
{
   const double r = rmsdOf(ref, mov, map);
   return r*r*map.size();
}

// Alternate superposition and assignment until the assignment is stable.
vector<int> refine(const Problem& P, vector<int> m)
{
   for (int it = 0; it < 100; it++) {
      const AtomAlignment al = AtomMap::align(*P.ref, *P.mov, m);
      vector<double> placed(*P.mov);
      AtomMap::apply(al, placed);
      const vector<int> next = assignStep(P, placed, m);
      if (next == m) break;
      m = next;
   }
   return m;
}

vector<int> orderedByElement(const Problem& P)
{
   vector<int> m(P.movEl->size(), 0);
   for (map<string, vector<int> >::const_iterator e = P.movBy.begin();
        e != P.movBy.end(); ++e) {
      const vector<int>& ri = P.refBy.find(e->first)->second;
      for (size_t k = 0; k < e->second.size(); k++) m[e->second[k]] = ri[k];
   }
   return m;
}

// Start that needs no superposition: match each atom's sorted distances to
// the atoms of every element, a fingerprint of where it sits in the molecule.
vector<int> fingerprintStart(const Problem& P)
{
   const size_t n = P.movEl->size();
   vector<string> elems;
   for (map<string, vector<int> >::const_iterator e = P.movBy.begin();
        e != P.movBy.end(); ++e) elems.push_back(e->first);
   const size_t ne = elems.size();
   vector< vector<double> > fp[2];
   for (int s = 0; s < 2; s++) {
      const vector<double>& c = s ? *P.ref : *P.mov;
      const vector<string>& el = s ? *P.refEl : *P.movEl;
      fp[s].resize(n);
      for (size_t i = 0; i < n; i++) {
         vector< vector<double> > d(ne);
         for (size_t j = 0; j < n; j++) {
            if (j == i) continue;
            const size_t k = std::find(elems.begin(), elems.end(), el[j]) -
                             elems.begin();
            d[k].push_back(sqrt(dist2(c, (int)i, c, (int)j)));
         }
         for (size_t k = 0; k < ne; k++) {
            std::sort(d[k].begin(), d[k].end());
            fp[s][i].insert(fp[s][i].end(), d[k].begin(), d[k].end());
         }
      }
   }
   vector<int> out(n, 0);
   for (map<string, vector<int> >::const_iterator e = P.movBy.begin();
        e != P.movBy.end(); ++e) {
      const vector<int>& mi = e->second;
      const vector<int>& ri = P.refBy.find(e->first)->second;
      const int m = (int)mi.size();
      vector<double> cost((size_t)m*m);
      for (int a = 0; a < m; a++)
         for (int b = 0; b < m; b++) {
            double s = 0.0;
            for (size_t k = 0; k < fp[0][mi[a]].size(); k++) {
               const double d = fp[0][mi[a]][k] - fp[1][ri[b]][k];
               s += d*d;
            }
            cost[(size_t)a*m+b] = s;
         }
      const vector<int> sol = AtomMap::assign(cost, m);
      for (int a = 0; a < m; a++) out[mi[a]] = ri[sol[a]];
   }
   return out;
}

// Principal axes of a structure: centre and right-handed axes (rows).
void principalFrame(const vector<double>& c, double ctr[3], double ax[3][3])
{
   const size_t n = c.size()/3;
   ctr[0] = ctr[1] = ctr[2] = 0;
   for (size_t i = 0; i < n; i++)
      for (int k = 0; k < 3; k++) ctr[k] += c[3*i+k]/n;
   double T[9] = {0}, V[9];
   for (size_t i = 0; i < n; i++)
      for (int a = 0; a < 3; a++)
         for (int b = 0; b < 3; b++)
            T[3*a+b] += (c[3*i+a]-ctr[a])*(c[3*i+b]-ctr[b]);
   jacobi(T, V, 3);
   int ord[3] = {0,1,2};
   std::sort(ord, ord+3, [&](int a, int b){ return T[4*a] > T[4*b]; });
   for (int k = 0; k < 3; k++)
      for (int a = 0; a < 3; a++) ax[k][a] = V[3*a+ord[k]];
   const double det = ax[0][0]*(ax[1][1]*ax[2][2]-ax[1][2]*ax[2][1])
                    - ax[0][1]*(ax[1][0]*ax[2][2]-ax[1][2]*ax[2][0])
                    + ax[0][2]*(ax[1][0]*ax[2][1]-ax[1][1]*ax[2][0]);
   if (det < 0) for (int a = 0; a < 3; a++) ax[2][a] = -ax[2][a];
}

// Starts from the four proper axis-sign choices, then an assignment.
void principalStarts(const Problem& P, vector< vector<int> >& starts)
{
   const size_t n = P.movEl->size();
   if (n < 3) return;
   double cm[3], cr[3], Am[3][3], Ar[3][3];
   principalFrame(*P.mov, cm, Am);
   principalFrame(*P.ref, cr, Ar);
   const double sg[4][3] = {{1,1,1},{1,-1,-1},{-1,1,-1},{-1,-1,1}};
   for (int s = 0; s < 4; s++) {
      vector<double> placed(P.mov->size());
      for (size_t i = 0; i < n; i++) {
         double x[3];
         for (int k = 0; k < 3; k++) {
            x[k] = 0;
            for (int a = 0; a < 3; a++) x[k] += Am[k][a]*((*P.mov)[3*i+a]-cm[a]);
            x[k] *= sg[s][k];
         }
         for (int a = 0; a < 3; a++) {
            double y = cr[a];
            for (int k = 0; k < 3; k++) y += Ar[k][a]*x[k];
            placed[3*i+a] = y;
         }
      }
      starts.push_back(assignStep(P, placed, vector<int>()));
   }
}

} // namespace

// False, with the reason, when the two cannot be the same set of atoms.
static bool sameAtoms(const vector<string>& refEl, const vector<double>& ref,
                      const vector<string>& movEl, const vector<double>& mov,
                      string& error)
{
   if (refEl.size() != movEl.size()) {
      std::ostringstream s;
      s << "The structures have different numbers of atoms ("
        << refEl.size() << " and " << movEl.size() << ").";
      error = s.str();
      return false;
   }
   if (ref.size() != 3*refEl.size() || mov.size() != 3*movEl.size()) {
      error = "Coordinates do not match the element lists.";
      return false;
   }
   std::map<string,int> cr, cm;
   for (size_t i = 0; i < refEl.size(); i++) { cr[refEl[i]]++; cm[movEl[i]]++; }
   if (cr != cm) {
      string diff;
      set<string> all;
      for (std::map<string,int>::iterator i = cr.begin(); i != cr.end(); ++i) all.insert(i->first);
      for (std::map<string,int>::iterator i = cm.begin(); i != cm.end(); ++i) all.insert(i->first);
      for (set<string>::iterator e = all.begin(); e != all.end(); ++e) {
         if (cr[*e] == cm[*e]) continue;
         std::ostringstream s;
         s << (diff.empty() ? "" : ", ") << *e << " " << cr[*e] << " vs " << cm[*e];
         diff += s.str();
      }
      error = "The structures have different elements (" + diff +
                  ", reference vs other).";
      return false;
   }
   return true;
}

// False, with the first atom that differs, unless the elements agree in order.
static bool sameOrder(const vector<string>& refEl, const vector<string>& movEl,
                      string& error)
{
   for (size_t i = 0; i < refEl.size(); i++) {
      if (refEl[i] == movEl[i]) continue;
      std::ostringstream s;
      s << "Atom " << i + 1 << " is " << refEl[i] << " in this calculation and "
        << movEl[i] << " in the picked structure. \"Keep my numbering\" needs "
           "the same elements in the same order: renumber the structure, or "
           "clear the box.";
      error = s.str();
      return false;
   }
   return true;
}

// ---- fewest changed bonds first, distances second (#1541) ----

namespace {

bool isH(const string& el) { return el == "H" || el == "D" || el == "T"; }

// Squared distances and the penalty (A^2) of a centre whose substituents
// would have to pass through each other: more than any sum a rotation saves.
const double HANDED = 25.0;

vector<double> placedBy(const Problem& P, const vector<int>& m)
{
   vector<double> c(*P.mov);
   AtomMap::apply(AtomMap::align(*P.ref, *P.mov, m), c);
   return c;
}

// Hydrogens on an atom: H, D and T counted apart, they never match.
typedef std::array<int,3> HCount;
int isotope(const string& el) { return el == "H" ? 0 : el == "D" ? 1 : 2; }
int difference(const HCount& a, const HCount& b)
{
   return abs(a[0] - b[0]) + abs(a[1] - b[1]) + abs(a[2] - b[2]);
}

struct Candidate {
   vector<int> map;       // moving -> reference, all atoms
   int changes;           // broken + formed bonds
   int handed;            // centres of the opposite handedness
   double sumSq;          // after superposition
   double score() const { return sumSq + HANDED*handed; }
};

class BondMatcher {
 public:
   BondMatcher(const Problem& P) : P(P), n((int)P.refEl->size()), work(0), full(false), fewest(true), cut(false), core(0)
   {
      hostR = hosts(*P.refEl, P.refNb, *P.ref);
      hostM = hosts(*P.movEl, P.movNb, *P.mov);
      hR.assign(n, HCount()); hM.assign(n, HCount());
      for (int i = 0; i < n; i++) {
         if (hostR[i] >= 0) hR[hostR[i]][isotope((*P.refEl)[i])]++;
         if (hostM[i] >= 0) hM[hostM[i]][isotope((*P.movEl)[i])]++;
      }
      skeleton(*P.refEl, P.refNb, skR);
      skeleton(*P.movEl, P.movNb, skM);
      colR = colours(*P.refEl, P.refNb, *P.movEl, P.movNb, 5, colM);
      vector<int> same;
      kindR = colours(*P.refEl, P.refNb, *P.refEl, P.refNb, n, same);
      searchOrder();
   }

   // Every heavy-atom map with the fewest changes, up to a number that the
   // size allows, completed with the hydrogens; best first.  `geo` places the
   // moving structure, only to say which candidate is tried first; `given`
   // (may be empty) is a map to do at least as well as.
   vector<Candidate> solve(const vector<int>& geo, const vector<int>& given)
   {
      const vector<double> placed = placedBy(P, geo);
      work = 0;
      search(placed, 1000000, 1, BUDGET);
      vector<int> upper = found.empty() ? geo : found[0];
      int limit = polish(upper);
      if (!given.empty() && heavyChanges(given) < limit) {
         upper = given;
         limit = heavyChanges(given);
      }
      // The number of changes is fixed first, deepening one bond at a time.
      openCounts();
      work = 0;
      vector< vector<int> > maps;
      for (int k = bound(); k <= limit; k++) {
         search(placed, k, 4000, BUDGET);
         cut |= full;
         if (!found.empty()) { maps = found; break; }
         if (full) { fewest = k == limit; break; }
      }
      if (maps.empty()) {   // no heavy atoms, or too many for one try
         for (int i = 0; i < n; i++) if (isH((*P.movEl)[i])) upper[i] = -1;
         maps.push_back(upper);
      }
      vector<Candidate> out = complete(maps, geo);
      // More equivalent maps than were listed: search again from the best
      // superposition so far, nearest atoms first.
      for (int again = 0; again < 4 && cut; again++) {
         work = 0;
         search(placedBy(P, out[0].map), out[0].changes, 200, BUDGET/4);
         if (found.empty()) break;
         vector<Candidate> more = complete(found, out[0].map);
         const bool better = more[0].changes <= out[0].changes &&
                             more[0].score() < out[0].score() - 1e-6;
         out.insert(out.end(), more.begin(), more.end());
         sort(out);
         if (!better) break;
      }
      return out;
   }
   // After solve(): no map changes fewer bonds; some part was cut short.
   bool isFewest() const { return fewest; }
   bool wasCut() const { return cut; }

   Candidate rate(const vector<int>& m) const
   {
      Candidate c;
      c.map = m;
      vector< pair<int,int> > broken, formed;
      changed(m, broken, formed);
      c.changes = (int)(broken.size() + formed.size());
      const vector<int> inv = inverse(m);
      c.handed = 0;
      for (int i = 0; i < n; i++) c.handed += handedAt(i, m, inv);
      c.sumSq = sumSq(*P.ref, placedBy(P, m), m);
      return c;
   }

   // Bonds of one structure only, in the reference numbering.
   void changed(const vector<int>& m, vector< pair<int,int> >& broken,
                vector< pair<int,int> >& formed) const
   {
      set< pair<int,int> > r, q;
      for (int i = 0; i < n; i++) {
         for (int j : P.refNb[i]) if (i < j) r.insert(pair<int,int>(i, j));
         for (int j : P.movNb[i])
            if (i < j) q.insert(pair<int,int>(std::min(m[i], m[j]), std::max(m[i], m[j])));
      }
      broken.clear(); formed.clear();
      for (const pair<int,int>& b : r) if (!q.count(b)) broken.push_back(b);
      for (const pair<int,int>& b : q) if (!r.count(b)) formed.push_back(b);
   }

   // The changed bonds by the kind of atom, not by its number: equal for two
   // maps that only differ by the symmetry of the reactant.
   vector< vector<int> > kindOfChange(const vector<int>& m) const
   {
      vector< pair<int,int> > b[2];
      changed(m, b[0], b[1]);
      vector< vector<int> > out;
      for (int k = 0; k < 2; k++)
         for (const pair<int,int>& x : b[k]) {
            const int a = kindR[x.first], c = kindR[x.second];
            out.push_back(vector<int>{k, std::min(a, c), std::max(a, c)});
         }
      std::sort(out.begin(), out.end());
      return out;
   }

   static void sort(vector<Candidate>& c)
   {
      std::stable_sort(c.begin(), c.end(), [](const Candidate& a, const Candidate& b) {
         if (a.changes != b.changes) return a.changes < b.changes;
         return a.score() < b.score() - 1e-9;
      });
   }

 private:
   const Problem& P;
   const int n;
   vector<int> hostR, hostM;          // heavy atom a hydrogen sits on, or -1
   vector<HCount> hR, hM;             // hydrogens on each heavy atom
   vector< vector<int> > skR, skM;    // bonds between heavy atoms
   vector<int> colR, colM;            // kind of atom, by its surroundings
   vector<int> kindR;                 // the same over the whole molecule
   vector<int> order;                 // heavy atoms of the moving structure
   // search state
   vector< vector<int> > found;
   vector<int> cur, inv;
   vector<int> elR, elM;              // element numbers
   int nEl;
   vector<int> restBonds, restH;      // reference minus moving, still open
   static const long BUDGET = 30000000;      // places tried
   static const long COMPLETE = 200000000;   // steps for the hydrogens
   long work, stopAt;
   bool full;
   bool fewest, cut;
   size_t most, core, enough;         // the first `core` atoms react

   static vector<int> hosts(const vector<string>& el, const vector< vector<int> >& nb,
                            const vector<double>& c)
   {
      vector<int> h(el.size(), -1);
      for (size_t i = 0; i < el.size(); i++) {
         if (!isH(el[i])) continue;
         double best = 1e300;
         for (int j : nb[i]) {
            const double d = dist2(c, (int)i, c, j);
            if (!isH(el[j]) && d < best) { best = d; h[i] = j; }
         }
      }
      return h;
   }

   static void skeleton(const vector<string>& el, const vector< vector<int> >& nb,
                        vector< vector<int> >& sk)
   {
      sk.assign(el.size(), vector<int>());
      for (size_t i = 0; i < el.size(); i++)
         if (!isH(el[i])) for (int j : nb[i]) if (!isH(el[j])) sk[i].push_back(j);
   }

   // Kinds of atoms by colour refinement, common to both structures; fills cb,
   // returns those of the reference.
   vector<int> colours(const vector<string>& er, const vector< vector<int> >& nr,
                       const vector<string>& em, const vector< vector<int> >& nm,
                       int rounds, vector<int>& cb) const
   {
      vector<string> a(er), b(em);
      vector<int> ca(n);
      cb.assign(n, 0);
      size_t kinds = 0;
      for (int round = 0; round < rounds; round++) {
         map<string,int> id;
         for (const string& x : a) id.insert(std::make_pair(x, (int)id.size()));
         for (const string& x : b) id.insert(std::make_pair(x, (int)id.size()));
         if (id.size() == kinds) break;
         kinds = id.size();
         for (int i = 0; i < n; i++) { ca[i] = id[a[i]]; cb[i] = id[b[i]]; }
         for (int s = 0; s < 2; s++) {
            const vector<int>& c = s ? cb : ca;
            for (int i = 0; i < n; i++) {
               vector<int> k;
               for (int j : (s ? nm : nr)[i]) k.push_back(c[j]);
               std::sort(k.begin(), k.end());
               std::ostringstream o;
               o << c[i];
               for (int x : k) o << ' ' << x;
               (s ? b : a)[i] = o.str();
            }
         }
      }
      return ca;
   }

   // Molecules that change first, or every order of the equal ones that stay
   // is tried before the first cost shows.  Then along the bonds, from the
   // atom with the fewest partners of its kind.
   void searchOrder()
   {
      map<string,int> el;
      for (int i = 0; i < n; i++) el.insert(std::make_pair((*P.refEl)[i], (int)el.size()));
      nEl = (int)el.size();
      elR.resize(n); elM.resize(n);
      map<int,int> kind;
      for (int i = 0; i < n; i++) {
         elR[i] = el[(*P.refEl)[i]];
         elM[i] = el[(*P.movEl)[i]];
         kind[colR[i]]++;
      }
      map<int,int> more(kind);
      for (int i = 0; i < n; i++) more[colM[i]]--;
      vector<char> reacts(n, 0), done(n, 0);
      vector<int> todo;
      for (int i = 0; i < n; i++) if (more[colM[i]]) { reacts[i] = 1; todo.push_back(i); }
      while (!todo.empty()) {
         const int i = todo.back();
         todo.pop_back();
         for (int j : P.movNb[i]) if (!reacts[j]) { reacts[j] = 1; todo.push_back(j); }
      }
      for (;;) {
         int start = -1;
         double least = 1e300;
         for (int i = 0; i < n; i++) {
            if (done[i] || isH((*P.movEl)[i])) continue;
            const double k = (kind.count(colM[i]) ? kind[colM[i]] : 1e6) + (reacts[i] ? 0 : 1e7);
            if (k < least) { least = k; start = i; }
         }
         if (start < 0) break;
         size_t at = order.size();
         order.push_back(start);
         done[start] = 1;
         for (; at < order.size(); at++)
            for (int j : skM[order[at]])
               if (!done[j]) { done[j] = 1; order.push_back(j); }
         if (reacts[start]) core = order.size();
      }
   }

   int bondType(int a, int b) const { return a < b ? a*nEl + b : b*nEl + a; }

   void openCounts()
   {
      restBonds.assign(nEl*nEl, 0);
      restH.assign(nEl*24, 0);
      for (int i = 0; i < n; i++) {
         for (int j : skR[i]) if (i < j) restBonds[bondType(elR[i], elR[j])]++;
         for (int j : skM[i]) if (i < j) restBonds[bondType(elM[i], elM[j])]--;
         if (!isH((*P.refEl)[i])) countH(elR[i], hR[i], 1);
         if (!isH((*P.movEl)[i])) countH(elM[i], hM[i], -1);
      }
   }
   void countH(int el, const HCount& h, int sign)
   {
      for (int t = 0; t < 3; t++)
         for (int k = 0; k < h[t] && k < 8; k++) restH[24*el + 8*t + k] += sign;
   }
   // The atoms still open need at least this many changes.
   int bound() const
   {
      int s = 0;
      for (int x : restBonds) s += x < 0 ? -x : x;
      for (int x : restH) s += x < 0 ? -x : x;
      return s;
   }

   // Taking the pair a (moving), b (reference) out of the open counts, or back.
   void close(int a, int b, int sign)
   {
      for (int j : skR[b]) if (inv[j] >= 0) restBonds[bondType(elR[b], elR[j])] -= sign;
      for (int j : skM[a]) if (cur[j] >= 0) restBonds[bondType(elM[a], elM[j])] += sign;
      countH(elR[b], hR[b], -sign);
      countH(elM[a], hM[a], sign);
   }

   int step(int a, int b) const
   {
      int c = difference(hR[b], hM[a]);
      for (int j : skM[a])
         if (cur[j] >= 0 &&
             std::find(skR[b].begin(), skR[b].end(), cur[j]) == skR[b].end()) c++;
      for (int j : skR[b])
         if (inv[j] >= 0 &&
             std::find(skM[a].begin(), skM[a].end(), inv[j]) == skM[a].end()) c++;
      return c;
   }

   void search(const vector<double>& placed, int k, size_t count, long budget)
   {
      found.clear();
      cur.assign(n, -1);
      inv.assign(n, -1);
      most = count;
      full = false;
      stopAt = budget;
      openCounts();
      if (!order.empty()) descend(placed, 0, k);
   }

   void descend(const vector<double>& placed, size_t at, int left)
   {
      if (at == order.size()) {
         found.push_back(cur);
         if (found.size() >= most) full = true;
         return;
      }
      // Every match of the reacting molecules gets its share of the list.
      if (at == core) enough = found.size() + (core ? std::max(most/16, (size_t)1) : most);
      const int a = order[at];
      struct Try { int cost; bool other; double d; int b; };
      vector<Try> tries;
      for (int b = 0; b < n; b++) {
         if (inv[b] >= 0 || elR[b] != elM[a]) continue;
         work++;
         const int c = step(a, b);
         if (c > left) continue;
         tries.push_back(Try{c, colR[b] != colM[a], dist2(placed, a, *P.ref, b), b});
      }
      std::sort(tries.begin(), tries.end(), [](const Try& x, const Try& y) {
         if (x.cost != y.cost) return x.cost < y.cost;
         if (x.other != y.other) return !x.other;
         if (x.d != y.d) return x.d < y.d;
         return x.b < y.b;
      });
      for (const Try& t : tries) {
         if (work > stopAt) full = true;
         if (full) return;
         if (at >= core && found.size() >= enough) { cut = true; return; }
         close(a, t.b, 1);
         cur[a] = t.b; inv[t.b] = a;
         if (t.cost + bound() <= left)
            descend(placed, at + 1, left - t.cost);
         cur[a] = -1; inv[t.b] = -1;
         close(a, t.b, -1);
      }
   }

   int heavyChanges(const vector<int>& m) const
   {
      int c = 0;
      for (int a : order) {
         c += 2*difference(hR[m[a]], hM[a]);
         int common = 0;
         for (int j : skM[a])
            common += std::find(skR[m[a]].begin(), skR[m[a]].end(), m[j]) != skR[m[a]].end();
         c += (int)skM[a].size() + (int)skR[m[a]].size() - 2*common;
      }
      return c/2;
   }

   // Exchanges two atoms as long as that saves bonds.
   int polish(vector<int>& m) const
   {
      int best = heavyChanges(m);
      if (order.size() > 400) return best;
      for (int round = 0; round < 20; round++) {
         const int before = best;
         for (size_t i = 0; i < order.size() && best > 0; i++)
            for (size_t j = i + 1; j < order.size(); j++) {
               const int a = order[i], b = order[j];
               if (elM[a] != elM[b]) continue;
               const int was = around(m, a, b);
               std::swap(m[a], m[b]);
               const int now = around(m, a, b);
               if (now < was) best = heavyChanges(m);
               else std::swap(m[a], m[b]);
            }
         if (best == before) break;
      }
      return best;
   }
   // Changes that touch the places of a and b.
   int around(const vector<int>& m, int a, int b) const
   {
      int c = 0;
      const int two[2] = {a, b};
      for (int x : two) {
         c += difference(hR[m[x]], hM[x]);
         int common = 0;
         for (int j : skM[x])
            common += std::find(skR[m[x]].begin(), skR[m[x]].end(), m[j]) != skR[m[x]].end();
         c += (int)skM[x].size() + (int)skR[m[x]].size() - 2*common;
      }
      return c;
   }

   vector<int> inverse(const vector<int>& m) const
   {
      vector<int> i(n, -1);
      for (int a = 0; a < n; a++) if (m[a] >= 0) i[m[a]] = a;
      return i;
   }

   // Cosine between the normal of the plane i j k and the way to p.
   static double side(const vector<double>& c, int i, int j, int k, int p)
   {
      double u[3], v[3], w[3], nn = 0, ww = 0, s = 0;
      for (int x = 0; x < 3; x++) {
         u[x] = c[3*j+x] - c[3*i+x];
         v[x] = c[3*k+x] - c[3*i+x];
         w[x] = c[3*p+x] - (c[3*i+x] + c[3*j+x] + c[3*k+x])/3.0;
      }
      for (int x = 0; x < 3; x++) {
         const double q = u[(x+1)%3]*v[(x+2)%3] - u[(x+2)%3]*v[(x+1)%3];
         nn += q*q; ww += w[x]*w[x]; s += q*w[x];
      }
      return nn*ww > 1e-12 ? s/sqrt(nn*ww) : 0.0;
   }

   // Substituents of reference atom c that sit the other way round, seen from
   // the fourth one: a kept neighbour, or in a substitution the ones that
   // arrive and leave, so that the attack from behind counts as right.  Where
   // one only leaves or arrives, the side it is drawn on says nothing.
   int handedAt(int c, const vector<int>& m, const vector<int>& inv) const
   {
      vector<int> keep, extra;
      const vector<int>& r = P.refNb[c];
      if (r.size() + P.movNb[inv[c]].size() < 8) return 0;
      for (int j : r) extra.push_back(j);
      for (int a : P.movNb[inv[c]]) {
         const int j = m[a];
         vector<int>::iterator f = std::find(extra.begin(), extra.end(), j);
         if (f == extra.end()) extra.push_back(j);
         else { keep.push_back(j); extra.erase(f); }
      }
      if (keep.size() == 4) { extra.assign(1, keep[3]); keep.pop_back(); }
      if (keep.size() != 3) return 0;
      int wrong = 0;
      for (int p : extra) {
         const double x = side(*P.ref, keep[0], keep[1], keep[2], p);
         const double y = side(*P.mov, inv[keep[0]], inv[keep[1]], inv[keep[2]], inv[p]);
         if (fabs(x) > 0.2 && fabs(y) > 0.2 && x*y < 0) wrong = 1;
      }
      return wrong;
   }

   // Hydrogens of a placed structure: on the partner of their own heavy atom
   // as far as there is room, then the nearest, then the right way round.
   void hydrogens(const vector<double>& placed, const vector<int>& hs, vector<int>& m)
   {
      vector<int> hr;
      for (int i = 0; i < n; i++) if (isH((*P.refEl)[i])) hr.push_back(i);
      const int k = (int)hs.size();
      if (!k) return;
      // Hydrogens of a heavy atom that keeps its number are matched among
      // themselves; only the others need the full table.
      vector<char> taken(n, 0), used(n, 0);
      vector<int> openM, openR;
      matchH2(placed, m);
      for (int h : hs) {
         if (m[h] >= 0) continue;
         const int a = hostM[h];
         if (a < 0 || hM[a] != hR[m[a]]) { openM.push_back(h); continue; }
         if (taken[a]) continue;
         taken[a] = 1;
         vector<int> x, y;
         for (int j : hs) if (hostM[j] == a) x.push_back(j);
         for (int j : hr) if (hostR[j] == m[a]) y.push_back(j);
         match(placed, x, y, m);
      }
      for (int h : hs) if (m[h] >= 0) used[m[h]] = 1;
      for (int j : hr) if (!used[j]) openR.push_back(j);
      work += (long)openM.size()*openM.size()*openM.size()/8 + k*k + 10*n;
      match(placed, openM, openR, m);

      vector<int> inv = inverse(m);
      for (int round = 0; round < 10; round++) {
         bool better = false;
         for (int i = 0; i < k; i++)
            for (int j = i + 1; j < k; j++) {
               const int a = hs[i], b = hs[j];
               if ((*P.movEl)[a] != (*P.movEl)[b]) continue;
               const bool one = hostM[a] >= 0 && hostM[a] == hostM[b];
               const bool two = hostR[m[a]] >= 0 && hostR[m[a]] == hostR[m[b]];
               if (!one && !two) continue;
               set<int> centres;
               const int host[4] = {hostM[a] < 0 ? -1 : m[hostM[a]],
                                    hostM[b] < 0 ? -1 : m[hostM[b]],
                                    hostR[m[a]], hostR[m[b]]};
               for (int h : host) if (h >= 0) centres.insert(h);
               double was = 0, now = 0;
               for (int c : centres) was += HANDED*handedAt(c, m, inv);
               was += dist2(placed, a, *P.ref, m[a]) + dist2(placed, b, *P.ref, m[b]);
               std::swap(m[a], m[b]); std::swap(inv[m[a]], inv[m[b]]);
               for (int c : centres) now += HANDED*handedAt(c, m, inv);
               now += dist2(placed, a, *P.ref, m[a]) + dist2(placed, b, *P.ref, m[b]);
               if (now < was - 1e-9) better = true;
               else { std::swap(m[a], m[b]); std::swap(inv[m[a]], inv[m[b]]); }
            }
         if (!better) break;
      }
   }

   static vector< pair<int,int> > h2(const vector<string>& el, const vector< vector<int> >& nb)
   {
      vector< pair<int,int> > out;
      for (int i = 0; i < (int)el.size(); i++) {
         if (!isH(el[i]) || nb[i].size() != 1) continue;
         const int j = nb[i][0];
         if (i < j && isH(el[j]) && nb[j].size() == 1) out.push_back(pair<int,int>(i, j));
      }
      return out;
   }

   // As many H2 molecules as both structures have are matched whole.
   void matchH2(const vector<double>& placed, vector<int>& m) const
   {
      const vector< pair<int,int> > x = h2(*P.movEl, P.movNb), y = h2(*P.refEl, P.refNb);
      const size_t k = std::max(x.size(), y.size());
      if (x.empty() || y.empty()) return;
      const double never = 1e9;
      vector<double> cost(k*k, 0.0);
      for (size_t i = 0; i < x.size(); i++)
         for (size_t j = 0; j < y.size(); j++) {
            const int a = x[i].first, b = x[i].second, c = y[j].first, d = y[j].second;
            const string &ea = (*P.movEl)[a], &eb = (*P.movEl)[b];
            const string &ec = (*P.refEl)[c], &ed = (*P.refEl)[d];
            cost[i*k + j] = (ea == ec && eb == ed) || (ea == ed && eb == ec)
               ? dist2(placed, a, *P.ref, c) + dist2(placed, b, *P.ref, d) +
                 dist2(placed, a, *P.ref, d) + dist2(placed, b, *P.ref, c) : never;
         }
      const vector<int> s = AtomMap::assign(cost, (int)k);
      for (size_t i = 0; i < x.size(); i++) {
         const size_t j = s[i];
         if (j < y.size() && cost[i*k + j] < never)
            match(placed, {x[i].first, x[i].second}, {y[j].first, y[j].second}, m);
      }
   }

   void match(const vector<double>& placed, const vector<int>& x, const vector<int>& y,
              vector<int>& m) const
   {
      const int k = (int)x.size();
      if (!k) return;
      const double wrongHost = 1e5, wrongKind = 1e9;
      vector<double> cost((size_t)k*k);
      for (int i = 0; i < k; i++)
         for (int j = 0; j < k; j++) {
            double c = dist2(placed, x[i], *P.ref, y[j]);
            const int a = hostM[x[i]];
            if ((a < 0 ? -1 : m[a]) != hostR[y[j]]) c += wrongHost;
            if ((*P.movEl)[x[i]] != (*P.refEl)[y[j]]) c += wrongKind;
            cost[(size_t)i*k + j] = c;
         }
      const vector<int> s = AtomMap::assign(cost, k);
      for (int i = 0; i < k; i++) m[x[i]] = y[s[i]];
   }

   // The placements the hydrogens of one heavy-atom map are tried from.  Two
   // atoms or a straight line leave a rotation free, which is then sampled.
   void placements(const vector<int>& m, const vector<int>& geo,
                   vector< vector<double> >& out) const
   {
      vector<double> w(n, 0.0);
      vector<int> all(m);
      double heavy = 0;
      for (int i = 0; i < n; i++) {
         if (m[i] >= 0) { w[i] = 1.0; heavy++; }
         else all[i] = 0;
      }
      if (heavy < 2) {
         out.push_back(placedBy(P, geo));
         if (heavy < 1) return;
      }
      vector<double> c(*P.mov);
      AtomMap::apply(alignWeighted(*P.ref, *P.mov, all, w), c);
      out.push_back(c);
      double ctr[3], ax[3][3], wide = 0;
      vector<double> hv;
      for (int i = 0; i < n; i++) if (m[i] >= 0)
         for (int k = 0; k < 3; k++) hv.push_back((*P.ref)[3*m[i]+k]);
      principalFrame(hv, ctr, ax);
      for (size_t i = 0; i < hv.size(); i += 3)
         for (int a = 1; a < 3; a++) {
            double x = 0;
            for (int k = 0; k < 3; k++) x += (hv[i+k] - ctr[k])*ax[a][k];
            wide += x*x;
         }
      if (wide > 0.1) return;
      const int turns = 12, axes = heavy < 2 ? 3 : 1;
      for (int a = 0; a < axes; a++)
         for (int t = 1; t < turns; t++) {
            const double an = 2*M_PI*t/turns, co = cos(an), si = sin(an);
            const double* u = ax[a];
            vector<double> d(c);
            for (int i = 0; i < n; i++) {
               double x[3], dot = 0;
               for (int k = 0; k < 3; k++) { x[k] = c[3*i+k] - ctr[k]; dot += x[k]*u[k]; }
               for (int k = 0; k < 3; k++) {
                  const double cr = u[(k+1)%3]*x[(k+2)%3] - u[(k+2)%3]*x[(k+1)%3];
                  d[3*i+k] = ctr[k] + x[k]*co + cr*si + u[k]*dot*(1 - co);
               }
            }
            out.push_back(d);
         }
   }

   vector<Candidate> complete(vector< vector<int> > maps, const vector<int>& geo)
   {
      vector<int> hs;
      for (int i = 0; i < n; i++) if (isH((*P.movEl)[i])) hs.push_back(i);
      // Too many to try with hydrogens: those whose heavy atoms fit best.
      const size_t tries = std::max((size_t)20, std::min((size_t)4000, (size_t)(4e6/((double)n*n + 1))));
      if (maps.size() > tries) {
         cut = true;
         vector< pair<double,size_t> > rank;
         for (size_t i = 0; i < maps.size(); i++) {
            vector<double> r, q;
            vector<int> one;
            for (int a : order) {
               one.push_back((int)one.size());
               for (int k = 0; k < 3; k++) {
                  r.push_back((*P.ref)[3*maps[i][a]+k]);
                  q.push_back((*P.mov)[3*a+k]);
               }
            }
            rank.push_back(std::make_pair(AtomMap::align(r, q, one).rmsdAfter, i));
         }
         std::sort(rank.begin(), rank.end());
         vector< vector<int> > few;
         for (size_t i = 0; i < tries; i++) few.push_back(maps[rank[i].second]);
         maps.swap(few);
      }
      vector<Candidate> out;
      work = 0;
      for (const vector<int>& heavy : maps) {
         if (work > COMPLETE && !out.empty()) { cut = true; break; }
         vector< vector<double> > from;
         placements(heavy, geo, from);
         Candidate best;
         best.changes = -1;
         for (vector<double>& placed : from) {
            if (work > COMPLETE && best.changes >= 0) { cut = true; break; }
            vector<int> m = heavy;
            for (int it = 0; it < 12; it++) {
               vector<int> next = heavy;
               hydrogens(placed, hs, next);
               if (next == m) break;
               m = next;
               if (hs.empty()) break;
               if (work > COMPLETE) { cut = true; break; }
               placed = placedBy(P, m);
            }
            const Candidate c = rate(m);
            if (best.changes < 0 || c.changes < best.changes ||
                (c.changes == best.changes && c.score() < best.score() - 1e-9)) best = c;
         }
         out.push_back(best);
      }
      sort(out);
      return out;
   }
};

string atomName(const vector<string>& el, int i)
{
   std::ostringstream s;
   s << el[i] << i + 1;
   return s.str();
}

string bondList(const vector<string>& el, const vector< pair<int,int> >& bonds)
{
   string out;
   for (size_t i = 0; i < bonds.size(); i++) {
      if (i == 6) { out += ", ..."; break; }
      out += (i ? ", " : "") + atomName(el, bonds[i].first) + "-" +
             atomName(el, bonds[i].second);
   }
   return out.empty() ? "none" : out;
}

} // namespace

// The map to use: `geo` is the best by distances alone, `given` the order of
// the files when the elements allow it (else empty).  The given order gives
// way only to one that changes fewer bonds.  In a reaction between equal places
// that one changes none, and no reaction would be left.
static const int EQUAL_PLACES = 6;   // more changes: numbered differently

static vector<int> chooseByBonds(const Problem& P, const vector<int>& geo,
                                 const vector<int>& given, bool reaction,
                                 AtomMapResult& res)
{
   const vector<string>& el = *P.refEl;
   BondMatcher B(P);
   const vector<Candidate> all = B.solve(geo, given);
   Candidate use = all[0];
   std::ostringstream note;
   auto bonds = [&](const vector<int>& m) {
      vector< pair<int,int> > b, f;
      B.changed(m, b, f);
      return "broken " + bondList(el, b) + ", formed " + bondList(el, f);
   };
   Candidate g;
   if (!given.empty()) g = B.rate(given);
   const bool none = reaction && use.changes == 0;
   const bool equal = none && !given.empty() && g.changes > 0 &&
                      g.changes <= EQUAL_PLACES;
   const bool kept = equal || (!given.empty() && g.changes <= use.changes);
   if (equal)
      note << "The numbering was kept: " << bonds(given) << ". With other numbers no "
              "bond changes, and reactant and product are the same molecule. ";
   else if (kept ? !B.isFewest() : B.wasCut() || !B.isFewest())
      note << "The match is not certain: the structures are too large or too "
              "different to try every match of the atoms. ";
   if (kept) {
      if (g.changes == use.changes && g.score() > 2*use.score() + 1.0) {
         note << "The numbering was kept, but another order changes as many bonds "
                 "and moves the atoms much less; it gives other numbers to ";
         int count = 0;
         for (size_t i = 0; i < given.size(); i++) {
            if (use.map[i] == (int)i) continue;
            if (++count > 8) { note << ", ..."; break; }
            note << (count > 1 ? ", " : "") << atomName(el, (int)i);
         }
         note << ". ";
      }
      use = g;
   }
   B.changed(use.map, res.broken, res.formed);
   if (!kept) {
      if (!given.empty())
         note << "The atoms were renumbered, because this changes fewer bonds ("
              << use.changes << " instead of " << g.changes
              << "). In the order of the file: " << bonds(given) << ". ";
      const vector< vector<int> > kind = B.kindOfChange(use.map);
      for (size_t i = 1; i < all.size(); i++) {
         if (all[i].changes != use.changes || all[i].score() > 1.25*use.score() + 0.1) break;
         if (B.kindOfChange(all[i].map) == kind) continue;
         note << "Two matches of the atoms are about equally good. Used: "
              << bonds(use.map) << ". The other: " << bonds(all[i].map) << ". ";
         break;
      }
      if (none)
         note << "No bond changes with these numbers: that is right for a change "
                 "of shape, but a reaction between equal places needs your own "
                 "numbering. ";
   }
   if (note.tellp() > 0)
      note << (given.empty() ? "To use your own order, list the atoms in the same "
                               "order in both structures and tick"
                             : "To use the order of the file as it is, tick")
           << " \"Keep my numbering\".";
   res.warning = note.str();
   while (!res.warning.empty() && res.warning.back() == ' ') res.warning.pop_back();
   return use.map;
}

AtomMapResult AtomMap::map(const vector<string>& refEl, const vector<double>& ref,
                           const vector<string>& movEl, const vector<double>& mov,
                           const AtomMapOptions& opt)
{
   AtomMapResult res;
   if (!sameAtoms(refEl, ref, movEl, mov, res.error)) return res;

   const size_t n = refEl.size();
   Problem P;
   P.refEl = &refEl; P.movEl = &movEl; P.ref = &ref; P.mov = &mov;
   P.wSig = 0.1; P.wNb = 0.1;
   neighbours(refEl, ref, P.refNb, P.refSig);
   neighbours(movEl, mov, P.movNb, P.movSig);
   for (size_t i = 0; i < n; i++) {
      P.refBy[refEl[i]].push_back((int)i);
      P.movBy[movEl[i]].push_back((int)i);
   }

   vector<int> ident(n);
   for (size_t i = 0; i < n; i++) ident[i] = (int)i;

   vector<int> best;
   const bool ordered = (refEl == movEl);
   if (opt.keepOrder) {
      if (!sameOrder(refEl, movEl, res.error)) return res;
      best = ident;
   }
   else if (ordered) {
      const AtomAlignment al = align(ref, mov, ident);
      vector<double> placed(mov);
      apply(al, placed);
      double mx = 0.0;
      for (size_t i = 0; i < n; i++)
         mx = std::max(mx, sqrt(dist2(placed, (int)i, ref, (int)i)));
      if (mx <= opt.identityMaxDisp) best = ident;
   }
   if (best.empty()) {
      vector< vector<int> > starts;
      if (ordered) starts.push_back(ident);
      starts.push_back(orderedByElement(P));
      starts.push_back(fingerprintStart(P));
      principalStarts(P, starts);
      double bestCost = 1e300;
      for (size_t s = 0; s < starts.size(); s++) {
         const vector<int> m = refine(P, starts[s]);
         const double c = sumSq(ref, placedBy(P, m), m);
         if (c < bestCost - 1e-9) { bestCost = c; best = m; }
      }
      best = chooseByBonds(P, best, ordered ? ident : vector<int>(),
                           opt.reaction, res);
   }
   else {
      const BondMatcher B(P);
      B.changed(best, res.broken, res.formed);
   }

   res.map = best;
   res.identity = (best == ident);
   for (size_t i = 0; i < n; i++) if (best[i] != (int)i) res.nChanged++;
   res.alignment = alignHeavy(ref, mov, best, movEl);
   vector<double> placed(mov);
   apply(res.alignment, placed);
   res.displacement.resize(n);
   for (size_t i = 0; i < n; i++) {
      res.displacement[i] = sqrt(dist2(placed, (int)i, ref, best[i]));
      if (res.displacement[i] > opt.farThreshold) res.far.push_back((int)i);
   }
   res.ok = true;
   return res;
}

// ---- crystals ----

// Lattice vectors n[3] to subtract from the displacement d for the shortest
// one.  Rounding alone misses it in a skew cell, so the neighbours are tried
// too; at equal length the atom stays where it is.  Returns the length squared.
static double nearestImage(const double cell[9], const double inv[9],
                           const double d[3], int n[3])
{
   int base[3];
   for (int i = 0; i < 3; i++)
      base[i] = (int)std::lround(d[0]*inv[3*i] + d[1]*inv[3*i+1] + d[2]*inv[3*i+2]);
   double best = d[0]*d[0] + d[1]*d[1] + d[2]*d[2];
   n[0] = n[1] = n[2] = 0;
   for (int a = -1; a <= 1; a++)
      for (int b = -1; b <= 1; b++)
         for (int c = -1; c <= 1; c++) {
            const int m[3] = {base[0]+a, base[1]+b, base[2]+c};
            double s = 0.0;
            for (int k = 0; k < 3; k++) {
               const double x = d[k] - m[0]*cell[k] - m[1]*cell[3+k] - m[2]*cell[6+k];
               s += x*x;
            }
            if (s < best - 1e-6) {
               best = s;
               for (int k = 0; k < 3; k++) n[k] = m[k];
            }
         }
   return best;
}

AtomMapResult AtomMap::mapPeriodic(const vector<string>& refEl, const vector<double>& ref,
                                   const vector<string>& movEl, vector<double>& mov,
                                   const double cell[9], const AtomMapOptions& opt)
{
   AtomMapResult res;
   if (!sameAtoms(refEl, ref, movEl, mov, res.error)) return res;
   if (opt.keepOrder && !sameOrder(refEl, movEl, res.error)) return res;

   double inv[9];   // rows: b x c, c x a, a x b, over the volume
   for (int i = 0; i < 3; i++) {
      const double* p = cell + 3*((i+1)%3);
      const double* q = cell + 3*((i+2)%3);
      for (int k = 0; k < 3; k++)
         inv[3*i+k] = p[(k+1)%3]*q[(k+2)%3] - p[(k+2)%3]*q[(k+1)%3];
   }
   const double volume = cell[0]*inv[0] + cell[1]*inv[1] + cell[2]*inv[2];
   if (!(fabs(volume) > 1e-6)) {
      res.error = "The lattice vectors do not span a cell.";
      return res;
   }
   for (int i = 0; i < 9; i++) inv[i] /= volume;

   const int n = (int)refEl.size();
   auto image = [&](int i, int j, int m[3]) {
      double d[3];
      for (int k = 0; k < 3; k++) d[k] = mov[3*i+k] - ref[3*j+k];
      return nearestImage(cell, inv, d, m);
   };
   std::map<string, vector<int> > refBy, movBy;
   for (int i = 0; i < n; i++) {
      refBy[refEl[i]].push_back(i);
      movBy[movEl[i]].push_back(i);
   }
   int m[3];
   vector<int> best(n);
   for (std::map<string, vector<int> >::iterator e = movBy.begin(); e != movBy.end(); ++e) {
      const vector<int>& a = e->second;
      const vector<int>& b = refBy[e->first];
      const int k = (int)a.size();
      vector<double> cost(k*k);
      for (int i = 0; i < k; i++)
         for (int j = 0; j < k; j++) cost[i*k+j] = image(a[i], b[j], m);
      const vector<int> as = assign(cost, k);
      for (int i = 0; i < k; i++) best[a[i]] = b[as[i]];
   }
   vector<int> ident(n);
   for (int i = 0; i < n; i++) ident[i] = i;
   // One atom that hops to a far site is cheaper as a chain of short moves of
   // its neighbours: the given order stays unless fewer atoms move without it.
   if (opt.keepOrder) best = ident;
   else if (refEl == movEl) {
      const double lim = opt.farThreshold*opt.farThreshold;
      int given = 0, other = 0;
      for (int i = 0; i < n; i++) {
         given += image(i, i, m) > lim;
         other += image(i, best[i], m) > lim;
      }
      if (other >= given) best = ident;
   }

   res.map = best;
   res.identity = (best == ident);
   res.alignment.rmsdBefore = rmsdOf(ref, mov, best);
   res.displacement.resize(n);
   vector<double> along[3];
   for (int i = 0; i < n; i++) {
      if (best[i] != i) res.nChanged++;
      res.displacement[i] = sqrt(image(i, best[i], m));
      if (m[0] || m[1] || m[2]) {
         res.crossed.push_back(i);
         for (int k = 0; k < 3; k++)
            mov[3*i+k] -= m[0]*cell[k] + m[1]*cell[3+k] + m[2]*cell[6+k];
      }
      if (res.displacement[i] > opt.farThreshold) res.far.push_back(i);
      for (int k = 0; k < 3; k++) along[k].push_back(mov[3*i+k] - ref[3*best[i]+k]);
   }
   res.alignment.rmsdAfter = rmsdOf(ref, mov, best);
   for (int k = 0; k < 3 && n > 0; k++) {
      std::nth_element(along[k].begin(), along[k].begin() + n/2, along[k].end());
      res.shift[k] = along[k][n/2];
   }
   res.ok = true;
   return res;
}
