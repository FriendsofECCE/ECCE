#ifndef TABLEPLOTSERIES_H_
#define TABLEPLOTSERIES_H_

// The curves of a two-dimensional table: one per column, against the row
// labels.  Without wx, so tests/plots/table_plot_series_test.C can check it.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace TablePlotSeries {

struct Curve { std::string name; std::vector<double> y; };

struct Plot
{
  std::vector<double> x;
  bool numeric = false;          // x is the row labels; else 1, 2, 3, ...
  std::vector<Curve> curves;     // largest value first
};

// `values` is row by row.  An empty Plot when the sizes do not agree.
inline Plot make(int rows, int cols, const std::vector<double>& values,
                 const std::vector<std::string>& rowLabels,
                 const std::vector<std::string>& colLabels)
{
  Plot p;
  if (rows < 1 || cols < 1 || values.size() != (size_t)rows * cols) return p;

  p.numeric = rowLabels.size() == (size_t)rows;
  for (int r = 0; p.numeric && r < rows; r++) {
    char *end = 0;
    const double v = std::strtod(rowLabels[r].c_str(), &end);
    if (end == rowLabels[r].c_str() || *end || !std::isfinite(v)) p.numeric = false;
    p.x.push_back(v);
  }
  if (!p.numeric) {
    p.x.clear();
    for (int r = 0; r < rows; r++) p.x.push_back(r + 1);
  }

  for (int c = 0; c < cols; c++) {
    Curve curve;
    curve.name = (size_t)c < colLabels.size() ? colLabels[c]
                                              : "Column " + std::to_string(c + 1);
    for (int r = 0; r < rows; r++) curve.y.push_back(values[(size_t)r * cols + c]);
    p.curves.push_back(curve);
  }
  // The key may have no room for every name: the large ones must be in it.
  std::stable_sort(p.curves.begin(), p.curves.end(),
                   [](const Curve& a, const Curve& b) {
                     return *std::max_element(a.y.begin(), a.y.end()) >
                            *std::max_element(b.y.begin(), b.y.end());
                   });
  return p;
}

} // namespace TablePlotSeries

#endif // TABLEPLOTSERIES_H_
