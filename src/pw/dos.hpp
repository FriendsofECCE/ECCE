// The density of states: levels on a dense grid of k-points, at the potential of a finished SCF.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "projection.hpp"

namespace pw {

struct DosOptions {
  bool wanted = false;
  std::array<int, 3> grid{};               // from Gamma, no shift
  // Hartree, from the Fermi level or the highest filled level: nobody knows the absolute energies before the run.
  std::optional<std::array<double, 2>> range;
  double step = 0.05 / kHartreeEv;
  double width = 0;                        // of a Gaussian at each level, as in a smearing; 0 = tetrahedra
  int bands = 0;                           // 0 = as for a path
  bool projected = false;                  // split by the orbitals of the atoms
  std::vector<std::string> sites;          // a name for each atom; empty = that of its species
};

struct Dos {
  std::vector<double> energy;              // Hartree
  std::vector<double> dos;                 // states (two spins) per Hartree and cell, averaged over one step
  std::vector<double> integral;            // states below the energy
  struct Spin {
    std::vector<double> dos, integral;
    Eigen::MatrixXd parts;                 // states per Hartree: energies x (labels and what no orbital holds)
    Eigen::VectorXd held;                  // states below the Fermi level or the gap in each of shells
  };
  std::array<Spin, 2> spin;                // the first holds both electrons of a level without spin
  std::vector<Shell> shells;
  std::vector<std::string> labels;         // Element/Site/shell
  double spilled = 0;                      // share of the filled states that no orbital holds
  double projectionSeconds = 0;            // part of seconds
  double fermi = 0, atFermi = 0;           // the level at which these bands hold the electrons, metals only
  double fermiDown = 0;                    // another one with a fixed total moment only
  double top = 0, bottom = 0;              // the gap on this grid, insulators only
  double atZero = 0;                       // states below the Fermi level of the SCF, or below the middle of the gap
  double complete = 0;                     // above it bands that were not calculated are missing
  int points = 0, calculated = 0, bands = 0, unconverged = 0;
  double seconds = 0;
};

// Number of states below e, for levels on an n1 x n2 x n3 grid: the bands are
// linear in tetrahedra (Bloechl et al., PRB 49, 16223, without his correction).
class Tetrahedra {
 public:
  // where: of each point of the whole grid, its number in bands (monkhorstPack).
  Tetrahedra(const Cell& cell, const std::array<int, 3>& n, const std::vector<Eigen::VectorXd>& bands, const std::vector<int>& where);
  double states(double e) const;

 private:
  std::vector<std::array<double, 4>> levels_;  // of one band at the four corners, in order
  double each_ = 0;                            // states in a filled one
};

Dos densityOfStates(const PlaneWaveSystem& system, const ScfResult& scf, const DosOptions& options, int bands);

}  // namespace pw
