#include "gpu_bands.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <numeric>

#include "gpu_band_args.h"

#define PW_BAND_KERNELS(X, L) X(pw_in_##L) X(pw_up_##L) X(pw_v_##L) X(pw_down_##L) X(pw_out_##L) X(pw_rho_##L)
#define PW_KERNELS(X) PW_BAND_KERNELS(X, 64) PW_BAND_KERNELS(X, 128) PW_BAND_KERNELS(X, 256) \
  X(gpu_gemm) X(pw_gemm_pieces) X(pw_sum) X(pw_double) X(pw_residual) X(pw_weigh) X(pw_precondition)
extern "C" {
#define X(name) void name(const void*, int, int);
PW_KERNELS(X)
#undef X
}

namespace pw {
namespace {

enum Which {
#define X(name) k_##name,
  PW_KERNELS(X)
#undef X
};
enum Step { kIn, kUp, kV, kDown, kOut, kRho };

const eccegpu::Module& module() {
  static const eccegpu::Module m{
#include "gpu_kernels_ptx.inc"
      , {
#define X(name) {#name, name},
            PW_KERNELS(X)
#undef X
        }};
  return m;
}

using Clock = std::chrono::steady_clock;
double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }
Eigen::Index even(Eigen::Index n) { return n + (n & 1); }   // the matrix product stores four numbers at a time
int chunks(Eigen::Index n) { return static_cast<int>((n + CHUNK - 1) / CHUNK); }
constexpr int kBatch = 64;   // bands that go through the grid together

// x c for a coupling c that is nearly all zeros: one atom's projectors only see each other.
Eigen::MatrixXcd coupled(const Eigen::MatrixXcd& x, const Eigen::MatrixXd& c) {
  Eigen::MatrixXcd out = Eigen::MatrixXcd::Zero(x.rows(), c.cols());
#pragma omp parallel for schedule(static)
  for (Eigen::Index j = 0; j < c.cols(); ++j)
    for (Eigen::Index i = 0; i < c.rows(); ++i) if (c(i, j) != 0) out.col(j) += c(i, j) * x.col(i);
  return out;
}

struct Axis { std::vector<int> radix; const float* twiddle = nullptr; int longest = 0, threads = 256; };

// {r1, r2} with r1 r2 = n for the kernels with two passes (FAST_FIRST and
// FAST_SECOND in gpu_kernels.c), as equal as possible; empty when there is none.
std::vector<int> twoPasses(int n) {
  if (n > 128) return {};
  const std::vector<int> first = n <= 64 ? std::vector<int>{4, 5, 6, 7, 8, 9, 10} : std::vector<int>{9, 10, 12, 15};
  const std::vector<int> second = n <= 64 ? std::vector<int>{3, 4, 5, 6, 7, 8} : std::vector<int>{5, 7, 8, 9, 10};
  for (int a : first) for (int b : second) if (a * b == n && a >= b) return {a, b};
  return {};
}

}  // namespace

struct CardBands::Impl {
  std::unique_ptr<eccegpu::Device> d;
  std::array<int, 3> n{};
  Axis axis[3];
  eccegpu::Buffer<float> twiddles[3], v, sticks, box, basis, hbasis, u, energies, sums, small, pieces, psi2, w, r, hw, rho, weights, part, ones;
  eccegpu::Buffer<int> list;

  // What belongs to one k-point.
  struct Point {
    const Hamiltonian* h = nullptr;
    std::vector<Eigen::Index> order;       // the plane waves as the card has them: along the sticks
    int waves = 0, ld = 0, projectors = 0, count = 0, planes = 0, up = 0;
    eccegpu::Buffer<float> beta, dbeta, kinetic, diagonal, psi, hpsi;
    eccegpu::Buffer<int> wave, stick, place;
    int bands = 0;                         // on the card
  };
  std::vector<Point> points;
  bool together = true;                    // the projectors of all k-points stay on the card
  int loaded = -1;
  double* matrixSeconds = nullptr;

  // ---- H
  void place(Point& p, const Hamiltonian& h) {
    const PlaneWaves& w = h.waves();
    p.h = &h;
    p.waves = static_cast<int>(w.size());
    p.ld = static_cast<int>(even(p.waves));
    p.projectors = static_cast<int>(h.projectors().cols());
    p.order.resize(w.size());
    std::iota(p.order.begin(), p.order.end(), 0);
    std::sort(p.order.begin(), p.order.end(), [&](Eigen::Index a, Eigen::Index b) { return w.grid[a] < w.grid[b]; });
    const bool whole = 2 * w.reach[0] + 1 >= n[0];
    p.up = whole ? n[0] : w.reach[0] + 1;
    p.planes = whole ? n[0] : 2 * w.reach[0] + 1;
    std::vector<int> wave, stick(static_cast<std::size_t>(p.planes) * n[1], -1), where;
    for (int g = 0; g < p.waves; ++g) {
      const int at = static_cast<int>(w.grid[p.order[g]]), i = at / (n[1] * n[2]), j = at / n[2] % n[1];
      const int column = (i < p.up ? i : i - (n[0] - p.planes)) * n[1] + j;
      if (stick[column] < 0) {
        stick[column] = static_cast<int>(where.size());
        where.push_back(column);
        wave.resize(where.size() * n[2], -1);
      }
      wave[static_cast<std::size_t>(stick[column]) * n[2] + at % n[2]] = g;
    }
    p.count = static_cast<int>(where.size());
    p.wave.put(*d, wave);
    p.stick.put(*d, stick);
    std::vector<float> f(p.ld, 0.f);
    for (int g = 0; g < p.waves; ++g) f[g] = static_cast<float>(h.kinetic()[p.order[g]]);
    p.kinetic.put(*d, f);
  }
  // Columns in the card's order, each followed by i times it when doubled.
  std::vector<float> ordered(const Point& p, const Eigen::MatrixXcd& x, bool doubled) const {
    const std::size_t step = doubled ? 2 : 1;
    std::vector<float> out(step * 2 * p.ld * x.cols(), 0.f);
#pragma omp parallel for schedule(static)
    for (Eigen::Index c = 0; c < x.cols(); ++c) {
      float* to = out.data() + step * 2 * p.ld * c;
      for (int g = 0; g < p.waves; ++g) {
        const cplx z = x(p.order[g], c);
        to[2 * g] = static_cast<float>(z.real()); to[2 * g + 1] = static_cast<float>(z.imag());
        if (doubled) { to[2 * p.ld + 2 * g] = -to[2 * g + 1]; to[2 * p.ld + 2 * g + 1] = to[2 * g]; }
      }
    }
    return out;
  }
  Point& point(int k) {
    Point& p = points[k];
    if (p.projectors && (!p.beta.get() || (!together && loaded != k))) {
      Point& home = together ? p : points[0];
      const std::size_t room = std::size_t(4) * p.ld * p.projectors;
      home.beta.need(*d, room); home.dbeta.need(*d, room);
      if (!together) { p.beta.need(*d, 1); }   // a mark only
      d->upload(home.beta.get(), ordered(p, p.h->projectors(), true).data(), room * sizeof(float));
      d->upload(home.dbeta.get(), ordered(p, coupled(p.h->projectors(), p.h->coupling()), true).data(), room * sizeof(float));
      loaded = k;
    }
    return p;
  }
  const float* betaOf(Point& p) { return (together ? p : points[0]).beta.get(); }
  const float* dbetaOf(Point& p) { return (together ? p : points[0]).dbeta.get(); }

  void setPotential(const Hamiltonian& h) {
    const Eigen::VectorXf f = h.potential().cast<float>();
    v.put(*d, f.data(), static_cast<std::size_t>(f.size()));
  }
  BandArgs args(const Point& p, int bands) {
    BandArgs a{};
    a.kinetic = p.kinetic.get(); a.v = v.get();
    a.sticks = sticks.need(*d, std::size_t(2) * bands * p.count * n[2]);
    a.box = box.need(*d, std::size_t(2) * bands * p.planes * n[1] * n[2]);
    a.wave = p.wave.get(); a.stick = p.stick.get();
    a.bands = bands; a.ld = p.ld; a.count = p.count; a.planes = p.planes; a.up = p.up;
    a.n0 = n[0]; a.n1 = n[1]; a.n2 = n[2];
    a.factor = 1.f / (float(n[0]) * float(n[1]) * float(n[2]));
    return a;
  }
  void transform(BandArgs& a, Step step) {
    static const int axes[] = {2, 1, 0, 1, 2, 0};
    const Axis& x = axis[axes[step]];
    a.n = n[axes[step]];
    a.twiddle = x.twiddle;
    a.radices = static_cast<int>(x.radix.size());
    std::copy(x.radix.begin(), x.radix.end(), a.radix);
    const auto blocks = [](long long lines) { return static_cast<int>((lines + BAND_LINES - 1) / BAND_LINES); };
    int count = 0;
    switch (step) {
      case kIn: case kOut: count = blocks(static_cast<long long>(a.bands) * a.count); break;
      case kUp: case kDown: count = blocks(static_cast<long long>(a.bands) * a.planes * a.n2); break;
      case kV: count = a.bands * blocks(a.n1 * a.n2); break;
      case kRho: count = blocks(a.n1 * a.n2); break;
    }
    d->launch(int(step) + (x.longest == 64 ? k_pw_in_64 : x.longest == 128 ? k_pw_in_128 : k_pw_in_256), count, x.threads, a);
  }
  void local(const Point& p, const float* x, int bands, float* out) {
    for (int b = 0; b < bands; b += kBatch) {
      BandArgs a = args(p, std::min(kBatch, bands - b));
      a.psi = x + std::size_t(2) * p.ld * b;
      a.out = out + std::size_t(2) * p.ld * b;
      for (Step s : {kIn, kUp, kV, kDown, kOut}) transform(a, s);
    }
  }

  // ---- products; the left factor is always doubled
  // out = or += a u: a has 2m columns of 2 ld numbers, u is 2m x k.
  void times(int ld, const float* a, int m, const float* u_, int ldu, int k, float* out, bool add) {
    GemmArgs g{};
    g.A = a; g.X = u_; g.Y = out;
    g.m = g.lda = g.ldy = 2 * ld; g.k = 2 * m; g.w = 1; g.groups = k; g.ldx = ldu; g.sx = g.sy = 1; g.add = add;
    d->launch(k_gpu_gemm, GEMM_BLOCKS(g.m, k), GEMM_THREADS, g);
  }
  // a^H x, 2m x k, in "pieces" pieces one behind the other.
  int overlapPieces(int ld, const float* a, int m, const float* x, int k) {
    const int per = GEMM_BLOCKS(2 * m, k), rows = 2 * ld;
    // Short pieces for a small launch that would leave the card idle; and never
    // more than 2048 terms in one single-precision sum: with 18000 plane waves
    // the bands were orthonormal to 1e-6 only, and the density stopped there.
    int count = std::max({1, (rows + 2047) / 2048, std::min((71 + per) / per, rows / 512)});
    const int piece = ((rows + count - 1) / count + 15) & ~15;
    count = (rows + piece - 1) / piece;
    PieceArgs q{};
    q.g.A = a; q.g.X = x; q.g.Y = pieces.need(*d, std::size_t(2) * m * k * count);
    q.g.m = q.g.ldy = 2 * m; q.g.k = rows; q.g.w = 1; q.g.groups = k; q.g.lda = q.g.ldx = rows; q.g.sx = q.g.sy = 1; q.g.trans = 1;
    q.piece = piece; q.per = per;
    d->launch(k_pw_gemm_pieces, per * count, GEMM_THREADS, q);
    return count;
  }
  Eigen::MatrixXcd overlap(int ld, const float* a, int m, const float* x, int k) {   // summed on the processor
    const int count = overlapPieces(ld, a, m, x, k);
    const std::size_t one = std::size_t(2) * m * k;
    std::vector<float> f(one * count);
    d->download(f.data(), pieces.get(), f.size() * sizeof(float));
    const auto t = Clock::now();
    Eigen::MatrixXcd out(m, k);
    double* o = reinterpret_cast<double*>(out.data());
    for (std::size_t i = 0; i < one; ++i) { double s = 0; for (int c = 0; c < count; ++c) s += f[c * one + i]; o[i] = s; }
    *matrixSeconds += since(t);
    return out;
  }
  const float* overlapHere(int ld, const float* a, int m, const float* x, int k, float sign) {   // stays on the card
    const int count = overlapPieces(ld, a, m, x, k);
    if (count == 1 && sign == 1) return pieces.get();
    SumArgs s{pieces.get(), small.need(*d, std::size_t(2) * m * k), 2 * m * k, count, sign};
    d->launch(k_pw_sum, (s.n + 1023) / 1024, 128, s);
    return s.out;
  }
  const float* matrix(const Eigen::MatrixXcd& m) {
    const Eigen::MatrixXcf f = m.cast<std::complex<float>>();
    return u.put(*d, reinterpret_cast<const float*>(f.data()), std::size_t(2) * f.size());
  }
  // H x; x and out are columns of ld complex numbers.
  void apply(Point& p, const float* x, int bands, float* out) {
    local(p, x, bands, out);
    if (!p.projectors) return;
    const float* o = overlapHere(p.ld, betaOf(p), p.projectors, x, bands, 1);
    times(p.ld, dbetaOf(p), p.projectors, o, 2 * p.projectors, bands, out, true);
  }
  void doubled(const Point& p, const float* x, int cols, float* out, const int* which = nullptr) {
    VectorArgs a{};
    a.x = x; a.out = out; a.n = p.ld; a.ldx = a.ldout = p.ld; a.list = which;
    d->launch(k_pw_double, cols * chunks(p.ld), 128, a);
  }
  // Of every band: the sum of diagonal |psi|^2.
  Eigen::VectorXd weighed(const Point& p, int bands, const float* diagonal) {
    VectorArgs a{};
    a.x = p.psi.get(); a.diagonal = diagonal; a.n = a.ldx = p.ld;
    a.sums = sums.need(*d, std::size_t(chunks(p.ld)) * bands);
    d->launch(k_pw_weigh, bands * chunks(p.ld), 128, a);
    const std::vector<double> each = summed(p, bands);
    return Eigen::Map<const Eigen::VectorXd>(each.data(), bands);
  }
  std::vector<double> summed(const Point& p, int cols) {
    const int each = chunks(p.ld);
    std::vector<float> f(std::size_t(each) * cols);
    d->download(f.data(), sums.get(), f.size() * sizeof(float));
    std::vector<double> out(cols, 0);
    for (int c = 0; c < cols; ++c) for (int i = 0; i < each; ++i) out[c] += f[std::size_t(c) * each + i];
    return out;
  }
};

CardBands::CardBands(std::unique_ptr<Impl> i) : p_(std::move(i)) { p_->matrixSeconds = &matrixSeconds; }
CardBands::~CardBands() = default;
std::string CardBands::name() const { return p_->d->name(); }
bool CardBands::together() const { return p_->together; }

std::unique_ptr<CardBands> CardBands::make(const std::array<int, 3>& grid, bool host) {
  auto i = std::make_unique<Impl>();
  i->n = grid;
  std::vector<int> radix[3];
  for (int x = 0; x < 3; ++x) {
    int left = grid[x];
    for (int r : {7, 5, 4, 3, 2}) while (left % r == 0) { radix[x].push_back(r); left /= r; }
    if (left != 1 || grid[x] > 256 || radix[x].size() > 8 || grid[x] < 2)
      throw eccegpu::Error("The graphics card's Fourier transform does not take a grid of " + std::to_string(grid[x]) + " points.");
  }
  i->d = host ? eccegpu::Device::host(module()) : eccegpu::Device::card(module());
  for (int x = 0; x < 3; ++x) {
    const int n = grid[x];
    std::vector<float> w(2 * n);
    for (int j = 0; j < n; ++j) { w[2 * j] = float(std::cos(2 * kPi * j / n)); w[2 * j + 1] = float(std::sin(2 * kPi * j / n)); }
    const std::vector<int> two = twoPasses(n);
    i->axis[x].radix = two.empty() ? radix[x] : two;
    i->axis[x].longest = two.empty() ? 256 : n <= 64 ? 64 : 128;
    if (!two.empty()) i->axis[x].threads = BAND_LINES * two[0];
    i->axis[x].twiddle = i->twiddles[x].put(*i->d, w);
  }
  return std::unique_ptr<CardBands>(new CardBands(std::move(i)));
}

std::size_t CardBands::memory(const std::vector<const Hamiltonian*>& h, int bands, bool together) {
  std::size_t all = 0, largest = 0, vectors = 0, grid = 0;
  for (const Hamiltonian* x : h) {
    const std::size_t column = 8 * (x->waves().size() + 1), projectors = 4 * column * x->projectors().cols();
    all += projectors; largest = std::max(largest, projectors);
    vectors = std::max(vectors, column * bands);
    grid = std::max(grid, 8 * static_cast<std::size_t>(x->fft().size()));
  }
  // 14 x 2: basis and H basis, doubled; the rest: work arrays, and the bands of every k-point.
  return (together ? all : largest) + vectors * (28 + 8 + h.size()) + grid * std::min(bands, kBatch) * 7 / 8 + 2 * grid;
}

// For tests: ECCE_PW_CARD_MEMORY=<MB> takes the card for a smaller one.
static std::size_t roomOn(const eccegpu::Device& d) {
  static const char* const limit = std::getenv("ECCE_PW_CARD_MEMORY");
  return std::min(d.freeMemory(), limit ? std::size_t(std::atoi(limit)) << 20 : ~std::size_t(0)) / 10 * 9;
}

void CardBands::prepare(const std::vector<const Hamiltonian*>& h, int bands) {
  Impl& i = *p_;
  i.points.clear();
  std::size_t room = roomOn(*i.d);
  if (memory(h, bands, true) > room) {   // the work arrays of the calculation before may be in the way
    for (auto* b : {&i.sticks, &i.box, &i.basis, &i.hbasis, &i.small, &i.pieces, &i.psi2, &i.w, &i.r, &i.hw, &i.part}) *b = {};
    room = roomOn(*i.d);
  }
  i.together = memory(h, bands, true) <= room;
  if (!i.together && memory(h, bands, false) > room)
    throw eccegpu::Error("The graphics card has not enough free memory: " + std::to_string(memory(h, bands, false) >> 20) + " MB are needed, " + std::to_string(room >> 20) + " MB can be used.");
  i.points = std::vector<Impl::Point>(h.size());
  i.loaded = -1;
  for (std::size_t k = 0; k < h.size(); ++k) i.place(i.points[k], *h[k]);
}

Eigen::MatrixXcf CardBands::apply(int k, const Eigen::MatrixXcf& psi) {
  Impl& i = *p_;
  Impl::Point& p = i.point(k);
  i.setPotential(*p.h);
  const int bands = static_cast<int>(psi.cols());
  i.w.put(*i.d, i.ordered(p, psi.cast<cplx>(), false));
  i.hw.need(*i.d, std::size_t(2) * p.ld * bands);
  i.d->zero(i.hw.get(), std::size_t(8) * p.ld * bands);
  i.apply(p, i.w.get(), bands, i.hw.get());
  Eigen::MatrixXcf got(p.ld, bands), out(p.waves, bands);
  i.d->download(got.data(), i.hw.get(), got.size() * 8);
  for (int b = 0; b < bands; ++b) for (int g = 0; g < p.waves; ++g) out(p.order[g], b) = got(g, b);
  return out;
}

double CardBands::timeLocal(int k, int bands, int times) {
  Impl& i = *p_;
  Impl::Point& p = i.point(k);
  i.setPotential(*p.h);
  i.w.need(*i.d, std::size_t(2) * p.ld * bands); i.hw.need(*i.d, std::size_t(2) * p.ld * bands);
  i.d->zero(i.w.get(), std::size_t(8) * p.ld * bands);
  i.local(p, i.w.get(), bands, i.hw.get());
  i.d->wait();
  const auto t = Clock::now();
  for (int r = 0; r < times; ++r) i.local(p, i.w.get(), bands, i.hw.get());
  i.d->wait();
  return since(t);
}


void CardBands::timeProducts(int k, int bands, int times, double& nonlocal) {
  Impl& i = *p_;
  Impl::Point& p = i.point(k);
  i.w.need(*i.d, std::size_t(2) * p.ld * bands); i.hw.need(*i.d, std::size_t(2) * p.ld * bands);
  for (int r = 0; r <= times; ++r) {
    if (r == 1) { i.d->wait(); nonlocal = -since(Clock::time_point()); }
    const float* o = i.overlapHere(p.ld, i.betaOf(p), p.projectors, i.w.get(), bands, 1);
    i.times(p.ld, i.dbetaOf(p), p.projectors, o, 2 * p.projectors, bands, i.hw.get(), true);
  }
  i.d->wait();
  nonlocal += since(Clock::time_point());
}

// solve<float> of davidson.cpp with the vectors on the card.  Every sum of an
// inner product ends on the processor in double precision, and so do the small
// matrices and their eigenvectors.
DavidsonResult CardBands::davidson(int k, Eigen::Index bands_, Eigen::Index occupied, double tolerance, int maxIterations,
                                   const Eigen::MatrixXcd* start, Eigen::VectorXd& energies) {
  Impl& i = *p_;
  Impl::Point& p = i.point(k);
  eccegpu::Device& d = *i.d;
  i.setPotential(*p.h);
  DavidsonResult r;
  const int bands = static_cast<int>(bands_), ld = p.ld;
  const std::size_t column = std::size_t(2) * ld;
  const double loose = std::max(5 * tolerance, 1e-6);
  if (!start && p.bands != bands) throw Error("internal: no bands on the card");
  const int first = start ? static_cast<int>(start->cols()) : bands;
  const int most = std::min(p.waves, std::max(4 * bands, std::max(bands + 12, first + 2 * bands)));
  if (start) i.w.put(d, i.ordered(p, *start, false));
  p.psi.need(d, column * bands); p.hpsi.need(d, column * bands);
  float* basis = i.basis.need(d, 2 * column * most);
  float* hbasis = i.hbasis.need(d, 2 * column * most);
  i.r.need(d, column * bands);
  i.sums.need(d, std::size_t(chunks(ld)) * std::max(first, bands));
  {
    std::vector<float> f(ld, 0.f);
    const Eigen::VectorXd diagonal = p.h->diagonal();
    for (int g = 0; g < p.waves; ++g) f[g] = static_cast<float>(diagonal[p.order[g]]);
    p.diagonal.put(d, f);
  }
  Eigen::MatrixXcd sub = Eigen::MatrixXcd::Zero(most, most);

  // Orthonormal vectors that span the m columns of x, written to out; how many.
  const auto orthonormal = [&](const float* x, int m, float* out) {
    float* two = i.psi2.need(d, 2 * column * std::max(m, bands));
    i.doubled(p, x, m, two);
    const Eigen::MatrixXcd s = i.overlap(ld, two, m, x, m);
    const auto t = Clock::now();
    const Eigen::VectorXd scale = s.diagonal().real().cwiseMax(1e-60).cwiseSqrt().cwiseInverse();
    const Eigen::MatrixXcd one = scale.asDiagonal() * s * scale.asDiagonal();
    Eigen::MatrixXcd turn;
    const Eigen::LLT<Eigen::MatrixXcd> llt(one);
    // The eigenvectors of S only where columns nearly depend on each other.
    if (llt.info() == Eigen::Success && llt.matrixLLT().diagonal().real().minCoeff() > 0.03) {
      turn = llt.matrixU().solve(Eigen::MatrixXcd::Identity(m, m));
    } else {
      const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXcd> es(one);
      Eigen::Index drop = 0;
      while (drop < m && es.eigenvalues()[drop] < 1e-5) ++drop;
      turn = es.eigenvectors().rightCols(m - drop) * es.eigenvalues().tail(m - drop).cwiseSqrt().cwiseInverse().asDiagonal();
    }
    turn = (scale.asDiagonal() * turn).eval();
    matrixSeconds += since(t);
    const int keep = static_cast<int>(turn.cols());
    if (keep) i.times(ld, two, m, i.matrix(turn), 2 * m, keep, out, false);
    return keep;
  };
  // The w columns of i.hw join the basis behind the first "at".
  const auto append = [&](const float* w, int cols, int at) {
    i.doubled(p, w, cols, basis + 2 * column * at);
    float* hw = i.part.need(d, column * std::max(cols, bands));
    i.apply(p, w, cols, hw);
    i.doubled(p, hw, cols, hbasis + 2 * column * at);
    r.applications += cols;
    const int now = at + cols;
    sub.block(0, at, now, cols) = i.overlap(ld, basis, now, hw, cols);
    for (int b = at; b < now; ++b) {
      sub(b, b) = sub(b, b).real();
      for (int a = 0; a < b; ++a) sub(b, a) = std::conj(sub(a, b));
    }
    return now;
  };
  // Work arrays keep zeros behind the last plane wave.
  float* x = i.hw.need(d, column * std::max(first, bands));
  i.part.need(d, column * std::max(first, bands));
  d.zero(i.part.get(), column * std::max(first, bands) * sizeof(float));
  int m = orthonormal(start ? i.w.get() : p.psi.get(), first, x);
  if (start) { i.w.need(d, column * std::max(first, bands)); m = orthonormal(x, m, i.w.get()); x = i.w.get(); }
  if (m < bands) throw Error("fewer plane waves or starting vectors than bands: raise the cutoff");
  m = append(x, m, 0);
  p.bands = bands;

  double best = 1e300;
  int idle = 0;   // passes that made nothing better
  for (int it = 0;; ++it) {
    auto t = Clock::now();
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXcd> es(sub.topLeftCorner(m, m));
    energies = es.eigenvalues().head(bands);
    matrixSeconds += since(t);
    const float* u = i.matrix(es.eigenvectors().leftCols(bands));
    i.times(ld, basis, m, u, 2 * m, bands, p.psi.get(), false);
    i.times(ld, hbasis, m, u, 2 * m, bands, p.hpsi.get(), false);
    const Eigen::VectorXf e = energies.cast<float>();
    VectorArgs a{};
    a.x = p.hpsi.get(); a.y = p.psi.get(); a.e = i.energies.put(d, e.data(), bands); a.diagonal = p.diagonal.get();
    a.out = i.r.get(); a.sums = i.sums.get(); a.n = a.ldx = a.ldout = ld;
    d.launch(k_pw_residual, bands * chunks(ld), 128, a);
    const std::vector<double> norm = i.summed(p, bands);
    std::vector<int> open;
    r.worst = 0;
    for (int b = 0; b < bands; ++b) {
      if (b < occupied) r.worst = std::max(r.worst, norm[b]);
      if (!(norm[b] <= (b < occupied ? tolerance : loose))) open.push_back(b);
    }
    if (!std::isfinite(energies.sum()) || !std::isfinite(r.worst)) throw eccegpu::Error("The graphics card returned numbers that are not finite.");
    // A pass costs the card nearly the same for one band as for all: an empty
    // band that lags behind is left to the processor's last iterations.
    r.converged = open.empty() || (it >= 4 && r.worst <= tolerance);
    idle = r.worst < 0.5 * best || r.worst > 1e-10 ? 0 : idle + 1;   // further up a plateau is no limit
    best = std::min(best, r.worst);
    if (r.converged || it >= maxIterations || idle > 3 || m == p.waves) return r;   // idle: the end of single precision

    int add = static_cast<int>(open.size());
    if (m + add > most) {   // start again from the bands
      m = bands;
      i.doubled(p, p.psi.get(), bands, basis);
      i.doubled(p, p.hpsi.get(), bands, hbasis);
      sub.topLeftCorner(m, m) = energies.cast<cplx>().asDiagonal();
    }
    a.x = i.r.get(); a.out = i.w.need(d, column * std::max(first, bands)); a.list = i.list.put(d, open);
    d.launch(k_pw_precondition, add * chunks(ld), 128, a);
    float* w = i.w.get();
    float* next = i.hw.get();
    const auto project = [&](float* v, int cols) {
      const float* o = i.overlapHere(ld, basis, m, v, cols, -1);
      i.times(ld, basis, m, o, 2 * m, cols, v, true);
    };
    for (int pass = 0; pass < 2 && add; ++pass) {
      project(w, add);
      if (!pass) project(w, add);
      add = orthonormal(w, add, next);
      std::swap(w, next);
    }
    if (!add) return r;
    m = append(w, add, m);
  }
}

Eigen::MatrixXcd CardBands::bands(int k) const {
  Impl::Point& p = p_->points[k];
  Eigen::MatrixXcf got(p.ld, p.bands);
  p_->d->download(got.data(), p.psi.get(), got.size() * 8);
  Eigen::MatrixXcd out(p.waves, p.bands);
#pragma omp parallel for schedule(static)
  for (int b = 0; b < p.bands; ++b) for (int g = 0; g < p.waves; ++g) out(p.order[g], b) = cplx(got(g, b));
  return out;
}

void CardBands::density(int k, const Eigen::VectorXd& given, Eigen::VectorXd& rho, double& kinetic, double& nonlocal) {
  Impl& i = *p_;
  Impl::Point& p = i.point(k);
  const int bands = static_cast<int>(given.size());
  // The bands are orthonormal to some 1e-7 each, all with the same sign: with
  // hundreds of electrons that would be 1e-4 Hartree. Norms summed in double repair it.
  const Eigen::VectorXd w = given.array() / i.weighed(p, bands, i.ones.put(*i.d, std::vector<float>(p.ld, 1.f))).array();
  const Eigen::VectorXf weights = (w / p.h->volume()).cast<float>();
  float* out = i.rho.need(*i.d, static_cast<std::size_t>(rho.size()));
  i.d->zero(out, rho.size() * sizeof(float));
  for (int b = 0; b < bands; b += kBatch) {
    BandArgs a = i.args(p, std::min(kBatch, bands - b));
    a.psi = p.psi.get() + std::size_t(2) * p.ld * b;
    a.weights = i.weights.put(*i.d, weights.data() + b, a.bands);
    a.out = out;
    for (Step s : {kIn, kUp, kRho}) i.transform(a, s);
    i.d->wait();
  }
  nonlocal = 0;
  kinetic = w.dot(i.weighed(p, bands, p.kinetic.get()));
  if (p.projectors) {
    const Eigen::MatrixXcd o = i.overlap(p.ld, i.betaOf(p), p.projectors, p.psi.get(), bands);
    nonlocal = o.conjugate().cwiseProduct(p.h->coupling() * o).colwise().sum().real().dot(w);
  }
  Eigen::VectorXf got(rho.size());
  i.d->download(got.data(), out, got.size() * sizeof(float));
  rho += got.cast<double>();
}

}  // namespace pw
