// Lattice planes (h k l) of a triclinic cell, clipped to the cell (#992).
// No dependencies: used by the Builder's plane tool and by the tests.
#ifndef LATTICEPLANE_H
#define LATTICEPLANE_H

#include <array>
#include <vector>

namespace LatticePlane {

typedef std::array<double, 3> Vec;
/// The cell as three row vectors (Angstrom).
typedef std::array<Vec, 3> Cell;

struct Polygon {
  /// Corners in Cartesian coordinates, in order around the polygon.
  std::vector<Vec> corners;
  double area = 0.0;
  /// The plane is h f1 + k f2 + l f3 = offset in fractional coordinates.
  int offset = 0;
};

/// Cell volume (signed: negative for a left-handed set of vectors).
double volume(const Cell& c);
/// d_hkl = 1/|h a* + k b* + l c*| in Angstrom; 0 for (0 0 0) or a flat cell.
double dSpacing(const Cell& c, int h, int k, int l);
/// The plane h f1 + k f2 + l f3 = offset inside the cell; no corners
/// when it only touches an edge or a corner.
Polygon clip(const Cell& c, int h, int k, int l, int offset);
/// The planes shown for (h k l): one (the first that cuts the cell's
/// inside, so 111 is the triangle through a, b, c) or the whole family
/// (every offset that cuts the cell, both faces of 100 included).
std::vector<Polygon> planes(const Cell& c, int h, int k, int l, bool family);

}  // namespace LatticePlane

#endif
