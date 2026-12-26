#include "vibration.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>

namespace pw {
namespace {

using Eigen::Matrix3d;
constexpr double kMassUnit = 1822.888486209;        // electron masses per u
constexpr double kWavenumber = 219474.6313632;      // cm-1 per Hartree

Matrix3d cartesian(const SymmetryOperation& o, const Cell& cell) {
  return cell.a.transpose() * o.w.cast<double>() * cell.a.transpose().inverse();
}

double wavenumber(double square) { return std::copysign(std::sqrt(std::fabs(square)), square) * kWavenumber; }

// Without symmetry the list of a system is empty.
std::vector<SymmetryOperation> withIdentity(const PlaneWaveSystem& system) {
  std::vector<SymmetryOperation> all = system.operations();
  if (all.empty()) {
    all.push_back({Eigen::Matrix3i::Identity(), Vector3d::Zero(), {}});
    for (std::size_t a = 0; a < system.crystal().atoms.size(); ++a) all[0].to.push_back(static_cast<int>(a));
  }
  return all;
}

struct Direction {
  Vector3d d;
  const SymmetryOperation* back = nullptr;   // turns d into -d; without one both are calculated
};

// Displacements of atom a whose images under the operations that leave it in place span space, with the fewest runs.
std::vector<Direction> directions(const std::vector<const SymmetryOperation*>& site, const Cell& cell) {
  std::vector<Vector3d> candidates{Vector3d::UnitX(), Vector3d::UnitY(), Vector3d::UnitZ()};
  for (int i = 0; i <= 1; ++i)
    for (int j = -1; j <= 1; ++j)
      for (int k = -1; k <= 1; ++k)
        if (i || j || k) candidates.push_back(cell.cartesian(Vector3d(i, j, k)).normalized());
  std::vector<Direction> out;
  Matrix3d sum = Matrix3d::Zero();
  int rank = 0;
  while (rank < 3) {
    Direction best;
    Matrix3d bestSum = sum;
    int bestRank = rank, bestKept = 0;
    for (const Vector3d& d : candidates) {
      Matrix3d s = Matrix3d::Zero();
      const SymmetryOperation* back = nullptr;
      int kept = 0;
      for (const SymmetryOperation* o : site) {
        const Vector3d u = cartesian(*o, cell) * d;
        s += u * u.transpose() / static_cast<double>(site.size());
        if ((u + d).norm() < 1e-4) back = o;
        kept += (u - d).norm() < 1e-4;
      }
      s += sum;
      const Vector3d own = Eigen::SelfAdjointEigenSolver<Matrix3d>(s).eigenvalues();
      const int r = static_cast<int>((own.array() > 0.05).count());
      const auto value = [](int rk, bool one, int k) { return std::array<int, 3>{rk, one, k}; };
      if (r > rank && value(r, back != nullptr, kept) > value(bestRank, best.back != nullptr, bestKept)) {
        best = {d, back};
        bestSum = s;
        bestRank = r;
        bestKept = kept;
      }
    }
    if (bestRank == rank) throw Error("vibrations: no set of displacements spans space");
    out.push_back(best);
    sum = bestSum;
    rank = bestRank;
  }
  return out;
}

}  // namespace

std::vector<Eigen::MatrixXcd> orbitalsAt(const PlaneWaveSystem& from, const ScfResult& r, const PlaneWaveSystem& to) {
  const std::vector<KPoint>&source = from.kpoints(), &target = to.kpoints();
  const Cell& cell = from.crystal().cell;
  const std::vector<SymmetryOperation> operations = withIdentity(from);
  std::vector<Eigen::MatrixXcd> out(target.size());
  const auto waves = [&](const PlaneWaveSystem& s, const KPoint& k) {
    return PlaneWaves(cell, s.fft(), k.f, s.options().cutoff, s.options().waveCell ? *s.options().waveCell : cell);
  };
  for (std::size_t t = 0; t < target.size(); ++t) {
    for (std::size_t s = 0; s < source.size() && !out[t].size(); ++s) {
      if (from.spinOf(s) != to.spinOf(t)) continue;
      for (const SymmetryOperation& o : operations) {
        const Eigen::Matrix3i turn = Eigen::Matrix3i(o.w.cast<double>().inverse().transpose().array().round().cast<int>());
        const Vector3d image = turn.cast<double>() * source[s].f;
        double sign = 0;
        for (double way : {1.0, -1.0}) {
          const Vector3d gap = way * image - target[t].f;
          if (!sign && (gap - Vector3d(gap.array().round())).norm() < 1e-6) sign = way;
        }
        if (!sign) continue;
        const PlaneWaves a = waves(from, source[s]), b = waves(to, target[t]);
        std::vector<Eigen::Index> number(to.fft().size(), -1);
        for (std::size_t i = 0; i < b.size(); ++i) number[b.grid[i]] = static_cast<Eigen::Index>(i);
        Eigen::MatrixXcd psi = Eigen::MatrixXcd::Zero(static_cast<Eigen::Index>(b.size()), r.psi[s].cols());
        for (std::size_t i = 0; i < a.size(); ++i) {
          const Vector3d q = turn.cast<double>() * (source[s].f + a.index[i].cast<double>());
          const Vector3i g = Vector3d((sign * q - target[t].f).array().round()).cast<int>();
          bool inside = true;
          for (int d = 0; d < 3; ++d) inside = inside && std::abs(g[d]) <= b.reach[d];
          const Eigen::Index at = inside ? number[to.fft().index(g[0], g[1], g[2])] : -1;
          if (at < 0) continue;
          psi.row(at) = r.psi[s].row(static_cast<Eigen::Index>(i)) * std::polar(1.0, -2 * kPi * q.dot(o.t));
          if (sign < 0) psi.row(at) = psi.row(at).conjugate().eval();
        }
        out[t] = std::move(psi);
        break;
      }
    }
    if (!out[t].size()) throw Error("vibrations: a k-point of a displaced structure is not in the set of the crystal");
  }
  return out;
}

std::vector<Vector3d> freeMolecule(const Crystal& crystal) {
  // Atoms of one molecule are linked by less than kLink; atoms of its images are farther than kGap, which no layer,
  // chain or molecular crystal is (there librations are vibrations of the crystal).
  constexpr double kLink = 3.0 / 0.529177210903, kGap = 4.5 / 0.529177210903;
  const std::size_t n = crystal.atoms.size();
  std::vector<Vector3d> images;   // the first is the cell itself
  images.push_back(Vector3d::Zero());
  for (int i = -2; i <= 2; ++i)
    for (int j = -2; j <= 2; ++j)
      for (int k = -2; k <= 2; ++k)
        if (i || j || k) images.push_back(crystal.cell.cartesian(Vector3d(i, j, k)));
  std::vector<Vector3d> at(n);
  std::vector<bool> placed(n, false);
  std::vector<std::size_t> chain;
  const auto inCell = [&](std::size_t a) {
    const Vector3d f = crystal.cell.fractional(crystal.atoms[a].r);
    return crystal.cell.cartesian(f - Vector3d(f.array().floor()));
  };
  if (n < 2) return {};
  at[0] = inCell(0);
  placed[0] = true;
  chain.push_back(0);
  for (std::size_t c = 0; c < chain.size(); ++c) {
    const Vector3d from = at[chain[c]];   // may lie outside the cell: the vector to the next atom is wrapped, not the atom
    for (std::size_t b = 0; b < n; ++b) {
      if (placed[b]) continue;
      Vector3d f = crystal.cell.fractional(crystal.atoms[b].r - from);
      f -= Vector3d(f.array().round());
      for (const Vector3d& t : images) {
        const Vector3d d = crystal.cell.cartesian(f) + t;
        if (d.norm() > kLink) continue;
        at[b] = from + d;
        placed[b] = true;
        chain.push_back(b);
        break;
      }
    }
  }
  if (chain.size() < n) return {};
  for (std::size_t a = 0; a < n; ++a)
    for (std::size_t b = 0; b < n; ++b)
      for (std::size_t t = 1; t < images.size(); ++t)
        if ((at[a] - at[b] - images[t]).norm() < kGap) return {};
  return at;
}

double atomicMass(const std::string& element) {
  // Standard atomic weights: those of the natural mixture of isotopes, as in a measured crystal.
  static const std::map<std::string, double> masses{
      {"H", 1.00794}, {"He", 4.002602}, {"Li", 6.941}, {"Be", 9.012182}, {"B", 10.811}, {"C", 12.0107}, {"N", 14.0067}, {"O", 15.9994},
      {"F", 18.9984032}, {"Ne", 20.1797}, {"Na", 22.98976928}, {"Mg", 24.3050}, {"Al", 26.9815386}, {"Si", 28.0855}, {"P", 30.973762},
      {"S", 32.065}, {"Cl", 35.453}, {"Ar", 39.948}, {"K", 39.0983}, {"Ca", 40.078}, {"Sc", 44.955912}, {"Ti", 47.867}, {"V", 50.9415},
      {"Cr", 51.9961}, {"Mn", 54.938045}, {"Fe", 55.845}, {"Co", 58.933195}, {"Ni", 58.6934}, {"Cu", 63.546}, {"Zn", 65.38}, {"Ga", 69.723},
      {"Ge", 72.64}, {"As", 74.92160}, {"Se", 78.96}, {"Br", 79.904}, {"Kr", 83.798}, {"Rb", 85.4678}, {"Sr", 87.62}, {"Y", 88.90585},
      {"Zr", 91.224}, {"Nb", 92.90638}, {"Mo", 95.96}, {"Tc", 98.0}, {"Ru", 101.07}, {"Rh", 102.90550}, {"Pd", 106.42}, {"Ag", 107.8682},
      {"Cd", 112.411}, {"In", 114.818}, {"Sn", 118.710}, {"Sb", 121.760}, {"Te", 127.60}, {"I", 126.90447}, {"Xe", 131.293}, {"Cs", 132.9054519},
      {"Ba", 137.327}, {"La", 138.90547}, {"Ce", 140.116}, {"Pr", 140.90765}, {"Nd", 144.242}, {"Pm", 145.0}, {"Sm", 150.36}, {"Eu", 151.964},
      {"Gd", 157.25}, {"Tb", 158.92535}, {"Dy", 162.500}, {"Ho", 164.93032}, {"Er", 167.259}, {"Tm", 168.93421}, {"Yb", 173.054},
      {"Lu", 174.9668}, {"Hf", 178.49}, {"Ta", 180.94788}, {"W", 183.84}, {"Re", 186.207}, {"Os", 190.23}, {"Ir", 192.217}, {"Pt", 195.084},
      {"Au", 196.966569}, {"Hg", 200.59}, {"Tl", 204.3833}, {"Pb", 207.2}, {"Bi", 208.98040}, {"Po", 209.0}, {"At", 210.0}, {"Rn", 222.0},
      {"Fr", 223.0}, {"Ra", 226.0}, {"Ac", 227.0}, {"Th", 232.03806}, {"Pa", 231.03588}, {"U", 238.02891}, {"Np", 237.0}, {"Pu", 244.0},
      {"Am", 243.0}, {"Cm", 247.0}, {"Bk", 247.0}, {"Cf", 251.0}, {"Es", 252.0}, {"Fm", 257.0}, {"Md", 258.0}, {"No", 259.0}, {"Lr", 262.0}};
  const auto found = masses.find(element);
  if (found == masses.end()) throw Error("vibrations: no mass for the element " + element);
  return found->second;
}

Vibrations vibrations(const PlaneWaveSystem& system, const ScfResult& scf, const VibrationOptions& o,
                      const std::function<void(const Displacement&)>& report) {
  const auto t0 = std::chrono::steady_clock::now();
  const Crystal& crystal = system.crystal();
  const std::vector<SymmetryOperation> operations = withIdentity(system);
  const int n = static_cast<int>(crystal.atoms.size());
  Vibrations out;
  for (const Atom& a : crystal.atoms) out.masses.push_back(atomicMass(crystal.species[a.species].pseudo.element));

  // One atom of each kind, and what is done to it.
  std::vector<bool> known(n, false);
  std::vector<std::pair<int, std::vector<Direction>>> plan;
  for (int a = 0; a < n; ++a) {
    if (known[a]) continue;
    std::vector<const SymmetryOperation*> site;
    for (const SymmetryOperation& s : operations) {
      known[s.to[a]] = true;
      if (s.to[a] == a) site.push_back(&s);
    }
    plan.emplace_back(a, directions(site, crystal.cell));
    for (const Direction& d : plan.back().second) out.displacements += d.back ? 1 : 2;
  }

  const auto forcesAt = [&](int atom, const Vector3d& by) {
    Crystal c = crystal;
    c.atoms[atom].r += by;
    ScfOptions options = system.options();
    if (!options.operations.empty()) options.operations = symmetryOperations(c);
    const PlaneWaveSystem moved(std::move(c), options);
    const std::vector<Eigen::MatrixXcd> psi = orbitalsAt(system, scf, moved);
    const ScfStart start{&system, &scf, &psi};
    const ScfResult r = moved.run({}, &start);
    if (!r.converged) throw Error("vibrations: the self-consistent field of a displaced structure did not converge");
    const Forces f = forces(moved, r);
    // With the net force put back: it is what the acoustic sum rule is measured by.
    Eigen::Matrix3Xd whole(3, n);
    for (int b = 0; b < n; ++b) whole.col(b) = f.total[b] + f.net / static_cast<double>(n);
    ++out.done;
    if (report) report({out.done, out.displacements, atom, by, r.iterations, static_cast<int>(moved.kpoints().size()) / moved.spins(),
                        std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count()});
    return whole;
  };
  const auto image = [&](const SymmetryOperation& s, const Eigen::Matrix3Xd& f) {
    Eigen::Matrix3Xd g(3, n);
    const Matrix3d r = cartesian(s, crystal.cell);
    for (int b = 0; b < n; ++b) g.col(s.to[b]) = r * f.col(b);
    return g;
  };

  Eigen::MatrixXd second = Eigen::MatrixXd::Zero(3 * n, 3 * n);   // Hartree/bohr^2
  Eigen::VectorXd count = Eigen::VectorXd::Zero(n);
  for (const auto& one : plan) {
    const int a = one.first;
    Eigen::MatrixXd gu = Eigen::MatrixXd::Zero(3 * n, 3);
    Matrix3d uu = Matrix3d::Zero();
    for (const Direction& d : one.second) {
      const Eigen::Matrix3Xd plus = forcesAt(a, o.step * d.d), minus = d.back ? image(*d.back, plus) : forcesAt(a, -o.step * d.d);
      const Eigen::Matrix3Xd slope = (minus - plus) / (2 * o.step);
      for (const SymmetryOperation& s : operations) {
        if (s.to[a] != a) continue;
        const Vector3d u = cartesian(s, crystal.cell) * d.d;
        const Eigen::Matrix3Xd g = image(s, slope);
        uu += u * u.transpose();
        gu += Eigen::Map<const Eigen::VectorXd>(g.data(), 3 * n) * u.transpose();
      }
    }
    const Eigen::MatrixXd column = gu * uu.inverse();
    for (const SymmetryOperation& s : operations) {
      const Matrix3d r = cartesian(s, crystal.cell);
      for (int b = 0; b < n; ++b) second.block<3, 3>(3 * s.to[b], 3 * s.to[a]) += r * column.middleRows<3>(3 * b) * r.transpose();
      count[s.to[a]] += 1;
    }
  }
  for (int a = 0; a < n; ++a) second.middleCols<3>(3 * a) /= count[a];
  second = ((second + second.transpose()) / 2).eval();

  double whole = 0;
  Eigen::MatrixXd shift(3 * n, 3);   // the crystal moved as a whole
  Eigen::VectorXd root(3 * n);
  for (int a = 0; a < n; ++a) {
    const double m = out.masses[a] * kMassUnit;
    whole += m;
    root.segment<3>(3 * a).setConstant(std::sqrt(m));
    shift.middleRows<3>(3 * a) = Matrix3d::Identity();
  }
  const Vector3d left = Eigen::SelfAdjointEigenSolver<Matrix3d>(Matrix3d(shift.transpose() * second * shift / whole)).eigenvalues();
  for (int d = 0; d < 3; ++d) out.acoustic[d] = wavenumber(left[d]);
  // The sum rule. An atom that moves alone moves past the points of the grid, which the exchange-correlation energy
  // feels: that error is in its force on itself, so this block is taken from the others.
  for (int a = 0; a < n; ++a) {
    Matrix3d others = Matrix3d::Zero();
    for (int b = 0; b < n; ++b)
      if (b != a) others -= second.block<3, 3>(3 * b, 3 * a);
    second.block<3, 3>(3 * a, 3 * a) = (others + others.transpose()) / 2;
  }
  // What is left, by the smallest change that fulfils it on both sides.
  const Eigen::MatrixXd rest = Eigen::MatrixXd::Identity(3 * n, 3 * n) - shift * shift.transpose() / n;
  second = (rest * second * rest).eval();

  const Eigen::MatrixXd dynamical = root.cwiseInverse().asDiagonal() * second * root.cwiseInverse().asDiagonal();
  // The translations, and the rotations of a molecule in vacuum, are taken out and stand first in the list.
  Eigen::MatrixXd t = root.asDiagonal() * shift / std::sqrt(whole);
  const std::vector<Vector3d> molecule = freeMolecule(crystal);
  if (!molecule.empty()) {
    Vector3d centre = Vector3d::Zero();
    for (int a = 0; a < n; ++a) centre += root[3 * a] * root[3 * a] / whole * molecule[a];
    Eigen::MatrixXd turn(3 * n, 3);
    for (int a = 0; a < n; ++a)
      for (int d = 0; d < 3; ++d) turn.block<3, 1>(3 * a, d) = root[3 * a] * Vector3d::Unit(d).cross(molecule[a] - centre);
    // The axis of a linear molecule turns nothing.
    const Eigen::SelfAdjointEigenSolver<Matrix3d> inertia(Matrix3d(turn.transpose() * turn));
    const int axes = static_cast<int>((inertia.eigenvalues().array() > 1e-4 * inertia.eigenvalues()[2]).count());
    const Eigen::MatrixXd turns = turn * inertia.eigenvectors().rightCols(axes) *
                                  inertia.eigenvalues().tail(axes).cwiseSqrt().cwiseInverse().asDiagonal();
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> held(Eigen::MatrixXd(turns.transpose() * dynamical * turns));
    out.rotations = held.eigenvalues().unaryExpr([](double x) { return wavenumber(x); });
    t.conservativeResize(Eigen::NoChange, 3 + axes);
    t.rightCols(axes) = turns * held.eigenvectors();
  }
  const int still = static_cast<int>(t.cols());
  const Eigen::MatrixXd basis = Eigen::HouseholderQR<Eigen::MatrixXd>(t).householderQ();
  const Eigen::MatrixXd inner = basis.rightCols(3 * n - still);
  out.frequencies = Eigen::VectorXd::Zero(3 * n);
  out.modes = Eigen::MatrixXd::Zero(3 * n, 3 * n);
  out.modes.leftCols(still) = t;
  if (3 * n > still) {
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(Eigen::MatrixXd(inner.transpose() * dynamical * inner));
    for (int i = 0; i < 3 * n - still; ++i) out.frequencies[still + i] = wavenumber(es.eigenvalues()[i]);
    out.modes.rightCols(3 * n - still) = inner * es.eigenvectors();
  }
  out.modes = (root.cwiseInverse().asDiagonal() * out.modes).eval();
  out.modes.colwise().normalize();
  out.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  return out;
}

}  // namespace pw
