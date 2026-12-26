#include <algorithm>
#include "dock/ResidueContacts.H"
#include "wxgui/ExportFileDialog.H"
#include "wxgui/EnergyUnitPref.H"
#include "tdat/Fragment.H"
#include "tdat/Residue.H"
#include "tdat/TAtm.H"
#include "viz/HydrogenBondsCmd.H"
#include "tdat/PropVecString.H"
#include <functional>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#include <wx/button.h>
#include <wx/choicdlg.h>
#include <wx/listctrl.h>
#include <wx/link.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/toolbar.h>
#include <wx/wrapsizer.h>
#include <wx/dcmemory.h>
#include <wx/imaglist.h>
#include <wx/stattext.h>
#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <wx/textctrl.h>
#include <wx/utils.h>
#include <unistd.h>
#include "util/Ecce.H"
#include "util/Spawn.H"
#include "util/Filesystem.H"
#include "util/MiniJson.H"
#include "util/SFile.H"
#include "wxgui/ewxConfig.H"
#include <set>
#include <sstream>

#include "inv/SoOffscreenRenderer.H"
#include "inv/nodes/SoOrthographicCamera.H"
#include "inv/nodes/SoSeparator.H"
#include "inv/nodes/SoMaterial.H"
#include "inv/nodes/SoTranslation.H"
#include "inv/nodes/SoSphere.H"
#include "inv/nodes/SoCoordinate3.H"
#include "inv/nodes/SoLineSet.H"
#include "inv/nodes/SoDrawStyle.H"
#include "inv/nodes/SoComplexity.H"
#include "inv/nodes/SoLightModel.H"
#include "inv/nodes/SoDirectionalLight.H"
#include "inv/nodes/SoPerspectiveCamera.H"
#include "inv/nodes/SoSwitch.H"
#include "inv/nodes/SoCamera.H"
#include "inv/actions/SoGetBoundingBoxAction.H"
#include "wxviz/SGViewer.H"
#include "CameraFit.H"
#include "viz/SGContainer.H"
#include "tdat/AtomMap.H"
#include "tdat/TBond.H"
#include "tdat/TPerTab.H"
#include "dock/DockSplit.H"
#include "tdat/PropTSVecTable.H"
#include "wxgui/PlotStyle.H"
#include "wxviz/WxVizToolFW.H"

#include "dsm/EDSIFactory.H"
#include "dsm/ICalculation.H"
#include "dsm/ChemistryTask.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/CodeChoice.H"
#include "dsm/ResourceType.H"
#include "dsm/Session.H"
#include "tdat/Fragment.H"
#include "tdat/TRunType.H"
#include "tdat/GUIValues.H"
#include "tdat/DisplayDescriptor.H"
#include "tdat/DisplayStyle.H"
#include "dsm/TaskJob.H"
#include "dsm/JCode.H"
#include "viz/CSStyleCmd.H"
#include "viz/DisplayAtomsCmd.H"
#include "viz/SGFragment.H"
#include "WorkflowSteps.H"
#include "dsm/IPropCalculation.H"
#include "dsm/PropertyTask.H"
#include "dsm/ScanPoint.H"
#include "wxgui/ewxStaticText.H"

#include "EnsemblePropertyPanel.H"
#include "PropertyPanel.H"
#include "PropertyPanelFactory.H"
#include "XYPlotCanvas.H"
#include "util/EcceURL.H"
#include "inv/ChemKit/ChemDisplay.H"

wxFORCE_LINK_THIS_MODULE(EnsemblePropertyPanel)

IMPLEMENT_DYNAMIC_CLASS(EnsemblePropertyPanel, GeomTracePropertyPanel)

BEGIN_EVENT_TABLE(EnsemblePropertyPanel, GeomTracePropertyPanel)
END_EVENT_TABLE()

namespace {

const double kcalPerMolK = 0.0019872041;
const double kelvin = 298.15;

// ECCE_PANEL_TIMING=1 prints how long each part of opening the panel takes.
// Every part scales with the system, and only a protein-sized case shows
// which one dominates; a small fixture hid it (#966).
bool panelTiming()
{
  static const bool on = getenv("ECCE_PANEL_TIMING") != 0;
  return on;
}

class Timed
{
  public:
    Timed(const char *what, long detail = -1)
      : p_what(what), p_detail(detail),
        p_start(std::chrono::steady_clock::now()) {}
    ~Timed()
    {
      if (!panelTiming()) return;
      const double ms = std::chrono::duration<double, std::milli>(
          std::chrono::steady_clock::now() - p_start).count();
      if (p_detail >= 0)
        fprintf(stderr, "[panel-timing] %s(%ld) %.1f ms\n", p_what, p_detail, ms);
      else
        fprintf(stderr, "[panel-timing] %s %.1f ms\n", p_what, ms);
      fflush(stderr);
    }
  private:
    const char *p_what;
    long p_detail;
    std::chrono::steady_clock::time_point p_start;
};

// The noun of one member, for the plot's x axis.
std::string noun(const std::string& kind)
{
  if (kind == "Protonation Sites") return "Protonation site";
  if (kind == "Tautomers") return "Tautomer";
  if (kind == "Clusters") return "Cluster";
  if (kind == "Poses") return "Pose";
  if (kind == "Sites") return "Site";
  return "Conformer";
}

// Short tag of the member in a calculation name: crest_conf3, crest_site2.
std::string tag(const std::string& kind)
{
  if (kind == "Protonation Sites") return "site";
  if (kind == "Tautomers") return "taut";
  if (kind == "Clusters") return "cluster";
  if (kind == "Poses") return "pose";
  if (kind == "Sites") return "site";
  return "conf";
}

}  // namespace


EnsemblePropertyPanel::EnsemblePropertyPanel()
  : GeomTracePropertyPanel(), p_hasPatterns(false), p_inSelect(false),
    p_selRank(0), p_sortCol(0), p_sortUp(true), p_table(NULL), p_export(NULL), p_newCalcs(NULL)
{
}


EnsemblePropertyPanel::EnsemblePropertyPanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
  : GeomTracePropertyPanel(), p_hasPatterns(false), p_inSelect(false),
    p_selRank(0), p_sortCol(0), p_sortUp(true), p_table(NULL), p_export(NULL), p_newCalcs(NULL)
{
  Create(calculation, parent, id, pos, size, style, name);
}


EnsemblePropertyPanel::~EnsemblePropertyPanel()
{
  p_thumbTimer.Stop();
  p_selectTimer.Stop();
  if (p_overlay) clearOverlay();
  if (!p_pickScratch.empty()) {
    std::error_code ec;
    ecce::fs::remove_all(p_pickScratch, ec);
  }
}


// Run type first; an ensemble from a run type not listed is Poses if it is
// scored (POSESCORE), else Conformers.
std::string EnsemblePropertyPanel::kindFor(const std::string& rt, bool scored)
{
  if (rt == "Protonation Sites") return "Protonation Sites";
  if (rt == "Tautomers") return "Tautomers";
  if (rt == "Solvation Shell") return "Clusters";
  if (rt == "Docking (aISS)" || rt == "Docking (Vina)") return "Poses";
  if (rt == "Conformer Search" || rt == "Conformer search (simple)" ||
      rt == "Conformer Search (GOAT)")
    return "Conformers";
  return scored ? "Poses" : "Conformers";
}


std::string EnsemblePropertyPanel::kindOf(IPropCalculation *calc)
{
  if (ScanPoint::ensembleIsSites(dynamic_cast<PropertyTask*>(calc))) return "Sites";
  ICalculation *c = dynamic_cast<ICalculation*>(calc);
  return kindFor(c ? c->runtype().name() : std::string(),
                 ScanPoint::ensembleIsPoses(dynamic_cast<PropertyTask*>(calc)));
}


// Only run types kindFor() names outright are meant to produce an ensemble;
// any other run type gets its panel from the parsed data alone.
bool EnsemblePropertyPanel::producesEnsemble(IPropCalculation *calc)
{
  ICalculation *c = dynamic_cast<ICalculation*>(calc);
  if (!c) return false;
  const std::string rt = c->runtype().name();
  return rt == "Protonation Sites" || rt == "Tautomers" ||
         rt == "Solvation Shell" || rt == "Docking (aISS)" ||
         rt == "Docking (Vina)" || rt == "Conformer Search" ||
         rt == "Conformer search (simple)" ||
         rt == "Conformer Search (GOAT)";
}


// Why the panel has no members, from the task's state; "" when it has some.
std::string EnsemblePropertyPanel::emptyReason() const
{
  if (!p_members.empty()) return "";
  std::string noun = kind();
  std::transform(noun.begin(), noun.end(), noun.begin(),
                 [](unsigned char ch) { return (char)std::tolower(ch); });
  TaskJob *job = dynamic_cast<TaskJob*>(getCalculation());
  switch (job ? job->getState() : ResourceDescriptor::STATE_COMPLETED) {
    case ResourceDescriptor::STATE_SUBMITTED:
    case ResourceDescriptor::STATE_RUNNING:
    case ResourceDescriptor::STATE_WAITING:
      return "No " + noun + " yet: the run has not finished.";
    case ResourceDescriptor::STATE_KILLED:
    case ResourceDescriptor::STATE_UNSUCCESSFUL:
    case ResourceDescriptor::STATE_FAILED:
    case ResourceDescriptor::STATE_SYSTEM_FAILURE:
      return "No " + noun + ": the run failed or was stopped before it "
             "produced any. See the run log and the output file for the reason.";
    default:
      return "No " + noun + ": the run finished but produced none. See the "
             "output file for the reason.";
  }
}


std::string EnsemblePropertyPanel::statusInfo() const
{
  return "members=" + std::to_string(p_members.size()) + " reason=" + emptyReason();
}


std::string EnsemblePropertyPanel::kind() const
{
  return kindOf(getCalculation());
}


bool EnsemblePropertyPanel::isRelevant(IPropCalculation *propCalc) const
{
  if (!propCalc || !getDescription()) return false;
  if (ScanPoint::ensembleSize(dynamic_cast<PropertyTask*>(propCalc)) < 1) {
    // Empty: only a run that was meant to produce this ensemble gets a panel
    // saying why, and only once it has been submitted.
    TaskJob *job = dynamic_cast<TaskJob*>(propCalc);
    return producesEnsemble(propCalc) && job &&
           job->getState() >= ResourceDescriptor::STATE_SUBMITTED &&
           kindFor(dynamic_cast<ICalculation*>(propCalc)->runtype().name(), false) ==
               getDescription()->name;
  }
  return kindOf(propCalc) == getDescription()->name;
}


wxWindow * EnsemblePropertyPanel::GetTearableContent()
{
  wxToolBar *tb = new wxToolBar(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
          wxTB_VERTICAL|wxNO_BORDER|wxTB_TEXT|wxTB_NOICONS, getName() + " Menu");
  tb->Realize();
  return tb;
}


void EnsemblePropertyPanel::load()
{
  Timed timed("load");
  PropertyTask *task = dynamic_cast<PropertyTask*>(getCalculation());
  const int n = ScanPoint::ensembleSize(task);
  p_members.clear();
  p_isSites = ScanPoint::ensembleIsSites(task);
  const bool vina = isVina(getCalculation());
  p_population = !vina;
  // Vina's score is an empirical estimate, not an interaction energy.
  p_deName = vina ? "Vina score (kcal mol⁻¹)"
           : p_isSites ? "E − E(host) (eV)"
           : ScanPoint::ensembleIsPoses(task)
                 ? "Interaction energy (kcal mol⁻¹)" : "";
  p_unitChoice = p_deName.empty();
  nameEnergies();

  vector<ScanPoint::Pattern> pats;
  string why;
  p_hasPatterns = p_isSites ? false : ScanPoint::ensemblePatterns(task, pats, why);
  // The stored environment of each site, in the order of the frames (rank).
  vector<string> siteEnv;
  if (p_isSites) {
    if (PropVecString *e = dynamic_cast<PropVecString*>(task->getProperty("SITEENV")))
      siteEnv = e->values();
    p_hasPatterns = siteEnv.size() == (size_t)n;
  }
  // The weights of the Boltzmann population are kcal/mol.
  const double toKcal = p_isSites ? 23.0605419 : 1.0;

  double lowest = n ? ScanPoint::conformerEnergy(task, 1) : 0;
  double z = 0;
  for (int k = 1; k <= n; k++) {
    Member m;
    m.rank = k;
    m.de = ScanPoint::conformerEnergy(task, k);
    m.pop = std::exp(-(m.de - lowest) * toKcal / (kcalPerMolK * kelvin));
    z += m.pop;
    for (size_t g = 0; g < pats.size(); g++)
      if (std::find(pats[g].members.begin(), pats[g].members.end(), k) !=
          pats[g].members.end())
        m.pattern = pats[g].label;
    ScanPoint::ensembleValue(task, "HGEINT", k, m.eint);
    ScanPoint::ensembleValue(task, "HGDEPTH", k, m.depth);
    if (p_isSites && p_hasPatterns) {
      m.pattern = siteEnv[k - 1];
      std::replace(m.pattern.begin(), m.pattern.end(), '_', ' ');
    }
    p_members.push_back(m);
  }
  for (size_t i = 0; i < p_members.size(); i++) p_members[i].pop *= 100.0 / z;
}


namespace {
const char *axisUnit(EnergyUnitChoice::Unit u)
{
  return u == EnergyUnitChoice::HARTREE ? "Hartree"
       : u == EnergyUnitChoice::KCAL ? "kcal mol⁻¹" : "kJ mol⁻¹";
}
}


void EnsemblePropertyPanel::nameEnergies()
{
  if (!p_unitChoice) return;
  p_unit = EnergyUnitPref::get();
  p_deName = string("ΔE (") + axisUnit(p_unit) + ")";
}


// The unit was changed here or in another panel.
void EnsemblePropertyPanel::unitChanged()
{
  if (!p_unitChoice || !p_table) return;
  nameEnergies();
  if (p_unitCtrl) EnergyUnitPref::select(p_unitCtrl);
  auto rename = [this](int col, const string& name) {
    wxListItem item;
    item.SetMask(wxLIST_MASK_TEXT);
    item.SetText(wxString::FromUTF8(name.c_str()));
    p_table->SetColumn(col, item);
  };
  rename(2, p_deName);
  if (p_hostGuestCol >= 0) rename(p_hostGuestCol, string("E int (") + axisUnit(p_unit) + ")");
  fillTable();
  fillPlot();
}


string EnsemblePropertyPanel::poseNote() const
{
  if (!isVina(getCalculation())) return "";
  ICalculation *ic = dynamic_cast<ICalculation*>(getCalculation());
  std::unique_ptr<GUIValues> settings(ic->guiparams());
  auto value = [&](const string& key, const string& fallback) {
    GUIValue *v = settings ? settings->get("ES.Runtype.Vina." + key) : 0;
    return v ? v->getValueAsString() : fallback;
  };
  string range = value("EnergyRange", "3"), modes = value("NumPoses", "9");
  // A finished run's deck records the limits actually used.
  std::unique_ptr<std::istream> deck(ic->getDataFile(JCode::PRIMARY_INPUT));
  if (deck) for (string line; std::getline(*deck, line); ) {
    std::replace(line.begin(), line.end(), '=', ' ');
    std::istringstream in(line);
    string key, val;
    if (in >> key >> val) {
      if (key == "energy_range") range = val;
      if (key == "num_modes") modes = val;
    }
  }
  return std::to_string(p_members.size()) +
      (p_members.size() == 1 ? " pose within " : " poses within ") + range +
      " kcal/mol of the best (Vina keeps at most " + modes + ")";
}

void EnsemblePropertyPanel::addBlankImage()
{
  wxImage blank(72, 56);
  blank.SetRGB(wxRect(0, 0, 72, 56), 255, 255, 255);
  p_images->Add(wxBitmap(blank));
}

bool EnsemblePropertyPanel::exportThumbnail(int rank, const string& path)
{
  return rank > 0 && rank <= (int)p_members.size() && makeThumbnail(rank) && p_thumbnails.at(rank).SaveFile(
      wxString::FromUTF8(path.c_str()), wxBITMAP_TYPE_PNG);
}

void EnsemblePropertyPanel::initialize()
{
  Timed timed("initialize");
  if (!GetSizer()) SetSizer(new wxBoxSizer(wxVERTICAL));
  load();

  p_whyText = new wxStaticText(this, wxID_ANY, "");
  GetSizer()->Add(p_whyText, 0, wxEXPAND | wxALL, 8);

  p_intro = new wxStaticText(this, wxID_ANY,
      "Compare structures and choose members for further calculations.");
  GetSizer()->Add(p_intro, 0, wxEXPAND | wxALL, 5);

  if (isVina(getCalculation())) {
    p_poseNote = new wxStaticText(this, wxID_ANY,
        wxString::FromUTF8(poseNote().c_str()));
    GetSizer()->Add(p_poseNote, 0, wxEXPAND | wxALL, 5);
  }

  p_table = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 220),
                           wxLC_REPORT);
  //  The columns below add up to far more than a dock column is wide, and a
  //  report list asks its sizer for the sum of them: that widened the whole
  //  property column and left the viewer a strip (#1413).  Ask for a width
  //  a column can give and let the list scroll sideways for the rest.
  p_table->SetMinSize(wxSize(FromDIP(260), 220));
  p_images = new wxImageList(72, 56, false);
  // The GTK list sizes its rows from the image list when it is set; an
  // empty list gives text-high rows that clip the thumbnails, so it starts
  // with a blank image the rows never show.
  addBlankImage();
  p_table->AssignImageList(p_images, wxIMAGE_LIST_SMALL);
  p_table->AppendColumn("Structure", wxLIST_FORMAT_LEFT, 86);
  p_table->AppendColumn("Rank", wxLIST_FORMAT_RIGHT, 60);
  const wxString energyLabel = wxString::FromUTF8(p_deName.c_str());
  p_table->AppendColumn(energyLabel, wxLIST_FORMAT_RIGHT,
      std::max(150, p_table->GetTextExtent(energyLabel).x + 24));
  if (p_population)
    p_table->AppendColumn("Population (%)", wxLIST_FORMAT_RIGHT, 110);
  if (p_hasPatterns)
    p_table->AppendColumn(p_isSites ? "Environment" : "Coordination pattern", wxLIST_FORMAT_LEFT, 240);
  // CREST host and guest: the interaction energy against the parts relaxed
  // apart, and whether the guest's centre is inside the host's hull.
  p_hostGuestCol = -1;
  if (!p_members.empty() && !std::isnan(p_members[0].eint)) {
    p_hostGuestCol = p_table->GetColumnCount();
    p_table->AppendColumn(wxString::FromUTF8(
        (string("E int (") + axisUnit(p_unit) + ")").c_str()), wxLIST_FORMAT_RIGHT, 130);
    p_table->AppendColumn("Guest", wxLIST_FORMAT_LEFT, 150);
  }
  if (isVina(getCalculation())) {
    p_rmsdCol = p_table->GetColumnCount();
    p_table->AppendColumn(wxString::FromUTF8("RMSD to input (Å)"), wxLIST_FORMAT_RIGHT, 130);
    p_contactCol = p_table->GetColumnCount();
    p_table->AppendColumn("Contacts", wxLIST_FORMAT_LEFT,
                          s_contactWidth > 0 ? s_contactWidth : 360);
    p_table->Bind(wxEVT_LIST_COL_END_DRAG, &EnsemblePropertyPanel::OnColumnDrag, this);
    // The list's rows live in a child window; mouse motion arrives there.
    for (wxWindow *child : p_table->GetChildren())
      child->Bind(wxEVT_MOTION, &EnsemblePropertyPanel::OnTableMotion, this);
  }
  p_table->SetToolTip(p_population
      ? "One row per member, lowest energy first; click a column "
        "heading to sort and a row to show that structure; Ctrl/Shift selects "
        "several members to superpose. Population is the "
        "Boltzmann weight at 298.15 K of the energy shown, within this method "
        "only: it is not a measured or cross-method population."
      : "One row per pose, best score first; click a column heading to sort "
        "and a row to show that pose; Ctrl/Shift selects several poses to "
        "superpose. The Vina score is an empirical estimate of the binding "
        "affinity, not an energy, so no Boltzmann population is given.");
  p_table->Bind(wxEVT_LIST_ITEM_SELECTED, &EnsemblePropertyPanel::OnRowSelected, this);
  p_table->Bind(wxEVT_LIST_ITEM_DESELECTED, &EnsemblePropertyPanel::OnRowSelected, this);
  p_table->Bind(wxEVT_LIST_COL_CLICK, &EnsemblePropertyPanel::OnColumn, this);
  GetSizer()->Add(p_table, 1, wxEXPAND|wxALL, 2);
  if (p_rmsdCol >= 0) {
    p_refNoteBox = new wxBoxSizer(wxVERTICAL);
    GetSizer()->Add(p_refNoteBox, 0, wxEXPAND | wxLEFT | wxRIGHT, 6);
    updateRefNote();
  }
  p_distinctText = new wxStaticText(this, wxID_ANY, "");
  p_distinctText->Hide();
  GetSizer()->Add(p_distinctText, 0, wxLEFT | wxRIGHT, 6);

  p_key = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 90), wxLC_REPORT);
  p_key->SetMinSize(wxSize(FromDIP(260), 90));   //  scrolls sideways, as p_table
  p_key->AppendColumn("Member", wxLIST_FORMAT_RIGHT, 75);
  p_key->AppendColumn("Colour", wxLIST_FORMAT_LEFT, 85);
  const bool posesKey = kind() == "Poses";
  p_key->AppendColumn(wxString::FromUTF8(posesKey ? "Ligand RMSD to selected (Å)" :
                                                    "RMSD to selected (Å)"),
                      wxLIST_FORMAT_RIGHT, posesKey ? 180 : 140);
  p_key->AssignImageList(new wxImageList(12, 12, false), wxIMAGE_LIST_SMALL);
  p_key->SetToolTip(posesKey ?
      "Ligand heavy atoms, matching atom indices; RMSD to the first selected member." :
      "Heavy atoms, matching atom indices; RMSD to the first selected member.");
  GetSizer()->Add(p_key, 0, wxEXPAND | wxALL, 5);

  p_plotCtrl = new XYPlotCanvas(this);
  p_plotCtrl->setPointHandler([this](int, int index) { selectRank(index + 1); });
  // A floor: in a short pane the tables above would otherwise squeeze the
  // plot until its axis labels are cut off.
  p_plotCtrl->SetMinSize(wxSize(-1, 220));
  GetSizer()->Add(p_plotCtrl, 1, wxEXPAND);

  p_export = new wxButton(this, wxID_ANY, "Export .csv...");
  p_export->SetToolTip("Save the table (rank, energy, population, pattern) as "
                       "a CSV file");
  p_export->Bind(wxEVT_BUTTON, &EnsemblePropertyPanel::OnExport, this);
  p_newCalcs = new wxButton(this, wxID_ANY, "New Calculation from Selected...");
  p_newCalcs->SetToolTip("Create one new calculation for each selected row, "
      "named <calculation>_<kind><rank>, in the same folder, with the code you "
      "choose, run type Geometry, this calculation's charge and "
      "multiplicity and the structure of that row. Select several rows with Ctrl or Shift.");
  p_newCalcs->Bind(wxEVT_BUTTON, &EnsemblePropertyPanel::OnNewCalcs, this);
  //  Wraps: four buttons and a checkbox in one row are wider than the dock.
  wxWrapSizer *buttons = new wxWrapSizer(wxHORIZONTAL);
  if (p_unitChoice) {
    wxBoxSizer *unitRow = new wxBoxSizer(wxHORIZONTAL);
    unitRow->Add(new wxStaticText(this, wxID_ANY, "Energy unit:"), 0,
                 wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    p_unitCtrl = new wxChoice(this, wxID_ANY);
    EnergyUnitPref::fill(p_unitCtrl);
    p_unitCtrl->SetToolTip("The unit of the energies in every energy plot and table; "
                           "the choice is remembered.");
    p_unitCtrl->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
      EnergyUnitPref::set(EnergyUnitPref::selected(p_unitCtrl));
    });
    unitRow->Add(p_unitCtrl, 0, wxALIGN_CENTER_VERTICAL);
    buttons->Add(unitRow, 0, wxALL, 4);
    EnergyUnitPref::follow(this, [this] { unitChanged(); });
  }
  buttons->Add(p_export, 0, wxALL, 4);
  buttons->Add(p_newCalcs, 0, wxALL, 4);
  if (offersDistinct()) {
    wxButton *distinct = new wxButton(this, wxID_ANY, "Select Distinct...");
    distinct->SetToolTip(wxString::FromUTF8("Select the distinct members, lowest "
        "energy first: a member whose heavy-atom RMSD to a lower selected member "
        "is below the threshold (default 0.5 Å) is merged into it, and members "
        "with a moved proton are never merged. Same rules as ecce-ensemble pick."));
    distinct->Bind(wxEVT_BUTTON, &EnsemblePropertyPanel::OnDistinct, this);
    buttons->Add(distinct, 0, wxALL, 4);
  }
  wxButton *png = new wxButton(this, wxID_ANY, "Export .png...");
  png->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    ExportFileDialog dlg(this, "Export table with thumbnails", exportCalculation(), "ensemble",
                         "PNG files (*.png)|*.png");
    if (dlg.ShowModal() == wxID_OK && !exportPng(std::string(dlg.GetPath().utf8_str())))
      wxMessageBox("The table image could not be written.", "Export ensemble table",
                    wxOK | wxICON_ERROR, this);
  });
  buttons->Add(png, 0, wxALL, 4);
  if (kind() == "Poses") {
    wxCheckBox *pocket = new wxCheckBox(this, wxID_ANY, "Pocket view");
    pocket->SetValue(p_pocket);
    pocket->SetToolTip(wxString::FromUTF8("Show the selected pose with the "
        "receptor's residues within 6 Å of its ligand as sticks and hide the "
        "rest of the receptor; untick to show the whole receptor."));
    pocket->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& e) { setPocketView(e.IsChecked()); });
    buttons->Add(pocket, 0, wxALL | wxALIGN_CENTER_VERTICAL, 4);
  }
  GetSizer()->Add(buttons, 0);

  p_selectTimer.SetOwner(this);
  Bind(wxEVT_TIMER, [this](wxTimerEvent&) { updateSelection(); }, p_selectTimer.GetId());
  p_thumbTimer.SetOwner(this);
  Bind(wxEVT_TIMER, [this](wxTimerEvent&) { thumbnailBatch(); }, p_thumbTimer.GetId());
  p_thumbTimer.Start(20);

  Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { e.Skip(); wrapNotes(); });

  fillTable();
  fillPlot();
  addViewerToggle();
  showBody();
  //  No SetSizeHints(): it made the panel's minimum the width of all of its
  //  content at once, and AUI then forced that on the whole column (#1413).
  //  createPropertyPanel()'s 400 px minimum stands; what does not fit in the
  //  column scrolls (the two lists) or wraps (the notes, the button row).
  wrapNotes();
  GetSizer()->Layout();
  // The trace opens on its last frame, Vina's worst pose; the note describes pose 1.
  if (kind() == "Poses" && !p_members.empty()) selectRank(p_members.front().rank);
}


void EnsemblePropertyPanel::fillTable()
{
  Timed timed("fillTable", (long)p_members.size());
  p_inSelect = true;
  p_table->DeleteAllItems();
  for (size_t i = 0; i < p_members.size(); i++) {
    const Member& m = p_members[i];
    const auto image = p_imageIndex.find(m.rank);
    long row = p_table->InsertItem((long)i, "", image == p_imageIndex.end() ? -1 : image->second);
    p_table->SetItem(row, 1, wxString::Format("%d", m.rank));
    p_table->SetItem(row, 2, wxString::Format("%.*f", decimals(), inUnit(m.de)));
    if (p_population)
      p_table->SetItem(row, 3, wxString::Format("%.1f", m.pop));
    if (p_hasPatterns)
      p_table->SetItem(row, p_population ? 4 : 3, wxString::FromUTF8(m.pattern.c_str()));
    if (p_hostGuestCol >= 0) {
      p_table->SetItem(row, p_hostGuestCol, std::isnan(m.eint) ? wxString()
                       : wxString::Format("%.*f", std::max(2, decimals() - 1), inUnit(m.eint)));
      p_table->SetItem(row, p_hostGuestCol + 1, std::isnan(m.depth) ? wxString()
                       : wxString::Format(wxString::FromUTF8("%s (%.1f Å)"),
                                          m.depth > 0 ? "inside" : "outside", m.depth));
    }
    if (p_rmsdCol >= 0) {
      p_table->SetItem(row, p_rmsdCol, wxString::FromUTF8(rmsdCell(m.rank).c_str()));
      p_table->SetItem(row, p_contactCol,
                       wxString::FromUTF8(contactCellFitted(m.rank).c_str()));
    }
    p_table->SetItemData(row, m.rank);
    if (std::find(p_selection.begin(), p_selection.end(), m.rank) != p_selection.end())
      p_table->SetItemState(row, wxLIST_STATE_SELECTED,
                                                   wxLIST_STATE_SELECTED);
  }
  p_inSelect = false;
  updateRefNote();
}


void EnsemblePropertyPanel::fillPlot()
{
  Timed timed("fillPlot");
  p_plotCtrl->clearCurves();
  vector<double> x, y;
  vector<Member> byRank = p_members;
  std::sort(byRank.begin(), byRank.end(),
            [](const Member& a, const Member& b) { return a.rank < b.rank; });
  for (size_t i = 0; i < byRank.size(); i++) {
    x.push_back(byRank[i].rank);
    y.push_back(inUnit(byRank[i].de));
  }
  p_plotCtrl->setShowKey(false);
  p_plotCtrl->setIntegerX(true);
  const int curve = p_plotCtrl->addCurve(x, y);
  for (size_t i = 0; i < byRank.size(); i++)
    p_plotCtrl->setPointLabel(curve, (int)i, p_population
        ? wxString::Format("%s %d: %.*f %s, %.1f %%",
              wxString::FromUTF8(noun(kind()).c_str()), byRank[i].rank,
              decimals(), inUnit(byRank[i].de), p_isSites ? "eV" :
              EnergyUnitChoice::name(p_unitChoice ? p_unit : EnergyUnitChoice::KCAL),
              byRank[i].pop)
        : wxString::Format("%s %d: %.3f kcal/mol",
              wxString::FromUTF8(noun(kind()).c_str()), byRank[i].rank,
              byRank[i].de));
  p_plotCtrl->setXAxisLabel(wxString::FromUTF8((noun(kind()) + " (lowest first)").c_str()));
  p_plotCtrl->setYAxisLabel(wxString::FromUTF8(p_deName.c_str()));
  if (p_selRank > 0) p_plotCtrl->setSelectedPoint(0, p_selRank - 1);
}


// With no members everything but the reason is hidden.
void EnsemblePropertyPanel::showBody()
{
  wxSizer *sz = GetSizer();
  const bool empty = p_members.empty();
  p_whyText->SetLabel(wxString::FromUTF8(emptyReason().c_str()));
  p_whyText->Wrap(420);
  p_whyText->Show(empty);
  for (size_t i = 0; i < sz->GetItemCount(); i++) {
    wxSizerItem *item = sz->GetItem(i);
    if (item->GetWindow() != p_whyText) sz->Show(i, !empty);
  }
  Layout();
}


void EnsemblePropertyPanel::refresh()
{
  Timed timed("refresh");
  if (!p_table) return;
  p_pocketFragment = 0;   // new data: apply the pocket styles in full again
  clearOverlay();
  p_geometry.clear();
  p_refReady = false;
  p_contacts.clear();
  p_inputRead = false;
  p_thumbnails.clear();
  p_imageIndex.clear();
  p_images->RemoveAll();
  addBlankImage();
  load();
  wrapNotes();
  p_selection.erase(std::remove_if(p_selection.begin(), p_selection.end(),
      [this](int k) { return k > (int)p_members.size(); }), p_selection.end());
  // A shorter ensemble can leave the remembered rank past the end, and it
  // indexes the plot and the contact table unchecked.
  if (p_selRank > (int)p_members.size()) p_selRank = 0;
  fillTable();
  fillPlot();
  showBody();
  p_thumbTimer.Start(20);
  if (hasFocus()) updateSelection();
}


void EnsemblePropertyPanel::OnRowSelected(wxListEvent& event)
{
  if (p_inSelect) return;
  // A hand selection replaces the distinct pick the note describes.
  if (p_distinctText && p_distinctText->IsShown()) {
    p_distinctText->Hide();
    Layout();
  }
  const int rank = (int)event.GetData();
  p_selection.erase(std::remove(p_selection.begin(), p_selection.end(), rank), p_selection.end());
  if (event.GetEventType() == wxEVT_LIST_ITEM_SELECTED) p_selection.push_back(rank);
  // A Ctrl/Shift gesture sends several events; fit once after the gesture.
  p_selectTimer.StartOnce(30);
}


void EnsemblePropertyPanel::OnColumn(wxListEvent& event)
{
  int col = event.GetColumn() - 1;
  if (col < 0) return;
  if (p_rmsdCol >= 0 && event.GetColumn() >= p_rmsdCol) return;   // not sortable
  // Host and guest: sort keys of their own, after the pattern's.
  if (p_hostGuestCol >= 0 && event.GetColumn() >= p_hostGuestCol)
    col = 10 + event.GetColumn() - p_hostGuestCol;
  else if (!p_population && col >= 2) col++;   // no population column
  p_sortUp = col == p_sortCol ? !p_sortUp : true;
  p_sortCol = col;
  sortTable(col, p_sortUp);
}

void EnsemblePropertyPanel::sortTable(int col, bool ascending)
{
  p_sortCol = col;
  p_sortUp = ascending;
  std::stable_sort(p_members.begin(), p_members.end(),
      [col, this](const Member& a, const Member& b) {
        int c = 0;
        if (col == 0) c = a.rank - b.rank;
        else if (col == 1) c = a.de < b.de ? -1 : a.de > b.de;
        else if (col == 2) c = a.pop < b.pop ? -1 : a.pop > b.pop;
        else if (col == 10) c = a.eint < b.eint ? -1 : a.eint > b.eint;
        else if (col == 11) c = a.depth < b.depth ? -1 : a.depth > b.depth;
        else c = a.pattern.compare(b.pattern);
        return p_sortUp ? c < 0 : c > 0;
      });
  fillTable();
}


bool EnsemblePropertyPanel::selectRank(int rank)
{
  return selectRanks(vector<int>(1, rank));
}

bool EnsemblePropertyPanel::selectRanks(const vector<int>& ranks)
{
  for (int rank : ranks)
    if (rank < 1 || rank > (int)p_members.size()) return false;
  p_selectTimer.Stop();
  p_selection.clear();
  for (int rank : ranks)
    if (std::find(p_selection.begin(), p_selection.end(), rank) == p_selection.end())
      p_selection.push_back(rank);
  p_inSelect = true;
  for (long i = 0; i < p_table->GetItemCount(); i++)
    p_table->SetItemState(i, std::find(p_selection.begin(), p_selection.end(),
        (int)p_table->GetItemData(i)) != p_selection.end() ?
        wxLIST_STATE_SELECTED : 0, wxLIST_STATE_SELECTED);
  p_inSelect = false;
  updateSelection();
  return true;
}


// The base maps a frame to a plot point; this plot is in rank order.
void EnsemblePropertyPanel::processStep(int step)
{
  Timed timed("processStep", step);
  GeomTracePropertyPanel::processStep(step);
  if (p_plotCtrl && p_selRank > 0) p_plotCtrl->setSelectedPoint(0, p_selRank - 1);
}


void EnsemblePropertyPanel::receiveFocus()
{
  updateSelection();
}


void EnsemblePropertyPanel::loseFocus() { p_selectTimer.Stop(); clearOverlay(); }


vector<string> EnsemblePropertyPanel::tableRows() const
{
  vector<string> rows;
  for (size_t i = 0; i < p_members.size(); i++) {
    const Member& m = p_members[i];
    char buf[96];
    if (p_population)
      snprintf(buf, sizeof buf, "%d | %.*f | %.1f", m.rank, decimals(), inUnit(m.de), m.pop);
    else
      snprintf(buf, sizeof buf, "%d | %.3f", m.rank, m.de);
    rows.push_back(string(buf) + (p_hasPatterns ? " | " + m.pattern : string()));
  }
  return rows;
}


bool EnsemblePropertyPanel::exportCsv(const std::string& path,
                                      EnergyUnitChoice::Unit unit) const
{
  const EnergyUnitChoice::Unit u = p_unitChoice ? unit : EnergyUnitChoice::KCAL;
  const char *energies = p_isSites ? "energy_eV,population_percent"
      : u == EnergyUnitChoice::HARTREE ? "energy_hartree,population_percent"
      : u == EnergyUnitChoice::KJ ? "energy_kJ_per_mol,population_percent"
                                  : "energy_kcal_per_mol,population_percent";
  FILE *out = fopen(path.c_str(), "wb");
  if (!out) return false;
  fprintf(out, "rank,%s%s%s",
          p_population ? energies : "vina_score_kcal_per_mol",
          p_hasPatterns ? (p_isSites ? ",environment" : ",pattern") : "", p_fits.empty() ? "" :
          ",reference_rank,heavy_atom_rmsd_angstrom,colour");
  // The status travels with the number so a spreadsheet cannot lose the caveat.
  if (p_rmsdCol >= 0)
    fprintf(out, ",rmsd_to_input_angstrom,rmsd_to_input_status,contacts,contacts_total");
  // The header ends only here: the Vina columns above are part of it, and
  // ending the line before them put row 1 on the header line.
  fprintf(out, "\n");
  for (size_t i = 0; i < p_members.size(); i++) {
    const Member& m = p_members[i];
    if (p_population) fprintf(out, "%d,%.*f,%.2f", m.rank, EnergyUnitChoice::decimals(u),
        EnergyUnitChoice::convert(m.de, EnergyUnitChoice::KCAL, u), m.pop);
    else fprintf(out, "%d,%.3f", m.rank, m.de);
    if (p_hasPatterns) fprintf(out, ",\"%s\"", m.pattern.c_str());
    if (!p_fits.empty()) {
      bool selected = false;
      for (const string& row : p_fits) {
        int rank;
        double rmsd;
        char colour[16];
        if (sscanf(row.c_str(), "%d | %lf | %15s", &rank, &rmsd, colour) == 3 && rank == m.rank) {
          fprintf(out, ",%d,%.8f,%s", p_selection.front(), rmsd, colour);
          selected = true;
          break;
        }
      }
      if (!selected) fprintf(out, ",,,");
    }
    if (p_rmsdCol >= 0) {
      auto *self = const_cast<EnsemblePropertyPanel*>(this);
      self->ensureReference();
      string cell = self->rmsdCell(m.rank);
      const string status = p_ref.ok ? "in place, atom order as docked, no symmetry correction"
                                     : p_ref.why;
      fprintf(out, ",%s,\"%s\"", p_ref.ok ? cell.c_str() : "", status.c_str());
      const ResidueContacts::Result& c = self->contactsFor(m.rank);
      fprintf(out, ",\"%s\",%d", self->contactCell(m.rank).c_str(), c.total);
    }
    fprintf(out, "\n");
  }
  return fclose(out) == 0;
}


void EnsemblePropertyPanel::OnExport(wxCommandEvent&)
{
  ExportFileDialog dlg(this, "Export ensemble table", exportCalculation(), "ensemble",
                       "CSV files (*.csv)|*.csv");
  if (dlg.ShowModal() != wxID_OK) return;
  if (!exportCsv(std::string(dlg.GetPath().utf8_str()), p_unit))
    wxMessageBox("The file could not be written.", "Export ensemble table",
                 wxOK | wxICON_ERROR, this);
}


vector<int> EnsemblePropertyPanel::selectedRanks() const
{
  vector<int> ranks;
  for (long i = p_table ? p_table->GetNextItem(-1, wxLIST_NEXT_ALL,
                                               wxLIST_STATE_SELECTED) : -1;
       i >= 0; i = p_table->GetNextItem(i, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED))
    ranks.push_back((int)p_table->GetItemData(i));
  std::sort(ranks.begin(), ranks.end());
  return ranks;
}


vector<string> EnsemblePropertyPanel::codeChoices(int& dflt)
{
  vector<string> out;
  dflt = 0;
  ResourceDescriptor& rd = ResourceDescriptor::getResourceDescriptor();
  vector<ResourceType*> types = rd.getResourceTypes();
  const vector<WorkflowSteps::Code>& codes = WorkflowSteps::codes();
  for (size_t i = 0; i < codes.size(); i++) {
    // CREST and Vina have no Geometry run type; a conformer or pose is for a
    // further calculation.
    if (string(codes[i].typeName) == "crest_es" ||
        string(codes[i].typeName) == "vina_es") continue;
    bool installed = false;
    for (size_t t = 0; t < types.size(); t++)
      if (types[t]->getName() == codes[i].typeName) installed = true;
    if (!installed) continue;
    if (!CodeChoice::typeNameShown(codes[i].typeName)) continue;
    if (codes[i].code == "ORCA") dflt = (int)out.size();
    out.push_back(codes[i].shortLabel + "|" + codes[i].typeName);
  }
  return out;
}


// The structure a new calculation from `rank` starts from, and what the
// caller must tell the user about it.  A pose's frame is the receptor and the
// ligand together; refining it means the ligand alone, with charge 0 and the
// multiplicity its own electron count allows (as DockSetupCalc does), since
// the complex's values mean nothing for it.  plan.mult is 0 when the caller is
// to inherit the source's charge and multiplicity instead.
Fragment *EnsemblePropertyPanel::newCalcFragment(int rank, Plan& plan)
{
  plan = Plan();
  PropertyTask *task = dynamic_cast<PropertyTask*>(getCalculation());
  Fragment *frame = ScanPoint::fragment(task, "c" + std::to_string(rank),
                                        plan.why);
  if (!frame) return 0;
  plan.total = (int)frame->numAtoms();
  plan.atoms = plan.total;
  if (kind() != "Poses") return frame;
  const vector<int> lig = ligandAtoms();
  if (lig.empty()) {
    delete frame;
    plan.why = "the ligand in this pose could not be identified, so no "
               "ligand-only calculation can be made. Give the Ligand atoms in "
               "the docking run type details.";
    return 0;
  }
  Fragment *only = ligandOnly(*frame, lig);
  delete frame;
  plan.atoms = (int)only->numAtoms();
  plan.mult = (only->nuclearCharge() % 2 == 0) ? 1 : 2;
  return only;
}


// The atoms of `lig` (0-based indices into `frame`) as a fragment of their
// own, bonded afresh and neutral.  Shared with the workflow path, which
// filters the carried geometry the same way.
Fragment *EnsemblePropertyPanel::ligandOnly(const Fragment& frame,
                                            const vector<int>& lig)
{
  Fragment *only = new Fragment;
  for (size_t i = 0; i < lig.size(); i++) {
    const int a = lig[i];
    if (a < 0 || a >= (int)frame.numAtoms()) continue;
    TAtm *at = frame.atomRef(a);
    only->addAtom(at->atomicSymbol(), at->coordinates());
  }
  only->addCovalentBonds();
  only->charge(0);
  return only;
}


// "ligand atoms=<n> of <m> charge=0 multiplicity=<s>" for the new calculation
// from `rank`, without creating it; "whole structure atoms=<n>" for an
// ensemble that is not poses; "FAIL: <reason>" when none can be made.
string EnsemblePropertyPanel::newCalcPlan(int rank)
{
  Plan plan;
  std::unique_ptr<Fragment> f(newCalcFragment(rank, plan));
  if (!f) return "FAIL: " + plan.why;
  if (!plan.mult)
    return "whole structure atoms=" + std::to_string(plan.atoms);
  return "ligand atoms=" + std::to_string(plan.atoms) + " of " +
         std::to_string(plan.total) + " charge=0 multiplicity=" +
         std::to_string(plan.mult);
}


// A workflow step goes through WorkflowSteps (link geometry.cK, annotation);
// otherwise the calculation is made beside this one.  The structure is the
// frame of GEOMTRACE for the rank, found with ScanPoint so a sorted table and
// the energy order cannot disagree.
vector<string> EnsemblePropertyPanel::newCalcsFromRanks(const vector<int>& ranks,
                                                        const string& typeName,
                                                        string& why)
{
  vector<string> urls;
  PropertyTask *task = dynamic_cast<PropertyTask*>(getCalculation());
  ICalculation *from = dynamic_cast<ICalculation*>(getCalculation());
  ResourceType *rt = 0;
  vector<ResourceType*> types =
      ResourceDescriptor::getResourceDescriptor().getResourceTypes();
  for (size_t t = 0; t < types.size() && !rt; t++)
    if (types[t]->getName() == typeName) rt = types[t];
  if (!task || !from || !rt || ranks.empty()) {
    why = "No such code or calculation.";
    return urls;
  }
  const EcceURL here = task->getURL();
  Resource *parent = EDSIFactory::getResource(here.getParent());
  Session *wf = dynamic_cast<Session*>(parent);
  // A pose refines the ligand alone, in a workflow step as beside it: the
  // ligand's own multiplicity is set on every step made below.
  const bool poses = (kind() == "Poses");
  int ligMult = 0;
  if (poses) {
    Plan plan;
    std::unique_ptr<Fragment> f(newCalcFragment(ranks[0], plan));
    if (!f) {
      why = plan.why;
      return urls;
    }
    ligMult = plan.mult;
  }
  vector<Resource*> made;
  if (wf) {
    WorkflowSteps::Carry carry;
    if (poses) {
      carry.atoms = ligandAtoms();
      carry.chargeMult = false;
    }
    made = WorkflowSteps::createRanks(wf, rt, here.getFilePathTail(), task,
                                      ranks, carry, why);
  } else if (parent) {
    for (size_t i = 0; i < ranks.size(); i++) {
      Plan plan;
      Fragment *frag = newCalcFragment(ranks[i], plan);
      const string err = plan.why;
      Resource *r = frag ? parent->createChild(here.getFilePathTail() + "_" +
          tag(kind()) + std::to_string(ranks[i]), rt) : 0;
      ChemistryTask *ct = dynamic_cast<ChemistryTask*>(r);
      ICalculation *to = dynamic_cast<ICalculation*>(r);
      if (!ct || !to) {
        why = "Rank " + std::to_string(ranks[i]) + ": " +
              (err.empty() ? "the calculation could not be created." : err);
        delete frag;
        break;
      }
      ct->fragment(frag);
      delete frag;
      if (!poses) {
        to->spinMultiplicity(from->spinMultiplicity());
        to->openShells(from->openShells());
      }
      made.push_back(r);
    }
  }
  for (size_t i = 0; i < made.size(); i++) {
    ICalculation *to = dynamic_cast<ICalculation*>(made[i]);
    if (to) {
      TRunType rtype;
      rtype.name("Geometry");
      to->runtype(rtype);
      if (ligMult) {
        to->spinMultiplicity((SpinMult::SpinMultEnum)ligMult);
        to->openShells(ligMult - 1);
      }
    }
    EDSIFactory::notifyCreate(made[i]->getURL().toString(), true);
    urls.push_back(made[i]->getURL().toString());
  }
  return urls;
}


bool EnsemblePropertyPanel::offersDistinct() const
{
  const std::string k = kind();
  return k != "Poses" && k != "Sites";
}


// The folder ecce-ensemble reads: the calculation's own in local mode; from
// a data server, a scratch copy of the three files the pick uses.
std::string EnsemblePropertyPanel::pickFolder()
{
  if (!p_pickFolder.empty()) return p_pickFolder;
  IPropCalculation *calc = getCalculation();
  if (!calc) return "";
  const std::string url = calc->getURL().toString();
  if (url.compare(0, 7, "file://") == 0) {
    p_pickFolder = url.substr(7);
    while (p_pickFolder.size() > 1 && p_pickFolder.back() == '/') p_pickFolder.pop_back();
    return p_pickFolder;
  }
  TaskJob *job = dynamic_cast<TaskJob*>(calc);
  if (!job) return "";
  static int serial = 0;
  const ecce::fs::path dir = ecce::fs::temp_directory_path() /
      ("ecce-ensemble-" + std::to_string((long)getpid()) + "-" + std::to_string(serial++));
  std::error_code ec;
  ecce::fs::create_directories(dir / "Props", ec);
  ecce::fs::create_directories(dir / "Parameters", ec);
  p_pickScratch = dir.string();
  for (const char *f : { "Props/GEOMTRACE", "Props/CONFREL", "Parameters/chemsys.mvm" }) {
    const std::string rel(f);
    const size_t slash = rel.find('/');
    SFile *dest = new SFile((dir / rel).string());
    SFile *got = job->getAnyFile(calc->getURL().getChild(rel.substr(0, slash))
                                     .getChild(rel.substr(slash + 1)), dest);
    if (got != dest) delete got;
    delete dest;
  }
  p_pickFolder = p_pickScratch;
  return p_pickFolder;
}


bool EnsemblePropertyPanel::selectDistinct(double rmsd, int n, double window,
                                           std::string& why)
{
  const std::string folder = pickFolder();
  if (folder.empty()) {
    why = "this calculation has no stored files to read";
    return false;
  }
  const std::string script = std::string(Ecce::ecceHome()) + "/bin/ecce-ensemble";
  char num[64];
  snprintf(num, sizeof num, "%.6g", rmsd);
  // Without n= the script caps the pick at 5; the table wants every one.
  std::vector<std::string> argv = Spawn::script(script);
  argv.insert(argv.end(), {"pick", folder, "--json", "--rmsd", num,
                           "n=" + std::to_string(n > 0 ? n : 1000000000)});
  if (window >= 0) {
    snprintf(num, sizeof num, "%.6g", window);
    argv.push_back(std::string("window=") + num);
  }
  Spawn::Options o;
#ifndef _WIN32
  o.err = Spawn::WITH_OUTPUT;
#endif
  std::string out;
  {
    wxBusyCursor wait;
    out = Spawn::run(argv, o).out;
  }
  // The JSON is the outermost object; Python may warn above it, and a
  // refusal ("not a conformer ensemble") is plain text with no object.
  const size_t start = out.find("\n{") != std::string::npos ? out.find("\n{") + 1
                     : (out.compare(0, 1, "{") == 0 ? 0 : std::string::npos);
  MiniJson res;
  std::string err;
  if (start == std::string::npos || !MiniJson::parse(out.substr(start), res, err) ||
      res.type() != MiniJson::Object) {
    why = out.empty() ? "ecce-ensemble gave no output" : out;
    while (!why.empty() && (why.back() == '\n' || why.back() == '\r')) why.pop_back();
    return false;
  }
  vector<int> ranks;
  int merged = 0;
  for (const MiniJson& p : res.get("picks").items()) {
    ranks.push_back(atoi(p.get("energy_rank").str().c_str()));
    merged += (int)p.get("merged").items().size();
  }
  if (ranks.empty() || !selectRanks(ranks)) {
    why = "ecce-ensemble picked no member of this table";
    return false;
  }
  char note[200];
  snprintf(note, sizeof note, "%d distinct of %d; %d merged within %.2f \xc3\x85",
           (int)ranks.size(), (int)p_members.size(), merged, rmsd);
  std::string text = note;
  if (window >= 0) {
    snprintf(note, sizeof note, "; window %.*f %s", std::max(2, decimals() - 1), inUnit(window),
             EnergyUnitChoice::name(p_unitChoice ? p_unit : EnergyUnitChoice::KCAL));
    text += note;
  }
  if (n > 0) text += "; at most " + std::to_string(n);
  p_distinctText->SetLabel(wxString::FromUTF8(text.c_str()));
  p_distinctText->Show();
  Layout();
  return true;
}


std::string EnsemblePropertyPanel::distinctNote() const
{
  return p_distinctText && p_distinctText->IsShown()
      ? std::string(p_distinctText->GetLabel().utf8_str()) : std::string();
}


void EnsemblePropertyPanel::OnDistinct(wxCommandEvent&)
{
  ewxConfig *config = ewxConfig::getConfig("wxbuilder.ini");
  double rmsd = 0.5;
  config->Read("Ensemble/DistinctRmsd", &rmsd, 0.5);
  wxDialog dlg(this, wxID_ANY, "Select Distinct");
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 6, 8);
  auto field = [&](const wxString& label, const wxString& value, const wxString& tip) {
    grid->Add(new wxStaticText(&dlg, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
    wxTextCtrl *t = new wxTextCtrl(&dlg, wxID_ANY, value);
    t->SetToolTip(tip);
    grid->Add(t, 1, wxEXPAND);
    return t;
  };
  wxTextCtrl *thr = field(wxString::FromUTF8("RMSD threshold (Å):"),
      wxString::Format("%.2f", rmsd),
      "Members whose heavy-atom RMSD after a best fit to a lower kept member is "
      "below this are merged into it. Members with a moved proton are never merged.");
  wxTextCtrl *most = field("Maximum number:", "",
      "Keep at most this many distinct members, lowest energy first; empty for no limit.");
  wxTextCtrl *win = field(wxString::Format("Energy window (%s):",
      EnergyUnitChoice::name(p_unitChoice ? p_unit : EnergyUnitChoice::KCAL)), "",
      "Keep only members within this energy of the lowest; empty for no window.");
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  top->Add(grid, 0, wxALL | wxEXPAND, 10);
  top->Add(dlg.CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, 10);
  dlg.SetSizerAndFit(top);
  if (dlg.ShowModal() != wxID_OK) return;
  long n = 0;
  double window = -1;
  if (!thr->GetValue().ToDouble(&rmsd) || rmsd <= 0 ||
      (!most->GetValue().Trim().IsEmpty() && (!most->GetValue().ToLong(&n) || n < 1)) ||
      (!win->GetValue().Trim().IsEmpty() && (!win->GetValue().ToDouble(&window) || window < 0))) {
    wxMessageBox("The threshold must be a positive number, the maximum a whole "
                 "number of at least 1 and the window a number of at least 0.",
                 "Select Distinct", wxOK | wxICON_ERROR, this);
    return;
  }
  if (window >= 0 && p_unitChoice)
    window = EnergyUnitChoice::convert(window, p_unit, EnergyUnitChoice::KCAL);
  config->Write("Ensemble/DistinctRmsd", rmsd);
  config->Flush();
  std::string why;
  if (!selectDistinct(rmsd, (int)n, window, why))
    wxMessageBox(wxString::FromUTF8(("No distinct members selected: " + why).c_str()),
                 "Select Distinct", wxOK | wxICON_ERROR, this);
}


void EnsemblePropertyPanel::OnNewCalcs(wxCommandEvent&)
{
  const vector<int> ranks = selectedRanks();
  if (ranks.empty()) {
    wxMessageBox("Select one or more rows first (Ctrl or Shift for several).",
                 "New calculation", wxOK | wxICON_INFORMATION, this);
    return;
  }
  if (kind() == "Poses") {
    Plan plan;
    std::unique_ptr<Fragment> f(newCalcFragment(ranks[0], plan));
    if (!f) {
      wxMessageBox(wxString::FromUTF8(plan.why.c_str()), "New calculation",
                   wxOK | wxICON_WARNING, this);
      return;
    }
    // A crystal ligand has no hydrogens, so its charge cannot come from its
    // bonding: say that the values are assumed rather than read.
    const wxString text = wxString::FromUTF8((
        "This makes a new calculation of the ligand alone, not the receptor: " +
        std::to_string(plan.atoms) + " atoms of " + std::to_string(plan.total) +
        ", charge 0, spin multiplicity " + std::to_string(plan.mult) +
        ". These are assumed, not read from the structure: a crystal ligand has "
        "no hydrogens, so its charge cannot be worked out from its bonds. Check "
        "the charge and multiplicity in the editor before you launch.").c_str());
    if (wxMessageBox(text, "New calculation from a pose", wxOK | wxCANCEL |
                     wxICON_INFORMATION, this) != wxOK) return;
  }
  int dflt = 0;
  const vector<string> choices = codeChoices(dflt);
  if (choices.empty()) {
    wxMessageBox("No code with the run type Geometry is installed.",
                 "New calculation", wxOK | wxICON_WARNING, this);
    return;
  }
  wxArrayString labels;
  for (size_t i = 0; i < choices.size(); i++)
    labels.Add(wxString::FromUTF8(choices[i].substr(0, choices[i].find('|')).c_str()));
  wxSingleChoiceDialog dlg(this, "Code for the new calculations (run type "
      "Geometry):", "New calculation", labels);
  dlg.SetSelection(dflt);
  if (dlg.ShowModal() != wxID_OK) return;
  const string typeName = choices[dlg.GetSelection()].substr(
      choices[dlg.GetSelection()].find('|') + 1);
  string why;
  const vector<string> urls = newCalcsFromRanks(ranks, typeName, why);
  wxString text = wxString::Format("Created %d of %d calculation(s) in %s.",
      (int)urls.size(), (int)ranks.size(),
      urls.empty() ? wxString() : wxString::FromUTF8(
          EcceURL(urls[0]).getParent().getFilePathTail().c_str()));
  if (!why.empty()) text += "\n" + wxString::FromUTF8(why.c_str());
  else text += "\nThey are in the Organizer, ready to edit and launch.";
  wxMessageBox(text, "New calculation", wxOK |
               (why.empty() ? wxICON_INFORMATION : wxICON_WARNING), this);
}

namespace {
wxColour memberColour(size_t i)
{
  const PlotPalette p = PlotPalette::system();
  // Keep the shared series hues; additional cycles differ in lightness.
  return i < 6 ? p.series(i) : PlotPalette::mix(p.series(i), p.text,
                                               std::min(0.7, 0.18 * (i / 6)));
}
const int thumbWidth = 72, thumbHeight = 56;
}

const EnsemblePropertyPanel::Geometry& EnsemblePropertyPanel::geometry(int rank)
{
  auto found = p_geometry.find(rank);
  if (found != p_geometry.end()) return found->second;
  Timed timed("geometry", rank);
  Geometry g;
  string why;
  PropertyTask *task = dynamic_cast<PropertyTask*>(getCalculation());
  const string spec = "c" + std::to_string(rank);
  const int frame = ScanPoint::frame(task, spec, why);
  PropTSVecTable *trace = dynamic_cast<PropTSVecTable*>(getCalculation()->getProperty("GEOMTRACE"));
  std::unique_ptr<Fragment> f;
  // Row labels carry the ensemble's own elements (including added protons).
  // Use cached property data so generating 200 pictures does not fetch the
  // calculation's input fragment from the data server 200 times.
  if (trace && frame >= 0 && trace->rowLabels() &&
      trace->rowLabels()->size() * 3 == trace->values(frame).size()) {
    TPerTab pt;
    f.reset(new Fragment);
    const vector<double>& xyz = trace->values(frame);
    const vector<string>& labels = *trace->rowLabels();
    for (size_t i = 0; i < labels.size(); i++) {
      const size_t dash = labels[i].find('-');
      const string el = dash == string::npos ? labels[i] : labels[i].substr(dash+1);
      if (!pt.isValid(el)) { f.reset(); break; }
      f->addAtom(el, &xyz[3*i]);
    }
  }
  if (!f) f.reset(ScanPoint::fragment(task, spec, why));
  if (f) {
    {
      Timed bonds("geometry.addCovalentBonds", f->numAtoms());
      f->deleteAllBonds();
      f->addCovalentBonds();
    }
    for (int i = 0; i < f->numAtoms(); i++) {
      const TAtm *a = f->atomRef(i);
      g.elements.push_back(a->atomicNumber());
      for (int k = 0; k < 3; k++) g.xyz.push_back(a->coordinates()[k]);
    }
    std::unique_ptr<vector<TBond*> > bonds(f->bonds());
    for (const TBond *b : *bonds)
      g.bonds.push_back(std::make_pair(b->atom1()->index(), b->atom2()->index()));
  }
  return p_geometry.emplace(rank, std::move(g)).first->second;
}

SoSeparator *EnsemblePropertyPanel::molecule(const Geometry& g,
    const vector<double>& xyz, const wxColour *colour, bool lit)
{
  SoSeparator *root = new SoSeparator;
  SoComplexity *quality = new SoComplexity;
  quality->value = 0.2f;
  root->addChild(quality);
  SoLightModel *light = new SoLightModel;
  light->model = lit ? SoLightModel::PHONG : SoLightModel::BASE_COLOR;
  root->addChild(light);
  TPerTab pt;
  for (size_t i = 0; i < g.elements.size(); i++) {
    if (!g.elements[i]) continue;
    SoSeparator *atom = new SoSeparator;
    SoMaterial *mat = new SoMaterial;
    const wxColour c = colour ? *colour : wxColour(pt.colorName(g.elements[i]));
    mat->diffuseColor.setValue(c.Red()/255.f, c.Green()/255.f, c.Blue()/255.f);
    atom->addChild(mat);
    SoTranslation *at = new SoTranslation;
    at->translation.setValue(xyz[3*i], xyz[3*i+1], xyz[3*i+2]);
    atom->addChild(at);
    SoSphere *sphere = new SoSphere;
    sphere->radius = g.elements[i] == 1 ? 0.12f : 0.23f;
    atom->addChild(sphere);
    root->addChild(atom);
  }
  SoMaterial *mat = new SoMaterial;
  const wxColour c = colour ? *colour : wxColour(110,110,110);
  mat->diffuseColor.setValue(c.Red()/255.f, c.Green()/255.f, c.Blue()/255.f);
  root->addChild(mat);
  SoDrawStyle *style = new SoDrawStyle;
  style->lineWidth = 2;
  root->addChild(style);
  SoCoordinate3 *points = new SoCoordinate3;
  SoLineSet *lines = new SoLineSet;
  int n = 0;
  for (const auto& b : g.bonds) {
    if (!g.elements[b.first] || !g.elements[b.second]) continue;
    for (int i : {b.first, b.second})
      points->point.set1Value(n++, xyz[3*i], xyz[3*i+1], xyz[3*i+2]);
    lines->numVertices.set1Value(n/2 - 1, 2);
  }
  root->addChild(points);
  if (n) root->addChild(lines);
  else { lines->ref(); lines->unref(); }
  return root;
}

void EnsemblePropertyPanel::clearOverlay()
{
  if (!p_overlay) return;
  SGContainer& sg = getFW().getSceneGraph();
  SoSwitch *sw = sg.getPropertySwitch("EnsembleSuperposition");
  sw->whichChild = SO_SWITCH_NONE;
  sw->removeAllChildren();
  sg.getcsSwitch()->whichChild = p_savedCS;
  p_overlay = false;
  getFW().getViewer().refreshRenderArea();
}

void EnsemblePropertyPanel::updateSelection()
{
  // Stepping the base trace yields to wx; a second selection must wait
  // until the first has finished changing the scene graph.
  if (p_updatingSelection) { p_selectTimer.StartOnce(30); return; }
  struct Guard {
    bool& active;
    explicit Guard(bool& value) : active(value) { active = true; }
    ~Guard() { active = false; }
  } guard(p_updatingSelection);
  Timed timed("updateSelection", (long)p_selection.size());
  const vector<int> requested = p_selection;
  const bool wasFocused = hasFocus();
  clearOverlay();
  p_fits.clear();
  if (p_key) p_key->DeleteAllItems();
  if (p_key) p_key->GetImageList(wxIMAGE_LIST_SMALL)->RemoveAll();
  if (p_selection.empty()) return;
  p_selRank = p_selection.front();
  // The note names the pose it describes, so it has to follow the selection
  // even when the steps below bail out.
  updateRefNote();
  string why;
  int frame = ScanPoint::frame(dynamic_cast<PropertyTask*>(getCalculation()),
                             "c" + std::to_string(p_selRank), why);
  if (frame < 0) return;
  processStep(frame);
  showPocket();
  if (wasFocused && !hasFocus()) return;
  if (requested != p_selection) { p_selectTimer.StartOnce(30); return; }
  if (p_selection.size() < 2) return;

  Timed rmsdTimed("updateSelection.superpose", (long)p_selection.size());
  const Geometry& ref = geometry(p_selRank);
  if (ref.xyz.empty()) return;
  // The receptor is identical in every pose and would dilute the ligand RMSD.
  const int nAtoms = (int)ref.elements.size();
  vector<char> fitAtom(nAtoms, 1);
  if (kind() == "Poses") {
    const vector<int> lig = ligandAtoms();
    if (!lig.empty()) {
      fitAtom.assign(nAtoms, 0);
      for (int i : lig) if (i >= 0 && i < nAtoms) fitAtom[i] = 1;
    }
  }
  vector<double> heavyRef;
  for (int i = 0; i < nAtoms; i++)
    if (fitAtom[i] && ref.elements[i] > 1)
      for (int k = 0; k < 3; k++) heavyRef.push_back(ref.xyz[3*i+k]);
  // All-hydrogen ensembles have no heavy atoms: fit all real atoms instead.
  const bool all = heavyRef.empty();
  if (all)
    for (int i = 0; i < nAtoms; i++)
      if (fitAtom[i])
        for (int k = 0; k < 3; k++) heavyRef.push_back(ref.xyz[3*i+k]);
  vector<int> identity(heavyRef.size()/3);
  for (size_t i = 0; i < identity.size(); i++) identity[i] = i;

  SGContainer& sg = getFW().getSceneGraph();
  SoSwitch *sw = sg.getPropertySwitch("EnsembleSuperposition");
  for (size_t m = 0; m < p_selection.size(); m++) {
    const int rank = p_selection[m];
    const Geometry& g = geometry(rank);
    if (g.elements != ref.elements) {
      clearOverlay();
      sw->removeAllChildren();
      p_fits.clear();
      p_key->DeleteAllItems();
      getFW().showMessage("Cannot align members with different atoms at matching indices.", true);
      return;
    }
    vector<double> heavy;
    for (int i = 0; i < nAtoms; i++)
      if (fitAtom[i] && (all || g.elements[i] > 1))
        for (int k = 0; k < 3; k++) heavy.push_back(g.xyz[3*i+k]);
    AtomAlignment fit;
    if (m != 0) fit = AtomMap::align(heavyRef, heavy, identity);
    vector<double> xyz = g.xyz;
    AtomMap::apply(fit, xyz);
    const wxColour c = memberColour(m);
    sw->addChild(molecule(g, xyz, &c));
    const wxString hex = c.GetAsString(wxC2S_HTML_SYNTAX);
    p_fits.push_back(std::string(wxString::Format("%d | %.8f | %s",
        rank, m == 0 ? 0.0 : fit.rmsdAfter, hex).utf8_str()));
    wxBitmap swatch(12, 12);
    wxMemoryDC dc(swatch);
    dc.SetBackground(wxBrush(c));
    dc.Clear();
    dc.SelectObject(wxNullBitmap);
    const int image = p_key->GetImageList(wxIMAGE_LIST_SMALL)->Add(swatch);
    long row = p_key->InsertItem(m, wxString::Format("%d", rank), -1);
    p_key->SetItem(row, 1, "", image);
    p_key->SetItem(row, 2, wxString::Format("%.4f", m == 0 ? 0.0 : fit.rmsdAfter));
  }
  p_savedCS = sg.getcsSwitch()->whichChild.getValue();
  sg.getcsSwitch()->whichChild = SO_SWITCH_NONE;
  sw->whichChild = SO_SWITCH_ALL;
  p_overlay = true;
  getFW().getViewer().refreshRenderArea();
}

vector<string> EnsemblePropertyPanel::superpositionRows() const { return p_fits; }

bool EnsemblePropertyPanel::makeThumbnail(int rank)
{
  if (p_thumbnails.count(rank)) return true;
  Timed timed("makeThumbnail", rank);
  const Geometry& g = geometry(rank);
  if (g.xyz.empty()) return false;
  SoSeparator *root = new SoSeparator;
  root->ref();
  SoOrthographicCamera *cam = new SoOrthographicCamera;
  if (!p_haveOrientation) {
    if (getFW().getViewer().getCamera())
      p_thumbOrientation = getFW().getViewer().getCamera()->orientation.getValue();
    p_haveOrientation = true;
  }
  cam->orientation = p_thumbOrientation;
  root->addChild(cam);
  // A pose's thumbnail is its ligand: the whole receptor
  // fills a 72 px image with the same grey ball for every pose.
  Geometry ligandOnly;
  const Geometry *shown = &g;
  const int n = (int)g.elements.size();
  const vector<int> lig = (kind() == "Poses") ? ligandAtoms() : vector<int>();
  if (!lig.empty() && (int)lig.size() < n) {
    vector<char> keep(n, 0);
    for (int i : lig) if (i >= 0 && i < n) keep[i] = 1;
    ligandOnly = g;
    for (int i = 0; i < n; i++) if (!keep[i]) ligandOnly.elements[i] = 0;
    ligandOnly.bonds.clear();
    for (const auto& b : g.bonds)
      if (b.first >= 0 && b.first < n && b.second >= 0 && b.second < n &&
          keep[b.first] && keep[b.second])
        ligandOnly.bonds.push_back(b);
    shown = &ligandOnly;
  }
  const bool pose = kind() == "Poses";
  // Offscreen scenes have no viewer headlight; shading separates overlapping atoms.
  if (pose) root->addChild(new SoDirectionalLight);
  root->addChild(molecule(*shown, g.xyz, NULL, pose));
  SbViewportRegion vp;
  vp.setWindowSize(SbVec2s(thumbWidth, thumbHeight));
  cam->viewAll(root, vp, 1.1f);
  // Reuse the context, as the existing calculation thumbnail renderer does.
  static SoOffscreenRenderer *renderer = new SoOffscreenRenderer(vp);
  renderer->setComponents(SoOffscreenRenderer::RGB);
  const SbColor& bg = getFW().getViewer().getBackgroundColor();
  renderer->setBackgroundColor(bg);
  for (int k = 0; k < 3; k++) p_thumbBg[k] = bg[k];
  ChemDisplay::FullQuality fullQuality;
  const bool ok = renderer->render(root) && renderer->getBuffer();
  if (ok) {
    wxImage image(thumbWidth, thumbHeight);
    const unsigned char *pixels = renderer->getBuffer();
    for (int y = 0; y < thumbHeight; y++)
      std::copy(pixels + 3*thumbWidth*(thumbHeight-1-y),
                pixels + 3*thumbWidth*(thumbHeight-y), image.GetData() + 3*thumbWidth*y);
    wxBitmap bitmap(image);
    p_thumbnails[rank] = bitmap;
    const int idx = p_images->Add(bitmap);
    p_imageIndex[rank] = idx;
    for (long row = 0; row < p_table->GetItemCount(); row++)
      if ((int)p_table->GetItemData(row) == rank) p_table->SetItemImage(row, idx);
  }
  root->unref();
  return ok;
}

// The timer keeps running slowly once all are made: the thumbnails are drawn
// on the viewer's background, and a later change of it would leave them on
// the old one (black thumbnails on a white viewer).
void EnsemblePropertyPanel::thumbnailBatch()
{
  if (!p_thumbnails.empty()) {
    const SbColor& bg = getFW().getViewer().getBackgroundColor();
    if (bg[0] != p_thumbBg[0] || bg[1] != p_thumbBg[1] || bg[2] != p_thumbBg[2]) {
      p_thumbnails.clear();
      p_imageIndex.clear();
      p_images->RemoveAll();
      addBlankImage();
      for (long row = 0; row < p_table->GetItemCount(); row++)
        p_table->SetItemImage(row, -1);
    }
  }
  int made = 0;
  for (const Member& m : p_members) {
    if (p_thumbnails.count(m.rank)) continue;
    if (!makeThumbnail(m.rank)) { p_thumbTimer.Stop(); return; }
    if (++made == 2) { p_thumbTimer.Start(20); return; }
  }
  p_thumbTimer.Start(500);
}

int EnsemblePropertyPanel::tableRowHeight() const
{
  wxRect r;
  return p_table->GetItemCount() > 0 && p_table->GetItemRect(0, r) ? r.height : 0;
}

vector<int> EnsemblePropertyPanel::thumbnailRanks() const
{
  vector<int> out;
  for (const auto& t : p_thumbnails) out.push_back(t.first);
  return out;
}

bool EnsemblePropertyPanel::exportPng(const string& path)
{
  for (const Member& m : p_members) if (!makeThumbnail(m.rank)) return false;
  const int rowHeight = 62;
  wxMemoryDC dc;
  dc.SetFont(p_table->GetFont());
  vector<int> widths = {86, 60, 160};
  if (p_population) widths.push_back(120);
  widths[2] = std::max(widths[2], dc.GetTextExtent(wxString::FromUTF8(p_deName.c_str())).x + 16);
  int patternWidth = 200;
  for (const Member& m : p_members)
    patternWidth = std::max(patternWidth, dc.GetTextExtent(wxString::FromUTF8(m.pattern.c_str())).x + 16);
  if (p_hasPatterns) widths.push_back(patternWidth);
  int width = 0;
  for (int w : widths) width += w;
  const int header = 32;
  wxBitmap bitmap(width, header + rowHeight * p_members.size());
  if (!bitmap.IsOk()) return false;
  dc.SelectObject(bitmap);
  dc.SetBackground(*wxWHITE_BRUSH);
  dc.Clear();
  dc.SetTextForeground(*wxBLACK);
  dc.SetPen(wxPen(wxColour(210,210,210)));
  vector<wxString> labels = {"Structure", "Rank", wxString::FromUTF8(p_deName.c_str())};
  if (p_population) labels.push_back("Population (%)");
  if (p_hasPatterns) labels.push_back(p_isSites ? "Environment" : "Coordination pattern");
  int x = 0;
  for (size_t i = 0; i < widths.size(); i++) {
    dc.DrawText(labels[i], x + 6, 7);
    x += widths[i];
  }
  int y = header;
  for (const Member& m : p_members) {
    dc.DrawLine(0, y, width, y);
    dc.DrawBitmap(p_thumbnails.at(m.rank), 5, y + 3);
    vector<wxString> text = {"", wxString::Format("%d", m.rank),
        wxString::Format("%.*f", decimals(), inUnit(m.de))};
    if (p_population) text.push_back(wxString::Format("%.1f", m.pop));
    text.push_back(wxString::FromUTF8(m.pattern.c_str()));
    x = widths[0];
    for (size_t i = 1; i < widths.size(); i++) {
      dc.DrawText(text[i], x + 6, y + (rowHeight - dc.GetCharHeight())/2);
      x += widths[i];
    }
    y += rowHeight;
  }
  dc.SelectObject(wxNullBitmap);
  return bitmap.SaveFile(wxString::FromUTF8(path.c_str()), wxBITMAP_TYPE_PNG);
}

bool EnsemblePropertyPanel::isVina(IPropCalculation *calc)
{
  // The code as well as the run type: a calculation stored without its run
  // type (an import, a script) is still a Vina one.
  TaskJob *job = dynamic_cast<TaskJob*>(calc);
  if (job && job->application() && job->application()->name() == "Vina")
    return true;
  ICalculation *ic = dynamic_cast<ICalculation*>(calc);
  return ic && ic->runtype().name() == "Docking (Vina)";
}

// The ligand as the docking split defines it (ES.Runtype.Docking.LigandAtoms,
// 1-based ranges); empty means the smallest molecule, as DockSplit takes it.
vector<int> EnsemblePropertyPanel::ligandAtoms()
{
  Timed timed("ligandAtoms");
  vector<int> out;
  ICalculation *ic = dynamic_cast<ICalculation*>(getCalculation());
  GUIValues *g = ic ? ic->guiparams() : 0;
  GUIValue *v = g ? g->get("ES.Runtype.Docking.LigandAtoms") : 0;
  string spec = v ? v->getValueAsString() : "";
  delete g;
  //  The deck the job ran carries the split ai.vina actually made
  //  (#| LIGAND_ATOMS=), which beats re-deriving it from the poses: a tight
  //  contact or a metal ion fuses the ligand into the receptor there (#1409).
  bool fromDeck = false;
  if (spec.empty() && ic) {
    if (!p_deckRead) {
      p_deckRead = true;
      std::unique_ptr<std::istream> in(ic->getDataFile(JCode::PRIMARY_INPUT));
      for (string line; in && std::getline(*in, line); )
        if (line.compare(0, 16, "#| LIGAND_ATOMS=") == 0) {
          p_deckLigand = line.substr(16);
          while (!p_deckLigand.empty() &&
                 (p_deckLigand.back() == '\r' || p_deckLigand.back() == ' '))
            p_deckLigand.erase(p_deckLigand.size() - 1);
          break;
        }
    }
    spec = p_deckLigand;
    fromDeck = !spec.empty();
  }
  if (p_members.empty()) return out;
  // The poses carry no residue names; the stored input fragment has them in
  // the job's atom order, which is what ai.vina split.  Without it (or when
  // its atoms differ, e.g. added protons) the element and size rules apply.
  const Geometry& geo = geometry(p_members.front().rank);
  const int n = (int)geo.elements.size();
  vector<DockSplitAtom> atoms(n);
  for (int i = 0; i < n && 3 * i + 2 < (int)geo.xyz.size(); i++) {
    atoms[i].element = TPerTab().atomicSymbol(geo.elements[i]);
    atoms[i].x = geo.xyz[3*i]; atoms[i].y = geo.xyz[3*i+1]; atoms[i].z = geo.xyz[3*i+2];
  }
  if (!p_inputRead) {
    p_inputRead = true;
    p_inputAtoms.clear();
    std::unique_ptr<Fragment> in(getCalculation() ? getCalculation()->fragment() : 0);
    for (int i = 0; in && i < in->numAtoms(); i++) {
      TAtm *at = in->atomRef(i);
      DockSplitAtom a;
      a.element = at->atomicSymbol();
      if (Residue *r = at->getResidue()) {
        a.resName = r->name();
        a.resNum = std::to_string(at->residueNumber());
        a.chain = string(1, r->chain());
      }
      p_inputAtoms.push_back(a);
    }
  }
  string why;
  if (p_inputAtoms.empty()) why = "the stored input fragment is unavailable";
  const bool resid = !p_inputAtoms.empty() && DockSplit::applyResidues(atoms, p_inputAtoms, &why);
  p_ligandRoute = fromDeck ? "stored deck"
                : !spec.empty() ? "stored field"
                : resid ? "residue-aware split"
                : "fallback (element and size rules): " + why;
  if (!resid && spec.empty())
    fprintf(stderr, "[panel] Poses ligand: no residues for the split, so it may differ "
            "from the molecule the job docked: %s\n", why.c_str());
  DockSplitResult r = DockSplit::split(atoms, spec);
  return r.ok ? r.ligand : out;
}

std::string EnsemblePropertyPanel::ligandInfo()
{
  p_ligandRoute.clear();
  const vector<int> lig = ligandAtoms();
  return "atoms=" + DockSplit::ranges(lig) + " route=" + p_ligandRoute;
}

void EnsemblePropertyPanel::setPocketView(bool on)
{
  p_thumbBg[0] = -1.f;   // redraw the thumbnails: ligand only, or whole
  p_pocket = on;
  p_pocketFragment = 0;  // the next showPocket applies the styles in full
  if (!on) {
    SGContainer& sg = getFW().getSceneGraph();
    Command *cmd = new DisplayAtomsCmd("DisplayAtoms", &sg);
    cmd->getParameter("all")->setBoolean(true);
    cmd->getParameter("show")->setBoolean(true);
    getFW().execute(cmd);
    for (int& c : p_pocketCounts) c = 0;
    p_pocketBonds[0] = p_pocketBonds[1] = 0;
    p_pocketFit = 0;
    getFW().getViewer().viewAll();
    getFW().getViewer().refreshRenderArea();
  } else {
    p_pocketFitted = false;
    showPocket();
  }
}

std::string EnsemblePropertyPanel::pocketInfo() const
{
  char buf[128];
  snprintf(buf, sizeof buf, "ligand=%d pocket=%d hidden=%d fit=%.1f bonds=%d/%d",
           p_pocketCounts[0], p_pocketCounts[1], p_pocketCounts[2], p_pocketFit,
           p_pocketBonds[0], p_pocketBonds[1]);
  return buf;
}

// The receptor's whole residues with any atom within pocketRadius of the
// ligand as sticks, the ligand as balls and sticks, the rest hidden: a
// 2000-atom receptor drawn in full hides the pose it surrounds.
void EnsemblePropertyPanel::showPocket()
{
  for (int& c : p_pocketCounts) c = 0;
  p_pocketBonds[0] = p_pocketBonds[1] = 0;
  if (!p_pocket || kind() != "Poses") return;
  Timed timed("showPocket");
  SGContainer& sg = getFW().getSceneGraph();
  SGFragment *frag = sg.getFragment();
  const int n = frag ? frag->numAtoms() : 0;
  const vector<int> lig = ligandAtoms();
  if (lig.empty() || (int)lig.size() >= n) return;
  vector<char> role(n, 0);   // 1 ligand, 2 pocket, 0 hidden
  for (int i : lig) if (i >= 0 && i < n) role[i] = 1;
  const double r2 = pocketRadius * pocketRadius;
  std::set<const void*> residues;
  std::unique_ptr<Timed> phase(new Timed("showPocket.residues", n));
  for (int a = 0; a < n; a++) {
    if (role[a] == 1) continue;
    const double *p = frag->atomRef(a)->coordinates();
    for (int l : lig) {
      if (l < 0 || l >= n) continue;
      const double *q = frag->atomRef(l)->coordinates();
      const double d = (p[0]-q[0])*(p[0]-q[0]) + (p[1]-q[1])*(p[1]-q[1]) +
                       (p[2]-q[2])*(p[2]-q[2]);
      if (d < r2) { role[a] = 2; break; }
    }
    if (role[a] == 2 && frag->atomRef(a)->getResidue())
      residues.insert(frag->atomRef(a)->getResidue());
  }
  for (int a = 0; a < n; a++)
    if (!role[a] && frag->atomRef(a)->getResidue() &&
        residues.count(frag->atomRef(a)->getResidue()))
      role[a] = 2;

  // A style or hide command acts only on the selected bonds, and a bond is
  // drawn by the display its own style names: with atoms alone selected the
  // bonds stayed in the old style and the pocket drew as bare atoms. A bond
  // goes with its atoms; one leaving a shown residue goes with the hidden part.
  phase.reset(new Timed("showPocket.bondRoles"));
  std::unique_ptr<vector<TBond*> > allBonds(frag->bonds());
  vector<char> bondRole(allBonds->size(), 0);
  for (size_t b = 0; b < allBonds->size(); b++) {
    const int i = (*allBonds)[b]->atom1()->index(), j = (*allBonds)[b]->atom2()->index();
    if (i >= 0 && i < n && j >= 0 && j < n && role[i] == role[j]) bondRole[b] = role[i];
  }
  for (int a = 0; a < n; a++)
    p_pocketCounts[role[a] == 1 ? 0 : role[a] == 2 ? 1 : 2]++;
  auto selectRole = [&](int which) {
    frag->m_atomHighLight.clear();
    frag->m_bondHighLight.clear();
    for (int a = 0; a < n; a++)
      if (which < 0 ? role[a] != 0 : role[a] == which) frag->m_atomHighLight.push_back(a);
    for (size_t b = 0; b < bondRole.size(); b++)
      if (which < 0 ? bondRole[b] != 0 : bondRole[b] == which)
        frag->m_bondHighLight.push_back((int)b);
  };
  auto style = [&](DisplayStyle::Style st, const string& name) {
    const string s = DisplayStyle::fromStyle(st);
    DisplayDescriptor dd(name, s, "Element");
    dd.setColorScheme(dd.getDefaultColorScheme(s));
    Command *cmd = new CSStyleCmd("Style", (Receiver*)&sg);
    cmd->getParameter("descriptor")->setString(dd.toString());
    cmd->getParameter("all")->setBoolean(false);
    getFW().execute(cmd);
  };
  // Stepping to the next pose moves the ligand inside the same pocket, so
  // the same atoms stay shown in the same styles: redrawing them all again
  // is a second per step on a protein, and nothing changes (#966).
  const bool same = frag == p_pocketFragment && role == p_pocketRole &&
                    bondRole == p_pocketBondRole;
  if (!same) {
    // One command, not two: showing exactly the pocket and the ligand hides
    // the rest of the receptor in the same pass.
    phase.reset(new Timed("showPocket.showShown"));
    selectRole(-1);
    Command *show = new DisplayAtomsCmd("DisplayAtoms", &sg);
    show->getParameter("selected")->setBoolean(false);
    getFW().execute(show);
    phase.reset(new Timed("showPocket.stylePocket"));
    selectRole(2);
    style(DisplayStyle::STICK, "Pocket");
    phase.reset(new Timed("showPocket.styleLigand"));
    selectRole(1);
    style(DisplayStyle::BALLSTICK, "Ligand");
    p_pocketFragment = frag;
    p_pocketRole = role;
    p_pocketBondRole = bondRole;
  }
  //  The roles were selected only to style them; the styling drew the last
  //  one selected, so the cleared selection has to be drawn too.
  frag->m_atomHighLight.clear();
  frag->m_bondHighLight.clear();
  publishSelection();
  p_pocketBonds[0] = p_pocketBonds[1] = 0;
  {
    for (const TBond *b : *allBonds) {
      const DisplayStyle ds = b->displayStyle();
      if (!ds.isDisplayed()) continue;
      if (ds.getName() == "Ligand") p_pocketBonds[0]++;
      else if (ds.getName() == "Pocket") p_pocketBonds[1]++;
    }
  }
  phase.reset(new Timed("showPocket.fixAllNubs"));
  sg.fixAllNubs();
  phase.reset();
  // Frame once per switch-on, so stepping through poses keeps the user's zoom.
  if (!p_pocketFitted) {
    vector<const double*> shown;
    for (int a = 0; a < n; a++)
      if (role[a]) shown.push_back(frag->atomRef(a)->coordinates());
    fitPocketCamera(shown);
    p_pocketFitted = true;
  }
  getFW().getViewer().refreshRenderArea();
}

// viewAll() frames hidden atoms too, so the pocket would stay a speck in the
// middle of the whole receptor. Frame the shown atoms and the search box.
void EnsemblePropertyPanel::fitPocketCamera(const vector<const double*>& atoms)
{
  Timed timed("fitPocketCamera", (long)atoms.size());
  SGViewer& viewer = getFW().getViewer();
  SoCamera *cam = viewer.getCamera();
  if (!cam || atoms.empty()) return;
  SbBox3f bbox;
  for (const double *p : atoms) bbox.extendBy(SbVec3f((float)p[0], (float)p[1], (float)p[2]));
  float ax, ay, az;
  bbox.getSize(ax, ay, az);
  SoSwitch *sw = getFW().getSceneGraph().getPropertySwitch("VinaSearchBox");
  if (sw && sw->whichChild.getValue() != SO_SWITCH_NONE) {
    SoGetBoundingBoxAction bba(viewer.getViewportRegion());
    bba.apply(sw);
    if (!bba.getBoundingBox().isEmpty()) bbox.extendBy(bba.getBoundingBox());
  }
  p_pocketFit = fitCameraToBox(viewer, bbox);
  if (panelTiming()) {
    const SbVec3f pos = cam->position.getValue();
    fprintf(stderr, "[panel-timing] fit atoms=%.1fx%.1fx%.1f framed=%.1f "
            "pos=%.1f,%.1f,%.1f\n", ax, ay, az, p_pocketFit, pos[0], pos[1], pos[2]);
    fflush(stderr);
  }
}

// ---- RMSD to the input and contacting residues (#1294) -------------------

namespace {
// The deck's box is what the run searched; before a launch the stored settings are.
ResidueContacts::Box searchBox(ICalculation *ic)
{
  ResidueContacts::Box box;
  static const char *const keys[6] = {"center_x", "center_y", "center_z",
                                      "size_x", "size_y", "size_z"};
  double v[6];
  int found = 0;
  std::unique_ptr<std::istream> in(ic->getDataFile(JCode::PRIMARY_INPUT));
  if (in) for (string line; std::getline(*in, line); )
    for (int k = 0; k < 6; k++)
      if (line.compare(0, strlen(keys[k]), keys[k]) == 0 && line.find('=') != string::npos) {
        v[k] = atof(line.c_str() + line.find('=') + 1);
        found |= 1 << k;
      }
  if (found != 63) {
    std::unique_ptr<GUIValues> g(ic->guiparams());
    auto num = [&](const char *key, double& out) {
      GUIValue *x = g ? g->get(string("ES.Runtype.Vina.") + key) : 0;
      if (!x || x->getValueAsString().empty()) return false;
      out = atof(x->getValueAsString().c_str());
      return true;
    };
    GUIValue *autoBox = g ? g->get("ES.Runtype.Vina.BoxAuto") : 0;
    const bool manual = autoBox && autoBox->getValueAsString() == "0";
    found = 0;
    static const char *const names[6] = {"BoxCenterX", "BoxCenterY", "BoxCenterZ",
                                         "BoxSizeX", "BoxSizeY", "BoxSizeZ"};
    if (manual)
      for (int k = 0; k < 6; k++) if (num(names[k], v[k])) found |= 1 << k;
  }
  if (found == 63) {
    box.valid = true;
    for (int k = 0; k < 3; k++) { box.centre[k] = v[k]; box.size[k] = v[k + 3]; }
  }
  return box;
}
}

// Fetched once: the input fragment is a data-server round trip (see geometry()).
void EnsemblePropertyPanel::ensureReference()
{
  if (p_refReady) return;
  p_refReady = true;
  p_ref = ResidueContacts::Reference();
  p_inElements.clear(); p_inXyz.clear(); p_inResidueOf.clear(); p_inResidues.clear();
  p_inNames.clear(); p_inBonds.clear();
  p_multiChain = false;
  if (p_members.empty()) { p_ref.why = "the pose and the input structure do not have matching atoms"; return; }
  ICalculation *ic = dynamic_cast<ICalculation*>(getCalculation());
  std::unique_ptr<Fragment> in(getCalculation()->fragment());
  if (in) {
    std::map<const Residue*, int> index;
    std::set<char> chains;
    for (int i = 0; i < in->numAtoms(); i++) {
      const TAtm *a = in->atomRef(i);
      p_inElements.push_back(a->atomicNumber());
      string nm = a->atomName();
      nm.erase(std::remove(nm.begin(), nm.end(), ' '), nm.end());
      p_inNames.push_back(nm);
      for (int k = 0; k < 3; k++) p_inXyz.push_back(a->coordinates()[k]);
      const Residue *r = a->getResidue();
      int ri = -1;
      if (r) {
        auto f = index.find(r);
        if (f == index.end()) {
          ResidueContacts::Residue x;
          x.name = r->name();
          while (!x.name.empty() && x.name.back() == ' ') x.name.pop_back();
          x.number = r->number(); x.chain = r->chain();
          chains.insert(x.chain);
          f = index.insert(std::make_pair(r, (int)p_inResidues.size())).first;
          p_inResidues.push_back(x);
        }
        ri = f->second;
      }
      p_inResidueOf.push_back(ri);
    }
    p_multiChain = chains.size() > 1;
    std::unique_ptr<IBondList> bl(in->bondIndices());
    for (size_t b = 0; bl && b < bl->mnumBonds; b++) {
      ResidueContacts::LigandBond lb;
      lb.i = bl->matomIndices[2*b]; lb.j = bl->matomIndices[2*b+1]; lb.order = bl->mbondOrders[b];
      p_inBonds.push_back(lb);
    }
  }
  const Geometry& pose = geometry(p_members.front().rank);
  p_ref = ResidueContacts::inputReference(ic ? searchBox(ic) : ResidueContacts::Box(),
                                          p_inElements, p_inXyz, pose.elements, ligandAtoms());
  if (!p_ref.ok && p_ref.atoms.empty() && p_ref.why.empty())
    p_ref.why = "the pose and the input structure do not have matching atoms";
}

static const char *const kEmDash = "\xe2\x80\x94";

string EnsemblePropertyPanel::rmsdCell(int rank)
{
  ensureReference();
  if (!p_ref.ok) return kEmDash;
  char buf[32];
  snprintf(buf, sizeof buf, "%.2f", ResidueContacts::rmsdInPlace(p_ref, geometry(rank).xyz, p_inXyz));
  return buf;
}

string EnsemblePropertyPanel::rmsdTip(int rank)
{
  ensureReference();
  if (!p_ref.ok) return p_ref.why;
  return "Heavy atoms of the ligand, measured in place in the receptor frame with no "
         "fitting, against the input structure. Atom order as docked; no symmetry "
         "correction, so a symmetric ring flip reads higher than it is.";
}

const ResidueContacts::Result& EnsemblePropertyPanel::contactsFor(int rank)
{
  auto f = p_contacts.find(rank);
  if (f != p_contacts.end()) return f->second;
  ensureReference();
  ResidueContacts::Result r;
  const Geometry& g = geometry(rank);
  if (g.elements == p_inElements) {
    // Charges from the stored bonding, as the stored fragment carries no formal charge.
    const vector<int> lig = ligandAtoms();
    const ResidueContacts::Charges ch = ResidueContacts::makeCharges(
        g.elements, p_inNames, p_inResidueOf, p_inResidues, lig, p_inBonds);
    r = ResidueContacts::ligandContactsAddingH(g.elements, g.xyz, p_inResidueOf, p_inResidues,
          p_inNames, lig, HydrogenBondsCmd::maxDistance(), HydrogenBondsCmd::maxAngle(),
          ResidueContacts::kDistance, &ch, &p_inBonds);
  }
  return p_contacts[rank] = r;
}

std::vector<string> EnsemblePropertyPanel::contactTokens(int rank)
{
  const ResidueContacts::Result& r = contactsFor(rank);
  std::vector<string> out;
  for (const ResidueContacts::Contact& c : r.shown) {
    string t;
    if (p_multiChain && c.residue.chain != ' ') t = string(1, c.residue.chain) + ":";
    t += c.residue.name + std::to_string(c.residue.number) + (c.hbond ? "*" : "") +
         (c.saltBridge ? "+" : "") + (c.saltBridgeUnjudged ? "?" : "") +
         (c.piStack ? "=" : "") + (c.cationPi ? "^" : "") + (c.halogen ? "x" : "");
    out.push_back(t);
  }
  return out;
}

//  The width the user drags the Contacts column to is kept for the rest of
//  the session: a pose table is opened again and again (#1418).
int EnsemblePropertyPanel::s_contactWidth = 0;

string EnsemblePropertyPanel::contactCell(int rank)
{
  const ResidueContacts::Result& r = contactsFor(rank);
  if (!r.residueNote.empty()) return kEmDash;
  string out;
  for (const string& t : contactTokens(rank)) {
    if (!out.empty()) out += " ";
    out += t;
  }
  return out;
}

//  The list is longer than any sensible column, so the cell is cut to the
//  width the column has now and says how many residues it left out: cut in
//  the middle of a residue name it told the reader neither (#1418).
string EnsemblePropertyPanel::contactCellFitted(int rank)
{
  const ResidueContacts::Result& r = contactsFor(rank);
  if (!r.residueNote.empty()) return kEmDash;
  const std::vector<string> tok = contactTokens(rank);
  if (tok.empty()) return string();
  const int avail = p_table->GetColumnWidth(p_contactCol) - FromDIP(14);
  if (avail <= 0) return contactCell(rank);
  string out;
  for (size_t keep = tok.size(); keep > 0; --keep) {
    out.clear();
    for (size_t i = 0; i < keep; ++i) {
      if (i) out += " ";
      out += tok[i];
    }
    if (keep < tok.size()) out += " +" + std::to_string(tok.size() - keep);
    if (p_table->GetTextExtent(wxString::FromUTF8(out.c_str())).x <= avail) return out;
  }
  //  Not even one residue and its "+n" fit: the count alone still says there
  //  is a list, and the tooltip has it.
  return "+" + std::to_string(tok.size());
}

void EnsemblePropertyPanel::refitContacts()
{
  if (p_contactCol < 0 || !p_table) return;
  for (long row = 0; row < p_table->GetItemCount(); ++row)
    p_table->SetItem(row, p_contactCol,
                     wxString::FromUTF8(contactCellFitted((int)p_table->GetItemData(row)).c_str()));
}

void EnsemblePropertyPanel::OnColumnDrag(wxListEvent& event)
{
  event.Skip();
  if (event.GetColumn() != p_contactCol) return;
  //  The width the user chose is kept for the next pose table of this session.
  CallAfter([this]() {
    s_contactWidth = p_table->GetColumnWidth(p_contactCol);
    refitContacts();
  });
}

string EnsemblePropertyPanel::contactCellInfo()
{
  if (p_contactCol < 0) return "col=0";
  string out = "col=" + std::to_string(p_table->GetColumnWidth(p_contactCol));
  for (long row = 0; row < p_table->GetItemCount(); ++row) {
    const int rank = (int)p_table->GetItemData(row);
    out += " ; " + std::to_string(rank) + " " + contactCellFitted(rank);
  }
  return out;
}

string EnsemblePropertyPanel::contactStatus(int rank)
{
  const ResidueContacts::Result& r = contactsFor(rank);
  // The hydrogen and salt-bridge legends would read as the reason for an empty
  // list; with no residues at all they are beside the point (#1414).
  if (!r.residueNote.empty())
    return "no residue could be named: " + r.residueNote;
  string s = "labelled=" + std::to_string(r.shown.size()) + " of " +
             std::to_string(r.total) + " contacting";
  const string legend = ResidueContacts::hydrogenLegend(r);
  if (!legend.empty()) s += "; " + legend;
  const string sbLegend = ResidueContacts::saltBridgeLegend(r);
  if (!sbLegend.empty()) s += "; " + sbLegend;
  const string ringLegend = ResidueContacts::ringLegend(r);
  if (!ringLegend.empty()) s += "; " + ringLegend;
  return s;
}

string EnsemblePropertyPanel::rmsdInfo()
{
  ensureReference();
  string out = string("reference=") + (p_ref.ok ? "yes" : "no");
  out += " why=" + (p_ref.ok ? string("in place, no symmetry correction") : p_ref.why);
  out += " heavy=" + std::to_string(p_ref.atoms.size());
  if (!p_members.empty()) {
    int first = p_members.front().rank;
    for (const Member& m : p_members) first = std::min(first, m.rank);
    out += " pose1=" + rmsdCell(first);
  }
  for (const Member& m : p_members)
    out += " ; " + std::to_string(m.rank) + " " + rmsdCell(m.rank);
  return out;
}

string EnsemblePropertyPanel::contactInfo(int rank)
{
  const ResidueContacts::Result& r = contactsFor(rank);
  int hb = 0, sb = 0, pp = 0, cp = 0, xb = 0;
  for (const ResidueContacts::Contact& c : r.shown) {
    hb += c.hbond; sb += c.saltBridge;
    pp += c.piStack; cp += c.cationPi; xb += c.halogen;
  }
  const bool rings = r.rings == ResidueContacts::Rings::Judged;
  char dmin[32];
  snprintf(dmin, sizeof dmin, "%.2f", r.saltBridgeMin);
  return "rank=" + std::to_string(rank) + " " + contactStatus(rank) + " hbonds=" +
         std::to_string(hb) + " hydrogens=" + ResidueContacts::hydrogensWord(r) +
         " saltbridges=" + (r.saltBridges == ResidueContacts::SaltBridges::Judged
                            ? std::to_string(sb) : string("unjudged")) +
         " sbmin=" + (r.saltBridgeMin < 0 ? string("none") : string(dmin)) +
         " pistack=" + (rings ? std::to_string(pp) : string("unjudged")) +
         " cationpi=" + (rings ? std::to_string(cp) : string("unjudged")) +
         " halogen=" + (rings ? std::to_string(xb) : string("unjudged")) +
         " residues=" + contactCell(rank);
}

string EnsemblePropertyPanel::refNoteText() const
{
  // Wrap() rewrites a label with the line breaks it chose; a script hook
  // answers on one line, so they come back out and the lines are joined.
  string out;
  for (const wxStaticText *line : p_refLines) {
    if (!line->IsShown()) continue;
    string t(line->GetLabel().utf8_str());
    std::replace(t.begin(), t.end(), '\n', ' ');
    if (!out.empty()) out += " | ";
    out += t;
  }
  return out;
}

string EnsemblePropertyPanel::refNoteTips() const
{
  string out;
  for (const wxStaticText *line : p_refLines) {
    if (!line->IsShown()) continue;
    string label(line->GetLabel().utf8_str());
    const size_t colon = label.find(':');
    if (colon != string::npos) label.erase(colon);
    string tip(line->GetToolTipText().utf8_str());
    std::replace(tip.begin(), tip.end(), '\n', ' ');
    if (!out.empty()) out += " | ";
    out += label + "=" + tip;
  }
  return out;
}

//  A dock column is narrow: the notes wrap to it rather than widen it.
void EnsemblePropertyPanel::wrapNotes()
{
  const int width = std::max(FromDIP(260), GetClientSize().x - 16);
  if (p_intro) {
    p_intro->SetLabel("Compare structures and choose members for further "
                      "calculations.");
    p_intro->Wrap(width);
  }
  if (p_poseNote) {
    p_poseNote->SetLabel(wxString::FromUTF8(poseNote().c_str()));
    p_poseNote->Wrap(width);
  }
  updateRefNote();   //  its lines wrap to the pane too
}


void EnsemblePropertyPanel::updateRefNote()
{
  if (!p_refNoteBox || p_members.empty()) return;
  ensureReference();
  const int rank = p_selRank > 0 ? p_selRank : p_members.front().rank;
  const ResidueContacts::Result& r = contactsFor(rank);

  // One labelled line per fact, its explanation in that line's tooltip: as a
  // single paragraph the count, the legend and three caveats could not be told
  // apart in a dock-wide column (#1417).
  std::vector<std::pair<string, string> > lines;   // label + text, tooltip
  if (p_ref.ok)
    lines.push_back(std::make_pair(
        string("RMSD to input: in place, no symmetry correction"),
        string("Measured where the poses lie, atom order as docked: they are not "
               "re-aligned first. There is no symmetry correction, so a flip of a "
               "symmetric group reads higher than it is.")));
  else
    lines.push_back(std::make_pair(string("RMSD to input: not shown"),
                                   "No reference structure: " + p_ref.why + "."));

  //  Which ligand the numbers below are about.  Said only when it had to be
  //  guessed from the poses: the contacts, the RMSD and the pocket view all
  //  rest on that guess, and it used to be reported on stderr alone (#1409).
  if (p_ligandRoute.empty()) (void)ligandAtoms();
  if (p_ligandRoute.compare(0, 8, "fallback") == 0)
    lines.push_back(std::make_pair(
        string("Ligand: guessed from the poses, not taken from the run"),
        "The run's own ligand atoms could not be read, so the ligand was "
        "identified by element and size and may not be the molecule that was "
        "docked. Give the ligand atoms in the docking run type details to "
        "settle it."));

  const string pose = "Contacts of pose " + std::to_string(rank) + ": ";
  if (!r.residueNote.empty()) {
    lines.push_back(std::make_pair(pose + "no residue could be named",
                                   "No residue could be named: " + r.residueNote + "."));
  } else {
    lines.push_back(std::make_pair(
        pose + std::to_string(r.shown.size()) + " of " + std::to_string(r.total) +
        " labelled",
        "Receptor residues with a ligand heavy atom within 4.5 Å; the most "
        "contacting " + std::to_string(ResidueContacts::kMax) + " are labelled."));
    lines.push_back(std::make_pair(
        string("Marks: * hydrogen bond, + salt bridge, = pi stack, ^ cation-pi, "
               "x halogen bond, ? not judged"),
        "A salt bridge is a charged ligand atom within " +
        std::to_string((int)ResidueContacts::kSaltBridgeDistance) +
        " A of an opposite formal charge on the residue; ? marks a residue whose "
        "charge could not be assigned.  = is two aromatic rings face to face or "
        "edge to face, ^ a cation over a ring face, x a C-X...O/N/S along the "
        "halogen's axis."));
    const string hyd = ResidueContacts::hydrogenShort(r);
    if (!hyd.empty())
      lines.push_back(std::make_pair("Hydrogens: " + hyd,
                                     ResidueContacts::hydrogenLegend(r) + "."));
    const string rings = ResidueContacts::ringShort(r);
    if (!rings.empty())
      lines.push_back(std::make_pair("Rings: " + rings,
                                     ResidueContacts::ringLegend(r) + "."));
    const string salt = ResidueContacts::saltBridgeShort(r);
    if (!salt.empty())
      lines.push_back(std::make_pair("Salt bridges: " + salt,
                                     ResidueContacts::saltBridgeLegend(r) + "."));
  }

  const int width = std::max(FromDIP(260), GetClientSize().x - 20);
  for (size_t i = 0; i < lines.size(); ++i) {
    if (i >= p_refLines.size()) {
      p_refLines.push_back(new wxStaticText(this, wxID_ANY, ""));
      p_refNoteBox->Add(p_refLines.back(), 0, wxEXPAND | wxTOP, 1);
    }
    wxStaticText *line = p_refLines[i];
    line->SetLabel(wxString::FromUTF8(lines[i].first.c_str()));
    line->SetToolTip(wxString::FromUTF8(lines[i].second.c_str()));
    line->Wrap(width);
    line->Show();
  }
  //  A caveat that no longer applies is hidden, not left as an empty line.
  for (size_t i = lines.size(); i < p_refLines.size(); ++i) p_refLines[i]->Hide();
  Layout();
}

void EnsemblePropertyPanel::OnTableMotion(wxMouseEvent& event)
{
  event.Skip();
  int flags = 0;
  long col = -1;
  wxWindow *over = dynamic_cast<wxWindow*>(event.GetEventObject());
  if (!over) return;
  const long row = p_table->HitTest(p_table->ScreenToClient(over->ClientToScreen(event.GetPosition())),
                                    flags, &col);
  string tip;
  if (row >= 0 && col >= 0) {
    const int rank = (int)p_table->GetItemData(row);
    if (col == p_rmsdCol) tip = rmsdTip(rank);
    else if (col == p_contactCol)
      tip = "Receptor residues with a ligand heavy atom within 4.5 Å, most contacts first, at most " +
            std::to_string(ResidueContacts::kMax) + ". * = hydrogen bond, + = salt bridge (within 4.0 Å of an opposite formal charge), = pi stack, ^ cation-pi, x halogen bond, ? = salt bridge not judged (no charge assignment). " +
            contactStatus(rank) + "\n" + contactCell(rank);
  }
  over->SetToolTip(wxString::FromUTF8(tip.c_str()));
}
