// The curves of a plotted table (#1177), without wx: a code pack's table
// reaches the panel through TablePlotSeries::make.
#include <iostream>

#include "TablePlotSeries.H"

static int failed = 0;

static void check(bool ok, const char *what)
{
  std::cout << (ok ? "ok    " : "FAIL  ") << what << "\n";
  if (!ok) failed++;
}

int main()
{
  const std::vector<double> v = { 1, 8, 4,   3, 6, 3 };
  TablePlotSeries::Plot p =
      TablePlotSeries::make(2, 3, v, { "0", "0.1" }, { "OH", "H2", "O2" });
  check(p.numeric && p.x == std::vector<double>({ 0, 0.1 }), "x is the row labels");
  check(p.curves.size() == 3 && p.curves[0].name == "H2" && p.curves[1].name == "O2" &&
        p.curves[2].name == "OH", "a curve per column, the largest first");
  check(p.curves[0].y == std::vector<double>({ 8, 6 }) &&
        p.curves[2].y == std::vector<double>({ 1, 3 }), "each with its own column's values");

  p = TablePlotSeries::make(2, 3, v, { "step0", "step400" }, { "OH", "H2", "O2" });
  check(!p.numeric && p.x == std::vector<double>({ 1, 2 }), "labels without a time: the row's number");
  p = TablePlotSeries::make(2, 3, v, {}, {});
  check(!p.numeric && p.curves.size() == 3 && p.curves[0].name == "Column 2", "no labels at all");
  check(TablePlotSeries::make(2, 2, v, {}, {}).curves.empty(), "a size that does not agree plots nothing");
  check(TablePlotSeries::make(0, 3, {}, {}, {}).curves.empty(), "an empty table plots nothing");
  return failed ? 1 : 0;
}
