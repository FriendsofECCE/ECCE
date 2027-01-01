#include "tspath.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "tscheck.hpp"
#include "vibration.hpp"

namespace qm {
namespace {

Vec to_vec(const Molecule& m) {
  Vec x(3 * m.atoms.size());
  for (size_t a = 0; a < m.atoms.size(); ++a)
    for (int k = 0; k < 3; ++k) x(3 * a + k) = m.atoms[a].x[k];
  return x;
}

Molecule with_coords(Molecule m, const Vec& x) {
  for (size_t a = 0; a < m.atoms.size(); ++a)
    for (int k = 0; k < 3; ++k) m.atoms[a].x[k] = x(3 * a + k);
  return m;
}

double pair_distance(const Vec& x, int i, int j) { return (x.segment<3>(3 * i) - x.segment<3>(3 * j)).norm(); }

std::string label(const Molecule& m, int i) { return element_symbol(m.atoms[i].Z) + std::to_string(i + 1); }

// Unit vector, or zero when there is no direction.
Vec unit(const Vec& v) {
  const double n = v.norm();
  return n > 1e-10 ? Vec(v / n) : Vec(Vec::Zero(v.size()));
}

// Lagrange weights of three points for the value and the derivative at s.
void parabola_weights(const double* s, double at, double* value, double* slope) {
  for (int i = 0; i < 3; ++i) {
    const int j = (i + 1) % 3, k = (i + 2) % 3;
    const double d = (s[i] - s[j]) * (s[i] - s[k]);
    value[i] = (at - s[j]) * (at - s[k]) / d;
    slope[i] = (2 * at - s[j] - s[k]) / d;
  }
}

std::vector<double> lengths(const std::vector<Vec>& x) {
  std::vector<double> s(x.size(), 0.0);
  for (size_t k = 1; k < x.size(); ++k) s[k] = s[k - 1] + (x[k] - x[k - 1]).norm();
  return s;
}

// One step towards neighbours equally far apart; space_evenly repeats it, as
// the chords of a curved path get shorter where it bends.
void move_along(std::vector<Vec>& x) {
  const std::vector<double> s = lengths(x);
  const int n = static_cast<int>(x.size());
  if (s.back() < 1e-10) return;
  const std::vector<Vec> old = x;
  int seg = 0;
  for (int k = 1; k < n - 1; ++k) {
    const double want = s.back() * k / (n - 1);
    while (seg < n - 2 && s[seg + 1] < want) ++seg;
    const double w = s[seg + 1] - s[seg];
    const double t = w > 1e-12 ? (want - s[seg]) / w : 0.0;
    x[k] = (1 - t) * old[seg] + t * old[seg + 1];
  }
}

// Pair distances leave the orientation of each image free; an image that turns
// would count as progress along the path.  From the middle outwards, because
// the ends may be linear, where the turn about the axis is arbitrary.
void remove_turns(std::vector<Vec>& x, const Molecule& like) {
  const int n = static_cast<int>(x.size()), mid = n / 2;
  auto lay = [&](int k, int on) { x[k] = to_vec(superpose(with_coords(like, x[on]), with_coords(like, x[k]))); };
  for (int k = mid + 1; k < n; ++k) lay(k, k - 1);
  for (int k = mid - 1; k >= 0; --k) lay(k, k + 1);
}

void space_evenly(std::vector<Vec>& x, const Molecule& like) {
  for (int it = 0; it < 50; ++it) {
    remove_turns(x, like);
    const std::vector<double> s = lengths(x);
    double lo = s.back(), hi = 0;
    for (size_t k = 1; k < s.size(); ++k) {
      lo = std::min(lo, s[k] - s[k - 1]);
      hi = std::max(hi, s[k] - s[k - 1]);
    }
    if (hi <= 1.01 * lo) return;
    move_along(x);
  }
}

// Fixed pseudo-random numbers in -1..1: the same path every time.
double noise(unsigned& seed) {
  seed = seed * 1103515245u + 12345u;
  return ((seed >> 8) % 20001) / 10000.0 - 1.0;
}

}  // namespace

void require_same_atoms(const Molecule& a, const Molecule& b, const std::string& name_a, const std::string& name_b) {
  const size_t n = std::min(a.atoms.size(), b.atoms.size());
  for (size_t i = 0; i < n; ++i)
    if (a.atoms[i].Z != b.atoms[i].Z)
      throw Error("the " + name_a + " and the " + name_b + " must have the same atoms in the same order: atom " +
                  std::to_string(i + 1) + " is " + element_symbol(a.atoms[i].Z) + " in the " + name_a + " and " +
                  element_symbol(b.atoms[i].Z) + " in the " + name_b);
  if (a.atoms.size() != b.atoms.size())
    throw Error("the " + name_a + " and the " + name_b + " must have the same atoms: atom " + std::to_string(n + 1) +
                " is only in the " + (a.atoms.size() > n ? name_a : name_b));
}

Molecule superpose(const Molecule& ref, const Molecule& mol) {
  const int n = static_cast<int>(ref.atoms.size());
  const Vec xr = to_vec(ref), xm = to_vec(mol);
  std::vector<double> w(n);
  double total = 0;
  Eigen::Vector3d cr = Eigen::Vector3d::Zero(), cm = Eigen::Vector3d::Zero();
  for (int a = 0; a < n; ++a) {
    w[a] = isotope_mass(ref.atoms[a].Z);
    total += w[a];
    cr += w[a] * xr.segment<3>(3 * a);
    cm += w[a] * xm.segment<3>(3 * a);
  }
  cr /= total;
  cm /= total;
  Eigen::Matrix3d C = Eigen::Matrix3d::Zero();
  for (int a = 0; a < n; ++a) C += w[a] * (xm.segment<3>(3 * a) - cm) * (xr.segment<3>(3 * a) - cr).transpose();
  Eigen::JacobiSVD<Eigen::Matrix3d> svd(C, Eigen::ComputeFullU | Eigen::ComputeFullV);
  const Eigen::Matrix3d U = svd.matrixU(), V = svd.matrixV();
  // The sign on the smallest singular value keeps it a rotation.
  Eigen::Matrix3d D = Eigen::Matrix3d::Identity();
  D(2, 2) = (V * U.transpose()).determinant() < 0 ? -1 : 1;
  const Eigen::Matrix3d R = V * D * U.transpose();
  Vec x(3 * n);
  for (int a = 0; a < n; ++a) x.segment<3>(3 * a) = R * (xm.segment<3>(3 * a) - cm) + cr;
  return with_coords(mol, x);
}

double straight_length(const Molecule& a, const Molecule& b) { return (to_vec(a) - to_vec(b)).norm(); }

std::string numbering_warning(const Molecule& reactant, const Molecule& product) {
  const int n = static_cast<int>(reactant.atoms.size());
  const double before = straight_length(reactant, superpose(reactant, product));
  double best = before;
  int bi = -1, bj = -1;
  for (int i = 0; i < n; ++i)
    for (int j = i + 1; j < n; ++j) {
      if (reactant.atoms[i].Z != reactant.atoms[j].Z) continue;
      Molecule q = product;
      std::swap(q.atoms[i], q.atoms[j]);
      const double l = straight_length(reactant, superpose(reactant, q));
      if (l < best) { best = l; bi = i; bj = j; }
    }
  // Smaller gains are noise of the starting structures.
  if (bi < 0 || best > 0.7 * before || before - best < 0.5) return "";
  // The product is the reactant with two atoms exchanged: an inversion or a
  // symmetric substitution, where the numbering is the whole reaction.  Limit as for equal ends in the input.
  if (best < 0.05) return "";
  char b[400];
  std::snprintf(b, sizeof b,
                "exchanging atoms %s and %s of the product would shorten the way from the reactant from %.2f to %.2f A. "
                "If the reaction does not itself exchange them (a rotation, an inversion or a substitution can), check the numbering of the atoms",
                label(product, bi).c_str(), label(product, bj).c_str(), before * kBohrToAngstrom, best * kBohrToAngstrom);
  return b;
}

TsPath interpolate_path(const Molecule& reactant, const Molecule& product, int images) {
  const int nat = static_cast<int>(reactant.atoms.size()), n = 3 * nat;
  if (images < 3) throw Error("a path needs at least 3 images");
  const Vec xr = to_vec(reactant), xp = to_vec(superpose(reactant, product));
  // The straight line can lead through a nucleus or keep a symmetry that the
  // path should leave (HCN to HNC on a line); a small push off it, the same
  // way for all images, lets the pair potential choose.  It decays where the
  // symmetric path is the good one.
  Vec push(n);
  unsigned seed = 1480;
  for (int i = 0; i < n; ++i) push(i) = 0.1 * noise(seed);
  std::vector<Vec> x(images);
  for (int k = 0; k < images; ++k) {
    const double t = static_cast<double>(k) / (images - 1);
    x[k] = (1 - t) * xr + t * xp;
    if (k > 0 && k < images - 1) x[k] += std::sin(kPi * t) * push;
  }

  for (int it = 0; it < 500; ++it) {
    const std::vector<Vec> old = x;
    for (int k = 1; k < images - 1; ++k) {
      const double t = static_cast<double>(k) / (images - 1);
      const Vec tan = unit(old[k + 1] - old[k - 1]);
      Mat A = Mat::Zero(n, n);   // Gauss-Newton matrix and gradient of the pair sum
      Vec g = Vec::Zero(n);
      for (int i = 0; i < nat; ++i)
        for (int j = i + 1; j < nat; ++j) {
          const Eigen::Vector3d v = x[k].segment<3>(3 * i) - x[k].segment<3>(3 * j);
          const double d = std::max(v.norm(), 1e-3);
          const double want = (1 - t) * pair_distance(xr, i, j) + t * pair_distance(xp, i, j);
          const double r = (d - want) / (d * d);
          const Eigen::Vector3d dr = (2 * want - d) / (d * d * d) * v / d;
          const Eigen::Matrix3d h = dr * dr.transpose();
          A.block<3, 3>(3 * i, 3 * i) += h;
          A.block<3, 3>(3 * j, 3 * j) += h;
          A.block<3, 3>(3 * i, 3 * j) -= h;
          A.block<3, 3>(3 * j, 3 * i) -= h;
          g.segment<3>(3 * i) += r * dr;
          g.segment<3>(3 * j) -= r * dr;
        }
      // Only across the path: along it the spacing decides.
      const Mat across = Mat::Identity(n, n) - tan * tan.transpose();
      A = across * A * across;
      A.diagonal().array() += 1e-3;
      Vec step = -A.ldlt().solve(across * g);
      const double longest = step.cwiseAbs().maxCoeff();
      if (longest > 0.1) step *= 0.1 / longest;
      x[k] += step;
    }
    space_evenly(x, reactant);
    double moved = 0;
    for (int k = 1; k < images - 1; ++k) moved = std::max(moved, (x[k] - old[k]).cwiseAbs().maxCoeff());
    if (moved < 1e-4) break;
  }

  // The path's length and direction must not contain an overall rotation.
  TsPath out;
  out.images.push_back(reactant);
  for (int k = 1; k < images; ++k) out.images.push_back(superpose(out.images.back(), with_coords(reactant, x[k])));
  for (int k = 0; k < images; ++k) x[k] = to_vec(out.images[k]);
  out.s = lengths(x);
  return out;
}

TsPath path_through(const std::vector<Molecule>& images) {
  TsPath out;
  std::vector<Vec> x;
  for (const Molecule& m : images) {
    out.images.push_back(out.images.empty() ? m : superpose(out.images.back(), m));
    x.push_back(to_vec(out.images.back()));
  }
  out.s = lengths(x);
  return out;
}

std::vector<ReactionBond> reaction_bonds(const Molecule& reactant, const Molecule& product) {
  std::vector<ReactionBond> out;
  const Vec r = to_vec(reactant), p = to_vec(product);
  const int n = static_cast<int>(reactant.atoms.size());
  for (int i = 0; i < n; ++i)
    for (int j = i + 1; j < n; ++j) {
      ReactionBond b;
      b.i = i;
      b.j = j;
      b.reactant = pair_distance(r, i, j);
      b.product = pair_distance(p, i, j);
      b.covalent = (covalent_radius_angstrom(reactant.atoms[i].Z) + covalent_radius_angstrom(reactant.atoms[j].Z)) /
                   kBohrToAngstrom;
      const double lo = std::min(b.reactant, b.product), hi = std::max(b.reactant, b.product);
      if (lo < 1.3 * b.covalent && hi > 1.6 * b.covalent) out.push_back(b);
    }
  return out;
}

PathTop path_top(const TsPath& path, const std::vector<double>& energy) {
  PathTop top;
  const int n = static_cast<int>(path.images.size());
  top.highest = static_cast<int>(std::max_element(energy.begin(), energy.end()) - energy.begin());
  const int k = top.highest;
  // Rounding of the SCF is no barrier.
  top.barrier = k > 0 && k < n - 1 && energy[k] - std::max(energy.front(), energy.back()) > 1e-6;
  top.s = path.s[k];
  top.mol = path.images[k];
  if (!top.barrier) return top;
  const double* s = &path.s[k - 1];
  const double* e = &energy[k - 1];
  // Top of the parabola through the three points; the middle one is the
  // highest, so it lies between the outer two.
  const double a = (s[1] - s[0]) * (e[1] - e[2]), b = (s[1] - s[2]) * (e[1] - e[0]);
  if (std::fabs(a - b) > 1e-14)
    top.s = s[1] - 0.5 * ((s[1] - s[0]) * a - (s[1] - s[2]) * b) / (a - b);
  double v[3], d[3];
  parabola_weights(s, top.s, v, d);
  Vec x = Vec::Zero(3 * top.mol.atoms.size()), t = x;
  for (int i = 0; i < 3; ++i) {
    const Vec xi = to_vec(path.images[k - 1 + i]);
    x += v[i] * xi;
    t += d[i] * xi;
  }
  top.mol = with_coords(top.mol, x);
  top.tangent = unit(t);
  return top;
}

Vec path_direction(const Molecule& reactant, const Molecule& product, const Molecule& at) {
  const Vec x = to_vec(at), r = to_vec(superpose(at, reactant)), p = to_vec(superpose(at, product));
  const double s[3] = {0, (x - r).norm(), (x - r).norm() + (p - x).norm()};
  if (s[1] < 1e-6 || s[2] - s[1] < 1e-6) return unit(p - r);
  double v[3], d[3];
  parabola_weights(s, s[1], v, d);
  return unit(d[0] * r + d[1] * x + d[2] * p);
}

double mode_overlap(const Molecule& reactant, const Molecule& product, const Molecule& at, const Vec& mode) {
  const Vec m = unit(mode);
  const double cartesian = std::fabs(m.dot(path_direction(reactant, product, at)));
  const Vec x = to_vec(at), r = to_vec(reactant), p = to_vec(product);
  const int n = static_cast<int>(at.atoms.size());
  double ab = 0, aa = 0, bb = 0;
  for (int i = 0; i < n; ++i)
    for (int j = i + 1; j < n; ++j) {
      const Eigen::Vector3d v = x.segment<3>(3 * i) - x.segment<3>(3 * j);
      const double d = std::max(v.norm(), 1e-3);
      // near pairs count most, as in the interpolation
      const double a = (pair_distance(p, i, j) - pair_distance(r, i, j)) / (d * d);
      const double b = v.dot(m.segment<3>(3 * i) - m.segment<3>(3 * j)) / d / (d * d);
      ab += a * b;
      aa += a * a;
      bb += b * b;
    }
  // Ends with the same distances (mirror images) say nothing here.
  const double inner = aa > 1e-6 && bb > 1e-12 ? std::fabs(ab) / std::sqrt(aa * bb) : 0.0;
  return std::max(cartesian, inner);
}

}  // namespace qm
