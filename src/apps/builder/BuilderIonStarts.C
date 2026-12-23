/// Build > Ligands round an Ion (#643): random starts of tdat/IonStarts.H, run
/// and listed as the rotamers are (StartsRun.H).

#include <algorithm>
#include <cstdio>
#include <memory>

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/utils.h>

#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "tdat/WaterShell.H"
#include "viz/AddAtomsCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

#include "Builder.H"
#include "StartsRun.H"

using rotamers::Rotamer;
using startsrun::Progress;

namespace {

const char *NO_XTB = "This needs the program xtb on this computer. Install it, or "
                     "register it under Machines.";

int electronsOf(const rotamers::Molecule& mol, int charge)
{
  Fragment frag;
  for (size_t i = 0; i < mol.symbols.size(); i++)
    frag.addAtom(mol.symbols[i].c_str(), mol.xyz[i].data());
  frag.charge(charge);
  return frag.numElectrons();
}

wxSpinCtrl *addSpin(wxWindow *dlg, wxSizer *grid, const wxString& label, int low,
                    int high, int value)
{
  grid->Add(new wxStaticText(dlg, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
  wxSpinCtrl *spin = new wxSpinCtrl(dlg, wxID_ANY, "", wxDefaultPosition,
                                    wxDefaultSize, wxSP_ARROW_KEYS, low, high, value);
  grid->Add(spin);
  return spin;
}

} // namespace

bool Builder::ionLigand(IonLigand& job, string& message)
{
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  const int ion = shellIon();
  if (!frag || ion < 0) {
    message = "Draw the metal ion first, and beside it one ligand molecule; "
              "without a molecule water is used.";
    return false;
  }
  if (frag->getLattice()) {
    message = "This is for single clusters; this structure is periodic.";
    return false;
  }
  job.symbol = frag->atomRef(ion)->atomicSymbol();
  const int n = (int)frag->numAtoms();
  std::unique_ptr<vector<TBond*> > bonds(frag->bonds());
  vector<vector<int> > nb(n);
  for (TBond *b : *bonds) {
    nb[b->atom1()->index()].push_back(b->atom2()->index());
    nb[b->atom2()->index()].push_back(b->atom1()->index());
  }
  vector<int> at(n, -1);                 // the number within the ligand
  int bonded = -1, kept = 0;
  for (int i = 0; i < n; i++) {
    TAtm *a = frag->atomRef(i);
    const bool open = a->atomicSymbol() == "Nub" || a->atomicNumber() < 1;
    if (open && nb[i].size() == 1 && nb[i][0] == ion) { job.nubs.push_back(i); continue; }
    if (open) {
      message = "Some atoms still have open bonds or are dummies. Add the hydrogens first.";
      return false;
    }
    if (i == ion) { job.ion = kept++; job.ionAt = {{a->coordinates()[0],
                    a->coordinates()[1], a->coordinates()[2]}}; continue; }
    kept++;
    at[i] = (int)job.ligand.symbols.size();
    const double *c = a->coordinates();
    job.ligand.symbols.push_back(a->atomicSymbol());
    job.ligand.xyz.push_back(rotamers::Vec{{c[0], c[1], c[2]}});
    if (std::find(nb[i].begin(), nb[i].end(), ion) != nb[i].end()) bonded = at[i];
  }
  for (TBond *b : *bonds) {
    const int i = at[b->atom1()->index()], j = at[b->atom2()->index()];
    if (i < 0 || j < 0 || b->order() < 0.5) continue;
    job.ligand.bonds.push_back(std::make_pair(i, j));
    job.orders.push_back(b->order());
  }
  job.drawn = !job.ligand.symbols.empty();
  job.ionCharge = ionstarts::usualCharge(job.symbol);
  if (!job.drawn) {
    job.ligand.symbols = {"O", "H", "H"};
    job.ligand.xyz = {rotamers::Vec{{0, 0, 0}}, rotamers::Vec{{0.757, 0.586, 0}},
                      rotamers::Vec{{-0.757, 0.586, 0}}};
    job.ligand.bonds = {{0, 1}, {0, 2}};
    job.orders = {1, 1};
  } else {
    //  One piece only: which of two molecules is meant can't be known.
    vector<int> seen(1, 0);
    vector<bool> in(job.ligand.symbols.size(), false);
    in[0] = true;
    for (size_t k = 0; k < seen.size(); k++)
      for (const auto& b : job.ligand.bonds)
        for (int other : {b.first == seen[k] ? b.second : -1,
                          b.second == seen[k] ? b.first : -1})
          if (other >= 0 && !in[other]) { in[other] = true; seen.push_back(other); }
    if (seen.size() != job.ligand.symbols.size()) {
      message = "There is more than one molecule beside the ion. Leave only one.";
      return false;
    }
    //  The charge set in the window counts if the electrons can pair with it.
    const int given = frag->charge() - job.ionCharge;
    const bool odd = electronsOf(job.ligand, 0) % 2;
    job.ligandCharge = frag->charge() != 0 && (given % 2 != 0) == odd ? given : odd ? -1 : 0;
  }
  job.donor = bonded >= 0 ? bonded : ionstarts::guessDonor(job.ligand);
  if (job.donor < 0) {
    message = "This molecule has no atom that could be a donor. Bond one of its "
              "atoms to the ion to choose it.";
    return false;
  }
  job.distance = ionstarts::usualDistance(job.symbol, job.ligand.symbols[job.donor]);
  return true;
}

vector<Rotamer> Builder::findIonLigands(IonLigand& job, wxWindow *parent, string& message)
{
  vector<Rotamer> found;
  const string xtb = startsrun::xtbHere();
  if (xtb.empty()) { message = NO_XTB; return found; }
  const ionstarts::LigandStarts starts = ionstarts::ligandStarts(job.symbol,
      job.ligand, job.donor, job.count, job.distance, job.starts, job.seed);
  job.placed = starts.mol;
  if (starts.xyz.empty()) {
    message = "So many ligands do not fit round the ion at this distance.";
    return found;
  }
  const int charge = job.ionCharge + job.count * job.ligandCharge;
  const int unpaired = unpairedElectrons(electronsOf(starts.mol, charge));
  //  The SCF of GFN2 often does not converge for a highly charged cluster.
  const bool fast = job.fast || abs(charge) > 3;
  wxWindowDisabler disabler;
  Progress progress(parent, _("Ligands round an Ion"), (int)starts.xyz.size());
  string method;
  const bool stopped = !startsrun::relaxStarts(xtb, starts.mol, starts.xyz, charge,
                                               unpaired, fast, progress, found, method);
  const size_t relaxed = found.size();
  found = rotamers::rank(starts.mol, vector<rotamers::Group>(), found);
  message = "Optimised with " + method + ", total charge " + std::to_string(charge) +
            ". " + std::to_string(relaxed) + " of " + std::to_string(starts.xyz.size()) +
            " starts optimised, " + std::to_string(found.size()) + " different.";
  if (starts.failed)
    message += " " + std::to_string(starts.failed) + " left out: no room for all ligands.";
  if (found.empty() && !stopped)
    message += " Check the charges, or try the fast force field.";
  if (stopped) message += " Stopped before the end.";
  fprintf(stderr, "BUILDER: ligands ion=%s donor=%s count=%d charge=%d starts=%d "
          "optimised=%d different=%d method=%s\n", job.symbol.c_str(),
          job.ligand.symbols[job.donor].c_str(), job.count, charge,
          (int)starts.xyz.size(), (int)relaxed, (int)found.size(),
          method.substr(0, method.find(',')).c_str());
  for (const Rotamer& r : found)
    fprintf(stderr, "BUILDER: ligands %.1f kJ/mol %s\n", r.energy,
            ionstarts::contacts(job.placed, r.xyz, 0).c_str());
  return found;
}

bool Builder::useIonLigands(const IonLigand& job, const Rotamer& result)
{
  //  The search counts the ion first and then the ligands; the drawing keeps
  //  its own order and gets the rest at the end.
  const int size = (int)job.ligand.symbols.size(), all = 1 + job.count * size;
  vector<int> to(all, 0);
  AddAtomsCmd::Change change;
  change.remove = job.nubs;
  change.ion = job.ion;
  change.charge = job.ionCharge + job.count * job.ligandCharge;
  auto place = [&](int i) {
    rotamers::Vec v;
    for (int k = 0; k < 3; k++) v[k] = result.xyz[i][k] - result.xyz[0][k] + job.ionAt[k];
    return v;
  };
  const int old = job.drawn ? 1 + size : 1;
  for (int i = 0; i < old; i++) {
    const int from = i == job.ion ? 0 : i < job.ion ? i + 1 : i;
    to[from] = i;
    change.moved.push_back(place(from));
  }
  for (int i = old; i < all; i++) {
    to[i] = i;
    change.symbols.push_back(job.placed.symbols[i]);
    change.added.push_back(place(i));
  }
  const size_t each = job.ligand.bonds.size();
  for (size_t b = job.drawn ? each : 0; b < job.placed.bonds.size(); b++) {
    change.bonds.push_back(std::make_pair(to[job.placed.bonds[b].first],
                                          to[job.placed.bonds[b].second]));
    change.orders.push_back(job.orders[b % each]);
  }
  for (int i : ionstarts::touching(job.placed, result.xyz, 0)) {
    change.bonds.push_back(std::make_pair(job.ion, to[i]));
    change.orders.push_back(1.0);
  }
  return execute(new AddAtomsCmd("Ligands round Ion", getSG(), change));
}

void Builder::OnIonLigands(wxCommandEvent&)
{
  IonLigand job;
  string message;
  if (!ionLigand(job, message)) {
    wxMessageBox(wxString::FromUTF8(message.c_str()), _("Ligands round an Ion"),
                 wxOK | wxICON_INFORMATION, this);
    return;
  }
  wxSpinCtrl *count = 0, *ionCharge = 0, *ligandCharge = 0, *starts = 0, *seed = 0;
  wxSpinCtrlDouble *length = 0;
  wxChoice *donor = 0;
  wxCheckBox *fast = 0;
  vector<int> donors;
  vector<Rotamer> found;
  const int row = startsrun::choose(this, _("Ligands round an Ion"), _("Find Arrangements"),
                                    "BuilderIonLigands",
    [&](wxWindow *dlg, wxSizer *top) {
      top->Add(new wxStaticText(dlg, wxID_ANY, job.drawn
          ? _("Ligand: the molecule beside the ion.")
          : _("Ligand: water. For another one, draw it beside the ion first.")),
          0, wxALL, 8);
      wxFlexGridSizer *grid = new wxFlexGridSizer(4, 6, 10);
      count = addSpin(dlg, grid, _("Ligands:"), 1, 12, job.count);
      grid->Add(new wxStaticText(dlg, wxID_ANY, _("Donor atom:")), 0, wxALIGN_CENTER_VERTICAL);
      donor = new wxChoice(dlg, wxID_ANY);
      for (size_t i = 0; i < job.ligand.symbols.size(); i++) {
        if (job.ligand.symbols[i] == "H") continue;
        donors.push_back((int)i);
        //  Numbered as in the drawing, where the ion and its open bonds count.
        int number = (int)i;
        if (job.drawn) {
          if (number >= job.ion) number++;
          for (int nub : job.nubs) if (number >= nub) number++;
        }
        donor->Append(wxString::Format("%s%d", job.ligand.symbols[i].c_str(), number + 1));
        if ((int)i == job.donor) donor->SetSelection((int)donors.size() - 1);
      }
      grid->Add(donor);
      grid->Add(new wxStaticText(dlg, wxID_ANY, wxString::FromUTF8("Distance (\xC3\x85):")),
                0, wxALIGN_CENTER_VERTICAL);
      length = new wxSpinCtrlDouble(dlg, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                                    wxSP_ARROW_KEYS, 1.0, 5.0, job.distance, 0.01);
      length->SetDigits(2);
      grid->Add(length);
      starts = addSpin(dlg, grid, _("Random starts:"), 1, 100, job.starts);
      ionCharge = addSpin(dlg, grid, _("Charge of the ion:"), 0, 6, job.ionCharge);
      ligandCharge = addSpin(dlg, grid, _("Charge of one ligand:"), -4, 2, job.ligandCharge);
      seed = addSpin(dlg, grid, _("Seed:"), 1, 9999, (int)job.seed);
      top->Add(grid, 0, wxLEFT | wxRIGHT, 8);
      fast = new wxCheckBox(dlg, wxID_ANY, _("Fast force field (GFN-FF) instead of GFN2-xTB"));
      top->Add(fast, 0, wxALL, 8);
    },
    [&](wxWindow *dlg, string& text) {
      job.count = count->GetValue();
      if (donor->GetSelection() >= 0) job.donor = donors[donor->GetSelection()];
      job.distance = length->GetValue();
      job.starts = starts->GetValue();
      job.seed = (unsigned)seed->GetValue();
      job.ionCharge = ionCharge->GetValue();
      job.ligandCharge = ligandCharge->GetValue();
      job.fast = fast->GetValue();
      found = findIonLigands(job, dlg, text);
      vector<string> lines;
      for (const Rotamer& r : found)
        lines.push_back(startsrun::energyText(r.energy) +
                        ionstarts::contacts(job.placed, r.xyz, 0));
      return lines;
    });
  if (row >= 0 && row < (int)found.size()) useIonLigands(job, found[row]);
}
