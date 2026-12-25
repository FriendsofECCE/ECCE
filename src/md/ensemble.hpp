// Canonical (NVT) and isothermal-isobaric (NPT) dynamics.
#pragma once
#include <cstdint>
#include <random>
#include "integrate.hpp"

namespace md {

enum class Ensemble { NVE, NVT, NPT };

struct EnsembleOptions {
  Ensemble kind = Ensemble::NVE;
  double temperature = -1;         // K
  double thermostat_tau = 0.1;     // ps
  bool langevin = false;           // nvt only, see beads.hpp
  double pressure = 1.0;           // bar
  double barostat_tau = 1.0;       // ps
  // 1/bar, of water.  Sets the pace of the barostat only, not the ensemble.
  double compressibility = 4.5e-5;
  int barostat_every = 10;         // steps; each one rebuilds the neighbour list
  double kb = kBoltzmann;
};

// Random numbers that depend on seed, step and stream alone: no generator
// state has to be saved for a restart, and threads play no part.
class StepRandom {
 public:
  StepRandom(uint64_t seed, long step, uint32_t stream);
  double uniform();                // in (0, 1)
  double normal();
  double sum_of_squares(int n);    // of n normal numbers (chi-squared)
 private:
  std::mt19937_64 rng_;
};

// Velocity Verlet, then stochastic velocity rescaling (Bussi, Donadio and
// Parrinello, J. Chem. Phys. 126, 014101 (2007)), then for NPT every
// barostat_every steps isotropic stochastic cell rescaling (Bernetti and
// Bussi, J. Chem. Phys. 153, 114107 (2020)), with a Metropolis test that makes
// its finite step exact.
class EnsembleVerlet : public VelocityVerlet {
 public:
  // step: number of the step the system is at; exchanged: as saved.
  EnsembleVerlet(double dt, const EnsembleOptions& o, uint64_t seed, long step, double exchanged);
  void step(System& s, ForceField& ff) override;
  double barostat_acceptance() const { return tried_ ? static_cast<double>(accepted_) / static_cast<double>(tried_) : 1.0; }

 private:
  void thermostat(System& s);
  void barostat(System& s, ForceField& ff);
  EnsembleOptions o_;
  uint64_t seed_;
  long step_, tried_ = 0, accepted_ = 0, refused_ = 0;
  double kt_;
};

}  // namespace md
