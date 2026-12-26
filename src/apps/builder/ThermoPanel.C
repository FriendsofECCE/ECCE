#include <atomic>
#include <cstdio>
#include <cstdlib>

#include <wx/choice.h>
#include <wx/grid.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/timer.h>
#include <wx/wrapsizer.h>

#include "dsm/PropertyTask.H"
#include "dsm/VDoc.H"
#include "tdat/PropValue.H"
#include "util/BackgroundWork.H"
#include "util/Ecce.H"

#include "ThermoPanel.H"
#include "wxgui/EnergyUnitPref.H"
#include "wxgui/GridSelection.H"
#include "wxgui/GibbsTreatmentPref.H"

namespace {
const wxWindowID ID_TREATMENT = wxNewId();
const wxWindowID ID_STATE = wxNewId();
const wxWindowID ID_TEMP = wxNewId();
const wxWindowID ID_SIGMA = wxNewId();
const wxWindowID ID_ROTOR = wxNewId();

bool stored(IPropCalculation *c, const char *key, double *v)
{
  PropValue *p = dynamic_cast<PropValue*>(c->getProperty(key));
  if (!p) return false;
  *v = p->value();
  return true;
}
}

struct ThermoPanel::Job {
  std::atomic<bool> done{false};
  ThermoRunResult result;
};

IMPLEMENT_DYNAMIC_CLASS(ThermoPanel, PropertyPanel)

ThermoPanel::ThermoPanel()
  : PropertyPanel(), p_treatment(NULL), p_state(NULL), p_rotor(NULL), p_temp(NULL), p_sigma(NULL),
    p_text(NULL), p_grid(NULL), p_contrib(NULL), p_have(false)
{
}

ThermoPanel::ThermoPanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
  : PropertyPanel(), p_treatment(NULL), p_state(NULL), p_rotor(NULL), p_temp(NULL), p_sigma(NULL),
    p_text(NULL), p_grid(NULL), p_contrib(NULL), p_have(false)
{
  Create(calculation, parent, id, pos, size, style, name);
}

ThermoPanel::~ThermoPanel()
{
  delete p_timer;
}

bool ThermoPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
{
  if (!PropertyPanel::Create(calculation, parent, id, pos, size, style, name)) {
    wxFAIL_MSG( wxT("ThermoPanel creation failed") );
    return false;
  }
  SetSizer(new wxBoxSizer(wxVERTICAL));
  p_body = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
  p_body->SetScrollRate(0, 10);
  p_body->SetSizer(new wxBoxSizer(wxVERTICAL));
  GetSizer()->Add(p_body, 1, wxEXPAND);
  wxWrapSizer *bar = new wxWrapSizer(wxHORIZONTAL);
  bar->Add(new wxStaticText(p_body, wxID_ANY, "Treatment:"), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  p_treatment = new wxChoice(p_body, ID_TREATMENT);
  GibbsTreatmentPref::fill(p_treatment);
  GibbsTreatmentPref::follow(this, [this] {
    GibbsTreatmentPref::select(p_treatment);
    fill();
  });
  bar->Add(p_treatment, 0, wxRIGHT | wxBOTTOM, 12);
  bar->Add(new wxStaticText(p_body, wxID_ANY, "Temperature (K):"), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  double t0 = 298.15;
  stored(calculation, "THERMOTEMP", &t0);
  p_temp = new wxTextCtrl(p_body, ID_TEMP, wxString::Format("%.2f", t0),
                          wxDefaultPosition, wxSize(80, -1),
                          wxTE_PROCESS_ENTER);
  bar->Add(p_temp, 0, wxRIGHT | wxBOTTOM, 12);
  bar->Add(new wxStaticText(p_body, wxID_ANY, "Standard state:"), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  p_state = new wxChoice(p_body, ID_STATE);
  p_state->Append("1 atm");
  p_state->Append("1 M");
  p_state->SetSelection(0);
  bar->Add(p_state, 0, wxRIGHT | wxBOTTOM, 12);
  bar->Add(new wxStaticText(p_body, wxID_ANY, "Symmetry number:"), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  p_sigma = new wxTextCtrl(p_body, ID_SIGMA, wxEmptyString, wxDefaultPosition,
                           wxSize(50, -1), wxTE_PROCESS_ENTER);
  p_sigma->SetHint("as used");
  bar->Add(p_sigma, 0, wxRIGHT | wxBOTTOM, 12);
  bar->Add(new wxStaticText(p_body, wxID_ANY, "Rotor:"), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  p_rotor = new wxChoice(p_body, ID_ROTOR);
  p_rotor->Append("As found");
  p_rotor->Append("Linear");
  p_rotor->Append("Non-linear");
  p_rotor->SetSelection(0);
  bar->Add(p_rotor, 0, wxRIGHT | wxBOTTOM, 12);
  bar->Add(new wxStaticText(p_body, wxID_ANY, "Energy unit:"), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  p_unit = new wxChoice(p_body, wxID_ANY);
  EnergyUnitPref::fill(p_unit);
  p_unit->SetToolTip("The unit of the energies in every energy plot and table; the choice is "
                     "remembered. H and G, total energies, stay in Hartree.");
  p_unit->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
    EnergyUnitPref::set(EnergyUnitPref::selected(p_unit));
  });
  EnergyUnitPref::follow(this, [this] {
    EnergyUnitPref::select(p_unit);
    fillContributions();
  });
  bar->Add(p_unit, 0, wxBOTTOM, 0);
  p_body->GetSizer()->Add(bar, 0, wxEXPAND | wxALL, 4);

  p_text = new wxStaticText(p_body, wxID_ANY, wxEmptyString);
  // No width of its own: the note takes the panel's width and wraps to it.
  p_text->SetMinSize(wxSize(1, -1));
  p_body->GetSizer()->Add(p_text, 0, wxEXPAND | wxLEFT | wxRIGHT, 6);
  p_grid = new wxGrid(p_body, wxID_ANY, wxDefaultPosition, wxSize(1, 110));
  readableSelection(p_grid);
  p_grid->CreateGrid(3, 2);
  p_grid->EnableEditing(false);
  p_body->GetSizer()->Add(p_grid, 0, wxEXPAND | wxALL, 3);
  p_contrib = new wxGrid(p_body, wxID_ANY, wxDefaultPosition, wxSize(1, 150));
  readableSelection(p_contrib);
  p_contrib->CreateGrid(5, 5);
  p_contrib->EnableEditing(false);
  p_body->GetSizer()->Add(p_contrib, 0, wxEXPAND | wxALL, 3);

  // The panel has no real width while it is built, so the note is wrapped
  // from its own text again whenever the panel is sized.
  Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
    e.Skip();
    if (e.GetSize().x != p_wrapWidth) CallAfter(&ThermoPanel::rewrap);
  });
  Bind(wxEVT_CHOICE, &ThermoPanel::OnChange, this, ID_TREATMENT);
  Bind(wxEVT_CHOICE, &ThermoPanel::OnChange, this, ID_STATE);
  Bind(wxEVT_TEXT_ENTER, &ThermoPanel::OnChange, this, ID_TEMP);
  Bind(wxEVT_CHOICE, &ThermoPanel::OnChange, this, ID_ROTOR);
  Bind(wxEVT_TEXT_ENTER, &ThermoPanel::OnChange, this, ID_SIGMA);
  p_sigma->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) {
    e.Skip();
    wxCommandEvent c;
    OnChange(c);
  });
  p_temp->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) {
    e.Skip();
    wxCommandEvent c;
    OnChange(c);
  });
  fill();
  return true;
}

void ThermoPanel::fill()
{
  IPropCalculation *calc = getCalculation();
  double kelvin = atof(p_temp->GetValue().utf8_str());
  if (kelvin <= 0) kelvin = 298.15;
  const int sigma = atoi(p_sigma->GetValue().utf8_str());
  const int state = p_state->GetSelection(), rotor = p_rotor->GetSelection();
  p_job.reset();   // an answer to older choices is dropped
  if (!calc) {
    show(ThermoRunResult());
    return;
  }
  //  A program of its own, up to seconds for a large molecule: the window
  //  does not wait for it.
  auto job = std::make_shared<Job>();
  p_job = job;
  ThermoRunResult busy;
  busy.error = "being calculated";
  show(busy);
  if (!p_timer) {
    p_timer = new wxTimer();
    p_timer->Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
      finish(0);
    });
  }
  p_timer->Start(50);
  const std::string url = calc->getURL().toString();
  try {
    BackgroundWork::start([job, url, kelvin, state, sigma, rotor]() {
      try {
        job->result = runThermo(url, kelvin, state == 1, sigma > 0 ? sigma : 0, rotor);
      } catch (...) {
        job->result.error = "ecce-thermo could not be run.";
      }
      job->done = true;
    });
  } catch (...) {   // no thread to be had
    job->result.error = "ecce-thermo could not be run.";
    job->done = true;
  }
}

bool ThermoPanel::finish(int milliseconds)
{
  for (int waited = 0; p_job && !p_job->done; waited += 10) {
    if (waited >= milliseconds) return false;   // the timer goes on looking
    wxMilliSleep(10);
  }
  if (p_timer) p_timer->Stop();
  if (!p_job) return true;
  const std::shared_ptr<Job> ready = p_job;
  p_job.reset();
  show(ready->result);
  return true;
}

void ThermoPanel::show(const ThermoRunResult& r)
{
  IPropCalculation *calc = getCalculation();
  const std::string cli = GibbsTreatmentPref::selected(p_treatment);
  p_have = false;
  p_error.clear();
  wxString msg;
  const ThermoValue *v = r.ok ? r.find(cli) : 0;
  if (!v) {
    p_error = r.error.empty() ? "no values" : r.error;
    msg = p_job ? wxString("The values are being calculated.") : "No recomputed values: " + wxString::FromUTF8(p_error.c_str());
  } else {
    p_have = true;
    p_value = *v;
    if (!r.symmetry.empty()) msg += wxString::FromUTF8(r.symmetry.c_str()) + "\n";
    for (const std::string& n : r.notes) msg += wxString::FromUTF8(n.c_str()) + "\n";
  }
  msg.Trim();
  p_note = msg;
  p_text->Show(!msg.empty());
  rewrap();

  PropertyTask *task = dynamic_cast<PropertyTask*>(calc);
  const std::string code = task ?
      task->getProp(VDoc::getEcceNamespace() + ":application") : std::string();
  p_grid->SetColLabelValue(0, "Recomputed (ecce-thermo)");
  p_grid->SetColLabelValue(1, wxString::FromUTF8(
      ((code.empty() ? std::string("The code") : code) + "'s own").c_str()));
  p_grid->SetRowLabelValue(0, "H (Hartree)");
  p_grid->SetRowLabelValue(1, "S (J/mol/K)");
  p_grid->SetRowLabelValue(2, "G (Hartree)");
  double h = 0, ts = 0, g = 0, tt = 0;
  const bool haveStored = calc && stored(calc, "ENTHALPY", &h) &&
                          stored(calc, "ENTROPY", &ts) && stored(calc, "EGIBBS", &g);
  stored(calc, "THERMOTEMP", &tt);
  for (int row = 0; row < 3; row++) {
    const double mine[3] = {p_value.H, p_value.S, p_value.G};
    // ENTROPY is stored as T*S in Hartree.
    const double theirs[3] = {h, tt > 0 ? ts / tt * 4.3597447222071e-18 * 6.02214076e23 : 0, g};
    p_grid->SetCellValue(row, 0, p_have ?
        wxString::Format(row == 1 ? "%.3f" : "%.6f", mine[row]) : wxString("-"));
    p_grid->SetCellValue(row, 1, haveStored && (row != 1 || tt > 0) ?
        wxString::Format(row == 1 ? "%.3f" : "%.6f", theirs[row]) : wxString("-"));
  }
  // Measure the descriptive labels, not CreateGrid's initial row numbers.
  // Keep these widths when the viewport narrows; wxGrid scrolls the cells.
  p_grid->SetRowLabelSize(wxGRID_AUTOSIZE);
  p_grid->AutoSizeColumns();
  // Reserve the horizontal scrollbar's height so all three rows stay visible.
  int height = p_grid->GetColLabelSize() +
      wxSystemSettings::GetMetric(wxSYS_HSCROLL_Y, p_grid) +
      p_grid->GetSize().y - p_grid->GetClientSize().y;
  for (int row = 0; row < p_grid->GetNumberRows(); ++row)
    height += p_grid->GetRowSize(row);
  p_grid->SetMinSize(wxSize(1, height));
  fillContributions();
}

void ThermoPanel::fillContributions()
{
  // Contributions (#1044): U without and with ZPE, S, Cv; Cp only as a total.
  static const char *const rows[5] = {"Translational", "Rotational", "Vibrational",
                                      "Electronic", "Total"};
  const EnergyUnitChoice::Unit unit = EnergyUnitPref::get();
  const std::string in = std::string(" (") + EnergyUnitChoice::name(unit) + ")";
  const std::string cols[5] = {
      "U" + in, "U + ZPE" + in, "S (J K\xE2\x81\xBB\xC2\xB9 mol\xE2\x81\xBB\xC2\xB9)",
      "C_V (J K\xE2\x81\xBB\xC2\xB9 mol\xE2\x81\xBB\xC2\xB9)",
      "C_P (J K\xE2\x81\xBB\xC2\xB9 mol\xE2\x81\xBB\xC2\xB9)"};
  for (int c = 0; c < 5; c++) p_contrib->SetColLabelValue(c, wxString::FromUTF8(cols[c].c_str()));
  const bool hc = p_have && p_value.haveContrib;
  for (int row = 0; row < 5; row++) {
    p_contrib->SetRowLabelValue(row, rows[row]);
    double u = 0, s = 0, cv = 0;
    if (row < 4) {
      u = p_value.U[row]; s = p_value.Sc[row]; cv = p_value.Cv[row];
    } else {
      for (int i = 0; i < 4; i++) u += p_value.U[i];
      s = p_value.S; cv = p_value.cv;
    }
    const double uz = u + (row == 2 || row == 4 ? p_value.zpe : 0.0);
    p_contrib->SetCellValue(row, 0, hc ? wxString(EnergyUnitChoice::textFromKJ(u, unit, 3)) : wxString("-"));
    p_contrib->SetCellValue(row, 1, hc ? wxString(EnergyUnitChoice::textFromKJ(uz, unit, 3)) : wxString("-"));
    p_contrib->SetCellValue(row, 2, hc ? wxString::Format("%.3f", s) : wxString("-"));
    p_contrib->SetCellValue(row, 3, hc ? wxString::Format("%.3f", cv) : wxString("-"));
    p_contrib->SetCellValue(row, 4, hc && row == 4 ? wxString::Format("%.3f", p_value.cp)
                                                   : wxString(""));
  }
  p_contrib->SetRowLabelSize(wxGRID_AUTOSIZE);
  p_contrib->AutoSizeColumns();
  int ch = p_contrib->GetColLabelSize() +
      wxSystemSettings::GetMetric(wxSYS_HSCROLL_Y, p_contrib) +
      p_contrib->GetSize().y - p_contrib->GetClientSize().y;
  for (int row = 0; row < p_contrib->GetNumberRows(); ++row)
    ch += p_contrib->GetRowSize(row);
  p_contrib->SetMinSize(wxSize(1, ch));
  p_body->FitInside();
  Layout();
}

std::string ThermoPanel::contribText() const
{
  std::string t = "columns";
  for (int c = 0; p_contrib && c < p_contrib->GetNumberCols(); c++)
    t += "|" + std::string(p_contrib->GetColLabelValue(c).utf8_str());
  t += "\n";
  for (int row = 0; p_contrib && row < p_contrib->GetNumberRows(); row++) {
    t += std::string(p_contrib->GetRowLabelValue(row).utf8_str());
    for (int c = 0; c < p_contrib->GetNumberCols(); c++)
      t += "|" + std::string(p_contrib->GetCellValue(row, c).utf8_str());
    t += "\n";
  }
  return t;
}

void ThermoPanel::rewrap()
{
  const int width = p_body->GetClientSize().x;
  if (width < 40) return;   // not laid out yet
  p_wrapWidth = GetSize().x;
  p_text->SetLabel(p_note);   // drops the line breaks of the previous wrap
  p_text->Wrap(width - 12);
  p_text->InvalidateBestSize();
  p_body->FitInside();
  Layout();
}

void ThermoPanel::OnChange(wxCommandEvent& e)
{
  if (IsBeingDeleted()) return;    // a field loses the focus while the panel closes
  if (e.GetId() == ID_TREATMENT)   // redraws this panel too
    GibbsTreatmentPref::set(GibbsTreatmentPref::selected(p_treatment));
  else
    fill();
}

bool ThermoPanel::setChoice(const std::string& treatment, double kelvin, bool oneMolar,
                            int waitMs)
{
  const std::vector<ThermoTreatmentInfo>& t = thermoTreatments();
  for (size_t i = 0; i < t.size(); i++)
    if (treatment == t[i].cli) {
      p_treatment->SetSelection((int)i);
      p_temp->SetValue(wxString::Format("%.2f", kelvin));
      p_state->SetSelection(oneMolar ? 1 : 0);
      fill();
      finish(waitMs);
      return true;
    }
  return false;
}

void ThermoPanel::setSymmetry(int sigma, int rotor)
{
  p_sigma->SetValue(sigma > 0 ? wxString::Format("%d", sigma) : wxString());
  p_rotor->SetSelection(rotor);
  fill();
  finish(60000);
}

bool ThermoPanel::shown(ThermoValue *v) const
{
  if (p_have && v) *v = p_value;
  return p_have;
}
