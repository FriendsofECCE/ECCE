#include "gpu_scf.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "gpu_bands.hpp"

namespace pw {
namespace {

// |residual|^2 (Hartree^2) that single precision reaches; it stalls at about 3e-13.
constexpr double kFinest = 1e-12;

// Plane waves times bands from which the card is the faster one.
constexpr std::size_t kSmallest = 10000;

// The card stays open between the calculations of a relaxation: opening it
// takes a few tenths of a second.
struct Open {
  std::mutex mutex;
  std::unique_ptr<CardBands> card;
  std::array<int, 3> grid{};
  bool said = false, broken = false;
};
Open& open() { static Open o; return o; }

}  // namespace

std::unique_ptr<CardScf> CardScf::start(const std::vector<std::unique_ptr<Hamiltonian>>& h, int bands) {
  // "host" runs the card's kernels on the processor, for tests.
  static const char* const wish = std::getenv("ECCE_PW_CARD");
  if (!wish || !*wish || !std::strcmp(wish, "0")) return nullptr;
  const bool host = !std::strcmp(wish, "host");
  Open& o = open();
  std::unique_lock<std::mutex> lock(o.mutex, std::try_to_lock);
  if (!lock || o.broken) return nullptr;   // a second calculation at the same time takes the processor
  // A pass of the solver takes the card about 3 ms however small the bands are.
  if (!host && h[0]->waves().size() * static_cast<std::size_t>(bands) < kSmallest) {
    if (!o.said) std::fprintf(stderr, "The calculation is too small to gain from a graphics card and runs on the processor.\n");
    o.said = true;
    return nullptr;
  }
  auto s = std::unique_ptr<CardScf>(new CardScf(std::move(lock)));
  try {
    const std::array<int, 3> grid = h[0]->fft().dims();
    if (!o.card || o.grid != grid) {
      o.card.reset();
      o.card = CardBands::make(grid, host);
      o.grid = grid;
    }
    std::vector<const Hamiltonian*> all;
    for (const auto& x : h) all.push_back(x.get());
    s->card_ = o.card.get();
    s->points_ = h.size();
    s->card_->prepare(all, bands);
    if (!o.said) std::fprintf(stderr, "Early iterations run on %s in single precision, the last ones on the processor.\n", s->card_->name().c_str());
    o.said = true;
  } catch (const std::exception& e) {
    s->failed(e.what());
    return nullptr;
  }
  return s;
}

CardScf::~CardScf() {
  // The Hamiltonians die with the calculation; the card's copies are of no use after it.
  if (card_) try { card_->prepare({}, 1); } catch (...) { open().card.reset(); }
}

void CardScf::failed(const char* why) {
  Open& o = open();
  std::fprintf(stderr, "%s The calculation goes on on the processor.\n", why);
  card_ = nullptr;
  o.card.reset();
  o.broken = true;
}

bool CardScf::solve(int bands, const std::vector<int>& filled, double accuracy, const std::vector<Eigen::MatrixXcd>& start,
                    std::vector<Eigen::VectorXd>& energies, std::vector<double>& applications) {
  if (!card_) return false;
  accuracy_ = std::max(accuracy, kFinest);
  converged_ = true;
  try {
    std::vector<Eigen::VectorXd> e(points_);
    std::vector<double> work(points_);
    for (std::size_t k = 0; k < points_; ++k) {
      const DavidsonResult r = card_->davidson(static_cast<int>(k), bands, filled[k], accuracy_, 40, loaded_ ? nullptr : &start[k], e[k]);
      work[k] = r.applications;
      converged_ = converged_ && r.converged;
    }
    loaded_ = true;
    energies = std::move(e);
    applications = std::move(work);
    return true;
  } catch (const std::exception& e) {
    failed(e.what());
    return false;
  }
}

bool CardScf::density(int k, const Eigen::VectorXd& w, Eigen::VectorXd& rho, double& kinetic, double& nonlocal) {
  if (!card_) return false;
  try {
    card_->density(k, w, rho, kinetic, nonlocal);
    return true;
  } catch (const std::exception& e) {
    failed(e.what());
    return false;
  }
}

bool CardScf::goesOn(double error, double electrons, double tolerance) {
  if (!card_) return false;
  // Bands no better than kFinest leave noise in the density: stop once the
  // mixing no longer gains from an iteration, or when one more is likely the last.
  const bool stalls = accuracy_ <= kFinest && before_ > 0 && error > 0.3 * before_;
  before_ = error;
  return converged_ && !stalls && error > std::max(10 * tolerance, kFinest * electrons);
}

void CardScf::finish(std::vector<Eigen::MatrixXcd>& psi) {
  if (!card_ || !loaded_) return;
  try {
    std::vector<Eigen::MatrixXcd> all(points_);
    for (std::size_t k = 0; k < points_; ++k) {
      all[k] = card_->bands(static_cast<int>(k));
      if (!all[k].allFinite()) throw Error("The graphics card returned numbers that are not finite.");
    }
    psi = std::move(all);
  } catch (const std::exception& e) { failed(e.what()); }
}

}  // namespace pw
