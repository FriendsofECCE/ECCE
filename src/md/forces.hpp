// Potential energy, forces and virial as a sum of terms.  A new interaction
// (bonds, angles) is one more ForceTerm; nothing else has to know of it.
#pragma once
#include <array>
#include <memory>
#include <vector>
#include "neighbor.hpp"
#include "system.hpp"

namespace md {

struct Energies {
  double lj = 0, coulomb = 0, bond = 0, angle = 0;
  double attraction = 0;           // of beads, see beads.hpp
  double total() const { return lj + coulomb + bond + angle + attraction; }
};

struct ForceResult {
  Energies e;
  std::vector<Vec3> f;             // kJ/mol/nm
  Vec3 virial;                     // sum r_a f_a per axis, kJ/mol, all atoms, without constraint forces
};

class ForceTerm {
 public:
  virtual ~ForceTerm() = default;
  // Adds to out; the list is up to date with the positions.
  virtual void add(const System& s, const NeighborList& list, ForceResult& out) = 0;
};

enum class Mixing { LorentzBerthelot, Geometric };
// What happens at the Lennard-Jones cutoff.  Shift: the pair energy is moved
// to zero there (the forces are those of Cut).  Tail: Cut plus the
// homogeneous-fluid correction to energy and pressure.  Wca: beads, every pair
// cut at its own minimum (beads.hpp).
enum class LJCutoff { Shift, Tail, Cut, Wca };

struct PairOverride { int a = 0, b = 0; double sigma = 0, epsilon = 0; };

struct Attraction { int a = 0, b = 0; double epsilon = 0, width = 0; };   // beads only

struct ForceOptions {
  double cutoff = 1.0;             // nm; 0 = none (only without a box)
  double skin = 0.1;               // nm
  Mixing mixing = Mixing::LorentzBerthelot;
  LJCutoff lj = LJCutoff::Shift;
  std::vector<PairOverride> pairs;
  std::vector<Attraction> attractions;
  double ewald_accuracy = 1e-5;
};

class BeadTerm;

class ForceField {
 public:
  ForceField(const System& s, const ForceOptions& opt);
  // May fold atoms into the box (neighbour list rebuild).
  const ForceResult& compute(System& s);
  // The same from a new neighbour list: the sums then run in the order they
  // have in a run started from these positions, which gives the same bits.
  const ForceResult& compute_afresh(System& s) { list_.invalidate(); return compute(s); }
  const ForceResult& last() const { return r_; }
  const NeighborList& neighbors() const { return list_; }
  const ForceOptions& options() const { return opt_; }
  void add_term(std::unique_ptr<ForceTerm> t) { terms_.push_back(std::move(t)); }

  // Beads only: a soft repulsion of this height between them; below 0 the real one.
  void soften(double height);

 private:
  void check_box(const System& s) const;
  ForceOptions opt_;
  NeighborList list_;
  std::vector<std::unique_ptr<ForceTerm>> terms_;
  BeadTerm* beads_ = nullptr;      // one of terms_
  ForceResult r_;
};

// Pressure in bar; 0 without a box.  Taken over the centres of the molecules:
// their kinetic energy, and the virial of the total forces on them.  Forces
// inside a molecule, those of constraints too, cancel in it, and it is the
// derivative of the energy when the box is scaled with the molecules' shapes kept.
double pressure(const System& s, const ForceResult& r);
Vec3 pressure_diagonal(const System& s, const ForceResult& r);
// Taken over the atoms, constraint forces included, as most programs print it.
// The same number for rigid molecules, whose size cannot change; with vibrating
// bonds it fluctuates more, about the same mean.
double atomic_pressure(const System& s, const ForceResult& r);

// One force array per thread, summed in thread order: with a static schedule
// a given number of threads always gives the same bits.
class ThreadForces {
 public:
  void prepare(size_t natoms);
  Vec3* mine();                    // inside a parallel region; zeroed
  void sum_into(std::vector<Vec3>& f);   // inside the same region
 private:
  std::vector<std::vector<Vec3>> buf_;
  size_t n_ = 0;
};

int max_threads();
int this_thread();                 // 0 outside a parallel region

// Energies and virials of the threads, summed in thread order as the forces
// are: OpenMP's reduction adds them in any order, which changes the last bits.
class ThreadSums {
 public:
  ThreadSums() : part_(max_threads()) {}
  void put(double energy, double coulomb, double wx, double wy, double wz) {
    part_[this_thread()] = {energy, coulomb, wx, wy, wz};
  }
  double total(int k) const {
    double t = 0;
    for (auto& p : part_) t += p[k];
    return t;
  }
 private:
  std::vector<std::array<double, 5>> part_;
};

}  // namespace md
