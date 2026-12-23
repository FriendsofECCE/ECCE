/// Build > Rotamers (#643): the end groups of tdat/Rotamers.H turned, each
/// start relaxed here with xtb, or with the force field of Clean without it.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <memory>

#include <wx/app.h>
#include <wx/checklst.h>
#include <wx/filename.h>
#include <wx/process.h>
#include <wx/progdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/utils.h>

#include "util/EcceException.H"

#include "comm/CodePrograms.H"
#include "dsm/ICalculation.H"
#include "tdat/BondOrderRule.H"
#include "tdat/ForceField.H"
#include "tdat/Fragment.H"
#include "tdat/RefMachine.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "tdat/UFFDesc.H"
#include "viz/PlaceAtomsCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "wxgui/WxHelpViewer.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxDialog.H"

#include "Builder.H"

using rotamers::Rotamer;

namespace {

const int MOST_STARTS = 40;       // of a second or so each
const size_t GFN2_ATOMS = 100;    // above, GFN2-xTB takes minutes per start

class XtbProcess : public wxProcess
{
  public:
    XtbProcess() : wxProcess(wxPROCESS_REDIRECT), done(false), status(-1) {}
    virtual void OnTerminate(int, int st) { status = st; done = true; }
    /// A full pipe would stop xtb.
    void drain()
    {
      char buf[4096];
      while (IsInputAvailable()) GetInputStream()->Read(buf, sizeof buf);
      while (IsErrorAvailable()) GetErrorStream()->Read(buf, sizeof buf);
    }
    bool done;
    int status;
};

struct ScratchDir
{
  wxString path;
  ScratchDir()
  {
    path = wxFileName::CreateTempFileName("ecce-rotamers");
    if (!path.empty()) wxRemoveFile(path);
    if (path.empty() || !wxMkdir(path)) path.clear();
  }
  ~ScratchDir() { if (!path.empty()) wxFileName::Rmdir(path, wxPATH_RMDIR_RECURSIVE); }
};

/// A bar with Cancel, only for what lasts longer than two seconds.
class Progress
{
  public:
    Progress(wxWindow *parent, int starts)
      : p_parent(parent), p_starts(starts), p_at(0),
        p_from(std::chrono::steady_clock::now()) {}
    void at(int start) { p_at = start; }
    bool cancelled()
    {
      if (!p_dialog && std::chrono::steady_clock::now() - p_from >
                           std::chrono::milliseconds(2000))
        p_dialog.reset(new wxProgressDialog(_("Rotamers"), wxString(' ', 60),
            p_starts, p_parent, wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_CAN_ABORT));
      return p_dialog && !p_dialog->Update(std::min(p_at, p_starts - 1),
          wxString::Format(_("Start %d of %d"), p_at + 1, p_starts));
    }
  private:
    wxWindow *p_parent;
    int p_starts, p_at;
    std::chrono::steady_clock::time_point p_from;
    std::unique_ptr<wxProgressDialog> p_dialog;
};

string xtbHere()
{
  string exe = RefMachine::exePath("xTB", "localhost");
  if (!exe.empty() && wxFileName::IsFileExecutable(wxString::FromUTF8(exe.c_str())))
    return exe;
  return CodePrograms::findOnPath("xTB");
}

/// False when the user cancelled; without a result r.xyz is empty.
bool relaxWithXtb(const string& xtb, const rotamers::Molecule& mol,
                  const rotamers::Coords& start, const string& options,
                  const wxString& dir, Progress& progress, Rotamer& r)
{
  const wxString opt = dir + "/xtbopt.xyz";
  if (wxFileExists(opt)) wxRemoveFile(opt);
  std::ofstream((dir + "/start.xyz").ToStdString()) << rotamers::xyzText(mol, start);
  wxExecuteEnv env;
  env.cwd = dir;
  wxGetEnvMap(&env.env);
  env.env["OMP_NUM_THREADS"] = "1";
  env.env["MKL_NUM_THREADS"] = "1";
  XtbProcess process;
  const wxString command = "\"" + wxString::FromUTF8(xtb.c_str()) +
                           "\" start.xyz --opt " + options;
  const long pid = wxExecute(command, wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE,
                             &process, &env);
  if (pid <= 0) return true;
  bool cancelled = false;
  while (!process.done) {
    process.drain();
    if (!cancelled && progress.cancelled()) {
      cancelled = true;
      wxProcess::Kill(pid, wxSIGKILL);
    }
    wxTheApp->Yield(true);
    wxMilliSleep(10);
  }
  if (cancelled) return false;
  if (process.status != 0 ||
      !rotamers::readXtbopt(opt.ToStdString(), start.size(), r.xyz, r.energy))
    r.xyz.clear();
  return true;
}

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
  const string xtb = forceField ? string() : xtbHere();
  string method;
  bool stopped = false;
  wxWindowDisabler disabler;
  Progress progress(parent, (int)starts.xyz.size());
  if (!xtb.empty()) {
    ScratchDir scratch;
    const bool gfn2 = mol.xyz.size() <= GFN2_ATOMS;
    const int electrons = frag->numElectrons();
    int unpaired = electrons % 2;
    if (ICalculation *calc = dynamic_cast<ICalculation*>(p_calculation)) {
      const int set = (int)calc->spinMultiplicity() - 1;
      if (set > 0 && set <= electrons && set % 2 == electrons % 2) unpaired = set;
    }
    const string options = string(gfn2 ? "--gfn 2" : "--gfnff") + " --chrg " +
        std::to_string(frag->charge()) + " --uhf " + std::to_string(unpaired);
    for (size_t i = 0; i < starts.xyz.size() && !stopped && !scratch.path.empty(); i++) {
      Rotamer r;
      progress.at((int)i);
      stopped = !relaxWithXtb(xtb, mol, starts.xyz[i], options, scratch.path,
                              progress, r);
      if (!r.xyz.empty()) found.push_back(r);
    }
    method = gfn2 ? "GFN2-xTB, in the gas phase" : "GFN-FF, in the gas phase";
  }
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

  ewxDialog dlg(this, wxID_ANY, _("Rotamers"), wxDefaultPosition, wxDefaultSize,
                wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  top->Add(new wxStaticText(&dlg, wxID_ANY, _("End groups to turn:")), 0,
           wxLEFT | wxRIGHT | wxTOP, 8);
  wxArrayString names;
  for (const rotamers::Group& g : groups) names.Add(wxString::FromUTF8(g.name.c_str()));
  wxCheckListBox *turned = new wxCheckListBox(&dlg, wxID_ANY, wxDefaultPosition,
                                              wxSize(460, 110), names);
  for (size_t i = 0; i < groups.size(); i++) turned->Check(i, true);
  top->Add(turned, 1, wxALL | wxEXPAND, 8);
  ewxButton *find = new ewxButton(&dlg, wxID_ANY, _("Find Rotamers"));
  top->Add(find, 0, wxLEFT | wxRIGHT, 8);
  top->Add(new wxStaticText(&dlg, wxID_ANY, _("Lowest first (energies in kJ/mol):")), 0,
           wxLEFT | wxRIGHT | wxTOP, 8);
  wxListBox *list = new wxListBox(&dlg, wxID_ANY, wxDefaultPosition, wxSize(460, 150),
                                  0, NULL, wxLB_SINGLE | wxLB_HSCROLL);
  top->Add(list, 2, wxALL | wxEXPAND, 8);
  wxTextCtrl *note = new wxTextCtrl(&dlg, wxID_ANY, "", wxDefaultPosition, wxSize(460, 80),
                                    wxTE_MULTILINE | wxTE_READONLY | wxBORDER_NONE);
  top->Add(note, 0, wxLEFT | wxRIGHT | wxEXPAND, 8);
  top->Add(dlg.CreateStdDialogButtonSizer(wxOK | wxCANCEL | wxHELP), 0, wxALL | wxEXPAND, 8);
  wxWindow *use = dlg.FindWindow(wxID_OK);
  if (use) { use->SetLabel(_("Use Selected")); use->Enable(false); }

  vector<Rotamer> found;
  find->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
    vector<rotamers::Group> chosen;
    for (size_t i = 0; i < groups.size(); i++)
      if (turned->IsChecked(i)) chosen.push_back(groups[i]);
    list->Clear();
    found.clear();
    string text = "Tick at least one group.";
    if (!chosen.empty()) {
      note->SetValue(_("Optimising..."));
      note->Update();
      found = findRotamers(mol, chosen, false, &dlg, text);
    }
    for (size_t i = 0; i < found.size() && i < 10; i++)
      list->Append(wxString::Format("%.1f   ", found[i].energy) +
                   wxString::FromUTF8(rotamers::describe(chosen, found[i]).c_str()));
    if (found.size() > 10) text += " The lowest 10 are listed.";
    note->SetValue(wxString::FromUTF8(text.c_str()));
    if (!found.empty()) list->SetSelection(0);
    if (use) use->Enable(!found.empty());
  });
  dlg.Bind(wxEVT_BUTTON, [](wxCommandEvent&) { WxHelpViewer::showKey("BuilderRotamers"); },
           wxID_HELP);
  dlg.SetSizerAndFit(top);
  dlg.CentreOnParent();
  if (dlg.ShowModal() != wxID_OK) return;
  const int row = list->GetSelection();
  if (row >= 0 && row < (int)found.size()) useRotamer(found[row]);
}
