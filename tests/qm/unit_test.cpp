// qm_unit: checks of the pieces that have an independent answer.
//  * Lebedev rules integrate monomials exactly (analytic values);
//  * AO values on the grid, integrated pairwise, reproduce libcint's overlap
//    matrix (two independent routes to <i|j>: quadrature and libcint);
//  * AO gradients and second derivatives agree with finite differences;
//  * model Hessians give the closed-form frequency and IR intensity, rotational
//    symmetry numbers of standard molecules, and the Sackur-Tetrode entropy.
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iostream>
#include "ao.hpp"
#include "basis.hpp"
#include "ecp.hpp"
#include "grid.hpp"
#include "gradient.hpp"
#include "hessian.hpp"
#include "kernels.hpp"
#include "scf.hpp"
#include "integrals.hpp"
#include "irc.hpp"
#include "localise.hpp"
#include "solvent.hpp"
#include "vibration.hpp"
#include "xc.hpp"
#include "tscheck.hpp"
#include <array>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace qm;

static int fails = 0;
static bool check(bool ok, const std::string& what, double val = 0) {
  std::cout << (ok ? "ok    " : "FAIL  ") << what << "  " << val << "\n";
  if (!ok) ++fails;
  return ok;
}

// Every kernel set of this build against plain loops, sizes around the
// vector and block widths included.
static void check_kernels(const Kernels& K) {
  const std::string name = std::string("kernels ") + K.name + ": ";
  unsigned seed = 1;
  auto rnd = [&] { seed = seed * 1103515245u + 12345u; return ((seed >> 8) % 20001) / 10000.0 - 1.0; };
  if (K.gemm) {
    double worst = 0;
    int cases = 0;
    for (int m : {1, 7, 8, 9, 109, 131})
      for (int n : {1, 5, 6, 7, 97})
        for (int k : {1, 4, 69, 257, 300})
          for (int trans : {0, 1}) {
            const int ra = trans ? k : m, ca = trans ? m : k;
            std::vector<double> A(ra * ca), B(k * n), C(m * n, 7.0);
            for (double& x : A) x = rnd();
            for (double& x : B) x = rnd();
            K.gemm(trans, m, n, k, A.data(), ra, B.data(), k, C.data(), m);
            for (int j = 0; j < n; ++j)
              for (int i = 0; i < m; ++i) {
                double r = 0;
                for (int l = 0; l < k; ++l) r += (trans ? A[l + ra * i] : A[i + ra * l]) * B[l + k * j];
                worst = std::max(worst, std::fabs(r - C[i + m * j]));
              }
            ++cases;
          }
    check(worst < 1e-12 && cases == 300, name + "matrix products", worst);
  }
  {
    double r2[kMaxPoints], e[kMaxPoints], worst = 0;
    for (double a : {0.05, 1.3, 8000.0}) {
      for (int i = 0; i < kMaxPoints; ++i) r2[i] = i * i * 0.0137;
      K.gauss(kMaxPoints, a, r2, e);
      for (int i = 0; i < kMaxPoints; ++i) {
        const double x = std::exp(-a * r2[i]);
        worst = std::max(worst, x > 1e-300 ? std::fabs(e[i] / x - 1) : std::fabs(e[i]));
      }
    }
    check(worst < 2e-13, name + "exponential (relative)", worst);  // x of 700 carries 1e-13 itself
  }
  double worst = 0;
  for (int n : {1, 3, 8, 13, 109}) {
    const int nl = 11;
    std::vector<double> u(n * nl), p(4 * n * nl), a(4 * n), o(4 * n), c(n * nl);
    for (auto* v : {&u, &p, &a}) for (double& x : *v) x = rnd();
    const double *pp[4], *aa[4];
    double* oo[4];
    for (int k = 0; k < 4; ++k) { pp[k] = &p[k * n * nl]; aa[k] = &a[k * n]; oo[k] = &o[k * n]; }
    for (int np : {1, 3, 4}) {
      K.rowdots(n, nl, u.data(), np, pp, oo);
      K.combine(n, nl, np, pp, aa, c.data());
      for (int g = 0; g < n; ++g) {
        for (int k = 0; k < np; ++k) {
          double r = 0;
          for (int m = 0; m < nl; ++m) r += u[g + n * m] * pp[k][g + n * m];
          worst = std::max(worst, std::fabs(r - oo[k][g]));
        }
        for (int m = 0; m < nl; ++m) {
          double r = 0;
          for (int k = 0; k < np; ++k) r += aa[k][g] * pp[k][g + n * m];
          worst = std::max(worst, std::fabs(r - c[g + n * m]));
        }
      }
    }
  }
  check(worst < 1e-13, name + "row sums and combinations", worst);
}

// Reads the library on its own: every .BAS with a .POT of its name or on its
// line of the index ECPOrbital, and every element that .POT lists.
static void valence_only_sets(const std::string& dir) {
  auto key = [](std::string f) {
    for (auto& c : f) c = c == '_' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return f;
  };
  std::map<std::string, std::string> bas, pot;  // by key, without the ending
  std::set<std::pair<std::string, std::string>> pairs;
  DIR* d = opendir(dir.c_str());
  while (dirent* e = d ? readdir(d) : nullptr) {
    const std::string f = e->d_name;
    if (f.size() < 5) continue;
    const std::string stem = f.substr(0, f.size() - 4), end = f.substr(f.size() - 4);
    if (end == ".BAS") bas[key(stem)] = stem;
    if (end == ".POT") pot[key(stem)] = f;
  }
  if (d) closedir(d);
  for (const auto& p : pot)
    if (bas.count(p.first)) pairs.insert({bas[p.first], p.second});
  std::ifstream index(dir + "/ECPOrbital");
  std::string line, w;
  while (std::getline(index, line)) {
    if (line.compare(0, 6, "files=") != 0) continue;
    std::istringstream words(line.substr(6));
    std::vector<std::string> sets, pots;
    while (words >> w) (w.find(".POT") == std::string::npos ? sets : pots).push_back(w);
    for (const auto& s : sets)
      for (const auto& p : pots)
        if (bas.count(key(s.substr(0, s.size() - 4)))) pairs.insert({bas[key(s.substr(0, s.size() - 4))], p});
  }
  BasisLibrary lib(dir);
  int used = 0, refused = 0;
  std::string silent;
  for (const auto& p : pairs) {
    std::ifstream in(dir + "/" + p.second);
    while (std::getline(in, line)) {
      if (line.compare(0, 5, "atom=") != 0 || line.find(" ncore=0 ") != std::string::npos) continue;
      const std::string sym = line.substr(5, line.find(' ') - 5);
      int Z = 0;
      for (int z = 1; z <= 86; ++z)
        if (sym == element_symbol(z)) Z = z;
      try { if (!Z || lib.shells(p.first, Z).empty()) continue; } catch (const std::exception&) { continue; }
      try {
        if (lib.ecp(p.first, Z)) ++used;
        else silent += " " + p.first + "/" + sym;
      } catch (const std::exception&) { ++refused; }
    }
  }
  check(silent.empty(), "no element of a valence-only set without its potential:" + silent);
  check(used > 1000, "potentials found for " + std::to_string(used) + " elements of the sets, " + std::to_string(refused) + " refused");
}

// The semilocal part against closed forms: one function on the potential's own
// atom, c r^(n-2) exp(-z r^2) from diffuse to very steep.
void semilocal_closed_forms(const std::string& bdir) {
  for (int l = 0; l < 2; ++l)
    for (int n = 0; n < 3; ++n) {
      double worst = 0;
      std::string at;
      for (double z : {0.05, 1.0, 50.0, 5000.0, 1e6, 1e8}) {
        const double a = 1, p = 2 * a + z, c = 10000;
        BasisLibrary lib(bdir);
        ShellDef s;
        s.l = l;
        s.exps = {a};
        s.coefs = {1.0};
        lib.set_explicit(4, {s});
        EcpDef e;
        e.ncore = 2;
        e.local.push_back({2, 1.0, 0.0});
        e.semilocal[l].push_back({n, z, c});
        lib.set_explicit_ecp(4, e);
        Molecule m;
        Atom be;
        be.Z = 4;
        m.atoms.push_back(be);
        const Mat V = ecp_matrix(Basis(m, lib, "test", true));
        // <r^(n-2) exp(-z r^2)> of r^l exp(-a r^2).
        const double k = l + 1.5, q = k + 0.5 * n - 1;
        const double want = c * std::tgamma(q) / std::tgamma(k) * std::pow(2 * a, k) / std::pow(p, q);
        for (int i = 0; i < V.rows(); ++i) {
          const double off = std::fabs(V(i, i) / want - 1);
          if (off > worst) worst = off, at = ", worst for the exponent " + std::to_string(z);
        }
      }
      check(worst < 1e-7, "semilocal potential r^" + std::to_string(n - 2) + ", l = " + std::to_string(l) +
                          ": relative error " + std::to_string(worst) + at);
    }
}

// A set whose potential file is gone is refused, not run with all electrons.
void missing_potential(const std::string& work) {
  const std::string dir = work + "/qm_unit_basis";
  mkdir(dir.c_str(), 0755);
  std::ofstream(dir + "/test.BAS") << "atom=Be\ncontraction shell=S num_primitives=1 num_coefficients=1\n1.0 1.0\n";
  std::ofstream(dir + "/ECPOrbital") << "name= test\nfiles= test.BAS missing.POT\natoms= Be\natoms= Be\n";
  BasisLibrary lib(dir);
  std::string said;
  bool there = false;
  try { there = !lib.shells("test", 4).empty(); } catch (const std::exception& e) { said = e.what(); }
  check(there, "the set without its potential file is read " + said);
  said.clear();
  try { lib.ecp("test", 4); } catch (const std::exception& e) { said = e.what(); }
  check(said.find("missing.POT") != std::string::npos, "and refused, by the file's name");
  std::remove((dir + "/test.BAS").c_str());
  std::remove((dir + "/ECPOrbital").c_str());
  rmdir(dir.c_str());
}

// Second derivatives of the Becke shares against differences of the first ones.
static void check_partition() {
  Molecule m;
  const int Zs[4] = {35, 9, 1, 6};
  const double x[4][3] = {{0, 0, 0}, {3.2, 0.3, -0.2}, {-1.0, 2.6, 0.4}, {0.5, -1.4, 3.1}};
  for (int a = 0; a < 4; ++a) {
    Atom at;
    at.Z = Zs[a];
    for (int k = 0; k < 3; ++k) at.x[k] = x[a][k];
    m.atoms.push_back(at);
  }
  double worst = 0, largest = 0;
  const double off[3][3] = {{0.9, 0.5, 0.3}, {-0.4, 1.3, 0.8}, {1.5, -0.2, 0.7}};
  for (int A = 0; A < 4; ++A)
    for (const auto& o : off) {
      auto first = [&](const Molecule& mm, double* g, Mat* H) {  // of the share itself
        double p[3];
        for (int k = 0; k < 3; ++k) p[k] = mm.atoms[A].x[k] + o[k];
        BeckePartition b(mm);
        const double s = b.share(A, p);
        std::fill(g, g + 12, 0.0);
        b.add_log_gradient(A, p, s, g);
        if (!H) return;
        double l[12];
        *H = Mat::Zero(12, 12);
        const double one = 1;
        b.add_hessian(A, 1, p, &one, &s, l, H->data());
        for (int i = 0; i < 12; ++i) worst = std::max(worst, std::fabs(s * l[i] - g[i]));
      };
      Mat H;
      double g[12], gp[12], gm[12];
      first(m, g, &H);
      largest = std::max(largest, H.cwiseAbs().maxCoeff());
      for (int q = 0; q < 12; ++q) {
        const double h = 1e-4;
        Molecule mm = m;
        mm.atoms[q / 3].x[q % 3] += h;
        first(mm, gp, nullptr);
        mm.atoms[q / 3].x[q % 3] -= 2 * h;
        first(mm, gm, nullptr);
        for (int i = 0; i < 12; ++i) worst = std::max(worst, std::fabs((gp[i] - gm[i]) / (2 * h) - H(i, q)));
      }
    }
  check(largest > 0.1 && worst < 1e-6, "second derivatives of the grid weights", worst);
}

// f with its derivatives by two variables and by both
struct Dual2 { double f, a, b, ab; };
static Dual2 operator+(Dual2 x, Dual2 y) { return {x.f + y.f, x.a + y.a, x.b + y.b, x.ab + y.ab}; }
static Dual2 operator*(double c, Dual2 x) { return {c * x.f, c * x.a, c * x.b, c * x.ab}; }
static Dual2 operator*(Dual2 x, Dual2 y) {
  return {x.f * y.f, x.a * y.f + x.f * y.a, x.b * y.f + x.f * y.b, x.ab * y.f + x.a * y.b + x.b * y.a + x.f * y.ab};
}
static Dual2 of(Dual2 x, double f, double d, double dd) { return {f, d * x.a, d * x.b, d * x.ab + dd * x.a * x.b}; }
static Dual2 inverse(Dual2 x) { return of(x, 1 / x.f, -1 / (x.f * x.f), 2 / (x.f * x.f * x.f)); }
static Dual2 root(Dual2 x) { const double r = std::sqrt(x.f); return of(x, r, 0.5 / r, -0.25 / (r * x.f)); }

// The batched, screened derivatives of the grid weights against a plain sum
// over points, atoms and pairs of coordinates.  One element: no size adjustment.
static void check_partition_sum() {
  const int na = 9, n = 40, n3 = 3 * na, A = 4;
  Molecule m;
  for (int a = 0; a < na; ++a) {
    Atom at;
    at.Z = 6;
    at.x[0] = 2.3 * a; at.x[1] = a % 2 ? 1.6 : 0.1 * a; at.x[2] = 0.3 * (a % 3);
    m.atoms.push_back(at);
  }
  std::vector<double> xyz(3 * n), w(n), e(n);
  for (int g = 0; g < n; ++g) {
    const double r = 0.2 + 0.09 * g;
    const double u[3] = {std::sin(1.0 + g) * std::cos(2.4 * g), std::sin(1.0 + g) * std::sin(2.4 * g), std::cos(1.0 + g)};
    for (int c = 0; c < 3; ++c) xyz[3 * g + c] = m.atoms[A].x[c] + r * u[c];
    w[g] = 0.1 + 0.01 * g;
    e[g] = -std::exp(-0.3 * r);
  }
  Mat H = Mat::Zero(n3, n3), dw(n, n3), Hp = H, dwp = dw;
  BeckePartition(m).add_hessian(A, n, xyz.data(), w.data(), e.data(), dw.data(), H.data());
  for (int x = 0; x < n3; ++x)
    for (int y = 0; y < n3; ++y)
      for (int g = 0; g < n; ++g) {
        auto at = [&](int k, int c) {  // coordinate of atom k; k < 0: of the point
          const int q = 3 * (k < 0 ? A : k) + c;
          return Dual2{k < 0 ? xyz[3 * g + c] : m.atoms[k].x[c], double(q == x), double(q == y), 0};
        };
        auto distance = [&](int k, int l) {
          Dual2 s{0, 0, 0, 0};
          for (int c = 0; c < 3; ++c) { const Dual2 d = at(k, c) + -1.0 * at(l, c); s = s + d * d; }
          return root(s);
        };
        Dual2 sum{0, 0, 0, 0}, mine = sum, r[na];
        for (int i = 0; i < na; ++i) r[i] = distance(-1, i);
        for (int i = 0; i < na; ++i) {
          Dual2 P{1, 0, 0, 0};
          for (int j = 0; j < na; ++j) {
            if (j == i) continue;
            Dual2 nu = (r[i] + -1.0 * r[j]) * inverse(distance(i, j));
            for (int k = 0; k < 3; ++k) nu = 1.5 * nu + -0.5 * (nu * nu * nu);
            P = P * (Dual2{0.5, 0, 0, 0} + -0.5 * nu);
          }
          sum = sum + P;
          if (i == A) mine = P;
        }
        const Dual2 share = mine * inverse(sum);
        Hp(x, y) += w[g] * e[g] * share.ab / share.f;
        dwp(g, x) = w[g] * share.a / share.f;
      }
  const double big = Hp.cwiseAbs().maxCoeff(), off = std::max((H - Hp).cwiseAbs().maxCoeff(), (dw - dwp).cwiseAbs().maxCoeff());
  check(big > 0.1 && off < 1e-10 * std::max(1.0, big), "weight derivatives of many points against a plain sum", off);
}

// XC terms of the Hessian with batches that hold points of several atoms,
// against the sum over grids that hold the points of one atom each.
static void check_xc_hessian_sum(BasisLibrary& lib) {
  Molecule m;
  const double x[4][4] = {{6, 0, 0, -1.0}, {8, 0, 0, 1.28}, {1, 0, 1.77, -2.1}, {1, 0.05, -1.75, -2.08}};
  for (const auto& r : x) {
    Atom at;
    at.Z = static_cast<int>(r[0]);
    for (int c = 0; c < 3; ++c) at.x[c] = r[c + 1];
    m.atoms.push_back(at);
  }
  Basis b(m, lib, "sto-3g", 1);
  const ScfResult r = run_scf(b, m, ScfOptions());
  const int nb = b.nbf(), P = 12;
  const Grid all = make_grid(m, 20, 50);
  for (const char* name : {"b3lyp", "pbe", "svwn"}) {
    const FunctionalSpec f = functional_by_name(name);
    for (int ns = 1; ns <= 2; ++ns) {
      const std::vector<Mat> D = ns == 1 ? std::vector<Mat>{r.D_a + r.D_b} : std::vector<Mat>{r.D_a, 0.8 * r.D_b};
      using Terms = std::pair<Mat, std::vector<std::vector<Mat>>>;
      auto none = [&] { return Terms(Mat::Zero(P, P), std::vector<std::vector<Mat>>(ns, std::vector<Mat>(P, Mat::Zero(nb, nb)))); };
      Terms fast = none(), plain = none();
      XcIntegrator(b, f, all).hessian_terms(D, fast.first, fast.second);
      for (int a = 0; a < 4; ++a) {
        Grid one;
        for (size_t g = 0; g < all.size(); ++g)
          if (all.atom[g] == a) {
            one.x.push_back(all.x[g]); one.y.push_back(all.y[g]); one.z.push_back(all.z[g]);
            one.w.push_back(all.w[g]); one.atom.push_back(a);
          }
        XcIntegrator(b, f, one).hessian_terms(D, plain.first, plain.second);
      }
      double off = (fast.first - plain.first).cwiseAbs().maxCoeff();
      for (int s = 0; s < ns; ++s)
        for (int p = 0; p < P; ++p) off = std::max(off, (fast.second[s][p] - plain.second[s][p]).cwiseAbs().maxCoeff());
      check(plain.first.cwiseAbs().maxCoeff() > 0.1 && off < 1e-9,
            std::string("XC Hessian terms, all atoms' points together against atom by atom, ") + name + (ns == 2 ? ", two spins" : ""), off);
    }
  }
}

// NIST, Atomic Weights and Isotopic Compositions: one mass from each row.
static void check_isotope_masses() {
  const struct { int Z; double m; } want[] = {{37, 84.9117897379}, {46, 105.9034804}, {47, 106.9050916}, {50, 119.90220163}, {53, 126.9044719},
                                              {54, 131.9041550856}, {71, 174.9407752}, {78, 194.9647917}, {79, 196.96656879}, {82, 207.9766525},
                                              {86, 222.0175782}};
  double worst = 0;
  for (const auto& w : want) worst = std::max(worst, std::fabs(isotope_mass(w.Z) - w.m));
  bool rising = true;  // only Ar-K, Co-Ni, Se-Br and Te-I go down
  for (int Z = 2; Z <= 86; ++Z)
    if (isotope_mass(Z) < isotope_mass(Z - 1)) rising = rising && (Z == 19 || Z == 28 || Z == 35 || Z == 53);
  check(worst < 1e-9 && rising, "isotope masses up to radon", worst);
}

int main(int argc, char** argv) {
  check_isotope_masses();
  check_partition();
  check_partition_sum();
  check_kernels(kernels_base);
#ifdef ECCE_QM_AVX2
  __builtin_cpu_init();
  if (__builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma")) check_kernels(kernels_avx2);
#endif
  std::string bdir = argc > 1 ? argv[1] : "";
  BasisLibrary lib(bdir);
  check_xc_hessian_sum(lib);
  //  A valence-only set must bring its core potential or be refused, never run
  //  without it in silence.
  for (const char* bname : {"def2-SVP", "def2-TZVPP", "cc-pVTZ-PP", "LANL2TZ"}) {
    Molecule ag;
    Atom at;
    at.Z = 47;
    ag.atoms.push_back(at);
    std::string said;
    int core = 0, held = 0;
    try {
      Basis b(ag, lib, bname, true);
      if (b.ecps().count(0)) held = b.ecps().at(0).ncore;
      core = b.molecule().atoms[0].core;
    } catch (const std::exception& e) { said = e.what(); }
    check(said.empty() && held == 28 && core == 28, std::string("Ag has its potential of 28 electrons: ") + bname);
  }
  valence_only_sets(bdir);
  semilocal_closed_forms(bdir);
  missing_potential(".");
  check(lib.ecp("def2-SVP", 36) == nullptr, "Kr has no core potential in def2-SVP");
  check(!lib.shells("def2-SVP", 36).empty(), "Kr has an all-electron def2-SVP");

  // Lebedev: integral of x^2 y^2 z^2 over the unit sphere / 4pi = 1/105 (needs degree 6).
  {
    Molecule m;
    Atom a; a.Z = 1;
    m.atoms.push_back(a);
    for (int n : lebedev_sizes()) {
      if (n < 26) continue;  // degree >= 7
      Grid g = make_grid(m, 1, n, false);  // one radial shell: weights = 4 pi r^2 w_r * w_ang
      // recover the angular weights: normalise by their sum
      double s = 0, v = 0;
      for (size_t i = 0; i < g.size(); ++i) {
        double r = std::sqrt(g.x[i] * g.x[i] + g.y[i] * g.y[i] + g.z[i] * g.z[i]);
        double x = g.x[i] / r, y = g.y[i] / r, z = g.z[i] / r;
        s += g.w[i];
        v += g.w[i] * x * x * y * y * z * z;
      }
      check(std::fabs(v / s - 1.0 / 105.0) < 1e-14, "lebedev " + std::to_string(n) + " x2y2z2", v / s - 1.0 / 105.0);
    }
  }

  // AO overlap by quadrature vs libcint, and normalisation, on water.
  for (const char* bname : {"def2-SVP", "6-31G*", "STO-3G"}) {
    for (int sph : {1, 0}) {
      Molecule m;
      m.atoms = {{8, {0, 0, 0.2216}}, {1, {0, 1.4309, -0.8867}}, {1, {0, -1.4309, -0.8867}}};
      Basis b(m, lib, bname, sph);
      OneElectron oe = one_electron(b);
      Grid g = make_grid(m, 120, 590);
      std::vector<double> xyz(3 * g.size());
      for (size_t i = 0; i < g.size(); ++i) { xyz[3 * i] = g.x[i]; xyz[3 * i + 1] = g.y[i]; xyz[3 * i + 2] = g.z[i]; }
      AoValues ao;
      eval_ao(b, xyz.data(), static_cast<int>(g.size()), 1, ao);
      Mat W = Eigen::Map<Eigen::VectorXd>(g.w.data(), g.size());
      Mat S = ao.phi.transpose() * (W.asDiagonal() * ao.phi);
      double err = (S - oe.S).cwiseAbs().maxCoeff();
      check(err < 2e-6, std::string("overlap quadrature vs libcint ") + bname + (sph ? " sph" : " cart"), err);
      if (sph) {
        double dn = 0;
        for (int i = 0; i < b.nbf(); ++i) dn = std::max(dn, std::fabs(oe.S(i, i) - 1.0));
        check(dn < 1e-12, std::string("AO norm ") + bname, dn);
      }
      // gradient by central differences at a few points
      double gerr = 0;
      for (int p = 0; p < 20; ++p) {
        size_t i = (p * 7919) % g.size();
        double h = 1e-6, pt[3] = {g.x[i], g.y[i], g.z[i]};
        AoValues a0, ap, am;
        eval_ao(b, pt, 1, 1, a0);
        for (int c = 0; c < 3; ++c) {
          double q[3] = {pt[0], pt[1], pt[2]};
          q[c] += h; eval_ao(b, q, 1, 0, ap);
          q[c] -= 2 * h; eval_ao(b, q, 1, 0, am);
          Mat& an = c == 0 ? a0.dx : (c == 1 ? a0.dy : a0.dz);
          gerr = std::max(gerr, ((ap.phi - am.phi) / (2 * h) - an).cwiseAbs().maxCoeff());
        }
      }
      check(gerr < 1e-6, std::string("AO gradient vs finite difference ") + bname, gerr);
      // second derivatives (DFT gradients) by differences of the gradients, relative to the largest
      double herr = 0;
      for (int p = 0; p < 20; ++p) {
        size_t i = (p * 7919) % g.size();
        double h = 1e-6, pt[3] = {g.x[i], g.y[i], g.z[i]};
        AoValues a0, ap, am;
        eval_ao(b, pt, 1, 2, a0);
        const double scale = std::max(1.0, a0.dxx.cwiseAbs().maxCoeff());
        for (int c = 0; c < 3; ++c) {
          double q[3] = {pt[0], pt[1], pt[2]};
          q[c] += h; eval_ao(b, q, 1, 1, ap);
          q[c] -= 2 * h; eval_ao(b, q, 1, 1, am);
          const Mat* row[3] = {c == 0 ? &a0.dxx : c == 1 ? &a0.dxy : &a0.dxz,
                               c == 0 ? &a0.dxy : c == 1 ? &a0.dyy : &a0.dyz,
                               c == 0 ? &a0.dxz : c == 1 ? &a0.dyz : &a0.dzz};
          const Mat* gp[3] = {&ap.dx, &ap.dy, &ap.dz};
          const Mat* gm[3] = {&am.dx, &am.dy, &am.dz};
          for (int d = 0; d < 3; ++d)
            herr = std::max(herr, ((*gp[d] - *gm[d]) / (2 * h) - *row[d]).cwiseAbs().maxCoeff() / scale);
        }
      }
      check(herr < 1e-6, std::string("AO second derivatives vs finite difference ") + bname, herr);
    }
  }
  // An ion's dipole depends on the origin (#746).  CN-, STO-3G: the reported
  // dipole is the electronic dipole from the density plus the nuclear charges,
  // shifted by mu' = mu - q R to the centre of mass (masses 12 and 14.003074),
  // formed here from the one-electron matrices; moving the molecule 10 A along
  // z must not change it, while the coordinate-origin dipole does.
  {
    Molecule cn;
    cn.charge = -1;
    cn.atoms = {{6, {0, 0, 0.0}}, {7, {0, 0, 2.2}}};
    ScfOptions so;
    Basis b(cn, lib, "STO-3G", 1);
    const ScfResult r = run_scf(b, cn, so);
    OneElectron oe = one_electron(b);
    const double mC = 12.0, mN = 14.003074, zc = 2.2 * mN / (mC + mN);
    double mu_z = 6 * 0.0 + 7 * 2.2 - ((r.D_a + r.D_b).array() * oe.dip[2].array()).sum();
    mu_z -= cn.charge * zc;
    check(std::abs(r.dipole_rep[2] - mu_z) < 1e-9, "CN-: dipole about the centre of mass (hand shift mu - qR)",
          r.dipole_rep[2] - mu_z);
    check(r.dipole_origin_kind == "centre_of_mass" && std::abs(r.dipole_origin[2] - zc) < 1e-9,
          "CN-: reported origin is the centre of mass", r.dipole_origin[2]);
    Molecule cn2 = cn;
    for (auto& a : cn2.atoms) a.x[2] += 10.0 / 0.529177210903;
    Basis b2(cn2, lib, "STO-3G", 1);
    const ScfResult r2 = run_scf(b2, cn2, so);
    check(std::abs(r2.dipole_rep[2] - r.dipole_rep[2]) < 1e-6, "CN-: centre-of-mass dipole unchanged by a 10 A shift",
          r2.dipole_rep[2] - r.dipole_rep[2]);
    check(std::abs(r2.dipole[2] - r.dipole[2]) > 1.0, "CN-: coordinate-origin dipole does move with the molecule",
          r2.dipole[2] - r.dipole[2]);
    std::cout << "CN- STO-3G dipole about COM (D): " << r.dipole_rep[2] * 2.541746 << "\n";
  }

  // Vibrations.  A diatomic with a given Hessian and dipole derivative has
  // closed-form answers: nu = 5140.487 sqrt(k/mu) cm-1 for k in hartree/bohr^2
  // and mu in amu, and I = 974.88 (dmu/dQ)^2 km/mol for dmu/dQ in e/sqrt(amu).
  {
    Molecule m;
    for (double z : {0.0, 1.4}) { Atom a; a.Z = 1; a.x[2] = z; m.atoms.push_back(a); }
    const double k = 0.37, q = 0.1, mH = isotope_mass(1);
    Derivatives d;
    d.hessian = Mat::Zero(6, 6);
    d.hessian(2, 2) = d.hessian(5, 5) = k;
    d.hessian(2, 5) = d.hessian(5, 2) = -k;
    d.dmu = Mat::Zero(3, 6);
    d.dmu(2, 2) = q;
    d.dmu(2, 5) = -q;
    VibResult v = analyse_vibrations(m, d);
    const double nu = 5140.487 * std::sqrt(k / (mH / 2));
    check(v.ntransrot == 5 && v.freq.size() == 1, "H2 model: 5 translations/rotations, one vibration", v.freq.size());
    check(std::fabs(v.freq[0] / nu - 1) < 1e-4, "H2 model: frequency", v.freq[0] - nu);
    const double ir = 974.88 * 2 * q * q / mH;
    check(std::fabs(v.ir[0] / ir - 1) < 1e-3, "H2 model: IR intensity", v.ir[0] - ir);
    check(rotational_symmetry_number(m) == 2, "H2 symmetry number 2");
    // translations and rotations of the model Hessian come out at zero
    check(std::fabs(v.residual.front()) < 1e-3 && std::fabs(v.residual.back()) < 1e-3, "H2 model: TR residual", v.residual.back());
  }

  // A linear molecule stays linear however it lies: near a coordinate axis the
  // rotations about x, y and z are nearly dependent.  Atoms 1e-5 bohr off the
  // axis are rounding, 0.03 bohr (a bend of 1.5 degrees) is not.
  {
    bool linear = true, bent = true;
    for (int axis = 0; axis < 3; ++axis)
      for (double tilt : {0.0, 1e-6, 1e-4, 2e-3, 0.05, 0.6})
        for (double off : {0.0, 1e-9, 1e-5, 0.03}) {
          Molecule m;
          for (int k = -1; k <= 1; ++k) {
            Atom a; a.Z = k ? 8 : 6;
            a.x[axis] = 2.2 * k * std::cos(tilt);
            a.x[(axis + 1) % 3] = 2.2 * k * std::sin(tilt);
            a.x[(axis + 2) % 3] = k ? 0.0 : off;
            m.atoms.push_back(a);
          }
          Derivatives d;
          d.hessian = Mat::Identity(9, 9); d.dmu = Mat::Zero(3, 9);
          const int n = analyse_vibrations(m, d).ntransrot;
          if (off > 1e-3) bent = bent && n == 6; else linear = linear && n == 5;
        }
    check(linear, "CO2 in any direction, 0 to 1e-5 bohr off its axis, is linear");
    check(bent, "CO2 with the carbon 0.03 bohr off the axis is bent");
  }
  {
    auto mol = [](std::initializer_list<std::array<double, 4>> list) {
      Molecule m;
      for (auto& r : list) { Atom a; a.Z = static_cast<int>(r[0]); for (int k = 0; k < 3; ++k) a.x[k] = r[k + 1]; m.atoms.push_back(a); }
      return m;
    };
    check(rotational_symmetry_number(mol({{8, 0, 0, 0.22}, {1, 0, 1.43, -0.89}, {1, 0, -1.43, -0.89}})) == 2, "H2O symmetry number 2");
    const double c = 1.1 / std::sqrt(3.0) * 1.8897;
    check(rotational_symmetry_number(mol({{6, 0, 0, 0}, {1, c, c, c}, {1, c, -c, -c}, {1, -c, c, -c}, {1, -c, -c, c}})) == 12, "CH4 symmetry number 12");
    const double r = 1.9, h = 0.8;
    check(rotational_symmetry_number(mol({{7, 0, 0, 0.3}, {1, r, 0, -h}, {1, -r / 2, r * 0.8660254, -h}, {1, -r / 2, -r * 0.8660254, -h}})) == 3, "NH3 symmetry number 3");
    check(rotational_symmetry_number(mol({{6, 0, 0, 0}, {8, 0, 0, 2.13}})) == 1, "CO symmetry number 1");
    check(rotational_symmetry_number(mol({{7, 0, 0, 0}, {7, 0, 0, 2.07}})) == 2, "N2 symmetry number 2");
    std::vector<std::array<double, 4>> bz;
    for (int k = 0; k < 6; ++k) {
      const double a = k * kPi / 3;
      bz.push_back({6, 2.64 * std::cos(a), 2.64 * std::sin(a), 0});
      bz.push_back({1, 4.69 * std::cos(a), 4.69 * std::sin(a), 0});
    }
    Molecule b;
    for (auto& r2 : bz) { Atom a; a.Z = static_cast<int>(r2[0]); for (int k = 0; k < 3; ++k) a.x[k] = r2[k + 1]; b.atoms.push_back(a); }
    check(rotational_symmetry_number(b) == 12, "benzene symmetry number 12");
    // translational entropy of Ar at 298.15 K, 1 bar (Sackur-Tetrode, 1 bar): 154.846 J/(mol K)
    Molecule ar = mol({{18, 0, 0, 0}});
    VibResult none = analyse_vibrations(ar, Derivatives{Mat::Zero(3, 3), Mat::Zero(3, 3)});
    Thermo t = thermochemistry(ar, none, 298.15, 1e5 / 101325.0, 0);
    const double sJ = t.s_trans * 4.3597447222071e-18 * 6.02214076e23;
    check(none.ntransrot == 3 && std::fabs(sJ - 154.846) < 0.02, "Ar translational entropy", sJ);
  }

  // Displaced points run side by side must give the Hessian and dipole
  // derivatives of the serial loop (water, B3LYP/6-31G*, coarse grid).
  {
    Molecule w;
    w.atoms = {{8, {0, 0, 0.2216}}, {1, {0, 1.4309, -0.8867}}, {1, {0, -1.4309, -0.8867}}};
    ScfOptions so;
    so.method = "b3lyp";
    so.grid_radial = 50;
    so.grid_angular = 194;
    so.conv_grad = 1e-8;
    so.conv_energy = 1e-11;
    Basis b0(w, lib, "6-31G*", 1);
    const ScfResult ref = run_scf(b0, w, so);
    auto point = [&](const Molecule& m) {
      Basis b(m, lib, "6-31G*", 1);
      ScfResult r = run_scf(b, m, so, &ref);
      PointEval pe;
      pe.grad = scf_gradient(b, m, so, r);
      for (int k = 0; k < 3; ++k) pe.dipole[k] = r.dipole[k];
      return pe;
    };
    int calls = 0;
    Derivatives ds = finite_difference_derivatives(w, 0.005, point);
    Derivatives dp = finite_difference_derivatives(w, 0.005, point, [&](int, int) { ++calls; }, 3, 1);
    check(calls == 18, "parallel points: on_point called once per point", calls);
    check((ds.hessian - dp.hessian).cwiseAbs().maxCoeff() < 1e-7, "parallel Hessian equals serial",
          (ds.hessian - dp.hessian).cwiseAbs().maxCoeff());
    check((ds.dmu - dp.dmu).cwiseAbs().maxCoeff() < 1e-7, "parallel dipole derivatives equal serial",
          (ds.dmu - dp.dmu).cwiseAbs().maxCoeff());
  }

  // Analytic RHF Hessian, dipole derivatives and harmonic frequencies against
  // finite differences of the analytic gradient (slightly distorted
  // geometries, so the gradient is not zero).
  {
    struct Case { const char* name; const char* basis; std::vector<std::array<double, 4>> atoms; };
    const std::vector<Case> cases = {
        {"H2O", "STO-3G", {{8, 0, 0, 0.2216}, {1, 0, 1.4309, -0.8867}, {1, 0, -1.37, -0.9}}},
        {"H2O", "6-31G*", {{8, 0, 0, 0.2216}, {1, 0, 1.4309, -0.8867}, {1, 0, -1.37, -0.9}}},
        {"NH3", "STO-3G", {{7, 0, 0, 0.12}, {1, 1.77, 0, -0.55}, {1, -0.9, 1.5, -0.5}, {1, -0.85, -1.55, -0.6}}},
        {"NH3", "6-31G*", {{7, 0, 0, 0.12}, {1, 1.77, 0, -0.55}, {1, -0.9, 1.5, -0.5}, {1, -0.85, -1.55, -0.6}}},
        {"C2H4", "STO-3G", {{6, 0, 0, 1.26}, {6, 0, 0.1, -1.27}, {1, 0, 1.75, 2.33}, {1, 0.1, -1.75, 2.35}, {1, 0, 1.72, -2.36}, {1, 0, -1.74, -2.33}}},
        {"C2H4", "6-31G*", {{6, 0, 0, 1.26}, {6, 0, 0.1, -1.27}, {1, 0, 1.75, 2.33}, {1, 0.1, -1.75, 2.35}, {1, 0, 1.72, -2.36}, {1, 0, -1.74, -2.33}}}};
    for (const Case& cs : cases) {
      Molecule m;
      for (auto& r : cs.atoms) { Atom a; a.Z = static_cast<int>(r[0]); for (int k = 0; k < 3; ++k) a.x[k] = r[k + 1]; m.atoms.push_back(a); }
      ScfOptions so;
      so.conv_grad = 1e-9;
      so.conv_energy = 1e-12;
      Basis b0(m, lib, cs.basis, 1);
      const ScfResult ref = run_scf(b0, m, so);
      auto point = [&](const Molecule& mm) {
        Basis b(mm, lib, cs.basis, 1);
        ScfResult r = run_scf(b, mm, so, &ref);
        PointEval pe;
        pe.grad = scf_gradient(b, mm, so, r);
        for (int k = 0; k < 3; ++k) pe.dipole[k] = r.dipole[k];
        return pe;
      };
      const Derivatives num = finite_difference_derivatives(m, 0.002, point);  // the step's own error is ~1e-5 at 0.005
      const Derivatives ana = rhf_hessian(b0, m, so, ref);
      const std::string tag = std::string(cs.name) + "/" + cs.basis;
      check((ana.hessian - num.hessian).cwiseAbs().maxCoeff() < 1e-5, "analytic Hessian matches finite difference " + tag,
            (ana.hessian - num.hessian).cwiseAbs().maxCoeff());
      {
        const VibResult va = analyse_vibrations(m, ana), vn = analyse_vibrations(m, num);
        double df = 0;
        for (size_t k = 0; k < va.freq.size() && k < vn.freq.size(); ++k) df = std::max(df, std::fabs(va.freq[k] - vn.freq[k]));
        check(va.freq.size() == vn.freq.size() && df < 0.1, "analytic frequencies match finite difference (cm-1) " + tag, df);
      }
      check((ana.dmu - num.dmu).cwiseAbs().maxCoeff() < 1e-5, "analytic dipole derivatives match finite difference " + tag,
            (ana.dmu - num.dmu).cwiseAbs().maxCoeff());
    }
  }

  // Orbital energies the CPHF equations cannot divide by, and a Fock matrix
  // that is not finite: an error, never a Hessian without the response.
  for (const Reference reference : {Reference::Restricted, Reference::Unrestricted}) {
    Molecule w;
    w.atoms = {{8, {0, 0, 0.2217}}, {1, {0, 1.4309, -0.8867}}, {1, {0, -1.4309, -0.8867}}};
    ScfOptions so;
    so.reference = reference;
    Basis b(w, lib, "STO-3G", 1);
    const ScfResult good = run_scf(b, w, so);
    auto refused = [&](const ScfResult& r) {
      try { rhf_hessian(b, w, so, r); } catch (const Error& e) { std::cout << "      " << e.what() << "\n"; return true; }
      return false;
    };
    const std::string tag = reference == Reference::Restricted ? " (RHF)" : " (UHF, beta)";
    check(!refused(good), "analytic Hessian accepts an ordinary water" + tag);
    const int no = good.nbeta;
    for (const double gap : {-0.1, 0.0, 1e-7}) {
      ScfResult r = good;
      (reference == Reference::Restricted ? r.eps_a : r.eps_b)(no) = (reference == Reference::Restricted ? r.eps_a : r.eps_b)(no - 1) + gap;
      check(refused(r), "analytic Hessian refuses a frontier gap" + tag, gap);
    }
    ScfResult r = good;
    r.F_a(0, 0) = std::nan("");
    check(refused(r), "analytic Hessian refuses a Fock matrix with NaN" + tag);
    r = good;
    r.C_b(0, no) = r.C_a(0, no) = std::nan("");
    check(refused(r), "analytic Hessian refuses orbitals with NaN" + tag);
  }

  // Analytic RKS Hessian (LDA, GGA, global hybrid) against finite differences
  // of the gradient.  The analytic one holds the grid fixed while the
  // displaced points move it, so the agreement depends on the grid: 99/590
  // gives ~3e-6, 50/194 ~3e-3.
  {
    Molecule m;
    m.atoms = {{8, {0, 0, 0.2216}}, {1, {0, 1.4309, -0.8867}}, {1, {0, -1.37, -0.9}}};
    for (const char* fn : {"svwn", "pbe", "b3lyp"}) {
      ScfOptions so;
      so.method = fn;
      so.conv_grad = 1e-9;
      so.conv_energy = 1e-12;
      Basis b0(m, lib, "6-31G*", 1);
      const ScfResult ref = run_scf(b0, m, so);
      check(analytic_hessian_available(so, ref), std::string("analytic Hessian available for ") + fn);
      auto point = [&](const Molecule& mm) {
        Basis b(mm, lib, "6-31G*", 1);
        ScfResult r = run_scf(b, mm, so, &ref);
        PointEval pe;
        pe.grad = scf_gradient(b, mm, so, r);
        for (int k = 0; k < 3; ++k) pe.dipole[k] = r.dipole[k];
        return pe;
      };
      const Derivatives num = finite_difference_derivatives(m, 0.002, point);
      const Derivatives ana = rhf_hessian(b0, m, so, ref);
      const std::string tag = std::string("H2O/6-31G* ") + fn;
      check((ana.hessian - num.hessian).cwiseAbs().maxCoeff() < 2e-5, "analytic RKS Hessian matches finite difference " + tag,
            (ana.hessian - num.hessian).cwiseAbs().maxCoeff());
      check((ana.dmu - num.dmu).cwiseAbs().maxCoeff() < 1e-5, "analytic RKS dipole derivatives match finite difference " + tag,
            (ana.dmu - num.dmu).cwiseAbs().maxCoeff());
    }
    // what stays on finite differences
    ScfOptions so;
    so.method = "pbe";
    ScfResult r;
    r.nalpha = r.nbeta = 5;
    check(analytic_hessian_available(so, r), "RKS PBE takes the analytic Hessian");
    so.reference = r.reference = Reference::Unrestricted;
    check(analytic_hessian_available(so, r), "UKS PBE takes the analytic Hessian");
    so.reference = r.reference = Reference::RestrictedOpen;
    check(!analytic_hessian_available(so, r), "ROKS keeps finite differences");
    so.reference = r.reference = Reference::Restricted;
    so.solvent_eps = 78.4;
    so.dispersion = "d3bj";
    check(analytic_hessian_available(so, r), "CPCM and D3 take the analytic Hessian");
    so.field[2] = 0.001;
    check(!analytic_hessian_available(so, r), "a field keeps finite differences");
  }

  // Analytic Hessian in a CPCM dielectric against finite differences of the
  // analytic CPCM gradient: the cavity terms (points riding with their atom,
  // switching functions), the reaction field in CPHF/CPKS and, with B3LYP,
  // the D3(BJ) term.  Closed shell H2O and the NH2 radical, off equilibrium.
  {
    struct Case { const char* fn; bool open, d3; };
    for (const Case& c : {Case{"hf", false, false}, Case{"b3lyp", false, true}, Case{"hf", true, false}}) {
      Molecule m;
      if (c.open) {
        m.atoms = {{7, {0, 0, 0.25}}, {1, {0, 1.55, -0.95}}, {1, {0, -1.5, -1.0}}};
        m.multiplicity = 2;
      } else {
        m.atoms = {{8, {0, 0, 0.2216}}, {1, {0, 1.4309, -0.8867}}, {1, {0, -1.37, -0.9}}};
      }
      ScfOptions so;
      so.method = c.fn;
      if (c.open) so.reference = Reference::Unrestricted;
      if (c.d3) so.dispersion = "d3bj";
      so.solvent_eps = 78.3553;
      so.conv_grad = 1e-9;
      so.conv_energy = 1e-12;
      Basis b0(m, lib, "6-31G*", 1);
      const ScfResult ref = run_scf(b0, m, so);
      check(analytic_hessian_available(so, ref), std::string("analytic Hessian available in water for ") + c.fn);
      auto point = [&](const Molecule& mm) {
        Basis b(mm, lib, "6-31G*", 1);
        ScfResult r = run_scf(b, mm, so, &ref);
        PointEval pe;
        pe.grad = scf_gradient(b, mm, so, r);
        for (int k = 0; k < 3; ++k) pe.dipole[k] = r.dipole[k];
        return pe;
      };
      const Derivatives num = finite_difference_derivatives(m, 0.002, point);
      const Derivatives ana = rhf_hessian(b0, m, so, ref);
      const std::string tag = std::string(c.open ? "NH2" : "H2O") + "/6-31G* water " + (c.open ? "u" : "") + c.fn + (c.d3 ? "-D3" : "");
      check((ana.hessian - num.hessian).cwiseAbs().maxCoeff() < 2e-5, "analytic CPCM Hessian matches finite difference " + tag,
            (ana.hessian - num.hessian).cwiseAbs().maxCoeff());
      check((ana.dmu - num.dmu).cwiseAbs().maxCoeff() < 1e-5, "analytic CPCM dipole derivatives match finite difference " + tag,
            (ana.dmu - num.dmu).cwiseAbs().maxCoeff());
    }
  }

  // Analytic UHF/UKS Hessian of a radical (NH2, off equilibrium) against finite
  // differences of the gradient: alpha and beta CPHF/CPKS blocks and the
  // spin-polarised XC kernel.  Not OH: its GGA grid response at 99/590 is
  // ~9e-5 (1e-5 at 150/974), which would test the grid, not the code.
  {
    Molecule m;
    m.atoms = {{7, {0, 0, 0.25}}, {1, {0, 1.55, -0.95}}, {1, {0, -1.5, -1.0}}};
    m.multiplicity = 2;
    for (const char* fn : {"hf", "pbe", "b3lyp"}) {
      ScfOptions so;
      so.method = fn;
      so.reference = Reference::Unrestricted;
      so.conv_grad = 1e-9;
      so.conv_energy = 1e-12;
      Basis b0(m, lib, "6-31G*", 1);
      const ScfResult ref = run_scf(b0, m, so);
      check(analytic_hessian_available(so, ref), std::string("analytic Hessian available for unrestricted ") + fn);
      auto point = [&](const Molecule& mm) {
        Basis b(mm, lib, "6-31G*", 1);
        ScfResult r = run_scf(b, mm, so, &ref);
        PointEval pe;
        pe.grad = scf_gradient(b, mm, so, r);
        for (int k = 0; k < 3; ++k) pe.dipole[k] = r.dipole[k];
        return pe;
      };
      const Derivatives num = finite_difference_derivatives(m, 0.002, point);
      const Derivatives ana = rhf_hessian(b0, m, so, ref);
      const std::string tag = std::string("NH2/6-31G* unrestricted ") + fn;
      check((ana.hessian - num.hessian).cwiseAbs().maxCoeff() < 2e-5, "analytic open-shell Hessian matches finite difference " + tag,
            (ana.hessian - num.hessian).cwiseAbs().maxCoeff());
      check((ana.dmu - num.dmu).cwiseAbs().maxCoeff() < 1e-5, "analytic open-shell dipole derivatives match finite difference " + tag,
            (ana.dmu - num.dmu).cwiseAbs().maxCoeff());
    }
  }

  // Localised orbitals: the same occupied space (density, orbital-energy trace)
  // and the valence-bond picture of ethene and formamide.
  {
    struct Case { const char* name; std::vector<Atom> atoms; int core, sigma, pi, lp; };
    const double A = kAngstromToBohr;
    auto at = [&](int Z, double x, double y, double z) { Atom a; a.Z = Z; a.x[0] = x * A; a.x[1] = y * A; a.x[2] = z * A; return a; };
    const std::vector<Case> cases = {
        {"ethene", {at(6, 0, 0, .665), at(6, 0, 0, -.665), at(1, 0, .9235, 1.237), at(1, 0, -.9235, 1.237),
                    at(1, 0, .9235, -1.237), at(1, 0, -.9235, -1.237)}, 2, 5, 1, 0},
        {"formamide", {at(6, 0, .133, 0), at(8, 1.17, .2, 0), at(7, -.7, -1.02, 0), at(1, -.16, 1.08, 0),
                       at(1, -1.68, -1.02, 0), at(1, -.21, -1.89, 0)}, 3, 5, 1, 3}};
    for (const Case& cs : cases) {
      Molecule m;
      m.atoms = cs.atoms;
      Basis b(m, lib, "6-31G*", 1);
      ScfOptions so;
      const ScfResult r = run_scf(b, m, so);
      const Localised L = localise_occupied(m, b, r);
      const int no = r.nalpha;
      const Mat Dc = 2 * r.C_a.leftCols(no) * r.C_a.leftCols(no).transpose();
      const Mat Dl = 2 * L.C * L.C.transpose();
      check((Dc - Dl).cwiseAbs().maxCoeff() < 1e-9, std::string("localised density equals canonical ") + cs.name,
            (Dc - Dl).cwiseAbs().maxCoeff());
      check((L.C.transpose() * r.S * L.C - Mat::Identity(no, no)).cwiseAbs().maxCoeff() < 1e-9,
            std::string("localised orbitals orthonormal ") + cs.name);
      double tl = 0, tc = 0;
      for (int i = 0; i < no; ++i) { tl += L.C.col(i).dot(r.F_a * L.C.col(i)); tc += r.eps_a(i); }
      check(std::fabs(tl - tc) < 1e-8, std::string("localised orbital energies sum to the canonical sum ") + cs.name, tl - tc);
      int core = 0, sigma = 0, pi = 0, lp = 0, other = 0;
      for (const auto& o : L.orb) {
        if (o.kind == LocOrbital::Core) ++core;
        else if (o.kind == LocOrbital::Bond) (o.pi ? pi : sigma)++;
        else if (o.kind == LocOrbital::LonePair) ++lp;
        else ++other;
        std::cout << "      " << o.label << "\n";
      }
      check(core == cs.core && sigma == cs.sigma && pi == cs.pi && lp == cs.lp && other == 0,
            std::string("valence-bond labels of ") + cs.name, other);
    }
  }

  // #1531: the d electrons of a transition metal ion are lone pairs of d
  // character, not "(s)" or "(p)".
  {
    Molecule m;
    Atom a; a.Z = 30;
    m.atoms.push_back(a);
    m.charge = 2;
    Basis b(m, lib, "6-31G", 1);
    ScfOptions so;
    const ScfResult r = run_scf(b, m, so);
    check(r.converged, "Zn2+ converged");
    const Localised L = localise_occupied(m, b, r);
    int nd = 0;
    for (const auto& o : L.orb) {
      std::cout << "      " << o.label << "\n";
      if (o.kind == LocOrbital::LonePair && o.label == "lone pair Zn1 (d)") ++nd;
    }
    check(nd == 5, "the five 3d orbitals of Zn2+ are labelled (d)", nd);
    // Cartesian d (six functions, one of them s-like) is labelled the same.
    Basis bc(m, lib, "6-31G", 0);
    const ScfResult rc = run_scf(bc, m, so);
    check(rc.converged, "Zn2+ Cartesian converged");
    const Localised Lc = localise_occupied(m, bc, rc);
    int ndc = 0;
    for (const auto& o : Lc.orb)
      if (o.kind == LocOrbital::LonePair && o.label == "lone pair Zn1 (d)") ++ndc;
    check(ndc == 5, "Cartesian 6-31G: the five 3d orbitals of Zn2+ are labelled (d)", ndc);
  }

  // #1531: a metal's side of a sigma bond made with its d orbitals (TiH4, sd3)
  // reads (d), not an sp hybrid.
  {
    const double c = 1.70 / std::sqrt(3.0) * 1.8897;
    Molecule m;
    const double xyz[5][4] = {{22, 0, 0, 0}, {1, c, c, c}, {1, c, -c, -c}, {1, -c, c, -c}, {1, -c, -c, c}};
    for (const auto& r : xyz) { Atom a; a.Z = static_cast<int>(r[0]); for (int k = 0; k < 3; ++k) a.x[k] = r[k + 1]; m.atoms.push_back(a); }
    for (int sph = 1; sph >= 0; --sph) {
      const std::string tag = sph ? " (spherical)" : " (Cartesian)";
      Basis b(m, lib, "6-31G", sph);
      ScfOptions so;
      const ScfResult r = run_scf(b, m, so);
      check(r.converged, "TiH4 converged" + tag);
      const Localised L = localise_occupied(m, b, r);
      int nb = 0;
      for (const auto& o : L.orb) {
        std::cout << "      " << o.label << "\n";
        if (o.kind == LocOrbital::Bond && o.label.rfind("sigma Ti1-H", 0) == 0 &&
            o.label.size() > 6 && o.label.compare(o.label.size() - 6, 6, " (d/s)") == 0) ++nb;
      }
      check(nb == 4, "the four Ti-H bonds of TiH4 read (d/s)" + tag, nb);
    }
  }

  // Open shells: each spin's localised set spans the same occupied space as the
  // canonical one (per-spin density), for ROHF and UHF.
  {
    const double A = kAngstromToBohr;
    auto at = [&](int Z, double x, double y, double z) { Atom a; a.Z = Z; a.x[0] = x * A; a.x[1] = y * A; a.x[2] = z * A; return a; };
    struct OCase { const char* name; std::vector<Atom> atoms; Reference ref; };
    const std::vector<Atom> o2 = {at(8, 0, 0, 0.604), at(8, 0, 0, -0.604)};
    const std::vector<Atom> ch2 = {at(6, 0, 0, 0), at(1, 0.98, 0, 0.45), at(1, -0.98, 0, 0.45)};
    const std::vector<OCase> ocases = {{"O2 ROHF", o2, Reference::RestrictedOpen},
                                       {"O2 UHF", o2, Reference::Unrestricted},
                                       {"CH2 triplet UHF", ch2, Reference::Unrestricted}};
    for (const OCase& oc : ocases) {
      Molecule m;
      m.atoms = oc.atoms;
      m.multiplicity = 3;
      Basis b(m, lib, "STO-3G", 1);
      ScfOptions so;
      so.reference = oc.ref;
      const ScfResult r = run_scf(b, m, so);
      check(r.converged, std::string("converged ") + oc.name);
      for (int spin = 0; spin < 2; ++spin) {
        const Mat& C = spin ? r.C_b : r.C_a;
        const int no = spin ? r.nbeta : r.nalpha;
        const Localised L = localise_occupied(m, b, r, nullptr, spin);
        const Mat Dc = C.leftCols(no) * C.leftCols(no).transpose();
        const Mat Dl = L.C * L.C.transpose();
        check((Dc - Dl).cwiseAbs().maxCoeff() < 1e-9,
              std::string("localised ") + (spin ? "beta" : "alpha") + " density equals canonical " + oc.name,
              (Dc - Dl).cwiseAbs().maxCoeff());
        check((int)L.orb.size() == no, std::string("one localised orbital per occupied ") + oc.name);
        for (const auto& o : L.orb) std::cout << "      " << (spin ? "beta  " : "alpha ") << o.label << "\n";
      }
    }
  }

  // Improved virtual orbitals (Hunt-Goddard, F - J_h + 2 K_h): occupied set
  // untouched, virtuals orthonormal, F' symmetric, and eps'_a - eps_h equal to
  // the singlet h->a excitation energy built from MO integrals (a second
  // route); for He in aug-cc-pVDZ the lowest one is bound and near the
  // experimental 2 1S energy, 0.7578 Eh.
  for (const char* bn : {"aug-cc-pVDZ", "6-31+G*"}) {
    Molecule m;
    Atom a; a.Z = 2;
    m.atoms.push_back(a);
    Basis b(m, lib, bn, 1);
    ScfOptions so;
    const ScfResult r = run_scf(b, m, so);
    so.ivo = true;
    const ScfResult q = run_scf(b, m, so);
    const int n = b.nbf(), no = r.nalpha;
    const std::string tag = std::string(" He ") + bn;
    check(q.ivo_applied, "ivo applied" + tag);
    check((q.C_a.leftCols(no) - r.C_a.leftCols(no)).cwiseAbs().maxCoeff() < 1e-12 &&
          std::fabs(q.energy - r.energy) < 1e-12, "ivo leaves occupied and energy unchanged" + tag);
    check((q.C_a.transpose() * q.S * q.C_a - Mat::Identity(n, n)).cwiseAbs().maxCoeff() < 1e-9,
          "ivo orbitals orthonormal (virtuals orthogonal to occupied)" + tag);
    EriStore eri(b);
    Mat Cm = r.C_a, Fp;
    Vec e = r.eps_a;
    ivo_virtuals(r.F_a, r.S, eri, no, Cm, e, &Fp);
    check((Fp - Fp.transpose()).cwiseAbs().maxCoeff() < 1e-12, "F' Hermitian" + tag);
    double worst = 0;
    for (int k = no; k < n; ++k) {
      const Vec h = r.C_a.col(no - 1), v = q.C_a.col(k);
      double J = 0, K = 0;
      for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) for (int kk = 0; kk < n; ++kk) for (int l = 0; l < n; ++l) {
        const double g = h(i) * h(j) * v(kk) * v(l);
        J += g * eri.get(i, j, kk, l);
        K += h(i) * v(j) * h(kk) * v(l) * eri.get(i, j, kk, l);
      }
      const double exc = v.dot(r.F_a * v) - r.eps_a(no - 1) - J + 2 * K;
      worst = std::max(worst, std::fabs(exc - (q.eps_a(k) - r.eps_a(no - 1))));
    }
    check(worst < 1e-9, "eps'_a - eps_h equals <a|F|a> - eps_h - J + 2K" + tag, worst);
    const double x = q.eps_a(no) - r.eps_a(no - 1);
    std::cout << "      lowest IVO " << q.eps_a(no) << "  canonical LUMO " << r.eps_a(no) << "  excitation " << x << "\n";
    if (std::string(bn) == "aug-cc-pVDZ")  // 6-31+G* has no diffuse function on He
      check(q.eps_a(no) < 0 && x > 0.6 && x < 0.9, "He lowest IVO bound, excitation near 0.7578 Eh" + tag, x);
  }

  // Open shells keep canonical virtuals and say so.
  {
    Molecule m;
    Atom a; a.Z = 3;
    m.atoms.push_back(a);
    m.multiplicity = 2;
    Basis b(m, lib, "STO-3G", 1);
    ScfOptions so;
    so.ivo = true;
    so.reference = Reference::Unrestricted;
    const ScfResult r = run_scf(b, m, so);
    check(!r.ivo_applied && !r.ivo_note.empty(), "ivo on an open shell is declined with a note");
  }

  // IRC stop rule (#452): a near-flat TS has a gradient below the end
  // thresholds from the first step, yet the path must go on to the minima
  // of the model E(x) = -a x^2 + c x^4 (x = r - r0, H2 masses) at |x| = 1.
  {
    const double a = 1e-3, c = 5e-4, r0 = 2.0;
    Molecule ts;
    ts.atoms = {{1, {0, 0, 0}}, {1, {0, 0, r0}}};
    auto eval = [&](const Molecule& m) {
      const double x = m.atoms[1].x[2] - m.atoms[0].x[2] - r0, d = -2 * a * x + 4 * c * x * x * x;
      OptEval e;
      e.energy = -a * x * x + c * x * x * x * x;
      e.grad = {0, 0, -d, 0, 0, d};
      return e;
    };
    Mat H = Mat::Zero(6, 6);
    Vec b(6);
    b << 0, 0, -1, 0, 0, 1;
    H = -2 * a * b * b.transpose();
    IrcOptions opt;
    opt.max_points = 40;
    for (int sign : {1, -1}) {
      std::string why;
      auto path = irc_path(ts, H, sign, opt, eval, [&](const Molecule&) { return H; }, nullptr, &why);
      const double x = path.back().mol.atoms[1].x[2] - path.back().mol.atoms[0].x[2] - r0;
      check(path.size() >= 5 && std::fabs(std::fabs(x) - 1.0) < 0.05 && why.find("minimum reached") != std::string::npos,
            "irc runs from a flat TS to the minimum (" + std::to_string(path.size()) + " points: " + why + ")", x);
    }
    IrcOptions automatic;
    check(irc_ceiling(automatic, 14) == 190 && irc_ceiling(opt, 14) == 40 && std::string(irc_end_word("x: minimum reached")) == "minimum"
          && std::string(irc_end_word("ceiling of points reached")) == "ceiling",
          "irc ceiling: (5 + atoms)/step points unless set", irc_ceiling(automatic, 14));
  }
  // Implicit solvent (CPCM).  Born ion: a charge in the middle of one sphere
  // has the energy -(1 - 1/eps) Z^2 / (2R) exactly; eps -> 1 gives nothing; the
  // energy of a fixed external charge is smooth when an atom moves through
  // the other's cavity (no point switches abruptly).
  {
    const double eps = 78.3553;
    Molecule ion;
    Atom a; a.Z = 8;  // radius from the table; the nuclear charge is the potential, scaled below
    ion.atoms.push_back(a);
    Cpcm c(ion, eps);
    const double R = 1.2 * cavity_radius(8) * kAngstromToBohr;
    Vec V = Vec::Constant(c.size(), 1.0 / R);  // a unit charge at the centre
    const double born = -0.5 * (1 - 1 / eps) / R;
    const Vec q = c.charges(V);
    check(std::fabs(0.5 * q.dot(V) / born - 1) < 0.005, "Born ion energy against the analytic formula (ratio - 1)", 0.5 * q.dot(V) / born - 1);
    check(std::fabs(q.sum() / (-(1 - 1 / eps)) - 1) < 0.005, "Born ion total surface charge is -(1 - 1/eps)", q.sum());
    Cpcm c1(ion, 1.0);
    check(c1.charges(V).norm() == 0.0, "eps = 1: no surface charge");

    // two atoms, one moving by 0.002 bohr steps through 1 bohr; the probe is a unit charge
    Molecule two;
    Atom o; o.Z = 8;
    Atom h; h.Z = 1;
    two.atoms = {o, h};
    const double probe[3] = {2.0, 3.0, 1.0};
    std::vector<double> en;
    for (int i = 0; i <= 500; ++i) {
      two.atoms[1].x[0] = 3.0 + 0.002 * i;
      Cpcm cc(two, eps);
      Vec v(cc.size());
      for (int k = 0; k < cc.size(); ++k) {
        const auto& p = cc.points()[k];
        v(k) = 1.0 / std::sqrt((p[0] - probe[0]) * (p[0] - probe[0]) + (p[1] - probe[1]) * (p[1] - probe[1]) + (p[2] - probe[2]) * (p[2] - probe[2]));
      }
      en.push_back(0.5 * cc.charges(v).dot(v));
    }
    double maxd2 = 0;
    for (size_t i = 1; i + 1 < en.size(); ++i) maxd2 = std::max(maxd2, std::fabs(en[i + 1] - 2 * en[i] + en[i - 1]));
    check(maxd2 < 2e-5, "solvation energy continuous while one cavity sphere slides through another (max second difference)", maxd2);
  }
  {
    // eps = 1 changes nothing in a whole SCF; a real solvent lowers the energy of water
    Molecule w;
    const double A = kAngstromToBohr;
    w.atoms = {{8, {0, 0, 0.1173 * A}}, {1, {0, 0.7572 * A, -0.4692 * A}}, {1, {0, -0.7572 * A, -0.4692 * A}}};
    Basis b(w, lib, "STO-3G", 1);
    ScfOptions o;
    const ScfResult r0 = run_scf(b, w, o);
    o.solvent_eps = 1.0;
    const ScfResult r1 = run_scf(b, w, o);
    check(r0.converged && std::fabs(r1.energy - r0.energy) < 1e-9 && r1.e_solvent == 0.0, "scf with eps = 1 is the vacuum energy", r1.energy - r0.energy);
    o.solvent_eps = 78.3553;
    const ScfResult r2 = run_scf(b, w, o);
    check(r2.converged && r2.e_solvent < -0.005 && r2.energy < r0.energy - 0.005, "water in water: energy lowered by the reaction field", r2.energy - r0.energy);
  }

  // TS check (#509): warns on a saddle that does not move the coordinate it was
  // started along, and on a dissociated end structure; silent on a good one.
  {
    auto mk = [](double rcl, double rf) {
      Molecule m;
      const int Z[6] = {17, 6, 9, 1, 1, 1};
      const double zc = rcl, zf = rcl + rf;
      const double pos[6][3] = {{0, 0, 0}, {0, 0, zc}, {0, 0, zf}, {1.06, 0, zc}, {-0.53, 0.92, zc}, {-0.53, -0.92, zc}};
      for (int i = 0; i < 6; ++i) {
        Atom a; a.Z = Z[i];
        for (int k = 0; k < 3; ++k) a.x[k] = pos[i][k] * kAngstromToBohr;
        m.atoms.push_back(a);
      }
      return m;
    };
    const Molecule start = mk(2.35, 1.9);
    VibResult v;
    v.modes = Mat::Zero(18, 1);
    v.modes(2, 0) = -0.5; v.modes(5, 0) = 0.5; v.modes(8, 0) = 0.5;  // Cl, C, F along z: the reaction coordinate
    OptOptions opt;
    check(check_saddle(start, mk(2.45, 1.85), v, opt).empty(), "ts check: reaction mode on the changing bonds is silent");
    VibResult wag;
    wag.modes = Mat::Zero(18, 1);
    wag.modes(9, 0) = 0.7; wag.modes(10, 0) = 0.7;  // an H moves, no bond to Cl or F does
    auto w1 = check_saddle(start, mk(2.6, 1.8), wag, opt);
    check(w1.size() == 1 && w1[0].find("does not move") != std::string::npos, "ts check: warns when the mode misses the changing bonds");
    auto w2 = check_saddle(start, mk(2.2, 7.2), v, opt);
    bool broken = false;
    for (const auto& s : w2) broken |= s.find("is broken") != std::string::npos;
    check(broken, "ts check: warns on a dissociated end structure");
  }

  return fails ? 1 : 0;
}
