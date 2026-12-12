//  The AutoDock Vina search box in the Builder (#455): set from the selected
//  atoms, drawn as a wireframe in the viewer, redrawn when the editor's
//  numbers change.  The box values live in the calculation's run type
//  details (ES.Runtype.Vina.*), which ai.vina turns into the config.
#include "dock/PocketFinder.H"
#include "dock/ResidueContacts.H"
#include "tdat/LigandSelect.H"
#include "viz/TranslateCmd.H"
#include "tdat/DockSetup.H"
#include "tdat/Residue.H"
#include "dock/DockSplit.H"
#include <algorithm>
#include <set>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <array>
#include <sstream>
#include <wx/menu.h>
#include <wx/utils.h>
#include <wx/progdlg.h>
#include <wx/stopwatch.h>
#include <atomic>
#include <thread>
#include "PocketPicker.H"
#include "CameraFit.H"
#include "tdat/Fragment.H"
#include "inv/nodes/SoCamera.H"
#include "inv/nodes/SoPerspectiveCamera.H"
#include "inv/nodes/SoOrthographicCamera.H"

#include "inv/nodes/SoSwitch.H"
#include "inv/nodes/SoSeparator.H"
#include "inv/nodes/SoMaterial.H"
#include "inv/nodes/SoDrawStyle.H"
#include "inv/nodes/SoLightModel.H"
#include "inv/nodes/SoCoordinate3.H"
#include "inv/nodes/SoIndexedLineSet.H"
#include "inv/nodes/SoPointSet.H"
#include "inv/nodes/SoSphere.H"
#include "inv/nodes/SoTranslation.H"
#include "dsm/ICalculation.H"
#include "dsm/TaskJob.H"
#include "dsm/JCode.H"
#include "dsm/EDSIFactory.H"
#include "tdat/GUIValues.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "wxviz/SGViewer.H"
#include "PropertyPanel.H"
#include "EnsemblePropertyPanel.H"
#include "Builder.H"

using std::string;
using std::vector;

namespace {

const char *const AXES[3] = {"X", "Y", "Z"};

string value(GUIValues *g, const string& key, const string& dflt)
{
  GUIValue *v = g ? g->get(key) : 0;
  return v && !v->getValueAsString().empty() ? v->getValueAsString() : dflt;
}

// type is the dialog's own (toggle_input, float_input, text_input): the dialog
// restores a value only for the types it knows, else keeps its default.
void store(GUIValues *g, const string& key, const string& val,
           const string& type, const string& units)
{
  GUIValue *v = g->get(key);
  if (!v) {
    // A value the details dialog has not written yet: exported like its own.
    GUIValue nv;
    nv.m_key = key;
    nv.m_type = type;
    nv.m_units = units;
    nv.m_sensitive = true;
    nv.m_write = true;
    nv.setValue(val);
    g->set(key, new GUIValue(nv));
  } else {
    // The deck is written from the keys the details dialog marked sensitive,
    // and the manual box fields are disabled while BoxAuto is on.  Without
    // this the centre and size are held but never reach ai.vina, which falls
    // back to a 20 A cube at the origin and docks into empty space (#1367).
    v->m_sensitive = true;
    v->m_write = true;
    v->setValue(val);
  }
}

// The structure as DockSplit sees it; ai.vina runs the same split (through
// ecce-docksplit), so the Builder and the deck mean the same ligand.
vector<DockSplitAtom> splitAtoms(SGFragment *frag)
{
  const int n = frag ? frag->numAtoms() : 0;
  vector<DockSplitAtom> atoms(n);
  for (int i = 0; i < n; i++) {
    TAtm *at = frag->atomRef(i);
    DockSplitAtom& a = atoms[i];
    a.element = at->atomicSymbol();
    a.x = at->coordinates()[0]; a.y = at->coordinates()[1]; a.z = at->coordinates()[2];
    if (Residue *r = at->getResidue()) {
      a.resName = r->name();
      a.resNum = std::to_string(at->residueNumber());
      a.chain = string(1, r->chain());
    }
  }
  return atoms;
}

// The one wording of the empty-box warning (#1423), so the menu and the script
// hook say the same thing; "" when the box is on the receptor or unjudged.
string emptyBoxNote(int receptor)
{
  if (receptor < 0 || receptor >= ResidueContacts::kMinReceptorAtoms) return "";
  char b[300];
  snprintf(b, sizeof b, "the search box holds only %d receptor atom%s: it is in "
           "open space, and Vina will dock into nothing. Select the residues "
           "lining the site, or a pocket from Tools > Find Binding Pockets.",
           receptor, receptor == 1 ? "" : "s");
  return b;
}

// As ai.vina's round1 (sprintf "%.1f"), so the drawn and written boxes agree.
double round1(double v)
{
  char b[32];
  snprintf(b, sizeof b, "%.1f", v);
  return atof(b);
}

}  // namespace


TaskJob *Builder::vinaJob() const
{
  TaskJob *job = dynamic_cast<TaskJob*>(p_calculation);
  return job && job->application() && job->application()->name() == "Vina"
             ? job : 0;
}


Builder::VinaBox Builder::vinaBoxFromDetails(const std::map<string, string>& d,
                                             string *error)
{
  auto get = [&](const string& k, const string& dflt) {
    auto it = d.find(k);
    return it == d.end() || it->second.empty() ? dflt : it->second;
  };
  VinaBox box;
  const string a = get("ES.Runtype.Vina.BoxAuto", "1");
  box.automatic = a == "1" || a == "true" || a == "True" || a == "yes";
  box.margin = atof(get("ES.Runtype.Vina.BoxMargin", "5").c_str());
  if (!(box.margin >= 0)) box.margin = 5;
  for (int k = 0; k < 3; k++) {
    box.centre[k] = atof(get(string("ES.Runtype.Vina.BoxCenter") + AXES[k], "0").c_str());
    box.size[k] = atof(get(string("ES.Runtype.Vina.BoxSize") + AXES[k], "20").c_str());
  }
  box.valid = true;
  if (!box.automatic) return box;

  // As ai.vina's SearchBox: the ligand's bounding box plus the margin on
  // each side, at least 16 A.  tests/apps/vina_viewer_test.py compares the
  // two.
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  const int n = frag ? frag->numAtoms() : 0;
  // The split is DockSplit's, as ai.vina's (via ecce-docksplit), so the box
  // follows the same ligand the job script will dock.
  vector<int> lig;
  if (n) {
    DockSplitResult r = DockSplit::split(splitAtoms(frag),
                                         get("ES.Runtype.Docking.LigandAtoms", ""));
    if (r.ok) lig = r.ligand;
    else if (error) *error = r.error;
  }
  double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
  int used = 0;
  for (int i : lig) {
    if (i < 0 || i >= n) continue;
    const double *p = frag->atomRef(i)->coordinates();
    for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); }
    used++;
  }
  if (!used) { box.valid = false; return box; }
  for (int k = 0; k < 3; k++) {
    box.centre[k] = round1((lo[k] + hi[k]) / 2);
    box.size[k] = std::max(16.0, round1(hi[k] - lo[k] + 2 * box.margin));
  }
  return box;
}


void Builder::drawVinaBox(const VinaBox& box)
{
  SGContainer *sg = getSG();
  if (!sg) return;
  SoSwitch *sw = sg->getPropertySwitch("VinaSearchBox");
  sw->removeAllChildren();
  p_vinaBox = box;
  if (!box.valid) {
    sw->whichChild = SO_SWITCH_NONE;
    getViewer().refreshRenderArea();
    return;
  }
  SoSeparator *sep = new SoSeparator;
  SoLightModel *light = new SoLightModel;
  light->model = SoLightModel::BASE_COLOR;
  sep->addChild(light);
  SoMaterial *mat = new SoMaterial;
  mat->diffuseColor.setValue(0.0f, 0.62f, 0.25f);   // green on white and black
  sep->addChild(mat);
  SoDrawStyle *style = new SoDrawStyle;
  style->lineWidth = 2;
  sep->addChild(style);
  SoCoordinate3 *c = new SoCoordinate3;
  for (int i = 0; i < 8; i++)
    c->point.set1Value(i,
        box.centre[0] + ((i & 1) ? 0.5 : -0.5) * box.size[0],
        box.centre[1] + ((i & 2) ? 0.5 : -0.5) * box.size[1],
        box.centre[2] + ((i & 4) ? 0.5 : -0.5) * box.size[2]);
  sep->addChild(c);
  // The twelve edges: corners differing in one bit.
  SoIndexedLineSet *lines = new SoIndexedLineSet;
  int n = 0;
  for (int i = 0; i < 8; i++)
    for (int bit = 1; bit < 8; bit <<= 1)
      if (!(i & bit)) {
        lines->coordIndex.set1Value(n++, i);
        lines->coordIndex.set1Value(n++, i | bit);
        lines->coordIndex.set1Value(n++, -1);
      }
  sep->addChild(lines);
  sw->addChild(sep);
  sw->whichChild = SO_SWITCH_ALL;
  getViewer().refreshRenderArea();
}


//  The box a launched run used, from its stored deck.  The settings can hold
//  unused defaults (automatic box, centre 0 0 0) and the automatic rule is
//  the generator's to apply, so after Launch the deck is the only truth.
//  ligand gets the deck's LIGAND_ATOMS (0-based).
bool Builder::vinaBoxFromDeck(ICalculation *ic, VinaBox& box, vector<int> *ligand)
{
  std::unique_ptr<std::istream> in(ic->getDataFile(JCode::PRIMARY_INPUT));
  if (!in) return false;
  static const char *const keys[6] = {"center_x", "center_y", "center_z",
                                      "size_x", "size_y", "size_z"};
  double v[6];
  int found = 0;
  for (string line; std::getline(*in, line); ) {
    for (int k = 0; k < 6; k++) {
      const size_t n = strlen(keys[k]);
      if (line.compare(0, n, keys[k]) == 0 && line.find('=') != string::npos) {
        v[k] = atof(line.c_str() + line.find('=') + 1);
        found |= 1 << k;
      }
    }
    if (ligand && line.compare(0, 16, "#| LIGAND_ATOMS=") == 0) {
      string spec = line.substr(16);
      for (char& c : spec) if (c == ',') c = ' ';
      std::istringstream ss(spec);
      for (string part; ss >> part; ) {
        int x = 0, y = 0;
        if (sscanf(part.c_str(), "%d-%d", &x, &y) == 2)
          for (int i = x; i <= y; i++) ligand->push_back(i - 1);
        else if (sscanf(part.c_str(), "%d", &x) == 1) ligand->push_back(x - 1);
      }
    }
  }
  if (found != 63) return false;
  box.valid = true;
  for (int k = 0; k < 3; k++) { box.centre[k] = v[k]; box.size[k] = v[k + 3]; }
  return true;
}


void Builder::updateVinaBox()
{
  TaskJob *job = vinaJob();
  ICalculation *ic = dynamic_cast<ICalculation*>(job);
  if (!ic) {
    if (p_vinaBox.valid) drawVinaBox(VinaBox());
    return;
  }
  std::map<string, string> d;
  if (GUIValues *g = ic->guiparams()) {
    for (const auto& kv : *g) d[kv.first] = kv.second->getValueAsString();
    delete g;
  }
  string why;
  VinaBox box = vinaBoxFromDetails(d, &why);
  VinaBox used;
  if (job->getState() > ResourceDescriptor::STATE_READY &&
      vinaBoxFromDeck(ic, used)) {
    used.automatic = box.automatic;
    used.margin = box.margin;
    box = used;
  }
  drawVinaBox(box);
  // Without a box the user needs the reason, or the box just vanishes.
  if (!box.valid && !why.empty()) showMessage(why, true);
}


void Builder::vinaDetailsChanged(const string& url, const std::map<string, string> *live)
{
  if (!vinaJob() || p_calculation->getURL().toString() != url) return;
  if (live) {
    string why;
    VinaBox box = vinaBoxFromDetails(*live, &why);
    drawVinaBox(box);
    if (!box.valid && !why.empty()) showMessage(why, true);
  } else {
    EDSIFactory::changePoolResource(url);
    updateVinaBox();
  }
}


//  Opening a docking calculation highlights its stored ligand, selected through
//  setSelection like the add-structure path (the viewer draws only that).
void Builder::vinaSelectStoredLigand()
{
  ICalculation *ic = dynamic_cast<ICalculation*>(vinaJob());
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  if (!ic || !frag) return;
  string spec;
  if (GUIValues *g = ic->guiparams()) {
    spec = value(g, "ES.Runtype.Docking.LigandAtoms", "");
    delete g;
  }
  vector<int> idx = LigandSelect::atomRangeIndices(spec, frag->numAtoms());
  if (idx.empty()) return;
  // The context is set again whenever the calculation is reopened or its tab
  // comes back, so showing the ligand must never discard a selection the user
  // made themselves: only an empty selection is filled in.
  if (!frag->m_atomHighLight.empty()) return;
  frag->m_atomHighLight.assign(idx.begin(), idx.end());
  setSelection(frag->m_atomHighLight, frag->m_bondHighLight);
  getViewer().refreshRenderArea();
}


//  Atoms [first, numAtoms) were just added to a Vina calculation: move them
//  clear of the receptor, make them the ligand and leave them selected.
//  Clear = just past the receptor's +x face (5 A gap), centred on it in y and
//  z, so the pair stays in one view and the box tool has a ligand outside the
//  pocket to be re-aimed.  Anything but a Vina calculation is left alone.
void Builder::vinaPlaceAddedLigand(int first)
{
  TaskJob *job = vinaJob();
  ICalculation *ic = dynamic_cast<ICalculation*>(job);
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  if (!ic || !frag || first <= 0 || first >= frag->numAtoms()) return;
  const int n = frag->numAtoms();
  double shift[3];
  DockSetup::ligandShift(*frag, first, shift);
  frag->m_atomHighLight.clear();
  for (int i = first; i < n; i++) frag->m_atomHighLight.push_back(i);
  Command *cmd = new TranslateCmd("Translate", getSG());
  cmd->getParameter("apply")->setString("selected");
  cmd->getParameter("x")->setDouble(shift[0]);
  cmd->getParameter("y")->setDouble(shift[1]);
  cmd->getParameter("z")->setDouble(shift[2]);
  execute(cmd);
  // execute() may leave the selection as the command found it; set it again.
  // m_atomHighLight alone draws nothing -- the viewer draws the Open
  // Inventor selection -- so the added ligand is selected through
  // setSelection, as the pocket picker is (#1320).
  frag->m_atomHighLight.clear();
  for (int i = first; i < n; i++) frag->m_atomHighLight.push_back(i);
  setSelection(frag->m_atomHighLight, frag->m_bondHighLight);

  if (!isReadOnly()) {
    GUIValues *g = ic->guiparams();
    if (!g) g = new GUIValues;
    store(g, "ES.Runtype.Docking.LigandAtoms",
          LigandSelect::atomRangeString(vector<int>(frag->m_atomHighLight.begin(),
                                                    frag->m_atomHighLight.end())),
          "text_input", "");
    //  The added ligand is parked past the receptor's face, so the automatic
    //  box around it is not on a binding site -- the same state docking set-up
    //  marks, and the warnings that follow from it were skipped here (#1411).
    if (value(g, "ES.Runtype.Vina.BoxAuto", "1") != "0")
      store(g, "ES.Runtype.Vina.BoxUnplaced", "1", "toggle_input", "");
    ic->guiparams(g);
    delete g;
    if (job->getState() > ResourceDescriptor::STATE_CREATED)
      job->setState(ResourceDescriptor::STATE_CREATED);
    JMSMessage *msg = newMessage();
    msg->addProperty("url", getContext());
    publish("ecce_url_details", *msg);
    delete msg;
  }
  getViewer().viewAll();
  getViewer().refreshRenderArea();
}


// Too large to search, or too small to hold the ligand (#1411): the same rule
// the editor's Verify applies, so the Builder and the deck agree.  The ligand
// is the calculation's own; without one only the volume is judged.
string Builder::vinaBoxSizeNote(const VinaBox& box)
{
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  const int n = frag ? frag->numAtoms() : 0;
  if (!n || !box.valid) return "";
  string ligandAtoms;
  if (ICalculation *ic = dynamic_cast<ICalculation*>(vinaJob()))
    if (GUIValues *g = ic->guiparams()) {
      ligandAtoms = value(g, "ES.Runtype.Docking.LigandAtoms", "");
      delete g;
    }
  DockSplitResult split = DockSplit::split(splitAtoms(frag), ligandAtoms);
  std::vector<double> xyz;
  xyz.reserve(3 * n);
  for (int i = 0; i < n; i++) {
    const double *p = frag->atomRef(i)->coordinates();
    xyz.insert(xyz.end(), p, p + 3);
  }
  ResidueContacts::Box b;
  b.valid = true;
  for (int k = 0; k < 3; k++) { b.centre[k] = box.centre[k]; b.size[k] = box.size[k]; }
  return ResidueContacts::boxSizeNote(b, xyz,
                                      split.ok ? split.ligand : vector<int>());
}


// The box's receptor content, by the shared #1296 rule (ResidueContacts, which
// the Poses panel's RMSD reference uses too; vina.launchpp repeats it in Perl
// at launch).  A box in open space holds none, and Vina docks into nothing.
int Builder::vinaReceptorAtomsInBox(const VinaBox& box, const string& ligandAtoms)
{
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  const int n = frag ? frag->numAtoms() : 0;
  if (!n || !box.valid) return -1;
  DockSplitResult split = DockSplit::split(splitAtoms(frag), ligandAtoms);
  if (!split.ok) return -1;   // no ligand means no receptor: say nothing
  std::vector<double> xyz;
  xyz.reserve(3 * n);
  for (int i = 0; i < n; i++) {
    const double *p = frag->atomRef(i)->coordinates();
    xyz.insert(xyz.end(), p, p + 3);
  }
  ResidueContacts::Box b;
  b.valid = true;
  for (int k = 0; k < 3; k++) { b.centre[k] = box.centre[k]; b.size[k] = box.size[k]; }
  return ResidueContacts::receptorAtomsInBox(b, xyz, split.ligand);
}


// The tail shared by every way of setting the box: the six keys (stored by the
// caller into g), the job back to CREATED, the drawing and the editor message.
// Takes ownership of g.
string Builder::commitVinaBox(TaskJob *job, ICalculation *ic, GUIValues *g,
                              const VinaBox& box, int *receptorInBox)
{
  char buf[32];
  // Before g is handed over and deleted: the ligand list the caller may just
  // have stored is the one this box has to be judged against.
  if (receptorInBox)
    *receptorInBox =
        vinaReceptorAtomsInBox(box, value(g, "ES.Runtype.Docking.LigandAtoms", ""));
  for (int k = 0; k < 3; k++) {
    snprintf(buf, sizeof buf, "%.1f", box.centre[k]);
    store(g, string("ES.Runtype.Vina.BoxCenter") + AXES[k], buf, "float_input", "A");
    snprintf(buf, sizeof buf, "%.1f", box.size[k]);
    store(g, string("ES.Runtype.Vina.BoxSize") + AXES[k], buf, "float_input", "A");
  }
  snprintf(buf, sizeof buf, "%.1f", box.margin);
  store(g, "ES.Runtype.Vina.BoxMargin", buf, "float_input", "A");
  store(g, "ES.Runtype.Vina.BoxAuto", "0", "toggle_input", "");
  store(g, "ES.Runtype.Vina.BoxUnplaced", "0", "toggle_input", "");
  const bool ok = ic->guiparams(g);
  delete g;
  if (!ok) return "the box could not be stored with the calculation";
  // The deck no longer matches: Launch must not reuse it, and an open
  // Calculation Editor reloads the details (CalcEd::detailsMCB).
  if (job->getState() > ResourceDescriptor::STATE_CREATED)
    job->setState(ResourceDescriptor::STATE_CREATED);
  drawVinaBox(box);
  JMSMessage *msg = newMessage();
  msg->addProperty("url", getContext());
  publish("ecce_url_details", *msg);
  delete msg;
  return "";
}


// Binding pockets of the structure shown (#1320), best first.  The receptor is
// what is scored: waters and bound ligands are dropped by the detector.  The
// search runs on a copy in another thread so the window keeps repainting; the
// bar appears only if it takes longer than half a second.  The last result is
// kept while the atom count is unchanged, so the picker, the box and the script
// all talk about the same pockets.
static void dropDuplicatePockets(PocketFinder::Result& res);

string Builder::findPocketsReport(PocketFinder::Result& res, bool fresh)
{
  SGFragment *frag = getSG()->getFragment();
  if (!frag || frag->numAtoms() == 0) return "there is no structure";
  if (p_pocketBusy) return "a pocket search is already running";
  if (fresh || !p_pockets || p_pocketAtoms != frag->numAtoms()) {
    p_pocketBusy = true;
    auto out = std::make_shared<PocketFinder::Result>();
    {
      Fragment copy(*frag);
      std::atomic<bool> done(false);
      std::thread worker([&]() { *out = PocketFinder::findPockets(copy); done = true; });
      wxStopWatch clock;
      std::unique_ptr<wxProgressDialog> bar;
      while (!done) {
        if (!bar && clock.Time() > 500)
          bar.reset(new wxProgressDialog("Binding pockets", "Looking for pockets...",
                                         100, this, wxPD_APP_MODAL | wxPD_ELAPSED_TIME));
        if (bar) { bar->Pulse(); wxMilliSleep(30); }
        else wxMilliSleep(10);
      }
      worker.join();
    }
    p_pocketBusy = false;
    dropDuplicatePockets(*out);
    p_pockets = out;
    p_pocketAtoms = frag->numAtoms();
    p_pocketSel = 0;
  }
  res = *p_pockets;
  if (res.pockets.empty())
    return "no binding pocket was found (is a receptor with a cleft loaded?)";
  return "";
}


// Detected pockets that are one site: a pocket is dropped when it shares most
// of its lining with a better-ranked pocket, or sits on top of one.
static void dropDuplicatePockets(PocketFinder::Result& res)
{
  // The detector returns contiguous clusters, so two pockets NEVER share a
  // grid point: a rule counting shared points can drop nothing.  What makes
  // two clusters one site is that they are lobes of the same cleft, which
  // shows in their lining -- the same residues wall both -- or in their
  // being a couple of grid steps apart.
  auto liningKey = [](const PocketFinder::LiningResidue& r) {
    return r.chain + std::to_string(r.number) + r.name;
  };
  std::vector<std::set<string>> kept;
  std::vector<std::array<double,3>> centres;
  std::vector<PocketFinder::Pocket> out;
  for (PocketFinder::Pocket& pk : res.pockets) {
    std::set<string> mine;
    for (const auto& r : pk.lining) mine.insert(liningKey(r));
    bool dup = false;
    for (size_t i = 0; i < kept.size() && !dup; i++) {
      size_t common = 0;
      for (const auto& k : mine) common += kept[i].count(k);
      const size_t smaller = std::min(mine.size(), kept[i].size());
      double d2 = 0;
      for (int k = 0; k < 3; k++) {
        const double dx = pk.centre[k] - centres[i][k];
        d2 += dx * dx;
      }
      // Either most of the smaller pocket's walls are the other's walls, or
      // the two sit on top of each other.
      if ((smaller && common * 10 >= smaller * 6) || d2 < 25.0) dup = true;
    }
    if (dup) continue;
    kept.push_back(mine);
    centres.push_back(pk.centre);
    out.push_back(std::move(pk));
  }
  res.pockets.swap(out);
}


static bool isAminoAcid(const string& n)
{
  static const std::set<string> aa = {"ALA","ARG","ASN","ASP","CYS","GLN","GLU","GLY","HIS",
    "ILE","LEU","LYS","MET","PHE","PRO","SER","THR","TRP","TYR","VAL","HID","HIE","HIP",
    "CYX","ASH","GLH","LYN","MSE","SEC","PYL"};
  return aa.count(n) > 0;
}

// "TYR72, ASP81, HIS447 +6": the first three amino acids in sequence order
// (ions and other hetero groups only when no amino acids are left), then a count.
static string liningSummary(const PocketFinder::Pocket& pk)
{
  std::vector<const PocketFinder::LiningResidue*> order;
  for (const auto& l : pk.lining) if (isAminoAcid(l.name)) order.push_back(&l);
  for (const auto& l : pk.lining) if (!isAminoAcid(l.name)) order.push_back(&l);
  string s;
  const size_t shown = std::min<size_t>(3, order.size());
  // The chain matters: in a dimer the same site appears once per monomer, and
  // without it the two read as one site listed twice (1IEP: TRP235 of chain A
  // and of chain B).  Only shown when the structure has more than one chain.
  std::set<char> chains;
  for (const auto& l : pk.lining) chains.insert(l.chain);
  const bool manyChains = chains.size() > 1 ||
      (!pk.lining.empty() && pk.lining[0].chain != ' ');
  for (size_t i = 0; i < shown; i++) {
    if (i) s += ", ";
    s += order[i]->name + std::to_string(order[i]->number);
    if (manyChains && order[i]->chain != ' ') s += string(1, order[i]->chain);
  }
  if (order.size() > shown) s += " +" + std::to_string(order.size() - shown);
  return s;
}


void Builder::fillPocketPicker()
{
  if (!p_pocketPicker || !p_pockets) return;
  std::vector<PocketPicker::Row> rows;
  const int n = std::min<int>(p_pocketShown, (int)p_pockets->pockets.size());
  for (int i = 0; i < n; i++) {
    const PocketFinder::Pocket& pk = p_pockets->pockets[i];
    rows.push_back({pk.volume, pk.meanEnclosure, liningSummary(pk)});
  }
  char b[160];
  snprintf(b, sizeof b, "%d of %d pockets found, in the detector's order. The order is a "
           "guide, not a verdict: look at each.", n, (int)p_pockets->pockets.size());
  p_pocketPicker->setRows(rows, b);
  const bool vina = vinaJob() != 0;
  p_pocketPicker->setCanUse(vina, "Only a Vina calculation has a search box");
}


string Builder::showPocketPicker(int top)
{
  PocketFinder::Result res;
  const string why = findPocketsReport(res, true);
  if (!why.empty()) return why;
  p_pocketShown = std::max(1, std::min(top, 10));
  if (!p_pocketPicker) {
    p_pocketPicker = new PocketPicker(this, [this](int n) { selectPocket(n); },
                                      [this]() {
      string w = usePocketForBox();
      if (!w.empty()) showMessage("Docking box: " + w + ".", true);
      else if (p_pocketPicker) p_pocketPicker->setStatus("Search box placed around the selected pocket. "
                                "Save the calculation in the editor to write it into the input.");
    });
    PocketPicker *dlg = p_pocketPicker;
    dlg->Bind(wxEVT_SHOW, [this](wxShowEvent& e) {
      if (!e.IsShown()) drawPocketMarker(0);   // closed: the marker goes too
      e.Skip();
    });
    dlg->Bind(wxEVT_DESTROY, [this, dlg](wxWindowDestroyEvent& e) {
      if (e.GetEventObject() == dlg) p_pocketPicker = 0;
      e.Skip();
    });
  }
  fillPocketPicker();
  if (!p_pocketPicker->IsShown()) {
    // At the window's lower right, over the property panes, not the viewer.
    const wxRect r = GetScreenRect();
    const wxSize d = p_pocketPicker->GetSize();
    p_pocketPicker->Move(r.GetRight() - d.x - 8, r.GetBottom() - d.y - 40);
  }
  p_pocketPicker->Show();
  p_pocketPicker->Raise();
  // Row 1 is shown, not applied: the box moves only on the button.
  return selectPocket(1);
}


string Builder::selectPocket(int n)
{
  if (!p_pockets || p_pocketAtoms != getSG()->getFragment()->numAtoms())
    return "no pocket search has been run; use Tools > Find Binding Pockets";
  if (n < 1 || n > (int)p_pockets->pockets.size())
    return "there is no pocket " + std::to_string(n);
  SGFragment *frag = getSG()->getFragment();
  const PocketFinder::Pocket& pk = p_pockets->pockets[n - 1];
  frag->m_atomHighLight.clear();
  for (int a = 0; a < frag->numAtoms(); a++) {
    const Residue *r = frag->atomRef(a)->getResidue();
    if (!r) continue;
    string rn = r->name();  // the reader pads names to 4; the detector trims them
    while (!rn.empty() && rn.back() == ' ') rn.pop_back();
    for (const PocketFinder::LiningResidue& l : pk.lining)
      if (l.facing && l.number == r->number() && l.chain == r->chain() && l.name == rn) {
        frag->m_atomHighLight.push_back(a);
        break;
      }
  }
  p_pocketSel = n;
  // The vector alone draws nothing; the viewer's selection is what shows.
  setSelection(frag->m_atomHighLight, frag->m_bondHighLight);
  drawPocketMarker(n);
  if (p_surfOn && p_surfColor == "pocket") drawReceptorSurface();
  if (p_pocketPicker) {
    p_pocketPicker->select(n);
    p_pocketPicker->setCanUse(vinaJob() != 0, "Only a Vina calculation has a search box");
  }
  fitPocketView(n);
  getViewer().refreshRenderArea();
  return "";
}


// The pocket with 10 A of its surroundings on every side (at least 28 A
// across), so it is seen in place on the protein and not filling the view;
// the orientation is the user's.
void Builder::fitPocketView(int n)
{
  if (!p_pockets) return;
  const PocketFinder::Pocket& pk = p_pockets->pockets[n - 1];
  float mid[3], half = 14.0f;
  for (int k = 0; k < 3; k++) {
    mid[k] = (float)((pk.lo[k] + pk.hi[k]) / 2);
    half = std::max(half, (float)(pk.hi[k] - pk.lo[k]) / 2 + 10.0f);
  }
  SbBox3f bbox;
  bbox.extendBy(SbVec3f(mid[0] - half, mid[1] - half, mid[2] - half));
  bbox.extendBy(SbVec3f(mid[0] + half, mid[1] + half, mid[2] + half));
  fitCameraToBox(getViewer(), bbox);
}


// The selected pocket as a cloud of its own grid points (so its shape shows)
// inside a see-through sphere of the pocket's volume (so it shows from afar).
// Magenta, which no atom colour is.
void Builder::drawPocketMarker(int n)
{
  SGContainer *sg = getSG();
  if (!sg) return;
  SoSwitch *sw = sg->getPropertySwitch("PocketMarker");
  sw->removeAllChildren();
  if (n < 1 || !p_pockets || n > (int)p_pockets->pockets.size()) {
    sw->whichChild = SO_SWITCH_NONE;
    getViewer().refreshRenderArea();
    return;
  }
  const PocketFinder::Pocket& pk = p_pockets->pockets[n - 1];
  SoSeparator *sep = new SoSeparator;
  SoLightModel *light = new SoLightModel;
  light->model = SoLightModel::BASE_COLOR;
  sep->addChild(light);
  SoMaterial *dots = new SoMaterial;
  dots->diffuseColor.setValue(1.0f, 0.0f, 0.8f);
  sep->addChild(dots);
  SoDrawStyle *style = new SoDrawStyle;
  style->pointSize = 5;
  sep->addChild(style);
  SoCoordinate3 *c = new SoCoordinate3;
  for (size_t i = 0; i < pk.pointCoords.size(); i++)
    c->point.set1Value((int)i, (float)pk.pointCoords[i][0], (float)pk.pointCoords[i][1],
                       (float)pk.pointCoords[i][2]);
  sep->addChild(c);
  SoPointSet *pts = new SoPointSet;
  pts->numPoints = (int)pk.pointCoords.size();
  sep->addChild(pts);
  SoMaterial *glass = new SoMaterial;
  glass->diffuseColor.setValue(1.0f, 0.0f, 0.8f);
  glass->transparency = 0.75f;
  sep->addChild(glass);
  SoTranslation *at = new SoTranslation;
  at->translation.setValue((float)pk.anchor[0], (float)pk.anchor[1], (float)pk.anchor[2]);
  sep->addChild(at);
  SoSphere *ball = new SoSphere;
  ball->radius = (float)std::cbrt(3.0 * pk.volume / (4.0 * M_PI));
  sep->addChild(ball);
  sw->addChild(sep);
  sw->whichChild = SO_SWITCH_ALL;
  getViewer().refreshRenderArea();
}


string Builder::usePocketForBox()
{
  if (p_pocketSel < 1) return "select a pocket first";
  return vinaBoxFromPocket(p_pocketSel, -1);
}


string Builder::vinaBoxFromPocket(int n, double margin, string *what,
                                  int *receptorInBox)
{
  TaskJob *job = vinaJob();
  ICalculation *ic = dynamic_cast<ICalculation*>(job);
  if (!ic) return "the structure open is not a Vina calculation";
  if (isReadOnly()) return "the calculation can no longer be edited";
  PocketFinder::Result res;
  string why = findPocketsReport(res);
  if (!why.empty()) return why;
  if (n < 1 || n > (int)res.pockets.size()) {
    char b[80];
    snprintf(b, sizeof b, "there is no pocket %d, %d found", n, (int)res.pockets.size());
    return b;
  }
  const PocketFinder::Pocket& pk = res.pockets[n - 1];
  GUIValues *g = ic->guiparams();
  if (!g) g = new GUIValues;
  if (margin < 0) margin = atof(value(g, "ES.Runtype.Vina.BoxMargin", "5").c_str());
  if (!(margin >= 0)) margin = 5;
  VinaBox box;
  box.valid = true;
  box.automatic = false;
  box.margin = margin;
  for (int k = 0; k < 3; k++) {
    box.centre[k] = round1((pk.lo[k] + pk.hi[k]) / 2);
    box.size[k] = std::max(1.0, round1(pk.hi[k] - pk.lo[k] + 2 * margin));
  }
  if (what) {
    char b[160];
    snprintf(b, sizeof b, "pocket %d of %d (volume %.0f A^3, %d lining residues)",
             n, (int)res.pockets.size(), pk.volume, (int)pk.lining.size());
    *what = b;
  }
  return commitVinaBox(job, ic, g, box, receptorInBox);
}


string Builder::vinaBoxFromSelection(double margin, int *receptorInBox)
{
  TaskJob *job = vinaJob();
  ICalculation *ic = dynamic_cast<ICalculation*>(job);
  if (!ic) return "the structure open is not a Vina calculation";
  if (isReadOnly()) return "the calculation can no longer be edited";
  SGFragment *frag = getSG()->getFragment();
  if (!frag || frag->m_atomHighLight.empty())
    return "select the atoms (the ligand or the binding-site residues) first";
  GUIValues *g = ic->guiparams();
  if (!g) g = new GUIValues;
  if (margin < 0) margin = atof(value(g, "ES.Runtype.Vina.BoxMargin", "5").c_str());
  if (!(margin >= 0)) margin = 5;
  double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
  for (int a : frag->m_atomHighLight) {
    if (a < 0 || a >= frag->numAtoms()) continue;
    const double *p = frag->atomRef(a)->coordinates();
    for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); }
  }
  VinaBox box;
  box.valid = true;
  box.automatic = false;
  box.margin = margin;
  for (int k = 0; k < 3; k++) {
    box.centre[k] = round1((lo[k] + hi[k]) / 2);
    box.size[k] = std::max(1.0, round1(hi[k] - lo[k] + 2 * margin));
  }
  // A selection that is exactly one ligand residue (not polymer, water or an
  // ion) is also the ligand to dock: fill Ligand atoms with it.  A box around
  // binding-site residues leaves the field as it was.
  {
    const Residue *only = 0;
    bool one = true;
    for (int a : frag->m_atomHighLight) {
      const Residue *r = (a >= 0 && a < frag->numAtoms()) ? frag->atomRef(a)->getResidue() : 0;
      if (!r || (only && r != only)) { one = false; break; }
      only = r;
    }
    if (one && only && SGFragment::residueClass(only->name()) == SGFragment::RES_OTHER) {
      vector<int> idx(frag->m_atomHighLight.begin(), frag->m_atomHighLight.end());
      string ranges = LigandSelect::atomRangeString(idx);
      store(g, "ES.Runtype.Docking.LigandAtoms", ranges, "text_input", "");
    }
  }
  return commitVinaBox(job, ic, g, box, receptorInBox);
}


void Builder::OnVinaBoxFromSelection(wxCommandEvent&)
{
  int receptor = -1;
  const string why = vinaBoxFromSelection(-1, &receptor);
  if (!why.empty()) {
    showMessage("Docking box: " + why + ".", true);
  } else {
    char buf[200];
    snprintf(buf, sizeof buf, "Docking box set: centre %.1f %.1f %.1f, size "
             "%.1f x %.1f x %.1f A. Save the calculation in the editor to "
             "write it into the input.", p_vinaBox.centre[0],
             p_vinaBox.centre[1], p_vinaBox.centre[2], p_vinaBox.size[0],
             p_vinaBox.size[1], p_vinaBox.size[2]);
    //  The box stays where it was asked for -- warn, never block.
    string note = emptyBoxNote(receptor);
    if (note.empty()) note = vinaBoxSizeNote(p_vinaBox);
    showMessage(note.empty() ? string(buf) : string(buf) + " But " + note,
                !note.empty());
  }
}


void Builder::OnFindPockets(wxCommandEvent&)
{
  const string why = showPocketPicker();
  if (!why.empty()) showMessage("Binding pockets: " + why + ".", true);
}


//  ECCE_BUILDER_SCRIPT commands for the box and the Poses panel:
//    selectatoms <1-5,9>   select these atoms (numbered from 1)
//    vinabox [margin]      Tools > Docking Box Around Selection
//    vinabox pocket=N [margin]  the box around pocket N (1 = best) of findpockets
//    findpockets           one line per binding pocket, best first
//    pockets [top]         open the picker (Tools > Find Binding Pockets); #1 shown
//    pockets list|select N|use|info   the picker's rows, a row click, its button
//    vinaboxinfo           the box drawn: "drawn=0|1 centre x y z size x y z
//                          receptor=<n>" (non-ligand atoms in it, -1 unknown)
//    poses select <rank>   show a pose, as a click on its row
//    poses rmsdinfo        reference=yes|no why=<reason> heavy=<n> pose1=<value>
//    poses contacts <rank> labelled=<k> of <m> contacting, hbonds, residues
//    poses info            rows, the energy label, population, pocket, thumbnails
//    poses status          members=<n> reason=<why the panel is empty, or nothing>
//    poses newcalc <rank>  what New Calculation from Selected would make, not creating it
//    poses png <file>      the panel's Export .png
//    poses pocket on|off   the Pocket view box
string Builder::vinaScriptCommand(const vector<string>& w)
{
  SGFragment *frag = getSG()->getFragment();
  char buf[256];
  string placed;   // the warning a vinabox placement produced, if any
  if (w[0] == "selectatoms" && w.size() == 2) {
    frag->m_atomHighLight.clear();
    string spec = w[1];
    for (char& c : spec) if (c == ',') c = ' ';
    std::istringstream in(spec);
    for (string part; in >> part; ) {
      int a = 0, b = 0;
      if (sscanf(part.c_str(), "%d-%d", &a, &b) != 2) {
        if (sscanf(part.c_str(), "%d", &a) != 1) return "FAIL: bad atom list";
        b = a;
      }
      for (int i = a; i <= b; i++)
        if (i >= 1 && i <= frag->numAtoms()) frag->m_atomHighLight.push_back(i - 1);
    }
    publishSelection();
    getViewer().refreshRenderArea();
    snprintf(buf, sizeof buf, "selected %d", (int)frag->m_atomHighLight.size());
    return buf;
  }
  if (w[0] == "vinaligandinfo") {
    //  The stored Ligand atoms, the selection, and the ligand's box against
    //  the rest of the structure's.
    string stored;
    if (ICalculation *ic = dynamic_cast<ICalculation*>(vinaJob()))
      if (GUIValues *g = ic->guiparams()) {
        stored = value(g, "ES.Runtype.Docking.LigandAtoms", "");
        delete g;
      }
    vector<int> sel(frag->m_atomHighLight.begin(), frag->m_atomHighLight.end());
    std::sort(sel.begin(), sel.end());
    std::set<int> in(sel.begin(), sel.end());
    double rlo[3] = {1e30, 1e30, 1e30}, rhi[3] = {-1e30, -1e30, -1e30};
    double llo[3] = {1e30, 1e30, 1e30}, lhi[3] = {-1e30, -1e30, -1e30};
    for (int i = 0; i < frag->numAtoms(); i++) {
      const double *p = frag->atomRef(i)->coordinates();
      double *lo = in.count(i) ? llo : rlo, *hi = in.count(i) ? lhi : rhi;
      for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); }
    }
    snprintf(buf, sizeof buf, "ligandatoms=%s selected=%s natoms=%d "
             "receptor %.1f %.1f %.1f %.1f %.1f %.1f ligand %.1f %.1f %.1f %.1f %.1f %.1f",
             stored.empty() ? "-" : stored.c_str(),
             sel.empty() ? "-" : LigandSelect::atomRangeString(sel).c_str(),
             (int)frag->numAtoms(), rlo[0], rlo[1], rlo[2], rhi[0], rhi[1], rhi[2],
             llo[0], llo[1], llo[2], lhi[0], lhi[1], lhi[2]);
    return buf;
  }
  if (w[0] == "vinabox") {
    // Words after the command: pocket=N and/or a margin; "pocket=" is taken
    // out first so the positional margin keeps its meaning.
    int pocket = 0;
    double margin = -1;
    for (size_t i = 1; i < w.size(); i++) {
      if (w[i].compare(0, 7, "pocket=") == 0) {
        pocket = atoi(w[i].c_str() + 7);
        if (pocket < 1) return "FAIL: pocket=N needs N from 1";
      } else {
        margin = atof(w[i].c_str());
      }
    }
    int receptor = -1;
    const string why = pocket ? vinaBoxFromPocket(pocket, margin, 0, &receptor)
                              : vinaBoxFromSelection(margin, &receptor);
    if (!why.empty()) return "FAIL: " + why;
    //  What the menu puts in the message bar, so a script sees it too.
    placed = emptyBoxNote(receptor);
    if (placed.empty()) placed = vinaBoxSizeNote(p_vinaBox);
  }
  if (w[0] == "pockets") return pocketScriptCommand(w);
  if (w[0] == "findpockets") {
    PocketFinder::Result res;
    const string why = findPocketsReport(res);
    if (!why.empty()) return "FAIL: " + why;
    string out = "pockets=" + std::to_string(res.pockets.size());
    int rank = 0;
    for (const PocketFinder::Pocket& pk : res.pockets) {
      snprintf(buf, sizeof buf, " ; #%d score %.1f volume %.0f centre %.1f %.1f %.1f "
               "extent %.1f x %.1f x %.1f lining %d", ++rank, pk.score, pk.volume,
               pk.centre[0], pk.centre[1], pk.centre[2], pk.hi[0] - pk.lo[0],
               pk.hi[1] - pk.lo[1], pk.hi[2] - pk.lo[2], (int)pk.lining.size());
      out += buf;
    }
    return out;
  }
  if (w[0] == "vinabox" || w[0] == "vinaboxinfo") {
    snprintf(buf, sizeof buf, "drawn=%d auto=%d centre %.1f %.1f %.1f size %.1f %.1f %.1f",
             (int)p_vinaBox.valid, (int)p_vinaBox.automatic, p_vinaBox.centre[0],
             p_vinaBox.centre[1], p_vinaBox.centre[2], p_vinaBox.size[0],
             p_vinaBox.size[1], p_vinaBox.size[2]);
    string out = buf;
    // Non-ligand atoms in the drawn box (#1423): near zero means the box is in
    // open space, where Vina docks into nothing.  -1: no split, so no judgement.
    string ligandAtoms;
    if (ICalculation *ic = dynamic_cast<ICalculation*>(vinaJob()))
      if (GUIValues *g = ic->guiparams()) {
        ligandAtoms = value(g, "ES.Runtype.Docking.LigandAtoms", "");
        delete g;
      }
    snprintf(buf, sizeof buf, " receptor=%d",
             vinaReceptorAtomsInBox(p_vinaBox, ligandAtoms));
    out += buf;
    if (!placed.empty()) out += " warning: " + placed;
    // The ligand atoms (the deck's list) of the structure shown against the
    // drawn box: all of them inside means the box is in the shown frame.
    VinaBox deck;
    vector<int> lig;
    if (ICalculation *ic = dynamic_cast<ICalculation*>(vinaJob()))
      if (vinaBoxFromDeck(ic, deck, &lig) && p_vinaBox.valid && !lig.empty()) {
        int inside = 0, total = 0;
        for (int i : lig) {
          if (i < 0 || i >= frag->numAtoms()) continue;
          const double *p = frag->atomRef(i)->coordinates();
          bool in = true;
          for (int k = 0; k < 3; k++)
            if (fabs(p[k] - p_vinaBox.centre[k]) > 0.5 * p_vinaBox.size[k]) in = false;
          total++;
          inside += in;
        }
        snprintf(buf, sizeof buf, " ligand_inside=%d/%d", inside, total);
        out += buf;
      }
    return out;
  }
  if (w[0] == "poses" && w.size() >= 2) {
    EnsemblePropertyPanel *en = 0;
    for (PropertyPanel *p : PropertyPanel::getPanels(getContext(), "", this))
      if ((en = dynamic_cast<EnsemblePropertyPanel*>(p))) break;
    if (!en) return "FAIL: no ensemble panel";
    if (w[1] == "select" && w.size() == 3) {
      return en->selectRanks(vector<int>(1, atoi(w[2].c_str()))) ? "ok" : "FAIL: no such pose";
    }
    if (w[1] == "pocket" && w.size() == 3) {
      en->setPocketView(w[2] == "on");
      return en->pocketInfo();
    }
    if (w[1] == "png" && w.size() == 3)
      return en->exportPng(w[2]) ? "ok" : "FAIL: render or write failed";
    if (w[1] == "note") return en->poseNote();
    if (w[1] == "refnote") return en->refNoteText();
    if (w[1] == "refnotetips") return en->refNoteTips();
    if (w[1] == "status") return en->statusInfo();
    if (w[1] == "rmsdinfo") return en->rmsdInfo();
    if (w[1] == "contacts" && w.size() == 3) return en->contactInfo(atoi(w[2].c_str()));
    if (w[1] == "contactcells") return en->contactCellInfo();
    if (w[1] == "ligand") return en->ligandInfo();
    if (w[1] == "newcalc" && w.size() == 3) return en->newCalcPlan(atoi(w[2].c_str()));
    if (w[1] == "thumb" && w.size() == 4)
      return en->exportThumbnail(atoi(w[2].c_str()), w[3]) ? "ok" : "FAIL";
    if (w[1] == "info") {
      string out = "kind=" + en->kind() + " population=" +
                   (en->hasPopulation() ? "1" : "0") + " label=" +
                   en->energyLabel() + " thumbs=" +
                   std::to_string(en->thumbnailRanks().size()) + " rowheight=" +
                   std::to_string(en->tableRowHeight()) + " " +
                   en->pocketInfo();
      for (const string& r : en->tableRows()) out += " ; " + r;
      return out;
    }
  }
  return "FAIL: bad vina command";
}


string Builder::pocketScriptCommand(const vector<string>& w)
{
  char buf[256];
  const string sub = w.size() > 1 ? w[1] : "";
  if (w.size() == 1 || (w.size() == 2 && isdigit((unsigned char)sub[0]))) {
    const string why = showPocketPicker(w.size() == 2 ? atoi(sub.c_str()) : 5);
    if (!why.empty()) return "FAIL: " + why;
  } else if (sub == "select" && w.size() == 3) {
    const string why = selectPocket(atoi(w[2].c_str()));
    if (!why.empty()) return "FAIL: " + why;
  } else if (sub == "use") {
    if (!p_pocketPicker) return "FAIL: the pocket picker is not open";
    if (!p_pocketPicker->canUse()) return "FAIL: only a Vina calculation has a search box";
    const string why = usePocketForBox();
    if (!why.empty()) return "FAIL: " + why;
  } else if (sub != "list" && sub != "info") {
    return "FAIL: pockets [top] | list | select N | use | info";
  }
  if (!p_pockets || !p_pocketPicker) return "FAIL: the pocket picker is not open";
  // One line per listed row, then the selection, the highlight and the button.
  const int n = p_pocketPicker->rows();
  string out = "rows=" + std::to_string(n) + " selected=" + std::to_string(p_pocketSel);
  for (int i = 0; i < n; i++) {
    const PocketFinder::Pocket& pk = p_pockets->pockets[i];
    snprintf(buf, sizeof buf, " ; #%d volume %.0f enclosure %.2f centre %.1f %.1f %.1f lining %s",
             i + 1, pk.volume, pk.meanEnclosure, (pk.lo[0] + pk.hi[0]) / 2,
             (pk.lo[1] + pk.hi[1]) / 2, (pk.lo[2] + pk.hi[2]) / 2, liningSummary(pk).c_str());
    out += buf;
  }
  out += " ; highlighted=" + std::to_string(getSG()->getFragment()->m_atomHighLight.size()) +
         " use=" + (p_pocketPicker->canUse() ? "1" : "0");
  return out;
}
