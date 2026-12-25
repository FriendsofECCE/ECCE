#include "FragOrbDetailsDialog.H"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/filedlg.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/spinctrl.h>
#include <wx/splitter.h>
#include <wx/wrapsizer.h>
#include <wx/display.h>
#include <wx/font.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "FragOrbBox.H"
#include "FragOrbDiagram.H"
#include "XYPlotCanvas.H"
#include "wxgui/ewxGrid.H"

using std::string;
using std::vector;

namespace {
wxString U(const string& s) { return wxString::FromUTF8(s.c_str()); }
}

/** A FragOrbTable: a click on a heading sorts, pointing at a row shows its tip. */
class FragOrbGrid : public ewxGrid
{
public:
  explicit FragOrbGrid(wxWindow *parent) : ewxGrid(parent)
  {
    CreateGrid(0, 0);
    EnableEditing(false);
    SetRowLabelSize(0);
    EnableDragRowSize(false);
    Bind(wxEVT_GRID_LABEL_LEFT_CLICK, [this](wxGridEvent& e) {
      const int col = e.GetCol();
      if (col < 0) { e.Skip(); return; }
      sortBy(col, IsSortingBy(col) ? !IsSortOrderAscending() : true);
    });
    GetGridWindow()->Bind(wxEVT_MOTION, [this](wxMouseEvent& e) {
      const int row = YToRow(CalcUnscrolledPosition(e.GetPosition()).y);
      if (row != p_tipRow) {
        p_tipRow = row;
        if (row < 0 || row >= (int)p_table.rows.size() || p_table.rows[row].tip.empty()) GetGridWindow()->UnsetToolTip();
        else GetGridWindow()->SetToolTip(U(p_table.rows[row].tip));
      }
      e.Skip();
    });
  }

  void setTable(const FragOrbTable& t)
  {
    p_table = t;
    AppendCols((int)t.heads.size());
    AppendRows((int)t.rows.size());
    for (size_t c = 0; c < t.heads.size(); c++) SetColLabelValue((int)c, U(t.heads[c]));
    fill();
    AutoSizeColumns(false);
    // Room for the sorting arrow beside the heading.
    for (int c = 0; c < GetNumberCols(); c++) SetColSize(c, GetColSize(c) + 18);
    showFrontier();
  }

  /// The HOMO and LUMO in the middle: works only once the grid has its size.
  void showFrontier()
  {
    if (p_table.frontier < 0) return;
    SetGridCursor(p_table.frontier, 0);
    const int half = GetClientSize().y / std::max(1, GetDefaultRowSize()) / 2;
    MakeCellVisible(std::max(p_table.frontier - half + 1, 0), 0);
    MakeCellVisible(std::min(p_table.frontier + half - 1, GetNumberRows() - 1), 0);
  }

  void sortBy(int col, bool ascending)
  {
    std::stable_sort(p_table.rows.begin(), p_table.rows.end(),
                     [&](const FragOrbTable::Row& a, const FragOrbTable::Row& b) {
                       return ascending ? a.keys[col] < b.keys[col] : a.keys[col] > b.keys[col]; });
    p_tipRow = -1;
    fill();
    SetSortingColumn(col, ascending);
  }

private:
  void fill()
  {
    wxGridUpdateLocker lock(this);
    for (size_t r = 0; r < p_table.rows.size(); r++)
      for (size_t c = 0; c < p_table.rows[r].cells.size(); c++) {
        SetCellValue((int)r, (int)c, U(p_table.rows[r].cells[c]));
        const string& h = p_table.heads[c];
        if (h == "MO" || h == "Occupation" || h.find(" / ") != string::npos)
          SetCellAlignment((int)r, (int)c, wxALIGN_RIGHT, wxALIGN_CENTRE);
      }
  }

  FragOrbTable p_table;
  int p_tipRow = -1;
};

FragOrbDetailsDialog::FragOrbDetailsDialog(wxWindow *parent, const string& complex,
                                           const vector<string>& fragments,
                                           const vector<string>& names, const string& heading)
  : wxDialog(parent, wxID_ANY, _("Fragment orbitals"), wxDefaultPosition, wxDefaultSize,
             wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX | wxMINIMIZE_BOX),
    p_complex(complex), p_fragments(fragments), p_names(names)
{
  p_result = runFragOrb(complex, fragments);
  p_dos = runFragDos(complex, fragments);

  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxStaticText *title = new wxStaticText(this, wxID_ANY, U(heading));
  wxFont bold = title->GetFont();
  bold.SetWeight(wxFONTWEIGHT_BOLD);
  title->SetFont(bold);
  top->Add(title, 0, wxLEFT | wxRIGHT | wxTOP, 10);

  p_book = new wxNotebook(this, wxID_ANY);
  wxPanel *dpage = new wxPanel(p_book);
  wxBoxSizer *dsizer = new wxBoxSizer(wxVERTICAL);
  wxWrapSizer *controls = new wxWrapSizer(wxHORIZONTAL);
  auto labelled = [&](const wxString& label, wxWindow *w) {
    wxBoxSizer *pair = new wxBoxSizer(wxHORIZONTAL);
    pair->Add(new wxStaticText(dpage, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    pair->Add(w, 0);
    controls->Add(pair, 0, wxRIGHT | wxBOTTOM, 8);
  };
  p_occupied = new wxSpinCtrl(dpage, wxID_ANY, "4", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 99, 4);
  labelled(_("Occupied levels"), p_occupied);
  p_virtual = new wxSpinCtrl(dpage, wxID_ANY, "4", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 99, 4);
  labelled(_("Empty levels"), p_virtual);
  p_threshold = new wxSpinCtrl(dpage, wxID_ANY, "10", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 50, 10);
  labelled(wxString::FromUTF8("Line at \xE2\x89\xA5 (%)"), p_threshold);
  p_spin = new wxChoice(dpage, wxID_ANY);
  p_spin->Append(wxString::FromUTF8("\xCE\xB1 orbitals"));
  p_spin->Append(wxString::FromUTF8("\xCE\xB2 orbitals"));
  p_spin->SetSelection(0);
  controls->Add(p_spin, 0, wxRIGHT | wxBOTTOM, 8);
  auto zoomButton = [&](const wxString& label, const wxString& tip, std::function<void()> f) {
    wxButton *b = new wxButton(dpage, wxID_ANY, label);
    b->SetToolTip(tip);
    b->Bind(wxEVT_BUTTON, [f](wxCommandEvent&) { f(); });
    controls->Add(b, 0, wxRIGHT | wxBOTTOM, 8);
  };
  zoomButton(_("Zoom in"), _("Move the levels apart (or turn the mouse wheel over the diagram)"),
             [this] { p_canvas->zoomBy(1.5); });
  zoomButton(_("Zoom out"), _("Move the levels together (or turn the mouse wheel)"),
             [this] { p_canvas->zoomBy(1 / 1.5); });
  zoomButton(_("Whole diagram"), _("Show the whole diagram (or double-click it)"),
             [this] { p_canvas->showWhole(); });
  wxButton *savePng = new wxButton(dpage, wxID_ANY, _("Save PNG..."));
  controls->Add(savePng, 0, wxBOTTOM, 8);
  dsizer->Add(controls, 0, wxEXPAND | wxALL, 4);
  // The text beside the diagram, not under it: the levels need the height.
  wxSplitterWindow *split = new wxSplitterWindow(dpage, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                                 wxSP_LIVE_UPDATE | wxSP_3DSASH);
  p_canvas = new FragDiagramCanvas(split);
  wxPanel *side = new wxPanel(split);
  wxBoxSizer *ssizer = new wxBoxSizer(wxVERTICAL);
  wxStaticText *hint = new wxStaticText(side, wxID_ANY,
      _("Point at a level for its composition; click it to keep the text, click beside the levels to let go. "
        "The wheel zooms, dragging moves the diagram."));
  hint->Wrap(310);
  ssizer->Add(hint, 0, wxALL, 4);
  p_level = new wxTextCtrl(side, wxID_ANY, "", wxDefaultPosition, wxSize(200, 80),
                           wxTE_MULTILINE | wxTE_READONLY | wxTE_BESTWRAP);
  ssizer->Add(p_level, 1, wxEXPAND);
  side->SetSizer(ssizer);
  split->SetMinimumPaneSize(200);
  split->SetSashGravity(1.0);
  split->SetMinSize(wxSize(700, 260));
  split->SplitVertically(p_canvas, side, -330);
  dsizer->Add(split, 1, wxEXPAND);
  dpage->SetSizer(dsizer);
  p_book->AddPage(dpage, _("Diagram"), true);

  auto tablePage = [this](const wxString& name, const wxString& text) {
    wxPanel *page = new wxPanel(p_book);
    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
    wxStaticText *caption = new wxStaticText(page, wxID_ANY, text);
    caption->Wrap(850);
    sizer->Add(caption, 0, wxALL, 6);
    FragOrbGrid *grid = new FragOrbGrid(page);
    grid->SetMinSize(wxSize(400, 200));
    sizer->Add(grid, 1, wxEXPAND);
    page->SetSizer(sizer);
    p_book->AddPage(page, name);
    return grid;
  };
  p_mos = tablePage(_("Complex orbitals"),
      _("Each MO of the complex with the Mulliken shares of the fragment orbital (FO) levels, degenerate FOs of a "
        "fragment together, and the part outside all FOs. Point at a row for every share of 1 % or more; "
        "click a heading to sort."));
  p_fos = tablePage(_("Fragment orbitals"), _("The orbital levels of the fragments. Click a heading to sort."));

  wxPanel *spage = new wxPanel(p_book);
  wxBoxSizer *right = new wxBoxSizer(wxVERTICAL);
  p_pdos = new XYPlotCanvas(spage);
  p_pdos->SetMinSize(wxSize(400, 200));
  p_opdos = new XYPlotCanvas(spage);
  p_opdos->SetMinSize(wxSize(400, 200));
  right->Add(p_pdos, 1, wxEXPAND | wxBOTTOM, 6);
  right->Add(p_opdos, 1, wxEXPAND);
  wxStaticText *overlap = new wxStaticText(spage, wxID_ANY, "");
  right->Add(overlap, 0, wxEXPAND | wxALL, 4);
  spage->SetSizer(right);
  p_book->AddPage(spage, _("PDOS and OPDOS"));
  top->Add(p_book, 1, wxEXPAND | wxALL, 6);
  // A page has its size only when it is first shown.
  p_book->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [this, seen = std::set<int>()](wxBookCtrlEvent& e) mutable {
    e.Skip();
    if (!seen.insert(e.GetSelection()).second) return;
    wxWindow *page = p_book->GetPage(e.GetSelection());
    for (FragOrbGrid *g : {p_mos, p_fos})
      if (g->GetParent() == page) CallAfter([g] { g->showFrontier(); });
  });

  // Status in its own line, under the content and above the buttons.
  p_status = new wxStaticText(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                              wxST_ELLIPSIZE_END);
  top->Add(p_status, 0, wxLEFT | wxRIGHT, 10);

  wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
  wxButton *csv = new wxButton(this, wxID_ANY, _("Export CSV..."));
  csv->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { exportCsv(); });
  csv->Enable(p_result.ok);
  buttons->Add(csv, 0);
  buttons->AddStretchSpacer();
  buttons->Add(new wxButton(this, wxID_CLOSE, _("Close")));
  top->Add(buttons, 0, wxEXPAND | wxALL, 10);

  string status;
  if (p_result.ok) {
    p_mos->setTable(fragOrbMoTable(p_result, p_names));
    p_fos->setTable(fragOrbFoTable(p_result, p_names));
  }
  else status = "Composition: " + p_result.error;

  // A name of the CLI (its folder name) as the box shows it.
  auto shown = [this](const string& raw) {
    for (size_t k = 0; k < p_result.fragments.size() && k < p_names.size(); k++)
      if (p_result.fragments[k] == raw) return p_names[k];
    return raw;
  };
  if (p_dos.ok) {
    p_pdos->addCurve(p_dos.energy, p_dos.tdos, _("total"), (int)p_dos.sets.size(),
                     XYPlotCanvas::LINE);
    // The total in the text colour, so the fragments keep the palette's first colours.
    p_pdos->setCurveColour(0, p_pdos->palette().text);
    for (size_t s = 0; s < p_dos.sets.size(); s++)
      p_pdos->addCurve(p_dos.energy, p_dos.pdos[s], U(shown(p_dos.sets[s])), (int)s,
                       XYPlotCanvas::LINE);
    p_pdos->setTitle(_("Partial density of states (PDOS)"));
    p_pdos->setShowKey(true);
    for (size_t p = 0; p < p_dos.pairs.size(); p++) {
      string a = p_dos.pairs[p], b;
      for (size_t i = 0; i < p_dos.sets.size(); i++)
        for (size_t k = 0; k < p_dos.sets.size(); k++)
          if (i != k && a == p_dos.sets[i] + "-" + p_dos.sets[k]) {
            b = shown(p_dos.sets[i]) + " \xE2\x80\x93 " + shown(p_dos.sets[k]);
          }
      p_opdos->addCurve(p_dos.energy, p_dos.opdos[p], U(b.empty() ? a : b), (int)(p_dos.sets.size() + 1 + p),
                        XYPlotCanvas::LINE);
    }
    p_opdos->setTitle(_("Overlap population DOS (OPDOS): > 0 bonding, < 0 antibonding"));
    p_opdos->setShowKey(true);
    p_opdos->setZeroLine(true);
    for (XYPlotCanvas *c : {p_pdos, p_opdos}) {
      c->setXAxisLabel(_("Energy / eV"));
      c->setYAxisLabel(_("DOS / eV\xE2\x81\xBB\xC2\xB9"));
      c->addVLine(p_dos.fermi, _("HOMO/LUMO midpoint"));
    }
    char line[160];
    string ov;
    for (size_t p = 0; p < p_dos.pairs.size(); p++) {
      snprintf(line, sizeof line, "%.3f", p_dos.occupiedOverlap[p]);
      ov += (p ? ", " : "") + string(line);
    }
    p_overlap = "Gaussian broadening, FWHM 0.3 eV; occupied overlap population " + ov + ".";
    overlap->SetLabel(U(p_overlap));
  } else {
    p_pdos->setMessage(U("No density of states: " + p_dos.error));
    p_opdos->setMessage(U("No density of states: " + p_dos.error));
  }
  p_status->SetLabel(U(status));
  p_status->SetToolTip(U(status));
  p_status->Show(!status.empty());

  p_canvas->onLevel([this](int level, bool) { showLevel(level); });
  for (wxSpinCtrl *c : {p_occupied, p_virtual, p_threshold})
    c->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { runDiagram(); });
  p_spin->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { showDiagram(); });
  savePng->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { saveDiagramPng(); });
  runDiagram();

  SetSizerAndFit(top);
  // Wide enough for the diagram with its text, inside a 1366 x 768 screen.
  const int on = wxDisplay::GetFromWindow(parent ? parent : this);
  const wxRect screen = wxDisplay(on == wxNOT_FOUND ? 0 : on).GetClientArea();
  SetSize(std::min(1320, screen.width - 30), std::min(860, screen.height - 60));
  SetEscapeId(wxID_CLOSE);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (IsModal()) EndModal(wxID_CLOSE); else Destroy();
  }, wxID_CLOSE);
}

string FragOrbDetailsDialog::report() const
{
  std::ostringstream o;
  o << "table-lines=" << p_mos->GetNumberRows() << " pdos-curves=" << p_pdos->curveCount()
    << " opdos-curves=" << p_opdos->curveCount() << " points="
    << (p_pdos->curveCount() ? p_pdos->pointCount(0) : 0)
    << " status=" << string(p_status->GetLabel().ToUTF8()) << " " << p_overlap;
  return o.str();
}

bool FragOrbDetailsDialog::saveCsv(const string& file) const
{
  if (!p_result.ok) return false;
  std::ofstream f(file.c_str());
  f << fragOrbCsv(p_result, p_names);
  return (bool)f;
}

void FragOrbDetailsDialog::exportCsv()
{
  wxFileDialog d(this, _("Export fragment-orbital shares"), "", "fragment-orbitals.csv", "*.csv",
                 wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (d.ShowModal() != wxID_OK) return;
  saveCsv(string(d.GetPath().ToUTF8()));
}


void FragOrbDetailsDialog::runDiagram()
{
  p_diagram = runFragDiagram(p_complex, p_fragments, p_names, p_occupied->GetValue(),
                             p_virtual->GetValue(), p_threshold->GetValue() / 100.0);
  p_spin->Show(p_diagram.ok && p_diagram.channels.size() > 1);
  if (p_spin->GetSelection() >= (int)p_diagram.channels.size()) p_spin->SetSelection(0);
  p_spin->GetParent()->Layout();
  showDiagram();
}


void FragOrbDetailsDialog::showDiagram()
{
  const size_t ch = p_spin->GetSelection() < 0 ? 0 : (size_t)p_spin->GetSelection();
  p_canvas->setDiagram(p_diagram, ch, view(false));
  showLevel(-1);
}


FragDiagramView FragOrbDetailsDialog::view(bool notes) const
{
  FragDiagramView v;
  for (size_t k = 0; k < p_names.size(); k++) v.heading += (k ? " | " : "") + p_names[k];
  v.notes = notes;
  return v;
}


void FragOrbDetailsDialog::showPage(int page, double zoom)
{
  p_book->SetSelection(page);
  p_canvas->showWhole();
  p_canvas->zoomBy(zoom);
}


void FragOrbDetailsDialog::showLevel(int level)
{
  const size_t ch = p_spin->GetSelection() < 0 ? 0 : (size_t)p_spin->GetSelection();
  // Without a level: what the picture shows and the notes to it.
  p_level->SetValue(U(!p_diagram.ok ? "No diagram: " + p_diagram.error
                      : level < 0 ? fragDiagramNotes(p_diagram, ch) : fragDiagramLevelText(p_diagram, ch, level)));
}


void FragOrbDetailsDialog::saveDiagramPng()
{
  wxFileDialog d(this, _("Save the diagram"), "", "fragment-orbital-diagram.png", "*.png",
                 wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (d.ShowModal() != wxID_OK) return;
  const FragDiagramView v = view(true);
  const size_t ch = p_spin->GetSelection() < 0 ? 0 : (size_t)p_spin->GetSelection();
  saveFragDiagramPng(p_diagram, ch, v, string(d.GetPath().ToUTF8()));
}


string FragOrbDetailsDialog::diagramReport(int occupied, int virtuals, int click, const string& png)
{
  p_book->SetSelection(0);
  if (occupied > 0 || virtuals >= 0) {
    if (occupied > 0) p_occupied->SetValue(occupied);
    if (virtuals >= 0) p_virtual->SetValue(virtuals);
    runDiagram();
  }
  for (int i = 0; i < 6; i++) wxYield();
  string out = p_diagram.ok ? "ok" : "error: " + p_diagram.error;
  const size_t ch = p_spin->GetSelection() < 0 ? 0 : (size_t)p_spin->GetSelection();
  out += "\n" + p_canvas->layout().dump(p_diagram);
  if (click >= 0) {
    showLevel(click);
    out += "click " + std::to_string(click) + "\n" + string(p_level->GetValue().ToUTF8()) + "\n";
  }
  if (!png.empty()) {
    const FragDiagramView v = view(true);
    const FragDiagramLayout e = exportFragDiagram(p_diagram, ch, v);
    std::istringstream in(e.dump(p_diagram));
    for (string l; std::getline(in, l); ) out += "export " + l + "\n";
    out += saveFragDiagramPng(p_diagram, ch, v, png) ? "png saved\n" : "png failed\n";
  }
  return out;
}


string FragOrbDetailsDialog::fitReport() const
{
  // Every shown control must lie inside the window's client area.
  std::ostringstream o;
  const wxSize c = GetClientSize();
  o << "size=" << GetSize().x << "x" << GetSize().y << " min=" << GetMinSize().x << "x"
    << GetMinSize().y << " best=" << GetBestSize().x << "x" << GetBestSize().y;
  int outside = 0;
  std::function<void(const wxWindow*)> walk = [&](const wxWindow *w) {
    for (const wxWindow *k : w->GetChildren()) {
      if (!k->IsShownOnScreen() || k->IsTopLevel()) continue;
      const wxPoint p = ScreenToClient(k->GetScreenPosition());
      const wxSize s = k->GetSize();
      if (p.x < 0 || p.x + s.x > c.x + 1) {
        outside++;
        o << " outside=" << string(wxString(k->GetClassInfo()->GetClassName()).ToUTF8()) << "@" << p.x << "+" << s.x;
      }
      walk(k);
    }
  };
  walk(this);
  o << " cut=" << outside;
  return o.str();
}
