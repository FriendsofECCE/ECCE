// SPDX-License-Identifier: ECL-2.0
// GFN2-xTB: Bannwarth, Ehlert, Grimme, J. Chem. Theory Comput. 2019, 15, 1652
// (doi 10.1021/acs.jctc.8b01176), written from the equations of that paper;
// "Eq." in the sources means its numbering. Energies and their gradient.
#pragma once
#include "molecule.hpp"

namespace eccextb {

struct Energies {  // hartree
  double hueckel = 0;     // Tr(P H0), Eq. 15
  double entropy = 0;     // -T S, Eq. 10
  double isotropic = 0;   // Eq. 20, second and third order
  double anisotropic = 0; // Eq. 25
  double anisotropicXC = 0;  // Eq. 31
  double dispersion = 0;  // Eq. 32, two- and three-body
  double solvation = 0;   // of the surface charges, solvent.hpp
  double repulsion = 0;   // Eq. 9
  double electronic() const {
    return hueckel + entropy + isotropic + anisotropic + anisotropicXC + dispersion + solvation;
  }
  double total() const { return electronic() + repulsion; }
};

struct Options {
  double temperature = 300;  // K, of the electrons
  int maxIterations = 250;
  double tolerance = 1e-9;   // largest change of a charge or moment
  bool multipoles = true, dispersion = true;
  double epsilon = 0;        // dielectric constant of the solvent; up to 1: none
  std::string solvent;       // its name for the output, "epsilon" for a number
  double cavityScale = 1.2;  // of the van der Waals radii
  int cavityPoints = 50;    // of the surface on a carbon atom, others in proportion
  bool gradient = false;
  bool bondOrders = false;  // Mayer's, of the converged density
};

struct Result {
  Energies e;
  bool converged = false;
  int iterations = 0;
  Eigen::VectorXd charges;          // by atom
  Eigen::VectorXd orbitalEnergies;  // hartree
  Eigen::VectorXd occupations;      // both spins together
  Eigen::Vector3d dipole{0, 0, 0};  // e bohr, about the origin of the coordinates
  double gap = 0;                   // hartree
  Eigen::Matrix3Xd gradient;        // hartree/bohr, if asked for
  Eigen::MatrixXd bondOrders;       // atom by atom, upper triangle, if asked for
};

// Throws std::runtime_error for an element without parameters. state: the
// charges and moments to start from (used if their number fits), and afterwards
// the ones found; a neighbouring geometry then needs fewer iterations.
Result singlePoint(const Molecule& mol, const Options& opt = {}, Eigen::VectorXd* state = nullptr);
}  // namespace eccextb
