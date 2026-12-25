// Simple beads: a soft repulsion, FENE bonds and, between beads that like each
// other, a smooth attraction of chosen width.
#pragma once
#include "ensemble.hpp"
#include "forces.hpp"

namespace md {

// One kind of pair: Lennard-Jones cut at its minimum and shifted to zero there
// (WCA), and beyond the minimum -epsilon cos^2, down to 0 over the width.
struct BeadPair {
  double sigma = 0, epsilon = 0, attraction = 0, width = 0;
  double contact() const;          // the minimum, 2^(1/6) sigma
  double range() const { return contact() + (attraction > 0 ? width : 0); }
};

// Of types a and b, row by row.
std::vector<BeadPair> bead_pairs(const System& s, const ForceOptions& o);
double bead_range(const System& s, const ForceOptions& o);

// Pairs and FENE bonds.  Bonded beads are not in the list: the bond adds their
// repulsion and attraction itself, so that they keep it while the others are
// pushed apart.
class BeadTerm : public ForceTerm {
 public:
  BeadTerm(const System& s, const ForceOptions& o);
  void add(const System& s, const NeighborList& list, ForceResult& out) override;
  // Not below 0: a (1 + cos(pi r / contact)) in place of every pair but the bonded.
  void soften(double a) { soft_ = a; }

 private:
  struct P { double c6, c12, shift, contact, contact2, range2, attraction, width; };
  struct Fene { int i, j; double k, r02; };
  static double pair(const P& p, double r2, double& attraction, double& fr);
  size_t nt_;
  double soft_ = -1;
  std::vector<P> p_;
  std::vector<Fene> bonds_;
  ThreadForces tf_;
};

// Langevin dynamics, the BAOAB splitting (Leimkuhler and Matthews, Appl. Math.
// Res. eXpress 2013, 34).  The noise has three values with the moments of a
// normal number up to the fifth (Duenweg and Paul, Int. J. Mod. Phys. C 2, 817
// (1991)); it depends on seed, step and bead alone, so neither a restart nor
// the number of threads changes it.
class Langevin : public Integrator {
 public:
  // max_move > 0: no bead moves further in one step.
  Langevin(double dt, const EnsembleOptions& o, uint64_t seed, long step, double exchanged, double max_move = 0);
  void step(System& s, ForceField& ff) override;
  double exchanged() const override { return exchanged_; }

 private:
  double dt_, c_, kt_, exchanged_, max_move_;
  uint64_t seed_;
  long step_;
};

// Chains made without regard to each other: a soft repulsion that grows, with
// short moves.  Velocities have to be drawn afterwards.
void push_apart(System& s, const ForceOptions& o, long steps, double temperature, uint64_t seed);

// Mean size of the molecules with FENE bonds.
struct ChainSize {
  long samples = 0, bonds = 0, chains = 0;
  double bond = 0, end2 = 0, gyration2 = 0;      // sums
  void add(const System& s);
};

}  // namespace md
