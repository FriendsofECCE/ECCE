// The inner loops of the plane-wave code: compiled for the platform's baseline
// and once more for AVX2 + FMA, chosen when the program starts. The AVX2 file
// must use nothing that defines inline functions (Eigen, <vector>, <cmath>):
// the linker keeps one copy of such a function, and an AVX2 copy would crash
// an older processor. The test pw_avx2_apart looks for such copies.
#pragma once
#include <complex>
#include <cstddef>

namespace pw {

template <class R>
struct Kernels {
  using C = std::complex<R>;
  // Matrices by columns without gaps: A is n x m.
  // out (m x k) = A^H X, X is n x k.
  void (*adjointTimes)(std::ptrdiff_t n, std::ptrdiff_t m, std::ptrdiff_t k, const C* a, const C* x, C* out);
  // out (n x k) = A B, or out += factor A B; B is m x k.
  void (*times)(std::ptrdiff_t n, std::ptrdiff_t m, std::ptrdiff_t k, const C* a, const C* b, C* out);
  void (*addTimes)(std::ptrdiff_t n, std::ptrdiff_t m, std::ptrdiff_t k, R factor, const C* a, const C* b, C* out);
  // Transforms along one axis (0 to 2) of n0 x n1 x n2 points inside an array
  // with these strides (bytes); the last axis has no gaps.
  void (*fftAxis)(const std::size_t n[3], const std::ptrdiff_t stride[3], int axis, bool forward, C* f, R factor);
  const char* name;
};

// R is double or float.
template <class R> const Kernels<R>& kernels();
// The baseline ones on every processor, for tests.
template <class R> const Kernels<R>& baselineKernels();

// A transform of n = 2^a 3^b 5^c numbers, for the AVX2 file.
template <class R>
struct FftPlan {
  static constexpr int kMost = 512;
  int n, passes;
  int factor[10];
  const R* roots;   // exp(-2 pi i k / n), k = 0 to n - 1
};
template <class R>
struct KernelsAvx2 {
  decltype(Kernels<R>::adjointTimes) adjointTimes;
  decltype(Kernels<R>::times) times;
  decltype(Kernels<R>::addTimes) addTimes;
  void (*fftLines)(const FftPlan<R>& plan, const std::size_t n[3], const std::ptrdiff_t stride[3], int axis, bool forward,
                   std::complex<R>* f, R factor);
};
extern const KernelsAvx2<double> kernelsAvx2Double;
extern const KernelsAvx2<float> kernelsAvx2Single;

}  // namespace pw
