// Convex hull of a handful of points, for coordination polyhedra (#1432).
// Brute force over point triples: coordination numbers are 4-12, where
// O(n^4) is a few thousand operations and needs no robust predicates.
#ifndef CONVEXHULL_H
#define CONVEXHULL_H

#include <array>
#include <vector>

namespace ConvexHull {

typedef std::array<double, 3> Point;

/// Faces of the hull of `pts`, each a polygon of indices into `pts`,
/// counter-clockwise seen from outside. Coplanar facets are merged into one
/// polygon; a point within `tol` (Angstrom) of a face plane is on it.
/// All points in one plane give a single face; collinear points, or fewer
/// than three, give none.
std::vector<std::vector<int>> faces(const std::vector<Point>& pts,
                                    double tol = 0.02);

/// Undirected edges (i < j) of the faces, each once.
std::vector<std::array<int, 2>> edges(const std::vector<std::vector<int>>& faces);

}  // namespace ConvexHull

#endif
