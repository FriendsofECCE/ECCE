#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "util/MdViscosity.H"

namespace {
typedef std::vector<double> Series;
typedef std::vector<std::complex<double> > Waves;

const int BLOCKS = 5;

void fft(Waves& a)
{
   const size_t n = a.size();
   for (size_t i = 1, j = 0; i < n; i++) {
      size_t bit = n >> 1;
      for (; j & bit; bit >>= 1) j ^= bit;
      j ^= bit;
      if (i < j) std::swap(a[i], a[j]);
   }
   for (size_t len = 2; len <= n; len <<= 1) {
      const double angle = -2 * M_PI / len;
      std::vector<std::complex<double> > w(len / 2);
      for (size_t k = 0; k < len / 2; k++) w[k] = std::polar(1.0, angle * k);
      for (size_t i = 0; i < n; i += len)
         for (size_t k = 0; k < len / 2; k++) {
            const std::complex<double> u = a[i + k], v = a[i + k + len / 2] * w[k];
            a[i + k] = u + v;
            a[i + k + len / 2] = u - v;
         }
   }
}

/** Mean of c(t0) c(t0 + lag) over the components, up to half the length. */
Series autocorrelation(const std::vector<Series>& c, int first, int n)
{
   size_t size = 1;
   while (size < (size_t)(2 * n)) size <<= 1;
   Waves power(size);
   for (const Series& q : c) {
      Waves a(size);
      for (int i = 0; i < n; i++) a[i] = q[first + i];
      fft(a);
      for (size_t i = 0; i < size; i++) power[i] += std::norm(a[i]);
   }
   fft(power);
   Series out(n / 2 + 1);
   for (size_t i = 0; i < out.size(); i++)
      out[i] = power[i].real() / (double)size / (double)(n - i) / (double)c.size();
   return out;
}

Series integral(const Series& c, double dt)
{
   Series out(c.size(), 0);
   for (size_t i = 1; i < c.size(); i++) out[i] = out[i - 1] + 0.5 * dt * (c[i] + c[i - 1]);
   return out;
}

double meanOf(const Series& v, int a, int b)
{
   double s = 0;
   for (int i = a; i <= b; i++) s += v[i];
   return s / (b - a + 1);
}

/** Half the slope of the mean-square Helfand moment over the lags a to b. */
double einsteinSlope(const std::vector<Series>& c, int n, double dt, int a, int b)
{
   const int stride = std::max(1, (b - a) / 40);
   std::vector<double> x, y;
   std::vector<Series> g;
   for (const Series& q : c) g.push_back(integral(q, dt));
   for (int lag = a; lag <= b; lag += stride) {
      double s = 0;
      for (const Series& q : g)
         for (int i = 0; i + lag < n; i++) {
            const double d = q[i + lag] - q[i];
            s += d * d;
         }
      x.push_back(lag * dt);
      y.push_back(s / (n - lag) / (double)c.size());
   }
   const double mx = meanOf(x, 0, (int)x.size() - 1), my = meanOf(y, 0, (int)y.size() - 1);
   double xy = 0, xx = 0;
   for (size_t i = 0; i < x.size(); i++) {
      xy += (x[i] - mx) * (y[i] - my);
      xx += (x[i] - mx) * (x[i] - mx);
   }
   return xx > 0 ? 0.5 * xy / xx : 0;
}

/** Lines of time, volume, temperature and `width` values. */
bool readSeries(const std::string& path, const char *what, int width, FluctuationSeries& out, Series *values,
                std::string& error)
{
   std::ifstream in(path.c_str());
   if (!in) { error = "cannot read " + path; return false; }
   std::string line;
   const int all = 3 + width;
   while (std::getline(in, line)) {
      if (line == "reduced") { out.reduced = true; continue; }
      std::istringstream w(line);
      double v[9];
      int n = 0;
      while (n < all && w >> v[n]) n++;
      if (n == 0) continue;
      if (n < all) {
         error = "a line of " + path + " has fewer than " + std::to_string(all) + " numbers";
         return false;
      }
      for (int k = 0; k < all; k++)
         if (!std::isfinite(v[k])) { error = std::string("a ") + what + " in " + path + " is not a number"; return false; }
      out.time.push_back(v[0]);
      out.volume.push_back(v[1]);
      out.temperature.push_back(v[2]);
      for (int k = 0; k < width; k++) values[k].push_back(v[3 + k]);
   }
   return true;
}

/** What the messages call the quantity that fluctuates and the result. */
struct Words
{
   const char *one, *many, *result, *often, *often_reduced, *uneven;
};

/** The values between the two times: which, and their mean volume and temperature. */
bool chooseWindow(const FluctuationSeries& s, const ViscosityOptions& opt, const Words& word,
                  std::vector<size_t>& use, ViscosityResult& out, std::string& error)
{
   for (size_t i = 0; i < s.time.size(); i++)
      if (s.time[i] >= opt.from - 1e-6 && s.time[i] <= opt.to + 1e-6) use.push_back(i);
   //  A run also writes its last step, wherever that falls.
   if (use.size() > 3) {
      const size_t e = use.size() - 1;
      const double first = s.time[use[1]] - s.time[use[0]];
      if (s.time[use[e]] - s.time[use[e - 1]] < 0.99 * first) use.pop_back();
   }
   const int n = (int)use.size();
   if (n < 50) {
      error = std::string("the run has too few ") + word.many + " in this time for a " + word.result + " (" + std::to_string(n) + ", at least 50)";
      return false;
   }
   out.values = n;
   out.from = s.time[use[0]];
   out.to = s.time[use[n - 1]];
   const double dt = out.dt = (out.to - out.from) / (n - 1);
   for (int i = 1; i < n; i++)
      if (!(dt > 0) || std::fabs(s.time[use[i]] - s.time[use[i - 1]] - dt) >
          0.01 * dt + 1e-6 * std::fabs(s.time[use[i]])) {
         error = std::string("the ") + word.many + " are not at equal spacing in time, which the " + word.result + " needs";
         return false;
      }
   for (size_t i : use) {
      out.volume += s.volume[i] / n;
      out.temperature += s.temperature[i] / n;
   }
   if (!(out.volume > 0) || !(out.temperature > 0)) {
      error = std::string("the ") + word.result + " needs the volume and the temperature of the run";
      return false;
   }
   return true;
}

/** `factor` times the integral of the mean autocorrelation of the components. */
bool greenKubo(std::vector<Series>& c, double factor, const FluctuationSeries& s, const std::vector<size_t>& use,
               const ViscosityOptions& opt, const Words& word, ViscosityResult& out, std::string& error)
{
   const int n = (int)use.size();
   const double dt = out.dt;
   double v2 = 0;
   for (size_t i : use) v2 += (s.volume[i] - out.volume) * (s.volume[i] - out.volume) / n;
   //  A lasting stress would make the integral grow without end and hide the reason.
   bool uneven = false;
   for (Series& q : c) {
      double m[10], var = 0, square = 0;
      const double mean = meanOf(q, 0, n - 1);
      for (int j = 0; j < 10; j++) m[j] = meanOf(q, j * (n / 10), (j + 1) * (n / 10) - 1);
      for (double x : m) var += (x - mean) * (x - mean) / 90;
      for (double x : q) square += x * x / n;
      if (std::fabs(mean) > 6 * std::sqrt(var) && mean * mean > 1e-3 * square) {
         uneven = true;
         for (double& x : q) x -= mean;
      }
   }
   const Series acf = autocorrelation(c, 0, n);
   if (!(acf[0] > 0)) { error = std::string("the ") + word.many + " of this run do not change"; return false; }
   const Series run = integral(acf, dt);
   const int last = (int)acf.size() - 1;

   int a = 0, b = 0;
   if (opt.plateauFrom > 0 || opt.plateauTo > 0) {
      a = (int)std::lround(opt.plateauFrom / dt);
      b = (int)std::lround(opt.plateauTo / dt);
      if (a < 1 || b <= a || b > last) {
         error = "the plateau must start after 0, end later, and end before half the length of the run";
         return false;
      }
   } else {
      for (a = 2; a <= last && a * dt < 10 * run[a] / acf[0]; a++) {}
      b = 2 * a;
      if (b > last) {
         error = std::string("the run is too short: the ") + word.one + " is still correlated after a quarter of it. Make the run "
                 "at least 100 times longer than the time the integral needs to become level";
         return false;
      }
   }
   out.plateauFrom = a * dt;
   out.plateauTo = b * dt;
   const double level = meanOf(run, a, b);
   out.greenKubo = factor * level;
   out.decay = level / acf[0];
   out.einstein = factor * einsteinSlope(c, n, dt, a, b);

   const int len = n / BLOCKS;
   if (b <= len / 2) {
      double sum = 0, sum2 = 0;
      for (int k = 0; k < BLOCKS; k++) {
         const double e = factor * meanOf(integral(autocorrelation(c, k * len, len), dt), a, b);
         sum += e;
         sum2 += e * e;
      }
      out.error = std::sqrt(std::max(0.0, (sum2 - sum * sum / BLOCKS) / (BLOCKS - 1) / BLOCKS));
   }

   //  Enough of the curve to see the plateau and what follows, in at most 2000 points.
   const int shown = std::min(last, 2 * b), stride = std::max(1, shown / 2000);
   for (int i = 0; i <= shown; i += stride) {
      out.lag.push_back(i * dt);
      out.running.push_back(factor * run[i]);
      out.correlation.push_back(acf[i] / acf[0]);
   }

   char t[400];
   const std::string unit = s.reduced ? "" : " ps";
   if (acf[1] < 0.6 * acf[0]) {
      snprintf(t, sizeof t, "the %s are written too rarely: %.3g%s after one value the next has kept only "
               "%.0f %% of it, so the integral is not reliable; %s", word.many, dt, unit.c_str(),
               std::max(0.0, 100 * acf[1] / acf[0]), s.reduced ? word.often_reduced : word.often);
      out.warnings.push_back(t);
   }
   if (std::sqrt(v2) > 1e-5 * out.volume)
      out.warnings.push_back(std::string("the box changes its size in this run (constant pressure), which disturbs the ") + word.one +
                             " fluctuations; use a run at constant volume, at the density this one gives");
   if (uneven) out.warnings.push_back(word.uneven);
   if (out.error < 0)
      out.warnings.push_back("the run is too short for an error estimate; make it several times longer");
   else if (out.error > 0.2 * std::fabs(out.greenKubo)) {
      snprintf(t, sizeof t, "the run is short: the error is %.0f %% of the value; it halves when the run is four "
               "times longer", 100 * out.error / std::fabs(out.greenKubo));
      out.warnings.push_back(t);
   }
   const double drift = factor * (run[b] - run[a]);
   if (std::fabs(drift) > std::max(0.1 * std::fabs(out.greenKubo), 2 * std::max(0.0, out.error))) {
      snprintf(t, sizeof t, "the integral is not level between %.3g and %.3g%s (it changes by %.0f %%); look at "
               "the curve and choose the plateau yourself, or make the run longer", out.plateauFrom, out.plateauTo,
               unit.c_str(), 100 * std::fabs(drift / out.greenKubo));
      out.warnings.push_back(t);
   }
   if (std::fabs(out.einstein - out.greenKubo) > std::max(0.1 * std::fabs(out.greenKubo), 2 * std::max(0.0, out.error)))
      out.warnings.push_back(std::string("the two ways of calculating the ") + word.result +
                             " differ by more than the error; the run is too short");
   return true;
}
}

bool readPressureSeries(const std::string& path, PressureSeries& out, std::string& error)
{
   return readSeries(path, "pressure", 6, out, out.p, error);
}

bool readHeatFluxSeries(const std::string& path, HeatFluxSeries& out, std::string& error)
{
   return readSeries(path, "heat flux", 3, out, out.j, error);
}

bool shearViscosity(const PressureSeries& s, const ViscosityOptions& opt,
                    ViscosityResult& out, std::string& error)
{
   const Words word = { "pressure", "pressures", "viscosity", "write the energies every few fs",
                        "write the energies every 0.01 to 0.02 time units",
                        "the pressure is not the same in all directions on average: this is a solid, a "
                        "surface or a box under strain, and the value is not the viscosity of a liquid" };
   std::vector<size_t> use;
   if (!chooseWindow(s, opt, word, use, out, error)) return false;
   std::vector<Series> c(5);
   for (size_t i : use) {
      const double xx = s.p[0][i], yy = s.p[1][i], zz = s.p[2][i];
      for (int k = 0; k < 3; k++) c[k].push_back(s.p[3 + k][i]);
      c[3].push_back((xx - yy) / 2);
      c[4].push_back((2 * zz - xx - yy) / (2 * std::sqrt(3.0)));
   }
   //  bar^2 nm^3 ps / (k * 1 K) in mPa s.
   const double factor = (s.reduced ? 1 : 1e-26 / 1.380649e-23) * out.volume / out.temperature;
   return greenKubo(c, factor, s, use, opt, word, out, error);
}

bool thermalConductivity(const HeatFluxSeries& s, const ViscosityOptions& opt,
                         ViscosityResult& out, std::string& error)
{
   const Words word = { "heat flux", "heat fluxes", "thermal conductivity", "write the heat flux every 10 fs or so",
                        "write the heat flux every 0.01 to 0.02 time units",
                        "heat flows one way on average, so the run is not at equilibrium: the material as a whole "
                        "moves, or parts of it are still at different temperatures" };
   std::vector<size_t> use;
   if (!chooseWindow(s, opt, word, use, out, error)) return false;
   std::vector<Series> c(3);
   for (size_t i : use)
      for (int k = 0; k < 3; k++) c[k].push_back(s.j[k][i]);
   //  (kJ/mol nm/ps)^2 ps / (k * 1 K^2 nm^3) in W/(m K).
   const double flux = 1e3 / 6.02214076e23 * 1e3;
   const double factor = (s.reduced ? 1 : flux * flux * 1e-12 / (1.380649e-23 * 1e-27)) /
                         (out.volume * out.temperature * out.temperature);
   return greenKubo(c, factor, s, use, opt, word, out, error);
}
