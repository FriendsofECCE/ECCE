#include <algorithm>
#include <cstdio>
#include <fstream>
#include <cmath>
#include <memory>
#include <numeric>
#include <locale>
#include <sstream>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choicdlg.h>
#include <wx/choice.h>
#include <wx/textctrl.h>
#include <wx/filename.h>
#include <wx/grid.h>
#include <wx/radiobut.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/scrolwin.h>
#include <wx/wrapsizer.h>
#include <wx/stattext.h>
#include <wx/event.h>
#include <wx/dcmemory.h>
#include <wx/image.h>
#include <wx/utils.h>

#include "tdat/ResultsFromCalc.H"
#include "wxgui/GridSelection.H"
#include "wxgui/ExportFileDialog.H"
#include "tdat/PropVector.H"
#include "tdat/PropTSVecTable.H"
#include "tdat/TProperty.H"
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "OpenCalculationDialog.H"
#include "dsm/IPropCalculation.H"
#include "viz/GTStepCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "util/DihedralOrder.H"
#include "util/EventDispatcher.H"
#include "util/Event.H"
#include "XYPlotCanvas.H"
#include "PointCalc.H"
#include "wxgui/EnergyUnitPref.H"
#include "wxgui/PlaybackControl.H"
#include "util/EcceURL.H"
#include "util/RateRun.H"
#include "dsm/EDSIFactory.H"
#include "dsm/Resource.H"
#include "dsm/ICalculation.H"
#include "dsm/DeckWriter.H"
#include "tdat/Counterpoise.H"
#include "dsm/TaskJob.H"
#include "util/SFile.H"
#include "util/TempStorage.H"
#include "util/JMSPublisher.H"
#include "util/JMSMessage.H"

#include "PlaybackExtras.H"
#include "wxgui/ewxConfig.H"
#include "wxgui/OptionsFold.H"
#include "PlaybackLoop.H"
#include "PointNote.H"
#include "ScanPanel.H"
#include "PropertyPanelFactory.H"
#include "wxgui/ewxBitmap.H"

namespace {
const wxWindowID ID_UNIT = wxNewId();
const wxWindowID ID_EXPORT = wxNewId();
const wxWindowID ID_NEWCALC = wxNewId();
const wxWindowID ID_VIEW = wxNewId();
const wxWindowID ID_PLAYBACK = wxNewId();
const wxWindowID ID_MORSE = wxNewId();
const wxWindowID ID_WINDOW = wxNewId();
const wxWindowID ID_COMPARE = wxNewId();
const wxWindowID ID_ZERO = wxNewId();
const wxWindowID ID_XAXIS = wxNewId();
const wxWindowID ID_JOIN = wxNewId();
const wxWindowID ID_SMALL = wxNewId();
const wxWindowID ID_CLEAR = wxNewId();
const wxWindowID ID_CP = wxNewId();
static const char *INIFILE = "wxbuilder.ini";

// A value of the table in the shown unit.
wxString shownEnergy(double hartree, EnergyUnitChoice::Unit u)
{
  return wxString::Format("%.*f", EnergyUnitChoice::decimals(u),
                          EnergyUnitChoice::fromHartree(hartree, u));
}
}

std::string scanCsv(const std::vector<double>& coord,
                    const std::vector<double>& hartree,
                    const std::string& coordUnit, EnergyUnitChoice::Unit unit,
                    const std::string& calculation)
{
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out.precision(10);
  out << "# ECCE relaxed scan\n";
  out << "# calculation: " << calculation << "\n";
  out << "# coordinate unit: " << coordUnit << "\n";
  out << "# relative energy is to the lowest scan point\n";
  out << "point,coordinate_" << coordUnit << ",energy_hartree,relative_energy_"
      << EnergyUnitChoice::name(unit) << "\n";
  const size_t n = std::min(coord.size(), hartree.size());
  const double lo = n ? *std::min_element(hartree.begin(), hartree.begin() + n) : 0;
  for (size_t i = 0; i < n; i++)
    out << i + 1 << "," << coord[i] << "," << hartree[i] << ","
        << EnergyUnitChoice::fromHartree(hartree[i] - lo, unit) << "\n";
  return out.str();
}

IMPLEMENT_DYNAMIC_CLASS(ScanPanel, VizPropertyPanel)

BEGIN_EVENT_TABLE(ScanPanel, VizPropertyPanel)
  EVT_COMMAND(ID_PLAYBACK, wxEVT_PLAYBACK_TICK_EVENT, ScanPanel::OnPlayback)
  EVT_COMMAND(ID_PLAYBACK, wxEVT_PLAYBACK_LOOP_EVENT, ScanPanel::OnPlayback)
END_EVENT_TABLE()

ScanPanel::ScanPanel()
  : VizPropertyPanel(), p_selected(-1), p_unit(NULL), p_plot(NULL), p_grid(NULL), p_graph(NULL), p_table(NULL),
    p_status(NULL), p_playback(NULL), p_extras(NULL), p_delay(500), p_syncing(false),
    p_morse(NULL), p_window(NULL), p_windowUnit(NULL), p_morseText(NULL)
{
}

ScanPanel::ScanPanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
  : VizPropertyPanel(), p_selected(-1), p_unit(NULL), p_plot(NULL), p_grid(NULL), p_graph(NULL), p_table(NULL),
    p_status(NULL), p_playback(NULL), p_extras(NULL), p_delay(500), p_syncing(false),
    p_morse(NULL), p_window(NULL), p_windowUnit(NULL), p_morseText(NULL)
{
  Create(calculation, parent, id, pos, size, style, name);
}

// An Energy run steps the coordinate and relaxes nothing; every other run
// type relaxes.  One panel class, two names, so the title says which it is.
bool ScanPanel::isRelevant(IPropCalculation *propCalc) const
{
  ICalculation *calc = dynamic_cast<ICalculation*>(propCalc);
  if (!calc || !getDescription()) return false;
  const bool rigid = calc->runtype().name() == "Energy";
  return rigid == (getDescription()->name == "Rigid Scan");
}


ScanPanel::~ScanPanel()
{
  p_cpTimer.Stop();
  delete p_extras;
}

bool ScanPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
{
  if (!VizPropertyPanel::Create(calculation, parent, id, pos, size, style, name)) {
    wxFAIL_MSG( wxT("ScanPanel creation failed") );
    return false;
  }
  SetSizer(new wxBoxSizer(wxVERTICAL));

  //  In view: Show, New calculation and the plot; the rest is folded (#1232).
  wxWrapSizer *bar = new wxWrapSizer(wxHORIZONTAL);   // wraps in a narrow dock
  //  Two buttons in the row, no framed box: GTK's framed radio box was
  //  taller than the button beside it and covered the list in a low column.
  wxBoxSizer *show = new wxBoxSizer(wxHORIZONTAL);
  show->Add(new wxStaticText(this, wxID_ANY, "Show:"), 0,
            wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  p_graph = new wxRadioButton(this, ID_VIEW, "Graph", wxDefaultPosition,
                              wxDefaultSize, wxRB_GROUP);
  p_table = new wxRadioButton(this, ID_VIEW, "Table");
  show->Add(p_graph, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  show->Add(p_table, 0, wxALIGN_CENTER_VERTICAL);
  bar->Add(show, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 12);
  bar->Add(new wxButton(this, ID_NEWCALC, "New calculation from this point"), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  p_options = new OptionsFold(this, "/ScanPanel/OptionsOpen",
      "Energy unit, zero, Morse fit, comparisons, counterpoise and export");
  bar->Add(p_options->button(), 0, wxALIGN_CENTER_VERTICAL);
  GetSizer()->Add(bar, 0, wxEXPAND | wxALL, 4);

  const int ROW = wxALIGN_CENTER_VERTICAL | wxRIGHT;
  wxWrapSizer *more = new wxWrapSizer(wxHORIZONTAL);
  //  A label stays on the line of its control.
  auto pair = [&](const char *label, wxWindow *control) {
    wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
    wxStaticText *text = new wxStaticText(p_options, wxID_ANY, label);
    text->MoveBeforeInTabOrder(control);
    row->Add(text, 0, ROW, 4);
    row->Add(control, 0, wxALIGN_CENTER_VERTICAL);
    more->Add(row, 0, ROW | wxBOTTOM, 6);
    return row;
  };
  p_unit = new wxChoice(p_options, ID_UNIT);
  EnergyUnitPref::fill(p_unit);
  p_shownUnit = EnergyUnitPref::selected(p_unit);
  EnergyUnitPref::follow(this, [this] { showUnit(); });
  pair("Energy unit:", p_unit);
  p_zero = new wxChoice(p_options, ID_ZERO);
  p_zero->Append("Lowest point");
  p_zero->Append("Largest coordinate");
  p_zero->Append("First point");
  p_zero->SetSelection(0);
  pair("Zero:", p_zero);
  p_xaxis = new wxChoice(p_options, ID_XAXIS);
  p_xaxis->Append("Scanned coordinate");
  p_xaxis->Append("Step");
  p_xaxis->SetSelection(0);
  p_xaxis->SetToolTip(wxString::FromUTF8(
      "Scanned coordinate: a dihedral angle is shown from \u2212180\u00b0 to 180\u00b0, in the order of the angle. "
      "Step: the order in which the points were calculated, in the table and the CSV file too."));
  pair("X axis:", p_xaxis);
  p_join = new wxCheckBox(p_options, ID_JOIN, "Join");
  p_join->SetToolTip("Merge scans with matching first structures and energies, sorted by coordinate");
  more->Add(p_join, 0, ROW | wxBOTTOM, 6);
  p_small = new wxCheckBox(p_options, ID_SMALL, "Small multiples");
  more->Add(p_small, 0, ROW | wxBOTTOM, 6);
  p_morse = new wxCheckBox(p_options, ID_MORSE, "Fit Morse");
  p_morse->SetToolTip(wxString::FromUTF8(
      "Fit V(r) = De(1 - exp(-a(r - re)))\u00b2 to the points of a bond scan "
      "within the window above the lowest point"));
  more->Add(p_morse, 0, ROW | wxBOTTOM, 6);
  p_window = new wxTextCtrl(p_options, ID_WINDOW, "", wxDefaultPosition,
                            wxSize(ewxBitmap::scaled(70), -1), wxTE_PROCESS_ENTER);
  p_window->SetHint("all bound");
  p_window->SetToolTip("Energy above the lowest point; empty: every point "
                       "below the energy at the longest distance");
  wxBoxSizer *window = pair("Window:", p_window);
  p_windowUnit = new wxStaticText(p_options, wxID_ANY, "kJ/mol");
  window->Add(p_windowUnit, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 4);
  more->Add(new wxButton(p_options, ID_COMPARE, "Compare..."), 0, ROW | wxBOTTOM, 6);
  more->Add(new wxButton(p_options, ID_CLEAR, "Clear comparisons"), 0, ROW | wxBOTTOM, 6);
  more->Add(new wxButton(p_options, ID_CP, "Counterpoise single points"), 0,
            ROW | wxBOTTOM, 6);
  more->Add(new wxButton(p_options, ID_EXPORT, "Export..."), 0, ROW | wxBOTTOM, 6);
  p_options->SetSizer(more);
  GetSizer()->Add(p_options, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);

  auto *area = new wxScrolledWindow(this);
  area->SetScrollRate(0, 10);
  p_plotArea = area;
  area->SetMinSize(wxSize(-1, 120));   // what an open Options leaves the plot
  p_plotArea->SetSizer(new wxBoxSizer(wxVERTICAL));
  p_plot = new XYPlotCanvas(p_plotArea);
  p_plots.push_back(p_plot);
  p_plot->SetMinSize(wxSize(300, 180));
  p_plot->setPointHandler([this](int curve, int index) {
    if (curve >= 0 && curve < (int)p_curves.size() &&
        index >= 0 && index < (int)p_curves[curve].ownPoint.size() &&
        p_curves[curve].ownPoint[index] >= 0)
      selectPoint(p_curves[curve].ownPoint[index]);
  });
  p_plotArea->GetSizer()->Add(p_plot, 1, wxEXPAND);
  GetSizer()->Add(p_plotArea, 3, wxEXPAND);

  wxBoxSizer *play = new wxBoxSizer(wxHORIZONTAL);
  p_playback = new PlaybackControl(this, ID_PLAYBACK);
  p_playback->SetDelay(&p_delay);
  p_playback->SetStopIndex(0L);
  if (wxWindow *rec = FindWindow(PlaybackControl::ID_RECORD)) rec->Hide();
  play->Add(p_playback, 0, wxALIGN_CENTER_VERTICAL);
  p_status = new wxStaticText(this, wxID_ANY, "");
  GetSizer()->Add(play, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  p_extras = new PlaybackExtras(this, GetSizer(), &p_delay, p_playback,
                                playbackloop::BACK_AND_FORTH);
  GetSizer()->Add(p_status, 0, wxEXPAND | wxALL, 4);
  p_cpNoteText = new wxStaticText(this, wxID_ANY, "");
  p_cpNoteText->SetForegroundColour(wxColour(170, 0, 0));
  p_cpNoteText->Hide();
  GetSizer()->Add(p_cpNoteText, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
  Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    event.Skip();
    if (!p_cpNote.empty() && GetClientSize().x != p_cpNoteWidth)
      CallAfter([this]() { setCounterpoiseNote(p_cpNote); });
  });
  p_morseText = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                               wxSize(300, ewxBitmap::scaled(130)),
                               wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP);
  p_morseText->Hide();
  GetSizer()->Add(p_morseText, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

  p_grid = new wxGrid(this, wxID_ANY, wxDefaultPosition, wxSize(300, 110));
  readableSelection(p_grid);
  p_grid->CreateGrid(0, 3, wxGrid::wxGridSelectRows);
  p_grid->EnableEditing(false);
  p_grid->SetRowLabelSize(ewxBitmap::scaled(40));
  p_grid->SetColLabelValue(0, "Coordinate");
  p_grid->SetColLabelValue(1, "Energy (Eh)");
  p_grid->SetColLabelValue(2, "Relative");
  GetSizer()->Add(p_grid, 2, wxEXPAND | wxALL, 3);

  p_grid->Bind(wxEVT_GRID_SELECT_CELL, &ScanPanel::OnRow, this);
  Bind(wxEVT_CHOICE, &ScanPanel::OnUnit, this, ID_UNIT);
  Bind(wxEVT_BUTTON, &ScanPanel::OnExport, this, ID_EXPORT);
  Bind(wxEVT_BUTTON, &ScanPanel::OnNewCalc, this, ID_NEWCALC);
  Bind(wxEVT_RADIOBUTTON, &ScanPanel::OnView, this, ID_VIEW);
  Bind(wxEVT_CHECKBOX, &ScanPanel::OnMorse, this, ID_MORSE);
  Bind(wxEVT_TEXT_ENTER, &ScanPanel::OnMorse, this, ID_WINDOW);
  Bind(wxEVT_BUTTON, &ScanPanel::OnCompare, this, ID_COMPARE);

  Bind(wxEVT_CHOICE, &ScanPanel::OnComparisonOptions, this, ID_ZERO);
  Bind(wxEVT_CHOICE, &ScanPanel::OnComparisonOptions, this, ID_XAXIS);
  Bind(wxEVT_CHECKBOX, &ScanPanel::OnComparisonOptions, this, ID_JOIN);
  Bind(wxEVT_CHECKBOX, &ScanPanel::OnComparisonOptions, this, ID_SMALL);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    std::string why;
    setCompared({}, why);
  }, ID_CLEAR);

  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    std::string why;
    const std::string url = counterpoiseSinglePoints(true, why);
    const std::string message = url.empty() ? why : "Created " + url + "\n" +
        (why.empty() ? "Launch requested with the scan machine settings. Check progress in the Organizer." : why);
    wxMessageBox(wxString::FromUTF8(message.c_str()),
        "Counterpoise single points", wxOK | (url.empty() ? wxICON_WARNING : wxICON_INFORMATION), this);
  }, ID_CP);
  p_cpTimer.SetOwner(this);
  Bind(wxEVT_TIMER, [this](wxTimerEvent&) { if (IsShownOnScreen()) refresh(); }, p_cpTimer.GetId());

  bool table = false;
  ewxConfig::getConfig(INIFILE)->Read("ScanPanel/Table", &table, false);
  showView(table);

  fill();
  p_options->start(p_plotArea);
  auto *resource = dynamic_cast<Resource*>(calculation);
  if (p_cp.empty() && resource && !resource->getProp("ecce:scanCounterpoise").empty())
    p_cpTimer.Start(3000);
  return true;
}

void ScanPanel::fill()
{
  if (p_xaxis) p_xaxis->Enable(!p_join->GetValue());
  p_coord.clear();
  p_hartree.clear();
  p_frame.clear();
  IPropCalculation *calc = getCalculation();
  PropVector *c = calc ? dynamic_cast<PropVector*>(ResultsFromCalc::property(calc, "SCANCOORD")) : 0;
  PropVector *e = calc ? dynamic_cast<PropVector*>(ResultsFromCalc::property(calc, "SCANENERGY")) : 0;
  if (!c || !e) return;
  const size_t n = std::min(c->values().size(), e->values().size());
  p_coord.assign(c->values().begin(), c->values().begin() + n);
  p_hartree.assign(e->values().begin(), e->values().begin() + n);
  p_coordUnit = c->units() == "Degree" ? "degree" : "angstrom";

  // One structure per point, or none: a partial set cannot be matched up.
  PropTSVecTable *geom =
      calc ? dynamic_cast<PropTSVecTable*>(ResultsFromCalc::property(calc, "SCANGEOM")) : 0;
  p_frame.assign(n, -1);
  if (geom && geom->tables() == n)
    for (size_t i = 0; i < n; i++) p_frame[i] = (int)i;

  if (p_playback) p_playback->SetStopIndex(n ? (long)n - 1 : 0);
  const EnergyUnitChoice::Unit eu = EnergyUnitPref::selected(p_unit);
  const wxString unit = EnergyUnitChoice::name(eu);
  const double lo = n ? *std::min_element(p_hartree.begin(), p_hartree.end()) : 0;

  const bool bond = p_coordUnit != "degree";
  p_morse->Show(bond);
  p_window->GetContainingSizer()->ShowItems(bond);   // label and unit with it
  p_windowUnit->SetLabel(unit);
  if (!bond) p_morse->SetValue(false);
  p_options->refit();

  readCounterpoise();
  rebuildCurves();
  drawCurves();
  Compared asShown = readScan(getCalculation());
  asShown.arrange(!byStepAxis() && p_coordUnit == "degree", false);
  const double zero = p_cp.empty()
      ? (p_curves.empty() ? lo : referenceEnergy(p_curves[0]))
      : referenceEnergy(asShown);

  // An emptied grid that gets rows again selects row 0 and sends the event of
  // a click there, which would move the selected point to the first one.
  const bool syncing = p_syncing;
  p_syncing = true;
  if (p_grid->GetNumberRows()) p_grid->DeleteRows(0, p_grid->GetNumberRows());
  p_grid->AppendRows((int)n);
  p_syncing = syncing;
  const int columns = p_cp.empty() ? 3 : 5;
  if (p_grid->GetNumberCols() < columns) p_grid->AppendCols(columns - p_grid->GetNumberCols());
  if (p_grid->GetNumberCols() > columns) p_grid->DeleteCols(columns, p_grid->GetNumberCols() - columns);
  p_grid->SetColLabelValue(2, unit);
  if (!p_cp.empty()) {
    p_grid->SetColLabelValue(3, wxString::FromUTF8("ΔE (raw) (") + unit + ")");
    p_grid->SetColLabelValue(4, wxString::FromUTF8("ΔE (CP) (") + unit + ")");
  }
  // The table goes with the axis: by angle, or by step (X axis: Step).
  std::vector<double> shown = p_coord;
  std::vector<size_t> order;
  if (byStepAxis() || p_coordUnit != "degree" || !dihedralOrder(shown, order)) {
    order.resize(n);
    std::iota(order.begin(), order.end(), size_t(0));
  }
  p_rowPoint.assign(order.begin(), order.end());
  for (size_t row = 0; row < n; row++) {
    const size_t i = order[row];
    p_grid->SetRowLabelValue((int)row, wxString::Format("%d", (int)i + 1));
    p_grid->SetCellValue((int)row, 0, wxString::Format("%.4f", shown[row]));
    p_grid->SetCellValue((int)row, 1, wxString::Format("%.6f", p_hartree[i]));
    p_grid->SetCellValue((int)row, 2,
        shownEnergy(p_hartree[i] - zero, eu));
    if (!p_cp.empty()) {
      p_grid->SetCellValue((int)row, 3, shownEnergy(p_cpRaw[i], eu));
      p_grid->SetCellValue((int)row, 4, shownEnergy(p_cp[i], eu));
      if (std::find(p_cpOff.begin(), p_cpOff.end(), (int)i) != p_cpOff.end()) {
        p_grid->SetRowLabelValue((int)row, wxString::Format("%d !", (int)i + 1));
        for (int col : { 3, 4 }) p_grid->SetCellTextColour((int)row, col, wxColour(170, 0, 0));
      }
    }
  }
  p_grid->AutoSizeColumns();
}

// A running job delivers the energies before the structures (those are
// parsed from a separate file at the end), so the panel must refill when
// they arrive, or its points stay without a structure to show.
void ScanPanel::refresh()
{
  if (p_morse && p_morse->GetValue()) runFit();
  fill();
  updatePointNotes(getCalculation(), getOwner());
  if (p_selected >= (int)p_coord.size()) p_selected = -1;
  if (p_selected < 0) return;
  p_syncing = true;
  markPoint(p_selected);
  p_grid->SelectRow(rowOf(p_selected));
  p_grid->GoToCell(rowOf(p_selected), 0);
  p_syncing = false;
  if (p_playback) p_playback->SetCurrentStep((long)p_selected);
  if (hasFocus()) showPoint(p_selected);
}

// One of plot and table at a time, as in the IRC Path panel, so the shown one
// gets the full height; the choice is remembered for the next panel.
void ScanPanel::showView(bool table)
{
  (table ? p_table : p_graph)->SetValue(true);
  p_plotArea->Show(!table);
  p_plot->Show(!table);
  p_grid->Show(table);
  Layout();
}

std::string ScanPanel::viewState() const
{
  char buf[160];
  snprintf(buf, sizeof buf, "table=%d plotShown=%d gridShown=%d plotH=%d gridH=%d",
           p_table->GetValue() ? 1 : 0, p_plot->IsShown(), p_grid->IsShown(),
           p_plot->GetSize().y, p_grid->GetSize().y);
  return buf;
}

std::string ScanPanel::switchPlace() const
{
  const wxRect r = p_graph->GetScreenRect().Union(p_table->GetScreenRect());
  const wxRect p = GetScreenRect();
  char buf[160];
  snprintf(buf, sizeof buf, "switch %d %d %d %d panel %d %d %d %d",
           r.x, r.y, r.width, r.height, p.x, p.y, p.width, p.height);
  return buf;
}

void ScanPanel::OnView(wxCommandEvent&)
{
  setTableView(p_table->GetValue());
}

void ScanPanel::setTableView(bool table)
{
  showView(table);
  ewxConfig *cfg = ewxConfig::getConfig(INIFILE);
  cfg->Write("ScanPanel/Table", table);
  cfg->Flush();   // the Builder may be closed without writing the file
}

int ScanPanel::showPoint(int index)
{
  if (index < 0 || index >= (int)p_frame.size() || p_frame[index] < 0) return -1;
  IPropCalculation *calc = getCalculation();
  if (!calc) return -1;
  p_selected = index;
  SGContainer& sg = getFW().getSceneGraph();
  // A view that already cuts atoms off was zoomed in by the user: keep it.
  const bool wholeInView = !getFW().atomsOutsideView();
  Command *cmd = new GTStepCmd("Scan Step", &sg, calc);
  cmd->getParameter("Index")->setInteger(p_frame[index]);
  cmd->getParameter("PropKey")->setString("SCANGEOM");
  cmd->execute();
  delete cmd;
  // Bonds differ between points, so redo them from the new geometry.
  SGFragment *frag = sg.getFragment();
  frag->deleteAllBonds();
  frag->addCovalentBonds();
  frag->touchNumbers();
  sg.touchChemDisplay();
  // The camera was fitted to the stored (last) point; the first point of a
  // bond scan can be far wider (#832).  Re-fit only when atoms leave a view
  // that showed them all.
  if (wholeInView && getFW().atomsOutsideView()) getFW().center();
  ecce::EventDispatcher::getDispatcher().publish(ecce::Event("StepChange"));
  selectPathPoint(calc, p_frame[index], index, getOwner());
  return p_frame[index];
}

int ScanPanel::selectPoint(int index)
{
  if (index < 0 || index >= (int)p_coord.size()) return -1;
  p_selected = index;
  p_syncing = true;
  markPoint(index);
  p_grid->SelectRow(rowOf(index));
  p_grid->GoToCell(rowOf(index), 0);
  p_syncing = false;
  if (p_playback) p_playback->SetCurrentStep((long)index);
  return showPoint(index);
}

void ScanPanel::OnRow(wxGridEvent& event)
{
  event.Skip();
  const int row = event.GetRow();
  if (!p_syncing && row >= 0 && row < (int)p_rowPoint.size()) selectPoint(p_rowPoint[row]);
}

// With Repeat back and forth, the control's wrap from one end to the other
// is turned into a reversal, so play runs forward and back until stopped.
void ScanPanel::OnPlayback(wxCommandEvent& event)
{
  long at = event.GetExtraLong();
  if (event.GetEventType() == wxEVT_PLAYBACK_LOOP_EVENT && p_extras &&
      p_extras->repeat() == playbackloop::BACK_AND_FORTH && points() > 0) {
    const bool wasForward = event.GetInt() != 0;
    const long n = points();
    const playbackloop::Pos p = playbackloop::next(
        wasForward ? playbackloop::Pos{n - 1, 1} : playbackloop::Pos{0, -1}, n);
    p_playback->SetStepSize(p.dir);
    p_playback->SetCurrentStep(p.cur);
    at = p.cur;
  }
  selectPoint((int)at);
}

void ScanPanel::setPlaybackSpeed(const std::string& name)
{
  if (p_extras) p_extras->setSpeed(name);
}

std::string ScanPanel::playbackSpeed() const
{
  return p_extras ? p_extras->speed() : std::string();
}

void ScanPanel::setPlaybackRepeat(playbackloop::Repeat r)
{
  if (p_extras) p_extras->setRepeat(r);
}

playbackloop::Repeat ScanPanel::playbackRepeat() const
{
  return p_extras ? p_extras->repeat() : playbackloop::OFF;
}

std::vector<int> ScanPanel::playOrder(int ticks)
{
  std::vector<int> out;
  const int n = points();
  if (!n) return out;
  for (long i : playbackloop::sequence(n, ticks, playbackRepeat())) {
    selectPoint((int)i);
    out.push_back((int)i);
  }
  return out;
}

int ScanPanel::step(const std::string& which)
{
  const int n = points();
  if (!n) return -1;
  int i = p_selected < 0 ? 0 : p_selected;
  if (which == "first") i = 0;
  else if (which == "last") i = n - 1;
  else if (which == "prev") i = std::max(0, i - 1);
  else if (which == "next") i = std::min(n - 1, i + 1);
  selectPoint(i);
  return p_selected;
}

int ScanPanel::rowOf(int point) const
{
  const auto at = std::find(p_rowPoint.begin(), p_rowPoint.end(), point);
  return at == p_rowPoint.end() ? point : (int)(at - p_rowPoint.begin());
}

void ScanPanel::selectRow(int index)
{
  if (index >= 0 && index < points()) p_grid->GoToCell(rowOf(index), 0);
}

int ScanPanel::propertiesMark() const
{
  return p_plot->referenceIndex();
}

int ScanPanel::markerPoint() const
{
  // The curve may go by the angle, not by the point number.
  const int at = p_plot->selectedIndex();
  if (at < 0 || p_curves.empty() || at >= (int)p_curves[0].ownPoint.size()) return at;
  return p_curves[0].ownPoint[at];
}

int ScanPanel::selectedRow() const
{
  wxArrayInt rows = p_grid->GetSelectedRows();
  return !rows.GetCount() ? -1
       : rows[0] < (int)p_rowPoint.size() ? p_rowPoint[rows[0]] : rows[0];
}

wxString ScanPanel::status() const
{
  return p_status ? p_status->GetLabel() : wxString();
}

void ScanPanel::setStatus(const wxString& text)
{
  if (p_status) p_status->SetLabel(text);
}

// The box shows the selected scan point; unticked, the calculation's own
// last structure comes back.
bool ScanPanel::isPlaying() const
{
  return p_playback && p_playback->IsPlaying();
}


void ScanPanel::pressPlay(bool on)
{
  if (p_playback) p_playback->PressPlay(on);
}


void ScanPanel::receiveFocus()
{
  if (p_selected >= 0) showPoint(p_selected);
}

void ScanPanel::loseFocus()
{
  IPropCalculation *calc = getCalculation();
  // With per-point orbitals the selected point's structure stays with them.
  if (calc && calc->hasPointOrbitals()) return;
  PropTSVecTable *trace =
      calc ? dynamic_cast<PropTSVecTable*>(ResultsFromCalc::property(calc, "GEOMTRACE")) : 0;
  if (!trace || trace->tables() == 0) return;
  SGContainer& sg = getFW().getSceneGraph();
  Command *cmd = new GTStepCmd("Trace Step", &sg, calc);
  cmd->getParameter("Index")->setInteger((int)trace->tables() - 1);
  cmd->execute();
  delete cmd;
  SGFragment *frag = sg.getFragment();
  frag->deleteAllBonds();
  frag->addCovalentBonds();
  frag->touchNumbers();
  sg.touchChemDisplay();
  ecce::EventDispatcher::getDispatcher().publish(ecce::Event("StepChange"));
}

std::string ScanPanel::newCalcFromPoint(int index)
{
  if (index < 0) index = p_selected;
  std::string why;
  std::string url;
  if (index < 0 || index >= (int)p_frame.size() || p_frame[index] < 0)
    why = "Click a point in the plot first; this scan has no structure for it.";
  else
    url = ::newCalcFromPoint(getCalculation(), "SCANGEOM", p_frame[index],
                             index + 1, why);
  if (url.empty() && !why.empty()) {
    setStatus(wxString::FromUTF8(why.c_str()));
    wxMessageBox(wxString::FromUTF8(why.c_str()), "New calculation",
                 wxOK | wxICON_WARNING, this);
  } else if (!url.empty()) {
    setStatus("Created " + wxString::FromUTF8(EcceURL(url).getFilePathTail().c_str()) +
              " from point " + wxString::Format("%d", index + 1) + ". " + nextRunType(url));
  }
  return url;
}

//  The copy keeps the scan's run type, which is seldom the one wanted here.
//  Run types by the names in the Calculation Editor's list.
wxString ScanPanel::nextRunType(const std::string& url)
{
  auto *made = dynamic_cast<ICalculation*>(EDSIFactory::getResource(EcceURL(url)));
  const std::string type = made ? made->runtype().name() : std::string();
  return (type.empty() ? wxString()
                       : "Its run type is " + wxString::FromUTF8(type.c_str()) + ". ") +
         "Before you launch it, choose the run type in the Calculation Editor: "
         "Vibration to see whether this point is a maximum (one imaginary "
         "mode), a Transition State type to refine a maximum, Geometry to "
         "relax to the nearest minimum.";
}

void ScanPanel::OnNewCalc(wxCommandEvent&)
{
  const std::string url = newCalcFromPoint();
  if (url.empty()) return;
  // Silent success left users unsure anything happened; name the result.
  const EcceURL u(url);
  wxMessageBox("Created the calculation " +
               wxString::FromUTF8(u.getFilePathTail().c_str()) + " in " +
               wxString::FromUTF8(u.getParent().getFilePathTail().c_str()) +
               ". It is in the Organizer.\n\n" + nextRunType(url),
               "New calculation", wxOK | wxICON_INFORMATION, this);
}

void ScanPanel::OnUnit(wxCommandEvent&)
{
  EnergyUnitPref::set(EnergyUnitPref::selected(p_unit));
}

// Every change of the shared unit ends here, from this panel or another.
void ScanPanel::showUnit()
{
  EnergyUnitPref::select(p_unit);
  const EnergyUnitChoice::Unit was = p_shownUnit;
  p_shownUnit = EnergyUnitPref::selected(p_unit);
  // The window field is in the shown unit, so its value changes with it.
  double w = 0;
  if (was != p_shownUnit && p_window->GetValue().ToCDouble(&w) && w > 0)
    p_window->ChangeValue(wxString::FromCDouble(
        EnergyUnitChoice::convert(w, was, p_shownUnit),
        EnergyUnitChoice::decimals(p_shownUnit)));
  fill();
}

// The fit is ecce-morse's (#858): the panel draws its curve and shows its
// report, so the numbers equal the command line's.
void ScanPanel::runFit()
{
  p_fitR.clear();
  p_fitE.clear();
  if (!p_morse->GetValue()) {
    p_morseState = "off";
    if (p_morseText->IsShown()) { p_morseText->Hide(); Layout(); }
    return;
  }
  IPropCalculation *calc = getCalculation();
  const std::string folder = calc ? rateLocalPath(calc->getURL().toString()) : "";
  wxString text;
  if (folder.empty()) {
    text = "The Morse fit reads calculations stored on this computer; this one "
           "is on a data server.";
    p_morseState = "error not local";
  } else {
    double w = 0;
    if (!p_window->GetValue().Strip(wxString::both).empty() &&
        (!p_window->GetValue().ToCDouble(&w) || w <= 0)) {
      text = "The window is an energy above the lowest point, a positive number "
             "(empty: every bound point).";
      p_morseState = "error window";
    } else {
      w = EnergyUnitChoice::convert(w, EnergyUnitPref::selected(p_unit),
                                    EnergyUnitChoice::KJ);
      wxBusyCursor busy;
      const MorseResult r = runMorse(folder, w);
      if (r.ok) {
        p_fitR = r.curveR;
        p_fitE = r.curveE;
        text = wxString::FromUTF8(r.report.c_str());
        char buf[400];
        snprintf(buf, sizeof buf, "ok re=%.10g De_eV=%.10g De_kJ=%.10g a=%.10g "
                 "omega=%.10g omegaX=%.10g D0_eV=%.10g D0_kJ=%.10g rms=%.10g "
                 "used=%d total=%d window=%.10g mode=%s", r.re, r.De_eV, r.De_kJ,
                 r.a, r.omega, r.omegaX, r.D0_eV, r.D0_kJ, r.rms, r.used, r.total,
                 r.window, r.windowMode.c_str());
        p_morseState = buf;
      } else {
        text = "No Morse fit: " + wxString::FromUTF8(r.error.c_str());
        p_morseState = "error " + r.error;
      }
    }
  }
  p_morseText->ChangeValue(text);
  if (!p_morseText->IsShown()) { p_morseText->Show(); Layout(); }
}

void ScanPanel::OnMorse(wxCommandEvent&)
{
  runFit();
  fill();
}

std::string ScanPanel::setMorse(bool on, double window)
{
  p_morse->SetValue(on);
  p_window->ChangeValue(window > 0 ? wxString::FromCDouble(window) : wxString());
  runFit();
  fill();
  return p_morseState;
}

wxString ScanPanel::morseText() const
{
  return p_morseText && p_morseText->IsShown() ? p_morseText->GetValue() : wxString();
}

namespace {
struct Candidate { std::string name; std::vector<double> coord, hartree; };

std::vector<Candidate> scansBeside(IPropCalculation *calc, const std::string& unit)
{
  std::vector<Candidate> out;
  if (!calc) return out;
  Resource *folder = EDSIFactory::getResource(calc->getURL().getParent());
  std::vector<Resource*> *kids = folder ? folder->getChildren() : 0;
  if (!kids) return out;
  const std::string own = calc->getURL().toString();
  for (Resource *r : *kids) {
    IPropCalculation *other = dynamic_cast<IPropCalculation*>(r);
    if (!other || other->getURL().toString() == own) continue;
    PropVector *c = dynamic_cast<PropVector*>(ResultsFromCalc::property(other, "SCANCOORD"));
    PropVector *e = dynamic_cast<PropVector*>(ResultsFromCalc::property(other, "SCANENERGY"));
    if (!c || !e || (c->units() == "Degree") != (unit == "degree")) continue;
    const size_t n = std::min(c->values().size(), e->values().size());
    if (n < 2) continue;
    Candidate k;
    k.name = other->getURL().getFilePathTail();
    k.coord.assign(c->values().begin(), c->values().begin() + n);
    k.hartree.assign(e->values().begin(), e->values().begin() + n);
    out.push_back(k);
  }
  std::sort(out.begin(), out.end(),
            [](const Candidate& a, const Candidate& b) { return a.name < b.name; });
  return out;
}
}

std::vector<std::string> ScanPanel::compareCandidates()
{
  std::vector<std::string> names;
  for (const Candidate& k : scansBeside(getCalculation(), p_coordUnit))
    names.push_back(k.name);
  return names;
}

bool ScanPanel::setCompared(const std::vector<std::string>& names, std::string& complaint)
{
  std::vector<Compared> chosen;
  const EcceURL own = getCalculation()->getURL();
  for (const std::string& name : names) {
    EcceURL url(name);
    if (name.find("://") == std::string::npos &&
        !wxFileName(wxString::FromUTF8(name.c_str())).IsAbsolute())
      url = own.getParent().getChild(name);
    IPropCalculation *calc = dynamic_cast<IPropCalculation*>(EDSIFactory::getResource(url));
    Compared c = readScan(calc);
    PropVector *coord = calc ? dynamic_cast<PropVector*>(ResultsFromCalc::property(calc, "SCANCOORD")) : nullptr;
    if (!coord || c.coord.size() < 2 ||
        (coord->units() == "Degree") != (p_coordUnit == "degree")) {
      complaint = "No scan named " + name + " with a compatible coordinate and energies.";
      return false;
    }
    if (EcceURL(c.url) == own) continue;
    if (std::none_of(chosen.begin(), chosen.end(), [&](const Compared& x) { return EcceURL(x.url) == EcceURL(c.url); }))
      chosen.push_back(c);
  }
  p_compared = chosen;
  fill();
  complaint.clear();
  return true;
}

void ScanPanel::OnCompare(wxCommandEvent&)
{
  OpenCalculationDialog dlg(this);
  dlg.SetTitle("Compare scans: add a calculation");
  dlg.setServerChoice(getCalculation()->getURL().getParent().toString());
  if (dlg.ShowModal() != wxID_OK) return;
  std::vector<std::string> picked;
  for (const Compared& c : p_compared) picked.push_back(c.url);
  picked.push_back(dlg.GetPath().ToStdString());
  std::string why;
  if (!setCompared(picked, why))
    wxMessageBox(wxString::FromUTF8(why.c_str()), "Compare scans", wxOK | wxICON_WARNING, this);
}

bool ScanPanel::savePng(const wxString& path, int width, int height)
{
  static bool handlers = false;
  if (!handlers) { wxInitAllImageHandlers(); handlers = true; }
  if (width < 200 || height < 160 * (int)p_plots.size()) return false;
  wxBitmap bmp(width, height, 24);
  {
    wxMemoryDC dc(bmp);
    // Paint each panel separately so clearing one canvas cannot erase another.
    for (size_t i = 0; i < p_plots.size(); ++i) {
      const int top = height * i / p_plots.size();
      const int h = height * (i + 1) / p_plots.size() - top;
      XYPlotCanvas *plot = p_plots[i];
      const PlotPalette was = plot->palette();
      plot->setPalette(PlotPalette::light());
      wxBitmap part(width, h, 24);
      wxMemoryDC panel(part);
      plot->paintOnto(panel, wxSize(width, h));
      dc.Blit(0, top, width, h, &panel, 0, 0);
      plot->setPalette(was);
    }
  }
  return bmp.SaveFile(path, wxBITMAP_TYPE_PNG);
}

bool ScanPanel::exportCsv(const wxString& path, EnergyUnitChoice::Unit unit)
{
  std::string text;
  for (const Compared& c : p_curves) {
    // Retain the single-scan CSV schema; each labelled block is one drawn curve.
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.precision(12);
    out << "# ECCE relaxed scan\n# calculation: " << c.name
        << "\n# sources: " << c.url << "\n# coordinate unit: " << p_coordUnit << "\n# zero: "
        << (c.interaction ? "separated fragments at each geometry" : p_zero->GetStringSelection().ToStdString()) << "\n"
        << "point,coordinate_" << p_coordUnit << ",energy_hartree,"
        << (c.interaction ? "interaction_energy_" : "relative_energy_")
        << EnergyUnitChoice::name(unit);
    if (c.interaction) out << ",scan_energy_hartree,cp_energy_hartree";
    if (!c.source.empty()) out << ",calculation";
    out << "\n";
    const double zero = referenceEnergy(c);
    for (size_t i = 0; i < c.coord.size(); ++i) {
      out << c.step[i] + 1 << ',' << c.coord[i] << ',' << c.hartree[i] << ','
          << EnergyUnitChoice::fromHartree(c.hartree[i] - zero, unit);
      if (c.interaction) {
        const int point = c.ownPoint[i];
        out << ',' << p_hartree[point] << ',' << p_cp[point];
      }
      if (!c.source.empty()) out << ",\"" << c.source[i] << '"';
      out << "\n";
    }
    text += out.str() + "\n";
  }
  FILE *out = fopen(path.utf8_str(), "wb");
  if (out == 0) return false;
  const bool ok = fwrite(text.data(), 1, text.size(), out) == text.size();
  return fclose(out) == 0 && ok;
}

void ScanPanel::OnExport(wxCommandEvent&)
{
  ExportFileDialog dlg(this, "Export scan", exportCalculation(), "scan",
                       "CSV files (*.csv)|*.csv|PNG files (*.png)|*.png");
  if (dlg.ShowModal() != wxID_OK) return;
  const bool ok = dlg.GetFilterIndex() == 1
      ? savePng(dlg.GetPath(), 1000, std::max(560, 260 * (int)p_plots.size()))
      : exportCsv(dlg.GetPath(), EnergyUnitPref::selected(p_unit));
  if (!ok)
    wxMessageBox("The file could not be written.", "Export scan",
                 wxOK | wxICON_ERROR, this);
}

ScanPanel::Compared ScanPanel::readScan(IPropCalculation *calc) const
{
  Compared c;
  if (!calc) return c;
  auto *x = dynamic_cast<PropVector*>(ResultsFromCalc::property(calc, "SCANCOORD"));
  auto *e = dynamic_cast<PropVector*>(ResultsFromCalc::property(calc, "SCANENERGY"));
  if (!x || !e || x->values().size() != e->values().size()) return c;
  for (size_t i = 0; i < x->values().size(); ++i)
    if (!std::isfinite(x->values()[i]) || !std::isfinite(e->values()[i])) return c;
  c.coord = x->values();
  c.hartree = e->values();
  c.url = calc->getURL().toString();
  c.name = calc->getURL().getFilePathTail();
  if (!c.hartree.empty()) c.firstEnergy = c.hartree.front();
  c.step.resize(c.coord.size());
  std::iota(c.step.begin(), c.step.end(), 0);
  c.ownPoint.assign(c.coord.size(), -1);
  if (calc->getURL() == getCalculation()->getURL()) std::iota(c.ownPoint.begin(), c.ownPoint.end(), 0);
  auto *g = dynamic_cast<PropTSVecTable*>(ResultsFromCalc::property(calc, "SCANGEOM"));
  std::unique_ptr<Fragment> frag(calc->fragment());
  if (g && g->tables() > 0 && g->columns() == 3 && frag && g->rows() == frag->numAtoms()) {
    for (int i = 0; i < frag->numAtoms(); ++i)
      c.elements += frag->atomRef(i)->atomicSymbol() + " ";
    // Pair distances allow a translated or rotated copy of the same start.
    for (int i = 0; i < g->rows(); ++i)
      for (int j = 0; j < i; ++j) {
        double d2 = 0;
        for (int k = 0; k < 3; ++k) {
          const double d = g->value(0, i, k) - g->value(0, j, k);
          d2 += d * d;
        }
        c.start.push_back(std::sqrt(d2));
      }
  }
  return c;
}

double ScanPanel::referenceEnergy(const Compared& c) const
{
  if (c.hartree.empty() || c.interaction) return 0;
  if (p_zero->GetSelection() == 1)
    return c.hartree[std::max_element(c.coord.begin(), c.coord.end()) - c.coord.begin()];
  if (p_zero->GetSelection() == 2) return c.firstEnergy;
  return *std::min_element(c.hartree.begin(), c.hartree.end());
}

void ScanPanel::rebuildCurves()
{
  p_curves.clear();
  Compared own = readScan(getCalculation());
  if (!p_cp.empty()) {
    own.hartree = p_cpRaw;
    own.interaction = true;
    own.name += " ΔE (raw)";
  }
  if (!own.coord.empty()) p_curves.push_back(own);
  int merged = 0;
  for (const Compared& c : p_compared) {
    auto match = p_curves.end();
    if (p_join->GetValue() && !c.start.empty())
      match = std::find_if(p_curves.begin(), p_curves.end(), [&](const Compared& a) {
        if (a.interaction != c.interaction || a.elements != c.elements || a.start.size() != c.start.size() ||
            std::fabs(a.coord.front() - c.coord.front()) > 1e-5 ||
            std::fabs(a.firstEnergy - c.firstEnergy) > 1e-6) return false;
        for (size_t i = 0; i < a.start.size(); ++i)
          if (!std::isfinite(a.start[i]) || !std::isfinite(c.start[i]) ||
              std::fabs(a.start[i] - c.start[i]) > 1e-4) return false;
        return true;
      });
    if (match == p_curves.end()) { p_curves.push_back(c); continue; }
    // Keep one copy of the common first point. Other overlaps are retained:
    // hysteresis can give different energies at the same coordinate.
    if (match->source.empty()) match->source.assign(match->coord.size(), match->url);
    match->source.insert(match->source.end(), c.coord.size() - 1, c.url);
    match->step.insert(match->step.end(), c.step.begin() + 1, c.step.end());
    match->name += " + " + c.name;
    match->url += " | " + c.url;
    match->coord.insert(match->coord.end(), c.coord.begin() + 1, c.coord.end());
    match->hartree.insert(match->hartree.end(), c.hartree.begin() + 1, c.hartree.end());
    match->ownPoint.insert(match->ownPoint.end(), c.ownPoint.begin() + 1, c.ownPoint.end());
    ++merged;
  }
  if (p_join->GetValue())
    setStatus(wxString::Format("Join: %d scan(s) merged; %d curve(s). Unmatched starts stay separate.",
                               merged, (int)p_curves.size()));
  else setStatus("");
  if (!p_cp.empty()) {
    Compared corrected = readScan(getCalculation());
    corrected.name += " ΔE (CP)";
    corrected.hartree = p_cp;
    corrected.interaction = true;
    p_curves.push_back(corrected);
  }
  for (Compared& c : p_curves) c.arrange(!byStepAxis() && p_coordUnit == "degree", p_join->GetValue());
}

//  Angle, energy, step number and stored point move together.
void ScanPanel::Compared::arrange(bool degrees, bool sorted)
{
  const std::vector<size_t> order = curveOrder(coord, degrees, sorted);
  const Compared was = *this;
  for (size_t i = 0; i < order.size(); i++) {
    hartree[i] = was.hartree[order[i]];
    ownPoint[i] = was.ownPoint[order[i]];
    step[i] = was.step[order[i]];
    if (!source.empty()) source[i] = was.source[order[i]];
  }
}

void ScanPanel::drawCurves()
{
  const bool small = p_small->GetValue();
  const size_t count = small ? std::max(size_t(1), p_curves.size()) : 1;
  while (p_plots.size() > count) {
    XYPlotCanvas *last = p_plots.back();
    p_plotArea->GetSizer()->Detach(last);
    last->Destroy();
    p_plots.pop_back();
  }
  while (p_plots.size() < count) {
    const size_t curve = p_plots.size();
    auto *plot = new XYPlotCanvas(p_plotArea);
    plot->SetMinSize(wxSize(300, 180));
    plot->setPointHandler([this, curve](int, int index) {
      const auto& points = p_curves[curve].ownPoint;
      if (index >= 0 && index < (int)points.size() && points[index] >= 0)
        selectPoint(points[index]);
    });
    p_plotArea->GetSizer()->Add(plot, 1, wxEXPAND);
    p_plots.push_back(plot);
  }
  double xlo = 0, xhi = 0;
  bool first = true;
  for (const Compared& c : p_curves)
    for (size_t j = 0; j < c.coord.size(); ++j) {
      const double x = plotX(c, j);
      if (first) { xlo = xhi = x; first = false; }
      xlo = std::min(xlo, x); xhi = std::max(xhi, x);
    }
  const double pad = std::max(1e-5, (xhi - xlo) * .04);
  const EnergyUnitChoice::Unit eu = EnergyUnitPref::selected(p_unit);
  const bool byStep = byStepAxis();
  const wxString unit = EnergyUnitChoice::name(eu);
  for (size_t i = 0; i < count; ++i) {
    auto *plot = p_plots[i];
    plot->clearCurves();
    plot->setTitle("");
    plot->setLeftMargin(small ? 110 : 0);
    plot->setLockX(small);
    plot->setXWindow(small ? xlo - pad : 0, small ? xhi + pad : 0);
    plot->setShowXAxis(i + 1 == count);
    plot->setXAxisLabel(byStep ? wxString("Step")
        : p_coordUnit == "degree" ? wxString("Scanned coordinate (degrees)")
        : wxString::FromUTF8("Scanned coordinate (Å)"));
    plot->setYAxisLabel((p_cp.empty() ? "Relative energy (" : "Energy difference (") + unit + ")");
    plot->setReadout("Point", byStep ? "Step" : "Coordinate",
                     byStep ? "" : p_coordUnit == "degree" ? "degree" : "angstrom",
                     p_cp.empty() ? "Relative energy" : "Energy difference", unit);
    plot->setShowKey(true);
  }
  for (size_t i = 0; i < p_curves.size(); ++i) {
    const Compared& c = p_curves[i];
    const double zero = referenceEnergy(c);
    std::vector<double> y(c.coord.size());
    for (size_t j = 0; j < y.size(); ++j) y[j] = EnergyUnitChoice::fromHartree(c.hartree[j] - zero, eu);
    // Full URLs disambiguate identical calculation names in different folders.
    const bool duplicate = std::count_if(p_curves.begin(), p_curves.end(),
        [&](const Compared& a) { return a.name == c.name; }) > 1;
    std::vector<double> x(c.coord.size());
    for (size_t j = 0; j < x.size(); ++j) x[j] = plotX(c, j);
    p_plots[small ? i : 0]->addCurve(x, y,
        wxString::FromUTF8((duplicate ? c.url : c.name).c_str()), (int)i);
  }
  if (!byStep && p_cp.empty() && p_morse->GetValue() && !p_fitR.empty() && !p_curves.empty()) {
    std::vector<double> y(p_fitE.size());
    const double zero = referenceEnergy(p_curves[0]);
    for (size_t i = 0; i < y.size(); ++i) y[i] = EnergyUnitChoice::fromHartree(p_fitE[i] - zero, eu);
    const int fit = p_plot->addCurve(p_fitR, y, "Morse fit", 0, XYPlotCanvas::LINE);
    p_plot->setCurveStyle(fit, true, 2);
  }
  if (!p_curves.empty()) {
    const auto& own = p_curves[0].ownPoint;
    const auto at = std::find(own.begin(), own.end(), propertiesPoint(getCalculation()));
    if (at != own.end())
      p_plot->setReferencePoint(0, (int)(at - own.begin()), POINT_MARK_TEXT);
  }
  p_plotArea->Layout();
  p_plotArea->FitInside();
  Layout();
  markPoint(p_selected);
}

void ScanPanel::markPoint(int index)
{
  for (auto *plot : p_plots) plot->setSelectedPoint(-1, -1);
  if (index < 0 || p_curves.empty()) return;
  const auto& map = p_curves[0].ownPoint;
  auto pos = std::find(map.begin(), map.end(), index);
  if (pos != map.end()) p_plot->setSelectedPoint(0, (int)(pos - map.begin()));
}

bool ScanPanel::setZero(const std::string& mode)
{
  int selection = mode == "lowest" ? 0 : mode == "largest" ? 1 : mode == "first" ? 2 : -1;
  if (selection < 0) return false;
  p_zero->SetSelection(selection);
  fill();
  return true;
}

void ScanPanel::setJoin(bool on) { p_join->SetValue(on); fill(); }
// Step axis: a point's step is its row in the table, whatever the order of
// the coordinates; a point of another calculation is numbered along its curve.
double ScanPanel::plotX(const Compared& c, size_t j) const
{
  if (!byStepAxis()) return c.coord[j];
  return (j < c.ownPoint.size() && c.ownPoint[j] >= 0 ? c.ownPoint[j] : (int)j) + 1;
}

// Joined scans have no common numbering: they are drawn against the coordinate.
bool ScanPanel::byStepAxis() const
{
  return p_xaxis && p_xaxis->GetSelection() == 1 && !p_join->GetValue();
}

bool ScanPanel::setXAxis(const std::string& mode)
{
  if (mode != "coordinate" && mode != "step") return false;
  p_xaxis->SetSelection(mode == "step" ? 1 : 0);
  fill();
  return true;
}

void ScanPanel::setSmallMultiples(bool on) { p_small->SetValue(on); fill(); }
void ScanPanel::OnComparisonOptions(wxCommandEvent&) { fill(); }


std::string ScanPanel::scanSnapshot() const
{
  auto *calc = getCalculation();
  auto *geom = calc ? dynamic_cast<PropTSVecTable*>(ResultsFromCalc::property(calc, "SCANGEOM")) : nullptr;
  if (!geom || p_coord.empty() || geom->tables() != p_coord.size() || geom->columns() != 3) return "";
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out.precision(17);
  for (size_t point = 0; point < p_coord.size(); ++point) {
    if (point) out << ';';
    for (double v : geom->values(point)) {
      if (!std::isfinite(v)) return "";
      out << v << ' ';
    }
  }
  return out.str();
}

std::string ScanPanel::counterpoiseSinglePoints(bool launch, std::string& why)
{
  auto *source = dynamic_cast<ICalculation*>(getCalculation());
  if (!source || !source->application() ||
      (source->application()->getCodeName() != "ECCE-QM" && source->application()->getCodeName() != "ORCA")) {
    why = "Counterpoise scan single points require ECCE-QM or ORCA."; return "";
  }
  std::unique_ptr<Fragment> frag(source->fragment());
  if (!frag || frag->fragmentStates().size() < 2) {
    why = "Counterpoise needs at least two fragments in the stored scan. Define fragments in the Builder and save first."; return "";
  }
  if (!Counterpoise::validate(*frag, why)) return "";
  const std::string snapshot = scanSnapshot();
  if (snapshot.empty()) { why = "The scan needs a stored geometry for every point."; return ""; }
  if (source->getState() != ResourceDescriptor::STATE_COMPLETED) {
    why = "Wait until the scan is completed."; return "";
  }
  const std::string previous = source->getProp("ecce:scanCounterpoise");
  if (!previous.empty()) {
    why = "This scan already has a counterpoise calculation: " + previous; return "";
  }
  EcceURL target = source->getURL().getParent().getChild(source->getURL().getFilePathTail() + "_cp");
  if (!source->copy(target)) { why = source->messages(); return ""; }
  auto *copy = dynamic_cast<ICalculation*>(EDSIFactory::getResource(target));
  bool ok = copy && copy->resetForRerun(ResourceDescriptor::STATE_CREATED);
  if (ok) {
    copy->jobdata(Jobdata());
    copy->setGeomConstraintModel(nullptr);
    // Old stored constraints may not have a configuration entry.
    if (auto *file = EDSIFactory::getResource(target.getChild("Parameters").getChild("GeomConstraintModel.gcst")))
      file->remove();
    std::unique_ptr<GUIValues> gui(copy->guiparams());
    gui->deletePrefix("ES.Runtype.");
    for (const auto& item : std::vector<std::pair<std::string, std::string>>{
        {"ES.Runtype.Counterpoise", "1"}, {"ES.Runtype.CounterpoiseOwn", "1"},
        {"ES.Runtype.CPScanGeometry", snapshot}}) {
      auto *value = new GUIValue;
      value->m_key = item.first; value->m_type = "text_input";
      value->m_sensitive = value->m_write = true;
      value->setValue(item.second); gui->set(item.first, value);
    }
    ok = copy->runtype(TRunType("Energy", false)) && copy->guiparams(gui.get());
    TaskJob *job = dynamic_cast<TaskJob*>(copy);
    if (ok && job) job->clearOrbitalGuess();    // one the scan itself started from
    auto writeDeck = [&]() {
      const auto result = DeckWriter::generate(copy);
      if (!result.ok) why = result.message;
      return result.ok;
    };
    if (ok) ok = writeDeck();
    if (ok && job && source->application()->getCodeName() == "ECCE-QM" && writePointOrbitals(job, *frag)) {
      auto *value = new GUIValue;
      value->m_key = "ES.Runtype.CPScanOrbitals"; value->m_type = "text_input";
      value->m_sensitive = value->m_write = true;
      value->setValue("1"); gui->set(value->m_key, value);
      ok = copy->guiparams(gui.get()) && writeDeck();
    }
    if (ok) ok = copy->setState(ResourceDescriptor::STATE_READY) &&
        copy->addProp("ecce:scanSource", source->getURL().toString()) &&
        source->addProp("ecce:scanCounterpoise", target.getFilePathTail());
  }
  if (!ok) {
    if (why.empty()) why = "Could not prepare the counterpoise calculation.";
    if (copy) copy->remove();
    return "";
  }
  EDSIFactory::notifyCreate(target.toString(), true);
  if (launch) {
    JMSPublisher publisher("Builder");
    std::unique_ptr<JMSMessage> msg(publisher.newMessage());
    msg->addProperty("reply_id", "scan-cp-" + target.toString());
    msg->addIntProperty("n", 1); msg->addProperty("url0", target.toString());
    if (!publisher.publish("ecce_launch_request", *msg))
      why = "Created the calculation, but the launch request could not be sent. Launch it from the Organizer.";
  }
  p_cpTimer.Start(3000);
  setStatus("Counterpoise calculation: " + wxString::FromUTF8(target.toString().c_str()));
  return target.toString();
}

// A complex single point may differ by this much from the scan at the same
// geometry: 0.1 kJ/mol.
static const double CP_SAME = 0.1 / EnergyUnitChoice::KJ_PER_HARTREE;

// "3, 5-8" from 0-based indices.
static std::string pointList(const std::vector<int>& points)
{
  std::string out;
  for (size_t i = 0; i < points.size(); ) {
    size_t j = i;
    while (j + 1 < points.size() && points[j + 1] == points[j] + 1) ++j;
    out += (out.empty() ? "" : ", ") + std::to_string(points[i] + 1);
    if (j > i) out += (j == i + 1 ? ", " : "-") + std::to_string(points[j] + 1);
    i = j + 1;
  }
  return out;
}

void ScanPanel::setCounterpoiseNote(const std::string& text)
{
  p_cpNote = text;
  p_cpNoteWidth = GetClientSize().x;
  const bool shown = p_cpNoteText->IsShown();
  const int height = p_cpNoteText->GetBestSize().y;
  p_cpNoteText->SetLabel(wxString::FromUTF8(text.c_str()));
  if (p_cpNoteWidth > 60) p_cpNoteText->Wrap(p_cpNoteWidth - 10);
  p_cpNoteText->InvalidateBestSize();
  p_cpNoteText->Show(!text.empty());
  if (shown == text.empty() || p_cpNoteText->GetBestSize().y != height) Layout();
}

// The orbitals of every scan point as the starting orbitals of its complex:
// at a stretched geometry a fresh guess can end in another SCF state, or not
// converge at all (#1109).  One file, split by the job script; the format is
// the engine's own (write_orbitals in src/qm/output.cpp).
bool ScanPanel::writePointOrbitals(TaskJob *copy, const Fragment& frag)
{
  auto table = [this](const char *key) {
    return dynamic_cast<PropTSVecTable*>(ResultsFromCalc::property(getCalculation(), key));
  };
  auto usable = [this](const PropTSVecTable *orb, const PropTSVecTable *mo) {
    if (!orb || !mo || orb->tables() != (int)p_coord.size() || mo->tables() != orb->tables() ||
        orb->columns() != 2 || mo->rows() != orb->rows() || mo->columns() != mo->rows()) return false;
    const size_t n = mo->rows();
    for (int p = 0; p < mo->tables(); ++p)
      if (orb->values(p).size() != 2*n || mo->values(p).size() != n*n) return false;
    return n > 0;
  };
  const PropTSVecTable *orb[2] = { table("PTORB"), table("PTORBBETA") };
  const PropTSVecTable *mo[2] = { table("PTMO"), table("PTMOBETA") };
  const bool open = mo[1] != nullptr;
  if (!usable(orb[0], mo[0]) || (open && !usable(orb[1], mo[1]))) return false;

  //  The engine takes the orbitals only for the basis name of its own input.
  std::string basis;
  std::unique_ptr<istream> deck(copy->getDataFile(JCode::PRIMARY_INPUT));
  for (std::string line; deck && basis.empty() && std::getline(*deck, line); )
    if (line.compare(0, 6, "basis ") == 0) basis = line.substr(6);
  while (!basis.empty() && isspace((unsigned char)basis.back())) basis.pop_back();
  if (basis.empty() || basis.find_first_of(" \t") != std::string::npos) return false;

  std::unique_ptr<SFile> temp(TempStorage::getTempFile());
  std::ofstream out(temp->path().c_str());
  out.imbue(std::locale::classic());
  out.precision(11);
  const int n = mo[0]->rows();
  for (int p = 0; out && p < mo[0]->tables(); ++p) {
    out << "# ecce-point " << p + 1 << "\necce-qm-orbitals 1\nbasis " << basis << "\natoms ";
    std::string z;
    int atoms = 0;
    for (size_t i = 0; i < frag.numAtoms(); ++i)
      if (frag.atomRef(i)->atomicNumber() > 0) {
        z += " " + std::to_string(frag.atomRef(i)->atomicNumber());
        ++atoms;
      }
    //  Occupied orbitals first, the doubly occupied ones ahead.
    std::vector<int> order[2];
    int electrons[2] = { 0, 0 };
    for (int s = 0; s < (open ? 2 : 1); ++s) {
      const std::vector<double>& occ = orb[s]->values(p);
      order[s].resize(n);
      std::iota(order[s].begin(), order[s].end(), 0);
      std::stable_sort(order[s].begin(), order[s].end(),
                       [&](int a, int b) { return occ[2*a + 1] > occ[2*b + 1] + 0.5; });
      for (int i = 0; i < n; ++i) {
        if (occ[2*i + 1] > 0.5) ++electrons[s];
        if (!open && occ[2*i + 1] > 1.5) ++electrons[1];
      }
    }
    out << atoms << z << "\nnbf " << n << "\nelectrons " << electrons[0] << ' ' << electrons[1]
        << "\nrestricted " << (open ? 0 : 1) << '\n';
    for (int s = 0; s < (open ? 2 : 1); ++s) {
      const std::vector<double>& c = mo[s]->values(p);
      for (int k = 0; k < n; ++k)
        for (int i = 0; i < n; ++i)
          out << c[(size_t)order[s][i]*n + k] << (i + 1 < n ? ' ' : '\n');
    }
  }
  out.close();
  bool ok = !out.fail();
  if (ok) {
    std::ifstream in(temp->path().c_str(), std::ios::binary);
    ok = copy->putInputFile("guess.qmorbin", &in);
  }
  temp->remove();
  return ok;
}

void ScanPanel::readCounterpoise()
{
  p_cp.clear(); p_cpRaw.clear(); p_cpOff.clear();
  std::string note;
  struct Note { ScanPanel *panel; std::string& text; ~Note() { panel->setCounterpoiseNote(text); } }
      showNote = { this, note };
  auto *source = dynamic_cast<ICalculation*>(getCalculation());
  if (!source) return;
  //  A name beside the scan; older scans hold a full address, whose name
  //  still counts after the study was moved or copied.
  const std::string stored = source->getProp("ecce:scanCounterpoise");
  if (stored.empty()) return;
  const std::string name = stored.find('/') == std::string::npos ? stored : EcceURL(stored).getFilePathTail();
  auto *copy = dynamic_cast<ICalculation*>(
      EDSIFactory::getResource(source->getURL().getParent().getChild(name)));
  if (!copy) return;
  EDSIFactory::changePoolResource(copy->getURL());
  if (copy->getState() > ResourceDescriptor::STATE_LOADED) {
    p_cpTimer.Stop();
    note = "The counterpoise calculation did not finish normally, so its energies are not shown. "
           "See the calculation " + copy->getURL().getFilePathTail();
    return;
  }
  if (copy->getState() != ResourceDescriptor::STATE_COMPLETED) return;
  p_cpTimer.Stop();
  std::unique_ptr<GUIValues> gui(copy->guiparams());
  auto *snapshot = gui->get("ES.Runtype.CPScanGeometry");
  if (!snapshot || snapshot->getValueAsString() != scanSnapshot()) return;
  auto *cp = dynamic_cast<PropVector*>(copy->getProperty("SCANCP"));
  auto *raw = dynamic_cast<PropVector*>(copy->getProperty("SCANRAW"));
  if (!cp || !raw || cp->values().size() != p_coord.size() || raw->values().size() != p_coord.size()) return;
  for (double v : cp->values()) if (!std::isfinite(v)) return;
  for (double v : raw->values()) if (!std::isfinite(v)) return;
  p_cp = cp->values(); p_cpRaw = raw->values();
  auto *total = dynamic_cast<PropVector*>(copy->getProperty("SCANCPTOTAL"));
  if (total && total->values().size() == p_hartree.size()) {
    double worst = 0;
    for (size_t i = 0; i < p_hartree.size(); ++i) {
      const double d = total->values()[i] - p_hartree[i];
      if (std::fabs(d) <= CP_SAME) continue;
      p_cpOff.push_back((int)i);
      if (std::fabs(d) > std::fabs(worst)) worst = d;
    }
    if (!p_cpOff.empty()) {
      char off[32];
      snprintf(off, sizeof off, "%.1f", std::fabs(worst) * EnergyUnitChoice::KJ_PER_HARTREE);
      note = std::string("Warning: at ") + (p_cpOff.size() == 1 ? "point " : "points ") + pointList(p_cpOff) +
          " the energy of the complex is not the scan's own at the same geometry (up to " + off +
          " kJ/mol " + (worst > 0 ? "higher" : "lower") + "). These single points ended in another "
          "electronic state; do not use their \xCE\x94" "E (raw) and \xCE\x94" "E (CP).";
    }
  }
  p_cpTimer.Stop();
}

std::string ScanPanel::counterpoiseColumn()
{
  refresh();
  std::ostringstream out;
  out.imbue(std::locale::classic()); out.precision(12);
  out << "point coordinate raw_hartree cp_hartree\n";
  for (size_t i = 0; i < p_coord.size(); ++i) {
    out << i + 1 << ' ' << p_coord[i] << ' ';
    if (p_cp.empty()) out << "pending pending";
    else out << p_cpRaw[i] << ' ' << p_cp[i];
    out << '\n';
  }
  if (!p_cpNote.empty()) out << "note " << p_cpNote << '\n';
  return out.str();
}
