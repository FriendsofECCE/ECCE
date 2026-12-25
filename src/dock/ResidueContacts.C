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
std::string trim(const std::string& s)
{
  size_t a = s.find_first_not_of(' ');
  if (a == std::string::npos) return "";
  return s.substr(a, s.find_last_not_of(' ') - a + 1);
}

bool isHalogenZ(int z) { return z == 17 || z == 35 || z == 53; }

// A names array of the right length but empty throughout is a structure with no PDB
// names at all, which cannot name a side chain: say unjudged rather than report none.
bool anyNamed(const std::vector<std::string>& names)
{
  for (const std::string& s : names) if (!trim(s).empty()) return true;
  return false;
}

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
                      double distance, const Charges* charges,
                      const std::vector<std::string>* names,
                      const std::vector<LigandBond>* bonds)
{
  Result out;
  const int n = (int)el.size();
  if (xyz.size() < (size_t)3 * n || residueOf.size() != (size_t)n) return out;
  std::vector<char> isLig(n, 0);
  for (int i : ligand) if (i >= 0 && i < n) isLig[i] = 1;
  for (int z : el) if (z == 1) out.hydrogens = Hydrogens::Present;
  if (out.hydrogens == Hydrogens::None) out.hydrogenNote = "the structure has no hydrogens";

  // A structure stored without its PDB records has no residue to name, which is a
  // different statement from "no residue is in contact" (#1414).
  bool haveResidues = false;
  for (int j = 0; j < n && !haveResidues; j++)
    if (!isLig[j] && residueOf[j] >= 0) haveResidues = true;
  if (!haveResidues)
    out.residueNote = "the stored structure carries no residue information";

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

  // Ring interactions and halogen bonds (#1369).  All three need the ligand's bonds:
  // without them there is nothing to perceive a ring from and no neighbour to take the
  // halogen's angle at, and a guess would put a named interaction on the picture.
  std::vector<char> pipi(residues.size(), 0), catpi(residues.size(), 0),
                    halo(residues.size(), 0);
  if (bonds == NULL || bonds->empty())
    out.ringNote = "the ligand's bonds are not in the pose "
                   "(a PDBQT carries none, so rings cannot be perceived)";
  else if (names == NULL || names->size() != (size_t)n || !anyNamed(*names))
    out.ringNote = "the structure carries no PDB atom names, so the receptor's "
                   "aromatic side chains cannot be identified";
  if (out.ringNote.empty()) {
    out.rings = Rings::Judged;
    const std::vector<AromaticRing> lig = ligandRings(el, xyz, ligand, *bonds);
    const std::vector<AromaticRing> rec = receptorRings(el, xyz, *names, residueOf, residues);
    out.ligandAromaticRings = (int)lig.size();
    for (size_t a = 0; a < rec.size(); a++) {
      const int r = rec[a].residue;
      if (r < 0 || r >= (int)residues.size() || !counts[r] || touch[r] == 0) continue;
      for (size_t b = 0; b < lig.size(); b++)
        if (Internal::piStacked(rec[a], lig[b])) { pipi[r] = 1; break; }
    }
    // Cation-pi, both ways round: a charged receptor atom over a ligand ring, and a
    // charged ligand atom over an aromatic side chain.  The receptor's charges come
    // from the residue table and are known even when the ligand's are not.
    for (int j = 0; j < n; j++) {
      const int r = residueOf[j];
      if (isLig[j] || r < 0 || r >= (int)residues.size() || !counts[r] || touch[r] == 0 || catpi[r] ||
          el[j] <= 1) continue;
      int q = 0;
      if (!receptorCharge(residues[r].name, trim((*names)[j]), q) || q <= 0) continue;
      for (size_t b = 0; b < lig.size(); b++)
        if (Internal::cationOverRing(lig[b], &xyz[3*j])) { catpi[r] = 1; break; }
    }
    if (out.saltBridges == SaltBridges::Judged) {
      for (int i : ligand) {
        if (i < 0 || i >= n || el[i] <= 1 || formal(i) <= 0) continue;
        for (size_t a = 0; a < rec.size(); a++) {
          const int r = rec[a].residue;
          if (r < 0 || r >= (int)residues.size() || !counts[r] || touch[r] == 0 || catpi[r]) continue;
          if (Internal::cationOverRing(rec[a], &xyz[3*i])) catpi[r] = 1;
        }
      }
    }
    // Halogen bonds: the ligand's halogen, its one heavy neighbour, and an O, N or S
    // of the receptor.
    // The sigma hole is the one the C-X bond makes.  A halogen with a heavy
    // neighbour that is not carbon, or with more than one, is left out rather than
    // marked on the strength of an angle that then means something else.
    std::map<int,int> neighbour;
    std::map<int,int> heavy;
    for (const LigandBond& b : *bonds) {
      if (b.i < 0 || b.j < 0 || b.i >= n || b.j >= n) continue;
      if (isHalogenZ(el[b.i]) && el[b.j] > 1) { heavy[b.i]++; neighbour[b.i] = b.j; }
      if (isHalogenZ(el[b.j]) && el[b.i] > 1) { heavy[b.j]++; neighbour[b.j] = b.i; }
    }
    for (std::map<int,int>::iterator it = neighbour.begin(); it != neighbour.end(); )
      if (heavy[it->first] != 1 || el[it->second] != 6) neighbour.erase(it++);
      else ++it;
    for (int i : ligand) {
      std::map<int,int>::const_iterator nb = neighbour.find(i);
      if (nb == neighbour.end()) continue;
      for (int j = 0; j < n; j++) {
        const int r = residueOf[j];
        if (isLig[j] || r < 0 || r >= (int)residues.size() || !counts[r] || touch[r] == 0 || halo[r]) continue;
        if (el[j] != 7 && el[j] != 8 && el[j] != 16) continue;
        if (Internal::halogenBond(&xyz[3*nb->second], &xyz[3*i], &xyz[3*j])) halo[r] = 1;
      }
    }
  }

  for (size_t r : topByCount(touch)) {
    Contact c;
    c.piStack = pipi[r] != 0;
    c.cationPi = catpi[r] != 0;
    c.halogen = halo[r] != 0;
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

const char* ringsWord(const Result& r)
{
  return r.rings == Rings::Judged ? "yes" : "no";
}

std::string ringLegend(const Result& r)
{
  if (r.rings == Rings::Judged) return "";
  return "pi stacking, cation-pi and halogen bonds could not be judged: " + r.ringNote;
}

std::string ringShort(const Result& r)
{
  return r.rings == Rings::Judged ? "" : "pi and halogen contacts not judged";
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

std::string hydrogenShort(const Result& r)
{
  if (r.hydrogens == Hydrogens::Added) return "added for this analysis";
  if (r.hydrogens == Hydrogens::None) return "none: contacts only";
  return "";
}

std::string saltBridgeShort(const Result& r)
{
  if (r.saltBridges != SaltBridges::Judged) return "not judged";
  if (r.unjudgedResidues.empty()) return "";
  return "not judged for " + r.unjudgedResidues;
}

Result ligandContactsAddingH(const std::vector<int>& el, const std::vector<double>& xyz,
                             const std::vector<int>& residueOf,
                             const std::vector<Residue>& residues,
                             const std::vector<std::string>& names,
                             const std::vector<int>& ligand, double hbDist, double hbAngle,
                             double distance, const Charges* charges,
                             const std::vector<LigandBond>* bonds)
{
  Result r = ligandContacts(el, xyz, residueOf, residues, ligand, hbDist, hbAngle, distance,
                            charges, &names, bonds);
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
  // names2: the placed hydrogens get the name their heavy atom's residue would give
  // them; nothing here reads a hydrogen's name, but the vector must match el2.
  std::vector<std::string> names2 = names;
  names2.resize(el2.size(), "H");
  Result out = ligandContacts(el2, xyz2, res2, residues, ligand, hbDist, hbAngle, distance,
                              charges, &names2, bonds);
  out.hydrogens = Hydrogens::Added;
  out.hydrogenNote = std::to_string(added) + " receptor hydrogens";
  return out;
}

int receptorAtomsInBox(const Box& box, const std::vector<double>& xyz,
                       const std::vector<int>& ligand)
{
  if (!box.valid) return 0;
  const int n = (int)(xyz.size() / 3);
  std::vector<char> isLig(n, 0);
  for (int i : ligand) if (i >= 0 && i < n) isLig[i] = 1;
  int count = 0;
  for (int i = 0; i < n; i++) {
    if (isLig[i]) continue;
    bool in = true;
    for (int k = 0; k < 3; k++)
      if (std::fabs(xyz[3*i+k] - box.centre[k]) > box.size[k] / 2) in = false;
    if (in) count++;
  }
  return count;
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
  const int receptor = receptorAtomsInBox(box, inXyz, ligand);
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
