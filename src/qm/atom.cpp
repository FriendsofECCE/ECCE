#include "atom.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <set>
#include <utility>
#include "ao.hpp"

namespace qm {

namespace {

enum { S0 = 0, P2 = 4, P3 = 7, D3 = 10, P4 = 15, kOrbitals = 18 };  // columns of AtomShells::C
using Mask = unsigned;

// Values of the AOs at n points along each of x, y and z.
void axis_values(const Basis& basis, const std::vector<double>& r, Mat v[3]) {
  const double* o = basis.shells().front().center;
  for (int c = 0; c < 3; ++c) {
    std::vector<double> p(3 * r.size());
    for (size_t i = 0; i < r.size(); ++i)
      for (int k = 0; k < 3; ++k) p[3 * i + k] = o[k] + (k == c ? r[i] : 0.0);
    AoValues ao;
    eval_ao(basis, p.data(), static_cast<int>(r.size()), 0, ao);
    v[c] = ao.phi;
  }
}

// All ways to put n electrons of one spin into the shells: noble gas cores
// first, and 4s and 3d in any order, since they are close in energy.
std::vector<Mask> spin_occupations(int n, bool also_4p) {
  std::vector<Mask> out;
  auto choose = [&](Mask core, const std::vector<int>& from, int k) {
    const int m = static_cast<int>(from.size());
    for (Mask b = 0; b < (1u << m); ++b) {
      Mask occ = core;
      int count = 0;
      for (int i = 0; i < m; ++i)
        if (b >> i & 1u) { occ |= 1u << from[i]; ++count; }
      if (count == k) out.push_back(occ);
    }
  };
  const Mask he = 1u, be = 3u, ne = be | 7u << P2, mg = ne | 4u, ar = mg | 7u << P3, zn = ar | 8u | 31u << D3;
  if (n < 0 || n > 18) return out;
  if (n <= 1) out.push_back(n ? he : 0u);
  else if (n <= 5) choose(be, {P2, P2 + 1, P2 + 2}, n - 2);
  else if (n <= 9) choose(mg, {P3, P3 + 1, P3 + 2}, n - 6);
  else if (n <= 15) choose(ar, {3, D3, D3 + 1, D3 + 2, D3 + 3, D3 + 4}, n - 9);
  else choose(zn, {P4, P4 + 1, P4 + 2}, n - 15);
  if (also_4p && n == 11) out.push_back(ar | 8u | 4u << P4);
  return out;
}

// The occupation with the axes renamed.  Turning z2 or x2-y2 to other axes
// gives neither, so with one of the two filled only x and y may change places.
Mask renamed(Mask m, const int* axis) {
  Mask out = m & ~(7u << P2 | 7u << P3 | 7u << P4 | 7u << D3);
  for (int shell : {P2, P3, P4})
    for (int c = 0; c < 3; ++c)
      if (m >> (shell + c) & 1u) out |= 1u << (shell + axis[c]);
  for (int c = 0; c < 3; ++c)  // xy xz yz: named by the axis left out, z y x
    if (m >> (D3 + 2 - c) & 1u) out |= 1u << (D3 + 2 - axis[c]);
  return out;
}

std::pair<Mask, Mask> standard(Mask a, Mask b) {
  auto whole = [](Mask m) { m = m >> (D3 + 3) & 3u; return m == 0 || m == 3; };
  const bool all = whole(a) && whole(b);
  int axis[3] = {0, 1, 2};
  std::pair<Mask, Mask> best(a, b);
  do {
    if (all || axis[2] == 2) best = std::max(best, std::make_pair(renamed(a, axis), renamed(b, axis)));
  } while (std::next_permutation(axis, axis + 3));
  return best;
}

}  // namespace

std::vector<int> ao_parity(const Basis& basis) {
  const double* o = basis.shells().front().center;
  // A general point and its three mirror images; two radii, for the case of a node.
  const double q[2][3] = {{0.31, 0.47, 0.73}, {0.83, 0.59, 1.07}};
  std::vector<double> p;
  for (const auto& x : q)
    for (int image = 0; image < 4; ++image)
      for (int k = 0; k < 3; ++k) p.push_back(o[k] + (image == k + 1 ? -x[k] : x[k]));
  AoValues ao;
  eval_ao(basis, p.data(), 8, 0, ao);
  std::vector<int> parity(basis.nbf(), 0);
  for (int i = 0; i < basis.nbf(); ++i)
    for (int k = 0; k < 3; ++k)
      if (ao.phi(0, i) * ao.phi(k + 1, i) + ao.phi(4, i) * ao.phi(k + 5, i) < 0) parity[i] |= 1 << k;
  return parity;
}

void keep_parity(const std::vector<int>& parity, Mat& F) {
  for (Eigen::Index j = 0; j < F.cols(); ++j)
    for (Eigen::Index i = 0; i < F.rows(); ++i)
      if (parity[i] != parity[j]) F(i, j) = 0;
}

double parity_mixing(const std::vector<int>& parity, const Mat& D) {
  Mat K = D;
  keep_parity(parity, K);
  return (D - K).cwiseAbs().maxCoeff();
}

void diagonalize_parity(const std::vector<int>& parity, const Mat& F, const Mat& X, Vec& eps, Mat& C) {
  const int n = static_cast<int>(F.rows());
  Vec e(n);
  Mat V = Mat::Zero(n, n);
  int done = 0;
  for (int p = 0; p < 8; ++p) {
    std::vector<int> ix;
    for (int i = 0; i < n; ++i)
      if (parity[i] == p) ix.push_back(i);
    const int m = static_cast<int>(ix.size());
    if (!m) continue;
    Mat f(m, m), x(m, m);
    for (int i = 0; i < m; ++i)
      for (int j = 0; j < m; ++j) { f(i, j) = F(ix[i], ix[j]); x(i, j) = X(ix[i], ix[j]); }
    Eigen::SelfAdjointEigenSolver<Mat> es(x.transpose() * f * x);
    const Mat c = x * es.eigenvectors();
    for (int k = 0; k < m; ++k) {
      e(done + k) = es.eigenvalues()(k);
      for (int i = 0; i < m; ++i) V(ix[i], done + k) = c(i, k);
    }
    done += m;
  }
  std::vector<int> order(n);
  std::iota(order.begin(), order.end(), 0);
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return e(a) < e(b); });
  eps.resize(n);
  C.resize(n, n);
  for (int k = 0; k < n; ++k) { eps(k) = e(order[k]); C.col(k) = V.col(order[k]); }
}

void lowest_by_parity(const std::vector<int>& parity, const Mat& S, const Mat& D1, const Mat& D2, Mat& C, Vec& eps) {
  const int n = static_cast<int>(C.cols());
  std::vector<int> group(n, 2);  // 0: held by D1, 1: by D2, 2: empty
  double hold[8][2] = {{0}};
  const Vec n1 = (D1 * S).diagonal(), n2 = (D2 * S).diagonal();
  for (int i = 0; i < n; ++i) { hold[parity[i]][0] += n1(i); hold[parity[i]][1] += n2(i); }
  for (int k = 0; k < n; ++k) {  // by energy
    int at = 0;
    C.col(k).cwiseAbs().maxCoeff(&at);
    double* h = hold[parity[at]];
    for (int g = 0; g < 2; ++g)
      if (h[g] > 0.5) { h[g] -= 1; group[k] = g; break; }
  }
  std::vector<int> order(n);
  std::iota(order.begin(), order.end(), 0);
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return group[a] < group[b]; });
  const Mat C0 = C;
  const Vec e0 = eps;
  for (int k = 0; k < n; ++k) { C.col(k) = C0.col(order[k]); eps(k) = e0(order[k]); }
}

AtomShells atom_shells(const Basis& basis, const TwoElectron& eri, const Mat& H, const Mat& S, const Mat& X, int electrons) {
  const int n = basis.nbf();
  AtomShells a;
  a.parity = ao_parity(basis);
  Mat axis[3];
  axis_values(basis, {0.3, 0.6, 1.0, 1.6, 2.5, 4.0}, axis);
  // Electrons per orbital, the same for all members of a shell.
  Vec occ = Vec::Zero(kOrbitals);
  double left = electrons;
  const int filling[][2] = {{0, 1}, {1, 1}, {P2, 3}, {2, 1}, {P3, 3}, {3, 1}, {D3, 5}, {P4, 3}};
  for (const auto& s : filling) {
    const double put = std::min(left, 2.0 * s[1]);
    occ.segment(s[0], s[1]).setConstant(put / s[1]);
    left -= put;
  }
  auto sort_out = [&](const Mat& F) {
    Vec e;
    Mat C;
    diagonalize_parity(a.parity, F, X, e, C);
    a.C = Mat::Zero(n, kOrbitals);
    a.have.assign(kOrbitals, false);
    auto put = [&](int slot, const Vec& c) { a.C.col(slot) = c; a.have[slot] = true; };
    int seen[8] = {0}, ns = 0, nd = 0;
    std::vector<int> even;
    for (int k = 0; k < n; ++k) {
      int at = 0;
      C.col(k).cwiseAbs().maxCoeff(&at);
      const int p = a.parity[at];
      if (p == 0) { even.push_back(k); continue; }
      const int c = p == 1 ? 0 : p == 2 ? 1 : p == 4 ? 2 : -1;
      if (c >= 0) {  // f functions lie above the occupied p
        static const int shell[] = {P2, P3, P4};
        if (seen[p] < 3) put(shell[seen[p]] + c, C.col(k));
      } else if (p != 7 && seen[p] == 0) put(D3 + (p == 3 ? 0 : p == 5 ? 1 : 2), C.col(k));
      ++seen[p];
    }
    // Even in all three: s is the same along every axis; z2 and x2-y2 come as a
    // degenerate pair in any mixture and are told apart by x and y.
    auto difference = [&](int k, int c, int d) { return Vec((axis[c] - axis[d]) * C.col(k)); };
    for (size_t i = 0; i < even.size(); ++i) {
      const int k = even[i];
      const double uneven = difference(k, 0, 1).norm() + difference(k, 0, 2).norm();
      if (uneven < 1e-5 * (axis[0] * C.col(k)).norm()) {
        if (ns < 4) put(S0 + ns, C.col(k));
        ++ns;
      } else if (i + 1 < even.size() && std::fabs(e(even[i + 1]) - e(k)) < 1e-6) {
        const int l = even[++i];
        const Vec u = difference(k, 0, 1), v = difference(l, 0, 1);
        int at = 0;
        (u.array().square() + v.array().square()).maxCoeff(&at);
        const double h = std::hypot(u(at), v(at)), cu = u(at) / h, cv = v(at) / h;
        if (nd++ == 0) {
          put(D3 + 3, cv * C.col(k) - cu * C.col(l));
          put(D3 + 4, cu * C.col(k) + cv * C.col(l));
        }
      }
    }
  };
  Mat F = H;
  sort_out(F);
  std::vector<Mat> Fs, Es;
  for (int it = 0; it < 60; ++it) {
    const Mat D = a.C * occ.asDiagonal() * a.C.transpose();
    std::vector<Mat> J, K;
    eri.jk({D}, J, K, true);
    F = H + J[0] - 0.5 * K[0];
    keep_parity(a.parity, F);
    const Mat err = X.transpose() * (F * D * S - S * D * F) * X;
    Fs.push_back(F);
    Es.push_back(err);
    if (Fs.size() > 8) { Fs.erase(Fs.begin()); Es.erase(Es.begin()); }
    const int m = static_cast<int>(Fs.size());
    if (m > 1) {
      Mat B = Mat::Zero(m + 1, m + 1);
      for (int i = 0; i < m; ++i)
        for (int j = 0; j < m; ++j) B(i, j) = Es[i].cwiseProduct(Es[j]).sum();
      B.topLeftCorner(m, m) /= B.topLeftCorner(m, m).diagonal().maxCoeff();
      B.row(m).head(m).setConstant(-1);
      B.col(m).head(m).setConstant(-1);
      Vec rhs = Vec::Zero(m + 1);
      rhs(m) = -1;
      const Vec c = B.colPivHouseholderQr().solve(rhs);
      F.setZero();
      for (int i = 0; i < m; ++i) F += c(i) * Fs[i];
    }
    sort_out(F);
    if (err.cwiseAbs().maxCoeff() < 1e-6) break;
  }
  return a;
}

std::vector<AtomStart> atom_starts(const AtomShells& shells, Reference ref, int na, int nb) {
  std::vector<AtomStart> out;
  std::set<std::pair<Mask, Mask>> seen;
  auto density = [&](Mask m) {
    Mat D = Mat::Zero(shells.C.rows(), shells.C.rows());
    for (int i = 0; i < kOrbitals; ++i)
      if (m >> i & 1u) D += shells.C.col(i) * shells.C.col(i).transpose();
    return D;
  };
  auto possible = [&](Mask m) {
    for (int i = 0; i < kOrbitals; ++i)
      if ((m >> i & 1u) && !shells.have[i]) return false;
    return true;
  };
  for (Mask a : spin_occupations(na, nb == 9))
    for (Mask b : spin_occupations(nb, false)) {
      if (ref == Reference::Restricted ? a != b : ref == Reference::RestrictedOpen && (b & ~a)) continue;
      if (!possible(a) || !possible(b) || !seen.insert(standard(a, b)).second) continue;
      out.push_back({density(a), density(b)});
    }
  return out;
}

std::vector<AtomStart> mixed_valence(const std::vector<int>& parity, const ScfResult& r) {
  std::vector<AtomStart> out;
  // Up to two even orbitals of [first, last), the ones nearest to the gap.
  auto nearest = [&](const Vec& e, const Mat& C, int first, int last, bool occupied) {
    std::vector<int> k;
    for (int i = first; i < last; ++i) {
      int at = 0;
      C.col(i).cwiseAbs().maxCoeff(&at);
      if (parity[at] == 0 && e(i) > -1.2) k.push_back(i);  // not 3s
    }
    std::sort(k.begin(), k.end(), [&](int a, int b) { return occupied ? e(a) > e(b) : e(a) < e(b); });
    if (k.size() > 2) k.resize(2);
    return k;
  };
  auto turn = [&](bool alpha, bool beta, int o0, int o1, int v0, int v1) {
    const Mat& C = alpha ? r.C_a : r.C_b;
    const Vec& e = alpha ? r.eps_a : r.eps_b;
    for (int o : nearest(e, C, o0, o1, true))
      for (int v : nearest(e, C, v0, v1, false))
        for (double sign : {1.0, -1.0}) {
          const Vec w = std::sqrt(0.5) * (C.col(o) + sign * C.col(v));
          const Mat change = w * w.transpose() - C.col(o) * C.col(o).transpose();
          out.push_back({alpha ? Mat(r.D_a + change) : r.D_a, beta ? Mat(r.D_b + change) : r.D_b});
        }
  };
  const int n = static_cast<int>(r.C_a.cols()), na = r.nalpha, nb = r.nbeta;
  auto open = [](int k) { return k > 9 && k < 15; };
  if (r.reference == Reference::Restricted) {
    if (open(na)) turn(true, true, 0, na, na, n);
  } else if (r.reference == Reference::RestrictedOpen) {
    if (open(na)) turn(true, false, nb, na, na, n);
    if (open(nb)) turn(false, true, 0, nb, nb, na);
    if (open(na) && open(nb)) turn(true, true, 0, nb, na, n);
  } else {
    if (open(na)) turn(true, false, 0, na, na, n);
    if (open(nb)) turn(false, true, 0, nb, nb, n);
  }
  return out;
}

std::string atom_configuration(const AtomShells& shells, const Mat& S, const Mat& D) {
  const Mat SC = S * shells.C;
  const Vec q = (SC.transpose() * D * SC).diagonal();
  std::string out;
  const struct { const char* name; int first, count; } list[] = {{"1s", 0, 1}, {"2s", 1, 1}, {"2p", P2, 3}, {"3s", 2, 1},
      {"3p", P3, 3}, {"3d", D3, 5}, {"4s", 3, 1}, {"4p", P4, 3}};
  for (const auto& s : list) {
    const long k = std::lround(q.segment(s.first, s.count).sum());
    if (k > 0) out += (out.empty() ? "" : " ") + std::string(s.name) + std::to_string(k);
  }
  return out;
}

}  // namespace qm
