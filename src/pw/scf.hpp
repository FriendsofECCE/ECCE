// The self-consistent field: bands filled or empty, or partly filled with a smearing.
#pragma once
#include <functional>
#include <optional>

#include "davidson.hpp"
#include "mixer.hpp"
#include "smearing.hpp"
#include "symmetry.hpp"
#include "xc.hpp"

namespace pw {

int threads();     // OpenMP threads, 1 without OpenMP

struct Energies {   // Hartree per cell
  double kinetic = 0, local = 0, nonlocal = 0, hartree = 0, xc = 0, ewald = 0;
  double dispersion = 0;  // D3(BJ); 0 without it
  double smearing = 0;   // -TS and its likes; 0 without smearing
  double total() const { return kinetic + local + nonlocal + hartree + xc + ewald + dispersion + smearing; }
};

constexpr double kKerkerMetal = 0.8;         // 1/bohr, about the screening of simple metals
constexpr double kWidth = 0.01;              // Hartree

struct ScfOptions {
  Functional functional = Functional::PBE;
  bool dispersion = false;                   // D3(BJ), PBE only
  double cutoff = 0, densityCutoff = 0;      // Hartree; densityCutoff 0 = 4 cutoff
  std::array<int, 3> grid{};                 // 0 = from the cutoff
  std::optional<Cell> waveCell;              // the cell the plane waves and the grid are chosen in, if not the crystal's:
                                             // a strained cell keeps the waves of the unstrained one
  std::vector<KPoint> kpoints;               // all of them; those calculated are PlaneWaveSystem::kpoints()
  std::vector<SymmetryOperation> operations; // of the crystal; empty = its symmetry is not used
  int bands = 0;                             // 0 = the occupied ones and one more; with smearing a fifth more, at least 4
  double tolerance = 1e-10;                  // estimated error of the energy, Hartree
  int maxIterations = 60;
  enum class Device { Processor, Automatic, Card };
  Device device = Device::Processor;   // of the early iterations (gpu_scf.hpp)
  double mixing = 0.7, kerker = -1;          // kerker -1 = 0 without smearing, else kKerkerMetal
  Smearing smearing = Smearing::None;
  double width = 0;                          // of the smearing, Hartree; 0 = kWidth
  bool spin = false;
  std::vector<double> startMoments;          // per species, Bohr magnetons per atom
  std::optional<double> totalMoment;         // fixed, Bohr magnetons per cell; without it one Fermi level for both spins
};

struct Iteration {
  int number = 0;
  double total = 0, error = 0, seconds = 0;
  double applications = 0;                   // of H per band and k-point
  std::optional<double> moment;              // with spin only, Bohr magnetons per cell
};

struct Times { double setup = 0, bands = 0, density = 0, potential = 0; };

struct ScfResult {
  bool converged = false;
  int iterations = 0;
  Energies energy;
  double harris = 0;    // the total energy from the bands and the input density:
                        // equal to energy.total() at self-consistency
  int occupied = 0;     // filled bands; with smearing as PlaneWaveSystem::occupied()
  double fermi = 0;                          // Hartree, with smearing only
  double fermiDown = 0;                      // another level than fermi with a fixed total moment only
  std::vector<Eigen::VectorXd> occupations;  // per k-point, 1 = filled: with two electrons, with spin one
  double zeroWidth = 0;                      // total energy extrapolated to no smearing
  std::vector<Eigen::VectorXd> bands;        // per k-point, Hartree
  std::vector<Eigen::MatrixXcd> psi;         // per k-point, columns are bands
  Eigen::VectorXcd rho;                      // valence density rho(G)
  Eigen::VectorXd potential;                 // the local potential the bands were solved in, on the grid
  // With spin only; potential is then that of spin up.
  Eigen::VectorXd potentialDown;
  Eigen::VectorXcd magnetisation;            // rho up - rho down, in G
  double moment = 0, absoluteMoment = 0;     // its integral and that of its size, Bohr magnetons per cell
  Times times;
  std::string card;          // its name, and how many iterations it calculated
  int cardIterations = 0;
};

class PlaneWaveSystem;

// A finished run of the same atoms and plane waves in a slightly different geometry.
struct ScfStart {
  const PlaneWaveSystem* system = nullptr;
  const ScfResult* result = nullptr;
  const std::vector<Eigen::MatrixXcd>* psi = nullptr;   // the orbitals at the k-points of the new system, if those differ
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
  const std::vector<SpeciesTables>& tables() const { return tables_; }
  const Eigen::VectorXcd& coreDensity() const { return rhoCore_; }
  // The operations that also fit the FFT grid and the k-points, and the irreducible points.
  const std::vector<SymmetryOperation>& operations() const { return operations_; }
  // With spin the points are there twice, all of spin up first, each with half its
  // weight: 2 weight occupation is the number of electrons with and without spin.
  const std::vector<KPoint>& kpoints() const { return kpoints_; }
  int spins() const { return opt_.spin ? 2 : 1; }
  int spinOf(std::size_t k) const { return opt_.spin && 2 * k >= kpoints_.size() ? 1 : 0; }
  bool metal() const { return opt_.smearing != Smearing::None; }
  // Half the electrons, rounded up; the bands of one spin with a fixed total moment.
  int occupied(int spin = 0) const { return occupied_[spin]; }
  int bands() const { return opt_.bands; }

  Hamiltonian hamiltonian(const Vector3d& kFractional) const;
  // Atomic orbitals and some noise, enough to start davidson().
  Eigen::MatrixXcd startingBands(const Hamiltonian& h, int bands) const;
  // The local potential on the grid of a density, and its Hartree and xc energies.
  struct Potential {
    Eigen::VectorXd v, vhxc;
    Eigen::VectorXd vDown, vhxcDown;   // with spin only; the others are then those of spin up
    double hartree = 0, xc = 0;
  };
  // magnetisation: empty without spin.  energiesOnly: no potentials, a third of the time.
  Potential potential(const Eigen::VectorXcd& rho, const Eigen::VectorXcd& magnetisation = {}, bool energiesOnly = false) const;

  ScfResult run(const std::function<void(const Iteration&)>& report, const ScfStart* from = nullptr) const;

 private:
  Crystal crystal_;
  ScfOptions opt_;
  Fft fft_;
  PlaneWaves g_;
  std::vector<SymmetryOperation> operations_;
  std::vector<KPoint> kpoints_;
  std::array<int, 2> occupied_{};
  std::vector<SpeciesTables> tables_;
  Eigen::VectorXcd vlocal_, rhoCore_, rhoStart_, magnetisationStart_;
  double ewald_ = 0, dispersion_ = 0, setupSeconds_ = 0;
};

}  // namespace pw
