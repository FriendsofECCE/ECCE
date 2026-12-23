// Time integration and energy minimisation.
#pragma once
#include <functional>
#include "forces.hpp"

namespace md {

class Integrator {
 public:
  virtual ~Integrator() = default;
  // One step; on entry and on return ff.last() belongs to s.
  virtual void step(System& s, ForceField& ff) = 0;
  // Energy taken in so far from a heat bath or a piston, kJ/mol: the total
  // energy minus this is the conserved quantity.
  virtual double exchanged() const { return 0; }
};

// Velocity Verlet, NVE, with constraints.  Thermostat and barostat: ensemble.hpp.
class VelocityVerlet : public Integrator {
 public:
  // exchanged: what an equilibration before it took in.
  explicit VelocityVerlet(double dt, double exchanged = 0) : dt_(dt), exchanged_(exchanged) {}
  double exchanged() const override { return exchanged_; }
  void step(System& s, ForceField& ff) override;
 protected:
  void kick(System& s, const std::vector<Vec3>& f, double h);
  void drift(System& s, double h);
  double dt_, exchanged_;
};

enum class Minimizer { Fire, SteepestDescent };

struct MinimizeOptions {
  Minimizer method = Minimizer::Fire;
  double fmax = 10.0;              // kJ/mol/nm, largest force on an atom
  int max_steps = 5000;
  double max_move = 0.01;          // nm, longest move of an atom in one step
};

struct MinimizeResult { bool converged = false; int steps = 0; double fmax = 0; };

double largest_force(const std::vector<Vec3>& f);
// Leaves ff.last() at the final positions.  report(step, fmax) after every
// step, step 0 being the start.  Velocities are left alone.
MinimizeResult minimize(System& s, ForceField& ff, const MinimizeOptions& o,
                        const std::function<void(int, double)>& report);

}  // namespace md
