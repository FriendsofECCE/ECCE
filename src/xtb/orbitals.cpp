// SPDX-License-Identifier: ECL-2.0
#include "orbitals.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace eccextb {
using Eigen::MatrixXd;
using Eigen::VectorXd;

namespace {
struct Rotation {
  int k;  // of columns k and k + 1
  double c, s;
};

// Rows of a column-major matrix are independent of each other: slabs of them,
// each small enough for the cache, take all the rotations at once.
void applyAll(const std::vector<Rotation>& rot, MatrixXd& q) {
  const int n = int(q.rows()), slab = 64;
#pragma omp parallel for schedule(dynamic)
  for (int first = 0; first < n; first += slab) {
    const int rows = std::min(slab, n - first);
    for (const Rotation& r : rot) {
      double *x = &q(first, r.k), *y = &q(first, r.k + 1);
      const double c = r.c, s = r.s;
#pragma omp simd
      for (int i = 0; i < rows; ++i) {
        const double a = x[i], b = y[i];
        x[i] = c * a - s * b;
        y[i] = s * a + c * b;
      }
    }
  }
}

// Eigenvalues (rising) and eigenvectors of a symmetric matrix: Householder's
// tridiagonal form, then QR steps with Wilkinson's shift (Golub and Van Loan,
// Matrix Computations, 8.3). As Eigen's own solver, but its rotations of the
// vectors, most of the work, run on one thread and through the whole matrix.
bool symmetricEigen(const MatrixXd& a, VectorXd& values, MatrixXd& vectors) {
  const int n = int(a.rows());
  if (n < 3) {
    const Eigen::SelfAdjointEigenSolver<MatrixXd> eig(a);
    values = eig.eigenvalues();
    vectors = eig.eigenvectors();
    return eig.info() == Eigen::Success;
  }
  const Eigen::Tridiagonalization<MatrixXd> tri(a);
  VectorXd d = tri.diagonal(), e = tri.subDiagonal();
  MatrixXd q = tri.matrixQ();
  std::vector<Rotation> rot;
  const double eps = std::numeric_limits<double>::epsilon();
  int end = n - 1;
  for (int sweep = 0; end > 0; ++sweep) {
    if (sweep > 30 * n) return false;
    for (int i = 0; i < end; ++i)
      if (std::abs(e[i]) <= eps * (std::abs(d[i]) + std::abs(d[i + 1])) || std::abs(e[i]) < 1e-150) e[i] = 0;
    while (end > 0 && e[end - 1] == 0) --end;
    if (end == 0) break;
    int start = end - 1;
    while (start > 0 && e[start - 1] != 0) --start;
    const double half = 0.5 * (d[end - 1] - d[end]), last = e[end - 1];
    const double shift = d[end] - last / (half + (half < 0 ? -1 : 1) * std::hypot(half, last)) * last;
    double x = d[start] - shift, z = e[start];
    for (int k = start; k < end; ++k) {
      Eigen::JacobiRotation<double> g;
      g.makeGivens(x, z);
      const double c = g.c(), s = g.s();
      const double u = s * d[k] + c * e[k], v = s * e[k] + c * d[k + 1];
      d[k] = c * (c * d[k] - s * e[k]) - s * (c * e[k] - s * d[k + 1]);
      d[k + 1] = s * u + c * v;
      e[k] = c * u - s * v;
      if (k > start) e[k - 1] = c * e[k - 1] - s * z;
      x = e[k];
      if (k < end - 1) {
        z = -s * e[k + 1];
        e[k + 1] = c * e[k + 1];
      }
      rot.push_back({k, c, s});
    }
  }
  applyAll(rot, q);
  std::vector<int> order(n);
  std::iota(order.begin(), order.end(), 0);
  std::sort(order.begin(), order.end(), [&](int i, int j) { return d[i] < d[j]; });
  values.resize(n);
  vectors.resize(n, n);
  for (int i = 0; i < n; ++i) {
    values[i] = d[order[i]];
    vectors.col(i) = q.col(order[i]);
  }
  return true;
}
}  // namespace

Orbitals::Orbitals(const MatrixXd& s) : s_(s) {
  if (s_.info() != Eigen::Success) throw std::runtime_error("two atoms are too close to each other");
}

void Orbitals::diagonalise(const MatrixXd& f) {
  MatrixXd g = s_.matrixL().solve(f);
  g = s_.matrixL().solve(g.transpose()).eval();
  MatrixXd v;
  if (!symmetricEigen(g, e_, v)) throw std::runtime_error("the orbitals could not be found");
  c_ = s_.matrixU().solve(v);
}

// With f in the basis of the last orbitals, the occupied space is spanned by
// the columns of (1; x), where x solves
//     f_vo + f_vv x - x f_oo - x f_ov x = 0.
bool Orbitals::turn(const MatrixXd& f, int nocc, double error) {
  const int n = int(f.rows()), nv = n - nocc;
  if (c_.rows() != n || nocc < 1 || nv < 1) return false;
  const MatrixXd fc = f * c_;
  const MatrixXd g = c_.transpose() * fc;
  const auto oo = g.topLeftCorner(nocc, nocc), vv = g.bottomRightCorner(nv, nv), vo = g.bottomLeftCorner(nv, nocc);
  const VectorXd d = g.diagonal();
  if (d.tail(nv).minCoeff() - d.head(nocc).maxCoeff() < 0.02) return false;
  MatrixXd x = MatrixXd::Zero(nv, nocc), r = vo;
  double last = 1e9;
  for (int it = 0;; ++it) {
    const double left = r.cwiseAbs().maxCoeff();
    if (left < error) break;
    if (it == 12 || !(left < 0.7 * last)) return false;
    last = left;
    for (int i = 0; i < nocc; ++i) x.col(i).array() -= r.col(i).array() / (d.tail(nv).array() - d[i]);
    MatrixXd w = oo;
    w.noalias() += vo.transpose() * x;
    r = vo;
    r.noalias() += vv * x;
    r.noalias() -= x * w;
  }
  MatrixXd so = MatrixXd::Identity(nocc, nocc), sv = MatrixXd::Identity(nv, nv);
  so.noalias() += x.transpose() * x;
  sv.noalias() += x * x.transpose();
  MatrixXd co = c_.leftCols(nocc), cv = c_.rightCols(nv);
  co.noalias() += c_.rightCols(nv) * x;
  cv.noalias() -= c_.leftCols(nocc) * x.transpose();
  const Eigen::LLT<MatrixXd> lo(so), lv(sv);
  lo.matrixU().solveInPlace<Eigen::OnTheRight>(co);
  lv.matrixU().solveInPlace<Eigen::OnTheRight>(cv);
  c_ << co, cv;
  return true;
}
}  // namespace eccextb
