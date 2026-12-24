#ifndef DIHEDRALORDER_HH
#define DIHEDRALORDER_HH

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <vector>

/**
 * A dihedral scan that passes 180 degrees counts on (180, 190, ... 540).
 * Puts such a coordinate into -180..180 and in the order of the angle;
 * order[i] is the scan step shown at place i.  False, and nothing changed,
 * when the coordinate stays within -180..180 already.
 */
inline bool dihedralOrder(std::vector<double>& coord, std::vector<size_t>& order)
{
  bool beyond = false;
  for (double c : coord) beyond = beyond || std::fabs(c) > 180.0 + 1e-4;
  if (!beyond) return false;
  std::vector<double> in(coord.size());
  bool atEnd = false;
  for (size_t i = 0; i < coord.size(); i++) {
    in[i] = std::remainder(coord[i], 360.0);
    //  A full turn meets itself at 180: one of the two goes to -180.
    if (std::fabs(std::fabs(in[i]) - 180.0) < 1e-4) {
      in[i] = atEnd ? 180.0 : -180.0;
      atEnd = true;
    }
  }
  order.resize(coord.size());
  std::iota(order.begin(), order.end(), size_t(0));
  std::stable_sort(order.begin(), order.end(),
                   [&](size_t a, size_t b) { return in[a] < in[b]; });
  for (size_t i = 0; i < order.size(); i++) coord[i] = in[order[i]];
  return true;
}

/**
 * The order in which a curve is drawn and written: by angle for a dihedral
 * that passes 180 degrees, by coordinate when asked (a joined curve), else as
 * scanned.  Give the coordinate in scan order: which end of a full turn goes
 * to -180 depends on it.  order[i] is the scan step shown at place i.
 */
inline std::vector<size_t> curveOrder(std::vector<double>& coord, bool degrees, bool sorted)
{
  std::vector<size_t> order(coord.size());
  std::iota(order.begin(), order.end(), size_t(0));
  if ((degrees && dihedralOrder(coord, order)) || !sorted) return order;
  const std::vector<double> was = coord;
  std::stable_sort(order.begin(), order.end(),
                   [&](size_t a, size_t b) { return was[a] < was[b]; });
  for (size_t i = 0; i < order.size(); i++) coord[i] = was[order[i]];
  return order;
}

#endif
