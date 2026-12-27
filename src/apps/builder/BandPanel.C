#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>

#include <wx/button.h>
#include <wx/dcmemory.h>
#include <wx/filename.h>
#include <wx/frame.h>
#include <wx/image.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/wrapsizer.h>

#include "tdat/PropTable.H"
#include "wxgui/ExportFileDialog.H"
#include "tdat/PropValue.H"
#include "tdat/TPerTab.H"
#include "dsm/IPropCalculation.H"
#include "util/PeriodicParts.H"
#include "wxgui/OptionsFold.H"
#include "wxgui/StableFrame.H"
#include "XYPlotCanvas.H"

#include "BandPanel.H"

namespace {
const wxWindowID ID_WINDOW = wxNewId();
const wxWindowID ID_ALL = wxNewId();
const wxWindowID ID_CSV = wxNewId();
const wxWindowID ID_PNG = wxNewId();

const wxColour FULL(30, 90, 190), EMPTY(210, 90, 30);

wxString U8(const std::string& s) { return wxString::FromUTF8(s.c_str()); }

//  The element's colour in the viewer, within the brightness that shows on a
//  white and on a dark plot. A second label of one element is a darker shade.
wxColour partColour(const std::string& label, int nth)
{
  TPerTab table;
  const std::string symbol = label.substr(0, label.find_first_of("0123456789"));
  const wxColour c(table.colorName(table.atomicNumber(symbol)));
  double rgb[3] = {128, 128, 128};
  if (c.IsOk()) { rgb[0] = c.Red(); rgb[1] = c.Green(); rgb[2] = c.Blue(); }
  const double light = 0.3 * rgb[0] + 0.59 * rgb[1] + 0.11 * rgb[2];
  const double wanted = std::min(150.0, std::max(70.0, light)) * std::pow(0.6, nth);
  for (double& v : rgb)
    v = light > wanted ? v * wanted / light : v + (255 - v) * (wanted - light) / (255 - light);
  return wxColour((int)rgb[0], (int)rgb[1], (int)rgb[2]);
}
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
  if (p_winFrame) {
    p_winFrame->DestroyChildren();
    p_winFrame->Destroy();
  }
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

  //  In view: the text, one row of buttons and the plots; the rest is folded.
  p_options = new OptionsFold(this, "/BandPanel/OptionsOpen", "Energy window and export");
  wxWrapSizer *top = new wxWrapSizer(wxHORIZONTAL);
  top->Add(p_options->button(), 0, wxRIGHT | wxBOTTOM, 6);
  wxButton *window = new wxButton(this, wxID_ANY, "Open in window...");
  window->SetToolTip("The plot in a window of its own that follows the energy window set here");
  window->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { openWindow(); });
  top->Add(window, 0, wxBOTTOM, 6);
  GetSizer()->Add(top, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);

  wxWrapSizer *bar = new wxWrapSizer(wxHORIZONTAL);   // wraps in a narrow dock
  auto field = [&](const char *label, wxTextCtrl **out) {
    wxBoxSizer *pair = new wxBoxSizer(wxHORIZONTAL);
    pair->Add(new wxStaticText(p_options, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
    *out = new wxTextCtrl(p_options, ID_WINDOW, wxEmptyString, wxDefaultPosition,
                          wxDefaultSize, wxTE_PROCESS_ENTER);
    (*out)->SetMinSize(wxSize((*out)->GetTextExtent("-00.00").x + 24, -1));
    pair->Add(*out, 0, wxLEFT, 3);
    bar->Add(pair, 0, wxRIGHT | wxBOTTOM, 8);
  };
  field("From (eV)", &p_from);
  field("To (eV)", &p_to);
  bar->Add(new wxButton(p_options, ID_ALL, "All"), 0, wxRIGHT | wxBOTTOM, 6);
  bar->Add(new wxButton(p_options, ID_CSV, "Export .csv..."), 0, wxRIGHT | wxBOTTOM, 6);
  bar->Add(new wxButton(p_options, ID_PNG, "Export .png..."), 0, wxBOTTOM, 6);
  p_split = new wxChoice(p_options, wxID_ANY);
  p_split->SetToolTip("Curves of the density of states");
  p_split->Hide();
  bar->Add(p_split, 0, wxLEFT | wxBOTTOM, 6);
  p_split->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { showSplit(); });
  p_options->SetSizer(bar);
  GetSizer()->Add(p_options, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);

  GetSizer()->Add(makePlots(this, &p_canvas, &p_dosCanvas), 1, wxEXPAND);

  Bind(wxEVT_TEXT_ENTER, &BandPanel::OnWindow, this, ID_WINDOW);
  Bind(wxEVT_BUTTON, &BandPanel::OnAll, this, ID_ALL);
  Bind(wxEVT_BUTTON, &BandPanel::OnExportCsv, this, ID_CSV);
  Bind(wxEVT_BUTTON, &BandPanel::OnExportPng, this, ID_PNG);
  //  The panel is filled before it has its width, and docks change it.
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) { wrapText(); event.Skip(); });
  load();
  p_options->start(p_canvas->IsShown() ? p_canvas : p_dosCanvas);
  return true;
}

//  Bands and density of states side by side on one energy axis; a canvas
//  without data is hidden and the other takes its room.
wxSizer *BandPanel::makePlots(wxWindow *parent, XYPlotCanvas **bands, XYPlotCanvas **dos)
{
  wxBoxSizer *plots = new wxBoxSizer(wxHORIZONTAL);
  *bands = new XYPlotCanvas(parent);
  (*bands)->SetMinSize(wxSize(260, 250));
  *dos = new XYPlotCanvas(parent);
  (*dos)->alignWith(*bands);   // one energy axis for both
  (*dos)->SetMinSize(wxSize(p_parts.empty() ? 90 : 150, 250));
  (*dos)->setZeroLine(true);
  (*dos)->Show(false);
  for (XYPlotCanvas *canvas : {*bands, *dos}) {
    canvas->setShowKey(false);
    canvas->setLinesAsXTicks(true);
    canvas->setClipToFrame(true);
  }
  plots->Add(*bands, 3, wxEXPAND);
  plots->Add(*dos, p_parts.empty() ? 1 : 2, wxEXPAND);
  return plots;
}

//  Second canvases drawn by the same code as the panel's.
bool BandPanel::openWindow()
{
  if (!p_band && p_dosE.empty()) return false;
  if (p_winFrame) {
    p_winFrame->Raise();
    return true;
  }
  wxFrame *frame = new StableFrame(wxGetTopLevelParent(this), wxID_ANY, "Band Structure",
                                   wxDefaultPosition, wxSize(1000, 700));
  wxPanel *panel = new wxPanel(frame);
  wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(makePlots(panel, &p_winCanvas, &p_winDos), 1, wxEXPAND | wxALL, 4);
  wxBoxSizer *foot = new wxBoxSizer(wxHORIZONTAL);
  foot->AddStretchSpacer(1);
  auto button = [&](const char *label, const std::function<void(wxCommandEvent&)>& run) {
    wxButton *b = new wxButton(panel, wxID_ANY, label);
    b->Bind(wxEVT_BUTTON, run);
    foot->Add(b, 0, wxALL, 4);
  };
  button("Export .csv...", [this](wxCommandEvent& e) { OnExportCsv(e); });
  button("Export .png...", [this](wxCommandEvent& e) { OnExportPng(e); });
  button("Close", [frame](wxCommandEvent&) { frame->Close(); });
  sizer->Add(foot, 0, wxEXPAND);
  panel->SetSizer(sizer);
  wxBoxSizer *outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(panel, 1, wxEXPAND);
  frame->SetSizer(outer);
  //  The canvases go with the frame; the pointers must not outlive it.
  frame->Bind(wxEVT_CLOSE_WINDOW, [this, frame](wxCloseEvent&) {
    p_winCanvas = p_winDos = nullptr;
    frame->Destroy();
  });
  p_winFrame = frame;
  drawBands(p_winCanvas, p_winDos);
  setWindow(p_lo, p_hi);
  frame->Show(true);
  frame->Layout();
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
  loadParts();
  PropTable *bdw = calc ? dynamic_cast<PropTable*>(calc->getProperty("BANDSBETA")) : 0;
  if (bdw && bands && bdw->rows() == bands->rows() && bdw->columns() == bands->columns())
    for (int i = 0; i < bdw->rows(); i++)
      for (int b = 0; b < bdw->columns(); b++) p_dwBands.push_back(bdw->value(i, b));
  p_band.reset();
  p_down.reset();
  p_dosGap = -1;
  p_dosLevel = NAN;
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
    if (!std::isnan(fermi)) { p_zero = fermi; p_dosLevel = fermi; p_axis = "Energy - Fermi level (eV)"; }
    else if (!std::isnan(valence)) {
      p_zero = valence;
      p_axis = "Energy - top of the valence band (eV)";
      if (conduction > valence) {
        p_dosGap = conduction - valence;
        p_dosLevel = (conduction + valence) / 2;
      }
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
  if (!p_dwBands.empty()) {
    in.energies = p_dwBands;
    in.filled = p_dwFilled;
    p_down.reset(new BandPlot(in));
  }
  p_axis = p_band->axisLabel();
  double lo, hi;
  p_band->defaultRange(&lo, &hi);
  draw(lo, hi);
}

//  Columns after the energy: one for each element or site label, with its shell if known.
void BandPanel::loadParts()
{
  p_parts.clear();
  p_columns.clear();
  p_splits.clear();
  if (p_split) { p_split->Clear(); p_split->Hide(); }
  IPropCalculation *calc = getCalculation();
  auto read = [&](const char *key) {
    PropTable *t = calc ? dynamic_cast<PropTable*>(calc->getProperty(key)) : 0;
    return t && t->rows() == (int)p_dosE.size() && t->columns() > 1 ? t : 0;
  };
  PropTable *all = read("DOSELEMENT"), *up = read("DOSELEMENTALPHA"), *down = read("DOSELEMENTBETA");
  const std::vector<std::string> *names = all ? all->colLabels() : 0;
  if (!names || (int)names->size() != all->columns()) return;
  const bool spins = !p_dosDw.empty() && up && down && up->columns() == all->columns() && down->columns() == all->columns();
  std::vector<std::string> labels;
  for (int c = 1; c < all->columns(); c++) {
    Part part;
    part.label = (*names)[c];
    labels.push_back(part.label);
    for (int i = 0; i < all->rows(); i++) {
      part.total.push_back(all->value(i, c));
      if (spins) {
        part.up.push_back(up->value(i, c));
        part.down.push_back(down->value(i, c));
      }
    }
    p_columns.push_back(part);
  }
  const auto elements = periodicparts::groups(labels, periodicparts::ELEMENT, "");
  auto offer = [&](const wxString& words, periodicparts::Split split, const std::string& element) {
    if (p_split) p_split->Append(words);
    p_splits.push_back({split, element});
  };
  offer("Elements", periodicparts::ELEMENT, "");
  if (periodicparts::groups(labels, periodicparts::SHELL, "").size() > 1) offer("s, p, d", periodicparts::SHELL, "");
  for (const auto& element : elements) {
    if (periodicparts::groups(labels, periodicparts::SITE, element.name).size() > 1)
      offer(U8(element.name) + ": site labels", periodicparts::SITE, element.name);
    if (elements.size() > 1 && periodicparts::groups(labels, periodicparts::SHELL, element.name).size() > 1)
      offer(U8(element.name) + ": s, p, d", periodicparts::SHELL, element.name);
  }
  if (p_split) {
    p_split->SetSelection(0);
    p_split->Show(p_splits.size() > 1);
    p_split->SetMinSize(p_split->GetBestSize());
  }
  splitParts();
  //  The narrow plot needs room for the names.
  if (p_dosCanvas && p_dosCanvas->GetContainingSizer()) {
    p_dosCanvas->SetMinSize(wxSize(150, 250));
    p_dosCanvas->GetContainingSizer()->GetItem(p_dosCanvas)->SetProportion(2);
  }
}

void BandPanel::showSplit()
{
  splitParts();
  p_wrapped = 0;
  wrapText();
  setWindow(p_lo, p_hi);
  Layout();
}

bool BandPanel::chooseSplit(const wxString& name)
{
  if (!p_split || !p_split->IsShown() || !p_split->SetStringSelection(name)) return false;
  showSplit();
  return true;
}

wxString BandPanel::splits() const
{
  return p_split && p_split->IsShown() ? wxJoin(p_split->GetStrings(), '|', 0) : wxString();
}

void BandPanel::splitParts()
{
  static const wxColour SHELLS[] = {wxColour(0, 114, 178), wxColour(213, 94, 0), wxColour(0, 158, 115), wxColour(160, 80, 170)};
  p_parts.clear();
  const int chosen = p_split ? p_split->GetSelection() : 0;
  if (chosen < 0 || chosen >= (int)p_splits.size()) return;
  std::vector<std::string> labels;
  for (const Part& column : p_columns) labels.push_back(column.label);
  const auto split = (periodicparts::Split)p_splits[chosen].first;
  std::map<std::string, int> seen;
  for (const auto& group : periodicparts::groups(labels, split, p_splits[chosen].second)) {
    Part part = p_columns[group.columns[0]];
    const std::string element = periodicparts::column(part.label).element;
    part.label = group.name;
    const size_t shell = std::string("spdf").find(group.name);
    part.colour = split == periodicparts::SHELL ? SHELLS[shell == std::string::npos ? 3 : shell]
                                                : partColour(element, seen[element]++);
    for (size_t n = 1; n < group.columns.size(); n++) {
      const Part& more = p_columns[group.columns[n]];
      for (size_t i = 0; i < part.total.size(); i++) part.total[i] += more.total[i];
      for (size_t i = 0; i < part.up.size(); i++) { part.up[i] += more.up[i]; part.down[i] += more.down[i]; }
    }
    p_parts.push_back(part);
  }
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
    words += p_down ? " Energies are relative to the top of the spin-up valence band EV."
                    : " Energies are relative to the top of the valence band EV.";
  p_text->SetLabel(words);
  p_text->Wrap(width);
}

void BandPanel::draw(double lo, double hi)
{
  p_wrapped = 0;
  wrapText();
  drawBands(p_canvas, p_dosCanvas);
  Layout();
  setWindow(lo, hi);
}

double BandPanel::fillLevel() const
{
  const double level = p_band ? p_band->fillLevel() : p_dosLevel;
  return std::isnan(level) ? HUGE_VAL : level;
}

//  Colour says filled or empty, the line style says the spin.
void BandPanel::addSplit(XYPlotCanvas *canvas, const std::vector<double>& x, const std::vector<double>& y,
                         double level, bool spinDown)
{
  for (const BandPlot::Piece& piece : BandPlot::split(x, y, level - p_zero)) {
    const int c = canvas->addCurve(piece.x, piece.y, wxString(), 0, XYPlotCanvas::LINE);
    canvas->setCurveColour(c, piece.filled ? FULL : EMPTY);
    if (spinDown) canvas->setCurveStyle(c, true, 1);
  }
}

//  Entries are curves without points: a name on a real curve would show up in
//  the readout of that one piece only.
void BandPanel::addKey(XYPlotCanvas *canvas)
{
  auto entry = [&](const char *name, const wxColour& colour, bool dash) {
    const int c = canvas->addCurve(std::vector<double>(), std::vector<double>(), name, 0, XYPlotCanvas::LINE);
    canvas->setCurveColour(c, colour);
    if (dash) canvas->setCurveStyle(c, true, 1);
  };
  const bool colours = std::isfinite(fillLevel());
  if (colours) {
    entry("filled", FULL, false);
    entry("empty", EMPTY, false);
  }
  if (spinPolarized()) {
    entry("spin up", wxColour(128, 128, 128), false);
    entry("spin down", wxColour(128, 128, 128), true);
  }
  canvas->setShowKey(colours || spinPolarized());
}

void BandPanel::drawBands(XYPlotCanvas *canvas, XYPlotCanvas *dosCanvas)
{
  canvas->clearCurves();
  canvas->clearVLines();
  const bool bands = p_band && p_band->problem().empty();
  canvas->Show(p_band != NULL);
  dosCanvas->Show(!p_dosE.empty());
  canvas->setMessage(p_band && !bands ? U8(p_band->problem()) : wxString());
  if (bands) {
    //  Spin down: the same bands, dashed, with the zero of spin up.
    const int nb = p_band->bands();
    for (int spin = 0; spin < (p_dwBands.empty() ? 1 : 2); spin++)
      for (int b = 0; b < nb; b++) {
        //  Spin down can lack a level of its own: no filled band, no Fermi level.
        const bool own = spin && p_down && !std::isnan(p_down->fillLevel());
        const double level = own ? p_down->fillLevel(b) : spin ? fillLevel() : p_band->fillLevel(b);
        for (const BandPlot::Segment& s : p_band->segments()) {
          std::vector<double> x, y;
          for (int i = s.from; i <= s.to; i++) {
            x.push_back(p_band->x(i));
            y.push_back(spin ? p_dwBands[(size_t)i * nb + b] - p_zero : p_band->energy(i, b));
          }
          addSplit(canvas, x, y, level, spin == 1);
        }
      }
    addKey(canvas);
    for (const BandPlot::Corner& c : p_band->corners())
      canvas->addVLine(c.x, U8(c.label));
    canvas->setYAxisLabel(U8(shortAxis(p_axis)));
  }
  dosCanvas->setYAxisLabel(bands ? wxString() : U8(shortAxis(p_axis)));
}

//  The curve of the rows inside the window only, so that x is scaled to what
//  is in view; x goes back and forth, which the canvas draws in the order given.
void BandPanel::drawDos(XYPlotCanvas *canvas, double lo, double hi)
{
  canvas->clearCurves();
  canvas->clearVLines();
  if (p_dosE.empty()) return;
  const bool spins = !p_dosDw.empty();
  std::vector<double> x, down, y;
  std::vector<size_t> rows;
  for (size_t i = 0; i < p_dosE.size(); i++) {
    const double e = p_dosE[i] - p_zero;
    if (hi > lo && (e < lo - 1e-9 || e > hi + 1e-9)) continue;
    x.push_back(spins ? p_dosUp[i] : p_dosD[i]);
    if (spins) down.push_back(p_dosDw[i]);
    y.push_back(e);
    rows.push_back(i);
  }
  if (x.size() < 2) return;
  if (!p_parts.empty()) {
    //  Colour says the element here, so the total is a broad grey line.
    auto curve = [&](const std::vector<double>& v, const wxString& name, const wxColour& colour, int width, bool dash) {
      const int c = canvas->addCurve(v, y, name, 0, XYPlotCanvas::LINE);
      canvas->setCurveColour(c, colour);
      canvas->setCurveStyle(c, dash, width);
    };
    curve(x, "total", wxColour(165, 165, 165), 3, false);
    if (spins) curve(down, wxString(), wxColour(165, 165, 165), 3, true);
    for (const Part& part : p_parts) {
      const bool both = !part.down.empty();
      std::vector<double> a, b;
      for (size_t i : rows) {
        a.push_back(both ? part.up[i] : part.total[i]);
        if (both) b.push_back(part.down[i]);
      }
      curve(a, U8(part.label), part.colour, 2, false);
      if (both) curve(b, wxString(), part.colour, 2, true);
    }
    canvas->setShowKey(true);
    canvas->addVLine(0.0, "DOS");
    return;
  }
  addSplit(canvas, x, y, fillLevel(), false);
  if (spins) {
    const double level = p_down ? p_down->fillLevel() : NAN;
    addSplit(canvas, down, y, std::isnan(level) ? fillLevel() : level, true);
  }
  //  Beside the bands their key serves both plots.
  if (p_band && p_band->problem().empty()) canvas->setShowKey(false);
  else addKey(canvas);
  canvas->addVLine(0.0, "DOS");
}

int BandPanel::plotHeight() const
{
  const XYPlotCanvas *shown = p_canvas && p_canvas->IsShown() ? p_canvas : p_dosCanvas;
  return shown ? shown->GetSize().y : 0;
}

wxString BandPanel::text() const
{
  if (!p_band && !p_dosE.empty()) {
    wxString s = wxString::Format("Density of states, %d energies; states per eV and cell.", (int)p_dosE.size());
    if (p_dosGap > 0) s += wxString::Format(" Gap %.2f eV on this grid; zero at the top of the valence band.", p_dosGap);
    if (!p_dosDw.empty()) s += " Spin up solid, spin down dashed.";
    return s + partWords();
  }
  if (!p_band) return "No band structure in this calculation.";
  if (!p_band->problem().empty()) return U8(p_band->problem());
  wxString words = U8(p_band->words());
  if (p_down) words = "Spin up (solid): " + words + " Spin down (dashed): " + U8(p_down->words());
  return words + partWords();
}

wxString BandPanel::partWords() const
{
  wxString names;
  for (const Part& part : p_parts) names += (names.empty() ? "" : ", ") + U8(part.label);
  if (names.empty()) return names;
  std::vector<double> sum(p_dosE.size());
  for (const Part& column : p_columns)
    for (size_t i = 0; i < sum.size(); i++) sum[i] += column.total[i];
  const std::string words = periodicparts::heldWords(periodicparts::held(p_dosE, p_dosD, sum, p_zero));
  return " Density of states: total (grey) and shares of " + names + "." + (words.empty() ? "" : " " + U8(words));
}

void BandPanel::setWindow(double lo, double hi)
{
  if (!p_canvas) return;
  p_lo = lo;
  p_hi = hi;
  for (XYPlotCanvas *canvas : {p_canvas, p_winCanvas})
    if (canvas) canvas->setYRange(hi > lo ? lo : 0, hi > lo ? hi : 0);
  for (XYPlotCanvas *canvas : {p_dosCanvas, p_winDos})
    if (canvas) {
      drawDos(canvas, lo, hi);
      canvas->setYRange(hi > lo ? lo : 0, hi > lo ? hi : 0);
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
    if (p_down) {
      std::ofstream down((wxFileName(path).GetPathWithSep() + wxFileName(path).GetName() +
                          "-down.csv").ToStdString(), std::ios::binary);
      down << p_down->csv();
      ok = ok && (bool)down;
    }
    //  The density of states goes to a second file beside it.
    dosPath = wxFileName(path).GetPathWithSep() + wxFileName(path).GetName() + "-dos.csv";
  }
  if (p_dosE.empty()) return ok;
  std::ofstream out(dosPath.ToStdString(), std::ios::binary);
  if (!out) return false;
  char line[160];
  out << "# Density of states; zero of energy " << p_zero << " eV as stored\n"
      << "Energy (eV),Energy - zero (eV),States per eV and cell,States below"
      << (p_dosDw.empty() ? "" : ",Spin up per eV,Spin down per eV");
  for (const Part& part : p_parts) {
    out << "," << part.label << " per eV";
    if (!part.down.empty()) out << "," << part.label << " spin up per eV," << part.label << " spin down per eV";
  }
  out << "\n";
  for (size_t i = 0; i < p_dosE.size(); i++) {
    snprintf(line, sizeof line, "%.5f,%.5f,%.6f,%.6f", p_dosE[i], p_dosE[i] - p_zero, p_dosD[i], p_dosN[i]);
    out << line;
    if (!p_dosDw.empty()) {
      snprintf(line, sizeof line, ",%.6f,%.6f", p_dosUp[i], p_dosDw[i]);
      out << line;
    }
    for (const Part& part : p_parts) {
      snprintf(line, sizeof line, ",%.6f", part.total[i]);
      out << line;
      if (part.down.empty()) continue;
      snprintf(line, sizeof line, ",%.6f,%.6f", part.up[i], part.down[i]);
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
  wxBitmap bmp(width, height, 24);
  {
    wxMemoryDC dc(bmp);
    //  The widths have the proportions of the screen. Each on
    //  its own bitmap: paintOnto clears the whole of what it draws on.
    const int split = bands && !p_dosE.empty() ? (p_parts.empty() ? width * 3 / 4 : width * 3 / 5) : (bands ? width : 0);
    auto part = [&](XYPlotCanvas *canvas, int left, int w) {
      const PlotPalette was = canvas->palette();
      canvas->setPalette(PlotPalette::light());
      wxBitmap half(w, height, 24);
      wxMemoryDC to(half);
      canvas->paintOnto(to, wxSize(w, height));
      dc.Blit(left, 0, w, height, &to, 0, 0);
      canvas->setPalette(was);
    };
    if (bands) part(p_canvas, 0, split);
    if (!p_dosE.empty()) part(p_dosCanvas, split, width - split);
  }
  return bmp.SaveFile(path, wxBITMAP_TYPE_PNG);
}

void BandPanel::OnExportCsv(wxCommandEvent&)
{
  ExportFileDialog d(this, "Export band structure", exportCalculation(), "bands",
                     "CSV (*.csv)|*.csv");
  if (d.ShowModal() == wxID_OK) exportCsv(d.GetPath());
}

void BandPanel::OnExportPng(wxCommandEvent&)
{
  ExportFileDialog d(this, "Export plot", exportCalculation(), "bands",
                     "PNG (*.png)|*.png");
  if (d.ShowModal() == wxID_OK) exportPng(d.GetPath());
}
