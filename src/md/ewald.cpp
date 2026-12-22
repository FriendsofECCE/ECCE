#include "ewald.hpp"

#include <algorithm>

#include "units.hpp"

namespace md {

double ewald_alpha(double cutoff, double accuracy) { return std::sqrt(-std::log(accuracy)) / cutoff; }
double ewald_kmax(double cutoff, double accuracy) { return -2.0 * std::log(accuracy) / cutoff; }

ErfTable::ErfTable(double alpha, double rmax) {
  const int n = 2048;
  const double smax = rmax * rmax, h = smax / n;
  inv_ = 1.0 / h;
  const double pref = 2.0 * alpha / std::sqrt(kPi);
  auto value = [&](double s, double& g, double& d) {
    const double a2s = alpha * alpha * s;
    if (a2s < 1e-2) {
      // Series; the closed form of the derivative cancels here.
      double t = 1, sum = 0, dsum = 0;
      for (int k = 0; k < 8; ++k) {
        sum += t / (2 * k + 1);
        dsum -= t / (2 * k + 3);
        t *= -a2s / (k + 1);
      }
      g = pref * sum;
      d = pref * alpha * alpha * dsum;
      return;
    }
    const double r = std::sqrt(s);
    g = std::erf(alpha * r) / r;
    d = (pref * std::exp(-a2s) - g) / (2.0 * s);
  };
  c_.resize(4 * static_cast<size_t>(n + 1));
  double g0, d0;
  value(0, g0, d0);
  // One piece more than needed: s may equal smax.
  for (int i = 0; i <= n; ++i) {
    double g1, d1;
    value((i + 1) * h, g1, d1);
    double* c = &c_[4 * static_cast<size_t>(i)];
    c[0] = g0;
    c[1] = h * d0;
    c[2] = 3 * (g1 - g0) - h * (2 * d0 + d1);
    c[3] = 2 * (g0 - g1) + h * (d0 + d1);
    g0 = g1;
    d0 = d1;
  }
}

void EwaldReciprocal::setup(const Vec3& box) {
  if (box.x == box_.x && box.y == box_.y && box.z == box_.z) return;
  box_ = box;
  rows_.clear();
  ks_.clear();
  for (int k = 0; k < 3; ++k) n_[k] = static_cast<int>(std::floor(kmax_ * box[k] / (2.0 * kPi)));
  // Half of k space; the other half is the complex conjugate.
  for (int nx = 0; nx <= n_[0]; ++nx)
    for (int ny = nx ? -n_[1] : 0; ny <= n_[1]; ++ny) {
      Row row{nx, ny, ks_.size(), 0};
      for (int nz = (nx || ny) ? -n_[2] : 1; nz <= n_[2]; ++nz) {
        const Vec3 k{2 * kPi * nx / box.x, 2 * kPi * ny / box.y, 2 * kPi * nz / box.z};
        const double k2 = dot(k, k);
        if (k2 > kmax_ * kmax_) continue;
        // Both halves: 2 * (2 pi / V) exp(-k^2/4 alpha^2) / k^2
        ks_.push_back({nz, k, kCoulomb * 4.0 * kPi / (box.x * box.y * box.z) *
                                  std::exp(-k2 / (4 * alpha_ * alpha_)) / k2});
      }
      row.last = ks_.size();
      if (row.last > row.first) rows_.push_back(row);
    }
}

void EwaldReciprocal::add(const System& s, const NeighborList&, ForceResult& out) {
  setup(s.box);
  // Only charged atoms take part.
  std::vector<int> idx;
  for (size_t i = 0; i < s.size(); ++i) if (s.charge[i] != 0) idx.push_back(static_cast<int>(i));
  const long n = static_cast<long>(idx.size());
  std::vector<double> q(n);
  double qsum = 0, q2 = 0;
  for (long i = 0; i < n; ++i) { q[i] = s.charge[idx[i]]; qsum += q[i]; q2 += q[i] * q[i]; }

  for (int d = 0; d < 3; ++d) {
    for (auto& p : phase_[d]) p.resize(static_cast<size_t>(n_[d] + 1) * n);
    double* c = phase_[d][0].data();
    double* sn = phase_[d][1].data();
    for (long i = 0; i < n; ++i) {
      const double a = 2 * kPi * s.x[idx[i]][d] / s.box[d];
      const double c1 = std::cos(a), s1 = std::sin(a);
      c[i] = 1;
      sn[i] = 0;
      for (int m = 1; m <= n_[d]; ++m) {
        const double cp = c[(m - 1) * n + i], sp = sn[(m - 1) * n + i];
        c[m * n + i] = cp * c1 - sp * s1;
        sn[m * n + i] = sp * c1 + cp * s1;
      }
    }
  }

  const double inv4a2 = 1.0 / (4 * alpha_ * alpha_);
  ThreadSums sums;
  tf_.prepare(s.size());
#pragma omp parallel
  {
    double energy = 0, wx = 0, wy = 0, wz = 0;
    Vec3* f = tf_.mine();
    std::vector<double> cxy(n), sxy(n), ck(n), sk(n), gx(n, 0.0), gy(n, 0.0), gz(n, 0.0);
#pragma omp for schedule(static, 1)
    for (long r = 0; r < static_cast<long>(rows_.size()); ++r) {
      const Row& row = rows_[r];
      const double* cx = &phase_[0][0][row.nx * n];
      const double* sx = &phase_[0][1][row.nx * n];
      const double* cy = &phase_[1][0][std::abs(row.ny) * n];
      const double* sy = &phase_[1][1][std::abs(row.ny) * n];
      const double my = row.ny < 0 ? -1 : 1;
      for (long i = 0; i < n; ++i) {
        cxy[i] = q[i] * (cx[i] * cy[i] - my * sx[i] * sy[i]);
        sxy[i] = q[i] * (sx[i] * cy[i] + my * cx[i] * sy[i]);
      }
      for (size_t m = row.first; m < row.last; ++m) {
        const K& kv = ks_[m];
        const double* cz = &phase_[2][0][std::abs(kv.nz) * n];
        const double* sz = &phase_[2][1][std::abs(kv.nz) * n];
        const double mz = kv.nz < 0 ? -1 : 1;
        double re = 0, im = 0;
#pragma omp simd reduction(+ : re, im)
        for (long i = 0; i < n; ++i) {
          ck[i] = cxy[i] * cz[i] - mz * sxy[i] * sz[i];
          sk[i] = sxy[i] * cz[i] + mz * cxy[i] * sz[i];
          re += ck[i];
          im += sk[i];
        }
        const double e = kv.a * (re * re + im * im);
        energy += e;
        const double k2 = dot(kv.k, kv.k), w = 2.0 * (1.0 / k2 + inv4a2);
        wx += e * (1 - w * kv.k.x * kv.k.x);
        wy += e * (1 - w * kv.k.y * kv.k.y);
        wz += e * (1 - w * kv.k.z * kv.k.z);
        const double ar = 2 * kv.a * re, ai = 2 * kv.a * im;
        const double kx = kv.k.x, ky = kv.k.y, kz = kv.k.z;
#pragma omp simd
        for (long i = 0; i < n; ++i) {
          const double g = ar * sk[i] - ai * ck[i];
          gx[i] += g * kx;
          gy[i] += g * ky;
          gz[i] += g * kz;
        }
      }
    }
    for (long i = 0; i < n; ++i) f[idx[i]] += Vec3{gx[i], gy[i], gz[i]};
    sums.put(0, energy, wx, wy, wz);
    tf_.sum_into(out.f);
  }
  const double self = -kCoulomb * alpha_ / std::sqrt(kPi) * q2;
  // A charged cell: the background's energy goes as 1/V.
  const double back = -kCoulomb * kPi * qsum * qsum / (2 * alpha_ * alpha_ * s.volume());
  out.e.coulomb += sums.total(1) + self + back;
  out.virial += Vec3{sums.total(2) + back, sums.total(3) + back, sums.total(4) + back};
}

void DirectCoulomb::add(const System& s, const NeighborList&, ForceResult& out) {
  const long n = static_cast<long>(s.size());
  ThreadSums sums;
  tf_.prepare(s.size());
#pragma omp parallel
  {
    double energy = 0, wx = 0, wy = 0, wz = 0;
    Vec3* f = tf_.mine();
#pragma omp for schedule(static, 8)
    for (long i = 0; i < n; ++i) {
      if (s.charge[i] == 0) continue;
      Vec3 fi;
      for (long j = i + 1; j < n; ++j) {
        const Vec3 d = s.x[i] - s.x[j];
        const double ri2 = 1.0 / dot(d, d);
        const double e = kCoulomb * s.charge[i] * s.charge[j] * std::sqrt(ri2);
        if (s.charge[j] == 0) continue;
        const Vec3 fp = (e * ri2) * d;
        energy += e;
        wx += fp.x * d.x; wy += fp.y * d.y; wz += fp.z * d.z;
        fi += fp;
        f[j] -= fp;
      }
      f[i] += fi;
    }
    sums.put(0, energy, wx, wy, wz);
    tf_.sum_into(out.f);
  }
  out.e.coulomb += sums.total(1);
  out.virial += Vec3{sums.total(2), sums.total(3), sums.total(4)};
}

}  // namespace md
