#pragma once
// Energy, forces and stress of a MACE model.
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "model.hpp"

namespace eccml {

struct Structure {
  std::vector<int> z;
  std::vector<std::array<double, 3>> x;  // Angstrom
  std::array<std::array<double, 3>, 3> cell{};  // rows: lattice vectors
  std::array<bool, 3> periodic{{false, false, false}};
};

struct Edge { int to, from; double r[3]; };  // r = x[to] - x[from] - image

// Every pair within the cutoff, both directions, sorted by "to".
std::vector<Edge> neighbours(const Structure& s, double cutoff);

// The same pairs from step to step of dynamics or an optimisation: a list
// with a wider cutoff is kept until an atom has moved half the difference.
class NeighbourList {
 public:
  // Sorted by "to"; with an order (one number per atom) then by order[from].
  // The array stays valid until the next call.
  const std::vector<Edge>& update(const Structure& s, double cutoff, const std::vector<int>* order = nullptr);
  const std::vector<int>& first() const { return first_; }  // the first edge of every atom, and their number
  int built = 0;  // how often the pairs were searched anew
 private:
  Structure at_;
  double cutoff_ = 0;
  bool wide_ = false;
  std::vector<Edge> kept_, edges_;
  std::vector<int> firstKept_, first_, order_;
};

struct Result {
  double energy = 0;                          // eV
  std::vector<double> atomEnergy;             // eV, E0 included
  std::vector<std::array<double, 3>> forces;  // eV/A
  std::array<std::array<double, 3>, 3> stress{};  // eV/A^3, zero unless periodic in 3 directions
};

// For the tests: named intermediate arrays, one call each.
using Trace = std::function<void(const std::string&, const std::vector<double>&)>;

class Evaluator {
 public:
  virtual ~Evaluator() = default;
  virtual Result compute(const Structure& s, bool gradient, const Trace& trace = nullptr) = 0;
  virtual const char* simd() const = 0;  // the inner loops in use: "avx2" or "base"
  // baseline: without the loops for newer processors (kernels.hpp).
  static std::unique_ptr<Evaluator> create(std::shared_ptr<const Model> m, bool single, bool baseline = false);
};

// On an NVIDIA graphics card, in single precision with the energy, forces and
// stress summed in double.  Throws eccegpu::Error with a sentence for the user
// when there is no card, or when the model is not one the card can take.
// host: the same kernels on the processor, for the tests.
std::unique_ptr<Evaluator> createOnCard(std::shared_ptr<const Model> m, bool host = false);

// Radial basis of one distance and its derivative.
void radialBasis(const Model& m, int zi, int zj, double r, double* b, double* db);

}  // namespace eccml
