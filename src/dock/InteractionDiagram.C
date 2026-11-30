/**
 * The analysis behind a 2-D ligand-interaction diagram (#1295).
 *
 * Three interaction kinds are decided here: hydrogen bond, hydrophobic
 * contact, plain close contact.  Salt bridges, pi stacking, halogen bonds and
 * water-mediated bridges are NOT distinguished -- each needs either formal
 * charges or ring perception that the pose data does not carry on its own,
 * and guessing them wrongly is worse in a teaching picture than not drawing
 * them.  A residue reported as a plain contact may be any of those.
 */
#include "dock/InteractionDiagram.H"
#include "dock/HBondGeometry.H"

#include <algorithm>
#include <cmath>
#include <limits>

namespace InteractionDiagram {

const char *kindName(Kind k)
{
  switch (k) {
    case Kind::HydrogenBond: return "hydrogen bond";
    case Kind::Hydrophobic:  return "hydrophobic";
    default:                 return "contact";
  }
}

namespace {

inline bool apolar(int z) { return z == 6 || z == 16; }

double dist(const std::vector<double>& x, int a, int b)
{
  double s = 0;
  for (int k = 0; k < 3; k++) { double d = x[3*a+k] - x[3*b+k]; s += d*d; }
  return std::sqrt(s);
}

/// Cyclic Jacobi on a 3x3 symmetric matrix; eigenvectors in the columns of v,
/// eigenvalues in d.  Small and exact enough, and bit-for-bit repeatable.
void jacobi3(double a[3][3], double d[3], double v[3][3])
{
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) v[i][j] = (i == j) ? 1.0 : 0.0;
  for (int sweep = 0; sweep < 32; sweep++) {
    double off = 0;
    for (int p = 0; p < 2; p++) for (int q = p+1; q < 3; q++) off += a[p][q]*a[p][q];
    if (off < 1e-24) break;
    for (int p = 0; p < 2; p++) for (int q = p+1; q < 3; q++) {
      if (std::fabs(a[p][q]) < 1e-18) continue;
      const double theta = (a[q][q] - a[p][p]) / (2 * a[p][q]);
      const double t = (theta >= 0 ? 1.0 : -1.0) /
                       (std::fabs(theta) + std::sqrt(theta*theta + 1));
      const double c = 1 / std::sqrt(t*t + 1), s = t * c;
      for (int k = 0; k < 3; k++) {
        const double akp = a[k][p], akq = a[k][q];
        a[k][p] = c*akp - s*akq;
        a[k][q] = s*akp + c*akq;
      }
      for (int k = 0; k < 3; k++) {
        const double apk = a[p][k], aqk = a[q][k];
        a[p][k] = c*apk - s*aqk;
        a[q][k] = s*apk + c*aqk;
      }
      for (int k = 0; k < 3; k++) {
        const double vkp = v[k][p], vkq = v[k][q];
        v[k][p] = c*vkp - s*vkq;
        v[k][q] = s*vkp + c*vkq;
      }
    }
  }
  for (int i = 0; i < 3; i++) d[i] = a[i][i];
}

/// The plane the ligand is widest in, with the eigenvector signs pinned so the
/// same pose always gives the same picture (Jacobi fixes the axes, not their sign).
void ligandPlane(const std::vector<double>& xyz, const std::vector<int>& atoms,
                 const double centre[3], double u[3], double v[3])
{
  double cov[3][3] = {{0,0,0},{0,0,0},{0,0,0}};
  for (int i : atoms) {
    double p[3];
    for (int k = 0; k < 3; k++) p[k] = xyz[3*i+k] - centre[k];
    for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) cov[a][b] += p[a]*p[b];
  }
  double d[3], vec[3][3];
  jacobi3(cov, d, vec);
  int order[3] = {0, 1, 2};
  std::sort(order, order+3, [&](int a, int b) { return d[a] > d[b]; });
  for (int k = 0; k < 3; k++) { u[k] = vec[k][order[0]]; v[k] = vec[k][order[1]]; }
  auto pin = [](double w[3]) {
    int big = 0;
    for (int k = 1; k < 3; k++) if (std::fabs(w[k]) > std::fabs(w[big]) + 1e-12) big = k;
    if (w[big] < 0) for (int k = 0; k < 3; k++) w[k] = -w[k];
  };
  pin(u);
  pin(v);
}

/// Angular positions on one ring: start from the preferred angles, cut the
/// circle at the widest gap, then push neighbours apart in order.  If the ring
/// cannot be made to fit, spread evenly -- a slightly wrong angle is better
/// than two labels on top of each other.
std::vector<double> spread(std::vector<double> want, double gap)
{
  const size_t n = want.size();
  if (n == 0) return want;
  const double twoPi = 2 * M_PI;
  std::vector<size_t> idx(n);
  for (size_t i = 0; i < n; i++) idx[i] = i;
  std::stable_sort(idx.begin(), idx.end(), [&](size_t a, size_t b) { return want[a] < want[b]; });

  size_t cut = 0;
  double widest = -1;
  for (size_t i = 0; i < n; i++) {
    const size_t j = (i + 1) % n;
    double g = want[idx[j]] - want[idx[i]];
    if (j == 0) g += twoPi;
    if (g > widest + 1e-12) { widest = g; cut = j; }
  }
  std::vector<size_t> ord(n);
  for (size_t i = 0; i < n; i++) ord[i] = idx[(cut + i) % n];

  std::vector<double> a(n);
  a[0] = want[ord[0]];
  for (size_t i = 1; i < n; i++) {
    a[i] = want[ord[i]];
    while (a[i] < a[i-1]) a[i] += twoPi;
  }
  for (int pass = 0; pass < 16; pass++) {
    for (size_t i = 1; i < n; i++) a[i] = std::max(a[i], a[i-1] + gap);
    if (n > 1 && a[n-1] + gap > a[0] + twoPi) {
      a[n-1] = a[0] + twoPi - gap;
      for (size_t i = n - 1; i > 0; i--) a[i-1] = std::min(a[i-1], a[i] - gap);
    }
  }
  bool ok = true;
  for (size_t i = 1; i < n && ok; i++) ok = (a[i] - a[i-1] >= gap - 1e-9);
  if (n > 1 && a[0] + twoPi - a[n-1] < gap - 1e-9) ok = false;
  if (!ok) for (size_t i = 0; i < n; i++) a[i] = a[0] + twoPi * (double)i / (double)n;

  std::vector<double> out(n);
  for (size_t i = 0; i < n; i++) out[ord[i]] = a[i];
  return out;
}

}

Diagram build(const std::vector<int>& el, const std::vector<double>& xyz,
              const std::vector<int>& residueOf,
              const std::vector<ResidueContacts::Residue>& residues,
              const std::vector<int>& ligand, const Options& opt)
{
  Diagram out;
  const int n = (int)el.size();
  if (n == 0 || xyz.size() < (size_t)3*n || residueOf.size() != (size_t)n) return out;

  std::vector<char> isLig(n, 0);
  for (int i : ligand) if (i >= 0 && i < n) {
    isLig[i] = 1;
    if (el[i] > 1) out.ligandAtoms.push_back(i);
  }
  std::sort(out.ligandAtoms.begin(), out.ligandAtoms.end());
  if (out.ligandAtoms.empty()) return out;

  for (int i : out.ligandAtoms) for (int k = 0; k < 3; k++) out.centroid[k] += xyz[3*i+k];
  for (int k = 0; k < 3; k++) out.centroid[k] /= (double)out.ligandAtoms.size();
  ligandPlane(xyz, out.ligandAtoms, out.centroid, out.axisU, out.axisV);

  auto project = [&](const double p[3], double& pu, double& pv) {
    double d[3];
    for (int k = 0; k < 3; k++) d[k] = p[k] - out.centroid[k];
    pu = d[0]*out.axisU[0] + d[1]*out.axisU[1] + d[2]*out.axisU[2];
    pv = d[0]*out.axisV[0] + d[1]*out.axisV[1] + d[2]*out.axisV[2];
  };
  for (int i : out.ligandAtoms) {
    double pu, pv;
    project(&xyz[3*i], pu, pv);
    out.ligandXY.push_back(pu);
    out.ligandXY.push_back(pv);
    out.ligandRadius = std::max(out.ligandRadius, std::sqrt(pu*pu + pv*pv));
  }

  // Which residues, and whether each is hydrogen bonded, is ResidueContacts'
  // answer (#1294): the diagram must agree with the Poses panel.
  const ResidueContacts::Result picked =
      ResidueContacts::ligandContacts(el, xyz, residueOf, residues, ligand,
                                      opt.hbondMaxDist, opt.hbondMaxAngle, opt.distance);
  out.total = picked.total;
  out.hasHydrogens = picked.hasHydrogens;

  // Residue index of each kept residue, so the detail pass knows its atoms.
  std::vector<int> keptOf(residues.size(), -1);
  for (size_t s = 0; s < picked.shown.size() && s < opt.max; s++) {
    const ResidueContacts::Contact& c = picked.shown[s];
    for (size_t r = 0; r < residues.size(); r++)
      if (residues[r].number == c.residue.number && residues[r].chain == c.residue.chain &&
          residues[r].name == c.residue.name && keptOf[r] < 0) { keptOf[r] = (int)s; break; }
    Interaction in;
    in.residue = c.residue;
    in.contacts = c.contacts;
    in.kind = c.hbond ? Kind::HydrogenBond : Kind::Contact;
    in.closest = std::numeric_limits<double>::infinity();
    out.residues.push_back(in);
  }
  if (out.residues.empty()) return out;

  // Per-residue detail the shared contact API does not carry: which ligand
  // atoms are touched, how close, and whether any of it is carbon on carbon.
  std::vector<double> dirU(out.residues.size(), 0), dirV(out.residues.size(), 0);
  std::vector<char> hydrophobic(out.residues.size(), 0);
  std::vector<int> dirCount(out.residues.size(), 0);
  for (int j = 0; j < n; j++) {
    const int r = residueOf[j];
    if (isLig[j] || el[j] <= 1 || r < 0 || keptOf[r] < 0) continue;
    const size_t s = (size_t)keptOf[r];
    bool touches = false;
    for (int i : out.ligandAtoms) {
      const double d = dist(xyz, i, j);
      if (d > opt.distance) continue;
      touches = true;
      if (d < out.residues[s].closest) { out.residues[s].closest = d; out.residues[s].anchor = i; }
      if (d <= opt.apolarDistance && apolar(el[i]) && apolar(el[j])) hydrophobic[s] = 1;
      out.residues[s].ligandAtoms.push_back(i);
    }
    if (touches) {
      double pu, pv;
      project(&xyz[3*j], pu, pv);
      dirU[s] += pu;
      dirV[s] += pv;
      dirCount[s]++;
    }
  }

  // Hydrogen-bonded ligand atoms, by the shared geometry test, for the residues
  // ResidueContacts already marked: the connector has to point somewhere.
  if (out.hasHydrogens) {
    for (int h = 0; h < n; h++) {
      if (el[h] != 1) continue;
      int donor = -1;
      double best = 1.3;
      for (int j = 0; j < n; j++) {
        if (j == h || !HBondGeometry::donorElement(el[j])) continue;
        const double d = dist(xyz, h, j);
        if (d < best) { best = d; donor = j; }
      }
      if (donor < 0) continue;
      const bool ligandH = isLig[donor] != 0;
      double dh[3];
      for (int k = 0; k < 3; k++) dh[k] = xyz[3*h+k] - xyz[3*donor+k];
      for (int a = 0; a < n; a++) {
        if (a == donor || a == h || !HBondGeometry::acceptorElement(el[a])) continue;
        if ((isLig[a] != 0) == ligandH) continue;
        const int r = ligandH ? residueOf[a] : residueOf[donor];
        if (r < 0 || keptOf[r] < 0) continue;
        double da[3];
        for (int k = 0; k < 3; k++) da[k] = xyz[3*a+k] - xyz[3*donor+k];
        if (!HBondGeometry::geometryOk(dh, da, opt.hbondMaxDist, opt.hbondMaxAngle)) continue;
        Interaction& in = out.residues[keptOf[r]];
        if (in.kind == Kind::HydrogenBond) in.hbondAtoms.push_back(ligandH ? donor : a);
      }
    }
  }

  for (size_t s = 0; s < out.residues.size(); s++) {
    Interaction& in = out.residues[s];
    std::sort(in.ligandAtoms.begin(), in.ligandAtoms.end());
    in.ligandAtoms.erase(std::unique(in.ligandAtoms.begin(), in.ligandAtoms.end()),
                         in.ligandAtoms.end());
    std::sort(in.hbondAtoms.begin(), in.hbondAtoms.end());
    in.hbondAtoms.erase(std::unique(in.hbondAtoms.begin(), in.hbondAtoms.end()),
                        in.hbondAtoms.end());
    if (!std::isfinite(in.closest)) in.closest = 0;
    if (in.kind != Kind::HydrogenBond && hydrophobic[s]) in.kind = Kind::Hydrophobic;
    if (!in.hbondAtoms.empty()) in.anchor = in.hbondAtoms.front();
  }

  // Layout.  Preferred angle = where the residue actually is, seen in the
  // ligand's plane; preferred radius grows with how far it sits from the
  // ligand, so the picture keeps the near-far order of the real site.
  const double need = 2 * opt.label + opt.gap;     ///< centre-to-centre room a label wants
  const double base = out.ligandRadius + opt.margin + opt.label;
  std::vector<double> want(out.residues.size(), 0), pref(out.residues.size(), 0);
  for (size_t s = 0; s < out.residues.size(); s++) {
    const double len = std::sqrt(dirU[s]*dirU[s] + dirV[s]*dirV[s]);
    // A residue straight above or below the ligand plane projects onto nothing;
    // fan those out by rank rather than stacking them all at angle 0.
    want[s] = (len > 1e-6) ? std::atan2(dirV[s], dirU[s])
                           : 2 * M_PI * (double)s / (double)out.residues.size();
    if (want[s] < 0) want[s] += 2 * M_PI;
    pref[s] = base + out.residues[s].closest;
  }

  std::vector<size_t> order(out.residues.size());
  for (size_t i = 0; i < order.size(); i++) order[i] = i;
  std::stable_sort(order.begin(), order.end(),
                   [&](size_t a, size_t b) { return pref[a] < pref[b]; });

  // Rings are a full label-width apart, so two residues on different rings can
  // never overlap whatever their angles; only within a ring is a gap needed.
  size_t placed = 0;
  for (int ring = 0; placed < order.size(); ring++) {
    const double R = base + ring * need;
    const double g = 2 * std::asin(std::min(1.0, need / (2 * R)));
    size_t cap = (g > 0) ? (size_t)std::floor(2 * M_PI / g) : out.residues.size();
    if (cap < 1) cap = 1;
    std::vector<size_t> here;
    for (size_t k = placed; k < order.size() && here.size() < cap; k++) here.push_back(order[k]);
    placed += here.size();
    std::vector<double> a;
    for (size_t s : here) a.push_back(want[s]);
    a = spread(a, g);
    for (size_t k = 0; k < here.size(); k++) {
      Interaction& in = out.residues[here[k]];
      in.ring = ring;
      in.radius = R;
      in.angle = a[k];
      in.x = R * std::cos(a[k]);
      in.y = R * std::sin(a[k]);
    }
  }
  return out;
}

double minSeparation(const Diagram& d)
{
  double best = std::numeric_limits<double>::infinity();
  for (size_t i = 0; i < d.residues.size(); i++)
    for (size_t j = i + 1; j < d.residues.size(); j++) {
      const double dx = d.residues[i].x - d.residues[j].x;
      const double dy = d.residues[i].y - d.residues[j].y;
      best = std::min(best, std::sqrt(dx*dx + dy*dy));
    }
  return best;
}

}
