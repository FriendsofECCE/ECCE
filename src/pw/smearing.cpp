#include "smearing.hpp"

#include <algorithm>
#include <cmath>

namespace pw {

namespace {
const double kSqrtPi = std::sqrt(kPi), kShift = std::sqrt(0.5);
}

const char* smearingName(Smearing s) {
  switch (s) {
    case Smearing::Gaussian: return "Gaussian";
    case Smearing::Cold: return "cold (Marzari-Vanderbilt)";
    case Smearing::MethfesselPaxton: return "Methfessel-Paxton, first order";
    default: return "none";
  }
}

double occupation(Smearing s, double x) {
  switch (s) {
    case Smearing::Gaussian: return 0.5 * std::erfc(-x);
    case Smearing::Cold: {
      const double y = x - kShift;
      return 0.5 * std::erfc(-y) + std::exp(-y * y) / (std::sqrt(2.0) * kSqrtPi);
    }
    case Smearing::MethfesselPaxton: return 0.5 * std::erfc(-x) + x * std::exp(-x * x) / (2 * kSqrtPi);
    default: return x > 0 ? 1 : 0;
  }
}

double smearingEnergy(Smearing s, double x) {
  switch (s) {
    case Smearing::Gaussian: return -std::exp(-x * x) / (2 * kSqrtPi);
    case Smearing::Cold: {
      const double y = x - kShift;
      return y * std::exp(-y * y) / (std::sqrt(2.0) * kSqrtPi);
    }
    case Smearing::MethfesselPaxton: return (2 * x * x - 1) * std::exp(-x * x) / (4 * kSqrtPi);
    default: return 0;
  }
}

int smearingOrder(Smearing s) {
  return s == Smearing::Cold ? 3 : s == Smearing::MethfesselPaxton ? 4 : 2;
}

double fermiLevel(Smearing s, double width, const std::vector<Eigen::VectorXd>& bands,
                  const std::vector<KPoint>& kpoints, double electrons) {
  auto excess = [&](Smearing kind, double mu) {
    double n = 0;
    for (std::size_t k = 0; k < bands.size(); ++k)
      for (Eigen::Index b = 0; b < bands[k].size(); ++b)
        n += 2 * kpoints[k].weight * occupation(kind, (mu - bands[k][b]) / width);
    return n - electrons;
  };
  auto bisect = [&](Smearing kind, double low, double high, double target) {
    for (int i = 0; i < 200 && high - low > 1e-14 * std::max(1.0, std::fabs(high)); ++i) {
      const double mid = 0.5 * (low + high);
      (excess(kind, mid) < target ? low : high) = mid;
    }
    return 0.5 * (low + high);
  };
  double low = 1e300, high = -1e300;
  for (const Eigen::VectorXd& e : bands) { low = std::min(low, e.minCoeff()); high = std::max(high, e.maxCoeff()); }
  low -= 10 * width;
  high += 10 * width;
  if (excess(Smearing::Gaussian, high) < -1e-9) throw Error("too few bands for the electrons: raise 'bands'");
  // In a gap every level will do: the middle of those that hold the electrons.
  const double enough = 1e-10;
  const double start = 0.5 * (bisect(Smearing::Gaussian, low, high, -enough) + bisect(Smearing::Gaussian, low, high, enough));
  if (s == Smearing::Gaussian) return start;
  // The other two do not grow steadily with mu, so there may be several
  // solutions; the one next to the Gaussian level is wanted.  In a gap they may
  // have none but at its edge, which is wrong.
  if (std::fabs(excess(s, start)) < 10 * enough) return start;
  for (double d = 0.25 * width; ; d += 0.25 * width) {
    const double here = excess(s, start), up = excess(s, start + d), down = excess(s, start - d);
    if (here < 0 && up >= 0) return bisect(s, start + d - 0.25 * width, start + d, 0);
    if (here >= 0 && down < 0) return bisect(s, start - d, start - d + 0.25 * width, 0);
    if (start + d > high && start - d < low) throw Error("no Fermi level found: raise 'bands'");
  }
}

}  // namespace pw
