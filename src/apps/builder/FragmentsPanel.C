#include "FragmentsPanel.H"

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include "dsm/ICalculation.H"
#include "tdat/Counterpoise.H"
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

#include "Builder.H"

namespace {

const int CHARGE_RANGE = 12;
//  A solvent box has a thousand molecules; five controls each would hang.
const size_t MAX_ROWS = 40;

wxString atomCount(size_t n)
{
  return n == 1 ? wxString(_("1 atom")) : wxString::Format(_("%d atoms"), (int)n);
}

//  The nearest multiplicity the new charge allows, pointing the same way.
int follow(int multiplicity, const std::vector<int>& allowed)
{
  if (allowed.empty()) return multiplicity;
  const int m = std::abs(multiplicity);
  int best = allowed.front();
  for (int a : allowed)
    if (std::abs(a - m) < std::abs(best - m)) best = a;
  return multiplicity < 0 && best > 1 ? -best : best;
}

wxChoice *numbers(wxWindow *parent, const std::vector<int>& values, int value,
                  bool sign)
{
  wxChoice *c = new wxChoice(parent, wxID_ANY);
  for (int v : values) {
    c->Append(wxString::Format(sign && v > 0 ? "+%d" : "%d", v));
    if (v == value) c->SetSelection(c->GetCount() - 1);
  }
  return c;
}

}  // namespace


FragmentsPanel::FragmentsPanel(Builder *builder)
  : wxPanel(builder, wxID_ANY), p_builder(builder)
{
  const int pad = FromDIP(4);
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  p_new = new wxButton(this, wxID_ANY, _("Fragment from selection"));
  p_new->SetToolTip(_("Make the selected atoms a fragment"));
  p_new->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    const std::vector<int> atoms = p_builder->getSG()->getFragment()->m_atomHighLight;
    edit(_("New Fragment"), [atoms](Fragment& f, std::string& error) {
      return Counterpoise::makeFragment(f, atoms, error);
    });
  });
  top->Add(p_new, 0, wxALL, pad);
  p_table = new wxPanel(this, wxID_ANY);
  top->Add(p_table, 0, wxLEFT | wxRIGHT | wxBOTTOM, pad);
  p_text = new wxStaticText(this, wxID_ANY, "");
  top->Add(p_text, 0, wxLEFT | wxRIGHT | wxBOTTOM, pad);
  SetSizer(top);
  //  A hidden panel does not follow the structure.
  Bind(wxEVT_SHOW, [this](wxShowEvent& e) {
    e.Skip();
    if (e.IsShown()) CallAfter([this]() { if (IsShown()) refresh(); });
  });
}


std::vector<FragmentsPanel::Row> FragmentsPanel::readRows()
{
  std::vector<Row> rows;
  p_hidden = 0;
  const Fragment *frag = p_builder->getSG() ? p_builder->getSG()->getFragment() : 0;
  if (!frag) return rows;
  std::map<int, std::vector<int>> atoms = Counterpoise::members(*frag);
  const Counterpoise::States& states = frag->fragmentStates();
  //  A fragment whose atoms were deleted keeps its row, to be removed.
  for (const auto& s : states) atoms[s.first];
  for (const auto& a : atoms) {
    if (a.first <= 0) continue;
    if (rows.size() == MAX_ROWS) { ++p_hidden; continue; }
    Row r;
    r.id = a.first;
    r.atoms = a.second;
    auto s = states.find(r.id);
    if (s != states.end()) {
      r.charge = s->second.charge;
      r.multiplicity = s->second.multiplicity;
    }
    rows.push_back(r);
  }
  return rows;
}


const FragmentsPanel::Row *FragmentsPanel::row(int id) const
{
  for (const Row& r : p_rows)
    if (r.id == id) return &r;
  return 0;
}


void FragmentsPanel::refresh()
{
  std::vector<Row> rows = readRows();
  const SGFragment *frag = p_builder->getSG() ? p_builder->getSG()->getFragment() : 0;
  IPropCalculation *shown = p_builder->shownCalculation();
  const bool readOnly = shown && shown->isReadOnly();
  p_editable = frag && !readOnly;

  int multiplicity = 0;
  if (ICalculation *calc = dynamic_cast<ICalculation*>(shown))
    multiplicity = static_cast<int>(calc->spinMultiplicity());
  std::ostringstream sig;
  sig << p_editable << p_hidden;
  p_remark = frag ? Counterpoise::remarks(*frag, multiplicity) : "";
  for (Row& r : rows) {
    const int reach = std::max(CHARGE_RANGE, std::abs(r.charge));
    for (int q = -reach; q <= reach; ++q)
      if (q == r.charge || !Counterpoise::multiplicities(*frag, r.id, q, 2).empty())
        r.charges.push_back(q);
    const int m = std::abs(r.multiplicity);
    r.allowed = Counterpoise::multiplicities(*frag, r.id, r.charge, std::max(12, m));
    //  One that no longer fits (atoms were deleted) is shown, not hidden.
    if (std::find(r.allowed.begin(), r.allowed.end(), m) == r.allowed.end())
      r.allowed.insert(r.allowed.begin(), m);
    sig << ";" << r.id << " " << r.charge << " " << r.multiplicity << " "
        << r.atoms.size() << " " << r.charges.size() << " " << r.allowed.size();
  }
  if (p_hidden > 0)
    p_remark = std::string(wxString::Format(_("Only the first %d of %d fragments are listed. "),
                 (int)rows.size(), (int)(rows.size() + p_hidden)).utf8_str()) + p_remark;
  if (rows.empty())
    p_remark = readOnly
        ? _("No fragments are defined.").utf8_str().data()
        : _("Select the atoms of one part of the molecule, then make them a "
            "fragment.").utf8_str().data();
  else if (readOnly)
    p_remark += std::string(p_remark.empty() ? "" : " ") +
        _("This calculation can no longer be changed.").utf8_str().data();
  sig << "|" << p_remark << "|" << p_error;
  p_rows.swap(rows);
  if (sig.str() != p_signature) {
    p_signature = sig.str();
    build();
  }
  p_new->Enable(p_editable && !frag->m_atomHighLight.empty());
}


void FragmentsPanel::build()
{
  wxWindow *focus = FindFocus();
  const wxString focused = focus && focus->GetParent() == p_table ? focus->GetName()
                                                                  : wxString();
  p_table->DestroyChildren();
  p_table->SetSizer(0);
  if (!p_rows.empty()) {
    const int gap = FromDIP(4);
    wxFlexGridSizer *grid = new wxFlexGridSizer(5, gap, gap);
    const wxString heads[] = {_("Atoms"), _("Charge"), _("Multipl."), _("Spin down"), ""};
    for (const wxString& h : heads)
      grid->Add(new wxStaticText(p_table, wxID_ANY, h), 0, wxALIGN_CENTRE_VERTICAL);
    for (const Row& r : p_rows) {
      const int id = r.id;
      const wxString tail = wxString::Format("-%d", id);

      wxButton *atoms = new wxButton(p_table, wxID_ANY,
          wxString::Format("%d: ", id) + atomCount(r.atoms.size()),
          wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT | wxBU_LEFT);
      atoms->SetName("atoms" + tail);
      //  An exact fit leaves the text at the edge under GTK.
      atoms->SetMinSize(atoms->GetBestSize() + FromDIP(wxSize(12, 0)));
      atoms->SetToolTip(_("Select these atoms in the 3-D view"));
      atoms->Bind(wxEVT_BUTTON, [this, id](wxCommandEvent&) {
        if (const Row *r = row(id)) p_builder->selectCommand(r->atoms, std::vector<int>());
      });

      wxChoice *charge = numbers(p_table, r.charges, r.charge, true);
      charge->SetName("charge" + tail);
      charge->SetToolTip(_("Charge of this fragment"));
      charge->Enable(p_editable);
      charge->Bind(wxEVT_CHOICE, [this, id](wxCommandEvent& e) {
        const Row *r = row(id);
        const int k = e.GetSelection();
        if (!r || k < 0 || k >= (int)r->charges.size()) return;
        const int q = r->charges[k];
        const Fragment *frag = p_builder->getSG()->getFragment();
        setState(id, q, follow(r->multiplicity,
                               Counterpoise::multiplicities(*frag, id, q)));
      });

      wxChoice *mult = numbers(p_table, r.allowed, std::abs(r.multiplicity), false);
      mult->SetName("mult" + tail);
      mult->SetToolTip(_("Spin multiplicity: the number of unpaired electrons plus 1"));
      mult->Enable(p_editable);
      mult->Bind(wxEVT_CHOICE, [this, id](wxCommandEvent& e) {
        const Row *r = row(id);
        const int k = e.GetSelection();
        if (!r || k < 0 || k >= (int)r->allowed.size()) return;
        const int m = r->allowed[k];
        setState(id, r->charge, r->multiplicity < 0 && m > 1 ? -m : m);
      });

      wxCheckBox *down = new wxCheckBox(p_table, wxID_ANY, "");
      down->SetName("down" + tail);
      down->SetToolTip(_("Spin down: the unpaired electrons of this fragment "
                         "point opposite to the others"));
      down->SetValue(r.multiplicity < -1);
      down->Enable(p_editable && std::abs(r.multiplicity) > 1);
      down->Bind(wxEVT_CHECKBOX, [this, id](wxCommandEvent& e) {
        if (const Row *r = row(id))
          setState(id, r->charge, std::abs(r->multiplicity) * (e.IsChecked() ? -1 : 1));
      });

      wxButton *remove = new wxButton(p_table, wxID_ANY, wxString::FromUTF8("\xC3\x97"),
                                      wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
      remove->SetName("remove" + tail);
      remove->SetToolTip(_("Remove this fragment; its atoms stay"));
      remove->Enable(p_editable);
      remove->Bind(wxEVT_BUTTON, [this, id](wxCommandEvent&) {
        edit(_("Remove Fragment"), [id](Fragment& f, std::string&) {
          return Counterpoise::removeFragment(f, id);
        });
      });

      grid->Add(atoms, 0, wxEXPAND);
      grid->Add(charge, 0, wxALIGN_CENTRE_VERTICAL);
      grid->Add(mult, 0, wxALIGN_CENTRE_VERTICAL);
      grid->Add(down, 0, wxALIGN_CENTRE);
      grid->Add(remove, 0, wxALIGN_CENTRE_VERTICAL);
    }
    p_table->SetSizer(grid);
  }
  p_table->Show(!p_rows.empty());
  fit();
  //  The rows are new windows: the keyboard stays where it was.
  if (!focused.empty())
    if (wxWindow *w = FindWindowByName(focused, p_table)) w->SetFocus();
}


void FragmentsPanel::fit()
{
  p_shown = p_error.empty() ? p_remark : p_error;
  p_text->SetLabel(wxString::FromUTF8(p_shown.c_str()));
  //  Not at the panel's own width: the column is as wide as its widest
  //  content, so it would grow by the scroll bar at every change.
  const int rows = p_table->GetSizer() ? p_table->GetSizer()->GetMinSize().x : 0;
  p_text->Wrap(std::max(FromDIP(240), rows));
  p_text->Show(!p_shown.empty());

  //  The Builder puts a tool's controls in a scrolled window.
  wxWindow *holder = p_table->GetParent();
  holder->InvalidateBestSize();
  holder->Layout();
  if (wxScrolledWindow *scroll = dynamic_cast<wxScrolledWindow*>(holder)) scroll->FitInside();
  const int width = holder->GetSizer() ? holder->GetSizer()->GetMinSize().x : 0;
  if (width != p_width) {
    p_width = width;
    if (p_onResize) CallAfter([this]() { if (p_onResize) p_onResize(); });
  }
}


void FragmentsPanel::edit(const wxString& name,
                        const std::function<bool(Fragment&, std::string&)>& change)
{
  //  Later: the edit builds the rows again, and with them the control whose
  //  event this is.
  const std::string label(name.utf8_str());
  CallAfter([this, label, change]() {
    std::string error;
    p_builder->editFragments(label, change, error);
    p_error = error;
    refresh();
    p_error.clear();
  });
}


void FragmentsPanel::setState(int id, int charge, int multiplicity)
{
  edit(_("Fragment Charge and Spin"),
       [id, charge, multiplicity](Fragment& f, std::string& error) {
    return Counterpoise::setState(f, id, charge, multiplicity, error);
  });
}


wxWindow *FragmentsPanel::control(const std::string& name) const
{
  if (name == "new") return p_new;
  return FindWindowByName(wxString::FromUTF8(name.c_str()), p_table);
}


bool FragmentsPanel::press(const std::string& name, int value)
{
  wxWindow *w = control(name);
  if (!w || !w->IsEnabled()) return false;
  wxEventType type = wxEVT_BUTTON;
  int sent = 0;
  if (wxChoice *c = dynamic_cast<wxChoice*>(w)) {
    sent = wxNOT_FOUND;
    for (unsigned i = 0; i < c->GetCount(); ++i)
      if (atoi(c->GetString(i).utf8_str()) == value) sent = i;
    if (sent == wxNOT_FOUND) return false;
    c->SetSelection(sent);
    type = wxEVT_CHOICE;
  } else if (wxCheckBox *b = dynamic_cast<wxCheckBox*>(w)) {
    b->SetValue(value != 0);
    sent = value != 0;
    type = wxEVT_CHECKBOX;
  }
  w->SetFocus();
  wxCommandEvent e(type, w->GetId());
  e.SetEventObject(w);
  e.SetInt(sent);
  return w->GetEventHandler()->ProcessEvent(e);
}


std::string FragmentsPanel::state() const
{
  std::ostringstream out;
  out << "shown=" << IsShown() << " new=" << p_new->IsEnabled()
      << " editable=" << p_editable;
  for (const Row& r : p_rows) {
    const std::string tail = "-" + std::to_string(r.id);
    out << " [" << r.id << ": " << r.atoms.size() << " atoms charge " << r.charge
        << " mult " << r.multiplicity;
    if (wxWindow *down = control("down" + tail)) out << " down=" << down->IsEnabled();
    out << "]";
  }
  //  Rows wider than the room there is.
  const int need = p_rows.empty() ? 0 : p_table->GetPosition().x +
                                        p_table->GetSizer()->GetMinSize().x;
  out << " cut=" << std::max(0, need - p_table->GetParent()->GetClientSize().x)
      << " text=" << p_shown;
  return out.str();
}
