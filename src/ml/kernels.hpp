// The inner loops of the evaluator, compiled twice: for the baseline of the
// platform and, on x86-64, for AVX2 + FMA, chosen at run time.  The AVX2 file
// must include nothing that defines inline functions (Eigen, <vector>): the
// linker keeps one copy of such a function, and an AVX2 copy would crash an
// older processor.  Hence plain structs and pointers here.
#pragma once

namespace eccml {

// Matrices are column-major; C is the number of channels, the length of a column.
template <class Real>
struct Kernels {
  const char* name;

  // One path of the tensor product (model.hpp), flattened.
  struct Term { int m1, m2, m3; Real c; };
  struct Path { int l1, l2, l3, weight, column, nTerms; const Term* terms; };  // column: first one in A
  // One monomial of the contraction; its coefficients are columns first..first + n - 1.
  struct Mono { int a, b, c, first, n; const int* lm; };

  // Y += A X (trans = 0) or A^T X (1), Y is m x n, the inner dimension k.
  // Null: Eigen's product is the best there is here.
  void (*gemm)(int trans, int m, int n, int k, const Real* A, int lda, const Real* X, int ldx, Real* Y, int ldy);
  // Adds one edge to the product: A += R * (features x Y).
  void (*gather)(int C, int np, const Path* p, const Real* x, const Real* y, const Real* R, Real* A);
  // From dE/dA of one edge to dE/dR, dE/dY and, where dx is given, dE/dx.  C <= kMaxChannels.
  void (*gatherBack)(int C, int np, const Path* p, const Real* x, const Real* y, const Real* R, const Real* dA, Real* dR,
                     Real* dy, Real* dx);
  // B += the products of up to three columns of x with their coefficients.
  void (*contract)(int C, int nm, const Mono* q, const Real* coef, const Real* x, Real* B);
  void (*contractBack)(int C, int nm, const Mono* q, const Real* coef, const Real* x, const Real* dB, Real* dx);
};

constexpr int kMaxChannels = 512;

extern const Kernels<float> kernelsBaseF;
extern const Kernels<double> kernelsBaseD;
#ifdef ECCE_ML_AVX2
extern const Kernels<float> kernelsAvx2F;
extern const Kernels<double> kernelsAvx2D;
#endif

// The set for this processor.  baseline, or ECCE_ML_SIMD=base in the
// environment, takes the plain one (tests, and a processor that turns out to
// be trouble).
template <class Real> const Kernels<Real>& kernels(bool baseline);

}  // namespace eccml
