#ifndef CELLSTEPSERIES_HH
#define CELLSTEPSERIES_HH

// Cell lengths, angles and volume per geometry step, derived from LATTICEVEC,
// and the stress components from STRESSVEC, for Geometry Step Plots (#702).

#include <cmath>
#include <string>
#include <vector>


#include "dsm/IPropCalculation.H"
#include "tdat/CellCompare.H"
#include "tdat/PropTSVecTable.H"
#include "util/StressTensor.H"

namespace CellStepSeries {

struct Series { const char *key, *name, *unit; };
inline const std::vector<Series>& all()
{
  static const std::vector<Series> s = {
    {"cell:a", "Cell Length a", "Angstrom"},
    {"cell:b", "Cell Length b", "Angstrom"},
    {"cell:c", "Cell Length c", "Angstrom"},
    {"cell:alpha", "Cell Angle alpha", "degree"},
    {"cell:beta", "Cell Angle beta", "degree"},
    {"cell:gamma", "Cell Angle gamma", "degree"},
    {"cell:volume", "Cell Volume", "Angstrom^3"}};
  return s;
}

// The stress tensor of each step (STRESSVEC), in GPa with tension positive as
// the Stress Tensor panel has it, and the pressure from its trace.
inline const std::vector<Series>& stressSeries()
{
  static const std::vector<Series> s = {
    {"stress:xx", "Stress xx", "GPa"},
    {"stress:yy", "Stress yy", "GPa"},
    {"stress:zz", "Stress zz", "GPa"},
    {"stress:xy", "Stress xy", "GPa"},
    {"stress:xz", "Stress xz", "GPa"},
    {"stress:yz", "Stress yz", "GPa"},
    {"stress:p", "Pressure from the Stress Tensor", "GPa"}};
  return s;
}

inline bool isStress(const std::string& k) { return k.compare(0, 7, "stress:") == 0; }
inline bool isKey(const std::string& k) { return k.compare(0, 5, "cell:") == 0 || isStress(k); }

typedef CellCompare::Cell Cell;

// One cell per stored step, in Angstrom; empty when there is no varying cell.
inline std::vector<Cell> cells(IPropCalculation *calc)
{
  std::vector<Cell> out;
  PropTSVecTable *t = dynamic_cast<PropTSVecTable*>(calc->getProperty("LATTICEVEC"));
  if (!t || t->rows() != 3 || t->columns() != 3) return out;
  const double f = (t->units().find("ohr") != std::string::npos) ? 0.529177210903 : 1.0;
  for (int s = 0; s < t->tables(); s++) {
    double v[3][3];
    for (int r = 0; r < 3; r++)
      for (int k = 0; k < 3; k++) v[r][k] = t->value(s, r, k) * f;
    const Cell c = CellCompare::fromVectors(v);
    if (!(c.a > 0)) { out.clear(); return out; }
    out.push_back(c);
  }
  return out;
}

inline double pick(const Cell& c, const std::string& key)
{
  if (key == "cell:a") return c.a;
  if (key == "cell:b") return c.b;
  if (key == "cell:c") return c.c;
  if (key == "cell:alpha") return c.alpha;
  if (key == "cell:beta") return c.beta;
  if (key == "cell:gamma") return c.gamma;
  return c.volume;
}

// A cell series is offered only when the cell changes from step to step.
inline bool varies(IPropCalculation *calc)
{
  // Relative, well above the last printed digit of the outputs.
  const auto differ = [](double x, double y) { return std::fabs(x - y) > 1e-6 * std::fabs(y); };
  const std::vector<Cell> all = cells(calc);
  for (const Cell& c : all) {
    const Cell& f = all.front();
    if (differ(c.a, f.a) || differ(c.b, f.b) || differ(c.c, f.c) || differ(c.alpha, f.alpha) ||
        differ(c.beta, f.beta) || differ(c.gamma, f.gamma)) return true;
  }
  return false;
}

// One tensor per stored step; empty when the output has none.
inline std::vector<StressTensor::Result> stresses(IPropCalculation *calc)
{
  std::vector<StressTensor::Result> out;
  PropTSVecTable *t = dynamic_cast<PropTSVecTable*>(calc->getProperty("STRESSVEC"));
  if (!t || t->rows() != 3 || t->columns() != 3) return out;
  for (int s = 0; s < t->tables(); s++) {
    double kbar[9];
    for (int i = 0; i < 9; i++) kbar[i] = t->value(s, i / 3, i % 3);
    StressTensor::Result r;
    if (!StressTensor::analyse(kbar, r)) return std::vector<StressTensor::Result>();
    out.push_back(r);
  }
  return out;
}

inline double pick(const StressTensor::Result& r, const std::string& key)
{
  if (key == "stress:p") return r.pressure;
  return r.sigma[key[7] - 'x'][key[8] - 'x'];
}

inline std::vector<double> values(IPropCalculation *calc, const std::string& key)
{
  std::vector<double> v;
  if (isStress(key)) {
    for (const StressTensor::Result& r : stresses(calc)) v.push_back(pick(r, key));
    return v;
  }
  for (const Cell& c : cells(calc)) v.push_back(pick(c, key));
  return v;
}

inline std::string unitOf(const std::string& key)
{
  for (const Series& s : all()) if (key == s.key) return s.unit;
  for (const Series& s : stressSeries()) if (key == s.key) return s.unit;
  return std::string();
}

}  // namespace CellStepSeries

#endif
