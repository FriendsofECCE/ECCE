// The crystal: lattice, atoms, k-points, FFT grid.  Hartree and bohr.
#pragma once
#include <Eigen/Dense>
#include <array>
#include <complex>
#include <string>
#include <vector>

#include "xml.hpp"

namespace pw {

using cplx = std::complex<double>;
using Eigen::Vector3d;
using Eigen::Vector3i;

constexpr double kPi = 3.14159265358979323846;
constexpr double kHartreeEv = 27.211386245988;
constexpr double kBohrAngstrom = 0.529177210903;
constexpr double kHartreeBohr3Kbar = 294210.15697;

struct Cell {
  Eigen::Matrix3d a;   // rows: lattice vectors
  Eigen::Matrix3d b;   // rows: reciprocal vectors, a_i . b_j = 2 pi delta_ij
  double volume = 0;

  Cell() = default;
  explicit Cell(const Eigen::Matrix3d& rows);   // throws when they are coplanar
  Vector3d cartesian(const Vector3d& f) const { return a.transpose() * f; }
  Vector3d fractional(const Vector3d& r) const { return b * r / (2 * kPi); }
  Vector3d reciprocal(const Vector3d& f) const { return b.transpose() * f; }
};

struct KPoint {
  Vector3d f;          // in units of the reciprocal vectors
  double weight = 0;   // all together 1
};

// Monkhorst-Pack grid: k = (i + shift)/n along each reciprocal vector, shift 0
// or 1/2.  Of k and -k, which have the same bands and density, one is kept.
// where: for each of the n1 n2 n3 points, the third index running fastest, its number in the list or that of its -k.
std::vector<KPoint> monkhorstPack(const std::array<int, 3>& n, const Vector3d& shift, std::vector<int>* where = nullptr);

// The smallest grid that holds every G with G^2/2 <= cutoff without aliasing,
// rounded up to products of 2, 3 and 5: Quantum ESPRESSO's rule, since the
// exchange-correlation energy depends on the grid.
std::array<int, 3> fftDimensions(const Cell& cell, double cutoff);

}  // namespace pw
