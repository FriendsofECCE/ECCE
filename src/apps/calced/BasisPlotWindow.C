#include <algorithm>

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/wrapsizer.h>

#include "../builder/XYPlotCanvas.H"
#include "BasisPlotWindow.H"

using basisradial::Shell;
using std::string;
using std::vector;

namespace {
const double BOHR = 0.529177210903;  // angstrom
const char *const NONE = "(none)";

wxString U(const string& s) { return wxString::FromUTF8(s.c_str()); }
string plain(const wxString& s) { return string(wxString(s).Trim().Trim(false).utf8_str()); }

wxColour faint(const wxColour& c, const wxColour& back)
{
  auto mix = [](int a, int b) { return (unsigned char)((2 * a + 3 * b) / 5); };
  return wxColour(mix(c.Red(), back.Red()), mix(c.Green(), back.Green()), mix(c.Blue(), back.Blue()));
}
}

BasisPlotWindow::BasisPlotWindow(wxWindow *parent, const vector<string>& sets, Loader load)
  : wxDialog(parent, wxID_ANY, "Basis functions", wxDefaultPosition, wxSize(900, 560),
             wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
    p_load(load)
{
  wxArrayString names;
  for (const string& s : sets) names.Add(U(s));
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxWrapSizer *what = new wxWrapSizer(wxHORIZONTAL), *how = new wxWrapSizer(wxHORIZONTAL);
  auto put = [this](wxSizer *row, const char *label, wxWindow *control) {
    //  Label and control stay together when the row wraps.
    wxBoxSizer *pair = new wxBoxSizer(wxHORIZONTAL);
    if (*label) pair->Add(new wxStaticText(this, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    pair->Add(control, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
    row->Add(pair, 0, wxBOTTOM, 4);
  };
  p_element = new wxComboBox(this, wxID_ANY, "", wxDefaultPosition, wxSize(90, -1), 0, 0, wxTE_PROCESS_ENTER);
  p_element->SetToolTip("Choose an element of this calculation, or type any symbol and press Enter");
  put(what, "Element", p_element);
  for (int k = 0; k < 2; k++) {
    p_set[k] = new wxComboBox(this, wxID_ANY, "", wxDefaultPosition, wxSize(210, -1), names, wxTE_PROCESS_ENTER);
    if (k) p_set[k]->Insert(NONE, 0);
    put(what, k ? "Compare with" : "Basis set", p_set[k]);
  }
  p_kind = new wxChoice(this, wxID_ANY);
  p_kind->Append("All");
  p_kind->SetSelection(0);
  put(how, "Shells", p_kind);
  p_function = new wxChoice(this, wxID_ANY);
  p_function->Append(U("r²R(r)²: where the electron is"));
  p_function->Append("R(r): the function itself");
  p_function->SetSelection(0);
  put(how, "Show", p_function);
  p_unit = new wxChoice(this, wxID_ANY);
  p_unit->Append(U("Å"));
  p_unit->Append("bohr");
  p_unit->SetSelection(0);
  put(how, "Distance in", p_unit);
  p_primitives = new wxCheckBox(this, wxID_ANY, "Primitives");
  p_primitives->SetToolTip("The single Gaussians each shell is the sum of, as faint lines");
  p_primitives->SetValue(true);
  put(how, "", p_primitives);
  p_together = new wxCheckBox(this, wxID_ANY, "Both sets in one plot");
  put(how, "", p_together);
  top->Add(what, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 8);
  top->Add(how, 0, wxEXPAND | wxLEFT | wxRIGHT, 8);

  wxBoxSizer *plots = new wxBoxSizer(wxHORIZONTAL);
  for (XYPlotCanvas *&p : p_plot) {
    p = new XYPlotCanvas(this);
    p->setShowKey(true);
    p->setZeroLine(true);
    plots->Add(p, 1, wxEXPAND);
  }
  top->Add(plots, 1, wxEXPAND | wxLEFT | wxRIGHT, 4);
  p_text = new wxStaticText(this, wxID_ANY, "");
  top->Add(p_text, 0, wxEXPAND | wxALL, 8);
  SetSizer(top);

  for (wxComboBox *c : {p_element, p_set[0], p_set[1]}) {
    c->Bind(wxEVT_COMBOBOX, [this](wxCommandEvent&) { reload(); });
    c->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { reload(); });
  }
  for (wxChoice *c : {p_kind, p_function, p_unit})
    c->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { draw(); });
  for (wxCheckBox *c : {p_primitives, p_together})
    c->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { draw(); });
  Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { wrap(); e.Skip(); });
  Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) { Hide(); });
}

void BasisPlotWindow::setElements(const vector<string>& elements)
{
  const wxString now = p_element->GetValue();
  p_element->Clear();
  for (const string& e : elements) p_element->Append(U(e));
  p_element->SetValue(now);
}

void BasisPlotWindow::show(const string& element, const string& first, const string& second)
{
  p_element->SetValue(U(element));
  p_set[0]->SetValue(U(first));
  p_set[1]->SetValue(second.empty() ? wxString(NONE) : U(second));
  reload();
}

bool BasisPlotWindow::setShells(const string& letter)
{
  const int at = letter.empty() ? 0 : p_kind->FindString(U(letter));
  p_kind->SetSelection(at == wxNOT_FOUND ? 0 : at);
  draw();
  return at != wxNOT_FOUND;
}

void BasisPlotWindow::setOverlaid(bool on)
{
  p_together->SetValue(on);
  draw();
}

void BasisPlotWindow::setSquared(bool on)
{
  p_function->SetSelection(on ? 0 : 1);
  draw();
}

string BasisPlotWindow::setName(int which) const
{
  const string name = plain(p_set[which]->GetValue());
  return name == NONE ? "" : name;
}

void BasisPlotWindow::reload()
{
  const string element = plain(p_element->GetValue());
  int top = -1;
  for (int k = 0; k < 2; k++) {
    const string name = setName(k);
    p_shells[k] = name.empty() || element.empty() ? vector<Shell>() : p_load(name, element);
    for (const Shell& s : p_shells[k]) top = std::max(top, s.l);
  }
  const wxString before = p_kind->GetStringSelection();
  p_kind->Clear();
  p_kind->Append("All");
  for (int l = 0; l <= top; l++) p_kind->Append(wxString((char)basisradial::letter(l)));
  if (!p_kind->SetStringSelection(before)) p_kind->SetSelection(0);

  p_words.clear();
  for (int k = 0; k < 2; k++) {
    const string name = setName(k);
    if (name.empty()) continue;
    if (!p_words.empty()) p_words += " ";
    p_words += p_shells[k].empty() ? name + " has no functions for " + element + "."
             : name + ", " + element + ": " + basisradial::summary(p_shells[k]) +
               " shells, with the number of primitives of each.";
  }
  if (!p_shells[0].empty() && !p_shells[1].empty()) {
    //  The larger set is described as the smaller one with more in it.
    const int small = p_shells[1].size() < p_shells[0].size() ? 1 : 0;
    p_words += " " + basisradial::difference(setName(small), p_shells[small], setName(1 - small), p_shells[1 - small]);
  }
  if (p_words.empty()) p_words = "Choose an element and a basis set.";
  draw();
}

void BasisPlotWindow::draw()
{
  const bool two = !p_shells[1].empty(), together = two && p_together->GetValue();
  const bool squared = p_function->GetSelection() == 0;
  const double unit = p_unit->GetSelection() == 0 ? BOHR : 1.0;
  const wxString unitName = p_unit->GetStringSelection();
  const wxString kind = p_kind->GetStringSelection();
  p_together->Enable(two);

  vector<Shell> shown[2];
  double end = 0;
  for (int k = 0; k < 2; k++) {
    for (const Shell& s : p_shells[k])
      if (p_kind->GetSelection() <= 0 || kind == wxString((char)basisradial::letter(s.l))) shown[k].push_back(s);
    end = std::max(end, basisradial::extent(shown[k]));
  }

  //  The same function has the same colour in both sets; what only the
  //  second one has takes the next colours.
  vector<int> series[2];
  for (size_t i = 0; i < shown[0].size(); i++) series[0].push_back(i);
  int next = shown[0].size();
  vector<bool> taken(shown[0].size(), false);
  for (const Shell& s : shown[1]) {
    size_t i = 0;
    while (i < shown[0].size() && (taken[i] || !basisradial::same(shown[0][i], s))) i++;
    if (i < shown[0].size()) taken[i] = true;
    series[1].push_back(i < shown[0].size() ? (int)i : next++);
  }

  const PlotPalette palette = PlotPalette::system();
  const int N = 400;
  vector<double> r(N + 1), x(N + 1), y(N + 1);
  for (int i = 0; i <= N; i++) {
    //  Closer together near the nucleus, where core functions are narrow.
    r[i] = end * i / N * i / N;
    x[i] = r[i] * unit;
  }
  double low = 0, high = 0;
  for (XYPlotCanvas *p : p_plot) p->clearCurves();
  for (int k = 0; k < 2; k++) {
    XYPlotCanvas *plot = p_plot[together ? 0 : k];
    for (size_t j = 0; j < shown[k].size(); j++) {
      const Shell& s = shown[k][j];
      auto add = [&](const wxString& name, auto value) {
        for (int i = 0; i <= N; i++) {
          //  Per unit of the axis, so that the area under r²R² stays 1.
          const double f = value(r[i]);
          y[i] = squared ? r[i] * r[i] * f * f / unit : f;
          low = std::min(low, y[i]);
          high = std::max(high, y[i]);
        }
        const int c = plot->addCurve(x, y, name, series[k][j], XYPlotCanvas::LINE);
        return c;
      };
      if (p_primitives->GetValue() && s.exponents.size() > 1)
        for (size_t i = 0; i < s.exponents.size(); i++) {
          const int c = add("", [&](double d) { return s.primitive(i, d); });
          plot->setCurveThin(c, true);
          plot->setCurveColour(c, faint(palette.series(series[k][j]), palette.background));
        }
      const int c = add(U(s.label + (together ? ", " + setName(k) : "")), [&](double d) { return s.R(d); });
      //  Six colours; a line that repeats one is dashed.
      plot->setCurveStyle(c, together ? k == 1 : series[k][j] / 6 % 2 == 1, 2);
    }
  }
  for (int k = 0; k < 2; k++) {
    p_plot[k]->setTitle(together ? U(setName(0) + " and " + setName(1) + " (dashed)") : U(setName(k)));
    p_plot[k]->setXAxisLabel("r / " + unitName);
    p_plot[k]->setYAxisLabel(squared ? U("r²R(r)² / ") + unitName + U("⁻¹") : U("R(r) / bohr") + U("⁻³ᐟ²"));
    //  Side by side they are compared by eye: one scale.
    if (high > low) p_plot[k]->setYRange(low, high * 1.05);
  }
  p_plot[1]->Show(two && !together);
  p_text->SetLabel(U(p_words));
  Layout();
  wrap();
}

void BasisPlotWindow::wrap()
{
  if (!p_text) return;
  const int width = GetClientSize().x - 16;
  if (width < 80) return;
  p_text->SetLabel(U(p_words));
  p_text->Wrap(width);
  Layout();
}
