// The D3(BJ) dispersion correction of the crystal.  It depends on the atoms
// alone, not on the density: S. Grimme et al., J. Chem. Phys. 132, 154104
// (2010); J. Comput. Chem. 32, 1456 (2011).  Two-body term only.
#pragma once
#include <vector>
#include "hamiltonian.hpp"
#include "xc.hpp"

namespace pw {

struct DispersionDerivatives {
  std::vector<Vector3d> forces;    // Hartree/bohr
  Eigen::Matrix3d strain;          // dE/d(strain), Hartree
};

bool hasDispersion(Functional functional);   // whether there are parameters for it

struct DispersionSetup { double s6, s8, a1, a2, pairCutoff, coordinationCutoff; };   // bohr
DispersionSetup dispersionSetup(Functional functional);

// Per cell, in Hartree.
double dispersionEnergy(const Crystal& crystal, Functional functional, DispersionDerivatives* derivatives = nullptr);

}  // namespace pw
