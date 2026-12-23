#include "LatticePlaneBox.H"

#include <sstream>
#include <vector>
#include <wx/listbox.h>
#include <wx/spinctrl.h>
#include "viz/LatticePlanes.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "tdat/LatticeDef.H"

LatticePlaneBox::LatticePlaneBox(wxWindow *parent, std::function<SGContainer*()> scene,
                                 std::function<void()> changed)
  : wxPanel(parent, wxID_ANY), p_scene(scene), p_changed(changed)
{
  auto *box = new wxStaticBoxSizer(wxVERTICAL, this, "Lattice planes (h k l)");
  wxWindow *in = box->GetStaticBox();
  auto *row = new wxBoxSizer(wxHORIZONTAL);
  auto spin = [&](const char *tip) {
    auto *s = new wxSpinCtrl(in, wxID_ANY, "1", wxDefaultPosition, wxSize(62, -1),
                             wxSP_ARROW_KEYS, -30, 30, 1);
    s->SetToolTip(tip);
    row->Add(s, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    return s;
  };
  p_h = spin("h: a whole number, negative too");
  p_k = spin("k: a whole number, negative too");
  p_l = spin("l: a whole number, negative too");
  p_k->SetValue(0);
  p_l->SetValue(0);
  auto *add = new wxButton(in, wxID_ANY, "Add", wxDefaultPosition, wxSize(50, -1));
  add->SetToolTip("Draw this plane in the cell, see-through, with its edge");
  row->Add(add, 0, wxALIGN_CENTER_VERTICAL);
  box->Add(row, 0, wxALL, 2);
  p_family = new wxCheckBox(in, wxID_ANY, "Whole family (all planes through the cell)");
  p_family->SetToolTip("Off: the first plane through the cell's inside. On: every plane of the family that cuts the cell, d apart");
  box->Add(p_family, 0, wxALL, 2);
  p_list = new wxListBox(in, wxID_ANY, wxDefaultPosition, wxSize(-1, 70), 0, nullptr, wxLB_SINGLE);
  box->Add(p_list, 0, wxEXPAND | wxALL, 2);
  auto *row2 = new wxBoxSizer(wxHORIZONTAL);
  auto *rm = new wxButton(in, wxID_ANY, "Remove");
  rm->SetToolTip("Remove the selected plane");
  auto *rmAll = new wxButton(in, wxID_ANY, "Remove all");
  row2->Add(rm, 0, wxRIGHT, 4);
  row2->Add(rmAll, 0);
  box->Add(row2, 0, wxALL, 2);
  p_note = new wxTextCtrl(in, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 40),
                          wxTE_MULTILINE | wxTE_READONLY | wxNO_BORDER);
  box->Add(p_note, 0, wxEXPAND | wxALL, 2);
  SetSizer(box);

  add->Bind(wxEVT_BUTTON, &LatticePlaneBox::onAdd, this);
  rm->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    int i = p_list->GetSelection();
    if (i != wxNOT_FOUND) remove(i);
    else note("Select a plane in the list first.");
  });
  rmAll->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { removeAll(); });
  // No sync() here: the panel is not connected to the scene yet.
}

void LatticePlaneBox::note(const wxString& text) { p_note->ChangeValue(text); }

void LatticePlaneBox::sync()
{
  p_list->Clear();
  SGContainer *sg = p_scene ? p_scene() : nullptr;
  if (!sg) return;
  std::istringstream in(sg->latticePlanes()->report());
  std::string line;
  while (std::getline(in, line)) p_list->Append(wxString::FromUTF8(line.c_str()));
}

void LatticePlaneBox::onAdd(wxCommandEvent&)
{
  std::string why;
  if (!add(p_h->GetValue(), p_k->GetValue(), p_l->GetValue(), p_family->GetValue(), why))
    note(wxString::FromUTF8(why.c_str()));
}

bool LatticePlaneBox::add(int h, int k, int l, bool family, std::string& why)
{
  why.clear();
  SGContainer *sg = p_scene ? p_scene() : nullptr;
  if (!sg || !sg->getFragment() || !sg->getFragment()->getLattice()) {
    why = "This structure has no cell. Create a lattice first.";
    return false;
  }
  if (!h && !k && !l) {
    why = "(0 0 0) is not a plane: type at least one non-zero index.";
    return false;
  }
  std::vector<LatticePlanes::Spec> specs = sg->latticePlanes()->specs();
  if ((int)specs.size() >= LatticePlanes::MAX_PLANES) {
    why = "Four planes are shown at most. Remove one first.";
    return false;
  }
  LatticePlanes::Spec s;
  s.h = h; s.k = k; s.l = l; s.family = family;
  specs.push_back(s);
  sg->latticePlanes()->setVisible(true);
  sg->setLatticePlanes(specs);
  sync();
  note("");
  if (p_changed) p_changed();
  return true;
}

bool LatticePlaneBox::remove(int index)
{
  SGContainer *sg = p_scene ? p_scene() : nullptr;
  if (!sg) return false;
  std::vector<LatticePlanes::Spec> specs = sg->latticePlanes()->specs();
  if (index < 0 || index >= (int)specs.size()) return false;
  specs.erase(specs.begin() + index);
  sg->setLatticePlanes(specs);
  sync();
  if (p_changed) p_changed();
  return true;
}

void LatticePlaneBox::removeAll()
{
  SGContainer *sg = p_scene ? p_scene() : nullptr;
  if (!sg) return;
  sg->setLatticePlanes(std::vector<LatticePlanes::Spec>());
  sync();
  note("");
  if (p_changed) p_changed();
}

void LatticePlaneBox::setShown(bool on)
{
  SGContainer *sg = p_scene ? p_scene() : nullptr;
  if (!sg || sg->latticePlanes()->visible() == on) return;
  sg->latticePlanes()->setVisible(on);
  sg->setLatticePlanes(sg->latticePlanes()->specs());
  if (on) sync();
  if (p_changed) p_changed();
}
