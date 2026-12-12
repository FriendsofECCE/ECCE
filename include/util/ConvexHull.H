// Convex hull of a handful of points, for coordination polyhedra (#1432):
// a triangulated hull (incremental, O(n^2), exact orientation tests on
// snapped coordinates) whose near-coplanar neighbours are then merged into
// convex faces, so the faces always close into one surface.
#ifndef CONVEXHULL_H
#define CONVEXHULL_H

#include <array>
#include <vector>

namespace ConvexHull {

typedef std::array<double, 3> Point;

/// Faces of the hull of `pts`, each a polygon of indices into `pts`,
/// counter-clockwise seen from outside and convex. Coplanar facets are
/// merged into one polygon when all their vertices lie within `tol`
/// (Angstrom) of one plane and the polygon stays convex.
/// All points in one plane give a single face; collinear points, or fewer
/// than three, give none.
std::vector<std::vector<int>> faces(const std::vector<Point>& pts,
                                    double tol = 0.02);

/// Undirected edges (i < j) of the faces, each once.
std::vector<std::array<int, 2>> edges(const std::vector<std::vector<int>>& faces);

}  // namespace ConvexHull

#endif
