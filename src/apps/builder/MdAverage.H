/**
 * @file
 *
 * The steps the averages of an MD run are taken over, for any code (#1483).
 * No wx: tests/builder/mdaverage_test.C compiles alone.
 */
#ifndef MDAVERAGE_HH
#define MDAVERAGE_HH

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace mdaverage {

struct Range {
  size_t first;        // index of the first averaged step
  bool stages;         // the run has stages: production only
  std::string title;   // what the averages are over
};

//  TIMES are those of the N steps, START the time production begins (ps),
//  null for a run without stages.  Production that was not reached, or steps
//  without times, give first == n: no average rather than a wrong one.
inline Range over(const std::vector<double>& times, size_t n, const double *start)
{
  if (!start) return {0, false, "Average over run"};
  char text[96];
  size_t first = n;
  if (times.size() == n) {
    const double eps = 1e-6 * (1.0 + std::fabs(*start));
    for (size_t i = n; i-- > 0 && times[i] >= *start - eps; ) {
      first = i;
      //  The step at the border is logged twice, at the end of one stage and
      //  the start of the next.
      if (times[i] <= *start + eps) break;
    }
  }
  if (first == n)
    snprintf(text, sizeof text, "Production from %.6g ps: no steps to average", *start);
  else
    snprintf(text, sizeof text, "Averages over production, %.6g-%.6g ps", *start, times[n - 1]);
  return {first, true, text};
}

inline void meanSd(const std::vector<double>& v, size_t first, double& mean, double& sd)
{
  mean = sd = 0.0;
  const size_t n = v.size() > first ? v.size() - first : 0;
  if (n == 0) return;
  for (size_t i = first; i < v.size(); i++) mean += v[i];
  mean /= n;
  if (n < 2) return;
  for (size_t i = first; i < v.size(); i++) sd += (v[i] - mean) * (v[i] - mean);
  sd = std::sqrt(sd / (n - 1));
}

}  // namespace mdaverage

#endif
