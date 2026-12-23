// Spherically averaged free atoms (#801); see tdat/FreeAtoms.H.

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "tdat/FreeAtoms.H"

using std::string;
using std::vector;

namespace FreeAtoms {

typedef vector<double> Row;
typedef vector<Row> Matrix;

static const char *SYMBOLS[] = {"",
  "H","He","Li","Be","B","C","N","O","F","Ne","Na","Mg","Al","Si","P","S","Cl","Ar",
  "K","Ca","Sc","Ti","V","Cr","Mn","Fe","Co","Ni","Cu","Zn","Ga","Ge","As","Se","Br","Kr",
  "Rb","Sr","Y","Zr","Nb","Mo","Tc","Ru","Rh","Pd","Ag","Cd","In","Sn","Sb","Te","I","Xe",
  "Cs","Ba","La","Ce","Pr","Nd","Pm","Sm","Eu","Gd","Tb","Dy","Ho","Er","Tm","Yb","Lu",
  "Hf","Ta","W","Re","Os","Ir","Pt","Au","Hg","Tl","Pb","Bi","Po","At","Rn" };
static const int LAST_Z = 86;

int atomicNumber(const string& symbol)
{
  for (int z = 1; z <= LAST_Z; z++)
    if (symbol == SYMBOLS[z]) return z;
  return 0;
}

struct Subshell { int n, l, electrons; };

//  Ground configurations: the filling order, and the atoms that differ.
static vector<Subshell> configuration(int z)
{
  static const int order[][2] = {{1,0},{2,0},{2,1},{3,0},{3,1},{4,0},{3,2},{4,1},{5,0},
                                 {4,2},{5,1},{6,0},{4,3},{5,2},{6,1}};
  vector<Subshell> s;
  int left = z;
  for (const auto& o : order) {
    const int n = std::min(left, 2*(2*o[1] + 1));
    if (n > 0) s.push_back({o[0], o[1], n});
    left -= n;
  }
  //  z, then: from shell (n, l), to shell (n, l), electrons moved
  static const int moved[][6] = {
    {24, 4,0, 3,2, 1}, {29, 4,0, 3,2, 1}, {41, 5,0, 4,2, 1}, {42, 5,0, 4,2, 1},
    {44, 5,0, 4,2, 1}, {45, 5,0, 4,2, 1}, {46, 5,0, 4,2, 2}, {47, 5,0, 4,2, 1},
    {57, 4,3, 5,2, 1}, {58, 4,3, 5,2, 1}, {64, 4,3, 5,2, 1}, {78, 6,0, 5,2, 1},
    {79, 6,0, 5,2, 1}};
  for (const auto& m : moved) {
    if (m[0] != z) continue;
    bool found = false;
    for (auto& x : s) {
      if (x.n == m[1] && x.l == m[2]) x.electrons -= m[5];
      if (x.n == m[3] && x.l == m[4]) { x.electrons += m[5]; found = true; }
    }
    if (!found) s.push_back({m[3], m[4], m[5]});
  }
  s.erase(std::remove_if(s.begin(), s.end(),
                         [](const Subshell& x) { return x.electrons == 0; }), s.end());
  std::sort(s.begin(), s.end(), [](const Subshell& a, const Subshell& b) {
    return a.n != b.n ? a.n < b.n : a.l < b.l; });
  return s;
}

//  One radial function of angular momentum l: r^power sum c exp(-a r^2).
struct Radial { int l, power; Row a, c; };

//  A Cartesian d shell also holds an s function (r^2 times the Gaussian);
//  its polynomials are then not harmonic.
static bool harmonic(const EspBasisFunction& f)
{
  double sum = 0, size = 0;
  const double at[3] = {0.31, 0.57, 0.83};
  auto second = [&](int p, double x) { return p < 2 ? 0.0 : p*(p-1)*pow(x, p-2); };
  for (size_t t = 0; t < f.angularCoef.size(); t++) {
    const int p[3] = {f.powerX[t], f.powerY[t], f.powerZ[t]};
    for (int k = 0; k < 3; k++) {
      const int i = (k+1) % 3, j = (k+2) % 3;
      const double v = f.angularCoef[t]*second(p[k], at[k])*pow(at[i], p[i])*pow(at[j], p[j]);
      sum += v;
      size += fabs(v);
    }
  }
  return fabs(sum) <= 1e-9*size;
}

static vector<Radial> radials(const vector<EspBasisFunction>& basis)
{
  vector<Radial> out;
  for (const EspBasisFunction& f : basis) {
    if (f.empty() || f.exponent.empty()) continue;
    const int degree = f.powerX[0] + f.powerY[0] + f.powerZ[0];
    double norm = 0;
    for (double c : f.contraction) norm = std::max(norm, fabs(c));
    if (norm == 0) continue;
    const int last = harmonic(f) ? degree : degree % 2;
    for (int l = degree; l >= last; l -= 2) {
      Radial r = {l, degree, f.exponent, f.contraction};
      for (double& c : r.c) c /= norm;
      bool known = false;     // the other members of the same shell
      for (const Radial& o : out) {
        if (o.l != l || o.power != degree || o.a != r.a) continue;
        double same = 0, opposite = 0;
        for (size_t p = 0; p < r.c.size(); p++) {
          same = std::max(same, fabs(o.c[p] - r.c[p]));
          opposite = std::max(opposite, fabs(o.c[p] + r.c[p]));
        }
        if (std::min(same, opposite) < 1e-8) known = true;
      }
      if (!known) out.push_back(r);
    }
  }
  return out;
}

//  Eigenvalues ascending, eigenvectors in columns (cyclic Jacobi).
static void eigen(Matrix a, Row& w, Matrix& v)
{
  const int n = (int)a.size();
  v.assign(n, Row(n, 0.0));
  for (int i = 0; i < n; i++) v[i][i] = 1;
  for (int sweep = 0; sweep < 60; sweep++) {
    double off = 0, all = 0;
    for (int i = 0; i < n; i++)
      for (int j = 0; j < n; j++) { all += a[i][j]*a[i][j]; if (i != j) off += a[i][j]*a[i][j]; }
    if (off <= 1e-28*all) break;
    for (int p = 0; p < n; p++)
      for (int q = p+1; q < n; q++) {
        if (a[p][q] == 0) continue;
        const double th = (a[q][q] - a[p][p])/(2*a[p][q]);
        const double t = (th >= 0 ? 1 : -1)/(fabs(th) + sqrt(th*th + 1));
        const double c = 1/sqrt(t*t + 1), s = t*c;
        for (int k = 0; k < n; k++) {
          const double x = a[k][p], y = a[k][q];
          a[k][p] = c*x - s*y; a[k][q] = s*x + c*y;
        }
        for (int k = 0; k < n; k++) {
          const double x = a[p][k], y = a[q][k];
          a[p][k] = c*x - s*y; a[q][k] = s*x + c*y;
        }
        for (int k = 0; k < n; k++) {
          const double x = v[k][p], y = v[k][q];
          v[k][p] = c*x - s*y; v[k][q] = s*x + c*y;
        }
      }
  }
  vector<int> order(n);
  for (int i = 0; i < n; i++) order[i] = i;
  std::sort(order.begin(), order.end(), [&](int i, int j) { return a[i][i] < a[j][j]; });
  w.resize(n);
  const Matrix u = v;
  for (int i = 0; i < n; i++) {
    w[i] = a[order[i]][order[i]];
    for (int k = 0; k < n; k++) v[k][i] = u[k][order[i]];
  }
}

//  (a b c; 0 0 0)^2, the 3j symbol.
static double threeJ2(int a, int b, int c)
{
  const int j = a + b + c;
  if (j % 2 || c > a + b || c < abs(a - b)) return 0;
  const int g = j/2;
  auto f = [](int n) { return tgamma(n + 1.0); };
  const double t = f(g)/(f(g-a)*f(g-b)*f(g-c));
  return f(j-2*a)*f(j-2*b)*f(j-2*c)/f(j+1)*t*t;
}

//  Logarithmic radial grid; integrals over ln r.  Of the nuclear attraction
//  about 4 Z^4 r^2 Eh lies inside the first point: 0.1 mEh for Cr at 1e-5.
static const double GRID_STEP = 0.02, GRID_FIRST = 1e-7;
static const int GRID_SIZE = 1020;   // to 70 bohr

struct Grid
{
  Row r;
  Grid() : r(GRID_SIZE) {
    for (int i = 0; i < GRID_SIZE; i++) r[i] = GRID_FIRST*exp(i*GRID_STEP);
  }
};
static const Grid& grid() { static const Grid g; return g; }

static double integral(const Row& f)
{
  const Row& r = grid().r;
  double s = 0;
  for (int i = 0; i < GRID_SIZE; i++) s += f[i]*r[i];
  return s*GRID_STEP;
}

//  Integral over r' of (r<^k / r>^(k+1)) f(r'), cumulative sums of 4th order.
static void potential(const Row& f, int k, Row& y)
{
  const Row& r = grid().r;
  const int n = GRID_SIZE;
  static thread_local Row in, out, rk;
  in.resize(n); out.resize(n); rk.resize(n); y.resize(n);
  for (int i = 0; i < n; i++) {
    rk[i] = 1;
    for (int j = 0; j < k; j++) rk[i] *= r[i];
    in[i] = f[i]*rk[i]*r[i];
    out[i] = f[i]/rk[i];          // f r^-(k+1) times the r of dr = r dx
  }
  const double h = GRID_STEP/24;
  auto piece = [&](const Row& g, int i) {       // from i to i+1
    const double before = i > 0 ? g[i-1] : 0.0, after = i+2 < n ? g[i+2] : 0.0;
    return h*(13*(g[i] + g[i+1]) - before - after);
  };
  double s = 0;
  for (int i = 0; i < n; i++) {
    if (i > 0) s += piece(in, i-1);
    y[i] = s/(rk[i]*r[i]);
  }
  s = 0;
  for (int i = n-2; i >= 0; i--) { s += piece(out, i); y[i] += s*rk[i]; }
}

//  Solves A x = b by elimination with pivoting; false when singular.
static bool linear(Matrix a, Row b, Row& x)
{
  const int n = (int)b.size();
  for (int c = 0; c < n; c++) {
    int p = c;
    for (int i = c+1; i < n; i++) if (fabs(a[i][c]) > fabs(a[p][c])) p = i;
    if (fabs(a[p][c]) < 1e-300) return false;
    std::swap(a[p], a[c]); std::swap(b[p], b[c]);
    for (int i = c+1; i < n; i++) {
      const double m = a[i][c]/a[c][c];
      for (int j = c; j < n; j++) a[i][j] -= m*a[c][j];
      b[i] -= m*b[c];
    }
  }
  x.assign(n, 0.0);
  for (int i = n-1; i >= 0; i--) {
    double s = b[i];
    for (int j = i+1; j < n; j++) s -= a[i][j]*x[j];
    x[i] = s/a[i][i];
  }
  return true;
}

//  The functions of one l, orthonormal combinations of the basis on the grid.
struct Channel
{
  vector<int> source;       // which radials
  Matrix toRaw;             // [raw][orthonormal]
  Matrix P;                 // [orthonormal][point], r R(r)
  Matrix h;                 // one-electron part
  Row fill[2];              // electrons in the 1st, 2nd ... orbital, per spin
};

struct Orbital { int l, spin; double electrons; Row P, c; };

bool solve(int z, const vector<EspBasisFunction>& basis, Atom& atom, string& complaint)
{
  atom = Atom();
  if (z < 1 || z > LAST_Z) {
    complaint = "There is no free atom for this element.";
    return false;
  }
  const string name = SYMBOLS[z];
  const vector<Radial> rad = radials(basis);
  const Row& r = grid().r;
  const vector<Subshell> shells = configuration(z);
  atom.z = z;
  int lmax = 0;
  for (const Subshell& s : shells) {
    char buf[24];
    snprintf(buf, sizeof buf, "%s%d%c%d", atom.configuration.empty() ? "" : " ", s.n,
             "spdf"[s.l], s.electrons);
    atom.configuration += buf;
    lmax = std::max(lmax, s.l);
  }

  vector<Channel> ch(lmax + 1);
  for (const Subshell& s : shells) {
    const int up = std::min(s.electrons, 2*s.l + 1);
    ch[s.l].fill[0].push_back(up);
    ch[s.l].fill[1].push_back(s.electrons - up);
  }
  for (int l = 0; l <= lmax; l++) {
    Channel& c = ch[l];
    Matrix P, D;
    for (size_t i = 0; i < rad.size(); i++) {
      if (rad[i].l != l) continue;
      Row p(GRID_SIZE), d(GRID_SIZE), sq(GRID_SIZE);
      for (int g = 0; g < GRID_SIZE; g++) {
        double v = 0, dv = 0;
        for (size_t k = 0; k < rad[i].a.size(); k++) {
          const double e = rad[i].c[k]*exp(-rad[i].a[k]*r[g]*r[g]);
          v += e;
          dv -= 2*rad[i].a[k]*r[g]*e;
        }
        const double rl = pow(r[g], rad[i].power);
        p[g] = r[g]*rl*v;
        d[g] = rl*(rad[i].power*v + r[g]*dv);     // r dR/dr: vanishes at the nucleus
        sq[g] = p[g]*p[g];
      }
      const double norm = integral(sq);
      if (!(norm > 0)) continue;
      for (int g = 0; g < GRID_SIZE; g++) { p[g] /= sqrt(norm); d[g] /= sqrt(norm); }
      c.source.push_back((int)i);
      c.toRaw.push_back(Row(1, 1/sqrt(norm)));
      P.push_back(p);
      D.push_back(d);
    }
    const int n = (int)P.size();
    Matrix S(n, Row(n)), H(n, Row(n)), V;
    Row f(GRID_SIZE), e;
    for (int i = 0; i < n; i++)
      for (int j = 0; j <= i; j++) {
        for (int g = 0; g < GRID_SIZE; g++) f[g] = P[i][g]*P[j][g];
        S[i][j] = S[j][i] = integral(f);
        for (int g = 0; g < GRID_SIZE; g++)
          f[g] = 0.5*D[i][g]*D[j][g] +
                 P[i][g]*P[j][g]*(0.5*l*(l+1)/(r[g]*r[g]) - z/r[g]);
        H[i][j] = H[j][i] = integral(f);
      }
    if (n > 0) eigen(S, e, V);
    vector<int> keep;                   // near-dependent combinations go
    for (int i = 0; i < n; i++) if (e[i] > 1e-7) keep.push_back(i);
    const int m = (int)keep.size();
    if (m < (int)c.fill[0].size()) {
      complaint = "The basis on " + name + " cannot hold the electrons of a free atom.";
      return false;
    }
    Matrix X(n, Row(m));
    for (int i = 0; i < n; i++)
      for (int k = 0; k < m; k++) X[i][k] = V[i][keep[k]]/sqrt(e[keep[k]]);
    c.P.assign(m, Row(GRID_SIZE, 0.0));
    c.h.assign(m, Row(m, 0.0));
    for (int k = 0; k < m; k++)
      for (int i = 0; i < n; i++) {
        for (int g = 0; g < GRID_SIZE; g++) c.P[k][g] += X[i][k]*P[i][g];
        for (int q = 0; q < m; q++)
          for (int j = 0; j < n; j++) c.h[k][q] += X[i][k]*H[i][j]*X[j][q];
      }
    for (int i = 0; i < n; i++) {
      const double s = c.toRaw[i][0];
      c.toRaw[i].resize(m);
      for (int k = 0; k < m; k++) c.toRaw[i][k] = s*X[i][k];
    }
  }

  //  SCF.  F and D run over spin, l, element; DIIS on FD - DF.
  vector<Matrix> F(2*(lmax + 1));
  for (int s = 0; s < 2; s++)
    for (int l = 0; l <= lmax; l++) F[s*(lmax+1) + l] = ch[l].h;
  vector< vector<Matrix> > oldF;
  vector<Row> oldError;
  vector<Orbital> orb;
  double error = 1;
  int turn = 0;
  for (; turn < 300; turn++) {
    vector<Matrix> D(F.size());
    orb.clear();
    for (size_t b = 0; b < F.size(); b++) {
      const int spin = (int)b/(lmax+1), l = (int)b % (lmax+1);
      const Channel& c = ch[l];
      const int m = (int)c.P.size();
      Row w; Matrix v;
      eigen(F[b], w, v);
      D[b].assign(m, Row(m, 0.0));
      for (size_t k = 0; k < c.fill[spin].size(); k++) {
        const double n = c.fill[spin][k];
        if (n == 0) continue;
        Orbital o = {l, spin, n, Row(GRID_SIZE, 0.0), Row(m)};
        for (int i = 0; i < m; i++) {
          o.c[i] = v[i][k];
          for (int g = 0; g < GRID_SIZE; g++) o.P[g] += v[i][k]*c.P[i][g];
          for (int j = 0; j < m; j++) D[b][i][j] += n*v[i][k]*v[j][k];
        }
        orb.push_back(o);
      }
    }
    Row rho(GRID_SIZE, 0.0), J, f(GRID_SIZE), y;
    for (const Orbital& o : orb)
      for (int g = 0; g < GRID_SIZE; g++) rho[g] += o.electrons*o.P[g]*o.P[g];
    potential(rho, 0, J);

    double energy = 0;
    Row err;
    for (size_t b = 0; b < F.size(); b++) {
      const int spin = (int)b/(lmax+1), l = (int)b % (lmax+1);
      const Channel& c = ch[l];
      const int m = (int)c.P.size();
      Matrix& fock = F[b];
      fock = c.h;
      for (int j = 0; j < m; j++) {
        Row v(GRID_SIZE);
        for (int g = 0; g < GRID_SIZE; g++) v[g] = J[g]*c.P[j][g];
        for (const Orbital& o : orb) {
          if (o.spin != spin) continue;
          for (int g = 0; g < GRID_SIZE; g++) f[g] = o.P[g]*c.P[j][g];
          for (int k = abs(l - o.l); k <= l + o.l; k += 2) {
            const double x = o.electrons*threeJ2(l, k, o.l);
            potential(f, k, y);
            for (int g = 0; g < GRID_SIZE; g++) v[g] -= x*y[g]*o.P[g];
          }
        }
        for (int i = 0; i < m; i++) {
          for (int g = 0; g < GRID_SIZE; g++) f[g] = c.P[i][g]*v[g];
          fock[i][j] += integral(f);
        }
      }
      for (int i = 0; i < m; i++)
        for (int j = 0; j < i; j++) fock[i][j] = fock[j][i] = 0.5*(fock[i][j] + fock[j][i]);
      for (int i = 0; i < m; i++)
        for (int j = 0; j < m; j++) {
          double x = 0;
          for (int k = 0; k < m; k++) x += fock[i][k]*D[b][k][j] - D[b][i][k]*fock[k][j];
          err.push_back(x);
          energy += 0.5*D[b][i][j]*(c.h[i][j] + fock[i][j]);
        }
    }
    atom.energy = energy;
    error = 0;
    for (double x : err) error = std::max(error, fabs(x));
    if (error < 1e-7) break;

    oldF.push_back(F);
    oldError.push_back(err);
    if (oldF.size() > 8) { oldF.erase(oldF.begin()); oldError.erase(oldError.begin()); }
    const int n = (int)oldF.size();
    Matrix B(n+1, Row(n+1, -1.0));
    Row rhs(n+1, 0.0), w;
    B[n][n] = 0; rhs[n] = -1;
    double scale = 0;
    for (int i = 0; i < n; i++)
      for (int j = 0; j < n; j++) {
        B[i][j] = 0;
        for (size_t k = 0; k < err.size(); k++) B[i][j] += oldError[i][k]*oldError[j][k];
        if (i == j) scale = std::max(scale, B[i][i]);
      }
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) B[i][j] /= scale;
    if (n > 1 && linear(B, rhs, w))
      for (size_t b = 0; b < F.size(); b++)
        for (size_t i = 0; i < F[b].size(); i++)
          for (size_t j = 0; j < F[b].size(); j++) {
            F[b][i][j] = 0;
            for (int k = 0; k < n; k++) F[b][i][j] += w[k]*oldF[k][b][i][j];
          }
  }
  if (!(error < 1e-5)) {
    complaint = "The free " + name + " atom did not converge in this basis.";
    return false;
  }

  //  Back to primitives, one list for all orbitals.
  vector<size_t> first(rad.size());
  for (size_t i = 0; i < rad.size(); i++) {
    first[i] = atom.exponent.size();
    for (double a : rad[i].a) { atom.exponent.push_back(a); atom.power.push_back(rad[i].power); }
  }
  for (const Orbital& o : orb) {
    Row c(atom.exponent.size(), 0.0);
    const Channel& b = ch[o.l];
    for (size_t i = 0; i < b.source.size(); i++) {
      const Radial& q = rad[b.source[i]];
      double x = 0;
      for (size_t k = 0; k < o.c.size(); k++) x += b.toRaw[i][k]*o.c[k];
      for (size_t p = 0; p < q.a.size(); p++) c[first[b.source[i]] + p] += x*q.c[p];
    }
    atom.coef.push_back(c);
    atom.electrons.push_back(o.electrons);
  }
  atom.reach = r[GRID_SIZE-1];
  for (int g = GRID_SIZE-1; g > 0 && atom.density(r[g]) < 1e-12; g--) atom.reach = r[g];
  return true;
}

double Atom::density(double r) const
{
  if (reach > 0 && r > reach) return 0;
  static thread_local Row prim;
  prim.resize(exponent.size());
  for (size_t p = 0; p < exponent.size(); p++) {
    const double x = exponent[p]*r*r;
    double v = x < 70 ? exp(-x) : 0.0;
    for (int k = 0; k < power[p]; k++) v *= r;
    prim[p] = v;
  }
  double rho = 0;
  for (size_t i = 0; i < coef.size(); i++) {
    double R = 0;
    for (size_t p = 0; p < prim.size(); p++) R += coef[i][p]*prim[p];
    rho += electrons[i]*R*R;
  }
  return rho/(4*M_PI);
}

}  // namespace FreeAtoms
