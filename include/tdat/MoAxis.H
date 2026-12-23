#ifndef MOAXIS_H_
#define MOAXIS_H_

#include <algorithm>
#include <cmath>
#include <vector>

/**
 * The energy axis of the MO diagram, free of wx so that a test can measure
 * how large a splitting is drawn.
 */
namespace MoAxis
{
  const double EV = 1.0/27.211386245988;    // Hartree

  /** An axis never shows less than this (eV): fitted to its levels alone, it
      drew the 0.08 eV of He2 at 3 Angstrom as large as a real bond (#1126). */
  const double MIN_SPAN = 4.0;

  /** Gaps up to this (eV) are never compressed relative to one another. */
  const double MIN_CAP = 0.5;

  /** Widens lo..hi about its middle to MIN_SPAN; `ev` is one eV in its unit. */
  inline void widen(double& lo, double& hi, double ev)
  {
    const double missing = MIN_SPAN*ev - (hi - lo);
    if (missing > 0.0) { lo -= 0.5*missing; hi += 0.5*missing; }
  }

  /**
   * Knots of the monotone map energy -> 0..1: gaps above twice the median are
   * compressed.  The cap has a floor, or a column of nearly degenerate pairs
   * would set a tiny median and magnify their splittings.  Empty: linear.
   */
  inline void knots(std::vector<double> e, double ev, std::vector<double>& kE, std::vector<double>& kF)
  {
    kE.clear(); kF.clear();
    std::sort(e.begin(), e.end());
    std::vector<double> k;
    for (size_t i = 0; i < e.size(); i++)
      if (k.empty() || e[i] - k.back() > 1.0e-6) k.push_back(e[i]);
    if (k.size() < 3) return;
    std::vector<double> gaps;
    for (size_t i = 1; i < k.size(); i++) gaps.push_back(k[i] - k[i-1]);
    std::vector<double> sorted = gaps;
    std::sort(sorted.begin(), sorted.end());
    const double cap = std::max(2.0*sorted[sorted.size()/2], MIN_CAP*ev);
    double total = 0.0;
    std::vector<double> cum(1, 0.0);
    for (size_t i = 0; i < gaps.size(); i++) {
      total += gaps[i] <= cap ? gaps[i] : cap*(1.0 + 0.5*std::log(gaps[i]/cap));
      cum.push_back(total);
    }
    kE = k;
    for (size_t i = 0; i < cum.size(); i++) kF.push_back(cum[i]/total);
  }
}

#endif // MOAXIS_H_
