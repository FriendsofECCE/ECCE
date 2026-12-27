// The inner loops of the DFT grid, compiled twice: for the baseline of the
// platform and, on x86-64, for AVX2 + FMA, chosen at run time.  The AVX2 file
// must include nothing that defines inline functions (Eigen, <vector>): the
// linker keeps one copy of such a function, and an AVX2 copy would crash an
// older processor.
#pragma once

namespace qm {

constexpr int kMaxPoints = 128;  // points per call of the AO kernels

struct Kernels {
  const char* name;
  // C = A B (trans = 0) or A^T B (1), column-major; C is m x n, the inner
  // dimension k.  Null: Eigen's product is the best there is here.
  void (*gemm)(int trans, int m, int n, int k, const double* A, int lda, const double* B, int ldb, double* C, int ldc);
  void (*gemmf)(int trans, int m, int n, int k, const float* A, int lda, const float* B, int ldb, float* C, int ldc);
  // e[i] = exp(-a r2[i]); n is rounded up to a multiple of 4 (arrays hold it).
  void (*gauss)(int n, double a, const double* r2, double* e);
  // R[m] = f (d/dr2)^m sum_p c_p e_p for m = 0..nder, 0 where r2 > ext2.
  void (*radial)(int n, int np, const double* a, const double* c, const double* const* e, double f, const double* r2,
                 double ext2, int nder, double* const* R);
  // out[i] += sum over nt terms of c_t X_t[i] Y_t[i] Z_t[i] R_t[i].
  struct Term { double c; const double *x, *y, *z, *r; };
  void (*terms)(int n, int nt, const Term* t, double* out);
  // y += c x
  void (*axpy)(int n, double c, const double* x, double* y);
  // out_k[g] = sum_m u(g,m) p_k(g,m), k < np <= 4; n x nl matrices.
  void (*rowdots)(int n, int nl, const double* u, int np, const double* const* p, double* const* out);
  // out(g,m) = sum_k a_k[g] p_k(g,m), k < np <= 4.
  void (*combine)(int n, int nl, int np, const double* const* p, const double* const* a, double* out);
  // One row (ij|kl), kl = 0..ij, of the packed integrals added to the J and K
  // of 8 symmetric densities at once; D, J, K are n x n x 8, the density
  // index fastest.  J and K still need their transpose added.
  void (*jk8)(long ij, const int* pi, const int* pj, const double* row, int n, const double* D, double* J, double* K);
  // The same row for one symmetric density, n x n; K may be null.
  void (*jk1)(int i, int j, const double* row, int n, const double* D, double* J, double* K);
};

extern const Kernels kernels_base;
#ifdef ECCE_QM_AVX2
extern const Kernels kernels_avx2;
#endif

// The set for this processor.  ECCE_QM_SIMD=base in the environment takes
// the baseline one (tests, and a processor that turns out to be trouble).
const Kernels& kernels();

}  // namespace qm
