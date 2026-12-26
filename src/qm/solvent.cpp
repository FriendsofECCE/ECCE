#include "solvent.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include "cint_wrap.hpp"
#include "grid.hpp"

namespace qm {

Mat CpcmField::electronic_potential(const std::vector<Mat>& D) {
  const int np = cav_.size(), m = static_cast<int>(D.size()), n = basis_.nbf();
  Mat V(np, m);
  if (cached_) {
    Mat X(static_cast<Eigen::Index>(n) * n, m);
    for (int j = 0; j < m; ++j) X.col(j) = Eigen::Map<const Vec>(D[j].data(), D[j].size());
    V.noalias() = -(P_ * X);
    return V;
  }
#pragma omp parallel
  {
    std::vector<double> env = basis_.env(), buf, cache;
    Mat pm;
#pragma omp for schedule(dynamic, 8)
    for (int k = 0; k < np; ++k) {
      point_matrix(k, env, buf, cache, pm);
      for (int j = 0; j < m; ++j) V(k, j) = -(D[j].array() * pm.array()).sum();
    }
  }
  return V;
}

std::vector<Mat> CpcmField::fock_many(const Mat& Q) {
  const int np = cav_.size(), m = static_cast<int>(Q.cols()), n = basis_.nbf();
  std::vector<Mat> out(m, Mat::Zero(n, n));
  if (cached_) {
    const Mat Fm = P_.transpose() * Q;
    for (int j = 0; j < m; ++j) out[j] = -Eigen::Map<const Mat>(Fm.col(j).data(), n, n);
    return out;
  }
#pragma omp parallel
  {
    std::vector<double> env = basis_.env(), buf, cache;
    Mat pm;
    std::vector<Mat> acc(m, Mat::Zero(n, n));
#pragma omp for schedule(dynamic, 8)
    for (int k = 0; k < np; ++k) {
      point_matrix(k, env, buf, cache, pm);
      for (int j = 0; j < m; ++j) acc[j] += Q(k, j) * pm;
    }
#pragma omp critical
    for (int j = 0; j < m; ++j) out[j] -= acc[j];
  }
  return out;
}

void CpcmField::add_electronic_gradient(const Mat& Dt, const Vec& q, std::vector<double>& g) {
  Basis& b = basis_;
  const auto& sh = b.shells();
  const int ns = b.nshl(), np = cav_.size(), natm = static_cast<int>(g.size() / 3);
  const bool sp = b.spherical();
  auto f = sp ? int1e_iprinv_sph : int1e_iprinv_cart;
#pragma omp parallel
  {
    std::vector<double> env = b.env(), buf, cache, gt(g.size(), 0.0);
#pragma omp for schedule(dynamic, 4)
    for (int k = 0; k < np; ++k) {
      for (int c = 0; c < 3; ++c) env[PTR_RINV_ORIG + c] = cav_.points()[k][c];
      double tot[3] = {0, 0, 0};
      for (int I = 0; I < ns; ++I)
        for (int J = 0; J < ns; ++J) {
          int shls[2] = {I, J};
          const int ni = sh[I].nao, nj = sh[J].nao;
          buf.assign(static_cast<size_t>(ni) * nj * 3, 0.0);
          const size_t cs = f(nullptr, nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, env.data(), nullptr, nullptr);
          cache.resize(cs + 16);
          f(buf.data(), nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, env.data(), nullptr, cache.data());
          for (int c = 0; c < 3; ++c) {
            double acc = 0;
            for (int j = 0; j < nj; ++j)
              for (int i = 0; i < ni; ++i) acc += Dt(sh[I].ao0 + i, sh[J].ao0 + j) * buf[c * ni * nj + j * ni + i];
            acc *= 2.0;
            gt[3 * sh[I].atom + c] += q(k) * acc;
            tot[c] += acc;
          }
        }
      for (int c = 0; c < 3; ++c) gt[3 * cav_.atom_of(k) + c] -= q(k) * tot[c];
    }
#pragma omp critical
    for (size_t i = 0; i < g.size(); ++i) g[i] += gt[i];
  }
  (void)natm;
}

CpcmField::CpcmField(Basis& basis, const Molecule& mol, double eps, double radius_scale, bool cache)
    : basis_(basis), cav_(mol, eps, radius_scale), vnuc_(cav_.nuclear_potential(mol)) {
  const int n = basis.nbf(), np = cav_.size();
  if (!cache) return;
  if (static_cast<double>(np) * n * n * 8.0 <= 1.0e9) {
    P_.resize(np, static_cast<Eigen::Index>(n) * n);
    cached_ = true;
#pragma omp parallel
    {
      std::vector<double> env = basis_.env(), buf, cache;
      Mat m;
#pragma omp for schedule(dynamic, 8)
      for (int k = 0; k < np; ++k) {
        point_matrix(k, env, buf, cache, m);
        P_.row(k) = Eigen::Map<const Eigen::RowVectorXd>(m.data(), m.size());
      }
    }
  }
}

// PTR_RINV_ORIG is the operator centre; every thread moves it in its own env.
void CpcmField::point_matrix(int k, std::vector<double>& env, std::vector<double>& buf, std::vector<double>& cache, Mat& out) const {
  Basis& b = basis_;
  const auto& sh = b.shells();
  const int ns = b.nshl(), n = b.nbf();
  const bool sp = b.spherical();
  out.setZero(n, n);
  for (int c = 0; c < 3; ++c) env[PTR_RINV_ORIG + c] = cav_.points()[k][c];
  auto f = sp ? int1e_rinv_sph : int1e_rinv_cart;
  for (int I = 0; I < ns; ++I)
    for (int J = 0; J <= I; ++J) {
      int shls[2] = {I, J};
      const int ni = sh[I].nao, nj = sh[J].nao;
      buf.assign(static_cast<size_t>(ni) * nj, 0.0);
      const size_t cs = f(nullptr, nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, env.data(), nullptr, nullptr);
      cache.resize(cs + 16);
      f(buf.data(), nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, env.data(), nullptr, cache.data());
      for (int j = 0; j < nj; ++j)
        for (int i = 0; i < ni; ++i) {
          out(sh[I].ao0 + i, sh[J].ao0 + j) = buf[j * ni + i];
          out(sh[J].ao0 + j, sh[I].ao0 + i) = buf[j * ni + i];
        }
    }
}

Vec CpcmField::potential(const Mat& Dt) {
  const int np = cav_.size();
  Vec v = vnuc_;
  if (cached_) {
    v -= P_ * Eigen::Map<const Vec>(Dt.data(), Dt.size());
    return v;
  }
  Vec e(np);
#pragma omp parallel
  {
    std::vector<double> env = basis_.env(), buf, cache;
    Mat m;
#pragma omp for schedule(dynamic, 8)
    for (int k = 0; k < np; ++k) {
      point_matrix(k, env, buf, cache, m);
      e(k) = (Dt.array() * m.array()).sum();
    }
  }
  return v - e;
}

Mat CpcmField::fock(const Vec& q) {
  const int n = basis_.nbf(), np = cav_.size();
  Mat F = Mat::Zero(n, n);
  if (cached_) {
    Vec f = P_.transpose() * q;
    return -Eigen::Map<const Mat>(f.data(), n, n);
  }
#pragma omp parallel
  {
    std::vector<double> env = basis_.env(), buf, cache;
    Mat m, acc = Mat::Zero(n, n);
#pragma omp for schedule(dynamic, 8)
    for (int k = 0; k < np; ++k) {
      point_matrix(k, env, buf, cache, m);
      acc += q(k) * m;
    }
#pragma omp critical
    F -= acc;
  }
  return F;
}

}  // namespace qm
