#include <cmath>
#include <cstdio>
#include <set>

#include <wx/button.h>
#include <wx/listctrl.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textdlg.h>

#include "util/InvalidException.H"

#include "tdat/Fragment.H"
#include "tdat/GeomConstraint.H"
#include "tdat/GeomConstraintUse.H"
#include "tdat/GeomConstraintModel.H"
#include "tdat/GeomConstraintPick.H"
#include "tdat/GeomRestraint.H"

#include "Builder.H"
#include "GeomConstraintsPanel.H"
#include <algorithm>
#include <wx/checkbox.h>
#include <wx/spinctrl.h>
#include <wx/textctrl.h>

using std::string;
using std::vector;

namespace {
// "an Energy run", "a Geometry run": the run type names are English words.
std::string articled(const std::string& word)
{
  const bool vowel = !word.empty() && std::string("AEIOUaeiou").find(word[0]) != std::string::npos;
  return (vowel ? "an " : "a ") + word;
}


enum { ID_CONSTRAIN = wxID_HIGHEST + 700, ID_RESTRAIN, ID_FIX, ID_EDIT,
       ID_REMOVE, ID_CLEAR, ID_LIST, ID_SCAN, ID_SAVE };

const char *DASH = "\xE2\x80\x93";

string plural(int n, const char *one, const char *many)
{
  char buf[64];
  snprintf(buf, sizeof buf, "%d %s", n, n == 1 ? one : many);
  return buf;
}

// "Angle H2-N1-H3", "Fixed atom N1"
string kindOf(const GeomConstraint *c)
{
  const bool restraint = dynamic_cast<const GeomRestraint*>(c) != 0;
  const char *k[] = {"", "Fixed atom", "Bond", "Angle", "Torsion"};
  string s = k[c->getNumAtoms()];
  if (restraint) s += " (restraint)";
  return s;
}

string atomsOf(const Fragment& frag, const GeomConstraint *c)
{
  vector<TAtm*> *atoms = c->getAtoms();
  string s;
  for (size_t i = 0; i < atoms->size(); i++) {
    if (i) s += DASH;
    s += constraintAtomName(frag, (*atoms)[i]->index());
  }
  if (atoms->size() == 3)
    s += " (centre " + constraintAtomName(frag, (*atoms)[1]->index()) + ")";
  delete atoms;
  return s;
}

string valueOf(const GeomConstraint *c)
{
  char buf[64];
  if (c->getNumAtoms() == 1) return "";
  const bool length = c->getNumAtoms() == 2;
  if (length)
    snprintf(buf, sizeof buf, "%.4f \xC3\x85", c->getConstraintValue());
  else
    snprintf(buf, sizeof buf, "%.2f\xC2\xB0", c->getConstraintValue());
  string s = buf;
  if (c->getScanSteps() > 0) {
    snprintf(buf, sizeof buf, ", scan %d \xC3\x97 %g%s", c->getScanSteps(),
             c->getScanStep(), length ? " \xC3\x85" : "\xC2\xB0");
    s += buf;
  }
  return s;
}

string springOf(const GeomConstraint *c)
{
  const GeomRestraint *r = dynamic_cast<const GeomRestraint*>(c);
  if (!r) return "";
  char buf[64];
  snprintf(buf, sizeof buf, "%g", r->getRestraintValue());
  return buf;
}

}


GeomConstraintsPanel::GeomConstraintsPanel(Builder *builder)
  : wxPanel(builder, wxID_ANY), p_builder(builder)
{
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  const int pad = FromDIP(4);

  //  Two by two: four in a row are wider than the side column.
  wxGridSizer *act = new wxGridSizer(2, pad, pad);
  p_constrain = new wxButton(this, ID_CONSTRAIN, "Constrain");
  p_constrain->SetToolTip("Hold the bond, angle or torsion of the selected "
                          "atoms at its value");
  p_restrain = new wxButton(this, ID_RESTRAIN, "Restrain");
  p_restrain->SetToolTip("Pull the bond, angle or torsion of the selected "
                         "atoms towards its value with a spring");
  p_scan = new wxButton(this, ID_SCAN, "Scan...");
  p_scan->SetToolTip("Step the bond, angle or torsion of the selected atoms, "
                     "relaxing the rest");
  p_fix = new wxButton(this, ID_FIX, "Fix Atoms");
  p_fix->SetToolTip("Hold the selected atoms in place");
  act->Add(p_constrain, 0, wxEXPAND);
  act->Add(p_restrain, 0, wxEXPAND);
  act->Add(p_scan, 0, wxEXPAND);
  act->Add(p_fix, 0, wxEXPAND);
  top->Add(act, 0, wxALL | wxEXPAND, pad);

  p_list = new wxListView(this, ID_LIST, wxDefaultPosition,
                          FromDIP(wxSize(200, 90)),
                          wxLC_REPORT | wxBORDER_SUNKEN);
  p_list->AppendColumn("Constraint", wxLIST_FORMAT_LEFT, FromDIP(85));
  p_list->AppendColumn("Atoms", wxLIST_FORMAT_LEFT, FromDIP(110));
  p_list->AppendColumn("Value", wxLIST_FORMAT_LEFT, FromDIP(75));
  p_list->AppendColumn("Spring", wxLIST_FORMAT_LEFT, FromDIP(60));
  top->Add(p_list, 2, wxLEFT | wxRIGHT | wxEXPAND, pad);

  wxGridSizer *edit = new wxGridSizer(2, pad, pad);
  p_edit = new wxButton(this, ID_EDIT, "Edit Value...");
  p_remove = new wxButton(this, ID_REMOVE, "Remove");
  p_clear = new wxButton(this, ID_CLEAR, "Clear All");
  p_save = new wxButton(this, ID_SAVE, "Save");
  p_save->SetToolTip("Save the structure with its constraints");
  edit->Add(p_edit, 0, wxEXPAND);
  edit->Add(p_remove, 0, wxEXPAND);
  edit->Add(p_clear, 0, wxEXPAND);
  edit->Add(p_save, 0, wxEXPAND);
  top->Add(edit, 0, wxALL | wxEXPAND, pad);

  //  A text control scrolls by itself: a long message moves no button.
  p_text = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                          wxSize(FromDIP(200), 6 * GetCharHeight()),
                          wxTE_MULTILINE | wxTE_READONLY | wxTE_WORDWRAP);
  top->Add(p_text, 1, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, pad);

  SetSizer(top);

  Bind(wxEVT_BUTTON, &GeomConstraintsPanel::OnConstrain, this, ID_CONSTRAIN);
  Bind(wxEVT_BUTTON, &GeomConstraintsPanel::OnRestrain, this, ID_RESTRAIN);
  Bind(wxEVT_BUTTON, &GeomConstraintsPanel::OnFix, this, ID_FIX);
  Bind(wxEVT_BUTTON, &GeomConstraintsPanel::OnScan, this, ID_SCAN);
  Bind(wxEVT_BUTTON, &GeomConstraintsPanel::OnSave, this, ID_SAVE);
  Bind(wxEVT_BUTTON, &GeomConstraintsPanel::OnEdit, this, ID_EDIT);
  Bind(wxEVT_BUTTON, &GeomConstraintsPanel::OnRemove, this, ID_REMOVE);
  Bind(wxEVT_BUTTON, &GeomConstraintsPanel::OnClearAll, this, ID_CLEAR);
  Bind(wxEVT_LIST_ITEM_ACTIVATED, &GeomConstraintsPanel::OnListActivated,
       this, ID_LIST);
  Bind(wxEVT_LIST_ITEM_SELECTED, &GeomConstraintsPanel::OnListSelected,
       this, ID_LIST);
  Bind(wxEVT_LIST_ITEM_DESELECTED, &GeomConstraintsPanel::OnListSelected,
       this, ID_LIST);
  Bind(wxEVT_SHOW, &GeomConstraintsPanel::OnShow, this);
}


void GeomConstraintsPanel::refresh()
{
  p_builder->constraintsFollowStructure();
  GeomConstraintModel *model = p_builder->constraintModel(true);

  const vector<int> sel = p_builder->constraintSelection();
  const size_t n = sel.size();
  string text;
  if (!model) {
    text = "There is no structure to constrain.";
  } else if (n == 0) {
    text = "Select 2, 3 or 4 atoms in the viewer (Shift+click adds one), "
           "then press a button.";
  } else if (n == 1) {
    text = "Selected " + constraintAtomName(model->getFragment(), sel[0]) +
           ". Add a second atom for a bond, a third for an angle, a fourth "
           "for a torsion, or press Fix Atoms.";
  } else if (n <= 4) {
    GeomConstraintPick p = orderConstraintAtoms(model->getFragment(), sel);
    text = "Press Constrain to add: " + p.description;
    if (p.needsConfirm) text += "\n" + p.warning + " You will be asked to confirm.";
  } else {
    text = plural((int)n, "atom", "atoms") + " selected. A bond, angle or "
           "torsion needs 2, 3 or 4 atoms; Fix Atoms accepts any number.";
  }
  p_pickText = text;
  fillList();
  updateButtons();
  showText();
}


void GeomConstraintsPanel::showText()
{
  string text = p_statusText;
  if (!text.empty()) text += "\n";
  text += p_pickText + "\n" + noteText();
  const wxString shown = wxString::FromUTF8(text);
  if (p_text->GetValue() != shown) p_text->ChangeValue(shown);
}


string GeomConstraintsPanel::shownText() const
{
  return string(p_text->GetValue().ToUTF8());
}


string GeomConstraintsPanel::noteText() const
{
  GeomConstraintModel *model = p_builder->constraintModel(false);
  const int n = model ? model->size() : 0;
  if (n == 0) return "No constraints defined.";

  string s = plural(n, "constraint", "constraints") + " defined";
  const string code = p_builder->constraintCodeName();
  const string runtype = p_builder->constraintRunType();
  if (!code.empty() && !p_builder->constraintsSupportedByCode()) {
    s += ": " + code + " does not use geometry constraints; they are kept "
         "with the structure.";
  } else if (runtype.empty()) {
    s += ": they are saved with the calculation.";
  } else if (p_builder->constraintUse().rigidScan(runtype)) {
    s += ": a scan is a rigid scan in " + articled(runtype) + " run (nothing relaxes); "
         "held coordinates are not used. They are kept with the structure.";
  } else if (p_builder->constraintUse().usedBy(runtype)) {
    s += ": used by this calculation (run type " + runtype + ").";
    int n[4] = {0, 0, 0, 0};
    for (size_t i = 0; i < p_rows.size(); i++) {
      vector<TAtm*> *atoms = p_rows[i]->getAtoms();
      if (atoms->size() >= 1 && atoms->size() <= 4) n[atoms->size() - 1]++;
      delete atoms;
    }
    const string left = p_builder->constraintUse().leftOut(n);
    if (!left.empty())
      s += " " + code + " does not take these kinds, they are left out: " + left + ".";
  } else {
    s += ": " + p_builder->constraintUse().notUsedText(runtype) +
         ". They are kept with the structure.";
  }
  return s;
}


vector<string> GeomConstraintsPanel::rowTexts() const
{
  vector<string> rows;
  GeomConstraintModel *model = p_builder->constraintModel(false);
  if (!model) return rows;
  const Fragment& frag = model->getFragment();
  for (size_t i = 0; i < p_rows.size(); i++)
    rows.push_back(kindOf(p_rows[i]) + " | " + atomsOf(frag, p_rows[i]) +
                   " | " + valueOf(p_rows[i]) + " | " + springOf(p_rows[i]));
  return rows;
}


void GeomConstraintsPanel::fillList()
{
  p_list->DeleteAllItems();
  p_rows.clear();
  GeomConstraintModel *model = p_builder->constraintModel(false);
  if (!model) return;
  const Fragment& frag = model->getFragment();

  vector<GeomConstraint*> *groups[4] = {
      model->getAtomConstraints(), model->getBondConstraints(),
      model->getAngleConstraints(), model->getTorsionConstraints()};
  for (int g = 0; g < 4; g++) {
    for (size_t i = 0; i < groups[g]->size(); i++) {
      GeomConstraint *c = (*groups[g])[i];
      const long row = p_list->GetItemCount();
      p_list->InsertItem(row, wxString::FromUTF8(kindOf(c)));
      p_list->SetItem(row, 1, wxString::FromUTF8(atomsOf(frag, c)));
      p_list->SetItem(row, 2, wxString::FromUTF8(valueOf(c)));
      p_list->SetItem(row, 3, wxString::FromUTF8(springOf(c)));
      p_rows.push_back(c);
    }
    delete groups[g];
  }
}


void GeomConstraintsPanel::updateButtons()
{
  const bool ro = p_builder->constraintsReadOnly();
  const size_t n = p_builder->constraintSelection().size();
  p_constrain->Enable(!ro && n >= 2 && n <= 4);
  p_restrain->Enable(!ro && n >= 2 && n <= 4);
  p_scan->Enable(!ro && n >= 2 && n <= 4);
  p_fix->Enable(!ro && n >= 1);
  p_save->Enable(!ro && p_builder->constraintsUnsaved());
  const bool picked = p_list->GetSelectedItemCount() > 0;
  p_edit->Enable(!ro && p_list->GetSelectedItemCount() == 1);
  p_remove->Enable(!ro && picked);
  p_clear->Enable(!ro && !p_rows.empty());
}


void GeomConstraintsPanel::done(const string& message)
{
  p_builder->constraintsEdited();
  p_statusText = message;
  refresh();
}


string GeomConstraintsPanel::addFromSelection(bool restraint, bool ask,
                                               bool confirm)
{
  p_builder->constraintsFollowStructure();
  GeomConstraintModel *model = p_builder->constraintModel(true);
  const vector<int> sel = p_builder->constraintSelection();
  if (!model || sel.size() < 2 || sel.size() > 4)
    return "Select 2, 3 or 4 atoms in the viewer first.";

  GeomConstraintPick p = orderConstraintAtoms(model->getFragment(), sel);
  if (p.needsConfirm) {
    if (ask) {
      wxMessageDialog q(this, wxString::FromUTF8(constraintQuestion(p, restraint)),
                        "Check the atoms",
                        wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION);
      confirm = q.ShowModal() == wxID_YES;
    }
    if (!confirm) return "Not added: " + p.warning;
  }

  try {
    const bool duplicate = restraint ? model->addRestraint(p.atoms)
                                     : model->addConstraint(p.atoms);
    if (duplicate) return p.description + " is already defined.";
  } catch (InvalidException& ex) {
    return string("Not added: ") + ex.what();
  }
  return "Added " + p.description + (restraint ? " as a restraint." : ".");
}


string GeomConstraintsPanel::fixSelection()
{
  p_builder->constraintsFollowStructure();
  GeomConstraintModel *model = p_builder->constraintModel(true);
  const vector<int> sel = p_builder->constraintSelection();
  if (!model || sel.empty()) return "Select the atoms to fix in the viewer first.";
  try {
    const bool duplicate = model->fixAtoms(sel);
    string names;
    for (size_t i = 0; i < sel.size(); i++)
      names += (i ? ", " : "") + constraintAtomName(model->getFragment(), sel[i]);
    return "Fixed " + names + (duplicate ? " (some were already fixed)." : ".");
  } catch (InvalidException& ex) {
    return string("Not fixed: ") + ex.what();
  }
}


string GeomConstraintsPanel::press(const string& what, bool confirm)
{
  string msg;
  if (what == "fix") msg = fixSelection();
  else msg = addFromSelection(what == "restrain", false, confirm);
  done(msg);
  return msg;
}


string GeomConstraintsPanel::removeAtoms(const vector<int>& atoms)
{
  GeomConstraintModel *model = p_builder->constraintModel(false);
  string msg = "No constraint is defined on exactly these atoms.";
  if (model && atoms.size() >= 1 && atoms.size() <= 4) {
    vector<GeomConstraint*> *rows = atoms.size() == 1 ? model->getAtomConstraints()
        : atoms.size() == 2 ? model->getBondConstraints()
        : atoms.size() == 3 ? model->getAngleConstraints()
        : model->getTorsionConstraints();
    const GeomConstraint *hit = 0;
    for (size_t i = 0; !hit && i < rows->size(); i++) {
      vector<TAtm*> *have = (*rows)[i]->getAtoms();
      std::set<int> a, b;
      for (size_t k = 0; k < have->size(); k++) a.insert((*have)[k]->index());
      for (size_t k = 0; k < atoms.size(); k++) b.insert(atoms[k] - 1);
      delete have;
      if (a == b) hit = (*rows)[i];
    }
    delete rows;
    if (hit && model->remove(hit)) msg = "Removed 1 constraint.";
  }
  done(msg);
  return msg;
}


void GeomConstraintsPanel::OnConstrain(wxCommandEvent&)
{
  done(addFromSelection(false, true, false));
}

void GeomConstraintsPanel::OnRestrain(wxCommandEvent&)
{
  done(addFromSelection(true, true, false));
}

void GeomConstraintsPanel::OnFix(wxCommandEvent&)
{
  done(fixSelection());
}

string GeomConstraintsPanel::applyScan(GeomConstraint *c, int steps, double step)
{
  if (steps < 1 || steps > 500) return "Scan steps must be from 1 to 500.";
  if (!(step != 0.0) || !std::isfinite(step)) return "The scan step size must not be zero.";
  if (c) c->setScan(steps, step);
  return "";
}


string GeomConstraintsPanel::scanSelection(int steps, double step, bool confirm)
{
  string msg = applyScan(nullptr, steps, step);
  if (!msg.empty()) return msg;
  const vector<GeomConstraint*> before = p_rows;
  msg = addFromSelection(false, false, confirm);
  done(msg);
  for (size_t i = 0; i < p_rows.size(); i++)
    if (std::find(before.begin(), before.end(), p_rows[i]) == before.end()) {
      applyScan(p_rows[i], steps, step);
      done(msg);
      break;
    }
  return msg;
}


void GeomConstraintsPanel::OnScan(wxCommandEvent&)
{
  const vector<GeomConstraint*> before = p_rows;
  done(addFromSelection(false, true, false));
  for (size_t i = 0; i < p_rows.size(); i++)
    if (std::find(before.begin(), before.end(), p_rows[i]) == before.end()) {
      editRow((long)i, true);
      return;
    }
}

void GeomConstraintsPanel::OnSave(wxCommandEvent&)
{
  p_statusText = p_builder->saveFromConstraints() ? "Saved." : "Not saved.";
  showText();
  updateButtons();
}


void GeomConstraintsPanel::OnRemove(wxCommandEvent&)
{
  GeomConstraintModel *model = p_builder->constraintModel(false);
  if (!model) return;
  vector<GeomConstraint*> doomed;
  for (long i = p_list->GetFirstSelected(); i != -1;
       i = p_list->GetNextSelected(i))
    if (i < (long)p_rows.size()) doomed.push_back(p_rows[i]);
  for (size_t i = 0; i < doomed.size(); i++) model->remove(doomed[i]);
  done(plural((int)doomed.size(), "constraint", "constraints") + " removed.");
}


void GeomConstraintsPanel::OnClearAll(wxCommandEvent&)
{
  GeomConstraintModel *model = p_builder->constraintModel(false);
  if (!model || model->size() == 0) return;
  wxMessageDialog q(this, "Remove all constraints from this structure?",
                    "Clear All", wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION);
  if (q.ShowModal() != wxID_YES) return;
  model->clear();
  done("All constraints removed.");
}


void GeomConstraintsPanel::editRow(long row, bool scanOn)
{
  if (row < 0 || row >= (long)p_rows.size()) return;
  GeomConstraint *c = p_rows[row];
  if (c->getNumAtoms() == 1) return;
  GeomRestraint *r = dynamic_cast<GeomRestraint*>(c);

  const bool length = c->getNumAtoms() == 2;
  const wxString unit = length ? wxString::FromUTF8("Å") : wxString::FromUTF8("\xC2\xB0");
  wxDialog d(this, wxID_ANY, "Edit Value");
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 5, 8);
  wxTextCtrl *val = new wxTextCtrl(&d, wxID_ANY,
                                   wxString::Format("%g", c->getConstraintValue()));
  grid->Add(new wxStaticText(&d, wxID_ANY, length ? wxString::FromUTF8("Bond length (Å):")
                                          : wxString("Angle or torsion (degrees):")),
            0, wxALIGN_CENTER_VERTICAL);
  grid->Add(val, 0, wxEXPAND);
  wxCheckBox *scan = nullptr;
  wxSpinCtrl *steps = nullptr;
  wxTextCtrl *step = nullptr;
  if (!r) {
    scan = new wxCheckBox(&d, wxID_ANY, "Scan: step this value, relaxing the rest");
    scan->SetValue(scanOn || c->getScanSteps() > 0);
    steps = new wxSpinCtrl(&d, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                           wxSP_ARROW_KEYS, 1, 500,
                           c->getScanSteps() > 0 ? c->getScanSteps() : 10);
    step = new wxTextCtrl(&d, wxID_ANY,
                          wxString::Format("%g", c->getScanStep() != 0.0
                                           ? c->getScanStep() : (length ? 0.1 : 10.0)));
    grid->Add(scan, 0, wxALIGN_CENTER_VERTICAL);
    grid->AddSpacer(0);
    grid->Add(new wxStaticText(&d, wxID_ANY, "Steps:"), 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(steps, 0, wxEXPAND);
    grid->Add(new wxStaticText(&d, wxID_ANY, "Step size (" + unit + "):"),
              0, wxALIGN_CENTER_VERTICAL);
    grid->Add(step, 0, wxEXPAND);
    auto enable = [=](wxCommandEvent&) {
      steps->Enable(scan->GetValue());
      step->Enable(scan->GetValue());
    };
    scan->Bind(wxEVT_CHECKBOX, enable);
    steps->Enable(scan->GetValue());
    step->Enable(scan->GetValue());
  }
  top->Add(grid, 0, wxALL | wxEXPAND, 10);
  top->Add(d.CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, 10);
  d.SetSizerAndFit(top);
  if (d.ShowModal() != wxID_OK) return;
  double v;
  if (!val->GetValue().ToDouble(&v)) return;
  c->setConstraintValue(v);
  if (scan) {
    double sv = 0.0;
    if (!(scan->GetValue() && step->GetValue().ToDouble(&sv) &&
          applyScan(c, steps->GetValue(), sv).empty()))
      c->setScan(0, 0.0);
  }

  if (r) {
    wxTextEntryDialog k(this, "Spring constant:", "Edit Value",
                        wxString::Format("%g", r->getRestraintValue()));
    double kv;
    if (k.ShowModal() == wxID_OK && k.GetValue().ToDouble(&kv))
      r->setRestraintValue(kv);
  }
  done("Value changed.");
}

void GeomConstraintsPanel::OnEdit(wxCommandEvent&)
{
  editRow(p_list->GetFirstSelected());
}

void GeomConstraintsPanel::OnListActivated(wxListEvent& e)
{
  if (!p_builder->constraintsReadOnly()) editRow(e.GetIndex());
}

void GeomConstraintsPanel::OnListSelected(wxListEvent&)
{
  updateButtons();
}

//  A hidden panel is not kept up to date, so it catches up here.
void GeomConstraintsPanel::OnShow(wxShowEvent& e)
{
  e.Skip();
  if (e.IsShown()) CallAfter([this]() { if (IsShown()) refresh(); });
}
