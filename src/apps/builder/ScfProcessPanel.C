#include <algorithm>
#include <cmath>

#include <wx/button.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "tdat/PropString.H"
#include "tdat/PropTable.H"
#include "tdat/PropVector.H"
#include "dsm/IPropCalculation.H"
#include "wxgui/PlaybackControl.H"
#include "PlaybackExtras.H"
#include "XYPlotCanvas.H"

#include "ScfProcessPanel.H"

namespace {
const double EV = 27.211386245988;
//  Core levels lie so deep that they would flatten the others into a line.
const double DEEP = 40.0;

wxString U(const char *s) { return wxString::FromUTF8(s); }

//  With a real minus sign.
wxString number(const char *format, double v)
{
  wxString s = wxString::Format(format, v);
  s.Replace("-", U("−"));
  return s;
}
}

IMPLEMENT_DYNAMIC_CLASS(ScfProcessPanel, PropertyPanel)

ScfProcessPanel::ScfProcessPanel() : PropertyPanel()
{
}

ScfProcessPanel::~ScfProcessPanel()
{
  delete p_extras;
}

bool ScfProcessPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
{
  if (!PropertyPanel::Create(calculation, parent, id, pos, size, style, name)) {
    wxFAIL_MSG( wxT("ScfProcessPanel creation failed") );
    return false;
  }
  SetSizer(new wxBoxSizer(wxVERTICAL));
  //  The step controls stay next to the plot when a low pane puts it first.
  p_slider = new wxSlider(this, wxID_ANY, 1, 1, 2, wxDefaultPosition, wxDefaultSize, wxSL_HORIZONTAL);
  GetSizer()->Add(p_slider, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  const wxWindowID playId = wxNewId();
  p_playback = new PlaybackControl(this, playId);
  p_playback->SetDelay(&p_delay);
  GetSizer()->Add(p_playback, 0, wxLEFT | wxRIGHT, 4);
  p_extras = new PlaybackExtras(this, GetSizer(), &p_delay, p_playback, playbackloop::OFF);

  p_wordsText = new wxStaticText(this, wxID_ANY, wxEmptyString);
  GetSizer()->Add(p_wordsText, 0, wxEXPAND | wxALL, 4);
  p_sumText = new wxStaticText(this, wxID_ANY, wxEmptyString);
  GetSizer()->Add(p_sumText, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

  //  Not a wxCollapsiblePane: it resizes the docked frame.
  p_fold = new wxButton(this, wxID_ANY, U("▸ Equations"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT | wxBORDER_NONE);
  p_fold->SetToolTip("The equations of this method and what its functional is made of");
  GetSizer()->Add(p_fold, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4);
  //  A few lines high with a scroll bar, so that the plots keep their room.
  p_equationText = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(-1, 130),
                                  wxTE_MULTILINE | wxTE_READONLY | wxTE_WORDWRAP);
  GetSizer()->Add(p_equationText, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
  p_equationText->Hide();
  p_fold->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { unfold(!p_equationText->IsShown()); });

  auto plot = [&](const char *title, const char *y) {
    XYPlotCanvas *c = new XYPlotCanvas(this);
    c->SetMinSize(wxSize(240, 150));
    c->setTitle(U(title));
    c->setXAxisLabel("Step");
    c->setYAxisLabel(U(y));
    c->setIntegerX(true);
    c->setPointHandler([this](int, int index) { showStep(index + 1); });
    GetSizer()->Add(c, 1, wxEXPAND);
    return c;
  };
  p_energyPlot = plot("Energy terms, measured from their last value", "E − E(last) / hartree");
  p_energyPlot->setZeroLine(true);
  p_levelPlot = plot("Orbital energies next to the gap", "ε / eV");
  p_note = new wxStaticText(this, wxID_ANY, wxEmptyString);
  GetSizer()->Add(p_note, 0, wxEXPAND | wxALL, 4);

  p_slider->Bind(wxEVT_SLIDER, [this](wxCommandEvent&) { showStep(p_slider->GetValue()); });
  Bind(wxEventTypeTag<wxCommandEvent>(wxEVT_PLAYBACK_TICK_EVENT), &ScfProcessPanel::OnPlayback, this, playId);
  Bind(wxEventTypeTag<wxCommandEvent>(wxEVT_PLAYBACK_LOOP_EVENT), &ScfProcessPanel::OnPlayback, this, playId);
  //  The panel is filled before it has its width, and docks change it.
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) { wrapText(); event.Skip(); });
  load();
  return true;
}

ScfProcessPanel::Levels ScfProcessPanel::levels(const char *key, const char *occupationKey) const
{
  Levels found;
  IPropCalculation *calc = getCalculation();
  PropTable *t = calc ? dynamic_cast<PropTable*>(calc->getProperty(key)) : 0;
  PropVector *o = calc ? dynamic_cast<PropVector*>(calc->getProperty(occupationKey)) : 0;
  if (!t || !o || t->rows() != steps() || t->columns() != o->rows()) return found;
  for (int j = 0; j < t->columns(); j++) found.occupation.push_back(o->value(j));
  for (int i = 0; i < t->rows(); i++) {
    std::vector<double> row;
    for (int j = 0; j < t->columns(); j++) row.push_back(t->value(i, j) * EV);
    found.energy.push_back(row);
  }
  return found;
}

void ScfProcessPanel::load()
{
  IPropCalculation *calc = getCalculation();
  PropTable *t = calc ? dynamic_cast<PropTable*>(calc->getProperty("SCFSTEPS")) : 0;
  p_steps.clear();
  p_levels.clear();
  if (t && t->columns() >= COLUMNS)
    for (int i = 0; i < t->rows(); i++) {
      std::vector<double> row;
      for (int j = 0; j < COLUMNS; j++) row.push_back(t->value(i, j));
      p_steps.push_back(row);
    }
  for (int spin = 0; spin < 2; spin++) {
    Levels l = spin ? levels("SCFLEVELSBETA", "SCFLEVELOCCBETA") : levels("SCFLEVELS", "SCFLEVELOCC");
    if (!l.energy.empty()) p_levels.push_back(l);
  }
  PropString *equations = calc ? dynamic_cast<PropString*>(calc->getProperty("SCFEQUATIONS")) : 0;
  p_equations = equations ? U(equations->value().c_str()) : wxString();
  p_equations.Replace(" | ", "\n");
  p_equations.Replace("SCe", U("SCε"));
  p_equations.Replace("; e: ", U("; ε: "));
  p_equationText->ChangeValue(p_equations);
  p_fold->Show(!p_equations.empty());
  const int n = steps();
  p_slider->Enable(n > 1);
  p_slider->SetRange(1, std::max(2, n));
  p_playback->Enable(n > 1);
  p_playback->SetStopIndex(n ? (long)n - 1 : 0L);
  draw();
  showStep(1);
}

void ScfProcessPanel::draw()
{
  static const char *const names[] = {"One-electron", "Coulomb", "Exact exchange", "Exchange-correlation",
                                      "Nuclear", "Solvent", "Dispersion", "Total"};
  p_energyPlot->clearCurves();
  p_levelPlot->clearCurves();
  const int n = steps();
  if (!n) return;
  std::vector<double> x;
  for (int i = 0; i < n; i++) x.push_back(i + 1);
  for (int c = ONE; c <= TOTAL; c++) {
    std::vector<double> y;
    double most = 0;
    for (int i = 0; i < n; i++) {
      y.push_back(p_steps[i][c] - p_steps[n - 1][c]);
      most = std::max(most, std::fabs(y.back()));
    }
    //  The nuclear repulsion, and terms this method does not have, never move.
    if (most > 1e-9 || c == TOTAL) p_energyPlot->addCurve(x, y, names[c], c);
  }
  bool deep = false;
  const wxColour full(30, 90, 190), empty(210, 90, 30);
  bool named[2] = {false, false};
  for (size_t spin = 0; spin < p_levels.size(); spin++) {
    const Levels& l = p_levels[spin];
    double homo = -1e30;
    for (size_t j = 0; j < l.occupation.size(); j++)
      if (l.occupation[j] > 0) homo = std::max(homo, l.energy[n - 1][j]);
    for (size_t j = 0; j < l.occupation.size(); j++) {
      const bool filled = l.occupation[j] > 0;
      if (filled && l.energy[n - 1][j] < homo - DEEP) { deep = true; continue; }
      std::vector<double> y;
      for (int i = 0; i < n; i++) y.push_back(l.energy[i][j]);
      const int c = p_levelPlot->addCurve(x, y, named[filled] ? "" : filled ? "Occupied" : "Empty", filled ? 0 : 1,
                                          spin ? XYPlotCanvas::LINE : XYPlotCanvas::LINE_MARKERS);
      p_levelPlot->setCurveColour(c, filled ? full : empty);
      named[filled] = true;
    }
  }
  wxString note = "Click a point to go to its step. A term that stays the same is not drawn.";
  if (deep) note += U(" Levels more than 40 eV below the highest occupied one are not drawn.");
  if (p_levels.size() > 1) note += U(" Levels with markers: spin α; plain lines: spin β.");
  p_note->SetLabel(note);
}

void ScfProcessPanel::showStep(int step)
{
  const int n = steps();
  if (!n) {
    p_words = "No SCF steps are stored for this calculation.";
    p_sum.clear();
    wrapText();
    return;
  }
  p_step = std::max(1, std::min(step, n)) - 1;
  p_slider->SetValue(p_step + 1);
  p_playback->SetCurrentStep((long)p_step);
  for (XYPlotCanvas *c : {p_energyPlot, p_levelPlot}) {
    c->clearVLines();
    c->addVLine(p_step + 1, wxEmptyString);
  }

  const std::vector<double>& now = p_steps[p_step];
  bool dft = false;
  for (const std::vector<double>& s : p_steps) dft = dft || s[XC] != 0;
  const bool two = p_levels.size() > 1;
  p_words = wxString::Format("Step %d of %d. ", p_step + 1, n);
  p_words += p_step ? "The occupied orbitals of the step before give the electron density. "
                    : "The run begins with a guessed electron density. ";
  p_words += dft ? U("With it the program builds the Kohn–Sham matrix F, which holds the exchange-correlation potential, "
                     "and solves the Kohn–Sham equations FC = SCε")
                 : two ? U("With it the program builds a Fock matrix F for each spin and solves FC = SCε "
                           "(Roothaan–Hall equations, here one set per spin)")
                       : U("With it the program builds the Fock matrix F and solves the Roothaan–Hall equations FC = SCε");
  p_words += " for new orbitals. ";
  p_words += number("The energy of this density is %.6f hartree", now[TOTAL]);
  if (p_step) {
    const double change = now[TOTAL] - p_steps[p_step - 1][TOTAL];
    p_words += U(", ") + wxString::Format("%.2g hartree ", std::fabs(change)) + (change > 0 ? "higher" : "lower") + " than in the step before";
  }
  p_words += wxString::Format(". The largest orbital gradient (DIIS error) is %.1e; it is zero when the density gives itself back.",
                              now[GRADIENT]);
  for (size_t spin = 0; spin < p_levels.size(); spin++) {
    const Levels& l = p_levels[spin];
    double homo = -1e30, lumo = 1e30;
    for (size_t j = 0; j < l.occupation.size(); j++) {
      if (l.occupation[j] > 0) homo = std::max(homo, l.energy[p_step][j]);
      else lumo = std::min(lumo, l.energy[p_step][j]);
    }
    if (homo > -1e29 && lumo < 1e29)
      p_words += (two ? U(spin ? " HOMO–LUMO gap, spin β: " : " HOMO–LUMO gap, spin α: ") : U(" HOMO–LUMO gap: ")) +
                 number("%.2f eV.", lumo - homo);
  }
  if (p_step == n - 1) p_words += " This is the last step: its energy and orbitals are the results of the run.";

  static const char *const names[] = {"one-electron", "Coulomb", "exact exchange", "exchange-correlation",
                                      "nuclear", "solvent", "dispersion"};
  p_sum = number("Total %.6f hartree =", now[TOTAL]);
  for (int c = ONE; c < TOTAL; c++) {
    if (now[c] == 0) continue;
    p_sum += (now[c] < 0 ? U(" − ") : wxString(c == ONE ? " " : " + ")) + wxString::Format("%.6f (%s)", std::fabs(now[c]), names[c]);
  }
  wrapText();
}

void ScfProcessPanel::wrapText()
{
  if (!p_note) return;
  const int width = GetClientSize().x - 12;
  const wxString note = p_note->GetLabel();
  auto put = [&](wxStaticText *t, wxString s) {
    s.Replace("\n", " ");
    t->SetLabel(s);
    if (width > 80) t->Wrap(width);
  };
  put(p_wordsText, p_words);
  put(p_sumText, p_sum);
  if (width != p_wrapped) put(p_note, note);
  p_wrapped = width;
  Layout();
}

void ScfProcessPanel::unfold(bool open)
{
  open = open && !p_equations.empty();
  p_fold->SetLabel(U(open ? "▾ Equations" : "▸ Equations"));
  p_equationText->Show(open);
  Layout();
}

void ScfProcessPanel::play(bool on)
{
  p_playback->PressPlay(on && steps() > 1);
}

bool ScfProcessPanel::playing() const
{
  return p_playback && p_playback->IsPlaying();
}

// With Repeat back and forth the control's wrap becomes a reversal, as in the
// path panels.
void ScfProcessPanel::OnPlayback(wxCommandEvent& event)
{
  //  A hidden tab must not go on drawing.
  if (!IsShownOnScreen()) {
    p_playback->Pause();
    return;
  }
  long at = event.GetExtraLong();
  if (event.GetEventType() == wxEVT_PLAYBACK_LOOP_EVENT && p_extras->repeat() == playbackloop::BACK_AND_FORTH && steps() > 0) {
    const playbackloop::Pos p = playbackloop::next(
        event.GetInt() ? playbackloop::Pos{steps() - 1, 1} : playbackloop::Pos{0, -1}, steps());
    p_playback->SetStepSize(p.dir);
    at = p.cur;
  }
  showStep((int)at + 1);
}
