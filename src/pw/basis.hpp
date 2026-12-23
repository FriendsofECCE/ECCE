// Plane-wave sets: the G vectors of the density, and k+G of the wavefunctions.
#pragma once
#include <cmath>

#include "cell.hpp"
#include "fft.hpp"

namespace pw {

// G with |k+G|^2/2 <= cutoff, by increasing length.  k = 0 gives the density set,
// whose first member is G = 0.
struct PlaneWaves {
  Vector3d k;                        // cartesian
  std::vector<Vector3i> index;       // G in units of the reciprocal vectors
  std::vector<Vector3d> q;           // k+G, cartesian
  Eigen::VectorXd q2;                // |k+G|^2
  std::vector<std::size_t> grid;     // where G sits in the FFT grid
  std::array<int, 3> reach{};        // largest |index| along each axis

  // choice: the cell whose lengths decide which G belong to the set and in what order.
  PlaneWaves(const Cell& cell, const Fft& fft, const Vector3d& kFractional, double cutoff, const Cell& choice);
  PlaneWaves(const Cell& cell, const Fft& fft, const Vector3d& kFractional, double cutoff)
      : PlaneWaves(cell, fft, kFractional, cutoff, cell) {}
  std::size_t size() const { return q.size(); }
};

// Values of f(|q|), f called once for neighbours of equal length: once per length in a sorted set.
template <class F>
Eigen::VectorXd onShells(const PlaneWaves& w, F f) {
  Eigen::VectorXd out(static_cast<Eigen::Index>(w.size()));
  std::vector<Eigen::Index> start;
  for (Eigen::Index i = 0; i < out.size(); ++i)
    if (start.empty() || std::fabs(w.q2[i] - w.q2[start.back()]) > 1e-9) start.push_back(i);
  start.push_back(out.size());
#pragma omp parallel for schedule(dynamic, 16)
  for (std::ptrdiff_t s = 0; s < static_cast<std::ptrdiff_t>(start.size()) - 1; ++s) {
    const double v = f(std::sqrt(w.q2[start[s]]));
    for (Eigen::Index i = start[s]; i < start[s + 1]; ++i) out[i] = v;
  }
  return out;
}

}  // namespace pw
