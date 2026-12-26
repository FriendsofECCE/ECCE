#include "symmetry.hpp"

#include <algorithm>
#include <cmath>

namespace pw {

namespace {

constexpr double kSame = 1e-5;   // bohr

Vector3d nearest(Vector3d f) {
  for (int d = 0; d < 3; ++d) f[d] -= std::round(f[d]);
  return f;
}

Eigen::Matrix3d cartesian(const SymmetryOperation& o, const Cell& cell) {
  return cell.a.transpose() * o.w.cast<double>() * cell.a.transpose().inverse();
}

// The rotations of the lattice: the images of the lattice vectors are lattice
// vectors of the same lengths and angles.
std::vector<Eigen::Matrix3i> rotations(const Cell& cell, double same) {
  const double longest = cell.a.rowwise().norm().maxCoeff() + same;
  int most[3];
  for (int d = 0; d < 3; ++d) most[d] = static_cast<int>(std::floor(longest * cell.b.row(d).norm() / (2 * kPi) + 1e-6));
  std::vector<Vector3i> image[3];
  for (int i = -most[0]; i <= most[0]; ++i)
    for (int j = -most[1]; j <= most[1]; ++j)
      for (int k = -most[2]; k <= most[2]; ++k) {
        const double length = cell.cartesian(Vector3d(i, j, k)).norm();
        for (int d = 0; d < 3; ++d)
          if (std::fabs(length - cell.a.row(d).norm()) < same) image[d].emplace_back(i, j, k);
      }
  auto fits = [&](const Vector3i& x, const Vector3i& y, int d, int e) {
    const double product = cell.cartesian(x.cast<double>()).dot(cell.cartesian(y.cast<double>()));
    return std::fabs(product - cell.a.row(d).dot(cell.a.row(e))) < same * (cell.a.row(d).norm() + cell.a.row(e).norm());
  };
  std::vector<Eigen::Matrix3i> out{Eigen::Matrix3i::Identity()};
  for (const Vector3i& x : image[0])
    for (const Vector3i& y : image[1]) {
      if (!fits(x, y, 0, 1)) continue;
      for (const Vector3i& z : image[2]) {
        if (!fits(x, z, 0, 2) || !fits(y, z, 1, 2)) continue;
        Eigen::Matrix3i w;
        w.col(0) = x;
        w.col(1) = y;
        w.col(2) = z;
        if (std::abs(w.cast<double>().determinant()) > 0.5 && w != out[0]) out.push_back(w);
      }
    }
  return out;
}

// Whether two operations after each other are always one of the list.  Pairs
// of atoms nearly the tolerance apart can break that.
bool isGroup(const std::vector<SymmetryOperation>& all, const Cell& cell, double same) {
  std::map<std::array<int, 9>, std::vector<const SymmetryOperation*>> by;
  auto key = [](const Eigen::Matrix3i& w) { std::array<int, 9> k; std::copy(w.data(), w.data() + 9, k.begin()); return k; };
  for (const SymmetryOperation& o : all) by[key(o.w)].push_back(&o);
  // One of each rotation is enough and stays fast for supercells.
  for (const auto& one : by)
    for (const SymmetryOperation& y : all) {
      const SymmetryOperation& x = *one.second.front();
      const auto found = by.find(key(x.w * y.w));
      if (found == by.end()) return false;
      const Vector3d t = x.w.cast<double>() * y.t + x.t;
      if (std::none_of(found->second.begin(), found->second.end(), [&](const SymmetryOperation* z) {
            return cell.cartesian(nearest(t - z->t)).norm() < 4 * same;
          })) return false;
    }
  return true;
}

std::vector<SymmetryOperation> find(const Crystal& crystal, const std::vector<bool>& distinct, double same) {
  const std::size_t n = crystal.atoms.size();
  std::vector<Vector3d> x;
  std::vector<int> kind;
  for (std::size_t a = 0; a < n; ++a) {
    x.push_back(crystal.cell.fractional(crystal.atoms[a].r));
    kind.push_back(2 * crystal.atoms[a].species + (distinct.empty() ? 0 : distinct[a]));
  }
  // The rarest kind of atom leaves the fewest translations to try.
  std::size_t first = 0;
  for (std::size_t a = 0; a < n; ++a)
    if (std::count(kind.begin(), kind.end(), kind[a]) < std::count(kind.begin(), kind.end(), kind[first])) first = a;
  std::vector<SymmetryOperation> out;
  for (const Eigen::Matrix3i& w : rotations(crystal.cell, same))
    for (std::size_t step = 0; step < n; ++step) {
      const std::size_t image = (first + step) % n;   // the identity comes first
      if (kind[image] != kind[first]) continue;
      SymmetryOperation o{w, nearest(x[image] - w.cast<double>() * x[first]), std::vector<int>(n, -1)};
      bool good = true;
      for (std::size_t a = 0; a < n && good; ++a) {
        const Vector3d to = w.cast<double>() * x[a] + o.t;
        std::size_t b = 0;
        while (b < n && (kind[b] != kind[a] || crystal.cell.cartesian(nearest(to - x[b])).norm() > same)) ++b;
        good = b < n;
        o.to[a] = static_cast<int>(b);
      }
      if (good) out.push_back(std::move(o));
    }
  return out;
}

// Finds a point of the set again that is k or -k but for a reciprocal lattice vector.
class PointIndex {
 public:
  explicit PointIndex(const std::vector<KPoint>& points) {
    for (std::size_t i = 0; i < points.size(); ++i) at_.emplace(key(points[i].f), static_cast<int>(i));
  }
  int find(const Vector3d& f) const {
    auto found = at_.find(key(f));
    if (found == at_.end()) found = at_.find(key(-f));
    return found == at_.end() ? -1 : found->second;
  }

 private:
  std::map<std::array<long, 3>, int> at_;
  static std::array<long, 3> key(const Vector3d& f) {
    std::array<long, 3> k;
    // The odd offset keeps the fractions of a grid off the borders of the boxes.
    for (int d = 0; d < 3; ++d) k[d] = ((static_cast<long>(std::floor(f[d] * 1e6 + 0.3713579)) % 1000000) + 1000000) % 1000000;
    return k;
  }
};

// k goes to (w^-1)^T k; over a whole group w^T does as well.
Vector3d rotated(const SymmetryOperation& o, const Vector3d& k) { return o.w.cast<double>().transpose() * k; }

}  // namespace

std::vector<SymmetryOperation> symmetryOperations(const Crystal& crystal, const std::vector<bool>& distinct) {
  std::vector<SymmetryOperation> out;
  for (double same = kSame; same > 1e-9; same /= 10) {
    out = find(crystal, distinct, same);
    if (isGroup(out, crystal.cell, same)) return out;
  }
  out.resize(1);
  return out;
}

std::vector<SymmetryOperation> keepingGrid(const std::vector<SymmetryOperation>& all, const std::array<int, 3>& grid) {
  std::vector<SymmetryOperation> out;
  for (const SymmetryOperation& o : all) {
    bool good = true;
    SymmetryOperation kept = o;
    for (int d = 0; d < 3; ++d) {
      const double steps = o.t[d] * grid[d];
      good = good && std::fabs(steps - std::round(steps)) < 1e-3;
      kept.t[d] = std::round(steps) / grid[d];
      for (int e = 0; e < 3; ++e) good = good && o.w(d, e) * grid[d] % grid[e] == 0;
    }
    if (good) out.push_back(std::move(kept));
  }
  return out;
}

std::vector<SymmetryOperation> keepingPoints(const std::vector<SymmetryOperation>& all, const std::vector<KPoint>& points) {
  const PointIndex index(points);
  std::vector<SymmetryOperation> out;
  for (const SymmetryOperation& o : all) {
    std::vector<char> hit(points.size(), 0);
    bool good = true;
    for (std::size_t i = 0; i < points.size() && good; ++i) {
      const int j = index.find(rotated(o, points[i].f));
      good = j >= 0 && !hit[j] && std::fabs(points[j].weight - points[i].weight) < 1e-9;
      if (good) hit[j] = 1;
    }
    // The identity must stay even for a list with a point given twice.
    if (good || &o == &all.front()) out.push_back(o);
  }
  return out;
}

std::vector<KPoint> irreducible(const std::vector<KPoint>& points, const std::vector<SymmetryOperation>& operations, std::vector<int>* where) {
  std::vector<int> to(points.size(), -1);
  std::vector<KPoint> out;
  const PointIndex index(points);
  for (std::size_t i = 0; i < points.size(); ++i) {
    if (to[i] >= 0) continue;
    to[i] = static_cast<int>(out.size());
    out.push_back(points[i]);
    if (operations.size() < 2) continue;
    for (const SymmetryOperation& o : operations) {
      const int j = index.find(rotated(o, points[i].f));
      if (j < 0 || to[j] >= 0) continue;
      to[j] = to[i];
      out.back().weight += points[j].weight;
    }
  }
  if (where) *where = to;
  return out;
}

void symmetrise(const std::vector<SymmetryOperation>& operations, const PlaneWaves& g, const Fft& fft, Eigen::VectorXcd& rho) {
  if (operations.size() < 2) return;
  const Eigen::Index n = rho.size();
  std::vector<int> number(fft.size(), -1);
  for (Eigen::Index i = 0; i < n; ++i) number[g.grid[i]] = static_cast<int>(i);
  Eigen::VectorXcd sum = Eigen::VectorXcd::Zero(n);
  Eigen::VectorXd count = Eigen::VectorXd::Zero(n);
  const int no = static_cast<int>(operations.size());
#pragma omp parallel
  {
    Eigen::VectorXcd mine = Eigen::VectorXcd::Zero(n);
    Eigen::VectorXd times = Eigen::VectorXd::Zero(n);
#pragma omp for schedule(static)
    for (int s = 0; s < no; ++s) {
      const Eigen::Matrix3i w = operations[s].w.transpose();
      std::vector<cplx> phase[3];
      for (int d = 0; d < 3; ++d)
        for (int i = -g.reach[d]; i <= g.reach[d]; ++i) phase[d].push_back(std::polar(1.0, 2 * kPi * i * operations[s].t[d]));
      // rho(w r + t) has the coefficient rho(G) exp(iGt) at w^T G.
      for (Eigen::Index i = 0; i < n; ++i) {
        const Vector3i& from = g.index[static_cast<std::size_t>(i)];
        const Vector3i to = w * from;
        bool inside = true;
        for (int d = 0; d < 3; ++d) inside = inside && std::abs(to[d]) <= g.reach[d];
        const int at = inside ? number[fft.index(to[0], to[1], to[2])] : -1;
        if (at < 0) continue;   // rounding can leave part of a star outside the cutoff
        mine[at] += rho[i] * phase[0][from[0] + g.reach[0]] * phase[1][from[1] + g.reach[1]] * phase[2][from[2] + g.reach[2]];
        times[at] += 1;
      }
    }
#pragma omp for schedule(static, 1) ordered
    for (int t = 0; t < teamSize(); ++t) {   // the same digits in every run
#pragma omp ordered
      {
        sum += mine;
        count += times;
      }
    }
  }
  rho = sum.cwiseQuotient(count.cast<cplx>());
}

void symmetrise(const std::vector<SymmetryOperation>& operations, const Cell& cell, std::vector<Vector3d>& forces) {
  if (operations.size() < 2) return;
  std::vector<Vector3d> sum(forces.size(), Vector3d::Zero());
  for (const SymmetryOperation& o : operations) {
    const Eigen::Matrix3d r = cartesian(o, cell);
    for (std::size_t a = 0; a < forces.size(); ++a) sum[static_cast<std::size_t>(o.to[a])] += r * forces[a];
  }
  for (std::size_t a = 0; a < forces.size(); ++a) forces[a] = sum[a] / static_cast<double>(operations.size());
}

void symmetrise(const std::vector<SymmetryOperation>& operations, const Cell& cell, Eigen::Matrix3d& stress) {
  if (operations.size() < 2) return;
  Eigen::Matrix3d sum = Eigen::Matrix3d::Zero();
  for (const SymmetryOperation& o : operations) {
    const Eigen::Matrix3d r = cartesian(o, cell);
    sum += r * stress * r.transpose();
  }
  stress = sum / static_cast<double>(operations.size());
}

}  // namespace pw
