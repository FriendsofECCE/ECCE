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

// AOs of one shell at the given points, in units of a length where it is not small
// (a tight shell vanishes at any fixed distance).
Mat shell_values(const Basis& basis, const Shell& s, const std::vector<double>& points) {
  const double unit = 1 / std::sqrt(*std::min_element(s.exps.begin(), s.exps.end()));
  std::vector<double> p(points.size());
  for (size_t i = 0; i < p.size(); ++i) p[i] = s.center[i % 3] + unit * points[i];
  AoValues ao;
  eval_ao(basis, p.data(), static_cast<int>(p.size() / 3), 0, ao);
  return ao.phi.middleCols(s.ao0, s.nao);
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

AtomFrame parity_frame(const Basis& basis) {
  // A general point and its three mirror images; two radii, for the case of a node.
  const double q[2][3] = {{0.31, 0.47, 0.73}, {0.83, 0.59, 1.07}};
  std::vector<double> p;
  for (const auto& x : q)
    for (int image = 0; image < 4; ++image)
      for (int k = 0; k < 3; ++k) p.push_back(image == k + 1 ? -x[k] : x[k]);
  AtomFrame f;
  f.label.assign(basis.nbf(), 0);
  for (const Shell& s : basis.shells()) {
    const Mat phi = shell_values(basis, s, p);
    for (int i = 0; i < s.nao; ++i)
      for (int k = 0; k < 3; ++k)
        if (phi(0, i) * phi(k + 1, i) + phi(4, i) * phi(k + 5, i) < 0) f.label[s.ao0 + i] |= 1 << k;
  }
  return f;
}

AtomFrame trigonal_frame(const Basis& basis) {
  const int n = basis.nbf(), np = 40, turns[6][3] = {{0, 1, 2}, {1, 2, 0}, {2, 0, 1}, {1, 0, 2}, {0, 2, 1}, {2, 1, 0}};
  // The AOs at points in general directions, and at the same points with x, y
  // and z changed round: how a shell turns follows from the two.
  std::vector<double> p[6];
  for (int i = 0; i < np; ++i) {
    const double z = 1 - (2 * i + 1.0) / np, w = 2.4 * i, r = i % 2 ? 0.8 : 1.3;
    const double x[3] = {r * std::sqrt(1 - z * z) * std::cos(w), r * std::sqrt(1 - z * z) * std::sin(w), r * z};
    for (int g = 0; g < 6; ++g)
      for (int k = 0; k < 3; ++k) p[g].push_back(x[turns[g][k]]);
  }
  // e pair: (1,1,-2) and (1,-1,0), even and odd when x and y change places.
  const double e[2][3] = {{1 / std::sqrt(6.0), 1 / std::sqrt(6.0), -2 / std::sqrt(6.0)}, {std::sqrt(0.5), -std::sqrt(0.5), 0}};
  AtomFrame f;
  f.label.assign(n, 0);
  f.T = Mat::Zero(n, n);
  for (const Shell& s : basis.shells()) {
    const int m = s.nao;
    const Eigen::ColPivHouseholderQR<Mat> fit(shell_values(basis, s, p[0]));
    Mat P[4], step = Mat::Zero(m, m);  // projectors a1, a2, e first, e second; first to second
    for (Mat& x : P) x = Mat::Zero(m, m);
    for (int g = 0; g < 6; ++g) {
      const Mat R = fit.solve(shell_values(basis, s, p[g]));
      double d[2][2] = {{0}};
      for (int a = 0; a < 2; ++a)
        for (int b = 0; b < 2; ++b)
          for (int k = 0; k < 3; ++k) d[a][b] += e[a][turns[g][k]] * e[b][k];
      P[0] += R / 6;
      P[1] += (g < 3 ? R : -R) / 6;
      P[2] += d[0][0] * R / 3;
      P[3] += d[1][1] * R / 3;
      step += d[1][0] * R / 3;
    }
    int at_col = s.ao0;
    const int odd = s.l % 2 ? 4 : 0;
    auto put = [&](const Mat& V, int k) {
      for (Eigen::Index c = 0; c < V.cols(); ++c, ++at_col) {
        f.T.block(s.ao0, at_col, m, 1) = V.col(c);
        f.label[at_col] = odd + k;
      }
    };
    for (int k = 0; k < 3; ++k) {
      Eigen::SelfAdjointEigenSolver<Mat> es(0.5 * (P[k] + P[k].transpose()));
      const int dim = static_cast<int>((es.eigenvalues().array() > 0.5).count());
      const Mat V = es.eigenvectors().rightCols(dim);
      put(V, k);
      if (k == 2) put(step * V, 3);
    }
    if (at_col != s.ao0 + m) throw Error("internal: a shell does not turn into itself");
  }
  if ((f.T.transpose() * f.T - Mat::Identity(n, n)).cwiseAbs().maxCoeff() > 1e-8) throw Error("internal: trigonal functions not orthogonal");
  return f;
}

void keep_labels(const AtomFrame& f, Mat& F) {
  if (f.T.size()) F = f.T.transpose() * F * f.T;
  for (Eigen::Index j = 0; j < F.cols(); ++j)
    for (Eigen::Index i = 0; i < F.rows(); ++i)
      if (f.label[i] != f.label[j]) F(i, j) = 0;
  if (f.T.size()) F = f.T * F * f.T.transpose();
}

double label_mixing(const AtomFrame& f, const Mat& D) {
  Mat K = D;
  keep_labels(f, K);
  return (D - K).cwiseAbs().maxCoeff();
}

void diagonalize_labels(const AtomFrame& f, const Mat& F0, const Mat& X0, Vec& eps, Mat& C) {
  const bool turned = f.T.size() > 0;
  const Mat F = turned ? Mat(f.T.transpose() * F0 * f.T) : F0, X = turned ? Mat(f.T.transpose() * X0 * f.T) : X0;
  const int n = static_cast<int>(F.rows());
  Vec e(n);
  Mat V = Mat::Zero(n, n);
  int done = 0;
  for (int p = 0; p < 8; ++p) {
    std::vector<int> ix;
    for (int i = 0; i < n; ++i)
      if (f.label[i] == p) ix.push_back(i);
    const int m = static_cast<int>(ix.size());
    if (!m) continue;
    Mat a(m, m), x(m, m);
    for (int i = 0; i < m; ++i)
      for (int j = 0; j < m; ++j) { a(i, j) = F(ix[i], ix[j]); x(i, j) = X(ix[i], ix[j]); }
    Eigen::SelfAdjointEigenSolver<Mat> es(x.transpose() * a * x);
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
  if (turned) C = f.T * C;
}

double descend(const AtomFrame& frame, const Mat& S, const Mat& X, Reference ref, int na, int nb, const AtomFock& fock,
               int max_steps, double conv_grad, AtomStart& at) {
  const int n = static_cast<int>(S.rows()), sets = ref == Reference::Unrestricted ? 2 : 1;
  // Spaces: UHF occupied | empty for each spin; else doubly | singly | empty.
  struct Vars { Mat v[2]; };
  Vars C;
  std::vector<int> ends[2];
  for (int s = 0; s < sets; ++s) {
    const Mat D = sets == 2 ? (s ? at.D_b : at.D_a) : Mat(at.D_a + at.D_b);
    Vec e;
    diagonalize_labels(frame, -(S * D * S), X, e, C.v[s]);
    ends[s] = sets == 2 ? std::vector<int>{0, s ? nb : na, n} : std::vector<int>{0, nb, na, n};
  }
  auto densities = [&](const Vars& c, Mat& Da, Mat& Db) {
    Da = c.v[0].leftCols(na) * c.v[0].leftCols(na).transpose();
    Db = c.v[sets - 1].leftCols(nb) * c.v[sets - 1].leftCols(nb).transpose();
  };
  auto dot = [&](const Vars& a, const Vars& b) {
    double d = 0;
    for (int s = 0; s < sets; ++s) d += a.v[s].cwiseProduct(b.v[s]).sum();
    return d;
  };
  // Element (q, p): p turned towards q of a later space.  h is what the orbital
  // energies alone give for the second derivative.
  auto gradient = [&](const Vars& c, const Mat& Fa, const Mat& Fb, Vars& g, Vars& h) {
    for (int s = 0; s < sets; ++s) {
      g.v[s] = h.v[s] = Mat::Zero(n, n);
      const Mat fa = c.v[s].transpose() * (sets == 2 && s ? Fb : Fa) * c.v[s];
      const Mat fb = sets == 2 ? fa : Mat(c.v[s].transpose() * Fb * c.v[s]);
      auto space = [&](int i) { return i < ends[s][1] ? 0 : i < ends[s][2] ? 1 : 2; };
      for (int p = 0; p < n; ++p)
        for (int q = p + 1; q < n; ++q) {
          const int sp = space(p), sq = space(q);
          if (sp == sq) continue;
          const double wa = sets == 2 || sq == 2 ? 2 : 0, wb = sets == 1 && sp == 0 ? 2 : 0;
          g.v[s](q, p) = wa * fa(q, p) + wb * fb(q, p);
          h.v[s](q, p) = std::max(0.4, std::fabs(wa * (fa(q, q) - fa(p, p)) + wb * (fb(q, q) - fb(p, p))));
        }
    }
  };
  // Within a space the orbitals are free; the eigenvectors of F make h a good guess.
  auto canonical = [&](Vars& c, const Mat& Fa, const Mat& Fb) {
    for (int s = 0; s < sets; ++s)
      for (size_t k = 1; k < ends[s].size(); ++k) {
        const int from = ends[s][k - 1], m = ends[s][k] - from;
        if (m < 2) continue;
        const Mat O = c.v[s].middleCols(from, m);
        Eigen::SelfAdjointEigenSolver<Mat> es(O.transpose() * (sets == 2 ? (s ? Fb : Fa) : Mat(0.5 * (Fa + Fb))) * O);
        c.v[s].middleCols(from, m) = O * es.eigenvectors();
      }
  };
  auto turn = [&](const Vars& c, const Vars& k, double t) {
    Vars out;
    const Mat I = Mat::Identity(n, n);
    for (int s = 0; s < sets; ++s) {
      const Mat A = 0.5 * t * (k.v[s] - k.v[s].transpose());
      out.v[s] = c.v[s] * (I - A).partialPivLu().solve(I + A);
    }
    return out;
  };

  Mat Da, Db, Fa, Fb;
  Vars g, h;
  densities(C, Da, Db);
  double E = fock(Da, Db, Fa, Fb);
  canonical(C, Fa, Fb);
  gradient(C, Fa, Fb, g, h);
  std::vector<std::pair<Vars, Vars>> past;  // steps and changes of the gradient (L-BFGS)
  for (int it = 0; it < max_steps; ++it) {
    double gmax = 0;
    for (int s = 0; s < sets; ++s) gmax = std::max(gmax, g.v[s].cwiseAbs().maxCoeff());
    if (gmax < conv_grad) break;
    Vars d = g;
    std::vector<double> a(past.size());
    for (size_t i = past.size(); i-- > 0;) {
      a[i] = dot(past[i].first, d) / dot(past[i].first, past[i].second);
      for (int s = 0; s < sets; ++s) d.v[s] -= a[i] * past[i].second.v[s];
    }
    for (int s = 0; s < sets; ++s) d.v[s] = (h.v[s].array() > 0).select(d.v[s].array() / h.v[s].array().max(1e-3), 0.0).matrix();
    for (size_t i = 0; i < past.size(); ++i) {
      const double b = dot(past[i].second, d) / dot(past[i].first, past[i].second);
      for (int s = 0; s < sets; ++s) d.v[s] += (a[i] - b) * past[i].first.v[s];
    }
    double big = 0;
    for (int s = 0; s < sets; ++s) { d.v[s] = -d.v[s]; big = std::max(big, d.v[s].cwiseAbs().maxCoeff()); }
    const double slope = dot(g, d);
    double t = std::min(1.0, 0.3 / big), Enew = 0;
    Vars Cn;
    bool ok = false;
    for (int k = 0; k < 8 && slope < 0; ++k) {
      Cn = turn(C, d, t);
      densities(Cn, Da, Db);
      Enew = fock(Da, Db, Fa, Fb);
      if (Enew <= E + 1e-4 * t * slope) { ok = true; break; }
      t *= std::min(0.5, std::max(0.1, -0.5 * t * slope / (Enew - E - t * slope)));
    }
    if (!ok) {
      if (past.empty()) break;
      past.clear();  // steepest descent from here
      densities(C, Da, Db);
      E = fock(Da, Db, Fa, Fb);
      canonical(C, Fa, Fb);
      gradient(C, Fa, Fb, g, h);
      continue;
    }
    Vars gn, sk;
    gradient(Cn, Fa, Fb, gn, h);
    for (int s = 0; s < sets; ++s) { sk.v[s] = t * d.v[s]; g.v[s] = gn.v[s] - g.v[s]; }
    if (dot(sk, g) > 1e-10) past.push_back({sk, g});
    if (past.size() > 12) past.erase(past.begin());
    g = gn;
    C = Cn;
    E = Enew;
  }
  densities(C, at.D_a, at.D_b);
  return E;
}

AtomShells atom_shells(const Basis& basis, const TwoElectron& eri, const Mat& H, const Mat& S, const Mat& X, int electrons) {
  const int n = basis.nbf();
  AtomShells a;
  a.frame = parity_frame(basis);
  const std::vector<int>& parity = a.frame.label;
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
    diagonalize_labels(a.frame, F, X, e, C);
    a.C = Mat::Zero(n, kOrbitals);
    a.have.assign(kOrbitals, false);
    auto put = [&](int slot, const Vec& c) { a.C.col(slot) = c; a.have[slot] = true; };
    int seen[8] = {0}, ns = 0, nd = 0;
    std::vector<int> even;
    for (int k = 0; k < n; ++k) {
      int at = 0;
      C.col(k).cwiseAbs().maxCoeff(&at);
      const int p = parity[at];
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
    keep_labels(a.frame, F);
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
  // Signs of 3d as in xy, xz, yz, 2z2-x2-y2 and x2-y2, for sums of them.
  const double* o = basis.shells().front().center;
  const double p[3] = {o[0] + 0.9, o[1] + 0.7, o[2] + 1.1};
  AoValues ao;
  eval_ao(basis, p, 1, 0, ao);
  for (int i = D3; i < D3 + 5; ++i)
    if ((ao.phi.row(0) * a.C.col(i))(0) < 0) a.C.col(i) *= -1;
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

std::vector<AtomStart> trigonal_starts(const AtomShells& shells, const Mat& S, Reference ref, int na, int nb) {
  std::vector<AtomStart> out;
  auto fits = [](int k) { return k >= 9 && k <= 15; };
  if (!fits(na) || !fits(nb) || !(open_4s3d(na) || open_4s3d(nb))) return out;
  for (int i : {3, D3 + 0, D3 + 1, D3 + 2, D3 + 3, D3 + 4})
    if (!shells.have[i]) return out;
  const auto c = [&](int i) { return shells.C.col(i); };
  Mat core = Mat::Zero(S.rows(), S.rows());
  for (int i : {0, 1, 2, P2 + 0, P2 + 1, P2 + 2, P3 + 0, P3 + 1, P3 + 2}) core += c(i) * c(i).transpose();
  // xy xz yz hold one a1 and one e pair, z2 and -(x2-y2) are the other e pair;
  // the first members of both are even when x and y change places.
  const double r6 = std::sqrt(1.0 / 6), r2 = std::sqrt(0.5);
  const Vec s4 = c(3), a1 = (c(D3) + c(D3 + 1) + c(D3 + 2)) / std::sqrt(3.0);
  const Vec t1 = r6 * (2 * c(D3) - c(D3 + 1) - c(D3 + 2)), t2 = r2 * (c(D3 + 1) - c(D3 + 2));
  const Vec g1 = c(D3 + 3), g2 = c(D3 + 4);
  auto pure = [](const Vec& v) { return Mat(v * v.transpose()); };
  std::vector<Mat> one[2];  // the ways to hold one a1 orbital, and one e pair
  for (int k = 0; k < 4; ++k) {
    const double x = std::cos(k * M_PI / 4), y = std::sin(k * M_PI / 4);
    one[0].push_back(pure(x * s4 + y * a1));
    one[1].push_back(pure(x * g1 + y * t1) + pure(y * t2 - x * g2));
  }
  auto ways = [&](int electrons) {
    std::vector<Mat> w;
    const int k = electrons - 9;
    for (int a = 0; a <= 2; ++a) {
      if (k < a || (k - a) % 2 || (k - a) / 2 > 2) continue;
      const int pairs = (k - a) / 2;
      const std::vector<Mat> none(1, Mat::Zero(S.rows(), S.rows())), A(1, pure(s4) + pure(a1)), Eg(1, pure(g1) + pure(g2) + pure(t1) + pure(t2));
      for (const Mat& x : a == 0 ? none : a == 1 ? one[0] : A)
        for (const Mat& y : pairs == 0 ? none : pairs == 1 ? one[1] : Eg) w.push_back(core + x + y);
    }
    return w;
  };
  const std::vector<Mat> wa = ways(na), wb = ways(nb);
  for (const Mat& a : wa)
    for (const Mat& b : wb) {
      // Restricted open shells: the beta space inside the alpha one.
      if (ref != Reference::Unrestricted && std::fabs((a * S * b * S).trace() - nb) > 1e-3) continue;
      out.push_back({a, b});
    }
  return out;
}

std::vector<AtomStart> mixed_valence(const AtomFrame& frame, const ScfResult& r) {
  const std::vector<int>& parity = frame.label;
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
  if (r.reference == Reference::Restricted) {
    if (open_4s3d(na)) turn(true, true, 0, na, na, n);
  } else if (r.reference == Reference::RestrictedOpen) {
    if (open_4s3d(na)) turn(true, false, nb, na, na, n);
    if (open_4s3d(nb)) turn(false, true, 0, nb, nb, na);
    if (open_4s3d(na) && open_4s3d(nb)) turn(true, true, 0, nb, na, n);
  } else {
    if (open_4s3d(na)) turn(true, false, 0, na, na, n);
    if (open_4s3d(nb)) turn(false, true, 0, nb, nb, n);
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
