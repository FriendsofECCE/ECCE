// The bands on the atomic orbitals of the pseudopotential files, and the density of states split by them.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "scf.hpp"

namespace pw {

struct Shell { int atom = 0, l = 0; };   // all orbitals of one atom with this l: a file can hold 2s and 3s
std::vector<Shell> shells(const Crystal& crystal);

// Rows: shells; columns: bands.  Share of each band in the orbitals, made orthogonal in the
// symmetric way of Loewdin at this k-point.  Bands of one energy get their mean: only that
// is defined.  psi may hold more bands than wanted, to complete the last such set.
Eigen::MatrixXd shares(const PlaneWaveSystem& system, const Hamiltonian& h, const std::vector<Shell>& shells,
                       const Eigen::MatrixXcd& psi, const Eigen::VectorXd& energies, int bands);

// Gives the columns (bands, energies in order) of one energy, within 1e-5 Hartree in all, their mean.
void meanOfDegenerate(const Eigen::VectorXd& energies, Eigen::MatrixXd& share);

// The mean over the operations: that over the star of an irreducible k-point.
Eigen::MatrixXd overStar(const std::vector<SymmetryOperation>& operations, const std::vector<Shell>& shells, const Eigen::MatrixXd& share);

// The k-points at the corners of the six tetrahedra of each cell of the grid, numbers in the whole grid.
std::vector<std::array<int, 4>> tetrahedronCorners(const Cell& cell, const std::array<int, 3>& n);

// What each corner has of the states of a tetrahedron below e, together at most 1; levels in order
// (Bloechl et al., PRB 49, 16223, without his correction).
std::array<double, 4> cornerWeights(const std::array<double, 4>& levels, double e);

// States below each energy (an even mesh, or one) times the shares, summed over bands and k-points.
// Rows: energies; columns: the rows of the shares.  Tetrahedra if width is 0, else Gaussians.
struct Levels {
  const Cell& cell;
  std::array<int, 3> grid;
  const std::vector<int>& where;             // of each point of the grid, its number in bands
  const std::vector<KPoint>& points;
  double width = 0;
};
Eigen::MatrixXd statesBelow(const Levels& levels, const std::vector<Eigen::VectorXd>& bands, const std::vector<Eigen::MatrixXd>& share,
                            double first, double step, long count);

}  // namespace pw
