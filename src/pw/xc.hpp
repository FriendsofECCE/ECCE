// Exchange-correlation energy and potential on the FFT grid (libxc).
#pragma once
#include "basis.hpp"
#include "upf.hpp"

namespace pw {

struct XcResult {
  double energy = 0;       // per cell
  Eigen::VectorXd v;       // on the grid
  Eigen::VectorXd vDown;   // with spin only; v is then that of spin up
};

// rho(G): valence density plus core density, on the density set.  The gradients
// are taken in reciprocal space on the same set, so v is the derivative of the
// energy as computed (White and Bird, Phys. Rev. B 50, 4954 (1994)).
// gradientStrain: dE/d(strain) by the change of the G in the gradients alone; 0 for LDA.
// energyOnly: v is of no use afterwards.
XcResult exchangeCorrelation(Functional functional, const Cell& cell, const Fft& fft, const PlaneWaves& g,
                             const Eigen::VectorXcd& rho, Eigen::Matrix3d* gradientStrain = nullptr, bool energyOnly = false);

// The same with spin: rho as above, magnetisation rho up - rho down.  The core
// density in rho is shared evenly by the two spins.
XcResult exchangeCorrelation(Functional functional, const Cell& cell, const Fft& fft, const PlaneWaves& g, const Eigen::VectorXcd& rho,
                             const Eigen::VectorXcd& magnetisation, Eigen::Matrix3d* gradientStrain = nullptr, bool energyOnly = false);

}  // namespace pw
