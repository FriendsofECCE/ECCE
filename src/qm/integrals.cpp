#include "integrals.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#ifdef _OPENMP
#include <omp.h>
#endif

#include "cint_wrap.hpp"
#include "ecp.hpp"
#include "kernels.hpp"
#include "timing.hpp"

namespace qm {

namespace {
using Fn1 = CINTIntegralFunction;

Mat one_e(Basis& b, Fn1* f, int comp, int which, double* origin = nullptr) {
  const int n = b.nbf();
  const int ns = b.nshl();
  if (origin) for (int k = 0; k < 3; ++k) b.env()[PTR_COMMON_ORIG + k] = origin[k];
  std::vector<Mat> out(comp, Mat::Zero(n, n));
  const auto& sh = b.shells();
  std::vector<double> buf, cache;
  for (int I = 0; I < ns; ++I)
    for (int J = 0; J <= I; ++J) {
      int shls[2] = {I, J};
      int ni = sh[I].nao, nj = sh[J].nao;
      buf.assign(static_cast<size_t>(ni) * nj * comp, 0.0);
      size_t cs = f(nullptr, nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data(), nullptr, nullptr);
      cache.resize(cs + 16);
      f(buf.data(), nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data(), nullptr, cache.data());
      for (int c = 0; c < comp; ++c)
        for (int j = 0; j < nj; ++j)
          for (int i = 0; i < ni; ++i) {
            double v = buf[c * ni * nj + j * ni + i];
            out[c](sh[I].ao0 + i, sh[J].ao0 + j) = v;
            out[c](sh[J].ao0 + j, sh[I].ao0 + i) = v;
          }
    }
  (void)which;
  return out[0].size() && comp == 1 ? out[0] : Mat();
}
}  // namespace

OneElectron one_electron(Basis& b) {
  Timed tm("one-electron integrals");
  OneElectron r;
  const bool sp = b.spherical();
  r.S = one_e(b, sp ? int1e_ovlp_sph : int1e_ovlp_cart, 1, 0);
  r.T = one_e(b, sp ? int1e_kin_sph : int1e_kin_cart, 1, 0);
  r.V = one_e(b, sp ? int1e_nuc_sph : int1e_nuc_cart, 1, 0);
  if (!b.ecps().empty()) r.V += ecp_matrix(b);
  // dipole: three components in one call
  {
    const int n = b.nbf(), ns = b.nshl();
    double origin[3] = {0, 0, 0};
    for (int k = 0; k < 3; ++k) b.env()[PTR_COMMON_ORIG + k] = origin[k];
    for (auto& m : r.dip) m = Mat::Zero(n, n);
    Fn1* f = sp ? int1e_r_sph : int1e_r_cart;
    const auto& sh = b.shells();
    std::vector<double> buf, cache;
    for (int I = 0; I < ns; ++I)
      for (int J = 0; J <= I; ++J) {
        int shls[2] = {I, J};
        int ni = sh[I].nao, nj = sh[J].nao;
        buf.assign(static_cast<size_t>(ni) * nj * 3, 0.0);
        size_t cs = f(nullptr, nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data(), nullptr, nullptr);
        cache.resize(cs + 16);
        f(buf.data(), nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data(), nullptr, cache.data());
        for (int c = 0; c < 3; ++c)
          for (int j = 0; j < nj; ++j)
            for (int i = 0; i < ni; ++i) {
              double v = buf[c * ni * nj + j * ni + i];
              r.dip[c](sh[I].ao0 + i, sh[J].ao0 + j) = v;
              r.dip[c](sh[J].ao0 + j, sh[I].ao0 + i) = v;
            }
      }
  }
  return r;
}

AttenuatedCoulomb::AttenuatedCoulomb(Basis& b, double omega) : b_(b), before_(b.env()[PTR_RANGE_OMEGA]) {
  b.env()[PTR_RANGE_OMEGA] = omega;
}
AttenuatedCoulomb::~AttenuatedCoulomb() { b_.env()[PTR_RANGE_OMEGA] = before_; }

std::vector<double> schwarz_bounds(Basis& b, bool deriv) {
  const int ns = b.nshl();
  const auto& sh = b.shells();
  std::vector<double> q(static_cast<size_t>(ns) * ns, 0.0);
  const bool sp = b.spherical();
  Fn1* f = deriv ? (sp ? int2e_ip1ip2_sph : int2e_ip1ip2_cart) : (sp ? int2e_sph : int2e_cart);
  const int ncomp = deriv ? 9 : 1;
  int maxn = 0;
  for (auto& s : sh) maxn = std::max(maxn, s.nao);
#pragma omp parallel
  {
    std::vector<double> buf(static_cast<size_t>(maxn) * maxn * maxn * maxn * ncomp), cache;
#pragma omp for schedule(dynamic, 4)
    for (int IJ = 0; IJ < ns * ns; ++IJ) {
      const int I = IJ / ns, J = IJ % ns;
      if (!deriv && J > I) continue;
      int shls[4] = {I, J, I, J};
      size_t cs = f(nullptr, nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data(), nullptr, nullptr);
      if (cache.size() < cs + 16) cache.resize(cs + 16);
      if (!f(buf.data(), nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data(), nullptr, cache.data())) continue;
      const int ni = sh[I].nao, nj = sh[J].nao;
      const size_t blk = static_cast<size_t>(ni) * nj * ni * nj;
      double m = 0;
      for (int c = 0; c < ncomp; c += (deriv ? 4 : 1))  // xx, yy, zz of the 3x3 components
        for (int j = 0; j < nj; ++j)
          for (int i = 0; i < ni; ++i) m = std::max(m, std::fabs(buf[c * blk + i + ni * (j + nj * (i + static_cast<size_t>(ni) * j))]));
      q[static_cast<size_t>(I) * ns + J] = std::sqrt(m);
      if (!deriv) q[static_cast<size_t>(J) * ns + I] = std::sqrt(m);
    }
  }
  return q;
}

double EriStore::bytes_needed(int n) {
  double np = n * (n + 1) / 2.0;
  return np * (np + 1) / 2.0 * 8.0;
}

static inline size_t pidx(size_t i, size_t j) { return i >= j ? i * (i + 1) / 2 + j : j * (j + 1) / 2 + i; }

double EriStore::get(int i, int j, int k, int l) const {
  size_t ij = pidx(i, j), kl = pidx(k, l);
  return v_[ij >= kl ? ij * (ij + 1) / 2 + kl : kl * (kl + 1) / 2 + ij];
}

EriStore::EriStore(Basis& b, double max_bytes, double omega) : n_(b.nbf()) {
  const AttenuatedCoulomb op(b, omega);
  Timed tm("4c integrals (store)");
  if (bytes_needed(n_) > max_bytes)
    throw Error("two-electron integrals need " + std::to_string(bytes_needed(n_) / 1e9) +
                " GB for " + std::to_string(n_) + " basis functions; molecule too large for the in-core engine");
  const size_t np = static_cast<size_t>(n_) * (n_ + 1) / 2;
  v_.assign(np * (np + 1) / 2, 0.0);
  const int ns = b.nshl();
  const auto& sh = b.shells();
  CINTOpt* opt = nullptr;
  int2e_optimizer(&opt, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data());
  Fn1* f = b.spherical() ? int2e_sph : int2e_cart;
  int maxn = 0;
  for (auto& s : sh) maxn = std::max(maxn, s.nao);
  const long nsp = static_cast<long>(ns) * (ns + 1) / 2;
  const std::vector<double> Q = schwarz_bounds(b, false);
  std::vector<int> spI(nsp), spJ(nsp);
  for (int I = 0, p = 0; I < ns; ++I)
    for (int J = 0; J <= I; ++J, ++p) { spI[p] = I; spJ[p] = J; }
#pragma omp parallel
  {
    std::vector<double> buf(static_cast<size_t>(maxn) * maxn * maxn * maxn), cache;
#pragma omp for schedule(dynamic, 4)
    for (long ij = 0; ij < nsp; ++ij) {
      int I = spI[ij], J = spJ[ij];
      for (long kl = 0; kl <= ij; ++kl) {
        int K = spI[kl], L = spJ[kl];
        if (Q[static_cast<size_t>(I) * ns + J] * Q[static_cast<size_t>(K) * ns + L] < kSchwarzThreshold) continue;
        int shls[4] = {I, J, K, L};
        size_t cs = f(nullptr, nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data(), opt, nullptr);
        if (cache.size() < cs + 16) cache.resize(cs + 16);
        int ni = sh[I].nao, nj = sh[J].nao, nk = sh[K].nao, nl = sh[L].nao;
        int nz = f(buf.data(), nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data(), opt, cache.data());
        if (!nz) continue;
        for (int l = 0; l < nl; ++l)
          for (int k = 0; k < nk; ++k)
            for (int j = 0; j < nj; ++j)
              for (int i = 0; i < ni; ++i) {
                size_t a = pidx(sh[I].ao0 + i, sh[J].ao0 + j), c = pidx(sh[K].ao0 + k, sh[L].ao0 + l);
                size_t idx = a >= c ? a * (a + 1) / 2 + c : c * (c + 1) / 2 + a;
                v_[idx] = buf[i + ni * (j + nj * (k + static_cast<size_t>(nk) * l))];
              }
      }
    }
  }
  CINTdel_optimizer(&opt);
}

void EriStore::jk(const std::vector<Mat>& D, std::vector<Mat>& J, std::vector<Mat>& K, bool want_k) const {
  contract(D, static_cast<int>(D.size()), J, K, want_k);
}

void EriStore::contract(const std::vector<Mat>& D, int nsym, std::vector<Mat>& J, std::vector<Mat>& K, bool want_k) const {
  Timed tm("J/K from stored 4c");
  const int nd = static_cast<int>(D.size());
  const size_t np = static_cast<size_t>(n_) * (n_ + 1) / 2;
  std::vector<int> pi(np), pj(np);
  for (int i = 0, p = 0; i < n_; ++i)
    for (int j = 0; j <= i; ++j, ++p) { pi[p] = i; pj[p] = j; }
  J.assign(nd, Mat::Zero(n_, n_));
  if (want_k) K.assign(nd, Mat::Zero(n_, n_)); else K.clear();
  const Kernels& kern = kernels();
  if (nd > 2) {  // CPHF: 8 densities per pass over the integrals
    const size_t nn = static_cast<size_t>(n_) * n_;
    for (int d0 = 0; d0 < nd; d0 += 8) {
      const int m = std::min(8, nd - d0);
      std::vector<double> D8(8 * nn, 0.0);
      for (int d = 0; d < m; ++d)
        for (size_t x = 0; x < nn; ++x) D8[8 * x + d] = D[d0 + d].data()[x];
#pragma omp parallel
      {
        std::vector<double> Jt(8 * nn, 0.0), Kt(want_k ? 8 * nn : 0, 0.0);
#pragma omp for schedule(dynamic, 8)
        for (long ij = 0; ij < static_cast<long>(np); ++ij)
          kern.jk8(ij, pi.data(), pj.data(), &v_[static_cast<size_t>(ij) * (ij + 1) / 2], n_, D8.data(), Jt.data(),
                   want_k ? Kt.data() : nullptr);
#pragma omp critical
        for (int d = 0; d < m; ++d)
          for (size_t x = 0; x < nn; ++x) {
            J[d0 + d].data()[x] += Jt[8 * x + d];
            if (want_k) K[d0 + d].data()[x] += Kt[8 * x + d];
          }
      }
    }
    for (int d = 0; d < nd; ++d) {
      J[d] = (J[d] + J[d].transpose()).eval();
      if (want_k) K[d] = d < nsym ? Mat(K[d] + K[d].transpose()) : Mat(K[d] - K[d].transpose());
    }
    return;
  }
#pragma omp parallel
  {
    std::vector<Mat> Jt(nd, Mat::Zero(n_, n_)), Kt;
    if (want_k) Kt.assign(nd, Mat::Zero(n_, n_));
#pragma omp for schedule(dynamic, 8)
    for (long ij = 0; ij < static_cast<long>(np); ++ij) {
      const int i = pi[ij], j = pj[ij];
      const double* row = &v_[static_cast<size_t>(ij) * (ij + 1) / 2];
      if (nsym == nd) {
        for (int d = 0; d < nd; ++d)
          kern.jk1(i, j, row, n_, D[d].data(), Jt[d].data(), want_k ? Kt[d].data() : nullptr);
        continue;
      }
      for (long kl = 0; kl <= ij; ++kl) {
        double v = row[kl];
        if (v == 0.0) continue;
        const int k = pi[kl], l = pj[kl];
        if (i == j) v *= 0.5;
        if (k == l) v *= 0.5;
        if (ij == kl) v *= 0.5;
        for (int d = 0; d < nd; ++d) {
          const Mat& Dm = D[d];
          Jt[d](i, j) += 2.0 * Dm(k, l) * v;
          Jt[d](k, l) += 2.0 * Dm(i, j) * v;
          if (want_k) {
            Mat& Kd = Kt[d];
            Kd(i, k) += Dm(j, l) * v;
            Kd(j, k) += Dm(i, l) * v;
            Kd(i, l) += Dm(j, k) * v;
            Kd(j, l) += Dm(i, k) * v;
          }
        }
      }
    }
#pragma omp critical
    for (int d = 0; d < nd; ++d) {
      J[d] += Jt[d];
      if (want_k) K[d] += Kt[d];
    }
  }
  for (int d = 0; d < nd; ++d) {
    Mat Jd = J[d] + J[d].transpose();
    J[d] = Jd;
    if (want_k) {
      Mat Kd = d < nsym ? Mat(K[d] + K[d].transpose()) : Mat(K[d] - K[d].transpose());
      K[d] = Kd;
    }
  }
}

}  // namespace qm
