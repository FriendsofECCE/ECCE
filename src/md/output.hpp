// The plain-text output of ecce-md and the trajectory.
#pragma once
#include <ostream>
#include "beads.hpp"
#include "input.hpp"

namespace md {

struct Thermo {
  long step = 0;
  double time = 0, temperature = 0, potential = 0, kinetic = 0, total = 0, lj = 0, coulomb = 0, pressure = 0;
  double conserved = 0, volume = 0, density = 0;   // density in g/cm^3
  // With molecules only: temperature of their centres and of the motion inside
  // (rotation, vibration), pressure over the atoms, bond and angle energy.
  double t_centres = 0, t_inside = 0, atomic_pressure = 0, bonded = 0;
};
Thermo measure(const System& s, const ForceResult& r, long step, double time, double exchanged);

// Averages over every step of the production, not only the printed ones.
class Averages {
 public:
  explicit Averages(Ensemble e) : ensemble_(e) {}
  void add(const Thermo& t);
  long count() const { return n_; }
  void write(std::ostream& os, const System& s, const Input& in) const;
 private:
  static constexpr int kN = 11;
  Ensemble ensemble_;
  long n_ = 0;
  double mean_[kN] = {0}, m2_[kN] = {0};
  double tmean_ = 0, tt_ = 0, te_ = 0;   // straight line through the conserved quantity
};

void write_header(std::ostream& os, const Input& in, int threads);
void write_thermo_head(std::ostream& os, const System& s, Ensemble e);
void write_thermo(std::ostream& os, const Thermo& t, const System& s, Ensemble e);
// The line in the table where the averages start.
void write_chains(std::ostream& os, const ChainSize& c);
void write_production(std::ostream& os, const Input& in);
void write_final(std::ostream& os, const Input& in, const System& s, const ForceResult& r);
// One frame of a .gro file, atoms folded into the box, molecules whole with
// their centres in it. After the velocities come the box lengths the molecule has
// crossed: x + n * box is its path, which mdanalysis needs for the displacement.
void write_frame(std::ostream& os, const System& s, const std::string& title, double time, int decimals);

}  // namespace md
