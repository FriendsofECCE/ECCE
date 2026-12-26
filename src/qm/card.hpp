// The matrix products of the fitted exchange on a graphics card, in single
// precision (src/gpu).  For one thread at a time.
#pragma once
#include <memory>
#include <vector>
#include "common.hpp"

namespace qm {

class DfCard {
 public:
  // partners[a]: (other function, column of B) as in DfStore.  Null unless
  // ECCE_QM_CARD is 1 (a card) or host (its kernels on the processor); also,
  // with a message, where there is no card or too little memory on it.
  static std::unique_ptr<DfCard> start(const Mat& B, const std::vector<std::vector<std::pair<int, int>>>& partners);
  virtual ~DfCard() = default;
  // K += sign sum_i (B c_i)^T (B c_i); C is n x m.
  virtual void exchange(const double* C, int m, double sign, Mat& K) = 0;
  // Keeps X = B C and b = X C of one set of occupied orbitals.
  virtual void keep(int set, const Mat& C) = 0;
  // out = X^T b_W + X_W^T b with the set kept; g += scale tr b_W.
  virtual void respond(int set, const Mat& W, double scale, Vec& g, Mat& out) = 0;
};

}  // namespace qm
