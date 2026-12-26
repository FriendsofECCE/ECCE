// The stress: minus the derivative of the total energy (with smearing the total
// that includes the smearing term) with respect to a homogeneous strain, per
// volume, at a constant set of plane waves.  Positive where the cell pushes
// outwards, as Quantum ESPRESSO prints it.
#pragma once
#include "scf.hpp"

namespace pw {

struct Stress {                                     // Hartree/bohr^3, cartesian
  Eigen::Matrix3d kinetic, hartree, xc, local, nonlocal, core, ewald, dispersion;
  Eigen::Matrix3d scf;                              // for a density not fully converged, as Forces::scf
  Eigen::Matrix3d total;                            // the sum of the above, made symmetric
  double seconds = 0;
  double pressure() const { return total.trace() / 3; }
};

Stress stress(const PlaneWaveSystem& system, const ScfResult& scf);

}  // namespace pw
