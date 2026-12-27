#include "df.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include "cint_wrap.hpp"
#include "linalg.hpp"
#include "timing.hpp"

// libcint's headers leave its three- and two-centre integrals out.
extern "C" {
extern CINTIntegralFunction int3c2e_sph, int2c2e_sph, int3c2e_ip1_sph, int2c2e_ip1_sph, int3c2e_ipip1_sph,
    int3c2e_ipvip1_sph, int2c2e_ipip1_sph;
extern CINTOptimizerFunction int3c2e_optimizer, int2c2e_optimizer, int3c2e_ip1_optimizer, int2c2e_ip1_optimizer,
    int3c2e_ipip1_optimizer, int3c2e_ipvip1_optimizer, int2c2e_ipip1_optimizer;
}

namespace qm {

using Index = Eigen::Index;  // 64 bits everywhere; long has 32 on Windows

namespace {
struct Pairing { const char *orbital, *fitting; };
// def2 and cc-pVTZ: the sets were made for them.  The others were tried with
// ecce-qm itself (tests/qm/df_test.py holds the errors).
const Pairing kPairings[] = {
    {"def2-svp", "def2-universal-JKFIT"}, {"def2-tzvp", "def2-universal-JKFIT"},
    {"cc-pvtz", "cc-pVTZ-JKFIT"},
    {"sto-3g", "def2-universal-JKFIT"},   {"3-21g", "def2-universal-JKFIT"},
    {"6-31g", "def2-universal-JKFIT"},    {"6-31g*", "def2-universal-JKFIT"},
    {"6-31+g*", "def2-universal-JKFIT"},  {"6-311g*", "def2-universal-JKFIT"},
    {"cc-pvdz", "def2-universal-JKFIT"},  {"aug-cc-pvdz", "def2-universal-JKFIT"},
};
std::string lower(const std::string& s) {
  std::string r;
  for (char c : s) r += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return r;
}
}  // namespace

std::string fitting_set_for(const std::string& orbital_basis) {
  const std::string k = lower(orbital_basis);
  for (const auto& p : kPairings)
    if (k == p.orbital) return p.fitting;
  return "";
}

std::string fitting_orbital_sets() {
  std::string s;
  for (const auto& p : kPairings) s += (s.empty() ? "" : ", ") + std::string(p.orbital);
  return s;
}

JointBasis::JointBasis(Basis& b, const std::string& named) {
  const std::string set = named.empty() ? fitting_set_for(b.name()) : named;
  if (set.empty())
    throw Error("density fitting: no fitting set is known to suit the basis '" + b.name() + "' (it is available for " +
                fitting_orbital_sets() + "); use the exact integrals");
  if (!b.spherical()) throw Error("density fitting needs spherical d and f functions (spherical true)");
  // The input may carry the orbital basis itself; the fitting set always comes
  // from the library.
  BasisLibrary lib(b.library().dir());
  try {
    aux.reset(new Basis(b.molecule(), lib, set, 1));
  } catch (const Error& e) {
    throw Error("density fitting: " + std::string(e.what()));
  }
  ns = b.nshl();
  nx = aux->nshl();
  bas = b.bas();
  env = b.env();
  const int off = static_cast<int>(env.size());
  env.insert(env.end(), aux->env().begin(), aux->env().end());
  std::vector<int> ab = aux->bas();
  for (int k = 0; k < nx; ++k) {
    ab[k * BAS_SLOTS + PTR_EXP] += off;
    ab[k * BAS_SLOTS + PTR_COEFF] += off;
  }
  bas.insert(bas.end(), ab.begin(), ab.end());
}

namespace {
std::vector<double> basis_key(const Basis& b) {
  std::vector<double> k;
  for (const Shell& s : b.shells()) {
    k.push_back(s.l);
    k.insert(k.end(), s.center, s.center + 3);
    k.insert(k.end(), s.exps.begin(), s.exps.end());
    k.insert(k.end(), s.coefs.begin(), s.coefs.end());
  }
  return k;
}
}  // namespace

bool DfStore::same_geometry(const Basis& b) const { return basis_key(b) == key_; }

DfStore::DfStore(Basis& b, double max_bytes, const std::string& named) : n_(b.nbf()), key_(basis_key(b)) {
  Timed tm("3c integrals and fit");
  JointBasis jb(b, named);
  const Basis& x = *jb.aux;
  set_ = x.name();
  naux_ = x.nbf();
  const int ns = jb.ns, nx = jb.nx, nb = ns + nx, natm = b.natm();
  int *atm = b.atm().data(), *bas = jb.bas.data();
  double* env = jb.env.data();
  const auto &sh = b.shells(), &xs = x.shells();
  int maxn = 0, maxx = 0;
  for (const Shell& s : sh) maxn = std::max(maxn, s.nao);
  for (const Shell& s : xs) maxx = std::max(maxx, s.nao);

  Mat V(naux_, naux_);
  CINTOpt *o2 = nullptr, *o3 = nullptr;
  int2c2e_optimizer(&o2, atm, natm, bas, nb, env);
  int3c2e_optimizer(&o3, atm, natm, bas, nb, env);
#pragma omp parallel
  {
    std::vector<double> buf(static_cast<size_t>(maxx) * maxx), cache;
#pragma omp for schedule(dynamic, 1)
    for (int P = nx - 1; P >= 0; --P)
      for (int Q = 0; Q <= P; ++Q) {
        int shls[2] = {ns + P, ns + Q};
        const size_t cs = int2c2e_sph(nullptr, nullptr, shls, atm, natm, bas, nb, env, o2, nullptr);
        if (cache.size() < cs + 16) cache.resize(cs + 16);
        int2c2e_sph(buf.data(), nullptr, shls, atm, natm, bas, nb, env, o2, cache.data());
        for (int q = 0; q < xs[Q].nao; ++q)
          for (int p = 0; p < xs[P].nao; ++p)
            V(xs[P].ao0 + p, xs[Q].ao0 + q) = V(xs[Q].ao0 + q, xs[P].ao0 + p) = buf[p + xs[P].nao * q];
      }
  }
  Eigen::LLT<Mat> llt(V);
  if (llt.info() != Eigen::Success) throw Error("density fitting: the fitting set " + set_ + " is linearly dependent for this molecule");
  L_ = llt.matrixL();
  const Mat Lt = L_.transpose();

  const std::vector<double> Q = schwarz_bounds(b, false);
  std::vector<std::pair<int, int>> sp;
  const size_t np = static_cast<size_t>(n_) * (n_ + 1) / 2;
  std::vector<char> live(np, 0);
  for (int I = 0; I < ns; ++I)
    for (int J = 0; J <= I; ++J) {
      if (Q[static_cast<size_t>(I) * ns + J] < kSchwarzThreshold) continue;
      sp.emplace_back(I, J);
      for (int i = sh[I].ao0; i < sh[I].ao0 + sh[I].nao; ++i)
        for (int j = sh[J].ao0; j < sh[J].ao0 + sh[J].nao && j <= i; ++j) live[static_cast<size_t>(i) * (i + 1) / 2 + j] = 1;
    }
  col_.assign(np, -1);
  partners_.assign(n_, {});
  for (int i = 0; i < n_; ++i)
    for (int j = 0; j <= i; ++j) {
      const size_t p = static_cast<size_t>(i) * (i + 1) / 2 + j;
      if (!live[p]) continue;
      col_[p] = static_cast<int>(pairs_.size());
      partners_[i].push_back({j, col_[p]});
      if (i != j) partners_[j].push_back({i, col_[p]});
      pairs_.push_back({i, j});
    }
  const double need = 8.0 * naux_ * pairs_.size();
  if (need > max_bytes)
    throw Error("the fitted integrals need " + std::to_string(need / 1e9) + " GB for " + std::to_string(n_) +
                " basis functions; molecule too large for the in-core engine");
  const Index nc = static_cast<Index>(pairs_.size());
  B_ = Mat::Zero(naux_, nc);
#pragma omp parallel
  {
    std::vector<double> buf(static_cast<size_t>(maxn) * maxn * maxx), cache;
#pragma omp for schedule(dynamic, 2)
    for (size_t t = 0; t < sp.size(); ++t) {
      const int I = sp[t].first, J = sp[t].second, ni = sh[I].nao, nj = sh[J].nao;
      auto pair = [&](int i, int j) {
        const size_t a = sh[I].ao0 + i, c = sh[J].ao0 + j;
        return col_[a * (a + 1) / 2 + c];
      };
      for (int P = 0; P < nx; ++P) {
        int shls[3] = {I, J, ns + P};
        const size_t cs = int3c2e_sph(nullptr, nullptr, shls, atm, natm, bas, nb, env, o3, nullptr);
        if (cache.size() < cs + 16) cache.resize(cs + 16);
        if (!int3c2e_sph(buf.data(), nullptr, shls, atm, natm, bas, nb, env, o3, cache.data())) continue;
        for (int p = 0; p < xs[P].nao; ++p)
          for (int j = 0; j < nj; ++j)
            for (int i = 0; i < ni; ++i)
              if (sh[I].ao0 + i >= sh[J].ao0 + j) B_(xs[P].ao0 + p, pair(i, j)) = buf[i + ni * (j + static_cast<size_t>(nj) * p)];
      }
    }
    // L^-1 on the columns, a block per task: small triangles, the rest in
    // matrix products.
    constexpr int kBlock = 96, kTri = 48;
    Mat below;
#pragma omp for schedule(dynamic, 1)
    for (Index c = 0; c < nc; c += kBlock) {
      const int w = static_cast<int>(std::min<Index>(kBlock, nc - c));
      for (int r = 0; r < naux_; r += kTri) {
        const int h = std::min(kTri, naux_ - r);
        auto blk = B_.block(r, c, h, w);
        if (r) {
          below.resize(h, w);
          gemm(true, h, w, r, Lt.data() + static_cast<Index>(r) * naux_, naux_, B_.col(c).data(), naux_, below.data(), h);
          blk -= below;
        }
        L_.block(r, r, h, h).triangularView<Eigen::Lower>().solveInPlace(blk);
      }
    }
  }
  CINTdel_optimizer(&o2);
  CINTdel_optimizer(&o3);
}

template <class Real>
MatOf<Real> DfStore::half_transform(const double* C, int m) const {
  MatOf<Real> X(static_cast<Index>(naux_) * m, n_);
  constexpr int kRows = 128;  // of B at a time: they stay in the cache
#pragma omp parallel
  {
    MatOf<Real> Bm(kRows, n_), Cm(n_, m);
#pragma omp for schedule(dynamic, 1)
    for (int a = 0; a < n_; ++a) {
      const auto& with = partners_[a];
      const int k = static_cast<int>(with.size());
      for (int i = 0; i < m; ++i)
        for (int b = 0; b < k; ++b) Cm(b, i) = static_cast<Real>(C[with[b].first + static_cast<Index>(n_) * i]);
      for (int r = 0; r < naux_; r += kRows) {
        const int h = std::min(kRows, naux_ - r);
        for (int b = 0; b < k; ++b) Bm.col(b).head(h) = B_.col(with[b].second).segment(r, h).template cast<Real>();
        gemm(false, h, m, k, Bm.data(), kRows, Cm.data(), n_, X.col(a).data() + r, naux_);
      }
    }
  }
  return X;
}
template Mat DfStore::half_transform(const double* C, int m) const;
template MatF DfStore::half_transform(const double* C, int m) const;

DfCard* DfStore::card() const {
  if (!asked_card_) card_ = DfCard::start(B_, partners_);
  asked_card_ = true;
  return card_.get();
}

void DfStore::drop_card(const std::string& why) const {
  std::cerr << "the processor goes on alone: " << why << "\n";
  card_.reset();
}

namespace {
// D = C C^T by Cholesky's method with pivots: as many columns as electrons,
// at a fraction of the cost of the eigenvectors.  Empty when D has negative
// parts.
Mat factor(const Mat& D) {
  const int n = static_cast<int>(D.rows());
  Vec d = D.diagonal();
  Mat C(n, n);
  int k = 0;
  for (; k < n; ++k) {
    Index p;
    if (d.maxCoeff(&p) < 1e-14) break;
    Vec c = D.col(p);
    if (k) c.noalias() -= C.leftCols(k) * C.row(p).head(k).transpose();
    c /= std::sqrt(d(p));
    C.col(k) = c;
    d.array() -= c.array().square();
    d(p) = 0;
  }
  if (d.size() && d.minCoeff() < -1e-12) return Mat();
  C.conservativeResize(n, k);
  if ((D - C * C.transpose()).cwiseAbs().maxCoeff() > 1e-12) return Mat();
  return C;
}
}  // namespace

void DfStore::jk(const std::vector<Mat>& D, std::vector<Mat>& J, std::vector<Mat>& K, bool want_k) const {
  build_jk<double>(D, J, K, want_k);
}

void DfStore::jk_rough(const std::vector<Mat>& D, std::vector<Mat>& J, std::vector<Mat>& K, bool want_k) const {
  build_jk<float>(D, J, K, want_k);
}

// Real: of the exchange; the Coulomb part costs little and is always double.
template <class Real>
void DfStore::build_jk(const std::vector<Mat>& D, std::vector<Mat>& J, std::vector<Mat>& K, bool want_k) const {
  Timed tm("J/K from fitted 3c");
  const int nd = static_cast<int>(D.size());
  const Index np = B_.cols();
  J.assign(nd, Mat::Zero(n_, n_));
  K.assign(want_k ? nd : 0, Mat::Zero(n_, n_));
  // Coulomb: g_P = sum_ij B_P,ij D_ij, J_ij = sum_P g_P B_P,ij
  Mat d(np, nd), g = Mat::Zero(naux_, nd), j(np, nd);
  for (int k = 0; k < nd; ++k)
    for (Index p = 0; p < np; ++p) {
      const int a = pairs_[p].first, b = pairs_[p].second;
      d(p, k) = (a == b ? 1.0 : 2.0) * D[k](a, b);
    }
  constexpr Index kBlock = 512;
#pragma omp parallel
  {
    Mat gt = Mat::Zero(naux_, nd);
#pragma omp for schedule(static)
    for (Index c = 0; c < np; c += kBlock) {
      const Index m = std::min(kBlock, np - c);
      gt.noalias() += B_.middleCols(c, m) * d.middleRows(c, m);
    }
#pragma omp critical
    g += gt;
#pragma omp barrier
#pragma omp for schedule(static)
    for (Index c = 0; c < np; c += kBlock) {
      const Index m = std::min(kBlock, np - c);
      j.middleRows(c, m).noalias() = B_.middleCols(c, m).transpose() * g;
    }
  }
  for (int k = 0; k < nd; ++k)
    for (Index p = 0; p < np; ++p) {
      const int a = pairs_[p].first, b = pairs_[p].second;
      J[k](a, b) = J[k](b, a) = j(p, k);
    }
  if (!want_k) return;

  // Exchange: with D = sum_i s_i c_i c_i^T, X_P,i,m = sum_n B_P,mn c_n,i and
  // K_mn = sum_P,i s_i X_P,i,m X_P,i,n.  Eigenvectors of D serve for any
  // symmetric density, its Cholesky factor where it has no negative part; a converged one has as many as there are electrons.
  for (int k = 0; k < nd; ++k) {
    Mat C = factor(D[k]);
    int npos = static_cast<int>(C.cols());
    if (!C.size()) {
      Eigen::SelfAdjointEigenSolver<Mat> es(D[k]);
      std::vector<int> keep;
      // positive ones first, so that the two signs are two contiguous blocks
      for (int i = 0; i < n_; ++i) if (es.eigenvalues()(i) > 1e-14) keep.push_back(i);
      npos = static_cast<int>(keep.size());
      for (int i = 0; i < n_; ++i) if (es.eigenvalues()(i) < -1e-14) keep.push_back(i);
      C.resize(n_, static_cast<Index>(keep.size()));
      for (size_t i = 0; i < keep.size(); ++i)
        C.col(i) = std::sqrt(std::fabs(es.eigenvalues()(keep[i]))) * es.eigenvectors().col(keep[i]);
    }
    const int no = static_cast<int>(C.cols());
    if constexpr (std::is_same_v<Real, float>)
      if (DfCard* c = card()) {
        try {
          const int most = std::max(1, static_cast<int>(2.56e8 / (4.0 * naux_ * n_)));
          for (int i0 = 0; i0 < no;) {
            const bool pos = i0 < npos;
            const int m = std::min(most, (pos ? npos : no) - i0);
            c->exchange(C.col(i0).data(), m, pos ? 1.0 : -1.0, K[k]);
            i0 += m;
          }
          continue;
        } catch (const std::exception& e) {
          drop_card(e.what());
          K[k].setZero();
        }
      }
    // Occupied orbitals in sets that keep X below 256 MB.
    const int set = std::max(1, static_cast<int>(2.56e8 / (sizeof(Real) * 1.0 * naux_ * n_)));
    for (int i0 = 0; i0 < no;) {
      const bool pos = i0 < npos;
      const int m = std::min(set, (pos ? npos : no) - i0);
      const MatOf<Real> X = half_transform<Real>(C.col(i0).data(), m);
#pragma omp parallel
      {
        Mat Kt = Mat::Zero(n_, n_);
        MatOf<Real> S(n_, n_);
        constexpr Index kRows = 256;
        constexpr int kCols = 96;  // the blocks on and below the diagonal
#pragma omp for schedule(dynamic, 1)
        for (Index r = 0; r < X.rows(); r += kRows) {
          const int h = static_cast<int>(std::min(kRows, X.rows() - r));
          const int ld = static_cast<int>(X.rows());
          for (int c = 0; c < n_; c += kCols) {
            const int w = std::min(kCols, n_ - c), t = n_ - c;
            gemm(true, t, w, h, X.col(c).data() + r, ld, X.col(c).data() + r, ld, S.data(), n_);
            Kt.block(c, c, t, w) += S.topLeftCorner(t, w).template cast<double>();
          }
        }
        Kt.triangularView<Eigen::StrictlyUpper>() = Kt.transpose();
#pragma omp critical
        if (pos) K[k] += Kt;
        else K[k] -= Kt;
      }
      i0 += m;
    }
  }
}

// What the derivatives need of a density: the fitting coefficients.
struct DfStore::Fit {
  Vec c;                 // V^-1 (P|D)
  Mat G;                 // c c^T - exx sum c_ij c_ij^T
  std::vector<Mat> cij;  // per set: V^-1 (P|ij), (naux nocc) x nocc
  std::vector<Mat> E;    // per set: E(P,i; n) = sum_j c_P,ij C_nj
};

DfStore::Fit DfStore::fit_density(const std::vector<Mat>& C, const Mat& Dt, double exx) const {
  const auto Lt = L_.triangularView<Eigen::Lower>().transpose();
  const double spins = C.size() == 1 ? 2.0 : 1.0;
  Fit f;
  Vec& c = f.c;
  c = Vec::Zero(naux_);
  {
    for (size_t p = 0; p < pairs_.size(); ++p) {
      const int a = pairs_[p].first, e = pairs_[p].second;
      c.noalias() += (a == e ? 1.0 : 2.0) * Dt(a, e) * B_.col(p);
    }
    c = Lt.solve(c).eval();
  }
  Mat& G = f.G;
  G = c * c.transpose();
  if (exx != 0.0)
    for (const Mat& Cs : C) {
      const int no = static_cast<int>(Cs.cols());
      Mat T(static_cast<Index>(naux_) * no, no);
      {
        const Mat X = half_transform<double>(Cs.data(), no);
#pragma omp parallel for schedule(dynamic, 1)
        for (int i = 0; i < no; ++i) {
          gemm(false, naux_, no, n_, X.data() + static_cast<Index>(i) * naux_, static_cast<int>(X.rows()), Cs.data(), n_,
               T.data() + static_cast<Index>(i) * naux_, static_cast<int>(T.rows()));
        }
      }
#pragma omp parallel for schedule(dynamic, 1)
      for (int j = 0; j < no; ++j) {
        Eigen::Map<Mat> t(T.col(j).data(), naux_, no);
        t = Lt.solve(t).eval();
      }
#pragma omp parallel
      {
        Mat Gt = Mat::Zero(naux_, naux_);
#pragma omp for schedule(dynamic, 1)
        for (int j = 0; j < no; ++j) {
          Eigen::Map<const Mat> t(T.col(j).data(), naux_, no);
          Gt.selfadjointView<Eigen::Lower>().rankUpdate(t);
        }
#pragma omp critical
        G -= spins * exx * Mat(Gt.selfadjointView<Eigen::Lower>());
      }
      Mat Es(T.rows(), n_);
      const Mat Ct = Cs.transpose();
#pragma omp parallel for schedule(dynamic, 1)
      for (int i = 0; i < no; ++i)
        gemm(false, naux_, n_, no, T.data() + static_cast<Index>(i) * naux_, static_cast<int>(T.rows()), Ct.data(), no,
             Es.data() + static_cast<Index>(i) * naux_, static_cast<int>(Es.rows()));
      f.E.push_back(std::move(Es));
      f.cij.push_back(std::move(T));
    }

  return f;
}

// E = 1/2 (D|P) V^-1 (Q|D) - exx/2 sum_s sum_ij (ij|P) V^-1 (Q|ij), V = (P|Q).
// With c = V^-1 (P|D), c_ij = V^-1 (P|ij) and
//   Gamma_P,mn = c_P D_mn - exx sum_s sum_ij C_mi c_P,ij C_nj,
//   G_PQ = c_P c_Q - exx sum_s sum_ij c_P,ij c_Q,ij,
// dE = sum Gamma_P,mn (P|mn)^x - 1/2 sum G_PQ (P|Q)^x.
void DfStore::gradient(Basis& b, const std::vector<Mat>& C, const Mat& Dt, double exx, std::vector<double>& grad) const {
  Timed tm("fitted gradient");
  JointBasis jb(b);
  const auto &sh = b.shells(), &xs = jb.aux->shells();
  const int ns = jb.ns, nx = jb.nx, nb = ns + nx, natm = b.natm();
  int *atm = b.atm().data(), *bas = jb.bas.data();
  double* env = jb.env.data();
  const double spins = C.size() == 1 ? 2.0 : 1.0;
  const Fit f = fit_density(C, Dt, exx);
  const Vec& c = f.c;
  const Mat& G = f.G;
  const std::vector<Mat>& E = f.E;
  const std::vector<double> Q = schwarz_bounds(b, false), Qd = schwarz_bounds(b, true);
  int maxn = 0, maxx = 0;
  for (const Shell& s : sh) maxn = std::max(maxn, s.nao);
  for (const Shell& s : xs) maxx = std::max(maxx, s.nao);
  CINTOpt *o2 = nullptr, *o3 = nullptr;
  int2c2e_ip1_optimizer(&o2, atm, natm, bas, nb, env);
  int3c2e_ip1_optimizer(&o3, atm, natm, bas, nb, env);
#pragma omp parallel
  {
    std::vector<double> gt(3 * natm, 0.0), cache, buf(3 * static_cast<size_t>(std::max(maxn, maxx)) * std::max(maxn, maxx) * maxx);
    auto run = [&](CINTIntegralFunction* f, int* shls, CINTOpt* o) {
      const size_t cs = f(nullptr, nullptr, shls, atm, natm, bas, nb, env, o, nullptr);
      if (cache.size() < cs + 16) cache.resize(cs + 16);
      return f(buf.data(), nullptr, shls, atm, natm, bas, nb, env, o, cache.data()) != 0;
    };
#pragma omp for schedule(dynamic, 1)
    for (int P = 0; P < nx; ++P)
      for (int R = 0; R < nx; ++R) {
        if (xs[P].atom == xs[R].atom) continue;
        int shls[2] = {ns + P, ns + R};
        if (!run(int2c2e_ip1_sph, shls, o2)) continue;
        const int np = xs[P].nao, nr = xs[R].nao;
        for (int x = 0; x < 3; ++x) {
          double v = 0;
          for (int r = 0; r < nr; ++r)
            for (int p = 0; p < np; ++p) v += G(xs[P].ao0 + p, xs[R].ao0 + r) * buf[(x * nr + r) * np + p];
          gt[3 * xs[P].atom + x] += v;
        }
      }
    Mat Gam, Z;
#pragma omp for schedule(dynamic, 1)
    for (int IJ = 0; IJ < ns * ns; ++IJ) {
      const int I = IJ / ns, J = IJ % ns, ni = sh[I].nao, nj = sh[J].nao;
      if (std::max(Qd[IJ], Q[IJ]) < kSchwarzThreshold) continue;
      Gam.resize(naux_, ni * nj);  // column j * ni + i
      for (int j = 0; j < nj; ++j)
        for (int i = 0; i < ni; ++i) Gam.col(j * ni + i) = Dt(sh[I].ao0 + i, sh[J].ao0 + j) * c;
      for (size_t s = 0; s < E.size(); ++s) {
        const int no = static_cast<int>(C[s].cols());
        const Mat Ci = C[s].middleRows(sh[I].ao0, ni).transpose();
        Z.resize(naux_, ni);
        for (int j = 0; j < nj; ++j) {
          gemm(false, naux_, ni, no, E[s].col(sh[J].ao0 + j).data(), naux_, Ci.data(), no, Z.data(), naux_);
          Gam.middleCols(j * ni, ni) -= spins * exx * Z;
        }
      }
      for (int P = 0; P < nx; ++P) {
        if (xs[P].atom == sh[I].atom && xs[P].atom == sh[J].atom) continue;
        int shls[3] = {I, J, ns + P};
        if (!run(int3c2e_ip1_sph, shls, o3)) continue;
        const int np = xs[P].nao, nij = ni * nj;
        for (int x = 0; x < 3; ++x) {
          double v = 0;
          for (int p = 0; p < np; ++p)
            for (int ij = 0; ij < nij; ++ij) v += Gam(xs[P].ao0 + p, ij) * buf[(static_cast<size_t>(x) * np + p) * nij + ij];
          // both functions of the pair by symmetry; the fitting function takes
          // the opposite sum (translation invariance)
          gt[3 * sh[I].atom + x] -= 2 * v;
          gt[3 * xs[P].atom + x] += 2 * v;
        }
      }
    }
#pragma omp critical
    for (int k = 0; k < 3 * natm; ++k) grad[k] += gt[k];
  }
  CINTdel_optimizer(&o2);
  CINTdel_optimizer(&o3);
}

// Second derivatives at fixed orbitals, in the notation of gradient(), A =
// (P|mn), a = A D, b_ij = A c_i c_j:
//   d2E = sum Gamma_P,mn (P|mn)^xy - 1/2 sum G_PQ (P|Q)^xy + Y_x.Y_y
//         - exx sum_s sum_ij Y_x,ij.Y_y,ij,
//   Y_x = L^-1 (a^x - V^x c),  Y_x,ij = L^-1 (b_ij^x - V^x c_ij),
// and with t = V^-1 A C (one index transformed)
//   J^x = A^x c + B^T Y_x,   K^x = [A^x C t^T] + transpose - t V^x t^T.
void DfStore::hessian(Basis& b, const std::vector<Mat>& C, const Mat& Dt, double exx, Mat& H,
                      std::vector<std::vector<Mat>>& Fx) const {
  Timed tm("fitted hessian+Fock derivs");
  JointBasis jb(b);
  const auto &sh = b.shells(), &xs = jb.aux->shells();
  const int ns = jb.ns, nx = jb.nx, nb = ns + nx, natm = b.natm(), NP = 3 * natm;
  int *atm = b.atm().data(), *bas = jb.bas.data();
  double* env = jb.env.data();
  const int nset = static_cast<int>(C.size());
  const double spins = nset == 1 ? 2.0 : 1.0;
  const Fit f = fit_density(C, Dt, exx);
  const Vec& c = f.c;

  // functions of each atom: orbital m0..m1, fitting p0..p1
  std::vector<int> m0(natm, n_), m1(natm, 0), p0(natm, naux_), p1(natm, 0), patom(naux_);
  for (const Shell& s : sh) { m0[s.atom] = std::min(m0[s.atom], s.ao0); m1[s.atom] = std::max(m1[s.atom], s.ao0 + s.nao); }
  for (const Shell& s : xs) {
    p0[s.atom] = std::min(p0[s.atom], s.ao0);
    p1[s.atom] = std::max(p1[s.atom], s.ao0 + s.nao);
    for (int k = 0; k < s.nao; ++k) patom[s.ao0 + k] = s.atom;
  }
  int maxn = 0, maxx = 0;
  for (const Shell& s : sh) maxn = std::max(maxn, s.nao);
  for (const Shell& s : xs) maxx = std::max(maxx, s.nao);
  const std::vector<double> Q = schwarz_bounds(b, false), Qd = schwarz_bounds(b, true);
  CINTOpt *o1 = nullptr, *o2 = nullptr, *o3 = nullptr, *o4 = nullptr, *o5 = nullptr;
  int3c2e_ip1_optimizer(&o1, atm, natm, bas, nb, env);
  int3c2e_ipip1_optimizer(&o2, atm, natm, bas, nb, env);
  int3c2e_ipvip1_optimizer(&o3, atm, natm, bas, nb, env);
  int2c2e_ip1_optimizer(&o4, atm, natm, bas, nb, env);
  int2c2e_ipip1_optimizer(&o5, atm, natm, bas, nb, env);
  // One integral block; false when it is zero.
  auto run = [&](CINTIntegralFunction* fn, int* shls, CINTOpt* o, std::vector<double>& buf, std::vector<double>& cache) {
    const size_t cs = fn(nullptr, nullptr, shls, atm, natm, bas, nb, env, o, nullptr);
    if (cache.size() < cs + 16) cache.resize(cs + 16);
    return fn(buf.data(), nullptr, shls, atm, natm, bas, nb, env, o, cache.data()) != 0;
  };

  // ---- (P|Q): S_c(P,Q) = -(grad_c P|Q), the derivative with P's atom; zero on
  // one centre.  Second derivatives: moving Q is minus moving P. ----
  Mat S[3];
  for (Mat& m : S) m = Mat::Zero(naux_, naux_);
#pragma omp parallel
  {
    Mat h = Mat::Zero(NP, NP);
    std::vector<double> buf(9 * static_cast<size_t>(maxx) * maxx), cache;
#pragma omp for schedule(dynamic, 1)
    for (int P = 0; P < nx; ++P)
      for (int R = 0; R < nx; ++R) {
        const int aP = xs[P].atom, aR = xs[R].atom, np = xs[P].nao, nr = xs[R].nao;
        if (aP == aR) continue;
        int shls[2] = {ns + P, ns + R};
        if (run(int2c2e_ip1_sph, shls, o4, buf, cache))
          for (int x = 0; x < 3; ++x)
            for (int r = 0; r < nr; ++r)
              for (int p = 0; p < np; ++p) S[x](xs[P].ao0 + p, xs[R].ao0 + r) = -buf[(x * nr + r) * np + p];
        if (run(int2c2e_ipip1_sph, shls, o5, buf, cache))
          for (int x = 0; x < 3; ++x)
            for (int y = 0; y < 3; ++y) {
              double v = 0;
              for (int r = 0; r < nr; ++r)
                for (int p = 0; p < np; ++p) v += f.G(xs[P].ao0 + p, xs[R].ao0 + r) * buf[((3 * x + y) * nr + r) * np + p];
              h(3 * aP + x, 3 * aP + y) -= v;
              h(3 * aP + x, 3 * aR + y) += v;
            }
      }
#pragma omp critical
    H += h;
  }

  // t(P,i; m) = V^-1 A C
  std::vector<Mat> t;
  if (exx != 0.0)
    for (const Mat& Cs : C) {
      Mat X = half_transform<double>(Cs.data(), static_cast<int>(Cs.cols()));
#pragma omp parallel for schedule(dynamic, 1)
      for (int m = 0; m < n_; ++m) {
        Eigen::Map<Mat> xm(X.col(m).data(), naux_, Cs.cols());
        L_.triangularView<Eigen::Lower>().transpose().solveInPlace(xm);
      }
      t.push_back(std::move(X));
    }

  // ---- three-centre integrals.  With T_c(P; m l) = -(grad_c m l|P), A^x is T
  // on the rows of the atom's functions, the same for l, and minus both for P. ----
  std::vector<Mat> Jx(NP, Mat::Zero(n_, n_));
  std::vector<std::vector<Mat>> Kx(exx != 0.0 ? nset : 0, std::vector<Mat>(NP, Mat::Zero(n_, n_)));  // half of K^x
  std::vector<std::array<Mat, 3>> Th(exx != 0.0 ? nset : 0);  // sum_l T_c(P; m l) C_lj as (P,j; m)
  for (int s = 0; s < static_cast<int>(Th.size()); ++s)
    for (Mat& m : Th[s]) m = Mat::Zero(static_cast<Index>(naux_) * C[s].cols(), n_);
  Mat rhs = Mat::Zero(naux_, NP);  // a^x - V^x c
#pragma omp parallel
  {
    std::vector<double> buf(9 * static_cast<size_t>(maxn) * maxn * maxx), buf2(buf.size()), cache;
    std::vector<Mat> jt(NP, Mat::Zero(n_, n_));
    std::vector<std::vector<Mat>> kt(Kx.size(), std::vector<Mat>(NP, Mat::Zero(n_, n_)));
    Mat rt = Mat::Zero(naux_, NP), h = Mat::Zero(NP, NP), T1[3], T2[3], g, GJ, M, U, Gam, Z;
    // T_c for a shell pair, derivative on `d`, other function `o`: rows
    // (index in J) + nj p so that the functions of one atom are contiguous.
    auto derivs = [&](int d, int o, bool d_is_J, Mat* T, int ni, int nj) {
      for (int x = 0; x < 3; ++x) T[x] = Mat::Zero(static_cast<Index>(nj) * naux_, ni);
      if (std::max(Qd[static_cast<size_t>(d) * ns + o], Q[static_cast<size_t>(d) * ns + o]) < kSchwarzThreshold) return false;
      const int nd = sh[d].nao, no = sh[o].nao;
      for (int P = 0; P < nx; ++P) {
        int shls[3] = {d, o, ns + P};
        if (!run(int3c2e_ip1_sph, shls, o1, buf, cache)) continue;
        const int np = xs[P].nao;
        for (int x = 0; x < 3; ++x)
          for (int p = 0; p < np; ++p)
            for (int q = 0; q < no; ++q)
              for (int e = 0; e < nd; ++e) {
                const double v = -buf[e + nd * (q + static_cast<size_t>(no) * (p + static_cast<size_t>(np) * x))];
                const Index row = nj * static_cast<Index>(xs[P].ao0 + p);
                if (d_is_J) T[x](row + e, q) = v;
                else T[x](row + q, e) = v;
              }
      }
      return true;
    };
#pragma omp for schedule(dynamic, 1)
    for (int J = 0; J < ns; ++J) {
      const int nj = sh[J].nao, j0 = sh[J].ao0, aJ = sh[J].atom;
      const int rows = nj * naux_;
      // g_s(l + nj P; n) = sum_i C_li t(P,i; n), l in J
      std::vector<Mat> gs;
      for (size_t s = 0; s < t.size(); ++s) {
        const int no = static_cast<int>(C[s].cols());
        const Mat CJ = C[s].middleRows(j0, nj).transpose();
        g.resize(naux_, nj);
        GJ.resize(rows, n_);
        for (int n = 0; n < n_; ++n) {
          gemm(false, naux_, nj, no, t[s].col(n).data(), naux_, CJ.data(), no, g.data(), naux_);
          double* o = GJ.col(n).data();
          for (int l = 0; l < nj; ++l)
            for (int p = 0; p < naux_; ++p) o[l + static_cast<Index>(nj) * p] = g(p, l);
        }
        gs.push_back(GJ);
      }
      for (int I = 0; I < ns; ++I) {
        const int ni = sh[I].nao, i0 = sh[I].ao0, aI = sh[I].atom;
        const bool k1 = derivs(I, J, false, T1, ni, nj), k2 = derivs(J, I, true, T2, ni, nj);
        if (!k1 && !k2) continue;
        for (int x = 0; x < 3; ++x) {
          // Coulomb: A^x c, and a^x
          for (int i = 0; i < ni; ++i)
            for (int l = 0; l < nj; ++l) {
              double whole = 0;
              const double d2 = 2.0 * Dt(i0 + i, j0 + l);
              for (int A = 0; A < natm; ++A) {
                double part = 0;
                for (int p = p0[A]; p < p1[A]; ++p) {
                  const Index r = l + static_cast<Index>(nj) * p;
                  whole += c(p) * T1[x](r, i);
                  part += c(p) * (T1[x](r, i) + T2[x](r, i));
                  rt(p, 3 * aI + x) += d2 * T1[x](r, i);
                  rt(p, 3 * A + x) -= d2 * T1[x](r, i);
                }
                jt[3 * A + x](i0 + i, j0 + l) -= part;
              }
              jt[3 * aI + x](i0 + i, j0 + l) += whole;
              jt[3 * aI + x](j0 + l, i0 + i) += whole;
            }
          // Exchange: sum_P,l A^x(P; m l) g(l P; n) for m in I
          for (size_t s = 0; s < gs.size(); ++s) {
            M.resize(ni, n_);
            if (k1) {
              gemm(true, ni, n_, rows, T1[x].data(), rows, gs[s].data(), rows, M.data(), ni);
              kt[s][3 * aI + x].middleRows(i0, ni) += M;
            }
            if (k2) {
              gemm(true, ni, n_, rows, T2[x].data(), rows, gs[s].data(), rows, M.data(), ni);
              kt[s][3 * aJ + x].middleRows(i0, ni) += M;
            }
            U = T1[x] + T2[x];
            for (int A = 0; A < natm; ++A) {
              if (p1[A] <= p0[A]) continue;
              const Index r0 = static_cast<Index>(nj) * p0[A];
              gemm(true, ni, n_, nj * (p1[A] - p0[A]), U.data() + r0, rows, gs[s].data() + r0, rows, M.data(), ni);
              kt[s][3 * A + x].middleRows(i0, ni) -= M;
            }
          }
        }
      }
    }
    // ---- sum_l T(P; m l) C_lj, and the second-derivative integrals ----
#pragma omp for schedule(dynamic, 1)
    for (int I = 0; I < ns; ++I) {
      const int ni = sh[I].nao, i0 = sh[I].ao0, aI = sh[I].atom;
      std::vector<Mat> Tf(3 * ni, Mat::Zero(naux_, n_));  // (P, l) for each x and m
      for (int J = 0; J < ns; ++J) {
        const int nj = sh[J].nao, j0 = sh[J].ao0, aJ = sh[J].atom;
        if (std::max(Qd[static_cast<size_t>(I) * ns + J], Q[static_cast<size_t>(I) * ns + J]) < kSchwarzThreshold) continue;
        // Gamma of this pair, column l ni + m
        Gam.resize(naux_, ni * nj);
        for (int l = 0; l < nj; ++l)
          for (int i = 0; i < ni; ++i) Gam.col(l * ni + i) = Dt(i0 + i, j0 + l) * c;
        for (size_t s = 0; s < f.E.size(); ++s) {
          const int no = static_cast<int>(C[s].cols());
          const Mat Ci = C[s].middleRows(i0, ni).transpose();
          Z.resize(naux_, ni);
          for (int l = 0; l < nj; ++l) {
            gemm(false, naux_, ni, no, f.E[s].col(j0 + l).data(), naux_, Ci.data(), no, Z.data(), naux_);
            Gam.middleCols(l * ni, ni) -= spins * exx * Z;
          }
        }
        const int nij = ni * nj;
        for (int P = 0; P < nx; ++P) {
          int shls[3] = {I, J, ns + P};
          const int np = xs[P].nao, aP = xs[P].atom;
          if (!Th.empty() && run(int3c2e_ip1_sph, shls, o1, buf, cache))
            for (int x = 0; x < 3; ++x)
              for (int p = 0; p < np; ++p)
                for (int l = 0; l < nj; ++l)
                  for (int i = 0; i < ni; ++i)
                    Tf[3 * i + x](xs[P].ao0 + p, j0 + l) = -buf[i + ni * (l + static_cast<size_t>(nj) * (p + static_cast<size_t>(np) * x))];
          if (aP == aI && aP == aJ) continue;
          const bool k2 = run(int3c2e_ipip1_sph, shls, o2, buf, cache), k3 = run(int3c2e_ipvip1_sph, shls, o3, buf2, cache);
          if (!k2 && !k3) continue;
          for (int q = 0; q < 9; ++q) {
            double vii = 0, vij = 0;
            for (int p = 0; p < np; ++p) {
              const size_t o = (static_cast<size_t>(q) * np + p) * nij;
              for (int ij = 0; ij < nij; ++ij) {
                const double w = Gam(xs[P].ao0 + p, ij);
                if (k2) vii += w * buf[o + ij];
                if (k3) vij += w * buf2[o + ij];
              }
            }
            const int x = q / 3, y = q % 3;
            vii *= 2;
            vij *= 2;
            h(3 * aI + x, 3 * aI + y) += vii;
            h(3 * aI + x, 3 * aJ + y) += vij;
            h(3 * aI + x, 3 * aP + y) -= vii + vij;
            h(3 * aP + y, 3 * aI + x) -= vii + vij;
            h(3 * aP + x, 3 * aP + y) += vii + vij;
          }
        }
      }
      for (size_t s = 0; s < Th.size(); ++s)
        for (int i = 0; i < ni; ++i)
          for (int x = 0; x < 3; ++x)
            gemm(false, naux_, static_cast<int>(C[s].cols()), n_, Tf[3 * i + x].data(), naux_, C[s].data(), n_,
                 Th[s][x].col(i0 + i).data(), naux_);
    }
#pragma omp critical
    {
      H += h;
      rhs += rt;
      for (int k = 0; k < NP; ++k) {
        Jx[k] += jt[k];
        for (size_t s = 0; s < Kx.size(); ++s) Kx[s][k] += kt[s][k];
      }
    }
  }
  CINTdel_optimizer(&o1);
  CINTdel_optimizer(&o2);
  CINTdel_optimizer(&o3);
  CINTdel_optimizer(&o4);
  CINTdel_optimizer(&o5);

  // ---- Coulomb: V^x c, Y_x, and B^T Y_x ----
  for (int x = 0; x < 3; ++x) {
    const Vec Sc = S[x] * c;
    for (int A = 0; A < natm; ++A) {
      const int np = p1[A] - p0[A];
      if (np <= 0) continue;
      rhs.col(3 * A + x).segment(p0[A], np) -= Sc.segment(p0[A], np);
      rhs.col(3 * A + x).noalias() -= S[x].middleRows(p0[A], np).transpose() * c.segment(p0[A], np);
    }
  }
  const Mat Y = L_.triangularView<Eigen::Lower>().solve(rhs);
  H.noalias() += Y.transpose() * Y;
#pragma omp parallel for schedule(static)
  for (Index p = 0; p < B_.cols(); ++p) {
    const int a = pairs_[p].first, e = pairs_[p].second;
    for (int k = 0; k < NP; ++k) {
      const double v = B_.col(p).dot(Y.col(k));
      Jx[k](a, e) += v;
      if (e != a) Jx[k](e, a) += v;
    }
  }

  // ---- exchange: - t V^x t^T, and the pair terms ----
  const Mat Li = L_.triangularView<Eigen::Lower>().solve(Mat::Identity(naux_, naux_));
  for (size_t s = 0; s < t.size(); ++s) {
    const int no = static_cast<int>(C[s].cols());
    for (int x = 0; x < 3; ++x) {
      Mat St(t[s].rows(), n_);
#pragma omp parallel
      {
        Mat M(n_, n_);
#pragma omp for schedule(dynamic, 1)
        for (int n = 0; n < n_; ++n)
          gemm(false, naux_, no, naux_, S[x].data(), naux_, t[s].col(n).data(), naux_, St.col(n).data(), naux_);
#pragma omp for schedule(dynamic, 1)
        for (int A = 0; A < natm; ++A) {
          const int np = p1[A] - p0[A], ld = static_cast<int>(t[s].rows());
          for (int i = 0; i < no && np > 0; ++i) {
            const Index o = p0[A] + static_cast<Index>(naux_) * i;
            gemm(true, n_, n_, np, t[s].data() + o, ld, St.data() + o, ld, M.data(), n_);
            Kx[s][3 * A + x] -= M;  // its transpose comes with that of the rest
          }
        }
      }
    }
    Mat acc = Mat::Zero(NP, NP);
#pragma omp parallel
    {
      Mat at = Mat::Zero(NP, NP), R(static_cast<Index>(naux_) * no, NP), Yp(R.rows(), NP), W(naux_, no), ci(naux_, no), YY(NP, NP);
#pragma omp for schedule(dynamic, 1)
      for (int i = 0; i < no; ++i) {
        R.setZero();
        for (int x = 0; x < 3; ++x) {
          Vec all = Vec::Zero(R.rows());
          for (int A = 0; A < natm; ++A) {
            const int nm = m1[A] - m0[A];
            if (nm <= 0) continue;
            // derivative on the first function of the pair (i, j), then on the second
            auto r = R.col(3 * A + x);
            r.noalias() = Th[s][x].middleCols(m0[A], nm) * C[s].col(i).segment(m0[A], nm);
            const Mat CA = C[s].middleRows(m0[A], nm);
            gemm(false, naux_, no, nm, Th[s][x].data() + static_cast<Index>(naux_) * i + static_cast<Index>(Th[s][x].rows()) * m0[A],
                 static_cast<int>(Th[s][x].rows()), CA.data(), nm, W.data(), naux_);
            r += Eigen::Map<const Vec>(W.data(), W.size());
            all += r;
          }
          for (int j = 0; j < no; ++j)
            for (int p = 0; p < naux_; ++p) R(p + static_cast<Index>(naux_) * j, 3 * patom[p] + x) -= all(p + static_cast<Index>(naux_) * j);
          // V^x c_ij
          ci = Eigen::Map<const Mat>(f.cij[s].col(i).data(), naux_, no);
          gemm(false, naux_, no, naux_, S[x].data(), naux_, ci.data(), naux_, W.data(), naux_);
          for (int j = 0; j < no; ++j)
            for (int p = 0; p < naux_; ++p) R(p + static_cast<Index>(naux_) * j, 3 * patom[p] + x) -= W(p, j);
          for (int A = 0; A < natm; ++A) {
            const int np = p1[A] - p0[A];
            if (np <= 0) continue;
            gemm(true, naux_, no, np, S[x].data() + p0[A], naux_, ci.data() + p0[A], naux_, W.data(), naux_);
            R.col(3 * A + x) -= Eigen::Map<const Vec>(W.data(), W.size());
          }
        }
        gemm(false, naux_, no * NP, naux_, Li.data(), naux_, R.data(), naux_, Yp.data(), naux_);
        gemm(true, NP, NP, static_cast<int>(Yp.rows()), Yp.data(), static_cast<int>(Yp.rows()), Yp.data(), static_cast<int>(Yp.rows()),
             YY.data(), NP);
        at += YY;
      }
#pragma omp critical
      acc += at;
    }
    H -= spins * exx * acc;
  }
  for (int s = 0; s < nset; ++s)
    for (int k = 0; k < NP; ++k) {
      Fx[s][k] += Jx[k];
      if (exx != 0.0) Fx[s][k] -= exx * (Kx[s][k] + Kx[s][k].transpose());
    }
}

namespace {
// A^T B with many rows, shared out by rows and summed in double precision.
template <class Real>
Mat tall_tmul(const MatOf<Real>& A, const MatOf<Real>& B) {
  Mat out = Mat::Zero(A.cols(), B.cols());
#pragma omp parallel
  {
    Mat t = Mat::Zero(A.cols(), B.cols());
    MatOf<Real> s(A.cols(), B.cols());
    constexpr Index kRows = 1024;
#pragma omp for schedule(dynamic, 1)
    for (Index r = 0; r < A.rows(); r += kRows) {
      const int h = static_cast<int>(std::min(kRows, A.rows() - r));
      gemm(true, static_cast<int>(A.cols()), static_cast<int>(B.cols()), h, A.data() + r, static_cast<int>(A.rows()), B.data() + r,
           static_cast<int>(B.rows()), s.data(), static_cast<int>(A.cols()));
      t += s.template cast<double>();
    }
#pragma omp critical
    out += t;
  }
  return out;
}

// X (rows naux no, columns n) times C: (P,i; j).
template <class Real>
MatOf<Real> second_transform(const MatOf<Real>& X, const Mat& C, int naux) {
  const int no = static_cast<int>(X.rows() / naux), nj = static_cast<int>(C.cols());
  const MatOf<Real> c = C.template cast<Real>();
  MatOf<Real> b(X.rows(), nj);
#pragma omp parallel for schedule(dynamic, 1)
  for (int i = 0; i < no; ++i)
    gemm(false, naux, nj, static_cast<int>(c.rows()), X.data() + static_cast<Index>(naux) * i, static_cast<int>(X.rows()), c.data(),
         static_cast<int>(c.rows()), b.data() + static_cast<Index>(naux) * i, static_cast<int>(b.rows()));
  return b;
}
}  // namespace

DfResponse::DfResponse(const DfStore& s, std::vector<Mat> C, double exx) : s_(s), C_(std::move(C)), exx_(exx) { set(double_); }

template <class Real>
void DfResponse::set(Half<Real>& h) {
  for (const Mat& c : C_) {
    h.X.push_back(s_.half_transform<Real>(c.data(), static_cast<int>(c.cols())));
    h.b.push_back(second_transform<Real>(h.X.back(), c, s_.naux()));
  }
}

void DfResponse::single(bool on) {
  if (on == !single_.X.empty()) return;
  // One of the two at a time: they are the largest matrices here.
  if (on) {
    double_ = {};
    set(single_);
    if (DfCard* c = exx_ != 0.0 ? s_.card() : nullptr) {
      try {
        for (size_t s = 0; s < C_.size(); ++s) c->keep(static_cast<int>(s), C_[s]);
        on_card_ = true;
      } catch (const std::exception& e) { s_.drop_card(e.what()); }
    }
  }
  else { single_ = {}; on_card_ = false; set(double_); }
}

void DfResponse::apply(const std::vector<const Mat*>& W, double w, std::vector<Mat>& out) const {
  Timed tm("fitted J/K response");
  if (single_.X.empty()) apply(double_, W, w, out);
  else apply(single_, W, w, out);
}

// D = W C^T + C W^T: K C = X^T b_W + X_W^T b, with X = B C, X_W = B W and b, b_W
// their second index taken with C; the fitted charge is 2 sum_i b_W,ii.
template <class Real>
void DfResponse::apply(const Half<Real>& h, const std::vector<const Mat*>& W, double w, std::vector<Mat>& out) const {
  const int naux = s_.naux();
  out.assign(C_.size(), Mat());
  Vec g = Vec::Zero(naux);
  if (on_card_) {
    try {
      for (size_t s = 0; s < C_.size(); ++s) {
        s_.card()->respond(static_cast<int>(s), *W[s], 2.0 * w, g, out[s]);
        out[s] *= -exx_;
      }
    } catch (const std::exception& e) {
      s_.drop_card(e.what());
      on_card_ = false;
      g.setZero();
    }
  }
  for (size_t s = 0; s < C_.size() && !on_card_; ++s) {
    const int no = static_cast<int>(C_[s].cols());
    const MatOf<Real> XW = s_.half_transform<Real>(W[s]->data(), no);
    const MatOf<Real> bW = second_transform<Real>(XW, C_[s], naux);
    for (int i = 0; i < no; ++i) g += 2.0 * w * bW.col(i).segment(static_cast<Index>(naux) * i, naux).template cast<double>();
    if (exx_ != 0.0) out[s] = -exx_ * (tall_tmul<Real>(h.X[s], bW) + tall_tmul<Real>(XW, h.b[s]));
    else out[s] = Mat::Zero(C_[s].rows(), no);
  }
  const Eigen::Matrix<Real, Eigen::Dynamic, 1> gr = g.template cast<Real>();
  for (size_t s = 0; s < C_.size(); ++s)
#pragma omp parallel for schedule(static)
    for (int j = 0; j < static_cast<int>(C_[s].cols()); ++j)
      out[s].col(j) += (h.X[s].middleRows(static_cast<Index>(naux) * j, naux).transpose() * gr).template cast<double>();
}

}  // namespace qm
