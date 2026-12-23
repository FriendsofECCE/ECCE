#include "excited.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numeric>

#include "df.hpp"
#include "grid.hpp"
#include "integrals.hpp"
#include "timing.hpp"
#include "xc.hpp"

namespace qm {

using Index = Eigen::Index;

namespace {

constexpr double kResidual = 1e-5;  // of a normalised state; the energy error goes with its square
constexpr int kMaxIterations = 100;
constexpr double kPairWeight = 0.01;  // pairs listed

// A x for trial vectors x (empty x occupied, column-major, one per column):
//   (A x)_ai = (e_a - e_i) x_ai + sum_bj [2 (ai|bj) - c (ij|ab) + kernel] x_bj
// for a singlet; a triplet has no Coulomb term and the spin-difference kernel.
class SingleExcitations {
 public:
  SingleExcitations(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult& r)
      : no_(r.nalpha), nv_(static_cast<int>(r.C_a.cols()) - r.nalpha), Co_(r.C_a.leftCols(no_)), Cv_(r.C_a.rightCols(nv_)) {
    const FunctionalSpec fs = functional_by_name(opt.method);
    exx_ = fs.exx;
    if (opt.fit) {
      df_ = r.fit && r.fit->same_geometry(basis) ? r.fit : std::make_shared<const DfStore>(basis);
      if (exx_ != 0) Bij_ = df_->half_transform(Co_.data(), no_) * Co_;
    } else {
      eri_.reset(new EriStore(basis));
    }
    if (!fs.is_hf()) {
      // The kernel on the small grid the analytic Hessian also takes.
      constexpr int nr = 50, na = 194;
      const bool small = opt.small_grid_cycles && opt.grid_radial * opt.grid_angular > 2 * nr * na;
      xc_.reset(new XcIntegrator(basis, fs, small ? make_grid(mol, nr, na, true)
                                                  : make_grid(mol, opt.grid_radial, opt.grid_angular, opt.grid_prune)));
    }
    gap_.resize(dim());
    for (int i = 0; i < no_; ++i)
      for (int a = 0; a < nv_; ++a) gap_(static_cast<Index>(i) * nv_ + a) = r.eps_a(no_ + a) - r.eps_a(i);
  }

  Index dim() const { return static_cast<Index>(no_) * nv_; }
  int occupied() const { return no_; }
  int empty() const { return nv_; }
  const Vec& gap() const { return gap_; }

  Mat apply(const Mat& x, bool triplet) const {
    Mat out(x.rows(), x.cols());
    constexpr Index kChunk = 16;  // bounds the memory of J and K
    for (Index k = 0; k < x.cols(); k += kChunk) {
      const Index m = std::min(kChunk, x.cols() - k);
      out.middleCols(k, m) = part(x.middleCols(k, m), triplet);
    }
    return out;
  }

 private:
  Mat part(const Mat& x, bool triplet) const {
    const int m = static_cast<int>(x.cols());
    std::vector<Mat> W(m), S(m), G(m), J, K;
    for (int k = 0; k < m; ++k) {
      W[k] = Cv_ * Eigen::Map<const Mat>(x.col(k).data(), nv_, no_);
      const Mat t = W[k] * Co_.transpose();
      S[k] = t + t.transpose();
      G[k] = Mat::Zero(Co_.rows(), no_);
    }
    if (df_) {
      if (!triplet) df_->jk(S, J, K, false);
      if (exx_ != 0)
        for (int k = 0; k < m; ++k) G[k] -= exx_ * (df_->half_transform(W[k].data(), no_).transpose() * Bij_);
    } else if (exx_ != 0) {
      // The exchange takes one half of the symmetrised density, W C^T alone:
      // half the sum of what its symmetric and antisymmetric parts give.
      std::vector<Mat> D = S;
      for (int k = 0; k < m; ++k) D.push_back(2.0 * W[k] * Co_.transpose() - S[k]);
      eri_->jk_mixed(D, m, J, K);
      for (int k = 0; k < m; ++k) G[k] -= 0.5 * exx_ * ((K[k] + K[m + k]) * Co_);
    } else if (!triplet) {
      eri_->jk(S, J, K, false);
    }
    if (!triplet)
      for (int k = 0; k < m; ++k) G[k] += J[k] * Co_;
    if (xc_) {
      std::vector<Mat> C{Co_};
      std::vector<std::vector<Mat>> w{W};
      if (triplet) {  // alpha up, beta down by the same density
        C.push_back(Co_);
        w.push_back(W);
        for (Mat& b : w[1]) b = -b;
      }
      const auto V = xc_->kernel(C, w);
      // Both ways of calling it give twice what a spin-adapted state needs.
      for (int k = 0; k < m; ++k) G[k] += 0.5 * V[0][k];
    }
    Mat out(x.rows(), m);
    for (int k = 0; k < m; ++k) {
      Eigen::Map<Mat>(out.col(k).data(), nv_, no_) = Cv_.transpose() * G[k];
      out.col(k).array() += gap_.array() * x.col(k).array();
    }
    return out;
  }

  int no_, nv_;
  Mat Co_, Cv_, Bij_;  // Bij: (fitting function, j) x i
  Vec gap_;
  double exx_ = 0;
  std::shared_ptr<const DfStore> df_;
  std::unique_ptr<EriStore> eri_;
  std::unique_ptr<XcIntegrator> xc_;
};

// The parts of the columns of N outside span(V), orthonormal; what is nearly
// in it already is dropped.
Mat orthonormal_to(const Mat& V, const Mat& N) {
  Mat out(N.rows(), N.cols());
  Index m = 0;
  for (Index k = 0; k < N.cols(); ++k) {
    Vec v = N.col(k);
    const double start = v.norm();
    if (start == 0) continue;
    v /= start;
    double left = 1;
    for (int pass = 0; pass < 2; ++pass) {
      if (V.cols()) v -= V * (V.transpose() * v).eval();
      if (m) v -= out.leftCols(m) * (out.leftCols(m).transpose() * v).eval();
      const double nv = v.norm();
      left *= nv;
      if (left < 1e-4) break;
      v /= nv;
    }
    if (left >= 1e-4) out.col(m++) = v;
  }
  return out.leftCols(m);
}

struct Roots {
  Vec e;
  Mat x;
  bool converged = false;
  int iterations = 0;
};

Roots davidson(const SingleExcitations& A, int n, bool triplet) {
  const Index dim = A.dim();
  n = static_cast<int>(std::min<Index>(n, dim));
  // More start vectors than states: a state of a symmetry that no start vector
  // has would never be found, and the order of the states is not that of the
  // orbital energy differences.
  Index start = std::min<Index>(dim, std::max(3 * n, n + 12));
  std::vector<Index> order(dim);
  std::iota(order.begin(), order.end(), Index(0));
  std::stable_sort(order.begin(), order.end(), [&](Index a, Index b) { return A.gap()(a) < A.gap()(b); });
  while (start < dim && A.gap()(order[start]) - A.gap()(order[start - 1]) < 1e-4) ++start;  // whole degenerate sets
  Mat V = Mat::Zero(dim, start);
  for (Index k = 0; k < start; ++k) V(order[k], k) = 1;
  Mat AV = A.apply(V, triplet);
  const Index largest = std::max<Index>(start + 4 * n, 12 * n);
  Roots r;
  for (int it = 1;; ++it) {
    const Mat H = V.transpose() * AV;
    const Eigen::SelfAdjointEigenSolver<Mat> es(0.5 * (H + H.transpose()));
    const Mat y = es.eigenvectors().leftCols(n);
    r.e = es.eigenvalues().head(n);
    r.x = V * y;
    r.iterations = it;
    const Mat Ax = AV * y;
    Mat next(dim, n);
    int open = 0;
    for (int k = 0; k < n; ++k) {
      Vec res = Ax.col(k) - r.e(k) * r.x.col(k);
      if (res.norm() < kResidual) continue;
      for (Index p = 0; p < dim; ++p) {
        double d = r.e(k) - A.gap()(p);
        if (std::fabs(d) < 1e-2) d = d < 0 ? -1e-2 : 1e-2;
        res(p) /= d;
      }
      next.col(open++) = res;
    }
    if (open == 0) { r.converged = true; return r; }
    if (it >= kMaxIterations) return r;
    if (V.cols() + open > largest) {  // go on from the best vectors so far
      const Index keep = std::min<Index>(V.cols(), 3 * n);
      const Mat z = es.eigenvectors().leftCols(keep);
      V = (V * z).eval();
      AV = (AV * z).eval();
    }
    const Mat add = orthonormal_to(V, next.leftCols(open));
    if (add.cols() == 0) return r;
    const Mat Aadd = A.apply(add, triplet);
    const Index m = V.cols();
    V.conservativeResize(dim, m + add.cols());
    AV.conservativeResize(dim, m + add.cols());
    V.rightCols(add.cols()) = add;
    AV.rightCols(add.cols()) = Aadd;
  }
}

}  // namespace

std::string excited_states_refusal(const ScfOptions& opt) {
  if (opt.reference != Reference::Restricted) return "they need a closed shell (multiplicity 1, reference restricted)";
  if (!xc_analytic_hessian_supported(functional_by_name(opt.method)))
    return "method " + opt.method + " has no response kernel here; use hf, an LDA, a GGA or a global hybrid";
  if (opt.ivo) return "improved virtual orbitals (ivo) replace the orbitals they start from; turn ivo off";
  if (opt.solvent_eps > 0) return "the solvent's response to an excitation is not implemented; remove the solvent";
  return "";
}

ExcitedOutput excited_states(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult& r, int n,
                             ExcitedSpin spin) {
  Timed tm("Excited states (whole)");
  ExcitedOutput out;
  out.method = functional_by_name(opt.method).is_hf() ? "CIS" : "TDA";
  if (n < 1 || r.nalpha < 1 || r.C_a.cols() <= r.nalpha) return out;
  const SingleExcitations A(basis, mol, opt, r);
  const int no = A.occupied(), nv = A.empty();
  const OneElectron one = one_electron(basis);
  Mat dip[3];
  for (int c = 0; c < 3; ++c) dip[c] = r.C_a.rightCols(nv).transpose() * one.dip[c] * r.C_a.leftCols(no);
  for (const bool triplet : {false, true}) {
    if (spin == (triplet ? ExcitedSpin::Singlet : ExcitedSpin::Triplet)) continue;
    const Roots roots = davidson(A, n, triplet);
    out.converged = out.converged && roots.converged;
    out.iterations = std::max(out.iterations, roots.iterations);
    for (Index k = 0; k < roots.e.size(); ++k) {
      ExcitedState s;
      s.triplet = triplet;
      s.energy = roots.e(k);
      s.X = Eigen::Map<const Mat>(roots.x.col(k).data(), nv, no);
      Index a = 0, i = 0;
      s.X.cwiseAbs().maxCoeff(&a, &i);
      if (s.X(a, i) < 0) s.X = -s.X;  // the sign is free: the largest is positive
      for (i = 0; i < no; ++i)
        for (a = 0; a < nv; ++a)
          if (s.X(a, i) * s.X(a, i) >= kPairWeight)
            s.pairs.push_back({static_cast<int>(i), no + static_cast<int>(a), s.X(a, i)});
      std::stable_sort(s.pairs.begin(), s.pairs.end(), [](const ExcitedPair& p, const ExcitedPair& q) {
        return std::fabs(p.coefficient) > std::fabs(q.coefficient);
      });
      if (!triplet) {
        double d2 = 0;
        for (int c = 0; c < 3; ++c) {
          s.dipole[c] = std::sqrt(2.0) * s.X.cwiseProduct(dip[c]).sum();
          d2 += s.dipole[c] * s.dipole[c];
        }
        s.strength = 2.0 / 3.0 * s.energy * d2;
      }
      out.states.push_back(std::move(s));
    }
  }
  return out;
}

}  // namespace qm
