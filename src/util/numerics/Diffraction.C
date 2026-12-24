#include "util/Diffraction.H"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <exception>
#include <functional>
#include <mutex>
#include <random>
#include <stdexcept>
#include <system_error>
#include <thread>

namespace Diffraction {

namespace {

const double kPi = 3.14159265358979323846;
const int    kLane = 8;         // numbers taken together, so that the compiler uses SIMD

double radians(double deg) { return deg * kPi / 180; }
double degrees(double rad) { return rad * 180 / kPi; }

//  f(0..n-1), shared among the processors.  Every index writes to places of
//  its own, so the answer does not depend on the number of threads.
void parallel(int n, const std::function<void(int)>& f)
{
  std::atomic<int> next(0);
  std::mutex lock;
  std::exception_ptr failed;
  auto work = [&]() {
    try {
      for (int i; (i = next++) < n;) f(i);
    } catch (...) {
      std::lock_guard<std::mutex> hold(lock);
      failed = std::current_exception();
      next = n;
    }
  };
  const int most = std::min<int>(n, std::max(1u, std::thread::hardware_concurrency()));
  std::vector<std::thread> threads;
  for (int i = 1; i < most; i++) {
    try {
      threads.push_back(std::thread(work));
    } catch (const std::system_error&) {
      break;                    // no more threads to be had: the others do it
    }
  }
  work();
  for (std::thread& t : threads) t.join();
  if (failed) std::rethrow_exception(failed);
}

int padded(int n) { return (n + kLane - 1) / kLane * kLane; }

double norm(const double* v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

//  Rows a*, b*, c* with a_i . b_j = delta_ij
void reciprocal(const double (&m)[3][3], double (&out)[3][3])
{
  double det = 0;
  for (int i = 0; i < 3; i++) {
    const double *u = m[(i + 1) % 3], *v = m[(i + 2) % 3];
    out[i][0] = u[1] * v[2] - u[2] * v[1];
    out[i][1] = u[2] * v[0] - u[0] * v[2];
    out[i][2] = u[0] * v[1] - u[1] * v[0];
    if (i == 0) det = m[0][0] * out[0][0] + m[0][1] * out[0][1] + m[0][2] * out[0][2];
  }
  if (det == 0) throw std::runtime_error("the cell has no volume");
  for (auto& row : out) for (double& v : row) v /= det;
}

//  sum over atoms, by powers of the three phase factors exp(2 pi i x): one
//  complex product per atom and reflection
class PhaseSum {
public:
  PhaseSum(const Crystal& c, const int (&most)[3], double bfactor) : c_(c), b_(bfactor)
  {
    const int n = static_cast<int>(c.kind.size());
    // atoms of one kind follow each other, each kind padded with nothing
    for (size_t k = 0; k < c.kinds.size(); k++) {
      start_.push_back(static_cast<int>(atom_.size()));
      for (int i = 0; i < n; i++) if (c.kind[i] == static_cast<int>(k)) atom_.push_back(i);
      atom_.resize(padded(static_cast<int>(atom_.size())), -1);
    }
    start_.push_back(static_cast<int>(atom_.size()));
    for (int a = 0; a < 3; a++) {
      most_[a] = most[a];
      re_[a].assign((2 * most[a] + 1) * atom_.size(), 0);
      im_[a].assign(re_[a].size(), 0);
      for (int h = -most[a]; h <= most[a]; h++) {
        for (size_t j = 0; j < atom_.size(); j++) {
          if (atom_[j] < 0) continue;
          const double t = h * c.frac[3 * atom_[j] + a], p = 2 * kPi * (t - std::floor(t));
          const double w = a == 0 ? c.occ[atom_[j]] : 1;
          const size_t at = (h + most[a]) * atom_.size() + j;
          re_[a][at] = w * std::cos(p);
          im_[a][at] = w * std::sin(p);
        }
      }
    }
  }

  //  occ exp(2 pi i (h x + k y)) of every atom, shared by all l
  struct Pair { Row re, im; };

  void pair(int h, int k, Pair& p) const
  {
    const size_t n = atom_.size();
    p.re.resize(n);
    p.im.resize(n);
    const double *r1 = &re_[0][(h + most_[0]) * n], *i1 = &im_[0][(h + most_[0]) * n];
    const double *r2 = &re_[1][(k + most_[1]) * n], *i2 = &im_[1][(k + most_[1]) * n];
    for (size_t j = 0; j < n; j++) {
      p.re[j] = r1[j] * r2[j] - i1[j] * i2[j];
      p.im[j] = r1[j] * i2[j] + i1[j] * r2[j];
    }
  }

  double square(const Pair& p, int l, double s) const
  {
    const size_t n = atom_.size();
    const double *r3 = &re_[2][(l + most_[2]) * n], *i3 = &im_[2][(l + most_[2]) * n];
    double re = 0, im = 0;
    for (size_t k = 0; k + 1 < start_.size(); k++) {
      double sr[kLane] = {0}, si[kLane] = {0};
      for (int j = start_[k]; j < start_[k + 1]; j += kLane) {
        for (int b = 0; b < kLane; b++) {
          sr[b] += p.re[j + b] * r3[j + b] - p.im[j + b] * i3[j + b];
          si[b] += p.re[j + b] * i3[j + b] + p.im[j + b] * r3[j + b];
        }
      }
      const double f = c_.kinds[k].at(s);
      for (int b = 0; b < kLane; b++) {
        re += f * sr[b];
        im += f * si[b];
      }
    }
    const double damp = std::exp(-b_ * s * s);
    return (re * re + im * im) * damp * damp;
  }

private:
  const Crystal& c_;
  double b_;
  int most_[3];
  std::vector<int> atom_, start_;
  Row re_[3], im_[3];
};

void check(const Atoms& a)
{
  for (int k : a.kind)
    if (k < 0 || k >= static_cast<int>(a.kinds.size())) throw std::runtime_error("an atom without a form factor");
}

void check(const Crystal& c)
{
  check(static_cast<const Atoms&>(c));
  if (c.frac.size() != 3 * c.kind.size() || c.occ.size() != c.kind.size())
    throw std::runtime_error("the atoms have not all a position and an occupancy");
}

//  sin(x) to rounding, for x up to 1e6.  Written out so that it runs on several numbers at a time.
inline void sines(const double* x, double* out)
{
  const double whole = 6755399441055744.0;      // 1.5 * 2^52: adding it rounds
  for (int b = 0; b < kLane; b++) {
    const double k = (x[b] * (1 / kPi) + whole) - whole;
    // pi in two parts, so that k * pi loses nothing
    const double r = (x[b] - k * 3.14159265346825122834) - k * 1.21542010130123844986e-10;
    const double t = r * r;
    double p = -1.0 / 121645100408832000.0;
    p = p * t + 1.0 / 355687428096000.0;
    p = p * t - 1.0 / 1307674368000.0;
    p = p * t + 1.0 / 6227020800.0;
    p = p * t - 1.0 / 39916800.0;
    p = p * t + 1.0 / 362880.0;
    p = p * t - 1.0 / 5040.0;
    p = p * t + 1.0 / 120.0;
    p = p * t - 1.0 / 6.0;
    p = p * t * r + r;
    const double half = 0.5 * k, even = (half + whole) - whole;
    const double odd = half - even;             // 0 or +-1/2
    out[b] = p * (1 - 8 * odd * odd);
  }
}

double percentile(Row v, double percent)
{
  const double at = percent / 100 * (v.size() - 1);
  const size_t lo = static_cast<size_t>(at);
  std::nth_element(v.begin(), v.begin() + lo, v.end());
  const double a = v[lo];
  if (lo + 1 >= v.size()) return a;
  const double b = *std::min_element(v.begin() + lo + 1, v.end());
  return a + (b - a) * (at - lo);
}

}

double FormFactor::at(double s) const
{
  double f = c;
  for (int i = 0; i < 4; i++) f += a[i] * std::exp(-b[i] * s * s);
  return f;
}

// ------------------------------------------------------------- reflections

Reflections reflections(const Crystal& c, const Sphere& w, double bfactor)
{
  check(c);
  if (!(w.gmax >= 0 && w.gmax < 1e4)) throw std::runtime_error("the sphere of reflections has no size");
  double rec[3][3];
  reciprocal(c.lattice, rec);
  int most[3];
  double boxes = 1;
  for (int a = 0; a < 3; a++) {
    const double m = std::floor(w.gmax * norm(c.lattice[a]));
    boxes *= 2 * m + 1;
    if (boxes > 2e9) throw std::runtime_error("too many reflections: a longer wavelength or smaller range helps");
    most[a] = static_cast<int>(m);
  }
  const PhaseSum sum(c, most, bfactor);
  std::vector<Reflections> part(2 * most[0] + 1);
  parallel(2 * most[0] + 1, [&](int ih) {
    Reflections& out = part[ih];
    PhaseSum::Pair pair;
    const int h = ih - most[0];
    for (int k = -most[1]; k <= most[1]; k++) {
      bool ready = false;
      for (int l = -most[2]; l <= most[2]; l++) {
        if (w.hasZone && w.zone[0] * h + w.zone[1] * k + w.zone[2] * l != w.offset) continue;
        double v[3];
        for (int x = 0; x < 3; x++) v[x] = h * rec[0][x] + k * rec[1][x] + l * rec[2][x];
        const double g = norm(v);
        if (g <= 1e-9 || g > w.gmax * (1 + 1e-12)) continue;
        if (w.hasLine && std::fabs(1 / g - w.d) > w.dtol) continue;
        if (!ready) sum.pair(h, k, pair);
        ready = true;
        const double hkl[3] = {double(h), double(k), double(l)};
        out.hkl.insert(out.hkl.end(), hkl, hkl + 3);
        out.g.push_back(g);
        out.f2.push_back(sum.square(pair, l, w.hasLine ? w.s : g / 2));
      }
    }
  });
  Reflections all;
  for (const Reflections& p : part) {
    all.hkl.insert(all.hkl.end(), p.hkl.begin(), p.hkl.end());
    all.g.insert(all.g.end(), p.g.begin(), p.g.end());
    all.f2.insert(all.f2.end(), p.f2.begin(), p.f2.end());
  }
  return all;
}

Row structureFactors2(const Crystal& c, const Row& hkl, const Row& s, double bfactor)
{
  check(c);
  if (hkl.size() != 3 * s.size()) throw std::runtime_error("every reflection needs h, k, l and s");
  int most[3] = {0, 0, 0};
  for (size_t i = 0; i < hkl.size(); i++) {
    if (!(std::fabs(hkl[i]) < 1e5)) throw std::runtime_error("h, k and l are out of range");
    most[i % 3] = std::max(most[i % 3], static_cast<int>(std::fabs(hkl[i])));
  }
  const PhaseSum sum(c, most, bfactor);
  Row out(s.size());
  PhaseSum::Pair pair;
  for (size_t i = 0; i < s.size(); i++) {
    sum.pair(static_cast<int>(hkl[3 * i]), static_cast<int>(hkl[3 * i + 1]), pair);
    out[i] = sum.square(pair, static_cast<int>(hkl[3 * i + 2]), s[i]);
  }
  return out;
}

double strongest(const Crystal& c, double gmax, double bfactor)
{
  Sphere w;
  w.gmax = gmax;
  const Row f2 = reflections(c, w, bfactor).f2;
  return f2.empty() ? 0 : *std::max_element(f2.begin(), f2.end());
}

PowderLines powder(const Crystal& c, const PowderOptions& o)
{
  if (!(o.wavelength > 0)) throw std::runtime_error("the wavelength must be above 0");
  double rec[3][3];
  reciprocal(c.lattice, rec);
  Sphere w;
  w.gmax = 2 * std::sin(radians(o.ttMax / 2)) / o.wavelength;
  const Reflections all = reflections(c, w, o.bfactor);
  double p[3] = {0, 0, 0};
  const bool textured = o.hasPref && o.prefR != 1;
  if (textured)
    for (int x = 0; x < 3; x++)
      for (int a = 0; a < 3; a++) p[x] += o.pref[a] * rec[a][x];
  std::vector<size_t> order;
  for (size_t i = 0; i < all.g.size(); i++)
    if (2 * degrees(std::asin(std::min(1.0, o.wavelength * all.g[i] / 2))) >= o.ttMin - 1e-9) order.push_back(i);
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return all.g[a] < all.g[b]; });

  //  the member named in the table: fewest negative indices, then the largest
  auto better = [&](size_t a, size_t b) {
    const double *u = &all.hkl[3 * a], *v = &all.hkl[3 * b];
    const int nu = (u[0] < 0) + (u[1] < 0) + (u[2] < 0), nv = (v[0] < 0) + (v[1] < 0) + (v[2] < 0);
    return nu != nv ? nu < nv : std::lexicographical_compare(v, v + 3, u, u + 3);
  };
  PowderLines out;
  for (size_t start = 0, end; start < order.size(); start = end) {
    size_t best = order[start];
    double d = 0, f2 = 0, weighted = 0;
    for (end = start; end < order.size() && 1 / all.g[order[start]] - 1 / all.g[order[end]] <= o.dtol; end++) {
      const size_t i = order[end];
      if (better(i, best)) best = i;
      double pw = 1;
      if (textured) {
        const double* h = &all.hkl[3 * i];
        double along = 0;
        for (int x = 0; x < 3; x++) along += (h[0] * rec[0][x] + h[1] * rec[1][x] + h[2] * rec[2][x]) * p[x];
        along /= all.g[i] * norm(p);
        const double c2 = along * along;
        pw = std::pow(o.prefR * o.prefR * c2 + (1 - c2) / o.prefR, -1.5);
      }
      d += 1 / all.g[i];
      f2 += all.f2[i];
      weighted += all.f2[i] * pw;
    }
    const double n = static_cast<double>(end - start);
    d /= n;
    const double th = std::asin(std::min(1.0, o.wavelength / (2 * d)));
    const double c2 = std::cos(2 * th), lp = (1 + c2 * c2) / (std::sin(th) * std::sin(th) * std::cos(th));
    out.hkl.insert(out.hkl.end(), &all.hkl[3 * best], &all.hkl[3 * best] + 3);
    out.d.push_back(d);
    out.tt.push_back(degrees(2 * th));
    out.f.push_back(std::sqrt(f2 / n));
    out.mult.push_back(n);
    out.intensity.push_back(weighted * lp);
  }
  return out;
}

Row peaks(const Row& tt, const Row& position, const Row& intensity, double fwhm, double eta)
{
  if (position.size() != intensity.size()) throw std::runtime_error("every peak needs a position and an intensity");
  Row y(tt.size(), 0);
  const double half = 10 * fwhm, w2 = fwhm * fwhm, ln2 = std::log(2.0);
  for (size_t i = 0; i < position.size(); i++) {
    if (intensity[i] < 1e-4) continue;
    const size_t lo = std::lower_bound(tt.begin(), tt.end(), position[i] - half) - tt.begin();
    const size_t hi = std::lower_bound(tt.begin(), tt.end(), position[i] + half) - tt.begin();
    for (size_t k = lo; k < hi; k++) {
      const double x = tt[k] - position[i], u = 4 * x * x / w2;
      y[k] += intensity[i] * (eta / (1 + u) + (1 - eta) * std::exp(-ln2 * u));
    }
  }
  return y;
}

// ------------------------------------------------------------------- Debye

namespace {

//  sum_k weight[k] sin(q width k) for k = 0, 1, ...: blocks of 64 from one
//  table of sin and cos per q, by sin(a + b)
struct Comb {
  enum { BLOCK = 64 };
  double s[BLOCK], c[BLOCK];
  double q, width;
  Comb() : s(), c(), q(0), width(0) {}
  void set(double q0, double width0)
  {
    q = q0;
    width = width0;
    for (int j = 0; j < BLOCK; j++) {
      s[j] = std::sin(q * (j * width));
      c[j] = std::cos(q * (j * width));
    }
  }
  double sum(const Row& w) const
  {
    double total = 0;
    for (size_t k = 0; k < w.size(); k += BLOCK) {
      double a[kLane] = {0}, b[kLane] = {0};
      for (int j = 0; j < BLOCK; j += kLane)
        for (int i = 0; i < kLane; i++) {
          a[i] += w[k + j + i] * c[j + i];
          b[i] += w[k + j + i] * s[j + i];
        }
      double sa = 0, sb = 0;
      for (int i = 0; i < kLane; i++) { sa += a[i]; sb += b[i]; }
      const double base = q * (k * width);
      total += std::sin(base) * sa + std::cos(base) * sb;
    }
    return total;
  }
};

}

Row debye(const Atoms& atoms, const Row& xyz, const Row& occ, const Row& q, double bfactor, double binWidth)
{
  check(atoms);
  const size_t n = atoms.kind.size(), kinds = atoms.kinds.size();
  if (xyz.size() != 3 * n || occ.size() != n)
    throw std::runtime_error("the atoms have not all a position and an occupancy");
  std::vector<std::vector<size_t> > group(kinds);
  for (size_t i = 0; i < n; i++) group[atoms.kind[i]].push_back(i);

  //  one set of distances for each pair of kinds; weights are divided by the
  //  distance, pairs at one place counted apart (sinc(0) = 1)
  struct Set { size_t a, b; double atZero; Row dist, weight; };
  std::vector<Set> sets;
  for (size_t a = 0; a < kinds; a++)
    for (size_t b = a; b < kinds; b++) sets.push_back(Set{a, b, 0, Row(), Row()});
  parallel(static_cast<int>(sets.size()), [&](int is) {
    Set& s = sets[is];
    for (size_t i = 0; i < group[s.a].size(); i++) {
      const size_t from = group[s.a][i];
      for (size_t j = s.a == s.b ? i + 1 : 0; j < group[s.b].size(); j++) {
        const size_t to = group[s.b][j];
        const double v[3] = {xyz[3 * to] - xyz[3 * from], xyz[3 * to + 1] - xyz[3 * from + 1],
                             xyz[3 * to + 2] - xyz[3 * from + 2]};
        const double d = norm(v), w = occ[from] * occ[to];
        if (binWidth > 0) {
          const double bin = std::nearbyint(d / binWidth);
          if (bin > 5e7) throw std::runtime_error("the atoms are too far apart");
          const size_t k = static_cast<size_t>(bin);
          if (k >= s.weight.size()) s.weight.resize((k / Comb::BLOCK + 1) * Comb::BLOCK, 0);
          s.weight[k] += w;
        } else if (d < 1e-12) {
          s.atZero += w;
        } else {
          s.dist.push_back(d);
          s.weight.push_back(w / d);
        }
      }
    }
    if (binWidth > 0) {
      if (!s.weight.empty()) s.atZero = s.weight[0];
      for (size_t k = 0; k < s.weight.size(); k++) s.weight[k] = k ? s.weight[k] / (k * binWidth) : 0;
    } else {
      s.dist.resize(padded(static_cast<int>(s.dist.size())), 0);
      s.weight.resize(s.dist.size(), 0);
    }
  });

  Row self(kinds, 0), out(q.size());
  for (size_t i = 0; i < n; i++) self[atoms.kind[i]] += occ[i] * occ[i];
  parallel(static_cast<int>((q.size() + 15) / 16), [&](int block) {
    Comb comb;
    Row f(kinds);
    for (size_t iq = 16 * size_t(block); iq < std::min(q.size(), 16 * size_t(block + 1)); iq++) {
      const double s = q[iq] / (4 * kPi);
      double total = 0;
      for (size_t k = 0; k < kinds; k++) {
        f[k] = atoms.kinds[k].at(s) * std::exp(-bfactor * s * s);
        total += f[k] * f[k] * self[k];
      }
      const bool forward = q[iq] < 1e-12;
      if (binWidth > 0 && !forward) comb.set(q[iq], binWidth);
      for (const Set& p : sets) {
        double pair = 0;
        if (forward) {
          for (size_t j = 0; j < p.weight.size(); j++) pair += p.weight[j] * (binWidth > 0 ? j * binWidth : p.dist[j]);
        } else if (binWidth > 0) {
          pair = comb.sum(p.weight) / q[iq];
        } else {
          double lane[kLane] = {0}, x[kLane], sn[kLane];
          for (size_t j = 0; j < p.dist.size(); j += kLane) {
            for (int b = 0; b < kLane; b++) x[b] = q[iq] * p.dist[j + b];
            sines(x, sn);
            for (int b = 0; b < kLane; b++) lane[b] += sn[b] * p.weight[j + b];
          }
          for (double v : lane) pair += v;
          pair /= q[iq];
        }
        total += 2 * f[p.a] * f[p.b] * (pair + p.atZero);
      }
      out[iq] = total;
    }
  });
  return out;
}

// ------------------------------------------------------------------- fibre

//  Miller's downward recurrence, normalised by J_0 + 2 (J_2 + J_4 + ...) = 1
void bessel(double x, int nmax, double* out)
{
  std::fill(out, out + nmax + 1, 0.0);
  const bool negative = x < 0;
  x = std::fabs(x);
  if (x < 1e-10) {
    out[0] = 1;
    if (nmax > 0) out[1] = negative ? -x / 2 : x / 2;
    return;
  }
  const double top = std::max<double>(nmax, x);
  double above = 0, here = 1e-280, sum = 0;
  for (int n = static_cast<int>(top + 20 + std::sqrt(80 * top)); n >= 0; n--) {
    if (n <= nmax) out[n] = here;
    if (n % 2 == 0) sum += n ? 2 * here : here;
    const double below = 2 * n / x * here - above;
    above = here;
    here = below;
    if (std::fabs(here) > 1e200) {
      here *= 1e-250;
      above *= 1e-250;
      sum *= 1e-250;
      for (int k = std::max(n, 0); k <= nmax; k++) out[k] *= 1e-250;
    }
  }
  for (int n = 0; n <= nmax; n++) out[n] *= (negative && n % 2 ? -1 : 1) / sum;
}

namespace {

//  orders beyond this are nothing at x and below
int orders(double x) { return static_cast<int>(std::ceil(x + 4 * std::cbrt(x) + 12)); }

double largest(const Row& v)
{
  double m = 0;
  for (double x : v) m = std::max(m, std::fabs(x));
  return m;
}

void check(const Model& m)
{
  check(static_cast<const Atoms&>(m));
  if (m.r.size() != m.kind.size() || m.phi.size() != m.r.size() || m.z.size() != m.r.size())
    throw std::runtime_error("the atoms have not all r, phi and z");
}

//  out[n] += sum_j t[j] a[j][n], a with `width` (padded) columns
void addProduct(const double* t, const double* a, int rows, int width, double* out)
{
  for (int n = 0; n < width; n += kLane) {
    double acc[kLane] = {0};
    const double* p = a + n;
    for (int j = 0; j < rows; j++, p += width)
      for (int b = 0; b < kLane; b++) acc[b] += t[j] * p[b];
    for (int b = 0; b < kLane; b++) out[n + b] += acc[b];
  }
}

//  the atoms by kind, so that each kind is one block
Model sorted(const Model& m, std::vector<int>& start)
{
  Model out;
  out.kinds = m.kinds;
  for (size_t k = 0; k < m.kinds.size(); k++) {
    start.push_back(static_cast<int>(out.r.size()));
    for (size_t j = 0; j < m.r.size(); j++) {
      if (m.kind[j] != static_cast<int>(k)) continue;
      out.kind.push_back(m.kind[j]);
      out.r.push_back(m.r[j]);
      out.phi.push_back(m.phi[j]);
      out.z.push_back(m.z[j]);
    }
  }
  start.push_back(static_cast<int>(out.r.size()));
  return out;
}

double damped(const FormFactor& f, double r, double z, double bfactor)
{
  const double s = 0.5 * std::hypot(r, z);
  return f.at(s) * std::exp(-bfactor * s * s / 2);
}

}

//  With g_n = sum_j f J_n e^{-i n phi} (c + i s) and J_-n = (-1)^n J_n, the
//  orders n and -n together are twice the sum of four real squares.
Row cylinder(const Model& given, const Row& rs, const Row& zs, double bfactor)
{
  check(given);
  std::vector<int> start;
  const Model m = sorted(given, start);
  const int atoms = static_cast<int>(m.r.size()), nz = static_cast<int>(zs.size());
  const double rmax = largest(m.r);
  Row trig[2] = {Row(size_t(nz) * atoms), Row(size_t(nz) * atoms)};
  for (int iz = 0; iz < nz; iz++)
    for (int j = 0; j < atoms; j++) {
      trig[0][size_t(iz) * atoms + j] = std::cos(2 * kPi * zs[iz] * m.z[j]);
      trig[1][size_t(iz) * atoms + j] = std::sin(2 * kPi * zs[iz] * m.z[j]);
    }
  Row out(rs.size() * nz);
  parallel(static_cast<int>(rs.size()), [&](int ir) {
    const int top = orders(2 * kPi * std::fabs(rs[ir]) * rmax), width = padded(top + 1);
    Row jn(top + 1), part[2] = {Row(size_t(atoms) * width), Row(size_t(atoms) * width)};
    for (int j = 0; j < atoms; j++) {
      bessel(2 * kPi * rs[ir] * m.r[j], top, &jn[0]);
      for (int n = 0; n <= top; n++) {
        const double v = n ? std::sqrt(2.0) * jn[n] : jn[n];
        part[0][size_t(j) * width + n] = v * std::cos(n * m.phi[j]);
        part[1][size_t(j) * width + n] = v * std::sin(n * m.phi[j]);
      }
    }
    Row one(width), g(width);
    for (int iz = 0; iz < nz; iz++) {
      double total = 0;
      for (const Row& a : part)
        for (const Row& t : trig) {
          std::fill(g.begin(), g.end(), 0.0);
          for (size_t k = 0; k < m.kinds.size(); k++) {
            std::fill(one.begin(), one.end(), 0.0);
            addProduct(&t[size_t(iz) * atoms] + start[k], &a[0] + size_t(start[k]) * width, start[k + 1] - start[k],
                       width, &one[0]);
            const double f = damped(m.kinds[k], rs[ir], zs[iz], bfactor);
            for (int n = 0; n < width; n++) g[n] += f * one[n];
          }
          for (double v : g) total += v * v;
        }
      out[size_t(ir) * nz + iz] = total;
    }
  });
  return out;
}

//  Line l takes the orders n with l - n t divisible by u, at Z = l / c.
Row layerLines(const Model& given, const Helix& h, const Row& rs, const Row& layers, double bfactor)
{
  check(given);
  if (h.units < 1 || !(h.repeat > 0)) throw std::runtime_error("the helix has no repeat");
  std::vector<int> start;
  const Model m = sorted(given, start);
  const int atoms = static_cast<int>(m.r.size()), nl = static_cast<int>(layers.size());
  const double rmax = largest(m.r);
  Row cz(size_t(nl) * atoms), sz(cz.size());
  for (int i = 0; i < nl; i++)
    for (int j = 0; j < atoms; j++) {
      const double p = 2 * kPi * layers[i] / h.repeat * m.z[j];
      cz[size_t(i) * atoms + j] = std::cos(p);
      sz[size_t(i) * atoms + j] = std::sin(p);
    }
  auto residue = [&](long l) { return static_cast<int>(((l % h.units) + h.units) % h.units); };
  Row out(rs.size() * nl);
  parallel(static_cast<int>(rs.size()), [&](int ir) {
    const int top = orders(2 * kPi * std::fabs(rs[ir]) * rmax), stride = top + 1;
    Row jn(size_t(atoms) * stride);
    for (int j = 0; j < atoms; j++) bessel(2 * kPi * rs[ir] * m.r[j], top, &jn[size_t(j) * stride]);
    for (int c = 0; c < h.units; c++) {
      std::vector<int> ns;
      for (int n = -top; n <= top; n++) if (residue(c - long(h.turns) * n) == 0) ns.push_back(n);
      const int width = padded(static_cast<int>(ns.size()));
      if (!width) continue;
      Row re, im, one(width), other(width), gr(width), gi(width), minus(atoms);
      for (int i = 0; i < nl; i++) {
        if (residue(static_cast<long>(layers[i])) != c) continue;
        if (re.empty()) {
          re.assign(size_t(atoms) * width, 0);
          im.assign(re.size(), 0);
          for (int j = 0; j < atoms; j++)
            for (size_t k = 0; k < ns.size(); k++) {
              const int n = ns[k];
              const double v = jn[size_t(j) * stride + std::abs(n)] * (n < 0 && n % 2 ? -1 : 1);
              re[size_t(j) * width + k] = v * std::cos(n * m.phi[j]);
              im[size_t(j) * width + k] = -v * std::sin(n * m.phi[j]);
            }
        }
        const double *cs = &cz[size_t(i) * atoms], *sn = &sz[size_t(i) * atoms];
        for (int j = 0; j < atoms; j++) minus[j] = -sn[j];
        std::fill(gr.begin(), gr.end(), 0.0);
        std::fill(gi.begin(), gi.end(), 0.0);
        for (size_t k = 0; k < m.kinds.size(); k++) {
          const int from = start[k], count = start[k + 1] - start[k];
          const double *a = &re[0] + size_t(from) * width, *b = &im[0] + size_t(from) * width;
          std::fill(one.begin(), one.end(), 0.0);
          std::fill(other.begin(), other.end(), 0.0);
          addProduct(cs + from, a, count, width, &one[0]);
          addProduct(&minus[0] + from, b, count, width, &one[0]);
          addProduct(cs + from, b, count, width, &other[0]);
          addProduct(sn + from, a, count, width, &other[0]);
          const double f = damped(m.kinds[k], rs[ir], layers[i] / h.repeat, bfactor);
          for (int n = 0; n < width; n++) {
            gr[n] += f * one[n];
            gi[n] += f * other[n];
          }
        }
        double total = 0;
        for (int n = 0; n < width; n++) total += gr[n] * gr[n] + gi[n] * gi[n];
        out[size_t(ir) * nl + i] = total * h.weight * h.weight;
      }
    }
  });
  return out;
}

Row helixGrid(const Model& m, const Helix& h, const Row& rs, const Row& zs, double bfactor, double length)
{
  if (zs.size() < 2) throw std::runtime_error("the grid needs two values of Z");
  const double step = zs[1] - zs[0], sigma = length > 0 ? 1 / (2.354820045 * length) : 0;
  const int top = static_cast<int>(std::ceil((zs.back() + 5 * sigma) * h.repeat));
  Row layers;
  for (int l = 0; l <= top; l++) layers.push_back(l);
  const Row weights = layerLines(m, h, rs, layers, bfactor);
  const size_t nz = zs.size(), nl = layers.size();
  Row grid(rs.size() * nz, 0), profile(nz);
  for (size_t i = 0; i < nl; i++) {
    const double line = layers[i] / h.repeat;
    std::fill(profile.begin(), profile.end(), 0.0);
    if (sigma == 0) {
      // a line between two grid points is shared by both: its area is kept
      const double at = line / step, below = std::floor(at);
      const size_t j = static_cast<size_t>(below);
      if (j < nz) profile[j] = (1 - (at - below)) / step;
      if (j + 1 < nz) profile[j + 1] = (at - below) / step;
    } else {
      for (size_t k = 0; k < nz; k++) {
        const double u = (zs[k] - line) / sigma, v = (zs[k] + line) / sigma;
        profile[k] = (std::exp(-0.5 * u * u) + (i ? std::exp(-0.5 * v * v) : 0)) / (std::sqrt(2 * kPi) * sigma);
      }
    }
    for (size_t r = 0; r < rs.size(); r++)
      for (size_t k = 0; k < nz; k++) grid[r * nz + k] += weights[r * nl + i] * profile[k];
  }
  return grid;
}

namespace {

//  Gaussian along Z of FWHM 1/length; the grid starts at Z = 0 and is mirrored there
void lengthBroaden(Row& grid, size_t nz, double h, double length)
{
  const double sigma = 1 / (2.3548 * length) / h;
  const int half = static_cast<int>(std::ceil(4 * sigma));
  if (half < 1 || nz < 2) return;
  Row k(2 * half + 1);
  double sum = 0;
  for (int i = -half; i <= half; i++) sum += k[i + half] = std::exp(-0.5 * (i / sigma) * (i / sigma));
  const long period = 2 * (static_cast<long>(nz) - 1);
  Row line(nz);
  for (size_t row = 0; row < grid.size(); row += nz) {
    for (size_t z = 0; z < nz; z++) {
      double v = 0;
      for (int i = -half; i <= half; i++) {
        long at = ((static_cast<long>(z) + i) % period + period) % period;
        if (at >= static_cast<long>(nz)) at = period - at;
        v += k[i + half] / sum * grid[row + at];
      }
      line[z] = v;
    }
    std::copy(line.begin(), line.end(), grid.begin() + row);
  }
}

//  I at (R, Z) between the points of the grid
struct Lookup {
  const Row& data;
  size_t nr, nz;
  double h;
  double at(double r, double z) const
  {
    const double fr = std::min(std::fabs(r) / h, nr - 1.000001), fz = std::min(std::fabs(z) / h, nz - 1.000001);
    const int i = static_cast<int>(fr), j = static_cast<int>(fz);
    const double u = fr - i, v = fz - j;
    const double* p = &data[i * nz + j];
    return (1 - v) * ((1 - u) * p[0] + u * p[nz]) + v * ((1 - u) * p[1] + u * p[nz + 1]);
  }
};

}

FibreImage fibre(const Model& m, const Helix& helix, const FibreOptions& o)
{
  const int n = o.pixels;
  if (n < 1 || n > 20000) throw std::runtime_error("the picture has no size");
  if (!(o.step > 0)) throw std::runtime_error("the grid step must be above 0");
  FibreImage out;
  out.r.resize(size_t(n) * n);
  out.z.resize(out.r.size());
  double rg = 0, zg = 0, smax = 0;
  const double t = radians(o.tilt);
  for (int iy = 0; iy < n; iy++) {
    for (int ix = 0; ix < n; ix++) {
      double r, z;
      if (o.film) {
        // x along the equator, the beam, and the fibre up
        const double x = (ix + 0.5) / n * o.size - o.size / 2, y = o.size / 2 - (iy + 0.5) / n * o.size;
        const double rho = std::sqrt(x * x + y * y + o.distance * o.distance);
        const double sx = x / rho / o.wavelength, sb = (o.distance / rho - 1) / o.wavelength,
                     sy = y / rho / o.wavelength;
        z = sb * std::sin(t) + sy * std::cos(t);
        r = std::sqrt(std::max(sx * sx + sb * sb + sy * sy - z * z, 0.0));
      } else {
        r = std::fabs(ix == n - 1 && n > 1 ? o.rmax : -o.rmax + ix * (2 * o.rmax / std::max(n - 1, 1)));
        z = iy == n - 1 && n > 1 ? -o.zmax : o.zmax - iy * (2 * o.zmax / std::max(n - 1, 1));
      }
      out.r[size_t(iy) * n + ix] = r;
      out.z[size_t(iy) * n + ix] = z;
      rg = std::max(rg, r);
      zg = std::max(zg, std::fabs(z));
      smax = std::max(smax, std::hypot(r, z));
    }
  }
  if (!o.film) {
    rg = o.rmax;
    zg = o.zmax;
  } else if (o.misalignment > 0) {
    rg = zg = smax;
  }
  double step = o.step;
  if (helix.units) {
    step = std::min(step, 1 / (6 * helix.repeat));
    if (o.length > 0) step = std::min(step, 1 / (6 * o.length));
  }
  const double cells = (std::ceil(rg / step) + 2) * (std::ceil(zg / step) + 2);
  if (!(cells < 1e8)) throw std::runtime_error("the (R, Z) grid is too fine: a larger step helps");
  Row rs, zs;
  for (int i = 0; i < static_cast<int>(std::ceil(rg / step)) + 2; i++) rs.push_back(i * step);
  for (int i = 0; i < static_cast<int>(std::ceil(zg / step)) + 2; i++) zs.push_back(i * step);
  Row grid = helix.units ? helixGrid(m, helix, rs, zs, o.bfactor, o.length) : cylinder(m, rs, zs, o.bfactor);
  if (o.length > 0 && !helix.units) lengthBroaden(grid, zs.size(), step, o.length);
  const Lookup look = {grid, rs.size(), zs.size(), step};

  Row turnC(1, 1.0), turnS(1, 0.0), weight(1, 1.0);
  if (o.misalignment > 0) {
    const double sig = radians(o.misalignment);
    const int count = std::max(31, static_cast<int>(std::ceil(12 * sig * smax / step)) + 1);
    turnC.resize(count);
    turnS.resize(count);
    weight.resize(count);
    double sum = 0;
    for (int k = 0; k < count; k++) {
      const double d = -3 * sig + k * (6 * sig / (count - 1));
      turnC[k] = std::cos(d);
      turnS[k] = std::sin(d);
      sum += weight[k] = std::exp(-0.5 * (d / sig) * (d / sig));
    }
    for (double& w : weight) w /= sum;
  }
  //  the picture is even in x and, untilted, in y: one quadrant (or the left
  //  half) is calculated and mirrored
  const int cx = (n + 1) / 2, cy = !o.film || o.tilt == 0 ? (n + 1) / 2 : n;
  out.intensity.resize(out.r.size());
  parallel(cy, [&](int iy) {
    double* row = &out.intensity[size_t(iy) * n];
    for (int ix = 0; ix < cx; ix++) {
      const double r = out.r[size_t(iy) * n + ix], z = out.z[size_t(iy) * n + ix];
      double v = 0;
      for (size_t k = 0; k < weight.size(); k++)
        v += weight[k] * look.at(r * turnC[k] + z * turnS[k], z * turnC[k] - r * turnS[k]);
      row[ix] = row[n - 1 - ix] = v;
    }
  });
  for (int iy = cy; iy < n; iy++)
    std::copy(&out.intensity[size_t(n - 1 - iy) * n], &out.intensity[size_t(n - 1 - iy) * n] + n,
              &out.intensity[size_t(iy) * n]);
  return out;
}

// ------------------------------------------------------------------- frame

namespace {

//  0 <= u < 1 from the raw number: the same on every system
double uniform(std::mt19937_64& rng) { return (rng() >> 11) * (1.0 / 9007199254740992.0); }

//  Poisson numbers: products of uniforms for a small mean, else Hormann's
//  transformed rejection (PTRS, Insurance: Mathematics and Economics 12, 39, 1993)
double poisson(std::mt19937_64& rng, double mean)
{
  if (mean < 10) {
    const double limit = std::exp(-mean);
    double p = uniform(rng);
    int k = 0;
    for (; p > limit; k++) p *= uniform(rng);
    return k;
  }
  const double root = std::sqrt(mean), b = 0.931 + 2.53 * root, a = -0.059 + 0.02483 * b;
  const double inverse = 1.1239 + 1.1328 / (b - 3.4), vr = 0.9277 - 3.6224 / (b - 2);
  for (;;) {
    const double u = uniform(rng) - 0.5, v = 1 - uniform(rng), us = 0.5 - std::fabs(u);
    const double k = std::floor((2 * a / us + b) * u + mean + 0.43);
    if (us >= 0.07 && v <= vr) return k;
    if (k < 0 || (us < 0.013 && v > us)) continue;
    if (std::log(v) + std::log(inverse) - std::log(a / (us * us) + b)
        <= k * std::log(mean) - mean - std::lgamma(k + 1)) return k;
  }
}

//  The picture blurred along its rows by a Gaussian, periodic, then turned
//  over its diagonal: done twice it is the blur in both directions.
void blur(Row& img, int n, double sigma)
{
  const int lo = std::min(n / 2, static_cast<int>(std::ceil(9 * sigma)));
  const int hi = std::min((n + 1) / 2 - 1, static_cast<int>(std::ceil(9 * sigma)));
  Row k(lo + hi + 1);
  double sum = 0;
  for (int i = -n / 2; i < n - n / 2; i++) {
    const double v = std::exp(-0.5 * (i / sigma) * (i / sigma));
    sum += v;
    if (i >= -lo && i <= hi) k[i + lo] = v;
  }
  Row out(img.size(), 0);
  Row line(n);
  for (int y = 0; y < n; y++) {
    std::fill(line.begin(), line.end(), 0.0);
    for (int x = 0; x < n; x++) {
      const double v = img[size_t(y) * n + x] / sum;
      if (v == 0) continue;
      for (int i = -lo; i <= hi; i++) line[(x + i + n) % n] += v * k[i + lo];
    }
    for (int x = 0; x < n; x++) out[size_t(x) * n + y] = line[x];
  }
  img.swap(out);
}

}

Row frame(const Row& x, const Row& y, const Row& intensity, const FrameOptions& o)
{
  const int n = o.pixels;
  if (n < 1 || n > 20000) throw std::runtime_error("the picture has no size");
  if (x.size() != intensity.size() || y.size() != x.size())
    throw std::runtime_error("every spot needs x, y and an intensity");
  const double mm = o.size / n;
  Row img(size_t(n) * n, 0);
  for (size_t i = 0; i < x.size(); i++) {
    const double ix = std::floor((x[i] + o.size / 2) / mm), iy = std::floor((o.size / 2 - y[i]) / mm);
    if (ix >= 0 && ix < n && iy >= 0 && iy < n) img[size_t(iy) * n + size_t(ix)] += intensity[i];
  }
  // the detector's own spread of 1.5 pixels, and the mosaic spread seen there
  const double sigma = std::hypot(1.5, 0.5 * o.distance * radians(o.mosaic) / mm);
  blur(img, n, sigma);
  blur(img, n, sigma);
  const double top = *std::max_element(img.begin(), img.end());
  std::mt19937_64 rng(o.seed);
  for (int iy = 0; iy < n; iy++)
    for (int ix = 0; ix < n; ix++) {
      double& v = img[size_t(iy) * n + ix];
      if (top > 0) v *= 6e4 / top;
      const double r = std::hypot(ix - n / 2.0, iy - n / 2.0) * mm;
      v += 30 + 45 * std::exp(-r / 10) + 10 * std::exp(-r / 50);
      if (o.noise) v = poisson(rng, v);
      if (o.beamstop && r < 3) v = 5;
    }
  return img;
}

//  Between the 2nd percentile and a quarter of the 99.97th, so weak spots show
std::vector<unsigned char> frameColours(const Row& counts, double gamma, bool dark)
{
  static const double stops[5][3] = {{0, 0, 0}, {60, 10, 110}, {200, 50, 60}, {250, 170, 30}, {255, 255, 200}};
  std::vector<unsigned char> out(3 * counts.size());
  if (counts.empty()) return out;
  const double lo = percentile(counts, 2), hi = std::max(percentile(counts, 99.97) * 0.25, lo + 1);
  for (size_t i = 0; i < counts.size(); i++) {
    const double v = std::pow(std::min(1.0, std::max(0.0, (counts[i] - lo) / (hi - lo))), gamma);
    const int k = std::min(3, static_cast<int>(4 * v));
    const double f = 4 * v - k;
    for (int c = 0; c < 3; c++)
      out[3 * i + c] = static_cast<unsigned char>(
          std::nearbyint(dark ? stops[k][c] * (1 - f) + stops[k + 1][c] * f : 255 * (1 - v)));
  }
  return out;
}

}
