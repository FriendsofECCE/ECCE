/**
 * @file DockSeries.C
 * One row per ligand of a docking series (#1373).
 */
#include "dsm/DockSeries.H"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

#include "dsm/PoseData.H"
#include "dock/ResidueContacts.H"
#include "dsm/EDSIFactory.H"
#include "dsm/ICalculation.H"
#include "dsm/PropertyTask.H"
#include "dsm/Resource.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "dsm/ScanPoint.H"
#include "dsm/SmilesBatch.H"
#include "dsm/TaskJob.H"
#include "dsm/VDoc.H"
#include "util/EcceURL.H"

using std::string;
using std::vector;

namespace {

//  The flat object SmilesBatch::measuredJson writes: {"IC50": 3.2, "note": "x"}.
//  Anything else is left alone rather than guessed at.
vector<std::pair<string, string> > parseMeasured(const string& json)
{
  vector<std::pair<string, string> > out;
  size_t i = json.find('{');
  if (i == string::npos) return out;
  for (i++; i < json.size(); ) {
    while (i < json.size() && (json[i] == ' ' || json[i] == ',')) i++;
    if (i >= json.size() || json[i] == '}') break;
    if (json[i] != '"') break;
    const size_t keyEnd = json.find('"', i + 1);
    if (keyEnd == string::npos) break;
    const string key = json.substr(i + 1, keyEnd - i - 1);
    size_t c = json.find(':', keyEnd);
    if (c == string::npos) break;
    for (c++; c < json.size() && json[c] == ' '; c++) ;
    string value;
    if (c < json.size() && json[c] == '"') {
      const size_t e = json.find('"', c + 1);
      if (e == string::npos) break;
      value = json.substr(c + 1, e - c - 1);
      i = e + 1;
    } else {
      size_t e = c;
      while (e < json.size() && json[e] != ',' && json[e] != '}') e++;
      value = json.substr(c, e - c);
      while (!value.empty() && value.back() == ' ') value.pop_back();
      i = e;
    }
    out.push_back(std::make_pair(key, value));
  }
  return out;
}

string boxWords(const ResidueContacts::Box& b)
{
  if (!b.valid) return "";
  char buf[160];
  snprintf(buf, sizeof buf, "centre %.3f, %.3f, %.3f; size %g x %g x %g A",
           b.centre[0], b.centre[1], b.centre[2], b.size[0], b.size[1], b.size[2]);
  return buf;
}

bool sameBox(const ResidueContacts::Box& a, const ResidueContacts::Box& b)
{
  if (!a.valid || !b.valid) return true;   // nothing to disagree with
  for (int k = 0; k < 3; k++)
    if (std::fabs(a.centre[k] - b.centre[k]) > 1e-3 ||
        std::fabs(a.size[k] - b.size[k]) > 1e-3) return false;
  return true;
}

}  // namespace


const char *DockSeries::caveat(void)
{
  return "A Vina score ranks the poses of one ligand well and ranks different "
         "ligands against each other poorly: read the table as triage, not as a "
         "binding affinity.";
}


DockSeries::Report DockSeries::compare(const EcceURL& at, double window)
{
  Report rep;
  rep.window = window;
  Resource *r = EDSIFactory::getResource(at);
  EcceURL folderUrl = at;
  if (r && r->getContentType() == ResourceDescriptor::CT_CALCULATION)
    folderUrl = at.getParent();
  Resource *folder = EDSIFactory::getResource(folderUrl);
  vector<Resource*> *kids = folder ? folder->getChildren() : 0;
  if (!kids) { rep.message = "No such folder."; return rep; }
  rep.folderUrl = folderUrl.toString();

  ResidueContacts::Box shared;
  vector<ResidueContacts::Box> boxes;
  for (Resource *k : *kids) {
    ResourceType *rt = k->getDescriptor();
    if (!rt || rt->getName() != "vina_es") continue;
    TaskJob *job = dynamic_cast<TaskJob*>(k);
    PropertyTask *task = dynamic_cast<PropertyTask*>(k);
    ICalculation *ic = dynamic_cast<ICalculation*>(k);
    if (!job || !task) continue;

    Row row;
    row.name = k->getName();
    row.url = k->getURL().toString();
    const ResourceDescriptor::RUNSTATE st = job->getState();
    row.finished = st == ResourceDescriptor::STATE_COMPLETED ||
                   st == ResourceDescriptor::STATE_UNSUCCESSFUL;
    row.state = st == ResourceDescriptor::STATE_COMPLETED ? "completed"
              : row.finished ? "not completed" : "not run";
    row.measured = parseMeasured(k->getProp(VDoc::getEcceNamespace() + ":" +
                                            SmilesBatch::kMeasuredProp));

    const ResidueContacts::Box box = PoseData::searchBox(ic);
    boxes.push_back(box);
    if (box.valid && !shared.valid) shared = box;

    if (ScanPoint::ensembleIsPoses(task)) row.poses = ScanPoint::ensembleSize(task);
    if (row.poses > 0) {
      row.scored = true;
      row.best = ScanPoint::conformerEnergy(task, 1);
      row.spread = ScanPoint::conformerEnergy(task, row.poses) - row.best;
      for (int rank = 1; rank <= row.poses; rank++)
        if (ScanPoint::conformerEnergy(task, rank) <= row.best + window) row.within++;
      //  The contacts of the best pose: what the ligand touches is the part of
      //  the row that carries chemistry, and it is read the way the Poses panel
      //  reads it.
      PoseData pose(task);
      pose.referenceRank(1);
      const ResidueContacts::Result& c =
          pose.contacts(1, ResidueContacts::kHBondDistance, ResidueContacts::kHBondAngle);
      row.contacts = c.total;
      row.contactsJudged = !c.shown.empty() || c.total > 0;
      row.contactNote = !c.residueNote.empty() ? c.residueNote : c.hydrogenNote;
      const bool chain = pose.multiChain();
      for (const ResidueContacts::Contact& x : c.shown) {
        string t = x.residue.name + std::to_string(x.residue.number);
        if (chain && x.residue.chain != ' ') t = string(1, x.residue.chain) + ":" + t;
        row.residues.push_back(t);
        if (x.hbond) row.hbonds++;
        if (x.saltBridge) row.saltBridges++;
      }
      if (c.hydrogens == ResidueContacts::Hydrogens::None) row.hbonds = 0;
    } else {
      row.note = row.finished ? "no pose was stored" : "not run yet";
    }
    rep.rows.push_back(row);
  }

  for (size_t i = 0; i < rep.rows.size(); i++) {
    rep.rows[i].sameBox = sameBox(shared, boxes[i]);
    if (!rep.rows[i].sameBox) rep.boxShared = false;
  }
  rep.box = boxWords(shared);

  //  Best affinity first; a member with no score has nothing to rank by, so it
  //  goes last with its reason rather than at the top as a zero.
  std::stable_sort(rep.rows.begin(), rep.rows.end(),
                   [](const Row& a, const Row& b) {
                     if (a.scored != b.scored) return a.scored;
                     return a.scored && a.best < b.best;
                   });

  for (const Row& row : rep.rows)
    for (const auto& m : row.measured)
      if (std::find(rep.measuredColumns.begin(), rep.measuredColumns.end(), m.first) ==
          rep.measuredColumns.end())
        rep.measuredColumns.push_back(m.first);

  rep.ok = !rep.rows.empty();
  if (!rep.ok) rep.message = "No docking calculation in this folder.";
  else if (!rep.boxShared)
    rep.message = "Members were docked in different search boxes, so their scores "
                  "do not compare.";
  return rep;
}
