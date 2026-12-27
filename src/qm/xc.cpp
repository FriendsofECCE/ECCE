#include "xc.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <xc.h>
#include <xc_funcs.h>
#include "ao.hpp"
#include "kernels.hpp"
#include "timing.hpp"
#ifdef _OPENMP
#include <omp.h>
#endif

namespace qm {

namespace {
// Exchange fractions and omega as libxc has them.  libxc splits into the full
// operator (alpha) and its short-range part (beta, erfc); here the second part
// is the long-range one, erf = 1 - erfc.
void read_range_separation(FunctionalSpec& f) {
  xc_func_type x;
  if (xc_func_init(&x, f.libxc_ids.at(0), XC_UNPOLARIZED) != 0) throw Error("libxc has no functional " + f.name);
  double omega = 0, alpha = 0, beta = 0;
  xc_hyb_cam_coef(&x, &omega, &alpha, &beta);
  xc_func_end(&x);
  if (!(omega > 0) || beta == 0) throw Error("libxc gives no range separation for " + f.name);
  f.exx = alpha + beta;
  if (std::fabs(f.exx) < 1e-14) f.exx = 0;
  f.lr = -beta;
  f.omega = omega;
}
}  // namespace

FunctionalSpec functional_by_name(const std::string& name) {
  std::string n;
  for (char c : name) n += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  FunctionalSpec f;
  f.name = n;
  if (n == "hf") return f;
  if (n == "svwn" || n == "lda") { f.libxc_ids = {XC_LDA_X, XC_LDA_C_VWN}; f.exx = 0; }
  else if (n == "pbe") { f.libxc_ids = {XC_GGA_X_PBE, XC_GGA_C_PBE}; f.exx = 0; f.gga = true; }
  else if (n == "b3lyp") { f.libxc_ids = {XC_HYB_GGA_XC_B3LYP5}; f.exx = 0.2; f.gga = true; }
  else if (n == "pbe0") { f.libxc_ids = {XC_HYB_GGA_XC_PBEH}; f.exx = 0.25; f.gga = true; }
  else if (n == "cam-b3lyp") { f.libxc_ids = {XC_HYB_GGA_XC_CAM_B3LYP}; f.gga = true; read_range_separation(f); }
  else if (n == "wb97x") { f.libxc_ids = {XC_HYB_GGA_XC_WB97X}; f.gga = f.fine_kernel = true; read_range_separation(f); }
  // libxc's first LC-wPBE (Vydrov, 478) has steps in its energy: gradients off by 1e-5 Eh/bohr.
  else if (n == "lc-wpbe") { f.libxc_ids = {XC_HYB_GGA_XC_LC_WPBE_WHS}; f.gga = true; read_range_separation(f); }
  else if (n == "r2scan") { f.libxc_ids = {XC_MGGA_X_R2SCAN, XC_MGGA_C_R2SCAN}; f.exx = 0; f.gga = f.mgga = true; }
  else if (n == "tpss") { f.libxc_ids = {XC_MGGA_X_TPSS, XC_MGGA_C_TPSS}; f.exx = 0; f.gga = f.mgga = true; }
  else if (n == "tpssh") { f.libxc_ids = {XC_HYB_MGGA_XC_TPSSH}; f.exx = 0.1; f.gga = f.mgga = true; }
  else throw Error("unknown method '" + name + "' (hf, svwn, pbe, r2scan, tpss, b3lyp, pbe0, tpssh, cam-b3lyp, wb97x, lc-wpbe)");
  // The grid code passes tau but no Laplacian of the density.
  for (int id : f.libxc_ids) {
    xc_func_type x;
    if (xc_func_init(&x, id, XC_UNPOLARIZED) != 0) throw Error("libxc has no functional " + f.name);
    const bool lapl = (x.info->flags & XC_FLAGS_NEEDS_LAPLACIAN) != 0;
    xc_func_end(&x);
    if (lapl) throw Error("functional " + f.name + " needs the Laplacian of the density, which ECCE-QM does not compute");
  }
  return f;
}

std::vector<XcPart> xc_composition(const FunctionalSpec& f) {
  std::vector<XcPart> parts;
  auto add = [&](int id, double weight) {
    xc_func_type x;
    if (xc_func_init(&x, id, XC_UNPOLARIZED) != 0) throw Error("libxc: cannot init functional");
    const int kind = xc_func_info_get_kind(xc_func_get_info(&x));
    parts.push_back({weight, id, kind == XC_EXCHANGE ? "exchange" : kind == XC_CORRELATION ? "correlation" : "exchange-correlation",
                     xc_func_info_get_name(xc_func_get_info(&x))});
    xc_func_end(&x);
  };
  for (int id : f.libxc_ids) {
    xc_func_type x;
    if (xc_func_init(&x, id, XC_UNPOLARIZED) != 0) throw Error("libxc: cannot init functional");
    const int n = xc_num_aux_funcs(&x);
    std::vector<int> ids(n);
    std::vector<double> weights(n);
    if (n > 0) {
      xc_aux_func_ids(&x, ids.data());
      xc_aux_func_weights(&x, weights.data());
    }
    xc_func_end(&x);
    if (n == 0) add(id, 1.0);
    for (int i = 0; i < n; ++i) add(ids[i], weights[i]);
  }
  return parts;
}

// Batches of nearby grid points, each with the shells that reach it.
struct XcIntegrator::Impl {
  struct Batch {
    size_t g0 = 0;
    int n = 0;
    std::vector<int> shells;  // shells with any value above the cutoff here
    std::vector<int> ao;      // their AOs, in basis order
    std::vector<int> aoatom;  // atom of each of those AOs
  };
  std::vector<Batch> batches;
};

namespace {
const int kBatch = kMaxPoints;  // points per batch

// C = A B, C = A^T B.
void mul(const Mat& A, const Mat& B, Mat& C) {
  if (!kernels().gemm) { C.noalias() = A * B; return; }
  C.resize(A.rows(), B.cols());
  kernels().gemm(0, A.rows(), B.cols(), A.cols(), A.data(), A.rows(), B.data(), B.rows(), C.data(), C.rows());
}
void tmul(const Mat& A, const Mat& B, Mat& C) {
  if (!kernels().gemm) { C.noalias() = A.transpose() * B; return; }
  C.resize(A.cols(), B.cols());
  kernels().gemm(1, A.cols(), B.cols(), A.rows(), A.data(), A.rows(), B.data(), B.rows(), C.data(), C.rows());
}
Mat mul(const Mat& A, const Mat& B) { Mat C; mul(A, B, C); return C; }
Mat tmul(const Mat& A, const Mat& B) { Mat C; tmul(A, B, C); return C; }

// rho = sum_m u p, and with gga its gradient g_e = 2 sum_m u d_e(p), for
// u = p D with symmetric D.
void density_from(const AoValues& ao, const Mat& u, bool gga, Vec& rho, Vec* g) {
  const int n = static_cast<int>(u.rows());
  const double* p[4] = {ao.phi.data(), ao.dx.data(), ao.dy.data(), ao.dz.data()};
  rho.resize(n);
  double* out[4] = {rho.data(), nullptr, nullptr, nullptr};
  if (gga) for (int e = 0; e < 3; ++e) { g[e].resize(n); out[1 + e] = g[e].data(); }
  kernels().rowdots(n, static_cast<int>(u.cols()), u.data(), gga ? 4 : 1, p, out);
  if (gga) for (int e = 0; e < 3; ++e) g[e] *= 2;
}

// M = p^T (a0 p + sum_e a_e d_e(p)); the potential is M + M^T.
void half_potential(const AoValues& ao, bool gga, const Vec& a0, const Vec* a, Mat& scratch, Mat& M) {
  const int n = static_cast<int>(ao.phi.rows()), nl = static_cast<int>(ao.phi.cols());
  const double* p[4] = {ao.phi.data(), ao.dx.data(), ao.dy.data(), ao.dz.data()};
  const double* c[4] = {a0.data(), nullptr, nullptr, nullptr};
  if (gga) for (int e = 0; e < 3; ++e) c[1 + e] = a[e].data();
  scratch.resize(n, nl);
  kernels().combine(n, nl, gga ? 4 : 1, p, c, scratch.data());
  tmul(ao.phi, scratch, M);
}

// D(idx, idx) and V(idx, idx) += M + M^T, without Eigen's per-element index checks.
void gather(const Mat& D, const std::vector<int>& idx, Mat& out) {
  const int nl = static_cast<int>(idx.size());
  out.resize(nl, nl);
  for (int j = 0; j < nl; ++j) {
    const double* c = D.data() + static_cast<size_t>(idx[j]) * D.rows();
    double* o = out.data() + static_cast<size_t>(j) * nl;
    for (int i = 0; i < nl; ++i) o[i] = c[idx[i]];
  }
}
void scatter_sym(const Mat& M, const std::vector<int>& idx, Mat& V) {
  const int nl = static_cast<int>(idx.size());
  for (int j = 0; j < nl; ++j) {
    double* c = V.data() + static_cast<size_t>(idx[j]) * V.rows();
    for (int i = 0; i < nl; ++i) c[idx[i]] += M(i, j) + M(j, i);
  }
}

// tau = 1/2 sum_e sum_mn D_mn d_e(p_m) d_e(p_n), the kinetic-energy density
// in libxc's convention; t is scratch.
void tau_from(const AoValues& ao, const Mat& D, Mat& t, Vec& tau) {
  const int n = static_cast<int>(ao.phi.rows()), nl = static_cast<int>(ao.phi.cols());
  const Mat* d[3] = {&ao.dx, &ao.dy, &ao.dz};
  tau = Vec::Zero(n);
  Vec part(n);
  for (int e = 0; e < 3; ++e) {
    mul(*d[e], D, t);
    const double* pe = d[e]->data();
    double* o = part.data();
    kernels().rowdots(n, nl, t.data(), 1, &pe, &o);
    tau += 0.5 * part;
  }
}

// M += sum_e d_e(p)^T (c d_e(p)) / 4: with M + M^T the potential of tau,
// 1/2 vtau grad(p_m) . grad(p_n), for c = w vtau.
void add_tau_potential(const AoValues& ao, const Vec& c, Mat& scratch, Mat& prod, Mat& M) {
  const int n = static_cast<int>(ao.phi.rows()), nl = static_cast<int>(ao.phi.cols());
  const Mat* d[3] = {&ao.dx, &ao.dy, &ao.dz};
  const Vec q = 0.25 * c;
  const double* a = q.data();
  scratch.resize(n, nl);
  for (int e = 0; e < 3; ++e) {
    const double* pe = d[e]->data();
    kernels().combine(n, nl, 1, &pe, &a, scratch.data());
    tmul(*d[e], scratch, prod);
    M += prod;
  }
}

// Recursive bisection along the longest side so that each leaf is compact.
// The halves are independent tasks; the caller sorts the leaves by position.
void bisect(const Grid& g, std::vector<size_t>& idx, size_t lo, size_t hi, std::vector<std::pair<size_t, size_t>>& leaves) {
  if (hi - lo <= static_cast<size_t>(kBatch)) {
#pragma omp critical(qm_bisect)
    leaves.emplace_back(lo, hi);
    return;
  }
  double mn[3] = {1e300, 1e300, 1e300}, mx[3] = {-1e300, -1e300, -1e300};
  for (size_t k = lo; k < hi; ++k) {
    const double p[3] = {g.x[idx[k]], g.y[idx[k]], g.z[idx[k]]};
    for (int c = 0; c < 3; ++c) { mn[c] = std::min(mn[c], p[c]); mx[c] = std::max(mx[c], p[c]); }
  }
  int ax = 0;
  for (int c = 1; c < 3; ++c) if (mx[c] - mn[c] > mx[ax] - mn[ax]) ax = c;
  const std::vector<double>& v = ax == 0 ? g.x : (ax == 1 ? g.y : g.z);
  const size_t mid = (lo + hi) / 2;
  std::nth_element(idx.begin() + lo, idx.begin() + mid, idx.begin() + hi, [&](size_t a, size_t b) { return v[a] < v[b]; });
#pragma omp task shared(g, idx, leaves) if (mid - lo > 4000)
  bisect(g, idx, lo, mid, leaves);
  bisect(g, idx, mid, hi, leaves);
#pragma omp taskwait
}
}  // namespace

XcIntegrator::XcIntegrator(const Basis& b, const FunctionalSpec& f, Grid g)
    : basis_(b), spec_(f), impl_(new Impl) {
  Timed tm("grid batches");
  std::vector<size_t> idx(g.size());
  for (size_t k = 0; k < idx.size(); ++k) idx[k] = k;
  std::vector<std::pair<size_t, size_t>> leaves;
#pragma omp parallel
#pragma omp single
  bisect(g, idx, 0, idx.size(), leaves);
  std::sort(leaves.begin(), leaves.end());
  for (size_t k = 0; k < idx.size(); ++k) {
    grid_.x.push_back(g.x[idx[k]]); grid_.y.push_back(g.y[idx[k]]);
    grid_.z.push_back(g.z[idx[k]]); grid_.w.push_back(g.w[idx[k]]);
    grid_.atom.push_back(g.atom[idx[k]]);
  }
  for (const auto& lf : leaves) {
    Impl::Batch B;
    B.g0 = lf.first;
    B.n = static_cast<int>(lf.second - lf.first);
    double mn[3] = {1e300, 1e300, 1e300}, mx[3] = {-1e300, -1e300, -1e300};
    for (size_t k = lf.first; k < lf.second; ++k) {
      const double p[3] = {grid_.x[k], grid_.y[k], grid_.z[k]};
      for (int c = 0; c < 3; ++c) { mn[c] = std::min(mn[c], p[c]); mx[c] = std::max(mx[c], p[c]); }
    }
    for (int is = 0; is < basis_.nshl(); ++is) {
      const Shell& s = basis_.shells()[is];
      double d2 = 0;  // squared distance from the shell centre to the batch's bounding box
      for (int c = 0; c < 3; ++c) {
        const double d = std::max({mn[c] - s.center[c], s.center[c] - mx[c], 0.0});
        d2 += d * d;
      }
      if (d2 > s.extent * s.extent) continue;
      B.shells.push_back(is);
      for (int k = 0; k < s.nao; ++k) { B.ao.push_back(s.ao0 + k); B.aoatom.push_back(s.atom); }
    }
    if (!B.shells.empty()) impl_->batches.push_back(std::move(B));
  }
}
XcIntegrator::~XcIntegrator() = default;

namespace {
struct Func {
  xc_func_type f;
  Func(int id, int pol) {
    if (xc_func_init(&f, id, pol ? XC_POLARIZED : XC_UNPOLARIZED) != 0) throw Error("libxc: cannot init functional");
  }
  ~Func() { xc_func_end(&f); }
};

bool is_mgga(const xc_func_type* p) {
  const int fam = p->info->family;
#ifdef XC_FAMILY_HYB_MGGA
  if (fam == XC_FAMILY_HYB_MGGA) return true;
#endif
  return fam == XC_FAMILY_MGGA;
}

// libxc derivatives of the energy density in libxc's own layout, per point:
// unpolarised (ns = 1; total rho and sigma) vr, vs, frr, frs, fss one value
// each; polarised (ns = 2; rho_a, rho_b and sigma_aa, ab, bb) 2, 3, 3, 6, 6.
struct Kern {
  int ns = 1;
  std::vector<double> vr, vs, frr, frs, fss;
};
void eval_kernel(std::vector<std::unique_ptr<Func>>& fs, bool gga, int ns, int n, const double* rho, const double* sig, Kern& k) {
  const bool pol = ns == 2;
  const size_t nr = pol ? 2 : 1, nsg = pol ? 3 : 1, nrr = pol ? 3 : 1, n6 = pol ? 6 : 1;
  k.ns = ns;
  k.vr.assign(nr * n, 0.0); k.frr.assign(nrr * n, 0.0);
  k.vs.assign(gga ? nsg * n : 0, 0.0); k.frs.assign(gga ? n6 * n : 0, 0.0); k.fss.assign(gga ? n6 * n : 0, 0.0);
  std::vector<double> a(nr * n), b(nsg * n), c(nrr * n), d(n6 * n), e(n6 * n);
  auto add = [](std::vector<double>& to, const std::vector<double>& from) {
    for (size_t i = 0; i < to.size(); ++i) to[i] += from[i];
  };
  for (auto& fp : fs) {
    const xc_func_type* p = &fp->f;
    if (p->info->family == XC_FAMILY_LDA) {
      xc_lda_vxc_fxc(p, n, rho, a.data(), c.data());
      add(k.vr, a); add(k.frr, c);
    } else {
      xc_gga_vxc_fxc(p, n, rho, sig, a.data(), b.data(), c.data(), d.data(), e.data());
      add(k.vr, a); add(k.vs, b); add(k.frr, c); add(k.frs, d); add(k.fss, e);
    }
  }
}

double dot3(const double* x, const double* y) { return x[0] * y[0] + x[1] * y[1] + x[2] * y[2]; }

// df/drho_s (vr[s]) and Gamma_s = df/d(grad rho_s) (G[3s+e]) at point g;
// gr[3s+e] is grad rho_s.  Unpolarised: one channel, the total density.
void xc_first(const Kern& K, bool gga, int g, const double* gr, double* vr, double* G) {
  if (K.ns == 1) {
    vr[0] = K.vr[g];
    if (gga) for (int e = 0; e < 3; ++e) G[e] = 2 * K.vs[g] * gr[e];
    return;
  }
  vr[0] = K.vr[2 * g]; vr[1] = K.vr[2 * g + 1];
  if (!gga) return;
  const double* vs = &K.vs[3 * g];
  for (int e = 0; e < 3; ++e) {
    G[e] = 2 * vs[0] * gr[e] + vs[1] * gr[3 + e];
    G[3 + e] = 2 * vs[2] * gr[3 + e] + vs[1] * gr[e];
  }
}

// The change of vr and Gamma for a change dr[s], dg[3s+e] of the densities
// and their gradients (dGamma includes vsigma times the change of
// dsigma/dgrad).
void xc_respond(const Kern& K, bool gga, int g, const double* gr, const double* dr, const double* dg, double* dvr, double* dG) {
  if (K.ns == 1) {
    if (!gga) { dvr[0] = K.frr[g] * dr[0]; return; }
    const double ds = 2 * dot3(gr, dg);
    dvr[0] = K.frr[g] * dr[0] + K.frs[g] * ds;
    const double dvs = K.frs[g] * dr[0] + K.fss[g] * ds;
    for (int e = 0; e < 3; ++e) dG[e] = 2 * (dvs * gr[e] + K.vs[g] * dg[e]);
    return;
  }
  const double* rr = &K.frr[3 * g];  // aa ab bb
  if (!gga) {
    dvr[0] = rr[0] * dr[0] + rr[1] * dr[1];
    dvr[1] = rr[1] * dr[0] + rr[2] * dr[1];
    return;
  }
  const double *ga = gr, *gb = gr + 3, *dga = dg, *dgb = dg + 3;
  const double ds[3] = {2 * dot3(ga, dga), dot3(ga, dgb) + dot3(gb, dga), 2 * dot3(gb, dgb)};
  const double* rs = &K.frs[6 * g];  // (rho_s, sigma_k) at 3s+k
  const double* ss = &K.fss[6 * g];  // upper triangle of (sigma_k, sigma_l)
  const double* vs = &K.vs[3 * g];
  static const int ut[3][3] = {{0, 1, 2}, {1, 3, 4}, {2, 4, 5}};
  for (int s = 0; s < 2; ++s)
    dvr[s] = rr[s] * dr[0] + rr[s + 1] * dr[1] + rs[3 * s] * ds[0] + rs[3 * s + 1] * ds[1] + rs[3 * s + 2] * ds[2];
  double dvs[3];
  for (int k = 0; k < 3; ++k)
    dvs[k] = rs[k] * dr[0] + rs[3 + k] * dr[1] + ss[ut[k][0]] * ds[0] + ss[ut[k][1]] * ds[1] + ss[ut[k][2]] * ds[2];
  for (int e = 0; e < 3; ++e) {
    dG[e] = 2 * dvs[0] * ga[e] + dvs[1] * gb[e] + 2 * vs[0] * dga[e] + vs[1] * dgb[e];
    dG[3 + e] = 2 * dvs[2] * gb[e] + dvs[1] * ga[e] + 2 * vs[2] * dgb[e] + vs[1] * dga[e];
  }
}

// libxc inputs from the channels' densities and gradients.
void xc_inputs(int ns, int n, bool gga, const Vec* rho, const Vec (*gr)[3], std::vector<double>& r, std::vector<double>& s) {
  r.resize(static_cast<size_t>(ns) * n);
  s.resize(gga ? static_cast<size_t>(ns == 2 ? 3 : 1) * n : 0);
  for (int g = 0; g < n; ++g) {
    for (int c = 0; c < ns; ++c) r[ns * g + c] = rho[c][g];
    if (!gga) continue;
    auto d = [&](int a, int b) { return gr[a][0][g] * gr[b][0][g] + gr[a][1][g] * gr[b][1][g] + gr[a][2][g] * gr[b][2][g]; };
    if (ns == 1) s[g] = d(0, 0);
    else { s[3 * g] = d(0, 0); s[3 * g + 1] = d(0, 1); s[3 * g + 2] = d(1, 1); }
  }
}
}  // namespace

bool xc_kernel_supported(const FunctionalSpec& f) {
  if (f.mgga) return false;  // no tau terms in kernel() or hessian_terms()
  for (int id : f.libxc_ids) {
    Func fn(id, 0);
    const int fam = fn.f.info->family;
    if (fam != XC_FAMILY_LDA && fam != XC_FAMILY_GGA && fam != XC_FAMILY_HYB_GGA) return false;
    if (!(fn.f.info->flags & XC_FLAGS_HAVE_FXC)) return false;
  }
  return true;
}

bool xc_analytic_hessian_supported(const FunctionalSpec& f) {
  return !f.range_separated() && xc_kernel_supported(f);
}

double XcIntegrator::compute(const Mat& Da, const Mat& Db, bool closed, Mat& Va, Mat& Vb, double* nel) {
  Timed tm("XC energy+potential");
  const int nb = basis_.nbf();
  const bool gga = spec_.gga, mgga = spec_.mgga;
  const int deriv = gga ? 1 : 0;
  const int blk = kBatch;
  const int nblk = static_cast<int>(impl_->batches.size());
  Va = Mat::Zero(nb, nb);
  Vb = Mat::Zero(nb, nb);
  double Exc = 0, ne = 0;
  const int pol = closed ? 0 : 1;
#pragma omp parallel
  {
    std::vector<std::unique_ptr<Func>> fs;
    for (int id : spec_.libxc_ids) fs.emplace_back(new Func(id, pol));
    Mat Vat = Mat::Zero(nb, nb), Vbt = Mat::Zero(nb, nb);
    double Et = 0, net = 0;
    AoValues ao;
    Mat Dl, t, Ml, Mt;
    std::vector<double> xyz(3 * blk);
#pragma omp for schedule(dynamic)
    for (int ib = 0; ib < nblk; ++ib) {
      const Impl::Batch& B = impl_->batches[ib];
      const size_t g0 = B.g0;
      const int n = B.n;
      for (int g = 0; g < n; ++g) {
        xyz[3 * g] = grid_.x[g0 + g]; xyz[3 * g + 1] = grid_.y[g0 + g]; xyz[3 * g + 2] = grid_.z[g0 + g];
      }
      eval_ao(basis_, xyz.data(), n, deriv, ao, &B.shells);
      // densities and their gradients per spin
      Vec ra, rb, ga[3], gb[3], ka, kb;  // k: tau
      gather(Da, B.ao, Dl);
      mul(ao.phi, Dl, t);
      density_from(ao, t, gga, ra, ga);
      if (mgga) tau_from(ao, Dl, t, ka);
      if (!closed) {
        gather(Db, B.ao, Dl);
        mul(ao.phi, Dl, t);
        density_from(ao, t, gga, rb, gb);
        if (mgga) tau_from(ao, Dl, t, kb);
      } else {
        rb = ra;
        kb = ka;
        if (gga) for (int e = 0; e < 3; ++e) gb[e] = ga[e];
      }
      const Vec &gax = ga[0], &gay = ga[1], &gaz = ga[2], &gbx = gb[0], &gby = gb[1], &gbz = gb[2];
      // libxc inputs
      std::vector<double> rho(closed ? n : 2 * n), sig(gga ? (closed ? n : 3 * n) : 0);
      std::vector<double> zk(n), vrho(closed ? n : 2 * n), vsig(gga ? (closed ? n : 3 * n) : 0);
      std::vector<double> e_acc(n, 0.0), vr_acc(rho.size(), 0.0), vs_acc(sig.size(), 0.0);
      // tau and the Laplacian (always zero: no functional here reads it) per channel
      std::vector<double> tau(mgga ? rho.size() : 0), lap(tau.size(), 0.0), vtau(tau.size()), vlap(tau.size()), vt_acc(tau.size(), 0.0);
      for (int g = 0; g < n; ++g) {
        if (mgga) {
          if (closed) tau[g] = 2 * ka[g];
          else { tau[2 * g] = ka[g]; tau[2 * g + 1] = kb[g]; }
        }
        if (closed) {
          rho[g] = 2 * ra[g];
          if (gga) { double X = gax[g] * 2, Y = gay[g] * 2, Z = gaz[g] * 2; sig[g] = X * X + Y * Y + Z * Z; }
        } else {
          rho[2 * g] = ra[g]; rho[2 * g + 1] = rb[g];
          if (gga) {
            sig[3 * g] = gax[g] * gax[g] + gay[g] * gay[g] + gaz[g] * gaz[g];
            sig[3 * g + 1] = gax[g] * gbx[g] + gay[g] * gby[g] + gaz[g] * gbz[g];
            sig[3 * g + 2] = gbx[g] * gbx[g] + gby[g] * gby[g] + gbz[g] * gbz[g];
          }
        }
        net += grid_.w[g0 + g] * (ra[g] + rb[g]);
      }
      for (auto& fp : fs) {
        std::fill(zk.begin(), zk.end(), 0.0);
        std::fill(vrho.begin(), vrho.end(), 0.0);
        std::fill(vsig.begin(), vsig.end(), 0.0);
        const xc_func_type* p = &fp->f;
        if (p->info->family == XC_FAMILY_LDA)
          xc_lda_exc_vxc(p, n, rho.data(), zk.data(), vrho.data());
        else if (is_mgga(p)) {
          xc_mgga_exc_vxc(p, n, rho.data(), sig.data(), lap.data(), tau.data(), zk.data(), vrho.data(), vsig.data(), vlap.data(),
                          vtau.data());
          for (size_t k = 0; k < vt_acc.size(); ++k) vt_acc[k] += vtau[k];
        } else
          xc_gga_exc_vxc(p, n, rho.data(), sig.data(), zk.data(), vrho.data(), vsig.data());
        for (int g = 0; g < n; ++g) e_acc[g] += zk[g];
        for (size_t k = 0; k < vr_acc.size(); ++k) vr_acc[k] += vrho[k];
        for (size_t k = 0; k < vs_acc.size(); ++k) vs_acc[k] += vsig[k];
      }
      // energy and potential pieces
      for (int g = 0; g < n; ++g) {
        const double w = grid_.w[g0 + g];
        Et += w * (closed ? rho[g] : rho[2 * g] + rho[2 * g + 1]) * e_acc[g];
      }
      Vec a0(n), av[3];
      if (gga) for (int e = 0; e < 3; ++e) av[e].resize(n);
      for (int s = 0; s < (closed ? 1 : 2); ++s) {
        const Vec *gs = s ? gb : ga, *go = s ? ga : gb;  // this spin's gradient and the other's
        for (int g = 0; g < n; ++g) {
          const double w = grid_.w[g0 + g];
          a0[g] = 0.5 * w * (closed ? vr_acc[g] : vr_acc[2 * g + s]);
          if (!gga) continue;
          // closed: 2 vsigma grad(rho_total), with grad(rho_total) = 2 ga
          const double same = closed ? 4 * vs_acc[g] : 2 * vs_acc[3 * g + 2 * s], other = closed ? 0.0 : vs_acc[3 * g + 1];
          for (int e = 0; e < 3; ++e) av[e][g] = w * (same * gs[e][g] + other * go[e][g]);
        }
        half_potential(ao, gga, a0, av, t, Ml);
        if (mgga) {
          Vec c(n);
          for (int g = 0; g < n; ++g) c[g] = grid_.w[g0 + g] * (closed ? vt_acc[g] : vt_acc[2 * g + s]);
          add_tau_potential(ao, c, t, Mt, Ml);
        }
        scatter_sym(Ml, B.ao, s ? Vbt : Vat);
      }
    }
#pragma omp critical
    {
      Va += Vat; Vb += Vbt; Exc += Et; ne += net;
    }
  }
  if (closed) Vb = Va;
  if (nel) *nel = ne;
  return Exc;
}

XcEnergyParts XcIntegrator::energy_parts(const Mat& Da, const Mat& Db, bool closed) {
  Timed tm("XC exchange and correlation");
  const bool gga = spec_.gga, mgga = spec_.mgga;
  const int blk = kBatch;
  const int nblk = static_cast<int>(impl_->batches.size());
  const int pol = closed ? 0 : 1;
  XcEnergyParts out;
  // Each libxc part is evaluated from its initialised parent, so the parts of a
  // range-separated functional keep the parent's omega and weights.
  auto kind_of = [](const xc_func_type* p) {
    const int k = p->info->kind;
    return k == XC_EXCHANGE ? 0 : k == XC_CORRELATION ? 1 : 2;
  };
  double sum[3] = {0, 0, 0};
#pragma omp parallel
  {
    std::vector<std::unique_ptr<Func>> fs;
    for (int id : spec_.libxc_ids) fs.emplace_back(new Func(id, pol));
    struct Part { const xc_func_type* p; double w; int kind; };
    std::vector<Part> parts;
    for (auto& f : fs) {
      const xc_func_type* p = &f->f;
      if (p->n_func_aux == 0) parts.push_back({p, 1.0, kind_of(p)});
      for (int i = 0; i < p->n_func_aux; ++i) parts.push_back({p->func_aux[i], p->mix_coef[i], kind_of(p->func_aux[i])});
    }
    double st[3] = {0, 0, 0};
    AoValues ao;
    Mat Dl, t;
    std::vector<double> xyz(3 * blk);
#pragma omp for schedule(dynamic)
    for (int ib = 0; ib < nblk; ++ib) {
      const Impl::Batch& B = impl_->batches[ib];
      const size_t g0 = B.g0;
      const int n = B.n;
      for (int g = 0; g < n; ++g) {
        xyz[3 * g] = grid_.x[g0 + g]; xyz[3 * g + 1] = grid_.y[g0 + g]; xyz[3 * g + 2] = grid_.z[g0 + g];
      }
      eval_ao(basis_, xyz.data(), n, gga ? 1 : 0, ao, &B.shells);
      Vec rho[2], gr[2][3], ka, kb;
      gather(Da, B.ao, Dl);
      mul(ao.phi, Dl, t);
      density_from(ao, t, gga, rho[0], gr[0]);
      if (mgga) tau_from(ao, Dl, t, ka);
      if (!closed) {
        gather(Db, B.ao, Dl);
        mul(ao.phi, Dl, t);
        density_from(ao, t, gga, rho[1], gr[1]);
        if (mgga) tau_from(ao, Dl, t, kb);
      } else {
        // libxc's unpolarised input is the total density: twice the alpha one.
        rho[0] *= 2;
        if (gga) for (int e = 0; e < 3; ++e) gr[0][e] *= 2;
        ka *= 2;
      }
      const int ns = closed ? 1 : 2;
      std::vector<double> r, s;
      xc_inputs(ns, n, gga, rho, gr, r, s);
      std::vector<double> tau(mgga ? r.size() : 0), lap(tau.size(), 0.0), zk(n);
      for (int g = 0; mgga && g < n; ++g) {
        if (closed) tau[g] = ka[g];
        else { tau[2 * g] = ka[g]; tau[2 * g + 1] = kb[g]; }
      }
      for (const Part& q : parts) {
        std::fill(zk.begin(), zk.end(), 0.0);
        if (q.p->info->family == XC_FAMILY_LDA) xc_lda_exc(q.p, n, r.data(), zk.data());
        else if (is_mgga(q.p)) xc_mgga_exc(q.p, n, r.data(), s.data(), lap.data(), tau.data(), zk.data());
        else xc_gga_exc(q.p, n, r.data(), s.data(), zk.data());
        double e = 0;
        for (int g = 0; g < n; ++g) e += grid_.w[g0 + g] * (closed ? r[g] : r[2 * g] + r[2 * g + 1]) * zk[g];
        st[q.kind] += q.w * e;
      }
    }
#pragma omp critical
    for (int k = 0; k < 3; ++k) sum[k] += st[k];
  }
  out.x = sum[0];
  out.c = sum[1];
  out.split = sum[2] == 0.0;
  return out;
}

void XcIntegrator::gradient(const Mat& Da, const Mat& Db, bool closed, std::vector<double>& grad) {
  Timed tm("XC gradient");
  const int nb = basis_.nbf();
  const bool gga = spec_.gga, mgga = spec_.mgga;
  const int blk = kBatch;
  const int nblk = static_cast<int>(impl_->batches.size());
  const int natm = basis_.natm();
  grad.assign(3 * natm, 0.0);
  const int pol = closed ? 0 : 1;
#pragma omp parallel
  {
    std::vector<std::unique_ptr<Func>> fs;
    for (int id : spec_.libxc_ids) fs.emplace_back(new Func(id, pol));
    std::vector<double> gt(3 * natm, 0.0);
    AoValues ao;
    std::vector<double> xyz(3 * blk);
    BeckePartition becke(basis_.molecule());
#pragma omp for schedule(dynamic)
    for (int ib = 0; ib < nblk; ++ib) {
      const Impl::Batch& B = impl_->batches[ib];
      const size_t g0 = B.g0;
      const int n = B.n, nl = static_cast<int>(B.ao.size());
      for (int g = 0; g < n; ++g) {
        xyz[3 * g] = grid_.x[g0 + g]; xyz[3 * g + 1] = grid_.y[g0 + g]; xyz[3 * g + 2] = grid_.z[g0 + g];
      }
      eval_ao(basis_, xyz.data(), n, gga ? 2 : 1, ao, &B.shells);
      const Mat Das = Da(B.ao, B.ao), Dbs = closed ? Das : Db(B.ao, B.ao);
      const Mat* dphi[3] = {&ao.dx, &ao.dy, &ao.dz};
      const Mat* hess[3][3] = {{&ao.dxx, &ao.dxy, &ao.dxz}, {&ao.dxy, &ao.dyy, &ao.dyz}, {&ao.dxz, &ao.dyz, &ao.dzz}};
      const Mat ta = mul(ao.phi, Das);
      const Vec ra = (ta.array() * ao.phi.array()).rowwise().sum();
      Mat tb;
      Vec rb = ra;
      if (!closed) { tb = mul(ao.phi, Dbs); rb = (tb.array() * ao.phi.array()).rowwise().sum(); }
      Mat tda[3], tdb[3];  // grad(phi) * D
      Vec ga[3], gb[3];    // grad(rho_spin)
      if (gga) {
        for (int d = 0; d < 3; ++d) {
          mul(*dphi[d], Das, tda[d]);
          ga[d] = 2 * (ta.array() * dphi[d]->array()).rowwise().sum();
          if (!closed) {
            mul(*dphi[d], Dbs, tdb[d]);
            gb[d] = 2 * (tb.array() * dphi[d]->array()).rowwise().sum();
          } else gb[d] = ga[d];
        }
      }
      std::vector<double> rho(closed ? n : 2 * n), sig(gga ? (closed ? n : 3 * n) : 0);
      std::vector<double> zk(n), vrho(rho.size()), vsig(sig.size());
      std::vector<double> e_acc(n, 0.0), vr_acc(rho.size(), 0.0), vs_acc(sig.size(), 0.0);
      std::vector<double> tau(mgga ? rho.size() : 0), lap(tau.size(), 0.0), vtau(tau.size()), vlap(tau.size()), vt_acc(tau.size(), 0.0);
      if (mgga) {  // tau_s = 1/2 sum_e grad_e(phi) D_s . grad_e(phi)
        Vec ka = Vec::Zero(n), kb = Vec::Zero(n);
        for (int e = 0; e < 3; ++e) {
          ka += 0.5 * (tda[e].array() * dphi[e]->array()).rowwise().sum().matrix();
          if (!closed) kb += 0.5 * (tdb[e].array() * dphi[e]->array()).rowwise().sum().matrix();
        }
        for (int g = 0; g < n; ++g) {
          if (closed) tau[g] = 2 * ka[g];
          else { tau[2 * g] = ka[g]; tau[2 * g + 1] = kb[g]; }
        }
      }
      for (int g = 0; g < n; ++g) {
        if (closed) {
          rho[g] = 2 * ra[g];
          if (gga) { double X = 2 * ga[0][g], Y = 2 * ga[1][g], Z = 2 * ga[2][g]; sig[g] = X * X + Y * Y + Z * Z; }
        } else {
          rho[2 * g] = ra[g]; rho[2 * g + 1] = rb[g];
          if (gga) {
            sig[3 * g] = ga[0][g] * ga[0][g] + ga[1][g] * ga[1][g] + ga[2][g] * ga[2][g];
            sig[3 * g + 1] = ga[0][g] * gb[0][g] + ga[1][g] * gb[1][g] + ga[2][g] * gb[2][g];
            sig[3 * g + 2] = gb[0][g] * gb[0][g] + gb[1][g] * gb[1][g] + gb[2][g] * gb[2][g];
          }
        }
      }
      for (auto& fp : fs) {
        std::fill(zk.begin(), zk.end(), 0.0);
        std::fill(vrho.begin(), vrho.end(), 0.0);
        std::fill(vsig.begin(), vsig.end(), 0.0);
        const xc_func_type* p = &fp->f;
        if (p->info->family == XC_FAMILY_LDA) xc_lda_exc_vxc(p, n, rho.data(), zk.data(), vrho.data());
        else if (is_mgga(p)) {
          xc_mgga_exc_vxc(p, n, rho.data(), sig.data(), lap.data(), tau.data(), zk.data(), vrho.data(), vsig.data(), vlap.data(),
                          vtau.data());
          for (size_t k = 0; k < vt_acc.size(); ++k) vt_acc[k] += vtau[k];
        } else xc_gga_exc_vxc(p, n, rho.data(), sig.data(), zk.data(), vrho.data(), vsig.data());
        for (int g = 0; g < n; ++g) e_acc[g] += zk[g];
        for (size_t k = 0; k < vr_acc.size(); ++k) vr_acc[k] += vrho[k];
        for (size_t k = 0; k < vs_acc.size(); ++k) vs_acc[k] += vsig[k];
      }
      // One spin's part: -2 sum_{mu on A, nu} D_mu,nu int [ v_rho d_x(phi_mu) phi_nu
      // + g . grad(d_x(phi_mu) phi_nu) + 1/2 w vtau grad(d_x(phi_mu)) . grad(phi_nu) ],
      // with the g vector compute() puts in the potential.
      auto spin_term = [&](const Mat& t, const Mat* td, const Vec& vrw, const Vec* gv, const Vec& tw, double factor) {
        for (int d = 0; d < 3; ++d) {
          Mat A = dphi[d]->array() * (t.array().colwise() * vrw.array());
          if (gga)
            for (int e = 0; e < 3; ++e)
              A.array() += (hess[d][e]->array() * t.array() + dphi[d]->array() * td[e].array()).colwise() * gv[e].array();
          if (mgga)
            for (int e = 0; e < 3; ++e) A.array() += (hess[d][e]->array() * td[e].array()).colwise() * (0.5 * tw.array());
          const Vec col = A.colwise().sum();
          for (int m = 0; m < nl; ++m) gt[3 * B.aoatom[m] + d] -= 2 * factor * col(m);
          // The points move with their atom: at a point only the distances to
          // the basis functions count, so its own atom takes the opposite sum.
          const Vec row = A.rowwise().sum();
          for (int g = 0; g < n; ++g) gt[3 * grid_.atom[g0 + g] + d] += 2 * factor * row(g);
        }
      };
      Vec vra(n), vrb(n), gva[3], gvb[3], twa(mgga ? n : 0), twb(mgga ? n : 0);  // tw: w vtau
      for (int d = 0; d < 3; ++d) { gva[d] = Vec::Zero(n); gvb[d] = Vec::Zero(n); }
      for (int g = 0; g < n; ++g) {
        const double w = grid_.w[g0 + g];
        if (mgga) {
          twa[g] = w * (closed ? vt_acc[g] : vt_acc[2 * g]);
          if (!closed) twb[g] = w * vt_acc[2 * g + 1];
        }
        if (closed) {
          vra[g] = w * vr_acc[g];
          if (gga) for (int d = 0; d < 3; ++d) gva[d][g] = 4 * w * vs_acc[g] * ga[d][g];
        } else {
          vra[g] = w * vr_acc[2 * g];
          vrb[g] = w * vr_acc[2 * g + 1];
          if (gga) {
            const double vaa = vs_acc[3 * g], vab = vs_acc[3 * g + 1], vbb = vs_acc[3 * g + 2];
            for (int d = 0; d < 3; ++d) {
              gva[d][g] = w * (2 * vaa * ga[d][g] + vab * gb[d][g]);
              gvb[d][g] = w * (2 * vbb * gb[d][g] + vab * ga[d][g]);
            }
          }
        }
      }
      spin_term(ta, tda, vra, gva, twa, closed ? 2.0 : 1.0);
      if (!closed) spin_term(tb, tdb, vrb, gvb, twb, 1.0);
      for (int g = 0; g < n; ++g) {
        const double e = grid_.w[g0 + g] * (closed ? rho[g] : rho[2 * g] + rho[2 * g + 1]) * e_acc[g];
        if (e != 0) becke.add_log_gradient(grid_.atom[g0 + g], &xyz[3 * g], e, gt.data());
      }
    }
#pragma omp critical
    for (int k = 0; k < 3 * natm; ++k) grad[k] += gt[k];
  }
}

// The Vxc matrix of channel s is V_mn = sum_g w [vr_s phi_m phi_n + Gamma_s . grad(phi_m phi_n)].
// A first-order density (drho, dgrad) changes it through vr and Gamma
// (xc_respond); a0 and ad below are the coefficients of phi_m phi_n and of
// grad_d(phi_m phi_n) in that change.  With q = phi C, b = phi W, v = q W^T:
// drho = 2 sum_i q_i b_i, dgrad = 2 (sum_i grad(q_i) b_i + sum_m v_m grad(phi_m)),
// and dV C = phi^T (A C) + A^T q for dV = phi^T A + A^T phi: products with the
// occupied orbitals only, instead of nbf x nbf ones.
std::vector<std::vector<Mat>> XcIntegrator::kernel(const std::vector<Mat>& C, const std::vector<std::vector<Mat>>& W) {
  Timed tm("XC kernel (CPHF)");
  if (spec_.mgga) throw Error("no response kernel for the meta-GGA " + spec_.name);
  const int nb = basis_.nbf(), ns = static_cast<int>(C.size()), nd = static_cast<int>(W[0].size());
  const bool gga = spec_.gga;
  const double occ = ns == 1 ? 2.0 : 1.0;  // one channel is the total density
  const int np = gga ? 4 : 1, nblk = static_cast<int>(impl_->batches.size());
  std::vector<std::vector<Mat>> out(ns);
  for (int s = 0; s < ns; ++s) out[s].assign(nd, Mat::Zero(nb, C[s].cols()));
#pragma omp parallel
  {
    std::vector<std::unique_ptr<Func>> fs;
    for (int id : spec_.libxc_ids) fs.emplace_back(new Func(id, ns == 2));
    std::vector<std::vector<Mat>> ot(ns);
    for (int s = 0; s < ns; ++s) ot[s].assign(nd, Mat::Zero(nb, C[s].cols()));
    AoValues ao;
    std::vector<double> xyz(3 * kBatch), rin, sgin;
    Kern K;
    constexpr int kSet = 8;
    Mat Cl, WT, v, A, M1, Wl[2], b[2], AC[2], M2[2], q[2][4];  // q[s][0..3]: occupied orbitals and their gradients
    double dr[2][kBatch], dg[2][3][kBatch], a0[2][kBatch], ad[2][3][kBatch], h[3][kBatch];
#pragma omp for schedule(dynamic)
    for (int ib = 0; ib < nblk; ++ib) {
      const Impl::Batch& B = impl_->batches[ib];
      const size_t g0 = B.g0;
      const int n = B.n, nl = static_cast<int>(B.ao.size());
      for (int g = 0; g < n; ++g) {
        xyz[3 * g] = grid_.x[g0 + g]; xyz[3 * g + 1] = grid_.y[g0 + g]; xyz[3 * g + 2] = grid_.z[g0 + g];
      }
      eval_ao(basis_, xyz.data(), n, gga ? 1 : 0, ao, &B.shells);
      const Mat* p[4] = {&ao.phi, &ao.dx, &ao.dy, &ao.dz};
      const double* pd[4] = {ao.phi.data(), ao.dx.data(), ao.dy.data(), ao.dz.data()};
      Vec rho[2], gr[2][3], w(n);
      for (int s = 0; s < ns; ++s) {
        const int no = static_cast<int>(C[s].cols());
        Cl.resize(nl, no);
        for (int i = 0; i < no; ++i)
          for (int m = 0; m < nl; ++m) Cl(m, i) = C[s](B.ao[m], i);
        for (int e = 0; e < np; ++e) mul(*p[e], Cl, q[s][e]);
        rho[s] = occ * (q[s][0].array().square()).rowwise().sum();
        if (gga) for (int e = 0; e < 3; ++e) gr[s][e] = 2 * occ * (q[s][0].array() * q[s][1 + e].array()).rowwise().sum();
      }
      const double* qd[2][4];
      for (int s = 0; s < ns; ++s)
        for (int e = 0; e < 4; ++e) qd[s][e] = q[s][e].data();
      for (int g = 0; g < n; ++g) w[g] = grid_.w[g0 + g];
      xc_inputs(ns, n, gga, rho, gr, rin, sgin);
      eval_kernel(fs, gga, ns, n, rin.data(), sgin.data(), K);
      // Eight perturbations at a time, so that phi is packed once for them.
      for (int k0 = 0; k0 < nd; k0 += kSet) {
        const int m8 = std::min(kSet, nd - k0);
        for (int s = 0; s < ns; ++s) {
          const int no = static_cast<int>(C[s].cols());
          Wl[s].resize(nl, no * m8);
          for (int k = 0; k < m8; ++k)
            for (int i = 0; i < no; ++i) {
              const double* c = W[s][k0 + k].data() + static_cast<size_t>(i) * nb;
              double* o = Wl[s].data() + static_cast<size_t>(k * no + i) * nl;
              for (int m = 0; m < nl; ++m) o[m] = c[B.ao[m]];
            }
          mul(ao.phi, Wl[s], b[s]);
          AC[s].resize(n, no * m8);
          M2[s].resize(nl, no * m8);
        }
        for (int k = 0; k < m8; ++k) {
          for (int s = 0; s < ns; ++s) {
            const int no = static_cast<int>(C[s].cols());
            double* o[4] = {dr[s], dg[s][0], dg[s][1], dg[s][2]};
            kernels().rowdots(n, no, b[s].data() + static_cast<size_t>(k * no) * n, np, qd[s], o);
            for (int g = 0; g < n; ++g) dr[s][g] *= 2 * occ;
            if (!gga) continue;
            WT = Wl[s].middleCols(k * no, no).transpose();
            mul(q[s][0], WT, v);
            double* oh[3] = {h[0], h[1], h[2]};
            kernels().rowdots(n, nl, v.data(), 3, pd + 1, oh);
            for (int e = 0; e < 3; ++e)
              for (int g = 0; g < n; ++g) dg[s][e][g] = 2 * occ * (dg[s][e][g] + h[e][g]);
          }
          for (int g = 0; g < n; ++g) {
            double grp[6] = {0}, drp[2], dgp[6] = {0}, dvr[2], dG[6];
            for (int s = 0; s < ns; ++s) {
              drp[s] = dr[s][g];
              if (gga) for (int e = 0; e < 3; ++e) { grp[3 * s + e] = gr[s][e][g]; dgp[3 * s + e] = dg[s][e][g]; }
            }
            xc_respond(K, gga, g, grp, drp, dgp, dvr, dG);
            for (int s = 0; s < ns; ++s) {
              a0[s][g] = (gga ? 0.5 : 1.0) * w[g] * dvr[s];  // LDA: A^T q is phi^T (A C) again
              if (gga) for (int e = 0; e < 3; ++e) ad[s][e][g] = w[g] * dG[3 * s + e];
            }
          }
          for (int s = 0; s < ns; ++s) {
            const int no = static_cast<int>(C[s].cols());
            const double* c[4] = {a0[s], ad[s][0], ad[s][1], ad[s][2]};
            kernels().combine(n, no, np, qd[s], c, AC[s].data() + static_cast<size_t>(k * no) * n);
            if (!gga) continue;
            A.resize(n, nl);
            kernels().combine(n, nl, 4, pd, c, A.data());
            tmul(A, q[s][0], M1);
            M2[s].middleCols(k * no, no) = M1;
          }
        }
        for (int s = 0; s < ns; ++s) {
          const int no = static_cast<int>(C[s].cols());
          tmul(ao.phi, AC[s], M1);
          if (gga) M1 += M2[s];
          for (int k = 0; k < m8; ++k)
            for (int i = 0; i < no; ++i) {
              double* o = ot[s][k0 + k].data() + static_cast<size_t>(i) * nb;
              const double* c = M1.data() + static_cast<size_t>(k * no + i) * nl;
              for (int m = 0; m < nl; ++m) o[B.ao[m]] += c[m];
            }
        }
      }
    }
#pragma omp critical
    for (int s = 0; s < ns; ++s)
      for (int k = 0; k < nd; ++k) out[s][k] += ot[s][k];
  }
  return out;
}

// Perturbation x = (atom A, direction c) moves the functions on A, so at fixed
// P_s: drho_s^x = -2 sum_{m on A} d_c(phi_m) (phi P_s)_m and dgrad^x its gradient;
// d2Exc/dxdy = kernel(drho^x, drho^y) + sum_g w sum_s [vr_s rho_s^xy + Gamma_s.grad(rho_s^xy)],
// rho_s^xy = 2 sum P_s [d_A,B d_cd(phi_m) phi_n + d_c(phi_m) d_d(phi_n), m on A, n on B].
// GGAs need third AO derivatives for grad(rho^xy).
// That is at a point that stays; the grid's points move with their atoms, and
// their weights change.  Only relative positions count, so at a point of atom p
// the derivatives for p are minus the sum of all others: the points of a batch
// are sorted by atom, and what differs is done per atom.  The potentials, which
// cost most, are made for the whole batch: split by atom they took three times
// as long.  On a grid held still the errors near a nucleus are far larger than
// the force constants of a weak bond.
void XcIntegrator::hessian_terms(const std::vector<Mat>& P, Mat& H, std::vector<std::vector<Mat>>& Vx) {
  Timed tm("XC hessian terms");
  if (spec_.mgga) throw Error("no analytic second derivatives for the meta-GGA " + spec_.name);
  const int nb = basis_.nbf(), NP = 3 * basis_.natm(), ns = static_cast<int>(P.size());
  const bool gga = spec_.gga;
  const int nblk = static_cast<int>(impl_->batches.size());
  // A potential whose elements all stay below this in a batch is left out:
  // over 1e5 batches that is less than 1e-9.
  constexpr double kNone = 1e-14;
#pragma omp parallel
  {
    std::vector<std::unique_ptr<Func>> fs;
    for (int id : spec_.libxc_ids) fs.emplace_back(new Func(id, ns == 2));
    Mat Ht = Mat::Zero(NP, NP);
    std::vector<std::vector<Mat>> Vt(ns, std::vector<Mat>(NP, Mat::Zero(nb, nb)));  // half of it: the transpose is added last
    AoValues ao;
    std::vector<double> xyz(3 * kBatch), rin, sgin;
    Kern K;
    Mat scratch, Mm, A1, A2, G, Mc, dwall;
    BeckePartition becke(basis_.molecule());
    std::vector<double> zk(kBatch);
    struct Group { int atom, first, n; };  // points of the batch that move with one atom
#pragma omp for schedule(dynamic)
    for (int ib = 0; ib < nblk; ++ib) {
      const Impl::Batch& B = impl_->batches[ib];
      const int n = B.n, nl = static_cast<int>(B.ao.size());
      std::vector<size_t> pt(n);
      for (int g = 0; g < n; ++g) pt[g] = B.g0 + g;
      std::stable_sort(pt.begin(), pt.end(), [&](size_t i, size_t j) { return grid_.atom[i] < grid_.atom[j]; });
      std::vector<Group> groups;
      Vec w(n);
      for (int g = 0; g < n; ++g) {
        xyz[3 * g] = grid_.x[pt[g]]; xyz[3 * g + 1] = grid_.y[pt[g]]; xyz[3 * g + 2] = grid_.z[pt[g]];
        w[g] = grid_.w[pt[g]];
        if (groups.empty() || groups.back().atom != grid_.atom[pt[g]]) groups.push_back({grid_.atom[pt[g]], g, 0});
        ++groups.back().n;
      }
      eval_ao(basis_, xyz.data(), n, gga ? 3 : 2, ao, &B.shells);
      const Mat* d1[3] = {&ao.dx, &ao.dy, &ao.dz};
      const Mat* d2[3][3] = {{&ao.dxx, &ao.dxy, &ao.dxz}, {&ao.dxy, &ao.dyy, &ao.dyz}, {&ao.dxz, &ao.dyz, &ao.dzz}};
      Mat Ps[2], t[2], td[2][3];
      Vec rho[2], gr[2][3], wvr[2], sg[2][3];  // sg_s,e = w Gamma_s,e
      for (int s = 0; s < ns; ++s) {
        gather(P[s], B.ao, Ps[s]);
        mul(ao.phi, Ps[s], t[s]);
        rho[s] = (t[s].array() * ao.phi.array()).rowwise().sum();
        if (gga)
          for (int e = 0; e < 3; ++e) {
            mul(*d1[e], Ps[s], td[s][e]);
            gr[s][e] = 2 * (t[s].array() * d1[e]->array()).rowwise().sum();
          }
        wvr[s].resize(n);
        if (gga) for (int e = 0; e < 3; ++e) sg[s][e].resize(n);
      }
      xc_inputs(ns, n, gga, rho, gr, rin, sgin);
      eval_kernel(fs, gga, ns, n, rin.data(), sgin.data(), K);
      Vec en = Vec::Zero(n);  // energy per volume
      for (auto& fp : fs) {
        if (fp->f.info->family == XC_FAMILY_LDA) xc_lda_exc(&fp->f, n, rin.data(), zk.data());
        else xc_gga_exc(&fp->f, n, rin.data(), sgin.data(), zk.data());
        for (int g = 0; g < n; ++g) en[g] += zk[g] * (ns == 2 ? rho[0][g] + rho[1][g] : rho[0][g]);
      }
      auto grads = [&](int g, double* grp) {
        for (int s = 0; s < ns; ++s)
          for (int e = 0; e < 3; ++e) grp[3 * s + e] = gga ? gr[s][e][g] : 0.0;
      };
      for (int g = 0; g < n; ++g) {
        double grp[6] = {0}, vr[2], G1[6];
        grads(g, grp);
        xc_first(K, gga, g, grp, vr, G1);
        for (int s = 0; s < ns; ++s) {
          wvr[s][g] = w[g] * vr[s];
          if (gga) for (int e = 0; e < 3; ++e) sg[s][e][g] = w[g] * G1[3 * s + e];
        }
      }

      // atoms with functions in this batch; la[m] = local atom of AO m
      std::vector<int> atoms, la(nl);
      for (int m = 0; m < nl; ++m) {
        auto it = std::find(atoms.begin(), atoms.end(), B.aoatom[m]);
        la[m] = static_cast<int>(it - atoms.begin());
        if (it == atoms.end()) atoms.push_back(B.aoatom[m]);
      }
      std::vector<std::pair<int, int>> runs;  // first and number of AOs in a row on one atom
      for (int m = 0; m < nl; ++m) {
        if (m && la[m] == la[m - 1]) ++runs.back().second;
        else runs.emplace_back(m, 1);
      }
      // first derivatives of the weights, and the energy times the second ones
      dwall.resize(n, NP);
      std::vector<char> owner(NP / 3, 0);
      for (const Group& q : groups) {
        owner[q.atom] = 1;
        Mat part(q.n, NP);
        becke.add_hessian(q.atom, q.n, &xyz[3 * q.first], w.data() + q.first, en.data() + q.first, part.data(), Ht.data());
        dwall.middleRows(q.first, q.n) = part;
      }
      for (int a = 0; a < NP / 3; ++a)
        if ((owner[a] || dwall.middleCols(3 * a, 3).cwiseAbs().maxCoeff() > 1e-14) &&
            std::find(atoms.begin(), atoms.end(), a) == atoms.end())
          atoms.push_back(a);
      const int nal = static_cast<int>(atoms.size()), nx = 3 * nal;
      std::vector<int> lp;  // local atom of each group
      for (const Group& q : groups)
        lp.push_back(static_cast<int>(std::find(atoms.begin(), atoms.end(), q.atom) - atoms.begin()));
      Mat dw(n, nx);
      for (int a = 0; a < nal; ++a) dw.middleCols(3 * a, 3) = dwall.middleCols(3 * atoms[a], 3);

      // out(g, 3a+c) = f sum of u v over the functions of atom a, for the
      // parent of the point minus the sum of all others
      auto by_atom = [&](double f, const Mat& u, const Mat& v, const Mat* u2, const Mat* v2, int c, Mat& out) {
        for (int a = 0; a < nal; ++a) out.col(3 * a + c).setZero();
        for (int m = 0; m < nl; ++m) {
          if (u2) out.col(3 * la[m] + c).array() += f * (u.col(m).array() * v.col(m).array() + u2->col(m).array() * v2->col(m).array());
          else out.col(3 * la[m] + c).array() += f * u.col(m).array() * v.col(m).array();
        }
        for (size_t k = 0; k < groups.size(); ++k) {
          auto own = out.col(3 * lp[k] + c).segment(groups[k].first, groups[k].n);
          own.setZero();
          for (int a = 0; a < nal; ++a)
            if (a != lp[k]) own -= out.col(3 * a + c).segment(groups[k].first, groups[k].n);
        }
      };
      // first-order densities of the nx local perturbations, column 3a+c
      Mat dr[2], dg[2][3], a0[2], ad[2][3];
      for (int s = 0; s < ns; ++s) {
        dr[s].resize(n, nx);
        a0[s].resize(n, nx);
        if (gga) for (int e = 0; e < 3; ++e) { dg[s][e].resize(n, nx); ad[s][e].resize(n, nx); }
        for (int c = 0; c < 3; ++c) {
          by_atom(-2.0, *d1[c], t[s], nullptr, nullptr, c, dr[s]);
          if (gga) for (int e = 0; e < 3; ++e) by_atom(-2.0, *d2[c][e], t[s], d1[c], &td[s][e], c, dg[s][e]);
        }
      }
      Mat den(n, nx);  // first derivatives of en
      for (int g = 0; g < n; ++g) {
        double grp[6] = {0}, vr[2], G1[6] = {0};
        grads(g, grp);
        xc_first(K, gga, g, grp, vr, G1);
        for (int x = 0; x < nx; ++x) {
          double drp[2], dgp[6] = {0}, dvr[2], dG[6];
          for (int s = 0; s < ns; ++s) {
            drp[s] = dr[s](g, x);
            if (gga) for (int e = 0; e < 3; ++e) dgp[3 * s + e] = dg[s][e](g, x);
          }
          xc_respond(K, gga, g, grp, drp, dgp, dvr, dG);
          double f = 0;
          for (int s = 0; s < ns; ++s) {
            a0[s](g, x) = w[g] * dvr[s] + dw(g, x) * vr[s];
            f += vr[s] * drp[s];
            if (gga)
              for (int e = 0; e < 3; ++e) {
                ad[s][e](g, x) = w[g] * dG[3 * s + e] + dw(g, x) * G1[3 * s + e];
                f += G1[3 * s + e] * dgp[3 * s + e];
              }
          }
          den(g, x) = f;
        }
      }

      // second derivatives: kernel part with the weights' first derivatives, then rho^xy
      Mat hl = tmul(den, dw);
      for (int s = 0; s < ns; ++s) {
        hl += tmul(a0[s], dr[s]);
        if (gga) for (int e = 0; e < 3; ++e) hl += tmul(ad[s][e], dg[s][e]);
      }
      // X_c = sum_e sg_e d_ce(phi), and Z_d = vr/2 d_d(phi) + X_d: the terms of
      // two functions are d_c(phi_m) Z_d,n + Z_c,m d_d(phi_n)
      Mat X[2][3], Z[2][3], ts[3], u;
      std::vector<Mat> h2(groups.size(), Mat::Zero(nx, nx));
      for (int s = 0; s < ns; ++s) {
        const Vec half = 0.5 * wvr[s];
        for (int d = 0; d < 3; ++d) {
          const double* q[4] = {d1[d]->data(), d2[d][0]->data(), d2[d][1]->data(), d2[d][2]->data()};
          const double* f[4] = {half.data(), sg[s][0].data(), sg[s][1].data(), sg[s][2].data()};
          Z[s][d].resize(n, nl);
          kernels().combine(n, nl, gga ? 4 : 1, q, f, Z[s][d].data());
          if (!gga) continue;
          X[s][d].resize(n, nl);
          kernels().combine(n, nl, 3, q + 1, f + 1, X[s][d].data());
        }
        // functions both on one atom
        u = t[s].array().colwise() * wvr[s].array();
        if (gga)
          for (int e = 0; e < 3; ++e) {
            u.array() += td[s][e].array().colwise() * sg[s][e].array();
            ts[e] = t[s].array().colwise() * sg[s][e].array();
          }
        for (int c = 0; c < 3; ++c)
          for (int d = c; d < 3; ++d)
            for (int m = 0; m < nl; ++m)
              for (size_t k = 0; k < groups.size(); ++k) {
                const int g0 = groups[k].first, np = groups[k].n;
                double v = d2[c][d]->col(m).segment(g0, np).dot(u.col(m).segment(g0, np));
                if (gga)
                  for (int e = 0; e < 3; ++e)
                    v += ao.d3[ao_d3_index(c, d, e)].col(m).segment(g0, np).dot(ts[e].col(m).segment(g0, np));
                h2[k](3 * la[m] + c, 3 * la[m] + d) += 2.0 * v;
                if (c != d) h2[k](3 * la[m] + d, 3 * la[m] + c) += 2.0 * v;
              }
        // one function on each of two atoms
        for (size_t k = 0; k < groups.size(); ++k) {
          const int g0 = groups[k].first, np = groups[k].n;
          for (int c = 0; c < 3; ++c) {
            A1 = d1[c]->middleRows(g0, np);
            for (int d = 0; d < 3; ++d) {
              A2 = Z[s][d].middleRows(g0, np);
              tmul(A1, A2, G);
              for (int j = 0; j < nl; ++j)
                for (const auto& q : runs) {
                  const double v = 2.0 * Ps[s].col(j).segment(q.first, q.second).dot(G.col(j).segment(q.first, q.second));
                  h2[k](3 * la[q.first] + c, 3 * la[j] + d) += v;
                  h2[k](3 * la[j] + d, 3 * la[q.first] + c) += v;
                }
            }
          }
        }
      }
      for (size_t k = 0; k < groups.size(); ++k) {
        Mat& h = h2[k];
        for (int turn = 0; turn < 2; ++turn) {
          for (int d = 0; d < 3; ++d) {
            h.col(3 * lp[k] + d).setZero();
            for (int a = 0; a < nal; ++a) if (a != lp[k]) h.col(3 * lp[k] + d) -= h.col(3 * a + d);
          }
          h.transposeInPlace();
        }
        hl += h;
      }
      for (int a = 0; a < nal; ++a)
        for (int b = 0; b < nal; ++b)
          Ht.block(3 * atoms[a], 3 * atoms[b], 3, 3) += hl.block(3 * a, 3 * b, 3, 3);

      auto scatter = [&](const Mat& M, int m0, int nm, double f, Mat& V) {  // rows m0 to m0 + nm - 1
        for (int k = 0; k < nl; ++k) {
          const double* q = M.data() + static_cast<size_t>(k) * nl;
          double* v = V.data() + static_cast<size_t>(B.ao[k]) * nb;
          for (int m = m0; m < m0 + nm; ++m) v[B.ao[m]] += f * q[m];
        }
      };
      // Fock derivatives: the kernel part, and the functions' own motion
      // relative to the points, which the parent of a point has reversed
      Vec top(n), top1[3];
      top = ao.phi.cwiseAbs().rowwise().maxCoeff();
      if (gga) for (int e = 0; e < 3; ++e) top1[e] = d1[e]->cwiseAbs().rowwise().maxCoeff();
      for (int s = 0; s < ns; ++s) {
        Mat base(n, nl), own[3];
        const double* q[4] = {ao.phi.data(), ao.dx.data(), ao.dy.data(), ao.dz.data()};
        const double* f[4] = {wvr[s].data(), sg[s][0].data(), sg[s][1].data(), sg[s][2].data()};
        kernels().combine(n, nl, gga ? 4 : 1, q, f, base.data());
        for (int c = 0; c < 3; ++c) own[c].setZero(nl, nl);
        for (int x = 0; x < nx; ++x) {
          const int a = x / 3, c = x % 3;
          const Vec hx = 0.5 * a0[s].col(x);
          Vec ax[3];
          double most = (hx.array().abs() * top.array().square()).sum();
          if (gga)
            for (int e = 0; e < 3; ++e) {
              ax[e] = ad[s][e].col(x);
              most += (ax[e].array().abs() * top.array() * top1[e].array()).sum();
            }
          const bool some = most > kNone;
          if (some) half_potential(ao, gga, hx, ax, scratch, Mm);
          const auto k = std::find(lp.begin(), lp.end(), a) - lp.begin();
          if (k < static_cast<long>(lp.size())) {
            const int g0 = groups[k].first, np = groups[k].n;
            A1 = d1[c]->middleRows(g0, np);
            A2 = base.middleRows(g0, np);
            tmul(A1, A2, Mc);
            if (gga) {
              A1 = X[s][c].middleRows(g0, np);
              A2 = ao.phi.middleRows(g0, np);
              tmul(A1, A2, G);
              Mc += G;
            }
            for (int m = 0; m < nl; ++m) if (la[m] == a) Mc.row(m).setZero();  // moves with the points
            own[c] += Mc;
            if (some) Mm += Mc; else Mm = Mc;
          } else if (!some) {
            continue;
          }
          scatter(Mm, 0, nl, 1.0, Vt[s][3 * atoms[a] + c]);
        }
        for (int c = 0; c < 3; ++c)
          for (const auto& q : runs) scatter(own[c], q.first, q.second, -1.0, Vt[s][3 * B.aoatom[q.first] + c]);
      }
    }
#pragma omp critical
    {
      H += Ht;
      for (int s = 0; s < ns; ++s)
        for (int p = 0; p < NP; ++p) Vx[s][p] += Vt[s][p] + Vt[s][p].transpose();
    }
  }
}

}  // namespace qm
