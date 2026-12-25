#include "RateDetailsDialog.H"

#include <algorithm>
#include <atomic>
#include <sstream>
#include <vector>

#include <wx/button.h>
#include <wx/display.h>
#include <wx/filedlg.h>
#include <wx/gauge.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#include "util/BackgroundWork.H"
#include "wxgui/ewxGrid.H"

#include "RateBox.H"
#include "XYPlotCanvas.H"

using std::string;
using std::vector;

namespace {

const int kTick = 100;         // ms between looks at the run
const int kGaugeAfter = 10;    // ticks before the progress bar appears

wxString U(const string& s) { return wxString::FromUTF8(s.c_str()); }

}  // namespace

/// Owned by the work and the window together: the window may close first.
struct RateDetailsDialog::Run
{
  RateRequest req;
  RateResult result;
  std::atomic<bool> done{false};
};

RateDetailsDialog::RateDetailsDialog(wxWindow *parent, const RateRequest& req)
  : wxDialog(parent, wxID_ANY, _("Rate constants over temperature"), wxDefaultPosition,
             wxDefaultSize,
             wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX | wxMINIMIZE_BOX),
    p_req(req), p_timer(this)
{
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxBoxSizer *bar = new wxBoxSizer(wxHORIZONTAL);
  auto field = [&](const wxString& label, double value) {
    bar->Add(new wxStaticText(this, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    wxTextCtrl *t = new wxTextCtrl(this, wxID_ANY, wxString::FromCDouble(value), wxDefaultPosition,
                                   wxSize(70, -1), wxTE_PROCESS_ENTER);
    t->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { update(); });
    bar->Add(t, 0, wxRIGHT, 12);
    return t;
  };
  double low = 250, high = 400, step = 25;
  rateRange(req.temperatures, low, high, step);
  p_low = field(_("From T / K"), low);
  p_high = field(_("to"), high);
  p_step = field(_("step"), step);
  p_update = new wxButton(this, wxID_ANY, _("Update"));
  p_update->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { update(); });
  bar->Add(p_update, 0);
  top->Add(bar, 0, wxALL, 8);

  wxBoxSizer *middle = new wxBoxSizer(wxHORIZONTAL);
  p_plot = new XYPlotCanvas(this);
  p_plot->SetMinSize(wxSize(380, 260));
  p_plot->setXAxisLabel(U("1000 K / T"));
  p_plot->setShowKey(true);
  p_plot->setKeyMarkers(true);
  middle->Add(p_plot, 1, wxEXPAND | wxRIGHT, 8);
  p_grid = new ewxGrid(this);
  p_grid->CreateGrid(0, 0);
  p_grid->EnableEditing(false);
  p_grid->SetRowLabelSize(0);
  p_grid->SetMinSize(wxSize(420, 260));
  middle->Add(p_grid, 1, wxEXPAND);
  top->Add(middle, 1, wxEXPAND | wxLEFT | wxRIGHT, 8);

  p_text = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 140),
                          wxTE_MULTILINE | wxTE_READONLY);
  top->Add(p_text, 0, wxEXPAND | wxALL, 8);

  wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
  p_csv = new wxButton(this, wxID_ANY, _("Save as CSV..."));
  p_csv->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { exportCsv(); });
  buttons->Add(p_csv, 0);
  p_gauge = new wxGauge(this, wxID_ANY, 100, wxDefaultPosition, wxSize(160, -1));
  buttons->Add(p_gauge, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRESERVE_SPACE_EVEN_IF_HIDDEN, 12);
  p_gauge->Hide();
  buttons->AddStretchSpacer();
  buttons->Add(new wxButton(this, wxID_CLOSE, _("Close")));
  top->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

  // The smallest size and the first one both fit a 1366 x 768 screen.
  SetSizerAndFit(top);
  const int on = wxDisplay::GetFromWindow(parent ? parent : this);
  const wxRect screen = wxDisplay(on == wxNOT_FOUND ? 0 : on).GetClientArea();
  SetSize(std::min(1100, screen.width - 30), std::min(680, screen.height - 60));

  SetEscapeId(wxID_CLOSE);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Destroy(); }, wxID_CLOSE);
  Bind(wxEVT_TIMER, [this](wxTimerEvent&) { onTimer(); }, p_timer.GetId());
  update();
}

void RateDetailsDialog::update()
{
  RateRequest req = p_req;
  req.csvFile.clear();
  req.temperatures = string(p_low->GetValue().Trim().Trim(false).ToUTF8()) + ":" +
                     string(p_high->GetValue().Trim().Trim(false).ToUTF8()) + ":" +
                     string(p_step->GetValue().Trim().Trim(false).ToUTF8());
  start(req);
}

void RateDetailsDialog::start(const RateRequest& req)
{
  if (p_run) return;
  std::shared_ptr<Run> run = std::make_shared<Run>();
  run->req = req;
  p_run = run;
  p_update->Disable();
  p_csv->Disable();
  p_ticks = 0;
  p_timer.Start(kTick);
  BackgroundWork::start([run]() {
    try { run->result = runRate(run->req); }
    catch (...) { run->result.error = "ecce-rate could not be run."; }
    run->done = true;
  });
}

void RateDetailsDialog::onTimer()
{
  if (!p_run) return;
  if (!p_run->done) {
    if (++p_ticks == kGaugeAfter) p_gauge->Show();
    if (p_ticks >= kGaugeAfter) p_gauge->Pulse();
    return;
  }
  p_timer.Stop();
  p_gauge->Hide();
  const std::shared_ptr<Run> run = p_run;
  p_run.reset();
  p_update->Enable();
  const string file = run->req.csvFile;
  // A file that could not be written leaves the shown numbers as they are.
  if (run->result.ok || file.empty()) {
    p_req = run->req;
    p_result = run->result;
    show();
  }
  p_csv->Enable(p_result.ok);
  if (!file.empty()) {
    p_text->AppendText("\n" + U(run->result.ok ? "Saved in " + file : "Not saved: " + run->result.error));
  }
}

void RateDetailsDialog::show()
{
  const RateResult& r = p_result;
  p_plot->clearCurves();
  p_plot->setYAxisLabel(U("ln (k / " + r.unit + ")"));
  // The lines first, so that none runs over another method's points.
  for (size_t i = 0; i < r.curves.size(); i++) {
    const RateCurve& c = r.curves[i];
    if (c.fitX.empty()) continue;
    p_plot->setCurveThin(p_plot->addCurve(c.fitX, c.fitY, wxString(), (int)i, XYPlotCanvas::LINE), true);
  }
  for (size_t i = 0; i < r.curves.size(); i++) {
    const RateCurve& c = r.curves[i];
    const int points = p_plot->addCurve(c.x, c.y, U(rateMethodName(c.method)), (int)i,
                                        XYPlotCanvas::MARKERS);
    p_plot->setCurveMarker(points, (int)i);
    for (size_t k = 0; k < r.rows.size() && k < c.x.size(); k++)
      p_plot->setPointLabel(points, (int)k, wxString::Format("%g K", r.rows[k].T));
  }

  const vector<string> heads = rateTableHeads(r);
  const vector<vector<string> > cells = rateTableRows(r);
  {
    wxGridUpdateLocker lock(p_grid);
    if (p_grid->GetNumberRows()) p_grid->DeleteRows(0, p_grid->GetNumberRows());
    if (p_grid->GetNumberCols()) p_grid->DeleteCols(0, p_grid->GetNumberCols());
    if (!cells.empty()) {
      p_grid->AppendCols((int)heads.size());
      p_grid->AppendRows((int)cells.size());
      p_grid->SetDefaultCellAlignment(wxALIGN_RIGHT, wxALIGN_CENTRE);
      for (size_t c = 0; c < heads.size(); c++) p_grid->SetColLabelValue((int)c, U(heads[c]));
      for (size_t i = 0; i < cells.size(); i++)
        for (size_t c = 0; c < cells[i].size(); c++)
          p_grid->SetCellValue((int)i, (int)c, U(cells[i][c]));
      p_grid->SetColLabelSize(wxGRID_AUTOSIZE);
      p_grid->AutoSizeColumns();
    }
  }
  p_text->SetValue(U(r.ok ? rateFitsText(r) : r.error));
}

void RateDetailsDialog::saveCsv(const string& file)
{
  RateRequest req = p_req;
  req.csvFile = file;
  start(req);
}

void RateDetailsDialog::exportCsv()
{
  if (!p_result.ok) return;
  wxFileDialog d(this, _("Save rate constants"), "", "rates.csv", "*.csv",
                 wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (d.ShowModal() == wxID_OK) saveCsv(string(d.GetPath().ToUTF8()));
}

string RateDetailsDialog::report()
{
  while (p_run) { wxMilliSleep(20); wxYield(); onTimer(); }
  std::ostringstream o;
  const wxSize client = GetClientSize();
  int outside = 0;
  for (const wxWindow *w : GetChildren()) {
    const wxRect r = w->GetRect();
    if (w->IsShown() && !w->IsTopLevel() &&
        (r.x < 0 || r.y < 0 || r.GetRight() >= client.x || r.GetBottom() >= client.y)) outside++;
  }
  o << "size=" << GetSize().x << "x" << GetSize().y << " min=" << GetMinSize().x << "x"
    << GetMinSize().y << " outside=" << outside << "\n";
  for (int c = 0; c < p_plot->curveCount(); c++) {
    const string name = string(p_plot->curveName(c).ToUTF8());
    o << (name.empty() ? "line" : "points " + name) << ":";
    for (int i = 0; i < p_plot->pointCount(c); i++) o << " " << p_plot->xAt(c, i) << "," << p_plot->yAt(c, i);
    o << "\n";
  }
  for (int i = 0; i < p_grid->GetNumberRows(); i++) {
    o << "row";
    for (int c = 0; c < p_grid->GetNumberCols(); c++) o << " ; " << string(p_grid->GetCellValue(i, c).ToUTF8());
    o << "\n";
  }
  o << string(p_text->GetValue().ToUTF8()) << "\n";
  return o.str();
}
