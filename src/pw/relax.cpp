#include "relax.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace pw {
namespace {

// Second derivatives to start from: a soft bond, Hartree/bohr^2, and a bulk
// modulus of 1500 kbar, Hartree/bohr^3.
constexpr double kBond = 0.3, kElastic = 0.005;
constexpr double kRadius = 0.3, kLargestRadius = 0.6;   // bohr, of the step of all atoms together
constexpr double kSmallestRadius = 1e-6;

// No bond is shorter than 0.74 Å (H2); a nearest contact cut to 60 % is a collapse, not a relaxation.
constexpr double kShortest = 0.5 / kBohrAngstrom, kShrink = 0.6;

struct Contact {
  double distance = std::numeric_limits<double>::infinity();
  std::size_t a = 0, b = 0;
};

// Shortest distance between any two atoms, periodic images included (an atom and its own image too).
Contact shortest(const Crystal& c) {
  Contact best;
  for (std::size_t i = 0; i < c.atoms.size(); ++i)
    for (std::size_t j = i; j < c.atoms.size(); ++j) {
      Vector3d f = c.cell.fractional(c.atoms[j].r - c.atoms[i].r);
      for (int k = 0; k < 3; ++k) f[k] -= std::round(f[k]);
      for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
          for (int z = -1; z <= 1; ++z) {
            if (i == j && x == 0 && y == 0 && z == 0) continue;
            const double d = c.cell.cartesian(f + Vector3d(x, y, z)).norm();
            if (d < best.distance) best = {d, i, j};
          }
    }
  return best;
}

std::string format(const char* form, double x, double y, double z = 0) {
  char b[400];
  std::snprintf(b, sizeof b, form, x, y, z);
  return b;
}

}  // namespace

TrustBfgs::TrustBfgs(Eigen::VectorXd start, const Eigen::VectorXd& curvature, double radius, double largestRadius, double noise)
    : x_(start), trial_(std::move(start)), b_(curvature.asDiagonal()), radius_(radius), largest_(largestRadius), noise_(noise) {}

bool TrustBfgs::report(double energy, const Eigen::VectorXd& gradient, bool enough) {
  bool better = true;
  if (!first_) {
    const Eigen::VectorXd s = trial_ - x_, bs = b_ * s;
    Eigen::VectorXd y = gradient - g_;
    const double sbs = s.dot(bs), slope = g_.dot(s), change = energy - e_, predicted = slope + sbs / 2;
    // Near the minimum the energy no longer tells the points apart, the gradient does;
    // at the minimum the gradient is noise too, and going back would only shrink the radius to nothing.
    better = change <= 0 || (change < noise_ && (enough || gradient.norm() <= g_.norm()));
    if (!better) radius_ = s.norm() * std::clamp(-slope / (2 * std::max(change - slope, 1e-300)), 0.1, 0.5);
    else if (-predicted > noise_ && change > 0.25 * predicted) radius_ = s.norm() / 2;
    else if (s.norm() > 0.8 * radius_) radius_ = std::min(largest_, 2 * radius_);
    // Powell's damping keeps the model convex where the energy is not.
    const double sy = s.dot(y);
    if (sbs > 0) {
      if (sy < 0.2 * sbs) y = bs + 0.8 * sbs / (sbs - sy) * (y - bs);
      b_ += y * y.transpose() / s.dot(y) - bs * bs.transpose() / sbs;
    }
  }
  first_ = false;
  if (better) { x_ = trial_; e_ = energy; g_ = gradient; }
  step();
  return better;
}

void TrustBfgs::step() {
  const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(b_);
  const Eigen::VectorXd g = es.eigenvectors().transpose() * g_;
  const Eigen::ArrayXd curvature = es.eigenvalues().array().max(1e-6);
  auto at = [&](double shift) -> Eigen::VectorXd { return (-g.array() / (curvature + shift)).matrix(); };
  Eigen::VectorXd s = at(0);
  if (s.norm() > radius_) {
    double low = 0, high = g.norm() / radius_;   // here the step is inside for certain
    for (int i = 0; i < 100; ++i) {
      const double middle = (low + high) / 2;
      (at(middle).norm() > radius_ ? low : high) = middle;
    }
    s = at(high);
  }
  trial_ = x_ + es.eigenvectors() * s;
}

Relaxation relax(std::unique_ptr<PlaneWaveSystem> first, const ScfOptions& asked, const RelaxOptions& o, const RelaxReport& report) {
  const Crystal start = first->crystal();
  ScfOptions scf = first->options();
  // One set of waves in every cell: with a new set in each, the energy would jump as waves come and go.
  if (o.cell && !scf.waveCell) scf.waveCell = start.cell;
  const Eigen::Index n = static_cast<Eigen::Index>(start.atoms.size()), all = 3 * n + (o.cell ? 9 : 0);
  auto fixed = [&](Eigen::Index a) { return !o.fixed.empty() && o.fixed[static_cast<std::size_t>(a)]; };

  const auto count = std::count(o.fixed.begin(), o.fixed.end(), true);
  const bool held = count > 0 && count < n;

  // Variables: the atoms in the starting cell, and the symmetric matrix D of
  // a -> a D, r -> D^T r less one, times a length that makes both alike.
  const double length = 2 * std::cbrt(start.cell.volume);
  Eigen::VectorXd x = Eigen::VectorXd::Zero(all), curvature = Eigen::VectorXd::Constant(all, kBond);
  for (Eigen::Index a = 0; a < n; ++a) x.segment<3>(3 * a) = start.atoms[static_cast<std::size_t>(a)].r;
  if (o.cell) curvature.tail<9>().setConstant(start.cell.volume * kElastic / (length * length));
  auto strain = [&](const Eigen::VectorXd& v) -> Eigen::Matrix3d {
    Eigen::Matrix3d d = Eigen::Matrix3d::Identity();
    if (o.cell) d += Eigen::Map<const Eigen::Matrix3d>(v.data() + 3 * n) / length;
    return d;
  };

  TrustBfgs minimiser(x, curvature, kRadius, kLargestRadius, std::max(0.01 * o.energy, 10 * scf.tolerance));
  Relaxation best;
  std::unique_ptr<PlaneWaveSystem> system = std::move(first);
  for (int number = 1; number <= o.maxSteps; ++number) {
    const Eigen::Matrix3d d = strain(minimiser.trial());
    if (number > 1) {
      Crystal c = start;
      if (o.cell) c.cell = Cell(start.cell.a * d);
      for (Eigen::Index a = 0; a < n; ++a)
        c.atoms[static_cast<std::size_t>(a)].r = d.transpose() * minimiser.trial().segment<3>(3 * a);
      system = std::make_unique<PlaneWaveSystem>(std::move(c), scf);
    }
    if (report.begin) report.begin();
    const ScfStart from{best.system.get(), &best.scf};
    ScfResult r = system->run(report.iteration, number > 1 ? &from : nullptr);
    best.steps = number;
    if (!r.converged) {
      best.trouble = "the self-consistent field of step " + std::to_string(number) + " did not converge";
      if (number == 1) { best.system = std::move(system); best.scf = std::move(r); }
      return best;
    }
    Forces f = forces(*system, r, held);
    std::optional<Stress> s;
    if (o.cell) s = stress(*system, r);

    RelaxStep step;
    step.number = number;
    step.energy = r.energy.total();
    step.enthalpy = step.energy + (o.cell ? o.target * system->crystal().cell.volume : 0);
    step.change = number > 1 ? step.enthalpy - best.enthalpy : 0;
    Eigen::VectorXd g = Eigen::VectorXd::Zero(all);
    for (Eigen::Index a = 0; a < n; ++a) {
      if (fixed(a)) continue;
      const Vector3d& force = f.total[static_cast<std::size_t>(a)];
      g.segment<3>(3 * a) = -d * force;
      step.largestForce = std::max(step.largestForce, force.norm());
    }
    if (o.cell) {
      const Eigen::Matrix3d excess = o.target * Eigen::Matrix3d::Identity() - s->total;
      step.largestStress = excess.cwiseAbs().maxCoeff();
      Eigen::Matrix3d by = d.transpose().inverse() * excess * system->crystal().cell.volume / length;
      by = ((by + by.transpose()) / 2).eval();
      g.tail<9>() = Eigen::Map<const Eigen::VectorXd>(by.data(), 9);
    }
    const bool enough = step.largestForce <= o.force && (!o.cell || step.largestStress <= o.pressure);
    step.accepted = minimiser.report(step.enthalpy, g, enough);
    best.converged = step.accepted && enough && std::fabs(step.change) <= o.energy;
    step.last = best.converged;
    step.crystal = &system->crystal();
    step.forces = &f;
    step.stress = s ? &*s : nullptr;
    if (report.step) report.step(step);
    if (step.accepted) {
      best.system = std::move(system);
      best.scf = std::move(r);
      best.forces = std::move(f);
      best.stress = std::move(s);
      best.enthalpy = step.enthalpy;
    }
    if (best.converged && o.cell) {
      best.constantSet = best.scf.energy.total();
      best.constantWaves = best.system->density().size();
      ScfOptions own = asked;
      own.waveCell.reset();
      best.system = std::make_unique<PlaneWaveSystem>(best.system->crystal(), own);
      if (report.begin) report.begin();
      best.scf = best.system->run(report.iteration);
      best.fresh = best.scf.converged;
      if (!best.fresh) {
        best.converged = false;
        best.trouble = "the self-consistent field with fresh plane waves did not converge";
        return best;
      }
      best.forces = forces(*best.system, best.scf, held);
      best.stress = stress(*best.system, best.scf);
    }
    if (best.converged) return best;
    if (minimiser.radius() < kSmallestRadius) {
      best.trouble = "no lower energy is found along the forces; a smaller 'convergence' or a higher cutoff may help";
      return best;
    }
  }
  best.trouble = "the limits were not reached in " + std::to_string(o.maxSteps) + " steps";
  return best;
}

std::vector<std::string> collapseWarnings(const Crystal& start, const Crystal& end) {
  std::vector<std::string> out;
  const double ratio = end.cell.volume / start.cell.volume, a3 = std::pow(kBohrAngstrom, 3);
  if (ratio < 0.5 || ratio > 2)
    out.push_back(format("the cell volume went from %.1f Å³ to %.1f Å³ (%.0f %% of the start). A change this large is rarely real:"
                         " check the starting structure, the pseudopotentials and the cutoff before using the result",
                         start.cell.volume * a3, end.cell.volume * a3, 100 * ratio));
  const Contact before = shortest(start), after = shortest(end);
  if (after.distance < kShortest || after.distance < kShrink * before.distance) {
    const auto name = [&](std::size_t a) { return end.species[static_cast<std::size_t>(end.atoms[a].species)].name + " " + std::to_string(a + 1); };
    out.push_back("atoms " + name(after.a) + " and " + name(after.b) +
                  format(" are %.2f Å apart; the shortest distance at the start was %.2f Å. Atoms this close usually mean a"
                         " wrong starting structure or too low a cutoff: check the structure before using the result",
                         after.distance * kBohrAngstrom, before.distance * kBohrAngstrom));
  }
  return out;
}

}  // namespace pw
