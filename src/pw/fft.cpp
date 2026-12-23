#include "fft.hpp"

// Plans are kept between calls (behind a mutex in the header); the threads are
// ours, over bands and k-points.
#define POCKETFFT_CACHE_SIZE 16
#define POCKETFFT_NO_MULTITHREADING
#include <pocketfft_hdronly.h>

namespace pw {

void Fft::run(cplx* f, bool forward, const std::array<int, 3>* reach) const {
  using pocketfft::shape_t;
  using pocketfft::stride_t;
  const std::size_t n0 = n_[0], n1 = n_[1], n2 = n_[2];
  const std::ptrdiff_t s = sizeof(cplx);
  const stride_t stride{static_cast<std::ptrdiff_t>(n1 * n2) * s, static_cast<std::ptrdiff_t>(n2) * s, s};
  // The filled indices of one axis: from 0 up, and the negative ones at the end.
  struct Range { std::size_t from, count; };
  auto ranges = [&](int axis) {
    const std::size_t n = n_[axis];
    if (!reach || 2 * static_cast<std::size_t>((*reach)[axis]) + 1 >= n) return std::array<Range, 2>{{{0, n}, {0, 0}}};
    const std::size_t m = (*reach)[axis];
    return std::array<Range, 2>{{{0, m + 1}, {n - m, m}}};
  };
  const auto r0 = ranges(0), r1 = ranges(1);
  auto pass = [&](std::size_t axis, Range i, Range j, double factor) {
    if (!i.count || !j.count) return;
    cplx* p = f + (i.from * n1 + j.from) * n2;
    pocketfft::c2c(shape_t{i.count, j.count, n2}, stride, stride, shape_t{axis}, forward, p, p, factor);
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

}  // namespace pw
