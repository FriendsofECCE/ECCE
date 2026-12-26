#pragma once
// The weights of a MACE model in the form the evaluator uses.
#include <Eigen/Dense>
#include <map>
#include <string>
#include <vector>

#include "torchfile.hpp"

namespace eccml {

using Mat = Eigen::MatrixXd;  // rows: channels
using Vec = Eigen::VectorXd;

constexpr int kMaxBasis = 64;     // radial functions
constexpr int kMaxLayers = 16;

// A network of r alone: no bias, scaled weights, act(x) = gain * silu(x).
struct RadialNet {
  std::vector<Mat> w;  // out x in, scaling included
  double gain = 1;
};

// One path of the tensor product (features of the sender) x (harmonics).
struct Path {
  int l1, l2, l3;
  int weight;  // which block of the radial network's output
  int slot;    // which copy of l3 in the product's output
  struct Term { int m1, m2, m3; double c; };
  std::vector<Term> terms;  // m's counted from 0 inside their l
};

struct Interaction {
  bool density = false;   // divide by 1 + density, not by the mean number of neighbours
  bool residual = false;  // skip connection beside the message, not on it
  double neighbours = 1;
  int lIn = 0, lSkip = 0;
  std::vector<Mat> up;    // per l
  std::vector<Path> paths;
  std::vector<int> copies;  // paths that end in each l
  RadialNet net;
  Vec densityWeights;
  std::vector<Mat> linear;  // per l: channels x (copies * channels)
  std::vector<std::vector<Mat>> skip;  // [l][element]
};

// Products of up to three message components, with the U tensors folded with
// the element's weights and with the order of the factors.
struct Contraction {
  struct Mono { int a, b, c; std::vector<int> lm; int first; };  // -1: factor absent
  std::vector<Mono> monos;             // sorted by a, then b
  std::vector<Mat> coef;               // [element]: channels x entries
};

struct Product {
  int lOut = 0;
  Contraction contraction;
  std::vector<Mat> linear;  // per l
};

struct Readout {
  Vec linear;       // first layers
  Mat hidden;       // last layer
  Vec out;
  double gain = 1;
};

struct Model {
  // Throws std::runtime_error with a sentence for the user.
  explicit Model(const std::string& path);

  int channels = 0, lMax = 0, numBasis = 0;
  double rMax = 0, cutoffPower = 5;
  bool cutoffOnBasis = true;
  std::vector<int> numbers;          // atomic number of each element
  int elementOf(int z) const;        // -1: the model does not know it
  std::vector<double> e0;
  Mat embedding;                     // channels x elements
  Vec besselWeights;
  double besselPrefactor = 1;
  bool agnesi = false;
  double agnesiA = 0, agnesiP = 0, agnesiQ = 0;
  bool zbl = false;
  double zblC[4] = {0, 0, 0, 0}, zblExp = 0, zblPrefactor = 0, zblPower = 6;
  std::vector<double> covalentRadii;
  std::vector<Interaction> interactions;
  std::vector<Product> products;
  std::vector<Readout> readouts;
  double scale = 1, shift = 0;

 private:
  void read(const std::string& path);
  // Every size the evaluator relies on, and every number finite: the inner
  // loops trust the model.  Throws Damaged.
  void check() const;
};

}  // namespace eccml
