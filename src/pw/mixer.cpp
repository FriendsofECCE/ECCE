#include "mixer.hpp"

namespace pw {

double electrostaticNorm(const Cell& cell, const PlaneWaves& g, const Eigen::VectorXcd& d) {
  double sum = 0;
  for (Eigen::Index i = 1; i < d.size(); ++i) sum += std::norm(d[i]) / g.q2[i];
  return 2 * kPi * cell.volume * sum;
}

double magneticNorm(const Cell& cell, const Eigen::VectorXcd& d) {
  return cell.volume / (2 * kPi) * d.squaredNorm();
}

Mixer::Mixer(const Cell& cell, const PlaneWaves& g, double beta, double kerker, bool spin, std::size_t history)
    : metric_(g.q2.size() * (spin ? 2 : 1)), step_(metric_.size()), history_(history) {
  metric_.setConstant(cell.volume / (2 * kPi));
  step_.setConstant(beta);
  metric_[0] = step_[0] = 0;   // the number of electrons does not change
  for (Eigen::Index i = 1; i < g.q2.size(); ++i) {
    metric_[i] = 2 * kPi * cell.volume / g.q2[i];
    step_[i] = beta * g.q2[i] / (g.q2[i] + kerker * kerker);
  }
}

Eigen::VectorXcd Mixer::next(const Eigen::VectorXcd& in, const Eigen::VectorXcd& out) {
  in_.push_back(in);
  residual_.push_back(out - in);
  if (in_.size() > history_) { in_.pop_front(); residual_.pop_front(); }
  const Eigen::Index m = static_cast<Eigen::Index>(in_.size()) - 1;
  Eigen::VectorXcd x = in_.back(), f = residual_.back();
  if (m > 0) {
    // The combination of the earlier steps that leaves the smallest residual,
    // each difference scaled to unit length.
    Eigen::MatrixXd a(m, m);
    Eigen::VectorXd b(m), scale(m);
    std::vector<Eigen::VectorXcd> df(m);
    auto product = [&](const Eigen::VectorXcd& p, const Eigen::VectorXcd& q) {
      return (metric_.array() * (p.conjugate().array() * q.array()).real()).sum();
    };
    for (Eigen::Index i = 0; i < m; ++i) {
      df[i] = f - residual_[i];
      scale[i] = 1 / std::sqrt(std::max(product(df[i], df[i]), 1e-300));
      df[i] *= scale[i];
    }
    for (Eigen::Index i = 0; i < m; ++i) {
      b[i] = product(df[i], f);
      for (Eigen::Index j = 0; j < m; ++j) a(i, j) = product(df[i], df[j]);
    }
    Eigen::CompleteOrthogonalDecomposition<Eigen::MatrixXd> solve(m, m);
    solve.setThreshold(1e-10);
    const Eigen::VectorXd c = solve.compute(a).solve(b);
    const Eigen::VectorXcd last = in_.back();
    for (Eigen::Index i = 0; i < m; ++i) {
      x -= c[i] * scale[i] * (last - in_[i]);
      f -= c[i] * df[i];
    }
  }
  return x + step_.asDiagonal() * f;
}

}  // namespace pw
