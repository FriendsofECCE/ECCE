#include "grid.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include "common.hpp"
#include "lebedev_data.inc"

namespace qm {

std::vector<int> lebedev_sizes() {
  std::vector<int> v;
  for (const auto& e : leb_registry) v.push_back(e.npts);
  return v;
}

std::vector<std::array<double, 4>> lebedev_rule(int npts) {
  for (const auto& e : leb_registry)
    if (e.npts == npts) {
      std::vector<std::array<double, 4>> v(npts);
      for (int i = 0; i < npts; ++i) for (int c = 0; c < 4; ++c) v[i][c] = e.data[i][c];
      return v;
    }
  throw Error("no Lebedev grid with " + std::to_string(npts) + " points");
}

namespace {

// Treutler-Ahlrichs radial scaling xi (Z = 1..36); 1.0-1.3 beyond.
double ta_xi(int Z) {
  static const double xi[] = {0, 0.8, 0.9, 1.8, 1.4, 1.3, 1.1, 0.9, 0.9, 0.9, 0.9,
                              1.4, 1.3, 1.3, 1.2, 1.1, 1.0, 1.0, 1.0, 1.5, 1.4};
  if (Z < static_cast<int>(sizeof(xi) / sizeof(xi[0]))) return xi[Z];
  return 1.3;
}

// Bragg-Slater radii (angstrom) for Becke's size adjustment.
double bragg(int Z) {
  static const double r[] = {0, 0.35, 0.35, 1.45, 1.05, 0.85, 0.70, 0.65, 0.60, 0.50, 0.45,
                             1.80, 1.50, 1.25, 1.10, 1.00, 1.00, 1.00, 1.00};
  if (Z < static_cast<int>(sizeof(r) / sizeof(r[0]))) return r[Z];
  return 1.3;
}

double becke_s(double nu) {
  for (int i = 0; i < 3; ++i) nu = 1.5 * nu - 0.5 * nu * nu * nu;
  return 0.5 * (1.0 - nu);
}

}  // namespace

Grid make_grid(const Molecule& mol, int nrad, int nang, bool prune) {
  const LebEntry* leb = nullptr;
  for (const auto& e : leb_registry)
    if (e.npts == nang) leb = &e;
  if (!leb) throw Error("no Lebedev grid with " + std::to_string(nang) + " points");
  const int na = static_cast<int>(mol.atoms.size());

  // Angular size by radial region, in units of the atom's Bragg radius, as a
  // fraction of nang rounded up to a tabulated Lebedev size (SG-1 style).
  struct Region { double rmax, frac; };
  static const Region regions[] = {{0.25, 0.05}, {0.5, 0.2}, {1.0, 0.5}, {1e30, 1.0}};
  // EXPERIMENT (#568, not for merge): ECCE_QM_PRUNE_EXP="a1,a2,..;b1,..;c1,../s1,s2,.."
  // alphas per row (H-He; Li-Ne; beyond), sizes: <=1 fraction, <0 sizes below nang, >1 absolute.
  std::vector<std::vector<double>> xal;
  std::vector<double> xsz;
  if (const char* ev = std::getenv("ECCE_QM_PRUNE_EXP")) {
    std::string s(ev);
    auto sl = s.find('/');
    std::string al = s.substr(0, sl), sz = s.substr(sl + 1);
    auto nums = [](const std::string& t) {
      std::vector<double> v; size_t p = 0;
      while (p < t.size()) { size_t q = t.find(',', p); if (q == std::string::npos) q = t.size(); v.push_back(std::stod(t.substr(p, q - p))); p = q + 1; }
      return v;
    };
    size_t p = 0;
    while (p < al.size()) { size_t q = al.find(';', p); if (q == std::string::npos) q = al.size(); xal.push_back(nums(al.substr(p, q - p))); p = q + 1; }
    xsz = nums(sz);
  }
  int nreg = static_cast<int>(sizeof(leb_registry) / sizeof(leb_registry[0]));
  int inang = 0;
  for (int k = 0; k < nreg; ++k) if (leb_registry[k].npts == nang) inang = k;
  auto leb_x = [&](double r, double rbragg, int Z) -> const LebEntry* {
    const auto& a = xal[std::min<size_t>(xal.size() - 1, Z <= 2 ? 0 : (Z <= 10 ? 1 : 2))];
    size_t reg = 0;
    while (reg < a.size() && r >= a[reg] * rbragg) ++reg;
    double s = xsz[std::min(reg, xsz.size() - 1)];
    if (s < 0) return &leb_registry[std::max(0, inang + static_cast<int>(s))];
    double want = s <= 1 ? s * nang : s;
    for (const auto& e : leb_registry) if (e.npts >= want) return &e;
    return leb;
  };
  int curZ = 0;
  auto leb_for = [&](double r, double rbragg) {
    if (!prune) return leb;
    if (!xal.empty()) return leb_x(r, rbragg, curZ);
    double frac = 1.0;
    for (const Region& g : regions)
      if (r < g.rmax * rbragg) { frac = g.frac; break; }
    for (const auto& e : leb_registry)
      if (e.npts >= frac * nang) return &e;
    return leb;
  };

  // Becke size-adjustment parameters a_ij.
  std::vector<double> aij(na * na, 0.0), rij(na * na, 0.0);
  for (int i = 0; i < na; ++i)
    for (int j = 0; j < na; ++j) {
      double dx = mol.atoms[i].x[0] - mol.atoms[j].x[0], dy = mol.atoms[i].x[1] - mol.atoms[j].x[1],
             dz = mol.atoms[i].x[2] - mol.atoms[j].x[2];
      rij[i * na + j] = std::sqrt(dx * dx + dy * dy + dz * dz);
      if (i != j) {
        double chi = bragg(mol.atoms[i].basis_Z()) / bragg(mol.atoms[j].basis_Z());
        double u = (chi - 1) / (chi + 1), a = u / (u * u - 1);
        aij[i * na + j] = std::max(-0.5, std::min(0.5, a));
      }
    }

  Grid g;
  std::vector<double> P(na);
  for (int A = 0; A < na; ++A) {
    const double xi = ta_xi(mol.atoms[A].basis_Z());
    curZ = mol.atoms[A].basis_Z();
    const double rbragg = bragg(mol.atoms[A].basis_Z()) / 0.529177210903;
    for (int ir = 1; ir <= nrad; ++ir) {
      const double th = ir * kPi / (nrad + 1), xr = std::cos(th);
      const double r = xi / std::log(2.0) * std::pow(1 + xr, 0.6) * std::log(2.0 / (1 - xr));
      const double drdx = xi / std::log(2.0) *
                          (0.6 * std::pow(1 + xr, -0.4) * std::log(2.0 / (1 - xr)) + std::pow(1 + xr, 0.6) / (1 - xr));
      const double wr = kPi / (nrad + 1) * std::sin(th) * std::sin(th) / std::sqrt(1 - xr * xr) * drdx * r * r;
      const LebEntry* la = leb_for(r, rbragg);
      for (int ia = 0; ia < la->npts; ++ia) {
        const double* p = la->data[ia];
        const double px = mol.atoms[A].x[0] + r * p[0], py = mol.atoms[A].x[1] + r * p[1],
                     pz = mol.atoms[A].x[2] + r * p[2];
        double wp = 1.0;
        if (na > 1) {
          std::vector<double> d(na);
          for (int k = 0; k < na; ++k) {
            double dx = px - mol.atoms[k].x[0], dy = py - mol.atoms[k].x[1], dz = pz - mol.atoms[k].x[2];
            d[k] = std::sqrt(dx * dx + dy * dy + dz * dz);
          }
          double sum = 0;
          for (int i = 0; i < na; ++i) {
            double pr = 1;
            for (int j = 0; j < na && pr > 1e-30; ++j) {
              if (i == j) continue;
              double mu = (d[i] - d[j]) / rij[i * na + j];
              pr *= becke_s(mu + aij[i * na + j] * (1 - mu * mu));
            }
            P[i] = pr;
            sum += pr;
          }
          wp = sum > 0 ? P[A] / sum : 0.0;
        }
        const double w = 4 * kPi * wr * p[3] * wp;
        if (w == 0) continue;
        g.x.push_back(px); g.y.push_back(py); g.z.push_back(pz); g.w.push_back(w);
      }
    }
  }
  return g;
}

}  // namespace qm
