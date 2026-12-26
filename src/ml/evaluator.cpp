#include "evaluator.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <map>
#include <stdexcept>

#include "kernels.hpp"
#include "parts.hpp"
#include "published.hpp"
#include "so3.hpp"
#ifdef _OPENMP
#include <omp.h>
#endif

namespace eccml {

// 1 at 0, 0 with two derivatives at the cutoff.
void envelope(double r, double rc, double p, double& f, double& df) {
  if (r >= rc) { f = df = 0; return; }
  const double x = r / rc, a = (p + 1) * (p + 2) / 2, b = p * (p + 2), c = p * (p + 1) / 2, xp = std::pow(x, p - 1);
  f = 1 - xp * x * (a - x * (b - c * x));
  df = -xp * (a * p - x * (b * (p + 1) - c * (p + 2) * x)) / rc;
}

// Half of the ZBL energy of a pair, as the model counts every pair twice.
void repulsion(const Model& m, int zi, int zj, double r, double& e, double& de) {
  const double a = m.zblPrefactor * 0.529 / (std::pow(zi, m.zblExp) + std::pow(zj, m.zblExp));
  static const double k[4] = {3.2, 0.9423, 0.4028, 0.2016};
  double phi = 0, dphi = 0, f, df;
  for (int n = 0; n < 4; ++n) { const double t = m.zblC[n] * std::exp(-k[n] * r / a); phi += t; dphi -= t * k[n] / a; }
  envelope(r, m.covalentRadii[size_t(zi)] + m.covalentRadii[size_t(zj)], m.zblPower, f, df);
  const double q = 0.5 * 14.3996 * zi * zj / r;
  e = q * phi * f;
  de = q * (dphi * f + phi * df - phi * f / r);
}

double readout(const Readout& R, const Vec& x, Vec* grad) {
  if (R.linear.size() > 0) { if (grad) *grad = R.linear; return R.linear.dot(x); }
  const Vec y = R.hidden * x;
  const Eigen::ArrayXd g = 1 / (1 + (-y.array()).exp());
  if (grad) *grad = R.hidden.transpose() * (R.out.array() * R.gain * g * (1 + y.array() * (1 - g))).matrix();
  return R.out.dot((R.gain * y.array() * g).matrix());
}

namespace {

double dot(const double* a, const double* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

std::array<double, 3> cross(const std::array<double, 3>& a, const std::array<double, 3>& b) {
  return {{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}};
}

template <class Real>
class Engine : public Evaluator {
  using M = Eigen::Matrix<Real, Eigen::Dynamic, Eigen::Dynamic>;
  using V = Eigen::Matrix<Real, Eigen::Dynamic, 1>;
  using In = Eigen::Ref<const M, 0, Eigen::OuterStride<>>;
  using Out = Eigen::Ref<M, 0, Eigen::OuterStride<>>;
  using K = Kernels<Real>;

  struct Net { std::vector<M> w; Real gain; };
  struct Layer {
    std::vector<M> up, linear;
    std::vector<std::vector<M>> skip;  // [l][species in use]
    std::vector<M> coef, out;
    std::vector<int> offset;           // first column of each l in the product's output, per copy
    Net net;
    int columns = 0;
    // The paths and monomials of the model, flat for the kernels.
    std::vector<std::vector<typename K::Term>> terms;
    std::vector<typename K::Path> paths;
    std::vector<typename K::Mono> monos;
  };
  // What the way back needs from a layer.
  struct Tape {
    M hidden, dHidden;                 // last hidden layer of the radial network, per edge
    M features;                        // linear_up of the layer's input, C x lm x atom
    M message;                         // C x lm x atom, input of the contraction
    std::vector<Real> norm;            // 1 / (1 + density)
    std::vector<Real> dDensity;        // per edge
  };
  // One thread's share of the gradient, and its scratch space.
  struct Work {
    std::vector<std::array<double, 3>> dx;  // dE/dx
    double virial[9] = {};
    M dSent;                           // dE/d(features of the senders)
    M dMsg, dA, dR, dH;
    char apart[128];                   // no cache line shared with the next thread's
  };

 public:
  Engine(std::shared_ptr<const Model> m, bool baseline) : m_(std::move(m)), k_(kernels<Real>(baseline)) {
    for (const Interaction& I : m_->interactions) {
      Layer L;
      for (const Mat& w : I.up) L.up.push_back(w.cast<Real>());
      for (const Mat& w : I.linear) L.linear.push_back(w.cast<Real>());
      for (const Mat& w : I.net.w) L.net.w.push_back(w.cast<Real>());
      L.net.gain = Real(I.net.gain);
      for (int l = 0; l <= m_->lMax; ++l) { L.offset.push_back(L.columns); L.columns += I.copies[size_t(l)] * (2 * l + 1); }
      for (const Path& p : I.paths) {
        std::vector<typename K::Term> v;
        for (const auto& q : p.terms) v.push_back({q.m1, q.m2, q.m3, Real(q.c)});
        L.terms.push_back(std::move(v));
        L.paths.push_back({p.l1, p.l2, p.l3, p.weight, L.offset[size_t(p.l3)] + p.slot * (2 * p.l3 + 1), int(p.terms.size()), L.terms.back().data()});
      }
      layer_.push_back(std::move(L));
    }
    for (size_t k = 0; k < layer_.size(); ++k) {
      for (const Mat& w : m_->products[k].linear) layer_[k].out.push_back(w.cast<Real>());
      for (const auto& q : m_->products[k].contraction.monos) layer_[k].monos.push_back({q.a, q.b, q.c, q.first, int(q.lm.size()), q.lm.data()});
    }
  }

  const char* simd() const override { return k_.name; }

  Result compute(const Structure& s, bool gradient, const Trace& trace) override {
    const Model& m = *m_;
    const int n = static_cast<int>(s.z.size()), C = m.channels, nlm = (m.lMax + 1) * (m.lMax + 1);
    std::vector<int> el(size_t(n), 0);
    for (int i = 0; i < n; ++i) if ((el[size_t(i)] = species(s.z[size_t(i)])) < 0)
      throw std::runtime_error("The model has no parameters for the element with atomic number " + std::to_string(s.z[size_t(i)]) + ".");
    const std::vector<Edge>& edges = list_.update(s, m.rMax);
    const int ne = static_cast<int>(edges.size());
    const std::vector<int>& first = list_.first();

    // Geometry of every edge.
    std::vector<double> r(static_cast<size_t>(ne)), pairD(static_cast<size_t>(ne), 0.0), pairE(size_t(n), 0.0);
    M Y(nlm, ne), basis(m.numBasis, ne), dBasis(m.numBasis, ne);
    std::vector<double> dY(gradient ? size_t(ne) * size_t(nlm) * 3 : 0);
    std::vector<Real> cut(m.cutoffOnBasis ? 0 : size_t(ne)), dCut(cut.size());
#pragma omp parallel for schedule(static)
    for (int e = 0; e < ne; ++e) {
      const Edge& g = edges[size_t(e)];
      const int zi = s.z[size_t(g.to)], zj = s.z[size_t(g.from)];
      r[size_t(e)] = std::sqrt(dot(g.r, g.r));
      double y[kNumLm], b[kMaxBasis], db[kMaxBasis];
      harmonics(m.lMax, g.r, y, gradient ? reinterpret_cast<double(*)[3]>(&dY[size_t(e) * size_t(nlm) * 3]) : nullptr);
      for (int k = 0; k < nlm; ++k) Y(k, e) = Real(y[k]);
      radialBasis(m, zi, zj, r[size_t(e)], b, db);
      for (int k = 0; k < m.numBasis; ++k) { basis(k, e) = Real(b[k]); dBasis(k, e) = Real(db[k]); }
      if (!m.cutoffOnBasis) { double f, df; envelope(r[size_t(e)], m.rMax, m.cutoffPower, f, df); cut[size_t(e)] = Real(f); dCut[size_t(e)] = Real(df); }
    }
    if (m.zbl)
#pragma omp parallel for schedule(static)
      for (int i = 0; i < n; ++i)
        for (int e = first[size_t(i)]; e < first[size_t(i) + 1]; ++e) {
          double v;
          repulsion(m, s.z[size_t(i)], s.z[size_t(edges[size_t(e)].from)], r[size_t(e)], v, pairD[size_t(e)]);
          pairE[size_t(i)] += v;
        }

#ifdef _OPENMP
    std::vector<Work> work(gradient ? size_t(omp_get_max_threads()) : 1);
#else
    std::vector<Work> work(1);
#endif
    if (gradient) for (Work& w : work) w.dx.assign(size_t(n), {{0, 0, 0}});
    // dE/dr of every edge, without the factor "scale".
    const auto along = [&](Work& w, int e, const double g[3]) {
      const Edge& q = edges[size_t(e)];
      for (size_t a = 0; a < 3; ++a) {
        w.dx[size_t(q.to)][a] += g[a];
        w.dx[size_t(q.from)][a] -= g[a];
        for (size_t b = 0; b < 3; ++b) w.virial[3 * a + b] += q.r[a] * g[b];
      }
    };
    if (gradient && m.zbl)
      for (int e = 0; e < ne; ++e) {
        const double d = pairD[size_t(e)] / r[size_t(e)], *q = edges[size_t(e)].r;
        const double g[3] = {d * q[0], d * q[1], d * q[2]};
        along(work[0], e, g);
      }

    Result res;
    res.atomEnergy.assign(size_t(n), 0.0);
    std::vector<Tape> tape(layer_.size());
    std::vector<M> feats;  // input of every layer, and the last output
    {
      M x(C, n);
      for (int i = 0; i < n; ++i) x.col(i) = m.embedding.col(m.elementOf(s.z[size_t(i)])).template cast<Real>();
      feats.push_back(std::move(x));
    }
    if (trace) tell(trace, "pair", pairE);

    // The way back through layer t for one atom: from dE/d(its output) to the
    // edges that end on it, to its own input, and to its senders' features.
    const auto back = [&](size_t t, int i, const M& dOut, const M& R, M& dIn, Work& w) {
      const Interaction& I = m.interactions[t];
      const Product& P = m.products[t];
      const Layer& L = layer_[t];
      const Tape& T = tape[t];
      const size_t sp = size_t(el[size_t(i)]);
      const int nIn = (I.lIn + 1) * (I.lIn + 1), e0 = first[size_t(i)], deg = first[size_t(i) + 1] - e0;
      const Real* message = T.message.data() + Eigen::Index(i) * nlm * C;
      M dB = M::Zero(C, dOut.cols());
      for (int l = 0; l <= P.lOut; ++l) {
        add(1, L.out[size_t(l)], dOut.middleCols(l * l, 2 * l + 1), dB.middleCols(l * l, 2 * l + 1));
        if (t > 0 && I.residual && l <= I.lSkip)
          add(1, L.skip[size_t(l)][sp], dOut.middleCols(l * l, 2 * l + 1), dIn.middleCols(Eigen::Index(i) * nIn + l * l, 2 * l + 1));
      }
      if (deg == 0) return;
      w.dMsg.setZero(C, nlm);
      k_.contractBack(C, int(L.monos.size()), L.monos.data(), L.coef[sp].data(), message, dB.data(), w.dMsg.data());
      // message is linear in the factor 1 / (1 + density).
      const Real dDens = I.density ? -T.norm[size_t(i)] * Eigen::Map<const M>(message, C, nlm).cwiseProduct(w.dMsg).sum() : Real(0);
      w.dA.setZero(C, L.columns);
      for (int l = 0; l <= m.lMax; ++l) {
        M d = w.dMsg.middleCols(l * l, 2 * l + 1) * T.norm[size_t(i)];
        if (!I.residual) { M q = M::Zero(C, 2 * l + 1); add(1, L.skip[size_t(l)][sp], d, q); d.swap(q); }
        for (int k = 0; k < I.copies[size_t(l)]; ++k)
          add(1, L.linear[size_t(l)].middleCols(k * C, C), d, w.dA.middleCols(L.offset[size_t(l)] + k * (2 * l + 1), 2 * l + 1));
      }
      const auto toEdge = [&](int e, double d, const Real* dy) {
        if (I.density) d += dDens * T.dDensity[size_t(e)];
        d /= r[size_t(e)];
        const double *q = edges[size_t(e)].r, *grad = &dY[size_t(e) * size_t(nlm) * 3];
        double g[3] = {d * q[0], d * q[1], d * q[2]};
        for (int a = 0; a < nlm; ++a) for (int b = 0; b < 3; ++b) g[b] += double(dy[a]) * grad[3 * a + b];
        along(w, e, g);
      };
      if (t == 0 && I.lIn == 0) {
        bySpecies(edges, el, e0, deg, [&](const std::vector<int>& list) {
          const int k = int(list.size());
          const Real* f = &T.features(0, edges[size_t(list[0])].from);
          M Q = M::Zero(L.net.w.back().cols(), nlm), H(Q.rows(), k), dH(Q.rows(), k), G = M::Zero(nlm, k), dG = G;
          for (const auto& p : L.paths) {
            M u = M::Zero(C, 2 * p.l2 + 1);
            for (int a = 0; a < p.nTerms; ++a) u.col(p.terms[a].m2) += p.terms[a].c * w.dA.col(p.column + p.terms[a].m3).cwiseProduct(Eigen::Map<const V>(f, C));
            add(1, L.net.w.back().middleRows(p.weight * C, C), u, Q.middleCols(p.l2 * p.l2, 2 * p.l2 + 1));
          }
          for (int a = 0; a < k; ++a) { H.col(a) = T.hidden.col(list[size_t(a)]); dH.col(a) = T.dHidden.col(list[size_t(a)]); }
          add(1, Q, H, G);
          add(1, Q, dH, dG);
          for (int a = 0; a < k; ++a) toEdge(list[size_t(a)], dG.col(a).dot(Y.col(list[size_t(a)])), &G(0, a));
        });
        return;
      }
      w.dR.setZero(R.rows(), deg);
      std::vector<std::array<Real, kNumLm>> dy(static_cast<size_t>(deg));
      for (int k = 0; k < deg; ++k) {
        const Eigen::Index from = Eigen::Index(edges[size_t(e0 + k)].from) * nIn;
        dy[size_t(k)].fill(0);
        k_.gatherBack(C, int(L.paths.size()), L.paths.data(), &T.features(0, from), &Y(0, e0 + k), &R(0, k), w.dA.data(), &w.dR(0, k), dy[size_t(k)].data(), t > 0 ? &w.dSent(0, from) : nullptr);
      }
      w.dH.setZero(L.net.w.back().cols(), deg);
      add(1, L.net.w.back(), w.dR, w.dH);
      for (int k = 0; k < deg; ++k) toEdge(e0 + k, w.dH.col(k).dot(T.dHidden.col(e0 + k)), dy[size_t(k)].data());
    };
    // Sum over the threads, and through the linear layer on the features.
    const auto collect = [&](size_t t, M& dIn) {
      const Interaction& I = m.interactions[t];
      const int nIn = (I.lIn + 1) * (I.lIn + 1);
#pragma omp parallel for schedule(static)
      for (int i = 0; i < n; ++i) {
        M d = M::Zero(C, nIn);
        for (const Work& w : work) if (w.dSent.size() > 0) d += w.dSent.middleCols(Eigen::Index(i) * nIn, nIn);
        for (int l = 0; l <= I.lIn; ++l)
          add(1, layer_[t].up[size_t(l)], d.middleCols(l * l, 2 * l + 1), dIn.middleCols(Eigen::Index(i) * nIn + l * l, 2 * l + 1));
      }
    };
    const auto mine = [&]() -> Work& {
#ifdef _OPENMP
      return work[size_t(omp_get_thread_num())];
#else
      return work[0];
#endif
    };
    const size_t last = layer_.size() - 1;
    M dIn;                 // dE/d(input) of the layer handled last
    std::vector<M> dRead(layer_.size());  // d(readout)/d(scalar output), C x atom

    for (size_t t = 0; t < layer_.size(); ++t) {
      const Interaction& I = m.interactions[t];
      const Product& P = m.products[t];
      const Layer& L = layer_[t];
      Tape& T = tape[t];
      radialNetwork(L.net, basis, dBasis, T.hidden, T.dHidden);
      if (!m.cutoffOnBasis)
#pragma omp parallel for schedule(static)
        for (int e = 0; e < ne; ++e) {
          T.dHidden.col(e) = T.dHidden.col(e) * cut[size_t(e)] + T.hidden.col(e) * dCut[size_t(e)];
          T.hidden.col(e) *= cut[size_t(e)];
        }
      T.norm.assign(size_t(n), Real(1 / I.neighbours));
      if (I.density) density(I, basis, dBasis, cut, dCut, first, T);

      const int nIn = (I.lIn + 1) * (I.lIn + 1), nOut = (P.lOut + 1) * (P.lOut + 1);
      const M& X = feats[t];
      T.features.resize(C, Eigen::Index(nIn) * n);
      T.message.resize(C, Eigen::Index(nlm) * n);
      M out(C, Eigen::Index(nOut) * n);
      std::vector<double> ro(size_t(n), 0.0);
      if (gradient) dRead[t].resize(C, n);
      const bool turn = gradient && t == last;  // the last layer goes back at once, its radial weights are at hand
      if (turn && t > 0) dIn.setZero(C, Eigen::Index(nIn) * n);
#pragma omp parallel
      {
        if (turn && t > 0) mine().dSent.setZero(C, Eigen::Index(nIn) * n);
        M A(C, L.columns), R, B(C, nOut);
#pragma omp for schedule(static)
        for (int i = 0; i < n; ++i) {
          T.features.middleCols(Eigen::Index(i) * nIn, nIn).setZero();
          for (int l = 0; l <= I.lIn; ++l)
            add(0, L.up[size_t(l)], X.middleCols(Eigen::Index(i) * nIn + l * l, 2 * l + 1), T.features.middleCols(Eigen::Index(i) * nIn + l * l, 2 * l + 1));
        }
#pragma omp for schedule(static)
        for (int i = 0; i < n; ++i) {
          const int e0 = first[size_t(i)], deg = first[size_t(i) + 1] - e0;
          A.setZero();
          const bool sums = t == 0 && I.lIn == 0;
          if (sums) gatherSums(L, T, Y, edges, el, e0, deg, A);
          else weights(L, T, e0, deg, R);
          if (!sums) for (int k = 0; k < deg; ++k) k_.gather(C, int(L.paths.size()), L.paths.data(), &T.features(0, Eigen::Index(edges[size_t(e0 + k)].from) * nIn), &Y(0, e0 + k), &R(0, k), A.data());
          for (int l = 0; l <= m.lMax; ++l) {
            auto msg = T.message.middleCols(Eigen::Index(i) * nlm + l * l, 2 * l + 1);
            const M x = mix(L, I, l, A) * T.norm[size_t(i)];
            if (I.residual) msg = x; else { msg.setZero(); add(0, L.skip[size_t(l)][size_t(el[size_t(i)])], x, msg); }
          }
          B.setZero();
          k_.contract(C, int(L.monos.size()), L.monos.data(), L.coef[size_t(el[size_t(i)])].data(), T.message.data() + Eigen::Index(i) * nlm * C, B.data());
          for (int l = 0; l <= P.lOut; ++l) {
            auto o = out.middleCols(Eigen::Index(i) * nOut + l * l, 2 * l + 1);
            o.setZero();
            add(0, L.out[size_t(l)], B.middleCols(l * l, 2 * l + 1), o);
            if (I.residual && l <= I.lSkip) add(0, L.skip[size_t(l)][size_t(el[size_t(i)])], X.middleCols(Eigen::Index(i) * nIn + l * l, 2 * l + 1), o);
          }
          Vec g;
          ro[size_t(i)] = readout(m.readouts[t], out.col(Eigen::Index(i) * nOut).template cast<double>(), gradient ? &g : nullptr);
          if (gradient) dRead[t].col(i) = g.template cast<Real>();
          if (turn) {
            M dOut = M::Zero(C, nOut);
            dOut.col(0) = dRead[t].col(i);
            back(t, i, dOut, R, dIn, mine());
          }
        }
      }
      if (turn && t > 0) collect(t, dIn);
      if (trace) { tell(trace, "message" + std::to_string(t + 1), T.message); tell(trace, "features" + std::to_string(t + 1), out); }
      if (trace) tell(trace, "readout" + std::to_string(t + 1), ro);
      for (int i = 0; i < n; ++i) res.atomEnergy[size_t(i)] += ro[size_t(i)];
      feats.push_back(std::move(out));
    }
    for (int i = 0; i < n; ++i) {
      double& e = res.atomEnergy[size_t(i)];
      e = m.e0[size_t(m.elementOf(s.z[size_t(i)]))] + m.scale * (e + pairE[size_t(i)]) + m.shift;
      res.energy += e;
    }
    if (!gradient) { finite(res); return res; }

    for (size_t t = last; t-- > 0;) {
      const int nIn = (m.interactions[t].lIn + 1) * (m.interactions[t].lIn + 1), nOut = (m.products[t].lOut + 1) * (m.products[t].lOut + 1);
      M before;
      if (t > 0) before.setZero(C, Eigen::Index(nIn) * n);
#pragma omp parallel
      {
        Work& w = mine();
        if (t > 0) w.dSent.setZero(C, Eigen::Index(nIn) * n);
        M R, dOut;
#pragma omp for schedule(static)
        for (int i = 0; i < n; ++i) {
          const int e0 = first[size_t(i)], deg = first[size_t(i) + 1] - e0;
          if (t > 0 || m.interactions[t].lIn > 0) weights(layer_[t], tape[t], e0, deg, R);
          dOut = dIn.middleCols(Eigen::Index(i) * nOut, nOut);
          dOut.col(0) += dRead[t].col(i);
          back(t, i, dOut, R, before, w);
        }
      }
      if (t > 0) collect(t, before);
      dIn = std::move(before);
    }
    res.forces.assign(size_t(n), {{0, 0, 0}});
    double virial[9] = {};
    for (const Work& w : work) {
      for (size_t i = 0; i < size_t(n); ++i) for (size_t a = 0; a < 3; ++a) res.forces[i][a] -= m.scale * w.dx[i][a];
      for (int k = 0; k < 9; ++k) virial[k] += w.virial[k];
    }
    if (s.periodic[0] && s.periodic[1] && s.periodic[2]) {
      const double vol = std::abs(dot(s.cell[0].data(), cross(s.cell[1], s.cell[2]).data()));
      for (size_t a = 0; a < 3; ++a) for (size_t b = 0; b < 3; ++b) res.stress[a][b] = m.scale * 0.5 * (virial[3 * a + b] + virial[3 * b + a]) / vol;
    }
    finite(res);
    return res;
  }

 private:
  static void finite(const Result& r) {
    bool good = std::isfinite(r.energy);
    for (const auto& f : r.forces) for (double v : f) good = good && std::isfinite(v);
    for (const auto& f : r.stress) for (double v : f) good = good && std::isfinite(v);
    if (!good) throw std::runtime_error("The model gives an energy, a force or a stress that is not a number for this structure. Check the distances between the atoms.");
  }

  // Y += A X, or A^T X.
  void add(int trans, const In& A, const In& X, Out Y) const {
    if (k_.gemm)
      k_.gemm(trans, int(Y.rows()), int(Y.cols()), int(X.rows()), A.data(), int(A.outerStride()), X.data(), int(X.outerStride()), Y.data(), int(Y.outerStride()));
    else if (trans) Y.noalias() += A.transpose() * X;
    else Y.noalias() += A * X;
  }

  // The radial weights of the edges of one atom.
  void weights(const Layer& L, const Tape& T, int e0, int deg, M& R) const {
    R.setZero(L.net.w.back().rows(), deg);
    if (deg > 0) add(0, L.net.w.back(), T.hidden.middleCols(e0, deg), R);
  }

  // f(edges of one atom that come from the same species), for every species.
  template <class F> static void bySpecies(const std::vector<Edge>& edges, const std::vector<int>& el, int e0, int deg, const F& f) {
    std::vector<std::vector<int>> list;
    for (int e = e0; e < e0 + deg; ++e) {
      const size_t sp = size_t(el[size_t(edges[size_t(e)].from)]);
      if (sp >= list.size()) list.resize(sp + 1);
      list[sp].push_back(e);
    }
    for (const auto& v : list) if (!v.empty()) f(v);
  }

  // The first layer's product.  All senders of a species have the same
  // features, so hidden functions x harmonics are summed over them first, and
  // the radial weights applied once per species instead of once per edge.
  void gatherSums(const Layer& L, const Tape& T, const M& Y, const std::vector<Edge>& edges, const std::vector<int>& el, int e0, int deg, M& A) const {
    const int C = m_->channels, nlm = int(Y.rows());
    bySpecies(edges, el, e0, deg, [&](const std::vector<int>& list) {
      M H(T.hidden.rows(), Eigen::Index(list.size())), y(Eigen::Index(list.size()), nlm), sum = M::Zero(H.rows(), nlm);
      for (size_t k = 0; k < list.size(); ++k) { H.col(Eigen::Index(k)) = T.hidden.col(list[k]); y.row(Eigen::Index(k)) = Y.col(list[k]).transpose(); }
      add(0, H, y, sum);
      const auto f = T.features.col(edges[size_t(list[0])].from);
      for (const auto& p : L.paths) {
        M v = M::Zero(C, 2 * p.l2 + 1);
        add(0, L.net.w.back().middleRows(p.weight * C, C), sum.middleCols(p.l2 * p.l2, 2 * p.l2 + 1), v);
        for (int a = 0; a < p.nTerms; ++a) A.col(p.column + p.terms[a].m3) += p.terms[a].c * v.col(p.terms[a].m2).cwiseProduct(f);
      }
    });
  }

  // The species of an atomic number; its matrices are made at first use.
  int species(int z) {
    const auto it = used_.find(z);
    if (it != used_.end()) return it->second;
    const int e = m_->elementOf(z);
    if (e < 0) return -1;
    for (size_t t = 0; t < layer_.size(); ++t) {
      const auto& skip = m_->interactions[t].skip;
      layer_[t].skip.resize(skip.size());
      for (size_t l = 0; l < skip.size(); ++l) layer_[t].skip[l].push_back(skip[l][size_t(e)].template cast<Real>());
      layer_[t].coef.push_back(m_->products[t].contraction.coef[size_t(e)].template cast<Real>());
    }
    const int k = static_cast<int>(used_.size());
    return used_[z] = k;
  }

  template <class A> static void tell(const Trace& t, const std::string& name, const A& a) {
    std::vector<double> v(static_cast<size_t>(a.size()));
    for (size_t k = 0; k < v.size(); ++k) v[k] = static_cast<double>(a.data()[k]);
    t(name, v);
  }

  void radialNetwork(const Net& net, const M& b, const M& db, M& h, M& dh) const {
    const Eigen::Index ne = b.cols(), block = 64;
    const size_t hidden = net.w.size() - 1;
    h.resize(net.w[hidden].cols(), ne);
    dh.resize(net.w[hidden].cols(), ne);
#pragma omp parallel for schedule(static)
    for (Eigen::Index at = 0; at < ne; at += block) {
      const Eigen::Index k = std::min(block, ne - at);
      M x = b.middleCols(at, k), dx = db.middleCols(at, k);
      for (size_t l = 0; l < hidden; ++l) {
        M y = M::Zero(net.w[l].rows(), k), dy = y;
        add(0, net.w[l], x, y);
        add(0, net.w[l], dx, dy);
        const auto g = (Real(1) / (Real(1) + (-y.array()).exp())).eval();
        x = (net.gain * y.array() * g).matrix();
        dx = (net.gain * dy.array() * g * (Real(1) + y.array() * (Real(1) - g))).matrix();
      }
      h.middleCols(at, k) = x;
      dh.middleCols(at, k) = dx;
    }
  }

  static void density(const Interaction& I, const M& b, const M& db, const std::vector<Real>& cut, const std::vector<Real>& dCut,
                      const std::vector<int>& first, Tape& T) {
    const V w = I.densityWeights.template cast<Real>();
    T.dDensity.resize(static_cast<size_t>(b.cols()));
    const int n = static_cast<int>(first.size()) - 1;
#pragma omp parallel for schedule(static)
    for (int i = 0; i < n; ++i) {
      Real sum = 0;
      for (int e = first[size_t(i)]; e < first[size_t(i) + 1]; ++e) {
        const Real q = w.dot(b.col(e)), dq = w.dot(db.col(e)), th = std::tanh(q * q);
        Real v = th, dv = (1 - th * th) * 2 * q * dq;
        if (!cut.empty()) { dv = dv * cut[size_t(e)] + v * dCut[size_t(e)]; v *= cut[size_t(e)]; }
        sum += v;
        T.dDensity[size_t(e)] = dv;
      }
      T.norm[size_t(i)] = 1 / (1 + sum);
    }
  }

  // The linear layer after the product, for one l.
  M mix(const Layer& L, const Interaction& I, int l, const M& A) const {
    const int C = m_->channels, w = 2 * l + 1;
    M r = M::Zero(C, w);
    for (int k = 0; k < I.copies[size_t(l)]; ++k)
      add(0, L.linear[size_t(l)].middleCols(k * C, C), A.middleCols(L.offset[size_t(l)] + k * w, w), r);
    return r;
  }

  std::shared_ptr<const Model> m_;
  const Kernels<Real>& k_;
  std::vector<Layer> layer_;
  NeighbourList list_;
  std::map<int, int> used_;
};

}  // namespace

// Closer than this (Angstrom) two atoms are one atom given twice.
constexpr double kTogether = 0.01;

void radialBasis(const Model& m, int zi, int zj, double r, double* b, double* db) {
  double x = r, dx = 1, f = 1, df = 0;
  if (m.agnesi) {
    const double r0 = 0.5 * (m.covalentRadii[size_t(zi)] + m.covalentRadii[size_t(zj)]), s = r / r0, k = m.agnesiQ - m.agnesiP;
    const double u = std::pow(s, m.agnesiQ), w = std::pow(s, k), h = m.agnesiA * u / (1 + w);
    const double dh = h * (m.agnesiQ - k * w / (1 + w)) / r;
    x = 1 / (1 + h);
    dx = -x * x * dh;
  }
  if (m.cutoffOnBasis) envelope(r, m.rMax, m.cutoffPower, f, df);
  for (int n = 0; n < m.numBasis; ++n) {
    const double w = m.besselWeights[n], sn = std::sin(w * x), v = m.besselPrefactor * sn / x;
    const double dv = m.besselPrefactor * (w * std::cos(w * x) - sn / x) / x * dx;
    b[n] = v * f;
    db[n] = dv * f + v * df;
  }
}

std::vector<Edge> neighbours(const Structure& s, double rc) {
  const int n = static_cast<int>(s.x.size());
  for (size_t i = 0; i < s.x.size(); ++i) for (double q : s.x[i])
    if (!(std::abs(q) < 1e6)) throw std::runtime_error("The position of atom " + std::to_string(i + 1) + " is not a number or is out of range.");
  for (size_t d = 0; d < 3; ++d) if (s.periodic[d]) for (double q : s.cell[d])
    if (!(std::abs(q) < 1e6)) throw std::runtime_error("The cell has a value that is not a number or is out of range.");
  std::array<std::array<double, 3>, 3> h = s.cell;
  // Directions without periodicity get a box that holds all atoms.
  for (int d = 0; d < 3; ++d) {
    if (s.periodic[size_t(d)]) {
      if (dot(h[size_t(d)].data(), h[size_t(d)].data()) < 1e-12) throw std::runtime_error("A periodic direction has no cell vector.");
      continue;
    }
    h[size_t(d)] = {{0, 0, 0}};
  }
  for (int d = 0; d < 3; ++d) {
    if (s.periodic[size_t(d)]) continue;
    const auto &a = h[size_t((d + 1) % 3)], &b = h[size_t((d + 2) % 3)];
    std::array<double, 3> v = cross(a, b);
    // Not both of the others are known yet: take the axis farthest from them.
    for (int k = 0; k < 3 && dot(v.data(), v.data()) < 1e-12; ++k) {
      std::array<double, 3> u{{0, 0, 0}};
      u[size_t((d + k) % 3)] = 1;
      for (const auto& w : {a, b}) if (const double q = dot(w.data(), w.data()); q > 0) {
        const double c = dot(u.data(), w.data()) / q;
        for (size_t j = 0; j < 3; ++j) u[j] -= c * w[j];
      }
      if (dot(u.data(), u.data()) > 0.1) v = u;
    }
    const double len = std::sqrt(dot(v.data(), v.data()));
    if (len < 1e-6) throw std::runtime_error("The cell vectors are not independent.");
    for (double& q : v) q /= len;
    double lo = 1e300, hi = -1e300;
    for (const auto& x : s.x) { const double q = dot(x.data(), v.data()); lo = std::min(lo, q); hi = std::max(hi, q); }
    for (double& q : v) q *= hi - lo + 1;
    h[size_t(d)] = v;
  }
  const auto c0 = cross(h[1], h[2]), c1 = cross(h[2], h[0]), c2 = cross(h[0], h[1]);
  const double vol = dot(h[0].data(), c0.data());
  if (std::abs(vol) < 1e-9) throw std::runtime_error("The cell vectors are not independent.");
  const std::array<std::array<double, 3>, 3> inv{{c0, c1, c2}};
  int bins[3], reach[3];
  double images = 1;
  for (int d = 0; d < 3; ++d) {
    const double height = std::abs(vol) / std::sqrt(dot(inv[size_t(d)].data(), inv[size_t(d)].data()));
    bins[d] = std::max(1, std::min(64, static_cast<int>(std::min(64.0, height / rc))));
    const double far = std::ceil(rc / (height / bins[d]) - 1e-12);
    if ((images *= s.periodic[size_t(d)] ? 2 * far + 1 : 1) > 1e6 || far > 1e6) throw std::runtime_error("The cell is too small or too flat for a calculation.");
    reach[d] = static_cast<int>(far);
  }
  // Fifty times the pairs of the densest matter: a damaged cell.
  if ((s.periodic[0] || s.periodic[1] || s.periodic[2]) && 4.19 * rc * rc * rc * n / std::abs(vol) > 50000) throw std::runtime_error("The atoms are packed too densely for a calculation. Check the cell.");
  std::vector<std::array<int, 3>> bin(static_cast<size_t>(n)), wrap(static_cast<size_t>(n));
  std::vector<std::vector<int>> in(size_t(bins[0]) * size_t(bins[1]) * size_t(bins[2]));
  const auto cellOf = [&](int a, int b, int c) { return (size_t(a) * size_t(bins[1]) + size_t(b)) * size_t(bins[2]) + size_t(c); };
  std::array<double, 3> origin{{0, 0, 0}};
  for (int d = 0; d < 3; ++d) if (!s.periodic[size_t(d)]) {
    double lo = 1e300;
    for (const auto& x : s.x) lo = std::min(lo, dot(x.data(), inv[size_t(d)].data()) / vol);
    origin[size_t(d)] = lo;
  }
  for (int i = 0; i < n; ++i) {
    for (int d = 0; d < 3; ++d) {
      double f = dot(s.x[size_t(i)].data(), inv[size_t(d)].data()) / vol - origin[size_t(d)];
      const double w = s.periodic[size_t(d)] ? std::floor(f) : 0;
      wrap[size_t(i)][size_t(d)] = static_cast<int>(w);
      bin[size_t(i)][size_t(d)] = std::max(0, std::min(bins[d] - 1, static_cast<int>((f - w) * bins[d])));
    }
    const auto& b = bin[size_t(i)];
    in[cellOf(b[0], b[1], b[2])].push_back(i);
  }
  std::vector<std::vector<Edge>> per(static_cast<size_t>(n));
  // No exception may leave a parallel loop: what goes wrong is told behind it.
  std::vector<int> same(static_cast<size_t>(n), -1);
  std::exception_ptr error;
#pragma omp parallel for schedule(dynamic, 16)
  for (int i = 0; i < n; ++i) try {
    int k[3], q[3], im[3];
    for (k[0] = -reach[0]; k[0] <= reach[0]; ++k[0]) for (k[1] = -reach[1]; k[1] <= reach[1]; ++k[1]) for (k[2] = -reach[2]; k[2] <= reach[2]; ++k[2]) {
      bool ok = true;
      for (int d = 0; d < 3; ++d) {
        const int a = bin[size_t(i)][size_t(d)] + k[d];
        im[d] = a >= 0 ? a / bins[d] : -((bins[d] - 1 - a) / bins[d]);
        q[d] = a - im[d] * bins[d];
        ok = ok && (s.periodic[size_t(d)] || im[d] == 0);
      }
      if (!ok) continue;
      for (int j : in[cellOf(q[0], q[1], q[2])]) {
        double v[3];
        for (size_t a = 0; a < 3; ++a) {
          v[a] = s.x[size_t(i)][a] - s.x[size_t(j)][a];
          for (size_t d = 0; d < 3; ++d) v[a] -= (im[d] + wrap[size_t(i)][d] - wrap[size_t(j)][d]) * h[d][a];
        }
        const double r2 = dot(v, v);
        if (r2 >= rc * rc) continue;
        if (r2 < kTogether * kTogether) {
          if (i != j || im[0] != 0 || im[1] != 0 || im[2] != 0) same[size_t(i)] = j;
          continue;
        }
        per[size_t(i)].push_back({i, j, {v[0], v[1], v[2]}});
      }
    }
  } catch (...) {
#pragma omp critical(ecceml_neighbours)
    error = std::current_exception();
  }
  if (error) std::rethrow_exception(error);
  for (int i = 0; i < n; ++i) if (const int j = same[size_t(i)]; j >= 0) {
    const auto atom = [&](int a) { return std::to_string(a + 1) + " (" + symbolOf(s.z[size_t(a)]) + ")"; };
    if (i == j) throw std::runtime_error("Atom " + atom(i) + " is at the same place as its own image: the cell is too small.");
    throw std::runtime_error("Atoms " + atom(i) + " and " + atom(j) + " are at the same place" +
                             (s.periodic[0] || s.periodic[1] || s.periodic[2] ? ", or one is a periodic image of the other" : "") + ". Remove one of them.");
  }
  std::vector<Edge> out;
  for (const auto& p : per) out.insert(out.end(), p.begin(), p.end());
  return out;
}

const std::vector<Edge>& NeighbourList::update(const Structure& s, double rc, const std::vector<int>* order) {
  constexpr double skin = 0.5;  // Angstrom
  const size_t n = s.x.size();
  const auto starts = [&](const std::vector<Edge>& v, std::vector<int>& first) {
    first.assign(n + 1, 0);
    for (const Edge& e : v) ++first[size_t(e.to) + 1];
    for (size_t i = 0; i < n; ++i) first[i + 1] += first[i];
  };
  const bool same = cutoff_ == rc && at_.z == s.z && at_.x.size() == n && at_.cell == s.cell && at_.periodic == s.periodic && (order ? *order : std::vector<int>()) == order_;
  bool near = same && wide_;
  std::vector<std::array<double, 3>> moved(near ? n : 0);
  for (size_t i = 0; i < n && near; ++i) {
    for (size_t k = 0; k < 3; ++k) moved[i][k] = s.x[i][k] - at_.x[i][k];
    near = dot(moved[i].data(), moved[i].data()) < 0.25 * skin * skin;  // false for a position that is not a number
  }
  if (!near) {
    // A structure seen once, or a cell that changes, has no use for the wide list.
    wide_ = false;
    bool wide = same;
    std::vector<Edge> found;
    if (wide) try {
      found = neighbours(s, rc + skin);
    } catch (const std::runtime_error&) { wide = false; }  // too dense for the wide list only, or refused below
    if (!wide) found = neighbours(s, rc);
    ++built;
    std::vector<Edge>& v = wide ? kept_ : edges_;
    v.swap(found);
    std::vector<int>& first = wide ? firstKept_ : first_;
    starts(v, first);
    if (order)
#pragma omp parallel for schedule(static)
      for (int i = 0; i < int(n); ++i) std::stable_sort(v.begin() + first[size_t(i)], v.begin() + first[size_t(i) + 1], [&](const Edge& p, const Edge& q) { return (*order)[size_t(p.from)] < (*order)[size_t(q.from)]; });
    at_ = s; cutoff_ = rc; order_ = order ? *order : std::vector<int>();
    if (!wide) return edges_;
    wide_ = true;
    moved.assign(n, {{0, 0, 0}});
  }
  // The distances of now, and those within the cutoff.
  const auto now = [&](const Edge& e, double* v) {
    for (size_t k = 0; k < 3; ++k) v[k] = e.r[k] + moved[size_t(e.to)][k] - moved[size_t(e.from)][k];
    return dot(v, v);
  };
  first_.assign(n + 1, 0);
  int together = 0;
#pragma omp parallel for schedule(static) reduction(+ : together)
  for (int i = 0; i < int(n); ++i)
    for (int e = firstKept_[size_t(i)]; e < firstKept_[size_t(i) + 1]; ++e) {
      double v[3];
      const double r2 = now(kept_[size_t(e)], v);
      first_[size_t(i) + 1] += r2 < rc * rc;
      together += r2 < kTogether * kTogether;
    }
  if (together) neighbours(s, rc);  // names the atoms
  for (size_t i = 0; i < n; ++i) first_[i + 1] += first_[i];
  edges_.resize(size_t(first_[n]));
#pragma omp parallel for schedule(static)
  for (int i = 0; i < int(n); ++i) {
    int to = first_[size_t(i)];
    for (int e = firstKept_[size_t(i)]; e < firstKept_[size_t(i) + 1]; ++e) {
      Edge g = kept_[size_t(e)];
      double v[3];
      if (now(g, v) >= rc * rc) continue;
      std::copy(v, v + 3, g.r);
      edges_[size_t(to++)] = g;
    }
  }
  return edges_;
}

std::unique_ptr<Evaluator> Evaluator::create(std::shared_ptr<const Model> m, bool single, bool baseline) {
  if (single) return std::make_unique<Engine<float>>(std::move(m), baseline);
  return std::make_unique<Engine<double>>(std::move(m), baseline);
}

}  // namespace eccml
