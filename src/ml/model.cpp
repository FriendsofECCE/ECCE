#include "model.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <new>
#include <stdexcept>

#include "kernels.hpp"
#include "so3.hpp"

namespace eccml {
namespace {

// A sound file of a kind that ECCE-ML does not know; what() is the reason alone.
struct Unsupported : std::runtime_error {
  using std::runtime_error::runtime_error;
};

[[noreturn]] void unsupported(const std::string& what) { throw Unsupported(what); }
[[noreturn]] void damaged(const std::string& what) { throw Damaged(what); }

const Tensor* need(const Ref& m, const std::string& name) {
  const Tensor* t = m ? m->tensor(name) : nullptr;
  if (!t) unsupported("the part \"" + name + "\" is missing.");
  return t;
}

double scalar(const Ref& m, const std::string& name) {
  if (const Tensor* t = m ? m->tensor(name) : nullptr) {
    if (t->size() != 1) unsupported("\"" + name + "\" has several values (several heads).");
    return t->data[0];
  }
  const Ref a = m ? m->attr(name) : nullptr;
  if (!a) unsupported("the number \"" + name + "\" is missing.");
  return a->number();
}

Ref part(const Ref& m, const std::string& name) {
  const Ref c = m->child(name);
  if (!c) unsupported("the part \"" + name + "\" is missing.");
  return c;
}

// Two numbers of the file that this program keeps as one; NaN is not equal.
void same(const std::vector<double>& a, const std::vector<double>& b, const std::string& what) {
  if (a != b) damaged("it has two different values for " + what + ".");
}

std::string shortName(const Ref& m) { return m->s.substr(m->s.rfind('.') + 1); }

// About ten times what the published models need: 64 hidden values and 51
// combinations of paths; 1.4e7 numbers (2.5e7 in "large"); 5e7 terms.
constexpr int kMaxWidth = 640;
constexpr int kMaxCopies = 16 * kMaxChannels;  // paths that end in one l, joined into one number
constexpr double kMaxModelNumbers = 2e8, kMaxTerms = 5e8;

struct Irrep { int mul, l; };

std::vector<Irrep> irreps(const Ref& m, const std::string& name) {
  Ref a = m->attr(name);
  if (!a) a = m->attr("_" + name);
  if (!a) unsupported("the symmetry \"" + name + "\" is missing.");
  std::vector<Irrep> out;
  for (const Ref& mi : a->fields()) {
    const auto& f = mi->fields();
    if (f.size() != 2 || f[1]->fields().size() != 2) unsupported("\"" + name + "\" has an unknown form.");
    const int l = f[1]->fields()[0]->integer(0, 100), p = f[1]->fields()[1]->integer(-1, 1);
    if (l > kMaxEll) unsupported("it uses l > 3.");
    if (p != (l % 2 ? -1 : 1)) unsupported("it has pseudo-tensor features.");
    out.push_back({f[0]->integer(1, kMaxCopies), l});
    if (out.size() > 256) damaged("\"" + name + "\" is too long.");
  }
  return out;
}

// The numbers a model keeps in memory.  A file may name one tensor many times,
// so each use counts, not the size of the file.
struct Budget {
  double left = kMaxModelNumbers;
  void take(double n) { if ((left -= n) < 0) damaged("its contents are larger than any model."); }
};

Mat matrix(const Tensor& t, int64_t offset, int in, int out, double scale) {
  if (in < 1 || out < 1 || offset + int64_t(in) * out > t.size()) damaged("a weight matrix has an unexpected size.");
  // Stored as (in, out) by rows, which is (out, in) by columns.
  return Eigen::Map<const Mat>(t.data.data() + offset, out, in) * scale;
}

// An e3nn Linear between the same l's: one matrix per output irrep.
std::vector<Mat> linear(const Ref& m, Budget& budget) {
  const auto in = irreps(m, "irreps_in"), out = irreps(m, "irreps_out");
  const Tensor& w = *need(m, "weight");
  const Ref ins = m->attr("instructions");
  if (!ins) unsupported("a linear layer has no instructions.");
  if (out.empty() || out.size() > kMaxEll + 1) unsupported("a linear layer has an unknown form.");
  std::vector<Mat> r(out.size());
  int64_t at = 0;
  // Several blocks of one l are side by side in the input, as the evaluator keeps them.
  std::vector<int> start(in.size(), 0), width(16, 0);
  for (size_t k = 0; k < in.size(); ++k) { start[k] = width.at(size_t(in[k].l)); width[size_t(in[k].l)] += in[k].mul; }
  for (const Ref& i : ins->items) {
    const auto& f = i->fields();
    const size_t a = size_t(f.at(0)->integer(0, int(in.size()) - 1)), b = size_t(f.at(1)->integer(0, int(out.size()) - 1));
    if (in[a].l != out[b].l) unsupported("a linear layer has an unknown form.");
    if (r[b].size() == 0) {
      budget.take(double(out[b].mul) * width[size_t(in[a].l)]);
      r[b] = Mat::Zero(out[b].mul, width[size_t(in[a].l)]);
    }
    r[b].middleCols(start[a], in[a].mul) += matrix(w, at, in[a].mul, out[b].mul, f.at(3)->number());
    at += int64_t(in[a].mul) * out[b].mul;
  }
  if (at != w.size()) damaged("a linear layer has an unexpected size.");
  for (size_t b = 0; b < out.size(); ++b)
    if (out[b].l != static_cast<int>(b) || r[b].size() == 0) unsupported("a linear layer has an unknown order of symmetries.");
  return r;
}

RadialNet network(const Ref& m, Budget& budget) {
  RadialNet n;
  const int layers = m->children();
  if (layers < 1 || layers > kMaxLayers) damaged("a radial network has " + std::to_string(layers) + " layers.");
  // All sizes before the first copy: refused without taking the memory.
  for (int k = 0; k < layers; ++k)
    budget.take(double(need(part(m, "layer" + std::to_string(k)), "weight")->size()));
  for (int k = 0; k < layers; ++k) {
    const Ref l = part(m, "layer" + std::to_string(k));
    const Tensor& w = *need(l, "weight");
    const double in = scalar(l, "h_in") * scalar(l, "var_in"), out = scalar(l, "var_out");
    if (w.shape.size() != 2) damaged("a weight matrix has an unexpected size.");
    if (k + 1 < layers && w.shape[1] > kMaxWidth) damaged("a radial network is wider than that of any model.");
    n.w.push_back(matrix(w, 0, int(w.shape[0]), int(w.shape[1]), std::sqrt(out / in)));
    if (k + 1 == layers) break;
    Ref act = l->attr("act");
    if (!act || act->kind == Node::None) act = l->child("act");
    if (!act) unsupported("a radial network has no activation function.");
    const double gain = scalar(act, "cst");
    if (k > 0) same({n.gain}, {gain}, "the gain of a radial network");
    n.gain = gain;
    const Ref f = act->attr("f");
    if (!f || f->s.find("silu") == std::string::npos) unsupported("a radial network has another activation than SiLU.");
  }
  return n;
}

Interaction interaction(const Ref& m, int channels, size_t elements, Budget& budget) {
  Interaction I;
  const std::string kind = shortName(m);
  if (kind == "RealAgnosticDensityInteractionBlock") I.density = true;
  else if (kind == "RealAgnosticDensityResidualInteractionBlock") I.density = I.residual = true;
  else if (kind == "RealAgnosticResidualInteractionBlock") I.residual = true;
  else if (kind != "RealAgnosticInteractionBlock") unsupported("its interaction layer is a " + kind + ".");
  I.neighbours = scalar(m, "avg_num_neighbors");
  I.up = linear(part(m, "linear_up"), budget);
  I.lIn = static_cast<int>(I.up.size()) - 1;

  const Ref tp = part(m, "conv_tp");
  const auto in1 = irreps(tp, "irreps_in1"), in2 = irreps(tp, "irreps_in2"), out = irreps(tp, "irreps_out");
  for (const auto& i : in1) if (i.mul != channels) unsupported("its features have several channel counts.");
  I.copies.assign(kMaxEll + 1, 0);
  std::vector<int> slot;
  for (const auto& o : out) slot.push_back(I.copies[size_t(o.l)]++);
  const Ref ins = tp->attr("instructions");
  if (!ins) unsupported("its tensor product has no instructions.");
  for (const Ref& i : ins->items) {
    const auto& f = i->fields();
    const auto ix = [&](size_t k) { return size_t(f.at(k)->integer(0, 255)); };
    if (I.paths.size() >= 256) damaged("its tensor product is too long.");
    if (f.at(3)->s != "uvu") unsupported("its tensor product has an unknown form.");
    Path p;
    p.l1 = in1.at(ix(0)).l; p.l2 = in2.at(ix(1)).l; p.l3 = out.at(ix(2)).l;
    p.weight = static_cast<int>(I.paths.size());
    p.slot = slot.at(ix(2));
    if (p.l3 > p.l1 + p.l2 || p.l3 < std::abs(p.l1 - p.l2)) damaged("its tensor product has an impossible path.");
    const auto c = wigner3j(p.l1, p.l2, p.l3);
    const double w = f.at(5)->number();
    size_t k = 0;
    for (int a = 0; a <= 2 * p.l1; ++a) for (int b = 0; b <= 2 * p.l2; ++b) for (int d = 0; d <= 2 * p.l3; ++d, ++k)
      if (c[k] != 0) p.terms.push_back({a, b, d, c[k] * w});
    I.paths.push_back(p);
  }
  I.net = network(part(m, "conv_tp_weights"), budget);
  if (I.density) {
    const RadialNet d = network(part(m, "density_fn"), budget);
    if (d.w.size() != 1 || d.w[0].rows() != 1) unsupported("its density network has several layers.");
    I.densityWeights = d.w[0].row(0).transpose();
  }
  I.linear = linear(part(m, "linear"), budget);

  const Ref sk = part(m, "skip_tp");
  const auto sIn = irreps(sk, "irreps_in1"), sEl = irreps(sk, "irreps_in2"), sOut = irreps(sk, "irreps_out");
  const Tensor& w = *need(sk, "weight");
  if (sEl.size() != 1 || sEl[0].mul != static_cast<int>(elements)) unsupported("its skip connection has an unknown form.");
  I.lSkip = -1;
  int64_t at = 0;
  const Ref skips = sk->attr("instructions");
  if (!skips) unsupported("its skip connection has no instructions.");
  for (const Ref& i : skips->items) {
    const auto& f = i->fields();
    const Irrep a = sIn.at(size_t(f.at(0)->integer(0, 255))), b = sOut.at(size_t(f.at(2)->integer(0, 255)));
    if (f.at(3)->s != "uvw" || a.l != b.l || a.l != ++I.lSkip) unsupported("its skip connection has an unknown form.");
    // The 3j tensor of l x 0 -> l is the unit matrix / sqrt(2l + 1).
    const double s = f.at(5)->number() / std::sqrt(2.0 * a.l + 1);
    if (at + int64_t(a.mul) * int64_t(elements) * b.mul > w.size()) damaged("its skip connection has an unexpected size.");
    budget.take(double(elements) * a.mul * b.mul);
    std::vector<Mat> per(elements, Mat(b.mul, a.mul));
    for (int u = 0; u < a.mul; ++u) for (size_t e = 0; e < elements; ++e) for (int v = 0; v < b.mul; ++v)
      per[e](v, u) = s * w.data[size_t(at++)];
    I.skip.push_back(std::move(per));
  }
  if (at != w.size()) damaged("its skip connection has an unexpected size.");
  return I;
}

Product product(const Ref& m, int channels, size_t elements, int lMax, Budget& budget) {
  Product P;
  P.linear = linear(part(m, "linear"), budget);
  P.lOut = static_cast<int>(P.linear.size()) - 1;
  if (const Ref a = m->attr("use_agnostic_product")) if (a->i) unsupported("its products do not depend on the element.");
  const int nlm = (lMax + 1) * (lMax + 1);
  const Ref all = part(m, "symmetric_contractions.contractions");
  if (all->children() != P.lOut + 1) unsupported("its symmetric contraction has an unknown form.");

  // (sorted factors, output component) -> coefficient of every weight.
  struct Entry { std::array<int, 3> f; int lm; bool operator<(const Entry& o) const { return f != o.f ? f < o.f : lm < o.lm; } };
  // An entry belongs to one L and one number of factors, so to one tensor.
  struct Weights { const Tensor* w = nullptr; std::vector<double> c; };
  std::map<Entry, Weights> table;
  double terms = 0;
  for (int L = 0; L <= P.lOut; ++L) {
    const Ref c = part(all, std::to_string(L));
    const int nM = 2 * L + 1;
    const double order = scalar(c, "correlation");
    if (order != 1 && order != 2 && order != 3) unsupported("its body order is higher than 4.");
    for (int nu = 1; nu <= order; ++nu) {
      const Tensor& U = *need(c, "U_matrix_" + std::to_string(nu));
      const Tensor& W = nu == order ? *need(c, "weights_max") : *need(c, "weights." + std::to_string(int(order) - 1 - nu));
      const int64_t nEta = U.shape.empty() ? 0 : U.shape.back();
      if (nEta < 1) damaged("its symmetric contraction has an unexpected size.");
      if (nEta > kMaxWidth) damaged("its symmetric contraction is wider than that of any model.");
      int64_t expected = nM * nEta;
      for (int k = 0; k < nu; ++k) expected *= nlm;
      if (U.size() != expected || W.shape != std::vector<int64_t>{int64_t(elements), nEta, channels}) damaged("its symmetric contraction has an unexpected size.");
      for (int64_t k = 0; k < U.size(); ++k) {
        const double u = U.data[size_t(k)];
        if (std::abs(u) < 1e-14) continue;
        int64_t q = k / nEta;
        Entry e{{-1, -1, -1}, 0};
        std::array<int, 3> f{};
        for (int j = nu; j-- > 0; q /= nlm) f[size_t(j)] = int(q % nlm);
        e.lm = L * L + int(q);
        for (size_t k = 1; k < size_t(nu); ++k) for (size_t q = k; q > 0 && f[q] < f[q - 1]; --q) std::swap(f[q], f[q - 1]);
        for (int j = 0; j < nu; ++j) e.f[size_t(j)] = f[size_t(j)];
        Weights& sum = table[e];
        if (!sum.w) { budget.take(double(nEta)); sum.w = &W; sum.c.assign(size_t(nEta), 0.0); }
        double& c = sum.c[size_t(k % nEta)];
        if (c == 0) ++terms;
        c += u;
      }
    }
  }
  Contraction& C = P.contraction;
  int n = 0;
  for (const auto& t : table) {
    const auto& f = t.first.f;
    if (C.monos.empty() || C.monos.back().a != f[0] || C.monos.back().b != f[1] || C.monos.back().c != f[2])
      C.monos.push_back({f[0], f[1], f[2], {}, n});
    C.monos.back().lm.push_back(t.first.lm);
    ++n;
  }
  budget.take(double(elements) * channels * n);
  if (double(elements) * channels * terms > kMaxTerms) damaged("its symmetric contraction is larger than that of any model.");
  C.coef.assign(elements, Mat::Zero(channels, n));
  for (size_t e = 0; e < elements; ++e) {
    int k = 0;
    for (const auto& t : table) {
      const Weights& s = t.second;
      for (size_t eta = 0; eta < s.c.size(); ++eta)
        if (s.c[eta] != 0)
          C.coef[e].col(k) += s.c[eta] * Eigen::Map<const Vec>(s.w->data.data() + (int64_t(e) * s.w->shape[1] + int64_t(eta)) * channels, channels);
      ++k;
    }
  }
  return P;
}

}  // namespace

int Model::elementOf(int z) const {
  const auto it = std::find(numbers.begin(), numbers.end(), z);
  return it == numbers.end() ? -1 : static_cast<int>(it - numbers.begin());
}

Model::Model(const std::string& path) {
  const std::string file = "The model file " + path + " cannot be ";
  const char* again = " Its contents are damaged or incomplete: download it again.";
  try {
    read(path);
    check();
  } catch (const Damaged& e) {
    throw std::runtime_error(file + "read: " + e.what() + again);
  } catch (const Unsupported& e) {
    throw std::runtime_error(file + "used by ECCE-ML: " + e.what() +
                             " Download it again if it may be damaged; otherwise use the Python environment for it.");
  } catch (const std::logic_error&) {  // at(): a list shorter than its users expect
    throw std::runtime_error(file + "read: a list in it is too short." + again);
  } catch (const std::bad_alloc&) {
    throw std::runtime_error(file + "read: there is not enough memory for it.");
  }
}

void Model::check() const {
  const auto want = [](bool good, const std::string& what) { if (!good) damaged(what); };
  const auto number = [&](double v, const char* what) { want(std::isfinite(v), std::string(what) + " is not a number."); };
  const auto matrix = [&](const Mat& w, Eigen::Index rows, Eigen::Index cols, const std::string& what) {
    want(w.rows() == rows && w.cols() == cols, what + " has an unexpected size.");
    want(w.allFinite(), what + " has a value that is not a number.");
  };
  const auto vector = [&](const Vec& w, Eigen::Index size, const std::string& what) { matrix(w, size, 1, what); };
  // A radial network: basis functions in, each layer fits the next.
  const auto net = [&](const RadialNet& n, const std::string& what) {
    want(!n.w.empty(), what + " has no layers.");
    number(n.gain, "the gain of a radial network");
    Eigen::Index in = numBasis;
    for (const Mat& w : n.w) { matrix(w, w.rows(), in, what); in = w.rows(); }
  };

  const Eigen::Index C = channels;
  const int nlm = (lMax + 1) * (lMax + 1);
  want(C >= 1 && C <= kMaxChannels, "its number of channels is impossible.");
  want(lMax >= 0 && lMax <= kMaxEll, "its highest l is impossible.");
  want(numBasis >= 1 && numBasis <= kMaxBasis, "its number of radial functions is impossible.");
  want(rMax > 0 && rMax < 20, "its cutoff radius is impossible.");
  want(cutoffPower >= 1 && cutoffPower <= 64, "its cutoff function is impossible.");
  want(!numbers.empty() && e0.size() == numbers.size(), "its table of elements has an unexpected size.");
  for (size_t k = 0; k < numbers.size(); ++k) {
    want(numbers[k] >= 1 && numbers[k] <= 118 && elementOf(numbers[k]) == int(k), "its table of elements is impossible.");
    number(e0[k], "the energy of an atom");
    if (agnesi || zbl)
      want(covalentRadii.size() > size_t(numbers[k]) && covalentRadii[size_t(numbers[k])] > 0 && covalentRadii[size_t(numbers[k])] < 20,
           "its table of covalent radii is impossible.");
  }
  matrix(embedding, C, Eigen::Index(numbers.size()), "its element table");
  vector(besselWeights, numBasis, "its radial functions");
  for (double v : {besselPrefactor, agnesiA, agnesiP, agnesiQ, zblExp, zblPrefactor, zblPower, zblC[0], zblC[1], zblC[2], zblC[3], scale, shift})
    number(v, "one of its constants");
  want(!agnesi || agnesiA > 0, "its distance transform is impossible.");
  want(!zbl || (zblPrefactor > 0 && zblPower >= 1), "its pair repulsion is impossible.");

  const size_t layers = interactions.size();
  want(layers >= 1 && layers <= kMaxLayers && products.size() == layers && readouts.size() == layers, "its number of layers is impossible.");
  for (size_t t = 0; t < layers; ++t) {
    const Interaction& I = interactions[t];
    const Product& P = products[t];
    const Readout& R = readouts[t];
    const std::string at = " of layer " + std::to_string(t + 1);
    want(I.neighbours > 0 && std::isfinite(I.neighbours), "its mean number of neighbours is impossible.");
    want(I.lIn == (t ? products[t - 1].lOut : 0) && I.up.size() == size_t(I.lIn) + 1, "the input" + at + " does not fit the layer before.");
    for (const Mat& w : I.up) matrix(w, C, C, "the input" + at);
    want(I.copies.size() == kMaxEll + 1, "the tensor product" + at + " has an unexpected size.");
    for (size_t k = 0; k < I.paths.size(); ++k) {
      const Path& p = I.paths[k];
      want(p.l1 <= I.lIn && p.l2 <= lMax && p.l3 <= lMax && p.weight == int(k) && p.slot < I.copies[size_t(p.l3)], "the tensor product" + at + " has an impossible path.");
      for (const Path::Term& q : p.terms) number(q.c, "a coefficient of the tensor product");
    }
    net(I.net, "the radial network" + at);
    want(I.net.w.back().rows() == Eigen::Index(I.paths.size()) * C, "the radial network" + at + " has an unexpected size.");
    if (I.density) vector(I.densityWeights, numBasis, "the density network" + at);
    want(int(I.linear.size()) == lMax + 1, "the messages" + at + " have an unexpected size.");
    for (int l = 0; l <= lMax; ++l) matrix(I.linear[size_t(l)], C, I.copies[size_t(l)] * C, "the message matrix" + at);
    want(P.lOut >= 0 && P.lOut <= kMaxEll && int(P.linear.size()) == P.lOut + 1, "the product" + at + " has an unexpected size.");
    want(I.lSkip == (I.residual ? std::min(I.lIn, P.lOut) : lMax) && int(I.skip.size()) == I.lSkip + 1, "the skip connection" + at + " has an unexpected size.");
    for (const auto& per : I.skip) {
      want(per.size() == numbers.size(), "the skip connection" + at + " has an unexpected size.");
      for (const Mat& w : per) matrix(w, C, C, "the skip connection" + at);
    }
    for (const Mat& w : P.linear) matrix(w, C, C, "the product" + at);
    Eigen::Index entries = 0;
    for (const Contraction::Mono& q : P.contraction.monos) {
      want(q.a >= 0 && std::max({q.a, q.b, q.c}) < nlm && q.first == entries, "the contraction" + at + " is impossible.");
      for (int lm : q.lm) want(lm >= 0 && lm < (P.lOut + 1) * (P.lOut + 1), "the contraction" + at + " is impossible.");
      entries += Eigen::Index(q.lm.size());
    }
    want(P.contraction.coef.size() == numbers.size(), "the contraction" + at + " has an unexpected size.");
    for (const Mat& w : P.contraction.coef) matrix(w, C, entries, "the contraction" + at);
    if (R.linear.size() > 0) vector(R.linear, C, "the readout" + at);
    else {
      matrix(R.hidden, R.out.size(), C, "the readout" + at);
      vector(R.out, R.hidden.rows(), "the readout" + at);
      want(R.out.size() > 0, "the readout" + at + " is empty.");
      number(R.gain, "the gain of a readout");
    }
  }
}

void Model::read(const std::string& path) {
  const Ref m = readTorchFile(path);
  Budget budget;
  if (!m || m->kind != Node::Object) unsupported("the file holds only weights, not a whole model.");
  if (shortName(m) != "ScaleShiftMACE") unsupported("it is a " + shortName(m) + ".");
  for (const char* extra : {"joint_embedding", "embedding_readout", "les"})
    if (m->child(extra)) unsupported("it needs more than the atoms' positions (" + std::string(extra) + ").");
  for (double z : need(m, "atomic_numbers")->data) {
    if (!(z >= 1 && z <= 118) || z != std::floor(z) || numbers.size() >= 118) damaged("its table of elements is impossible.");
    numbers.push_back(static_cast<int>(z));
  }
  const size_t ne = numbers.size();
  rMax = scalar(m, "r_max");
  const Tensor& e = *need(m, "atomic_energies_fn.atomic_energies");
  if (e.data.size() != ne) unsupported("it has several heads.");
  e0 = e.data;
  embedding = linear(part(m, "node_embedding.linear"), budget).at(0);
  channels = static_cast<int>(embedding.rows());

  const Ref rad = part(m, "radial_embedding");
  const Ref bessel = part(rad, "bessel_fn");
  if (shortName(bessel) != "BesselBasis") unsupported("its radial functions are a " + shortName(bessel) + ".");
  const Tensor& bw = *need(bessel, "bessel_weights");
  besselWeights = Eigen::Map<const Vec>(bw.data.data(), static_cast<Eigen::Index>(bw.data.size()));
  numBasis = static_cast<int>(besselWeights.size());
  besselPrefactor = scalar(bessel, "prefactor");
  cutoffPower = scalar(rad, "cutoff_fn.p");
  for (const char* r : {"bessel_fn.r_max", "cutoff_fn.r_max"}) same({rMax}, {scalar(rad, r)}, "the cutoff radius");
  if (const Ref a = rad->attr("apply_cutoff")) cutoffOnBasis = a->i != 0;
  if (const Ref t = rad->child("distance_transform")) {
    if (shortName(t) != "AgnesiTransform") unsupported("its distance transform is a " + shortName(t) + ".");
    agnesi = true;
    agnesiA = scalar(t, "a"); agnesiP = scalar(t, "p"); agnesiQ = scalar(t, "q");
    covalentRadii = need(t, "covalent_radii")->data;
  }
  if (const Ref z = m->child("pair_repulsion_fn")) {
    zbl = true;
    const Tensor& c = *need(z, "c");
    if (c.size() != 4) unsupported("its pair repulsion has an unknown form.");
    std::copy(c.data.begin(), c.data.end(), zblC);
    zblExp = scalar(z, "a_exp"); zblPrefactor = scalar(z, "a_prefactor"); zblPower = scalar(z, "p");
    const std::vector<double>& radii = need(z, "covalent_radii")->data;
    if (agnesi) same(covalentRadii, radii, "the covalent radii");
    covalentRadii = radii;
  }
  const auto sh = irreps(part(m, "spherical_harmonics"), "irreps_out");
  lMax = static_cast<int>(sh.size()) - 1;
  for (size_t l = 0; l < sh.size(); ++l) if (sh[l].l != int(l) || sh[l].mul != 1) unsupported("its spherical harmonics have an unknown form.");
  if (sh.empty()) damaged("it has no spherical harmonics.");

  const Ref ints = part(m, "interactions"), prods = part(m, "products"), reads = part(m, "readouts");
  const int layers = ints->children();
  if (layers < 1 || layers > kMaxLayers) damaged("its number of layers is impossible.");
  if (prods->children() != layers || reads->children() != layers) unsupported("its readouts have an unknown form.");
  for (int k = 0; k < layers; ++k) {
    const std::string n = std::to_string(k);
    interactions.push_back(interaction(part(ints, n), channels, ne, budget));
    products.push_back(product(part(prods, n), channels, ne, lMax, budget));
    const Ref r = part(reads, n);
    Readout R;
    if (shortName(r) == "LinearReadoutBlock") {
      const Mat w = linear(part(r, "linear"), budget).at(0);
      if (w.rows() != 1) unsupported("it has several heads.");
      R.linear = w.row(0).transpose();
    } else if (shortName(r) == "NonLinearReadoutBlock") {
      R.hidden = linear(part(r, "linear_1"), budget).at(0);
      const Mat w = linear(part(r, "linear_2"), budget).at(0);
      if (w.rows() != 1) unsupported("it has several heads.");
      R.out = w.row(0).transpose();
      const Ref act = part(r, "non_linearity");
      Ref f = act->child("acts.0");
      if (!f) { const Ref l = act->attr("acts"); if (l && !l->items.empty()) f = l->items[0]; }
      if (!f || !f->attr("f") || f->attr("f")->s.find("silu") == std::string::npos) unsupported("its readout has another activation than SiLU.");
      R.gain = scalar(f, "cst");
    } else unsupported("its readout is a " + shortName(r) + ".");
    readouts.push_back(R);
  }
  scale = scalar(m, "scale_shift.scale");
  shift = scalar(m, "scale_shift.shift");
}

}  // namespace eccml
