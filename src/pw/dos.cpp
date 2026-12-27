#include "dos.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>

#include "bandpath.hpp"

namespace pw {

Tetrahedra::Tetrahedra(const Cell& cell, const std::array<int, 3>& n,
                       const std::vector<Eigen::VectorXd>& bands, const std::vector<int>& where) {
  each_ = 2.0 / (6.0 * static_cast<double>(where.size()));
  for (const auto& t : tetrahedronCorners(cell, n))
    for (Eigen::Index b = 0; b < bands[0].size(); ++b) {
      std::array<double, 4> level;
      for (int v = 0; v < 4; ++v) level[v] = bands[where[t[v]]][b];
      std::sort(level.begin(), level.end());
      levels_.push_back(level);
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
  const std::vector<SymmetryOperation> kept = keepingPoints(system.operations(), all);
  std::vector<int> star;
  const std::vector<KPoint> points = irreducible(all, kept, &star);
  for (int& w : where) w = star[w];
  std::vector<Vector3d> at;
  for (const KPoint& p : points) at.push_back(p.f);
  const Crystal& crystal = system.crystal();
  const int spins = system.spins();
  const double electrons = crystal.electrons(), each = 2.0 / spins;
  const std::vector<Shell> parts = o.projected ? shells(crystal) : std::vector<Shell>();
  std::vector<BandsAt> levels;               // by spin
  std::vector<Tetrahedra> tetrahedra;
  for (int s = 0; s < spins; ++s) {
    levels.push_back(bandsAt(system, s ? scf.potentialDown : scf.potential, at, bands, o.projected ? &parts : nullptr));
    tetrahedra.emplace_back(crystal.cell, o.grid, levels[s].bands, where);
  }
  // Of one spin, or of both electrons of a level.
  const auto statesOf = [&](int s, double x) {
    if (o.width <= 0) return tetrahedra[s].states(x) * each / 2;
    const auto& e = levels[s].bands;
    double n = 0;
    for (std::size_t k = 0; k < e.size(); ++k)
      for (Eigen::Index b = 0; b < e[k].size(); ++b) n += each * points[k].weight * occupation(Smearing::Gaussian, (x - e[k][b]) / o.width);
    return n;
  };
  const auto states = [&](double x) { return spins == 2 ? statesOf(0, x) + statesOf(1, x) : statesOf(0, x); };

  Dos r;
  r.points = o.grid[0] * o.grid[1] * o.grid[2];
  r.calculated = static_cast<int>(points.size());
  r.bands = bands;
  double lowest = 1e300, highest = -1e300;
  r.complete = 1e300;
  for (const BandsAt& l : levels) {
    r.unconverged += static_cast<int>(std::count(l.converged.begin(), l.converged.end(), false));
    for (const Eigen::VectorXd& x : l.bands) {
      lowest = std::min(lowest, x[0]);
      highest = std::max(highest, x[bands - 1]);
      r.complete = std::min(r.complete, x[bands - 1]);
    }
  }
  std::array<double, 2> zero{};              // of each spin: with a fixed moment they have levels of their own
  if (system.metal()) {
    const auto level = [&](double wanted, const std::function<double(double)>& count) {
      double low = lowest - 10 * o.width, high = highest + 10 * o.width;
      for (int i = 0; i < 60; ++i) {
        const double mid = 0.5 * (low + high);
        (count(mid) < wanted ? low : high) = mid;
      }
      return 0.5 * (low + high);
    };
    const auto moment = system.options().totalMoment;
    if (spins == 2 && moment) {
      r.fermi = level(0.5 * (electrons + *moment), [&](double x) { return statesOf(0, x); });
      r.fermiDown = level(0.5 * (electrons - *moment), [&](double x) { return statesOf(1, x); });
    } else r.fermi = r.fermiDown = level(electrons, states);
    const auto near = [&](int s, double x) { return (statesOf(s, x + 0.5 * o.step) - statesOf(s, x - 0.5 * o.step)) / o.step; };
    r.atFermi = spins == 2 ? near(0, r.fermi) + near(1, r.fermiDown) : near(0, r.fermi);
    zero = {scf.fermi, spins == 2 ? scf.fermiDown : scf.fermi};
    r.atZero = spins == 2 ? statesOf(0, zero[0]) + statesOf(1, zero[1]) : statesOf(0, zero[0]);
  } else {
    r.top = -1e300;
    r.bottom = 1e300;
    for (int s = 0; s < spins; ++s) {
      const int filled = system.occupied(s);   // a spin can be without electrons
      double top = lowest - 1, bottom = 1e300;
      for (const Eigen::VectorXd& x : levels[s].bands) {
        if (filled) top = std::max(top, x[filled - 1]);
        bottom = std::min(bottom, x[filled]);
      }
      // The gap of this spin: with a fixed moment a filled level of one can lie above an empty one of the other.
      zero[s] = 0.5 * (top + bottom);
      if (filled) r.top = std::max(r.top, top);
      r.bottom = std::min(r.bottom, bottom);
      r.atZero += statesOf(s, zero[s]);
    }
  }
  const double origin = system.metal() ? scf.fermi : r.top;
  const double margin = std::max(1 / kHartreeEv, 4 * o.width);
  const double low = o.range ? origin + (*o.range)[0] : lowest - margin, high = o.range ? origin + (*o.range)[1] : r.complete;
  // Whole multiples of the step, so that the tables of two runs have the same energies.
  const long first = std::lround(std::floor(low / o.step)), last = std::lround(std::floor(high / o.step + 1e-6));
  const long n = last - first + 1;
  if (n < 2) throw Error("dos: no energies in the range");
  if (n > 100000) throw Error("dos_step is too small for the range: more than 100000 energies");
  r.energy.resize(n);
  for (long i = 0; i < n; ++i) r.energy[i] = static_cast<double>(first + i) * o.step;
  const auto half = [&](long i) { return (static_cast<double>(first) + 0.5 * static_cast<double>(i - 1)) * o.step; };
  for (int s = 0; s < spins; ++s) {
    std::vector<double> below(2 * n + 1);    // at every half step
#pragma omp parallel for schedule(dynamic, 8)
    for (long i = 0; i <= 2 * n; ++i) below[i] = statesOf(s, half(i));
    // The mean over a step, not the value at the point: no narrow band can fall between two energies.
    r.spin[s].dos.resize(n);
    r.spin[s].integral.resize(n);
    for (long i = 0; i < n; ++i) {
      r.spin[s].integral[i] = below[2 * i + 1];
      r.spin[s].dos[i] = (below[2 * i + 2] - below[2 * i]) / o.step;
    }
  }
  r.dos = r.spin[0].dos;
  r.integral = r.spin[0].integral;
  if (spins == 2)
    for (long i = 0; i < n; ++i) { r.dos[i] += r.spin[1].dos[i]; r.integral[i] += r.spin[1].integral[i]; }

  if (o.projected) {
    const auto started = std::chrono::steady_clock::now();
    const Levels grid{crystal.cell, o.grid, where, points, o.width};
    r.shells = parts;
    // A column per site and shell; the last one is what no orbital holds.
    std::vector<Eigen::Index> column;
    for (const Shell& p : parts) {
      const std::string name = o.sites.empty() ? crystal.species[crystal.atoms[p.atom].species].name : o.sites[p.atom];
      const std::string label = crystal.species[crystal.atoms[p.atom].species].pseudo.element + "/" + name + "/" + "spdf"[p.l];
      const auto found = std::find(r.labels.begin(), r.labels.end(), label);
      column.push_back(found - r.labels.begin());
      if (found == r.labels.end()) r.labels.push_back(label);
    }
    const Eigen::Index columns = static_cast<Eigen::Index>(r.labels.size());
    double rest = 0, filled = 0;
    for (int s = 0; s < spins; ++s) {
      std::vector<Eigen::MatrixXd> atoms, sites;
      for (const Eigen::MatrixXd& share : levels[s].share) {
        atoms.push_back(overStar(kept, parts, share));
        Eigen::MatrixXd site = Eigen::MatrixXd::Zero(columns + 1, bands);
        for (std::size_t p = 0; p < parts.size(); ++p) site.row(column[p]) += atoms.back().row(static_cast<Eigen::Index>(p));
        site.row(columns) = 1 - site.topRows(columns).colwise().sum().array();
        sites.push_back(std::move(site));
      }
      r.spin[s].held = 0.5 * each * statesBelow(grid, levels[s].bands, atoms, zero[s], 1, 1).row(0).transpose();
      const Eigen::MatrixXd below = 0.5 * each * statesBelow(grid, levels[s].bands, sites, half(0), 0.5 * o.step, 2 * n + 1);
      r.spin[s].parts.resize(n, columns + 1);
      for (long i = 0; i < n; ++i) r.spin[s].parts.row(i) = (below.row(2 * i + 2) - below.row(2 * i)) / o.step;
      filled += statesOf(s, zero[s]);
      rest += statesOf(s, zero[s]) - r.spin[s].held.sum();
    }
    r.spilled = filled > 0 ? rest / filled : 0;
    r.projectionSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    for (const BandsAt& l : levels) r.projectionSeconds += l.shareSeconds / std::min<double>(threads(), static_cast<double>(points.size()));
  }
  r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  return r;
}

}  // namespace pw
