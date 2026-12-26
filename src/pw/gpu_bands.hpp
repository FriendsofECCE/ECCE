// The bands of the k-points on an NVIDIA card, in single precision: H on a
// block of bands, block Davidson, density.  docs/pw/gpu.md.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "davidson.hpp"
#include "device.hpp"

namespace pw {

class CardBands {
 public:
  // host: the kernels on the processor, for tests.  Throws eccegpu::Error.
  static std::unique_ptr<CardBands> make(const std::array<int, 3>& grid, bool host);
  ~CardBands();
  std::string name() const;
  // Bytes needed for these k-points; the smaller number when they take turns on the card.
  static std::size_t memory(const std::vector<const Hamiltonian*>& h, int bands, bool together);
  // Afterwards point k of the calls below is h[k].  Throws when the memory is too small.
  void prepare(const std::vector<const Hamiltonian*>& h, int bands);
  bool together() const;   // false: the projectors of the k-points take turns on the card

  Eigen::MatrixXcf apply(int k, const Eigen::MatrixXcf& psi);
  // As davidson(). start: null to go on from the bands on the card.
  DavidsonResult davidson(int k, Eigen::Index bands, Eigen::Index occupied, double tolerance, int maxIterations,
                          const Eigen::MatrixXcd* start, Eigen::VectorXd& energies);
  Eigen::MatrixXcd bands(int k) const;   // those of the last davidson(), orthonormal to about 1e-6
  // Of the first w.size() bands on the card: adds the density, returns the kinetic and nonlocal energies.
  void density(int k, const Eigen::VectorXd& w, Eigen::VectorXd& rho, double& kinetic, double& nonlocal);
  // Seconds of "times" passes of H's local part over psi, on the card alone.
  double timeLocal(int k, int bands, int times);
  void timeProducts(int k, int bands, int times, double& nonlocal);
  double matrixSeconds = 0;   // spent on the processor on the small matrices

 private:
  struct Impl;
  explicit CardBands(std::unique_ptr<Impl> i);
  std::unique_ptr<Impl> p_;
};

}  // namespace pw
