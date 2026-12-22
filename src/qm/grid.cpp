#include "grid.hpp"
#include <algorithm>
#include <cmath>
#include "common.hpp"
#include "timing.hpp"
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
  Timed tm("grid construction");
  const LebEntry* leb = nullptr;
  for (const auto& e : leb_registry)
    if (e.npts == nang) leb = &e;
  if (!leb) throw Error("no Lebedev grid with " + std::to_string(nang) + " points");
  const int na = static_cast<int>(mol.atoms.size());

  // Angular size by radial region, in units of the atom's Bragg radius, as a
  // fraction of nang rounded up to a tabulated Lebedev size (SG-1 style).
  // Full nang from half a Bragg radius out: the Bragg radii of Li, Na and Mg
  // reach the partner's core in a short ionic bond (LiF, NaF, MgO), and a
  // thinned grid there gave gradients off by 1e-4 to 5e-4 Eh/bohr (#568).
  struct Region { double rmax, frac; };
  static const Region regions[] = {{0.25, 0.05}, {0.5, 0.2}, {1e30, 1.0}};
  auto leb_for = [&](double r, double rbragg) {
    if (!prune) return leb;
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

  // One radial shell of one atom per task, joined in order: the grid does not
  // depend on the number of threads.
  std::vector<Grid> part(static_cast<size_t>(na) * nrad);
#pragma omp parallel
  {
    std::vector<double> P(na), d(na);
#pragma omp for schedule(dynamic, 4)
    for (int task = 0; task < na * nrad; ++task) {
      const int A = task / nrad, ir = task % nrad + 1;
      Grid& g = part[task];
      const double xi = ta_xi(mol.atoms[A].basis_Z());
      const double rbragg = bragg(mol.atoms[A].basis_Z()) / 0.529177210903;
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
        // One in twelve points has no weight to speak of (another atom's core,
        // the far tail); together they add less than 1e-11 to any integral.
        if (std::fabs(w) < 1e-15) continue;  // some Lebedev rules have negative weights
        g.x.push_back(px); g.y.push_back(py); g.z.push_back(pz); g.w.push_back(w);
      }
    }
  }
  Grid g;
  for (const Grid& q : part) {
    g.x.insert(g.x.end(), q.x.begin(), q.x.end());
    g.y.insert(g.y.end(), q.y.begin(), q.y.end());
    g.z.insert(g.z.end(), q.z.begin(), q.z.end());
    g.w.insert(g.w.end(), q.w.begin(), q.w.end());
  }
  return g;
}

}  // namespace qm
