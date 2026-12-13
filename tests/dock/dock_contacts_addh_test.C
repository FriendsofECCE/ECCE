// A crystal complex has no hydrogens; the Poses panel must still be able to mark
// hydrogen bonds, on hydrogens added to a copy for the analysis only (#1295), and
// must say so.  1iep: imatinib (STI) in Abl, which makes several to the hinge.
#include "dock/DockPrep.H"
#include "dock/ResidueContacts.H"

#include <iostream>
#include <map>

int main(int argc, char** argv)
{
  const std::string pdb = std::string(argc > 1 ? argv[1] : ".") + "/tests/dock/fixtures/1iep.pdb";
  DockMol mol;
  std::string err;
  if (!DockReader::readPdb(pdb, mol, DockReader::PdbReceptor, "STI", err)) {
    std::cout << "FAIL: " << pdb << ": " << err << "\n";
    return 1;
  }
  std::vector<int> el, resOf, lig;
  std::vector<double> xyz;
  std::vector<std::string> names;
  std::vector<ResidueContacts::Residue> residues;
  std::map<std::string, int> index;
  for (int i = 0; i < mol.numAtoms(); i++) {
    const DockAtom& a = mol.atoms[i];
    el.push_back(a.z);
    xyz.push_back(a.x); xyz.push_back(a.y); xyz.push_back(a.zc);
    names.push_back(a.name);
    const std::string key = a.chain + a.resName + std::to_string(a.resSeq);
    if (!index.count(key)) {
      index[key] = (int)residues.size();
      ResidueContacts::Residue r;
      r.name = a.resName; r.number = a.resSeq; r.chain = a.chain.empty() ? ' ' : a.chain[0];
      residues.push_back(r);
    }
    resOf.push_back(index[key]);
    if (a.resName == "STI") lig.push_back(i);
    if (a.z == 1) { std::cout << "FAIL: the fixture has hydrogens\n"; return 1; }
  }
  if (lig.empty()) { std::cout << "FAIL: no ligand in the fixture\n"; return 1; }
  const std::vector<int> el0 = el;
  const std::vector<double> xyz0 = xyz;

  using ResidueContacts::Hydrogens;
  int bad = 0;
  ResidueContacts::Result none = ResidueContacts::ligandContacts(el, xyz, resOf, residues, lig, 3.5, 30);
  if (none.hydrogens != Hydrogens::None) { std::cout << "FAIL: plain call claims hydrogens\n"; bad++; }

  ResidueContacts::Result r = ResidueContacts::ligandContactsAddingH(
      el, xyz, resOf, residues, names, lig, 3.5, 30);
  int hb = 0;
  for (const ResidueContacts::Contact& c : r.shown) hb += c.hbond;
  std::cout << "hydrogens=" << ResidueContacts::hydrogensWord(r) << " hbonds=" << hb
            << " note=" << r.hydrogenNote << "\n";
  if (r.hydrogens != Hydrogens::Added) { std::cout << "FAIL: hydrogens not added: " << r.hydrogenNote << "\n"; bad++; }
  if (std::string(ResidueContacts::hydrogensWord(r)) != "added") { std::cout << "FAIL: word\n"; bad++; }
  if (hb < 1) { std::cout << "FAIL: no hydrogen bond marked\n"; bad++; }
  if (ResidueContacts::hydrogenLegend(r).find("hydrogens added for this analysis") == std::string::npos) {
    std::cout << "FAIL: legend lacks the note: " << ResidueContacts::hydrogenLegend(r) << "\n"; bad++;
  }
  if (el != el0 || xyz != xyz0) { std::cout << "FAIL: the input was modified\n"; bad++; }

  // Without atom names nothing can be placed: say so, do not report "no bonds".
  ResidueContacts::Result nn = ResidueContacts::ligandContactsAddingH(
      el, xyz, resOf, residues, std::vector<std::string>(), lig, 3.5, 30);
  if (nn.hydrogens != Hydrogens::None || nn.hydrogenNote.empty() ||
      ResidueContacts::hydrogenLegend(nn).find(nn.hydrogenNote) == std::string::npos) {
    std::cout << "FAIL: missing names not reported with a reason\n"; bad++;
  }

  std::cout << (bad ? "FAIL\n" : "ok\n");
  return bad ? 1 : 0;
}
