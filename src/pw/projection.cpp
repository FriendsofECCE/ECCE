#include "projection.hpp"

#include <Eigen/Eigenvalues>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace pw {

std::vector<Shell> shells(const Crystal& crystal) {
  std::vector<Shell> out;
  for (std::size_t a = 0; a < crystal.atoms.size(); ++a)
    for (int l = 0; l <= 3; ++l) {
      const auto& o = crystal.species[crystal.atoms[a].species].pseudo.orbitals;
      if (std::any_of(o.begin(), o.end(), [l](const AtomicOrbital& x) { return x.l == l; })) out.push_back({static_cast<int>(a), l});
    }
  return out;
}

void meanOfDegenerate(const Eigen::VectorXd& energies, Eigen::MatrixXd& share) {
  // Divided at the widest gap until each set is narrow: a row of close levels in a large
  // cell is not one set, and no degenerate set is divided before its neighbours are.
  std::vector<std::array<Eigen::Index, 2>> sets{{0, share.cols()}};
  while (!sets.empty()) {
    const auto [b, end] = sets.back();
    sets.pop_back();
    if (end - b < 2) continue;
    if (energies[end - 1] - energies[b] < 1e-5) {
      const Eigen::VectorXd mean = share.middleCols(b, end - b).rowwise().mean();
      share.middleCols(b, end - b).colwise() = mean;
      continue;
    }
    Eigen::Index cut = b + 1;
    for (Eigen::Index i = b + 2; i < end; ++i)
      if (energies[i] - energies[i - 1] > energies[cut] - energies[cut - 1]) cut = i;
    sets.push_back({b, cut});
    sets.push_back({cut, end});
  }
}

Eigen::MatrixXd shares(const PlaneWaveSystem& system, const Hamiltonian& h, const std::vector<Shell>& shells,
                       const Eigen::MatrixXcd& psi, const Eigen::VectorXd& energies, int bands) {
  const Crystal& crystal = system.crystal();
  Eigen::MatrixXcd phi = h.atomicOrbitals(crystal, system.tables());
  std::vector<int> row;                      // of each orbital
  for (std::size_t a = 0; a < crystal.atoms.size(); ++a) {
    const Pseudopotential& pp = crystal.species[crystal.atoms[a].species].pseudo;
    for (const AtomicOrbital& o : pp.orbitals) {
      // The orthogonal orbitals depend on the lengths of the others, so all start with norm 1.
      double norm = 0;
      for (std::size_t i = 0; i < o.rchi.size(); ++i) norm += o.rchi[i] * o.rchi[i] * pp.rab[i];
      const auto s = std::find_if(shells.begin(), shells.end(), [&](const Shell& x) { return x.atom == static_cast<int>(a) && x.l == o.l; });
      for (int m = 0; m <= 2 * o.l; ++m) {
        phi.col(static_cast<Eigen::Index>(row.size())) /= std::sqrt(norm);
        row.push_back(static_cast<int>(s - shells.begin()));
      }
    }
  }
  const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXcd> overlap(phi.adjoint() * phi);
  const Eigen::VectorXd& s = overlap.eigenvalues();
  // A combination of nearly no length holds nothing the others do not.
  Eigen::VectorXd root(s.size());
  for (Eigen::Index i = 0; i < s.size(); ++i) root[i] = s[i] > 1e-8 * s[s.size() - 1] ? 1 / std::sqrt(s[i]) : 0;
  const Eigen::MatrixXcd inner = phi.adjoint() * psi;
  const Eigen::MatrixXcd onto = overlap.eigenvectors() * (root.asDiagonal() * (overlap.eigenvectors().adjoint() * inner));
  Eigen::MatrixXd all = Eigen::MatrixXd::Zero(static_cast<Eigen::Index>(shells.size()), psi.cols());
  for (Eigen::Index b = 0; b < psi.cols(); ++b)
    for (std::size_t i = 0; i < row.size(); ++i) all(row[i], b) += std::norm(onto(static_cast<Eigen::Index>(i), b));
  meanOfDegenerate(energies, all);
  return all.leftCols(bands);
}

Eigen::MatrixXd overStar(const std::vector<SymmetryOperation>& operations, const std::vector<Shell>& shells, const Eigen::MatrixXd& share) {
  if (operations.empty()) return share;
  Eigen::MatrixXd out = Eigen::MatrixXd::Zero(share.rows(), share.cols());
  for (const SymmetryOperation& o : operations)
    for (std::size_t s = 0; s < shells.size(); ++s) {
      std::size_t to = 0;
      while (shells[to].atom != o.to[shells[s].atom] || shells[to].l != shells[s].l) ++to;
      out.row(static_cast<Eigen::Index>(s)) += share.row(static_cast<Eigen::Index>(to));
    }
  return out / static_cast<double>(operations.size());
}

std::vector<std::array<int, 4>> tetrahedronCorners(const Cell& cell, const std::array<int, 3>& n) {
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
  std::vector<std::array<int, 4>> out;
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
          out.push_back(t);
        }
  return out;
}

std::array<double, 4> cornerWeights(const std::array<double, 4>& c, double e) {
  if (e <= c[0]) return {0, 0, 0, 0};
  if (e >= c[3]) return {0.25, 0.25, 0.25, 0.25};
  if (e < c[1]) {
    const double x = e - c[0], a = x / (c[1] - c[0]), b = x / (c[2] - c[0]), d = x / (c[3] - c[0]), v = 0.25 * a * b * d;
    return {v * (4 - a - b - d), v * a, v * b, v * d};
  }
  if (e < c[2]) {
    const double c20 = c[2] - c[0], c30 = c[3] - c[0], c21 = c[2] - c[1], c31 = c[3] - c[1];
    const double x0 = e - c[0], x1 = e - c[1], x2 = c[2] - e, x3 = c[3] - e;
    const double p = 0.25 * x0 * x0 / (c30 * c20), q = 0.25 * x0 * x1 * x2 / (c30 * c21 * c20), r = 0.25 * x1 * x1 * x3 / (c31 * c21 * c30);
    return {p + (p + q) * x2 / c20 + (p + q + r) * x3 / c30, p + q + r + (q + r) * x2 / c21 + r * x3 / c31,
            (p + q) * x0 / c20 + (q + r) * x1 / c21, (p + q + r) * x0 / c30 + r * x1 / c31};
  }
  const double x = c[3] - e, a = x / (c[3] - c[0]), b = x / (c[3] - c[1]), d = x / (c[3] - c[2]), v = 0.25 * a * b * d;
  return {0.25 - v * a, 0.25 - v * b, 0.25 - v * d, 0.25 - v * (4 - a - b - d)};
}

Eigen::MatrixXd statesBelow(const Levels& levels, const std::vector<Eigen::VectorXd>& bands, const std::vector<Eigen::MatrixXd>& share,
                            double first, double step, long count) {
  const Eigen::Index parts = share[0].rows();
  const int nb = static_cast<int>(bands[0].size());
  // By rows of parts here: each level adds to neighbouring energies.
  // full: what is filled from this energy on.
  Eigen::MatrixXd out = Eigen::MatrixXd::Zero(parts, count), full = Eigen::MatrixXd::Zero(parts, count + 1);
  const auto from = [&](double e) { return std::clamp<long>(static_cast<long>(std::ceil((e - first) / step)), 0, count); };
  const std::vector<std::array<int, 4>> corners = levels.width > 0 ? std::vector<std::array<int, 4>>() : tetrahedronCorners(levels.cell, levels.grid);
  const long items = levels.width > 0 ? static_cast<long>(bands.size()) : static_cast<long>(corners.size());
#pragma omp parallel
  {
    Eigen::MatrixXd mine = Eigen::MatrixXd::Zero(parts, count), filled = Eigen::MatrixXd::Zero(parts, count + 1);
#pragma omp for schedule(static)
    for (long i = 0; i < items; ++i)
      for (int b = 0; b < nb; ++b) {
        if (levels.width > 0) {
          const auto p = share[i].col(b) * levels.points[i].weight;
          const double e = bands[i][b], reach = 7 * levels.width;
          const long end = from(e + reach);
          for (long n = from(e - reach); n < end; ++n)
            mine.col(n) += p * occupation(Smearing::Gaussian, (first + static_cast<double>(n) * step - e) / levels.width);
          filled.col(end) += p;
          continue;
        }
        std::array<int, 4> at;
        for (int v = 0; v < 4; ++v) at[v] = levels.where[corners[i][v]];
        std::sort(at.begin(), at.end(), [&](int x, int y) { return bands[x][b] < bands[y][b]; });
        std::array<double, 4> c;
        for (int v = 0; v < 4; ++v) c[v] = bands[at[v]][b];
        const long end = from(c[3]);
        for (long n = from(c[0]); n < end; ++n) {
          const auto w = cornerWeights(c, first + static_cast<double>(n) * step);
          for (int v = 0; v < 4; ++v) mine.col(n) += w[v] * share[at[v]].col(b);
        }
        for (int v = 0; v < 4; ++v) filled.col(end) += 0.25 * share[at[v]].col(b);
      }
#pragma omp critical
    { out += mine; full += filled; }
  }
  for (long n = 0; n < count; ++n) {
    if (n) full.col(n) += full.col(n - 1);
    out.col(n) += full.col(n);
  }
  const double each = 2.0 / (levels.width > 0 ? 1.0 : static_cast<double>(corners.size()));
  return each * out.transpose();
}

}  // namespace pw
