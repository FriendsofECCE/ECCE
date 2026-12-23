#ifndef CELLSTEPSERIES_HH
#define CELLSTEPSERIES_HH

// Cell lengths, angles and volume per geometry step, derived from LATTICEVEC
// (no property of their own), and a short start/final/reference table of the
// cell for Geometry Step Plots (#702).

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include <wx/spinctrl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/font.h>

#include "dsm/IPropCalculation.H"
#include "tdat/Fragment.H"
#include "tdat/PropTSVecTable.H"
#include "tdat/TAtm.H"

namespace CellStepSeries {

struct Series { const char *key, *name, *unit; };
inline const std::vector<Series>& all()
{
  static const std::vector<Series> s = {
    {"cell:a", "Cell Length a", "Angstrom"},
    {"cell:b", "Cell Length b", "Angstrom"},
    {"cell:c", "Cell Length c", "Angstrom"},
    {"cell:alpha", "Cell Angle alpha", "degree"},
    {"cell:beta", "Cell Angle beta", "degree"},
    {"cell:gamma", "Cell Angle gamma", "degree"},
    {"cell:volume", "Cell Volume", "Angstrom^3"}};
  return s;
}

inline bool isKey(const std::string& k) { return k.compare(0, 5, "cell:") == 0; }

struct Cell { double a, b, c, alpha, beta, gamma, volume; };

// One cell per stored step, in Angstrom; empty when there is no varying cell.
inline std::vector<Cell> cells(IPropCalculation *calc)
{
  std::vector<Cell> out;
  PropTSVecTable *t = dynamic_cast<PropTSVecTable*>(calc->getProperty("LATTICEVEC"));
  if (!t || t->rows() != 3 || t->columns() != 3) return out;
  const double f = (t->units().find("ohr") != std::string::npos) ? 0.529177210903 : 1.0;
  for (int s = 0; s < t->tables(); s++) {
    double v[3][3];
    for (int r = 0; r < 3; r++)
      for (int k = 0; k < 3; k++) v[r][k] = t->value(s, r, k) * f;
    auto len = [&](int r) { return std::sqrt(v[r][0]*v[r][0] + v[r][1]*v[r][1] + v[r][2]*v[r][2]); };
    auto ang = [&](int p, int q) {
      double d = v[p][0]*v[q][0] + v[p][1]*v[q][1] + v[p][2]*v[q][2];
      return std::acos(d / (len(p) * len(q))) * 180.0 / M_PI;
    };
    Cell c;
    c.a = len(0); c.b = len(1); c.c = len(2);
    c.alpha = ang(1, 2); c.beta = ang(0, 2); c.gamma = ang(0, 1);
    c.volume = std::fabs(v[0][0]*(v[1][1]*v[2][2] - v[1][2]*v[2][1])
                       - v[0][1]*(v[1][0]*v[2][2] - v[1][2]*v[2][0])
                       + v[0][2]*(v[1][0]*v[2][1] - v[1][1]*v[2][0]));
    if (!(c.a > 0 && c.b > 0 && c.c > 0)) { out.clear(); return out; }
    out.push_back(c);
  }
  return out;
}

inline double pick(const Cell& c, const std::string& key)
{
  if (key == "cell:a") return c.a;
  if (key == "cell:b") return c.b;
  if (key == "cell:c") return c.c;
  if (key == "cell:alpha") return c.alpha;
  if (key == "cell:beta") return c.beta;
  if (key == "cell:gamma") return c.gamma;
  return c.volume;
}

// A cell series is offered only when the cell changes from step to step.
inline bool varies(IPropCalculation *calc)
{
  const std::vector<Cell> c = cells(calc);
  return c.size() > 1;
}

inline std::vector<double> values(IPropCalculation *calc, const std::string& key)
{
  std::vector<double> v;
  for (const Cell& c : cells(calc)) v.push_back(pick(c, key));
  return v;
}

inline std::string unitOf(const std::string& key)
{
  for (const Series& s : all()) if (key == s.key) return s.unit;
  return std::string();
}

// Density in g/cm^3 of the stored structure in a cell of `volume` Angstrom^3.
inline double density(IPropCalculation *calc, double volume)
{
  std::unique_ptr<Fragment> frag(calc->getFragmentStep(-1));
  if (!frag || volume <= 0) return 0.0;
  double amu = 0;
  for (size_t i = 0; i < frag->numAtoms(); i++) amu += frag->atomRef(i)->getMass();
  return amu * 1.66053906660 / volume;
}

// Text of the table: start, reference (step `ref`, 1-based) and final cell.
inline std::string table(IPropCalculation *calc, int ref)
{
  const std::vector<Cell> c = cells(calc);
  if (c.size() < 2) return "No cell changes during this calculation.";
  if (ref < 1 || ref > (int)c.size()) ref = 1;
  const Cell &s = c.front(), &r = c[ref - 1], &f = c.back();
  const double ds = density(calc, s.volume), dr = density(calc, r.volume),
               df = density(calc, f.volume);
  char line[160];
  std::string t;
  snprintf(line, sizeof line, "%-24s %10s %10s %10s %10s %10s\n", "Quantity (unit)",
           "Start", "Final", "Change(%)", ref == 1 ? "Ref=Start" : ("Ref step " + std::to_string(ref)).c_str(),
           "vs ref(%)");
  t += line;
  auto row = [&](const char *name, double a, double b, double x) {
    snprintf(line, sizeof line, "%-24s %10.4f %10.4f %+10.2f %10.4f %+10.2f\n", name, a, b,
             a != 0 ? 100.0 * (b - a) / a : 0.0, x, x != 0 ? 100.0 * (b - x) / x : 0.0);
    t += line;
  };
  row("a (Angstrom)", s.a, f.a, r.a);
  row("b (Angstrom)", s.b, f.b, r.b);
  row("c (Angstrom)", s.c, f.c, r.c);
  row("alpha (degree)", s.alpha, f.alpha, r.alpha);
  row("beta (degree)", s.beta, f.beta, r.beta);
  row("gamma (degree)", s.gamma, f.gamma, r.gamma);
  row("Volume (Angstrom^3)", s.volume, f.volume, r.volume);
  if (ds > 0) row("Density (g/cm^3)", ds, df, dr);
  t += "Columns: Change = final vs start; the last two columns use the reference cell.";
  return t;
}

// The reference-step spin box and the table, under the plot.
class Box : public wxPanel {
public:
  Box(wxWindow *parent) : wxPanel(parent, wxID_ANY), p_calc(NULL)
  {
    wxBoxSizer *top = new wxBoxSizer(wxVERTICAL), *row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(new wxStaticText(this, wxID_ANY, "Reference cell: step"), 0,
             wxALIGN_CENTER_VERTICAL | wxALL, 3);
    p_ref = new wxSpinCtrl(this, wxID_ANY, "1", wxDefaultPosition, wxDefaultSize,
                           wxSP_ARROW_KEYS, 1, 1, 1);
    row->Add(p_ref, 0, wxALL, 3);
    row->Add(new wxStaticText(this, wxID_ANY, "(1 = start structure)"), 0,
             wxALIGN_CENTER_VERTICAL | wxALL, 3);
    top->Add(row, 0);
    p_text = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 150),
                            wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP);
    p_text->SetFont(wxFont(wxFontInfo().Family(wxFONTFAMILY_TELETYPE)));
    top->Add(p_text, 1, wxEXPAND);
    SetSizer(top);
    p_ref->Bind(wxEVT_SPINCTRL, [this](wxCommandEvent&) { show(); });
    Hide();
  }
  void update(IPropCalculation *calc)
  {
    p_calc = calc;
    const int n = (int)cells(calc).size();
    p_ref->SetRange(1, n > 1 ? n : 1);
    Show(n > 1);
    show();
    GetParent()->Layout();
  }
private:
  void show() { if (p_calc) p_text->SetValue(wxString::FromUTF8(table(p_calc, p_ref->GetValue()).c_str())); }
  IPropCalculation *p_calc;
  wxSpinCtrl *p_ref;
  wxTextCtrl *p_text;
};

}  // namespace CellStepSeries

#endif
