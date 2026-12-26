/*
 * The pieces of the shared scatter plot that need no template: the ink and
 * the tick arithmetic (#1373 part 2, out of the QSAR window of #996).
 */
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include <wx/settings.h>

#include "ScatterPlot.H"

namespace plot {

const wxColour BLUE(30, 90, 170), RED(200, 50, 40), ORANGE(230, 140, 20), INK(40, 40, 40),
               GRIDC(225, 225, 225);

wxFont font(double size, bool bold)
{
  wxFont f = wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT);
  f.SetPointSize((int)std::lround(f.GetPointSize() * size));
  if (bold) f.SetWeight(wxFONTWEIGHT_BOLD);
  return f;
}

//  1, 2 or 5 times a power of ten: the steps a reader can add up in the head.
double niceStep(double range, int want)
{
  const double raw = range / std::max(1, want);
  const double mag = std::pow(10.0, std::floor(std::log10(raw)));
  const double f = raw / mag;
  return mag * (f < 1.5 ? 1 : f < 3.5 ? 2 : f < 7.5 ? 5 : 10);
}

std::string tickText(double v, double step)
{
  char b[32];
  const int dec = step >= 1 ? 0 : (int)std::ceil(-std::log10(step));
  snprintf(b, sizeof b, "%.*f", std::min(dec, 6), std::fabs(v) < step * 1e-6 ? 0.0 : v);
  return b;
}

}  // namespace plot
