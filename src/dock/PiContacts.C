// Ring-based interactions and halogen bonds (#1369), split from ResidueContacts.C
// because they need ring perception and the rest of the contact code does not.
//
// Every one of these is a named claim about chemistry, not a distance: a mark that
// says "pi stacking" where there is only a close contact is worse in a teaching
// figure than no mark at all.  So the receptor's rings come from a table of residue
// and atom names rather than perception, the ligand's come from its bonds and are
// refused outright when there are none, and each geometry test is the tight one.
#include "dock/ResidueContacts.H"
#include "dock/DockMol.H"

#include <cmath>
#include <map>
#include <set>
#include <string>

namespace ResidueContacts {

namespace {

const double kDeg = 57.29577951308232;

void sub(const double* a, const double* b, double* out)
{
  for (int k = 0; k < 3; k++) out[k] = a[k] - b[k];
}

double dot(const double* a, const double* b)
{
  return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}

double norm(const double* a) { return std::sqrt(dot(a, a)); }

void cross(const double* a, const double* b, double* out)
{
  out[0] = a[1]*b[2] - a[2]*b[1];
  out[1] = a[2]*b[0] - a[0]*b[2];
  out[2] = a[0]*b[1] - a[1]*b[0];
}

bool unit(double* a)
{
  const double n = norm(a);
  if (n < 1e-9) return false;
  for (int k = 0; k < 3; k++) a[k] /= n;
  return true;
}

// The angle between two planes, taking the normals as undirected: 0 is parallel,
// 90 perpendicular, never more.
double planeAngle(const double* n1, const double* n2)
{
  double c = std::fabs(dot(n1, n2));
  if (c > 1.0) c = 1.0;
  return std::acos(c) * kDeg;
}

// Centroid and best-plane normal of a ring.  The normal is the cross product of two
// spokes a third of the way round, which is exact for a planar ring and good enough
// for the slight pucker a real one has; false when the atoms are collinear.
bool ringGeometry(const std::vector<double>& xyz, const std::vector<int>& atoms,
                  double* centre, double* normal)
{
  const size_t n = atoms.size();
  if (n < 5) return false;
  for (int k = 0; k < 3; k++) centre[k] = 0;
  for (int a : atoms) for (int k = 0; k < 3; k++) centre[k] += xyz[3*a+k];
  for (int k = 0; k < 3; k++) centre[k] /= (double)n;
  double u[3], v[3];
  const double* p0 = &xyz[3*atoms[0]];
  const double* p1 = &xyz[3*atoms[n/3]];
  const double* p2 = &xyz[3*atoms[2*n/3]];
  sub(p1, p0, u);
  sub(p2, p0, v);
  cross(u, v, normal);
  if (!unit(normal)) return false;
  // Three atoms fix a plane whatever the other three do, so a puckered ring would
  // otherwise get a confident normal and a confident stacking verdict from it.
  for (int a : atoms) {
    double w[3];
    sub(&xyz[3*a], centre, w);
    if (std::fabs(dot(w, normal)) > kRingPucker) return false;
  }
  return true;
}

// The aromatic side-chain rings, by PDB atom name.  HIS is aromatic in every
// protonation state, and its spellings (HID/HIE/HIP/HSD/HSE/HSP) name the same ring.
const std::vector< std::vector<std::string> >* sideChainRings(const std::string& res)
{
  static const std::vector< std::vector<std::string> > phe = {
    {"CG", "CD1", "CD2", "CE1", "CE2", "CZ"} };
  static const std::vector< std::vector<std::string> > tyr = {
    {"CG", "CD1", "CD2", "CE1", "CE2", "CZ"} };
  static const std::vector< std::vector<std::string> > his = {
    {"CG", "ND1", "CD2", "CE1", "NE2"} };
  static const std::vector< std::vector<std::string> > trp = {
    {"CG", "CD1", "CD2", "NE1", "CE2"},
    {"CD2", "CE2", "CE3", "CZ2", "CZ3", "CH2"} };
  if (res == "PHE") return &phe;
  if (res == "TYR") return &tyr;
  if (res == "TRP") return &trp;
  if (res == "HIS" || res == "HID" || res == "HIE" || res == "HIP" ||
      res == "HSD" || res == "HSE" || res == "HSP") return &his;
  return NULL;
}

std::string trimName(const std::string& s)
{
  size_t a = s.find_first_not_of(' ');
  if (a == std::string::npos) return "";
  return s.substr(a, s.find_last_not_of(' ') - a + 1);
}

bool isHalogen(int z) { return z == 17 || z == 35 || z == 53; }

// What a halogen bond points at: the lone pairs of O, N and S.
bool halogenAcceptor(int z) { return z == 7 || z == 8 || z == 16; }

}  // namespace

std::vector<AromaticRing> receptorRings(const std::vector<int>& el,
                                        const std::vector<double>& xyz,
                                        const std::vector<std::string>& names,
                                        const std::vector<int>& residueOf,
                                        const std::vector<Residue>& residues)
{
  std::vector<AromaticRing> out;
  const int n = (int)el.size();
  if ((int)names.size() < n || (int)residueOf.size() < n || xyz.size() < (size_t)3*n)
    return out;
  // Atom name -> index, per residue.
  std::map<int, std::map<std::string, int> > byRes;
  for (int i = 0; i < n; i++) {
    const int r = residueOf[i];
    if (r < 0 || r >= (int)residues.size()) continue;
    byRes[r][trimName(names[i])] = i;
  }
  for (std::map<int, std::map<std::string, int> >::const_iterator it = byRes.begin();
       it != byRes.end(); ++it) {
    const std::vector< std::vector<std::string> >* rings =
        sideChainRings(residues[it->first].name);
    if (rings == NULL) continue;
    for (size_t k = 0; k < rings->size(); k++) {
      AromaticRing ring;
      ring.residue = it->first;
      bool whole = true;
      for (size_t a = 0; a < (*rings)[k].size(); a++) {
        std::map<std::string, int>::const_iterator f = it->second.find((*rings)[k][a]);
        // A side chain cut short in the crystal is not a ring we can place.
        if (f == it->second.end()) { whole = false; break; }
        ring.atoms.push_back(f->second);
      }
      if (whole && ringGeometry(xyz, ring.atoms, ring.centre, ring.normal))
        out.push_back(ring);
    }
  }
  return out;
}

std::vector<AromaticRing> ligandRings(const std::vector<int>& el,
                                      const std::vector<double>& xyz,
                                      const std::vector<int>& ligand,
                                      const std::vector<LigandBond>& bonds)
{
  std::vector<AromaticRing> out;
  if (bonds.empty() || ligand.empty()) return out;
  const int n = (int)el.size();
  // A DockMol over the ligand alone, so its ring perception sees no receptor bond.
  std::map<int, int> toMol;
  DockMol mol;
  for (int i : ligand) {
    if (i < 0 || i >= n || xyz.size() < (size_t)3*i+3) continue;
    toMol[i] = (int)mol.atoms.size();
    DockAtom a;
    a.z = el[i];
    a.x = xyz[3*i]; a.y = xyz[3*i+1]; a.zc = xyz[3*i+2];
    mol.atoms.push_back(a);
  }
  for (const LigandBond& b : bonds) {
    std::map<int,int>::const_iterator i = toMol.find(b.i), j = toMol.find(b.j);
    if (i == toMol.end() || j == toMol.end()) continue;
    // A 1.5 order is an aromatic bond as the file wrote it; DockMol spells that 4.
    int o = (b.order > 1.4 && b.order < 1.6) ? 4 : (int)(b.order + 0.5);
    if (o < 1) o = 1;
    mol.addBond(i->second, j->second, o);
  }
  if (mol.atoms.empty()) return out;
  mol.perceiveRings();
  mol.perceiveAromaticity();
  std::vector<int> fromMol(mol.atoms.size(), -1);
  for (std::map<int,int>::const_iterator it = toMol.begin(); it != toMol.end(); ++it)
    fromMol[it->second] = it->first;
  const std::vector< std::vector<int> >& rings = mol.rings();
  for (size_t r = 0; r < rings.size(); r++) {
    bool aromatic = true;
    for (size_t a = 0; a < rings[r].size() && aromatic; a++)
      aromatic = mol.atoms[rings[r][a]].aromatic;
    if (!aromatic) continue;
    AromaticRing ring;
    for (size_t a = 0; a < rings[r].size(); a++) ring.atoms.push_back(fromMol[rings[r][a]]);
    if (ringGeometry(xyz, ring.atoms, ring.centre, ring.normal)) out.push_back(ring);
  }
  return out;
}

namespace Internal {

// Face-to-face (planes nearly parallel, the rings not slipped past each other) or
// edge-to-face (planes nearly perpendicular).  The angles in between are the ones
// where neither name is honest, so they count as nothing.
bool piStacked(const AromaticRing& a, const AromaticRing& b)
{
  double d[3];
  sub(b.centre, a.centre, d);
  const double dist = norm(d);
  if (dist > kPiCentroidDistance || dist < 1e-6) return false;
  const double angle = planeAngle(a.normal, b.normal);
  if (angle <= kPiParallelAngle) {
    // The slip: how far the other centroid lies off this ring's axis.  Two rings in
    // the same plane side by side are parallel and close, and are not stacked.
    // Measured on both rings: with the planes up to 30 degrees apart the two slips
    // differ, and a pair that overlaps seen from one ring only is not a stack.
    double along = std::fabs(dot(d, a.normal));
    const double offA = std::sqrt(std::max(0.0, dist*dist - along*along));
    const double alongB = std::fabs(dot(d, b.normal));
    const double offB = std::sqrt(std::max(0.0, dist*dist - alongB*alongB));
    return offA <= kPiOffset && offB <= kPiOffset && along > 1.0 && alongB > 1.0;
  }
  if (angle >= kPiPerpendicularAngle) {
    // T-shaped: an edge of one ring points at the other's face, so the centroid
    // separation lies near the face ring's axis.
    for (int pass = 0; pass < 2; pass++) {
      const double* nf = pass ? b.normal : a.normal;
      double along = std::fabs(dot(d, nf));
      double off = std::sqrt(std::max(0.0, dist*dist - along*along));
      if (along > 0.5 * dist && off <= 2.5) return true;
    }
  }
  return false;
}

// A cation over the face of a ring: close to the centroid and near its axis, which is
// where the pi cloud is.  A cation in the ring's plane is an ordinary contact.
bool cationOverRing(const AromaticRing& ring, const double* cation)
{
  double d[3];
  sub(cation, ring.centre, d);
  const double dist = norm(d);
  if (dist > kCationPiDistance || dist < 1e-6) return false;
  double c = std::fabs(dot(d, ring.normal)) / dist;
  if (c > 1.0) c = 1.0;
  return std::acos(c) * kDeg <= kCationPiOffAxis;
}

// C-X...A: the sigma hole sits on the far side of the halogen along its single bond,
// so the angle at the halogen has to be close to straight.
bool halogenBond(const double* carbon, const double* halogen, const double* acceptor)
{
  double xa[3], xc[3];
  sub(acceptor, halogen, xa);
  sub(carbon, halogen, xc);
  const double dist = norm(xa);
  if (dist > kHalogenDistance || dist < 1e-6) return false;
  if (!unit(xa) || !unit(xc)) return false;
  double c = dot(xa, xc);
  if (c < -1.0) c = -1.0;
  if (c > 1.0) c = 1.0;
  return std::acos(c) * kDeg >= kHalogenAngle;
}

}  // namespace Internal

}  // namespace ResidueContacts
