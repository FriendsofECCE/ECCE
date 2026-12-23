#include "cell.hpp"

#include <cmath>

namespace pw {

Cell::Cell(const Eigen::Matrix3d& rows) : a(rows) {
  volume = std::fabs(a.determinant());
  if (!(volume > 1e-6 * a.row(0).norm() * a.row(1).norm() * a.row(2).norm()))
    throw Error("the three lattice vectors lie in one plane");
  b = 2 * kPi * a.inverse().transpose();
}

std::vector<KPoint> monkhorstPack(const std::array<int, 3>& n, const Vector3d& shift, std::vector<int>* where) {
  std::vector<KPoint> out;
  // Points as whole numbers m = 2 (i + shift), k = m / 2n, so that k and -k
  // are recognised exactly.
  std::array<int, 3> s{};
  for (int d = 0; d < 3; ++d) s[d] = static_cast<int>(std::lround(2 * shift[d]));
  const double w = 1.0 / (static_cast<double>(n[0]) * n[1] * n[2]);
  std::vector<char> used(static_cast<std::size_t>(n[0]) * n[1] * n[2], 0);
  if (where) where->assign(used.size(), 0);
  auto at = [&](int i, int j, int k) { return (static_cast<std::size_t>(i) * n[1] + j) * n[2] + k; };
  for (int i = 0; i < n[0]; ++i)
    for (int j = 0; j < n[1]; ++j)
      for (int k = 0; k < n[2]; ++k) {
        if (used[at(i, j, k)]) continue;
        const int idx[3] = {i, j, k};
        int minus[3];
        KPoint p;
        for (int d = 0; d < 3; ++d) {
          minus[d] = ((-idx[d] - s[d]) % n[d] + n[d]) % n[d];
          p.f[d] = (2 * idx[d] + s[d]) / (2.0 * n[d]);
          if (p.f[d] > 0.5) p.f[d] -= 1;
        }
        const std::size_t m = at(minus[0], minus[1], minus[2]);
        p.weight = m == at(i, j, k) ? w : 2 * w;
        used[at(i, j, k)] = used[m] = 1;
        if (where) (*where)[at(i, j, k)] = (*where)[m] = static_cast<int>(out.size());
        out.push_back(p);
      }
  return out;
}

std::array<int, 3> fftDimensions(const Cell& cell, double cutoff) {
  const double gmax = std::sqrt(2 * cutoff);
  int bound[3];
  for (int d = 0; d < 3; ++d) bound[d] = static_cast<int>(gmax * cell.a.row(d).norm() / (2 * kPi)) + 1;
  int most[3] = {0, 0, 0};
  for (int i = -bound[0]; i <= bound[0]; ++i)
    for (int j = -bound[1]; j <= bound[1]; ++j)
      for (int k = -bound[2]; k <= bound[2]; ++k)
        if (cell.reciprocal(Vector3d(i, j, k)).squaredNorm() / 2 <= cutoff) {
          most[0] = std::max(most[0], std::abs(i));
          most[1] = std::max(most[1], std::abs(j));
          most[2] = std::max(most[2], std::abs(k));
        }
  std::array<int, 3> out{};
  for (int d = 0; d < 3; ++d)
    for (int n = 2 * most[d] + 1;; ++n) {
      int rest = n;
      for (int p : {2, 3, 5}) while (rest % p == 0) rest /= p;
      if (rest == 1) { out[d] = n; break; }
    }
  return out;
}

}  // namespace pw
