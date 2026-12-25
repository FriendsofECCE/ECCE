// The density / one orbital on a plane (#215); see tdat/DensityPlane.H.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>
#include <memory>
#include <thread>

#include "tdat/DensityPlane.H"
#include "tdat/EspField.H"
#include "tdat/Fragment.H"
#include "tdat/FreeAtoms.H"
#include "tdat/MoAoBasis.H"
#include "tdat/PropVector.H"
#include "dsm/IPropCalculation.H"

namespace DensityPlane {

static const double BOHR_PER_ANGSTROM = 1.0 / 0.52917721092;

typedef double V3[3];

static void cross(const double *a, const double *b, double *r)
{
  r[0] = a[1]*b[2] - a[2]*b[1];
  r[1] = a[2]*b[0] - a[0]*b[2];
  r[2] = a[0]*b[1] - a[1]*b[0];
}
static double dot(const double *a, const double *b)
{
  return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}
static bool normalise(double *a)
{
  const double l = sqrt(dot(a, a));
  if (l < 1.0e-8) return false;
  for (int k = 0; k < 3; k++) a[k] /= l;
  return true;
}

Plane::Plane() : rms(0.0), offset(0.0), upright(false)
{
  for (int k = 0; k < 3; k++) origin[k] = u[k] = v[k] = n[k] = 0.0;
}

Map::Map() : quantity(DENSITY), mo(0), beta(false), nu(0), nv(0), u0(0),
             v0(0), step(0.05), zmin(0), zmax(0), difference(false), colourLimit(0), levelTop(0), slim(0) {}

//  Eigen-decomposition of the 3x3 covariance (Jacobi): the smallest
//  spread is the plane's normal, the largest its long axis.
static void principalAxes(const vector<double>& c, V3 centroid,
                          double evals[3], V3 evecs[3])
{
  const size_t n = c.size() / 3;
  for (int k = 0; k < 3; k++) {
    centroid[k] = 0;
    for (size_t a = 0; a < n; a++) centroid[k] += c[3*a + k];
    centroid[k] /= n;
  }
  double m[3][3] = {{0,0,0},{0,0,0},{0,0,0}};
  for (size_t a = 0; a < n; a++)
    for (int i = 0; i < 3; i++)
      for (int j = 0; j < 3; j++)
        m[i][j] += (c[3*a+i]-centroid[i]) * (c[3*a+j]-centroid[j]) / n;
  double e[3][3] = {{1,0,0},{0,1,0},{0,0,1}};
  for (int sweep = 0; sweep < 50; sweep++) {
    double off = fabs(m[0][1]) + fabs(m[0][2]) + fabs(m[1][2]);
    if (off < 1.0e-14) break;
    for (int p = 0; p < 2; p++)
      for (int q = p + 1; q < 3; q++) {
        if (fabs(m[p][q]) < 1.0e-18) continue;
        const double th = (m[q][q] - m[p][p]) / (2.0*m[p][q]);
        const double t = (th >= 0 ? 1.0 : -1.0) /
                         (fabs(th) + sqrt(th*th + 1.0));
        const double cs = 1.0 / sqrt(t*t + 1.0), sn = t*cs;
        for (int k = 0; k < 3; k++) {
          const double kp = m[k][p], kq = m[k][q];
          m[k][p] = cs*kp - sn*kq;  m[k][q] = sn*kp + cs*kq;
        }
        for (int k = 0; k < 3; k++) {
          const double pk = m[p][k], qk = m[q][k];
          m[p][k] = cs*pk - sn*qk;  m[q][k] = sn*pk + cs*qk;
        }
        for (int k = 0; k < 3; k++) {
          const double kp = e[k][p], kq = e[k][q];
          e[k][p] = cs*kp - sn*kq;  e[k][q] = sn*kp + cs*kq;
        }
      }
  }
  int order[3] = {0, 1, 2};
  std::sort(order, order + 3, [&](int a, int b) { return m[a][a] < m[b][b]; });
  for (int r = 0; r < 3; r++) {
    evals[r] = std::max(0.0, m[order[r]][order[r]]);
    for (int k = 0; k < 3; k++) evecs[r][k] = e[k][order[r]];
  }
}

bool isPlanar(const vector<double>& c, double tolerance)
{
  if (c.size() < 6) return false;
  V3 centroid, ev[3];
  double l[3];
  principalAxes(c, centroid, l, ev);
  return sqrt(l[0]) < tolerance;
}

vector<Plane> principalPlanes(const vector<double>& c)
{
  if (c.size() < 9 || c.size() % 3 != 0) return {};
  V3 centroid, axes[3];
  double spread[3];
  principalAxes(c, centroid, spread, axes);
  if (sqrt(spread[1]) < 0.05) return {};
  vector<Plane> planes(3);
  for (int i = 0; i < 3; ++i) {
    Plane& p = planes[i];
    const int along = i == 2 ? 1 : 2;
    for (int k = 0; k < 3; ++k) {
      p.origin[k] = centroid[k];
      p.n[k] = axes[i][k];
      p.u[k] = axes[along][k];
    }
    cross(p.n, p.u, p.v);
    p.rms = sqrt(spread[i]);
    p.description = p.base = "principal plane " + std::to_string(i + 1) +
                             (i == 0 ? " (best fit)" : "");
  }
  return planes;
}

//  Any plane through the axis will do for a linear molecule; take the one
//  that holds the Cartesian axis least parallel to it, so that it is
//  reproducible.
static void linearSideVector(const double *axis, V3 w)
{
  int best = 0;
  for (int k = 1; k < 3; k++)
    if (fabs(axis[k]) < fabs(axis[best])) best = k;
  V3 e = {0,0,0};
  e[best] = 1;
  const double d = dot(e, axis);
  for (int k = 0; k < 3; k++) w[k] = e[k] - d*axis[k];
  normalise(w);
}

static bool makePlaneBase(PlaneKind kind, const vector<double>& c,
               const vector<string>& labels, int a, int b, int cc,
               Plane& p, string& why)
{
  const int natoms = (int)(c.size() / 3);
  if (natoms < 2) { why = "A plane needs at least two atoms."; return false; }
  V3 centroid, ev[3];
  double lam[3];
  principalAxes(c, centroid, lam, ev);
  p.rms = sqrt(lam[0]);
  auto name = [&](int i) {
    return i >= 0 && i < (int)labels.size() ? labels[i] : string("?");
  };
  auto bad = [&](int i) { return i < 0 || i >= natoms; };

  if (kind == MOLECULAR) {
    const bool linear = sqrt(lam[1]) < 0.05;
    if (linear) {
      V3 w;
      linearSideVector(ev[2], w);
      for (int k = 0; k < 3; k++) {
        p.origin[k] = centroid[k]; p.u[k] = ev[2][k]; p.v[k] = w[k];
      }
      cross(p.u, p.v, p.n);
      p.description = "plane through the molecular axis";
      return true;
    }
    if (p.rms >= 0.1) {
      const vector<Plane> planes = principalPlanes(c);
      if (planes.empty()) { why = "The atoms define no plane."; return false; }
      p = planes[0];
      return true;
    }
    for (int k = 0; k < 3; k++) {
      p.origin[k] = centroid[k]; p.u[k] = ev[2][k]; p.n[k] = ev[0][k];
    }
    cross(p.n, p.u, p.v);
    p.description = "molecular plane";
    return true;
  }

  if (kind == THREE_ATOMS) {
    if (bad(a) || bad(b) || bad(cc) || a == b || b == cc || a == cc) {
      why = "Choose three different atoms."; return false;
    }
    V3 ab, ac;
    for (int k = 0; k < 3; k++) {
      ab[k] = c[3*b+k] - c[3*a+k]; ac[k] = c[3*cc+k] - c[3*a+k];
    }
    V3 n;
    cross(ab, ac, n);
    if (!normalise(n) || !normalise(ab)) {
      why = "The three atoms lie on a line: they do not define a plane.";
      return false;
    }
    V3 v;
    cross(n, ab, v);
    if (dot(v, ac) < 0) { for (int k = 0; k < 3; k++) { v[k] = -v[k]; n[k] = -n[k]; } }
    for (int k = 0; k < 3; k++) {
      p.origin[k] = c[3*a+k]; p.u[k] = ab[k]; p.v[k] = v[k]; p.n[k] = n[k];
    }
    p.description = "plane through " + name(a) + ", " + name(b) + ", " + name(cc);
    return true;
  }

  //  AXIAL: contains a-b, perpendicular to the molecular plane.
  if (bad(a) || bad(b) || a == b) { why = "Choose two different atoms."; return false; }
  V3 u, ref;
  for (int k = 0; k < 3; k++) u[k] = c[3*b+k] - c[3*a+k];
  if (!normalise(u)) { why = "The two atoms coincide."; return false; }
  const bool linear = sqrt(lam[1]) < 0.05;
  if (linear) {
    //  The plane through the axis turned by 90 degrees: the one in which the
    //  orbital that vanishes in the molecular-axis plane is not zero.
    V3 w;
    linearSideVector(ev[2], w);
    cross(ev[2], w, ref);
  } else
  for (int k = 0; k < 3; k++) ref[k] = ev[0][k];
  const double d = dot(ref, u);
  V3 v;
  for (int k = 0; k < 3; k++) v[k] = ref[k] - d*u[k];
  if (!normalise(v)) {
    why = "The two atoms lie along the molecular normal."; return false;
  }
  for (int k = 0; k < 3; k++) {
    p.origin[k] = 0.5*(c[3*a+k] + c[3*b+k]); p.u[k] = u[k]; p.v[k] = v[k];
  }
  cross(p.u, p.v, p.n);
  p.description = "plane containing the line " + name(a) + "-" + name(b) +
                  (linear ? ", turned 90 degrees from the first plane"
                          : ", perpendicular to the molecular plane");
  return true;
}


bool isLinear(const vector<double>& c)
{
  if (c.size() < 6) return false;
  V3 centroid, ev[3];
  double l[3];
  principalAxes(c, centroid, l, ev);
  return sqrt(l[1]) < 0.05;
}

bool hasMolecularPlane(const vector<double>& c)
{
  return c.size() >= 9 && !isLinear(c);
}

bool bonded(const vector<string>& sym, const vector<double>& c, int a, int b)
{
  static const struct { const char *s; double r; } R[] = {
    {"H",.31},{"B",.84},{"C",.76},{"N",.71},{"O",.66},{"F",.57},{"Si",1.11},
    {"P",1.07},{"S",1.05},{"Cl",1.02},{"Br",1.2},{"I",1.39},{"Se",1.2} };
  auto radius = [&](const string& s) {
    for (size_t i = 0; i < sizeof R / sizeof R[0]; i++) if (s == R[i].s) return R[i].r;
    return 1.4;
  };
  if (a < 0 || b < 0 || a == b || a >= (int)sym.size() || b >= (int)sym.size())
    return false;
  double d2 = 0;
  for (int k = 0; k < 3; k++) { const double d = c[3*a+k] - c[3*b+k]; d2 += d*d; }
  const double lim = 1.25 * (radius(sym[a]) + radius(sym[b]));
  return d2 < lim*lim;
}

bool makePlane(PlaneKind kind, const vector<double>& c,
               const vector<string>& labels, int a, int b, int cc,
               Plane& p, string& why)
{
  if (!makePlaneBase(kind, c, labels, a, b, cc, p, why)) return false;
  p.base = p.description;
  p.offset = 0.0;
  return true;
}

Plane offsetPlane(const Plane& in, double d)
{
  Plane p = in;
  const double already = in.offset;
  for (int k = 0; k < 3; k++) p.origin[k] += (d - already) * in.n[k];
  p.offset = d;
  const string base = in.base.empty() ? in.description : in.base;
  p.base = base;
  if (fabs(d) < 0.005) { p.description = base; return p; }
  char buf[64];
  snprintf(buf, sizeof buf, "%.1f \xC3\x85 %s ", fabs(d), d > 0 ? "above" : "below");
  p.description = buf + base;
  return p;
}

bool makeViewPlane(const vector<double>& c, const double right[3],
                   const double up[3], Plane& p, string& why)
{
  if (c.size() < 3) { why = "No atoms."; return false; }
  V3 u = { right[0], right[1], right[2] }, w = { up[0], up[1], up[2] };
  if (!normalise(u)) { why = "The view has no direction."; return false; }
  const double d = dot(w, u);
  for (int k = 0; k < 3; k++) w[k] -= d*u[k];
  if (!normalise(w)) { why = "The view axes are parallel."; return false; }
  const size_t n = c.size() / 3;
  for (int k = 0; k < 3; k++) {
    p.origin[k] = 0;
    for (size_t a = 0; a < n; a++) p.origin[k] += c[3*a+k] / n;
    p.u[k] = u[k]; p.v[k] = w[k];
  }
  cross(p.u, p.v, p.n);
  p.rms = 0.0;
  p.offset = 0.0;
  p.upright = true;
  p.description = p.base = "plane parallel to the screen through the centre";
  return true;
}

vector<int> degenerateSet(const vector<double>& e, int mo, double tol)
{
  vector<int> set;
  if (mo < 1 || mo > (int)e.size()) return set;
  for (int i = 0; i < (int)e.size(); i++)
    if (fabs(e[i] - e[mo-1]) <= tol) set.push_back(i + 1);
  return set;
}

void pointOn(const Plane& p, double u, double v, double xyz[3])
{
  for (int k = 0; k < 3; k++) xyz[k] = p.origin[k] + u*p.u[k] + v*p.v[k];
}

void window(const Plane& plane, const vector<double>& c, double margin,
            double& u0, double& u1, double& v0, double& v1)
{
  double umin = 1e30, umax = -1e30, vmin = 1e30, vmax = -1e30;
  for (size_t a = 0; a < c.size() / 3; a++) {
    const double d[3] = { c[3*a] - plane.origin[0], c[3*a+1] - plane.origin[1],
                          c[3*a+2] - plane.origin[2] };
    const double u = dot(d, plane.u), v = dot(d, plane.v);
    umin = std::min(umin, u); umax = std::max(umax, u);
    vmin = std::min(vmin, v); vmax = std::max(vmax, v);
  }
  //  Never thinner than 2*(margin+1), so a diatomic's map is not a strip.
  const double cu = 0.5*(umin + umax), cv = 0.5*(vmin + vmax);
  const double hu = std::max(0.5*(umax - umin) + margin, margin + 1.0);
  const double hv = std::max(0.5*(vmax - vmin) + margin, margin + 1.0);
  u0 = cu - hu; u1 = cu + hu; v0 = cv - hv; v1 = cv + hv;
}

double mapWindow(const Plane& plane, const vector<double>& c, double margin,
                 double& u0, double& u1, double& v0, double& v1)
{
  window(plane, c, margin, u0, u1, v0, v1);
  auto ratio = [&]() {
    const double w = u1 - u0, h = v1 - v0;
    return std::min(w, h) / std::max(w, h);
  };
  if (ratio() * LONG_ASPECT > 1.0) return 0.0;
  window(plane, c, std::max(margin, LONG_MARGIN), u0, u1, v0, v1);
  const double slim = ratio();
  const bool wide = u1 - u0 > v1 - v0;
  double& lo = wide ? v0 : u0;
  double& hi = wide ? v1 : u1;
  const double mid = 0.5*(lo + hi);
  const double half = 0.5 * LONG_FILL * (wide ? u1 - u0 : v1 - v0);
  if (half > hi - mid) { lo = mid - half;  hi = mid + half; }
  return slim;
}


//----------------------------------------------------------------------
//  Contours

//  Marching squares in one cell; z00 .. z11 are its corner values.
static void march(double level, double u0, double v0, double u1, double v1,
                  double z00, double z10, double z11, double z01, vector<Segment>& out)
{
  //  The crossing on an edge from (ua,va,za) to (ub,vb,zb).
  auto cut = [&](double ua, double va, double za, double ub, double vb,
                 double zb, double& u, double& v) {
    const double t = (level - za) / (zb - za);
    u = ua + t*(ub - ua);  v = va + t*(vb - va);
  };
  const int code = (z00 >= level ? 1 : 0) | (z10 >= level ? 2 : 0) |
                   (z11 >= level ? 4 : 0) | (z01 >= level ? 8 : 0);
  if (code == 0 || code == 15) return;
  double e[4][2];   // bottom, right, top, left
  bool have[4] = { (code & 1) != ((code >> 1) & 1),
                   ((code >> 1) & 1) != ((code >> 2) & 1),
                   ((code >> 2) & 1) != ((code >> 3) & 1),
                   ((code >> 3) & 1) != (code & 1) };
  if (have[0]) cut(u0, v0, z00, u1, v0, z10, e[0][0], e[0][1]);
  if (have[1]) cut(u1, v0, z10, u1, v1, z11, e[1][0], e[1][1]);
  if (have[2]) cut(u1, v1, z11, u0, v1, z01, e[2][0], e[2][1]);
  if (have[3]) cut(u0, v1, z01, u0, v0, z00, e[3][0], e[3][1]);
  int ends[4], n = 0;
  for (int k = 0; k < 4; k++) if (have[k]) ends[n++] = k;
  auto add = [&](int p, int q) {
    out.push_back(Segment{ e[p][0], e[p][1], e[q][0], e[q][1] });
  };
  if (n == 2) {
    add(ends[0], ends[1]);
  } else if (n == 4) {
    //  Saddle: the cell's mean decides which corners are joined.
    const bool centreHigh = 0.25*(z00 + z10 + z11 + z01) >= level;
    const bool lowHigh = code == 5;   // 00 and 11 are high
    if (centreHigh == lowHigh) { add(0, 1); add(2, 3); }
    else                       { add(0, 3); add(1, 2); }
  }
}

vector<Segment> contour(const Map& m, double level)
{
  vector<Segment> out;
  if (m.nu < 2 || m.nv < 2) return out;
  auto Z = [&](int i, int j) { return m.z[(size_t)j*m.nu + i]; };
  for (int j = 0; j + 1 < m.nv; j++)
    for (int i = 0; i + 1 < m.nu; i++) {
      const Fine *f = m.fineCell(i, j);
      if (!f) {
        march(level, m.u(i), m.v(j), m.u(i+1), m.v(j+1),
              Z(i, j), Z(i+1, j), Z(i+1, j+1), Z(i, j+1), out);
        continue;
      }
      const double h = m.step/f->n;
      for (int b = 0; b < f->n; b++)
        for (int a = 0; a < f->n; a++) {
          const double *z = &f->z[(size_t)b*(f->n + 1) + a], *up = z + f->n + 1;
          march(level, m.u(i) + a*h, m.v(j) + b*h, m.u(i) + (a+1)*h, m.v(j) + (b+1)*h,
                z[0], z[1], up[1], up[0], out);
        }
    }
  return out;
}

double Map::at(double pu, double pv) const
{
  auto split = [](double g, int n, int& k) {
    g = std::max(0.0, std::min(n - 1.0, g));
    k = std::min(n - 2, (int)g);
    return g - k;
  };
  int i, j;
  const double fi = split((pu - u0)/step, nu, i), fj = split((pv - v0)/step, nv, j);
  auto mix = [](double a, double b, double z00, double z10, double z01, double z11) {
    return (1-b)*((1-a)*z00 + a*z10) + b*((1-a)*z01 + a*z11);
  };
  if (const Fine *f = fineCell(i, j)) {
    int a, b;
    const double fa = split(fi*f->n, f->n + 1, a), fb = split(fj*f->n, f->n + 1, b);
    const double *q = &f->z[(size_t)b*(f->n + 1) + a], *up = q + f->n + 1;
    return mix(fa, fb, q[0], q[1], up[0], up[1]);
  }
  const double *q = &z[(size_t)j*nu + i], *up = q + nu;
  return mix(fi, fj, q[0], q[1], up[0], up[1]);
}

vector<double> densityLevels(double zmax, int maxLevels)
{
  vector<double> l;
  for (int k = 0; k < maxLevels; k++) {
    const double v = 0.001 * pow(2.0, k);
    if (v >= zmax) break;
    l.push_back(v);
  }
  return l;
}

vector<double> orbitalLevels(double zabsmax, int maxLevels)
{
  vector<double> l;
  for (int k = 0; k < maxLevels; k++) {
    const double v = 0.02 * pow(2.0, k);
    if (v >= zabsmax) break;
    l.push_back(v);
  }
  return l;
}

vector<double> mapLevels(const Map& m, bool& scaled)
{
  const bool orbital = m.quantity == ORBITAL;
  const double top = m.levelTop > 0 ? m.levelTop
      : orbital ? std::max(fabs(m.zmin), fabs(m.zmax)) : m.zmax;
  scaled = false;
  if (!(top > 0)) return vector<double>();
  const double base = orbital ? 0.02 : 0.001;
  const size_t want = orbital ? 6 : 8, most = orbital ? 6 : 14;
  //  One fixed ladder (base * 2^k) for every plane, so maps compare; a weak
  //  plane gets the ladder continued downwards.  No threshold on the maximum,
  //  so a small change of offset never changes the level set by more than
  //  the top or bottom level.
  int k = -40;
  while (k < 40 && base * pow(2.0, k) < top) k++;
  const int hi = std::min(k - 1, (int)most - 1);
  int lo = 0;
  if (hi - lo + 1 < (int)want) lo = hi - (int)want + 1;
  vector<double> l;
  for (int j = lo; j <= hi; j++) {
    char buf[32];
    snprintf(buf, sizeof buf, "%.2g", base * pow(2.0, j));
    l.push_back(atof(buf));
  }
  return l;
}

string csv(const Map& m, const string& calcName)
{
  string s;
  char buf[200];
  s += "# " + calcName + ": " + m.title + ", " + m.plane.description + "\n";
  char head[96];
  snprintf(head, sizeof head, "# offset along the plane normal: %.3f A\n", m.plane.offset);
  s += head;
  s += m.quantity == DENSITY ? "# value: electron density, e/bohr^3\n"
     : m.quantity == ORBITAL_SET ? "# value: sum of psi^2 over the set, bohr^-3\n"
     : "# value: orbital amplitude, bohr^-3/2\n";
  s += "u_A,v_A,x_A,y_A,z_A,value\n";
  for (int j = 0; j < m.nv; j++)
    for (int i = 0; i < m.nu; i++) {
      const double u = m.u(i), v = m.v(j);
      snprintf(buf, sizeof buf, "%.4f,%.4f,%.4f,%.4f,%.4f,%.8e\n", u, v,
               m.plane.origin[0] + u*m.plane.u[0] + v*m.plane.v[0],
               m.plane.origin[1] + u*m.plane.u[1] + v*m.plane.v[1],
               m.plane.origin[2] + u*m.plane.u[2] + v*m.plane.v[2],
               m.z[(size_t)j*m.nu + i]);
      s += buf;
    }
  return s;
}


//----------------------------------------------------------------------
//  Evaluator

Evaluator::Evaluator() : unrestricted(false), fromResults(false), charge(0), p_basis(new vector<EspBasisFunction>) {}
Evaluator::~Evaluator() { delete p_basis; }

bool Evaluator::build(IPropCalculation *calc, const Fragment *shown)
{
  complaint.clear();
  p_free.clear();
  std::unique_ptr<Fragment> own(shown ? 0 : calc->getFragmentStep(-1));
  const Fragment *frag = shown ? shown : own.get();
  if (!frag || frag->numAtoms() == 0) {
    complaint = "The calculation has no chemical system.";
    return false;
  }
  if (!MoAoBasis::fragmentGeometry(const_cast<Fragment*>(frag), symbols, coordsAng)) {
    complaint = "The chemical system has no usable atoms.";
    return false;
  }
  charge = frag->charge();
  MoAoBasis::OrbitalSet os;
  if (!MoAoBasis::orbitalSet(calc, symbols, coordsAng, os, &complaint))
    return false;
  fromResults = os.fromResults;
  p_c.swap(os.rows[0]);
  unrestricted = !os.rows[1].empty();
  if (unrestricted) p_cBeta.swap(os.rows[1]); else p_cBeta.clear();
  p_basis->swap(os.basis);
  energy = os.energy[0];
  occ = os.occupation[0];
  if (occ.size() < p_c.size()) occ.resize(p_c.size(), 0.0);
  if (unrestricted) {
    energyBeta = os.energy[1];
    occBeta = os.occupation[1];
    if (occBeta.size() < p_cBeta.size()) occBeta.resize(p_cBeta.size(), 0.0);
  } else {
    energyBeta.clear();
    occBeta.clear();
  }
  return true;
}

int Evaluator::orbitals(bool beta) const
{
  return (int)(beta ? p_cBeta.size() : p_c.size());
}

int Evaluator::homo() const
{
  int h = 0;
  for (size_t m = 0; m < occ.size(); m++) if (occ[m] > 0.5) h = (int)m + 1;
  return h;
}

vector<string> Evaluator::atomLabels() const
{
  vector<string> l;
  for (size_t a = 0; a < symbols.size(); a++)
    l.push_back(symbols[a] + std::to_string(a + 1));
  return l;
}

void Evaluator::functions(double x, double y, double z,
                          vector<double>& phi) const
{
  const double bx = x*BOHR_PER_ANGSTROM, by = y*BOHR_PER_ANGSTROM,
               bz = z*BOHR_PER_ANGSTROM;
  phi.resize(p_basis->size());
  for (size_t i = 0; i < p_basis->size(); i++)
    phi[i] = (*p_basis)[i].value(bx, by, bz);
}

static double combine(const vector<double>& c, const vector<double>& phi)
{
  double s = 0;
  for (size_t i = 0; i < phi.size(); i++) s += c[i]*phi[i];
  return s;
}

void Evaluator::addFragment(std::shared_ptr<const Evaluator> fragment, const string& name)
{
  p_fragments.push_back(fragment);
  p_fragmentNames.push_back(name);
}

void Evaluator::clearFragments()
{
  p_fragments.clear();
  p_fragmentNames.clear();
  p_free.clear();
}

const char *const DEFORMATION_NAME = "Deformation density (molecule minus free atoms)";
const char *const DEFORMATION_ATOMS =
  "Free atoms: neutral, spherically averaged, Hartree-Fock in this calculation's basis.";

double Evaluator::electrons() const
{
  double n = 0;
  for (size_t m = 0; m < p_c.size(); m++) n += occ[m];
  for (size_t m = 0; m < p_cBeta.size(); m++) n += occBeta[m];
  return n;
}

double Evaluator::integral() const
{
  const size_t n = p_basis->size();
  vector<double> S(n*n, 0.0);
  for (size_t i = 0; i < n; i++)
    for (size_t j = 0; j <= i; j++) {
      const EspBasisFunction& a = (*p_basis)[i];
      const EspBasisFunction& b = (*p_basis)[j];
      if (!a.empty() && !b.empty()) S[i*n + j] = S[j*n + i] = EspField::overlapOf(a, b);
    }
  double sum = 0;
  auto add = [&](const vector< vector<double> >& c, const vector<double>& f) {
    for (size_t m = 0; m < c.size() && m < f.size(); m++) {
      if (f[m] == 0) continue;
      double norm = 0;
      const size_t size = std::min(n, c[m].size());
      for (size_t i = 0; i < size; i++) {
        double x = 0;
        for (size_t j = 0; j < size; j++) x += S[i*n + j]*c[m][j];
        norm += c[m][i]*x;
      }
      sum += f[m]*norm;
    }
  };
  add(p_c, occ);
  add(p_cBeta, occBeta);
  return sum;
}

bool Evaluator::subtractFreeAtoms(string& why)
{
  clearFragments();
  why.clear();
  double expected = -charge;
  size_t heaviest = 0;
  for (size_t a = 0; a < symbols.size(); a++) {
    const int z = FreeAtoms::atomicNumber(symbols[a]);
    expected += z;
    if (z > FreeAtoms::atomicNumber(symbols[heaviest])) heaviest = a;
  }
  if (fabs(electrons() - expected) > 0.01) {
    char buf[400];
    snprintf(buf, sizeof buf,
             "The deformation density is not offered here: the orbitals hold %.0f "
             "electrons, the atoms and the charge give %.0f. The rest are in a core "
             "potential (look at %s first) or left out by the method, so there is no "
             "complete free atom to subtract. Use a basis set with all electrons.",
             electrons(), expected, symbols[heaviest].c_str());
    why = buf;
    return false;
  }
  //  Coefficients in another order or sign than the basis functions give a
  //  picture that looks plausible and is wrong; the norm shows it.
  const double found = integral();
  if (!(fabs(found - expected) <= 0.05)) {
    char buf[300];
    snprintf(buf, sizeof buf,
             "The deformation density is not offered here: the stored orbitals add up "
             "to %.2f electrons in the stored basis set instead of %.0f, so they do not "
             "belong together.", found, expected);
    why = buf;
    return false;
  }

  //  Atoms of one element and one basis share a solution.
  struct Known { string symbol; vector<EspBasisFunction> basis;
                 std::shared_ptr<const FreeAtoms::Atom> atom; };
  auto same = [](const vector<EspBasisFunction>& p, const vector<EspBasisFunction>& q) {
    if (p.size() != q.size()) return false;
    for (size_t i = 0; i < p.size(); i++)
      if (p[i].exponent != q[i].exponent || p[i].contraction != q[i].contraction ||
          p[i].powerX != q[i].powerX || p[i].powerY != q[i].powerY ||
          p[i].powerZ != q[i].powerZ) return false;
    return true;
  };
  vector<Known> known;
  vector<FreeAtom> free;
  for (size_t a = 0; a < symbols.size(); a++) {
    const int z = FreeAtoms::atomicNumber(symbols[a]);
    if (z == 0) continue;     // a ghost atom has functions and no electrons
    FreeAtom f;
    for (int k = 0; k < 3; k++) f.at[k] = coordsAng[3*a + k]*BOHR_PER_ANGSTROM;
    Known k;
    k.symbol = symbols[a];
    for (const EspBasisFunction& b : *p_basis)
      if (!b.empty() && fabs(b.center[0] - f.at[0]) + fabs(b.center[1] - f.at[1]) +
                        fabs(b.center[2] - f.at[2]) < 1e-4) k.basis.push_back(b);
    for (const Known& o : known)
      if (o.symbol == k.symbol && same(o.basis, k.basis)) { f.atom = o.atom; break; }
    if (!f.atom) {
      std::shared_ptr<FreeAtoms::Atom> atom(new FreeAtoms::Atom);
      if (!FreeAtoms::solve(z, k.basis, *atom, why)) return false;
      f.atom = k.atom = atom;
      known.push_back(k);
    }
    free.push_back(f);
  }
  p_free.swap(free);
  return true;
}

double Evaluator::freeAtomDensity(double x, double y, double z) const
{
  double rho = 0;
  for (const FreeAtom& f : p_free) {
    const double dx = x*BOHR_PER_ANGSTROM - f.at[0], dy = y*BOHR_PER_ANGSTROM - f.at[1],
                 dz = z*BOHR_PER_ANGSTROM - f.at[2];
    rho += f.atom->density(sqrt(dx*dx + dy*dy + dz*dz));
  }
  return rho;
}

double Evaluator::difference(double x, double y, double z) const
{
  double rho = freeAtomDensity(x, y, z);
  for (const auto& f : p_fragments) rho += f->density(x, y, z);
  return rho;
}

string Evaluator::differenceTitle() const
{
  if (isDeformation()) return DEFORMATION_NAME;
  string t = "Density difference: complex";
  for (const string& n : p_fragmentNames) t += " - " + n;
  return t;
}

bool matchFragment(const Evaluator& whole, const Evaluator& fragment,
                   vector<char>& used, string& complaint, double tolerance)
{
  used.resize(whole.symbols.size(), 0);
  for (size_t f = 0; f < fragment.symbols.size(); f++) {
    int hit = -1;
    for (size_t a = 0; a < whole.symbols.size() && hit < 0; a++) {
      if (whole.symbols[a] != fragment.symbols[f]) continue;
      double d2 = 0;
      for (int k = 0; k < 3; k++) {
        const double d = whole.coordsAng[3*a + k] - fragment.coordsAng[3*f + k];
        d2 += d*d;
      }
      if (d2 <= tolerance*tolerance) hit = (int)a;
    }
    char buf[200];
    if (hit < 0) {
      snprintf(buf, sizeof buf, "Fragment atom %s%d is not at the position of any "
               "%s atom of the complex (within %.2f A); the fragment must be "
               "computed at its geometry in the complex.",
               fragment.symbols[f].c_str(), (int)f + 1, fragment.symbols[f].c_str(), tolerance);
      complaint = buf;
      return false;
    }
    if (used[hit]) {
      snprintf(buf, sizeof buf, "Atom %s%d of the complex is in more than one fragment.",
               whole.symbols[hit].c_str(), hit + 1);
      complaint = buf;
      return false;
    }
    used[hit] = 1;
  }
  return true;
}

double Evaluator::density(double x, double y, double z) const
{
  vector<double> phi;
  functions(x, y, z, phi);
  double rho = 0;
  for (size_t m = 0; m < p_c.size(); m++) {
    if (occ[m] == 0.0) continue;
    const double psi = combine(p_c[m], phi);
    rho += occ[m]*psi*psi;
  }
  for (size_t m = 0; m < p_cBeta.size(); m++) {
    if (occBeta[m] == 0.0) continue;
    const double psi = combine(p_cBeta[m], phi);
    rho += occBeta[m]*psi*psi;
  }
  if (isDifference()) rho -= difference(x, y, z);
  return rho;
}

bool Evaluator::openShell() const
{
  if (unrestricted) {
    double d = 0;
    for (double o : occ) d += o;
    for (double o : occBeta) d -= o;
    return fabs(d) > 1e-6;
  }
  for (double o : occ)
    if (o > 1e-6 && fabs(o - 2.0) > 1e-6) return true;
  return false;
}

double Evaluator::spinDensity(double x, double y, double z) const
{
  vector<double> phi;
  functions(x, y, z, phi);
  double s = 0;
  for (size_t m = 0; m < p_c.size(); m++) {
    if (occ[m] == 0.0) continue;
    const double w = unrestricted ? occ[m] : (occ[m] <= 1.0 ? occ[m] : 2.0 - occ[m]);
    if (w == 0.0) continue;
    const double psi = combine(p_c[m], phi);
    s += w*psi*psi;
  }
  for (size_t m = 0; m < p_cBeta.size(); m++) {
    if (occBeta[m] == 0.0) continue;
    const double psi = combine(p_cBeta[m], phi);
    s -= occBeta[m]*psi*psi;
  }
  return s;
}

void Evaluator::integrate(double step, double margin, double& total, double& spin) const
{
  total = spin = 0;
  if (symbols.empty() || step <= 0) return;
  const double ang = 0.52917721092;
  double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
  for (size_t a = 0; a < symbols.size(); a++)
    for (int k = 0; k < 3; k++) {
      lo[k] = std::min(lo[k], coordsAng[3*a + k]);
      hi[k] = std::max(hi[k], coordsAng[3*a + k]);
    }
  int n[3];
  for (int k = 0; k < 3; k++) {
    lo[k] -= margin;
    n[k] = (int)ceil((hi[k] + margin - lo[k]) / (step*ang)) + 1;
  }
  const double h = step*ang;
  for (int i = 0; i < n[0]; i++)
    for (int j = 0; j < n[1]; j++)
      for (int k = 0; k < n[2]; k++) {
        const double x = lo[0] + i*h, y = lo[1] + j*h, z = lo[2] + k*h;
        total += density(x, y, z);
        spin += spinDensity(x, y, z);
      }
  total *= step*step*step;
  spin *= step*step*step;
}

double Evaluator::orbital(int mo, bool beta, double x, double y, double z) const
{
  const vector< vector<double> >& c = beta ? p_cBeta : p_c;
  if (mo < 1 || mo > (int)c.size()) return 0.0;
  vector<double> phi;
  functions(x, y, z, phi);
  return combine(c[mo-1], phi);
}

void Evaluator::evaluateAt(double x, double y, double z, const vector<char>& needA,
                           const vector<char>& needB, bool wantRho, vector<double>& psiA,
                           vector<double>& psiB, vector<double>& phi, double& rho) const
{
  functions(x, y, z, phi);
  psiA.assign(p_c.size(), 0.0);
  psiB.assign(p_cBeta.size(), 0.0);
  rho = 0;
  for (size_t m = 0; m < p_c.size(); m++) {
    const bool occupied = wantRho && occ[m] != 0.0;
    if (occupied || (m < needA.size() && needA[m])) psiA[m] = combine(p_c[m], phi);
    if (occupied) rho += occ[m]*psiA[m]*psiA[m];
  }
  for (size_t m = 0; m < p_cBeta.size(); m++) {
    const bool occupied = wantRho && occBeta[m] != 0.0;
    if (occupied || (m < needB.size() && needB[m])) psiB[m] = combine(p_cBeta[m], phi);
    if (occupied) rho += occBeta[m]*psiB[m]*psiB[m];
  }
  if (wantRho && isDifference()) rho -= difference(x, y, z);
}

FieldPoint::FieldPoint()
{
  rho[0] = rho[1] = tau[0] = tau[1] = rhoTotal = 0.0;
  for (int s = 0; s < 2; s++) for (int k = 0; k < 3; k++) grad[s][k] = 0.0;
  for (int k = 0; k < 3; k++) { gradTotal[k] = 0.0; eig[k] = 0.0; }
  for (int k = 0; k < 6; k++) hess[k] = 0.0;
}

// Eigenvalues of a symmetric 3x3 (xx yy zz xy xz yz), ascending, by Jacobi sweeps.
static void eigenvalues(const double h[6], double e[3])
{
  double a[3][3] = { {h[0], h[3], h[4]}, {h[3], h[1], h[5]}, {h[4], h[5], h[2]} };
  for (int sweep = 0; sweep < 50; sweep++) {
    const double off = fabs(a[0][1]) + fabs(a[0][2]) + fabs(a[1][2]);
    if (off < 1e-300) break;
    for (int p = 0; p < 2; p++)
      for (int q = p + 1; q < 3; q++) {
        if (a[p][q] == 0.0) continue;
        const double th = (a[q][q] - a[p][p])/(2.0*a[p][q]);
        const double t = (th >= 0 ? 1.0 : -1.0)/(fabs(th) + sqrt(th*th + 1.0));
        const double c = 1.0/sqrt(t*t + 1.0), sn = t*c;
        for (int k = 0; k < 3; k++) {          // columns p, q
          const double akp = a[k][p], akq = a[k][q];
          a[k][p] = c*akp - sn*akq;
          a[k][q] = sn*akp + c*akq;
        }
        for (int k = 0; k < 3; k++) {          // rows p, q
          const double apk = a[p][k], aqk = a[q][k];
          a[p][k] = c*apk - sn*aqk;
          a[q][k] = sn*apk + c*aqk;
        }
      }
  }
  e[0] = a[0][0]; e[1] = a[1][1]; e[2] = a[2][2];
  std::sort(e, e + 3);
}

void Evaluator::fieldsAt(double x, double y, double z, FieldPoint& out) const
{
  const double bx = x*BOHR_PER_ANGSTROM, by = y*BOHR_PER_ANGSTROM,
               bz = z*BOHR_PER_ANGSTROM;
  const size_t nb = p_basis->size();
  vector<double> v(nb), g(3*nb), h(6*nb);
  for (size_t i = 0; i < nb; i++)
    (*p_basis)[i].derivatives(bx, by, bz, v[i], &g[3*i], &h[6*i]);

  out = FieldPoint();
  // One orbital: psi, grad psi, Hessian of psi, then added with weight n to the spin.
  auto add = [&](const vector<double>& c, double na, double nb_) {
    double psi = 0, gp[3] = {0, 0, 0}, hp[6] = {0, 0, 0, 0, 0, 0};
    for (size_t i = 0; i < nb; i++) {
      const double ci = c[i];
      psi += ci*v[i];
      for (int k = 0; k < 3; k++) gp[k] += ci*g[3*i + k];
      for (int k = 0; k < 6; k++) hp[k] += ci*h[6*i + k];
    }
    const double w[2] = { na, nb_ };
    const double g2 = gp[0]*gp[0] + gp[1]*gp[1] + gp[2]*gp[2];
    for (int s = 0; s < 2; s++) {
      if (w[s] == 0.0) continue;
      out.rho[s] += w[s]*psi*psi;
      out.tau[s] += 0.5*w[s]*g2;
      for (int k = 0; k < 3; k++) out.grad[s][k] += 2.0*w[s]*psi*gp[k];
      static const int ka[6] = {0, 1, 2, 0, 0, 1}, kb[6] = {0, 1, 2, 1, 2, 2};
      for (int m = 0; m < 6; m++)
        out.hess[m] += 2.0*w[s]*(gp[ka[m]]*gp[kb[m]] + psi*hp[m]);
    }
  };
  if (unrestricted) {
    for (size_t m = 0; m < p_c.size(); m++) if (occ[m] != 0.0) add(p_c[m], occ[m], 0.0);
    for (size_t m = 0; m < p_cBeta.size(); m++)
      if (occBeta[m] != 0.0) add(p_cBeta[m], 0.0, occBeta[m]);
  } else {
    for (size_t m = 0; m < p_c.size(); m++) {
      if (occ[m] == 0.0) continue;
      const double a = std::min(occ[m], 1.0);
      add(p_c[m], a, occ[m] - a);
    }
  }
  out.rhoTotal = out.rho[0] + out.rho[1];
  for (int k = 0; k < 3; k++) out.gradTotal[k] = out.grad[0][k] + out.grad[1][k];
  eigenvalues(out.hess, out.eig);
}

bool Evaluator::map(const Plane& plane, Quantity q, int mo, bool beta,
                    double step, double margin, Map& out,
                    std::function<bool(double)> onRow,
                    const double *win, bool refine) const
{
  out = Map();
  out.quantity = q; out.mo = mo; out.beta = beta; out.plane = plane;
  out.step = step;

  const int natoms = (int)symbols.size();
  const vector<string> labels = atomLabels();
  for (int a = 0; a < natoms; a++) {
    double d[3] = { coordsAng[3*a] - plane.origin[0],
                    coordsAng[3*a+1] - plane.origin[1],
                    coordsAng[3*a+2] - plane.origin[2] };
    Mark mk;
    mk.label = labels[a];
    mk.u = dot(d, plane.u);  mk.v = dot(d, plane.v);  mk.off = dot(d, plane.n);
    out.atoms.push_back(mk);
  }
  double wu0, wu1, wv0, wv1;
  if (win) { wu0 = win[0]; wu1 = win[1]; wv0 = win[2]; wv1 = win[3]; }
  else window(plane, coordsAng, margin, wu0, wu1, wv0, wv1);
  double a0, a1, b0, b1;
  out.slim = mapWindow(plane, coordsAng, margin, a0, a1, b0, b1);
  out.nu = (int)ceil((wu1 - wu0)/step) + 1;
  out.nv = (int)ceil((wv1 - wv0)/step) + 1;
  if ((long)out.nu*out.nv > 1000000) return false;
  out.u0 = 0.5*(wu0 + wu1) - 0.5*(out.nu - 1)*step;
  out.v0 = 0.5*(wv0 + wv1) - 0.5*(out.nv - 1)*step;
  out.z.assign((size_t)out.nu*out.nv, 0.0);

  vector<int> set;
  if (q == ORBITAL_SET) {
    set = degenerateSet(beta ? energyBeta : energy, mo);
    if (set.empty()) return false;
  }

  if (q == ORBITAL) {
    const vector<double>& e = beta ? energyBeta : energy;
    const vector<double>& o = beta ? occBeta : occ;
    char buf[160];
    string tag;
    const int h = homo();
    if (!beta && mo == h) tag = " (HOMO)";
    else if (!beta && mo == h + 1) tag = " (LUMO)";
    snprintf(buf, sizeof buf, "MO %d%s%s", mo, beta ? " beta" : "", tag.c_str());
    out.title = buf;
    const vector<int> same = degenerateSet(e, mo);
    if (same.size() > 1) {
      snprintf(buf, sizeof buf, ", component %d of %d degenerate (MOs %d-%d)",
               (int)(std::find(same.begin(), same.end(), mo) - same.begin()) + 1,
               (int)same.size(), same.front(), same.back());
      out.title += buf;
    }
    if (mo >= 1 && mo <= (int)e.size()) {
      snprintf(buf, sizeof buf, "  %.4f Eh", e[mo-1]);
      out.title += buf;
    }
    if (mo >= 1 && mo <= (int)o.size()) {
      snprintf(buf, sizeof buf, "  occ %.2g", o[mo-1]);
      out.title += buf;
    }
  } else if (q == ORBITAL_SET) {
    char buf[160];
    const char *spin = beta ? " beta" : "";
    if (set.size() == 1)
      snprintf(buf, sizeof buf, "MO %d%s%s, not degenerate, this orbital alone "
               "(squared)", mo, spin, !beta && mo == homo() ? " (HOMO)" : "");
    else
      snprintf(buf, sizeof buf, "MOs %d-%d%s added, %d degenerate orbitals "
               "(sum of squares)", set.front(), set.back(), spin,
               (int)set.size());
    out.title = buf;
    if (!beta && set.front() <= homo() && set.back() > homo())
      out.title += " - partly occupied";
  } else {
    out.title = isDifference() ? differenceTitle() : "Total electron density";
  }

  auto value = [&](double u, double v) {
    double p[3];
    pointOn(plane, u, v, p);
    if (q == DENSITY) return density(p[0], p[1], p[2]);
    if (q == ORBITAL) return orbital(mo, beta, p[0], p[1], p[2]);
    double val = 0.0;
    for (size_t s = 0; s < set.size(); s++) {
      const double psi = orbital(set[s], beta, p[0], p[1], p[2]);
      val += psi*psi;
    }
    return val;
  };
  for (int j = 0; j < out.nv; j++) {
    for (int i = 0; i < out.nu; i++)
      out.z[(size_t)j*out.nu + i] = value(out.u(i), out.v(j));
    if (onRow && !onRow((j + 1.0)/out.nv)) return false;
  }
  out.zmin = *std::min_element(out.z.begin(), out.z.end());
  out.zmax = *std::max_element(out.z.begin(), out.z.end());
  if (q == DENSITY && isDifference()) {
    //  The nuclear regions would swamp the bonding region at full range.
    out.difference = true;
    vector<double> a(out.z.size());
    for (size_t i = 0; i < a.size(); i++) a[i] = fabs(out.z[i]);
    std::nth_element(a.begin(), a.begin() + (size_t)(0.99*(a.size() - 1)), a.end());
    out.colourLimit = a[(size_t)(0.99*(a.size() - 1))];
    if (!(out.colourLimit > 0)) out.colourLimit = std::max(fabs(out.zmin), fabs(out.zmax));
  }
  if (refine) refineMap(out, value);
  return true;
}

//  The error of a straight line across a cell is an eighth of the second
//  difference, which the grid gives without a new evaluation.  A cell that a
//  line can cross is cut so finely that this error stays below REFINE_ERROR
//  of the value; the levels double, so a line is then right to 6 % of the gap
//  to the next one.
//  The cell that holds a nucleus is always cut: a core can fit between the
//  points of the grid.
void Evaluator::refineMap(Map& m, const std::function<double(double, double)>& value) const
{
  const double REFINE_ERROR = 0.04, NUCLEUS_NEAR = 0.15;   // relative; A off the plane
  const int CUTS[] = { 2, 3, 4, 6, 8 }, FINEST = 8, LATTICE = 24;   // LATTICE: a multiple of each cut
  if (m.nu < 3 || m.nv < 3) return;
  auto Z = [&](int i, int j) { return m.z[(size_t)j*m.nu + i]; };

  vector<double> lines;
  double low = 0;
  if (!m.difference) {
    Map peak = Map();
    peak.quantity = m.quantity;  peak.zmin = m.zmin;  peak.zmax = m.zmax;
    for (const Mark& a : m.atoms) {
      const int i = (int)floor((a.u - m.u0)/m.step), j = (int)floor((a.v - m.v0)/m.step);
      if (fabs(a.off) > NUCLEUS_NEAR || i < 0 || j < 0 || i > m.nu - 2 || j > m.nv - 2) continue;
      const double z = value(a.u, a.v);
      peak.zmin = std::min(peak.zmin, z);  peak.zmax = std::max(peak.zmax, z);
    }
    m.zmin = peak.zmin;  m.zmax = peak.zmax;
    bool scaled;
    lines = mapLevels(peak, scaled);
    if (lines.empty()) return;
    low = lines.front();
    if (m.quantity == ORBITAL) {
      const vector<double> plus = lines;
      lines.assign(1, 0.0);                             // the node
      for (double l : plus) { lines.push_back(l); lines.push_back(-l); }
      std::sort(lines.begin(), lines.end());
    }
  } else {
    low = m.colourLimit;       // coloured, without lines
  }

  auto bend = [&](int i, int j) {
    const int a = std::max(1, std::min(m.nu - 2, i)), b = std::max(1, std::min(m.nv - 2, j));
    return fabs(Z(a-1, j) - 2*Z(a, j) + Z(a+1, j)) + fabs(Z(i, b-1) - 2*Z(i, b) + Z(i, b+1));
  };
  vector<int> cut((size_t)m.nu*m.nv, 1);
  for (int j = 0; j + 1 < m.nv; j++)
    for (int i = 0; i + 1 < m.nu; i++) {
      const double err = std::max(std::max(bend(i, j), bend(i+1, j)),
                                  std::max(bend(i, j+1), bend(i+1, j+1)))/8;
      double zlo = 1e300, zhi = -1e300;
      for (double z : { Z(i, j), Z(i+1, j), Z(i, j+1), Z(i+1, j+1) }) {
        zlo = std::min(zlo, z);  zhi = std::max(zhi, z);
      }
      const double top = std::max(fabs(zlo), fabs(zhi));
      if (!m.difference) {
        const auto next = std::lower_bound(lines.begin(), lines.end(), zlo - err);
        if (next == lines.end() || *next > zhi + err) continue;
      }
      const double ratio = err/(REFINE_ERROR*std::max(top, low));
      int n = 1;
      if (ratio > 1)
        for (int c : CUTS) { n = c; if (n*n >= ratio) break; }
      cut[(size_t)j*m.nu + i] = n;
    }
  for (const Mark& a : m.atoms) {
    const int i = (int)floor((a.u - m.u0)/m.step), j = (int)floor((a.v - m.v0)/m.step);
    if (fabs(a.off) > NUCLEUS_NEAR || i < 0 || j < 0 || i > m.nu - 2 || j > m.nv - 2) continue;
    cut[(size_t)j*m.nu + i] = FINEST;
  }

  //  Neighbouring cells share the points on their common edge, so the points
  //  are listed once and then evaluated, on several cores when there are many.
  struct Point { double u, v, z; };
  vector<Point> points;
  std::unordered_map<long, size_t> known;
  vector< vector<size_t> > use;                 // per fine cell, its points
  const size_t CORNER = (size_t)-1;
  for (int j = 0; j + 1 < m.nv; j++)
    for (int i = 0; i + 1 < m.nu; i++) {
      const int n = cut[(size_t)j*m.nu + i];
      if (n < 2) continue;
      if (m.fineAt.empty()) m.fineAt.assign((size_t)m.nu*m.nv, -1);
      m.fineAt[(size_t)j*m.nu + i] = (int)m.fine.size();
      m.fine.push_back(Fine());
      Fine& f = m.fine.back();
      f.i = i;  f.j = j;  f.n = n;
      f.z.resize((size_t)(n + 1)*(n + 1));
      use.push_back(vector<size_t>(f.z.size(), CORNER));
      for (int b = 0; b <= n; b++)
        for (int a = 0; a <= n; a++) {
          const size_t at = (size_t)b*(n + 1) + a;
          if (a % n == 0 && b % n == 0) { f.z[at] = Z(i + a/n, j + b/n); continue; }
          const int s = LATTICE/n;
          const long key = ((long)j*LATTICE + b*s)*((long)m.nu*LATTICE + 1) + (long)i*LATTICE + a*s;
          const auto put = known.insert({ key, points.size() });
          if (put.second) points.push_back({ m.u(i) + a*m.step/n, m.v(j) + b*m.step/n, 0.0 });
          use.back()[at] = put.first->second;
        }
    }
  const size_t workers = points.size() < 200 ? 1
      : std::max(1u, std::min(4u, std::thread::hardware_concurrency()));
  auto work = [&](size_t first) {
    for (size_t k = first; k < points.size(); k += workers)
      points[k].z = value(points[k].u, points[k].v);
  };
  vector<std::thread> team;
  for (size_t w = 1; w < workers; w++) team.emplace_back(work, w);
  work(0);
  for (std::thread& t : team) t.join();
  for (const Point& p : points) { m.zmin = std::min(m.zmin, p.z);  m.zmax = std::max(m.zmax, p.z); }
  for (size_t c = 0; c < m.fine.size(); c++)
    for (size_t k = 0; k < use[c].size(); k++)
      if (use[c][k] != CORNER) m.fine[c].z[k] = points[use[c][k]].z;
}

}  // namespace DensityPlane
