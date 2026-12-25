#include "util/UnitDisplay.H"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>
#include <iostream>
  using std::cout;
  using std::endl;

#include "wx/link.h"
#include "wx/log.h"
#include "wx/sizer.h"

#include "util/PreferenceLabels.H"

#include "tdat/TProperty.H"
#include "tdat/PropString.H"
#include "tdat/PropVector.H"

#include "dsm/IPropCalculation.H"
#include "dsm/PropFactory.H"

#include "wxgui/ewxConfig.H"
#include "wxgui/ewxNonBoldLabel.H"
#include "wxgui/ewxSelectableText.H"
#include "wxgui/ewxStaticText.H"
#include "wxgui/ewxWindowUtils.H"
#include <wx/clipbrd.h>
#include <wx/menu.h>

#include "KeyValuePropertyPanel.H"
#include "MdAverage.H"

#include "wx/dcclient.h"

namespace {
//  A group heading's fold arrow: pointing down when open, right when folded.
class FoldArrow : public wxWindow
{
  public:
    FoldArrow(wxWindow *parent, bool open, int height)
      : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxSize(height, height)),
        p_open(open)
    {
      SetMinSize(wxSize(height, height));
      SetBackgroundStyle(wxBG_STYLE_PAINT);
      Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
        wxPaintDC dc(this);
        dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
        dc.Clear();
        const wxSize s = GetClientSize();
        const double h = s.y * 0.45, c = s.x / 2.0, m = s.y / 2.0;
        wxPoint p[3];
        if (p_open) {
          p[0] = wxPoint(int(c - h / 2), int(m - h / 4));
          p[1] = wxPoint(int(c + h / 2), int(m - h / 4));
          p[2] = wxPoint(int(c), int(m + h / 4 + 1));
        } else {
          p[0] = wxPoint(int(c - h / 4), int(m - h / 2));
          p[1] = wxPoint(int(c - h / 4), int(m + h / 2));
          p[2] = wxPoint(int(c + h / 4 + 1), int(m));
        }
        const wxColour fg = GetParent()->GetForegroundColour();
        dc.SetPen(wxPen(fg));
        dc.SetBrush(wxBrush(fg));
        dc.DrawPolygon(3, p);
      });
    }
  private:
    bool p_open;
};
}


//  The least a label may shrink to: about ten characters, then "...".
static int labelMin(wxWindow *label)
{
  return 10 * label->GetCharWidth();
}


wxFORCE_LINK_THIS_MODULE(KeyValuePropertyPanel)


IMPLEMENT_DYNAMIC_CLASS(KeyValuePropertyPanel, PropertyPanel)


KeyValuePropertyPanel::KeyValuePropertyPanel()
  : PropertyPanel()
{
}


KeyValuePropertyPanel::KeyValuePropertyPanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id,
        const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
  : PropertyPanel()
{
  Create(calculation, parent, id, pos, size, style, name);
}


bool KeyValuePropertyPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id,
        const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
{
  if (!PropertyPanel::Create(calculation, parent, id, pos, size, style, name)) {
    wxFAIL_MSG( wxT("KeyValuePropertyPanel creation failed") );
    return false;
  }

  // The rows sit in a grid of their own so that a note can stand above them.
  SetSizer(new wxBoxSizer(wxVERTICAL));
  p_grid = new wxFlexGridSizer(3, 0, 5); // three columns
  GetSizer()->Add(p_grid, 1, wxEXPAND);
  //  In a narrow pane the names give way (fitRows), never value or unit.
  p_grid->AddGrowableCol(0, 1);

  return true;
}


KeyValuePropertyPanel::~KeyValuePropertyPanel()
{
}


//  Group names are the "group" column of data/client/config/properties, in
//  display order.  A property with no (or an unknown) group goes last.
static const char *GROUPS[] = {"Final value", "Average over run (\xC2\xB1 s.d.)",
                               "Total", "Components", "Thermochemistry",
                               "Solvation", "Counterpoise", "Derived", ""};
static const char *INIFILE = "wxbuilder.ini";


namespace {

const int PAD = 8;   // left and right of a row

struct Row { string key, value, units, group; size_t order; };

//  Pads text to x pixels.  A space is several pixels wide, so rows padded
//  with spaces alone end up ragged; thin spaces make up the difference.
void padTo(wxString& text, int x, int spaceW, wxDC& dc)
{
  const wxString thin(wxUniChar(0x2009));
  const wxString start = text + " ";
  wxString best = start;
  int miss = std::abs(dc.GetTextExtent(start).x - x);
  for (int t = 0; t < 6 && miss > 0; t++) {
    wxString tail;
    for (int i = 0; i < t; i++) tail += thin;
    const int left = x - dc.GetTextExtent(start + tail).x;
    if (left < 0) break;
    for (int n = left / spaceW; n <= left / spaceW + 1; n++) {
      const wxString tried = start + wxString(' ', n) + tail;
      const int off = std::abs(dc.GetTextExtent(tried).x - x);
      if (off < miss) { miss = off; best = tried; }
    }
  }
  text = best;
}

//  "name   value   unit" with the value right-aligned under the widest
//  value; a name wider than the column is cut with "...".
wxString rowText(const string& rowKey, const string& rowValue,
                 const string& rowUnits, int keyW,
                 int valW, int spaceW, int gap, wxDC& dc)
{
  wxString out = wxString::FromUTF8(rowKey);
  while (out.length() > 4 && dc.GetTextExtent(out).x > keyW)
    out = out.Left(out.length() - 4) + "...";
  const wxString value = wxString::FromUTF8(rowValue);
  padTo(out, keyW + gap + valW - dc.GetTextExtent(value).x, spaceW, dc);
  out += value;
  if (!rowUnits.empty()) {
    padTo(out, keyW + gap + valW + gap, spaceW, dc);
    out += wxString::FromUTF8(rowUnits);
  }
  return out;
}

//  Rows of one group in one unit get the decimals of the longest of them,
//  so that they can be compared digit by digit.
void sameDecimals(vector<Row>& rows)
{
  const auto decimals = [](const Row& r) {
    const size_t dot = r.value.find('.');
    return dot == string::npos ||
           r.value.find_first_not_of("-0123456789.") != string::npos
               ? 0 : int(r.value.size() - dot - 1);
  };
  std::map<std::pair<string, string>, int> most;
  for (const Row& r : rows) {
    int& n = most[{r.group, r.units}];
    n = std::max(n, decimals(r));
  }
  for (Row& r : rows) {
    const int n = decimals(r);
    if (n > 0 && !r.units.empty())
      r.value.append(most[{r.group, r.units}] - n, '0');
  }
}

//  n significant figures without an exponent, so a large energy reads
//  -64995, not -6.4995e+04.
string sigFigs(double v, int n)
{
  if (v == 0.0 || !std::isfinite(v)) return v == 0.0 ? "0" : "-";
  int dec = std::max(0, n - 1 - (int)std::floor(std::log10(std::fabs(v))));
  return string(wxString::Format("%.*f", dec, v).ToUTF8());
}

//  GROMACS logs no fluctuations, so the s.d. is that of the logged steps;
//  the average is the run's own (the log's AVERAGES block) when it has one.
string meanSd(double mean, double sd)
{
  if (!(sd > 0.0)) return sigFigs(mean, 5);
  int dec = std::max(0, 1 - (int)std::floor(std::log10(sd)));
  return string(wxString::Format("%.*f \xC2\xB1 %.*f", dec, mean, dec, sd).ToUTF8());
}

const PropVector *vectorOf(IPropCalculation *calc, const string& key)
{
  const PropVector *v = dynamic_cast<PropVector*>(calc->getProperty(key));
  return v && v->rows() > 0 ? v : 0;
}

//  The MD Summary rows (#334): a minimisation has only its end state; a
//  dynamics run adds the average and s.d. of each quantity, over production
//  only if the run has stages (#1483).  AVERAGED names those steps.
void mdSummaryRows(IPropCalculation *calc, vector<Row>& rows, string& averaged)
{
  struct Q { const char *label, *vec, *avg; };
  static const Q QS[] = {
    {"Potential Energy", "MDPEVEC", "MDPEAVG"},
    {"Kinetic Energy", "MDKEVEC", "MDKEAVG"},
    {"Total Energy", "TEVEC", "MDTEAVG"},
    {"Temperature", "TEMPVEC", "MDTEMPAVG"},
    {"Pressure", "PRESSVEC", "MDPRESAVG"},
    {"Volume", "MDVOLVEC", "MDVOLAVG"},
    {"Density", "MDDENSVEC", "MDDENSAVG"}};
  const bool dynamics = vectorOf(calc, "MDKEVEC") != 0;
  double start = 0;
  const double *production = 0;
  if (TProperty *p = calc->getProperty("MDPRODSTART")) {
    start = p->scalarize();
    production = &start;
  }
  const PropVector *timeVec = vectorOf(calc, "TIMEVEC");
  const vector<double> times = timeVec ? timeVec->values() : vector<double>();
  size_t order = 0;
  for (int pass = 0; pass < 2; pass++) {
    if (pass == 1 && !dynamics) break;
    for (const Q& q : QS) {
      if (!dynamics && string(q.vec) != "MDPEVEC") continue;
      const PropVector *vec = vectorOf(calc, q.vec);
      if (!vec) continue;
      const vector<double>& vals = vec->values();
      string units = vec->units() == "NA" ? "" : unitLabel(vec->units());
      if (string(q.vec) == "MDVOLVEC") units = "nm\xC2\xB3";
      if (string(q.vec) == "MDDENSVEC") units = "kg/m\xC2\xB3";
      Row row;
      row.key = q.label;
      row.units = units;
      row.order = order++;
      if (pass == 0) {
        row.group = "Final value";
        row.value = sigFigs(vals.back(), 5);
      } else {
        row.group = GROUPS[1];
        double mean = 0, sd = 0;
        const mdaverage::Range range = mdaverage::over(times, vals.size(), production);
        if (averaged.empty()) averaged = range.title;
        mdaverage::meanSd(vals, range.first, mean, sd);
        //  The code's own average is over the whole run.
        TProperty *avg = range.stages ? 0 : calc->getProperty(q.avg);
        if (avg) mean = avg->scalarize();
        row.value = range.first < vals.size() ? meanSd(mean, sd) : "-";
      }
      rows.push_back(row);
    }
    //  The slope of the stress-strain curve (#1483); its range is that of the
    //  parsers' md_stretch.py.
    if (pass == 0) {
      static const struct { const char *key, *label; } SLOPES[] = {
        {"MDYOUNG", "Young's Modulus (to 1 % strain)"},
        {"MDSHEAR", "Shear Modulus (to 1 % strain)"},
        {"MDSTIFF", "Stiffness, Sides Fixed (to 1 % strain)"},
        {"MDELC11", "Elastic Constant C11 (cubic)"},
        {"MDELC12", "Elastic Constant C12 (cubic)"},
        {"MDELC44", "Elastic Constant C44 (cubic)"},
        {"MDBULK", "Bulk Modulus"},
        {"MDSHEARH", "Shear Modulus, Polycrystal"},
        {"MDYOUNGH", "Young's Modulus, Polycrystal"},
        {"MDKAPPA", "Thermal Conductivity"},
        {"MDKAPPAERR", "Error of the Thermal Conductivity"}};
      for (const auto& s : SLOPES) {
        TProperty *slope = calc->getProperty(s.key);
        if (!slope) continue;
        Row row;
        row.key = s.label;
        row.value = sigFigs(slope->scalarize(), 3);
        row.units = strncmp(s.key, "MDKAPPA", 7) ? "GPa" : "W/(m K)";
        row.group = "Final value";
        row.order = order++;
        rows.push_back(row);
      }
    }
    if (pass == 0 && !dynamics) {
      if (TProperty *f = calc->getProperty("FMAX")) {
        Row row;
        row.key = "Maximum Force";
        row.value = sigFigs(f->scalarize(), 5);
        row.units = "kJ/mol/nm";
        row.group = "Final value";
        row.order = order++;
        rows.push_back(row);
      }
    }
  }
}

}  // namespace


//  A GROMACS run is shown by the MD Summary panel; the one-value Energies
//  and Pressure panels would repeat its numbers.
bool KeyValuePropertyPanel::isRelevant(IPropCalculation *calc) const
{
  const string name = getName();
  if (name != "Energies" && name != "Pressure") return true;
  try {
    return calc->getProperty("MDPEVEC") == 0;
  } catch (...) {
    return true;
  }
}


bool KeyValuePropertyPanel::isFolded(const string& group) const
{
  bool folded = (group == "Components");
  ewxConfig::getConfig(INIFILE)->Read("Energies/Fold/" + group, &folded);
  return folded;
}


bool KeyValuePropertyPanel::toggleGroup(const string& group)
{
  bool folded = !isFolded(group);
  ewxConfig::getConfig(INIFILE)->Write("Energies/Fold/" + group, folded);
  refresh();
  if (GetParent()) GetParent()->Layout();
  return folded;
}


void KeyValuePropertyPanel::refresh()
{
  //  Clear(true), not DestroyChildren(): the headings' spacers are not
  //  windows, and left in the sizer they shift every later row by a cell.
  p_grid->Clear(true);
  p_rows.clear();
  p_rowWindows.clear();

  vector<Row> rows;
  string thermoTemp, thermoPres, solvModel, averaged;
  bool grouped = false;
  set<string> names = getPropertyNames();
  // MOPAC publishes its heat of formation as TE too; listing that number
  // again as "Total Energy" would call it something it is not.
  if (names.count("HFENERGY") && names.count("TE")) {
    TProperty *hof = getCalculation()->getProperty("HFENERGY");
    TProperty *te = getCalculation()->getProperty("TE");
    if (hof && te && hof->scalarize() == te->scalarize() &&
        hof->units() == te->units())
      names.erase("TE");
  }
  if (getName() == "MD Summary") {
    mdSummaryRows(getCalculation(), rows, averaged);
    grouped = true;
    names.clear();
  }
  set<string>::iterator nameIt;
  for (nameIt = names.begin(); nameIt != names.end(); nameIt++) {
    TProperty *tprop = getCalculation()->getProperty(*nameIt);
    const Property_Ref *propRef = PropFactory::getPropRef(*nameIt);
    if (!tprop) continue;
    if (*nameIt == "SOLVMODEL") {
      // A string: shown in the Solvation heading, not as a row.
      if (PropString *ps = dynamic_cast<PropString*>(tprop)) solvModel = ps->value();
      continue;
    }
    if (*nameIt == "CPTABLE") {
      // A string row: the counterpoise energies in kJ/mol and kcal/mol (#1091).
      PropString *ps = dynamic_cast<PropString*>(tprop);
      if (!ps) continue;
      Row row;
      row.key = propRef ? propRef->long_name : *nameIt;
      row.value = ps->value();
      row.group = "Counterpoise";
      row.order = propRef ? propRef->order : 0;
      grouped = true;
      rows.push_back(row);
      continue;
    }
    string units = tprop->units()=="NA"? "": unitLabel(tprop->units());
    wxString valueStr = valueLabel(tprop->scalarize(), 10);
    if (*nameIt == "THERMOTEMP") {
      // Shown in the Thermochemistry heading, not as a row.
      thermoTemp = string(wxString::Format("%g", tprop->scalarize()).c_str()) + " " +
                   (units == "Kelvin" ? string("K") : units);
      continue;
    }
    if (*nameIt == "THERMOPRES") {
      thermoPres = string(wxString::Format("%g", tprop->scalarize()).c_str()) + " " +
                   (units.empty() ? string("atm") : units);
      continue;
    }
    Row row;
    row.key = propRef ? propRef->long_name : *nameIt;
    row.value = valueStr.c_str();
    row.units = units;
    row.group = propRef ? propRef->group : "";
    if (std::find(std::begin(GROUPS), std::end(GROUPS), row.group) ==
        std::end(GROUPS))
      row.group = "";
    row.order = propRef ? propRef->order : 0;
    grouped = grouped || !row.group.empty();
    rows.push_back(row);
  }

  if (getName() != "MD Summary") sameDecimals(rows);   // that one has its own

  //  Without groups (the S**2 panel) the old order is kept: alphabetical,
  //  "Total..." last.  With them, each group lists in the file's order.
  if (!grouped) {
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
      bool ta = a.key.compare(0, 5, "Total") == 0;
      bool tb = b.key.compare(0, 5, "Total") == 0;
      return ta != tb ? tb : a.key < b.key;
    });
  } else {
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
      return a.order < b.order;
    });
  }

  wxSizer *sizer = p_grid;
  const long left = wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL;
  //  The panel's own sizer has no border, so values touched the edge.
  wxClientDC dc(this);
  dc.SetFont(GetFont());
  const int spaceW = std::max(1, dc.GetTextExtent(" ").x);
  int keyW = 0, valW = 0;
  for (const Row& r : rows) {
    keyW = std::max(keyW, dc.GetTextExtent(wxString::FromUTF8(r.key)).x);
    valW = std::max(valW, dc.GetTextExtent(wxString::FromUTF8(r.value)).x);
  }
  keyW = std::min(keyW, 28 * dc.GetCharWidth());   // longer names are cut
  for (const char *groupName : GROUPS) {
    const string name = groupName;
    vector<const Row*> members;
    for (const Row& row : rows)
      if (!grouped || row.group == name) members.push_back(&row);
    if (members.empty()) continue;

    bool folded = false;
    if (grouped) {
      folded = isFolded(name);
      string title = name.empty() ? "Other" : name;
      if (name == "Thermochemistry" && (!thermoTemp.empty() || !thermoPres.empty())) {
        string conds = thermoTemp;
        if (!thermoPres.empty()) conds += (conds.empty() ? "" : ", ") + thermoPres;
        title += " (" + conds + ")";
      }
      //  The group's own name stays the key its fold is stored under.
      if (name == GROUPS[1] && !averaged.empty())
        title = averaged + " (\xC2\xB1 s.d.)";
      if (name == "Solvation" && !solvModel.empty())
        title += " (" + solvModel + ")";
      string text = (folded ? "\xE2\x96\xB8 " : "\xE2\x96\xBE ") + title;
      if (folded) text += " (" + std::to_string(members.size()) + ")";
      //  The fold arrow is drawn, not a "▾" in the label: wxMSW measured
      //  that glyph narrower than the native control drew it (a fallback
      //  font), and the control wrapped the title out of sight.
      wxBoxSizer *headSizer = new wxBoxSizer(wxHORIZONTAL);
      const wxString headText = wxString::FromUTF8(title + (folded ? " (" +
              std::to_string(members.size()) + ")" : string()));
      ewxStaticText *head = new ewxStaticText(this, wxID_ANY, headText,
          wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
      head->SetToolTip(headText);
      head->SetFont(head->GetFont().Bold());
      FoldArrow *arrow = new FoldArrow(this, !folded, head->GetCharHeight());
      headSizer->Add(arrow, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 3);
      head->SetMinSize(wxSize(labelMin(head), -1));
      headSizer->Add(head, 1, wxALIGN_CENTER_VERTICAL);
      for (wxWindow *w : {static_cast<wxWindow*>(arrow),
                          static_cast<wxWindow*>(head)}) {
        w->SetCursor(wxCursor(wxCURSOR_HAND));
        w->Bind(wxEVT_LEFT_DOWN, [this, name](wxMouseEvent&) {
          CallAfter([this, name]() { toggleGroup(name); });
        });
      }
      sizer->Add(headSizer, 0, wxEXPAND|wxALIGN_CENTER_VERTICAL|wxLEFT|wxRIGHT, PAD);
      sizer->AddSpacer(0);
      sizer->AddSpacer(0);
      p_rows.push_back("H " + text);
    }
    if (!folded) {
      for (const Row *row : members) {
        //  One selectable label per row, so a drag takes name, value and
        //  unit together (#408); the columns are lined up with padding
        //  measured in pixels, since a label has no tab stops.
        const wxString text = rowText(row->key, row->value, row->units, keyW,
                                      valW, spaceW, 3*spaceW, dc);
        wxWindow *value = ewxSelectableValue(this, text, 0);
        value->SetToolTip(wxString::FromUTF8(row->key));
        sizer->Add(value, 0, left|wxLEFT|wxRIGHT, PAD);
        sizer->AddSpacer(0);
        sizer->AddSpacer(0);
        p_rowWindows.push_back({row->key, value, value, row->value, row->units});
        const string rowKey = row->key;
        value->Bind(wxEVT_CONTEXT_MENU, [this, rowKey](wxContextMenuEvent&) {
          copyMenu(rowKey);
        });
        p_rows.push_back("R " + row->key + " | " + row->value + " | " +
                         row->units);
      }
    }
    if (!grouped) break;
  }

  GetSizer()->Fit(this);
  GetSizer()->SetSizeHints(this);
  p_fitWidth = 0;
  CallAfter([this]() { fitRows(); });
}


void KeyValuePropertyPanel::fitRows()
{
  const int width = GetClientSize().x;
  if (width == p_fitWidth || p_rowWindows.empty() || width < 100) return;
  p_fitWidth = width;
  wxClientDC dc(this);
  dc.SetFont(GetFont());
  const int spaceW = std::max(1, dc.GetTextExtent(" ").x);
  int keyW = 0, valW = 0, unitW = 0;
  for (const RowWindows& r : p_rowWindows) {
    keyW = std::max(keyW, dc.GetTextExtent(wxString::FromUTF8(r.key)).x);
    valW = std::max(valW, dc.GetTextExtent(wxString::FromUTF8(r.valueText)).x);
    unitW = std::max(unitW, dc.GetTextExtent(wxString::FromUTF8(r.unitText)).x);
  }
  keyW = std::min(keyW, 28 * dc.GetCharWidth());
  //  The grid's two empty columns, and a space of rounding per gap.
  const int room = width - 2*PAD - 2*p_grid->GetHGap() - 2*spaceW - valW - unitW;
  int gap = 3*spaceW;
  if (keyW + 2*gap > room) gap = 2*spaceW;
  if (keyW + 2*gap > room)
    keyW = std::max(room - 2*gap, std::min(keyW, 16 * dc.GetCharWidth()));
  bool changed = false;
  for (const RowWindows& r : p_rowWindows) {
    const wxString text = rowText(r.key, r.valueText, r.unitText, keyW, valW,
                                  spaceW, gap, dc);
    if (r.value->GetLabel() == text) continue;
    r.value->SetLabel(text);
    changed = true;
  }
  if (changed) Layout();
}


std::vector<std::string> KeyValuePropertyPanel::rowSelectable() const
{
  std::vector<std::string> out;
  for (const RowWindows& r : p_rowWindows)
    out.push_back(r.key + " | " + std::string(r.value->GetLabel().ToUTF8()) +
                  " | " + (ewxIsSelectable(r.value) ? "1" : "0"));
  return out;
}


std::vector<std::string> KeyValuePropertyPanel::rowColumns() const
{
  std::vector<std::string> out;
  wxClientDC dc(const_cast<KeyValuePropertyPanel*>(this));
  dc.SetFont(GetFont());
  for (const RowWindows& r : p_rowWindows) {
    const wxString text = r.value->GetLabel();
    const wxString unit = wxString::FromUTF8(r.unitText);
    const wxString before = text.Left(text.length() - unit.length());
    wxString toValue = before;
    while (toValue.EndsWith(" ") || toValue.EndsWith(wxString(wxUniChar(0x2009)))) toValue.RemoveLast();
    out.push_back(r.key + " | " + std::to_string(dc.GetTextExtent(toValue).x) + " | " +
                  (unit.empty() ? string("-") : std::to_string(dc.GetTextExtent(before).x)));
  }
  return out;
}


std::vector<std::string> KeyValuePropertyPanel::rowFit() const
{
  std::vector<std::string> out;
  for (const RowWindows& r : p_rowWindows)
    out.push_back(r.key + " | " +
                  std::to_string(r.value->GetRect().GetRight()) + " | " +
                  std::to_string(r.unit->GetRect().GetRight()) + " | " +
                  std::to_string(GetClientSize().x));
  return out;
}


void KeyValuePropertyPanel::initialize()
{
  refresh();
  //  Later: GTK drops a label's new size while it hands out sizes.
  Bind(wxEVT_SIZE, [this](wxSizeEvent& ev) {
    CallAfter([this]() { fitRows(); });
    ev.Skip();
  });
  //  Right-click on the panel's background: copy every row.
  Bind(wxEVT_CONTEXT_MENU, [this](wxContextMenuEvent&) { copyMenu(""); });
}


wxString KeyValuePropertyPanel::copyText(const std::string& key, bool unit) const
{
  for (const RowWindows& r : p_rowWindows)
    if (r.key == key)
      return wxString::FromUTF8(r.valueText +
                                (unit && !r.unitText.empty() ? " " + r.unitText
                                                             : std::string()));
  return wxEmptyString;
}


wxString KeyValuePropertyPanel::copyAllText() const
{
  wxString out;
  for (const RowWindows& r : p_rowWindows)
    out += wxString::FromUTF8(r.key + "\t" + r.valueText + "\t" + r.unitText + "\n");
  return out;
}


void KeyValuePropertyPanel::copyMenu(const std::string& key)
{
  enum { ID_VALUE = wxID_HIGHEST + 1, ID_WITH_UNIT, ID_ALL };
  wxMenu menu;
  if (!key.empty()) {
    menu.Append(ID_VALUE, _("Copy value"));
    menu.Append(ID_WITH_UNIT, _("Copy value with unit"));
  }
  menu.Append(ID_ALL, _("Copy all"));
  const int id = ewxPopupMenuChoice(this, menu);
  wxString text = id == ID_VALUE ? copyText(key, false)
                : id == ID_WITH_UNIT ? copyText(key, true)
                : id == ID_ALL ? copyAllText() : wxString();
  if (text.empty() || !wxTheClipboard->Open()) return;
  wxTheClipboard->SetData(new wxTextDataObject(text));
  wxTheClipboard->Close();
}

