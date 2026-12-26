// Forces on the atoms: minus the derivative of the total energy, which with
// smearing is the total that includes the smearing term.
#pragma once
#include <vector>

#include "scf.hpp"

namespace pw {

struct Forces {                       // Hartree/bohr, one per atom
  std::vector<Vector3d> local, nonlocal, core, ewald, dispersion;
  // For what the density still lacked in the last iteration, supposing that the
  // missing part moves with the atoms as their free densities do.
  std::vector<Vector3d> scf;
  std::vector<Vector3d> total;        // the sum of the above, less net/atoms if netRemoved
  Vector3d net = Vector3d::Zero();    // of the sum: not zero, as the xc energy depends on the FFT grid
  bool netRemoved = true;
  double seconds = 0;
};
// With atoms held in place the others can move against the FFT grid, and the
// derivative of the energy for them is the force with its share of net.
Forces forces(const PlaneWaveSystem& system, const ScfResult& scf, bool held = false);

}  // namespace pw
