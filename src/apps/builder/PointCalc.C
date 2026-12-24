#include <cstdio>

#include "dsm/EDSIFactory.H"
#include "dsm/PropertyTask.H"
#include "dsm/IPropCalculation.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/TaskJob.H"
#include "dsm/ScanPoint.H"
#include "tdat/PropTSVecTable.H"
#include "tdat/TAtm.H"
#include "tdat/Fragment.H"
#include "tdat/GeomConstraint.H"
#include "tdat/GeomConstraintModel.H"
#include "tdat/GeomConstraintRules.H"
#include "dsm/ChemistryTask.H"
#include "util/EcceURL.H"

#include "PointCalc.H"

bool applyPointStructure(Fragment *frag, const std::vector<double>& xyz,
                         std::string& why)
{
  return ScanPoint::apply(frag, xyz, why);
}

// A copy that is optimised at a scan point must not repeat the scan; plain
// fixed constraints stay, since they still mean something to an optimisation.
static void dropScanConstraints(PropertyTask *task, Fragment *frag)
{
  ChemistryTask *chem = dynamic_cast<ChemistryTask*>(task);
  if (!chem) return;
  GeomConstraintModel model(*frag, GeomConstraintRules());
  if (!chem->getGeomConstraintModel(model) || model.size() == 0) return;
  std::vector<const GeomConstraint*> doomed;
  for (int n = 1; n <= 4; n++) {
    std::vector<GeomConstraint*> *all = n == 1 ? model.getAtomConstraints()
        : n == 2 ? model.getBondConstraints()
        : n == 3 ? model.getAngleConstraints() : model.getTorsionConstraints();
    for (size_t i = 0; all && i < all->size(); i++)
      if ((*all)[i]->getScanSteps() > 0) doomed.push_back((*all)[i]);
    delete all;
  }
  if (doomed.empty()) return;
  for (size_t i = 0; i < doomed.size(); i++) model.remove(doomed[i]);
  chem->setGeomConstraintModel(&model);
}

std::string newCalcFromPoint(IPropCalculation *calc, const std::string& key,
                             int frame, int point, std::string& why)
{
  if (!calc) { why = "No calculation."; return ""; }
  PropTSVecTable *geom = dynamic_cast<PropTSVecTable*>(calc->getProperty(key));
  if (!geom || frame < 0 || frame >= (int)geom->tables()) {
    why = "This point has no stored structure.";
    return "";
  }
  return newCalcFromStructure(calc, geom->values(frame), point, why);
}

std::string newCalcFromStructure(IPropCalculation *calc, const std::vector<double>& xyz,
                                 int point, std::string& why)
{
  if (!calc) { why = "No calculation."; return ""; }
  EcceURL url = calc->getURL();
  Resource *source = EDSIFactory::getResource(url);
  if (!source) { why = "The calculation cannot be opened."; return ""; }
  EcceURL copyUrl = url;
  if (!source->copy(copyUrl)) {
    why = source->messages();
    return "";
  }
  Resource *copy = EDSIFactory::getResource(copyUrl);
  PropertyTask *task = dynamic_cast<PropertyTask*>(copy);
  Fragment *frag = task ? task->fragment() : 0;
  if (!frag) { why = "The copy has no chemical system."; return ""; }
  if (!applyPointStructure(frag, xyz, why)) return "";
  task->fragment(frag);
  dropScanConstraints(task, frag);
  task->resetForRerun(ResourceDescriptor::STATE_CREATED);
  // resetForRerun removes the deck only on a state change, and the copy may
  // already be Created; the scan's deck would be kept as a hand edit (#1457).
  task->removeInputFiles();
  task->addProp(TaskJob::inputFingerprintProp(), "");

  // The copy has a generated name; a failed rename keeps it.
  char suffix[32];
  snprintf(suffix, sizeof suffix, "_point_%d", point);
  EcceURL named = url.getParent().getChild(url.getFilePathTail() + suffix);
  if (copy->move(named)) copyUrl = named;
  EDSIFactory::notifyCreate(copyUrl.toString(), true);
  return copyUrl.toString();
}
