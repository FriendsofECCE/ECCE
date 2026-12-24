// Pulay (Anderson) mixing of the density in reciprocal space.
#pragma once
#include <deque>

#include "basis.hpp"

namespace pw {

// The electrostatic energy of a density difference, 2 pi V sum |d(G)|^2 / G^2:
// near self-consistency about the error of the total energy.
double electrostaticNorm(const Cell& cell, const PlaneWaves& g, const Eigen::VectorXcd& difference);

// The same for a difference of the magnetisation, which has no electrostatic
// energy: as if every wave had |G| = 2 pi / bohr.
double magneticNorm(const Cell& cell, const Eigen::VectorXcd& difference);

class Mixer {
 public:
  // The step is beta G^2/(G^2 + kerker^2) times the residual.  kerker = 0 suits
  // insulators, whose screening is finite at long wavelength; metals and long
  // cells need about 0.8 1/bohr.
  Mixer(const Cell& cell, const PlaneWaves& g, double beta, double kerker, bool spin = false, std::size_t history = 8);
  // With spin the vectors are the density and after it the magnetisation, whose
  // step is beta at every G: no charge moves, so nothing is screened, and its G = 0
  // term, the moment, changes too.
  // The next input density from this input and what came out of it.
  Eigen::VectorXcd next(const Eigen::VectorXcd& in, const Eigen::VectorXcd& out);

 private:
  Eigen::VectorXd metric_, step_;
  std::size_t history_;
  std::deque<Eigen::VectorXcd> in_, residual_;
};

}  // namespace pw
