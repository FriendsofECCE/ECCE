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

// The matrices A and B of the response equations times trial vectors x, one per
// column, empty x occupied and column-major:
//   (A x)_ai = (e_a - e_i) x_ai + sum_bj [(ai|bj) - c (ij|ab) + kernel] x_bj
//   (B x)_ai =                    sum_bj [(ai|bj) - c (ib|ja) + kernel] x_bj
// A closed shell has one channel, spatial orbitals: twice (ai|bj) for a singlet;
// no Coulomb term and the spin-difference kernel for a triplet.  An open shell
// has two, the alpha pairs of a vector before the beta pairs.
class SingleExcitations {
 public:
  SingleExcitations(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult& r) {
    ns_ = r.reference == Reference::Unrestricted ? 2 : 1;
    for (int s = 0; s < ns_; ++s) {
      const Mat& C = s ? r.C_b : r.C_a;
      no_[s] = s ? r.nbeta : r.nalpha;
      nv_[s] = static_cast<int>(C.cols()) - no_[s];
      Co_.push_back(C.leftCols(no_[s]));
      Cv_.push_back(C.rightCols(nv_[s]));
      offset_[s + 1] = offset_[s] + static_cast<Index>(no_[s]) * nv_[s];
    }
    const FunctionalSpec fs = functional_by_name(opt.method);
    exx_ = fs.exx;
    if (opt.fit) {
      df_ = r.fit && r.fit->same_geometry(basis) ? r.fit : std::make_shared<const DfStore>(basis);
      if (exx_ != 0)
        for (int s = 0; s < ns_; ++s) {
          Co_nu_.push_back(df_->half_transform<double>(Co_[s].data(), no_[s]));
          Bij_.push_back(Co_nu_[s] * Co_[s]);
        }
    } else {
      if (fs.range_separated()) {
        lr_ = fs.lr;
        eri_lr_ = long_range_store(basis, fs);
      }
      eri_.reset(new EriStore(basis));
    }
    if (!fs.is_hf()) {
      // The kernel on the small grid the analytic Hessian also takes; wB97X's
      // moves the states by up to 3e-4 Eh there, on 434 directions by 4e-6.
      const int nr = fs.fine_kernel ? 60 : 50, na = fs.fine_kernel ? 434 : 194;
      const bool small = opt.small_grid_cycles && opt.grid_radial * opt.grid_angular > 2 * nr * na;
      xc_.reset(new XcIntegrator(basis, fs, small ? make_grid(mol, nr, na, true)
                                                  : make_grid(mol, opt.grid_radial, opt.grid_angular, opt.grid_prune)));
    }
    gap_.resize(dim());
    for (int s = 0; s < ns_; ++s) {
      const Vec& e = s ? r.eps_b : r.eps_a;
      for (int i = 0; i < no_[s]; ++i)
        for (int a = 0; a < nv_[s]; ++a) gap_(offset_[s] + static_cast<Index>(i) * nv_[s] + a) = e(no_[s] + a) - e(i);
    }
  }

  Index dim() const { return offset_[ns_]; }
  int channels() const { return ns_; }
  int occupied(int s) const { return no_[s]; }
  const Vec& gap() const { return gap_; }
  // The pairs of one channel of a vector, as a matrix.
  Mat channel(const Vec& x, int s) const { return Eigen::Map<const Mat>(x.data() + offset_[s], nv_[s], no_[s]); }

  // A x, and B x too when it is asked for.
  Mat apply(const Mat& x, bool triplet, Mat* Bx = nullptr) const {
    Mat out(x.rows(), x.cols());
    if (Bx) Bx->resize(x.rows(), x.cols());
    constexpr Index kChunk = 16;  // bounds the memory of J and K
    for (Index k = 0; k < x.cols(); k += kChunk) {
      const Index m = std::min(kChunk, x.cols() - k);
      Mat b;
      out.middleCols(k, m) = part(x.middleCols(k, m), triplet, Bx ? &b : nullptr);
      if (Bx) Bx->middleCols(k, m) = b;
    }
    return out;
  }

 private:
  Mat part(const Mat& x, bool triplet, Mat* Bx) const {
    const int m = static_cast<int>(x.cols()), nd = ns_ * m;
    // One entry per channel and vector, all vectors of a channel together.
    // G is what A and B share, GA and GB the exchange of each.
    std::vector<Mat> W(nd), S(nd), G(nd), GA(nd), GB(nd), J, K;
    for (int d = 0; d < nd; ++d) {
      const int s = d / m;
      W[d] = Cv_[s] * Eigen::Map<const Mat>(x.col(d % m).data() + offset_[s], nv_[s], no_[s]);
      const Mat t = W[d] * Co_[s].transpose();
      S[d] = t + t.transpose();
      G[d] = GA[d] = GB[d] = Mat::Zero(Co_[s].rows(), no_[s]);
    }
    if (df_) {
      if (!triplet) df_->jk(S, J, K, false);
      if (exx_ != 0)
        for (int d = 0; d < nd; ++d) {
          const int s = d / m;
          const Mat w = df_->half_transform<double>(W[d].data(), no_[s]);
          GA[d] -= exx_ * (w.transpose() * Bij_[s]);
          if (Bx) GB[d] -= exx_ * (Co_nu_[s].transpose() * (w * Co_[s]).eval());
        }
    } else if (exx_ != 0 || eri_lr_) {
      // A takes one half of the symmetrised density, W C^T alone: half the
      // sum of what its symmetric and antisymmetric parts give.  B takes the
      // other half, C W^T: half their difference.
      std::vector<Mat> D = S;
      for (int d = 0; d < nd; ++d) D.push_back(2.0 * W[d] * Co_[d / m].transpose() - S[d]);
      auto exchange = [&](double fraction) {
        for (int d = 0; d < nd; ++d) {
          GA[d] -= 0.5 * fraction * ((K[d] + K[nd + d]) * Co_[d / m]);
          if (Bx) GB[d] -= 0.5 * fraction * ((K[d] - K[nd + d]) * Co_[d / m]);
        }
      };
      if (eri_lr_) {  // erf(omega r)/r
        eri_lr_->jk_mixed(D, nd, J, K);
        exchange(lr_);
      }
      if (exx_ != 0) {
        eri_->jk_mixed(D, nd, J, K);
        exchange(exx_);
      } else if (!triplet) {
        eri_->jk(S, J, K, false);
      }
    } else if (!triplet) {
      eri_->jk(S, J, K, false);
    }
    if (!triplet)
      for (int d = 0; d < nd; ++d) {
        if (ns_ == 1) G[d] += J[d] * Co_[0];
        else G[d] += 0.5 * ((J[d % m] + J[m + d % m]) * Co_[d / m]);
      }
    if (xc_) {
      std::vector<Mat> C = Co_;
      std::vector<std::vector<Mat>> w;
      for (int s = 0; s < ns_; ++s) w.emplace_back(W.begin() + s * m, W.begin() + (s + 1) * m);
      if (triplet) {  // alpha up, beta down by the same density
        C.push_back(Co_[0]);
        w.push_back(W);
        for (Mat& b : w[1]) b = -b;
      }
      const auto V = xc_->kernel(C, w);
      // It takes the symmetrised density, twice what A or B needs.
      for (int d = 0; d < nd; ++d) G[d] += 0.5 * V[d / m][d % m];
    }
    Mat out(x.rows(), m);
    if (Bx) Bx->resize(x.rows(), m);
    for (int d = 0; d < nd; ++d) {
      const int s = d / m, k = d % m;
      Eigen::Map<Mat>(out.col(k).data() + offset_[s], nv_[s], no_[s]) = Cv_[s].transpose() * (G[d] + GA[d]);
      if (Bx) Eigen::Map<Mat>(Bx->col(k).data() + offset_[s], nv_[s], no_[s]) = Cv_[s].transpose() * (G[d] + GB[d]);
    }
    for (int k = 0; k < m; ++k) out.col(k).array() += gap_.array() * x.col(k).array();
    return out;
  }

  int ns_ = 1, no_[2] = {0, 0}, nv_[2] = {0, 0};
  Index offset_[3] = {0, 0, 0};  // of each channel in a vector
  std::vector<Mat> Co_, Cv_;
  std::vector<Mat> Co_nu_, Bij_;  // (fitting function, j) x basis function, and x i
  Vec gap_;
  double exx_ = 0;
  std::shared_ptr<const DfStore> df_;
  std::unique_ptr<EriStore> eri_;
  std::shared_ptr<const EriStore> eri_lr_;  // of a range-separated functional
  double lr_ = 0;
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
  Mat x;                  // X, normalised to 1; with y: X^2 - Y^2 = 1
  Mat y;                  // the de-excitations, of the full equations only
  bool unstable = false;  // the lowest root is imaginary; no states then
  bool converged = false;
  int iterations = 0;
};

Mat start_vectors(const SingleExcitations& A, int n) {
  const Index dim = A.dim();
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
  return V;
}

// A residual divided by e - gap, for the next trial vector.
Vec preconditioned(Vec res, double e, const Vec& gap) {
  for (Index p = 0; p < res.size(); ++p) {
    double d = e - gap(p);
    if (std::fabs(d) < 1e-2) d = d < 0 ? -1e-2 : 1e-2;
    res(p) /= d;
  }
  return res;
}

// A x = e x: CIS and TDA.
Roots davidson(const SingleExcitations& A, int n, bool triplet) {
  const Index dim = A.dim();
  n = static_cast<int>(std::min<Index>(n, dim));
  Mat V = start_vectors(A, n);
  const Index start = V.cols();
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
      const Vec res = Ax.col(k) - r.e(k) * r.x.col(k);
      if (res.norm() < kResidual) continue;
      next.col(open++) = preconditioned(res, r.e(k), A.gap());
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

// The full equations, with X the excitations and Y the de-excitations:
//   (A + B)(X + Y) = e (X - Y),  (A - B)(X - Y) = e (X + Y)
// in one space of trial vectors for both combinations.
Roots davidson_full(const SingleExcitations& A, int n, bool triplet) {
  const Index dim = A.dim();
  n = static_cast<int>(std::min<Index>(n, dim));
  Mat V = start_vectors(A, n), P, M;  // P = (A + B) V, M = (A - B) V
  const Index largest = std::max<Index>(V.cols() + 8 * n, 24 * n);
  auto products = [&](const Mat& v, Mat& p, Mat& m) {
    Mat b;
    const Mat a = A.apply(v, triplet, &b);
    p = a + b;
    m = a - b;
  };
  auto unstable = [](int it) {
    Roots none;
    none.unstable = true;
    none.iterations = it;
    return none;
  };
  products(V, P, M);
  Roots r;
  for (int it = 1;; ++it) {
    r.iterations = it;
    const Mat hp = V.transpose() * P, hm = V.transpose() * M;
    const Mat Hp = 0.5 * (hp + hp.transpose()), Hm = 0.5 * (hm + hm.transpose());
    // A matrix that is not positive in this space is not in the whole one.
    const Eigen::SelfAdjointEigenSolver<Mat> em(Hm);
    if (em.eigenvalues()(0) <= 0) return unstable(it);
    const Mat root = em.operatorSqrt();
    const Mat T = root * Hp * root;
    const Eigen::SelfAdjointEigenSolver<Mat> es(0.5 * (T + T.transpose()));
    if (es.eigenvalues()(0) <= 0) return unstable(it);
    const Vec e = es.eigenvalues().cwiseSqrt();
    const Mat sum = root * es.eigenvectors() * e.cwiseSqrt().cwiseInverse().asDiagonal();  // X + Y
    const Mat diff = Hp * sum * e.cwiseInverse().asDiagonal();                             // X - Y
    r.e = e.head(n);
    const Mat VR = V * sum.leftCols(n), VL = V * diff.leftCols(n);
    r.x = 0.5 * (VR + VL);
    r.y = 0.5 * (VR - VL);
    const Mat PR = P * sum.leftCols(n), ML = M * diff.leftCols(n);
    Mat next(dim, 2 * n);
    int open = 0;
    for (int k = 0; k < n; ++k) {
      const Vec s = PR.col(k) - r.e(k) * VL.col(k), d = ML.col(k) - r.e(k) * VR.col(k);
      if (std::max(s.norm(), d.norm()) < kResidual) continue;
      next.col(open++) = preconditioned(0.5 * (s + d), r.e(k), A.gap());
      next.col(open++) = preconditioned(0.5 * (s - d), -r.e(k), A.gap());
    }
    if (open == 0) { r.converged = true; return r; }
    if (it >= kMaxIterations) return r;
    if (V.cols() + open > largest) {  // go on from the best vectors so far
      const Index keep = std::min<Index>(V.cols(), 3 * n);
      Mat both(V.cols(), 2 * keep);
      both << sum.leftCols(keep), diff.leftCols(keep);
      const Mat z = orthonormal_to(Mat(), both);
      V = (V * z).eval();
      P = (P * z).eval();
      M = (M * z).eval();
    }
    const Mat add = orthonormal_to(V, next.leftCols(open));
    if (add.cols() == 0) return r;
    Mat p, m;
    products(add, p, m);
    const Index old = V.cols();
    for (Mat* a : {&V, &P, &M}) a->conservativeResize(dim, old + add.cols());
    V.rightCols(add.cols()) = add;
    P.rightCols(add.cols()) = p;
    M.rightCols(add.cols()) = m;
  }
}

// <S^2> of the state sum X_a |i -> a, alpha> + sum X_b |i -> a, beta>.  S: overlap
// of the alpha orbitals with the beta ones, occupied before empty.
double spin_squared(const Mat& Xa, const Mat& Xb, const Mat& S) {
  const Index na = Xa.cols(), nb = Xb.cols(), va = Xa.rows(), vb = Xb.rows();
  const Mat oo = S.topLeftCorner(na, nb), vo = S.bottomLeftCorner(va, nb), ov = S.topRightCorner(na, vb),
            vv = S.bottomRightCorner(va, vb);
  const double sz = 0.5 * static_cast<double>(na - nb);
  double pairs = oo.squaredNorm();
  pairs += (Xa.transpose() * vo).squaredNorm() - (Xa * oo).squaredNorm();
  pairs += (ov * Xb).squaredNorm() - (Xb * oo.transpose()).squaredNorm();
  pairs += 2 * (Xa * oo).cwiseProduct(vv * Xb).sum();
  return sz * (sz + 1) + static_cast<double>(nb) - pairs;
}

}  // namespace

std::string excited_states_refusal(const ScfOptions& opt) {
  if (opt.reference == Reference::RestrictedOpen)
    return "an open shell needs the unrestricted method here; write u in front of it, as in method u" + opt.method;
  if (!xc_kernel_supported(functional_by_name(opt.method)))
    return "method " + opt.method + " has no response kernel here; use hf, b3lyp or cam-b3lyp";
  if (opt.ivo) return "improved virtual orbitals (ivo) replace the orbitals they start from; turn ivo off";
  if (opt.solvent_eps > 0) return "the solvent's response to an excitation is not implemented; remove the solvent";
  return "";
}

ExcitedOutput excited_states(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult& r, int n,
                             ExcitedSpin spin, bool full) {
  Timed tm("Excited states (whole)");
  ExcitedOutput out;
  const bool hf = functional_by_name(opt.method).is_hf();
  out.method = full ? (hf ? "TDHF" : "TDDFT") : (hf ? "CIS" : "TDA");
  const SingleExcitations A(basis, mol, opt, r);
  if (n < 1 || A.dim() < 1) return out;
  const int ns = A.channels();
  out.unrestricted = ns == 2;
  const OneElectron one = one_electron(basis);
  Mat S;
  if (ns == 2 && !full) S = r.C_a.transpose() * one.S * r.C_b;
  Mat dip[2][3];
  for (int s = 0; s < ns; ++s) {
    const Mat& C = s ? r.C_b : r.C_a;
    const int no = A.occupied(s);
    for (int c = 0; c < 3; ++c) dip[s][c] = C.rightCols(C.cols() - no).transpose() * one.dip[c] * C.leftCols(no);
  }
  for (const bool triplet : {false, true}) {
    if (ns == 2 ? triplet : spin == (triplet ? ExcitedSpin::Singlet : ExcitedSpin::Triplet)) continue;
    const Roots roots = full ? davidson_full(A, n, triplet) : davidson(A, n, triplet);
    (triplet ? out.unstable_triplet : out.unstable) = roots.unstable;
    out.converged = out.converged && (roots.converged || roots.unstable);
    out.iterations = std::max(out.iterations, roots.iterations);
    for (Index k = 0; k < roots.e.size(); ++k) {
      ExcitedState s;
      s.triplet = triplet;
      s.energy = roots.e(k);
      Vec x = roots.x.col(k), y;
      if (full) y = roots.y.col(k);
      Index p = 0;
      x.cwiseAbs().maxCoeff(&p);
      if (x(p) < 0) { x = -x; y = -y; }  // the sign is free: the largest is positive
      for (int c = 0; c < ns; ++c) {
        s.X[c] = A.channel(x, c);
        if (full) s.Y[c] = A.channel(y, c);
        for (Index i = 0; i < s.X[c].cols(); ++i)
          for (Index a = 0; a < s.X[c].rows(); ++a) {
            const double q = s.X[c](a, i), w = q * q - (full ? s.Y[c](a, i) * s.Y[c](a, i) : 0);
            if (w >= kPairWeight)
              s.pairs.push_back({static_cast<int>(i), A.occupied(c) + static_cast<int>(a), std::copysign(std::sqrt(w), q), c});
          }
      }
      std::stable_sort(s.pairs.begin(), s.pairs.end(), [](const ExcitedPair& p, const ExcitedPair& q) {
        return std::fabs(p.coefficient) > std::fabs(q.coefficient);
      });
      if (S.size()) s.s2 = spin_squared(s.X[0], s.X[1], S);
      if (!triplet) {
        double d2 = 0;
        for (int c = 0; c < 3; ++c) {
          for (int t = 0; t < ns; ++t) {
            s.dipole[c] += s.X[t].cwiseProduct(dip[t][c]).sum();
            if (full) s.dipole[c] += s.Y[t].cwiseProduct(dip[t][c]).sum();
          }
          if (ns == 1) s.dipole[c] *= std::sqrt(2.0);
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
