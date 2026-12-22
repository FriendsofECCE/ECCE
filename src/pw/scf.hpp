// The self-consistent field for an insulator: every band filled or empty.
#pragma once
#include <functional>

#include "davidson.hpp"
#include "mixer.hpp"
#include "xc.hpp"

namespace pw {

int threads();     // OpenMP threads, 1 without OpenMP

struct Energies {   // Hartree per cell
  double kinetic = 0, local = 0, nonlocal = 0, hartree = 0, xc = 0, ewald = 0;
  double total() const { return kinetic + local + nonlocal + hartree + xc + ewald; }
};

struct ScfOptions {
  Functional functional = Functional::PBE;
  double cutoff = 0, densityCutoff = 0;      // Hartree; densityCutoff 0 = 4 cutoff
  std::array<int, 3> grid{};                 // 0 = from the cutoff
  std::vector<KPoint> kpoints;
  int bands = 0;                             // 0 = the occupied ones and one more
  double tolerance = 1e-10;                  // estimated error of the energy, Hartree
  int maxIterations = 60;
  double mixing = 0.7, kerker = 0;
};

struct Iteration {
  int number = 0;
  double total = 0, error = 0, seconds = 0;
  double applications = 0;                   // of H per band and k-point
};

struct Times { double setup = 0, bands = 0, density = 0, potential = 0; };

struct ScfResult {
  bool converged = false;
  int iterations = 0;
  Energies energy;
  double harris = 0;    // the total energy from the bands and the input density:
                        // equal to energy.total() at self-consistency
  int occupied = 0;
  std::vector<Eigen::VectorXd> bands;        // per k-point, Hartree
  std::vector<Eigen::MatrixXcd> psi;         // per k-point, columns are bands
  Eigen::VectorXcd rho;                      // valence density rho(G)
  Eigen::VectorXd potential;                 // the local potential the bands were solved in, on the grid
  Times times;
};

// Everything that does not change during the SCF.  A later step (bands along a
// path) makes a Hamiltonian at any k with hamiltonian(k) and the potential above.
class PlaneWaveSystem {
 public:
  PlaneWaveSystem(Crystal crystal, ScfOptions options);
  PlaneWaveSystem(const PlaneWaveSystem&) = delete;   // the Hamiltonians refer to fft_

  const Crystal& crystal() const { return crystal_; }
  const ScfOptions& options() const { return opt_; }
  const Fft& fft() const { return fft_; }
  const PlaneWaves& density() const { return g_; }
  int occupied() const { return occupied_; }
  int bands() const { return opt_.bands; }

  Hamiltonian hamiltonian(const Vector3d& kFractional) const;
  // Atomic orbitals and some noise, enough to start davidson().
  Eigen::MatrixXcd startingBands(const Hamiltonian& h, int bands) const;
  // The local potential on the grid of a density, and its Hartree and xc energies.
  struct Potential { Eigen::VectorXd v, vhxc; double hartree = 0, xc = 0; };
  Potential potential(const Eigen::VectorXcd& rho) const;

  ScfResult run(const std::function<void(const Iteration&)>& report) const;

 private:
  Crystal crystal_;
  ScfOptions opt_;
  Fft fft_;
  PlaneWaves g_;
  int occupied_ = 0;
  std::vector<SpeciesTables> tables_;
  Eigen::VectorXcd vlocal_, rhoCore_, rhoStart_;
  double ewald_ = 0, setupSeconds_ = 0;
};

}  // namespace pw
