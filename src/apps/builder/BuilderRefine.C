/// The Refine button (#1616): a quick optimisation of the drawn structure by
/// the program a code pack declares in its <CodeEntry> (dsm/CodeEntry.H), run
/// in the background; the result is one undoable step.

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>

#include <wx/filename.h>
#include <wx/log.h>
#include <wx/msgdlg.h>
#include <wx/process.h>
#include <wx/timer.h>
#include <wx/utils.h>

#include "dsm/CodeEntry.H"
#include "dsm/ICalculation.H"
#include "dsm/ResourceDescriptor.H"
#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "tdat/TPerTab.H"
#include "util/Ecce.H"
#include "viz/RefineCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "wxgui/ewxExecute.H"

#include "Builder.H"
#include "MiniPerTab.H"

using std::string;
using std::vector;

namespace {

const size_t MANY_ATOMS = 300;    // above, the optimiser may take minutes

}

/// A full pipe would stop the program, so drain() is called from a timer.
class RefineProcess : public wxProcess
{
  public:
    RefineProcess() : wxProcess(wxPROCESS_REDIRECT), done(false), status(-1),
                      detached(false), pid(0), steps(0) {}
    //  Overridden, so wx does not delete it: the Builder does, or this does
    //  when the Builder went first (detached).
    virtual void OnTerminate(int, int st)
    {
      status = st;
      done = true;
      if (detached) delete this;
    }
    void drain()
    {
      char buf[4096];
      while (IsInputAvailable()) {
        GetInputStream()->Read(buf, sizeof buf);
        const size_t n = GetInputStream()->LastRead();
        if (n == 0) break;
        output.append(buf, n);
        pending.append(buf, n);
      }
      while (IsErrorAvailable()) {
        GetErrorStream()->Read(buf, sizeof buf);
        const size_t n = GetErrorStream()->LastRead();
        if (n == 0) break;
        output.append(buf, n);
      }
      size_t nl;
      while ((nl = pending.find('\n')) != string::npos) {
        if (pending.compare(0, 9, "opt_step ") == 0) steps++;
        pending.erase(0, nl + 1);
      }
    }
    bool done;
    int status;
    bool detached;
    long pid;
    int steps;
    string output;
  private:
    string pending;     // an unfinished line of standard output
};

namespace {

vector<double> coordinatesOf(SGFragment *frag)
{
  vector<double> xyz;
  for (size_t i = 0; i < frag->numAtoms(); i++) {
    const double *c = frag->atomRef(i)->coordinates();
    xyz.insert(xyz.end(), c, c + 3);
  }
  return xyz;
}

vector<string> symbolsOf(SGFragment *frag)
{
  vector<string> out;
  for (size_t i = 0; i < frag->numAtoms(); i++)
    out.push_back(frag->atomRef(i)->atomicSymbol());
  return out;
}

string lower(string s)
{
  for (char& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

/// The last frame of an xyz file, when it has `atoms` atoms of these elements.
bool lastFrame(const string& path, const vector<string>& elements, vector<double>& xyz)
{
  std::ifstream in(path);
  if (!in) return false;
  const size_t atoms = elements.size();
  string line;
  bool found = false;
  while (std::getline(in, line)) {
    if (line.find_first_not_of(" \t\r") == string::npos) continue;
    char *end = 0;
    const long count = std::strtol(line.c_str(), &end, 10);
    if (end == line.c_str() || count < 1) return found;
    string comment;
    if (!std::getline(in, comment)) return found;
    vector<double> next;
    bool whole = true;
    for (long i = 0; i < count; i++) {
      if (!std::getline(in, line)) { whole = false; break; }
      std::istringstream words(line);
      string sym;
      double x, y, z;
      if (!(words >> sym >> x >> y >> z)) { whole = false; break; }
      if ((size_t)count == atoms && lower(sym) != lower(elements[i])) { whole = false; break; }
      next.push_back(x); next.push_back(y); next.push_back(z);
    }
    if (!whole) return found;
    if ((size_t)count == atoms) { xyz = next; found = true; }
  }
  return found;
}

string lastLines(const string& text, int n)
{
  vector<string> lines;
  std::istringstream in(text);
  for (string l; std::getline(in, l); ) {
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    if (!l.empty()) lines.push_back(l);
  }
  string out;
  for (size_t i = lines.size() > (size_t)n ? lines.size() - n : 0; i < lines.size(); i++)
    out += (out.empty() ? "" : " | ") + lines[i];
  return out;
}

/// "−6", "+3", "0", with a real minus sign.
string signedCharge(int q)
{
  return q < 0 ? "\xE2\x88\x92" + std::to_string(-q) : q > 0 ? "+" + std::to_string(q) : "0";
}

}

bool Builder::refineOffered(string& tip)
{
  const CodeEntry e = ResourceDescriptor::getResourceDescriptor().getQuickOptimiser();
  if (e.quickOptimiser.empty()) {
    tip = "No installed code pack offers a quick optimiser.";
    return false;
  }
  tip = "Refine: a quick optimisation with " +
        (e.quickOptimiserName.empty() ? string("the code pack's optimiser")
                                      : e.quickOptimiserName) +
        ", charge and multiplicity from the Builder. Clean is the instant force field.";
  return true;
}

//  One line on stderr for a script, and the answer to the user otherwise.
void Builder::endRefine(const string& outcome, const string& message)
{
  p_refineTimer.Stop();
  if (p_refineProc) {
    if (p_refineProc->done) {
      delete p_refineProc;
    } else {
      //  Still running: wx hands it back to us when it ends.
      wxProcess::Kill(p_refineProc->pid, wxSIGKILL);
      p_refineProc->detached = true;
      p_refineProc->Detach();
    }
    p_refineProc = 0;
  }
  if (!p_refineDir.empty()) {
    wxFileName::Rmdir(p_refineDir, wxPATH_RMDIR_RECURSIVE);
    p_refineDir.clear();
  }
  p_refineStart.clear();
  if (p_pertab && p_pertab->refineButton()) {
    p_pertab->refineButton()->SetLabel("Refine");
    string tip;
    refineOffered(tip);
    p_pertab->refineButton()->SetToolTip(wxString::FromUTF8(tip.c_str()));
    p_pertab->Layout();
  }
  string text = message;
  for (char& c : text) if (c == '\n') c = ' ';
  if (getenv("ECCE_BUILDER_SCRIPT"))
    fprintf(stderr, "BUILDER: refine %s %s\n", outcome.c_str(), text.c_str());
  if (p_refineInteractive) {
    if (outcome == "applied") wxLogMessage("%s", wxString::FromUTF8(text.c_str()));
    else showMessage(text, true);
  }
}

void Builder::discardRefine()
{
  if (p_refineProc) {
    p_refineTimer.Stop();
    if (p_refineProc->done) {
      delete p_refineProc;
    } else {
      wxProcess::Kill(p_refineProc->pid, wxSIGKILL);
      p_refineProc->detached = true;
      p_refineProc->Detach();
    }
    p_refineProc = 0;
  }
  if (!p_refineDir.empty()) {
    wxFileName::Rmdir(p_refineDir, wxPATH_RMDIR_RECURSIVE);
    p_refineDir.clear();
  }
}

void Builder::cancelRefine()
{
  if (p_refineProc) endRefine("cancelled", "Refine was stopped; the structure is unchanged.");
}

void Builder::startRefine(bool interactive)
{
  p_refineInteractive = interactive;
  if (p_refineProc) return;
  auto refuse = [&](const string& why) { endRefine("refused", why); };

  const CodeEntry opt = ResourceDescriptor::getResourceDescriptor().getQuickOptimiser();
  if (opt.quickOptimiser.empty()) {
    string tip;
    refineOffered(tip);
    return refuse(tip);
  }
  const string name = opt.quickOptimiserName.empty() ? string("The optimiser")
                                                     : opt.quickOptimiserName;
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  if (!frag || frag->numAtoms() == 0) return refuse("Draw a molecule first.");
  if (frag->getLattice())
    return refuse("Refine is for molecules; for a periodic structure use Clean.");
  vector<string> elements;
  string beyond;
  std::set<string> named;
  for (size_t i = 0; i < frag->numAtoms(); i++) {
    TAtm *a = frag->atomRef(i);
    if (a->atomicSymbol() == "Nub" || a->atomicNumber() < 1)
      return refuse("Some atoms still have open bonds or are dummies. Add the hydrogens first.");
    elements.push_back(a->atomicSymbol());
    if (opt.quickOptimiserMaxZ > 0 && a->atomicNumber() > opt.quickOptimiserMaxZ &&
        named.insert(a->atomicSymbol()).second)
      beyond += (beyond.empty() ? "" : " ") + a->atomicSymbol();
  }
  if (!beyond.empty()) {
    TPerTab table;
    return refuse(name + " has no parameters for " + beyond + " (elements up to " +
                  table.atomicSymbol(opt.quickOptimiserMaxZ) + ").");
  }
  if (frag->numAtoms() > MANY_ATOMS) {
    const string note = "This structure has " + std::to_string(frag->numAtoms()) +
                        " atoms; " + name + " may take minutes.";
    if (interactive) {
      if (wxMessageBox(wxString::FromUTF8((note + " Refine it?").c_str()), _("Refine"),
                       wxYES_NO | wxICON_QUESTION, this) != wxYES)
        return refuse("Refine was not started.");
    } else if (getenv("ECCE_BUILDER_SCRIPT")) {
      fprintf(stderr, "BUILDER: %s\n", note.c_str());
    }
  }

  //  A calculation's charge is the fragment's. Without one, the charge
  //  follows the atoms still there (Fragment::ownCharge), never partial charges.
  int charge = frag->charge();
  vector<int> dropped;
  if (!dynamic_cast<ICalculation*>(p_calculation)) charge = frag->ownCharge(&dropped);
  const int uhf = unpairedElectrons(frag->numElectrons() + frag->charge() - charge);
  p_refineNote.clear();
  for (int q : dropped)
    p_refineNote += "; the charge " + signedCharge(q) + " of a partly deleted ion was left out";

  //  A folder of its own under the user's ECCE home, removed when done.
  const wxString base = wxString::FromUTF8(Ecce::realUserPrefPath()) + "/tmp";
  wxFileName::Mkdir(base, 0700, wxPATH_MKDIR_FULL);
  wxString dir = wxFileName::CreateTempFileName(base + "/refine-");
  if (!dir.empty()) wxRemoveFile(dir);
  if (dir.empty() || !wxMkdir(dir, 0700))
    return refuse("No folder for the optimisation could be made in " +
                  string(base.ToUTF8()) + ".");
  p_refineDir = dir;

  const vector<double> xyz = coordinatesOf(frag);
  {
    std::ofstream in((dir + "/in.xyz").ToStdString());
    in << elements.size() << "\nfrom the Builder\n";
    for (size_t i = 0; i < elements.size(); i++) {
      char line[160];
      snprintf(line, sizeof line, "%s %.10f %.10f %.10f\n", elements[i].c_str(),
               xyz[3 * i], xyz[3 * i + 1], xyz[3 * i + 2]);
      in << line;
    }
    if (!in) { endRefine("failed", "The structure could not be written for the optimiser."); return; }
  }

  vector<string> argv;
  std::istringstream words(opt.quickOptimiser);
  for (string w; words >> w; ) {
    if (w == "{xyz}") w = "in.xyz";
    else if (w == "{out}") w = "out.xyz";
    else if (w == "{charge}") w = std::to_string(charge);
    else if (w == "{uhf}") w = std::to_string(uhf);
    argv.push_back(w);
  }
  if (argv.empty()) { endRefine("failed", "The code pack gives no optimiser command."); return; }
  argv[0] = Spawn::tool(argv[0]);

  wxExecuteEnv env;
  env.cwd = dir;
  wxGetEnvMap(&env.env);
  RefineProcess *process = new RefineProcess();
  const long pid = ewxExecute(argv, wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE, process, &env);
  if (pid <= 0) {
    delete process;      // wxExecute does not delete it when it fails to start
    endRefine("failed", "The optimiser " + argv[0] + " could not be started.");
    return;
  }
  process->pid = pid;
  p_refineProc = process;
  p_refineName = name;
  p_refineCharge = charge;
  p_refineElements = elements;
  p_refineStart = xyz;
  p_refineFragCharge = frag->charge();
  if (!p_refineTimerBound) {
    p_refineTimerBound = true;
    p_refineTimer.SetOwner(this, wxWindow::NewControlId());   // the script timer shares this owner
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { refineTick(); }, p_refineTimer.GetId());
  }
  p_refineTimer.Start(200);
  if (p_pertab && p_pertab->refineButton()) {
    p_pertab->refineButton()->SetLabel("Stop");
    p_pertab->refineButton()->SetToolTip(_("Refine: running. Click to stop."));
    p_pertab->Layout();
  }
}

void Builder::refineTick()
{
  if (!p_refineProc) { p_refineTimer.Stop(); return; }
  p_refineProc->drain();
  if (!p_refineProc->done) {
    if (p_pertab && p_pertab->refineButton())
      p_pertab->refineButton()->SetToolTip(
          wxString::Format(_("Refine: step %d. Click to stop."), p_refineProc->steps));
    return;
  }
  const int status = p_refineProc->status;
  const string output = p_refineProc->output;
  const string name = p_refineName;
  vector<double> result;
  const bool got = (status == 0 || status == 2) &&
      lastFrame((p_refineDir + "/out.xyz").ToStdString(), p_refineElements, result);
  if (!got) {
    const string tail = lastLines(output, 3);
    endRefine("failed", name + " gave no structure" +
              (status == 0 || status == 2 ? string() : " (exit status " + std::to_string(status) + ")") +
              (tail.empty() ? string(".") : ": " + tail));
    return;
  }
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  //  An element or charge changed in place keeps every coordinate, and the
  //  result is then for another molecule (H changed to Cl keeps C-H 1.09 A).
  if (!frag || frag->numAtoms() != p_refineElements.size() ||
      coordinatesOf(frag) != p_refineStart || symbolsOf(frag) != p_refineElements ||
      frag->charge() != p_refineFragCharge) {
    endRefine("discarded",
              "The structure changed while Refine ran; the result was not applied.");
    return;
  }
  const bool ok = execute(new RefineCmd("Refine (" + name + ")", getSG(), result));
  if (!ok) {
    endRefine("failed", "The structure was not changed.");
    return;
  }
  endRefine("applied", "Refined with " + name + " (charge " + signedCharge(p_refineCharge) + p_refineNote +
                       (status == 2 ? ", not fully converged)." : ")."));
}
