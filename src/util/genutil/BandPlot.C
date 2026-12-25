#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "util/BandPlot.H"

namespace {
//  Outputs print five decimals: closer energies are the same level.
const double SAME = 2.5e-5;

std::string number(const char *form, double v)
{
  char b[64];
  std::snprintf(b, sizeof b, form, v);
  return b;
}
}

BandPlot::BandPlot(const BandPlotInput& in) : p_in(in)
{
  const size_t n = p_in.distance.size();
  p_in.labels.resize(n, "-");
  if (n < 2) p_problem = "No band structure along a path is stored.";
  else if (p_in.bands < 1 || p_in.energies.size() != n * p_in.bands)
    p_problem = "The stored band energies do not match the points of the path.";
  if (!p_problem.empty()) { p_in.bands = 0; p_in.distance.clear(); return; }
  if (p_in.k.size() != n) p_in.k.clear();
  findPath();
  findGap();
}

void BandPlot::findPath()
{
  int from = 0;
  for (int i = 0; i < points(); i++) {
    //  A jump (U|K) adds nothing to the distance; both sides are corners.
    const bool jump = i > 0 && isCorner(i) && isCorner(i - 1) && x(i) - x(i - 1) < 1e-9;
    if (jump) {
      p_segments.push_back({from, i - 1});
      from = i;
    }
    if (!isCorner(i)) continue;
    const std::string name = display(p_in.labels[i]);
    if (!jump) p_corners.push_back({x(i), name});
    else if (p_corners.back().label != name) p_corners.back().label += "|" + name;
  }
  p_segments.push_back({from, points() - 1});
}

void BandPlot::findGap()
{
  const bool haveFermi = std::isfinite(p_in.fermi);
  p_filled = p_in.filled;
  if (haveFermi) {
    p_zeroKind = FERMI;
    p_zero = p_in.fermi;
    int below = 0;
    for (int b = 0; b < bands(); b++) {
      double lo = raw(0, b), hi = lo;
      for (int i = 1; i < points(); i++) {
        lo = std::min(lo, raw(i, b));
        hi = std::max(hi, raw(i, b));
      }
      if (hi <= p_in.fermi) below++;
      else if (lo < p_in.fermi) p_crossing.push_back(b);
    }
    //  A path can miss the Fermi surface of a metal, so without the number
    //  of filled bands only the program can say that there is a gap.
    if (p_filled == 0 && p_crossing.empty() && p_in.reportedGap > 0) p_filled = below;
  }
  if (p_filled < 1 || p_filled > bands()) { p_filled = 0; return; }

  //  Of equal energies the labelled point is named.
  auto better = [&](double v, double best, int at, int bestAt) {
    return v < best - SAME ||
           (v < best + SAME && isCorner(at) && !isCorner(bestAt));
  };
  p_topAt = 0;
  for (int i = 1; i < points(); i++)
    if (better(-raw(i, p_filled - 1), -raw(p_topAt, p_filled - 1), i, p_topAt)) p_topAt = i;
  const double top = raw(p_topAt, p_filled - 1);
  if (!haveFermi) {
    p_zeroKind = VALENCE_TOP;
    p_zero = top;
  }
  if (p_filled == bands()) return;
  auto direct = [&](int i) { return raw(i, p_filled) - raw(i, p_filled - 1); };
  p_bottomAt = p_directAt = 0;
  for (int i = 1; i < points(); i++) {
    if (better(raw(i, p_filled), raw(p_bottomAt, p_filled), i, p_bottomAt)) p_bottomAt = i;
    if (better(direct(i), direct(p_directAt), i, p_directAt)) p_directAt = i;
  }
  p_gap = raw(p_bottomAt, p_filled) - top;
  p_direct = direct(p_directAt);
  if (p_gap <= 0) { p_gap = 0; p_overlap = true; }
}

double BandPlot::fillLevel() const
{
  if (hasGap()) return (raw(p_topAt, p_filled - 1) + raw(p_bottomAt, p_filled)) / 2;
  return p_filled > 0 && !p_overlap ? NAN : p_in.fermi;
}

double BandPlot::fillLevel(int band) const
{
  if (hasGap()) return band < p_filled ? HUGE_VAL : -HUGE_VAL;
  const double level = fillLevel();
  return std::isnan(level) ? HUGE_VAL : level;
}

std::vector<BandPlot::Piece> BandPlot::split(const std::vector<double>& x, const std::vector<double>& y, double level)
{
  std::vector<Piece> out;
  if (x.empty() || x.size() != y.size()) return out;
  out.push_back({y[0] <= level, {x[0]}, {y[0]}});
  for (size_t i = 1; i < x.size(); i++) {
    const bool filled = std::max(y[i - 1], y[i]) <= level;
    const bool cut = std::min(y[i - 1], y[i]) < level && !filled;
    if (cut) {
      const double at = x[i - 1] + (x[i] - x[i - 1]) * (level - y[i - 1]) / (y[i] - y[i - 1]);
      if (out.back().filled != (y[i - 1] < level)) out.push_back({y[i - 1] < level, {x[i - 1]}, {y[i - 1]}});
      out.back().x.push_back(at);
      out.back().y.push_back(level);
      out.push_back({y[i] < level, {at}, {level}});
    } else if (out.back().filled != filled) {
      out.push_back({filled, {x[i - 1]}, {y[i - 1]}});
    }
    out.back().x.push_back(x[i]);
    out.back().y.push_back(y[i]);
  }
  //  A curve that starts on the level and rises leaves a piece of one point.
  if (out.size() > 1 && out[0].x.size() == 1) out.erase(out.begin());
  return out;
}

std::string BandPlot::display(const std::string& label)
{
  std::string s = label;
  if (!s.empty() && s[0] == '\\') s.erase(0, 1);
  std::string low = s;
  for (char& c : low) c = (char)std::tolower((unsigned char)c);
  if (low == "g" || low == "gamma" || low == "gg") return "\xCE\x93";
  if (low == "delta") return "\xCE\x94";
  if (low == "lambda") return "\xCE\x9B";
  if (low == "sigma") return "\xCE\xA3";
  return s;
}

std::string BandPlot::axisLabel() const
{
  if (p_zeroKind == FERMI) return "Energy - Fermi level (eV)";
  if (p_zeroKind == VALENCE_TOP) return "Energy - top of the valence band (eV)";
  return "Energy (eV)";
}

std::string BandPlot::place(int point) const
{
  if (point < 0 || point >= points()) return "";
  if (isCorner(point)) return display(p_in.labels[point]);
  int a = point, b = point;
  while (a > 0 && !isCorner(a)) a--;
  while (b < points() - 1 && !isCorner(b)) b++;
  if (!isCorner(a) || !isCorner(b) || !(x(b) > x(a)))
    return "point " + std::to_string(point + 1) + " of the path";
  return number("%.0f %% of the way from ", 100 * (x(point) - x(a)) / (x(b) - x(a))) +
         display(p_in.labels[a]) + " to " + display(p_in.labels[b]);
}

std::string BandPlot::words() const
{
  if (!p_problem.empty()) return p_problem;
  if (hasGap()) {
    if (isDirect())
      return "Direct band gap of " + number("%.3f eV", p_gap) + " at " + place(p_directAt) + ".";
    return "Indirect band gap of " + number("%.3f eV", p_gap) + ": top of the valence band at " +
           place(p_topAt) + ", bottom of the conduction band at " + place(p_bottomAt) +
           ". Smallest direct gap " + number("%.3f eV", p_direct) + " at " + place(p_directAt) + ".";
  }
  if (!p_crossing.empty()) {
    std::string s = p_crossing.size() == 1 ? "Metal: band " : "Metal: bands ";
    for (size_t i = 0; i < p_crossing.size(); i++)
      s += (i ? ", " : "") + std::to_string(p_crossing[i] + 1);
    return s + (p_crossing.size() == 1 ? " crosses" : " cross") + " the Fermi level.";
  }
  if (p_overlap)
    return "No band gap: an empty band reaches below a filled one, so this is a metal or nearly one.";
  if (p_zeroKind == FERMI)
    return "No band crosses the Fermi level on this path, but the run reports no band gap.";
  if (p_filled > 0) return "No empty bands were calculated, so the gap is not known.";
  return "Neither a Fermi level nor the number of filled bands is stored; energies are as the code prints them.";
}

void BandPlot::fullRange(double *lo, double *hi) const
{
  *lo = 0;
  *hi = 1;
  if (!points()) return;
  const auto m = std::minmax_element(p_in.energies.begin(), p_in.energies.end());
  const double pad = std::max(0.1, 0.03 * (*m.second - *m.first));
  *lo = *m.first - p_zero - pad;
  *hi = *m.second - p_zero + pad;
}

void BandPlot::defaultRange(double *lo, double *hi) const
{
  fullRange(lo, hi);
  if (p_zeroKind == AS_STORED) return;
  //  Steps of 5 eV, so that most crystals open with one window and can be
  //  compared side by side.
  *lo = std::max(5 * std::floor(*lo / 5), -15.0);
  *hi = std::max(std::min(*hi, 10.0), 1.0);
  if (*lo > -1.0) *lo = -1.0;
}

std::string BandPlot::csv() const
{
  std::string s = "# " + words() + "\n# Zero of energy: ";
  s += p_zeroKind == FERMI ? "Fermi level" : p_zeroKind == VALENCE_TOP ? "top of the valence band" : "as stored";
  s += number(", %.5f eV as stored\n", p_zero);
  s += "Point,Label,Distance";
  if (!p_in.k.empty()) s += ",k1,k2,k3";
  for (int b = 0; b < bands(); b++) s += ",Band " + std::to_string(b + 1) + " (eV)";
  s += "\n";
  for (int i = 0; i < points(); i++) {
    s += std::to_string(i + 1) + "," + (isCorner(i) ? display(p_in.labels[i]) : "") + number(",%.6f", x(i));
    if (!p_in.k.empty())
      for (int c = 0; c < 3; c++) s += number(",%.6f", c < (int)p_in.k[i].size() ? p_in.k[i][c] : 0);
    for (int b = 0; b < bands(); b++) s += number(",%.5f", energy(i, b));
    s += "\n";
  }
  return s;
}
