// The MACE evaluator on a graphics card (docs/ml/gpu.md).  The processor makes
// neighbour list, harmonics, radial basis, density, pair repulsion and readout
// in double precision; everything per channel stays on the card.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "device.hpp"
#include "parts.hpp"
#include "so3.hpp"
extern "C" {
#include "gemm.h"
#include "gpu_args.h"
#define KERNELS(X) X(gpu_gemm) X(ml_activate) X(ml_couple) X(ml_sums) X(ml_spread) X(ml_sums_back) X(ml_gather) X(ml_gather_back) X(ml_contract) X(ml_scale)
#define X(name) void name(const void*, int, int);
KERNELS(X)
#undef X
}

namespace eccml {
namespace {
using eccegpu::Buffer;
using eccegpu::Device;
#define X(name) k_##name,
enum { KERNELS(X) };
#undef X

// The first column of a path in the product.
int columnOf(const Interaction& I, const Path& p) {
  int at = p.slot * (2 * p.l3 + 1);
  for (int l = 0; l < p.l3; ++l) at += I.copies[size_t(l)] * (2 * l + 1);
  return at;
}

class OnCard : public Evaluator {
  using Fv = std::vector<float>;
  struct Layer {
    MlArgs a{};
    Buffer<MlPath> path; Buffer<MlTerm> term; Buffer<MlMono> mono; Buffer<int> lm;
    std::vector<Buffer<float>> up, linear, out, net;
    std::vector<std::vector<Buffer<float>>> skip;  // [l][species in use]
    Buffer<float> coef, H, dH, G, x, message;
    eccegpu::Sent<float> norm, dRead;
    std::vector<double> dDensity;
  };
  struct Batch { eccegpu::Sent<int> list; int n = 0; };  // the atoms of a species

 public:
  OnCard(std::shared_ptr<const Model> m, bool host) : m_(std::move(m)) {
    const Model& M = *m_;
    const auto fits = [&](bool ok) { if (!ok) throw eccegpu::Error("This model has a form that the graphics card program does not know. It runs on the processor."); };
    fits(M.channels % 8 == 0 && M.channels <= ML_MAX_C && M.lMax <= 3 && M.interactions[0].lIn == 0);
    const eccegpu::Module mod{
#include "gpu_kernels_ptx.inc"
        , {
#define X(name) {#name, name},
        KERNELS(X)
#undef X
        }};
    d_ = host ? Device::host(mod) : Device::card(mod);
    name_ = d_->name();
    layer_.resize(M.interactions.size());
    for (size_t t = 0; t < layer_.size(); ++t) {
      const Interaction& I = M.interactions[t];
      const Contraction& Q = M.products[t].contraction;
      Layer& L = layer_[t];
      MlArgs& a = L.a;
      fits(I.net.w.back().cols() <= 64 && 64 % I.net.w.back().cols() == 0 && (t == 0 || I.lIn > 0 || !I.up.empty()));
      a.C = M.channels; a.nlm = (M.lMax + 1) * (M.lMax + 1); a.K = int(I.net.w.back().cols());
      a.nIn = (I.lIn + 1) * (I.lIn + 1); a.nOut = (M.products[t].lOut + 1) * (M.products[t].lOut + 1);
      a.gain = float(I.net.gain); a.entries = int(Q.coef[0].cols());
      std::vector<int> offset;
      for (int l = 0; l <= M.lMax; ++l) { offset.push_back(a.columns); a.columns += I.copies[size_t(l)] * (2 * l + 1); }
      std::vector<MlPath> path; std::vector<MlTerm> term; std::vector<MlMono> mono; std::vector<int> lm;
      for (const Path& p : I.paths) {
        path.push_back({p.l1, p.l2, p.l3, p.weight, offset[size_t(p.l3)] + p.slot * (2 * p.l3 + 1), int(p.terms.size()), int(term.size()), a.nG});
        a.nG += (2 * p.l3 + 1) * (2 * p.l1 + 1);
        for (const auto& q : p.terms) term.push_back({q.m1, q.m2, q.m3, float(q.c)});
        fits(I.net.w.back().rows() == Eigen::Index(I.paths.size()) * a.C && (t > 0 || p.l2 == p.l3));
      }
      for (const auto& q : Q.monos) { mono.push_back({q.a, q.b, q.c, q.first, int(q.lm.size()), int(lm.size())}); lm.insert(lm.end(), q.lm.begin(), q.lm.end()); }
      a.nPaths = int(path.size()); a.nMonos = int(mono.size());
      a.path = L.path.put(*d_, path); a.term = L.term.put(*d_, term); a.mono = L.mono.put(*d_, mono); a.lm = L.lm.put(*d_, lm);
      const auto all = [&](const std::vector<Mat>& v, std::vector<Buffer<float>>& to) { for (const Mat& w : v) to.push_back(send(w)); };
      all(I.up, L.up); all(I.linear, L.linear); all(I.net.w, L.net); all(M.products[t].linear, L.out);
      a.W = L.net.back().get();
      L.skip.resize(I.skip.size());
    }
  }
  ~OnCard() override { for (const auto& p : spent_) std::fprintf(stderr, "%-20s %7.2f ms\n", p.first.c_str(), 1e3 * p.second / calls_); }
  const char* simd() const override { return name_.c_str(); }

  Result compute(const Structure& s, bool gradient, const Trace& trace) override {
#ifdef _OPENMP
    // The processor's part is short, and its threads wait for each other many
    // times: one per core is faster than two, by far when other programs run.
    struct Threads {
      const int before = omp_get_max_threads();
      explicit Threads(bool fewer) { if (fewer) omp_set_num_threads(std::max(1, std::min(before, omp_get_num_procs() / 2))); }
      ~Threads() { omp_set_num_threads(before); }
    } threads(d_->isCard() && !std::getenv("OMP_NUM_THREADS"));
#endif
    if (trace) throw eccegpu::Error("No intermediate results from the graphics card.");
    const Model& m = *m_;
    const int n = int(s.z.size()), C = m.channels, nlm = (m.lMax + 1) * (m.lMax + 1), nb = m.numBasis;
    std::vector<int> el(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) el[size_t(i)] = species(s.z[size_t(i)]);
    lap("begin");
    d_->wait();  // the arrays sent before are written again
    const std::vector<Edge>& edges = list_.update(s, m.rMax, &el);
    const std::vector<int>& first = list_.first();
    const int ne = int(edges.size());
    lap("neighbour list");
    // Groups: neighbours of one element; tiles: eight neighbours at most.
    int *from = from_.host(*d_, size_t(ne)), *groupOf = groupOf_.host(*d_, size_t(ne)), *firstGroup = firstGroup_.host(*d_, size_t(n) + 1);
    std::vector<int> firstTile(size_t(n) + 1, 0);
    const auto newGroup = [&](int i, int e) { return e == first[size_t(i)] || el[size_t(edges[size_t(e)].from)] != el[size_t(edges[size_t(e) - 1].from)]; };
    firstGroup[0] = 0;
#pragma omp parallel for schedule(static)
    for (int i = 0; i < n; ++i) {
      int g = 0;
      for (int e = first[size_t(i)]; e < first[size_t(i) + 1]; ++e) g += newGroup(i, e);
      firstGroup[i + 1] = g;
    }
    for (int i = 0; i < n; ++i) { firstGroup[i + 1] += firstGroup[i]; firstTile[size_t(i) + 1] = firstTile[size_t(i)] + (first[size_t(i) + 1] - first[size_t(i)] + 7) / 8; }
    const int groups = firstGroup[n], tiles = firstTile[size_t(n)];
    int *groupEdge = groupEdge_.host(*d_, size_t(groups) + 1), *groupSpecies = groupSpecies_.host(*d_, size_t(groups));
    int *tileEdge = tileEdge_.host(*d_, size_t(tiles)), *tileCount = tileCount_.host(*d_, size_t(tiles)), *tileAtom = tileAtom_.host(*d_, size_t(tiles));
    groupEdge[groups] = ne;
#pragma omp parallel for schedule(static)
    for (int i = 0; i < n; ++i) {
      int g = firstGroup[i] - 1, k = firstTile[size_t(i)];
      for (int e = first[size_t(i)]; e < first[size_t(i) + 1]; ++e) {
        from[e] = edges[size_t(e)].from;
        if (newGroup(i, e)) { groupEdge[++g] = e; groupSpecies[g] = el[size_t(from[e])]; }
        groupOf[e] = g;
        if ((e - first[size_t(i)]) % 8 == 0) { tileEdge[k] = e; tileCount[k] = std::min(8, first[size_t(i) + 1] - e); tileAtom[k++] = i; }
      }
    }
    lap("groups");

    const size_t nl = layer_.size(), E = size_t(ne);
    const size_t nCut = m.cutoffOnBasis ? 0 : E;
    std::vector<double>&r = r_, &pairD = pairD_, pairE(size_t(n), 0.0);
    r.resize(E); pairD.resize(E);
    float *Y = Y_.host(*d_, E * size_t(nlm)), *basis = basis_.host(*d_, E * size_t(nb)), *dBasis = dBasis_.host(*d_, E * size_t(nb));
    float *cut = cut_.host(*d_, nCut), *dCut = dCut_.host(*d_, nCut);
    std::vector<float*> norm(nl);
    for (size_t t = 0; t < nl; ++t) { norm[t] = layer_[t].norm.host(*d_, size_t(n)); std::fill(norm[t], norm[t] + n, float(1 / m.interactions[t].neighbours)); if (m.interactions[t].density) layer_[t].dDensity.resize(E); }
#pragma omp parallel for schedule(static)
    for (int i = 0; i < n; ++i) {
      double sum[kMaxLayers] = {};
      for (size_t e = size_t(first[size_t(i)]); e < size_t(first[size_t(i) + 1]); ++e) {
        const Edge& g = edges[e];
        const int zi = s.z[size_t(g.to)], zj = s.z[size_t(g.from)];
        r[e] = std::sqrt(g.r[0] * g.r[0] + g.r[1] * g.r[1] + g.r[2] * g.r[2]);
        double y[kNumLm], b[kMaxBasis], db[kMaxBasis], f = 1, df = 0;
        harmonics(m.lMax, g.r, y, nullptr);
        radialBasis(m, zi, zj, r[e], b, db);
        std::copy(y, y + nlm, &Y[e * size_t(nlm)]);
        std::copy(b, b + nb, &basis[e * size_t(nb)]);
        std::copy(db, db + nb, &dBasis[e * size_t(nb)]);
        if (!m.cutoffOnBasis) { envelope(r[e], m.rMax, m.cutoffPower, f, df); cut[e] = float(f); dCut[e] = float(df); }
        for (size_t t = 0; t < nl; ++t) if (m.interactions[t].density) {
          const Vec& w = m.interactions[t].densityWeights;
          double q = 0, dq = 0;
          for (int k = 0; k < nb; ++k) { q += w[k] * b[k]; dq += w[k] * db[k]; }
          const double th = std::tanh(q * q);
          sum[t] += th * f;
          layer_[t].dDensity[e] = (1 - th * th) * 2 * q * dq * f + th * df;
        }
        pairD[e] = 0;
        if (m.zbl) { double v; repulsion(m, zi, zj, r[e], v, pairD[e]); pairE[size_t(i)] += v; }
      }
      for (size_t t = 0; t < nl; ++t) if (m.interactions[t].density) norm[t][i] = float(1 / (1 + sum[t]));
    }
    lap("harmonics, basis");

    // To the card.
    MlArgs c{};
    c.species = species_.put(*d_, el); c.from = from_.send();
    c.groupEdge = groupEdge_.send(); c.firstGroup = firstGroup_.send(); c.groupSpecies = groupSpecies_.send();
    c.tileEdge = tileEdge_.send(); c.tileCount = tileCount_.send(); c.tileAtom = tileAtom_.send();
    const int* groupOfEdge = groupOf_.send();
    c.Y = Y_.send();
    const float *b = basis_.send(), *db = dBasis_.send();
    c.cut = nCut ? cut_.send() : nullptr; c.dCut = nCut ? dCut_.send() : nullptr;
    c.nEdges = ne; c.nTiles = tiles;
    const size_t N = size_t(n) * size_t(C);
    std::vector<Batch>& of = of_;
    of.resize(used_.size());
    for (size_t k = 0; k < of.size(); ++k) {
      std::vector<int> v;
      for (int i = 0; i < n; ++i) if (el[size_t(i)] == int(k)) v.push_back(i);
      of[k].n = int(v.size()); of[k].list.put(*d_, v);
    }
    const auto args = [&](size_t t) {
      const Layer& L = layer_[t];
      MlArgs a = L.a;
      a.species = c.species; a.from = c.from; a.groupEdge = c.groupEdge; a.firstGroup = c.firstGroup; a.groupSpecies = c.groupSpecies;
      a.tileEdge = c.tileEdge; a.tileCount = c.tileCount; a.tileAtom = c.tileAtom; a.Y = c.Y; a.cut = c.cut; a.dCut = c.dCut;
      a.nEdges = ne; a.nTiles = tiles; a.coef = L.coef.get(); a.fixed = fixed_.get(); a.norm = L.norm.get();
      a.H = L.H.get(); a.dH = L.dH.get(); a.G = L.G.get(); a.x = L.x.get(); a.message = L.message.get();
      a.dG = dG_.get(); a.dY = dY_.get(); a.radial = radial_.get(); a.dDens = dDens_.get();
      a.A = a.dA = A_.get(); a.S = S_.get(); a.V = V_.get(); a.B = B_.get(); a.dB = B_.get(); a.dSent = dSent_.get();
      return a;
    };
    const auto edgeBlocks = [&](int per) { return (ne + per - 1) / per; };

    Result res;
    res.atomEnergy.assign(size_t(n), 0.0);
    std::vector<Buffer<float>>& feats = feats_;
    feats.resize(nl + 1);
    if (el != sameSpecies_) {
      Fv x(N), f(used_.size() * size_t(C));
      for (int i = 0; i < n; ++i) { const auto v = m.embedding.col(m.elementOf(s.z[size_t(i)])); std::copy(v.data(), v.data() + C, &x[size_t(i) * size_t(C)]); }
      for (const auto& u : used_) { const Vec v = m.interactions[0].up[0] * m.embedding.col(m.elementOf(u.first)); std::copy(v.data(), v.data() + C, &f[size_t(u.second) * size_t(C)]); }
      feats[0].put(*d_, x); fixed_.put(*d_, f);
      sameSpecies_ = el;
    }
    lap("sending");
    for (size_t t = 0; t < nl; ++t) {
      const Interaction& I = m.interactions[t];
      const Product& P = m.products[t];
      Layer& L = layer_[t];
      const int K = L.a.K, nIn = L.a.nIn, nOut = L.a.nOut, cols = L.a.columns;
      L.norm.send();
      L.message.need(*d_, N * size_t(nlm)); A_.need(*d_, N * size_t(cols)); B_.need(*d_, N * size_t(nlm));
      radial(L, args(t), b, db, ne, nb);
      MlArgs a = args(t);
      d_->zero(A_.get(), N * size_t(cols) * 4);
      if (t == 0) {
        S_.need(*d_, size_t(groups) * size_t(nlm * K) + 1); V_.need(*d_, size_t(groups) * size_t(cols * C) + 1);
        a = args(t);
        d_->launch(k_ml_sums, groups, K * ((nlm + 7) / 8), a);
        for (const Path& p : I.paths) mul(0, 0, a.W + p.weight * C, C, K, int(I.net.w.back().rows()), a.S + p.l2 * p.l2 * K, K, nlm, a.V + columnOf(I, p) * C, C, cols, 2 * p.l2 + 1, groups);
        d_->launch(k_ml_spread, n, C, a);
      } else {
        L.x.need(*d_, N * size_t(nIn)); L.G.need(*d_, E * size_t(L.a.nG) + 1);
        a = args(t);
        for (int l = 0; l <= I.lIn; ++l) mul(0, 0, L.up[size_t(l)].get(), C, C, C, feats[t].get() + l * l * C, C, nIn, L.x.get() + l * l * C, C, nIn, 2 * l + 1, n);
        d_->launch(k_ml_couple, edgeBlocks(64), 64, a);
        d_->launch(k_ml_gather, (tiles + ML_TILES - 1) / ML_TILES, C / 8 * ML_TILES, a);
      }
      float* raw = I.residual ? L.message.get() : B_.get();
      for (int l = 0, at = 0; l <= m.lMax; at += I.copies[size_t(l)] * (2 * l + 1), ++l)
        for (int k = 0; k < I.copies[size_t(l)]; ++k)
          mul(0, k > 0, L.linear[size_t(l)].get() + k * C * C, C, C, C, A_.get() + (at + k * (2 * l + 1)) * C, C, cols, raw + l * l * C, C, nlm, 2 * l + 1, n);
      a.dMsg = raw; a.back = 0;
      d_->launch(k_ml_scale, n, C, a);
      if (!I.residual) bySpecies(of, [&](size_t k) { for (int l = 0; l <= m.lMax; ++l) mul(0, 0, L.skip[size_t(l)][k].get(), C, C, C, raw + l * l * C, C, nlm, L.message.get() + l * l * C, C, nlm, 2 * l + 1, of[k].n, of[k].list.get()); });
      d_->launch(k_ml_contract, n, C, a);
      float* out = feats[t + 1].need(*d_, N * size_t(nOut));
      for (int l = 0; l <= P.lOut; ++l) mul(0, 0, L.out[size_t(l)].get(), C, C, C, B_.get() + l * l * C, C, nOut, out + l * l * C, C, nOut, 2 * l + 1, n);
      if (I.residual) bySpecies(of, [&](size_t k) { for (int l = 0; l <= std::min(P.lOut, I.lSkip); ++l) mul(0, 1, L.skip[size_t(l)][k].get(), C, C, C, feats[t].get() + l * l * C, C, nIn, out + l * l * C, C, nOut, 2 * l + 1, of[k].n, of[k].list.get()); });
      // The readout needs the scalars only.
      lap("forward, start");
      float* scalars = back_.host(*d_, N);
      if (nOut == 1) d_->download(scalars, out, N * 4);
      else { const float* one = identity(C); mul(0, 0, one, C, C, C, out, C, nOut, scalars_.need(*d_, N), C, 1, 1, n); d_->download(scalars, scalars_.get(), N * 4); }
      lap("forward, waiting");
      float* dRead = layer_[t].dRead.host(*d_, N);
#pragma omp parallel for schedule(static)
      for (int i = 0; i < n; ++i) {
        Vec g;
        res.atomEnergy[size_t(i)] += readout(m.readouts[t], Eigen::Map<const Eigen::VectorXf>(&scalars[size_t(i) * size_t(C)], C).cast<double>(), gradient ? &g : nullptr);
        if (gradient) for (int k = 0; k < C; ++k) dRead[size_t(i) * size_t(C) + size_t(k)] = float(g[k]);
      }
      lap("readout");
    }
    for (int i = 0; i < n; ++i) {
      double& e = res.atomEnergy[size_t(i)];
      e = m.e0[size_t(m.elementOf(s.z[size_t(i)]))] + m.scale * (e + pairE[size_t(i)]) + m.shift;
      res.energy += e;
    }
    if (!std::isfinite(res.energy)) notFinite();
    if (!gradient) return res;

    dY_.need(*d_, E * size_t(nlm) + 1); radial_.need(*d_, E + 1); dDens_.need(*d_, size_t(n));
    d_->zero(dY_.get(), E * size_t(nlm) * 4); d_->zero(radial_.get(), E * 4);
    std::vector<double>& along = pairD;
    Buffer<float>&dOut = dOut_, &dIn = dIn_;
    for (size_t t = nl; t-- > 0;) {
      const Interaction& I = m.interactions[t];
      const Product& P = m.products[t];
      Layer& L = layer_[t];
      const int K = L.a.K, nIn = L.a.nIn, nOut = L.a.nOut, cols = L.a.columns;
      if (t + 1 == nl) { dOut.need(*d_, N * size_t(nOut)); d_->zero(dOut.get(), N * size_t(nOut) * 4); }
      mul(0, 1, identity(C), C, C, C, L.dRead.send(), C, 1, dOut.get(), C, nOut, 1, n);
      if (t > 0) {
        dIn.need(*d_, N * size_t(nIn)); d_->zero(dIn.get(), N * size_t(nIn) * 4);
        if (I.residual) bySpecies(of, [&](size_t k) { for (int l = 0; l <= std::min(P.lOut, I.lSkip); ++l) mul(1, 1, L.skip[size_t(l)][k].get(), C, C, C, dOut.get() + l * l * C, C, nOut, dIn.get() + l * l * C, C, nIn, 2 * l + 1, of[k].n, of[k].list.get()); });
      }
      for (int l = 0; l <= P.lOut; ++l) mul(1, 0, L.out[size_t(l)].get(), C, C, C, dOut.get() + l * l * C, C, nOut, B_.get() + l * l * C, C, nOut, 2 * l + 1, n);
      float* dMsg = dMsg_.need(*d_, N * size_t(nlm));
      dG_.need(*d_, E * size_t(L.a.nG) + 1); dSent_.need(*d_, N * size_t(nIn)); A_.need(*d_, N * size_t(cols));
      MlArgs a = args(t);
      a.back = 1; a.dMsg = dMsg;
      d_->launch(k_ml_contract, n, C, a);
      d_->launch(k_ml_scale, n, C, a);
      if (I.density) {
        lap("back, start");
        const std::vector<double>& dDensity = L.dDensity;
        float* v = back_.host(*d_, size_t(n));
        d_->download(v, dDens_.get(), size_t(n) * 4);
        lap("back, waiting");
#pragma omp parallel for schedule(static)
        for (int e = 0; e < ne; ++e) along[size_t(e)] += double(v[edges[size_t(e)].to]) * dDensity[size_t(e)];
        lap("density");
      }
      if (!I.residual) {
        bySpecies(of, [&](size_t k) { for (int l = 0; l <= m.lMax; ++l) mul(1, 0, L.skip[size_t(l)][k].get(), C, C, C, dMsg + l * l * C, C, nlm, B_.get() + l * l * C, C, nlm, 2 * l + 1, of[k].n, of[k].list.get()); });
        dMsg = B_.get();
      }
      for (int l = 0, at = 0; l <= m.lMax; at += I.copies[size_t(l)] * (2 * l + 1), ++l)
        for (int k = 0; k < I.copies[size_t(l)]; ++k)
          mul(1, 0, L.linear[size_t(l)].get() + k * C * C, C, C, C, dMsg + l * l * C, C, nlm, A_.get() + (at + k * (2 * l + 1)) * C, C, cols, 2 * l + 1, n);
      if (t == 0) {
        d_->zero(V_.get(), size_t(groups) * size_t(cols * C) * 4); d_->zero(S_.get(), size_t(groups) * size_t(nlm * K) * 4);
        d_->launch(k_ml_spread, n, C, a);
        for (const Path& p : I.paths) mul(1, 1, a.W + p.weight * C, K, C, int(I.net.w.back().rows()), a.V + columnOf(I, p) * C, C, cols, a.S + p.l2 * p.l2 * K, K, nlm, 2 * p.l2 + 1, groups);
        a.tileAtom = groupOfEdge;
        d_->launch(k_ml_sums_back, ne, std::max(K, 17), a);
      } else {
        d_->zero(dSent_.get(), N * size_t(nIn) * 4);
        d_->launch(k_ml_gather_back, (tiles + ML_TILES - 1) / ML_TILES, C / 8 * ML_TILES, a);
        d_->launch(k_ml_couple, edgeBlocks(64), 64, a);
        for (int l = 0; l <= I.lIn; ++l) mul(1, 1, L.up[size_t(l)].get(), C, C, C, dSent_.get() + l * l * C, C, nIn, dIn.get() + l * l * C, C, nIn, 2 * l + 1, n);
        std::swap(dOut, dIn);
      }
    }
    lap("back, start");
    float *dy = back_.host(*d_, E * size_t(nlm)), *dr = backR_.host(*d_, E);
    d_->download(dr, radial_.get(), E * 4);
    lap("back, waiting");
    d_->download(dy, dY_.get(), E * size_t(nlm) * 4);
    lap("download");
    // dE/dr of every edge, added in double precision: the forces sum to zero.
    double virial[9] = {};
    std::vector<double> force(3 * size_t(n), 0.0);
#pragma omp parallel
    {
      std::vector<double> F(force.size(), 0.0);  // on the heap: the stack of a thread is small
      double w[9] = {};
#pragma omp for schedule(static)
      for (int i = 0; i < n; ++i)
        for (size_t e = size_t(first[size_t(i)]); e < size_t(first[size_t(i) + 1]); ++e) {
          double y[kNumLm], grad[kNumLm][3], q[3];
          const Edge& g = edges[e];
          harmonics(m.lMax, g.r, y, grad);
          const double d = (along[e] + dr[e]) / r[e];
          for (size_t k = 0; k < 3; ++k) q[k] = d * g.r[k];
          for (int j = 0; j < nlm; ++j) for (size_t k = 0; k < 3; ++k) q[k] += double(dy[e * size_t(nlm) + size_t(j)]) * grad[j][k];
          for (size_t k = 0; k < 9; ++k) w[k] += g.r[k / 3] * q[k % 3];
          for (size_t k = 0; k < 3; ++k) { F[3 * size_t(i) + k] -= q[k]; F[3 * size_t(g.from) + k] += q[k]; }
        }
#pragma omp critical(ecceml_card_forces)
      {
        for (size_t k = 0; k < F.size(); ++k) force[k] += F[k];
        for (size_t k = 0; k < 9; ++k) virial[k] += w[k];
      }
    }
    res.forces.resize(size_t(n));
    for (size_t i = 0; i < size_t(n); ++i) for (size_t k = 0; k < 3; ++k) res.forces[i][k] = m.scale * force[3 * i + k];
    lap("forces");
    if (s.periodic[0] && s.periodic[1] && s.periodic[2]) {
      const auto& h = s.cell;
      const double vol = std::abs(h[0][0] * (h[1][1] * h[2][2] - h[1][2] * h[2][1]) + h[0][1] * (h[1][2] * h[2][0] - h[1][0] * h[2][2]) + h[0][2] * (h[1][0] * h[2][1] - h[1][1] * h[2][0]));
      for (size_t i = 0; i < 3; ++i) for (size_t k = 0; k < 3; ++k) res.stress[i][k] = m.scale * 0.5 * (virial[3 * i + k] + virial[3 * k + i]) / vol;
    }
    for (const auto& f : res.forces) for (double v : f) if (!std::isfinite(v)) notFinite();
    return res;
  }

 private:
  [[noreturn]] static void notFinite() {
    throw std::runtime_error("The model gives an energy, a force or a stress that is not a number for this structure. Check the distances between the atoms.");
  }
  template <class F> static void bySpecies(const std::vector<Batch>& of, const F& f) { for (size_t k = 0; k < of.size(); ++k) if (of[k].n) f(k); }
  Buffer<float> send(const Mat& w) { Buffer<float> b; const Eigen::MatrixXf f = w.cast<float>(); b.put(*d_, f.data(), size_t(f.size())); return b; }
  const float* identity(int C) { if (!one_.get()) one_ = send(Mat::Identity(C, C)); return one_.get(); }
  // Y = A X or A^T X, or added; groups of w columns, sx and sy columns apart.
  void mul(int trans, int add, const float* A, int rows, int inner, int lda, const float* x, int ldx, int sx, float* y, int ldy, int sy, int w, int groups, const int* list = nullptr) {
    const GemmArgs g{A, x, y, list, rows, inner, w, groups, lda, ldx, ldy, sx, sy, trans, add};
    d_->launch(k_gpu_gemm, GEMM_BLOCKS(rows, w * groups), GEMM_THREADS, g);
  }
  // Hidden functions of every edge and their derivative.
  void radial(Layer& L, MlArgs a, const float* b, const float* db, int ne, int nb) {
    const auto& w = m_->interactions[size_t(&L - layer_.data())].net.w;
    const float *x = b, *dx = db;
    int in = nb;
    for (size_t l = 0; l + 1 < w.size(); ++l) {
      const bool last = l + 2 == w.size();
      const int out = int(w[l].rows());
      float *h = (last ? L.H : hidden_[l % 2]).need(*d_, size_t(ne) * size_t(out) + 1), *dh = (last ? L.dH : dHidden_[l % 2]).need(*d_, size_t(ne) * size_t(out) + 1);
      mul(0, 0, L.net[l].get(), out, in, out, x, in, 1, h, out, 1, 1, ne);
      mul(0, 0, L.net[l].get(), out, in, out, dx, in, 1, dh, out, 1, 1, ne);
      a.H = h; a.dH = dh; a.K = out; a.back = last;
      const int per = std::max(1, 128 / out);
      d_->launch(k_ml_activate, (ne + per - 1) / per, per * out, a);
      x = h; dx = dh; in = out;
    }
  }
  int species(int z) {
    const auto it = used_.find(z);
    if (it != used_.end()) return it->second;
    const int e = m_->elementOf(z);
    if (e < 0) throw std::runtime_error("The model has no parameters for the element with atomic number " + std::to_string(z) + ".");
    const int k = int(used_.size());
    used_[z] = k;
    for (size_t t = 0; t < layer_.size(); ++t) {
      Layer& L = layer_[t];
      const auto& skip = m_->interactions[t].skip;
      for (size_t l = 0; l < skip.size(); ++l) L.skip[l].push_back(send(skip[l][size_t(e)]));
      Fv all(size_t(k + 1) * size_t(L.a.entries) * size_t(L.a.C));
      for (const auto& u : used_) {
        const Mat& c = m_->products[t].contraction.coef[size_t(m_->elementOf(u.first))];
        std::copy(c.data(), c.data() + c.size(), &all[size_t(u.second) * size_t(c.size())]);
      }
      d_->wait();
      L.coef.put(*d_, all);
    }
    return k;
  }

  std::shared_ptr<const Model> m_;
  std::unique_ptr<Device> d_;  // before every buffer: they give their memory back to it
  std::string name_;
  std::vector<Layer> layer_;
  std::map<int, int> used_;
  NeighbourList list_;
  std::vector<double> r_, pairD_;
  std::vector<int> sameSpecies_;  // of the features on the card
  std::vector<Batch> of_;
  std::vector<Buffer<float>> feats_;
  eccegpu::Sent<int> species_, from_, groupEdge_, firstGroup_, groupSpecies_, tileEdge_, tileCount_, tileAtom_, groupOf_;
  eccegpu::Sent<float> Y_, basis_, dBasis_, cut_, dCut_, back_, backR_;
  Buffer<float> fixed_, A_, B_, S_, V_, dMsg_, dG_, dY_, radial_, dDens_, dSent_, scalars_, one_, hidden_[2], dHidden_[2], dOut_, dIn_;
  // ECCE_GPU_PARTS=1: where a call spends its time, for developers.
  void lap(const char* part) {
    if (!parts_) return;
    const auto now = std::chrono::steady_clock::now();
    if (std::strcmp(part, "begin")) spent_[part] += std::chrono::duration<double>(now - lap_).count(); else ++calls_;
    lap_ = now;
  }
  const bool parts_ = std::getenv("ECCE_GPU_PARTS") != nullptr;
  std::chrono::steady_clock::time_point lap_;
  std::map<std::string, double> spent_;
  int calls_ = 0;
};
}  // namespace

std::unique_ptr<Evaluator> createOnCard(std::shared_ptr<const Model> m, bool host) { return std::make_unique<OnCard>(std::move(m), host); }
}  // namespace eccml
