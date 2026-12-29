#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choicdlg.h>
#include <wx/grid.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "tdat/PropVecString.H"
#include "wxgui/ExportFileDialog.H"
#include "util/MdAnalysisRun.H"
#include "util/Preferences.H"
#include "util/StringConverter.H"
#include "util/TDateTime.H"
#include "dsm/EDSIFactory.H"
#include "dsm/IPropCalculation.H"
#include "dsm/JCode.H"
#include "dsm/TaskJob.H"
#include "dsm/Resource.H"
#include "dsm/ResourceType.H"
#include "XYPlotCanvas.H"

#include "MdAnalysisPanels.H"

namespace {
const wxWindowID ID_EXPORT = wxNewId();
const wxWindowID ID_COMPARE = wxNewId();
const wxWindowID ID_REMOVE = wxNewId();
const wxWindowID ID_FIT = wxNewId();
const wxWindowID ID_LOG = wxNewId();

wxString utf8(const std::string& s) { return wxString::FromUTF8(s.c_str()); }

// Keep each curve's own abscissa: compared runs need not share sample times.
std::string comparisonColumns(const std::string& csv)
{
  std::istringstream input(csv);
  std::string line, metadata;
  std::vector<std::vector<std::string>> blocks;
  size_t rows = 0;
  while (std::getline(input, line)) {
    if (line.empty()) continue;
    if (line[0] == '#') { metadata += line + "\n"; continue; }
    if (line.compare(0, 6, "speed_") == 0 || line.compare(0, 5, "time_") == 0)
      blocks.emplace_back();
    blocks.back().push_back(line);
    rows = std::max(rows, blocks.back().size());
  }
  std::string out = metadata;
  for (size_t row = 0; row < rows; row++) {
    for (size_t b = 0; b < blocks.size(); b++) {
      if (b) out += ",";
      if (row < blocks[b].size()) out += blocks[b][row];
      else out += blocks[b][0].compare(0, 6, "speed_") == 0 ? ",," : ",";
    }
    out += "\n";
  }
  return out;
}

}

IMPLEMENT_ABSTRACT_CLASS(MdAnalysisPanel, PropertyPanel)

MdAnalysisPanel::MdAnalysisPanel()
  : PropertyPanel(), p_plot(NULL), p_text(NULL), p_curveTotal(0), p_remove(NULL)
{
}

MdAnalysisPanel::~MdAnalysisPanel()
{
}

std::string MdAnalysisPanel::calcName() const
{
  IPropCalculation *calc = const_cast<MdAnalysisPanel*>(this)->getCalculation();
  return calc ? calc->getURL().getFilePathTail() : std::string();
}

std::string MdAnalysisPanel::runName(IPropCalculation *calc)
{
  if (!calc) return std::string();
  Resource *up = EDSIFactory::getResource(calc->getURL().getParent());
  if (up && up->getContentType() == ResourceDescriptor::CT_SESSION)
    return up->getName();
  return calc->getURL().getFilePathTail();
}

std::vector<std::string> MdAnalysisPanel::recordsOf(IPropCalculation *calc) const
{
  PropVecString *v = calc ? dynamic_cast<PropVecString*>(calc->getProperty(propertyKey())) : 0;
  return v ? v->values() : std::vector<std::string>();
}

bool MdAnalysisPanel::build(IPropCalculation *calculation, wxWindow *parent,
        wxWindowID id, const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
{
  if (!PropertyPanel::Create(calculation, parent, id, pos, size, style, name)) {
    wxFAIL_MSG( wxT("MdAnalysisPanel creation failed") );
    return false;
  }
  SetSizer(new wxBoxSizer(wxVERTICAL));
  p_text = new wxStaticText(this, wxID_ANY, wxEmptyString);
  GetSizer()->Add(p_text, 0, wxEXPAND | wxALL, 4);

  // Two rows so the buttons fit a docked panel at 1366x768.
  wxBoxSizer *bar = new wxBoxSizer(wxHORIZONTAL);
  wxButton *compare = new wxButton(this, ID_COMPARE, "Compare...");
  compare->SetToolTip("Draw other calculations of this folder over this one");
  p_remove = new wxButton(this, ID_REMOVE, "Remove");
  p_remove->SetToolTip("Remove the compared calculations");
  p_remove->Enable(false);
  bar->Add(compare, 0, wxRIGHT, 4);
  bar->Add(p_remove, 0, wxRIGHT, 4);
  bar->Add(new wxButton(this, ID_EXPORT, "Export .csv..."), 0);
  GetSizer()->Add(bar, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
  wxBoxSizer *extra = new wxBoxSizer(wxHORIZONTAL);
  addControls(extra);
  if (!extra->IsEmpty()) GetSizer()->Add(extra, 0, wxEXPAND | wxALL, 4);
  else delete extra;

  p_plot = new XYPlotCanvas(this);
  p_plot->SetMinSize(wxSize(300, 200));
  p_plot->setShowKey(true);
  GetSizer()->Add(p_plot, 1, wxEXPAND);

  loadRecords(recordsOf(calculation), {});
  redraw();
  Bind(wxEVT_BUTTON, &MdAnalysisPanel::onCompare, this, ID_COMPARE);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { compareWith(std::string()); }, ID_REMOVE);
  Bind(wxEVT_BUTTON, &MdAnalysisPanel::onExport, this, ID_EXPORT);
  return true;
}

void MdAnalysisPanel::refill()
{
  loadRecords(recordsOf(getCalculation()), p_otherRecords);
  redraw();
}

// The calculations of the folder, and of its sibling folders when it sits
// in a project inside a project (Examples/<set>/<topic>/<calc>).
static void collectCalcs(Resource *folder, const std::string& own,
                         const std::string& prefix, int depth,
                         const std::string& key, int treeSort,
                         std::vector<IPropCalculation*>& out,
                         std::vector<std::string>& labels)
{
  std::vector<Resource*> *kids = folder ? folder->getChildren() : 0;
  if (!kids) return;
  // Data-server listings have no display order. Match the Organizer tree
  // without rearranging the resource cache shared by other panels.
  std::vector<Resource*> ordered = *kids;
  const bool session = folder->getDescriptor()->getIsSessionBased();
  std::stable_sort(ordered.begin(), ordered.end(),
      [session, treeSort](Resource *a, Resource *b) {
        if (session && a->getSessionIndex() != b->getSessionIndex())
          return a->getSessionIndex() < b->getSessionIndex();
        int cmp = 0;
        if (treeSort == 0 || treeSort == 1)
          cmp = a->getDescriptor()->getSortPriority() -
                b->getDescriptor()->getSortPriority();
        if (treeSort < 4 && cmp == 0)
          cmp = StringConverter::compare(a->getName(), b->getName(), false);
        if (treeSort == 4 || treeSort == 5) {
          TDateTime *left = a->getModifiedDate();
          TDateTime *right = b->getModifiedDate();
          if (left && right) cmp = left->compare(*right);
          delete left;
          delete right;
        }
        return treeSort % 2 ? cmp > 0 : cmp < 0;
      });
  for (Resource *r : ordered) {
    IPropCalculation *other = dynamic_cast<IPropCalculation*>(r);
    if (other) {
      if (other->getURL().toString() == own) continue;
      if (other->getProperty(key) == 0) continue;
      out.push_back(other);
      labels.push_back(prefix + other->getURL().getFilePathTail());
    } else if (depth > 0 &&
               (r->getContentType() == ResourceDescriptor::CT_PROJECT ||
                r->getContentType() == ResourceDescriptor::CT_SESSION)) {
      //  A GROMACS run is a study (session) holding its tasks.
      collectCalcs(r, own, prefix + r->getName() + "/", depth - 1, key, treeSort, out,
                   labels);
    }
  }
}

std::vector<IPropCalculation*> MdAnalysisPanel::comparable(
    std::vector<std::string> *labels) const
{
  std::vector<IPropCalculation*> out;
  std::vector<std::string> names;
  IPropCalculation *calc = const_cast<MdAnalysisPanel*>(this)->getCalculation();
  if (!calc) return out;
  Resource *folder = EDSIFactory::getResource(calc->getURL().getParent());
  const std::string home = calc->getURL().getParent().toString();
  // Up to the folder that holds the study (a topic, or the user's project),
  // then down into its studies and subfolders.  Not higher: every
  // calculation looked at loads its properties, and a whole example tree
  // is a hundred of them.
  const bool inStudy = folder &&
      folder->getContentType() == ResourceDescriptor::CT_SESSION;
  for (int up = 0; up < (inStudy ? 1 : 2) && folder; up++) {
    Resource *above = EDSIFactory::getResource(folder->getURL().getParent());
    if (!above || above->getContentType() != ResourceDescriptor::CT_PROJECT)
      break;
    folder = above;
  }
  Preferences prefs("Organizer");
  int treeSort = 0;
  prefs.getInt("Organizer.TreeSort", treeSort);
  collectCalcs(folder, calc->getURL().toString(), "", 2, propertyKey(), treeSort, out,
               names);
  // A calculation in the calculation's own folder carries its bare name.
  for (size_t i = 0; i < out.size(); i++)
    if (out[i]->getURL().getParent().toString() == home)
      names[i] = out[i]->getURL().getFilePathTail();
  if (labels) *labels = names;
  return out;
}

bool MdAnalysisPanel::compareWith(const std::string& name)
{
  return compareWith(name.empty() ? std::vector<std::string>() :
                                    std::vector<std::string>{name});
}

bool MdAnalysisPanel::compareWith(const std::vector<std::string>& names)
{
  std::vector<std::string> labels;
  const std::vector<IPropCalculation*> found = names.empty() ?
      std::vector<IPropCalculation*>() : comparable(&labels);
  std::vector<bool> selected(found.size(), false);
  for (const std::string& name : names) {
    size_t i = 0;
    for (; i < found.size(); i++)
      if (labels[i] == name || found[i]->getURL().getFilePathTail() == name) break;
    if (i == found.size()) return false;
    selected[i] = true;
  }
  p_compareNames.clear();
  p_compareRuns.clear();
  p_otherRecords.clear();
  // Folder order keeps colours stable when the selection order changes.
  for (size_t i = 0; i < found.size() && p_compareNames.size() < 8; i++) {
    if (!selected[i]) continue;
    p_compareNames.push_back(labels[i]);
    p_compareRuns.push_back(runName(found[i]));
    p_otherRecords.push_back(recordsOf(found[i]));
  }
  if (p_remove) p_remove->Enable(!p_compareNames.empty());
  refill();
  return true;
}

void MdAnalysisPanel::onCompare(wxCommandEvent&)
{
  std::vector<std::string> labels;
  const std::vector<IPropCalculation*> found = comparable(&labels);
  if (found.empty()) {
    wxMessageBox("No other calculation in this project has this analysis.",
                 "Compare", wxOK | wxICON_INFORMATION, this);
    return;
  }
  wxArrayString names;
  wxArrayInt selected;
  for (size_t i = 0; i < found.size(); i++) {
    names.Add(utf8(labels[i]));
    if (std::find(p_compareNames.begin(), p_compareNames.end(), labels[i]) !=
        p_compareNames.end()) selected.Add(i);
  }
  wxMultiChoiceDialog dialog(this,
      "Draw these calculations as well, in the same plot:", "Compare", names);
  dialog.SetSelections(selected);
  if (dialog.ShowModal() != wxID_OK) return;
  selected = dialog.GetSelections();
  if (selected.size() > 8)
    wxMessageBox("At most 8 calculations can be compared. The first 8 in folder order will be used.",
                 "Compare", wxOK | wxICON_INFORMATION, this);
  std::vector<std::string> chosen;
  for (int i : selected) chosen.push_back(labels[i]);
  compareWith(chosen);
}

bool MdAnalysisPanel::exportCsv(const wxString& path)
{
  const std::string text = csvText();
  FILE *out = fopen(path.utf8_str(), "wb");
  if (out == 0) return false;
  const bool ok = fwrite(text.data(), 1, text.size(), out) == text.size();
  return fclose(out) == 0 && ok;
}

void MdAnalysisPanel::onExport(wxCommandEvent&)
{
  ExportFileDialog dlg(this, "Export analysis", exportCalculation(), exportName(),
                       "CSV files (*.csv)|*.csv");
  if (dlg.ShowModal() != wxID_OK) return;
  if (!exportCsv(dlg.GetPath()))
    wxMessageBox("The file could not be written.", "Export analysis",
                 wxOK | wxICON_ERROR, this);
}

wxString MdAnalysisPanel::summary() const
{
  return p_text ? p_text->GetLabel() : wxString();
}

// ---------------------------------------------------------------- speeds

IMPLEMENT_DYNAMIC_CLASS(SpeedPanel, MdAnalysisPanel)

SpeedPanel::SpeedPanel() : MdAnalysisPanel() {}

SpeedPanel::SpeedPanel(IPropCalculation *calculation, wxWindow *parent,
        wxWindowID id, const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
  : MdAnalysisPanel()
{
  Create(calculation, parent, id, pos, size, style, name);
}

bool SpeedPanel::Create(IPropCalculation *calculation, wxWindow *parent,
        wxWindowID id, const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
{
  if (!build(calculation, parent, id, pos, size, style, name)) return false;
  p_plot->setXAxisLabel("Speed (m/s)");
  p_plot->setYAxisLabel("Probability density (10⁻³ s/m)");
  return true;
}

void SpeedPanel::loadRecords(const std::vector<std::string>& own,
                             const std::vector<std::vector<std::string>>& other)
{
  if (!decodeSpeed(own, p_own)) p_own.clear();
  p_other.resize(other.size());
  for (size_t i = 0; i < other.size(); i++)
    if (!decodeSpeed(other[i], p_other[i])) p_other[i].clear();
}

void SpeedPanel::redraw()
{
  p_plot->clearCurves();
  p_plot->clearVLines();
  p_plot->setVLineTicks(true);
  p_curveTotal = 0;
  wxString text;
  int series = 0;
  std::vector<std::vector<wxString>> rows;   // the summary table
  //  The speed axis ends where the Maxwell-Boltzmann curves have fallen to
  //  2 % of the tallest peak; the tail stays in the data and the CSV.
  double peak = 0, reach = 0;
  bool temperatures = false;
  const double refT = p_own.empty() ? 0 : p_own[0].refT;
  for (size_t pass = 0; pass <= p_other.size(); pass++)
    for (const SpeedCurve& c : pass ? p_other[pass - 1] : p_own) {
      const size_t n = c.density.size();
      for (size_t b = 0; b < n; b++)
        peak = std::max(peak, mbDensity((b + 0.5) * c.vmax / n, c.mass, c.refT));
      if (c.refT != refT) temperatures = true;
    }
  for (size_t pass = 0; pass <= p_other.size(); pass++)
    for (const SpeedCurve& c : pass ? p_other[pass - 1] : p_own) {
      const size_t n = c.density.size();
      for (size_t b = 0; b < n; b++) {
        const double v = (b + 0.5) * c.vmax / n;
        if (mbDensity(v, c.mass, c.refT) >= 0.02 * peak) reach = std::max(reach, v);
      }
    }
  for (size_t pass = 0; pass <= p_other.size(); pass++) {
    const std::vector<SpeedCurve>& set = pass ? p_other[pass - 1] : p_own;
    const std::string run = pass ? p_compareRuns[pass - 1] :
        runName(const_cast<SpeedPanel*>(this)->getCalculation());
    for (const SpeedCurve& c : set) {
      const size_t n = c.density.size();
      std::vector<double> v(n), meas(n), mb(n);
      for (size_t b = 0; b < n; b++) {
        v[b] = (b + 0.5) * c.vmax / n;
        meas[b] = 1000 * c.density[b];
        mb[b] = 1000 * mbDensity(v[b], c.mass, c.refT);
      }
      //  One legend entry per gas (the dots); the line has no name of its own.
      const wxString who = utf8(p_other.empty() ? c.label : c.label + " (" + run + ")");
      const wxColour col = p_plot->seriesColour(series);
      const int a = p_plot->addCurve(v, meas, who, series, XYPlotCanvas::MARKERS);
      p_plot->setCurveColour(a, col);
      const int b = p_plot->addCurve(v, mb, wxString(), series, XYPlotCanvas::LINE);
      p_plot->setCurveColour(b, p_plot->seriesColour(series));
      //  Dashed, or it hides under the points it agrees with.
      p_plot->setCurveStyle(b, true, 2);
      //  With runs compared, two lines of one gas differ by temperature.
      const wxString what = p_other.empty() ? utf8(c.label) :
          utf8(c.label) + wxString::Format(" %.0f K", c.refT);
      p_plot->addVLine(mbMostProbable(c.mass, c.refT),
                       wxString::FromUTF8("v\u209a ") + what, col);
      p_plot->addVLine(mbMean(c.mass, c.refT), "mean " + what, col);
      p_plot->addVLine(mbRms(c.mass, c.refT), "rms " + what, col);
      rows.push_back({who,
          wxString::Format("%.0f (%.0f)", c.mean, mbMean(c.mass, c.refT)),
          wxString::Format("%.0f (%.0f)", c.rms, mbRms(c.mass, c.refT)),
          wxString::Format("%.0f", mbMostProbable(c.mass, c.refT))});   // v_p is not measured
      series++;
      p_curveTotal += 2;
      //  No-break spaces inside each item, so a wrap falls between items.
      wxString line = wxString::Format(wxString::FromUTF8(
          "%s (%s): mean speed %.0f m/s (Maxwell\u2013Boltzmann %.0f),\t"
          "rms %.0f m/s (%.0f),\tmost probable v\u209a %.0f m/s"),
                               utf8(c.label), utf8(run), c.mean, mbMean(c.mass, c.refT),
                               c.rms, mbRms(c.mass, c.refT), mbMostProbable(c.mass, c.refT));
      line.Replace(" ", wxString::FromUTF8("\u00a0"));
      line.Replace("\t", " ");
      text += line + "\n";
    }
  }
  p_plot->setXWindow(0, reach);
  p_plot->setKeyNote(rows.empty() ? wxString() : temperatures ?
      wxString::FromUTF8("dots: simulation; line: Maxwell\u2013Boltzmann at the run's temperature") :
      wxString::Format(wxString::FromUTF8("dots: simulation; line: Maxwell\u2013Boltzmann at %.0f K"), refT));
  fillTable(rows);
  if (text.IsEmpty()) {
    //  Another code than GROMACS says in its own words what saves them.
    MdAnalysisRun::Offer offer;
    TaskJob *job = dynamic_cast<TaskJob*>(getCalculation());
    const JCode *code = job ? job->application() : 0;
    text = "No velocities were saved in this run (nstvout in the .mdp file), so there is no speed distribution.";
    if (code && MdAnalysisRun::offer(code->name(), offer) && !offer.noVelocities.empty())
      text = utf8(offer.noVelocities);
  }
  p_text->SetLabel(text.Trim());
  p_text->Wrap(GetSize().x > 100 ? GetSize().x - 16 : 360);
  //  The table replaces the sentences (kept in summary()); the message stays as text.
  p_text->Show(rows.empty());
  if (p_table) p_table->Show(!rows.empty());
  fitTable();
}

void SpeedPanel::fillTable(const std::vector<std::vector<wxString>>& rows)
{
  if (!p_table) {
    p_table = new wxGrid(this, wxID_ANY, wxDefaultPosition, wxDefaultSize);
    p_table->CreateGrid(0, 4);
    p_table->EnableEditing(false);
    p_table->HideRowLabels();
    p_table->DisableDragColSize();
    p_table->DisableDragRowSize();
    p_table->SetSelectionMode(wxGrid::wxGridSelectNone);
    p_table->SetColLabelValue(0, "Gas");
    p_table->SetColLabelValue(1, "mean, m/s (theory)");
    p_table->SetColLabelValue(2, "rms, m/s (theory)");
    p_table->SetColLabelValue(3, wxString::FromUTF8("v\u209a, m/s (theory)"));
    GetSizer()->Insert(1, p_table, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
    Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { e.Skip(); fitTable(); });
  }
  if (p_table->GetNumberRows()) p_table->DeleteRows(0, p_table->GetNumberRows());
  p_table->AppendRows((int)rows.size());
  for (size_t r = 0; r < rows.size(); r++)
    for (int c = 0; c < 4; c++) {
      p_table->SetCellValue((int)r, c, rows[r][c]);
      p_table->SetCellAlignment((int)r, c, c ? wxALIGN_RIGHT : wxALIGN_LEFT, wxALIGN_CENTRE);
    }
  p_table->AutoSizeColumns();
}

//  The table takes its rows, but never more than a quarter of the panel, so
//  the plot keeps at least half of it.
void SpeedPanel::fitTable()
{
  if (!p_table || !p_table->IsShown()) return;
  const int rowH = p_table->GetDefaultRowSize();
  const int natural = p_table->GetColLabelSize() + p_table->GetNumberRows() * rowH + 4;
  const int h = std::min(natural, std::max(GetSize().y / 4, p_table->GetColLabelSize() + rowH + 4));
  if (p_table->GetMinSize().y != h) {
    p_table->SetMinSize(wxSize(-1, h));
    Layout();
  }
}

std::string SpeedPanel::csvText()
{
  std::vector<SpeedCurve> all = p_own;
  for (size_t i = 0; i < p_other.size(); i++)
    for (SpeedCurve c : p_other[i]) { c.label += "_" + p_compareNames[i]; all.push_back(c); }
  const std::string csv = speedCsv(all);
  return p_other.empty() ? csv : comparisonColumns(csv);
}

// ---------------------------------------------------------------- MSD

IMPLEMENT_DYNAMIC_CLASS(MsdPanel, MdAnalysisPanel)

MsdPanel::MsdPanel()
  : MdAnalysisPanel(), p_from(0), p_to(0), p_fromBox(NULL), p_toBox(NULL), p_log(NULL)
{
}

MsdPanel::MsdPanel(IPropCalculation *calculation, wxWindow *parent,
        wxWindowID id, const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
  : MdAnalysisPanel(), p_from(0), p_to(0), p_fromBox(NULL), p_toBox(NULL), p_log(NULL)
{
  Create(calculation, parent, id, pos, size, style, name);
}

bool MsdPanel::Create(IPropCalculation *calculation, wxWindow *parent,
        wxWindowID id, const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
{
  if (!build(calculation, parent, id, pos, size, style, name)) return false;
  p_plot->setXAxisLabel("Lag time (ps)");
  p_plot->setYAxisLabel("Mean-square displacement (nm²)");
  Bind(wxEVT_BUTTON, &MsdPanel::onFit, this, ID_FIT);
  Bind(wxEVT_CHECKBOX, &MsdPanel::onLogLog, this, ID_LOG);
  return true;
}

void MsdPanel::addControls(wxSizer *bar)
{
  p_fromBox = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(60, -1),
                             wxTE_PROCESS_ENTER);
  p_toBox = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(60, -1),
                           wxTE_PROCESS_ENTER);
  p_log = new wxCheckBox(this, ID_LOG, "Log-log");
  p_log->SetToolTip("Both axes logarithmic: slope 2 is free flight, slope 1 diffusion");
  bar->Add(new wxStaticText(this, wxID_ANY, "Fit from"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
  bar->Add(p_fromBox, 0, wxRIGHT, 4);
  bar->Add(new wxStaticText(this, wxID_ANY, "to"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
  bar->Add(p_toBox, 0, wxRIGHT, 4);
  bar->Add(new wxStaticText(this, wxID_ANY, "ps"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
  bar->Add(new wxButton(this, ID_FIT, "Fit"), 0, wxRIGHT, 8);
  bar->Add(p_log, 0, wxALIGN_CENTER_VERTICAL);
}

void MsdPanel::loadRecords(const std::vector<std::string>& own,
                           const std::vector<std::vector<std::string>>& other)
{
  if (!decodeMsd(own, p_own)) p_own.clear();
  p_other.resize(other.size());
  for (size_t i = 0; i < other.size(); i++)
    if (!decodeMsd(other[i], p_other[i])) p_other[i].clear();
}

void MsdPanel::setFit(double from, double to)
{
  p_from = from;
  p_to = to;
  redraw();
}

void MsdPanel::setLogLog(bool on)
{
  if (p_log) p_log->SetValue(on);
  p_plot->setXScale(on ? XYPlotCanvas::X_LOG : XYPlotCanvas::X_LINEAR);
  p_plot->setYLog(on);
}

double MsdPanel::diffusion(int i) const
{
  if (i < 0 || i >= (int)p_own.size()) return -1;
  const DiffusionFit f = fitDiffusion(p_own[i].time, p_own[i].msd, p_from, p_to);
  return f.ok ? toE5cm2s(f.D) : -1;
}

void MsdPanel::redraw()
{
  p_plot->clearCurves();
  p_plot->clearVLines();
  p_curveTotal = 0;
  wxString text;
  int series = 0;
  bool first = true;
  for (size_t pass = 0; pass <= p_other.size(); pass++) {
    const std::vector<MsdCurve>& set = pass ? p_other[pass - 1] : p_own;
    const std::string run = pass ? p_compareRuns[pass - 1] :
        runName(const_cast<MsdPanel*>(this)->getCalculation());
    for (const MsdCurve& c : set) {
      const wxString who = utf8(c.label + " (" + run + ")");
      const int a = p_plot->addCurve(c.time, c.msd, who, series, XYPlotCanvas::LINE);
      p_plot->setCurveColour(a, p_plot->seriesColour(series));
      p_curveTotal++;
      const DiffusionFit f = fitDiffusion(c.time, c.msd, p_from, p_to);
      if (f.ok) {
        const std::vector<double> t = {f.from, f.to};
        const std::vector<double> y = {f.intercept + f.slope * f.from, f.intercept + f.slope * f.to};
        const int l = p_plot->addCurve(t, y, "fit " + who, series, XYPlotCanvas::LINE);
        p_plot->setCurveColour(l, p_plot->seriesColour(series));
        p_plot->setCurveStyle(l, true, 2);
        p_curveTotal++;
        if (first) {
          p_plot->addVLine(f.from, "fit from");
          p_plot->addVLine(f.to, "fit to");
          if (p_fromBox && !p_fromBox->HasFocus()) p_fromBox->ChangeValue(wxString::Format("%.4g", f.from));
          if (p_toBox && !p_toBox->HasFocus()) p_toBox->ChangeValue(wxString::Format("%.4g", f.to));
          first = false;
        }
        text += wxString::Format("%s (%s): D = %.4g \u00D7 10\u207B\u2075 cm\u00B2/s = %.4g \u00D7 10\u207B\u2079 m\u00B2/s, fit %.4g\u2013%.4g ps\n",
                                 utf8(c.label), utf8(run), toE5cm2s(f.D), toE5cm2s(f.D),
                                 f.from, f.to);
        const std::string warning = diffusionWarning(c, f);
        if (!warning.empty()) text += utf8("Note: " + warning) + "\n";
      }
      series++;
    }
  }
  if (text.IsEmpty()) text = "No displacement analysis was made for this run.";
  p_summary = text.Trim();
  p_text->SetLabel(p_summary);
  p_text->Wrap(GetSize().x > 100 ? GetSize().x - 16 : 360);
  Layout();
}

void MsdPanel::onFit(wxCommandEvent&)
{
  double a = 0, b = 0;
  if (p_fromBox && p_toBox && p_fromBox->GetValue().ToDouble(&a) &&
      p_toBox->GetValue().ToDouble(&b) && a < b)
    setFit(a, b);
}

void MsdPanel::onLogLog(wxCommandEvent&)
{
  setLogLog(p_log->GetValue());
}

std::string MsdPanel::csvText()
{
  std::vector<MsdCurve> all = p_own;
  for (size_t i = 0; i < p_other.size(); i++)
    for (MsdCurve c : p_other[i]) { c.label += "_" + p_compareNames[i]; all.push_back(c); }
  const std::string csv = msdCsv(all, p_from, p_to);
  return p_other.empty() ? csv : comparisonColumns(csv);
}
