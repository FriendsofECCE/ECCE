// Opening the poses of a docking run holds the whole receptor, so every
// per-pose step is paid at protein size (#1293).  1iep is 4710 atoms, about
// the size of the run that took seconds to open.  This times the steps the
// Poses panel runs per pose that need no window: the Fragment, its bond
// perception and the ligand contacts.
#include "dock/DockPrep.H"
#include "dock/ResidueContacts.H"
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "tdat/TPerTab.H"

#include <chrono>
#include <iostream>
#include <map>

static double since(std::chrono::steady_clock::time_point t)
{
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
}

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
  }
  if (el.size() < 4000 || lig.empty()) { std::cout << "FAIL: fixture too small\n"; return 1; }

  // As EnsemblePropertyPanel::geometry(): atoms from the stored trace, then bonds.
  TPerTab pt;
  auto t = std::chrono::steady_clock::now();
  Fragment f;
  for (size_t i = 0; i < el.size(); i++) f.addAtom(pt.atomicSymbol(el[i]), &xyz[3*i]);
  const double tFrag = since(t);
  t = std::chrono::steady_clock::now();
  f.deleteAllBonds();
  f.addCovalentBonds();
  const double tBonds = since(t);
  const size_t nBonds = f.bonds()->size();

  t = std::chrono::steady_clock::now();
  ResidueContacts::Result r = ResidueContacts::ligandContactsAddingH(
      el, xyz, resOf, residues, names, lig, 3.5, 30);
  const double tContacts = since(t);

  std::cout << "atoms=" << el.size() << " bonds=" << nBonds
            << " fragment=" << tFrag << "s bonds=" << tBonds
            << "s contacts=" << tContacts << "s\n";

  // The ceiling is generous because the build host is shared; it catches a
  // term that has become quadratic or worse, not a few tenths of a second.
  const double kCeiling = 10.0;
  int bad = 0;
  if (nBonds < el.size() / 2) { std::cout << "FAIL: too few bonds\n"; bad++; }
  if (r.shown.empty()) { std::cout << "FAIL: no contacts found\n"; bad++; }
  if (tFrag + tBonds + tContacts > kCeiling) { std::cout << "FAIL: slower than " << kCeiling << " s\n"; bad++; }
  std::cout << (bad ? "FAIL\n" : "ok\n");
  return bad ? 1 : 0;
}
