#include <limits>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>

#include "tdat/VibSpectrum.H"

using std::max;
using std::min;


// ---- SpectrumAxis --------------------------------------------------------

SpectrumAxis::SpectrumAxis()
  : p_fullLo(0), p_fullHi(4000), p_lo(0), p_hi(4000), p_reversed(true),
    p_minSpan(minSpan())
{
}

void SpectrumAxis::setFull(double lo, double hi)
{
  if (hi < lo) { double t = lo; lo = hi; hi = t; }
  if (hi - lo < p_minSpan) hi = lo + p_minSpan;
  p_fullLo = p_lo = lo;
  p_fullHi = p_hi = hi;
}

bool SpectrumAxis::zoomed() const
{
  return p_lo > p_fullLo + 1e-9 || p_hi < p_fullHi - 1e-9;
}

double SpectrumAxis::toFraction(double wavenumber) const
{
  const double f = (wavenumber - p_lo) / (p_hi - p_lo);
  return p_reversed ? 1.0 - f : f;
}

double SpectrumAxis::fromFraction(double fraction) const
{
  const double f = p_reversed ? 1.0 - fraction : fraction;
  return p_lo + f * (p_hi - p_lo);
}

//  Keeps the width and slides the window back inside the data, so
//  panning stops at the edge instead of showing empty axis beyond it.
void SpectrumAxis::clamp()
{
  const double full = p_fullHi - p_fullLo;
  double width = p_hi - p_lo;
  if (width < p_minSpan) {
    const double mid = 0.5 * (p_lo + p_hi);
    width = min(p_minSpan, full);
    p_lo = mid - 0.5 * width;
    p_hi = mid + 0.5 * width;
  }
  if (width >= full) {
    p_lo = p_fullLo;
    p_hi = p_fullHi;
    return;
  }
  if (p_lo < p_fullLo) { p_lo = p_fullLo; p_hi = p_lo + width; }
  if (p_hi > p_fullHi) { p_hi = p_fullHi; p_lo = p_hi - width; }
}

void SpectrumAxis::zoomTo(double a, double b)
{
  if (b < a) { double t = a; a = b; b = t; }
  p_lo = a;
  p_hi = b;
  clamp();
}

void SpectrumAxis::zoomAbout(double centre, double factor)
{
  p_lo = centre - (centre - p_lo) * factor;
  p_hi = centre + (p_hi - centre) * factor;
  clamp();
}

void SpectrumAxis::pan(double delta)
{
  p_lo += delta;
  p_hi += delta;
  clamp();
}

void SpectrumAxis::reset()
{
  p_lo = p_fullLo;
  p_hi = p_fullHi;
}


// ---- ticks ---------------------------------------------------------------

namespace {

//  1, 2 or 5 times a power of ten, the smallest not below `raw`.
double niceStep(double raw)
{
  if (!(raw > 0)) return 1.0;
  const double p = std::pow(10.0, std::floor(std::log10(raw)));
  const double m = raw / p;
  double n = 10;
  if (m <= 1.0 + 1e-9) n = 1;
  else if (m <= 2.0 + 1e-9) n = 2;
  else if (m <= 5.0 + 1e-9) n = 5;
  return n * p;
}

int decimalsFor(double step)
{
  int d = 0;
  while (d < 6 && std::fabs(step * std::pow(10.0, d) -
                            std::floor(step * std::pow(10.0, d) + 0.5)) > 1e-9)
    d++;
  return d;
}

}

SpectrumTicks niceTicks(double lo, double hi, int target)
{
  SpectrumTicks t;
  t.step = 1;
  t.decimals = 0;
  if (hi < lo) { double x = lo; lo = hi; hi = x; }
  if (target < 2) target = 2;
  if (!(hi > lo)) { t.values.push_back(lo); return t; }

  t.step = niceStep((hi - lo) / target);
  t.decimals = decimalsFor(t.step);
  double first = std::ceil(lo / t.step - 1e-9) * t.step;
  for (int i = 0; i < 1000; i++) {
    double v = first + i * t.step;
    if (v > hi + t.step * 1e-9) break;
    //  -0 would print as "-0".
    if (std::fabs(v) < t.step * 1e-9) v = 0.0;
    t.values.push_back(v);
  }
  return t;
}

SpectrumYAxis niceYAxis(double maximum, int target)
{
  SpectrumYAxis y;
  if (!(maximum > 0)) maximum = 1.0;
  if (target < 2) target = 2;
  const double step = niceStep(maximum / target);
  y.top = std::ceil(maximum / step - 1e-9) * step;
  y.ticks = niceTicks(0, y.top, (int)std::ceil(y.top / step - 1e-9) + 1);
  y.ticks.step = step;
  y.ticks.decimals = decimalsFor(step);
  return y;
}


// ---- VibSpectrum ---------------------------------------------------------

VibSpectrum::VibSpectrum()
  : p_x(X_WAVENUMBER), p_scale(1.0), p_fwhm(15.0), p_shape(LINE_GAUSSIAN)
{
  for (int k = 0; k < VIB_KINDS; k++) { p_has[k] = false; p_relative[k] = false; }
}

void VibSpectrum::setModes(const vector<double>& wavenumbers,
                           const vector<string>& irreps)
{
  p_freq = wavenumbers;
  p_irrep.assign(p_freq.size(), string());
  for (size_t i = 0; i < irreps.size() && i < p_irrep.size(); i++)
    p_irrep[i] = irreps[i];
  for (int k = 0; k < 2; k++) {
    p_inten[k].clear();
    p_has[k] = false;
    p_relative[k] = false;
    p_units[k].clear();
  }
}

static string upper(const string& s)
{
  string u;
  for (size_t i = 0; i < s.size(); i++)
    if (!std::isspace((unsigned char)s[i]))
      u += (char)std::toupper((unsigned char)s[i]);
  return u;
}

bool VibSpectrum::knownIntensityUnits(VibKind kind, const string& units)
{
  const string u = upper(units);
  if (kind == VIB_CD) return u == "10^-44CGS";
  if (kind == VIB_IR) return u == "KM/MOLE" || u == "KM/MOL";
  //  Gaussian writes A^4/AMU, ORCA A**4/AMU.
  return u == "A^4/AMU" || u == "A**4/AMU" || u == "A4/AMU";
}

void VibSpectrum::setIntensities(VibKind kind, const vector<double>& values,
                                 const string& units)
{
  p_inten[kind] = values;
  p_inten[kind].resize(p_freq.size(), 0.0);
  //  All zeros is a code saying "not computed" (Gaussian writes zero
  //  Raman activities without Raman=), not a spectrum with no bands.
  p_has[kind] = false;
  for (size_t i = 0; i < values.size(); i++)
    if (values[i] != 0.0) p_has[kind] = true;
  p_units[kind] = units;
  p_relative[kind] = nmr() ? false : electronic() ? upper(units) !=
                                        (kind == VIB_CD ? "10^-40CGS" : "F")
                                  : !knownIntensityUnits(kind, units);
}

string VibSpectrum::unitLabel(VibKind kind) const
{
  if (nmr()) return "nuclei";
  if (p_relative[kind]) return "relative";
  if (kind == VIB_CD)
    return electronic() ? "10\xE2\x81\xBB\xE2\x81\xB4\xE2\x81\xB0 cgs"
                        : "10\xE2\x81\xBB\xE2\x81\xB4\xE2\x81\xB4 cgs";
  if (electronic()) return "f";
  return kind == VIB_IR ? "km/mol" : "\xC3\x85\xE2\x81\xB4/amu";
}

string VibSpectrum::axisLabel(VibKind kind) const
{
  if (nmr()) return "Nucleus count";
  if (kind == VIB_CD) return "Rotatory strength (" + unitLabel(kind) + ")";
  if (electronic())
    return p_relative[kind] ? "Absorption (relative)" : "Oscillator strength f";
  const string name = kind == VIB_IR ? "IR" : "Raman";
  if (p_relative[kind]) return name + " intensity (relative)";
  return name + (kind == VIB_IR ? " intensity (" : " activity (") +
         unitLabel(kind) + ")";
}

bool VibSpectrum::isVibration(int i) const
{
  if (nmr()) return std::isfinite(p_freq[i]);
  if (electronic()) return p_freq[i] > 0;
  return VibFrequency::isReal(p_freq[i]) || VibFrequency::isImaginary(p_freq[i]);
}

bool VibSpectrum::isImaginary(int i) const
{
  return p_x == X_WAVENUMBER && VibFrequency::isImaginary(p_freq[i]);
}

//  What is drawn for mode i: the code's number, or, when its unit is
//  not known, the number divided by the largest so the pane still has
//  a scale to read.
double VibSpectrum::drawn(VibKind kind, int i) const
{
  const double v = p_inten[kind][i];
  if (!p_relative[kind]) return v;
  double top = 0;
  for (size_t j = 0; j < p_inten[kind].size(); j++)
    if (isVibration((int)j)) top = max(top, std::fabs(p_inten[kind][j]));
  return top > 0 ? v / top : 0.0;
}

vector<VibStick> VibSpectrum::sticks(VibKind kind) const
{
  vector<VibStick> out;
  if (!p_has[kind]) return out;
  for (int i = 0; i < (int)p_freq.size(); i++) {
    if (!isVibration(i)) continue;
    VibStick s;
    s.mode = i;
    s.wavenumber = wavenumber(i);
    s.intensity = drawn(kind, i);
    s.irrep = p_irrep[i];
    s.imaginary = isImaginary(i);
    out.push_back(s);
  }
  return out;
}

double VibSpectrum::lineValue(LineShape shape, double offset, double fwhm)
{
  if (!(fwhm > 0)) return 0.0;
  const double pi = 3.14159265358979323846;
  if (shape == LINE_LORENTZIAN) {
    const double g = 0.5 * fwhm;
    return (g / pi) / (offset * offset + g * g);
  }
  const double ln2 = std::log(2.0);
  const double norm = 2.0 * std::sqrt(ln2 / pi) / fwhm;
  const double x = offset / fwhm;
  return norm * std::exp(-4.0 * ln2 * x * x);
}

double VibSpectrum::envelope(VibKind kind, double wn) const
{
  if (!p_has[kind] || !(p_fwhm > 0)) return 0.0;
  double sum = 0;
  for (int i = 0; i < (int)p_freq.size(); i++) {
    if (!isVibration(i) || isImaginary(i)) continue;
    sum += drawn(kind, i) *
           lineValue(p_shape, nativeOf(wn) - p_freq[i] * p_scale, p_fwhm);
  }
  return sum;
}

void VibSpectrum::setCompare(const VibSpectrum& other, const string& label,
                             const string& code)
{
  p_cmp.clear();
  addCompare(other, label, code);
}

bool VibSpectrum::addCompare(const VibSpectrum& other, const string& label,
                             const string& code)
{
  if (compareCount() >= MAX_COMPARE) return false;
  Other o = { std::make_shared<VibSpectrum>(other), label, code };
  o.spec->p_cmp.clear();
  o.spec->p_scale = p_scale;
  o.spec->p_fwhm = p_fwhm;
  o.spec->p_shape = p_shape;
  p_cmp.push_back(o);
  return true;
}

//  Both known units (km/mol) or both relative: as printed.  Otherwise the
//  other is stretched so its tallest stick equals this one's.
double VibSpectrum::compareFactor(VibKind kind, int n) const
{
  if (!hasCompare(kind, n) || !p_has[kind]) return 1.0;
  if (p_relative[kind] == p_cmp[n].spec->p_relative[kind]) return 1.0;
  double mine = 0, theirs = 0;
  const vector<VibStick> a = sticks(kind), b = p_cmp[n].spec->sticks(kind);
  for (size_t i = 0; i < a.size(); i++) mine = max(mine, std::fabs(a[i].intensity));
  for (size_t i = 0; i < b.size(); i++) theirs = max(theirs, std::fabs(b[i].intensity));
  return theirs > 0 && mine > 0 ? mine / theirs : 1.0;
}

vector<VibStick> VibSpectrum::compareSticks(VibKind kind, int n) const
{
  vector<VibStick> out;
  if (!hasCompare(kind, n)) return out;
  out = p_cmp[n].spec->sticks(kind);
  const double f = compareFactor(kind, n);
  for (size_t i = 0; i < out.size(); i++) out[i].intensity *= f;
  return out;
}

double VibSpectrum::compareEnvelope(VibKind kind, double wn, int n) const
{
  if (!hasCompare(kind, n)) return 0.0;
  return p_cmp[n].spec->envelope(kind, wn) * compareFactor(kind, n);
}

void VibSpectrum::setExperimental(const vector<double>& x,
                                  const vector<double>& a, const string& label)
{
  p_expX = x;
  p_expY = a;
  p_expLabel = label;
}

double VibSpectrum::experimentalFactor(VibKind kind, double lo, double hi) const
{
  if (!hasExperimental() || !(hi > lo)) return 0.0;
  double top = 0;
  for (size_t i = 0; i < p_expX.size(); i++)
    if (p_expX[i] >= lo && p_expX[i] <= hi) top = max(top, p_expY[i]);
  const long n = (long)std::floor((hi - lo) + 1e-9);
  double mine = 0;
  for (long i = 0; i <= n; i++) mine = max(mine, envelope(kind, lo + i));
  return top > 0 ? mine / top : 0.0;
}

double VibSpectrum::experimentalValue(double x, double factor) const
{
  const size_t n = p_expX.size();
  if (n < 2 || x < p_expX[0] || x > p_expX[n - 1])
    return std::numeric_limits<double>::quiet_NaN();
  size_t lo = 0, hi = n - 1;
  while (hi - lo > 1) {
    const size_t mid = (lo + hi) / 2;
    if (p_expX[mid] <= x) lo = mid; else hi = mid;
  }
  const double dx = p_expX[hi] - p_expX[lo];
  const double y = dx == 0 ? p_expY[lo]
      : p_expY[lo] + (p_expY[hi] - p_expY[lo]) * (x - p_expX[lo]) / dx;
  return factor * y;
}

//  A signed spectrum is scaled by its largest band of either sign.
static double sizeOf(VibKind kind, double v)
{
  return signedKind(kind) ? std::fabs(v) : v;
}

double VibSpectrum::maxStick(VibKind kind, double lo, double hi) const
{
  double m = 0;
  const vector<VibStick> s = sticks(kind);
  for (size_t i = 0; i < s.size(); i++)
    if (s[i].wavenumber >= lo && s[i].wavenumber <= hi)
      m = max(m, sizeOf(kind, s[i].intensity));
  for (int k = 0; k < compareCount(); k++)
    for (const VibStick& c : compareSticks(kind, k))
      if (c.wavenumber >= lo && c.wavenumber <= hi) m = max(m, sizeOf(kind, c.intensity));
  return m;
}

double VibSpectrum::maxEnvelope(VibKind kind, double lo, double hi) const
{
  if (!(p_fwhm > 0) || !(hi > lo) || (!p_has[kind] && !hasCompare(kind)))
    return 0.0;
  //  Sampled finely enough to find the top of the narrowest line, and at
  //  each band centre, which is where a lone line peaks.
  //  The width is in eV on an nm axis too, so there it cannot set the grid.
  const int n = electronic() ? 4000
      : (int)min(20000.0, max(200.0, 8.0 * (hi - lo) / p_fwhm));
  double m = 0;
  for (int i = 0; i <= n; i++) {
    const double x = lo + (hi - lo) * i / n;
    m = max(m, sizeOf(kind, envelope(kind, x)));
    for (int k = 0; k < compareCount(); k++)
      m = max(m, sizeOf(kind, compareEnvelope(kind, x, k)));
  }
  for (int i = 0; i < (int)p_freq.size(); i++) {
    const double c = wavenumber(i);
    if (c >= lo && c <= hi) m = max(m, sizeOf(kind, envelope(kind, c)));
  }
  for (int k = 0; k < compareCount(); k++)
    for (int i = 0; i < (int)p_cmp[k].spec->p_freq.size(); i++) {
      const double c = p_cmp[k].spec->wavenumber(i);
      if (c >= lo && c <= hi) m = max(m, sizeOf(kind, compareEnvelope(kind, c, k)));
    }
  return m;
}

//  Round numbers around the states: 0.5 eV or 10 nm steps, at least 3 widths
//  of margin so a band at the edge is not cut off.
void VibSpectrum::electronicRange(double minPos, double maxPos, bool any,
                                  double *lo, double *hi) const
{
  //  minPos/maxPos are positions in the axis unit, as defaultRange collects.
  if (!any) { *lo = p_x == X_NM ? 100 : 0; *hi = p_x == X_NM ? 800 : 10; return; }
  const double pad = max(3.0 * p_fwhm, 0.3);         // eV
  if (p_x == X_EV) {
    *lo = max(0.0, std::floor((minPos - pad) / 0.5) * 0.5);
    *hi = std::ceil((maxPos + pad) / 0.5) * 0.5;
  } else {
    //  nm: the energy margin, mapped; lowest energy gives the longest wave.
    const double eLo = max(0.2, toEv(maxPos) - pad), eHi = toEv(minPos) + pad;
    *lo = std::floor(fromEv(eHi) / 10.0) * 10.0;
    *hi = std::ceil(fromEv(eLo) / 10.0) * 10.0;
    if (*lo < 0) *lo = 0;
  }
}

void VibSpectrum::defaultRange(double *lo, double *hi) const
{
  double minReal = 1e30, maxReal = -1e30, minImag = 0;
  bool any = false;
  for (int i = 0; i < (int)p_freq.size(); i++) {
    if (!isVibration(i)) continue;
    const double w = wavenumber(i);
    any = true;
    if (isImaginary(i)) minImag = min(minImag, w);
    else { minReal = min(minReal, w); maxReal = max(maxReal, w); }
  }
  for (const Other& o : p_cmp)
    for (int i = 0; i < (int)o.spec->p_freq.size(); i++) {
      if (!o.spec->isVibration(i)) continue;
      const double w = o.spec->wavenumber(i);
      any = true;
      if (o.spec->isImaginary(i)) minImag = min(minImag, w);
      else { minReal = min(minReal, w); maxReal = max(maxReal, w); }
    }
  if (nmr()) {
    const double pad = max(0.5, 4.0 * p_fwhm);
    *lo = any ? minReal - pad : 0;
    *hi = any ? maxReal + pad : 10;
    return;
  }
  if (electronic()) { electronicRange(minReal, maxReal, any, lo, hi); return; }
  if (!any || maxReal < 0) { *lo = 0; *hi = 4000; return; }
  //  The margin grows with the range: 100 cm-1 is a few pixels in the
  //  docked panel, and a band at the edge looked cut off.
  const double pad = max(max(100.0, 4.0 * p_fwhm), 0.1 * (maxReal - minReal));
  //  The whole usual IR range (0 to 3400 at least), so a diatomic is not
  //  blown up to a narrow window around its one band.
  double h = max(3400.0, std::ceil((maxReal + pad) / 100.0) * 100.0);
  double l = 0;
  if (minImag < 0) l = std::floor((minImag - pad) / 100.0) * 100.0;
  *lo = l;
  *hi = h;
}

//  A calculation's name as a column heading: nothing that splits a field.
static string headingOf(const string& name, const char *fallback)
{
  string t;
  for (size_t i = 0; i < name.size(); i++)
    t += (name[i] == ',' || name[i] == '"' || name[i] == '\n') ? '_' : name[i];
  return t.empty() ? string(fallback) : t;
}

string vibSpectrumCsv(const VibSpectrum& s, VibKind kind,
                      const SpectrumCsvInfo& info,
                      double lo, double hi, double step)
{
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out.precision(8);
  const bool curve = s.fwhm() > 0 && step > 0 && hi > lo;
  vector<int> others;
  for (int k = 0; k < s.compareCount(); k++)
    if (s.hasCompare(kind, k)) others.push_back(k);
  const string nameA = headingOf(info.calculation, "first");
  auto nameOf = [&s](int k) { return headingOf(s.compareLabel(k), "second"); };

  out << "# ECCE vibrational spectrum\n";
  out << "# calculation: " << info.calculation << "\n";
  out << "# code: " << info.code << "\n";
  out << "# spectrum: " << s.kindName(kind) << "\n";
  out << "# intensity unit: " << s.unitLabel(kind) << "\n";
  out << "# frequency scaling factor: " << s.scale() << "\n";
  out << "# broadening: "
      << (curve ? (s.lineShape() == LINE_LORENTZIAN ? "Lorentzian" : "Gaussian")
                : "none")
      << ", FWHM " << s.fwhm() << " cm-1\n";
  for (int k : others) {
    out << "# compared with: " << s.compareLabel(k);
    if (!s.compareCode(k).empty()) out << " (" << s.compareCode(k) << ")";
    out << ", same scaling factor and broadening\n";
  }
  out << "# wavenumbers are scaled; the curve is intensity per cm-1\n";
  out << "# sticks\n";
  out << "mode,frequency_cm-1";
  if (s.has(VIB_IR)) out << ",ir_intensity";
  if (s.has(VIB_RAMAN)) out << ",raman_activity";
  if (s.has(VIB_CD)) out << ",vcd_rotatory_strength";
  out << ",symmetry\n";

  const vector<VibStick> ir = s.has(VIB_IR) ? s.sticks(VIB_IR) : vector<VibStick>();
  const vector<VibStick> ra = s.has(VIB_RAMAN) ? s.sticks(VIB_RAMAN) : vector<VibStick>();
  const vector<VibStick> cd = s.has(VIB_CD) ? s.sticks(VIB_CD) : vector<VibStick>();
  const vector<VibStick>& base = !s.has(kind) || kind == VIB_IR ? ir
                               : kind == VIB_CD ? cd : ra;
  for (size_t i = 0; i < base.size(); i++) {
    out << base[i].mode + 1 << "," << base[i].wavenumber;
    if (s.has(VIB_IR))
      for (size_t j = 0; j < ir.size(); j++)
        if (ir[j].mode == base[i].mode) out << "," << ir[j].intensity;
    if (s.has(VIB_RAMAN))
      for (size_t j = 0; j < ra.size(); j++)
        if (ra[j].mode == base[i].mode) out << "," << ra[j].intensity;
    if (s.has(VIB_CD))
      for (size_t j = 0; j < cd.size(); j++)
        if (cd[j].mode == base[i].mode) out << "," << cd[j].intensity;
    out << "," << base[i].irrep << "\n";
  }

  for (int k : others) {
    out << "\n# sticks of " << s.compareLabel(k) << "\n";
    out << "mode,frequency_cm-1,intensity,symmetry\n";
    const vector<VibStick> cs = s.compareSticks(kind, k);
    for (size_t i = 0; i < cs.size(); i++)
      out << cs[i].mode + 1 << "," << cs[i].wavenumber << ","
          << cs[i].intensity << "," << cs[i].irrep << "\n";
  }

  if (s.hasExperimental())
    out << "\n# experimental: " << s.experimentalLabel()
        << ", absorbance scaled so its largest value in the range equals the "
           "computed maximum; the frequency scaling factor does not apply to it\n";
  if (curve) {
    out << "\n# broadened curve, " << step << " cm-1 grid from " << lo
        << " to " << hi << "\n";
    const bool diff = !others.empty() && s.difference();
    const bool exp = s.hasExperimental();
    out << "wavenumber_cm-1,intensity";
    if (!others.empty()) out << "_" << nameA;
    for (int k : others) out << ",intensity_" << nameOf(k);
    if (diff) out << ",difference_" << nameOf(s.differenceIndex(kind)) << "_minus_" << nameA;
    if (exp) out << ",experimental";
    out << "\n";
    const double factor = exp ? s.experimentalFactor(kind, lo, hi) : 0.0;
    const long n = (long)std::floor((hi - lo) / step + 1e-9);
    for (long i = 0; i <= n; i++) {
      const double x = lo + i * step;
      out << x << "," << s.envelope(kind, x);
      for (int k : others) out << "," << s.compareEnvelope(kind, x, k);
      if (diff) out << "," << s.differenceEnvelope(kind, x);
      if (exp) {
        const double v = s.experimentalValue(x, factor);
        out << ",";
        if (v == v) out << v;
      }
      out << "\n";
    }
  }
  return out.str();
}


string vibSpectrumJcamp(const VibSpectrum& s, VibKind kind,
                        const SpectrumCsvInfo& info,
                        double lo, double hi, double step)
{
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out.precision(8);
  if (!s.has(kind)) kind = s.firstKind();
  const bool curve = s.fwhm() > 0 && step > 0 && hi > lo;
  const char *type = kind == VIB_IR ? "INFRARED" : kind == VIB_CD ? "VCD" : "RAMAN";
  const vector<VibStick> sticks = s.sticks(kind);
  const string title = info.calculation.empty() ? string("ECCE calculation")
                                                : info.calculation;
  const string origin = "ECCE" + (info.code.empty() ? string() : ", " + info.code);
  const long n = curve ? (long)std::floor((hi - lo) / step + 1e-9) + 1 : 0;

  auto common = [&](const char *datatype) {
    out << "##JCAMP-DX=4.24\n##DATA TYPE=" << datatype << "\n##ORIGIN=" << origin
        << "\n##OWNER=calculated\n";
  };
  const bool link = curve;
  if (link) {
    out << "##TITLE=" << title << " (calculated " << type << ")\n";
    out << "##JCAMP-DX=4.24\n##DATA TYPE=LINK\n##BLOCKS=2\n##ORIGIN=" << origin
        << "\n##OWNER=calculated\n";
    out << "##TITLE=" << title << ", broadened curve\n";
    common((string(type) + " SPECTRUM").c_str());
    out << "##STATE=calculated\n##XUNITS=1/CM\n##YUNITS=ARBITRARY UNITS\n";
    out << "##$INTENSITY UNIT=" << s.unitLabel(kind) << ", per cm-1\n";
    out << "##$BROADENING=" << (s.lineShape() == LINE_LORENTZIAN ? "Lorentzian" : "Gaussian")
        << ", FWHM " << s.fwhm() << " cm-1\n";
    out << "##$FREQUENCY SCALING FACTOR=" << s.scale() << "\n";
    out << "##XFACTOR=1\n##YFACTOR=1\n";
    out << "##FIRSTX=" << lo << "\n##LASTX=" << lo + (n - 1) * step
        << "\n##DELTAX=" << step << "\n##NPOINTS=" << n << "\n";
    out << "##FIRSTY=" << s.envelope(kind, lo) << "\n";
    out << "##XYDATA=(X++(Y..Y))\n";
    for (long i = 0; i < n; i += 5) {
      out << lo + i * step;
      for (long j = i; j < n && j < i + 5; j++)
        out << " " << s.envelope(kind, lo + j * step);
      out << "\n";
    }
    out << "##END=\n";
  }
  out << "##TITLE=" << title << ", sticks\n";
  common((string(type) + " PEAK TABLE").c_str());
  out << "##XUNITS=1/CM\n##YUNITS=ARBITRARY UNITS\n";
  out << "##$INTENSITY UNIT=" << s.unitLabel(kind) << "\n";
  out << "##$FREQUENCY SCALING FACTOR=" << s.scale() << "\n";
  out << "##XFACTOR=1\n##YFACTOR=1\n##NPOINTS=" << sticks.size() << "\n";
  out << "##PEAK TABLE=(XY..XY)\n";
  for (size_t i = 0; i < sticks.size(); i++)
    out << sticks[i].wavenumber << ", " << sticks[i].intensity << " $$ mode "
        << sticks[i].mode + 1 << "\n";
  out << "##END=\n";
  if (link) out << "##END=\n";
  return out.str();
}


// ---- units and wording for the electronic spectrum (#383) ------------------

double VibSpectrum::toEv(double x) const
{
  if (p_x != X_NM) return x;
  return x > 1e-9 ? evNm() / x : 1e9;
}

double VibSpectrum::fromEv(double ev) const
{
  if (p_x != X_NM) return ev;
  return ev > 1e-9 ? evNm() / ev : 1e9;
}

string VibSpectrum::positionUnit() const
{
  if (nmr()) return "ppm";
  if (p_x == X_EV) return "eV";
  if (p_x == X_NM) return "nm";
  return "cm\xE2\x81\xBB\xC2\xB9";
}

string VibSpectrum::xTitle() const
{
  if (nmr()) return "Chemical shift (ppm)";
  if (p_x == X_EV) return "Excitation energy (eV)";
  if (p_x == X_NM) return "Wavelength (nm)";
  string t = "Wavenumber (" + positionUnit();
  if (std::fabs(p_scale - 1.0) > 1e-9) {
    char b[48];
    snprintf(b, sizeof b, ", scaled by %g", p_scale);
    t += b;
  }
  return t + ")";
}

string VibSpectrum::envelopeTitle(VibKind kind) const
{
  if (nmr()) return "Envelope (nuclei per ppm)";
  if (kind == VIB_CD)
    return kindName(kind) + " envelope (" + unitLabel(kind) +
           (electronic() ? " per eV)" : " per cm\xE2\x81\xBB\xC2\xB9)");
  if (electronic())
    return string("Absorption envelope (") +
           (p_relative[kind] ? "relative" : "f") + " per eV)";
  const string name = kind == VIB_IR ? "IR" : "Raman";
  return name + " envelope (" + (p_relative[kind] ? string("relative")
                                                  : unitLabel(kind)) +
         " per cm\xE2\x81\xBB\xC2\xB9)";
}

string VibSpectrum::itemWord() const { return nmr() ? "Group" : electronic() ? "State" : "Mode"; }

string VibSpectrum::positionText(const VibStick& stick) const
{
  char b[96];
  if (nmr()) {
    snprintf(b, sizeof b, "%.4f ppm", stick.wavenumber);
  } else if (electronic()) {
    const double ev = toEv(stick.wavenumber);
    snprintf(b, sizeof b, "%.3f eV (%.1f nm)", ev, evNm() / ev);
  } else {
    snprintf(b, sizeof b, "%.1f cm\xE2\x81\xBB\xC2\xB9", stick.wavenumber);
  }
  return b;
}

string VibSpectrum::intensityName(VibKind kind) const
{
  if (nmr()) return "Count  ";
  if (kind == VIB_CD) return "R  ";
  if (electronic()) return "f  ";
  return kind == VIB_IR ? "IR  " : "Raman  ";
}

string VibSpectrum::kindName(VibKind kind) const
{
  if (kind == VIB_CD) return electronic() ? "ECD" : "VCD";
  if (electronic()) return "UV-vis";
  return kind == VIB_IR ? "IR" : "Raman";
}

string VibSpectrum::emptyMessage() const
{
  if (nmr()) return "Enter a reference shielding to show chemical shifts.";
  return electronic() ? "No excited state has a nonzero oscillator strength."
                      : "No infrared or Raman intensities to draw: the wavenumbers are in the Table.";
}
