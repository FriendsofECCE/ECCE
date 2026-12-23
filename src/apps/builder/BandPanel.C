#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

#include <wx/button.h>
#include <wx/dcmemory.h>
#include <wx/filename.h>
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
  : PropertyPanel(), p_canvas(NULL), p_dosCanvas(NULL), p_text(NULL), p_from(NULL), p_to(NULL)
{
}

BandPanel::BandPanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
  : PropertyPanel(), p_canvas(NULL), p_dosCanvas(NULL), p_text(NULL), p_from(NULL), p_to(NULL)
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

  //  Bands and density of states side by side on one energy axis; a canvas
  //  without data is hidden and the other takes its room.
  wxBoxSizer *plots = new wxBoxSizer(wxHORIZONTAL);
  p_canvas = new XYPlotCanvas(this);
  p_canvas->SetMinSize(wxSize(260, 220));
  p_canvas->setShowKey(false);
  p_canvas->setLinesAsXTicks(true);
  plots->Add(p_canvas, 3, wxEXPAND);
  p_dosCanvas = new XYPlotCanvas(this);
  p_dosCanvas->alignBottomWith(p_canvas);   // one energy axis for both
  p_dosCanvas->SetMinSize(wxSize(90, 220));
  p_dosCanvas->setShowKey(false);
  p_dosCanvas->setLinesAsXTicks(true);
  p_dosCanvas->setZeroLine(true);
  p_dosCanvas->Show(false);
  plots->Add(p_dosCanvas, 1, wxEXPAND);
  GetSizer()->Add(plots, 1, wxEXPAND);

  Bind(wxEVT_TEXT_ENTER, &BandPanel::OnWindow, this, ID_WINDOW);
  Bind(wxEVT_BUTTON, &BandPanel::OnAll, this, ID_ALL);
  Bind(wxEVT_BUTTON, &BandPanel::OnExportCsv, this, ID_CSV);
  Bind(wxEVT_BUTTON, &BandPanel::OnExportPng, this, ID_PNG);
  //  The panel is filled before it has its width, and docks change it.
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) { wrapText(); event.Skip(); });
  load();
  return true;
}

void BandPanel::load()
{
  IPropCalculation *calc = getCalculation();
  PropTable *bands = calc ? dynamic_cast<PropTable*>(calc->getProperty("BANDS")) : 0;
  PropTable *path = calc ? dynamic_cast<PropTable*>(calc->getProperty("BANDPATH")) : 0;
  PropTable *dos = calc ? dynamic_cast<PropTable*>(calc->getProperty("DOS")) : 0;
  auto number = [&](const char *key, double none) {
    PropValue *v = calc ? dynamic_cast<PropValue*>(calc->getProperty(key)) : 0;
    return v ? v->value() : none;
  };
  //  DOS columns: energy in eV, states per eV, states below.
  p_dosE.clear(); p_dosD.clear(); p_dosN.clear();
  if (dos && dos->rows() > 1 && dos->columns() >= 3)
    for (int i = 0; i < dos->rows(); i++) {
      p_dosE.push_back(dos->value(i, 0));
      p_dosD.push_back(dos->value(i, 1));
      p_dosN.push_back(dos->value(i, 2));
    }
  //  Spin down and the spin parts of the DOS, same shape as BANDS and DOS.
  p_dosUp.clear(); p_dosDw.clear(); p_dwBands.clear();
  p_dwFilled = (int)number("BANDFILLBETA", 0);
  PropTable *up = calc ? dynamic_cast<PropTable*>(calc->getProperty("DOSALPHA")) : 0;
  PropTable *dw = calc ? dynamic_cast<PropTable*>(calc->getProperty("DOSBETA")) : 0;
  if (dos && up && dw && up->rows() == dos->rows() && dw->rows() == dos->rows() && up->columns() >= 2 && dw->columns() >= 2)
    for (int i = 0; i < dos->rows(); i++) {
      p_dosUp.push_back(up->value(i, 1));
      p_dosDw.push_back(dw->value(i, 1));
    }
  PropTable *bdw = calc ? dynamic_cast<PropTable*>(calc->getProperty("BANDSBETA")) : 0;
  if (bdw && bands && bdw->rows() == bands->rows() && bdw->columns() == bands->columns())
    for (int i = 0; i < bdw->rows(); i++)
      for (int b = 0; b < bdw->columns(); b++) p_dwBands.push_back(bdw->value(i, b));
  p_band.reset();
  p_dosGap = -1;
  p_zero = 0;
  p_axis = "Energy (eV)";
  if (!bands || !path || bands->rows() < 1 || bands->columns() < 1) {
    if (p_dosE.empty()) {
      p_text->SetLabel("No band structure in this calculation.");
      return;
    }
    //  Only a density of states: the Fermi level of the SCF is its zero if it
    //  has one, else the top of the valence band on its grid, else as stored.
    const double fermi = number("EFERMI", NAN);
    const double valence = number("VALENCETOP", NAN), conduction = number("CONDUCTIONBOTTOM", NAN);
    if (!std::isnan(fermi)) { p_zero = fermi; p_axis = "Energy - Fermi level (eV)"; }
    else if (!std::isnan(valence)) {
      p_zero = valence;
      p_axis = "Energy - top of the valence band (eV)";
      if (conduction > valence) p_dosGap = conduction - valence;
    }
    const double top = *std::max_element(p_dosE.begin(), p_dosE.end()) - p_zero;
    const double bottom = *std::min_element(p_dosE.begin(), p_dosE.end()) - p_zero;
    draw(std::max(bottom, -15.0), std::min(top, 15.0));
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
  in.fermi = number("EFERMI", NAN);
  in.filled = (int)number("BANDFILL", 0);
  in.reportedGap = number("BANDGAP", NAN);
  p_band.reset(new BandPlot(in));
  p_zero = p_band->zeroEnergy();
  p_axis = p_band->axisLabel();
  double lo, hi;
  p_band->defaultRange(&lo, &hi);
  draw(lo, hi);
}

//  The long form is cut off beside a low plot; the text above it says the zero.
static std::string shortAxis(const std::string& axis)
{
  if (axis.find("Fermi") != std::string::npos) return "E - EF (eV)";
  if (axis.find("valence") != std::string::npos) return "E - EV (eV)";
  return axis;
}

void BandPanel::wrapText()
{
  const int width = std::max(200, GetClientSize().x - 12);
  if (!p_text || width == p_wrapped) return;
  p_wrapped = width;
  wxString words = text();
  if (p_axis.find("Fermi") != std::string::npos)
    words += " Energies are relative to the Fermi level EF.";
  else if (p_axis.find("valence") != std::string::npos)
    words += " Energies are relative to the top of the valence band EV.";
  p_text->SetLabel(words);
  p_text->Wrap(width);
}

void BandPanel::draw(double lo, double hi)
{
  p_canvas->clearCurves();
  p_canvas->clearVLines();
  p_wrapped = 0;
  wrapText();
  const bool bands = p_band && p_band->problem().empty();
  p_canvas->Show(p_band != NULL);
  p_dosCanvas->Show(!p_dosE.empty());
  p_canvas->setMessage(p_band && !bands ? U8(p_band->problem()) : wxString());
  if (bands) {
    const wxColour full(30, 90, 190), empty(210, 90, 30);
    const int filled = p_band->filled();
    for (int b = 0; b < p_band->bands(); b++)
      for (const BandPlot::Segment& s : p_band->segments()) {
        std::vector<double> x, y;
        for (int i = s.from; i <= s.to; i++) { x.push_back(p_band->x(i)); y.push_back(p_band->energy(i, b)); }
        const int c = p_canvas->addCurve(x, y, wxString(), b, XYPlotCanvas::LINE);
        p_canvas->setCurveColour(c, filled && b >= filled ? empty : full);
      }
    //  Spin down: the same bands, dashed, with the zero of spin up.
    if (!p_dwBands.empty()) {
      const int nb = p_band->bands();
      for (int b = 0; b < nb; b++)
        for (const BandPlot::Segment& s : p_band->segments()) {
          std::vector<double> x, y;
          for (int i = s.from; i <= s.to; i++) { x.push_back(p_band->x(i)); y.push_back(p_dwBands[(size_t)i * nb + b] - p_zero); }
          const int c = p_canvas->addCurve(x, y, wxString(), nb + b, XYPlotCanvas::LINE);
          p_canvas->setCurveColour(c, p_dwFilled && b >= p_dwFilled ? empty : full);
          p_canvas->setCurveStyle(c, true, 1);
        }
    }
    for (const BandPlot::Corner& c : p_band->corners())
      p_canvas->addVLine(c.x, U8(c.label));
    p_canvas->setYAxisLabel(U8(shortAxis(p_axis)));
  }
  p_dosCanvas->setYAxisLabel(bands ? wxString() : U8(shortAxis(p_axis)));
  Layout();
  setWindow(lo, hi);
  if (p_from) {
    p_from->ChangeValue(wxString::Format("%.2f", lo));
    p_to->ChangeValue(wxString::Format("%.2f", hi));
  }
}

//  The curve of the rows inside the window only, so that x is scaled to what
//  is in view; x goes back and forth, which the canvas draws in the order given.
void BandPanel::drawDos(double lo, double hi)
{
  p_dosCanvas->clearCurves();
  p_dosCanvas->clearVLines();
  if (p_dosE.empty()) return;
  std::vector<double> x, y;
  for (size_t i = 0; i < p_dosE.size(); i++) {
    const double e = p_dosE[i] - p_zero;
    if (hi > lo && (e < lo - 1e-9 || e > hi + 1e-9)) continue;
    x.push_back(p_dosD[i]);
    y.push_back(e);
  }
  if (x.size() < 2) return;
  if (!p_dosDw.empty()) {
    //  Two curves, spin up solid and spin down dashed; the key names them.
    std::vector<double> xu, xd, yy;
    for (size_t i = 0; i < p_dosE.size(); i++) {
      const double e = p_dosE[i] - p_zero;
      if (hi > lo && (e < lo - 1e-9 || e > hi + 1e-9)) continue;
      xu.push_back(p_dosUp[i]); xd.push_back(p_dosDw[i]); yy.push_back(e);
    }
    if (yy.size() < 2) return;
    const int u = p_dosCanvas->addCurve(xu, yy, "spin up", 0, XYPlotCanvas::LINE);
    p_dosCanvas->setCurveColour(u, wxColour(30, 90, 190));
    const int d = p_dosCanvas->addCurve(xd, yy, "spin down", 1, XYPlotCanvas::LINE);
    p_dosCanvas->setCurveColour(d, wxColour(190, 60, 30));
    p_dosCanvas->setCurveStyle(d, true, 1);
    p_dosCanvas->setShowKey(true);
    p_dosCanvas->addVLine(0.0, "DOS");
    return;
  }
  const int c = p_dosCanvas->addCurve(x, y, wxString(), 0, XYPlotCanvas::LINE);
  p_dosCanvas->setCurveColour(c, wxColour(30, 90, 190));
  p_dosCanvas->addVLine(0.0, "DOS");
}

wxString BandPanel::text() const
{
  if (!p_band && !p_dosE.empty()) {
    wxString s = wxString::Format("Density of states, %d energies; states per eV and cell.", (int)p_dosE.size());
    if (p_dosGap > 0) s += wxString::Format(" Gap %.2f eV on this grid; zero at the top of the valence band.", p_dosGap);
    if (!p_dosDw.empty()) s += " Spin up solid, spin down dashed.";
    return s;
  }
  if (!p_band) return "No band structure in this calculation.";
  if (!p_band->problem().empty()) return U8(p_band->problem());
  wxString words = U8(p_band->words());
  if (!p_dwBands.empty()) words += " Spin up solid, spin down dashed.";
  return words;
}

void BandPanel::setWindow(double lo, double hi)
{
  if (!p_canvas) return;
  if (hi > lo) p_canvas->setYRange(lo, hi);
  else p_canvas->setYRange(0, 0);
  if (p_dosCanvas) {
    drawDos(lo, hi);
    if (hi > lo) p_dosCanvas->setYRange(lo, hi);
    else p_dosCanvas->setYRange(0, 0);
  }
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
  double lo = 0, hi = 0;
  if (p_band) p_band->fullRange(&lo, &hi);
  else if (!p_dosE.empty()) {
    lo = *std::min_element(p_dosE.begin(), p_dosE.end()) - p_zero;
    hi = *std::max_element(p_dosE.begin(), p_dosE.end()) - p_zero;
  } else return;
  setWindow(lo, hi);
}

bool BandPanel::exportCsv(const wxString& path)
{
  if (!p_band && p_dosE.empty()) return false;
  bool ok = true;
  wxString dosPath = path;
  if (p_band) {
    std::ofstream out(path.ToStdString(), std::ios::binary);
    if (!out) return false;
    out << p_band->csv();
    ok = (bool)out;
    //  The density of states goes to a second file beside it.
    dosPath = wxFileName(path).GetPathWithSep() + wxFileName(path).GetName() + "-dos.csv";
  }
  if (p_dosE.empty()) return ok;
  std::ofstream out(dosPath.ToStdString(), std::ios::binary);
  if (!out) return false;
  char line[160];
  out << "# Density of states; zero of energy " << p_zero << " eV as stored\n"
      << "Energy (eV),Energy - zero (eV),States per eV and cell,States below"
      << (p_dosDw.empty() ? "" : ",Spin up per eV,Spin down per eV") << "\n";
  for (size_t i = 0; i < p_dosE.size(); i++) {
    snprintf(line, sizeof line, "%.5f,%.5f,%.6f,%.6f", p_dosE[i], p_dosE[i] - p_zero, p_dosD[i], p_dosN[i]);
    out << line;
    if (!p_dosDw.empty()) {
      snprintf(line, sizeof line, ",%.6f,%.6f", p_dosUp[i], p_dosDw[i]);
      out << line;
    }
    out << "\n";
  }
  return ok && (bool)out;
}

bool BandPanel::exportPng(const wxString& path, int width, int height)
{
  const bool bands = p_band && p_band->problem().empty();
  if (!bands && p_dosE.empty()) return false;
  static bool handlers = false;
  if (!handlers) { wxInitAllImageHandlers(); handlers = true; }
  wxBitmap bmp(width, height);
  {
    wxMemoryDC dc(bmp);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    //  Three parts bands to one of density of states, as on the screen.
    const int split = bands && !p_dosE.empty() ? width * 3 / 4 : (bands ? width : 0);
    if (bands) p_canvas->paintOnto(dc, wxSize(split, height));
    if (!p_dosE.empty()) {
      dc.SetDeviceOrigin(split, 0);
      p_dosCanvas->paintOnto(dc, wxSize(width - split, height));
    }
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
