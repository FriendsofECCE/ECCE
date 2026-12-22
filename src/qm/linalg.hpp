// Matrix products through the loops chosen for this processor (kernels.hpp).
#pragma once
#include "common.hpp"
#include "kernels.hpp"

namespace qm {

// C(m,n) = op(A) B with inner dimension k; op is the transpose with trans.
// Serial: call it from inside a parallel loop over independent products.
inline void gemm(bool trans, int m, int n, int k, const double* A, int lda, const double* B, int ldb, double* C, int ldc) {
  if (kernels().gemm) { kernels().gemm(trans, m, n, k, A, lda, B, ldb, C, ldc); return; }
  using Stride = Eigen::OuterStride<>;
  Eigen::Map<const Mat, 0, Stride> a(A, trans ? k : m, trans ? m : k, Stride(lda)), b(B, k, n, Stride(ldb));
  Eigen::Map<Mat, 0, Stride> c(C, m, n, Stride(ldc));
  if (trans) c.noalias() = a.transpose() * b;
  else c.noalias() = a * b;
}

}  // namespace qm
