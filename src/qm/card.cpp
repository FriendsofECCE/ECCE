#include "card.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include "device.hpp"
#include "gemm.h"
#include "timing.hpp"

extern "C" void gpu_gemm(const void*, int, int);

namespace qm {
namespace {

using eccegpu::Buffer;
using eccegpu::Sent;

const eccegpu::Module& module() {
  static const eccegpu::Module m{
#include "gpu_kernels_ptx.inc"
      , {{"gpu_gemm", gpu_gemm}}};
  return m;
}

class Card : public DfCard {
 public:
  Card(std::unique_ptr<eccegpu::Device> d, const Mat& B, const std::vector<std::vector<std::pair<int, int>>>& partners)
      : d_(std::move(d)), partners_(partners), n_(static_cast<int>(partners.size())), naux_(static_cast<int>(B.rows())) {
    d_->maxBlocks = 512;  // the desktop waits while a piece runs
    size_t widest = 0;
    for (const auto& p : partners_) { from_.push_back(total_); total_ += p.size(); widest = std::max(widest, p.size()); }
    const size_t need = 4 * naux_ * total_;
    if (need + (size_t(1) << 30) > d_->freeMemory())
      throw eccegpu::Error("the fitted integrals need " + std::to_string((need >> 20) + 1024) + " MB on the card");
    // The columns of B of each function side by side.
    float* to = B_.need(*d_, naux_ * total_);
    MatF part(naux_, widest);
    for (int a = 0; a < n_; ++a) {
      const int k = static_cast<int>(partners_[a].size());
#pragma omp parallel for schedule(static)
      for (int b = 0; b < k; ++b) part.col(b) = B.col(partners_[a][b].second).cast<float>();
      d_->upload(to + naux_ * from_[a], part.data(), sizeof(float) * naux_ * k);
    }
  }

  void exchange(const double* C, int m, double sign, Mat& K) override {
    const Eigen::Index rows = static_cast<Eigen::Index>(naux_) * m;
    const float* X = half(C, m, X_);
    // Sums of kRows terms in single precision, of those in double.
    for (Eigen::Index r = 0; r < rows; r += kRows) {
      const int h = static_cast<int>(std::min<Eigen::Index>(kRows, rows - r));
      // the blocks on and below the diagonal
      float* y = Y_.need(*d_, static_cast<size_t>(n_) * n_);
      for (int c = 0; c < n_; c += kCols)
        product(true, n_ - c, std::min(kCols, n_ - c), h, X + rows * c + r, rows, X + rows * c + r, rows, y + static_cast<size_t>(n_) * c + c, n_);
      down_.resize(n_, n_);
      d_->download(down_.data(), y, sizeof(float) * n_ * n_);
#pragma omp parallel for schedule(static)
      for (int j = 0; j < n_; ++j)
        for (int i = j; i < n_; ++i) K(i, j) += sign * down_(i, j);
    }
    K.triangularView<Eigen::StrictlyUpper>() = K.transpose();
  }

  void keep(int set, const Mat& C) override {
    Kept& k = kept_[set];
    const int m = static_cast<int>(C.cols());
    k.m = m;
    const MatF c = C.cast<float>();
    k.C.put(*d_, c.data(), c.size());
    second(half(C.data(), m, k.X), k, k.b);
  }

  void respond(int set, const Mat& W, double scale, Vec& g, Mat& out) override {
    Kept& k = kept_.at(set);
    const int m = k.m;
    const Eigen::Index rows = static_cast<Eigen::Index>(naux_) * m;
    const float* XW = half(W.data(), m, X_);
    const float* bW = second(XW, k, b_);
    out = Mat::Zero(n_, m);
    float* y = Y_.need(*d_, static_cast<size_t>(n_) * m);
    MatF part(n_, m);
    for (Eigen::Index r = 0; r < rows; r += kRows) {
      const int h = static_cast<int>(std::min<Eigen::Index>(kRows, rows - r));
      product(true, n_, m, h, k.X.get() + r, rows, bW + r, rows, y, n_);
      product(true, n_, m, h, XW + r, rows, k.b.get() + r, rows, y, n_, true);
      d_->download(part.data(), y, sizeof(float) * n_ * m);
      out += part.cast<double>();
    }
    Eigen::VectorXf t(naux_);
    for (int i = 0; i < m; ++i) {
      d_->download(t.data(), bW + rows * i + static_cast<Eigen::Index>(naux_) * i, sizeof(float) * naux_);
      g += scale * t.cast<double>();
    }
  }

 private:
  static constexpr int kCols = 128;
  static constexpr Eigen::Index kRows = 32768;
  struct Kept { int m = 0; Buffer<float> C, X, b; };

  void product(bool trans, int m, int n, int k, const float* A, Eigen::Index lda, const float* B, Eigen::Index ldb, float* C, Eigen::Index ldc,
               bool add = false) {
    GemmArgs a{};
    a.A = A; a.X = B; a.Y = C;
    a.m = m; a.k = k; a.w = 1; a.groups = n;
    a.lda = static_cast<int>(lda); a.ldx = static_cast<int>(ldb); a.ldy = static_cast<int>(ldc);
    a.sx = a.sy = 1;
    a.trans = trans; a.add = add;
    d_->launch(0, GEMM_BLOCKS(m, n), GEMM_THREADS, a);
  }

  // B C as (P,i; a)
  const float* half(const double* C, int m, Buffer<float>& X) {
    d_->wait();
    float* c = C_.host(*d_, total_ * m);
#pragma omp parallel for schedule(static)
    for (int a = 0; a < n_; ++a) {
      const auto& with = partners_[a];
      float* to = c + from_[a] * m;
      for (int i = 0; i < m; ++i)
        for (const auto& p : with) *to++ = static_cast<float>(C[p.first + static_cast<Eigen::Index>(n_) * i]);
    }
    const float* on = C_.send();
    float* x = X.need(*d_, static_cast<size_t>(naux_) * m * n_);
    for (int a = 0; a < n_; ++a) {
      const int k = static_cast<int>(partners_[a].size());
      product(false, naux_, m, k, B_.get() + naux_ * from_[a], naux_, on + from_[a] * m, k, x + static_cast<size_t>(naux_) * m * a, naux_);
    }
    return x;
  }

  // X C as (P,i; j)
  const float* second(const float* X, const Kept& k, Buffer<float>& b) {
    const Eigen::Index rows = static_cast<Eigen::Index>(naux_) * k.m;
    float* y = b.need(*d_, rows * k.m);
    product(false, static_cast<int>(rows), k.m, n_, X, rows, k.C.get(), n_, y, rows);
    return y;
  }

  std::unique_ptr<eccegpu::Device> d_;
  const std::vector<std::vector<std::pair<int, int>>>& partners_;
  const int n_;
  const size_t naux_;
  size_t total_ = 0;
  std::vector<size_t> from_;
  Buffer<float> B_, X_, b_, Y_;
  Sent<float> C_;
  MatF down_;
  std::map<int, Kept> kept_;
};

}  // namespace

std::unique_ptr<DfCard> DfCard::start(const Mat& B, const std::vector<std::vector<std::pair<int, int>>>& partners) {
  const char* wish = std::getenv("ECCE_QM_CARD");
  if (!wish || !*wish || !std::strcmp(wish, "0")) return nullptr;
  Timed tm("integrals to the card");
  try {
    auto d = !std::strcmp(wish, "host") ? eccegpu::Device::host(module()) : eccegpu::Device::card(module());
    const std::string name = d->name();
    std::unique_ptr<DfCard> c(new Card(std::move(d), B, partners));
    std::cerr << "fitted exchange on " << name << "\n";
    return c;
  } catch (const eccegpu::Error& e) {
    std::cerr << "the processor does the fitted exchange: " << e.what() << "\n";
    return nullptr;
  }
}

}  // namespace qm
