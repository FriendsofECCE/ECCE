#include "dsm/DockSetupCalc.H"
#include "dsm/ChemistryTask.H"
#include "dsm/EDSIFactory.H"
#include "dsm/ICalculation.H"
#include "dsm/Resource.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "dsm/Series.H"
#include "tdat/DockSetup.H"
#include "tdat/LigandSelect.H"
#include "tdat/Fragment.H"
#include "tdat/GUIValues.H"
#include "tdat/SpinMult.H"
#include "dock/DockSplit.H"

#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include <algorithm>
#include <memory>

namespace DockSetupCalc {

std::vector<Candidate> structures(const EcceURL& folder)
{
  std::vector<Candidate> out;
  Resource *parent = EDSIFactory::getResource(folder);
  std::vector<Resource*> *kids = parent ? parent->getChildren(true) : 0;
  for (size_t i = 0; kids && i < kids->size(); i++) {
    std::string name, why;
    const std::string url = (*kids)[i]->getURL().toString();
    if (!dynamic_cast<ChemistryTask*>((*kids)[i])) continue;
    std::unique_ptr<Fragment> f(Series::structure(url, "", name, why));
    if (!f || f->numAtoms() == 0) continue;
    Candidate c;
    c.name = (*kids)[i]->getName();
    c.url = url;
    c.protein = DockSetup::looksLikeProtein(*f);
    out.push_back(c);
  }
  std::sort(out.begin(), out.end(),
            [](const Candidate& a, const Candidate& b) { return a.name < b.name; });
  return out;
}

std::string storeStructure(const EcceURL& folder, const std::string& stem,
                           Fragment& frag, std::string& why)
{
  Resource *parent = EDSIFactory::getResource(folder);
  if (!parent) { why = "no such folder"; return ""; }
  std::string base;
  for (size_t i = 0; i < stem.size(); i++) {
    const char c = stem[i];
    base += (isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.') ? c : '_';
  }
  // A leading dot would hide the stored structure from every listing
  // (FileEDSI skips dot names), so the caller's file would vanish silently.
  size_t start = base.find_first_not_of('.');
  base = (start == std::string::npos) ? "" : base.substr(start);
  if (base.empty()) base = "structure";
  std::string name = base;
  for (int n = 2; EDSIFactory::getResource(folder.getChild(name)); n++)
    name = base + "-" + std::to_string(n);
  Resource *r = 0;
  try {
    r = parent->createChild(name, ResourceDescriptor::RT_VIRTUAL_DOCUMENT,
                            ResourceDescriptor::CT_CALCULATION,
                            ResourceDescriptor::AT_UNDEFINED);
  } catch (...) {
  }
  ChemistryTask *ct = dynamic_cast<ChemistryTask*>(r);
  if (!ct || !ct->fragment(&frag)) {
    if (r) r->remove();
    why = "the structure could not be stored in the project";
    return "";
  }
  return r->getURL().toString();
}

Complex splitComplex(const std::string& pdbPath)
{
  Complex c;
  std::vector<DockSplitAtom> atoms;
  if (!DockSplit::readPdb(pdbPath, atoms, c.why)) return c;
  DockSplitResult r = DockSplit::split(atoms, "");
  if (!r.ok) { c.why = r.error; return c; }
  if (r.ligand.size() < 5 || r.receptor.empty()) { c.why = "no ligand found"; return c; }
  // The same record scan as DockSplit::readPdb, so index i is the same atom.
  std::vector<std::string> lines;
  std::ifstream in(pdbPath.c_str());
  std::string l;
  while (std::getline(in, l)) {
    if (l.compare(0, 6, "ENDMDL") == 0) break;
    if (l.compare(0, 6, "ATOM  ") == 0 || l.compare(0, 6, "HETATM") == 0) lines.push_back(l);
  }
  if (lines.size() != atoms.size()) { c.why = "unreadable PDB records"; return c; }
  //  The chosen ligand's residue, and every other copy of it left among the
  //  receptor atoms (#1444).
  std::string ligRes = r.ligand.empty() ? std::string()
                     : atoms[r.ligand.front()].resName;
  while (!ligRes.empty() && ligRes.back() == ' ') ligRes.erase(ligRes.size() - 1);
  while (!ligRes.empty() && ligRes.front() == ' ') ligRes.erase(ligRes.begin());
  //  Only a ligand that is one residue of its own kind is looked for again.
  //  A polymer, water or ion name (a free TRP, a glycan, a chloride) says
  //  nothing about the copies: removing every residue of that name would cut
  //  the receptor apart, so the question is not asked at all then.
  {
    bool oneResidue = true;
    for (size_t i = 1; i < r.ligand.size() && oneResidue; i++)
      if (atoms[r.ligand[i]].resName != atoms[r.ligand.front()].resName ||
          atoms[r.ligand[i]].resNum != atoms[r.ligand.front()].resNum ||
          atoms[r.ligand[i]].chain != atoms[r.ligand.front()].chain)
        oneResidue = false;
    if (!oneResidue ||
        LigandSelect::residueClass(ligRes) != LigandSelect::RES_OTHER)
      ligRes.clear();
  }
  std::set<std::string> copySeen;
  std::set<size_t> copyAtoms;
  if (!ligRes.empty()) {
    //  A copy is a whole residue of the same name AND the same size as the
    //  chosen ligand, gathered per residue.  The name alone is not enough:
    //  MSE, and other modified residues, carry a HETATM name while sitting
    //  inside a chain, and removing those would cut the protein apart.
    std::map<std::string, std::vector<size_t> > byResidue;
    for (size_t i = 0; i < r.receptor.size(); i++) {
      const DockSplitAtom& a = atoms[r.receptor[i]];
      if (a.resName != ligRes) continue;
      byResidue[a.resNum + "|" + a.chain].push_back(r.receptor[i]);
    }
    //  The ligand's own residues, so a ligand spanning more than one residue
    //  is measured against the size of one of them.
    std::map<std::string, size_t> ligSizes;
    for (size_t i = 0; i < r.ligand.size(); i++) {
      const DockSplitAtom& a = atoms[r.ligand[i]];
      ligSizes[a.resNum + "|" + a.chain]++;
    }
    size_t ligSize = 0;
    for (std::map<std::string, size_t>::const_iterator it = ligSizes.begin();
         it != ligSizes.end(); ++it)
      if (it->second > ligSize) ligSize = it->second;
    for (std::map<std::string, std::vector<size_t> >::const_iterator it =
             byResidue.begin(); it != byResidue.end(); ++it) {
      if (it->second.size() != ligSize) continue;
      for (size_t k = 0; k < it->second.size(); k++) copyAtoms.insert(it->second[k]);
      const DockSplitAtom& a = atoms[it->second.front()];
      std::string label = ligRes + " " + a.resNum;
      if (!a.chain.empty() && a.chain != " ") label += " " + a.chain;
      //  Keyed by residue number so 201 comes before 1001, not after it.
      copySeen.insert(std::string(8 - std::min<size_t>(8, a.resNum.size()), '0') +
                      a.resNum + "\t" + label);
    }
  }
  for (const std::string& s : copySeen)
    c.copies.push_back(s.substr(s.find('\t') + 1));
  if (copyAtoms.empty()) c.copies.clear();
  for (size_t i = 0; i < r.receptor.size(); i++) {
    if (copyAtoms.count(r.receptor[i])) continue;
    c.receptorPdbNoCopies += lines[r.receptor[i]] + "\n";
  }
  c.receptorPdbNoCopies += "END\n";
  for (size_t i = 0; i < r.receptor.size(); i++) c.receptorPdb += lines[r.receptor[i]] + "\n";
  for (size_t i = 0; i < r.ligand.size(); i++) c.ligandPdb += lines[r.ligand[i]] + "\n";
  c.receptorPdb += "END\n";
  c.ligandPdb += "END\n";
  Fragment rec;
  std::istringstream is(c.receptorPdb);
  // useCell false: a crystal's CRYST1 must not make the receptor a periodic system.
  if (!rec.restorePDB(is, 1.0, false, 1, " ", true, false, " ", false) ||
      !DockSetup::looksLikeProtein(rec)) {
    c.why = "the larger part is not a protein";
    return c;
  }
  c.warnings = r.warnings;
  c.found = true;
  return c;
}

Made create(const EcceURL& folder, const std::string& name,
            const std::string& receptorUrl, const std::string& ligandUrl)
{
  Made m;
  std::string rn, ln;
  std::unique_ptr<Fragment> rec(Series::structure(receptorUrl, "", rn, m.why));
  if (!rec) { m.why = "receptor: " + m.why; return m; }
  std::unique_ptr<Fragment> lig(Series::structure(ligandUrl, "", ln, m.why));
  if (!lig) { m.why = "ligand: " + m.why; return m; }
  m.summary = DockSetup::summaryLine(rn, rec.get(), ln, lig.get());

  ResourceType *rt = 0;
  std::vector<ResourceType*> types = ResourceDescriptor::getResourceDescriptor().getResourceTypes();
  for (size_t i = 0; i < types.size() && !rt; i++)
    if (types[i]->getName() == "vina_es") rt = types[i];
  Resource *parent = EDSIFactory::getResource(folder);
  if (!rt || !parent) { m.why = "no such folder, or Vina is not registered"; return m; }
  if (EDSIFactory::getResource(folder.getChild(name))) {
    m.why = "a calculation named " + name + " exists in the folder";
    return m;
  }
  int first = 0, count = 0;
  std::unique_ptr<Fragment> both(DockSetup::combine(*rec, *lig, first, count));
  both->charge(0);
  const int mult = ((both->nuclearCharge()) % 2 == 0) ? 1 : 2;
  Resource *r = parent->createChild(name, rt);
  ChemistryTask *ct = dynamic_cast<ChemistryTask*>(r);
  ICalculation *calc = dynamic_cast<ICalculation*>(r);
  if (!ct || !calc || !ct->fragment(both.get()) ||
      !calc->spinMultiplicity((SpinMult::SpinMultEnum)mult) || !calc->openShells(mult - 1)) {
    if (r) r->remove();
    m.why = "the calculation could not be created";
    return m;
  }
  m.ligandAtoms = DockSetup::ligandAtomSpec(first, count);
  GUIValues *g = calc->guiparams();
  if (!g) g = new GUIValues;
  GUIValue nv;
  nv.m_key = "ES.Runtype.Docking.LigandAtoms";
  nv.m_type = "text_input";
  nv.m_sensitive = true;
  nv.m_write = true;
  nv.setValue(m.ligandAtoms);
  g->set(nv.m_key, new GUIValue(nv));
  // The ligand is parked clear of the receptor, so the automatic box is not
  // on a binding site until the Builder places one.
  GUIValue np = nv;
  np.m_key = "ES.Runtype.Vina.BoxUnplaced";
  np.m_type = "toggle_input";
  np.setValue("1");
  g->set(np.m_key, new GUIValue(np));
  calc->guiparams(g);
  delete g;
  m.ok = true;
  m.url = r->getURL().toString();
  return m;
}

}
