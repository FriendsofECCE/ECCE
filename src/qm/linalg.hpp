// Matrix products through the loops chosen for this processor (kernels.hpp).
#pragma once
#include <type_traits>
#include "common.hpp"
#include "kernels.hpp"

namespace qm {

// C(m,n) = op(A) B with inner dimension k; op is the transpose with trans.
// Serial: call it from inside a parallel loop over independent products.
// In double or single precision.
template <class Real>
void gemm(bool trans, int m, int n, int k, const Real* A, int lda, const Real* B, int ldb, Real* C, int ldc) {
  if constexpr (std::is_same_v<Real, float>) {
    if (kernels().gemmf) return kernels().gemmf(trans, m, n, k, A, lda, B, ldb, C, ldc);
  } else if (kernels().gemm) return kernels().gemm(trans, m, n, k, A, lda, B, ldb, C, ldc);
  using Mat = Eigen::Matrix<Real, Eigen::Dynamic, Eigen::Dynamic>;
  using Stride = Eigen::OuterStride<>;
  Eigen::Map<const Mat, 0, Stride> a(A, trans ? k : m, trans ? m : k, Stride(lda)), b(B, k, n, Stride(ldb));
  Eigen::Map<Mat, 0, Stride> c(C, m, n, Stride(ldc));
  if (trans) c.noalias() = a.transpose() * b;
  else c.noalias() = a * b;
}

}  // namespace qm
