#include "scf.hpp"
#include "align.hpp"
#include "atom.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <iostream>
#include <map>
#include <memory>
#include "integrals.hpp"
#include "timing.hpp"
#include "d3.hpp"
#include "df.hpp"
#include "solvent.hpp"
#include "vibration.hpp"

namespace qm {

namespace {

// ADIIS (Hu and Yang, J. Chem. Phys. 132, 054109 (2010)): the mixture of the
// densities kept, weights not negative, with the lowest energy to second order.
// Far from convergence, where Pulay's error vectors say little about the energy.
class Adiis {
 public:
  void push(const Mat& f, const Mat& d) {
    F_.push_back(f);
    D_.push_back(d);
    if (F_.size() > 8) { F_.erase(F_.begin()); D_.erase(D_.begin()); }
  }
  // The mixed Fock matrix, with the orbitals of the mixed density lowered by
  // `shift`: a full step to new orbitals often overshoots.
  Mat mixture(const Mat& S, double shift) const {
    const int n = static_cast<int>(F_.size());
    Vec b(n);
    Mat A(n, n);
    for (int i = 0; i < n; ++i) {
      const Mat d = D_[i] - D_.back();
      b(i) = 2 * d.cwiseProduct(F_.back()).sum();
      for (int j = 0; j < n; ++j) A(i, j) = d.cwiseProduct(F_[j] - F_.back()).sum();
    }
    A = (0.5 * (A + A.transpose())).eval();
    // Pairs of weights exchange until none gains: 8 of them at most.
    Vec c = Vec::Zero(n), best;
    double low = INFINITY;
    for (int start = 0; start < n; ++start) {
      c.setZero();
      c(start) = 1;
      for (int round = 0; round < 200; ++round) {
        double gain = 0;
        for (int i = 0; i < n; ++i)
          for (int j = 0; j < i; ++j) {
            // c_i + t, c_j - t
            const Vec Ac = A * c;
            const double g = b(i) - b(j) + 2 * (Ac(i) - Ac(j)), h = A(i, i) + A(j, j) - 2 * A(i, j);
            double t = h > 0 ? -g / (2 * h) : (g + h * (c(j) - c(i)) > 0 ? -c(i) : c(j));
            t = std::max(-c(i), std::min(c(j), t));
            const double df = t * (g + h * t);
            if (df < -1e-12) { c(i) += t; c(j) -= t; gain -= df; }
          }
        if (gain < 1e-10) break;
      }
      const double f = b.dot(c) + c.dot(A * c);
      if (f < low) { low = f; best = c; }
    }
    Mat f = Mat::Zero(F_[0].rows(), F_[0].cols()), d = f;
    for (int i = 0; i < n; ++i) { f += best(i) * F_[i]; d += best(i) * D_[i]; }
    const Eigen::Index m = S.rows();
    for (Eigen::Index c = 0; c < f.cols(); c += m) f.middleCols(c, m) -= shift * S * d.middleCols(c, m) * S;
    return f;
  }
 private:
  std::vector<Mat> F_, D_;
};

// Pulay DIIS on a stack of matrices.
class Diis {
 public:
  explicit Diis(int max = 8) : max_(max) {}
  void push(const Mat& f, const Mat& e) {
    F_.push_back(f);
    E_.push_back(e);
    if (static_cast<int>(F_.size()) > max_) { F_.erase(F_.begin()); E_.erase(E_.begin()); }
  }
  Mat extrapolate() const {
    const int n = static_cast<int>(F_.size());
    if (n < 2) return F_.back();
    Mat B = Mat::Zero(n + 1, n + 1);
    for (int i = 0; i < n; ++i)
      for (int j = 0; j <= i; ++j) B(i, j) = B(j, i) = (E_[i].array() * E_[j].array()).sum();
    for (int i = 0; i < n; ++i) B(i, n) = B(n, i) = -1;
    Vec rhs = Vec::Zero(n + 1);
    rhs(n) = -1;
    // scale for conditioning
    double s = B.topLeftCorner(n, n).diagonal().maxCoeff();
    if (s > 0) B.topLeftCorner(n, n) /= s;
    Vec c = B.colPivHouseholderQr().solve(rhs);
    Mat f = Mat::Zero(F_[0].rows(), F_[0].cols());
    for (int i = 0; i < n; ++i) f += c(i) * F_[i];
    return f;
  }
  // What all the matrices kept have in common has changed by dF, their errors
  // by about dE.
  void shift(const Mat& dF, const Mat& dE) {
    for (Mat& f : F_) f += dF;
    for (Mat& e : E_) e += dE;
  }
  void reset() { F_.clear(); E_.clear(); }
  bool empty() const { return F_.empty(); }
 private:
  int max_;
  std::vector<Mat> F_, E_;
};

Mat inv_sqrt(const Mat& S) {
  Eigen::SelfAdjointEigenSolver<Mat> es(S);
  if (es.eigenvalues()(0) < 1e-8)
    throw Error("overlap matrix is (nearly) singular: smallest eigenvalue " + std::to_string(es.eigenvalues()(0)));
  Vec d = es.eigenvalues().array().rsqrt();
  return es.eigenvectors() * d.asDiagonal() * es.eigenvectors().transpose();
}

void diagonalize(const Mat& F, const Mat& X, Vec& eps, Mat& C) {
  Timed tm("diagonalisation");
  Eigen::SelfAdjointEigenSolver<Mat> es(X.transpose() * F * X);
  eps = es.eigenvalues();
  C = X * es.eigenvectors();
}

Mat density(const Mat& C, int nocc) { return C.leftCols(nocc) * C.leftCols(nocc).transpose(); }

// Restricted open shell: reorder (C, eps) so that columns [0, nb) are the
// orbitals that overlap most with the previous doubly occupied space Dc and
// [nb, na) those that overlap most with the previous singly occupied space Do
// (maximum overlap method).  In an unevenly filled degenerate shell (O 2p4,
// Ti 3d2) the eigenvalues of the doubly and singly occupied members cross
// from cycle to cycle, and an aufbau pick swaps them and never converges.
void mom_reorder(const Mat& S, const Mat& Dc, const Mat& Do, int na, int nb, Mat& C, Vec& eps) {
  const int n = static_cast<int>(C.cols());
  const Mat SC = S * C;
  std::vector<int> pick;
  std::vector<bool> used(n, false);
  auto take = [&](const Mat& D, int count) {
    const Vec p = (SC.transpose() * D * SC).diagonal();
    std::vector<int> idx;
    for (int k = 0; k < n; ++k)
      if (!used[k]) idx.push_back(k);
    std::partial_sort(idx.begin(), idx.begin() + count, idx.end(), [&](int a, int b) { return p(a) > p(b); });
    std::sort(idx.begin(), idx.begin() + count);
    for (int i = 0; i < count; ++i) { used[idx[i]] = true; pick.push_back(idx[i]); }
  };
  take(Dc, nb);
  take(Do, na - nb);
  for (int k = 0; k < n; ++k)
    if (!used[k]) pick.push_back(k);
  Mat C2(C.rows(), n);
  Vec e2(n);
  for (int k = 0; k < n; ++k) { C2.col(k) = C.col(pick[k]); e2(k) = eps(pick[k]); }
  C = C2;
  eps = e2;
}

// Electrons that moved out of the previous doubly / singly occupied spaces.
double occupied_change(const Mat& S, const Mat& Dprev, const Mat& Dnew, int nocc) {
  return nocc - (Dprev * S * Dnew * S).trace();
}

// How far an orbital of a higher class (singly occupied, virtual) lies below
// one of a lower class (doubly, singly occupied); <= 0 for an aufbau order.
double aufbau_violation(const Vec& eps, int na, int nb) {
  const int n = static_cast<int>(eps.size());
  double v = -1e300;
  if (nb > 0 && na > nb) v = std::max(v, eps.head(nb).maxCoeff() - eps.segment(nb, na - nb).minCoeff());
  if (na > 0 && n > na) v = std::max(v, eps.head(na).maxCoeff() - eps.tail(n - na).minCoeff());
  return v;
}

// A second start has found another solution when it ends lower by this much
// (hartree); an equivalent orientation of a degenerate shell differs by less on
// the integration grid.
constexpr double kLowerState = 5e-5;
constexpr int kSecondStartCycles = 100;  // those that find something mostly need 10 to 60

// Spin-averaged fractional-occupation atomic HF density for the initial guess.
Mat atomic_density(int Z, BasisLibrary& lib, const std::string& name, bool sph) {
  Timed tm("atomic guess");
  Molecule am;
  Atom a;
  a.Z = Z;
  am.atoms.push_back(a);
  Basis b(am, lib, name, sph ? 1 : 0);
  OneElectron oe = one_electron(b);
  EriStore eri(b);
  const int n = b.nbf();
  Mat X = inv_sqrt(oe.S), H = oe.T + oe.V, D;
  Vec eps;
  Mat C;
  diagonalize(H, X, eps, C);
  auto occupy = [&](const Vec& e, const Mat& Cm) {
    Vec occ = Vec::Zero(n);
    double left = b.molecule().atoms[0].nuclear_charge();
    int i = 0;
    while (i < n && left > 1e-12) {
      int j = i;
      while (j + 1 < n && std::fabs(e(j + 1) - e(i)) < 1e-3) ++j;
      double cap = 2.0 * (j - i + 1), put = std::min(cap, left);
      for (int k = i; k <= j; ++k) occ(k) = put / (j - i + 1);
      left -= put;
      i = j + 1;
    }
    Mat Dm = Mat::Zero(n, n);
    for (int k = 0; k < n; ++k)
      if (occ(k) > 0) Dm += occ(k) * Cm.col(k) * Cm.col(k).transpose();
    return Dm;
  };
  D = occupy(eps, C);
  Diis diis;
  double eold = 0;
  for (int it = 0; it < 100; ++it) {
    std::vector<Mat> J, K;
    eri.jk({D}, J, K, true);
    Mat F = H + J[0] - 0.5 * K[0];
    double e = 0.5 * (D.array() * (H + F).array()).sum();
    Mat err = X.transpose() * (F * D * oe.S - oe.S * D * F) * X;
    diis.push(F, err);
    diagonalize(diis.extrapolate(), X, eps, C);
    D = occupy(eps, C);
    if (it > 2 && std::fabs(e - eold) < 1e-8 && err.cwiseAbs().maxCoeff() < 1e-5) break;
    eold = e;
  }
  return D;
}

// Adds the long-range exchange of a range-separated functional to the Fock
// matrices; returns its energy.
double add_long_range_exchange(const FunctionalSpec& fs, const EriStore& eri, bool closed, const Mat& Da, const Mat& Db,
                               Mat& Fa, Mat& Fb) {
  std::vector<Mat> D{Da}, J, K;
  if (!closed) D.push_back(Db);
  eri.jk(D, J, K, true);
  const Mat &Ka = K.front(), &Kb = K.back();
  Fa -= fs.lr * Ka;
  Fb -= fs.lr * Kb;
  return -0.5 * fs.lr * ((Da.array() * Ka.array()).sum() + (Db.array() * Kb.array()).sum());
}

}  // namespace

void energy_components(Basis& basis, const ScfOptions& opt, ScfResult& r) {
  const FunctionalSpec fs = functional_by_name(opt.method);
  const bool closed = r.reference != Reference::Unrestricted && r.nalpha == r.nbeta;
  if (!fs.is_hf()) {
    const Molecule& mol = basis.molecule();
    XcIntegrator xc(basis, fs, make_grid(mol, opt.grid_radial, opt.grid_angular, opt.grid_prune));
    const XcEnergyParts p = xc.energy_parts(r.D_a, r.D_b, closed);
    r.xc_split = p.split;
    r.e_x_dft = p.x;
    r.e_c_dft = p.c;
  }
  if (fs.exx != 0 && !fs.range_separated()) {
    // HF and global hybrids already have it: the SCF's exchange over its weight.
    r.e_exchange_exact = r.e_exchange_hf / fs.exx;
  } else {
    std::shared_ptr<const TwoElectron> eri;
    if (r.fit) eri = r.fit;
    else eri = std::make_shared<const EriStore>(basis);
    std::vector<Mat> J, K;
    eri->jk({r.D_a, r.D_b}, J, K, true);
    r.e_exchange_exact = -0.5 * ((r.D_a.array() * K[0].array()).sum() + (r.D_b.array() * K[1].array()).sum());
  }
  r.have_components = true;
}

std::shared_ptr<const EriStore> long_range_store(Basis& basis, const FunctionalSpec& fs) {
  constexpr double kMaxBytes = 12e9;  // of both stores
  const double need = 2 * EriStore::bytes_needed(basis.nbf());
  if (need > kMaxBytes)
    throw Error("a range-separated functional keeps two sets of two-electron integrals, here " + std::to_string(need / 1e9) + " GB for " +
                std::to_string(basis.nbf()) + " basis functions; molecule too large for the in-core engine");
  return std::make_shared<const EriStore>(basis, kMaxBytes, fs.omega);
}

namespace {

// What every SCF of one geometry shares: a second start needs none of it again.
struct Shared {
  std::unique_ptr<OneElectron> oe;
  std::shared_ptr<const TwoElectron> store;
  std::shared_ptr<const EriStore> long_range;  // erf(omega r)/r, of a range-separated functional
  Mat X;
  std::unique_ptr<XcIntegrator> xc;
  std::unique_ptr<CpcmField> pcm;
};

bool usable_guess(const ScfResult* g, int n, int na, int nb) {
  return g && g->converged && g->C_a.rows() == n && g->C_a.cols() == n && g->nalpha == na && g->nbeta == nb;
}

// An occupied and an empty orbital that a second start turns into each other.
struct Pair { int occ = -1, empty = -1; bool alpha = true, beta = true; double gap = INFINITY; };

// The pairs with the smallest gap.  Restricted open shells keep the beta space
// inside the alpha one: the open shell turns with the empty orbitals (alpha)
// or with the doubly occupied ones (beta), or the latter two with each other.
std::vector<Pair> frontier_pairs(const ScfResult& R) {
  const int n = static_cast<int>(R.C_a.cols()), na = R.nalpha, nb = R.nbeta;
  auto pair = [](const Vec& e, int o0, int o1, int v0, int v1, bool alpha, bool beta) {
    Pair p;
    p.alpha = alpha;
    p.beta = beta;
    if (o0 >= o1 || v0 >= v1) return p;
    int o = 0, v = 0;
    const double eo = e.segment(o0, o1 - o0).maxCoeff(&o), ev = e.segment(v0, v1 - v0).minCoeff(&v);
    p.occ = o0 + o;
    p.empty = v0 + v;
    // Negative only in a restricted open shell, where an unevenly filled shell
    // (O 2p4) is out of order in its best solution too.
    if (ev - eo > -1e-3) p.gap = ev - eo;
    return p;
  };
  if (R.reference == Reference::RestrictedOpen) {
    const Vec ea = (R.C_a.transpose() * R.F_a * R.C_a).diagonal(), eb = (R.C_a.transpose() * R.F_b * R.C_a).diagonal();
    return {pair(ea, nb, na, na, n, true, false), pair(eb, 0, nb, nb, na, false, true),
            pair(0.5 * (ea + eb), 0, nb, na, n, true, true)};
  }
  // An unrestricted singlet without spin polarisation stays that way; guess_mix
  // is how a polarised one is asked for.
  if (R.reference == Reference::Restricted || (na == nb && (R.D_a - R.D_b).cwiseAbs().maxCoeff() < 1e-4))
    return {pair(R.eps_a, 0, na, na, n, true, true)};
  return {pair(R.eps_a, 0, na, na, n, true, false), pair(R.eps_b, 0, nb, nb, n, false, true)};
}

// R with the pair turned by 45 degrees, as the start of another SCF.
ScfResult turned(const ScfResult& R, const Pair& p) {
  ScfResult g = R;
  auto turn = [&](Mat& C) {
    const Vec o = C.col(p.occ), v = C.col(p.empty);
    C.col(p.occ) = std::sqrt(0.5) * (o + v);
    C.col(p.empty) = std::sqrt(0.5) * (v - o);
  };
  if (R.reference == Reference::Unrestricted) {
    if (p.alpha) turn(g.C_a);
    if (p.alpha && p.beta) g.C_b = g.C_a;  // the two sets may differ in sign
    else if (p.beta) turn(g.C_b);
  } else turn(g.C_a);
  return g;
}

// settled: the energy of the solution a second start began from.  Such a run
// ends unconverged as soon as it is seen to come back to it or to a higher one.
// atom: a free atom starts from these densities, keeps the labels of its
// orbitals and fills those with the largest overlap.
struct FreeAtom { const AtomFrame* frame; Mat Da, Db; };
ScfResult solve_scf(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult* guess, Shared& sh,
                    const double* settled = nullptr, const FreeAtom* atom = nullptr, bool downhill = false);

// Free atoms (docs/qm/README.md): every occupation of the valence shell is
// started, and the solutions that stay near the lowest are converged.  Returns
// an unconverged result when this way is not open.
ScfResult solve_atom(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult* guess, Shared& sh) {
  ScfResult none;
  if (mol.atoms.size() != 1 || mol.atoms[0].ghost() || opt.guess_mix) return none;
  // The configurations tried are 1s to 4p, counted from the electrons.
  if (!basis.ecps().empty()) return none;
  // For tests: "off" is the ordinary SCF, "all" converges every start.
  const char* env = std::getenv("ECCE_QM_ATOM_STATES");
  const std::string mode = env ? env : "";
  if (mode == "off") return none;
  for (double f : opt.field)
    if (f != 0) return none;
  const int na = mol.nalpha(), nb = mol.nbeta();
  const int n = basis.nbf();
  if (n < na || na < 1) return none;
  const Reference ref = opt.reference == Reference::RestrictedOpen && na == nb ? Reference::Restricted : opt.reference;
  if (ref == Reference::Restricted && na != nb) return none;  // solve_scf has the message

  ScfOptions o = opt;
  // The thinned grid has 50 points where a 3d shell has its maximum: its energy
  // then depends on which way the shell points, by 1e-4 Eh in titanium.
  o.grid_prune = false;
  if (usable_guess(guess, n, na, nb)) {
    for (const AtomFrame& frame : {parity_frame(basis), trigonal_frame(basis)}) {
      if (label_mixing(frame, guess->D_a) > 1e-6 || label_mixing(frame, guess->D_b) > 1e-6) continue;
      const FreeAtom start{&frame, guess->D_a, guess->D_b};
      return solve_scf(basis, mol, o, nullptr, sh, nullptr, &start);
    }
    return none;
  }

  sh.oe.reset(new OneElectron(one_electron(basis)));
  sh.X = inv_sqrt(sh.oe->S);
  if (opt.fit) sh.store = std::make_shared<const DfStore>(basis);
  else sh.store = std::make_shared<const EriStore>(basis);
  const AtomShells shells = atom_shells(basis, *sh.store, sh.oe->T + sh.oe->V, sh.oe->S, sh.X, na + nb);
  const AtomFrame trigonal = open_4s3d(na) || open_4s3d(nb) ? trigonal_frame(basis) : AtomFrame();
  struct Try { FreeAtom start; double energy; ScfResult r; };
  std::vector<Try> tries;
  for (AtomStart& s : atom_starts(shells, ref, na, nb)) tries.push_back({{&shells.frame, std::move(s.D_a), std::move(s.D_b)}, 0, {}});
  if (tries.empty()) return none;
  const size_t started = tries.size();

  auto lowest = [&](double window, size_t most) {
    std::stable_sort(tries.begin(), tries.end(), [](const Try& a, const Try& b) { return a.energy < b.energy; });
    size_t k = 0;
    while (k < tries.size() && k < most && tries[k].energy <= tries[0].energy + window) ++k;
    tries.resize(k);
  };
  if (tries.size() > 1 && mode != "all") {
    // A smaller grid sorts them out: a few cycles for all, then near convergence.
    Shared rough;
    rough.oe.reset(new OneElectron(*sh.oe));
    rough.X = sh.X;
    rough.store = sh.store;
    rough.long_range = sh.long_range;
    ScfOptions q = o;
    q.on_cycle = nullptr;
    q.verbose = false;
    q.grid_radial = std::min(o.grid_radial, 60);
    q.grid_angular = std::min(o.grid_angular, 194);
    q.conv_energy = std::max(o.conv_energy, 1e-7);
    q.conv_grad = std::max(o.conv_grad, 1e-4);
    auto pass = [&](int cycles) {
      q.max_iter = cycles;
      for (Try& t : tries) {
        t.r = solve_scf(basis, mol, q, nullptr, rough, nullptr, &t.start);
        t.energy = t.r.energy;
        t.start.Da = t.r.D_a;
        t.start.Db = t.r.D_b;
      }
    };
    pass(6);
    lowest(0.03, 12);
    pass(40);
    // 4s and 3d orbitals of one symmetry may mix, which no start above holds; the
    // lowest solution can be such a one (Ni with PBE, by 10 mEh), with fixed
    // parity or with a threefold axis (Co, Ti), and also come from an occupation
    // that is not the best of the pure ones.
    lowest(0.02, 12);
    const AtomFrame* frame = &shells.frame;
    const FunctionalSpec fs = functional_by_name(o.method);
    const Mat H = sh.oe->T + sh.oe->V;
    const AtomFock fock = [&](const Mat& Da, const Mat& Db, Mat& Fa, Mat& Fb) {
      std::vector<Mat> J, K;
      sh.store->jk({Da, Db}, J, K, fs.exx != 0);
      const Mat Dt = Da + Db, Jt = J[0] + J[1];
      double E = (Dt.array() * (H + 0.5 * Jt).array()).sum();
      Fa = Fb = H + Jt;
      if (fs.exx != 0) {
        Fa -= fs.exx * K[0];
        Fb -= fs.exx * K[1];
        E -= 0.5 * fs.exx * ((Da.array() * K[0].array()).sum() + (Db.array() * K[1].array()).sum());
      }
      if (sh.long_range) E += add_long_range_exchange(fs, *sh.long_range, false, Da, Db, Fa, Fb);
      if (rough.xc) {
        Mat Va, Vb;
        E += rough.xc->compute(Da, Db, false, Va, Vb);
        Fa += Va;
        Fb += Vb;
      }
      if (rough.pcm) {
        const Vec V = rough.pcm->potential(Dt), q = rough.pcm->cavity().charges(V);
        const Mat Fs = rough.pcm->fock(q);
        E += 0.5 * q.dot(V);
        Fa += Fs;
        Fb += Fs;
      }
      keep_labels(*frame, Fa);
      keep_labels(*frame, Fb);
      return E;
    };
    auto downhill = [&](int steps) {
      for (Try& t : tries) {
        frame = t.start.frame;
        AtomStart at{std::move(t.start.Da), std::move(t.start.Db)};
        t.energy = descend(*frame, sh.oe->S, sh.X, ref, na, nb, fock, steps, 1e-4, at);
        t.start.Da = std::move(at.D_a);
        t.start.Db = std::move(at.D_b);
      }
    };
    std::vector<Try> kept = std::move(tries);
    tries.clear();
    for (const Try& t : kept)
      for (AtomStart& s : mixed_valence(shells.frame, t.r)) tries.push_back({{&shells.frame, std::move(s.D_a), std::move(s.D_b)}, 0, {}});
    for (AtomStart& s : trigonal_starts(shells, sh.oe->S, ref, na, nb)) tries.push_back({{&trigonal, std::move(s.D_a), std::move(s.D_b)}, 0, {}});
    if (!tries.empty()) {
      downhill(8);
      lowest(0.03, 16);
      downhill(80);
    }
    for (Try& t : tries) kept.push_back(std::move(t));
    tries = std::move(kept);
    lowest(2e-3, tries.size());
    // One of each energy is enough for the full grid.
    for (size_t i = 1; i < tries.size();)
      if (i >= 4 || tries[i].energy - tries[i - 1].energy < 1e-6) tries.erase(tries.begin() + i);
      else ++i;
  }

  ScfResult R;
  ScfCycle last, kept;
  int before = 0;
  if (opt.on_cycle) o.on_cycle = [&](const ScfCycle& c) { last = c; last.cycle += before; opt.on_cycle(last); };
  for (const Try& t : tries) {
    ScfResult r = solve_scf(basis, mol, o, nullptr, sh, nullptr, &t.start);
    before += r.iterations;
    if (opt.verbose)
      std::cerr << "atom, " << atom_configuration(shells, r.S, r.D_a + r.D_b) << ": E = " << std::to_string(r.energy)
                << (r.converged ? "\n" : ", not converged\n");
    if (r.converged && (!R.converged || r.energy < R.energy)) { R = std::move(r); kept = last; }
  }
  if (!R.converged) return none;
  R.iterations = before;
  R.atom_configuration = atom_configuration(shells, R.S, R.D_a + R.D_b);
  R.atom_starts = static_cast<int>(started);
  if (opt.on_cycle && tries.size() > 1) {  // the monitor reads the last line
    kept.cycle = before;
    opt.on_cycle(kept);
  }
  return R;
}

}  // namespace

double small_gap_limit(const std::string& method) {
  const FunctionalSpec f = functional_by_name(method);
  return f.is_hf() ? 0.40 : 0.05 + 0.3 * (f.exx + f.lr);  // the long-range fraction opens the gap
}

namespace {

// The largest element of the spin density, from the occupied orbitals.
double polarisation(const ScfResult& R) {
  return (density(R.C_a, R.nalpha) - density(R.C_b, R.nbeta)).cwiseAbs().maxCoeff();
}
constexpr double kPolarised = 1e-4;

// Energy and spin Fock matrices of the densities Da, Db, in double precision
// on the full grid: what the stability check differentiates.
double fock_of(Shared& sh, const ScfOptions& opt, const FunctionalSpec& fs, bool closed, const Mat& Da, const Mat& Db, Mat& Fa,
               Mat& Fb) {
  const OneElectron& oe = *sh.oe;
  Mat H = oe.T + oe.V;
  for (int c = 0; c < 3; ++c)
    if (opt.field[c] != 0.0) H += opt.field[c] * oe.dip[c];
  const bool want_k = fs.exx != 0.0;
  std::vector<Mat> J, K;
  if (closed) {
    sh.store->jk({Da}, J, K, want_k);
    J.push_back(J[0]);
    if (want_k) K.push_back(K[0]);
  } else sh.store->jk({Da, Db}, J, K, want_k);
  const Mat Jt = J[0] + J[1], Dt = Da + Db;
  Fa = H + Jt;
  Fb = Fa;
  double E = (Dt.array() * H.array()).sum() + 0.5 * (Dt.array() * Jt.array()).sum();
  if (want_k) {
    Fa -= fs.exx * K[0];
    Fb -= fs.exx * K[1];
    E -= 0.5 * fs.exx * ((Da.array() * K[0].array()).sum() + (Db.array() * K[1].array()).sum());
  }
  if (sh.long_range) E += add_long_range_exchange(fs, *sh.long_range, closed, Da, Db, Fa, Fb);
  if (sh.xc) {
    Mat Va, Vb;
    E += sh.xc->compute(Da, Db, closed, Va, Vb);
    Fa += Va;
    Fb += Vb;
  }
  if (sh.pcm) {
    const Vec V = sh.pcm->potential(Dt);
    const Vec q = sh.pcm->cavity().charges(V);
    E += 0.5 * q.dot(V);
    const Mat Fs = sh.pcm->fock(q);
    Fa += Fs;
    Fb += Fs;
  }
  return E;
}

// Stability of a converged closed-shell or unrestricted solution against real
// rotations of its occupied and empty orbitals (within its reference): the
// lowest eigenvalue of the orbital Hessian, by Davidson steps on forward
// differences of the orbital gradient, each one Fock matrix.  A Ritz value is
// an upper bound of the lowest eigenvalue, so a negative one already proves a
// lower solution nearby; `start` is then a step downhill along its vector.
// ADIIS and its level shift can settle on such a saddle point (NiO, PdCl2).
struct Stability { double lowest = INFINITY; bool unstable = false; int fock_builds = 0; ScfResult start; };
Stability stability(const ScfOptions& opt, const ScfResult& R, Shared& sh) {
  Stability st;
  const FunctionalSpec fs = functional_by_name(opt.method);
  const bool closed = R.reference == Reference::Restricted;
  const int n = static_cast<int>(R.C_a.cols()), na = R.nalpha, nb = closed ? 0 : R.nbeta;
  const int la = (n - na) * na, lb = (n - nb) * nb, len = la + lb;
  if (len == 0) return st;  // all alpha filled still leaves beta rotations
  auto rotated = [&](const Mat& C, int nocc, const double* k, double t) {
    Mat K = Mat::Zero(n, n);
    for (int i = 0; i < nocc; ++i)
      for (int a = nocc; a < n; ++a) {
        K(a, i) = t * k[i * (n - nocc) + (a - nocc)];
        K(i, a) = -K(a, i);
      }
    Mat U = Mat::Identity(n, n) + K + 0.5 * K * K;
    Eigen::SelfAdjointEigenSolver<Mat> es(U.transpose() * U);  // orthonormal again
    U = U * es.eigenvectors() * es.eigenvalues().array().rsqrt().matrix().asDiagonal() * es.eigenvectors().transpose();
    return Mat(C * U);
  };
  // Energy and gradient (empty-occupied block of the Fock matrix in the
  // rotated orbitals) at x * t.
  auto at = [&](const Vec& x, double t, Vec* g) {
    const Mat Ca = rotated(R.C_a, na, x.data(), t), Cb = closed ? Ca : rotated(R.C_b, nb, x.data() + la, t);
    Mat Fa, Fb;
    const double E = fock_of(sh, opt, fs, closed, density(Ca, na), density(Cb, closed ? na : nb), Fa, Fb);
    ++st.fock_builds;
    if (g) {
      g->resize(len);
      Mat ga = Ca.rightCols(n - na).transpose() * Fa * Ca.leftCols(na);
      std::copy(ga.data(), ga.data() + la, g->data());
      if (lb) {
        Mat gb = Cb.rightCols(n - nb).transpose() * Fb * Cb.leftCols(nb);
        std::copy(gb.data(), gb.data() + lb, g->data() + la);
      }
    }
    return E;
  };
  Vec d(len);
  for (int i = 0; i < na; ++i)
    for (int a = na; a < n; ++a) d(i * (n - na) + a - na) = R.eps_a(a) - R.eps_a(i);
  for (int i = 0; i < nb; ++i)
    for (int a = nb; a < n; ++a) d(la + i * (n - nb) + a - nb) = R.eps_b(a) - R.eps_b(i);
  Vec g0;
  const double E0 = at(Vec::Zero(len), 0, &g0);
  constexpr double h = 1e-3, kNegative = -1e-3;
  constexpr int kStart = 3, kSteps = 8;
  std::vector<int> idx(len);
  for (int i = 0; i < len; ++i) idx[i] = i;
  const int k0 = std::min(kStart, len);
  std::partial_sort(idx.begin(), idx.begin() + k0, idx.end(), [&](int a, int b) { return d(a) < d(b); });
  Mat V(len, 0), W(len, 0);
  auto add = [&](Vec v) {
    for (int pass = 0; pass < 2; ++pass) v -= V * (V.transpose() * v);
    const double nv = v.norm();
    if (nv < 1e-6) return;
    v /= nv;
    Vec g;
    at(v, h, &g);
    V.conservativeResize(Eigen::NoChange, V.cols() + 1);
    W.conservativeResize(Eigen::NoChange, W.cols() + 1);
    V.col(V.cols() - 1) = v;
    W.col(W.cols() - 1) = (g - g0) / h;
  };
  for (int k = 0; k < k0; ++k) add(Vec::Unit(len, idx[k]));
  Vec x;
  for (int step = 0; V.cols() > 0; ++step) {
    Mat T = V.transpose() * W;
    T = (0.5 * (T + T.transpose())).eval();
    Eigen::SelfAdjointEigenSolver<Mat> es(T);
    const double lam = es.eigenvalues()(0);
    x = V * es.eigenvectors().col(0);
    const Vec r = W * es.eigenvectors().col(0) - lam * x;
    st.lowest = lam;
    if (opt.verbose) std::cerr << "stability step " << step << ": lowest " << lam << ", residual " << r.norm() << "\n";
    if (lam < kNegative) { st.unstable = true; break; }
    if (r.norm() < std::max(1e-3, 0.1 * lam) || step >= kSteps || V.cols() >= len) break;
    Vec c(len);
    for (int i = 0; i < len; ++i) {
      double den = d(i) - lam;
      if (std::fabs(den) < 1e-2) den = den < 0 ? -1e-2 : 1e-2;
      c(i) = r(i) / den;
    }
    const Eigen::Index before = V.cols();
    add(c);
    if (V.cols() == before) break;
  }
  if (!st.unstable) return st;
  // Downhill along x: the lowest of a few steps, each twice the last.
  double best = E0, tb = 0.1;
  for (double t = 0.1; t < 1.7; t *= 2) {
    const double E = at(x, t, nullptr);
    if (E < best) { best = E; tb = t; }
    else if (best < E0) break;
  }
  st.start = R;
  st.start.C_a = rotated(R.C_a, na, x.data(), tb);
  st.start.C_b = closed ? st.start.C_a : rotated(R.C_b, nb, x.data() + la, tb);
  if (opt.verbose) std::cerr << "stability: downhill by " << E0 - best << " Eh at step " << tb << "\n";
  return st;
}

// The SCF, with a second start where the gap is small.
ScfResult lowest_scf_from(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult* guess, Shared& sh) {
  ScfCycle last;
  int before = 0;  // cycles of the earlier starts
  ScfOptions o = opt;
  if (opt.on_cycle) o.on_cycle = [&](const ScfCycle& c) { last = c; last.cycle += before; opt.on_cycle(last); };
  ScfResult R = solve_atom(basis, mol, o, guess, sh);
  const bool atom = R.converged;
  if (!atom) {
    sh = Shared();
    R = solve_scf(basis, mol, o, guess, sh);
  }
  if (R.converged) {
    for (const Pair& p : frontier_pairs(R)) R.frontier_gap = std::min(R.frontier_gap, p.gap);
    const char* env = std::getenv("ECCE_QM_SECOND_START");
    const std::string mode = env ? env : "";
    const double limit = mode == "off" ? -INFINITY : mode == "all" ? 1e9 : small_gap_limit(opt.method);
    // Never from given orbitals: a path, a displaced geometry or read_orbitals
    // stays on the state it comes from.
    if (!atom && R.frontier_gap < limit && !usable_guess(guess, basis.nbf(), R.nalpha, R.nbeta)) {
      const double first_energy = R.energy, first_gap = R.frontier_gap;
      o.max_iter = std::min(o.max_iter, kSecondStartCycles);
      ScfCycle kept = last;
      before = R.iterations;
      // The lower solution is tried in turn: it may not be the lowest.
      bool lower = true;
      for (int round = 0; round < 3 && lower; ++round) {
        lower = false;
        const ScfResult from = R;
        for (const Pair& p : frontier_pairs(from)) {
          if (!(p.gap < limit)) continue;
          const ScfResult start = turned(from, p);
          ScfResult r = solve_scf(basis, mol, o, &start, sh, &from.energy);
          before += r.iterations;
          if (opt.verbose)
            std::cerr << "second start, gap " << p.gap << (p.alpha ? p.beta ? "" : " alpha" : " beta") << ": E = " << r.energy << ", "
                      << r.energy - from.energy << " after " << r.iterations << " cycles" << (r.converged ? "\n" : ", given up\n");
          if (r.converged && r.energy < R.energy - kLowerState) {
            R = std::move(r);
            kept = last;
            lower = true;
          }
        }
      }
      R.iterations = before;
      R.second_start = true;
      R.lower_by = first_energy - R.energy;  // exactly 0 when the first one was kept
      R.first_gap = first_gap;
      R.frontier_gap = INFINITY;
      for (const Pair& p : frontier_pairs(R)) R.frontier_gap = std::min(R.frontier_gap, p.gap);
      // The monitor reads the last progress line: it must be the kept solution's.
      if (opt.on_cycle) {
        kept.cycle = before;
        opt.on_cycle(kept);
        last = kept;
      }
    }
  }
  // Beyond Ar a converged solution is checked for stability and followed
  // downhill; lighter molecules have not needed it and keep their cost.
  bool heavy = false;
  for (const Atom& a : mol.atoms) heavy = heavy || a.basis_Z() > 18;
  const char* senv = std::getenv("ECCE_QM_STABILITY");
  const bool check = senv ? std::string(senv) != "off" : heavy;
  if (check && R.converged && !atom && R.reference != Reference::RestrictedOpen && !usable_guess(guess, basis.nbf(), R.nalpha, R.nbeta)) {
    int before_check = R.iterations;
    for (int round = 0; round < 3; ++round) {  // the last only checks
      Stability st = stability(opt, R, sh);
      R.stability_lowest = st.lowest;
      R.stability_builds += st.fock_builds;
      if (!st.unstable || round == 2) break;
      ScfOptions o = opt;
      o.max_iter = std::min(o.max_iter, kSecondStartCycles);
      ScfCycle restart_last;
      bool restart_seen = false;
      if (opt.on_cycle)
        o.on_cycle = [&](const ScfCycle& c) {
          restart_last = c;
          restart_last.cycle += before_check;
          restart_seen = true;
          opt.on_cycle(restart_last);
        };
      ScfResult r = solve_scf(basis, mol, o, &st.start, sh, &R.energy, nullptr, true);
      before_check += r.iterations;
      if (opt.verbose)
        std::cerr << "stability start: E = " << r.energy << ", " << r.energy - R.energy << " after " << r.iterations << " cycles"
                  << (r.converged ? "\n" : ", given up\n") << std::flush;
      if (!(r.converged && r.energy < R.energy - kLowerState)) {
        if (opt.on_cycle && restart_seen) {  // the monitor reads the last line: the kept one's
          ScfCycle l = last;
          l.cycle = before_check;
          opt.on_cycle(l);
        }
        break;
      }
      last = restart_last;
      r.stability_lower_by = R.stability_lower_by + R.energy - r.energy;
      r.second_start = R.second_start;
      r.first_gap = R.first_gap;
      r.lower_by = R.lower_by;
      r.stability_builds = R.stability_builds;
      R = std::move(r);
      R.frontier_gap = INFINITY;
      for (const Pair& p : frontier_pairs(R)) R.frontier_gap = std::min(R.frontier_gap, p.gap);
    }
    R.iterations = before_check;
  }
  return R;
}

// Beyond Ar the ADIIS start can end on a higher state than Pulay's method
// alone: a minimum the second start had to leave far behind ([Ni(H2O)4]2+
// triplet HF, 0.36 Eh), a saddle point the stability check could not leave
// (FeO, [Fe(H2O)6]2+ B3LYP), or no solution at all (Cu(H2O)4 2+ HF).  Then the
// start without ADIIS is run too and the lower solution kept.
ScfResult lowest_scf(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult* guess, Shared& sh) {
  ScfCycle last;
  bool seen = false;
  ScfOptions o = opt;
  if (opt.on_cycle) o.on_cycle = [&](const ScfCycle& c) { last = c; seen = true; opt.on_cycle(c); };
  ScfResult R = lowest_scf_from(basis, mol, o, guess, sh);
  bool heavy = false;
  for (const Atom& a : mol.atoms) heavy = heavy || a.basis_Z() > 18;
  constexpr double kFarBelow = 1e-2, kNegative = -1e-3;
  const bool doubt = !R.converged || R.lower_by > kFarBelow || R.stability_lowest < kNegative;
  if (!opt.adiis_start || !heavy || mol.atoms.size() < 2 || !doubt || usable_guess(guess, basis.nbf(), R.nalpha, R.nbeta)) return R;
  const ScfCycle kept = last;
  const int before = R.iterations;
  ScfOptions p = opt;
  p.adiis_start = false;
  if (opt.on_cycle) p.on_cycle = [&](const ScfCycle& c) { ScfCycle l = c; l.cycle += before; opt.on_cycle(l); };
  ScfResult r = lowest_scf_from(basis, mol, p, guess, sh);
  if (opt.verbose)
    std::cerr << "start without ADIIS: E = " << r.energy << ", " << r.energy - R.energy << " after " << r.iterations << " cycles"
              << (r.converged ? "\n" : ", given up\n") << std::flush;
  if (r.converged && (!R.converged || r.energy < R.energy - kLowerState)) {
    r.iterations += before;
    return r;
  }
  R.iterations += r.iterations;
  // The monitor reads the last progress line: it must be the kept solution's.
  if (opt.on_cycle && seen) {
    ScfCycle l = kept;
    l.cycle = R.iterations;
    opt.on_cycle(l);
  }
  return R;
}

ScfResult broken_symmetry_scf(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult* guess, Shared& sh) {
  using Broken = ScfResult::Broken;
  const int n = basis.nbf(), na = mol.nalpha();
  const bool given = usable_guess(guess, n, na, na);
  if (given && polarisation(*guess) > kPolarised) {
    ScfResult R = solve_scf(basis, mol, opt, guess, sh);
    R.broken = polarisation(R) > kPolarised ? Broken::Given : Broken::Lost;
    return R;
  }
  ScfOptions o = opt;
  o.reference = Reference::Restricted;
  o.guess_mix = false;
  ScfCycle last, kept;
  int before = 0;
  if (opt.on_cycle) o.on_cycle = [&](const ScfCycle& c) { last = c; last.cycle += before; opt.on_cycle(last); };
  ScfResult R = lowest_scf(basis, mol, o, guess, sh);
  R.reference = Reference::Unrestricted;  // what was asked for; alpha and beta are alike
  if ((given && !opt.guess_mix_again) || na < 1 || na >= n) {
    R.broken = Broken::None;
    return R;
  }
  kept = last;
  before = R.iterations;
  if (mol.atoms.size() == 1) sh = Shared();  // solve_atom leaves its own there
  ScfResult start = R;
  const double t = std::sqrt(0.5);
  const Vec h = R.C_a.col(na - 1), l = R.C_a.col(na);
  start.C_a.col(na - 1) = t * (h + l);
  start.C_b.col(na - 1) = t * (h - l);
  start.converged = true;  // also from a closed-shell run that did not end
  o.reference = Reference::Unrestricted;
  const double closed = R.energy;
  const bool closed_ok = R.converged;
  ScfResult r = solve_scf(basis, mol, o, &start, sh, closed_ok ? &closed : nullptr);
  before += r.iterations;
  if (opt.verbose)
    std::cerr << "broken-symmetry start: E = " << std::to_string(r.energy) << ", closed shell " << std::to_string(closed) << " after " << r.iterations
              << " cycles" << (r.converged ? "\n" : ", given up\n");
  if (r.converged && polarisation(r) > kPolarised && (!closed_ok || r.energy < closed - kLowerState)) {
    R = std::move(r);
    R.broken = Broken::Kept;
    kept = last;
  } else R.broken = !r.converged && r.iterations >= o.max_iter ? Broken::NotConverged : Broken::None;
  if (closed_ok) {
    R.energy_closed = closed;
    R.broken_by = closed - R.energy;
  }
  R.iterations = before;
  R.frontier_gap = INFINITY;
  for (const Pair& p : frontier_pairs(R)) R.frontier_gap = std::min(R.frontier_gap, p.gap);
  if (opt.on_cycle) {  // the monitor reads the last line
    kept.cycle = before;
    opt.on_cycle(kept);
  }
  return R;
}

}  // namespace

ScfResult run_scf(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult* guess) {
  Timed tm("SCF (whole)");
  Shared sh;
  const bool singlet = opt.reference == Reference::Unrestricted && mol.nalpha() == mol.nbeta();
  ScfOptions o = opt;
  o.guess_mix = opt.guess_mix && singlet;
  ScfResult R = o.guess_mix ? broken_symmetry_scf(basis, mol, o, guess, sh) : lowest_scf(basis, mol, o, guess, sh);
  if (opt.guess_mix && !singlet) R.broken = ScfResult::Broken::NotSinglet;
  // Before the improved virtuals, whose hole is the last of a set.  A field
  // lowers the symmetry.
  const bool line_up = R.converged && opt.align && !opt.field[0] && !opt.field[1] && !opt.field[2];
  if (line_up) align_orbitals(basis, mol, R);
  if (opt.ivo) {
    const int n = basis.nbf(), na = R.nalpha;
    // Hunt-Goddard IVO is defined for Hartree-Fock; added to a Kohn-Sham
    // matrix it pushes pi* below the HOMO (N2, CO at B3LYP), and KS virtuals
    // already see a near N-1 potential.
    if (!functional_by_name(opt.method).is_hf()) R.ivo_note = "improved virtual orbitals are only available for Hartree-Fock; Kohn-Sham virtuals kept";
    else if (R.reference != Reference::Restricted) R.ivo_note = "improved virtual orbitals are only available for closed-shell (restricted) runs; canonical virtuals kept";
    else if (!R.converged) R.ivo_note = "the SCF did not converge; canonical virtuals kept";
    else if (na < 1 || na >= n) R.ivo_note = "no virtual or occupied orbitals; canonical virtuals kept";
    else {
      ivo_virtuals(R.F_a, R.S, *sh.store, na, R.C_a, R.eps_a);
      R.eps_b = R.eps_a;
      R.C_b = R.C_a;
      R.ivo_applied = true;
      if (line_up) align_orbitals(basis, mol, R);
    }
  }
  return R;
}

void ivo_virtuals(const Mat& F, const Mat& S, const TwoElectron& eri, int nocc, Mat& C, Vec& eps, Mat* Fprime) {
  const int n = static_cast<int>(C.rows());
  if (nocc < 1 || nocc >= n) return;
  // Hunt & Goddard, Chem. Phys. Lett. 3, 414 (1969): a virtual sees the
  // N-1 electron cation field; the excited electron coupled to the HOMO hole
  // as a singlet gives F - J_h + 2 K_h (triplet: F - J_h).
  const Vec h = C.col(nocc - 1);
  std::vector<Mat> J, K;
  eri.jk({Mat(h * h.transpose())}, J, K, true);
  const Mat Fp = F - J[0] + 2.0 * K[0];
  if (Fprime) *Fprime = Fp;
  const Mat Cv = C.rightCols(n - nocc);
  Eigen::SelfAdjointEigenSolver<Mat> es(Cv.transpose() * Fp * Cv);
  C.rightCols(n - nocc) = Cv * es.eigenvectors();
  eps.tail(n - nocc) = es.eigenvalues();
  (void)S;
}

namespace {

ScfResult solve_scf(Basis& basis, const Molecule& mol, const ScfOptions& opt, const ScfResult* guess, Shared& sh,
                    const double* settled, const FreeAtom* atom, bool downhill) {
  mol.check();
  FunctionalSpec fs = functional_by_name(opt.method);
  const bool dft = !fs.is_hf();
  const int n = basis.nbf();
  const int na = mol.nalpha(), nb = mol.nbeta();
  Reference ref = opt.reference;
  if (ref == Reference::Restricted && na != nb) throw Error("restricted reference needs multiplicity 1; use uhf or rohf");
  if (ref == Reference::RestrictedOpen && na == nb) ref = Reference::Restricted;
  if (n < na) throw Error("fewer basis functions than occupied orbitals");
  const bool closed = ref == Reference::Restricted;
  const double exx = fs.exx;
  const bool want_k = exx != 0.0;
  if (fs.range_separated() && opt.fit)
    throw Error("density fitting is not available with the range-separated functional " + opt.method + "; set density_fitting false");

  ScfResult R;
  R.reference = ref;
  R.nalpha = na;
  R.nbeta = nb;
  R.e_nuc = mol.nuclear_repulsion();
  if (!opt.dispersion.empty()) {  // fixed for the geometry, added like E_nuc
    D3Params dp;
    if (!d3bj_params(opt.method, dp)) throw Error("no D3(BJ) parameters for method " + opt.method);
    R.e_disp = d3bj_energy(mol, dp);
  }

  if (!sh.oe) sh.oe.reset(new OneElectron(one_electron(basis)));
  const OneElectron& oe = *sh.oe;
  Mat H = oe.T + oe.V;
  const Mat& S = oe.S;
  for (int c = 0; c < 3; ++c)
    if (opt.field[c] != 0.0) H += opt.field[c] * oe.dip[c];  // electron: energy +F.r
  R.S = S;
  if (opt.fit) {
    // Making it is a tenth of a geometry step at 250 functions.
    const auto made = std::dynamic_pointer_cast<const DfStore>(sh.store);
    R.fit = made ? made : guess && guess->fit && guess->fit->same_geometry(basis) ? guess->fit : std::make_shared<const DfStore>(basis);
    R.fitting_set = R.fit->set_name();
    R.fitting_functions = R.fit->naux();
    sh.store = R.fit;
  } else if (!sh.store) sh.store = std::make_shared<const EriStore>(basis);
  const TwoElectron& eri = *sh.store;
  if (fs.range_separated() && !sh.long_range) sh.long_range = long_range_store(basis, fs);
  if (!sh.X.size()) sh.X = inv_sqrt(S);
  const Mat& X = sh.X;

  std::unique_ptr<XcIntegrator>& xc = sh.xc;
  if (dft && !xc) xc.reset(new XcIntegrator(basis, fs, make_grid(mol, opt.grid_radial, opt.grid_angular, opt.grid_prune)));
  // Closed shells: most cycles use a small grid plus the difference to the
  // full one taken at an earlier density (dV, and in the energy tr dV D).
  // Only a cycle evaluated on the full grid may end the SCF, so the converged
  // result is the full grid's.  Where the early cycles can decide which state
  // is found, the full grid is used throughout: open shells, elements beyond Ar
  // (TiO ended 5 mEh away), and, started again from the beginning, a small
  // HOMO-LUMO gap or slow progress on the small grid.
  std::unique_ptr<XcIntegrator> xc_small;
  constexpr int small_radial = 40, small_angular = 110;
  constexpr double small_until = 3e-3;  // orbital gradient below which the difference is first taken
  constexpr double small_min_gap = 0.05;  // hartree
  constexpr int small_max_cycles = 15;  // since the start or the last full-grid cycle
  constexpr int max_full = 5;           // full-grid cycles
  const bool guess_gap_small = guess && guess->eps_a.size() == n && na < n &&
                               guess->eps_a(na) - guess->eps_a(na - 1) < small_min_gap;
  bool light = true;  // beyond Ar the small grid is too coarse for the core and saves nothing
  for (const Atom& a : mol.atoms) light = light && a.basis_Z() <= 18;
  // A second start is there to decide the state: the full grid.
  if (dft && closed && light && !atom && !settled && !guess_gap_small && opt.small_grid_cycles && opt.grid_radial * opt.grid_angular >= 4 * small_radial * small_angular)
    xc_small.reset(new XcIntegrator(basis, fs, make_grid(mol, small_radial, small_angular, true)));
  bool have_dV = false;
  int n_full = 0, last_full = 0;
  Mat dV;
  double dE0 = 0;  // energy difference with the part linear in D taken out

  // Initial guess: the orbitals of a neighbouring geometry, made orthonormal
  // against this S (Cholesky keeps the beta set inside the alpha set for
  // ROHF), or else a superposition of spin-averaged atomic densities.
  std::unique_ptr<CpcmField>& pcm = sh.pcm;
  if (opt.solvent_eps > 0 && !pcm) pcm.reset(new CpcmField(basis, mol, opt.solvent_eps, opt.cavity_scale));

  Mat Da, Db;
  const bool have_guess = atom || usable_guess(guess, n, na, nb);
  if (atom) {
    Da = atom->Da;
    Db = atom->Db;
  } else if (have_guess) {
    auto orth = [&](const Mat& C, int nocc) {
      Mat Co = C.leftCols(nocc);
      Eigen::LLT<Mat> llt(Co.transpose() * S * Co);
      Mat L = llt.matrixL();
      return Mat(Co * L.transpose().inverse());
    };
    const Mat Oa = orth(guess->C_a, na);
    if (ref == Reference::Unrestricted) {
      Da = density(Oa, na);
      Db = density(orth(guess->C_b, nb), nb);
    } else {
      Da = density(Oa, na);
      Db = density(Oa, nb);
    }
  } else {
    Mat Dsad = Mat::Zero(n, n);
    {
      std::map<int, Mat> atomd;
      for (const Shell& s : basis.shells()) (void)s;
      for (size_t a = 0; a < mol.atoms.size(); ++a) {
        int Z = mol.atoms[a].Z;
        if (mol.atoms[a].ghost()) continue;   // no electrons: no guess density
        if (!atomd.count(Z)) atomd[Z] = atomic_density(Z, basis.library(), basis.name(), basis.spherical());
        // place the atomic block on this atom's AOs (same shell order per element)
        std::vector<int> idx;
        for (const Shell& s : basis.shells())
          if (s.atom == static_cast<int>(a))
            for (int k = 0; k < s.nao; ++k) idx.push_back(s.ao0 + k);
        const Mat& Da0 = atomd[Z];
        if (static_cast<int>(idx.size()) != Da0.rows()) throw Error("internal: atomic guess size mismatch");
        for (size_t p = 0; p < idx.size(); ++p)
          for (size_t q = 0; q < idx.size(); ++q) Dsad(idx[p], idx[q]) = Da0(p, q);
      }
    }
    const double scale = static_cast<double>(na + nb) / std::max(1.0, Dsad.cwiseProduct(S).sum());
    Da = 0.5 * scale * Dsad;
    Db = Da;
  }

  auto solve = [&](const Mat& M, const Mat& Xm, Vec& e, Mat& C) {
    if (atom) diagonalize_labels(*atom->frame, M, Xm, e, C);
    else diagonalize(M, Xm, e, C);
  };
  const Mat nothing = Mat::Zero(atom ? n : 0, atom ? n : 0);
  auto keep_occupied = [&](const Mat& D, int nocc, Vec& e, Mat& C) {
    if (atom) mom_reorder(S, D, nothing, nocc, nocc, C, e);
  };
  // Restricted open shell, from the current spaces (docs/qm/README.md).  The
  // diagonal blocks only fix the orbitals within each space.  While iterating
  // they are all (Fa+Fb)/2: with open-open = Fa the singly occupied d of a
  // high-spin ion lie below the ligands' doubly occupied orbitals, aufbau
  // fills them twice, and the next cycle swaps back ([Fe(H2O)6]3+, ferrocenium:
  // tens of hartree up and down).  The reported orbitals use `report`.
  auto effective = [&](const Mat& A, const Mat& B, bool report = false) {
    const Mat Fc = 0.5 * (A + B);
    const Mat& Fo = report ? A : Fc;
    const Mat Pc = Db * S, Po = (Da - Db) * S, Pv = Mat::Identity(n, n) - Da * S;
    Mat E = 0.5 * (Pc.transpose() * Fc * Pc + Po.transpose() * Fo * Po + Pv.transpose() * Fo * Pv);
    E += Po.transpose() * B * Pc + Po.transpose() * A * Pv + Pv.transpose() * Fc * Pc;
    return Mat(E + E.transpose());
  };
  // The reported orbitals of a restricted open shell, canonical within the
  // spaces of Da and Db: closed from Fc, open and empty from Fa.  One
  // diagonalisation of effective(Fa, Fb, true) mixes the spaces wherever an
  // open or empty energy lies near a closed one, and the returned density
  // would no longer be the one the energy belongs to.  (Atoms keep their
  // symmetry labels through solve.)
  auto spaces_canonical = [&](const Mat& A, const Mat& B, Mat& C, Vec& e) {
    const Mat SX = S * X;
    const int m = static_cast<int>(X.cols());
    Eigen::SelfAdjointEigenSolver<Mat> occ(SX.transpose() * (Da + Db) * SX);  // 2 closed, 1 open, 0 empty
    const Mat W = occ.eigenvectors().rowwise().reverse();
    const Mat Fc = 0.5 * (A + B);
    C.resize(n, m);
    e.resize(m);
    const int lo[3] = {0, nb, na}, hi[3] = {nb, na, m};
    for (int k = 0; k < 3; ++k) {
      const int w = hi[k] - lo[k];
      if (w <= 0) continue;
      const Mat P = X * W.middleCols(lo[k], w);
      Eigen::SelfAdjointEigenSolver<Mat> es(P.transpose() * (k == 0 ? Fc : A) * P);
      e.segment(lo[k], w) = es.eigenvalues();
      C.middleCols(lo[k], w) = P * es.eigenvectors();
    }
  };
  Diis diis;
  // Beyond Ar, Pulay's method alone wandered for 60 cycles, tens of hartree up
  // and down (ferrocene).
  // Downhill: until well below the saddle point; ADIIS then only crawls.
  constexpr double kAdiisUntil = 0.1, kDownhillUntil = 1e-4, kDownhillBy = 2e-3;
  constexpr int kDownhillCycles = 40;
  Adiis adiis;
  // Also for a restricted open shell (ferrocenium went 38 Eh up in one plain
  // step): the energy and its Fock matrices are those of the two spin
  // densities, as unrestricted; only the step goes through the effective Fock.
  // downhill: from a step off a saddle point (the stability check).  Plain
  // Roothaan steps there went straight back to it (FeO, PdCl2); ADIIS with its
  // shift only goes down.
  bool metal = (!light && !atom && !settled && opt.adiis_start) || (downhill && settled);
  // ROHF: aufbau occupations, and the maximum overlap method only when aufbau
  // is still moving whole orbitals between the doubly, singly occupied and
  // virtual spaces after aufbau_window cycles (an unevenly filled degenerate
  // shell).  Early swaps are normal far from convergence (NO), and a settled
  // early configuration need not be the ground state, so MOM waits.
  bool mom = atom != nullptr, mom_allowed = !atom;
  const int aufbau_window = 20, recent = 5, relax_cycles = 20;
  const double order_tol = 1e-3;  // eigenvalue degeneracy tolerance, hartree
  std::vector<int> swap_cycles;
  int relax_left = 0;
  struct Saved { ScfResult R; Mat Ca, Fa, Fb; Vec eps; ScfCycle cycle; };
  ScfCycle last_cycle;
  std::unique_ptr<Saved> mom_result;
  Vec eps_a, eps_b;
  Mat Ca, Cb;
  double Eold = 0;
  // A non-spherical density on a pruned grid can leave the orbital gradient
  // on a floor a little above conv_grad while the energy no longer moves; DIIS
  // then drifts.  Such a run counts as converged once the energy has held to
  // conv_energy over plateau_cycles successive energies (plateau_cycles - 1
  // differences) and the gradient is below plateau_grad_factor * conv_grad.
  const int plateau_cycles = 5;
  const double plateau_grad_factor = 10.0;
  int stable = 0;
  // A broken-symmetry solution of a linear molecule can turn about the axis at
  // no cost but the grid's: the gradient then stops falling and the energy
  // creeps by a few 1e-10 Eh per cycle while DIIS drifts (PdCl2 B3LYP, 6 mEh
  // below the symmetric saddle point).  There the energy is held to
  // creep_energy_factor * conv_energy instead.
  const double creep_energy_factor = 10.0;
  int creep = 0;
  std::deque<double> recent_grad;  // the last plateau_cycles gradients
  double passed_low = INFINITY;
  bool first = !have_guess;
  Mat Fa, Fb;
  Mat Dstart;
  if (xc_small) Dstart = Da;
  int max_iter = opt.max_iter;
  // From the starting orbitals on the full grid, with all the cycles asked for:
  // what the run would have done without the small grid.
  auto restart_full = [&](int it, const char* why) {
    if (opt.verbose) std::cerr << "small grid given up after cycle " << it << " (" << why << "); starting again on the full grid\n";
    xc_small.reset();
    diis.reset();
    Da = Db = Dstart;
    first = !have_guess;
    stable = creep = 0;
    recent_grad.clear();
    max_iter = it + opt.max_iter;
  };
  // Fitted exchange in single precision until the orbital gradient is small.
  constexpr double kRoughUntil = 1e-3;
  bool rough = want_k && dynamic_cast<const DfStore*>(&eri) && !std::getenv("ECCE_QM_DOUBLE");
  for (int it = 1; it <= max_iter; ++it) {
    const auto jk = rough ? &TwoElectron::jk_rough : &TwoElectron::jk;
    // ---- Fock matrices and energy ----
    std::vector<Mat> J, K;
    Mat Jt, Ka, Kb;
    if (closed) {
      (eri.*jk)({Da}, J, K, want_k);
      Jt = 2.0 * J[0];
      if (want_k) Ka = Kb = K[0];
    } else {
      (eri.*jk)({Da, Db}, J, K, want_k);
      Jt = J[0] + J[1];
      if (want_k) { Ka = K[0]; Kb = K[1]; }
    }
    Fa = H + Jt;
    Fb = Fa;
    double Exc = 0, EK = 0;
    bool full_grid = true;
    Mat Vsmall;
    double Esmall = 0;
    if (want_k) {
      Fa -= exx * Ka;
      Fb -= exx * Kb;
      EK = -0.5 * exx * ((Da.array() * Ka.array()).sum() + (Db.array() * Kb.array()).sum());
    }
    if (sh.long_range) EK += add_long_range_exchange(fs, *sh.long_range, closed, Da, Db, Fa, Fb);
    if (dft) {
      Mat Va, Vb;
      if (xc_small) {
        full_grid = false;
        Esmall = Exc = xc_small->compute(Da, Db, closed, Va, Vb);
        Vsmall = Va;
        if (have_dV) {
          Va += dV;
          Exc += dE0 + 2.0 * (dV.array() * Da.array()).sum();
        }
        Vb = Va;
      } else Exc = xc->compute(Da, Db, closed, Va, Vb, &R.xc_electrons);
      Fa += Va;
      Fb += Vb;
    }
    const Mat Dt = Da + Db;
    if (atom) {
      keep_labels(*atom->frame, Fa);
      keep_labels(*atom->frame, Fb);
    }
    double Esolv = 0;
    if (pcm) {  // reaction field of the current density
      const Vec V = pcm->potential(Dt);
      const Vec q = pcm->cavity().charges(V);
      Esolv = 0.5 * q.dot(V);
      const Mat Fs = pcm->fock(q);
      Fa += Fs;
      Fb += Fs;
    }
    const double E1 = (Dt.array() * H.array()).sum();
    const double EJ = 0.5 * (Dt.array() * Jt.array()).sum();
    double E = E1 + EJ + EK + Exc + R.e_nuc + Esolv + R.e_disp;
    // Every cycle after the first is the energy of a determinant.
    if (!first && full_grid) passed_low = std::min(passed_low, E);

    // ---- error vector, effective Fock ----
    Mat F, err;
    if (closed) {
      F = Fa;
      err = X.transpose() * (F * Da * S - S * Da * F) * X;
      const double small_grad = full_grid ? 0.0 : err.cwiseAbs().maxCoeff();
      // Also once the difference has been taken: with a small gap the orbitals
      // go on turning, and the SCF would never end.
      if (!full_grid && it > 1 && small_grad < small_until && na < n && eps_a(na) - eps_a(na - 1) < small_min_gap) {
        restart_full(it, "small gap");
        continue;
      }
      if (!full_grid && small_grad < (have_dV ? opt.conv_grad : small_until)) {
        Mat Va, Vb;
        const double Efull = xc->compute(Da, Db, closed, Va, Vb, &R.xc_electrons);
        // The Fock matrices kept hold the earlier difference (or none).  Mixed
        // with new ones they would keep the gradient from falling.
        Mat change = Va - Vsmall;
        if (have_dV) {
          change -= dV;
          diis.shift(change, X.transpose() * (change * Da * S - S * Da * change) * X);
        } else diis.reset();
        F += change;
        Fa = Fb = F;
        E += Efull - Exc;
        Exc = Efull;
        dV = Va - Vsmall;
        dE0 = Efull - Esmall - 2.0 * (dV.array() * Da.array()).sum();
        have_dV = full_grid = true;
        err = X.transpose() * (F * Da * S - S * Da * F) * X;
        ++n_full;
        last_full = it;
      }
    } else if (ref == Reference::Unrestricted) {
      Mat ea = X.transpose() * (Fa * Da * S - S * Da * Fa) * X, eb = X.transpose() * (Fb * Db * S - S * Db * Fb) * X;
      err.resize(n, 2 * n);
      err << ea, eb;
      F.resize(n, 2 * n);
      F << Fa, Fb;
    } else {
      // Restricted open shell: effective Fock matrix in AO form with the
      // blocks core-core = (Fa+Fb)/2, open-open = virtual-virtual = Fa,
      // core-open = Fb, open-virtual = Fa, core-virtual = (Fa+Fb)/2.
      // The off-diagonal blocks vanish at convergence; the diagonal blocks
      // only fix the canonical orbitals (docs/qm/README.md).
      F = first ? Mat(0.5 * (Fa + Fb)) : effective(Fa, Fb);
      Mat ea = X.transpose() * (F * Da * S - S * Da * F) * X, eb = X.transpose() * (F * Db * S - S * Db * F) * X;
      err.resize(n, 2 * n);
      err << ea, eb;
      if (first) err.setConstant(1.0);  // no meaningful gradient yet
    }
    R.e_solvent = Esolv;
    R.e_one = E1; R.e_coulomb = EJ; R.e_exchange_hf = EK; R.e_xc = Exc;
    const double gmax = err.cwiseAbs().maxCoeff();
    if (opt.verbose)
      std::cerr << "iter " << it << "  E = " << E << "  dE = " << E - Eold << "  |grad| = " << gmax
                << (dft ? full_grid ? "  full grid" : "  small grid" : "") << "\n";
    if (!full_grid) stable = creep = 0;
    else {
      const bool moving = first || it == 1;
      stable = (!moving && std::fabs(E - Eold) < opt.conv_energy) ? stable + 1 : 0;
      creep = (!moving && std::fabs(E - Eold) < creep_energy_factor * opt.conv_energy) ? creep + 1 : 0;
    }
    recent_grad.push_back(gmax);
    if (static_cast<int>(recent_grad.size()) > plateau_cycles) recent_grad.pop_front();
    // Not even halved over the window: a floor, not a slow descent.
    const bool stalled = static_cast<int>(recent_grad.size()) == plateau_cycles && gmax > 0.5 * recent_grad.front();
    const bool strict = full_grid && !first && std::fabs(E - Eold) < opt.conv_energy && gmax < opt.conv_grad;
    const bool held = stable >= plateau_cycles - 1;
    const bool crept = !held && stalled && creep >= plateau_cycles - 1;
    const bool plateau = !strict && (held || crept) && gmax < plateau_grad_factor * opt.conv_grad;
    const bool done = !rough && (strict || plateau);
    if (gmax < kRoughUntil) rough = false;
    {
      ScfCycle& c = last_cycle;
      c.cycle = it;
      c.energy = E;
      c.dE = it > 1 ? E - Eold : std::nan("");
      c.grad = gmax;
      c.converged = done;
      c.by_plateau = plateau;
      if (opt.on_cycle) opt.on_cycle(c);
    }
    auto keep_step = [&] {
      if (!opt.keep_steps) return;
      ScfStep s;
      s.e_one = E1; s.e_coulomb = EJ; s.e_exchange_hf = EK; s.e_xc = Exc;
      s.e_nuc = R.e_nuc; s.e_solvent = Esolv; s.e_disp = R.e_disp;
      s.energy = E; s.dE = last_cycle.dE; s.grad = gmax;
      // One set of orbitals: beta is a copy, the result may be relabelled unrestricted.
      const bool two = ref == Reference::Unrestricted;
      s.eps_a = eps_a; s.eps_b = two ? eps_b : eps_a;
      if (n <= kStepOrbitals) { s.C_a = Ca; s.C_b = two ? Cb : Ca; }
      R.steps.push_back(s);
    };
    if (done) {
      R.converged = true;
      R.convergence_note.clear();
      if (plateau) {
        char b[200];
        std::snprintf(b, sizeof b, "SCF converged (energy stable to %.0e Eh over %d cycles; gradient %.1e above the %.0e target)",
                      crept ? creep_energy_factor * opt.conv_energy : opt.conv_energy, plateau_cycles, gmax, opt.conv_grad);
        R.convergence_note = b;
      }
      R.iterations = it;
      R.energy = E;
      // final orbitals from the (unextrapolated) effective Fock
      if (closed) { solve(Fa, X, eps_a, Ca); keep_occupied(Da, na, eps_a, Ca); eps_b = eps_a; Cb = Ca; }
      else if (ref == Reference::Unrestricted) {
        solve(Fa, X, eps_a, Ca);
        solve(Fb, X, eps_b, Cb);
        keep_occupied(Da, na, eps_a, Ca);
        keep_occupied(Db, nb, eps_b, Cb);
      }
      else {
        solve(F, X, eps_a, Ca);
        if (mom) mom_reorder(S, Db, Da - Db, na, nb, Ca, eps_a);
        const double viol = mom ? aufbau_violation(eps_a, na, nb) : 0.0;
        // The same spaces, with the reported orbitals in each; their energies
        // need not ascend from one space to the next.
        if (atom) {
          solve(effective(Fa, Fb, true), X, eps_a, Ca);
          mom_reorder(S, Db, Da - Db, na, nb, Ca, eps_a);
        } else {
          spaces_canonical(Fa, Fb, Ca, eps_a);
        }
        eps_b = eps_a; Cb = Ca;
        if (opt.verbose && mom) std::cerr << "converged under maximum overlap, aufbau violation " << viol << "\n";
        if (mom && !atom && viol > order_tol) {
          keep_step();   // before the copy, which may be the result
          // An empty or singly occupied orbital below an occupied one: MOM may
          // hold an excited configuration.  Relax with aufbau from here for a
          // few cycles and keep whichever converged energy is lower.  (An
          // unevenly filled atomic shell is legitimately out of order.)
          mom_result.reset(new Saved{R, Ca, Fa, Fb, eps_a, last_cycle});
          relax_left = relax_cycles;
          mom = mom_allowed = false;
          R.converged = false;
          diis.reset();
          if (opt.verbose) std::cerr << "relaxing with aufbau occupations from cycle " << it + 1 << "\n";
        }
      }
      if (R.converged) { keep_step(); break; }
    }
    if (settled && full_grid && it > 1 && gmax < 1e-5 && E > *settled - kLowerState) {
      R.iterations = it;
      R.energy = E;
      break;
    }
    // No run with the small grid ends unconverged: when it makes no progress or
    // the cycles are used up, the full grid gets its chance.
    if (xc_small && (it - last_full >= small_max_cycles || n_full >= max_full || it >= max_iter)) {
      restart_full(it, it >= max_iter ? "no cycles left" : "slow");
      continue;
    }
    Eold = E;
    if (!first || ref != Reference::RestrictedOpen) diis.push(F, err);
    const bool first_pass = first;
    first = false;
    Mat Fx;
    if (metal) {
      if (downhill ? gmax < kDownhillUntil || E < *settled - kDownhillBy || it > kDownhillCycles : gmax < kAdiisUntil) metal = false;
      else {
        Mat D(n, closed ? n : 2 * n);
        if (closed) D = Da; else D << Da, Db;
        // The starting density comes from no set of orbitals, and its energy
        // can be below that of every one that does.
        if (first_pass) Fx = F;
        else if (ref == Reference::RestrictedOpen) {
          Mat Fs(n, 2 * n);
          Fs << Fa, Fb;
          adiis.push(Fs, D);
          const Mat m = adiis.mixture(S, 0.5);
          Fx = effective(m.leftCols(n), m.rightCols(n));
        } else {
          adiis.push(F, D);
          Fx = adiis.mixture(S, 0.5);
        }
      }
    }
    if (!metal) Fx = diis.empty() ? F : diis.extrapolate();
    if (closed) {
      solve(Fx, X, eps_a, Ca);
      keep_occupied(Da, na, eps_a, Ca);
      Da = Db = density(Ca, na);
    } else if (ref == Reference::Unrestricted) {
      solve(Fx.leftCols(n), X, eps_a, Ca);
      solve(Fx.rightCols(n), X, eps_b, Cb);
      keep_occupied(Da, na, eps_a, Ca);
      keep_occupied(Db, nb, eps_b, Cb);
      Da = density(Ca, na);
      Db = density(Cb, nb);
    } else {
      solve(Fx, X, eps_a, Ca);
      if (mom) mom_reorder(S, Db, Da - Db, na, nb, Ca, eps_a);
      eps_b = eps_a;
      Cb = Ca;
      const Mat Da_new = density(Ca, na), Db_new = density(Ca, nb);
      if (!mom && mom_allowed && !first_pass) {
        const double moved = occupied_change(S, Db, Db_new, nb) + occupied_change(S, Da - Db, Da_new - Db_new, na - nb);
        if (moved > 0.5) swap_cycles.push_back(it);
        const auto late = std::count_if(swap_cycles.begin(), swap_cycles.end(), [&](int c) { return c > it - recent; });
        if (it >= aufbau_window && late >= 2) {
          mom = true;
          diis.reset();  // earlier Fock matrices belong to other configurations
          if (opt.verbose) std::cerr << "maximum overlap occupations from cycle " << it + 1 << "\n";
        }
      }
      Da = Da_new;
      Db = Db_new;
    }
    if (!done) keep_step();
    R.iterations = it;
    R.energy = E;
    if (mom_result && --relax_left <= 0) break;
  }
  if (mom_result && (!R.converged || mom_result->R.energy < R.energy)) {
    const int iters = R.iterations;
    R = mom_result->R;
    R.iterations = iters;
    Ca = Cb = mom_result->Ca;
    eps_a = eps_b = mom_result->eps;
    Fa = mom_result->Fa;
    Fb = mom_result->Fb;
    // The monitor reads the last progress line; it still describes the
    // discarded relaxation.
    if (opt.on_cycle) {
      ScfCycle c = mom_result->cycle;
      c.cycle = iters;
      opt.on_cycle(c);
      last_cycle = c;
    }
  }
  if (!R.converged) {
    // leave the last orbitals in place
    if (closed) { solve(Fa, X, eps_a, Ca); keep_occupied(Da, na, eps_a, Ca); eps_b = eps_a; Cb = Ca; }
  }

  // A restricted open shell that ends far above a determinant it passed is
  // not the ground state: maximum overlap held another configuration
  // (ferrocenium once "converged" 34 Eh up).  Said, not hidden.
  constexpr double kPassedLower = 1e-3;
  if (ref == Reference::RestrictedOpen && !atom && R.converged && R.energy > passed_low + kPassedLower) {
    R.converged = false;
    char b[300];
    std::snprintf(b, sizeof b, "the SCF settled %.4f Eh above an energy it had passed: probably not the ground state; "
                  "compare with the unrestricted method", R.energy - passed_low);
    R.convergence_note = b;
    if (opt.on_cycle) {  // the last line said converged
      ScfCycle c = last_cycle;
      c.converged = c.by_plateau = false;
      opt.on_cycle(c);
    }
  }
  R.F_a = Fa; R.F_b = Fb;
  R.eps_a = eps_a; R.eps_b = eps_b; R.C_a = Ca; R.C_b = Cb;
  R.D_a = density(Ca, na);
  R.D_b = density(Cb, nb);
  R.occ_a = Vec::Zero(n); R.occ_b = Vec::Zero(n);
  for (int i = 0; i < na; ++i) R.occ_a(i) = 1;
  for (int i = 0; i < nb; ++i) R.occ_b(i) = 1;

  // Mulliken net charges, dipole, <S^2>
  const Mat PS = (R.D_a + R.D_b) * S;
  R.mulliken.assign(mol.atoms.size(), 0.0);
  for (size_t a = 0; a < mol.atoms.size(); ++a) R.mulliken[a] = mol.atoms[a].nuclear_charge();
  for (const Shell& s : basis.shells())
    for (int k = 0; k < s.nao; ++k) R.mulliken[s.atom] -= PS(s.ao0 + k, s.ao0 + k);
  for (int c = 0; c < 3; ++c) {
    double nuc = 0;
    for (const auto& a : mol.atoms) nuc += a.nuclear_charge() * a.x[c];
    R.dipole[c] = nuc - ((R.D_a + R.D_b).array() * oe.dip[c].array()).sum();
  }
  // An ion's dipole depends on the origin (mu' = mu - q R): report it about
  // the centre of mass, the usual choice.  A neutral dipole does not.
  for (int c = 0; c < 3; ++c) R.dipole_rep[c] = R.dipole[c];
  R.dipole_origin_kind = "independent";
  if (mol.charge != 0) {
    double mt = 0, rc[3] = {0, 0, 0};
    for (const auto& a : mol.atoms) {
      if (a.Z <= 0) continue;
      const double m = a.Z <= 86 ? isotope_mass(a.Z) : 2.0 * a.Z;  // isotope table ends at Rn
      mt += m;
      for (int c = 0; c < 3; ++c) rc[c] += m * a.x[c];
    }
    for (int c = 0; c < 3; ++c) {
      R.dipole_origin[c] = rc[c] / mt;
      R.dipole_rep[c] = R.dipole[c] - mol.charge * R.dipole_origin[c];
    }
    R.dipole_origin_kind = "centre_of_mass";
  }
  const double sz = 0.5 * (na - nb);
  R.s2 = sz * (sz + 1);
  if (ref == Reference::Unrestricted && nb > 0 && na > 0) {
    Mat O = R.C_a.leftCols(na).transpose() * S * R.C_b.leftCols(nb);
    R.s2 = sz * (sz + 1) + nb - O.squaredNorm();
  }
  return R;
}

}  // namespace
}  // namespace qm
