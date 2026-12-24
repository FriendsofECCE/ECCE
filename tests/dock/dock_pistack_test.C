// Ring interactions and halogen bonds (#1369): pi-pi face to face and edge to face,
// cation-pi both ways round, and C-X...A at the halogen's sigma hole.  Each is a
// named claim, so the test states the geometry that earns the name and the near
// miss that must not: two rings side by side in one plane are not stacked, a cation
// in a ring's plane is not cation-pi, and a halogen pointing away is not a bond.
// Without the ligand's bonds nothing is marked and the reason says so.
#include "dock/ResidueContacts.H"

#include <cmath>
#include <iostream>

namespace RC = ResidueContacts;

namespace {

int bad = 0;
void expect(bool ok, const std::string& what)
{
  if (!ok) { std::cout << "FAIL: " << what << "\n"; bad++; }
}

// A ring stated as the geometry tests see it: a centre and a plane normal along one
// axis.  The atom list is not read by those tests, only by the callers that build a
// ring from a structure, so it is left out here.
RC::AromaticRing hexagon(double cx, double cy, double cz, char axis)
{
  RC::AromaticRing r;
  r.centre[0] = cx; r.centre[1] = cy; r.centre[2] = cz;
  r.normal[0] = axis == 'x' ? 1.0 : 0.0;
  r.normal[1] = axis == 'y' ? 1.0 : 0.0;
  r.normal[2] = axis == 'z' ? 1.0 : 0.0;
  return r;
}

// The same, with the normal tilted by `deg` about the y axis: the two slips of a
// near-parallel pair differ, and both have to be small for a stack.
RC::AromaticRing tilted(double cx, double cy, double cz, double deg)
{
  RC::AromaticRing r;
  r.centre[0] = cx; r.centre[1] = cy; r.centre[2] = cz;
  const double a = deg * M_PI / 180.0;
  r.normal[0] = std::sin(a); r.normal[1] = 0.0; r.normal[2] = std::cos(a);
  return r;
}

struct Sys {
  std::vector<int> el, resOf, lig;
  std::vector<double> xyz;
  std::vector<std::string> names;
  std::vector<RC::Residue> residues;
  std::vector<RC::LigandBond> bonds;
  int add(int z, double x, double y, double zz, const char* name, int res, bool ligand)
  {
    el.push_back(z); xyz.push_back(x); xyz.push_back(y); xyz.push_back(zz);
    names.push_back(name); resOf.push_back(res);
    if (ligand) lig.push_back((int)el.size() - 1);
    return (int)el.size() - 1;
  }
  void bond(int i, int j, double o) { RC::LigandBond b; b.i = i; b.j = j; b.order = o; bonds.push_back(b); }
};

// A phenylalanine side-chain ring, flat in the plane z = zc, centred on (cx, cy).
void phe(Sys& s, int resIndex, double cx, double cy, double zc)
{
  RC::Residue r; r.name = "PHE"; r.number = 80 + resIndex; r.chain = 'A';
  while ((int)s.residues.size() <= resIndex) s.residues.push_back(r);
  s.residues[resIndex] = r;
  static const char* nm[6] = {"CG", "CD1", "CE1", "CZ", "CE2", "CD2"};
  for (int k = 0; k < 6; k++) {
    const double a = k * M_PI / 3.0;
    s.add(6, cx + 1.39 * std::cos(a), cy + 1.39 * std::sin(a), zc, nm[k], resIndex, false);
  }
}

// A benzene ligand, flat in the plane z = zc, centred on (cx, cy), with its hydrogens.
void benzene(Sys& s, double cx, double cy, double zc)
{
  int c[6];
  for (int k = 0; k < 6; k++) {
    const double a = k * M_PI / 3.0;
    c[k] = s.add(6, cx + 1.39 * std::cos(a), cy + 1.39 * std::sin(a), zc, "C", -1, true);
  }
  for (int k = 0; k < 6; k++) {
    s.bond(c[k], c[(k+1) % 6], k % 2 ? 1 : 2);
    const double a = k * M_PI / 3.0;
    s.bond(c[k], s.add(1, cx + 2.48 * std::cos(a), cy + 2.48 * std::sin(a), zc, "H", -1, true), 1);
  }
}

RC::Result run(const Sys& s, bool withBonds = true)
{
  const RC::Charges ch = RC::makeCharges(s.el, s.names, s.resOf, s.residues, s.lig, s.bonds);
  return RC::ligandContacts(s.el, s.xyz, s.resOf, s.residues, s.lig, 3.5, 30,
                            RC::kDistance, &ch, &s.names, withBonds ? &s.bonds : NULL);
}

int marks(const RC::Result& r, int which)
{
  int n = 0;
  for (const RC::Contact& c : r.shown)
    n += which == 0 ? c.piStack : which == 1 ? c.cationPi : c.halogen;
  return n;
}

}

int main()
{
  // ---- the geometry tests on stated rings -------------------------------------
  {
    RC::AromaticRing a = hexagon(0, 0, 0, 'z');
    // Face to face at 3.6 A, the sandwich distance: stacked.
    expect(RC::Internal::piStacked(a, hexagon(0, 0, 3.6, 'z')), "face to face at 3.6 A");
    // The same, slipped by 1.5 A: still stacked (the parallel-displaced form).
    expect(RC::Internal::piStacked(a, hexagon(1.5, 0, 3.6, 'z')), "parallel displaced");
    // Slipped by 3 A: the rings no longer overlap, so no stack.
    expect(!RC::Internal::piStacked(a, hexagon(3.0, 0, 3.6, 'z')), "slipped past: no stack");
    // Two rings side by side in ONE plane: parallel and 5 A apart, not stacked.
    expect(!RC::Internal::piStacked(a, hexagon(5.0, 0, 0, 'z')), "coplanar neighbours: no stack");
    // Too far apart along the axis.
    expect(!RC::Internal::piStacked(a, hexagon(0, 0, 6.5, 'z')), "6.5 A apart: no stack");
    // T-shaped: the second ring's plane is perpendicular and its centre is on the
    // first ring's axis, i.e. its edge points at the face.
    expect(RC::Internal::piStacked(a, hexagon(0, 0, 4.9, 'x')), "edge to face (T-shaped)");
    // Perpendicular and edge to edge: the separation lies IN both planes, so
    // neither ring's face is pointed at.  (With the normal along x instead, the
    // second ring's face would point back at the first: that is a T-shape.)
    expect(!RC::Internal::piStacked(a, hexagon(4.9, 0, 0, 'y')), "edge to edge: no stack");
    // Planes 25 degrees apart, the second centroid squarely on the FIRST ring's
    // axis: no slip seen from the first ring, 1.9 A seen from the second.  Tilt it
    // to 29 degrees and the second slip passes 2.0 A, so it stops being a stack
    // however it looks from the first ring.
    expect(RC::Internal::piStacked(a, tilted(0, 0, 4.4, 25)), "tilted 25 degrees: stacked");
    expect(!RC::Internal::piStacked(a, tilted(0, 0, 4.4, 29)), "tilted 29 degrees: no stack");
  }
  {
    RC::AromaticRing a = hexagon(0, 0, 0, 'z');
    const double over[3] = {0.3, 0.0, 4.0};
    const double edge[3] = {4.5, 0.0, 0.3};
    const double far[3]  = {0.0, 0.0, 7.0};
    expect(RC::Internal::cationOverRing(a, over), "cation 4 A over the face");
    expect(!RC::Internal::cationOverRing(a, edge), "cation in the ring plane: not cation-pi");
    expect(!RC::Internal::cationOverRing(a, far), "cation 7 A away: not cation-pi");
  }
  {
    // C-Br...O straight along the C-Br axis at 3.2 A: a halogen bond.
    const double c[3] = {0.0, 0.0, 0.0}, x[3] = {1.9, 0.0, 0.0};
    const double straight[3] = {5.1, 0.0, 0.0};
    const double sideways[3] = {1.9, 3.2, 0.0};
    const double distant[3]  = {7.0, 0.0, 0.0};
    expect(RC::Internal::halogenBond(c, x, straight), "C-Br...O at 180 degrees, 3.2 A");
    expect(!RC::Internal::halogenBond(c, x, sideways), "acceptor at 90 degrees: no halogen bond");
    expect(!RC::Internal::halogenBond(c, x, distant), "acceptor 5.1 A away: no halogen bond");
  }

  // ---- through ligandContacts, with real atoms --------------------------------
  { // Benzene stacked 3.7 A over a Phe ring.
    Sys s; phe(s, 0, 0, 0, 0); benzene(s, 0.4, 0, 3.7);
    RC::Result r = run(s);
    expect(r.rings == RC::Rings::Judged, "rings judged when the bonds are there: " + r.ringNote);
    expect(r.ligandAromaticRings == 1, "benzene has one aromatic ring");
    expect(marks(r, 0) == 1, "Phe stacked on benzene");
    expect(marks(r, 1) == 0 && marks(r, 2) == 0, "no cation-pi or halogen bond here");
  }
  { // The same two rings coplanar and 5 A apart: a contact, but not a stack.
    Sys s; phe(s, 0, 0, 0, 0); benzene(s, 4.6, 0, 0);
    RC::Result r = run(s);
    expect(r.rings == RC::Rings::Judged, "rings judged");
    expect(marks(r, 0) == 0, "coplanar rings are not stacked");
  }
  { // Lysine NZ over the face of the ligand's ring.
    Sys s;
    RC::Residue lys; lys.name = "LYS"; lys.number = 271; lys.chain = 'A';
    s.residues.push_back(lys);
    s.add(7, 0.2, 0.0, 4.0, "NZ", 0, false);
    s.add(6, 0.2, 0.0, 5.5, "CE", 0, false);
    benzene(s, 0, 0, 0);
    RC::Result r = run(s);
    expect(marks(r, 1) == 1, "Lys NZ over the ring face is cation-pi");
    expect(marks(r, 0) == 0, "no ring on the Lys side, so no stacking");
  }
  { // The same lysine beside the ring, in its plane: an ordinary contact.
    Sys s;
    RC::Residue lys; lys.name = "LYS"; lys.number = 271; lys.chain = 'A';
    s.residues.push_back(lys);
    s.add(7, 4.2, 0.0, 0.2, "NZ", 0, false);
    s.add(6, 5.6, 0.0, 0.2, "CE", 0, false);
    benzene(s, 0, 0, 0);
    RC::Result r = run(s);
    expect(marks(r, 1) == 0, "Lys in the ring plane is not cation-pi");
  }
  { // Bromobenzene with its Br pointing straight at a serine OG.
    Sys s;
    RC::Residue ser; ser.name = "SER"; ser.number = 50; ser.chain = 'A';
    s.residues.push_back(ser);
    s.add(8, 7.1, 0.0, 0.0, "OG", 0, false);
    s.add(6, 8.5, 0.0, 0.0, "CB", 0, false);
    int c[6];
    for (int k = 0; k < 6; k++) {
      const double a = k * M_PI / 3.0;
      c[k] = s.add(6, 1.39 * std::cos(a), 1.39 * std::sin(a), 0.0, "C", -1, true);
    }
    for (int k = 0; k < 6; k++) s.bond(c[k], c[(k+1) % 6], k % 2 ? 1 : 2);
    const int br = s.add(35, 3.29, 0.0, 0.0, "BR", -1, true);
    s.bond(c[0], br, 1);
    for (int k = 1; k < 6; k++) {
      const double a = k * M_PI / 3.0;
      s.bond(c[k], s.add(1, 2.48 * std::cos(a), 2.48 * std::sin(a), 0.0, "H", -1, true), 1);
    }
    RC::Result r = run(s);
    expect(marks(r, 2) == 1, "C-Br pointing at Ser OG is a halogen bond");
    // The same system without the ligand's bonds: nothing may be claimed.
    RC::Result n = run(s, false);
    expect(n.rings == RC::Rings::NotJudged, "no bonds: rings not judged");
    expect(marks(n, 0) == 0 && marks(n, 1) == 0 && marks(n, 2) == 0,
           "no bonds: no pi or halogen mark");
    expect(n.ringNote.find("PDBQT") != std::string::npos,
           "the reason names what is missing: " + n.ringNote);
    expect(!RC::ringLegend(n).empty() && RC::ringLegend(r).empty(),
           "the legend appears only when the marks could not be made");
  }

  { // A side chain puckered out of its own plane has no face to stack on.
    Sys flat; phe(flat, 0, 0, 0, 0);
    expect(RC::receptorRings(flat.el, flat.xyz, flat.names, flat.resOf,
                             flat.residues).size() == 1, "a flat Phe ring is a ring");
    Sys bent;
    RC::Residue r0; r0.name = "PHE"; r0.number = 80; r0.chain = 'A';
    bent.residues.push_back(r0);
    static const char* nm[6] = {"CG", "CD1", "CE1", "CZ", "CE2", "CD2"};
    for (int k = 0; k < 6; k++) {
      const double a = k * M_PI / 3.0;
      bent.add(6, 1.39 * std::cos(a), 1.39 * std::sin(a), k % 2 ? 0.6 : -0.6, nm[k], 0, false);
    }
    expect(RC::receptorRings(bent.el, bent.xyz, bent.names, bent.resOf,
                             bent.residues).empty(), "a puckered Phe ring is not used");
  }
  { // Names of the right number but all blank name nothing: unjudged, not "none".
    Sys s; phe(s, 0, 0, 0, 0); benzene(s, 0.4, 0, 3.7);
    for (std::string& nm : s.names) nm = "";
    const RC::Charges ch = RC::makeCharges(s.el, s.names, s.resOf, s.residues, s.lig, s.bonds);
    RC::Result r = RC::ligandContacts(s.el, s.xyz, s.resOf, s.residues, s.lig, 3.5, 30,
                                      RC::kDistance, &ch, &s.names, &s.bonds);
    expect(r.rings == RC::Rings::NotJudged, "blank atom names: rings not judged");
    expect(marks(r, 0) == 0, "blank atom names: no stack claimed");
  }
  { // An N-Cl is not a C-X: the sigma hole the angle tests for is the carbon's.
    Sys s;
    RC::Residue ser; ser.name = "SER"; ser.number = 50; ser.chain = 'A';
    s.residues.push_back(ser);
    s.add(8, 5.3, 0.0, 0.0, "OG", 0, false);
    s.add(6, 6.7, 0.0, 0.0, "CB", 0, false);
    const int n0 = s.add(7, 0.0, 0.0, 0.0, "N", -1, true);
    const int cl = s.add(17, 1.75, 0.0, 0.0, "CL", -1, true);
    const int c0 = s.add(6, -1.47, 0.0, 0.0, "C", -1, true);
    s.bond(n0, cl, 1); s.bond(n0, c0, 1);
    for (int k = 0; k < 3; k++)
      s.bond(c0, s.add(1, -1.9, k - 1.0, 0.5, "H", -1, true), 1);
    RC::Result r = run(s);
    expect(r.rings == RC::Rings::Judged, "the bonds are there, so this is judged");
    expect(marks(r, 2) == 0, "N-Cl pointing at Ser OG is not marked a halogen bond");
  }

  if (bad == 0) std::cout << "ok: ring interactions and halogen bonds\n";
  return bad ? 1 : 0;
}
