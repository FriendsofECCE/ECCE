// Included by kernels_base.cpp and kernels_avx2.cpp, which first rename the
// namespaces Eigen and pocketfft: the linker keeps one copy of an inline
// function, and it must not be the AVX2 one for everybody.
#define POCKETFFT_CACHE_SIZE 16
#define POCKETFFT_NO_MULTITHREADING
#include <Eigen/Core>
#include <pocketfft_hdronly.h>

#include "kernels.hpp"

namespace pw {
namespace {

using Index = std::ptrdiff_t;
template <class R> using Matrix = Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic>;
template <class R> Eigen::Map<const Matrix<R>> in(const std::complex<R>* p, Index n, Index m) { return {p, n, m}; }
template <class R> Eigen::Map<Matrix<R>> to(std::complex<R>* p, Index n, Index m) { return {p, n, m}; }

template <class R>
void adjointTimes(Index n, Index m, Index k, const std::complex<R>* a, const std::complex<R>* x, std::complex<R>* out) {
  to<R>(out, m, k).noalias() = in<R>(a, n, m).adjoint() * in<R>(x, n, k);
}
template <class R>
void times(Index n, Index m, Index k, const std::complex<R>* a, const std::complex<R>* b, std::complex<R>* out) {
  to<R>(out, n, k).noalias() = in<R>(a, n, m) * in<R>(b, m, k);
}
template <class R>
void addTimes(Index n, Index m, Index k, R factor, const std::complex<R>* a, const std::complex<R>* b, std::complex<R>* out) {
  to<R>(out, n, k).noalias() += std::complex<R>(factor) * in<R>(a, n, m) * in<R>(b, m, k);
}
template <class R>
void fftAxis(const std::size_t n[3], const Index stride[3], int axis, bool forward, std::complex<R>* f, R factor) {
  const pocketfft::stride_t s{stride[0], stride[1], stride[2]};
  pocketfft::c2c(pocketfft::shape_t{n[0], n[1], n[2]}, s, s, pocketfft::shape_t{static_cast<std::size_t>(axis)}, forward, f, f, factor);
}
template <class R>
Kernels<R> table(const char* name) { return {adjointTimes<R>, times<R>, addTimes<R>, fftAxis<R>, name}; }

}  // namespace
}  // namespace pw
