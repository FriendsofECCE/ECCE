#include "dsm/DockSetupCalc.H"
#include "dsm/ChemistryTask.H"
#include "dsm/EDSIFactory.H"
#include "dsm/ICalculation.H"
#include "dsm/Resource.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "dsm/Series.H"
#include "tdat/DockSetup.H"
#include "tdat/Fragment.H"
#include "tdat/GUIValues.H"
#include "tdat/SpinMult.H"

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
