/**
 * @file MolSurface.H
 *
 * Solvent-excluded (Connolly) surface of a set of spheres (#1351).  wx- and
 * Inventor-free, so it runs on a worker thread.  The probe-centre region is
 * found on a grid, its exterior is flood-filled (so buried cavities are solid),
 * a Euclidean distance transform measures how far every point is from the
 * nearest reachable probe centre, and the surface is the contour at the probe
 * radius, triangulated by marching tetrahedra.  The SES, not the
 * solvent-accessible surface: it is what the pocket reads as a dent in.
 */
#ifndef MOLSURFACE_HH
#define MOLSURFACE_HH

#include <cstddef>
#include <vector>

namespace MolSurface {

struct Mesh {
  std::vector<float> xyz;        ///< 3 per vertex
  std::vector<float> normal;     ///< 3 per vertex, outward, unit
  std::vector<int> atom;         ///< per vertex: index (into the input) of the nearest atom
  std::vector<int> tri;          ///< 3 per triangle, counter-clockwise seen from outside
  double seconds = 0;
  double area = 0;               ///< Angstrom^2; measured() only
  double volume = 0;             ///< Angstrom^3; measured() only
  int nx = 0, ny = 0, nz = 0;
  std::size_t vertices() const { return atom.size(); }
  std::size_t triangles() const { return tri.size() / 3; }
};

/// centres: 3 per sphere; radius: van der Waals radius per sphere.
Mesh build(const std::vector<double>& centres, const std::vector<double>& radius,
           double probe = 1.4, double spacing = 0.6);


enum Kind { EXCLUDED, ACCESSIBLE };
/// Either surface, sharp enough to give its area and volume (#969).  build()
/// keeps the half-cell offset that the docking pictures were made with.
Mesh measured(const std::vector<double>& centres, const std::vector<double>& radius,
              Kind kind, double probe, double spacing);
/// A periodic solid's cell: corner and the three cell vectors a, b, c (Angstrom).
struct Cell {
  double origin[3];
  double axes[9];
  bool fractional(const double x[3], double f[3]) const;   ///< false if the cell is flat
};
/// The spheres of one cell and their images out to where they can change the
/// surface inside it (#1551).  image: per output sphere, the input sphere.
void cellImages(const std::vector<double>& centres, const std::vector<double>& radius,
                const Cell& cell, double probe, double spacing,
                std::vector<double>& outCentres, std::vector<double>& outRadius,
                std::vector<int>& image);
/// measured() for spheres from cellImages(): only the triangles whose centre
/// lies in the cell are kept, and area and volume are those of one cell.  A
/// solid the probe cannot enter has no surface in the cell and the cell's volume.
Mesh measuredInCell(const std::vector<double>& centres, const std::vector<double>& radius,
                    const Cell& cell, Kind kind, double probe, double spacing);
/// 0.2 Angstrom, coarser for a structure whose grid would pass 3 million points.
double fittingSpacing(const std::vector<double>& centres, const std::vector<double>& radius,
                      double probe);

}  // namespace MolSurface

#endif
