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

#include <cmath>
#include <cstdio>
#include <cstdlib>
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
    //  A copy must be a whole molecule of its own: every atom of the chosen
    //  ligand's residue name that hangs together by itself, with the same
    //  atom count as the ligand.  Matching by residue name and size alone
    //  was not safe -- an N-linked NAG, a phosphoserine, a residue split by
    //  an insertion code or an alternate location all match that way while
    //  being bonded into the protein, and removing them cuts it apart.
    std::vector<int> comp;
    DockSplit::components(atoms, comp);
    std::map<int, std::vector<size_t> > byMolecule;   //  whole molecules
    std::set<int> ligandMolecules;
    for (size_t i = 0; i < r.ligand.size(); i++)
      ligandMolecules.insert(comp[r.ligand[i]]);
    for (size_t i = 0; i < atoms.size(); i++) byMolecule[comp[i]].push_back(i);
    //  What one copy weighs: the chosen ligand's own molecule.
    size_t ligSize = 0;
    for (std::set<int>::const_iterator it = ligandMolecules.begin();
         it != ligandMolecules.end(); ++it)
      ligSize = std::max(ligSize, byMolecule[*it].size());
    std::set<size_t> inReceptor(r.receptor.begin(), r.receptor.end());
    for (std::map<int, std::vector<size_t> >::const_iterator it =
             byMolecule.begin(); it != byMolecule.end(); ++it) {
      if (ligandMolecules.count(it->first)) continue;     //  the ligand itself
      if (it->second.size() != ligSize) continue;
      bool whole = true;
      for (size_t k = 0; k < it->second.size() && whole; k++) {
        //  Every atom of the molecule must be the ligand's residue and must
        //  be on the receptor's side; a molecule the split divided is not a
        //  copy of anything.
        std::string nm = atoms[it->second[k]].resName;
        while (!nm.empty() && nm.back() == ' ') nm.erase(nm.size() - 1);
        while (!nm.empty() && nm.front() == ' ') nm.erase(nm.begin());
        if (nm != ligRes || !inReceptor.count(it->second[k])) whole = false;
      }
      if (!whole) continue;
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
  //  Nothing to offer unless a copy was really found: an empty
  //  receptorPdbNoCopies is what says so, as the header promises.
  if (copyAtoms.empty()) {
    c.copies.clear();
  } else {
    for (size_t i = 0; i < r.receptor.size(); i++) {
      if (copyAtoms.count(r.receptor[i])) continue;
      c.receptorPdbNoCopies += lines[r.receptor[i]] + "\n";
    }
    c.receptorPdbNoCopies += "END\n";
  }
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

namespace {

std::vector<DockSplitAtom> splitAtomsOf(const Fragment& f)
{
  const int n = (int)f.numAtoms();
  std::vector<DockSplitAtom> atoms(n);
  for (int i = 0; i < n; i++) {
    TAtm *at = const_cast<Fragment&>(f).atomRef(i);
    DockSplitAtom& a = atoms[i];
    a.element = at->atomicSymbol();
    a.x = at->coordinates()[0]; a.y = at->coordinates()[1]; a.z = at->coordinates()[2];
    if (Residue *r = at->getResidue()) {
      a.resName = r->name();
      a.resNum = std::to_string(at->residueNumber());
      a.chain = std::string(1, r->chain());
    }
  }
  return atoms;
}

std::string guiValue(GUIValues *g, const std::string& key)
{
  GUIValue *v = g ? g->get(key) : 0;
  return v ? v->getValueAsString() : std::string();
}

// The key's own type is kept where it has one: the editor draws the control from it,
// and a spin control written out as a text_input comes back as the wrong widget.
void storeValue(GUIValues *g, const std::string& key, const std::string& value,
                const std::string& type, const std::string& units = "")
{
  GUIValue v;
  if (GUIValue *old = g->get(key)) v = *old;
  v.m_key = key;
  if (v.m_type.empty()) v.m_type = type;
  if (v.m_units.empty()) v.m_units = units;
  v.m_sensitive = true;
  v.m_write = true;
  v.setValue(value);
  g->set(key, new GUIValue(v));
}

// The search box the whole series shares.  Affinities from different boxes do not
// compare, so every member docks in the template's own box: where the template has a
// placed box that box is copied, and where it is automatic (centred on the
// calculation's own ligand) the box is worked out once, from the template's ligand by
// ai.vina's own rule, and written on each member as a placed one.
double round1(double v)
{
  // ai.vina rounds with Perl's sprintf("%.1f"), so round here the same way rather
  // than with arithmetic: half-way values must land on the same side in both.
  char buf[32];
  snprintf(buf, sizeof buf, "%.1f", v);
  return atof(buf);
}

double boxNumber(GUIValues *g, const std::string& key, double fallback)
{
  // ai.vina's num_option: anything that is not a plain number is the default.
  const std::string v = guiValue(g, key);
  const char *b = v.c_str();
  char *endp = 0;
  const double d = strtod(b, &endp);
  if (endp == b) return fallback;
  while (*endp == ' ' || *endp == '\t') endp++;
  return *endp ? fallback : d;
}

bool templateBox(GUIValues *g, const Fragment& frag, const std::vector<int>& ligand,
                 double centre[3], double size[3], bool& frozen, std::string& why)
{
  static const char *AXES[3] = {"X", "Y", "Z"};
  const std::string autoBox = guiValue(g, "ES.Runtype.Vina.BoxAuto");
  const bool automatic = autoBox.empty() || autoBox != "0";
  frozen = false;
  if (!automatic) {
    for (int k = 0; k < 3; k++) {
      centre[k] = boxNumber(g, std::string("ES.Runtype.Vina.BoxCenter") + AXES[k], 0.0);
      size[k] = boxNumber(g, std::string("ES.Runtype.Vina.BoxSize") + AXES[k], 20.0);
      if (size[k] <= 0) {
        why = "the template's search box has no size on " + std::string(AXES[k]);
        return false;
      }
    }
    return true;
  }
  //  Docking set-up parks the ligand clear of the receptor (#1298), and an automatic
  //  box follows it there, off the protein.  Freezing that box would dock the whole
  //  series away from the site and say nothing, so the template needs a real one.
  if (guiValue(g, "ES.Runtype.Vina.BoxUnplaced") == "1") {
    why = "the template's search box is automatic and has not been placed: it follows "
          "the parked ligand, not a binding site.  Select the site in the Builder and "
          "use Tools > Docking Box Around Selection on the template first";
    return false;
  }
  if (ligand.empty()) {
    why = "the template's search box is automatic and it has no ligand to take it "
          "from: place a box on the template first";
    return false;
  }
  double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
  for (int i : ligand) {
    if (i < 0 || i >= (int)frag.numAtoms()) continue;
    const double *p = const_cast<Fragment&>(frag).atomRef(i)->coordinates();
    for (int k = 0; k < 3; k++) {
      if (p[k] < lo[k]) lo[k] = p[k];
      if (p[k] > hi[k]) hi[k] = p[k];
    }
  }
  if (lo[0] > hi[0]) { why = "the template's ligand has no coordinates"; return false; }
  double margin = boxNumber(g, "ES.Runtype.Vina.BoxMargin", 5.0);
  if (margin < 0) margin = 5.0;
  for (int k = 0; k < 3; k++) {
    centre[k] = round1((lo[k] + hi[k]) / 2.0);
    size[k] = round1(hi[k] - lo[k] + 2 * margin);
    if (size[k] < 16.0) size[k] = 16.0;
  }
  frozen = true;
  return true;
}

}  // namespace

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

Made createFromTemplate(const EcceURL& folder, const std::string& name,
                        const std::string& templateUrl, Fragment& ligand)
{
  Made m;
  Resource *tres = EDSIFactory::getResource(EcceURL(templateUrl));
  ICalculation *tcalc = dynamic_cast<ICalculation*>(tres);
  if (!tcalc) { m.why = "the template is not a calculation"; return m; }
  ResourceType *trt = tres->getDescriptor();
  if (!trt || trt->getName() != "vina_es") {
    m.why = "the template is not a Vina docking calculation";
    return m;
  }
  std::unique_ptr<Fragment> tfrag(tcalc->fragment());
  if (!tfrag || tfrag->numAtoms() == 0) {
    m.why = "the template has no structure";
    return m;
  }
  std::unique_ptr<GUIValues> g(tcalc->guiparams());
  // The template's own ligand goes; its receptor is what every member shares.  The
  // split is DockSplit's, so the receptor here is the one the job script would dock.
  const DockSplitResult sp = DockSplit::split(splitAtomsOf(*tfrag),
                                              guiValue(g.get(), "ES.Runtype.Docking.LigandAtoms"));
  if (!sp.ok) { m.why = "the template: " + sp.error; return m; }
  if (sp.receptor.empty()) { m.why = "the template is all ligand"; return m; }
  std::unique_ptr<Fragment> rec(new Fragment(*tfrag));
  for (std::vector<int>::const_reverse_iterator i = sp.ligand.rbegin();
       i != sp.ligand.rend(); ++i)
    rec->deleteAtom(*i, true);

  double centre[3] = {0, 0, 0}, size[3] = {0, 0, 0};
  bool frozen = false;
  if (!templateBox(g.get(), *tfrag, sp.ligand, centre, size, frozen, m.why)) return m;

  int first = 0, count = 0;
  std::unique_ptr<Fragment> both(DockSetup::combine(*rec, ligand, first, count));
  if (!both || count == 0) { m.why = "the ligand could not be added"; return m; }
  // Vina searches the box wherever the ligand starts, but a member drawn outside the
  // site reads as a mistake, so it starts at the centre of the box it is docked in.
  double mid[3] = {0, 0, 0};
  for (int i = 0; i < count; i++) {
    const double *p = both->atomRef(first + i)->coordinates();
    for (int k = 0; k < 3; k++) mid[k] += p[k];
  }
  for (int i = 0; i < count; i++) {
    TAtm *at = both->atomRef(first + i);
    const double *p = at->coordinates();
    double q[3];
    for (int k = 0; k < 3; k++) q[k] = p[k] - mid[k] / count + centre[k];
    at->coordinates(q);
  }
  both->charge(0);
  const int mult = ((both->nuclearCharge()) % 2 == 0) ? 1 : 2;
  m.ligandAtoms = DockSetup::ligandAtomSpec(first, count);
  m.summary = DockSetup::summaryLine(tres->getName(), rec.get(), name, &ligand);

  //  No deck yet: the copy still carries the template's ligand atoms and box, and a
  //  deck written from those names atoms this structure does not have.  The settings
  //  below are the copy's own, and makeReady writes the deck from them.
  const Series::Outcome o = Series::fromTemplate(EcceURL(templateUrl),
                                                 folder.getChild(name), both.get(),
                                                 mult, false);
  if (!o.ok) { m.why = o.note.empty() ? "the calculation could not be created" : o.note; return m; }
  m.url = o.url;
  Resource *r = EDSIFactory::getResource(EcceURL(m.url));
  ICalculation *calc = dynamic_cast<ICalculation*>(r);
  //  Leave nothing behind that still carries the template's deck: the copy is
  //  Created, so it cannot be launched, but a stale deck on disk reads as this
  //  member's own.
  if (!calc) {
    m.why = "the copy is not a calculation";
    if (r) r->remove();
    m.url.clear();
    return m;
  }
  GUIValues *ng = calc->guiparams();
  if (!ng) ng = new GUIValues;
  // The ligand is not the template's, so its atoms are not either; the deck the copy
  // already carries names the template's, which is why it is written again below.
  storeValue(ng, "ES.Runtype.Docking.LigandAtoms", m.ligandAtoms, "text_input");
  // The box is written out as a placed one even where the template left it automatic:
  // automatic means "centred on this calculation's own ligand", and a series whose
  // members each had their own box would be comparing affinities from different boxes.
  static const char *kAxis[3] = {"X", "Y", "Z"};
  for (int k = 0; k < 3; k++) {
    char buf[32];
    snprintf(buf, sizeof buf, "%.1f", centre[k]);
    storeValue(ng, std::string("ES.Runtype.Vina.BoxCenter") + kAxis[k], buf,
               "float_input", "A");
    snprintf(buf, sizeof buf, "%.1f", size[k]);
    storeValue(ng, std::string("ES.Runtype.Vina.BoxSize") + kAxis[k], buf,
               "float_input", "A");
  }
  storeValue(ng, "ES.Runtype.Vina.BoxAuto", "0", "toggle_input");
  storeValue(ng, "ES.Runtype.Vina.BoxUnplaced", "0", "toggle_input");
  if (frozen)
    m.summary += "; the template's box was automatic, so the series uses the one its "
                 "own ligand gives";
  // The charge is this ligand's, not the template's; where the bonding does not
  // decide it the template's value stays and the summary says so, since a guessed
  // charge changes the protonation Vina scores.
  int net = 0;
  std::string chargeWhy;
  if (DockSetup::ligandNetCharge(ligand, net, chargeWhy))
    storeValue(ng, "ES.Runtype.Docking.LigandCharge", std::to_string(net), "text_input");
  else
    m.summary += "; the ligand charge could not be decided (" + chargeWhy +
                 "), so the template's is kept";
  calc->guiparams(ng);
  delete ng;
  std::string why;
  if (!Series::makeReady(EcceURL(m.url), why)) {
    m.why = why.empty() ? "the deck could not be written for the new ligand" : why;
    if (r) r->remove();
    m.url.clear();
    return m;
  }
  m.ok = true;
  return m;
}

}
