#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/dcmemory.h>
#include <wx/image.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/wrapsizer.h>

#include "tdat/Fragment.H"
#include "wxgui/ExportFileDialog.H"
#include "tdat/TAtm.H"
#include "dsm/IPropCalculation.H"
#include "viz/SGFragment.H"
#include "viz/cvSGContainer.H"
#include "wxviz/WxVizToolFW.H"
#include "XYPlotCanvas.H"

#include "wxgui/OptionsFold.H"
#include "IsotopePanel.H"

namespace {
const wxWindowID ID_FORMULA = wxNewId();
const wxWindowID ID_FROM = wxNewId();
const wxWindowID ID_CSV = wxNewId();
const wxWindowID ID_PNG = wxNewId();
const char *ADDUCTS[] = {"", "H", "Na", "K", "NH4", "-H", "2H", "Cl"};
const wxString ADDUCT_NAMES[] = {"none", "+H", "+Na", "+K", "+NH4", "-H", "+2H", "+Cl"};
const int NADDUCTS = 8;
}

IMPLEMENT_DYNAMIC_CLASS(IsotopePanel, VizPropertyPanel)

IsotopePanel::IsotopePanel()
  : VizPropertyPanel(), p_formula(NULL), p_resolution(NULL), p_width(NULL), p_message(NULL),
    p_charge(NULL), p_adduct(NULL), p_show(NULL), p_canvas(NULL), p_list(NULL),
    p_edited(false), p_structureAtoms(-1)
{
}

IsotopePanel::IsotopePanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
  : VizPropertyPanel(), p_formula(NULL), p_resolution(NULL), p_width(NULL), p_message(NULL),
    p_charge(NULL), p_adduct(NULL), p_show(NULL), p_canvas(NULL), p_list(NULL),
    p_edited(false), p_structureAtoms(-1)
{
  Create(calculation, parent, id, pos, size, style, name);
}

IsotopePanel::~IsotopePanel()
{
}

bool IsotopePanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
{
  if (!VizPropertyPanel::Create(calculation, parent, id, pos, size, style)) {
    wxFAIL_MSG( wxT("IsotopePanel creation failed") );
    return false;
  }
  SetSizer(new wxBoxSizer(wxVERTICAL));
  const int ROW = wxALIGN_CENTER_VERTICAL | wxRIGHT;

  //  In view: what makes the ion, and the plot; the rest is folded.  Each
  //  label wraps together with its field.
  p_options = new OptionsFold(this, "/IsotopePanel/OptionsOpen",
                              "Resolving power, sticks or peaks, export");
  wxWrapSizer *bar = new wxWrapSizer(wxHORIZONTAL);
  wxWrapSizer *more = new wxWrapSizer(wxHORIZONTAL);
  auto pair = [&](wxSizer *row, wxWindow *parent, const char *text, wxWindow *field) {
    wxBoxSizer *both = new wxBoxSizer(wxHORIZONTAL);
    both->Add(new wxStaticText(parent, wxID_ANY, text), 0, ROW, 3);
    both->Add(field, 0, wxALIGN_CENTER_VERTICAL);
    row->Add(both, 0, wxRIGHT | wxBOTTOM, 6);
  };
  p_formula = new wxTextCtrl(this, ID_FORMULA, "", wxDefaultPosition, wxSize(150, -1),
                             wxTE_PROCESS_ENTER);
  p_formula->SetToolTip("Brackets, isotopes (D, 13C) and a charge are read: [Fe(CN)6]3-");
  pair(bar, this, "Formula", p_formula);
  bar->Add(new wxButton(this, ID_FROM, "From structure"), 0, wxRIGHT | wxBOTTOM, 6);
  p_charge = new wxSpinCtrl(this, ID_FORMULA, "0", wxDefaultPosition, wxDefaultSize,
                            wxSP_ARROW_KEYS, -9, 9, 0);
  p_charge->SetMinSize(p_charge->GetSizeFromTextSize(p_charge->GetTextExtent("-9").x));
  pair(bar, this, "Charge", p_charge);
  p_adduct = new wxChoice(this, ID_FORMULA);
  for (int i = 0; i < NADDUCTS; i++) p_adduct->Append(ADDUCT_NAMES[i]);
  p_adduct->SetSelection(0);
  pair(bar, this, "Adduct", p_adduct);
  bar->Add(p_options->button(), 0, wxBOTTOM, 6);
  GetSizer()->Add(bar, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 4);

  p_resolution = new wxTextCtrl(p_options, ID_FORMULA, "10000", wxDefaultPosition, wxSize(64, -1),
                                wxTE_PROCESS_ENTER);
  p_resolution->SetToolTip("Lines closer than m/z divided by this are one line; 0 keeps them all");
  pair(more, p_options, "Resolving power", p_resolution);
  p_show = new wxChoice(p_options, ID_FORMULA);
  p_show->Append("Sticks");
  p_show->Append("Peaks");
  p_show->SetSelection(0);
  pair(more, p_options, "Show", p_show);
  p_width = new wxTextCtrl(p_options, ID_FORMULA, "0.2", wxDefaultPosition, wxSize(56, -1),
                           wxTE_PROCESS_ENTER);
  p_width->SetToolTip("Full width at half height of each Gaussian peak");
  pair(more, p_options, "Peak width (Da)", p_width);
  more->Add(new wxButton(p_options, ID_CSV, "Export .csv..."), 0, wxRIGHT | wxBOTTOM, 6);
  more->Add(new wxButton(p_options, ID_PNG, "Export .png..."), 0, wxBOTTOM, 6);
  p_options->SetSizer(more);
  GetSizer()->Add(p_options, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);

  p_canvas = new XYPlotCanvas(this);
  p_canvas->SetMinSize(wxSize(260, 200));
  p_canvas->setShowKey(false);
  GetSizer()->Add(p_canvas, 2, wxEXPAND);

  p_message = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 58),
                             wxTE_MULTILINE | wxTE_READONLY | wxTE_BESTWRAP | wxBORDER_NONE);
  p_message->SetBackgroundColour(GetBackgroundColour());
  GetSizer()->Add(p_message, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 4);

  p_list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 120),
                          wxLC_REPORT | wxLC_SINGLE_SEL);
  p_list->AppendColumn("Peak", wxLIST_FORMAT_LEFT, 60);
  p_list->AppendColumn("m/z", wxLIST_FORMAT_RIGHT, 110);
  p_list->AppendColumn("Intensity (%)", wxLIST_FORMAT_RIGHT, 100);
  GetSizer()->Add(p_list, 1, wxEXPAND | wxALL, 4);

  p_formula->Bind(wxEVT_TEXT, [this](wxCommandEvent& e) { p_edited = true; e.Skip(); });
  Bind(wxEVT_TEXT_ENTER, &IsotopePanel::OnEdit, this, ID_FORMULA);
  Bind(wxEVT_CHOICE, &IsotopePanel::OnEdit, this, ID_FORMULA);
  Bind(wxEVT_SPINCTRL, &IsotopePanel::OnEdit, this, ID_FORMULA);
  Bind(wxEVT_BUTTON, &IsotopePanel::OnFromStructure, this, ID_FROM);
  Bind(wxEVT_BUTTON, &IsotopePanel::OnExportCsv, this, ID_CSV);
  Bind(wxEVT_BUTTON, &IsotopePanel::OnExportPng, this, ID_PNG);
  Bind(wxEVT_SHOW, [this](wxShowEvent& e) { if (e.IsShown()) refresh(); e.Skip(); });
  p_options->start(p_canvas);
  update();
  return true;
}

//  The framework is connected after Create(); before that there is no structure.
SGFragment *IsotopePanel::fragment() const
{
  try {
    return getFW().getSceneGraph().getFragment();
  } catch (...) {
    return nullptr;
  }
}

//  The formula comes from the atoms shown; the charge is the structure's own.
wxString IsotopePanel::structureFormula(int *charge) const
{
  SGFragment *frag = fragment();
  if (charge) *charge = 0;
  if (!frag || frag->numAtoms() == 0) return wxString();
  std::map<std::string, int> count;
  for (size_t i = 0; i < frag->numAtoms(); i++)
    count[frag->atomRef((int)i)->atomicSymbol()]++;
  if (charge) *charge = frag->charge();
  std::string out;
  auto put = [&](const std::string& s) {
    out += s;
    if (count[s] > 1) out += std::to_string(count[s]);
    count.erase(s);
  };
  if (count.count("C")) { put("C"); if (count.count("H")) put("H"); }
  while (!count.empty()) put(count.begin()->first);
  return wxString::FromUTF8(out.c_str());
}

void IsotopePanel::refresh()
{
  if (!p_formula) return;
  SGFragment *frag = fragment();
  const int atoms = frag ? (int)frag->numAtoms() : 0;
  //  A typed formula stays until the user asks for the structure again.
  if (!p_edited || p_formula->IsEmpty()) {
    int q = 0;
    const wxString f = structureFormula(&q);
    if (f != p_formula->GetValue() || atoms != p_structureAtoms) {
      p_formula->ChangeValue(f);
      p_charge->SetValue(q);
    }
  }
  p_structureAtoms = atoms;
  update();
}

void IsotopePanel::setFormula(const wxString& formula)
{
  p_formula->ChangeValue(formula);
  p_edited = true;
  update();
}

wxString IsotopePanel::formula() const { return p_formula->GetValue(); }

void IsotopePanel::setAdduct(const wxString& adduct)
{
  for (int i = 0; i < NADDUCTS; i++)
    if (adduct == ADDUCTS[i] || adduct == ADDUCT_NAMES[i]) p_adduct->SetSelection(i);
  update();
}

void IsotopePanel::setCharge(int charge) { p_charge->SetValue(charge); update(); }

void IsotopePanel::setWidth(double fwhm)
{
  p_show->SetSelection(fwhm > 0 ? 1 : 0);
  if (fwhm > 0) p_width->ChangeValue(wxString::Format("%g", fwhm));
  update();
}

void IsotopePanel::OnEdit(wxCommandEvent& event)
{
  if (event.GetEventObject() == p_formula) p_edited = true;
  update();
}

void IsotopePanel::OnFromStructure(wxCommandEvent&)
{
  p_edited = false;
  p_structureAtoms = -1;   // the charge too, also when the formula is the same
  refresh();
}

void IsotopePanel::update()
{
  double resolution = 0, fwhm = 0;
  p_resolution->GetValue().ToCDouble(&resolution);
  if (resolution < 0) resolution = 0;
  p_width->GetValue().ToCDouble(&fwhm);
  const bool peaks = p_show->GetSelection() == 1;
  if (peaks && fwhm <= 0) fwhm = 0.2;
  p_result = IsotopeResult();
  const wxString f = p_formula->GetValue().Strip(wxString::both);
  if (f.empty()) {
    p_textValue = "There are no atoms to take a formula from. Type a formula.";
  } else {
    const int sel = std::max(0, p_adduct->GetSelection());
    wxBusyCursor busy;
    p_result = runIsotopes(f.ToStdString(), p_charge->GetValue(), ADDUCTS[sel], resolution,
                           peaks ? fwhm : 0.0);
    if (p_result.ok) {
      const bool ion = p_result.charge != 0;
      p_textValue = wxString::FromUTF8(p_result.formula.c_str());
      if (ion) p_textValue += wxString::Format(", charge %+d", p_result.charge);
      p_textValue += wxString::Format(
          ".\nMonoisotopic %s %.4f. Most intense line at %.4f. Average mass %.3f.",
          ion ? "m/z" : "mass", p_result.monoMz, p_result.mostAbundantMz,
          p_result.averageMass);
    } else {
      p_textValue = "No pattern: " + wxString::FromUTF8(p_result.error.c_str());
    }
  }
  p_message->ChangeValue(p_textValue);
  draw();
  fillTable();
}

void IsotopePanel::draw()
{
  p_canvas->clearCurves();
  p_canvas->setYAxisLabel("Relative intensity (%)");
  p_canvas->setXAxisLabel(p_result.charge ? "m/z" : "Mass (u)");
  if (!p_result.ok) return;
  if (p_show->GetSelection() == 1 && !p_result.envX.empty()) {
    p_canvas->addCurve(p_result.envX, p_result.envY, "Peaks", 0, XYPlotCanvas::LINE);
  } else {
    std::vector<double> x, y;
    const double gap = std::nan("");
    for (size_t i = 0; i < p_result.mz.size(); i++) {
      x.push_back(p_result.mz[i]); y.push_back(0);
      x.push_back(p_result.mz[i]); y.push_back(p_result.intensity[i]);
      x.push_back(gap); y.push_back(gap);
    }
    p_canvas->addCurve(x, y, "Sticks", 0, XYPlotCanvas::LINE);
  }
  // One mass unit beyond the outer lines: with the default sliver they sat on
  // the frame, and the view cannot be zoomed out past the data.
  p_canvas->setXPadding(p_result.charge ? 1.0 / std::abs(p_result.charge) : 1.0);
  p_canvas->setYRange(0, 105);
}

void IsotopePanel::fillTable()
{
  p_list->DeleteAllItems();
  const size_t n = std::min<size_t>(p_result.mz.size(), 500);
  const double z = p_result.charge ? std::abs(p_result.charge) : 1;
  for (size_t i = 0; i < n; i++) {
    const int k = (int)std::lround((p_result.mz[i] - p_result.mz[0]) * z);
    p_list->InsertItem((long)i, k == 0 ? wxString("M") : wxString::Format("M%+d", k));
    p_list->SetItem((long)i, 1, wxString::Format("%.5f", p_result.mz[i]));
    p_list->SetItem((long)i, 2, wxString::Format("%.3f", p_result.intensity[i]));
  }
}

bool IsotopePanel::exportCsv(const wxString& path)
{
  update();   // what stands in the fields, also without Enter
  if (!p_result.ok) return false;
  std::ofstream out(path.ToStdString(), std::ios::binary);
  if (!out) return false;
  out << "# " << p_result.formula << ", charge " << p_result.charge << "\n"
      << (p_result.charge ? "m/z" : "Mass (u)") << ",Relative intensity (%)\n";
  char line[100];
  for (size_t i = 0; i < p_result.mz.size(); i++) {
    snprintf(line, sizeof line, "%.6f,%.5f\n", p_result.mz[i], p_result.intensity[i]);
    out << line;
  }
  out.close();
  return (bool)out;
}

bool IsotopePanel::exportPng(const wxString& path, int width, int height)
{
  update();
  if (!p_result.ok) return false;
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

void IsotopePanel::OnExportCsv(wxCommandEvent&)
{
  ExportFileDialog d(this, "Export isotope pattern", exportCalculation(), "isotope-pattern",
                     "CSV (*.csv)|*.csv");
  if (d.ShowModal() == wxID_OK && !exportCsv(d.GetPath())) noFile();
}

void IsotopePanel::OnExportPng(wxCommandEvent&)
{
  ExportFileDialog d(this, "Export plot", exportCalculation(), "isotope-pattern",
                     "PNG (*.png)|*.png");
  if (d.ShowModal() == wxID_OK && !exportPng(d.GetPath())) noFile();
}

//  Below the reason when there is no pattern to write.
void IsotopePanel::noFile()
{
  p_message->ChangeValue(p_textValue + (p_result.ok ? "\nThe file could not be written."
                                                    : "\nNo file was written."));
}

std::string IsotopePanel::scriptCommand(const std::vector<std::string>& w)
{
  const std::string what = w.size() > 1 ? w[1] : "";
  std::string outcome = "ok";
  wxCommandEvent none;
  if (what == "type" && w.size() == 3) p_formula->SetValue(w[2]);
  else if (what == "charge" && w.size() == 3) setCharge(atoi(w[2].c_str()));
  else if (what == "from") OnFromStructure(none);
  else if (what == "csv" && w.size() == 3) {
    if (!exportCsv(wxString::FromUTF8(w[2].c_str()))) {
      noFile();
      outcome = "FAIL: " + p_message->GetValue().ToStdString(wxConvUTF8);
      std::replace(outcome.begin(), outcome.end(), '\n', ' ');
    }
  } else if (what != "state") return "FAIL: isotope type F|charge N|from|csv FILE|state";
  fprintf(stderr, "BUILDER: isotope formula=%s charge=%d drawn=%s drawncharge=%d\n",
          p_formula->GetValue().utf8_str().data(), p_charge->GetValue(),
          p_result.ok ? p_result.formula.c_str() : "none", p_result.charge);
  return outcome;
}
