#include "gradient.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>
#include "cint_wrap.hpp"
#include "integrals.hpp"
#include "timing.hpp"
#include "d3.hpp"
#include "df.hpp"
#include "ecp.hpp"
#include "solvent.hpp"
#include "xc.hpp"

namespace qm {

namespace {

using Fn1 = CINTIntegralFunction;
using Mat3 = std::array<Mat, 3>;

// <grad_x i | O | j> for all AO pairs (no symmetry: the derivative acts on i
// only), one matrix per Cartesian component.
Mat3 one_e_deriv(Basis& b, Fn1* f) {
  const int n = b.nbf(), ns = b.nshl();
  Mat3 out = {Mat::Zero(n, n), Mat::Zero(n, n), Mat::Zero(n, n)};
  const auto& sh = b.shells();
  std::vector<double> buf, cache;
  for (int I = 0; I < ns; ++I)
    for (int J = 0; J < ns; ++J) {
      int shls[2] = {I, J};
      const int ni = sh[I].nao, nj = sh[J].nao;
      buf.assign(static_cast<size_t>(ni) * nj * 3, 0.0);
      size_t cs = f(nullptr, nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data(), nullptr, nullptr);
      cache.resize(cs + 16);
      f(buf.data(), nullptr, shls, b.atm().data(), b.natm(), b.bas().data(), ns, b.env().data(), nullptr, cache.data());
      for (int c = 0; c < 3; ++c)
        for (int j = 0; j < nj; ++j)
          for (int i = 0; i < ni; ++i) out[c](sh[I].ao0 + i, sh[J].ao0 + j) = buf[c * ni * nj + j * ni + i];
    }
  return out;
}

}  // namespace

std::vector<double> scf_gradient(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult& r) {
  Timed tm("gradient (whole)");
  const int n = basis.nbf(), natm = static_cast<int>(mol.atoms.size());
  const bool sp = basis.spherical();
  const bool closed = r.reference == Reference::Restricted;
  const FunctionalSpec fs = functional_by_name(opt.method);
  const auto& sh = basis.shells();
  std::vector<int> aoatom(n);
  for (const Shell& s : sh)
    for (int k = 0; k < s.nao; ++k) aoatom[s.ao0 + k] = s.atom;

  std::vector<double> g(3 * natm, 0.0);
  const Mat Dt = r.D_a + r.D_b;

  // Nuclear repulsion.
  for (int A = 0; A < natm; ++A)
    for (int B = 0; B < natm; ++B) {
      if (A == B) continue;
      double d[3], r2 = 0;
      for (int k = 0; k < 3; ++k) { d[k] = mol.atoms[A].x[k] - mol.atoms[B].x[k]; r2 += d[k] * d[k]; }
      const double f = -mol.atoms[A].nuclear_charge() * mol.atoms[B].nuclear_charge() / (r2 * std::sqrt(r2));
      for (int k = 0; k < 3; ++k) g[3 * A + k] += f * d[k];
    }

  // Energy-weighted density.  S^-1 F D + D F S^-1 is also right for ROHF,
  // where the orbitals are stationary only against the rotations that
  // change the energy.
  const Mat Si = r.S.inverse();
  Mat W = Mat::Zero(n, n);
  {
    const Mat Wa = Si * r.F_a * r.D_a, Wb = Si * r.F_b * r.D_b;
    W = 0.5 * (Wa + Wa.transpose() + Wb + Wb.transpose());
  }

  // Overlap, kinetic: with i on atom A, dS_ij/dA = -(grad i|j), and the same
  // for j, which doubles the symmetric sum.
  {
    Mat3 ds = one_e_deriv(basis, sp ? int1e_ipovlp_sph : int1e_ipovlp_cart);
    Mat3 dk = one_e_deriv(basis, sp ? int1e_ipkin_sph : int1e_ipkin_cart);
    for (int c = 0; c < 3; ++c)
      for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j)
          g[3 * aoatom[i] + c] += 2 * W(i, j) * ds[c](i, j) - 2 * Dt(i, j) * dk[c](i, j);
  }

  // Nuclear attraction, nucleus by nucleus: functions on A contribute
  // 2 Z_C D_ij (grad i|1/r_C|j); the operator centre C gets minus the sum of
  // all of them (translation invariance).
  for (int C = 0; C < natm; ++C) {
    for (int k = 0; k < 3; ++k) basis.env()[PTR_RINV_ORIG + k] = mol.atoms[C].x[k];
    Mat3 dv = one_e_deriv(basis, sp ? int1e_iprinv_sph : int1e_iprinv_cart);
    const double Z = mol.atoms[C].nuclear_charge();
    for (int c = 0; c < 3; ++c) {
      double tot = 0;
      for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
          const double v = 2 * Z * Dt(i, j) * dv[c](i, j);
          g[3 * aoatom[i] + c] += v;
          tot += v;
        }
      g[3 * C + c] -= tot;
    }
  }

  if (!basis.ecps().empty()) ecp_gradient(basis, Dt, g);

  // Two-electron terms.  The derivative acts on the first function of
  // (ij|kl).  Over quartets that are different, each centre X of one takes
  // -4 [ Dt_ij Dt_kl - exx/2 sum_s (D_ik D_jl + D_il D_jk) ] (grad on X).
  if (opt.fit) {
    std::vector<Mat> C{r.C_a.leftCols(r.nalpha)};
    if (!closed) C.push_back(r.C_b.leftCols(r.nbeta));
    const std::shared_ptr<const DfStore> df = r.fit && r.fit->same_geometry(basis) ? r.fit : std::make_shared<const DfStore>(basis);
    df->gradient(basis, C, Dt, fs.exx, g);
  } else {
    Timed tm2("4c gradient");
    const int ns = basis.nshl();
    // The part of the density contraction with cj Dt Dt - exx sum_s D D and the
    // integrals the basis is set to: 1/r, or erf(omega r)/r for long range.
    auto contract = [&](double cj, double exx) {
      const std::array<const Mat*, 2> D = {&r.D_a, &r.D_b};
      CINTOpt* opt2 = nullptr;
      int2e_ip1_optimizer(&opt2, basis.atm().data(), basis.natm(), basis.bas().data(), ns, basis.env().data());
      Fn1* f = sp ? int2e_ip1_sph : int2e_ip1_cart;
      int maxn = 0;
      for (auto& s : sh) maxn = std::max(maxn, s.nao);
      // Per shell-pair maxima of |D| and the Schwarz bounds let the loop skip
      // quartets whose largest possible contribution is negligible.
      const std::vector<double> Qd = schwarz_bounds(basis, true), Q = schwarz_bounds(basis, false);
      std::vector<double> dT(static_cast<size_t>(ns) * ns, 0.0), dS(dT);
      for (int I = 0; I < ns; ++I)
        for (int J = 0; J < ns; ++J) {
          const auto blkI = sh[I].nao, blkJ = sh[J].nao;
          dT[I * ns + J] = Dt.block(sh[I].ao0, sh[J].ao0, blkI, blkJ).cwiseAbs().maxCoeff();
          dS[I * ns + J] = std::max(r.D_a.block(sh[I].ao0, sh[J].ao0, blkI, blkJ).cwiseAbs().maxCoeff(),
                                    r.D_b.block(sh[I].ao0, sh[J].ao0, blkI, blkJ).cwiseAbs().maxCoeff());
        }
      // I >= J; a pair whose functions do not overlap makes no integral
      std::vector<std::pair<int, int>> pairs;
      for (int I = 0; I < ns; ++I)
        for (int J = 0; J <= I; ++J)
          if (std::max({Q[I * ns + J], Qd[I * ns + J], Qd[J * ns + I]}) > 1e-16) pairs.push_back({I, J});
#pragma omp parallel
      {
        const size_t most = static_cast<size_t>(maxn) * maxn * maxn * maxn;
        std::vector<double> gt(3 * natm, 0.0), buf(most * 3), G(most), cache;
#pragma omp for schedule(dynamic, 2)
        for (int IJ = 0; IJ < static_cast<int>(pairs.size()); ++IJ)
          for (int KL = 0; KL <= IJ; ++KL) {
            const int S[4] = {pairs[IJ].first, pairs[IJ].second, pairs[KL].first, pairs[KL].second};
            const int I = S[0], J = S[1], K = S[2], L = S[3];
            const double wmax = 4 * cj * dT[I * ns + J] * dT[K * ns + L] +
                                4 * exx * (dS[I * ns + K] * dS[J * ns + L] + dS[I * ns + L] * dS[J * ns + K]);
            const double q1 = Q[I * ns + J], q2 = Q[K * ns + L];
            // Moving all four functions together changes nothing: the atom
            // with most of them takes minus the sum of the others.
            int rest = sh[I].atom, best = 0;
            for (int x = 0; x < 4; ++x) {
              int c = 0;
              for (int y = 0; y < 4; ++y) c += sh[S[y]].atom == sh[S[x]].atom;
              if (c > best) { best = c; rest = sh[S[x]].atom; }
            }
            if (best == 4) continue;
            bool have = false;
            const int nn[4] = {sh[I].nao, sh[J].nao, sh[K].nao, sh[L].nao};
            const size_t blk = static_cast<size_t>(nn[0]) * nn[1] * nn[2] * nn[3];
            const double f4 = -4.0 * (I == J ? 0.5 : 1) * (K == L ? 0.5 : 1) * (IJ == KL ? 0.5 : 1);
            for (int x = 0; x < 4; ++x) {
              const int A = sh[S[x]].atom;
              if (A == rest) continue;
              // the derivative acts on the first function: x, its partner, the other pair
              const int o[4] = {x, x ^ 1, x < 2 ? 2 : 0, x < 2 ? 3 : 1};
              if (Qd[S[o[0]] * ns + S[o[1]]] * (x < 2 ? q2 : q1) * wmax < kSchwarzThreshold) continue;
              int shls[4] = {S[o[0]], S[o[1]], S[o[2]], S[o[3]]};
              const size_t cs = f(nullptr, nullptr, shls, basis.atm().data(), basis.natm(), basis.bas().data(), ns, basis.env().data(), opt2, nullptr);
              if (cache.size() < cs + 16) cache.resize(cs + 16);
              if (!f(buf.data(), nullptr, shls, basis.atm().data(), basis.natm(), basis.bas().data(), ns, basis.env().data(), opt2, cache.data())) continue;
              if (!have) {
                have = true;
                size_t p = 0;
                for (int l = 0; l < nn[3]; ++l)
                  for (int k = 0; k < nn[2]; ++k) {
                    const int kk = sh[K].ao0 + k, ll = sh[L].ao0 + l;
                    const double dkl = cj * Dt(kk, ll);
                    for (int j = 0; j < nn[1]; ++j) {
                      const int b = sh[J].ao0 + j;
                      for (int i = 0; i < nn[0]; ++i) G[p + i] = dkl * Dt(sh[I].ao0 + i, b);
                      if (exx != 0.0)
                        for (int s = 0; s < 2; ++s) {
                          const Mat& Ds = *D[s];
                          const double u = 0.5 * exx * Ds(b, ll), v = 0.5 * exx * Ds(b, kk);
                          const double *dk = &Ds(sh[I].ao0, kk), *dl = &Ds(sh[I].ao0, ll);
                          for (int i = 0; i < nn[0]; ++i) G[p + i] -= u * dk[i] + v * dl[i];
                        }
                      p += nn[0];
                    }
                  }
              }
              const size_t stride[4] = {1, static_cast<size_t>(nn[0]), static_cast<size_t>(nn[0]) * nn[1],
                                        static_cast<size_t>(nn[0]) * nn[1] * nn[2]};
              const size_t s0 = stride[o[0]];
              double acc[3] = {0, 0, 0};
              const double *bx = buf.data(), *by = bx + blk, *bz = by + blk;
              for (int d = 0; d < nn[o[3]]; ++d)
                for (int c = 0; c < nn[o[2]]; ++c)
                  for (int b = 0; b < nn[o[1]]; ++b) {
                    const double* w = &G[d * stride[o[3]] + c * stride[o[2]] + b * stride[o[1]]];
                    for (int a = 0; a < nn[o[0]]; ++a) {
                      const double wa = w[a * s0];
                      acc[0] += wa * *bx++; acc[1] += wa * *by++; acc[2] += wa * *bz++;
                    }
                  }
              for (int c = 0; c < 3; ++c) { gt[3 * A + c] += f4 * acc[c]; gt[3 * rest + c] -= f4 * acc[c]; }
            }
          }
#pragma omp critical
        for (int k = 0; k < 3 * natm; ++k) g[k] += gt[k];
      }
      CINTdel_optimizer(&opt2);
    };
    contract(1.0, fs.exx);
    if (fs.range_separated()) {
      const AttenuatedCoulomb op(basis, fs.omega);
      contract(0.0, fs.lr);
    }
  }

  // The converged Fock matrix already carries the reaction-field term, so W
  // above covers the Pulay part; what remains is the explicit dependence of
  // the polarisation energy on the nuclei.
  if (opt.solvent_eps > 0) {
    CpcmField field(basis, mol, opt.solvent_eps, opt.cavity_scale, false);
    const Vec q = field.cavity().charges(field.potential(Dt));
    field.cavity().add_gradient(mol, q, g);
    field.add_electronic_gradient(Dt, q, g);
  }

  if (!fs.is_hf()) {
    XcIntegrator xc(basis, fs, make_grid(mol, opt.grid_radial, opt.grid_angular, opt.grid_prune));
    std::vector<double> gx;
    xc.gradient(r.D_a, r.D_b, closed, gx);
    for (int k = 0; k < 3 * natm; ++k) g[k] += gx[k];
  }

  if (!opt.dispersion.empty()) {
    D3Params dp;
    if (d3bj_params(opt.method, dp)) d3bj_energy(mol, dp, &g);
  }
  return g;
}

}  // namespace qm
