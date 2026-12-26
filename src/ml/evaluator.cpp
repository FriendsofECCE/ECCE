#include "evaluator.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

#include "so3.hpp"
#ifdef _OPENMP
#include <omp.h>
#endif

namespace eccml {
namespace {

// 1 at 0, 0 with two derivatives at the cutoff.
void envelope(double r, double rc, double p, double& f, double& df) {
  if (r >= rc) { f = df = 0; return; }
  const double x = r / rc, a = (p + 1) * (p + 2) / 2, b = p * (p + 2), c = p * (p + 1) / 2, xp = std::pow(x, p - 1);
  f = 1 - xp * x * (a - x * (b - c * x));
  df = -xp * (a * p - x * (b * (p + 1) - c * (p + 2) * x)) / rc;
}

double dot(const double* a, const double* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

std::array<double, 3> cross(const std::array<double, 3>& a, const std::array<double, 3>& b) {
  return {{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}};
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

template <class Real>
class Engine : public Evaluator {
  using M = Eigen::Matrix<Real, Eigen::Dynamic, Eigen::Dynamic>;
  using V = Eigen::Matrix<Real, Eigen::Dynamic, 1>;
  using Col = Eigen::Map<Eigen::Array<Real, Eigen::Dynamic, 1>>;

  struct Net { std::vector<M> w; Real gain; };
  struct Layer {
    std::vector<M> up, linear;
    std::vector<std::vector<M>> skip;  // [l][species in use]
    std::vector<M> coef, out;
    std::vector<int> offset;           // first column of each l in the product's output, per copy
    Net net;
    int columns = 0;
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
  };

 public:
  explicit Engine(std::shared_ptr<const Model> m) : m_(std::move(m)) {
    for (const Interaction& I : m_->interactions) {
      Layer L;
      for (const Mat& w : I.up) L.up.push_back(w.cast<Real>());
      for (const Mat& w : I.linear) L.linear.push_back(w.cast<Real>());
      for (const Mat& w : I.net.w) L.net.w.push_back(w.cast<Real>());
      L.net.gain = Real(I.net.gain);
      for (int l = 0; l <= m_->lMax; ++l) { L.offset.push_back(L.columns); L.columns += I.copies[size_t(l)] * (2 * l + 1); }
      layer_.push_back(std::move(L));
    }
    for (size_t k = 0; k < layer_.size(); ++k)
      for (const Mat& w : m_->products[k].linear) layer_[k].out.push_back(w.cast<Real>());
  }

  Result compute(const Structure& s, bool gradient, const Trace& trace) override {
    const Model& m = *m_;
    const int n = static_cast<int>(s.z.size()), C = m.channels, nlm = (m.lMax + 1) * (m.lMax + 1);
    std::vector<int> el(size_t(n), 0);
    for (int i = 0; i < n; ++i) if ((el[size_t(i)] = species(s.z[size_t(i)])) < 0)
      throw std::runtime_error("The model has no parameters for the element with atomic number " + std::to_string(s.z[size_t(i)]) + ".");
    const std::vector<Edge> edges = neighbours(s, m.rMax);
    const int ne = static_cast<int>(edges.size());
    std::vector<int> first(size_t(n) + 1, 0);
    for (const Edge& e : edges) ++first[size_t(e.to) + 1];
    for (int i = 0; i < n; ++i) first[size_t(i) + 1] += first[size_t(i)];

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
      double y[kNumLm], b[64], db[64];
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
      M dB(C, dOut.cols());
      for (int l = 0; l <= P.lOut; ++l) {
        dB.middleCols(l * l, 2 * l + 1).noalias() = L.out[size_t(l)].transpose() * dOut.middleCols(l * l, 2 * l + 1);
        if (t > 0 && I.residual && l <= I.lSkip)
          dIn.middleCols(Eigen::Index(i) * nIn + l * l, 2 * l + 1).noalias() += L.skip[size_t(l)][sp].transpose() * dOut.middleCols(l * l, 2 * l + 1);
      }
      if (deg == 0) return;
      w.dMsg.setZero(C, nlm);
      contractBack(P.contraction, L.coef[sp], message, dB, w.dMsg);
      // message is linear in the factor 1 / (1 + density).
      const Real dDens = I.density ? -T.norm[size_t(i)] * Eigen::Map<const M>(message, C, nlm).cwiseProduct(w.dMsg).sum() : Real(0);
      w.dA.resize(C, L.columns);
      for (int l = 0; l <= m.lMax; ++l) {
        M d = w.dMsg.middleCols(l * l, 2 * l + 1) * T.norm[size_t(i)];
        if (!I.residual) d = (L.skip[size_t(l)][sp].transpose() * d).eval();
        for (int k = 0; k < I.copies[size_t(l)]; ++k)
          w.dA.middleCols(L.offset[size_t(l)] + k * (2 * l + 1), 2 * l + 1).noalias() = L.linear[size_t(l)].middleCols(k * C, C).transpose() * d;
      }
      w.dR.setZero(R.rows(), deg);
      std::vector<std::array<Real, kNumLm>> dy(static_cast<size_t>(deg));
      for (int k = 0; k < deg; ++k) {
        const Eigen::Index from = Eigen::Index(edges[size_t(e0 + k)].from) * nIn;
        dy[size_t(k)].fill(0);
        gatherBack(I, L, &T.features(0, from), &Y(0, e0 + k), &R(0, k), w.dA, &w.dR(0, k), dy[size_t(k)].data(), t > 0 ? &w.dSent(0, from) : nullptr);
      }
      w.dH.noalias() = L.net.w.back().transpose() * w.dR;
      for (int k = 0; k < deg; ++k) {
        const int e = e0 + k;
        double d = w.dH.col(k).dot(T.dHidden.col(e));
        if (I.density) d += dDens * T.dDensity[size_t(e)];
        d /= r[size_t(e)];
        const double *q = edges[size_t(e)].r, *grad = &dY[size_t(e) * size_t(nlm) * 3];
        double g[3] = {d * q[0], d * q[1], d * q[2]};
        for (int a = 0; a < nlm; ++a) for (int b = 0; b < 3; ++b) g[b] += double(dy[size_t(k)][size_t(a)]) * grad[3 * a + b];
        along(w, e, g);
      }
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
          dIn.middleCols(Eigen::Index(i) * nIn + l * l, 2 * l + 1).noalias() += layer_[t].up[size_t(l)].transpose() * d.middleCols(l * l, 2 * l + 1);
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
        for (int i = 0; i < n; ++i)
          for (int l = 0; l <= I.lIn; ++l)
            T.features.middleCols(Eigen::Index(i) * nIn + l * l, 2 * l + 1).noalias() = L.up[size_t(l)] * X.middleCols(Eigen::Index(i) * nIn + l * l, 2 * l + 1);
#pragma omp for schedule(static)
        for (int i = 0; i < n; ++i) {
          const int e0 = first[size_t(i)], deg = first[size_t(i) + 1] - e0;
          A.setZero();
          if (deg > 0) R.noalias() = L.net.w.back() * T.hidden.middleCols(e0, deg);
          for (int k = 0; k < deg; ++k) gather(I, L, &T.features(0, Eigen::Index(edges[size_t(e0 + k)].from) * nIn), &Y(0, e0 + k), &R(0, k), A);
          for (int l = 0; l <= m.lMax; ++l) {
            auto msg = T.message.middleCols(Eigen::Index(i) * nlm + l * l, 2 * l + 1);
            M x(C, 2 * l + 1);
            x.noalias() = mix(L, I, l, A) * T.norm[size_t(i)];
            if (I.residual) msg = x; else msg.noalias() = L.skip[size_t(l)][size_t(el[size_t(i)])] * x;
          }
          B.setZero();
          contract(P.contraction, L.coef[size_t(el[size_t(i)])], T.message.data() + Eigen::Index(i) * nlm * C, B);
          for (int l = 0; l <= P.lOut; ++l) {
            auto o = out.middleCols(Eigen::Index(i) * nOut + l * l, 2 * l + 1);
            o.noalias() = L.out[size_t(l)] * B.middleCols(l * l, 2 * l + 1);
            if (I.residual && l <= I.lSkip) o.noalias() += L.skip[size_t(l)][size_t(el[size_t(i)])] * X.middleCols(Eigen::Index(i) * nIn + l * l, 2 * l + 1);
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
    if (!gradient) return res;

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
          if (deg > 0) R.noalias() = layer_[t].net.w.back() * tape[t].hidden.middleCols(e0, deg);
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
    return res;
  }

 private:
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

  static void radialNetwork(const Net& net, const M& b, const M& db, M& h, M& dh) {
    const Eigen::Index ne = b.cols(), block = 256;
    const size_t hidden = net.w.size() - 1;
    h.resize(net.w[hidden].cols(), ne);
    dh.resize(net.w[hidden].cols(), ne);
#pragma omp parallel for schedule(static)
    for (Eigen::Index at = 0; at < ne; at += block) {
      const Eigen::Index k = std::min(block, ne - at);
      M x = b.middleCols(at, k), dx = db.middleCols(at, k);
      for (size_t l = 0; l < hidden; ++l) {
        const M y = net.w[l] * x, dy = net.w[l] * dx;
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

  // Adds one edge to the product: A += R * (features x Y).
  void gather(const Interaction& I, const Layer& L, const Real* x, const Real* y, const Real* R, M& A) const {
    const int C = m_->channels;
    for (const Path& p : I.paths) {
      Real g[7][7] = {};
      for (const auto& t : p.terms) g[t.m3][t.m1] += Real(t.c) * y[p.l2 * p.l2 + t.m2];
      const Real* w = R + p.weight * C;
      const Real* f = x + p.l1 * p.l1 * C;
      for (int c3 = 0; c3 <= 2 * p.l3; ++c3) {
        Real* a = A.data() + Eigen::Index(L.offset[size_t(p.l3)] + p.slot * (2 * p.l3 + 1) + c3) * C;
        for (int c1 = 0; c1 <= 2 * p.l1; ++c1) {
          const Real q = g[c3][c1];
          if (q == 0) continue;
          const Real* fc = f + c1 * C;
#pragma omp simd
          for (int c = 0; c < C; ++c) a[c] += q * w[c] * fc[c];
        }
      }
    }
  }

  // From dE/dA of one edge to dE/dR, dE/dY and, where asked for, dE/dx.
  void gatherBack(const Interaction& I, const Layer& L, const Real* x, const Real* y, const Real* R, const M& dA, Real* dR, Real* dy, Real* dx) const {
    const int C = m_->channels;
    Eigen::Array<Real, Eigen::Dynamic, 1, 0, 512, 1> wf(std::min(C, 512)), u(std::min(C, 512));
    if (C > 512) throw std::runtime_error("Models with more than 512 channels are not supported.");
    for (const Path& p : I.paths) {
      Real g[7][7] = {}, h[7][7] = {};
      bool used[7][7] = {};
      for (const auto& t : p.terms) { g[t.m3][t.m1] += Real(t.c) * y[p.l2 * p.l2 + t.m2]; used[t.m3][t.m1] = true; }
      const Real* w = R + p.weight * C;
      Real* dw = dR + p.weight * C;
      for (int c1 = 0; c1 <= 2 * p.l1; ++c1) {
        const Real* f = x + (p.l1 * p.l1 + c1) * C;
        Real *wp = wf.data(), *up = u.data();
#pragma omp simd
        for (int c = 0; c < C; ++c) { wp[c] = w[c] * f[c]; up[c] = 0; }
        for (int c3 = 0; c3 <= 2 * p.l3; ++c3) {
          if (!used[c3][c1]) continue;
          const Real* a = dA.data() + Eigen::Index(L.offset[size_t(p.l3)] + p.slot * (2 * p.l3 + 1) + c3) * C;
          const Real q = g[c3][c1];
          Real sum = 0;
#pragma omp simd reduction(+ : sum)
          for (int c = 0; c < C; ++c) { sum += a[c] * wp[c]; up[c] += q * a[c]; }
          h[c3][c1] = sum;
        }
#pragma omp simd
        for (int c = 0; c < C; ++c) dw[c] += up[c] * f[c];
        if (dx) {
          Real* d = dx + (p.l1 * p.l1 + c1) * C;
#pragma omp simd
          for (int c = 0; c < C; ++c) d[c] += up[c] * w[c];
        }
      }
      for (const auto& t : p.terms) dy[p.l2 * p.l2 + t.m2] += Real(t.c) * h[t.m3][t.m1];
    }
  }

  // The linear layer after the product, for one l.
  M mix(const Layer& L, const Interaction& I, int l, const M& A) const {
    const int C = m_->channels, w = 2 * l + 1;
    M r = M::Zero(C, w);
    for (int k = 0; k < I.copies[size_t(l)]; ++k)
      r.noalias() += L.linear[size_t(l)].middleCols(k * C, C) * A.middleCols(L.offset[size_t(l)] + k * w, w);
    return r;
  }

  void contract(const Contraction& K, const M& coef, const Real* x, M& B) const {
    const int C = m_->channels;
    V pair(C), p(C);
    int a = -1, b = -2;
    const auto col = [&](int k) { return Eigen::Map<const V>(x + Eigen::Index(k) * C, C).array(); };
    for (const auto& q : K.monos) {
      if (q.a != a || q.b != b) {
        a = q.a; b = q.b;
        if (b < 0) pair = col(a).matrix(); else pair = (col(a) * col(b)).matrix();
      }
      if (q.c < 0) p = pair; else p = (pair.array() * col(q.c)).matrix();
      for (size_t k = 0; k < q.lm.size(); ++k) B.col(q.lm[k]).array() += coef.col(q.first + int(k)).array() * p.array();
    }
  }

  void contractBack(const Contraction& K, const M& coef, const Real* x, const M& dB, M& dx) const {
    const int C = m_->channels;
    V s(C);
    for (const auto& q : K.monos) {
      s = coef.col(q.first).cwiseProduct(dB.col(q.lm[0]));
      for (size_t k = 1; k < q.lm.size(); ++k) s += coef.col(q.first + int(k)).cwiseProduct(dB.col(q.lm[k]));
      const Real *a = x + Eigen::Index(q.a) * C, *b = x + Eigen::Index(std::max(q.b, 0)) * C, *c = x + Eigen::Index(std::max(q.c, 0)) * C;
      Real *da = &dx(0, q.a), *db = &dx(0, std::max(q.b, 0)), *dc = &dx(0, std::max(q.c, 0));
      const Real* v = s.data();
      // One loop per factor: da, db and dc may be the same column.
      if (q.b < 0) {
#pragma omp simd
        for (int k = 0; k < C; ++k) da[k] += v[k];
      } else if (q.c < 0) {
#pragma omp simd
        for (int k = 0; k < C; ++k) da[k] += v[k] * b[k];
#pragma omp simd
        for (int k = 0; k < C; ++k) db[k] += v[k] * a[k];
      } else {
#pragma omp simd
        for (int k = 0; k < C; ++k) da[k] += v[k] * b[k] * c[k];
#pragma omp simd
        for (int k = 0; k < C; ++k) db[k] += v[k] * a[k] * c[k];
#pragma omp simd
        for (int k = 0; k < C; ++k) dc[k] += v[k] * a[k] * b[k];
      }
    }
  }

  static double readout(const Readout& R, const Vec& x, Vec* grad) {
    if (R.linear.size() > 0) { if (grad) *grad = R.linear; return R.linear.dot(x); }
    const Vec y = R.hidden * x;
    const Eigen::ArrayXd g = 1 / (1 + (-y.array()).exp());
    if (grad) *grad = R.hidden.transpose() * (R.out.array() * R.gain * g * (1 + y.array() * (1 - g))).matrix();
    return R.out.dot((R.gain * y.array() * g).matrix());
  }

  std::shared_ptr<const Model> m_;
  std::vector<Layer> layer_;
  std::map<int, int> used_;
};

}  // namespace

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
  for (int d = 0; d < 3; ++d) {
    const double height = std::abs(vol) / std::sqrt(dot(inv[size_t(d)].data(), inv[size_t(d)].data()));
    bins[d] = std::max(1, std::min(64, static_cast<int>(height / rc)));
    reach[d] = static_cast<int>(std::ceil(rc / (height / bins[d]) - 1e-12));
  }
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
#pragma omp parallel for schedule(dynamic, 16)
  for (int i = 0; i < n; ++i) {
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
        if (r2 >= rc * rc || r2 < 1e-16) continue;
        per[size_t(i)].push_back({i, j, {v[0], v[1], v[2]}});
      }
    }
  }
  std::vector<Edge> out;
  for (const auto& p : per) out.insert(out.end(), p.begin(), p.end());
  return out;
}

std::unique_ptr<Evaluator> Evaluator::create(std::shared_ptr<const Model> m, bool single) {
  if (single) return std::make_unique<Engine<float>>(std::move(m));
  return std::make_unique<Engine<double>>(std::move(m));
}

}  // namespace eccml
