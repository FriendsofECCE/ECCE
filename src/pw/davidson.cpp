#include "davidson.hpp"

#include <algorithm>
#include <cmath>
#include <type_traits>

#include "kernels.hpp"

namespace pw {
namespace {

template <class R> using Matrix = Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic>;

Eigen::MatrixXcd applied(const Hamiltonian& h, const Eigen::MatrixXcd& x) { return h.apply(x); }
Eigen::MatrixXcf applied(const Hamiltonian& h, const Eigen::MatrixXcf& x) { return h.applySingle(x); }

// a^H x of the first m columns of a.
template <class R>
Matrix<R> overlaps(const Matrix<R>& a, Eigen::Index m, const Matrix<R>& x) {
  Matrix<R> out(m, x.cols());
  kernels<R>().adjointTimes(a.rows(), m, x.cols(), a.data(), x.data(), out.data());
  return out;
}
// The first m columns of a, times b.
template <class R>
Matrix<R> product(const Matrix<R>& a, Eigen::Index m, const Matrix<R>& b) {
  Matrix<R> out(a.rows(), b.cols());
  kernels<R>().times(a.rows(), m, b.cols(), a.data(), b.data(), out.data());
  return out;
}

// Orthonormal vectors that span x, those (nearly) dependent on others left out.
template <class R>
Matrix<R> orthonormalise(Matrix<R> x) {
  const double dependent = std::is_same<R, float>::value ? 1e-5 : 1e-10;
  for (int pass = 0; pass < 2; ++pass) {
    for (Eigen::Index i = 0; i < x.cols(); ++i) x.col(i) /= std::max(x.col(i).norm(), std::is_same<R, float>::value ? R(1e-30) : R(1e-300));
    const Eigen::MatrixXcd s = overlaps<R>(x, x.cols(), x).template cast<cplx>();
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXcd> es(s);
    Eigen::Index drop = 0;
    while (drop < x.cols() && es.eigenvalues()[drop] < dependent) ++drop;
    const Eigen::Index keep = x.cols() - drop;
    const Eigen::MatrixXcd turn = es.eigenvectors().rightCols(keep) * es.eigenvalues().tail(keep).cwiseSqrt().cwiseInverse().asDiagonal();
    x = product<R>(x, x.cols(), turn.template cast<std::complex<R>>());
  }
  return x;
}

template <class R>
DavidsonResult solve(const Hamiltonian& h, Eigen::Index bands, Eigen::Index occupied, double tolerance,
                     int maxIterations, Matrix<R>& psi, Eigen::VectorXd& energies) {
  DavidsonResult r;
  const Eigen::Index n = psi.rows();
  const double loose = std::max(5 * tolerance, 1e-6);
  Matrix<R> v = orthonormalise<R>(std::move(psi));
  if (v.cols() < bands) throw Error("fewer plane waves or starting vectors than bands: raise the cutoff");
  const Eigen::Index most = std::min(n, std::max(4 * bands, std::max(bands + 12, v.cols() + 2 * bands)));
  Eigen::Index m = v.cols();
  Matrix<R> basis(n, most), hbasis(n, most);
  Eigen::MatrixXcd sub = Eigen::MatrixXcd::Zero(most, most);
  auto append = [&](const Matrix<R>& w, Eigen::Index at) {
    basis.middleCols(at, w.cols()) = w;
    const Matrix<R> hw = applied(h, w);
    hbasis.middleCols(at, w.cols()) = hw;
    r.applications += static_cast<int>(w.cols());
    const Eigen::Index now = at + w.cols();
    sub.block(0, at, now, w.cols()) = overlaps<R>(basis, now, hw).template cast<cplx>();
    for (Eigen::Index j = at; j < now; ++j)
      for (Eigen::Index i = 0; i < j; ++i) sub(j, i) = std::conj(sub(i, j));
    return now;
  };
  m = append(v, 0);
  const Eigen::VectorXd diagonal = h.diagonal();

  for (int it = 0;; ++it) {
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXcd> es(sub.topLeftCorner(m, m));
    energies = es.eigenvalues().head(bands);
    const Matrix<R> u = es.eigenvectors().leftCols(bands).template cast<std::complex<R>>();
    psi = product<R>(basis, m, u);
    const Matrix<R> hpsi = product<R>(hbasis, m, u);
    std::vector<Eigen::Index> open;
    r.worst = 0;
    const Matrix<R> residual = hpsi - psi * energies.template cast<R>().asDiagonal();
    for (Eigen::Index b = 0; b < bands; ++b) {
      const double norm = residual.col(b).squaredNorm();
      if (b < occupied) r.worst = std::max(r.worst, norm);
      if (norm > (b < occupied ? tolerance : loose)) open.push_back(b);
    }
    r.converged = open.empty();
    if (r.converged || it >= maxIterations || m == n) return r;

    const Eigen::Index add = static_cast<Eigen::Index>(open.size());
    if (m + add > most) {   // start again from the bands
      m = bands;
      basis.leftCols(m) = psi;
      hbasis.leftCols(m) = hpsi;
      sub.topLeftCorner(m, m) = energies.cast<cplx>().asDiagonal();
    }
    Matrix<R> w(n, add);
    for (Eigen::Index i = 0; i < add; ++i) {
      const double e = energies[open[i]];
      // About |diagonal - e| where that is large, never near zero.
      const Eigen::ArrayXd x = 2 * (diagonal.array() - e);
      w.col(i) = residual.col(open[i]).array() / (0.5 * (1 + x + (1 + (x - 1).square()).sqrt())).template cast<R>();
      w.col(i) /= std::max(w.col(i).norm(), std::is_same<R, float>::value ? R(1e-30) : R(1e-300));
    }
    const auto project = [&] {
      const Matrix<R> overlap = overlaps<R>(basis, m, w);
      kernels<R>().addTimes(n, m, w.cols(), R(-1), basis.data(), overlap.data(), w.data());
    };
    project();
    project();
    w = orthonormalise<R>(std::move(w));
    project();
    w = orthonormalise<R>(std::move(w));
    if (w.cols() == 0) return r;
    m = append(w, m);
  }
}

}  // namespace

DavidsonResult davidson(const Hamiltonian& h, Eigen::Index bands, Eigen::Index occupied, double tolerance,
                        int maxIterations, Eigen::MatrixXcd& psi, Eigen::VectorXd& energies, bool single) {
  DavidsonResult first;
  if (single) {
    // Rounding leaves about 1e-6 |H psi| in the residual, 1e-12 in its square.
    Matrix<float> rough = psi.cast<std::complex<float>>();
    first = solve<float>(h, bands, occupied, tolerance, maxIterations, rough, energies);
    psi = rough.cast<cplx>();
    if (first.converged) return first;
  }
  DavidsonResult r = solve<double>(h, bands, occupied, tolerance, maxIterations, psi, energies);
  r.applications += first.applications;
  return r;
}

}  // namespace pw
