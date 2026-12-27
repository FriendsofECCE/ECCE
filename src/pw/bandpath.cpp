#include "bandpath.hpp"

#include <algorithm>
#include <chrono>

namespace pw {

std::vector<PathPoint> pathPoints(const Cell& cell, const std::vector<PathCorner>& corners) {
  std::vector<PathPoint> out;
  double distance = 0;
  for (std::size_t c = 0; c < corners.size(); ++c) {
    out.push_back({corners[c].f, distance, static_cast<int>(c)});
    if (c + 1 == corners.size() || corners[c].steps == 0) continue;
    const Vector3d way = corners[c + 1].f - corners[c].f;
    const double length = cell.reciprocal(way).norm();
    const int n = corners[c].steps;
    for (int i = 1; i < n; ++i) out.push_back({corners[c].f + way * i / n, distance + length * i / n, -1});
    distance += length;
  }
  return out;
}

BandsAt bandsAt(const PlaneWaveSystem& system, const Eigen::VectorXd& potential, const std::vector<Vector3d>& points, int bands,
                const std::vector<Shell>* shells) {
  BandsAt r;
  const int nk = static_cast<int>(points.size());
  r.bands.resize(nk);
  if (shells) r.share.resize(nk);
  std::vector<double> spent(nk);
  std::vector<char> done(nk, 0);             // not vector<bool>: threads write to it
  std::vector<std::string> failure(nk);
  const bool overK = nk >= threads();
#pragma omp parallel for schedule(dynamic) if (overK)
  for (int k = 0; k < nk; ++k) try {
    Hamiltonian h = system.hamiltonian(points[k]);
    h.setPotential(potential);
    // Two bands more, held to a looser accuracy: the last wanted band may
    // belong to a degenerate set that ends above it.
    const Eigen::Index calculated = std::min<Eigen::Index>(bands + 2, h.kinetic().size());
    Eigen::MatrixXcd psi = system.startingBands(h, static_cast<int>(calculated));
    Eigen::VectorXd e;
    done[k] = davidson(h, calculated, std::min<Eigen::Index>(bands, calculated), 1e-10, 200, psi, e).converged;
    if (e.size() < bands) throw Error("fewer plane waves than bands: raise the cutoff");
    r.bands[k] = e.head(bands);
    if (shells) {
      const auto start = std::chrono::steady_clock::now();
      r.share[k] = shares(system, h, *shells, psi, e, bands);
      spent[k] = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }
  } catch (const std::exception& e) { failure[k] = e.what(); }
  for (const std::string& f : failure) if (!f.empty()) throw Error(f);
  for (const double x : spent) r.shareSeconds += x;
  r.converged.assign(done.begin(), done.end());
  return r;
}

BandPath bandsAlong(const PlaneWaveSystem& system, const Eigen::VectorXd& potential,
                    const std::vector<PathCorner>& corners, int bands) {
  const auto start = std::chrono::steady_clock::now();
  BandPath r;
  r.points = pathPoints(system.crystal().cell, corners);
  std::vector<Vector3d> at;
  for (const PathPoint& p : r.points) at.push_back(p.f);
  static_cast<BandsAt&>(r) = bandsAt(system, potential, at, bands);
  r.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  return r;
}

BandEdges bandEdges(const std::vector<Eigen::VectorXd>& bands, int occupied) {
  BandEdges r;
  for (std::size_t k = 0; k < bands.size(); ++k) {
    const double filled = bands[k][occupied - 1], empty = bands[k][occupied];
    if (!k || filled > r.top) { r.top = filled; r.topAt = k; }
    if (!k || empty < r.bottom) { r.bottom = empty; r.bottomAt = k; }
    if (!k || empty - filled < r.direct) { r.direct = empty - filled; r.directAt = k; }
  }
  return r;
}

}  // namespace pw
