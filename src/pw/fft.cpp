#include "fft.hpp"

#include "kernels.hpp"

#include <algorithm>

#ifdef _OPENMP
#include <omp.h>
#endif

namespace pw {

// Many transforms at once share the threads one each; a single one is split into lines.
template <class R>
void Fft::run(std::complex<R>* f, bool forward, const std::array<int, 3>* reach) const {
  const std::size_t n0 = n_[0], n1 = n_[1], n2 = n_[2];
  const std::ptrdiff_t s = sizeof(std::complex<R>);
  const std::ptrdiff_t stride[3] = {static_cast<std::ptrdiff_t>(n1 * n2) * s, static_cast<std::ptrdiff_t>(n2) * s, s};
#ifdef _OPENMP
  const bool threaded = !omp_in_parallel() && omp_get_max_threads() > 1 && size() > 30000;
#else
  const bool threaded = false;
#endif
  // The filled indices of one axis: from 0 up, and the negative ones at the end.
  struct Range { std::size_t from, count; };
  auto ranges = [&](int axis) {
    const std::size_t n = n_[axis];
    if (!reach || 2 * static_cast<std::size_t>((*reach)[axis]) + 1 >= n) return std::array<Range, 2>{{{0, n}, {0, 0}}};
    const std::size_t m = (*reach)[axis];
    return std::array<Range, 2>{{{0, m + 1}, {n - m, m}}};
  };
  const auto r0 = ranges(0), r1 = ranges(1);
  auto pass = [&](int axis, Range i, Range j, double factor) {
    if (!i.count || !j.count) return;
    std::complex<R>* p = f + (i.from * n1 + j.from) * n2;
    const std::size_t part[3] = {i.count, j.count, n2};
    if (!threaded) { kernels<R>().fftAxis(part, stride, axis, forward, p, static_cast<R>(factor)); return; }
    const int across = axis == 0 ? 1 : 0;
    const std::ptrdiff_t pieces = std::min<std::ptrdiff_t>(static_cast<std::ptrdiff_t>(part[across]), 16);
#pragma omp parallel for schedule(static)
    for (std::ptrdiff_t t = 0; t < pieces; ++t) {
      const std::size_t from = part[across] * static_cast<std::size_t>(t) / static_cast<std::size_t>(pieces), to = part[across] * static_cast<std::size_t>(t + 1) / static_cast<std::size_t>(pieces);
      std::size_t mine[3] = {part[0], part[1], part[2]};
      mine[across] = to - from;
      kernels<R>().fftAxis(mine, stride, axis, forward, p + from * (across == 0 ? n1 * n2 : n2), static_cast<R>(factor));
    }
  };
  const Range all0{0, n0}, all1{0, n1};
  if (!forward) {
    for (Range i : r0) for (Range j : r1) pass(2, i, j, 1.0);
    for (Range i : r0) pass(1, i, all1, 1.0);
    pass(0, all0, all1, 1.0);
  } else {
    pass(0, all0, all1, 1.0 / static_cast<double>(size()));
    for (Range i : r0) pass(1, i, all1, 1.0);
    for (Range i : r0) for (Range j : r1) pass(2, i, j, 1.0);
  }
}

void Fft::toReal(cplx* f, const std::array<int, 3>* reach) const { run(f, false, reach); }
void Fft::toReciprocal(cplx* f, const std::array<int, 3>* reach) const { run(f, true, reach); }
void Fft::toReal(std::complex<float>* f, const std::array<int, 3>* reach) const { run(f, false, reach); }
void Fft::toReciprocal(std::complex<float>* f, const std::array<int, 3>* reach) const { run(f, true, reach); }

int teamSize() {
#ifdef _OPENMP
  return omp_get_num_threads();
#else
  return 1;
#endif
}

}  // namespace pw
