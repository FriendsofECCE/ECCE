// Salt bridges in the Poses panel's contact analysis (#1295).  Charges are known only
// where the source stated them: an SDF ligand carries M  CHG, a PDB ligand carries
// nothing, and the latter must be reported as "could not be judged", never as zero.
#include "dock/DockPrep.H"
#include "dock/ResidueContacts.H"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>

namespace {

struct System {
  std::vector<int> el, resOf, lig;
  std::vector<double> xyz;
  std::vector<ResidueContacts::Residue> residues;
  ResidueContacts::Charges ch;
  std::string partner;     // residue the carboxylate was placed beside
};

// Receptor from the fixture plus the ligand molecule, charges as its reader left them.
bool build(const std::string& pdb, const DockMol& ligand, System& s, double anchor[3])
{
  DockMol rec;
  std::string err;
  if (!DockReader::readPdb(pdb, rec, DockReader::PdbReceptor, "", err)) { std::cout << err << "\n"; return false; }
  std::map<std::string, int> index;
  int nz = -1;
  for (int i = 0; i < rec.numAtoms(); i++) {
    const DockAtom& a = rec.atoms[i];
    if (nz < 0 && a.resName == "LYS" && a.name == "NZ") nz = i;
    s.el.push_back(a.z);
    s.xyz.push_back(a.x); s.xyz.push_back(a.y); s.xyz.push_back(a.zc);
    const std::string key = a.chain + a.resName + std::to_string(a.resSeq);
    if (!index.count(key)) {
      index[key] = (int)s.residues.size();
      ResidueContacts::Residue r;
      r.name = a.resName; r.number = a.resSeq; r.chain = a.chain.empty() ? ' ' : a.chain[0];
      s.residues.push_back(r);
    }
    s.resOf.push_back(index[key]);
    int q = 0;
    const bool known = ResidueContacts::receptorCharge(a.resName, a.name, q);
    s.ch.formal.push_back(q); s.ch.known.push_back(known);
  }
  if (nz < 0) { std::cout << "no Lys NZ in the fixture\n"; return false; }
  anchor[0] = rec.atoms[nz].x; anchor[1] = rec.atoms[nz].y; anchor[2] = rec.atoms[nz].zc;
  s.partner = "LYS" + std::to_string(rec.atoms[nz].resSeq);
  const int base = (int)s.el.size();
  for (int i = 0; i < ligand.numAtoms(); i++) {
    const DockAtom& a = ligand.atoms[i];
    s.el.push_back(a.z);
    s.xyz.push_back(a.x); s.xyz.push_back(a.y); s.xyz.push_back(a.zc);
    s.resOf.push_back(-1);
    s.lig.push_back(base + i);
    s.ch.formal.push_back(a.formalCharge);
    s.ch.known.push_back(ligand.formalChargesKnown);
  }
  return true;
}

// Acetate with its O- (the 4th atom, the one M CHG charges) 2.8 A from the anchor.
void acetate(const double p[3], double c[4][3])
{
  const double d[4][3] = {{4.6, 0.3, 0.0}, {3.6, 0.6, 0.0}, {3.9, 1.8, 0.0}, {2.8, 0.0, 0.0}};
  for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) c[i][k] = p[k] + d[i][k];
}

}

int main(int argc, char** argv)
{
  const std::string root = argc > 1 ? argv[1] : ".";
  const std::string pdb = root + "/tests/dock/fixtures/1iep.pdb";
  const std::string tmp = std::string(argc > 2 ? argv[2] : ".") + "/dock_saltbridge_test";
  int bad = 0;

  // Find the anchor from the receptor alone, then write the same ligand as SDF and PDB.
  double a[3];
  { System probe; DockMol none; if (!build(pdb, none, probe, a)) return 1; }
  double c[4][3];
  acetate(a, c);
  const char* sym[4] = {"C", "C", "O", "O"};
  {
    std::ofstream o(tmp + ".sdf");
    o << "acetate\n  test\n\n  4  3  0  0  0  0  0  0  0  0999 V2000\n";
    for (int i = 0; i < 4; i++) {
      char b[128];
      snprintf(b, sizeof b, "%10.4f%10.4f%10.4f %-3s 0  0  0  0  0  0  0  0  0  0  0  0\n",
               c[i][0], c[i][1], c[i][2], sym[i]);
      o << b;
    }
    o << "  1  2  1  0\n  2  3  2  0\n  2  4  1  0\nM  CHG  1   4  -1\nM  END\n$$$$\n";
    std::ofstream p(tmp + ".pdb");
    for (int i = 0; i < 4; i++) {
      char b[128];
      snprintf(b, sizeof b, "HETATM%5d %-4s LIG A 900    %8.3f%8.3f%8.3f  1.00  0.00          %2s\n",
               i + 1, i == 0 ? " C1" : i == 1 ? " C2" : i == 2 ? " O1" : " O2",
               c[i][0], c[i][1], c[i][2], sym[i]);
      p << b;
    }
    p << "END\n";
  }

  DockMol sdf, pdbLig;
  std::string err;
  if (!DockReader::readSdf(tmp + ".sdf", sdf, err)) { std::cout << "FAIL sdf: " << err << "\n"; return 1; }
  if (!DockReader::readPdb(tmp + ".pdb", pdbLig, DockReader::PdbLigand, "LIG", err)) {
    std::cout << "FAIL pdb: " << err << "\n"; return 1;
  }

  using ResidueContacts::SaltBridges;
  {
    System s; double q[3];
    if (!build(pdb, sdf, s, q)) return 1;
    ResidueContacts::Result r = ResidueContacts::ligandContacts(
        s.el, s.xyz, s.resOf, s.residues, s.lig, 3.5, 30, ResidueContacts::kDistance, &s.ch);
    int sb = 0; bool onPartner = false;
    for (const ResidueContacts::Contact& k : r.shown)
      if (k.saltBridge) { sb++; onPartner = onPartner || k.residue.name + std::to_string(k.residue.number) == s.partner; }
    std::cout << "sdf: judged=" << ResidueContacts::saltBridgesWord(r) << " bridges=" << sb << "\n";
    if (r.saltBridges != SaltBridges::Judged) { std::cout << "FAIL: SDF ligand not judged: " << r.saltBridgeNote << "\n"; bad++; }
    if (!onPartner) { std::cout << "FAIL: no salt bridge to " << s.partner << "\n"; bad++; }
    if (std::string(ResidueContacts::saltBridgesWord(r)) != "yes") { std::cout << "FAIL: word\n"; bad++; }
  }
  {
    System s; double q[3];
    if (!build(pdb, pdbLig, s, q)) return 1;
    ResidueContacts::Result r = ResidueContacts::ligandContacts(
        s.el, s.xyz, s.resOf, s.residues, s.lig, 3.5, 30, ResidueContacts::kDistance, &s.ch);
    int sb = 0;
    for (const ResidueContacts::Contact& k : r.shown) sb += k.saltBridge;
    std::cout << "pdb: judged=" << ResidueContacts::saltBridgesWord(r) << " note=" << r.saltBridgeNote << "\n";
    if (r.saltBridges != SaltBridges::NotJudged || sb != 0) { std::cout << "FAIL: PDB ligand must be not judged\n"; bad++; }
    if (ResidueContacts::saltBridgeLegend(r).find("could not be judged") == std::string::npos) {
      std::cout << "FAIL: legend does not say could not be judged\n"; bad++;
    }
  }
  std::remove((tmp + ".sdf").c_str());
  std::remove((tmp + ".pdb").c_str());
  std::cout << (bad ? "FAIL\n" : "ok\n");
  return bad ? 1 : 0;
}
