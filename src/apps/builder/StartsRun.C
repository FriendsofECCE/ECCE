/// See StartsRun.H.

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

#include <wx/app.h>
#include <wx/filename.h>
#include <wx/listbox.h>
#include <wx/process.h>
#include <wx/progdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#include "comm/CodePrograms.H"
#include "tdat/RefMachine.H"
#include "wxgui/WxHelpViewer.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxDialog.H"
#include "wxgui/ewxExecute.H"

#include "StartsRun.H"

using std::string;
using std::vector;
using rotamers::Rotamer;

namespace {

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
      while (IsInputAvailable()) {
        GetInputStream()->Read(buf, sizeof buf);
        output.append(buf, GetInputStream()->LastRead());
      }
      while (IsErrorAvailable()) GetErrorStream()->Read(buf, sizeof buf);
    }
    bool done;
    int status;
    string output;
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

} // namespace

namespace startsrun {

string xtbHere()
{
  string exe = RefMachine::exePath("xTB", "localhost");
  if (!exe.empty() && wxFileName::IsFileExecutable(wxString::FromUTF8(exe.c_str())))
    return exe;
  return CodePrograms::findOnPath("xTB");
}

bool runXtb(const string& xtb, const string& arguments, const wxString& dir,
            Progress& progress, int& status, const char *outputFile)
{
  wxExecuteEnv env;
  env.cwd = dir;
  wxGetEnvMap(&env.env);
  env.env["OMP_NUM_THREADS"] = "1";
  env.env["MKL_NUM_THREADS"] = "1";
  XtbProcess process;
  vector<string> argv = {xtb};
  std::istringstream words(arguments);   // options and fixed names, no spaces in them
  for (string w; words >> w; ) argv.push_back(w);
  const long pid = ewxExecute(argv, wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE, &process, &env);
  status = -1;
  if (pid <= 0) return true;
  bool cancelled = false;
  while (!process.done) {
    process.drain();
    if (!cancelled && progress.cancelled()) {
      cancelled = true;
      wxProcess::Kill(pid, wxSIGKILL);
    }
    wxTheApp->Yield(true);
    wxMilliSleep(5);
  }
  process.drain();
  status = process.status;
  if (outputFile)
    std::ofstream((dir + "/" + outputFile).ToStdString()) << process.output;
  return !cancelled;
}

bool Progress::cancelled()
{
  if (!p_dialog && std::chrono::steady_clock::now() - p_from >
                       std::chrono::milliseconds(2000))
    p_dialog.reset(new wxProgressDialog(p_title, wxString(' ', 60), p_starts,
        p_parent, wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_CAN_ABORT));
  return p_dialog && !p_dialog->Update(std::min(p_at, p_starts - 1),
      wxString::Format(_("Start %d of %d"), p_at + 1, p_starts));
}

bool relaxStarts(const string& xtb, const rotamers::Molecule& mol,
                 const vector<rotamers::Coords>& starts, int charge, int unpaired,
                 bool forceField, Progress& progress, vector<Rotamer>& found,
                 string& method)
{
  const bool gfn2 = !forceField && mol.symbols.size() <= GFN2_ATOMS;
  method = gfn2 ? "GFN2-xTB, in the gas phase" : "GFN-FF, in the gas phase";
  ScratchDir scratch;
  if (scratch.path.empty()) return true;
  //  All starts share one directory: GFN-FF then keeps the bonds of the first
  //  (gfnff_topo), without which their energies can't be compared.
  const string arguments = string("start.xyz --opt --") + (gfn2 ? "gfn 2" : "gfnff") +
      " --chrg " + std::to_string(charge) + " --uhf " + std::to_string(unpaired);
  const wxString opt = scratch.path + "/xtbopt.xyz";
  for (size_t i = 0; i < starts.size(); i++) {
    progress.at((int)i);
    if (wxFileExists(opt)) wxRemoveFile(opt);
    std::ofstream((scratch.path + "/start.xyz").ToStdString())
        << rotamers::xyzText(mol, starts[i]);
    int status = 0;
    if (!runXtb(xtb, arguments, scratch.path, progress, status)) return false;
    Rotamer r;
    if (status == 0 && rotamers::readXtbopt(opt.ToStdString(), mol.symbols.size(),
                                            r.xyz, r.energy))
      found.push_back(r);
  }
  return true;
}

ionstarts::SiteScan scanIonSites(const string& xtb, const rotamers::Molecule& cluster,
                                 const string& ion, int clusterCharge, int ionCharge,
                                 int starts, unsigned seed, Progress& progress, string& note)
{
  ionstarts::SiteScan scan;
  ScratchDir scratch;
  if (scratch.path.empty()) { note = "No directory for the runs could be made."; return scan; }
  const string dir = scratch.path.ToStdString() + "/";
  bool cancelled = false;
  ionstarts::Force force = [&](const rotamers::Vec& at, double& energy, rotamers::Vec& g) {
    const rotamers::Molecule all = ionstarts::withIon(cluster, ion, at);
    std::ofstream(dir + "site.xyz") << rotamers::xyzText(all, all.xyz);
    for (const char *old : {"energy", "gradient"})
      if (wxFileExists(scratch.path + "/" + old)) wxRemoveFile(scratch.path + "/" + old);
    int status = 0;
    if (!runXtb(xtb, "site.xyz --gfnff --grad", scratch.path, progress, status, "xtb.out"))
      cancelled = true;
    return !cancelled && status == 0 &&
           ionstarts::readXtbGradient(dir + "energy", dir + "gradient", energy, g);
  };
  //  The first run, with the ion far away, makes the topology all others read.
  //  The charge of each piece goes into .CHRG: with --chrg the free ion gets 0.
  auto prepare = [&](const vector<int>& charges) {
    for (const char *old : {"gfnff_topo", "gfnff_charges", "gfnff_adjacency"})
      if (wxFileExists(scratch.path + "/" + old)) wxRemoveFile(scratch.path + "/" + old);
    std::ofstream file(dir + ".CHRG");
    file << clusterCharge + ionCharge << "\n";
    for (int q : charges) file << q << " ";
    file << ionCharge << "\n";
    file.close();
    double energy;
    rotamers::Vec g;
    const bool ran = force(ionstarts::farAway(cluster), energy, g);
    std::ifstream out(dir + "xtb.out");
    string line;
    const string words = "#fragments for EEQ constrain:";
    while (std::getline(out, line)) {
      const size_t at = line.find(words);
      if (at == string::npos) continue;
      //  With charges for another number of pieces the run fails after this line.
      const int seen = atoi(line.c_str() + at + words.size()) - 1;
      if (ran || (!cancelled && seen != (int)charges.size())) return seen;
    }
    return ran ? (int)charges.size() : -1;
  };
  vector<int> charges = ionstarts::pieceCharges(cluster, clusterCharge);
  int pieces = prepare(charges);
  if (pieces > 0 && pieces != (int)charges.size()) {
    charges.assign(pieces, 0);
    charges[0] = clusterCharge;
    if (pieces > 1)
      note = "The force field sees the cluster as " + std::to_string(pieces) +
             " separate pieces and the charge was put on the first: check the bonds.";
    pieces = prepare(charges);
  }
  if (pieces < 0) {
    if (cancelled) scan.stopped = true;
    else note = "The force field could not treat this cluster. Check the charges.";
    return scan;
  }
  return ionstarts::scanSites(cluster, ion, starts, seed, force, [&](int start) {
    progress.at(start);
    return !cancelled && !progress.cancelled();
  });
}

string energyText(double kJ)
{
  char text[40];
  snprintf(text, sizeof text, "%.1f   ", kJ);
  return text;
}

int choose(wxWindow *parent, const wxString& title, const wxString& button,
           const string& helpKey,
           const std::function<void(wxWindow*, wxSizer*)>& controls,
           const std::function<vector<string>(wxWindow*, string&)>& search,
           size_t most)
{
  ewxDialog dlg(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize,
                wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  controls(&dlg, top);
  ewxButton *find = new ewxButton(&dlg, wxID_ANY, button);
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
  find->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
    list->Clear();
    if (use) use->Enable(false);
    note->SetValue(_("Optimising..."));
    note->Update();
    string text;
    const vector<string> lines = search(&dlg, text);
    for (size_t i = 0; i < lines.size() && i < most; i++)
      list->Append(wxString::FromUTF8(lines[i].c_str()));
    if (lines.size() > most) text += " The first " + std::to_string(most) + " are listed.";
    note->SetValue(wxString::FromUTF8(text.c_str()));
    if (!lines.empty()) list->SetSelection(0);
    if (use) use->Enable(!lines.empty());
  });
  dlg.Bind(wxEVT_BUTTON, [&](wxCommandEvent&) { WxHelpViewer::showKey(helpKey); },
           wxID_HELP);
  dlg.SetSizerAndFit(top);
  dlg.CentreOnParent();
  return dlg.ShowModal() == wxID_OK ? list->GetSelection() : -1;
}

} // namespace startsrun
