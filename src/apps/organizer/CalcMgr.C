/**
 * @file
 * @author Lisong Sun
 *
 * wxWidgets version of the Calculation Manager plus MD workflow support
 * 
 */

#if defined(__GNUG__) && !defined(__APPLE__)
#pragma implementation "CalcMgr.H"
#endif

// For compilers that support precompilation, includes "wx/wx.h".
#include "wx/wxprec.h"

#ifdef __BORLANDC__
#pragma hdrstop
#endif

#ifndef WX_PRECOMP
#include "wx/wx.h"
#include <unistd.h>
#endif
#ifdef __WXMSW__
#include "wx/msw/wrapwin.h"
#endif

#include "util/BackgroundWork.H"
#include "util/MqttLink.H"
#include "util/Filesystem.H"
#include <fstream>
#include <functional>
#include <typeinfo>
#if defined(__GNUC__) || defined(__clang__)
#include <cxxabi.h>
#endif
#include "ReleaseNotice.H"
#include <memory>
#include <algorithm>
#include <sstream>
#include <cstdint>
#include <ctime>
#include <iostream>
#include "wx/weakref.h"
#include "wx/aui/auibook.h"
using std::cerr;
using std::endl;

static bool offerStopServer(bool& inUse);
// The outcome of the local machine registration at startup, for "probe".
static std::string s_registerMessage;

#include <wx/stopwatch.h>
#include <wx/time.h>
#include <wx/dataobj.h>
#include <wx/clipbrd.h>
#include <wx/filename.h>
#include <wx/process.h>
#include <wx/utils.h>
#include <wx/dnd.h>
#include <wx/treectrl.h>

#include "util/LocalData.H"
#include "util/ServerList.H"
#include "wxgui/ewxExecute.H"
#include "wxgui/ewxModalGuard.H"
#include "wxgui/SeedMenus.H"
#include "SeedEditor.H"
#include "util/Seed.H"
#include "wxgui/AddServerDialog.H"
#include "wx/uiaction.h"
#include "wx/dcscreen.h"
#include "wx/dcmemory.h"
#include "tdat/AuthCache.H"
#include "util/SessionLease.H"
#include "util/WaitingJobs.H"
#include "comm/OpenSshTransport.H"
#include "util/Ecce.H"
#include "util/ErrMsg.H"
#include "util/Host.H"
#include "util/TypedFile.H"
#include "util/InvalidException.H"
#include "util/JMSMessage.H"
#include "util/JMSPublisher.H"
#include "util/MqttBroker.H"
#include "util/Preferences.H"
#include "util/PreferenceLabels.H"
#include "util/ResourceUtils.H"
#include "util/StringConverter.H"
#include "util/TDateTime.H"
#include "util/SFile.H"
#include "util/BrowserHelp.H"
#include "util/VizThumbnail.H"
#include "DockSetupDialog.H"
#include "wxgui/InProcessTools.H"
#include "wxgui/InputBlock.H"
#include "ToolStartup.H"
#include "wxgui/MainFrame.H"
#include "wxgui/ToolTabs.H"
#include "wxgui/WindowShot.H"
#include <wx/display.h>
#include <algorithm>
#include "wxgui/WxHelpViewer.H"
#include "wxgui/ewxReportProblem.H"
#include "util/EditEvent.H"
#include "util/NullPointerException.H"

#include "tdat/AuthCache.H"
#include "tdat/PropTSVecTable.H"
#include "tdat/RefMachine.H"
#include "tdat/QueueMgr.H"
#include "util/StringTokenizer.H"
#include "dsm/MdTrace.H"
#include "dsm/RunFolderCopy.H"
#include "dsm/ActivityLog.H"

#include "dsm/DavCalculation.H"
#include "dsm/NWChemMDModel.H"
#include "dsm/StoredCalcCopy.H"
#include "dsm/StoredFiles.H"
#include "dsm/Series.H"
#include "dsm/GromacsCalc.H"
#include "dsm/GromacsRunSettings.H"
#include "AnotherCodeDialog.H"
#include "dsm/CodeChoice.H"
static std::vector<std::pair<std::string, std::string> > anotherCodeList();
#include "dsm/SmilesBatch.H"
#include <wx/choicdlg.h>
#include "DockCompareWindow.H"
#include "QsarWindow.H"
#include "BatchSmilesDialog.H"
#include "dsm/SiteScreen.H"
#include "dsm/ScanPoint.H"
#include <wx/spinctrl.h>
#include <wx/radiobox.h>
#include "dsm/DeckWriter.H"
#include "dsm/BasisSteps.H"
#include "dsm/QstStructures.H"
#include "tdat/PropVector.H"
#include "dsm/CodeFactory.H"
#include "dsm/EDSIFactory.H"
#include "dsm/SftpEDSI.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/EDSIExporter.H"
#include "dsm/TreeCopy.H"
#include "dsm/EDSI.H"
#include "dsm/HistoryList.H"
#include "dsm/MdTask.H"
#include "dsm/ResourceType.H"
#include "dsm/UmbrellaWindows.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/Session.H"
#include "dsm/VDoc.H"
#include "dsm/ICalculation.H"
#include "dsm/LaunchInfoRows.H"
#include "dsm/OrbitalGuess.H"
#include "dsm/ChemistryTask.H"
#include "dsm/TGBSConfig.H"
#include "tdat/Fragment.H"
#include "tdat/SpinMult.H"

#include "comm/EcceShell.H"
#include "comm/JobCatchUp.H"
#include "comm/Launch.H"
#include "comm/DirectTransport.H"
#include "comm/RCommand.H"
#include "comm/RunMgmt.H"

#include "wxgui/ewxProgressDialog.H"
#include "LaunchSelected.H"
#include "wxgui/ewxPanel.H"
#include "ContextPanelInterface.H"
#include "SessionProjectContextPanel.H"
#include "RecipePanel.H"
#include "FragOrbDetailsDialog.H"
#include "RateDetailsDialog.H"
#include "WorkflowPanel.H"
#include "ReconnectSelected.H"
#include <future>
#include <wx/wupdlock.h>
#include "wxgui/EcceTool.H"
#include "wxgui/ewxWindowUtils.H"
#include "wxgui/ewxBitmap.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxFileDialog.H"
#include "wxgui/ewxMessageDialog.H"
#include "wxgui/ewxPanel.H"
#include "wxgui/ewxStaticLine.H"
#include "wxgui/ewxStaticText.H"
#include "wxgui/ewxTextEntryDialog.H"
#include "wxgui/WxCalcImport.H"
#include "comm/JobParser.H"
#include "util/TempStorage.H"
#include "util/SDirectory.H"
#include "wxgui/WxCalcImportClient.H"
#include "wxgui/WxDavAuth.H"
#include "wxgui/WxEditSessionMgr.H"
#include "wxgui/WxFeedback.H"
#include "FolderChooserDialog.H"
#include "wxgui/WxResourceImageList.H"
#include "wxgui/WxResourceTreeCtrl.H"
#include "wxgui/WxResourceTreeItemData.H"
#include "wxgui/WxTailWindow.H"
#include "wxgui/WxResourceStateImageList.H"
#include "wxgui/WxState.H"
#include "wxgui/WxStateImageList.H"

#include "BookmarkEditor.H"
#include "ContextPanelFactory.H"
#include "NoAccessContextPanel.H"
#include "CalculationContextPanel.H"
#include "PropertyContextPanel.H"
#include "ProjectContextPanel.H"
#include "util/JobProgress.H"
#include "ProgressBox.H"
#include "wxgui/WxJMSSubscriber.H"

static string progressKey(const EcceURL & url);
#include "ContextPanelInterface.H"
#include "TreeDropTarget.H"
#include "WxConfigureNwfsArchive.H"
#include "WxFind.H"
#include "wxgui/GlobalPrefs.H"

#include "GromacsImport.H"
#include <sys/stat.h>
#include <chrono>
#include <set>
#include <map>
#include <mutex>
#include <wx/gauge.h>
#include <tuple>

// ---- SSH folder listing off the GUI thread (#1220) ----
// The worker runs only the folder's fill script and hands back its text.  It
// does not touch the tree or any Resource, and the GUI never pumps events
// while waiting: a pump would let a reload free Resources held up the stack
// (#932).  The GUI thread applies the text through a Batch it seeds, so the
// unchanged selection code reads everything from memory.
struct CalcMgrListing {
  std::mutex mu;
  bool done = false, ok = false;
  string url, raw, err, markedText;
  unsigned gen = 0;
  bool expandWanted = false, shown = false, restarted = false;
  std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
};

// The example set (folder name) the first start imports.
static const char *const kFirstStartSet = "getting-started";
#include <wx/dirdlg.h>
#include "CalcMgr.H"
#include "TextFileViewer.H"
#include <wx/filename.h>
#include <wx/fswatcher.h>
#include <wx/evtloop.h>
#include "CompareEnergies.H"
#include "CompareEnergiesDialog.H"
#include "ReactionOverviewDialog.H"
#include "RateBox.H"
#include "wxgui/GibbsTreatmentPref.H"
#include "CompareForcesDialog.H"
#include "SiExport.H"
#include "ChecksDialog.H"
#include "AllocationsDialog.H"

string machBrowserTestStatus(const string& machine);  // MachineBrowserWindow.C

// The table shown: a project's, or the one under a workflow or study (#951).
static ProjectContextPanel *tableOf(ContextPanelInterface *panel)
{
  if (ProjectContextPanel *t = dynamic_cast<ProjectContextPanel*>(panel)) return t;
  SessionProjectContextPanel *s = dynamic_cast<SessionProjectContextPanel*>(panel);
  return s ? s->getTable() : 0;
}

IMPLEMENT_CLASS( CalcMgr, wxFrame )


#define ID_BOOKMARK_BASE 80000
#define ID_BOOKMARK_TOP 80200

#define ID_HISTORY_BASE 80201
#define ID_HISTORY_TOP 80400

/**
 * Constructor.
 * Should never be used.
 */
namespace {

// What to screen for (#728); the note area carries the messages.
class SiteScreenDialog : public wxDialog {
public:
  SiteScreenDialog(wxWindow *parent, const wxString& calcName, const wxString& basis)
    : wxDialog(parent, wxID_ANY, "Screen Sites with MLP (MACE)", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE) {
    wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
    top->Add(new wxStaticText(this, wxID_ANY, "Host: " + calcName), 0, wxALL, 8);
    wxArrayString modes;
    modes.Add("One atom per void");
    modes.Add("Vacancy pairs");
    p_mode = new wxRadioBox(this, wxID_ANY, "Search for", wxDefaultPosition, wxDefaultSize,
                            modes, 1, wxRA_SPECIFY_COLS);
    p_mode->SetToolTip("One atom per void: symmetry-distinct interstitial sites for one "
                       "added atom. Vacancy pairs: symmetry-distinct pairs of atoms of "
                       "the element removed together.");
    top->Add(p_mode, 0, wxEXPAND | wxLEFT | wxRIGHT, 8);
    wxFlexGridSizer *g = new wxFlexGridSizer(2, 6, 8);
    p_element = new wxTextCtrl(this, wxID_ANY, "Li");
    p_element->SetToolTip("Element symbol: the atom added, or the one removed in pairs.");
    p_minHost = new wxSpinCtrlDouble(this, wxID_ANY, "1.6", wxDefaultPosition, wxDefaultSize,
                                     wxSP_ARROW_KEYS, 0.5, 6.0, 1.6, 0.1);
    p_minHost->SetToolTip(wxString::FromUTF8("Smallest distance from a new atom to any host atom (Å)."));
    p_minSep = new wxSpinCtrlDouble(this, wxID_ANY, "1.0", wxDefaultPosition, wxDefaultSize,
                                    wxSP_ARROW_KEYS, 0.1, 6.0, 1.0, 0.1);
    p_minSep->SetToolTip(wxString::FromUTF8("Sites closer than this to each other count as one (Å)."));
    p_maxDist = new wxSpinCtrlDouble(this, wxID_ANY, "0", wxDefaultPosition, wxDefaultSize,
                                     wxSP_ARROW_KEYS, 0.0, 50.0, 0.0, 0.5);
    p_maxDist->SetToolTip(wxString::FromUTF8("Largest distance between the two removed atoms (Å); "
                          "0 = no limit. Vacancy pairs only."));
    g->Add(new wxStaticText(this, wxID_ANY, "Element"), 0, wxALIGN_CENTER_VERTICAL);
    g->Add(p_element, 1, wxEXPAND);
    g->Add(new wxStaticText(this, wxID_ANY, wxString::FromUTF8("Minimum distance to host atoms (Å)")), 0, wxALIGN_CENTER_VERTICAL);
    g->Add(p_minHost);
    g->Add(new wxStaticText(this, wxID_ANY, wxString::FromUTF8("Minimum distance between sites (Å)")), 0, wxALIGN_CENTER_VERTICAL);
    g->Add(p_minSep);
    g->Add(new wxStaticText(this, wxID_ANY, wxString::FromUTF8("Maximum pair distance (Å, 0 = no limit)")), 0, wxALIGN_CENTER_VERTICAL);
    g->Add(p_maxDist);
    top->Add(g, 0, wxEXPAND | wxALL, 8);
    p_note = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 70),
                            wxTE_MULTILINE | wxTE_READONLY);
    p_note->SetValue("The run type, model and cell relaxation of " + calcName +
                     " apply to every site; the host is calculated too, with the same "
                     "settings. " + basis);
    top->Add(p_note, 1, wxEXPAND | wxLEFT | wxRIGHT, 8);
    wxBoxSizer *b = new wxBoxSizer(wxHORIZONTAL);
    wxButton *help = new wxButton(this, wxID_HELP);
    help->Bind(wxEVT_BUTTON, [](wxCommandEvent&) { WxHelpViewer::show("mlp.html#site-screening"); });
    b->Add(help, 0, wxALL, 6);
    b->AddStretchSpacer();
    b->Add(new wxButton(this, wxID_CANCEL), 0, wxALL, 6);
    wxButton *ok = new wxButton(this, wxID_OK);
    ok->SetDefault();
    b->Add(ok, 0, wxALL, 6);
    top->Add(b, 0, wxEXPAND);
    SetSizerAndFit(top);
    Bind(wxEVT_BUTTON, &SiteScreenDialog::OnOk, this, wxID_OK);
  }
  bool vacancy() const { return p_mode->GetSelection() == 1; }
  string element() const { return string(p_element->GetValue().Trim().ToUTF8()); }
  double minHost() const { return p_minHost->GetValue(); }
  double minSep() const { return p_minSep->GetValue(); }
  double maxDist() const { return p_maxDist->GetValue(); }
private:
  void OnOk(wxCommandEvent& e) {
    const string el = element();
    if (el.empty() || el.size() > 2 ||
        el.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") != string::npos) {
      p_note->SetValue("Give the element as a symbol of one or two letters, for example Li.");
      p_element->SetFocus();
      return;
    }
    e.Skip();
  }
  wxRadioBox *p_mode;
  wxTextCtrl *p_element, *p_note;
  wxSpinCtrlDouble *p_minHost, *p_minSep, *p_maxDist;
};

}  // namespace


namespace {
// One-shot timer that runs its function and deletes itself.
class OnceTimer : public wxTimer
{
public:
  explicit OnceTimer(std::function<void()> f) : p_f(f) {}
  void Notify() override { p_f(); delete this; }
private:
  std::function<void()> p_f;
};
}

CalcMgr::CalcMgr( )
  : CalcMgrGUI(),
    EditListener(),
    WxDavAuth(),
    ProgressEventListener(),
    WxCalcImportClient(),
    JMSPublisher(ORGANIZER)
{
  throw InvalidException("Organizer: default constructor not supported.",WHERE);
}


/**
 * Constructor.
 * Should always use this constructor. Initialize the application.
 */
CalcMgr::CalcMgr( wxWindow* parent, wxWindowID id, const wxString& caption,
		              const wxPoint& pos, const wxSize& size, long style )
  : CalcMgrGUI(),
    EditListener(),
    WxDavAuth(),
    ProgressEventListener(),
    WxCalcImportClient(),
    JMSPublisher(ORGANIZER)
{
  Create(parent, id, caption, pos, size, style);
}


static wxDialog *openModalDialog();

bool CalcMgr::Create( wxWindow* parent, wxWindowID id, const wxString& caption,
		                  const wxPoint& pos, const wxSize& size, long style )
{
  if (!CalcMgrGUI::Create( parent, id, caption, pos, size, style )) {
    wxFAIL_MSG( wxT("CalcMgr creation failed") );
    return false;
  }

  p_disabler = 0;
  p_disablerCount = 0;
  p_cursor = 0;

  // Issue #150: built once, right after the base class has laid out the
  // toolbar and splitter this inserts itself between.
  p_machineNoticePanel = NULL;
  p_releaseNotice = NULL;
  buildMachineNotice();
  Bind(wxEVT_ACTIVATE, &CalcMgr::OnActivate, this);

  initializeGUI();

  // The version in the title shows in every screenshot and bug report.
  SetTitle(GetTitle() + " " + wxString::FromUTF8(Ecce::ecceVersion()));

  // Under -remote the calculations live on another machine; say which,
  // so a client's window cannot be mistaken for a local session's.
  if (getenv("ECCE_REMOTE_SERVER")) {
    EDSIServerCentral central;
    string host = central.getDefaultUserHome().getHost();
    if (!host.empty())
      SetTitle(GetTitle() + " on " + wxString::FromUTF8(host.c_str()));
  }

  setAuthDialogParent(this);
  EDSIFactory::addAuthEventListener(this);
  EDSIFactory::addProgressEventListener(this);

  // Get Registry
  ResourceDescriptor rs = ResourceDescriptor::getResourceDescriptor();



  // Set desktop icon
  ewxWindowUtils::setToolIcon(this, ORGANIZER);


  p_panelNode = 0;
  p_accessControlDialog = 0;
  p_bookmarkEditor = new BookmarkEditor("Bookmarks", true, this,
                                        wxID_ANY, "Bookmark Editor");


  p_serverListEditor = new BookmarkEditor("ServerList", false, this,
                                          wxID_ANY, "Server List Editor");
  p_find = 0;
  p_prefs = 0;
  Bind(wxEVT_MENU, &CalcMgr::OnPreferencesClick, this, wxID_PREFERENCES);
  const int serversId = p_serversToolId = wxWindow::NewControlId();
  p_toolBar->AddSeparator();
  p_toolBar->AddTool(serversId, _("Servers"),
      ewxBitmap::bundle(wxT("servers.xpm")), _("Servers"));
  p_toolBar->Realize();
  Bind(wxEVT_TOOL, [this](wxCommandEvent&) { showServersMenu(); }, serversId);
  {
    // Help > How to Cite ECCE..., before About.
    wxMenuBar* mb = ownMenuBar();
    int help = mb->FindMenu(_("&Help"));
    if (help != wxNOT_FOUND) {
      wxMenu* m = mb->GetMenu(help);
      int about = m->FindItem(_("About ECCE..."));
      size_t pos = m->GetMenuItemCount();
      if (about != wxNOT_FOUND) m->FindChildItem(about, &pos);
      wxWindowID id = wxNewId();
      m->Insert(pos, id, _("How to &Cite ECCE..."));
      Bind(wxEVT_MENU, [](wxCommandEvent&) {
        WxHelpViewer::show("citing-ecce.html");
      }, id);
    }
  }
  updateBookmarkMenu();

  p_nwfs = 0;

  p_hlist = new HistoryList(15);

  p_currentSelection.clear();
  p_clipboard.clear();
  p_toolBar->EnableTool(wxID_PASTE, false);
  ownMenuBar()->Enable(wxID_PASTE, false);
  //  p_toolBar->EnableTool(wxID_STOP, false);
  p_popupOnTree = false;
  p_focusOnTree = true;


  if (!getenv("ECCE_DEVELOPER")) {
    ownMenuBar()->Remove(ownMenuBar()->FindMenu(_("Developer")));
    p_toolBar->RemoveTool(wxID_VIEW_PROPERTY);
  }


  // Setup the event handling function for the context sensitive menu items.
  // Note: the static EVT macro didn't work in this derived class.
  int low, high;
  rs.getResourceIdRange(low, high);
  Connect(low, high,
          wxEVT_COMMAND_MENU_SELECTED,
          wxCommandEventHandler(CalcMgr::OnNewResourceClick));
  rs.getRmTaskIdRange(low, high);
  Connect(low, high,
          wxEVT_COMMAND_MENU_SELECTED,
          wxCommandEventHandler(CalcMgr::OnRmTaskClick));
  rs.getToolIdRange(low, high);
  Connect(low, high,
          wxEVT_COMMAND_MENU_SELECTED,
          wxCommandEventHandler(CalcMgr::OnToolClick));

  Connect(ID_HISTORY_BASE, ID_HISTORY_TOP,
          wxEVT_COMMAND_MENU_SELECTED,
          wxCommandEventHandler(CalcMgr::OnHistoryClick));

  Connect(ID_BOOKMARK_BASE, ID_BOOKMARK_TOP,
          wxEVT_COMMAND_MENU_SELECTED,
          wxCommandEventHandler(CalcMgr::OnBookmarkClick));

  rs.getPropertyViewIdRange(low, high);
  Connect(low, high,
          wxEVT_COMMAND_MENU_SELECTED,
          wxCommandEventHandler(CalcMgr::OnProjectViewClick));


  Connect(wxID_PANEL_SELECTION,
          wxEVT_COMMAND_MENU_SELECTED,
          wxCommandEventHandler(CalcMgr::OnPanelSelection));

  // The get/lose focus event handler, need to put it before all other
  // handlers in order to get the event.
  TreeEvtHandler * treeHandler = new TreeEvtHandler(this);
  p_treeCtrl->PushEventHandler(treeHandler);
  TreeDropTarget * treeDropTarget = new TreeDropTarget(this);
  p_treeCtrl->SetDropTarget(treeDropTarget);

  restoreSettings();

  startDisabler();
  
  initializeTreeData();
  SetAutoLayout(true);

  // This allows imports and local mdprepare invocations before
  // ever running the Job Launcher
  string msg = "";
  CodeChoice::upgradeOnce();
  RunMgmt::registerLocalMachine(msg);
  s_registerMessage = msg;
  ecceSshTiming("organizer: this machine looked up");
  if (msg != "") {
    setMessage(msg, WxFeedback::INFO);
  }

  // Issue #150: checked last, once whatever registerLocalMachine() just
  // did (or failed to do) is already reflected in RefMachine's tables.
  refreshMachineNotice();

  // #273: the bar sits above the machine notice; the check runs after start.
  {
    wxInfoBar* bar = new wxInfoBar(this);
    p_topSizer->Insert(1, bar, 0, wxGROW);
    p_releaseNotice = new ReleaseNotice(bar);
    p_releaseNotice->start();
  }

  // #302: after the window is up, so the import shows in the tree.
  // CallAfter alone runs before the first paint; the delay lets the window
  // appear first.
  (new OnceTimer([this]() {
    Update();
    relayoutAfterStart();
    // Start-up order marker for tests and diagnosis, not for users.
    if (getenv("ECCE_DIAG")) cerr << "Organizer: window shown" << endl;
    ecceSshTiming("organizer: window laid out");
    importExamplesOnce();
  }))->StartOnce(300);

  // File > New is offered before the first selection too.
  {
    wxMenuBar * mb = ownMenuBar();
    int fm = mb ? mb->FindMenu(_("File")) : wxNOT_FOUND;
    if (fm != wxNOT_FOUND) getFileMenu(*mb->GetMenu(fm), 0);
  }
  // Ticking a code in Preferences > Codes shows in File > New at once.
  CodeChoice::setListener([this]() {
    wxMenuBar * mb = ownMenuBar();
    int fm = mb ? mb->FindMenu(_("File")) : wxNOT_FOUND;
    if (fm != wxNOT_FOUND) getFileMenu(*mb->GetMenu(fm), 0);
  });

  stopDisabler();

  //  ECCE_TEST_CALCIMPORT=<file>: File > Import Calculation from Output File
  //  on <file>, into a project "calcimport-test" in the user's home, as if
  //  picked in the file dialog; prints the outcome and exits. Inert unless
  //  set; for tests/apps/calcimport_test.py.
  if (const char *importPath = getenv("ECCE_TEST_CALCIMPORT")) {
    string path = importPath;
    wxTimer *timer = new wxTimer();   // deleted with this window
    p_hookTimers.push_back(timer);
    timer->Bind(wxEVT_TIMER, [this, path](wxTimerEvent&) {
      EDSIServerCentral central;
      EcceURL home = central.getDefaultUserHome();
      EcceURL project = home.getChild("calcimport-test");
      if (!EDSIFactory::getResource(project)) {
        if (Resource *homeRes = EDSIFactory::getResource(home))
          homeRes->createChild("calcimport-test",
                               ResourceDescriptor::RT_COLLECTION,
                               ResourceDescriptor::CT_PROJECT,
                               ResourceDescriptor::AT_UNDEFINED);
      }
      findNode(project, true, true);
      WxCalcImport dlg(this);
      dlg.registerListener(this);
      dlg.importFile(path);
      fflush(stdout);
      fflush(stderr);
      _exit(0);
    });
    timer->StartOnce(2000);
  }

  InProcessTools::setCalcAction([this](const string& a, const string& u,
                                       const string& ans) {
    return runCalcAction(a, u, ans);
  });

  //  ECCE_TEST_ORGANIZER=<file>: lines appended to <file> are run as
  //  commands (runTestCommand), each answered on stderr with a line
  //  "ECCE_TEST_ORGANIZER: <command>: <outcome>". Inert unless set; for
  //  tests/apps/session_end.py, which uses it to work in one session's
  //  Organizer while another session ends.
  if (const char *cmdPath = getenv("ECCE_TEST_ORGANIZER")) {
    string path = cmdPath;
    auto done = std::make_shared<size_t>(0);
    auto depth = std::make_shared<int>(0);
    wxTimer *timer = new wxTimer();   // deleted with this window
    p_hookTimers.push_back(timer);
    auto pump = [this, path, done, depth](wxTimerEvent&) {
      // The example import pumps timers from its progress dialog; a command
      // that rebuilds the tree there frees Resources the import still uses.
      if (p_batchImport) return;
      // Read and close the file before running anything: a command can run
      // a nested event loop (a dialog), and on Windows an open handle there
      // makes the script's next append fail (#1609).
      std::vector<string> lines;
      {
        std::ifstream in(path.c_str());
        string l;
        while (std::getline(in, l)) lines.push_back(l);
      }
      size_t n = 0;
      for (string line : lines) {
        if (n++ < *done) continue;
        if (!line.empty() && line.back() == '\r')   // written on Windows
          line.pop_back();
        // A command can run the event loop (a save's progress dialog, a
        // tool's close): the next one waits until it returns, except a
        // dialog answer, which is meant for that loop.
        // Tab commands too: a launch runs events for a long time, and the
        // tabs must answer then (#1390).
        if (*depth > 0 && line.compare(0, 6, "answer") != 0 &&
            line != "cancelwait" && line.compare(0, 6, "endin ") != 0 &&
            !(line.compare(0, 10, "dialoginfo") == 0 && openModalDialog()) &&
            line.compare(0, 3, "tab") != 0 &&
            !(p_dockDlg && line.compare(0, 9, "docksetup") == 0)) break;
        *done = n;
        ++*depth;
        // A command can end this window, and with it this very function.
        const auto nested = depth;
        wxWeakRef<CalcMgr> alive(this);
        runTestCommand(line);
        if (!alive) return;
        --*nested;
      }
    };
    timer->Bind(wxEVT_TIMER, pump);
    timer->Start(500);
    // GLib does not dispatch a source inside its own callback, so while a
    // command runs the event loop (a launch) this timer is silent; a second
    // one lets the tab commands through then (#1390).
    wxTimer *nested = new wxTimer();
    p_hookTimers.push_back(nested);
    nested->Bind(wxEVT_TIMER, pump);
    nested->Start(500);
  }

  //  ECCE_TEST_HELP=<png>: open Help > Organizer, save the help window to
  //  <png> and exit (tests/apps/help_test.py).
  if (getenv("ECCE_TEST_HELP")) {
    wxTimer *timer = new wxTimer();   // deleted with this window
    p_hookTimers.push_back(timer);
    timer->Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
      wxCommandEvent ev;
      OnHelpClick(ev);
      WxHelpViewer::testSnapshot("organizer");
    });
    timer->StartOnce(3000);
  }

  return true;
}


/**
 * treeflags      the tree with "+" (expander) and "-" (open) on each node
 * examples [set]  import an example set (default general) as the dialog's
 *                 OK does: "ok <project> created|existing"
 * examplesdialog  show File > Open Example Calculations' dialog, non-modal
 * examplesmenu    the menu item's own handler (opens the modal dialog)
 * import <file>   import <file> into session-test, as File > Import
 *                 Calculation from Output File does
 * walk            select and expand every node below the home, as a user
 *                 clicking through the tree does
 * browse          load the user's home and the project "session-test"
 *                 from the data server, as expanding them in the tree does
 * open [name]     make (once) and select session-test/<name> (default
 *                 calc), an NWChem calculation, as picking it does, and
 *                 read its state
 * refresh         reload session-test from the data server, as View >
 *                 Refresh does
 * message <text> show <text> in the message pane, as any status message does
 * publish         publish ecce_activity, as every tool start does
 * reportproblem  Help > Report a Problem... without the dialog: the
 *                 archive path
 * quit-offer      whether the Quit dialog would offer Quit and Stop Server
 * tail <machine> <user> <file>
 *                 Run Mgmt's Tail on <file> of a registered machine, as
 *                 openTail() does for a job (user "-" for none)
 * tail-wait <text> wait up to 60 s for <text> in that Tail window
 * tail-snap <png> save that window as a PNG
 * tail-close      close it, as its Close button does
 * summary <url>   select <url> in the tree and print the summary panel's
 *                 molecule, basis and setup fields, as label=value
 * packs codes | packs missing <url>
 *                 the codes New offers in a project; the code pack a
 *                 calculation's code needs ("none" when it is there) (#475)
 * snap <png>      save the Organizer window as a PNG
 * new <parent url> <type>
 *                 File > New with resource type <type> (gromacs_md_study,
 *                 gromacs_md_energy) in <parent>, as the New menu makes it
 * counts          broker notices, the updates made for them and their
 *                 batches since the last counts
 * newprompt <parent url> <code>
 *                 File > New <code> Calculation with the name prompt,
 *                 answered OK after 1.5 s
 * contextmenu <url> right-click <url> in the tree; the New submenu's items
 * progress <url> <file>
 *                 hand the snapshot in <file> to the Organizer as an
 *                 ecce_url_progress message does (empty file: forget it)
 * newseries <template url> <source>...
 *                 New Series from This (#621) without dialogs; the report,
 *                 lines separated by " | "
 * umbrellawindows <pull url> <spacing> <from|-> <to|-> <eq steps> <prod steps>
 *                 the window calculations of a GROMACS pull run (#762):
 *                 "ok N | name | ..." or "failed: <why>"
 * qsartable <out.csv> <url>,<url>... [groups] [png]
 *                 the QSAR window's Table tab (#996): the rows written as CSV;
 *                 groups is a comma list of counts,topology,models,charges,vsa,qm
 * qsarpca <outdir> <url>,<url>... [scaling] [components] [png]
 *                 the window's PCA tab: result files written to <outdir>;
 *                 "ok | <status line>"
 * qsarpls <outdir> <url>,<url>... <y> [scaling] [components] [test%] [permutations] [png]
 *                 the same for PLS of the measured column <y>
 * batchsmilesdialog <folder url> <table> [png]
 *                 Tools > Batch Add from SMILES with the table loaded (#961):
 *                 "ok | name=... smiles=... responses=... rows=N problems=M"
 * batchsmiles <folder url> <table> [template=URL] [launch] [replace]
 *                 its Create without dialogs, and Launch Batch with "launch"
 * sitescreen <template url> interstitial|vacancy <element> <min host> <min sep> [max dist]
 *                 Screen Sites with MLP (MACE) (#728) without dialogs; the report,
 *                 lines separated by " | "
 * sitescreendialog <template url> [png]
 *                 the Screen Sites dialog: its defaults, and a capture
 * sitescreenresults <url>
 *                 Site Screening Results for the folder of <url>, as above
 * duplicate <url> [last|ask:start|ask:last|ask:cancel]
 *                 right-click <url> > Duplicate (or Duplicate with Final
 *                 Geometry; ask: = the menu item with that answer to
 *                 its question which structure); the tree's selection and
 *                 collapse events during it, then the tree
 * size <w> <h>   resize the Organizer window
 * firstvisible    the label of the tree's top visible row (its scroll)
 * scrollsummary   scroll the calculation summary to its bottom and back
 * showbox         scroll the summary panel so that the Progress box is at
 *                 its top
 * allocations    Tools > Allocations: prints "ALLOC: machine|account|used|
 *                 checked" for each row on stderr
 * siexport <out.xyz> <csv|latex|none> <url>,<url>... [include-excluded]
 *                 what ecce-si-export reads (#625); "ok" or
 *                 "failed: <why>"
 * checks <out.csv> <url>,<url>...
 *                 the Checks table dialog's rows (folders expanded) as CSV
 *                 (#615); "ok" or "failed: <why>"
 * rank <out.csv> <url>,<url>... [reference-name]
 *                 the Compare Energies dialog's rows (#703), as for "checks";
 *                 with a name, dE and dG against that calculation
 * compareenergies <sideA> <sideB>
 *                 what Tools > Energy Calculator shows for the two sides
 *                 (each "[-][N*]url,[-][N*]url"), " | " between lines
 *                 an optional third word names an ecce-thermo treatment for
 *                 the G row; the spread over treatments is always shown
 * gibbstreatment [name]
 *                 how low frequencies enter the Gibbs energies all windows
 *                 show (an ecce-thermo treatment); with a name, set it
 * comparedialog <sideA> <sideB> [png|-] [T|-] [treatment|-] [electrons [units]]
 *                 open that dialog preset to the two sides, report its text
 *                 areas and the Copy text, and save a capture of it
 * progressbox     the shown summary's Progress box: shown or not, its
 *                 paints and the lines it draws, separated by " | "
 * contact <url> lost <epoch>|ok
 *                 the job store's out-of-contact notice (#284)
 * checklines <url> <line>|<line>
 *                 what Check Job on Machine said, as if it had run
 * fold open|shut  fold the Progress box, as a click on its heading does
 * exclude <url> <reason> | include <url>
 *                 what ecce-annotate --exclude/--include does (#617);
 *                 "name\tok\t"
 * treetip <url>   the tree item's strikethrough and grey (never set, #805)
 * tablecolumns    the shown project table's column headings, " | " between
 * tableenergies [asc|desc]  the shown project table's Total energy cells
 * treestate <url> the tree icon's index, and those of running and of
 *                 out of contact
 * tablestates     the shown project table's State cells
 * close [n]       n (default 1) window close requests in a row, as clicks on
 *                 the title bar's X, each queued as its own event
 * answer ok|stop|cancel|no  answer the innermost open modal wx dialog
 * dialoginfo      that dialog's title and buttons (else the "dialog" box's)
 */
static wxDialog *makeExamplesDialog(wxWindow *parent, int *chosen);
static const int ID_COMPARE_ENERGIES = wxNewId();
static const int ID_SI_EXPORT = wxNewId();
static const int ID_ALLOCATIONS = wxNewId();
static const int ID_BATCH_SMILES = wxNewId();
static const int ID_QSAR = wxNewId();
static const int ID_SEED_EDITOR = wxNewId();
static const int ID_DOCK_COMPARE = wxNewId();
static vector<std::pair<string, string> > folderCalculations(Resource *folder);

// Include submenu paths so tests can check the action and its enabled state.
static string testContextMenuLabels(wxMenu& menu, const string& prefix = "",
                                    bool enabled = true)
{
  string labels;
  for (wxMenuItem *item : menu.GetMenuItems()) {
    if (item->IsSeparator()) continue;
    const string path = prefix + string(item->GetItemLabelText().ToUTF8());
    const bool active = enabled && item->IsEnabled();
    labels += string("|") + (active ? "" : "~") + path;
    if (item->GetSubMenu())
      labels += testContextMenuLabels(*item->GetSubMenu(), path + ">", active);
  }
  return labels;
}

// The enabled item with that path ("Run>Launch..."), 0 if none.
static wxMenuItem *testMenuItem(wxMenu& menu, const string& path, const string& prefix = "")
{
  for (wxMenuItem *item : menu.GetMenuItems()) {
    if (item->IsSeparator() || !item->IsEnabled()) continue;
    const string here = prefix + string(item->GetItemLabelText().ToUTF8());
    if (here == path) return item;
    wxMenuItem *in = item->GetSubMenu() ? testMenuItem(*item->GetSubMenu(), path, here + ">") : 0;
    if (in) return in;
  }
  return 0;
}

static string newWorkflowName(const vector<Resource*>& calcs,
    const vector<WorkflowSteps::ProposedLink>& links);

TextFileViewer *CalcMgr::viewFile(const EcceURL& url)
{
  auto *viewer = new TextFileViewer(winParent(), url); onHost(viewer);
  viewer->Show();
  return viewer;
}

wxWindow *CalcMgr::winParent() const
{
  return ToolTabs::screenWindow(this);
}

void CalcMgr::trackSecondary(wxWindow *w)
{
  if (!w || !ToolTabs::hosts(this)) return;
  ToolTabs::secondaryOpened(w, w->GetParent());
  for (const wxWeakRef<wxWindow>& r : p_secondary) if (r.get() == w) return;
  p_secondary.push_back(w);
}

wxMenuBar *CalcMgr::ownMenuBar() const
{
  return ToolTabs::menuBar(this, wxFrame::GetMenuBar());
}


bool CalcMgr::Show(bool show)
{
  if (ToolTabs::hosts(this)) {
    if (show) ToolTabs::select(this);
    return true;
  }
  return CalcMgrGUI::Show(show);
}


void CalcMgr::Raise()
{
  if (ToolTabs::hosts(this)) ToolTabs::select(this);
  else CalcMgrGUI::Raise();
}


// The window on screen is the host: Iconize(false) on the hidden frame
// would map it.
void CalcMgr::Iconize(bool iconize)
{
  if (ToolTabs::hosts(this)) ToolTabs::screenWindow(this)->Iconize(iconize);
  else CalcMgrGUI::Iconize(iconize);
}


void CalcMgr::SetTitle(const wxString& title)
{
  CalcMgrGUI::SetTitle(title);
  ToolTabs::setTitle(this, title);
}


bool CalcMgr::Destroy()
{
  // The host owns the geometry from here on (saveSettings).
  if (ToolTabs::hosts(this)) p_wasHosted = true;
  // Children of the host now, so they would outlive this window.
  // Destroy(), not delete: one of them may be running an event handler.
  for (wxWeakRef<wxWindow>& r : p_secondary) if (r) r->Destroy();
  p_secondary.clear();
  p_find = 0;
  p_prefs = 0;
  p_accessControlDialog = 0;
  ToolTabs::release(this, false);
  return CalcMgrGUI::Destroy();
}


bool CalcMgr::Layout()
{
  return ToolTabs::layout(this) ? true : CalcMgrGUI::Layout();
}


// The window classes from w up to its top-level window, "(hidden)" after
// each one not shown; *firstHidden gets the lowest hidden one (#1237).
static string deskChain(wxWindow *w, wxWindow **firstHidden = 0)
{
  string chain;
  if (firstHidden) *firstHidden = 0;
  for (; w; w = w->GetParent()) {
    chain += string(" ") + wxString(w->GetClassInfo()->GetClassName()).ToStdString() +
             (w->IsShown() ? "" : "(hidden)");
    if (!w->IsShown() && firstHidden && !*firstHidden) *firstHidden = w;
    if (w->IsTopLevel()) break;
  }
  return chain;
}

// The innermost modal wx dialog: what "answer" ends and "dialoginfo"
// describes. Top-level windows are listed oldest first, so a modal opened
// from another modal comes later. Native dialogs (wxMessageDialog,
// wxFileDialog) are not wxDialog windows here and are not found.
static wxDialog *openModalDialog()
{
  wxDialog *found = 0;
  for (wxWindow *w : wxTopLevelWindows) {
    wxDialog *dlg = wxDynamicCast(w, wxDialog);
    if (dlg && dlg->IsModal()) found = dlg;
  }
  return found;
}


// A hook argument is one white-space-free word, so a space in a file path
// comes as %20 (#1596); EcceURL decodes only %3F %23 %25 itself.
// Same for a word that holds URLs inside (a source, "url,url", a side).
static string hookText(const string& s)
{
  if (s.find("file:") == string::npos) return s;
  string t;
  for (size_t i = 0; i < s.size(); i++) {
    if (s.compare(i, 3, "%20") == 0) { t += ' '; i += 2; }
    else t += s[i];
  }
  return t;
}
static EcceURL hookURL(const string& s)
{
  return s.compare(0, 5, "file:") != 0 ? EcceURL(s) : EcceURL(hookText(s));
}
static EcceURL hookURL(const EcceURL& u) { return u; }

void CalcMgr::runTestCommand(const string& line)
{
  string outcome;
  string command = line.substr(0, line.find(' '));
  string calcName = line.size() > command.size() + 1
                    ? line.substr(command.size() + 1) : string("calc");
  wxWeakRef<CalcMgr> here(this);     // a command that waits can end it
  try {
    EDSIServerCentral central;
    EcceURL home = central.getDefaultUserHome();
    EcceURL project = home.getChild("session-test");
    if (command == "view") {
      p_testViewer = viewFile(hookURL(calcName));
      outcome = p_testViewer->report();
    } else if (command.compare(0, 5, "view-") == 0) {
      if (!p_testViewer) outcome = "error: no viewer";
      else {
        if (command == "view-more") p_testViewer->loadMore();
        else if (command == "view-follow") p_testViewer->follow(calcName == "on");
        else if (command == "view-find") outcome = p_testViewer->find(wxString::FromUTF8(calcName)) ? "found " : "not found ";
        else if (command == "view-text") p_testViewer->snapshotText(calcName);
        else if (command == "view-close") { p_testViewer->Close(); p_testViewer = nullptr; }
        else if (command != "view-status") outcome = "unknown viewer command ";
        if (p_testViewer) outcome += p_testViewer->report();
        else outcome = "closed";
      }
    } else if (command == "import") {
      // A calculation with results, as File > Import Calculation makes it.
      Resource *homeRes = EDSIFactory::getResource(home);
      if (homeRes && !EDSIFactory::getResource(project))
        homeRes->createChild("session-test",
            ResourceDescriptor::getResourceDescriptor().getResourceType(
                "collection", "ecceProject", ""));
      findNode(project, true, true);
      WxCalcImport dlg(this);
      dlg.registerListener(this);
      dlg.importFile(calcName);
      outcome = "done";
    } else if (command == "docksetup") {
      // "docksetup show <folder-url>" opens the Docking set-up dialog (modal: later lines
      // run while it is up); "open receptor|ligand" presses that Open File... button
      // (ECCE_TEST_LOCAL_FILE names the file); "split yes|no" answers the protein-and-ligand
      // question; "info" reports the pickers.
      std::istringstream args(calcName);
      string sub, arg;
      args >> sub >> arg;
      if (sub == "show") {
        WxResourceTreeItemData *node = p_dockDlg ? nullptr : findNode(hookURL(arg), true, true);
        if (p_dockDlg) outcome = "already open";
        else if (!node) outcome = "no such folder";
        else {
          runDockSetup(node, string());
          outcome = "closed";
        }
      } else if (sub == "file") {
        setenv("ECCE_TEST_LOCAL_FILE", arg.c_str(), 1);   // the next Open File... pick
        outcome = "file " + arg;
      } else if (!p_dockDlg) {
        outcome = "no dialog";
      } else if (sub == "open" && (arg == "receptor" || arg == "ligand")) {
        //  Through the button, not openFile() itself: which handler each
        //  Open File... button runs is the part that can be wrong (#1441).
        const string which = "dock-" + arg + "-open";
        wxWindow *w = wxWindow::FindWindowByName(wxString::FromUTF8(which.c_str()),
                                                 p_dockDlg);
        if (w == NULL) outcome = "no " + which + " button";
        else {
          wxCommandEvent press(wxEVT_BUTTON, w->GetId());
          press.SetEventObject(w);
          //  The handler can run a modal file dialog, and the set-up dialog
          //  can be gone by the time it returns, so nothing is dereferenced
          //  afterwards without looking again.
          const bool handled = w->GetEventHandler()->ProcessEvent(press);
          if (!p_dockDlg) outcome = "the dialog closed during the click";
          else if (!handled) outcome = "nothing handled the " + which + " button";
          else outcome = p_dockDlg->info();
        }
      } else if (sub == "split") {
        p_dockDlg->testSplitAnswer(arg);
        outcome = "split answer " + arg;
      } else if (sub == "name") {
        p_dockDlg->testSetName(arg);
        outcome = p_dockDlg->info();
      } else if (sub == "copies") {
        p_dockDlg->testCopiesAnswer(arg);
        outcome = "copies answer " + arg;
      } else if (sub == "info") {
        outcome = p_dockDlg->info();
      } else {
        outcome = "unknown docksetup command";
      }
    } else if (command == "dockset") {
      // "dockset <receptor-url> <ligand-url> [name]": Docking set-up's Create, no dialog.
      std::istringstream args(calcName);
      string r, l, name = "docking";
      args >> r >> l >> name;
      DockSetupCalc::Made m = DockSetupCalc::create(hookURL(r).getParent(), name, r, l);
      outcome = m.ok ? "ok url=" + m.url + " ligandatoms=" + m.ligandAtoms + " summary=" + m.summary
                     : "FAIL: " + m.why;
    } else if (command == "importfile") {
      // "importfile <file-url-or-path> [project-url]": Import as Calculation
      // on a listed file (local or sftp://), into session-test by default.
      std::istringstream args(calcName);
      string f, proj;
      args >> f >> proj;
      if (f.find("://") == string::npos) f = "file://" + f;
      Resource *homeRes = EDSIFactory::getResource(home);
      if (proj.empty()) {
        proj = project.toString();
        if (homeRes && !EDSIFactory::getResource(project))
          homeRes->createChild("session-test",
              ResourceDescriptor::getResourceDescriptor().getResourceType(
                  "collection", "ecceProject", ""));
      }
      findNode(hookURL(proj), true, true);
      outcome = importFilesAsCalcs(vector<EcceURL>(1, hookURL(f)),
                                   hookURL(proj));
      if (outcome.empty()) outcome = "done";
    } else if (command == "server") {
      // "server roots|sync|connect NAME|connectlater NAME|connectcancel|activate NAME|copycheck SRC DST|launchcheck URL"
      std::istringstream args(calcName);
      string sub, a, b, c;
      args >> sub >> a >> b >> c;
      if (sub == "newproject" || sub == "newcalc") {
        // "server newproject NAME PROJECT", "server newcalc NAME PROJECT CALC"
        string ref, sshHome;
        vector<ServerEntry> list = ServerList::load();
        for (size_t i = 0; i < list.size(); i++)
          if (list[i].type == "ecce" && list[i].name == a)
            ref = ServerList::refOf(list[i].address);
          else if (list[i].type == "ssh" && list[i].name == a)
            ref = sshHome = list[i].address;
        EDSIServerCentral servers;
        EcceURL shome = sshHome.empty() ? servers.getUserHome(EcceURL(ref + "Ecce/"))
                                        : hookURL(sshHome);
        ResourceDescriptor& srd = ResourceDescriptor::getResourceDescriptor();
        Resource *parentRes = EDSIFactory::getResource(
            sub == "newproject" ? shome : shome.getChild(b));
        ResourceType *rt = sub == "newproject"
            ? srd.getResourceType("collection", "ecceProject", "")
            : srd.getResourceType("virtual_document", "ecceCalculation", "NWChem");
        Resource *made = (ref.empty() || !parentRes || !rt) ? 0
            : parentRes->createChild(sub == "newproject" ? b : c, rt);
        outcome = made ? "ok " + made->getURL().toString() : "not created";
      } else if (sub == "sync") {
        syncServerRoots();
        outcome = "ok";
      } else if (sub == "rtt") {
        // Remote scripts run on SSH folders so far (round trips).
        outcome = std::to_string(SftpEDSI::scriptCount());
      } else if (sub == "roots") {
        vector<string> labels = p_treeCtrl->rootLabels();
        for (size_t i = 0; i < labels.size(); i++)
          outcome += (i ? ";" : "") + labels[i];
      } else if (sub == "connect") {
        string ref;
        vector<ServerEntry> list = ServerList::load();
        for (size_t i = 0; i < list.size(); i++)
          if (list[i].type == "ecce" && list[i].name == a)
            ref = ServerList::refOf(list[i].address);
          else if (list[i].type == "ssh" && list[i].name == a)
            ref = list[i].address;
        outcome = ref.empty() ? "no such server"
                              : (connectServer(ref) ? "connected" : "not connected");
      } else if (sub == "connectlater") {
        // As the root's menu does it: after this command, from the event loop.
        string ref;
        for (const ServerEntry& entry : ServerList::load())
          if (entry.name == a)
            ref = entry.type == "ssh" ? entry.address : ServerList::refOf(entry.address);
        if (!ref.empty()) CallAfter([this, ref]() { connectServer(ref); });
        outcome = ref.empty() ? "no such server" : "queued";
      } else if (sub == "connectcancel") {
        // Cancel in the "Connecting to HOST..." dialog.
        outcome = "no dialog";
        for (wxWindow *w : wxTopLevelWindows) {
          wxDialog *dlg = wxDynamicCast(w, wxDialog);
          if (!dlg || !dlg->IsShown() || dlg->IsModal() || dlg->GetTitle() != "ECCE") continue;
          wxCommandEvent press(wxEVT_BUTTON, wxID_CANCEL);
          outcome = dlg->GetEventHandler()->ProcessEvent(press) ? "pressed" : "no Cancel";
          break;
        }
      } else if (sub == "activate") {
        std::replace(a.begin(), a.end(), '_', ' ');
        outcome = "no such server";
        wxTreeItemIdValue cookie;
        for (wxTreeItemId id = p_treeCtrl->GetFirstChild(p_treeCtrl->GetRootItem(), cookie);
             id.IsOk(); id = p_treeCtrl->GetNextChild(p_treeCtrl->GetRootItem(), cookie)) {
          WxResourceTreeItemData *data = dynamic_cast<WxResourceTreeItemData *>(
              p_treeCtrl->GetItemData(id));
          if (!data || data->serverName() != a) continue;
          wxTreeEvent event(wxEVT_TREE_ITEM_ACTIVATED, p_treeCtrl, id);
          p_treeCtrl->GetEventHandler()->ProcessEvent(event);
          outcome = "activated";
          break;
        }
      } else if (sub == "rootpos") {
        // Screen centre of the root's label, for a real right-click (#1221).
        outcome = "no such root";
        wxTreeItemIdValue cookie;
        for (wxTreeItemId id = p_treeCtrl->GetFirstChild(p_treeCtrl->GetRootItem(), cookie);
             id.IsOk(); id = p_treeCtrl->GetNextChild(p_treeCtrl->GetRootItem(), cookie)) {
          wxRect r;
          if (string(p_treeCtrl->GetItemText(id).ToUTF8()).compare(0, a.size() + 1, a + " ") == 0 &&
              p_treeCtrl->GetBoundingRect(id, r, true)) {
            Raise();
            for (int i = 0; i < 5; ++i) wxYield();
            wxPoint c = p_treeCtrl->ClientToScreen(wxPoint(r.x + r.width / 2, r.y + r.height / 2));
            outcome = std::to_string(c.x) + " " + std::to_string(c.y);
            break;
          }
        }
      } else if (sub == "menu" || sub == "choose" || sub == "rootmenu" ||
                 sub == "rootchoose" || sub == "menushot") {
        // Names with spaces use underscores, as in the Preferences hooks.
        if (sub != "menushot") std::replace(a.begin(), a.end(), '_', ' ');
        std::replace(b.begin(), b.end(), '_', ' ');
        wxMenu menu;
        if (sub == "rootmenu" || sub == "rootchoose") {
          string ref;
          for (const ServerEntry& entry : ServerList::load())
            if (entry.name == a)
              ref = entry.type == "ssh" ? entry.address : ServerList::refOf(entry.address);
          if (rememberedServer(ref)) {
            wxTreeItemIdValue cookie;
            for (wxTreeItemId id = p_treeCtrl->GetFirstChild(p_treeCtrl->GetRootItem(), cookie);
                 id.IsOk(); id = p_treeCtrl->GetNextChild(p_treeCtrl->GetRootItem(), cookie)) {
              auto* data = dynamic_cast<WxResourceTreeItemData*>(p_treeCtrl->GetItemData(id));
              if (data && data->serverRef() == ref) { p_treeCtrl->SelectItem(id); break; }
            }
            for (int i = 0; i < 5; ++i) wxYield();
          }
          serverRootMenu(menu, ref);
        } else serversMenu(menu);
        if (sub == "choose" || sub == "rootchoose") {
          const string label = sub == "choose" ? a : b;
          int id = menu.FindItem(wxString::FromUTF8(label.c_str()));
          if (id == wxNOT_FOUND) outcome = "no such item";
          else {
            wxMenuItem* item = menu.FindItem(id);
            wxCommandEvent event(wxEVT_MENU, id);
            if (item->IsCheckable()) event.SetInt(!item->IsChecked());
            menu.ProcessEvent(event);
            for (int i = 0; i < 10; ++i) wxYield();
            outcome = "ok";
          }
        } else if (sub == "menushot") {
          wxTimer timer;
          timer.Bind(wxEVT_TIMER, [&](wxTimerEvent&) {
            wxScreenDC screen;
            wxBitmap bitmap(ToolTabs::screenWindow(this)->GetSize().x, ToolTabs::screenWindow(this)->GetSize().y, 24);
            wxMemoryDC memory(bitmap);
            wxPoint pos = ToolTabs::screenWindow(this)->GetScreenPosition();
            memory.Blit(0, 0, bitmap.GetWidth(), bitmap.GetHeight(), &screen, pos.x, pos.y);
            memory.SelectObject(wxNullBitmap);
            outcome = bitmap.SaveFile(wxString::FromUTF8(a.c_str()), wxBITMAP_TYPE_PNG)
                ? "saved" : "not saved";
            wxUIActionSimulator().Char(WXK_ESCAPE);
          });
          timer.StartOnce(700);
          showServersMenu();
        } else {
          for (wxMenuItem* item : menu.GetMenuItems()) {
            if (item->IsSeparator()) continue;
            if (!outcome.empty()) outcome += ";";
            if (item->IsCheckable()) outcome += item->IsChecked() ? "[x] " : "[ ] ";
            outcome += item->GetItemLabelText().ToStdString();
          }
        }
      } else if (sub == "startup") {
        std::replace(a.begin(), a.end(), '_', ' ');
        outcome = "no such server";
        for (const ServerEntry& entry : ServerList::load()) {
          if (entry.name != a) continue;
          AddServerDialog dialog(this, &entry);
          wxTimer timer;
          timer.Bind(wxEVT_TIMER, [&](wxTimerEvent&) {
            dialog.startupForTest(b == "on");
            dialog.acceptForTest();
          });
          timer.StartOnce(50);
          outcome = dialog.ShowModal() == wxID_OK ? "ok" : "not saved";
          break;
        }
      } else if (sub == "disconnect" || sub == "remove") {
        string ref;
        for (const ServerEntry& entry : ServerList::load())
          if (entry.name == a)
            ref = entry.type == "ssh" ? entry.address : ServerList::refOf(entry.address);
        if (!rememberedServer(ref)) outcome = "no such server";
        else {
          wxMenu menu;
          serverRootMenu(menu, ref);
          int id = menu.FindItem(sub == "remove" ? "Remove from list" : "Disconnect");
          if (id == wxNOT_FOUND) outcome = "no such item";
          else {
            wxCommandEvent event(wxEVT_MENU, id);
            menu.ProcessEvent(event);
            for (int i = 0; i < 10; ++i) wxYield();
            outcome = "ok";
          }
        }
      } else if (sub == "copycheck") {
        string r = crossTreeRefusal(vector<EcceURL>(1, hookURL(a)), hookURL(b));
        outcome = r.empty() ? "allowed" : "refused: " + r;
      } else if (sub == "failafter") {
        // Test only: the next copies between trees fail after N files.
        setenv("ECCE_TEST_TREECOPY_FAIL_AFTER", a.c_str(), 1);
        outcome = "ok";
      } else if (sub == "xfer") {
        // "server xfer VERB SOURCE-URL FOLDER-URL": ecce-copy / ecce-move.
        vector<string> lines;
        moveForCommand(a, vector<EcceURL>(1, hookURL(b)), c, lines);
        for (size_t i = 0; i < lines.size(); i++)
          outcome += (i ? ";" : "") + lines[i];
      } else if (sub == "paste") {
        // "server paste copy|cut FOLDER-URL SOURCE-URL...": the GUI Copy/Cut
        // and Paste, which go through Resource::copy/move, not ecce-copy.
        // The failure text is taken from paste() instead of its dialog.
        vector<EcceURL> srcs;
        for (string u = c; !u.empty(); u.clear(), args >> u)
          srcs.push_back(hookURL(u));
        WxResourceTreeItemData *from = srcs.empty() ? 0
            : findNode(srcs[0], true, true);
        WxResourceTreeItemData *to = findNode(hookURL(b), true, true);
        if (!from || !to) {
          outcome = "error: no such node";
        } else {
          p_treeCtrl->SelectItem(from->GetId());
          copySelectionToClipboard(a == "cut");
          p_clipboard = srcs;
          p_treeCtrl->SelectItem(to->GetId());
          p_pasteMessage.clear();
          paste();
          string flat = p_pasteMessage;
          for (size_t i = 0; i < flat.size(); i++)
            if (flat[i] == '\n') flat.replace(i, 1, " | ");
          outcome = p_pasteMessage.empty() ? "ok" : "refused: " + flat;
        }
      } else if (sub == "launchcheck") {
        outcome = refuseAddedLaunch(vector<EcceURL>(1, hookURL(a)))
                  ? "refused" : "allowed";
      } else if (sub == "moveto") {
        // "server moveto copy|cut SOURCE-URL FOLDER-URL": the Move to... /
        // Copy to... menu items after the folder dialog.
        if (!findNode(hookURL(b), true, true)) outcome = "no such source";
        else {
          const string why = transferTo(a == "cut", hookURL(c));
          outcome = why.empty() ? "ok" : "refused: " + why;
        }
      } else if (sub == "drop") {
        // "server drop move|copy SOURCE-URL FOLDER-URL": a drag of SOURCE onto
        // FOLDER's tree node.  Answers what the drop became (move, copy,
        // cancel) and the text of any dialog it would have shown.
        WxResourceTreeItemData *to = findNode(hookURL(c), false, true);
        if (!to) outcome = "error: no such folder";
        else {
          p_pasteMessage.clear();
          const wxDragResult r = dropOnNode(vector<EcceURL>(1, hookURL(b)), to,
                                            a == "move" ? wxDragMove : wxDragCopy);
          outcome = r == wxDragMove ? "move" : r == wxDragCopy ? "copy" : "cancel";
          string flat = p_pasteMessage;
          std::replace(flat.begin(), flat.end(), '\n', ' ');
          if (!flat.empty()) outcome += ": " + flat;
          p_pasteMessage.clear();
        }
      } else if (sub == "deleteall") {
        // "server deleteall URL...": Edit > Delete of these items, its
        // question answered Yes to All; the text of the dialogs it shows.
        vector<EcceURL> urls;
        for (string u = a; !u.empty(); u.clear(), u = b, b = c, c.clear())
          urls.push_back(hookURL(u));
        for (string u; args >> u; ) urls.push_back(hookURL(u));
        p_pasteMessage.clear();
        p_testDeleteAnswer = wxID_YES_TO_ALL;
        deleteUrls(urls);
        p_testDeleteAnswer = 0;
        string flat = p_pasteMessage;
        std::replace(flat.begin(), flat.end(), '\n', ' ');
        outcome = flat.empty() ? "ok" : "ok: " + flat;
        p_pasteMessage.clear();
      }
    } else if (command == "examples") {
      // File > Open Example Calculations
      // "examples SET" imports a set without the dialog (default getting-started)
      string message;
      const string set = line.size() > command.size() + 1 ? calcName : kFirstStartSet;
      bool created = false;
      string made = openExampleSet(set, message,
                                   created);
      outcome = made.empty() ? "not made: " + message
                             : "ok " + made + (created ? " created" : " existing");
    } else if (command == "examplesdialog") {
      // the dialog, shown without blocking, for a screenshot
      int unused = -1;
      makeExamplesDialog(this, &unused)->Show();
      outcome = "ok";
    } else if (command == "examplesmenu") {
      // the menu item itself (disabler, message), not openExampleSet() alone
      wxCommandEvent ev(wxEVT_COMMAND_MENU_SELECTED,
                        CalcMgrGUI::wxID_OPENEXAMPLES);
      ProcessEvent(ev);
      outcome = "ok";
    } else if (command == "newproject" || command == "newcalc") {
      // File > New Project / New <code> Calculation, without the name
      // prompt: "newproject NAME" in the home, "newcalc PROJECT NAME TYPE"
      // with the code's applicationType (QuantumESPRESSO).
      std::istringstream args(calcName);
      string a, b, type;
      args >> a >> b >> type;
      ResourceDescriptor& rd = ResourceDescriptor::getResourceDescriptor();
      Resource *parentRes = EDSIFactory::getResource(
          command == "newproject" ? home : home.getChild(a));
      ResourceType *rt = command == "newproject"
          ? rd.getResourceType("collection", "ecceProject", "")
          : rd.getResourceType("virtual_document", "ecceCalculation", type);
      string name = command == "newproject" ? a : b;
      if (!parentRes || !rt) {
        outcome = "no parent or type";
      } else {
        Resource *made = parentRes->createChild(name, rt);
        WxResourceTreeItemData *parentNode =
            findNode(parentRes->getURL(), true, true);
        if (parentNode) p_treeCtrl->refresh(parentNode);
        if (made) findNode(made->getURL(), true, true);
        outcome = made ? "ok " + made->getURL().toString() : "not created";
      }
    } else if (command == "new") {
      // "new PARENT-URL TYPE": File > New with TYPE, the resource type's
      // name in ResourceDescriptor.xml (gromacs_md_study), made in PARENT
      // as the New menu does it, named by the type's label.  The tool the
      // Organizer opens for a new resource, if any, starts as after New.
      std::istringstream args(calcName);
      string parentUrl, typeName;
      args >> parentUrl >> typeName;
      ResourceDescriptor& rd = ResourceDescriptor::getResourceDescriptor();
      ResourceType *rt = 0;
      vector<ResourceType*> types = rd.getResourceTypes();
      for (size_t i = 0; i < types.size() && !rt; i++)
        if (types[i]->getName() == typeName) rt = types[i];
      WxResourceTreeItemData *parentNode = findNode(hookURL(parentUrl),
                                                    true, true);
      if (!rt || !parentNode) {
        outcome = !rt ? "no resource type " + typeName : "no parent node";
      } else {
        string error;
        p_testCreateError = &error;
        createResource(rt, parentNode, true);
        p_testCreateError = 0;
        outcome = error.empty() ? "ok" : "error: " + error;
      }
    } else if (command == "workflowrecipelist" || command == "workflowrecipe" ||
               command == "workflowrecipepanel" || command == "workflowrecipecreate" ||
               command == "workflowkeydata" || command == "workflowrate" ||
               command == "workflowfragorb" ||
               command == "workflowresults" || command == "workflowmark" ||
               command == "workflowsaverecipe" || command == "workflowlink" ||
               command == "workflowstructure" || command == "workflowrecipehere") {
      // Recipes (Recipe.H, RecipePanel.H); WF is the workflow's URL.
      //   workflowrecipelist            the recipes found: id:variants;...
      //   workflowrecipe WF ID VARIANT SOURCE|- [method=M] [basis=B] [solvent=S]
      //     Create boxes without the panel
      //   workflowrecipepanel PNG|- WF ID VARIANT SOURCE|- [method=M] [basis=B] [solvent=S]
      //     opens the set-up panel on SOURCE's box (or none), sets the
      //     choices and takes a picture; answers with the panel's report
      //   workflowrecipehere WF STEP    the box menu's Apply Recipe from here
      //     on STEP: its labels, then the panel's report
      //     (flag autorun: tick "Run the remaining steps automatically")
      //   workflowrecipecreate WF       Create boxes in the open panel
      //   workflowkeydata WF            the key-data box as text, "|" for newlines
      //   workflowrate WF [T=K] [png=FILE] [details=PNG] [csv=FILE] [range=LOW:HIGH:STEP]
      //     the Rate box as text ("|" for newlines); the picture of the window;
      //     with details or csv, the Temperature range window for the range: what
      //     it shows after " details: ", its picture, and its Save as CSV
      //   workflowfragorb WF [png=FILE] [details=PNG] [csv=FILE]
      //     the Fragment orbitals box as text ("|" for newlines); the picture
      //     of the window; its Details window's picture, report and CSV
      //   fragments=ATOMS:CHARGE:MULT/... (workflowrecipe, workflowrecipepanel)
      //     the fragments of a recipe with fragment steps (#201)
      //   workflowresults WF            each box's result line: "name: text|..."
      //   workflowmark WF STEP KEY THERMO   make a copied step a recipe step (KEY: reactant, ts, ...)
      //   workflowsaverecipe WF ID TITLE   Save Workflow as Recipe
      //   workflowlink WF SRC DST NAME     a link between two steps
      //   workflowstructure WF STEP FROM   stores FROM's structure in STEP as
      //     the Builder does, then what its ecce_url_subject notice triggers
      std::istringstream args(calcName);
      string png, wfUrl, rid, vid, src, flag, method, basis, solvent;
      if (command == "workflowrecipepanel") args >> png >> wfUrl >> rid >> vid >> src;
      else if (command == "workflowrecipe") args >> wfUrl >> rid >> vid >> src;
      else if (command == "workflowmark") args >> wfUrl >> rid >> vid >> src >> method;
      else if (command == "workflowsaverecipe" || command == "workflowlink" ||
               command == "workflowstructure" || command == "workflowrecipehere")
        args >> wfUrl >> rid >> vid >> src;
      else args >> wfUrl;
      bool autorun = false;
      string rateT, ratePng, rateCsv, rateRange, fragSpec, detailsPng;
      while (args >> flag) {
        if (flag.compare(0, 10, "fragments=") == 0) fragSpec = flag.substr(10);
        if (flag.compare(0, 8, "details=") == 0) detailsPng = flag.substr(8);
        if (flag.compare(0, 2, "T=") == 0) rateT = flag.substr(2);
        if (flag.compare(0, 4, "png=") == 0) ratePng = flag.substr(4);
        if (flag.compare(0, 4, "csv=") == 0) rateCsv = flag.substr(4);
        if (flag.compare(0, 6, "range=") == 0) rateRange = flag.substr(6);
        if (flag == "autorun") autorun = true;
        if (flag.compare(0, 7, "method=") == 0) method = flag.substr(7);
        if (flag.compare(0, 6, "basis=") == 0) basis = flag.substr(6);
        if (flag.compare(0, 8, "solvent=") == 0) solvent = flag.substr(8);
      }
      if (command == "workflowrecipelist") {
        outcome = "ok";
        vector<string> problems;
        vector<Recipe> all = loadRecipes(recipeDirs(), &problems);
        for (size_t i = 0; i < problems.size(); i++) outcome += " problem[" + problems[i] + "]";
        for (size_t i = 0; i < all.size(); i++) {
          outcome += " " + all[i].id + ":";
          for (size_t k = 0; k < all[i].variants.size(); k++)
            outcome += (k ? "," : "") + all[i].variants[k].id;
          outcome += all[i].site ? "(site)" : "";
        }
      } else {
        WxResourceTreeItemData *wfNode = findNode(hookURL(wfUrl), true, true);
        Session *wf = wfNode ? dynamic_cast<Session*>(wfNode->getResource()) : 0;
        SessionProjectContextPanel *spc = 0;
        WorkflowPanel *wp = 0;
        if (wf) {
          p_treeCtrl->SelectItem(wfNode->GetId());
          for (int i = 0; i < 5; i++) wxYield();
          spc = dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
          wp = spc ? spc->getWorkflowPanel() : 0;
        }
        Resource *source = 0;
        if (wf && (command == "workflowrecipe" || command == "workflowrecipepanel") &&
            !src.empty() && src != "-") {
          vector<Resource*> members = wf->getMembers();
          for (size_t i = 0; i < members.size(); i++)
            if (members[i]->getURL() == hookURL(src)) source = members[i];
        }
        if (!wf || !wp) outcome = "no workflow panel";
        else if (command == "workflowrecipe") {
          vector<Recipe> all = loadRecipes(recipeDirs());
          const Recipe *r = 0;
          for (size_t i = 0; i < all.size(); i++) if (all[i].id == rid) r = &all[i];
          const RecipeVariant *v = 0;
          for (size_t i = 0; r && i < r->variants.size(); i++)
            if (r->variants[i].id == vid) v = &r->variants[i];
          if (!v) outcome = "error: no such recipe or variant";
          else {
            WorkflowSteps::Levels levels;
            for (size_t i = 0; i < r->roles.size(); i++)
              levels[r->roles[i].id] = std::make_pair(
                  method.empty() ? r->roles[i].method : method,
                  basis.empty() ? r->roles[i].basis : basis);
            if (!solvent.empty()) levels["solvent"] = std::make_pair("", solvent);
            RecipeVariant made = *v;
            if (hasFragmentSteps(*v)) {
              vector<RecipeFragment> parts, proposed;
              vector<int> z;
              if (source) proposed = WorkflowSteps::proposedFragments(source, &z);
              if (!parseFragments(fragSpec, parts))
                parts = source ? proposed : vector<RecipeFragment>{{"1", 0, 1}, {"rest", 0, 1}};
              made = expandFragments(*v, parts, z);
            }
            string why = wp->recipeCreate(*r, made, levels, source, autorun);
            outcome = why.empty() ? "ok " + WorkflowSteps::info(wf) : "error: " + why;
          }
        } else if (command == "workflowrecipepanel") {
          wp->pick(source ? source->getURL() : EcceURL(), false);
          if (source) p_contextPanel->selectResource(source->getURL());
          else wp->selectResource(EcceURL());
          wp->closeRecipe();
          RecipePanel *panel = wp->openRecipe();
          if (!panel) outcome = "error: no panel";
          else if (!panel->selectRecipe(rid) || !panel->selectVariant(vid))
            outcome = "error: no such recipe or variant";
          else {
            if (!method.empty() || !basis.empty())
              for (const auto &lv : panel->levels())
                if (lv.first != "solvent") panel->setLevel(lv.first, method.empty() ? lv.second.first : method,
                                basis.empty() ? lv.second.second : basis);
            if (!solvent.empty()) panel->setLevel("solvent", "", solvent);
            vector<RecipeFragment> parts;
            if (parseFragments(fragSpec, parts)) panel->setFragments(parts);
            panel->setAutoRun(autorun);
            ToolTabs::screenWindow(this)->SetSize(1500, 900);
            Raise();
            for (int i = 0; i < 8; i++) wxYield();
            panel->scrollToFragments();
            for (int i = 0; i < 4; i++) wxYield();
            outcome = (png == "-" || ecceWindowShot(ToolTabs::screenWindow(this), png) ? "ok " : "not saved ") +
                      panel->report();
          }
        } else if (command == "workflowrecipehere") {
          wp->closeRecipe();
          const string labels = wp->rightClick(hookURL(rid), false);
          RecipePanel *panel = labels.find("Apply Recipe from here") != string::npos
                                   ? wp->recipeFromHere() : 0;
          for (int i = 0; i < 4; i++) wxYield();
          outcome = panel ? "ok " + panel->report() : "error: " + labels;
        } else if (command == "workflowrecipecreate") {
          RecipePanel *panel = wp->recipePanel();
          if (!panel) outcome = "error: no panel";
          else {
            panel->createClicked();
            outcome = wp->recipePanel() ? "error: panel still open: " + wp->recipePanel()->problem()
                                        : "ok " + WorkflowSteps::info(wf);
          }
        } else if (command == "workflowresults") {
          outcome = "ok " + wp->resultLines();
        } else if (command == "workflowrate") {
          ToolTabs::screenWindow(this)->SetSize(1500, 900);
          Raise();
          for (int i = 0; i < 4; i++) wxYield();
          string t = wp->rateText(rateT);
          for (int i = 0; i < 4; i++) wxYield();
          for (size_t i = 0; i < t.size(); i++) if (t[i] == '\n') t[i] = '|';
          outcome = "ok " + t;
          if (!ratePng.empty()) outcome += ecceWindowShot(ToolTabs::screenWindow(this), ratePng) ? " png saved" : " png failed";
          if (!detailsPng.empty() || !rateCsv.empty()) {
            RateDetailsDialog *d = wp->rateWindow(rateRange);
            if (!d) outcome += " details: none";
            else {
              string shown = d->report();
              for (int i = 0; i < 10; i++) wxYield();
              if (!detailsPng.empty())
                outcome += ecceWindowShot(d, detailsPng) ? " details-png saved" : " details-png failed";
              if (!rateCsv.empty()) {
                d->saveCsv(rateCsv);
                shown = d->report();
              }
              for (char &c : shown) if (c == '\n') c = '|';
              outcome += " details: " + shown;
              d->Destroy();
            }
          }
        } else if (command == "workflowfragorb") {
          ToolTabs::screenWindow(this)->SetSize(1500, 900);
          Raise();
          for (int i = 0; i < 4; i++) wxYield();
          string t = wp->fragOrbText();
          for (int i = 0; i < 4; i++) wxYield();
          for (size_t i = 0; i < t.size(); i++) if (t[i] == '\n') t[i] = '|';
          outcome = "ok " + t;
          if (!ratePng.empty()) outcome += ecceWindowShot(ToolTabs::screenWindow(this), ratePng) ? " png saved" : " png failed";
          if (!detailsPng.empty() || !rateCsv.empty()) {
            FragOrbDetailsDialog *d = wp->fragOrbDetails();
            if (!d) outcome += " details: none";
            else {
              d->SetSize(1300, 760);
              d->Show();
              for (int i = 0; i < 10; i++) wxYield();
              outcome += " details: " + d->report();
              if (!detailsPng.empty())
                outcome += ecceWindowShot(d, detailsPng) ? " details-png saved" : " details-png failed";
              if (!rateCsv.empty()) outcome += d->saveCsv(rateCsv) ? " csv saved" : " csv failed";
              d->Destroy();
            }
          }
        } else if (command == "workflowkeydata") {
          string t = wp->keyDataText();
          for (size_t i = 0; i < t.size(); i++) if (t[i] == '\n') t[i] = '|';
          outcome = "ok " + t;
        } else if (command == "workflowstructure") {
          PropertyTask *from = dynamic_cast<PropertyTask*>(EDSIFactory::getResource(hookURL(vid)));
          ChemistryTask *to = 0;
          vector<Resource*> members = wf->getMembers();
          for (size_t i = 0; i < members.size(); i++)
            if (members[i]->getURL() == hookURL(rid)) to = dynamic_cast<ChemistryTask*>(members[i]);
          Fragment *frag = from ? from->fragment() : 0;
          if (!to || !frag) outcome = "error: no such step or structure";
          else {
            to->fragment(frag);
            outcome = "ok " + structureStored(hookURL(rid));
          }
          delete frag;
        } else if (command == "workflowmark") {
          Resource *step = 0;
          vector<Resource*> members = wf->getMembers();
          for (size_t i = 0; i < members.size(); i++)
            if (members[i]->getURL() == hookURL(rid)) step = members[i];
          if (!step) outcome = "error: no such step";
          else {
            const string ns = VDoc::getEcceNamespace();
            step->addProp(ns + ":recipe.step", step->getName());
            step->addProp(ns + ":recipe.key", vid == "-" ? "" : vid);
            step->addProp(ns + ":recipe.thermo", src == "1" ? "1" : "0");
            wf->addProp(ns + ":recipe", "marked/main");
            wp->refresh();
            outcome = "ok";
          }
        } else if (command == "workflowsaverecipe") {
          outcome = wp->saveAsRecipe(rid, vid);
        } else if (command == "workflowlink") {
          Resource *from = 0, *to = 0;
          vector<Resource*> members = wf->getMembers();
          for (size_t i = 0; i < members.size(); i++) {
            if (members[i]->getURL() == hookURL(rid)) from = members[i];
            if (members[i]->getURL() == hookURL(vid)) to = members[i];
          }
          if (!from || !to) outcome = "error: no such step";
          else {
            wf->addLink(from, to, Session::INPUT_PROVIDER, src);
            wf->saveLinkbase();
            wp->refresh();
            outcome = "ok";
          }
        }
      }
    } else if (command == "workflowsash") {
      // workflowsash [N]: drag the current view's divider, or report it.
      SessionProjectContextPanel *spc =
          dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
      WorkflowPanel *wp = spc ? spc->getWorkflowPanel() : 0;
      wxSplitterWindow *split = wp ? dynamic_cast<wxSplitterWindow*>(wp->GetParent()) : 0;
      if (!split) outcome = "no workflow splitter";
      else {
        if (line.size() > command.size() + 1) {
          const int x = split->GetClientSize().x / 2;
          wxMouseEvent down(wxEVT_LEFT_DOWN);
          down.SetEventObject(split);
          down.SetPosition(wxPoint(x, split->GetSashPosition() + split->GetSashSize() / 2));
          down.SetLeftDown(true);
          split->GetEventHandler()->ProcessEvent(down);
          wxMouseEvent move(wxEVT_MOTION);
          move.SetEventObject(split);
          move.SetPosition(wxPoint(x, atoi(calcName.c_str()) + split->GetSashSize() / 2));
          move.SetLeftDown(true);
          split->GetEventHandler()->ProcessEvent(move);
          wxMouseEvent up(wxEVT_LEFT_UP);
          up.SetEventObject(split);
          up.SetPosition(move.GetPosition());
          split->GetEventHandler()->ProcessEvent(up);
        }
        // The panel shares its height out after the size event (CallAfter).
        for (int i = 0; i < 5; i++) wxYield();
        Preferences prefs("Organizer");
        int saved = -1;
        prefs.getInt("Organizer.Workflow.Sash", saved);
        outcome = "ok sash=" + std::to_string(split->GetSashPosition()) +
                  " saved=" + std::to_string(ewxBitmap::scaled(saved)) +
                  " top=" + std::to_string(wp->GetSize().y) +
                  " table=" + std::to_string(split->GetWindow2()->GetSize().y) +
                  " help-height=" + std::to_string(wp->helpHeight()) +
                  " " + wp->layoutReport();
      }
    } else if (command == "workfloworient") {
      // workfloworient vertical|horizontal: the current workflow view.
      SessionProjectContextPanel *spc =
          dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
      WorkflowPanel *wp = spc ? spc->getWorkflowPanel() : 0;
      if (!wp) outcome = "no workflow panel";
      else if (calcName != "vertical" && calcName != "horizontal")
        outcome = "expected vertical|horizontal";
      else {
        wp->setVertical(calcName == "vertical");
        outcome = "ok " + wp->layoutReport();
      }
    } else if (command == "workflowcreate" || command == "workflowpropose" ||
               command == "workflowcreatedialog" ||
               command == "workflowcreatemenu") {
      // Several calculations of one folder into a workflow (#874):
      //   workflowpropose CALC...   the proposed links, "ok A>B:name:why,.."
      //   workflowcreate TARGET CALC... [link=A:B[=role]] [autolinks]
      //     as ecce-workflow create; TARGET a workflow URL or a new name
      //   workflowcreatedialog PNG|- new|WF CALC...   the dialog shown (and
      //     saved), not answered: "ok links=LABEL;LABEL"
      //   workflowcreatemenu new|WF CALC...   the rows selected in the table,
      //     the menu's action run and its dialog answered Move: "ok WF"
      std::istringstream args(calcName);
      string png, target, w;
      vector<EcceURL> urls;
      vector<string> links;
      bool autoLinks = false;
      if (command == "workflowcreatedialog") args >> png;
      if (command != "workflowpropose") args >> target;
      while (args >> w) {
        if (w.compare(0, 5, "link=") == 0) links.push_back(w.substr(5));
        else if (w == "autolinks") autoLinks = true;
        else urls.push_back(hookURL(w));
      }
      Session *into = target.find("://") == string::npos ? 0 :
          dynamic_cast<Session*>(EDSIFactory::getResource(hookURL(target)));
      vector<Resource*> calcs;
      if (command == "workflowcreate") {
        outcome = workflowCreateForCommand(target, urls, links, autoLinks);
      } else if (command == "workflowcreatemenu") {
        WxResourceTreeItemData *parent = urls.empty() ? 0 :
            findNode(urls[0].getParent(), true, true);
        if (parent) {
          p_treeCtrl->SelectItem(parent->GetId());
          for (int i = 0; i < 40; i++) { wxYield(); wxMilliSleep(50); }
        }
        if (p_contextPanel) p_contextPanel->selectResources(urls);
        p_focusOnTree = false;
        wxTimer answer;
        answer.Bind(wxEVT_TIMER, [](wxTimerEvent&) {
          for (wxWindowList::compatibility_iterator n =
                 wxTopLevelWindows.GetFirst(); n; n = n->GetNext()) {
            wxDialog *d = dynamic_cast<wxDialog*>(n->GetData());
            if (d && d->IsModal()) d->EndModal(wxID_OK);
          }
        });
        answer.Start(1000);
        makeWorkflowFromRows(into);
        answer.Stop();
        // A new workflow is named after one of the calculations.
        EcceURL wfUrl = into ? into->getURL() : EcceURL();
        Session *wf = into;
        for (size_t i = 0; !wf && i < urls.size(); i++) {
          wfUrl = urls[i].getParent().getChild(urls[i].getFilePathTail() +
                                              "_workflow");
          wf = dynamic_cast<Session*>(EDSIFactory::getResource(wfUrl));
        }
        outcome = wf ? "ok " + wfUrl.toString() + " members=" +
                       std::to_string(wf->numMembers())
                     : string("error: no workflow made");
      } else {
        string why = severalWorkflowRefusal(urls, into, &calcs);
        if (!why.empty()) outcome = "error: " + why;
        else if (command == "workflowpropose") {
          outcome = "ok ";
          for (const WorkflowSteps::ProposedLink& l :
               proposeWorkflowLinks(calcs, into))
            outcome += l.source->getURL().getFilePathTail() + ">" +
                       l.target->getURL().getFilePathTail() + ":" + l.name +
                       ":" + l.why + ",";
        } else {
          ResourceType *wt = 0;
          for (ResourceType *rt :
               ResourceDescriptor::getResourceDescriptor().getResourceTypes())
            if (rt->getName() == "workflow") wt = rt;
          vector<WorkflowSteps::ProposedLink> proposed =
              proposeWorkflowLinks(calcs, into);
          WorkflowImportDialog dlg(this, calcs.size(), proposed, wt,
                                   into ? "" : newWorkflowName(calcs, proposed),
                                   into ? into->getName() : "");
          dlg.Show();
          for (int i = 0; i < 5; i++) wxYield();
          outcome = png == "-" || ecceWindowShot(&dlg, png) ? "ok links="
                                                            : "not saved links=";
          for (size_t i = 0; i < proposed.size(); i++)
            outcome += (i ? ";" : "") + WorkflowImportDialog::label(proposed[i]);
          dlg.Hide();
        }
      }
    } else if (command.compare(0, 8, "workflow") == 0) {
      // Workflows (WorkflowSteps.H); WF is the workflow's URL.
      //   workflowstep WF TYPE NAME SOURCE|- [nogeom] [nocharge] [nomethod] [hess] [cluster=N,R]
      //     a code button without the dialog (type = e.g. orca_es)
      //     point=last|max|N: the scan point the link carries
      //     best=N: from a CREST ensemble, N steps (conformers by energy)
      //     patterns: one step per coordination pattern of the ensemble
      //   workflowjoin WF TYPE NAME SRC=role[@point] ...   a join, roles
      //     reactant|product|tsguess; the step's structure files as
      //     TS Search writes them: workflowqst WF STEP
      //   workflowmake CALC [NAME]   Make Workflow...: CALC is moved into a
      //     new workflow; "ok WF step=URL view=workflow selected" (#807, #1010)
      //   workflowmove CALC WF       Move into Workflow >
      //   workflowinfo WF       steps, states, carried values and links
      //   workflowlaunch WF     Launch Ready Steps without dialogs
      //     flags: geomfrom=CALC-URL (its input geometry), charge=N, mult=N
      //   workflowcopy WF CALC-URL NAME   a stored calculation as a first step
      //   workflowready WF      the steps Launch Ready Steps would launch
      //   workflowautorun WF on|off|query   the auto-run setting and "started=1|0",
      //     set by Launch Ready Steps (#736, #926)
      //   workflowlaunchstep WF STEP   launch that one step if it is ready
      //   workflowplay WF       play button of each box: "name:1|0:reason|.."
      //   workflowautorunclick WF on|off   tick the view's auto-run box as a
      //     click does: "ok shown=1|0 autorun=on|off" (#902)
      //   workflowclose WF folder   WF shown, then its folder selected in
      //     the tree: "ok view=table|workflow selected=<url>" (#931)
      //   workflowstate WF STEP   the step's state and why it is not ready (#901)
      //   workflowshot PNG WF   the Organizer showing WF; the drawing's checks
      //   workflowdialogshot PNG WF TYPE SOURCE   the New-step dialog, or
      //     the New-join dialog for sources joined by commas
      //   workflowdialogcluster WF TYPE SOURCE CENTRE RADIUS   the New-step
      //     dialog's cluster choice set: "ok shown=1|0 carry=N,R info=..."
      //   workflownew WF TYPE panel|tree SOURCE|-   a new step as the view's
      //     code button or the tree's New menu makes it, the New-step dialog
      //     logged instead of shown: "ok <made> dialogs=carry;|nocarry;"
      //   workflowicons WF      box icons and tree icons, polled until
      //     they agree: "ok|differ icons=STEP:N,.. tree=STEP:N,.."
      //   workflowlaunchbutton WF   the view's Launch Ready Steps button:
      //     label, shown, inside the view (not clicked)
      //   workflowmenu WF STEP  a right-click on STEP's box: the menu's
      //     labels, or "error: ..." with what threw (#681)
      //   workflowcrestcheck WF STEP   Launch's CREST check: "ok fromopt=1|0"
      std::istringstream args(calcName);
      string a, b, c, d, flag, geomFrom;
      vector<string> joinArgs;
      int setCharge = -99, setMult = 0;
      WorkflowSteps::Carry carry;
      if (command == "workflowstep") {
        args >> a >> b >> c >> d;
        while (args >> flag) {
          if (flag == "nogeom") carry.geometry = false;
          if (flag == "nocharge") carry.chargeMult = false;
          if (flag == "hess") carry.hessian = true;
          if (flag.compare(0, 9, "geomfrom=") == 0) geomFrom = flag.substr(9);
          if (flag == "nomethod") carry.method = false;
          if (flag.compare(0, 6, "point=") == 0) carry.point = flag.substr(6);
          if (flag == "patterns") carry.perPattern = true;
          if (flag.compare(0, 8, "cluster=") == 0)
            sscanf(flag.c_str() + 8, "%d,%lf", &carry.clusterCentre,
                   &carry.clusterRadius);
          if (flag.compare(0, 5, "best=") == 0) carry.best = atoi(flag.c_str() + 5);
          if (flag.compare(0, 7, "charge=") == 0) setCharge = atoi(flag.c_str() + 7);
          if (flag.compare(0, 5, "mult=") == 0) setMult = atoi(flag.c_str() + 5);
        }
      } else if (command == "workflowcopy" || command == "workflowmenu" ||
                 command == "workflowqst" || command == "workflowmake" ||
                 command == "workflowcrestcheck" ||
                 command == "workflowautorun" || command == "workflowlaunchstep" ||
                 command == "workflowsetlaunch" ||
                 command == "workflowautorunclick" || command == "workflowstate" ||
                 command == "workflowclose" ||
                 command == "workflowmove") {
        args >> a >> b >> c >> d;
      } else if (command == "workflowjoin") {
        args >> a >> b >> c;
        while (args >> flag) joinArgs.push_back(flag);
      } else if (command == "workflownew") {
        args >> a >> b >> c >> d;       // c = panel|tree, d = source or -
      } else if (command == "workflowdialogcluster") {
        args >> a >> b >> c >> d >> flag;   // d = centre, flag = radius
      } else if (command == "workflowshot" || command == "workflowdialogshot") {
        args >> d >> a >> b >> c;       // d = PNG
      } else {
        args >> a;
      }
      WxResourceTreeItemData *wfNode = findNode(hookURL(a), true, true);
      Session *wf = wfNode ? dynamic_cast<Session*>(wfNode->getResource()) : 0;
      ResourceType *rt = 0;
      if (command == "workflowstep" || command == "workflowdialogshot" ||
          command == "workflowdialogcluster" ||
          command == "workflowjoin" || command == "workflownew") {
        vector<ResourceType*> types =
            ResourceDescriptor::getResourceDescriptor().getResourceTypes();
        for (size_t i = 0; i < types.size() && !rt; i++)
          if (types[i]->getName() == b) rt = types[i];
      }
      auto step = [&](const string& url) -> Resource* {
        if (!wf || url.empty() || url == "-") return 0;
        vector<Resource*> members = wf->getMembers();
        for (size_t i = 0; i < members.size(); i++)
          if (members[i]->getURL() == hookURL(url)) return members[i];
        return 0;
      };
      if (command == "workflowmake" || command == "workflowmove") {
        // workflowmake CALC [NAME]; workflowmove CALC WF (a is the calc)
        WxResourceTreeItemData *cn = findNode(hookURL(a), true, true);
        Resource *calc = cn ? cn->getResource() : 0;
        Session *into = command == "workflowmove"
            ? dynamic_cast<Session*>(EDSIFactory::getResource(hookURL(b))) : 0;
        EcceURL wfUrl;
        if (!calc) outcome = "error: no such calculation";
        else if (command == "workflowmove" && !into)
          outcome = "error: no such workflow";
        else {
          const string leaf = hookURL(a).getFilePathTail();
          string name = (command == "workflowmake" && !b.empty()) ? b
                        : leaf + "_workflow";
          string why = moveIntoWorkflow(calc, into, name, &wfUrl);
          if (!why.empty()) outcome = "error: " + why;
          else {
            EcceURL step = wfUrl.getChild(leaf);
            showInWorkflow(wfUrl, step);
            // Selected only in the workflow's own view, the one the user sees.
            SessionProjectContextPanel *spc =
                dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
            const bool inView = spc && spc->getWorkflowPanel() && p_panelNode &&
                                p_panelNode->getUrl() == wfUrl;
            bool sel = false;
            if (inView)
              for (const EcceURL &u : p_contextPanel->getSelections())
                if (u == step) sel = true;
            outcome = string("ok ") + wfUrl.toString() + " step=" +
                      step.toString() + (inView ? " view=workflow" : " view=other") +
                      (sel ? " selected" : " unselected");
          }
        }
      } else if (!wf) {
        outcome = "no workflow";
      } else if (command == "workflowstep") {
        Resource *source = step(d);
        if (d != "-" && !d.empty() && !source) outcome = "no such source step";
        else {
          string result;
          Resource *made = rt ? newWorkflowStep(wf, rt, source, false, &result,
                                                c == "-" ? "" : c, carry)
                              : 0;
          if (made && (!geomFrom.empty() || setCharge != -99 || setMult)) {
            ChemistryTask *task = dynamic_cast<ChemistryTask*>(made);
            PropertyTask *from = geomFrom.empty() ? dynamic_cast<PropertyTask*>(made)
                : EDSIFactory::getPropertyTask(hookURL(geomFrom));
            Fragment *frag = from ? from->fragment() : 0;
            if (frag && task) {
              if (setCharge != -99) frag->charge(setCharge);
              task->fragment(frag);
            }
            delete frag;
            ICalculation *calc = dynamic_cast<ICalculation*>(made);
            if (calc && setMult)
              calc->spinMultiplicity((SpinMult::SpinMultEnum)setMult);
          }
          outcome = !rt ? "no resource type " + b
                  : made ? "ok " + result : "error: " + result;
        }
      } else if (command == "workflowjoin") {
        vector<WorkflowSteps::JoinSource> sources;
        string bad;
        for (size_t i = 0; i < joinArgs.size(); i++) {
          size_t eq = joinArgs[i].rfind('=');
          Resource *src = eq == string::npos ? 0 : step(joinArgs[i].substr(0, eq));
          if (!src) { bad = "no such source step " + joinArgs[i]; break; }
          WorkflowSteps::JoinSource js = {src, "", ""};
          const string rp = joinArgs[i].substr(eq + 1);
          const size_t at = rp.find('@');
          js.role = rp.substr(0, at);
          if (at != string::npos) js.point = rp.substr(at + 1);
          sources.push_back(js);
        }
        if (!bad.empty()) outcome = "error: " + bad;
        else {
          string result;
          Resource *made = rt ? newWorkflowJoin(wf, rt, sources, false, &result,
                                                c == "-" ? "" : c)
                              : 0;
          outcome = !rt ? "no resource type " + b
                  : made ? "ok " + result : "error: " + result;
        }
      } else if (command == "workflowqst") {
        // The structure files TS Search hands to the input generator.
        ICalculation *calc = dynamic_cast<ICalculation*>(step(b));
        if (!calc) outcome = "no such step";
        else {
          string tmplS = TempStorage::systemTempDir() + "/wfqst-XXXXXX";
          char *tmpl = &tmplS[0];
          if (!mkdtemp(tmpl)) outcome = "error: no temporary directory";
          else {
            string status, warning;
            const bool neb = tsEndsOf(calc->runtype().name()) == TS_ENDS_XYZ;
            const string base = string(tmpl) + "/ts";
            char *here = getcwd(0, 0);
            if (neb && chdir(tmpl) != 0) {}      // neb files go to the cwd
            bool ok = neb ? nebWriteStructureFiles(calc, status, warning)
                          : qstWriteStructureFiles(calc, base, status, warning);
            if (here) { if (chdir(here) != 0) {} free(here); }
            outcome = (ok ? "ok " : "error: ") + string(tmpl) + " runtype=" +
                      calc->runtype().name() + " status=" + status +
                      " warning=" + warning;
          }
        }
      } else if (command == "workflowcopy") {
        //  Not an ICalculation: a GROMACS or LAMMPS run is an MdTask.
        Resource *from = EDSIFactory::getResource(hookURL(b));
        EcceURL to = wf->getURL().getChild(c);
        if (!from || !from->copy(to)) outcome = "error: copy failed";
        else {
          Resource *made = EDSIFactory::getResource(to);
          wf->addMember(made);
          wf->saveLinkbase();
          WxResourceTreeItemData *node = findNode(wf->getURL(), true, false);
          if (node) p_treeCtrl->refresh(node);
          outcome = "ok " + to.toString();
        }
      } else if (command == "workflowcrestcheck") {
        TaskJob *t = dynamic_cast<TaskJob*>(step(b));
        outcome = !t ? string("no such step") : string("ok fromopt=") +
                  (Launch::crestFromOptimisation(t) ? "1" : "0");
      } else if (command == "workflowready") {
        vector<string> waiting;
        vector<Resource*> ready = WorkflowSteps::readySteps(wf, &waiting);
        outcome = "ok ready:";
        for (size_t i = 0; i < ready.size(); i++) outcome += " " + ready[i]->getName();
        outcome += " waiting:";
        for (size_t i = 0; i < waiting.size(); i++) outcome += " " + waiting[i];
      } else if (command == "workflowinfo") {
        outcome = "ok " + WorkflowSteps::info(wf);
      } else if (command == "workflowlaunch") {
        launchReadySteps(wf, false, &outcome, "");
      } else if (command == "workflowautorun") {
        if (b == "on" || b == "off") WorkflowSteps::setAutoRun(wf, b == "on");
        outcome = string("ok autorun=") + (WorkflowSteps::autoRun(wf) ? "on" : "off") +
                  " started=" + (WorkflowSteps::runStarted(wf) ? "1" : "0");
      } else if (command == "workflowsetlaunch") {
        // workflowsetlaunch WF STEP MACHINE RUNDIR: the launch settings the
        // Launcher would store on the step.
        TaskJob *t = dynamic_cast<TaskJob*>(step(b));
        if (!t) outcome = "error: no such step";
        else {
          Launchdata l = t->launchdata();
          l.machine = c;
          l.rundir = d;
          l.totalprocs = 1;
          l.nodes = 1;
          l.queue = "normal";
          const char *u = getenv("ECCE_REALUSER");
          l.user = u ? u : "";
          // And the input deck the Calculation Editor would have stored.
          std::istringstream deck("##XtbHeader##\n##chemsys##\n");
          outcome = t->launchdata(l) && t->putInputFile("xtb.xtbin", &deck)
                  ? "ok" : "error: not stored";
        }
      } else if (command == "workflowlaunchstep") {
        Resource *s = step(b);
        if (!s) outcome = "error: no such step";
        else launchStep(wf, s, false, &outcome);
      } else if (command == "workflowstate") {
        TaskJob *t = dynamic_cast<TaskJob*>(step(b));
        if (!t) outcome = "error: no such step";
        else {
          const string rt = WorkflowSteps::untouchedRunType(t);
          outcome = "ok state=" + ResourceUtils::stateToString(t->getState()) +
                    (rt.empty() ? "" : " untouched=" + rt) + " notready=" +
                    t->getProp(VDoc::getEcceNamespace() +
                               WorkflowSteps::kNotReadyProp);
        }
      } else if (command == "workflowclose") {
        p_treeCtrl->SelectItem(wfNode->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        SessionProjectContextPanel *spc =
            dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
        WorkflowPanel *wp = spc ? spc->getWorkflowPanel() : 0;
        if (!wp) {
          outcome = "no workflow panel";
        } else {
          closeWorkflowView(wf->getURL().toString());
          for (int i = 0; i < 20; i++) { wxYield(); wxMilliSleep(50); }
          spc = dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
          WxResourceTreeItemData *sel = p_treeCtrl->getSelection();
          outcome = string("ok view=") +
                    (spc && spc->getWorkflowPanel() ? "workflow" : "table") +
                    " selected=" + (sel ? sel->getUrl().toString() : "-");
        }
      } else if (command == "workflowautorunclick") {
        p_treeCtrl->SelectItem(wfNode->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        SessionProjectContextPanel *spc =
            dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
        WorkflowPanel *wp = spc ? spc->getWorkflowPanel() : 0;
        if (!wp) {
          outcome = "no workflow panel";
        } else {
          wp->clickAutoRun(b == "on");
          for (int i = 0; i < 20; i++) { wxYield(); wxMilliSleep(50); }
          spc = dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
          WxResourceTreeItemData *sel = p_treeCtrl->getSelection();
          const bool shown = spc && spc->getWorkflowPanel() && sel &&
                             sel->getUrl() == wf->getURL();
          outcome = string("ok shown=") + (shown ? "1" : "0") + " autorun=" +
                    (WorkflowSteps::autoRun(wf) ? "on" : "off");
        }
      } else if (command == "workflowplay") {
        // The play button of every box: "name:1|0:reason", once queued
        // notices and any launch batch (auto-run's included) are done.
        for (int i = 0; i < 600 && (p_batch || !p_autoPending.empty() ||
                                    !p_queuedUpdates.empty()); i++) {
          wxYield();
          wxMilliSleep(50);
        }
        p_treeCtrl->SelectItem(wfNode->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        SessionProjectContextPanel *spc =
            dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
        WorkflowPanel *wp = spc ? spc->getWorkflowPanel() : 0;
        outcome = wp ? "ok " + wp->playReport() : "no workflow panel";
      } else if (command == "workflowicons") {
        // Box icons and tree icons read in the same poll, until they agree
        // (the tree follows a stored state change a moment later) or 10 s.
        SessionProjectContextPanel *spc =
            dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
        WorkflowPanel *wp = spc ? spc->getWorkflowPanel() : 0;
        if (!wp) {
          outcome = "no workflow panel";
        } else {
          string boxes, tree;
          bool same = false;
          for (int i = 0; i < 200 && !same; i++) {
            if (i) { wxYield(); wxMilliSleep(50); }
            string rep = wp->layoutReport();
            size_t at = rep.find("icons=");
            boxes = at == string::npos ? "" : rep.substr(at + 6);
            tree.clear();
            vector<Resource*> members = wf->getMembers();
            for (size_t m = 0; m < members.size(); m++) {
              WxResourceTreeItemData *n = p_treeCtrl->findNode(
                  members[m]->getURL(), true, true);
              tree += (m ? "," : "") + members[m]->getName() + ":" +
                  (n ? std::to_string(p_treeCtrl->GetItemState(n->GetId()))
                     : string("-"));
            }
            auto sorted = [](const string& list) {
              std::vector<string> v;
              std::istringstream in(list);
              for (string t; std::getline(in, t, ',');) v.push_back(t);
              std::sort(v.begin(), v.end());
              return v;
            };
            same = sorted(boxes) == sorted(tree);
          }
          outcome = string(same ? "ok" : "differ") + " icons=" + boxes +
                    " tree=" + tree;
        }
      } else if (command == "workflowshot") {
        p_treeCtrl->SelectItem(wfNode->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        SessionProjectContextPanel *spc =
            dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
        WorkflowPanel *wp = spc ? spc->getWorkflowPanel() : 0;
        if (!wp) outcome = "no workflow panel";
        else {
          if (!c.empty()) {      // an optional box to show selected
            p_contextPanel->selectResource(hookURL(c));
            wxYield();
          }
          ToolTabs::screenWindow(this)->SetSize(1300, 900);     // the whole drawing and the code bar
          Raise();
          for (int i = 0; i < 5; i++) wxYield();
          wp->layoutReport();
          outcome = (ecceWindowShot(ToolTabs::screenWindow(this), d) ? "ok " : "not saved ") +
                    wp->layoutReport();
        }
      } else if (command == "workflownew") {
        p_treeCtrl->SelectItem(wfNode->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        SessionProjectContextPanel *spc =
            dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
        WorkflowPanel *wp = spc ? spc->getWorkflowPanel() : 0;
        size_t code = 0;
        while (code < WorkflowSteps::codes().size() &&
               rt && WorkflowSteps::codes()[code].typeName != rt->getName())
          code++;
        const size_t before = wf->numMembers();
        string dialogs;
        p_testStepDialogs = &dialogs;
        string error;
        if (!rt || !wp || code >= WorkflowSteps::codes().size())
          error = "no resource type, panel or code";
        else if (c == "panel") {
          if (d != "-") wp->pick(hookURL(d), false);
          wp->codeClicked(code);
        } else {
          if (d != "-") p_contextPanel->selectResource(hookURL(d));
          p_testCreateError = &error;
          createResource(rt, wfNode, false);
          p_testCreateError = 0;
        }
        p_testStepDialogs = 0;
        outcome = !error.empty() ? "error: " + error
                : wf->numMembers() == before ? "error: no step made dialogs=" + dialogs
                : "ok dialogs=" + dialogs;
      } else if (command == "workflowlaunchbutton") {
        p_treeCtrl->SelectItem(wfNode->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        SessionProjectContextPanel *spc =
            dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
        WorkflowPanel *wp = spc ? spc->getWorkflowPanel() : 0;
        outcome = wp ? "ok " + wp->launchButtonReport() : "no workflow panel";
      } else if (command == "workflowmenu") {
        p_treeCtrl->SelectItem(wfNode->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        SessionProjectContextPanel *spc =
            dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
        WorkflowPanel *wp = spc ? spc->getWorkflowPanel() : 0;
        if (!wp) outcome = "no workflow panel";
        else {
          string got = wp->rightClick(hookURL(b), false);
          outcome = got.compare(0, 6, "error:") == 0 ? got : "ok " + got;
        }
      } else if (command == "workflowdialogcluster") {
        Resource *source = step(c);
        const WorkflowSteps::Code *code = 0;
        for (size_t i = 0; i < WorkflowSteps::codes().size(); i++)
          if (rt && rt->getName() == WorkflowSteps::codes()[i].typeName)
            code = &WorkflowSteps::codes()[i];
        if (!rt || !code) outcome = "no resource type " + b;
        else {
          WorkflowStepDialog dlg(this, wf, *code, rt, source);
          dlg.Show();
          for (int i = 0; i < 5; i++) wxYield();
          const string got = dlg.testCluster(atoi(d.c_str()), atof(flag.c_str()));
          outcome = string("ok shown=") + (dlg.hasClusterChoice() ? "1 " : "0 ") + got;
          dlg.Hide();
        }
      } else if (command == "workflowdialogshot") {
        Resource *source = step(c);
        const WorkflowSteps::Code *code = 0;
        for (size_t i = 0; i < WorkflowSteps::codes().size(); i++)
          if (rt && rt->getName() == WorkflowSteps::codes()[i].typeName)
            code = &WorkflowSteps::codes()[i];
        if (!rt || !code) outcome = "no resource type " + b;
        else if (c.find(',') != string::npos) {
          vector<Resource*> sources;
          std::istringstream list(c);
          string one;
          while (std::getline(list, one, ','))
            if (Resource *r = step(one)) sources.push_back(r);
          WorkflowJoinDialog dlg(this, wf, *code, rt, sources);
          dlg.Show();
          for (int i = 0; i < 5; i++) wxYield();
          outcome = ecceWindowShot(&dlg, d) ? "ok" : "not saved";
          dlg.Hide();
        } else {
          WorkflowStepDialog dlg(this, wf, *code, rt, source);
          dlg.Show();
          for (int i = 0; i < 5; i++) wxYield();
          outcome = ecceWindowShot(&dlg, d) ? "ok" : "not saved";
          outcome += string(" carry=") + (dlg.hasCarry() ? "1" : "0");
          dlg.Hide();
        }
      } else {
        outcome = "unknown workflow command";
      }
    } else if (command == "gmximport") {
      // "gmximport PARENT-URL RUN-DIR": import a GROMACS run (layout in
      // GromacsImport.H) as a GROMACS MD study in PARENT.
      std::istringstream args(calcName);
      string parentUrl, runDir;
      args >> parentUrl >> runDir;
      WxResourceTreeItemData *parentNode = findNode(hookURL(parentUrl),
                                                    true, true);
      string message, made;
      if (parentNode)
        made = importGromacsRun(parentNode->getResource(), "GROMACS_Import",
                                runDir, message);
      if (parentNode) p_treeCtrl->refresh(parentNode);
      outcome = !parentNode ? "error: no parent node"
              : (made.empty() || !message.empty()) ? "error: " + message
              : "ok " + made;
    } else if (command == "gmxrun") {
      // "gmxrun PARENT-URL MDP|- STRUCTURE|- TOPOLOGY|- [TPR]": make a
      // GROMACS run from files in PARENT (createGromacsRun); "-" is no file.
      std::istringstream args(calcName);
      string parentUrl, mdp, gro, top, tpr, message;
      args >> parentUrl >> mdp >> gro >> top >> tpr;
      if (mdp == "-") mdp.clear();
      if (gro == "-") gro.clear();
      if (top == "-") top.clear();
      if (tpr == "-") tpr.clear();
      WxResourceTreeItemData *parentNode = findNode(hookURL(parentUrl),
                                                    true, true);
      string made;
      if (parentNode)
        made = createGromacsRun(parentNode->getResource(), mdp, gro, top, tpr,
                                message);
      if (parentNode) p_treeCtrl->refresh(parentNode);
      outcome = !parentNode ? "error: no parent node"
              : made.empty() ? "error: " + message
              : "ok " + made + (message.empty() ? "" : " " + message);
    } else if (command == "gmxstudyfiles") {
      // "gmxstudyfiles STUDY-URL KIND MDP GRO TOP": File > Import Files into
      // Study... with STUDY selected and its dialogs answered.
      std::istringstream args(calcName);
      string studyUrl, kind, mdp, gro, top, message;
      args >> studyUrl >> kind >> mdp >> gro >> top;
      // Fresh: the study may have been made after the tree read its folder.
      WxResourceTreeItemData *node = findNodeFresh(hookURL(studyUrl), true);
      WxResourceTreeItemData *study = gromacsStudyNode();
      string made;
      if (study)
        made = createGromacsRun(study->getResource(), mdp, gro, top, "",
                                message, "", kind);
      if (study) p_treeCtrl->refresh(study);
      outcome = !node || !study ? "error: not in a GROMACS study"
              : made.empty() ? "error: " + message
              : "ok " + made + (message.empty() ? "" : " " + message);
    } else if (command == "delete") {
      // "delete URL": Edit > Delete with its question answered Yes; the
      // answer has the question, or why it is not allowed.
      Resource *res = EDSIFactory::getResource(hookURL(calcName));
      bool allowed = false;
      string question;
      if (res) res->getDeleteMessage(allowed, question);
      std::replace(question.begin(), question.end(), '\n', ' ');
      string why;
      if (allowed &&
          !p_treeCtrl->removeFromTree(hookURL(calcName), true, &why)) {
        allowed = false;
        std::replace(why.begin(), why.end(), '\n', ' ');
        question = "delete failed (" + why + ") " + question;
      }
      outcome = (allowed ? "ok " : "error: ") + question;
    } else if (command == "gmximportsel") {
      // "gmximportsel PROJECT-URL RUN-DIR": File > Import GROMACS Run...
      // with PROJECT selected and RUN-DIR chosen.
      std::istringstream args(calcName);
      string parentUrl, runDir, message;
      args >> parentUrl >> runDir;
      findNode(hookURL(parentUrl), true, true);
      string made = importGromacsFrom(runDir, message);
      outcome = (made.empty() || !message.empty()) ? "error: " + message
              : "ok " + made;
    } else if (command == "idle") {
      // "idle MS": run the event loop for MS ms, so that what a notice
      // started with CallAfter is done before the next command.
      const wxLongLong end = wxGetLocalTimeMillis() + atoi(calcName.c_str());
      while (wxGetLocalTimeMillis() < end) { wxYield(); wxMilliSleep(20); }
      outcome = "ok";
    } else if (command == "state") {
      Resource *res = EDSIFactory::getResource(hookURL(calcName));
      ICalculation *icalc = dynamic_cast<ICalculation*>(res);
      outcome = icalc ? ResourceUtils::stateToString(icalc->getState())
                      : "no such calculation";
    } else if (command == "setstate") {
      // "setstate <calc url> running|completed|...": the stored state, as
      // the monitor would leave it (for views that draw it).
      std::istringstream args(calcName);
      string u, n;
      args >> u >> n;
      TaskJob *job = dynamic_cast<TaskJob*>(EDSIFactory::getResource(hookURL(u)));
      int found = -1;
      for (int i = 0; i <= (int)WxState::OUT_OF_CONTACT; i++)
        if (WxState::getName((ResourceDescriptor::RUNSTATE)i, false) == n) found = i;
      if (n == "imported") found = (int)ResourceDescriptor::STATE_LOADED;
      if (n == "failed") found = (int)ResourceDescriptor::STATE_FAILED;
      if (n == "waiting") found = (int)ResourceDescriptor::STATE_WAITING;
      outcome = !job ? "no such task" : found < 0 ? "no such state"
              : job->setState((ResourceDescriptor::RUNSTATE)found) ? "ok" : "not set";
      // The notice a job monitor's state change brings, so the Organizer
      // reacts to it as to a real one (auto-run, #736).
      if (outcome == "ok") queueUpdate(UPDATE_CHANGED, job->getURL());
    } else if (command == "walk") {
      // Select and expand every node below the home as a user clicking
      // through the tree does: the tree's own event handlers run.
      WxResourceTreeItemData *top = findNode(home, true, false);
      int visited = 0;
      std::vector<wxTreeItemId> todo;
      if (top) todo.push_back(top->GetId());
      while (!todo.empty() && visited < 50) {
        wxTreeItemId id = todo.back();
        todo.pop_back();
        p_treeCtrl->SelectItem(id);
        p_treeCtrl->Expand(id);
        wxYield();
        visited++;
        wxTreeItemIdValue cookie;
        for (wxTreeItemId c = p_treeCtrl->GetFirstChild(id, cookie);
             c.IsOk(); c = p_treeCtrl->GetNextChild(id, cookie))
          todo.push_back(c);
      }
      outcome = top ? "ok, " + std::to_string(visited) + " nodes"
                    : "no home in the tree";
    } else if (command == "message") {
      setMessage(calcName, WxFeedback::INFO);
      outcome = "ok";
    } else if (command == "autoreloads") {
      // "autoreloads": how many automatic reloads have run
      outcome = std::to_string(p_autoReloads);
    } else if (command == "autoshown") {
      // "autoshown": the folder being watched or polled, and how
      outcome = p_autoUrl + (p_autoLocal ? " watched" : " polled");
      outcome += string(" idle=") + (autoRefreshIdle() ? "1" : "0") + " dirty=" + (p_autoDirty ? "1" : "0")
                 + " disabler=" + std::to_string(p_disablerCount) + " busy=" + std::to_string(p_uiBusy)
                 + " capture=" + (wxWindow::GetCapture() ? "1" : "0") + " focus="
                 + (wxWindow::FindFocus() ? string(wxString(wxWindow::FindFocus()->GetClassInfo()->GetClassName()).ToUTF8()) : string("none"));
      if (p_autoWatcher) {
        wxArrayString ps;
        p_autoWatcher->GetWatchedPaths(&ps);
        for (size_t i = 0; i < ps.GetCount(); i++) outcome += " [" + string(ps[i].ToUTF8()) + "]";
      }
    } else if (command == "select") {
      // "select URL": select that node as a click does
      WxResourceTreeItemData *node = findNode(hookURL(calcName), true, true);
      if (!node) outcome = "not in the tree";
      else { p_treeCtrl->SelectItem(node->GetId()); outcome = "ok"; }
    } else if (command == "desk") {
      // "desk": the details pane as the screen gets it (#1237): size, shown,
      // the splitter's size, the tool-tab notebook's selection and page
      // count, and the window chain up to the top level with hidden ones
      // marked.
      wxWindow *desk = p_contextPanel ? p_contextPanel->getWidget() : 0;
      if (!desk || !p_splitterWindow) outcome = "no desk";
      else {
        wxAuiNotebook *nb = 0;
        for (wxWindow *w = desk; w && !nb; w = w->GetParent()) nb = wxDynamicCast(w->GetParent(), wxAuiNotebook);
        const wxSize d = desk->GetSize(), sp = p_splitterWindow->GetClientSize();
        std::ostringstream o;
        o << "desk " << d.x << "x" << d.y << " shown=" << desk->IsShownOnScreen()
          << " splitter=" << sp.x << "x" << sp.y << " sel=";
        if (nb && nb->GetSelection() != wxNOT_FOUND) o << nb->GetSelection(); else o << "none";
        o << " pages=" << (nb ? (int)nb->GetPageCount() : 0) << " "
          << ToolTabs::screenState(desk).utf8_str()
          << " node=" << (p_panelNode ? p_panelNode->getUrl().toString() : string("none"))
          << " chain=" << deskChain(desk);
        outcome = o.str();
      }
    } else if (command == "refreshtimes") {
      // "refreshtimes": the last details-pane refresh's timing line and the
      // pane's formula text (#1237)
      CalculationContextPanel *cp = dynamic_cast<CalculationContextPanel*>(p_contextPanel);
      outcome = cp ? CalculationContextPanel::lastRefreshTimings() + " formula=[" + cp->fieldText("empiricalFormula") + "]"
                   : "no calculation pane";
    } else if (command == "listing") {
      // "listing": whether an SSH folder listing is running, whether its
      // progress panel is up, and how many results were applied (#1220)
      outcome = p_listing ? "loading " + p_listing->url : string("idle");
      outcome += string(" bar=") + (p_listingBar && p_listingBar->IsShown() ? "1" : "0")
                 + " applied=" + std::to_string(p_listingsApplied);
    } else if (command == "listingcancel") {
      cancelListing("Listing cancelled.");
      outcome = "ok";
    } else if (command == "selection") {
      WxResourceTreeItemData *n = p_treeCtrl->GetSelection().IsOk() ? dynamic_cast<WxResourceTreeItemData*>(
          p_treeCtrl->GetItemData(p_treeCtrl->GetSelection())) : 0;
      outcome = n ? n->getUrl().toString() : "none";
    } else if (command == "treechildren") {
      // "treechildren URL": the names of the node's children in the tree
      WxResourceTreeItemData *node = findNode(hookURL(calcName), false, false);
      if (!node) outcome = "not in the tree";
      else {
        outcome = "ok";
        wxTreeItemIdValue ck;
        for (wxTreeItemId c = p_treeCtrl->GetFirstChild(node->GetId(), ck); c.IsOk();
             c = p_treeCtrl->GetNextChild(node->GetId(), ck))
          outcome += " " + string(p_treeCtrl->GetItemText(c).ToUTF8());
      }
    } else if (command == "toolselection") {
      // "toolselection": what Tools > Energy Calculator and the other
      // tools act on, the selection getSelection() reads (#951).
      getSelection();
      outcome = "ok";
      for (const EcceURL &u : p_currentSelection) outcome += " " + u.toString();
    } else if (command == "boxpoint") {
      // "boxpoint STEP-URL": "X Y", the screen point of a click on that
      // step's box in the workflow view shown (#951).
      SessionProjectContextPanel *spc =
          dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
      WorkflowPanel *wp = spc ? spc->getWorkflowPanel() : 0;
      outcome = !wp ? "no workflow view" : "ok " + wp->boxPoint(hookURL(calcName));
    } else if (command == "tablerow") {
      // "tablerow ROW": "X Y URL", the screen centre of that row of the
      // project or workflow/study folder table, for a real click (#951).
      ProjectContextPanel *t = tableOf(p_contextPanel);
      outcome = !t ? "no table" : "ok " + t->rowAt(atoi(calcName.c_str()));
    } else if (command == "tableclick") {
      // "tableclick ROW [ctrl] [shift]": a left click on that row of the
      // project table, with those keys held; answers the selected rows.
      ProjectContextPanel *t = tableOf(p_contextPanel);
      if (!t) outcome = "no table";
      else {
        t->clickRow(atoi(calcName.c_str()), calcName.find("ctrl") != string::npos,
                    calcName.find("shift") != string::npos);
        outcome = "ok";
        for (const EcceURL &u : t->getSelections()) outcome += " " + u.toString();
      }
    } else if (command == "tableselect" || command == "tableselected") {
      // "tableselect URL": select that row; "tableselected": the selected rows
      ProjectContextPanel *t = tableOf(p_contextPanel);
      if (!t) outcome = "no table";
      else {
        if (command == "tableselect") t->selectResources(vector<EcceURL>(1, hookURL(calcName)));
        outcome = "ok";
        for (const EcceURL &u : t->getSelections()) outcome += " " + u.toString();
      }
    } else if (command == "modal") {
      // "modal SECONDS": a modal dialog for that long (a stand-in for any dialog)
      int secs = atoi(calcName.c_str());
      wxTimer *t = new wxTimer();
      wxDialog dlg(this, wxID_ANY, "test");
      t->Bind(wxEVT_TIMER, [&dlg](wxTimerEvent&) { dlg.EndModal(wxID_OK); });
      t->StartOnce(secs * 1000);
      outcome = "ok";
      dlg.ShowModal();
      delete t;
    } else if (command == "refresh") {
      WxResourceTreeItemData *node = findNode(project, true, true);
      if (node) {
        p_treeCtrl->refresh(node);
        onSelectionChange(true);
        outcome = "ok, " + std::to_string(
            p_treeCtrl->GetChildrenCount(node->GetId(), false)) + " children";
      } else outcome = "not in the tree";
    } else if (command == "dropitem") {
      // "dropitem <calc URL>": delete that calculation's tree item (as a
      // tree reload or a move does) and leave the panel shown as it is,
      // the state until the selection moves on (#1431).  Answers the URL
      // the panel names.
      WxResourceTreeItemData *node = findNode(hookURL(calcName), true, true);
      if (!node) outcome = "not in the tree";
      else {
        p_treeCtrl->Delete(node->GetId());
        CalculationContextPanel *cp =
            dynamic_cast<CalculationContextPanel*>(p_contextPanel);
        outcome = "ok, panel " + (cp ? cp->getUrl().toString() : string("none"));
      }
    } else if (command == "browse" || command == "open") {
      Resource *homeRes = EDSIFactory::getResource(home);
      if (!homeRes) {
        outcome = "no home " + home.toString();
      } else {
        ResourceDescriptor& rd = ResourceDescriptor::getResourceDescriptor();
        Resource *projRes = EDSIFactory::getResource(project);
        if (!projRes)
          projRes = homeRes->createChild("session-test",
              rd.getResourceType("collection", "ecceProject", ""));
        Resource *calcRes = 0;
        if (projRes && command == "open") {
          EcceURL calc = project.getChild(calcName);
          calcRes = EDSIFactory::getResource(calc);
          if (!calcRes)
            calcRes = projRes->createChild(calcName,
                rd.getResourceType("virtual_document", "ecceCalculation",
                                   "NWChem"));
        }
        WxResourceTreeItemData *node =
          findNode(calcRes ? calcRes->getURL() : project, true, true);
        if (!projRes || (command == "open" && !calcRes)) outcome = "not created";
        else if (!node) outcome = "not in the tree";
        else if (calcRes) {
          ICalculation *icalc = dynamic_cast<ICalculation*>(calcRes);
          outcome = string("ok, state ") +
                    (icalc ? ResourceUtils::stateToString(icalc->getState())
                           : string("?"));
        } else outcome = "ok";
      }
    } else if (line == "publish") {
      JMSMessage *msg = newMessage();
      msg->addProperty("action", "start");
      outcome = publish("ecce_activity", *msg) ? "sent" : "not sent";
      delete msg;
    } else if (command == "tail") {
      std::istringstream words(calcName);
      string machine, user, file;
      words >> machine >> user >> file;
      if (user == "-") user = "";
      string error;
      WxTailWindow *tail = followFile("test", machine, "", user, file, error);
      if (!here) return;
      p_testTail = tail;
      outcome = p_testTail ? "ok, " + p_testTail->backend()
                           : "error: " + error;
    } else if (command == "tail-wait") {
      bool seen = false;
      for (int i = 0; i < 600 && p_testTail && !seen; i++) {
        seen = p_testTail->text().find(calcName) != string::npos;
        if (!seen) { wxYield(); wxMilliSleep(100); }
        if (!here) return;
      }
      outcome = !p_testTail ? "no tail window"
                : seen ? "ok, " + std::to_string(p_testTail->lineCount()) +
                         " lines" : "timeout";
    } else if (command == "tail-snap") {
      outcome = p_testTail && p_testTail->snapshot(calcName) ? "saved"
                                                             : "not saved";
    } else if (command == "panelmessage") {
      // "panelmessage URL": select the node already in the tree and tell
      // the no-access panel's text (newlines shown as |), if that is shown.
      WxResourceTreeItemData *node = findNode(hookURL(calcName), true, false);
      if (!node) node = findNode(hookURL(calcName), true, true);
      if (!node) {
        outcome = "not in the tree";
      } else {
        p_treeCtrl->SelectItem(node->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        NoAccessContextPanel *na = dynamic_cast<NoAccessContextPanel*>(p_contextPanel);
        if (na) {
          string t = string(na->message().ToUTF8());
          for (size_t i = 0; i < t.size(); i++) if (t[i] == '\n') t[i] = '|';
          outcome = "ok " + t;
        } else outcome = "ok other panel";
      }
    } else if (command == "panelkind") {
      // "panelkind URL": select the node and tell which panel class shows.
      WxResourceTreeItemData *node = findNode(hookURL(calcName), true, false);
      if (!node) node = findNode(hookURL(calcName), true, true);
      if (!node) {
        outcome = "not in the tree";
      } else {
        p_treeCtrl->SelectItem(node->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        outcome = "ok ";
        if (dynamic_cast<CalculationContextPanel*>(p_contextPanel))
          outcome += "CalculationContextPanel";
        else if (dynamic_cast<PropertyContextPanel*>(p_contextPanel))
          outcome += "PropertyContextPanel";
        else outcome += "other";
      }
    } else if (command == "foldertable") {
      // "foldertable URL": select that folder, wait until its table is
      // built, and tell the rows shown and the seconds it took (#675).
      wxStopWatch watch;
      WxResourceTreeItemData *node = findNode(hookURL(calcName), true, true);
      if (!node) {
        outcome = "not in the tree";
      } else {
        p_treeCtrl->SelectItem(node->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        ProjectContextPanel *pcp = dynamic_cast<ProjectContextPanel*>(p_contextPanel);
        outcome = pcp ? "ok rows=" + std::to_string(pcp->rowCount()) +
                        " seconds=" + std::to_string(watch.Time() / 1000.0)
                      : "no project panel";
      }
    } else if (command == "packs") {
      // "packs codes": the codes New offers in a project (#475), comma list.
      // "packs missing URL": the pack a calculation's code needs, or "none".
      std::istringstream args(calcName);
      string sub, url;
      args >> sub >> url;
      if (sub == "codes") {
        ResourceType *proj = ResourceDescriptor::getResourceDescriptor().
            getResourceType("collection", "ecceProject", "");
        vector<ResourceType*> types;
        if (proj) types = proj->getOfferedContains(false);
        outcome = "";
        for (ResourceType *t : types) {
          if (t->getApplicationType().empty()) continue;
          outcome += (outcome.empty() ? "" : ",") + t->getApplicationType();
        }
      } else if (sub == "missing") {
        TaskJob *task = dynamic_cast<TaskJob*>(EDSIFactory::getResource(hookURL(url)));
        const JCode *code = task ? task->application() : 0;
        outcome = !task ? "no calculation" : !code ? "no code"
                : code->missingPack().empty() ? "none"
                : code->missingPack() + " | " + code->missingPackMessage();
      } else {
        outcome = "usage: packs codes | packs missing URL";
      }
    } else if (command == "summary") {
      WxResourceTreeItemData *node = findNode(hookURL(calcName), true, true);
      if (!node) {
        outcome = "not in the tree";
      } else {
        p_treeCtrl->SelectItem(node->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        wxWindow *panel = p_contextPanel ? p_contextPanel->getWidget() : 0;
        static const char *fields[][2] = {
          {"Formula", "empiricalFormula"}, {"Atoms", "numAtoms"},
          {"Electrons", "numElectrons"}, {"Symmetry", "symmetrygroup"},
          {"Basis", "name"}, {"Polarization", "coordsys"},
          {"Functions", "numFunctions"}, {"Primitives", "numPrimitives"},
          {"Theory", "theory"}, {"Runtype", "runtype"},
          {"Charge", "charge"}, {"SpinMult", "spinmultiplicity"},
          {"OpenShells", "openshells"}, {"CDFitting", "chargeFittingName"}};
        outcome = panel ? "ok" : "no context panel";
        for (auto& f : fields) {
          wxWindow *w = panel ? panel->FindWindow(f[1]) : 0;
          wxStaticText *t = dynamic_cast<wxStaticText*>(w);
          outcome += string(" ") + f[0] + "=" +
                     (t ? string(t->GetLabel().ToUTF8()) : string("<none>"));
        }
        // The theory's tooltip names the code's own keyword (#1560).
        {
          wxWindow *w = panel ? panel->FindWindow("theory") : 0;
          const wxString tip = w ? w->GetToolTipText() : wxString();
          outcome += string(" TheoryTip=") +
                     (tip.empty() ? string("<none>") : string(tip.ToUTF8()));
        }
        // The Launch Info rows that exist, as "label@x,y" (#648).
        static const char *launchLabels[] = {"Machine:", "Processors:",
          "Queue:", "Job ID:", "Queue state:", "Start Date:", "Comp. Date:", "Booked:", "Used:", "Allocation:"};
        outcome += " launch=";
        for (const char *lbl : launchLabels) {
          wxWindow *w = panel ? panel->FindWindow(string("launch:") + lbl) : 0;
          if (!w) continue;
          outcome += string(lbl) + "@" + std::to_string(w->GetPosition().x) +
                     "," + std::to_string(w->GetPosition().y) + ";";
        }
        // Where the values of the blocks start (one common column, #657).
        outcome += " valuex=";
        for (const char *nm : {"theory", "empiricalFormula", "name",
                               "launchvalue:Machine:"}) {
          wxWindow *w = panel ? panel->FindWindow(nm) : 0;
          if (w) outcome += string(nm) + "@" +
                            std::to_string(w->GetPosition().x) + ";";
        }
        // The space between the formula and the "Charge:" column beside it
        // (negative: they overlap).
        wxWindow *formula = panel ? panel->FindWindow("empiricalFormula") : 0;
        wxWindow *charge = panel ? panel->FindWindow("Charge:") : 0;
        if (formula && charge)
          outcome += " formula-gap=" + std::to_string(charge->GetPosition().x -
              formula->GetPosition().x - formula->GetSize().x);
        // Each tool button's label, and "clipped" when it is wider than
        // the button.
        if (panel) {
          for (wxWindow *w : panel->GetChildren()) {
            EcceTool *tool = dynamic_cast<EcceTool*>(w);
            if (!tool || tool->getLabel().empty()) continue;
            bool clipped = tool->GetTextExtent(tool->getLabel()).x >
                           tool->GetSize().x;
            outcome += " tool=" + string(tool->getLabel().ToUTF8()) +
                       (clipped ? ":clipped" : "");
          }
          // Where each tool button is, "label@x,y" (#753).
          outcome += " toolpos=";
          for (wxWindow *w : panel->GetChildren()) {
            EcceTool *tool = dynamic_cast<EcceTool*>(w);
            if (!tool || tool->getLabel().empty()) continue;
            outcome += string(tool->getLabel().ToUTF8()) + "@" +
                       std::to_string(tool->GetPosition().x) + "," +
                       std::to_string(tool->GetPosition().y) + ";";
          }
        }
      }
    } else if (command == "home" || command == "up") {
      // The toolbar's Home and Up buttons, then the selected node's URL.
      wxCommandEvent ev;
      if (command == "home") OnHomeClick(ev); else OnUpClick(ev);
      WxResourceTreeItemData *sel = p_treeCtrl->getSelection();
      outcome = "ok selected=" + (sel ? sel->getUrl().toString() : string("-"));
    } else if (command == "tree") {
      // The tree as drawn: "depth:label" for each node below the hidden
      // root, in order, "[" marking the selected one, then its URL.
      std::function<void(wxTreeItemId, int)> walk =
          [&](wxTreeItemId id, int depth) {
        wxTreeItemIdValue cookie;
        for (wxTreeItemId c = p_treeCtrl->GetFirstChild(id, cookie);
             c.IsOk(); c = p_treeCtrl->GetNextChild(id, cookie)) {
          bool sel = p_treeCtrl->GetSelection() == c;
          outcome += string(" ") + (sel ? "[" : "") + std::to_string(depth) +
                     ":" + string(p_treeCtrl->GetItemText(c).ToUTF8());
          walk(c, depth + 1);
        }
      };
      outcome = "ok";
      walk(p_treeCtrl->GetRootItem(), 0);
      WxResourceTreeItemData *sel = p_treeCtrl->getSelection();
      outcome += " selected=" + (sel ? sel->getUrl().toString() : string("-")) +
                 " up=" + (p_treeCtrl->canSelectParent() ? "yes" : "no");
    } else if (command == "treerects") {
      // "iconw=<normal icon width>", then for each drawn node
      // "depth:label:x:textx:state": where the label starts, in tree pixels,
      // and its run state (-1 none).
      for (int i = 0; i < 5; i++) wxYield();
      std::function<void(wxTreeItemId, int)> walk =
          [&](wxTreeItemId id, int depth) {
        wxTreeItemIdValue cookie;
        for (wxTreeItemId c = p_treeCtrl->GetFirstChild(id, cookie);
             c.IsOk(); c = p_treeCtrl->GetNextChild(id, cookie)) {
          wxRect all, text;
          if (p_treeCtrl->GetBoundingRect(c, all, false) &&
              p_treeCtrl->GetBoundingRect(c, text, true)) {
            outcome += " " + std::to_string(depth) + ":" +
                       string(p_treeCtrl->GetItemText(c).ToUTF8()) + ":" +
                       std::to_string(all.x) + ":" + std::to_string(text.x) +
                       ":" + std::to_string(p_treeCtrl->GetItemState(c));
          }
          if (p_treeCtrl->IsExpanded(c)) walk(c, depth + 1);
        }
      };
      int iconW = 0, iconH = 0;
      if (p_treeCtrl->GetImageList())
        p_treeCtrl->GetImageList()->GetSize(0, iconW, iconH);
      outcome = "ok iconw=" + std::to_string(iconW);
      walk(p_treeCtrl->GetRootItem(), 0);
    } else if (command == "treeflags") {
      // "depth:label" with "+" for a node drawn with an expander and "-"
      // for one that is open, for each node below the hidden root
      std::function<void(wxTreeItemId, int)> walk =
          [&](wxTreeItemId id, int depth) {
        wxTreeItemIdValue cookie;
        for (wxTreeItemId c = p_treeCtrl->GetFirstChild(id, cookie);
             c.IsOk(); c = p_treeCtrl->GetNextChild(id, cookie)) {
          outcome += " " + std::to_string(depth) + ":" +
                     string(p_treeCtrl->GetItemText(c).ToUTF8()) +
                     (p_treeCtrl->ItemHasChildren(c) ? "+" : "") +
                     (p_treeCtrl->IsExpanded(c) ? "-" : "");
          walk(c, depth + 1);
        }
      };
      outcome = "ok";
      walk(p_treeCtrl->GetRootItem(), 0);
    } else if (command == "toolsmenu") {
      // "toolsmenu <url>": the labels of the Tools menu for <url>, which is
      // loaded into the tree if its folder has not been opened yet.
      WxResourceTreeItemData *node = findNode(hookURL(calcName), true, true);
      if (!node) {
        outcome = "not in the tree";
      } else {
        wxMenu menu;
        getToolsMenu(menu, node);
        SeedMenus::apply(&menu);
        outcome = "ok";
        for (size_t i = 0; i < menu.GetMenuItemCount(); i++) {
          wxMenuItem *it = menu.FindItemByPosition(i);
          if (!it->IsSeparator() && !SeedMenus::isHidden(it))
            outcome += " item=" + string(it->GetItemLabel().ToUTF8());
        }
      }
    } else if (command == "helpmenu") {
      // "helpmenu": the Help menu's labels, and the page that Help >
      // Running Codes on This Computer opens and whether it is installed.
      wxMenuBar *mb = ownMenuBar();
      wxMenu *hm = mb->GetMenu(mb->FindMenu(_("&Help")));
      outcome = "ok";
      for (size_t i = 0; i < hm->GetMenuItemCount(); i++) {
        wxMenuItem *it = hm->FindItemByPosition(i);
        if (!it->IsSeparator())
          outcome += " item=" + string(it->GetItemLabelText().ToUTF8());
      }
      string page = WxHelpViewer::pageForKey("RunningCodes");
      string dir = WxHelpViewer::helpDir();
      outcome += " page=" + page + " installed=" +
                 (access((dir + "/index.html").c_str(), R_OK) != 0 ? "no" :
                  access((dir + "/" + page).c_str(), R_OK) == 0 ? "yes" :
                  "missing");
    } else if (command == "toolsclick") {
      // "toolsclick <label>": choose that item of the Tools menu for the
      // current selection; the launch it sends is traced by startApp.
      wxMenu menu;
      getToolsMenu(menu, 0);
      SeedMenus::apply(&menu);
      outcome = "no such item";
      for (size_t i = 0; i < menu.GetMenuItemCount(); i++) {
        wxMenuItem *it = menu.FindItemByPosition(i);
        if (it->IsSeparator() || SeedMenus::isHidden(it) || !it->IsEnabled() ||
            string(it->GetItemLabelText().ToUTF8()) != calcName) continue;
        wxCommandEvent ev(wxEVT_MENU, it->GetId());
        if (it->GetId() == wxID_NEWSTRUCTURE) OnNewStructureClick(ev);
        else ProcessEvent(ev);
        outcome = "ok";
        break;
      }
    } else if (command == "seededitor") {
      // "seededitor name X|about X|tick KEY on|off|items A|B|save|open ID|state" (#953)
      if (!p_seedEditor) p_seedEditor = new SeedEditor(this);
      p_seedEditor->Show();
      outcome = p_seedEditor->test(calcName);
    } else if (command == "filemenu" || command == "newfrommenu") {
      // "filemenu": labels of the File menu's New submenu, as the menu is
      // now. "newfrommenu LABEL": click File > New > LABEL, no name
      // prompt (the resource is named by its type label).
      std::istringstream args(calcName);
      string label, name;
      args >> label >> name;
      wxMenuBar *mb = ownMenuBar();
      wxMenu *fm = mb->GetMenu(mb->FindMenu(_("File")));
      outcome = command == "filemenu" ? "ok" : "no such item";
      for (size_t i = 0; i < fm->GetMenuItemCount(); i++) {
        wxMenuItem *it = fm->FindItemByPosition(i);
        if (!it->GetSubMenu() || it->GetItemLabelText() != "New") continue;
        wxMenu *sub = it->GetSubMenu();
        for (size_t j = 0; j < sub->GetMenuItemCount(); j++) {
          wxMenuItem *si = sub->FindItemByPosition(j);
          string text = string(si->GetItemLabelText().ToUTF8());
          if (command == "filemenu") {
            outcome += " new=" + text;
          } else if (text == label) {
            bool ask = ownMenuBar()->IsChecked(wxID_ASKFORNAME);
            ownMenuBar()->Check(wxID_ASKFORNAME, false);
            wxCommandEvent ev(wxEVT_MENU, si->GetId());
            OnNewResourceClick(ev);
            ownMenuBar()->Check(wxID_ASKFORNAME, ask);
            outcome = "ok";
          }
        }
      }
    } else if (command == "contextmenu") {
      // "contextmenu <url>": the tree's item-menu event for <url>, as a
      // right click sends it, then the labels of the menu's New submenu.
      WxResourceTreeItemData *node = findNode(hookURL(calcName), false, false);
      if (!node) {
        outcome = "not in the tree";
      } else {
        auto newItems = [this]() {
          wxMenu menu;
          getContextMenu(menu);
          wxMenuItem *newItem = menu.FindItem(wxID_NEW);
          wxMenu *sub = newItem ? newItem->GetSubMenu() : 0;
          string items;
          for (size_t i = 0; sub && i < sub->GetMenuItemCount(); i++) {
            wxMenuItem *it = sub->FindItemByPosition(i);
            if (!it->IsSeparator())
              items += string(it->GetItemLabelText().ToUTF8()) + "|";
          }
          return items;
        };
        outcome = "before=" + newItems();
        wxTreeEvent ev(wxEVT_TREE_ITEM_MENU, p_treeCtrl, node->GetId());
        p_treeCtrl->GetEventHandler()->ProcessEvent(ev);
        for (int i = 0; i < 5; i++) wxYield();
        WxResourceTreeItemData *sel = p_treeCtrl->getSelection();
        outcome += " selection=" +
                   (sel ? sel->getUrl().toString() : string("none")) +
                   " new=" + newItems();
      }
    } else if (command == "progress") {
      const string url = calcName.substr(0, calcName.find(' '));
      const string file = calcName.size() > url.size() + 1
                          ? calcName.substr(url.size() + 1) : string();
      std::ifstream in(file.c_str());
      std::stringstream text;
      text << in.rdbuf();
      progressUpdate(hookURL(url), in ? text.str() : string());
      outcome = in ? "ok" : "no file " + file;
    } else if (command == "contact") {
      // "contact <url> lost <epoch>" or "contact <url> ok", as the job
      // store's contact notice arrives.
      const string url = calcName.substr(0, calcName.find(' '));
      const string value = calcName.size() > url.size() + 1
                           ? calcName.substr(url.size() + 1) : string("ok");
      contactUpdate(hookURL(url), value, "");
      outcome = "ok";
    } else if (command == "checklines") {
      // "checklines <url> <line>|<line>": what a machine check said.
      const string url = calcName.substr(0, calcName.find(' '));
      vector<string> lines;
      string rest = calcName.size() > url.size() + 1
                    ? calcName.substr(url.size() + 1) : string();
      for (size_t at; (at = rest.find('|')) != string::npos; rest.erase(0, at + 1))
        lines.push_back(rest.substr(0, at));
      if (!rest.empty()) lines.push_back(rest);
      p_machineCheck[progressKey(hookURL(url))] = lines;
      contactChanged(hookURL(url));
      outcome = "ok";
    } else if (command == "fold") {
      // "fold open|shut", as a click on the box's heading does.
      CalculationContextPanel *panel =
          dynamic_cast<CalculationContextPanel*>(p_contextPanel);
      ProgressBox *box = panel ? panel->getProgressBox() : 0;
      if (box) box->setCollapsed(calcName == "shut");
      for (int i = 0; i < 5; i++) wxYield();
      outcome = box ? string("folded=") + (box->collapsed() ? "1" : "0")
                    : string("no box");
    } else if (command == "exclude" || command == "include") {
      // "exclude <url> <reason...>" / "include <url>": the menu items without
      // the dialog; the reason is stored as ecce:excluded.
      std::istringstream args(calcName);
      string url, reason;
      args >> url;
      std::getline(args >> std::ws, reason);
      vector<EcceURL> sel(1, hookURL(url));
      vector<string> lines;
      annotateForCommand(sel, command == "exclude" ? reason : string(), lines,
                         "excluded");
      outcome = lines.empty() ? string("none") : lines[0];
    } else if (command == "treetip") {
      // "treetip <url>": font strike and text colour of the tree item; an
      // excluded calculation is not marked in the GUI (#805).
      WxResourceTreeItemData *node = p_treeCtrl->findNode(hookURL(calcName), true, true);
      if (!node) outcome = "no node";
      else {
        wxColour c = p_treeCtrl->GetItemTextColour(node->GetId());
        outcome = string("strike=") +
            (p_treeCtrl->GetItemFont(node->GetId()).GetStrikethrough() ? "1" : "0") +
            " grey=" + (c == wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT) ? "1" : "0");
      }
    } else if (command == "treeimage") {
      // "treeimage <url>": whether the row has a background colour (none
      // should), and which ink its icon is drawn in: none, ssh or server.
      WxResourceTreeItemData *node = p_treeCtrl->findNode(hookURL(calcName),
                                                          true, true);
      if (!node || !node->getResource()) outcome = "no node";
      else {
        int img = p_treeCtrl->GetItemImage(node->GetId());
        const char *ink = "none";
        if (img == WxResourceImageList::getInkedImageIndex(node->getResource(), 1)) ink = "ssh";
        else if (img == WxResourceImageList::getInkedImageIndex(node->getResource(), 2)) ink = "server";
        outcome = string("bg=") +
            (p_treeCtrl->GetItemBackgroundColour(node->GetId()).IsOk() ? "1" : "0") +
            " ink=" + ink;
      }
    } else if (command == "treestate") {
      // "treestate <url>": the tree icon shown, against those of running
      // and of out of contact.
      WxResourceTreeItemData *node = p_treeCtrl->findNode(hookURL(calcName),
                                                          true, true);
      if (!node) {
        outcome = "no node";
      } else {
        double lastHeard = 0;
        Resource *r = node->getResource();
        outcome = "image=" + std::to_string(p_treeCtrl->GetItemState(node->GetId())) +
            " running=" + std::to_string((int)ResourceDescriptor::STATE_RUNNING) +
            " lost=" + std::to_string((int)WxState::OUT_OF_CONTACT) +
            " outOfContact=" + (outOfContact(r, lastHeard) ? "1" : "0");
      }
    } else if (command == "iconstyle") {
      // "iconstyle flat|shaded": what Preferences > Colours does, message
      // included, then two seconds for the message to come back.
      Preferences prefs(PrefLabels::GLOBALPREFFILE);
      prefs.setString(PrefLabels::STATEICONSTYLE, calcName);
      prefs.saveFile();
      WxState::refreshStyle();
      JMSMessage *msg = newMessage();
      publish("ecce_preferences_misc", *msg);
      delete msg;
      for (int i = 0; i < 40; i++) { wxYield(); wxMilliSleep(50); }
      outcome = "ok";
    } else if (command == "treeicon") {
      // "treeicon <url>": a checksum of the pixels of the state icon shown.
      WxResourceTreeItemData *node = p_treeCtrl->findNode(hookURL(calcName),
                                                          true, true);
      wxImageList *list = p_treeCtrl->GetStateImageList();
      int state = node ? p_treeCtrl->GetItemState(node->GetId()) : -1;
      if (!node || !list || state < 0) {
        outcome = "no node";
      } else {
        wxImage img = list->GetBitmap(state).ConvertToImage();
        unsigned long sum = 0;
        const size_t n = (size_t)img.GetWidth() * img.GetHeight();
        for (size_t i = 0; i < 3 * n; i++) sum = sum * 31 + img.GetData()[i];
        if (img.HasAlpha())
          for (size_t i = 0; i < n; i++) sum = sum * 31 + img.GetAlpha()[i];
        outcome = "sum=" + std::to_string(sum);
      }
    } else if (command == "size") {
      int w = 0, h = 0;
      std::istringstream(calcName) >> w >> h;
      if (w > 0 && h > 0) ToolTabs::screenWindow(this)->SetSize(w, h);
      for (int i = 0; i < 5; i++) wxYield();
      outcome = "ok " + std::to_string(ToolTabs::screenWindow(this)->GetSize().x) + "x" +
                std::to_string(ToolTabs::screenWindow(this)->GetSize().y);
    } else if (command == "firstvisible") {
      for (int i = 0; i < 5; i++) wxYield();
      wxTreeItemId first = p_treeCtrl->GetFirstVisibleItem();
      outcome = first.IsOk() ? string(p_treeCtrl->GetItemText(first).utf8_str())
                             : string("none");
    } else if (command == "showbox") {
      CalculationContextPanel *panel =
          dynamic_cast<CalculationContextPanel*>(p_contextPanel);
      ProgressBox *box = panel ? panel->getProgressBox() : 0;
      for (int i = 0; i < 5; i++) wxYield();
      if (box) {
        int py = 1;
        panel->GetScrollPixelsPerUnit(0, &py);
        panel->Scroll(-1, panel->CalcUnscrolledPosition(box->GetPosition()).y /
                              std::max(1, py));
        for (int i = 0; i < 5; i++) wxYield();
      }
      outcome = box ? "scrolled" : "no box";
    } else if (command == "panelrows") {
      // Where the last tool row (the Viewer's) ends, the progress box starts
      // and the panel's visible part ends.
      CalculationContextPanel *panel =
          dynamic_cast<CalculationContextPanel*>(p_contextPanel);
      if (!panel) outcome = "no calculation panel";
      else {
        const std::pair<int, int> rows = panel->rowOrder();
        outcome = "ok viewer-end=" + std::to_string(rows.first) +
                  " progress=" + std::to_string(rows.second) +
                  " height=" + std::to_string(panel->GetClientSize().y);
      }
    } else if (command == "scrollsummary") {
      CalculationContextPanel *panel =
          dynamic_cast<CalculationContextPanel*>(p_contextPanel);
      for (int i = 0; i < 5; i++) wxYield();
      if (panel) {
        const wxSize virtualSize = panel->GetVirtualSize();
        const wxSize clientSize = panel->GetClientSize();
        int unitY = 1;
        panel->GetScrollPixelsPerUnit(0, &unitY);
        const int maxY = std::max(0, (virtualSize.y - clientSize.y +
                                      std::max(1, unitY) - 1) /
                                     std::max(1, unitY));
        if (maxY > 0) {
          panel->Scroll(-1, maxY);
          for (int i = 0; i < 5; i++) wxYield();
          panel->Scroll(-1, 0);
          for (int i = 0; i < 5; i++) wxYield();
          outcome = "scrolled to " + std::to_string(maxY) + " and back";
        } else {
          outcome = "no scroll range";
        }
      } else {
        outcome = "no calculation panel";
      }
    } else if (command == "progresspress") {
      // "progresspress N": clicks button N of the progress box; "freed" when
      // the box was deleted inside its own click (#780).
      CalculationContextPanel *panel =
          dynamic_cast<CalculationContextPanel*>(p_contextPanel);
      wxWeakRef<ProgressBox> box(panel ? panel->getProgressBox() : 0);
      wxButton *button = 0;
      int n = atoi(calcName.c_str());
      if (box)
        for (wxWindow *w : box->GetChildren())
          if (wxButton *b = dynamic_cast<wxButton*>(w))
            if (n-- == 0) button = b;
      if (!button) {
        outcome = "no button";
      } else {
        wxCommandEvent press(wxEVT_BUTTON, button->GetId());
        press.SetEventObject(button);
        button->GetEventHandler()->ProcessEvent(press);
        outcome = box ? "alive" : "freed";
      }
    } else if (command == "progressbox") {
      // Yield first: idle events can replace the panel (#1431).
      for (int i = 0; i < 5; i++) wxYield();
      CalculationContextPanel *panel =
          dynamic_cast<CalculationContextPanel*>(p_contextPanel);
      ProgressBox *box = panel ? panel->getProgressBox() : 0;
      if (!box) {
        outcome = "no box";
      } else {
        // An unwanted box stays GTK-visible at zero size (hidden children
        // get allocated while scrolling), so visible means a non-empty area.
        const bool shown = box->IsShownOnScreen() &&
                           box->GetSize().x > 0 && box->GetSize().y > 0;
        outcome = string("shown=") + (shown ? "1" : "0") +
                  " paints=" + std::to_string(box->paints()) +
                  " panel=" + std::to_string((unsigned long)(uintptr_t)panel) +
                  " size=" + std::to_string(box->GetSize().x) + "x" +
                  std::to_string(box->GetSize().y) +
                  " stateicon=" + (panel->getStateIcon() &&
                                   panel->getStateIcon()->outOfContact()
                                   ? "running?" : "plain") +
                  " copyvalue=" + box->copyText(0) +
                  " energyselectable=" + (box->energySelectable() ? "1" : "0");
        // Mouse selection (#501): Ctrl+A on the painted text, as the user would get.
        {
          for (int i = 0; i < 3; i++) wxYield();
          const string sel = box->selectAll();
          int lines = sel.empty() ? 0 : 1;
          for (char c : sel) if (c == '\n') lines++;
          outcome += " selectedlines=" + std::to_string(lines) +
                     " selectedchars=" + std::to_string(sel.size());
        }
        // Where the box and every tool button sit, to see none overlap (#1088).
        outcome += " boxrect=" + std::to_string(box->GetPosition().x) + "," +
                   std::to_string(box->GetPosition().y) + "," +
                   std::to_string(box->GetSize().x) + "," +
                   std::to_string(box->GetSize().y);
        for (wxWindow *w : panel->GetChildren()) {
          EcceTool *tool = dynamic_cast<EcceTool*>(w);
          if (!tool || tool->getLabel().empty()) continue;
          outcome += " toolrect:" + string(tool->getLabel().ToUTF8()) + "=" +
                     std::to_string(tool->GetPosition().x) + "," +
                     std::to_string(tool->GetPosition().y) + "," +
                     std::to_string(tool->GetSize().x) + "," +
                     std::to_string(tool->GetSize().y);
        }
        if (wxWindow *anno = panel->FindWindow("annotation"))
          outcome += " annotation=" + std::to_string(anno->GetSize().x) + " panelclient=" +
                     std::to_string(panel->GetClientSize().x);
        for (const string& l : box->describe()) outcome += " | " + l;
      }
    } else if (command == "allocations") {
      // "allocations": opens Tools > Allocations, waits up to 10 s for the
      // answers and prints each row as "ALLOC: machine|account|used|checked".
      // "allocations refresh" presses Refresh first (opens a login if none).
      AllocationsDialog *d = new AllocationsDialog(winParent()); onHost(d);
      d->Show();
      if (calcName == "refresh") d->refresh(true);
      for (int i = 0; i < 300 && (i == 0 || d->checking()); i++) {
        wxMilliSleep(100);
        wxYield();
      }
      for (const string& r : d->rowTexts())
        fprintf(stderr, "ALLOC: %s\n", r.c_str());
      outcome = "ok " + std::to_string(d->rowTexts().size()) + " rows";
      d->Destroy();
    } else if (command == "siexport") {
      // "siexport <out.xyz> <csv|latex|none> <url>,<url>...": File > Export >
      // Supporting Information without its dialogs.
      std::istringstream args(calcName);
      string out, table, urls;
      string flag;
      args >> out >> table >> urls >> flag;
      urls = hookText(urls);
      vector<EcceURL> sel;
      for (size_t at = 0; at < urls.size(); ) {
        size_t end = urls.find(',', at);
        if (end == string::npos) end = urls.size();
        sel.push_back(EcceURL(urls.substr(at, end - at)));
        at = end + 1;
      }
      string why;
      outcome = siExport(sel, out, table == "none" ? string() : table, why,
                       flag == "include-excluded")
                ? string("ok") : "failed: " + why;
    } else if (command == "checks" || command == "rank") {
      // "checks <out.csv> <url>,<url>...": the Checks table dialog's rows
      // (folders expanded to their calculations) written as CSV (#615).
      std::istringstream args(calcName);
      string out, urls, ref, rejected;
      args >> out >> urls >> ref >> rejected;
      urls = hookText(urls);
      vector<EcceURL> roots;
      for (size_t at = 0; at < urls.size(); ) {
        size_t end = urls.find(',', at);
        if (end == string::npos) end = urls.size();
        roots.push_back(EcceURL(urls.substr(at, end - at)));
        at = end + 1;
      }
      const auto t0 = std::chrono::steady_clock::now();
      ChecksDialog dlg(this, calculationsUnder(roots), command == "rank");
      string why;
      if (dlg.ok(why) && !ref.empty() && command == "rank") dlg.setReference(ref, why);
      if (dlg.ok(why) && !rejected.empty()) {
        const bool accepted = dlg.setReference(rejected, why);
        outcome = accepted ? "accepted" : "rejected";
      }
      const string referenceResult = outcome;
      if (dlg.ok(why)) { std::ofstream(out) << dlg.csv(); outcome = "ok"; }
      else outcome = "failed: " + why;
      char secs[40];
      snprintf(secs, sizeof secs, " (%.1f s)", std::chrono::duration<double>(
                   std::chrono::steady_clock::now() - t0).count());
      outcome += secs;
      if (command == "rank") {
        outcome += " | " + referenceResult + " | reference=" + dlg.selectedReference();
        for (const string& name : dlg.referenceChoices()) outcome += " | choice=" + name;
      }
    } else if (command == "dockcompare") {
      // "dockcompare <out.csv> <url> [window] [clicks] [newwindow] [measured]":
      // the Compare Docking window's own table as CSV, the lines around it as
      // <out.csv>.text, and the Measured plot as .plot (the column, then one
      // line per point), .stats and .plottable (#1373). `clicks` is a comma
      // list of column numbers, each driven through the same call a click on
      // that heading makes, so clicking one heading twice reverses it here
      // too; `measured` is the column plotted, to the end of the line.
      std::istringstream args(calcName);
      string out, url, clicks;
      double window = 1.0, again = 0;
      args >> out >> url;
      if (!(args >> window) || window <= 0) window = 1.0;
      args >> clicks >> again;
      //  The rest of the line is the measured column to plot, which is a
      //  user's own heading and may hold spaces.
      string measured;
      std::getline(args, measured);
      while (!measured.empty() && (measured[0] == ' ' || measured[0] == '\t'))
        measured.erase(0, 1);
      if (measured == "-") measured.clear();
      DockCompareWindow *d = new DockCompareWindow(this, hookURL(url), window);
      string why;
      if (!d->ok(why)) outcome = "failed: " + why;
      else {
        for (size_t at = 0; at < clicks.size(); ) {
          size_t end = clicks.find(',', at);
          if (end == string::npos) end = clicks.size();
          const string one = clicks.substr(at, end - at);
          if (!one.empty() && one != "-") d->sortBy(atoi(one.c_str()));
          at = end + 1;
        }
        if (again > 0 && !d->setWindow(again, why)) outcome = "failed: " + why;
        if (outcome.empty() && !measured.empty() && !d->plotMeasured(measured))
          outcome = "failed: " + measured + " cannot be plotted";
        if (outcome.empty()) {
          std::ofstream(out) << d->csv();
          std::ofstream(out + ".text") << d->headline();
          //  The plot as plotted: one line per point, then what it says of
          //  itself.
          std::ofstream plotted(out + ".plot");
          plotted << d->plotted() << "\n";
          for (const auto& point : d->points())
            plotted << point.first << "," << point.second.first << ","
                    << point.second.second << "\n";
          std::ofstream(out + ".stats") << d->statistics() << "\n";
          std::ofstream columns(out + ".plottable");
          for (const string& m : d->plottable()) columns << m << "\n";
          d->Show();
          for (int i = 0; i < 5; ++i) wxYield();
          outcome = "ok";
        }
      }
      d->Destroy();
    } else if (command == "qsartable" || command == "qsarpca" || command == "qsarpls") {
      // "qsartable <out.csv> <url>,<url>... [groups] [png]", "qsarpca <outdir>
      // <url>,... [scaling] [components] [png]", "qsarpls <outdir> <url>,... <y>
      // [scaling] [components] [test%] [permutations] [png]": the QSAR window's
      // table, PCA or PLS on the calculations; files go to <out> (#996).
      std::istringstream args(calcName);
      string out, urls, groups = "counts,topology,models,charges,vsa,qm", scaling = "uv", png, y;
      int comps = 0, testPct = 0, perms = 0;
      args >> out >> urls;
      if (command == "qsartable") { string g; if (args >> g && g != "-") groups = g; }
      if (command == "qsarpls") args >> y;
      if (command != "qsartable") args >> scaling >> comps;
      if (command == "qsarpls") args >> testPct >> perms;
      args >> png;
      urls = hookText(urls);
      int width = 1000, height = 650;
      if (!png.empty()) args >> width >> height;
      vector<EcceURL> roots;
      for (size_t at = 0; at < urls.size(); ) {
        size_t end = urls.find(',', at);
        if (end == string::npos) end = urls.size();
        roots.push_back(EcceURL(urls.substr(at, end - at)));
        at = end + 1;
      }
      QsarWindow *d = new QsarWindow(this, calculationsUnder(roots), groups, nullptr, nullptr);
      string why;
      bool ran = d->ok(why);
      if (ran && command == "qsarpca") ran = d->runPca(scaling, comps, why);
      if (ran && command == "qsarpls") ran = d->runPls(y, scaling, comps, testPct, perms, why);
      if (!ran) outcome = "failed: " + why;
      else if (command == "qsartable") {
        std::ofstream(out) << d->csv();
        std::ofstream(out + ".key") << d->keyText();
        std::unique_ptr<wxDialog> key(d->createKey());
        wxCommandEvent copy(wxEVT_BUTTON, wxID_COPY);
        key->FindWindow(wxID_COPY)->GetEventHandler()->ProcessEvent(copy);
        if (wxTheClipboard->Open()) {
          wxTextDataObject copied;
          if (wxTheClipboard->GetData(copied))
            std::ofstream(out + ".copied") << copied.GetText().ToStdString(wxConvUTF8);
          wxTheClipboard->Close();
        }
        std::ofstream tips(out + ".tips");
        for (const char *name : {"a_nH", "SlogP_VSA3", "qm_HOMO", "IC50 (nM)"})
          tips << name << ": " << d->headerTooltip(name) << "\n";
        outcome = "ok";
      }
      else if (!d->saveResults(out, why)) outcome = "failed: " + why;
      else outcome = "ok";
      if (ran && outcome == "ok") {
        d->showTab(command == "qsartable" ? 0 : command == "qsarpca" ? 1 : 2);
        if (!png.empty()) d->SetSize(wxSize(width, height));
        d->Show();
        for (int i = 0; i < 5; ++i) wxYield();
        if (command != "qsartable" && !d->verifyPresentation(out, why)) outcome = "failed: " + why;
        if (!png.empty() && command == "qsartable") {
          ecceClientShot(d, wxString::FromUTF8(png.c_str()));
        } else if (!png.empty()) {
          for (int page = 0; page < 3; ++page) {
            d->selectPresentationPage(page);
            for (int i = 0; i < 5; ++i) wxYield();
            ecceClientShot(d, wxString::FromUTF8((page == 0 ? png : png + ".page" +
                                                  std::to_string(page) + ".png").c_str()));
          }
        }
        outcome += " | " + d->status();
      }
      d->Destroy();
    } else if (command == "compareforcesdialog") {
      std::istringstream args(calcName);
      string a, b, png;
      args >> a >> b >> png;
      CompareForcesDialog *d = new CompareForcesDialog(winParent(), a, b); onHost(d);
      d->Show();
      for (int i = 0; i < 5; ++i) wxYield();
      if (!png.empty()) ecceClientShot(d, wxString::FromUTF8(png.c_str()));
      outcome = "ok";
      std::istringstream lines(d->resultText() + "\nCopy:\n" + d->copyText());
      for (string line; std::getline(lines, line); ) outcome += " | " + line;
      d->Destroy();
    } else if (command == "gibbstreatment") {
      // "gibbstreatment [name]": the treatment of low frequencies all windows
      // use for Gibbs energies, after setting it when a name is given.
      std::istringstream args(calcName);
      string name;
      if (line != command) args >> name;   // calcName is "calc" without one
      if (!name.empty() && thermoTreatmentIndex(name) < 0) {
        outcome = "error: no treatment " + name + "; one of";
        for (const ThermoTreatmentInfo& t : thermoTreatments()) outcome += string(" ") + t.cli;
      } else {
        if (!name.empty()) GibbsTreatmentPref::set(name);
        outcome = "ok " + GibbsTreatmentPref::get();
      }
    } else if (command == "compareenergies" || command == "comparedialog") {
      // "compareenergies <sideA> <sideB>": the table and notes the dialog
      // shows; a side is "[-][N*]url,[-][N*]url".  "comparedialog <sideA>
      // <sideB> [png]": the dialog itself, its text areas, and a capture.
      std::istringstream args(calcName);
      string ua, ub, png, kelvin, shared;
      int electrons = 0, units = 1;
      args >> ua >> ub >> png >> kelvin >> shared >> electrons >> units;
      ua = hookText(ua);
      ub = hookText(ub);
      if (units < 1) units = 1;
      if (command == "compareenergies") {
        // The optional third word is an ecce-thermo treatment for the G row
        // ("stored" = the code's own), the fourth the T / K field (#1044).
        const vector<EnergyTerm> ta = gatherSide(ua), tb = gatherSide(ub);
        SumResult c = sumEnergies(ta, tb);
        const string problem = applyThermoTreatments(c, ta, tb, png == "stored" ? string() : png,
                                                     kelvin.empty() ? 0 : atof(kelvin.c_str()));
        outcome = "ok";
        if (!problem.empty()) outcome += " | Problem: " + problem;
        std::istringstream lines(sumText(c, false));
        for (string l; std::getline(lines, l); ) outcome += " | " + l;
      } else {
        // Sides as in compareenergies; the lists are those of the project
        // of the first calculation.
        CompareEnergiesDialog *d = new CompareEnergiesDialog(winParent(),
            calculationsIn(EcceURL(parseSide(ua)[0].first).getParent().toString()),
            parseSide(ua), parseSide(ub)); onHost(d);
        d->Show();
        if (!kelvin.empty() && kelvin != "-") d->setTemperature(kelvin);
        if (electrons > 0 || units > 1) d->setCell(electrons, units);
        // As a choice in another window: this one has to follow.
        if (!shared.empty() && shared != "-") GibbsTreatmentPref::set(shared);
        for (int i = 0; i < 5; i++) wxYield();
        if (!png.empty() && png != "-") ecceClientShot(d, wxString::FromUTF8(png.c_str()));
        outcome = "ok";
        std::istringstream r(d->resultText() + "Notes:\n" + d->notesText() +
                             "Copy:\n" + d->copyText());
        for (string l; std::getline(r, l); ) outcome += " | " + l;
        d->Destroy();
      }
    } else if (command == "reactionoverview") {
      // "reactionoverview <file> <treatment> [png [csv [T [shot [kcal|hartree]]]]]": the dialog for the
      // reactions in <file>; a first line "# base <url>" gives the folder that
      // bare calculation names in the file are taken from; prints the numbers per reaction, the energy
      // profiles and their label layout, the text of reaction 1, and writes
      // the PNG and CSV exports.
      std::istringstream args(calcName);
      string file, treatment, png, csvOut, kelvin, shot, unit;
      args >> file >> treatment >> png >> csvOut >> kelvin >> shot >> unit;
      std::ifstream in(file.c_str());
      std::stringstream text;
      text << in.rdbuf();
      string body = text.str(), base;
      if (body.compare(0, 7, "# base ") == 0) {
        const size_t nl = body.find('\n');
        base = body.substr(7, nl == string::npos ? string::npos : nl - 7);
        while (!base.empty() && isspace((unsigned char)base.back())) base.pop_back();
      }
      ReactionOverviewDialog *d = new ReactionOverviewDialog(winParent(), body, base); onHost(d);
      d->Show();
      d->setTreatment(treatment);
      if (!kelvin.empty()) d->setTemperature(kelvin);
      const EnergyUnitChoice::Unit shown = EnergyUnitChoice::fromWord(unit);
      d->showUnit(shown);
      for (int i = 0; i < 5; i++) wxYield();
      outcome = "ok";
      std::istringstream r(d->tableText() + d->profileText() + d->layoutText() + "Click 1:\n" +
                           d->clickText(1) + "Rates:\n" + d->rateText());
      for (string l; std::getline(r, l); ) outcome += " | " + l;
      if (!png.empty() && png != "-") outcome += d->savePng(png) ? " | png saved" : " | png failed";
      if (!csvOut.empty() && csvOut != "-") outcome += d->saveCsv(csvOut, shown) ? " | csv saved" : " | csv failed";
      outcome += " | layout: " + d->layoutReport(shot);
      {
        std::istringstream hs(d->detailHtml());
        for (string l; std::getline(hs, l); ) outcome += " | html " + l;
      }
      {
        std::istringstream ts(d->shownTable());
        for (string l; std::getline(ts, l); ) outcome += " | shown " + l;
        std::istringstream cs(d->detailsText());
        for (string l; std::getline(cs, l); ) outcome += " | copied " + l;
      }
      d->Destroy();
    } else if (command == "reactionoverviewui") {
      // "reactionoverviewui <folder url> <treatment> <png|-> [add=LINE] [remove=N]":
      // the dialog on an empty reaction list (so it fills itself from the
      // workflow), then the table edits as the picker would make them (LINE
      // is the stored form without spaces, "2*b->c"); prints the stored lines,
      // the TS choices, the numbers, and a picture of the dialog.
      std::istringstream args(calcName);
      string folder, treatment, png, flag;
      args >> folder >> treatment >> png;
      ReactionOverviewDialog *d = new ReactionOverviewDialog(winParent(), "", folder); onHost(d);
      d->Show();
      d->setTreatment(treatment);
      for (int i = 0; i < 5; i++) wxYield();
      outcome = "ok";
      auto dump = [&](const string& what, const string& text) {
        std::istringstream r(text);
        for (string l; std::getline(r, l); ) outcome += " | " + what + " " + l;
      };
      dump("lines0", d->reactionLines());
      dump("table0", d->tableText());
      while (args >> flag) {
        if (flag.compare(0, 4, "add=") == 0) d->addReactionLine(flag.substr(4));
        if (flag.compare(0, 7, "remove=") == 0) d->removeReaction(atoi(flag.c_str() + 7));
      }
      for (int i = 0; i < 5; i++) wxYield();
      dump("lines", d->reactionLines());
      dump("table", d->tableText());
      dump("ts", d->tsChoices());
      dump("balance", d->balanceText());
      dump("html", d->detailHtml());
      if (png != "-") outcome += ecceWindowShot(d, wxString::FromUTF8(png.c_str())) ? " | shot saved" : " | shot failed";
      outcome += " | detailpane " + d->detailReport(png);
      d->Destroy();
    } else if (command == "fragdiagram") {
      // "fragdiagram PNG|- COMPLEX FRAGMENT... [names=A;B] [window=OCC,VIRT]
      // [click=ID] [shot=PNG] [dump=FILE] [size=WxH] [page=N] [zoom=Z]": the Fragment orbitals Details
      // window on these calculation folders, its Diagram page's layout
      // (FragDiagramLayout::dump), the text a click on level ID shows, the
      // exported PNG and, with shot=, a picture of the window.  The report
      // goes to FILE (it is too long for one log line), else "|" for newlines.
      std::istringstream args(calcName);
      string png, complex, a, shot, dump;
      vector<string> frags, names;
      int occ = 0, virt = -1, click = -1, sizeW = 1500, sizeH = 900, page = 0;
      double zoom = 1;
      args >> png >> complex;
      while (args >> a) {
        if (a.compare(0, 6, "names=") == 0) {
          std::istringstream n(a.substr(6));
          for (string x; std::getline(n, x, ';'); ) names.push_back(x);
        } else if (a.compare(0, 7, "window=") == 0) {
          sscanf(a.c_str() + 7, "%d,%d", &occ, &virt);
        } else if (a.compare(0, 6, "click=") == 0) {
          click = atoi(a.c_str() + 6);
        } else if (a.compare(0, 5, "shot=") == 0) {
          shot = a.substr(5);
        } else if (a.compare(0, 5, "dump=") == 0) {
          dump = a.substr(5);
        } else if (a.compare(0, 5, "size=") == 0) {
          sscanf(a.c_str() + 5, "%dx%d", &sizeW, &sizeH);
        } else if (a.compare(0, 5, "page=") == 0) {
          page = atoi(a.c_str() + 5);
        } else if (a.compare(0, 5, "zoom=") == 0) {
          zoom = atof(a.c_str() + 5);
        } else frags.push_back(a);
      }
      while (names.size() < frags.size()) names.push_back("fragment-" + std::to_string(names.size() + 1));
      string heading;
      for (size_t k = 0; k < names.size(); k++) heading += (k ? " | " : "") + names[k];
      FragOrbDetailsDialog *d = new FragOrbDetailsDialog(winParent(), complex, frags, names, heading); onHost(d);
      d->SetSize(sizeW, sizeH);
      d->Show();
      for (int i = 0; i < 10; i++) wxYield();
      const string r = d->diagramReport(occ, virt, click, png == "-" ? "" : png) + "fit " + d->fitReport() + "\n";
      outcome = "";
      if (!dump.empty()) {
        std::ofstream f(dump.c_str());
        f << r;
        outcome = r.compare(0, 2, "ok") == 0 ? "ok" : r.substr(0, r.find('\n'));
        outcome += f ? " | dump saved" : " | dump failed";
      } else {
        std::istringstream in(r);
        for (string l; std::getline(in, l); ) outcome += (outcome.empty() ? "" : " | ") + l;
      }
      d->showPage(page, zoom);
      for (int i = 0; i < 6; i++) wxYield();
      if (!shot.empty()) outcome += ecceWindowShot(d, shot) ? " | shot saved" : " | shot failed";
      d->Destroy();
    } else if (command == "reactionprofile") {
      // "reactionprofile dE_ts dG_ts dE_p dG_p [png]": an energy profile from
      // these numbers alone, for checking the label layout of awkward cases.
      std::istringstream args(calcName);
      EnergyProfileData pd;
      string png;
      args >> pd.E[1] >> pd.G[1] >> pd.E[2] >> pd.G[2] >> png;
      pd.title = "reactant -> [ts] -> product";
      pd.names[0] = "reactant"; pd.names[1] = "ts"; pd.names[2] = "product";
      pd.rateLines.push_back("k (TST) = " + rateNum(7.971e7) + " M\xE2\x81\xBB\xC2\xB9 s\xE2\x81\xBB\xC2\xB9");
      pd.rateLines.push_back("k (Eckart) = " + rateNum(9.054e7) + " M\xE2\x81\xBB\xC2\xB9 s\xE2\x81\xBB\xC2\xB9");
      const EnergyProfileLayout l = exportLayout(pd);
      outcome = l.placed ? "ok" : "ok | unplaced";
      std::istringstream r(l.dump());
      for (string line; std::getline(r, line); ) outcome += " | layout 1 " + line;
      if (!png.empty())
        outcome += saveEnergyProfilesPng(vector<EnergyProfileData>(1, pd), png) ? " | png saved"
                                                                                : " | png failed";
    } else if (command == "table") {
      // "table [PROJECT-URL]": select the project (when given) and report
      // its table's Progress cells, one "name=text" each.
      if (!calcName.empty()) {
        WxResourceTreeItemData *node = findNode(hookURL(calcName), true, true);
        if (node) p_treeCtrl->SelectItem(node->GetId());
      }
      for (int i = 0; i < 5; i++) wxYield();
      ProjectContextPanel *table = dynamic_cast<ProjectContextPanel*>(p_contextPanel);
      if (!table) {
        outcome = "no table";
      } else {
        outcome = "panel=" + std::to_string((unsigned long)(uintptr_t)table) +
                  " paints=" + std::to_string(table->progressPaints());
        for (const string& c : table->progressCells()) outcome += " | " + c;
      }
    } else if (command == "tablecolumns" || command == "tableenergies") {
      ProjectContextPanel *table = dynamic_cast<ProjectContextPanel*>(p_contextPanel);
      outcome = table ? "ok" : "no table";
      if (table) {
        const vector<string> v = command == "tablecolumns"
            ? table->columnHeadings() : table->energyCells(
                calcName == "asc" ? 1 : calcName == "desc" ? -1 : 0);
        for (const string& c : v) outcome += " | " + c;
      }
    } else if (command == "menulabels") {
      // "menulabels <url>": the labels of that item's context menu, "/"
      // between a submenu and its items, " | " between entries.
      WxResourceTreeItemData *node = p_treeCtrl->findNode(hookURL(calcName), true, true);
      if (!node) outcome = "no node";
      else {
        // select= and menu= are milliseconds: the selection's desk and the
        // menu as a right-click builds it, a server root's items first (#1273).
        wxStopWatch clock;
        p_treeCtrl->SelectItem(node->GetId());
        const long selectMs = clock.Time();
        for (int i = 0; i < 20; ++i) { wxYield(); wxMilliSleep(25); }
        wxMenu menu;
        clock.Start();
        // As a right-click on the tree: otherwise a row still selected in
        // the project table stands in for the folder (#1397).
        menuSource(p_treeCtrl);
        if (rememberedServer(node->serverRef())) {
          serverRootMenu(menu, node->serverRef());
          menu.AppendSeparator();
        }
        getContextMenu(menu);
        p_popupOnTree = false;
        const long menuMs = clock.Time();
        std::function<void(wxMenu*, const string&)> dump =
            [&](wxMenu *m, const string& prefix) {
          for (wxMenuItem *it : m->GetMenuItems()) {
            if (it->IsSeparator()) continue;
            string label = string(it->GetItemLabelText().ToUTF8());
            outcome += " | " + prefix + label + (it->IsEnabled() ? "" : " (disabled)");
            if (it->GetSubMenu()) dump(it->GetSubMenu(), prefix + label + "/");
          }
        };
        outcome = "menu select=" + std::to_string(selectMs) +
                  " menu=" + std::to_string(menuMs);
        dump(&menu, "");
      }
    } else if (command == "exportmenu") {
      // "exportmenu <out.xyz> <csv|latex|none>": choose File > Export >
      // Supporting Information on the current selection through the real
      // menu bar; reports "dialog: ok N" or "message: <why>".
      std::istringstream args(calcName);
      string table;
      args >> p_exportOut >> table;
      p_exportTable = table == "none" ? string() : table;
      for (int i = 0; i < 20; ++i) { wxYield(); wxMilliSleep(25); }
      wxMenuBar *mb = ownMenuBar();
      string trace = "no handler ran";
      if (!mb || !mb->FindItem(ID_SI_EXPORT)) {
        outcome = "no menu item";
      } else {
        p_exportTrace = &trace;
        wxCommandEvent ev(wxEVT_MENU, ID_SI_EXPORT);
        ev.SetEventObject(mb->FindItem(ID_SI_EXPORT)->GetMenu());
        ProcessEvent(ev);
        p_exportTrace = nullptr;
        outcome = trace;
      }
    } else if (command == "tablestates") {
      // The shown table's State cells, "name=state" ("running?": #284).
      ProjectContextPanel *table = dynamic_cast<ProjectContextPanel*>(p_contextPanel);
      outcome = table ? "states" : "no table";
      if (table)
        for (const string& c : table->stateCells()) outcome += " | " + c;
    } else if (command == "snap") {
      for (int i = 0; i < 3; i++) {
        Update();
        wxTheApp->Yield(true);
        wxMilliSleep(50);
      }
      outcome = ecceClientShot(this, wxString::FromUTF8(calcName.c_str()))
          ? "saved" : "not saved";
    } else if (command == "tail-close") {
      if (p_testTail) p_testTail->Close();
      outcome = "ok";
    } else if (command == "statenotice") {
      // "statenotice URL STATE": the notice the job store sends when a job
      // changes state.
      std::istringstream args(calcName);
      string url, state;
      args >> url >> state;
      EDSIFactory::notifyState(url, state);
      outcome = "sent";
    } else if (command == "counts") {
      // Broker notices received, tree/summary updates made for them, and
      // the batches they came in, since the last "counts".
      outcome = "notices=" + std::to_string(p_testNotices) +
                " applied=" + std::to_string(p_testApplied) +
                " batches=" + std::to_string(p_testBatches);
      p_testNotices = p_testApplied = p_testBatches = 0;
    } else if (command == "newprompt") {
      // "newprompt PARENT-URL CODE": File > New <code> Calculation with the
      // name prompt, as the menu does it (disabler included); the prompt is
      // answered OK after 1.5 s.
      std::istringstream args(calcName);
      string parentUrl, code;
      args >> parentUrl >> code;
      // CODE "project": File > New > Project.
      ResourceDescriptor &nrd = ResourceDescriptor::getResourceDescriptor();
      ResourceType *rt = code == "project"
          ? nrd.getResourceType("collection", "ecceProject", "")
          : nrd.getResourceType("virtual_document", "ecceCalculation", code);
      WxResourceTreeItemData *parentNode = findNode(hookURL(parentUrl),
                                                    true, true);
      if (!rt || !parentNode) {
        outcome = !rt ? "no resource type " + code : "no parent node";
      } else {
        wxTimer answer;
        answer.Bind(wxEVT_TIMER, [](wxTimerEvent&) {
          for (wxWindowList::compatibility_iterator n =
                 wxTopLevelWindows.GetFirst(); n; n = n->GetNext()) {
            wxDialog *d = dynamic_cast<wxDialog*>(n->GetData());
            if (d && d->IsModal()) d->EndModal(wxID_OK);
          }
        });
        answer.StartOnce(1500);
        bool ask = ownMenuBar()->IsChecked(wxID_ASKFORNAME);
        ownMenuBar()->Check(wxID_ASKFORNAME, true);
        startDisabler();
        createResource(rt, parentNode, false);
        stopDisabler();
        ownMenuBar()->Check(wxID_ASKFORNAME, ask);
        outcome = "ok";
      }
    } else if (command == "busyprompt") {
      // A text prompt shown under a menu action's busy cursor and window
      // disabler, answered after 1.5 s: ewxModalGuard must take the busy
      // cursor off while it is up and put it back afterwards.
      // "busyprompt SECONDS": answered once ten changes of its text have
      // each been painted, or after SECONDS. A busy machine can map the
      // window later than any fixed time, and only a repaint after a change
      // proves that it keeps painting.
      const long limit = atol(calcName.c_str()) * 1000;
      wxStopWatch since;
      long first = -1, latest = -1;
      int edits = 0;
      bool painted = false;
      wxTimer answer, paint;
      answer.Bind(wxEVT_TIMER, [](wxTimerEvent&) {
        for (wxWindowList::compatibility_iterator n =
               wxTopLevelWindows.GetFirst(); n; n = n->GetNext()) {
          wxDialog *d = dynamic_cast<wxDialog*>(n->GetData());
          if (d && d->IsModal()) {
            cerr << "ECCE_TEST_ORGANIZER: busyprompt: up busy="
                 << (int)wxIsBusy() << " parentEnabled="
                 << (d->GetParent() ? (int)d->GetParent()->IsEnabled() : -1)
                 << endl;
            d->EndModal(wxID_OK);
          }
        }
      });
      answer.StartOnce(limit > 0 ? limit : 1500);
      startDisabler();
      ewxTextEntryDialog prompt(this, "Name:", "Busy Prompt", "x",
                                wxOK | wxCANCEL);
      if (limit > 0) {
        paint.Bind(wxEVT_TIMER, [&](wxTimerEvent&) {
          if (!prompt.IsModal()) return;
          const long frame = ewxModalGuard::frameCounter(&prompt);
          if (frame < 0) return;
          if (first < 0) first = since.Time();
          if (edits > 0 && frame <= latest) return;
          latest = frame;
          if (edits == 10) {
            painted = true;
            paint.Stop();
            answer.StartOnce(1);
          } else {
            prompt.SetValue(prompt.GetValue() + "x");
            edits++;
          }
        });
        paint.Start(100);
      }
      const int rc = prompt.ShowModal();
      paint.Stop();
      outcome = string(rc == wxID_OK ? "ok" : "cancelled") +
                " busyAfter=" + (wxIsBusy() ? "1" : "0");
      if (limit > 0)
        outcome += " firstFrameMs=" + std::to_string(first) +
                   " edits=" + std::to_string(edits) +
                   " lastPaintedFrame=" + std::to_string(latest) +
                   " painted=" + (painted ? "1" : "0");
      stopDisabler();
    } else if (command == "click") {
      // "click URL": selects a row already in the tree as a click does,
      // with no tree loading first (unlike "summary").
      WxResourceTreeItemData *node = findNode(hookURL(calcName), false, false);
      if (!node) {
        outcome = "not in the tree";
      } else {
        p_treeCtrl->SelectItem(node->GetId());
        outcome = "ok";
      }
    } else if (command == "duplicate") {
      std::istringstream args(calcName);
      string url, how;
      args >> url >> how;
      WxResourceTreeItemData *node = findNode(hookURL(url), true, true);
      if (!node) {
        outcome = "not in the tree";
      } else {
        p_treeCtrl->SelectItem(node->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        std::vector<string> events;
        p_testTreeEvents = &events;
        wxCommandEvent ev;
        if (how.compare(0, 4, "ask:") == 0) {   // the menu item, its question answered
          ev.SetId(wxID_DUPLICATE);
          p_dlgAnswer = how.substr(4);
          OnDuplicateClick(ev);
          p_dlgAnswer.clear();
        }
        else if (how == "last") OnDuplicate2Click(ev);
        else OnDuplicateClick(ev);
        for (int i = 0; i < 5; i++) wxYield();
        p_testTreeEvents = 0;
        outcome = "ok";
        for (size_t i = 0; i < events.size(); i++) outcome += " " + events[i];
        outcome += " |";
        std::function<void(wxTreeItemId, int)> walk =
            [&](wxTreeItemId id, int depth) {
          wxTreeItemIdValue cookie;
          for (wxTreeItemId c = p_treeCtrl->GetFirstChild(id, cookie);
               c.IsOk(); c = p_treeCtrl->GetNextChild(id, cookie)) {
            bool sel = p_treeCtrl->GetSelection() == c;
            outcome += string(" ") + (sel ? "[" : "") + std::to_string(depth)
                       + ":" + string(p_treeCtrl->GetItemText(c).ToUTF8());
            walk(c, depth + 1);
          }
        };
        walk(p_treeCtrl->GetRootItem(), 0);
      }
    } else if (command == "launchselected" || command == "launchselectedshot") {
      // "launchselected URL...": Launch Selected without its dialogs, one
      // "name: result" a line (joined by |); "launchselectedshot PNG URL...":
      // only the summary dialog, saved to PNG.
      std::istringstream args(calcName);
      string png, u;
      if (command == "launchselectedshot") args >> png;
      // "on=MACHINE" and "profile=NAME" before the URLs launch on that machine.
      LaunchBatch::Target target;
      vector<EcceURL> urls;
      while (args >> u) {
        if (u.compare(0, 3, "on=") == 0) target.machine = u.substr(3);
        else if (u.compare(0, 8, "profile=") == 0) target.profile = u.substr(8);
        else urls.push_back(hookURL(u));
      }
      launchSelected(urls, false, &outcome, png, target);
    } else if (command == "launchselectedasync") {
      // "launchselectedasync URL...": starts the batch and answers at once;
      // "launchselectedstatus" tells how far it is.
      std::istringstream args(calcName);
      string u;
      vector<EcceURL> urls;
      while (args >> u) urls.push_back(hookURL(u));
      launchSelectedAsync(urls, &outcome);
    } else if (command == "launchselectedstatus") {
      outcome = launchBatchStatus();
    } else if (command == "reconnectselectedlist" || command == "reconnectselected"
               || command == "reconnectselectedshot") {
      // "reconnectselectedlist URL...": what the dialog would list, one
      // "name|machine|state|ok or reason" a line (joined by ;);
      // "reconnectselected URL...": the batch without its dialogs;
      // "reconnectselectedshot PNG URL...": only the dialog, saved to PNG.
      std::istringstream args(calcName);
      string png, u;
      if (command == "reconnectselectedshot") args >> png;
      // "jobid=N" among the URLs answers the job-id question of a Ready one.
      vector<EcceURL> urls;
      string readyId;
      while (args >> u) {
        if (u.compare(0, 6, "jobid=") == 0) readyId = u.substr(6);
        else urls.push_back(hookURL(u));
      }
      reconnectSelected(urls, false, &outcome, png, command == "reconnectselectedlist",
                        0, readyId);
      if (!here) return;
    } else if (command == "anothercodegmx") {
      // "anothercodegmx MDP GRO TOP SUFFIX|- FOLDER|- SOURCE...": In Another
      // Code with GROMACS as the code, the files the dialogs would ask for
      // given.  The answer is the report, newlines as " | ".
      std::istringstream args(calcName);
      string mdp, gro, top, suffix, folder, s;
      args >> mdp >> gro >> top >> suffix >> folder;
      vector<string> sources;
      while (args >> s) sources.push_back(hookText(s));  // %20, #1596
      outcome = gromacsFromSources(mdp, gro, top, suffix == "-" ? "" : suffix,
                                   folder == "-" ? EcceURL() : hookURL(folder),
                                   sources);
      for (size_t p; (p = outcome.find('\n')) != string::npos;)
        outcome.replace(p, 1, " | ");
    } else if (command == "anothercode" || command == "anothercodefinish") {
      // "anothercode TYPE SUFFIX FOLDER|- SOURCE...": In Another Code's first
      // step without the dialog or the editor (the test stands in for the
      // editor by writing the setup); "anothercodefinish" makes the others.
      // The answer is the report, newlines as " | ".
      if (command == "anothercodefinish") {
        finishAnotherCode(&outcome);
      } else {
        std::istringstream args(calcName);
        string type, suffix, folder, s;
        args >> type >> suffix >> folder;
        vector<string> sources;
        while (args >> s) sources.push_back(hookText(s));  // %20, #1596
        startAnotherCode(type, suffix == "-" ? "" : suffix,
                         folder == "-" ? EcceURL() : hookURL(folder), sources,
                         false, &outcome);
      }
      for (size_t p; (p = outcome.find('\n')) != string::npos;)
        outcome.replace(p, 1, " | ");
    } else if (command == "fukui") {
      // "fukui URL": Create Fukui Calculations; newlines as " | ".
      createFukui(hookURL(calcName), &outcome);
      for (size_t p; (p = outcome.find('\n')) != string::npos;)
        outcome.replace(p, 1, " | ");
    } else if (command == "refineensemble") {
      // "refineensemble SOURCE TEMPLATE|-": Refine Ensemble; newlines as " | ".
      std::istringstream args(calcName);
      string src, tpl;
      args >> src >> tpl;
      refineEnsemble(EcceURL(src), tpl == "-" ? EcceURL() : EcceURL(tpl), &outcome);
      for (size_t p; (p = outcome.find('\n')) != string::npos;)
        outcome.replace(p, 1, " | ");
    } else if (command == "newseries") {
      // "newseries TEMPLATE_URL SOURCE...": New Series without dialogs; the
      // answer is the report, newlines as " | ".
      std::istringstream args(calcName);
      string t, s;
      args >> t;
      vector<string> sources;
      while (args >> s) sources.push_back(hookText(s));  // %20, #1596
      newSeries(hookURL(t), sources, &outcome);
      for (size_t p; (p = outcome.find('\n')) != string::npos;)
        outcome.replace(p, 1, " | ");
    } else if (command == "umbrellawindows" || command == "umbrellarunall") {
      // "umbrellawindows PULL_URL SPACING FROM|- TO|- EQ_STEPS PROD_STEPS":
      // the window calculations of #762; the names made, " | " between.
      // "umbrellarunall ...": the same windows as one calculation (#1506),
      // whose address ("-": nothing left to run) and a sentence are the answer.
      const bool together = command == "umbrellarunall";
      Resource *made = 0;
      std::istringstream args(calcName);
      string u, from, to;
      double spacing = 0.2;
      int eq = 0, prod = 0;
      args >> u >> spacing >> from >> to >> eq >> prod;
      if (from == "-") from.clear();
      if (to == "-") to.clear();
      MdTask *pull = dynamic_cast<MdTask*>(EDSIFactory::getResource(hookURL(u)));
      string why, said;
      vector<UmbrellaWindows::Window> windows;
      vector<string> names;
      // mkdtemp: a fresh private directory, not a name another user can predict
      string dir = TempStorage::systemTempDir() + "/ecce-umbrella-XXXXXX";
      if (!mkdtemp(&dir[0])) dir.clear();
      if (dir.empty()) outcome = "failed: no temporary directory";
      else if (!pull) outcome = "failed: not a task";
      else if (!UmbrellaWindows::find(pull, spacing, from, to, dir, &windows, 0, &why) ||
               !(together ? UmbrellaWindows::createAll(pull, windows, eq, prod, &made, &why, &said)
                          : UmbrellaWindows::create(pull, windows, eq, prod, &names, &why)))
        outcome = "failed: " + why;
      else if (together)
        outcome = "ok " + std::to_string(windows.size()) + " | " +
                  (made ? made->getURL().toString() : string("-")) + " | " + said;
      else {
        outcome = "ok " + std::to_string(windows.size());
        for (const string& n : names) outcome += " | " + n;
      }
      std::error_code ec;
      if (!dir.empty()) ecce::fs::remove_all(dir, ec);
      if (pull) updateUrl(pull->getURL().getParent());
    } else if (command == "batchsmilesdialog" || command == "batchsmiles") {
      // "batchsmilesdialog FOLDER TABLE [png]": the dialog with the table
      // loaded, its guessed columns and preview, and a capture.
      // "batchsmiles FOLDER TABLE [template=URL] [launch]": its Create (and
      // the Launch Batch of the result) without dialogs; the report, " | ".
      std::istringstream args(calcName);
      string f, file, w, png, templ;
      bool launch = false, replace = false;
      args >> f >> file;
      while (args >> w) {
        if (w.compare(0, 9, "template=") == 0) templ = w.substr(9);
        else if (w == "launch") launch = true;
        else if (w == "replace") replace = true;
        else png = w;
      }
      Resource *folder = EDSIFactory::getResource(hookURL(f));
      BatchSmilesDialog *d = new BatchSmilesDialog(winParent(), folder ? folder->getName() : "?",
                                                   folderCalculations(folder)); onHost(d);
      string why;
      if (!d->loadFile(file, why)) outcome = "failed: " + why;
      else if (command == "batchsmilesdialog") {
        d->SetSize(wxSize(760, 620));
        d->Show();
        for (int i = 0; i < 5; ++i) wxYield();
        if (!png.empty()) ecceClientShot(d, wxString::FromUTF8(png.c_str()));
        outcome = "ok | " + d->describe();
      } else {
        string report;
        vector<EcceURL> made;
        batchSmiles(hookURL(f), templ, d->rows(), replace, false, report, made);
        outcome = report;
        if (launch && !made.empty()) {
          string l;
          launchSelected(made, false, &l);
          outcome += "\nlaunch: " + l;
        }
        for (size_t p; (p = outcome.find('\n')) != string::npos;)
          outcome.replace(p, 1, " | ");
      }
      d->Destroy();
    } else if (command == "sitescreen") {
      std::istringstream args(calcName);
      string t, mode, el;
      double mh = 1.6, ms = 1.0, md = 0;
      args >> t >> mode >> el >> mh >> ms >> md;
      screenSites(hookURL(t), false, mode == "vacancy", el, mh, ms, md, &outcome);
      for (size_t p; (p = outcome.find('\n')) != string::npos;)
        outcome.replace(p, 1, " | ");
    } else if (command == "sitescreendialog") {
      // "sitescreendialog <url> [png]": the dialog as the menu opens it, its
      // defaults, and a capture.
      std::istringstream args(calcName);
      string t, png;
      args >> t >> png;
      WxResourceTreeItemData *n = findNode(hookURL(t), true, true);
      SiteScreenDialog *d = new SiteScreenDialog(winParent(), wxString::FromUTF8(
          n ? n->getResource()->getName().c_str() : "host"), ""); onHost(d);
      d->Show();
      for (int i = 0; i < 5; ++i) wxYield();
      if (!png.empty()) ecceClientShot(d, wxString::FromUTF8(png.c_str()));
      char b[200];
      snprintf(b, sizeof b, "ok | vacancy=%d element=%s minhost=%g minsep=%g maxdist=%g",
               d->vacancy(), d->element().c_str(), d->minHost(), d->minSep(), d->maxDist());
      outcome = b;
      d->Destroy();
    } else if (command == "sitescreenresults") {
      siteResults(hookURL(calcName), false, &outcome);
      for (size_t p; (p = outcome.find('\n')) != string::npos;)
        outcome.replace(p, 1, " | ");
    } else if (command == "reparseoutputs") {
      // "reparseoutputs URL...": Re-Parse Outputs without dialogs.
      std::istringstream args(calcName);
      string u;
      vector<EcceURL> urls;
      while (args >> u) urls.push_back(hookURL(u));
      reparseOutputs(urls, false, &outcome);
    } else if (command == "reconnectjob") {
      // "reconnectjob URL": the single Run Mgmt > Reconnect, without dialogs.
      WxResourceTreeItemData *node = findNode(hookURL(calcName), true, true);
      p_reconnectNote = "no such calculation";
      if (node) reconnectJob(node);
      if (!here) return;
      outcome = p_reconnectNote;
    } else if (command == "terminatejob" || command == "checkonmachine") {
      // "terminatejob URL", "checkonmachine URL": Run Mgmt > Terminate and
      // > Check Job on Machine, without a question; answers what they say.
      const EcceURL url(calcName);
      WxResourceTreeItemData *node = findNode(url, true, true);
      if (!node) outcome = "no such calculation";
      else if (command == "terminatejob") outcome = terminateCalc(node);
      else {
        checkJobOnMachine(node);
        if (!here) return;
        outcome = "";
        for (const string& line : p_machineCheck[progressKey(url)])
          outcome += (outcome.empty() ? "" : "; ") + line;
      }
      if (!here) return;
    } else if (command == "cleanrundir") {
      // "cleanrundir URL": Run Mgmt > Clean Run Directory for one
      // calculation; answers its message, or "done" when it has none.
      WxResourceTreeItemData *node = findNode(hookURL(calcName), true, true);
      outcome = node ? cleanRunDir(node) : string("no such calculation");
      if (!here) return;
      if (outcome.empty()) outcome = "done";
      std::replace(outcome.begin(), outcome.end(), '\n', ' ');
    } else if (command == "machinestatus") {
      // "machinestatus MACHINE": Machine Status in the Machine Browser;
      // answers the text it shows once the machine has answered.
      startApp("MachineBrowser", 0, "");
      outcome = machBrowserTestStatus(calcName);
      std::replace(outcome.begin(), outcome.end(), '\n', ' ');
    } else if (command == "launchselectionrows") {
      // "launchselectionrows URL...": selects those rows in the project table
      // with the focus on the tree, then reports what Launch Selected would
      // use, without launching.
      std::istringstream args(calcName);
      string u;
      vector<EcceURL> urls;
      while (args >> u) urls.push_back(hookURL(u));
      WxResourceTreeItemData *parent = urls.empty() ? 0 :
          findNode(urls[0].getParent(), true, true);
      if (parent) {
        p_treeCtrl->SelectItem(parent->GetId());
        for (int i = 0; i < 40; i++) { wxYield(); wxMilliSleep(50); }
      }
      if (p_contextPanel) p_contextPanel->selectResources(urls);
      p_focusOnTree = true;
      vector<EcceURL> used = launchSelection();
      outcome = "ok " + std::to_string(used.size());
      for (size_t i = 0; i < used.size(); i++) outcome += " " + used[i].toString();
    } else if (command == "projectcontextmenu") {
      // "projectcontextmenu URL...": selects those rows in the project table
      // as launchselectionrows does, then lists the item labels the table's
      // right-click menu offers (joined by |).
      std::istringstream args(calcName);
      string u;
      vector<EcceURL> urls;
      while (args >> u) urls.push_back(hookURL(u));
      WxResourceTreeItemData *parent = urls.empty() ? 0 :
          findNode(urls[0].getParent(), true, true);
      if (parent) {
        p_treeCtrl->SelectItem(parent->GetId());
        for (int i = 0; i < 40; i++) { wxYield(); wxMilliSleep(50); }
      }
      if (p_contextPanel) p_contextPanel->selectResources(urls);
      wxMenu menu;
      getContextMenu(menu);
      outcome = "ok";
      for (size_t i = 0; i < menu.GetMenuItemCount(); i++) {
        wxMenuItem *it = menu.FindItemByPosition(i);
        if (!it->IsSeparator())
          outcome += "|" + string(it->GetItemLabelText().ToUTF8());
      }
    } else if (command == "tablecontextclick") {
      // "tablecontextclick URL PATH": opens that row's menu as
      // tablecontextmenu does and chooses the item ("Run>Launch...");
      // a dialog it opens is answered with OK, a question with Yes.  The
      // last message follows after " | ".
      const size_t gap = calcName.find(' ');
      const EcceURL url(calcName.substr(0, gap));
      const string path = gap == string::npos ? "" : calcName.substr(gap + 1);
      WxResourceTreeItemData *parent = findNode(url.getParent(), true, true);
      if (parent) {
        p_treeCtrl->SelectItem(parent->GetId());
        for (int i = 0; i < 40; i++) { wxYield(); wxMilliSleep(50); }
      }
      if (p_contextPanel) p_contextPanel->selectResources(vector<EcceURL>(1, url));
      menuSource(dynamic_cast<wxWindow*>(p_contextPanel));
      wxMenu menu;
      getContextMenu(menu);
      p_popupOnTree = false;
      wxMenuItem *item = testMenuItem(menu, path);
      outcome = item ? "ok" : "no such item";
      if (item) {
        wxTimer answer;
        answer.Bind(wxEVT_TIMER, [](wxTimerEvent&) {
          ewxModalGuard::answerNative();
          for (wxWindowList::compatibility_iterator n =
                 wxTopLevelWindows.GetFirst(); n; n = n->GetNext()) {
            wxDialog *d = dynamic_cast<wxDialog*>(n->GetData());
            // Our own question boxes (Delete?) act only on Yes.
            if (d && d->IsModal())
              d->EndModal(d->FindWindow(wxID_YES) ? wxID_YES : wxID_OK);
          }
        });
        answer.Start(1000);
        p_lastMessage.clear();
        wxCommandEvent chosen(wxEVT_MENU, item->GetId());
        if (!menu.SafelyProcessEvent(chosen)) GetEventHandler()->ProcessEvent(chosen);
        for (int i = 0; i < 60; i++) { wxYield(); wxMilliSleep(50); }
        answer.Stop();
        string said = p_lastMessage;
        std::replace(said.begin(), said.end(), '\n', ' ');
        if (!said.empty()) outcome += " | " + said;
      }
    } else if (command == "tablecontextmenu") {
      // "tablecontextmenu URL...": selects the URLs' rows in the project
      // table, as a right click on a row does, and lists that menu as
      // treecontextmenu does.
      std::istringstream args(calcName);
      vector<EcceURL> urls;
      string u;
      while (args >> u) urls.push_back(hookURL(u));
      WxResourceTreeItemData *parent = urls.empty() ? 0 :
          findNode(urls[0].getParent(), true, true);
      if (parent) {
        p_treeCtrl->SelectItem(parent->GetId());
        for (int i = 0; i < 40; i++) { wxYield(); wxMilliSleep(50); }
      }
      if (p_contextPanel) p_contextPanel->selectResources(urls);
      // As a right click on the table reaches the frame, with the focus
      // last on the tree (the case that lost the Run submenu for one row).
      p_focusOnTree = true;
      menuSource(dynamic_cast<wxWindow*>(p_contextPanel));
      wxMenu menu;
      getContextMenu(menu);
      p_popupOnTree = false;
      outcome = "ok" + testContextMenuLabels(menu);
    } else if (command == "treecontextmenu") {
      // "treecontextmenu URL": selects URL in the tree and lists the items
      // its right-click menu offers (joined by |), ">" inside submenus,
      // "~" before a disabled path.
      WxResourceTreeItemData *node = findNode(hookURL(calcName), true, true);
      if (node) {
        p_treeCtrl->SelectItem(node->GetId());
        for (int i = 0; i < 40; i++) { wxYield(); wxMilliSleep(50); }
      }
      menuSource(p_treeCtrl);
      wxMenu menu;
      getContextMenu(menu);
      p_popupOnTree = false;
      outcome = "ok" + testContextMenuLabels(menu);
    } else if (command == "rmtask") {
      // "rmtask URL LABEL": selects URL and runs its Run Mgmt menu item
      // LABEL (e.g. Rerun) as the menu does; a prompt it shows is answered
      // Cancel after 1.5 s.
      std::istringstream args(calcName);
      string url, label;
      args >> url;
      std::getline(args >> std::ws, label);
      WxResourceTreeItemData *node = findNode(hookURL(url), true, true);
      wxMenuBar *bar = ownMenuBar();
      if (!node) {
        outcome = "not in the tree";
      } else {
        p_treeCtrl->SelectItem(node->GetId());
        for (int i = 0; i < 5; i++) wxYield();
        wxMenu *rm = bar->GetMenu(bar->FindMenu(_("Run Mgmt")));
        int id = rm ? rm->FindItem(label) : wxNOT_FOUND;
        if (id == wxNOT_FOUND) {
          outcome = "no Run Mgmt item " + label;
        } else {
          wxTimer answer;
          answer.Bind(wxEVT_TIMER, [](wxTimerEvent&) {
            for (wxWindowList::compatibility_iterator n =
                   wxTopLevelWindows.GetFirst(); n; n = n->GetNext()) {
              wxDialog *d = dynamic_cast<wxDialog*>(n->GetData());
              if (d && d->IsModal()) d->EndModal(wxID_CANCEL);
            }
          });
          answer.StartOnce(1500);
          wxCommandEvent ev(wxEVT_MENU, id);
          GetEventHandler()->ProcessEvent(ev);
          outcome = "ok";
        }
      }
    } else if (command == "anothercodelabels") {
      // The entries of the Continue in Another Code dialog's code choice.
      AnotherCodeDialog dlg(this, 1, anotherCodeList(), EcceURL(), 0,
                            CodeChoice::hiddenCount());
      outcome = "ok";
      for (const string& l : dlg.labels()) outcome += " code=" + l + ";";
    } else if (command == "orgwindow" || command == "orgwindowinfo") {
      // "orgwindow prefs|find|props URL" opens one of the Organizer's
      // modeless windows; "orgwindowinfo" reports, 1.5 s on, whether it is
      // transient for the main window, inside it and mapped (#1065).
      if (command == "orgwindowinfo") {
        outcome = p_orgWindowInfo.empty() ? "none" : p_orgWindowInfo;
      } else {
        std::istringstream args(calcName);
        string what, u;
        args >> what >> u;
        wxWindow *w = 0;
        if (what == "prefs") {
          if (p_prefs == (GlobalPrefs*)0) { p_prefs = new GlobalPrefs(winParent()); onHost(p_prefs); }
          p_prefs->Show(true);
          w = p_prefs;
        } else if (what == "find") {
          wxCommandEvent none;
          OnFindClick(none);
          w = p_find;
        } else if (what == "props") {
          WxResourceTreeItemData *n = findNode(hookURL(u), true, true);
          if (n) { viewProperties(n); w = p_secondary.empty() ? 0 : p_secondary.back().get(); }
        }
        if (!w) {
          outcome = "no window";
        } else {
          p_orgWindowInfo = "pending";
          wxWeakRef<wxWindow> ref(w);
          CallAfter([this, ref]() {
            auto *t = new wxTimer;
            t->Bind(wxEVT_TIMER, [this, ref, t](wxTimerEvent&) {
              p_orgWindowInfo = ref ? string(ToolTabs::describeSecondary(ref.get()).utf8_str())
                                    : "gone";
              t->Stop();
              CallAfter([t]() { delete t; });
            });
            t->StartOnce(1500);
          });
          outcome = "opened " + what;
        }
      }
    } else if (command == "prefs") {
      // "prefs open|colours jmol|colours ecce|advanced KEY on|childenv VAR|state|snap PATH": the
      // Preferences window, its Colours tab as a click chooses.
      std::istringstream args(calcName);
      string what, arg;
      args >> what >> arg;
      if (p_prefs == (GlobalPrefs*)0)
        p_prefs = new GlobalPrefs(winParent());
      onHost(p_prefs);
      p_prefs->Show(true);
      if (what == "seed") {
        // "prefs seed type ID|clear|state|profile PATH" (#953)
        string rest;
        std::getline(args, rest);
        outcome = p_prefs->seedTest(arg + rest);
      } else if (what == "codes") {
        // "prefs codes list|page [hiddenfirst]|tick NAME on|off|all|registered"
        string rest;
        std::getline(args, rest);
        if (arg == "snap") {
          p_prefs->showCodesPage(true);
          // GTK animates a tick change; shoot after it has finished.
          for (int i = 0; i < 20; i++) { wxMilliSleep(50); wxYield(); }
          string path;
          std::istringstream r(rest);
          r >> path;
          outcome = ecceClientShot(p_prefs, wxString::FromUTF8(path.c_str()))
              ? "saved" : "not saved";
        } else {
          outcome = p_prefs->codesTest(arg + rest);
        }
      } else if (what == "data") {
        // "prefs data show|snap P|file|remove NAME|form TYPE P|add TYPE NAME F.. P"
        for (int i = 0; i < 10; i++) wxYield();
        string rest;
        std::getline(args, rest);
        outcome = p_prefs->dataTest(arg + rest);
      } else if (what == "windows") {
        // "prefs windows show|preset NAME|row KEY tab|window [SNAP]|snap P"
        for (int i = 0; i < 10; i++) wxYield();
        string rest;
        std::getline(args, rest);
        outcome = p_prefs->windowsTest(arg + rest);
      } else {
      p_prefs->showColoursPage();
      for (int i = 0; i < 10; i++) wxYield();
      if (what == "colours") {
        outcome = p_prefs->chooseColourScheme(arg) ? "ok" : "unknown scheme";
      } else if (what == "advanced") {
        // "prefs advanced KEY on|off": a click on that Advanced check box.
        string state;
        args >> state;
        outcome = p_prefs->tickAdvanced(arg, state == "on") ? "ok" : "unknown switch";
      } else if (what == "childenv") {
        // "prefs childenv VAR": what a program started now would see.
        string cmd = "printf %s \"${" + arg + "-UNSET}\"";
        FILE *pipe = popen(cmd.c_str(), "r");
        char buf[512];
        outcome = arg + "=";
        while (pipe && fgets(buf, sizeof buf, pipe)) outcome += buf;
        if (pipe) pclose(pipe);
      } else if (what == "state") {
        outcome = "colours=" + p_prefs->colourSchemeShown();
      } else if (what == "snap") {
        outcome = ecceClientShot(p_prefs, wxString::FromUTF8(arg.c_str()))
            ? "saved" : "not saved";
      } else {
        outcome = "ok";
      }
      }
    } else if (command == "raised") {
      // Second starts that reached this window (#1069).
      outcome = std::to_string(MainFrame::raiseCount());
    } else if (command == "inprocess") {
      // Tool windows open in this process (#983, ECCE_ONE_PROCESS=1).
      outcome = "pid=" + MqttLink::processId() +
                " Builder=" + std::to_string(InProcessTools::count(BUILDER)) +
                " CalculationEditor=" +
                std::to_string(InProcessTools::count(CALCED)) +
                " MDEnergy=" + std::to_string(InProcessTools::count(MDENERGY)) +
                " BasisTool=" + std::to_string(InProcessTools::count(BASISTOOL)) +
                " MDPrepare=" + std::to_string(InProcessTools::count(MDPREPARE)) +
                " Launcher=" + std::to_string(InProcessTools::count(LAUNCHER)) +
                " PeriodicTable=" + std::to_string(InProcessTools::count(PERTAB)) +
                " MachineBrowser=" + std::to_string(InProcessTools::count(MACHBROWSER)) +
                " MachineRegister=" + std::to_string(InProcessTools::count(MACHREGISTER)) +
                " Viewer=" + std::to_string(InProcessTools::count(CALCVIEWER)) +
                (IsEnabled() ? "" : " organizer=disabled");
      // Top-level windows still alive: one left over keeps the main loop
      // (and the process) running after the Organizer's frame is gone.
      for (wxWindow *w : wxTopLevelWindows)
        if (w != this)
          outcome += string(" tlw=") + wxString(w->GetClassInfo()->GetClassName()).utf8_str().data() +
                     (w->IsShown() ? "" : "(hidden)") + (w->IsEnabled() ? "" : "(disabled)") +
                     "/" + string(w->GetLabel().utf8_str());
    } else if (wxDialog *dlg = command == "dialoginfo" ? openModalDialog() : 0) {
      // Any open modal dialog (the .xyz units prompt, a tool's question):
      // a script can see what a load or a close is waiting on (#1132).
      wxString buttons;
      std::function<void(wxWindow*)> collect = [&](wxWindow *w) {
        for (wxWindow *c : w->GetChildren()) {
          if (c->IsTopLevel() || !c->IsShown()) continue;
          if (wxButton *b = wxDynamicCast(c, wxButton))
            buttons += (buttons.empty() ? "" : "|") + b->GetLabelText();
          if (wxRadioBox *r = wxDynamicCast(c, wxRadioBox))
            for (unsigned int k = 0; k < r->GetCount(); k++)
              buttons += wxString(buttons.empty() ? "" : "|") +
                         ((int)k == r->GetSelection() ? "(x) " : "( ) ") +
                         r->GetString(k);
          collect(c);
        }
      };
      collect(dlg);
      outcome = "modal title=" + string(dlg->GetTitle().utf8_str()) +
                " buttons=" + string(buttons.utf8_str());
    } else if (command == "mainwindow" || command == "menu" ||
               command == "hostclose" || command == "tabs" || command == "tab" ||
               command == "tabsel" || command == "tabsave" ||
               command == "tabclose" || command == "tabfocus" || command == "tabclick" ||
               command == "towindow" || command == "totabs" ||
               command == "charhook" || command == "tabinfo" || command == "sbinfo" ||
               command == "dialog" || command == "dialoginfo" ||
               command == "popup" || command == "popupinfo" ||
               command == "float" || command == "floatinfo" ||
               command == "layout" || command == "tabmenu" ||
               command == "alwayswindow" || command == "setup" ||
               command == "launcher" || command == "windowmenu" ||
               command == "quitlabel" || command == "builderinfo" ||
               command == "livecount" || command == "paintlog" ||
               command == "greywatch" ||
               command == "tabtips" || command == "tablabels" || command == "nexttab" ||
               command == "prevtab" || command == "tabkey" || command == "tabsteps" ||
               command == "windowitems" || command == "walkmenus") {
      // Tools as tabs (#983): list, select, Open in Window, Move to Tabs,
      // the Windows and tabs setting, the tab's right-click menu.
      wxString result;
      ToolTabs::testCommand(command, wxString::FromUTF8(calcName.c_str()),
                            result);
      outcome = string(result.utf8_str());
    } else if (command == "gatewayquit") {
      // The session's ecce_quit as the gateway sends it, through the local
      // path to the Organizer and every in-process tool (#983).
      outcome = publishGatewayQuit() ? "sent" : "not sent";
    } else if (command == "closetools") {
      // After this command returns, so that a tool's own question can be
      // answered by a later "answer" line.
      CallAfter([]() {
        const char *done = InProcessTools::closeAll(true) ? "closed" : "refused";
        cerr << "ECCE_TEST_ORGANIZER: closetools: " << done << endl;
      });
      outcome = "queued";
    } else if (command == "toolshot") {
      outcome = p_toolStartup->shot(calcName) ? "saved" : "no window";
    } else if (command == "toolstate") {
      outcome = p_toolStartup->report();
      // A start feedback or greyed panel left behind: which loop runs this
      // command, and whether a progress dialog or the import is still alive.
      wxEventLoopBase *active = wxEventLoopBase::GetActive();
      outcome += string(" loop=") +
                 (!active ? "none"
                  : active == wxTheApp->GetMainLoop() ? "main" : "NESTED") +
                 " yielding=" + (active && active->IsYielding() ? "1" : "0") +
                 " gtklevel=" + std::to_string(MainFrame::loopLevel()) +
                 " import="+ (p_batchImport ? "1" : "0") +
                 " disabler=" + std::to_string(p_disablerCount);
      int dialogs = 0;
      for (wxWindow *w : wxTopLevelWindows) {
        if (!w->IsKindOf(wxCLASSINFO(wxGenericProgressDialog))) continue;
        dialogs++;
        outcome += string(" progress='") + w->GetLabel().utf8_str().data() +
                   "'" + (w->IsShown() ? "" : "(hidden)") +
                   (w->IsEnabled() ? "" : "(disabled)") +
                   (w->IsBeingDeleted() ? "(deleting)" : "");
      }
      outcome += " progressdialogs=" + std::to_string(dialogs);
      // Frames GTK has painted per shown window: a stale screen (#1249)
      // shows as a counter that stops while the window's content changes.
      for (wxWindow *w : wxTopLevelWindows)
        if (w->IsShown())
          outcome += string(" frames['") + w->GetLabel().utf8_str().data() +
                     "']=" + std::to_string(ewxModalGuard::frameCounter(w));
    } else if (command == "start") {
      // "start TOOL [URL]": what a tool button does (startApp), e.g.
      // "start CalculationEditor <calc url>".
      std::istringstream args(calcName);
      string tool, url;
      args >> tool >> url;
      startApp(tool, 0, url);
      outcome = "requested";
    } else if (command == "launchbutton") {
      // "launchbutton URL": the Launch button for one selected calculation.
      startLaunchButton(calcName);
      outcome = "requested";
    } else if (command == "probe") {
      // What a user sees first: the registration notice, whether the home
      // is in the tree, and the selection the tree's focus handler settles
      // on when nothing was selected yet (wxMSW).
      bool selected = p_treeCtrl->GetSelection().IsOk();
      WxResourceTreeItemData *homeNode = findNode(home, false, false);
      onSelectionChange(true);
      WxResourceTreeItemData *sel = p_treeCtrl->getSelection();
      outcome = "home=" + home.toString() +
                " homenode=" + (homeNode ? "yes" : "no") +
                " selected-before=" + (selected ? "yes" : "no") +
                " selection=" + (sel ? sel->getUrl().toString() : "none") +
                " register=" + (s_registerMessage.empty() ? "known"
                    : s_registerMessage.find("has just been added") !=
                      string::npos ? "added" : "failed");
    } else if (command == "close") {
      int n = atoi(calcName.c_str());
      if (n < 1) n = 1;
      for (int i = 0; i < n; i++)
        CallAfter([this]() { ToolTabs::screenWindow(this)->Close(); });
      // Like the title-bar X, on every platform: the Quit question opens and
      // the process ends only after `answer` (#1609).
      outcome = "queued, then the Quit question (send answer)";
    } else if (command == "endin") {
      // "endin MS": the session's end reaches the window that much later,
      // also when a wait is running then (#780).
      wxTimer *end = new wxTimer;     // the program ends with it
      wxWeakRef<CalcMgr> alive(this);
      end->Bind(wxEVT_TIMER, [alive](wxTimerEvent&) {
        if (!alive) return;
        InProcessTools::closeAll(true);
        if (MainFrame *host = MainFrame::instance()) host->shutdown();
        else alive->Destroy();
      });
      end->StartOnce(atoi(calcName.c_str()));
      outcome = "queued";
    } else if (command == "answer") {
      outcome = "no dialog";
      if (wxDialog *dlg = openModalDialog()) {
        // "cancel" and "no" also answer an in-process tool's save
        // question (#983).
        dlg->EndModal(calcName == "stop" ? (int)ID_ORGANIZER_QUIT_STOP_SERVER
                      : calcName == "cancel" ? (int)wxID_CANCEL
                      : calcName == "no" ? (int)wxID_NO
                                         : (int)wxID_OK);
        outcome = "answered " + string(dlg->GetTitle().utf8_str());
      }
    } else if (command == "cancelwait") {
      // Cancel in the "Reading ..." window of the command that runs.
      outcome = ReconnectSelected::cancelWait() ? "pressed" : "no window";
    } else if (command == "reportproblem") {
      // Help > Report a Problem... without its dialog: the archive path
      wxString error;
      wxString archive = ewxReportProblem::collect(error, this);
      outcome = archive.empty() ? "failed: " + string(error.utf8_str())
                                : "archive " + string(archive.utf8_str());
    } else if (line == "quit-offer") {
      bool inUse = false;
      outcome = offerStopServer(inUse) ? "stop offered"
                : inUse ? "stop withheld, services in use" : "stop withheld";
    } else {
      outcome = "unknown command";
    }
  } catch (EcceException& ex) {
    outcome = string("exception: ") + ex.what();
  } catch (std::exception& ex) {
    outcome = string("exception: ") + ex.what();
  }
  // Remote output ends its lines in CR LF; a reader that splits on CR would
  // take what follows one for the next answer.
  std::replace(outcome.begin(), outcome.end(), '\r', ' ');
  cerr << "ECCE_TEST_ORGANIZER: " << line << ": " << outcome << endl;
  // A test that acts on answers while the Organizer runs (real clicks at a
  // row's position, #951) reads them from this file; stderr comes at the end.
  if (const char *out = getenv("ECCE_TEST_ORGANIZER_ANSWERS")) {
    std::ofstream f(out, std::ios::app);
    f << line << ": " << outcome << endl;
  }
}


/**
 * Destructor.
 * Save preference, disconnect event handling functions, clean memory.
 */
CalcMgr::~CalcMgr( )
{
  InProcessTools::setCalcAction(nullptr);
  // All of these call back into this window, the folder watcher from its
  // own thread on Windows: none may outlive it.
  delete p_autoWatcher;
  p_autoWatcher = 0;
  delete p_autoDebounce;
  p_autoDebounce = 0;
  delete p_autoPoll;
  p_autoPoll = 0;
  delete p_autoJobPoll;
  p_autoJobPoll = 0;
  delete p_serverTimer;
  p_serverTimer = 0;
  delete p_quitRetry;
  p_quitRetry = 0;
  for (wxTimer *t : p_hookTimers) delete t;
  p_hookTimers.clear();
  p_listing.reset();
  SftpEDSI::waitListings(2000);   // bounded; no event pump
  delete p_toolStartup;
  p_toolStartup = 0;
  CodeChoice::setListener(nullptr);
  delete p_releaseNotice;
  if (ToolTabs::hosts(this)) p_wasHosted = true;
  ToolTabs::release(this, false);
  saveSettings();
  int low, high;
  ResourceDescriptor rs = ResourceDescriptor::getResourceDescriptor();
  rs.getResourceIdRange(low, high);
  p_treeCtrl->PopEventHandler(true);
  Disconnect(low, high,
             wxEVT_COMMAND_MENU_SELECTED,
             wxCommandEventHandler(CalcMgr::OnNewResourceClick));
  rs.getRmTaskIdRange(low, high);
  Disconnect(low, high,
             wxEVT_COMMAND_MENU_SELECTED,
             wxCommandEventHandler(CalcMgr::OnRmTaskClick));
  rs.getToolIdRange(low, high);
  Disconnect(low, high,
             wxEVT_COMMAND_MENU_SELECTED,
             wxCommandEventHandler(CalcMgr::OnToolClick));

  if (p_hlist != 0) delete p_hlist;
}


/**
 * Initialize the GUI construction.
 * This function completed the GUI construction where the super class CalcMgrGUI
 * didn't finish. Mainly it creates the legend panel and put legend panel,
 * feedback widget into the right places.
 */
void CalcMgr::initializeGUI()
{
  wxMenu * menu = new wxMenu();

  // Get Registry
  ResourceDescriptor rd = ResourceDescriptor::getResourceDescriptor();

  // Get property view names from registry
  multimap<int, PropertyView*> propViews =
    rd.getPropertyViews();

  // Append menu items
  multimap<int, PropertyView*>::iterator mapIt;
  p_projectViewId = propViews.begin()->second->getId();

  for (mapIt = propViews.begin();
       mapIt != propViews.end();
       mapIt++) {
    PropertyView *pv = ((*mapIt).second);
    menu->AppendRadioItem(pv->getId(), pv->getMenuItem());
  }

  wxMenuBar * menuBar = ownMenuBar();
  menuBar->GetMenu(menuBar->FindMenu(_("Options")))->
    Append(wxID_ANY, _("Project View"), menu);


  p_legend = WxState::createLegend(this);

  p_treeCtrl->setOutOfContactTest([this](Resource *r) {
    double lastHeard = 0;
    return outOfContact(r, lastHeard);
  });

  p_topSizer->Add(p_legend, 0, wxGROW|wxALL, 0);

  // Feedback area at the botton of the page, no need to delete it since
  // wxFrame destructor will delete it.
  // Shown only while an SSH folder is being listed (#1220): its own panel,
  // so the status text and the feedback area are not shared with it.
  p_listingBar = new wxPanel(this, wxID_ANY);
  {
    wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
    p_listingText = new wxStaticText(p_listingBar, wxID_ANY, wxEmptyString);
    p_listingGauge = new wxGauge(p_listingBar, wxID_ANY, 100, wxDefaultPosition, wxSize(160, -1));
    wxButton *cancel = new wxButton(p_listingBar, wxID_ANY, _("Cancel"));
    cancel->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { cancelListing("Listing cancelled."); });
    row->Add(p_listingText, 1, wxALIGN_CENTER_VERTICAL | wxALL, 4);
    row->Add(p_listingGauge, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);
    row->Add(cancel, 0, wxALIGN_CENTER_VERTICAL | wxALL, 4);
    p_listingBar->SetSizer(row);
    p_listingBar->Hide();
    p_topSizer->Add(p_listingBar, 0, wxGROW, 0);
  }
  p_feedback = new WxFeedback(this);
  p_feedback->hideEditState();
  p_feedback->hideStateIcon();
  p_feedback->hideStateIcon();
  p_topSizer->Add(p_feedback, 0, wxGROW, 0);
  p_toolStartup = new ToolStartup(this, [this](const string& text) {
    if (text.empty()) p_feedback->clearMessage();
    else p_feedback->setMessage(wxString::FromUTF8(text.c_str()).ToStdString(),
                                WxFeedback::INFO, false, true);
  });
  p_contextPanel = 0;
  p_splitterWindow->SetMinimumPaneSize(200);

  SetMinSize(wxSize(500, 400));
}


/**
 * Obtain the access to the data server and initialize the treectrl widget.
 */
void CalcMgr::initializeTreeData()
{
  p_treeCtrl->initialize(p_hlist,
                         ownMenuBar()->IsChecked(wxID_HOMEASROOT),
                         ownMenuBar()->IsChecked(wxID_SHOW_RUNSTATES),
                         p_treeSort);
  p_treeCtrl->mountEDSIProviders();
  p_treeCtrl->mountServerList(p_serverListEditor);
  syncServerRoots();
  ecceSshTiming("organizer: folder tree made");
  CallAfter([this]() { connectServersAtStart(); });
  p_treeCtrl->SetFocus();
  if (!p_serverTimer) {
    // Add Server / Remove in Preferences write the list; pick it up here.
    p_serverTimer = new wxTimer();
    p_serverTimer->Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
      struct stat st;
      long stamp = stat(ServerList::file().c_str(), &st) == 0
                   ? (long)st.st_mtime * 1000 + (st.st_mtime ? 1 : 0) + (long)st.st_size : 0;
      if (stamp != p_serverListStamp) syncServerRoots();
    });
    p_serverTimer->Start(1000);
  }
}


// The ECCE servers: each login is a modal dialog, so the window comes first.
void CalcMgr::connectServersAtStart()
{
  ecceSshTiming("organizer: event loop runs");
  for (const ServerEntry& entry : ServerList::load()) {
    if (entry.type == "ssh" || !entry.connectAtStart) continue;
    const string ref = ServerList::refOf(entry.address);
    if (!rememberedServer(ref)) continue;
    ecceSshTiming("organizer: asks for the login of " + ref);
    connectServer(ref);
    ecceSshTiming("organizer: done with " + ref);
  }
}


// The SSH folders: an ssh login lasts as long as the user's password prompt
// (#1272), so it runs on a worker while the window draws and answers.
void CalcMgr::connectSshAtStart()
{
  vector<string> ssh;
  for (const ServerEntry& entry : ServerList::load())
    if (entry.type == "ssh" && entry.connectAtStart && rememberedServer(entry.address))
      ssh.push_back(entry.address);
  if (!ssh.empty()) connectSshInBackground(ssh);
}


bool CalcMgr::rememberedServer(const string& ref) const
{
  if (ref.empty()) return false;
  EDSIServerCentral central;
  vector<Bookmark>* own = central.getEDSIProviders();
  bool primary = false;
  for (size_t i = 0; own && i < own->size(); ++i)
    if ((*own)[i].getEcceUrl().getRef() == ref) primary = true;
  delete own;
  if (primary) return false;
  for (const ServerEntry& entry : ServerList::load())
    if ((entry.type == "ssh" ? entry.address : ServerList::refOf(entry.address)) == ref)
      return true;
  return false;
}

// Ends an SSH folder's login; on a thread of its own while a worker holds the
// lock: a connect or listing the user cancelled still runs to its end.
// The answer to a command whose window went while it waited.
static const char *const WINDOW_GONE = "the Organizer window was closed meanwhile";

static void disconnectSsh(const string& ref)
{
  if (SftpEDSI::loginBusy()) BackgroundWork::start([ref]() { SftpEDSI::disconnect(ref); });
  else SftpEDSI::disconnect(ref);
}

void CalcMgr::removeServer(const string& ref)
{
  if (!rememberedServer(ref)) return;
  disconnectServer(ref);
  for (const ServerEntry& entry : ServerList::load())
    if ((entry.type == "ssh" ? entry.address : ServerList::refOf(entry.address)) == ref)
      ServerList::remove(entry.name);
  syncServerRoots();
}

void CalcMgr::disconnectServer(const string& ref)
{
  if (!rememberedServer(ref)) return;
  // Move selection out before deleting roots that may back the context panel.
  p_treeCtrl->openHome(true);
  if (ref.compare(0, 7, "sftp://") == 0) {
    // A connect still on its worker holds the login's lock: waiting for it
    // here would freeze the window.  Its result ends the login itself.
    if (!p_sshConnecting.count(ref)) disconnectSsh(ref);
  } else {
    const string user = ServerList::loginFor(ref);
    if (!user.empty()) AuthCache::getCache().remove(ref, user, "");
  }
  ServerList::setLogin(ref, "");
  syncServerRoots();
}

void CalcMgr::serverRootMenu(wxMenu& menu, const string& ref)
{
  if (!rememberedServer(ref)) return;
  bool connected = !ServerList::loginFor(ref).empty();
  const bool connecting = p_sshConnecting.count(ref) > 0;
  int toggle = wxWindow::NewControlId(), remove = wxWindow::NewControlId();
  menu.Append(toggle, connecting ? _("Connecting...") : connected ? _("Disconnect") : _("Connect"));
  if (connecting) menu.Enable(toggle, false);
  menu.Append(remove, _("Remove from list"));
  menu.Bind(wxEVT_MENU, [this, ref, connected](wxCommandEvent&) {
    CallAfter([this, ref, connected]() {
      if (connected) disconnectServer(ref); else connectServer(ref);
    });
  }, toggle);
  menu.Bind(wxEVT_MENU, [this, ref](wxCommandEvent&) {
    CallAfter([this, ref]() { removeServer(ref); });
  }, remove);
}

void CalcMgr::serversMenu(wxMenu& menu)
{
  for (const ServerEntry& entry : ServerList::load()) {
    const string ref = entry.type == "ssh" ? entry.address : ServerList::refOf(entry.address);
    if (!rememberedServer(ref)) continue;
    int id = wxWindow::NewControlId();
    wxString label = wxString::FromUTF8(entry.name.c_str());
    label.Replace("&", "&&");
    menu.AppendCheckItem(id, label);
    menu.Check(id, !ServerList::loginFor(ref).empty());
    menu.Bind(wxEVT_MENU, [this, ref](wxCommandEvent& event) {
      const bool on = event.IsChecked();
      CallAfter([this, ref, on]() {
        if (on) connectServer(ref); else disconnectServer(ref);
      });
    }, id);
  }
  if (menu.GetMenuItemCount()) menu.AppendSeparator();
  int add = wxWindow::NewControlId(), manage = wxWindow::NewControlId();
  menu.Append(add, _("Add Server..."));
  menu.Append(manage, _("Manage Servers..."));
  menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) {
    CallAfter([this]() {
      AddServerDialog dialog(this);
      if (dialog.ShowModal() == wxID_OK) syncServerRoots();
    });
  }, add);
  menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) {
    CallAfter([this]() {
      wxCommandEvent event;
      OnPreferencesClick(event);
      if (p_prefs) p_prefs->showDataPage();
    });
  }, manage);
}

void CalcMgr::showServersMenu()
{
  Raise();
  wxMenu menu;
  serversMenu(menu);
  wxPoint at(0, p_toolBar->GetSize().y);
  for (int x = 0; x < p_toolBar->GetSize().x; ++x) {
    wxToolBarToolBase* tool = p_toolBar->FindToolForPosition(x, at.y / 2);
    if (tool && tool->GetId() == p_serversToolId) { at.x = x; break; }
  }
  // While the Organizer is a tab this frame is not on screen, so a menu
  // popped on it has nothing to attach to and the position means nothing:
  // go through the page, in the page's coordinates.
  wxWindow *host = ToolTabs::popupParent(this);
  ewxPopupMenu(host, menu, host->ScreenToClient(
                               p_toolBar->ClientToScreen(at)));
}

void CalcMgr::syncServerRoots()
{
  // Opening a server's folder can ask for a login, and a timer that comes here
  // meanwhile would delete the item the next root is put after.
  static bool running = false, again = false;
  if (running) { again = true; return; }
  running = true;
  struct Done {
    CalcMgr *self;
    ~Done() {
      running = false;
      if (again) {
        again = false;
        self->CallAfter([mgr = self]() { mgr->syncServerRoots(); });
      }
    }
  } done{this};
  struct stat st;
  p_serverListStamp = stat(ServerList::file().c_str(), &st) == 0
                      ? (long)st.st_mtime * 1000 + (st.st_mtime ? 1 : 0) + (long)st.st_size : 0;
  // The session's own server is already a root; it is not added twice.
  set<string> own;
  {
    EDSIServerCentral servers;
    vector<Bookmark> * mount = servers.getEDSIProviders();
    for (size_t i = 0; mount && i < mount->size(); i++)
      own.insert((*mount)[i].getEcceUrl().getRef());
    delete mount;
  }
  ServerList::clearAdded();
  vector<ServerEntry> list = ServerList::load();
  vector<string> keys;
  for (const ServerEntry& e : list) {
    if (e.type == "ssh")
      keys.push_back(WxResourceTreeCtrl::sshRootKey(e.name, e.address,
          !ServerList::loginFor(e.address).empty(), p_sshConnecting.count(e.address) > 0));
    else if (e.type == "ecce") {
      const string ref = ServerList::refOf(e.address);
      if (!ref.empty() && !own.count(ref))
        keys.push_back(WxResourceTreeCtrl::serverRootKey(e.name, ref, ServerList::loginFor(ref)));
    }
  }
  wxTreeItemId after = p_treeCtrl->pruneServerRoots(keys);
  for (size_t i = 0; i < list.size(); i++) {
    if (list[i].type == "ssh") {
      after = p_treeCtrl->addSshRoot(list[i].name, list[i].address,
                                     !ServerList::loginFor(list[i].address).empty(),
                                     p_sshConnecting.count(list[i].address) > 0,
                                     after)->GetId();
      continue;
    }
    if (list[i].type != "ecce") continue;
    string ref = ServerList::refOf(list[i].address);
    if (ref.empty() || own.count(ref)) continue;
    ServerList::markAdded(ref);
    after = p_treeCtrl->addServerRoot(list[i].name, ref, ServerList::loginFor(ref),
                                      after)->GetId();
  }
}


/**
 * Ask for the login of an added server and check it by opening the user's
 * home there.  A failure leaves the root "(not connected)"; the session's
 * own login and mode are never touched.
 */
bool CalcMgr::connectServer(const string& ref)
{
  if (!rememberedServer(ref)) return false;
  if (ref.compare(0, 7, "sftp://") == 0) return connectSsh(ref);
  string name = ref;
  vector<ServerEntry> list = ServerList::load();
  string user = ServerList::loginFor(ref), pass;
  for (size_t i = 0; i < list.size(); i++)
    if (list[i].type == "ecce" && ServerList::refOf(list[i].address) == ref) {
      name = list[i].name;
      if (user.empty()) user = list[i].username;
    }
  ServerList::markAdded(ref);
  if (!WxDavAuth::askAddedLogin(ref, user, pass)) {
    setMessage("Not connected to " + name + ": the login was cancelled.",
               WxFeedback::ERROR);
    return false;
  }
  ServerList::setLogin(ref, user);
  string why;
  bool ok = false;
  WxDavAuth::setProbe(user, pass);
  try {
    EDSIServerCentral servers;
    EcceURL home = servers.getUserHome(EcceURL(ref + "Ecce/"));
    EDSI *c = EDSIFactory::getEDSI(home);
    if (c) {
      ok = c->exists();
      why = c->m_msgStack.getMessage();
      delete c;
    }
  } catch (...) {
    ok = false;
  }
  WxDavAuth::clearProbe();
  if (ok) {
    AuthCache::getCache().addAuthentication(ref, user, pass, "", false);
  } else {
    ServerList::setLogin(ref, "");
    AuthCache::getCache().remove(ref, user, "");
    setMessage("Not connected to " + name + ": " + (why.empty() ?
        "the login was not accepted, or " + user + " has no account there."
        : why), WxFeedback::ERROR);
  }
  syncServerRoots();
  return ok;
}


// Log in to an SSH folder with ECCE's own ssh login (the prompts and the
// shared connection are those of jobs) and check the folder.  A failure
// leaves the root "(not connected)" and the session untouched.
bool CalcMgr::connectSsh(const string& address)
{
  string name = address, user, host, folder;
  vector<ServerEntry> list = ServerList::load();
  for (size_t i = 0; i < list.size(); i++)
    if (list[i].type == "ssh" && list[i].address == address) name = list[i].name;
  if (!ServerList::parseSsh(address, user, host, folder)) return false;
  if (p_sshConnecting.count(address)) {
    setMessage(name + " is still connecting.", WxFeedback::WARNING);
    return false;
  }
  ecceSshTiming("connectSsh " + address + ": probe");
  // The window can be closed, or the folder removed from the list, while the
  // worker runs and events are handled.
  wxWeakRef<CalcMgr> alive(this);
  p_sshConnecting.insert(address);
  syncServerRoots();
  SshProbe got;
  got.address = address;
  probeSsh(user, host, folder, false, got);
  if (!alive) return false;
  ecceSshTiming("connectSsh: probe done (" + std::to_string(got.probe) + ")");
  if (got.probe == SftpEDSI::PROBE_MISSING && !getenv("ECCE_TEST_ORGANIZER")) {
    ewxMessageDialog ask(this, ("The folder " + folder + " does not exist on " + host +
                                ".  Create it?").c_str(), "Create folder",
                         wxYES_NO | wxICON_QUESTION, wxDefaultPosition);
    if (ask.ShowModal() == wxID_YES) probeSsh(user, host, folder, true, got);
    if (!alive) return false;
  }
  p_sshConnecting.erase(address);
  if (!rememberedServer(address)) {
    disconnectSsh(address);
    syncServerRoots();
    return false;
  }
  if (got.probe == SftpEDSI::PROBE_OK && got.gen != SftpEDSI::generation()) {
    // Something changed the server meanwhile: list the root once more, on
    // the background worker; the root says "connecting" until then.
    p_sshListedAgain.insert(address);
    connectSshInBackground({ address });
    return true;
  }
  return applySshProbe(got, name, user);
}

// On a worker: the login and the folder check, then the folder's listing.
// Making the root in the tree reads its metadata, one more round trip, which
// must not run on the GUI thread (#1303).
void CalcMgr::probeAndList(const string& user, const string& host,
                           const string& folder, bool create, SshProbe& out,
                           const std::atomic<bool> *stop)
{
  out.probe = SftpEDSI::probe(user, host, folder, create, out.message);
  out.loggedIn = out.probe != SftpEDSI::PROBE_NO_LOGIN;
  if (out.probe != SftpEDSI::PROBE_OK || (stop && *stop)) return;
  string why;
  if (!SftpEDSI::fillListing(EcceURL(out.address), out.raw, why, out.gen, false)) {
    out.probe = SftpEDSI::PROBE_NO_LOGIN;
    out.message = why.empty() ? string("the folder could not be listed.") : why;
  }
}

// The probe's login may wait on the user's password prompt (#1272): it runs
// on a worker, and the window keeps answering behind a cancellable dialog.
// got.address is the folder's address.
void CalcMgr::probeSsh(const string& user, const string& host,
                       const string& folder, bool create, SshProbe& got)
{
  RCommand::applyDeferredPassCache();
  auto known = std::make_shared<RCommand::PassCacheDeferral>();
  RCommand::prefetchPassCache(*known, "ssh", host, user.empty() ? string(Ecce::realUser()) : user);
  auto out = std::make_shared<SshProbe>();
  out->address = got.address;
  auto stop = std::make_shared<std::atomic<bool>>(false);
  bool ran = false;
  if (!ReconnectSelected::runRemote(this, 0, "Connecting to " + host + "...",
        [known, out, stop, user, host, folder, create]() {
          RCommand::deferPassCache(known.get());
          probeAndList(user, host, folder, create, *out, stop.get());
          return true;
        }, ran)) {
    *stop = true;                 // no listing for a connect nobody waits for
    got.raw.clear();
    got.message = "the connect was cancelled.";
    got.probe = SftpEDSI::PROBE_NO_LOGIN;
    return;
  }
  got = *out;
}

bool CalcMgr::applySshProbe(const SshProbe& got, const string& name,
                            const string& user)
{
  if (got.probe != SftpEDSI::PROBE_OK) {
    ServerList::setLogin(got.address, "");
    setMessage("Not connected to " + name + ": " + got.message, WxFeedback::ERROR);
    syncServerRoots();
    return false;
  }
  ServerList::setLogin(got.address, user);
  // The root's metadata comes from the worker's listing, not the host.
  SftpEDSI::Batch batch;
  SftpEDSI::seedListing(EcceURL(got.address), got.raw, got.gen);
  syncServerRoots();
  ecceSshTiming("connectSsh: tree root made");
  return true;
}

struct CalcMgr::SshStartConnect {
  std::mutex mu;
  bool done = false;
  vector<SshProbe> results;
};

// Start-up connects of remembered SSH folders (#1272): one worker probes
// them in turn, a host's folders together so they share one login, and a
// timer applies each result here.  The roots say "connecting" meanwhile.
void CalcMgr::connectSshInBackground(const vector<string>& addresses)
{
  RCommand::applyDeferredPassCache();
  auto known = std::make_shared<RCommand::PassCacheDeferral>();
  vector<string> order;
  std::map<string, vector<string>> byLogin;
  for (const string& a : addresses) {
    string user, host, folder;
    if (!ServerList::parseSsh(a, user, host, folder) || p_sshConnecting.count(a)) continue;
    const string key = user + "@" + host;
    if (!byLogin.count(key)) {
      order.push_back(key);
      RCommand::prefetchPassCache(*known, "ssh", host,
                                  user.empty() ? string(Ecce::realUser()) : user);
    }
    byLogin[key].push_back(a);
    p_sshConnecting.insert(a);
  }
  if (order.empty()) return;
  vector<vector<string>> groups;
  for (const string& key : order) groups.push_back(byLogin[key]);
  syncServerRoots();
  auto st = std::make_shared<SshStartConnect>();
  BackgroundWork::start([st, groups, known]() {
    ecceSshTiming("SSH folders: the connect's worker runs");
    RCommand::deferPassCache(known.get());
    for (const vector<string>& group : groups) {
      string failed;   // a refused or cancelled login is not asked again
      for (const string& a : group) {
        string user, host, folder;
        ServerList::parseSsh(a, user, host, folder);
        SshProbe got;
        got.address = a;
        got.probe = SftpEDSI::PROBE_NO_LOGIN;
        if (!failed.empty()) got.message = failed;
        else {
          probeAndList(user, host, folder, false, got);
          if (!got.loggedIn) failed = got.message;
        }
        std::lock_guard<std::mutex> lock(st->mu);
        st->results.push_back(got);
      }
    }
    RCommand::deferPassCache(0);
    std::lock_guard<std::mutex> lock(st->mu);
    st->done = true;
  });
  wxTimer *timer = new wxTimer();   // deleted with this window
  p_hookTimers.push_back(timer);
  timer->Bind(wxEVT_TIMER, [this, st, timer](wxTimerEvent&) {
    vector<SshProbe> ready;
    bool done;
    {
      std::lock_guard<std::mutex> lock(st->mu);
      ready.swap(st->results);
      done = st->done;
    }
    vector<string> again;
    for (const SshProbe& r : ready) {
      const string& a = r.address;
      p_sshConnecting.erase(a);
      if (!rememberedServer(a)) {        // removed meanwhile: end its login
        disconnectSsh(a);
        continue;
      }
      string name = a, user, host, folder;
      for (const ServerEntry& e : ServerList::load())
        if (e.type == "ssh" && e.address == a) name = e.name;
      ServerList::parseSsh(a, user, host, folder);
      // Creating a missing folder asks first, with the user's own connect.
      if (r.probe == SftpEDSI::PROBE_MISSING && !getenv("ECCE_TEST_ORGANIZER"))
        CallAfter([this, a]() { connectSsh(a); });
      else if (r.probe == SftpEDSI::PROBE_OK && r.gen != SftpEDSI::generation() &&
               p_sshListedAgain.insert(a).second)
        again.push_back(a);              // the listing is out of date
      else {
        p_sshListedAgain.erase(a);
        applySshProbe(r, name, user);
      }
    }
    if (!again.empty()) connectSshInBackground(again);
    else if (!ready.empty()) syncServerRoots();
    if (!done) return;
    timer->Stop();
    RCommand::applyDeferredPassCache();
    relayoutAfterStart();
  });
  timer->Start(200);
}



void CalcMgr::setListingMark(const string& url, bool loading)
{
  WxResourceTreeItemData *n = findNode(EcceURL(url), false, false);
  if (!n) return;
  const wxString suffix = wxString::FromUTF8(" (loading...)");
  wxString t = p_treeCtrl->GetItemText(n->GetId());
  if (loading && !t.EndsWith(suffix)) p_treeCtrl->SetItemText(n->GetId(), t + suffix);
  else if (!loading && t.EndsWith(suffix)) p_treeCtrl->SetItemText(n->GetId(), t.Left(t.length() - suffix.length()));
}

bool CalcMgr::startListing()
{
  if (!p_asyncOk || p_noAsync) return false;
  p_asyncOk = false;
  cancelListing();
  if (getenv("ECCE_SFTP_NOBATCH")) return false;
  WxResourceTreeItemData *n = p_treeCtrl->getSelection();
  if (!n || !n->getResource()) return false;
  const string url = n->getUrl().toString();
  if (url.compare(0, 7, "sftp://") != 0) return false;
  auto job = std::make_shared<CalcMgrListing>();
  job->url = url;
  job->restarted = p_restartNext;
  p_restartNext = false;
  p_listing = job;
  // The desk shows nothing of the previous selection and the item menus go
  // grey until the result is in.
  if (p_contextPanel && p_contextPanel->getWidget()) p_contextPanel->getWidget()->Hide();
  setMessage("Listing " + n->getName() + "...", WxFeedback::INFO);
  updateSelectionMenus();
  BackgroundWork::start([job]() {
    string raw, err;
    unsigned gen = 0;
    const bool ok = SftpEDSI::fillListing(EcceURL(job->url), raw, err, gen);
    std::lock_guard<std::mutex> lock(job->mu);
    job->ok = ok; job->raw.swap(raw); job->err = err; job->gen = gen; job->done = true;
  });
  setListingMark(url, true);
  if (!p_listTimer) {
    p_listTimer = new wxTimer();   // deleted with this window
    p_hookTimers.push_back(p_listTimer);
    p_listTimer->Bind(wxEVT_TIMER, [this](wxTimerEvent&) { listingTick(); });
  }
  p_listTimer->Start(200);
  return true;
}

void CalcMgr::cancelListing(const string& note)
{
  if (!p_listing) return;
  const string url = p_listing->url;
  p_listing.reset();   // the worker finishes alone and its text is dropped
  if (p_listTimer) p_listTimer->Stop();
  if (p_listingBar && p_listingBar->IsShown()) { p_listingBar->Hide(); Layout(); }
  setListingMark(url, false);
  if (p_contextPanel && p_contextPanel->getWidget()) p_contextPanel->getWidget()->Show();
  if (note.empty()) p_feedback->clearMessage(); else setMessage(note, WxFeedback::INFO);
  updateSelectionMenus();
}

void CalcMgr::listingTick()
{
  std::shared_ptr<CalcMgrListing> job = p_listing;
  if (!job) { if (p_listTimer) p_listTimer->Stop(); return; }
  bool done;
  {
    std::lock_guard<std::mutex> lock(job->mu);
    done = job->done;
  }
  if (!done) {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - job->t0).count();
    if (ms >= 1000) {
      if (!job->shown) {
        job->shown = true;
        p_listingText->SetLabel(wxString::FromUTF8("Listing ") + wxString::FromUTF8(job->url.c_str()) + wxString::FromUTF8("..."));
        p_listingBar->Show();
        Layout();
      }
      p_listingGauge->Pulse();
    }
    return;
  }
  p_listing.reset();
  p_listTimer->Stop();
  if (p_listingBar->IsShown()) { p_listingBar->Hide(); Layout(); }
  setListingMark(job->url, false);
  if (p_contextPanel && p_contextPanel->getWidget()) p_contextPanel->getWidget()->Show();
  WxResourceTreeItemData *sel = p_treeCtrl->getSelection();
  if (!sel || sel->getUrl().toString() != job->url) { updateSelectionMenus(); return; }   // the user moved on
  p_feedback->clearMessage();
  if (!job->ok) {
    updateSelectionMenus();
    setMessage(job->err.empty() ? string("The folder could not be listed.") : job->err, WxFeedback::WARNING);
    return;
  }
  if (job->gen != SftpEDSI::generation() && !job->restarted) {
    // Something changed the server meanwhile: list once more.  A second
    // miss is applied below as the synchronous path would (the seed is
    // refused, the reads go to the host).
    p_restartNext = true;
    p_asyncOk = true;
    onSelectionChange(true);
    p_asyncOk = false;
    return;
  }
  p_applyingListing = true;
  {
    SftpEDSI::Batch batch;
    SftpEDSI::seedListing(EcceURL(job->url), job->raw, job->gen);
    onSelectionChange(true);
    if (job->expandWanted) {
      WxResourceTreeItemData *n = findNode(EcceURL(job->url), false, false);
      if (n) p_treeCtrl->Expand(n->GetId());
    }
  }
  p_applyingListing = false;
  p_listingsApplied++;
}

// Lays the frame out once start-up work has returned (#1272): content that
// missed its size while the loop was held stayed unallocated at 1x1.
void CalcMgr::relayoutAfterStart()
{
  wxTopLevelWindow *screen = ToolTabs::screenWindow(this);
  if (screen && screen != this) {
    screen->SendSizeEvent();
    screen->Layout();
  }
  SendSizeEvent();
  Layout();
  if (ToolTabs::enabled()) ToolTabs::allocate(screen ? screen : this);
}


static string treeOf(const EcceURL& u)
{
  if (u.getProtocol().find("sftp") == 0) {
    string root = ServerList::sshRootOf(u.toString());
    return root.empty() ? u.toString() : root;
  }
  return u.getProtocol().find("http") == 0 ? u.getRef() : string("local");
}


void CalcMgr::tellRefusal(const string& msg)
{
  if (getenv("ECCE_TEST_ORGANIZER")) {
    setMessage(msg, WxFeedback::ERROR);
    return;
  }
  ewxMessageDialog dlg(this, msg.c_str(), "Not supported yet",
                       wxOK | wxICON_INFORMATION, wxDefaultPosition);
  dlg.ShowModal();
}


// What still stops a copy or move into another tree: an SSH folder that
// this session is not logged in to.  The transfer itself is copyAcrossTrees.
string CalcMgr::crossTreeRefusal(const vector<EcceURL>& sources,
                                 const EcceURL& dest)
{
  const string to = treeOf(dest);
  for (size_t i = 0; i < sources.size(); i++) {
    const string from = treeOf(sources[i]);
    if (from == to) continue;
    if (to.compare(0, 5, "sftp:") == 0 && ServerList::loginFor(to).empty())
      return "Not connected to " + to + ": connect to it first.";
    if (from.compare(0, 5, "sftp:") == 0 && ServerList::loginFor(from).empty())
      return "Not connected to " + from + ": connect to it first.";
  }
  return "";
}


bool CalcMgr::isCrossTree(const EcceURL& a, const EcceURL& b)
{
  return treeOf(a) != treeOf(b);
}


// Copy src into destFolder of another tree through the EDSIs; with move,
// verify the copy and only then remove the source (#890).  Returns "" when
// done (made = the new URL), else why not; a failed or cancelled copy has
// removed its partial target and left the source as it was.
string CalcMgr::copyAcrossTrees(const EcceURL& src, const EcceURL& destFolder,
                                bool move, bool unique, EcceURL& made)
{
  WxResourceTreeItemData *node = findNode(src, false, true);
  Resource *res = node ? node->getResource() : 0;
  if (!res) return "the source no longer exists";
  if (move) {
    const string busy = activeJobRefusal(res, "Move");
    if (!busy.empty()) return busy;
  }
  const string name = src.getFilePathTail();

  // Shown only when the transfer takes longer than half a second.
  wxStopWatch clock;
  ewxProgressDialog *pd = 0;
  const bool gui = !getenv("ECCE_TEST_ORGANIZER");
  TreeCopy::Progress progress = [&](const string& item, long files,
                                    unsigned long bytes) {
    if (!gui) return true;
    const string text = std::string(move ? "Moving " : "Copying ") + name +
        ": " + item + "\n" + std::to_string(files) + " files, " +
        std::to_string(bytes / 1024) + " kB so far";
    if (!pd && clock.Time() > 500)
      pd = new ewxProgressDialog(move ? "Move" : "Copy", text, 100, this,
                                 wxPD_APP_MODAL | wxPD_CAN_ABORT | wxPD_ELAPSED_TIME);
    if (!pd) return true;
    wxYieldIfNeeded();
    return pd->Pulse(text);
  };

  TreeCopy::Result r = TreeCopy::copy(src, destFolder, unique, progress);
  string why;
  if (!r.ok) {
    why = r.cancelled ? "Cancelled: the partial copy was removed and the source is untouched."
                      : "Copy failed (" + r.error + "); " +
                                  (r.target.toString().empty() ? "nothing was copied"
                                                               : "the partial copy was removed") +
                                  " and the source is untouched.";
  } else {
    const string bad = TreeCopy::verify(r.target, r.manifest);
    if (!bad.empty()) {
      const bool removed = TreeCopy::removeTree(r.target);
      why = "The copy did not check out (" + bad + "); " +
            (removed ? "it was removed" : "REMOVING IT FAILED, remove it by hand") +
            " and the source is untouched.";
    }
  }
  delete pd;
  if (!why.empty()) return why;

  made = r.target;
  notifyCreate(made.toString());
  if (move) {
    if (!p_treeCtrl->removeFromTree(src, true))
      return "Copied to " + made.toString() + ", but the source could not be "
             "removed.";
    notifyRemove(src.toString(), "");
  }
  return "";
}


// Test hook: the job of ECCE_TEST_RUNNING_AFTER_COPY starts while a move
// copies, between the copy and the removal of the original.
static void testJobStartsDuringCopy()
{
  const char *u = getenv("ECCE_TEST_RUNNING_AFTER_COPY");
  if (!u || !*u) return;
  if (TaskJob *job = dynamic_cast<TaskJob*>(EDSIFactory::getResource(EcceURL(u))))
    job->setState(ResourceDescriptor::STATE_RUNNING);
}


// The copy a move within one tree makes before it deletes the original (Cut
// and Paste; a drag off local disk): the copy (a clash gets another name, as
// in a paste, and target then names it), the whole copy compared with the
// original, and the original's jobs asked again at the store, as one may
// have started while the copy ran.  "" when the original may go; else why
// not, with whatever this copy made removed again.
string CalcMgr::checkedMoveCopy(Resource *res, EcceURL& target)
{
  const EcceURL src = res->getURL();
  const EcceURL asked = target;
  std::unique_ptr<EDSI> probe(EDSIFactory::getEDSI(target));
  const bool clash = !probe || probe->exists();
  const ResourceDescriptor::CONTENTTYPE type = res->getContentType();
  if (!res->copy(target)) {
    string why = res->messages();
    if (why.empty()) why = "The copy to " + target.toString() + " failed.";
    // Only what this copy made: a name that was free, or the one the clash
    // gave it.
    std::unique_ptr<EDSI> left(EDSIFactory::getEDSI(target));
    if ((!clash || !(target == asked)) && left && left->exists())
      TreeCopy::removeTree(target);
    return why + "\nThe original was left where it was.";
  }
  testJobStartsDuringCopy();
  string why = TreeCopy::compare(src, target);
  if (why.empty()) {
    Resource *copy = EDSIFactory::getResource(target);
    if (!copy || copy->getContentType() != type)
      why = "the copy could not be read back";
  }
  if (!why.empty())
    why = "The copy at " + target.toString() + " is not complete (" + why +
          "); it was removed and the original left where it was.";
  else
    why = activeJobRefusal(res, "Move", true);
  if (!why.empty()) TreeCopy::removeTree(target);
  return why;
}


// A move within one tree where the data layer's move is not a rename (a data
// server, an SSH folder): the checked copy Cut+Paste makes, and only then the
// delete of the original.  "" when done, target then naming the copy; else
// why not, with the original still in place and in the tree.
string CalcMgr::moveByCopy(Resource *res, EcceURL& target)
{
  const EcceURL src = res->getURL();
  // The drop's own checks come first; this one stands on its own, as a
  // copy into the original's own place or inside it ends in a delete.
  if (target == src || target.isChildOf(src) ||
      target.getParent() == src.getParent())
    return "It is already in this folder, or the folder is inside it.";
  const string busy = activeJobRefusal(res, "Move");
  if (!busy.empty()) return busy;
  const string bad = checkedMoveCopy(res, target);
  if (!bad.empty()) return bad;

  // removeFromTree answers yes for a node it does not find: ask the store.
  string why;
  bool removed = p_treeCtrl->removeFromTree(src, true, &why);
  std::unique_ptr<EDSI> old(EDSIFactory::getEDSI(src));
  if (removed && old) {
    old->m_msgStack.clear();
    if (old->exists() || old->m_msgStack.size() > 0) {
      Resource *left = EDSIFactory::getResource(src);
      removed = left && left->remove();
      if (left && !removed) why = left->messages();
    }
  }
  if (!removed) {
    notifyCreate(target.toString());
    return "Copied to " + target.toString() + ", but the original could not "
           "be removed" + (why.empty() ? string(".") : ": " + why);
  }
  // A rename, as a local move sends: an open tool follows its calculation.
  notifyRename(src.toString(), target.toString(), "");
  return "";
}


// A calculation on an added server is launched with that server's login:
// ask for it when this session has none, and refuse (with the reason) when
// it is not given or not accepted, instead of letting the job store hang on it.
bool CalcMgr::refuseAddedLaunch(const vector<EcceURL>& urls)
{
  set<string> done;
  for (size_t i = 0; i < urls.size(); i++) {
    if (urls[i].getProtocol().find("sftp") == 0) {
      // The job store and monitor are other processes: they get no prompt,
      // so the login has to be made here, once, before anything is submitted.
      const string root = ServerList::sshRootOf(urls[i].toString());
      if (root.empty() || !done.insert(root).second) continue;
      if (ServerList::loginFor(root).empty()) {
        tellRefusal("Not launched: choose Connect for " + root + " in the Servers menu first.");
        return true;
      }
      continue;
    }
    if (urls[i].getProtocol().find("http") != 0) continue;
    const string ref = urls[i].getRef();
    if (!ServerList::isAdded(ref) || !done.insert(ref).second) continue;
    if (!ServerList::loginFor(ref).empty() &&
        !AuthCache::getCache().getAuthentication(ref, ServerList::loginFor(ref),
                                                 "", 1)) {
      ServerList::setLogin(ref, "");
    }
    if (ServerList::loginFor(ref).empty()) {
      tellRefusal("Not launched: the login for the server " + ref +
                  " is not connected. Choose Connect in the Servers menu first.");
      return true;
    }
  }
  return false;
}


/**
 *
 */
void CalcMgr::progressNotice(ProgressEvent& event)
{
  event.m_stop = false;
}


/**
 * Save current settings to the preference files.
 */
void CalcMgr::saveSettings()
{
  string tmp = Ecce::realUserPrefPath();
  tmp += "/OrganizerHistory";
  EcceURL url = tmp;
  p_hlist->save(url);

  Preferences prefs("Organizer");

  // Hosted: the MainFrame saves the window's rectangle under the same prefix.
  if (!p_wasHosted) saveWindowSettings("Organizer", prefs, true);

  prefs.setInt("Organizer.TreeWidth",
               (int)(p_splitterWindow->GetSashPosition() /
                     ewxBitmap::dpiScale() + 0.5));
  prefs.setInt("Organizer.TreeSort",
                  p_treeSort);
  prefs.setInt("Organizer.PropertyView",
                  p_projectViewId);
  prefs.setBool("Organizer.ConfirmDeletes",
                   ownMenuBar()->IsChecked(wxID_CONFIRM_DELETE));
  prefs.setBool("Organizer.ConfirmResets",
                   ownMenuBar()->IsChecked(wxID_CONFIRM_RESET));
  prefs.setBool("Organizer.Toolbar",
                   ownMenuBar()->IsChecked(wxID_SHOW_TOOLBAR));
  prefs.setBool("Organizer.RunStates",
                   ownMenuBar()->IsChecked(wxID_SHOW_RUNSTATES));
  prefs.setBool("Organizer.Legend",
                   ownMenuBar()->IsChecked(wxID_SHOW_LEGEND));
  prefs.setBool("Organizer.DeepTraverse",
                   ownMenuBar()->IsChecked(wxID_SHOW_INTERNAL));
  prefs.setBool("Organizer.HomeAsRoot",
                   ownMenuBar()->IsChecked(wxID_HOMEASROOT));
  prefs.setBool("Organizer.AskForName",
                   ownMenuBar()->IsChecked(wxID_ASKFORNAME));
  prefs.setBool("Organizer.RunDefaultTool",
                   ownMenuBar()->IsChecked(wxID_RUNDEFAULTTOOL));
  prefs.setBool("Organizer.ShowLine",
                   ownMenuBar()->IsChecked(wxID_SHOW_LINE));
  /*
    prefs.setBool("Organizer.FreezeColumns",
    ownMenuBar()->IsChecked(wxID_FIX_COLUMN));
  */
  
  prefs.saveFile();
}


/**
 * Restore settings using the saved preferences.
 */
void CalcMgr::restoreSettings()
{
  // Set default and always set width regardless of whether it was
  // overridden in prefs.
  Preferences prefs("Organizer");

  int prefTmp = 250;
  if (prefs.getInt("Organizer.TreeWidth", prefTmp))
    p_splitterWindow->SetSashPosition(ewxBitmap::scaled(prefTmp));

  p_treeSort = 0;
  if (prefs.getInt("Organizer.TreeSort", prefTmp))
    p_treeSort = prefTmp;
  ownMenuBar()->Check(wxID_SORT_TYPE + p_treeSort, true);

  if (prefs.getInt("Organizer.PropertyView", prefTmp)) {
    p_projectViewId = prefTmp;
    ownMenuBar()->Check(p_projectViewId, true);
  }

  bool choice = true;
  if (prefs.getBool("Organizer.ConfirmDeletes", choice)) {
    ownMenuBar()->Check(wxID_CONFIRM_DELETE, choice);
  }

  if (prefs.getBool("Organizer.ConfirmResets", choice)) {
    ownMenuBar()->Check(wxID_CONFIRM_RESET, choice);
    // @todo Action here
  }

  if (prefs.getBool("Organizer.Toolbar", choice)) {
    ownMenuBar()->Check(wxID_SHOW_TOOLBAR, choice);
    p_toolBar->Show(choice);
  }

  if (prefs.getBool("Organizer.RunStates", choice)) {
    ownMenuBar()->Check(wxID_SHOW_RUNSTATES, choice);
  }

  if (prefs.getBool("Organizer.Legend", choice)) {
    ownMenuBar()->Check(wxID_SHOW_LEGEND, choice);
    p_legend->Show(choice);
  }

  if (prefs.getBool("Organizer.DeepTraverse", choice)) {
    ownMenuBar()->Check(wxID_SHOW_INTERNAL, choice);
    Resource::setHideInternal(!choice);
  }

  if (prefs.getBool("Organizer.HomeAsRoot", choice)) {
    ownMenuBar()->Check(wxID_HOMEASROOT, choice);
  }

  if (prefs.getBool("Organizer.AskForName", choice)) {
    ownMenuBar()->Check(wxID_ASKFORNAME, choice);
  }

  if (prefs.getBool("Organizer.RunDefaultTool", choice)) {
    ownMenuBar()->Check(wxID_RUNDEFAULTTOOL, choice);
  }

  if (prefs.getBool("Organizer.ShowLine", choice)) {
    ownMenuBar()->Check(wxID_SHOW_LINE, choice);
  }

  /* @todo Do we still have this?
     if (prefs.getBool("Organizer.FreezeColumns", choice)) {
     ownMenuBar()->Check(wxID_FIX_COLUMN, choice);
     // @todo Action here
     }
  */

  setTreeStyle();

  int savedWidth = -1;
  const bool sized = prefs.getInt("Organizer.Width", savedWidth) &&
                     savedWidth > 0;
  restoreWindowSettings("Organizer", prefs, true);
  if (!sized) {
    // A fresh profile has no size; the sizers' minimum (500x400) clips the
    // summary pane, so start at a share of the display instead; at least
    // what an editor tab needs beside its Launch column (#1143).
    int idx = wxDisplay::GetFromWindow(this);
    wxRect area = wxDisplay((unsigned)(idx == wxNOT_FOUND ? 0 : idx))
                    .GetClientArea();
    int w = std::max(ewxBitmap::scaled(1000),
                     std::min(ewxBitmap::scaled(1100), area.width * 60 / 100));
    int h = std::max(ewxBitmap::scaled(600),
                     std::min(ewxBitmap::scaled(800), area.height * 80 / 100));
    SetSize(std::min(w, area.width), std::min(h, area.height));
    Centre();
  }

  string tmp = Ecce::realUserPrefPath();
  tmp += "/OrganizerHistory";
  EcceURL url = tmp;
  p_hlist->load(url);
}


/**
 * Setup the context panel using the selected node in the treectrl
 */
void CalcMgr::setContextPanel()
{
  WxResourceTreeItemData * newNode = p_treeCtrl->getSelection();
  
  //  cerr << "\nEnter setContextPanel of: " << newNode->getName() << endl;

  p_splitterWindow->SetAutoLayout(false);

  if (newNode == p_panelNode) {
    p_contextPanel->refresh();
  }
  else {
    ContextPanelInterface * contextPanel =
      ContextPanelFactory::createContextPanel(this, newNode, p_splitterWindow);

    wxWindow * rightPanel = p_splitterWindow->GetWindow2();
    
    p_splitterWindow->ReplaceWindow(rightPanel, contextPanel->getWidget());
    
    if (p_contextPanel)
      delete p_contextPanel;
    else
      rightPanel->Destroy();

    p_contextPanel = contextPanel;
    p_panelNode = newNode;

    // automatic job monitoring check
    // Check a single job if the selection is a calculation/task, otherwise
    // iterate over all children of the selected container
    if (newNode->getResource()->hasAccess()) {
      if (dynamic_cast<TaskJob*>(newNode)) {
        string message;
        (void)checkSingleJob(newNode->getResource(), message);
      } else
        checkNodeJobs(newNode);
    }
  }

  // This will fix a scroll issue. Without it the minsize of the
  // SessionProjectContextPanel is not correct.
  p_contextPanel->getWidget()->SetMinSize(wxSize(1, 1));

  p_splitterWindow->SetAutoLayout(true);

  Layout();

  // With the Organizer in a tab, a new desk panel could stay unsized (an
  // empty desk) until the window lost and regained focus, after a tool tab
  // had closed (#1237). Size it again once GTK has allocated the splitter,
  // and report a desk still smaller than its pane.
  wxWeakRef<wxWindow> desk(p_contextPanel->getWidget());
  CallAfter([this, desk]() {
    if (!desk || !p_splitterWindow) return;
    p_splitterWindow->SizeWindows();
    desk->Layout();
    // A desk built while the window was minimized has no GTK allocation
    // yet; give it one now rather than wait for an idle pass (#1339).
    ToolTabs::allocate(p_splitterWindow);
    desk->Refresh();
    const wxSize d = desk->GetSize(), sp = p_splitterWindow->GetClientSize();
    if (d.x < sp.x / 4 || d.y < sp.y / 2 || !desk->IsShownOnScreen()) {
      // Which window above the desk is hidden; one hidden although its tab
      // is the selected one kept a new desk panel unmapped until a focus
      // change (#1237): show it. A page of an unselected tab stays hidden.
      wxWindow *hidden = 0;
      const string chain = deskChain(desk, &hidden);
      // The tab strip, not the notebook's selection, says which page the
      // user sees: after a tool tab closed the selection could name another
      // page while the strip still showed the Organizer's (#1237).
      bool unselected = false;
      string book;
      if (hidden)
        if (wxAuiNotebook *nb = wxDynamicCast(hidden->GetParent(), wxAuiNotebook)) {
          wxAuiTabCtrl *ctrl = 0;
          int pos = -1;
          const bool found = nb->FindTab(hidden, &ctrl, &pos);
          unselected = found && ctrl && ctrl->GetActivePage() != pos;
          book = " book: sel=" + std::to_string(nb->GetSelection()) +
                 " page=" + std::to_string(nb->GetPageIndex(hidden)) +
                 " pages=" + std::to_string(nb->GetPageCount()) +
                 " strip=" + std::to_string(pos) + "/" +
                 std::to_string(ctrl ? ctrl->GetActivePage() : -9);
        }
      if (getenv("ECCE_DIAG"))
        std::cerr << "ORGANIZER: desk panel " << d.x << "x" << d.y
                  << " shown=" << desk->IsShownOnScreen() << " in splitter "
                  << sp.x << "x" << sp.y << " sash=" << p_splitterWindow->GetSashPosition()
                  << " chain:" << chain << book
                  << (hidden && !unselected ? " -> shown again" : "") << std::endl;
      if (hidden && !unselected && !hidden->IsTopLevel()) {
        // Bring the notebook's selection back to the page on view, so the
        // next tab change hides and shows the right pages.
        if (wxAuiNotebook *nb = wxDynamicCast(hidden->GetParent(), wxAuiNotebook)) {
          const int idx = nb->GetPageIndex(hidden);
          if (idx != wxNOT_FOUND && idx != nb->GetSelection()) nb->SetSelection(idx);
        }
        hidden->Show(true);
        hidden->GetParent()->Layout();
        desk->Refresh();
      }
    }
  });

  //  cerr << "\nLeave setContextPanel of: " << p_panelNode->getName() << endl;

  /*
    Layout();
    p_splitterWindow->Layout();
    p_scrollWindow->Layout();
    p_scrollWindow->SetSizer(p_contextSizer);

    p_contextSizer->Detach(0);
  
    if (p_contextPanel) delete p_contextPanel;
  
    p_contextPanel = ContextPanelFactory::createContextPanel(this,
    itemData,
    p_scrollWindow);
  
    p_contextSizer->Add(p_contextPanel->getWidget(), 1, wxGROW, 0);
    p_contextPanel->getWidget()->Layout();
    p_contextPanel->getWidget()->Fit();
  
    p_scrollWindow->SetVirtualSize(p_contextPanel->getWidget()->GetSize());
    p_contextSizer->Layout();
    cerr << "Panel size\n"
    << p_contextPanel->getWidget()->GetSize().GetWidth() << "\t"
    << p_contextPanel->getWidget()->GetSize().GetHeight() << "\n";
    cerr << "Scroll Window size\n"
    << p_scrollWindow->GetSize().GetWidth() << "\t"
    << p_scrollWindow->GetSize().GetHeight() << "\n";
    cerr << "Scroll Window client size\n"
    << p_scrollWindow->GetClientSize().GetWidth() << "\t"
    << p_scrollWindow->GetClientSize().GetHeight() << "\n";
    p_scrollWindow->SetAutoLayout(true);
    p_scrollWindow->Layout();
  */
}


/**
 * Add a server to the tree, used by CalcMgrApp::msgDataServerMCB
 */
void CalcMgr::addRoot(const string& name, const string& url)
{
  p_treeCtrl->addRoot(name, url);
}


// All event handling functions


/*!
 * wxEVT_CONTEXT_MENU event handler for ID_FRAME
 */
//  The frame gets the right click of every child: only one from the tree
//  is about the tree's selection.  One from the project table is about its
//  rows, even a single row (the Run submenu was missing for one row).
void CalcMgr::menuSource(wxWindow *source)
{
  bool fromTree = false;
  for (wxWindow *w = source; w; w = w->GetParent())
    if (w == p_treeCtrl) { fromTree = true; break; }
  if (!fromTree && p_contextPanel && !p_contextPanel->getSelections().empty())
    p_focusOnTree = false;
  p_popupOnTree = fromTree;
}


void CalcMgr::OnContextMenu( wxContextMenuEvent& event )
{
  wxMenu menu;
  menuSource(dynamic_cast<wxWindow*>(event.GetEventObject()));
  {
    WxResourceTreeItemData *sel = dynamic_cast<WxResourceTreeItemData*>(
        p_treeCtrl->GetItemData(p_treeCtrl->GetSelection()));
    // A server root (only roots carry serverRef) gets Connect/Disconnect
    // first.  A connected one is also a folder with a resource, so its
    // folder items follow; testing for no resource hid the server items
    // on every connected root (#1221).
    if (p_popupOnTree && sel && rememberedServer(sel->serverRef())) {
      serverRootMenu(menu, sel->serverRef());
      if (!sel->getResource()) {
        p_uiBusy++; ewxPopupMenu(this, menu); p_uiBusy--;
        p_popupOnTree = false;
        return;
      }
      menu.AppendSeparator();
    }
  }
  menuSource(dynamic_cast<wxWindow*>(event.GetEventObject()));
  string error = guarded([&]() {
    getContextMenu(menu);
    const size_t n = menu.GetMenuItemCount();
    if (n && menu.FindItemByPosition(n - 1)->IsSeparator())
      menu.Destroy(menu.FindItemByPosition(n - 1));
    p_uiBusy++; ewxPopupMenu(this, menu); p_uiBusy--;
  });
  p_popupOnTree = false;
  if (!error.empty())
    setMessage("The menu could not be made: " + error, WxFeedback::ERROR);
  /*
  wxPoint pt = event.GetPosition();
  
  if (p_treeCtrl->GetRect().Contains(p_treeCtrl->ScreenToClient(pt))) {
    wxTreeItemId item = p_treeCtrl->GetSelection();
    //  if ( !HasFlag(wxTR_MULTIPLE) ) item = GetSelection();
    
    // check if event was generated by keyboard (MSW-specific?)
    if ( pt.x == -1 && pt.y == -1 ) { //(this is how MSW indicates it)
      // attempt to guess where to show the menu
      if ( item.IsOk() ) {
        // if an item was clicked, show menu to the right of it
        wxRect rect;
        p_treeCtrl->GetBoundingRect(item, rect, true);
        pt = wxPoint(rect.GetRight(), rect.GetTop());
      }
      else {
        pt = wxPoint(0, 0);
      }
    }
    else {                // event was generated by mouse, use supplied coords
      pt = ScreenToClient(pt);
    }
    wxMenu menu;
    getContextMenu(menu);
    p_popupOnTree = true;
    PopupMenu(&menu, pt);
    p_popupOnTree = false;
  }
  */
}


// Menu event handling functions
/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_MENU_HELP
 */
void CalcMgr::OnHelpClick( wxCommandEvent& event )
{
  WxHelpViewer::showKey("Organizer");
}


void CalcMgr::OnRunningCodesClick( wxCommandEvent& event )
{
  WxHelpViewer::showKey("RunningCodes");
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_MENU_SUPPORT
 */
void CalcMgr::OnMenuSupportClick( wxCommandEvent& event )
{
  BrowserHelp help;
  help.showFeedbackPage();
}


/*!
 * wxEVT_CLOSE_WINDOW event handler for ID_FRAME
 */
void CalcMgr::OnCloseWindow( wxCloseEvent& event )
{
  //  Closing the window with the title-bar X must do what File > Quit
  //  does. It used to just Destroy(), which was survivable while the
  //  Gateway had a window of its own -- you still had something on
  //  screen and an obvious way out. With the Gateway hidden (#93) that
  //  left an invisible process still owning the session: the terminal
  //  never came back and the services kept running, with nothing left
  //  to stop them from. Reported live 2026-09-22.
  //
  //  Shares confirmAndQuit() with the menu path rather than duplicating
  //  the dialog, so the two cannot drift apart -- and vetoes the close
  //  if the user cancels, which a menu Quit has no need to do.
  if (!confirmAndQuit()) {
    event.Veto();
    return;
  }
  event.Skip();
}


/*!
 * Open a Builder with nothing loaded, i.e. start a new molecular
 * structure (issue #93).
 *
 * This is the one Gateway launcher icon with no other way in. The rest
 * are covered: Organizer is self-referential, Machine Browser, Machine
 * Registration and the Periodic Table are on the Tools menu, and Viewer
 * with nothing loaded is not useful because viewing happens from a
 * selected calculation, which already works.
 *
 * forceNew is 1 deliberately: without it an already-open Builder is
 * raised instead, so a second "New Structure" would silently do nothing
 * to the structure you are working on.
 */
void CalcMgr::OnNewStructureClick( wxCommandEvent& event )
{
  startApp("Builder", 1, "");
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_EXIT
 *
 * Issue #97: plain Quit only ever closed the GUI client. The background
 * services (JMS broker, data server) are deliberately left running -- they
 * persist across app launches so you do not pay startup cost every time --
 * but there was no way to also stop them from the Organizer, only from the
 * Gateway window, which #93 is removing. Offer it as a third button on the
 * confirm dialog, matching Gateway::exitGateway() exactly so the behaviour
 * does not depend on which window you quit from.
 */
/**
 * Ask, then quit. Returns false if the user cancelled, so the caller
 * handling a close EVENT can veto it -- a menu Quit has nothing to veto,
 * but the title-bar X does, and without that a cancelled quit closed the
 * window anyway.
 */
/**
 * Whether the Quit dialog offers Quit and Stop Server. inUse is set when
 * it is withheld only because another session or a job still uses the
 * services.
 */
static bool offerStopServer(bool& inUse)
{
  bool canStop = !getenv("ECCE_REMOTE_SERVER") && LocalData::dir().empty();
  inUse = canStop && !SessionLease::othersUsingServices().empty();
  return canStop && !inUse;
}


// Tools obey ecce_quit only from the gateway's name.
bool CalcMgr::publishGatewayQuit()
{
  JMSPublisher pub(GATEWAY);
  JMSMessage *msg = pub.newMessage();
  bool sent = pub.publish("ecce_quit", *msg);
  delete msg;
  return sent;
}


// #1291: one stderr line per quit decision, always on, whichever route
// reached it (File > Quit, Ctrl-Q, `menu exit`, OnCloseWindow, the host's
// close handler, the retry timer).  The unasked quit cannot be reproduced
// on demand, so the line must already be there when it happens.  Remove
// once the cause is known.
bool CalcMgr::confirmAndQuit()
{
  const bool confirmed = p_quitConfirmed, asking = p_quitAsking;
  const std::string tab = MainFrame::selectedTabName();   // before teardown
  const bool ok = confirmAndQuitImpl();
  const char *outcome = !ok ? "refused"
                      : confirmed ? "quit-without-asking"
                      : "asked-and-accepted";
  MainFrame::closeLog("route=confirmAndQuit quit_confirmed=%d "
          "asking=%d tab=\"%s\" outcome=%s", confirmed, asking,
          tab.c_str(), outcome);
  return ok;
}


bool CalcMgr::confirmAndQuitImpl()
{
  // A second close while the dialog is open runs the dialog's own event
  // loop again; the frame's deletion then ends in that nested loop and
  // destroys the first dialog, a stack object, as a child (#291). A close
  // after the answer has nothing left to ask.
  if (p_quitAsking) return false;
  if (p_quitConfirmed) return true;
  if (p_quitRetry && p_quitRetry->IsRunning()) return false;   // decided already
  if (ToolTabs::closingTool()) return false;
  if (p_batch) {
    //  Quitting would leave calculations half submitted.
    ewxMessageDialog busy(this, "Launch Selected is still submitting "
        "calculations. Quit when it has finished, or press Stop in its window.",
        "Quit ECCE", wxOK | wxICON_INFORMATION, wxDefaultPosition);
    busy.ShowModal();
    return false;
  }

  // #190: under a central server (ECCE_REMOTE_SERVER) this client's own
  // ecce-dataserver-stop/ecce-gateway-stop can't reach the server's
  // services anyway (different account) -- offering the button is just
  // misleading, so don't.
  // Local data mode has no data server to stop; plain Quit already ends
  // the session and the reaper stops the per-user broker.
  // Another session of this account, or a job, still uses the services
  // (#233); the scripts refuse then too, this only says so up front.
  bool inUse = false;
  bool canStop = offerStopServer(inUse);
  string question = "Do you really want to quit?";
  if (inUse)
    question += "\n\nThe data server and message broker stay running: "
                "another ECCE session or a job of yours still uses them.";
  ewxMessageDialog dlg(this, question, "Quit ECCE",
                       wxOK|wxCANCEL|wxICON_QUESTION, wxDefaultPosition);
  dlg.SetButtonLabel(wxID_OK, "Quit");
  if (canStop)
    dlg.AddButton(ID_ORGANIZER_QUIT_STOP_SERVER, "Quit and Stop Server");
  p_quitAsking = true;
  int result = dlg.ShowModal();
  p_quitAsking = false;

  if (result == wxID_CANCEL)
    return false;
  return finishQuit(result);
}


static bool s_viaRetry = false;   // #1291: finishQuit run by the retry timer


bool CalcMgr::finishQuit(int result)
{
  // Tool windows in this process (#983) ask about their own unsaved work;
  // one that stays open cancels the Quit.
  if (!InProcessTools::closeAll(false)) {
    // Not a refusal: a tab whose close was under way (it yields) turned the
    // request down. Finish once that close has returned, never under it.
    if (InProcessTools::closing()) {
      if (getenv("ECCE_TEST_ORGANIZER"))
        cerr << "ECCE_TEST_ORGANIZER: quit waits for a tool's close" << endl;
      MainFrame::closeLog("route=finishQuit quit_confirmed=%d "
              "asking=%d tab=\"%s\" outcome=deferred-tool-closing "
              "answer=%d", p_quitConfirmed, p_quitAsking,
              MainFrame::selectedTabName().c_str(), result);
      p_quitAnswer = result;
      if (!p_quitRetry) {
        p_quitRetry = new wxTimer();
        p_quitRetry->Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
          if (InProcessTools::closing()) return;
          p_quitRetry->Stop();
          s_viaRetry = true;
          finishQuit(p_quitAnswer);
          s_viaRetry = false;
        });
      }
      p_quitRetry->Start(100);
    }
    return false;
  }

  if (s_viaRetry)
    MainFrame::closeLog("route=finishQuit quit_confirmed=%d "
            "asking=%d tab=\"%s\" outcome=quit-via-retry-timer answer=%d",
            p_quitConfirmed, p_quitAsking,
            MainFrame::selectedTabName().c_str(), result);
  p_quitConfirmed = true;
  // Hosted: the Organizer's frame goes before the window that holds it.
  if (MainFrame *host = MainFrame::instance()) host->shutdown();
  else Destroy();
  // Only the Organizer that hosts the session's broker (Windows, local)
  // has no gateway to end the separate tools; without this the broker
  // lingers while they stay connected (#1106). On macOS Quit ends the
  // application, so its separate tools go too (#1120); Linux keeps them.
#ifdef __APPLE__
  publishGatewayQuit();
#else
  if (MqttBroker::hostsSession()) publishGatewayQuit();
#endif
  if (getenv("ECCE_TEST_ORGANIZER")) {
    // Test hook (#983): a top-level window still alive 3 s after Quit keeps
    // the process running; name them.
    wxTimer *left = new wxTimer(wxTheApp);
    wxTheApp->Bind(wxEVT_TIMER, [](wxTimerEvent&) {
      string names;
      for (wxWindow *w : wxTopLevelWindows)
        names += string(" ") +
                 wxString(w->GetClassInfo()->GetClassName()).utf8_str().data() +
                 "/" + string(w->GetLabel().utf8_str()) +
                 (w->GetParent() ? "(child)" : "");
      cerr << "ECCE_TEST_ORGANIZER: left after quit:" << names << endl;
    }, left->GetId());
    left->StartOnce(3000);
  }

  if (result == ID_ORGANIZER_QUIT_STOP_SERVER) {
    // After Destroy(), which schedules teardown asynchronously rather
    // than freeing `this`, so running more code here is safe -- and this
    // order lets our own JMS disconnect happen while the broker is still
    // up instead of racing it. Same sequencing as the Gateway's.
    //
    // DATA SERVER FIRST, gateway second. ecce-gateway-stop now also
    // stops the gateway application, which is the process the user's
    // `ecce` command is still waiting on -- so the shell prompt returns
    // the moment it dies. With the old order the data server's
    // "stopped data server (pid ...)" line arrived AFTER the prompt had
    // been printed, which reads as a terminal that never came back.
    // Reported live 2026-09-22: "stops the data server, but does not
    // release the terminal". It had in fact returned; the output simply
    // raced it.
    //
    // The session is over, so the shared data server credential goes
    // with it. ecce-gateway-stop removes the file too; doing it here as
    // well means it is gone even if that script is not on PATH or
    // resolves the session key differently than this process did.
    AuthCache::sessionClear();
    // A local-mode session started no data server; one running belongs to
    // a server-mode session elsewhere and is not ours to stop.
#ifndef _WIN32
    // On Windows "ecce-broker-win watch" (ecce.cmd) stops the session's
    // broker after the last window; these sh scripts cannot run in cmd.exe.
    if (LocalData::dir().empty()) (void)system("ecce-dataserver-stop --if-unused");
    (void)system("ecce-gateway-stop");
#endif
  }

  return true;
}


void CalcMgr::OnExitClick( wxCommandEvent& event )
{
  if (confirmAndQuit()) {
    event.Skip();
  }
}


/*!
 * Should save it off to pref
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_SHOW_TOOLBAR
 */
void CalcMgr::OnShowToolbarClick( wxCommandEvent& event )
{

  p_toolBar->Show(event.IsChecked());
  p_topSizer->Layout();
}


/*!
 * Should save it off to pref
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_SHOW_LEGEND
 */
void CalcMgr::OnShowLegendClick( wxCommandEvent& event )
{
  startDisabler();

  p_legend->Show(event.IsChecked());
  p_topSizer->Layout();

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_SHOW_INTERNAL
 */
void CalcMgr::OnShowInternalClick( wxCommandEvent& event )
{
  startDisabler();

  Resource::setHideInternal(!ownMenuBar()->IsChecked(wxID_SHOW_INTERNAL));
  p_treeCtrl->initialize(p_hlist,
                         ownMenuBar()->IsChecked(wxID_HOMEASROOT),
                         ownMenuBar()->IsChecked(wxID_SHOW_RUNSTATES),
                         p_treeSort);
  p_treeCtrl->mountEDSIProviders();
  p_treeCtrl->mountServerList(p_serverListEditor);
  syncServerRoots();

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_SHOW_RUNSTATES
 */
void CalcMgr::OnShowRunstatesClick( wxCommandEvent& event )
{
  startDisabler();

  p_treeCtrl->initialize(p_hlist,
                         ownMenuBar()->IsChecked(wxID_HOMEASROOT),
                         ownMenuBar()->IsChecked(wxID_SHOW_RUNSTATES),
                         p_treeSort);
  p_treeCtrl->mountEDSIProviders();
  p_treeCtrl->mountServerList(p_serverListEditor);
  syncServerRoots();

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_SHOW_LINE
 */
void CalcMgr::OnShowLineClick( wxCommandEvent& event )
{
  startDisabler();

  setTreeStyle();

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_SORT
 */
void CalcMgr::OnSortTreeClick( wxCommandEvent& event )
{
  startDisabler();

  p_treeSort = event.GetId() - wxID_SORT_TYPE;
  p_treeCtrl->setTreeSort(p_treeSort);

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_ADD_BOOKMARK
 */
void CalcMgr::OnAddBookmarkClick( wxCommandEvent& event )
{
  startDisabler();

  EcceURL url =  p_treeCtrl->getSelection()->getUrl();

  EDSIServerCentral servers;
  string name = servers.mapURLtoName(url);

  string urlstr = url.toString();

  p_bookmarkEditor->addBookmark(name, urlstr);

  updateBookmarkMenu();

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_MANAGE_BOOKMARK
 */
void CalcMgr::OnManageBookmarkClick( wxCommandEvent& event )
{
  p_bookmarkEditor->updateListBox();
  p_bookmarkEditor->ShowModal();

  updateBookmarkMenu();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_TEST_SUITE
 */
void CalcMgr::OnTestSuiteClick( wxCommandEvent& event )
{
  startDisabler();

  setMessage("Please be patient.  Generating test suites is a very "
             "time-intensive operation...", WxFeedback::INFO);

  getSelection();

  vector<EcceURL>::iterator itor = p_currentSelection.begin();
  for (; itor != p_currentSelection.end(); itor++) {
    createTestSuite(findNode(*itor, false, true));
  }

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_VIEW_PROPERTY
 */
void CalcMgr::OnViewPropertyClick( wxCommandEvent& event )
{
  // ##REAL BEGIN
  getSelection();

  vector<EcceURL>::iterator itor = p_currentSelection.begin();
  for (; itor != p_currentSelection.end(); itor++) {
    viewProperties(findNode((*itor), false, true));
  }
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_ANNOTATION
 */
void CalcMgr::OnAnnotationClick( wxCommandEvent& event )
{
  startDisabler();

  startPropertyEdit("annotation");

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_ADD_SERVER
 */
void CalcMgr::OnAddServerClick( wxCommandEvent& event )
{
  startDisabler();

  p_serverListEditor->updateListBox();
  p_serverListEditor->ShowModal();

  p_treeCtrl->initialize(p_hlist,
                         ownMenuBar()->IsChecked(wxID_HOMEASROOT),
                         ownMenuBar()->IsChecked(wxID_SHOW_RUNSTATES),
                         p_treeSort);
  p_treeCtrl->mountEDSIProviders();
  p_treeCtrl->mountServerList(p_serverListEditor);
  syncServerRoots();

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_HOMEASROOT
 */
void CalcMgr::OnHomeasrootClick( wxCommandEvent& event )
{
  startDisabler();

  p_treeCtrl->initialize(p_hlist,
                         ownMenuBar()->IsChecked(wxID_HOMEASROOT),
                         ownMenuBar()->IsChecked(wxID_SHOW_RUNSTATES),
                         p_treeSort);
  p_treeCtrl->mountEDSIProviders();
  p_treeCtrl->mountServerList(p_serverListEditor);
  syncServerRoots();

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_CHANGE_ACCESS
 */
void CalcMgr::OnChangeAccessClick( wxCommandEvent& event )
{
  if(p_accessControlDialog == (WxAccessControl*)0) {
    p_accessControlDialog = new WxAccessControl(this);
  }
  p_accessControlDialog->Show(true);
  updateAccessCtrlDlg();
  p_accessControlDialog->Raise();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_CONFIGURE_NWFS_ARCHIVE
 */
void CalcMgr::OnConfigureNwfsArchiveClick( wxCommandEvent& event )
{
  if(p_nwfs == (WxConfigureNwfsArchive*)0) {
    p_nwfs = new WxConfigureNwfsArchive(this);
  }
  p_nwfs->Show(true);
  updateFindDlg();
  p_nwfs->Raise();
//  if(p_accessControlDialog == (WxAccessControl*)0) {
//    p_accessControlDialog = new WxAccessControl(this);
//  }
//  p_accessControlDialog->Show(true);
//  updateAccessCtrlDlg();
//  p_accessControlDialog->Raise();
}


/**
 * True where a New menu takes a separator before type i: the group of its
 * <ListPlace> is not that of the type before it.
 */
static bool newMenuBreak(const vector<ResourceType *> & types, size_t i)
{
  return i > 0 && types[i]->getListPlace("new").rank() !=
                      types[i - 1]->getListPlace("new").rank();
}


/**
 * The item, or its nearest ancestor, whose type can contain resType (any
 * type when resType is 0); 0 if none. A calculation holds nothing, so New
 * with one selected means "next to it", in its project.
 */
WxResourceTreeItemData * CalcMgr::nearestContainer(
    WxResourceTreeItemData * node, ResourceType * resType)
{
  while (node) {
    if (node->getResource() && node->getResource()->getDescriptor()) {
      vector<ResourceType *> c =
          node->getResource()->getDescriptor()->getContains();
      if (resType == 0 && !c.empty()) return node;
      for (size_t i = 0; i < c.size(); i++) if (c[i] == resType) return node;
    }
    WxResourceTreeItemData * up = p_treeCtrl->getParent(node);
    if (up == node) break;
    node = up;
  }
  return 0;
}


/**
 * The outermost folder above node that can hold a resType: the user's home on
 * a server, else the top of the tree.
 */
WxResourceTreeItemData * CalcMgr::topContainer(
    WxResourceTreeItemData * node, ResourceType * resType)
{
  EDSIServerCentral central;
  const EcceURL home = central.getDefaultUserHome();
  WxResourceTreeItemData *top = 0;
  while ((node = nearestContainer(node, resType))) {
    top = node;
    if (node->getUrl() == home) break;
    WxResourceTreeItemData *up = p_treeCtrl->getParent(node);
    if (up == node) break;
    node = up;
  }
  return top;
}


/**
 * The last entry of every New list that hides codes: the count is in the
 * label so a hidden code is never mistaken for a missing one (#1049).
 */
void CalcMgr::appendMoreCodes( wxMenu& menu )
{
  const int hidden = CodeChoice::hiddenCount();
  if (hidden <= 0) return;
  menu.AppendSeparator();
  wxMenuItem *more = menu.Append(wxID_MORE_CODES,
      wxString::FromUTF8(CodeChoice::moreLabel(hidden).c_str()),
      wxString::FromUTF8(CodeChoice::moreTip(hidden).c_str()));
  (void)more;
}


void CalcMgr::OnMoreCodesClick( wxCommandEvent& event )
{
  if (p_prefs == (GlobalPrefs*)0)
    p_prefs = new GlobalPrefs(winParent());
  onHost(p_prefs);
  p_prefs->showCodesPage(true);
  p_prefs->Show(true);
  p_prefs->Raise();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for all ID_RESOURCE
 */
void CalcMgr::OnNewResourceClick( wxCommandEvent& event )
{
  ResourceType * resType = ResourceDescriptor::getResourceDescriptor().
    getResourceType(event.GetId());
  // Made from the user's files, so New asks for them, not for a name.
  if (resType && resType->getName() == "gromacs_md_run") {
    OnNewGromacsRunClick(event);
    return;
  }
  if (resType && resType->getName() == "vina_es") {
    OnNewDockingClick(event);
    return;
  }
  startDisabler();

  // The nearest ancestor of the selection (or the selection itself) that
  // can contain this type, else the user's home.
  WxResourceTreeItemData * parent = nearestContainer(
      p_treeCtrl->getSelection(), resType);
  if (!parent) {
    EDSIServerCentral central;
    parent = findNode(central.getDefaultUserHome(), true, true);
  }
  createResource(resType, parent);

  stopDisabler();
}


// New > Docking (Vina) (#1298): receptor and ligand from the project, then the Builder.
void CalcMgr::OnNewDockingClick( wxCommandEvent& event )
{
  ResourceType *rt = ResourceDescriptor::getResourceDescriptor().getResourceType(event.GetId());
  WxResourceTreeItemData *sel = p_treeCtrl->getSelection();
  WxResourceTreeItemData *parent = nearestContainer(sel, rt);
  if (!parent) return;
  const bool selIsStructure = sel && sel != parent;
  runDockSetup(parent, selIsStructure ? sel->getUrl().toString() : string());
}


void CalcMgr::runDockSetup(WxResourceTreeItemData *parent, const string& preselect)
{
  DockSetupDialog dlg(this, parent->getUrl(), preselect);
  // The ECCE_TEST_ORGANIZER "docksetup" commands reach the dialog while it is modal.
  p_dockDlg = &dlg;
  const int answer = dlg.ShowModal();
  p_dockDlg = nullptr;
  if (answer != wxID_OK) {
    // Cancel has to leave the project as it was.  Open File... stores each
    // structure it opens, so trying several candidate files used to leave one
    // behind for each (#1416); the dialog takes them back, and the tree is
    // refreshed because any that would not go are still there.
    const bool stored = dlg.storedAnything();
    dlg.discardStored();
    if (stored) p_treeCtrl->refresh(parent);
    return;
  }
  DockSetupCalc::Made m = DockSetupCalc::create(dlg.folder(), dlg.calcName(),
                                                dlg.receptorUrl(), dlg.ligandUrl());
  if (!m.ok) {
    //  The dialog has closed, so a status-bar line goes unseen while the
    //  structures Open File... stored sit in the project with no calculation
    //  beside them (#1450).  They are kept -- they are the split receptor and
    //  ligand, and the next try needs them -- so the tree is refreshed too.
    setMessage("Docking set-up: " + m.why, WxFeedback::ERROR);
    //  A modal box would block the test hook, as elsewhere in this file.
    if (!getenv("ECCE_TEST_ORGANIZER")) {
      ewxMessageDialog box(this,
                           ("No docking calculation was created: " + m.why +
                            ".\n\nAny structures opened in the set-up dialog "
                            "were kept in the project.").c_str(),
                           "Docking set-up", wxOK | wxICON_EXCLAMATION);
      box.ShowModal();
    }
    if (dlg.storedAnything()) p_treeCtrl->refresh(parent);
    return;
  }
  p_treeCtrl->refresh(parent);
  setMessage(m.summary, WxFeedback::INFO);
  startApp("Builder", 0, m.url);
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for all ID_RMTASK
 */
void CalcMgr::OnRmTaskClick( wxCommandEvent& event )
{
  if (refuseDuringBatch("Run Mgmt actions")) return;
  startDisabler();

  ResourceRmTask * rmTask = ResourceDescriptor::getResourceDescriptor().
    getRmTask(event.GetId());
  wxWeakRef<CalcMgr> here(this);
  
  if        (rmTask->getName() == TAILOUTPUTFILE) {
    tailOutputFile();
  } else if (rmTask->getName() == SHELLINRUNDIR) {
    shellInRunDir();
  } else if (rmTask->getName() == MANAGEFILES) {
    manageFiles();
  } else if (rmTask->getName() == TERMINATECALC) {
    terminateCalc();
  } else if (rmTask->getName() == CHECKJOB) {
    checkJob();
  } else if (rmTask->getName() == CHECKJOBONMACHINE) {
    checkJobOnMachine();
  } else if (rmTask->getName() == RECONNECTJOB) {
    reconnectJob();
  } else if (rmTask->getName() == FORCEFAIL) {
    forceFail();
  } else if (rmTask->getName() == RESETFORRERUN) {
    resetForRerun();
  } else if (rmTask->getName() == RESETFORRESTART) {
    resetForRestart();
  } else if (rmTask->getName() == RESETCOMPLETED) {
    resetCompleted();
  } else if (rmTask->getName() == RESETINCOMPLETE) {
    resetIncomplete();
  } else if (rmTask->getName() == RESETIMPORTED) {
    resetImported();
  } else if (rmTask->getName() == RESETKILLED) {
    resetKilled();
  } else if (rmTask->getName() == MARKREVIEWED) {
    markReviewed();
  } else if (rmTask->getName() == MARKUNREVIEWED) {
    markUnreviewed();
  } else if (rmTask->getName() == CLEANRUNDIR) {
    cleanRunDir();
  } else if (rmTask->getName() == VIEWRUNLOG) {
    viewRunLog();
  } else if (rmTask->getName() == VIEWOUTPUTFILE) {
    viewOutputFile();
  } else if (rmTask->getName() == VIEWINPUTFILE) {
    viewInputFile();
  }

  if (here) stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for all ID_TOOL
 */
void CalcMgr::OnToolClick( wxCommandEvent& event )
{
  startDisabler();

  ResourceTool * tool = ResourceDescriptor::getResourceDescriptor().
    getTool(event.GetId());
  //  cerr << "Clicked " << tool->getMenuItem() << endl;

  int forceNew = 0;
  InvokeParam * param = dynamic_cast<InvokeParam *>(event.GetClientObject());
  if (param)
    forceNew = param->forceNew;

  if (!getSelection() || p_currentSelection.empty()) {
    stopDisabler();
    return;
  }
  WxResourceTreeItemData *itemData =
    findNode(p_currentSelection[0], false, true);
  if (!itemData || !itemData->getResource()) {
    stopDisabler();
    return;
  }
  if (tool->getName() == LAUNCHER && p_currentSelection.size() == 1 &&
      dynamic_cast<TaskJob*>(itemData->getResource()))
    startLaunchButton(itemData->getUrl().toString());
  else
    startApp(tool->getName(), forceNew, itemData->getUrl().toString());

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for all ID_HISTORY
 */
void CalcMgr::OnHistoryClick( wxCommandEvent& event )
{
  startDisabler();

  int pos = event.GetId()-ID_HISTORY_BASE;

  findNode(p_hlist->jumpTo(pos), true, true);

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for all ID_BOOKMARK
 */
void CalcMgr::OnBookmarkClick( wxCommandEvent& event )
{
  startDisabler();

  int pos = event.GetId()-ID_BOOKMARK_BASE;

  if (!findNode(p_bookmarkEditor->getBookmarkUrl(pos), true, true)) {

    string msg = "The following URL no longer exists:\n" +
      p_bookmarkEditor->getBookmarkUrl(pos) +
      "\nDo you want to remove it from the bookmark list?";
    
    ewxMessageDialog dlg(this, msg, "Delete Bookmark?",
                         wxOK|wxCANCEL|wxICON_QUESTION, wxDefaultPosition);
    if (dlg.ShowModal() == wxID_OK) {
      p_bookmarkEditor->removeBookmark(pos);
      updateBookmarkMenu();
    }
  }

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for all ID_PROJECTVIEW
 */
void CalcMgr::OnProjectViewClick( wxCommandEvent& event )
{
  startDisabler();

  p_projectViewId = event.GetId();
  ownMenuBar()->Check(p_projectViewId, true);
  p_contextPanel->refresh();

  stopDisabler();
}



// Toolbar event handling functions

/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_HOME
 */
void CalcMgr::OnHomeClick( wxCommandEvent& event )
{
  startDisabler();

  p_treeCtrl->openHome();

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_UP
 */
void CalcMgr::OnUpClick( wxCommandEvent& event )
{
  startDisabler();

  p_treeCtrl->selectParent();

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_BACKWARD
 */
void CalcMgr::OnBackwardClick( wxCommandEvent& event )
{
  startDisabler();

  findNode(p_hlist->back(), true, true);

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_FORWARD
 */
void CalcMgr::OnForwardClick( wxCommandEvent& event )
{
  startDisabler();

  EcceURL url = p_hlist->forward();
  findNode(url, true, true);

  stopDisabler();
}


//  Holds the frame's redraws until a change is complete, then paints all
//  its children at once (the MSW thaw only invalidates).  MSW only: GTK
//  paints once per idle anyway, and GTK3 paints a frozen widget black when
//  the frame is drawn before the thaw (#523).
struct FrameHold {
  wxWindow *win;
#ifdef __WXMSW__
  explicit FrameHold(wxWindow *w) : win(w) { win->Freeze(); }
  ~FrameHold() {
    win->Thaw();
    ::RedrawWindow((HWND)win->GetHWND(), NULL, NULL,
                   RDW_UPDATENOW | RDW_ALLCHILDREN);
  }
#else
  explicit FrameHold(wxWindow *w) : win(w) {}
#endif
};


// Whether the last stored geometry has other distances than the structure the
// calculation started from.  Distances, since some programs store the trace
// in an orientation of their own.
static bool lastGeometryDiffers(PropertyTask *calc)
{
  PropTSVecTable *trace = dynamic_cast<PropTSVecTable*>(calc->getProperty("GEOMTRACE"));
  if (!trace || trace->tables() < 1) return false;
  std::unique_ptr<Fragment> frag(calc->fragment());
  if (!frag) return false;
  vector<const double*> from;
  for (int i = 0; i < (int)frag->numAtoms(); i++)
    if (!frag->atomRef(i)->isDummy()) from.push_back(frag->atomRef(i)->coordinates());
  const vector<double>& to = trace->values(ScanPoint::finalFrame(calc, trace));
  if (to.size() == 3 * frag->numAtoms() && from.size() != frag->numAtoms()) {
    from.clear();
    for (int i = 0; i < (int)frag->numAtoms(); i++)
      from.push_back(frag->atomRef(i)->coordinates());
  }
  if (from.size() * 3 != to.size()) return false;
  auto apart = [](const double *p, const double *q) {
    return std::sqrt((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) +
                     (p[2] - q[2]) * (p[2] - q[2]));
  };
  // Four reference atoms fix a structure; all pairs would be slow for a cell.
  for (size_t r = 0; r < from.size() && r < 4; r++)
    for (size_t i = r + 1; i < from.size(); i++)
      if (std::fabs(apart(from[r], from[i]) - apart(&to[3 * r], &to[3 * i])) > 0.002)
        return true;
  return false;
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_DUPLICATE
 */
void CalcMgr::OnDuplicateClick( wxCommandEvent& event )
{
  // Only the menu item asks: a command must not stop at a question.
  bool moved = false;
  string name;
  if (getSelection()) {
    WxResourceTreeItemData *sel = findNode(p_currentSelection[0], false, true);
    PropertyTask *calc = sel ? dynamic_cast<PropertyTask*>(sel->getResource()) : 0;
    moved = calc && lastGeometryDiffers(calc);
    if (moved) name = sel->getName();
  }
  if (moved && event.GetId() == wxID_DUPLICATE) {
    const int answer = askWhichStructure(name);
    if (answer == wxID_CANCEL) return;
    if (answer == wxID_NO) {
      OnDuplicate2Click(event);
      return;
    }
  }

  startDisabler();

  //  The copy is added in place and selected; on MSW every step in between
  //  (an item added, the selection moved, the panels refilled) was painted.
  FrameHold hold(this);

  // get selection
  if (getSelection()) {
    // single selection
    WxResourceTreeItemData * sel = findNode(p_currentSelection[0], false, true);
    if (dynamic_cast<TaskJob*>(sel->getResource())) {
      // it is a calculation, so duplicate it and select it in tree
      if (duplicateForRerun(sel, true)) {
        onSelectionChange(true);
        if (moved) {
          p_feedback->clearMessage();
          setMessage("The copy has the structure " + name + " started from. "
                     "Duplicate with Final Geometry takes the one it ended on.");
        }
      }
    } else {
      p_feedback->clearMessage();
      setMessage("Duplicate is only applicable to calculations.");
    }
  }

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_DUPLICATE2
 */
void CalcMgr::OnDuplicate2Click( wxCommandEvent& event )
{
  startDisabler();

  //  The copy is added in place and selected; on MSW every step in between
  //  (an item added, the selection moved, the panels refilled) was painted.
  FrameHold hold(this);

  // get selection
  if (getSelection()) {
    // single selection
    WxResourceTreeItemData * sel = findNode(p_currentSelection[0], false, true);
    if (dynamic_cast<TaskJob*>(sel->getResource())) {
      const string noTs = bandWithoutTs(dynamic_cast<PropertyTask*>(sel->getResource()));
      if (!noTs.empty()) {
        p_feedback->clearMessage();
        setMessage("Nothing was copied: " + noTs + ".", WxFeedback::WARNING);
        stopDisabler();
        return;
      }
      // it is a calculation, so duplicate it and select it in tree
      WxResourceTreeItemData *dup = 0;
      dup = duplicate(sel, true);
      if (dup) {
        // duplicate was successful, now reset with last geom
        resetWithLastGeom(dup);
        // some props changed, so we need to update the panel.  However, the 
        // state also changed so we also need to update the menubar's dynamic 
        // menus.
        // 08/07/06 Lisong: Since CalcMgr is listening to itself for pool state
        //                  change messages, wonder if this refresh is still
        //                  necessary or not.
        onSelectionChange(true);
      }
    } else {
      p_feedback->clearMessage();
      setMessage("Duplicate is only applicable to calculations.");
    }
  }

  stopDisabler();
}


/*!
 * Run Mgmt > Launch Selected: the calculations selected in the tree or the
 * project table, each with the launch settings it already stores.
 */
void CalcMgr::OnLaunchSelectedClick( wxCommandEvent& event )
{
  if (refuseDuringBatch("Launch Selected")) return;
  launchSelected(launchSelection(), true);
}


// The menu can fire while the focus flag still points at the tree, which
// getSelection() then answers with the one tree item; several selected table
// rows are what the user means by "selected".
vector<EcceURL> CalcMgr::launchSelection()
{
  if (p_contextPanel) {
    vector<EcceURL> rows = p_contextPanel->getSelections();
    if (rows.size() > 1) return rows;
  }
  getSelection();
  return p_currentSelection;
}


void CalcMgr::launchSelected(const vector<EcceURL>& urls, bool interactive,
                             string *outcome, const string& shot,
                             const LaunchBatch::Target& initial)
{
  if (refuseAddedLaunch(urls)) {
    if (outcome) *outcome = "refused";
    return;
  }
  // A calculation made by another process (ecce-* tools, scripts) is not in
  // a folder the tree has already listed. Re-read first, in a pass of its
  // own: a refresh frees the Resources below it, so no TaskJob is held yet.
  for (size_t i = 0; i < urls.size(); i++)
    if (!findNode(urls[i], false, true)) findNodeFresh(urls[i], false);
  vector<TaskJob*> tasks;
  for (size_t i = 0; i < urls.size(); i++) {
    // Not openWhenFound: that selects the node, which replaces the
    // workflow view a launch from it was started in (#902).
    WxResourceTreeItemData *item = findNode(urls[i], false, true);
    TaskJob *task = item ? dynamic_cast<TaskJob*>(item->getResource()) : 0;
    if (task) tasks.push_back(task);
  }
  if (tasks.empty()) {
    if (outcome) *outcome = "no calculations";
    return;
  }
  LaunchBatch::Target target = initial;
  vector<LaunchSelected::Row> rows = LaunchSelected::plan(tasks, target);
  // A shot is a test run; a real GUI launch asks for what is missing.
  if (interactive && shot.empty() && !target.any() &&
      askForMissingSettings(rows)) {
    if (outcome) *outcome = "launcher opened";
    return;
  }
  bool go = true;
  if (interactive || !shot.empty()) {
    go = LaunchSelected::confirm(this, rows, target,
        [this](const string& url) { startApp("Launcher", 0, url); }, shot);
  }
  if (!go) {
    if (outcome) *outcome = "not launched";
    return;
  }
  if (interactive) {
    startBatch(rows, true);
    return;
  }
  LaunchSelected::run(rows);
  if (outcome) {
    string r = LaunchSelected::report(rows);
    for (size_t i = 0; i < r.size(); i++) if (r[i] == '\n') r[i] = '|';
    // Nothing started: a caller testing for "ok" must not take it as done.
    bool any = false;
    for (const LaunchSelected::Row& row : rows) any = any || row.plan.ready;
    *outcome = (any ? "ok " : "none launched: ") + r;
  }
}


// There is no default machine: a step without launch settings is not
// skipped but opened in the Launcher, which submits it when the user
// presses Launch. Returns true when no row is left to launch here.
bool CalcMgr::askForMissingSettings(vector<LaunchSelected::Row>& rows)
{
  vector<LaunchSelected::Row> rest;
  string names;
  for (const LaunchSelected::Row& r : rows) {
    if (!r.plan.ready && r.plan.problem == "no machine stored") {
      startApp("Launcher", 0, r.plan.url);
      names += (names.empty() ? "" : ", ") + r.plan.name;
    } else {
      rest.push_back(r);
    }
  }
  if (names.empty()) return false;
  setMessage("No launch settings yet for " + names +
             ": choose a machine in the Launcher.", WxFeedback::INFO);
  rows.swap(rest);
  return rows.empty();
}


bool CalcMgr::refuseDuringBatch(const string& what)
{
  if (!p_batch) return false;
  setMessage(what + " is not available while Launch Selected is submitting.");
  return true;
}


// Timer-driven, so the Organizer keeps handling events during the batch (#640).
void CalcMgr::startBatch(const vector<LaunchSelected::Row>& rows, bool showReport)
{
  p_batchReport.clear();
  p_batch = new LaunchSelected::Batch(this, rows,
    [this, showReport](const vector<LaunchSelected::Row>& done) {
      p_batchReport = LaunchSelected::report(done);
      //  The batch object is deleted from the event loop, not from its own tick.
      CallAfter([this, done, showReport]() {
        delete p_batch;
        p_batch = 0;
        if (showReport) LaunchSelected::showResults(this, done);
        if (p_autoBatch) {
          // Nobody pressed a button, so say what happened, failures included.
          p_autoBatch = false;
          string r = p_batchReport;
          for (size_t i = 0; i < r.size(); i++) if (r[i] == '\n') r[i] = ' ';
          setMessage("Auto-run: " + r, WxFeedback::INFO);
          // Launched steps have left Created; a failed one may be tried again.
          p_autoLaunched.clear();
        }
        std::set<string> pending;
        pending.swap(p_autoPending);
        for (const string& u : pending) {
          WxResourceTreeItemData *n = findNode(EcceURL(u), false, false);
          if (Session *wf = n ? dynamic_cast<Session*>(n->getResource()) : 0)
            autoRunWorkflow(wf);
        }
      });
    });
  p_batch->start();
}


bool CalcMgr::launchSelectedAsync(const vector<EcceURL>& urls, string *outcome,
                                  bool askForSettings)
{
  if (p_batch) { if (outcome) *outcome = "busy"; return false; }
  // A calculation made by another process (ecce-* tools, scripts) is not in
  // a folder the tree has already listed. Re-read first, in a pass of its
  // own: a refresh frees the Resources below it, so no TaskJob is held yet.
  for (size_t i = 0; i < urls.size(); i++)
    if (!findNode(urls[i], false, true)) findNodeFresh(urls[i], false);
  vector<TaskJob*> tasks;
  for (size_t i = 0; i < urls.size(); i++) {
    // Not openWhenFound: that selects the node, which replaces the
    // workflow view a launch from it was started in (#902).
    WxResourceTreeItemData *item = findNode(urls[i], false, true);
    TaskJob *task = item ? dynamic_cast<TaskJob*>(item->getResource()) : 0;
    if (task) tasks.push_back(task);
  }
  if (tasks.empty()) { if (outcome) *outcome = "no calculations"; return false; }
  vector<LaunchSelected::Row> rows = LaunchSelected::plan(tasks);
  if (askForSettings && askForMissingSettings(rows)) {
    if (outcome) *outcome = "launcher opened";
    return false;
  }
  startBatch(rows, false);
  if (outcome) *outcome = "started";
  return true;
}


// Both the menu and command keep the entire setup through the same copy
// and reset. Only the command supplies a name; the menu keeps its naming.
WxResourceTreeItemData* CalcMgr::duplicateForRerun(
    WxResourceTreeItemData *item, bool select, const string& name, string *why)
{
  WxResourceTreeItemData *copy = duplicate(item, select, name);
  TaskJob *task = copy ? dynamic_cast<TaskJob*>(copy->getResource()) : 0;
  if (!task) {
    if (why) *why = "could not copy the calculation";
    return 0;
  }
  if (!task->resetForRerun()) {
    if (why) *why = "copy " + copy->getName() + " could not be reset: " + task->messages();
    return 0;
  }
  // A GROMACS calculation's files are its whole setup.
  if (GromacsCalc::isRun(task)) task->setState(ResourceDescriptor::STATE_READY);
  // An imported original (a stored example) gives a copy with no deck, so
  // the reset leaves it created; complete settings make it ready, as in the
  // editor.
  else if (task->getState() == ResourceDescriptor::STATE_CREATED)
    if (ICalculation *calc = dynamic_cast<ICalculation*>(task)) {
      string incomplete;
      DeckWriter::makeReadyIfComplete(calc, incomplete);
    }
  return copy;
}


bool CalcMgr::rerunForCommand(const vector<EcceURL>& urls, bool launch,
                              const LaunchBatch::Target& target,
                              vector<string>& lines, bool lastGeom,
                              unsigned long cores, const string& wall,
                              const string& basis)
{
  lines.clear();
  const string wallStored = wall.empty() ? string() : LaunchBatch::parseWall(wall);
  for (const EcceURL& url : urls) {
    const string name = url.getFilePathTail();
    auto no = [&](const string& why) { lines.push_back(name + "\tno\t" + why); };
    if (p_batch) { no("the Organizer is submitting a Launch Selected batch"); continue; }
    if (!wall.empty() && wallStored.empty()) {
      no("wall time \"" + wall + "\" is not understood: use D H:M, H:M or minutes");
      continue;
    }
    WxResourceTreeItemData *item = findNodeFresh(url, false);
    TaskJob *task = item ? dynamic_cast<TaskJob*>(item->getResource()) : 0;
    if (!task) { no("not a calculation in this session"); continue; }
    if (url.getProtocol().find("sftp") == 0) {
      no("only local data and data servers are supported");
      continue;
    }
    auto state = task->getState();
    const bool active = state == ResourceDescriptor::STATE_SUBMITTED ||
                        state == ResourceDescriptor::STATE_RUNNING ||
                        state == ResourceDescriptor::STATE_WAITING;
    if (active && !lastGeom) {
      no("state is " + ResourceUtils::stateToString(state));
      continue;
    }
    if (!basis.empty()) {
      // Checked before anything is copied or ended.
      ICalculation *ic = dynamic_cast<ICalculation*>(task);
      Fragment *f = ic ? ic->fragment() : 0;
      vector<BasisSteps::Step> steps;
      string bwhy = "the calculation has no structure";
      const bool ok = f && BasisSteps::parseSpec(f, basis, steps, bwhy);
      delete f;
      if (!ok) { no(bwhy); continue; }
    }
    if (lastGeom) {
      // Checked before anything is ended, so a refusal leaves the job alone.
      PropertyTask *calc = dynamic_cast<PropertyTask*>(task);
      PropTSVecTable *trace = calc && calc->fragment() ?
          (PropTSVecTable*)calc->getProperty("GEOMTRACE") : 0;
      const string noTs = bandWithoutTs(calc);
      if (!noTs.empty()) { no(noTs + ": nothing copied"); continue; }
      const bool found = tsSearchEnded(calc);
      const bool images = found && calc->fragment() &&
          tsImagesOnly(calc->getProp(VDoc::getEcceNamespace() + ":runtype"));
      if (!images && (!trace || trace->tables() < 1)) {
        no("no stored geometry yet (no geometry trace): nothing copied");
        continue;
      }
      // The copy would be another run type, which nobody asked to start.
      if (launch && found) {
        no("the transition state is found: use --last-geometry without launch, then "
           "choose the run type");
        continue;
      }
      if (active) {
        vector<string> ended;
        wxWeakRef<CalcMgr> here(this);
        terminateForCommand(vector<EcceURL>(1, url), "continued from last geometry", ended);
        if (!here) { no(WINDOW_GONE); return true; }
        const size_t a = ended.empty() ? string::npos : ended[0].find('\t');
        const size_t b = a == string::npos ? a : ended[0].find('\t', a + 1);
        if (b == string::npos || ended[0].substr(a + 1, b - a - 1) != "ok") {
          no("not terminated: " + (b == string::npos ? string("no answer") : ended[0].substr(b + 1)));
          continue;
        }
        item = findNodeFresh(url, false);
        task = item ? dynamic_cast<TaskJob*>(item->getResource()) : 0;
        if (!task) { no("not a calculation in this session"); continue; }
      }
    }
    Resource *parent = EDSIFactory::getResource(url.getParent());
    vector<Resource*> *children = parent ? parent->getChildren(true) : 0;
    if (!children) { no("cannot read the parent folder"); continue; }
    string next;
    for (unsigned int n = 2; ; ++n) {
      next = name + "_r" + std::to_string(n);
      bool taken = false;
      for (Resource *child : *children)
        if (child->getURL().getFilePathTail() == next) { taken = true; break; }
      if (!taken) break;
    }
    string why;
    WxResourceTreeItemData *copy = 0;
    if (lastGeom) {
      // The Duplicate with Final Geometry copy; its coordinates are the last
      // trace step, not the input's.
      copy = duplicate(item, false, next);
      if (copy) resetWithLastGeom(copy);
      else why = "could not copy the calculation";
    } else {
      copy = duplicateForRerun(item, false, next, &why);
    }
    if (!copy) { no(why); continue; }
    const EcceURL copyUrl = copy->getUrl();
    string result = copy->getName();
    TaskJob *copyTask = dynamic_cast<TaskJob*>(copy->getResource());
    // A stored node count of 0 is "unset"; do not copy it into the rerun.
    const bool zeroNodes = copyTask && copyTask->launchdata().nodes == 0 &&
                           !copyTask->launchdata().machine.empty();
    if (copyTask && (cores > 0 || !wallStored.empty() || zeroNodes)) {
      Launchdata l = copyTask->launchdata();
      if (l.nodes == 0 && zeroNodes) l.nodes = 1;
      if (cores > 0) {
        l.totalprocs = cores;
        if (l.nodes > cores) l.nodes = cores;
      }
      if (!wallStored.empty()) l.maxwall = wallStored;
      if (!copyTask->launchdata(l)) {
        lines.push_back(name + "\tno\t" + result + " made but its launch settings could not be stored");
        continue;
      }
    }
    if (!basis.empty()) {
      ICalculation *ic = dynamic_cast<ICalculation*>(copyTask);
      string bwhy = "not a calculation";
      if (!ic || !BasisSteps::assignToCalc(ic, basis, bwhy)) {
        lines.push_back(name + "\tno\t" + result + " made but its basis set could not be set: " + bwhy);
        continue;
      }
      // The deck written for the old basis is replaced (the --last-geometry
      // branch below does that itself).
      string incomplete;
      if (!lastGeom) DeckWriter::makeReadyIfComplete(ic, incomplete);
      updateUrl(copyUrl);
    }
    if (lastGeom && copy->getResource()) {
      const string key = VDoc::getEcceNamespace() + ":annotation";
      const string old = copy->getResource()->getProp(key);
      copy->getResource()->addProp(key, "continued from " + name + " (last geometry)" +
                                        (old.empty() ? string() : "\n" + old));
      updateUrl(copyUrl);
    }
    if (lastGeom && copyTask) {
      // The copy holds the new structure but the input deck still has the
      // old one; write it again so the copy can be launched as it stands.
      ICalculation *icalc = dynamic_cast<ICalculation*>(copyTask);
      DeckWriter::Result r;
      if (icalc) r = DeckWriter::generate(icalc);
      else r.message = "not a calculation";
      if (r.ok) {
        copyTask->setState(ResourceDescriptor::STATE_READY);
      } else {
        // Leave no deck with the old geometry behind.
        if (Resource *inputs = EDSIFactory::getResource(copyUrl.getChild("Inputs"))) {
          if (vector<Resource*> *files = inputs->getChildren(true))
            for (Resource *f : *files) f->remove();
        }
        string msg = r.message;
        for (char& c : msg) if (c == '\n' || c == '\t') c = ' ';
        lines.push_back(name + "\tno\t" + result + " made but its input could not be written; "
                        "open it in the Calculation Editor: " + msg);
        continue;
      }
      updateUrl(copyUrl);
    }
    if (launch) {
      vector<string> launched;
      if (!launchForCommand(vector<EcceURL>(1, copyUrl), target, launched)) {
        lines.push_back(name + "\tlaunch_failed\t" + result +
                        ", not launched: Organizer is busy");
        continue;
      }
      bool submitted = false;
      for (const string& line : launched) {
        const size_t a = line.find('\t');
        const size_t b = a == string::npos ? a : line.find('\t', a + 1);
        if (b == string::npos) continue;
        const string status = line.substr(a + 1, b - a - 1);
        if (status == "ok") { result += ", job id " + line.substr(b + 1); submitted = true; }
        else if (status == "no") why = line.substr(b + 1);
      }
      if (!submitted) {
        lines.push_back(name + "\tlaunch_failed\t" + result + ", not launched: " + why);
        continue;
      }
    }
    lines.push_back(name + "\tok\t" + result);
  }
  return true;
}


bool CalcMgr::launchForCommand(const vector<EcceURL>& urls,
                               const LaunchBatch::Target& target,
                               vector<string>& lines,
                               const CommandWatch *watch)
{
  lines.clear();
  if (p_batch) return false;
  vector<TaskJob*> tasks;
  for (size_t i = 0; i < urls.size(); i++) {
    WxResourceTreeItemData *item = findNodeFresh(urls[i], false);
    TaskJob *task = item ? dynamic_cast<TaskJob*>(item->getResource()) : 0;
    if (task && task->getState() == ResourceDescriptor::STATE_CREATED &&
        !GromacsRunSettings::writtenAtLaunch(task)) {
      const string formula = task->getProp(VDoc::getEcceNamespace() + ":empiricalFormula");
      lines.push_back(task->getName() + "\tno\tnot ready: state Created, " +
          (formula.find("Nub") != string::npos
               ? LaunchInfoRows::notReadyText(formula)
               : string("open it in the Calculation Editor")));
    }
    else if (task) tasks.push_back(task);
    else lines.push_back(urls[i].toString() + "\tno\tnot a calculation in this session");
  }
  vector<LaunchSelected::Row> rows;
  if (!tasks.empty()) rows = LaunchSelected::plan(tasks, target);
  auto linesOf = [](const LaunchSelected::Row& r) {
    vector<string> said;
    //  What was filled in or dropped is said before the result, never blocks.
    if (!r.plan.notes.empty())
      said.push_back(r.plan.name + "\twarn\t" + r.plan.notes);
    string line = r.plan.name + "\t";
    if (!r.plan.ready) line += "no\t" + r.plan.problem;
    else if (!r.attempted) line += "no\tthe launch was stopped before this calculation";
    else if (r.submitted) {
      string id = r.task->jobdata().jobid;
      line += "ok\t" + (id.empty() ? string("not reported") : id);
    } else line += "no\t" + r.outcome;
    said.push_back(line);
    return said;
  };
  //  Each row's lines are made once: ecce-launch leaves out of the final
  //  answer what it has printed already, by comparing the text.
  vector<vector<string> > said(rows.size());
  vector<string> early = lines;
  for (size_t i = 0; i < rows.size(); i++) {
    if (rows[i].plan.ready) continue;
    said[i] = linesOf(rows[i]);
    early.insert(early.end(), said[i].begin(), said[i].end());
  }
  if (watch && watch->said && !early.empty()) watch->said(early);
  if (rows.empty()) return true;
  LaunchSelected::run(rows,
      [&](size_t i, const LaunchSelected::Row& r) {
        said[i] = linesOf(r);
        if (watch && watch->said) watch->said(said[i]);
      },
      watch ? watch->cancelled : std::function<bool()>());
  for (size_t i = 0; i < rows.size(); i++) {
    if (said[i].empty()) said[i] = linesOf(rows[i]);
    lines.insert(lines.end(), said[i].begin(), said[i].end());
  }
  return true;
}


//  A Slurm "squeue" line: ST column PD (or the word PENDING) means the job
//  has not started. Anything else, including a line in another format, is
//  treated as started so that nothing is cancelled on a guess.
static bool slurmLinePending(const string& line)
{
  StringTokenizer t(line);
  vector<string> f = t.tokenize(" \t");
  return f.size() > 4 && (f[4] == "PD" || f[4] == "PENDING");
}


//  ecce-launch --move: a Submitted calculation whose queue job has not
//  started goes to another machine under its own name. Checked first through
//  RunMgmt::checkOnMachine (Check Job on Machine), cancelled by the terminate
//  path, returned to Ready (run log kept) and submitted by launchForCommand.
bool CalcMgr::moveLaunchForCommand(const vector<EcceURL>& urls,
                                   const LaunchBatch::Target& target,
                                   vector<string>& lines,
                                   const CommandWatch *watch)
{
  lines.clear();
  if (p_batch) return false;
  wxWeakRef<CalcMgr> here(this);
  const string ns = VDoc::getEcceNamespace();
  size_t told = 0;
  auto tell = [&]() {
    if (watch && watch->said && told < lines.size())
      watch->said(vector<string>(lines.begin() + told, lines.end()));
    told = lines.size();
  };
  for (const EcceURL& url : urls) {
    tell();
    WxResourceTreeItemData *item = findNodeFresh(url, false);
    TaskJob *task = item ? dynamic_cast<TaskJob*>(item->getResource()) : 0;
    if (!task) {
      lines.push_back(url.toString() + "\tno\tnot a calculation in this session");
      continue;
    }
    const string name = item->getName();
    auto no = [&](const string& why) { lines.push_back(name + "\tno\t" + why); };
    //  Only here: once its job is cancelled a calculation must be submitted again.
    if (watch && watch->cancelled && watch->cancelled()) {
      no("the command was stopped before this calculation. Nothing changed");
      continue;
    }
    const ResourceDescriptor::RUNSTATE st = task->getState();
    if (st != ResourceDescriptor::STATE_SUBMITTED) {
      no("state is " + ResourceUtils::stateToString(st) +
         "; --move is for a Submitted calculation whose job has not started");
      continue;
    }
    const string from = task->launchdata().machine;
    const string id = task->jobdata().jobid;
    const QueueManager *qMgr = QueueManager::lookup(from);
    const string mgr = qMgr ? qMgr->queueMgrName() : string("Shell");
    if (mgr != "Slurm") {
      no("cannot tell whether a job has started on a " + mgr +
         " machine; only Slurm is supported. Nothing changed");
      continue;
    }
    RunMgmt::MachineCheck chk;
    if (!waitFor([&](ReconnectSelected::Wait& wait) {
          chk = RunMgmt::checkOnMachine(task, wait.login(), wait.remote());
        })) {
      no(WINDOW_GONE);
      return true;
    }
    if (!chk.reached) {
      no("cannot check the queue on " + from + ": " + chk.error + ". Nothing changed");
      continue;
    }
    if (chk.present != 1) {
      no("job " + id + " is not in the queue on " + from +
         " (it may have started and ended). Nothing changed");
      continue;
    }
    if (!slurmLinePending(chk.jobLine)) {
      no("job " + id + " has started on " + from + ": " + chk.jobLine +
         ". Nothing changed");
      continue;
    }

    vector<string> ended;
    terminateForCommand(vector<EcceURL>(1, url), "", ended);
    if (!here) { no(WINDOW_GONE); return true; }
    const size_t a = ended.empty() ? string::npos : ended[0].find('\t');
    const size_t b = a == string::npos ? a : ended[0].find('\t', a + 1);
    if (b == string::npos || ended[0].substr(a + 1, b - a - 1) != "ok") {
      no("not cancelled: " + (b == string::npos ? string("no answer") : ended[0].substr(b + 1)));
      continue;
    }
    // The job monitor records the cancel as Killed; wait for that and for
    // the monitor to go, or it would overwrite the Ready state below.
    bool settled = false;
    for (int i = 0; i < 120 && !settled; i++) {
      item = findNodeFresh(url, false);
      task = item ? dynamic_cast<TaskJob*>(item->getResource()) : 0;
      if (!task) break;
      task->killRequested();   // re-reads the properties from the store
      const ResourceDescriptor::RUNSTATE now = task->getState();
      settled = now != ResourceDescriptor::STATE_SUBMITTED &&
                now != ResourceDescriptor::STATE_RUNNING &&
                now != ResourceDescriptor::STATE_WAITING;
      if (!settled) { wxYield(); wxMilliSleep(500); }
      if (!here) { no(string("job ") + id + " was cancelled; " + WINDOW_GONE); return true; }
    }
    const bool stopped = task && settled && stopOldMonitor(url);
    if (!here) { no(string("job ") + id + " was cancelled; " + WINDOW_GONE); return true; }
    if (!stopped) {
      no("job " + id + " was cancelled but the Organizer has not seen it end; "
         "check it, then ecce-launch it");
      continue;
    }

    const string reason = "moved from " + from + " to " + target.machine +
                          ", job " + id + " cancelled";
    vector<MetaDataResult> r(3);
    r[0].name = ns + ":submitdate";
    r[1].name = ns + ":submituncertain";
    r[2].name = ns + ":runStatusReason";
    task->jobdata(Jobdata());
    task->addProps(r);
    task->killReason("");
    task->setState(ResourceDescriptor::STATE_READY);
    try {
      TDateTime date;
      const string entry = ActivityLog::entry(ActivityLog::INFO, "Job moved",
                                              date, reason.c_str());
      task->appendJobLogCreating("eccejobstore", entry.c_str());
    } catch (...) {}
    p_contact.erase(progressKey(url));
    p_machineCheck.erase(progressKey(url));
    updateUrl(url);

    vector<string> launched;
    if (!launchForCommand(vector<EcceURL>(1, url), target, launched)) {
      no("job " + id + " cancelled and the calculation is Ready, but the "
         "Organizer is busy: ecce-launch it");
      continue;
    }
    for (const string& line : launched) lines.push_back(line);
  }
  return true;
}


//  The Annotation editor's store (processEditCompletion) for a request from
//  another process (#742), on any node of the tree: calculations and MD
//  study tasks alike. The tree and the other apps are told as after an edit.
bool CalcMgr::annotateForCommand(const vector<EcceURL>& urls,
                                 const string& text, vector<string>& lines,
                                 const string& key)
{
  lines.clear();
  const string property = VDoc::getEcceNamespace() + ":" +
                          (key.empty() ? string("annotation") : key);
  for (size_t i = 0; i < urls.size(); i++) {
    WxResourceTreeItemData *n = findNodeFresh(urls[i], false);
    if (!n || !n->getResource()) {
      lines.push_back(urls[i].toString() + "\tno\tnot in this session");
      continue;
    }
    if (!n->getResource()->addProp(property, text)) {
      lines.push_back(n->getName() + "\tno\t" + n->getResource()->messages());
      continue;
    }
    updateUrl(urls[i]);
    notifyProperty(urls[i].toString(), property, text);
    if (key == "excluded") p_treeCtrl->refreshState(n);
    lines.push_back(n->getName() + "\tok\t");
  }
  return true;
}


//  ecce-move / ecce-rename (#824): the drag-and-drop move and Edit > Rename
//  without dialogs, with the same refusals (#700). verb "move": second is the
//  target folder's URL; "rename": second is the new name. One line per
//  calculation, "name\tok\t" or "name\tno\treason". Only local data and
//  data servers: the job store and the ssh trees are not covered.
bool CalcMgr::moveForCommand(const string& verb, const vector<EcceURL>& urls,
                             const string& second, vector<string>& lines)
{
  lines.clear();
  const bool rename = verb == "rename";
  EcceURL destUrl;
  WxResourceTreeItemData *dest = 0;
  string destWhy;
  if (!rename) {
    destUrl = EcceURL(second);
    dest = findNodeFresh(destUrl, false);
    if (!dest || !dest->getResource()) destWhy = "the target folder is not in this session";
    else if (dest->getResource()->getContentType() == ResourceDescriptor::CT_CALCULATION ||
             !p_treeCtrl->setExpandable(dest))
      destWhy = "the target is not a folder";
  }
  for (size_t i = 0; i < urls.size(); i++) {
    const string leaf = urls[i].getFilePathTail();
    auto no = [&](const string& why) { lines.push_back(leaf + "\tno\t" + why); };
    WxResourceTreeItemData *n = findNodeFresh(urls[i], false);
    Resource *res = n ? n->getResource() : 0;
    if (!res) { no("not in this session"); continue; }
    const EcceURL oldUrl = n->getUrl();
    if (oldUrl.isSystemFolder()) { no("a system folder cannot be moved or renamed"); continue; }
    if (!rename && (verb == "copy" || isCrossTree(oldUrl, destUrl))) {
      if (!destWhy.empty()) { no(destWhy); continue; }
      if (destUrl == oldUrl || destUrl.isChildOf(oldUrl)) {
        no("a folder cannot be copied into itself");
        continue;
      }
      const string refused = crossTreeRefusal(vector<EcceURL>(1, oldUrl), destUrl);
      if (!refused.empty()) { no(refused); continue; }
      EcceURL made;
      const string why = copyAcrossTrees(oldUrl, destUrl, verb == "move", false, made);
      if (!why.empty()) { no(why); continue; }
      if (dest) p_treeCtrl->refresh(findNode(destUrl, false, true));
      if (verb == "move")
        if (WxResourceTreeItemData *up = findNode(oldUrl.getParent(), false, true))
          p_treeCtrl->refresh(up);
      lines.push_back(leaf + "\tok\t" + made.toString());
      continue;
    }
    if (oldUrl.getProtocol().find("sftp") == 0) {
      no("only local data and data servers are supported");
      continue;
    }
    EcceURL newUrl;
    if (rename) {
      ResourceType *rt = res->getDescriptor();
      if (!rt || !rt->isValidResourceName(second)) {
        no("a name may contain only letters, digits, '.', '_' and '-'");
        continue;
      }
      newUrl = oldUrl.getParent().getChild(second);
      if (newUrl == oldUrl) { no("it already has that name"); continue; }
    } else {
      if (!destWhy.empty()) { no(destWhy); continue; }
      const string cross = crossTreeRefusal(vector<EcceURL>(1, oldUrl), destUrl);
      if (!cross.empty()) { no("the folder is in another data store"); continue; }
      if (destUrl == oldUrl || destUrl.isChildOf(oldUrl)) {
        no("a folder cannot be moved into itself");
        continue;
      }
      if (destUrl == oldUrl.getParent()) { no("it is already in that folder"); continue; }
      newUrl = destUrl.getChild(leaf);
    }
    //  A name clash is refused here, not left to the data layer's overwrite.
    {
      Resource *folder = EDSIFactory::getResource(newUrl.getParent());
      vector<Resource*> *kids = folder ? folder->getChildren(true) : 0;
      bool clash = false;
      for (size_t k = 0; kids && k < kids->size(); k++)
        if ((*kids)[k]->getURL() == newUrl) clash = true;
      if (clash) {
        no("there is already a calculation or folder named \"" +
           newUrl.getFilePathTail() + "\" there");
        continue;
      }
    }
    const string busy = activeJobRefusal(res, rename ? "Rename" : "Move");
    if (!busy.empty()) { no(busy); continue; }
    if (!res->move(newUrl)) { no(res->messages()); continue; }
    if (WxResourceTreeItemData *up = findNode(oldUrl.getParent(), false, true))
      p_treeCtrl->refresh(up);
    if (dest) p_treeCtrl->refresh(findNode(destUrl, false, true));
    notifyRename(oldUrl.toString(), newUrl.toString(), "");
    lines.push_back(leaf + "\tok\t" + newUrl.toString());
  }
  return true;
}


//  ecce-mkdir (#870): File > New Project / New Folder without the name prompt.
bool CalcMgr::mkdirForCommand(const vector<EcceURL>& urls, bool parents,
                              vector<string>& lines)
{
  lines.clear();
  ResourceType *rt = ResourceDescriptor::getResourceDescriptor().getResourceType(
      "collection", "ecceProject", "");
  for (size_t i = 0; i < urls.size(); i++) {
    const string leaf = urls[i].getFilePathTail();
    auto no = [&](const string& why) { lines.push_back(leaf + "\tno\t" + why); };
    vector<EcceURL> missing;   // innermost first
    EcceURL cur = urls[i];
    Resource *found = 0;
    for (int depth = 0; depth < 64 && !found; depth++) {
      found = EDSIFactory::getResource(cur);
      if (found) break;
      missing.push_back(cur);
      EcceURL up = cur.getParent();
      if (up == cur) break;
      cur = up;
    }
    if (!found || !rt) { no("not in this session"); continue; }
    // The tree's resource knows it is a calculation; a fresh one may not.
    WxResourceTreeItemData *foundNode = findNodeFresh(found->getURL(), false);
    ResourceType *foundType = found->getDescriptor();
    const bool foundCalc = (foundType && foundType->getResourceType() == "virtual_document") ||
        (foundNode && foundNode->getResource() &&
        (foundNode->getResource()->getContentType() == ResourceDescriptor::CT_CALCULATION ||
         dynamic_cast<TaskJob*>(foundNode->getResource()) ||
         !p_treeCtrl->setExpandable(foundNode)));
    if (missing.empty()) {
      if (foundCalc)
        no("a calculation with that name exists");
      else if (parents) lines.push_back(leaf + "\tok\texists");
      else no("it already exists");
      continue;
    }
    if (foundCalc) {
      no("it would be inside a calculation");
      continue;
    }
    if (missing.size() > 1 && !parents) {
      no("the parent folder does not exist (use -p to make it)");
      continue;
    }
    EcceURL anchor = found->getURL();
    if (!foundNode) {
      no("the parent is not a folder in this session");
      continue;
    }
    string why;
    Resource *parentRes = found, *made = 0;
    for (size_t k = missing.size(); k-- > 0;) {
      const string name = missing[k].getFilePathTail();
      if (!rt->isValidResourceName(name)) {
        why = "a name may contain only letters, digits, '.', '_' and '-'";
        break;
      }
      made = parentRes->createChild(name, rt);
      if (!made) { why = parentRes->messages(); if (why.empty()) why = "could not be created"; break; }
      parentRes = made;
    }
    if (WxResourceTreeItemData *up = findNode(anchor, false, true))
      p_treeCtrl->refresh(up);
    if (!why.empty()) { no(why); continue; }
    findNode(made->getURL(), true, true);
    lines.push_back(leaf + "\tok\t" + made->getURL().toString());
  }
  return true;
}


//  Terminate Selected for a request from another process (#695): the same
//  terminateCalc, without the confirmation. One line per calculation,
//  "name\tok\tjob id" or "name\tno\treason".
bool CalcMgr::terminateForCommand(const vector<EcceURL>& urls,
                                  const string& reason, vector<string>& lines)
{
  lines.clear();
  if (p_batch) return false;
  for (size_t i = 0; i < urls.size(); i++) {
    WxResourceTreeItemData *n = findNodeFresh(urls[i], false);
    TaskJob *job = n ? dynamic_cast<TaskJob*>(n->getResource()) : 0;
    if (!job) {
      lines.push_back(urls[i].toString() + "\tno\tnot a calculation in this session");
      continue;
    }
    const string name = n->getName();
    const ResourceDescriptor::RUNSTATE st = job->getState();
    if (st != ResourceDescriptor::STATE_SUBMITTED &&
        st != ResourceDescriptor::STATE_RUNNING &&
        st != ResourceDescriptor::STATE_WAITING) {
      lines.push_back(name + "\tno\tstate is " +
                      ResourceUtils::stateToString(st));
      continue;
    }
    const string id = job->jobdata().jobid;
    // Before the request: the job store records it when the job ends.
    if (!reason.empty()) job->killReason(reason);
    const EcceURL url = n->getUrl();
    bool cancelled = false;
    wxWeakRef<CalcMgr> here(this);
    const string msg = terminateCalc(n, &cancelled);
    if (!here) {
      lines.push_back(name + "\tno\t" + msg);
      return true;
    }
    updateUrl(url);
    // The wait handled events; the folder may have been read again.
    n = findNode(url, false, true);
    job = n ? dynamic_cast<TaskJob*>(n->getResource()) : 0;
    if (cancelled || !job) {
      lines.push_back(name + "\tno\t" + msg);
      if (!cancelled) continue;
      for (size_t k = i + 1; k < urls.size(); k++)
        lines.push_back(urls[k].toString() + "\tno\tnot tried: cancelled in the Organizer");
      break;
    }
    const bool issued = id.empty() ||
        msg.find("has been issued") != string::npos ||
        msg.find("process not found") != string::npos;
    if (!issued) {
      job->killReason("");
      lines.push_back(name + "\tno\t" + msg);
    } else {
      if (id.empty() && !reason.empty()) {
        // An import has no job store pass left to record it.
        vector<MetaDataResult> r(1);
        r[0].name = VDoc::getEcceNamespace() + ":runStatusReason";
        r[0].value = reason;
        job->addProps(r);
        job->notifyProperty("runStatusReason", reason);
      }
      // What RunMgmt found left in the run directory (#855), after the id.
      const size_t semi = msg.find("; ");
      const string note = semi == string::npos ? "" : msg.substr(semi + 2);
      const bool left = note.compare(0, 13, "still running") == 0;
      lines.push_back(name + (left ? "\tleft\t" : "\tok\t") +
                      (id.empty() ? string("none (imported job)") : id) +
                      (note.empty() ? "" : ", " + note));
    }
  }
  return true;
}


//  Marks a Ready calculation whose submit gave no answer as Submitted with
//  the queue job id found by hand, so that the ordinary reconnect starts the
//  monitor. Shared by ecce-reconnect jobid=N and Reconnect Selected.
bool CalcMgr::attachJobId(TaskJob *job, const string& jobId, string& why)
{
  Jobdata jd = job->jobdata();
  if (job->launchdata().machine.empty() || jd.jobpath.empty()) {
    why = "no machine or run directory stored: "
          "the calculation was not submitted from here";
    return false;
  }
  jd.jobid = jobId;
  job->jobdata(jd);
  job->addProp(VDoc::getEcceNamespace() + ":submitdate",
               std::to_string((long long)time(0)));
  vector<MetaDataResult> r(1);
  r[0].name = VDoc::getEcceNamespace() + ":submituncertain";
  r[0].value = "";
  try { job->addProps(r); } catch (...) {}
  job->setState(ResourceDescriptor::STATE_SUBMITTED);
  return true;
}


//  Reconnect Selected for a request from another process: the same
//  reconnectSelected, without the confirmation. One line per calculation,
//  "name\tok\tjob id" or "name\tno\treason".
//  With a job id (ecce-reconnect ... jobid=N) a Ready calculation whose
//  submit gave no answer is first marked Submitted with that id, so that the
//  ordinary reconnect starts its monitor.
bool CalcMgr::reconnectForCommand(const vector<EcceURL>& urls,
                                  vector<string>& lines, const string& jobId)
{
  lines.clear();
  if (p_batch) return false;
  vector<EcceURL> tasks;
  for (size_t i = 0; i < urls.size(); i++) {
    WxResourceTreeItemData *n = findNodeFresh(urls[i], false);
    TaskJob *job = n ? dynamic_cast<TaskJob*>(n->getResource()) : 0;
    if (!job) {
      lines.push_back(urls[i].toString() + "\tno\tnot a calculation in this session");
      continue;
    }
    if (!jobId.empty()) {
      const string name = n->getName();
      if (urls.size() != 1) {
        lines.push_back(name + "\tno\tjobid= only for one calculation");
        continue;
      }
      if (job->getState() != ResourceDescriptor::STATE_READY) {
        lines.push_back(name + "\tno\tjobid= only for a Ready calculation");
        continue;
      }
      string why;
      if (!attachJobId(job, jobId, why)) {
        lines.push_back(name + "\tno\t" + why);
        continue;
      }
      updateUrl(urls[i]);
    }
    tasks.push_back(urls[i]);
  }
  if (!tasks.empty()) reconnectSelected(tasks, false, 0, "", false, &lines);
  return true;
}


//  ecce-fetch: files of the run directory into the stored Outputs over the
//  login Reconnect uses. Lines as JobCatchUp::fetchFiles; false while a
//  batch submits.
bool CalcMgr::fetchForCommand(const EcceURL& url, const vector<string>& patterns,
                              bool listOnly, vector<string>& lines)
{
  lines.clear();
  if (p_batch) return false;
  WxResourceTreeItemData *n = findNodeFresh(url, false);
  TaskJob *task = n ? dynamic_cast<TaskJob*>(n->getResource()) : 0;
  if (!task) {
    lines.push_back(url.toString() + "\tno\tnot a calculation in this session");
    return true;
  }
  const string name = n->getName();
  string problem;
  OpenSshTransport::forgetMasterAttempts();
  if (!waitFor([&](ReconnectSelected::Wait& wait) {
        JobCatchUp::fetchFiles(task, patterns, listOnly, wait.login(),
                               wait.remote(), lines);
      }, &problem)) problem = WINDOW_GONE;
  else if (!listOnly) updateUrl(url);
  if (!problem.empty()) lines.assign(1, name + "\tno\t" + problem);
  return true;
}


//  ecce-remote: put files into the run directory or run a command there, over
//  the login Reconnect uses; false while a batch submits. With a machine
//  name the same on that registered machine, not in a calculation.
bool CalcMgr::remoteForCommand(const EcceURL& url, const string& mode, bool force,
                               const string& to, const vector<string>& files,
                               const string& command, int seconds,
                               vector<string>& lines, const string& machine,
                               bool mkdir)
{
  lines.clear();
  if (p_batch) return false;
  WxResourceTreeItemData *n = machine.empty() ? findNodeFresh(url, false) : 0;
  TaskJob *task = n ? dynamic_cast<TaskJob*>(n->getResource()) : 0;
  if (!task && machine.empty()) {
    lines.push_back(url.toString() + "\tno\tnot a calculation in this session");
    return true;
  }
  const string name = task ? n->getName() : machine;
  string problem;
  OpenSshTransport::forgetMasterAttempts();
  if (!waitFor([&](ReconnectSelected::Wait& wait) {
        JobCatchUp::remoteAction(task, mode, force, to, files, command, seconds,
                                 wait.login(), wait.remote(), lines, machine, mkdir);
      }, &problem)) problem = WINDOW_GONE;
  if (!problem.empty()) lines.push_back(name + "\tno\t" + problem);
  return true;
}


string CalcMgr::launchBatchStatus() const
{
  if (p_batch)
    return "running " + std::to_string(p_batch->number()) + "/" +
           std::to_string(p_batch->total());
  string r = p_batchReport;
  for (size_t i = 0; i < r.size(); i++) if (r[i] == '\n') r[i] = '|';
  return "idle " + r;
}


/*!
 * Run Mgmt > Reconnect Selected: Reconnect for each selected calculation that
 * can have it. Same selection as Launch Selected.
 */
void CalcMgr::OnReconnectSelectedClick( wxCommandEvent& event )
{
  if (refuseDuringBatch("Reconnect Selected")) return;
  reconnectSelected(launchSelection(), true);
}


//  Terminate for several rows: only the jobs still on a machine are
//  terminated, the others are named as skipped.
void CalcMgr::OnTerminateSelectedClick( wxCommandEvent& event )
{
  if (refuseDuringBatch("Terminate Selected")) return;
  vector<EcceURL> urls = launchSelection();
  vector<WxResourceTreeItemData*> live;
  int skipped = 0;
  for (size_t i = 0; i < urls.size(); i++) {
    WxResourceTreeItemData *n = findNode(urls[i], false, true);
    TaskJob *job = n ? dynamic_cast<TaskJob*>(n->getResource()) : 0;
    const ResourceDescriptor::RUNSTATE st = job ? job->getState()
                                                : ResourceDescriptor::STATE_ILLEGAL;
    if (st == ResourceDescriptor::STATE_SUBMITTED ||
        st == ResourceDescriptor::STATE_RUNNING ||
        st == ResourceDescriptor::STATE_WAITING)
      live.push_back(n);
    else
      skipped++;
  }
  if (live.empty()) {
    setMessage("None of the selected calculations is submitted or running.");
    return;
  }
  char msg[200];
  snprintf(msg, sizeof msg, "Terminate %d job%s?%s", (int)live.size(),
           live.size() == 1 ? "" : "s",
           skipped ? " The selected calculations that are not submitted or "
                     "running are left as they are." : "");
  ewxMessageDialog dlg(this, msg, "Terminate?", wxOK | wxCANCEL | wxICON_QUESTION,
                       wxDefaultPosition);
  if (dlg.ShowModal() == wxID_CANCEL) return;
  // By address: each terminate handles events while it waits.
  vector<EcceURL> jobs;
  for (WxResourceTreeItemData *n : live) jobs.push_back(n->getUrl());
  size_t tried = 0;
  bool cancelled = false;
  wxWeakRef<CalcMgr> here(this);
  while (tried < jobs.size() && !cancelled) {
    terminateCalc(findNode(jobs[tried], false, true), &cancelled);
    if (!here) return;
    updateUrl(jobs[tried]);
    if (!cancelled) tried++;
  }
  if (cancelled) {
    setMessage("Cancelled: " + std::to_string(tried) + " of " +
               std::to_string(jobs.size()) + " jobs terminated", WxFeedback::WARNING);
    return;
  }
  snprintf(msg, sizeof msg, "Terminated %d job%s%s", (int)live.size(),
           live.size() == 1 ? "" : "s",
           skipped ? (", " + std::to_string(skipped) + " skipped (not running)").c_str() : "");
  setMessage(msg);
}


// The template is the selected calculation; other calculations selected with
// it, and the .xyz files picked here, are the structures.
void CalcMgr::OnNewSeriesClick( wxCommandEvent& event )
{
  if (refuseDuringBatch("New Series")) return;
  vector<EcceURL> rows = launchSelection();
  getSelection();
  if (p_currentSelection.empty()) return;
  const EcceURL templ = p_currentSelection[0];
  vector<string> sources;
  for (size_t i = 0; i < rows.size(); i++)
    if (rows[i].toString() != templ.toString())
      sources.push_back(rows[i].toString());
  for (size_t i = 1; i < p_currentSelection.size(); i++) {
    string u = p_currentSelection[i].toString();
    if (std::find(sources.begin(), sources.end(), u) == sources.end())
      sources.push_back(u);
  }
  ewxFileDialog dlg(this, "Structures for the series (.xyz files)",
                    Ecce::realUserHome(), "", "XYZ files|*.xyz|All Files|*",
                    wxFD_OPEN | wxFD_MULTIPLE | wxFD_FILE_MUST_EXIST,
                    wxDefaultPosition);
  if (dlg.ShowModal() == wxID_OK) {
    wxArrayString paths;
    dlg.GetPaths(paths);
    for (size_t i = 0; i < paths.GetCount(); i++)
      sources.push_back(string(paths[i].ToUTF8()));
  }
  if (sources.empty()) {
    wxMessageBox(_("No structures were chosen: pick .xyz files, or select "
                   "other calculations along with the template."),
                 _("New Series"), wxOK | wxICON_INFORMATION, this);
    return;
  }
  string report;
  newSeries(templ, sources, &report);
  wxMessageBox(wxString::FromUTF8(report.c_str()), _("New Series"),
               wxOK | wxICON_INFORMATION, this);
}


// The folder a batch goes into: the selected folder, or the one holding
// the selected calculation; the folder's calculations are offered as setups.
static vector<std::pair<string, string> > folderCalculations(Resource *folder)
{
  vector<std::pair<string, string> > out;
  vector<Resource*> *kids = folder ? folder->getChildren() : 0;
  for (size_t i = 0; kids && i < kids->size(); i++)
    if (dynamic_cast<ICalculation*>((*kids)[i]))
      out.push_back(std::make_pair((*kids)[i]->getName(),
                                   (*kids)[i]->getURL().toString()));
  return out;
}


void CalcMgr::OnBatchSmiles(wxCommandEvent& event)
{
  WxResourceTreeItemData *node = p_treeCtrl->GetSelection().IsOk()
      ? dynamic_cast<WxResourceTreeItemData*>(p_treeCtrl->GetItemData(p_treeCtrl->GetSelection()))
      : 0;
  WxResourceTreeItemData *container = node ? nearestContainer(node, 0) : 0;
  if (!container) {
    wxMessageBox(_("Select the project folder for the batch first."),
                 _("Batch Add from SMILES"), wxOK | wxICON_INFORMATION, this);
    return;
  }
  Resource *folder = container->getResource();
  BatchSmilesDialog dlg(this, folder->getName(), folderCalculations(folder));
  if (dlg.ShowModal() != wxID_OK) return;
  string report;
  vector<EcceURL> made;
  batchSmiles(container->getUrl(), dlg.templateUrl(), dlg.rows(), dlg.replace(), true,
              report, made);
  if (made.empty()) {
    wxMessageBox(wxString::FromUTF8(report.c_str()), _("Batch Add from SMILES"),
                 wxOK | wxICON_WARNING, this);
    return;
  }
  wxMessageDialog res(this, wxString::FromUTF8(report.c_str()), _("Batch Add from SMILES"),
                      wxYES_NO | wxICON_INFORMATION);
  res.SetYesNoLabels(_("Launch Batch"), _("Close"));
  if (res.ShowModal() == wxID_YES && !refuseDuringBatch("Launch Selected"))
    launchSelected(made, true);
}


void CalcMgr::batchSmiles(const EcceURL& folder, const string& templ,
                          const vector<SmilesBatch::Row>& rows, bool replace,
                          bool interactive, string& report, vector<EcceURL>& made)
{
  ewxProgressDialog *pd = 0;
  if (interactive && rows.size() > 3)
    pd = new ewxProgressDialog("Batch Add from SMILES", "Building the structures",
                               (int)rows.size(), this,
                               wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_ELAPSED_TIME);
  auto progress = [&](int done, int total, const string& name) {
    if (pd) pd->Update(std::min(done, total), wxString::FromUTF8(
        (name.empty() ? string("Done") : name + " (" + std::to_string(done + 1) +
         " of " + std::to_string(total) + ")").c_str()));
  };
  string used, why;
  vector<SmilesBatch::Outcome> out =
      SmilesBatch::make(folder, templ, rows, used, why, replace, progress);
  if (pd) pd->Destroy();
  if (used.empty()) { report = "Nothing made: " + why; return; }
  WxResourceTreeItemData *container = findNode(folder, true, true);
  if (templ.empty()) {
    p_treeCtrl->addToTree(EcceURL(used));
    notifyCreate(used);
  }
  string bad;
  int nbad = 0;
  for (const SmilesBatch::Outcome& o : out) {
    if (o.ok) {
      made.push_back(EcceURL(o.url));
      p_treeCtrl->addToTree(EcceURL(o.url));
      notifyCreate(o.url);
    } else {
      nbad++;
      bad += "\n  " + o.name + " (line " + std::to_string(o.line) + "): " + o.note;
    }
  }
  if (container && !made.empty()) p_treeCtrl->refresh(container);
  report = std::to_string(made.size()) + " calculations made with the setup of " +
           EcceURL(used).getFilePathTail() + ".";
  if (nbad) report += "\n" + std::to_string(nbad) + " rows not made:" + bad;
  report += "\nLaunch Batch launches them now; later, select them and use "
            "Run Mgmt > Launch Selected.";
}


void CalcMgr::newSeries(const EcceURL& templ, const vector<string>& sources,
                        string *outcome)
{
  WxResourceTreeItemData *node = findNode(templ, true, true);
  WxResourceTreeItemData *container = node ? nearestContainer(node, 0) : 0;
  if (!container) {
    if (outcome) *outcome = "the template is not in the tree";
    return;
  }
  vector<Series::Outcome> r = Series::make(templ, container->getUrl(), sources);
  string report;
  int made = 0;
  for (size_t i = 0; i < r.size(); i++) {
    if (r[i].ok) {
      made++;
      p_treeCtrl->addToTree(EcceURL(r[i].url));
      notifyCreate(r[i].url);
      report += r[i].name + ": made" +
                (r[i].note.empty() ? string() : " (" + r[i].note + ")") + "\n";
    } else {
      report += r[i].name + ": not made: " + r[i].note + "\n";
    }
  }
  if (made) p_treeCtrl->refresh(container);
  report += "Select the new calculations and use Run Mgmt > Launch Selected.";
  if (outcome) *outcome = report;
}



vector<string> CalcMgr::anotherCodeSources(const vector<EcceURL>& rows)
{
  vector<string> sources;
  for (size_t i = 0; i < rows.size(); i++) {
    // The tree's listing first: the menu asks this, and off this machine
    // a lookup is a round trip (#1273).
    WxResourceTreeItemData *n = findNode(rows[i], false, true);
    Resource *r = n && n->getResource() ? n->getResource()
                                        : EDSIFactory::getResource(rows[i]);
    if ((dynamic_cast<ICalculation*>(r) && dynamic_cast<PropertyTask*>(r)) ||
        GromacsCalc::isRun(r))
      sources.push_back(rows[i].toString());
  }
  return sources;
}


/**
 * The codes Continue in Another Code offers: those ticked in Preferences >
 * Codes (#1049), then GROMACS from the user's own files.
 */
static vector<std::pair<string, string> > anotherCodeList()
{
  vector<std::pair<string, string> > codes;
  vector<ResourceType*> types =
      ResourceDescriptor::getResourceDescriptor().getResourceTypes();
  for (const WorkflowSteps::Code& c : WorkflowSteps::codes())
    for (size_t i = 0; i < types.size(); i++)
      if (types[i]->getName() == c.typeName && CodeChoice::typeShown(types[i])) {
        codes.push_back(std::make_pair(c.shortLabel, c.typeName));
        break;
      }
  //  Not a workflow step (yet): its setup is the user's files, asked for
  //  after the dialog.
  for (size_t i = 0; i < types.size(); i++)
    if (types[i]->getName() == "gromacs_md_run" && CodeChoice::shown("GROMACS"))
      codes.push_back(std::make_pair(string("GROMACS (from files)"),
                                     string("gromacs_md_run")));
  return codes;
}


/*!
 * Tools > New Calculations in Another Code (#1037).  The first calculation is made
 * from the first selected one and opened in the Calculation Editor, where the
 * user sets the theory, run type, basis set and launch settings once;
 * finishAnotherCode then copies that setup to the others through
 * Series::make, as ecce-series does, so the two cannot differ.
 */
void CalcMgr::OnAnotherCodeClick( wxCommandEvent& event )
{
  if (refuseDuringBatch("New in Another Code")) return;
  if (p_anotherDialog) {
    p_anotherDialog->Raise();
    return;
  }
  vector<string> sources = anotherCodeSources(launchSelection());
  if (sources.empty()) {
    setMessage("Select one or more calculations first.", WxFeedback::INFO);
    return;
  }
  vector<std::pair<string, string> > codes = anotherCodeList();
  if (codes.empty() && CodeChoice::hiddenCount() == 0) {
    setMessage("No code is registered.", WxFeedback::INFO);
    return;
  }
  const EcceURL here = EcceURL(sources[0]).getParent();
  AnotherCodeDialog dlg(this, (int)sources.size(), codes, here,
      [this, here](EcceURL& chosen) {
        FolderChooserDialog fc(this, _("Folder"),
            _("Make the new calculations in this folder:"), p_treeCtrl, here,
            [](const EcceURL&) { return string(); });
        if (fc.ShowModal() != wxID_OK) return false;
        chosen = fc.selectedUrl();
        return true;
      }, CodeChoice::hiddenCount());
  if (dlg.ShowModal() != wxID_OK) return;
  if (dlg.wantsMoreCodes()) {
    wxCommandEvent more(wxEVT_MENU, wxID_MORE_CODES);
    OnMoreCodesClick(more);
    return;
  }
  if (dlg.typeName() == "gromacs_md_run") {
    string mdp, gro, top, tpr;
    if (!askGromacsFiles(false, mdp, gro, top, tpr)) return;
    startDisabler();
    const string report = gromacsFromSources(mdp, gro, top, dlg.suffix(),
                                             dlg.folder(), sources);
    stopDisabler();
    setMessage(report, WxFeedback::INFO);
    return;
  }
  startAnotherCode(dlg.typeName(), dlg.suffix(), dlg.folder(), sources, true, 0);
}


// Each source's final structure replaces the coordinates of the user's .gro
// (same atoms in the same order); a source that does not fit is reported and
// its calculation removed.
string CalcMgr::gromacsFromSources(const string& mdp, const string& gro,
                                   const string& top, const string& suffix,
                                   const EcceURL& folderIn,
                                   const vector<string>& sources)
{
  if (sources.empty()) return "no calculations";
  const EcceURL folder = folderIn.toString().empty()
                             ? EcceURL(sources[0]).getParent() : folderIn;
  Resource *parent = EDSIFactory::getResource(folder);
  if (!parent) return "no such folder";
  string report;
  int made = 0;
  for (size_t i = 0; i < sources.size(); i++) {
    string name, why, message;
    Fragment *frag = Series::structure(sources[i], suffix, name, why);
    if (!frag) {
      report += name + ": not made: " + why + "\n";
      continue;
    }
    const string url = createGromacsRun(parent, mdp, gro, top, "", message,
                                        name);
    Resource *r = url.empty() ? 0 : EDSIFactory::getResource(EcceURL(url));
    TaskJob *run = dynamic_cast<TaskJob*>(r);
    if (!run) {
      report += name + ": not made: " + message + "\n";
    } else if (!GromacsCalc::setStructure(run, *frag, why)) {
      r->remove();
      report += name + ": not made: " + why + "\n";
    } else {
      run->setState(ResourceDescriptor::STATE_READY);
      made++;
      report += r->getName() + ": made, Ready" +
                (message.empty() ? string() : " (" + message + ")") +
                "\nurl=" + url + "\n";
    }
    delete frag;
  }
  if (made) {
    if (WxResourceTreeItemData *node = findNode(folder, true, true))
      p_treeCtrl->refresh(node);
  }
  return report;
}


void CalcMgr::startAnotherCode(const string& typeName, const string& suffix,
                               const EcceURL& folderIn,
                               const vector<string>& sources, bool interactive,
                               string *outcome)
{
  string report;
  if (sources.empty()) {
    if (outcome) *outcome = "no calculations";
    return;
  }
  const EcceURL folder = folderIn.toString().empty()
                             ? EcceURL(sources[0]).getParent() : folderIn;
  Series::Outcome o = Series::first(typeName, folder, sources[0], suffix);
  if (!o.ok) {
    report = o.name + ": not made: " + o.note;
    setMessage(report, WxFeedback::INFO);
    if (outcome) *outcome = report;
    return;
  }
  WxResourceTreeItemData *container = findNode(folder, true, true);
  p_treeCtrl->addToTree(EcceURL(o.url));
  notifyCreate(o.url);
  if (container) p_treeCtrl->refresh(container);
  p_anotherFirst = o.url;
  p_anotherSuffix = suffix;
  p_anotherRest.assign(sources.begin() + 1, sources.end());
  startApp("CalculationEditor", 0, o.url);
  report = o.name + ": made, open in the Calculation Editor";
  if (!p_anotherRest.empty())
    report += "; " + std::to_string(p_anotherRest.size()) +
              " more to make from its setup";
  if (!o.note.empty()) report += ".\n" + o.note;
  if (outcome) *outcome = report + "\nurl=" + o.url;
  if (p_anotherRest.empty()) {
    p_anotherFirst.clear();
    setMessage(report, WxFeedback::INFO);
    return;
  }
  setMessage(report, WxFeedback::INFO);
  if (!interactive) return;
  // The editor is a separate program, so the Organizer cannot see it close:
  // this window stays until the user says the setup is done.
  wxDialog *d = new wxDialog(this, wxID_ANY, _("New in Another Code"),
                             wxDefaultPosition, wxDefaultSize,
                             wxDEFAULT_DIALOG_STYLE);
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  top->Add(new wxStaticText(d, wxID_ANY, wxString::FromUTF8((
      "Set up " + o.name + " in the Calculation Editor and save it.\n"
      "Then make the other " + std::to_string(p_anotherRest.size()) +
      (p_anotherRest.size() == 1 ? " calculation" : " calculations") +
      " with the same setup.").c_str())), 0, wxALL, 12);
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  wxButton *go = new wxButton(d, wxID_OK, _("Make the Others"));
  wxButton *cancel = new wxButton(d, wxID_CANCEL, _("Cancel"));
  row->Add(go, 0, wxRIGHT, 8);
  row->Add(cancel, 0);
  top->Add(row, 0, wxALIGN_RIGHT | wxALL, 12);
  d->SetSizerAndFit(top);
  p_anotherDialog = d;
  go->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    wxDialog *dd = p_anotherDialog;
    p_anotherDialog = 0;
    if (dd) dd->Destroy();
    finishAnotherCode(0);
  });
  cancel->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    wxDialog *dd = p_anotherDialog;
    p_anotherDialog = 0;
    if (dd) dd->Destroy();
    setMessage("The other calculations were not made.", WxFeedback::INFO);
    p_anotherFirst.clear();
    p_anotherRest.clear();
  });
  d->Show();
}


void CalcMgr::finishAnotherCode(string *outcome)
{
  if (p_anotherFirst.empty()) {
    if (outcome) *outcome = "nothing waiting";
    return;
  }
  const EcceURL first(p_anotherFirst);
  const vector<string> rest = p_anotherRest;
  const string suffix = p_anotherSuffix;
  p_anotherFirst.clear();
  p_anotherRest.clear();
  string report, why;
  // The editor writes the deck on Save; a setup left unsaved gets it here.
  if (!Series::makeReady(first, why))
    report = first.getFilePathTail() + ": not ready: " + why + "\n";
  vector<Series::Outcome> r = Series::make(first, first.getParent(), rest, 0, 0, suffix);
  int made = 0;
  string notes;
  for (size_t i = 0; i < r.size(); i++) {
    if (r[i].ok) {
      made++;
      p_treeCtrl->addToTree(EcceURL(r[i].url));
      notifyCreate(r[i].url);
      if (!r[i].note.empty()) notes += "\n" + r[i].name + ": " + r[i].note;
    } else {
      notes += "\n" + r[i].name + ": not made: " + r[i].note;
    }
  }
  if (WxResourceTreeItemData *container = findNode(first.getParent(), true, true))
    p_treeCtrl->refresh(container);
  report += std::to_string(made) + " of " + std::to_string(rest.size()) +
            " more made from " + first.getFilePathTail() + ", Ready" + notes;
  if (made) report += "\nSelect them and use Run Mgmt > Launch Selected.";
  setMessage(report, WxFeedback::INFO);
  if (outcome) *outcome = report;
}



void CalcMgr::createFukui(const EcceURL& url, string *outcome)
{
  string report, notes;
  int made = 0;
  {
    wxBusyCursor busy;
    for (const Series::Outcome& o : Series::makeFukui(url)) {
      if (o.ok) {
        made++;
        p_treeCtrl->addToTree(EcceURL(o.url));
        notifyCreate(o.url);
      }
      notes += "\n" + o.name + (o.ok ? ": " : ": not made: ") + o.note;
    }
    if (made)
      if (WxResourceTreeItemData *container = findNode(url.getParent(), true, true))
        p_treeCtrl->refresh(container);
  }
  report = made ? "Made for the Fukui functions of " + url.getFilePathTail() +
                  ", ready, not launched:" + notes +
                  "\nLaunch them and keep their names. When they are finished, open " +
                  url.getFilePathTail() + " in the Viewer and choose Surfaces."
                : "No Fukui calculations made:" + notes;
  setMessage(report, made ? WxFeedback::INFO : WxFeedback::WARNING);
  if (outcome) *outcome = report;
}


void CalcMgr::refineEnsemble(const EcceURL& source, const EcceURL& templ, string *outcome)
{
  Series::Outcome o;
  {
    wxBusyCursor busy;
    o = Series::refineEnsemble(source, templ);
  }
  string report;
  if (o.ok) {
    p_treeCtrl->addToTree(EcceURL(o.url));
    notifyCreate(o.url);
    if (WxResourceTreeItemData *container = findNode(source.getParent(), true, true))
      p_treeCtrl->refresh(container);
    if (templ.toString().empty()) startApp("CalculationEditor", 0, o.url);
    report = "Made " + o.name + (templ.toString().empty()
        ? ": open it and set the method in the Calculation Editor."
        : ", ready, not launched.");
  } else {
    report = "No refinement made: " + o.note;
  }
  setMessage(report, o.ok ? WxFeedback::INFO : WxFeedback::WARNING);
  if (outcome) *outcome = report;
}


void CalcMgr::screenSites(const EcceURL& templ, bool dialog, bool vacancy,
                          const string& element, double minHost, double minSep,
                          double maxDist, string *outcome)
{
  const string why = SiteScreen::templateProblem(templ);
  if (!why.empty()) {
    if (outcome) *outcome = why;
    if (dialog)
      wxMessageBox(wxString::FromUTF8(why.c_str()), _("Screen Sites with MLP (MACE)"),
                   wxOK | wxICON_INFORMATION, this);
    return;
  }
  SiteScreen::Options opt;
  opt.vacancy = vacancy;
  opt.element = element;
  opt.minHost = minHost;
  opt.minSep = minSep;
  opt.maxDist = maxDist;
  if (dialog) {
    WxResourceTreeItemData *n = findNode(templ, true, true);
    SiteScreenDialog dlg(this, wxString::FromUTF8(n ? n->getResource()->getName().c_str() : "host"), "");
    if (dlg.ShowModal() != wxID_OK) return;
    opt.vacancy = dlg.vacancy();
    opt.element = dlg.element();
    opt.minHost = dlg.minHost();
    opt.minSep = dlg.minSep();
    opt.maxDist = dlg.maxDist();
  }
  wxBusyCursor busy;
  SiteScreen::MadeSites r = SiteScreen::make(templ, opt);
  string report;
  for (size_t i = 0; i < r.outcomes.size(); i++) {
    if (r.outcomes[i].ok) notifyCreate(r.outcomes[i].url);
    report += r.outcomes[i].name + (r.outcomes[i].ok ? ": made" : ": not made: " + r.outcomes[i].note) + "\n";
  }
  WxResourceTreeItemData *node = findNode(templ, true, true);
  WxResourceTreeItemData *container = node ? nearestContainer(node, 0) : 0;
  if (r.ok && container) p_treeCtrl->refresh(container);
  report += r.message;
  if (r.ok) report += "\nSelect the folder and use Run > Launch Selected, then Site Screening Results.";
  if (outcome) *outcome = report;
  if (dialog)
    wxMessageBox(wxString::FromUTF8(report.c_str()), _("Screen Sites with MLP (MACE)"),
                 wxOK | (r.ok ? wxICON_INFORMATION : wxICON_WARNING), this);
}


void CalcMgr::siteResults(const EcceURL& at, bool interactive, string *outcome)
{
  wxBusyCursor busy;
  SiteScreen::Report r = SiteScreen::results(at, true);
  string text = r.message + "\n";
  for (size_t i = 0; i < r.rows.size(); i++) {
    char b[200];
    const SiteScreen::Row& w = r.rows[i];
    if (w.finished) snprintf(b, sizeof b, "%s: %.4f eV%s", w.name.c_str(), w.host ? 0.0 : w.de,
                             w.converged ? "" : " (not converged)");
    else snprintf(b, sizeof b, "%s: %s", w.name.c_str(), w.state.c_str());
    text += string(b) + (w.env.empty() ? "" : "  " + w.env) + "\n";
  }
  if (!r.resultsUrl.empty()) {
    notifyCreate(r.resultsUrl);
    WxResourceTreeItemData *node = findNode(EcceURL(r.folderUrl), true, true);
    if (node) p_treeCtrl->refresh(node);
    text += "Open the results calculation in the Builder: Geometry > Sites.";
  }
  if (outcome) *outcome = text;
  if (interactive)
    wxMessageBox(wxString::FromUTF8(text.c_str()), _("Site Screening Results"),
                 wxOK | (r.ok ? wxICON_INFORMATION : wxICON_WARNING), this);
}


void CalcMgr::OnReparseOutputsClick( wxCommandEvent& event )
{
  reparseOutputs(launchSelection(), true);
}


void CalcMgr::reparseOutputs(const vector<EcceURL>& urls, bool interactive,
                             string *outcome, vector<string> *results)
{
  //  The progress dialog appears only when the copying of the stored
  //  outputs has taken a moment; a single small calculation never shows it.
  const auto t0 = std::chrono::steady_clock::now();
  wxProgressDialog *pd = 0;
  string report;
  int ok = 0;
  for (size_t i = 0; i < urls.size(); i++) {
    WxResourceTreeItemData *item = findNode(urls[i], true, true);
    TaskJob *task = item ? dynamic_cast<TaskJob*>(item->getResource()) : 0;
    if (!task) {
      if (results)
        results->push_back(urls[i].toString() + "\t" + urls[i].toString() +
                           "\trefused\tnot a calculation in this session");
      continue;
    }
    if (interactive && urls.size() > 1 && !pd &&
        std::chrono::steady_clock::now() - t0 > std::chrono::seconds(1))
      pd = new wxProgressDialog("Re-Parse Outputs", "Starting...",
                                (int)urls.size(), this,
                                wxPD_CAN_ABORT | wxPD_AUTO_HIDE | wxPD_SMOOTH);
    if (pd && !pd->Update((int)i, wxString::FromUTF8(("Re-parsing " + task->getName()).c_str())))
      break;
    string message;
    const bool done = JobCatchUp::reparse(task, message);
    if (done) {
      ok++;
      p_reparsing[task->getURL().toString()] = task->getName();
    }
    report += task->getName() + (done ? ": started: " : ": skipped: ") +
              message + "|";
    if (results)
      results->push_back(task->getName() + "\t" + task->getURL().toString() +
                         (done ? "\tstarted\t" : "\trefused\t") + message);
  }
  if (pd) { pd->Update((int)urls.size()); delete pd; }
  if (ok)
    setMessage("Re-parsing " + std::to_string(p_reparsing.size()) +
               (p_reparsing.size() == 1 ? " calculation..." : " calculations..."),
               WxFeedback::INFO);
  else if (interactive)
    setMessage("No calculation was re-parsed", WxFeedback::ERROR);
  if (outcome) *outcome = "ok " + report;
}


void CalcMgr::reparseFinished(const EcceURL& url, const string& result)
{
  auto it = p_reparsing.find(url.toString());
  if (it == p_reparsing.end()) return;
  if (result == "done") p_reparseDone++;
  else p_reparseFailed.push_back(it->second);
  p_reparsing.erase(it);
  if (!p_reparsing.empty()) return;

  string msg = "Re-parse finished: " + std::to_string(p_reparseDone) + " done";
  if (!p_reparseFailed.empty()) {
    msg += ", " + std::to_string(p_reparseFailed.size()) + " failed (";
    for (size_t i = 0; i < p_reparseFailed.size(); i++)
      msg += (i ? ", " : "") + p_reparseFailed[i];
    msg += "; see their run logs)";
  }
  setMessage(msg, p_reparseFailed.empty() ? WxFeedback::INFO
                                          : WxFeedback::WARNING);
  if (getenv("ECCE_TEST_ORGANIZER"))
    fprintf(stderr, "REPARSE: %s\n", msg.c_str());
  p_reparseDone = 0;
  p_reparseFailed.clear();
}


void CalcMgr::reconnectSelected(const vector<EcceURL>& urls, bool interactive,
                                string *outcome, const string& shot, bool listOnly,
                                vector<string> *lines, const string& readyJobId)
{
  vector<TaskJob*> tasks;
  for (size_t i = 0; i < urls.size(); i++) {
    WxResourceTreeItemData *item = findNode(urls[i], true, true);
    TaskJob *task = item ? dynamic_cast<TaskJob*>(item->getResource()) : 0;
    if (!task) continue;
    // A Ready calculation was never submitted from here: its job id, if the
    // job is in the queue, is asked for once and attached as ecce-reconnect
    // jobid=N does, which makes it an ordinary Submitted row below.
    if (!listOnly && shot.empty() && task->getState() == ResourceDescriptor::STATE_READY &&
        (interactive || !readyJobId.empty())) {
      string id = readyJobId;
      if (id.empty()) {
        if (const char *t = getenv("ECCE_TEST_RECONNECT_JOBID")) id = t;
        else {
          ewxTextEntryDialog ask(this,
              "Job ID of " + item->getName() + " in the queue.\n"
              "The calculation was not submitted from ECCE.\n"
              "Leave empty or Cancel to skip it.",
              "Reconnect Selected: Job ID", "", wxOK | wxCANCEL);
          if (ask.ShowModal() == wxID_OK) id = ask.GetValue().ToStdString();
        }
      }
      id.erase(0, id.find_first_not_of(" \t"));
      id.erase(id.find_last_not_of(" \t") + 1);
      string why;
      if (!id.empty() && attachJobId(task, id, why)) updateUrl(urls[i]);
      else if (!id.empty() && lines)
        lines->push_back(item->getName() + "\tno\t" + why);
    }
    tasks.push_back(task);
  }
  if (tasks.empty()) {
    if (outcome) *outcome = "no calculations";
    return;
  }
  vector<ReconnectSelected::Row> rows = ReconnectSelected::plan(tasks);
  if (listOnly) {
    if (outcome) {
      string r = ReconnectSelected::listing(rows);
      for (size_t i = 0; i < r.size(); i++) if (r[i] == '\n') r[i] = ';';
      *outcome = "ok " + r;
    }
    return;
  }
  bool go = true;
  if (interactive || !shot.empty())
    go = ReconnectSelected::confirm(this, rows, shot);
  if (!go) {
    if (outcome) *outcome = "not reconnected";
    return;
  }
  // AuthCache is GUI-thread-owned. Remote recovery may be running on an
  // Organizer worker, so marshal its read back to the application thread.
  const JobCatchUp::AuthDataFn authData = [](const string& url) {
    if (wxThread::IsMain()) {
      RCommand::applyDeferredPassCache();
      return AuthCache::getCache().pipeDataFor(vector<string>(1, url));
    }
    std::promise<string> answer;
    wxTheApp->CallAfter([url, &answer]() {
      string data;
      try {
        RCommand::applyDeferredPassCache();
        data = AuthCache::getCache().pipeDataFor(vector<string>(1, url));
      } catch (...) {}
      answer.set_value(data);
    });
    return answer.get_future().get();
  };
  // One at a time, rows of a machine together: the first login makes the
  // connection (and the per-host lock) that the later jobs and their job
  // stores reuse, so one machine asks once.
  OpenSshTransport::forgetMasterAttempts();
  wxWeakRef<CalcMgr> here(this);
  ReconnectSelected::run(this, rows, interactive,
      [this, authData, here](ReconnectSelected::Row& r, wxProgressDialog *pd) {
        EcceURL url(r.plan.url);
        // A Waiting job can still have its eccejobmaster, restarting the store.
        if (r.task->getState() != ResourceDescriptor::STATE_WAITING ||
            WaitingJobs::watched(url.toString())) {
          JMSMessage *msg = newMessage();
          msg->addProperty("url", url.toString());
          publish("ecce_ejs_kill", *msg);
          delete msg;
          const bool stopped = stopOldMonitor(url);
          if (!here) return false;
          if (!stopped) {
            r.outcome = "previous monitor still running";
            return false;
          }
        }
        bool ok = false;
        if (!waitFor([&](ReconnectSelected::Wait& wait) {
              ok = JobCatchUp::reconnect(r.task, r.outcome, wait.login(pd),
                                         wait.remote(pd), false, authData);
            })) return false;
        if (ok) {
          p_contact.erase(progressKey(url));
          p_machineCheck.erase(progressKey(url));
        }
        updateUrl(url);
        return ok;
      });
  if (!here) {
    if (lines)
      for (const ReconnectSelected::Row& r : rows)
        lines->push_back(r.plan.name + (r.ok ? "\tok\t" : "\tno\t") +
                         (r.ok ? "" : WINDOW_GONE));
    return;
  }
  if (interactive) ReconnectSelected::showResults(this, rows);
  if (lines) {
    for (size_t i = 0; i < rows.size(); i++) {
      const ReconnectSelected::Row& r = rows[i];
      if (r.eligible() && r.attempted && r.ok)
        lines->push_back(r.plan.name + "\tok\t" + r.task->jobdata().jobid);
      else
        lines->push_back(r.plan.name + "\tno\t" +
            (!r.eligible() ? r.plan.problem
             : !r.attempted ? string("not attempted") : r.outcome));
    }
  }
  if (outcome) {
    string r = ReconnectSelected::report(rows);
    for (size_t i = 0; i < r.size(); i++) if (r[i] == '\n') r[i] = '|';
    *outcome = "ok " + r;
  }
}


// Asked from a launch step's worker thread: the window opens on this one.
bool CalcMgr::getAuthorization(AuthEvent& event)
{
  if (wxThread::IsMain())
    return WxDavAuth::getAuthorization(event);
  std::promise<bool> answer;
  //  The step waits on the answer: a throw must still give one.
  wxTheApp->CallAfter([this, &event, &answer]() {
    bool ok = false;
    try { ok = WxDavAuth::getAuthorization(event); } catch (...) {}
    answer.set_value(ok);
  });
  return answer.get_future().get();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_DUPLICATE3
 *
 * Like Duplicate with Final Geometry, and the duplicate also carries
 * the source's final orbitals, which belong to that geometry.
 */
void CalcMgr::OnDuplicate3Click( wxCommandEvent& event )
{
  startDisabler();
  FrameHold hold(this);

  if (getSelection()) {
    WxResourceTreeItemData * sel = findNode(p_currentSelection[0], false, true);
    TaskJob *source = dynamic_cast<TaskJob*>(sel->getResource());
    string why;
    if (source == 0) {
      p_feedback->clearMessage();
      setMessage("Duplicate is only applicable to calculations.");
    } else if (!OrbitalGuess::available(source, why)) {
      p_feedback->clearMessage();
      setMessage(why, WxFeedback::WARNING);
    } else if (!(why = bandWithoutTs(dynamic_cast<PropertyTask*>(source))).empty()) {
      p_feedback->clearMessage();
      setMessage("Nothing was copied: " + why + ".", WxFeedback::WARNING);
    } else {
      WxResourceTreeItemData *dup = duplicate(sel, true);
      if (dup) {
        resetWithLastGeom(dup);
        TaskJob *task = dynamic_cast<TaskJob*>(dup->getResource());
        if (task) {
          //  A deck copied from the source has no MORead in it: have the
          //  Calculation Editor generate it again.
          if (task->getState() != ResourceDescriptor::STATE_CREATED)
            task->resetForRerun(ResourceDescriptor::STATE_CREATED);
          if (!OrbitalGuess::attach(task, source, why)) {
            p_feedback->clearMessage();
            setMessage("The duplicate was made without the orbitals. " + why,
                       WxFeedback::WARNING);
          }
        }
        onSelectionChange(true);
      }
    }
  }

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_CUT
 *
 * The cut implementation will only support paste once after cut.
 * The reason for doing this is that the clipboard will only save
 * the reference to the real objects and once the original objects
 * are deleted after first paste, it is not easy to update the
 * clipboard content to do another paste. Windows file explorer
 * will paste only once after each cut. Also files will not be deleted
 * instantly after cut unless paste is clicked.
 * @todo Need to think about the representation of the nodes after
 * they were cut. Windows will dime out the icon and font, what do
 * we do?
 */
void CalcMgr::OnCutClick( wxCommandEvent& event )
{
  if (refuseDuringBatch("Cut")) return;
  if (selectionHasSystemFolder()) return;
  startDisabler();

  copySelectionToClipboard(true);

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_COPY
 */
void CalcMgr::OnCopyClick( wxCommandEvent& event )
{
  startDisabler();

  copySelectionToClipboard(false);

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_PASTE
 *
 * Copy or move over the files that are in clipboard.
 * The destination is the current selection in the treectrl and
 * it will ignore the selection in the right hand side panel.
 */
void CalcMgr::OnPasteClick( wxCommandEvent& event )
{
  if (refuseDuringBatch("Paste")) return;
  startDisabler();

  paste();

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_DELETE
 *
 * To get the current selection is pretty tricky, it is possible that user
 * select some node in the treectrl, it is also possible that user select
 * some node from the table view on the right hand side panel. Should have
 * a general util to return the selection.
 * Need to think about multi-selection problem too.
 */
void CalcMgr::OnDeleteClick( wxCommandEvent& event )
{
  if (refuseDuringBatch("Delete")) return;
  if (selectionHasSystemFolder()) return;
  startDisabler();

  deleteSelection();

  stopDisabler();
}


/**
 * Start rename the currently selected file or folder
 *
 * Ignore multi-selection in panel
 */
void CalcMgr::OnRenameClick( wxCommandEvent& event )
{
  if (selectionHasSystemFolder()) return;
  startDisabler();

  // It needs to be a single selection
  if (getSelection()) {
    EcceURL oldUrl = p_currentSelection[0];
    bool selectFromTree = (oldUrl == p_treeCtrl->getSelection()->getUrl());
    WxResourceTreeItemData * node = findNode(oldUrl, false);
    Resource * res = node->getResource();
    ResourceType * resType = res->getDescriptor();
    string newName;

    // special STTR reaction rate study logic to prevent renaming the
    // reactant/product/transition-state calculations because that corrupts
    // the reaction study. getResource() can legitimately return null
    // (same class of gap fixed elsewhere in run management this
    // session) -- guard rather than crash renaming over inapplicable
    // reaction-study logic.
    Resource *parent = EDSIFactory::getResource(res->getURL().getParent());
    if (parent != 0 &&
        parent->getApplicationType() == ResourceDescriptor::AT_REACTION_STUDY) {
      string name = res->getName();
      if (name=="Transition-State" ||
          name=="Reactant1" || name=="Reactant2" ||
          name=="Product1" || name=="Product2") {
        string msg = "Can not rename reaction study calculation \"" +
                     name + "\".";
        ewxMessageDialog dlg(this, msg, "Rename Not Allowed!",
                             wxOK|wxICON_EXCLAMATION, wxDefaultPosition);
        dlg.ShowModal();

        stopDisabler();
        return; 
      }
    }

    // Prompt for new legal name
    bool showInvalidMsg = false;
    string invalidMsg = "A name may contain only letters, digits, "
      "'.', '_' and '-'.\n\n";
    while (true) {
      newName = oldUrl.getFilePathTail();
      string infoStr = "Please enter the new name for " +
        resType->getLabel() + ":";
      if (showInvalidMsg)
        infoStr = invalidMsg + infoStr;
      ewxTextEntryDialog dialog(this, infoStr, "Rename " + resType->getLabel(),
                                newName, wxOK | wxCANCEL);
      dialog.spacesToUnderscores();
      if (dialog.ShowModal() == wxID_OK) {
        newName = dialog.GetValue();
        // Quit the loop if it is a legal name
        if (resType->isValidResourceName(newName))
          break;
        else
          showInvalidMsg = true;
      }
      else {
        // Cancel clicked, return without doing anything
        stopDisabler();
        return; 
      }
    }

    // If the new name is different from old name, make the move..
    if (newName != oldUrl.getFilePathTail()) {
      EcceURL newUrl = oldUrl.getParent().getChild(newName);
      if (refuseMoveOfActiveJob(res, "Rename")) {
        stopDisabler();
        return;
      }
      if (res->move(newUrl)) {
        // Refresh the moved node
        p_treeCtrl->refresh(node);

        WxResourceTreeItemData * parent = findNode(oldUrl.getParent(),
                                                   false, true);
        p_treeCtrl->SortChildren(parent->GetId());

        setContextPanel();
        if (!selectFromTree) {
          p_contextPanel->selectResource(newUrl);
        }
        else {
          EDSIServerCentral servers;
          p_feedback->setContextLabel(servers.mapURLtoName(newUrl));
          p_hlist->pop();
          p_hlist->add(newUrl.toString());
        }

        // tell others about it
        notifyRename(oldUrl.toString(),
                     newUrl.toString(),
                     resType->getContentType());
      } else {
        ewxMessageDialog dlg(this, res->messages(),
                             "Rename Failed!", wxOK|wxICON_EXCLAMATION, 
                             wxDefaultPosition);
        dlg.ShowModal();
      }
    }
  }

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_FIND
 */
void CalcMgr::OnFindClick( wxCommandEvent& event )
{
  if(p_find == (WxFind*)0) {
    p_find = new WxFind(winParent()); onHost(p_find); p_find->setOwner(this);
  }
  p_find->Show(true);
  updateFindDlg();
  p_find->Raise();
}


/**
 * Edit > Preferences.  Built on first use; closing only hides it, and the
 * frame is owned by this one.
 */
void CalcMgr::OnPreferencesClick( wxCommandEvent& event )
{
  if (p_prefs == (GlobalPrefs*)0) {
    p_prefs = new GlobalPrefs(winParent()); onHost(p_prefs);
  }
  p_prefs->Show(true);
  p_prefs->Raise();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_REFRESH
 */
void CalcMgr::OnRefreshClick( wxCommandEvent& event )
{
  startDisabler();

  refresh();

  stopDisabler();
}


/*!
 * Prompt user for a file to upload.
 * Multiple selection in this case will pick one file to upload, and place it
 * in all of the selected places in the tree.
 */
void CalcMgr::OnUploadClick( wxCommandEvent& event )
{
  startDisabler();

  // get last location as preference
  Preferences prefs("Organizer");

  string dir, file;
  prefs.getString("Organizer.UploadDir", dir);
  prefs.getString("Organizer.UploadFile", file);

  if (dir != "") {
    SFile dirfile(dir);
    if (!dirfile.exists()) dir = Ecce::realUserHome();
  } else {
    dir = Ecce::realUserHome();
  }
  if (file != "") {
    SFile fileFile(dir + "/" + file);
    if (!fileFile.exists()) file = "";
  }

  ewxFileDialog *dlg = new ewxFileDialog(this,
                                         "Select file to upload", dir, 
                                         file,
                                         "All Files|*",
                                         wxFD_OPEN, wxDefaultPosition);
  dlg->SetFilterIndex(1);
  if (dlg->ShowModal() == wxID_OK) {
    // access the file to upload through an SFile
    string path = dlg->GetPath().ToStdString();
    SFile *file = new SFile(path);

    // Upload to selected folder in the tree
    EcceURL url = upload(p_treeCtrl->getSelection(), file);

    if (url != EcceURL())
      updateAddNode(url);

    // clean up the SFile pointer before going out of scope
    delete file;
  }

  // save the last directory and filename to calcmgr preferences
  string directory = dlg->GetDirectory().ToStdString();
  prefs.setString("Organizer.UploadDir", directory);
  string filename = dlg->GetFilename().ToStdString();
  prefs.setString("Organizer.UploadFile", filename.c_str());
  prefs.saveFile();

  dlg->Destroy();

  stopDisabler();
}


/*!
 * Prompt user for a file to download.
 * If multiple selections, user is prompted each time for where they'd like to
 * put the file currently being downloaded.
 * @todo do we allow the recursive download of children?
 * @todo does multiple selection make sense?
 */
void CalcMgr::OnDownloadClick( wxCommandEvent& event )
{
  startDisabler();

  // get tree item data
  getSelection();
  vector<EcceURL>::iterator itor = p_currentSelection.begin();
  for (; itor != p_currentSelection.end(); itor++) {
    download(findNode(*itor, false, true));
  }

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_IMPORT
 */
void CalcMgr::OnImportClick( wxCommandEvent& event )
{
  startDisabler();

  WxCalcImport *dlg = new WxCalcImport(this);
  const string path = dlg->chooseFile();
  dlg->Destroy();
  // The project selected now: the selection can move while the file is read.
  if (WxResourceTreeItemData *sel = p_treeCtrl->getSelection())
    p_importProject = sel->getUrl();
  if (!path.empty() && !waitFor([&](ReconnectSelected::Wait& wait) {
        WxCalcImport::importFile(path, this, wait.remote());
      })) return;
  p_importProject = EcceURL();

  stopDisabler();
}


// The study goes into the project enclosing the selection, named after
// the directory (project names allow no spaces).
string CalcMgr::importGromacsFrom(const string& runDir, string& message)
{
  WxResourceTreeItemData *node = p_treeCtrl->getSelection();
  while (node && node->getResource() &&
         (!node->getResource()->getDescriptor() ||
          node->getResource()->getDescriptor()->getName() != "project")) {
    WxResourceTreeItemData *up = p_treeCtrl->getParent(node);
    node = (up == node) ? 0 : up;
  }
  if (!node || !node->getResource()) {
    message = "Select a project to import the GROMACS run into.";
    return "";
  }
  string name = runDir;
  while (name.size() > 1 && name[name.size() - 1] == '/')
    name.erase(name.size() - 1);
  name = name.substr(name.find_last_of('/') + 1);
  for (size_t i = 0; i < name.size(); i++)
    if (!isalnum((unsigned char)name[i]) && name[i] != '_' && name[i] != '-')
      name[i] = '_';
  if (name.empty()) name = "GROMACS_Import";
  // Asked of the data server: the tree's cached children may not list a
  // study imported a moment ago.
  EDSI *edsi = EDSIFactory::getEDSI(node->getResource()->getURL());
  name = edsi->uniqueName(name, "_%d");
  delete edsi;
  string made = importGromacsRun(node->getResource(), name, runDir, message);
  p_treeCtrl->refresh(node);
  return made;
}


// The run goes into the project enclosing the selection.
string CalcMgr::newGromacsRunFrom(const string& mdp, const string& structure,
                                  const string& top, const string& tpr,
                                  string& message)
{
  WxResourceTreeItemData *node = p_treeCtrl->getSelection();
  while (node && node->getResource() &&
         (!node->getResource()->getDescriptor() ||
          node->getResource()->getDescriptor()->getName() != "project")) {
    WxResourceTreeItemData *up = p_treeCtrl->getParent(node);
    node = (up == node) ? 0 : up;
  }
  if (!node || !node->getResource()) {
    message = "Select a project to make the GROMACS run in.";
    return "";
  }
  string made = createGromacsRun(node->getResource(), mdp, structure, top,
                                 tpr, message);
  p_treeCtrl->refresh(node);
  if (!made.empty()) {
    setContextPanel();
    p_contextPanel->selectResource(EcceURL(made));
  }
  return made;
}


// Each file is asked for in the folder of the one before.
bool CalcMgr::askGromacsFiles(bool allowTpr, string& mdp, string& gro,
                              string& top, string& tpr)
{
  mdp.clear(); gro.clear(); top.clear(); tpr.clear();
  wxFileDialog first(this, allowTpr ? _("GROMACS run input (.mdp or ready .tpr)")
                                    : _("GROMACS run input (.mdp)"),
                     wxEmptyString, wxEmptyString,
                     allowTpr ? _("GROMACS run input (*.mdp;*.tpr)|*.mdp;*.tpr")
                              : _("GROMACS run input (*.mdp)|*.mdp"),
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST);
  if (first.ShowModal() != wxID_OK) return false;
  const string chosen(first.GetPath().mb_str());
  if (chosen.size() > 4 && chosen.compare(chosen.size() - 4, 4, ".tpr") == 0) {
    tpr = chosen;
    return true;
  }
  mdp = chosen;
  wxFileDialog s(this, _("Starting structure (.gro)"), first.GetDirectory(),
                 wxEmptyString, _("Structure (*.gro)|*.gro"),
                 wxFD_OPEN | wxFD_FILE_MUST_EXIST);
  if (s.ShowModal() != wxID_OK) return false;
  gro = string(s.GetPath().mb_str());
  wxFileDialog tp(this, _("Topology (.top)"), s.GetDirectory(), wxEmptyString,
                  _("Topology (*.top)|*.top"),
                  wxFD_OPEN | wxFD_FILE_MUST_EXIST);
  if (tp.ShowModal() != wxID_OK) return false;
  top = string(tp.GetPath().mb_str());
  return true;
}


void CalcMgr::OnNewGromacsRunClick( wxCommandEvent& event )
{
  string mdp, gro, top, tpr;
  if (!askGromacsFiles(true, mdp, gro, top, tpr)) return;
  startDisabler();
  string message;
  string made = newGromacsRunFrom(mdp, gro, top, tpr, message);
  if (made.empty())
    setMessage(message, WxFeedback::ERROR);
  else
    setMessage("The GROMACS calculation is made and Ready to launch. " + message,
               WxFeedback::INFO);
  stopDisabler();
}


WxResourceTreeItemData * CalcMgr::gromacsStudyNode()
{
  WxResourceTreeItemData *node = p_treeCtrl->getSelection();
  while (node) {
    Resource *r = node->getResource();
    if (r && r->getDescriptor() &&
        r->getDescriptor()->getName() == "gromacs_md_study")
      return node;
    WxResourceTreeItemData *up = p_treeCtrl->getParent(node);
    node = (up == node) ? 0 : up;
  }
  return 0;
}


void CalcMgr::OnStudyFilesClick( wxCommandEvent& event )
{
  WxResourceTreeItemData *study = gromacsStudyNode();
  if (!study) {
    setMessage("Select a GROMACS study first.", WxFeedback::INFO);
    return;
  }
  wxArrayString kinds;
  kinds.Add(_("Minimisation"));
  kinds.Add(_("Equilibrate"));
  kinds.Add(_("Dynamics"));
  wxSingleChoiceDialog pick(this, _("The files become this task of the study:"),
                            _("Import Files into Study"), kinds);
  if (pick.ShowModal() != wxID_OK) return;
  static const char *names[] = { "optimize", "equilibrate", "dynamics" };
  string mdp, gro, top, tpr;
  if (!askGromacsFiles(false, mdp, gro, top, tpr)) return;
  startDisabler();
  string message;
  string made = createGromacsRun(study->getResource(), mdp, gro, top, "",
                                 message, "", names[pick.GetSelection()]);
  p_treeCtrl->refresh(study);
  if (made.empty())
    setMessage(message, WxFeedback::ERROR);
  else
    setMessage("The files are a task of the study, Ready to launch after the "
               "task before it. " + message, WxFeedback::INFO);
  stopDisabler();
}


void CalcMgr::OnImportGromacsClick( wxCommandEvent& event )
{
  wxDirDialog dlg(this, _("Choose the directory of the GROMACS run"));
  if (dlg.ShowModal() != wxID_OK) return;
  startDisabler();
  string message;
  string made = importGromacsFrom(string(dlg.GetPath().mb_str()), message);
  if (made.empty() || !message.empty())
    setMessage(message, WxFeedback::ERROR);
  else
    setMessage("The GROMACS run is imported; its properties appear shortly.",
               WxFeedback::INFO);
  stopDisabler();
}


/**
 * The shipped example calculations are program outputs (data/client/examples/
 * <set>/[<topic>/]<example>; a code pack has examples/<set>/ in the same
 * form, #475), imported as any output is.  Each set goes into
 * its own project below the project "Examples", its topics into projects
 * below that: Examples/<Set>/<Topic>/<calculation>.  Asking again selects
 * the set, so a user's own copy is never overwritten.  The set project's
 * "ecce:exampleSet" metadata says which version of the example sets it was
 * made from.
 *
 * What is shipped is data: a set is a folder with a set.txt (line 1 the
 * name, line 2 one line of description, then one "folder|Topic name" line
 * per topic); an example is a folder in a topic folder (or directly in the
 * set, then without a topic) holding one output and its stored/ copy.
 * Project names allow no spaces, so spaces become underscores in the tree.
 */
namespace {
struct ExampleOut {
  string rel;      // output (or GROMACS run folder), relative to the set folder
  string dirRel;   // the example's folder, relative to the set folder
  string name;     // the example's folder name, e.g. "orca-benzene"
  string calc;     // the calculation's name once imported, e.g. "benzene"
  bool run;        // a GROMACS run folder
};
struct ExampleTopic {
  string name;                 // "" = directly in the set's project
  vector<ExampleOut> outputs;
  // A topic folder holding a workflow.txt is a Workflow session instead of
  // a project; its calculations are the steps, linked as (source, target)
  // calculation names.
  bool workflow = false;
  struct FlowLink { string from, to, name; };
  vector<FlowLink> links;
  // steps (calculation names) that start from their source's Hessian, with
  // the .hess file the source's example folder ships
  vector<std::pair<string, string>> hessian;
  // "!key <folder> <role> [thermo]": the step's key role for the Rate box
  struct FlowKey { string calc, role; bool thermo; };
  vector<FlowKey> keys;
};
struct ExampleSet {
  string id, title, line, project;
  string dir;    // the set's folder, with a trailing '/'
  string pack;   // the code pack that brought it; "" for ECCE's own
  vector<ExampleTopic> topics;
  size_t size() const {
    size_t n = 0;
    for (const ExampleTopic &t : topics) n += t.outputs.size();
    return n;
  }
};
const char *const kExamplesTop = "Examples";
const char *const kExampleSetVersion = "61";

string treeName(string s)
{
  std::replace(s.begin(), s.end(), ' ', '_');
  return s;
}

void collectExamples(const string &setDir, const string &topicDir,
                     ExampleTopic &topic)
{
  namespace fs = ecce::fs;
  vector<string> names;
  std::error_code ec;
  for (const auto &e : fs::directory_iterator(
           setDir + (topicDir.empty() ? "" : topicDir + "/"), ec))
    if (e.is_directory()) names.push_back(e.path().filename().string());
  std::sort(names.begin(), names.end());
  for (const string &n : names) {
    const string dirRel = topicDir.empty() ? n : topicDir + "/" + n;
    ExampleOut o;
    o.dirRel = dirRel;
    o.name = n;
    o.run = n.compare(0, 8, "gromacs-") == 0;
    if (o.run) {
      o.rel = dirRel;
      o.calc = n.substr(8);
    } else {
      // the output is the first file with one of these extensions, or the
      // same gzip-compressed: keep the list equal to EXTENSIONS in
      // tools/examples/preparse.py, which can store only what is found here
      string found;
      for (const char *ext : {".qmout", ".eprint", ".pwout", ".out", ".mdout",
                              ".epwout"}) {
        vector<string> files;
        for (const auto &f : fs::directory_iterator(setDir + dirRel, ec)) {
          string name = f.path().filename().string();
          if (name.size() > 3 && name.compare(name.size() - 3, 3, ".gz") == 0)
            name.resize(name.size() - 3);
          if (f.is_regular_file() && fs::path(name).extension() == ext &&
              name != "g98.out")  // xtb companion
            files.push_back(f.path().filename().string());
        }
        std::sort(files.begin(), files.end());
        if (!files.empty()) { found = files[0]; break; }
      }
      // Any other code's output is the file its stored calculation was made
      // from, so a pack's example needs no extension listed here.
      const string stored = setDir + dirRel + "/stored";
      if (found.empty() && !StoredCalcCopy::calcName(stored).empty()) {
        for (const auto &f : fs::directory_iterator(setDir + dirRel, ec))
          if (f.is_regular_file() &&
              StoredCalcCopy::isCurrent(stored, f.path().string()))
            found = f.path().filename().string();
        if (!found.empty()) {
          o.rel = dirRel + "/" + found;
          o.calc = StoredCalcCopy::calcName(stored);
          topic.outputs.push_back(o);
          continue;
        }
      }
      if (found.empty()) continue;
      o.rel = dirRel + "/" + found;
      if (found.size() > 3 && found.compare(found.size() - 3, 3, ".gz") == 0)
        found.resize(found.size() - 3);
      o.calc = found.substr(0, found.rfind('.'));
    }
    topic.outputs.push_back(o);
  }
  // workflow.txt: one example folder per line, "<folder>" for a first step
  // or "<folder> < <source folder>" for a step made from another;
  // "<source folder>+hess" also starts it from the source's Hessian.
  std::ifstream wf(setDir + topicDir + "/workflow.txt");
  if (!topicDir.empty() && wf) {
    topic.workflow = true;
    auto calcOf = [&](const string &folder) {
      for (const ExampleOut &o : topic.outputs)
        if (o.name == folder) return o.calc;
      return string();
    };
    string l;
    while (std::getline(wf, l)) {
      std::istringstream words(l);
      string folder, lt, tok;
      if (!(words >> folder) || folder[0] == '#') continue;
      if (folder == "!key") {
        string f, role, flag;
        words >> f >> role >> flag;
        if (!calcOf(f).empty())
          topic.keys.push_back({calcOf(f), role, flag == "thermo"});
        continue;
      }
      words >> lt;
      // "<source>", "<source>@max" (a scan point), or for a join
      // "<source>=<role>[@<point>]" for each source.
      const string to = calcOf(folder);
      while (words >> tok) {
        // "+hess": the step reads the Hessian of this source
        const size_t plus = tok.find("+hess");
        const bool hess = plus != string::npos && plus + 5 == tok.size();
        if (hess) tok.erase(plus);
        const size_t at = tok.find('@');
        const size_t eq = tok.find('=');
        const size_t end = std::min(eq, at);
        const string role = eq == string::npos ? string(WorkflowSteps::kGeometryLink)
            : tok.substr(eq + 1, at == string::npos || at < eq ? string::npos
                                                               : at - eq - 1);
        const string point = at == string::npos ? string() : tok.substr(at + 1);
        const string from = calcOf(tok.substr(0, end));
        if (!to.empty() && !from.empty())
          topic.links.push_back({from, to, WorkflowSteps::linkName(role, point)});
        if (hess && !to.empty() && !from.empty())
          topic.hessian.push_back({to, setDir + topicDir + "/" +
                                       tok.substr(0, end) + "/" + from +
                                       ".hess"});
      }
    }
  }
}

// The import reads plain files, and the output's companions (.allxyz,
// .hess) by their names next to it, so a gzip-compressed example is
// unpacked whole into the user's ECCE directory and imported from there.
string unpackedExample(const string &setDir, const string &rel)
{
  const string path = setDir + rel;
  if (path.size() <= 3 || path.compare(path.size() - 3, 3, ".gz") != 0)
    return path;
  namespace fs = ecce::fs;
  const string folder = path.substr(0, path.rfind('/'));
  // <set>/[<topic>/]<example>, wherever the set itself lies
  const string out = string(Ecce::realUserPrefPath()) + "/examples/" +
      folder.substr(setDir.rfind('/', setDir.size() - 2) + 1);
  std::error_code ec;
  fs::create_directories(out, ec);
  for (const auto &f : fs::directory_iterator(folder, ec)) {
    if (!f.is_regular_file()) continue;
    string name = f.path().filename().string();
    if (name.size() > 3 && name.compare(name.size() - 3, 3, ".gz") == 0) {
      string text;
      if (!StoredCalcCopy::gunzip(f.path().string(), text)) continue;
      name.resize(name.size() - 3);
      std::ofstream(out + "/" + name, std::ios::binary) << text;
    } else {
      fs::copy_file(f.path(), out + "/" + name,
                    fs::copy_options::overwrite_existing, ec);
    }
  }
  const string name = path.substr(path.rfind('/') + 1);
  return out + "/" + name.substr(0, name.size() - 3);
}

const vector<ExampleSet>& exampleSets()
{
  static vector<ExampleSet> sets;
  static bool loaded = false;
  if (loaded) return sets;
  namespace fs = ecce::fs;
  // ECCE's own sets first, then the packs' in their search order.
  vector<string> dirs = Ecce::codePartDirs(Ecce::CodeExamples);
  std::rotate(dirs.begin(), dirs.end() - 1, dirs.end());
  vector<std::pair<string, string>> ids;   // examples folder, set
  for (const string &base : dirs) {
    vector<string> here;
    std::error_code ec;
    for (const auto &e : fs::directory_iterator(base, ec))
      if (e.is_directory() && fs::exists(e.path() / "set.txt"))
        here.push_back(e.path().filename().string());
    // The hand-check data sets (Test) are listed after the teaching sets.
    std::sort(here.begin(), here.end(), [](const string &a, const string &b) {
      return (a == "test") != (b == "test") ? b == "test" : a < b;
    });
    for (const string &id : here) ids.push_back({base, id});
  }
  for (const auto &at : ids) {
    ExampleSet set;
    set.id = at.second;
    set.dir = at.first + "/" + set.id + "/";
    if (at.first != dirs.front()) {
      // <pack>/examples
      const string pack = at.first.substr(0, at.first.rfind('/'));
      set.pack = pack.substr(pack.find_last_of("/\\") + 1);
    }
    const string dir = set.dir;
    std::ifstream in(dir + "set.txt");
    if (!std::getline(in, set.title) || set.title.empty()) continue;
    std::getline(in, set.line);
    set.project = treeName(set.title);
    // Two sets of one name would fill the same project: the first is taken.
    if (std::any_of(sets.begin(), sets.end(), [&](const ExampleSet &s) {
          return s.id == set.id || s.project == set.project; })) {
      cerr << "Organizer: example set skipped, the name is taken: " << dir
           << endl;
      continue;
    }
    vector<std::pair<string, string>> topics;   // folder, name
    string l;
    while (std::getline(in, l)) {
      size_t bar = l.find('|');
      if (bar != string::npos && l[0] != '#')
        topics.push_back({l.substr(0, bar), l.substr(bar + 1)});
    }
    ExampleTopic top;
    collectExamples(dir, "", top);
    // folders of the set that are topics are not examples
    top.outputs.erase(std::remove_if(top.outputs.begin(), top.outputs.end(),
        [&](const ExampleOut &o) {
          for (const auto &t : topics) if (t.first == o.name) return true;
          return false;
        }), top.outputs.end());
    if (!top.outputs.empty()) set.topics.push_back(top);
    for (const auto &t : topics) {
      ExampleTopic topic;
      topic.name = t.second;
      collectExamples(dir, t.first, topic);
      if (!topic.outputs.empty()) set.topics.push_back(topic);
    }
    sets.push_back(set);
  }
  loaded = true;
  return sets;
}

// The flat projects earlier versions made, and the set each one became.
const struct { const char *project, *setId; } kOldExampleProjects[] = {
  {"Examples", "getting-started"},
  {"Examples_Computational", "computational"},
  {"Examples_Organic", "organic"},
  {"Examples_Spectroscopy", "spectroscopy"}};

bool exampleSetText(const ExampleSet& set, string& title, string& line)
{
  title = set.title;
  line = set.line;
  return true;
}
}

// The dialog behind File > Open Example Calculations: the sets in a
// drop-down, the chosen one's description beneath it.  *chosen is the
// index into exampleSets() after OK.
static wxDialog *makeExamplesDialog(wxWindow *parent, int *chosen)
{
  wxDialog *dlg = new wxDialog(parent, wxID_ANY, _("Open Example Calculations"));
  vector<wxString> names, lines;
  vector<int> index;
  const vector<ExampleSet>& sets = exampleSets();
  for (size_t i = 0; i < sets.size(); i++) {
    string title, line;
    if (!exampleSetText(sets[i], title, line)) continue;
    wxString shown = wxString::FromUTF8(title.c_str());
    if (!sets[i].pack.empty())
      shown = wxString::Format(_("%s (pack %s)"), shown,
                               wxString::FromUTF8(sets[i].pack.c_str()));
    names.push_back(shown);
    lines.push_back(wxString::FromUTF8(line.c_str()));
    index.push_back((int)i);
  }
  wxChoice *choice = new wxChoice(dlg, wxID_ANY);
  for (const wxString& n : names) choice->Append(n);
  if (!names.empty()) choice->SetSelection(0);
  wxStaticText *text = new wxStaticText(dlg, wxID_ANY,
      names.empty() ? wxString() : lines[0]);
  text->Wrap(dlg->FromDIP(380));
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  top->Add(new wxStaticText(dlg, wxID_ANY, _("Example set:")), 0,
           wxLEFT | wxRIGHT | wxTOP, 12);
  top->Add(choice, 0, wxEXPAND | wxALL, 12);
  top->Add(text, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);
  top->Add(dlg->CreateButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 12);
  dlg->SetSizerAndFit(top);
  //  Capped: on macOS the best size kept the unwrapped line after a new
  //  description, and the dialog grew as wide as the screen.
  dlg->SetMinSize(wxSize(dlg->FromDIP(420), -1));
  dlg->SetMaxSize(wxSize(dlg->FromDIP(460), -1));
  dlg->Fit();
  choice->Bind(wxEVT_CHOICE, [=](wxCommandEvent&) {
    int sel = choice->GetSelection();
    if (sel >= 0 && sel < (int)lines.size()) {
      text->SetLabel(lines[sel]);
      text->Wrap(dlg->FromDIP(380));
      text->InvalidateBestSize();
      dlg->Layout();
      dlg->Fit();
    }
  });
  dlg->Bind(wxEVT_BUTTON, [=](wxCommandEvent& ev) {
    int sel = choice->GetSelection();
    if (chosen) *chosen = (sel >= 0 && sel < (int)index.size()) ? index[sel] : -1;
    ev.Skip();
  }, wxID_OK);
  return dlg;
}

/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_OPENEXAMPLES
 */
void CalcMgr::OnOpenExamplesClick( wxCommandEvent& event )
{
  int chosen = -1;
  wxDialog *dlg = makeExamplesDialog(this, &chosen);
  const int rc = dlg->ShowModal();
  dlg->Destroy();
  if (rc != wxID_OK || chosen < 0) return;
  startDisabler();
  string message;
  bool created = false;
  if (openExampleSet(exampleSets()[chosen].id, message, created).empty())
    setMessage(message, WxFeedback::ERROR);
  else
    setMessage(message, WxFeedback::INFO);
  stopDisabler();
}

// A calculation in an old flat example project that is no longer as the
// import left it (state imported, never launched) is the user's, whatever
// its name: run again, edited into a new input, or one of their own.
static bool ranOrChanged(Resource *r)
{
  TaskJob *job = dynamic_cast<TaskJob*>(r);
  if (!job) return false;
  const string ns = VDoc::getEcceNamespace();
  return job->getState() != ResourceDescriptor::STATE_LOADED ||
         !job->getProp(ns + ":job_jobid").empty() ||
         !job->getProp(ns + ":launch_user").empty();
}


/**
 * Earlier versions imported each set as a flat project (Examples,
 * Examples_Organic, ...).  A project that carries the example-set marker
 * of such a version (8 or earlier) loses the calculations whose names are
 * shipped examples and that are still as imported (ranOrChanged); anything
 * else in it is the user's and stays.  A project
 * left empty is removed.  Returns the sets whose project was found, which the
 * first start after an upgrade imports again in the new layout.
 */
vector<string> CalcMgr::removeOldExamples()
{
  vector<string> found;
  EDSIServerCentral central;
  EcceURL home = central.getDefaultUserHome();
  const string key = VDoc::getEcceNamespace() + ":exampleSet";
  std::set<string> shipped;
  for (const ExampleSet &set : exampleSets())
    for (const ExampleTopic &t : set.topics)
      for (const ExampleOut &o : t.outputs)
        if (set.pack.empty()) shipped.insert(o.calc);   // no pack was in them
  bool changed = false;
  for (const auto &old : kOldExampleProjects) {
    Resource *res = EDSIFactory::getResource(home.getChild(old.project));
    if (!res) continue;
    const string version = res->getProp(key);
    // Example set 9 brought the new layout; a flat project marked 9 or later
    // is one this function kept for the user's own calculations, and stays
    // theirs at every later upgrade.
    char *end = 0;
    const long made = strtol(version.c_str(), &end, 10);
    if (version.empty() || *end != '\0' || made >= 9) continue;
    found.push_back(old.setId);
    //  The tree's items point at these resources: drop them first, or the
    //  refresh below follows them into freed memory (a crash at the first
    //  start after an upgrade from 9.2/9.3).
    WxResourceTreeItemData *node = findNode(res->getURL(), false, false);
    if (node) p_treeCtrl->DeleteChildren(node->GetId());
    size_t left = 0;
    vector<Resource *> children;
    if (vector<Resource *> *c = res->getChildren(true)) children = *c;
    for (Resource *child : children) {
      if (child && shipped.count(child->getName()) && child->getDescriptor() &&
          child->getDescriptor()->getName() != "project" &&
          !ranOrChanged(child)) {
        child->remove();
        changed = true;
      } else {
        left++;
      }
    }
    if (left == 0) {
      if (node) p_treeCtrl->Delete(node->GetId());
      res->remove();
    } else {
      // The user's own calculations stay; the project is theirs now.
      vector<MetaDataResult> mark(1);
      mark[0].name = key;
      mark[0].value = kExampleSetVersion;
      res->addProps(mark);
    }
    changed = true;
  }
  if (changed)
    if (WxResourceTreeItemData *homeNode = findNode(home, false, false))
      p_treeCtrl->refresh(homeNode);
  return found;
}


// What each example is for, in its Annotation field.
static const struct { const char *name, *text; } kNotes[] = {
    {"mpro_nirmatrelvir", "AutoDock Vina, rigid receptor, search box around "
                          "the crystallographic ligand. This calculation "
                          "shows nirmatrelvir redocked into the SARS-CoV-2 "
                          "main protease, whose inhibitor is covalently bound "
                          "to Cys145, so the ligand atoms are named in Runtype "
                          "Details instead of split off automatically."},
    {"hiv_protease_xk263", "AutoDock Vina, rigid receptor, search box around "
                           "the crystallographic ligand. This calculation "
                           "shows the cyclic urea inhibitor XK-263 redocked "
                           "into the C2-symmetric active site of HIV-1 "
                           "protease."},
    {"ache_huprine", "AutoDock Vina, rigid receptor, search box around the "
                     "crystallographic ligand. This calculation shows a "
                     "huprine inhibitor redocked into the narrow gorge of "
                     "acetylcholinesterase, where the best pose scores well "
                     "clear of the rest."},
    {"water_forces_hf", "ECCE-QM, HF/6-31G, energy and gradient. This calculation shows the stored forces at a fixed water geometry for Compare Forces."},
    {"water_forces_b3lyp", "ORCA, B3LYP/def2-SVP, energy and gradient. This calculation shows different stored forces at the same water geometry for Compare Forces."},
    {"CREST_topology_check/zinc_aqua_topology", "CREST, GFN2-xTB, conformer search. This calculation shows the warning when the topology check removes all sampled conformers of a zinc aqua complex with loosely bound chloride ions."},
    {"Code_icons/zinc_aqua_topology", "CREST, GFN2-xTB, conformer search. This calculation shows the CREST code icon beside the xTB calculation in the same folder."},
    {"Code_icons/water_xtb", "xTB, GFN2-xTB, optimisation and frequencies. This calculation shows the xTB code icon beside the CREST calculation in the same folder."},
    {"water", "ECCE-QM, B3LYP/6-31G*. This calculation shows how a frequency "
              "calculation gives the IR spectrum of a molecule, and how the "
              "computed atomic charges depend on the partitioning scheme "
              "(Mulliken, Löwdin, CHELPG, Merz-Kollman)."},
    {"ethanol", "ECCE-QM, B3LYP/6-31G*. This calculation shows the IR and "
                "Raman spectra of the same molecule, whose intensities follow "
                "different selection rules: a change in dipole moment for IR, "
                "a change in polarisability for Raman."},
    {"benzene", "ORCA, B3LYP/6-31G*. This calculation shows the delocalised "
                "pi orbitals of an aromatic ring: six pi orbitals in a "
                "1-2-2-1 pattern of levels with an increasing number of nodal "
                "planes."},
    {"ammonia", "MOPAC, PM7. This calculation shows a semiempirical "
                "optimisation and frequency calculation, including the "
                "umbrella inversion mode, for comparison with the DFT "
                "examples in cost and accuracy."},
    {"water_xtb", "xTB, GFN2-xTB, optimisation and frequencies. This "
                  "calculation shows a tight-binding calculation of water "
                  "with orbitals, atomic charges and vibrations, run outside "
                  "ECCE and imported from the program's output files."},
    {"ap_preopt", "xTB, GFN2-xTB, geometry optimisation of neutral 4-aminopyridine. This calculation shows the relaxed structure that CREST needs as its start: a planar ring with the amino group conjugated to it."},
    {"ap_protonation", "CREST, protonation sites, GFN2-xTB, energy window 50 kcal/mol, started from the xTB geometry of the step before. This calculation shows four protomers ranked by energy: the proton on the ring nitrogen is the lowest, the two on a ring carbon are 36 kcal/mol higher and the one on the amino nitrogen is 39 kcal/mol higher."},
    {"ap_ring_n", "ORCA, r2SCAN-3c, charge +1, optimisation and frequencies of the protomer with the proton on the ring nitrogen (conformer 1 of the CREST step). This calculation shows the protomer that forms: the amino lone pair stays in resonance with the ring and the positive charge is shared between the two nitrogens."},
    {"ap_amino_n", "ORCA, r2SCAN-3c, charge +1, optimisation and frequencies of the protomer with the proton on the amino nitrogen (conformer 4 of the CREST step). This calculation shows the other nitrogen: protonating it takes the lone pair out of the resonance with the ring, and the energy is 159.6 kJ/mol above the ring-N protomer (computed electronic energies, no zero-point correction)."},
    {"sn2_reactant", "Gaussian 16, B3LYP/6-31+G(d), charge -1, optimisation and frequencies. This calculation shows the ion-dipole complex of chloride with methyl bromide, the first step of the SN2 workflow and the geometry the scan starts from."},
    {"sn2_scan", "Gaussian 16, B3LYP/6-31+G(d), charge -1, relaxed scan of the C...Cl distance. This calculation shows the energy along the approach of chloride to the carbon, with a maximum whose structure is the transition-state guess of the join."},
    {"sn2_product", "Gaussian 16, B3LYP/6-31+G(d), charge -1, optimisation and frequencies, started from the last point of the scan. This calculation shows the product complex of methyl chloride and bromide."},
    {"sn2_qst3", "Gaussian 16, B3LYP/6-31+G(d), charge -1, QST3 transition-state search and frequencies, a join of the reactant, the product and the maximum of the scan. This calculation shows a saddle point with one imaginary frequency, the inversion at carbon."},
    {"SN2_Cl-_and_CH3Br/sn2_irc", "Gaussian 16, B3LYP/6-31+G(d), charge -1, IRC in both directions from the transition state. This calculation shows the path from the transition state towards the reactant side and the product side."},
    {"methane", "NWChem, B3LYP/6-31G*. This calculation shows the effect of "
                "tetrahedral symmetry: degenerate orbitals (a1, t2) and "
                "degenerate vibrational modes."},
    // organic chemistry and spectroscopy sets
    {"ethane",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals localise"
     "d. This calculation shows a carbon-carbon single bond: in the MOs pane"
     "l, field type Localised MO, one sigma C1-C2 orbital. The optimised C-C"
     " distance is 1.531 Å and the totally symmetric C-C stretch is a"
     "t 1009.19 cm-1 (IR inactive); ethene and ethyne use the same method fo"
     "r comparison."},
    {"ethene",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals localise"
     "d. This calculation shows a carbon-carbon double bond: in the MOs pane"
     "l, field type Localised MO, one sigma C1-C2 and one pi C1-C2 orbital. "
     "The optimised C-C distance is 1.332 Å, shorter than in ethane, "
     "and the totally symmetric C-C stretch is at 1719.02 cm-1 (IR inactive)"
     ", higher than in ethane."},
    {"ethyne",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals localise"
     "d. This calculation shows a carbon-carbon triple bond: in the MOs pane"
     "l, field type Localised MO, one sigma C1-C2 and two pi C1-C2 orbitals."
     " The optimised C-C distance is 1.205 Å, shorter than in ethene,"
     " and the totally symmetric C-C stretch is at 2085.58 cm-1 (IR inactive"
     "), higher than in ethene."},
    {"ethane_scan",
     "ECCE-QM, B3LYP/6-31G*, relaxed scan of the H-C-C-H torsion, -180 to 180"
     " degrees in 25 points. This calculation shows the internal rotation of "
     "ethane: in the Relaxed Scan panel the energy is lowest, 0.0 kJ/mol, for"
     " the staggered geometries at -180, -60, 60 and 180 degrees and highest,"
     " 11.8 kJ/mol, for the eclipsed ones at -120, 0 and 120 degrees, so the "
     "rotation barrier is 11.8 kJ/mol (electronic energies, no zero-point cor"
     "rection)."},
    {"butane_scan",
     "ECCE-QM, B3LYP/6-31G*, relaxed scan of the C-C-C-C torsion, -180 to 180"
     " degrees in 25 points. This calculation shows the conformers of butane:"
     " in the Relaxed Scan panel the anti conformer at +-180 degrees is the m"
     "inimum, 0.0 kJ/mol; the gauche conformers at +-60 degrees lie 3.7 and 3"
     ".8 kJ/mol above it, and the syn (eclipsed) geometry at 0 degrees is 23."
     "8 kJ/mol above it, the top of the barrier between the two gauche confor"
     "mers (electronic energies, no zero-point correction)."},
    {"nma_scan",
     "ECCE-QM, B3LYP/6-31G*, relaxed scan of the O=C-N-C torsion of N-methyla"
     "cetamide, 0 to 360 degrees in 25 points. This calculation shows the ro"
     "tation barrier of the amide bond, which has partial double-bond charact"
     "er: the planar trans amide at 0 and 360 degrees is the minimum, the cis"
     " amide at 180 degrees is 10.6 kJ/mol above it, and the energy rises ste"
     "eply on twisting. The curve jumps from 92.0 kJ/mol at 120 degrees to 20"
     ".3 kJ/mol at 135 degrees, and again from 76.2 kJ/mol at 300 degrees to "
     "20.4 kJ/mol at 315 degrees: a relaxed scan follows one continuous path,"
     " and the nitrogen stays pyramidal on the higher-energy branch until it "
     "flips. Compare nma_scan_rev, which runs the other way (hysteresis); the"
     " rotation barrier is below both curves."},
    {"nma_scan_rev",
     "ECCE-QM, B3LYP/6-31G*, relaxed scan of the O=C-N-C torsion of N-methyla"
     "cetamide, 360 to 0 degrees in 25 points. This calculation shows that th"
     "e relaxed scan of nma_scan depends on its direction (hysteresis): run b"
     "ackwards, the energy rises to 92.0 kJ/mol at 240 degrees and drops to 2"
     "0.3 kJ/mol at 225 degrees, the mirror image of the forward scan, becaus"
     "e the nitrogen stays pyramidal on the higher-energy branch until it fli"
     "ps. The lower envelope of the two scans peaks near 58 kJ/mol at 90 and "
     "270 degrees, and the true rotation barrier is below both curves."},
    {"butadiene",
     "ORCA, B3LYP-D3BJ/def2-SVP. Optimisation and frequencies. This calculat"
     "ion shows the diene of the Diels-Alder reaction in its s-gauche confor"
     "mation, the reactant geometry used here, with an electronic energy of "
     "-155.776738 Eh. With ethylene it is the reactant side of the reaction "
     "energy profile."},
    {"ethylene",
     "ORCA, B3LYP-D3BJ/def2-SVP. Optimisation and frequencies. This calculat"
     "ion shows the dienophile of the Diels-Alder reaction, with an electron"
     "ic energy of -78.477034 Eh. Together with s-gauche butadiene (-155.776"
     "738 Eh) it gives the reactant energy -234.253772 Eh."},
    {"cyclohexene",
     "ORCA, B3LYP-D3BJ/def2-SVP. Optimisation and frequencies. This calculat"
     "ion shows the product of the Diels-Alder reaction, with an electronic "
     "energy of -234.335601 Eh. Relative to butadiene plus ethylene this is "
     "-214.8 kJ/mol (electronic energies, no zero-point correction), a compu"
     "ted value only."},
    {"diels_alder_ts",
     "ORCA, B3LYP-D3BJ/def2-SVP. Transition-state optimisation (OptTS) and f"
     "requencies. This calculation shows that the Diels-Alder reaction goes "
     "through one transition state with one imaginary mode, -516.33 cm-1, an"
     "d two equal forming C...C distances of 2.271 Å, so the two bond"
     "s form together. Its electronic energy, -234.233996 Eh, is 51.9 kJ/mol"
     " above butadiene plus ethylene (computed, no zero-point correction)."},
    {"diels_alder_irc",
     "ORCA, B3LYP-D3BJ/def2-SVP. Intrinsic reaction coordinate (IRC) from th"
     "e transition state. This calculation shows the energy along the reacti"
     "on path on both sides of the transition state (45 points). The reactan"
     "t-side branch stopped at the iteration limit at -234.249081 Eh, above "
     "the optimised reactants (-234.253772 Eh); the product-side branch ende"
     "d at -234.326271 Eh, above cyclohexene (-234.335601 Eh)."},
    {"chloride",
     "ORCA, B3LYP-D3BJ/ma-def2-SVP. Single-point energy of Cl-. This calcula"
     "tion shows the reactant ion of the SN2 reaction, with an electronic en"
     "ergy of -460.082857 Eh, used for the energies relative to the reactant"
     " complex."},
    {"methyl_bromide",
     "ORCA, B3LYP-D3BJ/ma-def2-SVP. Optimisation and frequencies. This calcu"
     "lation shows the substrate of the SN2 reaction, with an electronic ene"
     "rgy of -2613.589298 Eh. Cl- plus CH3Br lies 49.7 kJ/mol above the reac"
     "tant complex (computed)."},
    {"reactant_complex",
     "ORCA, B3LYP-D3BJ/ma-def2-SVP. Optimisation and frequencies of Cl-...CH"
     "3Br. This calculation shows the ion-dipole complex on the reactant sid"
     "e of the SN2 profile; it is the zero of energy (-3073.691084 Eh) for t"
     "he energies in this set."},
    {"sn2_ts",
     "ORCA, B3LYP-D3BJ/ma-def2-SVP. Transition-state optimisation (OptTS) an"
     "d frequencies. This calculation shows the SN2 transition state, with o"
     "ne imaginary mode, -341.25 cm-1, a linear Cl-C-Br arrangement (180.0 d"
     "egrees), a planar CH3 group and C-Cl and C-Br distances of 2.420 and 2"
     ".473 Å. Its energy is 20.8 kJ/mol above the reactant complex an"
     "d 28.9 kJ/mol below Cl- plus CH3Br (computed electronic energies, no z"
     "ero-point correction)."},
    {"sn2_irc",
     "ORCA, B3LYP-D3BJ/ma-def2-SVP. Intrinsic reaction coordinate (IRC) from"
     " the transition state. This calculation shows the path from the transi"
     "tion state down to the ion-dipole complexes on both sides (both branch"
     "es converged); the end points, -3073.691304 Eh and -3073.699544 Eh, ar"
     "e close to the optimised complexes, -3073.691084 Eh and -3073.699428 E"
     "h."},
    {"product_complex",
     "ORCA, B3LYP-D3BJ/ma-def2-SVP. Optimisation and frequencies of ClCH3..."
     "Br-. This calculation shows the ion-dipole complex on the product side"
     " of the SN2 profile, -21.9 kJ/mol relative to the reactant complex (co"
     "mputed, no zero-point correction), so the profile has one well on each"
     " side of the transition state."},
    {"bromide",
     "ORCA, B3LYP-D3BJ/ma-def2-SVP. Single-point energy of Br-. This calcula"
     "tion shows the leaving ion of the SN2 reaction, with an electronic ene"
     "rgy of -2573.820390 Eh; Br- plus CH3Cl lies 20.1 kJ/mol above the reac"
     "tant complex (computed)."},
    {"methyl_chloride",
     "ORCA, B3LYP-D3BJ/ma-def2-SVP. Optimisation and frequencies. This calcu"
     "lation shows the product of the SN2 reaction, with an electronic energ"
     "y of -499.863026 Eh."},
    // Substitution vs elimination (#1098): F- + CH3CH2Cl, one reactant complex
    {"f_etcl_complex",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVPD, charge -1, optimisation, orbitals loc"
     "alised. This calculation shows the F-...CH3CH2Cl complex both reaction"
     "s start from, with F- hydrogen-bonded to a methyl hydrogen anti to the"
     " chlorine (F...H 1.659 Å, that C-H stretched to 1.144 Å against 1.101 "
     "Å), at -638.911671 Eh, the zero of energy for the SN2 and E2 calculati"
     "ons of this topic."},
    {"f_etcl_sn2_ts",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVPD, charge -1, transition-state optimisat"
     "ion and frequencies, orbitals localised. This calculation shows the SN"
     "2 transition state, with one imaginary mode at -357.30 cm-1, F-C and C"
     "-Cl distances of 2.168 and 2.189 Å, an F-C-Cl angle of 165.8 degrees, "
     "and an electronic energy of -638.906897 Eh, 12.5 kJ/mol above the reac"
     "tant complex."},
    {"f_etcl_sn2_irc",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVPD, charge -1, intrinsic reaction coordin"
     "ate from the SN2 transition state, 68 points. This calculation shows t"
     "he path from an F-...CH3CH2Cl complex (C-F 2.722 Å, C-Cl 1.891 Å, -638"
     ".911380 Eh) through the transition state to fluoroethane with the chlo"
     "ride leaving (C-F 1.433 Å, -638.950177 Eh)."},
    {"f_etcl_sn2_product",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVPD, charge -1, optimisation, orbitals loc"
     "alised. This calculation shows the SN2 product complex CH3CH2F...Cl- ("
     "C-F 1.428 Å), at -638.955415 Eh, 114.8 kJ/mol below the reactant compl"
     "ex."},
    {"f_etcl_e2_ts",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVPD, charge -1, transition-state optimisat"
     "ion and frequencies, orbitals localised. This calculation shows the E2"
     " transition state, with one imaginary mode at -586.84 cm-1, the transf"
     "erring hydrogen anti-periplanar to the chlorine (H-C-C-Cl 180.0 degree"
     "s; C-H 1.303 Å, H-F 1.275 Å, C-Cl 2.113 Å, C-C 1.437 Å), and an electr"
     "onic energy of -638.908578 Eh, 8.1 kJ/mol above the reactant complex."},
    {"f_etcl_e2_irc",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVPD, charge -1, intrinsic reaction coordin"
     "ate from the E2 transition state, 65 points. This calculation shows th"
     "e path from the reactant complex (C-H 1.147 Å, F...H 1.643 Å, -638.911"
     "651 Eh) through the transition state to ethene, HF and Cl- (C-C 1.345 "
     "Å, H-F 0.958 Å, -638.931285 Eh)."},
    {"f_etcl_e2_product",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVPD, charge -1, optimisation, orbitals loc"
     "alised. This calculation shows the E2 products ethene, HF and Cl- toge"
     "ther (C-C 1.343 Å, H-F 0.952 Å), at -638.932459 Eh, 54.6 kJ/mol below "
     "the reactant complex."},
    // Chirality (#858): enantiomers and a diastereomer
    {"dichlorobutane_ss",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies. This cal"
     "culation shows (2S,3S)-2,3-dichlorobutane, at -1077.054642 Eh with no "
     "imaginary frequency. Compare it with the (2R,3R) calculation, its mirr"
     "or image: the energy, the 36 vibrational frequencies and the dipole m"
     "oment of 0.580 D are the same to the last digit; only the dipole point"
     "s to the mirror-image side (x changes sign)."},
    {"dichlorobutane_rr",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies. This cal"
     "culation shows (2R,3R)-2,3-dichlorobutane, the mirror image of the (2S"
     ",3S) calculation, at -1077.054642 Eh. Enantiomers have the same energy"
     ", frequencies and dipole moment (0.580 D); the Cl-C-C-Cl torsion is -1"
     "67.3 degrees here and +167.3 in the (2S,3S) molecule."},
    {"dichlorobutane_meso",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies. This cal"
     "culation shows meso-(2R,3S)-2,3-dichlorobutane, a diastereomer of the "
     "other two. It is not their mirror image, and it differs: -1077.054179 "
     "Eh (1.2 kJ/mol above them), other frequencies (lowest mode 69.3 agains"
     "t 94.4 cm-1) and an almost zero dipole moment (0.005 D against 0.580 D"
     "), because the molecule has a centre of inversion (Cl-C-C-Cl 179.8 deg"
     "rees)."},
    // Excited states (#454)
    {"formaldehyde_excited",
     "ECCE-QM, B3LYP/def2-SVP, optimisation, then the six lowest singlet and"
     " the six lowest triplet excited states (TDA) at the optimised geometry"
     ". This calculation shows the UV/Vis panel for a carbonyl. The lowest s"
     "inglet, at 4.08 eV (304 nm), is the n to pi* excitation, from orbital "
     "8 (the HOMO, the oxygen lone pair, in the molecular plane) into orbita"
     "l 9 (the LUMO, the pi* orbital, perpendicular to it): it has no height"
     " because the two orbitals do not overlap, so its oscillator strength i"
     "s 0. The first band with height is state 2 at 8.20 eV (151 nm, f = 0.1"
     "7), from orbital 8 into orbital 10, a compact valence orbital of carbo"
     "n s and hydrogen s functions rather than pi*. The def2-SVP basis has n"
     "o diffuse functions, so the n to 3s Rydberg state, measured near 7.1 e"
     "V, needs a basis such as aug-cc-pVTZ. The pi to pi* excitation (orbita"
     "l 7 into 9) is mixed into state 4 at 9.70 eV with f = 0.007. The table"
     " lists the triplets after the singlets: n to pi* lies at 3.35 eV, 0.7 "
     "eV below its singlet, and pi to pi* (7 into 9) at 5.97 eV; triplets ha"
     "ve f = 0. Open orbitals 7, 8 and 9 under Molecular Orbitals to see the"
     "m."},
    {"butadiene_excited",
     "ECCE-QM, B3LYP/def2-SVP, optimisation, then the six lowest singlet exc"
     "ited states (TDA) at the optimised geometry of s-trans butadiene. This"
     " calculation shows a pi to pi* band. State 1, at 6.51 eV (191 nm), has"
     " f = 1.05: it is orbital 15 (the HOMO, pi) into orbital 16 (the LUMO, "
     "pi*), 92 % of the state, and it is the tall band of the UV/Vis panel. "
     "State 2, at 7.10 eV (175 nm), has no height (f = 0): it mixes orbital "
     "14 into 16 and 15 into 17, a combination of the same symmetry as the g"
     "round state, which light does not connect to it. Open orbitals 15 and "
     "16 under Molecular Orbitals: the HOMO has one node across the chain, t"
     "he LUMO two."},
    // SN1 and E1 (#1098): carbocations, their alkanes, a hydride shift, alkenes
    {"methyl_cation",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies, charge"
     " +1. This calculation shows the methyl cation, the least stable carb"
     "ocation of the series. It is planar (the H-C-H angles add up to 360."
     "0 degrees), and the LUMO is the empty p orbital of carbon, perpendic"
     "ular to the plane. No neighbouring C-H bond can donate into it. The "
     "energy of R+ + isobutane -> RH + tert-butyl+ (electronic + zero-poin"
     "t) says how much more strongly R+ takes a hydride than tert-butyl do"
     "es: methyl 353, ethyl 167, isopropyl 71 and tert-butyl 0 kJ/mol. The"
     " more stable the cation, the smaller the number."},
    {"ethyl_cation",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies, charge"
     " +1. This calculation shows the ethyl cation. The optimisation start"
     "ed from the open structure CH3-CH2+ and ended in the bridged one: on"
     "e hydrogen lies over the middle of the C-C bond, 1.327 Å from both c"
     "arbons (C-C 1.384 Å), with no imaginary frequency. So this primary c"
     "ation has no empty p orbital on one carbon; under Localised MO, one "
     "electron pair is shared by H7, C1 and C2. Its hydride affinity is 16"
     "7 kJ/mol above that of tert-butyl, against 353 for methyl."},
    {"isopropyl_cation",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies, charge"
     " +1. This calculation shows the isopropyl cation, a secondary carboc"
     "ation. The central carbon is planar (angles add up to 360.0 degrees)"
     " and the LUMO is mainly its empty p orbital. Under Localised MO, loo"
     "k at the C-H bond of each methyl group that lines up with that orbit"
     "al: it donates into it (hyperconjugation), is longer (1.126 against "
     "1.098 Å) and has more p character on carbon (sp5.2 against sp3.3). T"
     "he C-C bonds shorten to 1.438 Å (1.53 Å in propane). Its hydride aff"
     "inity is 71 kJ/mol above that of tert-butyl."},
    {"tert_butyl_cation",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies, charge"
     " +1. This calculation shows the tert-butyl cation, the most stable o"
     "f the series and the intermediate of SN1 and E1 at a tertiary carbon"
     ". The central carbon is planar (angles add up to 360.0 degrees) and "
     "the LUMO is mainly its empty p orbital. All three methyl groups dona"
     "te into it: under Localised MO, the C-H bonds that line up with it a"
     "re longer (up to 1.117 Å, against 1.097 Å for the shortest) and have"
     " more p character (sp4.7 to sp4.9 against sp3.4). The energy of R+ +"
     " isobutane -> RH + tert-butyl+ (electronic + zero-point) says how mu"
     "ch more strongly R+ takes a hydride than tert-butyl does: methyl 353"
     ", ethyl 167, isopropyl 71 and tert-butyl 0 kJ/mol. Tertiary is most "
     "stable, then secondary, primary and methyl."},
    {"methane_opt",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies. This c"
     "alculation shows methane, the methyl cation with a hydride added. It"
     "s energy is needed for the stability of that cation: methyl+ + isobu"
     "tane -> methane + tert-butyl+ releases 353 kJ/mol (electronic + zero"
     "-point energy)."},
    {"ethane_opt",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies. This c"
     "alculation shows ethane, the ethyl cation with a hydride added. Its "
     "energy is needed for the stability of that cation: ethyl+ + isobutan"
     "e -> ethane + tert-butyl+ releases 167 kJ/mol (electronic + zero-poi"
     "nt energy)."},
    {"propane_opt",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies. This c"
     "alculation shows propane, the isopropyl cation with a hydride added."
     " Its energy is needed for the stability of that cation: isopropyl+ +"
     " isobutane -> propane + tert-butyl+ releases 71 kJ/mol (electronic +"
     " zero-point energy)."},
    {"isobutane_opt",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies. This c"
     "alculation shows isobutane (2-methylpropane), the tert-butyl cation "
     "with a hydride added. It is the reference of the series: R+ + isobut"
     "ane -> RH + tert-butyl+ compares every other cation with tert-butyl,"
     " with the same number of C-H bonds on both sides."},
    {"butene_1",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies. This c"
     "alculation shows 1-butene, with one alkyl group on the C=C bond, the"
     " least stable of the four C4H8 alkenes here. Relative energies (elec"
     "tronic + zero-point): 2-methylpropene 0, (E)-2-butene 2.4, (Z)-2-but"
     "ene 6.7, 1-butene 17.7 kJ/mol. This is Zaitsev's rule: E1 of a 2-but"
     "yl compound gives mainly 2-butene, the alkene with more alkyl groups"
     " on C=C, and not 1-butene."},
    {"butene_2_E",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies. This c"
     "alculation shows (E)-2-butene, the main product when a 2-butyl compo"
     "und eliminates (Zaitsev's rule). It has two alkyl groups on the C=C "
     "bond and lies 15.2 kJ/mol below 1-butene, which has one (electronic "
     "+ zero-point energy). The methyl groups are on opposite sides, which"
     " makes it 4.3 kJ/mol more stable than the (Z) isomer."},
    {"butene_2_Z",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies. This c"
     "alculation shows (Z)-2-butene. Its two methyl groups are on the same"
     " side of the C=C bond and crowd each other, so it lies 4.3 kJ/mol ab"
     "ove the (E) isomer. It is still 11.0 kJ/mol more stable than 1-buten"
     "e, because it has two alkyl groups on C=C and not one (electronic + "
     "zero-point energy)."},
    {"methylpropene",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies. This c"
     "alculation shows 2-methylpropene, the alkene that the tert-butyl cat"
     "ion gives when it loses a proton (E1). Both alkyl groups are on the "
     "same carbon of the C=C bond. It is the most stable of the four C4H8 "
     "alkenes here, 2.4 kJ/mol below (E)-2-butene and 17.7 kJ/mol below 1-"
     "butene (electronic + zero-point energy)."},
    {"hydride_shift_ts",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, charge +1, transition state search a"
     "nd frequencies. This calculation shows the transition state of a 1,2"
     "-hydride shift, the rearrangement that carbocations undergo in SN1 a"
     "nd E1 reactions, here in the 2,3-dimethyl-2-butyl cation, where both"
     " sides are the same tertiary cation. The hydrogen is halfway, 1.336 "
     "Å from both carbons (C-C 1.423 Å); play the one imaginary mode, 554i"
     " cm-1, to see it move. Under Localised MO, one electron pair is shar"
     "ed by H3, C1 and C2: the hydrogen moves with its electrons, as a hyd"
     "ride."},
    {"hydride_shift_irc",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, charge +1, IRC in both directions fr"
     "om the transition state. This calculation shows the 1,2-hydride shif"
     "t from one tertiary cation to the other; play the path to see the hy"
     "drogen cross. Both ends reach a minimum and have the same energy, 19"
     ".9 kJ/mol below the transition state (electronic energy). At each en"
     "d the hydrogen is bound to one carbon (1.13 Å) and 1.93 Å from the o"
     "ther, the cationic one, so a low barrier is all that separates the t"
     "wo cations."},
    // Keto-enol tautomerism (#1098)
    {"acetone_keto",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation, orbitals localised. This"
     " calculation shows acetone, the keto form (C=O 1.210 Å, C-C 1.519 Å), "
     "at -192.905528 Eh, the zero of energy for the acetone calculations of "
     "this topic."},
    {"propen_2_ol",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation, orbitals localised. This"
     " calculation shows propen-2-ol, the enol form of acetone (C=C 1.342 Å,"
     " C-O 1.362 Å, O-H 0.968 Å), at -192.882027 Eh, 61.7 kJ/mol above acet"
     "one."},
    {"keto_enol_ts",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, transition-state optimisation and freq"
     "uencies, orbitals localised. This calculation shows the direct 1,3-hyd"
     "rogen shift from acetone to propen-2-ol without water, with one imagin"
     "ary mode at -2115.91 cm-1, the hydrogen bridging carbon and oxygen acr"
     "oss a four-membered ring (C-H 1.506 Å, O-H 1.281 Å; among the localise"
     "d orbitals a delocalised C2-H3-C1 bond), and an electronic energy of -"
     "192.799160 Eh, 279.3 kJ/mol above acetone."},
    {"keto_enol_water",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation and frequencies. This cal"
     "culation shows the water molecule that relays the proton in the water"
     "-assisted transition state, at -76.321749 Eh; acetone plus this water "
     "is the reference energy for that transition state."},
    {"keto_enol_ts_water",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, transition-state optimisation and freq"
     "uencies, orbitals localised. This calculation shows the keto-enol tran"
     "sition state with one water molecule as a proton relay, with one imagi"
     "nary mode at -1763.05 cm-1, a six-membered ring in which one proton mo"
     "ves from carbon to water (C-H 1.471 Å, H-O 1.209 Å) while another move"
     "s from water to the carbonyl oxygen (O-H 1.178 Å, H-O 1.265 Å), and a"
     "n electronic energy of -269.187898 Eh, 103.4 kJ/mol above acetone plus"
     " water."},
    {"acac_keto",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation, orbitals localised. This"
     " calculation shows acetylacetone in its diketo form, with two C=O bond"
     "s of 1.210 Å on either side of a CH2 group, at -345.361645 Eh."},
    {"acac_enol",
     "ECCE-QM, B3LYP-D3(BJ)/def2-SVP, optimisation, orbitals localised. This"
     " calculation shows the enol form of acetylacetone, held by an intramol"
     "ecular O-H...O hydrogen bond (O-H 1.022 Å, H...O 1.548 Å, O...O 2.493 "
     "Å), at -345.370824 Eh, 24.1 kJ/mol below the diketo form."},
    {"sulfate",
     "ORCA, PBE0-D3BJ/def2-SVP with CPCM(water), frequencies with IR and "
     "Raman. This calculation shows the S–O stretches of the free "
     "sulfate ion, the reference for the sulfate complexes in this set."},
    {"co_nh3_5_oso3",
     "ORCA, PBE0-D3BJ/def2-SVP with CPCM(water), frequencies with IR and "
     "Raman. This calculation shows the S–O stretches of a sulfate bound "
     "to cobalt through one oxygen in [Co(NH3)5(OSO3)]+."},
    {"co_en2_cl_oso3",
     "ORCA, PBE0-D3BJ/def2-SVP with CPCM(water), optimisation, frequencies "
     "with IR and Raman. This calculation shows the S–O stretches of a "
     "sulfate bound through one oxygen in cis-[Co(en)2Cl(OSO3)], with the "
     "same Co(en)2 framework as the chelating and bridging complexes, so "
     "the sulfate bands can be compared directly. Chloride is the sixth "
     "ligand because it has no internal vibrations and its Co–Cl stretch "
     "lies near 300 cm⁻¹, below the sulfate and Co–O–S region."},
    {"co_en2_o2so2",
     "ORCA, PBE0-D3BJ/def2-SVP with CPCM(water), frequencies with IR and "
     "Raman. This calculation shows the S–O stretches of a sulfate "
     "chelating cobalt through two oxygens in cis-[Co(en)2(O2SO2)]+."},
    {"co2_en4_oh_so4_bridged",
     "ORCA, PBE0-D3BJ/def2-SVP with CPCM(water), frequencies with IR and "
     "Raman. This calculation shows the S–O stretches of a sulfate "
     "bridging two cobalt centres in [(en)2Co(μ-OH)(μ-SO4)Co(en)2]3+."},
    {"na_4_2_xtb", "xTB, GFN2-xTB, geometry optimisation of Na+(H2O)6 in the gas phase. This calculation shows the arrangement with four waters in the first shell and two beyond them, relaxed with the cheap method that starts the workflow."},
    {"na_4_2_orca", "ORCA, r2SCAN-3c, optimisation and frequencies of Na+(H2O)6, started from the xTB geometry of the step before. This calculation shows how the same arrangement (four waters in the first shell and two beyond them) looks at the DFT level, so that its energy can be compared with the xTB energy and with the other arrangements."},
    {"series_template",
     "ORCA, B3LYP-D3BJ/def2-SVP, single point. This calculation shows the "
     "template for New Series from This: its method and basis set are applied "
     "to the XYZ files in the structures folder next to it."},
    {"water_dimer",
     "ORCA, B3LYP-D3BJ/def2-SVP, single point. This calculation shows the "
     "water dimer, the complex for the density difference of the dimer "
     "minus its two water molecules (Density Map, Difference...)."},
    {"water_A",
     "ORCA, B3LYP-D3BJ/def2-SVP, single point. This calculation shows the "
     "hydrogen-bond donor molecule of the water dimer at its geometry in "
     "the dimer, fragment A of the density difference."},
    {"water_B",
     "ORCA, B3LYP-D3BJ/def2-SVP, single point. This calculation shows the "
     "hydrogen-bond acceptor molecule of the water dimer at its geometry in "
     "the dimer, fragment B of the density difference."},
    {"formaldehyde",
     "ORCA, PBE0-D3BJ/def2-SVP, frequencies with IR and Raman. This "
     "calculation shows the C=O stretch of the simplest carbonyl "
     "compound, the start of the carbonyl series."},
    {"acetaldehyde",
     "ORCA, PBE0-D3BJ/def2-SVP, frequencies with IR and Raman. This "
     "calculation shows how one methyl group changes the C=O stretch of "
     "an aldehyde."},
    {"acetone",
     "ORCA, PBE0-D3BJ/def2-SVP, frequencies with IR and Raman. This "
     "calculation shows the C=O stretch of a ketone with two methyl "
     "groups."},
    {"acetic_acid",
     "ORCA, PBE0-D3BJ/def2-SVP, frequencies with IR and Raman. This "
     "calculation shows the C=O stretch of a carboxylic acid."},
    {"acetate_anion",
     "ORCA, PBE0-D3BJ/def2-SVP with CPCM(water), frequencies with IR and "
     "Raman. This calculation shows that the carboxylate anion has two "
     "coupled CO2 stretches instead of one C=O stretch."},
    {"methyl_acetate",
     "ORCA, PBE0-D3BJ/def2-SVP, frequencies with IR and Raman. This "
     "calculation shows the C=O stretch of an ester."},
    {"ethyl_acetate",
     "ORCA, PBE0-D3BJ/def2-SVP, frequencies with IR and Raman. This "
     "calculation shows the C=O stretch of an ester with a longer alkoxy "
     "group."},
    {"methyl_propionate",
     "ORCA, PBE0-D3BJ/def2-SVP, frequencies with IR and Raman. This "
     "calculation shows the C=O stretch of an ester with a longer acyl "
     "group."},
    {"n_methylacetamide",
     "ORCA, PBE0-D3BJ/def2-SVP, frequencies with IR and Raman. This "
     "calculation shows the amide I and amide II bands of the peptide "
     "linkage in trans-N-methylacetamide."},
    {"ac_ala_nhme",
     "ORCA, PBE0-D3BJ/def2-SVP, frequencies with IR and Raman. This "
     "calculation shows the amide bands of a small peptide, Ac-Ala-NHMe "
     "in the C7eq conformation, with a hydrogen bond between its two "
     "amide groups."},
    {"alpha_d_glucopyranose",
     "ORCA, PBE0-D3BJ/def2-SVP, frequencies with IR and Raman. This "
     "calculation shows the O–H, C–H and C–O vibrations of a sugar in "
     "the 4C1 chair."},
    {"alpha_d_galactopyranose",
     "ORCA, PBE0-D3BJ/def2-SVP, frequencies with IR and Raman. This "
     "calculation shows how the axial C4 hydroxyl group of galactose "
     "changes the vibrational spectrum compared with glucose."},
    {"H",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the single"
     " electron of the hydrogen atom in the 1s orbital."},
    {"He",
     "ECCE-QM, B3LYP/aug-cc-pVTZ, energy. This calculation shows the two "
     "electrons of helium paired in the 1s orbital."},
    {"Li",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the single"
     " 2s electron of lithium outside its filled 1s orbital."},
    {"Be",
     "ECCE-QM, B3LYP/aug-cc-pVTZ, energy. This calculation shows the "
     "occupied orbitals of the beryllium atom, filled in order of increasing"
     " energy."},
    {"B",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the "
     "occupied orbitals of the boron atom, filled in order of increasing "
     "energy."},
    {"C",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the two 2p"
     " electrons of carbon in different p orbitals with parallel spins."},
    {"N",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the three "
     "2p electrons of nitrogen in different p orbitals with parallel spins."},
    {"O",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the four "
     "2p electrons of oxygen, two of them paired and two unpaired."},
    {"F",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the "
     "occupied orbitals of the fluorine atom, filled in order of increasing "
     "energy."},
    {"Ne",
     "ECCE-QM, B3LYP/aug-cc-pVTZ, energy. This calculation shows the full "
     "second shell of neon, with all its orbitals doubly occupied."},
    {"Na",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the single"
     " 3s electron of sodium outside its filled neon-like core."},
    {"Mg",
     "ECCE-QM, B3LYP/aug-cc-pVTZ, energy. This calculation shows the "
     "occupied orbitals of the magnesium atom, filled in order of increasing"
     " energy."},
    {"Al",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the "
     "occupied orbitals of the aluminium atom, filled in order of increasing"
     " energy."},
    {"Si",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the "
     "occupied orbitals of the silicon atom, filled in order of increasing "
     "energy."},
    {"P",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the "
     "occupied orbitals of the phosphorus atom, filled in order of "
     "increasing energy."},
    {"S",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the "
     "occupied orbitals of the sulfur atom, filled in order of increasing "
     "energy."},
    {"Cl",
     "ECCE-QM, ROB3LYP/aug-cc-pVTZ, energy. This calculation shows the "
     "occupied orbitals of the chlorine atom, filled in order of increasing "
     "energy."},
    {"Ar",
     "ECCE-QM, B3LYP/aug-cc-pVTZ, energy. This calculation shows the full "
     "third shell of argon, with all its orbitals doubly occupied."},
    {"Ca",
     "ECCE-QM, B3LYP/cc-pVTZ, energy. This calculation shows the two 4s "
     "electrons of calcium outside its argon-like core, with the 3d orbitals "
     "still empty."},
    {"Cr",
     "ECCE-QM, ROB3LYP/def2-TZVPD, energy. This calculation shows the "
     "3d5 4s1 configuration of chromium: five unpaired 3d electrons and one "
     "4s electron, all with parallel spins."},
    {"Cu",
     "ECCE-QM, ROB3LYP/def2-TZVPD, energy. This calculation shows the "
     "3d10 4s1 configuration of copper: a filled 3d shell and a single 4s "
     "electron."},
    {"Li_HF_neutral",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the "
     "lithium atom; with the cation, Tools > "
     "Energy Calculator gives the ionisation energy as the difference of "
     "their energies."},
    {"Li_HF_cation",
     "ECCE-QM, HF/aug-cc-pVTZ, energy. This calculation shows the "
     "lithium cation, the atom after loss of its outermost electron; its "
     "energy minus that of the neutral atom is "
     "the ionisation energy."},
    {"Be_HF_neutral",
     "ECCE-QM, HF/aug-cc-pVTZ, energy. This calculation shows the "
     "beryllium atom; with the cation, Tools > "
     "Energy Calculator gives the ionisation energy as the difference of "
     "their energies."},
    {"Be_HF_cation",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the "
     "beryllium cation, the atom after loss of its outermost electron; "
     "its energy minus that of the neutral atom "
     "is the ionisation energy."},
    {"C_HF_neutral",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the "
     "carbon atom; with the cation, Tools > "
     "Energy Calculator gives the ionisation energy as the difference of "
     "their energies."},
    {"C_HF_cation",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the "
     "carbon cation, the atom after loss of its outermost electron; its "
     "energy minus that of the neutral atom is "
     "the ionisation energy."},
    {"N_HF_neutral",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the "
     "nitrogen atom; with the cation, Tools > "
     "Energy Calculator gives the ionisation energy as the difference of "
     "their energies."},
    {"N_HF_cation",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the "
     "nitrogen cation, the atom after loss of its outermost electron; its "
     "energy minus that of the neutral atom is "
     "the ionisation energy."},
    {"O_HF_neutral",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the "
     "oxygen atom; with the cation, Tools > "
     "Energy Calculator gives the ionisation energy as the difference of "
     "their energies."},
    {"O_HF_cation",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the "
     "oxygen cation, the atom after loss of its outermost electron; its "
     "energy minus that of the neutral atom is "
     "the ionisation energy."},
    {"F_HF_neutral",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the "
     "fluorine atom; with the cation, Tools > "
     "Energy Calculator gives the ionisation energy as the difference of "
     "their energies."},
    {"F_HF_cation",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the "
     "fluorine cation, the atom after loss of its outermost electron; its "
     "energy minus that of the neutral atom is "
     "the ionisation energy."},
    {"Ne_HF_neutral",
     "ECCE-QM, HF/aug-cc-pVTZ, energy. This calculation shows the neon "
     "atom; with the cation, Tools > Energy "
     "Calculator gives the ionisation energy as the difference of their "
     "energies."},
    {"Ne_HF_cation",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the neon "
     "cation, the atom after loss of its outermost electron; its "
     "energy minus that of the neutral atom is "
     "the ionisation energy."},
    {"Li_PBE0_neutral",
     "ECCE-QM, UPBE0/aug-cc-pVDZ, energy. This calculation shows the "
     "lithium atom; with the anion, Tools > Energy Calculator gives the "
     "electron affinity as the difference of their energies."},
    {"Li_anion",
     "ECCE-QM, UPBE0/aug-cc-pVDZ, energy. This calculation shows the "
     "lithium anion, the atom with one extra electron; the energy of the "
     "neutral atom minus the energy of this anion is the electron "
     "affinity."},
    {"Be_PBE0_neutral",
     "ECCE-QM, UPBE0/aug-cc-pVDZ, energy. This calculation shows the "
     "beryllium atom; with the anion, Tools > Energy Calculator gives the "
     "electron affinity as the difference of their energies."},
    {"Be_anion",
     "ECCE-QM, UPBE0/aug-cc-pVDZ, energy. This calculation shows the "
     "beryllium anion, the atom with one extra electron; the energy of "
     "the neutral atom minus the energy of this anion is the electron "
     "affinity. The 2s orbital of beryllium is full, so the extra "
     "electron has to go into the higher 2p orbital, and the anion is "
     "not more stable than the atom."},
    {"C_PBE0_neutral",
     "ECCE-QM, UPBE0/aug-cc-pVDZ, energy. This calculation shows the "
     "carbon atom; with the anion, Tools > Energy Calculator gives the "
     "electron affinity as the difference of their energies."},
    {"N_PBE0_neutral",
     "ECCE-QM, UPBE0/aug-cc-pVDZ, energy. This calculation shows the "
     "nitrogen atom; with the anion, Tools > Energy Calculator gives the "
     "electron affinity as the difference of their energies."},
    {"O_PBE0_neutral",
     "ECCE-QM, UPBE0/aug-cc-pVDZ, energy. This calculation shows the "
     "oxygen atom; with the anion, Tools > Energy Calculator gives the "
     "electron affinity as the difference of their energies."},
    {"F_PBE0_neutral",
     "ECCE-QM, UPBE0/aug-cc-pVDZ, energy. This calculation shows the "
     "fluorine atom; with the anion, Tools > Energy Calculator gives the "
     "electron affinity as the difference of their energies."},
    {"C_anion",
     "ECCE-QM, UPBE0/aug-cc-pVDZ, energy. This calculation shows the "
     "carbon anion, the atom with one extra electron; the energy of the "
     "neutral atom minus the energy of this anion is the electron "
     "affinity."},
    {"N_anion",
     "ECCE-QM, UPBE0/aug-cc-pVDZ, energy. This calculation shows the "
     "nitrogen anion, the atom with one extra electron; the energy of "
     "the neutral atom minus the energy of this anion is the electron "
     "affinity. The 2p orbitals of nitrogen are half full, one "
     "electron in each, so the extra electron has to pair with one of "
     "them and feels the repulsion of that electron, and the anion is "
     "not more stable than the atom."},
    {"O_anion",
     "ECCE-QM, UPBE0/aug-cc-pVDZ, energy. This calculation shows the "
     "oxygen anion, the atom with one extra electron; the energy of the "
     "neutral atom minus the energy of this anion is the electron "
     "affinity."},
    {"F_anion",
     "ECCE-QM, UPBE0/aug-cc-pVDZ, energy. This calculation shows the "
     "fluorine anion, the atom with one extra electron; the energy of "
     "the neutral atom minus the energy of this anion is the electron "
     "affinity."},
    {"H_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the hydrogen atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"He_HF",
     "ECCE-QM, HF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the helium atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"Li_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the lithium atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"Be_HF",
     "ECCE-QM, HF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the beryllium atom in Hartree-Fock theory, where minus the"
     " energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"B_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the boron atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"C_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the carbon atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"N_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the nitrogen atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"O_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the oxygen atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"F_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the fluorine atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"Ne_HF",
     "ECCE-QM, HF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the neon atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"Na_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the sodium atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"Mg_HF",
     "ECCE-QM, HF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the magnesium atom in Hartree-Fock theory, where minus the"
     " energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"Al_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the aluminium atom in Hartree-Fock theory, where minus the"
     " energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"Si_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the silicon atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"P_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the phosphorus atom in Hartree-Fock theory, where minus "
     "the energy of the highest occupied orbital approximates the ionisation"
     " energy (Koopmans' theorem)."},
    {"S_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the sulfur atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"Cl_HF",
     "ECCE-QM, UHF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the chlorine atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"Ar_HF",
     "ECCE-QM, HF/aug-cc-pVTZ, energy. This calculation shows the orbital "
     "energies of the argon atom in Hartree-Fock theory, where minus the "
     "energy of the highest occupied orbital approximates the ionisation "
     "energy (Koopmans' theorem)."},
    {"Ne_HF_IVO",
     "ECCE-QM, HF/aug-cc-pVTZ, energy, improved virtual orbitals. This "
     "calculation shows the empty orbitals of neon computed as improved "
     "virtual orbitals, whose lowest members are the 3s and 3p orbitals."},
    {"CO",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the molecular orbitals of CO, carbon "
     "monoxide, and their energies."},
    {"F2",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the single bond of F2, since the pi "
     "and pi* orbitals are both full."},
    {"H2",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the two electrons of H2 in one "
     "bonding sigma orbital, with the empty antibonding sigma* orbital above"
     " it."},
    {"h2_bond_curve",
     "The energy of two hydrogen atoms as they approach, from 5.0 to 0.4 Å "
     "apart. This calculation shows how a chemical bond forms: the minimum of "
     "the curve is the bond length and its depth below the separated atoms "
     "is the bond energy."},
    {"h2_rhf_scan",
     "ORCA, RHF/cc-pVTZ, scan of the H-H distance from 4.0 to 0.3 Å. This "
     "calculation shows a closed-shell wavefunction that keeps equal ionic "
     "and covalent parts at every distance, so its energy at 4 Å lies far "
     "above that of two hydrogen atoms."},
    {"h2_uhf_scan",
     "ORCA, UHF/cc-pVTZ with a broken-symmetry guess, scan of the H-H "
     "distance from 4.0 to 0.3 Å. This calculation shows the unrestricted "
     "solution reaching the energy of two hydrogen atoms, with <S²> "
     "rising from 0 towards 1 beyond the Coulson-Fischer point between 1.2 "
     "and 1.3 Å."},
    {"h2_ccsd_scan",
     "ORCA, CCSD/cc-pVTZ, scan of the H-H distance from 4.0 to 0.3 Å. This "
     "calculation shows the curve that is exact for two electrons in this "
     "basis, the one the RHF and UHF scans are measured against."},
    {"h2_uhf_scan_out",
     "ORCA, UHF/cc-pVTZ without a broken-symmetry guess, scan of the H-H "
     "distance outwards from 0.5 to 4.0 Å. This calculation shows the SCF "
     "following its closed-shell solution from point to point, so it stays "
     "on the RHF curve where the inward broken-symmetry scan does not."},
    {"H2_cation",
     "ECCE-QM, UHF/cc-pVTZ, optimisation and frequencies, orbitals "
     "localised. This calculation shows H2+, held together by a single "
     "electron in the bonding sigma orbital. The orbitals are in two lists, "
     "one for each spin; H2_cation_paired_orbitals has one list for both."},
    {"H2_cation_paired_orbitals",
     "H2+ (paired orbitals). ECCE-QM, restricted open-shell HF/cc-pVTZ, "
     "optimisation and frequencies. This calculation shows the molecular "
     "orbitals of H2+ and their energies in one list, where an orbital has "
     "2, 1 or 0 electrons; H2_cation has a list for each spin."},
    {"HF",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the molecular orbitals of HF, "
     "hydrogen fluoride, and their energies."},
    {"HF_dipole",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals localised. "
     "This calculation shows how the bonding electrons of HF are pulled "
     "towards the more electronegative fluorine atom, so the bond is polar."},
    {"He2",
     "ECCE-QM, B3LYP/6-31G*, energy, orbitals localised. This calculation "
     "shows the molecular orbitals of two helium atoms, He2, 3.0 Å apart, "
     "and their energies."},
    {"He2_cation",
     "ECCE-QM, UHF/cc-pVTZ, optimisation and frequencies, orbitals "
     "localised. This calculation shows He2+, with two electrons in the "
     "bonding and one in the antibonding orbital, which makes a bond of half"
     " the strength of the one in H2. The orbitals are in two lists, one for "
     "each spin; He2_cation_paired_orbitals has one list for both."},
    {"He2_cation_paired_orbitals",
     "He2+ (paired orbitals). ECCE-QM, restricted open-shell HF/cc-pVTZ, "
     "optimisation and frequencies. This calculation shows the molecular "
     "orbitals of He2+ and their energies in one list, where an orbital has "
     "2, 1 or 0 electrons; He2_cation has a list for each spin."},
    {"Li2",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the single sigma bond of Li2, built "
     "from the 2s orbitals of the two lithium atoms."},
    {"LiF",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the very polar bond of LiF, whose bonding "
     "orbital lies almost entirely on fluorine."},
    {"LiH",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the bonding orbital of LiH, built "
     "from the lithium 2s and hydrogen 1s orbitals, with the bonding "
     "electrons shifted towards hydrogen."},
    {"N2",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the triple bond of N2, with one "
     "sigma and two pi bonding orbitals filled."},
    {"O2_paired_orbitals",
     "O2 (paired orbitals). ECCE-QM, restricted open-shell B3LYP/6-31G*, "
     "optimisation and frequencies. This calculation shows the molecular "
     "orbitals of O2 and their energies in one list, where an orbital has 2, "
     "1 or 0 electrons; O2_spins_separate has a list for each spin."},
    {"O2_spins_separate",
     "O2 (spins separate). ECCE-QM, unrestricted B3LYP/6-31G*, optimisation "
     "and frequencies, orbitals localised. This calculation shows the "
     "molecular orbitals of O2 and their energies in two lists, one for each "
     "spin; O2_paired_orbitals has one list for both."},
    {"CH3F",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals "
     "localised. This calculation shows the polar C-F bond of fluoromethane,"
     " with the dipole moment pointing along it from the CH3 group towards "
     "fluorine."},
    {"CO2",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals "
     "localised. This calculation shows that CO2 has polar C=O bonds but no "
     "dipole moment, because the two bond dipoles point in opposite "
     "directions and cancel."},
    {"HCN",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, optimisation. This calculation shows a "
     "linear molecule whose polar C-N triple bond and weakly polar C-H bond "
     "add to a dipole moment of 3.0 D, with the negative end at nitrogen. "
     "Its Bond Orders are 0.8 for C-H and 3.0 for C-N."},
    {"HBr",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals "
     "localised. This calculation shows the polar H-Br bond, with electron "
     "density shifted towards the more electronegative bromine atom, which "
     "gives the molecule a dipole moment."},
    {"HCl",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals "
     "localised. This calculation shows the polar H-Cl bond, with electron "
     "density shifted towards the more electronegative chlorine atom, which "
     "gives the molecule a dipole moment."},
    {"h2o_dimer",
     "ECCE-QM, B3LYP-D3(BJ)/def2-TZVP, optimisation and frequencies. This "
     "calculation shows a hydrogen bond: a Density Profile line from the "
     "bridging H to the O of the other molecule dips to a low minimum "
     "that is not zero, far below that along the O-H bond itself."},
    {"h2o_monomer",
     "ECCE-QM, B3LYP-D3(BJ)/def2-TZVP, optimisation and frequencies. This "
     "calculation shows a single water molecule, whose Density Map can be "
     "set beside those of the water dimer and of Na⁺·H₂O."},
    {"na_h2o",
     "ECCE-QM, B3LYP-D3(BJ)/def2-TZVP, optimisation and frequencies. This "
     "calculation shows a sodium ion held at the oxygen end of a water "
     "molecule: on a Density Profile line from Na to O the density between "
     "them falls to a low minimum, far below that of a covalent bond."},
    {"nacl_ion_pair",
     "ECCE-QM, B3LYP-D3(BJ)/def2-TZVP, optimisation and frequencies. This "
     "calculation shows an ionic bond: on a Density Profile line from Na to "
     "Cl the density between the two ions falls to a low minimum, far below "
     "that between H and Cl in HCl."},
    {"hcl_covalent",
     "ECCE-QM, B3LYP-D3(BJ)/def2-TZVP, optimisation and frequencies. This "
     "calculation shows a covalent bond to set beside the NaCl ion pair: on "
     "a Density Profile line from H to Cl the density stays high between "
     "the atoms."},
    {"ar_dimer",
     "ECCE-QM, B3LYP-D3(BJ)/def2-TZVP, optimisation and frequencies. This "
     "calculation shows two argon atoms held together by London dispersion: "
     "a Density Profile line from one atom to the other finds almost no "
     "density between them, so this attraction cannot be seen in the "
     "density."},
    {"B2",
     "ECCE-QM, UB3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the two unpaired electrons of B2, one "
     "in each of the two pi orbitals, which lie below the sigma orbital made "
     "from 2p. The orbitals are in two lists, one for each spin; "
     "B2_paired_orbitals has one list for both."},
    {"B2_paired_orbitals",
     "B2 (paired orbitals). ECCE-QM, restricted open-shell B3LYP/6-31G*, "
     "optimisation and frequencies. This calculation shows the molecular "
     "orbitals of B2 and their energies in one list, where an orbital has 2, "
     "1 or 0 electrons; B2 has a list for each spin."},
    {"C2",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the molecular orbitals of C2 and "
     "their energies."},
    {"LiH_dipole",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals localised. "
     "This calculation shows the dipole moment of LiH, with hydrogen the "
     "negative end, for comparison with HF, HCl, HBr, LiF and NaCl."},
    {"LiF_dipole",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals localised. "
     "This calculation shows the dipole moment of LiF, close to that of two "
     "whole charges, and its localised orbitals, four lone pairs on fluorine "
     "and no Li-F bond."},
    {"NaCl_dipole",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals localised. "
     "This calculation shows the dipole moment of a single NaCl molecule in "
     "the gas phase, the most ionic of the six polar diatomics of the topic."},
    {"H2O_dipole",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals localised. "
     "This calculation shows that the two polar O-H bonds of the bent water "
     "molecule add up to a dipole moment."},
    {"NH3_dipole",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals localised. "
     "This calculation shows that the three polar N-H bonds of the "
     "pyramidal ammonia molecule add up to a dipole moment."},
    {"BF3_dipole",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals localised. "
     "This calculation shows that BF3 has three polar B-F bonds but no "
     "dipole moment, because the bonds point to the corners of a triangle and "
     "cancel."},
    {"CH4_dipole",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals localised. "
     "This calculation shows that the four C-H bond dipoles of methane "
     "cancel, so the molecule has no dipole moment."},
    {"SF6_dipole",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals localised. "
     "This calculation shows that SF6 has six polar S-F bonds but no dipole "
     "moment, because opposite bonds cancel."},
    {"SO2",
     "ECCE-QM, B3LYP/aug-cc-pVDZ, geometry optimisation, orbitals "
     "localised. This calculation shows that SO2 is bent, so its two polar "
     "bonds do not cancel and the molecule has a dipole moment."},
    {"BF3",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the trigonal planar shape of BF3, "
     "with three bonding pairs and no lone pairs around boron."},
    {"BeCl2",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the linear shape of BeCl2, with two "
     "bonding pairs and no lone pairs around beryllium."},
    {"BrF5",
     "ECCE-QM, B3LYP/def2-SVP, optimisation and frequencies, orbitals "
     "localised. This calculation shows the square pyramidal shape of BrF5, "
     "with five bonding pairs and one lone pair around bromine."},
    {"CH4",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the tetrahedral shape of methane, "
     "with four bonding pairs around carbon."},
    {"ClF3",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the T shape of ClF3, with three "
     "bonding pairs and two lone pairs in equatorial positions around "
     "chlorine."},
    {"H2O",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the bent shape of water, with two "
     "bonding pairs and two lone pairs around oxygen."},
    {"NH3",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the trigonal pyramidal shape of "
     "ammonia, with three bonding pairs and one lone pair around nitrogen."},
    {"PF5",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the trigonal bipyramidal shape of "
     "PF5, in which the axial and the equatorial P-F bonds are not "
     "equivalent."},
    {"SF4",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the seesaw shape of SF4, with four "
     "bonding pairs and one lone pair in an equatorial position around "
     "sulfur."},
    {"SF6",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the octahedral shape of SF6, with "
     "six equivalent S-F bonds."},
    {"N2O",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows the linear molecule N2O, which is "
     "described by resonance between two Lewis structures. Its Bond Orders "
     "put the N-N bond at 2.3, between a double and a triple bond, and "
     "the N-O bond at 1.6, between a single and a double bond."},
    {"NO3_anion",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows that the three N-O bonds of the "
     "nitrate ion are equivalent, as the average of three resonance "
     "structures. Its Bond Orders give each N-O bond the same order, 1.4, "
     "between a single bond (1) and a double bond (2)."},
    {"O3",
     "ECCE-QM, B3LYP/6-31G*, optimisation and frequencies, orbitals "
     "localised. This calculation shows that the two O-O bonds of ozone are "
     "equivalent, as the average of two resonance structures. Its Bond "
     "Orders give each O-O bond the same order, 1.4, between a single "
     "bond (1) and a double bond (2)."},
    {"po_sc",
     "Quantum ESPRESSO, PBE, plane waves, the conventional cubic "
     "cell. This calculation shows the simple cubic packing of "
     "alpha polonium: one atom in the cubic cell, six nearest neighbours, "
     "and 52 % of the space filled by the atoms. "
     "The powder pattern has a line at every hkl, as nothing is extinguished."},
    {"na_bcc",
     "Quantum ESPRESSO, PBE, plane waves, the conventional cubic "
     "cell. This calculation shows the body-centred cubic packing of "
     "sodium: two atoms in the cubic cell, eight nearest neighbours, "
     "and 68 % of the space filled by the atoms. "
     "The powder pattern has only the lines with h+k+l even: 110, 200, 211."},
    {"al_fcc",
     "Quantum ESPRESSO, PBE, plane waves, the conventional cubic "
     "cell. This calculation shows the face-centred cubic packing of "
     "aluminium, with layers stacked ABC: four atoms in the cubic "
     "cell, twelve nearest neighbours, and 74 % of the space filled by "
     "the atoms. "
     "The powder pattern has only the lines with h, k and l all even or all odd: 111, 200, 220."},
    {"cu_fcc",
     "Quantum ESPRESSO, PBE, plane waves, the conventional cubic "
     "cell. This calculation shows the face-centred cubic packing of "
     "copper, with layers stacked ABC: four atoms in the cubic cell, "
     "twelve nearest neighbours, and 74 % of the space filled by the "
     "atoms. "
     "The powder pattern has only the lines with h, k and l all even or all odd: 111, 200, 220."},
    {"mg_hcp",
     "Quantum ESPRESSO, PBE, plane waves, the hexagonal "
     "cell. This calculation shows the hexagonal close packing of "
     "magnesium, with layers stacked ABA: two atoms in the hexagonal "
     "cell, twelve nearest neighbours, and 74 % of the space filled by "
     "the atoms. "
     "The powder pattern has the hexagonal lines 100, 002 and 101 at low angle."},
    {"nacl",
     "Quantum ESPRESSO, PBE, plane waves, the conventional cubic "
     "cell. This calculation shows the rock-salt structure of sodium "
     "chloride: a face-centred cubic lattice with a two-ion basis, in "
     "which each ion has six nearest neighbours of the other kind, "
     "arranged octahedrally. "
     "The powder pattern has a strong 200 line and a weak 111 line, since the two ions scatter differently."},
    {"cscl",
     "Quantum ESPRESSO, PBE, plane waves, the conventional cubic "
     "cell. This calculation shows the caesium chloride structure: one "
     "ion of each kind in the cubic cell, each with eight nearest "
     "neighbours of the other kind at the corners of a cube; the lattice "
     "is simple cubic, not body-centred, because the two ions differ. "
     "The powder pattern has a 100 line, which a body-centred lattice would extinguish, since the two ions scatter differently."},
    {"nacl_powder",
     "Quantum ESPRESSO, PBE, plane waves, the conventional cubic "
     "cell. This calculation shows the powder pattern of sodium chloride: "
     "the Na+ and Cl- ions scatter X-rays differently, so the 111 line is "
     "weak and the 200 line is strong, and the lines fall at the angles of "
     "a cubic cell with an edge of 5.64 A."},
    {"kcl",
     "Quantum ESPRESSO, PBE, plane waves, the conventional cubic "
     "cell. This calculation shows that potassium chloride gives a powder "
     "pattern with almost no 111 line, like a primitive cubic lattice with "
     "half the cell edge: K+ and Cl- have the same number of electrons, so "
     "they scatter X-rays alike and look like one kind of atom."},
    {"nacl_bragg",
     "Quantum ESPRESSO, PBE, plane waves, the conventional cubic "
     "cell. This calculation shows Bragg's law in a crystal of sodium "
     "chloride: in the h k 0 layer of reciprocal space a spot appears only "
     "where h and k are both even, and each spot is the reflection from a "
     "set of lattice planes of spacing d at the angle where 2 d sin(theta) "
     "equals a whole number of wavelengths."},
    {"bdna",
     "xTB, GFN-FF, single point of 20 base pairs of B-DNA. This calculation "
     "shows a double helix with ten base pairs per turn and a rise of about "
     "3.4 A per base pair, which gives a fibre pattern of layer lines with "
     "a strong reflection at 3.4 A on the meridian."},
    {"helix",
     "xTB, GFN-FF, single point of a polyalanine alpha-helix. This "
     "calculation shows a helix with 3.6 residues per turn and a rise of "
     "1.5 A per residue, which gives a fibre pattern with a strong "
     "reflection at 1.5 A on the meridian and a layer line at the pitch of "
     "5.4 A."},
    {"quartz",
     "Quantum ESPRESSO, PBE, plane waves, the hexagonal cell of alpha "
     "quartz built from its CIF file. This calculation shows SiO4 "
     "tetrahedra joined at their corners into helical chains along c; the "
     "three-fold screw axis extinguishes the 00l reflections unless l is "
     "a multiple of 3."},
    {"ice",
     "Quantum ESPRESSO, PBE-D3(BJ), plane waves (60 Ry), 6x4x4 k-points, atoms relaxed in the fixed cell. "
     "This calculation shows a molecular crystal in which water molecules are held together by hydrogen bonds, each O-H pointing at the oxygen of a neighbouring molecule. "
     "Structure: ice XI (Cmc21, proton-ordered), COD 1566645 (Leadbetter 1985, D2O neutron diffraction, D replaced by H)."},
    {"dryice",
     "Quantum ESPRESSO, PBE-D3(BJ), plane waves (60 Ry), 4x4x4 k-points, atoms relaxed in the fixed cell. "
     "This calculation shows a molecular crystal of linear CO2 molecules with no hydrogen bonds, held together only by weak dispersion forces, which is why dry ice sublimes so easily. "
     "Structure: CO2 (Pa-3, 150 K), COD 9007643."},
    {"urea",
     "Quantum ESPRESSO, PBE-D3(BJ), plane waves (60 Ry), 4x4x5 k-points, atoms relaxed in the fixed cell. "
     "This calculation shows a molecular crystal held together by hydrogen bonds from the N-H groups of each urea molecule to the C=O oxygens of its neighbours. "
     "Structure: urea (P-421m, neutron diffraction, 12 K), COD 9017318 (Swaminathan and Craven 1984)."},
    {"Molecular_and_covalent_solids/benzene",
     "Quantum ESPRESSO, PBE-D3(BJ), plane waves (60 Ry), 4x4x3 k-points, atoms relaxed in the fixed cell. "
     "This calculation shows a molecular crystal of benzene held together by dispersion forces alone, with the flat rings packed edge to face in a herringbone pattern. "
     "Structure: benzene I (Pbca, 150 K, X-ray), COD 7238223 (CrystEngComm 2010)."},
    {"sucrose",
     "Quantum ESPRESSO, PBE-D3(BJ), plane waves (60 Ry), 2x2x2 k-points, single point (scf). "
     "This calculation shows a molecular crystal of sugar molecules joined by a network of O-H...O hydrogen bonds between their hydroxyl groups. "
     "Structure: sucrose (P21, 100 K), COD 7244614 (X-ray wavefunction refinement, RSC Adv. 2022)."},
    {"diamond",
     "Quantum ESPRESSO, PBE-D3(BJ), plane waves (60 Ry), 6x6x6 k-points, atoms relaxed in the fixed cell. "
     "This calculation shows a covalent network solid: every carbon atom is bonded tetrahedrally to four others, so the whole crystal is one molecule with no weak links. "
     "Structure: diamond (Fd-3m, conventional cell), standard structure."},
    {"graphite",
     "Quantum ESPRESSO, PBE-D3(BJ), plane waves (60 Ry), 10x10x4 k-points, atoms relaxed in the fixed cell. "
     "This calculation shows a solid that is covalent in two dimensions only: each carbon atom is bonded to three others in flat hexagonal sheets, and the sheets are held together by dispersion forces, so they slide over each other easily. "
     "Structure: graphite (P63/mmc, AB stacking), standard structure."},
    {"aluminium_bands",
     "ECCE-PW, PBE, plane waves (40 Ry), 16x16x16 k-points, the primitive cell "
     "with one atom, bands along the path L, Γ, X, W, K, Γ and density of "
     "states; a run of under a minute with two processors. This calculation "
     "shows the energy bands of aluminium. Open Band Structure under "
     "Properties, and beside it that of silicon_bands and "
     "sodium_chloride_bands: the three have the same path and the same energy "
     "window. Look at where the filled bands (blue) end and what is above "
     "them, and at the density of states at 0 eV. The occupations are smeared "
     "(0.02 Ry), as a metal needs."},
    {"silicon_bands",
     "ECCE-PW, PBE, plane waves (36 Ry), 8x8x8 k-points, the primitive cell "
     "with two atoms, bands along the path L, Γ, X, W, K, Γ and density of "
     "states; a run of under a minute with two processors. This calculation "
     "shows the energy bands of silicon. Open Band Structure under Properties, "
     "and beside it that of aluminium_bands and sodium_chloride_bands: the "
     "three have the same path and the same energy window. Look at where the "
     "filled bands (blue) end and what is above them, and at the density of "
     "states at 0 eV."},
    {"sodium_chloride_bands",
     "ECCE-PW, PBE, plane waves (88 Ry), 6x6x6 k-points, the primitive cell "
     "with one sodium and one chloride ion, bands along the path L, Γ, X, W, "
     "K, Γ and density of states; a run of about a minute with two processors. "
     "This calculation shows the energy bands of sodium chloride. Open Band "
     "Structure under Properties, and beside it that of aluminium_bands and "
     "silicon_bands: the three have the same path and the same energy window. "
     "Look at where the filled bands (blue) end and what is above them, and at "
     "the density of states at 0 eV."},
    {"argon_gas",
     "ECCE-MD, Lennard-Jones argon, 256 atoms, 300 K, 0.032 g/cm^3 (about 20 "
     "bar), 400 ps after 100 ps of equilibration; a run of a few seconds. This "
     "calculation shows argon as a gas. argon_liquid and argon_solid have the "
     "same 256 atoms at another density and temperature: compare the "
     "trajectories, and in MD Analysis the radial distribution and the "
     "displacement."},
    {"argon_gas_120K",
     "ECCE-MD, Lennard-Jones argon, 256 atoms, 120 K, 0.032 g/cm^3, 400 ps "
     "after 100 ps of equilibration; a run of a few seconds. This calculation shows "
     "the box of "
     "argon_gas at 40 % of its temperature. Open Speed Distribution and "
     "draw argon_gas and argon_gas_1000K over it with Compare...: as the "
     "temperature rises, the peak moves to higher speeds and the curve "
     "broadens. The mean speed grows as the square root of T; "
     "Maxwell-Boltzmann gives 252 m/s at 120 K, 399 at 300 K and 728 at "
     "1000 K."},
    {"argon_gas_1000K",
     "ECCE-MD, Lennard-Jones argon, 256 atoms, 1000 K, 0.032 g/cm^3, 400 ps "
     "after 100 ps of equilibration; a run of a few seconds. This calculation shows "
     "the box of "
     "argon_gas at more than three times its temperature. Open Speed "
     "Distribution and draw argon_gas and argon_gas_120K over it with "
     "Compare...: as the temperature rises, the peak moves to higher speeds "
     "and the curve broadens. The mean speed grows as the square root of T; "
     "Maxwell-Boltzmann gives 252 m/s at 120 K, 399 at 300 K and 728 at "
     "1000 K."},
    {"argon_liquid",
     "ECCE-MD, Lennard-Jones argon, 256 atoms, 90 K, 1.38 g/cm^3, 160 ps after "
     "40 ps of equilibration; a run of a few seconds. This calculation shows "
     "argon as a liquid. Compare the trajectory, the radial distribution and "
     "the displacement with argon_gas and argon_solid."},
    {"argon_solid",
     "ECCE-MD, Lennard-Jones argon, 256 atoms, 40 K, 1.75 g/cm^3, 160 ps after "
     "40 ps of equilibration, from the crystal (face-centred cubic, edge 5.33 "
     "Å); a run of a few seconds. This calculation shows argon as a solid. "
     "Compare the trajectory, the radial distribution and the displacement "
     "with argon_gas and argon_liquid."},
    {"noble_gas_speeds",
     "ECCE-MD, Lennard-Jones atoms, 256 each of Ne, Ar, Kr and Xe in one box, "
     "300 K, about 20 bar, 400 ps after 100 ps of equilibration. This "
     "calculation shows the speeds of four gases at one temperature: look at "
     "the Speed Distribution of each element."},
    {"water_liquid",
     "ECCE-MD, SPC/E water, 216 molecules, 298 K, 1 bar, 80 ps after 20 ps of "
     "equilibration; a run of a few minutes. This calculation shows liquid "
     "water: look at the trajectory, the radial distribution of O to O and O "
     "to H, and the density, which the run finds itself because the pressure "
     "is given."},
    {"ar-gas-300K",
     "GROMACS, Lennard-Jones argon, 1000 atoms, 300 K, 20 bar, 2 ns. This "
     "calculation shows the Maxwell-Boltzmann distribution of atomic speeds "
     "(mean 398 m/s) and the mean-square displacement of an almost ideal "
     "gas, which grows as t^2 while the atoms fly freely and as t once "
     "collisions have randomised their direction (D = 930 x 10^-5 cm^2/s). "
     "The trajectory holds the first 80 ps, a frame every 0.4 ps: follow one "
     "atom from collision to collision."},
    {"he-gas",
     "GROMACS, Lennard-Jones helium, 1000 atoms, 300 K, 20 bar, 2 ns. This "
     "calculation shows the Maxwell-Boltzmann distribution of the lighter "
     "helium atoms (mean 1259 m/s, faster than argon by the square root of "
     "the mass ratio) and their diffusion (D = 8250 x 10^-5 cm^2/s); use "
     "Compare to draw the argon gas over it. The trajectory holds the first "
     "80 ps, a frame every 0.4 ps."},
    {"ar-liquid",
     "GROMACS, Lennard-Jones argon, 1000 atoms, 85 K, 1.40 g/cm^3, 2 ns. "
     "This calculation shows the mean-square displacement of a liquid: "
     "after a free flight of about 0.1 ps each atom is held by its "
     "neighbours and the displacement grows linearly (D = 1.75 x 10^-5 "
     "cm^2/s, about 530 times smaller than in the argon gas); use Compare "
     "to draw the gas over it. The trajectory holds the first 150 ps, a "
     "frame every 1 ps: an atom moves about a third of its diameter "
     "between frames and changes its neighbours within the film."},
    {"water-spce",
     "GROMACS, SPC/E water, 977 molecules, 298 K, 1 bar, PME, 5 ns. This "
     "calculation shows the diffusion of liquid water from the mean-square "
     "displacement of the molecular centres of mass (D = 2.59 x 10^-5 "
     "cm^2/s, Einstein fit over 642-2500 ps). The trajectory holds the first "
     "100 ps, a frame every 0.5 ps."},
    {"decane-opls",
     "GROMACS, OPLS-AA n-decane, 200 molecules, 298 K, 1 bar, 5 ns. This "
     "calculation shows the diffusion of a liquid hydrocarbon from the "
     "mean-square displacement of the molecular centres of mass (D = 0.82 x "
     "10^-5 cm^2/s, about three times smaller than for water); use Compare "
     "to draw the water over it. The trajectory holds the first 500 ps, a "
     "frame every 5 ps: the chains slide past each other, 0.2 nm between "
     "frames and about 1.6 nm, more than their own length, in all."},
    {"nacl-dissolving",
     "GROMACS, a NaCl crystal of 64 ions in 4005 SPC/E water molecules "
     "(Joung-Cheatham ions), 300 K, 1 bar, 20 ns; the trajectory holds the "
     "first 3 ns in 101 frames, centred on the crystal. This calculation shows the "
     "crystal dissolving: ions leave from the corners and edges first, each "
     "taking a shell of water molecules with it."},
    {"ice-to-steam",
     "GROMACS, a slab of 1600 TIP4P/Ice molecules (ice Ih) with vacuum "
     "above and below, heated from 200 K to 650 K over 40 ns and held at "
     "650 K for 10 ns. This calculation shows melting as a jump in the "
     "potential energy a little above the model's melting point (a heating "
     "ramp overshoots), then molecules evaporating from the liquid into the "
     "vacuum from the middle of the ramp onward, until the vapour "
     "spreads through the whole box. The trajectory holds a frame every "
     "0.5 ns: the ice stays in place at first and has melted by 10 ns."},
    {"ar-gas-40K",
     "GROMACS, Lennard-Jones argon, a crystal slab of 864 atoms in vacuum, "
     "40 K, 5 ns. This calculation shows a solid: the atoms vibrate about "
     "their lattice sites and the mean-square displacement stays flat, yet "
     "their speeds follow the Maxwell-Boltzmann distribution as in a gas; "
     "use Compare to draw the warmer slabs over it."},
    {"ar-gas-100K",
     "GROMACS, Lennard-Jones argon, the same slab at 100 K, 5 ns. This "
     "calculation shows the crystal melted into a liquid that holds "
     "together, with a few atoms evaporated into the space around it."},
    {"ar-gas-130K",
     "GROMACS, Lennard-Jones argon, the same slab at 130 K, 5 ns. This "
     "calculation shows a liquid close to its critical point: the slab "
     "spreads out and many atoms are in the vapour."},
    {"ar-gas-200K",
     "GROMACS, Lennard-Jones argon, the same slab at 200 K, 5 ns. This "
     "calculation shows a gas: no liquid is left and the atoms fill the box "
     "evenly."},
    {"trpcage", "GROMACS, AMBER99SB-ILDN, TIP3P. This study shows the stages "
                "of a molecular dynamics simulation: preparation, energy "
                "minimisation, equilibration and production. The temperature "
                "and energy plots show the system settling during "
                "equilibration; the run is too short to show folding."},
};

// The note an example calculation gets: a "<folder>/<calc>" entry wins
// over a bare one, since names repeat across sets.
static const char *exampleNote(const string &folder, const string &calc)
{
  const string qualified = folder + "/" + calc;
  for (const auto &note : kNotes)
    if (qualified == note.name) return note.text;
  for (const auto &note : kNotes)
    if (calc == note.name) return note.text;
  return nullptr;
}


// A set's project carries the version only once everything is in it. Until
// then it says "unfinished", or nothing if ECCE stopped right after making it.
// "unfinished <topic>/<calc>" names what is being parsed: unlike a copy, that
// is made in its final place, so what is there after a crash is half of it.
static const char *const kSetUnfinished = "unfinished";

static void markExampleSet(Resource *proj, const string &value)
{
  vector<MetaDataResult> mark(1);
  mark[0].name = VDoc::getEcceNamespace() + ":exampleSet";
  mark[0].value = value;
  proj->addProps(mark);
}

// True if the set's project is there and its import never came to the end.
static bool exampleSetUnfinished(const ExampleSet& set)
{
  EDSIServerCentral central;
  Resource *proj = EDSIFactory::getResource(
      central.getDefaultUserHome().getChild(kExamplesTop).getChild(set.project));
  if (!proj) return false;
  const string have = proj->getProp(VDoc::getEcceNamespace() + ":exampleSet");
  return have.empty() || have.find(kSetUnfinished) == 0;
}


string CalcMgr::openExampleSet(const string& setId, string& message,
                               bool& created)
{
  created = false;
  p_examplesKept.clear();
  const ExampleSet *set = nullptr;
  for (const ExampleSet& s : exampleSets())
    if (setId == s.id) set = &s;
  if (!set) {
    message = "There is no example set " + setId + ".";
    return "";
  }
  const string dir = set->dir;
  EDSIServerCentral central;
  EcceURL home = central.getDefaultUserHome();
  Resource *homeRes = EDSIFactory::getResource(home);
  if (!homeRes) {
    message = "Cannot reach your home folder for the examples.";
    return "";
  }
  for (const ExampleTopic &t : set->topics) {
    for (const ExampleOut &o : t.outputs) {
      if (!SFile(dir + o.rel).exists()) {
        message = "The example calculations are not installed (" + dir +
                  o.rel + " is missing).";
        return "";
      }
    }
  }

  // Flat projects of an earlier version must not sit beside or inside the
  // new ones.
  removeOldExamples();
  ResourceType *projectType =
      ResourceDescriptor::getResourceDescriptor().getResourceType(
          "collection", "ecceProject", "");
  Resource *topRes = EDSIFactory::getResource(home.getChild(kExamplesTop));
  if (!topRes) {
    topRes = homeRes->createChild(kExamplesTop, projectType);
    if (WxResourceTreeItemData *homeNode = findNode(home, false, false))
      p_treeCtrl->refresh(homeNode);
  }
  if (!topRes) {
    message = string("Cannot create the project ") + kExamplesTop + ".";
    return "";
  }
  const EcceURL topUrl = topRes->getURL();
  const string name = string(kExamplesTop) + "/" + set->project;
  // An existing project is topped up: only topics and calculations that
  // are missing are imported, nothing the user has is touched.
  Resource *proj = EDSIFactory::getResource(topUrl.getChild(set->project));
  const bool topUp = proj != nullptr;
  if (!proj) {
    created = true;
    proj = topRes->createChild(set->project, projectType);
  }
  if (!proj) {
    message = "Cannot create the project " + name + ".";
    return "";
  }
  auto childOf = [](Resource *parent, const string &child) -> Resource * {
    return parent ? EDSIFactory::getResource(parent->getURL().getChild(child))
                  : nullptr;
  };
  {
    const string at = string(kSetUnfinished) + " ";
    const string half = proj->getProp(VDoc::getEcceNamespace() + ":exampleSet");
    for (const ExampleTopic &topic : set->topics) {
      if (half.find(at) != 0) break;
      Resource *folder = topic.name.empty()
          ? proj : childOf(proj, treeName(topic.name));
      for (const ExampleOut &ex : topic.outputs) {
        if (half != at + treeName(topic.name) + "/" + ex.calc) continue;
        Resource *calc = childOf(folder, ex.calc);
        if (!calc) continue;
        cerr << "Organizer: removing the half imported " << ex.calc << endl;
        // The tree's items point at the resources: drop them first.
        WxResourceTreeItemData *node =
            findNode(folder->getURL(), false, false);
        if (node) p_treeCtrl->DeleteChildren(node->GetId());
        calc->remove();
        if (node) p_treeCtrl->refresh(node);
      }
    }
  }
  std::map<const ExampleTopic *, vector<const ExampleOut *>> missing;
  std::set<const ExampleOut *> stale;   // there, to be replaced
  std::map<const ExampleOut *, string> staleNote;   // ECCE's note on it
  // stored copies made now, to be fingerprinted once ECCE's note is on them
  vector<std::pair<EcceURL, string>> toSeal;
  vector<string> kept;
  int nExamples = 0;
  const string stampKey = VDoc::getEcceNamespace() + ":exampleStamp";
  const string keptKey = VDoc::getEcceNamespace() + ":exampleKept";
  // Fingerprints of the copies earlier releases made, so an untouched one
  // is replaced although the shipped example changed since.
  std::set<string> earlier;
  {
    std::ifstream in((dir + "../earlier-copies.txt").c_str());
    string line;
    while (std::getline(in, line))
      if (!line.empty() && line[0] != '#') earlier.insert(line);
  }
  for (const ExampleTopic &topic : set->topics) {
    Resource *folder = topic.name.empty() ? proj
                                          : childOf(proj, treeName(topic.name));
    for (const ExampleOut &ex : topic.outputs) {
      Resource *have = childOf(folder, ex.calc);
      // A copy made before the shipped one was re-stored keeps its old
      // results (no orbitals, say) for good unless it is replaced (#1434).
      // Only when the new copy is a fast stored one, so a parse fallback
      // cannot repeat at every top-up; a changed annotation keeps it.
      if (have && !ex.run) {
        const string stored = dir + ex.dirRel + "/stored";
        const string calcName = StoredCalcCopy::calcName(stored);
        const string stamp = StoredCalcCopy::storedStamp(stored);
        if (calcName == ex.calc && !getenv("ECCE_NO_PREPARSED") &&
            StoredCalcCopy::isCurrent(stored, dir + ex.rel) &&
            have->getProp(stampKey) != stamp) {
          const char *ours = exampleNote(folder ? folder->getName() : "",
                                         ex.calc);
          string why;
          if (StoredCalcCopy::untouched(have->getURL(), stored + "/" + calcName,
                                        set->id + "/" + ex.dirRel + "/" + calcName,
                                        ours ? ours : "", why, &earlier)) {
            stale.insert(&ex);
            staleNote[&ex] = ours ? ours : "";
          } else {
            if (getenv("ECCE_DIAG")) cerr << "Organizer: example kept: " << ex.calc << " (" << why
                 << ")" << endl;
            // Named to the user once per shipped version, not at every start.
            if (have->getProp(keptKey) != stamp) {
              kept.push_back(ex.calc);
              have->addProp(keptKey, stamp);
            }
          }
        }
      }
      if (!have || stale.count(&ex)) {
        missing[&topic].push_back(&ex);
        nExamples++;
      }
    }
  }
  // Copies of examples this set no longer ships go, when they are still
  // what ECCE copied (same test as for a replacement); a topic folder that
  // is empty then goes too.  Only inside this set's project.
  if (topUp) {
    struct Dropped { string folder, calc, identity; };
    vector<Dropped> dropped;
    {
      std::ifstream in((dir + "../dropped-examples.txt").c_str());
      string line;
      while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream f(line);
        Dropped d;
        if (f >> d.folder >> d.calc >> d.identity &&
            d.identity.compare(0, set->id.size() + 1, set->id + "/") == 0 &&
            d.folder.find('/') == string::npos && d.calc.find('/') == string::npos)
          dropped.push_back(d);
      }
    }
    std::set<string> touchedFolders;
    for (const Dropped &d : dropped) {
      bool shipped = false;
      for (const ExampleTopic &topic : set->topics)
        if (!topic.name.empty() && treeName(topic.name) == d.folder)
          for (const ExampleOut &ex : topic.outputs)
            if (ex.calc == d.calc) shipped = true;
      if (shipped) continue;
      Resource *folder = childOf(proj, d.folder);
      Resource *old = childOf(folder, d.calc);
      if (!old) continue;
      string why;
      if (!StoredCalcCopy::unchangedSinceCopied(old->getURL(), d.identity, why,
                                                &earlier)) {
        cerr << "Organizer: example kept: " << d.calc << " (" << why
             << ", no longer shipped)" << endl;
        continue;
      }
      // The tree's items point at the resources: drop them first.
      WxResourceTreeItemData *node = findNode(folder->getURL(), false, false);
      if (node) p_treeCtrl->DeleteChildren(node->GetId());
      if (!old->remove()) continue;
      cerr << "Organizer: example removed: " << d.calc
           << " (no longer shipped)" << endl;
      touchedFolders.insert(d.folder);
      if (node) p_treeCtrl->refresh(node);
    }
    for (const string &name : touchedFolders) {
      bool shipped = false;
      for (const ExampleTopic &topic : set->topics)
        if (!topic.name.empty() && treeName(topic.name) == name) shipped = true;
      Resource *folder = childOf(proj, name);
      if (shipped || !folder) continue;
      std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(folder->getURL()));
      vector<ResourceResult> left;
      if (!edsi || !edsi->listCollection(left) || !left.empty()) continue;
      WxResourceTreeItemData *node = findNode(proj->getURL(), false, false);
      if (node) p_treeCtrl->DeleteChildren(node->GetId());
      if (folder->remove()) {
        cerr << "Organizer: example topic removed: " << name << endl;
        if (node) p_treeCtrl->refresh(node);
      }
    }
  }
  // Steps imported by an older build lack the "!key" roles of workflow.txt
  // (the Rate box needs them); fill in what is unset, nothing else.
  if (topUp) {
    const string ns = VDoc::getEcceNamespace();
    for (const ExampleTopic &topic : set->topics) {
      if (!topic.workflow || topic.name.empty()) continue;
      Resource *folder = childOf(proj, treeName(topic.name));
      for (const auto &k : topic.keys) {
        Resource *step = childOf(folder, k.calc);
        if (!step) continue;
        if (!k.role.empty() && step->getProp(ns + ":recipe.key").empty())
          step->addProp(ns + ":recipe.key", k.role);
        if (step->getProp(ns + ":recipe.thermo").empty())
          step->addProp(ns + ":recipe.thermo", k.thermo ? "1" : "0");
      }
    }
  }
  if (!kept.empty()) {
    p_examplesKept = "Not replaced by the new version, because they were "
        "changed or are older: ";
    for (size_t i = 0; i < kept.size() && i < 3; i++)
      p_examplesKept += (i ? ", " : "") + kept[i];
    if (kept.size() > 3)
      p_examplesKept += " and " + std::to_string(kept.size() - 3) + " more";
    p_examplesKept += ". To get a new one, rename yours and open the example "
                      "set again.";
  }
  const string keptNote = p_examplesKept.empty() ? "" : " " + p_examplesKept;
  if (nExamples > 0) markExampleSet(proj, kSetUnfinished);
  if (topUp && nExamples == 0) {
    markExampleSet(proj, kExampleSetVersion);
    findNode(topUrl.getChild(set->project), true, true);
    setContextPanel();
    message = "The example calculations are in the project " + name + "." +
              keptNote;
    return name;
  }

  EcceURL project = proj->getURL();
  if (WxResourceTreeItemData *topNode = findNode(topUrl, false, false))
    p_treeCtrl->refresh(topNode);

  // The topic's project is selected while its calculations are imported
  // (getContainer files each calculation under the selection's project);
  // the tree is rebuilt once afterwards, not per calculation.
  p_batchImport = true;
  std::set<string> added;           // calculations imported now
  vector<string> addedTopics;
  const auto t0 = std::chrono::steady_clock::now();
  double gmxSeconds = 0;
  ResourceType *workflowType = 0;
  for (ResourceType *rt :
       ResourceDescriptor::getResourceDescriptor().getResourceTypes())
    if (rt->getName() == "workflow") workflowType = rt;
  {
    WxCalcImport dlg(this);
    dlg.registerListener(this);
    // Shown at once: the import is always slow, and the window was
    // otherwise silent for its whole length.
    ewxProgressDialog progress(_("Example calculations"),
        _("Importing example calculations"), nExamples, this,
        wxPD_APP_MODAL | wxPD_SMOOTH);
    int step = 0;
    for (const ExampleTopic &topic : set->topics) {
    auto todo = missing.find(&topic);
    if (todo == missing.end()) continue;
    Resource *parent = proj;
    if (!topic.name.empty()) {
      parent = childOf(proj, treeName(topic.name));
      if (!parent) {
        parent = proj->createChild(treeName(topic.name),
                                   topic.workflow ? workflowType : projectType);
        if (parent) addedTopics.push_back(topic.name);
      }
      if (!parent) {
        p_batchError = "Cannot create the topic " + topic.name + ".";
        continue;
      }
      if (WxResourceTreeItemData *n = findNode(project, false, false))
        p_treeCtrl->refresh(n);
    }
    Session *flow = topic.workflow ? dynamic_cast<Session*>(parent) : 0;
    // Calculation names can repeat in other topics and sets; only this
    // topic's workflow definitions may be used by the import callbacks.
    p_flowSources.clear();
    p_flowHessian.clear();
    p_flowKeys.clear();
    if (flow)
    {
      for (const auto &l : topic.links)
        p_flowSources[l.to].push_back({l.from, l.name});
      for (const auto &h : topic.hessian) p_flowHessian[h.first] = h.second;
      for (const auto &k : topic.keys) p_flowKeys[k.calc] = {k.role, k.thermo};
    }
    findNode(parent->getURL(), true, true);
    for (const ExampleOut *exp : todo->second) {
      const ExampleOut &ex = *exp;
      added.insert(ex.calc);
      const char *rel = ex.rel.c_str();
      // "mopac-ammonia" is shown as "MOPAC ammonia"
      string label;
      {
        size_t dash = ex.name.find('-');
        size_t from = dash == string::npos ? 0 : dash + 1;
        string code = CodeChoice::labelOfPrefix(ex.name.substr(0, dash));
        string what = ex.name.substr(from);
        label = code + " " + what;
      }
      step++;
      // Update() also pumps events: the window keeps painting and answering.
      auto show = [&](const string &detail) {
        string text = string("Importing example calculations: ") +
            std::to_string(step) + " of " + std::to_string(nExamples) + " - " +
            label + detail;
        // Test hook "<step> <url>": a Viewer request queued as a message
        // would be, so it runs inside the next Update(), mid-import (#1249).
        static const char *during = getenv("ECCE_TEST_START_DURING_IMPORT");
        static bool fired = false;
        if (during && !fired && detail.empty() && atoi(during) == step) {
          fired = true;
          string url = strchr(during, ' ') ? strchr(during, ' ') + 1 : "";
          cerr << "Organizer: test start during import at step " << step
               << endl;
          wxTheApp->CallAfter([this, url]() {
            startApp("CalculationViewer", 0, url);
          });
        }
        progress.Update(step - 1, wxString::FromUTF8(text.c_str()));
        cerr << "Organizer: example progress: " << step << " of "
             << nExamples << " - " << label << detail << endl;
      };
      show("");
      auto parsing = [&](bool on) {
        if (Resource *p = EDSIFactory::getResource(project))
          markExampleSet(p, on ? string(kSetUnfinished) + " " +
                                     treeName(topic.name) + "/" + ex.calc
                               : string(kSetUnfinished));
      };
      // A directory is a GROMACS run (GromacsImport.H), a study named
      // after the example.
      if (ex.run) {
        string why;
        const auto g0 = std::chrono::steady_clock::now();
        parsing(true);
        if (importGromacsRun(parent, ex.calc, dir + rel, why,
                             [&](const string &task) {
                               show(" (" + task + ")");
                             }).empty() || !why.empty())
          p_batchError = why;
        parsing(false);
        gmxSeconds += std::chrono::duration<double>(
            std::chrono::steady_clock::now() - g0).count();
      } else {
        // A copy of what the parsers made of this very output when the
        // package was built is much faster than parsing it again; the
        // parse stays as the fallback.
        bool copied = false;
        const string stored = dir + ex.dirRel + "/stored";
        const string calcName = StoredCalcCopy::calcName(stored);
        string why;
        const auto c0 = std::chrono::steady_clock::now();
        // A refusal falls back to the parse; say which check refused, since
        // the only other sign is a slow first start.
        const bool usePreparsed = !getenv("ECCE_NO_PREPARSED");
        if (usePreparsed && calcName.empty()) {
          why = StoredFiles::refused(stored);
          if (why.empty()) why = "no single stored/<calc> in " + stored;
        } else if (usePreparsed &&
                   !StoredCalcCopy::isCurrent(stored, dir + rel)) {
          const string have = StoredCalcCopy::storedStamp(stored);
          why = "stamp " + (have.empty() ? string("(unreadable)") : have) +
                " != " + StoredCalcCopy::stampOf(dir + rel) + " for " +
                dir + rel;
        }
        const string identity = set->id + "/" + ex.dirRel + "/" + calcName;
        // Another client may have changed the old one since it was found
        // untouched: asked again just before it is replaced.
        auto stillUntouched = [&](const EcceURL &old) {
          string because;
          const bool ok = StoredCalcCopy::untouched(
              old, stored + "/" + calcName, identity, staleNote[&ex], because,
              &earlier);
          if (!ok)
            if (getenv("ECCE_DIAG")) cerr << "Organizer: example kept: " << ex.calc << " (" << because
                 << ")" << endl;
          return ok;
        };
        if (usePreparsed && why.empty() &&
            StoredCalcCopy::copy(parent, stored + "/" + calcName, calcName,
                                 identity, why, stale.count(&ex) > 0,
                                 stillUntouched)) {
          toSeal.emplace_back(parent->getURL().getChild(calcName), identity);
          cerr << "Organizer: example copied: " << calcName << " in "
               << std::chrono::duration<double>(
                      std::chrono::steady_clock::now() - c0).count()
               << " s" << endl;
          copied = true;
          if (stale.count(&ex))
            cerr << "Organizer: example refreshed: " << ex.calc << endl;
        } else if (stale.count(&ex)) {
          // the old one is still in its place; a parse would make a second
          cerr << "Organizer: example not refreshed (" << why << ")" << endl;
          added.erase(ex.calc);
          p_batchError = ex.calc + ": " + why + ". The old one is unchanged";
        } else {
          if (!why.empty())
            cerr << "Organizer: example copy failed (" << why
                 << "), parsing" << endl;
          parsing(true);
          dlg.importFile(unpackedExample(dir, ex.rel));
          parsing(false);
        }
        // A parsed step joins at importValidationComplete().
        if (flow && copied)
          joinExampleWorkflow(EDSIFactory::getResource(
              flow->getURL().getChild(ex.calc)));
      }
    }
    }
    // Not the maximum: wxProgressDialog then waits for a click on Close.
    progress.Update(nExamples - 1, _("Reading results..."));
  }
  p_flowSources.clear();
  p_flowHessian.clear();
  p_flowKeys.clear();
  p_batchImport = false;
  cerr << "Organizer: examples " << set->id << " imported in "
       << std::chrono::duration<double>(
              std::chrono::steady_clock::now() - t0).count()
       << " s, of which the GROMACS run " << gmxSeconds << " s" << endl;

  vector<string> thumbUrls;
  std::function<void(Resource *)> annotate = [&](Resource *projRes) {
    vector<Resource *> *calcs = projRes->getChildren(true);
    if (!calcs) return;
    for (Resource *calc : vector<Resource *>(*calcs)) {
      if (!calc) continue;
      if (calc->getDescriptor() &&
          (calc->getDescriptor()->getName() == "project" ||
           calc->getDescriptor()->getName() == "workflow")) {
        annotate(calc);   // a topic, or a workflow's steps
        continue;
      }
      if (dynamic_cast<ICalculation*>(calc) && added.count(calc->getName()))
        thumbUrls.push_back(calc->getURL().toString());
      // Calculation names repeat across sets (sn2_irc is ORCA in Organic
      // and G16 in Workflows): a "<folder>/<calc>" note wins over a bare one.
      const string qualified = projRes->getName() + "/" + calc->getName();
      bool haveQualified = false;
      for (const auto &note : kNotes)
        if (qualified == note.name) haveQualified = true;
      for (const auto &note : kNotes) {
        // a calculation that was already there keeps the user's annotation
        if ((haveQualified ? qualified == note.name
                           : calc->getName() == note.name) &&
            added.count(calc->getName())) {
          vector<MetaDataResult> ann(1);
          ann[0].name = VDoc::getEcceNamespace() + ":annotation";
          ann[0].value = note.text;
          calc->addProps(ann);
          //  A study's tasks are what the user opens; each carries the note.
          if (vector<Resource*> *tasks = calc->getChildren(true))
            for (Resource *task : *tasks)
              if (task) task->addProps(ann);
        }
      }
    }
  };
  if (Resource *projRes = EDSIFactory::getResource(project)) annotate(projRes);
  for (const auto &c : toSeal)
    if (!StoredCalcCopy::seal(c.first, c.second))
      cerr << "Organizer: no fingerprint for " << c.first.toString()
           << "; a later top-up keeps it" << endl;
  // The imported calculations have no thumbnail until the Builder saves
  // one; ask VizThumbnail, as the Dirdy editor does. It renders in its own
  // process, so the import does not wait for it.
  if (!thumbUrls.empty()) {
    VizThumbnail::thumbnail(ORGANIZER, thumbUrls);
    cerr << "Organizer: thumbnails requested for " << thumbUrls.size()
         << " example calculations" << endl;
  }
  if (WxResourceTreeItemData *projNode = findNode(project, false, false))
    p_treeCtrl->refresh(projNode);
  findNode(project, true, true);
  setContextPanel();
  // A step whose copy and parse both failed left nothing behind, and a
  // workflow then lost its links with it (#954): say which are missing.
  {
    string lost;
    Resource *projNow = EDSIFactory::getResource(project);
    for (const ExampleTopic &topic : set->topics) {
      Resource *folder = topic.name.empty()
          ? projNow : childOf(projNow, treeName(topic.name));
      for (const ExampleOut &ex : topic.outputs)
        if (!childOf(folder, ex.calc))
          lost += (lost.empty() ? "" : ", ") +
                  (topic.name.empty() ? "" : treeName(topic.name) + "/") +
                  ex.calc;
    }
    if (!lost.empty()) {
      cerr << "Organizer: examples not imported: " << lost << endl;
      p_batchError = (p_batchError.empty() ? "" : p_batchError + "; ") +
                     "missing after the import: " + lost;
    }
  }
  if (!p_batchError.empty()) {
    message = "An example could not be imported: " + p_batchError;
    p_batchError.clear();
    return "";
  }
  if (Resource *projNow = EDSIFactory::getResource(project))
    markExampleSet(projNow, kExampleSetVersion);
  if (topUp) {
    message = "Added " + std::to_string(nExamples) + " example calculations";
    if (!addedTopics.empty()) {
      message += " (topics: ";
      for (size_t i = 0; i < addedTopics.size(); i++)
        message += (i ? ", " : "") + addedTopics[i];
      message += ")";
    }
    message += " to " + name + "." + keptNote;
    return name;
  }
  message = "Reading the results of the example calculations in " +
            name + "...";
  return name;
}


// No Examples project, an empty one, or one whose first set was cut off.
static bool firstImportDue()
{
  EDSIServerCentral central;
  Resource *top = EDSIFactory::getResource(
      central.getDefaultUserHome().getChild(kExamplesTop));
  if (!top) return true;
  vector<Resource *> *below = top->getChildren(true);
  if (!below || below->empty()) return true;
  for (const ExampleSet &set : exampleSets())
    if (string(kFirstStartSet) == set.id) return exampleSetUnfinished(set);
  return false;
}


/**
 * A user's first start puts the examples into "Examples" without the menu.
 * The preference records that it was done, so a user who deletes the
 * project does not get it back at every start; an Examples project that
 * is already there is left as it is and only recorded.
 * ECCE_NO_EXAMPLE_IMPORT=1 switches this off (the test suites set it).
 */
void CalcMgr::importExamplesOnce()
{
  const char *off = getenv("ECCE_NO_EXAMPLE_IMPORT");
  if (off && *off && string(off) != "0") return;
  Preferences prefs("Organizer");
  string done;
  prefs.getString("Organizer.ExampleSet", done);
  EDSIServerCentral central;
  EcceURL home = central.getDefaultUserHome();
  if (done == kExampleSetVersion) {
    // A workflow session that lacks one of its shipped steps has lost its
    // links too and stays broken until the next version (#954): top it up.
    if (!EDSIFactory::getResource(home)) return;
    for (const ExampleSet &set : exampleSets()) {
      Resource *proj = EDSIFactory::getResource(
          home.getChild(kExamplesTop).getChild(set.project));
      // An import that was cut off is finished now; a set the user deleted
      // has no project and stays away.
      bool broken = exampleSetUnfinished(set);
      for (const ExampleTopic &t : set.topics) {
        if (!proj || !t.workflow || t.name.empty()) continue;
        Resource *flow = EDSIFactory::getResource(
            proj->getURL().getChild(treeName(t.name)));
        for (const ExampleOut &o : t.outputs)
          if (flow && !EDSIFactory::getResource(
                          flow->getURL().getChild(o.calc)))
            broken = true;
      }
      if (!broken) continue;
      cerr << "Organizer: example set incomplete, topping up "
           << set.id << endl;
      string message;
      bool created = false;
      startDisabler();
      if (openExampleSet(set.id, message, created).empty())
        setMessage(message, WxFeedback::WARNING);
      stopDisabler();
    }
    return;
  }
  if (!EDSIFactory::getResource(home)) return;   // not logged in: next start
  cerr << "Organizer: examples import started" << endl;
  startDisabler();
  string message;
  bool created = false;
  if (!done.empty()) {
    // After an upgrade: the sets the user had come back in the new layout.
    std::set<string> sets;
    for (const string &id : removeOldExamples()) sets.insert(id);
    // Sets already opened in the new layout get what this version added.
    for (const ExampleSet &set : exampleSets())
      if (EDSIFactory::getResource(
              home.getChild(kExamplesTop).getChild(set.project)))
        sets.insert(set.id);
    //  An upgrade that finds no example set (an earlier start removed the
    //  old ones and stopped) still gets the first-start set.
    if (sets.empty()) sets.insert(kFirstStartSet);
    // A failure stays on the message line: the closing note would
    // otherwise replace it at once.
    string failed, kept;
    bool again = false;
    for (const string &id : sets)
    {
      if (openExampleSet(id, message, created).empty()) {
        cerr << "Organizer: " << message << endl;
        failed += (failed.empty() ? "" : " ") + message;
        // A set marked unfinished is tried again by itself; only without
        // that mark must the whole upgrade be repeated.
        again = again || std::none_of(
            exampleSets().begin(), exampleSets().end(),
            [&](const ExampleSet &s) {
              return id == s.id && exampleSetUnfinished(s);
            });
      }
      if (!p_examplesKept.empty()) kept += " " + p_examplesKept;
    }
    if (!failed.empty())
      setMessage(failed, WxFeedback::WARNING);
    else
      setMessage("The example calculations are now in Examples, sorted by "
                 "topic." + kept, WxFeedback::INFO);
    if (again) {
      stopDisabler();
      return;
    }
  } else if (firstImportDue()) {
    string made = openExampleSet(kFirstStartSet, message, created);
    if (made.empty()) {
      stopDisabler();
      setMessage(message, WxFeedback::WARNING);
      return;
    }
    setMessage("The example calculations are in the project " + made +
               "; File > Open Example Calculations has more.",
               WxFeedback::INFO);
  }
  stopDisabler();
  prefs.setString("Organizer.ExampleSet", kExampleSetVersion);
  prefs.saveFile();
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_EXPORT
 */
void CalcMgr::OnExportClick( wxCommandEvent& event )
{
  getSelection();
  const vector<EcceURL> calcs = calculationsUnder(launchSelection());
  if (calcs.empty()) {
    if (p_exportTrace) { *p_exportTrace = "message: nothing selected"; return; }
    wxMessageBox(_("Select a folder or calculations first."),
                 _("Export for Supporting Information"),
                 wxOK | wxICON_INFORMATION, this);
    return;
  }
  if (p_exportTrace) {
    // test hook: the answers the dialogs would have given
    string why;
    *p_exportTrace = siExport(calcs, p_exportOut, p_exportTable, why, false)
        ? "dialog: ok " + std::to_string(calcs.size()) : "message: " + why;
    return;
  }
  wxFileDialog file(this, _("Export for Supporting Information"),
                    wxEmptyString, "supporting-information.xyz",
                    "XYZ files (*.xyz)|*.xyz",
                    wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (file.ShowModal() != wxID_OK) return;
  wxArrayString kinds;
  kinds.Add(_("No table"));
  kinds.Add(_("CSV table"));
  kinds.Add(_("LaTeX table"));
  wxSingleChoiceDialog pick(this, _("Also write a table beside the XYZ file?"),
                            _("Export for Supporting Information"), kinds);
  if (pick.ShowModal() != wxID_OK) return;
  const string table = pick.GetSelection() == 1 ? "csv"
                     : pick.GetSelection() == 2 ? "latex" : "";
  bool anyExcluded = false;
  for (const EcceURL& u : calcs) {
    PropertyTask *t = EDSIFactory::getPropertyTask(u);
    if (t && !t->getProp(VDoc::getEcceNamespace() + ":excluded").empty())
      anyExcluded = true;
  }
  const bool includeExcluded = anyExcluded &&
      wxMessageBox(_("Some calculations are marked as excluded. Include them?"),
                   _("Export for Supporting Information"),
                   wxYES_NO | wxICON_QUESTION, this) == wxYES;
  string why;
  const string out = (const char*)file.GetPath().mb_str(wxConvUTF8);
  if (siExport(calcs, out, table, why, includeExcluded))
    setMessage("Wrote " + out, WxFeedback::INFO);
  else
    wxMessageBox(wxString::FromUTF8(why.c_str()),
                 _("Export for Supporting Information"),
                 wxOK | wxICON_ERROR, this);
}


// TreeCtrl event handling functions

/*!
 * wxEVT_COMMAND_TREE_SEL_CHANGED event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlSelChanged( wxTreeEvent& event )
{
  if (p_testTreeEvents)
    p_testTreeEvents->push_back(
        event.GetItem() == p_treeCtrl->GetRootItem() ? "sel:root" : "sel");

  // If the parent of current selection is collapsed, the tree will auto select
  // root and then select the collapsed parent node. Skip the select root case.
  if (event.GetItem() == p_treeCtrl->GetRootItem()) {
    return;
  }

  {
    WxResourceTreeItemData *picked = dynamic_cast<WxResourceTreeItemData*>(
        p_treeCtrl->GetItemData(event.GetItem()));
    if (picked && !picked->getResource() && !picked->serverRef().empty()) {
      event.Skip();
      return;
    }
  }

  p_asyncOk = true;
  onSelectionChange(true);
  p_asyncOk = false;

#ifdef __WXMSW__
  // Rows of the old and new selection were seen left unpainted on
  // Windows after a click; repaint the tree once the click is done.
  CallAfter([this]() { p_treeCtrl->Refresh(); });
#endif

  //  cerr << "Leave SelChanged event\n";
  event.Skip();
}


/*!
 * wxEVT_COMMAND_TREE_SEL_CHANGING event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlSelChanging( wxTreeEvent& event )
{
  //  cerr << "\nEnter SelChanging event\n";

  //  cerr << "Leave SelChanging event\n";
  event.Skip();
}


/*!
 * wxEVT_COMMAND_TREE_BEGIN_DRAG event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlBeginDrag( wxTreeEvent& event )
{
  if (p_batch) { event.Veto(); return; }
  //  cerr << "\nEnter BeginDrag event\n";

  // Detect whether current selection can be moved and call veto if necessary
  WxResourceTreeItemData * itemData = dynamic_cast<WxResourceTreeItemData*>
    (p_treeCtrl->GetItemData(event.GetItem()));

  // @todo Put logic about movable here to allow or veto
  if (!itemData->getUrl().isSystemFolder()) {
    wxTextDataObject my_data(itemData->getUrl().toString());
    /*
    wxFileDataObject my_data;
    my_data.AddFile(itemData->getUrl().toString());
    wxArrayString filenames = my_data.GetFilenames();
    size_t nFiles = filenames.GetCount();
    wxString str;
    str.Printf( _T("%d files dropped"), (int)nFiles);
    cerr << str << endl;
    for ( size_t n = 0; n < nFiles; n++ ) {
      cerr << filenames[n] << endl;
    }
    */

    // The drag starts on the tree, so the tree is the drag source: while the
    // Organizer is a tab its own frame is never shown, and GTK asserts on an
    // unrealized drag widget (gtk_drag_begin), losing the drag.
    wxDropSource dragSource( my_data, p_treeCtrl );
    p_uiBusy++;
    (void)dragSource.DoDragDrop( wxDrag_DefaultMove );
    p_uiBusy--;
    event.Skip();
  }
  else
    event.Veto();

  //  cerr << "Leave BeginDrag event\n";
}


/*!
 * wxEVT_COMMAND_TREE_END_DRAG event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlEndDrag( wxTreeEvent& event )
{
  /*
    No need for this function anymore since the event is being handled
    generically
  startDisabler();  //  cerr << "\nEnter EndDrag event\n";

  ReleaseMouse();

  WxResourceTreeItemData * target = dynamic_cast<WxResourceTreeItemData*>
    (p_treeCtrl->GetItemData(event.GetItem()));

  // When dropped outside the tree.
  if (target == 0) {
    event.Veto();
    stopDisabler();
    return;
  }
  
  // Check for authentication to access the target.
  bool authSucceed = true;
  if (p_treeCtrl->GetChildrenCount(target->GetId(), false) == 0) {
    authSucceed = p_treeCtrl->loadChildren(target, false);
  }

  // Veto drop to unauthorized area.
  if (!authSucceed) {
    event.Veto();
    stopDisabler();
    return;
  }

  EcceURL targetUrl = target->getUrl();
  EcceURL sourceUrl = p_dragSource->getUrl();

  // Veto drop to itself, its parent or its descendants.
  if (targetUrl == sourceUrl || targetUrl == sourceUrl.getParent() ||
      targetUrl.isChildOf(sourceUrl)) {
    event.Veto();
    stopDisabler();
    return;
  }

  // @todo Check target type to see if it can contain source
  // @todo Need to make sure destination is a collection type
  string sourceName = sourceUrl.getFilePathTail();
  EcceURL newUrl = targetUrl.getChild(sourceName);
  
  if (refuseMoveOfActiveJob(p_dragSource->getResource(), "Move")) {
    stopDisabler();
    return;
  }
  if (p_dragSource->getResource()->move(newUrl)) {
    p_treeCtrl->refresh(p_treeCtrl->getParent(p_dragSource));
    p_treeCtrl->refresh(findNode(targetUrl, false, true));
    findNode(newUrl, true, true);
    event.Allow();
    notifyRename(sourceUrl.toString(), newUrl.toString(), "");
  }
  else {
    ewxMessageDialog dlg(this, p_dragSource->getResource()->messages(),
                         "Paste Failed!", wxOK|wxICON_EXCLAMATION, 
                         wxDefaultPosition);
    dlg.ShowModal();
    event.Veto();
  }

  stopDisabler();
  //  cerr << "Leave EndDrag event\n";
  */
}


/*!
 * wxEVT_COMMAND_TREE_BEGIN_RDRAG event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlBeginRDrag( wxTreeEvent& event )
{
  cerr << "\nEnter BeginRDrag event\n";
  // @todo Will this happen at all since right click will pop up menu.

  event.Allow();

  cerr << "Leave BeginRDrag event\n";
}


/*!
 * wxEVT_COMMAND_TREE_DELETE_ITEM event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlDeleteItem( wxTreeEvent& event )
{
  // setContextPanel() tells "same node, refresh" from "new node" by address;
  // a freed node's address can come back for the next node made.
  if (p_panelNode &&
      p_treeCtrl->GetItemData(event.GetItem()) ==
        static_cast<wxTreeItemData*>(p_panelNode)) {
    p_panelNode = 0;
    // The panel outlives its item until the selection moves on.
    if (p_contextPanel) p_contextPanel->nodeDeleted();
  }
  event.Skip();
}


/*!
 * wxEVT_COMMAND_TREE_ITEM_ACTIVATED event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlItemActivated( wxTreeEvent& event )
{
  auto *item = dynamic_cast<WxResourceTreeItemData*>(p_treeCtrl->GetItemData(event.GetItem()));
  Resource *resource = item ? item->getResource() : NULL;
  if (resource && resource->getResourceType() == ResourceDescriptor::RT_DOCUMENT)
    viewFile(item->getUrl());
  else event.Skip();
}


/*!
 * wxEVT_COMMAND_TREE_ITEM_COLLAPSED event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlItemCollapsed( wxTreeEvent& event )
{
  if (p_testTreeEvents) p_testTreeEvents->push_back("collapsed");
  //  cerr << "Leave Collapsed event\n";
  event.Skip();
}


/*!
 * wxEVT_COMMAND_TREE_ITEM_COLLAPSING event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlItemCollapsing( wxTreeEvent& event )
{
  startDisabler();

  if (event.GetItem() != p_treeCtrl->GetSelection()) {
    // When current selection is not the one colapsing,
    // refresh direct children. (Grandchildren will be lost)
    p_treeCtrl->refresh(dynamic_cast<WxResourceTreeItemData *>
                        (p_treeCtrl->GetItemData(event.GetItem())));
  }

  event.Skip();
  stopDisabler();
}


/*!
 * wxEVT_COMMAND_TREE_ITEM_EXPANDED event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlItemExpanded( wxTreeEvent& event )
{
  //  cerr << "\nEnter Expanded event\n";

  //  Bring the new children into view, then the item itself.  Not
  //  ScrollTo(): on MSW it makes the item the top row, so every expand
  //  scrolled the tree.
  wxTreeItemId id = event.GetItem();
  wxTreeItemId last = p_treeCtrl->GetLastChild(id);
  wxTreeItemId next = p_treeCtrl->GetNextSibling(id);
  if (last.IsOk()) p_treeCtrl->EnsureVisible(last);
  if (next.IsOk()) p_treeCtrl->EnsureVisible(next);
  p_treeCtrl->EnsureVisible(id);
  
  //  cerr << "Leave Expanded event\n";
  event.Skip();
}


/*!
 * Be careful not to append node twice!!!!!!!!!!!!
 * wxEVT_COMMAND_TREE_ITEM_EXPANDING event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlItemExpanding( wxTreeEvent& event )
{
  //  cerr << "\nEnter Expanding event\n";
  {
    // Loading children would wait on the login a listing is using (#1220):
    // the node being listed expands when its result arrives, any other
    // unloaded SSH folder when the listing is over.
    WxResourceTreeItemData *n = (WxResourceTreeItemData *)p_treeCtrl->GetItemData(event.GetItem());
    if (n && !p_applyingListing && n->getResource() &&
        n->getUrl().toString().compare(0, 7, "sftp://") == 0) {
      if (p_listing && n->getUrl().toString() == p_listing->url) {
        p_listing->expandWanted = true;
        event.Veto();
        return;
      }
      if (SftpEDSI::listingsInFlight() > 0 &&
          p_treeCtrl->GetChildrenCount(n->GetId(), false) == 0) {
        event.Veto();
        setMessage("Wait for the folder listing in progress, then expand again.", WxFeedback::INFO);
        return;
      }
    }
  }
  startDisabler();

  WxResourceTreeItemData * itemData = (WxResourceTreeItemData *)
    p_treeCtrl->GetItemData(event.GetItem());

  //  cerr << "Expanding node: " << itemData->getName() << endl;
  //  cerr << "Children in widget tree: " << p_treeCtrl->GetChildrenCount(event.GetItem(), false) << endl;
  //  cerr << "Children in data tree: " << itemData->getnumChildren() << endl;

  if (itemData && !itemData->getResource() && !itemData->serverRef().empty()) {
    // Expanding a tree must not open a login implicitly.
    event.Veto();
    setMessage("Choose Connect from the server menu to open this server.", WxFeedback::INFO);
    stopDisabler();
    return;
  }

  bool authSucceed = true;
  if (p_treeCtrl->GetChildrenCount(itemData->GetId(), false) == 0) {
    authSucceed = p_treeCtrl->loadChildren(itemData, false);
  }

  //  cerr << "Leaving Expanding event\n";
  if (authSucceed)
    event.Skip();
  else
    event.Veto();

  stopDisabler();
}


/*!
 * wxEVT_COMMAND_TREE_KEY_DOWN event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlKeyDown( wxTreeEvent& event )
{
  //  cerr << "\nEnter KeyDown event\n";
  startDisabler();

  int keycode = event.GetKeyEvent().GetKeyCode();

  //  cerr << (event.GetKeyEvent().ControlDown()?"Ctrl + ":"")
  //       << "Key Number: " << keycode << endl;

  // When ctrl is pressed down
  if (event.GetKeyEvent().ControlDown()) {
    switch (keycode) {
    case 'x':
    case 'X':
      copySelectionToClipboard(true);
      //      dumpClipboard();
      break;
    case 'c':
    case 'C':
      copySelectionToClipboard(false);
      //      dumpClipboard();
      break;
    case 'v':
    case 'V':
      if (!p_clipboard.empty()) {
        paste();
      }
      //      dumpClipboard();
      break;
    case 'q':
    case 'Q':
      Destroy();
      break;
    case WXK_TAB:
      break;
    default:
      // Control with something else will be treated using default handling
      event.Skip();
      break;
    }
  }
  else {
    // When ctrl is not pressed down
    wxTreeItemId itemId = p_treeCtrl->GetSelection();
    switch (keycode) {
    case WXK_SPACE:
    case WXK_RETURN:  // Key code for "Enter" key
      if (itemId.IsOk() && p_treeCtrl->ItemHasChildren(itemId)) {
        p_treeCtrl->Toggle(itemId);
      }
      break;
    case WXK_DELETE: // Key code for "Delete" key
    case WXK_BACK:   // Key code for "Backspace" key
      deleteSelection();
      break;
    case WXK_TAB:
      break;
    default:
      // Default key handling such as left right up down arrows and +- etc
      event.Skip();
      break;
    }
  }

  stopDisabler();
  //  cerr << "Leave KeyDown event\n";
}


/*!
 * wxEVT_COMMAND_TREE_ITEM_MENU event handler for ID_TREECTRL
 */
void CalcMgr::OnTreectrlItemMenu( wxTreeEvent& event )
{
  //  The menu is built for the selection (getContextMenu).  The generic
  //  tree (GTK) selects the item under a right click; the native wxMSW one
  //  does not, so the menu was the previously selected item's.
  wxTreeItemId item = event.GetItem();
  if (item.IsOk() && !p_treeCtrl->IsSelected(item))
    p_treeCtrl->SelectItem(item);
  event.Skip();
}


void CalcMgr::OnPanelSelection( wxCommandEvent& event )
{
  vector<EcceURL> urls = EcceURL::toVector(event.GetString().ToStdString());
  // A workflow's boxes and its table show one selection (#951).
  SessionProjectContextPanel *spc =
      dynamic_cast<SessionProjectContextPanel*>(p_contextPanel);
  WorkflowPanel *wp = spc ? spc->getWorkflowPanel() : 0;
  if (wp && event.GetEventObject() == wp) {
    spc->getTable()->selectResources(urls);
  } else if (urls.size() == 1 && p_contextPanel != 0) {
    p_contextPanel->selectResource(urls[0]);
  } else if (wp) {
    wp->setPicked(urls);
  }

  p_focusOnTree = false;

  onSelectionChange(false);
}


/**
 * Get the currently selected node or nodes
 *
 * return true if single selection
 *
 * @todo Right now there is no list view panel so it is getting one selection
 * from the treectrl. Once the list view panel is done, the selection could
 * be obtained from either of the two places and could be multiple nodes too.
 */
bool CalcMgr::getSelection()
{
  p_currentSelection.clear();

  if (p_contextPanel && !p_popupOnTree && !p_focusOnTree) {
    vector<EcceURL> panelSelections = p_contextPanel->getSelections();
    if (panelSelections.size() != 0) {
      p_currentSelection = panelSelections;
    }
  }
  
  if (p_currentSelection.empty()) {
    WxResourceTreeItemData * itemData = p_treeCtrl->getSelection();
    p_currentSelection.push_back(itemData->getUrl());
  }

  return p_currentSelection.size()==1;
}


/**
 * Copy current selection(s) to clipboard
 *
 * Iterate through selections and copy them into clipboard.
 * Enable the paste button and menu.
 */
void CalcMgr::copySelectionToClipboard(bool deleteAfterPaste)
{
  p_deleteAfterPaste = deleteAfterPaste;
  getSelection();
  p_clipboard = p_currentSelection;
  p_toolBar->EnableTool(wxID_PASTE, !p_clipboard.empty());
  ownMenuBar()->Enable(wxID_PASTE, !p_clipboard.empty());
}


/**
 * Delete current selection
 */
// Menu state can lag behind the selection (keyboard Delete, accelerators),
// so the handlers refuse system folders themselves.
//  The job's state as the store has it now: a job may have started since
//  this Organizer read it (during a long copy, from another session).
static ResourceDescriptor::RUNSTATE storedState(TaskJob *job)
{
  const string key = VDoc::getEcceNamespace() + ":state";
  std::unique_ptr<EDSI> e(EDSIFactory::getEDSI(job->getURL()));
  vector<MetaDataRequest> req(1);
  req[0].name = key;
  ResourceMetaDataResult r;
  if (e && e->getMetaData(req, r, false))
    for (const MetaDataResult &m : r.metaData)
      if (m.name == key && !m.value.empty())
        return ResourceUtils::stringToState(m.value);
  return job->getState();
}

//  The job store writes a running job's results back to the calculation's
//  address, so a calculation (or a folder holding one) is not renamed or
//  moved while its job is submitted, running or waiting for login (#700).
//  A tree deeper than can be walked counts as holding one (name ""): a
//  move or delete must not pass on what it did not look at.
static bool activeJobIn(Resource *r, string& name, int depth,
                        bool fresh = false)
{
  if (!r) return false;
  if (TaskJob *job = dynamic_cast<TaskJob*>(r)) {
    const ResourceDescriptor::RUNSTATE st = fresh ? storedState(job)
                                                  : job->getState();
    if (st == ResourceDescriptor::STATE_SUBMITTED ||
        st == ResourceDescriptor::STATE_RUNNING ||
        st == ResourceDescriptor::STATE_WAITING) {
      name = r->getName();
      return true;
    }
    return false;
  }
  if (depth > 200) {
    name.clear();
    return true;
  }
  vector<Resource*> *children = r->getChildren();
  if (!children) return false;
  for (size_t i = 0; i < children->size(); i++)
    if (activeJobIn((*children)[i], name, depth + 1, fresh)) return true;
  return false;
}


//  The #700 refusal as text ("" when the move is allowed); the dialog
//  and ecce-move/ecce-rename say the same thing.  fresh: each job's state
//  read from the store, for the last check before an original is removed.
string CalcMgr::activeJobRefusal(Resource *res, const string& what, bool fresh)
{
  string name;
  if (!activeJobIn(res, name, 0, fresh)) return "";
  if (name.empty())
    return what + " is not possible: the folders are nested too deeply to "
           "check for a submitted or running job.";
  return what + " is not possible while the job of \"" + name +
      "\" is submitted or running: its results are written back to where "
      "the calculation is now. Wait until the job has ended, or terminate it.";
}


bool CalcMgr::refuseMoveOfActiveJob(Resource *res, const string& what)
{
  const string msg = activeJobRefusal(res, what);
  if (msg.empty()) return false;
  ewxMessageDialog dlg(this, msg, what + " Not Allowed",
                       wxOK | wxICON_EXCLAMATION, wxDefaultPosition);
  dlg.ShowModal();
  return true;
}


//  Why a calculation cannot be made a step of a workflow ("" if it can).
string CalcMgr::workflowMoveRefusal(Resource *calc)
{
  if (!dynamic_cast<TaskJob*>(calc))
    return "Only a calculation can be made a step of a workflow.";
  Resource *folder = EDSIFactory::getResource(calc->getURL().getParent());
  if (Session *s = dynamic_cast<Session*>(folder)) {
    if (s->getApplicationType() == ResourceDescriptor::AT_WORKFLOW)
      return "This calculation is already in a workflow.";
    return "This calculation is part of a study and cannot be moved out of it.";
  }
  string name;
  if (activeJobIn(calc, name, 0))
    return "The job of this calculation is submitted or running: its results "
           "are written back to where the calculation is now. Wait until it "
           "has ended, or terminate it.";
  return "";
}


//  Moves calc into wf, or into a new workflow of that name beside it.  "" on
//  success, else why not.  The tree and the workflow view are left to the
//  caller.
string CalcMgr::moveIntoWorkflow(Resource *calc, Session *wf,
                                 const string& name, EcceURL *wfUrl)
{
  string why = workflowMoveRefusal(calc);
  if (!why.empty()) return why;
  const EcceURL oldUrl = calc->getURL();
  Resource *folder = EDSIFactory::getResource(oldUrl.getParent());
  if (!folder) return "The calculation's folder cannot be opened.";
  bool created = false;
  if (!wf) {
    ResourceType *wt = 0;
    for (ResourceType *rt :
         ResourceDescriptor::getResourceDescriptor().getResourceTypes())
      if (rt->getName() == "workflow") wt = rt;
    if (!wt) return "This installation has no workflow type.";
    if (!wt->isValidResourceName(name))
      return "A name may contain only letters, digits, '.', '_' and '-'.";
    wf = dynamic_cast<Session*>(folder->createChild(name, wt));
    if (!wf) return "The workflow cannot be created: " + folder->messages();
    created = true;
  } else if (wf->getURL().getParent() != oldUrl.getParent() ||
             wf->getApplicationType() != ResourceDescriptor::AT_WORKFLOW) {
    return "Only a workflow in the same folder can take the calculation.";
  }
  EcceURL target = wf->getURL().getChild(oldUrl.getFilePathTail());
  vector<Resource*> *kids = wf->getChildren(true);
  for (size_t i = 0; kids && i < kids->size(); i++)
    if ((*kids)[i]->getURL() == target)
      return "The workflow already has a calculation named \"" +
             oldUrl.getFilePathTail() + "\".";
  if (!calc->move(target)) {
    string msg = calc->messages();
    if (created) wf->remove();
    return "The calculation cannot be moved: " + msg;
  }
  Resource *moved = EDSIFactory::getResource(target);
  try {
    wf->addMember(moved);
    wf->saveLinkbase();
  } catch (InvalidException &ex) {
    return string("The calculation was moved but not added to the workflow: ")
           + ex.what();
  }
  if (WxResourceTreeItemData *n = findNode(oldUrl.getParent(), false, true))
    p_treeCtrl->refresh(n);
  notifyRename(oldUrl.toString(), target.toString(), "");
  if (created) notifyCreate(wf->getURL().toString());
  if (wfUrl) *wfUrl = wf->getURL();
  return "";
}


string CalcMgr::workflowForCommand(const string& verb, const EcceURL& calcUrl,
                                   const string& second)
{
  Resource *calc = EDSIFactory::getResource(calcUrl);
  if (!calc) return "error: no such calculation";
  Session *into = 0;
  if (verb == "move") {
    into = dynamic_cast<Session*>(EDSIFactory::getResource(EcceURL(second)));
    if (!into) return "error: no such workflow";
  }
  const string leaf = calcUrl.getFilePathTail();
  EcceURL wfUrl;
  string why = moveIntoWorkflow(calc, into,
                                second.empty() ? leaf + "_workflow" : second,
                                &wfUrl);
  if (!why.empty()) return "error: " + why;
  showInWorkflow(wfUrl, wfUrl.getChild(leaf));
  return "ok " + wfUrl.toString();
}


//  Opens the workflow and selects the moved calculation's box.
void CalcMgr::showInWorkflow(const EcceURL& wfUrl, const EcceURL& step)
{
  findNode(wfUrl, true, true);
  for (int i = 0; i < 5; i++) wxYield();
  // Selecting a node that is already the tree's selection sends no event, so
  // the panel shown may still be another node's: build the workflow's.
  WxResourceTreeItemData *node = findNode(wfUrl, false, false);
  if (node && node != p_panelNode && p_treeCtrl->getSelection() == node)
    setContextPanel();
  if (p_contextPanel) p_contextPanel->selectResource(step);
}


//  Make Workflow... / Move into Workflow > on the calculation the menu was
//  opened for: for a row of the table the tree's selection is its folder.
void CalcMgr::makeWorkflowFrom(const EcceURL& url, Session *into)
{
  WxResourceTreeItemData *node = findNode(url, false, true);
  Resource *calc = node ? node->getResource() : 0;
  if (!calc) return;
  string why = workflowMoveRefusal(calc);
  string name;
  if (why.empty() && !into) {
    ewxTextEntryDialog dlg(this,
        // Line breaks: the dialog sizes to its longest line (#905).
        "Name of the new workflow.\n\n"
        "The calculation is moved into it as its first step, with its\n"
        "inputs, results and job record. The workflow view then opens\n"
        "so the next steps can be added.",
        "Make Workflow", calc->getName() + "_workflow", wxOK | wxCANCEL);
    dlg.spacesToUnderscores();
    wxButton *help = new wxButton(&dlg, wxID_HELP, "Help");
    help->Bind(wxEVT_BUTTON, [](wxCommandEvent&) {
      WxHelpViewer::show("workflows.html");
    });
    dlg.GetSizer()->Add(help, 0, wxALL | wxALIGN_RIGHT, 5);
    dlg.GetSizer()->SetSizeHints(&dlg);
    if (dlg.ShowModal() != wxID_OK) return;
    name = dlg.GetValue();
  }
  EcceURL wfUrl;
  const EcceURL oldUrl = calc->getURL();
  if (why.empty()) why = moveIntoWorkflow(calc, into, name, &wfUrl);
  if (!why.empty()) {
    ewxMessageDialog err(this, why, "Make Workflow",
                         wxOK | wxICON_EXCLAMATION, wxDefaultPosition);
    err.ShowModal();
    return;
  }
  showInWorkflow(wfUrl, wfUrl.getChild(oldUrl.getFilePathTail()));
}


//  Why these calculations cannot be moved together into `into` (or a new
//  workflow of their folder); "" if they can.  One folder only: a workflow
//  lives in a folder and its steps are its children.
string CalcMgr::severalWorkflowRefusal(const vector<EcceURL>& calcs,
                                       Session *into, vector<Resource*> *found)
{
  if (calcs.empty()) return "No calculations are selected.";
  std::set<string> leaves;
  for (const EcceURL& u : calcs) {
    const string leaf = u.getFilePathTail();
    Resource *r = EDSIFactory::getResource(u);
    if (!r) return "There is no calculation \"" + leaf + "\".";
    if (u.getParent() != calcs[0].getParent())
      return "The calculations must all be in one folder.";
    if (!leaves.insert(leaf).second)
      return "\"" + leaf + "\" is given twice.";
    const string why = workflowMoveRefusal(r);
    if (!why.empty()) return leaf + ": " + why;
    if (found) found->push_back(r);
  }
  if (into) {
    if (into->getApplicationType() != ResourceDescriptor::AT_WORKFLOW ||
        into->getURL().getParent() != calcs[0].getParent())
      return "Only a workflow in the calculations' folder can take them.";
    vector<Resource*> *kids = into->getChildren(true);
    for (size_t i = 0; kids && i < kids->size(); i++)
      if (leaves.count((*kids)[i]->getURL().getFilePathTail()))
        return "The workflow already has a calculation named \"" +
               (*kids)[i]->getURL().getFilePathTail() + "\".";
  }
  return "";
}


//  Links into the calculations, from each other and, when moving into an
//  existing workflow, from its steps.
vector<WorkflowSteps::ProposedLink> CalcMgr::proposeWorkflowLinks(
    const vector<Resource*>& calcs, Session *into)
{
  vector<Resource*> sources = calcs;
  if (into)
    for (Resource *m : into->getMembers()) sources.push_back(m);
  return WorkflowSteps::proposeLinks(sources, calcs);
}


//  Moves the calculations (checked by severalWorkflowRefusal) and makes the
//  links, given by the URLs from before the move.
string CalcMgr::moveSeveralIntoWorkflow(const vector<EcceURL>& calcs,
                                        Session *into, const string& name,
                                        const vector<WorkflowLinkSpec>& links,
                                        EcceURL *wfUrl)
{
  vector<Resource*> found;
  string why = severalWorkflowRefusal(calcs, into, &found);
  if (!why.empty()) return why;
  EcceURL url;
  for (size_t i = 0; i < found.size(); i++) {
    why = moveIntoWorkflow(found[i], into, name, &url);
    if (!why.empty())
      return i == 0 ? why : found[i]->getName() + ": " + why + " (" +
                            std::to_string(i) + " of " +
                            std::to_string(found.size()) + " were moved)";
    if (!into) into = dynamic_cast<Session*>(EDSIFactory::getResource(url));
    if (!into) return "The new workflow cannot be opened.";
  }
  auto member = [&](const EcceURL& old) -> Resource* {
    EcceURL now = old;
    for (const EcceURL& c : calcs)
      if (c == old) now = url.getChild(old.getFilePathTail());
    for (Resource *m : into->getMembers())
      if (m->getURL() == now) return m;
    return 0;
  };
  string skipped;
  for (const WorkflowLinkSpec& l : links) {
    Resource *from = member(l.from), *to = member(l.to);
    try {
      if (!from || !to) throw InvalidException("not a step", WHERE);
      into->addLink(from, to, Session::INPUT_PROVIDER, l.name);
    } catch (InvalidException&) {
      skipped += " " + l.from.getFilePathTail() + ">" + l.to.getFilePathTail();
    }
  }
  try {
    into->saveLinkbase();
  } catch (InvalidException &ex) {
    return string("The calculations were moved but the links were not "
                  "saved: ") + ex.what();
  }
  if (WxResourceTreeItemData *node = findNode(url, true, false)) {
    p_treeCtrl->refresh(node);
    setContextPanel();
    if (p_contextPanel) p_contextPanel->selectResource(
        url.getChild(calcs[0].getFilePathTail()));
  }
  if (wfUrl) *wfUrl = url;
  return skipped.empty() ? "" : "The calculations were moved; links not "
                                "made (they would close a loop):" + skipped;
}


//  A new workflow is named after its first step: the first calculation no
//  proposed link leads into, whatever order the table shows.
static string newWorkflowName(const vector<Resource*>& calcs,
                              const vector<WorkflowSteps::ProposedLink>& links)
{
  for (Resource *c : calcs) {
    bool fed = false;
    for (const WorkflowSteps::ProposedLink& l : links) fed |= l.target == c;
    if (!fed) return c->getName() + "_workflow";
  }
  return calcs.empty() ? string("Workflow") : calcs[0]->getName() + "_workflow";
}


//  Make Workflow from Selected... / Move Selected into Workflow > on the
//  project table's selected rows.
void CalcMgr::makeWorkflowFromRows(Session *into)
{
  const vector<EcceURL> rows = launchSelection();
  vector<Resource*> calcs;
  string why = severalWorkflowRefusal(rows, into, &calcs);
  if (!why.empty()) {
    ewxMessageDialog err(this, why, "Make Workflow",
                         wxOK | wxICON_EXCLAMATION, wxDefaultPosition);
    err.ShowModal();
    return;
  }
  const vector<WorkflowSteps::ProposedLink> links =
      proposeWorkflowLinks(calcs, into);
  ResourceType *wt = 0;
  for (ResourceType *rt :
       ResourceDescriptor::getResourceDescriptor().getResourceTypes())
    if (rt->getName() == "workflow") wt = rt;
  WorkflowImportDialog dlg(this, calcs.size(), links, wt,
                           into ? "" : newWorkflowName(calcs, links),
                           into ? into->getName() : "");
  if (dlg.ShowModal() != wxID_OK) return;
  vector<WorkflowLinkSpec> chosen;
  const vector<bool> on = dlg.chosen();
  for (size_t i = 0; i < links.size(); i++)
    if (i < on.size() && on[i])
      chosen.push_back({links[i].source->getURL(), links[i].target->getURL(),
                        links[i].name});
  EcceURL wfUrl;
  why = moveSeveralIntoWorkflow(rows, into, dlg.name(), chosen, &wfUrl);
  if (!why.empty()) {
    ewxMessageDialog err(this, why, "Make Workflow",
                         wxOK | wxICON_EXCLAMATION, wxDefaultPosition);
    err.ShowModal();
  }
}


string CalcMgr::workflowCreateForCommand(const string& target,
                                         const vector<EcceURL>& calcs,
                                         const vector<string>& linkArgs,
                                         bool autoLinks)
{
  Session *into = 0;
  string name = target;
  if (target.find("://") != string::npos) {
    into = dynamic_cast<Session*>(EDSIFactory::getResource(EcceURL(target)));
    if (!into) return "error: no such workflow";
    name.clear();
  }
  vector<Resource*> found;
  string why = severalWorkflowRefusal(calcs, into, &found);
  if (!why.empty()) return "error: " + why;
  // A link names its ends by calculation (or, into a workflow, step) name.
  auto byName = [&](const string& n) -> Resource* {
    for (Resource *r : found)
      if (r->getURL().getFilePathTail() == n) return r;
    if (into)
      for (Resource *m : into->getMembers())
        if (m->getURL().getFilePathTail() == n) return m;
    return 0;
  };
  vector<WorkflowLinkSpec> links;
  std::set<Resource*> hasExplicit;
  for (const string& arg : linkArgs) {
    const size_t colon = arg.find(':'), eq = arg.find('=');
    const string a = arg.substr(0, colon);
    const string b = colon == string::npos ? "" :
        arg.substr(colon + 1, eq == string::npos ? string::npos : eq - colon - 1);
    const string role = eq == string::npos ? WorkflowSteps::kGeometryLink
                                           : arg.substr(eq + 1);
    Resource *from = byName(a), *to = byName(b);
    if (!from || !to || from == to)
      return "error: link " + arg + ": give A:B with two of the calculations";
    if (std::find(found.begin(), found.end(), to) == found.end())
      return "error: link " + arg + ": " + b + " is not one of the calculations moved";
    if (role != "geometry" && role != "reactant" && role != "product" &&
        role != "tsguess")
      return "error: link " + arg + ": role is geometry, reactant, product or tsguess";
    links.push_back({from->getURL(), to->getURL(), role});
    hasExplicit.insert(to);
  }
  string proposed;
  if (autoLinks)
    for (const WorkflowSteps::ProposedLink& l : proposeWorkflowLinks(found, into)) {
      if (hasExplicit.count(l.target)) continue;
      links.push_back({l.source->getURL(), l.target->getURL(), l.name});
    }
  for (const WorkflowLinkSpec& l : links)
    proposed += string(proposed.empty() ? "" : ",") + l.from.getFilePathTail() +
                ">" + l.to.getFilePathTail() + ":" + l.name;
  EcceURL wfUrl;
  why = moveSeveralIntoWorkflow(calcs, into, name, links, &wfUrl);
  if (!why.empty() && wfUrl.toString().empty()) return "error: " + why;
  return "ok " + wfUrl.toString() + " steps=" + std::to_string(calcs.size()) +
         " links=" + proposed + (why.empty() ? "" : " note: " + why);
}


bool CalcMgr::selectionHasSystemFolder()
{
  if (!getSelection()) return false;
  for (size_t i = 0; i < p_currentSelection.size(); i++)
    if (p_currentSelection[i].isSystemFolder()) return true;
  return false;
}


void CalcMgr::deleteSelection()
{
  if (selectionHasSystemFolder()) return;
  getSelection();
  deleteUrls(p_currentSelection);
}


void CalcMgr::deleteUrls(const vector<EcceURL>& selection)
{
  vector<EcceURL>::const_iterator itor = selection.begin();
  bool yesToAll = false;
  const bool testing = p_testDeleteAnswer != 0;
  for (; itor != selection.end(); itor++) {

    Resource *currentRes = EDSIFactory::getResource(*itor);
    if (currentRes == 0)
      continue;

    bool allowedForDelete;
    string msg, name;
    currentRes->getDeleteMessage(allowedForDelete, msg);

    // special STTR reaction rate study logic to prevent the deletion
    // of the reactant/product/transition-state calculations for gas phase
    // and not to delete a non-leaf calculation for condensed phase
    // no need to check this if deletes are already prevented.
    // getResource() can legitimately return null here too -- guard
    // rather than crash the whole delete loop over inapplicable
    // reaction-study logic for one item.
    if (allowedForDelete) {
      Resource *parent = EDSIFactory::getResource(
                                         currentRes->getURL().getParent());
      if (parent != 0 && parent->getApplicationType() ==
                  ResourceDescriptor::AT_REACTION_STUDY) {
        name = currentRes->getName();
        if (name=="Transition-State" ||
            name=="Reactant1" || name=="Reactant2" ||
            name=="Product1" || name=="Product2") {
          allowedForDelete = false;
          msg = "Cannot delete reaction study calculation \"" + name + "\".";
        }
      } else if (parent != 0 && parent->getApplicationType() ==
                 ResourceDescriptor::AT_CONDENSED_REACTION_STUDY) {
        Session *session = dynamic_cast<Session*>(parent);
        vector<Resource *> targets =
          session->getTargets(currentRes, Session::INPUT_PROVIDER);
        if (targets.size() > 0) {
          name = currentRes->getName();
          allowedForDelete = false;
          msg = "Cannot delete condensed phase reaction study calculation \"" +
                name + "\" because it has dependent tasks.";
        }
      }
    }

    int okToDelete = wxID_NO;
    if (allowedForDelete) {
      if ((testing || ownMenuBar()->IsChecked(wxID_CONFIRM_DELETE)) &&
          !yesToAll && msg != "") {
        if (testing) {
          okToDelete = p_testDeleteAnswer;
        } else {
          ewxMessageDialog dlg(this, msg, "Delete?",
                               wxNO_DEFAULT|wxYES_NO|wxICON_QUESTION,
                               wxDefaultPosition,
                               (selection.size()>1?ECCE_YES_NO_TO_ALL:0));
          okToDelete = dlg.ShowModal();
        }
        if (okToDelete == wxID_YES_TO_ALL)
          yesToAll = true;
        else if (okToDelete == wxID_NO_TO_ALL)
          break;
      }
      else
        okToDelete = wxID_YES;
    }
    else if (testing) {
      dropFailed(msg, "Delete Not Allowed!");
    }
    else {
      ewxMessageDialog dlg(this, msg, "Delete Not Allowed!",
                           wxOK|wxICON_EXCLAMATION, wxDefaultPosition);
      dlg.ShowModal();
    }

    // Yes to All answers the question, never a refusal.
    if (!allowedForDelete || (!yesToAll && okToDelete != wxID_YES))
      continue;

    string contentType = currentRes->getDescriptor()->getContentType();
    string why;
    if (!p_treeCtrl->removeFromTree(*itor, true, &why)) {
      const string failed = "\"" + itor->getFilePathTail() +
                            "\" could not be deleted.\n\n" + why;
      if (testing) {
        dropFailed(failed, "Delete Failed!");
        continue;
      }
      ewxMessageDialog dlg(this, failed, "Delete Failed!",
                           wxOK|wxICON_EXCLAMATION, wxDefaultPosition);
      dlg.ShowModal();
      continue;
    }
    notifyRemove(itor->toString(), contentType);
  }
  
  WxResourceTreeItemData * itemData = p_treeCtrl->getSelection();
  
  if (itemData->getResource()->getDescriptor()->getIsSessionBased()) {
    p_treeCtrl->refresh(itemData);
  }
  
  setContextPanel();
  
  onSelectionChange(false);
}


//  Why the selection cannot go into dest ("" when it can).  The same rules
//  as paste() and a drop, as text, so the folder dialog can grey OK.
string CalcMgr::moveToRefusal(const vector<EcceURL>& sources,
                              const EcceURL& dest)
{
  string why = crossTreeRefusal(sources, dest);
  if (!why.empty()) return why;
  for (size_t i = 0; i < sources.size(); i++)
    if (dest == sources[i] || dest.isChildOf(sources[i]))
      return "Cannot paste parent folder into a child folder";
  WxResourceTreeItemData *node = findNode(dest, false, true);
  Resource *res = node ? node->getResource() : 0;
  if (!res || !res->getDescriptor()->getIsExpandable())
    return "Must paste into a container type object";
  if (dest.isSystemFolder() && !dest.getParent().isEcceUsers() &&
      !dest.isLocalDataHome())
    return "Items cannot be put into a system folder.";
  if (Session *s = dynamic_cast<Session*>(res)) {
    if (s->getApplicationType() == ResourceDescriptor::AT_WORKFLOW) {
      for (size_t i = 0; i < sources.size(); i++) {
        Resource *src = EDSIFactory::getResource(sources[i]);
        if (dynamic_cast<TaskJob*>(src))
          return "A calculation joins a workflow through Make Workflow or "
                 "Move into Workflow in its menu.";
      }
    }
  }
  return "";
}


//  Move to... / Copy to...: Cut or Copy of the selection, then Paste with
//  dest as the target, so the outcome is that of the clipboard route.  The
//  user's own clipboard is put back afterwards.  Returns why not, or "".
string CalcMgr::transferTo(bool cut, const EcceURL& dest)
{
  getSelection();
  const vector<EcceURL> sources = p_currentSelection;
  string why = moveToRefusal(sources, dest);
  if (why.empty() && cut) {
    for (size_t i = 0; i < sources.size(); i++)
      if (sources[i].getParent() == dest) why = "It is already in this folder.";
  }
  // Move to ends in a copy and a delete of the original (#700).
  for (size_t i = 0; why.empty() && cut && i < sources.size(); i++)
    why = activeJobRefusal(EDSIFactory::getResource(sources[i]), "Move");
  if (!why.empty()) return why;

  const vector<EcceURL> keep = p_clipboard;
  const bool keepCut = p_deleteAfterPaste;
  copySelectionToClipboard(cut);
  if (!findNode(dest, true, true)) {
    p_clipboard = keep;
    p_deleteAfterPaste = keepCut;
    return "The folder cannot be opened.";
  }
  paste();
  if (!keep.empty()) {
    p_clipboard = keep;
    p_deleteAfterPaste = keepCut;
    p_toolBar->EnableTool(wxID_PASTE, true);
    ownMenuBar()->Enable(wxID_PASTE, true);
  }
  return "";
}


void CalcMgr::chooseAndTransfer(bool cut)
{
  if (refuseDuringBatch(cut ? "Move" : "Copy")) return;
  if (cut && selectionHasSystemFolder()) return;
  getSelection();
  const vector<EcceURL> sources = p_currentSelection;
  if (sources.empty()) return;
  const string name = sources.size() == 1 ? sources[0].getFilePathTail()
                                          : "the selection";
  FolderChooserDialog dlg(this, cut ? _("Move to") : _("Copy to"),
      wxString::FromUTF8(((cut ? "Move " : "Copy ") + name +
                          " to this folder:").c_str()),
      p_treeCtrl, sources[0].getParent(),
      [this, sources, cut](const EcceURL& dest) {
        string why = moveToRefusal(sources, dest);
        if (why.empty() && cut)
          for (size_t i = 0; i < sources.size(); i++)
            if (sources[i].getParent() == dest) why = "It is already in this folder.";
        return why;
      });
  if (dlg.ShowModal() != wxID_OK) return;
  startDisabler();
  const string why = transferTo(cut, dlg.selectedUrl());
  stopDisabler();
  if (!why.empty()) tellRefusal(why);
}


/**
 * Paste nodes from clipboard to the current selected node
 */
void CalcMgr::paste()
{
  //  cerr << "\nEnter paste event\n";
  // Assert clipboard is not empty here.
  // Need to think about ret and msg
  string msg = "";
  vector<EcceURL> copiedFiles;
  vector<EcceURL> copies;        // where each of copiedFiles went
  
  WxResourceTreeItemData * destination = p_treeCtrl->getSelection();
  EcceURL destinationUrl = destination->getUrl();
  
  string crossRefusal = crossTreeRefusal(p_clipboard, destinationUrl);
  if (!crossRefusal.empty()) {
    tellRefusal(crossRefusal);
  }
  // First check if destination is a sub folder of the folder being copied
  else if (destinationUrl == p_clipboard[0] ||
      destinationUrl.isChildOf(p_clipboard[0])) {
    ewxMessageDialog dlg(this, "Cannot paste parent folder into a child "
                         "folder", "Paste Failed!", 
                         wxOK|wxICON_EXCLAMATION, wxDefaultPosition);
    dlg.ShowModal();
  }
  else if (!p_treeCtrl->setExpandable(destination)) {
    ewxMessageDialog dlg(this, "Must paste into a container type object",
                         "Paste Failed!", 
                         wxOK|wxICON_EXCLAMATION, wxDefaultPosition);
    dlg.ShowModal();
  }
  // The logic to decide whether the copy/paste is on the same server is
  // moved to Resource::copy()
  else {
    vector<EcceURL>::iterator itor = p_clipboard.begin();
    for (; itor != p_clipboard.end(); itor++) {
      WxResourceTreeItemData * source = findNode(*itor, false, true);
      // Make sure the source still exists
      if (source) {
        string name = itor->getFilePathTail();
        EcceURL newUrl = destinationUrl.getChild(name);

        // If cut and paste into the same location, do nothing.
        if (p_deleteAfterPaste && newUrl == (*itor))
          continue;

        // A step needs its links and place in the workflow, which Paste
        // cannot give it (#935); the data layer allows the move, because
        // Make Workflow uses it.
        if (dynamic_cast<Session*>(destination->getResource()) &&
            source->getResource() &&
            source->getResource()->getContentType() ==
                ResourceDescriptor::CT_CALCULATION) {
          msg += "Unable to copy\nA calculation cannot be pasted into a "
                 "workflow; add a step with New step instead.";
          break;
        }

        if (isCrossTree(*itor, destinationUrl)) {
          EcceURL made;
          const string why = copyAcrossTrees(*itor, destinationUrl,
                                             p_deleteAfterPaste, true, made);
          if (!why.empty()) {
            msg += why;
            break;
          }
          continue;     // a move has already removed its source
        }
        // A cut is a copy and then a delete of the original, under a job
        // that writes its results back to it (#700).
        if (p_deleteAfterPaste) {
          const string busy = activeJobRefusal(source->getResource(), "Move");
          if (!busy.empty()) {
            msg += (msg.empty() ? "" : "\n") + busy;
            continue;
          }
        }
        if (p_deleteAfterPaste) {
          const string bad = checkedMoveCopy(source->getResource(), newUrl);
          if (!bad.empty()) {
            msg += (msg.empty() ? "" : "\n") + bad;
            continue;
          }
          copiedFiles.push_back(*itor);
          copies.push_back(newUrl);
        }
        else if (!(source->getResource()->copy(newUrl))) {
          msg += source->getResource()->messages();
          break;
        }
        else {
          notifyCreate(newUrl.toString());
        }
      }
      else {
        // For now, quitly skip if not exist,
        // should show some error prompt and ask for continue or not.
        if (itor+1 != p_clipboard.end()) {
          ewxMessageDialog dlg(this, "Source file " + itor->toString() +
                               " for paste does not exist!\n"
                               "Do you want to continue pasting the other "
                               "files in the clipboard?",
                               "Source file does not exist!",
                               wxOK | wxCANCEL | wxICON_QUESTION,
                               wxDefaultPosition);
          if (dlg.ShowModal() != wxID_OK)
            break;
        }
        else {
          ewxMessageDialog dlg(this, "Source file " + itor->toString() +
                               " for paste does not exist!\n",
                               "Paste Failed!", wxOK|wxICON_EXCLAMATION,
                               wxDefaultPosition);
          dlg.ShowModal();
        }
      }
    }
    
    p_treeCtrl->refresh(destination);
    setContextPanel();

    if (p_deleteAfterPaste) {
      p_deleteAfterPaste = false;

      // delete the originals that were copied, each after a last look at
      // its jobs (the other copies took time too).
      bool dropped = false;
      for (size_t i = 0; i < copiedFiles.size(); i++) {
        const EcceURL &orig = copiedFiles[i];
        Resource *res = EDSIFactory::getResource(orig);
        const string busy = res ? activeJobRefusal(res, "Move", true) : "";
        if (!busy.empty()) {
          TreeCopy::removeTree(copies[i]);
          dropped = true;
          msg += (msg.empty() ? "" : "\n") + busy;
          continue;
        }
        string why;
        if (res == 0 || p_treeCtrl->removeFromTree(orig, true, &why)) {
          notifyRename(orig.toString(), copies[i].toString(), "");
        } else {
          notifyCreate(copies[i].toString());
          msg += (msg.empty() ? "" : "\n") + string("Copied to ") +
                 copies[i].toString() + ", but the original could not be "
                 "removed: " + why;
        }
      }
      if (dropped) p_treeCtrl->refresh(destination);
      p_clipboard.clear();
      p_toolBar->EnableTool(wxID_PASTE, false);
      ownMenuBar()->Enable(wxID_PASTE, false);
      findNode(destinationUrl, true, true);
    }
  }

  onSelectionChange(false);

  if (msg != "") {
    if (getenv("ECCE_TEST_ORGANIZER")) {
      p_pasteMessage = msg;
      return;
    }
    ewxMessageDialog dlg(this, msg,
                         "Paste Failed!", wxOK|wxICON_EXCLAMATION, 
                         wxDefaultPosition);
    dlg.ShowModal();
  }
  //  cerr << "Leave paste event\n";
}


/**
 * Retrieves the ResourceType and RUNSTATE from the given tree item.
 */
bool CalcMgr::getTypeAndState(WxResourceTreeItemData * itemData,
                              ResourceType *& resType,
                              ResourceDescriptor::RUNSTATE & state)
{
  // try to play nicely, if the caller provided a bad pointer, get current
  // selection for them
  if (itemData == 0) {
    itemData = p_treeCtrl->getSelection();
  }

  if (itemData != 0) {
    Resource * res = itemData->getResource();
    // getResource() can legitimately return null (e.g. the resource
    // failed to load because the data server wasn't reachable/ready
    // yet) -- confirmed via a real core dump hit on every cold start,
    // in TreeEvtHandler::OnSetFocus() -> onSelectionChange() ->
    // getFileMenu() -> here, same bug shape as the WxResourceTreeCtrl
    // fix alongside this one.
    if (res == 0) {
      return false;
    }
    resType = res->getDescriptor();
    if (resType == 0) {
      return false;
    }

    if (resType->getStateBased()) {
      TaskJob *job = dynamic_cast<TaskJob*>(res);
      if (job) {
        state = job->getState();
      } else {
        return false;
      }
    }
    else {
      // We don't return false in this case so that this function can be used
      // generically with Projects, MDStudies, etc, which are stateless
      //return false;
    }
  } else {
    return false;
  }

  return true;
}


/**
 * Generate the right click menu based on the given tree item.
 * If a tree item is given, then it is used to determine the content of the
 * menu.  Otherwise, the content is based on the current tree selection.
 * The content of the given menu is cleared first.
 *
 * @param menu      the menu on which to append these generic items to, which 
 *                  allows the caller to customize their context menu
 * @param itemData  helps determing content of the menu
 */
namespace {

string demangled(const char *name)
{
#if defined(__GNUC__) || defined(__clang__)
  int status = 0;
  char *d = abi::__cxa_demangle(name, 0, 0, &status);
  if (d) { string r(d); free(d); return r; }
#endif
  return name ? name : "unknown";
}

}


string CalcMgr::guarded(const std::function<void()>& f)
{
  try {
    f();
    return "";
  }
  catch (const std::exception &e) {
    return demangled(typeid(e).name()) + ": " + e.what();
  }
  catch (...) {
#if defined(__GNUC__) || defined(__clang__)
    std::type_info *t = abi::__cxa_current_exception_type();
    return "exception " + (t ? demangled(t->name()) : string("of unknown type"));
#else
    return "exception of unknown type";
#endif
  }
}


//  Where Reconnect is shown follows the resource type's reconnectJob task
//  (ResourceDescriptor.xml); whether it is enabled is reconnectProblem().
static bool offersReconnect(ResourceType *resType,
                            ResourceDescriptor::RUNSTATE state)
{
  if (!resType) return false;
  vector<ResourceRmTask *> tasks = resType->getRmTasks(state);
  for (size_t i = 0; i < tasks.size(); i++)
    if (tasks[i]->getName() == RECONNECTJOB) return true;
  return false;
}


//  The one rule for every Reconnect item and hook (ReconnectRules): empty
//  when the calculation can be reconnected, else why not.
static string reconnectProblem(Resource *res)
{
  TaskJob *job = dynamic_cast<TaskJob*>(res);
  return job ? JobCatchUp::plan(job).problem : string("not a calculation");
}


bool CalcMgr::anyReconnectable(const vector<EcceURL>& urls)
{
  for (size_t i = 0; i < urls.size(); i++) {
    WxResourceTreeItemData *n = findNode(urls[i], false, true);
    if (n && reconnectProblem(n->getResource()).empty()) return true;
  }
  return false;
}


//  Separators are appended wherever a group ends; this drops the ones that
//  would stand first, last or twice in a row, so a group left empty by the
//  selection takes its separators with it.  `from` is the first item the
//  caller's builder added.
static void tidySeparators(wxMenu& menu, size_t from)
{
  vector<wxMenuItem*> drop;
  bool previousSeparator = from == 0 ||
      menu.FindItemByPosition(from - 1)->IsSeparator();
  wxMenuItem *last = 0;
  for (size_t i = from; i < menu.GetMenuItemCount(); i++) {
    wxMenuItem *it = menu.FindItemByPosition(i);
    if (it->IsSeparator()) {
      if (previousSeparator) drop.push_back(it);
      else last = it;
      previousSeparator = true;
    } else {
      previousSeparator = false;
      last = 0;
      if (it->GetSubMenu()) tidySeparators(*it->GetSubMenu(), 0);
    }
  }
  if (last) drop.push_back(last);
  for (wxMenuItem *it : drop) menu.Destroy(it);
}


void CalcMgr::getContextMenu(wxMenu & menu)
{
  ResourceType * resType = 0;
  ResourceDescriptor::RUNSTATE state = ResourceDescriptor::STATE_ILLEGAL;

  WxResourceTreeItemData * itemData = p_treeCtrl->getSelection();
  // error checking when gathering tree node and resource type
  if (!getTypeAndState(itemData, resType, state)) {
    return;
  }
  const size_t firstItem = menu.GetMenuItemCount();

  // One calculation chosen in the table has the menu it has in the tree; the
  // tree's own selection is then its folder.
  if (getSelection() && p_currentSelection[0] != itemData->getUrl()) {
    WxResourceTreeItemData *row = findNode(p_currentSelection[0], false, true);
    ResourceType *rowType = 0;
    ResourceDescriptor::RUNSTATE rowState = ResourceDescriptor::STATE_ILLEGAL;
    // A standalone GROMACS run is a calculation here too, as in the tree.
    if (row && row->getResource() &&
        (row->getResource()->getContentType() ==
             ResourceDescriptor::CT_CALCULATION ||
         GromacsCalc::isRun(row->getResource())) &&
        getTypeAndState(row, rowType, rowState)) {
      itemData = row;
      resType = rowType;
      state = rowState;
    }
  }

  // Only a calculation can be duplicated (#47).
  bool isCalculationNode = itemData && itemData->getResource() &&
      (itemData->getResource()->getContentType() ==
           ResourceDescriptor::CT_CALCULATION ||
       GromacsCalc::isRun(itemData->getResource()));

  //  What the popup is about, decided once: several calculations (table
  //  rows, as Launch Selected would take them), one calculation, a study
  //  task, a file, a mixed selection, or a container.  The tree and the
  //  table build the same menu for the same selection.
  //  A click on the tree is about the tree item, even with rows still
  //  selected in the table.
  vector<EcceURL> tableRows;
  if (p_popupOnTree) {
    getSelection();
    tableRows = p_currentSelection;
  } else {
    tableRows = launchSelection();
  }
  bool rowsAreCalcs = !tableRows.empty();
  for (size_t i = 0; rowsAreCalcs && i < tableRows.size(); i++) {
    WxResourceTreeItemData *n = findNode(tableRows[i], false, true);
    rowsAreCalcs = n && dynamic_cast<TaskJob*>(n->getResource());
  }
  const bool several = rowsAreCalcs && tableRows.size() >= 2;
  const bool one = getSelection();
  WxResourceTreeItemData *picked = one && !isCalculationNode
      ? findNode(p_currentSelection[0], false, true) : itemData;
  Resource *pickedRes = picked ? picked->getResource() : 0;
  const bool isFile = !several && one && pickedRes &&
      pickedRes->getResourceType() == ResourceDescriptor::RT_DOCUMENT;
  const bool isRunTask = !several && !isCalculationNode && !isFile &&
      rowsAreCalcs;
  const bool isMixed = !one && !several;
  const bool isFolder = !several && !isCalculationNode && !isFile &&
      !isRunTask && !isMixed;
  const bool onSystemFolder = one && p_currentSelection[0].isSystemFolder();

  //  A file the importer recognises as a code's output (#1092).
  bool importable = !p_currentSelection.empty();
  for (size_t i = 0; importable && i < p_currentSelection.size(); i++) {
    string why;
    importable = isRunFolder(p_currentSelection[i]) ||
                 !importableCode(p_currentSelection[i], why).empty();
  }
  auto addImport = [&]() {
    if (!importable) return;
    int id = wxWindow::NewControlId();
    menu.Append(id, _("Import as Calculation..."),
                _("A calculation in a project from this output file"));
    menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) {
      CallAfter([this]() { onImportAsCalc(); });
    }, id);
  };

  //  Cut, Copy and Paste with Move to... and Copy to..., one level down.
  //  A folder has Paste on its own line, where it is dropped into.
  auto addMoveOrCopy = [&](bool pasteInside) {
    wxMenu *sub = new wxMenu();
    wxMenuItem *cut = sub->Append(wxID_CUT, wxT("C&ut"));
    cut->Enable(!onSystemFolder);
    sub->Append(wxID_COPY, wxT("&Copy"));
    if (pasteInside)
      sub->Append(wxID_PASTE, wxT("&Paste"))->Enable(!p_clipboard.empty());
    sub->AppendSeparator();
    int moveId = wxWindow::NewControlId();
    int copyId = wxWindow::NewControlId();
    sub->Append(moveId, _("Move to..."),
                _("Move the selection into a folder you choose"));
    sub->Append(copyId, _("Copy to..."),
                _("Copy the selection into a folder you choose"));
    menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) {
      CallAfter([this]() { chooseAndTransfer(true); });
    }, moveId);
    menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) {
      CallAfter([this]() { chooseAndTransfer(false); });
    }, copyId);
    menu.AppendSubMenu(sub, _("Move or Copy"));
  };
  auto addRename = [&]() {
    menu.Append(wxID_RENAME, wxT("&Rename"))->Enable(!onSystemFolder);
  };
  auto addDelete = [&]() {
    menu.Append(wxID_DELETE, wxT("&Delete"))->Enable(!onSystemFolder);
  };
  //  The host calculation of a site screen (#728) is in this folder.
  auto addSiteResults = [&]() {
    // A folder row of the table is the folder, not the tree's selection.
    WxResourceTreeItemData *base = isFolder && picked ? picked : itemData;
    if (!base || !base->getResource()) return;
    const EcceURL here = base->getResource()->getURL();
    const EcceURL folder = isCalculationNode ? here.getParent() : here;
    // Off this machine a lookup is a round trip on the GUI thread, so an
    // SSH or server folder answers from what the tree has listed (#1273).
    const EcceURL host = folder.getChild("host");
    if (here.getProtocol() == "file" ? EDSIFactory::getResource(host) != 0
                                     : findNode(host, false, false) != 0) {
      int id = wxWindow::NewControlId();
      menu.Append(id, _("Site Screening Results"), _("E - E(host) of the finished site "
                  "calculations of this folder, as an ensemble to show in the Builder"));
      menu.Bind(wxEVT_MENU, [this, here](wxCommandEvent&) {
        CallAfter([this, here]() { siteResults(here, true, 0); });
      }, id);
    }
  };
  //  Run Control for one calculation or study task.
  auto runControl = [&](Resource *res, bool task) {
    wxMenu *runMenu = new wxMenu();
    runMenu->Append(wxID_LAUNCH_SELECTED, _("Launch..."));
    string noReconnect = reconnectProblem(res);
    runMenu->Append(wxID_RECONNECT_SELECTED, _("Reconnect..."),
                    wxString(noReconnect))->Enable(noReconnect.empty());
    //  Terminate and the run-directory shell are the state-based Run
    //  Management tasks; a calculation lists them always and the state
    //  enables them.
    vector<ResourceRmTask *> rmVec = resType->getRmTasks(state);
    int terminateId = wxID_ANY, shellId = wxID_ANY, resetId = wxID_ANY;
    string terminateLabel = "Terminate Calculation...";
    for (size_t i = 0; i < rmVec.size(); i++) {
      if (rmVec[i]->getName() == "terminateCalc") {
        terminateId = rmVec[i]->getId();
        terminateLabel = rmVec[i]->getMenuItem();
      }
      if (rmVec[i]->getName() == "shellInRunDir") {
        shellId = rmVec[i]->getId();
      }
      if (rmVec[i]->getName() == RESETFORRERUN) resetId = rmVec[i]->getId();
    }
    if (task) {
      runMenu->Append(terminateId == wxID_ANY ? wxID_TERMINATE_SELECTED
                                              : terminateId,
                      wxString::FromUTF8(terminateLabel.c_str()))
          ->Enable(terminateId != wxID_ANY);
    } else {
      runMenu->Append(terminateId, _("Terminate"))
          ->Enable(terminateId != wxID_ANY);
    }
    runMenu->AppendSeparator();
    if (!task)
      runMenu->Append(resetId, _("Reset for Rerun"), _("Return this ended "
                  "calculation to Ready and remove the outputs of its run"))
          ->Enable(resetId != wxID_ANY);
    runMenu->Append(wxID_REPARSE_OUTPUTS, _("Re-Parse Outputs"), _("Run the "
                "parsers again over the outputs stored with the calculation"))
        ->Enable(task || state >= ResourceDescriptor::STATE_COMPLETED);
    runMenu->AppendSeparator();
    if (!task || shellId != wxID_ANY)
      runMenu->Append(shellId, task ? _("Shell in Calculation Run Directory...")
                                    : _("Shell in Run Directory"))
          ->Enable(shellId != wxID_ANY);
    menu.AppendSubMenu(runMenu, _("Run Control"));
  };

  if (isCalculationNode && !several) {
    menu.Append(wxID_DUPLICATE, _("Duplicate"),
                _("A copy of this calculation, ready to run; asks which "
                  "structure when the calculation changed it"));
    menu.Append(wxID_DUPLICATE2, _("Duplicate with Final Geometry"),
                _("A copy with the geometry this calculation ended on"));
    //  Scientific follow-ups of a finished calculation.
    wxMenu *from = new wxMenu();
    string why;
    bool can = OrbitalGuess::available(
        dynamic_cast<TaskJob*>(itemData->getResource()), why);
    wxMenuItem *item = menu.Append(wxID_DUPLICATE3,
        _("Duplicate with Final Orbitals"),
        can ? _("A copy with the last geometry that starts from this "
                "calculation's final orbitals") : wxString(why));
    item->Enable(can);
    {
      //  Offered for any periodic calculation, so it can say what is
      //  missing when the code is not MLP.
      const EcceURL turl = itemData->getResource()->getURL();
      if (SiteScreen::isPeriodic(turl)) {
        int sid = wxWindow::NewControlId();
        from->Append(sid, _("Screen Adsorption Sites (MACE)..."),
                     _("Interstitial sites or vacancy pairs of this periodic host, "
                       "one MLP calculation each"));
        menu.Bind(wxEVT_MENU, [this, turl](wxCommandEvent&) {
          CallAfter([this, turl]() { screenSites(turl, true, false, "", 1.6, 1.0, 0, 0); });
        }, sid);
      } else if (dynamic_cast<ICalculation*>(itemData->getResource())) {
        // The refining code is the one whose CodeEntry says refinesEnsemble:
        // its name comes from the registration, never from this file.
        string refiner;
        for (ResourceType *rt : ResourceDescriptor::getResourceDescriptor().getResourceTypes()) {
          if (rt && rt->getCodeEntry().refinesEnsemble) { refiner = rt->getApplicationType(); break; }
        }
        if (!refiner.empty() && Series::hasEnsemble(turl)) {
          const int rid = wxWindow::NewControlId();
          from->Append(rid, wxString::Format(_("Refine Ensemble with %s..."),
                                             wxString::FromUTF8(refiner.c_str())),
                       _("Single-point energies of every member of this stored "
                         "ensemble, in a new calculation you set up"));
          menu.Bind(wxEVT_MENU, [this, turl](wxCommandEvent&) {
            CallAfter([this, turl]() { refineEnsemble(turl, EcceURL(), 0); });
          }, rid);
        }
        TaskJob *done = dynamic_cast<TaskJob*>(itemData->getResource());
        IPropCalculation *orbitals = dynamic_cast<IPropCalculation*>(itemData->getResource());
        const bool ready = done && orbitals &&
            done->getState() == ResourceDescriptor::STATE_COMPLETED &&
            orbitals->getProperty("MO");
        const int fid = wxWindow::NewControlId();
        from->Append(fid, wxString::FromUTF8("Fukui Calculations (N\xc2\xb1" "1)"),
            ready ? _("The same molecule with one electron more and with one "
                      "fewer: where it takes up and gives away an electron")
                  : _("Needs a finished calculation with orbitals"))->Enable(ready);
        menu.Bind(wxEVT_MENU, [this, turl](wxCommandEvent&) {
          CallAfter([this, turl]() { createFukui(turl, 0); });
        }, fid);
      }
    }
    if (from->GetMenuItemCount() > 0)
      menu.AppendSubMenu(from, _("Follow-up Calculations"));
    else
      delete from;
    menu.AppendSeparator();

    runControl(itemData->getResource(), false);

    //  Workflow: make one from this calculation, or move it into one of
    //  this folder's workflows (listed here, not in a submenu of their own).
    {
      wxMenu *flow = new wxMenu();
      const string refusal = workflowMoveRefusal(itemData->getResource());
      int id = wxWindow::NewControlId();
      wxMenuItem *mk = flow->Append(id, _("Make Workflow..."),
          refusal.empty() ? wxString(_("Move this calculation into a new "
                                       "workflow as its first step"))
                          : wxString(refusal));
      mk->Enable(refusal.empty());
      const EcceURL calcUrl = itemData->getUrl();
      menu.Bind(wxEVT_MENU, [this, calcUrl](wxCommandEvent&) {
        CallAfter([this, calcUrl]() { makeWorkflowFrom(calcUrl, 0); });
      }, id);
      if (refusal.empty()) {
        flow->AppendSeparator();
        Resource *folder = EDSIFactory::getResource(
            itemData->getResource()->getURL().getParent());
        vector<Resource*> *kids = folder ? folder->getChildren() : 0;
        for (size_t i = 0; kids && i < kids->size(); i++) {
          Session *s = dynamic_cast<Session*>((*kids)[i]);
          if (!s || s->getApplicationType() != ResourceDescriptor::AT_WORKFLOW)
            continue;
          int fid = wxWindow::NewControlId();
          flow->Append(fid, _("Move into ") + wxString(s->getName()),
              _("Move this calculation into a workflow of this folder"));
          const EcceURL url = s->getURL();
          menu.Bind(wxEVT_MENU, [this, calcUrl, url](wxCommandEvent&) {
            CallAfter([this, calcUrl, url]() {
              makeWorkflowFrom(calcUrl,
                  dynamic_cast<Session*>(EDSIFactory::getResource(url)));
            });
          }, fid);
        }
      }
      menu.AppendSubMenu(flow, _("Workflow"));
    }
    {
      // A run-folder copy (#1083) leads back to the stored calculation.
      Resource *r = itemData->getResource();
      const string ns = VDoc::getEcceNamespace() + ":";
      const string orig = r->getProp(ns + RunFolderCopy::COPY_OF);
      if (!orig.empty()) {
        const string host = r->getProp(ns + RunFolderCopy::COPY_ORIGIN);
        const string here = wxGetHostName().ToStdString();
        const EcceURL ou(orig);
        string why;
        // A file:// URL names a path on the launching machine only.
        if (ou.getProtocol() == "file" && !host.empty() &&
            host.substr(0, host.find('.')) != here.substr(0, here.find('.')))
          why = "The original is in the Local data of " + host;
        int oid = wxWindow::NewControlId();
        menu.Append(oid, _("Open the Original"),
                    wxString::FromUTF8((why.empty() ? orig : why).c_str()))
            ->Enable(why.empty());
        menu.Bind(wxEVT_MENU, [this, ou](wxCommandEvent&) {
          CallAfter([this, ou]() {
            WxResourceTreeItemData *n = findNode(ou, true, true);
            if (n) p_treeCtrl->SelectItem(n->GetId());
            else
              wxMessageBox(wxString::FromUTF8(("The original, " + ou.toString() +
                  ", is not in a tree of this Organizer. Add its server or "
                  "folder (Organizer > Add Server) to open it.").c_str()),
                  "Open the Original", wxOK | wxICON_INFORMATION, this);
          });
        }, oid);
      }
    }
    addSiteResults();
    menu.AppendSeparator();
    addMoveOrCopy(true);
    addRename();
    addDelete();
  }
  else if (several) {
    //  Comparing and applying one setup to every structure are what several
    //  calculations are selected for.
    {
      int id = wxWindow::NewControlId();
      menu.Append(id, _("Compare Energies..."), _("Relative energies of the "
                  "selected calculations, or of the calculations in this folder"));
      menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        CallAfter([this]() { wxCommandEvent e; OnRank(e); });
      }, id);
    }
    const bool another = !anotherCodeSources(tableRows).empty();
    menu.Append(wxID_ANOTHER_CODE, _("New Calculations in Another Code..."),
                another ? _("One new calculation in another code from each "
                            "selected calculation, all with the setup you make once")
                        : _("None of the selected items is a calculation another "
                            "code can start from"))
        ->Enable(another);
    menu.AppendSeparator();
    wxMenu *batch = new wxMenu();
    batch->Append(wxID_LAUNCH_SELECTED, _("Launch Selected..."));
    batch->Append(wxID_RECONNECT_SELECTED, _("Reconnect Selected..."))
        ->Enable(anyReconnectable(tableRows));
    batch->Append(wxID_TERMINATE_SELECTED, _("Terminate Selected..."));
    batch->AppendSeparator();
    batch->Append(wxID_REPARSE_OUTPUTS, _("Re-Parse Outputs"));
    menu.AppendSubMenu(batch, _("Run Control"));
    {
      wxMenu *flow = new wxMenu();
      const string refusal = severalWorkflowRefusal(tableRows, 0);
      int id = wxWindow::NewControlId();
      wxMenuItem *mk = flow->Append(id, _("Make Workflow from Selected..."),
          refusal.empty() ? wxString(_("Move the selected calculations into "
                                       "a new workflow, with links between them"))
                          : wxString::FromUTF8(refusal.c_str()));
      mk->Enable(refusal.empty());
      menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        CallAfter([this]() { makeWorkflowFromRows(0); });
      }, id);
      Resource *folder = refusal.empty()
          ? EDSIFactory::getResource(tableRows[0].getParent()) : 0;
      vector<Resource*> *kids = folder ? folder->getChildren() : 0;
      bool sep = false;
      for (size_t i = 0; kids && i < kids->size(); i++) {
        Session *s = dynamic_cast<Session*>((*kids)[i]);
        if (!s || s->getApplicationType() != ResourceDescriptor::AT_WORKFLOW)
          continue;
        if (!sep) { flow->AppendSeparator(); sep = true; }
        int fid = wxWindow::NewControlId();
        flow->Append(fid, _("Move Selected into ") + wxString(s->getName()),
            _("Move the selected calculations into a workflow of this folder"));
        const EcceURL url = s->getURL();
        menu.Bind(wxEVT_MENU, [this, url](wxCommandEvent&) {
          CallAfter([this, url]() {
            makeWorkflowFromRows(
                dynamic_cast<Session*>(EDSIFactory::getResource(url)));
          });
        }, fid);
      }
      menu.AppendSubMenu(flow, _("Workflow"));
    }
    addSiteResults();
    menu.AppendSeparator();
    addMoveOrCopy(true);
    addDelete();
  }
  else if (isRunTask) {
    //  An MD study task is a TaskJob with its own content type, so it is
    //  not a "calculation node" but runs and is cancelled the same way
    //  (#731); a study task is rerun by a copy that keeps its place in the
    //  study.
    if (picked && dynamic_cast<MdTask*>(picked->getResource()))
      menu.Append(wxID_DUPLICATE, _("Duplicate"));
    menu.AppendSeparator();
    getTypeAndState(picked, resType, state);
    runControl(pickedRes, true);
    menu.AppendSeparator();
    addMoveOrCopy(true);
    addRename();
    addDelete();
  }
  else if (isFile) {
    const EcceURL url = picked->getUrl();
    const int id = wxWindow::NewControlId();
    menu.Append(id, "View");
    menu.Bind(wxEVT_MENU, [this, url](wxCommandEvent&) { viewFile(url); }, id);
    addImport();
    menu.Append(wxID_DOWNLOAD, _("Download File..."));
    menu.AppendSeparator();
    addMoveOrCopy(true);
    addRename();
    addDelete();
  }
  else if (isMixed) {
    addImport();
    menu.AppendSeparator();
    addMoveOrCopy(true);
    addDelete();
  }
  else if (isFolder) {
    //  What New offers comes from the nearest container: a calculation holds
    //  nothing itself, so New beside it creates in its folder or project, as
    //  OnNewResourceClick does.
    WxResourceTreeItemData * container = nearestContainer(itemData, 0);
    Session * containerSession =
        container ? dynamic_cast<Session *>(container->getResource()) : 0;
    vector<ResourceType *> resVec;
    if (container && container->getResource() &&
        container->getResource()->getDescriptor())
      resVec = container->getResource()->getDescriptor()->getOfferedContains(
          containerSession && containerSession->numMembers() == 0);
    wxMenu *newMenu = new wxMenu();
    for (size_t i = 0; i < resVec.size(); i++) {
      if (newMenuBreak(resVec, i))
        newMenu->AppendSeparator();
      // need to remove redundant "New " from each sub menu item
      string name = resVec[i]->getMenuItem();
      if (name.size() > 4) name = name.substr(4);
      wxMenuItem * menuItem = new wxMenuItem(&menu, resVec[i]->getId(),
              name.c_str(), _T(""), wxITEM_NORMAL);
      menuItem->SetBitmap(ewxBitmap(resVec[i]->getIcon()));
      newMenu->Append(menuItem);
    }
    if (!resVec.empty()) appendMoreCodes(*newMenu);
    //  An imported output is a new calculation too; users look for it here,
    //  not only under File.
    if (!resVec.empty()) {
      newMenu->AppendSeparator();
      newMenu->Append(wxID_IMPORT,
                      _("Import Calculation from Output File..."));
    }
    // A container that offers nothing has no New at all.
    if (resVec.empty()) delete newMenu;
    else menu.Append(wxID_NEW, _T("New..."), newMenu);
    addImport();
    //  Comparing the energies of the calculations in this folder.
    if (itemData && itemData->getResource() &&
        itemData->getResource()->getContentType() !=
            ResourceDescriptor::CT_CALCULATION &&
        dynamic_cast<TaskJob*>(itemData->getResource()) == 0) {
      int id = wxWindow::NewControlId();
      menu.Append(id, _("Compare Energies..."), _("Relative energies of the "
                  "selected calculations, or of the calculations in this folder"));
      menu.Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        CallAfter([this]() { wxCommandEvent e; OnRank(e); });
      }, id);
    }
    addSiteResults();
    menu.AppendSeparator();
    menu.Append(wxID_PASTE, wxT("&Paste"))->Enable(!p_clipboard.empty());
    addMoveOrCopy(false);
    addRename();
    addDelete();
  }
  tidySeparators(menu, firstItem);
}


/**
 * Generate the File menu based on the given tree item.
 * If a tree item is given, then it is used to determine the content of the
 * menu.  Otherwise, the content is based on the current tree selection.
 * The content of the given menu is cleared first.
 *
 * @param menu      the menu on which to append these generic items to, which 
 *                  allows the caller to customize their context menu
 * @param itemData  helps determing content of the menu
 */
void CalcMgr::getFileMenu(wxMenu & menu, WxResourceTreeItemData * itemData)
{
  // clear given menu of any menu items
  clearMenu(menu);

  ResourceType * resType = 0;
  ResourceDescriptor::RUNSTATE state = ResourceDescriptor::STATE_ILLEGAL;

  // Without a selection the menu is still built, so New works before the
  // first click; the same menu is built at construction time.
  if (itemData == 0) itemData = p_treeCtrl->getSelection();

  // New: what OnNewResourceClick would offer, which is the nearest
  // container at or above the selection, else the user's home.
  {
    ResourceType * target = 0;
    WxResourceTreeItemData * where = nearestContainer(itemData, 0);
    if (where) target = where->getResource()->getDescriptor();
    else target = ResourceDescriptor::getResourceDescriptor().
        getResourceType("collection", "ecceProject", "");
    Session * session = where ?
        dynamic_cast<Session *>(where->getResource()) : 0;
    vector<ResourceType *> types;
    if (target) types = target->getOfferedContains(
        session && session->numMembers() == 0);
    wxMenu * newMenu = new wxMenu();
    for (size_t i = 0; i < types.size(); i++) {
      if (newMenuBreak(types, i))
        newMenu->AppendSeparator();
      string label = types[i]->getMenuItem();
      if (label.size() > 4) label = label.substr(4);
      wxMenuItem * mi = new wxMenuItem(newMenu, types[i]->getId(),
              wxString::FromUTF8(label.c_str()), _T(""), wxITEM_NORMAL);
      mi->SetBitmap(ewxBitmap(types[i]->getIcon()));
      newMenu->Append(mi);
    }
    if (!types.empty()) appendMoreCodes(*newMenu);
    menu.Append(wxID_ANY, _("&New"), newMenu);
    menu.AppendSeparator();
  }

  if (itemData && getTypeAndState(itemData, resType, state)) {
    // (The import entry used to be added here, gated on the selected node
    // being a "project". It is now added unconditionally below -- see there.)

    // Upload only makes sense inside a calculation -- putting a file into a
    // job's own directory. It used to be offered for ANY expandable node,
    // so it also appeared on projects and on the server root, where it
    // reads like a general-purpose file manager action and nobody could say
    // what it was for. Reported from a live session 2026-09-22.
    //
    // Download is unchanged: it is offered for anything that is not a
    // collection, i.e. an actual file.
    bool isCollection = p_treeCtrl->setExpandable(itemData);
    bool isCalculation = false;
    Resource *menuRes = itemData->getResource();
    if (menuRes != (Resource*)0) {
      isCalculation = (menuRes->getContentType() ==
                       ResourceDescriptor::CT_CALCULATION);
    }

    wxMenuItem * tmpMenuItem = (wxMenuItem*)0;
    if (isCollection && isCalculation) {
      tmpMenuItem = new wxMenuItem(&menu, wxID_UPLOAD, _("&Upload File..."),
                                   _T(""), wxITEM_NORMAL);
    } else if (!isCollection) {
      tmpMenuItem = new wxMenuItem(&menu, wxID_DOWNLOAD,
                                   _("&Download File..."),
                                   _T(""), wxITEM_NORMAL);
    }
    if (tmpMenuItem != (wxMenuItem*)0) {
      menu.Append(tmpMenuItem);
    }
    
    menu.AppendSeparator();
  }

  // Importing a calculation from an output file does not depend on what is
  // selected, so it is always offered.
  //
  // It used to be added only when the selected node was literally a
  // "project" -- with a comment conceding the approach ("Hardwire the
  // import entry, not sure if there is any better way to do it"). The
  // effect was that File showed just "Upload File..." and "Quit" unless
  // the user happened to have clicked a project first, which made the
  // entry point for importing externally run output (issues #44 and #94)
  // very hard to find. Reported from a live session 2026-09-22: "Only see
  // it if I select users, or andy, and then click on File ... better to
  // always have access to it".
  // Issue #93: New Structure has to be added HERE, not in
  // CalcMgrGUI::CreateControls(), because getFileMenu() runs clearMenu()
  // and rebuilds this menu from scratch on every selection change -- so
  // anything appended statically at construction is wiped the first time
  // the user clicks a tree node, which is to say immediately. Adding it
  // in the GUI base looked right and did nothing; reported from a live
  // session 2026-09-22 ("Don't find any File > New Structure").
  //
  // Same trap as the Tools menu, which is why addGlobalTools() exists.
  menu.Append(wxID_NEWSTRUCTURE, _("&New Structure...\tCtrl+N"),
              _T(""), wxITEM_NORMAL);
  menu.AppendSeparator();

  menu.Append(wxID_IMPORT, _("&Import Calculation from Output File..."),
              _T(""), wxITEM_NORMAL);
  menu.Append(wxID_IMPORTGROMACS, _("Import &GROMACS Run..."),
              _T(""), wxITEM_NORMAL);
  if (gromacsStudyNode())
    menu.Append(wxID_STUDYFILES, _("Import &Files into Study..."),
                _T(""), wxITEM_NORMAL);
  menu.Append(wxID_OPENEXAMPLES, _("Open &Example Calculations"),
              _T(""), wxITEM_NORMAL);
  menu.AppendSeparator();

  //  Rebuilt on every selection change, so the entry and its handler are
  //  made here; the handler is connected once.
  {
    wxMenu *exportMenu = new wxMenu();
    exportMenu->Append(ID_SI_EXPORT, _("&Supporting Information..."));
    menu.AppendSubMenu(exportMenu, _("&Export"));
    if (!p_siExportWired) {
      Connect(ID_SI_EXPORT, wxEVT_COMMAND_MENU_SELECTED,
              wxCommandEventHandler(CalcMgr::OnExportClick));
      p_siExportWired = true;
    }
    menu.AppendSeparator();
  }

  menu.Append(wxID_EXIT, _("&Quit\tCtrl+Q"), _T(""), wxITEM_NORMAL);
}


/**
 * Generate the File menu based on the given tree item.
 * If a tree item is given, then it is used to determine the content of the
 * menu.  Otherwise, the content is based on the current tree selection.
 * The content of the given menu is cleared first.
 *
 * @param menu      the menu on which to append these generic items to, which 
 *                  allows the caller to customize their context menu
 * @param itemData  helps determing content of the menu
 */
void CalcMgr::getHistoryMenu(wxMenu & menu, WxResourceTreeItemData * itemData)
{
  EcceURL url = itemData->getUrl();
  p_hlist->add(url);

  clearMenu(menu);
  menu.Append(wxID_HOME, _("&Home\tAlt+HOME"), _T(""), wxITEM_NORMAL);
  menu.Append(wxID_UP, _("&Up\tAlt+UP"), _T(""), wxITEM_NORMAL);
  menu.Append(wxID_BACKWARD, _("&Back\tAlt+LEFT"), _T(""), wxITEM_NORMAL);
  menu.Append(wxID_FORWARD, _("&Forward\tAlt+RIGHT"), _T(""), wxITEM_NORMAL);

  menu.Enable(wxID_UP, p_treeCtrl->GetRootItem() !=
              p_treeCtrl->GetItemParent(p_treeCtrl->GetSelection()));
  menu.Enable(wxID_BACKWARD, p_hlist->canMoveBack());
  menu.Enable(wxID_FORWARD, p_hlist->canMoveForward());

  menu.AppendSeparator();

  int historyLength = p_hlist->size();
  int i;
  EDSIServerCentral servers;
  for (i=historyLength-1; i>=0; --i) {
    string label = servers.mapURLtoName(p_hlist->get(i));
    menu.AppendRadioItem(i+ID_HISTORY_BASE, label);
    if (p_hlist->get(i) == url)
      menu.Check(i+ID_HISTORY_BASE, true);
  }
}


/**
 * Generate the Run Management menu based on the given tree item.
 * If a tree item is given, then it is used to determine the content of the
 * menu.  Otherwise, the content is based on the current tree selection.
 * The content of the given menu is cleared first.
 *
 * @param menu      the menu on which to append these generic items to, which 
 *                  allows the caller to customize their context menu
 * @param itemData  helps determing content of the menu
 */
void CalcMgr::getRunMgmtMenu(wxMenu & menu, WxResourceTreeItemData * itemData)
{
  // clear given menu of any menu items
  clearMenu(menu);

  ResourceType * resType = 0;
  ResourceDescriptor::RUNSTATE state = ResourceDescriptor::STATE_ILLEGAL;

  if (!getTypeAndState(itemData, resType, state))
    return; // menu should be disabled for multiple selection

  string name, menuItem, subMenuItem;
  map<string, wxMenu*> subMenu;
  vector<ResourceRmTask *> rmTaskVec = resType->getRmTasks(state);
  vector<ResourceRmTask *>::iterator rmTaskItor = rmTaskVec.begin();
  for (;rmTaskItor != rmTaskVec.end(); rmTaskItor++) {
    menuItem = (*rmTaskItor)->getMenuItem();
    name = (*rmTaskItor)->getName();
    int idx;
    if (name == "separator") {
      menu.AppendSeparator();
    }
    else if ((idx = menuItem.find("::")) != string::npos) {
      subMenuItem = menuItem.substr(idx + 2, menuItem.length());
      menuItem = menuItem.substr(0, idx);
      if (subMenu.find(menuItem) == subMenu.end()) {
        subMenu[menuItem] = new wxMenu();
        menu.Append(wxID_STATIC, menuItem, subMenu[menuItem], "");
      }
      subMenu[menuItem]->Append((*rmTaskItor)->getId(), subMenuItem, "",
                                wxITEM_NORMAL);
    } else {
      menu.Append((*rmTaskItor)->getId(), menuItem, "", wxITEM_NORMAL);
    }
    if (name == RECONNECTJOB) {
      WxResourceTreeItemData *on = itemData ? itemData : p_treeCtrl->getSelection();
      string why = reconnectProblem(on ? on->getResource() : 0);
      wxMenuItem *it = menu.FindItem((*rmTaskItor)->getId());
      if (it) { it->Enable(why.empty()); it->SetHelp(wxString(why)); }
    }
  }
  if ((state == ResourceDescriptor::STATE_READY ||
       state == ResourceDescriptor::STATE_CREATED) &&
      itemData && dynamic_cast<TaskJob*>(itemData->getResource())) {
    if (menu.GetMenuItemCount() > 0) menu.AppendSeparator();
    menu.Append(wxID_LAUNCH_SELECTED, _("Launch Selected..."), "",
                wxITEM_NORMAL);
  }
  if (offersReconnect(resType, state) &&
      itemData && dynamic_cast<TaskJob*>(itemData->getResource())) {
    if (menu.GetMenuItemCount() > 0) menu.AppendSeparator();
    string why = reconnectProblem(itemData->getResource());
    menu.Append(wxID_RECONNECT_SELECTED, _("Reconnect Selected..."),
                wxString(why), wxITEM_NORMAL)->Enable(why.empty());
  }
  if (state >= ResourceDescriptor::STATE_COMPLETED &&
      itemData && dynamic_cast<TaskJob*>(itemData->getResource())) {
    if (menu.GetMenuItemCount() > 0) menu.AppendSeparator();
    menu.Append(wxID_REPARSE_OUTPUTS, _("Re-Parse Outputs"), "",
                wxITEM_NORMAL);
  }
}


/**
 * Generate the Tools menu based on the given tree item.
 * If a tree item is given, then it is used to determine the content of the
 * menu.  Otherwise, the content is based on the current tree selection.
 * The content of the given menu is cleared first.
 *
 * @param menu      the menu on which to append these generic items to, which 
 *                  allows the caller to customize their context menu
 * @param itemData  helps determing content of the menu
 */
/**
 * Append the tools that are useful regardless of what is selected.
 *
 * Issue #93: rather than porting the Gateway's row of launcher icons onto
 * the Organizer toolbar -- which was tried, looked wrong, and was reverted
 * -- the two that genuinely belong here are menu entries.
 *
 * Launching is a JMS publish on "ecce_get_app" and startApp() already sends
 * exactly that, so this is UI only. The ids come from the resource files
 * and are not known at compile time, hence the dynamic Connect.
 */
void CalcMgr::addGlobalTools(wxMenu & menu)
{
  // Grouped by purpose with separators (machines, reference, QSAR), not
  // submenus, so every tool is one click away.
  // MachineRegister is how a machine gets *defined* in the first place;
  // it had Gateway=-1 in ResourceDescriptor.xml, i.e. no launcher icon,
  // so before this it was unreachable from anywhere in the GUI.
  ResourceDescriptor& descriptor =
      ResourceDescriptor::getResourceDescriptor();
  auto addApp = [&](const char *name) {
    ResourceTool *tool = descriptor.getTool(name);
    if (tool == (ResourceTool*)0) return;
    string label = tool->getMenuItem();
    if (label.empty()) label = tool->getLabel();
    if (label.empty()) return;
    menu.Append(new wxMenuItem(&menu, tool->getId(),
                               wxString::FromAscii(label.c_str()),
                               _T(""), wxITEM_NORMAL));
    // Connect ONCE per id. getToolsMenu() rebuilds this menu on every
    // selection change, and wxWidgets happily stacks duplicate dynamic
    // handlers for the same id -- which would launch the app once per
    // rebuild, so a click after browsing the tree a few times would open
    // several windows.
    if (p_globalToolIds.find(tool->getId()) == p_globalToolIds.end()) {
      Connect(tool->getId(), wxEVT_COMMAND_MENU_SELECTED,
              wxCommandEventHandler(CalcMgr::OnGlobalTool));
      p_globalToolIds.insert(tool->getId());
    }
  };
  auto addItem = [&](int id, const wxString& label, bool& wired,
                     void (CalcMgr::*handler)(wxCommandEvent&)) {
    menu.Append(id, label);
    if (!wired) {
      Bind(wxEVT_MENU, handler, this, id);
      wired = true;
    }
  };

  // Machines
  addApp("MachineRegister");
  addApp("MachineBrowser");
  addItem(ID_ALLOCATIONS, _("Allocations..."), p_allocationsWired,
          &CalcMgr::OnAllocations);
  menu.AppendSeparator();
  // Reference.  Not "Compare Energies": that is the table of selected
  // calculations.
  addApp("PeriodicTable");
  addItem(ID_COMPARE_ENERGIES, _("Energy Calculator..."), p_compareEnergiesWired,
          &CalcMgr::OnCompareEnergies);
  menu.AppendSeparator();
  menu.Append(wxID_ANOTHER_CODE, _("New Calculations in Another Code..."),
              _("One new calculation in another code from each selected "
                "calculation, all with the setup you make once"));
  menu.AppendSeparator();
  // QSAR
  addItem(ID_BATCH_SMILES, _("Batch Add from SMILES..."), p_batchSmilesWired,
          &CalcMgr::OnBatchSmiles);
  addItem(ID_QSAR, _("QSAR..."), p_qsarWired, &CalcMgr::OnQsar);
  addItem(ID_DOCK_COMPARE, _("Compare Docking..."), p_dockCompareWired,
          &CalcMgr::OnDockCompare);
  menu.AppendSeparator();
  addItem(ID_SEED_EDITOR, _("Seed Editor..."), p_seedEditorWired,
          &CalcMgr::OnSeedEditor);
}


/**
 * A selection-independent tool was chosen; ask the gateway for it.
 */
// Two selected calculations become A and B; otherwise the dialog lets the
// user choose among the calculations of the selection's project.
CompareEnergiesDialog *CalcMgr::newCompareEnergiesDialog(
    const vector<EcceURL>& sel)
{
  string project;
  CompareEnergiesDialog::Side a, b;
  if (sel.size() == 2) {
    a.push_back(std::make_pair(sel[0].toString(), 1));
    b.push_back(std::make_pair(sel[1].toString(), 1));
  }
  if (!sel.empty()) {
    const bool isCalc =
        dynamic_cast<PropertyTask*>(EDSIFactory::getResource(sel[0])) != 0;
    project = (isCalc ? sel[0].getParent() : sel[0]).toString();
    if (isCalc && sel.size() == 1) a.push_back(std::make_pair(sel[0].toString(), 1));
  }
  return new CompareEnergiesDialog(winParent(), calculationsIn(project), a, b);
}

void CalcMgr::OnCompareEnergies(wxCommandEvent&)
{
  getSelection();
  CompareEnergiesDialog *dialog = newCompareEnergiesDialog(p_currentSelection);
  dialog->ShowModal();
  dialog->Destroy();
}

// Compare Energies (the Rank table, #703): the calculations picked in the
// project table, else those under the selected folder.
void CalcMgr::OnRank(wxCommandEvent&)
{
  getSelection();
  const vector<EcceURL> calcs = calculationsUnder(launchSelection());
  if (calcs.empty()) {
    wxMessageBox(_("Select a folder or calculations first."),
                 _("Compare Energies"), wxOK | wxICON_INFORMATION, this);
    return;
  }
  ChecksDialog dlg(this, calcs, true);
  string why;
  if (!dlg.ok(why)) {
    if (why != "Cancelled.")
      wxMessageBox(wxString::FromUTF8(why.c_str()), _("Compare Energies"),
                   wxOK | wxICON_ERROR, this);
    return;
  }
  dlg.ShowModal();
}

// Tools > QSAR (#996): one window per folder with the Table, PCA and PLS tabs.
void CalcMgr::OnSeedEditor(wxCommandEvent&)
{
  if (!p_seedEditor) p_seedEditor = new SeedEditor(this);
  p_seedEditor->Show();
  p_seedEditor->Raise();
}


void CalcMgr::OnQsar(wxCommandEvent&)
{
  getSelection();
  const vector<EcceURL> calcs = calculationsUnder(launchSelection());
  if (calcs.empty()) {
    wxMessageBox(_("Select the project folder (or calculations) of the batch first."),
                 _("QSAR"), wxOK | wxICON_INFORMATION, this);
    return;
  }
  QsarWindow *w = new QsarWindow(this, calcs, "counts,topology,models,charges,vsa,qm",
      [this]() { getSelection(); return calculationsUnder(launchSelection()); }, nullptr);
  string why;
  if (!w->ok(why)) {
    if (why != "Cancelled.")
      wxMessageBox(wxString::FromUTF8(why.c_str()), _("QSAR"), wxOK | wxICON_ERROR, this);
    w->Destroy();
    return;
  }
  // One window per folder: raise the one already open.
  for (wxWindow *c : GetChildren()) {
    QsarWindow *o = dynamic_cast<QsarWindow *>(c);
    if (o && o != w && o->folderKey() == w->folderKey()) {
      w->Destroy();
      o->Raise();
      return;
    }
  }
  w->Show();
}

// Tools > Compare Docking (#1373): one row per ligand of the docking series
// in the selected folder. A calculation names its folder, so either selection
// opens the same window; one window per folder.
void CalcMgr::OnDockCompare(wxCommandEvent&)
{
  getSelection();
  const vector<EcceURL> sel = launchSelection();
  if (sel.empty()) {
    wxMessageBox(_("Select the folder of the docking series (or one of its "
                   "calculations) first."),
                 _("Compare Docking"), wxOK | wxICON_INFORMATION, this);
    return;
  }
  DockCompareWindow *w = new DockCompareWindow(this, sel.front());
  string why;
  if (!w->ok(why)) {
    wxMessageBox(wxString::FromUTF8(why.c_str()), _("Compare Docking"),
                 wxOK | wxICON_INFORMATION, this);
    w->Destroy();
    return;
  }
  for (wxWindow *c : GetChildren()) {
    DockCompareWindow *o = dynamic_cast<DockCompareWindow *>(c);
    if (o && o != w && o->folderKey() == w->folderKey()) {
      w->Destroy();
      o->Raise();
      return;
    }
  }
  w->Show();
}


void CalcMgr::OnAllocations(wxCommandEvent&)
{
  //  Not modal: the answers arrive in the background.
  AllocationsDialog *alloc = new AllocationsDialog(winParent());
  onHost(alloc);
  alloc->Show();
}

void CalcMgr::OnGlobalTool(wxCommandEvent& event)
{
  ResourceTool *tool =
      ResourceDescriptor::getResourceDescriptor().getTool(event.GetId());
  if (tool == (ResourceTool*)0) {
    event.Skip();
    return;
  }
  startApp(tool->getName(), 0, "");
}


/**
 *  Issue #150: nothing in the running application told a first-time user
 *  that a compute machine has to be registered before any calculation can
 *  be launched -- both GETTING_STARTED.md-only facts, discoverable to
 *  nobody who installed from a .deb.  This builds the (initially hidden)
 *  one-line notice row and inserts it into the frame's own top-level
 *  sizer, between the toolbar and the tree splitter -- non-modal, so it
 *  never blocks getting on with anything else the Organizer can already
 *  do (browsing, importing, ...).
 *
 *  Built here, not in the generated CalcMgrGUI::CreateControls(), for the
 *  same reason WxBasisTool::buildFilterControls() is hand-written (#117):
 *  a wxFormBuilder-style regeneration of the .pjd would silently discard
 *  it.
 */
void CalcMgr::buildMachineNotice()
{
  p_machineNoticePanel = new ewxPanel(this, wxID_ANY);

  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);

  ewxStaticText *text = new ewxStaticText(p_machineNoticePanel, wxID_STATIC,
      _("No compute machine is registered yet -- a calculation cannot be "
        "launched until one is."));
  row->Add(text, 1, wxALIGN_CENTER_VERTICAL|wxLEFT|wxRIGHT, 6);

  ewxButton *button = new ewxButton(p_machineNoticePanel, wxID_ANY,
                                    _("Register Machines..."));
  button->Bind(wxEVT_BUTTON, &CalcMgr::machineNoticeRegisterClickCB, this);
  row->Add(button, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 6);

  p_machineNoticePanel->SetSizer(row);

  //  Right after the toolbar (index 0), before the tree splitter -- see
  //  CalcMgrGUI::CreateControls(), which adds exactly those two, in that
  //  order, and nothing else, to p_topSizer.
  p_topSizer->Insert(1, p_machineNoticePanel, 0, wxGROW|wxALL, 0);
  p_machineNoticePanel->Show(false);
  p_topSizer->Hide(p_machineNoticePanel);
}


/**
 *  Show or hide the notice depending on whether ANY compute machine is
 *  currently known -- site-configured (the central-server / classroom
 *  case, where students never register anything themselves) or the
 *  user's own MyMachines. RefMachine::referenceNames(allMachines) is
 *  exactly CalcMgr's own idea of "is a machine registered", already used
 *  (transitively, via RunMgmt::registerLocalMachine()) at the end of
 *  Create() -- so a fresh install that failed to auto-register the local
 *  host still gets the fallback of this notice pointing at Register
 *  Machines.
 *
 *  Called after Create()'s own initial check, again whenever the
 *  Register Machines tool reports a save or delete (JMS "ecce_machreg_
 *  changed", see CalcMgrApp::msgMachRegChangedMCB()), and on the frame
 *  being reactivated -- covering both "closed Register Machines and came
 *  back" and, belt-and-suspenders, any other path that changed
 *  MyMachines without publishing that message.
 */
void CalcMgr::refreshMachineNotice()
{
  if (p_machineNoticePanel == NULL)
    return;

  vector<string> *names =
      RefMachine::referenceNames(RefMachine::allMachines);
  bool none = (names == NULL) || names->empty();
  if (names != NULL)
    delete names;

  //  Opt-in diagnostic, same pattern as ECCE_DEBUG_GEOMTRACE (#99): silent
  //  by default, and the one thing a from-scratch build/test run needs to
  //  confirm this code path without a screen to look at.
  if (getenv("ECCE_DEBUG_MACHNOTICE") != NULL)
    cerr << "[MACHNOTICE] " << (none ? "shown" : "hidden") << endl;

  bool wasShown = p_topSizer->IsShown(p_machineNoticePanel);
  if (none == wasShown)
    return;

  p_machineNoticePanel->Show(none);
  p_topSizer->Show(p_machineNoticePanel, none);
  p_topSizer->Layout();
}


void CalcMgr::machineNoticeRegisterClickCB(wxCommandEvent& event)
{
  //  Exactly OnGlobalTool()'s own launch call -- see addGlobalTools().
  startApp("MachineRegister", 0, "");
}


void CalcMgr::OnActivate(wxActivateEvent& event)
{
  if (event.GetActive()) {
    refreshMachineNotice();
    CallAfter([this]() { autoRefreshCheck(); });
    CallAfter([this]() { autoRefreshJobsCheck(); });
  }
  event.Skip();
}


void CalcMgr::getToolsMenu(wxMenu & menu, WxResourceTreeItemData * itemData)
{
  // clear given menu of any menu items
  clearMenu(menu);

  // Tools that do not depend on the selection, so they are always here
  // (issue #93). These are the two of the Gateway's five launcher icons
  // that are actually useful from the Organizer: the Machine Browser, and
  // the Periodic Table as a reference. The other three were an Organizer
  // button inside the Organizer, a Builder button whose meaning from a tree
  // selection is unclear, and the Viewer, which the selection-dependent
  // tools below already offer for a calculation.
  addGlobalTools(menu);

  ResourceType * resType = 0;
  ResourceDescriptor::RUNSTATE state = ResourceDescriptor::STATE_ILLEGAL;

  vector<ResourceTool *> toolVec;
  if (getTypeAndState(itemData, resType, state)) {
    toolVec = resType->getStateBased() ? resType->getTools(state)
                                       : resType->getTools();
  }

  // With nothing applicable selected, offer an empty Builder: the same
  // entry as File > New Structure, so it needs no handler of its own.
  if (toolVec.empty()) {
    menu.Append(wxID_NEWSTRUCTURE, _("Builder"), _T(""), wxITEM_NORMAL);
    return;
  }

  // Say which item the tools below act on.
  if (itemData == 0) itemData = p_treeCtrl->getSelection();
  if (itemData) {
    wxMenuItem *head = menu.Append(wxID_ANY, wxString::Format(_("For %s:"),
        p_treeCtrl->GetItemText(itemData->GetId())));
    head->Enable(false);
  }

  vector<ResourceTool *>::iterator toolItor = toolVec.begin();
  for (;toolItor != toolVec.end(); toolItor++) {
    // The editor's basis panel replaces the Basis Set Tool (see startApp).
    if ((*toolItor)->getName() == BASISTOOL) continue;
    // The MD editors are registered once, as NWChem's, and also edit the
    // GROMACS tasks: name the code of the task (as the summary buttons do).
    wxString label = wxString::FromUTF8((*toolItor)->getMenuItem().c_str());
    if (label.StartsWith("NWChem MD ") && itemData && itemData->getResource()) {
      string app = itemData->getResource()->getProp(
                       VDoc::getEcceNamespace() + ":application");
      if (!app.empty() && app.compare(0, 6, "NWChem") != 0)
        label = wxString::FromUTF8(app.c_str()) + label.Mid(6);
    }
    wxMenuItem *item = new wxMenuItem(&menu, (*toolItor)->getId(),
            label, _T(""), wxITEM_NORMAL);
    item->SetBitmap(wxBitmap(ewxBitmap((*toolItor)->getIcon())
            .ConvertToImage().Scale(16,16)));
    menu.Append(item);
  }
}


/**
 * Clears the given menu of all of its menu items.
 */
void CalcMgr::clearMenu(wxMenu & menu)
{
  // By position, not wxMenuItemList::Node, which an STL-based wx lacks.
  while (menu.GetMenuItemCount() > 0) {
    wxMenuItem *item = menu.FindItemByPosition(0);
    if (item->GetSubMenu()) clearMenu(*item->GetSubMenu());
    menu.Delete(item);
  }
}


/**
 * Debug util: Dump clipboard content
 */
void CalcMgr::dumpClipboard()
{
  cerr << "Clipboard size: " << p_clipboard.size() << endl;
  
  vector<EcceURL>::iterator itor = p_clipboard.begin();
  for (; itor != p_clipboard.end(); itor++) {
    cerr << "\t" << itor->toString() << endl;
  }
}


/**
 * Check if the string is a valid name.
 * Rules here may be changed if there are better reasons.
 */
bool CalcMgr::isValidName(const string& name)
{
  for (int i=0; i<name.size(); i++) {
    char ch = name[i];
    if (!(ch == '.' || ch == '_' ||
          (ch >= 'a' && ch <= 'z') ||
          (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9'))) {
      return false;
    }
  }
  return true;
}


/**
 * @todo will need this function to provide info about whether the
 * node can be moved away from current position.
 */
bool CalcMgr::checkMovable(WxResourceTreeItemData * node)
{
  return true;
}


/**
 * Invoke tool application by sending message.
 */
// Preferences > Advanced "Separate Solvate window" (ECCE_SOLVATE_WINDOW=1).
static bool solvateWindowWanted()
{
  const char *v = getenv("ECCE_SOLVATE_WINDOW");
  return v && string(v) == "1";
}

void CalcMgr::startApp(const string& appIn, int force, const string& url,
                       const string& codename, int debug, const string& action)
{
  // The Solvate window is retired (#1118): Build > Solvate does its job.
  if (appIn == "SolvationEditor" && !solvateWindowWanted()) {
    startApp("Builder", force, url, codename, debug);
    return;
  }
  // The Basis Set button and menu open the editor at its basis panel.
  string app = appIn;
  if (app == BASISTOOL) {
    if (url.empty()) return;
    app = CALCED;
  }
  bool basisPanel = appIn == BASISTOOL;
  if (app == "CalculationEditor" && !url.empty()) {
    Resource *step = EDSIFactory::getResource(EcceURL(url));
    if (step && !step->getProp(VDoc::getEcceNamespace() + ":recipe.step").empty()
        && !WorkflowSteps::isLaunched(step)) {
      // The field step's orbitals must be attached before the editor saves
      // the deck, or the deck has no MORead.
      if (Session *fw = dynamic_cast<Session*>(
              EDSIFactory::getResource(step->getURL().getParent())))
        for (Session::Link *l : fw->getLinks())
          if (l->linkType == Session::INPUT_PROVIDER && l->target == step &&
              l->linkName == "orbitals")
            WorkflowSteps::attachFieldOrbitals(step, l->source);
      ChemistryTask *task = dynamic_cast<ChemistryTask*>(step);
      Fragment own;
      // An inherited thumbnail is not the editor's chemical system. Store
      // the completed source before opening, but preserve an edited structure.
      if (task && (!task->getFragment(own, false) || own.numAtoms() == 0)) {
        Session *wf = dynamic_cast<Session*>(
            EDSIFactory::getResource(step->getURL().getParent()));
        if (wf) {
          vector<Resource*> ready = WorkflowSteps::readySteps(wf);
          for (Resource *member : ready)
            if (member->getURL() == step->getURL()) {
              // Not prepared: the editor writes the deck, and a deck
              // written here would carry default theory and chemistry.
              WorkflowSteps::refreshFromSources(wf, member, false);
              break;
            }
        }
      }
    }
  }
  //  cerr << "\nInvoke " << app << " with url " << url << endl;
  // Send the start app request to gateway:
  Target gateway(GATEWAY, "");

  // Test hook: report the launch and, with ..._NOLAUNCH, do not send it.
  if (getenv("ECCE_TEST_ORGANIZER")) {
    cerr << "ECCE_TEST_ORGANIZER: startApp " << app << " force=" << force
         << " url=" << url << endl;
    if (getenv("ECCE_TEST_ORGANIZER_NOLAUNCH")) return;
  }

  // Busy cursor, status line and the slow-start window; a second request
  // for the same tool and calculation while it starts is not sent.
  {
    // Under the name of the tool that opens (the Viewer for a Builder asked
    // for on a run calculation): its up notice carries that name.
    const string opens = InProcessTools::toolFor(app, url);
    ResourceTool *t = ResourceDescriptor::getResourceDescriptor().getTool(opens);
    string label = t && !t->getLabel().empty() ? t->getLabel() : opens;
    if (!p_toolStartup->begin(opens, label, url, force != 0)) return;
  }

  JMSMessage *msg = newMessage();
  msg->addProperty("action","start");
  publish("ecce_activity",*msg);
  delete msg;

  msg = newMessage(gateway);
  msg->addProperty("appname",app);
  msg->addIntProperty("forcenew",force);
  msg->addProperty("calcurl",url);
  if (basisPanel) msg->addProperty("actiontopic", "basis");
  else if (!action.empty()) msg->addProperty("actiontopic", action);
  if (codename != "") {
    msg->addProperty("codename", codename);
    msg->addIntProperty("debug",debug);
  }
  // ECCE_ONE_PROCESS (#983): Builder and Calculation Editor open as
  // windows of this process; other tools still go to the gateway.
  if (!InProcessTools::open(*msg))
    publish("ecce_get_app",*msg);
  delete msg;
}


// With tabs the editor's Launch panel replaces the Launcher tab for one
// calculation; without them the editor has no panel to show.
void CalcMgr::startLaunchButton(const string& url)
{
  if (!url.empty() && ToolTabs::enabled() && InProcessTools::handles(CALCED))
    startApp(CALCED, 0, url, "", 0, "launch");
  else
    startApp(LAUNCHER, 0, url);
}


void CalcMgr::openStructureFiles(const std::vector<wxString>& paths)
{
  for (const wxString& p : paths) {
    wxString path = p;
    path.Replace("\\", "/");
    // file:///C:/dir as on Windows elsewhere; '%', '#' and '?' escaped
    // (EcceURL undoes exactly those).
    path.Replace("%", "%25");
    path.Replace("#", "%23");
    path.Replace("?", "%3F");
    if (path.empty() || path[0] != '/') path = "/" + path;
    startApp("Builder", 1, "file://" + string(path.utf8_str().data()));
  }
}


/**
 * The tool's window is up: ends the start feedback.  The one place for it;
 * the tab code of one-process mode calls this when a tab appears.
 */
void CalcMgr::toolUp(const string& app, const string& url)
{
  if (p_toolStartup) p_toolStartup->up(app, url);
}


void CalcMgr::toolAlive(const string& app, const string& url, bool alive)
{
  if (p_toolStartup) p_toolStartup->sign(app, url, alive);
}


/**
 * Gets existing text property from selected url and sends to editing session.
 * It's used for annotations but could be used for any property the user might
 * edit as text.
 * The property name and url are combined to form a key that is then used when 
 * the callback that signals the editing is done is invoked.
 */
void CalcMgr::startPropertyEdit(const string& property)
{
  WxResourceTreeItemData * itemData = 0;
  if (getSelection()) {
    itemData = findNode(p_currentSelection[0], false, true);
  }
  else {
    // @todo Do we allow tools invoke in multi selection mode?
  }

  if (itemData != 0) {
    string text = itemData->getResource()->
      getProp(VDoc::getEcceNamespace() + ":" + property);
    EcceURL url = itemData->getUrl();
    WxEditSessionMgr sessionMgr;
    bool readonly = false;
    string id = property + "@" + url.toString();
    sessionMgr.edit(text, id, this, readonly, url.toString());
  }
}


/**
 * Tell the world a property has change?
 */
void CalcMgr::notifyProperty(const string& url, const string& name,
                             const string& value) const
{
  JMSMessage *msg = newMessage();
  msg->addProperty("url",url);
  msg->addProperty("name",name);
  msg->addProperty("value",value);
  publish("ecce_url_property",*msg);
  delete msg;
}


/**
 * Tell listeners that an object has been created.
 */
void CalcMgr::notifyCreate(const string& newurl) const
{
  JMSMessage *msg = newMessage();
  msg->addProperty("url",newurl);
  publish("ecce_url_created",*msg);
  delete msg;
}


/**
 * Tell listeners that an object has been removed.
 */
void CalcMgr::notifyRemove(const string& url,
                           const string& contentType) const
{
  JMSMessage *msg = newMessage();
  msg->addProperty("url",url);
  msg->addProperty("contenttype",contentType);
  publish("ecce_url_removed",*msg);
  delete msg;
}


/**
 * Tell listerners that an object has been renamed.
 */
void CalcMgr::notifyRename(const string& oldurl, const string& newurl,
                           const string& contentType) const
{
  JMSMessage *msg = newMessage();
  msg->addProperty("oldurl",oldurl);
  msg->addProperty("newurl",newurl);
  msg->addProperty("contenttype",contentType);
  publish("ecce_url_renamed",*msg);
  delete msg;
}


//##############################################################################
//#################### BEGIN RUN MANAGEMENT CALLBACKS ##########################
//##############################################################################

/**
 * Run management CCB.
 */
void CalcMgr::tailOutputFile()
{
  getSelection();
  // A copy: each one handles events while it connects.
  const vector<EcceURL> urls = p_currentSelection;
  wxWeakRef<CalcMgr> here(this);
  for (size_t i = 0; here && i < urls.size(); i++)
    if (WxResourceTreeItemData *node = findNode(urls[i], false, true))
      tailOutputFile(node);
}


/**
 * Run management CCB.
 */
void CalcMgr::shellInRunDir()
{
  getSelection();
  // A copy: each one handles events while it logs in.
  const vector<EcceURL> urls = p_currentSelection;
  for (size_t i = 0; i < urls.size(); i++)
    if (WxResourceTreeItemData *node = findNode(urls[i], false, true))
      if (!shellInRunDir(node)) return;
}


/**
 * Run management CCB.
 */
void CalcMgr::manageFiles()
{
  getSelection();
  vector<EcceURL>::iterator itor = p_currentSelection.begin();
  for (; itor != p_currentSelection.end(); itor++) {
    manageFiles(findNode(*itor, false, true));
  }
}


/**
 * Run management CCB.
 */
void CalcMgr::terminateCalc()
{
  bool doit = true;

  // get the selected tree or panel item(s), remember how many selected
  bool single = getSelection();

  string msg = "Are you sure you want to terminate ";
  msg += single ? "this job?" : "these jobs?";

  ewxMessageDialog msgDlg(this, msg, "Terminate?", 
                          wxOK | wxCANCEL | wxICON_QUESTION, 
                          wxDefaultPosition);

  if(askOrAnswer(msgDlg) == wxID_CANCEL)
      {
        doit = false;
      }

  if (doit) {
    // A copy: each terminate handles events while it waits.
    const vector<EcceURL> urls = p_currentSelection;
    bool cancelled = false;
    wxWeakRef<CalcMgr> here(this);
    for (size_t i = 0; i < urls.size() && !cancelled; i++) {
      terminateCalc(findNode(urls[i], false, true), &cancelled);
      if (!here) return;
      updateUrl(urls[i]);
    }
  }
}


/**
 * Run management CCB.
 * Only allows single selection.
 */
void CalcMgr::checkJobOnMachine()
{
  if (getSelection())
    checkJobOnMachine(findNode(p_currentSelection[0], false, true));
  else
    setMessage("Multiple selections not allowed for the machine check.");
}


/**
 * Run management CCB.
 * Only allows single selection.
 */
void CalcMgr::checkJob()
{
  // get the selected tree or panel item(s), remember how many selected
  bool single = getSelection();

  if (single) {
    checkJob(findNode(p_currentSelection[0], false, true));
  } else {
    setMessage("Multiple selections not allowed for job monitoring check.");
  }
}


/**
 * RunManagement CCB reconnect job.
 */
void CalcMgr::reconnectJob()
{
  getSelection();
  // A copy: each one handles events while it waits.
  const vector<EcceURL> urls = p_currentSelection;
  wxWeakRef<CalcMgr> here(this);
  for (size_t i = 0; i < urls.size(); i++) {
    WxResourceTreeItemData *node = findNode(urls[i], false, true);
    if (!node) continue;
    reconnectJob(node);
    if (!here) return;
    updateUrl(urls[i]);
  }
}


// wxID_YES the structure it started from, wxID_NO the last one, wxID_CANCEL.
int CalcMgr::askWhichStructure(const string& name)
{
  if (!p_dlgAnswer.empty())
    return p_dlgAnswer == "cancel" ? wxID_CANCEL : p_dlgAnswer == "last" ? wxID_NO : wxID_YES;
  wxMessageDialog ask(this, wxString::Format(_("Which structure should the copy of %s have?"),
                                             wxString::FromUTF8(name.c_str())),
                      _("Duplicate"), wxYES_NO | wxCANCEL | wxYES_DEFAULT | wxICON_QUESTION);
  ask.SetExtendedMessage(_("The calculation changed the geometry. The copy can have the "
                           "structure it started from, or the last geometry it reached."));
  ask.SetYesNoCancelLabels(_("Starting Structure"), _("Last Geometry"), _("Cancel"));
  return ask.ShowModal();
}


int CalcMgr::askOrAnswer(wxDialog& dlg)
{
  if (p_dlgAnswer.empty()) return dlg.ShowModal();
  return p_dlgAnswer == "cancel" ? wxID_CANCEL : wxID_OK;
}


string CalcMgr::runCalcAction(const string& action, const string& url,
                              const string& answer)
{
  WxResourceTreeItemData *node = findNode(EcceURL(url), true, true);
  if (!node) return "not in the tree";
  p_treeCtrl->SelectItem(node->GetId());
  for (int i = 0; i < 5; i++) wxYield();
  p_dlgAnswer = answer;
  wxCommandEvent ev;
  string out = "ok";
  if (action == "duplicate") OnDuplicateClick(ev);
  else if (action == "duplicate-last") OnDuplicate2Click(ev);
  else if (action == "duplicate-orbitals") OnDuplicate3Click(ev);
  else if (action == "rerun") resetForRerun();
  else if (action == "terminate") {
    wxWeakRef<CalcMgr> here(this);
    terminateCalc();
    if (!here) return WINDOW_GONE;
  }
  else out = "unknown action " + action;
  p_dlgAnswer.clear();
  if (out == "ok" && action.compare(0, 9, "duplicate") == 0) {
    // The copy is the new selection; it opens in its own editor tab.
    if (getSelection() && p_currentSelection[0].toString() != url) {
      out = p_currentSelection[0].toString();
      startApp(CALCED, 0, out);
    } else {
      out = "no copy was made";
    }
  } else if (out == "ok" && answer == "cancel") {
    out = "cancelled";
  }
  return out;
}


/**
 * Run management CCB.
 */
void CalcMgr::resetForRerun()
{
  // Imported results are often the only copy and a reset deletes them, so
  // those calculations are skipped, with a message saying why.
  bool single = getSelection();
  vector<EcceURL> selections, skipped;
  for (vector<EcceURL>::iterator itor = p_currentSelection.begin();
       itor != p_currentSelection.end(); itor++) {
    WxResourceTreeItemData *item = findNode(*itor, false, true);
    TaskJob *task = item ? dynamic_cast<TaskJob*>(item->getResource()) : 0;
    if (task && task->getState() == ResourceDescriptor::STATE_LOADED)
      skipped.push_back(*itor);
    else
      selections.push_back(*itor);
  }

  if (!skipped.empty()) {
    char buf[64];
    string msg = "Imported results cannot be reset, because that would "
                 "delete them. Use Edit > Duplicate (also in "
                 "the right-click menu) to run "
                 "the calculation again.";
    if (!selections.empty()) {
      snprintf(buf, sizeof(buf), " %d imported calculation%s skipped.",
               (int)skipped.size(), skipped.size() == 1 ? " was" : "s were");
      msg += buf;
    }
    if (getenv("ECCE_TEST_RESETIMPORTED")) {
      fprintf(stderr, "ECCE_TEST_RESETIMPORTED: refused %d: %s\n",
              (int)skipped.size(), msg.c_str());
    } else {
      ewxMessageDialog dlg(this, msg, "Reset not allowed",
                           wxOK|wxICON_INFORMATION, wxDefaultPosition);
      dlg.ShowModal();
    }
  }
  if (selections.empty()) return;

  bool doit = true;
  if (ownMenuBar()->IsChecked(wxID_CONFIRM_RESET)) {
    single = selections.size() == 1;
  
    string msg = "Resetting to rerun ";
    msg += single ? "this calculation " : "these calculations ";
    msg += "will remove all existing output properties and change the ";
    msg += single ? "state " : "states ";
    msg += "to ready, so that the ";
    msg += single ? "job can " : "jobs can ";
    msg += "be rerun from the start.\n\n";
    string kept;
    for (const EcceURL& u : selections) {
      WxResourceTreeItemData *item = findNode(u, false, true);
      const string one = item ? UmbrellaWindows::keptByReset(
                                    dynamic_cast<TaskJob*>(item->getResource())) : string();
      if (!one.empty()) kept += one + "\n\n";
    }
    if (single && !kept.empty())
      msg = "Resetting to rerun this calculation will change the state to ready.\n\n";
    msg += kept + "Continue?";

    string title = "Reset ";
    title += single ? "Calculation?" : "Calculations?";

    ewxMessageDialog msgDlg(this, msg, title, wxOK | wxCANCEL | wxICON_QUESTION,
                            wxDefaultPosition);

    if (askOrAnswer(msgDlg) == wxID_CANCEL) {
      doit = false;
    }
  }

  if (doit) {
    vector<EcceURL>::iterator itor = selections.begin();
    for (; itor != selections.end(); itor++) {
      resetForRerun(findNode(*itor, false, true));
    }
  }
}


/**
 * Run management CCB.
 */
void CalcMgr::resetForRestart()
{
  bool doit = true;
  
  if (ownMenuBar()->IsChecked(wxID_CONFIRM_RESET)) {
    // get the selected tree or panel item(s), remember how many selected
    bool single = getSelection();

    string msg = "Resetting for restart will change the ";
    msg += single ? "state " : "states ";
    msg += "for ";
    msg += single ? "this calculation ": "these calculations ";
    msg += "back to ready allowing you to edit the input ";
    msg += single ? "file " : "files ";
    msg += "and specify any directives needed to restart the ";
    msg += single ? "job from where it " : "jobs from where they ";
    msg += "left off.  ";
    msg += "Existing properties will be retained and new output will be "
           "appended to the existing properties.  Continue?";

    ewxMessageDialog msgDlg(this, msg, "Reset?", wxOK|wxCANCEL|wxICON_QUESTION,
                            wxDefaultPosition);
    if (msgDlg.ShowModal() == wxID_CANCEL) {
      doit = false;
    }
  }

  if (doit) {
    vector<EcceURL>::iterator itor = p_currentSelection.begin();
    for (; itor != p_currentSelection.end(); itor++) {
      resetForRestart(findNode(*itor, false, true));
    }
  }
}


/**
 * Run managment CCB.
 */
void CalcMgr::resetCompleted()
{
  bool doit = true;

  if (ownMenuBar()->IsChecked(wxID_CONFIRM_RESET)) {
    // get the selected tree or panel item(s), remember how many selected
    bool single = getSelection();

    string msg = "Are you sure you want to change the ";
    msg += single ? "state " : "states ";
    msg += "for ";
    msg += single ? "this calculation " : "these calculations ";
    msg += "to completed?";

    ewxMessageDialog msgDlg(this, msg, "Reset?", wxOK|wxCANCEL|wxICON_QUESTION,
                            wxDefaultPosition);
    if (msgDlg.ShowModal() == wxID_CANCEL) {
      doit = false;
    }
  }

  if (doit) {
    vector<EcceURL>::iterator itor = p_currentSelection.begin();
    for (; itor != p_currentSelection.end(); itor++) {
      resetCompleted(findNode(*itor, false, true));
    }
  }
}


/**
 * Run managment CCB.
 */
void CalcMgr::forceFail()
{
  bool doit = true;

  if (ownMenuBar()->IsChecked(wxID_CONFIRM_RESET)) {
    // get the selected tree or panel item(s), remember how many selected
    bool single = getSelection();

    string msg = "Are you sure you want to force ";
    msg += single ? "this calculation " : "these calculations ";
    msg += "to a failed state?";

    ewxMessageDialog msgDlg(this, msg, "Reset?", wxOK|wxCANCEL|wxICON_QUESTION,
                            wxDefaultPosition);
    if (msgDlg.ShowModal() == wxID_CANCEL) {
      doit = false;
    }
  }

  if (doit) {
    getSelection();
    vector<EcceURL>::iterator itor = p_currentSelection.begin();
    for (; itor != p_currentSelection.end(); itor++) {
      forceFail(findNode(*itor, false, true));
    }
  }
}


/**
 * Run managment CCB.
 */
void CalcMgr::resetIncomplete()
{
  bool doit = true;

  if (ownMenuBar()->IsChecked(wxID_CONFIRM_RESET)) {
    // get the selected tree or panel item(s), remember how many selected
    bool single = getSelection();

    string msg = "Are you sure you want to change the ";
    msg += single ? "state " : "states ";
    msg += "for ";
    msg += single ? "this calculation " : "these calculations ";
    msg += "to incomplete?";

    ewxMessageDialog msgDlg(this, msg, "Reset?", wxOK|wxCANCEL|wxICON_QUESTION,
                            wxDefaultPosition);
    if (msgDlg.ShowModal() == wxID_CANCEL) {
      doit = false;
    }
  }

  if (doit) {
    getSelection();
    vector<EcceURL>::iterator itor = p_currentSelection.begin();
    for (; itor != p_currentSelection.end(); itor++) {
      resetIncomplete(findNode(*itor, false, true));
    }
  }
}


/**
 * Run managment CCB.
 */
void CalcMgr::resetImported()
{
  bool doit = true;

  if (ownMenuBar()->IsChecked(wxID_CONFIRM_RESET)) {
    // get the selected tree or panel item(s), remember how many selected
    bool single = getSelection();

    string msg = "Are you sure you want to change the ";
    msg += single ? "state " : "states ";
    msg += "for ";
    msg += single ? "this calculation " : "these calculations ";
    msg += "to imported?";

    ewxMessageDialog msgDlg(this, msg, "Reset?", wxOK|wxCANCEL|wxICON_QUESTION,
                            wxDefaultPosition);
    if (msgDlg.ShowModal() == wxID_CANCEL) {
      doit = false;
    }
  }

  if (doit) {
    getSelection();
    vector<EcceURL>::iterator itor = p_currentSelection.begin();
    for (; itor != p_currentSelection.end(); itor++) {
      resetImported(findNode(*itor, false, true));
    }
  }
}


/**
 * Run managment CCB.
 */
void CalcMgr::resetKilled()
{
  bool doit = true;

  if (ownMenuBar()->IsChecked(wxID_CONFIRM_RESET)) {
    // get the selected tree or panel item(s), remember how many selected
    bool single = getSelection();

    string msg = "Are you sure you want to change the ";
    msg += single ? "state " : "states ";
    msg += "for ";
    msg += single ? "this calculation " : "these calculations ";
    msg += "to killed?";

    ewxMessageDialog msgDlg(this, msg, "Reset?", wxOK|wxCANCEL|wxICON_QUESTION,
                            wxDefaultPosition);
    if (msgDlg.ShowModal() == wxID_CANCEL) {
      doit = false;
    }
  }

  if (doit) {
    getSelection();
    vector<EcceURL>::iterator itor = p_currentSelection.begin();
    for (; itor != p_currentSelection.end(); itor++) {
      resetKilled(findNode(*itor, false, true));
    }
  }
}


/**
 * Run managment CCB.
 */
void CalcMgr::markReviewed()
{
  getSelection();
  vector<EcceURL>::iterator itor = p_currentSelection.begin();
  for (; itor != p_currentSelection.end(); itor++) {
    markReviewed(findNode(*itor, false, true));
    updateUrl(*itor);
  }
}


/**
 * Run managment CCB.
 */
void CalcMgr::markUnreviewed()
{
  getSelection();
  vector<EcceURL>::iterator itor = p_currentSelection.begin();
  for (; itor != p_currentSelection.end(); itor++) {
    markUnreviewed(findNode(*itor, false, true));
    updateUrl(*itor);
  }
}


/**
 * Run managment CCB.
 */
void CalcMgr::cleanRunDir()
{
  getSelection();
  // A copy: each one handles events while it waits.
  const vector<EcceURL> urls = p_currentSelection;
  bool cancelled = false;
  wxWeakRef<CalcMgr> here(this);
  for (size_t i = 0; i < urls.size() && !cancelled; i++) {
    cleanRunDir(findNode(urls[i], false, true), &cancelled);
    if (!here) return;
    updateUrl(urls[i]);
  }
}


/**
 * Run managment CCB.
 */
void CalcMgr::viewRunLog()
{
  getSelection();
  vector<EcceURL>::iterator itor = p_currentSelection.begin();
  for (; itor != p_currentSelection.end(); itor++) {
    viewRunLog(findNode(*itor, false, true));
  }
}


/**
 * Run managment CCB.
 */
void CalcMgr::viewOutputFile()
{
  getSelection();
  vector<EcceURL>::iterator itor = p_currentSelection.begin();
  for (; itor != p_currentSelection.end(); itor++) {
    viewOutputFile(findNode(*itor, false, true));
  }
}


/**
 * Run management CCB.
 */
void CalcMgr::viewInputFile()
{
  getSelection();
  vector<EcceURL>::iterator itor = p_currentSelection.begin();
  for (; itor != p_currentSelection.end(); itor++) {
    viewInputFile(findNode(*itor, false, true));
  }
}

//##############################################################################
//################## END RUN MANAGEMENT CALLBACKS ##############################
//##############################################################################

//##############################################################################
//################## BEGIN RUN MANAGEMENT METHODS ##############################
//##############################################################################

/**
 * Follows the calculation's primary output file in a Tail window, over the
 * login ECCE already uses for the machine.  The TailInTerminal preference
 * (or ECCE_TAIL_TERMINAL=1) runs tail -f in the Terminal instead.
 *
 * @param itemData  the tree node containing the calculation to work on
 */
void CalcMgr::tailOutputFile(WxResourceTreeItemData *itemData)
{
  // Get TaskJob
  TaskJob *calc = dynamic_cast<TaskJob*>(itemData->getResource());
  NULLPOINTEREXCEPTION(calc,"Could not cast Resource to TaskJob.");

  const JCode *code = calc->application();
  if (!code || code->name() == "") {
    setMessage("No code information available.");
    return;
  }

  const Launchdata& launch = calc->launchdata();
  RefMachine* refMachine = RefMachine::refLookup(launch.machine);
  if (!refMachine) {
    // A job's persisted launch.machine can legitimately no longer match
    // any currently-registered machine (e.g. after a machine rename) --
    // refLookup() returns null by design in that case, not as a bug.
    // See RunMgmt::terminate() for the same pattern.
    setMessage("No job information available--machine \"" + launch.machine +
               "\" is not currently registered.");
    return;
  }

  Jobdata job = calc->jobdata();
  if (job.jobpath.empty()) {
    setMessage("No job information available.");
    return;
  }

  TypedFile tfile;
  calc->getDataFile(JCode::PRIMARY_OUTPUT, tfile);
  const string file = job.jobpath + "/" + tfile.name();
  string msg = openTail(calc->getName(), refMachine->fullname(),
                        launch.remoteShell, launch.user, file);
  if (msg != "" && msg != WINDOW_GONE) setMessage(msg, WxFeedback::ERROR);
}


/**
 * The Tail window for file on machine, or the Terminal when so configured.
 * Returns an error message, "" on success.
 */
string CalcMgr::openTail(string calcName, string machine, string shell,
                         string user, string file)
{
  bool inTerminal = false;
  const char *env = getenv("ECCE_TAIL_TERMINAL");
  if (env && *env) {
    inTerminal = string(env) != "0";
  } else {
    Preferences pref(PrefLabels::GLOBALPREFFILE);
    pref.getBool(PrefLabels::TAILINTERMINAL, inTerminal);
  }

  if (inTerminal) {
    setMessage("Starting a terminal with tail -f.  Use the "
               "window manager menu to exit.", WxFeedback::INFO);
    string cmd = "tail -f " + EcceShell::shellQuote(file);
    int status = 0;
    string msg = openTerminal(calcName, machine, shell, user, "", file, cmd,
                              status);
    if (msg != "" && status != -1) {
      setMessage(msg, WxFeedback::WARNING);
      return "";
    }
    return msg;
  }

  string error;
  followFile(calcName, machine, shell, user, file, error);
  return error;
}


/**
 * The Organizer's waits for a machine. False: this window is gone, and
 * nothing of it, nor a calculation, may be touched. problem: what the work
 * threw; shown here when the caller does not ask for it.
 */
bool CalcMgr::waitFor(const std::function<void(ReconnectSelected::Wait&)>& action,
                      string *problem)
{
  ReconnectSelected::Wait wait(this);
  if (!wait.run([&]() { action(wait); })) return false;
  if (problem) *problem = wait.problem;
  else if (!wait.problem.empty()) setMessage(wait.problem, WxFeedback::ERROR);
  return true;
}


/**
 * Connects off the GUI thread, then opens the Tail window; 0 with error set
 * when that failed or was cancelled.  The arguments are copies: what they
 * came from can be gone after the wait.
 */
WxTailWindow *CalcMgr::followFile(string calcName, string machine, string shell,
                                  string user, string file, string& error)
{
  const int lines = WxTailWindow::DEFAULT_LINES;
  RCommandLogin login;
  if (!TailSource::loginFor(machine, shell, user, login, error)) return 0;

  // Owned by the work too: after a Cancel it ends alone and logs out.
  struct Opening {
    TailSource source;
    string why;
    bool missing = false;
  };
  auto opening = std::make_shared<Opening>();
  bool started = false;
  string problem;
  if (!waitFor([&](ReconnectSelected::Wait& wait) {
        RCommand *conn = 0;
        if (!wait.login()(login, conn, error)) return;
        if (!wait.remote()("Opening the file on " + machine + "...",
                [opening, conn, file, lines]() {
                  return opening->source.start(conn, file, lines, opening->why,
                                               &opening->missing);
                }, started))
          error = "Cancelled while opening the file on " + machine;
        else if (!started)
          error = !opening->why.empty() ? opening->why
                                        : "Unable to follow the file on " + machine;
      }, &problem)) {
    error = WINDOW_GONE;
    return 0;
  }
  if (!problem.empty()) error += ": " + problem;
  if (!started) return 0;
  return WxTailWindow::open(this, calcName, file,
             std::shared_ptr<TailSource>(opening, &opening->source),
             opening->missing, lines);
}


/**
 * Opens a shell in the calculation run directory.
 *
 * @param itemData  the tree node containing the calculation to open the run
 *                  directory of
 */
bool CalcMgr::shellInRunDir(WxResourceTreeItemData *itemData)
{
  string appName, calcName, user, shell, pathBase, pathTail;
  
  // Get TaskJob
  TaskJob *calc = dynamic_cast<TaskJob*>(itemData->getResource());
  NULLPOINTEREXCEPTION(calc, "Could not cast Resource to TaskJob.");

  calcName = calc->getName();
  const Launchdata& launch = calc->launchdata();
  shell = launch.remoteShell;
  user = launch.user;

  RefMachine* refMachine = RefMachine::refLookup(launch.machine);
  if (!refMachine) {
    // See tailOutputFile()/RunMgmt::terminate() for why this is a real,
    // reachable case (e.g. a machine renamed after this job was launched)
    // and not just defensive padding.
    setMessage("Unable to open shell--machine \"" + launch.machine +
               "\" is not currently registered.");
    return true;
  }
  const string machine = refMachine->fullname();
  delete refMachine;

  pathBase = launch.rundir;

  Jobdata job = calc->jobdata();
  pathTail = job.jobpath;
  if (!pathTail.empty()) {
    int status = 0;
    string msg = openTerminal(calcName, machine, shell, user, pathBase,
                              pathTail, "", status);
    if (msg == WINDOW_GONE) return false;
    if (msg != "") {
      setMessage(msg, (status==-1) ? WxFeedback::ERROR : WxFeedback::WARNING);
    }
  } else {
    setMessage("No job information available.");
  }
  return true;
}


string CalcMgr::openTerminal(string title, string machine, string shell,
                             string user, string pathBase, string pathFull,
                             string cmd, int& status)
{
  status = -1;
  RefMachine* refMachine = RefMachine::refLookup(machine);
  if (!refMachine)
    return "Machine \"" + machine + "\" is not currently registered.";
  EcceShell::SshMachine m;
  m.host = refMachine->fullname();
  m.user = user;
  m.frontend = refMachine->frontendMachine();
  m.mshell = refMachine->shell();
  m.sourceFile = refMachine->sourceFile();
  delete refMachine;

  if (!RCommand::usesSsh(m.host, shell, user)) {
    // A local machine: no login to wait for.
    EcceShell eshell;
    string msg = cmd.empty()
        ? eshell.dirshell(title, machine, shell, user, "", pathBase, pathFull)
        : eshell.cmdshell(title, machine, shell, user, "", cmd, pathFull);
    status = eshell.lastStatus();
    return msg;
  }

  // The same login as dirshell's (TailSource::loginFor builds Tail's);
  // only the wait for it and for the checks leaves the window's thread.
  RCommandLogin login;
  string error;
  if (!TailSource::loginFor(machine, shell, user, login, error)) return error;
  // Owned by the work too: after a Cancel it ends alone.
  struct Opening {
    EcceShell eshell;
    string msg;
    int status = -1;
  };
  auto opening = std::make_shared<Opening>();
  bool done = false;
  string problem;
  if (!waitFor([&](ReconnectSelected::Wait& wait) {
        RCommand *conn = 0;
        if (!wait.login()(login, conn, error)) return;
        std::shared_ptr<RCommand> rcmd(conn);
        if (!rcmd->isOpen()) {
          error = rcmd->commError();
          return;
        }
        if (!wait.remote()("Opening a shell on " + m.host + "...",
                [opening, rcmd, m, pathBase, pathFull, title, cmd]() {
                  opening->msg = opening->eshell.sshTerminal(*rcmd, m,
                                     pathBase, pathFull, title, cmd);
                  opening->status = opening->eshell.lastStatus();
                  return true;
                }, done))
          error = "Cancelled while opening a shell on " + m.host;
      }, &problem))
    return WINDOW_GONE;
  if (!done) {
    if (error.empty()) error = "Unable to open a shell on " + m.host;
    if (!problem.empty()) error += ": " + problem;
    return error;
  }
  status = opening->status;
  return opening->msg;
}


/**
 * Opens a dialog in which the user can relocate files from the calculation 
 * directory to the server and vice versa.  Not currently implemented.
 *
 * @param itemData  tree node containing the calculation to manage the files of
 */
void CalcMgr::manageFiles(WxResourceTreeItemData *itemData)
{
  /*
    if (p_filelist == 0) {
    p_filelist = new FileList("Manage Files");
    p_filelist->initialize(getExplorer());
    }

    TNode *node = 0;
    XrtNodeAbstraction *treenode = 0;
    if (getFirstSelection(&treenode, &node)) {

    EcceURL url = node->getUrl();

    ICalculation *calc = 
    dynamic_cast<ICalculation*>(EDSIFactory::getResource(url));

    p_filelist->pupup(XtGrabNone, calc);
    }
  */
  setMessage("Not implemented in this version.");
}


/**
 * Kills the calculation resource in the given tree node.
 *
 * @param itemData  the tree node containing the calculation to terminate
 */
string CalcMgr::terminateCalc(WxResourceTreeItemData *itemData, bool *cancelled)
{
  if (cancelled) *cancelled = false;
  if (!itemData) return "the calculation is no longer there";
  // Get URL
  EcceURL url = itemData->getUrl();

  // Get TaskJob
  TaskJob *calc = dynamic_cast<TaskJob*>(itemData->getResource());
  NULLPOINTEREXCEPTION(calc, "Could not cast from Resource to TaskJob.");

  Jobdata const job = calc->jobdata();
  if (job.jobid.empty()) {
    // this must be an import so send kill message to jobstore
    JMSMessage *msg = newMessage();
    msg->addProperty("url", url.toString());
    publish("ecce_ejs_kill", *msg);
    delete msg;
    return "";
  }
  string msg, problem;
  if (!waitFor([&](ReconnectSelected::Wait& wait) {
        msg = RunMgmt::terminate(calc, wait.login(), wait.remote(), cancelled);
      }, &problem)) return WINDOW_GONE;
  if (!problem.empty())
    msg = msg.find("has been issued") != string::npos ? msg + "; " + problem
        : "Request to terminate job " + job.jobid + " not issued--" + problem;
  setMessage(msg, WxFeedback::INFO);
  return msg;
}


/**
 * Checks to see if the job monitoring is running.
 *
 * @param itemData  the tree node containing the job to check monitoring on
 */
void CalcMgr::checkJob(WxResourceTreeItemData *itemData)
{
  string message;
  if (checkSingleJob(itemData->getResource(), message)) {
    message = "Job monitoring running for " + itemData->getName();
    setMessage(message, WxFeedback::INFO);
  } else if (message != "") {
    setMessage(message, WxFeedback::WARNING);
  }
}


/**
 * Asks the compute machine, over ECCE's own login, whether the job's process
 * or queue job is still there and when its output was last written (#284).
 * Only reports: the job monitor (or Reconnect) still decides the state.
 */

void CalcMgr::checkJobOnMachine(WxResourceTreeItemData *itemData)
{
  TaskJob *calc = itemData ? dynamic_cast<TaskJob*>(itemData->getResource()) : 0;
  if (!calc) return;
  // The tree item can be gone once the login has answered or timed out (#780).
  const EcceURL url = itemData->getUrl();
  const string name = itemData->getName();
  vector<string> lines;
  if (!waitFor([&](ReconnectSelected::Wait& wait) {
        lines = RunMgmt::checkOnMachine(calc, wait.login(), wait.remote()).describe();
      })) return;
  time_t now = time(0);
  char at[32];
  strftime(at, sizeof at, "%H:%M", localtime(&now));
  lines.insert(lines.begin(), string("Checked at ") + at + ":");
  p_machineCheck[progressKey(url)] = lines;
  for (size_t i = 1; i < lines.size(); i++)
    setMessage(name + ": " + lines[i], WxFeedback::INFO);
  contactChanged(url);
}


/**
 * Session start (#208): catch up the calculations whose monitoring stopped
 * while ECCE was away, once per session.
 */
// The old job store holds the job's WaitingJobs lock for as long as it runs.
// A new store started before it is gone would meet its cleanup in the run
// directory, so wait for the lock to go (at most 15 s). The window can go
// in this wait: false then, and the caller has to look.
bool CalcMgr::stopOldMonitor(const EcceURL& url)
{
  const string key = url.toString();
  ReconnectSelected::DeferMessages defer;
  wxWeakRef<CalcMgr> here(this);
  bool noted = false;
  for (int i = 0; i < 150 && WaitingJobs::watched(key); i++) {
    if (i == 10 && !noted) {
      setMessage("Waiting for the previous monitor to stop...",
                 WxFeedback::INFO);
      noted = true;
    }
    wxYield();
    if (!here) return false;
    wxMilliSleep(100);
  }
  return !WaitingJobs::watched(key);
}


void CalcMgr::catchUpWaitingJobs()
{
  if (WaitingJobs::list().empty() ||
      !WaitingJobs::firstInSession(Ecce::sessionKey()))
    return;

  wxWeakRef<wxProgressDialog> progress;   // a child of the window
  bool cancelled = false;   // one Cancel leaves the rest waiting
  const wxString checking = "Checking calculations that finished or ran on "
                            "while ECCE was away...";
  vector<JobCatchUp::Result> results;
  if (!waitFor([&](ReconnectSelected::Wait& wait) {
    results = JobCatchUp::run([&](size_t done, size_t total) {
      if (!progress)
        progress = new ewxProgressDialog("ECCE", checking, (int)total, this,
                                         wxPD_AUTO_HIDE | wxPD_CAN_ABORT);
      wait.check();
      if (!cancelled && !progress->Update((int)done, checking)) cancelled = true;
      wait.check();
      return !cancelled;
    }, [&](const RCommandLogin& l, RCommand*& c, string& why) {
      if (cancelled) { why = "Cancelled while connecting to " + l.machine; return false; }
      return wait.login(progress.get(), &cancelled)(l, c, why);
    }, [&](const string& what, const std::function<bool()>& work, bool& res) {
      if (!cancelled && wait.remote(progress.get())(what, work, res))
        return true;
      cancelled = true;
      return false;
    }, [this](const string& url) {
      const string ref = url.compare(0, 7, "sftp://") == 0
          ? ServerList::sshRootOf(url) : ServerList::refOf(url);
      return !rememberedServer(ref) || !ServerList::loginFor(ref).empty();
    }, [](const string& url) {
      if (wxThread::IsMain()) {
        RCommand::applyDeferredPassCache();
        return AuthCache::getCache().pipeDataFor(vector<string>(1, url));
      }
      std::promise<string> answer;
      wxTheApp->CallAfter([url, &answer]() {
        string data;
        try {
          RCommand::applyDeferredPassCache();
          data = AuthCache::getCache().pipeDataFor(vector<string>(1, url));
        } catch (...) {}
        answer.set_value(data);
      });
      return answer.get_future().get();
    });
      })) return;
  if (progress) delete progress.get();

  for (size_t i = 0; i < results.size(); i++) {
    setMessage(results[i].message,
               results[i].ok ? WxFeedback::INFO : WxFeedback::WARNING);
    updateUrl(EcceURL(results[i].url));
  }
}


/**
 * Reconnect to the currently selected job.  I copied this from v3.x where it 
 * in turn had been copied from "Gary's original implementation."
 *
 * @param itemData  the tree node containing the resource job to reconnect to
 */
void CalcMgr::reconnectJob(WxResourceTreeItemData *itemData)
{
  // Get URL
  EcceURL url = itemData->getUrl();

  // Get PropertyTask from Resource
  PropertyTask *calc = dynamic_cast<PropertyTask*>(itemData->getResource());
  NULLPOINTEREXCEPTION(calc,"Could not cast from Resource to PropertyTask.")

  ResourceDescriptor::RUNSTATE state = calc->getState();
  string why = reconnectProblem(calc);
  if (!why.empty()) {
    p_reconnectNote = "not reconnected: " + why;
    setMessage("Not reconnected: " + why, WxFeedback::ERROR);
    return;
  }

  if (state >= ResourceDescriptor::STATE_COMPLETED) {
    ewxMessageDialog msgDlg(this, "Are you sure you want to re-parse output "
                            "from a calculation that is no longer running?",
                            "Re-parse Output?", 
                            wxCANCEL|wxOK|wxICON_QUESTION, wxDefaultPosition);
    if (msgDlg.ShowModal() == wxID_CANCEL)
      return;
  } else {
    JMSMessage *msg = newMessage();
    msg->addProperty("url",url.toString());
    publish("ecce_ejs_kill",*msg);
    delete msg;
    wxWeakRef<CalcMgr> here(this);
    const bool stopped = stopOldMonitor(url);
    if (!here) return;
    if (!stopped) {
      p_reconnectNote = "previous monitor still running";
      setMessage(p_reconnectNote, WxFeedback::ERROR);
      return;
    }
    // The wait handled events; the folder may have been read again.
    WxResourceTreeItemData *now = findNode(url, false, true);
    calc = now ? dynamic_cast<PropertyTask*>(now->getResource()) : 0;
    if (!calc) {
      p_reconnectNote = "not reconnected: the calculation is no longer there";
      setMessage(p_reconnectNote, WxFeedback::ERROR);
      return;
    }
  }

  string message;
  bool reconnected = false;
  if (!waitFor([&](ReconnectSelected::Wait& wait) {
    reconnected = JobCatchUp::reconnect(calc, message,
        wait.login(), wait.remote(), true, [](const string& url) {
          if (wxThread::IsMain()) {
            RCommand::applyDeferredPassCache();
            return AuthCache::getCache().pipeDataFor(vector<string>(1, url));
          }
          std::promise<string> answer;
          wxTheApp->CallAfter([url, &answer]() {
            string data;
            try {
              RCommand::applyDeferredPassCache();
              data = AuthCache::getCache().pipeDataFor(vector<string>(1, url));
            } catch (...) {}
            answer.set_value(data);
          });
          return answer.get_future().get();
        });
      })) return;
  if (reconnected) {
    p_reconnectNote = "reconnected: " + message;
    setMessage(message, WxFeedback::INFO);
    // The new monitor's own silence counts from now (#284).
    p_contact.erase(progressKey(url));
    p_machineCheck.erase(progressKey(url));

    // don't issue warning for submitted jobs because it would be silly
    if (state != ResourceDescriptor::STATE_SUBMITTED)
      setMessage("It may take several minutes for previous output to be "
                 "parsed.  You may want to close any Viewers for this "
                 "calculation and restart them later as they will be "
                 "extremely slow to respond to input.", WxFeedback::WARNING);
  } else {
    p_reconnectNote = "failed: " + message;
    setMessage(message, WxFeedback::ERROR);
  }
}


/**
 * Reset a calculation to rerun, copied from v3.x.  Output files are removed.
 * The state is reset to what was given or to something appropriate.
 *
 * @param itemData  the tree node containing the calculation to reset
 * @param tostate   defaults to STATE_ILLEGAL which causes the function to 
 *                  determine a correct state to be in
 */
bool CalcMgr::resetForRerun(WxResourceTreeItemData *itemData,
                            ResourceDescriptor::RUNSTATE tostate)
{
  TaskJob *task = dynamic_cast<TaskJob*>(itemData->getResource());
  string message;
  bool ret = false;
  if (task && task->canChangeState(message)) {
    string kept;
    if (UmbrellaWindows::resetKeeping(task, &ret, &kept)) {
      if (!kept.empty()) setMessage(kept);
    } else
      ret = task->resetForRerun(tostate);
    if (PropertyTask *props = dynamic_cast<PropertyTask*>(task))
      props->flushPropertyCache();
    if (!ret) {
      setMessage(task->messages());
    }
  }
  else {
    ewxMessageDialog dlg(this, message,
                         "Reset state not allowed!", wxOK|wxICON_EXCLAMATION,
                         wxDefaultPosition);
    dlg.ShowModal();
  }
  return ret;
}


/**
 * Reset the state to ready.  Also have to set the process flag to false.
 *
 * @param itemData  the tree node containing the calculation to reset
 */
bool CalcMgr::resetForRestart(WxResourceTreeItemData *itemData)
{
  TaskJob *job = dynamic_cast<TaskJob*>(itemData->getResource());
  string message;
  bool ret = false;
  if (job && job->canChangeState(message)) {
    ret = job->resetForRestart();
    if (!ret) {
      setMessage(job->messages());
    }
  }
  else {
    ewxMessageDialog dlg(this, message,
                         "Reset state not allowed!", wxOK|wxICON_EXCLAMATION,
                         wxDefaultPosition);
    dlg.ShowModal();
  }
  return ret;
}


/**
 * Change the calculation's state to completed.
 *
 * @param itemData  the tree node containing the calculation of which to change 
 *                  state to completed
 */
void CalcMgr::resetCompleted(WxResourceTreeItemData *itemData)
{
  setState(itemData, ResourceDescriptor::STATE_COMPLETED);
}


/**
 * Change the calculation's state to incomplete.
 *
 * @param itemData  the tree node containing the calculation of which to change 
 *                  state to incomplete
 */
void CalcMgr::resetIncomplete(WxResourceTreeItemData *itemData)
{
  setState(itemData, ResourceDescriptor::STATE_UNSUCCESSFUL);
}


/**
 * Change the calculation's state to imported.
 *
 * @param itemData  the tree node containing the calculation of which to change 
 *                  state to imported
 */
void CalcMgr::resetImported(WxResourceTreeItemData *itemData)
{
  setState(itemData, ResourceDescriptor::STATE_LOADED);
}


/**
 * Change the calculation's state to killed.
 *
 * @param itemData  the tree node containing the calculation of which to change 
 *                  state to killed
 */
void CalcMgr::resetKilled(WxResourceTreeItemData *itemData)
{
  setState(itemData, ResourceDescriptor::STATE_KILLED);
}


/**
 * Force the calculation's state to system error.
 *
 * @param itemData  the tree node containing the calculation of which to change 
 *                  state to incomplete
 */
void CalcMgr::forceFail(WxResourceTreeItemData *itemData)
{
  TaskJob *job = dynamic_cast<TaskJob*>(itemData->getResource());
  (void)job->setState(ResourceDescriptor::STATE_SYSTEM_FAILURE);
}


/**
 * Set the resource's reviewed status to true.  Sets reviewed date as well.
 *
 * @param itemData  the tree node containing the resource to mark as reviewed
 */
void CalcMgr::markReviewed(WxResourceTreeItemData *itemData)
{
  setReviewed(itemData, true);
}


/**
 * Set the resource's reviewed status to false.  Removes reviewed date as well.
 *
 * @param itemData  the tree node containing the resource to mark as unreviewed
 */
void CalcMgr::markUnreviewed(WxResourceTreeItemData *itemData)
{
  setReviewed(itemData, false);
}


/**
 * Removes files from the calculation's run directory.
 *
 * @param itemData  the tree node containing the calculation from which to 
 *                  remove its run directory files
 */
string CalcMgr::cleanRunDir(WxResourceTreeItemData *itemData, bool *cancelled)
{
  if (cancelled) *cancelled = false;
  if (!itemData) return "the calculation is no longer there";
  // Get TaskJob
  TaskJob *taskJob = dynamic_cast<TaskJob*>(itemData->getResource());
  NULLPOINTEREXCEPTION(taskJob, "Unable to cast from Resource to TaskJob.");

  string msg, problem;
  if (!waitFor([&](ReconnectSelected::Wait& wait) {
        msg = RunMgmt::cleanServerDirs(taskJob, wait.login(), wait.remote(), cancelled);
      }, &problem)) return WINDOW_GONE;
  if (!problem.empty()) msg = "Run directory not removed: " + problem;
  if (msg != "") {
    setMessage(msg, WxFeedback::INFO);
  }
  return msg;
}


/**
 * Opens a shell and displays the log of the calculation's execution.
 *
 * @param itemData  the tree node containing the calculation of which to display
 *                  its execution log
 */
void CalcMgr::viewRunLog(WxResourceTreeItemData *itemData)
{
  try {
    // Get URL
    EcceURL url = itemData->getUrl();

    // Get vdoc
    VDoc *vdoc = EDSIFactory::getVdoc(url);

    if (vdoc != 0) {
      EcceURL runlogURL = vdoc->getOutput(vdoc->getRunLogName());
      EDSI *edsi = EDSIFactory::getEDSI(runlogURL);
      ostrstream os;
      if (edsi->getDataSet(os)) {
        //        os << ends;
        WxEditSessionMgr sessionMgr;
        sessionMgr.edit(os.str(), "testing", this, true, 
                        runlogURL.toString());
      } else {
        setMessage("No run log available for the selected calculation.");
      }
      delete edsi;
      delete vdoc;
    } else {
      setMessage("Could not retrieve calculation object.");
    }
  } catch (EcceException& ex) {
    setMessage(ex.what());
  }
}


/**
 * Opens a shell and displays the data of the calculation's execution.
 *
 * @param itemData  the tree node containing the calculation of which to display
 *                  its data file
 */
void CalcMgr::viewOutputFile(WxResourceTreeItemData *itemData)
{
  try {
    // Get TaskJob
    TaskJob *calc = dynamic_cast<TaskJob*>(itemData->getResource());
    NULLPOINTEREXCEPTION(calc,"Unable to cast from Resource to TaskJob.");

    istream* is = calc->getDataFile(JCode::PRIMARY_OUTPUT);
    if (is) {
      string text;
      StringConverter::streamToText(*is, text);
      delete is;
      
      WxEditSessionMgr sessionMgr;
      sessionMgr.edit(text, "testing", this, true, "Calculation Output");
    } else {
      setMessage("Output file for calculation not found.", WxFeedback::WARNING);
    }
  } catch (EcceException& ex) {
    setMessage(ex.what());
  }
}


/**
 * Opens a shell and displays the data of the calculation's input file.
 *
 * @param itemData  the tree node containing the calculation of which to display
 *                  its input file
 */
void CalcMgr::viewInputFile(WxResourceTreeItemData *itemData)
{
  try {
    // Get TaskJob
    TaskJob *calc = dynamic_cast<TaskJob*>(itemData->getResource());
    NULLPOINTEREXCEPTION(calc,"Unable to cast from Resource to TaskJob.");

    istream* is = calc->getDataFile(JCode::PRIMARY_INPUT);
    if (is) {
      string text;
      StringConverter::streamToText(*is, text);
      delete is;
      
      WxEditSessionMgr sessionMgr;
      sessionMgr.edit(text, "testing", this, true, "Calculation Input");
    } else {
      setMessage("Input file for calculation not found.", WxFeedback::WARNING);
    }
  } catch (EcceException& ex) {
    setMessage(ex.what());
  }
}

//##############################################################################
//################## END RUN MANAGEMENT METHODS ################################
//##############################################################################

//##############################################################################
//#################### BEGIN RUN MANAGEMENT HELPER METHODS #####################
//##############################################################################

/**
 * Sets the given task's state to that given.  Returns true if successful.
 *
 * @param node  the tree node of which to set the state of its calculation
 * @state       the state to set the calculation to
 * @return      if all properties save to DAV correctly, then true
 */
bool CalcMgr::setState(WxResourceTreeItemData *node, 
                       ResourceDescriptor::RUNSTATE state)
{
  TaskJob *job = dynamic_cast<TaskJob*>(node->getResource());
  string message;
  bool ret = false;
  if (job && job->canChangeState(message)) {
    ret = job->setState(state);
    if (!ret)
      setMessage(job->messages());
  }
  else {
    ewxMessageDialog dlg(this, message,
                         "Reset state not allowed!", wxOK|wxICON_EXCLAMATION,
                         wxDefaultPosition);
    dlg.ShowModal();
  }
  return ret;
}


/**
 * Set the reviewed flag of the current selection.
 *
 * @param itemData  the tree node containing the calculation to mark
 * @param flag      if true, sets as reviewed and sets reviewed date as well
 *                  if false, sets as unreviewed and removes reviewed date
 * @return          if all props set successfully, return true
 */
bool CalcMgr::setReviewed(WxResourceTreeItemData* itemData, bool flag)
{
  Resource *resource = itemData->getResource();

  return resource->setReviewed(flag);
}


/**
 * Check job monitoring status of given node's children.
 * Used in conjunction with the run management task of the same name, or 
 * when selecting a new node.
 *
 * @param node  the tree node of which to check if job monitoring is running
 * @return       0 indicates job monitoring is working for all running jobs
 *              >0 indicates job monitoring has failed for n jobs
 */
void CalcMgr::checkNodeJobs(WxResourceTreeItemData *node)
{
  static char *doJobChecks = getenv("ECCE_JOB_CHECK");

  // Here is some special failsafe code to check if jobstore is
  // running or if we have a hanging calc state.
  // NOTE: Might want to pull in jobStoreRunning code so we use
  // only one RCommand connection.
  if (node && doJobChecks) {
    vector<Resource*> * children = node->getResource()->getChildren();
    if (children == 0 || children->size() == 0) {
      p_treeCtrl->loadChildren(node);
      children = node->getResource()->getChildren();
    }
    // Null when the data server cannot list the collection.
    int numNodes = children ? (int)children->size() : 0;

    string message;
    for (int idx = 0; idx < numNodes; idx++) {
      (void)checkSingleJob((*children)[idx], message);
    }
  }
}


bool CalcMgr::checkSingleJob(Resource *resource, string& message)
{
  int ret = true;
  message = "";

  string statestr = resource->getProp(VDoc::getEcceNamespace() + ":state");

  ResourceDescriptor::RUNSTATE state = 
    ResourceUtils::stringToState(statestr);
  if (state == ResourceDescriptor::STATE_SUBMITTED ||
      state == ResourceDescriptor::STATE_RUNNING) {
    string hostname = Host().host_name();
    string jobid = resource->getProp(VDoc::getEcceNamespace() + ":job_jobid");
    string jobstoreclient = resource->getProp(VDoc::getEcceNamespace() +
                                              ":job_clienthost");

    if (!jobstoreclient.empty() && hostname == jobstoreclient) {
      string launchMachine = resource->getProp(VDoc::getEcceNamespace() +
                       ":launch_machine");
      RefMachine* refMachine = RefMachine::refLookup(launchMachine);

      if (refMachine != (RefMachine*)0) {
        bool singleFlag = refMachine->singleConnect() ||
                       (refMachine->frontendMachine()!="" &&
                        (refMachine->frontendBypass()=="" ||
                        !RCommand::isSameDomain(refMachine->frontendBypass())));

        if (!singleFlag) {
          if (!jobid.empty() && !RunMgmt::jobStoreRunning(jobid)) {
            ret = false;

            string msg = "Job monitoring process for ";
            msg += resource->getURL().toString();
            msg += " is no longer running; the job may still be running "
                   "or finished, and is caught up by Reconnect or at the "
                   "next session start.";
            setMessage(msg, WxFeedback::WARNING);

            // Losing the monitor says nothing about the job itself (#208).
            TaskJob *calc = dynamic_cast<TaskJob*>(resource);
            NULLPOINTEREXCEPTION(calc,
                                 "Unable to cast from Resource to TaskJob.");
            WaitingJobs::add(resource->getURL().toString());
            calc->setState(ResourceDescriptor::STATE_WAITING);
            updateUrl(resource->getURL());

          }
        } else {
          ret = false;
          message = "Can't check monitoring--job launched to " +
                   launchMachine + " which requires a single remote connection";
        }
      }
    } else if (!jobstoreclient.empty() && hostname != jobstoreclient) {
      ret = false;
      message = "Can't check monitoring--job launched from " +
                jobstoreclient + " rather than " + hostname;
    }
  }
  return ret;
}

//##############################################################################
//#################### END RUN MANAGEMENT HELPER METHODS #######################
//##############################################################################


/**
 * Uploads a file to url of itemData + file's filename (and contents).
 *
 * @param parent  the tree node which will contain the uploaded file
 * @param file    the file being written to the server
 * @return        the url of where the file was written
 */
EcceURL CalcMgr::upload(WxResourceTreeItemData *parent, SFile *file)
{
  // we need to double-check that the resource is a collection and not a file
  // if not, just use the parent of the file, which is guaranteed a collection
  // this is already being done by the tree ctrl, but if this function is
  // called outside that context, we need to be safe
  ResourceDescriptor::RESOURCETYPE rt;
  rt = parent->getResource()->getResourceType();
  if (rt == ResourceDescriptor::RT_DOCUMENT) {
    parent = p_treeCtrl->getParent(parent);
  }

  // construct a url based on the parent url + filename
  EcceURL url = parent->getUrl();
  url = url.getChild(file->filename());

  // get the edsi and set it to our soon-to-upload url
  EDSI *edsi = EDSIFactory::getEDSI(url);

  // check to see if this resource exists on the server already
  if (edsi->exists()) {
    // since a file with that name already exists, we'll change the name of
    // the file being uploaded for the user to something uniqe
    url = url.getParent();
    edsi->setURL(url);
    string newName = edsi->uniqueName(file->filename());
    url = url.getChild(newName);
    edsi->setURL(url);
  }
  
  ifstream is(file->path().c_str());
  if (! edsi->putDataSet(is)) {
    setMessage(edsi->m_msgStack.getMessage());
    url = EcceURL();
  }
  is.close();

  return url;
}


/**
 * Downloads a file to url of SFile (directory) plus name of target itemData.
 * Remembers where the last file was saved for ease of use.  This download is
 * currently not recursive, meaning it only works on single resources (not 
 * collections).
 *
 * @param itemData  the tree node containing the resource to download
 */
void CalcMgr::download(WxResourceTreeItemData *itemData)
{
  // get last download directory as preference
  Preferences prefs("Organizer");

  string dir;
  prefs.getString("Organizer.DownloadDir", dir);

  if (dir != "") {
    SFile dirfile(dir);
    if (!dirfile.exists()) dir = Ecce::realUserHome();
  } else {
    dir = Ecce::realUserHome();
  }

  ewxFileDialog *dlg = new ewxFileDialog(this, "Select download destination", 
                                         dir, 
                                         itemData->getName(), "*.*", 
                                         wxFD_SAVE|wxFD_OVERWRITE_PROMPT, 
                                         wxDefaultPosition);
  dlg->SetFilterIndex(1);
  if (dlg->ShowModal() == wxID_OK) {
    // make file from url of current directory plus filename (GetPath)
    string path = dlg->GetPath().ToStdString();
    SFile *file = new SFile(path);

    itemData->getResource()->getDocument(file);

    // clean up SFile pointer before leaving scope
    delete file;
  }

  // save last directory to calcmgr preferences
  string directory = dlg->GetDirectory().ToStdString();
  prefs.setString("Organizer.DownloadDir", directory);
  prefs.saveFile();

  dlg->Destroy();
}


/**
 * For each theory/runtype combination, a new calculation is created from a copy
 * of the given WxResourceTreeItemData so long as it is an ES calculation.
 * These copies are then placed into a folder at the same level and with the
 * same name as the given WxResourceTreeItemData.
 *
 * @param itemData  the tree node containing the calculation to generate on
 */
void CalcMgr::createTestSuite(WxResourceTreeItemData *itemData)
{
  // if any part of this process fails for any reason, this will help control
  // the flow of the method
  bool status = true;

  // the itemData will need to be refreshed periodically so we need to save its
  // URL for now
  EcceURL itemDataURL = itemData->getUrl();

  // only make the test suite if its a calculation
  if (itemData->getResource()->getContentType() == 
      ResourceDescriptor::CT_CALCULATION) {

    // get the parent of the current selection
    WxResourceTreeItemData *parent = p_treeCtrl->getParent(itemData);
    if (parent == (WxResourceTreeItemData*)0) {
      status = false;
      cerr << "Could not open the parent folder of this calculation." << endl;
    }

    // create the new project folder for the TestSuite
    EcceURL testSuiteURL;
    WxResourceTreeItemData *tsProject;
    if (status) {
      string name = itemData->getName();
      name += "_TestSuite";
      ResourceDescriptor rd = ResourceDescriptor::getResourceDescriptor();
      ResourceType *rt = rd.getResourceType( ResourceDescriptor::RT_COLLECTION, 
                                             ResourceDescriptor::CT_PROJECT,
                                             ResourceDescriptor::AT_UNDEFINED);
      Resource * tmp = parent->getResource()->createChild(name, rt);

      if (tmp == 0) {
        status = false;
        cerr << "Could not create TestSuite project folder." << endl;
      } else {
        testSuiteURL = tmp->getURL();
        p_treeCtrl->refresh(parent);
      }
    }

    // the parent of itemData was refreshed, which means the tree item that
    // itemData points to is no longer valid as well as tsProject
    if (status) {
      // refresh itemData
      itemData = findNode(itemDataURL, false, true);
      if (itemData == (WxResourceTreeItemData*)0) {
        status = false;
        cerr << "Could not relocate calculation selection after refresh." << endl;
      }
      // refresh testSuite
      tsProject = findNode(testSuiteURL, false, true);
      if (tsProject == (WxResourceTreeItemData*)0) {
        status = false;
        cerr << "Could not relocate test suite project after refresh." << endl;
      }
    }

    // duplicate the calculation and place it in the parent 
    // however, do not automatically select the item in the tree when created
    WxResourceTreeItemData *escalcItemData;
    if (status) {
      escalcItemData = duplicate(itemData, false);
      if (escalcItemData == (WxResourceTreeItemData*)0) {
        status = false;
        cerr << "Copy of selected calculation failed." << endl;
      }
      // duplicate(...) causes a parent refresh, so again we must update any 
      // pointers of tree items or resources
      // refresh itemData
      itemData = findNode(itemDataURL, false, true);
      if (itemData == (WxResourceTreeItemData*)0) {
        status = false;
        cerr << "Could not relocate calculation selection after refresh." << endl;
      }
      // refresh testSuite
      tsProject = findNode(testSuiteURL, false, true);
      if (tsProject == (WxResourceTreeItemData*)0) {
        status = false;
        cerr << "Could not relocate test suite project after refresh." << endl;
      }
    }

    // we're going to need the resource of the duplicated calculation as an
    // ICalculation rather than a resource
    ICalculation *escalc = 0;
    if (status) {
      escalc = dynamic_cast<ICalculation*>(escalcItemData->getResource());
      if (escalc == (ICalculation*)0) {
        status = false;
        cerr << "Selection was not a calculation." << endl;
      }
    }

    // now clean up the duplicated calc to use as a template for the others
    if (status) {
      resetForRerun(escalcItemData);
      if (! escalc->removeInputFiles()) {
        status = false;
        cerr << "Failed to remove input files of original calculation." << endl;
      }
      // resetForRerun refreshes the entire tree... once again, refresh pointers
      // refresh itemData
      itemData = findNode(itemDataURL, false, true);
      if (itemData == (WxResourceTreeItemData*)0) {
        status = false;
        cerr << "Could not relocate calculation selection after refresh." << endl;
      }
      // refresh testSuite
      tsProject = findNode(testSuiteURL, false, true);
      if (tsProject == (WxResourceTreeItemData*)0) {
        status = false;
        cerr << "Could not relocate test suite project after refresh." << endl;
      }
    }

    // as part of the cleanup, set an empty set of GUI values
    if (status) {
      GUIValues *emptyguivalues = new GUIValues();
      if (emptyguivalues == (GUIValues*)0) {
        status = false;
        cerr << "Failed to reset GUIValues." << endl;
      } else {
        escalc->guiparams(emptyguivalues);
      }
      delete emptyguivalues;
    }

    // Get fragment so we can get the numElectrons
    int numElectrons = 0;
    if (status) {
      Fragment *frag = escalc->fragment();
      if (frag) {
        numElectrons = frag->numElectrons();
      } else {
        status = false;
        cerr << "Calculation did not contain a fragment." << endl;
      }
      delete frag;
    }

    // We'll need the spin multiplicty as well
    SpinMult::SpinMultEnum origspin;
    if (status) {
      origspin = escalc->spinMultiplicity();
    }

    // at this point we have a clean calc that we can use as the basis for our
    // test suite so long as the status is still okay
 
    // next get the code so we can figure out what we all have to create
    const JCode *jcode;
    if (status) {
      jcode = escalc->application();
      if (jcode == (JCode*)0) {
        status = false;
        cerr << "Calculation did not have an application code set." << endl;
      }
    }

    // make a subdir for each runtype
    if (status) {
      vector<TRunType> *allRunTypes = jcode->runTypes();
  
      ResourceDescriptor rd = ResourceDescriptor::getResourceDescriptor();
      ResourceType *rt = rd.getResourceType( ResourceDescriptor::RT_COLLECTION, 
                                             ResourceDescriptor::CT_PROJECT,
                                             ResourceDescriptor::AT_UNDEFINED );

      int rtit;
      for (rtit = allRunTypes->size()-1; rtit >= 0; rtit--) {
        string name = (*allRunTypes)[rtit].name();
        status &= (tsProject->getResource()->createChild(name, rt) != 0);
        if (!status) { break; }
      }
      delete allRunTypes;
    }
  
    // for each run type, create one of each theory and place them in the 
    // folders we just created
    if (status) {
      ICalculation *newcalc = 0;
      SpinMult::SpinMultEnum newspin = origspin;
      
      vector<TTheory> *theories = jcode->theories();
      int numTheories = theories->size();
      string tname;

      int idx;
      for (idx = 0; idx < numTheories; idx++) {
        vector<TRunType> *runtypes = jcode->runTypes(&(*theories)[idx]);
        int numRunTypes = runtypes->size();
        tname = (*theories)[idx].category();
        tname += "-";
        tname += (*theories)[idx].name();
        for (string::iterator it = tname.begin(); it != tname.end(); it++) {
          if ((*it) == '/' || (*it) == '(' || (*it) == ')') *it = '-';
        }

        EcceURL cpurl;

        string theoryName = (*theories)[idx].name();
        int jdx;
        for (jdx = 0; jdx < numRunTypes; jdx++) {
          cpurl = testSuiteURL.getChild((*runtypes)[jdx].name());
          cpurl = cpurl.getChild(tname);

          // at this point we have a url under the test suite project,
          // under the appropriate theory folder, with a theory/type name

          // hardwired logic for charge/spin semantics
          newspin = origspin;
          if ((numElectrons % 2) == 0) {
            newspin = SpinMult::singlet;
            if (theoryName.find("R0") == 0) {
              continue;
            }
          } else {
            if (theoryName.find("R") == 0 && theoryName.find("R0") != 0) {
              continue;
            }
          }
          // end hardwired logic
      
          // check p_stop at every stop so user can bail out of a process that 
          // might take too long
          if (escalc->copy(cpurl)) {
            //if (p_stop) break;
            newcalc = dynamic_cast<ICalculation*>
              (EDSIFactory::getResource(cpurl));
            newcalc->theory(&(*theories)[idx]);
            //if (p_stop) break;
            newcalc->runtype(TRunType((*runtypes)[jdx]));
            newcalc->setState(ResourceDescriptor::STATE_CREATED);
            //if (p_stop) break;
            if (origspin != newspin) {
              newcalc->spinMultiplicity(newspin);
              newcalc->openShells(0);
            }
          }
        }
        delete runtypes;
      }
      delete theories;
    }

    // delete our temporary calculation. 
    // reset to rerun however caused a refresh of the tree, update needed
    if (escalc)
      p_treeCtrl->removeFromTree(escalc->getURL(), true);

    // be nice and open the newly created test suite project folder
    findNode(testSuiteURL, true, true);

  } else {
    p_feedback->clearMessage();
    setMessage("Generating test suite can only be done from an electronic "
               "structure calculation.");
  }
}


/**
 * Creates a frame containing a properties panel for all metadata associated 
 * with the given tree item.
 */
void CalcMgr::viewProperties(WxResourceTreeItemData *itemData)
{
  EDSIServerCentral servers;
  string title = servers.mapURLtoName(itemData->getUrl());
  WxProperties *propsView = new WxProperties(winParent(), wxID_ANY, title); onHost(propsView);
  propsView->setOwner(this);

  propsView->setContext(itemData);
  propsView->Show(true);
  propsView->Raise();
}


/**
 * Returns to the last step of the given calculation.
 * This function checks to make sure this isn't a collection since only calc's
 * can have geometries.
 *
 * @param itemData  the tree node containing the calculation to reset
 */
void CalcMgr::resetWithLastGeom(WxResourceTreeItemData *itemData)
{
  // make sure this is a calculation and not a collection
  // get calculation
  PropertyTask *calc = dynamic_cast<PropertyTask*>(itemData->getResource());

  // A GROMACS calculation's last geometry is the final frame it wrote,
  // which becomes the copy's starting .gro; its files are complete, so Ready.
  if (calc && GromacsCalc::isRun(calc)) {
    string why;
    const bool moved = GromacsCalc::continueFromFinal(calc, calc, why);
    calc->resetForRerun(ResourceDescriptor::STATE_READY);
    calc->setState(ResourceDescriptor::STATE_READY);
    p_feedback->clearMessage();
    setMessage(moved ? "The copy starts from the final frame of the run."
                     : "The copy is the same run: " + why);
    return;
  }

  // get fragment
  Fragment *frag = (Fragment*)0;
  if (calc) {
    frag = calc->fragment();
  }

  // If we don't even have a frag then there is nothing more to do.  We
  // don't bother to call it an error.
  ResourceDescriptor::RUNSTATE tostate = ResourceDescriptor::STATE_CREATED;
  if (frag) {

    // Get GEOMTRACE property.
    // If we don't have one then again, there is nothing more to do.
    PropTSVecTable *geotrace = (PropTSVecTable*)calc->getProperty("GEOMTRACE");
    // A finished search from two ends: the copy goes on from the transition
    // state.  NEB and NEB-CI leave images only: the highest between the ends.
    const string rt = calc->getProp(VDoc::getEcceNamespace() + ":runtype");
    bool fromTs = tsSearchEnded(calc);
    const bool fromImages = fromTs && tsImagesOnly(rt);
    string noTs;
    if (fromImages) {
      // The callers refuse such a band before they copy; no other structure
      // stands in for the transition state here either.
      noTs = bandWithoutTs(calc);
      Fragment *image = noTs.empty() ? ScanPoint::fragment(calc, "max", noTs) : 0;
      fromTs = image != 0;
      if (image) {
        delete frag;
        frag = image;
        calc->fragment(frag);
      }
    } else if (!geotrace) {
      fromTs = false;
    }
    if (fromImages) {
      if (!fromTs) {
        tostate = ResourceDescriptor::STATE_ILLEGAL;
        p_feedback->clearMessage();
        setMessage("The copy keeps the starting structure: " + noTs + ".",
                   WxFeedback::WARNING);
      }
    } else if (geotrace) {

      // Reset the Fragment coords with the last step (ensemble: the lowest)
      const int finalStep = ScanPoint::finalFrame(calc, geotrace);
      int numRows = frag->numAtoms();
      const vector<double>& values = geotrace->values(finalStep);
      // A trace without the dummy atoms (MOPAC, Gaussian) maps onto the
      // other atoms in order.
      std::vector<int> target;
      for (int idx=0; idx<numRows; idx++)
        if (!frag->atomRef(idx)->isDummy()) target.push_back(idx);
      if (target.size() != (size_t)numRows && 3*target.size() == values.size()) {
        for (size_t k=0; k<target.size(); k++)
          frag->atomRef(target[k])->coordinates(values[3*k], values[3*k+1],
                                                values[3*k+2]);
      } else if (3*(size_t)numRows != values.size()) {
        std::cerr << "GEOMTRACE last step holds " << values.size()
                  << " values for " << numRows
                  << " atoms; coordinates left unchanged" << std::endl;
      } else {
        TAtm *atom;
        int ptr=0;
        for (int idx=0; idx<numRows; idx++) {
          atom = frag->atomRef(idx);
          atom->coordinates(values[ptr],values[ptr+1], values[ptr+2]);
          ptr+=3;
        }
      }

      // A cell optimisation's last frame is in its last cell.
      MdTrace::putInCellOfStep(frag, dynamic_cast<PropTSVecTable*>(
                                         calc->getProperty("LATTICEVEC")), finalStep);

      // Set the Fragment
      calc->fragment(frag);

    } else {
      // Since we didn't change geom, don't need to go to created
      // By setting tostate to ResourceDescriptor::STATE_ILLEGAL the 
      // resetForRerun() method will determine the correct runstate
      tostate = ResourceDescriptor::STATE_ILLEGAL;
      p_feedback->clearMessage();
      setMessage("This calculation has no optimised geometry; the copy keeps the starting structure.");
    }
    if (fromTs) {
      const string next = qstContinueFromTs(dynamic_cast<ICalculation*>(calc));
      if (!next.empty()) {
        p_feedback->clearMessage();
        setMessage(string("The copy starts from the ") +
                   (tsImagesOnly(rt) ? "highest image of the path" : "transition state") +
                   ", without reactant and product. Its run type is " + next +
                   "; the Calculation Editor offers the others.");
      }
    }
    // So having done that we need to set the state to ready and remove
    // existing properties.
    // Do this regardless of whether it had a geomtrace
    calc->resetForRerun(tostate);
  } else if (calc) {
    p_feedback->clearMessage();
    setMessage("Unable to get chemical system for this calculation.");
  } else {
    p_feedback->clearMessage();
    setMessage("Must select a calculation for duplication operation.");
  }
}


/**
 * Makes a copy of the given tree item, resets the creation date, and places it
 * in the parent of the given tree item.
 *
 * @param itemData        the tree node to duplicate
 * @param openWhenFound   if true, it is selected in the tree upon creation
 * @return                returns a pointer to the newly created tree item or 
 *                        null if failed
 */
WxResourceTreeItemData* CalcMgr::duplicate(WxResourceTreeItemData* itemData,
                                           bool openWhenFound,
                                           const string& name)
{
  // return variable
  WxResourceTreeItemData *ret = 0;

  // get the resource of the given tree item
  Resource *resource;
  if (itemData == 0) {
    setMessage("Duplicate was invoked with an invalid item.");
    return ret;
  } else {
    resource = itemData->getResource();
  }

  // get the url of the given tree item
  EcceURL copyUrl = itemData->getUrl();
  if (!name.empty()) copyUrl = copyUrl.getParent().getChild(name);

  // the copy method will make an exact copy of the resource but give it a 
  // unique name and place it in the given item's parent
  // the creation date is automatically reset by the server
  if (! resource->copy(copyUrl)) {
    // copy failed for some reason, tell the user 
    setMessage(resource->messages());
  } else {
    //  Insert just the copy: reloading the parent collapsed every expanded
    //  sibling and dropped the selection to the root.
    if (!p_treeCtrl->addToTree(copyUrl))
      p_treeCtrl->refresh(p_treeCtrl->getParent(itemData));
    ret = findNode(copyUrl, openWhenFound, false);
    notifyCreate(copyUrl.toString());
  }

  // still null unless copy succeeded and was found
  return ret;
}


/**
 * EditListener virtual which will cause a memory leak most likely.
 * TODO double check memory leaks
 */
void CalcMgr::processEditCompletion(const EditEvent& ee)
{
  // parse out the property edited and the url of the WxResourceTreeItemData
  int atLoc = ee.id.find('@');
  if (atLoc != string::npos) {
    string property(ee.id.substr(0, atLoc));
    property = VDoc::getEcceNamespace() + ":" + property;
    EcceURL url(ee.id.substr(atLoc+1, ee.id.length()));

    // read the file into a string
    ifstream tmp(ee.filename.c_str());
    string buf;
    string value;
    while (tmp) {
      getline(tmp, buf);
      value += buf + '\n';
    }

    // add/change metadata and sync the metadata with the server
    WxResourceTreeItemData *itemData = findNode(url, false, false);
    if (! itemData->getResource()->addProp(property, value)) {
      setMessage(itemData->getResource()->messages());
    }

    // the tree and context panel must now be refreshed to reflect the changes
    updateUrl(url);

    // now tell the world of the property change, too
    notifyProperty(url.toString(), property, value);
  }
}


/**
 * A new step of a Workflow, started from source (null for the first one).
 * The tree and the workflow view follow; no Calculation Editor opens (#926),
 * the user opens the step's when there is something to set.  On failure the step is not left behind and
 * *outcome says why.
 */
Resource *CalcMgr::newWorkflowStep(Session *wf, ResourceType *rt,
                                   Resource *source, bool ask, string *outcome,
                                   const string& givenName,
                                   const WorkflowSteps::Carry& givenCarry)
{
  const WorkflowSteps::Code *code = 0;
  for (size_t i = 0; i < WorkflowSteps::codes().size(); i++)
    if (rt->getName() == WorkflowSteps::codes()[i].typeName)
      code = &WorkflowSteps::codes()[i];
  if (!wf || !code) {
    if (outcome) *outcome = "not a workflow step type";
    return 0;
  }
  string name = givenName.empty() ? WorkflowSteps::defaultName(wf, *code)
                                  : givenName;
  WorkflowSteps::Carry carry = givenCarry;
  if (!source) carry = WorkflowSteps::Carry();
  if (ask) {
    WorkflowStepDialog dlg(this, wf, *code, rt, source);
    if (p_testStepDialogs) {
      // Test hook: record what the dialog offers, take its defaults.
      *p_testStepDialogs += string(source ? "carry" : "nocarry") + ";";
      if (dlg.hasCarry() != (source != 0)) *p_testStepDialogs += "WRONG;";
    } else if (dlg.ShowModal() != wxID_OK) {
      if (outcome) *outcome = "cancelled";
      return 0;
    }
    name = dlg.name();
    carry = dlg.carry();
  }

  FrameHold hold(this);
  string why;
  vector<Resource*> all;
  // CREST fails from an unoptimised structure: put an xTB optimisation between.
  string preoptNote;
  std::unique_ptr<EcceURL> preopt;
  if (source && carry.geometry && code->code == "CREST" &&
      !WorkflowSteps::isXtbOptimisation(source)) {
    ResourceType *xrt = 0;
    const WorkflowSteps::Code *xcode = 0;
    for (const WorkflowSteps::Code& c : WorkflowSteps::codes())
      if (c.code == "xTB") xcode = &c;
    vector<ResourceType*> types =
        ResourceDescriptor::getResourceDescriptor().getResourceTypes();
    for (size_t i = 0; xcode && i < types.size(); i++)
      if (types[i]->getName() == xcode->typeName) xrt = types[i];
    if (xrt) {
      string xwhy;
      Resource *opt = WorkflowSteps::create(wf, xrt,
                          WorkflowSteps::defaultName(wf, *xcode), source, carry, xwhy);
      ICalculation *oc = dynamic_cast<ICalculation*>(opt);
      if (opt && oc) {
        TRunType geo;
        geo.name("Geometry");
        oc->runtype(geo);
        opt->addProp(VDoc::getEcceNamespace() + ":workflow.auto", "1");
        preopt.reset(new EcceURL(opt->getURL()));
        source = opt;
        // Already applied: CREST takes the optimised structure whole.
        carry.point.clear();
        carry.clusterCentre = 0;
        carry.clusterRadius = 0;
        preoptNote = "An xTB geometry optimisation was added before CREST, "
                     "which needs an optimised structure.";
      }
    }
  }
  if (source && carry.perPattern) {
    all = WorkflowSteps::createPatterns(wf, rt, name, source, carry, why);
  } else if (source && carry.best > 0) {
    all = WorkflowSteps::createBest(wf, rt, name, source, carry.best, carry, why);
  } else if (Resource *one = WorkflowSteps::create(wf, rt, name, source, carry, why)) {
    all.push_back(one);
  }
  // CREST after an xTB optimisation has nothing to edit before it runs, so
  // it is written and made Ready once that step completes, as auto-run needs.
  if (code->code == "CREST" && source && carry.geometry &&
      (preopt || WorkflowSteps::isXtbOptimisation(source)))
    for (Resource *s : all)
      s->addProp(VDoc::getEcceNamespace() + ":workflow.auto", "1");
  if (all.empty()) {
    if (preopt)
      if (Resource *opt = EDSIFactory::getResource(*preopt)) opt->remove();
    if (outcome) *outcome = why.empty() ? "not created" : why;
    if (ask) setMessage(why, WxFeedback::INFO);
    return 0;
  }
  // A step whose source is already Complete gets its input now (#926).
  // Each create re-reads the linkbase, so the session's own objects are used.
  for (Resource *s : wf->getMembers()) {
    bool fresh = preopt && s->getURL() == *preopt;
    for (size_t i = 0; i < all.size(); i++) fresh = fresh || s->getURL() == all[i]->getURL();
    if (fresh) WorkflowSteps::prepareStep(wf, s);
  }
  Resource *made = all[0];
  const string notReady = made->getProp(VDoc::getEcceNamespace() +
                                        WorkflowSteps::kNotReadyProp);
  string urls;
  if (preopt) notifyCreate(preopt->toString());
  for (size_t i = 0; i < all.size(); i++) {
    notifyCreate(all[i]->getURL().toString());
    urls += (i ? " " : "") + all[i]->getURL().toString();
  }
  const EcceURL newurl = made->getURL();
  WxResourceTreeItemData *node = findNode(wf->getURL(), true, false);
  if (node) {
    p_treeCtrl->refresh(node);
    setContextPanel();
    if (p_contextPanel) p_contextPanel->selectResource(newurl);
  }
  if (!preoptNote.empty()) setMessage(preoptNote, WxFeedback::INFO);
  else if (!notReady.empty())
    setMessage(newurl.getFilePathTail() + " is not Ready: " + notReady + ".",
               WxFeedback::INFO);
  if (outcome) *outcome = urls;
  return made;
}


/**
 * A join (WorkflowSteps::createJoin): the tree and the view follow; its
 * Calculation Editor, where TS Search shows the picks, opens on request.
 */
Resource *CalcMgr::newWorkflowJoin(Session *wf, ResourceType *rt,
                                   const vector<WorkflowSteps::JoinSource>& given,
                                   bool ask, string *outcome, const string& givenName)
{
  const WorkflowSteps::Code *code = 0;
  for (size_t i = 0; i < WorkflowSteps::codes().size(); i++)
    if (rt->getName() == WorkflowSteps::codes()[i].typeName)
      code = &WorkflowSteps::codes()[i];
  if (!wf || !code || !WorkflowSteps::canJoin(*code)) {
    if (outcome) *outcome = "not a step type that takes a join";
    return 0;
  }
  string name = givenName.empty() ? WorkflowSteps::defaultName(wf, *code)
                                  : givenName;
  vector<WorkflowSteps::JoinSource> sources = given;
  bool method = true;
  if (ask) {
    vector<Resource*> steps;
    for (size_t i = 0; i < given.size(); i++) steps.push_back(given[i].step);
    WorkflowJoinDialog dlg(this, wf, *code, rt, steps);
    if (dlg.ShowModal() != wxID_OK) {
      if (outcome) *outcome = "cancelled";
      return 0;
    }
    name = dlg.name();
    sources = dlg.sources();
    method = dlg.carryMethod();
  }

  FrameHold hold(this);
  string why;
  Resource *made = WorkflowSteps::createJoin(wf, rt, name, sources, why, method);
  if (!made) {
    if (outcome) *outcome = why.empty() ? "not created" : why;
    if (ask) setMessage(why, WxFeedback::INFO);
    return 0;
  }
  const EcceURL newurl = made->getURL();
  WxResourceTreeItemData *node = findNode(wf->getURL(), true, false);
  if (node) {
    p_treeCtrl->refresh(node);
    setContextPanel();
    if (p_contextPanel) p_contextPanel->selectResource(newurl);
  }
  notifyCreate(newurl.toString());
  if (outcome) *outcome = newurl.toString();
  return made;
}


string CalcMgr::structureStored(const EcceURL& url)
{
  // Most notices are for calculations outside a recipe workflow: the
  // property check keeps those to one lookup.
  Resource *step = EDSIFactory::getResource(url);
  if (!step || step->getProp(VDoc::getEcceNamespace() + ":recipe.step").empty()) return "";
  WxResourceTreeItemData *node = findNode(url.getParent(), true, true);
  Session *wf = node ? dynamic_cast<Session*>(node->getResource()) : 0;
  if (!wf) return "";
  vector<Resource*> members = wf->getMembers();
  for (size_t i = 0; i < members.size(); i++)
    if (members[i]->getURL() == url) return WorkflowSteps::structureSet(wf, members[i]);
  return "";
}


/**
 * Apply Recipe (WorkflowSteps::applyRecipe): the tree and the workflow view
 * show the new boxes at once.
 */
vector<Resource*> CalcMgr::newRecipeSteps(Session *wf, const Recipe& recipe,
                                          const RecipeVariant& variant,
                                          const WorkflowSteps::Levels& levels,
                                          Resource *after, string *outcome)
{
  FrameHold hold(this);
  string why;
  vector<Resource*> made = WorkflowSteps::applyRecipe(wf, recipe, variant, levels, after, why);
  if (made.empty()) {
    if (outcome) *outcome = why.empty() ? "not created" : why;
    return made;
  }
  // A step whose source is already Complete gets its input now (#901).
  // Not refreshFromSources: its structureSet would re-rule the levels just set.
  for (size_t i = 0; i < made.size(); i++) WorkflowSteps::prepareStep(wf, made[i]);
  WxResourceTreeItemData *node = findNode(wf->getURL(), true, false);
  if (node) {
    p_treeCtrl->refresh(node);
    setContextPanel();
    if (p_contextPanel) p_contextPanel->selectResource(made[0]->getURL());
  }
  for (size_t i = 0; i < made.size(); i++) notifyCreate(made[i]->getURL().toString());
  if (outcome) {
    *outcome = "";
    for (size_t i = 0; i < made.size(); i++)
      *outcome += (i ? " " : "") + made[i]->getURL().toString();
  }
  return made;
}


/**
 * Launch Ready Steps: each step of the workflow not yet launched whose
 * source is Complete, with its own saved launch settings.  The others are
 * named in the message; nothing is launched on a later completion.
 */
void CalcMgr::launchReadySteps(Session *wf, bool interactive, string *outcome,
                               const string& shot)
{
  // The run button starts the run auto-run continues, if it is ticked (#926).
  if (!WorkflowSteps::allComplete(wf)) WorkflowSteps::setRunStarted(wf, true);
  vector<string> waiting;
  vector<string> excluded;
  vector<string> guesses;
  vector<Resource*> ready =
      WorkflowSteps::readySteps(wf, &waiting, &excluded, &guesses);
  string note;
  if (!waiting.empty()) {
    note = "Waiting for their source step: ";
    for (size_t i = 0; i < waiting.size(); i++)
      note += (i ? ", " : "") + waiting[i];
    note += ".";
  }
  //  The GUI does not show the excluded mark, so say why a step is left out.
  for (const string& n : excluded)
    note += (note.empty() ? "" : " ") + n +
            ": skipped, marked excluded (ecce-annotate --include to clear).";
  for (const string& n : guesses)
    note += (note.empty() ? "" : " ") + n + ": not launched, only its "
            "structure is needed (Launch this step runs it).";
  if (ready.empty()) {
    string msg = "No step is ready to launch." + (note.empty() ? "" : " " + note);
    if (interactive) setMessage(msg, WxFeedback::INFO);
    if (outcome) *outcome = "none ready" + (note.empty() ? "" : " " + note);
    return;
  }
  if (!note.empty() && interactive) setMessage(note, WxFeedback::INFO);
  vector<EcceURL> urls;
  for (size_t i = 0; i < ready.size(); i++) {
    // A recipe's steps get their sources' results now, not when made.
    const string why = WorkflowSteps::refreshFromSources(wf, ready[i]);
    if (interactive && !why.empty())
      setMessage(ready[i]->getName() + ": " + why + ".", WxFeedback::INFO);
    urls.push_back(ready[i]->getURL());
  }
  launchSelected(urls, interactive, outcome, shot);
  if (outcome && !excluded.empty()) *outcome += " " + note;
}


void CalcMgr::launchStep(Session *wf, Resource *step, bool interactive,
                         string *outcome)
{
  std::map<Resource*, string> blocked = WorkflowSteps::stepBlockers(wf);
  auto why = blocked.find(step);
  if (why != blocked.end()) {
    const string msg = step->getName() + " cannot be launched: " + why->second + ".";
    if (interactive) setMessage(msg, WxFeedback::INFO);
    if (outcome) *outcome = "blocked " + why->second;
    return;
  }
  const string unready = WorkflowSteps::refreshFromSources(wf, step);
  if (!unready.empty() && !WorkflowSteps::isLaunched(step) &&
      WorkflowSteps::stateOf(step) != ResourceDescriptor::STATE_READY) {
    const string msg = step->getName() + " cannot be launched: " + unready + ".";
    if (interactive) setMessage(msg, WxFeedback::INFO);
    if (outcome) *outcome = "blocked " + unready;
    return;
  }
  vector<EcceURL> urls(1, step->getURL());
  launchSelected(urls, interactive, outcome, "");
}


void CalcMgr::closeWorkflowView(const string& workflowUrl)
{
  WxResourceTreeItemData *up =
      findNode(EcceURL(workflowUrl).getParent(), true, true);
  if (up) p_treeCtrl->SelectItem(up->GetId());
}


void CalcMgr::autoRunWorkflow(Session *wf)
{
  if (!wf || !WorkflowSteps::autoRun(wf) || !WorkflowSteps::runStarted(wf)) return;
  // A workflow in a folder the user cannot write to (a shared project)
  // must not get decks written or launched from it (#950).
  if (wf->getURL().isLocal() && access(wf->getURL().getPath().c_str(), W_OK) != 0)
    return;
  if (WorkflowSteps::allComplete(wf)) {
    WorkflowSteps::setRunStarted(wf, false);
    return;
  }
  // One launch batch at a time; this workflow is looked at when it ends.
  if (p_batch) { p_autoPending.insert(wf->getURL().toString()); return; }
  // A step seen past Created is launched for good; forget it.
  vector<Resource*> members = wf->getMembers();
  for (size_t i = 0; i < members.size(); i++)
    if (WorkflowSteps::isLaunched(members[i]))
      p_autoLaunched.erase(members[i]->getURL().toString());
  vector<Resource*> ready = WorkflowSteps::readySteps(wf);
  vector<EcceURL> urls;
  string names;
  for (size_t i = 0; i < ready.size(); i++) {
    const string key = ready[i]->getURL().toString();
    if (p_autoLaunched.count(key)) continue;
    p_autoLaunched.insert(key);
    WorkflowSteps::refreshFromSources(wf, ready[i]);
    urls.push_back(ready[i]->getURL());
    // Nobody is asked here, so the message names a run type nobody chose.
    const string rt = WorkflowSteps::untouchedRunType(ready[i]);
    names += (names.empty() ? "" : ", ") + ready[i]->getName() +
             (rt.empty() ? "" : " (run type still " + rt + ")");
  }
  if (urls.empty()) return;
  // No run log exists before a step runs, so the step carries the note.
  for (size_t i = 0; i < urls.size(); i++)
    for (size_t k = 0; k < ready.size(); k++)
      if (ready[k]->getURL() == urls[i])
        ready[k]->addProp(VDoc::getEcceNamespace() + ":autolaunched", "1");
  setMessage("Auto-run is launching " + names + " in " + wf->getName() + ".",
             WxFeedback::INFO);
  // In the background, as Launch Selected does: a submission over ssh must
  // not freeze the Organizer, and this can run inside another event's yield.
  string outcome;
  if (launchSelectedAsync(urls, &outcome, true)) p_autoBatch = true;
}


/**
 * Resource created in parent of type resType.  If option is selected, the
 * rename prompt is opened during creation.
 *
 * @param resType   the type of resource to create
 * @param parent    the node in which to place the newly created resource
 */
void CalcMgr::createResource(ResourceType * resType,
                             WxResourceTreeItemData * parent,
                             const bool& bypassNamePrompt)
{
  if (parent == NULL) {
    parent = p_treeCtrl->getSelection();
  }
  
  string name = resType->getLabel();
  // A workflow step is named in its own New-step dialog.
  const bool wfStep = parent && parent->getResource() &&
      parent->getResource()->getApplicationType() == ResourceDescriptor::AT_WORKFLOW &&
      resType->getFactoryCategory() == "EsCalculation";
  if (!bypassNamePrompt && !wfStep && ownMenuBar()->IsChecked(wxID_ASKFORNAME)) {
    bool showInvalidMsg = false;
    string invalidMsg = "A name may contain only letters, digits, "
      "'.', '_' and '-'.\n\n";
    while (true) {
      name = resType->getLabel();
      string infoStr = "Please enter the name for the new " +
        name + ":";
      if (showInvalidMsg)
        infoStr = invalidMsg + infoStr;
      ewxTextEntryDialog dialog(this, infoStr, "New " + name + " Name",
                                name, wxOK | wxCANCEL);
      dialog.spacesToUnderscores();
      // Beside a selected calculation or project a new project lands inside
      // that project; say so, with the top folder one click away.
      WxResourceTreeItemData *top =
          resType->getName() == "project" ? topContainer(parent, resType) : 0;
      if (top && top != parent) {
        wxArrayString places;
        places.Add(wxString::Format(_("Inside %s"),
                                    p_treeCtrl->GetItemText(parent->GetId())));
        places.Add(wxString::Format(_("In the top folder, %s"),
                                    p_treeCtrl->GetItemText(top->GetId())));
        dialog.addChoices(_("Where"), places);
      }
      //  The menu action's window disabler and busy cursor are lifted
      //  while the user types: the prompt is not busy work.
      const bool held = p_disabler != 0;
      if (held) {
        delete p_disabler;  p_disabler = 0;
        delete p_cursor;    p_cursor = 0;
      }
      const int answer = dialog.ShowModal();
      if (held) {
        p_disabler = new InputBlock(this);
        p_cursor = new wxBusyCursor();
      }
      if (answer == wxID_OK) {
        name = dialog.GetValue();
        if (resType->isValidResourceName(name)) {
          if (dialog.choice() == 1) parent = top;
          break;
        } else
          showInvalidMsg = true;
      }
      else
        // Cancel clicked, return without doing anything
        return;
    }
  }
  
  //  The tree is rebuilt and the new calculation selected: on MSW the
  //  collapsed tree, an empty pane and the half-filled summary were each
  //  painted on their way.
  FrameHold hold(this);
  try {
    Resource * parRes = parent->getResource();
    //  A step of a Workflow is linked to the selected step, as a code
    //  button of the workflow view does it.
    if (parRes->getApplicationType() == ResourceDescriptor::AT_WORKFLOW &&
        resType->getFactoryCategory() == "EsCalculation") {
      Session *wf = dynamic_cast<Session*>(parRes);
      Resource *source = 0;
      if (wf && wf->numMembers() > 0 && p_contextPanel) {
        vector<EcceURL> sel = p_contextPanel->getSelections();
        if (sel.size() == 1) {
          vector<Resource*> members = wf->getMembers();
          for (size_t i = 0; i < members.size(); i++)
            if (members[i]->getURL() == sel[0]) source = members[i];
        }
        if (!source) throw InvalidException(
            "Select the step the new one starts from first.", WHERE);
      }
      // The same New-step dialog as a code button of the view shows.
      string why;
      if (!newWorkflowStep(wf, resType, source, true, &why) &&
          !why.empty() && why != "cancelled")
        throw InvalidException(why, WHERE);
      return;
    }
    Resource * newRes = parRes->createChild(name, resType);

    if (newRes == 0)
      throw InvalidException("Null Pointer Resource", WHERE);

    EcceURL newurl = newRes->getURL();
    ResourceTool * tool = 0;
    if (ownMenuBar()->IsChecked(wxID_RUNDEFAULTTOOL))
      tool = newRes->getDefaultTool();

    // logic to handle MD and condensed phase reaction study branching
    // @todo should be moved to Session::createChild
    //  A GROMACS study has the application type of its tasks (an NWChem MD
    //  study has its own, MDStudy), so the study itself must not be linked
    //  into a session: only a task is.
    const bool isSession = dynamic_cast<Session*>(newRes) != 0;
    if (newRes->getApplicationType()==ResourceDescriptor::AT_NWCHEMMD ||
        (newRes->getApplicationType()==ResourceDescriptor::AT_GROMACS &&
         !isSession) ||
        parRes->getApplicationType()==ResourceDescriptor::AT_CONDENSED_REACTION_STUDY) {
      Resource *source = 0;
      vector<EcceURL> panelSelections = p_contextPanel->getSelections();
      // get the source to link from
      if (panelSelections.size() == 1) {
        source = dynamic_cast<ChemistryTask *>(EDSIFactory::getResource(panelSelections[0]));
      }

      if (newRes->getApplicationType() != ResourceDescriptor::AT_SOLVATE) {
        Session *session = dynamic_cast<Session*>(parRes);
        if (session == 0)
          throw InvalidException("Null Pointer Session", WHERE);
      
        try {
          session->addMemberAsTarget(newRes, source);
        }
        catch (InvalidException &ex) {
          // Since linking failed, delete the new resource
          newRes->remove();
          throw;
        }
      }
    }
    // the gas phase reaction study branching logic is contained within the
    // EDSIFactory and Session classes so nothing to do for that here
    
    p_treeCtrl->refresh(parent);
    setContextPanel();
    p_contextPanel->selectResource(newurl);

    // This commented out code and the comments are from Lisong.  I added
    // back the code that automatically selected the newly created object
    // because it is a useful feature.  I'm not seeing it crash at the moment,
    // but I thought it was safer to preserve Lisong's code and comments in
    // case problems return.  GDB 2/11/08

    // Comment out this part since it is causing the organizer crashing when
    // trying to open the new url.
    // Open the new resource if parent is not session based.
    //     if (parent->getResource()->getDescriptor()->getIsSessionBased()) {
    //       p_treeCtrl->refresh(parent);
    //       setContextPanel();
    //       p_contextPanel->selectResource(newurl);
    //     }
    //     else {
    //       p_treeCtrl->addToTree(newurl);
    //       findNode(newurl, true, true);
    //     }

    notifyCreate(newurl.toString());

    // automatically select the new object--this is Lisong's code that
    // he said was crashing on him
    // this logic is needed for the auto-open logic to work in
    // WxResourceTreeCtrl because that code works off the current selection
    // and this code makes the new object the current selection
    if (!parent->getResource()->getDescriptor()->getIsSessionBased()) {
      p_treeCtrl->addToTree(newurl);
      findNode(newurl, true, true);
    }

    if (tool) {
      startApp(tool->getName(), 0, newurl.toString());
    }

    // Immediately create a Solvate task for a condensed reaction study
    if (newRes->getApplicationType() ==
                     ResourceDescriptor::AT_CONDENSED_REACTION_STUDY &&
        solvateWindowWanted()) {
      ResourceDescriptor rd = ResourceDescriptor::getResourceDescriptor();
      ResourceType *rt = rd.getResourceType(
                               ResourceDescriptor::RT_VIRTUAL_DOCUMENT, 
                               ResourceDescriptor::CT_CALCULATION,
                               ResourceDescriptor::AT_SOLVATE);
      createResource(rt, NULL, true);
    }
  }
  catch (InvalidException& ex) {
    if (p_testCreateError) {
      *p_testCreateError = ex.what();
      return;
    }
    ewxMessageDialog dlg(this, ex.what(),
                         "Unable to create " + name + " object!",
                         wxOK|wxICON_EXCLAMATION, wxDefaultPosition);
    dlg.ShowModal();
  }
}


/**
 * Sets the context of the access control dialog.
 */
void CalcMgr::updateAccessCtrlDlg()
{
  if (getSelection()) {
    if (p_accessControlDialog) {
      p_accessControlDialog->setContext(p_currentSelection[0].toString(),
                                        p_currentSelection[0].getFilePathTail());
    }
  }
}


/**
 * Sets the context of the find dialog.
 */
void CalcMgr::updateFindDlg()
{
  if (!p_find || !p_treeCtrl) return;
  WxResourceTreeItemData *itemData = p_treeCtrl->getSelection();
  if (itemData) p_find->setFrom(itemData->getUrl().toString());
}


/**
 * Returns the feedback display.
 */
WxFeedback * CalcMgr::getFeedback()
{
  return p_feedback;
}


/**
 * Refresh the tree ctrl and the context panel when a rename message is received
 */
void CalcMgr::updateName(const EcceURL & oldUrl, const EcceURL & newUrl)
{
  EcceURL selectedUrl = p_treeCtrl->getSelection()->getUrl();

  if (selectedUrl == oldUrl)
    selectedUrl = newUrl;
  else {
    string urlStr = selectedUrl.toString();
    if (urlStr.find(oldUrl.toDirString()) == 0) {
      selectedUrl = EcceURL(urlStr.replace(0, oldUrl.toDirString().length(),
                                           newUrl.toDirString()));
    }
  }
  updateAddNode(newUrl);
  findNode(selectedUrl, true, true);
  updateRemoveNode(oldUrl);
}


/**
 * Refresh the context panel and tree ctrl when the resource associated with
 * the URL got changed
 */
void CalcMgr::updateUrl(const EcceURL & url)
{
  WxResourceTreeItemData * target = findNode(url, false, false);
  
  if (target != 0) {

    EcceURL selectedUrl = p_treeCtrl->getSelection()->getUrl();
    // Metadata refresh does not discard parsed results from a previous run.
    if (PropertyTask *task = dynamic_cast<PropertyTask*>(target->getResource()))
      task->flushPropertyCache();
    EDSIFactory::changePoolResource(url);
    const bool stepDone = WorkflowSteps::isComplete(target->getResource());
    // The editor's Save makes a step Ready even while its source waits.
    const bool stepReady =
        WorkflowSteps::stateOf(target->getResource()) == ResourceDescriptor::STATE_READY;

    if (selectedUrl.isChildOf(url)) {
      findNode(url, true, false);
      selectedUrl = url;
    }

    if (target->getResource()->hasAccess()) {
      //      startDisabler();
      p_treeCtrl->refresh(target);
      //      stopDisabler();
    }

    if (selectedUrl == url || url.isChildOf(selectedUrl)) {
      //      startDisabler();
      //      findNode(selectedUrl, false, true);
      onSelectionChange(true);
      //      stopDisabler();
    }

    // A step of an auto-run workflow finished: start what it unblocked.
    // The tree refresh above may free `target`, and launching reselects
    // nodes, so this runs after the update ends, from the URL alone.
    if (stepDone || stepReady) {
      const EcceURL wfUrl = url.getParent();
      CallAfter([this, wfUrl, url, stepDone]() {
        WxResourceTreeItemData *n = findNode(wfUrl, false, false);
        Session *wf = n ? dynamic_cast<Session*>(n->getResource()) : 0;
        if (wf && wf->getApplicationType() == ResourceDescriptor::AT_WORKFLOW) {
          if (!stepDone) {
            for (Resource *m : wf->getMembers())
              if (m->getURL() == url) WorkflowSteps::prepareStep(wf, m);
            return;
          }
          // What the finished step unblocked takes its result and becomes
          // Ready, auto-run or not (#901, #926).
          for (Resource *s : WorkflowSteps::readySteps(wf))
            WorkflowSteps::refreshFromSources(wf, s);
          autoRunWorkflow(wf);
        }
      });
    }
  }
}


void CalcMgr::queueUpdate(UpdateKind kind, const EcceURL & url)
{
  p_testNotices++;
  std::pair<UpdateKind, string> item(kind, url.toString());
  // A repeated change notice adds nothing; additions and removals keep
  // their order, only an immediate repeat is dropped.
  bool dup = kind == UPDATE_CHANGED
    ? std::find(p_queuedUpdates.begin(), p_queuedUpdates.end(), item) !=
        p_queuedUpdates.end()
    : !p_queuedUpdates.empty() && p_queuedUpdates.back() == item;
  if (!dup) p_queuedUpdates.push_back(item);
  if (!p_updateTimer) {
    p_updateTimer = new wxTimer(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { applyQueuedUpdates(); },
         p_updateTimer->GetId());
  }
  // The notices of one Save arrive within a few ms of each other.
  if (!p_updateTimer->IsRunning()) p_updateTimer->StartOnce(150);
}


// One key per calculation whether or not its URL ends in a slash.
static string progressKey(const EcceURL & url)
{
  string s = url.toString();
  while (s.size() > 1 && s.back() == '/') s.pop_back();
  return s;
}


void CalcMgr::progressUpdate(const EcceURL & url, const string & text)
{
  const string key = progressKey(url);
  if (text.empty())
    p_liveProgress.erase(key);
  else
    p_liveProgress[key] = std::make_pair(text, (double)time(0));
  // Progress comes only from a monitor that is heard.
  auto lost = p_contact.find(key);
  if (lost != p_contact.end() && lost->second > 0) {
    lost->second = -1;
    p_machineCheck.erase(key);
    contactChanged(url);
    return;
  }
  CalculationContextPanel *panel =
      dynamic_cast<CalculationContextPanel*>(p_contextPanel);
  if (panel && progressKey(panel->getUrl()) == key)
    panel->updateProgress();
  // The project table: that one cell, no rebuild (#254).
  if (ProjectContextPanel *table = dynamic_cast<ProjectContextPanel*>(p_contextPanel))
    table->updateProgress(url);
  if (SessionProjectContextPanel *spc =
          dynamic_cast<SessionProjectContextPanel*>(p_contextPanel))
    if (WorkflowPanel *wp = spc->getWorkflowPanel()) wp->resultsChanged(url);
}


void CalcMgr::forgetProgress(const EcceURL & url)
{
  p_liveProgress.erase(progressKey(url));
}


bool CalcMgr::liveProgress(const EcceURL & url, string & text,
                           double & received) const
{
  auto it = p_liveProgress.find(progressKey(url));
  if (it == p_liveProgress.end()) return false;
  text = it->second.first;
  received = it->second.second;
  return true;
}


//  The last jmPROG snapshot in a job monitor message file: messages are
//  \001, a sequence digit, a four-digit length and the payload, whose
//  newlines are \002 and whose fields are separated by \0.
static string lastProgressMessage(const string & raw)
{
  string last;
  size_t i = 0;
  while ((i = raw.find('\001', i)) != string::npos) {
    if (i + 6 > raw.size()) break;
    const size_t len = (size_t)atoi(raw.substr(i + 2, 4).c_str());
    const string payload = raw.substr(i + 6, len);
    i += 6 + len;
    if (payload.compare(0, 7, string("jmPROG", 6) + '\0') != 0) continue;
    last = payload.substr(7);
    for (char & c : last) if (c == '\002') c = '\n';
  }
  return last;
}


static bool copyStreamToFile(istream * is, const string & path)
{
  if (!is) return false;
  std::ofstream out(path.c_str(), std::ios::binary);
  out << is->rdbuf();
  delete is;
  return (bool)out;
}


void CalcMgr::backfillProgress(const EcceURL & url)
{
  const string key = progressKey(url);
  if (getenv("ECCE_NO_PROGRESS_BACKFILL") || !p_backfillTried.insert(key).second)
    return;
  string have;
  double at;
  if (liveProgress(url, have, at)) return;
  TaskJob * calc = dynamic_cast<TaskJob*>(EDSIFactory::getResource(url));
  if (!calc || !calc->application()) return;
  const string ecce = VDoc::getEcceNamespace();
  if (!calc->getProp(ecce + ":progress").empty()) return;
  if (calc->getState() < ResourceDescriptor::STATE_COMPLETED) return;

  string desc = calc->application()->parseDescriptor();
  if (desc.empty()) return;
  if (desc[0] != '/') desc = Ecce::codeFile(Ecce::CodeParsers, desc);
  const string monitor = string(Ecce::ecceHome()) + "/scripts/eccejobmonitor";

  //  What the job monitor of a live job reads: the parse file, and the
  //  program's own output as the second file.
  wxBusyCursor busy;
  const string base = wxFileName::CreateTempFileName("eccepg").ToStdString();
  const string work = base + ".d";
  if (base.empty() || !wxMkdir(work)) return;
  const string parse = base + ".parse", out2 = base + ".out";
  const bool haveParse = copyStreamToFile(
      calc->getDataFile(JCode::PARSE_OUTPUT), parse);
  const bool haveOut = copyStreamToFile(
      calc->getDataFile(JCode::PRIMARY_OUTPUT), out2);
  if (!haveParse && !haveOut) {
    wxRemoveFile(base);
    wxFileName::Rmdir(work, wxPATH_RMDIR_RECURSIVE);
    return;
  }

  vector<string> argv = {"python3", monitor, "-commType", "stdio",
      "-monitoringMode", "post", "-jobOutputFile", haveParse ? parse : out2};
  if (haveParse && haveOut) argv.insert(argv.end(), {"-jobOutputFile2", out2});
  argv.insert(argv.end(), {"-parseDescriptorFile", desc, "-parseTypes", "NONE",
      "-outputFile", base + ".res", "-calcName", "backfill",
      "-logFile", work + "/monitor.log", "-filesToTransfer", "",
      "-importDir", work + "/", "-progress", "1"});

  wxProcess * proc = new wxProcess(this);
  proc->Redirect();
  wxExecuteEnv env;
  env.cwd = work;
  const long pid = ewxExecute(argv, wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE, proc, &env);
  if (pid <= 0) {
    delete proc;
    wxRemoveFile(base);
    wxFileName::Rmdir(work, wxPATH_RMDIR_RECURSIVE);
    return;
  }
  //  The monitor reads standard input; end of input lets it run on.
  proc->CloseOutput();
  if (p_backfills.empty()) {
    Bind(wxEVT_END_PROCESS, [this](wxProcessEvent & ev) {
      finishProgressBackfill(ev.GetPid());
    });
  }
  p_backfills[pid] = std::make_pair(url, base);
}


void CalcMgr::finishProgressBackfill(long pid)
{
  auto it = p_backfills.find(pid);
  if (it == p_backfills.end()) return;
  const EcceURL url = it->second.first;
  const string base = it->second.second;
  p_backfills.erase(it);

  string raw;
  {
    std::ifstream in((base + ".res").c_str(), std::ios::binary);
    raw.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }
  //  Only the files that were written exist (older calculations have no
  //  parse file); wxRemoveFile would pop an error dialog for the rest.
  for (const string & f : {base, base + ".parse", base + ".out", base + ".res"})
    if (wxFileExists(f)) wxRemoveFile(f);
  wxFileName::Rmdir(base + ".d", wxPATH_RMDIR_RECURSIVE);

  const string text = lastProgressMessage(raw);
  JobProgress check;
  if (text.empty() || !check.parse(text)) return;
  if (Resource * res = EDSIFactory::getResource(url)) {
    vector<MetaDataResult> results(1);
    results[0].name = VDoc::getEcceNamespace() + ":progress";
    results[0].value = text;
    res->addProps(results);
  }
  //  Age 0: a finished calculation's box shows no age.
  p_liveProgress[progressKey(url)] = std::make_pair(text, 0.0);
  CalculationContextPanel * panel =
      dynamic_cast<CalculationContextPanel*>(p_contextPanel);
  if (panel && progressKey(panel->getUrl()) == progressKey(url))
    panel->updateProgress();
}


//  The Total energy column: the final energy the Progress box shows, in
//  Hartree. A MOPAC heat of formation is not a total energy, so it is left
//  out; so is anything unfinished or without a result.
string CalcMgr::totalEnergyCellText(Resource * resource) const
{
  PropertyTask *task = dynamic_cast<PropertyTask*>(resource);
  if (!task || !resource->hasAccess() ||
      ResourceUtils::stringToState(resource->getProp(
          VDoc::getEcceNamespace() + ":state")) < ResourceDescriptor::STATE_COMPLETED)
    return "";
  const FinalEnergy fe = finalEnergyOf(task);
  double hartree;
  if (!fe.found || fe.heat || !finalEnergyHartree(fe, &hartree)) return "";
  char buf[64];
  snprintf(buf, sizeof buf, "%.6f", fabs(hartree));
  return string(hartree < 0 ? "\xe2\x88\x92" : "") + buf;
}


string CalcMgr::progressCellText(Resource * resource) const
{
  if (!resource) return "";
  const string ecce = VDoc::getEcceNamespace();
  if (ResourceUtils::stringToState(resource->getProp(ecce + ":state")) !=
      ResourceDescriptor::STATE_RUNNING)
    return "";
  double lastHeard = 0;
  if (outOfContact(resource, lastHeard))
    return JobProgress::noContactText((double)time(0) - lastHeard);
  string text, live;
  double at = 0;
  if (liveProgress(resource->getURL(), live, at)) text = live;
  else text = resource->getProp(ecce + ":progress");
  JobProgress p;
  if (!p.parse(text)) return "";
  if (p.stalled() > 0) return JobProgress::stalledText(p.stalled());
  return p.shortLine();
}


void CalcMgr::contactUpdate(const EcceURL & url, const string & contact,
                            const string & progress)
{
  const string key = progressKey(url);
  if (contact.compare(0, 5, "lost ") == 0) {
    p_contact[key] = atof(contact.c_str() + 5);
  } else {
    p_contact[key] = -1;
    p_machineCheck.erase(key);
    if (contact.compare(0, 3, "ok ") == 0)
      p_checked[key] = atof(contact.c_str() + 3);
  }
  //  The snapshot it carries is the last one heard, not a new one: its
  //  age comes from the job store's stamp in it.
  if (!progress.empty()) {
    auto it = p_liveProgress.find(key);
    if (it == p_liveProgress.end() || it->second.first != progress)
      p_liveProgress[key] = std::make_pair(progress, 0.0);
  }
  contactChanged(url);
}


bool CalcMgr::outOfContact(Resource * resource, double & lastHeard,
                           bool queued) const
{
  if (!resource) return false;
  const string ecce = VDoc::getEcceNamespace();
  const ResourceDescriptor::RUNSTATE state =
      ResourceUtils::stringToState(resource->getProp(ecce + ":state"));
  if (state != ResourceDescriptor::STATE_RUNNING &&
      !(queued && state == ResourceDescriptor::STATE_SUBMITTED))
    return false;
  auto it = p_contact.find(progressKey(resource->getURL()));
  if (it != p_contact.end()) {
    lastHeard = it->second;
    return it->second > 0;
  }
  const string stored = resource->getProp(ecce + ":contact");
  if (stored.compare(0, 5, "lost ") != 0) return false;
  lastHeard = atof(stored.c_str() + 5);
  return lastHeard > 0;
}


double CalcMgr::lastChecked(Resource * resource) const
{
  if (!resource) return 0;
  auto it = p_checked.find(progressKey(resource->getURL()));
  if (it != p_checked.end()) return it->second;
  const string stored = resource->getProp(VDoc::getEcceNamespace() + ":contact");
  return stored.compare(0, 3, "ok ") == 0 ? atof(stored.c_str() + 3) : 0;
}


vector<string> CalcMgr::machineCheckLines(const EcceURL & url) const
{
  auto it = p_machineCheck.find(progressKey(url));
  return it == p_machineCheck.end() ? vector<string>() : it->second;
}


void CalcMgr::contactChanged(const EcceURL & url)
{
  const string key = progressKey(url);
  WxResourceTreeItemData *node = p_treeCtrl->findNode(url, false, false);
  if (node) p_treeCtrl->refreshState(node);
  CalculationContextPanel *panel =
      dynamic_cast<CalculationContextPanel*>(p_contextPanel);
  if (panel && progressKey(panel->getUrl()) == key) {
    panel->updateProgress();
    panel->updateLaunchInfo();
  }
  if (ProjectContextPanel *table = dynamic_cast<ProjectContextPanel*>(p_contextPanel))
    table->updateProgress(url);
}


void CalcMgr::progressAction(int action, WxResourceTreeItemData * itemData)
{
  if (!itemData) return;
  // After the click: the action can replace the panel, and with it the
  // button whose handler this is.
  const EcceURL url = itemData->getUrl();
  CallAfter([this, action, url]() {
    WxResourceTreeItemData *node = findNode(url, false, false);
    if (!node) return;
    if (action == 0) reconnectJob(node);
    else if (action == 1) checkJobOnMachine(node);
    else if (action == 2) tailOutputFile(node);
  });
}


void CalcMgr::applyQueuedUpdates()
{
  // Something waits for a login and holds a calculation: a removal queued
  // before that must not free it.
  WxJMSSubscriber *subscriber = dynamic_cast<WxJMSSubscriber*>(wxTheApp);
  if (subscriber && subscriber->deferring()) {
    if (p_updateTimer && !p_queuedUpdates.empty()) p_updateTimer->StartOnce(150);
    return;
  }
  std::vector<std::pair<UpdateKind, string> > todo;
  todo.swap(p_queuedUpdates);
  if (todo.empty()) return;
  p_testBatches++;
#ifdef __WXMSW__
  wxWindowUpdateLocker freeze(this);   // not on GTK3, see FrameHold
#endif
  for (size_t i = 0; i < todo.size(); i++) {
    p_testApplied++;
    EcceURL url(todo[i].second);
    if (todo[i].first == UPDATE_ADDED) updateAddNode(url);
    else if (todo[i].first == UPDATE_ADDED_SELECT) updateAddNode(url, true);
    else if (todo[i].first == UPDATE_REMOVED) updateRemoveNode(url);
    else updateUrl(url);
  }
  // Here and not in each tool: a Viewer's tab must follow the job also when
  // its Editor is not open.
  ToolTabs::refreshStates();
}


/**
 * Refresh the context panel and tree ctrl when the resource associated with
 * the URL got added
 */
void CalcMgr::updateAddNode(const EcceURL & url, bool select)
{
  if (findNode(url.getParent(), false, false)) {
    p_treeCtrl->addToTree(url);
  
    if (url.getParent() == p_treeCtrl->getSelection()->getUrl()) {
      setContextPanel();
      if (select && p_contextPanel) p_contextPanel->selectResource(url);
    }
  }
}


/**
 * Refresh the context panel and tree ctrl when the resource associated with
 * the URL got removed
 */
void CalcMgr::updateRemoveNode(const EcceURL & url)
{
  if (findNode(url, false, false)) {
    //    startDisabler();
    p_treeCtrl->removeFromTree(url, false);
    if (url.getParent() == p_treeCtrl->getSelection()->getUrl())
      setContextPanel();
    //    stopDisabler();
  }
}


/**
 *
 */
void CalcMgr::updateBookmarkMenu()
{
  startDisabler();

  wxMenu* bookmarkMenu = new wxMenu;
  bookmarkMenu->Append(wxID_ADD_BOOKMARK, _("&Add to Bookmarks\tCtrl+D"),
                       _T(""), wxITEM_NORMAL);
  bookmarkMenu->Append(wxID_MANAGE_BOOKMARK, _("&Manage Bookmarks..."),
                       _T(""), wxITEM_NORMAL);
  bookmarkMenu->AppendSeparator();

  for (int i=0; i<p_bookmarkEditor->getSize(); i++) {
    bookmarkMenu->Append(ID_BOOKMARK_BASE+i,
                         p_bookmarkEditor->getBookmarkName(i),
                         p_bookmarkEditor->getBookmarkUrl(i),
                         wxITEM_NORMAL);
  }
  
  wxMenuBar * menuBar = ownMenuBar();
  int pos = menuBar->FindMenu(_("Bookmarks"));
  delete menuBar->Replace(pos, bookmarkMenu, _("&Bookmarks"));
  // wxOSX's Replace leaves the new menu untitled (empty title in the bar, #1127).
  menuBar->SetMenuLabel(pos, _("&Bookmarks"));

  stopDisabler();
}


void CalcMgr::setMessage(const string & message,
                         WxFeedback::Severity severity,
                         bool clear)
{
  p_lastMessage = message;
  p_feedback->setMessage(message, severity, clear);
}


/**
 * A wrapper for the util function findNode in treectrl.
 * @param targetUrl target url to be found.
 * @param openWhenFound whether open the target node in the tree, default true.
 * @param loadFromServer if not in the tree, whether load children from server,
 *                       default true.
 */
WxResourceTreeItemData * CalcMgr::findNode(const EcceURL &targetUrl,
                                           bool openWhenFound,
                                           bool loadFromServer)
{
  return p_treeCtrl->findNode(targetUrl, openWhenFound, loadFromServer);
}


//  A calculation, or the study holding it, copied in after the tree read its
//  folder is not among the cached children. Re-read from the nearest ancestor
//  the tree knows, since the direct parent may itself be missing (#721).
WxResourceTreeItemData * CalcMgr::findNodeFresh(const EcceURL &targetUrl,
                                                bool openWhenFound)
{
  WxResourceTreeItemData *item = findNode(targetUrl, openWhenFound, true);
  if (item) return item;
  EcceURL up = targetUrl;
  for (int depth = 0; depth < 32; depth++) {
    EcceURL next = up.getParent();
    if (next.toString() == up.toString()) break;
    up = next;
    //  Above the server roots the URL is empty, which is the hidden root's:
    //  it has no resource to refresh (a path outside the data crashed, #814).
    if (up.toString().empty()) break;
    WxResourceTreeItemData *known = findNode(up, false, true);
    if (known && known->getResource()) {
      p_treeCtrl->refresh(known);
      return findNode(targetUrl, openWhenFound, true);
    }
  }
  return 0;
}



// ---- Import as Calculation (#1092) ----------------------------------------

namespace {

// Chunk size of a staged SSH read; small files go in one piece.
const unsigned long STAGE_CHUNK = 8UL * 1024 * 1024;
// What the recogniser reads of a remote file: its banner is at the top.
const unsigned long RECOGNISE_BYTES = 1024UL * 1024;

bool isPlainFile(const EcceURL& url)
{
  Resource *res = EDSIFactory::getResource(url);
  return res && res->getDescriptor() && res->getDescriptor()->getName() == "document";
}

// Writes bytes [0, limit) of url (all when limit is 0) to path.
bool stageTo(const EcceURL& url, const string& path, unsigned long limit,
             const std::function<bool(unsigned long, unsigned long)>& progress)
{
  EDSI *edsi = EDSIFactory::getEDSI(url);
  if (!edsi) return false;
  std::ofstream out(path.c_str(), std::ios::binary);
  bool ok = out.good();
  const unsigned long size = ok ? edsi->getDataSetSize() : 0;
  const unsigned long want = (limit && size > limit) ? limit : size;
  if (ok && want <= STAGE_CHUNK && want == size) {
    ok = edsi->getDataSet(out);
  } else if (ok) {
    for (unsigned long at = 0; ok && at < want; at += STAGE_CHUNK) {
      ok = edsi->getDataSubSet(out, (int)at,
                               (int)std::min(STAGE_CHUNK, want - at));
      if (ok && progress && !progress(at + STAGE_CHUNK, want)) ok = false;
    }
  }
  out.close();
  delete edsi;
  return ok && out.good();
}

// "user@host:/path" for an sftp URL, the plain path for a file URL.
string originOf(const EcceURL& url)
{
  string user, host, path;
  if (SftpEDSI::parseURL(url.toString(), user, host, path))
    return (user.empty() ? "" : user + "@") + host + ":" + path;
  return url.getPath();
}

}


string CalcMgr::importableCode(const EcceURL& file, string& message,
                               const JobParser::ReadFn& read)
{
  if (!isPlainFile(file)) { message = "not a file"; return ""; }
  const string key = file.toString();
  auto seen = p_importCodes.find(key);
  if (seen != p_importCodes.end()) return seen->second;
  string code;
  if (file.getProtocol() == "file") {
    code = JobParser::importCode(file.getPath(), message, read);
    if (code.empty() && message == JobParser::IMPORT_CANCELLED) return code;
  } else {
    SDirectory *dir = TempStorage::getTempDirectory("ecce-recognise");
    TempStorage::JobDirGuard guard(dir->path());
    const string tmp = dir->path() + "/head";
    if (stageTo(file, tmp, RECOGNISE_BYTES, 0))
      code = JobParser::importCode(tmp, message);
    else
      message = "The file cannot be read.";
    delete dir;
  }
  p_importCodes[key] = code;
  return code;
}


bool CalcMgr::isRunFolder(const EcceURL& folder)
{
  if (isPlainFile(folder)) return false;
  Resource *res = EDSIFactory::getResource(folder);
  vector<Resource*> *kids = res ? res->getChildren() : 0;
  for (size_t i = 0; kids && i < kids->size(); i++)
    if ((*kids)[i]->getName().compare(0, 8, "submit__") == 0) return true;
  return false;
}


EcceURL CalcMgr::runFolderOutput(const EcceURL& folder, string& note,
                                 string& message)
{
  note.clear();
  Resource *res = EDSIFactory::getResource(folder);
  vector<Resource*> *kids = res ? res->getChildren() : 0;
  string job;   // the name in submit__<name>
  for (size_t i = 0; kids && i < kids->size(); i++) {
    const string k = (*kids)[i]->getName();
    if (job.empty() && k.compare(0, 8, "submit__") == 0) job = k.substr(8);
  }
  struct Found { Resource *res; string name; long when; };
  vector<Found> found;
  for (size_t i = 0; kids && i < kids->size(); i++) {
    Resource *k = (*kids)[i];
    const string name = k->getName();
    if (name.compare(0, 8, "submit__") == 0 || !isPlainFile(k->getURL())) continue;
    string why;
    if (importableCode(k->getURL(), why).empty()) continue;
    long when = 0;
    if (TDateTime *d = k->getModifiedDate()) { when = d->toSeconds(); delete d; }
    found.push_back(Found{k, name, when});
  }
  if (found.empty()) {
    message = "No output of a code was found in " + originOf(folder) + ".";
    return EcceURL();
  }
  //  The output named like the job first; among several, the newest.
  vector<Found> named;
  for (size_t i = 0; i < found.size(); i++) {
    const string stem = found[i].name.substr(0, found[i].name.rfind('.'));
    if (!job.empty() && stem == job) named.push_back(found[i]);
  }
  vector<Found> &pool = named.empty() ? found : named;
  size_t best = 0;
  for (size_t i = 1; i < pool.size(); i++)
    if (pool[i].when > pool[best].when ||
        (pool[i].when == pool[best].when && pool[i].name < pool[best].name))
      best = i;
  if (pool.size() > 1 || found.size() > 1) {
    note = "Several outputs in the folder; took " + pool[best].name +
           (named.empty() ? ", the newest" : ", the one named like the job's submit script");
    string others;
    for (size_t i = 0; i < found.size(); i++)
      if (found[i].res != pool[best].res) others += " " + found[i].name;
    note += "; not taken:" + others + ".";
  }
  return pool[best].res->getURL();
}


string CalcMgr::importFileAsCalc(const EcceURL& folderOrFile, const EcceURL& project)
{
  EcceURL file = folderOrFile;
  string folderNote;
  if (isRunFolder(folderOrFile)) {
    string why;
    file = runFolderOutput(folderOrFile, folderNote, why);
    if (file.toString().empty()) return why;
    if (!folderNote.empty()) setMessage(folderNote, WxFeedback::INFO);
  }
  string why;
  string code;
  if (!waitFor([&](ReconnectSelected::Wait& wait) {
        code = importableCode(file, why, wait.remote());
      })) return WINDOW_GONE;
  if (code.empty()) return why.empty() ? "not a recognised output" : why;

  string path = file.getPath();
  SDirectory *stage = 0;
  std::unique_ptr<TempStorage::JobDirGuard> stageGuard;
  if (file.getProtocol() != "file") {
    // The importer's job store reads the staged files after this returns,
    // so the folder is a job folder: eccejobmaster and the stale-folder
    // sweep remove it, not this function.
    stage = TempStorage::getTempJobDirectory("import-file");
    stageGuard.reset(new TempStorage::JobDirGuard(stage->path()));
    const string name = file.getFilePathTail();
    const bool gui = !getenv("ECCE_TEST_ORGANIZER");
    wxStopWatch clock;
    ewxProgressDialog *pd = 0;
    bool cancelled = false;
    auto progress = [&](unsigned long done, unsigned long total) {
      if (!gui) return true;
      const string text = "Copying " + name + ": " +
          std::to_string(std::min(done, total) / 1024) + " of " +
          std::to_string(total / 1024) + " kB";
      if (!pd && clock.Time() > 500)
        pd = new ewxProgressDialog("Import as Calculation", text, 100, this,
                                   wxPD_APP_MODAL | wxPD_CAN_ABORT | wxPD_ELAPSED_TIME);
      if (!pd) return true;
      wxYieldIfNeeded();
      const bool go = pd->Update(total ? (int)(100.0 * std::min(done, total) / total) : 0,
                                 text);
      if (!go) cancelled = true;
      return go;
    };
    path = stage->path() + "/" + name;
    bool ok = stageTo(file, path, 0, progress);
    // Companions: files beside it named <stem>.*, as a .hess or .fchk is.
    if (ok) {
      const string stem = name.substr(0, name.rfind('.'));
      Resource *folder = EDSIFactory::getResource(file.getParent());
      vector<Resource*> *kids = folder ? folder->getChildren() : 0;
      for (size_t i = 0; kids && ok && i < kids->size(); i++) {
        const string kid = (*kids)[i]->getName();
        if (kid == name || kid.compare(0, stem.size() + 1, stem + ".") != 0 ||
            !isPlainFile((*kids)[i]->getURL()))
          continue;
        ok = stageTo((*kids)[i]->getURL(), stage->path() + "/" + kid, 0,
                     progress);
      }
    }
    delete pd;
    if (!ok) {
      delete stage;
      return cancelled ? "Cancelled." : "The file could not be copied from " +
                                         originOf(file) + ".";
    }
  }

  if (stageGuard) stageGuard->keep();
  p_importProject = project;
  p_lastImported = 0;
  p_lastImportOk = false;
  p_lastImportMsg.clear();
  const bool here = waitFor([&](ReconnectSelected::Wait& wait) {
    WxCalcImport::importFile(path, this, wait.remote());
  });
  delete stage;
  if (!here) return WINDOW_GONE;
  p_importProject = EcceURL();
  if (!p_lastImportOk) {
    return p_lastImportMsg.empty() ? string("The import failed.") : p_lastImportMsg;
  }
  if (p_lastImported)
    p_lastImported->addProp(VDoc::getEcceNamespace() + ":annotation",
                            "Imported from " + originOf(file) +
                            (folderNote.empty() ? "" : ". " + folderNote));
  return "";
}


string CalcMgr::importFilesAsCalcs(const vector<EcceURL>& files, EcceURL project)
{
  string skipped;
  size_t done = 0;
  for (size_t i = 0; i < files.size(); i++) {
    string why = importFileAsCalc(files[i], project);
    if (why == WINDOW_GONE) return why;
    if (why.empty()) { done++; continue; }
    skipped += "\n  " + files[i].getFilePathTail() + ": " + why;
  }
  if (!skipped.empty() && files.size() > 1)
    return std::to_string(done) + " imported; skipped:" + skipped;
  if (!skipped.empty()) return skipped.substr(skipped.find(": ") + 2);
  return "";
}


// The menu item: pick the project (last used, else the selected one), then
// import every selected file; refusals come in one message.
void CalcMgr::onImportAsCalc()
{
  getSelection();
  const vector<EcceURL> files = p_currentSelection;
  if (files.empty()) return;
  Preferences prefs("Organizer");
  string last;
  prefs.getString("ImportFile.Project", last);
  EcceURL start = files[0].getParent();
  if (!last.empty() && EDSIFactory::getResource(EcceURL(last))) start = EcceURL(last);
  FolderChooserDialog dlg(this, _("Import as Calculation"),
      _("Import into this project:"), p_treeCtrl, start,
      [](const EcceURL& dest) {
        Resource *r = EDSIFactory::getResource(dest);
        return (r && r->getDescriptor() &&
                r->getDescriptor()->getName() == "project")
                   ? string("") : string("Choose a project.");
      });
  if (dlg.ShowModal() != wxID_OK) return;
  const EcceURL project = dlg.selectedUrl();
  prefs.setString("ImportFile.Project", project.toString());
  prefs.saveFile();
  startDisabler();
  const string why = importFilesAsCalcs(files, project);
  if (why == WINDOW_GONE) return;
  stopDisabler();
  if (!why.empty()) tellRefusal(why);
}


///////////////////// WxCalcImportClient virtuals ///////////////////////////

///////////////////////////////////////////////////////////////////////////
// Create an IPropCalculation object from the current url.  This is where
// the imported calc will be located.
///////////////////////////////////////////////////////////////////////////
TaskJob *CalcMgr::getContainer(const string& name)
{
  TaskJob *ret = 0;

  // get tree item data
  WxResourceTreeItemData *itemData = p_treeCtrl->getSelection();
  // Import as Calculation names its project; the selection is a file.
  if (!p_importProject.toString().empty())
    itemData = findNode(p_importProject, false, true);   // 0: removed meanwhile

  // getSelection() returns 0 when nothing is selected, and this used to
  // dereference it immediately. It was unreachable while the Import menu
  // entry was only offered for a selected "project"; now that the entry is
  // always offered (see getFileMenu), it is not.
  //
  // Returning 0 is the documented contract here: WxCalcImport checks for it
  // and reports "Can't access or write to the specified parent project for
  // the import", which is the right message for "you have not told me
  // where to put it".
  if (itemData == (WxResourceTreeItemData*)0) {
    return ret;
  }

  // Since f85eaae (#97) the import entry is offered regardless of what is
  // selected, but this used to createChild() straight under the current
  // selection -- so with a calculation selected, the import completed but
  // landed the new calc nested inside that calc. That is invisible: calc
  // nodes aren't expandable, so the imported calc simply never appeared
  // (#44). Walk up from the selection to the nearest enclosing "project"
  // node instead.
  WxResourceTreeItemData *projData = itemData;
  Resource *projRes = projData->getResource();

  while (projRes != (Resource*)0 &&
         projRes->getDescriptor() != (ResourceType*)0 &&
         projRes->getDescriptor()->getName() != "project" &&
         // an example workflow's steps are imported into the session itself
         !(p_batchImport &&
           projRes->getDescriptor()->getName() == "workflow")) {
    WxResourceTreeItemData *parentData = p_treeCtrl->getParent(projData);

    // getParent() returns the node itself once it reaches the server
    // root -- nowhere higher to go, so give up rather than loop forever.
    if (parentData == projData || parentData == (WxResourceTreeItemData*)0) {
      projData = (WxResourceTreeItemData*)0;
      break;
    }

    projData = parentData;
    projRes = (projData != (WxResourceTreeItemData*)0) ?
              projData->getResource() : (Resource*)0;
  }

  if (projData == (WxResourceTreeItemData*)0 || projRes == (Resource*)0) {
    return ret;
  }

  // make resource
  Resource *itemDataRes = projRes;
  Resource *childRes = 0;

  if (itemDataRes != 0) {

    try {
      childRes = itemDataRes->createChild(name,
              ResourceDescriptor::RT_VIRTUAL_DOCUMENT,
              ResourceDescriptor::CT_CALCULATION,
              ResourceDescriptor::AT_UNDEFINED);
    }
    catch (InvalidException& ex) {
      // create resource failed, let it fall through
      //cerr << "EDSIFactory::createResource failed :: " << ex.what() << endl;
    }

    if (childRes != 0) {
      if (!p_batchImport) {
        p_treeCtrl->refresh(projData);
        setContextPanel();
      }

      ret = dynamic_cast<TaskJob*>(childRes);
    }
  }

  return ret;
}


// A step of an example workflow becomes a member of its session, and the
// links of workflow.txt are made as soon as both ends are members.
void CalcMgr::joinExampleWorkflow(Resource *step)
{
  if (!step || p_flowSources.empty()) return;
  Session *wf = dynamic_cast<Session*>(
      EDSIFactory::getResource(step->getURL().getParent()));
  if (!wf || !wf->getDescriptor() ||
      wf->getDescriptor()->getName() != "workflow")
    return;
  try {
    vector<Resource*> members = wf->getMembers();
    auto same = [](const Resource *a, const Resource *b) {
      return a->getURL() == b->getURL();
    };
    bool isMember = false;
    for (Resource *m : members) if (same(m, step)) isMember = true;
    if (!isMember) {
      wf->addMember(step);
      members = wf->getMembers();
    }
    auto member = [&](const string &name) -> Resource * {
      for (Resource *m : members) if (m->getName() == name) return m;
      return 0;
    };
    for (const auto &l : p_flowSources)
      for (const auto &src : l.second) {
        Resource *to = member(l.first), *from = member(src.first);
        if (!to || !from) continue;
        bool linked = false;
        // fresh each time: addLink() may rebuild the link objects
        for (Session::Link *k : wf->getLinks())
          if (same(k->source, from) && same(k->target, to) &&
              k->linkName == src.second) linked = true;
        if ((same(to, step) || same(from, step)) && !linked)
          wf->addLink(from, to, Session::INPUT_PROVIDER, src.second);
      }
    wf->saveLinkbase();
    // "!key" in workflow.txt: the roles the Rate box looks for
    auto key = p_flowKeys.find(step->getName());
    if (key != p_flowKeys.end()) {
      const string ns = VDoc::getEcceNamespace();
      step->addProp(ns + ":recipe.key", key->second.first);
      step->addProp(ns + ":recipe.thermo", key->second.second ? "1" : "0");
    }
    // "+hess" in workflow.txt: the step reads the Hessian of its source
    for (const auto &l : p_flowSources) {
      auto hess = p_flowHessian.find(l.first);
      if (hess == p_flowHessian.end() || l.second.empty()) continue;
      Resource *to = member(l.first), *from = member(l.second[0].first);
      if (!to || !from) continue;
      if (!same(to, step) && !same(from, step)) continue;
      TaskJob *target = dynamic_cast<TaskJob*>(to);
      string why;
      if (target && !target->hasHessianInput() &&
          !OrbitalGuess::attachHessianFile(target, hess->second,
                                           from->getName(), why))
        cerr << "Organizer: example workflow: " << to->getName()
             << ": " << why << endl;
    }
  } catch (InvalidException &ex) {
    cerr << "Organizer: example workflow: " << ex.what() << endl;
  }
}

void CalcMgr::importValidationComplete(TaskJob *ipc, bool status,
                                       string message)
{
  p_lastImported = ipc;
  p_lastImportOk = status;
  p_lastImportMsg = message;
  if (getenv("ECCE_TEST_CALCIMPORT")) {
    fprintf(stderr, "ECCE_TEST_CALCIMPORT: %s, code %s: %s\n",
            status ? "imported" : "refused",
            (ipc && ipc->application()) ? ipc->application()->name().c_str()
                                        : "-",
            message.c_str());
  }
  if (!status) {
    if (ipc != 0) {
      // Lisong, this is where the task is deleted if the import failed
      // Just need it to update/refresh the right hand panel
      EcceURL url = ipc->getURL();
      string ct = ResourceUtils::contentTypeToString(ipc->getContentType());
      if (p_treeCtrl->removeFromTree(url, true)) {
        notifyRemove(url.toString(), ct);
      }
      else {
        string msg = "Unable to delete ";
        msg += url.toString();
        msg += ".";
        setMessage(msg, WxFeedback::ERROR);
      }
    }
    if (p_batchImport && p_batchError.empty())
      p_batchError = message;
    setMessage(message, WxFeedback::ERROR);
  } else {
    if (message != "")
      setMessage(message, WxFeedback::WARNING);

    // The new calc's parent is wherever getContainer() actually put it
    // (the enclosing project, not necessarily what was selected -- #44),
    // so find and refresh that node from the calc's own URL rather than
    // assuming the tree selection didn't move in the meantime.
    WxResourceTreeItemData *parentData =
      p_treeCtrl->findNode(ipc->getURL().getParent(), false, false);

    string parentName = (parentData != (WxResourceTreeItemData*)0 &&
                         parentData->getResource() != (Resource*)0) ?
                         parentData->getResource()->getName() : "";

    message = "Calculation output currently being imported into ";
    if (parentName != "") {
      message += parentName + "/";
    }
    message += ipc->getName() + ".";
    setMessage(message, WxFeedback::INFO);

    // get the parent of the calculation
    if (p_batchImport) {
      // openExampleSet() rebuilds the project's subtree once, at the end.
    } else if (parentData != (WxResourceTreeItemData*)0) {
      p_treeCtrl->refresh(parentData);
    }
    else {
      p_treeCtrl->refresh(p_treeCtrl->getSelection());
    }
    if (!p_batchImport)
      setContextPanel();

    // let the world know this calculation was created/imported
    notifyCreate(ipc->getURL().toString());

    joinExampleWorkflow(ipc);
    if (p_batchImport)
      return;

    // Select the new calculation, as a calculation made with New is
    // selected (OnNewResourceClick); otherwise the work area stays on
    // whatever folder was selected and the import looks lost.
    if (findNode(ipc->getURL(), true, true) != 0) {
      if (getenv("ECCE_TEST_CALCIMPORT")) {
        WxResourceTreeItemData *sel = p_treeCtrl->getSelection();
        fprintf(stderr, "ECCE_TEST_CALCIMPORT: selected %s\n",
                sel ? sel->getUrl().toString().c_str() : "-");
        // What the finished import stored, read back after the job store
        // has parsed the output (it sets the state to Loaded last).
        if (getenv("ECCE_TEST_IMPORTREPORT")) {
          // Wait for the store's own end (Loaded, or a failed state), not a
          // fixed time: on a busy host it can take minutes. The bound only
          // keeps a dead store from hanging the test (#1364).
          // getState() is -1 before the store writes one, hence int.
          auto storeEnded = [ipc]() {
            const int s = (int)ipc->getState();
            return s >= (int)ResourceDescriptor::STATE_LOADED &&
                   s < (int)ResourceDescriptor::NUMBER_OF_STATES;
          };
          int waited = 0;
          for (; waited < 600 && !storeEnded(); waited++) {
            wxMilliSleep(1000);
            wxYield();
          }
          fprintf(stderr, "ECCE_TEST_IMPORTREPORT: store %s after %d s\n",
                  storeEnded() ? "ended" : "still running", waited);
          ChemistryTask *chem = dynamic_cast<ChemistryTask*>(ipc);
          ICalculation *icalc = dynamic_cast<ICalculation*>(ipc);
          Fragment *frag = chem ? chem->fragment() : 0;
          TGBSConfig *cfg = icalc ? icalc->gbsConfig() : 0;
          fprintf(stderr, "ECCE_TEST_IMPORTREPORT: state %d pointgroup %s "
                  "multiplicity %d basis '%s' ecp '%s' spherical %s\n",
                  (int)ipc->getState(),
                  frag ? frag->pointGroup().c_str() : "-",
                  icalc ? (int)icalc->spinMultiplicity() : -1,
                  cfg ? cfg->name().c_str() : "-",
                  cfg ? cfg->ecpName().c_str() : "-",
                  cfg ? (cfg->coordsys() == TGaussianBasisSet::Spherical
                         ? "yes" : "no") : "-");
          // The stored stdout and progress record of an import with a
          // companion output (NWChem's .out beside the .eprint trace).
          {
            TaskJob *tj = dynamic_cast<TaskJob*>(ipc);
            TypedFile po;
            if (tj) tj->getDataFile(JCode::PRIMARY_OUTPUT, po);
            fprintf(stderr, "ECCE_TEST_IMPORTREPORT: output '%s' progress %d\n",
                    tj ? po.name().c_str() : "-",
                    (tj && !tj->getProp(VDoc::getEcceNamespace() +
                                        ":progress").empty()) ? 1 : 0);
          }
          // The numbers the viewer's Basis Set summary section shows.
          if (frag && cfg && !cfg->empty()) {
            TagCountMap *tc = frag->tagCountsSTL();
            if (tc) {
              fprintf(stderr, "ECCE_TEST_IMPORTREPORT: functions %d "
                      "primitives %d\n", (int)cfg->num_functions(*tc),
                      (int)cfg->num_primitives(*tc));
              delete tc;
            }
          }
          // Orbitals stored by the import (#981); the property cache owns them.
          {
            PropertyTask *pt = dynamic_cast<PropertyTask*>(ipc);
            fprintf(stderr, "ECCE_TEST_IMPORTREPORT: mo %d orbsym %d\n",
                    (pt && pt->getProperty("MO")) ? 1 : 0,
                    (pt && pt->getProperty("ORBSYM")) ? 1 : 0);
          }
          delete frag;
          delete cfg;
        }
        // Reset for Rerun on the imported calculation must refuse it.
        if (getenv("ECCE_TEST_RESETIMPORTED")) {
          // The job monitor sets Loaded after the import; this process
          // exits first, so set it as the monitor would.
          ipc->setState(ResourceDescriptor::STATE_LOADED);
          resetForRerun();
          TaskJob *t = dynamic_cast<TaskJob*>(ipc);
          fprintf(stderr, "ECCE_TEST_RESETIMPORTED: state after %s\n",
                  t && t->getState() == ResourceDescriptor::STATE_LOADED
                      ? "Loaded" : "changed");
        }
      }
    }
  }
  setContextPanel();
}


//  A top menu's state is set only when it changes: wxMSW redraws the whole
//  menu bar for every EnableTop().  `changed` says the bar needs a redraw.
static void enableTopMenu(wxMenuBar *bar, const wxString& title, bool enable,
                          bool& changed)
{
  const int pos = bar->FindMenu(title);
  if (pos != wxNOT_FOUND && bar->IsEnabledTop(pos) != enable) {
    bar->EnableTop(pos, enable);
    changed = true;
  }
}


//  Menu items and tools are only touched when their state changes, so a
//  selection that changes nothing redraws nothing (#296).
static void enableMenuItem(wxMenuBar *bar, int id, bool enable)
{
  if (bar->FindItem(id) && bar->IsEnabled(id) != enable)
    bar->Enable(id, enable);
}


static void enableTool(wxToolBar *bar, int id, bool enable)
{
  if (bar && bar->FindById(id) && bar->GetToolEnabled(id) != enable)
    bar->EnableTool(id, enable);
}


//  While frozen, wxMSW does not redraw the menu bar for each item rebuilt.
//  Its titles are the only part on screen, so the bar is redrawn after the
//  hold only when one of them changed state.
struct CalcMgr::MenuBarHold {
  wxMenuBar *bar;
  bool& titlesChanged;
  //  MSW only, as FrameHold: a frozen GTK3 menu bar is painted black.
#ifdef __WXMSW__
  MenuBarHold(wxMenuBar *b, bool& changed) : bar(b), titlesChanged(changed)
    { if (bar) bar->Freeze(); }
#else
  MenuBarHold(wxMenuBar *, bool& changed) : bar(0), titlesChanged(changed) {}
#endif
  ~MenuBarHold() {
    if (!bar) return;
    bar->Thaw();
    if (!bar->IsFrozen() && titlesChanged) {
      titlesChanged = false;
      bar->Refresh();
    }
  }
};


void CalcMgr::onSelectionChange(bool selectInTree)
{
  //  The menu bar is not one of the frame's children; wxMSW redraws it for
  //  every item added or removed (half a menu bar on screen) unless frozen.
  //  Thawing does not repaint it on MSW (it has no window of its own), so
  //  the hold redraws it when a title changed state (Run Mgmt drawn
  //  disabled for a completed calculation otherwise).
  MenuBarHold holdMenus(ownMenuBar(), p_menuTitlesChanged);
  //  The summary pane is replaced and the tree and toolbar change in one
  //  go; on MSW each step was painted (an empty pane, then half of it).
  //  Released before the menu bar, so its repaint is not swallowed.  On
  //  MSW the thaw only invalidates, and each child then painted on its own
  //  turn (the run-state legend a frame after the summary); paint them all
  //  at once.
  //  Not when the selection came from the project table (selectInTree
  //  false): nothing in the frame is rebuilt then, and the thaw's repaint
  //  of every child made the table and summary flash on each click.
  std::unique_ptr<FrameHold> hold;
  if (selectInTree)
    hold.reset(new FrameHold(this));
  wxMenuBar * menuBar = ownMenuBar();
  WxResourceTreeItemData *itemData = 0;

  if (selectInTree && !p_applyingListing && startListing()) return;

  if (selectInTree) {
    // One Batch for the tree's listing, the desk and the auto-refresh stamp:
    // on an SSH folder they share one remote script instead of three (#1273).
    SftpEDSI::Batch sftpBatch;
    // Start disabler since loading children may take some time.
    startDisabler();

    itemData = p_treeCtrl->getSelection();
    
    bool isCollection = p_treeCtrl->setExpandable(itemData);
    if (isCollection)
      p_treeCtrl->loadChildren(itemData);
    
    setContextPanel();

    // Add the current node to the history list, HistoryList should be smart
    // enough to figure out whether this is revisiting using back-forth or a
    // new selection.
    wxMenu * historyMenu = menuBar->GetMenu(menuBar->FindMenu(_("Go")));
    getHistoryMenu(*historyMenu, itemData);
    
    // Enable/Disable the tool buttons based on the selection
    p_toolBar->EnableTool(wxID_UP, p_treeCtrl->GetRootItem() !=
                          p_treeCtrl->GetItemParent(p_treeCtrl->GetSelection()));
    p_toolBar->EnableTool(wxID_BACKWARD, p_hlist->canMoveBack());
    p_toolBar->EnableTool(wxID_FORWARD, p_hlist->canMoveForward());

    p_toolBar->EnableTool(wxID_UPLOAD, isCollection);
    
    EDSIServerCentral servers;
    EcceURL url = itemData->getUrl();
    p_feedback->setContextLabel(servers.mapURLtoName(url));
    
    // Move this out so that file menu will always get updated.
    // Doing this because of the Session require prepare as the first task.
    // wxMenu * fileMenu = menuBar->GetMenu(menuBar->FindMenu(_("File")));
    // getFileMenu(*fileMenu, itemData);

    stopDisabler();
    autoRefreshArm();
  }

  //  The menus follow the selection once it has settled: a Shift range or
  //  a click that moves the selection reports every step, and rebuilding
  //  Run Mgmt, Tools and File for each made the top menus flicker between
  //  enabled and greyed on MSW.
#ifdef __WXMSW__
  if (!p_menusPending) {
    p_menusPending = true;
    CallAfter([this]() {
      p_menusPending = false;
      updateSelectionMenus();
    });
  }
#else
  updateSelectionMenus();
#endif
}


void CalcMgr::updateSelectionMenus()
{
  //  A job that ends while a menu is down comes here too, and the menus are
  //  emptied below: wait until the menu has closed.
  if (ewxMenuBarOpen(ownMenuBar())) {
    if (p_menusWait) return;
    p_menusWait = true;
    wxWeakRef<CalcMgr> here(this);
    (new OnceTimer([here]() {
      if (!here) return;
      here->p_menusWait = false;
      here->updateSelectionMenus();
    }))->StartOnce(200);
    return;
  }
  MenuBarHold holdMenus(ownMenuBar(), p_menuTitlesChanged);
  wxMenuBar * menuBar = ownMenuBar();
  WxResourceTreeItemData * itemData = p_treeCtrl->getSelection();
  wxMenu * fileMenu = menuBar->GetMenu(menuBar->FindMenu(_("File")));
  getFileMenu(*fileMenu, itemData);

  
  if (p_listing || !getSelection()) {
    // Several calculations: Run Mgmt offers only the batch launch.  While a
    // folder is being listed nothing is selected yet that menus could act on.
    bool allCalcs = !p_listing && p_currentSelection.size() > 1;
    for (size_t i = 0; allCalcs && i < p_currentSelection.size(); i++) {
      WxResourceTreeItemData *n = findNode(p_currentSelection[i], false, true);
      allCalcs = n && dynamic_cast<TaskJob*>(n->getResource());
    }
    wxMenu *rm = menuBar->GetMenu(menuBar->FindMenu(_("Run Mgmt")));
    clearMenu(*rm);
    if (allCalcs) {
      rm->Append(wxID_LAUNCH_SELECTED, _("Launch Selected..."));
      rm->Append(wxID_RECONNECT_SELECTED, _("Reconnect Selected..."))
          ->Enable(anyReconnectable(p_currentSelection));
      rm->Append(wxID_TERMINATE_SELECTED, _("Terminate Selected..."));
      rm->Append(wxID_REPARSE_OUTPUTS, _("Re-Parse Outputs"));
    }
    enableTopMenu(menuBar, _("Run Mgmt"), allCalcs, p_menuTitlesChanged);
    // A pair needs the comparison tools even though ordinary launchers
    // act on a single calculation.
    wxMenu *tools = menuBar->GetMenu(menuBar->FindMenu(_("Tools")));
    clearMenu(*tools);
    addGlobalTools(*tools);
    SeedMenus::apply(tools);
    // Global tools do not depend on a calculation selection. Keep the menu
    // available even when there is no selection (or a multi-selection other
    // than the pair used by comparison tools).
    enableTopMenu(menuBar, _("Tools"), true, p_menuTitlesChanged);
    enableMenuItem(menuBar, wxID_CHANGE_ACCESS, false);
    enableMenuItem(menuBar, wxID_RENAME, false);
    enableMenuItem(menuBar, wxID_VIEW_PROPERTY, false);
    enableMenuItem(menuBar, wxID_ANNOTATION, false);
    enableMenuItem(menuBar, wxID_DUPLICATE, false);
    enableMenuItem(menuBar, wxID_DUPLICATE2, false);
    enableMenuItem(menuBar, wxID_DUPLICATE3, false);
    enableTool(p_toolBar, wxID_RENAME, false);
    enableTool(p_toolBar, wxID_VIEW_PROPERTY, false);
    enableTool(p_toolBar, wxID_DOWNLOAD, false);

  }
  else {
    itemData = findNode(p_currentSelection[0], false, true);
    // getResource() can legitimately be null (e.g. resource failed to
    // load) -- confirmed via a real core dump hit on cold start, same
    // bug shape fixed twice already just above this call chain.
    if (itemData && itemData->getResource() && itemData->getResource()->hasAccess()) {
      bool isProject = (itemData->getResource()->getContentType() ==
                        ResourceDescriptor::CT_PROJECT);
      bool isCalculation = (itemData->getResource()->getContentType() ==
                            ResourceDescriptor::CT_CALCULATION);
      bool isDocument = (itemData->getResource()->getResourceType() ==
                         ResourceDescriptor::RT_DOCUMENT);
      bool isSystemFolder = itemData->getUrl().isSystemFolder();

      // Surface why an incomplete/failed calc ended up that way, right
      // where the user is already looking -- Andy (#--, 2026-09-27):
      // "the reason should be discoverable. The Launcher should tell
      // me." eccejobstore (JobStore.C's recordStatusReason()) writes the
      // most specific reason it has into this same namespaced metadata
      // key whenever a calc goes unsuccessful/failed, and clears it on
      // any other terminal state, so an empty value here means either
      // the state predates this feature or the calc is fine.
      //  Selection handling runs again on every state update, so the same
      //  reason was printed twice.  Show it once per calc and reason, and
      //  forget it as soon as the selection moves to anything else, so
      //  coming back to the calc shows it again.
      static string lastShown;
      bool shownNow = false;
      if (isCalculation) {
        ResourceDescriptor::RUNSTATE state = ResourceUtils::stringToState(
                    itemData->getResource()->getProp(
                        VDoc::getEcceNamespace() + ":state"));
        //  A queued job shows why it waits and when it may start (#641).
        if (state == ResourceDescriptor::STATE_SUBMITTED) {
          const string wait = itemData->getResource()->getProp(
                                  VDoc::getEcceNamespace() + ":queueWait");
          if (!wait.empty()) {
            shownNow = true;
            const string key = itemData->getResource()->getURL().toString()
                               + "\n" + wait;
            if (key != lastShown) {
              lastShown = key;
              setMessage(wait, WxFeedback::INFO);
            }
          }
        }
        //  A Ready calculation carries a reason only after a failed submit.
        //  A Complete or imported (Loaded) CREST run may carry a warning
        //  about its result (#831).
        if (state == ResourceDescriptor::STATE_READY ||
            state == ResourceDescriptor::STATE_COMPLETED ||
            state == ResourceDescriptor::STATE_LOADED ||
            state == ResourceDescriptor::STATE_UNSUCCESSFUL ||
            state == ResourceDescriptor::STATE_FAILED ||
            state == ResourceDescriptor::STATE_SYSTEM_FAILURE ||
            state == ResourceDescriptor::STATE_WAITING) {
          string reason = itemData->getResource()->getProp(
                              VDoc::getEcceNamespace() + ":runStatusReason");
          const string key = itemData->getResource()->getURL().toString()
                             + "\n" + reason;
          if (!reason.empty()) {
            shownNow = true;
            if (key != lastShown) {
              lastShown = key;
              setMessage(reason, WxFeedback::WARNING);
            }
          }
        }
      }
      //  The reason belongs to that calculation: leaving it clears it.
      if (!shownNow && !lastShown.empty()) {
        p_feedback->clearMessage();
        lastShown.clear();
      }

      // Only work on project, not even virtual documents
      // @todo shouldn't use hardwired string
      // A local folder has one user, so there is nobody to grant access.
      enableMenuItem(menuBar, wxID_CHANGE_ACCESS,
                      isProject && !itemData->getUrl().isLocal());
      enableMenuItem(menuBar, wxID_CUT, !isSystemFolder);
      enableMenuItem(menuBar, wxID_RENAME, !isSystemFolder);
      enableMenuItem(menuBar, wxID_DELETE, !isSystemFolder);
      enableMenuItem(menuBar, wxID_VIEW_PROPERTY, true);
      enableMenuItem(menuBar, wxID_ANNOTATION, !isSystemFolder);
      enableMenuItem(menuBar, wxID_DUPLICATE, isCalculation ||
                     dynamic_cast<MdTask*>(itemData->getResource()) != 0);
      enableMenuItem(menuBar, wxID_DUPLICATE2, isCalculation);
      {
        //  Offered where it works; elsewhere the help line says why not.
        string why;
        bool can = isCalculation && OrbitalGuess::available(
            dynamic_cast<TaskJob*>(itemData->getResource()), why);
        enableMenuItem(menuBar, wxID_DUPLICATE3, can);
        wxMenuItem *item = menuBar->FindItem(wxID_DUPLICATE3);
        if (item)
          item->SetHelp(can ? _("A copy with the last geometry that starts "
                                "from this calculation's final orbitals")
                            : wxString(why));
      }
      enableMenuItem(menuBar, wxID_TEST_SUITE, isCalculation);
      enableTool(p_toolBar, wxID_CUT, !isSystemFolder);
      enableTool(p_toolBar, wxID_RENAME, !isSystemFolder);
      enableTool(p_toolBar, wxID_DELETE, !isSystemFolder);
      enableTool(p_toolBar, wxID_VIEW_PROPERTY, true);
      enableTool(p_toolBar, wxID_DOWNLOAD, isDocument);

      // dynamically populate the Run Management menu
      // The run management menu resource always iterates from top to bottom.
      // The submenus are indicated by double colon's, ::, where the left side
      // is the name of the submenu and the right side is a field in that menu.
      // Which tasks get displayed depends on the state of the calculation.
      wxMenu * rmTaskMenu = menuBar->GetMenu(menuBar->FindMenu(_("Run Mgmt")));
      getRunMgmtMenu(*rmTaskMenu, itemData);
      SeedMenus::apply(rmTaskMenu);
      enableTopMenu(menuBar, _("Run Mgmt"),
                         rmTaskMenu->GetMenuItemCount()>0, p_menuTitlesChanged);

      // dynamically populate the Tool menu
      wxMenu * toolMenu = menuBar->GetMenu(menuBar->FindMenu(_("Tools")));
      getToolsMenu(*toolMenu, itemData);
      SeedMenus::apply(toolMenu);
      enableTopMenu(menuBar, _("Tools"),
                         toolMenu->GetMenuItemCount()>0, p_menuTitlesChanged);
    }
    else {
      enableTopMenu(menuBar, _("Run Mgmt"), false, p_menuTitlesChanged);
      enableTopMenu(menuBar, _("Tools"), false, p_menuTitlesChanged);
      enableMenuItem(menuBar, wxID_CHANGE_ACCESS, false);
      enableMenuItem(menuBar, wxID_CUT, false);
      enableMenuItem(menuBar, wxID_RENAME, false);
      enableMenuItem(menuBar, wxID_DELETE, false);
      enableMenuItem(menuBar, wxID_VIEW_PROPERTY, false);
      enableMenuItem(menuBar, wxID_ANNOTATION, false);
      enableMenuItem(menuBar, wxID_DUPLICATE, false);
      enableMenuItem(menuBar, wxID_DUPLICATE2, false);
      enableMenuItem(menuBar, wxID_DUPLICATE3, false);
      enableMenuItem(menuBar, wxID_TEST_SUITE, false);
      enableTool(p_toolBar, wxID_CUT, false);
      enableTool(p_toolBar, wxID_RENAME, false);
      enableTool(p_toolBar, wxID_DELETE, false);
      enableTool(p_toolBar, wxID_VIEW_PROPERTY, false);
      enableTool(p_toolBar, wxID_DOWNLOAD, false);
    }
  }
}


void CalcMgr::redrawStateIcons()
{
  p_treeCtrl->recolorStatePixmaps();
  p_treeCtrl->Refresh();
}


string CalcMgr::getTreeSelectionName()
{
  string ret = "";
  WxResourceTreeItemData * sel = p_treeCtrl->getSelection();
  if (sel) {
    EDSIServerCentral servers;
    ret = servers.mapURLtoName(sel->getUrl());
  }
  return ret;
}


void CalcMgr::setTreeStyle()
{
  int treeStyle = p_treeCtrl->GetWindowStyleFlag();
  if (ownMenuBar()->IsChecked(wxID_SHOW_LINE))
    treeStyle = treeStyle & (~wxTR_NO_LINES);
  else
    treeStyle = treeStyle | wxTR_NO_LINES;
  p_treeCtrl->SetWindowStyle(treeStyle);
}


void CalcMgr::focusOnTree()
{
  p_focusOnTree = true;
  onSelectionChange(false);
  // p_contextPanel can still be null here -- confirmed via a real core
  // dump: the tree control can receive a GTK focus-in event (wired to
  // this via TreeEvtHandler::OnSetFocus()) during CalcMgr::Create()
  // itself, before p_contextPanel has been constructed yet. Same
  // premature-event-during-construction bug class as the Gateway/
  // GatewayPrefs layout crashes fixed earlier this session, just hit
  // via focus instead of size events.
  if (p_contextPanel != 0)
    p_contextPanel->loseFocus();
}


void CalcMgr::focusLeaveTree()
{
}

int CalcMgr::getProjectViewId() const
{
  return p_projectViewId;
}



// ---- Auto-refresh of the shown folder (#889) ----

// The folder whose contents the table shows: the selected collection.  A
// selected calculation is left alone, so its panel is not rebuilt under the
// user.
WxResourceTreeItemData *CalcMgr::autoRefreshFolder()
{
  if (!p_treeCtrl || !p_treeCtrl->GetSelection().IsOk()) return 0;
  WxResourceTreeItemData *n = dynamic_cast<WxResourceTreeItemData*>(
      p_treeCtrl->GetItemData(p_treeCtrl->GetSelection()));
  if (!n || !n->getResource() || !n->getResource()->getDescriptor() ||
      !n->getResource()->getDescriptor()->getIsExpandable()) return 0;
  return n;
}

// One small request for a remote folder: SFTP stat, or DAV:getlastmodified.
string CalcMgr::autoRefreshStamp(const EcceURL& url)
{
  string stamp;
  EDSI *edsi = EDSIFactory::getEDSI(url);
  if (!edsi) return stamp;
  // A timer must never open a dialog: with no listeners a DAV request uses
  // the credentials already cached by the tree's login and otherwise just
  // fails, and SftpEDSI::folderStamp only uses an existing login.  On a
  // central server a prompt every 30 s per client would be a lockout risk;
  // a failed check is skipped until the user acts (Refresh, or the next try).
  edsi->addAuthEventListener(0);
  edsi->addProgressEventListener(0);
  if (SftpEDSI *sftp = dynamic_cast<SftpEDSI*>(edsi)) {
    stamp = sftp->folderStamp();
  } else {
    MetaDataRequest req;
    req.name = "DAV:getlastmodified";
    vector<MetaDataRequest> reqs(1, req);
    vector<MetaDataResult> res;
    if (edsi->getMetaData(reqs, res) && !res.empty()) stamp = res[0].value;
  }
  delete edsi;
  return stamp;
}

void CalcMgr::autoRefreshArm()
{
  if (!p_autoDebounce) {
    p_autoDebounce = new wxTimer();
    p_autoDebounce->Bind(wxEVT_TIMER, [this](wxTimerEvent&) { autoRefreshTick(); });
    Bind(wxEVT_FSWATCHER, [this](wxFileSystemWatcherEvent &ev) {
      // A sidecar rewritten in place is ECCE's own annotation, not news.
      string name = ev.GetPath().GetFullName().ToStdString();
      if (name.compare(0, 10, ".ecce-meta") == 0 && ev.GetNewPath().GetFullName().empty())
        return;
      autoRefreshMark();
    });
    p_autoPoll = new wxTimer();
    p_autoPoll->Bind(wxEVT_TIMER, [this](wxTimerEvent&) { autoRefreshCheck(); });
    p_autoJobPoll = new wxTimer();
    p_autoJobPoll->Bind(wxEVT_TIMER, [this](wxTimerEvent&) { autoRefreshJobsCheck(); });
  }
  WxResourceTreeItemData *folder = autoRefreshFolder();
  string url = folder ? folder->getUrl().toString() : string();
  WxResourceTreeItemData *selected = p_treeCtrl ? p_treeCtrl->getSelection() : 0;
  const bool remoteJob = selected && selected->getResource() &&
      dynamic_cast<TaskJob*>(selected->getResource()) &&
      !selected->getUrl().isLocal();
  const bool remoteFolder = folder && !folder->getUrl().isLocal();
  if (remoteJob || remoteFolder) p_autoJobPoll->Start(10000);
  else p_autoJobPoll->Stop();
  if (url == p_autoUrl) return;

  if (p_autoWatcher) { delete p_autoWatcher; p_autoWatcher = 0; }
  p_autoPoll->Stop();
  p_autoUrl = url;
  p_autoStamp.clear();
  p_autoLocal = false;
  if (url != p_autoTried) { p_autoTried = url; p_autoRetry = 0; }
  if (!folder) return;

  EcceURL eu = folder->getUrl();
  if (eu.isLocal()) {
    p_autoLocal = true;
    p_autoWatcher = new wxFileSystemWatcher();
    p_autoWatcher->SetOwner(this);
    // Not the calculation folders inside: a running job writes there.
    if (!p_autoWatcher->Add(wxFileName::DirName(wxString::FromUTF8(eu.getPath().c_str())),
                            wxFSW_EVENT_CREATE | wxFSW_EVENT_DELETE | wxFSW_EVENT_RENAME)) {
      delete p_autoWatcher; p_autoWatcher = 0;
      // The watcher cannot start before the event loop runs (the first
      // selection happens in the constructor): try again shortly.
      p_autoUrl.clear();
      if (p_autoRetry++ < 10) p_autoDebounce->StartOnce(1000);
      return;
    }
  } else {
    p_autoStamp = autoRefreshStamp(eu);
    p_autoPoll->Start(30000);
  }
}

void CalcMgr::autoRefreshMark()
{
  p_autoDirty = true;
  if (p_autoDebounce) p_autoDebounce->StartOnce(1000);
}

// A remote folder: reload only if its modification time moved.  Not while
// the window is minimised or inactive.
void CalcMgr::autoRefreshCheck()
{
  if (p_autoLocal || p_autoUrl.empty() || ToolTabs::screenWindow(this)->IsIconized() || !autoRefreshIdle())
    return;
  string now = autoRefreshStamp(EcceURL(p_autoUrl));
  if (!now.empty() && now != p_autoStamp) {
    p_autoStamp = now;
    autoRefreshMark();
  }
}

// The folder's DAV modification time does not reliably change when a job's
// properties are updated. Refresh the selected job and any active jobs in the
// displayed remote folder directly, then use the normal UI update path.
void CalcMgr::autoRefreshJobsCheck()
{
  if (ToolTabs::screenWindow(this)->IsIconized() || !autoRefreshIdle()) return;

  std::set<string> checked;
  const string ecce = VDoc::getEcceNamespace();
  auto refreshJob = [&](WxResourceTreeItemData *node, bool selectedJob) {
    if (!node || !node->getResource() || node->getUrl().isLocal()) return;
    TaskJob *job = dynamic_cast<TaskJob*>(node->getResource());
    if (!job || !checked.insert(node->getUrl().toString()).second) return;
    const ResourceDescriptor::RUNSTATE state = job->getState();
    if (!selectedJob && (state < ResourceDescriptor::STATE_SUBMITTED ||
                         state >= ResourceDescriptor::STATE_COMPLETED)) return;

    const EcceURL url = node->getUrl();
    // Timer-driven requests use cached credentials and fail quietly if they
    // have expired; they must never raise a password dialog.
    const string progress = job->getProp(ecce + ":progress");
    const string contact = job->getProp(ecce + ":contact");
    const vector<string> properties = {ecce + ":state", ecce + ":progress",
                                       ecce + ":contact"};
    if (!EDSIFactory::refreshResourceProperties(url, properties)) return;
    if (state != job->getState() || progress != job->getProp(ecce + ":progress") ||
        contact != job->getProp(ecce + ":contact"))
      queueUpdate(UPDATE_CHANGED, url);
  };

  WxResourceTreeItemData *selected = p_treeCtrl ? p_treeCtrl->getSelection() : 0;
  refreshJob(selected, true);

  WxResourceTreeItemData *folder = autoRefreshFolder();
  if (!folder || folder->getUrl().isLocal()) return;
  wxTreeItemIdValue cookie;
  for (wxTreeItemId child = p_treeCtrl->GetFirstChild(folder->GetId(), cookie);
       child.IsOk(); child = p_treeCtrl->GetNextChild(folder->GetId(), cookie)) {
    WxResourceTreeItemData *node = dynamic_cast<WxResourceTreeItemData*>(
        p_treeCtrl->GetItemData(child));
    refreshJob(node, false);
  }
}

// Nothing the user is in the middle of: no modal dialog, menu, drag, text
// edit, or the busy state of an action under way.
bool CalcMgr::autoRefreshIdle() const
{
  if (p_disablerCount > 0 || p_disabler || p_uiBusy > 0 || p_batch) return false;
  // A context panel's own menu: the reload would delete the table under it.
  if (ewxPopupMenuOpen()) return false;
  // A reload deletes and rebuilds the folder's tree items and Resources.  The
  // example import (its progress dialog) and wxYield loops pump timers while
  // holding such pointers, so a reload from inside them is a use-after-free.
  if (p_batchImport) return false;
  if (wxEventLoopBase *loop = wxEventLoopBase::GetActive())
    if (loop->IsYielding()) return false;
  if (wxWindow::GetCapture()) return false;
  for (wxWindowList::compatibility_iterator n = wxTopLevelWindows.GetFirst();
       n; n = n->GetNext()) {
    wxDialog *d = dynamic_cast<wxDialog*>(n->GetData());
    if (d && d->IsShown() && d->IsModal()) return false;
  }
  wxWindow *f = wxWindow::FindFocus();
  if (f && dynamic_cast<wxTextCtrl*>(f) && !p_autoUrl.empty() &&
      wxGetTopLevelParent(f) == ToolTabs::screenWindow(this)) return false;
  return true;
}

void CalcMgr::autoRefreshTick()
{
  if (p_autoUrl.empty()) { autoRefreshArm(); return; }
  if (!p_autoDirty) return;
  if (!autoRefreshIdle()) { p_autoDebounce->StartOnce(1000); return; }
  p_autoDirty = false;
  WxResourceTreeItemData *folder = autoRefreshFolder();
  if (!folder || folder->getUrl().toString() != p_autoUrl) return;
  // Items are rebuilt below; the first visible one is found again by URL.
  string topUrl;
  wxTreeItemId top = p_treeCtrl->GetFirstVisibleItem();
  if (top.IsOk()) {
    WxResourceTreeItemData *t = dynamic_cast<WxResourceTreeItemData*>(
        p_treeCtrl->GetItemData(top));
    if (t) topUrl = t->getUrl().toString();
  }
  // The project table is rebuilt: keep its selected rows (by URL) and its
  // first visible row.
  vector<EcceURL> rowsSelected;
  int topRow = 0;
  if (ProjectContextPanel *t = dynamic_cast<ProjectContextPanel*>(p_contextPanel)) {
    rowsSelected = t->getSelections();
    topRow = t->firstVisibleRow();
  }
  p_autoReloads++;
  p_noAsync++;
  p_treeCtrl->refresh(folder);
  onSelectionChange(true);
  p_noAsync--;
  if (ProjectContextPanel *t = dynamic_cast<ProjectContextPanel*>(p_contextPanel)) {
    if (!rowsSelected.empty()) t->selectResources(rowsSelected);
    t->scrollToRow(topRow);
  }
  if (!topUrl.empty()) {
    WxResourceTreeItemData *t = findNode(EcceURL(topUrl), false, false);
    if (t) p_treeCtrl->ScrollTo(t->GetId());
  }
}

void CalcMgr::refresh()
{
  WxResourceTreeItemData * itemData = p_treeCtrl->getSelection();
  p_noAsync++;
  p_treeCtrl->refresh(itemData);
  onSelectionChange(true);
  p_noAsync--;
}


/**
 * Start window disabler and busy cursr.
 *
 * The Organizer itself stays enabled: on MSW disabling the active window
 * hands the activation to the window behind it (another program), so a
 * prompt shown next opened behind that window, and the tree lost its focus
 * and repainted its selected rows.  A modal dialog disables the Organizer
 * itself while it runs.
 *
 * return true if it is already disabled.
 */
int CalcMgr::startDisabler()
{
  if (p_disablerCount == 0 && p_disabler == 0 && p_cursor == 0) {
    p_focusOnTreeBeforeDisabler = p_focusOnTree;
    p_disabler = new InputBlock(this);
    p_cursor = new wxBusyCursor();
  }

  return ++p_disablerCount;
}


/**
 * Stop window disabler and busy cursr.
 *
 * return true if it is already disabled.
 */
int CalcMgr::stopDisabler()
{
  if (p_disablerCount == 1) {
    delete p_disabler;
    p_disabler = 0;
    delete p_cursor;
    p_cursor = 0;
    // Not while a tool's tab is in front (#1088): the tree is hidden then.
    // Nor while another window is active: a tool's message (a Save in an
    // editor window) ends here, and the focus call brought the Organizer
    // in front of the window the user was working in.
    wxTopLevelWindow *top = wxDynamicCast(wxGetTopLevelParent(p_treeCtrl), wxTopLevelWindow);
    if (p_focusOnTreeBeforeDisabler && !ToolTabs::activeTool() && top && top->IsActive())
      p_treeCtrl->SetFocus();
  }

  return --p_disablerCount;
}


/**
 * Handle drop on tree node operation.
 * Figure out which node it is and do the move/copy operation based on def.
 */
wxDragResult CalcMgr::dropInTree( const vector<EcceURL> & urls,
                                  wxCoord x, wxCoord y, wxDragResult def )
{
  //  cerr << "In dropInTree\n";
  //  cerr << "num of url: " << urls.size() << endl;

  if (urls.size() == 0) {
    //    cerr << "No url passed in\n";
    return wxDragCancel;
  }

  wxPoint pt(x, y);
  int hitFlag = wxTREE_HITTEST_ONITEMLABEL| wxTREE_HITTEST_ONITEMICON;
  wxTreeItemId id = p_treeCtrl->HitTest(pt, hitFlag);

  WxResourceTreeItemData * target = dynamic_cast<WxResourceTreeItemData*>
    (p_treeCtrl->GetItemData(id));

  return dropOnNode(urls, target, def);
}


//  The drop itself, on a tree node (dropInTree's hit test, or the test hook).
wxDragResult CalcMgr::dropOnNode(const vector<EcceURL> & urls,
                                 WxResourceTreeItemData *target,
                                 wxDragResult def)
{
  // Check if dropped target exists
  if (target == 0 || target->getUrl().toString().empty())
    return wxDragCancel;

  // Check for authentication to access the target.
  bool authSucceed = true;
  if (p_treeCtrl->GetChildrenCount(target->GetId(), false) == 0) {
    authSucceed = p_treeCtrl->loadChildren(target, false);
  }
  
  // Veto drop to unauthorized area.
  if (!authSucceed)
    return wxDragCancel;

  EcceURL targetUrl = target->getUrl();
  EcceURL currentSelection = p_treeCtrl->getSelection()->getUrl();

  {
    string refusal = crossTreeRefusal(urls, targetUrl);
    if (!refusal.empty()) {
      tellRefusal(refusal);
      return wxDragCancel;
    }
  }

  startDisabler();
  for (int i=0; i<urls.size(); ++i) {
    EcceURL sourceUrl = urls[i];
    Resource * source = EDSIFactory::getResource(sourceUrl);

    if (!source) {
      //      cerr << "Can't generate Resource based on the url\n";
      def = wxDragCancel;
      break;
    }
    
    if (targetUrl == sourceUrl || targetUrl == sourceUrl.getParent() ||
        targetUrl.isChildOf(sourceUrl)) {
      //      cerr << "Invalid move/copy operation.\n";
      def = wxDragCancel;
      break;
    }

    string sourceName = sourceUrl.getFilePathTail();
    EcceURL newUrl = targetUrl.getChild(sourceName);

    if (isCrossTree(sourceUrl, targetUrl)) {
      if (def != wxDragMove) def = wxDragCopy;
      EcceURL made;
      const string why = copyAcrossTrees(sourceUrl, targetUrl,
                                         def == wxDragMove, true, made);
      if (!why.empty()) {
        dropFailed(why, def == wxDragMove ? "Move Failed!" : "Copy Failed!");
        def = wxDragCancel;
        break;
      }
      continue;
    }

    if (def == wxDragMove) {
      const string busy = activeJobRefusal(source, "Move");
      if (!busy.empty()) {
        dropFailed(busy, "Move Not Allowed");
        continue;
      }
    }
    // A move off local disk (a central data server, an SSH folder) is a
    // checked copy and then the delete of the original, as Cut+Paste is.
    if (def == wxDragMove && !sourceUrl.isLocal()) {
      const string why = moveByCopy(source, newUrl);
      if (!why.empty()) {
        dropFailed(why, "Move Failed!");
        def = wxDragCancel;
        break;
      }
    }
    else if (def == wxDragMove) {
      if (source->move(newUrl)) {
        notifyRename(sourceUrl.toString(), newUrl.toString(), "");
      }
      else {
        dropFailed(source->messages(), "Move Failed!");
        def = wxDragCancel;
        break;
      }
    }
    else if (def == wxDragCopy) {
      if (source->copy(newUrl)) {
        notifyCreate(newUrl.toString());
      }
      else {
        dropFailed(source->messages(), "Copy Failed!");
        def = wxDragCancel;
        break;
      }
    }
  }
  
  p_treeCtrl->refresh(target);

  if (def == wxDragMove) {
    WxResourceTreeItemData * sourceDir =
      findNode(urls[0].getParent(), false, false);
    if (sourceDir)
      p_treeCtrl->refresh(sourceDir);
  }
  setContextPanel();

  stopDisabler();
  return def;
}


//  A drop's failure: a dialog, or under ECCE_TEST_ORGANIZER the hook's text.
void CalcMgr::dropFailed(const string& msg, const string& title)
{
  if (getenv("ECCE_TEST_ORGANIZER")) {
    p_pasteMessage += (p_pasteMessage.empty() ? "" : "\n") + msg;
    return;
  }
  ewxMessageDialog dlg(this, msg, title, wxOK|wxICON_EXCLAMATION,
                       wxDefaultPosition);
  dlg.ShowModal();
}


/**
 * Turn on/off drop highlight tree nodes
 */
void CalcMgr::enableTreeDropHighlight(bool flag, wxCoord x, wxCoord y)
{
  // If turn off flag is set
  if (!flag) {
    if (p_dragScrollTimer) p_dragScrollTimer->Stop();
    if (p_highlightId.IsOk()) {
      p_treeCtrl->SetItemDropHighlight(p_highlightId, false);
      p_highlightId = wxTreeItemId();
    }
  }
  else {
    wxPoint pt(x, y);
    int hitFlag = wxTREE_HITTEST_ONITEMLABEL| wxTREE_HITTEST_ONITEMICON;
    wxTreeItemId id = p_treeCtrl->HitTest(pt, hitFlag);
    
    // Near the top or bottom edge the tree scrolls while the drag stays there.
    p_dragX = x;
    p_dragY = y;
    if (!p_dragScrollTimer) {
      p_dragScrollTimer = new wxTimer(this);
      Bind(wxEVT_TIMER, [this](wxTimerEvent&) { dragScrollTick(); },
           p_dragScrollTimer->GetId());
    }
    if (!p_dragScrollTimer->IsRunning()) p_dragScrollTimer->Start(80);

    // Turn off the highlight on the previously node
    if (id != p_highlightId) {
      if (p_highlightId.IsOk()) {
        p_treeCtrl->SetItemDropHighlight(p_highlightId, false);
        p_highlightId = wxTreeItemId();
      }
      // Turn on the highlight and save the current node
      if (id.IsOk()) {
        p_treeCtrl->SetItemDropHighlight(id, true);
        p_highlightId = id;
      }
    }
  }
}


//  One row per tick while the drag is within 1.5 rows of the tree's top or
//  bottom edge; stops itself when it is not.
void CalcMgr::dragScrollTick()
{
  int row = p_treeCtrl->GetCharHeight() + 4;
  wxTreeItemId first = p_treeCtrl->GetFirstVisibleItem();
  wxRect box;
  if (first.IsOk() && p_treeCtrl->GetBoundingRect(first, box) && box.height > 0)
    row = box.height;
  const int band = row * 3 / 2;
  const int height = p_treeCtrl->GetClientSize().y;
  int dir = 0;
  if (p_dragY < band) dir = -1;
  else if (p_dragY > height - band) dir = 1;
  if (dir == 0) {
    p_dragScrollTimer->Stop();
    return;
  }
  p_treeCtrl->ScrollLines(dir);
  enableTreeDropHighlight(true, p_dragX, p_dragY);
}


bool CalcMgr::canDropOnTree(wxCoord x, wxCoord y)
{
  //  cerr << "Test if can drop on " << x << " and " << y << "\n";
  wxPoint pt(x, y);
  int hitFlag = wxTREE_HITTEST_ONITEMLABEL| wxTREE_HITTEST_ONITEMICON;
  wxTreeItemId id = p_treeCtrl->HitTest(pt, hitFlag);
  if (id.IsOk()) {
    WxResourceTreeItemData * itemData = dynamic_cast<WxResourceTreeItemData*>
      (p_treeCtrl->GetItemData(id));
    //    cerr << "On top of item " << itemData->getUrl().toString() << endl;
    // logic about whether it is ok to drop on it
    return (!itemData->getUrl().isSystemFolder() ||
            itemData->getUrl().getParent().isEcceUsers() ||
            itemData->getUrl().isLocalDataHome())
      && (itemData->getResource()->getResourceType() !=
          ResourceDescriptor::RT_DOCUMENT);
  }

  /*
    Expand button thing doesn't work. Maybe use a timer to auto expend?
  hitFlag = wxTREE_HITTEST_ONITEMBUTTON;
  id = p_treeCtrl->HitTest(pt, hitFlag);
  if (id.IsOk()) {
    WxResourceTreeItemData * itemData = dynamic_cast<WxResourceTreeItemData*>
      (p_treeCtrl->GetItemData(id));
    cerr << "On top of expand button of " << itemData->getUrl().toString() << endl;
    // Should expend the item here
    return true;
  }
  */

  return false;
}


TreeEvtHandler::TreeEvtHandler(CalcMgr * calcMgr)
{
  Connect(wxEVT_SET_FOCUS,
          wxFocusEventHandler(TreeEvtHandler::OnSetFocus));
  Connect(wxEVT_KILL_FOCUS,
          wxFocusEventHandler(TreeEvtHandler::OnKillFocus));
  p_calcMgr = calcMgr;
}


TreeEvtHandler::~TreeEvtHandler()
{
  Disconnect(wxEVT_SET_FOCUS,
             wxFocusEventHandler(TreeEvtHandler::OnSetFocus));
  Disconnect(wxEVT_KILL_FOCUS,
             wxFocusEventHandler(TreeEvtHandler::OnKillFocus));
  p_calcMgr = 0;
}


void TreeEvtHandler::OnSetFocus(wxFocusEvent & event)
{
  p_calcMgr->focusOnTree();
  event.Skip();
}


void TreeEvtHandler::OnKillFocus(wxFocusEvent & event)
{
  p_calcMgr->focusLeaveTree();
  event.Skip();
}
