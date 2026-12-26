// The early iterations of a self-consistent calculation on an NVIDIA card
// (ECCE_PW_CARD=1), in single precision.  docs/pw/gpu.md.
#pragma once
#include <memory>
#include <mutex>
#include <vector>

#include "scf.hpp"
#include "davidson.hpp"

namespace pw {

class CardBands;

// Every failure of the card is said once on stderr; the processor then goes on.
class CardScf {
 public:
  // Null for the processor, without a card, or with too little memory on it.
  // ECCE_PW_CARD, where set, counts instead of the input: 0, 1 (automatic), always, host.
  static std::unique_ptr<CardScf> start(const std::vector<std::unique_ptr<Hamiltonian>>& h, int bands, ScfOptions::Device device);
  ~CardScf();
  // Of all k-points, each in its potential. false: nothing changed, solve them on the processor.
  bool solve(int bands, const std::vector<int>& filled, double accuracy, const std::vector<Eigen::MatrixXcd>& start,
             std::vector<Eigen::VectorXd>& energies, std::vector<double>& applications);
  // Adds the density of point k. false: nothing added.
  bool density(int k, const Eigen::VectorXd& w, Eigen::VectorXd& rho, double& kinetic, double& nonlocal);
  // Whether the density holds the electrons; false as above.
  bool plausible(double found, double electrons);
  // Whether the next iteration belongs here too, after one with this error of the density.
  bool goesOn(double error, double electrons, double tolerance);
  // The bands to the processor, which has the rest of the calculation.
  void finish(std::vector<Eigen::MatrixXcd>& psi);
  std::string name() const;

 private:
  explicit CardScf(std::unique_lock<std::mutex> lock) : lock_(std::move(lock)) {}
  void failed(const char* why);
  std::unique_lock<std::mutex> lock_;
  CardBands* card_ = nullptr;
  std::size_t points_ = 0;
  bool loaded_ = false, converged_ = true;
  double accuracy_ = 0, before_ = 0;
  int slow_ = 0;
};

}  // namespace pw
