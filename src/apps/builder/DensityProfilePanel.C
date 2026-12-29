#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <atomic>
#include <memory>

#include <wx/weakref.h>
#include <wx/bitmap.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/checklst.h>
#include <wx/choice.h>
#include <wx/dcmemory.h>
#include <wx/image.h>
#include <wx/link.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/panel.h>
#include <wx/progdlg.h>
#include <wx/stopwatch.h>
#include <wx/timer.h>
#include <wx/utils.h>
#include <wx/spinctrl.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>
#include <wx/wrapsizer.h>

#include "DensityFragments.H"
#include "wxgui/ExportFileDialog.H"
#include "PointNote.H"
#include "wxgui/ewxConfig.H"
#include "dsm/IPropCalculation.H"
#include "tdat/PropVecString.H"

#include "tdat/Fragment.H"
#include "util/BackgroundWork.H"
#include "util/Event.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "inv/nodes/SoSwitch.H"
#include "inv/nodes/SoSeparator.H"
#include "inv/nodes/SoMaterial.H"
#include "inv/nodes/SoLightModel.H"
#include "inv/nodes/SoSphere.H"
#include "inv/nodes/SoTranslation.H"
#include "wxviz/SGViewer.H"
#include "DensityProfilePanel.H"
#include "XYPlotCanvas.H"

namespace {

const wxWindowID ID_MODE = wxNewId(), ID_ATOM = wxNewId(), ID_QUANTITY = wxNewId(),
                 ID_SHOW = wxNewId(), ID_SPIN = wxNewId(), ID_UNIT = wxNewId(),
                 ID_LIST = wxNewId(), ID_COMBINE = wxNewId(), ID_CLIP = wxNewId(), ID_MARGIN = wxNewId(),
                 ID_PNG = wxNewId(), ID_CSV = wxNewId(), ID_XAXIS = wxNewId(),
                 ID_YAXIS = wxNewId(), ID_WHOLE = wxNewId(), ID_MORE = wxNewId(),
                 ID_SHIFT = wxNewId(), ID_SHIFTDIR = wxNewId(), ID_DIFF = wxNewId(),
                 ID_CYLINDER = wxNewId();

const double BOHR_ANG = 0.52917721092;

//  Interactive accuracy: 0.0075 A steps and 302 directions resolve every
//  maximum of a first-row atom to well under 0.01 A.
const int GRID_POINTS = 801;
const int AUTO_ABOVE = 8;       // more occupied orbitals than this: Total + the largest few
const int AUTO_ORBITALS = 4;
const int ANGULAR_POINTS = 302;

wxString U(const char *utf8) { return wxString::FromUTF8(utf8); }

//  Colour-blind safe (Okabe-Ito without black, which is the total's, then
//  five more).  Past the end the colours return as dashed lines, so no two
//  curves ever look alike.
wxColour curveColour(int i)
{
  static const char *hex[] = { "#E69F00", "#56B4E9", "#009E73", "#0072B2", "#D55E00",
                               "#CC79A7", "#7F7F7F", "#8C510A", "#35978F", "#762A83",
                               "#B2182B", "#F0E442" };
  return wxColour(hex[i % 12]);
}

//  What a radial curve shows, in words.
wxString radialText(const RadialDist::Curve& c, bool radial, const wxString& length)
{
  if (!radial) {
    size_t at = 0;
    for (size_t i = 0; i < c.p.size(); i++) if (c.p[i] > c.p[at]) at = i;
    return at < 3 ? wxString("largest at the nucleus") : wxString("no maximum at the nucleus");
  }
  if (c.maxR.empty()) return "no maximum";
  if (c.maxR.size() == 1)
    return wxString::Format("most probable distance %.3g %s", c.maxR[0], length);
  wxString t = "maxima at ";
  for (size_t k = 0; k < c.maxR.size(); k++)
    t += wxString::Format("%s%.3g", k == 0 ? "" : (k + 1 == c.maxR.size() ? " and " : ", "), c.maxR[k]);
  return t + " " + length;
}

//  Where along the line s lies, by the nearest atom.
wxString whereText(double s, const std::vector<LineProfile::Mark>& marks, double tol,
                   const wxString& length)
{
  if (marks.empty()) return wxString::Format("at %.3g %s along the line", s, length);
  size_t near = 0;
  for (size_t k = 0; k < marks.size(); k++)
    if (std::fabs(s - marks[k].s) < std::fabs(s - marks[near].s)) near = k;
  const double d = std::fabs(s - marks[near].s);
  const wxString name = U(marks[near].label.c_str());
  if (d < tol) return "at " + name;
  if (marks.size() >= 2 && s > marks.front().s && s < marks.back().s) {
    //  Between the two atoms on either side of s.
    size_t lo = 0;
    for (size_t k = 0; k < marks.size(); k++) if (marks[k].s <= s) lo = k;
    const size_t hi = std::min(lo + 1, marks.size() - 1);
    return "between " + U(marks[lo].label.c_str()) + " and " + U(marks[hi].label.c_str()) +
           wxString::Format(", %.3g %s from %s", s - marks[lo].s, length, U(marks[lo].label.c_str()));
  }
  return wxString::Format("%.3g %s from ", d, length) + name;
}

//  What a line curve shows: where it is largest, and for psi where it changes sign.
wxString lineText(const RadialDist::Curve& c, const std::vector<double>& s,
                  const std::vector<LineProfile::Mark>& marks, int quantity,
                  const wxString& length)
{
  const double tol = length == "bohr" ? 0.1 / BOHR_ANG : 0.1;
  size_t at = 0;
  for (size_t i = 0; i < c.p.size(); i++)
    if (std::fabs(c.p[i]) > std::fabs(c.p[at])) at = i;
  const double top = std::fabs(c.p[at]);
  if (top <= 0) return "zero everywhere on the line";
  wxString t = (quantity == 2 ? "largest magnitude " : "largest ") + whereText(s[at], marks, tol, length);
  if (quantity == 2) {
    int found = 0;
    for (size_t i = 1; i < c.p.size() && found < 3; i++) {
      const double a = c.p[i-1], b = c.p[i];
      if (std::fabs(a) < 1e-6 * top || std::fabs(b) < 1e-6 * top || a * b >= 0) continue;
      const double x = s[i-1] + (s[i] - s[i-1]) * a / (a - b);
      t += "; changes sign " + whereText(x, marks, tol, length) + " (node)";
      found++;
    }
  }
  return t;
}

}  // namespace


IMPLEMENT_DYNAMIC_CLASS(DensityProfilePanel, VizPropertyPanel)
wxFORCE_LINK_THIS_MODULE(DensityProfilePanel)

DensityProfilePanel::DensityProfilePanel()
  : VizPropertyPanel(), p_sumError(-1.0), p_sumPeak(0.0), p_ok(false), p_busy(false),
    p_atomsOnly(false), p_autoActive(false), p_showDensityList(true), p_moreOpen(false), p_mode(0), p_atomA(0),
    p_atomB(0), p_centre(0), p_quantity(0),
    p_show(0), p_spin(0), p_unit(0), p_xaxis(0), p_yaxis(0), p_shiftDir(0), p_margin(0),
    p_shift(0), p_more(0), p_moreButton(0), p_outer(0), p_inner(0), p_labelXAxis(0),
    p_labelYAxis(0), p_labelA(0), p_labelB(0),
    p_labelCentre(0), p_labelMargin(0), p_list(0), p_combine(0), p_clip(0), p_text(0), p_plot(0)
{
  p_inProgressUpdate = false;
}

DensityProfilePanel::DensityProfilePanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
  : DensityProfilePanel()
{
  Create(calculation, parent, id, pos, size, style, name);
}

DensityProfilePanel::~DensityProfilePanel()
{
  clearMarker();
  cancelAverage();
  unsubscribe();
}

bool DensityProfilePanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
{
  if (!VizPropertyPanel::Create(calculation, parent, id, pos, size, style, name)) {
    wxFAIL_MSG( wxT("DensityProfilePanel creation failed") );
    return false;
  }
  SetSizer(new wxBoxSizer(wxVERTICAL));
  subscribe();
  return true;
}

bool DensityProfilePanel::isRelevant(IPropCalculation *propCalc) const
{
  return propCalc != 0 && propCalc->getProperty("MO") != 0 &&
         propCalc->getProperty("ORBOCC") != 0;
}

void DensityProfilePanel::initialize()
{
  build();
}

void DensityProfilePanel::build()
{
  wxSizer *top = GetSizer();
  p_eval.reset(new DensityPlane::Evaluator);
  p_ok = p_eval->build(getCalculation());
  const int RIGHT = wxALIGN_CENTER_VERTICAL | wxRIGHT;
  addOrbitalPointNote(this, top, getCalculation());

  //  Orbital list, plot and notes in splitters, so each can be given more room.
  if (!p_ok) {
    top->Add(new wxStaticText(this, wxID_ANY,
             wxString::FromUTF8(p_eval->complaint.c_str())), 0, wxALL, 8);
    return;
  }
  p_outer = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                 wxSP_LIVE_UPDATE | wxSP_3DSASH);
  p_inner = new wxSplitterWindow(p_outer, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                 wxSP_LIVE_UPDATE | wxSP_3DSASH);
  p_list = new wxCheckListBox(p_outer, ID_LIST, wxDefaultPosition, wxSize(-1, 46));
  p_plot = new XYPlotCanvas(p_inner);
  p_plot->setKeepYBottom(true);
  p_plot->SetMinSize(wxSize(240, 160));
  p_text = new wxTextCtrl(p_inner, wxID_ANY, wxEmptyString, wxDefaultPosition,
                          wxSize(-1, 44), wxTE_MULTILINE | wxTE_READONLY);
  const int natoms = (int)p_eval->symbols.size();

  //  Only the mode and its atoms stay above the list; everything else is
  //  folded under "Options" so the plot gets the height.
  wxWrapSizer *row1 = new wxWrapSizer(wxHORIZONTAL);
  p_more = new wxPanel(this);
  wxWrapSizer *rowMore = new wxWrapSizer(wxHORIZONTAL);
  p_more->SetSizer(rowMore);
  p_mode = new wxChoice(this, ID_MODE);
  p_mode->Append("Along a line");
  p_mode->Append("Around an atom");
  p_mode->SetToolTip("A line through two atoms, or the average over spheres about one atom");
  row1->Add(p_mode, 0, RIGHT, 12);

  const std::vector<std::string> labels = p_eval->atomLabels();
  auto atomChoice = [&](wxChoice *&c, wxStaticText *&l, const char *text) {
    c = new wxChoice(this, ID_ATOM);
    for (const std::string& a : labels) c->Append(U(a.c_str()));
    l = new wxStaticText(this, wxID_ANY, text);
    wxBoxSizer *pair = new wxBoxSizer(wxHORIZONTAL);
    pair->Add(l, 0, RIGHT, 4);
    pair->Add(c, 0, wxALIGN_CENTER_VERTICAL);
    row1->Add(pair, 0, RIGHT, 10);
  };
  atomChoice(p_atomA, p_labelA, "From");
  atomChoice(p_atomB, p_labelB, "to");
  atomChoice(p_centre, p_labelCentre, "Centre");

  p_quantity = new wxChoice(p_more, ID_QUANTITY);
  rowMore->Add(p_quantity, 0, RIGHT, 12);
  //  Only for the plane integral: how much charge lies near the line.
  p_cylinder = new wxSpinCtrlDouble(p_more, ID_CYLINDER, "0.0", wxDefaultPosition,
                                    wxSize(130, -1), wxSP_ARROW_KEYS, 0.0, 10.0, 0.0, 0.25);
  p_cylinder->SetMinSize(wxSize(130, -1));
  p_cylinder->SetToolTip(U("Integrate only within this distance of the line, in \xC3\x85 "
                           "(a cylinder about the bond); 0 integrates over the whole plane"));
  p_labelCylinder = new wxStaticText(p_more, wxID_ANY, "within radius (0 = all)");
  wxBoxSizer *cylPair = new wxBoxSizer(wxHORIZONTAL);
  cylPair->Add(p_labelCylinder, 0, RIGHT, 4);
  cylPair->Add(p_cylinder, 0, wxALIGN_CENTER_VERTICAL);
  rowMore->Add(cylPair, 0, RIGHT, 12);
  p_show = new wxChoice(p_more, ID_SHOW);
  rowMore->Add(p_show, 0, RIGHT, 12);
  p_spin = new wxChoice(p_more, ID_SPIN);
  p_spin->Append("alpha");
  p_spin->Append("beta");
  p_spin->Append(U("alpha + beta"));
  p_spin->SetSelection(2);
  p_spin->Show(p_eval->unrestricted);
  rowMore->Add(p_spin, 0, RIGHT, 12);

  p_xaxis = new wxChoice(p_more, ID_XAXIS);
  p_xaxis->Append("Linear");
  p_xaxis->Append(U("\xE2\x88\x9A" "r"));
  p_xaxis->Append("log r");
  p_xaxis->SetSelection(0);
  p_xaxis->SetToolTip(U("The r axis: linear, square root (spreads the region near the nucleus) or logarithmic"));
  p_labelXAxis = new wxStaticText(p_more, wxID_ANY, "r axis");
  wxBoxSizer *xPair = new wxBoxSizer(wxHORIZONTAL);
  xPair->Add(p_labelXAxis, 0, RIGHT, 4);
  xPair->Add(p_xaxis, 0, wxALIGN_CENTER_VERTICAL);
  rowMore->Add(xPair, 0, RIGHT, 12);
  p_yaxis = new wxChoice(p_more, ID_YAXIS);
  p_yaxis->Append("Linear");
  p_yaxis->Append("Log");
  p_yaxis->Append(U("√y"));
  p_yaxis->SetSelection(0);
  p_yaxis->SetToolTip(U("Log shows the weak tails (not for a signed ψ); √y spreads the small values and mirrors negative ones about zero"));
  p_labelYAxis = new wxStaticText(p_more, wxID_ANY, "y axis");
  wxBoxSizer *yPair = new wxBoxSizer(wxHORIZONTAL);
  yPair->Add(p_labelYAxis, 0, RIGHT, 4);
  yPair->Add(p_yaxis, 0, wxALIGN_CENTER_VERTICAL);
  rowMore->Add(yPair, 0, RIGHT, 12);
  p_whole = new wxButton(p_more, ID_WHOLE, "Show all");
  p_whole->SetToolTip("Reset the zoom to show the whole curves, including peaks that clip peaks cut off at the nuclei (mouse wheel zooms, Shift+wheel zooms the y axis only, drag pans)");
  rowMore->Add(p_whole, 0, RIGHT, 12);
  p_moreButton = new wxButton(this, ID_MORE, U("Options \xE2\x96\xB8"));
  row1->Add(p_moreButton, 0, RIGHT, 12);
  //  Wide enough for both arrows (GTK hides the "+" of a narrow one).
  p_margin = new wxSpinCtrlDouble(p_more, ID_MARGIN, "2.0", wxDefaultPosition,
                                  wxSize(130, -1), wxSP_ARROW_KEYS, 0.0, 8.0, 2.0, 0.5);
  p_margin->SetMinSize(wxSize(130, -1));
  p_margin->SetToolTip(U("How far the line goes beyond the two atoms, in \xC3\x85"));
  p_labelMargin = new wxStaticText(p_more, wxID_ANY, "Margin");
  wxBoxSizer *marginPair = new wxBoxSizer(wxHORIZONTAL);
  marginPair->Add(p_labelMargin, 0, RIGHT, 4);
  marginPair->Add(p_margin, 0, wxALIGN_CENTER_VERTICAL);
  rowMore->Add(marginPair, 0, RIGHT, 12);
  p_shift = new wxSpinCtrlDouble(p_more, ID_SHIFT, "0.0", wxDefaultPosition,
                                 wxSize(130, -1), wxSP_ARROW_KEYS, -4.0, 4.0, 0.0, 0.25);
  p_shift->SetMinSize(wxSize(130, -1));
  p_shift->SetToolTip(U("Move the line sideways, in \xC3\x85, to profile a \xCF\x80 orbital above the bond (zero on the axis itself)"));
  wxStaticText *shiftLabel = new wxStaticText(p_more, wxID_ANY, "Shift line sideways");
  p_shiftDir = new wxChoice(p_more, ID_SHIFTDIR);
  p_shiftDir->Append("out of the plane");
  p_shiftDir->Append("in the plane");
  p_shiftDir->SetSelection(0);
  p_shiftDir->SetToolTip("The molecular plane holds the atoms and the line; any perpendicular for a linear molecule");
  wxBoxSizer *shiftPair = new wxBoxSizer(wxHORIZONTAL);
  shiftPair->Add(shiftLabel, 0, RIGHT, 4);
  shiftPair->Add(p_shift, 0, RIGHT, 4);
  shiftPair->Add(p_shiftDir, 0, wxALIGN_CENTER_VERTICAL);
  rowMore->Add(shiftPair, 0, RIGHT, 12);

  p_unit = new wxChoice(p_more, ID_UNIT);
  p_unit->Append(U("\xC3\x85"));
  p_unit->Append("bohr");
  p_unit->SetSelection(0);
  wxBoxSizer *unitPair = new wxBoxSizer(wxHORIZONTAL);
  unitPair->Add(new wxStaticText(p_more, wxID_ANY, "Unit"), 0, RIGHT, 6);
  unitPair->Add(p_unit, 0, wxALIGN_CENTER_VERTICAL);
  rowMore->Add(unitPair, 0, RIGHT, 12);

  p_combine = new wxCheckBox(p_more, ID_COMBINE, "combine degenerate");
  p_combine->SetToolTip("One curve for each shell (2p) or set of orbitals of equal energy");
  p_combine->SetValue(true);
  rowMore->Add(p_combine, 0, RIGHT, 12);
  p_clip = new wxCheckBox(p_more, ID_CLIP, "clip peaks");
  p_clip->SetToolTip("Clip nuclear peaks: cut the vertical axis above the highest value away from the nuclei, "
                     "so the bond region is not flattened by the peaks at the nuclei");
  p_clip->SetValue(true);
  rowMore->Add(p_clip, 0, RIGHT, 12);
  p_diff = new wxButton(p_more, ID_DIFF, "Difference...");
  p_diff->SetToolTip("Plot the total density minus the density of other calculations of "
                     "some of the same atoms (the fragments of a complex)");
  rowMore->Add(p_diff, 0, RIGHT, 4);
  rowMore->Add(new wxButton(p_more, ID_PNG, "Export .png..."), 0, wxLEFT | wxRIGHT, 4);
  rowMore->Add(new wxButton(p_more, ID_CSV, "Export .csv..."), 0);

  p_list->SetToolTip("Tick the orbitals for the selected views");
  p_inner->SplitHorizontally(p_plot, p_text, -70);
  p_inner->SetMinimumPaneSize(40);
  p_inner->SetSashGravity(1.0);
  p_outer->SplitHorizontally(p_list, p_inner, 70);
  p_outer->SetMinimumPaneSize(34);
  p_outer->SetSashGravity(0.0);

  top->Add(row1, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);
  top->Add(p_more, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);
  top->Add(p_outer, 1, wxEXPAND | wxALL, 4);
  {
    bool open = false;
    ewxConfig *cfg = ewxConfig::getConfig("wxbuilder.ini");
    if (cfg) cfg->Read("/DensityProfile/MoreOpen", &open, false);
    p_moreOpen = open;
  }

  p_plot->setPointHandler([this](int c, int i) { markPoint(c, i); });
  Bind(wxEVT_SHOW, [this](wxShowEvent& e) {
    if (!e.IsShown()) clearMarker();
    e.Skip();
  });
  Bind(wxEVT_CHOICE, &DensityProfilePanel::onControl, this);
  Bind(wxEVT_CHECKBOX, &DensityProfilePanel::onControl, this);
  Bind(wxEVT_CHECKLISTBOX, &DensityProfilePanel::onControl, this);
  Bind(wxEVT_SPINCTRLDOUBLE, &DensityProfilePanel::onControl, this);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { zoom("whole"); }, ID_WHOLE);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { setMoreOpen(!p_moreOpen); }, ID_MORE);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { chooseFragments(); }, ID_DIFF);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    ExportFileDialog dlg(this, "Export plot", exportCalculation(), "density-profile",
                         "PNG files (*.png)|*.png");
    if (dlg.ShowModal() == wxID_OK && !savePng(dlg.GetPath(), 1100, 700))
      wxMessageBox("The file could not be written.", "Export plot", wxOK | wxICON_ERROR, this);
  }, ID_PNG);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    ExportFileDialog dlg(this, "Export curves", exportCalculation(), "density-profile",
                         "CSV files (*.csv)|*.csv");
    if (dlg.ShowModal() == wxID_OK && !exportCsv(dlg.GetPath()))
      wxMessageBox("The file could not be written.", "Export curves", wxOK | wxICON_ERROR, this);
  }, ID_CSV);

  p_shell = RadialDist::shellLabels(getCalculation(), *p_eval, false);
  //  The symmetry label of each orbital, only if it lines up with them
  //  (the MOs panel's rule).
  {
    PropVecString *pv = (PropVecString*) getCalculation()->getProperty("ORBSYM");
    if (pv != 0 && pv->values().size() == (size_t)p_eval->orbitals(false) && p_shell.empty())
      p_sym = pv->values();
  }
  p_occupied.clear();
  for (int m = 1; m <= p_eval->orbitals(false); m++) {
    const bool a = (size_t)m <= p_eval->occ.size() && p_eval->occ[m-1] > 0.0;
    const bool b = p_eval->unrestricted && (size_t)m <= p_eval->occBeta.size() &&
                   p_eval->occBeta[m-1] > 0.0;
    if (a || b) p_occupied.push_back(m);
  }

  //  An atom: shells about it.  A molecule: along its first bond.
  if (natoms == 1) {
    p_mode->SetSelection(1);
  } else {
    p_mode->SetSelection(0);
  }
  p_atomA->SetSelection(0);
  int nearest = natoms > 1 ? 1 : 0;
  double best = 1e300;
  for (int a = 1; a < natoms; a++) {
    double d2 = 0;
    for (int d = 0; d < 3; d++) {
      const double x = p_eval->coordsAng[3*a + d] - p_eval->coordsAng[d];
      d2 += x*x;
    }
    if (d2 < best) { best = d2; nearest = a; }
  }
  p_atomB->SetSelection(nearest);
  p_centre->SetSelection(RadialDist::defaultCentre(*p_eval));

  fillOrbitals();
  chooseDefaults();
  fillQuantities();
  syncControls();
  recompute();
  applySelection();
  Layout();
}

void DensityProfilePanel::fillOrbitals()
{
  const std::vector<double>& energy = p_eval->energy;
  const std::vector<double>& occ = p_eval->occ;
  p_list->Clear();
  for (int m = 1; m <= p_eval->orbitals(false); m++) {
    wxString item = wxString::Format("%3d", m);
    if ((size_t)m <= tags().size() && !tags()[m-1].empty())
      item += "  " + U(tags()[m-1].c_str());
    if ((size_t)m <= energy.size()) item += wxString::Format("   E %.4f Ha", energy[m-1]);
    if ((size_t)m <= occ.size()) {
      if (p_eval->unrestricted && (size_t)m <= p_eval->occBeta.size())
        item += wxString::Format("   occ %.1f / %.1f", occ[m-1], p_eval->occBeta[m-1]);
      else
        item += wxString::Format("   occ %.1f", occ[m-1]);
    }
    p_list->Append(item);
  }
}

//  An atom shows its occupied orbitals; a molecule the HOMO and the next one.
void DensityProfilePanel::chooseDefaults()
{
  if (p_eval->symbols.size() == 1) {
    for (int m : p_occupied) p_list->Check((unsigned)m - 1, true);
  } else {
    const int homo = p_eval->homo();
    if (homo >= 1 && homo <= (int)p_list->GetCount()) p_list->Check(homo - 1, true);
    if (homo >= 1 && homo < (int)p_list->GetCount()) p_list->Check(homo, true);
    p_autoActive = (int)p_occupied.size() > AUTO_ABOVE;
  }
}

//  The Show choice of the current list, by name.
std::string DensityProfilePanel::showName() const
{
  const int i = p_show->GetSelection();
  if (p_showDensityList) {
    static const char *n[] = { "all", "totalselected", "selected", "total" };
    return i >= 0 && i < 4 ? n[i] : "all";
  }
  return i == 1 ? "all" : "selected";
}

void DensityProfilePanel::selectShow(const std::string& name)
{
  int i = 0;
  if (p_showDensityList)
    i = name == "all" ? 0 : name == "totalselected" ? 1 : name == "total" ? 3 : 2;
  else
    i = name == "all" ? 1 : 0;
  p_show->SetSelection(i);
}

//  The quantity and show choices that apply to the mode and quantity.  A
//  change of quantity keeps what the user is looking at: the same kind of
//  show, so the ticked orbitals stay the ones plotted.
void DensityProfilePanel::fillQuantities(bool resetShow)
{
  const bool atom = p_mode->GetSelection() == 1;
  const int q = p_quantity->GetSelection();
  const std::string was = resetShow ? std::string("all") : showName();
  p_quantity->Clear();
  if (atom) {
    p_quantity->Append("Radial distribution");
    p_quantity->Append(U("Spherical average of \xCF\x88\xC2\xB2"));
    p_quantity->SetToolTip(U("r\xC2\xB2 \xE2\x88\xAE\xCF\x88\xC2\xB2 d\xCE\xA9 against the plain average \xE2\x88\xAE\xCF\x88\xC2\xB2 d\xCE\xA9 / 4\xCF\x80"));
  } else {
    p_quantity->Append(U("Density, n\xC2\xB7\xCF\x88\xC2\xB2 per orbital"));
    p_quantity->Append(U("\xCF\x88\xC2\xB2 of each orbital"));
    p_quantity->Append(U("\xCF\x88, signed"));
    p_quantity->Append("Electrons per length (plane integral)");
    p_quantity->SetToolTip(U("\xCF\x88 shows the sign (phase) and the nodes of an orbital; "
                             "the plane integral adds up the density over each plane "
                             "perpendicular to the line (area = number of electrons)"));
  }
  p_quantity->SetSelection(q >= 0 && q < (int)p_quantity->GetCount() ? q : 0);
  p_show->Clear();
  p_showDensityList = densityLike();
  if (p_showDensityList) {
    p_show->Append("Total + all occupied");
    p_show->Append("Total + selected orbitals");
    p_show->Append("Selected orbitals");
    p_show->Append("Total only");
  } else {
    p_show->Append("Selected orbitals");
    p_show->Append("All occupied orbitals");
  }
  selectShow(was);
}

//  "Selected orbitals" with nothing ticked would plot nothing: the HOMO.
//  The list then scrolls to the first ticked orbital, so what is plotted
//  is what is in view.
void DensityProfilePanel::ensureSelection()
{
  if (showName() == "selected") {
    bool any = false;
    for (unsigned i = 0; i < p_list->GetCount() && !any; i++) any = p_list->IsChecked(i);
    const int homo = p_eval->homo();
    if (!any && homo >= 1 && homo <= (int)p_list->GetCount()) p_list->Check(homo - 1, true);
  }
  for (unsigned i = 0; i < p_list->GetCount(); i++)
    if (p_list->IsChecked(i)) { p_list->EnsureVisible((int)i); break; }
}

bool DensityProfilePanel::differenceOn() const
{
  return p_eval && p_eval->isDifference() && densityLike();
}

bool DensityProfilePanel::setFragments(const std::vector<std::string>& urls, std::string& why)
{
  ensureInitialized();
  if (!p_ok) { why = "The Density Profile is not available for this calculation."; return false; }
  const bool good = DensityFragments::attach(*p_eval, urls, why);
  p_fragments = good ? urls : std::vector<std::string>();
  p_diff->SetLabel(p_fragments.empty() ? wxString("Difference...")
      : wxString::Format("Difference: %d fragment%s...", (int)p_fragments.size(),
                         p_fragments.size() == 1 ? "" : "s"));
  syncControls();
  recompute();
  return good;
}

void DensityProfilePanel::chooseFragments()
{
  std::vector<std::string> chosen;
  if (!DensityFragments::choose(this, getCalculation(), p_fragments, chosen)) return;
  std::string why;
  if (!setFragments(chosen, why))
    wxMessageBox(wxString::FromUTF8(why.c_str()), "Density difference", wxOK | wxICON_WARNING, this);
}

bool DensityProfilePanel::densityLike() const
{
  return p_mode->GetSelection() == 1 || p_quantity->GetSelection() <= 0 ||
         p_quantity->GetSelection() == 3;
}

void DensityProfilePanel::syncControls()
{
  const bool atom = p_mode->GetSelection() == 1;
  for (wxWindow *w : std::initializer_list<wxWindow*>{ p_atomA, p_atomB, p_labelA,
       p_labelB, p_margin, p_labelMargin, p_shift, p_shiftDir })
    w->Show(!atom);
  p_centre->Show(atom);
  p_labelCentre->Show(atom);
  p_cylinder->Show(!atom && p_quantity->GetSelection() == 3);
  p_labelCylinder->Show(!atom && p_quantity->GetSelection() == 3);
  p_combine->Enable(!(!atom && p_quantity->GetSelection() == 2));
  p_clip->Show(!atom);
  //  The r axis is only a choice about an atom; a line has one length.
  if (!atom) p_xaxis->SetSelection(0);
  p_xaxis->Show(atom);
  p_labelXAxis->Show(atom);
  //  Log needs values that are never negative; √y takes either sign.
  const bool signedPsi = (!atom && p_quantity->GetSelection() == 2) || differenceOn();
  if (signedPsi && p_yaxis->GetSelection() == 1) p_yaxis->SetSelection(0);
  p_moreButton->SetLabel(p_moreOpen ? U("Options \xE2\x96\xBE") : U("Options \xE2\x96\xB8"));
  p_more->Show(p_moreOpen);
  Layout();
}

void DensityProfilePanel::remember() const
{
  ewxConfig *cfg = ewxConfig::getConfig("wxbuilder.ini");
  if (!cfg) return;
  cfg->Write("/DensityProfile/MoreOpen", p_moreOpen);
  cfg->Flush();
}

struct DensityProfilePanel::AverageJob
{
  std::atomic<bool> cancel{false};
  std::atomic<bool> userCancelled{false};
  std::atomic<double> fraction{0.0};
  std::atomic<bool> done{false};     // set last: the rest is the panel's then
  bool ok = false;
  std::vector<RadialDist::Curve> curves;
  std::vector<double> axis;
  std::vector<LineProfile::Mark> marks;
  std::function<void(AverageJob&)> finish;
  wxString message;
  wxStopWatch clock;
};

void DensityProfilePanel::recompute()
{
  if (!p_ok || p_busy) return;
  //  Cleared on every way out, an exception included: a stuck flag would
  //  make every later control do nothing.
  struct Busy {
    bool& f;
    explicit Busy(bool& b) : f(b) { f = true; }
    ~Busy() { f = false; }
  } busyFlag(p_busy);
  cancelAverage();
  wxBusyCursor busy;
  const bool atom = p_mode->GetSelection() == 1;
  const bool bohr = p_unit->GetSelection() == 1;
  const bool like = densityLike();
  const int quantity = p_quantity->GetSelection();
  const bool bohrAuto = bohr;
  const bool diff = differenceOn();
  if (p_autoActive && !atom && like && !diff && p_show->GetSelection() <= 1 && !p_ranked) {
    startRanking(bohrAuto);
    return;
  }
  p_ranked = false;
  const int showIdx = p_show->GetSelection();
  //  Density-like: 0 total + all, 1 total + selected, 2 selected, 3 total only.
  //  Otherwise: 0 selected, 1 all occupied.
  const bool wantTotal = like && (diff || showIdx == 0 || showIdx == 1 || showIdx == 3);
  const bool allOccupied = like ? showIdx == 0 : showIdx == 1;
  const bool noOrbitals = like && (diff || showIdx == 3);
  const bool weighted = like && wantTotal;
  const RadialDist::Spin spin = !p_eval->unrestricted ? RadialDist::ALPHA
      : p_spin->GetSelection() == 0 ? RadialDist::ALPHA
      : p_spin->GetSelection() == 1 ? RadialDist::BETA : RadialDist::BOTH;

  std::vector<int> mos;
  if (!noOrbitals) {
    if (allOccupied) mos = p_occupied;
    else for (unsigned i = 0; i < p_list->GetCount(); i++)
      if (p_list->IsChecked(i)) mos.push_back((int)i + 1);
  }
  std::vector<RadialDist::Spec> specs = RadialDist::orbitalSpecs(
      *p_eval, mos, spin, weighted, p_combine->GetValue() && !(!atom && quantity == 2),
      tags(), tagsUnique());
  if (wantTotal) {
    RadialDist::Spec t;
    t.label = diff ? "Density difference" : "Total density";
    specs.push_back(t);
  }

  std::function<bool(AverageJob&)> work;
  std::shared_ptr<DensityPlane::Evaluator> ev = p_eval;
  p_marks.clear();
  //  Kept for markPoint() only with the curves they belong to: a stopped job
  //  leaves the old curves drawn.
  LineProfile::Line markLine = p_lastLine;
  std::vector<double> markCentre(p_lastCentre, p_lastCentre + 3);
  //  Short labels that name the quantity, so they fit a small plot.
  const wxString length = bohr ? wxString("bohr") : U("Å");
  const wxString perVol = length + U("⁻³");
  wxString yLabel, xLabel;
  if (atom) {
    RadialDist::Options opt;
    opt.bohr = bohr;
    opt.radial = quantity == 0;
    opt.rMax = bohr ? 6.0 / BOHR_ANG : 6.0;
    opt.points = GRID_POINTS;
    opt.lebedev = ANGULAR_POINTS;
    //  Points even along the axis as drawn.
    const int xsel = p_xaxis->GetSelection();
    opt.spacing = xsel == 1 ? RadialDist::Options::SQRT
                : xsel == 2 ? RadialDist::Options::LOG : RadialDist::Options::EVEN;
    const int a = std::max(0, p_centre->GetSelection());
    const double c[3] = { p_eval->coordsAng[3*a], p_eval->coordsAng[3*a+1],
                          p_eval->coordsAng[3*a+2] };
    //  On a cluster the average is slow: fewer directions there (#629).
    if (p_eval->symbols.size() * std::max<size_t>(1, specs.size()) > 1500)
      opt.lebedev = 110;
    const std::vector<double> centre(c, c + 3);
    markCentre = centre;
    work = [ev, centre, opt, specs](AverageJob& job) {
      job.axis = RadialDist::grid(opt);
      return specs.empty() || RadialDist::compute(*ev, centre.data(), opt, specs, job.curves,
          [&job](double f) { job.fraction = f; return !job.cancel.load(); });
    };
    xLabel = "r (" + length + ")";
    yLabel = diff ? (quantity == 0 ? U("r²Δρ (") + length + U("⁻¹)")
                                   : U("Δρ, averaged over directions (") + perVol + ")")
         : quantity == 0 ? U("r²ψ², radial distribution (") + length + U("⁻¹)")
                           : U("ψ², averaged over directions (") + perVol + ")";
  } else {
    const int a = std::max(0, p_atomA->GetSelection()), b = std::max(0, p_atomB->GetSelection());
    if (a == b) {
      p_plot->clearCurves();
      p_plot->clearVLines();
      clearMarker();
      setText("Choose two different atoms.");
      return;
    }
    LineProfile::Line line = LineProfile::throughAtoms(*p_eval, a, b, p_margin->GetValue(),
        p_shift->GetValue(),
        p_shiftDir->GetSelection() == 0);
    line.radius = p_cylinder->GetValue();
    markLine = line;
    const LineProfile::Quantity q = quantity == 3 ? LineProfile::PLANE
        : quantity == 2 ? LineProfile::PSI
        : quantity == 1 ? LineProfile::PSI2 : LineProfile::DENSITY;
    work = [ev, line, bohr, q, specs](AverageJob& job) {
      LineProfile::Result r;
      if (!specs.empty() && !LineProfile::compute(*ev, line, 801, bohr, q, specs, r,
            [&job](double f) { job.fraction = f; return !job.cancel.load(); }))
        return false;
      job.curves = r.curves;
      job.axis = r.s;
      job.marks = r.marks;
      return true;
    };
    xLabel = "position along the line (" + length + ")";
    const wxString within = line.radius > 0
        ? wxString::Format(U(" within %.2f Å"), line.radius) : wxString();
    yLabel = quantity == 3 ? (diff ? U("Δρ") : U("electrons")) + U(" per ") + length +
                             U(", plane integral") + within
           : quantity == 2 ? U("ψ (") + length + U("⁻³/²)")
           : quantity == 1 ? U("ψ² (") + perVol + ")"
           : diff ? U("density difference Δρ (") + perVol + ")"
                           : U("density ρ (") + perVol + ")";
  }

  //  The part that reads the curves runs after the worker.
  auto finish = [=](AverageJob& job) {
  const std::vector<RadialDist::Curve>& curves = job.curves;
  const std::vector<double>& axis = job.axis;
  p_marks = job.marks;
  p_axis = axis;
  p_lastAtomMode = atom;
  p_lastLine = markLine;
  std::copy(markCentre.begin(), markCentre.end(), p_lastCentre);
  p_axisToAng = bohr ? BOHR_ANG : 1.0;
  clearMarker();                       // it belonged to the old curves
  p_shown = curves;
  p_sumError = -1.0;
  p_sumPeak = 0.0;
  if (weighted && allOccupied && !diff && (spin == RadialDist::BOTH || !p_eval->unrestricted)) {
    p_sumError = RadialDist::maxSumError(curves);
    for (const RadialDist::Curve& c : curves)
      if (c.spec.total) for (double v : c.p) p_sumPeak = std::max(p_sumPeak, v);
  }

  const int xs = atom ? p_xaxis->GetSelection() : 0;
  const bool yLog = p_yaxis->GetSelection() == 1 && !(!atom && quantity == 2) && !diff;
  const bool ySqrt = p_yaxis->GetSelection() == 2;
  p_plot->clearCurves();
  p_plot->clearVLines();
  p_plot->setXScale(xs == 1 ? XYPlotCanvas::X_SQRT : xs == 2 ? XYPlotCanvas::X_LOG
                                                             : XYPlotCanvas::X_LINEAR);
  p_plot->setYLog(yLog);
  p_plot->setYSqrt(ySqrt);
  p_plot->setXAxisLabel(xs == 1 ? U("√r, labelled in r (") + length + ")"
                      : xs == 2 ? "log r, labelled in r (" + length + ")" : xLabel);
  p_plot->setYAxisLabel(yLabel);
  p_plot->setShowKey(true);
  p_plot->setKeyMaxRows(2);
  p_plot->setZeroLine((!atom && quantity == 2) || diff);
  //  Zero everywhere: a node, not a curve to draw ticks for.
  double biggest = 0;
  for (const RadialDist::Curve& c : curves)
    for (double v : c.p) biggest = std::max(biggest, std::fabs(v));
  const bool allZero = !atom && !curves.empty() && biggest < 1e-9;
  if (allZero)
    p_plot->setMessage(p_shift->GetValue() == 0.0
        ? U("zero on this line — π orbital: shift the line off the axis")
        : U("zero on this line — try another shift or direction"));
  else
    p_plot->setMessage(wxString());
  //  Line: the cut is the highest value 0.35 A or more from every atom.
  double limit = 0.0;
  if (!atom && !yLog && !diff && p_clip->GetValue() && quantity < 2 && !p_marks.empty()) {
    const double away = 0.35 / (bohr ? BOHR_ANG : 1.0);
    double top = 0, all = 0;
    for (const RadialDist::Curve& c : curves)
      for (size_t i = 0; i < c.p.size(); i++) {
        all = std::max(all, c.p[i]);
        bool near = false;
        for (const LineProfile::Mark& m : p_marks)
          if (std::fabs(axis[i] - m.s) < away) near = true;
        if (!near) top = std::max(top, c.p[i]);
      }
    if (top > 0 && all > 3.0 * top) limit = 1.5 * top;   // only a tall nuclear peak
  }
  p_plot->setYLimit(limit);
  for (const LineProfile::Mark& m : p_marks) p_plot->addVLine(m.s, U(m.label.c_str()));
  wxString text;
  if (p_autoActive && !atom && like && showIdx == 1) text += p_autoNote;
  if (xs != 0 && quantity == 0)
    text += U("On this r axis the area under a curve is no longer the electron count.\n");
  if (limit > 0)
    text += U("Peaks at the nuclei are cut off; \"Show all\" shows them.\n");
  if (!atom && quantity == 3 && !curves.empty()) {
    //  The area: the electron count over the shown stretch of the line.
    text += "Electrons between the ends of the line:";
    int listed = 0;
    for (auto it = curves.rbegin(); it != curves.rend() && listed < 6; ++it, ++listed)
      text += wxString::Format(" %s %.3f;", U(it->spec.label.c_str()), it->integral);
    text.RemoveLast();
    text += ".\n";
  }
  int series = 0, colourIndex = 0;
  for (const RadialDist::Curve& c : curves) {
    std::vector<double> plotR(axis), plotP(c.p);
    if (atom) {
      //  Only as far out as the curve is visible.
      double topV = 0;
      for (double v : c.p) topV = std::max(topV, std::fabs(v));
      size_t last = 1;
      const double visible = yLog ? 1e-9 : 0.002;    // a log axis shows the tail
      for (size_t i = 0; i < c.p.size(); i++) if (std::fabs(c.p[i]) > visible * topV) last = i;
      last = std::min(c.p.size() - 1, last + last / 8 + 2);
      plotR.resize(last + 1);
      plotP.resize(last + 1);
    }
    //  The total is black and heavier; no two others share a colour.
    const bool total = c.spec.total;
    p_plot->addCurve(plotR, plotP, U(c.spec.label.c_str()), series, XYPlotCanvas::LINE);
    const int idx = p_plot->curveCount() - 1;
    wxColour colour;
    if (total) {
      colour = p_plot->palette().text;
      p_plot->setCurveStyle(idx, false, 3);
    } else {
      colour = curveColour(colourIndex);
      p_plot->setCurveStyle(idx, colourIndex >= 12, 2);
      colourIndex++;
    }
    p_plot->setCurveColour(idx, colour);
    if (atom && !c.maxR.empty()) {
      const int m = p_plot->addCurve(c.maxR, c.maxP, wxString(), series, XYPlotCanvas::MARKERS);
      p_plot->setCurveColour(m, colour);
    }
    text += U(c.spec.label.c_str()) + ": ";
    text += atom ? radialText(c, quantity == 0, length) : lineText(c, axis, p_marks, quantity, length);
    text += "\n";
    series++;
  }
  if (p_sumError >= 0)
    text += wxString::Format("contributions sum to the total: max deviation %.1e (total peak %.4g)\n",
                             p_sumError, p_sumPeak);
  p_resultText = text;
  setText(text);
  p_plot->Refresh();
  };
  startJob(atom ? "Averaging around the atom..." : "Computing along the line...", work, finish);
}

//  The worker gets copies and a shared evaluator and never touches the panel;
//  the
//  panel's timer sees `done` and takes the result.
void DensityProfilePanel::startJob(const wxString& message,
    std::function<bool(AverageJob&)> work, std::function<void(AverageJob&)> finish)
{
  cancelAverage();
  std::shared_ptr<AverageJob> job = std::make_shared<AverageJob>();
  job->finish = std::move(finish);
  job->message = message;
  p_job = job;
  setText(message);
  if (!p_timer) {
    p_timer.reset(new wxTimer(this));
    Bind(wxEVT_TIMER, &DensityProfilePanel::onTimer, this);
  }
  p_timer->Start(20);            // most curves are ready at once
  BackgroundWork::start([job, work]() {
    try {
      job->ok = work(*job);
    } catch (...) {
      job->ok = false;
    }
    job->done = true;
  });
}

//  The note's buffer changes only from the event loop's idle turn: build()
//  runs inside wxAUI's Show() of a pane not yet laid out, a result can
//  land inside the progress dialog's Yield, and GTK aborts in its text
//  b-tree when a GtkTextView's buffer changes under its own layout (#1594).
void DensityProfilePanel::setText(const wxString& text)
{
  p_pendingText = text;
  if (p_textPending || !wxTheApp) return;
  p_textPending = true;
  wxWeakRef<DensityProfilePanel> alive(this);   // null once the panel is destroyed
  wxTheApp->CallAfter([alive]() {
    DensityProfilePanel *panel = alive.get();
    if (panel && !panel->p_inProgressUpdate) panel->flushText();
  });
}

void DensityProfilePanel::flushText()
{
  if (!p_textPending) return;
  p_textPending = false;
  p_text->ChangeValue(p_pendingText);
}

void DensityProfilePanel::cancelAverage()
{
  if (p_job) p_job->cancel = true;
  p_job.reset();
  if (p_timer) p_timer->Stop();
  //  Not from inside the dialog's own Update: the timer handler closes it.
  if (!p_inProgressUpdate) p_progress.reset();
}

void DensityProfilePanel::finishAverage(const std::shared_ptr<AverageJob>& job)
{
  if (job != p_job) return;                        // superseded: never drawn
  p_job.reset();
  p_timer->Stop();
  p_progress.reset();
  if (job->ok) {
    job->finish(*job);
  } else if (job->userCancelled) {
    p_plot->clearCurves();
    p_plot->clearVLines();
    setText("Stopped. Fewer curves (Show: Total density only, or "
                     "selected orbitals) make the average quicker.");
  }
}

//  A progress bar with Cancel only once the average is slow enough to notice.
void DensityProfilePanel::onTimer(wxTimerEvent&)
{
  if (!p_job || p_inProgressUpdate) return;
  if (p_job->done) {
    const std::shared_ptr<AverageJob> ready = p_job;
    if (ready->userCancelled) ready->ok = false;
    finishAverage(ready);
    return;
  }
  if (p_job->userCancelled) return;                // the worker is stopping
  if (p_job->clock.Time() > 200 && p_timer->GetInterval() < 100) p_timer->Start(100);
  const double fraction = p_job->fraction;
  //  Making and updating the dialog both yield; the panel may go meanwhile.
  wxWeakRef<wxWindow> self(this);
  p_inProgressUpdate = true;
  if (!p_progress && p_job->clock.Time() > 500 && fraction < 0.7)
    p_progress.reset(new wxProgressDialog("Density Profile",
        p_job->message, 100, this,
        wxPD_CAN_ABORT | wxPD_AUTO_HIDE | wxPD_REMAINING_TIME));
  const bool go = !p_progress || p_progress->Update((int)(100*fraction));
  if (!self) return;
  p_inProgressUpdate = false;
  flushText();                                     // held back by the Yield
  if (!go && p_job) {
    p_job->userCancelled = true;
    p_job->cancel = true;
  }
}

//  For the script hooks.  A nested event loop would run the next scene
//  command, so the timer that drives the progress dialog is called here;
//  cancelAfterMs presses the dialog's Cancel button as a user would.
void DensityProfilePanel::waitForCompute(long cancelAfterMs)
{
  wxStopWatch clock, tick;
  while (p_job) {
    wxMilliSleep(5);
    if (wxTheApp) wxTheApp->ProcessPendingEvents();
    if (p_job && p_timer && p_timer->IsRunning() && (p_job->done || tick.Time() >= 100)) {
      tick.Start();
      wxTimerEvent e(*p_timer);
      onTimer(e);
      if (p_progress) p_progressShown = true;
    }
    if (cancelAfterMs >= 0 && clock.Time() > cancelAfterMs && p_progress) {
      cancelAfterMs = -1;
      if (wxWindow *b = p_progress->FindWindow(wxID_CANCEL)) {
        wxCommandEvent press(wxEVT_BUTTON, wxID_CANCEL);
        press.SetEventObject(b);
        b->GetEventHandler()->ProcessEvent(press);
      }
    }
  }
}

//  A molecule with many occupied orbitals: all of them in one plot is
//  unreadable, so show the total and the few that contribute most along the
//  line.  The ranking runs on the worker, then recompute() draws the result.
void DensityProfilePanel::startRanking(bool bohr)
{
  const int a = std::max(0, p_atomA->GetSelection()), b = std::max(0, p_atomB->GetSelection());
  const RadialDist::Spin spin = !p_eval->unrestricted ? RadialDist::ALPHA
      : p_spin->GetSelection() == 0 ? RadialDist::ALPHA
      : p_spin->GetSelection() == 1 ? RadialDist::BETA : RadialDist::BOTH;
  const std::vector<RadialDist::Spec> specs = RadialDist::orbitalSpecs(
      *p_eval, p_occupied, spin, true, false, tags(), tagsUnique());
  const LineProfile::Line line = LineProfile::throughAtoms(*p_eval, a, b, p_margin->GetValue(),
      p_shift->GetValue(), p_shiftDir->GetSelection() == 0);
  std::shared_ptr<DensityPlane::Evaluator> ev = p_eval;
  const bool skip = a == b;
  auto work = [ev, line, bohr, specs, skip](AverageJob& job) {
    if (skip) return true;
    LineProfile::Result r;
    if (!LineProfile::compute(*ev, line, 201, bohr, LineProfile::DENSITY, specs, r,
          [&job](double f) { job.fraction = f; return !job.cancel.load(); }))
      return false;
    job.curves = r.curves;
    job.axis = r.s;
    return true;
  };
  auto finish = [this, skip](AverageJob& job) {
    if (!skip) {
      std::vector<std::pair<double, int> > rank;   // integral along the line, MO
      for (size_t k = 0; k < job.curves.size() && k < p_occupied.size(); k++) {
        double sum = 0;
        for (size_t i = 1; i < job.axis.size() && i < job.curves[k].p.size(); i++)
          sum += 0.5 * (job.curves[k].p[i] + job.curves[k].p[i-1]) * (job.axis[i] - job.axis[i-1]);
        rank.push_back(std::make_pair(sum, p_occupied[k]));
      }
      std::sort(rank.begin(), rank.end(), std::greater<std::pair<double, int> >());
      for (unsigned i = 0; i < p_list->GetCount(); i++) p_list->Check(i, false);
      const size_t keep = std::min<size_t>(AUTO_ORBITALS, rank.size());
      for (size_t i = 0; i < keep; i++) p_list->Check((unsigned)rank[i].second - 1, true);
      selectShow("totalselected");
      p_autoNote = wxString::Format(
          "Total and the %d largest contributions along the line (of %d occupied); "
          "\"All occupied orbitals\" shows every one.\n", (int)keep, (int)p_occupied.size());
    }
    p_ranked = true;
    recompute();
  };
  startJob("Computing along the line...", work, finish);
}

void DensityProfilePanel::onControl(wxCommandEvent& event)
{
  if (!p_ok) return;
  const wxWindow *w = dynamic_cast<wxWindow*>(event.GetEventObject());
  const wxWindowID id = w ? w->GetId() : 0;
  if (id == ID_MODE || id == ID_SHOW || id == ID_LIST) p_autoActive = false;
  if (id == ID_MODE) {
    p_quantity->SetSelection(0);
    fillQuantities(true);
    syncControls();
  } else if (id == ID_QUANTITY) {
    fillQuantities();
    ensureSelection();
    syncControls();
  } else if (id == ID_SHOW) {
    ensureSelection();
  } else if (id == ID_XAXIS || id == ID_YAXIS) {
    syncControls();
  }
  recompute();
}

bool DensityProfilePanel::setMode(bool atomMode)
{
  if (!p_ok) return false;
  if (atomMode) p_autoActive = false;
  p_mode->SetSelection(atomMode ? 1 : 0);
  p_quantity->SetSelection(0);
  fillQuantities(true);
  syncControls();
  recompute();
  return true;
}

bool DensityProfilePanel::setAtoms(int a, int b)
{
  const int n = (int)p_eval->symbols.size();
  if (!p_ok || a < 1 || b < 1 || a > n || b > n || a == b) return false;
  p_atomA->SetSelection(a - 1);
  p_atomB->SetSelection(b - 1);
  recompute();
  return true;
}

bool DensityProfilePanel::pickAtoms(const std::vector<int>& atoms)
{
  ensureInitialized();
  return applyPick(atoms);
}

//  Without ensureInitialized(): build() calls it through applySelection().
bool DensityProfilePanel::applyPick(const std::vector<int>& atoms)
{
  if (!p_ok || (atoms.size() != 1 && atoms.size() != 2)) return false;
  const int n = (int)p_eval->symbols.size();
  for (size_t i = 0; i < atoms.size(); i++)
    if (atoms[i] < 1 || atoms[i] > n) return false;
  if (atoms.size() == 2 && atoms[0] == atoms[1]) return false;
  //  Two atoms make the line.  One atom opens the average around it, but
  //  only where that is quick: on a cluster it takes minutes on the GUI
  //  thread (#629), so there the atom is the line's first one instead and
  //  the average stays a choice in the mode list.
  const bool atomMode = p_mode->GetSelection() == 1;
  const bool cheapAverage =
      p_eval->symbols.size() * std::max<size_t>(1, p_occupied.size()) <= 1500;
  bool changed = false;
  if (atoms.size() == 2) {
    changed = p_atomA->GetSelection() != atoms[0] - 1 ||
              p_atomB->GetSelection() != atoms[1] - 1;
    p_atomA->SetSelection(atoms[0] - 1);
    p_atomB->SetSelection(atoms[1] - 1);
    if (atomMode) return setMode(false);
  } else if (atomMode || cheapAverage) {
    changed = p_centre->GetSelection() != atoms[0] - 1;
    p_centre->SetSelection(atoms[0] - 1);
    if (!atomMode) return setMode(true);
  } else {
    changed = p_atomA->GetSelection() != atoms[0] - 1;
    //  The line's other end is the picked atom: swap, not a zero line.
    if (p_atomB->GetSelection() == atoms[0] - 1)
      p_atomB->SetSelection(p_atomA->GetSelection());
    p_atomA->SetSelection(atoms[0] - 1);
  }
  if (changed) recompute();
  return true;
}

void DensityProfilePanel::eventMCB(const ecce::Event& event)
{
  if (event.getName() != "SelectionChanged" || !IsShown()) return;
  applySelection();
}

//  The viewer's selection, also one made before the panel opened.
void DensityProfilePanel::applySelection()
{
  if (!p_ok || !p_vizfw) return;
  SGFragment *frag = getFW().getSceneGraph().getFragment();
  if (!frag) return;
  std::vector<int> picked;
  for (size_t i = 0; i < frag->m_atomHighLight.size(); i++) {
    const int a = frag->m_atomHighLight[i];
    if (a >= 0 && a < (int)p_eval->symbols.size() &&
        frag->atomRef(a)->atomicSymbol() != "Nub")
      picked.push_back(a + 1);
  }
  if (picked.size() == 1 || picked.size() == 2) applyPick(picked);
}

bool DensityProfilePanel::setMargin(double angstrom)
{
  if (!p_ok || angstrom < 0 || angstrom > 8) return false;
  p_margin->SetValue(angstrom);
  recompute();
  return true;
}

bool DensityProfilePanel::setCentre(int atom)
{
  if (!p_ok || atom < 1 || atom > (int)p_centre->GetCount()) return false;
  p_centre->SetSelection(atom - 1);
  recompute();
  return true;
}

bool DensityProfilePanel::setQuantity(const std::string& name)
{
  if (!p_ok) return false;
  const bool atom = p_mode->GetSelection() == 1;
  static const char *lineNames[] = { "density", "psi2", "psi", "plane" };
  static const char *atomNames[] = { "radial", "avg" };
  const int n = atom ? 2 : 4;
  for (int i = 0; i < n; i++) {
    if (name == (atom ? atomNames[i] : lineNames[i])) {
      p_quantity->SetSelection(i);
      fillQuantities();
      ensureSelection();
      syncControls();
      recompute();
      return true;
    }
  }
  return false;
}

bool DensityProfilePanel::setShow(const std::string& name)
{
  if (!p_ok) return false;
  int i = -1;
  if (densityLike()) {
    i = name == "all" ? 0 : name == "totalselected" ? 1 : name == "selected" ? 2
        : name == "total" ? 3 : -1;
  } else {
    i = name == "selected" ? 0 : name == "all" ? 1 : -1;
  }
  if (i < 0) return false;
  p_autoActive = false;
  p_show->SetSelection(i);
  ensureSelection();
  recompute();
  return true;
}

bool DensityProfilePanel::setOrbitals(const std::vector<int>& mos)
{
  if (!p_ok) return false;
  for (int m : mos) if (m < 1 || m > (int)p_list->GetCount()) return false;
  p_autoActive = false;
  for (unsigned i = 0; i < p_list->GetCount(); i++) p_list->Check(i, false);
  for (int m : mos) p_list->Check((unsigned)m - 1, true);
  recompute();
  return true;
}

bool DensityProfilePanel::setSpin(const std::string& name)
{
  if (!p_ok || !p_eval->unrestricted) return false;
  const int i = name == "alpha" ? 0 : name == "beta" ? 1 : name == "both" ? 2 : -1;
  if (i < 0) return false;
  p_spin->SetSelection(i);
  recompute();
  return true;
}

bool DensityProfilePanel::setBohr(bool bohr)
{
  if (!p_ok) return false;
  p_unit->SetSelection(bohr ? 1 : 0);
  recompute();
  return true;
}

bool DensityProfilePanel::setCombine(bool on)
{
  if (!p_ok) return false;
  p_combine->SetValue(on);
  recompute();
  return true;
}

bool DensityProfilePanel::setClip(bool on)
{
  if (!p_ok) return false;
  p_clip->SetValue(on);
  recompute();
  return true;
}

bool DensityProfilePanel::setXAxis(const std::string& name)
{
  if (!p_ok || p_mode->GetSelection() != 1) return false;
  const int i = name == "linear" ? 0 : name == "sqrt" ? 1 : name == "log" ? 2 : -1;
  if (i < 0) return false;
  p_xaxis->SetSelection(i);
  syncControls();
  recompute();
  return true;
}

bool DensityProfilePanel::setYAxis(const std::string& name)
{
  if (!p_ok) return false;
  const int i = name == "linear" ? 0 : name == "log" ? 1 : name == "sqrt" ? 2 : -1;
  if (i < 0 || (i == 1 && p_mode->GetSelection() != 1 && p_quantity->GetSelection() == 2)) return false;
  p_yaxis->SetSelection(i);
  recompute();
  return true;
}

bool DensityProfilePanel::setCylinder(double angstrom)
{
  if (!p_ok || angstrom < 0 || angstrom > 10) return false;
  p_cylinder->SetValue(angstrom);
  recompute();
  return true;
}

bool DensityProfilePanel::setShift(double angstrom, bool outOfPlane)
{
  if (!p_ok || p_mode->GetSelection() == 1 || angstrom < -4 || angstrom > 4) return false;
  p_shift->SetValue(angstrom);
  p_shiftDir->SetSelection(outOfPlane ? 0 : 1);
  recompute();
  return true;
}

//  A temporary mark in the 3-D scene, in the same property switch every time.
//  Line: a small ball at that place on the line.  Atom average: a see-through
//  shell of that radius about the atom.
bool DensityProfilePanel::markPoint(int curve, int index)
{
  if (!p_ok || !p_vizfw) return false;
  double x;
  if (!p_plot->pointX(curve, index, &x)) return false;
  const double ang = x * p_axisToAng;
  if (p_lastAtomMode) {
    for (int d = 0; d < 3; d++) p_markAt[d] = p_lastCentre[d];
    p_markRadius = ang;
  } else {
    for (int d = 0; d < 3; d++) p_markAt[d] = p_lastLine.origin[d] + ang * p_lastLine.unit[d];
    p_markRadius = 0;
  }
  p_marked = true;
  SGContainer& sg = getFW().getSceneGraph();
  SoSwitch *sw = sg.getPropertySwitch("DensityProfileMarker");
  sw->removeAllChildren();
  SoSeparator *sep = new SoSeparator;
  SoLightModel *light = new SoLightModel;
  light->model = SoLightModel::BASE_COLOR;
  sep->addChild(light);
  SoMaterial *mat = new SoMaterial;
  mat->diffuseColor.setValue(1.0f, 0.5f, 0.0f);
  if (p_markRadius > 0) mat->transparency = 0.8f;
  sep->addChild(mat);
  SoTranslation *at = new SoTranslation;
  at->translation.setValue((float)p_markAt[0], (float)p_markAt[1], (float)p_markAt[2]);
  sep->addChild(at);
  SoSphere *ball = new SoSphere;
  ball->radius = p_markRadius > 0 ? (float)p_markRadius : 0.15f;
  sep->addChild(ball);
  sw->addChild(sep);
  sw->whichChild = SO_SWITCH_ALL;
  getFW().getViewer().refreshRenderArea();
  setText(p_resultText + wxString::Format(
      p_lastAtomMode ? "Marked in the 3-D view: sphere of radius %.3f A about the atom\n"
                     : "Marked in the 3-D view: %.3f A along the line\n", ang));
  return true;
}

void DensityProfilePanel::clearMarker()
{
  if (!p_marked) return;
  p_marked = false;
  if (!p_vizfw) return;
  getFW().getSceneGraph().getPropertySwitch("DensityProfileMarker")->whichChild = SO_SWITCH_NONE;
  getFW().getViewer().refreshRenderArea();
}

//  The canvas lays itself out when painted; a scripted zoom needs a view.
bool DensityProfilePanel::zoom(const std::string& what)
{
  if (!p_ok) return false;
  wxBitmap bmp(800, 500);
  { wxMemoryDC dc(bmp); p_plot->paintOnto(dc, wxSize(800, 500)); }
  if (what == "whole") p_plot->showWholePlot();
  else if (what == "fit") p_plot->fitAll();
  else if (what == "in") p_plot->zoomBy(0.5);
  else if (what == "out") p_plot->zoomBy(2.0);
  else return false;
  p_plot->Refresh();
  return true;
}

//  The visible controls and their rectangles at a panel width, for the layout test.
std::string DensityProfilePanel::layoutReport(int width)
{
  if (!p_ok) return "layout none\n";
  ensureInitialized();
  GetSizer()->SetDimension(0, 0, width, 760);
  const std::pair<const char*, wxWindow*> items[] = {
    {"mode", p_mode}, {"from", p_atomA}, {"to", p_atomB}, {"centre", p_centre},
    {"options", p_moreButton}, {"quantity", p_quantity}, {"cylinder", p_cylinder},
    {"show", p_show}, {"spin", p_spin}, {"xaxis", p_xaxis}, {"yaxis", p_yaxis},
    {"showall", p_whole}, {"margin", p_margin}, {"shift", p_shift},
    {"list", p_list}, {"plot", p_plot}};
  std::string out = "layout width " + std::to_string(width) + "\n", rows;
  bool clipped = false;
  for (const auto& it : items) {
    wxWindow *w = it.second;
    //  A control inside the folded panel is visible only while the panel is.
    const bool inMore = w->GetParent() == p_more;
    if (!w->IsShown() || (inMore && !p_more->IsShown())) continue;
    wxRect r = w->GetRect();
    if (inMore) r.Offset(p_more->GetPosition());
    const bool bad = r.x < 0 || r.GetRight() >= width;
    clipped = clipped || bad;
    char buf[160];
    snprintf(buf, sizeof buf, "ctl %s x=%d y=%d w=%d h=%d %s\n", it.first, r.x, r.y,
             r.width, r.height, bad ? "clipped" : "ok");
    out += buf;
    rows += std::string(rows.empty() ? "" : ",") + it.first;
  }
  out += "visible " + rows + "\n";
  out += clipped ? "layout clipped\n" : "layout ok\n";
  Layout();
  return out;
}

bool DensityProfilePanel::setMoreOpen(bool open)
{
  if (!p_ok) return false;
  p_moreOpen = open;
  syncControls();
  remember();
  return true;
}

void DensityProfilePanel::followMo(int mo, bool beta)
{
  if (!p_ok || !IsShown() || mo < 1 || mo > (int)p_list->GetCount()) return;
  p_autoActive = false;
  if (p_eval->unrestricted) p_spin->SetSelection(beta ? 1 : 0);
  for (unsigned i = 0; i < p_list->GetCount(); i++) p_list->Check(i, (int)i + 1 == mo);
  selectShow("selected");
  ensureSelection();
  if (IsShown()) recompute();
}

bool DensityProfilePanel::exportCsv(const wxString& path)
{
  if (!p_ok || p_shown.empty()) return false;
  FILE *f = fopen((const char*)path.utf8_str(), "w");
  if (!f) return false;
  const bool bohr = p_unit->GetSelection() == 1;
  std::string text;
  if (p_mode->GetSelection() == 1) {
    text = RadialDist::csv(p_axis, p_shown, bohr);
  } else {
    LineProfile::Result r;
    r.s = p_axis;
    r.curves = p_shown;
    r.marks = p_marks;
    text = LineProfile::csv(r, bohr);
  }
  fputs(text.c_str(), f);
  return fclose(f) == 0;
}

bool DensityProfilePanel::savePng(const wxString& path, int width, int height)
{
  if (!p_ok || !p_plot) return false;
  static bool handlers = false;
  if (!handlers) { wxInitAllImageHandlers(); handlers = true; }
  wxBitmap bmp(width, height);
  {
    wxMemoryDC dc(bmp);
    p_plot->paintOnto(dc, wxSize(width, height));
  }
  return bmp.SaveFile(path, wxBITMAP_TYPE_PNG);
}

std::string DensityProfilePanel::state() const
{
  if (!p_ok) return "ok 0\n";
  std::string s = "ok 1\n";
  char buf[400];
  snprintf(buf, sizeof buf, "marker %d %.4f %.4f %.4f %.4f\n", p_marked ? 1 : 0, p_markAt[0],
           p_markAt[1], p_markAt[2], p_markRadius);
  s += buf;
  snprintf(buf, sizeof buf, "progress %d\nstopped %d\n", p_progressShown ? 1 : 0,
           (p_textPending ? p_pendingText : p_text->GetValue()).StartsWith("Stopped.") ? 1 : 0);
  s += buf;
  s += "difference " + std::to_string(p_fragments.size()) + "\n";
  snprintf(buf, sizeof buf, "mode %s\nquantity %d\nshow %d\nunit %s\ncurves %d\nmarks %d\nsumerror %.3e\n",
           p_mode->GetSelection() ? "atom" : "line", p_quantity->GetSelection(),
           p_show->GetSelection(), p_unit->GetSelection() ? "bohr" : "A",
           (int)p_shown.size(), (int)p_marks.size(), p_sumError);
  s += buf;
  //  What the controls show: axes, shift, folded controls, view, ticked orbitals.
  {
    std::string ticked;
    for (unsigned i = 0; i < p_list->GetCount(); i++)
      if (p_list->IsChecked(i)) ticked += (ticked.empty() ? "" : ",") + std::to_string(i + 1);
    wxBitmap bmp(800, 500);
    { wxMemoryDC dc(bmp); p_plot->paintOnto(dc, wxSize(800, 500)); }
    double x0, x1, y0, y1;
    p_plot->viewRange(&x0, &x1, &y0, &y1);
    snprintf(buf, sizeof buf,
             "xaxis %s\nyaxis %s%s\nshift %.3f %s\nmore %d\nticked %s\nview %.6g %.6g %.6g %.6g\n"
             "message %d\nkeyrows %d\nplotheight %d\nline %d %d\ncentre %d\nauto %d\n",
             p_xaxis->GetSelection() == 1 ? "sqrt" : p_xaxis->GetSelection() == 2 ? "log" : "linear",
             p_yaxis->GetSelection() == 1 ? "log" : p_yaxis->GetSelection() == 2 ? "sqrt" : "linear", "",
             p_shift->GetValue(), p_shiftDir->GetSelection() == 0 ? "out" : "in",
             p_moreOpen ? 1 : 0, ticked.empty() ? "none" : ticked.c_str(), x0, x1, y0, y1,
             p_plot->message().empty() ? 0 : 1, p_plot->keyRowsDrawn(), p_plot->plotHeight(),
             p_atomA->GetSelection() + 1, p_atomB->GetSelection() + 1,
             p_centre->GetSelection() + 1, p_autoActive ? 1 : 0);
    s += buf;
    s += "yticks";
    for (double v : p_plot->yTickValues()) { snprintf(buf, sizeof buf, " %.6g", v); s += buf; }
    s += "\n";
    snprintf(buf, sizeof buf, "cylinder %.3f %d\n", p_cylinder->GetValue(),
             p_cylinder->IsShown() ? 1 : 0);
    s += buf;

    //  What the lists say for the atom; the test compares it with the
    //  viewer's own numbering.
    s += "centrelabel " + std::string(p_centre->GetStringSelection().utf8_str()) + "\n";
    s += "atomalabel " + std::string(p_atomA->GetStringSelection().utf8_str()) + "\n";
    for (int c = 0; c < p_plot->curveCount(); c++)
      if (!p_plot->curveName(c).empty()) {
        const wxColour col = p_plot->curveColourOf(c);
        snprintf(buf, sizeof buf, "colour '%s' %02x%02x%02x\n", (const char*)p_plot->curveName(c).utf8_str(),
                 col.Red(), col.Green(), col.Blue());
        s += buf;
      }
  }
  for (const LineProfile::Mark& m : p_marks) {
    snprintf(buf, sizeof buf, "mark %s %.4f\n", m.label.c_str(), m.s);
    s += buf;
  }
  for (const RadialDist::Curve& c : p_shown) {
    snprintf(buf, sizeof buf, "curve '%s' integral %.6f maxima %d", c.spec.label.c_str(),
             c.integral, (int)c.maxR.size());
    s += buf;
    for (double r : c.maxR) { snprintf(buf, sizeof buf, " %.4f", r); s += buf; }
    s += "\n";
  }
  return s;
}

void DensityProfilePanel::orbitalPointChanged()
{
  if (!p_ok || !p_eval || !p_list) return;
  p_eval.reset(new DensityPlane::Evaluator);
  p_ok = p_eval->build(getCalculation());
  if (!p_ok) return;
  { std::string ignored;
    if (!DensityFragments::attach(*p_eval, p_fragments, ignored)) p_fragments.clear(); }
  p_shell = RadialDist::shellLabels(getCalculation(), *p_eval, false);
  p_sym.clear();
  PropVecString *pv = (PropVecString*) getCalculation()->getProperty("ORBSYM");
  if (pv != 0 && pv->values().size() == (size_t)p_eval->orbitals(false) && p_shell.empty())
    p_sym = pv->values();
  p_occupied.clear();
  p_spin->Show(p_eval->unrestricted);
  fillOrbitals();
  chooseDefaults();
  fillQuantities();
  syncControls();
  recompute();
  applySelection();
  Layout();
}
