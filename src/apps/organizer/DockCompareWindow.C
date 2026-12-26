/*
 * The Organizer's comparison view of a docking series (#1373).
 *
 * The reading is DockSeries'; this file is the table around it. What a cell
 * may claim is therefore decided once, in the library, and the window adds
 * only what a reader of a table needs: the box the series shares, the width
 * of the window the "within" column counts, and the caveat that a Vina score
 * ranks the poses of one ligand well and different ligands poorly.
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include <wx/button.h>
#include <wx/clipbrd.h>
#include <wx/filedlg.h>
#include <wx/grid.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textfile.h>

#include "DockCompareWindow.H"

using std::string;
using std::vector;

namespace {

wxString U(const string& s) { return wxString::FromUTF8(s.c_str()); }

string number(double value, int decimals)
{
  char text[40];
  snprintf(text, sizeof text, "%.*f", decimals, value);
  return text;
}

string joined(const vector<string>& v, const char *sep)
{
  string o;
  for (size_t i = 0; i < v.size(); i++) o += (i ? sep : "") + v[i];
  return o;
}

string measuredOf(const DockSeries::Row& row, const string& key)
{
  for (const auto& m : row.measured) if (m.first == key) return m.second;
  return "";
}

//  A cell that holds a comma or a quote has to survive the round trip.
string csvCell(const string& s)
{
  if (s.find_first_of(",\"\n") == string::npos) return s;
  string o = "\"";
  for (char c : s) { if (c == '"') o += '"'; o += c; }
  return o + "\"";
}

//  What stands in the way of reading this row as the others are read.
string noteOf(const DockSeries::Row& r)
{
  vector<string> marks;
  if (!r.note.empty()) marks.push_back(r.note);
  else if (!r.finished) marks.push_back(r.state);
  if (!r.sameBox) marks.push_back("a different box");
  if (r.ligandGuessed) marks.push_back("ligand guessed");
  if (r.scored && !r.contactsJudged)
    marks.push_back(r.contactNote.empty() ? string("contacts not read")
                                          : "contacts not read: " + r.contactNote);
  else if (!r.contactNote.empty()) marks.push_back(r.contactNote);
  return joined(marks, "; ");
}

}  // namespace


DockCompareWindow::DockCompareWindow(wxWindow *parent, const EcceURL& at, double window)
  : wxFrame(parent, wxID_ANY, _T("Compare Docking"), wxDefaultPosition, wxSize(1000, 600))
{
  p_report = DockSeries::compare(at, window);
  p_ok = p_report.ok;
  p_why = p_report.message;
  if (!p_ok) return;
  build();
  fill();
}


void DockCompareWindow::build()
{
  wxPanel *panel = new wxPanel(this, wxID_ANY);
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);

  p_what = new wxStaticText(panel, wxID_ANY, _T(""));
  top->Add(p_what, 0, wxLEFT | wxRIGHT | wxTOP, 8);
  p_box = new wxStaticText(panel, wxID_ANY, _T(""));
  top->Add(p_box, 0, wxLEFT | wxRIGHT | wxTOP, 8);

  wxBoxSizer *controls = new wxBoxSizer(wxHORIZONTAL);
  controls->Add(new wxStaticText(panel, wxID_ANY, _T("Count poses within")), 0,
                wxALIGN_CENTRE_VERTICAL | wxRIGHT, 4);
  p_window = new wxSpinCtrlDouble(panel, wxID_ANY, _T(""), wxDefaultPosition,
                                  wxSize(90, -1), wxSP_ARROW_KEYS, 0.1,
                                  std::max(10.0, p_report.window),
                                  p_report.window, 0.1);
  p_window->SetDigits(1);
  p_window->SetToolTip(_T("How far below the best pose a pose still counts, in kcal/mol."));
  controls->Add(p_window, 0, wxALIGN_CENTRE_VERTICAL);
  controls->Add(new wxStaticText(panel, wxID_ANY, _T("kcal/mol of the best")), 0,
                wxALIGN_CENTRE_VERTICAL | wxLEFT, 4);
  top->Add(controls, 0, wxLEFT | wxRIGHT | wxTOP, 8);

  p_grid = new wxGrid(panel, wxID_ANY);
  p_grid->CreateGrid(0, 0);
  p_grid->EnableEditing(false);
  p_grid->HideRowLabels();
  p_grid->SetColLabelSize(wxGRID_AUTOSIZE);
  top->Add(p_grid, 1, wxEXPAND | wxALL, 8);

  p_units = new wxStaticText(panel, wxID_ANY, _T(""));
  top->Add(p_units, 0, wxLEFT | wxRIGHT, 8);
  wxStaticText *caveat = new wxStaticText(panel, wxID_ANY, U(DockSeries::caveat()));
  caveat->Wrap(950);
  top->Add(caveat, 0, wxALL, 8);

  wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
  wxButton *copy = new wxButton(panel, wxID_COPY, _T("Copy table"));
  copy->SetToolTip(_T("Copy the whole table with its headings."));
  buttons->Add(copy, 0, wxRIGHT, 6);
  wxButton *saveAs = new wxButton(panel, wxID_SAVEAS, _T("Save as CSV..."));
  buttons->Add(saveAs, 0);
  buttons->AddStretchSpacer();
  wxButton *close = new wxButton(panel, wxID_CLOSE, _T("Close"));
  buttons->Add(close, 0);
  top->Add(buttons, 0, wxEXPAND | wxALL, 8);

  panel->SetSizer(top);

  copy->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (wxTheClipboard->Open()) {
      wxTheClipboard->SetData(new wxTextDataObject(U(csv())));
      wxTheClipboard->Close();
    }
  });
  saveAs->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { save(); });
  close->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Close(); });
  p_window->Bind(wxEVT_SPINCTRLDOUBLE, [this](wxSpinDoubleEvent& e) {
    string why;
    if (setWindow(e.GetValue(), why)) return;
    //  The table still counts the old window, so the control has to show it
    //  again rather than a width nothing in the table was read with.
    p_window->SetValue(p_report.window);
    wxMessageBox(U(why), _T("Compare Docking"), wxOK | wxICON_ERROR, this);
  });
  //  A heading is the only sort control: the table is read down a column.
  p_grid->Bind(wxEVT_GRID_LABEL_LEFT_CLICK, [this](wxGridEvent& e) {
    sortBy(e.GetCol());
  });
}


bool DockCompareWindow::setWindow(double kcal, string& why)
{
  if (kcal <= 0) { why = "the window has to be more than zero"; return false; }
  const DockSeries::Report again = DockSeries::compare(EcceURL(p_report.folderUrl), kcal);
  if (!again.ok) { why = again.message; return false; }
  p_report = again;
  //  The control says what the table was read with, whoever asked for it.
  if (p_window) {
    p_window->SetRange(0.1, std::max(10.0, kcal));
    p_window->SetValue(kcal);
  }
  fill();
  return true;
}


void DockCompareWindow::fill()
{
  p_head.clear();
  p_head.push_back("Ligand");
  p_head.push_back("Best (kcal/mol)");
  p_head.push_back("Within " + number(p_report.window, 1));
  p_head.push_back("Poses");
  p_head.push_back("Spread");
  p_head.push_back("Contacts");
  p_head.push_back("H-bonds");
  p_head.push_back("Salt bridges");
  p_head.push_back("Residues of the best pose");
  for (const string& m : p_report.measuredColumns) p_head.push_back(m);
  p_head.push_back("Note");

  p_order.clear();
  for (size_t i = 0; i < p_report.rows.size(); i++) p_order.push_back(i);
  //  A re-read keeps the order the reader chose, rather than throwing them
  //  back to the report's own.
  applySort();
}


//  The grid holds what the report says; the order is p_order's.
void DockCompareWindow::layoutRows()
{
  if (!p_grid) return;
  if (p_grid->GetNumberRows()) p_grid->DeleteRows(0, p_grid->GetNumberRows());
  if (p_grid->GetNumberCols()) p_grid->DeleteCols(0, p_grid->GetNumberCols());
  p_grid->AppendCols((int)p_head.size());
  p_grid->AppendRows((int)p_order.size());
  for (size_t j = 0; j < p_head.size(); j++)
    p_grid->SetColLabelValue((int)j, U(p_head[j]));

  for (size_t i = 0; i < p_order.size(); i++) {
    const DockSeries::Row& r = p_report.rows[p_order[i]];
    vector<string> cells;
    cells.push_back(r.name);
    cells.push_back(r.scored ? number(r.best, 2) : "");
    cells.push_back(r.scored ? std::to_string(r.within) : "");
    cells.push_back(std::to_string(r.poses));
    cells.push_back(r.scored ? number(r.spread, 2) : "");
    cells.push_back(r.scored ? std::to_string(r.contacts) : "");
    cells.push_back(r.scored ? std::to_string(r.hbonds) : "");
    cells.push_back(r.scored ? std::to_string(r.saltBridges) : "");
    cells.push_back(joined(r.residues, " "));
    for (const string& m : p_report.measuredColumns) cells.push_back(measuredOf(r, m));
    cells.push_back(noteOf(r));
    for (size_t j = 0; j < p_head.size() && j < cells.size(); j++) {
      p_grid->SetCellValue((int)i, (int)j, U(cells[j]));
      p_grid->SetReadOnly((int)i, (int)j);
      if (j >= 1 && j <= 7)
        p_grid->SetCellAlignment((int)i, (int)j, wxALIGN_RIGHT, wxALIGN_CENTRE);
      //  A row that is not comparable with the others is not coloured like
      //  them: a reader should see at a glance which rows carry the point.
      if (!r.scored || !r.sameBox)
        p_grid->SetCellBackgroundColour((int)i, (int)j, wxColour(245, 240, 225));
    }
  }
  p_grid->AutoSizeColumns();

  const size_t n = p_report.rows.size();
  p_what->SetLabel(U(std::to_string(n) + (n == 1 ? " ligand in " : " ligands in ") +
                     p_report.folderUrl));
  p_box->SetLabel(U(p_report.boxShared
                    ? (p_report.box.empty() ? string("search box: not recorded")
                                            : "search box: " + p_report.box)
                    : string("search box: the members do not share one -- ")
                      + p_report.message));
  p_units->SetLabel(U("affinities in kcal/mol; within = poses no more than " +
                      number(p_report.window, 1) +
                      " kcal/mol above the best; hydrogen bonds and salt bridges are "
                      "counted on the residues listed"));
  Layout();
}


void DockCompareWindow::sortBy(int column)
{
  if (column < 0 || column >= (int)p_head.size()) return;
  p_descending = (column == p_sortColumn) ? !p_descending : false;
  p_sortColumn = column;
  applySort();
}


void DockCompareWindow::applySort()
{
  const int column = p_sortColumn;
  if (column < 0 || column >= (int)p_head.size()) { layoutRows(); return; }
  const DockSeries::Report& rep = p_report;
  const int measuredAt = 9;
  const size_t measured = rep.measuredColumns.size();
  const bool numeric = column >= 1 && column <= 7;
  const bool descending = p_descending;
  std::stable_sort(p_order.begin(), p_order.end(),
      [&rep, column, numeric, descending, measuredAt, measured](size_t a, size_t b) {
    const DockSeries::Row& x = rep.rows[a];
    const DockSeries::Row& y = rep.rows[b];
    //  A ligand with no score has nothing to compare in any column but its
    //  name, so it stays at the foot of the table either way.
    if (x.scored != y.scored) return x.scored;
    if (numeric) {
      double u = 0, v = 0;
      switch (column) {
        case 1: u = x.best; v = y.best; break;
        case 2: u = x.within; v = y.within; break;
        case 3: u = x.poses; v = y.poses; break;
        case 4: u = x.spread; v = y.spread; break;
        case 5: u = x.contacts; v = y.contacts; break;
        case 6: u = x.hbonds; v = y.hbonds; break;
        case 7: u = x.saltBridges; v = y.saltBridges; break;
      }
      if (u == v) return false;
      return descending ? u > v : u < v;
    }
    string u, v;
    if (column == 0) { u = x.name; v = y.name; }
    else if (column == 8) { u = joined(x.residues, " "); v = joined(y.residues, " "); }
    else if (column >= measuredAt && column < measuredAt + (int)measured) {
      const string& key = rep.measuredColumns[column - measuredAt];
      u = measuredOf(x, key);
      v = measuredOf(y, key);
      //  A measured value is the user's own text, but a column of numbers
      //  sorts as numbers or the table is useless for the thing it is for.
      char *endU = nullptr, *endV = nullptr;
      const double nu = strtod(u.c_str(), &endU), nv = strtod(v.c_str(), &endV);
      if (!u.empty() && !v.empty() && endU && *endU == 0 && endV && *endV == 0) {
        if (nu == nv) return false;
        return descending ? nu > nv : nu < nv;
      }
    } else { u = noteOf(x); v = noteOf(y); }
    if (u == v) return false;
    return descending ? u > v : u < v;
  });
  layoutRows();
}


int DockCompareWindow::rows() const
{
  return p_grid ? p_grid->GetNumberRows() : 0;
}


string DockCompareWindow::cell(int row, int column) const
{
  if (!p_grid || row < 0 || column < 0 ||
      row >= p_grid->GetNumberRows() || column >= p_grid->GetNumberCols()) return "";
  return string(p_grid->GetCellValue(row, column).ToUTF8());
}


string DockCompareWindow::csv() const
{
  string out;
  for (size_t j = 0; j < p_head.size(); j++) out += (j ? "," : "") + csvCell(p_head[j]);
  out += "\n";
  for (int i = 0; i < rows(); i++) {
    for (size_t j = 0; j < p_head.size(); j++)
      out += (j ? "," : "") + csvCell(cell(i, (int)j));
    out += "\n";
  }
  return out;
}


string DockCompareWindow::headline() const
{
  string out;
  if (p_what) out += string(p_what->GetLabel().ToUTF8()) + "\n";
  if (p_box) out += string(p_box->GetLabel().ToUTF8()) + "\n";
  if (p_units) out += string(p_units->GetLabel().ToUTF8()) + "\n";
  out += string(DockSeries::caveat()) + "\n";
  return out;
}


void DockCompareWindow::save()
{
  wxFileDialog dlg(this, _T("Save the comparison"), _T(""), _T("docking-series.csv"),
                   _T("CSV files (*.csv)|*.csv|All files|*"),
                   wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (dlg.ShowModal() != wxID_OK) return;
  const string path(dlg.GetPath().ToUTF8());
  FILE *f = fopen(path.c_str(), "w");
  if (!f) {
    wxMessageBox(U("Cannot write " + path), _T("Compare Docking"), wxOK | wxICON_ERROR, this);
    return;
  }
  const string text = csv();
  fwrite(text.data(), 1, text.size(), f);
  fclose(f);
}
