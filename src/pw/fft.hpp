// Three-dimensional FFTs on the grid of the unit cell (PocketFFT).
// Point (i, j, k) is element (i n1 + j) n2 + k; r = i a0/n0 + j a1/n1 + k a2/n2.
#pragma once
#include <array>
#include <cstddef>

#include "cell.hpp"

namespace pw {

int teamSize();   // threads of the parallel region this is called in, 1 without OpenMP

class Fft {
 public:
  explicit Fft(const std::array<int, 3>& n) : n_(n) {}
  const std::array<int, 3>& dims() const { return n_; }
  std::size_t size() const { return static_cast<std::size_t>(n_[0]) * n_[1] * n_[2]; }
  // Element of the reciprocal vector with these (signed) indices.
  std::size_t index(int i, int j, int k) const {
    if (i < 0) i += n_[0];
    if (j < 0) j += n_[1];
    if (k < 0) k += n_[2];
    return (static_cast<std::size_t>(i) * n_[1] + j) * n_[2] + k;
  }

  // f(r) = sum_G f(G) exp(iGr), in place.  With reach, only |i| <= reach[0] and
  // |j| <= reach[1] are filled before, and lines of zeros are skipped.
  void toReal(cplx* f, const std::array<int, 3>* reach = nullptr) const;
  // f(G) = 1/N sum_r f(r) exp(-iGr), in place.  With reach, only those
  // coefficients come out right; the others are left unfinished.
  void toReciprocal(cplx* f, const std::array<int, 3>* reach = nullptr) const;
  // The same in single precision.
  void toReal(std::complex<float>* f, const std::array<int, 3>* reach = nullptr) const;
  void toReciprocal(std::complex<float>* f, const std::array<int, 3>* reach = nullptr) const;

 private:
  std::array<int, 3> n_;
  template <class R> void run(std::complex<R>* f, bool toReciprocal, const std::array<int, 3>* reach) const;
};

}  // namespace pw
