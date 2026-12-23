// Interactions inside molecules: harmonic bonds and angles, and what the
// Coulomb sums count between excluded pairs taken out again.
#pragma once
#include "forces.hpp"

namespace md {

class BondedTerm : public ForceTerm {
 public:
  void add(const System& s, const NeighborList&, ForceResult& out) override;
};

// The neighbour list leaves excluded pairs out, but the reciprocal part of
// the Ewald sum (alpha > 0) holds erf(alpha r)/r of every pair, and the direct
// sum (alpha = 0) 1/r.
class ExclusionTerm : public ForceTerm {
 public:
  explicit ExclusionTerm(double alpha) : alpha_(alpha) {}
  void add(const System& s, const NeighborList&, ForceResult& out) override;
 private:
  double alpha_;
};

}  // namespace md
