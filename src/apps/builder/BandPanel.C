#include <cmath>
#include <fstream>

#include <wx/button.h>
#include <wx/dcmemory.h>
#include <wx/filedlg.h>
#include <wx/image.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/wrapsizer.h>

#include "tdat/PropTable.H"
#include "tdat/PropValue.H"
#include "dsm/IPropCalculation.H"
#include "XYPlotCanvas.H"

#include "BandPanel.H"

namespace {
const wxWindowID ID_WINDOW = wxNewId();
const wxWindowID ID_ALL = wxNewId();
const wxWindowID ID_CSV = wxNewId();
const wxWindowID ID_PNG = wxNewId();

wxString U8(const std::string& s) { return wxString::FromUTF8(s.c_str()); }
}

IMPLEMENT_DYNAMIC_CLASS(BandPanel, PropertyPanel)

BandPanel::BandPanel()
  : PropertyPanel(), p_canvas(NULL), p_text(NULL), p_from(NULL), p_to(NULL)
{
}

BandPanel::BandPanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
  : PropertyPanel(), p_canvas(NULL), p_text(NULL), p_from(NULL), p_to(NULL)
{
  Create(calculation, parent, id, pos, size, style, name);
}

BandPanel::~BandPanel()
{
}

bool BandPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
{
  if (!PropertyPanel::Create(calculation, parent, id, pos, size, style, name)) {
    wxFAIL_MSG( wxT("BandPanel creation failed") );
    return false;
  }
  SetSizer(new wxBoxSizer(wxVERTICAL));
  p_text = new wxStaticText(this, wxID_ANY, wxEmptyString);
  GetSizer()->Add(p_text, 0, wxEXPAND | wxALL, 4);

  //  Wraps in a narrow dock.
  wxWrapSizer *bar = new wxWrapSizer(wxHORIZONTAL);
  auto field = [&](const char *label, wxTextCtrl **out) {
    wxBoxSizer *pair = new wxBoxSizer(wxHORIZONTAL);
    pair->Add(new wxStaticText(this, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
    *out = new wxTextCtrl(this, ID_WINDOW, wxEmptyString, wxDefaultPosition,
                          wxDefaultSize, wxTE_PROCESS_ENTER);
    (*out)->SetMinSize(wxSize((*out)->GetTextExtent("-00.00").x + 24, -1));
    pair->Add(*out, 0, wxLEFT, 3);
    bar->Add(pair, 0, wxRIGHT | wxBOTTOM, 8);
  };
  field("From (eV)", &p_from);
  field("To (eV)", &p_to);
  bar->Add(new wxButton(this, ID_ALL, "All"), 0, wxRIGHT | wxBOTTOM, 6);
  bar->Add(new wxButton(this, ID_CSV, "Export .csv..."), 0, wxRIGHT | wxBOTTOM, 6);
  bar->Add(new wxButton(this, ID_PNG, "Export .png..."), 0, wxBOTTOM, 6);
  GetSizer()->Add(bar, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);

  p_canvas = new XYPlotCanvas(this);
  p_canvas->SetMinSize(wxSize(260, 220));
  p_canvas->setShowKey(false);
  p_canvas->setLinesAsXTicks(true);
  GetSizer()->Add(p_canvas, 1, wxEXPAND);

  Bind(wxEVT_TEXT_ENTER, &BandPanel::OnWindow, this, ID_WINDOW);
  Bind(wxEVT_BUTTON, &BandPanel::OnAll, this, ID_ALL);
  Bind(wxEVT_BUTTON, &BandPanel::OnExportCsv, this, ID_CSV);
  Bind(wxEVT_BUTTON, &BandPanel::OnExportPng, this, ID_PNG);
  load();
  return true;
}

void BandPanel::load()
{
  IPropCalculation *calc = getCalculation();
  PropTable *bands = calc ? dynamic_cast<PropTable*>(calc->getProperty("BANDS")) : 0;
  PropTable *path = calc ? dynamic_cast<PropTable*>(calc->getProperty("BANDPATH")) : 0;
  if (!bands || !path || bands->rows() < 1 || bands->columns() < 1) {
    p_text->SetLabel("No band structure in this calculation.");
    return;
  }
  BandPlotInput in;
  const int n = bands->rows(), nb = bands->columns();
  in.bands = nb;
  for (int i = 0; i < n; i++)
    for (int b = 0; b < nb; b++) in.energies.push_back(bands->value(i, b));
  //  BANDPATH columns: distance, then k; a mismatch is BandPlot's to report.
  if (path->rows() == n && path->columns() >= 1) {
    const std::vector<std::string> *names = path->rowLabels();
    for (int i = 0; i < n; i++) {
      in.distance.push_back(path->value(i, 0));
      std::vector<double> k;
      for (int c = 1; c < path->columns(); c++) k.push_back(path->value(i, c));
      in.k.push_back(k);
      in.labels.push_back(names && i < (int)names->size() ? (*names)[i] : "-");
    }
  }
  auto number = [&](const char *key, double none) {
    PropValue *v = dynamic_cast<PropValue*>(calc->getProperty(key));
    return v ? v->value() : none;
  };
  in.fermi = number("EFERMI", NAN);
  in.filled = (int)number("BANDFILL", 0);
  in.reportedGap = number("BANDGAP", NAN);
  p_band.reset(new BandPlot(in));
  double lo, hi;
  p_band->defaultRange(&lo, &hi);
  draw(lo, hi);
}

void BandPanel::draw(double lo, double hi)
{
  p_canvas->clearCurves();
  p_canvas->clearVLines();
  p_text->SetLabel(text());
  p_text->Wrap(std::max(200, GetClientSize().x - 12));
  if (!p_band || !p_band->problem().empty()) {
    if (p_band) p_canvas->setMessage(U8(p_band->problem()));
    return;
  }
  p_canvas->setMessage(wxEmptyString);
  const wxColour full(30, 90, 190), empty(210, 90, 30);
  const int filled = p_band->filled();
  for (int b = 0; b < p_band->bands(); b++)
    for (const BandPlot::Segment& s : p_band->segments()) {
      std::vector<double> x, y;
      for (int i = s.from; i <= s.to; i++) { x.push_back(p_band->x(i)); y.push_back(p_band->energy(i, b)); }
      const int c = p_canvas->addCurve(x, y, wxString(), b, XYPlotCanvas::LINE);
      p_canvas->setCurveColour(c, filled && b >= filled ? empty : full);
    }
  for (const BandPlot::Corner& c : p_band->corners())
    p_canvas->addVLine(c.x, U8(c.label));
  p_canvas->setYAxisLabel(U8(p_band->axisLabel()));
  setWindow(lo, hi);
  if (p_from) {
    p_from->ChangeValue(wxString::Format("%.2f", lo));
    p_to->ChangeValue(wxString::Format("%.2f", hi));
  }
}

wxString BandPanel::text() const
{
  if (!p_band) return "No band structure in this calculation.";
  if (!p_band->problem().empty()) return U8(p_band->problem());
  return U8(p_band->words());
}

void BandPanel::setWindow(double lo, double hi)
{
  if (!p_canvas) return;
  if (hi > lo) p_canvas->setYRange(lo, hi);
  else p_canvas->setYRange(0, 0);
  if (p_from && hi > lo) {
    p_from->ChangeValue(wxString::Format("%.2f", lo));
    p_to->ChangeValue(wxString::Format("%.2f", hi));
  }
}

void BandPanel::OnWindow(wxCommandEvent&)
{
  double lo, hi;
  if (p_from->GetValue().ToDouble(&lo) && p_to->GetValue().ToDouble(&hi) && hi > lo)
    setWindow(lo, hi);
}

void BandPanel::OnAll(wxCommandEvent&)
{
  if (!p_band) return;
  double lo, hi;
  p_band->fullRange(&lo, &hi);
  setWindow(lo, hi);
}

bool BandPanel::exportCsv(const wxString& path)
{
  if (!p_band) return false;
  std::ofstream out(path.ToStdString(), std::ios::binary);
  if (!out) return false;
  out << p_band->csv();
  return (bool)out;
}

bool BandPanel::exportPng(const wxString& path, int width, int height)
{
  if (!p_band || !p_band->problem().empty()) return false;
  static bool handlers = false;
  if (!handlers) { wxInitAllImageHandlers(); handlers = true; }
  wxBitmap bmp(width, height);
  {
    wxMemoryDC dc(bmp);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    p_canvas->paintOnto(dc, wxSize(width, height));
  }
  return bmp.SaveFile(path, wxBITMAP_TYPE_PNG);
}

void BandPanel::OnExportCsv(wxCommandEvent&)
{
  wxFileDialog d(this, "Export band structure", "", "bands.csv", "CSV (*.csv)|*.csv",
                 wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (d.ShowModal() == wxID_OK) exportCsv(d.GetPath());
}

void BandPanel::OnExportPng(wxCommandEvent&)
{
  wxFileDialog d(this, "Export plot", "", "bands.png", "PNG (*.png)|*.png",
                 wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (d.ShowModal() == wxID_OK) exportPng(d.GetPath());
}
