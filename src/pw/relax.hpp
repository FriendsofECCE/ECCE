// Relaxation of the atoms, or of cell and atoms together, to the nearest minimum
// of the energy (with a pressure: of the enthalpy).
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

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
  // enough: its gradient is within the limits asked for.
  bool report(double energy, const Eigen::VectorXd& gradient, bool enough = false);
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
  double energy = 0;                     // total energy, Hartree
  double enthalpy = 0;                   // the same plus target pressure times volume if the cell changes; is minimised
  double change = 0;                     // of the enthalpy, from the best geometry before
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
  double enthalpy = 0;
  // The relaxed cell once more with the plane waves the cutoff gives in it:
  bool fresh = false;                    // done; scf, forces and stress above are then of this run
  double constantSet = 0;                // total energy with the waves of the starting cell
  std::size_t constantWaves = 0;         // of the density, in the starting cell
};

// first: the start.  asked: the options as given, before the start filled them in.
Relaxation relax(std::unique_ptr<PlaneWaveSystem> first, const ScfOptions& asked, const RelaxOptions& options, const RelaxReport& report);

// Plain-language warnings when the end looks like a collapse rather than a minimum:
// the volume halved or doubled, or two atoms far closer than any pair at the start.
std::vector<std::string> collapseWarnings(const Crystal& start, const Crystal& end);

}  // namespace pw
