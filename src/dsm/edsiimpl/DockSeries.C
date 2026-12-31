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
//  A measured value comes from a user's table, so it can hold a quote, and
//  json.dumps may lay the object out over several lines: a reader that stops
//  at the first of those silently drops every later column (agy, 12-25).  A
//  nested array or object is skipped whole rather than half-read.
vector<std::pair<string, string> > parseMeasured(const string& json)
{
  vector<std::pair<string, string> > out;
  size_t i = json.find('{');
  if (i == string::npos) return out;
  auto space = [&](size_t at) {
    while (at < json.size() && isspace((unsigned char)json[at])) at++;
    return at;
  };
  //  A JSON string from `at` (which is its opening quote): its text with the
  //  escapes undone, and `at` left just past the closing quote.
  auto readString = [&](size_t& at, string& text) {
    if (at >= json.size() || json[at] != '"') return false;
    for (at++; at < json.size(); at++) {
      if (json[at] == '\\' && at + 1 < json.size()) {
        const char c = json[++at];
        text += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c;
      } else if (json[at] == '"') {
        at++;
        return true;
      } else {
        text += json[at];
      }
    }
    return false;
  };
  for (i++; ; ) {
    i = space(i);
    while (i < json.size() && json[i] == ',') i = space(i + 1);
    if (i >= json.size() || json[i] == '}') break;
    string key;
    if (!readString(i, key)) break;
    i = space(i);
    if (i >= json.size() || json[i] != ':') break;
    i = space(i + 1);
    if (i >= json.size()) break;
    string value;
    if (json[i] == '"') {
      if (!readString(i, value)) break;
    } else if (json[i] == '[' || json[i] == '{') {
      //  Not a measured value: skip it whole, so the columns after it survive.
      const char open = json[i], close = open == '[' ? ']' : '}';
      int depth = 0;
      for (; i < json.size(); i++) {
        if (json[i] == '"') { string ignored; readString(i, ignored); i--; continue; }
        if (json[i] == open) depth++;
        else if (json[i] == close && --depth == 0) { i++; break; }
      }
      continue;
    } else {
      const size_t from = i;
      while (i < json.size() && json[i] != ',' && json[i] != '}') i++;
      value = json.substr(from, i - from);
      while (!value.empty() && isspace((unsigned char)value.back())) value.pop_back();
      if (value == "null") continue;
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
    if (!(std::fabs(a.centre[k] - b.centre[k]) <= 1e-3) ||
        !(std::fabs(a.size[k] - b.size[k]) <= 1e-3)) return false;
  return true;
}


//  The box of the series is the one most of its members agree on, not the one
//  of whichever member the folder listed first: a single outlier -- or a
//  calculation that has not run, carrying a box of its own -- would otherwise
//  become the standard and mark every real member as the odd one (agy, 12-25).
//  Members that have poses decide it; before any has run, any valid box does.
int sharedBox(const vector<ResidueContacts::Box>& boxes, const vector<char>& scored)
{
  int best = -1, bestVotes = -1;
  for (int pass = 0; pass < 2 && best < 0; pass++)
    for (size_t i = 0; i < boxes.size(); i++) {
      if (!boxes[i].valid || (pass == 0 && !scored[i])) continue;
      int votes = 0;
      for (size_t k = 0; k < boxes.size(); k++)
        if (boxes[k].valid && (pass == 1 || scored[k]) && sameBox(boxes[i], boxes[k])) votes++;
      if (votes > bestVotes) { bestVotes = votes; best = (int)i; }
    }
  return best;
}

}  // namespace


const char *DockSeries::caveat(void)
{
  return "A Vina score ranks the poses of one ligand well and ranks different "
         "ligands against each other poorly: read the table as triage, not as a "
         "binding affinity.";
}


DockSeries::Report DockSeries::compare(const EcceURL& at, double window, double hbDistance,
                                       double hbAngle)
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

  vector<ResidueContacts::Box> boxes;
  vector<char> scored;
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

    boxes.push_back(PoseData::searchBox(ic));

    if (ScanPoint::ensembleIsPoses(task)) row.poses = ScanPoint::ensembleSize(task);
    if (row.poses > 0) {
      row.scored = true;
      row.best = ScanPoint::conformerEnergy(task, 1);
      row.spread = ScanPoint::conformerEnergy(task, row.poses) - row.best;
      //  A pose exactly `window` below the best is inside the window the user
      //  asked for; binary rounding of two decimal numbers must not decide it.
      for (int rank = 1; rank <= row.poses; rank++)
        if (ScanPoint::conformerEnergy(task, rank) <= row.best + window + 1e-9) row.within++;
      //  The contacts of the best pose: what the ligand touches is the part of
      //  the row that carries chemistry, and it is read the way the Poses panel
      //  reads it.
      PoseData pose(task);
      pose.referenceRank(1);
      const ResidueContacts::Result& c =
          pose.contacts(1, hbDistance, hbAngle);
      row.contacts = c.total;
      //  A pose can genuinely touch nothing (one parked clear of the receptor):
      //  that is an answer, not a failure to read one (agy, 12-25).
      row.contactsJudged = pose.poseMatchesInput(1) && c.residueNote.empty();
      row.ligandGuessed = pose.ligandGuessed();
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
    scored.push_back(row.scored ? 1 : 0);
    rep.rows.push_back(row);
  }

  const int which = sharedBox(boxes, scored);
  const ResidueContacts::Box shared =
      which >= 0 ? boxes[which] : ResidueContacts::Box();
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
