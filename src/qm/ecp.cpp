#include "ecp.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include "ao.hpp"
#include "cint_wrap.hpp"
#include "timing.hpp"

// libcint's headers leave its three-centre overlap out.
extern "C" {
extern CINTIntegralFunction int3c1e_sph, int3c1e_cart, int3c1e_ip1_sph, int3c1e_ip1_cart;
}

namespace qm {
namespace {

double potential(const std::vector<EcpTerm>& terms, double r) {
  double u = 0;
  for (const auto& t : terms) u += t.coef * std::pow(r, t.n - 2) * std::exp(-t.exp * r * r);
  return u;
}

// Orthonormal real spherical harmonics l = 0..lmax at a unit vector, l^2+l+m.
void real_harmonics(int lmax, const double* p, double* y) {
  const double z = p[2];
  double cm = 1, sm = 0, pmm = std::sqrt(1 / (4 * kPi));  // cos(m phi) sin^m, sin(m phi) sin^m
  for (int m = 0; m <= lmax; ++m) {
    if (m) {
      const double c = cm * p[0] - sm * p[1];
      sm = cm * p[1] + sm * p[0];
      cm = c;
      pmm *= std::sqrt((2 * m + 1.0) / (2 * m));
    }
    const double s2 = m ? std::sqrt(2.0) : 1.0;
    double p0 = 0, p1 = pmm;
    for (int l = m; l <= lmax; ++l) {
      if (l > m) {
        const double a = std::sqrt((4.0 * l * l - 1) / (l * l - m * m));
        const double b = std::sqrt(((l - 1.0) * (l - 1.0) - m * m) / (4.0 * (l - 1) * (l - 1) - 1));
        const double t = a * (z * p1 - b * p0);
        p0 = p1;
        p1 = t;
      }
      y[l * l + l + m] = s2 * p1 * cm;
      if (m) y[l * l + l - m] = s2 * p1 * sm;
    }
  }
}

struct Gaussian {
  double exp, coef;
};

// c r^(n-2) exp(-a r^2) as a sum of Gaussians: r^-2p is the integral of
// s^(p-1) exp(-s r^2) / Gamma(p) over s, taken by equal steps in ln s.
void as_gaussians(const EcpTerm& t, std::vector<Gaussian>& out) {
  if (t.n == 2) {
    out.push_back({t.exp, t.coef});
    return;
  }
  if (t.n != 0 && t.n != 1) throw Error("a core potential with r^" + std::to_string(t.n - 2) + " is not supported");
  const double p = 1 - 0.5 * t.n, h = 0.35, lo = std::log(1e-7 * t.exp), hi = std::log(1e10);
  const int n = static_cast<int>((hi - lo) / h) + 1;
  for (int k = 0; k <= n; ++k) {
    const double x = lo + k * h;
    double w = h * std::exp(p * x) / std::tgamma(p);
    // The rest of both geometric tails: a constant in r below, a delta function above.
    if (k == 0) w *= 1 + 1 / std::expm1(p * h);
    if (k == n) w *= 1 + 1 / std::expm1((1.5 - p) * h);
    out.push_back({t.exp + std::exp(x), t.coef * w});
  }
}

// Appends the local potential to libcint's arrays as s functions on the centre.
void add_potential_shells(const EcpDef& e, int C, std::vector<int>& bas, std::vector<double>& env) {
  std::vector<Gaussian> g;
  for (const auto& t : e.local) as_gaussians(t, g);
  for (size_t i = 0; i < g.size(); i += 32) {
    const int np = static_cast<int>(std::min<size_t>(32, g.size() - i));
    int s[BAS_SLOTS] = {0};
    s[ATOM_OF] = C;
    s[NPRIM_OF] = np;
    s[NCTR_OF] = 1;
    s[PTR_EXP] = static_cast<int>(env.size());
    s[PTR_COEFF] = s[PTR_EXP] + np;
    for (int k = 0; k < np; ++k) env.push_back(g[i + k].exp);
    for (int k = 0; k < np; ++k) env.push_back(g[i + k].coef * std::sqrt(4 * kPi));
    bas.insert(bas.end(), s, s + BAS_SLOTS);
  }
}

// The local part, analytic: three-centre overlaps with s functions on the
// centre.  use(I, J, buf) gets the block of shells I and J, comp blocks of
// nao(I) x nao(J), first index fastest.
template <class Use>
void local_part(const Basis& b, int C, const EcpDef& e, int comp, bool lower, const Use& use) {
  Basis x = b;  // for its libcint arrays
  const int ns = b.nshl();
  add_potential_shells(e, C, x.bas(), x.env());
  const int nall = static_cast<int>(x.bas().size() / BAS_SLOTS);
  auto* f = comp == 1 ? (b.spherical() ? int3c1e_sph : int3c1e_cart) : (b.spherical() ? int3c1e_ip1_sph : int3c1e_ip1_cart);
#pragma omp parallel
  {
    std::vector<double> sum, buf, cache;
#pragma omp for schedule(dynamic)
    for (int I = 0; I < ns; ++I)
      for (int J = 0; J < (lower ? I + 1 : ns); ++J) {
        const size_t n = static_cast<size_t>(b.shells()[I].nao) * b.shells()[J].nao * comp;
        sum.assign(n, 0.0);
        buf.resize(n);
        for (int K = ns; K < nall; ++K) {
          int shls[3] = {I, J, K};
          auto call = [&](double* o, double* c) {
            return f(o, nullptr, shls, x.atm().data(), x.natm(), x.bas().data(), nall, x.env().data(), nullptr, c);
          };
          cache.resize(static_cast<size_t>(call(nullptr, nullptr)) + 16);
          if (!call(buf.data(), cache.data())) continue;
          for (size_t i = 0; i < n; ++i) sum[i] += buf[i];
        }
        use(I, J, sum.data());
      }
  }
}

// Derivatives of a shell are shells again: each one takes x^n exp(-a r^2) to
// n x^(n-1) - 2a x^(n+1).  After `order` of them, term k has l - order + 2k and
// the coefficients times (2a)^k; t[component][k] turns that Cartesian shell
// into the derivatives of the AOs of l.
struct Raised {
  std::vector<std::vector<Mat>> t;
};

int cart_index(const int* p) { return (p[1] + p[2]) * (p[1] + p[2] + 1) / 2 + p[2]; }

Raised raised(int l, int order, bool sph) {
  auto fac = [](int l) { return l == 0 ? 0.282094791773878143 : l == 1 ? 0.488602511902919921 : 1.0; };  // libcint's s and p
  auto ncart = [](int l) { return (l + 1) * (l + 2) / 2; };
  struct Term { int p[3], k; double c; };
  Raised r;
  const int ncomp = order == 0 ? 1 : order == 1 ? 3 : 9;
  for (int comp = 0; comp < ncomp; ++comp) {
    std::vector<Mat> t(order + 1);
    for (int k = 0; k <= order; ++k)
      if (l - order + 2 * k >= 0) t[k] = Mat::Zero(ncart(l - order + 2 * k), ncart(l));
    for (int lx = l; lx >= 0; --lx)
      for (int ly = l - lx; ly >= 0; --ly) {
        std::vector<Term> v{{{lx, ly, l - lx - ly}, 0, 1.0}};
        const int col = cart_index(v[0].p);
        for (int o = 0, c = comp; o < order; ++o, c /= 3) {
          const int x = c % 3;
          std::vector<Term> w;
          for (Term a : v) {
            Term up = a;
            ++up.p[x], ++up.k, up.c = -a.c;
            w.push_back(up);
            if (!a.p[x]) continue;
            a.c *= a.p[x], --a.p[x];
            w.push_back(a);
          }
          v = w;
        }
        for (const Term& a : v) t[a.k](cart_index(a.p), col) += a.c * fac(l) / fac(l - order + 2 * a.k);
      }
    if (sph && l >= 2)
      for (Mat& m : t)
        if (m.size()) m = Mat(m * cart_to_spherical(l));
    r.t.push_back(t);
  }
  return r;
}

// The local part of ecp_derivatives' ii and ij, added to d.
void local_second(const Basis& b, int C, const EcpDef& e, EcpDerivatives& d) {
  const auto& sh = b.shells();
  const int ns = b.nshl();
  Basis x = b;
  auto& bas = x.bas();
  auto& env = x.env();
  std::map<int, std::array<Raised, 3>> tr;
  std::vector<std::array<std::array<int, 3>, 3>> id(ns);  // [order][k]: libcint shell, -1 none
  for (int i = 0; i < ns; ++i) {
    const Shell& s = sh[i];
    if (!tr.count(s.l))
      for (int o = 0; o < 3; ++o) tr[s.l][o] = raised(s.l, o, b.spherical());
    for (int o = 0; o < 3; ++o)
      for (int k = 0; k <= o; ++k) {
        const int l = s.l - o + 2 * k;
        id[i][o][k] = l < 0 ? -1 : static_cast<int>(bas.size() / BAS_SLOTS);
        if (l < 0) continue;
        std::vector<int> row(bas.begin() + i * BAS_SLOTS, bas.begin() + (i + 1) * BAS_SLOTS);
        row[ANG_OF] = l;
        row[PTR_COEFF] = static_cast<int>(env.size());
        for (size_t p = 0; p < s.exps.size(); ++p) env.push_back(s.coefs[p] * std::pow(2 * s.exps[p], k));
        bas.insert(bas.end(), row.begin(), row.end());
      }
  }
  const int first = static_cast<int>(bas.size() / BAS_SLOTS);
  add_potential_shells(e, C, bas, env);
  const int nall = static_cast<int>(bas.size() / BAS_SLOTS);
#pragma omp parallel
  {
    std::vector<double> buf, cache;
    // Adds the integrals of derivative orders oi and oj to out[ncomp(oj) ci + cj].
    auto pair = [&](int I, int J, int oi, int oj, std::vector<Mat>& out) {
      const auto& ti = tr.at(sh[I].l)[oi].t;
      const auto& tj = tr.at(sh[J].l)[oj].t;
      for (int ki = 0; ki <= oi; ++ki)
        for (int kj = 0; kj <= oj; ++kj) {
          const int si = id[I][oi][ki], sj = id[J][oj][kj];
          if (si < 0 || sj < 0) continue;
          const int ni = static_cast<int>(ti[0][ki].rows()), nj = static_cast<int>(tj[0][kj].rows());
          Mat X = Mat::Zero(ni, nj);
          buf.resize(X.size());
          bool any = false;
          for (int K = first; K < nall; ++K) {
            int shls[3] = {si, sj, K};
            auto call = [&](double* o, double* c) {
              return int3c1e_cart(o, nullptr, shls, x.atm().data(), x.natm(), bas.data(), nall, env.data(), nullptr, c);
            };
            cache.resize(static_cast<size_t>(call(nullptr, nullptr)) + 16);
            if (!call(buf.data(), cache.data())) continue;
            any = true;
            X += Eigen::Map<const Eigen::MatrixXd>(buf.data(), ni, nj);
          }
          if (!any) continue;
          for (size_t cj = 0; cj < tj.size(); ++cj) {
            const Mat half = X * tj[cj][kj];
            for (size_t ci = 0; ci < ti.size(); ++ci)
              out[tj.size() * ci + cj].block(sh[I].ao0, sh[J].ao0, sh[I].nao, sh[J].nao).noalias() += ti[ci][ki].transpose() * half;
          }
        }
    };
#pragma omp for schedule(dynamic)
    for (int I = 0; I < ns; ++I)
      for (int J = 0; J < ns; ++J) {
        pair(I, J, 2, 0, d.ii);
        pair(I, J, 1, 1, d.ij);
      }
  }
}

// Gauss-Legendre points and weights on [0, 1].
std::vector<std::array<double, 2>> legendre(int n) {
  std::vector<std::array<double, 2>> q(n);
  for (int i = 0; i < n; ++i) {
    double x = std::cos(kPi * (i + 0.75) / (n + 0.5)), dp = 1;
    for (int it = 0; it < 50; ++it) {
      double p0 = 1, p1 = x;
      for (int k = 2; k <= n; ++k) {
        const double p2 = ((2 * k - 1) * x * p1 - (k - 1) * p0) / k;
        p0 = p1;
        p1 = p2;
      }
      dp = n * (x * p1 - p0) / (x * x - 1);
      const double dx = p1 / dp;
      x -= dx;
      if (std::fabs(dx) < 1e-15) break;
    }
    q[i] = {0.5 * (1 - x), 1 / ((1 - x * x) * dp * dp)};
  }
  return q;
}

// The radial points of the semilocal part of one centre.
struct Centre {
  std::vector<int> shells;   // those that reach the potential
  std::vector<int> ao;       // AO index of each column
  std::vector<double> r, w;  // radial points, weights with r^2
  int nproj = 0;             // projections (l, m) per radial point
};

Centre centre_of(const Basis& b, int C, const EcpDef& e, double step) {
  Centre c;
  // r = exp(t - exp(-t)): equal steps in t converge exponentially, and the
  // points crowd towards the nucleus as steep potentials need.
  auto radius = [](double t) { return std::exp(t - std::exp(-t)); };
  // Beyond rcut all of the centre's potentials are negligible.  Term by term,
  // so that no zero of a sum ends the search, and on the points of the
  // integral: a steep potential may be gone at any fixed first radius.
  auto size = [&](double r) {
    double u = 0;
    for (const auto& l : e.semilocal)
      for (const auto& t : l.second) u = std::max(u, std::fabs(potential({t}, r)));
    return u * r * r;
  };
  double rcut = 0;
  for (double t = -3.2; radius(t) < 40; t += step)
    if (size(radius(t)) > 1e-14) rcut = radius(t + step);
  for (double t = -3.2;; t += step) {
    const double r = radius(t);
    if (r > rcut) break;
    c.r.push_back(r);
    c.w.push_back(step * r * (1 + std::exp(-t)) * r * r);
  }
  const double* R = b.molecule().atoms[C].x;
  for (int i = 0; i < b.nshl(); ++i) {
    const Shell& s = b.shells()[i];
    const double d = std::sqrt(std::pow(s.center[0] - R[0], 2) + std::pow(s.center[1] - R[1], 2) + std::pow(s.center[2] - R[2], 2));
    if (d > s.extent + rcut) continue;
    c.shells.push_back(i);
    for (int k = 0; k < s.nao; ++k) c.ao.push_back(s.ao0 + k);
  }
  for (const auto& t : e.semilocal) c.nproj += 2 * t.first + 1;
  return c;
}

// Value; and first; and second derivatives.
constexpr int kParts[3] = {1, 4, 10};

// Projections of the AOs (deriv 0), of their gradients (1) and of their second
// derivatives (2), in the order of AoValues, on the harmonics of every sphere: rows (radial point, l, m).  u is the weight of a
// row.  A steep function of another atom is a narrow spot on the sphere that
// no fixed set of points resolves, so each shell has its own points around the
// axis to its atom: panels in 1 - cos(theta) that start at the width of the
// spot, and equal steps around the axis, which are exact.
void project(const Basis& b, int C, const EcpDef& e, const Centre& c, const EcpQuadrature& q, int deriv, Mat* Q, Vec& u) {
  int lmax = 0;
  for (const auto& t : e.semilocal) lmax = std::max(lmax, t.first);
  const auto gl = legendre(q.polar);
  const int nr = static_cast<int>(c.r.size()), n = static_cast<int>(c.ao.size());
  for (int d = 0; d < kParts[deriv]; ++d) Q[d] = Mat::Zero(nr * c.nproj, n);
  u = Vec::Zero(nr * c.nproj);
  const double* R = b.molecule().atoms[C].x;
#pragma omp parallel for schedule(dynamic)
  for (int k = 0; k < nr; ++k) {
    const double r = c.r[k];
    int j = k * c.nproj;
    for (const auto& t : e.semilocal) {
      const double v = c.w[k] * potential(t.second, r);
      for (int m = 0; m < 2 * t.first + 1; ++m) u(j++) = v;
    }
    std::vector<double> xyz, y((lmax + 1) * (lmax + 1));
    AoValues ao;
    Mat Y;
    int col = 0;
    for (int is : c.shells) {
      const Shell& s = b.shells()[is];
      const int first = col;
      col += s.nao;
      double z[3], d = 0;
      for (int i = 0; i < 3; ++i) z[i] = s.center[i] - R[i], d += z[i] * z[i];
      d = std::sqrt(d);
      if (std::fabs(d - r) > s.extent) continue;
      double steep = 0;  // exponent of the narrowest primitive that reaches the sphere
      for (double a : s.exps)
        if (a * (d - r) * (d - r) < 50) steep = std::max(steep, a);
      if (d < 1e-10) z[0] = z[1] = 0, z[2] = 1;
      else for (double& v : z) v /= d;
      const int low = std::fabs(z[0]) < std::fabs(z[1]) ? (std::fabs(z[0]) < std::fabs(z[2]) ? 0 : 2) : (std::fabs(z[1]) < std::fabs(z[2]) ? 1 : 2);
      double e1[3], e2[3], norm = std::sqrt(1 - z[low] * z[low]);
      for (int i = 0; i < 3; ++i) e1[i] = ((i == low) - z[low] * z[i]) / norm;
      for (int i = 0; i < 3; ++i) e2[i] = z[(i + 1) % 3] * e1[(i + 2) % 3] - z[(i + 2) % 3] * e1[(i + 1) % 3];
      std::vector<std::array<double, 2>> polar;  // 1 - cos(theta), weight
      const double spot = 2 * steep * r * d;
      for (double from = 0, to = spot > 5 ? 10 / spot : 2; from < 2; from = to, to *= 3) {
        if (to > 1.4) to = 2;
        for (const auto& g : gl) polar.push_back({from + g[0] * (to - from), g[1] * (to - from)});
      }
      const int nphi = s.l + deriv + lmax + 1, np = nphi * static_cast<int>(polar.size());
      xyz.resize(3 * np);
      Y.resize(np, c.nproj);
      int i = 0;
      for (const auto& p : polar)
        for (int f = 0; f < nphi; ++f, ++i) {
          const double st = std::sqrt(p[0] * (2 - p[0])), phi = 2 * kPi * f / nphi;
          double dir[3];
          for (int x = 0; x < 3; ++x) {
            dir[x] = (1 - p[0]) * z[x] + st * (std::cos(phi) * e1[x] + std::sin(phi) * e2[x]);
            xyz[3 * i + x] = R[x] + r * dir[x];
          }
          real_harmonics(lmax, dir, y.data());
          int h = 0;
          for (const auto& t : e.semilocal)
            for (int m = -t.first; m <= t.first; ++m) Y(i, h++) = p[1] * 2 * kPi / nphi * y[t.first * (t.first + 1) + m];
        }
      const std::vector<int> one(1, is);
      eval_ao(b, xyz.data(), np, deriv, ao, &one);
      const Mat* part[10] = {&ao.phi, &ao.dx, &ao.dy, &ao.dz, &ao.dxx, &ao.dxy, &ao.dxz, &ao.dyy, &ao.dyz, &ao.dzz};
      for (int x = 0; x < kParts[deriv]; ++x)
        Q[x].block(k * c.nproj, first, c.nproj, s.nao).noalias() = Y.transpose() * *part[x];
    }
  }
}

}  // namespace

Mat ecp_matrix(const Basis& b, const EcpQuadrature& q) {
  Timed tm("core potentials");
  Mat V = Mat::Zero(b.nbf(), b.nbf());
  const auto& sh = b.shells();
  for (const auto& ce : b.ecps()) {
    local_part(b, ce.first, ce.second, 1, true, [&](int I, int J, const double* v) {
      for (int j = 0; j < sh[J].nao; ++j)
        for (int i = 0; i < sh[I].nao; ++i, ++v) {
          V(sh[I].ao0 + i, sh[J].ao0 + j) += *v;
          if (I != J) V(sh[J].ao0 + j, sh[I].ao0 + i) += *v;
        }
    });
    const Centre c = centre_of(b, ce.first, ce.second, q.step);
    const int n = static_cast<int>(c.ao.size());
    Mat Q;
    Vec u;
    project(b, ce.first, ce.second, c, q, 0, &Q, u);
    const Mat Vc = Q.transpose() * (u.asDiagonal() * Q);
    for (int i = 0; i < n; ++i)
      for (int j = 0; j < n; ++j) V(c.ao[i], c.ao[j]) += 0.5 * (Vc(i, j) + Vc(j, i));
  }
  return V;
}

void ecp_gradient(const Basis& b, const Mat& D, std::vector<double>& g, const EcpQuadrature& q) {
  Timed tm("core potential gradient");
  const auto& sh = b.shells();
  for (const auto& ce : b.ecps()) {
    // By the function that moves; the potential's own atom takes the opposite.
    Mat G = Mat::Zero(b.nshl(), 3);
    local_part(b, ce.first, ce.second, 3, false, [&](int I, int J, const double* v) {
      for (int d = 0; d < 3; ++d)
        for (int j = 0; j < sh[J].nao; ++j)
          for (int i = 0; i < sh[I].nao; ++i, ++v) G(I, d) -= 2 * D(sh[I].ao0 + i, sh[J].ao0 + j) * *v;
    });
    const Centre c = centre_of(b, ce.first, ce.second, q.step);
    const int n = static_cast<int>(c.ao.size());
    Mat Dc(n, n), Q[4];
    for (int i = 0; i < n; ++i)
      for (int j = 0; j < n; ++j) Dc(i, j) = D(c.ao[i], c.ao[j]);
    Vec u;
    project(b, ce.first, ce.second, c, q, 1, Q, u);
    const Mat T = u.asDiagonal() * (Q[0] * Dc);
    for (int d = 0; d < 3; ++d) {
      const Vec col = Q[d + 1].cwiseProduct(T).colwise().sum().transpose();
      int i = 0;
      for (int is : c.shells)
        for (int k = 0; k < sh[is].nao; ++k) G(is, d) -= 2 * col(i++);
      for (int is = 0; is < b.nshl(); ++is) {
        g[3 * sh[is].atom + d] += G(is, d);
        g[3 * ce.first + d] -= G(is, d);
      }
    }
  }
}

EcpDerivatives ecp_derivatives(const Basis& b, int C, const EcpQuadrature& q) {
  Timed tm("core potential second derivatives");
  const EcpDef& e = b.ecps().at(C);
  const auto& sh = b.shells();
  EcpDerivatives d;
  d.d1.assign(3, Mat::Zero(b.nbf(), b.nbf()));
  d.ii.assign(9, Mat::Zero(b.nbf(), b.nbf()));
  d.ij = d.ii;
  local_part(b, C, e, 3, false, [&](int I, int J, const double* v) {
    for (int a = 0; a < 3; ++a)
      for (int j = 0; j < sh[J].nao; ++j)
        for (int i = 0; i < sh[I].nao; ++i, ++v) d.d1[a](sh[I].ao0 + i, sh[J].ao0 + j) += *v;
  });
  local_second(b, C, e, d);
  const Centre c = centre_of(b, C, e, q.step);
  const int n = static_cast<int>(c.ao.size());
  Mat Q[10];
  Vec u;
  project(b, C, e, c, q, 2, Q, u);
  auto add = [&](Mat& out, const Mat& block) {
    for (int j = 0; j < n; ++j)
      for (int i = 0; i < n; ++i) out(c.ao[i], c.ao[j]) += block(i, j);
  };
  const Mat right = u.asDiagonal() * Q[0];
  static const int second[9] = {4, 5, 6, 5, 7, 8, 6, 8, 9};
  for (int a = 0; a < 3; ++a) add(d.d1[a], Q[a + 1].transpose() * right);
  for (int k = 0; k < 9; ++k) add(d.ii[k], Q[second[k]].transpose() * right);
  for (int bb = 0; bb < 3; ++bb) {
    const Mat r1 = u.asDiagonal() * Q[bb + 1];
    for (int a = 0; a < 3; ++a) add(d.ij[3 * a + bb], Q[a + 1].transpose() * r1);
  }
  return d;
}

}  // namespace qm
