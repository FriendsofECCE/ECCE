#include "align.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

#include "ao.hpp"

namespace qm {

namespace {

using M3 = Eigen::Matrix3d;
using V3 = Eigen::Vector3d;

constexpr double kSame = 0.02;  // bohr, as rotational_symmetry_number

M3 turn(const V3& axis, double angle) { return Eigen::AngleAxisd(angle, axis.normalized()).toRotationMatrix(); }
M3 mirror(const V3& normal) { return M3::Identity() - 2.0 * normal * normal.transpose(); }

struct Centres {
  std::vector<V3> r;       // about the centre
  std::vector<int> kind;   // equal numbers: the same element, ghost or not
  bool maps(const M3& g) const {
    for (size_t i = 0; i < r.size(); ++i) {
      const V3 p = g * r[i];
      bool hit = false;
      for (size_t j = 0; j < r.size() && !hit; ++j) hit = kind[j] == kind[i] && (r[j] - p).norm() < kSame;
      if (!hit) return false;
    }
    return true;
  }
};

// Every operation is fixed by the images of two atoms off one line and by
// whether it reflects.
std::vector<M3> operations(const Centres& c, int ia, int ib) {
  std::vector<M3> ops;
  const V3 fa = c.r[ia], fb = c.r[ib];
  M3 F;
  F << fa, fb, fa.cross(fb);
  const M3 Finv = F.inverse();
  const int na = static_cast<int>(c.r.size());
  for (int ja = 0; ja < na; ++ja) {
    if (c.kind[ja] != c.kind[ia] || std::fabs(c.r[ja].norm() - fa.norm()) > kSame) continue;
    for (int jb = 0; jb < na; ++jb) {
      if (c.kind[jb] != c.kind[ib] || std::fabs(c.r[jb].norm() - fb.norm()) > kSame) continue;
      if (std::fabs(c.r[ja].dot(c.r[jb]) - fa.dot(fb)) > kSame * (fa.norm() + fb.norm())) continue;
      for (double s : {1.0, -1.0}) {
        M3 T;
        T << c.r[ja], c.r[jb], s * c.r[ja].cross(c.r[jb]);
        const Eigen::JacobiSVD<M3> svd(T * Finv, Eigen::ComputeFullU | Eigen::ComputeFullV);
        const M3 g = svd.matrixU() * svd.matrixV().transpose();
        if (g.determinant() * s > 0 && c.maps(g)) ops.push_back(g);
      }
    }
  }
  return ops;
}

// An axis and the smallest turns about it: order 0 is "none".
struct Axis {
  V3 d;
  int proper = 1, improper = 0;
  M3 gp = M3::Identity(), gi = M3::Identity();
};

std::vector<Axis> axes_of(const std::vector<M3>& ops) {
  std::vector<Axis> out;
  for (const M3& g : ops) {
    const bool refl = g.determinant() < 0;
    const M3 R = refl ? M3(-g) : g;  // a rotation about the same axis
    const Eigen::AngleAxisd aa(R);
    if (std::fabs(aa.angle()) < 0.05) continue;  // identity, inversion
    const V3 d = aa.axis();
    size_t k = 0;
    while (k < out.size() && std::fabs(out[k].d.dot(d)) < 0.995) ++k;
    if (k == out.size()) { out.emplace_back(); out[k].d = d; }
    // -R(a) turns by a + 180 degrees and reflects in the plane across the axis.
    const double a = refl ? std::fabs(kPi - std::fabs(aa.angle())) : std::fabs(aa.angle());
    if (a < 0.05) continue;  // a plain mirror
    const int n = static_cast<int>(std::lround(2 * kPi / a));
    if (std::fabs(a * n - 2 * kPi) > 0.1 * n) continue;  // C5^2 and the like
    if (!refl && n > out[k].proper) { out[k].proper = n; out[k].gp = g; }
    if (refl && n > out[k].improper) { out[k].improper = n; out[k].gi = g; }
  }
  return out;
}

// Chooses among equivalent directions: along an input axis first (in the order
// given), else by the positions of the atoms along it, in their order.
V3 choose(const std::vector<V3>& cand, const Centres& c, const std::vector<int>& input_axes) {
  for (int k : input_axes)
    for (const V3& d : cand)
      if (std::fabs(d(k)) > 0.99999) return d(k) > 0 ? d : V3(-d);
  auto along = [&](const V3& d) {
    std::vector<double> p;
    double s = 0;
    for (const V3& r : c.r) {
      const double x = d.dot(r);
      if (s == 0 && std::fabs(x) > 0.1) s = x > 0 ? 1 : -1;
      p.push_back(x);
    }
    // Across a flat molecule: the side from which the atoms run anticlockwise.
    for (size_t i = 0; i + 1 < c.r.size() && s == 0; ++i) {
      const double x = d.dot(c.r[i].cross(c.r[i + 1]));
      if (std::fabs(x) > 0.1) s = x > 0 ? 1 : -1;
    }
    if (s < 0) for (double& x : p) x = -x;
    return std::make_pair(V3(s < 0 ? V3(-d) : d), p);
  };
  auto best = along(cand.front());
  for (size_t i = 1; i < cand.size(); ++i) {
    const auto t = along(cand[i]);
    for (size_t k = 0; k < t.second.size(); ++k) {
      if (std::fabs(t.second[k] - best.second[k]) < 0.1) continue;
      if (t.second[k] > best.second[k]) best = t;
      break;
    }
  }
  return best.first;
}

}  // namespace

SymmetryFrame symmetry_frame(const Molecule& mol) {
  SymmetryFrame f;
  Centres c;
  double w = 0;
  for (const Atom& a : mol.atoms) {
    const double q = std::max(1, a.basis_Z());
    f.centre += q * V3(a.x[0], a.x[1], a.x[2]);
    w += q;
  }
  if (mol.atoms.empty()) return f;
  f.centre /= w;
  int ia = -1, ib = -1;
  double far = kSame, off = kSame;
  for (const Atom& a : mol.atoms) {
    c.r.push_back(V3(a.x[0], a.x[1], a.x[2]) - f.centre);
    c.kind.push_back(a.ghost() ? -a.ghost_Z : a.Z);
  }
  const int na = static_cast<int>(c.r.size());
  for (int i = 0; i < na; ++i)
    if (c.r[i].norm() > far) { far = c.r[i].norm(); ia = i; }
  if (ia >= 0)
    for (int i = 0; i < na; ++i) {
      const double d = c.r[ia].cross(c.r[i]).norm() / far;
      if (d > off) { off = d; ib = i; }
    }

  auto finish = [&](const V3& z, const V3& x) {
    const V3 xp = (x - x.dot(z) * z).normalized();
    f.axes << xp, z.cross(xp), z;
  };
  const double step = 2 * kPi / 13;  // tells |m| = 0..6 apart
  if (ib < 0) {
    V3 z(0, 0, 1);
    if (ia >= 0) z = choose({c.r[ia].normalized()}, c, {2, 0, 1});
    int k = 0;
    for (int j = 1; j < 3; ++j)
      if (std::fabs(z(j)) < std::fabs(z(k)) - 1e-3) k = j;
    finish(z, V3::Unit(k));
    f.about = {turn(z, step)};
    f.ops = {f.about[0], mirror(f.axes.col(0)), mirror(f.axes.col(1))};
    if (ia < 0) f.ops.push_back(turn(V3(1, 2, 3), step));
    if (c.maps(-M3::Identity())) f.ops.push_back(-M3::Identity());
    f.degenerate = true;
    return f;
  }

  f.ops = operations(c, ia, ib);
  const std::vector<Axis> ax = axes_of(f.ops);
  int top = 1;
  for (const Axis& a : ax) top = std::max(top, a.proper);
  std::vector<V3> mains;
  for (const Axis& a : ax)
    if (a.proper == top && top > 2) mains.push_back(a.d);
  if (top == 2)
    for (const Axis& a : ax)
      if (a.improper == 4) mains.push_back(a.d);
  if (mains.empty()) return f;  // no degenerate representations
  f.degenerate = true;

  const bool several = mains.size() > 1;
  if (several) {
    int even = 2;
    for (const Axis& a : ax) if (a.proper == 4) even = 4;
    mains.clear();
    for (const Axis& a : ax) if (a.proper == even) mains.push_back(a.d);
  }
  const V3 z = choose(mains, c, {2, 0, 1});
  for (const Axis& a : ax)
    if (std::fabs(a.d.dot(z)) > 0.995) {
      if (a.proper > 1) f.about.push_back(a.gp);
      if (a.improper > 2) f.about.push_back(a.gi);
    }

  // Directions for x: half turns across z, and the mirror planes that hold z.
  std::vector<V3> cand;
  auto add = [&](V3 d) {
    d = (d - d.dot(z) * z).normalized();
    for (const V3& e : cand) if (std::fabs(e.dot(d)) > 0.9995) return;
    cand.push_back(d);
  };
  if (several) {
    for (const V3& d : mains) if (std::fabs(d.dot(z)) < 0.05) add(d);
  } else {
    for (const M3& g : f.ops) {
      const bool refl = g.determinant() < 0;
      const Eigen::AngleAxisd aa(refl ? M3(-g) : g);
      if (std::fabs(std::fabs(aa.angle()) - kPi) > 0.05 || std::fabs(aa.axis().dot(z)) > 0.05) continue;
      add(refl ? z.cross(aa.axis()) : V3(aa.axis()));
    }
  }
  // The distance from the centre of the nearest atom that lies in the plane of
  // z and d; candidates with a nearer one are kept.
  auto nearest = [&](const V3& d) {
    double n = 1e9;
    for (const V3& r : c.r) {
      const V3 p = r - r.dot(z) * z;
      if (p.norm() > 0.3 && std::fabs(p.dot(d)) > 0.999 * p.norm()) n = std::min(n, r.norm());
    }
    return n;
  };
  if (cand.empty()) {  // only turns about z: the nearest atom off the axis
    int k = -1;
    for (int i = 0; i < na; ++i)
      if ((c.r[i] - c.r[i].dot(z) * z).norm() > 0.3 && (k < 0 || c.r[i].norm() < c.r[k].norm() - 0.1)) k = i;
    if (k < 0) k = ib;
    finish(z, c.r[k]);
    return f;
  }
  double best = 1e9;
  for (const V3& d : cand) best = std::min(best, nearest(d));
  std::vector<V3> keep;
  for (const V3& d : cand) if (nearest(d) < best + 0.1) keep.push_back(d);
  finish(z, choose(keep, c, {0, 1, 2}));
  return f;
}

namespace {

struct Set {
  std::vector<int> col;  // columns, energies ascending
  std::vector<Mat> U;    // the operations in the set, one per matrix
  bool closed = true;
};

std::vector<Set> equal_sets(const Vec& eps, const Vec& occ, const Vec& occ2) {
  std::vector<int> idx(eps.size());
  std::iota(idx.begin(), idx.end(), 0);
  auto key = [&](int i) { return std::make_pair(-std::lround(occ(i)), -std::lround(occ2(i))); };
  std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) {
    return key(a) != key(b) ? key(a) < key(b) : eps(a) < eps(b);
  });
  std::vector<Set> out;
  for (size_t i = 0; i < idx.size();) {
    size_t j = i + 1;
    while (j < idx.size() && key(idx[j]) == key(idx[i]) && eps(idx[j]) - eps(idx[j - 1]) < kEqualEnergy) ++j;
    if (j - i > 1) {
      Set s;
      s.col.assign(idx.begin() + i, idx.begin() + j);
      out.push_back(s);
    }
    i = j;
  }
  return out;
}

// Members joined by any of the matrices W = V^T U V.
std::vector<int> joined(const std::vector<Mat>& U, const Mat& V) {
  const int k = static_cast<int>(V.cols());
  std::vector<int> id(k);
  std::iota(id.begin(), id.end(), 0);
  for (const Mat& u : U) {
    const Mat W = V.transpose() * u * V;
    for (int i = 0; i < k; ++i)
      for (int j = 0; j < k; ++j)
        if (id[i] != id[j] && std::fabs(W(i, j)) > 0.2) {
          const int from = std::max(id[i], id[j]), to = std::min(id[i], id[j]);
          for (int& x : id) if (x == from) x = to;
        }
  }
  return id;
}

// The members of V as combinations that are fixed by their values P (probes x
// members): each in turn takes the whole amplitude at the first probe that has any.
Mat by_position(const Mat& V, const Mat& P) {
  Mat W = V;
  const int k = static_cast<int>(V.cols());
  for (int done = 0; done < k - 1; ++done) {
    const Mat p = P * W.rightCols(k - done);
    const double top = p.rowwise().norm().maxCoeff();
    int i = 0;
    while (p.row(i).norm() < 0.3 * top) ++i;
    const Eigen::HouseholderQR<Mat> qr(Mat(p.row(i).transpose()));
    const Mat Q = qr.householderQ() * Mat::Identity(k - done, k - done);
    W.rightCols(k - done) = Mat(W.rightCols(k - done) * Q);
  }
  return W;
}

void align(const Basis& basis, const SymmetryFrame& f, const std::vector<M3>& split, const std::vector<bool>& rising,
           const Mat& probe, const std::vector<V3>& pts, std::vector<Set>& sets, Mat& C, Vec& eps) {
  // How the operations act in each set, from the orbitals' values at the points
  // and at the points they come from.
  const int np = static_cast<int>(pts.size());
  auto values = [&](const M3& g) {
    std::vector<double> xyz(3 * np);
    for (int i = 0; i < np; ++i) {
      const V3 p = f.centre + g.transpose() * (pts[i] - f.centre);
      for (int k = 0; k < 3; ++k) xyz[3 * i + k] = p(k);
    }
    AoValues v;
    eval_ao(basis, xyz.data(), np, 0, v);
    return v.phi;
  };
  auto columns = [&](const Set& s) {
    Mat c(C.rows(), s.col.size());
    for (size_t i = 0; i < s.col.size(); ++i) c.col(i) = C.col(s.col[i]);
    return c;
  };
  const Mat here = values(M3::Identity());
  std::vector<Eigen::ColPivHouseholderQR<Mat>> fit;
  for (const Set& s : sets) fit.emplace_back(here * columns(s));
  std::vector<M3> all = split;
  all.insert(all.end(), f.ops.begin(), f.ops.end());
  for (const M3& g : all) {
    const Mat there = values(g);
    for (size_t i = 0; i < sets.size(); ++i) {
      Set& s = sets[i];
      if (!s.closed) continue;
      const Mat c = columns(s), v = there * c;
      const Mat U = fit[i].solve(v);
      const int k = static_cast<int>(s.col.size());
      s.closed = (here * (c * U) - v).norm() < 0.05 * v.norm() &&
                 (U.transpose() * U - Mat::Identity(k, k)).cwiseAbs().maxCoeff() < 0.1;
      s.U.push_back(U);
    }
  }

  for (const Set& s : sets) {
    if (!s.closed) continue;
    const Mat c = columns(s);
    const int k = static_cast<int>(s.col.size());
    Vec e(k);
    for (int i = 0; i < k; ++i) e(i) = eps(s.col[i]);
    std::vector<Mat> blocks{Mat::Identity(k, k)};
    for (size_t o = 0; o < split.size(); ++o) {
      std::vector<Mat> next;
      for (const Mat& B : blocks) {
        const int m = static_cast<int>(B.cols());
        if (m == 1) { next.push_back(B); continue; }
        const Mat M = B.transpose() * (s.U[o] + s.U[o].transpose()) * B * (rising[o] ? 0.5 : -0.5);
        const Eigen::SelfAdjointEigenSolver<Mat> es(M);
        const Mat V = B * es.eigenvectors();
        for (int i = 0; i < m;) {
          int j = i + 1;
          while (j < m && es.eigenvalues()(j) - es.eigenvalues()(j - 1) < 0.08) ++j;
          next.push_back(V.middleCols(i, j - i));
          i = j;
        }
      }
      blocks = std::move(next);
    }
    const Mat P = probe * c;
    Mat V(k, k);
    int at = 0;
    for (Mat B : blocks) {
      const int m = static_cast<int>(B.cols());
      if (m > 1) {
        // Near in energy only: their own energies tell them apart.
        const Eigen::SelfAdjointEigenSolver<Mat> es(B.transpose() * e.asDiagonal() * B);
        B = Mat(B * es.eigenvectors());
        const std::vector<int> id = joined(s.U, B);
        Mat R(k, m);
        int n = 0;
        for (int g = 0; g < m; ++g) {
          std::vector<int> mine;
          for (int i = 0; i < m; ++i) if (id[i] == g) mine.push_back(i);
          if (mine.empty()) continue;
          Mat T(k, mine.size());
          for (size_t i = 0; i < mine.size(); ++i) T.col(i) = B.col(mine[i]);
          R.middleCols(n, mine.size()) = mine.size() > 1 ? by_position(T, P) : T;
          n += static_cast<int>(mine.size());
        }
        B = R;
      }
      V.middleCols(at, m) = B;
      at += m;
    }
    // Sign: positive at the first probe where the orbital has any amplitude.
    for (int j = 0; j < k; ++j) {
      const Vec p = P * V.col(j);
      const double top = p.cwiseAbs().maxCoeff();
      int i = 0;
      while (std::fabs(p(i)) < 0.3 * top) ++i;
      if (p(i) < 0) V.col(j) = -V.col(j);
    }
    // One energy for the members the symmetry joins; groups by energy.
    const std::vector<int> id = joined(s.U, V);
    Vec mean = Vec::Zero(k), count = Vec::Zero(k);
    for (int j = 0; j < k; ++j) {
      mean(id[j]) += V.col(j).cwiseAbs2().dot(e);
      count(id[j]) += 1;
    }
    std::vector<int> order(k);
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
      return id[a] != id[b] && mean(id[a]) / count(id[a]) < mean(id[b]) / count(id[b]);
    });
    std::vector<int> slot = s.col;
    std::sort(slot.begin(), slot.end());
    const Mat Cn = c * V;
    for (int j = 0; j < k; ++j) {
      C.col(slot[j]) = Cn.col(order[j]);
      eps(slot[j]) = mean(id[order[j]]) / count(id[order[j]]);
    }
  }
}

}  // namespace

void align_orbitals(const Basis& basis, const Molecule& mol, ScfResult& r) {
  const bool two = r.reference == Reference::Unrestricted;
  std::vector<Set> a = equal_sets(r.eps_a, r.occ_a, two ? r.occ_a : r.occ_b), b;
  if (two) b = equal_sets(r.eps_b, r.occ_b, r.occ_b);
  if (a.empty() && b.empty()) return;
  const SymmetryFrame f = symmetry_frame(mol);
  if (!f.degenerate) return;

  Centres c;
  for (const Atom& at : mol.atoms) {
    c.r.push_back(V3(at.x[0], at.x[1], at.x[2]) - f.centre);
    c.kind.push_back(at.ghost() ? -at.ghost_Z : at.Z);
  }
  std::vector<M3> split = f.about;
  std::vector<bool> rising(split.size(), true);
  const V3 x = f.axes.col(0), y = f.axes.col(1), z = f.axes.col(2);
  for (const M3& g : {mirror(y), turn(x, kPi), mirror(x), turn(y, kPi), mirror(z), M3(-M3::Identity())})
    if (c.maps(g)) { split.push_back(g); rising.push_back(false); }

  // Probes: beside every nucleus, where the p and d functions have a value; the
  // offset makes x, y, z, xy, xz, yz, x2-y2 and z2 positive.
  const V3 offset = 0.7 * (f.axes * V3(0.5, 0.3, 0.8));
  std::vector<double> xyz;
  std::vector<V3> pts;
  const int na = static_cast<int>(mol.atoms.size());
  const int each = std::max(12, 300 / na);
  unsigned long long seed = 1495;
  auto uniform = [&] {  // the same points in every run, on every system
    seed = (seed * 25214903917ull + 11) & ((1ull << 48) - 1);
    return static_cast<double>(seed) / static_cast<double>(1ull << 48);
  };
  for (const Atom& at : mol.atoms) {
    const V3 o(at.x[0], at.x[1], at.x[2]);
    for (int k = 0; k < 3; ++k) xyz.push_back(o(k) + offset(k));
    for (int i = 0; i < each; ++i) {
      const double u = 2 * uniform() - 1, t = 2 * kPi * uniform(), s = std::sqrt(1 - u * u);
      pts.push_back(o + 0.05 * std::pow(80.0, uniform()) * V3(s * std::cos(t), s * std::sin(t), u));
    }
  }
  AoValues pr;
  eval_ao(basis, xyz.data(), na, 0, pr);
  align(basis, f, split, rising, pr.phi, pts, a, r.C_a, r.eps_a);
  if (two) align(basis, f, split, rising, pr.phi, pts, b, r.C_b, r.eps_b);
  else { r.C_b = r.C_a; r.eps_b = r.eps_a; }
}

}  // namespace qm
