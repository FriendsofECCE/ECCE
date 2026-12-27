// MP2 energy from canonical RHF or UHF orbitals.  The integrals (ia|jb) of
// each occupied pair come either from the fitted three-index tensor,
// (ia|jb) = sum_P B_ia^P B_jb^P, or from the stored four-centre integrals in
// two quarter-transformations at a time.
#include "mp2.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <functional>
#include <memory>
#include <vector>
#include "df.hpp"
#include "integrals.hpp"
#include "timing.hpp"

namespace qm {

namespace {

struct Pairing {
  const char* orbital;
  const char* fitting;
};
// Each set made for its orbital basis (Weigend, Koehn, Haettig 2002; Hellweg
// et al. 2007), as Psi4 and ORCA pair them.
const Pairing kRiSets[] = {
    {"cc-pvdz", "cc-pVDZ-RIFIT"}, {"cc-pvtz", "cc-pVTZ-RIFIT"},   {"aug-cc-pvdz", "aug-cc-pVDZ-RIFIT"},
    {"def2-svp", "def2-SVP-RIFIT"}, {"def2-tzvp", "def2-TZVP-RIFIT"},
};

std::string lower(const std::string& s) {
  std::string r;
  for (char c : s) r += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return r;
}

std::string ri_orbital_sets() {
  std::string s;
  for (const auto& p : kRiSets) s += (s.empty() ? "" : ", ") + std::string(p.orbital);
  return s;
}

// Electrons of the noble-gas shell below an element.
int noble_core(int Z) {
  return Z <= 2 ? 0 : Z <= 10 ? 2 : Z <= 18 ? 10 : Z <= 36 ? 18 : Z <= 54 ? 36 : Z <= 86 ? 54 : 86;
}

// The orbitals of one spin that enter the correlation.
struct Spin {
  Mat Co, Cv;
  Vec eo, ev;
};

// Occupied columns by occupation, not by position, so that a reference with a
// hole below the top still gets the right denominators; the lowest `frozen`
// occupied ones are left out.
Spin split(const Mat& C, const Vec& eps, const Vec& occ, int nocc, int frozen) {
  std::vector<int> o, v;
  const bool by_occ = occ.size() == C.cols();
  for (int k = 0; k < C.cols(); ++k) ((by_occ ? occ(k) > 0.5 : k < nocc) ? o : v).push_back(k);
  std::stable_sort(o.begin(), o.end(), [&](int a, int b) { return eps(a) < eps(b); });
  o.erase(o.begin(), o.begin() + std::min<size_t>(frozen, o.size()));
  Spin s;
  s.Co.resize(C.rows(), o.size());
  s.eo.resize(o.size());
  s.Cv.resize(C.rows(), v.size());
  s.ev.resize(v.size());
  for (size_t k = 0; k < o.size(); ++k) { s.Co.col(k) = C.col(o[k]); s.eo(k) = eps(o[k]); }
  for (size_t k = 0; k < v.size(); ++k) { s.Cv.col(k) = C.col(v[k]); s.ev(k) = eps(v[k]); }
  return s;
}

// K(a, b) = (ia|jb) of one pair of occupied orbitals i, j.
using PairFn = std::function<void(int, int, Mat&)>;

// sum over i > j of sum_ab K_ab (K_ab - K_ba) / D: the same-spin energy of one spin.
double same_spin(const Spin& s, const PairFn& K) {
  const int o = static_cast<int>(s.eo.size()), v = static_cast<int>(s.ev.size());
  double e = 0;
#pragma omp parallel reduction(+ : e)
  {
    Mat k(v, v);
#pragma omp for schedule(dynamic, 1)
    for (int i = 0; i < o; ++i)
      for (int j = 0; j < i; ++j) {
        K(i, j, k);
        for (int b = 0; b < v; ++b)
          for (int a = 0; a < v; ++a) e += k(a, b) * (k(a, b) - k(b, a)) / (s.eo(i) + s.eo(j) - s.ev(a) - s.ev(b));
      }
  }
  return e;
}

// sum over all i (spin 1), j (spin 2) of sum_ab K_ab^2 / D.  One spin set for
// both: the pairs i < j are those of i > j transposed.
double opposite_spin(const Spin& s1, const Spin& s2, bool same_set, const PairFn& K) {
  const int o1 = static_cast<int>(s1.eo.size()), o2 = static_cast<int>(s2.eo.size());
  const int v1 = static_cast<int>(s1.ev.size()), v2 = static_cast<int>(s2.ev.size());
  double e = 0;
#pragma omp parallel reduction(+ : e)
  {
    Mat k(v1, v2);
#pragma omp for schedule(dynamic, 1)
    for (int i = 0; i < o1; ++i)
      for (int j = 0; j < (same_set ? i + 1 : o2); ++j) {
        K(i, j, k);
        double t = 0;
        for (int b = 0; b < v2; ++b)
          for (int a = 0; a < v1; ++a) t += k(a, b) * k(a, b) / (s1.eo(i) + s2.eo(j) - s1.ev(a) - s2.ev(b));
        e += (same_set && i != j ? 2 : 1) * t;
      }
  }
  return e;
}

// B_ia^P as a (naux o) x v matrix, row P + naux i.
Mat fitted_ov(const DfStore& ri, const Spin& s) {
  if (s.Co.cols() == 0 || s.Cv.cols() == 0) return Mat();
  const Mat X = ri.half_transform<double>(s.Co.data(), static_cast<int>(s.Co.cols()));
  return X * s.Cv;
}

using RowMat = Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor>;

inline size_t packed_index(size_t ij, size_t kl) { return ij >= kl ? ij * (ij + 1) / 2 + kl : kl * (kl + 1) / 2 + ij; }

// (ia|rs) for every pair r >= s, one row per i + o a, for each spin set.
std::vector<RowMat> first_half(const EriStore& eri, int n, const std::vector<const Spin*>& spins) {
  const size_t np = static_cast<size_t>(n) * (n + 1) / 2;
  std::vector<RowMat> X;
  for (const Spin* s : spins) X.emplace_back(s->Co.cols() * s->Cv.cols(), static_cast<Eigen::Index>(np));
  const double* w = eri.packed();
#pragma omp parallel
  {
    Mat M(n, n), T, U;
#pragma omp for schedule(dynamic, 16)
    for (long kl = 0; kl < static_cast<long>(np); ++kl) {
      for (int p = 0, pq = 0; p < n; ++p)
        for (int q = 0; q <= p; ++q, ++pq) M(p, q) = M(q, p) = w[packed_index(pq, kl)];
      for (size_t t = 0; t < spins.size(); ++t) {
        if (X[t].rows() == 0) continue;
        T.noalias() = spins[t]->Co.transpose() * M;
        U.noalias() = T * spins[t]->Cv;
        X[t].col(kl) = Eigen::Map<const Vec>(U.data(), U.size());
      }
    }
  }
  return X;
}

// (ia|jb) with row i + o1 a and column j + o2 b.
RowMat second_half(const RowMat& X, int n, const Spin& s2) {
  const Eigen::Index cols = s2.Co.cols() * s2.Cv.cols();
  RowMat G(X.rows(), cols);
  if (cols == 0) return G;
#pragma omp parallel
  {
    Mat N(n, n), T, U;
#pragma omp for schedule(dynamic, 4)
    for (long ia = 0; ia < static_cast<long>(X.rows()); ++ia) {
      const double* x = X.row(ia).data();
      for (int p = 0, pq = 0; p < n; ++p)
        for (int q = 0; q <= p; ++q, ++pq) N(p, q) = N(q, p) = x[pq];
      T.noalias() = s2.Co.transpose() * N;
      U.noalias() = T * s2.Cv;
      G.row(ia) = Eigen::Map<const Vec>(U.data(), U.size()).transpose();
    }
  }
  return G;
}

}  // namespace

std::string mp2_fitting_set_for(const std::string& orbital_basis) {
  const std::string k = lower(orbital_basis);
  for (const auto& p : kRiSets)
    if (k == p.orbital) return p.fitting;
  return "";
}

int frozen_core_orbitals(const Molecule& mol) {
  int n = 0;
  for (const Atom& a : mol.atoms)
    if (a.Z > 0) n += std::max(0, noble_core(a.Z) - a.core) / 2;
  return n;
}

Mp2Result run_mp2(Basis& b, const Molecule& mol, const ScfResult& r, const Mp2Options& o) {
  Timed tm("MP2");
  const auto t0 = std::chrono::steady_clock::now();
  if (r.reference == Reference::RestrictedOpen && r.nalpha != r.nbeta)
    throw Error("MP2 needs a restricted (RHF) or unrestricted (UHF) reference; restricted open-shell MP2 is not available. "
                "Use the method ump2 (UHF orbitals) for an open shell");
  if (!r.converged) throw Error("MP2: the SCF did not converge");
  Mp2Result m;
  m.unrestricted = r.reference == Reference::Unrestricted;
  m.e_scf = r.energy;
  m.frozen = o.frozen_core ? std::min({frozen_core_orbitals(mol), r.nalpha, r.nbeta}) : 0;
  const Spin a = split(r.C_a, r.eps_a, r.occ_a, r.nalpha, m.frozen);
  const Spin bspin = m.unrestricted ? split(r.C_b, r.eps_b, r.occ_b, r.nbeta, m.frozen) : Spin();
  const Spin& be = m.unrestricted ? bspin : a;
  m.occ_a = static_cast<int>(a.eo.size());
  m.virt_a = static_cast<int>(a.ev.size());
  m.occ_b = static_cast<int>(be.eo.size());
  m.virt_b = static_cast<int>(be.ev.size());

  std::string set = o.fitting == Mp2Fitting::No ? "" : mp2_fitting_set_for(b.name());
  if (o.fitting == Mp2Fitting::Yes && set.empty())
    throw Error("mp2_density_fitting true: no correlation-fitting set is known for the basis '" + b.name() +
                "' (there is one for " + ri_orbital_sets() + "); use mp2_density_fitting auto or false");
  if (o.fitting == Mp2Fitting::Auto && set.empty())
    m.exact_why = "no correlation-fitting set is known for the basis " + b.name();
  std::unique_ptr<DfStore> ri;
  if (!set.empty()) {
    try {
      if (!b.spherical()) throw Error("density fitting needs spherical d and f functions");
      ri.reset(new DfStore(b, 12e9, set));
    } catch (const Error& e) {
      if (o.fitting == Mp2Fitting::Yes) throw Error(std::string("MP2 ") + e.what());
      m.exact_why = e.what();
    }
  }

  if (ri) {
    m.fitting_set = ri->set_name();
    m.fitting_functions = ri->naux();
    const int P = ri->naux();
    const Mat Ya = fitted_ov(*ri, a);
    const Mat Yb = m.unrestricted ? fitted_ov(*ri, be) : Mat();
    const Mat& Yb_ = m.unrestricted ? Yb : Ya;
    const int va = m.virt_a, vb = m.virt_b;
    auto kaa = [&](int i, int j, Mat& k) { k.noalias() = Ya.block(P * i, 0, P, va).transpose() * Ya.block(P * j, 0, P, va); };
    auto kbb = [&](int i, int j, Mat& k) { k.noalias() = Yb_.block(P * i, 0, P, vb).transpose() * Yb_.block(P * j, 0, P, vb); };
    auto kab = [&](int i, int j, Mat& k) { k.noalias() = Ya.block(P * i, 0, P, va).transpose() * Yb_.block(P * j, 0, P, vb); };
    if (m.unrestricted) {
      m.e_ss = same_spin(a, kaa) + same_spin(be, kbb);
      m.e_os = opposite_spin(a, be, false, kab);
    } else {
      m.e_ss = 2 * same_spin(a, kaa);
      m.e_os = opposite_spin(a, a, true, kaa);
    }
  } else {
    const int n = b.nbf();
    const double ov = static_cast<double>(m.occ_a) * m.virt_a + (m.unrestricted ? static_cast<double>(m.occ_b) * m.virt_b : 0);
    const double need = EriStore::bytes_needed(n) + 8.0 * ov * n * (n + 1) / 2 + 8.0 * ov * ov;
    if (need > 12e9)
      throw Error("MP2 with exact integrals needs " + std::to_string(need / 1e9) + " GB for " + std::to_string(n) +
                  " basis functions: too large; use a basis set with a correlation-fitting set (" + ri_orbital_sets() + ")");
    std::vector<RowMat> X;
    {
      const EriStore eri(b);
      std::vector<const Spin*> sp{&a};
      if (m.unrestricted) sp.push_back(&be);
      X = first_half(eri, n, sp);
    }
    const int oa = m.occ_a, ob = m.occ_b;
    auto from = [](const RowMat& G, int o1, int o2) {
      const RowMat* g = &G;
      return [g, o1, o2](int i, int j, Mat& k) {
        for (int bb = 0; bb < k.cols(); ++bb)
          for (int aa = 0; aa < k.rows(); ++aa) k(aa, bb) = (*g)(i + o1 * aa, j + o2 * bb);
      };
    };
    const RowMat Gaa = second_half(X[0], n, a);
    if (m.unrestricted) {
      const RowMat Gab = second_half(X[0], n, be);
      m.e_ss = same_spin(a, from(Gaa, oa, oa));
      m.e_os = opposite_spin(a, be, false, from(Gab, oa, ob));
      X[0].resize(0, 0);
      const RowMat Gbb = second_half(X[1], n, be);
      m.e_ss += same_spin(be, from(Gbb, ob, ob));
    } else {
      m.e_ss = 2 * same_spin(a, from(Gaa, oa, oa));
      m.e_os = opposite_spin(a, a, true, from(Gaa, oa, oa));
    }
  }
  m.e_corr = m.e_ss + m.e_os;
  m.e_total = m.e_scf + m.e_corr;
  m.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  return m;
}

}  // namespace qm
