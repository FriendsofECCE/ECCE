// The symmetry of a crystal: operations, irreducible k-points, and the mean of a
// density, of forces and of a stress over the operations.
#pragma once

#include <map>

#include "basis.hpp"
#include "hamiltonian.hpp"

namespace pw {

// r -> w r + t in units of the lattice vectors; atom a comes to the place of atom to[a].
struct SymmetryOperation {
  Eigen::Matrix3i w;
  Vector3d t;
  std::vector<int> to;
};

// Every operation that maps lattice and atoms onto themselves to 1e-5 bohr; the
// identity first.  Translations of a cell that is not primitive count too.
// distinct: atoms change places only with atoms marked alike (empty = none is marked).
std::vector<SymmetryOperation> symmetryOperations(const Crystal& crystal, const std::vector<bool>& distinct = {});

// Those that map the points of the FFT grid onto grid points.  The others are lost
// to the exchange-correlation potential, which is known on the grid only.
std::vector<SymmetryOperation> keepingGrid(const std::vector<SymmetryOperation>& all, const std::array<int, 3>& grid);

// Those that map the set of k-points with its weights onto itself; k and -k are one point.
std::vector<SymmetryOperation> keepingPoints(const std::vector<SymmetryOperation>& all, const std::vector<KPoint>& points);

// One point of each star with the weight of the star; the operations must keep the
// set.  where: for each point its number in the list returned.
std::vector<KPoint> irreducible(const std::vector<KPoint>& points, const std::vector<SymmetryOperation>& operations,
                                std::vector<int>* where = nullptr);

// Means over the operations; with none but the identity nothing changes.
void symmetrise(const std::vector<SymmetryOperation>& operations, const PlaneWaves& g, const Fft& fft, Eigen::VectorXcd& rho);
void symmetrise(const std::vector<SymmetryOperation>& operations, const Cell& cell, std::vector<Vector3d>& forces);
void symmetrise(const std::vector<SymmetryOperation>& operations, const Cell& cell, Eigen::Matrix3d& stress);

}  // namespace pw
