#include "ewald.hpp"

#include <cmath>

namespace pw {

double ewaldEnergy(const Cell& cell, const std::vector<Vector3d>& r, const std::vector<double>& z, double eta,
                   EwaldDerivatives* d) {
  // Equal effort in both sums; both stop where exp(-x^2) reaches 1e-17.
  if (eta <= 0) eta = kPi / std::pow(cell.volume, 2.0 / 3.0);
  const double root = std::sqrt(eta), x = 6.3;
  const double rmax = x / root, gmax = 2 * root * x;
  const std::size_t n = r.size();
  double total = 0, square = 0, sum = 0;
  for (double q : z) { square += q * q; sum += q; }

  if (d) {
    d->forces.assign(n, Vector3d::Zero());
    d->strain.setZero();
  }
  // Pairs taken to their nearest images (in fractional coordinates) first.
  int m[3];
  for (int d = 0; d < 3; ++d) m[d] = static_cast<int>(std::ceil(rmax * cell.b.row(d).norm() / (2 * kPi) + 0.5));
  for (std::size_t i = 0; i < n; ++i)
    for (std::size_t j = 0; j < n; ++j) {
      Vector3d f = cell.fractional(r[i] - r[j]);
      for (int d = 0; d < 3; ++d) f[d] -= std::round(f[d]);
      double pair = 0;
      for (int a = -m[0]; a <= m[0]; ++a)
        for (int b = -m[1]; b <= m[1]; ++b)
          for (int c = -m[2]; c <= m[2]; ++c) {
            if (i == j && !a && !b && !c) continue;
            const Vector3d v = cell.cartesian(f + Vector3d(a, b, c));
            const double s = v.norm();
            if (s < 1e-6) throw Error("two atoms sit at the same place");
            if (s >= rmax) continue;
            const double w = std::erfc(root * s) / s;
            pair += w;
            if (d) {
              const Vector3d push = z[i] * z[j] * (w + 2 * root / std::sqrt(kPi) * std::exp(-eta * s * s)) / (s * s) * v;
              d->forces[i] += push;
              d->strain -= 0.5 * push * v.transpose();
            }
          }
      total += 0.5 * z[i] * z[j] * pair;
    }

  int g[3];
  for (int d = 0; d < 3; ++d) g[d] = static_cast<int>(std::ceil(gmax * cell.a.row(d).norm() / (2 * kPi)));
  double recip = 0;
  for (int a = -g[0]; a <= g[0]; ++a)
    for (int b = -g[1]; b <= g[1]; ++b)
      for (int c = -g[2]; c <= g[2]; ++c) {
        const Vector3d v = cell.reciprocal(Vector3d(a, b, c));
        const double g2 = v.squaredNorm();
        if ((!a && !b && !c) || g2 > gmax * gmax) continue;
        cplx s = 0;
        for (std::size_t i = 0; i < n; ++i) s += z[i] * std::polar(1.0, v.dot(r[i]));
        const double w = std::exp(-g2 / (4 * eta)) / g2;
        recip += std::norm(s) * w;
        if (d) {
          d->strain += 4 * kPi / cell.volume * std::norm(s) * w * (1 / (4 * eta) + 1 / g2) * v * v.transpose();
          for (std::size_t i = 0; i < n; ++i)
            d->forces[i] += 4 * kPi / cell.volume * w * z[i] * (std::conj(s) * std::polar(1.0, v.dot(r[i]))).imag() * v;
        }
      }
  recip *= 2 * kPi / cell.volume;
  const double background = kPi * sum * sum / (2 * cell.volume * eta);
  if (d) d->strain += (background - recip) * Eigen::Matrix3d::Identity();
  return total + recip - std::sqrt(eta / kPi) * square - background;
}

}  // namespace pw
