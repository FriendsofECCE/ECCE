#include "wx/wxprec.h"
#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include <cstdlib>
#include <iterator>
#include <sstream>

#include "wxgui/WxCifPrompt.H"

using std::string;
using std::vector;

bool WxCifPrompt::askIfNeeded(wxWindow *parent, std::istream& cif,
                              string& options)
{
  if (const char *answers = getenv("ECCE_CIF_OPTIONS")) {
    options = answers;
    return true;
  }
  if (getenv("ECCE_BUILDER_SCRIPT")) return true;

  const string text((std::istreambuf_iterator<char>(cif)),
                    std::istreambuf_iterator<char>());
  cif.clear();
  cif.seekg(0, std::ios::beg);
  std::istringstream is(text);
  CifIO::Choices choices;
  if (!CifIO::choices(is, choices)) return true;    // the reader reports it
  bool ask = false;
  for (size_t a = 0; a < choices.assemblies.size(); a++)
    if (choices.assemblies[a].groups.size() > 1) ask = true;
  if (!choices.orderings.empty()) ask = true;
  if (!choices.bare.empty()) ask = true;
  if (!ask) return true;

  WxCifPrompt prompt(parent, text, choices);
  if (prompt.ShowModal() != wxID_OK) return false;
  options = prompt.options();
  return true;
}

WxCifPrompt::WxCifPrompt(wxWindow *parent, const string& cif,
                         const CifIO::Choices& choices)
  : wxDialog(parent, wxID_ANY, "ECCE CIF Reader", wxDefaultPosition,
             wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
    p_cif(cif), p_choices(choices)
{
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);

  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 6, 10);
  grid->AddGrowableCol(1);
  for (size_t a = 0; a < choices.assemblies.size(); a++) {
    const CifIO::Assembly& as = choices.assemblies[a];
    if (as.groups.size() < 2) continue;
    wxString label = as.name.empty() ? wxString("Disorder group:")
        : "Disorder group of assembly " + wxString::FromUTF8(as.name) + ":";
    grid->Add(new wxStaticText(this, wxID_ANY, label), 0,
              wxALIGN_CENTER_VERTICAL);
    wxChoice *choice = new wxChoice(this, wxID_ANY);
    for (size_t k = 0; k < as.groups.size(); k++) {
      const CifIO::Group& g = as.groups[k];
      wxString atoms;
      for (size_t i = 0; i < g.labels.size() && i < 4; i++)
        atoms += (i ? ", " : "") + wxString::FromUTF8(g.labels[i]);
      if (g.labels.size() > 4)
        atoms += wxString::Format(" and %d more", int(g.labels.size() - 4));
      choice->Append(wxString::FromUTF8(g.id) +
                     wxString::Format(" (occupancy %.2f): ", g.occupancy) + atoms);
    }
    choice->SetSelection(int(as.best));
    choice->SetToolTip("The groups are alternatives at the same place in the "
                       "crystal; one of them is kept.");
    grid->Add(choice, 1, wxEXPAND);
    p_groups.push_back(choice);
    p_assembly.push_back(a);
  }
  if (!choices.orderings.empty()) {
    grid->Add(new wxStaticText(this, wxID_ANY, "Partly occupied sites:"), 0,
              wxALIGN_CENTER_VERTICAL);
    p_order = new wxChoice(this, wxID_ANY);
    p_order->Append("Majority species at every site");
    for (size_t k = 0; k < choices.orderings.size(); k++)
      p_order->Append(wxString::FromUTF8(choices.orderings[k]));
    p_order->SetSelection(0);
    p_order->SetToolTip("An ordered cell of several unit cells in which each "
                        "site holds one of its species, lowest energy first.");
    grid->Add(p_order, 1, wxEXPAND);
  }
  top->Add(grid, 0, wxEXPAND | wxALL, 12);
  p_hydrogens = new wxPanel(this);
  top->Add(p_hydrogens, 0, wxEXPAND | wxLEFT | wxRIGHT, 12);
  fillHydrogens();
  if (!choices.orderNote.empty()) {
    wxStaticText *note = new wxStaticText(this, wxID_ANY,
                                          wxString::FromUTF8(choices.orderNote));
    note->Wrap(460);
    top->Add(note, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);
  }

  top->Add(CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0,
           wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 12);
  SetSizerAndFit(top);
  SetMinSize(GetSize());
  CentreOnParent();

  for (wxChoice *c : p_groups)
    c->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { structureChanged(); });
  if (p_order) p_order->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { structureChanged(); });
}

void WxCifPrompt::fillHydrogens()
{
  p_bare.clear();
  p_hydrogens->SetSizer(nullptr);
  p_hydrogens->DestroyChildren();
  wxBoxSizer *box = new wxBoxSizer(wxVERTICAL);
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 6, 10);
  grid->AddGrowableCol(1);
  for (const CifIO::Bare& b : p_choices.bare) {
    wxString sites;
    for (size_t i = 0; i < b.labels.size() && i < 4; i++)
      sites += (i ? ", " : "") + wxString::FromUTF8(b.labels[i]);
    if (b.labels.size() > 4)
      sites += wxString::Format(" and %d more", int(b.labels.size() - 4));
    wxString label = wxString::Format(b.atoms == 1 ? "%d oxygen atom without hydrogens"
                                                   : "%d oxygen atoms without hydrogens", b.atoms);
    if (!sites.empty()) label += " (" + sites + ")";
    grid->Add(new wxStaticText(p_hydrogens, wxID_ANY, label + ":"), 0, wxALIGN_CENTER_VERTICAL);
    wxChoice *choice = new wxChoice(p_hydrogens, wxID_ANY);
    choice->Append("Leave as in the file");
    choice->Append(wxString::Format("Water: add %d hydrogens", 2 * b.atoms));
    choice->Append(wxString::Format(b.atoms == 1 ? "Hydroxide: add %d hydrogen"
                                                 : "Hydroxide: add %d hydrogens", b.atoms));
    choice->SetSelection(0);
    choice->SetToolTip(wxString::Format("The metals around these atoms give them a valence of "
        "%.2f to %.2f. It is near 0 to 0.5 for water, near 1 for hydroxide and near 2 for "
        "an oxide ion.", b.low, b.high));
    grid->Add(choice, 1, wxEXPAND);
    p_bare.push_back(choice);
  }
  box->Add(grid, 0, wxEXPAND | wxBOTTOM, 12);
  vector<wxString> notes;
  if (!p_choices.bare.empty()) {
    wxString text = "These oxygen atoms have no hydrogen and no bond to a non-metal. "
                    "The valence that the metals give them is ";
    for (size_t i = 0; i < p_choices.bare.size(); i++)
      text += wxString::Format(i ? "; %.2f to %.2f" : "%.2f to %.2f",
                               p_choices.bare[i].low, p_choices.bare[i].high);
    notes.push_back(text + " (water: near 0 to 0.5, hydroxide: near 1).");
  }
  for (const string& d : p_choices.doubts) notes.push_back(wxString::FromUTF8(d));
  for (const wxString& text : notes) {
    wxStaticText *note = new wxStaticText(p_hydrogens, wxID_ANY, text);
    note->Wrap(460);
    box->Add(note, 0, wxBOTTOM, 12);
  }
  p_hydrogens->SetSizer(box);
}

// Another group or cell has other oxygens, so earlier answers do not carry over.
void WxCifPrompt::structureChanged()
{
  wxBusyCursor wait;
  std::istringstream is(p_cif);
  if (!CifIO::bareOxygens(is, structureOptions(), p_choices)) {
    p_choices.bare.clear();              // the import itself gives the error
    p_choices.doubts.clear();
  }
  fillHydrogens();
  SetMinSize(wxDefaultSize);
  GetSizer()->SetSizeHints(this);
}

string WxCifPrompt::disorderOption() const
{
  string out;
  for (size_t i = 0; i < p_groups.size(); i++) {
    const CifIO::Assembly& as = p_choices.assemblies[p_assembly[i]];
    out += (out.empty() ? "disorder=" : ",") +
           (as.name.empty() ? string(".") : as.name) + ":" +
           as.groups[p_groups[i]->GetSelection()].id;
  }
  return out;
}

string WxCifPrompt::structureOptions() const
{
  string out = disorderOption();
  if (p_order && p_order->GetSelection() > 0)
    out += (out.empty() ? "" : " ") + string("arrangement=") +
           std::to_string(p_order->GetSelection());
  return out;
}

string WxCifPrompt::options() const
{
  string out = structureOptions();
  string hydrogens;
  for (size_t i = 0; i < p_bare.size(); i++) {
    if (p_bare[i]->GetSelection() < 1) continue;
    const string kind = p_bare[i]->GetSelection() == 1 ? "h2o" : "oh";
    for (const string& id : p_choices.bare[i].ids)
      hydrogens += (hydrogens.empty() ? "" : ",") + id + ":" + kind;
  }
  if (!hydrogens.empty()) out += (out.empty() ? "" : " ") + string("hydrogens=") + hydrogens;
  return out;
}
