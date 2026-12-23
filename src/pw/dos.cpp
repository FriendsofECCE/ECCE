#include "dos.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "bandpath.hpp"

namespace pw {

Tetrahedra::Tetrahedra(const Cell& cell, const std::array<int, 3>& n,
                       const std::vector<Eigen::VectorXd>& bands, const std::vector<int>& where) {
  each_ = 2.0 / (6.0 * static_cast<double>(where.size()));
  // Six tetrahedra around the shortest diagonal of each little cell: long ones interpolate badly.
  int from = 0;
  double shortest = 1e300;
  for (int c = 0; c < 4; ++c) {
    Vector3d d;
    for (int i = 0; i < 3; ++i) d[i] = (c >> i & 1 ? -1.0 : 1.0) / n[i];
    const double length = cell.reciprocal(d).norm();
    if (length < shortest - 1e-9) { shortest = length; from = c; }
  }
  static const int order[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};
  for (int i = 0; i < n[0]; ++i)
    for (int j = 0; j < n[1]; ++j)
      for (int k = 0; k < n[2]; ++k)
        for (const auto& o : order) {
          std::array<int, 4> t;
          int corner = from;
          for (int v = 0; v < 4; ++v) {
            t[v] = (((i + (corner & 1)) % n[0]) * n[1] + (j + (corner >> 1 & 1)) % n[1]) * n[2] + (k + (corner >> 2 & 1)) % n[2];
            if (v < 3) corner ^= 1 << o[v];
          }
          for (Eigen::Index b = 0; b < bands[0].size(); ++b) {
            std::array<double, 4> level;
            for (int v = 0; v < 4; ++v) level[v] = bands[where[t[v]]][b];
            std::sort(level.begin(), level.end());
            levels_.push_back(level);
          }
        }
}

double Tetrahedra::states(double e) const {
  double sum = 0;
  for (const auto& c : levels_) {
    if (e <= c[0]) continue;
    if (e >= c[3]) sum += 1;
    else if (e < c[1]) sum += std::pow(e - c[0], 3) / ((c[1] - c[0]) * (c[2] - c[0]) * (c[3] - c[0]));
    else if (e < c[2]) {
      const double x = e - c[1], d = c[1] - c[0];
      sum += (d * d + 3 * d * x + 3 * x * x - (c[2] - c[0] + c[3] - c[1]) / ((c[2] - c[1]) * (c[3] - c[1])) * x * x * x) /
             ((c[2] - c[0]) * (c[3] - c[0]));
    } else sum += 1 - std::pow(c[3] - e, 3) / ((c[3] - c[0]) * (c[3] - c[1]) * (c[3] - c[2]));
  }
  return each_ * sum;
}

Dos densityOfStates(const PlaneWaveSystem& system, const ScfResult& scf, const DosOptions& o, int bands) {
  const auto start = std::chrono::steady_clock::now();
  std::vector<int> where;
  const std::vector<KPoint> all = monkhorstPack(o.grid, Vector3d::Zero(), &where);
  std::vector<int> star;
  const std::vector<KPoint> points = irreducible(all, keepingPoints(system.operations(), all), &star);
  for (int& w : where) w = star[w];
  std::vector<Vector3d> at;
  for (const KPoint& p : points) at.push_back(p.f);
  const BandsAt levels = bandsAt(system, scf.potential, at, bands);
  const auto& e = levels.bands;
  const double electrons = system.crystal().electrons();

  const Tetrahedra tetrahedra(system.crystal().cell, o.grid, e, where);
  const auto states = [&](double x) {
    if (o.width <= 0) return tetrahedra.states(x);
    double n = 0;
    for (std::size_t k = 0; k < e.size(); ++k)
      for (Eigen::Index b = 0; b < e[k].size(); ++b) n += 2 * points[k].weight * occupation(Smearing::Gaussian, (x - e[k][b]) / o.width);
    return n;
  };

  Dos r;
  r.points = o.grid[0] * o.grid[1] * o.grid[2];
  r.calculated = static_cast<int>(points.size());
  r.bands = bands;
  r.unconverged = static_cast<int>(std::count(levels.converged.begin(), levels.converged.end(), false));
  double lowest = 1e300, highest = -1e300;
  r.complete = 1e300;
  for (const Eigen::VectorXd& x : e) {
    lowest = std::min(lowest, x[0]);
    highest = std::max(highest, x[bands - 1]);
    r.complete = std::min(r.complete, x[bands - 1]);
  }
  double zero;
  if (system.metal()) {
    double low = lowest - 10 * o.width, high = highest + 10 * o.width;
    for (int i = 0; i < 60; ++i) {
      const double mid = 0.5 * (low + high);
      (states(mid) < electrons ? low : high) = mid;
    }
    r.fermi = 0.5 * (low + high);
    r.atFermi = (states(r.fermi + 0.5 * o.step) - states(r.fermi - 0.5 * o.step)) / o.step;
    r.atZero = states(scf.fermi);
    zero = scf.fermi;
  } else {
    const BandEdges g = bandEdges(e, system.occupied());
    r.top = g.top;
    r.bottom = g.bottom;
    r.atZero = states(0.5 * (g.top + g.bottom));
    zero = g.top;
  }
  const double margin = std::max(1 / kHartreeEv, 4 * o.width);
  const double low = o.range ? zero + (*o.range)[0] : lowest - margin, high = o.range ? zero + (*o.range)[1] : r.complete;
  // Whole multiples of the step, so that the tables of two runs have the same energies.
  const long first = std::lround(std::floor(low / o.step)), last = std::lround(std::floor(high / o.step + 1e-6));
  const long n = last - first + 1;
  if (n < 2) throw Error("dos: no energies in the range");
  if (n > 100000) throw Error("dos_step is too small for the range: more than 100000 energies");
  r.energy.resize(n);
  r.dos.resize(n);
  r.integral.resize(n);
  std::vector<double> below(2 * n + 1);     // at every half step
#pragma omp parallel for schedule(dynamic, 8)
  for (long i = 0; i <= 2 * n; ++i) below[i] = states((static_cast<double>(first) + 0.5 * static_cast<double>(i - 1)) * o.step);
  // The mean over a step, not the value at the point: no narrow band can fall between two energies.
  for (long i = 0; i < n; ++i) {
    r.energy[i] = static_cast<double>(first + i) * o.step;
    r.integral[i] = below[2 * i + 1];
    r.dos[i] = (below[2 * i + 2] - below[2 * i]) / o.step;
  }
  r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  return r;
}

}  // namespace pw
