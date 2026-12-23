#include "davidson.hpp"

#include <algorithm>
#include <cmath>

namespace pw {
namespace {

// Orthonormal vectors that span x, those (nearly) dependent on others left out.
Eigen::MatrixXcd orthonormalise(Eigen::MatrixXcd x) {
  for (int pass = 0; pass < 2; ++pass) {
    for (Eigen::Index i = 0; i < x.cols(); ++i) x.col(i) /= std::max(x.col(i).norm(), 1e-300);
    const Eigen::MatrixXcd s = x.adjoint() * x;
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXcd> es(s);
    Eigen::Index drop = 0;
    while (drop < x.cols() && es.eigenvalues()[drop] < 1e-10) ++drop;
    const Eigen::Index keep = x.cols() - drop;
    x = (x * (es.eigenvectors().rightCols(keep) *
              es.eigenvalues().tail(keep).cwiseSqrt().cwiseInverse().asDiagonal())).eval();
  }
  return x;
}

}  // namespace

DavidsonResult davidson(const Hamiltonian& h, Eigen::Index bands, Eigen::Index occupied, double tolerance,
                        int maxIterations, Eigen::MatrixXcd& psi, Eigen::VectorXd& energies) {
  DavidsonResult r;
  const Eigen::Index n = psi.rows();
  const double loose = std::max(5 * tolerance, 1e-6);
  Eigen::MatrixXcd v = orthonormalise(std::move(psi));
  if (v.cols() < bands) throw Error("fewer plane waves or starting vectors than bands: raise the cutoff");
  const Eigen::Index most = std::min(n, std::max(4 * bands, std::max(bands + 12, v.cols() + 2 * bands)));
  Eigen::Index m = v.cols();
  Eigen::MatrixXcd basis(n, most), hbasis(n, most), sub = Eigen::MatrixXcd::Zero(most, most);
  auto append = [&](const Eigen::MatrixXcd& w, Eigen::Index at) {
    basis.middleCols(at, w.cols()) = w;
    hbasis.middleCols(at, w.cols()) = h.apply(w);
    r.applications += static_cast<int>(w.cols());
    const Eigen::Index now = at + w.cols();
    sub.block(0, at, now, w.cols()).noalias() = basis.leftCols(now).adjoint() * hbasis.middleCols(at, w.cols());
    sub.block(at, 0, w.cols(), now) = sub.block(0, at, now, w.cols()).adjoint();
    return now;
  };
  m = append(v, 0);
  const Eigen::VectorXd diagonal = h.diagonal();

  for (int it = 0;; ++it) {
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXcd> es(sub.topLeftCorner(m, m));
    energies = es.eigenvalues().head(bands);
    const Eigen::MatrixXcd u = es.eigenvectors().leftCols(bands);
    psi.noalias() = basis.leftCols(m) * u;
    Eigen::MatrixXcd hpsi = hbasis.leftCols(m) * u;
    std::vector<Eigen::Index> open;
    r.worst = 0;
    Eigen::MatrixXcd residual = hpsi - psi * energies.asDiagonal();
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
    Eigen::MatrixXcd w(n, add);
    for (Eigen::Index i = 0; i < add; ++i) {
      const double e = energies[open[i]];
      // About |diagonal - e| where that is large, never near zero.
      const Eigen::ArrayXd x = 2 * (diagonal.array() - e);
      w.col(i) = residual.col(open[i]).array() / (0.5 * (1 + x + (1 + (x - 1).square()).sqrt()));
      w.col(i) /= std::max(w.col(i).norm(), 1e-300);
    }
    for (int pass = 0; pass < 2; ++pass) {
      const Eigen::MatrixXcd overlap = basis.leftCols(m).adjoint() * w;
      w.noalias() -= basis.leftCols(m) * overlap;
    }
    w = orthonormalise(std::move(w));
    w.noalias() -= basis.leftCols(m) * (basis.leftCols(m).adjoint() * w).eval();
    w = orthonormalise(std::move(w));
    if (w.cols() == 0) return r;
    m = append(w, m);
  }
}

}  // namespace pw
