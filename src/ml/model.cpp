#include "model.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

#include "so3.hpp"

namespace eccml {
namespace {

[[noreturn]] void unsupported(const std::string& what) {
  throw std::runtime_error("ECCE-ML cannot run this model: " + what + " Use the PyTorch route for it.");
}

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

std::string shortName(const Ref& m) { return m->s.substr(m->s.rfind('.') + 1); }

struct Irrep { int mul, l; };

std::vector<Irrep> irreps(const Ref& m, const std::string& name) {
  Ref a = m->attr(name);
  if (!a) a = m->attr("_" + name);
  if (!a) unsupported("the symmetry \"" + name + "\" is missing.");
  std::vector<Irrep> out;
  for (const Ref& mi : a->fields()) {
    const auto& f = mi->fields();
    if (f.size() != 2 || f[1]->fields().size() != 2) unsupported("\"" + name + "\" has an unknown form.");
    const int l = static_cast<int>(f[1]->fields()[0]->number()), p = static_cast<int>(f[1]->fields()[1]->number());
    if (p != (l % 2 ? -1 : 1)) unsupported("it has pseudo-tensor features.");
    out.push_back({static_cast<int>(f[0]->number()), l});
  }
  return out;
}

Mat matrix(const Tensor& t, int64_t offset, int in, int out, double scale) {
  if (offset + int64_t(in) * out > t.size()) unsupported("a weight matrix has an unexpected size.");
  // Stored as (in, out) by rows, which is (out, in) by columns.
  return Eigen::Map<const Mat>(t.data.data() + offset, out, in) * scale;
}

// An e3nn Linear between the same l's: one matrix per output irrep.
std::vector<Mat> linear(const Ref& m) {
  const auto in = irreps(m, "irreps_in"), out = irreps(m, "irreps_out");
  const Tensor& w = *need(m, "weight");
  const Ref ins = m->attr("instructions");
  if (!ins) unsupported("a linear layer has no instructions.");
  std::vector<Mat> r(out.size());
  int64_t at = 0;
  // Several blocks of one l are side by side in the input, as the evaluator keeps them.
  std::vector<int> start(in.size(), 0), width(16, 0);
  for (size_t k = 0; k < in.size(); ++k) { start[k] = width.at(size_t(in[k].l)); width[size_t(in[k].l)] += in[k].mul; }
  for (const Ref& i : ins->items) {
    const auto& f = i->fields();
    const size_t a = static_cast<size_t>(f.at(0)->number()), b = static_cast<size_t>(f.at(1)->number());
    if (a >= in.size() || b >= out.size() || in[a].l != out[b].l) unsupported("a linear layer has an unknown form.");
    if (r[b].size() == 0) r[b] = Mat::Zero(out[b].mul, width[size_t(in[a].l)]);
    r[b].middleCols(start[a], in[a].mul) += matrix(w, at, in[a].mul, out[b].mul, f.at(3)->number());
    at += int64_t(in[a].mul) * out[b].mul;
  }
  if (at != w.size()) unsupported("a linear layer has an unexpected size.");
  for (size_t b = 0; b < out.size(); ++b)
    if (out[b].l != static_cast<int>(b) || r[b].size() == 0) unsupported("a linear layer has an unknown order of symmetries.");
  return r;
}

RadialNet network(const Ref& m) {
  RadialNet n;
  const int layers = m->children();
  for (int k = 0; k < layers; ++k) {
    const Ref l = part(m, "layer" + std::to_string(k));
    const Tensor& w = *need(l, "weight");
    const double in = scalar(l, "h_in") * scalar(l, "var_in"), out = scalar(l, "var_out");
    n.w.push_back(matrix(w, 0, int(w.shape.at(0)), int(w.shape.at(1)), std::sqrt(out / in)));
    if (k + 1 == layers) break;
    Ref act = l->attr("act");
    if (!act || act->kind == Node::None) act = l->child("act");
    if (!act) unsupported("a radial network has no activation function.");
    n.gain = scalar(act, "cst");
    const Ref f = act->attr("f");
    if (!f || f->s.find("silu") == std::string::npos) unsupported("a radial network has another activation than SiLU.");
  }
  return n;
}

Interaction interaction(const Ref& m, int channels, size_t elements) {
  Interaction I;
  const std::string kind = shortName(m);
  if (kind == "RealAgnosticDensityInteractionBlock") I.density = true;
  else if (kind == "RealAgnosticDensityResidualInteractionBlock") I.density = I.residual = true;
  else if (kind == "RealAgnosticResidualInteractionBlock") I.residual = true;
  else if (kind != "RealAgnosticInteractionBlock") unsupported("its interaction layer is a " + kind + ".");
  I.neighbours = scalar(m, "avg_num_neighbors");
  I.up = linear(part(m, "linear_up"));
  I.lIn = static_cast<int>(I.up.size()) - 1;

  const Ref tp = part(m, "conv_tp");
  const auto in1 = irreps(tp, "irreps_in1"), in2 = irreps(tp, "irreps_in2"), out = irreps(tp, "irreps_out");
  for (const auto& i : in1) if (i.mul != channels) unsupported("its features have several channel counts.");
  I.copies.assign(kMaxEll + 1, 0);
  std::vector<int> slot;
  for (const auto& o : out) { if (o.l > kMaxEll) unsupported("it uses l > 3."); slot.push_back(I.copies[size_t(o.l)]++); }
  const Ref ins = tp->attr("instructions");
  if (!ins) unsupported("its tensor product has no instructions.");
  for (const Ref& i : ins->items) {
    const auto& f = i->fields();
    const auto ix = [&](size_t k) { return static_cast<size_t>(f.at(k)->number()); };
    if (f.at(3)->s != "uvu") unsupported("its tensor product has an unknown form.");
    Path p;
    p.l1 = in1.at(ix(0)).l; p.l2 = in2.at(ix(1)).l; p.l3 = out.at(ix(2)).l;
    p.weight = static_cast<int>(I.paths.size());
    p.slot = slot.at(ix(2));
    const auto c = wigner3j(p.l1, p.l2, p.l3);
    const double w = f.at(5)->number();
    size_t k = 0;
    for (int a = 0; a <= 2 * p.l1; ++a) for (int b = 0; b <= 2 * p.l2; ++b) for (int d = 0; d <= 2 * p.l3; ++d, ++k)
      if (c[k] != 0) p.terms.push_back({a, b, d, c[k] * w});
    I.paths.push_back(p);
  }
  I.net = network(part(m, "conv_tp_weights"));
  if (I.net.w.back().rows() != static_cast<int>(I.paths.size()) * channels) unsupported("its radial network has an unexpected size.");
  if (I.density) {
    const RadialNet d = network(part(m, "density_fn"));
    if (d.w.size() != 1 || d.w[0].rows() != 1) unsupported("its density network has several layers.");
    I.densityWeights = d.w[0].row(0).transpose();
  }
  I.linear = linear(part(m, "linear"));

  const Ref sk = part(m, "skip_tp");
  const auto sIn = irreps(sk, "irreps_in1"), sEl = irreps(sk, "irreps_in2"), sOut = irreps(sk, "irreps_out");
  const Tensor& w = *need(sk, "weight");
  if (sEl.size() != 1 || sEl[0].mul != static_cast<int>(elements)) unsupported("its skip connection has an unknown form.");
  I.lSkip = -1;
  int64_t at = 0;
  for (const Ref& i : sk->attr("instructions")->items) {
    const auto& f = i->fields();
    const Irrep a = sIn.at(size_t(f.at(0)->number())), b = sOut.at(size_t(f.at(2)->number()));
    if (f.at(3)->s != "uvw" || a.l != b.l || a.l != ++I.lSkip) unsupported("its skip connection has an unknown form.");
    // The 3j tensor of l x 0 -> l is the unit matrix / sqrt(2l + 1).
    const double s = f.at(5)->number() / std::sqrt(2.0 * a.l + 1);
    if (at + int64_t(a.mul) * int64_t(elements) * b.mul > w.size()) unsupported("its skip connection has an unexpected size.");
    std::vector<Mat> per(elements, Mat(b.mul, a.mul));
    for (int u = 0; u < a.mul; ++u) for (size_t e = 0; e < elements; ++e) for (int v = 0; v < b.mul; ++v)
      per[e](v, u) = s * w.data[size_t(at++)];
    I.skip.push_back(std::move(per));
  }
  return I;
}

Product product(const Ref& m, int channels, size_t elements, int lMax) {
  Product P;
  P.linear = linear(part(m, "linear"));
  P.lOut = static_cast<int>(P.linear.size()) - 1;
  if (const Ref a = m->attr("use_agnostic_product")) if (a->i) unsupported("its products do not depend on the element.");
  const int nlm = (lMax + 1) * (lMax + 1);
  const Ref all = part(m, "symmetric_contractions.contractions");
  if (all->children() != P.lOut + 1) unsupported("its symmetric contraction has an unknown form.");

  // (sorted factors, output component) -> coefficient of every weight.
  struct Entry { std::array<int, 3> f; int lm; bool operator<(const Entry& o) const { return f != o.f ? f < o.f : lm < o.lm; } };
  struct Weight { const Tensor* w; int64_t eta; double c; };
  std::map<Entry, std::vector<Weight>> table;
  for (int L = 0; L <= P.lOut; ++L) {
    const Ref c = part(all, std::to_string(L));
    const int nM = 2 * L + 1;
    const int order = static_cast<int>(scalar(c, "correlation"));
    if (order < 1 || order > 3) unsupported("its body order is higher than 4.");
    for (int nu = 1; nu <= order; ++nu) {
      const Tensor& U = *need(c, "U_matrix_" + std::to_string(nu));
      const Tensor& W = nu == order ? *need(c, "weights_max") : *need(c, "weights." + std::to_string(order - 1 - nu));
      const int64_t nEta = U.shape.back();
      int64_t expected = nM * nEta;
      for (int k = 0; k < nu; ++k) expected *= nlm;
      if (U.size() != expected || W.shape != std::vector<int64_t>{int64_t(elements), nEta, channels}) unsupported("its symmetric contraction has an unexpected size.");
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
        auto& list = table[e];
        auto it = std::find_if(list.begin(), list.end(), [&](const Weight& x) { return x.w == &W && x.eta == k % nEta; });
        if (it == list.end()) list.push_back({&W, k % nEta, u}); else it->c += u;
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
  C.coef.assign(elements, Mat::Zero(channels, n));
  for (size_t e = 0; e < elements; ++e) {
    int k = 0;
    for (const auto& t : table) {
      for (const Weight& w : t.second)
        C.coef[e].col(k) += w.c * Eigen::Map<const Vec>(w.w->data.data() + (int64_t(e) * w.w->shape[1] + w.eta) * channels, channels);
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
  const Ref m = readTorchFile(path);
  if (!m || m->kind != Node::Object) unsupported("the file holds only weights, not a whole model.");
  if (shortName(m) != "ScaleShiftMACE") unsupported("it is a " + shortName(m) + ".");
  for (const char* extra : {"joint_embedding", "embedding_readout", "les"})
    if (m->child(extra)) unsupported("it needs more than the atoms' positions (" + std::string(extra) + ").");
  for (double z : need(m, "atomic_numbers")->data) numbers.push_back(static_cast<int>(z));
  const size_t ne = numbers.size();
  rMax = scalar(m, "r_max");
  const Tensor& e = *need(m, "atomic_energies_fn.atomic_energies");
  if (e.data.size() != ne) unsupported("it has several heads.");
  e0 = e.data;
  embedding = linear(part(m, "node_embedding.linear")).at(0);
  channels = static_cast<int>(embedding.rows());
  if (embedding.cols() != static_cast<int>(ne)) unsupported("its element table has an unexpected size.");

  const Ref rad = part(m, "radial_embedding");
  const Ref bessel = part(rad, "bessel_fn");
  if (shortName(bessel) != "BesselBasis") unsupported("its radial functions are a " + shortName(bessel) + ".");
  const Tensor& bw = *need(bessel, "bessel_weights");
  besselWeights = Eigen::Map<const Vec>(bw.data.data(), static_cast<Eigen::Index>(bw.data.size()));
  numBasis = static_cast<int>(besselWeights.size());
  besselPrefactor = scalar(bessel, "prefactor");
  cutoffPower = scalar(rad, "cutoff_fn.p");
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
    covalentRadii = need(z, "covalent_radii")->data;
  }
  const auto sh = irreps(part(m, "spherical_harmonics"), "irreps_out");
  lMax = static_cast<int>(sh.size()) - 1;
  if (lMax > kMaxEll) unsupported("it uses l > 3.");

  const Ref ints = part(m, "interactions"), prods = part(m, "products"), reads = part(m, "readouts");
  const int layers = ints->children();
  if (prods->children() != layers || reads->children() != layers) unsupported("its readouts have an unknown form.");
  for (int k = 0; k < layers; ++k) {
    const std::string n = std::to_string(k);
    interactions.push_back(interaction(part(ints, n), channels, ne));
    if (static_cast<int>(interactions.back().linear.size()) != lMax + 1) unsupported("its messages have an unknown form.");
    products.push_back(product(part(prods, n), channels, ne, lMax));
    const int want = interactions.back().residual ? std::min(interactions.back().lIn, products.back().lOut) : lMax;
    if (interactions.back().lSkip != want) unsupported("its skip connection has an unknown form.");
    const Ref r = part(reads, n);
    Readout R;
    if (shortName(r) == "LinearReadoutBlock") {
      const Mat w = linear(part(r, "linear")).at(0);
      if (w.rows() != 1) unsupported("it has several heads.");
      R.linear = w.row(0).transpose();
    } else if (shortName(r) == "NonLinearReadoutBlock") {
      R.hidden = linear(part(r, "linear_1")).at(0);
      const Mat w = linear(part(r, "linear_2")).at(0);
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
