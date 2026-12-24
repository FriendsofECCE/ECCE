// For compilers that support precompilation, includes "wx/wx.h".
#include "wx/wxprec.h"

#ifdef __BORLANDC__
#pragma hdrstop
#endif

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include <iostream>
  using std::cout;
  using std::endl;
  using std::ends;
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <memory>
  using std::ofstream;
  using std::ifstream;
#include <strstream>
  using std::istrstream;
  using std::ostrstream;

#include "util/BrowserHelp.H"
#include "wxgui/WxHelpViewer.H"
#include "wxgui/ToolTabs.H"
#include "util/Ecce.H"
#include "util/EcceMap.H"
#include "util/Spawn.H"
#include "util/JMSMessage.H"
#include "util/JMSPublisher.H"
#include "util/ResourceUtils.H"
#include "util/SDirectory.H"
#include "util/StringConverter.H"
#include "util/TempStorage.H"
#include "util/TypedFile.H"
#include "util/EditEvent.H"

#include "tdat/Fragment.H"
#include "tdat/TAtm.H"
#include "tdat/TaskApp.H"
#include "tdat/DynamicsModel.H"
#include "tdat/AuthCache.H"
#include "tdat/PropVector.H"

#include "dsm/UmbrellaWindows.H"
#include "dsm/NWChemMDModel.H"
#include "dsm/GromacsMDModel.H"
#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/MdTask.H"
#include "dsm/NWChemMDModelXMLizer.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceTool.H"

#include "wxgui/ewxBitmap.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxMessageDialog.H"
#include "wxgui/ewxNotebook.H"
#include <wx/scrolwin.h>
#include "wxgui/ewxWindowUtils.H"
#include "wxgui/WxEditSessionMgr.H"
#include "wxgui/WxFeedback.H"
#include "wxgui/WxJMSMessageDispatch.H"

#include "wxgui/ConstraintPanel.H"
#include "wxgui/GromacsInputsPanel.H"
#include "wxgui/GromacsRunPanel.H"
#include "wxgui/WindowShot.H"
#include "wxgui/MDEdBase.H"
#include "wxgui/InProcessTools.H"
#include "util/MqttLink.H"
#include "wx/app.h"

/**
 * Constructor.
 * Subclasses should invoke constructor() in their constructors
 * and override constructor() if necessary.
 */
MDEdBase::MDEdBase( )
        : TaskApp("MD Base", 1000), WxDavAuth(0)
{
   p_isGromacs = false;
   p_gmxInputs = 0;
   p_gmxRun = 0;
   p_verify = 0;
   p_launchWanted = true;
   p_lastState = ResourceDescriptor::STATE_READY;
}


/**
 * Constructor.
 * Subclasses should invoke constructor() in their constructors
 * and override constructor() if necessary.
 */
MDEdBase::MDEdBase( wxWindow* parent, wxWindowID id, const wxString& caption,
                    const wxPoint& pos, const wxSize& size, long style )
                  : MDEdBaseGUI(parent, id, caption, pos, size, style),
                    TaskApp("MD Base", 1000)
{
   p_isGromacs = false;
   p_gmxInputs = 0;
   p_gmxRun = 0;
   p_verify = 0;
   p_launchWanted = true;
   p_lastState = ResourceDescriptor::STATE_READY;
}


/**
 * Attach to messaging,
 * Finish GUI creation.
 */
void MDEdBase::constructor()
{
   p_feedback = (WxFeedback*)FindWindow(ID_FEEDBACK);
   p_feedback->setSaveHandler(this);
   // Save sits in the button row, just before the launch button.
   wxWindow *launch = FindWindow(ID_BUTTON_LAUNCH);
   p_feedback->addSaveButton(this, launch->GetContainingSizer(), launch);
   // The row spreads its buttons across the width: Save needs its own gap.
   {
      wxSizer *row = launch->GetContainingSizer();
      int at = row->GetChildren().IndexOf(row->GetItem(launch));
      if (at != wxNOT_FOUND) {
         row->Insert(at, 0, 0, 1);
         p_verify = new ewxButton(launch->GetParent(), wxID_ANY, _("Verify..."));
         p_verify->Bind(wxEVT_BUTTON, &MDEdBase::OnVerifyClick, this);
         row->Insert(at, p_verify, 0, wxALIGN_CENTER_VERTICAL | wxALL, 3);
         p_verify->Hide();
      }
   }

   EDSIFactory::addAuthEventListener(this);

   initializeModel();

   createPanels();

   registerPages();
   p_gmxInputs = new GromacsInputsPanel(this, scrollPage());
   PageEntry inputs = { putInScrollPage(p_gmxInputs), _("Inputs"), false };
   p_pages.insert(p_pages.begin(), inputs);
   p_gmxRun = new GromacsRunPanel(this, scrollPage());
   PageEntry runSettings = { putInScrollPage(p_gmxRun), _("Run settings"), false };
   p_pages.insert(p_pages.begin() + 1, runSettings);

   Fit();

   p_ignoreCodeEventsFlag = false;

   // restore window location from preferences
   Preferences prefs(getAppName());
   restoreWindowSettings(getAppName(), prefs, false);

   // Get Registry and set destop icon
   ResourceDescriptor rs = ResourceDescriptor::getResourceDescriptor();
   ewxWindowUtils::setToolIcon(this, getAppName());

   startTestHook();
}


// A page taller than the window scrolls instead of being cut off by the
// button row; the small minimum keeps it from sizing the editor.
wxScrolledWindow *MDEdBase::scrollPage()
{
   wxScrolledWindow *sc = new wxScrolledWindow(p_notebook, wxID_ANY);
   sc->SetScrollRate(10, 10);
   sc->SetMinSize(wxSize(300, 200));
   sc->Hide();
   return sc;
}


wxWindow *MDEdBase::putInScrollPage(wxWindow *panel)
{
   wxWindow *sc = panel->GetParent();
   wxBoxSizer *fill = new wxBoxSizer(wxVERTICAL);
   fill->Add(panel, 1, wxEXPAND);
   sc->SetSizer(fill);
   sc->SetSize(panel->GetBestSize());   // lay the panel out before GTK first allocates it
   sc->Layout();
   sc->SetSize(sc->GetMinSize());
   return sc;
}


void MDEdBase::startTestHook()
{
   const char *dir = getenv("ECCE_TEST_MDED");
   if (dir == 0) return;
   string base = string(dir) + "/" + getAppName();
   string cmdPath = base + ".cmd";
   string outPath = base + ".out";
   std::shared_ptr<size_t> done(new size_t(0));
   wxTimer *timer = new wxTimer();   // lives until the process exits
   timer->Bind(wxEVT_TIMER, [this, cmdPath, outPath, done](wxTimerEvent&) {
      ifstream in(cmdPath.c_str());
      string line;
      size_t n = 0;
      while (std::getline(in, line)) {
         if (n++ < *done) continue;
         *done = n;
         string outcome;
         try {
            outcome = runTestCommand(line);
         } catch (std::exception& ex) {
            outcome = string("exception: ") + ex.what();
         } catch (...) {
            outcome = "exception";
         }
         ofstream out(outPath.c_str(), std::ios::app);
         out << line << ": " << outcome << std::endl;
      }
   });
   timer->Start(500);
}


/**
 * open <url>          show the task at url, as the invoke message does
 * attach-top|attach-gro|attach-inc <path>   as the Inputs page's buttons
 * set-steps <n>        data steps (dynamics) or maximum steps (optimize)
 * save                 as Save does, generating the input file
 * tab <title>          select a notebook page
 * tabs                 the notebook pages, in order
 * inputs               what the Inputs page shows
 * structure            the task's stored structure: atoms, hydrogens, bonds
 * inputs-warning       "shown" while the missing-inputs warning is in the message area
 * run                  what the Run settings page holds
 * run-set <field> <v>  set a field of that page as the user would (\n = newline)
 * bonds [none|h-bonds|all-bonds]   the Constraints page of a GROMACS task: shown or chosen
 * launch               whether the Launch button is enabled
 * resume               "on" or "off": the continue-from-previous-task setting
 * title                the window's title
 * size <w> <h>         resize the window (a small screen)
 * scroll-end           scroll the selected page to its bottom
 * snap <png>           the window as a PNG
 * quit                 close without asking
 */
string MDEdBase::runTestCommand(const string& line)
{
   string cmd = line.substr(0, line.find(' '));
   string arg = line.size() > cmd.size() + 1 ? line.substr(cmd.size() + 1) : "";
   for (int i = 0; i < 4; i++) { wxYield(); }

   if (cmd == "open") {
      setContext(arg);
      Raise();
      for (int i = 0; i < 4; i++) { wxYield(); }
      return "ok";
   } else if (cmd == "attach-top" || cmd == "attach-gro" || cmd == "attach-inc") {
      if (p_gmxInputs == 0 || !p_isGromacs) return "not a GROMACS task";
      string message;
      GromacsInputsPanel::Kind kind =
         cmd == "attach-top" ? GromacsInputsPanel::TOPOLOGY_FILE :
         cmd == "attach-gro" ? GromacsInputsPanel::STRUCTURE_FILE :
                               GromacsInputsPanel::INCLUDE_FILE;
      bool ok = p_gmxInputs->attachFile(kind, arg, message);
      return string(ok ? "ok: " : "refused: ") + message;
   } else if (cmd == "structure") {
      MdTask *task = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_model->getUrl()));
      Fragment frag;
      if (task == 0 || !task->getFragment(frag)) return "no structure";
      int h = 0;
      for (int i = 0; i < frag.numAtoms(); i++)
         if (frag.atomRef(i)->atomicSymbol() == "H") h++;
      return "atoms=" + std::to_string(frag.numAtoms()) + " hydrogens=" +
             std::to_string(h) + " bonds=" + std::to_string(frag.numBonds());
   } else if (cmd == "set-steps") {
      int n = atoi(arg.c_str());
      MDCompositeModel& m = getMDModel();
      if (m.getDynamicsModel()) m.getDynamicsModel()->setDataSteps(n);
      else if (m.getOptimizeModel()) m.getOptimizeModel()->setSDMaxIterations(n);
      else return "no steps to set";
      refreshGUI();
      if (p_isGromacs) applyCodeProfile(true);
      setSaveState(true);
      return "ok";
   } else if (cmd == "save") {
      MdTask *task = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_model->getUrl()));
      saveModelAndInputFile(task);
      return "ok";
   } else if (cmd == "tab") {
      for (size_t i = 0; i < p_notebook->GetPageCount(); i++) {
         if (p_notebook->GetPageText(i) == wxString::FromUTF8(arg.c_str())) {
            p_notebook->SetSelection(i);
            for (int k = 0; k < 4; k++) { wxYield(); }
            return "ok";
         }
      }
      return "no such page";
   } else if (cmd == "tabs") {
      string out;
      for (size_t i = 0; i < p_notebook->GetPageCount(); i++) {
         out += (i ? "|" : "") + string(p_notebook->GetPageText(i).ToUTF8());
      }
      return out;
   } else if (cmd == "inputs") {
      return p_gmxInputs ? p_gmxInputs->summary() : "no inputs page";
   } else if (cmd == "inputs-warning") {
      return p_inputsWarned ? "shown" : "none";
   } else if (cmd == "run") {
      return (p_gmxRun && p_isGromacs) ? p_gmxRun->summary() : "no run settings page";
   } else if (cmd == "run-set") {
      if (p_gmxRun == 0 || !p_isGromacs) return "not a GROMACS task";
      size_t sp = arg.find(' ');
      string val = sp == string::npos ? "" : arg.substr(sp + 1);
      size_t bs;
      while ((bs = val.find("\\n")) != string::npos) val.replace(bs, 2, "\n");
      return p_gmxRun->setField(arg.substr(0, sp), val);
   } else if (cmd == "bonds") {
      for (size_t i = 0; p_isGromacs && i < p_notebook->GetPageCount(); i++) {
         ConstraintPanel *p = dynamic_cast<ConstraintPanel*>(p_notebook->GetPage(i));
         if (p != 0) return p->gromacsBonds(arg);
      }
      return "no Constraints page of a GROMACS task";
   } else if (cmd == "verify-checks") {
      string out = checkText();
      for (size_t i; (i = out.find('\n')) != string::npos;) out.replace(i, 1, " | ");
      return out;
   } else if (cmd == "verify-button") {
      return p_verify != 0 && p_verify->IsShown() ? "shown" : "none";
   } else if (cmd == "launch") {
      ewxButton* launch = ((ewxButton*)FindWindow(ID_BUTTON_LAUNCH));
      return launch->IsEnabled() ? "enabled" : "disabled";
   } else if (cmd == "resume") {
      DynamicsModel *dm = getMDModel().getDynamicsModel();
      return dm == 0 ? "no dynamics" : (dm->getResumeOpt() ? "on" : "off");
   } else if (cmd == "title") {
      return string(GetTitle().ToUTF8());
   } else if (cmd == "size") {
      int w = 0, h = 0;
      if (sscanf(arg.c_str(), "%d %d", &w, &h) != 2) return "usage: size <w> <h>";
      SetMinSize(wxSize(1, 1));
      SetSize(w, h);
      for (int i = 0; i < 8; i++) { wxYield(); }
      return "ok";
   } else if (cmd == "scroll-end") {
      wxScrolledWindow *sw = dynamic_cast<wxScrolledWindow*>(p_notebook->GetCurrentPage());
      if (sw == 0) return "page does not scroll";
      sw->Scroll(0, 100000);
      for (int i = 0; i < 4; i++) { wxYield(); }
      return wxString::Format("ok size %dx%d virtual %dx%d notebook %dx%d",
         sw->GetSize().x, sw->GetSize().y, sw->GetVirtualSize().x,
         sw->GetVirtualSize().y, p_notebook->GetSize().x,
         p_notebook->GetSize().y).ToStdString();
   } else if (cmd == "snap") {
      return ecceWindowShot(this, wxString::FromUTF8(arg.c_str())) ? "saved"
                                                                  : "not saved";
   } else if (cmd == "quit") {
      Close(true);
      return "ok";
   }
   return "unknown command";
}



/**
 * Create the subpanels (Interaction, Constraint, Control, Files)
 * Safe to call more than once.
 */
void MDEdBase::createPanels()
{
   int numPages = p_notebook->GetPageCount();
   if (numPages == 0) {
   }
}


/** The calculation that runs all umbrella windows (#1506): its input is not
 * one run's .mdp, which is all a Save here could write. */
static bool runsAllWindows(ITaskModel *model)
{
   Resource *task = model ? EDSIFactory::getResource(EcceURL(model->getUrl())) : 0;
   return task && task->getProp(UmbrellaWindows::propName("role")) == "windows";
}


/**
 * Disable the gui depending on the state.
 * @param state new state that will be taking effect.
 * @todo optimize so call is not made if there is no effective change
 */
void MDEdBase::updateDisabledState(ResourceDescriptor::RUNSTATE state, bool forceMsg)
{
   const bool windows = runsAllWindows(p_model);
   if (windows && !p_windowsSaid) {
      p_feedback->setMessage("This calculation runs all umbrella windows in one job, with the settings of the pull run. They cannot be changed here: make it again on the Umbrella sampling page of the pull run.", WxFeedback::INFO);
      p_windowsSaid = true;
   }
   if (windows && state < ResourceDescriptor::STATE_SUBMITTED) {
      state = ResourceDescriptor::STATE_SUBMITTED;
      forceMsg = false;
   }

   if (p_gmxInputs != 0) {
      p_gmxInputs->setEditable(state < ResourceDescriptor::STATE_SUBMITTED);
   }
   if (p_gmxRun != 0) {
      p_gmxRun->setEditable(state < ResourceDescriptor::STATE_SUBMITTED);
   }

   if (state >= ResourceDescriptor::STATE_SUBMITTED) {
      setFrameCustomDisabledStyle(false);
      if (forceMsg ||
          (state>p_lastState && state==ResourceDescriptor::STATE_SUBMITTED)) {
         p_feedback->setMessage("This calculation is read only and setup cannot be changed without terminating during the run or resetting after completion.", WxFeedback::INFO);
         p_lastState = state;
      }
   } else {
      setFrameCustomDisabledStyle(true);
   }

   // A few buttons should never be disabled
   ewxButton *btn = ((ewxButton*)FindWindow(ID_BUTTON_BUILDER));
   btn->setCustomDisabledStyle(true);
   btn = ((ewxButton*)FindWindow(ID_BUTTON_FINALEDIT));
   btn->setCustomDisabledStyle(true);
}



/**
 * Functions created to handle the message area
 */
void MDEdBase::processSave()
{
   // Maybe the lock icon is showing in which case just ignore the user action
   if (p_feedback->getEditStatus() == WxFeedback::MODIFIED) {
      ResourceDescriptor::RUNSTATE state = p_feedback->getRunState();
      if (state <= ResourceDescriptor::STATE_READY) {
         try {
            MdTask *task
               = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_model->getUrl()));
            saveModelAndInputFile(task);
         } catch (EcceException& ex) {
            p_feedback->setMessage(ex.what(), WxFeedback::ERROR);
         }
      } else {
         p_feedback->setMessage("This calculation is running or complete.  Changes can no longer be saved.", WxFeedback::ERROR);
      }
   }
}

/**
 * Functions created to handle the message area
 */
void MDEdBase::doSaveButtonClick(wxCommandEvent &event)
{
   processSave();
}


/**
 * Save the model, generate and save input file.
 */
void MDEdBase::saveModelAndInputFile(MdTask *task)
{
   if (task && !runsAllWindows(p_model)) {
      MDCompositeModel& model = getMDModel();

      // can throw an exception
      task->setTaskModel(&model);

      // If we got this far, the save was succesful
      setSaveState(false);

      if (p_feedback->getRunState() == ResourceDescriptor::STATE_READY) {
        // can throw an exception
        generateInputFile(task);
      }
   }
}

/**
 *  Enable or disable the Final Edit and Launch buttons
 *  @param flag: if true, enable buttons otherwise disable them
 */
void MDEdBase::enableLaunch(bool flag)
{
  p_launchWanted = flag;

  // A GROMACS task cannot run without its topology and structure; say so
  // here, where the user is looking, rather than at the failed launch.
  if (flag && p_isGromacs && p_gmxInputs != 0) {
    string why;
    if (!p_gmxInputs->inputsReady(why)) {
      flag = false;
      p_feedback->setMessage("Launch is not possible yet: " + why +
                             (p_gmxInputs->builtNotRun() ? "" : " Attach them on the Inputs tab."),
                             WxFeedback::WARNING);
      p_inputsWarned = true;
    } else if (p_inputsWarned) {
      //  The inputs from earlier tasks are often found after the first
      //  check; a stale warning beside an enabled Launch misleads.
      p_feedback->clearMessage();
      p_inputsWarned = false;
    }
  }

  ewxButton* finalEdit = ((ewxButton*)FindWindow(ID_BUTTON_FINALEDIT));
  ewxButton* launch = ((ewxButton*)FindWindow(ID_BUTTON_LAUNCH));
  if (flag) {
    finalEdit->Enable(true);
    launch->Enable(true);
  } else {
    finalEdit->Enable(false);
    launch->Enable(false);
  }
}

void MDEdBase::gromacsInputsChanged()
{
  if (takeRunSettings(true)) {
    refreshGUI();
    applyCodeProfile(true);
    setSaveState(false);
  }
  if (p_gmxRun) p_gmxRun->refreshChains();
  enableLaunch(p_launchWanted);
}


//  The settings of a model as text, without the mark of those taken over.
static string settingsText(MdTask *task, MDCompositeModel& model)
{
  InteractionModel *im = model.getInteractionModel();
  const GromacsRun run = im->getGromacsRun();
  GromacsRun bare = run;
  bare.taken = "";
  im->setGromacsRun(bare);
  const string xml = task->serializeModel(&model);
  im->setGromacsRun(run);
  const string::size_type from = xml.find("<Interaction>");
  return from == string::npos ? xml : xml.substr(from, xml.rfind('>') + 1 - from);
}

//  The same on every platform, as it is stored with the task (FNV-1a).
static string markOf(const string& text)
{
  unsigned long long h = 14695981039346656037ULL;
  for (size_t i = 0; i < text.size(); i++) {
    h ^= (unsigned char)text[i];
    h *= 1099511628211ULL;
  }
  std::ostringstream o;
  o << std::hex << h;
  return o.str();
}

bool MDEdBase::takeRunSettings(bool store)
{
  if (!p_isGromacs || p_gmxInputs == 0 || p_model == 0) return false;
  MDCompositeModel& model = getMDModel();
  InteractionModel *im = model.getInteractionModel();
  MdTask *task = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_model->getUrl()));
  if (task == 0 || im == 0 || task->getState() > ResourceDescriptor::STATE_READY)
    return false;

  const string head = p_gmxInputs->topologyHead();
  if (head.find("ECCE-RUN") == string::npos) return false;

  GromacsMDModel fresh(p_panelSet);
  fresh.setUrl(p_model->getUrl());
  FragmentSummary fragSum;
  task->getFragmentSummary(fragSum);
  fresh.getInteractionModel()->setDefaultGrid(fragSum);
  const string now = settingsText(task, model), before = task->serializeModel(&model);
  if (now != settingsText(task, fresh) && markOf(now) != im->getGromacsRun().taken)
    return false;                          // the user's own settings stay

  SDirectory *dir = TempStorage::getTempDirectory("ECCErunlines");
  if (dir == 0) return false;
  bool changed = false;
  string said;
  try {
    const string old = dir->path() + "/model.xml", top = dir->path() + "/topol.top",
                 next = dir->path() + "/new.xml";
    {
      const string xml = task->serializeModel(&fresh);
      ofstream m(old.c_str(), std::ios::binary), t(top.c_str(), std::ios::binary);
      m << xml.substr(0, xml.rfind('>') + 1) << "\n";
      t << head;
    }
    vector<string> argv = Spawn::script(Ecce::codeFile(Ecce::CodeParsers, "gmx_run_lines.py"));
    argv.push_back(old);
    argv.push_back(top);
    argv.push_back(next);
    Spawn::Options o;
    o.noInput = true;
    o.timeout = 60;
    Spawn::Result r = Spawn::run(argv, o);
    string xml;
    {
      ifstream is(next.c_str(), std::ios::binary);
      if (is) StringConverter::streamToText(is, xml);
    }
    if (!r.ok()) {
      p_feedback->setMessage("The topology asks for settings of its own, and they could not be read: "
                             "compare them with the tabs before you launch.", WxFeedback::WARNING);
    } else if (!xml.empty()) {
      said = r.out.substr(0, r.out.find('\n'));
      model.reset();
      im->setDefaultGrid(fragSum);
      EcceMap props;
      NWChemMDModelXMLizer().deserialize(xml, model, props);
      GromacsRun run = im->getGromacsRun();
      run.taken = markOf(settingsText(task, model));
      im->setGromacsRun(run);
      changed = task->serializeModel(&model) != before;
      if (changed && store) {
        task->setTaskModel(&model);
        if (getMDModel().getDynamicsModel() == 0 ||
            getMDModel().getDynamicsModel()->getDataSteps() > 0)
          generateInputFile(task);
      }
    }
  } catch (EcceException& ex) {
    said = "";
    p_feedback->setMessage(ex.what(), WxFeedback::ERROR);
  }
  dir->remove();
  delete dir;
  if (!said.empty()) p_feedback->setMessage(said, WxFeedback::INFO);
  return changed;
}


void MDEdBase::gromacsStructureAttached(bool endless)
{
  InteractionModel *imodel = getMDModel().getInteractionModel();
  if (endless && imodel && imodel->getPeriodicMolecules() ==
                           InteractionModel::PERIODICMOL) {
    imodel->setPeriodicMolecules(1);
    refreshGUI();
  }
}


void MDEdBase::registerPages()
{
   p_pages.clear();
   for (size_t i = 0; i < p_notebook->GetPageCount(); i++) {
      PageEntry e = { p_notebook->GetPage(i), p_notebook->GetPageText(i), true };
      p_pages.push_back(e);
   }
}


void MDEdBase::setPageShown(wxWindow *page, bool show)
{
   int pos = 0;
   for (size_t i = 0; i < p_pages.size(); i++) {
      if (p_pages[i].win != page) {
         if (p_pages[i].shown) pos++;
         continue;
      }
      if (p_pages[i].shown == show) return;
      p_pages[i].shown = show;
      if (show) {
         p_notebook->InsertPage(pos, page, p_pages[i].title);
         page->Show();
      } else {
         p_notebook->RemovePage(pos);
         page->Hide();
      }
      return;
   }
}


// A GROMACS Dynamics task that follows another Dynamics task carries on the
// simulation clock: the next .mdp's tinit starts where the previous
// run ended.  The provider's stored .mdp is the only place that end state is
// written, so it is read here and injected into the model XML that
// generateInputFile pipes to md.gmxtask.  No provider (or a provider that is
// not a GROMACS Dynamics task) means the clock starts at 0.
static string providerClockXml(MdTask *task)
{
  if (task == 0) return "";
  if (task->getApplicationType() != ResourceDescriptor::AT_GROMACS) return "";
  ResourceDescriptor::CONTENTTYPE ct = task->getContentType();
  if (ct != ResourceDescriptor::CT_MDDYNAMICS &&
      ct != ResourceDescriptor::CT_MDEQUILIBRATE) return "";

  Session *s = task->getSession();
  MdTask *prov = s ? dynamic_cast<MdTask*>(task->getInputProvider(s)) : 0;
  if (prov == 0) return "";
  if (prov->getApplicationType() != ResourceDescriptor::AT_GROMACS) return "";
  ResourceDescriptor::CONTENTTYPE pct = prov->getContentType();
  if (pct != ResourceDescriptor::CT_MDDYNAMICS &&
      pct != ResourceDescriptor::CT_MDEQUILIBRATE) return "";

  istream *is = prov->getDataFile(JCode::PRIMARY_INPUT);
  if (is == 0) return "";
  string text;
  StringConverter::streamToText(*is, text);
  delete is;

  double dt = 0, tinit = 0;
  long nsteps = 0, initStep = 0;
  string pull;                    // what a pull after this one must know
  bool pulls = false;
  std::istringstream in(text);
  string line;
  while (std::getline(in, line)) {
    size_t eq = line.find('=');
    if (eq == string::npos) continue;
    string key = line.substr(0, eq);
    size_t b = key.find_first_not_of(" \t");
    size_t e = key.find_last_not_of(" \t");
    if (b == string::npos) continue;
    key = key.substr(b, e - b + 1);
    //  grompp matches .mdp option names with - and _ alike and without
    //  regard to case (as the extra-line merge does), so a key a user wrote
    //  as "DT" or "init_step" is the same key here.
    for (size_t i = 0; i < key.size(); i++) {
      if (key[i] == '_') key[i] = '-';
      else if (key[i] >= 'A' && key[i] <= 'Z') key[i] += 'a' - 'A';
    }
    string whole = line.substr(eq + 1, line.find(';', eq) - eq - 1);
    if (key.compare(0, 4, "pull") == 0 || key == "dt" || key == "nsteps" ||
        key == "tinit" || key == "init-step") {
      pull += key + " =";
      for (size_t i = 0; i < whole.size(); i++) {
        if (whole[i] == '&') pull += "&amp;";
        else if (whole[i] == '<') pull += "&lt;";
        else if (whole[i] == '>') pull += "&gt;";
        else if (whole[i] != '\r') pull += whole[i];
      }
      pull += "&#10;";
    }
    std::istringstream vs(line.substr(eq + 1));
    string val;
    vs >> val;                    // first whitespace-delimited token
    if (val.empty() || val[0] == ';') continue;
    size_t semi = val.find(';');
    if (semi != string::npos) val = val.substr(0, semi);
    if (key == "dt") dt = atof(val.c_str());
    else if (key == "nsteps") nsteps = atol(val.c_str());
    else if (key == "tinit") tinit = atof(val.c_str());
    else if (key == "init-step") initStep = atol(val.c_str());
    else if (key == "pull") pulls = val[0] == 'y' || val[0] == 'Y';
  }

  std::ostringstream os;
  //  GROMACS's clock is tinit + (init-step + step) * dt; older stored runs
  //  have both, and the times in their results are of that clock.
  os.precision(12);
  os << "<ProviderEndTime>" << (tinit + (initStep + nsteps) * dt)
     << "</ProviderEndTime>";
  if (pulls) {
    //  md.gmxtask decides whether a pull after it goes on with its spring;
    //  a stored point (time, coordinate, force) says where that spring was.
    os << endl << "<ProviderPull>" << pull << "</ProviderPull>";
    PropVector *t = dynamic_cast<PropVector*>(prov->getProperty("PULLTIME"));
    PropVector *x = dynamic_cast<PropVector*>(prov->getProperty("PULLDIST"));
    PropVector *f = dynamic_cast<PropVector*>(prov->getProperty("PULLFORCE"));
    if (t && x && f && !t->values().empty() && !x->values().empty() &&
        !f->values().empty()) {
      os << endl << "<ProviderPullPoint>" << t->values().front() << " "
         << x->values().front() << " " << f->values().front()
         << "</ProviderPullPoint>";
    }
  }
  return os.str();
}

/**
 * Re-generate the input file from the model and upload it to the data server.
 * @throw IOException if the input file generation failed for some reason or
 *       we couldn't upload the data.
 */
string MDEdBase::inputText(MdTask *task)
{
   MDCompositeModel& model = getMDModel();

   const JCode *codecap = task->application();
   if (codecap == 0) {
     throw IOException("Could not find code cap file", WHERE);
   }

   string modelXml = task->serializeModel(&model);

   // A chained task continues the provider's clock: insert the provider's
   // end state just before the root element closes, where md.gmxtask reads
   // it from the Top section.
   string clockXml = providerClockXml(task);
   if (!clockXml.empty()) {
     string::size_type pos = modelXml.rfind("</NWChemMDModel>");
     if (pos != string::npos) modelXml.insert(pos, clockXml);
   }

   // Write the model to a file
   SFile *tmpModel = TempStorage::getTempFile();
   ofstream outfile(tmpModel->path().c_str());
   outfile << modelXml;
   outfile.flush();
   outfile.close();

   // Run the conversion script
   SFile *tmpInput = TempStorage::getTempFile();
   string inputGenFile;
   codecap->get_string("TaskInputGenerator", inputGenFile);
   if (inputGenFile.empty()) {
     throw IOException("Could not find input generator file name", WHERE);
   }
   Spawn::Options o;
   o.inputFile = tmpModel->path();
   o.outputFile = tmpInput->path();
   int istatus = Spawn::run(
      Spawn::script(Ecce::codeFile(Ecce::CodeParsers, inputGenFile)), o).status;
   string text;
   {
      ifstream is(tmpInput->path().c_str(), std::ios::binary);
      StringConverter::streamToText(is, text);
   }
   tmpInput->remove();
   delete tmpInput;
   tmpModel->remove();
   delete tmpModel;
   if (istatus != 0) {
      throw IOException("Input file generation failed.", WHERE);
   }
   return text;
}

void MDEdBase::generateInputFile(MdTask *task)
{
   if (runsAllWindows(p_model)) return;
   std::istringstream ifs(inputText(task));
   const JCode *codecap = task->application();

   // copy input file to web server
   TypedFile inputFileType = codecap->getCodeFile(JCode::PRIMARY_INPUT);
   string inputFile = inputFileType.name();
   if (inputFile.empty()) {
     throw IOException("Could not find primary input file name", WHERE);
   }
   if (!task->putInputFile(inputFile, &ifs)) {
      p_feedback->setMessage("Failed to save input file", WxFeedback::ERROR);
   } else {
     // Lisong 07/24/06: It wasn't sending message, now Task will.
     // Would this cause problem?
      task->setState(ResourceDescriptor::STATE_READY);
      setRunState(ResourceDescriptor::STATE_READY);
   }
}

void MDEdBase::stageForCheck(MdTask *, const string& dir)
{
   p_checkedBuilt = p_gmxInputs != 0 && p_gmxInputs->stage(dir);
}

string MDEdBase::checkText()
{
   MdTask *task = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_model->getUrl()));
   if (task == 0) return "No task is open.";
   const JCode *codecap = task->application();
   string checker;
   if (codecap != 0) codecap->get_string("InputChecker", checker);
   if (checker.empty()) return "There are no checks for this kind of task.";

   wxBusyCursor busy;
   SDirectory *dir = TempStorage::getTempDirectory("ECCEverify");
   if (dir == 0) return "The checks need a temporary folder, and none could be made.";
   string said;
   try {
      const string name = codecap->getCodeFile(JCode::PRIMARY_INPUT).name();
      {
         ofstream out((dir->path() + "/" + name).c_str(), std::ios::binary);
         out << inputText(task);
      }
      stageForCheck(task, dir->path());
      vector<string> argv = Spawn::script(Ecce::codeFile(Ecce::CodeParsers, checker));
      argv.push_back("-c");
      argv.push_back(name);
      Spawn::Options o;
      o.dir = dir->path();
      o.noInput = true;
      o.err = Spawn::WITH_OUTPUT;
      o.timeout = 60;
      Spawn::Result r = Spawn::run(argv, o);
      said = r.ok() && !r.out.empty() ? r.out :
         "The checks could not be run" +
         (r.problem.empty() ? "." : ": " + r.problem) + "\n" + r.out;
      if (p_checkedBuilt)
         said += "\nPrepare has not run yet: the system was checked as it was built there. "
                 "Run Prepare before this task.";
   } catch (EcceException& ex) {
      said = string("The input could not be written: ") + ex.what();
   }
   dir->remove();
   delete dir;
   return said;
}

void MDEdBase::OnVerifyClick(wxCommandEvent&)
{
   wxDialog dlg(this, wxID_ANY, _("Verify"), wxDefaultPosition, wxSize(640, 360),
                wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
   wxBoxSizer *col = new wxBoxSizer(wxVERTICAL);
   wxTextCtrl *text = new wxTextCtrl(&dlg, wxID_ANY,
       wxString::FromUTF8(checkText().c_str()), wxDefaultPosition, wxDefaultSize,
       wxTE_MULTILINE | wxTE_READONLY | wxTE_BESTWRAP);
   text->SetInsertionPoint(0);
   col->Add(text, 1, wxEXPAND | wxALL, 8);
   col->Add(dlg.CreateStdDialogButtonSizer(wxCLOSE), 0, wxEXPAND | wxALL, 8);
   dlg.SetSizer(col);
   dlg.SetEscapeId(wxID_CLOSE);
   dlg.ShowModal();
}


void MDEdBase::OnExitClick( wxCommandEvent& event )
{
    // This generates window close so no need to repeat save code here.
    Close(true);

    event.Skip();
}



void MDEdBase::OnSaveClick( wxCommandEvent& event )
{
  doSaveButtonClick(event);
}


void MDEdBase::OnMenuSupportClick( wxCommandEvent& event )
{
  BrowserHelp help;
  help.showFeedbackPage();
}

void MDEdBase::OnMenuHelpClick( wxCommandEvent& event )
{
  // title is "NWChem MD <Task>".  Remove spaces to make a better help key
  string helpkey = getTitle();
  size_t ind;
  while ((ind = helpkey.find(' ')) != string::npos)
    helpkey.erase(ind, 1);

  WxHelpViewer::showKey(helpkey);
}

/**
 * Disables GUI.
 */
void MDEdBase::clearContext()
{
   p_notebook->Disable();
}

void MDEdBase::setContext(const string& urlstr)
{
  ResourceDescriptor::RUNSTATE state = ResourceDescriptor::STATE_CREATED;
  if (p_model) {

    // Check if the context is the same as the existing one and bail
    // if it is because there is no need to reset the context
    if (urlstr == p_model->getUrl())
      return;

    // Get task model from db (deserialize)
    MdTask *mdTask =  dynamic_cast<MdTask*>(EDSIFactory::getResource(EcceURL(urlstr)));

    // The task decides which code's model and controls the window shows
    if (mdTask != 0) {
      selectCode(mdTask->getApplicationType() ==
                 ResourceDescriptor::AT_GROMACS);
    }

    // Set model's url
    p_model->setUrl(urlstr);

    if (mdTask != 0) {
      try {
        FragmentSummary fragSum;
        mdTask->getFragmentSummary(fragSum);
        getMDModel().getInteractionModel()->setDefaultGrid(fragSum);

        state = mdTask->getState();
        p_feedback->setRunState(state);
        updateDisabledState(p_feedback->getRunState(), true);
        EcceURL url = mdTask->getURL();
        EDSIServerCentral servers;
        p_feedback->setContextLabel(servers.mapURLtoName(url));
        p_feedback->setContextURL(url);

        mdTask->getTaskModel(*p_model);

        if (p_isGromacs && p_gmxInputs != 0) {
          p_gmxInputs->setContext(urlstr);
          takeRunSettings(true);
        }

        // Until the user chooses, periodic molecules are on only where a
        // molecule runs through the cell's wall: a protein or a liquid in its
        // box would get a mineral's compressibility.  Otherwise it is left
        // unchosen, as the structure is often attached after the editor opens.
        if (fragSum.bondedAcrossCell()) gromacsStructureAttached(true);

        // See if no input file exists yet - if not, then generate
        vector<EcceURL> files = mdTask->getDataFiles(JCode::PRIMARY_INPUT);
        if (files.size() == 0) {
           // only dynamics tasks have required input before an input file
           // can be generated
           if (mdTask->getContentType() != ResourceDescriptor::CT_MDDYNAMICS) {
             generateInputFile(mdTask);
           } else {
             MDCompositeModel& mdModel = getMDModel();
             DynamicsModel *dynModel = mdModel.getDynamicsModel();
             if (dynModel) {
                // only generate an input file if the number of data
                // steps is set
                if (dynModel->getDataSteps() > 0)
                  generateInputFile(mdTask);
             }
           }
        }

        p_msgDispatcher->setPollContext(urlstr);

        if (p_isGromacs && p_gmxInputs != 0) {
          gromacsInputsChanged();
        }
      }
      catch (...) {
        mdTask = 0;
        throw EcceException("Deserialize model failed", WHERE);
      }
      mdTask = 0;
    }

    //Refresh GUI with model
    refreshGUI();

    // refreshing shows controls again that have no meaning for GROMACS
    if (p_isGromacs) {
      applyCodeProfile(true);
    }


  }

  // set the help menu item label based on the task title
  wxMenuItem *item = 0;
  wxMenuBar *menuBar = GetMenuBar();
  if (menuBar) {
    string text = "on " + getTitle() + "...";
    item = menuBar->FindItem(ID_MENU_HELP);
    item->SetItemLabel(text);
  }
  getTitle();

  // Do these last after filling gui since it can trigger callbacks
  setSaveState(false);

  if (state >= ResourceDescriptor::STATE_SUBMITTED) {
     p_feedback->setEditStatus(WxFeedback::READONLY);
  } else {
     p_feedback->setEditStatus(WxFeedback::EDIT);
  }

}


/**
 *  Does nothing.
 *  Subclasses should override.
 */
void MDEdBase::refreshGUI()
{
}



/**
 * Changes gui to show the user whether there are unsaved changes.
 */
void MDEdBase::setSaveState(bool unsavedChanges)
{
   if (!p_ignoreCodeEventsFlag) {
      wxMenuItem *item = 0;
      wxMenuBar *menuBar = GetMenuBar();
      if (menuBar) {
         item = menuBar->FindItem(wxID_SAVE);
      }

      // Make sure we aren't locked.  But do it always if this is a call
      // to set it to false so we don't have to worry about order dependencies
      // between the state and edit state
      if (!unsavedChanges || (unsavedChanges &&
            p_feedback->getEditStatus() != WxFeedback::READONLY)) {
         if (item) item->Enable(unsavedChanges);
         if (unsavedChanges) {
            p_feedback->setEditStatus(WxFeedback::MODIFIED);
         }  else {
            p_feedback->setEditStatus(WxFeedback::EDIT);
         }
      }
   }
}


/**
 * Set calculation state on data server, update feedback area,
 * and notify others that the state has changed.
 */
void MDEdBase::setRunState(ResourceDescriptor::RUNSTATE state)
{
   string url = p_model->getUrl();
   MdTask *mdTask =
      dynamic_cast<MdTask*>(EDSIFactory::getResource(EcceURL(url)));
   if (mdTask) {
      mdTask->setState(state);
      // Call before actually changing state so it can decide whether
      // or not to post a message
      updateDisabledState(state);

      p_feedback->setRunState(state);

      // enable/disable final edit and launch buttons based on state
      enableLaunch(state >= ResourceDescriptor::STATE_READY);
   }
}


/**
 * Determines if there are unsaved changes.
 * This just looks at the gui indicators so don't do something like
 * call isUnsavedState to determine whether to call setSaveState.
 */
bool MDEdBase::isUnsavedState()
{
  return (p_feedback->getEditStatus() == WxFeedback::MODIFIED);
}

WxFeedback& MDEdBase::getFeedback()
{
   return *p_feedback;
}

string MDEdBase::extraMdpValue(const string& key) const
{
   const InteractionModel *im = getMDModel().getInteractionModel();
   if (!p_isGromacs || im == 0) return "";
   auto trim = [](const string& s) {
      const size_t b = s.find_first_not_of(" \t\r");
      return b == string::npos ? string() : s.substr(b, s.find_last_not_of(" \t\r") - b + 1);
   };
   std::istringstream in(im->getGromacsRun().extraMdp);
   string line, value;
   while (std::getline(in, line)) {
      line = line.substr(0, line.find(';'));
      const size_t eq = line.find('=');
      if (eq == string::npos) continue;
      string name = trim(line.substr(0, eq));            // grompp takes - and _ and any case
      for (char& c : name) c = c == '_' ? '-' : (char)tolower((unsigned char)c);
      if (name == key) value = trim(line.substr(eq + 1));
   }
   return value;
}


void MDEdBase::notifyChange()
{
  // no-op for apps that don't have special processing
}


bool MDEdBase::Show(bool show)
{
   if (ToolTabs::hosts(this)) {
      if (show) ToolTabs::select(this);
      return true;
   }
   return MDEdBaseGUI::Show(show);
}


void MDEdBase::Raise()
{
   if (ToolTabs::hosts(this)) ToolTabs::select(this);
   else MDEdBaseGUI::Raise();
}


void MDEdBase::SetTitle(const wxString& title)
{
   MDEdBaseGUI::SetTitle(title);
   ToolTabs::setTitle(this, title);
}


bool MDEdBase::Destroy()
{
   ToolTabs::release(this, false);
   return MDEdBaseGUI::Destroy();
}


wxMenuBar *MDEdBase::GetMenuBar() const
{
   return ToolTabs::menuBar(this, wxFrame::GetMenuBar());
}


wxWindow *MDEdBase::FindWindow(long id) const
{
   wxWindow *page = ToolTabs::client(this);
   return page ? page->FindWindow(id) : wxFrame::FindWindow(id);
}


void MDEdBase::_invokeMCB(JMSMessage& msg)
{
   if (msg.containsProperty("calcurl")) {
      string url = msg.getProperty("calcurl");
      setContext(url);
      p_msgDispatcher->setPollContext(url);
      Raise();
   }
}

void MDEdBase::_quitMCB(JMSMessage& msg)
{
   if (msg.getSender().getName() == GATEWAY) {
      // save window location
      Preferences prefs(getAppName());
      if (!ToolTabs::hosts(this)) saveWindowSettings(getAppName(), prefs, false);
      prefs.saveFile();

      Destroy();
   }
}

/**
 * Respond to request for identification.
 * Return tool name and context information.
 *
 */
void MDEdBase::_identifyMCB(JMSMessage&)
{
   ostrstream os;
   os << getTitle();

   // Add context info if we have context
   if (p_model != 0) {
      EcceURL url(p_model->getUrl());
      os << ": " << EDSIServerCentral().mapURLtoName(url);
   }
   os << ends;

   JMSPublisher publisher(getAppName());
   JMSMessage *msg = publisher.newMessage();
   msg->addProperty("info",os.str());
   publisher.publish("ecce_identify_reply", *msg);
   delete msg;
}


/**
 * Handle the preference change message which indicates a unit family change.
 */
void MDEdBase::_prefsMCB(JMSMessage& msg)
{
   ewxWindowUtils::processGlobalPreferenceChange(this);
}




/**
 * State has changed.
 */
void MDEdBase::_stateMCB(JMSMessage& msg)
{
   string url = msg.getProperty("url");

   if (url == p_model->getUrl()) {
     // Update EDSIFactory Pool
     EDSIFactory::changePoolResource(url);

     string statestr = msg.getProperty("state");
     ResourceDescriptor::RUNSTATE state = ResourceUtils::stringToState(statestr);
     p_feedback->setRunState(state);
     updateDisabledState(state);
     if (state >= ResourceDescriptor::STATE_SUBMITTED) {
        p_feedback->setEditStatus(WxFeedback::READONLY);
     } else if (!isUnsavedState()) {
        p_feedback->setEditStatus(WxFeedback::EDIT);
     }
   }
}

/**
 *  Selection has changed
 */
void MDEdBase::_molSelectionMCB(JMSMessage& msg)
{
  string url = msg.getProperty("url");
  istrstream is(msg.getProperty("frag_sum").c_str());
  if (is) {
    is >> p_fragSummary;
  }
}

/**
 * An object was deleted.
 * If it was our object, clear and disable the gui.
 */
void MDEdBase::_removeMCB(JMSMessage& msg)
{
   string urlstr = msg.getProperty("url");

   if (p_model) {
      EcceURL url = p_model->getUrl();
      if (url.isChildOrMe(urlstr)) {
        p_feedback->setMessage("The calculation or a parent project "
                               "has been deleted.", WxFeedback::WARNING);
        clearContext();

        // Update EDSIFactory Pool
        EDSIFactory::removePoolResource(urlstr);
     }
   }
}



/**
 * An object was renamed.
 * If it was our object, reset variables.
 */
void MDEdBase::_renameMCB(JMSMessage& msg)
{
   string oldURL = msg.getProperty("oldurl");
   string newURL = msg.getProperty("newurl");

   if (p_model) {
      string calcurl = p_model->getUrl();
      if (EcceURL(calcurl).isChildOrMe(oldURL)) {
         // Update EDSIFactory Pool
         EDSIFactory::renamePoolResource(oldURL, newURL);
         calcurl.replace(0, oldURL.length(), newURL);
         p_model->setUrl(calcurl);

         // Update the path in the feedback area
         p_feedback->setContextLabel(EDSIServerCentral().mapURLtoName(calcurl));
         p_feedback->setContextURL(calcurl);
         p_msgDispatcher->setPollContext(p_model->getUrl());
      }
   }
}


/**
 * State color preferences have changed.
 * Update state icon in feedback area.
 */
void MDEdBase::_statePrefsMCB(JMSMessage& msg)
{
   p_feedback->readPreferences();
}


/**
 * Authorization cache needs to be updated.
 */
void MDEdBase::_authMCB(JMSMessage& msg, const string& callerID)
{
   AuthCache::getCache().msgIn(msg, callerID);
}



void MDEdBase::initializeModel()
{
   p_isGromacs = false;
   p_model = new NWChemMDModel(p_panelSet);
}



MDCompositeModel& MDEdBase::getMDModel() const
{
   return (MDCompositeModel&)*p_model;
}


string MDEdBase::codeTitle() const
{
   return p_isGromacs ? "GROMACS" : "NWChem";
}


void MDEdBase::bindModels()
{
}


void MDEdBase::applyCodeProfile(bool gromacs)
{
}


void MDEdBase::selectCode(bool gromacs)
{
   if (gromacs == p_isGromacs && p_model != 0) return;

   MDCompositeModel *old = (MDCompositeModel*)p_model;
   if (gromacs) {
      p_model = new GromacsMDModel(p_panelSet);
   } else {
      p_model = new NWChemMDModel(p_panelSet);
   }
   if (old) {
      p_model->setUrl(old->getUrl());
   }
   p_isGromacs = gromacs;
   bindModels();
   applyCodeProfile(gromacs);
   if (p_gmxInputs != 0) {
      setPageShown(p_gmxInputs->GetParent(), gromacs);
      if (gromacs) p_notebook->SetSelection(0);
   }
   if (p_gmxRun != 0) setPageShown(p_gmxRun->GetParent(), gromacs);
   if (p_verify != 0) {
      p_verify->Show(gromacs);
      p_verify->GetParent()->Layout();
      //  The frame was fitted before this button was there.
      if (gromacs && GetSizer() != 0) {
         const int need = GetSizer()->CalcMin().x;
         if (GetMinClientSize().x < need) SetMinClientSize(wxSize(need, GetMinClientSize().y));
         if (GetClientSize().x < need) SetClientSize(need, GetClientSize().y);
      }
   }
   delete old;

   SetTitle(wxString::FromUTF8(("ECCE " + getTitle()).c_str()));
}

void MDEdBase::taskAppShow()
{
   Show(true);
}
void MDEdBase::taskAppDestroy()
{
   // save window location
   Preferences prefs(getAppName());
   if (!ToolTabs::hosts(this)) saveWindowSettings(getAppName(), prefs, false);
   prefs.saveFile();

   Destroy();
}
void MDEdBase::taskAppRaise()
{
   Raise();
}

void MDEdBase::setUnitFamily(const string& family)
{
   ewxWindowUtils::setUnitFamily(this,family);
   if (!ToolTabs::layout(this)) Fit();
}

string MDEdBase::getTitle() const
{
   ResourceDescriptor& rd = ResourceDescriptor::getResourceDescriptor();
   ResourceTool *tool = rd.getTool(getAppName());
   return tool->getLabel();
}


void MDEdBase::OnCloseWindow( wxCloseEvent& event )
{
   doQuit(false, true);
   //  Cancel in the save question keeps the window: say so, or the
   //  Organizer's Quit (#983, one process) takes the close as done.
   if (!wxTheApp->IsScheduledForDestruction(this) && event.CanVeto())
      event.Veto();
}


MDEdBase::~MDEdBase()
{
   ToolTabs::release(this, false);
   //  In one process the window's dispatcher must go with it, or its
   //  subscriptions call into a deleted frame (#983); a program of its own
   //  ends with its window anyway.
   if (MqttLink::localDelivery()) delete p_msgDispatcher;
}


WxJMSMessageDispatch *MDEdBase::openInProcess(MDEdBase *editor)
{
   WxJMSMessageDispatch *d = editor->p_msgDispatcher;
   if (!d) return 0;
   // Before the first Show, so the window is never mapped as a frame.
   ToolTabs::open(editor, 0, wxString::FromUTF8(editor->getTitle().c_str()),
                  "mdeditors");
   editor->Show(true);
   InProcessTools::track(editor->getAppName(), d, editor);
   return d;
}


/**
 * quit but first handle any unsaved changes.
 * @param force without prompting even if error occurs during save
 * @todo implement force param
 */
void MDEdBase::doQuit(bool force, bool notifyEditor)
{
   if (p_feedback->getEditStatus() == WxFeedback::MODIFIED) {
      ewxMessageDialog prompt(this,"You have unsaved changes!  Do you "
        "want to save your changes?", "ECCE Save Changes",
        wxYES_NO | wxCANCEL | wxICON_QUESTION);
      int status = prompt.ShowModal();
      if (status == wxID_YES) {
         try {
            MdTask *task = 
               dynamic_cast<MdTask*>(EDSIFactory::getResource(p_model->getUrl()));
            saveModelAndInputFile(task);
         } catch (EcceException& ex) {
            p_feedback->setMessage(ex.what(), WxFeedback::ERROR);
         }
      } else if (status == wxID_CANCEL) {
         // abort the quit - not sure if this will cause problems...
         return;
      }
   }

   if (notifyEditor) {
      notifyClose();
   }

   // save window location
   Preferences prefs(getAppName());
   if (!ToolTabs::hosts(this)) saveWindowSettings(getAppName(), prefs, false);
   prefs.saveFile();

   Destroy();
}


void MDEdBase::OnButtonBuilderClick( wxCommandEvent& event )
{
   try {

      ITaskModel& model = *p_model;
      MdTask *task = 
         dynamic_cast<MdTask*>(EDSIFactory::getResource(model.getUrl()));

      // Save if needed
      if (p_feedback->getEditStatus() == WxFeedback::MODIFIED) {
         saveModelAndInputFile(task);
      }

      string myname = GetName().ToStdString();
      JMSPublisher publisher(myname);
      JMSMessage *msg = publisher.newMessage();
      msg->addProperty("action","start");
      publisher.publish("ecce_activity",*msg);
      delete msg;

      // Send the start app request to gateway:
      Target gateway(GATEWAY, "");
      msg = publisher.newMessage(gateway);

      publisher.invoke(*msg, BUILDER, 0, model.getUrl());
   } catch (EcceException& ex) {
      p_feedback->setMessage(ex.what(), WxFeedback::ERROR);
   }
}


void MDEdBase::OnButtonFinaleditClick( wxCommandEvent& event )
{
   try {

     ITaskModel& model = *p_model;
     MdTask *task = dynamic_cast<MdTask*>(EDSIFactory::getResource(model.getUrl()));

     // Save if needed
     if (p_feedback->getEditStatus() == WxFeedback::MODIFIED) {
       saveModelAndInputFile(task);
     }

     istream* is = task->getDataFile(JCode::PRIMARY_INPUT);
     if (is) {
        bool roFlag = p_feedback->getRunState() >
                      ResourceDescriptor::STATE_READY;
        if (roFlag) {
          p_feedback->setMessage("Input file is read only.  "
                                 "Changes cannot be saved.", WxFeedback::INFO);
        } else {
          p_feedback->setMessage("In order for Final Edit changes to be"
                                 " applied you must launch the task "
                                 "without making any further changes.", 
                                 WxFeedback::INFO);
        }

        string text;
        StringConverter::streamToText(*is, text);
        delete is;

        string title = getTitle() + " Input";

        WxEditSessionMgr sessionMgr;
        sessionMgr.edit(text, "testing", this, roFlag, title.c_str());
     } else {
        p_feedback->setMessage("Input file not found.", WxFeedback::WARNING);
     }

   } catch (EcceException& ex) {
      p_feedback->setMessage(ex.what(), WxFeedback::ERROR);
   }
}



/**
 * EditListener interface.
 * An edit session has terminated.
 */
void MDEdBase::processEditCompletion(const EditEvent& ee)
{
   wxBusyCursor busy;
   ifstream ifs(ee.filename.c_str());

   string infile;
   TypedFile tinfile;
   MdTask *task = 
       dynamic_cast<MdTask*>(EDSIFactory::getResource(p_model->getUrl()));
   task->getDataFile(JCode::PRIMARY_INPUT, tinfile);
   infile = tinfile.name();

   if (!task->putInputFile(infile, &ifs)) {
      p_feedback->setMessage("Input file could not be copied back to DAV",
            WxFeedback::ERROR);
   } else {
     p_feedback->setMessage("The input file has been saved. Any changes "
            "you make to the gui will override your manual edits.",
            WxFeedback::INFO);
   }
   ifs.close();
}



void MDEdBase::OnButtonLaunchClick( wxCommandEvent& event )
{
   try {

      ITaskModel& model = *p_model;
      MdTask *task = 
         dynamic_cast<MdTask*>(EDSIFactory::getResource(model.getUrl()));

      // Save if needed
      if (p_feedback->getEditStatus() == WxFeedback::MODIFIED) {
         saveModelAndInputFile(task);
      }

      string myname = GetName().ToStdString();
      JMSPublisher publisher(myname);
      JMSMessage *msg = publisher.newMessage();
      msg->addProperty("action","start");
      publisher.publish("ecce_activity",*msg);
      delete msg;

      // Send the start app request to gateway:
      Target gateway(GATEWAY, "");
      msg = publisher.newMessage(gateway);

      publisher.invoke(*msg, LAUNCHER, 0, model.getUrl());
   } catch (EcceException& ex) {
      p_feedback->setMessage(ex.what(), WxFeedback::ERROR);
   }
}

/**
 *  Reset all parameters in the editor to their default values.
 */
void MDEdBase::OnButtonResetaClick( wxCommandEvent& event )
{
  ewxMessageDialog prompt(this,"Are you sure you want to reset all values?",
      "ECCE Reset All",wxYES_NO);
  int status = prompt.ShowModal();
  if (status == wxID_YES) {
    getMDModel().reset();
    takeRunSettings(false);
    refreshGUI();
  }
}

/**
 *  Reset all parameters in the current window to their default values.
 */
void MDEdBase::OnButtonResetwClick( wxCommandEvent& event )
{
  resetPanel();
}

/**
 *  Dummy function that must be overwritten in the individual applications.
 */
void MDEdBase::resetPanel()
{
}
