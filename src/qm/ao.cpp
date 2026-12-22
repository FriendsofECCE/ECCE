#include "ao.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <map>
#include <mutex>

#include "cint_wrap.hpp"
#include "kernels.hpp"

namespace qm {

namespace {
// Cartesian -> spherical matrix (ncart x nsph, column-major as libcint
// returns it) taken from libcint so both agree on order, sign and scale.
const Mat& c2s(int l) {
  static std::map<int, Mat> cache;
  static std::mutex mu;
  std::lock_guard<std::mutex> lk(mu);
  auto it = cache.find(l);
  if (it != cache.end()) return it->second;
  const int nc = (l + 1) * (l + 2) / 2, ns = 2 * l + 1;
  Mat id = Mat::Identity(nc, nc);
  Mat out = Mat::Zero(nc, ns);
  CINTc2s_ket_sph1(out.data(), id.data(), nc, nc, l);
  return cache.emplace(l, out).first->second;
}
}  // namespace

int ao_d3_index(int i, int j, int k) {
  if (i > j) std::swap(i, j);
  if (j > k) std::swap(j, k);
  if (i > j) std::swap(i, j);
  static const int idx[3][3][3] = {{{0, 1, 2}, {0, 3, 4}, {0, 0, 5}}, {{0, 0, 0}, {0, 6, 7}, {0, 0, 8}}, {{0, 0, 0}, {0, 0, 0}, {0, 0, 9}}};
  return idx[i][j][k];
}

namespace {

// d^p/dx^p of x^a R_m(r^2) = sum_t c x^(a-p+2t) R_(m+t), with R_m the m-th
// derivative of the radial part with respect to r^2.
struct AxisTerm { int pow, m; double c; };
std::vector<AxisTerm> axis_derivative(int a, int p) {
  std::vector<AxisTerm> t = {{a, 0, 1.0}};
  for (int k = 0; k < p; ++k) {
    std::vector<AxisTerm> u;
    auto add = [&](int pw, int m, double c) {
      for (auto& x : u)
        if (x.pow == pw && x.m == m) { x.c += c; return; }
      u.push_back({pw, m, c});
    };
    for (const auto& x : t) {
      if (x.pow) add(x.pow - 1, x.m, x.pow * x.c);
      add(x.pow + 1, x.m + 1, 2.0 * x.c);
    }
    t = u;
  }
  return t;
}

// The terms of every derivative of every Cartesian component of one l:
// c X^i Y^j Z^k R_m, in the order of AoValues (value; x y z; xx xy ...; d3).
struct Mono { int i, j, k, m; double c; };
using ShellTerms = std::vector<std::vector<std::vector<Mono>>>;  // [derivative][component]
const int kDer[20][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {2, 0, 0}, {1, 1, 0}, {1, 0, 1}, {0, 2, 0}, {0, 1, 1}, {0, 0, 2},
                         {3, 0, 0}, {2, 1, 0}, {2, 0, 1}, {1, 2, 0}, {1, 1, 1}, {1, 0, 2}, {0, 3, 0}, {0, 2, 1}, {0, 1, 2}, {0, 0, 3}};
const int kNumDer[4] = {1, 4, 10, 20};

const ShellTerms& shell_terms(int l) {
  static std::map<int, ShellTerms> cache;
  static std::mutex mu;
  std::lock_guard<std::mutex> lk(mu);
  auto it = cache.find(l);
  if (it != cache.end()) return it->second;
  ShellTerms st(20);
  for (int d = 0; d < 20; ++d)
    for (int lx = l; lx >= 0; --lx)  // libcint order
      for (int ly = l - lx; ly >= 0; --ly) {
        std::vector<Mono> v;
        for (const auto& x : axis_derivative(lx, kDer[d][0]))
          for (const auto& y : axis_derivative(ly, kDer[d][1]))
            for (const auto& z : axis_derivative(l - lx - ly, kDer[d][2]))
              v.push_back({x.pow, y.pow, z.pow, x.m + y.m + z.m, x.c * y.c * z.c});
        st[d].push_back(v);
      }
  return cache.emplace(l, std::move(st)).first->second;
}

// At most kMaxPoints points, into rows g0.. of the output matrices.
void eval_block(const Basis& b, const double* xyz, int n, int g0, int deriv, Mat* const* out, const std::vector<int>* shells) {
  const Kernels& K = kernels();
  constexpr int N = kMaxPoints;
  const int nd = kNumDer[deriv], nsel = shells ? static_cast<int>(shells->size()) : b.nshl();
  const int nv = (n + 3) / 4 * 4;  // the padding repeats the last point
  double r2[N], one[N];
  std::fill(one, one + N, 1.0);
  std::vector<double> pw[3], expo, ebuf, cart;  // powers of x, y, z; exponentials of this atom's primitives
  double Rb[4][N];
  double* R[4] = {Rb[0], Rb[1], Rb[2], Rb[3]};
  int atom = -1, npow = 0, col = 0;
  std::vector<const double*> e;
  std::vector<Kernels::Term> tm;
  for (int is = 0; is < nsel; ++is) {
    const Shell& s = b.shells()[shells ? (*shells)[is] : is];
    const int col0 = col, l = s.l, nc = (l + 1) * (l + 2) / 2, np = static_cast<int>(s.exps.size());
    col += s.nao;
    if (s.atom != atom) {
      atom = s.atom;
      npow = 0;
      expo.clear();
      for (int c = 0; c < 3; ++c) {
        pw[c].resize(N);
        for (int g = 0; g < nv; ++g) pw[c][g] = xyz[3 * std::min(g, n - 1) + c] - s.center[c];
      }
      for (int g = 0; g < nv; ++g) r2[g] = pw[0][g] * pw[0][g] + pw[1][g] * pw[1][g] + pw[2][g] * pw[2][g];
      npow = 1;
    }
    for (; npow < l + deriv; ++npow)  // pw[c][(p-1) N + g] = coordinate^p
      for (int c = 0; c < 3; ++c) {
        pw[c].resize((npow + 1) * static_cast<size_t>(N));
        for (int g = 0; g < nv; ++g) pw[c][npow * N + g] = pw[c][(npow - 1) * N + g] * pw[c][g];
      }
    // Shells of one atom share exponents (the s and p of a Pople SP shell).
    std::vector<int> at(np);
    for (int p = 0; p < np; ++p) {
      size_t k = 0;
      while (k < expo.size() && expo[k] != s.exps[p]) ++k;
      if (k == expo.size()) {
        expo.push_back(s.exps[p]);
        if (ebuf.size() < expo.size() * N) ebuf.resize(expo.size() * N);
        K.gauss(nv, s.exps[p], r2, &ebuf[k * N]);
      }
      at[p] = static_cast<int>(k);
    }
    e.resize(np);
    for (int p = 0; p < np; ++p) e[p] = &ebuf[static_cast<size_t>(at[p]) * N];
    const double fac = l == 0 ? 0.282094791773878143 : (l == 1 ? 0.488602511902919921 : 1.0);
    K.radial(nv, np, s.exps.data(), s.coefs.data(), e.data(), fac, r2, s.extent * s.extent, deriv, R);
    const ShellTerms& st = shell_terms(l);
    const Mat* T = (b.spherical() && l >= 2) ? &c2s(l) : nullptr;
    auto axis = [&](int c, int p) { return p ? &pw[c][(p - 1) * static_cast<size_t>(N)] : one; };
    if (T) cart.assign(static_cast<size_t>(nc) * N, 0.0);
    for (int d = 0; d < nd; ++d) {
      if (T && d) std::fill(cart.begin(), cart.end(), 0.0);
      for (int c = 0; c < nc; ++c) {
        tm.clear();
        for (const Mono& m : st[d][c]) tm.push_back({m.c, axis(0, m.i), axis(1, m.j), axis(2, m.k), R[m.m]});
        K.terms(n, static_cast<int>(tm.size()), tm.data(), T ? &cart[static_cast<size_t>(c) * N] : &(*out[d])(g0, col0 + c));
      }
      if (!T) continue;
      for (int m = 0; m < 2 * l + 1; ++m)
        for (int c = 0; c < nc; ++c)
          if ((*T)(c, m) != 0.0) K.axpy(n, (*T)(c, m), &cart[static_cast<size_t>(c) * N], &(*out[d])(g0, col0 + m));
    }
  }
}
}  // namespace

void eval_ao(const Basis& b, const double* xyz, int n, int deriv, AoValues& out, const std::vector<int>* shells) {
  int nb = b.nbf();
  if (shells) {
    nb = 0;
    for (int k : *shells) nb += b.shells()[k].nao;
  }
  Mat* m[20] = {&out.phi, &out.dx, &out.dy, &out.dz, &out.dxx, &out.dxy, &out.dxz, &out.dyy, &out.dyz, &out.dzz};
  for (int q = 0; q < 10; ++q) m[10 + q] = &out.d3[q];
  for (int d = 0; d < kNumDer[deriv]; ++d) m[d]->setZero(n, nb);
  for (int g0 = 0; g0 < n; g0 += kMaxPoints)
    eval_block(b, xyz + 3 * static_cast<size_t>(g0), std::min(kMaxPoints, n - g0), g0, deriv, m, shells);
}

}  // namespace qm
