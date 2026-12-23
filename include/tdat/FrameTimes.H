/**
 * An MD run writes its energies and its frames at intervals of their own, so
 * a table row and a frame belong together by time, never by number.
 */
#ifndef FRAMETIMES_H
#define FRAMETIMES_H

#include <cmath>
#include <cstddef>
#include <vector>

namespace FrameTimes {

// Index of the time nearest to `at`; of equal ones the last, which a
// continued run wrote over the others.  -1 when there are none.
inline int nearest(const std::vector<double>& times, double at)
{
  int best = -1;
  for (size_t i = 0; i < times.size(); i++)
    if (best < 0 || std::fabs(times[i] - at) <= std::fabs(times[best] - at))
      best = (int)i;
  return best;
}

// The same moment, within the decimals the programs print (ps).
inline bool same(double a, double b)
{
  return std::fabs(a - b) <= 1.0e-4 + 1.0e-6*std::fabs(a);
}

// The value of a series at each frame; empty unless it has one for all.
inline std::vector<double> atFrames(const std::vector<double>& frames,
                                    const std::vector<double>& times,
                                    const std::vector<double>& values)
{
  std::vector<double> out;
  if (times.size() != values.size()) return out;
  for (double f : frames) {
    const int i = nearest(times, f);
    if (i < 0 || !same(times[i], f)) return std::vector<double>();
    out.push_back(values[i]);
  }
  return out;
}

}  // namespace FrameTimes

#endif
