/**
 * @file HBondRule.H
 * The one hydrogen-bond rule of ECCE (#693): donor N/O/F/S, acceptor N/O/F/S
 * (and Cl-/Br- ions without a covalent bond, where the caller allows them),
 * donor-acceptor distance at most maxDist and the angle H-D...A at most
 * maxAngle, the acceptor taken at its nearest periodic image when a cell is
 * known.  The 3-D view, the Contacts table, ecce-contacts and the docking
 * contacts all test through here, so that what is drawn and what is listed
 * cannot part again.  Header only, no ECCE types.
 */
#ifndef HBONDRULE_HH
#define HBONDRULE_HH

#include <algorithm>
#include <cmath>
#include <vector>

namespace HBondRule {

constexpr double kMaxDistance = 3.5;   ///< D...A, Angstrom (gmx hbond: 0.35 nm)
constexpr double kMaxAngle = 30.0;     ///< H-D...A, degrees

inline bool donorElement(int z) { return z == 7 || z == 8 || z == 9 || z == 16; }
inline bool acceptorElement(int z) { return z == 7 || z == 8 || z == 9 || z == 16; }
inline bool halideElement(int z) { return z == 17 || z == 35; }

/// dh = H - donor, da = acceptor - donor (the latter already minimum-image reduced).
inline bool geometryOk(const double dh[3], const double da[3], double maxDist, double maxAngleDeg)
{
  const double dhLen = std::sqrt(dh[0]*dh[0] + dh[1]*dh[1] + dh[2]*dh[2]);
  const double len = std::sqrt(da[0]*da[0] + da[1]*da[1] + da[2]*da[2]);
  if (dhLen < 1e-6 || len > maxDist || len < 1e-6) return false;
  const double cosMin = std::cos(maxAngleDeg * M_PI / 180.0);
  return (dh[0]*da[0] + dh[1]*da[1] + dh[2]*da[2]) / (dhLen * len) >= cosMin;
}

/// The lattice vectors a, b, c (rows of v); not periodic without them or when flat.
struct Cell {
  double a[3][3];
  double cr[3][3];   ///< a_j x a_k / V: fractional coordinate i is d . cr[i]
  bool periodic = false;

  Cell() {}
  explicit Cell(const double v[9])
  {
    for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) a[i][k] = v[3*i + k];
    double c[3][3];
    cross(a[1], a[2], c[0]);
    cross(a[2], a[0], c[1]);
    cross(a[0], a[1], c[2]);
    const double vol = dot(a[0], c[0]);
    if (std::fabs(vol) <= 1e-8) return;
    for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) cr[i][k] = c[i][k] / vol;
    periodic = true;
  }
  static double dot(const double p[3], const double q[3])
  { return p[0]*q[0] + p[1]*q[1] + p[2]*q[2]; }
  static void cross(const double p[3], const double q[3], double out[3])
  {
    out[0] = p[1]*q[2] - p[2]*q[1];
    out[1] = p[2]*q[0] - p[0]*q[2];
    out[2] = p[0]*q[1] - p[1]*q[0];
  }
  /// d becomes its shortest image: round to the nearest cell, then try the 26
  /// neighbours, since a skewed cell's rounding is not always the minimum.
  void reduce(double d[3]) const
  {
    if (!periodic) return;
    double f[3], base[3];
    for (int i = 0; i < 3; i++) f[i] = std::floor(dot(d, cr[i]) + 0.5);
    for (int k = 0; k < 3; k++) base[k] = d[k] - f[0]*a[0][k] - f[1]*a[1][k] - f[2]*a[2][k];
    double best[3] = {base[0], base[1], base[2]}, bl = dot(base, base);
    for (int i = -1; i <= 1; i++)
      for (int j = -1; j <= 1; j++)
        for (int l = -1; l <= 1; l++) {
          if (!i && !j && !l) continue;
          double t[3];
          for (int k = 0; k < 3; k++) t[k] = base[k] + i*a[0][k] + j*a[1][k] + l*a[2][k];
          const double tl = dot(t, t);
          if (tl < bl) { bl = tl; best[0] = t[0]; best[1] = t[1]; best[2] = t[2]; }
        }
    d[0] = best[0]; d[1] = best[1]; d[2] = best[2];
  }
};

struct Found {
  int donor, h, acceptor;
  double da[3];      ///< acceptor (nearest image) - donor
};

/// Every hydrogen bond.  xyz: 3 numbers per atom; donorOf[i]: the donor of
/// hydrogen i, -1 for any other atom; acceptor[i] nonzero for the atoms that
/// may accept; skip(d, a) true when a may not accept from d (bonded to it).
/// In the order of the hydrogens, then of the acceptors.
template <class Skip>
std::vector<Found> search(const std::vector<double>& xyz, const std::vector<int>& donorOf,
                          const std::vector<char>& acceptor, const Cell& cell,
                          double maxDist, double maxAngle, Skip skip)
{
  std::vector<Found> out;
  const int n = (int)donorOf.size();
  if (maxDist <= 0 || n < 2 || xyz.size() < 3 * (size_t)n || acceptor.size() < (size_t)n)
    return out;

  // Acceptors in bins at least maxDist wide: over wrapped fractional
  // coordinates with a cell, over the bounding box without one.
  int ng[3] = {1, 1, 1};
  double lo[3] = {0, 0, 0}, width = maxDist;
  if (cell.periodic) {
    for (int i = 0; i < 3; i++) {
      const double h = 1.0 / std::sqrt(Cell::dot(cell.cr[i], cell.cr[i]));
      ng[i] = std::max(1, (int)std::floor(h / maxDist));
    }
  } else {
    double hi[3] = {0, 0, 0};
    for (int k = 0; k < 3; k++) { lo[k] = hi[k] = xyz[k]; }
    for (int i = 1; i < n; i++)
      for (int k = 0; k < 3; k++) {
        lo[k] = std::min(lo[k], xyz[3*i + k]);
        hi[k] = std::max(hi[k], xyz[3*i + k]);
      }
    // Molecules far apart must not ask for millions of empty bins.
    for (;;) {
      double cells = 1;
      for (int k = 0; k < 3; k++) {
        ng[k] = (int)std::min(1e6, std::floor((hi[k] - lo[k]) / width) + 1);
        cells *= ng[k];
      }
      if (cells <= 4e6) break;
      width *= 2;
    }
  }
  auto binOf = [&](int i, int idx[3]) {
    const double *p = &xyz[3*i];
    for (int k = 0; k < 3; k++) {
      double f;
      if (cell.periodic) { f = Cell::dot(p, cell.cr[k]); f -= std::floor(f); f *= ng[k]; }
      else f = (p[k] - lo[k]) / width;
      idx[k] = std::max(0, std::min(ng[k] - 1, (int)f));
    }
  };
  std::vector<std::vector<int>> bins((size_t)ng[0] * ng[1] * ng[2]);
  for (int i = 0; i < n; i++)
    if (acceptor[i]) {
      int idx[3];
      binOf(i, idx);
      bins[((size_t)idx[0] * ng[1] + idx[1]) * ng[2] + idx[2]].push_back(i);
    }

  std::vector<int> cand;
  for (int h = 0; h < n; h++) {
    const int d = donorOf[h];
    if (d < 0 || d >= n) continue;
    int idx[3];
    binOf(d, idx);
    cand.clear();
    // With fewer than 3 bins on an axis the periodic neighbours coincide.
    size_t seen[27];
    int nseen = 0;
    for (int x = -1; x <= 1; x++)
      for (int y = -1; y <= 1; y++)
        for (int z = -1; z <= 1; z++) {
          int b[3] = {idx[0] + x, idx[1] + y, idx[2] + z};
          bool inside = true;
          for (int k = 0; k < 3; k++) {
            if (cell.periodic) b[k] = (b[k] % ng[k] + ng[k]) % ng[k];
            else if (b[k] < 0 || b[k] >= ng[k]) inside = false;
          }
          if (!inside) continue;
          const size_t at = ((size_t)b[0] * ng[1] + b[1]) * ng[2] + b[2];
          if (std::find(seen, seen + nseen, at) != seen + nseen) continue;
          seen[nseen++] = at;
          cand.insert(cand.end(), bins[at].begin(), bins[at].end());
        }
    std::sort(cand.begin(), cand.end());
    double dh[3];
    for (int k = 0; k < 3; k++) dh[k] = xyz[3*h + k] - xyz[3*d + k];
    cell.reduce(dh);
    for (int a : cand) {
      if (a == d || a == h || skip(d, a)) continue;
      Found f{d, h, a, {0, 0, 0}};
      for (int k = 0; k < 3; k++) f.da[k] = xyz[3*a + k] - xyz[3*d + k];
      cell.reduce(f.da);
      if (geometryOk(dh, f.da, maxDist, maxAngle)) out.push_back(f);
    }
  }
  return out;
}

}

#endif
