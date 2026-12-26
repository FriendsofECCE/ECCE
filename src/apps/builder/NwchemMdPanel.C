#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>

#include "wx/wx.h"
#include "wxgui/EnergyUnitPref.H"
#include "wxgui/ExportFileDialog.H"
#include "wx/dir.h"
#include "wx/filename.h"

#include "dsm/IPropCalculation.H"
#include "dsm/JCode.H"
#include "dsm/MdTask.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/TaskJob.H"
#include "util/EcceURL.H"
#include "util/SFile.H"

#include "NwchemMdPanel.H"
#include "XYPlotCanvas.H"

using namespace NwchemMdFiles;

IMPLEMENT_DYNAMIC_CLASS(NwchemMdPanel, PropertyPanel)

namespace {

//  More small plots than this are too small to read.
const size_t MAX_PLOTS = 16;

//  The .pmf file does not say what its coordinate is; NWChem writes
//  distances in nm and angles in radians.
const char *COORDINATE_LABEL = "Coordinate (nm; rad for an angle)";
const char *ENERGY_LABEL = "Energy (kJ/mol)";

wxString U(const std::string& s) { return wxString::FromUTF8(s.c_str()); }
std::string S(const wxString& s) { return std::string(s.utf8_str()); }

std::string folderOf(IPropCalculation *calc)
{
  const std::string url = calc->getURL().toString();
  return url.compare(0, 7, "file://") == 0 ? url.substr(7) : std::string();
}

wxArrayString localFiles(const std::string& folder)
{
  wxArrayString files;
  const wxString outputs = U(folder) + "/Outputs";
  if (wxDir::Exists(outputs)) {
    wxDir::GetAllFiles(outputs, &files, "*.prp", wxDIR_FILES);
    wxDir::GetAllFiles(outputs, &files, "*.pmf", wxDIR_FILES);
  }
  files.Sort();
  return files;
}

std::vector<EcceURL> storedFiles(TaskJob *job)
{
  std::vector<EcceURL> files;
  const JCode::CodeFileType types[] = { JCode::MD_PROPERTIES_OUTPUT, JCode::PROPERTY_OUTPUT };
  for (JCode::CodeFileType type : types)
    for (const EcceURL& url : job->getDataFiles(type)) {
      const wxString ext = wxFileName(U(url.getFilePathTail())).GetExt();
      if (ext == "prp" || ext == "pmf") files.push_back(url);
    }
  return files;
}

wxListBox *listBox(wxWindow *parent, long style)
{
  return new wxListBox(parent, wxID_ANY, wxDefaultPosition, wxSize(190, 100),
                       0, NULL, style | wxLB_ALWAYS_SB | wxLB_HSCROLL);
}

}


NwchemMdPanel::NwchemMdPanel()
  : PropertyPanel(), p_x(-1), p_plotArea(NULL), p_prpBox(NULL), p_pmfBox(NULL),
    p_kind(NULL), p_style(NULL), p_directive(NULL), p_xList(NULL), p_yList(NULL),
    p_frameList(NULL), p_xFilter(NULL), p_yFilter(NULL), p_text(NULL),
    p_logX(NULL), p_logY(NULL), p_separate(NULL)
{
}


//  Asked for every calculation that is opened, so the data server is asked
//  for its files only when the calculation is an NWChem MD one.
bool NwchemMdPanel::isRelevant(IPropCalculation *propCalc) const
{
  if (!propCalc) return false;
  const std::string folder = folderOf(propCalc);
  if (!folder.empty()) return !localFiles(folder).IsEmpty();
  MdTask *md = dynamic_cast<MdTask*>(propCalc);
  return md && md->getApplicationType() == ResourceDescriptor::AT_NWCHEMMD &&
         !storedFiles(md).empty();
}


void NwchemMdPanel::initialize()
{
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  SetSizer(top);
  const int MID = wxALIGN_CENTER_VERTICAL;

  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(new wxStaticText(this, wxID_ANY, "Plot:"), 0, MID | wxRIGHT, 4);
  p_kind = new wxChoice(this, wxID_ANY);
  row->Add(p_kind, 0, MID | wxRIGHT, 10);
  wxButton *csvButton = new wxButton(this, wxID_ANY, "Export .csv...");
  wxButton *pngButton = new wxButton(this, wxID_ANY, "Save Picture...");
  row->Add(new wxStaticText(this, wxID_ANY, "Energy unit:"), 0, MID | wxRIGHT, 4);
  wxChoice *unit = new wxChoice(this, wxID_ANY);
  EnergyUnitPref::fill(unit);
  unit->SetToolTip("The unit of the energies in every energy plot and table; the choice is "
                   "remembered.");
  unit->Bind(wxEVT_CHOICE, [unit](wxCommandEvent&) {
    EnergyUnitPref::set(EnergyUnitPref::selected(unit));
  });
  EnergyUnitPref::follow(this, [this, unit] { EnergyUnitPref::select(unit); draw(); });
  row->Add(unit, 0, MID | wxRIGHT, 10);
  row->Add(csvButton, 0, MID | wxRIGHT, 4);
  row->Add(pngButton, 0, MID);
  top->Add(row, 0, wxALL, 4);

  p_plotArea = new wxPanel(this);
  p_plotArea->SetMinSize(wxSize(240, 160));
  top->Add(p_plotArea, 1, wxEXPAND);

  p_prpBox = new wxPanel(this);
  wxBoxSizer *prp = new wxBoxSizer(wxHORIZONTAL);
  p_prpBox->SetSizer(prp);
  for (int y = 0; y < 2; ++y) {
    wxBoxSizer *col = new wxBoxSizer(wxVERTICAL);
    col->Add(new wxStaticText(p_prpBox, wxID_ANY, y ? "Y axis (one or more)" : "X axis"));
    wxListBox *list = listBox(p_prpBox, y ? wxLB_MULTIPLE : wxLB_SINGLE);
    col->Add(list, 1, wxEXPAND);
    wxBoxSizer *find = new wxBoxSizer(wxHORIZONTAL);
    find->Add(new wxStaticText(p_prpBox, wxID_ANY, "Filter:"), 0, MID | wxRIGHT, 4);
    wxTextCtrl *filter = new wxTextCtrl(p_prpBox, wxID_ANY);
    find->Add(filter, 1, MID);
    col->Add(find, 0, wxEXPAND | wxTOP, 2);
    wxCheckBox *log = new wxCheckBox(p_prpBox, wxID_ANY, "Logarithmic scale");
    col->Add(log, 0, wxTOP, 2);
    prp->Add(col, 1, wxEXPAND | wxALL, 4);
    (y ? p_yList : p_xList) = list;
    (y ? p_yFilter : p_xFilter) = filter;
    (y ? p_logY : p_logX) = log;
    filter->Bind(wxEVT_TEXT, [this, y](wxCommandEvent&) { fillList(y == 1); });
    log->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { draw(); });
  }
  wxBoxSizer *look = new wxBoxSizer(wxVERTICAL);
  look->Add(new wxStaticText(p_prpBox, wxID_ANY, "Draw as"));
  p_style = new wxChoice(p_prpBox, wxID_ANY);
  p_style->Append("Points");
  p_style->Append("Lines");
  p_style->Append("Lines and points");
  p_style->SetSelection(1);
  look->Add(p_style);
  prp->Add(look, 0, wxALL, 4);
  top->Add(p_prpBox, 0, wxEXPAND);

  p_pmfBox = new wxPanel(this);
  wxBoxSizer *pmf = new wxBoxSizer(wxHORIZONTAL);
  p_pmfBox->SetSizer(pmf);
  wxBoxSizer *left = new wxBoxSizer(wxVERTICAL);
  left->Add(new wxStaticText(p_pmfBox, wxID_ANY, "PMF directive"));
  p_directive = new wxChoice(p_pmfBox, wxID_ANY);
  left->Add(p_directive);
  p_separate = new wxCheckBox(p_pmfBox, wxID_ANY, "One plot for each frame");
  left->Add(p_separate, 0, wxTOP, 6);
  pmf->Add(left, 0, wxALL, 4);
  wxBoxSizer *right = new wxBoxSizer(wxVERTICAL);
  right->Add(new wxStaticText(p_pmfBox, wxID_ANY, "Frames"));
  p_frameList = listBox(p_pmfBox, wxLB_MULTIPLE);
  right->Add(p_frameList, 1, wxEXPAND);
  wxButton *all = new wxButton(p_pmfBox, wxID_ANY, "Select All");
  right->Add(all, 0, wxTOP, 2);
  pmf->Add(right, 1, wxEXPAND | wxALL, 4);
  top->Add(p_pmfBox, 0, wxEXPAND);

  p_text = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition,
                          wxSize(-1, 48), wxTE_MULTILINE | wxTE_READONLY);
  top->Add(p_text, 0, wxEXPAND | wxALL, 4);

  p_kind->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { showControls(); draw(); });
  p_style->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { draw(); });
  p_directive->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { draw(); });
  p_separate->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { draw(); });
  p_frameList->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) { draw(); });
  p_xList->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) {
    const int row = p_xList->GetSelection();
    if (row != wxNOT_FOUND) p_x = p_xShown[row];
    draw();
  });
  p_yList->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) { takeYSelection(); draw(); });
  all->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    for (unsigned i = 0; i < p_frameList->GetCount(); ++i) p_frameList->SetSelection(i);
    draw();
  });
  csvButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    ExportFileDialog dlg(this, "Export .csv", exportCalculation(), "nwchem-md",
                         "CSV files (*.csv)|*.csv");
    if (dlg.ShowModal() == wxID_OK && !exportCsv(dlg.GetPath(), EnergyUnitPref::get()))
      say("Could not write " + dlg.GetPath());
  });
  pngButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    ExportFileDialog dlg(this, "Save Picture", exportCalculation(), "nwchem-md",
                         "PNG files (*.png)|*.png");
    if (dlg.ShowModal() == wxID_OK && !savePng(dlg.GetPath()))
      say("Could not write " + dlg.GetPath());
  });

  refresh();
}


void NwchemMdPanel::refresh()
{
  if (!p_kind) return;
  readFiles();
  fillKinds();
  fillList(false);
  fillList(true);
  fillPmf();
  showControls();
  draw();
}


void NwchemMdPanel::readFiles()
{
  p_props = Properties();
  p_frames.clear();
  p_fileNotes.clear();
  IPropCalculation *calc = getCalculation();
  if (!calc) return;

  wxArrayString files;
  wxString scratch;
  const std::string folder = folderOf(calc);
  if (!folder.empty()) {
    files = localFiles(folder);
  } else if (TaskJob *job = dynamic_cast<TaskJob*>(calc)) {
    //  Copied from the data server, read, and removed again.
    wxBusyCursor wait;
    scratch = wxFileName::CreateTempFileName("ecce-nwchemmd-");
    wxRemoveFile(scratch);
    if (wxFileName::Mkdir(scratch, 0700))
      for (const EcceURL& url : storedFiles(job)) {
        const wxString path = scratch + "/" + U(url.getFilePathTail());
        SFile dest(S(path));
        SFile *got = job->getAnyFile(url, &dest);
        if (got != &dest) delete got;
        if (wxFileExists(path)) files.Add(path);
      }
    files.Sort();
  }

  for (const wxString& path : files) {
    if (path.EndsWith(".prp")) {
      readPrp(S(path), p_props);
      continue;
    }
    PmfFrame frame;
    std::string error;
    if (readPmf(S(path), frame, error)) p_frames.push_back(frame);
    else p_fileNotes += U(error) + "\n";
  }
  for (const std::string& note : p_props.notes) p_fileNotes += U(note) + "\n";
  if (!scratch.empty() && wxDirExists(scratch)) {
    for (const wxString& path : files) wxRemoveFile(path);
    wxFileName::Rmdir(scratch);
  }

  if (p_x < 0 || p_x >= (int)p_props.list.size() || p_y.empty() ||
      *p_y.rbegin() >= (int)p_props.list.size()) {
    p_x = std::max(0, p_props.find("Time"));
    p_y.clear();
    p_y.insert(std::max(0, p_props.find("Temperature")));
  }
  p_directives = directives(p_frames);
}


void NwchemMdPanel::fillKinds()
{
  const Kind was = kind();
  p_kinds.clear();
  p_kind->Clear();
  const std::pair<Kind, const char*> all[] = {
      { PROPERTIES, "Properties of the run" },
      { PMF_ENERGY, "PMF: energy against coordinate" },
      { PMF_COORDINATES, "PMF: distribution of the coordinate" },
      { PMF_ENERGIES, "PMF: distribution of the energy" } };
  for (const auto& k : all) {
    if (k.first == PROPERTIES ? p_props.frames() == 0 : p_frames.empty()) continue;
    p_kinds.push_back(k.first);
    p_kind->Append(k.second);
    if (k.first == was) p_kind->SetSelection((int)p_kinds.size() - 1);
  }
  if (p_kind->GetSelection() == wxNOT_FOUND && !p_kinds.empty()) p_kind->SetSelection(0);
}


void NwchemMdPanel::fillList(bool y)
{
  wxListBox *list = y ? p_yList : p_xList;
  std::vector<int>& shown = y ? p_yShown : p_xShown;
  const wxString filter = (y ? p_yFilter : p_xFilter)->GetValue().Lower();
  //  By name, as a hundred properties are looked up, not read through.
  std::vector<std::pair<wxString, int> > rows;
  for (size_t i = 0; i < p_props.list.size(); ++i) {
    const wxString label = U(p_props.list[i].label());
    if (label.Lower().Contains(filter)) rows.push_back(std::make_pair(label, (int)i));
  }
  std::sort(rows.begin(), rows.end());
  list->Clear();
  shown.clear();
  for (const auto& r : rows) {
    list->Append(r.first);
    shown.push_back(r.second);
    if (y ? p_y.count(r.second) > 0 : r.second == p_x)
      list->SetSelection((int)shown.size() - 1);
  }
}


//  A property the filter hides stays chosen.
void NwchemMdPanel::takeYSelection()
{
  for (size_t row = 0; row < p_yShown.size(); ++row) {
    if (p_yList->IsSelected((int)row)) p_y.insert(p_yShown[row]);
    else p_y.erase(p_yShown[row]);
  }
}


void NwchemMdPanel::fillPmf()
{
  const wxString was = p_directive->GetStringSelection();
  p_directive->Clear();
  for (int d : p_directives) p_directive->Append(wxString::Format("%d", d));
  if (!p_directive->SetStringSelection(was) && !p_directives.empty())
    p_directive->SetSelection(0);
  std::set<wxString> off;
  for (unsigned i = 0; i < p_frameList->GetCount(); ++i)
    if (!p_frameList->IsSelected(i)) off.insert(p_frameList->GetString(i));
  p_frameList->Clear();
  for (const PmfFrame& f : p_frames) {
    const int row = p_frameList->Append(U(f.name));
    if (!off.count(U(f.name))) p_frameList->SetSelection(row);
  }
}


void NwchemMdPanel::showControls()
{
  p_prpBox->Show(kind() == PROPERTIES);
  p_pmfBox->Show(kind() != PROPERTIES);
  Layout();
}


NwchemMdPanel::Kind NwchemMdPanel::kind() const
{
  const int row = p_kind->GetSelection();
  return row >= 0 && row < (int)p_kinds.size() ? p_kinds[row] : PROPERTIES;
}


int NwchemMdPanel::directive() const
{
  const int row = p_directive->GetSelection();
  return row >= 0 && row < (int)p_directives.size() ? p_directives[row] : 0;
}


std::vector<size_t> NwchemMdPanel::chosenFrames() const
{
  std::vector<size_t> rows;
  for (size_t i = 0; i < p_frames.size(); ++i)
    if (p_frameList->IsSelected((int)i)) rows.push_back(i);
  return rows;
}


void NwchemMdPanel::setPlots(size_t count)
{
  count = std::max<size_t>(1, count);
  if (p_plots.size() != count) {
    p_plotArea->DestroyChildren();
    p_plots.clear();
    const int cols = (int)std::ceil(std::sqrt((double)count));
    wxGridSizer *grid = new wxGridSizer(cols, 2, 2);
    for (size_t i = 0; i < count; ++i) {
      XYPlotCanvas *plot = new XYPlotCanvas(p_plotArea);
      if (count > 1) plot->SetMinSize(wxSize(80, 60));
      grid->Add(plot, 1, wxEXPAND);
      p_plots.push_back(plot);
    }
    p_plotArea->SetSizer(grid);
    p_plotArea->Layout();
  }
  for (XYPlotCanvas *plot : p_plots) {
    plot->clearCurves();
    plot->setTitle(wxEmptyString);
    plot->setXScale(XYPlotCanvas::X_LINEAR);
    plot->setYLog(false);
  }
}


void NwchemMdPanel::draw()
{
  p_columns.clear();
  if (p_kinds.empty()) {
    setPlots(1);
    say("No .prp or .pmf file with frames was found among the output files.");
  } else if (kind() == PROPERTIES) {
    drawProperties();
  } else {
    drawPmf();
  }
}


void NwchemMdPanel::drawProperties()
{
  setPlots(1);
  XYPlotCanvas *plot = p_plots[0];
  const bool logX = p_logX->GetValue(), logY = p_logY->GetValue();
  const Property& px = p_props.list[p_x];
  const EnergyUnitChoice::Unit unit = EnergyUnitPref::get();
  const EnergyUnitChoice::Shown sx = EnergyUnitChoice::shownLabel(px.label(), unit);
  plot->setXAxisLabel(U(sx.unit));
  p_columns.push_back(std::make_pair(px.label(), px.values));

  std::set<std::string> units;
  for (int i : p_y) units.insert(EnergyUnitChoice::shownAs(p_props.list[i].unit, unit).unit);
  const XYPlotCanvas::Style styles[] = { XYPlotCanvas::MARKERS, XYPlotCanvas::LINE,
                                         XYPlotCanvas::LINE_MARKERS };
  size_t left = 0;
  for (int i : p_y) {
    const Property& py = p_props.list[i];
    Column x, y;
    left += px.values.size() - usable(px.values, py.values, logX, logY, x, y);
    const EnergyUnitChoice::Shown sy = EnergyUnitChoice::shownLabel(py.label(), unit);
    for (double& v : x) v *= sx.factor;
    for (double& v : y) v *= sy.factor;
    plot->addCurve(x, y, U(units.size() > 1 ? sy.unit : py.name), -1,
                   styles[p_style->GetSelection()]);
    p_columns.push_back(std::make_pair(py.label(), py.values));
  }
  if (p_y.size() == 1)
    plot->setYAxisLabel(U(EnergyUnitChoice::shownLabel(p_props.list[*p_y.begin()].label(), unit).unit));
  else if (units.size() == 1)
    plot->setYAxisLabel(units.begin()->empty() ? wxString("Value")
                                               : "Value (" + U(*units.begin()) + ")");
  else
    plot->setYAxisLabel(p_y.empty() ? "" : "Value (units in the key)");
  plot->setShowKey(p_y.size() > 1);
  plot->setXScale(logX ? XYPlotCanvas::X_LOG : XYPlotCanvas::X_LINEAR);
  plot->setYLog(logY);

  wxString text = wxString::Format("%d frames.", (int)p_props.frames());
  if (p_y.empty()) text += " Choose at least one property for the Y axis.";
  if (left)
    text += wxString::Format(" %d points are not drawn: %s.", (int)left,
        logX || logY ? "a logarithmic scale has no zero or negative values"
                     : "the file has no number there");
  say(text);
}


void NwchemMdPanel::drawPmf()
{
  const std::vector<size_t> frames = chosenFrames();
  const bool separate = p_separate->GetValue();
  const size_t drawn = separate ? std::min(frames.size(), MAX_PLOTS) : frames.size();
  setPlots(separate ? drawn : 1);
  const Kind k = kind();
  const int d = directive();
  const EnergyUnitChoice::Shown energy = EnergyUnitChoice::shownLabel(ENERGY_LABEL, EnergyUnitPref::get());
  for (XYPlotCanvas *plot : p_plots) {
    plot->setXAxisLabel(k == PMF_ENERGIES ? U(energy.unit) : wxString(COORDINATE_LABEL));
    plot->setYAxisLabel(k == PMF_ENERGY ? U(energy.unit) : wxString("Number of records"));
    plot->setShowKey(!separate && drawn > 1);
  }
  for (size_t n = 0; n < drawn; ++n) {
    const PmfFrame& f = p_frames[frames[n]];
    const std::string name = "frame " + f.name;
    XYPlotCanvas *plot = p_plots[separate ? n : 0];
    Column x = pmfColumn(f, d, k == PMF_ENERGIES ? ENERGY : COORDINATE), y;
    if (k == PMF_ENERGY) {
      Column cx, cy;
      y = pmfColumn(f, d, ENERGY);
      usable(x, y, false, false, cx, cy);
      for (double& v : cy) v *= energy.factor;
      plot->addCurve(cx, cy, U(name), (int)n, XYPlotCanvas::MARKERS);
    } else {
      const Histogram h = histogram(x);
      Column ox, oy;
      h.outline(ox, oy);
      if (k == PMF_ENERGIES) for (double& v : ox) v *= energy.factor;
      plot->addCurve(ox, oy, U(name), (int)n, XYPlotCanvas::LINE);
      x = h.centres;
      y = h.counts;
    }
    if (separate) plot->setTitle(U(name));
    p_columns.push_back(std::make_pair(
        name + (k == PMF_ENERGIES ? std::string(" ") + ENERGY_LABEL
                                  : std::string(" ") + COORDINATE_LABEL), x));
    p_columns.push_back(std::make_pair(
        name + (k == PMF_ENERGY ? std::string(" ") + ENERGY_LABEL
                                : std::string(" number of records")), y));
  }
  wxString text = wxString::Format("PMF directive %d, %d of %d frames.", d,
                                   (int)drawn, (int)p_frames.size());
  if (frames.empty()) text += " Choose at least one frame.";
  if (drawn < frames.size())
    text += wxString::Format(" Only the first %d chosen frames get their own plot.",
                             (int)MAX_PLOTS);
  if (k != PMF_ENERGY)
    text += " Each distribution has 20 bins from its lowest to its highest value.";
  say(text);
}


void NwchemMdPanel::say(const wxString& text)
{
  p_text->ChangeValue(p_fileNotes.empty() ? text : text + "\n" + p_fileNotes);
}


bool NwchemMdPanel::exportCsv(const wxString& path, EnergyUnitChoice::Unit unit) const
{
  if (p_columns.empty()) return false;
  std::ofstream out(S(path).c_str());
  //  The columns are kept as the files have them.
  auto columns = p_columns;
  for (auto& c : columns) {
    const EnergyUnitChoice::Shown as = EnergyUnitChoice::shownLabel(c.first, unit);
    c.first = as.unit;
    for (double& v : c.second) v *= as.factor;
  }
  out << csv(columns);
  out.close();
  return !out.fail();
}


bool NwchemMdPanel::savePng(const wxString& path) const
{
  if (p_plots.empty() || p_columns.empty()) return false;
  if (!wxImage::FindHandler(wxBITMAP_TYPE_PNG)) wxImage::AddHandler(new wxPNGHandler);
  const int cols = (int)std::ceil(std::sqrt((double)p_plots.size()));
  const int rows = ((int)p_plots.size() + cols - 1) / cols;
  const wxSize cell(std::max(1200 / cols, 400), std::max(800 / rows, 300));
  wxBitmap sheet(cell.x * cols, cell.y * rows);
  wxMemoryDC to(sheet);
  to.SetBackground(*wxWHITE_BRUSH);
  to.Clear();
  for (size_t i = 0; i < p_plots.size(); ++i) {
    wxBitmap one(cell.x, cell.y);
    wxMemoryDC dc(one);
    p_plots[i]->paintOnto(dc, cell);
    to.Blit((int)(i % cols) * cell.x, (int)(i / cols) * cell.y, cell.x, cell.y, &dc, 0, 0);
  }
  to.SelectObject(wxNullBitmap);
  return sheet.SaveFile(path, wxBITMAP_TYPE_PNG);
}


std::string NwchemMdPanel::script(const std::string& line)
{
  if (!p_kind) return "failed: the panel is not open";
  std::istringstream in(line);
  std::string verb, rest;
  in >> verb;
  std::getline(in >> std::ws, rest);
  while (!rest.empty() && isspace((unsigned char)rest.back())) rest.pop_back();
  const bool on = rest == "on";

  if (verb == "csv") return exportCsv(U(rest)) ? "ok" : "failed: not written";
  if (verb == "png") return savePng(U(rest)) ? "ok" : "failed: not written";
  if (verb == "plot") {
    const char *names[] = { "properties", "energy", "coordinates", "energies" };
    size_t row = 0;
    while (row < p_kinds.size() && rest != names[p_kinds[row]]) ++row;
    if (row == p_kinds.size()) return "failed: no such plot";
    p_kind->SetSelection((int)row);
    showControls();
  } else if (verb == "x") {
    const int i = p_props.find(rest);
    if (i < 0) return "failed: no property " + rest;
    p_x = i;
    fillList(false);
  } else if (verb == "y") {
    std::set<int> chosen;
    std::istringstream names(rest);
    for (std::string name; std::getline(names, name, ';');) {
      const int i = p_props.find(name);
      if (i < 0) return "failed: no property " + name;
      chosen.insert(i);
    }
    p_y = chosen;
    fillList(true);
  } else if (verb == "logx") {
    p_logX->SetValue(on);
  } else if (verb == "logy") {
    p_logY->SetValue(on);
  } else if (verb == "style") {
    if (rest != "points" && rest != "lines" && rest != "both") return "failed: no such style";
    p_style->SetSelection(rest == "points" ? 0 : rest == "lines" ? 1 : 2);
  } else if (verb == "directive") {
    if (!p_directive->SetStringSelection(U(rest))) return "failed: no such directive";
  } else if (verb == "separate") {
    p_separate->SetValue(on);
  } else if (verb == "frames") {
    std::set<std::string> chosen;
    std::istringstream names(rest);
    for (std::string name; std::getline(names, name, ',');) chosen.insert(name);
    for (size_t i = 0; i < p_frames.size(); ++i)
      p_frameList->SetSelection((int)i, rest == "all" || chosen.count(p_frames[i].name) > 0);
  } else if (verb != "state") {
    return "failed: no such command";
  }
  draw();

  int curves = 0, points = 0;
  for (XYPlotCanvas *plot : p_plots) {
    curves += plot->curveCount();
    for (int c = 0; c < plot->curveCount(); ++c) points += plot->pointCount(c);
  }
  wxString text = p_text->GetValue();
  text.Replace("\n", " ");
  return S(wxString::Format("plots=%d curves=%d points=%d x=[%s] y=[%s] ",
                            (int)p_plots.size(), curves, points,
                            p_plots[0]->xAxisLabel(), p_plots[0]->yAxisLabel()) + text);
}
