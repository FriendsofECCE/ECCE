// Neighbour list (each pair once) built from a cell list.
#pragma once
#include <vector>
#include "system.hpp"

namespace md {

// Nearest image of a separation of two atoms that both lie within half a box
// outside [0, L); true between two rebuilds because skin <= L/2.
struct MinimumImage {
  Vec3 L, h;
  explicit MinimumImage(const System& s) : L(s.periodic ? s.box : Vec3()), h{1e300, 1e300, 1e300} {
    if (s.periodic) h = 0.5 * s.box;
  }
  // No branch: which side an atom lies on is unpredictable, and this is the
  // innermost loop.
  static double fold(double d, double l, double hl) { return d - l * ((d > hl) - (d < -hl)); }
  Vec3 operator()(const Vec3& a, const Vec3& b) const {
    return {fold(a.x - b.x, L.x, h.x), fold(a.y - b.y, L.y, h.y), fold(a.z - b.z, L.z, h.z)};
  }
};

class NeighborList {
 public:
  // cutoff <= 0: every pair (only without a box).
  NeighborList(double cutoff, double skin) : rc_(cutoff), skin_(skin) {}
  // Rebuilds when an atom has moved more than half the skin or the box has
  // changed; folds the atoms into the box then.  Returns true on a rebuild.
  bool update(System& s);
  // The next update() rebuilds in any case.
  void invalidate() { x0_.clear(); }
  const std::vector<int>& of(size_t i) const { return list_[i]; }
  size_t pairs() const;
  long builds() const { return builds_; }

 private:
  void build(System& s);
  double rc_, skin_;
  std::vector<std::vector<int>> list_;
  std::vector<Vec3> x0_;
  Vec3 box0_;
  long builds_ = 0;
};

}  // namespace md
