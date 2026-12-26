// The inner loops of the plane-wave code: compiled for the platform's baseline
// and once more for AVX2 + FMA, chosen when the program starts.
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
  // Transforms along one axis (0 to 2) of n0 x n1 x n2 points inside an array with these strides (bytes).
  void (*fftAxis)(const std::size_t n[3], const std::ptrdiff_t stride[3], int axis, bool forward, C* f, R factor);
  const char* name;
};

// R is double or float.
template <class R> const Kernels<R>& kernels();

}  // namespace pw
