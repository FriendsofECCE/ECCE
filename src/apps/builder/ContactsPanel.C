#include <algorithm>
#include <cstdio>
#include <fstream>
#include <functional>

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/clipbrd.h>
#include <wx/dataobj.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/time.h>
#include <wx/wrapsizer.h>

#include "inv/nodes/SoSeparator.H"

#include "dsm/IPropCalculation.H"
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "viz/AtomMeasureDist.H"
#include "viz/HydrogenBondsCmd.H"
#include "viz/SGFragment.H"
#include "viz/cvSGContainer.H"
#include "wxgui/ExportFileDialog.H"
#include "wxviz/SGViewer.H"
#include "wxviz/WxVizToolFW.H"

#include "ContactsPanel.H"

using std::string;
using std::vector;

IMPLEMENT_DYNAMIC_CLASS(ContactsPanel, VizPropertyPanel)

/// Virtual: a solvated structure has thousands of hydrogen bonds, and the
/// table is made anew for every frame.
class ContactsList : public wxListCtrl
{
  public:
    ContactsList(wxWindow *parent, const vector<Contacts::Atom>& atoms,
                 const vector<Contacts::Row>& rows)
      : wxListCtrl(parent, wxID_ANY, wxDefaultPosition, wxSize(-1, 220),
                   wxLC_REPORT | wxLC_SINGLE_SEL | wxLC_VIRTUAL),
        p_atoms(atoms), p_rows(rows)
    {
      const struct { const char *head, *widest; wxListColumnFormat format; } COLUMNS[] = {
        {"Centre", "Na00000", wxLIST_FORMAT_LEFT},
        {"Partner", "O00000", wxLIST_FORMAT_LEFT},
        {"Distance (\xc3\x85; H-bond D\xc2\xb7\xc2\xb7\xc2\xb7""A)", "0.000", wxLIST_FORMAT_RIGHT},
        {"Kind", "hydrogen bond", wxLIST_FORMAT_LEFT},
        {"Angle (\xc2\xb0)", "000.0", wxLIST_FORMAT_RIGHT},
        {"Hydrogen", "H00000", wxLIST_FORMAT_LEFT},
        {"H\xc2\xb7\xc2\xb7\xc2\xb7""A (\xc3\x85)", "0.000", wxLIST_FORMAT_RIGHT},
        {"Molecule of partner", "C00H00N0O00", wxLIST_FORMAT_LEFT},
        {"Denticity", "0", wxLIST_FORMAT_RIGHT}};
      for (const auto& c : COLUMNS) {
        const wxString head = wxString::FromUTF8(c.head);
        AppendColumn(head, c.format,
                     std::max(GetTextExtent(head).x, GetTextExtent(c.widest).x) +
                     FromDIP(12));
      }
      //  The columns must not become the smallest width of the pane.
      SetMinSize(wxSize(200, 120));
    }

    virtual wxString OnGetItemText(long item, long column) const override
    {
      if (item < 0 || item >= (long)p_rows.size()) return "";
      const Contacts::Row& r = p_rows[item];
      const bool hb = r.kind == Contacts::Row::HBOND;
      switch (column) {
        case 0: return wxString::FromUTF8(Contacts::label(p_atoms, r.centre).c_str());
        case 1: return wxString::FromUTF8(Contacts::label(p_atoms, r.partner).c_str());
        case 2: return wxString::Format("%.3f", r.distance);
        case 3: return Contacts::kindName(r.kind);
        case 4: return hb ? wxString::Format("%.1f", r.angle) : wxString();
        case 5: return wxString::FromUTF8(Contacts::label(p_atoms, r.h).c_str());
        case 6: return hb ? wxString::Format("%.3f", r.distHA) : wxString();
        case 7: return wxString::FromUTF8(r.molecule.c_str());
        default: return r.denticity ? wxString::Format("%d", r.denticity) : wxString();
      }
    }

  private:
    const vector<Contacts::Atom>& p_atoms;
    const vector<Contacts::Row>& p_rows;
};


ContactsPanel::ContactsPanel()
  : VizPropertyPanel(), p_what(nullptr), p_list(nullptr), p_note(nullptr),
    p_cell(false), p_signature(0), p_centre(-1), p_computedAt(0), p_cost(0),
    p_labels(nullptr), p_measure(nullptr), p_marked(), p_filling(false),
    p_noteWidth(-1)
{
}

ContactsPanel::~ContactsPanel()
{
  clearMeasure();
}

bool ContactsPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
{
  if (!VizPropertyPanel::Create(calculation, parent, id, pos, size, style)) {
    wxFAIL_MSG( wxT("ContactsPanel creation failed") );
    return false;
  }
  SetSizer(new wxBoxSizer(wxVERTICAL));

  wxWrapSizer *bar = new wxWrapSizer(wxHORIZONTAL);
  wxBoxSizer *show = new wxBoxSizer(wxHORIZONTAL);
  show->Add(new wxStaticText(this, wxID_ANY, "Show"), 0,
            wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
  p_what = new wxChoice(this, wxID_ANY);
  p_what->Append("Metal ions and hydrogen bonds");
  p_what->Append("Metal ions");
  p_what->Append("Hydrogen bonds");
  p_what->Append("Selected atom");
  p_what->SetSelection(ALL);
  p_what->SetToolTip("Selected atom: the contacts and covalent neighbors of the atom "
                     "selected in the structure");
  show->Add(p_what, 0, wxALIGN_CENTER_VERTICAL);
  bar->Add(show, 0, wxRIGHT | wxBOTTOM, 6);
  wxButton *copy = new wxButton(this, wxID_ANY, "Copy");
  copy->SetToolTip("Copy the table with its units");
  bar->Add(copy, 0, wxRIGHT | wxBOTTOM, 6);
  wxButton *csv = new wxButton(this, wxID_ANY, "Export .csv...");
  bar->Add(csv, 0, wxBOTTOM, 6);
  GetSizer()->Add(bar, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 4);

  p_list = new ContactsList(this, p_atoms, p_rows);
  GetSizer()->Add(p_list, 1, wxEXPAND | wxLEFT | wxRIGHT, 4);
  p_note = new wxStaticText(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                            wxST_NO_AUTORESIZE);
  GetSizer()->Add(p_note, 0, wxEXPAND | wxALL, 4);

  p_what->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
    p_centre = -1;
    clearMeasure();
    compute();
  });
  copy->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (!wxTheClipboard->Open()) return;
    wxTheClipboard->SetData(new wxTextDataObject(
        wxString::FromUTF8(tableText('\t').c_str())));
    wxTheClipboard->Close();
  });
  csv->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    ExportFileDialog d(this, "Export contacts", exportCalculation(), "contacts",
                       "CSV (*.csv)|*.csv");
    if (d.ShowModal() == wxID_OK && !writeCsv(d.GetPath()))
      say("The file " + d.GetPath() + " could not be written.");
  });
  p_list->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent& e) {
    if (!p_filling) mark(e.GetIndex());
  });
  p_note->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
    e.Skip();
    if (e.GetSize().x == p_noteWidth) return;
    p_noteWidth = e.GetSize().x;
    CallAfter([this] { say(p_noteText); });
  });

  //  Stepping, playback, editing and picking all end in an idle event;
  //  no single event of the program covers the four.
  Bind(wxEVT_IDLE, [this](wxIdleEvent& e) { onIdle(); e.Skip(); });
  p_later.SetOwner(this);
  Bind(wxEVT_TIMER, [this](wxTimerEvent&) { onIdle(); }, p_later.GetId());
  return true;
}

//  The framework is connected after Create(); before that there is no structure.
SGFragment *ContactsPanel::fragment() const
{
  try {
    return getFW().getSceneGraph().getFragment();
  } catch (...) {
    return nullptr;
  }
}

bool ContactsPanel::Show(bool show)
{
  if (!show) clearMeasure();
  return VizPropertyPanel::Show(show);
}

void ContactsPanel::refresh()
{
  if (p_list && IsShownOnScreen()) compute();
}

void ContactsPanel::onIdle()
{
  if (!p_list || !IsShownOnScreen()) return;
  SGFragment *frag = fragment();
  if (!frag) return;
  bool centre = false;
  if (p_what->GetSelection() == ATOM && frag->m_atomHighLight.size() == 1 &&
      frag->m_atomHighLight[0] != p_centre) {
    //  Two atoms selected are those of a marked row: the centre stays.
    p_centre = frag->m_atomHighLight[0];
    centre = true;
  }
  size_t sig = frag->numAtoms() + 1;
  const std::hash<double> h{};
  for (size_t i = 0; i < frag->numAtoms(); i++) {
    const TAtm *a = frag->atomRef((int)i);
    const double *c = a->coordinates();
    for (int k = 0; k < 3; k++) sig = sig * 1000003u ^ h(c[k]);
    for (char s : string(a->atomicSymbol())) sig = sig * 31u + (unsigned char)s;
  }
  if (sig == p_signature && !centre) return;
  //  A large structure must not slow a playback down: the table takes at
  //  most about a fifth of the time and is right when the playback stops.
  const long rest = p_cost * 5 - (wxGetUTCTimeMillis() - p_computedAt).ToLong();
  if (!centre && p_cost > 20 && rest > 0) {
    if (!p_later.IsRunning()) p_later.StartOnce((int)rest + 1);
    return;
  }
  p_signature = sig;
  compute();
}

void ContactsPanel::compute()
{
  SGFragment *frag = fragment();
  if (!frag || !p_list) return;
  const wxLongLong start = wxGetUTCTimeMillis();
  const size_t before = p_atoms.size();
  //  The view's atoms, bonds, cell, hidden atoms and criteria: the table lists
  //  the hydrogen bonds View > Hydrogen Bonds draws.
  SGContainer *sg = &getFW().getSceneGraph();
  p_atoms = HydrogenBondsCmd::atoms(sg);
  const Contacts::HBondOptions opt = HydrogenBondsCmd::options(sg);
  p_cell = frag->getLattice() != 0;
  //  Atoms were added or deleted: a measure would join the wrong ones.
  if (p_atoms.size() != before) clearMeasure();

  const int what = p_what->GetSelection();
  p_rows.clear();
  if (what == ATOM) {
    if (p_centre >= (int)p_atoms.size()) p_centre = -1;
    p_rows = Contacts::around(p_atoms, p_centre, opt);
  } else {
    for (const Contacts::Row& r : Contacts::table(p_atoms, opt))
      if (what == ALL || (r.kind == Contacts::Row::HBOND) == (what == HBONDS))
        p_rows.push_back(r);
  }
  p_pattern.clear();
  if (what == ALL || what == METALS) p_pattern = Contacts::patternKey(p_atoms);
  fill();
  p_computedAt = wxGetUTCTimeMillis();
  p_cost = (p_computedAt - start).ToLong();
}

void ContactsPanel::fill()
{
  //  The row of the marked pair stays selected from frame to frame, wherever
  //  it is in the new table.
  p_filling = true;
  const long old = p_list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
  if (old >= 0) p_list->SetItemState(old, 0, wxLIST_STATE_SELECTED);
  p_list->SetItemCount((long)p_rows.size());
  if (p_measure)
    for (size_t i = 0; i < p_rows.size(); i++)
      if (p_rows[i].centre == p_marked.centre && p_rows[i].partner == p_marked.partner &&
          p_rows[i].h == p_marked.h) {
        p_list->SetItemState((long)i, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
        break;
      }
  p_filling = false;
  p_list->Refresh();

  size_t bonds = 0;
  for (const Contacts::Row& r : p_rows) bonds += r.kind == Contacts::Row::HBOND;
  const int what = p_what->GetSelection();
  wxString note;
  if (what == ATOM) {
    note = p_centre < 0 ? wxString("Select one atom in the structure.")
         : wxString::Format("%s: %zu contacts.",
               wxString::FromUTF8(Contacts::label(p_atoms, p_centre).c_str()),
               p_rows.size());
  } else {
    if (what != HBONDS) {
      const wxString key = wxString::FromUTF8(p_pattern.c_str());
      note = p_pattern == "no metal" ? wxString("No metal ion.")
           : key.length() > 300 ? key.Left(300) + "..." : key;
    }
    if (what != METALS)
      note += wxString::Format("%sHydrogen bonds: %zu.", note.empty() ? "" : "\n", bonds);
  }
  if (p_cell && what != HBONDS)
    note += "\nCoordination across the faces of the cell is not listed.";
  if (note != p_noteText) say(note);
}

void ContactsPanel::say(const wxString& text)
{
  const int width = p_note->GetSize().x;
  wxStaticText *note = p_note;
  p_noteText = text;
  note->SetLabel(wxControl::EscapeMnemonics(text));
  if (width > 50) note->Wrap(width);
  const int high = note->GetBestSize().y;
  if (high != note->GetSize().y) {
    note->SetMinSize(wxSize(-1, high));
    Layout();
  }
}

void ContactsPanel::mark(long row)
{
  clearMeasure();
  SGFragment *frag = fragment();
  if (!frag || row < 0 || row >= (long)p_rows.size() ||
      frag->numAtoms() != p_atoms.size()) return;
  const Contacts::Row& r = p_rows[row];
  p_marked = r;
  //  Measured as the Distance column has it: D...A for a hydrogen bond.
  const int from = r.centre;
  frag->m_bondHighLight.clear();
  frag->m_atomHighLight = {r.centre, r.partner};

  p_labels = getFW().getSceneGraph().getTopLabel();
  if (p_labels) {
    p_labels->ref();
    p_measure = new SoSeparator;
    p_measure->ref();
    p_measure->addChild(new AtomMeasureDist(frag, frag->atomRef(from),
                                            frag->atomRef(r.partner), p_measure));
    p_labels->addChild(p_measure);
  }
  publishSelection();
  getFW().getViewer().refreshRenderArea();
}

void ContactsPanel::clearMeasure()
{
  if (p_labels && p_measure) {
    const int at = p_labels->findChild(p_measure);
    if (at >= 0) p_labels->removeChild(at);
  }
  if (p_measure) p_measure->unref();
  if (p_labels) p_labels->unref();
  p_measure = nullptr;
  p_labels = nullptr;
}

string ContactsPanel::tableText(char sep) const
{
  return Contacts::text(p_atoms, p_rows, sep);
}

bool ContactsPanel::writeCsv(const wxString& path)
{
  std::ofstream out(path.fn_str(), std::ios::binary);
  out << tableText(',');
  out.close();
  return !out.fail();
}

string ContactsPanel::scriptCommand(const vector<string>& w)
{
  const string verb = w.size() > 1 ? w[1] : "";
  const long n = w.size() > 2 ? atol(w[2].c_str()) : 0;
  static const char *const CHOICES[] = {"all", "metals", "hbonds", "atom"};
  for (int i = 0; i < 4; i++)
    if (verb == CHOICES[i]) {
      p_what->SetSelection(i);
      wxCommandEvent e(wxEVT_CHOICE, p_what->GetId());
      e.SetEventObject(p_what);
      p_what->GetEventHandler()->ProcessEvent(e);
      if (i == ATOM && fragment()) {
        fragment()->m_atomHighLight.assign(1, (int)n - 1);
        publishSelection();
        onIdle();
      }
      return "ok";
    }
  if (verb == "row") {
    if (n < 1 || n > (long)p_rows.size()) return "FAIL: no row " + std::to_string(n);
    p_list->SetItemState(n - 1, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    return "ok";
  }
  if (verb == "csv" && w.size() > 2)
    return writeCsv(wxString::FromUTF8(w[2].c_str())) ? "ok" : "FAIL: not written";
  if (verb != "state") return "FAIL: contacts all|metals|hbonds|atom N|row N|csv FILE|state";
  //  As a user has it: what the last idle event put in the table.
  onIdle();
  int main = 0;
  for (int c = 0; c < 5; c++) main += p_list->GetColumnWidth(c);
  string sel;
  if (SGFragment *frag = fragment())
    for (int a : frag->m_atomHighLight) sel += (sel.empty() ? "" : ",") + std::to_string(a + 1);
  fprintf(stderr, "BUILDER: contacts rows=%zu measure=%d selected=%s main=%d list=%d\n",
          p_rows.size(), p_measure && p_labels->findChild(p_measure) >= 0 ? 1 : 0,
          sel.c_str(), main, p_list->GetClientSize().x);
  const string text = tableText('\t');
  fprintf(stderr, "%sBUILDER: contacts note %s\nBUILDER: contacts end\n", text.c_str(),
          string(p_noteText.utf8_str()).c_str());
  return "ok";
}
