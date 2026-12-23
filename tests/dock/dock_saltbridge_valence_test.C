// Salt bridges from the ligand's bonding (#1295): the stored Fragment has no formal
// charge, so it is derived from bond orders and hydrogens.  A carboxylate is a
// bridge, the same acid with its hydrogen is not, a ligand without hydrogens or with
// an atom that fits no rule is "could not be judged" (never zero), and a residue
// without a charge assignment spoils only its own row.
#include "dock/ResidueContacts.H"

#include <iostream>

namespace RC = ResidueContacts;

namespace {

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

// Arg 10 with NH1 at the origin; optionally a heme-like residue beside the methyl.
Sys receptor(bool heme)
{
  Sys s;
  RC::Residue arg; arg.name = "ARG"; arg.number = 10; arg.chain = 'A';
  s.residues.push_back(arg);
  s.add(6, -1.4, 1.2, 0.0, "CZ", 0, false);
  s.add(7, 0.0, 0.0, 0.0, "NH1", 0, false);
  s.add(7, -2.0, 2.4, 0.0, "NH2", 0, false);
  s.add(7, -0.6, 2.4, 0.0, "NE", 0, false);
  if (heme) {
    RC::Residue h; h.name = "HEM"; h.number = 401; h.chain = 'A';
    s.residues.push_back(h);
    s.add(6, 4.0, -2.5, 0.0, "CHA", 1, false);
  }
  return s;
}

// Acetate or acetic acid next to the Arg.  resonant: both C-O bonds 1.5, else C=O and C-O.
// acid: the second O carries a hydrogen.  hydrogens: the methyl hydrogens are present.
void acetyl(Sys& s, bool acid, bool resonant, bool hydrogens)
{
  const int me = s.add(6, 4.6, 0.3, 0.0, "C1", -1, true);
  const int c = s.add(6, 3.6, 0.6, 0.0, "C2", -1, true);
  // O2 carries the charge (the single-bonded O), so it is the one beside the Arg.
  const int o1 = s.add(8, 3.9, 1.8, 0.0, "O1", -1, true);
  const int o2 = s.add(8, 2.8, 0.0, 0.0, "O2", -1, true);
  s.bond(me, c, 1);
  s.bond(c, o1, resonant ? 1.5 : 2);
  s.bond(c, o2, resonant ? 1.5 : 1);
  if (hydrogens) {
    const double h[3][3] = {{5.2, 1.0, 0.8}, {5.2, -0.6, 0.5}, {4.3, 0.0, -0.9}};
    for (int k = 0; k < 3; k++) s.bond(me, s.add(1, h[k][0], h[k][1], h[k][2], "H", -1, true), 1);
  }
  if (acid) s.bond(o2, s.add(1, 2.2, -0.8, 0.0, "HO", -1, true), 1);
}

// A methyl carbon with its three hydrogens; returns the carbon.
int methyl(Sys& s, double x, double y, double z)
{
  const int c = s.add(6, x, y, z, "CM", -1, true);
  for (int k = 0; k < 3; k++) s.bond(c, s.add(1, x + 0.6, y + 0.3 * k, z + 0.5, "H", -1, true), 1);
  return c;
}

RC::Result run(const Sys& s)
{
  const RC::Charges ch = RC::makeCharges(s.el, s.names, s.resOf, s.residues, s.lig, s.bonds);
  return RC::ligandContacts(s.el, s.xyz, s.resOf, s.residues, s.lig, 3.5, 30,
                            RC::kDistance, &ch);
}

int bridges(const RC::Result& r) { int n = 0; for (const RC::Contact& c : r.shown) n += c.saltBridge; return n; }

int bad = 0;
void expect(bool ok, const std::string& what)
{
  if (!ok) { std::cout << "FAIL: " << what << "\n"; bad++; }
}

}

int main()
{
  { // Acetate, no hydrogen on either O, drawn C(=O)O-: a bridge to the Arg.
    Sys s = receptor(false); acetyl(s, false, false, true);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::Judged, "acetate judged: " + r.saltBridgeNote);
    expect(bridges(r) == 1, "acetate bridged to the Arg");
  }
  { // The same with the carboxylate drawn as a 1.5/1.5 resonance pair.
    Sys s = receptor(false); acetyl(s, false, true, true);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::Judged, "resonant acetate judged: " + r.saltBridgeNote);
    expect(bridges(r) == 1, "resonant acetate bridged, charge on the group");
  }
  { // Acetic acid: H on one O, neutral, no bridge, but judged.
    Sys s = receptor(false); acetyl(s, true, false, true);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::Judged, "acid judged: " + r.saltBridgeNote);
    expect(bridges(r) == 0, "acetic acid makes no bridge");
  }
  { // The acid with 1.5 bonds is still neutral.
    Sys s = receptor(false); acetyl(s, true, true, true);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::Judged && bridges(r) == 0, "resonant acid makes no bridge");
  }
  { // No hydrogens on the ligand: not judged, with the reason, not "zero bridges".
    Sys s = receptor(false); acetyl(s, false, false, false);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::NotJudged, "no hydrogens: not judged");
    expect(r.saltBridgeNote.find("no hydrogens") != std::string::npos, "note says no hydrogens: " + r.saltBridgeNote);
    expect(RC::saltBridgeLegend(r).find("could not be judged") != std::string::npos, "legend");
  }
  { // A ligand atom with no rule (selenium) names itself and makes the ligand unjudged.
    Sys s = receptor(false); acetyl(s, false, false, true);
    s.bond(s.lig[1], s.add(34, 5.0, 3.0, 0.0, "SE1", -1, true), 1);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::NotJudged, "selenium: not judged");
    expect(r.saltBridgeNote.find("Se") != std::string::npos, "the atom is named: " + r.saltBridgeNote);
  }
  { // Methyl sulfonamide on the acetate: S(=O)(=O)(N)C is sum 6, neutral; judged, and the
    // acetate still bridges.  The S sits away from the Arg so only the acetate contacts.
    Sys s = receptor(false); acetyl(s, false, false, true);
    const int c = methyl(s, 5.5, -1.5, 0.0);
    const int su = s.add(16, 6.0, -1.0, 0.0, "S1", -1, true);
    const int o1 = s.add(8, 6.5, -2.0, 0.0, "OS1", -1, true);
    const int o2 = s.add(8, 6.8, -0.4, 1.0, "OS2", -1, true);
    const int n = s.add(7, 6.8, -0.4, -1.0, "NS", -1, true);
    s.bond(c, su, 1); s.bond(su, o1, 2); s.bond(su, o2, 2); s.bond(su, n, 1);
    for (int k = 0; k < 2; k++) s.bond(n, s.add(1, 7.5, -0.4 + k, -1.5, "HN", -1, true), 1);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::Judged, "sulfonamide judged: " + r.saltBridgeNote);
    expect(bridges(r) == 1, "sulfonamide ligand: only the acetate bridges");
    std::vector<int> f; std::string why;
    expect(RC::ligandFormalCharges(s.el, s.lig, s.bonds, f, why), "sulfonamide charges: " + why);
    expect(f.size() > (size_t)su && f[su] == 0 && f[o1] == 0 && f[n] == 0, "sulfonamide atoms neutral");
  }
  { // Sulfoxide (S valence 4) is neutral too.
    Sys s = receptor(false); acetyl(s, false, false, true);
    const int su = s.add(16, 6.0, -1.0, 0.0, "S1", -1, true);
    const int o = s.add(8, 6.5, -2.0, 0.0, "OS1", -1, true);
    s.bond(methyl(s, 5.5, -1.5, 0.0), su, 1); s.bond(su, o, 2);
    s.bond(su, methyl(s, 6.8, -0.4, 1.0), 1);
    std::vector<int> f; std::string why;
    expect(RC::ligandFormalCharges(s.el, s.lig, s.bonds, f, why), "sulfoxide judged: " + why);
    expect(f[su] == 0 && f[o] == 0, "sulfoxide neutral");
  }
  { // Methyl phosphate dianion CH3-O-P(=O)(O-)(O-): judged, charge -2 on the two O-.
    Sys s = receptor(false); acetyl(s, false, false, true);
    const int o = s.add(8, 6.0, -1.0, 0.0, "OP", -1, true);
    const int p = s.add(15, 7.0, -1.5, 0.0, "P1", -1, true);
    const int po1 = s.add(8, 7.5, -2.5, 0.0, "OP1", -1, true);
    const int po2 = s.add(8, 8.0, -1.0, 0.8, "OP2", -1, true);
    const int po3 = s.add(8, 7.5, -1.0, -1.0, "OP3", -1, true);
    s.bond(methyl(s, 5.5, -1.5, 0.0), o, 1); s.bond(o, p, 1); s.bond(p, po1, 2); s.bond(p, po2, 1); s.bond(p, po3, 1);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::Judged, "phosphate judged: " + r.saltBridgeNote);
    std::vector<int> f; std::string why;
    expect(RC::ligandFormalCharges(s.el, s.lig, s.bonds, f, why), "phosphate charges: " + why);
    expect(f[p] == 0 && f[po1] == 0 && f[po2] == -1 && f[po3] == -1, "phosphate O- carry -1");
  }
  { // Sulfonyl S(O)(O)(N)C drawn all-single (a PDB import): unjudged at an O, not -2.
    Sys s = receptor(false); acetyl(s, false, false, true);
    const int su = s.add(16, 6.0, -1.0, 0.0, "S1", -1, true);
    const int o1 = s.add(8, 6.5, -2.0, 0.0, "OS1", -1, true);
    const int o2 = s.add(8, 6.8, -0.4, 1.0, "OS2", -1, true);
    const int n = s.add(7, 6.8, -0.4, -1.0, "NS", -1, true);
    s.bond(methyl(s, 5.5, -1.5, 0.0), su, 1); s.bond(su, o1, 1); s.bond(su, o2, 1); s.bond(su, n, 1);
    for (int k = 0; k < 2; k++) s.bond(n, s.add(1, 7.5, -0.4 + k, -1.5, "HN", -1, true), 1);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::NotJudged, "all-single sulfonyl: not judged");
    expect(r.saltBridgeNote.find("bond orders missing at O" + std::to_string(o1 + 1)) != std::string::npos,
           "all-single sulfonyl names the O: " + r.saltBridgeNote);
  }
  { // A sulfone drawn with one S=O and one S-O (#1371): the single O looks like a
    // sulfonate's -1, but S then sums to 5, which is no valence of sulfur.  Refused,
    // where it used to answer -1 from the bad drawing.
    Sys s = receptor(false); acetyl(s, false, false, true);
    const int su = s.add(16, 6.0, -1.0, 0.0, "S1", -1, true);
    const int o1 = s.add(8, 6.5, -2.0, 0.0, "OS1", -1, true);
    const int o2 = s.add(8, 6.8, -0.4, 1.0, "OS2", -1, true);
    s.bond(methyl(s, 5.5, -1.5, 0.0), su, 1); s.bond(su, o1, 2); s.bond(su, o2, 1);
    s.bond(su, methyl(s, 6.8, -2.4, -1.0), 1);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::NotJudged, "mixed sulfonyl: not judged");
    expect(r.saltBridgeNote.find("S" + std::to_string(su + 1)) != std::string::npos,
           "mixed sulfonyl names the S: " + r.saltBridgeNote);
    (void)o2;
  }
  { // Phosphate drawn all-single: unjudged, not a guessed charge.
    Sys s = receptor(false); acetyl(s, false, false, true);
    const int o = s.add(8, 6.0, -1.0, 0.0, "OP", -1, true);
    const int p = s.add(15, 7.0, -1.5, 0.0, "P1", -1, true);
    const int po1 = s.add(8, 7.5, -2.5, 0.0, "OP1", -1, true);
    const int po2 = s.add(8, 8.0, -1.0, 0.8, "OP2", -1, true);
    const int po3 = s.add(8, 7.5, -1.0, -1.0, "OP3", -1, true);
    s.bond(methyl(s, 5.5, -1.5, 0.0), o, 1); s.bond(o, p, 1);
    s.bond(p, po1, 1); s.bond(p, po2, 1); s.bond(p, po3, 1);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::NotJudged, "all-single phosphate: not judged");
    expect(r.saltBridgeNote.find("bond orders missing at O" + std::to_string(po1 + 1)) != std::string::npos,
           "all-single phosphate names the O: " + r.saltBridgeNote);
  }
  { // Nitro drawn correctly, CH3-N+(=O)O-: judged, N +1, one O -1.
    Sys s = receptor(false); acetyl(s, false, false, true);
    const int nn = s.add(7, 6.0, -1.0, 0.0, "NN", -1, true);
    const int o1 = s.add(8, 6.5, -2.0, 0.0, "ON1", -1, true);
    const int o2 = s.add(8, 6.8, -0.4, 1.0, "ON2", -1, true);
    s.bond(methyl(s, 5.5, -1.5, 0.0), nn, 1); s.bond(nn, o1, 2); s.bond(nn, o2, 1);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::Judged, "nitro judged: " + r.saltBridgeNote);
    std::vector<int> f; std::string why;
    expect(RC::ligandFormalCharges(s.el, s.lig, s.bonds, f, why), "nitro charges: " + why);
    expect(f[nn] == 1 && f[o1] == 0 && f[o2] == -1, "nitro N+ and O-");
  }
  { // Nitro drawn all-single: N reads neutral and both O -1 (-2); unjudged instead.
    Sys s = receptor(false); acetyl(s, false, false, true);
    const int nn = s.add(7, 6.0, -1.0, 0.0, "NN", -1, true);
    const int o1 = s.add(8, 6.5, -2.0, 0.0, "ON1", -1, true);
    const int o2 = s.add(8, 6.8, -0.4, 1.0, "ON2", -1, true);
    s.bond(methyl(s, 5.5, -1.5, 0.0), nn, 1); s.bond(nn, o1, 1); s.bond(nn, o2, 1);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::NotJudged, "all-single nitro: not judged");
    expect(r.saltBridgeNote.find("bond orders missing at O" + std::to_string(o1 + 1)) != std::string::npos,
           "all-single nitro names the O: " + r.saltBridgeNote);
  }
  { // Bond orders that leave a carbon three-valent (all-single drawing of C=O): unjudged.
    Sys s = receptor(false); acetyl(s, false, false, true);
    s.bonds[1].order = 1;
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::NotJudged, "carbon without its valence: not judged");
  }
  { // A heme beside the methyl: its row is unjudged, the Arg row is still judged and bridged.
    Sys s = receptor(true); acetyl(s, false, false, true);
    RC::Result r = run(s);
    expect(r.saltBridges == RC::SaltBridges::Judged, "HEM does not suppress judgement: " + r.saltBridgeNote);
    bool arg = false, hem = false;
    for (const RC::Contact& c : r.shown) {
      if (c.residue.name == "ARG") arg = c.saltBridge && !c.saltBridgeUnjudged;
      if (c.residue.name == "HEM") hem = c.saltBridgeUnjudged && !c.saltBridge;
    }
    expect(arg, "Arg row bridged and judged");
    expect(hem, "HEM row unjudged");
    expect(r.unjudgedResidues == "HEM401", "legend names HEM401: " + r.unjudgedResidues);
    expect(RC::saltBridgeLegend(r).find("HEM401") != std::string::npos, "legend text");
  }
  std::cout << (bad ? "FAIL\n" : "ok\n");
  return bad ? 1 : 0;
}
