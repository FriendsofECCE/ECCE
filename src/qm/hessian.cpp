#include "hessian.hpp"
#include "ecp.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#ifdef _OPENMP
#include <omp.h>
#endif
#include "cint_wrap.hpp"
#include "d3.hpp"
#include "df.hpp"
#include "gradient.hpp"
#include "grid.hpp"
#include "integrals.hpp"
#include "timing.hpp"
#include "solvent.hpp"
#include "xc.hpp"

namespace qm {

namespace {

using Fn = CINTIntegralFunction;
using MatV = std::vector<Mat>;

int thread_count() {
#ifdef _OPENMP
  return omp_get_max_threads();
#else
  return 1;
#endif
}

// Every AO pair (i, j), no symmetry, ncomp components: out[c](i, j).
MatV pair_ints(Basis& b, Fn* f, int ncomp) {
  const int n = b.nbf(), ns = b.nshl();
  MatV out(ncomp, Mat::Zero(n, n));
  const auto& sh = b.shells();
  std::vector<double> buf, cache;
  for (int I = 0; I < ns; ++I)
    for (int J = 0; J < ns; ++J) {
      int shls[2] = {I, J};
      const int ni = sh[I].nao, nj = sh[J].nao;
      buf.assign(static_cast<size_t>(ni) * nj * ncomp, 0.0);
      size_t cs = f(nullptr, nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data(), nullptr, nullptr);
      cache.resize(cs + 16);
      f(buf.data(), nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data(), nullptr, cache.data());
      for (int c = 0; c < ncomp; ++c)
        for (int j = 0; j < nj; ++j)
          for (int i = 0; i < ni; ++i) out[c](sh[I].ao0 + i, sh[J].ao0 + j) = buf[c * ni * nj + j * ni + i];
    }
  return out;
}

// out[3A+c] += d/d(A,c) of coef * <i|O|j>, from d[c] = (grad_c i|O|j).  A function
// on A moves by -grad; with opatom >= 0 the operator sits on that atom and, by
// translation invariance, takes minus the sum of the function derivatives.
void add_first(MatV& out, const MatV& d, double coef, const std::vector<int>& aoatom, int opatom) {
  const int n = static_cast<int>(aoatom.size());
  for (int c = 0; c < 3; ++c)
    for (int j = 0; j < n; ++j)
      for (int i = 0; i < n; ++i) {
        out[3 * aoatom[i] + c](i, j) += coef * d[c](i, j);
        out[3 * aoatom[j] + c](i, j) += coef * d[c](j, i);
        if (opatom >= 0) out[3 * opatom + c](i, j) -= coef * (d[c](i, j) + d[c](j, i));
      }
}

// Second derivatives of sum_ij w_ij <i|O|j> over every ordered AO pair.  ii[3*c1+c2]
// = (grad_c1 grad_c2 i|O|j), ij = (grad_c1 i|O|grad_c2 j); the pair (j, i) of
// the same loop supplies the derivatives on j.  With opatom >= 0 the
// operator's own derivatives follow from translation invariance.
void add_second(Mat& H, const Mat& w, const MatV& ii, const MatV& ij, const std::vector<int>& aoatom, int opatom) {
  const int n = static_cast<int>(aoatom.size());
  for (int i = 0; i < n; ++i)
    for (int j = 0; j < n; ++j) {
      const double wij = 2.0 * w(i, j);  // the pair (j, i) of E supplies the same terms again
      if (wij == 0.0) continue;
      const int a = aoatom[i], b = aoatom[j];
      for (int c1 = 0; c1 < 3; ++c1)
        for (int c2 = 0; c2 < 3; ++c2) {
          const double vii = wij * ii[3 * c1 + c2](i, j), vij = wij * ij[3 * c1 + c2](i, j);
          H(3 * a + c1, 3 * a + c2) += vii;
          H(3 * a + c1, 3 * b + c2) += vij;
          if (opatom >= 0) {
            const double vji = wij * ij[3 * c2 + c1](i, j);
            const int C = opatom;
            H(3 * a + c1, 3 * C + c2) -= vii + vij;
            H(3 * C + c1, 3 * a + c2) -= vii + vji;
            H(3 * C + c1, 3 * C + c2) += vii + vij;
          }
        }
    }
}

// hartree/bohr^2: what moving or turning the whole molecule may leave in the
// Hessian.  A DFT grid and a solvent cavity move with it but do not turn, and
// the finite differences share that error, hence the wide limit for turning.
constexpr double kInvarianceLimit = 1e-5, kInvarianceLimitGridTurn = 2e-2;

// The largest element of the sum over atoms of m[3 a + k].
double translation_error(const MatV& m) {
  double worst = 0;
  for (int k = 0; k < 3; ++k) {
    Mat t = m[k];
    for (size_t p = k + 3; p < m.size(); p += 3) t += m[p];
    const double v = t.cwiseAbs().maxCoeff();
    if (!(v <= worst)) worst = v;  // NaN too
  }
  return worst;
}

void check_invariance(double error, double limit, const char* what) {
  if (Timing::get().on()) std::fprintf(stderr, "Hessian: %.1e when the molecule %s\n", error, what);
  if (error < limit) return;
  char b[200];
  std::snprintf(b, sizeof b, "the analytic Hessian is not right: it changes by %.1e hartree/bohr^2 when the molecule %s", error, what);
  throw Error(b);
}

}  // namespace

bool analytic_hessian_available(const ScfOptions& opt, const ScfResult& r) {
  // Kohn-Sham: LDA, GGA and global hybrids; IVO virtuals are not canonical,
  // which the CPKS denominators assume.  ROHF/ROKS orbitals are not
  // eigenvectors of one Fock matrix per spin, so the per-spin response
  // equations below do not apply to them.  A field has no derivative terms here.
  bool fn_ok = false;
  try { fn_ok = xc_analytic_hessian_supported(functional_by_name(opt.method)); } catch (const Error&) {}
  const bool closed = opt.reference == Reference::Restricted && r.reference == Reference::Restricted && r.nalpha == r.nbeta;
  const bool unrestricted = opt.reference == Reference::Unrestricted && r.reference == Reference::Unrestricted;
  return fn_ok && !opt.ivo && !r.ivo_applied && (closed || unrestricted) && r.nalpha > 0 && r.nbeta > 0 &&
         opt.field[0] == 0 && opt.field[1] == 0 && opt.field[2] == 0;
}

Derivatives rhf_hessian(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult& r,
                        const HessianProgress& on_progress) {
  Timed tm("hessian (whole)");
  if (!analytic_hessian_available(opt, r))
    throw Error("analytic Hessian needs an RHF/UHF or RKS/UKS reference (LDA, GGA or global hybrid) and no field");
  // The CPHF equations divide by eps_a - eps_i: orbitals out of order would
  // give NaN, a degenerate frontier infinity.
  for (int c = 0; c < (r.reference == Reference::Unrestricted ? 2 : 1); ++c) {
    const Vec& e = c ? r.eps_b : r.eps_a;
    const int no = c ? r.nbeta : r.nalpha;
    if (no >= e.size()) continue;
    const double gap = e.tail(e.size() - no).minCoeff() - e.head(no).maxCoeff();
    if (!(gap > 1e-5)) {
      char b[160];
      std::snprintf(b, sizeof b, "the gap between occupied and empty orbitals is %.1e hartree, not clearly positive", gap);
      throw Error(b);
    }
  }
  const FunctionalSpec fs = functional_by_name(opt.method);
  const double exx = fs.exx;  // 1 for HF, the hybrid's fraction, 0 for a pure functional
  const int n = basis.nbf(), natm = static_cast<int>(mol.atoms.size()), P = 3 * natm, ns = basis.nshl();
  const bool sp = basis.spherical();
  const auto& sh = basis.shells();
  std::vector<int> aoatom(n);
  for (const Shell& s : sh)
    for (int k = 0; k < s.nao; ++k) aoatom[s.ao0 + k] = s.atom;

  // Spin channels: a closed shell has one (the alpha orbitals standing for
  // both spins, weight 2), an unrestricted reference alpha and beta (weight 1).
  // Every per-spin quantity below is that of one spin; totals sum wch times it.
  const int nch = r.reference == Reference::Unrestricted ? 2 : 1;
  const double wch = nch == 2 ? 1.0 : 2.0;
  const Mat* Dc[2] = {&r.D_a, &r.D_b};
  const Mat* Fc[2] = {&r.F_a, &r.F_b};
  const Mat* Cc[2] = {&r.C_a, &r.C_b};
  const Vec* Ec[2] = {&r.eps_a, &r.eps_b};
  const int noc[2] = {r.nalpha, r.nbeta};

  const Mat Dt = r.D_a + r.D_b;
  Mat W = Mat::Zero(n, n);  // energy-weighted density, sum over spins of sum_i eps_i c_i c_i^T
  for (int c = 0; c < nch; ++c) W += wch * (*Dc[c]) * (*Fc[c]) * (*Dc[c]);
  std::unique_ptr<EriStore> eri;
  std::shared_ptr<const DfStore> df;
  if (opt.fit) df = r.fit && r.fit->same_geometry(basis) ? r.fit : std::make_shared<const DfStore>(basis);
  else eri.reset(new EriStore(basis));

  Mat H = Mat::Zero(P, P);

  // ---- nuclear repulsion ----
  for (int A = 0; A < natm; ++A)
    for (int B = 0; B < natm; ++B) {
      if (A == B) continue;
      double d[3], r2 = 0;
      for (int k = 0; k < 3; ++k) { d[k] = mol.atoms[A].x[k] - mol.atoms[B].x[k]; r2 += d[k] * d[k]; }
      const double rr = std::sqrt(r2), zz = mol.atoms[A].nuclear_charge() * mol.atoms[B].nuclear_charge();
      for (int c1 = 0; c1 < 3; ++c1)
        for (int c2 = 0; c2 < 3; ++c2) {
          const double v = zz * (3 * d[c1] * d[c2] - (c1 == c2 ? r2 : 0.0)) / (r2 * r2 * rr);
          H(3 * A + c1, 3 * A + c2) += v;
          H(3 * A + c1, 3 * B + c2) -= v;
        }
    }

  // ---- one-electron derivative matrices (fixed orbitals) and skeleton second derivatives ----
  MatV hx(P, Mat::Zero(n, n)), Sx(P, Mat::Zero(n, n));
  {
    add_first(Sx, pair_ints(basis, sp ? int1e_ipovlp_sph : int1e_ipovlp_cart, 3), -1.0, aoatom, -1);
    add_first(hx, pair_ints(basis, sp ? int1e_ipkin_sph : int1e_ipkin_cart, 3), -1.0, aoatom, -1);
    add_second(H, -W, pair_ints(basis, sp ? int1e_ipipovlp_sph : int1e_ipipovlp_cart, 9),
               pair_ints(basis, sp ? int1e_ipovlpip_sph : int1e_ipovlpip_cart, 9), aoatom, -1);
    add_second(H, Dt, pair_ints(basis, sp ? int1e_ipipkin_sph : int1e_ipipkin_cart, 9),
               pair_ints(basis, sp ? int1e_ipkinip_sph : int1e_ipkinip_cart, 9), aoatom, -1);
    for (int C = 0; C < natm; ++C) {
      for (int k = 0; k < 3; ++k) basis.env()[PTR_RINV_ORIG + k] = mol.atoms[C].x[k];
      const double Z = mol.atoms[C].nuclear_charge();
      add_first(hx, pair_ints(basis, sp ? int1e_iprinv_sph : int1e_iprinv_cart, 3), Z, aoatom, C);
      add_second(H, -Z * Dt, pair_ints(basis, sp ? int1e_ipiprinv_sph : int1e_ipiprinv_cart, 9),
                 pair_ints(basis, sp ? int1e_iprinvip_sph : int1e_iprinvip_cart, 9), aoatom, C);
    }
    for (const auto& e : basis.ecps()) {
      const EcpDerivatives d = ecp_derivatives(basis, e.first);
      add_first(hx, d.d1, -1.0, aoatom, e.first);
      add_second(H, Dt, d.ii, d.ij, aoatom, e.first);
    }
  }
  // Fx[c][p]: derivative Fock matrix of spin channel c at fixed orbitals
  std::vector<MatV> Fx(nch, hx);

  // ---- two-electron: skeleton second derivatives and derivative Fock matrices ----
  // Over every ordered quartet, with the derivative on the first function and
  // Gamma = D_ij D_kl - exx/2 sum_spin (D_ik D_jl + D_il D_jk) symmetric under
  // the eight permutations, the sum over centre pairs reduces to
  //   2 ipip1 -> (i,i), 2 ipvip1 -> (i,j), 4 ip1ip2 -> (i,k).
  // (ij|kl) = (ij|lk) halves the first two and the Fock derivatives (L <= K);
  // ip1ip2 has a derivative on k, but swapping bra and ket only transposes it
  // (KL <= IJ).
  if (df) {
    std::vector<Mat> C;
    for (int c = 0; c < nch; ++c) C.push_back(Cc[c]->leftCols(noc[c]));
    df->hessian(basis, C, Dt, exx, H, Fx);
  } else {
    Timed tm2("4c hessian+Fock derivs");
    CINTOpt *o1 = nullptr, *o2 = nullptr, *o3 = nullptr, *o4 = nullptr;
    auto* at = basis.atm().data();
    auto* bs = basis.bas().data();
    auto* ev = basis.env().data();
    const int na = basis.natm();
    int2e_ip1_optimizer(&o1, at, na, bs, ns, ev);
    int2e_ipip1_optimizer(&o2, at, na, bs, ns, ev);
    int2e_ipvip1_optimizer(&o3, at, na, bs, ns, ev);
    int2e_ip1ip2_optimizer(&o4, at, na, bs, ns, ev);
    Fn* f1 = sp ? int2e_ip1_sph : int2e_ip1_cart;
    Fn* f2 = sp ? int2e_ipip1_sph : int2e_ipip1_cart;
    Fn* f3 = sp ? int2e_ipvip1_sph : int2e_ipvip1_cart;
    Fn* f4 = sp ? int2e_ip1ip2_sph : int2e_ip1ip2_cart;
    int maxn = 0;
    for (auto& s : sh) maxn = std::max(maxn, s.nao);
    const std::vector<double> Qd = schwarz_bounds(basis, true), Q = schwarz_bounds(basis, false);
    // dm: |total density| per shell pair; dk: the largest |wch D_spin| (exchange)
    std::vector<double> dm(static_cast<size_t>(ns) * ns, 0.0), dk(dm.size(), 0.0);
    for (int I = 0; I < ns; ++I)
      for (int J = 0; J < ns; ++J) {
        dm[I * ns + J] = Dt.block(sh[I].ao0, sh[J].ao0, sh[I].nao, sh[J].nao).cwiseAbs().maxCoeff();
        for (int c = 0; c < nch; ++c)
          dk[I * ns + J] = std::max(dk[I * ns + J], wch * Dc[c]->block(sh[I].ao0, sh[J].ao0, sh[I].nao, sh[J].nao).cwiseAbs().maxCoeff());
      }
    const size_t maxblk = static_cast<size_t>(maxn) * maxn * maxn * maxn;
#pragma omp parallel
    {
      MatV gj(P, Mat::Zero(n, n));
      std::vector<MatV> gk(exx != 0.0 ? nch : 0, MatV(P, Mat::Zero(n, n)));
      Mat h = Mat::Zero(P, P);
      std::vector<double> b1(3 * maxblk), b2(9 * maxblk), b3(9 * maxblk), b4(9 * maxblk), cache;
#pragma omp for schedule(dynamic, 1)
      for (int IJ = 0; IJ < ns * ns; ++IJ) {
        const int I = IJ / ns, J = IJ % ns;
        for (int K = 0; K < ns; ++K)
          for (int L = 0; L < ns; ++L) {
            const double wmax = dm[I * ns + J] * dm[K * ns + L] +
                                0.5 * exx * (dk[I * ns + K] * dk[J * ns + L] + dk[I * ns + L] * dk[J * ns + K]);
            const int KL = K * ns + L;
            const bool ket_once = L <= K, swap_once = KL <= IJ;
            if (!ket_once && !swap_once) continue;
            // The energy term needs products of two densities, a Fock derivative
            // one density: it stays when the products vanish by symmetry.
            const double wfock = std::max({dm[I * ns + J], dm[KL], exx / wch * dk[I * ns + K], exx / wch * dk[I * ns + L],
                                           exx / wch * dk[J * ns + K], exx / wch * dk[J * ns + L]});
            const bool fock = ket_once && Qd[IJ] * Q[KL] * wfock >= kSchwarzThreshold;
            // the second derivatives are not bounded by the first-derivative
            // bound, but sit within a small factor of it
            const bool energy = Qd[IJ] * std::max(Qd[KL], Qd[L * ns + K]) * wmax >= 0.01 * kSchwarzThreshold;
            if (!fock && !energy) continue;
            int shls[4] = {I, J, K, L};
            auto run = [&](Fn* f, CINTOpt* o, std::vector<double>& b) {
              size_t cs = f(nullptr, nullptr, shls, at, na, bs, ns, ev, o, nullptr);
              if (cache.size() < cs + 16) cache.resize(cs + 16);
              return f(b.data(), nullptr, shls, at, na, bs, ns, ev, o, cache.data()) != 0;
            };
            const bool k1 = fock && run(f1, o1, b1), k2 = energy && ket_once && run(f2, o2, b2), k3 = energy && ket_once && run(f3, o3, b3),
                       k4 = energy && swap_once && run(f4, o4, b4);
            if (!(k1 || k2 || k3 || k4)) continue;
            const int ni = sh[I].nao, nj = sh[J].nao, nk = sh[K].nao, nl = sh[L].nao;
            const int aI = sh[I].atom, aJ = sh[J].atom, aK = sh[K].atom;
            const size_t blk = static_cast<size_t>(ni) * nj * nk * nl;
            const double wkl = K == L ? 1.0 : 2.0;
            double acc2[9] = {0}, acc3[9] = {0}, acc4[9] = {0};
            for (int l = 0; l < nl; ++l)
              for (int k = 0; k < nk; ++k)
                for (int j = 0; j < nj; ++j)
                  for (int i = 0; i < ni; ++i) {
                    const int a = sh[I].ao0 + i, b = sh[J].ao0 + j, kk = sh[K].ao0 + k, ll = sh[L].ao0 + l;
                    const size_t idx = i + ni * (j + nj * (k + static_cast<size_t>(nk) * l));
                    const double dij = Dt(a, b), dkl = Dt(kk, ll);
                    double xg = 0;
                    for (int c = 0; c < nch; ++c) {
                      const Mat& D = *Dc[c];
                      xg += wch * (D(a, kk) * D(b, ll) + D(a, ll) * D(b, kk));
                    }
                    const double gam = dij * dkl - 0.5 * exx * xg;
                    for (int q = 0; q < 9; ++q) {
                      if (k2) acc2[q] += gam * b2[q * blk + idx];
                      if (k3) acc3[q] += gam * b3[q * blk + idx];
                      if (k4) acc4[q] += gam * b4[q * blk + idx];
                    }
                    if (k1)
                      for (int c = 0; c < 3; ++c) {
                        const double v = -b1[c * blk + idx] * wkl;  // centre derivative = -grad
                        Mat& G = gj[3 * aI + c];
                        G(a, b) += dkl * v;
                        G(b, a) += dkl * v;
                        G(kk, ll) += dij * v;
                        G(ll, kk) += dij * v;
                        if (exx == 0.0) continue;
                        const double xv = -exx * b1[c * blk + idx];
                        for (int s = 0; s < nch; ++s) {
                          const Mat& D = *Dc[s];
                          Mat& X = gk[s][3 * aI + c];
                          X(a, kk) -= D(b, ll) * xv;
                          X(b, kk) -= D(a, ll) * xv;
                          X(kk, a) -= D(ll, b) * xv;
                          X(kk, b) -= D(ll, a) * xv;
                          if (K == L) continue;  // the block holds both orders
                          X(a, ll) -= D(b, kk) * xv;
                          X(b, ll) -= D(a, kk) * xv;
                          X(ll, a) -= D(kk, b) * xv;
                          X(ll, b) -= D(kk, a) * xv;
                        }
                      }
                  }
            for (int c1 = 0; c1 < 3; ++c1)
              for (int c2 = 0; c2 < 3; ++c2) {
                h(3 * aI + c1, 3 * aI + c2) += 2 * wkl * acc2[3 * c1 + c2];
                h(3 * aI + c1, 3 * aJ + c2) += 2 * wkl * acc3[3 * c1 + c2];
                h(3 * aI + c1, 3 * aK + c2) += 4 * acc4[3 * c1 + c2];
                if (KL != IJ) h(3 * aK + c2, 3 * aI + c1) += 4 * acc4[3 * c1 + c2];
              }
          }
      }
#pragma omp critical
      {
        for (int c = 0; c < nch; ++c)
          for (int p = 0; p < P; ++p) {
            Fx[c][p] += gj[p];
            if (exx != 0.0) Fx[c][p] += gk[c][p];
          }
        H += h;
      }
    }
    CINTdel_optimizer(&o1);
    CINTdel_optimizer(&o2);
    CINTdel_optimizer(&o3);
    CINTdel_optimizer(&o4);
  }

  // Without a grid the terms at fixed orbitals are exact, and a missing
  // integral shows before the costly part.
  {
    double error = 0;
    MatV rows;
    for (int p = 0; p < P; ++p) rows.push_back(H.row(p));
    std::vector<double> all(1, translation_error(rows));
    for (const MatV& f : Fx) all.push_back(translation_error(f));
    for (double v : all)
      if (!(v <= error)) error = v;  // NaN too, which std::max would drop
    check_invariance(error, kInvarianceLimit, "moves");
  }

  // ---- exchange-correlation: skeleton second derivatives and Vxc derivatives
  // at fixed density, on the SCF's grid, which moves with the atoms.  A closed
  // shell goes through libxc unpolarised with the total density. ----
  std::unique_ptr<XcIntegrator> xc;
  const std::vector<Mat> Pxc = nch == 2 ? std::vector<Mat>{r.D_a, r.D_b} : std::vector<Mat>{Dt};
  if (!fs.is_hf()) {
    xc.reset(new XcIntegrator(basis, fs, make_grid(mol, opt.grid_radial, opt.grid_angular, opt.grid_prune)));
    std::vector<MatV> Vx(nch, MatV(P, Mat::Zero(n, n)));
    xc->hessian_terms(Pxc, H, Vx);
    for (int c = 0; c < nch; ++c)
      for (int p = 0; p < P; ++p) Fx[c][p] += Vx[c][p];
  }


  // ---- CPCM reaction field (scf_gradient's model: points ride with their
  // atom, exponents fixed, the switching functions follow every atom).  With
  // E_pol = q.V/2, A q = -f V, the fixed-density second derivative is
  // q.V'' + q.A''.q/(2f) - u_x.A^-1.u_y/f, u = f V' + A' q, and the
  // derivative Fock matrix gains -sum_k (q'_k L_k + q_k L'_k), q' = -A^-1 u. ----
  std::unique_ptr<CpcmField> pcm;
  if (opt.solvent_eps > 0) {
    pcm.reset(new CpcmField(basis, mol, opt.solvent_eps, opt.cavity_scale));
    const Cpcm& cav = pcm->cavity();
    const int np = cav.size();
    const double f = cav.factor();
    const Vec q = cav.charges(pcm->potential(Dt));
    cav.add_hessian(mol, q, H);
    Mat U = cav.first_derivatives(mol, q);
    MatV Fsx(P, Mat::Zero(n, n));
    // Per atom: the q-weighted operator derivatives of its points, and every
    // point's electronic potential derivative (into U).
    std::vector<std::vector<int>> on(natm);
    for (int k = 0; k < np; ++k) on[cav.atom_of(k)].push_back(k);
    Fn* fi1 = sp ? int1e_iprinv_sph : int1e_iprinv_cart;
    Fn* fi2 = sp ? int1e_ipiprinv_sph : int1e_ipiprinv_cart;
    Fn* fi3 = sp ? int1e_iprinvip_sph : int1e_iprinvip_cart;
    for (int C = 0; C < natm; ++C) {
      if (on[C].empty()) continue;
      MatV L1(3, Mat::Zero(n, n)), Lii(9, Mat::Zero(n, n)), Lij(9, Mat::Zero(n, n));
#pragma omp parallel
      {
        std::vector<double> env = basis.env(), b1, b2, b3, cache;
        MatV l1(3, Mat::Zero(n, n)), lii(9, Mat::Zero(n, n)), lij(9, Mat::Zero(n, n));
        auto run = [&](Fn* fn, int* shls, std::vector<double>& b, size_t len) {
          b.assign(len, 0.0);
          const size_t cs = fn(nullptr, nullptr, shls, basis.atm().data(), basis.natm(), basis.bas().data(), ns, env.data(), nullptr, nullptr);
          if (cache.size() < cs + 16) cache.resize(cs + 16);
          fn(b.data(), nullptr, shls, basis.atm().data(), basis.natm(), basis.bas().data(), ns, env.data(), nullptr, cache.data());
        };
#pragma omp for schedule(dynamic, 4)
        for (size_t t = 0; t < on[C].size(); ++t) {
          const int k = on[C][t];
          const double qk = q(k);
          for (int c = 0; c < 3; ++c) env[PTR_RINV_ORIG + c] = cav.points()[k][c];
          double tot[3] = {0, 0, 0};
          for (int I = 0; I < ns; ++I)
            for (int J = 0; J < ns; ++J) {
              int shls[2] = {I, J};
              const int ni = sh[I].nao, nj = sh[J].nao, nn = ni * nj;
              run(fi1, shls, b1, 3 * nn);
              run(fi2, shls, b2, 9 * nn);
              run(fi3, shls, b3, 9 * nn);
              const int aI = sh[I].atom;
              for (int j = 0; j < nj; ++j)
                for (int i = 0; i < ni; ++i) {
                  const int a = sh[I].ao0 + i, b = sh[J].ao0 + j, x = j * ni + i;
                  for (int c = 0; c < 3; ++c) {
                    const double v = b1[c * nn + x];
                    l1[c](a, b) += qk * v;
                    const double dv = 2.0 * Dt(a, b) * v;  // dV_el,k / d(atom of a)
                    U(k, 3 * aI + c) += f * dv;
                    tot[c] += dv;
                  }
                  for (int c = 0; c < 9; ++c) {
                    lii[c](a, b) += qk * b2[c * nn + x];
                    lij[c](a, b) += qk * b3[c * nn + x];
                  }
                }
            }
          for (int c = 0; c < 3; ++c) U(k, 3 * C + c) -= f * tot[c];
        }
#pragma omp critical
        {
          for (int c = 0; c < 3; ++c) L1[c] += l1[c];
          for (int c = 0; c < 9; ++c) { Lii[c] += lii[c]; Lij[c] += lij[c]; }
        }
      }
      add_first(Fsx, L1, 1.0, aoatom, C);
      add_second(H, -Dt, Lii, Lij, aoatom, C);
    }
    const Mat Z = cav.solve(U);  // -q'
    H -= U.transpose() * Z / f;
    const MatV Fq = pcm->fock_many(Z);  // -sum_k Z_k L_k
    for (int p = 0; p < P; ++p) Fsx[p] -= Fq[p];
    for (int c = 0; c < nch; ++c)
      for (int p = 0; p < P; ++p) Fx[c][p] += Fsx[p];
  }

  // ---- coupled-perturbed HF / KS ----
  Mat Co[2], Cv[2], dE[2];
  Vec eo[2];
  for (int c = 0; c < nch; ++c) {
    const int no = noc[c], nv = n - no;
    Co[c] = Cc[c]->leftCols(no);
    Cv[c] = Cc[c]->rightCols(nv);
    eo[c] = Ec[c]->head(no);
    const Vec ev = Ec[c]->tail(nv);
    dE[c].resize(nv, no);
    for (int a = 0; a < nv; ++a)
      for (int i = 0; i < no; ++i) dE[c](a, i) = ev(a) - eo[c](i);
  }

  // G_c(D) Co_c, G_c(D) = J(D_total) - exx K(D_c) + the XC kernel's response,
  // for the per-spin first-order densities D_c = W Co_c^T + Co_c W^T, W =
  // Ws[c][k], in chunks to bound the per-thread J and K copies.
  const size_t chunk = std::max<size_t>(1, static_cast<size_t>(4e8 / (16.0 * n * n * thread_count() * nch)));
  const std::vector<Mat> Cxc(Co, Co + nch);
  std::unique_ptr<DfResponse> response;
  if (df) response.reset(new DfResponse(*df, Cxc, exx));
  // The response of Vxc on a smaller grid than everything else: it moves
  // frequencies by less than 0.1 cm-1 and is most of the CPHF time.  Beyond
  // argon the angular part must be finer: CuH is 1 cm-1 off with 194 points.
  std::unique_ptr<XcIntegrator> xc_response;
  const bool heavy = std::any_of(mol.atoms.begin(), mol.atoms.end(), [](const Atom& a) { return a.basis_Z() > 18; });
  const int response_radial = 50, response_angular = heavy ? 302 : 194;
  if (xc && opt.small_grid_cycles && opt.grid_radial * opt.grid_angular > 2 * response_radial * response_angular)
    xc_response.reset(new XcIntegrator(basis, fs, make_grid(mol, response_radial, response_angular, true)));
  auto gmat = [&](const std::vector<MatV>& Ws) {
    const size_t nd = Ws[0].size();
    std::vector<MatV> out(nch);
    for (size_t s = 0; s < nd; s += chunk) {
      const size_t e = std::min(nd, s + chunk), m = e - s;
      std::vector<MatV> fitted(df ? m : 0);  // (J - exx K) C of each density
      for (size_t k = 0; k < fitted.size(); ++k) {
        std::vector<const Mat*> w;
        for (int c = 0; c < nch; ++c) w.push_back(&Ws[c][s + k]);
        response->apply(w, wch, fitted[k]);
      }
      MatV part(nch * m);
      // One small product per thread: Eigen would share out each of them.
#pragma omp parallel for collapse(2) schedule(static)
      for (int c = 0; c < nch; ++c)
        for (size_t k = 0; k < m; ++k) {
          const Mat t = Ws[c][s + k] * Co[c].transpose();
          part[c * m + k] = t + t.transpose();
        }
      MatV J, K;
      if (!df) eri->jk(part, J, K, exx != 0.0);
      MatV Rs;  // reaction field of the total first-order density, alike for both spins
      if (pcm) {
        MatV Dt1(m, Mat::Zero(n, n));
        for (int c = 0; c < nch; ++c)
          for (size_t k = 0; k < m; ++k) Dt1[k] += wch * part[c * m + k];
        Rs = pcm->response(Dt1);
      }
      std::vector<MatV> X;
      if (xc) {
        std::vector<MatV> sub(nch);
        for (int c = 0; c < nch; ++c) sub[c].assign(Ws[c].begin() + s, Ws[c].begin() + e);
        X = (xc_response ? xc_response : xc)->kernel(Cxc, sub);
      }
      for (int c = 0; c < nch; ++c) out[c].resize(e);
#pragma omp parallel for schedule(static)
      for (size_t k = 0; k < m; ++k) {
        Mat jt = Mat::Zero(n, n);
        for (int c = 0; c < nch && !df; ++c) jt += wch * J[c * m + k];
        for (int c = 0; c < nch; ++c) {
          Mat g = jt;
          if (exx != 0.0 && !df) g -= exx * K[c * m + k];
          if (pcm) g += Rs[k];
          Mat gc = g * Co[c];
          if (df) gc += fitted[k][c];
          if (xc) gc += X[c][k];
          out[c][s + k] = gc;
        }
      }
    }
    return out;
  };

  std::unique_ptr<Timed> tcp(new Timed("CPHF (whole)"));
  std::vector<MatV> Wd(nch, MatV(P));  // per-spin D^y = Wd Co^T + Co Wd^T
  {
    // the occupied-occupied part, -Co (Co^T S^x Co) Co^T
    for (int c = 0; c < nch; ++c)
      for (int p = 0; p < P; ++p) Wd[c][p] = -0.5 * Co[c] * (Co[c].transpose() * Sx[p] * Co[c]);
    const std::vector<MatV> Goo = gmat(Wd);
    // (eps_a - eps_i) U + G_vo(U) = -B for every perturbation in one common
    // subspace, which takes far fewer G builds than solving each on its own.
    // In y = sqrt(eps_a - eps_i) U the matrix is A = 1 + K, symmetric; the
    // spins of a perturbation are one vector.
    size_t len = 0;
    std::vector<size_t> off(nch);
    for (int c = 0; c < nch; ++c) { off[c] = len; len += dE[c].size(); }
    Vec rootE(len);
    for (int c = 0; c < nch; ++c) rootE.segment(off[c], dE[c].size()) = Eigen::Map<const Vec>(dE[c].data(), dE[c].size()).cwiseSqrt();
    Mat B(len, P);
#pragma omp parallel for schedule(static)
    for (int p = 0; p < P; ++p)
      for (int c = 0; c < nch; ++c) {
        const Mat b = -(Cv[c].transpose() * (Fx[c][p] * Co[c] + Goo[c][p]) - Cv[c].transpose() * Sx[p] * Co[c] * eo[c].asDiagonal());
        B.col(p).segment(off[c], b.size()) = Eigen::Map<const Vec>(b.data(), b.size());
      }
    B.array().colwise() /= rootE.array();
    if (response && !std::getenv("ECCE_QM_DOUBLE")) response->single(true);
    Mat V(len, 0), AV(len, 0), Y, Res = B;
    for (int it = 0;; ++it) {
      if (!Res.allFinite()) throw Error("coupled-perturbed SCF: the residual is not a finite number");
      std::vector<int> act;
      for (int p = 0; p < P; ++p)
        if (len && Res.col(p).cwiseProduct(rootE).cwiseAbs().maxCoeff() >= 1e-10) act.push_back(p);
      if (on_progress) on_progress(P - static_cast<int>(act.size()), P, it, false);
      if (act.empty()) break;
      if (it >= 100) throw Error("coupled-perturbed SCF did not converge");
      // New directions: the residuals outside the subspace, the large ones
      // first; the small ones wait for a later pass, when most have gone.
      Mat Z(len, act.size());
      for (size_t q = 0; q < act.size(); ++q) Z.col(q) = Res.col(act[q]);
      for (int k = 0; k < 2 && V.cols(); ++k) Z -= V * (V.transpose() * Z).eval();
      Eigen::ColPivHouseholderQR<Mat> qr(Z);
      const Vec diag = qr.matrixQR().diagonal().cwiseAbs();
      int m = 0;
      while (m < diag.size() && diag(m) > 0 && (m == 0 || diag(m) > 0.03 * diag(0))) ++m;
      if (m == 0 || V.cols() + m > static_cast<Eigen::Index>(len)) throw Error("coupled-perturbed SCF did not converge");
      Mat Q = qr.householderQ() * Mat::Identity(len, m);
      if (V.cols()) {
        Q -= V * (V.transpose() * Q).eval();
        Q = Eigen::HouseholderQR<Mat>(Q).householderQ() * Mat::Identity(len, m);
      }
      std::vector<MatV> Ds(nch, MatV(m));
#pragma omp parallel for schedule(static)
      for (int q = 0; q < m; ++q) {
        const Vec u = Q.col(q).cwiseQuotient(rootE);
        for (int c = 0; c < nch; ++c) Ds[c][q] = Cv[c] * Eigen::Map<const Mat>(u.data() + off[c], dE[c].rows(), dE[c].cols());
      }
      const std::vector<MatV> Gd = gmat(Ds);
      Mat AQ = Q;
#pragma omp parallel for schedule(static)
      for (int q = 0; q < m; ++q)
        for (int c = 0; c < nch; ++c) {
          const Mat g = Cv[c].transpose() * Gd[c][q];
          AQ.col(q).segment(off[c], g.size()) += Eigen::Map<const Vec>(g.data(), g.size()).cwiseQuotient(rootE.segment(off[c], g.size()));
        }
      const Eigen::Index k0 = V.cols();
      V.conservativeResize(Eigen::NoChange, k0 + m);
      AV.conservativeResize(Eigen::NoChange, k0 + m);
      V.rightCols(m) = Q;
      AV.rightCols(m) = AQ;
      // LU of the matrix as it came out: it is indefinite where the SCF solution
      // is not a minimum, and symmetrising its rounding noise away leaves a
      // residual inside the subspace that no new direction can remove.
      Y = (V.transpose() * AV).partialPivLu().solve(V.transpose() * B);
      Res = B - AV * Y;
    }
    if (V.cols()) {
      const Mat X = V * Y;
#pragma omp parallel for schedule(static)
      for (int p = 0; p < P; ++p) {
        const Vec u = X.col(p).cwiseQuotient(rootE);
        for (int c = 0; c < nch; ++c) Wd[c][p] += Cv[c] * Eigen::Map<const Mat>(u.data() + off[c], dE[c].rows(), dE[c].cols());
      }
    }
    if (Timing::get().on()) std::fprintf(stderr, "CPHF subspace %ld vectors\n", static_cast<long>(V.cols()));
  }

  tcp.reset();
  if (on_progress) on_progress(P, P, 0, true);
  // ---- response terms: sum over spins of D^y F^x - W^y S^x, with W = D F D ----
  if (response) response->single(false);
  const std::vector<MatV> Gy = gmat(Wd);
  std::vector<MatV> Dy(nch, MatV(P)), Wy(nch, MatV(P));
  for (int c = 0; c < nch; ++c) {
    const Mat &Ds = *Dc[c], &F = *Fc[c];
#pragma omp parallel for schedule(static)
    for (int p = 0; p < P; ++p) {
      const Mat t = Wd[c][p] * Co[c].transpose();
      Dy[c][p] = t + t.transpose();
      const Mat Foo = Co[c].transpose() * (Fx[c][p] * Co[c] + Gy[c][p]);  // F^y between occupied orbitals
      const Mat DFD = Dy[c][p] * F * Ds;
      Wy[c][p] = DFD + DFD.transpose() + Co[c] * Foo * Co[c].transpose();
    }
  }
  Mat Hr = Mat::Zero(P, P);
#pragma omp parallel for schedule(static)
  for (int y = 0; y < P; ++y)
    for (int x = 0; x < P; ++x) {
      double v = 0;
      for (int c = 0; c < nch; ++c) v += wch * (Dy[c][y].cwiseProduct(Fx[c][x]).sum() - Wy[c][y].cwiseProduct(Sx[x]).sum());
      Hr(x, y) = v;
    }
  H += Hr;

  // ---- D3(BJ): central differences of its analytic gradient (no SCF, cheap
  // and accurate to ~1e-9 at this step). ----
  D3Params dp;
  if (!opt.dispersion.empty() && d3bj_params(opt.method, dp)) {
    const double h = 1e-4;
    Molecule mm = mol;
    for (int p = 0; p < P; ++p) {
      std::vector<double> gp(P, 0.0), gm(P, 0.0);
      mm.atoms[p / 3].x[p % 3] = mol.atoms[p / 3].x[p % 3] + h;
      d3bj_energy(mm, dp, &gp);
      mm.atoms[p / 3].x[p % 3] = mol.atoms[p / 3].x[p % 3] - h;
      d3bj_energy(mm, dp, &gm);
      mm.atoms[p / 3].x[p % 3] = mol.atoms[p / 3].x[p % 3];
      for (int x = 0; x < P; ++x) H(x, p) += (gp[x] - gm[x]) / (2 * h);
    }
  }

  {
    // A move leaves the gradient g as it is, a turn turns it: H (e x r) = e x g.
    const double turn_limit = xc || pcm ? kInvarianceLimitGridTurn : kInvarianceLimit;
    MatV rows;
    for (int p = 0; p < P; ++p) rows.push_back(H.row(p));
    check_invariance(translation_error(rows), kInvarianceLimit, "moves");
    const std::vector<double> g = scf_gradient(basis, mol, opt, r);
    double size = 1, worst = 0;
    for (const Atom& a : mol.atoms)
      for (int k = 0; k < 3; ++k) size = std::max(size, std::fabs(a.x[k] - mol.atoms[0].x[k]));
    for (int k = 0; k < 3; ++k) {
      const int i = (k + 1) % 3, j = (k + 2) % 3;
      Vec turn = Vec::Zero(P), dg = Vec::Zero(P);
      for (int a = 0; a < natm; ++a) {
        turn(3 * a + i) = -(mol.atoms[a].x[j] - mol.atoms[0].x[j]);
        turn(3 * a + j) = mol.atoms[a].x[i] - mol.atoms[0].x[i];
        dg(3 * a + i) = -g[3 * a + j];
        dg(3 * a + j) = g[3 * a + i];
      }
      const double v = (H * turn - dg).cwiseAbs().maxCoeff() / size;
      if (!(v <= worst)) worst = v;
    }
    check_invariance(worst, turn_limit, "turns");
  }

  Derivatives d;
  d.hessian = 0.5 * (H + H.transpose());

  // ---- dipole derivatives: nuclear charge, density response, and the basis
  // functions moving with the nucleus (fixed density) ----
  {
    const OneElectron oe = one_electron(basis);
    for (int k = 0; k < 3; ++k) basis.env()[PTR_COMMON_ORIG + k] = 0.0;
    const MatV irp = pair_ints(basis, sp ? int1e_irp_sph : int1e_irp_cart, 9);
    d.dmu = Mat::Zero(3, P);
    for (int A = 0; A < natm; ++A)
      for (int k = 0; k < 3; ++k) {
        const int p = 3 * A + k;
        Mat Dyt = Mat::Zero(n, n);
        for (int c = 0; c < nch; ++c) Dyt += wch * Dy[c][p];
        for (int c = 0; c < 3; ++c) {
          double fix = 0;
          for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) {
              const double dij = Dt(i, j), t = irp[3 * c + k](i, j);
              if (aoatom[i] == A) fix += dij * ((c == k ? r.S(i, j) : 0.0) + t);
              if (aoatom[j] == A) fix -= dij * t;
            }
          d.dmu(c, p) = mol.atoms[A].nuclear_charge() * (c == k ? 1.0 : 0.0) - Dyt.cwiseProduct(oe.dip[c]).sum() - fix;
        }
      }
  }
  if (!d.hessian.allFinite() || !d.dmu.allFinite()) throw Error("the analytic Hessian is not finite");
  return d;
}

}  // namespace qm
