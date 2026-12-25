#include "optimizer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>

namespace qm {

void OptOptions::set_convergence(const std::string& name) {
  if (name == "normal") { max_grad = 3e-4; rms_grad = 1e-4; max_step = 4e-3; rms_step = 2e-3; d_energy = 5e-6; }
  else if (name == "tight") { max_grad = 1e-4; rms_grad = 3e-5; max_step = 1e-3; rms_step = 6e-4; d_energy = 1e-6; }
  else throw Error("opt_conv must be normal or tight, not '" + name + "'");
}

namespace {

using Pos = std::vector<std::array<double, 3>>;

Vec coords(const Molecule& m) {
  Vec x(3 * m.atoms.size());
  for (size_t a = 0; a < m.atoms.size(); ++a)
    for (int k = 0; k < 3; ++k) x(3 * a + k) = m.atoms[a].x[k];
  return x;
}

void set_coords(Molecule& m, const Vec& x) {
  for (size_t a = 0; a < m.atoms.size(); ++a)
    for (int k = 0; k < 3; ++k) m.atoms[a].x[k] = x(3 * a + k);
}

// Orthonormal basis (columns) of the space orthogonal to rigid translation
// and rotation.
Mat vibrational_space(const Vec& x) {
  const int N = static_cast<int>(x.size() / 3), n = 3 * N;
  double c[3] = {0, 0, 0};
  for (int a = 0; a < N; ++a)
    for (int k = 0; k < 3; ++k) c[k] += x(3 * a + k) / N;
  std::vector<Vec> tr;
  for (int k = 0; k < 3; ++k) {
    Vec t = Vec::Zero(n);
    for (int a = 0; a < N; ++a) t(3 * a + k) = 1;
    tr.push_back(t / std::sqrt(static_cast<double>(N)));
  }
  for (int k = 0; k < 3; ++k) {
    Vec t = Vec::Zero(n);
    const int i = (k + 1) % 3, j = (k + 2) % 3;
    for (int a = 0; a < N; ++a) {
      t(3 * a + j) = x(3 * a + i) - c[i];   // e_k x r
      t(3 * a + i) = -(x(3 * a + j) - c[j]);
    }
    // a rotation that moves nothing (axis along a linear molecule) is not a mode
    if (t.squaredNorm() > 1e-4) tr.push_back(t / t.norm());
  }
  Mat M = Mat::Zero(n, n);
  for (const Vec& t : tr) M += t * t.transpose();
  Eigen::SelfAdjointEigenSolver<Mat> es(M);
  int nv = 0;
  for (int i = 0; i < n; ++i)
    if (es.eigenvalues()(i) < 1e-6) ++nv;
  // eigenvalues ascending: the null space is the first nv columns
  return es.eigenvectors().leftCols(nv);
}

// Lindh's parameters by period (1, 2, 3 and beyond).
int period(int Z) { return Z <= 2 ? 0 : (Z <= 10 ? 1 : 2); }

double rho(const Molecule& m, int A, int B) {
  static const double alpha[3][3] = {{1.0, 0.3949, 0.3949}, {0.3949, 0.28, 0.28}, {0.3949, 0.28, 0.28}};
  static const double rref[3][3] = {{1.35, 2.10, 2.53}, {2.10, 2.87, 3.40}, {2.53, 3.40, 3.40}};
  const int p = period(m.atoms[A].Z), q = period(m.atoms[B].Z);
  double r2 = 0;
  for (int k = 0; k < 3; ++k) {
    const double d = m.atoms[A].x[k] - m.atoms[B].x[k];
    r2 += d * d;
  }
  return std::exp(alpha[p][q] * (rref[p][q] * rref[p][q] - r2));
}

double distance(const Vec& x, const int* at) {
  return (x.segment<3>(3 * at[0]) - x.segment<3>(3 * at[1])).norm();
}
double angle(const Vec& x, const int* at) {
  const Eigen::Vector3d u = x.segment<3>(3 * at[0]) - x.segment<3>(3 * at[1]);
  const Eigen::Vector3d v = x.segment<3>(3 * at[2]) - x.segment<3>(3 * at[1]);
  return std::atan2(u.cross(v).norm(), u.dot(v));
}
double dihedral(const Vec& x, const int* at) {
  const Eigen::Vector3d b1 = x.segment<3>(3 * at[1]) - x.segment<3>(3 * at[0]);
  const Eigen::Vector3d b2 = x.segment<3>(3 * at[2]) - x.segment<3>(3 * at[1]);
  const Eigen::Vector3d b3 = x.segment<3>(3 * at[3]) - x.segment<3>(3 * at[2]);
  const Eigen::Vector3d n1 = b1.cross(b2), n2 = b2.cross(b3);
  return std::atan2(b2.norm() * b1.dot(n2), n1.dot(n2));
}

// d(coordinate)/dx by central differences over the atoms involved.
Vec b_row(const Vec& x0, double (*f)(const Vec&, const int*), const int* at, int nat) {
  Vec b = Vec::Zero(x0.size()), x = x0;
  const double h = 1e-5;
  for (int i = 0; i < nat; ++i)
    for (int k = 0; k < 3; ++k) {
      const int j = 3 * at[i] + k;
      x(j) = x0(j) + h;
      const double fp = f(x, at);
      x(j) = x0(j) - h;
      const double fm = f(x, at);
      x(j) = x0(j);
      double d = fp - fm;
      if (d > kPi) d -= 2 * kPi;       // dihedral wrap
      if (d < -kPi) d += 2 * kPi;
      b(j) = d / (2 * h);
    }
  return b;
}

// ---- constraints ----------------------------------------------------------

double con_value(const GeoConstraint& c, const Vec& x) {
  switch (c.kind) {
    case GeoConstraint::Bond: return distance(x, c.atoms);
    case GeoConstraint::Angle: return angle(x, c.atoms);
    default: return dihedral(x, c.atoms);
  }
}

double con_residual(const GeoConstraint& c, const Vec& x) {
  double r = con_value(c, x) - c.value;
  if (c.kind == GeoConstraint::Torsion) {
    while (r > kPi) r -= 2 * kPi;
    while (r < -kPi) r += 2 * kPi;
  }
  return r;
}

// Dummy atoms that no bond, angle or torsion names are fixed in space.
std::vector<bool> fixed_atoms(const Molecule& m, const std::vector<GeoConstraint>& cons) {
  std::vector<bool> fix(m.atoms.size(), false);
  std::vector<bool> named(m.atoms.size(), false);
  for (const auto& c : cons) {
    if (c.kind == GeoConstraint::Fix) fix[c.atoms[0]] = true;
    else
      for (int i = 0; i < (c.kind == GeoConstraint::Bond ? 2 : c.kind == GeoConstraint::Angle ? 3 : 4); ++i)
        named[c.atoms[i]] = true;
  }
  for (size_t a = 0; a < m.atoms.size(); ++a)
    if (m.atoms[a].Z == 0 && !named[a]) fix[a] = true;
  return fix;
}

// Rows: the gradient of every bond/angle/torsion constraint, and a unit row
// for each Cartesian component of a fixed atom.
Mat constraint_rows(const Vec& x, const std::vector<GeoConstraint>& cons, const std::vector<bool>& fix) {
  std::vector<Vec> rows;
  for (const auto& c : cons) {
    if (c.kind == GeoConstraint::Fix) continue;
    double (*f)(const Vec&, const int*) = c.kind == GeoConstraint::Bond ? distance : c.kind == GeoConstraint::Angle ? angle : dihedral;
    rows.push_back(b_row(x, f, c.atoms, c.kind == GeoConstraint::Bond ? 2 : c.kind == GeoConstraint::Angle ? 3 : 4));
  }
  for (size_t a = 0; a < fix.size(); ++a)
    if (fix[a])
      for (int k = 0; k < 3; ++k) {
        Vec e = Vec::Zero(x.size());
        e(3 * a + k) = 1;
        rows.push_back(e);
      }
  Mat B(rows.size(), x.size());
  for (size_t i = 0; i < rows.size(); ++i) B.row(i) = rows[i].transpose();
  return B;
}

// Orthonormal basis of the steps that keep every constraint (to first
// order); with no fixed atom also free of translation and rotation.
Mat constrained_space(const Vec& x, const Mat& B, bool with_rigid) {
  const int n = static_cast<int>(x.size());
  Mat M = Mat::Zero(n, n);
  for (int i = 0; i < B.rows(); ++i) {
    const double nr = B.row(i).norm();
    if (nr > 1e-12) M += B.row(i).transpose() * B.row(i) / (nr * nr);
  }
  if (with_rigid) {
    const Mat Qv = vibrational_space(x);
    M += Mat::Identity(n, n) - Qv * Qv.transpose();
  }
  Eigen::SelfAdjointEigenSolver<Mat> es(M);
  int nv = 0;
  for (int i = 0; i < n; ++i)
    if (es.eigenvalues()(i) < 1e-6) ++nv;
  return es.eigenvectors().leftCols(nv);
}

// Newton iterations (minimum-norm corrections) back onto the constraint values.
void restore_constraints(Vec& x, const std::vector<GeoConstraint>& cons, const std::vector<bool>& fix) {
  for (int it = 0; it < 200; ++it) {
    std::vector<double> res;
    for (const auto& c : cons)
      if (c.kind != GeoConstraint::Fix) res.push_back(con_residual(c, x));
    double worst = 0;
    for (double v : res) worst = std::max(worst, std::fabs(v));
    if (worst < 1e-11) return;
    const Mat B = constraint_rows(x, cons, fix);
    Vec rhs = Vec::Zero(B.rows());
    for (size_t i = 0; i < res.size(); ++i) rhs(i) = -res[i];
    Vec d = B.completeOrthogonalDecomposition().solve(rhs);
    if (d.norm() > 0.5) d *= 0.5 / d.norm();
    x += d;
  }
  throw Error("the geometry constraints cannot be satisfied together");
}


// Rough covalent radius in bohr, enough to tell which atoms hang together.
double bond_radius(int Z) {
  static const double r[] = {0.31, 0.28, 1.28, 0.96, 0.84, 0.76, 0.71, 0.66, 0.57, 0.58,
                             1.66, 1.41, 1.21, 1.11, 1.07, 1.05, 1.02, 1.06};
  return (Z >= 1 && Z <= 18 ? r[Z - 1] : 1.4) / 0.529177;
}

// Atoms reached from `from` without crossing the bond from-`behind`.
std::vector<bool> far_side(const Molecule& m, int behind, int from) {
  const int N = static_cast<int>(m.atoms.size());
  std::vector<bool> seen(N, false);
  std::vector<int> todo{from};
  seen[from] = true;
  while (!todo.empty()) {
    const int a = todo.back();
    todo.pop_back();
    for (int b = 0; b < N; ++b) {
      if (seen[b] || (a == from && b == behind) || m.atoms[b].Z == 0) continue;
      double r2 = 0;
      for (int k = 0; k < 3; ++k) r2 += (m.atoms[a].x[k] - m.atoms[b].x[k]) * (m.atoms[a].x[k] - m.atoms[b].x[k]);
      const double cut = 1.3 * (bond_radius(m.atoms[a].Z) + bond_radius(m.atoms[b].Z));
      if (r2 < cut * cut) { seen[b] = true; todo.push_back(b); }
    }
  }
  return seen;
}

Eigen::Vector3d rotate_about(const Eigen::Vector3d& v, const Eigen::Vector3d& axis, double a) {
  return v * std::cos(a) + axis.cross(v) * std::sin(a) + axis * axis.dot(v) * (1 - std::cos(a));
}

}  // namespace

Molecule set_coordinate_rigid(const Molecule& mol, const GeoConstraint& c) {
  if (c.kind == GeoConstraint::Fix) return mol;
  const int nat = c.kind == GeoConstraint::Bond ? 2 : c.kind == GeoConstraint::Angle ? 3 : 4;
  Vec x = coords(mol);
  const double now = con_value(c, x);
  const int mover = c.kind == GeoConstraint::Torsion ? c.atoms[2] : c.atoms[nat - 1];
  const int behind = c.kind == GeoConstraint::Torsion ? c.atoms[1] : c.atoms[nat - 2];
  const std::vector<bool> far = far_side(mol, behind, mover);
  // Not a side of its own (a ring, or the atoms not joined that way): the
  // atoms of the coordinate alone move.
  bool ring = far[behind];
  for (int i = 0; i < nat - 1; ++i)
    if (c.atoms[i] != mover && far[c.atoms[i]]) ring = true;
  if (c.kind == GeoConstraint::Torsion && !far[c.atoms[3]]) ring = true;
  if (ring) {
    const std::vector<GeoConstraint> one{c};
    const std::vector<bool> fix = fixed_atoms(mol, one);
    restore_constraints(x, one, fix);
    Molecule out = mol;
    set_coords(out, x);
    return out;
  }
  auto at = [&](int i) { return Eigen::Vector3d(x.segment<3>(3 * i)); };
  auto move = [&](auto&& f) {
    for (size_t i = 0; i < far.size(); ++i)
      if (far[i]) x.segment<3>(3 * i) = f(at(static_cast<int>(i)));
  };
  if (c.kind == GeoConstraint::Bond) {
    const Eigen::Vector3d dir = (at(c.atoms[1]) - at(c.atoms[0])).normalized();
    const double d = c.value - now;
    move([&](const Eigen::Vector3d& p) { return Eigen::Vector3d(p + d * dir); });
  } else if (c.kind == GeoConstraint::Angle) {
    const Eigen::Vector3d o = at(c.atoms[1]);
    Eigen::Vector3d n = (at(c.atoms[0]) - o).cross(at(c.atoms[2]) - o);
    if (n.norm() < 1e-8) throw Error("the angle of the scan is linear: no plane to turn in");
    n.normalize();
    const double d = c.value - now;
    move([&](const Eigen::Vector3d& p) { return Eigen::Vector3d(o + rotate_about(p - o, n, d)); });
  } else {
    const Eigen::Vector3d o = at(c.atoms[1]);
    const Eigen::Vector3d axis = (at(c.atoms[2]) - o).normalized();
    double d = c.value - now;
    while (d > kPi) d -= 2 * kPi;
    while (d < -kPi) d += 2 * kPi;
    // The sign of the turn is whichever one lands on the value.
    for (const double sign : {1.0, -1.0}) {
      Vec y = x;
      for (size_t i = 0; i < far.size(); ++i)
        if (far[i]) y.segment<3>(3 * i) = o + rotate_about(at(static_cast<int>(i)) - o, axis, sign * d);
      if (std::fabs(con_residual(c, y)) < 1e-9) { x = y; break; }
    }
  }
  if (std::fabs(con_residual(c, x)) > 1e-8) throw Error("the scan coordinate could not be set");
  Molecule out = mol;
  set_coords(out, x);
  return out;
}

namespace {
}  // namespace

// H += k r r^T, where r is zero but for the atoms at: writing the whole matrix
// for every coordinate took longer than a semi-empirical energy.
void add_coordinate(Mat& H, double k, const Vec& r, const int* at, int nat) {
  for (int i = 0; i < nat; ++i)
    for (int j = 0; j < nat; ++j)
      H.block<3, 3>(3 * at[i], 3 * at[j]) += k * r.segment<3>(3 * at[i]) * r.segment<3>(3 * at[j]).transpose();
}

Mat lindh_hessian(const Molecule& mol) {
  const int N = static_cast<int>(mol.atoms.size());
  const Vec x = coords(mol);
  Mat H = Mat::Zero(3 * N, 3 * N);
  const double kr = 0.45, kphi = 0.15, ktau = 0.005, cut = 0.02;
  std::vector<std::vector<double>> w(N, std::vector<double>(N, 0.0));
  for (int a = 0; a < N; ++a)
    for (int b = 0; b < N; ++b)
      if (a != b && mol.atoms[a].Z != 0 && mol.atoms[b].Z != 0) w[a][b] = rho(mol, a, b);
  for (int a = 0; a < N; ++a)
    for (int b = a + 1; b < N; ++b) {
      if (w[a][b] == 0.0) continue;   // a dummy atom has no bonds
      const int at[2] = {a, b};
      const Vec r = b_row(x, distance, at, 2);
      add_coordinate(H, kr * w[a][b], r, at, 2);
    }
  for (int b = 0; b < N; ++b)
    for (int a = 0; a < N; ++a)
      for (int c = a + 1; c < N; ++c) {
        if (a == b || c == b) continue;
        const double wt = w[a][b] * w[b][c];
        if (wt < cut) continue;
        const int at[3] = {a, b, c};
        const double th = angle(x, at);
        if (std::sin(th) < 0.05) continue;  // linear: the angle has no gradient
        const Vec r = b_row(x, angle, at, 3);
        add_coordinate(H, kphi * wt, r, at, 3);
      }
  double wmax = 0;
  for (const auto& row : w)
    for (double v : row) wmax = std::max(wmax, v);
  for (int b = 0; b < N; ++b)
    for (int c = 0; c < N; ++c) {
      if (b >= c || w[b][c] * wmax * wmax < cut) continue;  // no torsion about b-c counts
      for (int a = 0; a < N; ++a)
        for (int d = 0; d < N; ++d) {
          if (a == b || a == c || d == b || d == c || a == d) continue;
          const double wt = w[a][b] * w[b][c] * w[c][d];
          if (wt < cut) continue;
          const int at[4] = {a, b, c, d};
          if (std::sin(angle(x, at)) < 0.05 || std::sin(angle(x, at + 1)) < 0.05) continue;
          const Vec r = b_row(x, dihedral, at, 4);
          add_coordinate(H, ktau * wt, r, at, 4);
        }
    }
  return H;
}

OptResult optimize_geometry(const Molecule& start, const OptOptions& opt,
                            const std::function<OptEval(const Molecule&)>& eval,
                            const std::function<void(const OptStep&)>& on_step) {
  const int n = 3 * static_cast<int>(start.atoms.size());
  Molecule mol = start;
  Vec x = coords(mol);
  OptResult res;

  // Constraints without a value keep the starting one; the others are
  // imposed on the starting geometry before the first energy.
  std::vector<GeoConstraint> cons = opt.constraints;
  for (auto& c : cons)
    if (c.kind != GeoConstraint::Fix && !c.has_value) c.value = con_value(c, x);
  const std::vector<bool> fix = fixed_atoms(mol, cons);
  const bool constrained = !cons.empty() || std::count(fix.begin(), fix.end(), true) > 0;
  const bool any_fixed = std::count(fix.begin(), fix.end(), true) > 0;
  if (constrained) {
    restore_constraints(x, cons, fix);
    set_coords(mol, x);
  }
  // Space of allowed steps at x.
  auto step_space = [&](const Vec& xx) {
    return constrained ? constrained_space(xx, constraint_rows(xx, cons, fix), !any_fixed) : vibrational_space(xx);
  };

  // Model Hessian, made positive definite in the vibrational space.
  Mat H = Mat::Zero(n, n);
  auto model_hessian = [&] {
    const Mat Q = step_space(x);
    if (Q.cols() == 0) return;   // a diatomic with its bond held has no free coordinate
    Eigen::SelfAdjointEigenSolver<Mat> es(Q.transpose() * lindh_hessian(mol) * Q);
    Vec ev = es.eigenvalues().cwiseMax(opt.min_curvature).cwiseMin(1.5);
    H = Q * es.eigenvectors() * ev.asDiagonal() * es.eigenvectors().transpose() * Q.transpose();
  };
  auto bfgs = [&](const Vec& sp, const Vec& yp) {
    const double ys = yp.dot(sp);
    const Vec Hs = H * sp;
    const double sHs = sp.dot(Hs);
    if (ys > 1e-8 * sp.norm() * yp.norm() && sHs > 0) H += yp * yp.transpose() / ys - Hs * Hs.transpose() / sHs;
  };
  std::deque<std::pair<Vec, Vec>> updates;   // the last hessian_memory of them
  model_hessian();

  OptEval cur = eval(mol);
  res.evaluations = 1;
  double trust = opt.trust, last_energy = 0;
  bool have_prev = false, reported = false;
  Vec g = Eigen::Map<const Vec>(cur.grad.data(), n);

  for (;;) {
    // Step from the current point: RFO in the vibrational space.
    const Mat Q = step_space(x);
    const Mat Hq = Q.transpose() * H * Q;
    const Vec gq = Q.transpose() * g;
    const int m = static_cast<int>(gq.size());
    Vec s = Vec::Zero(n);
    if (m > 0) {
      Mat A = Mat::Zero(m + 1, m + 1);
      A.topLeftCorner(m, m) = Hq;
      A.topRightCorner(m, 1) = gq;
      A.bottomLeftCorner(1, m) = gq.transpose();
      Eigen::SelfAdjointEigenSolver<Mat> es(A);
      const Vec v = es.eigenvectors().col(0);
      Vec sq = (std::fabs(v(m)) > 1e-10) ? Vec(v.head(m) / v(m)) : Vec(-Hq.inverse() * gq);
      if (sq.norm() > trust) sq *= trust / sq.norm();
      s = Q * sq;
    }

    OptStep st;
    st.index = res.evaluations;
    st.mol = mol;
    st.energy = cur.energy;
    st.scf_iterations = cur.scf_iterations;
    st.scf_converged = cur.scf_converged;
    st.grad = cur.grad;
    // The net force and torque (grid noise in the gradient) and the part the
    // constraints absorb cannot be relaxed by any step, so they do not count.
    const Vec gc = Q * (Q.transpose() * g);
    st.max_grad = gc.cwiseAbs().maxCoeff();
    st.rms_grad = std::sqrt(gc.squaredNorm() / n);
    st.max_step = s.cwiseAbs().maxCoeff();
    st.rms_step = std::sqrt(s.squaredNorm() / n);
    st.d_energy = have_prev ? cur.energy - last_energy : 0.0;
    const bool conv = st.max_grad <= opt.max_grad && st.rms_grad <= opt.rms_grad && st.max_step <= opt.max_step &&
                      st.rms_step <= opt.rms_step && (!have_prev || std::fabs(st.d_energy) <= opt.d_energy);
    const double f = opt.gradient_suffices;
    const bool relaxed = f > 0 && have_prev && st.max_grad <= f * opt.max_grad && st.rms_grad <= f * opt.rms_grad &&
                         std::fabs(st.d_energy) <= 0.5 * opt.d_energy;
    if (!reported) { if (on_step) on_step(st); reported = true; }
    res.mol = mol;
    res.grad = cur.grad;
    res.energy = cur.energy;
    if (conv || relaxed) { res.converged = true; break; }
    if (res.evaluations >= opt.max_steps) break;

    // Try the step.
    Molecule trial = mol;
    Vec xt = x + s;
    if (constrained) {
      restore_constraints(xt, cons, fix);
      s = xt - x;
    }
    set_coords(trial, xt);
    OptEval ev = eval(trial);
    ++res.evaluations;
    const Vec gt = Eigen::Map<const Vec>(ev.grad.data(), n);
    const double dE = ev.energy - cur.energy, pred = g.dot(s) + 0.5 * s.dot(H * s);

    // BFGS update with the rigid-body part removed.
    {
      const Mat P = Q * Q.transpose();
      const Vec sp = P * s, yp = P * (gt - g);
      bfgs(sp, yp);
      if (opt.hessian_memory > 0) {
        updates.emplace_back(sp, yp);
        if (static_cast<int>(updates.size()) > opt.hessian_memory) updates.pop_front();
      }
    }

    if (dE > 1e-8 && trust > 1e-3) {   // the energy went up: retry from the same point, shorter
      trust = std::max(0.5 * s.norm(), 1e-3);
      continue;
    }
    const double ratio = pred < -1e-12 ? dE / pred : 1.0;
    if (ratio > 0.75 && s.norm() > 0.8 * trust) trust = std::min(2 * trust, opt.trust_max);
    else if (ratio < 0.25) trust = std::max(0.5 * s.norm(), 1e-3);
    last_energy = cur.energy;
    have_prev = true;
    reported = false;
    mol = trial;
    x = xt;
    cur = ev;
    g = gt;
    if (opt.hessian_memory > 0) {
      model_hessian();
      for (const auto& u : updates) bfgs(u.first, u.second);
    }
  }
  return res;
}

OptResult optimize_ts(const Molecule& start, const OptOptions& opt,
                      const std::function<OptEval(const Molecule&)>& eval,
                      const std::function<Mat(const Molecule&)>& hessian,
                      const std::function<void(const OptStep&)>& on_step) {
  const int n = 3 * static_cast<int>(start.atoms.size());
  Molecule mol = start;
  Vec x = coords(mol);
  OptResult res;
  OptEval cur = eval(mol);
  res.evaluations = 1;
  Mat H = hessian(mol);
  H = 0.5 * (H + H.transpose());
  Vec g = Eigen::Map<const Vec>(cur.grad.data(), n);
  // The quadratic model near a saddle holds for shorter steps than in a well,
  // and an overshoot uphill is not undone by the energy as it is downhill.
  const double trust_max = std::min(opt.trust_max, 0.3);
  double trust = std::min(opt.trust, trust_max), last_energy = 0;
  bool have_prev = false;
  Vec mode_prev;   // Cartesian vector of the mode followed at the previous step
  bool was_negative = false;   // the followed mode has had negative curvature
  int since_hessian = 0, rejected = 0;
  bool retry = false;   // the last trial was turned down; the state is unchanged
  bool fresh = true;    // H was computed at the current geometry

  for (;;) {
    const Mat Q = vibrational_space(x);
    const int m = static_cast<int>(Q.cols());
    Vec s = Vec::Zero(n);
    Vec mode_now;
    // Updates cannot be trusted once the model has no negative curvature left:
    // it no longer describes a saddle point, so compute the Hessian again.
    if (m > 0 && !fresh && Eigen::SelfAdjointEigenSolver<Mat>(Q.transpose() * H * Q).eigenvalues()(0) > -1e-3) {
      H = hessian(mol);
      H = 0.5 * (H + H.transpose());
      fresh = true;
      since_hessian = 0;
    }
    if (m > 0) {
      Eigen::SelfAdjointEigenSolver<Mat> es(Q.transpose() * H * Q);
      const Vec e = es.eigenvalues();
      const Mat V = es.eigenvectors();
      const Vec F = V.transpose() * (Q.transpose() * g);
      // The walk must not hop between modes: follow the one that looks most
      // like the previous step's.
      int k = 0;
      if (mode_prev.size() == 0 && opt.ts_mode > 0) {
        if (opt.ts_mode > m) throw Error("ts_mode " + std::to_string(opt.ts_mode) + " is beyond the " + std::to_string(m) + " vibrational modes");
        k = opt.ts_mode - 1;
      } else if (mode_prev.size() == 0 && opt.has_ts_follow) {
        const GeoConstraint& c = opt.ts_follow;
        double (*f)(const Vec&, const int*) = c.kind == GeoConstraint::Bond ? distance : c.kind == GeoConstraint::Angle ? angle : dihedral;
        const Vec b = b_row(x, f, c.atoms, c.kind == GeoConstraint::Bond ? 2 : c.kind == GeoConstraint::Angle ? 3 : 4);
        double best = -1;
        for (int i = 0; i < m; ++i) {
          const double ov = std::fabs(b.dot(Q * V.col(i)));
          if (ov > best) { best = ov; k = i; }
        }
      } else if (mode_prev.size() == 0 && opt.ts_direction.size() == n) {
        const Vec t = V.transpose() * (Q.transpose() * opt.ts_direction);
        // The top of a path has negative curvature along it, so a mode of
        // negative curvature with a fair share of the direction goes before a
        // stiff vibration that happens to overlap more.
        double best = -1, best_neg = 0.2 * t.norm();
        int kneg = -1;
        for (int i = 0; i < m; ++i) {
          const double ov = std::fabs(t(i));
          if (ov > best) { best = ov; k = i; }
          if (e(i) < 0 && ov > best_neg) { best_neg = ov; kneg = i; }
        }
        if (kneg >= 0) k = kneg;
      } else if (mode_prev.size() > 0) {
        double best = -1;
        int kb = 0;
        for (int i = 0; i < m; ++i) {
          const double ov = std::fabs(mode_prev.dot(Q * V.col(i)));
          if (ov > best) { best = ov; kb = i; }
        }
        // A mode that no longer resembles the previous one means the surface
        // has changed under the walk; the lowest mode is the safe choice then.
        k = best > 0.5 ? kb : 0;
        // Overlap can also hand the walk from the reaction mode to a stiff
        // vibration; climbing that leads away from every saddle point.
        if (was_negative && e(k) > 0 && e(0) < 0) k = 0;
      }
      was_negative = was_negative || e(k) < 0;
      mode_now = Q * V.col(k);
      Vec sq = Vec::Zero(m);
      const double lp = 0.5 * e(k) + 0.5 * std::sqrt(e(k) * e(k) + 4 * F(k) * F(k));
      if (std::fabs(e(k) - lp) > 1e-12) sq(k) = -F(k) / (e(k) - lp);
      // Downhill along the others: lowest root of their augmented Hessian.
      if (m > 1) {
        Mat A = Mat::Zero(m, m);
        Vec ev(m - 1), Fo(m - 1);
        for (int i = 0, j = 0; i < m; ++i)
          if (i != k) { ev(j) = e(i); Fo(j) = F(i); ++j; }
        A.topLeftCorner(m - 1, m - 1) = ev.asDiagonal();
        A.topRightCorner(m - 1, 1) = Fo;
        A.bottomLeftCorner(1, m - 1) = Fo.transpose();
        const double ln = Eigen::SelfAdjointEigenSolver<Mat>(A).eigenvalues()(0);
        for (int i = 0; i < m; ++i)
          if (i != k && std::fabs(e(i) - ln) > 1e-12) sq(i) = -F(i) / (e(i) - ln);
      }
      Vec sc = V * sq;
      if (sc.norm() > trust) sc *= trust / sc.norm();
      s = Q * sc;
    }

    if (!retry) {
      OptStep st;
      st.index = res.evaluations;
      st.mol = mol;
      st.energy = cur.energy;
      st.scf_iterations = cur.scf_iterations;
      st.scf_converged = cur.scf_converged;
      st.grad = cur.grad;
      const Vec gc = Q * (Q.transpose() * g);   // no net force or torque
      st.max_grad = gc.cwiseAbs().maxCoeff();
      st.rms_grad = std::sqrt(gc.squaredNorm() / n);
      st.max_step = s.cwiseAbs().maxCoeff();
      st.rms_step = std::sqrt(s.squaredNorm() / n);
      st.d_energy = have_prev ? cur.energy - last_energy : 0.0;
      const bool conv = st.max_grad <= opt.max_grad && st.rms_grad <= opt.rms_grad && st.max_step <= opt.max_step &&
                        st.rms_step <= opt.rms_step && (!have_prev || std::fabs(st.d_energy) <= opt.d_energy);
      if (on_step) on_step(st);
      res.mol = mol;
      res.grad = cur.grad;
      res.energy = cur.energy;
      if (conv) { res.converged = true; break; }
    }
    if (res.evaluations >= opt.max_steps) break;

    Molecule trial = mol;
    const Vec xt = x + s;
    set_coords(trial, xt);
    OptEval ev = eval(trial);
    ++res.evaluations;
    const Vec gt = Eigen::Map<const Vec>(ev.grad.data(), n);
    const double dE = ev.energy - cur.energy, pred = g.dot(s) + 0.5 * s.dot(H * s);

    // The model has the wrong sign: the step went somewhere it does not
    // describe.  Try again from here with a shorter step; after a few
    // refusals in a row take the step anyway so the search cannot stall.
    if (pred * dE < 0 && std::fabs(dE) > 1e-4 && rejected < 3) {
      ++rejected;
      retry = true;
      trust = std::max(0.25 * s.norm(), 1e-2);
      continue;
    }
    rejected = 0;
    retry = false;

    if (opt.ts_hessian_every > 0 && ++since_hessian >= opt.ts_hessian_every) {
      H = hessian(trial);
      H = 0.5 * (H + H.transpose());
      since_hessian = 0;
      fresh = true;
    } else {
      fresh = false;
      // Bofill: Murtagh-Sargent where it is accurate, Powell-symmetric-Broyden
      // otherwise; neither forces positive curvature, which a saddle point needs.
      const Mat P = Q * Q.transpose();
      const Vec sp = P * s, xi = P * (gt - g) - H * sp;
      const double ss = sp.squaredNorm(), xs = xi.dot(sp), xx = xi.squaredNorm();
      if (ss > 1e-14 && xx > 1e-20) {
        const double phi = xs * xs / (xx * ss);
        if (std::fabs(xs) > 1e-14) H += phi * (xi * xi.transpose() / xs);
        H += (1 - phi) * ((xi * sp.transpose() + sp * xi.transpose()) / ss - xs * (sp * sp.transpose()) / (ss * ss));
      }
    }

    // The energy has no direction here, so the model is judged by how well it
    // predicted the change, and every step is taken.
    const double ratio = std::fabs(pred) > 1e-12 ? dE / pred : 1.0;
    if (ratio < 0.25 || ratio > 4.0) trust = std::max(0.5 * s.norm(), 1e-2);
    else if (ratio > 0.75 && ratio < 1.33 && s.norm() > 0.8 * trust) trust = std::min(2 * trust, trust_max);
    last_energy = cur.energy;
    have_prev = true;
    mode_prev = mode_now;
    mol = trial;
    x = xt;
    cur = ev;
    g = gt;
  }
  return res;
}

}  // namespace qm
