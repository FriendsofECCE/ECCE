#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include "util/Filesystem.H"
#include "wxgui/ExportFileDialog.H"
#include "wxgui/EnergyUnitPref.H"
#include <fstream>
#include <sstream>
#include <atomic>

#include <unistd.h>

#include <wx/app.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/checklst.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/gauge.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/timer.h>
#include <wx/utils.h>

#include "util/BackgroundWork.H"
#include "util/Ecce.H"
#include "util/Spawn.H"
#include "util/EcceURL.H"
#include "util/MdAnalysisRun.H"
#include "util/SFile.H"
#include "dsm/IPropCalculation.H"
#include "dsm/JCode.H"
#include "dsm/MdTask.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/TaskJob.H"
#include "inv/ChemKit/ChemColor.H"
#include "viz/SGFragment.H"
#include "wxviz/WxVizToolFW.H"
#include "DisplacementColour.H"
#include "XYPlotCanvas.H"

#include "GmxAnalysisPanel.H"

namespace {

const wxWindowID ID_ANALYSIS = wxNewId();
const wxWindowID ID_RUN = wxNewId();
const wxWindowID ID_ADD = wxNewId();
const wxWindowID ID_EXPORT = wxNewId();
const wxWindowID ID_SHOW = wxNewId();
const wxWindowID ID_COLOUR = wxNewId();

//  Choice order of the Analysis control, and the CLI's names for them.
const char *KEYS[] = { "rdf", "energy", "rms", "rmsf", "gyrate", "density", "hbond", "residence", "conductivity",
                       "viscosity", "elastic", "heat", "chains" };
const char *LABELS[] = { "Radial distribution g(r)", "Energy terms",
                         "RMSD from the start",
                         "RMSF per atom or residue", "Radius of gyration",
                         "Density profile", "Hydrogen bonds",
                         "Residence time in a shell",
                         "Ionic conductivity", "Viscosity", "Elastic constants", "Thermal conductivity",
                         "Chain size: Rg and end-to-end distance" };
const int NKEYS = 13;

//  Not GROMACS: the code's own <code>.mdsystem lists what it has (#1484).
bool offerOf(IPropCalculation *calc, MdAnalysisRun::Offer& offer)
{
  TaskJob *job = dynamic_cast<TaskJob*>(calc);
  const JCode *code = job ? job->application() : 0;
  return code && MdAnalysisRun::offer(code->name(), offer);
}

enum { JOB_GROUPS, JOB_TERMS, JOB_RUN };

wxString U(const std::string& s) { return wxString::FromUTF8(s.c_str()); }
std::string S(const wxString& w) { return std::string(w.ToUTF8()); }

double num(const MiniJson& v)
{
  return v.type() == MiniJson::Number ? atof(v.str().c_str()) : NAN;
}

std::string fmt(double v)
{
  if (std::isnan(v)) return "-";
  char b[40];
  snprintf(b, sizeof b, "%.6g", v);
  return b;
}

}  // namespace

struct GmxAnalysisPanel::Job {
  std::vector<std::string> argv;
  std::string out;
  int status = -1;
  int kind = JOB_RUN;
  std::atomic<bool> done{false};    // set last
};

IMPLEMENT_DYNAMIC_CLASS(GmxAnalysisPanel, VizPropertyPanel)

GmxAnalysisPanel::GmxAnalysisPanel()
  : VizPropertyPanel(), p_analysis(0), p_ownKeys(0), p_offered(false), p_rmaxLabel(0), p_binLabel(0), p_timeLabel(0), p_toLabel(0), p_fields(0), p_ref(0), p_sel(0), p_group(0),
    p_rmax(0), p_bin(0), p_slices(0), p_begin(0), p_end(0), p_distance(0), p_angle(0), p_axis(0), p_dens(0),
    p_show(0), p_per(0), p_against(0), p_againstText(0), p_colour(0), p_terms(0), p_run(0), p_add(0), p_tstar(0), p_tstarLabel(0), p_qRef(0), p_qSel(0), p_qLabel(0), p_qLabel2(0), p_adding(false), p_export(0), p_plot(0), p_table(0), p_results(0),
    p_status(0), p_showLabel(0), p_gauge(0), p_haveResult(false), p_started(0),
    p_painted(false), p_savedBinding(0)
{
}

GmxAnalysisPanel::GmxAnalysisPanel(IPropCalculation *calculation, wxWindow *parent,
        wxWindowID id, const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
  : GmxAnalysisPanel()
{
  Create(calculation, parent, id, pos, size, style, name);
}

GmxAnalysisPanel::~GmxAnalysisPanel()
{
  if (p_timer) p_timer->Stop();
  std::error_code ec;
  if (!p_scratch.empty()) ecce::fs::remove_all(p_scratch, ec);
}

bool GmxAnalysisPanel::Create(IPropCalculation *calculation, wxWindow *parent,
        wxWindowID id, const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
{
  if (!VizPropertyPanel::Create(calculation, parent, id, pos, size, style, name)) {
    wxFAIL_MSG( wxT("GmxAnalysisPanel creation failed") );
    return false;
  }
  build();
  return true;
}

bool GmxAnalysisPanel::isRelevant(IPropCalculation *propCalc) const
{
  MdTask *md = dynamic_cast<MdTask*>(propCalc);
  MdAnalysisRun::Offer offer;
  return (md && md->getApplicationType() == ResourceDescriptor::AT_GROMACS) ||
         offerOf(propCalc, offer);
}

void GmxAnalysisPanel::build()
{
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  SetSizer(top);
  const int MID = wxALIGN_CENTER_VERTICAL;

  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(new wxStaticText(this, wxID_ANY, "Analysis:"), 0, MID | wxRIGHT, 4);
  wxArrayString labels;
  p_offered = offerOf(getCalculation(), p_offer);
  for (int i = 0; i < NKEYS; i++) {
    const std::string key = KEYS[i];
    if (p_offered && !p_offer.offers(key)) continue;
    p_keys.push_back(key);
    labels.Add(LABELS[i]);
  }
  p_ownKeys = p_keys.size();
  p_analysis = new wxChoice(this, ID_ANALYSIS, wxDefaultPosition, wxDefaultSize, labels);
  p_analysis->SetSelection(0);
  row->Add(p_analysis, 0, MID);
  top->Add(row, 0, wxALL, 4);

  //  Every parameter has a row; showFields() shows those of the analysis.
  p_fields = new wxFlexGridSizer(2, 4, 6);
  p_fields->AddGrowableCol(1);
  auto label = [this](const char *text) {
    wxStaticText *t = new wxStaticText(this, wxID_ANY, text);
    p_fields->Add(t, 0, wxALIGN_CENTER_VERTICAL);
    return t;
  };
  const wxString selTip = "Atoms by molecule, residue, element or atom name, for "
      "example residue:NA, element:O or residue:SOL & element:O (both must hold). "
      "Several names: element:Na,K.";
  label("Reference:");
  p_ref = new wxComboBox(this, wxID_ANY);
  p_ref->SetToolTip(selTip);
  p_fields->Add(p_ref, 1, wxEXPAND);
  label("Selection:");
  p_sel = new wxComboBox(this, wxID_ANY);
  p_sel->SetToolTip(selTip);
  p_fields->Add(p_sel, 1, wxEXPAND);
  label("Group:");
  p_group = new wxComboBox(this, wxID_ANY);
  p_group->SetToolTip(selTip);
  p_fields->Add(p_group, 1, wxEXPAND);
  //  Small fields share a row, so the plot keeps its height in a dock.
  const wxSize NUM(70, -1);
  p_rmaxLabel = label("Cut-off (nm):");
  wxBoxSizer *rdfRow = new wxBoxSizer(wxHORIZONTAL);
  p_rmax = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, NUM);
  p_rmax->SetToolTip("Largest distance of g(r); empty: half the shortest box edge.");
  rdfRow->Add(p_rmax, 0, MID | wxRIGHT, 8);
  p_binLabel = new wxStaticText(this, wxID_ANY, "Bin width (nm):");
  rdfRow->Add(p_binLabel, 0, MID | wxRIGHT, 4);
  p_bin = new wxTextCtrl(this, wxID_ANY, "0.002", wxDefaultPosition, NUM);
  rdfRow->Add(p_bin, 0, MID | wxRIGHT, 8);
  p_tstarLabel = new wxStaticText(this, wxID_ANY, "t* (ps):");
  rdfRow->Add(p_tstarLabel, 0, MID | wxRIGHT, 4);
  p_tstar = new wxTextCtrl(this, wxID_ANY, "0", wxDefaultPosition, NUM);
  p_tstar->SetToolTip("An absence from the shell of up to t* ps does not end a stay (Impey et al. use 2 ps); 0: any absence ends it.");
  rdfRow->Add(p_tstar, 0, MID);
  p_qLabel = new wxStaticText(this, wxID_ANY, "Charge of cations (e):");
  rdfRow->Add(p_qLabel, 0, MID | wxRIGHT, 4);
  p_qRef = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, NUM);
  p_qRef->SetToolTip("Empty: the charge of an ion is the sum over its atoms in the topology of the run, rounded to a whole number. Type it when the run does not say.");
  rdfRow->Add(p_qRef, 0, MID | wxRIGHT, 8);
  p_qLabel2 = new wxStaticText(this, wxID_ANY, "anions (e):");
  rdfRow->Add(p_qLabel2, 0, MID | wxRIGHT, 4);
  p_qSel = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, NUM);
  p_qSel->SetToolTip("Empty: from the topology of the run, as for the cations.");
  rdfRow->Add(p_qSel, 0, MID);
  p_fields->Add(rdfRow, 0);
  label("Axis:");
  wxBoxSizer *densRow = new wxBoxSizer(wxHORIZONTAL);
  wxArrayString axes;
  axes.Add("x");
  axes.Add("y");
  axes.Add("z");
  p_axis = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, axes);
  p_axis->SetSelection(2);
  densRow->Add(p_axis, 0, MID | wxRIGHT, 8);
  densRow->Add(new wxStaticText(this, wxID_ANY, "Slices:"), 0, MID | wxRIGHT, 4);
  p_slices = new wxTextCtrl(this, wxID_ANY, "50", wxDefaultPosition, NUM);
  densRow->Add(p_slices, 0, MID | wxRIGHT, 8);
  wxArrayString dens;
  dens.Add("number");
  dens.Add("mass");
  if (!p_offered) dens.Add("charge");
  p_dens = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, dens);
  p_dens->SetSelection(0);
  p_dens->Bind(wxEVT_CHOICE, [this](wxCommandEvent& e) { updateRun(); e.Skip(); });
  p_dens->SetToolTip(p_offered ? U("Number density or mass density")
      : U("Number density (nm⁻³), mass density (kg m⁻³) or charge density (e nm⁻³)"));
  densRow->Add(p_dens, 0, MID);
  p_fields->Add(densRow, 0);
  label("Terms:");
  p_terms = new wxCheckListBox(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 90));
  p_fields->Add(p_terms, 1, wxEXPAND);
  label("Values:");
  wxArrayString per;
  per.Add("per atom");
  per.Add("per residue");
  p_per = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, per);
  p_per->SetSelection(0);
  p_per->SetToolTip("Per residue: the mass-weighted root mean square over the "
                    "residue's atoms in the group");
  p_fields->Add(p_per, 0);
  label("Distance (nm):");
  wxBoxSizer *hbRow = new wxBoxSizer(wxHORIZONTAL);
  p_distance = new wxTextCtrl(this, wxID_ANY, "0.35", wxDefaultPosition, NUM);
  p_distance->SetToolTip("Largest distance between donor and acceptor");
  hbRow->Add(p_distance, 0, MID | wxRIGHT, 8);
  hbRow->Add(new wxStaticText(this, wxID_ANY, U("Angle (°):")), 0, MID | wxRIGHT, 4);
  p_angle = new wxTextCtrl(this, wxID_ANY, "30", wxDefaultPosition, NUM);
  p_angle->SetToolTip("Largest angle hydrogen-donor-acceptor; 0 is a straight bond");
  hbRow->Add(p_angle, 0, MID);
  p_fields->Add(hbRow, 0);
  label("Compared with:");
  wxBoxSizer *againstRow = new wxBoxSizer(wxHORIZONTAL);
  wxArrayString against;
  against.Add("the start");
  against.Add("a frame of the run");
  against.Add("the average structure");
  against.Add("another calculation");
  p_against = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, against);
  p_against->SetSelection(0);
  p_against->SetToolTip("The structure every frame is fitted on and compared with. "
                        "Another calculation: its starting structure, with the same atoms.");
  againstRow->Add(p_against, 0, MID | wxRIGHT, 8);
  p_againstText = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(160, -1));
  p_againstText->SetToolTip("A frame of the run: its time in ps. Another calculation: its folder.");
  againstRow->Add(p_againstText, 1, MID);
  p_fields->Add(againstRow, 1, wxEXPAND);
  p_timeText = "From (ps):";
  p_timeLabel = label(p_timeText.c_str());
  wxBoxSizer *times = new wxBoxSizer(wxHORIZONTAL);
  p_begin = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, NUM);
  times->Add(p_begin, 0, MID | wxRIGHT, 4);
  p_toLabel = new wxStaticText(this, wxID_ANY, "to");
  times->Add(p_toLabel, 0, MID | wxRIGHT, 4);
  p_end = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, NUM);
  p_end->SetToolTip("Last time used; empty: the end of the run.");
  times->Add(p_end, 0, MID);
  p_fields->Add(times, 0);
  top->Add(p_fields, 0, wxEXPAND | wxLEFT | wxRIGHT, 6);

  wxBoxSizer *bar = new wxBoxSizer(wxHORIZONTAL);
  p_run = new wxButton(this, ID_RUN, "Run");
  p_run->SetToolTip("Analyse the stored trajectory and energies");
  p_add = new wxButton(this, ID_ADD, "Add to plot");
  p_add->SetToolTip("Run again and keep the g(r) curves already drawn, to compare e.g. Na-O, Cl-O and Na-Cl");
  p_export = new wxButton(this, ID_EXPORT, "Export .csv...");
  p_export->Enable(false);
  bar->Add(p_run, 0, wxRIGHT, 4);
  bar->Add(p_add, 0, wxRIGHT, 4);
  bar->Add(p_export, 0, wxRIGHT, 12);
  p_showLabel = new wxStaticText(this, wxID_ANY, "Plot:");
  bar->Add(p_showLabel, 0, MID | wxRIGHT, 4);
  wxArrayString show;
  show.Add("g(r)");
  show.Add("cn(r), coordination number");
  p_show = new wxChoice(this, ID_SHOW, wxDefaultPosition, wxDefaultSize, show);
  p_show->SetSelection(0);
  bar->Add(p_show, 0, MID);
  p_unitLabel = new wxStaticText(this, wxID_ANY, "Energy unit:");
  bar->Add(p_unitLabel, 0, MID | wxLEFT | wxRIGHT, 4);
  p_unit = new wxChoice(this, wxID_ANY);
  EnergyUnitPref::fill(p_unit);
  p_unit->SetToolTip("The unit of the energies in every energy plot and table; the choice is "
                     "remembered. Energies of a simulation are those of the whole box.");
  p_unit->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
    EnergyUnitPref::set(EnergyUnitPref::selected(p_unit));
  });
  EnergyUnitPref::follow(this, [this] {
    EnergyUnitPref::select(p_unit);
    if (p_haveResult) redraw();
  });
  bar->Add(p_unit, 0, MID);
  p_colour = new wxCheckBox(this, ID_COLOUR, "Colour atoms by RMSF");
  p_colour->SetToolTip("Pale yellow for no fluctuation to dark red for the largest; "
                       "grey atoms are not in the group. Off restores the normal colours.");
  bar->Add(p_colour, 0, MID);
  top->Add(bar, 0, wxALL, 4);

  p_plot = new XYPlotCanvas(this);
  p_plot->SetMinSize(wxSize(300, 160));
  p_plot->setShowKey(true);
  top->Add(p_plot, 3, wxEXPAND);

  p_table = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 130),
                           wxLC_REPORT | wxLC_HRULES);
  p_table->SetMinSize(wxSize(-1, 100));
  p_table->Hide();
  top->Add(p_table, 2, wxEXPAND | wxTOP, 4);

  p_results = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition,
                             wxSize(-1, 70), wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP);
  p_results->SetMinSize(wxSize(-1, 60));
  top->Add(p_results, 1, wxEXPAND | wxTOP, 4);

  //  Status and notes have their own line below the results.
  wxBoxSizer *st = new wxBoxSizer(wxHORIZONTAL);
  p_gauge = new wxGauge(this, wxID_ANY, 100, wxDefaultPosition, wxSize(80, 12));
  p_gauge->Hide();
  st->Add(p_gauge, 0, MID | wxRIGHT, 6);
  p_status = new wxStaticText(this, wxID_ANY, wxEmptyString);
  st->Add(p_status, 1, MID);
  top->Add(st, 0, wxEXPAND | wxALL, 4);

  Bind(wxEVT_CHOICE, &GmxAnalysisPanel::onAnalysis, this, ID_ANALYSIS);
  Bind(wxEVT_CHOICE, &GmxAnalysisPanel::onPlotChoice, this, ID_SHOW);
  Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { colourAtoms(p_colour->GetValue()); },
       ID_COLOUR);
  Bind(wxEVT_BUTTON, &GmxAnalysisPanel::onRun, this, ID_RUN);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { run(true); }, ID_ADD);
  Bind(wxEVT_BUTTON, &GmxAnalysisPanel::onExport, this, ID_EXPORT);
  p_timer.reset(new wxTimer(this));
  Bind(wxEVT_TIMER, &GmxAnalysisPanel::onTimer, this);

  showFields();
  //  The group names come from the topology: gmx dump of topol.tpr, or what
  //  the input of another code says of its atoms.
  startJob({ "groups" }, "Reading the topology...", JOB_GROUPS);
}

void GmxAnalysisPanel::showFields()
{
  const std::string a = analysis();
  const bool res = a == "residence", rdf = a == "rdf" || res, hb = a == "hbond", en = a == "energy";
  const bool cond = a == "conductivity", visc = a == "viscosity" || a == "heat";
  const bool grp = a == "rms" || a == "rmsf" || a == "gyrate" || a == "density" || a == "chains";
  //  Rows in Add order: label then control; index 2k and 2k+1.
  const bool rows[] = { rdf || hb || cond, rdf || hb || cond, grp, rdf || cond || visc, a == "density", en,
                        a == "rmsf", hb, a == "rms", true };
  for (size_t k = 0; k < sizeof rows / sizeof rows[0]; k++) {
    p_fields->Show(2 * k, rows[k]);
    p_fields->Show(2 * k + 1, rows[k]);
  }
  wxSizerItem *refLabel = p_fields->GetItem((size_t)0);
  wxSizerItem *selLabel = p_fields->GetItem((size_t)2);
  if (refLabel && refLabel->GetWindow())
    refLabel->GetWindow()->SetLabel(hb ? "Group:" : cond ? "Cations:" : "Reference:");
  if (selLabel && selLabel->GetWindow())
    selLabel->GetWindow()->SetLabel(hb ? "Second group (optional):" : cond ? "Anions:" : "Selection:");
  p_tstar->Show(res);
  p_tstarLabel->Show(res);
  for (wxWindow *w : { (wxWindow *)p_qLabel, (wxWindow *)p_qRef, (wxWindow *)p_qLabel2, (wxWindow *)p_qSel })
    w->Show(cond);
  p_add->Show(a == "rdf");
  //  The field is shared with g(r); the unit in the label is the code's own.
  //  One field serves the cut-off, the shell radius and the temperature; its text does not carry over.
  wxString rmaxText = p_rmaxLabel->GetLabel();
  if (visc) {
    if (!rmaxText.StartsWith("Plateau")) p_rmax->ChangeValue(wxEmptyString);
    p_rmaxLabel->SetLabel("Plateau, from and to:");
    p_rmax->SetToolTip("Two times, such as 5,10: the result is the mean of the curve between them. "
                       "Empty: chosen from the run and shown in the text.");
  } else if (cond && !rmaxText.StartsWith("Temperature")) {
    p_rmax->ChangeValue("300");
    p_rmaxLabel->SetLabel("Temperature (K):");
  } else if (!cond) {
    if (rmaxText.StartsWith("Temperature") || rmaxText.StartsWith("Plateau")) {
      p_rmax->ChangeValue(wxEmptyString);
      rmaxText = "Cut-off (nm):";
      p_rmaxLabel->SetLabel(rmaxText);
    }
    if (rmaxText.Replace(res ? "Cut-off" : "Shell radius", res ? "Shell radius" : "Cut-off"))
      p_rmaxLabel->SetLabel(rmaxText);
  }
  if (!visc) p_rmax->SetToolTip(cond ? "The temperature of the run." : res ? "Empty: the first minimum of g(r)."
                                : "Largest distance of g(r); empty: half the shortest box edge.");
  p_binLabel->Show(!cond && !visc);
  p_bin->Show(!cond && !visc);
  p_showLabel->Show((rdf && !res) || hb);
  p_show->Show((rdf && !res) || hb);
  const wxString firstPlot = hb ? "number against time" : "g(r)";
  if (((rdf && !res) || hb) && p_show->GetString(0) != firstPlot) {
    p_show->Clear();
    p_show->Append(firstPlot);
    p_show->Append(hb ? "correlation C(t)" : "cn(r), coordination number");
    p_show->SetSelection(0);
    if (p_haveResult) redraw();
  }
  p_colour->Show(a == "rmsf");
  showUnitChoice();
  //  One field serves two units, ps and ns; its number does not carry over.
  const bool pack = fromPack(a);
  const wxString timeText = pack ? wxString("Leave out the first (ns):") : p_timeText;
  if (p_timeLabel->GetLabel() != timeText) {
    p_timeLabel->SetLabel(timeText);
    if (p_toLabel->IsShown() == pack) {
      p_autoBegin.clear();
      p_begin->ChangeValue(wxEmptyString);
      p_end->ChangeValue(wxEmptyString);
    }
  }
  p_begin->SetToolTip(pack ? "The averages start here, the curves show the whole run; empty: a part chosen by the analysis."
      : "First time used; empty: the start of the run; for RDF, density and the energy averages that of its production.");
  p_toLabel->Show(!pack);
  p_end->Show(!pack);
  if (pack) showPlots();
  if (en && p_terms->IsEmpty() && !p_job && blocked().empty())
    startJob({ "energy" }, "Reading the energy terms...", JOB_TERMS);
  updateRun();
  Layout();
}

std::string GmxAnalysisPanel::blocked() const
{
  std::string key = analysis();
  auto why = p_needsGmx.find(key);
  if (why == p_needsGmx.end() && key == "density")
    why = p_needsGmx.find(key + ":" + S(p_dens->GetStringSelection()));
  return why == p_needsGmx.end() ? std::string() : why->second;
}

void GmxAnalysisPanel::updateRun()
{
  if (p_job) return;                 // finish() comes back here
  const std::string why = blocked();
  p_run->Enable(why.empty());
  p_add->Enable(why.empty());
  if (!why.empty()) {
    wxString text = U(why);
    text.Replace(". ", ".\n");       // the line does not wrap
    setStatus(text);
  } else if (p_saysWhy) {
    setStatus("Choose the groups and press Run.");
  }
  p_saysWhy = !why.empty();
}

bool GmxAnalysisPanel::canRun() const { return p_run->IsEnabled(); }

std::string GmxAnalysisPanel::analysis() const
{
  const int i = p_analysis ? p_analysis->GetSelection() : 0;
  return i >= 0 && i < (int)p_keys.size() ? p_keys[i] : std::string(KEYS[0]);
}

bool GmxAnalysisPanel::fromPack(const std::string& key) const
{
  return std::find(p_keys.begin() + p_ownKeys, p_keys.end(), key) != p_keys.end();
}

void GmxAnalysisPanel::addOffers(const MiniJson& offers)
{
  for (const MiniJson& o : offers.items()) {
    const std::string key = o.get("key").str(), text = o.get("label").str();
    if (key.empty() || std::find(p_keys.begin(), p_keys.end(), key) != p_keys.end()) continue;
    p_keys.push_back(key);
    p_analysis->Append(U(text.empty() ? key : text));
  }
  Layout();
}

//  Curves of different units are drawn one plot at a time; the result names the plots.
void GmxAnalysisPanel::showPlots()
{
  const auto& plots = p_result.get("plots").items();
  const bool mine = p_haveResult && p_result.get("analysis").str() == analysis() && !plots.empty();
  if (mine) {
    wxArrayString names;
    for (const MiniJson& p : plots) names.Add(U(p.get("name").str()));
    if (p_show->GetStrings() != names) {
      p_show->Set(names);
      p_show->SetSelection(0);
    }
  }
  p_showLabel->Show(mine);
  p_show->Show(mine);
  Layout();
}

bool GmxAnalysisPanel::setAnalysis(const std::string& key)
{
  for (size_t i = 0; i < p_keys.size(); i++)
    if (key == p_keys[i]) {
      p_analysis->SetSelection(i);
      showFields();
      return true;
    }
  return false;
}

std::string GmxAnalysisPanel::setField(const std::string& name, const std::string& value)
{
  const wxString v = U(value);
  if (name == "ref") p_ref->SetValue(v);
  else if (name == "sel") p_sel->SetValue(v);
  else if (name == "group") p_group->SetValue(v);
  else if (name == "rmax" || name == "cutoff" || name == "temperature") p_rmax->SetValue(v);
  else if (name == "tstar") p_tstar->SetValue(v);
  else if (name == "chargeref") p_qRef->SetValue(v);
  else if (name == "chargesel") p_qSel->SetValue(v);
  else if (name == "against") {
    const char *kinds[] = { "start", "frame", "average", "calc" };
    int k = 0;
    while (k < 4 && value != kinds[k]) k++;
    if (k == 4) return "against is start, frame, average or calc";
    p_against->SetSelection(k);
  } else if (name == "againsttext") p_againstText->SetValue(v);
  else if (name == "bin") p_bin->SetValue(v);
  else if (name == "slices") p_slices->SetValue(v);
  else if (name == "distance") p_distance->SetValue(v);
  else if (name == "angle") p_angle->SetValue(v);
  else if (name == "begin") { p_autoBegin.clear(); p_begin->SetValue(v); }
  else if (name == "end") p_end->SetValue(v);
  else if (name == "axis") {
    if (!p_axis->SetStringSelection(v)) return "no axis " + value;
  } else if (name == "dens") {
    if (!p_dens->SetStringSelection(v)) return "no density " + value;
    updateRun();
  } else if (name == "per") {
    if (!p_per->SetStringSelection("per " + v)) return "no values per " + value;
  } else if (name == "colour") {
    if (!colourAtoms(value == "on")) return "not coloured";
  } else if (name == "plot") {
    if (fromPack(analysis())) {
      if (!p_show->SetStringSelection(v)) return "no plot " + value;
    } else p_show->SetSelection(value == "cn" || value == "correlation" ? 1 : 0);
    redraw();
  } else if (name == "terms") {
    //  Comma-separated; ticks exactly these.
    std::vector<std::string> want;
    std::istringstream in(value);
    for (std::string t; std::getline(in, t, ','); ) if (!t.empty()) want.push_back(t);
    for (unsigned i = 0; i < p_terms->GetCount(); i++) p_terms->Check(i, false);
    for (const std::string& t : want) {
      const int i = p_terms->FindString(U(t), true);
      if (i == wxNOT_FOUND) return "no energy term " + t;
      p_terms->Check(i, true);
    }
  } else {
    return "unknown field " + name;
  }
  return "ok";
}

std::string GmxAnalysisPanel::groupChoices() const
{
  std::string out;
  for (unsigned i = 0; i < p_ref->GetCount(); i++)
    out += (i ? "|" : "") + S(p_ref->GetString(i));
  return out;
}

std::string GmxAnalysisPanel::energyTerms() const
{
  std::string out;
  for (unsigned i = 0; i < p_terms->GetCount(); i++)
    out += (i ? "|" : "") + S(p_terms->GetString(i));
  return out;
}

//  The folder ecce-gmxanalysis reads: the calculation's own in local mode;
//  from a data server, a scratch copy of the files it uses.
std::string GmxAnalysisPanel::calcFolder()
{
  if (!p_folder.empty()) return p_folder;
  IPropCalculation *calc = getCalculation();
  if (!calc) return "";
  const std::string url = calc->getURL().toString();
  if (url.compare(0, 7, "file://") == 0) {
    p_folder = url.substr(7);
    while (p_folder.size() > 1 && p_folder.back() == '/') p_folder.pop_back();
    return p_folder;
  }
  TaskJob *job = dynamic_cast<TaskJob*>(calc);
  if (!job) return "";
  static int serial = 0;
  const ecce::fs::path dir = ecce::fs::temp_directory_path() /
      ("ecce-gmxa-" + std::to_string((long)getpid()) + "-" + std::to_string(serial++));
  std::error_code ec;
  ecce::fs::create_directories(dir / "Outputs", ec);
  ecce::fs::create_directories(dir / "Inputs", ec);
  p_scratch = dir.string();
  wxBusyCursor wait;
  std::vector<std::pair<std::string, std::string>> files = {
      { "Outputs", "traj.xtc" }, { "Outputs", "ener.edr" },
      { "Outputs", "topol.tpr" }, { "Outputs", "ecce_pp.top" } };
  if (p_offered) {
    files = { { "Outputs", p_offer.trajectory }, { "Inputs", p_offer.input } };
    if (!p_offer.output.empty()) files.push_back({ "Outputs", p_offer.output });
    //  An imported output keeps its own name.
    for (const EcceURL& u : job->getDataFiles(JCode::PRIMARY_OUTPUT))
      if (u.getFilePathTail() != p_offer.output) files.push_back({ "Outputs", u.getFilePathTail() });
  }
  for (const auto& f : files) {
    SFile *dest = new SFile((dir / f.first / f.second).string());
    SFile *got = job->getAnyFile(calc->getURL().getChild(f.first).getChild(f.second), dest);
    if (got != dest) delete got;
    delete dest;
  }
  //  Without the trajectory, the frames ECCE itself stored (#1183).
  const ecce::fs::path trajectory = dir / files[0].first / files[0].second;
  if (!ecce::fs::exists(trajectory, ec) || ecce::fs::file_size(trajectory, ec) == 0) {
    ecce::fs::create_directories(dir / "Props", ec);
    ecce::fs::create_directories(dir / "Parameters", ec);
    for (const auto& f : std::vector<std::pair<std::string, std::string>>{
             { "Props", "GEOMTRACE" }, { "Props", "LATTICEVEC" }, { "Props", "FRAMETIME" },
             { "Props", "MDPRODSTART" }, { "Parameters", "chemsys.mvm" } }) {
      SFile *dest = new SFile((dir / f.first / f.second).string());
      SFile *got = job->getAnyFile(calc->getURL().getChild(f.first).getChild(f.second), dest);
      if (got != dest) delete got;
      delete dest;
    }
  }
  p_folder = p_scratch;
  return p_folder;
}

std::vector<std::string> GmxAnalysisPanel::command(const std::vector<std::string>& args) const
{
  const char *home = getenv("ECCE_HOME");
  const std::string script = home && *home ? std::string(home) + "/bin/ecce-gmxanalysis"
                                           : std::string("ecce-gmxanalysis");
  std::vector<std::string> argv = Spawn::script(script);
  argv.insert(argv.end(), args.begin(), args.end());
  return argv;
}

void GmxAnalysisPanel::setStatus(const wxString& text)
{
  //  A static text reads "&" as a mnemonic: "residue:SOL & element:O".
  wxString shown = text;
  shown.Replace("&", "&&");
  p_status->SetLabel(shown);
  p_status->SetToolTip(text);
  Layout();
}

void GmxAnalysisPanel::startJob(const std::vector<std::string>& args,
                                const wxString& what, int kind)
{
  const std::string folder = calcFolder();
  if (folder.empty()) {
    setStatus("This calculation has no stored files to analyse.");
    return;
  }
  std::vector<std::string> full = { folder };
  full.insert(full.end(), args.begin(), args.end());
  full.push_back("--json");
  std::shared_ptr<Job> job = std::make_shared<Job>();
  job->argv = command(full);
  job->kind = kind;
  p_job = job;
  p_started = (long)time(0);
  p_run->Enable(false);
  setStatus(what);
  p_gauge->Show();
  p_gauge->Pulse();
  Layout();
  p_timer->Start(150);
  //  gmx may take minutes on a long trajectory: never on the GUI thread.
  BackgroundWork::start([job]() {
    Spawn::Options o;
#ifndef _WIN32
    o.err = Spawn::DISCARD;
#endif
    const Spawn::Result r = Spawn::run(job->argv, o);
    job->status = r.status;
    job->out = r.out;
    job->done = true;
  });
}

void GmxAnalysisPanel::onTimer(wxTimerEvent&)
{
  if (!p_job) return;
  if (p_job->done) {
    finish(p_job);
    updateRun();
  } else {
    p_gauge->Pulse();
  }
}

void GmxAnalysisPanel::finish(std::shared_ptr<Job> job)
{
  if (job != p_job) return;
  p_job.reset();
  p_timer->Stop();
  p_gauge->Hide();
  p_run->Enable(true);
  MiniJson res;
  std::string err;
  //  The JSON is the last line; Python may warn above it.
  std::string text = job->out;
  while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
  const size_t nl = text.rfind('\n');
  const std::string last = nl == std::string::npos ? text : text.substr(nl + 1);
  if (!MiniJson::parse(last, res, err) || res.type() != MiniJson::Object) {
    setStatus("ecce-gmxanalysis could not be run (is it installed?)");
    return;
  }
  const std::string error = res.get("error").str();
  //  Also in the empty plot, which wraps it: the status is one line.
  if (!error.empty() && (!p_haveResult || job->kind == JOB_RUN)) p_plot->setMessage(U(error));
  if (job->kind == JOB_GROUPS) {
    p_needsGmx.clear();
    for (const auto& w : res.get("needs_gmx").members()) p_needsGmx[w.first] = w.second.str();
    addOffers(res.get("offers"));   // also beside an error: they may do without gmx
    if (!error.empty()) setStatus(U(error));
    else {
      fillPickers(res.get("groups"));
      //  A bead model has reduced units.
      const std::string nm = res.get("units").get("length").str();
      const std::string ps = res.get("units").get("time").str();
      if (!nm.empty() && !ps.empty()) {
        if (analysis() != "conductivity" && analysis() != "viscosity") p_rmaxLabel->SetLabel(U("Cut-off (" + nm + "):"));
        p_binLabel->SetLabel(U("Bin width (" + nm + "):"));
        p_timeText = U("From (" + ps + "):");
        if (!fromPack(analysis())) p_timeLabel->SetLabel(p_timeText);
        Layout();
      }
      std::string notes;
      for (const MiniJson& n : res.get("notes").items()) notes += (notes.empty() ? "" : " ") + n.str();
      setStatus(notes.empty() ? wxString("Choose the groups and press Run.") : U(notes));
    }
    if (analysis() == "energy" && p_terms->IsEmpty() && blocked().empty())
      startJob({ "energy" }, "Reading the energy terms...", JOB_TERMS);
    return;
  }
  if (job->kind == JOB_TERMS) {
    if (!error.empty()) { setStatus(U(error)); return; }
    p_terms->Clear();
    for (const MiniJson& t : res.get("terms").items()) p_terms->Append(U(t.str()));
    for (const char *d : { "Potential", "Temperature" }) {
      const int i = p_terms->FindString(d, true);
      if (i != wxNOT_FOUND) p_terms->Check(i, true);
    }
    setStatus(wxString::Format("%u energy terms; tick the ones to plot.",
                               p_terms->GetCount()));
    Layout();
    return;
  }
  if (!error.empty()) {
    //  The result of an earlier run would pass for this one's; the curves
    //  that a new g(r) was to be added to stay.
    if (p_adding && p_haveResult) p_plot->setMessage(wxEmptyString);
    if (!p_adding && p_haveResult) {
      p_kept.clear();
      p_haveResult = false;
      p_result = MiniJson();
      p_export->Enable(false);
      redraw();
      if (hasFocus()) setFocus(false);
    }
    p_adding = false;
    setStatus(U(error));
    return;
  }
  //  The start the averages used shows in "From"; it is not sent back, so the curve stays whole.
  const bool pack = fromPack(res.get("analysis").str());
  if (pack == fromPack(analysis()) && (p_begin->GetValue().IsEmpty() || p_begin->GetValue() == p_autoBegin)) {
    p_autoBegin = res.get("begin").type() == MiniJson::Number 
        ? U(fmt(num(res.get("begin")) / (pack ? 1000 : 1))) : wxString();
    p_begin->ChangeValue(p_autoBegin);
  }
  p_lastJson = last;
  //  Add to plot: the curves of the result being replaced stay, with a key.
  const bool same = p_haveResult && p_result.get("calc").str() == res.get("calc").str();
  if (res.get("analysis").str() != "rdf" || !same || !p_adding) p_kept.clear();
  else p_kept.push_back(p_result);
  p_adding = false;
  p_result = res;
  p_haveResult = true;
  p_export->Enable(true);
  std::string notes;
  for (const MiniJson& n : res.get("notes").items()) notes += (notes.empty() ? "" : " ") + n.str();
  setStatus(wxString::Format("Done in %ld s. ", (long)time(0) - p_started) + (pack ? wxString() : U(notes)));
  if (pack) showPlots();
  redraw();
  //  The colours are those of the result shown.
  if (hasFocus()) {
    if (res.get("analysis").str() == "rmsf") colourAtoms(true);
    else setFocus(false);
  }
}

bool GmxAnalysisPanel::colourAtoms(bool on)
{
  wxString why;
  if (on) {
    SGFragment *frag = getFW().getSceneGraph().getFragment();
    const int n = frag ? (int)frag->numAtoms() : 0;
    const int total = (int)num(p_result.get("atoms").get("total"));
    if (!p_haveResult || p_result.get("analysis").str() != "rmsf")
      why = "Run the RMSF first; its values colour the atoms.";
    else if (n != total)
      //  Atom numbers mean nothing on another structure (replicated, edited).
      why = wxString::Format("Not coloured: the structure shown has %d atoms, the run %d.",
                             n, total);
  }
  const bool ok = why.IsEmpty();
  if (!ok) setStatus(why);
  //  Viewer focus: one panel at a time paints the atoms, and the one that
  //  loses it puts the normal colours back first.
  if (on && ok && hasFocus()) paintAtoms(true);
  else if ((on && ok) != hasFocus()) setFocus(on && ok);
  p_colour->SetValue(on && ok);
  return ok;
}

void GmxAnalysisPanel::receiveFocus()
{
  paintAtoms(true);
}

void GmxAnalysisPanel::loseFocus()
{
  paintAtoms(false);
  if (p_colour) p_colour->SetValue(false);
}

void GmxAnalysisPanel::paintAtoms(bool on)
{
  const MiniJson& atoms = p_result.get("atoms");
  if (on ? p_result.get("analysis").str() != "rmsf" : !p_painted) return;
  ChemColor *colors = getFW().getSceneGraph().getColorNode();
  SGFragment *frag = getFW().getSceneGraph().getFragment();
  if (!colors || !frag) return;
  const int n = (int)frag->numAtoms();
  if (!on) {
    for (size_t i = 0; i * 3 < p_savedColours.size(); i++)
      colors->atomColor.set1Value((int)i, p_savedColours[3 * i], p_savedColours[3 * i + 1],
                                  p_savedColours[3 * i + 2]);
    colors->atomColorBinding.setValue(p_savedBinding);
    p_painted = false;
    getFW().getViewer().refreshRenderArea();
    return;
  }
  if (!p_painted) {
    p_savedColours.clear();
    for (int i = 0; i < colors->atomColor.getNum(); i++)
      for (int k = 0; k < 3; k++) p_savedColours.push_back(colors->atomColor[i][k]);
    p_savedBinding = colors->atomColorBinding.getValue();
  }
  const auto& numbers = atoms.get("numbers").items();
  const auto& values = atoms.get("values").items();
  std::vector<double> value(n, -1);
  double top = 0;
  for (size_t k = 0; k < numbers.size() && k < values.size(); k++) {
    const int i = (int)num(numbers[k]) - 1;
    if (i < 0 || i >= n) continue;
    value[i] = num(values[k]);
    top = std::max(top, value[i]);
  }
  for (int i = 0; i < n; i++) {
    float rgb[3] = {0.8f, 0.8f, 0.8f};      // not in the group
    if (value[i] >= 0) displacementColour(top > 0 ? value[i] / top : 0, rgb);
    colors->atomColor.set1Value(i, rgb[0], rgb[1], rgb[2]);
  }
  colors->atomColorBinding.setValue(ChemColor::ATOM_PER_ATOM);
  p_painted = true;
  getFW().getViewer().refreshRenderArea();
}

std::string GmxAnalysisPanel::atomColours()
{
  std::string out;
  ChemColor *colors = getFW().getSceneGraph().getColorNode();
  if (!colors || !p_painted) return out;
  char b[64];
  for (int i = 0; i < colors->atomColor.getNum(); i++) {
    snprintf(b, sizeof b, "%s%.3f %.3f %.3f", i ? ";" : "", colors->atomColor[i][0],
             colors->atomColor[i][1], colors->atomColor[i][2]);
    out += b;
  }
  return out;
}

void GmxAnalysisPanel::fillPickers(const MiniJson& groups)
{
  wxArrayString items;
  items.Add("all");
  const bool protein = num(groups.get("protein")) > 0;
  if (protein) items.Add("protein");
  const char *kinds[][2] = { { "molecules", "molecule" }, { "residues", "residue" },
                             { "elements", "element" }, { "atomnames", "atom" } };
  for (auto& k : kinds) {
    //  Only GROMACS has residues within molecules.
    if (p_offered && k[1] == std::string("residue")) continue;
    int n = 0;
    for (const MiniJson& g : groups.get(k[0]).items())
      if (n++ < 200) items.Add(U(std::string(k[1]) + ":" + g.get("name").str()));
  }
  for (wxComboBox *c : { p_ref, p_sel, p_group }) {
    const wxString keep = c->GetValue();
    c->Set(items);
    c->SetValue(keep);
  }
  //  Sensible first choices: the first two residue names, and the first.
  const std::string first = p_offered ? "molecule:" : "residue:";
  std::vector<std::string> res;
  for (const MiniJson& g : groups.get("residues").items()) res.push_back(g.get("name").str());
  if (p_ref->GetValue().IsEmpty() && !res.empty()) p_ref->SetValue(U(first + res[0]));
  if (p_sel->GetValue().IsEmpty() && res.size() > 1)
    p_sel->SetValue(U(first + res[res.size() > 2 ? 2 : 1]));
  //  One kind of molecule (argon, water): around itself, by its first atom.
  if (res.size() == 1) {
    std::string atom;
    for (const MiniJson& g : groups.get("atomnames").items())
      if (atom.empty()) atom = "atom:" + g.get("name").str();
    if (!atom.empty() && p_sel->GetValue().IsEmpty()) {
      p_ref->SetValue(U(atom));
      p_sel->SetValue(U(atom));
    }
  }
  if (p_group->GetValue().IsEmpty() && !res.empty())
    p_group->SetValue(protein ? wxString("protein") : U(first + res[0]));
}

std::vector<std::string> GmxAnalysisPanel::runArgs(std::string& problem)
{
  const std::string a = analysis();
  std::vector<std::string> args = { a };
  auto value = [](wxWindow *w) {
    wxComboBox *c = dynamic_cast<wxComboBox*>(w);
    wxTextCtrl *t = dynamic_cast<wxTextCtrl*>(w);
    return S(c ? c->GetValue() : t ? t->GetValue() : wxString());
  };
  auto trim = [](std::string s) {
    while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back();
    while (!s.empty() && isspace((unsigned char)s[0])) s.erase(0, 1);
    return s;
  };
  auto number = [&](wxTextCtrl *t, const char *opt, const char *what) {
    const std::string v = trim(value(t));
    if (v.empty()) return;
    char *end = 0;
    strtod(v.c_str(), &end);
    if (!end || *end) { problem = std::string(what) + " is not a number: " + v; return; }
    args.push_back(opt);
    args.push_back(v);
  };
  if (a == "rdf" || a == "hbond" || a == "residence" || a == "conductivity") {
    const std::string r = trim(value(p_ref)), s = trim(value(p_sel));
    if (r.empty()) problem = "Choose the reference group.";
    else if ((a == "rdf" || a == "residence" || a == "conductivity") && s.empty())
      problem = a == "conductivity" ? "Choose the anions." : "Choose the selection.";
    args.push_back("--ref"); args.push_back(r);
    if (!s.empty()) { args.push_back("--sel"); args.push_back(s); }
  }
  if (a == "hbond") {
    number(p_distance, "--distance", "The distance");
    number(p_angle, "--angle", "The angle");
  }
  if (a == "residence") {
    number(p_rmax, "--cutoff", "The shell radius");
    number(p_tstar, "--tstar", "t*");
    number(p_bin, "--bin", "The bin width");
  }
  if (a == "conductivity") {
    if (trim(value(p_rmax)).empty()) problem = "Give the temperature of the run in K.";
    number(p_rmax, "--temperature", "The temperature");
    number(p_qRef, "--charge-ref", "The charge of the cations");
    number(p_qSel, "--charge-sel", "The charge of the anions");
  }
  if (a == "viscosity" || a == "heat") {
    const std::string v = trim(value(p_rmax));
    if (!v.empty()) { args.push_back("--plateau"); args.push_back(v); }
  }
  if (a == "rdf") {
    number(p_rmax, "--rmax", "The cut-off");
    number(p_bin, "--bin", "The bin width");
  }
  if (a == "rms" || a == "rmsf" || a == "gyrate" || a == "density" || a == "chains") {
    const std::string g = trim(value(p_group));
    if (g.empty()) problem = "Choose the group.";
    args.push_back("--group"); args.push_back(g);
  }
  if (a == "rms") {
    const char *kinds[] = { "start", "frame", "average", "calc" };
    const int k = p_against->GetSelection();
    const std::string t = trim(value(p_againstText));
    args.push_back("--against"); args.push_back(kinds[k < 0 ? 0 : k]);
    if (k == 1) {
      char *end = 0;
      strtod(t.c_str(), &end);
      if (t.empty() || !end || *end) problem = "Give the time of the frame in ps.";
      args.push_back("--refframe"); args.push_back(t);
    } else if (k == 3) {
      if (t.empty()) problem = "Give the folder of the other calculation.";
      args.push_back("--refcalc"); args.push_back(t);
    }
  }
  if (a == "rmsf") {
    args.push_back("--per");
    args.push_back(p_per->GetSelection() == 1 ? "residue" : "atom");
  }
  if (a == "density") {
    args.push_back("--axis"); args.push_back(S(p_axis->GetStringSelection()));
    args.push_back("--dens"); args.push_back(S(p_dens->GetStringSelection()));
    number(p_slices, "--slices", "The number of slices");
  }
  if (a == "energy") {
    std::string terms;
    for (unsigned i = 0; i < p_terms->GetCount(); i++)
      if (p_terms->IsChecked(i)) terms += (terms.empty() ? "" : ",") + S(p_terms->GetString(i));
    if (terms.empty()) problem = p_terms->IsEmpty() ? "The energy terms are not read yet."
                                                    : "Tick at least one energy term.";
    args.push_back("--terms"); args.push_back(terms);
  }
  if (p_begin->GetValue() != p_autoBegin) {
    number(p_begin, "--begin", "The start time");
    if (fromPack(a) && problem.empty() && args.size() > 2) args.back() = fmt(atof(args.back().c_str()) * 1000);
  }
  number(p_end, "--end", "The end time");
  return args;
}

bool GmxAnalysisPanel::run(bool add)
{
  if (p_job) {
    setStatus("Still running the last analysis.");
    return false;
  }
  if (!blocked().empty()) {
    updateRun();
    return false;
  }
  std::string problem;
  std::vector<std::string> args = runArgs(problem);
  if (!problem.empty()) {
    setStatus(U(problem));
    return false;
  }
  p_adding = add && args[0] == "rdf" && p_haveResult && p_result.get("analysis").str() == "rdf";
  startJob(args, args[0] == "hbond" ? wxString("Finding the hydrogen bonds...")
           : wxString("Analysing the run..."), JOB_RUN);
  return (bool)p_job;
}

//  "Na - O": what a g(r) curve is of, from the two selections.
static std::string keyOf(const MiniJson& res)
{
  std::string k;
  for (const MiniJson& g : res.get("groups").items())
    k += (k.empty() ? "" : " - ") + g.get("selection").str();
  return k.empty() ? "g(r)" : k;
}

bool GmxAnalysisPanel::hasEnergies() const
{
  if (!p_haveResult) return false;
  const MiniJson *lists[] = { &p_result.get("series"), &p_result.get("summary"),
                              &p_result.get("table").get("columns") };
  for (const MiniJson *l : lists)
    for (const MiniJson& s : l->items())
      if (EnergyUnitChoice::shownAs(s.get("unit").str(), EnergyUnitChoice::KJ).energy) return true;
  return false;
}

void GmxAnalysisPanel::showUnitChoice()
{
  const bool show = analysis() == "energy" ||
      (hasEnergies() && p_result.get("analysis").str() == analysis());
  if (p_unit->IsShown() == show && p_unitLabel->IsShown() == show) return;
  p_unit->Show(show);
  p_unitLabel->Show(show);
  Layout();
}

void GmxAnalysisPanel::redraw()
{
  const EnergyUnitChoice::Unit unit = EnergyUnitPref::get();
  showUnitChoice();
  p_plot->clearCurves();
  p_plot->clearVLines();
  p_results->Clear();
  fillTable();
  if (!p_haveResult) { p_plot->Refresh(); return; }
  p_plot->setMessage(wxEmptyString);
  //  The correlation has its own x and series beside the number of bonds.
  const bool corr = p_result.get("analysis").str() == "hbond" && p_show->GetSelection() == 1;
  const MiniJson& shown = corr ? p_result.get("correlation") : p_result;
  const MiniJson& x = shown.get("x");
  std::vector<double> xs;
  for (const MiniJson& v : x.get("values").items()) xs.push_back(num(v));
  const std::string a = p_result.get("analysis").str();
  const std::string xunit = x.get("unit").str();
  std::string xname = x.get("name").str();
  if (!xname.empty() && xname != "x" && xname != "y" && xname != "z" && xname != "r")
    xname[0] = (char)toupper((unsigned char)xname[0]);
  p_plot->setXAxisLabel(U(xname + (xunit.empty() ? "" : " (" + xunit + ")")));
  std::vector<std::string> units;
  int drawn = 0;
  //  The curves of the plot chosen; none named: all.
  std::vector<int> plot;
  std::string plotName;
  const auto& plots = p_result.get("plots").items();
  if (!plots.empty()) {
    const int n = p_show->GetSelection();
    const MiniJson& p = plots[a == analysis() && n > 0 && n < (int)plots.size() ? n : 0];
    plotName = p.get("name").str();
    for (const MiniJson& v : p.get("series").items()) plot.push_back((int)num(v));
  }
  const auto& series = shown.get("series").items();
  const std::string key = a == "rdf" ? keyOf(p_result) : std::string();
  for (size_t k = 0; k < series.size(); k++) {
    //  g(r) and cn(r) differ by orders of magnitude: one at a time.
    if (a == "rdf" && (int)k != p_show->GetSelection()) continue;
    if (!plot.empty() && std::find(plot.begin(), plot.end(), (int)k) == plot.end()) continue;
    const EnergyUnitChoice::Shown as = EnergyUnitChoice::shownAs(series[k].get("unit").str(), unit);
    std::vector<double> ys;
    for (const MiniJson& v : series[k].get("values").items()) ys.push_back(num(v) * as.factor);
    const int c = p_plot->addCurve(xs, ys, U(key.empty() ? series[k].get("name").str() : key), drawn,
                                   XYPlotCanvas::LINE);
    p_plot->setCurveColour(c, p_plot->palette().series(drawn));
    p_plot->setCurveStyle(c, false, 2);
    const std::string& u = as.unit;
    if (std::find(units.begin(), units.end(), u) == units.end()) units.push_back(u);
    drawn++;
  }
  if (a == "rdf")
    for (const MiniJson& old : p_kept) {
      const MiniJson& os = old.get("series").items()[p_show->GetSelection()];
      std::vector<double> ox, oy;
      for (const MiniJson& v : old.get("x").get("values").items()) ox.push_back(num(v));
      for (const MiniJson& v : os.get("values").items()) oy.push_back(num(v));
      const int c = p_plot->addCurve(ox, oy, U(keyOf(old)), drawn, XYPlotCanvas::LINE);
      p_plot->setCurveColour(c, p_plot->palette().series(drawn));
      p_plot->setCurveStyle(c, false, 2);
      drawn++;
    }
  if (a == "viscosity" || a == "heat")
    for (const MiniJson& t : p_result.get("plateau").items()) p_plot->addVLine(num(t), wxEmptyString);
  std::string ylab;
  if (a == "rdf") ylab = p_show->GetSelection() == 1 ? "cn(r)" : "g(r)";
  else if (!plotName.empty()) ylab = (char)toupper((unsigned char)plotName[0]) + plotName.substr(1);
  else if (drawn == 1) ylab = series.empty() ? "" : series[0].get("name").str();
  else if (corr) ylab = "C(t)";
  else ylab = a == "energy" ? "Energy terms" : "Value";
  std::string ustr;
  for (const std::string& u : units) if (!u.empty()) ustr += (ustr.empty() ? "" : ", ") + u;
  if (!ustr.empty()) ylab += " (" + ustr + ")";
  p_plot->setYAxisLabel(U(ylab));
  if (!plotName.empty() && num(p_result.get("begin")) > 0)
    p_plot->addVLine(num(p_result.get("begin")) / 1000, wxEmptyString);
  p_plot->fitAll();

  std::string text;
  if (p_result.get("averages_from").type() == MiniJson::Number && num(p_result.get("averages_from")) > 0)
    text += "Averages from " + fmt(num(p_result.get("averages_from"))) + " " +
            p_result.get("x").get("unit").str() + "\n";
  if (a == "energy" && hasEnergies()) text += "Energies are those of the whole box.\n";
  for (const MiniJson& s : p_result.get("summary").items()) {
    const EnergyUnitChoice::Shown as = EnergyUnitChoice::shownAs(s.get("unit").str(), unit);
    if (s.get("value").type() == MiniJson::Number)
      text += s.get("name").str() + ": " + fmt(num(s.get("value")) * as.factor) +
              (as.unit.empty() ? "" : " " + as.unit) + "\n";
    else
      text += s.get("name").str() + ": average " + fmt(num(s.get("average")) * as.factor) +
              ", error estimate " + fmt(num(s.get("error estimate")) * as.factor) +
              ", RMSD " + fmt(num(s.get("rmsd")) * as.factor) + ", drift " +
              fmt(num(s.get("drift")) * as.factor) + (as.unit.empty() ? "" : " " + as.unit) + "\n";
  }
  for (const MiniJson& g : p_result.get("groups").items())
    text += g.get("selection").str() + ": " + g.get("atoms").str() + " atoms\n";
  for (const MiniJson& c : p_result.get("commands").items())
    text += c.str() + "\n";
  if (a == "residence" || a == "conductivity" || a == "viscosity" || a == "elastic" || a == "heat" || a == "chains" || fromPack(a))
    for (const MiniJson& n : p_result.get("notes").items()) text += n.str() + "\n";
  p_results->ChangeValue(U(text));
  p_plot->Refresh();
}

void GmxAnalysisPanel::fillTable()
{
  const MiniJson& table = p_result.get("table");
  const auto& rows = table.get("rows").items();
  const bool show = p_haveResult && !rows.empty();
  p_table->ClearAll();
  if (show) {
    const auto& columns = table.get("columns").items();
    const EnergyUnitChoice::Unit energy = EnergyUnitPref::get();
    for (size_t c = 0; c < columns.size(); c++) {
      const std::string u = EnergyUnitChoice::shownAs(columns[c].get("unit").str(), energy).unit, n = columns[c].get("name").str();
      p_table->InsertColumn((long)c, U(u.empty() ? n : n + " (" + u + ")"),
                            c < 3 ? wxLIST_FORMAT_LEFT : wxLIST_FORMAT_RIGHT);
    }
    for (size_t r = 0; r < rows.size(); r++) {
      const auto& cells = rows[r].items();
      p_table->InsertItem((long)r, wxEmptyString);
      for (size_t c = 0; c < cells.size(); c++) {
        const std::string unit = c < columns.size() ? columns[c].get("unit").str() : "";
        const EnergyUnitChoice::Shown as = EnergyUnitChoice::shownAs(unit, energy);
        p_table->SetItem((long)r, (int)c,
            cells[c].type() != MiniJson::Number || unit.empty() ? U(cells[c].str())
            : wxString::Format("%.*f", unit == "nm" ? 3 : as.energy ? EnergyUnitChoice::decimalsFor(energy, 1) : 1,
                               num(cells[c]) * as.factor));
      }
    }
    //  The wider of contents and header: each autosize looks at one of them.
    for (int c = 0; c < (int)columns.size(); c++) {
      p_table->SetColumnWidth(c, wxLIST_AUTOSIZE);
      const int contents = p_table->GetColumnWidth(c);
      p_table->SetColumnWidth(c, wxLIST_AUTOSIZE_USEHEADER);
      if (p_table->GetColumnWidth(c) < contents) p_table->SetColumnWidth(c, contents);
    }
  }
  if (p_table->IsShown() != show) {
    p_table->Show(show);
    Layout();
  }
}

std::string GmxAnalysisPanel::tableDump() const
{
  std::string out;
  if (!p_table->IsShown()) return out;
  for (long r = 0; r < p_table->GetItemCount(); r++) {
    for (int c = 0; c < p_table->GetColumnCount(); c++)
      out += (c ? "|" : "") + S(p_table->GetItemText(r, c));
    out += "\n";
  }
  return out;
}

void GmxAnalysisPanel::onAnalysis(wxCommandEvent&)
{
  showFields();
}

void GmxAnalysisPanel::onRun(wxCommandEvent&)
{
  run();
}

void GmxAnalysisPanel::onPlotChoice(wxCommandEvent&)
{
  redraw();
}

bool GmxAnalysisPanel::exportCsv(const wxString& path, EnergyUnitChoice::Unit unit)
{
  if (!p_haveResult) return false;
  std::ofstream out(path.ToStdString().c_str());
  if (!out) return false;
  const MiniJson& x = p_result.get("x");
  //  A number whose unit does not change is written as the program gave it.
  auto value = [unit](const MiniJson& owner, const MiniJson& v) {
    const double f = EnergyUnitChoice::shownAs(owner.get("unit").str(), unit).factor;
    if (f == 1.0 || v.type() != MiniJson::Number) return v.str();
    char b[40];
    snprintf(b, sizeof b, "%.9g", num(v) * f);
    return std::string(b);
  };
  auto head = [unit](const MiniJson& s) {
    const std::string u = EnergyUnitChoice::shownAs(s.get("unit").str(), unit).unit, n = s.get("name").str();
    return u.empty() ? n : n + " (" + u + ")";
  };
  out << "# " << p_result.get("analysis").str() << " of " << p_result.get("calc").str() << "\n";
  for (const MiniJson& s : p_result.get("summary").items()) {
    out << "# " << s.get("name").str();
    for (const char *k : { "value", "average", "error estimate", "rmsd", "drift" })
      if (s.get(k).type() == MiniJson::Number) out << " " << k << "=" << value(s, s.get(k));
    out << " " << EnergyUnitChoice::shownAs(s.get("unit").str(), unit).unit << "\n";
  }
  const MiniJson& table = p_result.get("table");
  if (table.type() == MiniJson::Object) {
    //  Blocks of unequal length side by side, as ecce-gmxanalysis --csv has them.
    std::vector<std::vector<std::string>> cols;
    const MiniJson *parts[] = { &p_result, &p_result.get("correlation") };
    for (const MiniJson *part : parts) {
      if (part->type() != MiniJson::Object) continue;
      std::vector<const MiniJson*> curves = { &part->get("x") };
      for (const MiniJson& s : part->get("series").items()) curves.push_back(&s);
      for (const MiniJson *c : curves) {
        cols.push_back({ head(*c) });
        for (const MiniJson& v : c->get("values").items()) cols.back().push_back(value(*c, v));
      }
    }
    const auto& columns = table.get("columns").items();
    for (size_t c = 0; c < columns.size(); c++) {
      cols.push_back({ head(columns[c]) });
      for (const MiniJson& r : table.get("rows").items())
        cols.back().push_back(c < r.items().size() ? value(columns[c], r.items()[c]) : std::string());
    }
    size_t lines = 0;
    for (const auto& c : cols) lines = std::max(lines, c.size());
    for (size_t i = 0; i < lines; i++) {
      for (size_t c = 0; c < cols.size(); c++)
        out << (c ? "," : "") << (i < cols[c].size() ? cols[c][i] : std::string());
      out << "\n";
    }
    return (bool)out;
  }
  if (!p_kept.empty() && p_result.get("analysis").str() == "rdf") {
    //  Every curve kept and the last one: r, g(r) and cn(r) for each.
    std::vector<const MiniJson*> all;
    for (const MiniJson& k : p_kept) all.push_back(&k);
    all.push_back(&p_result);
    std::vector<std::vector<std::string>> cols;
    for (const MiniJson *r : all) {
      cols.push_back({ "r (nm) " + keyOf(*r) });
      for (const MiniJson& v : r->get("x").get("values").items()) cols.back().push_back(v.str());
      for (const MiniJson& se : r->get("series").items()) {
        cols.push_back({ se.get("name").str() + " " + keyOf(*r) });
        for (const MiniJson& v : se.get("values").items()) cols.back().push_back(v.str());
      }
    }
    size_t lines = 0;
    for (const auto& c : cols) lines = std::max(lines, c.size());
    for (size_t i = 0; i < lines; i++) {
      for (size_t c = 0; c < cols.size(); c++)
        out << (c ? "," : "") << (i < cols[c].size() ? cols[c][i] : std::string());
      out << "\n";
    }
    return (bool)out;
  }
  out << head(x);
  const auto& labels = x.get("labels").items();
  if (!labels.empty()) out << "," << x.get("label name").str();
  const auto& series = p_result.get("series").items();
  for (const MiniJson& s : series) out << "," << head(s);
  out << "\n";
  const auto& xs = x.get("values").items();
  for (size_t i = 0; i < xs.size(); i++) {
    out << xs[i].str();
    if (i < labels.size()) out << "," << labels[i].str();
    for (const MiniJson& s : series) {
      const auto& v = s.get("values").items();
      out << "," << (i < v.size() ? value(s, v[i]) : std::string());
    }
    out << "\n";
  }
  return (bool)out;
}

void GmxAnalysisPanel::onExport(wxCommandEvent&)
{
  ExportFileDialog dlg(this, "Export .csv", exportCalculation(), U(p_result.get("analysis").str()),
                       "CSV files (*.csv)|*.csv");
  if (dlg.ShowModal() != wxID_OK) return;
  if (!exportCsv(dlg.GetPath(), EnergyUnitPref::get())) setStatus("Could not write " + dlg.GetPath());
}

std::string GmxAnalysisPanel::plotDump() const
{
  std::string out;
  char b[64];
  for (int c = 0; c < p_plot->curveCount(); c++) {
    out += S(p_plot->curveName(c)) + "|";
    for (int i = 0; i < p_plot->pointCount(c); i++) {
      snprintf(b, sizeof b, "%s%.9g %.9g", i ? ";" : "", p_plot->xAt(c, i), p_plot->yAt(c, i));
      out += b;
    }
    out += "\n";
  }
  return out;
}

wxString GmxAnalysisPanel::status() const
{
  return p_status->GetLabelText();
}

wxString GmxAnalysisPanel::resultsText() const
{
  return p_results->GetValue();
}
