/// Build > Rotamers (#643): the end groups of tdat/Rotamers.H turned, each
/// start relaxed with xtb (StartsRun.H), or without it with the force field of
/// Clean.
/// Build > Complete Shell with Water: the window for tdat/WaterShell.H.

#include <algorithm>
#include <cstdio>
#include <memory>

#include <wx/checklst.h>
#include <wx/utils.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>

#include "util/EcceException.H"

#include "tdat/BondOrderRule.H"
#include "tdat/ForceField.H"
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "tdat/UFFDesc.H"
#include "tdat/WaterShell.H"
#include "viz/PlaceAtomsCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "viz/WaterShellCmd.H"
#include "wxgui/WxHelpViewer.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxDialog.H"

#include "dsm/ICalculation.H"

#include "Builder.H"
#include "StartsRun.H"

using rotamers::Rotamer;
using startsrun::Progress;

namespace {

const int MOST_STARTS = 40;       // of a second or so each

void relaxWithForceField(const Fragment& drawn, const rotamers::Coords& start,
                         Rotamer& r)
{
  Fragment frag(drawn);
  frag.coordinates(start[0].data(), start.size());
  std::unique_ptr<vector<TBond*> > bonds(frag.bonds());
  vector<string> elements;
  for (size_t i = 0; i < frag.numAtoms(); i++)
    elements.push_back(frag.atomRef(i)->atomicSymbol());
  vector<std::pair<int,int> > pairs;
  vector<TBond*> used;
  for (TBond *b : *bonds) {
    if (b->order() < 1.0) continue;
    pairs.push_back(std::make_pair(b->atom1()->index(), b->atom2()->index()));
    used.push_back(b);
  }
  const BondOrderRule::Result orders = BondOrderRule::perceive(elements, pairs);
  for (size_t i = 0; i < used.size(); i++) used[i]->order(orders.orders[i]);
  UFFDesc desc;
  ForceField field(&frag, &desc);
  field.optimize(200, 1.e-4, 10.0);
  bool cancelled = false;
  r.energy = 4.184 * field.energy(cancelled, field.coordinates());
  for (size_t i = 0; i < frag.numAtoms(); i++) {
    const double *c = frag.atomRef(i)->coordinates();
    r.xyz.push_back(rotamers::Vec{{c[0], c[1], c[2]}});
  }
}

} // namespace

bool Builder::rotamerMolecule(rotamers::Molecule& mol, string& message)
{
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  if (!frag || frag->numAtoms() < 4) { message = "Draw a molecule first."; return false; }
  if (frag->getLattice()) {
    message = "Rotamers are for single molecules; this structure is periodic.";
    return false;
  }
  for (size_t i = 0; i < frag->numAtoms(); i++) {
    TAtm *a = frag->atomRef(i);
    if (a->atomicSymbol() == "Nub" || a->atomicNumber() < 1) {
      message = "Some atoms still have open bonds or are dummies. Add the hydrogens first.";
      return false;
    }
    const double *c = a->coordinates();
    mol.symbols.push_back(a->atomicSymbol());
    mol.xyz.push_back(rotamers::Vec{{c[0], c[1], c[2]}});
  }
  std::unique_ptr<vector<TBond*> > bonds(frag->bonds());
  for (TBond *b : *bonds)
    if (b->order() >= 1.0)
      mol.bonds.push_back(std::make_pair(b->atom1()->index(), b->atom2()->index()));
  return true;
}

int Builder::unpairedElectrons(int electrons)
{
  if (ICalculation *calc = dynamic_cast<ICalculation*>(p_calculation)) {
    const int set = (int)calc->spinMultiplicity() - 1;
    if (set > 0 && set <= electrons && set % 2 == electrons % 2) return set;
  }
  return electrons % 2;
}

vector<Rotamer> Builder::findRotamers(const rotamers::Molecule& mol,
                                      const vector<rotamers::Group>& groups,
                                      bool forceField, wxWindow *parent,
                                      string& message)
{
  vector<Rotamer> found;
  const rotamers::Starts starts = rotamers::makeStarts(mol, groups, MOST_STARTS);
  if (starts.xyz.empty()) {
    message = "In every combination atoms come too close to each other.";
    return found;
  }
  SGFragment *frag = getSG()->getFragment();
  const string xtb = forceField ? string() : startsrun::xtbHere();
  string method;
  bool stopped = false;
  wxWindowDisabler disabler;
  Progress progress(parent, _("Rotamers"), (int)starts.xyz.size());
  if (!xtb.empty())
    stopped = !startsrun::relaxStarts(xtb, mol, starts.xyz, frag->charge(),
        unpairedElectrons(frag->numElectrons()), false, progress, found, method);
  if (found.empty() && !stopped) {
    method = xtb.empty() ? "ECCE's own force field"
                         : "ECCE's own force field, because xtb gave no result";
    method += ". It has no hydrogen bonds, so the order is only a rough guide";
    if (xtb.empty() && !forceField) method += "; install xtb for a better one";
    for (size_t i = 0; i < starts.xyz.size() && !stopped; i++) {
      progress.at((int)i);
      stopped = progress.cancelled();
      if (stopped) break;
      Rotamer r;
      try { relaxWithForceField(*frag, starts.xyz[i], r); }
      catch (EcceException&) { continue; }
      found.push_back(r);
    }
  }
  const size_t relaxed = found.size();
  found = rotamers::rank(mol, groups, found);
  message = "Optimised with " + method + ". " + std::to_string(relaxed) + " of " +
            std::to_string(starts.xyz.size()) + " starts optimised, " +
            std::to_string(found.size()) + " different.";
  if (starts.clashing)
    message += " " + std::to_string(starts.clashing) + " left out: atoms too close.";
  if (starts.limited)
    message += " Not all combinations were tried; tick fewer groups to try the rest.";
  if (stopped) message += " Stopped before the end.";
  fprintf(stderr, "BUILDER: rotamers starts=%d optimised=%d different=%d method=%s\n",
          (int)starts.xyz.size(), (int)relaxed, (int)found.size(),
          method.substr(0, method.find_first_of(",.")).c_str());
  for (const Rotamer& r : found)
    fprintf(stderr, "BUILDER: rotamer %.1f kJ/mol %s\n", r.energy,
            rotamers::describe(groups, r).c_str());
  return found;
}

bool Builder::useRotamer(const Rotamer& rotamer)
{
  PlaceAtomsCmd *cmd = new PlaceAtomsCmd("Rotamer", getSG(), rotamer.xyz);
  return execute(cmd);
}

void Builder::OnRotamers(wxCommandEvent&)
{
  rotamers::Molecule mol;
  string message;
  vector<rotamers::Group> groups;
  if (rotamerMolecule(mol, message)) {
    groups = rotamers::findGroups(mol);
    if (groups.empty())
      message = "No OH, SH, NH2, OCH3 or similar end group that can turn was found.";
  }
  if (groups.empty()) {
    wxMessageBox(wxString::FromUTF8(message.c_str()), _("Rotamers"),
                 wxOK | wxICON_INFORMATION, this);
    return;
  }

  wxCheckListBox *turned = 0;
  vector<Rotamer> found;
  const int row = startsrun::choose(this, _("Rotamers"), _("Find Rotamers"),
                                    "BuilderRotamers",
    [&](wxWindow *dlg, wxSizer *top) {
      top->Add(new wxStaticText(dlg, wxID_ANY, _("End groups to turn:")), 0,
               wxLEFT | wxRIGHT | wxTOP, 8);
      wxArrayString names;
      for (const rotamers::Group& g : groups) names.Add(wxString::FromUTF8(g.name.c_str()));
      turned = new wxCheckListBox(dlg, wxID_ANY, wxDefaultPosition, wxSize(460, 110), names);
      for (size_t i = 0; i < groups.size(); i++) turned->Check(i, true);
      top->Add(turned, 1, wxALL | wxEXPAND, 8);
    },
    [&](wxWindow *dlg, string& text) {
      vector<rotamers::Group> chosen;
      for (size_t i = 0; i < groups.size(); i++)
        if (turned->IsChecked(i)) chosen.push_back(groups[i]);
      text = "Tick at least one group.";
      found.clear();
      if (!chosen.empty()) found = findRotamers(mol, chosen, false, dlg, text);
      vector<string> lines;
      for (const Rotamer& r : found)
        lines.push_back(startsrun::energyText(r.energy) + rotamers::describe(chosen, r));
      return lines;
    });
  if (row >= 0 && row < (int)found.size()) useRotamer(found[row]);
}

int Builder::shellIon()
{
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  if (!frag) return -1;
  int selected = -1, only = -1, chosen = 0, all = 0;
  for (size_t i = 0; i < frag->numAtoms(); i++)
    if (watershell::isMetal(frag->atomRef(i)->atomicSymbol())) { only = (int)i; all++; }
  for (int i : frag->m_atomHighLight)
    if (i >= 0 && i < (int)frag->numAtoms() &&
        watershell::isMetal(frag->atomRef(i)->atomicSymbol())) { selected = i; chosen++; }
  return chosen == 1 ? selected : all == 1 ? only : -1;
}

int Builder::shellDonors(int ion)
{
  SGFragment *frag = getSG()->getFragment();
  vector<string> symbols;
  vector<watershell::Vec> xyz;
  for (size_t i = 0; i < frag->numAtoms(); i++) {
    const double *c = frag->atomRef(i)->coordinates();
    symbols.push_back(frag->atomRef(i)->atomicSymbol());
    xyz.push_back(watershell::Vec{{c[0], c[1], c[2]}});
  }
  vector<std::pair<int,int> > pairs;
  std::unique_ptr<vector<TBond*> > bonds(frag->bonds());
  for (TBond *b : *bonds)
    pairs.push_back(std::make_pair(b->atom1()->index(), b->atom2()->index()));
  return (int)watershell::donors(symbols, xyz, pairs, ion).size();
}

bool Builder::completeShell(int ion, int waters, double distance, string& message)
{
  const string symbol = getSG()->getFragment()->atomRef(ion)->atomicSymbol();
  if (distance <= 0) distance = watershell::usualDistance(symbol);
  const int donors = shellDonors(ion);
  WaterShellCmd *cmd = new WaterShellCmd("Complete Shell", getSG(), ion, waters,
                                         distance);
  if (!execute(cmd)) { message = "the structure was not changed"; return false; }
  const bool tight = cmd->tight();
  if (tight)
    message = "A water comes close to another atom: there is little room for " +
              std::to_string(waters) + " more. Look at the structure, use Clean, "
              "or undo and add fewer.";
  fprintf(stderr, "BUILDER: watershell ion=%d donors=%d waters=%d distance=%.3f atoms=%d%s\n",
          ion + 1, donors, waters, distance,
          (int)getSG()->getFragment()->numAtoms(), tight ? " tight" : "");
  return true;
}

void Builder::OnWaterShell(wxCommandEvent&)
{
  const int ion = shellIon();
  if (ion < 0) {
    wxMessageBox(_("Select the metal ion first."), _("Complete Shell with Water"),
                 wxOK | wxICON_INFORMATION, this);
    return;
  }
  const string symbol = getSG()->getFragment()->atomRef(ion)->atomicSymbol();
  const int donors = shellDonors(ion);
  ewxDialog dlg(this, wxID_ANY, _("Complete Shell with Water"));
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  top->Add(new wxStaticText(&dlg, wxID_ANY,
      wxString::Format(_("%s%d has %d donor atoms."), symbol.c_str(), ion + 1, donors)),
      0, wxALL, 8);
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 6, 6);
  wxSpinCtrl *count = new wxSpinCtrl(&dlg, wxID_ANY, "", wxDefaultPosition,
      wxDefaultSize, wxSP_ARROW_KEYS, 1, 12, std::max(1, 6 - donors));
  wxSpinCtrlDouble *length = new wxSpinCtrlDouble(&dlg, wxID_ANY, "",
      wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1.0, 5.0,
      watershell::usualDistance(symbol), 0.01);
  length->SetDigits(2);
  grid->Add(new wxStaticText(&dlg, wxID_ANY, _("Waters:")), 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(count);
  grid->Add(new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8("Distance (\xC3\x85):")),
            0, wxALIGN_CENTER_VERTICAL);
  grid->Add(length);
  top->Add(grid, 0, wxLEFT | wxRIGHT, 8);
  top->Add(dlg.CreateStdDialogButtonSizer(wxOK | wxCANCEL | wxHELP), 0, wxALL | wxEXPAND, 8);
  dlg.Bind(wxEVT_BUTTON, [](wxCommandEvent&) { WxHelpViewer::showKey("BuilderWaterShell"); },
           wxID_HELP);
  dlg.SetSizerAndFit(top);
  dlg.CentreOnParent();
  if (dlg.ShowModal() != wxID_OK) return;
  string message;
  completeShell(ion, count->GetValue(), length->GetValue(), message);
  if (!message.empty())
    wxMessageBox(wxString::FromUTF8(message.c_str()), _("Complete Shell with Water"),
                 wxOK | wxICON_INFORMATION, this);
}
