#include "dock/ResidueContacts.H"
#include "dock/HBondGeometry.H"
#include "tdat/LigandSelect.H"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace ResidueContacts {

std::vector<size_t> topByCount(const std::vector<int>& counts, size_t max)
{
  std::vector<size_t> idx;
  for (size_t i = 0; i < counts.size(); i++) if (counts[i] > 0) idx.push_back(i);
  std::stable_sort(idx.begin(), idx.end(),
                   [&](size_t a, size_t b) { return counts[a] > counts[b]; });
  if (idx.size() > max) idx.resize(max);
  return idx;
}

namespace {
double d2(const std::vector<double>& x, int a, int b)
{
  double s = 0;
  for (int k = 0; k < 3; k++) { double d = x[3*a+k] - x[3*b+k]; s += d*d; }
  return s;
}
}

Result ligandContacts(const std::vector<int>& el, const std::vector<double>& xyz,
                      const std::vector<int>& residueOf, const std::vector<Residue>& residues,
                      const std::vector<int>& ligand, double hbDist, double hbAngle,
                      double distance)
{
  Result out;
  const int n = (int)el.size();
  if (xyz.size() < (size_t)3 * n || residueOf.size() != (size_t)n) return out;
  std::vector<char> isLig(n, 0);
  for (int i : ligand) if (i >= 0 && i < n) isLig[i] = 1;
  for (int z : el) if (z == 1) out.hasHydrogens = true;

  // Residues that can count: not water, ion or additive.
  std::vector<char> counts(residues.size(), 1);
  for (size_t r = 0; r < residues.size(); r++)
    counts[r] = LigandSelect::residueClass(residues[r].name) == LigandSelect::RES_POLYMER ||
                LigandSelect::residueClass(residues[r].name) == LigandSelect::RES_OTHER;

  const double cut2 = distance * distance;
  std::vector<int> touch(residues.size(), 0);
  for (int i : ligand) {
    if (i < 0 || i >= n || el[i] <= 1) continue;
    std::set<int> hit;
    for (int j = 0; j < n; j++) {
      const int r = residueOf[j];
      if (isLig[j] || el[j] <= 1 || r < 0 || !counts[r] || hit.count(r)) continue;
      if (d2(xyz, i, j) <= cut2) hit.insert(r);
    }
    for (int r : hit) touch[r]++;
  }
  for (int t : touch) if (t > 0) out.total++;

  // Hydrogen bonds between the ligand and each residue, from the shared geometry test.
  std::vector<char> hb(residues.size(), 0);
  if (out.hasHydrogens) {
    for (int h = 0; h < n; h++) {
      if (el[h] != 1) continue;
      int donor = -1;
      double best = 1.3 * 1.3;
      for (int j = 0; j < n; j++) {
        if (j == h || !HBondGeometry::donorElement(el[j])) continue;
        const double d = d2(xyz, h, j);
        if (d < best) { best = d; donor = j; }
      }
      if (donor < 0) continue;
      const bool ligandH = isLig[h] != 0;
      double dh[3];
      for (int k = 0; k < 3; k++) dh[k] = xyz[3*h+k] - xyz[3*donor+k];
      for (int a = 0; a < n; a++) {
        if (a == donor || a == h || !HBondGeometry::acceptorElement(el[a])) continue;
        if ((isLig[a] != 0) == ligandH) continue;   // one side the ligand, the other the receptor
        const int r = ligandH ? residueOf[a] : residueOf[donor];
        if (r < 0 || !counts[r] || touch[r] == 0 || hb[r]) continue;
        double da[3];
        for (int k = 0; k < 3; k++) da[k] = xyz[3*a+k] - xyz[3*donor+k];
        if (HBondGeometry::geometryOk(dh, da, hbDist, hbAngle)) hb[r] = 1;
      }
    }
  }

  for (size_t r : topByCount(touch)) {
    Contact c;
    c.residue = residues[r];
    c.contacts = touch[r];
    c.hbond = hb[r] != 0;
    out.shown.push_back(c);
  }
  return out;
}

Reference inputReference(const Box& box, const std::vector<int>& inEl,
                         const std::vector<double>& inXyz, const std::vector<int>& poseEl,
                         const std::vector<int>& ligand, int minReceptor)
{
  Reference ref;
  const int n = (int)inEl.size();
  if (n == 0 || inEl != poseEl || inXyz.size() != (size_t)3 * n) {
    ref.why = "the pose and the input structure do not have matching atoms";
    return ref;
  }
  std::vector<char> isLig(n, 0);
  for (int i : ligand)
    if (i >= 0 && i < n) { isLig[i] = 1; if (inEl[i] > 1) ref.atoms.push_back(i); }
  if (ref.atoms.empty()) {
    ref.why = "the ligand has no heavy atoms";
    return ref;
  }
  if (!box.valid) {
    ref.why = "no search box recorded for this run";
    return ref;
  }
  auto inside = [&](int i) {
    for (int k = 0; k < 3; k++)
      if (std::fabs(inXyz[3*i+k] - box.centre[k]) > box.size[k] / 2) return false;
    return true;
  };
  bool all = true;
  for (int i : ref.atoms) all = all && inside(i);
  int receptor = 0;
  for (int i = 0; i < n; i++) if (!isLig[i] && inside(i)) receptor++;
  // Two different faults, and a user told the wrong one looks in the wrong
  // place: the ligand may sit squarely in a box that is itself off the protein.
  if (!all) {
    ref.why = "the ligand's input position is not in the search box";
    return ref;
  }
  if (receptor < minReceptor) {
    ref.why = "the search box holds almost none of the receptor";
    return ref;
  }
  ref.ok = true;
  return ref;
}

double rmsdInPlace(const Reference& ref, const std::vector<double>& pose,
                   const std::vector<double>& in)
{
  double s = 0;
  for (int i : ref.atoms)
    for (int k = 0; k < 3; k++) { double d = pose[3*i+k] - in[3*i+k]; s += d*d; }
  return ref.atoms.empty() ? 0.0 : std::sqrt(s / ref.atoms.size());
}

}
