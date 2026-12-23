// Relaxation of the atoms, or of cell and atoms together, to the nearest minimum
// of the energy (with a pressure: of the enthalpy).
#pragma once
#include <functional>
#include <memory>
#include <optional>

#include "forces.hpp"
#include "stress.hpp"

namespace pw {

// Minimiser with a BFGS model of the second derivatives, trusted within a radius.
// Evaluate at trial(), hand the result to report(), and so on.
class TrustBfgs {
 public:
  TrustBfgs(Eigen::VectorXd start, const Eigen::VectorXd& curvature, double radius, double largestRadius, double noise);
  const Eigen::VectorXd& trial() const { return trial_; }
  // Whether the trial point is the best so far; if not, the next one starts again from the best.
  bool report(double energy, const Eigen::VectorXd& gradient);
  double radius() const { return radius_; }

 private:
  void step();
  Eigen::VectorXd x_, g_, trial_;
  Eigen::MatrixXd b_;
  double e_ = 0, radius_, largest_, noise_;
  bool first_ = true;
};

struct RelaxOptions {
  bool atoms = false, cell = false;      // cell: the atoms too
  std::vector<bool> fixed;               // per atom; in a cell that changes its fractional coordinates are kept
  double energy = 1e-5;                  // limits: change of the last step, Hartree
  double force = 2e-4;                   // length of the largest force, Hartree/bohr
  double pressure = 0.5 / kHartreeBohr3Kbar;     // largest component of stress - target, Hartree/bohr^3
  double target = 0;                     // Hartree/bohr^3
  int maxSteps = 100;
};

struct RelaxStep {
  int number = 0;
  bool accepted = false, last = false;
  double energy = 0, change = 0;         // Hartree; the enthalpy with a target pressure; change from the best before
  double largestForce = 0;               // of the atoms that may move
  double largestStress = 0;              // component of stress - target
  const Crystal* crystal = nullptr;
  const Forces* forces = nullptr;
  const Stress* stress = nullptr;        // null at a fixed cell
};

struct RelaxReport {
  std::function<void()> begin;                       // before each SCF
  std::function<void(const Iteration&)> iteration;
  std::function<void(const RelaxStep&)> step;
};

struct Relaxation {
  bool converged = false;
  std::string trouble;                   // why not
  int steps = 0;
  std::unique_ptr<PlaneWaveSystem> system;   // the best geometry; everything below belongs to it
  ScfResult scf;
  Forces forces;
  std::optional<Stress> stress;
  double energy = 0;                     // as RelaxStep::energy
};

// first: the start, with waveCell set to its own cell if the cell is to change.
Relaxation relax(std::unique_ptr<PlaneWaveSystem> first, const RelaxOptions& options, const RelaxReport& report);

}  // namespace pw
