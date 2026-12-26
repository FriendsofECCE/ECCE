#include "kernels.hpp"

#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

// Plans are kept between calls (behind a mutex in the header); the threads are
// ours, over bands and k-points.
#define POCKETFFT_CACHE_SIZE 16
#define POCKETFFT_NO_MULTITHREADING
#include <Eigen/Core>
#include <pocketfft_hdronly.h>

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

#ifdef ECCE_PW_AVX2
// The plans of all lengths the AVX2 file can do, made once.
template <class R>
struct Plans {
  std::vector<R> roots[FftPlan<R>::kMost + 1];
  FftPlan<R> plan[FftPlan<R>::kMost + 1] = {};
  Plans() {
    for (int n = 1; n <= FftPlan<R>::kMost; ++n) {
      FftPlan<R>& p = plan[n];
      int rest = n;
      for (int f : {4, 2, 3, 5}) for (; rest % f == 0; rest /= f) p.factor[p.passes++] = f;
      if (rest != 1) continue;                // n stays 0: not for the AVX2 file
      p.n = n;
      for (int k = 0; k < n; ++k) {
        const double x = 2 * std::acos(-1.0) * k / n;
        roots[n].push_back(static_cast<R>(std::cos(x)));
        roots[n].push_back(static_cast<R>(-std::sin(x)));
      }
      p.roots = roots[n].data();
    }
  }
};
const KernelsAvx2<double>& fast(double) { return kernelsAvx2Double; }
const KernelsAvx2<float>& fast(float) { return kernelsAvx2Single; }

template <class R>
void fftAxisAvx2(const std::size_t n[3], const Index stride[3], int axis, bool forward, std::complex<R>* f, R factor) {
  static const Plans<R> plans;
  if (n[axis] <= static_cast<std::size_t>(FftPlan<R>::kMost) && plans.plan[n[axis]].n)
    fast(R()).fftLines(plans.plan[n[axis]], n, stride, axis, forward, f, factor);
  else fftAxis<R>(n, stride, axis, forward, f, factor);
}

// The products on several threads, by columns of the result. A block holds
// whole groups of the kernel's columns, so the digits do not depend on the threads.
constexpr Index kBlock = 24;
template <class F>
void byColumns(Index n, Index m, Index k, const F& f) {
  const Index blocks = (k + kBlock - 1) / kBlock;
#ifdef _OPENMP
#pragma omp parallel for schedule(dynamic) if (blocks > 1 && !omp_in_parallel() && double(n) * double(m) * double(k) > 1e6)
#endif
  for (Index b = 0; b < blocks; ++b) f(b * kBlock, std::min(kBlock, k - b * kBlock));
}
template <class R>
void adjointTimesAvx2(Index n, Index m, Index k, const std::complex<R>* a, const std::complex<R>* x, std::complex<R>* out) {
  byColumns(n, m, k, [&](Index c, Index some) { fast(R()).adjointTimes(n, m, some, a, x + c * n, out + c * m); });
}
template <class R>
void timesAvx2(Index n, Index m, Index k, const std::complex<R>* a, const std::complex<R>* b, std::complex<R>* out) {
  byColumns(n, m, k, [&](Index c, Index some) { fast(R()).times(n, m, some, a, b + c * m, out + c * n); });
}
template <class R>
void addTimesAvx2(Index n, Index m, Index k, R factor, const std::complex<R>* a, const std::complex<R>* b, std::complex<R>* out) {
  byColumns(n, m, k, [&](Index c, Index some) { fast(R()).addTimes(n, m, some, factor, a, b + c * m, out + c * n); });
}
#endif

template <class R>
Kernels<R> chosen() {
#ifdef ECCE_PW_AVX2
  // ECCE_PW_BASELINE=1: as on a processor without AVX2, for tests.
  if (__builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma") && !std::getenv("ECCE_PW_BASELINE"))
    return {adjointTimesAvx2<R>, timesAvx2<R>, addTimesAvx2<R>, fftAxisAvx2<R>, "AVX2"};
#endif
  return baselineKernels<R>();
}

}  // namespace

template <class R> const Kernels<R>& baselineKernels() {
  static const Kernels<R> k = {adjointTimes<R>, times<R>, addTimes<R>, fftAxis<R>, "baseline"};
  return k;
}
template const Kernels<double>& baselineKernels<double>();
template const Kernels<float>& baselineKernels<float>();

template <> const Kernels<double>& kernels<double>() { static const Kernels<double> k = chosen<double>(); return k; }
template <> const Kernels<float>& kernels<float>() { static const Kernels<float> k = chosen<float>(); return k; }

}  // namespace pw
