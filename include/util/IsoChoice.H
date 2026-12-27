/**
 * @file
 * Starting isovalues chosen from the computed grid (#1559): the value that
 * encloses a fraction of an orbital (|psi|^2) or of the density, and the
 * value just below the lowest density along the drawn bonds.  The grid is
 * uniform, so the volume element cancels from every fraction.
 */
#ifndef ISOCHOICE_HH
#define ISOCHOICE_HH

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <vector>

namespace IsoChoice {

/** Weight of one grid value: psi^2 for an orbital, rho (never negative) for a density. */
inline double weight(double v, bool squared)
{
   return squared ? v * v : std::max(0.0, v);
}

/**
 * The isovalue v such that the points with |f| >= v hold `fraction` of the
 * total weight.  0 when the grid holds no weight.
 */
inline double enclosing(const float *f, size_t n, double fraction, bool squared)
{
   std::vector<float> a(n);
   double total = 0.0;
   for (size_t i = 0; i < n; i++) {
      a[i] = squared ? std::fabs(f[i]) : std::max(0.0f, f[i]);
      total += weight(a[i], squared);
   }
   if (total <= 0.0) return 0.0;
   std::sort(a.begin(), a.end(), std::greater<float>());
   const double want = fraction * total;
   double sum = 0.0;
   for (size_t i = 0; i < n; i++) {
      sum += weight(a[i], squared);
      if (sum >= want) return a[i];
   }
   return a.empty() ? 0.0 : a.back();
}

/** Fraction of the total weight at points with |f| >= iso. */
inline double enclosedFraction(const float *f, size_t n, double iso, bool squared)
{
   double total = 0.0, in = 0.0;
   for (size_t i = 0; i < n; i++) {
      const double w = weight(f[i], squared);
      total += w;
      if ((squared ? std::fabs(f[i]) : f[i]) >= iso) in += w;
   }
   return total > 0.0 ? in / total : 0.0;
}

/**
 * Trilinear value at p on a grid of dims[0..2] points from origin to corner,
 * x fastest (SingleGrid's order).  Outside the box the nearest face counts.
 */
inline double sample(const float *f, const int dims[3], const double origin[3],
                     const double corner[3], const double p[3])
{
   int i0[3];
   double t[3];
   for (int k = 0; k < 3; k++) {
      const double span = corner[k] - origin[k];
      double u = (dims[k] > 1 && span != 0.0)
                 ? (p[k] - origin[k]) / span * (dims[k] - 1) : 0.0;
      u = std::min(std::max(u, 0.0), double(std::max(0, dims[k] - 1)));
      i0[k] = std::min(int(u), std::max(0, dims[k] - 2));
      t[k] = dims[k] > 1 ? u - i0[k] : 0.0;
   }
   double v = 0.0;
   for (int c = 0; c < 8; c++) {
      int idx[3];
      double w = 1.0;
      for (int k = 0; k < 3; k++) {
         const int up = (c >> k) & 1;
         idx[k] = std::min(i0[k] + up, dims[k] - 1);
         w *= up ? t[k] : 1.0 - t[k];
      }
      if (w == 0.0) continue;
      v += w * f[idx[0] + size_t(dims[0]) * (idx[1] + size_t(dims[1]) * idx[2])];
   }
   return v;
}

/**
 * The lowest value along the segment a-b, sampled four times finer than
 * the grid spacing.
 */
inline double segmentMinimum(const float *f, const int dims[3],
                             const double origin[3], const double corner[3],
                             const double a[3], const double b[3])
{
   double len = 0.0, h = 1e30;
   for (int k = 0; k < 3; k++) {
      len += (b[k] - a[k]) * (b[k] - a[k]);
      if (dims[k] > 1) h = std::min(h, std::fabs(corner[k] - origin[k]) / (dims[k] - 1));
   }
   len = std::sqrt(len);
   const int steps = std::max(8, int(4.0 * len / std::max(h, 1e-6)));
   double lo = 1e300;
   for (int s = 0; s <= steps; s++) {
      const double u = double(s) / steps;
      const double p[3] = {a[0] + u * (b[0] - a[0]), a[1] + u * (b[1] - a[1]),
                           a[2] + u * (b[2] - a[2])};
      lo = std::min(lo, sample(f, dims, origin, corner, p));
   }
   return lo;
}

/** Share of the lowest bond density the "Show the bonds" value sits at. */
const double BOND_SHARE = 0.9;

}  // namespace IsoChoice

#endif
