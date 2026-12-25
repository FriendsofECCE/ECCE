#include "util/Wham.H"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <random>

namespace Wham {
namespace {

typedef std::vector<double> Vec;
const double kNan = std::numeric_limits<double>::quiet_NaN();
const double kPi = 3.14159265358979323846;

double mean(const Vec& v)
{
  double s = 0;
  for (double x : v) s += x;
  return v.empty() ? kNan : s / v.size();
}

double variance(const Vec& v, double m)
{
  double s = 0;
  for (double x : v) s += (x - m) * (x - m);
  return v.empty() ? kNan : s / v.size();
}

//  In place, radix 2; n is a power of two.
void fft(std::vector<std::complex<double> >& a)
{
  const size_t n = a.size();
  for (size_t i = 1, j = 0; i < n; ++i) {
    size_t bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) std::swap(a[i], a[j]);
  }
  std::vector<std::complex<double> > w(n / 2);
  for (size_t i = 0; i < n / 2; ++i) w[i] = std::polar(1.0, -2 * kPi * i / n);
  for (size_t len = 2; len <= n; len <<= 1) {
    const size_t half = len / 2, step = n / len;
    for (size_t i = 0; i < n; i += len)
      for (size_t j = 0; j < half; ++j) {
        const std::complex<double> u = a[i + j], z = w[j * step], b = a[i + j + half];
        const std::complex<double> v(b.real() * z.real() - b.imag() * z.imag(),
                                     b.real() * z.imag() + b.imag() * z.real());
        a[i + j] = u + v;
        a[i + j + half] = u - v;
      }
  }
}

//  The pairs of samples both files have, by time in fs.
void common(const Series& x, const Series& f, Vec& a, Vec& b)
{
  bool same = x.t.size() == f.t.size();
  for (size_t i = 0; same && i < x.t.size(); ++i)
    same = std::fabs(x.t[i] - f.t[i]) <= 1e-3 + 1e-5 * std::fabs(f.t[i]);
  if (same) {
    a = x.v;
    b = f.v;
    return;
  }
  typedef std::vector<std::pair<long long, size_t> > Index;
  Index p, q;
  for (size_t i = 0; i < x.t.size(); ++i) p.push_back({std::llround(x.t[i] * 1000), i});
  for (size_t i = 0; i < f.t.size(); ++i) q.push_back({std::llround(f.t[i] * 1000), i});
  std::sort(p.begin(), p.end());
  std::sort(q.begin(), q.end());
  size_t i = 0, j = 0;
  while (i < p.size() && j < q.size()) {
    if (p[i].first < q[j].first) ++i;
    else if (q[j].first < p[i].first) ++j;
    else {
      a.push_back(x.v[p[i].second]);
      b.push_back(f.v[q[j].second]);
      const long long t = p[i].first;
      while (i < p.size() && p[i].first == t) ++i;
      while (j < q.size() && q[j].first == t) ++j;
    }
  }
}

//  The force is k (centre - x), so the run's own numbers give both.  The
//  settings may leave the centre to grompp or be edited after the run.
Window::State spring(const Series& x, const Series& f, const Settings& s, double& k, double& centre)
{
  if (!x.v.empty() && !f.v.empty()) {
    Vec a, b;
    common(x, f, a, b);
    if (a.size() > 2) {
      const double ma = mean(a), mb = mean(b), va = variance(a, ma), vb = variance(b, mb);
      if (va > 0 && vb > 0) {
        double cov = 0, rest = 0;
        for (size_t i = 0; i < a.size(); ++i) cov += (a[i] - ma) * (b[i] - mb);
        const double slope = cov / a.size() / va;
        for (size_t i = 0; i < a.size(); ++i) {
          const double r = b[i] - mb - slope * (a[i] - ma);
          rest += r * r;
        }
        if (slope < 0 && std::sqrt(rest / a.size()) < 0.02 * std::sqrt(vb)) {
          k = -slope;
          centre = ma - mb / slope;
          return Window::OK;
        }
      }
    }
  }
  if (std::isfinite(s.rate) && s.rate != 0) return Window::MOVES;
  if (std::isfinite(s.k) && s.k != 0 && std::isfinite(s.centre) && !s.startFromGrompp) {
    k = s.k;
    centre = s.centre;
    return Window::OK;
  }
  return !x.v.empty() && !f.v.empty() ? Window::NOSPRING_FORCES : Window::NOSPRING_NODISTANCE;
}

//  Solves A x = b for a symmetric A (n x n, row by row) that may be singular:
//  windows without common data leave directions free, and those stay at 0.
Vec solveSymmetric(const Vec& a, const Vec& b)
{
  const size_t n = b.size();
  double top = 0;
  for (size_t i = 0; i < n; ++i) top = std::max(top, a[i * n + i]);
  Vec l(a), x(b);
  bool good = top > 0;
  for (size_t j = 0; good && j < n; ++j) {
    double d = l[j * n + j];
    for (size_t k = 0; k < j; ++k) d -= l[j * n + k] * l[j * n + k];
    if (!(d > 1e-9 * top)) {
      good = false;
      break;
    }
    d = l[j * n + j] = std::sqrt(d);
    for (size_t i = j + 1; i < n; ++i) {
      double s = l[i * n + j];
      for (size_t k = 0; k < j; ++k) s -= l[i * n + k] * l[j * n + k];
      l[i * n + j] = s / d;
    }
  }
  if (good) {
    for (size_t i = 0; i < n; ++i) {
      for (size_t k = 0; k < i; ++k) x[i] -= l[i * n + k] * x[k];
      x[i] /= l[i * n + i];
    }
    for (size_t i = n; i-- > 0;) {
      for (size_t k = i + 1; k < n; ++k) x[i] -= l[k * n + i] * x[k];
      x[i] /= l[i * n + i];
    }
    return x;
  }
  //  Jacobi rotations: eigenvalues on the diagonal of m, vectors in the rows of v
  Vec m(a), v(n * n, 0.0);
  for (size_t i = 0; i < n; ++i) v[i * n + i] = 1;
  for (int sweep = 0; sweep < 60; ++sweep) {
    double off = 0, all = 0;
    for (size_t i = 0; i < n; ++i)
      for (size_t j = 0; j < n; ++j) {
        all += m[i * n + j] * m[i * n + j];
        if (i != j) off += m[i * n + j] * m[i * n + j];
      }
    if (off <= 1e-34 * all) break;
    for (size_t p = 0; p < n; ++p)
      for (size_t q = p + 1; q < n; ++q) {
        const double g = m[p * n + q];
        if (g == 0) continue;
        const double h = 0.5 * (m[q * n + q] - m[p * n + p]) / g;
        const double t = (h >= 0 ? 1 : -1) / (std::fabs(h) + std::sqrt(h * h + 1));
        const double c = 1 / std::sqrt(t * t + 1), s = t * c;
        for (size_t i = 0; i < n; ++i) {
          const double y = m[i * n + p], z = m[i * n + q];
          m[i * n + p] = c * y - s * z;
          m[i * n + q] = s * y + c * z;
        }
        for (size_t i = 0; i < n; ++i) {
          const double y = m[p * n + i], z = m[q * n + i];
          m[p * n + i] = c * y - s * z;
          m[q * n + i] = s * y + c * z;
        }
        for (size_t i = 0; i < n; ++i) {
          const double y = v[p * n + i], z = v[q * n + i];
          v[p * n + i] = c * y - s * z;
          v[q * n + i] = s * y + c * z;
        }
      }
  }
  double most = 0;
  for (size_t i = 0; i < n; ++i) most = std::max(most, std::fabs(m[i * n + i]));
  std::fill(x.begin(), x.end(), 0.0);
  for (size_t p = 0; p < n; ++p) {
    if (std::fabs(m[p * n + p]) <= 1e-14 * most) continue;
    double s = 0;
    for (size_t i = 0; i < n; ++i) s += v[p * n + i] * b[i];
    s /= m[p * n + p];
    for (size_t i = 0; i < n; ++i) x[i] += s * v[p * n + i];
  }
  return x;
}

//  The WHAM equations by Newton's method on their convex function: repeated
//  substitution slows down with the number of windows and stops too early.
//  f: windows' free energies (start and result); out: -ln P per bin.
double newton(const std::vector<Vec>& counts, const std::vector<Vec>& bias, Vec& f, Vec& out)
{
  const size_t nw = counts.size(), bins = counts[0].size();
  std::vector<size_t> has;
  Vec c, n(nw, 0.0), logn(nw);
  for (size_t b = 0; b < bins; ++b) {
    double s = 0;
    for (size_t w = 0; w < nw; ++w) {
      s += counts[w][b];
      n[w] += counts[w][b];
    }
    if (s > 0) {
      has.push_back(b);
      c.push_back(s);
    }
  }
  for (size_t w = 0; w < nw; ++w) logn[w] = std::log(n[w]);
  const size_t nb = has.size();
  Vec u(nw * nb), e(nw * nb), ls(nb);
  for (size_t w = 0; w < nw; ++w)
    for (size_t b = 0; b < nb; ++b) u[w * nb + b] = bias[w][has[b]];

  auto value = [&](const Vec& g) {
    std::fill(ls.begin(), ls.end(), -std::numeric_limits<double>::infinity());
    for (size_t w = 0; w < nw; ++w)
      for (size_t b = 0; b < nb; ++b) {
        e[w * nb + b] = g[w] - u[w * nb + b] + logn[w];
        ls[b] = std::max(ls[b], e[w * nb + b]);
      }
    double s = 0;
    for (size_t b = 0; b < nb; ++b) {
      double sum = 0;
      for (size_t w = 0; w < nw; ++w) {
        const double d = e[w * nb + b] - ls[b];
        if (d > -745) sum += std::exp(d);
      }
      ls[b] += std::log(sum);
      s += c[b] * ls[b];
    }
    for (size_t w = 0; w < nw; ++w) s -= n[w] * g[w];
    return s;
  };

  double now = value(f), change = std::numeric_limits<double>::infinity();
  Vec p(nw * nb), g(nw);
  for (int round = 0; round < 200; ++round) {
    for (size_t w = 0; w < nw; ++w)
      for (size_t b = 0; b < nb; ++b) {
        const double d = e[w * nb + b] - ls[b];
        p[w * nb + b] = d > -745 ? std::exp(d) : 0.0;
      }
    const size_t m = nw - 1;
    Vec hess(m * m), rhs(m);
    for (size_t i = 0; i < m; ++i) {
      const double* pi = &p[(i + 1) * nb];
      double sum = 0;
      for (size_t b = 0; b < nb; ++b) sum += pi[b] * c[b];
      rhs[i] = n[i + 1] - sum;
      for (size_t j = 0; j <= i; ++j) {
        const double* pj = &p[(j + 1) * nb];
        double s = 0;
        for (size_t b = 0; b < nb; ++b) s += pi[b] * c[b] * pj[b];
        hess[i * m + j] = hess[j * m + i] = (i == j ? sum : 0.0) - s;
      }
    }
    const Vec step = solveSymmetric(hess, rhs);
    change = 0;
    for (double s : step) change = std::max(change, std::fabs(s));
    //  far from the solution a full step can overshoot
    double size = std::min(1.0, 5.0 / std::max(change, 1e-300)), next;
    for (;;) {
      g[0] = f[0];
      for (size_t i = 0; i < m; ++i) g[i + 1] = f[i + 1] + size * step[i];
      next = value(g);
      if (next <= now + 1e-9 * std::fabs(now) || size < 1e-6) break;
      size *= 0.5;
    }
    f = g;
    now = next;
    if (change < 1e-6) break;
  }
  out.assign(bins, kNan);
  for (size_t b = 0; b < nb; ++b) out[has[b]] = ls[b] - std::log(c[b]);
  return change;
}

//  The windows' free energies from the mean force of each spring.
Vec firstGuess(const std::vector<Window>& w, double kT)
{
  Vec m, push, f(w.size());
  std::vector<size_t> order;
  for (size_t i = 0; i < w.size(); ++i) {
    m.push_back(mean(w[i].x));
    push.push_back(w[i].k * (w[i].centre - m[i]));
    order.push_back(i);
  }
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return m[a] < m[b]; });
  double a = 0;
  for (size_t n = 0; n < order.size(); ++n) {
    const size_t i = order[n];
    if (n) {
      const size_t h = order[n - 1];
      a += 0.5 * (push[h] + push[i]) * (m[i] - m[h]);
    }
    f[i] = (a + 0.5 * push[i] * push[i] / w[i].k) / kT;
  }
  const double zero = f[0];
  for (double& v : f) v -= zero;
  return f;
}

}

Settings::Settings() : k(kNan), centre(kNan), rate(kNan), startFromGrompp(false) {}

bool readTable(const std::string& text, Series& out)
{
  out.t.clear();
  out.v.clear();
  size_t columns = 0;
  bool cut = false;                 // the row before had another length
  const char* p = text.c_str();
  const char* end = p + text.size();
  while (p < end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r')) ++p;
    if (p < end && *p == '\n') {
      ++p;
      continue;
    }
    if (p >= end) break;
    if (*p == '@' || *p == '#' || *p == '&') {
      while (p < end && *p != '\n') ++p;
      continue;
    }
    if (cut) return false;
    size_t n = 0;
    double first[2] = {0, 0};
    bool number = true;
    while (p < end && *p != '\n') {
      char* after = 0;
      const double v = std::strtod(p, &after);
      if (after == p || !(after >= end || *after == ' ' || *after == '\t' || *after == '\r' || *after == '\n')) {
        number = false;
        while (p < end && !(*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
      } else {
        p = after;
      }
      if (n < 2) first[n] = v;
      ++n;
      while (p < end && (*p == ' ' || *p == '\t' || *p == '\r')) ++p;
    }
    if (!columns) columns = n;
    if (n != columns) {
      cut = true;                   // allowed only for the last row
      continue;
    }
    if (!number) return false;
    if (columns >= 2 && std::isfinite(first[0]) && std::isfinite(first[1])) {
      out.t.push_back(first[0]);
      out.v.push_back(first[1]);
    }
  }
  return true;
}

Drift drift(const Series& s, double begin)
{
  Drift d;
  if (s.t.empty()) return d;
  Vec t, x;
  for (size_t i = 0; i < s.t.size(); ++i)
    if (s.t[i] - s.t[0] >= begin - 1e-6) {
      t.push_back(s.t[i] - s.t[0]);
      x.push_back(s.v[i]);
    }
  if (t.size() < 4) return d;
  const double half = 0.5 * (t.front() + t.back());
  Vec early, late;
  for (size_t i = 0; i < t.size(); ++i) (t[i] >= half ? late : early).push_back(x[i]);
  if (early.empty() || late.empty()) return d;
  d.known = true;
  d.mean = mean(x);
  d.spread = std::sqrt(variance(x, d.mean));
  d.shift = mean(late) - mean(early);
  d.time = t.back() - t.front();
  return d;
}

Window window(const Series& x, const Series& f, const Settings& s, double begin)
{
  Window w;
  if (x.v.empty() && f.v.empty()) {
    w.state = Window::NODATA;
    return w;
  }
  w.state = spring(x, f, s, w.k, w.centre);
  if (!x.v.empty()) w.drift = drift(x, begin);
  if (w.state != Window::OK) return w;
  const Series& from = x.v.empty() ? f : x;
  for (size_t i = 0; i < from.t.size(); ++i)
    if (from.t[i] - from.t[0] >= begin - 1e-6)
      w.x.push_back(x.v.empty() ? w.centre - from.v[i] / w.k : from.v[i]);
  w.length = from.t.back() - from.t[0];
  if (w.x.size() < 2) {
    w.state = Window::TOOSHORT;
    return w;
  }
  w.dt = w.length / std::max<size_t>(1, from.t.size() - 1);
  return w;
}

double correlationTime(const Vec& x, double dt)
{
  const double m = mean(x);
  size_t size = 1;
  while (size < 2 * x.size()) size <<= 1;
  std::vector<std::complex<double> > a(size);
  bool moves = false;
  for (size_t i = 0; i < x.size(); ++i) {
    a[i] = x[i] - m;
    moves = moves || x[i] != m;
  }
  if (!moves) return dt;
  fft(a);
  for (std::complex<double>& z : a) z = std::norm(z);
  fft(a);                           // even and real: forward is as good as back
  const double c0 = a[0].real();
  double tau = 0.5, most = -std::numeric_limits<double>::infinity();
  for (size_t i = 1; i < x.size(); ++i) {
    tau += a[i].real() / c0;
    most = std::max(most, tau);
    if (i >= 5 * tau) return dt * std::max(0.5, tau);
  }
  return dt * std::max(0.5, most);
}

bool solve(std::vector<Window>& windows, const Options& o, Result& r)
{
  r = Result();
  r.lo = std::numeric_limits<double>::infinity();
  r.hi = -r.lo;
  size_t fewest = std::numeric_limits<size_t>::max();
  for (const Window& w : windows) {
    for (double x : w.x) {
      r.lo = std::min(r.lo, x);
      r.hi = std::max(r.hi, x);
    }
    fewest = std::min(fewest, w.x.size());
  }
  if (!(r.hi > r.lo)) return false;
  const int bins = o.bins;
  const double width = (r.hi - r.lo) / bins;
  for (int b = 0; b < bins; ++b)
    r.mid.push_back(0.5 * ((r.lo + b * width) + (b + 1 < bins ? r.lo + (b + 1) * width : r.hi)));
  std::vector<Vec> bias;
  for (Window& w : windows) {
    Vec c(bins, 0.0), u(bins);
    w.bin.clear();
    for (double x : w.x) {
      w.bin.push_back(std::min(static_cast<int>((x - r.lo) / (r.hi - r.lo) * bins), bins - 1));
      c[w.bin.back()] += 1;
    }
    for (int b = 0; b < bins; ++b) u[b] = 0.5 * w.k * (r.mid[b] - w.centre) * (r.mid[b] - w.centre) / o.kT;
    r.counts.push_back(c);
    bias.push_back(u);
  }
  r.f = firstGuess(windows, o.kT);
  r.change = newton(r.counts, bias, r.f, r.pmf);

  for (Window& w : windows) {
    w.tau = correlationTime(w.x, w.dt);
    const double most = std::floor(w.x.size() * w.dt / (o.blockTaus * w.tau));
    w.isShort = most < o.minBlocks;
    w.blocks = static_cast<int>(std::min<double>(std::max<double>(most, o.minBlocks), o.maxBlocks));
  }
  if (fewest < 2 * static_cast<size_t>(o.minBlocks)) return true;

  //  Runs put together again from randomly drawn blocks.  The standard fixes
  //  the numbers of mt19937_64 but not those of its distributions, so the
  //  block is taken from the number itself: the same draw on every system.
  std::mt19937_64 rng(o.seed);
  std::vector<std::vector<Vec> > blocks;
  for (const Window& w : windows) {
    std::vector<Vec> b(w.blocks, Vec(bins, 0.0));
    for (size_t i = 0; i < w.bin.size(); ++i) b[i * w.blocks / w.bin.size()][w.bin[i]] += 1;
    blocks.push_back(b);
  }
  for (int n = 0; n < o.bootstraps; ++n) {
    std::vector<Vec> c;
    for (const std::vector<Vec>& b : blocks) {
      //  nb - 1 of nb blocks, scaled up: an unbiased spread also for few blocks
      const size_t nb = b.size();
      Vec sum(bins, 0.0);
      for (size_t i = 1; i < nb; ++i) {
        const Vec& one = b[static_cast<size_t>(((rng() >> 32) * static_cast<std::uint64_t>(nb)) >> 32)];
        for (int k = 0; k < bins; ++k) sum[k] += one[k];
      }
      for (double& v : sum) v *= nb / (nb - 1.0);
      c.push_back(sum);
    }
    Vec f(r.f), pmf;
    newton(c, bias, f, pmf);
    r.replicas.push_back(pmf);
  }
  return true;
}

}
