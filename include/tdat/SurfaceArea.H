/**
 * @file SurfaceArea.H
 *
 * Solvent-accessible (SAS) and solvent-excluded (SES) area and volume of a set
 * of atoms, per atom and polar/apolar (#1332).  wx-free.  The SAS is summed
 * over points on the atoms' spheres (Shrake and Rupley); the SES comes from
 * the triangles of MolSurface::measured().
 */
#ifndef SURFACEAREA_HH
#define SURFACEAREA_HH

#include <string>
#include <vector>

#include "dock/MolSurface.H"

namespace SurfaceArea {

/// ECCE: the table of the periodic table tool, which a user can change.
/// BONDI: J. Phys. Chem. 68 (1964) 441, fixed, for published comparisons.
enum RadiusSet { ECCE, BONDI };
const char *name(RadiusSet set);

struct Radius {
  double value;
  bool guessed;                  ///< the set has none: covalent radius + 0.8, or 1.8
};
/// van der Waals radius in Angstrom of atomic number z.
Radius radius(int z, RadiusSet set);

/// N, O and the hydrogens bonded to them (by distance, 1.25 Angstrom).
std::vector<bool> polarAtoms(const std::vector<int>& z, const std::vector<double>& xyz);

struct Areas {
  std::vector<double> atom;      ///< Angstrom^2 per atom, in the input's order
  double area = 0;               ///< Angstrom^2
  double volume = 0;             ///< Angstrom^3
  /// Sum over the atoms that are flagged.
  double of(const std::vector<bool>& flagged) const;
};

/// SAS with `points` per atom.  Voids that hold a probe count as surface.
/// xyz: 3 per atom.  Throws std::invalid_argument for sizes that do not match,
/// a negative probe or no points.
Areas accessible(const std::vector<double>& xyz, const std::vector<double>& radii,
                 double probe = 1.4, int points = 960);

/// The area of a triangulated surface, shared out over the nearest atoms.
Areas shared(const MolSurface::Mesh& mesh, std::size_t atoms);

/// SES.  Closed voids are part of the inside.  spacing 0: chosen by size.
Areas excluded(const std::vector<double>& xyz, const std::vector<double>& radii,
               double probe = 1.4, double spacing = 0);

}  // namespace SurfaceArea

#endif
