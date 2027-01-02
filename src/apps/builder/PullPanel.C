#include <wx/tokenzr.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/image.h>
#include <wx/dcmemory.h>
#include <wx/listctrl.h>
#include <wx/simplebook.h>
#include <wx/scrolwin.h>
#include <wx/tglbtn.h>
#include <wx/wrapsizer.h>
#include <wx/textctrl.h>
#include <wx/utils.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/dialog.h>
#include <wx/font.h>
#include <wx/stattext.h>

#include "tdat/PropVector.H"
#include "wxgui/ExportFileDialog.H"
#include "wxgui/EnergyUnitPref.H"
#include "dsm/IPropCalculation.H"
#include "dsm/GromacsMDModel.H"
#include "dsm/MdTask.H"
#include "dsm/EDSIFactory.H"
#include "dsm/UmbrellaWindows.H"
#include "dsm/VDoc.H"
#include "tdat/DynamicsModel.H"
#include "util/Ecce.H"
#include "util/Filesystem.H"
#include "wxgui/ewxWindowUtils.H"
#include "XYPlotCanvas.H"

#include "PullPanel.H"
#include "Builder.H"
#include "GmxAnalysisPanel.H"

namespace {
const wxWindowID ID_EXPORT = wxNewId();
const wxWindowID ID_FIND = wxNewId();
const wxWindowID ID_CREATE = wxNewId();
const wxWindowID ID_RUNALL = wxNewId();
const wxWindowID ID_WHAM = wxNewId();
const wxWindowID ID_UEXPORT = wxNewId();
const wxWindowID ID_UDETAILS = wxNewId();
const wxWindowID ID_RMSD = wxNewId();
const wxWindowID ID_GYRATE = wxNewId();
const wxWindowID ID_TAB0 = wxNewId();
const wxWindowID ID_TAB1 = wxNewId();

wxString U8(const std::string& s) { return wxString::FromUTF8(s.c_str()); }
//  null is a number that is not known: no point in a plot
double numOf(const MiniJson& v) { return v.isNull() ? std::nan("") : atof(v.str().c_str()); }

//  " +- 0.50", or nothing where no error is known
const std::vector<double> *valuesOf(IPropCalculation *calc, const char *key)
{
  PropVector *v = calc ? dynamic_cast<PropVector*>(calc->getProperty(key)) : 0;
  return v ? &v->values() : 0;
}
}

IMPLEMENT_DYNAMIC_CLASS(PullPanel, PropertyPanel)

PullPanel::PullPanel()
  : PropertyPanel(), p_force(NULL), p_dist(NULL), p_text(NULL),
    p_book(NULL), p_spacing(NULL), p_from(NULL), p_to(NULL), p_eq(NULL),
    p_prod(NULL), p_noise(NULL), p_begin(NULL), p_detailsDlg(NULL), p_detailsText(NULL), p_info(NULL), p_jacobian(NULL), p_windows(NULL), p_runsLabel(NULL), p_runs(NULL), p_runsRead(false),
    p_pmf(NULL), p_hist(NULL), p_haveWham(false)
{
}

PullPanel::PullPanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
  : PropertyPanel(), p_force(NULL), p_dist(NULL), p_text(NULL),
    p_book(NULL), p_spacing(NULL), p_from(NULL), p_to(NULL), p_eq(NULL),
    p_prod(NULL), p_noise(NULL), p_begin(NULL), p_detailsDlg(NULL), p_detailsText(NULL), p_info(NULL), p_jacobian(NULL), p_windows(NULL), p_runsLabel(NULL), p_runs(NULL), p_runsRead(false),
    p_pmf(NULL), p_hist(NULL), p_haveWham(false)
{
  Create(calculation, parent, id, pos, size, style, name);
}

PullPanel::~PullPanel()
{
}

bool PullPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
{
  if (!PropertyPanel::Create(calculation, parent, id, pos, size, style, name)) {
    wxFAIL_MSG( wxT("PullPanel creation failed") );
    return false;
  }
  SetSizer(new wxBoxSizer(wxVERTICAL));

  const std::vector<double> *t = valuesOf(calculation, "PULLTIME");
  const std::vector<double> *x = valuesOf(calculation, "PULLDIST");
  const std::vector<double> *f = valuesOf(calculation, "PULLFORCE");
  if (t && x && f) {
    p_series.time = *t;
    p_series.dist = *x;
    p_series.force = *f;
  }

  //  Two pages behind two toggle buttons.  A wxSimplebook shows and hides its
  //  pages itself; with GTK's native notebook the Pull run page's Export
  //  button stayed drawn over the docked Umbrella page.
  wxBoxSizer *tabs = new wxBoxSizer(wxHORIZONTAL);
  p_tab[0] = new wxToggleButton(this, ID_TAB0, "Pull run");
  p_tab[1] = new wxToggleButton(this, ID_TAB1, "Umbrella sampling");
  tabs->Add(p_tab[0], 0, wxRIGHT, 4);
  tabs->Add(p_tab[1], 0);
  GetSizer()->Add(tabs, 0, wxALL, 4);
  p_book = new wxSimplebook(this, wxID_ANY);
  GetSizer()->Add(p_book, 1, wxEXPAND);
  wxScrolledWindow *page = new wxScrolledWindow(p_book, wxID_ANY);
  page->SetScrollRate(0, 10);
  page->SetSizer(new wxBoxSizer(wxVERTICAL));
  p_book->AddPage(page, "Pull run");

  p_text = new wxStaticText(page, wxID_ANY, wxEmptyString);
  page->GetSizer()->Add(p_text, 0, wxEXPAND | wxALL, 4);
  //  wraps in a narrow dock
  wxWrapSizer *bar = new wxWrapSizer(wxHORIZONTAL);
  bar->Add(new wxButton(page, ID_EXPORT, "Export .csv..."), 0, wxRIGHT | wxBOTTOM, 6);
  //  The structural checks a pull run needs (did the protein unfold, did
  //  the chain stay compact) are MD Analysis's; these open it on them.
  bar->Add(new wxButton(page, ID_RMSD, "RMSD..."), 0, wxRIGHT | wxBOTTOM, 6);
  bar->Add(new wxButton(page, ID_GYRATE, "Radius of gyration..."), 0, wxBOTTOM, 6);
  page->GetSizer()->Add(bar, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);

  p_force = new XYPlotCanvas(page);
  p_force->SetMinSize(wxSize(260, 160));
  p_force->setXAxisLabel("Time (ps)");
  p_force->setYAxisLabel("Pull force (kJ/mol/nm)");
  page->GetSizer()->Add(p_force, 1, wxEXPAND);
  p_dist = new XYPlotCanvas(page);
  p_dist->SetMinSize(wxSize(260, 160));
  p_dist->setXAxisLabel("Time (ps)");
  p_dist->setYAxisLabel("COM distance (nm)");
  page->GetSizer()->Add(p_dist, 1, wxEXPAND);

  if (p_series.size() > 1) {
    p_force->addCurve(p_series.time, p_series.force);
    p_dist->addCurve(p_series.time, p_series.dist);
    const PullSummary s = pullSummary(p_series);
    p_text->SetLabel(wxString::Format(
        "%d points, distance rising at %.4g nm/ps\nmean force %.4g, peak %.4g "
        "kJ/mol/nm at %.4g ps", (int)s.points, s.rate, s.meanForce,
        s.peakForce, s.peakTime));
  } else {
    p_text->SetLabel("No pull output in this run.");
  }

  Bind(wxEVT_BUTTON, &PullPanel::OnExport, this, ID_EXPORT);
  Bind(wxEVT_BUTTON, &PullPanel::OnAnalysis, this, ID_RMSD);
  Bind(wxEVT_BUTTON, &PullPanel::OnAnalysis, this, ID_GYRATE);
  Bind(wxEVT_TOGGLEBUTTON, &PullPanel::OnTab, this, ID_TAB0);
  Bind(wxEVT_TOGGLEBUTTON, &PullPanel::OnTab, this, ID_TAB1);

  //  Umbrella sampling: windows from this run, then the PMF from their runs.
  //  Scrolls rather than squeezing the plots in a short dock.
  wxScrolledWindow *u = new wxScrolledWindow(p_book, wxID_ANY);
  u->SetScrollRate(0, 10);
  wxBoxSizer *us = new wxBoxSizer(wxVERTICAL);
  u->SetSizer(us);
  p_book->AddPage(u, "Umbrella sampling");
  wxWrapSizer *row = new wxWrapSizer(wxHORIZONTAL);
  auto field = [&](const char *label, const char *value, wxTextCtrl **out,
                   const char *after = 0) {
    //  label and field wrap together
    wxBoxSizer *pair = new wxBoxSizer(wxHORIZONTAL);
    wxStaticText *name = new wxStaticText(u, wxID_ANY, label);
    pair->Add(name, 0, wxALIGN_CENTER_VERTICAL);
    *out = new wxTextCtrl(u, wxID_ANY, value);
    (*out)->SetMinSize(wxSize((*out)->GetTextExtent("0000000").x + 20, -1));
    pair->Add(*out, 0, wxLEFT, 3);
    if (after)
      pair->Add(new wxStaticText(u, wxID_ANY, after), 0, wxLEFT | wxALIGN_CENTER_VERTICAL, 3);
    row->Add(pair, 0, wxRIGHT | wxBOTTOM, 10);
    return name;
  };
  field("Spacing (nm)", "0.1", &p_spacing);
  field("From (nm)", "", &p_from);
  field("To (nm)", "", &p_to);
  field("Equilibration steps", "50000", &p_eq);
  field("Production steps", "250000", &p_prod);
  //  empty = kT at the run temperature; the hint says so
  p_unit = EnergyUnitPref::get();
  p_noiseLabel = field((std::string("Noise (") + EnergyUnitChoice::name(p_unit) + ")").c_str(), "", &p_noise);
  p_noise->SetHint("kT");
  p_noise->SetToolTip("Minima and maxima that differ from their neighbour by less than "
                      "this are not listed (empty: kT, 2.5 kJ/mol at 300 K)");
  field("Leave out the first", "0", &p_begin, "ps of each window");
  p_begin->SetToolTip("Run WHAM without the beginning of each production run, where the "
                      "distance may still be settling (0: everything is used)");
  wxBoxSizer *units = new wxBoxSizer(wxHORIZONTAL);
  units->Add(new wxStaticText(u, wxID_ANY, "Energy unit:"), 0, wxALIGN_CENTER_VERTICAL);
  p_unitChoice = new wxChoice(u, wxID_ANY);
  EnergyUnitPref::fill(p_unitChoice);
  p_unitChoice->SetToolTip("The unit of the energies in every energy plot and table; the choice "
                           "is remembered. Forces stay in kJ/mol/nm, the unit of the input.");
  p_unitChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
    EnergyUnitPref::set(EnergyUnitPref::selected(p_unitChoice));
  });
  EnergyUnitPref::follow(this, [this] { unitChanged(); });
  units->Add(p_unitChoice, 0, wxLEFT, 3);
  row->Add(units, 0, wxRIGHT | wxBOTTOM, 10);
  us->Add(row, 0, wxEXPAND | wxALL, 4);
  wxWrapSizer *b1 = new wxWrapSizer(wxHORIZONTAL);
  b1->Add(new wxButton(u, ID_FIND, "Find windows"), 0, wxRIGHT | wxBOTTOM, 6);
  wxButton *runAll = new wxButton(u, ID_RUNALL, "Run all windows");
  runAll->SetToolTip("One calculation that runs all windows, one after the other, in one job. "
                     "The Launcher opens on it with the machine settings of the pull run.");
  b1->Add(runAll, 0, wxRIGHT | wxBOTTOM, 6);
  b1->Add(new wxButton(u, ID_CREATE, "Create window calculations"), 0, wxRIGHT | wxBOTTOM, 6);
  b1->Add(new wxButton(u, ID_WHAM, "Run WHAM"), 0, wxRIGHT | wxBOTTOM, 6);
  b1->Add(new wxButton(u, ID_UEXPORT, "Export .csv..."), 0, wxRIGHT | wxBOTTOM, 6);
  b1->Add(new wxButton(u, ID_UDETAILS, "Details..."), 0, wxRIGHT | wxBOTTOM, 6);
  p_jacobian = new wxCheckBox(u, wxID_ANY, "Remove the 2RT ln r volume term");
  b1->Add(p_jacobian, 0, wxALIGN_CENTER_VERTICAL | wxBOTTOM, 6);
  us->Add(b1, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  p_windows = new wxListCtrl(u, wxID_ANY, wxDefaultPosition, wxSize(-1, 110),
                             wxLC_REPORT | wxLC_SINGLE_SEL);
  for (const char *c : { "Window", "Frame", "Time (ps)", "Distance (nm)" })
    p_windows->AppendColumn(c, wxLIST_FORMAT_LEFT, wxLIST_AUTOSIZE_USEHEADER);
  us->Add(p_windows, 0, wxEXPAND | wxALL, 4);
  p_runsLabel = new wxStaticText(u, wxID_ANY, "Window runs");
  us->Add(p_runsLabel, 0, wxLEFT | wxTOP, 4);
  p_runs = new wxListCtrl(u, wxID_ANY, wxDefaultPosition, wxSize(-1, 150),
                          wxLC_REPORT | wxLC_SINGLE_SEL);
  for (const char *c : { "Window", "Distance (nm)", "State", "Progress", "Reason", "Calculation" })
    p_runs->AppendColumn(c, wxLIST_FORMAT_LEFT, wxLIST_AUTOSIZE_USEHEADER);
  us->Add(p_runs, 0, wxEXPAND | wxALL, 4);
  p_runsLabel->Hide();
  p_runs->Hide();
  p_pmf = new XYPlotCanvas(u);
  p_pmf->SetMinSize(wxSize(260, 220));
  p_pmf->setXAxisLabel("COM distance (nm)");
  p_pmf->setYAxisLabel(wxString::Format("PMF (%s)", EnergyUnitChoice::name(p_unit)));
  us->Add(p_pmf, 2, wxEXPAND);
  p_hist = new XYPlotCanvas(u);
  p_hist->SetMinSize(wxSize(260, 150));
  p_hist->setXAxisLabel("COM distance (nm)");
  p_hist->setYAxisLabel("Window histograms (counts)");
  p_hist->setShowKey(false);
  us->Add(p_hist, 1, wxEXPAND);
  //  Messages have a panel of their own, not a line among the controls; it
  //  is tall enough for the minima and maxima and scrolls beyond that.
  p_info = new wxTextCtrl(u, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                          wxTE_MULTILINE | wxTE_READONLY);
  p_info->SetMinSize(wxSize(-1, 9 * p_info->GetCharHeight() + 12));
  us->Add(p_info, 0, wxEXPAND | wxALL, 4);
  umbrellaSay("Find windows along this pull run, run them all in one job, and run "
              "WHAM when they are finished. \"Create window calculations\" makes a "
              "calculation for each window instead, to be launched one by one.");
  Bind(wxEVT_BUTTON, &PullPanel::OnFind, this, ID_FIND);
  Bind(wxEVT_BUTTON, &PullPanel::OnCreate, this, ID_CREATE);
  Bind(wxEVT_BUTTON, &PullPanel::OnRunAll, this, ID_RUNALL);
  Bind(wxEVT_BUTTON, &PullPanel::OnWham, this, ID_WHAM);
  Bind(wxEVT_BUTTON, &PullPanel::OnUmbrellaExport, this, ID_UEXPORT);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { umbrellaDetails(true); }, ID_UDETAILS);
  showPage(0);
  return true;
}

void PullPanel::clipAudit()
{
  //  each page in turn: the hidden one is not laid out until shown
  for (int n = 0; n < 2; n++) {
    showPage(n);
    for (int i = 0; i < 10; i++) { wxTheApp->Yield(true); wxMilliSleep(30); }
    ewxWindowUtils::clipAuditReport(this, n ? "PullForce-umbrella" : "PullForce-pull");
  }
  showPage(0);
}

double PullPanel::noiseValue() const
{
  double v = 0;
  if (!p_noise || !p_noise->GetValue().Trim().ToDouble(&v) || v < 0) return 0;
  return EnergyUnitChoice::convert(v, p_unit, EnergyUnitChoice::KJ);
}

void PullPanel::setNoise(const std::string& kj)
{
  if (!p_noise) return;
  p_noise->SetValue(kj.empty() ? wxString() : wxString(EnergyUnitChoice::textFromKJ(
      atof(kj.c_str()), p_unit, 3)));
}

//  Here or in another panel: the last result is drawn again, not computed again.
void PullPanel::unitChanged()
{
  const double noise = noiseValue();
  p_unit = EnergyUnitPref::get();
  EnergyUnitPref::select(p_unitChoice);
  p_noiseLabel->SetLabel(wxString::Format("Noise (%s)", EnergyUnitChoice::name(p_unit)));
  if (noise > 0) p_noise->SetValue(EnergyUnitChoice::textFromKJ(noise, p_unit, 3));
  p_pmf->setYAxisLabel(wxString::Format("PMF (%s)", EnergyUnitChoice::name(p_unit)));
  if (p_haveWham) drawUmbrella();
  p_noiseLabel->GetParent()->Layout();
}

bool PullPanel::beginValue(double *ps)
{
  *ps = 0;
  if (!p_begin) return true;
  const wxString text = p_begin->GetValue().Trim().Trim(false);
  if (text.empty()) return true;
  if ((text.ToDouble(ps) || text.ToCDouble(ps)) && std::isfinite(*ps) && *ps >= 0) return true;
  umbrellaSay("The time to leave out of each window must be a number of ps, 0 or more.");
  return false;
}

void PullPanel::umbrellaSay(const wxString& text)
{
  if (p_info) p_info->SetValue(text);
}

static MdTask *pullTask(IPropCalculation *calc)
{
  MdTask *t = dynamic_cast<MdTask*>(calc);
  return t && t->getContentType() == ResourceDescriptor::CT_MDDYNAMICS ? t : 0;
}

bool PullPanel::umbrellaFind(double spacing, const wxString& from, const wxString& to)
{
  MdTask *t = pullTask(getCalculation());
  if (!t) { umbrellaSay("This is not a GROMACS Dynamics task."); return false; }
  //  Run all windows and Create window calculations cut the windows again from
  //  the fields: a find asked for by a script must leave them as it used them.
  double shown = 0;
  if (!p_spacing->GetValue().ToDouble(&shown) || shown != spacing)
    p_spacing->ChangeValue(wxString::Format("%g", spacing));
  if (p_from->GetValue() != from) p_from->ChangeValue(from);
  if (p_to->GetValue() != to) p_to->ChangeValue(to);
  wxBusyCursor wait;
  MiniJson j;
  std::string why;
  if (!UmbrellaWindows::find(t, spacing, from.utf8_string(), to.utf8_string(),
                             "", 0, &j, &why)) {
    umbrellaSay(U8(why));
    return false;
  }
  p_windows->DeleteAllItems();
  p_dist->clearVLines();
  int n = 0;
  for (const MiniJson& w : j.get("windows").items()) {
    //  n is read once: InsertItem(n++, Format(n)) left the order to the compiler
    const long row = p_windows->InsertItem(n, wxString::Format("%d", n + 1));
    n++;
    p_windows->SetItem(row, 1, U8(w.get("frame").str()));
    p_windows->SetItem(row, 2, U8(w.get("time").str()));
    p_windows->SetItem(row, 3, U8(w.get("distance").str()));
    p_dist->addVLine(numOf(w.get("time")), wxString::Format("%d", n));
  }
  umbrellaSay(wxString::Format("%d windows, %g nm apart, from %d frames.", n,
              spacing, atoi(j.get("frames").str().c_str())));
  return n > 0;
}

static ecce::fs::path windowsDir()
{
  static int serial = 0;
  return ecce::fs::temp_directory_path() /
      ("ecce-umbx-" + std::to_string((long)getpid()) + "-" + std::to_string(serial++));
}

bool PullPanel::cutWindows(std::vector<UmbrellaWindows::Window> *windows,
                           const std::string& dir, std::string *why)
{
  double spacing = 0.1;
  p_spacing->GetValue().ToDouble(&spacing);
  return UmbrellaWindows::find(pullTask(getCalculation()), spacing,
                               p_from->GetValue().utf8_string(),
                               p_to->GetValue().utf8_string(), dir, windows, 0, why);
}

bool PullPanel::umbrellaRunAll(int eqSteps, int prodSteps, std::string *url)
{
  MdTask *t = pullTask(getCalculation());
  if (!t) { umbrellaSay("This is not a GROMACS Dynamics task."); return false; }
  wxBusyCursor wait;
  const ecce::fs::path dir = windowsDir();
  std::vector<UmbrellaWindows::Window> windows;
  Resource *made = 0;
  std::string why, said;
  const bool ok = cutWindows(&windows, dir.string(), &why) &&
                  UmbrellaWindows::createAll(t, windows, eqSteps, prodSteps, &made, &why, &said);
  std::error_code ec;
  ecce::fs::remove_all(dir, ec);
  if (!ok) {
    umbrellaSay(U8("Nothing was made: " + why));
    return false;
  }
  if (url) *url = made ? made->getURL().toString() : std::string();
  umbrellaSay(!made ? U8(said)
                    : U8(said) + " Launch it; the table shows how far each window is.\n" +
                      U8(made->getProp(VDoc::getEcceNamespace() + ":launch.note")));
  refreshRuns();
  return true;
}

void PullPanel::refreshRuns()
{
  MdTask *t = pullTask(getCalculation());
  if (!p_runs || !t) return;
  p_runsRead = true;
  const std::vector<UmbrellaWindows::Row> rows = UmbrellaWindows::rows(t);
  p_runTasks.clear();
  const long top = p_runs->GetTopItem();
  p_runs->Freeze();
  p_runs->DeleteAllItems();
  int n = 0;
  for (const UmbrellaWindows::Row& r : rows) {
    p_runTasks.insert(r.task->getURL().toString());
    const long row = p_runs->InsertItem(n++, wxString::Format("%d", r.number));
    p_runs->SetItem(row, 1, wxString::Format("%.3f", r.distance));
    p_runs->SetItem(row, 2, U8(r.state));
    if (r.length > 0 && r.state != "not run" && r.state != "waiting")
      p_runs->SetItem(row, 3, U8(r.phase) + wxString::Format(" %g of %g ps", r.ps, r.length));
    p_runs->SetItem(row, 4, U8(r.reason));
    p_runs->SetItem(row, 5, U8(r.task->getURL().getFilePathTail()));
  }
  for (int c = 0; n && c < p_runs->GetColumnCount(); c++) {
    p_runs->SetColumnWidth(c, wxLIST_AUTOSIZE);
    const int least = p_runs->GetTextExtent("Distance (nm)").x + 16;
    if (p_runs->GetColumnWidth(c) < least) p_runs->SetColumnWidth(c, least);
  }
  if (top > 0 && top < n) p_runs->EnsureVisible(std::min<long>(n - 1, top + p_runs->GetCountPerPage() - 1));
  p_runs->Thaw();
  if (p_runs->IsShown() != (n > 0)) {
    p_runsLabel->Show(n > 0);
    p_runs->Show(n > 0);
    if (wxScrolledWindow *page = dynamic_cast<wxScrolledWindow*>(p_runs->GetParent())) {
      page->FitInside();
      page->Layout();
    }
  }
}

void PullPanel::taskChanged(const std::string& url)
{
  //  nothing to do before the page was looked at: it reads when first shown
  if (!p_runsRead) return;
  auto bare = [](std::string u) { while (!u.empty() && u.back() == '/') u.pop_back(); return u; };
  for (const std::string& known : p_runTasks)
    if (bare(known) == bare(url)) {
      EDSIFactory::changePoolResource(known);
      refreshRuns();
      return;
    }
}

wxString PullPanel::runsText() const
{
  wxString text;
  for (int i = 0; p_runs && i < p_runs->GetItemCount(); i++) {
    text += i ? " | " : "";
    for (int c = 0; c < p_runs->GetColumnCount(); c++)
      text += (c ? ";" : "") + p_runs->GetItemText(i, c);
  }
  return text;
}

bool PullPanel::umbrellaCreate(int eqSteps, int prodSteps)
{
  MdTask *t = pullTask(getCalculation());
  if (!t) { umbrellaSay("This is not a GROMACS Dynamics task."); return false; }
  wxBusyCursor wait;
  const ecce::fs::path dir = windowsDir();
  std::vector<UmbrellaWindows::Window> windows;
  std::vector<std::string> names;
  std::string why;
  bool ok = cutWindows(&windows, dir.string(), &why) &&
            UmbrellaWindows::create(t, windows, eqSteps, prodSteps, &names, &why);
  std::error_code ec;
  ecce::fs::remove_all(dir, ec);
  if (!ok) {
    umbrellaSay(U8("Nothing more was made: " + why));
    return false;
  }
  umbrellaSay(wxString::Format("Made %d calculations in the study (Created: open "
              "each in the editor and Save to prepare it, then launch):\n",
              (int)names.size()) + U8([&]{
                std::string s;
                for (const std::string& n : names)
                  s += n + "  ";
                return s;
              }()));
  return true;
}

bool PullPanel::umbrellaWham(bool jacobian)
{
  MdTask *t = pullTask(getCalculation());
  if (!t) { umbrellaSay("This is not a GROMACS Dynamics task."); return false; }
  wxBusyCursor wait;
  double temp = 300;
  GromacsMDModel model(t->getContentType());
  t->getTaskModel(model);
  if (DynamicsModel *dm = model.getDynamicsModel())
    if (dm->getNVTTemperature() > 0) temp = dm->getNVTTemperature();
  MiniJson j;
  std::string why;
  int used = 0;
  std::vector<std::string> missing;
  double begin = 0;
  if (!beginValue(&begin)) return false;
  if (!UmbrellaWindows::wham(t, temp, jacobian, noiseValue(), begin, false, &j, 0, &used, &why, &missing)) {
    umbrellaSay(U8(why));
    return false;
  }
  p_wham = j;
  p_haveWham = true;
  p_whamTemp = temp;
  p_whamUsed = used;
  p_whamJacobian = jacobian;
  p_whamAbout = wxString::Format("%d windows of the pull run ", used) +
                  U8(t->getName()) + wxString::Format(", %g K.", temp);
  p_whamLeftOut = begin > 0
      ? wxString::Format("\nThe first %g ps of each window are left out.", begin) : wxString();
  p_whamAbout += p_whamLeftOut;
  if (!missing.empty()) {
    p_whamAbout += wxString::Format("\nNot used, because not finished: ");
    for (size_t i = 0; i < missing.size(); i++) p_whamAbout += (i ? ", " : "") + U8(missing[i]);
    p_whamAbout += ".";
  }
  p_whamText.clear();
  drawUmbrella();
  return true;
}

void PullPanel::drawUmbrella()
{
  const MiniJson& j = p_wham;
  const char *unit = EnergyUnitChoice::name(p_unit);
  auto en = [this](const MiniJson& v) {
    const double e = numOf(v);
    return std::isfinite(e) ? wxString(EnergyUnitChoice::textFromKJ(e, p_unit, 2)) : wxString("nan");
  };
  auto errorOf = [&](const MiniJson& v) {
    return std::isfinite(numOf(v.get("error"))) ? U8(" \u00b1 ") + en(v.get("error")) : wxString();
  };
  auto note = [this](const MiniJson& v) { return U8(EnergyUnitChoice::noteFromKJ(v.str(), p_unit)); };
  p_pmf->clearCurves();
  p_hist->clearCurves();
  auto column = [](const MiniJson& a) {
    std::vector<double> v;
    for (const MiniJson& x : a.items()) v.push_back(numOf(x));
    return v;
  };
  const MiniJson& pmf = j.get("pmf");
  std::vector<double> y = column(pmf.get("pmf")), err = column(pmf.get("error"));
  for (std::vector<double> *v : {&y, &err})
    for (double& e : *v) e = EnergyUnitChoice::convert(e, EnergyUnitChoice::KJ, p_unit);
  const int curve = p_pmf->addCurve(column(pmf.get("distance")), y, "PMF");
  if (err.size() == y.size()) {
    //  a bar at every bin would hide the curve
    std::vector<double> low(y.size(), std::nan("")), high(low);
    for (size_t i = 5; i < y.size(); i += 10) { low[i] = y[i] - err[i]; high[i] = y[i] + err[i]; }
    p_pmf->setCurveErrorBars(curve, low, high);
  }
  const std::vector<double> hx = column(j.get("histograms").get("distance"));
  int w = 0;
  for (const MiniJson& c : j.get("histograms").get("counts").items())
    p_hist->addCurve(hx, column(c), wxString::Format("%d", ++w));
  //  The panel says only what a student reads off: the deepest minimum, the
  //  extrema above the noise, the barriers. Everything else is in Details.
  wxString text = p_whamAbout;
  const double gmin = j.get("global_minimum").isNull() ? 0
                    : numOf(j.get("global_minimum").get("distance"));
  for (const MiniJson& m : j.get("minima").items())
    text += wxString::Format("\nminimum %.3f nm  %s%s %s%s",
                             numOf(m.get("distance")), en(m.get("pmf")), errorOf(m), unit,
                             numOf(m.get("distance")) == gmin ? "  (deepest)" : "");
  for (const MiniJson& m : j.get("barriers").items())
    text += wxString::Format("\nmaximum %.3f nm  %s %s: barrier %s%s %s "
                             "above the deepest minimum", numOf(m.get("distance")),
                             en(m.get("pmf")), unit, en(m.get("height")), errorOf(m), unit);
  if (!j.get("depth").isNull())
    text += wxString::Format("\nhighest - lowest: %s %s", en(j.get("depth")), unit);
  const int nwarn = (int)j.get("warnings").items().size();
  if (nwarn)
    text += wxString::Format("\n%d gap%s between windows: see Details...", nwarn,
                             nwarn == 1 ? "" : "s");
  const wxString moving = U8(j.get("moving").str());
  if (!moving.empty()) text += "\n" + moving + ".";
  for (const MiniJson& m : j.get("notes").items()) text += "\n" + note(m) + ".";

  wxString d = wxString::Format("PMF from %d windows at %g K%s.\nProfile shown from %.3f "
      "to %.3f nm (the ends without histogram data are cut).\nExtrema are significant "
      "when they differ from their neighbour by more than %s %s.\n\n"
      "Every minimum and maximum (* significant):", p_whamUsed, p_whamTemp,
      p_whamJacobian ? ", with the 2RT ln r term" : "",
      numOf(j.get("supported").get("from")), numOf(j.get("supported").get("to")),
      en(j.get("noise")), unit);
  for (const MiniJson& m : j.get("extrema").items())
    d += wxString::Format("\n%s %s %.3f nm  %8s %s",
                          m.get("significant").boolean() ? "*" : " ",
                          U8(m.get("kind").str()), numOf(m.get("distance")),
                          en(m.get("pmf")), unit);
  d += "\n\nOverlap of neighbouring windows (by mean distance):";
  for (const MiniJson& o : j.get("overlap").items())
    d += wxString::Format("\nwindows %2s and %2s near %.3f nm: %5.1f %%",
                          U8(o.get("from").str()), U8(o.get("to").str()),
                          numOf(o.get("at")), 100 * numOf(o.get("overlap")));
  for (const MiniJson& m : j.get("warnings").items()) d += "\nwarning: " + note(m);
  for (const MiniJson& m : j.get("notes").items()) d += "\n" + note(m) + ".";
  if (!j.get("error_text").str().empty()) d += "\n\n" + note(j.get("error_text")) + ".";
  d += "\n" + p_whamLeftOut;
  d += "\nWindows: mean distance, its spread, and how far the mean moves from the\n"
       "first half of the run to the second (nm):";
  size_t wn = 0;
  const std::vector<MiniJson>& drift = j.get("drift").items();
  for (const MiniJson& w : j.get("windows").items()) {
    const wxString name = U8(w.str()).AfterLast('/');
    if (wn < drift.size() && !drift[wn].isNull()) {
      const MiniJson& m = drift[wn];
      d += wxString::Format("\n%2d  %6.3f  %5.3f  %+6.3f  %s%s", (int)wn + 1,
                            numOf(m.get("mean")), numOf(m.get("spread")),
                            numOf(m.get("shift")), name,
                            m.get("moving").boolean() ? "  still moving" : "");
    } else {
      d += wxString::Format("\n%2d  no distances to use    %s", (int)wn + 1, name);
    }
    wn++;
  }
  if (!moving.empty()) d += "\n" + moving + ".";
  d += "\n\nMade with:";
  for (const MiniJson& c : j.get("commands").items()) d += "\n" + U8(c.str());
  p_details = d;
  if (p_detailsDlg) { p_detailsText->SetValue(p_details); p_detailsText->ShowPosition(0); }
  //  A message that came after the result stays when only the unit changes.
  if (p_whamText.empty() || p_info->GetValue() == p_whamText) {
    umbrellaSay(text);
    p_whamText = p_info->GetValue();
  }
}

bool PullPanel::umbrellaExport(const wxString& path, EnergyUnitChoice::Unit unit)
{
  MdTask *t = pullTask(getCalculation());
  if (!t) return false;
  double temp = 300;
  GromacsMDModel model(t->getContentType());
  t->getTaskModel(model);
  if (DynamicsModel *dm = model.getDynamicsModel())
    if (dm->getNVTTemperature() > 0) temp = dm->getNVTTemperature();
  std::string text, why;
  double begin = 0;
  if (!beginValue(&begin)) return false;
  if (!UmbrellaWindows::wham(t, temp, p_jacobian->GetValue(), noiseValue(), begin, true, 0,
                             &text, 0, &why)) {
    umbrellaSay(U8(why));
    return false;
  }
  text = EnergyUnitChoice::csvFromKJ(text, unit);
  FILE *out = fopen(path.utf8_str(), "wb");
  if (!out) return false;
  const bool ok = fwrite(text.data(), 1, text.size(), out) == text.size();
  return fclose(out) == 0 && ok;
}

bool PullPanel::umbrellaShot(const wxString& path, int width, int height)
{
  static bool handlers = false;
  if (!handlers) { wxInitAllImageHandlers(); handlers = true; }
  //  PMF, window histograms and the text under it, on white, as one picture.
  //  The text gets the height its lines need, below the plots' `height`.
  wxString text = p_info->GetValue();
  int lines = 1;
  for (wxUniChar c : text) if (c == '\n') lines++;
  int lineH = 0;
  {
    wxMemoryDC probe;
    wxBitmap one(1, 1);
    probe.SelectObject(one);
    lineH = probe.GetCharHeight() + 1;
  }
  const int textH = lines * lineH + 12;
  wxBitmap bmp(width, height + textH);
  {
    wxMemoryDC dc(bmp);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    const int pmfH = height * 11 / 16, histH = height * 5 / 16;
    //  paintOnto clears the whole surface, so each plot gets its own clip.
    dc.SetClippingRegion(0, 0, width, pmfH);
    p_pmf->paintOnto(dc, wxSize(width, pmfH));
    dc.DestroyClippingRegion();
    dc.SetDeviceOrigin(0, pmfH);
    dc.SetClippingRegion(0, 0, width, histH);
    p_hist->paintOnto(dc, wxSize(width, histH));
    dc.DestroyClippingRegion();
    dc.SetDeviceOrigin(0, pmfH + histH);
    dc.SetTextForeground(*wxBLACK);
    int y = 4;
    wxStringTokenizer tok(text, "\n");
    while (tok.HasMoreTokens()) {
      dc.DrawText(tok.GetNextToken(), 8, y);
      y += lineH;
    }
    dc.SetDeviceOrigin(0, 0);
  }
  return bmp.SaveFile(path, wxBITMAP_TYPE_PNG);
}

void PullPanel::showUmbrella()
{
  showPage(1);
}

void PullPanel::showPage(int n)
{
  p_book->SetSelection(n);
  for (int i = 0; i < 2; i++) p_tab[i]->SetValue(i == n);
  if (wxScrolledWindow *w = dynamic_cast<wxScrolledWindow*>(p_book->GetCurrentPage()))
    w->FitInside();
  p_book->GetCurrentPage()->Layout();
  if (n == 1 && !p_runsRead) refreshRuns();
}

void PullPanel::OnTab(wxCommandEvent& event)
{
  showPage(event.GetId() == ID_TAB1 ? 1 : 0);
}

bool PullPanel::openAnalysis(const std::string& key)
{
  IPropCalculation *calc = getCalculation();
  Builder *b = PropertyPanel::builder();
  if (!calc || !b || !b->openPropertyPanel("MD Analysis")) {
    //  said under the run's summary: a dialog would stop a scripted run
    const wxString why = "MD Analysis is not offered for this run (it needs the stored trajectory).";
    if (!p_text->GetLabel().Contains(why)) p_text->SetLabel(p_text->GetLabel() + "\n" + why);
    p_text->GetParent()->Layout();
    return false;
  }
  for (PropertyPanel *p : PropertyPanel::getPanels(calc->getURL().toString(), "", getOwner()))
    if (GmxAnalysisPanel *g = dynamic_cast<GmxAnalysisPanel*>(p))
      return g->setAnalysis(key);
  return false;
}

void PullPanel::OnAnalysis(wxCommandEvent& event)
{
  openAnalysis(event.GetId() == ID_RMSD ? "rms" : "gyrate");
}

wxString PullPanel::umbrellaState() const
{
  int gaps = 0;
  for (size_t at = 0; (at = p_details.find("\nwarning: ", at)) != wxString::npos; at++) gaps++;
  return wxString::Format("windows=%d pmf=%d hist=%d gaps=%d",
      p_windows ? p_windows->GetItemCount() : 0,
      p_pmf ? p_pmf->curveCount() : 0, p_hist ? p_hist->curveCount() : 0, gaps) +
      wxString::Format(" runs=%d", p_runs ? p_runs->GetItemCount() : 0);
}

void PullPanel::OnFind(wxCommandEvent&)
{
  double sp = 0.1;
  p_spacing->GetValue().ToDouble(&sp);
  umbrellaFind(sp, p_from->GetValue(), p_to->GetValue());
}

void PullPanel::OnCreate(wxCommandEvent&)
{
  long eq = 0, prod = 0;
  p_eq->GetValue().ToLong(&eq);
  p_prod->GetValue().ToLong(&prod);
  umbrellaCreate((int)eq, (int)prod);
  refreshRuns();
}

void PullPanel::OnRunAll(wxCommandEvent&)
{
  long eq = 0, prod = 0;
  p_eq->GetValue().ToLong(&eq);
  p_prod->GetValue().ToLong(&prod);
  std::string url;
  Builder *b = PropertyPanel::builder();
  if (umbrellaRunAll((int)eq, (int)prod, &url) && b && !url.empty()) b->openLauncher(url);
}

void PullPanel::OnWham(wxCommandEvent&)
{
  umbrellaWham(p_jacobian->GetValue());
}

bool PullPanel::umbrellaDetails(bool show)
{
  if (!show) {
    if (p_detailsDlg) p_detailsDlg->Destroy();
    p_detailsDlg = 0;
    return true;
  }
  if (p_details.empty()) { umbrellaSay("Run WHAM first."); return false; }
  if (!p_detailsDlg) {
    //  own window, resizable, text selectable for copying
    p_detailsDlg = new wxDialog(this, wxID_ANY, "Umbrella sampling: WHAM details",
                                wxDefaultPosition, wxSize(640, 520),
                                wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    wxBoxSizer *s = new wxBoxSizer(wxVERTICAL);
    p_detailsText = new wxTextCtrl(p_detailsDlg, wxID_ANY, p_details, wxDefaultPosition,
                                   wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY | wxHSCROLL);
    p_detailsText->SetFont(wxFont(wxFontInfo().Family(wxFONTFAMILY_TELETYPE)));
    s->Add(p_detailsText, 1, wxEXPAND | wxALL, 6);
    wxBoxSizer *b = new wxBoxSizer(wxHORIZONTAL);
    wxButton *ex = new wxButton(p_detailsDlg, wxID_ANY, "Export .csv...");
    wxButton *cl = new wxButton(p_detailsDlg, wxID_CLOSE, "Close");
    b->Add(ex, 0, wxRIGHT, 6);
    b->AddStretchSpacer();
    b->Add(cl, 0);
    s->Add(b, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
    p_detailsDlg->SetSizer(s);
    ex->Bind(wxEVT_BUTTON, [this](wxCommandEvent& e) { OnUmbrellaExport(e); });
    cl->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { umbrellaDetails(false); });
    p_detailsDlg->Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) { umbrellaDetails(false); });
  }
  p_detailsDlg->Show();
  p_detailsDlg->Raise();
  //  start at the top: SetValue leaves GTK scrolled to the end
  p_detailsText->SetInsertionPoint(0);
  p_detailsText->ShowPosition(0);
  return true;
}

void PullPanel::OnUmbrellaExport(wxCommandEvent&)
{
  ExportFileDialog dlg(this, "Export the PMF", exportCalculation(), "pmf",
                       "CSV files (*.csv)|*.csv");
  if (dlg.ShowModal() != wxID_OK) return;
  if (!umbrellaExport(dlg.GetPath(), p_unit)) umbrellaSay("The PMF could not be exported.");
}

bool PullPanel::exportCsv(const wxString& path)
{
  IPropCalculation *calc = getCalculation();
  const std::string text = pullCsv(p_series,
      calc ? calc->getURL().getFilePathTail() : std::string());
  FILE *out = fopen(path.utf8_str(), "wb");
  if (out == 0) return false;
  const bool ok = fwrite(text.data(), 1, text.size(), out) == text.size();
  return fclose(out) == 0 && ok;
}

void PullPanel::OnExport(wxCommandEvent&)
{
  ExportFileDialog dlg(this, "Export pull run", exportCalculation(), "pull",
                       "CSV files (*.csv)|*.csv");
  if (dlg.ShowModal() != wxID_OK) return;
  if (!exportCsv(dlg.GetPath()))
    wxMessageBox("The file could not be written.", "Export pull run",
                 wxOK | wxICON_ERROR, this);
}
