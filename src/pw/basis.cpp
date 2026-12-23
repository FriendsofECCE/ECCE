#include "basis.hpp"

#include <algorithm>
#include <numeric>

namespace pw {

PlaneWaves::PlaneWaves(const Cell& cell, const Fft& fft, const Vector3d& kf, double cutoff, const Cell& choice)
    : k(cell.reciprocal(kf)) {
  const double qmax = std::sqrt(2 * cutoff);
  int lo[3], hi[3];
  for (int d = 0; d < 3; ++d) {
    const double extent = qmax * choice.a.row(d).norm() / (2 * kPi);
    lo[d] = static_cast<int>(std::floor(-extent - kf[d])) - 1;
    hi[d] = static_cast<int>(std::ceil(extent - kf[d])) + 1;
  }
  std::vector<Vector3i> found;
  std::vector<double> length;
  for (int i = lo[0]; i <= hi[0]; ++i)
    for (int j = lo[1]; j <= hi[1]; ++j)
      for (int l = lo[2]; l <= hi[2]; ++l) {
        const double q2 = choice.reciprocal(kf + Vector3d(i, j, l)).squaredNorm();
        if (q2 / 2 <= cutoff) { found.emplace_back(i, j, l); length.push_back(q2); }
      }
  std::vector<std::size_t> order(found.size());
  std::iota(order.begin(), order.end(), 0);
  // Stable: members of a shell differ by rounding only, and keep one order.
  std::stable_sort(order.begin(), order.end(), [&](std::size_t x, std::size_t y) { return length[x] < length[y] - 1e-10; });
  q2.resize(static_cast<Eigen::Index>(found.size()));
  for (std::size_t n = 0; n < order.size(); ++n) {
    const Vector3i& g = found[order[n]];
    index.push_back(g);
    q.push_back(cell.reciprocal(kf + g.cast<double>()));
    q2[static_cast<Eigen::Index>(n)] = q.back().squaredNorm();
    for (int d = 0; d < 3; ++d) {
      reach[d] = std::max(reach[d], std::abs(g[d]));
      if (2 * reach[d] + 1 > fft.dims()[d]) throw Error("the FFT grid is too small for the cutoff");
    }
    grid.push_back(fft.index(g[0], g[1], g[2]));
  }
}

}  // namespace pw
