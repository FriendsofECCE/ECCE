#include "dock/ResidueContacts.H"
#include "dock/DockMol.H"
#include "dock/DockPrep.H"
#include "dock/HBondGeometry.H"
#include "tdat/LigandSelect.H"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>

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

bool receptorCharge(const std::string& res, const std::string& atom, int& q)
{
  static const char* const kStandard[] = {"ALA","ARG","ASN","ASP","CYS","GLN","GLU","GLY","HIS",
    "ILE","LEU","LYS","MET","PHE","PRO","SER","THR","TRP","TYR","VAL"};
  bool known = false;
  for (const char* s : kStandard) if (res == s) known = true;
  q = 0;
  if (!known) return false;
  if (res == "ASP" && (atom == "OD1" || atom == "OD2")) q = -1;
  else if (res == "GLU" && (atom == "OE1" || atom == "OE2")) q = -1;
  else if (res == "LYS" && atom == "NZ") q = 1;
  else if (res == "ARG" && (atom == "NE" || atom == "NH1" || atom == "NH2")) q = 1;
  return true;
}

bool ligandFormalCharges(const std::vector<int>& el, const std::vector<int>& ligand,
                         const std::vector<LigandBond>& bonds, std::vector<int>& formal,
                         std::string& why)
{
  const int n = (int)el.size();
  formal.assign(n, 0);
  std::vector<char> isLig(n, 0);
  bool anyH = false;
  for (int i : ligand)
    if (i >= 0 && i < n) { isLig[i] = 1; anyH = anyH || el[i] == 1; }
  auto label = [&](int i) { return DockMol::symbolFromElement(el[i]) + std::to_string(i + 1); };
  if (!anyH) {
    why = "the ligand has no hydrogens (a crystal ligand usually has none), so its charges "
          "cannot be told from its bonding";
    return false;
  }
  for (int i = 0; i < n; i++)
    if (isLig[i] && DockProtonator::allowedValences(el[i]).empty()) {
      why = "ligand atom " + label(i) + " has no valence rule for its element";
      return false;
    }

  // A terminal O/S on a single bond is -1 only as part of a resonance group (carboxylate,
  // sulfonate, phosphate, nitro), where its neighbour has a double bond to another O/S.
  // A structure drawn with every bond single (a PDB import) gives S, P and N the wrong
  // valence and so wrong charges, so it is refused rather than guessed.
  {
    std::vector< std::vector<std::pair<int, double> > > adj(n);
    for (const LigandBond& b : bonds) {
      if (b.order < 0.2 || b.i < 0 || b.j < 0 || b.i >= n || b.j >= n) continue;
      adj[b.i].push_back(std::make_pair(b.j, b.order));
      adj[b.j].push_back(std::make_pair(b.i, b.order));
    }
    for (int i = 0; i < n; i++) {
      if (!isLig[i] || (el[i] != 8 && el[i] != 16) || adj[i].size() != 1) continue;
      if (std::fabs(adj[i][0].second - 1.0) > 0.01) continue;
      const int nb = adj[i][0].first;
      bool resonant = false;
      for (const std::pair<int, double>& e : adj[nb])
        if (e.first != i && (el[e.first] == 8 || el[e.first] == 16) && std::fabs(e.second - 2.0) < 0.01)
          resonant = true;
      if (!resonant) {
        why = "bond orders missing at " + label(i);
        return false;
      }
    }
  }

  // Bond-order sum from integer bonds; 1.5 bonds are resolved below.
  std::vector<int> fixedV(n, 0), nArom(n, 0);
  std::vector< std::vector<int> > arom(n);
  for (const LigandBond& b : bonds) {
    if (b.order < 0.2 || b.i < 0 || b.j < 0 || b.i >= n || b.j >= n) continue;   // non-covalent
    const int ends[2] = {b.i, b.j};
    const bool isArom = std::fabs(b.order - 1.5) < 0.01;
    const int whole = (int)std::lround(b.order);
    if (!isArom && (std::fabs(b.order - whole) > 0.01 || whole < 1 || whole > 3)) {
      const int e = isLig[b.i] ? b.i : b.j;
      if (isLig[e]) { why = "ligand atom " + label(e) + " has a bond of order " + std::to_string(b.order); return false; }
      continue;
    }
    for (int k = 0; k < 2; k++) {
      if (!isLig[ends[k]]) continue;
      if (isArom) { nArom[ends[k]]++; if (isLig[ends[1 - k]]) arom[ends[k]].push_back(ends[1 - k]); }
      else fixedV[ends[k]] += whole;
    }
  }

  // Lowest allowed valence that holds the bond-order sum (hypervalent S, P); above the
  // highest, the excess shows as a charge too large to be allowed.
  auto charge = [&](int z, int sum) {
    const std::vector<int> v = DockProtonator::allowedValences(z);
    for (int x : v) if (x >= sum) return sum - x;
    return sum - v.back();
  };
  auto allowed = [&](int z, int q) { return (z == 7 || z == 8 || z == 15 || z == 16) ? (q >= -1 && q <= 1) : q == 0; };
  std::vector<char> seen(n, 0);
  for (int start = 0; start < n; start++) {
    if (!isLig[start] || seen[start]) continue;
    std::vector<int> comp;
    comp.push_back(start); seen[start] = 1;
    for (size_t k = 0; k < comp.size(); k++)
      for (int j : arom[comp[k]]) if (!seen[j]) { seen[j] = 1; comp.push_back(j); }
    const int m = (int)comp.size();
    std::map<int, int> loc;
    for (int k = 0; k < m; k++) loc[comp[k]] = k;

    // Every Kekule form of the 1.5 bonds (a double bond on a matched pair); keep the
    // cheapest by charge, with a violation counting 100.  Forms of equal cost are the
    // resonance forms of one group.
    std::vector<int> d(m, -1), firstQ, varies(m, 0);
    int best = 1 << 30, firstSum = 0, sumsDiffer = 0;
    long nodes = 0;
    bool tooBig = false;
    std::function<void(int)> rec = [&](int k) {
      if (tooBig) return;
      if (++nodes > 300000) { tooBig = true; return; }
      while (k < m && d[k] != -1) k++;
      if (k == m) {
        std::vector<int> q(m);
        int cost = 0, sum = 0;
        for (int a = 0; a < m; a++) {
          const int at = comp[a];
          q[a] = charge(el[at], fixedV[at] + nArom[at] + d[a]);
          cost += allowed(el[at], q[a]) ? std::abs(q[a]) : 100;
          sum += q[a];
        }
        if (cost < best) { best = cost; firstQ = q; firstSum = sum; sumsDiffer = 0; varies.assign(m, 0); }
        else if (cost == best) {
          for (int a = 0; a < m; a++) if (q[a] != firstQ[a]) varies[a] = 1;
          if (sum != firstSum) sumsDiffer = 1;
        }
        return;
      }
      d[k] = 0; rec(k + 1); d[k] = -1;
      for (int j : arom[comp[k]]) {
        const int l = loc[j];
        if (d[l] != -1) continue;
        d[k] = d[l] = 1; rec(k + 1); d[k] = d[l] = -1;
      }
    };
    rec(0);
    if (tooBig) { why = "the ring system at ligand atom " + label(start) + " is too large to resolve"; return false; }
    for (int a = 0; a < m; a++)
      if (!allowed(el[comp[a]], firstQ[a])) {
        const int at = comp[a];
        why = "ligand atom " + label(at) + " does not fit a normal valence (bonds sum to " +
              std::to_string(fixedV[at] + nArom[at] + (nArom[at] ? 1 : 0)) + ")";
        return false;
      }
    if (sumsDiffer) {
      why = "the aromatic bonds at ligand atom " + label(start) + " have no unique Kekule form";
      return false;
    }
    int constSum = 0, nVar = 0;
    for (int a = 0; a < m; a++) { if (varies[a]) nVar++; else constSum += firstQ[a]; }
    const int group = firstSum - constSum;
    if (nVar && std::abs(group) > 1) {
      why = "the charge of the resonance group at ligand atom " + label(start) + " is ambiguous";
      return false;
    }
    for (int a = 0; a < m; a++) formal[comp[a]] = varies[a] ? group : firstQ[a];
  }
  return true;
}

Charges makeCharges(const std::vector<int>& el, const std::vector<std::string>& names,
                    const std::vector<int>& residueOf, const std::vector<Residue>& residues,
                    const std::vector<int>& ligand, const std::vector<LigandBond>& bonds)
{
  const int n = (int)el.size();
  Charges ch;
  ch.formal.assign(n, 0);
  ch.known.assign(n, 1);
  std::vector<char> isLig(n, 0);
  for (int i : ligand) if (i >= 0 && i < n) isLig[i] = 1;
  for (int i = 0; i < n; i++) {
    const int r = residueOf.size() == (size_t)n ? residueOf[i] : -1;
    if (isLig[i] || r < 0 || r >= (int)residues.size() || names.size() != (size_t)n) continue;
    int q = 0;
    ch.known[i] = receptorCharge(residues[r].name, names[i], q);
    ch.formal[i] = q;
  }
  std::vector<int> f;
  if (ligandFormalCharges(el, ligand, bonds, f, ch.ligandNote)) {
    for (int i : ligand) if (i >= 0 && i < n) ch.formal[i] = f[i];
  } else {
    for (int i : ligand) if (i >= 0 && i < n) ch.known[i] = 0;
  }
  return ch;
}

Result ligandContacts(const std::vector<int>& el, const std::vector<double>& xyz,
                      const std::vector<int>& residueOf, const std::vector<Residue>& residues,
                      const std::vector<int>& ligand, double hbDist, double hbAngle,
                      double distance, const Charges* charges)
{
  Result out;
  const int n = (int)el.size();
  if (xyz.size() < (size_t)3 * n || residueOf.size() != (size_t)n) return out;
  std::vector<char> isLig(n, 0);
  for (int i : ligand) if (i >= 0 && i < n) isLig[i] = 1;
  for (int z : el) if (z == 1) out.hydrogens = Hydrogens::Present;
  if (out.hydrogens == Hydrogens::None) out.hydrogenNote = "the structure has no hydrogens";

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
  if (out.hydrogens != Hydrogens::None) {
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

  // Salt bridges.  Atoms past the charge vectors are hydrogens added for the analysis.
  std::vector<char> sb(residues.size(), 0), sbUnjudged(residues.size(), 0);
  auto known = [&](int i) { return !charges || i >= (int)charges->known.size() || charges->known[i]; };
  auto formal = [&](int i) { return (charges && i < (int)charges->formal.size()) ? charges->formal[i] : 0; };
  if (!charges || charges->formal.size() != charges->known.size()) {
    out.saltBridgeNote = "no formal charges were supplied";
  } else {
    for (int i : ligand)
      if (i >= 0 && i < n && el[i] > 1 && !known(i) && out.saltBridgeNote.empty())
        out.saltBridgeNote = charges->ligandNote.empty()
            ? "the ligand's formal charges are not in its file (only SDF/MOL files carry them)"
            : charges->ligandNote;
  }
  if (out.saltBridgeNote.empty()) {
    out.saltBridges = SaltBridges::Judged;
    // A residue without a charge assignment is unjudged on its own row only.
    for (int j = 0; j < n; j++) {
      const int r = residueOf[j];
      if (isLig[j] || r < 0 || !counts[r] || touch[r] == 0 || known(j) || sbUnjudged[r]) continue;
      sbUnjudged[r] = 1;
    }
    const double cs = kSaltBridgeDistance * kSaltBridgeDistance;
    for (int i : ligand) {
      const int qi = (i >= 0 && i < n && el[i] > 1) ? formal(i) : 0;
      if (qi == 0) continue;
      for (int j = 0; j < n; j++) {
        const int r = residueOf[j];
        if (isLig[j] || r < 0 || !counts[r] || sb[r] || sbUnjudged[r] || el[j] <= 1) continue;
        if (formal(j) * qi < 0 && d2(xyz, i, j) <= cs) sb[r] = 1;
      }
      // Shown by the hook so a 0 can be told from a near miss.
      for (int j = 0; j < n; j++) {
        if (isLig[j] || residueOf[j] < 0 || el[j] <= 1 || formal(j) * qi >= 0) continue;
        const double d = std::sqrt(d2(xyz, i, j));
        if (out.saltBridgeMin < 0 || d < out.saltBridgeMin) out.saltBridgeMin = d;
      }
    }
  }

  for (size_t r : topByCount(touch)) {
    Contact c;
    c.saltBridge = sb[r] != 0;
    c.saltBridgeUnjudged = sbUnjudged[r] != 0;
    c.residue = residues[r];
    c.contacts = touch[r];
    c.hbond = hb[r] != 0;
    out.shown.push_back(c);
    if (c.saltBridgeUnjudged) {
      if (!out.unjudgedResidues.empty()) out.unjudgedResidues += ", ";
      out.unjudgedResidues += c.residue.name + std::to_string(c.residue.number);
    }
  }
  return out;
}

const char* hydrogensWord(const Result& r)
{
  return r.hydrogens == Hydrogens::Present ? "yes" : r.hydrogens == Hydrogens::Added ? "added" : "no";
}

const char* saltBridgesWord(const Result& r)
{
  return r.saltBridges == SaltBridges::Judged ? "yes" : "no";
}

std::string saltBridgeLegend(const Result& r)
{
  if (r.saltBridges == SaltBridges::Judged) {
    if (r.unjudgedResidues.empty()) return "";
    return "salt bridges could not be judged for " + r.unjudgedResidues +
           " (no charge assignment), marked ?";
  }
  return "salt bridges could not be judged (" + r.saltBridgeNote + ")";
}

std::string hydrogenLegend(const Result& r)
{
  if (r.hydrogens == Hydrogens::Added)
    return "hydrogens added for this analysis (receptor, placed here; not observed in the "
           "structure), so a marked hydrogen bond is a geometry test on them";
  if (r.hydrogens == Hydrogens::None)
    return "hydrogens not present - contacts only (" + r.hydrogenNote + ")";
  return "";
}

Result ligandContactsAddingH(const std::vector<int>& el, const std::vector<double>& xyz,
                             const std::vector<int>& residueOf,
                             const std::vector<Residue>& residues,
                             const std::vector<std::string>& names,
                             const std::vector<int>& ligand, double hbDist, double hbAngle,
                             double distance, const Charges* charges)
{
  Result r = ligandContacts(el, xyz, residueOf, residues, ligand, hbDist, hbAngle, distance, charges);
  if (r.hydrogens != Hydrogens::None) return r;
  const int n = (int)el.size();
  if (n == 0 || xyz.size() < (size_t)3 * n || residueOf.size() != (size_t)n) return r;
  if (names.size() != (size_t)n) {
    r.hydrogenNote = "the structure has no hydrogens and no atom names to place them from";
    return r;
  }

  std::vector<char> isLig(n, 0);
  for (int i : ligand) if (i >= 0 && i < n) isLig[i] = 1;
  DockMol mol;
  for (int i = 0; i < n; i++) {
    DockAtom a;
    a.z = el[i]; a.x = xyz[3*i]; a.y = xyz[3*i+1]; a.zc = xyz[3*i+2];
    const int ri = residueOf[i];
    // The ligand gets no name and no residue so that no receptor template matches it.
    if (!isLig[i] && ri >= 0) {
      a.name = names[i];
      a.resName = residues[ri].name;
      a.resSeq = residues[ri].number;
      a.chain = std::string(1, residues[ri].chain);
    } else a.resName = "LIG";
    mol.atoms.push_back(a);
  }
  mol.perceive(true);
  int added = 0;
  try { added = DockProtonator::addPolarHydrogens(mol); }
  catch (const std::exception& e) {
    r.hydrogenNote = std::string("placing hydrogens failed: ") + e.what();
    return r;
  }
  if (added <= 0 || mol.numAtoms() != n + added) {
    r.hydrogenNote = "no hydrogens could be placed on the receptor";
    return r;
  }
  // The copy must still be these atoms, or the indices below mean nothing.
  for (int i = 0; i < n; i++)
    if (mol.atoms[i].z != el[i] || mol.atoms[i].x != xyz[3*i]) {
      r.hydrogenNote = "hydrogen placement changed the atoms; analysis skipped";
      return r;
    }

  std::vector<int> el2 = el, res2 = residueOf;
  std::vector<double> xyz2 = xyz;
  el2.resize(n + added, 1); res2.resize(n + added, -1);
  for (int h = n; h < n + added; h++) {
    xyz2.push_back(mol.atoms[h].x); xyz2.push_back(mol.atoms[h].y); xyz2.push_back(mol.atoms[h].zc);
  }
  for (const DockBond& b : mol.bonds) {
    const int lo = std::min(b.i, b.j), hi = std::max(b.i, b.j);
    if (hi >= n && lo < n) res2[hi] = residueOf[lo];
  }
  Result out = ligandContacts(el2, xyz2, res2, residues, ligand, hbDist, hbAngle, distance, charges);
  out.hydrogens = Hydrogens::Added;
  out.hydrogenNote = std::to_string(added) + " receptor hydrogens";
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
