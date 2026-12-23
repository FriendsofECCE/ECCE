// Pulay (Anderson) mixing of the density in reciprocal space.
#pragma once
#include <deque>

#include "basis.hpp"

namespace pw {

// The electrostatic energy of a density difference, 2 pi V sum |d(G)|^2 / G^2:
// near self-consistency about the error of the total energy.
double electrostaticNorm(const Cell& cell, const PlaneWaves& g, const Eigen::VectorXcd& difference);

class Mixer {
 public:
  // The step is beta G^2/(G^2 + kerker^2) times the residual.  kerker = 0 suits
  // insulators, whose screening is finite at long wavelength; metals and long
  // cells need about 0.8 1/bohr.
  Mixer(const Cell& cell, const PlaneWaves& g, double beta, double kerker, std::size_t history = 8);
  // The next input density from this input and what came out of it.
  Eigen::VectorXcd next(const Eigen::VectorXcd& in, const Eigen::VectorXcd& out);

 private:
  Eigen::VectorXd metric_, step_;
  std::size_t history_;
  std::deque<Eigen::VectorXcd> in_, residual_;
};

}  // namespace pw
