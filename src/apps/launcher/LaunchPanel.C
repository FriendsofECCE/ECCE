/**
 * @file
 * @author Ken Swanson
 *
 */


#include "wxgui/InputBlock.H"
#include "wxgui/ToolTabs.H"
#include <fstream>
    using std::ifstream;
    using std::ofstream;
#include <ios>
    using std::ios;
#include <algorithm>
#include <functional>
#include <memory>
#include <vector>
#include <atomic>
#include <future>
#include <thread>
#include <sstream>
    using std::find;
    using std::min;
    using std::max;

#include "wx/event.h"
#include "wx/wx.h"
#include "wx/spinctrl.h"

#include "util/BrowserHelp.H"
#include "wxgui/WxHelpViewer.H"
#include "wxgui/WxJMSSubscriber.H"
#include "util/Ecce.H"
#include "util/EcceSortedVector.H"
#include "util/ErrMsg.H"
#include "util/ResourceUtils.H"
#include "util/SFile.H"
#include "util/STLUtil.H"
#include "util/StringConverter.H"
#include "util/CpuCores.H"
#include "dsm/LaunchInfoRows.H"
#include "util/StringTokenizer.H"
#include "util/TempStorage.H"
#include "util/TypedFile.H"
#include "util/ServerList.H"

#include "tdat/Fragment.H"
#include "tdat/GUIValues.H"
#include "tdat/DensityFitting.H"
#include "tdat/QmSolventWarning.H"
#include "tdat/ExcludeNodes.H"
#include "tdat/QueueMgr.H"
#include "tdat/TTheory.H"
#include "tdat/AuthCache.H"

#include "MemoryUnits.H"

#include "dsm/NWChemMDModel.H"
#include "dsm/CodeFactory.H"
#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/ICalculation.H"
#include "dsm/JCode.H"
#include "dsm/MdTask.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceTool.H"
#include "dsm/VDoc.H"

#include "comm/EcceShell.H"
#include "comm/LaunchBatch.H"
#include "comm/RCommand.H"

#include "wxgui/ewxBitmap.H"
#include "wxgui/ewxWindowUtils.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxConfig.H"
#include "wxgui/ewxCheckBox.H"
#include "wxgui/ewxChoice.H"
#include "wxgui/ewxMenuBar.H"
#include "wxgui/ewxMenuItem.H"
#include "wxgui/ewxMessageDialog.H"
#include "wxgui/ewxProgressDialog.H"
#include "wxgui/ewxTextCtrl.H"

#include "wxgui/ewxThemeColours.H"
#include "wxgui/ToolTabs.H"
#include "LaunchPanel.H"

#define MAX_PROCS_LIMIT     32
#define DFLT_WALL_TIME      120
//  The fields' top where the queue sets no limit.
#define MAX_MEMORY_GB       65536
#define MAX_SCRATCH_MB      100000000
#define MAX_PRIORITY        19


IMPLEMENT_CLASS( LaunchPanel, WxLauncherGUI )

BEGIN_EVENT_TABLE( LaunchPanel, WxLauncherGUI )
    EVT_SET_FOCUS( LaunchPanel::focusGainedCB )
    EVT_KILL_FOCUS( LaunchPanel::focusLostCB )

    EVT_COMMAND(ID_PARAMEDIT_WXLAUNCHER_WKSTNPROCS, ewxEVT_PARAMETER_VALUE_CHANGED, LaunchPanel::wkstnProcsParamValueChangedCB)
    EVT_COMMAND(ID_PARAMEDIT_WXLAUNCHER_BATCHPROCS, ewxEVT_PARAMETER_VALUE_CHANGED, LaunchPanel::batchProcsParamValueChangedCB)
    EVT_COMMAND(ID_PARAMEDIT_WXLAUNCHER_BATCHNODES, ewxEVT_PARAMETER_VALUE_CHANGED, LaunchPanel::batchNodesParamValueChangedCB)
    EVT_COMMAND(ID_PARAMEDIT_WXLAUNCHER_MAXMEMORY, ewxEVT_PARAMETER_VALUE_CHANGED, LaunchPanel::maxMemoryParamValueChangedCB)
    EVT_COMMAND(ID_PARAMEDIT_WXLAUNCHER_MINSCRATCH, ewxEVT_PARAMETER_VALUE_CHANGED, LaunchPanel::minScratchParamValueChangedCB)
    EVT_COMMAND(ID_TIMESPANEDIT_WXLAUNCHER_WALLTIME, ewxEVT_TIMESPAN_VALUE_CHANGED, LaunchPanel::wallTimeLimitChangedCB)
END_EVENT_TABLE()

int p_indentLevel = 0;
static int s_priorityLevels[] = { 0, 10, 19 };
static string s_machSeparator = " : : : : : : : : : : : : : : ";



// 80-column "ruler" for maximum line length
/*
         1         2         3         4         5         6         7         8
12345678901234567890123456789012345678901234567890123456789012345678901234567890
*/


LaunchPanel::LaunchPanel(      wxWindow* parent, LaunchHost *host,
                             wxWindowID id,
                       const wxString& caption,
                       const wxPoint& pos,
                       const wxSize& size,
                             long style)
            : WxLauncherGUI(parent, id, caption, pos, size, style),
              WxDavAuth(this),
              JMSPublisher(LAUNCHER),
              p_host(host)
{

    p_toolPrefs = NULL;

    p_taskJob = NULL;
    p_slctPrefs = NULL;
    p_prefsEdited = false;
    p_inCtrlUpdate = false;
    p_editAllwd = true;
    p_jobStaged = false;
    p_launchData = NULL;

    this->createControls();

    //  Own timer: it ends with the panel, whichever window or tab holds it.
    p_filesTimer.SetOwner(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { this->reloadIfFilesChanged(); },
         p_filesTimer.GetId());
    p_filesTimer.Start(3000);

    // Get Registry
    ResourceDescriptor rs = ResourceDescriptor::getResourceDescriptor();

}


LaunchPanel::~LaunchPanel()
{

}


void LaunchPanel::focusGainedCB(wxFocusEvent& event)
{
    this->refreshSubmissionMode();
    event.Skip();
}


void LaunchPanel::focusLostCB(wxFocusEvent& event)
{
    event.Skip();
}


/**
 *  Initialize pointers to graphical controls.
 */
void LaunchPanel::createControls()
{
    p_machinesChoice        =     (ewxChoice *)(FindWindow(ID_CHOICE_WXLAUNCHER_MACHINES));
    p_machineNameStaticText = (ewxStaticText *)(FindWindow(ID_STATIC_WXLAUNCHER_MACHINENAME));

    p_batchSpcfcPanel       = (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_BATCHSPCFC));
    p_wkstnSpcfcPanel       = (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_WRKSTSPCFC));

    p_wkstnProcsParamEdit   = (WxParameterEdit *)(FindWindow(ID_PARAMEDIT_WXLAUNCHER_WKSTNPROCS));
    p_coresWarnStaticText   = (ewxStaticText *)(FindWindow(ID_STATIC_WXLAUNCHER_CORESWARN));
    p_localCores            = false;
    p_threadsPanel          = NULL;
    p_threadsSpin           = NULL;
    p_threadsRow            = NULL;
    p_gpuPanel              = NULL;
    p_gpuSpin               = NULL;
    p_gpuTypeChoice         = NULL;
    p_ranksInfoText         = NULL;
    p_memNodeText           = NULL;
    p_bookText              = NULL;
    p_excludeText           = NULL;
    p_priorityPanel         =        (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_PRIORITY));
    p_priorityChoice        =       (ewxChoice *)(FindWindow(ID_CHOICE_WXLAUNCHER_PRIORITY));
    p_priorityChoice->Append("Normal");
    p_priorityChoice->Append("Reduced");
    p_priorityChoice->Append("Low");

    p_allocAcctPanel        =      (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_ALLOCACCT));
    p_allocAcctTextCtrl     =   (ewxTextCtrl *)(FindWindow(ID_TEXTCTRL_WXLAUNCHER_ALLOCACCT));
    p_queuePanel            =      (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_QUEUE));
    p_queueLabelLeft        = (ewxStaticText *)(FindWindow(ID_STATIC_WXLAUNCHER_QUEUELABELLEFT));
    p_queueLabelRight       = (ewxStaticText *)(FindWindow(ID_STATIC_WXLAUNCHER_QUEUELABELRIGHT));
    p_queueChoice           =     (ewxChoice *)(FindWindow(ID_CHOICE_WXLAUNCHER_QUEUE));

    p_batchProcsParamEdit   = (WxParameterEdit *)(FindWindow(ID_PARAMEDIT_WXLAUNCHER_BATCHPROCS));
    p_batchProcsMaxPanel         =        (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_BATCHPROCSMAX));
    p_batchProcsMaxStaticText    =   (ewxStaticText *)(FindWindow(ID_STATIC_WXLAUNCHER_BATCHPROCSMAX));
    p_batchNodesPanel       =        (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_BATCHNODES));
    p_batchNodesParamEdit   = (WxParameterEdit *)(FindWindow(ID_PARAMEDIT_WXLAUNCHER_BATCHNODES));

    p_maxMemoryPanel        =        (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_MAXMEMORY));
    p_maxMemoryParamEdit    = (WxParameterEdit *)(FindWindow(ID_PARAMEDIT_WXLAUNCHER_MAXMEMORY));
    this->buildThreadsRow();
    this->buildGpuRow();
    p_minScratchPanel       =        (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_MINSCRATCH));
    p_minScratchParamEdit   = (WxParameterEdit *)(FindWindow(ID_PARAMEDIT_WXLAUNCHER_MINSCRATCH));
    p_wallTimePanel         =        (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_WALLTIME));
    p_wallTimeEdit          =  (WxTimeSpanEdit *)(FindWindow(ID_TIMESPANEDIT_WXLAUNCHER_WALLTIME));
    p_maxWallTimePanel      =        (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_MAXWALLTIME));
    p_maxWallTimeStaticText =   (ewxStaticText *)(FindWindow(ID_STATIC_WXLAUNCHER_MAXWALLTIME));

    // In a wide editor the generated layout stretched the text fields and
    // pushed Machine settings... to the far edge (#1265): the fields get a
    // fixed width and the button sits next to the machine choice.
    for (wxWindowID id : {ID_TEXTCTRL_WXLAUNCHER_USERNAME, ID_TEXTCTRL_WXLAUNCHER_CALCDIR,
                          ID_TEXTCTRL_WXLAUNCHER_SCRATCHDIR, ID_TEXTCTRL_WXLAUNCHER_ALLOCACCT}) {
      wxWindow *w = FindWindow(id);
      wxSizer *sz = w ? w->GetContainingSizer() : 0;
      wxSizerItem *it = sz ? sz->GetItem(w) : 0;
      if (!it) continue;
      it->SetFlag(it->GetFlag() & ~wxEXPAND);
      w->SetMinSize(wxSize(FromDIP(460), -1));
    }
    if (wxWindow *m = FindWindow(ID_PANEL_WXLAUNCHER_MACHINE)) {
      wxSizer *sz = m->GetContainingSizer();
      if (wxSizerItem *it = sz ? sz->GetItem(m) : 0) it->SetProportion(0);
    }

    p_remShellChoice        =       (ewxChoice *)(FindWindow(ID_CHOICE_WXLAUNCHER_REMSHELL));
    p_shellOpenButton       =       (ewxButton *)(FindWindow(ID_BUTTON_WXLAUNCHER_SHELLOPEN));

    p_usernameLabel         =   (ewxStaticText *)(FindWindow(ID_STATIC_WXLAUNCHER_USERNAMELABEL));
    p_usernameTextCtrl      =     (ewxTextCtrl *)(FindWindow(ID_TEXTCTRL_WXLAUNCHER_USERNAME));
    p_password1Panel        =        (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_PASSWORD1));
    p_password1TextCtrl     =     (ewxTextCtrl *)(FindWindow(ID_TEXTCTRL_WXLAUNCHER_PASSWORD1));
    p_password1Label        =   (ewxStaticText *)(FindWindow(ID_STATIC_WXLAUNCHER_PASSWORD1LABEL));

    p_calcDrctyPanel        =        (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_CALCDIR));
    p_calcDrctyTextCtrl     =     (ewxTextCtrl *)(FindWindow(ID_TEXTCTRL_WXLAUNCHER_CALCDIR));
    p_scratchDrctyPanel     =        (ewxPanel *)(FindWindow(ID_PANEL_WXLAUNCHER_SCRATCHDIR));
    p_scratchDrctyTextCtrl  =     (ewxTextCtrl *)(FindWindow(ID_TEXTCTRL_WXLAUNCHER_SCRATCHDIR));

    p_launchButton          =       (ewxButton *)(FindWindow(ID_BUTTON_WXLAUNCHER_LAUNCH));
    p_launchButton->Enable(false);

    p_machSettingsButton    =       (ewxButton *)(FindWindow(ID_BUTTON_WXLAUNCHER_MACHSETTINGS));
    this->buildSubmissionModeRow();
    this->buildAdvanced();
    this->buildProfileRow();
    this->fitLabelColumn();

    p_messagesFeedback = (WxFeedback *)(FindWindow(ID_FEEDBACK_WXLAUNCHER_MESSAGES));
    p_messagesFeedback->SetExtraStyle(wxWS_EX_VALIDATE_RECURSIVELY | wxWS_EX_PROCESS_UI_UPDATES);
    p_messagesFeedback->setContextLabel("");
    p_messagesFeedback->setEditStatus(WxFeedback::NA);
    p_messagesFeedback->GetSizer()->SetMinSize(-1, 1);
    //  A fixed five lines: the fields, not the log, take the window's
    //  height, and a taller window gives the log no more room.
    p_messagesFeedback->SetMinSize(wxSize(-1, 5 * p_messagesFeedback->GetCharHeight() + 8));
    p_messagesFeedback->fillHeight();
    if (p_host->inlineWarnings())
        compactLayout();
}


/**
 *  Load the machines combobox with current list of machines from the MachinePreferences
 *  class.
 *
 *  This method depends on up-to-date information on the context, so any method that affects
 *  the context needs to be called before this one.  If a machine had been selected prior to
 *  this method being called, no attempt to reselect it will be made within this method.
 */
void LaunchPanel::populateMachinesList()
{
    bool prevState = p_inCtrlUpdate;
    p_inCtrlUpdate = true;

    p_machinesChoice->Clear();

    p_numCfgd = 0;
    p_numIncl = 0;

    string code;
    if (p_taskJob != NULL)
        code = p_taskJob->application()->getCodeName();

    vector<MachinePreferences *> items = MachinePreferences::itemsForCode(code);

    for (size_t i = 0; i < items.size(); i++)
    {
        MachinePreferences *prefs = items[i];
        string refname = prefs->getRegisteredMachine()->refname();

        if (connectAllowed(prefs))
        {
            p_machinesChoice->Insert(refname, p_numCfgd, prefs);
            p_numCfgd++;
        }
        else
        {
            p_machinesChoice->Append(refname, prefs);
        }

        p_numIncl++;
    }

    if ((p_numCfgd > 0) && (p_numCfgd < p_numIncl))
        p_machinesChoice->Insert(s_machSeparator, p_numCfgd);

    p_inCtrlUpdate = prevState;
}


bool LaunchPanel::connectAllowed(MachinePreferences *prefs)
{
    bool result = true;

    if (prefs->isOptionSupported("UN"))
        result = prefs->getUsername().size() > 0;

    return result;
}


/**
 *  Invoke the feedback area to display the indicated caption.
 */
void LaunchPanel::setFeedbackCaption(string cptn)
{
    p_messagesFeedback->setContextLabel(cptn);
}


/**
 *  Place, hide/show controls depending on the properties/attributes of the selected
 *  machine.
 *
 *  This method assumes that the slctPrefs object is non-null.
 */
static void invalidateTree(wxWindow *w)
{
    w->InvalidateBestSize();
    for (wxWindow *c : w->GetChildren())
        if (!c->IsTopLevel()) invalidateTree(c);
}


static void layoutTree(wxWindow *w)
{
    if (w->GetSizer()) w->Layout();
    for (wxWindow *c : w->GetChildren())
        if (c->IsShown() && !c->IsTopLevel()) layoutTree(c);
}


/**
 *  Size the frame to the controls now shown.  Fit() alone cannot shrink it:
 *  the minimum size set when every panel was still shown would hold it tall.
 *  A nested panel keeps the best size it had before a block in it was shown
 *  or hidden, and a panel whose size does not change is not laid out again,
 *  so both are redone for the whole tree; else blocks overlap (#1438).
 */
void LaunchPanel::refit()
{
    // The generated form set an explicit minimum before dynamic rows existed.
    // Let the host measure the current sizer instead of that initial size.
    SetMinSize(wxDefaultSize);
    invalidateTree(this);
    Layout();
    p_host->relayout();
    layoutTree(this);
    // GTK does not move the rows inside a scrolled area whose own size stays:
    // they were drawn, and took clicks, at their places for the last machine.
    ToolTabs::allocate(this);
}


void LaunchPanel::refreshControls()
{
    bool prevState = p_inCtrlUpdate;
    p_inCtrlUpdate = true;

    RefMachine *machRgstn = p_slctPrefs->getRegisteredMachine();
    // The host name and where the job runs are in the choice's tooltip;
    // the label beside it is only for "None registered".
    p_machineNameStaticText->SetLabel("");
    p_machineNameStaticText->Hide();

    bool isBatch = p_slctPrefs->isOptionSupported("Q");

    //  A calculation launched on this machine opens on the profile it was
    //  launched with, otherwise the profile last used here. Chosen once per
    //  machine: reloading after Register Machines saves keeps the user's pick.
    if (p_profileMachine != p_slctPrefs->getItemKey())
    {
        bool launchedHere = p_ctxLaunched &&
                            p_ctxLaunch.machine == p_slctPrefs->getItemKey();
        p_profile = p_slctPrefs->chooseProfile(
                        launchedHere ? p_ctxLaunch.profile : "", launchedHere);
        p_profileMachine = p_slctPrefs->getItemKey();
    }
    this->refreshProfileControls();

    if (isBatch)   // If the selected machine supports job queues...
    {
        this->refreshAllocationAccount();
        const Queue *slctQueue = this->refreshQueues(machRgstn);
        //  The GPUs belong to the machine, like its other launch values.
        if (p_gpuSpin != NULL)
        {
            //  The range first: the previous machine's would clamp the count.
            p_gpuSpin->SetRange(0, slctQueue && slctQueue->hasGpus()
                                       ? (int)slctQueue->maxGpus() : 64);
            p_gpuSpin->SetValue(p_slctPrefs->getGpus());
            p_gpuTypeChoice->Clear();
            p_gpuTypeChoice->Append(p_slctPrefs->getGpuType().empty()
                                    ? string("Any") : p_slctPrefs->getGpuType());
            p_gpuTypeChoice->SetSelection(0);
        }
        this->refreshProcessors(machRgstn, slctQueue);
        this->refreshMemoryLimit(slctQueue);
        this->refreshScratchSpace(slctQueue);
        this->refreshWallTime(slctQueue);
    }
    else
    {
        this->refreshProcessors(machRgstn);
        this->updatePriority(p_slctPrefs->getPriority());
    }

    //  Show and/or hide controls depending on whether or not machine is queued
    p_wkstnSpcfcPanel->Show(!isBatch);
    p_batchSpcfcPanel->Show(isBatch);
    //  Not only through refreshLaunchControls, which needs a calculation.
    this->refreshGpuRow();
    this->refreshExcludedNodes();
    this->refreshRanksInfo();

    string shellName = this->refreshShells(machRgstn);
    this->refreshAuthentication(machRgstn, shellName);
    this->refreshLocality();
    this->refreshRemoteSection();
    this->refreshSubmissionMode();

    this->refreshCalcDirectory();
    this->refreshScratchDirectory();

    bool cnctAllwd = this->checkConnectAllowed();
    p_shellOpenButton->Enable(cnctAllwd);

    if (p_taskJob != NULL)
        this->refreshLaunchControls(cnctAllwd);

    this->Layout();
    this->refit();
    
    p_inCtrlUpdate = prevState;
}


void LaunchPanel::clearControls()
{
    p_machineNameStaticText->SetLabel("");
    this->refreshSubmissionMode();

    bool prevState = p_inCtrlUpdate;
    p_inCtrlUpdate = true;

    p_allocAcctTextCtrl->Clear();
    p_queueChoice->Clear();
    p_batchProcsParamEdit->setValue(1);
    p_batchNodesParamEdit->setValue(1);
    p_maxMemoryParamEdit->setValue(0);
    p_minScratchParamEdit->setValue(0);
    p_wallTimeEdit->setValue(0);

    p_wkstnProcsParamEdit->setValue(0);
    p_priorityChoice->SetSelection(-1);

    p_calcDrctyTextCtrl->Clear();
    p_scratchDrctyTextCtrl->Clear();

    p_remShellChoice->Clear();
    p_usernameTextCtrl->Clear();
    p_password1TextCtrl->Clear();

    p_shellOpenButton->Enable(false);

    if (p_taskJob != NULL)
        this->refreshLaunchControls(false);

    this->Layout();
    this->refit();

    p_inCtrlUpdate = prevState;
}


/**
 *  Called when the window closes.  A close event that can be vetoed arises via user
 *  interaction with the dialogue, typically via the window decorations.  If this is
 *  the case, and the application is running in standalone mode, then ask the user to
 *  confirm the close.  Otherwise, if this is a forced close, as from some other tool,
 *  or if not running in standalone mode, then just close without confirming.
 */
/**
 *  Contents of the allocation account text area have changed.  This method
 *  first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set, and the controls related to job launching are refreshed.
 */
void LaunchPanel::allocationAccountTextCtrlUpdateCB(wxCommandEvent& event)
{
    if (!p_inCtrlUpdate)
    {
        p_prefsEdited = true;

        this->refreshLaunchControls();
    }
}


/**
 *  Contents of the username text area have changed.  This method
 *  first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set, and if the application has a context, then the controls related
 *  to remote connections and job launching are refreshed.
 */
void LaunchPanel::usernameTextCtrlUpdateCB(wxCommandEvent& event)
{
    if (!p_inCtrlUpdate)
    {
        p_prefsEdited = true;

        bool cnctAllwd = this->checkConnectAllowed();

        p_shellOpenButton->Enable(cnctAllwd);
        this->verifyMachineListLocation(cnctAllwd);
        this->refreshLaunchControls(cnctAllwd);

        //  For a machine naming this host, the username decides local vs
        //  ssh (#144) -- keep the statement of which in step with it.
        this->refreshLocality();
        this->refreshRemoteSection();
        this->Layout();
        this->refit();
    }
}


/**
 *  Contents of the primary password text area have changed.  This method
 *  first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set.
 */
void LaunchPanel::password1TextCtrlUpdateCB(wxCommandEvent& event)
{
    if (!p_inCtrlUpdate)
    {
        p_prefsEdited = true;
    }
}


namespace {
//  Steps are running on the worker: no second start, and the panel stays.
struct Running {
    bool& f;
    explicit Running(bool& flag) : f(flag) { f = true; }
    ~Running() { f = false; }
};

wxWindow *toolPage(wxWindow *w)
{
    wxWindow *page = NULL;
    for (; w && !page; w = w->GetParent())
        if (ToolTabs::pageTool(w)) page = w;
    return page;
}

//  While steps run.  Broker messages (state, invoke, quit, machine changes)
//  touch the calculation the steps are using: they wait until the end.
//  No input, but the window still repaints; only this tool's page is
//  blocked: the tab bar and the other tabs stay usable (#1390).
struct DeferMessages {
    LaunchHost *s;
    explicit DeferMessages(LaunchHost *own) : s(own) { if (s) s->deferMessages(true); }
    ~DeferMessages() { if (s) s->deferMessages(false); }
};
struct StepGuard {
    DeferMessages defer;        // ends last: input is back when they are handled
    InputBlock    noInput;
    StepGuard(LaunchHost *h, wxWindow *panel) : defer(h), noInput(NULL, toolPage(panel)) {}
};

//  The logins a launch can make, as RCommand keys them: shell, host, user.
vector<vector<string> > loginKeys(RefMachine *rm, const string& remShell,
                                  const string& user)
{
    vector<vector<string> > keys;
    const string who = user.empty() ? string(Ecce::realUser()) : user;
    for (const string& shell : {string("ssh"), remShell})
        for (const string& host : {rm->refname(), rm->fullname(), rm->frontendMachine()})
            if (!shell.empty() && !host.empty()) keys.push_back({shell, host, who});
    return keys;
}
}


/**
 *  Opens a remote shell window to the selected compute server.  Any changes to
 *  the preferences for the selected machine area saved before the shell is
 *  opened.
 */
void  LaunchPanel::shellOpenButtonClickCB(wxCommandEvent& event)
{
    string mesg;

    sayClear();

    RefMachine *rgstn = p_slctPrefs->getRegisteredMachine();

    string remShell = (string)p_remShellChoice->GetStringSelection();
    string uname = (string)(p_usernameTextCtrl->GetValue());
    string pswd1 = STLUtil::trim((string)(p_password1TextCtrl->GetValue()));

    bool frontendFlag = rgstn->singleConnect() ||
                       (rgstn->frontendMachine()!="" &&
                        (rgstn->frontendBypass()=="" ||
                         !RCommand::isSameDomain(rgstn->frontendBypass())));

    if (p_launching)
        return;

    const string refname = rgstn->refname();
    if (!frontendFlag) {
        const string host = rgstn->fullname(), locShell = rgstn->shell(),
                     front = rgstn->frontendMachine(), bypass = rgstn->frontendBypass();
        string failed;
        Running running(p_launching);
        StepGuard guard(p_host, this);
        say("Verifying remote login...", WxFeedback::INFO);
        const bool open = runStep([&]() {
            RCommand rcmd(host, remShell, locShell, uname, pswd1, front, bypass);
            if (rcmd.isOpen()) return true;
            failed = rcmd.commError();
            return false;
        }, loginKeys(rgstn, remShell, uname));

        if (!open)
        {
            mesg = "Opening remote shell failed:  " + failed;
            say(mesg, WxFeedback::ERROR, false);
            return;
        }
    }

    this->ensureEditsApplied();

    EcceShell *eshell = new EcceShell();
    string result = eshell->topshell(refname, remShell, uname, pswd1);

    if (result.size() == 0)
    {
        mesg = "Opening remote shell...\n"
               "Use the command \"df -k\" to show disk usage.";
        say(mesg, WxFeedback::INFO, false);
    }
    else
    {
        mesg = "Opening remote shell failed:  " + result;
        say(mesg, WxFeedback::ERROR, false);
    }
}


/**
 *  Contents of the calculation, or "run", directory text area have changed.
 *  This method first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set, and the controls related to job launching are refreshed.
 */
void LaunchPanel::calculationDirectoryTextCtrlUpdateCB(wxCommandEvent& event)
{
    if (!p_inCtrlUpdate)
    {
        p_prefsEdited = true;

        this->refreshLaunchControls();
    }
}


/**
 *  Contents of the scratch directory text area have changed.
 *  This method first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set, and the controls related to job launching are refreshed.
 */
void LaunchPanel::scratchDirectoryTextCtrlUpdateCB(wxCommandEvent& event)
{
    if (!p_inCtrlUpdate)
    {
        p_prefsEdited = true;

        this->refreshLaunchControls();
    }
}


/**
 *  Selection of the priority combo box has changed.
 *  This method first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set, and the controls related to job launching are refreshed.
 */
void LaunchPanel::priorityChoiceSelectedCB(wxCommandEvent& event)
{
    if (!p_inCtrlUpdate)
    {
        p_prefsEdited = true;

        this->refreshLaunchControls();
    }
}


/**
 *  Value of the workstation processors parameter edit has changed.
 *  This method first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set, and the controls related to job launching are refreshed.
 */
void LaunchPanel::wkstnProcsParamValueChangedCB(wxCommandEvent& event)
{

//    cout << "LaunchPanel::wkstnProcsParamValueChangedCB()" << endl;

    if (!p_inCtrlUpdate)
    {
        p_prefsEdited = true;

        this->refreshCoresWarning();
        this->refreshLaunchControls();
    }
}


/**
 *  Value of the batch (queued) processors parameter edit has changed.
 *  This method first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set, and the controls related to job launching are refreshed.
 */
void LaunchPanel::batchProcsParamValueChangedCB(wxCommandEvent& event)
{
 //   cout << "LaunchPanel::batchProcsParamValueChangedCBv()" << endl;
    if (!p_inCtrlUpdate)
    {
        p_prefsEdited = true;

        int maxNodes = p_slctPrefs->getRegisteredMachine()->nodes();

        if (maxNodes > 1)
        {
            //  Need to validate the nodes.
            p_inCtrlUpdate = true;

            int numProcs = p_batchProcsParamEdit->getValue();
            int minNodes = numProcs / p_maxProcsPerNode;

            if ((numProcs % p_maxProcsPerNode) > 0)
                minNodes++;

            p_batchNodesParamEdit->setValue(minNodes);
            p_inCtrlUpdate = false;
        }

        this->refreshLaunchControls();
    }
}


/**
 *  Value of the batch (queued) nodes parameter edit has changed.
 *  This method first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set, and the controls related to job launching are refreshed.
 */
void LaunchPanel::batchNodesParamValueChangedCB(wxCommandEvent& event)
{
//    cout << "LaunchPanel::batchNodesParamValueChangedCB()" << endl;
    if (!p_inCtrlUpdate)
    {
        p_prefsEdited = true;

        int numNodes = p_batchNodesParamEdit->getValue();
        int minProcs = numNodes;
        int maxProcs = numNodes * p_maxProcsPerNode;

        int numProcs = p_batchProcsParamEdit->getValue();

        if (numProcs < minProcs)
            p_batchProcsParamEdit->setValue(minProcs);

        if (numProcs > maxProcs)
            p_batchProcsParamEdit->setValue(maxProcs);

        this->refreshLaunchControls();
    }
}


/**
 *  Value of the maximum memory parameter edit has changed.
 *  This method first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set, and the controls related to job launching are refreshed.
 */
void LaunchPanel::maxMemoryParamValueChangedCB(wxCommandEvent& event)
{
//    cout << "LaunchPanel::maxMemoryParamValueChangedCB()" << endl;
    if (!p_inCtrlUpdate)
    {
        p_prefsEdited = true;

        this->refreshLaunchControls();
    }
}


/**
 *  Value of the minimum scratch parameter edit has changed.
 *  This method first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set, and the controls related to job launching are refreshed.
 */
void LaunchPanel::minScratchParamValueChangedCB(wxCommandEvent& event)
{
//    cout << "LaunchPanel::minScratchParamValueChangedCB()" << endl;
    if (!p_inCtrlUpdate)
    {
        p_prefsEdited = true;

        this->refreshLaunchControls();
    }
}


/**
 *  Value of the wall time time-span edit has changed.
 *  This method first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set, and the controls related to job launching are refreshed.
 */
void LaunchPanel::wallTimeLimitChangedCB(wxCommandEvent& event)
{
//    cout << "LaunchPanel::wallTimeLimitChangedCB()" << endl;
    if (!p_inCtrlUpdate)
    {
        p_prefsEdited = true;

        this->refreshLaunchControls();
    }
}


/**
 *  Queue selection has changed.
 *  This method first establishes that the changes do not arise programmatically--that
 *  they are the result of user interaction.  If so, the prefsChgd flag is
 *  set, and the controls related to job launching are refreshed.
 *  Potentially, as a queue selection can also
 *  affect the processors, walltime, memory limit, and scratch space, these attributes
 *  are verified against selected queue.
 */
void LaunchPanel::queueChoiceSelectedCB(wxCommandEvent& event)
{
//    cout << "LaunchPanel::queueChoiceSelectedCB()" << endl;
    if (!p_inCtrlUpdate)
    {
        const Queue *slctQueue
                 = (const Queue *)(p_queueChoice->GetClientData(p_queueChoice->GetSelection()));

        //  Here should be not so much updating, but just ensuring the existing
        //  values are within range for the newly selected queue.  Don't want
        //  to erase what has already been entered.

        p_prefsEdited = true;

        RefMachine *machRgstn = p_slctPrefs->getRegisteredMachine();

        this->refreshProcessors(machRgstn, slctQueue);
        this->refreshWallTime(slctQueue);
        this->refreshMemoryLimit(slctQueue);
        this->refreshScratchSpace(slctQueue);
        this->refreshLaunchControls();
    }
}


/**
 *  Updates the launch button and appropriate menu items.  This method
 *  first establishes that a connection is allowed.
 */
void LaunchPanel::refreshLaunchControls()
{
    this->refreshLaunchControls(this->checkConnectAllowed());
}


/**
 *  Updates the launch button and appropriate menu items.  This
 *  version accomodates those situations in which the ability
 *  to establish a connection has already been determined.
 */
void LaunchPanel::refreshLaunchControls(bool cnctAllwd)
{
    bool launchAllwd = this->checkLaunchAllowed(cnctAllwd);

    this->refreshRanksInfo();
    p_launchButton->Enable(launchAllwd);
    p_host->launchAllowed(launchAllwd, launchAllwd && p_jobStaged);
    this->sayWhatIsMissing(launchAllwd, cnctAllwd);
}


/**
 *  Launch is grey while a personal setting of the machine is empty, as after
 *  loading a configuration file: name the empty boxes.
 */
void LaunchPanel::sayWhatIsMissing(bool launchAllwd, bool cnctAllwd)
{
    string what;
    RefMachine *mach = p_slctPrefs != NULL ? p_slctPrefs->getRegisteredMachine()
                                           : NULL;
    if (!launchAllwd && mach != NULL && p_taskJob != NULL &&
        p_taskJob->getState() == ResourceDescriptor::STATE_READY &&
        mach->offersCode(p_taskJob->application()->getCodeName()))
    {
        auto lacks = [&what](const char* name) {
            what += string(what.empty() ? "" : ", ") + name;
        };
        if (!cnctAllwd && !mach->noRemoteAccess() &&
            p_slctPrefs->isOptionSupported("UN"))
            lacks("user name");
        if (p_slctPrefs->isOptionSupported("AA") && STLUtil::trim(
                (string)p_allocAcctTextCtrl->GetValue()).empty())
            lacks("project (account)");
        if (p_slctPrefs->isOptionSupported("RD") && STLUtil::trim(
                (string)p_calcDrctyTextCtrl->GetValue()).empty())
            lacks("run directory");
    }
    string text = what.empty() ? string() : "Before you can launch on " +
                  mach->refname() + ", fill in: " + what + ".";
    if (text == p_missingSaid)
        return;
    if (text.empty())
        sayClear();
    else
        say(text, WxFeedback::WARNING);
    p_missingSaid = text;
}


/**
 *  Remote Shell selection has changed.
 *  This method first establishes that the change did not arise programmatically--that
 *  it is the result of user interaction.  If so, the prefsChgd flag is
 *  set, and if the application has a context, then the controls related
 *  to job launching are refreshed.  Potentially, as a shell selection can also
 *  affect the authentication values (username, password(s)), these attributes
 *  are verified against selected shell.
 */
void LaunchPanel::remshellChoiceSelectedCB(wxCommandEvent& event)
{
    if (!p_inCtrlUpdate)
    {
        //  Again, just enable/disable according to current options
        p_prefsEdited = true;

        string slctShell = (string)p_remShellChoice->GetStringSelection();
        RefMachine *machRgstn = p_slctPrefs->getRegisteredMachine();
        this->refreshAuthentication(machRgstn, slctShell);
        this->refreshLocality();

        bool cnctAllwd = this->checkConnectAllowed();

        this->verifyMachineListLocation(cnctAllwd);
        p_shellOpenButton->Enable(cnctAllwd);

        this->refreshLaunchControls(cnctAllwd);

        this->Layout();
        this->refit();
    }
}


/**
 *  Return true/false depending on whether all requirements for establishing a
 *  connection to the selected compute server have been met.
 */
bool LaunchPanel::checkConnectAllowed()
{
    bool result = false;

    if (p_slctPrefs != NULL)
    {
        if (p_slctPrefs->isOptionSupported("UN"))
        {
            //  An empty Username on this computer is the user's own login:
            //  the job runs here (updatePreferences fills in the name).
            string user = (string)p_usernameTextCtrl->GetValue();
            result = (STLUtil::trim(user)).size() > 0 || namesThisHost();
        }
    }

    return result;
}


/**
 *  True when the selected machine is this computer and, with no Username,
 *  the job runs here rather than over the remote shell (#144).
 */
bool LaunchPanel::namesThisHost() const
{
    if (p_slctPrefs == NULL)
        return false;
    RefMachine *machRgstn = p_slctPrefs->getRegisteredMachine();
    if (machRgstn == NULL)
        return false;
    return !RCommand::isRemote(machRgstn->fullname(),
                    (string)p_remShellChoice->GetStringSelection(), "");
}


/**
 *  True when the job for the selected machine runs on this computer: the
 *  machine names this host and the Username is empty or the user's own.
 *  Asked of RCommand::isRemote() as the launch does.
 */
bool LaunchPanel::runsHere() const
{
    if (p_slctPrefs == NULL)
        return false;
    RefMachine *machRgstn = p_slctPrefs->getRegisteredMachine();
    if (machRgstn == NULL)
        return false;
    string user;
    if (p_slctPrefs->isOptionSupported("UN"))
        user = STLUtil::trim((string)p_usernameTextCtrl->GetValue());
    return !RCommand::isRemote(machRgstn->fullname(),
                    (string)p_remShellChoice->GetStringSelection(), user);
}


/**
 *  A job that runs here needs no login, password or remote shell, so the
 *  Remote Machine Access section is left out and only what still has an
 *  effect (another Username, Scratch Directory, Machine settings) sits
 *  under Advanced.  A Username for another user on a machine naming this
 *  host is the deliberate remote route: the section is shown then.
 *  The machine, not the typed name, decides where the Username field
 *  lives, so it never moves while the user types in it.
 */
//  A hidden star would collapse its grid column and shift the field to the
//  left of the rows that show one; painting it in the background keeps the
//  fields on one x.
static void starShown(wxWindow *st, bool shown)
{
    st->SetForegroundColour(shown ? ewxThemeColours::statusText(ewxThemeColours::BAD)
                                  : st->GetParent()->GetBackgroundColour());
    st->Refresh();
}


void LaunchPanel::refreshRemoteSection()
{
    const bool thisHost = namesThisHost();
    //  A queued machine keeps the full form, as in 9.2.2, even on this
    //  host: the simplified local form is for jobs started directly here.
    const bool batch = p_slctPrefs->isOptionSupported("Q");
    const bool fold = thisHost && !batch;
    const bool hide = runsHere() && !batch;
    if (wxWindow *req = FindWindow(ID_STATIC_WXLAUNCHER_USERNAMEREQUIRED))
        starShown(req, !thisHost);

    this->placeAdvancedWidgets(fold);

    if (wxWindow *userPanel = FindWindow(ID_PANEL_WXLAUNCHER_USERNAME))
        userPanel->Show(p_slctPrefs->isOptionSupported("UN"));
    if (wxWindow *block = FindWindow(ID_PANEL_WXLAUNCHER_6))
        block->Show(!hide);
    //  A job that runs here has no password or shell to give; a queued one
    //  still shows its Username (another name is the ssh-to-self route).
    {
        const bool here = runsHere();
        if (wxWindow *shellPanel = FindWindow(ID_PANEL_WXLAUNCHER_REMSHELL))
            shellPanel->Show(!here);
        p_shellOpenButton->Show(!here);
        p_password1Panel->Show(!here && p_slctPrefs->isOptionSupported("PW"));
    }
    if (wxWindow *heading = FindWindow(ID_STATIC_WXLAUNCHER_REMOTEHEADING))
    {
        wxSizer *row = heading->GetContainingSizer();
        wxWindow *parent = heading->GetParent();
        if (row && parent && parent->GetSizer())
            parent->GetSizer()->Show(row, !hide, true);
    }

    // Another user's login saved for this host: show where it is.
    if (fold && !hide && !p_advOpen)
        this->setAdvanced(true, false);

    for (wxWindowList::compatibility_iterator n =
             p_calcDrctyPanel->GetChildren().GetFirst(); n; n = n->GetNext())
        if (wxStaticText *st = wxDynamicCast(n->GetData(), wxStaticText))
            if (st->GetLabel() == "*")
                starShown(st, !hide);

    // Nothing is marked required for a local job, so neither is the key.
    if (wxWindow *key = FindWindow(ID_STATIC_WXLAUNCHER_REQUIREDFIELDSKEY))
        if (wxSizer *row = key->GetContainingSizer())
            for (size_t i = 0; i < row->GetItemCount(); i++)
                if (wxStaticText *st = wxDynamicCast(row->GetItem(i)->GetWindow(), wxStaticText))
                    if (st == key)   // emptied, not hidden: it pushes Launch right
                        st->SetLabel(hide ? "" : "Required value");
                    else if (st->GetLabel() == "*")
                        starShown(st, !hide);
}


/**
 *  The profile row goes in under the machine choice. Built here, not in the
 *  generated layout, so the form's sizers stay as they are.
 */
void LaunchPanel::buildProfileRow()
{
    wxWindow *machRow = p_machinesChoice->GetParent()->GetParent();
    wxWindow *top = machRow->GetParent();
    wxSizer *sz = top->GetSizer();
    size_t at = 0;
    for (; at < sz->GetItemCount(); at++)
        if (sz->GetItem(at)->GetWindow() == machRow)
            break;

    p_profilePanel = new wxPanel(top);
    wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
    p_profilePanel->SetSizer(row);
    p_profileLabel = new wxStaticText(p_profilePanel, wxID_ANY, "Profile:",
                                      wxDefaultPosition, FromDIP(wxSize(120, -1)));
    p_profileChoice = new wxChoice(p_profilePanel, wxID_ANY);
    p_profileChoice->SetToolTip("An allocation profile of this machine: account, run directory, scratch directory and queue. Profiles are made in Register Machines.");
    row->Add(p_profileLabel, 0, wxALIGN_CENTER_VERTICAL|wxLEFT, 3);
    row->Add(p_profileChoice, 0, wxALIGN_CENTER_VERTICAL|wxALL, 3);
    sz->Insert(at + 1, p_profilePanel, 0, wxGROW|wxALL, 3);
    p_profilePanel->Hide();

    p_profileChoice->Bind(wxEVT_CHOICE, &LaunchPanel::profileChoiceCB, this);
}


/**
 *  What the profile row shows for the selected machine and p_profile.
 */
void LaunchPanel::refreshProfileControls()
{
    vector<string> names = p_slctPrefs->profileNames();

    p_profileChoice->Clear();
    for (size_t i = 0; i < names.size(); i++)
        p_profileChoice->Append(names[i]);
    p_profileChoice->SetStringSelection(p_profile);

    bool several = names.size() > 1;
    p_profileLabel->Show(several);
    p_profileChoice->Show(several);
    p_profilePanel->Show(several);
    p_profilePanel->Layout();
}


/**
 *  The per-allocation values as the controls show them, under name; a value
 *  the machine has no field for keeps what the profile held.
 */
AllocationProfiles::Profile LaunchPanel::profileFromControls(const string& name)
{
    AllocationProfiles::Profile p = p_slctPrefs->getProfile(p_profile);
    p.name = name;

    if (p_slctPrefs->isOptionSupported("Q") && p_queueChoice->GetCount() > 0)
        p.queue = (string)(p_queueChoice->GetStringSelection());

    if (p_slctPrefs->isOptionSupported("AA"))
        p.account = STLUtil::trim((string)(p_allocAcctTextCtrl->GetValue()));

    if (p_slctPrefs->isOptionSupported("RD"))
        p.rundir = STLUtil::trim((string)(p_calcDrctyTextCtrl->GetValue()));

    p.scratchdir = STLUtil::trim((string)(p_scratchDrctyTextCtrl->GetValue()));
    return p;
}


void LaunchPanel::selectProfile(const string& name)
{
    sayClear();
    this->updatePreferences();     // the edits stay with the profile being left
    this->ensureEditsApplied();
    p_profile = p_slctPrefs->chooseProfile(name, true);
    p_slctPrefs->setLastProfile(p_profile);
    MachinePreferences::saveChanges();
    this->refreshControls();
}


void LaunchPanel::profileChoiceCB(wxCommandEvent& event)
{
    int k = p_profileChoice->GetSelection();
    if (k >= 0 && !p_inCtrlUpdate)
        this->selectProfile((string)p_profileChoice->GetString(k));
}


bool LaunchPanel::hookProfile(const string& name)
{
    vector<string> names = p_slctPrefs->profileNames();
    for (size_t i = 0; i < names.size(); i++)
        if (AllocationProfiles::lower(names[i]) == AllocationProfiles::lower(name))
        {
            this->selectProfile(names[i]);
            return true;
        }
    return false;
}


/**
 *  Put the read-only submission mode beside Machine settings. Keeping both
 *  controls in one row lets the Advanced fold move them together.
 */
void LaunchPanel::buildSubmissionModeRow()
{
    wxWindow *parent = p_machSettingsButton->GetParent();
    wxSizer *sizer = p_machSettingsButton->GetContainingSizer();
    wxSizerItem *item = sizer->GetItem(p_machSettingsButton);
    size_t index = 0;
    for (; index < sizer->GetItemCount(); index++)
        if (sizer->GetItem(index) == item)
            break;
    const int proportion = item->GetProportion();
    const int flags = item->GetFlag();
    const int border = item->GetBorder();
    sizer->Detach(p_machSettingsButton);

    p_machineSettingsRow = new wxPanel(parent, wxID_ANY, wxDefaultPosition,
                                       wxDefaultSize, wxBORDER_NONE);
    wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
    p_machineSettingsRow->SetSizer(row);
    p_machSettingsButton->Reparent(p_machineSettingsRow);
    row->Add(p_machSettingsButton, 0, wxALIGN_CENTER_VERTICAL);
    p_submissionModeText = new ewxStaticText(p_machineSettingsRow, wxID_ANY,
        _("Local Submission"), wxDefaultPosition, wxDefaultSize, wxALIGN_LEFT);
    p_submissionModeText->SetMinSize(FromDIP(wxSize(145, -1)));
    row->Add(p_submissionModeText, 0, wxALIGN_CENTER_VERTICAL|wxLEFT, 8);
    sizer->Insert(index, p_machineSettingsRow, proportion, flags, border);
}


void LaunchPanel::refreshSubmissionMode()
{
    if (p_submissionModeText == NULL)
        return;

    bool remote = false;
    if (p_taskJob != NULL && p_slctPrefs != NULL)
    {
        RefMachine *machine = p_slctPrefs->getRegisteredMachine();
        remote = machine != NULL && !machine->noRemoteAccess() &&
                 !machine->userSubmit() &&
                 ServerList::remoteSubmitSelected(
                     p_taskJob->getURL().toString());
    }
    p_submissionModeText->SetLabel(
        remote ? _("Remote Submission") : _("Local Submission"));
}


/**
 *  The fold's button and panel go in after the directories.  A button, not
 *  a wxCollapsiblePane, as in Register Machines.
 */
void LaunchPanel::buildAdvanced()
{
    wxWindow *dirs = p_calcDrctyPanel->GetParent();
    wxWindow *top = dirs->GetParent();
    wxSizer *sz = top->GetSizer();
    size_t at = 0;
    for (; at < sz->GetItemCount(); at++)
        if (sz->GetItem(at)->GetWindow() == dirs)
            break;

    p_advButton = new wxButton(top, wxID_ANY,
        wxString::FromUTF8("\xe2\x96\xb8 Advanced"),
        wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT|wxBORDER_NONE);
    p_advButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        this->setAdvanced(!p_advOpen, true);
    });
    p_advPanel = new wxPanel(top);
    p_advPanel->SetSizer(new wxBoxSizer(wxVERTICAL));
    sz->Insert(at + 1, p_advButton, 0, wxALIGN_LEFT|wxLEFT, 6);
    sz->Insert(at + 2, p_advPanel, 0, wxGROW|wxLEFT|wxRIGHT, 3);
    p_advButton->Hide();
    p_advPanel->Hide();

    wxWindow *wins[3] = { FindWindow(ID_PANEL_WXLAUNCHER_USERNAME),
                          p_scratchDrctyPanel, p_machineSettingsRow };
    for (int i = 0; i < 3; i++)
    {
        wxSizer *s = wins[i]->GetContainingSizer();
        wxSizerItem *it = s->GetItem(wins[i]);
        size_t idx = 0;
        for (; idx < s->GetItemCount(); idx++)
            if (s->GetItem(idx) == it)
                break;
        p_slots[i] = { wins[i], wins[i]->GetParent(), s, idx,
                       it->GetProportion(), it->GetFlag(), it->GetBorder() };
    }

    //  Moved into the fold, these controls are no longer below the panel
    //  whose event table handles them, so they are bound directly.
    p_usernameTextCtrl->Bind(wxEVT_TEXT, &LaunchPanel::usernameTextCtrlUpdateCB, this);
    if (wxWindow *sc = FindWindow(ID_TEXTCTRL_WXLAUNCHER_SCRATCHDIR))
        sc->Bind(wxEVT_TEXT, &LaunchPanel::scratchDirectoryTextCtrlUpdateCB, this);
    p_machSettingsButton->Bind(wxEVT_BUTTON, &LaunchPanel::machRegisterMenuitemClickCB, this);

    bool open = false;
    ewxConfig::getConfig("wxlauncher.ini")->Read("/Launcher/AdvancedOpen", &open, false);
    p_advOpen = open;
}


void LaunchPanel::setAdvanced(bool open, bool save)
{
    p_advOpen = open;
    p_advButton->SetLabel(wxString::FromUTF8(open ? "\xe2\x96\xbe Advanced"
                                                  : "\xe2\x96\xb8 Advanced"));
    p_advPanel->Show(p_inFold && open);
    if (save)
    {
        ewxConfig *cfg = ewxConfig::getConfig("wxlauncher.ini");
        cfg->Write("/Launcher/AdvancedOpen", open);
        cfg->Flush();
    }
    this->Layout();
    this->refit();
}


/**
 *  Move Username, Scratch Directory and Machine settings into the fold or
 *  back to their places; a remote machine shows them where they always were.
 */
void LaunchPanel::placeAdvancedWidgets(bool inFold)
{
    if (inFold != p_inFold)
    {
        for (int i = 0; i < 3; i++)
        {
            FoldSlot &s = p_slots[i];
            if (inFold)
            {
                s.sizer->Detach(s.win);
                s.win->Reparent(p_advPanel);
                //  The fields span the column; the button keeps its size.
                p_advPanel->GetSizer()->Add(s.win, 0,
                    (s.win == p_machineSettingsRow ? wxALIGN_LEFT : wxGROW)|wxALL, 3);
            }
            else
            {
                p_advPanel->GetSizer()->Detach(s.win);
                s.win->Reparent(s.parent);
                s.sizer->Insert(s.idx, s.win, s.prop, s.flag, s.border);
            }
        }
        p_inFold = inFold;
    }
    p_advButton->Show(inFold);
    p_advPanel->Show(inFold && p_advOpen);
    p_advButton->SetLabel(wxString::FromUTF8(p_advOpen ? "\xe2\x96\xbe Advanced"
                                                       : "\xe2\x96\xb8 Advanced"));
}


void LaunchPanel::verifyMachineListLocation(bool cnctAllwd)
{
    string refname = p_slctPrefs->getItemKey();
    int k = p_machinesChoice->FindString(refname);
    int linePostn = ((p_numCfgd == 0) ? -1 : p_numCfgd);

    if (cnctAllwd && (k > linePostn))
    {
        if (linePostn < 0)
        {
            //  Insert a line at position 0, increment position of selected item
            p_machinesChoice->Insert(s_machSeparator, 0);
            linePostn = 0;
            k++;
        }

        this->relocateMachineListItem(k, linePostn);
        linePostn++;

        if (linePostn == p_numIncl)
            p_machinesChoice->Delete(linePostn);

    }
    else if ((k < linePostn) && !cnctAllwd)
    {
        if (linePostn == p_numIncl)
        {
            p_machinesChoice->Append(s_machSeparator);
        }

        this->relocateMachineListItem(k, linePostn + 1);
        linePostn--;

        if (linePostn == 0)
            p_machinesChoice->Delete(linePostn);
    }

    p_machinesChoice->SetStringSelection(refname);
}


/**
 *  Returns true/false depending on whether all requirements for launching a
 *  job on the selected compute server have been met.
 */
bool LaunchPanel::checkLaunchAllowed()
{
    bool result = false;

    if (p_slctPrefs != NULL)
    {
        RefMachine *machRgstn = p_slctPrefs->getRegisteredMachine();

        bool cnctAllwd = checkConnectAllowed();
        result = checkLaunchAllowed(machRgstn, cnctAllwd);
    }

    return result;
}


/**
 *  Returns true/false depending on whether all requirements for launching a
 *  job on the selected compute server have been met.
 */
bool LaunchPanel::checkLaunchAllowed(bool cnctAllwd)
{
    bool result = false;

    if (p_slctPrefs != NULL)
    {
        RefMachine *machRgstn = p_slctPrefs->getRegisteredMachine();
        result = checkLaunchAllowed(machRgstn, cnctAllwd);
    }

    return result;
}


/**
 *  Returns true/false depending on whether all requirements for launching a
 *  job on the selected compute server have been met.
 */
bool LaunchPanel::checkLaunchAllowed(RefMachine *machRgstn, bool cnctAllwd)
{
    //  Issue #94: for a noRemoteAccess machine there is no connection to
    //  allow, so requiring one here disables the Launch button outright and
    //  clicking it does nothing at all -- no message, no error. checkConnect
    //  Allowed() returns false unless the machine supports the "UN" option
    //  AND a username has been typed, and a machine ECCE never contacts has
    //  no business asking for either. The connect requirement is therefore
    //  waived for these; everything below it (job state, the machine having
    //  the code, queue/account/directory fields) still applies, because the
    //  input deck and submit script are generated exactly as they would be
    //  for a real machine.
    bool localOnly = (machRgstn != (RefMachine*)0 && machRgstn->noRemoteAccess());

    bool result = ((cnctAllwd || localOnly) && (p_taskJob != NULL)
                             && (p_taskJob->getState() == ResourceDescriptor::STATE_READY));

    if (result)
    {
        //  If this point is reached, then we know that p_taskJob is not null
        string code = p_taskJob->application()->getCodeName();
        result = (result && machRgstn->offersCode(code));
    }

    if (result && p_slctPrefs->isOptionSupported("Q"))
    {
        result = result && (p_queueChoice->GetSelection() >= 0);
    }

    if (result && p_slctPrefs->isOptionSupported("AA"))
    {
        result = result && ((STLUtil::trim((string)(p_allocAcctTextCtrl->GetValue()))).size() > 0);
    }

    if (result && p_slctPrefs->isOptionSupported("RD"))
    {
        string fpath = STLUtil::trim((string)(p_calcDrctyTextCtrl->GetValue()));
        result = result && (fpath.size() > 0);
    }

    return result;
}


/**
 *  Update properties of the current preferences with values from the graphical
 *  controls.
 */
void LaunchPanel::updatePreferences()
{
    string remShell = (string)(p_remShellChoice->GetStringSelection());
    p_slctPrefs->setRemoteShell(remShell);

    if (p_slctPrefs->isOptionSupported("Q"))
    {
        p_slctPrefs->setProcessors(p_batchProcsParamEdit->getValue());
        p_slctPrefs->setNodes(p_batchNodesParamEdit->getValue());
        if (p_threadsSpin != NULL)
            p_slctPrefs->setThreads(this->threadsPerProcess());
        if (p_gpuSpin != NULL)
        {
            p_slctPrefs->setGpus(p_gpuSpin->GetValue());
            p_slctPrefs->setGpuType(this->chosenGpuType());
        }

        if (p_slctPrefs->isOptionSupported("TL"))
            p_slctPrefs->setMaxWallTime(p_wallTimeEdit->getValue());

        if (p_slctPrefs->isOptionSupported("MM"))
            //  Field is GB; setMemoryLimit()/MachinePreferences store MB.
            p_slctPrefs->setMemoryLimit(MemoryUnits::gbToMB(p_maxMemoryParamEdit->getValue()));

        if (p_slctPrefs->isOptionSupported("SS"))
            p_slctPrefs->setScratchSpace(p_minScratchParamEdit->getValue());
    }
    else
    {
        p_slctPrefs->setProcessors(p_wkstnProcsParamEdit->getValue());

        int k = p_priorityChoice->GetSelection();
        p_slctPrefs->setPriority(s_priorityLevels[k]);
    }

    if (p_slctPrefs->isOptionSupported("UN"))
    {
        string ptext = (string)p_usernameTextCtrl->GetValue();

        if ((STLUtil::trim(ptext)).empty())
            p_slctPrefs->setUsername(Ecce::realUser());
        else
            p_slctPrefs->setUsername(ptext);
    }

    //  Account, run and scratch directory and queue belong to the profile in
    //  use, so a second allocation never overwrites the first's.
    p_slctPrefs->setProfile(this->profileFromControls(p_profile));
    p_slctPrefs->setLastProfile(p_profile);
    p_prefsEdited = false;
}


/**
 *  Notify other interested Ecce tools, via messaging, that the preferences have
 *  changed for the indicated machine.
 */
void LaunchPanel::prefsChangeNotify(string refname)
{
    //  Publish a prefs_updated message; the test hook runs without a broker.
    if (getenv("ECCE_LAUNCHER_SCRIPT") != NULL)
        return;
    JMSMessage* mesg = newMessage();

    mesg->addProperty("machName", refname);
    publish("ecce_machconf_changed", *mesg);
}


/**
 *  Machine selection has changed.  This method first establishes that
 *  the change did not arise programmatically--that it is the result of
 *  user interaction.  It also establishes whether it was the separator line
 *  between the configured and unconfigured machines that was selected.
 *  If it was the separator line, then the selection is effectively cancelled.
 *  If it is one of the machines, then save any changes to the current preferences,
 *  select the new preferences, and update the graphical interface.
 */
void LaunchPanel::machinesChoiceSelectedCB(wxCommandEvent& event)
{
    string slctKey = ((p_slctPrefs != NULL) ? p_slctPrefs->getItemKey() : "");
    int k = p_machinesChoice->GetSelection();

    if (p_machinesChoice->FindString(slctKey) != k)
    {
        int linePostn = ((p_numCfgd == 0) ? -1 : p_numCfgd);

        if (k == linePostn)
            p_machinesChoice->SetStringSelection(slctKey);

        else
        {
            sayClear();

            this->ensureEditsApplied();
            p_slctPrefs = (MachinePreferences *)p_machinesChoice->GetClientData(k);

            this->refreshControls();
        }
    }
}


/**
 *  Return true/false depending on whether editing is allowed on the interface.
 */
bool LaunchPanel::getEditAllowed()
{
    return p_editAllwd;
}


/**
 *  Allow/disallow editing.  This method typically called when launching a job
 *  to prevent the user from changing the launch parameters, and when resetting an inactive job to
 *  restart.
 */
void LaunchPanel::setEditAllowed(bool allwd, bool shellOpenAvbl)
{
    if (p_editAllwd != allwd)
    {
        p_editAllwd = allwd;
        ewxWindowUtils::setCustomDisabledStyle(this, p_editAllwd);
        p_messagesFeedback->setEditStatus(p_editAllwd ? WxFeedback::EDIT : WxFeedback::READONLY);

        if (shellOpenAvbl)   //  Ensure that the shell open button is still available
            p_shellOpenButton->setCustomDisabledStyle(true);

        //  Changing a machine's settings does not edit this launch.
        p_machSettingsButton->setCustomDisabledStyle(true);
    }
}


/**
 *  Display the indicated message in the feedback area.
 */
// One message area per host: a window shows them in its feedback box, the
// Set-up area in the editor's own.
void LaunchPanel::say(const string& text, const WxFeedback::Severity& severity,
                      const bool& clear, const bool& flush)
{
    if (p_host->inlineWarnings())
        p_host->message(text, (int)severity);
    else
        p_messagesFeedback->setMessage(text, severity, clear, flush);
}


void LaunchPanel::sayClear()
{
    p_missingSaid.clear();
    if (p_host->inlineWarnings())
        p_host->message("", (int)WxFeedback::INFO);
    else
        p_messagesFeedback->clearMessage();
}


// The field labels share one fixed width so the fields line up; a label
// wider than that at a large font or display scale widens the whole column
// instead of being cut (#1143).
void LaunchPanel::fitLabelColumn()
{
    const int column = FromDIP(120);
    std::vector<wxStaticText*> labels;
    std::function<void(wxWindow*)> walk = [&](wxWindow *w) {
        for (wxWindow *c : w->GetChildren()) {
            wxStaticText *t = wxDynamicCast(c, wxStaticText);
            if (t && t->GetMinSize().x == column) labels.push_back(t);
            walk(c);
        }
    };
    walk(this);
    int width = column;
    for (wxStaticText *t : labels) width = std::max(width, t->GetBestSize().x);
    if (width == column) return;
    for (wxStaticText *t : labels) t->SetMinSize(wxSize(width, -1));
}


// Embedded in the Set-up area: no feedback box or required-value key, the
// fields shrink with the area and Launch sits under them.
void LaunchPanel::compactLayout()
{
    p_messagesFeedback->Hide();
    for (long id : {(long)ID_STATICTEXT, (long)ID_STATIC_WXLAUNCHER_REQUIREDFIELDSKEY})
        if (wxWindow *w = FindWindow(id)) w->Hide();
    for (wxWindow *c : p_calcDrctyPanel->GetChildren())
        if (wxStaticText *t = dynamic_cast<wxStaticText*>(c))
            if (t->GetLabel() == "*") t->SetLabel("");
    // One width for all of them, growing with the area; the minimum leaves
    // the labels room in the Set-up column (424 px at a 1024 px window), which has no horizontal
    // scrolling to spare (#1282).
    for (wxWindowID id : {ID_TEXTCTRL_WXLAUNCHER_USERNAME, ID_TEXTCTRL_WXLAUNCHER_CALCDIR,
                          ID_TEXTCTRL_WXLAUNCHER_SCRATCHDIR, ID_TEXTCTRL_WXLAUNCHER_ALLOCACCT}) {
      wxWindow *w = FindWindow(id);
      wxSizer *sz = w ? w->GetContainingSizer() : 0;
      wxSizerItem *it = sz ? sz->GetItem(w) : 0;
      if (!it) continue;
      it->SetFlag(it->GetFlag() | wxEXPAND);
      w->SetMinSize(FromDIP(wxSize(260, -1)));
    }
    // Below the button, not beside it: one row of both is wider than the column.
    if (wxBoxSizer *row = dynamic_cast<wxBoxSizer*>(p_machineSettingsRow->GetSizer())) {
      row->SetOrientation(wxVERTICAL);
      row->GetItem(p_machSettingsButton)->SetFlag(wxALIGN_LEFT);
      wxSizerItem *mode = row->GetItem(p_submissionModeText);
      mode->SetFlag(wxALIGN_LEFT|wxTOP);
      mode->SetBorder(FromDIP(2));
    }
    SetMinSize(wxDefaultSize);   // set to the width of the first layout
    Layout();
}


void LaunchPanel::showFeedbackMessage(string mesg, WxFeedback::Severity severity)
{
    say(mesg, severity);
}


/**
 *  Launch the job on the selected machine with the parameters set in the graphical
 *  interface.  In many cases, the task job already has some of its parameters set,
 *  and these could be different than those contained in the preferences object;
 *  however, any differences will be reflected in the UI.  This method will first save
 *  the job, launch it, then ensure that the selected machine is at the top of the
 *  list in the combobox, and within the MachinePreferences collection itself.
 */
void LaunchPanel::launchButtonClickCB(wxCommandEvent& event)
{
    //  Inline warnings: this click accepts the warning shown, so the checks
    //  that raised it pass on this run.
    if (!p_pendingWarning.empty())
    {
        p_acked.insert(p_pendingWarning);
        p_pendingWarning.clear();
    }
    runLaunch();
    if (p_pendingWarning.empty())
    {
        p_acked.clear();
        setLaunchLabel("Launch");
    }
}


// Inline hosts: the warning is on show with Launch anyway as the button.
void LaunchPanel::launchCancelled()
{
    if (p_pendingWarning.empty())
        say("Launch cancelled.", WxFeedback::INFO);
}


// A relabelled button keeps the size of its old label until the sizer is
// told, so "Launch anyway" was cut off on Windows.
void LaunchPanel::setLaunchLabel(const wxString& label)
{
    p_launchButton->SetLabel(label);
    p_launchButton->InvalidateBestSize();
    p_launchButton->GetParent()->Layout();
    // GTK does not hand the new size on inside a tab whose own size stays,
    // and draws a button waiting for its size without the label.
    ToolTabs::allocate(p_launchButton->GetParent());
}


bool LaunchPanel::inlineConfirm(const string& text)
{
    if (p_acked.count(text))
        return true;
    p_pendingWarning = text;
    say(text, WxFeedback::WARNING);
    setLaunchLabel("Launch anyway");
    return false;
}


void LaunchPanel::runLaunch()
{
    if (p_jobStaged)
        this->cancelStagedLaunch();

    this->refreshLaunchControls();

    sayClear();

    this->ensureEditsApplied(true);
    if (p_taskJob != NULL &&
        !confirmMpiLauncher(p_taskJob->application()->getCodeName()))
    {
        launchCancelled();
        return;
    }
    if (!confirmQmSize())
    {
        launchCancelled();
        return;
    }
    this->launchCalc(true);
}


// A range of times in round minutes, or in hours from 90 minutes up.
static string roughRange(double lo, double hi)
{
    char buf[96];
    if (hi < 60.0)
        return "under a minute";
    if (hi < 90.0 * 60.0)
        snprintf(buf, sizeof(buf), "%.0f to %.0f minutes", lo / 60.0, hi / 60.0);
    else
        snprintf(buf, sizeof(buf), "%.1f to %.1f hours", lo / 3600.0, hi / 3600.0);
    return buf;
}


/**
 * The text of the ECCE-QM size warning, "" when the run is small.  ECCE-QM
 * keeps the two-electron integrals in memory (nbf^4 bytes: 170 MB at 114
 * functions, 4 GB at 250) and a frequency run does 6N gradients, so its time
 * grows as N^2 * nbf: about 0.06 N^2 nbf s for DFT on 8 idle cores, a third
 * of that for HF (docs/qm/README.md).  A 4-core laptop takes twice as long.
 * Raman activities add a polarisability (six more SCFs) at every displaced
 * geometry, about seven times the frequency run.  With density fitting only
 * the fitted integrals are kept (src/qm/df.cpp: naux nbf^2 / 2 doubles, naux
 * at most about 5 nbf), so memory is mentioned from the same 0.5 GB on that
 * 150 functions need without it.
 */
string LaunchPanel::qmSizeWarning(const string& runType, bool dft, size_t atoms, int nbf,
                                  bool raman, bool fitted)
{
    string msg;
    double work = (double)atoms * (double)atoms * (double)nbf;
    bool frequencies = runType == "Vibration" || runType == "GeoVib";
    if (frequencies && raman)
        work *= 7.0;
    if (frequencies && work > (dft ? 5000.0 : 15000.0))
    {
        double desktop = work * (dft ? 0.06 : 0.02);
        msg = "A " + string(runType == "Vibration" ? "frequency" : "geometry and frequency") +
              " run" + (raman ? " with Raman activities" : "") + " on " +
              StringConverter::toString((int)atoms) + " atoms with " +
              StringConverter::toString(nbf) + " basis functions takes roughly " +
              roughRange(desktop, 2.0 * desktop) +
              " on a typical laptop (the shorter time is for an 8-core desktop).";
    }
    double bytes = fitted ? 20.0 * nbf * nbf * nbf : (double)nbf * nbf * nbf * nbf;
    if (fitted ? bytes > 0.5e9 : (atoms > 25 || nbf > 150))
    {
        char buf[64];
        if (bytes >= 1.0e9)
            snprintf(buf, sizeof(buf), "%.1f GB", bytes / 1.0e9);
        else
            snprintf(buf, sizeof(buf), "%.0f MB", bytes / 1.0e6);
        if (!msg.empty())
            msg += "\n\n";
        msg += string("ECCE-QM keeps the ") + (fitted ? "fitted" : "two-electron") +
               " integrals in memory: " +
               StringConverter::toString((int)atoms) + " atoms and " +
               StringConverter::toString(nbf) + " basis functions need about " + buf +
               " of RAM" + (fitted ? "." : " (170 MB at 114 functions, 4 GB at 250).");
    }
    return msg;
}


// As in ai.ecceqm: a stored tick is ignored with a range-separated functional.
bool LaunchPanel::qmDensityFitting(GUIValues *details, const TTheory *theory)
{
    if (details == NULL || densityFittingNote(details).empty())
        return false;
    GUIValue *xc = details->get("ES.Theory.DFT.XCFunctionals");
    const string functional = xc != NULL && theory != NULL && theory->category() == "DFT"
                                  ? xc->getValueAsString() : string();
    return functional != "CAM-B3LYP" && functional != "wB97X" && functional != "LC-wPBE";
}


bool LaunchPanel::qmDensityFitting()
{
    ICalculation *calc = dynamic_cast<ICalculation*>(p_taskJob);
    if (calc == NULL)
        return false;
    std::unique_ptr<GUIValues> details(calc->guiparams());
    std::unique_ptr<TTheory> theory(calc->theory());
    return qmDensityFitting(details.get(), theory.get());
}


/**
 * Launch of an ECCE-QM calculation that is large for a student machine: say
 * how long it is likely to take and how much memory it needs, and offer
 * Cancel.  Only a warning; launching as set is the default.  False when the
 * user cancelled.
 */
bool LaunchPanel::confirmQmSize()
{
    if (p_taskJob == NULL || p_taskJob->application()->getCodeName() != "ECCE-QM")
        return true;
    ICalculation *calc = dynamic_cast<ICalculation*>(p_taskJob);
    if (calc == NULL)
        return true;

    string msg;
    Fragment *frag = calc->fragment();
    TGBSConfig *config = calc->gbsConfig();
    TTheory *theory = calc->theory();
    bool raman = false, fitted = false;
    string solventMsg;
    GUIValues *details = calc->guiparams();
    if (details != NULL)
    {
        GUIValue *solv = details->get("ES.Theory.ECCEQM.Solvent");
        GUIValue *tick = details->get("ES.Runtype.Vibration.UseRaman");
        raman = tick != NULL && tick->getValueAsString() == "1";
        fitted = qmDensityFitting(details, theory);
        solventMsg = qmSolventWarning(solv != NULL ? solv->getValueAsString() : string(),
                                      calc->runtype().name(), raman);
        delete details;
    }
    if (frag != NULL && config != NULL && theory != NULL)
    {
        TagCountMap *tags = frag->tagCountsSTL();
        if (tags != NULL)
        {
            msg = qmSizeWarning(calc->runtype().name(), theory->category() == "DFT",
                                frag->numAtoms(), config->num_functions(*tags), raman, fitted);
            delete tags;
        }
    }
    delete frag;
    delete config;
    delete theory;
    const bool sizeWarn = !msg.empty();
    if (!solventMsg.empty())
        msg = solventMsg + (msg.empty() ? "" : "\n\n" + msg);
    if (msg.empty())
        return true;

    if (p_host->inlineWarnings())
        return inlineConfirm(msg);
    ewxMessageDialog dlg(this, msg, sizeWarn ? "Large ECCE-QM calculation" : "ECCE-QM solvent", wxICON_EXCLAMATION);
    dlg.AddButton(wxID_CANCEL, "Cancel");
    dlg.AddButton(wxID_YES, "Launch anyway")->SetDefault();
    return dlg.ShowModal() == wxID_YES;
}


// The MPI launcher the job script starts for this code on more than one
// core, when it cannot be found here; "" when it is found or not needed.
// A user command or setup snippet in CONFIG may bring its own MPI (a
// module load, say), so a code configured that way is not checked.
static string missingMpiLauncher(const string& code, RefMachine *mach)
{
    string key;
    StringConverter::toLower(code, key);
    if (key == "nwchemmd")
        key = "nwchem";          // gensub runs NWChemMD with the nwchem entry
    if (key != "nwchem" && key != "orca" && key != "quantumespresso" &&
        key != "cp2k" && key != "gromacs")
        return "";

    map<string,string> cfg = RefMachine::config(mach->refname());
    auto value = [&cfg](const string& k) {
        map<string,string>::const_iterator it = cfg.find(k);
        return it == cfg.end() ? string() : STLUtil::trim(it->second);
    };
    if (!value(key + "command").empty() || !value(key + "_setup").empty() ||
        !value("setup").empty())
        return "";

    string exe = value(key);
    string::size_type slash = exe.find_last_of("/\\");
    string base = slash == string::npos ? exe : exe.substr(slash + 1);
    if (key == "gromacs" && base.compare(0, 7, "gmx_mpi") != 0)
        return "";               // thread-MPI gmx needs no mpirun
    if (key == "cp2k" && base.size() >= 4 &&
        (base.compare(base.size() - 4, 4, "ssmp") == 0 ||
         base.compare(base.size() - 4, 4, "sopt") == 0))
        return "";               // the threads-only builds run without mpirun

#ifdef __WXMSW__
    string launcher = key == "orca" ? "mpiexec" : "mpirun";
    wxString file = launcher + ".exe";
#else
    string launcher = "mpirun";
    wxString file = launcher;
#endif
    wxPathList dirs;
    dirs.AddEnvList("PATH");
    if (!value("xappspath").empty())
        dirs.Add(value("xappspath"));
    if (!value("qmgrpath").empty())
        dirs.Add(value("qmgrpath"));
    if (slash != string::npos) {
        dirs.Add(exe.substr(0, slash));
        if (key == "nwchem")     // an ECCE-deployed NWChem's own MPI
            dirs.Add(exe.substr(0, slash) + "/../../system/bin");
    }
    return dirs.FindAbsoluteValidPath(file).empty() ? launcher : "";
}


/**
 * Launch with more than one core on this computer, for a code whose job
 * script starts mpirun/mpiexec that is not installed: offer one core or
 * Cancel before anything is submitted.  Remote and queued machines are not
 * checked; their PATH is not this one.  False when the user cancelled.
 */
bool LaunchPanel::confirmMpiLauncher(const string& code)
{
    if (p_slctPrefs == NULL || p_slctPrefs->isOptionSupported("Q"))
        return true;
    RefMachine *mach = p_slctPrefs->getRegisteredMachine();
    int procs = p_slctPrefs->getProcessors();
    if (mach == NULL || procs <= 1)
        return true;
    string user = p_slctPrefs->isOptionSupported("UN")
                      ? p_slctPrefs->getUsername() : "";
    if (RCommand::isRemote(mach->fullname(), p_slctPrefs->getRemoteShell(), user))
        return true;
    string missing = missingMpiLauncher(code, mach);
    if (missing.empty())
        return true;

    string mpi = missing == "mpiexec" ? "Microsoft MPI" : "Open MPI";
    string msg = code + " needs " + missing + " to run on " +
                 StringConverter::toString(procs) + " cores, and " + missing +
                 " was not found on this computer.\n\nInstall " + mpi +
                 " to run in parallel, or run this job on 1 core.";
    //  Only a warning: the search can miss an MPI the user's own setup
    //  provides, so launching as set stays the default.
    if (p_host->inlineWarnings())
        return inlineConfirm(msg);
    ewxMessageDialog dlg(this, msg, "MPI not found", wxICON_EXCLAMATION);
    dlg.AddButton(wxID_CANCEL, "Cancel");
    dlg.AddButton(wxID_OK, "Run on 1 core");
    dlg.AddButton(wxID_YES, "Launch anyway")->SetDefault();
    const int answer = dlg.ShowModal();
    if (answer == wxID_YES)
        return true;
    if (answer != wxID_OK)
        return false;

    p_inCtrlUpdate = true;
    p_wkstnProcsParamEdit->setValue(1);
    p_inCtrlUpdate = false;
    p_prefsEdited = true;
    this->ensureEditsApplied(false);
    return true;
}


/**
 * A problem the code's launch check found that the job will meet.  Only a
 * warning: the user knows best, so launching anyway is the default.  False
 * when the user cancelled.
 */
bool LaunchPanel::confirmLaunchWarning(const string& text)
{
    // A check that reworded the tool's message sends the original after a
    // marker line; it goes in a closed pane.
    string shown = text, original;
    const string mark = "\nECCE-ORIGINAL-MESSAGE\n";
    size_t at = text.find(mark);
    if (at != string::npos)
    {
        shown = text.substr(0, at);
        original = text.substr(at + mark.size());
    }
    // the text is UTF-8 (a real minus sign); a byte string that is not falls
    // back to the 8-bit reading
    wxString msg = wxString::FromUTF8(shown.c_str());
    if (msg.empty() && !shown.empty())
        msg = wxString::From8BitData(shown.c_str());
    if (p_host->inlineWarnings())
        return inlineConfirm(string(msg.utf8_str()));
    ewxMessageDialog dlg(this, msg, "Launch check", wxICON_EXCLAMATION);
    if (!original.empty())
        dlg.AddDetails("grompp's message", wxString::FromUTF8(original.c_str()));
    dlg.AddButton(wxID_CANCEL, "Cancel");
    dlg.AddButton(wxID_YES, "Launch anyway")->SetDefault();
    return dlg.ShowModal() == wxID_YES;
}


void LaunchPanel::ensureEditsApplied(bool itemToFront)
{
    int slctnIdx = p_machinesChoice->GetSelection();

    if ((p_prefsEdited) || (itemToFront && (slctnIdx > 0)))
    {
        if (p_prefsEdited)
            this->updatePreferences();

        string refname = p_slctPrefs->getItemKey();

        if (itemToFront && (slctnIdx > 0))
        {
            MachinePreferences::moveItemToFront(refname);
            this->relocateMachineListItem(refname, 0);
            p_machinesChoice->SetStringSelection(refname);
        }

        MachinePreferences::saveChanges();

        if (p_prefsEdited)
        {
            string msg = "Machine setup updated for ";
            msg += refname + ".";
            say(msg, WxFeedback::INFO);
        }

        this->prefsChangeNotify(refname);
    }
}


void LaunchPanel::relocateMachineListItem(string refname, int trgtPostn)
{
    this->relocateMachineListItem(p_machinesChoice->FindString(refname), trgtPostn);
}


void LaunchPanel::relocateMachineListItem(int actlPostn, int trgtPostn)
{
    if ((trgtPostn >= 0) && (trgtPostn <= p_machinesChoice->GetCount()))
    {
        if (actlPostn != trgtPostn)
        {
            bool prevState = p_inCtrlUpdate;
            p_inCtrlUpdate = true;

            MachinePreferences *prefs = (MachinePreferences *)p_machinesChoice->GetClientData(actlPostn);
            p_machinesChoice->Delete(actlPostn);

            if (actlPostn < trgtPostn)
                trgtPostn--;

            if (actlPostn <= p_numCfgd)
            {
                p_numCfgd--;
            }

            p_machinesChoice->Insert(prefs->getItemKey(), trgtPostn, (void *)prefs);

            if (trgtPostn <= p_numCfgd)
            {
                p_numCfgd++;
            }

            p_inCtrlUpdate = prevState;
        }
    }
}

/**
 *  Programmatically select the appropriate item in the priority combo,
 *  depending on the value of pval.
 */
void LaunchPanel::updatePriority(int pval)
{
    int k;

    if (pval < ((s_priorityLevels[0] + s_priorityLevels[1]) / 2))
        k = 0;
    else if (pval < ((s_priorityLevels[1] + s_priorityLevels[2]) / 2))
        k = 1;
    else
        k = 2;

    p_priorityChoice->SetSelection(k);
}


/**
 *  Programmatically update the graphical controls pertaining to the allocation account.
 *  This method verifies that the selected machine supports allocation accounts, and
 *  show or hides the controls appropriately.  If supported, then the value from
 *  the selected preferences is displayed.
 */
void LaunchPanel::refreshAllocationAccount()
{
    bool supported = p_slctPrefs->isOptionSupported("AA");

    if (supported)
        p_allocAcctTextCtrl->SetValue(p_slctPrefs->getProfile(p_profile).account);

    p_allocAcctPanel->Show(supported);

    //  The Queue choice no longer shares this row -- it sits beside
    //  Processors -- so the row is empty without an allocation account
    //  and is hidden outright rather than left as a zero-height cell.
    //  The queue label is always the right-aligned one now, matching
    //  Nodes: and Memory Limit: in the same column position.
    wxWindow *batch0 = FindWindow(ID_PANEL_WXLAUNCHER_BATCH0);
    if (batch0 != NULL)
        batch0->Show(supported);

    p_queueLabelLeft->Show(false);
    p_queueLabelRight->Show(true);
}


/**
 *  Load the names of the available queues into the appropriate drop-down list.
 *  Always shown for a queued machine (this method is only reached when the
 *  machine supports the "Q" option) -- even a single queue must still be
 *  visible and selectable, since isLaunchAllowed() requires a queue selection
 *  and hiding the control leaves Launch silently disabled with nothing to
 *  explain why (#131).  Queue referenced by the machRgstn object is selected
 *  and returned.
 */
const Queue * LaunchPanel::refreshQueues(RefMachine *machRgstn)
{
    const Queue *slctQueue = NULL;

    bool prevState = p_inCtrlUpdate;
    p_inCtrlUpdate = true;

    p_queueChoice->Clear();

    vector<string *> *machQueues = machRgstn->queues();
    const QueueManager *queueMngr = QueueManager::lookup(machRgstn->refname());

    if ((machQueues != NULL) && (machQueues->size() > 0))
    {
        string queueName;

        for (int i = 0; i < machQueues->size(); i++)
        {
            queueName = *(*machQueues)[i];

            p_queueChoice->Append(queueName);
            p_queueChoice->SetClientData(i, (void *)(queueMngr->queue(queueName)));
        }

        string slctnName = p_slctPrefs->getProfile(p_profile).queue;
        if (slctnName.empty())
            slctnName = p_slctPrefs->getQueueName();

        if (slctnName == "")
        {
            p_queueChoice->SetSelection(0);
        }
        else if (!p_queueChoice->SetStringSelection(slctnName))
        {
            //  The remembered queue is no longer defined for this machine
            //  (removed or renamed in Machine Registration).  Without this
            //  the choice opens BLANK, getQueueSelection() returns NULL and
            //  isLaunchAllowed() refuses with no visible reason.
            p_queueChoice->SetSelection(0);
        }

        slctQueue = this->getQueueSelection();
    }
    else if (!QueueManager::problem(machRgstn->refname()).empty())
    {
        // A broken queue registration: say what is missing (#1577).
        this->showFeedbackMessage(
            "Cannot launch on " + machRgstn->fullname() + ": " +
            QueueManager::problem(machRgstn->refname()) +
            " Fix it in Machine Registration.",
            WxFeedback::ERROR);
    }
    else
    {
        this->showFeedbackMessage(
            "No queues are defined for " + machRgstn->fullname() +
            " -- add one in Machine Registration's Queues tab.",
            WxFeedback::ERROR);
    }

    p_queuePanel->Show(true);
    p_inCtrlUpdate = prevState;

    return slctQueue;
}


/**
 *  Updates the control(s) that indicate the number of processors to
 *  use for the job on the selected machine.
 *
 *  Use of this method is appropriate only for queued machines, and
 *  must be called only after the queue for the machine is selected.
 *  The queue should not evaluate to NULL when this method is called;
 *  if it does, then some other error is occurring.
 */
void LaunchPanel::refreshProcessors(RefMachine *machRgstn, const Queue *slctQueue)
{
    //  Might need to check that I'm properly handling the situation in which the
    //  selected queue changes for a given machine registration.  Don't necessarily
    //  want to discard edits, but do want to verify that that current values (in
    //  the param edit) are valid.  Same with mem limit, scratch space, etc.

    int minProcs = 1;
    int maxProcs = machRgstn->proccount();

    int numProcs = p_slctPrefs->getProcessors();
    int dfltProcs = 1;

    if (slctQueue != NULL)
    {
        minProcs = max(minProcs, (int)slctQueue->minProcessors());
        maxProcs = min(maxProcs, (int)slctQueue->maxProcessors());
        dfltProcs = slctQueue->defProcessors();
    }

    if (numProcs <= 0)
    {
        if (dfltProcs <= 0)
            dfltProcs = max(minProcs, (int)(floor((double)(maxProcs / 2))));

        numProcs = dfltProcs;
    }

    numProcs = max(numProcs, minProcs);
    numProcs = min(numProcs, maxProcs);

    p_batchProcsParamEdit->setRange(minProcs, maxProcs);
    p_batchProcsParamEdit->setValue(numProcs);
    p_batchProcsParamEdit->Update();

    int totProcs = machRgstn->proccount();
    int totNodes = machRgstn->nodes();
    p_maxProcsPerNode = calcProcsPerNode(totProcs, totNodes);
    int maxNodes = maxProcs / p_maxProcsPerNode;

    if ((maxProcs % p_maxProcsPerNode) > 0)
        maxNodes++;

    p_batchProcsMaxStaticText->SetLabel(StringConverter::toString(p_maxProcsPerNode));

    this->refreshNodes(numProcs, maxNodes);

    bool hasMultiNodes = (totNodes > 1);
    p_batchNodesPanel->Show(hasMultiNodes);
    p_batchProcsMaxPanel->Show(hasMultiNodes);
}


/**
 *  Update the controls pertaining to the memory limit based on the selected
 *  queue.  This method first establishes that the selected machine supports
 *  a memory limit, and shows/hides the controls accordingly.  If supported
 *  the current value displayed, subject to the limits imposed by the queue.
 */
void LaunchPanel::refreshMemoryLimit(const Queue *slctQueue)
{
    bool supported = p_slctPrefs->isOptionSupported("MM");

    if (supported)
    {
        //  All of these are MB (Queue::memLimit()/defMemory(),
        //  MachinePreferences' stored memoryLimit) -- the field is shown
        //  in GB (Andy, 2026-09-07), converted here at the widget only.
        unsigned long value = p_slctPrefs->getMemoryLimit();
        unsigned long vmax = value;
        unsigned long dflt = 0;

        if (slctQueue != NULL)
        {
            vmax = slctQueue->memLimit();
            dflt = slctQueue->defMemory();
        }

        //  0 (a machine without queues) and Queue's INT_MAX (a queue
        //  without memLimit) mean no limit: no upper bound shown, the saved
        //  value stands, and there is nothing to take a tenth of: without a
        //  default the job asks for no amount (0).
        const bool limited = vmax > 0 && vmax < (unsigned long)INT_MAX;
        //  The field's own top was once filled in and saved for such a queue.
        if (!limited && value >= MemoryUnits::gbToMB(MAX_MEMORY_GB))
            value = 0;
        if (value == 0)
            value = dflt != 0 ? dflt : limited ? vmax / 10 : 0;

        if (limited && value > vmax)
            value = vmax / 2;

        const unsigned int topGB = limited ? MemoryUnits::maxGB(vmax)
                                           : (unsigned int)MAX_MEMORY_GB;
        p_maxMemoryParamEdit->setRange(0, topGB);
        p_maxMemoryParamEdit->setRangeVisible(limited);
        p_maxMemoryParamEdit->setValue(std::min(MemoryUnits::mbToGB(value), topGB));
        p_maxMemoryParamEdit->setUnitsLabel("GB");
        // The generated layout hides the units label; show it once it has text.
        p_maxMemoryParamEdit->setUnitsVisible(true);
        p_maxMemoryParamEdit->Layout();
        p_maxMemoryParamEdit->Fit();
    }

    p_maxMemoryPanel->Show(supported);
}

/**
 *  Update the controls pertaining to the scratch space based on the selected
 *  queue.  This method first establishes that the selected machine supports
 *  scratch space, and shows/hides the controls accordingly.  If supported
 *  the current value displayed, subject to the limits imposed by the queue.
 */
void LaunchPanel::refreshScratchSpace(const Queue *slctQueue)
{
    bool supported = p_slctPrefs->isOptionSupported("SS");

    if (supported)
    {
        unsigned long value = p_slctPrefs->getScratchSpace();
        unsigned long vmax = value;
        unsigned long dflt = 0;
        string units = "MBytes";

        if (slctQueue != NULL)
        {
            vmax = slctQueue->scratchLimit();
            dflt = slctQueue->defScratch();
        }

        //  No limit as for the memory limit.
        const bool limited = vmax > 0 && vmax < (unsigned long)INT_MAX;
        if (!limited && value >= (unsigned long)MAX_SCRATCH_MB)
            value = 0;
        if (value == 0)
            value = dflt > 0 ? dflt : limited ? vmax / 10 : 0;

        if (limited && value > vmax)
            value = vmax / 2;

        p_minScratchParamEdit->setRange(0, limited ? (int)vmax : MAX_SCRATCH_MB);
        p_minScratchParamEdit->setRangeVisible(limited);
        p_minScratchParamEdit->setValue(value);
        p_minScratchParamEdit->setUnitsLabel(units);
        p_minScratchParamEdit->setUnitsVisible(true);
        p_minScratchParamEdit->Layout();
        p_minScratchParamEdit->Fit();
    }

    p_minScratchPanel->Show(supported);
}


/**
 *  Update the controls pertaining to the wall time limit based on the selected
 *  queue.  This method first establishes that the selected machine supports
 *  a time limit, and shows/hides the controls accordingly.  If supported
 *  the current value displayed, subject to the limits imposed by the queue.
 */
void LaunchPanel::refreshWallTime(const Queue *slctQueue)
{
    bool supported = (p_slctPrefs->isOptionSupported("TL"));

    if (supported)
    {
        long dfltValue = DFLT_WALL_TIME;
        long maxValue = INT_MAX;
        bool maxExists = false;
        long value = p_slctPrefs->getMaxWallTime();

        if (slctQueue != NULL)
        {
            int queueMax, queueDflt;

            queueMax = slctQueue->runLimit();  // May be MAXINT if not specified
            queueDflt = slctQueue->defRun();

            if (queueMax > 0)
            {
                maxValue = queueMax;
                maxExists = true;
            }

            if (queueDflt > 0)
                dfltValue = queueDflt;
        }

        if (value <= 0)
            value = dfltValue;
        else if (value > maxValue)
            value = maxValue;

        p_maxWallTimePanel->Show(maxExists);

        if (maxExists)
            p_maxWallTimeStaticText->SetLabel(WxTimeSpanEdit::formatTime(maxValue));

        p_wallTimeEdit->setMaxValue(maxValue);
        p_wallTimeEdit->setRangeEnforced(maxExists);
        p_wallTimeEdit->setValue(value);
    }

    p_wallTimePanel->Show(supported);
}


/**
 *  Update the controls pertaining to the number of physical nodes of the
 *  selected machine, based on the number of processors, the maximum
 *  number of nodes, and the maximum processors per node.  The controls
 *  are hidden if there is only one node.
 */
void LaunchPanel::refreshNodes(int numProcs, int maxNodes)
{
    int minNodes = numProcs / p_maxProcsPerNode;

    if ((numProcs % p_maxProcsPerNode) > 0)
        minNodes++;

    int numNodes = p_slctPrefs->getNodes();

    numNodes = max(numNodes, minNodes);
    numNodes = min(numNodes, maxNodes);

    p_batchNodesParamEdit->setRange(1, maxNodes);
    p_batchNodesParamEdit->setValue(numNodes);
}


/**
 *  Update the controls pertaining to the number of processors of the
 *  indicated machine.
 */
void LaunchPanel::refreshProcessors(RefMachine *machRgstn)
{
    int numProcs = p_slctPrefs->getProcessors();
    int minProcs = 1;
    int maxProcs = machRgstn->proccount();

    // This computer: up to its hardware threads, defaulting to the physical
    // cores, since hyperthreads rarely help quantum chemistry (#436).
    p_localCores = (machRgstn->refname() == "localhost");
    if (p_localCores)
    {
        maxProcs = CpuCores::logical();
        if (numProcs <= 0)
            numProcs = CpuCores::physical();
    }
    else if (numProcs <= 0)
        numProcs = 1;
    // Stored, so a launch with the field untouched uses this default.
    p_slctPrefs->setProcessors(numProcs);

    p_wkstnProcsParamEdit->setRange(minProcs, maxProcs);
    p_wkstnProcsParamEdit->setValue(numProcs);
    p_wkstnProcsParamEdit->Update();

    if (p_localCores)
    {
        string label = "of " + StringConverter::toString((int)CpuCores::physical()) + " cores";
        if (CpuCores::logical() != CpuCores::physical())
            label += " (" + StringConverter::toString((int)CpuCores::logical()) + " threads)";
        p_wkstnProcsParamEdit->setUnitsLabel(label);
    }
    p_wkstnProcsParamEdit->setUnitsVisible(p_localCores);
    this->refreshCoresWarning();
}


/**
 *  A plain warning, never a block, when the local run asks for more
 *  processors than there are physical cores.
 */
void LaunchPanel::refreshCoresWarning()
{
    int phys = (int)CpuCores::physical();
    bool warn = p_localCores && p_wkstnProcsParamEdit->getValue() > phys;
    string text = warn
        ? "More than the " + StringConverter::toString(phys) +
          " physical cores: hyperthreads rarely speed up quantum chemistry."
        : "";
    if (!warn)
    {
        text = this->ranksWarning();
        warn = !text.empty();
    }
    p_coresWarnStaticText->SetLabel(text);
    p_coresWarnStaticText->Show(warn);
    p_coresWarnStaticText->GetContainingSizer()->Layout();
}


int LaunchPanel::calcProcsPerNode(int maxProcs, int maxNodes)
{
    int result = maxProcs / maxNodes;

    if ((maxProcs % maxNodes) > 0)
        result++;

    return result;
}


int LaunchPanel::computeNodesValue(int totalProcs, int totalNodes, int slctProcs)
{
    int slctNodes;
    int procsPerNode = totalProcs / totalNodes;

    if (totalProcs % totalNodes != 0)
        procsPerNode++;

    slctNodes = slctProcs / procsPerNode;

    if (slctProcs % procsPerNode != 0)
        slctNodes++;

    return ((slctNodes > 0) ? slctNodes : 1);
}


void LaunchPanel::refreshCalcDirectory()
{
    bool supported = p_slctPrefs->isOptionSupported("RD");

    if (supported)
        p_calcDrctyTextCtrl->SetValue(p_slctPrefs->getProfile(p_profile).rundir);
    // This computer, no run directory saved yet: one in the user's home.
    if (supported && runsHere() &&
        STLUtil::trim((string)p_calcDrctyTextCtrl->GetValue()).empty())
    {
        string dflt = string(Ecce::realUserHome()) + "/ecce-runs";
        p_calcDrctyTextCtrl->SetValue(dflt);
        // Launch reads the preferences, not the box: without this the job
        // got an empty run directory ("Unable to 'cd' to run directory").
        AllocationProfiles::Profile pr = p_slctPrefs->getProfile(p_profile);
        pr.rundir = dflt;
        p_slctPrefs->setProfile(pr);
    }

    p_calcDrctyPanel->Show(supported);
}


void LaunchPanel::refreshScratchDirectory()
{
    bool supported = p_slctPrefs->isOptionSupported("SD");

    if (supported)
        p_scratchDrctyTextCtrl->SetValue(p_slctPrefs->getProfile(p_profile).scratchdir);

    p_scratchDrctyPanel->Show(supported);
}


/**
 *  Fill the RemoteShells drop-down list, in accordance with the indicated machine.
 *  Try to select the shell in p_slctPrefs, return name of selected shell
 *  (can be empty)
 */
string LaunchPanel::refreshShells(RefMachine *machRgstn)
{
    int slctIdx = 0;
    string slctShell = "";

    p_remShellChoice->Clear();
    vector<string>* machShells = machRgstn->remshells();

    if ((machShells != NULL) && (machShells->size() > 0))
    {
        for (int i = 0; i < machShells->size(); i++)
            p_remShellChoice->Append((*machShells)[i]);

        slctShell = p_slctPrefs->getRemoteShell();

        if (slctShell.size() > 0)
            slctIdx = p_remShellChoice->FindString(slctShell);

        p_remShellChoice->SetSelection(slctIdx);
    }

    return slctShell;
}


/**
 *  Show, beside the machine's full name, whether a machine that names
 *  THIS host (localhost, 127.0.0.1, ::1, or its own hostname) will run the
 *  job locally or go over the remote shell -- which depends on the login
 *  name (#144). Same shell and username the launch will use, and asked of
 *  RCommand::isRemote() itself, so it cannot disagree with the launch.
 *  Nothing is added for an ordinary remote machine.
 */
void LaunchPanel::refreshLocality()
{
    if (p_slctPrefs == NULL)
        return;
    RefMachine *machRgstn = p_slctPrefs->getRegisteredMachine();
    if (machRgstn == NULL)
        return;

    string user = "";
    if (p_slctPrefs->isOptionSupported("UN"))
        user = (string)p_usernameTextCtrl->GetValue();
    string shell = (string)p_remShellChoice->GetStringSelection();

#ifdef _WIN32
    // On Windows a job for this computer runs here directly: no login, no
    // remote shell, and a run folder in the user's home unless one is set.
    bool local = !RCommand::isRemote(machRgstn->fullname(), shell, user);
    if (wxWindow *shellPanel = FindWindow(ID_PANEL_WXLAUNCHER_REMSHELL))
        shellPanel->Show(!local);
    p_shellOpenButton->Show(!local);
    if (local)
        p_password1Panel->Show(false);
#endif

    string note = RCommand::localityNote(machRgstn->fullname(), shell, user);
    string tip = machRgstn->fullname();
    if (!user.empty() && note.empty())
        tip += ", as " + user;
    if (!note.empty())
        tip += " (" + note + ")\n\nThis machine names the computer ECCE is "
               "running on. Jobs for it run locally when the Username is "
               "empty or your own, and over the remote shell to it as that "
               "user otherwise -- e.g. through a port forward to a cluster.";
    p_machinesChoice->SetToolTip(tip);
}


void LaunchPanel::refreshAuthentication(RefMachine *machRgstn, string shellName)
{
    string uname = "";
    bool supported = p_slctPrefs->isOptionSupported("UN");

    if (supported)
    {
        uname = p_slctPrefs->getUsername();
    }

    p_usernameTextCtrl->SetValue(uname);
    p_usernameLabel->Show(supported);
    p_usernameTextCtrl->Show(supported);

    this->refreshPasswords(shellName, machRgstn->fullname(), uname);
}


void LaunchPanel::refreshPasswords(const string& shellName,
                                  const string& machName, const string& user)
{
    bool supported = p_slctPrefs->isOptionSupported("PW");

    if (supported)
    {
        string pswd1 = "";

        string url = shellName + "://" + machName;
        BasicAuth *ba = AuthCache::getCache().getAuthentication(url, user,"",1);
        if (ba != NULL) {
          pswd1 = ba->m_pass;
          delete ba;
        }

        p_password1TextCtrl->SetValue(pswd1);

        p_password1Label->SetLabel("Password:");
    }

    p_password1Panel->Show(supported);
}


/**
 *  Returns true or false depending on whether this app has context.
 */
bool LaunchPanel::hasContext()
{
    return (p_taskJob != NULL);
}


/**
 *  Returns the context, in the form of an EcceURL, of the launcher frame.
 *  You must be sure that the frame has a context when this is called.
 */
EcceURL LaunchPanel::getContext()
{
    return p_taskJob->getURL();
}


/**
 *  Returns the run state of the launcher frame's current context.  You
 *  must be sure that the frame has a context when this is called.
 */
ResourceDescriptor::RUNSTATE LaunchPanel::getContextState()
{
    return p_taskJob->getState();
}


void LaunchPanel::setContext(string cntxt)
{
    // Bail if it is the same context as the current one and just
    // raise the window in the stacking order (done by caller)
    if (hasContext() && getContext().toString()==cntxt)
    {
        return;
    }

    EcceURL url;
    string slctnKey = "";

    if (p_slctPrefs != NULL)
    {
        if (p_prefsEdited)
            this->updatePreferences();

        slctnKey = p_slctPrefs->getItemKey();
        p_slctPrefs = NULL;
    }

    //  Initialize to trivial values
    p_taskJob = NULL;

    Launchdata ldat;
    p_ctxLaunched = false;
    p_profileMachine = "";

    if (cntxt.size() > 0)
    {
        url = EcceURL(cntxt);

        // First lets make sure is all is ok with the object we were handed.
        Resource *rsc = EDSIFactory::getResource(url);

        if (rsc != 0)
        {
            p_taskJob = dynamic_cast<TaskJob *>(rsc);

            if (p_taskJob != NULL)
            {
                ldat = p_taskJob->launchdata();
                slctnKey = ldat.machine;
                p_ctxLaunched = !ldat.rundir.empty();   // launched before
            }
        }
    }


    p_ctxLaunch = ldat;
    p_inCtrlUpdate = true;
    p_machinesChoice->Clear();
    this->populateMachinesList();       //  Loads all machines if p_taskJob is NULL

    //  At this point, if p_taskJob is NULL, then slctnKey is empty.
    //  If p_taskJob is not NULL, then slctnKey probably not empty, but may contain the
    //      name of a machine that is not in the list.

    if (p_numIncl > 0)      //  (i.e., if there are machines in the drop-down list)
    {
        //
        int slctnIdx = 0;
        bool found = false;

        if (slctnKey.size() > 0)
        {
            //  Will reach this point only if p_taskJob is not NULL, and ldat has a machine name in it.
            slctnIdx = p_machinesChoice->FindString(slctnKey);
            found = (slctnIdx >= 0);
        }

        if (found)
        {
            p_machinesChoice->SetSelection(slctnIdx);
            p_slctPrefs = (MachinePreferences *)(p_machinesChoice->GetClientData(slctnIdx));
            this->refreshControls();
            this->updateControls(ldat);
        }
        else
        {
            //  Not a machine ECCE never contacts, if there is another one.
            for (int i = 0; i < p_numCfgd; i++)
            {
                MachinePreferences *prefs =
                    (MachinePreferences *)(p_machinesChoice->GetClientData(i));
                if (!prefs->getRegisteredMachine()->noRemoteAccess())
                {
                    slctnIdx = i;
                    break;
                }
            }
            if (slctnIdx < 0) slctnIdx = 0;
            p_machinesChoice->SetSelection(slctnIdx);
            p_slctPrefs = (MachinePreferences *)(p_machinesChoice->GetClientData(slctnIdx));
            this->refreshControls();
        }

        p_machinesChoice->Show(true);
    }
    else
    {
        this->clearControls();
        string mesg = "None registered";

        if (p_taskJob != NULL)
            mesg += " for " + p_taskJob->application()->getCodeName() + " jobs";

        p_machinesChoice->Show(false);
        p_machineNameStaticText->SetLabel("(" + mesg + ".)");
        p_machineNameStaticText->Show();

        //  A warning only: the user may register a machine and reopen.
        if (p_taskJob != NULL)
            say(
                "No machine is registered for " +
                p_taskJob->application()->getCodeName() +
                ". Use Tools > Register Machines in the Organizer, or see "
                "Help > Running Codes on This Computer.", WxFeedback::WARNING);
    }

    this->Layout();
    this->refit();

    ResourceDescriptor::RUNSTATE rs = ResourceDescriptor::STATE_CREATED;

    if (p_taskJob != NULL)
    {
        rs = p_taskJob->getState();

        p_messagesFeedback->setContextLabel(
                            EDSIServerCentral().mapURLtoName(url));
        p_messagesFeedback->setContextURL(url);
        p_messagesFeedback->setRunState(rs);

        if (rs < ResourceDescriptor::STATE_READY)
        {
            string mesg = "Calculation must be in the Ready state "
                          "in order to launch job.";
            say(mesg, WxFeedback::INFO);
        }
    }
    else
    {
        p_messagesFeedback->setContextLabel("");
        p_messagesFeedback->setRunState(rs);
    }

//    this->setEditAllowed((p_slctPrefs != NULL) && (rs < ResourceDescriptor::STATE_SUBMITTED));
    this->setEditAllowed((p_slctPrefs != NULL) && (rs == ResourceDescriptor::STATE_READY));
    this->refreshLaunchControls();



    p_inCtrlUpdate = false;
}


/**
 *  Verifies that the machine specified in the LaunchData structure of the TaskJob has
 *  the selected code installed in it.  Updates the graphical interface accordingly.
 */
void LaunchPanel::validateCode()
{
    Launchdata ldat = p_taskJob->launchdata();
    string refname = ldat.machine;

    bool machineHasCode = validateMachineWithCode(refname, p_taskJob->application()->getCodeName());

    this->refreshLaunchControls();

    if (!machineHasCode)
        say(
            "The code required to run this calculation is "
            "not available on " + refname, WxFeedback::ERROR);
}


/**
 *  Graphical controls are updated to reflect the values in the specified LaunchData
 *  structure.
 *
 *  This method assumes that the value of p_slctPrefs is non-NULL.
 */
void LaunchPanel::updateControls(Launchdata ldat)
{
    bool prevState = p_inCtrlUpdate;
    p_inCtrlUpdate = true;

    if (p_slctPrefs->isOptionSupported("Q"))
    {
        if (!ldat.queue.empty())
        {
            p_queueChoice->SetStringSelection(ldat.queue);
            p_prefsEdited = true;
        }

        if (ldat.totalprocs  > 0)
        {
            p_batchProcsParamEdit->setValue(ldat.totalprocs);
            p_prefsEdited = true;
        }

        if (ldat.nodes > 0)
        {
            p_batchNodesParamEdit->setValue(ldat.nodes);
            p_prefsEdited = true;
        }

        if (ldat.threads > 0 && p_threadsSpin != NULL)
            p_threadsSpin->SetValue((int)ldat.threads);

        this->showGpus((int)ldat.gpus, ldat.gpuType);

        if (p_slctPrefs->isOptionSupported("MM") && (ldat.maxmemory > 0))
        {
            //  ldat.maxmemory is MB (TaskJob.H); field is GB.
            p_maxMemoryParamEdit->setValue(MemoryUnits::mbToGB(ldat.maxmemory));
            p_prefsEdited = true;
        }

        if (p_slctPrefs->isOptionSupported("SS") && (ldat.minscratch > 0))
        {
            p_minScratchParamEdit->setValue(ldat.minscratch);
            p_prefsEdited = true;
        }

        if (p_slctPrefs->isOptionSupported("TL") && !ldat.maxwall.empty())
        {
            int days, hrs, mins;
            sscanf(ldat.maxwall.c_str(), "%d %d:%d:00", &days, &hrs, &mins);
            long value = WxTimeSpanEdit::calcTimeMinutes(days, hrs, mins);
            p_wallTimeEdit->setValue(value);
            p_prefsEdited = true;
        }
    }
    else
    {
        if (ldat.totalprocs > 0)
        {
            p_wkstnProcsParamEdit->setValue(ldat.totalprocs);
            p_prefsEdited = true;
        }

        if (!ldat.priority.empty())
        {
            this->updatePriority(atoi(ldat.priority.c_str()));
            p_prefsEdited = true;
        }
    }

    if (!ldat.remoteShell.empty())
    {
        p_remShellChoice->SetStringSelection(ldat.remoteShell);
        p_prefsEdited = true;
    }

    if (p_slctPrefs->isOptionSupported("UN") && !ldat.user.empty())
    {
        if (ldat.user != p_slctPrefs->getUsername())
        {
            p_usernameTextCtrl->SetValue(ldat.user);
            p_password1TextCtrl->SetValue("");
        }

        p_prefsEdited = true;
    }

    if (p_slctPrefs->isOptionSupported("AA") && !ldat.account.empty())
    {
        p_allocAcctTextCtrl->SetValue(ldat.account);
        p_prefsEdited = true;
    }

    if (p_slctPrefs->isOptionSupported("RD") && !ldat.rundir.empty())
    {
        p_calcDrctyTextCtrl->SetValue(ldat.rundir);
        p_prefsEdited = true;
    }

    if (p_slctPrefs->isOptionSupported("SD") && !ldat.scratchdir.empty())
    {
        p_scratchDrctyTextCtrl->SetValue(ldat.scratchdir);
        p_prefsEdited = true;
    }

    this->Layout();
    this->refit();

    p_inCtrlUpdate = prevState;
}


/**
 *  Returns the currently selected Queue object.
 */
const Queue * LaunchPanel::getQueueSelection()
{
    const Queue * slctQueue = NULL;

    int slctnIdx = p_queueChoice->GetSelection();

    if (slctnIdx >= 0)
        slctQueue = (const Queue *)(p_queueChoice->GetClientData(slctnIdx));

    return slctQueue;
}


/**
 *  Enables/disables UI controls, typically as a result to a change in the
 *  run state of the current TaskJob.
 */
void LaunchPanel::updateContext(const ResourceDescriptor::RUNSTATE& state)
{
//    this->setEditAllowed(state < ResourceDescriptor::STATE_SUBMITTED);
    this->setEditAllowed(state == ResourceDescriptor::STATE_READY);
    p_messagesFeedback->setRunState(state);

    // Andy (2026-09-27): "the reason should be discoverable. The
    // Launcher should tell me" -- his case was a job that failed within
    // seconds, with the Launcher window for it still open. eccejobstore
    // (JobStore.C's recordStatusReason()) writes the most specific
    // reason it has into this same namespaced metadata key whenever a
    // calc goes unsuccessful/failed, so show it here the same way any
    // other launch feedback is shown, rather than making the user go
    // find Organizer's View Run Log.
    //  updateContext() runs on every state notification, and a job that
    //  ends badly sends more than one -- with, after a job-store restart,
    //  more than one wording -- so the reason was printed twice.  Show one
    //  reason per failure: remembered by calc, and forgotten as soon as
    //  the calc is anything but failed (e.g. relaunched and running).
    static string lastShown;
    if (state == ResourceDescriptor::STATE_UNSUCCESSFUL ||
        state == ResourceDescriptor::STATE_FAILED ||
        state == ResourceDescriptor::STATE_SYSTEM_FAILURE ||
        state == ResourceDescriptor::STATE_WAITING)
    {
        string reason = p_taskJob->getProp(VDoc::getEcceNamespace() +
                                            ":runStatusReason");
        const string key = p_taskJob->getURL().toString();
        if (!reason.empty() && key != lastShown) {
            lastShown = key;
            say(reason, WxFeedback::ERROR, false, true);
        }
    } else {
        lastShown.clear();
    }

    //  What the maker of the calculation wants said before it is launched,
    //  such as what the time limit has to cover.
    if (state == ResourceDescriptor::STATE_READY) {
        const string note = p_taskJob->getProp(VDoc::getEcceNamespace() + ":launch.note");
        if (!note.empty() && p_noteShownFor != p_taskJob->getURL().toString()) {
            p_noteShownFor = p_taskJob->getURL().toString();
            say(note, WxFeedback::INFO, false, true);
        }
    }

    this->refreshLaunchControls();
}


void LaunchPanel::updateStatePreferences()
{
    p_messagesFeedback->readPreferences();
}


void LaunchPanel::machRegChanged()
{
    RefMachine::markUpdateUserPrefs();
    this->reloadMachinePreferences();
}


//  A machine or queue file changed by hand or by another program shows here
//  without a restart.
void LaunchPanel::reloadIfFilesChanged()
{
    if (p_launching || p_inCtrlUpdate || p_slctPrefs == NULL || !IsShownOnScreen()) return;
    const string now = QueueManager::filesStamp();
    if (now == p_filesStamp) return;
    const bool first = p_filesStamp.empty();
    p_filesStamp = now;
    if (first) return;
    RefMachine::markUpdateUserPrefs();
    this->reloadMachinePreferences();
    p_filesStamp = QueueManager::filesStamp();
}


void LaunchPanel::reloadMachinePreferences()
{
    if (p_prefsEdited)
    {
        //  Save the changes to the current configuration; don't validate at
        //  this time.  Validate only when launching or when opening remote
        //  shell.
        this->updatePreferences();
    }

    //  p_queueChoice's client data are raw Queue* owned by QueueManager's
    //  cache, keyed by machine refname and loaded once from the Queues
    //  file.  Machine Registration writes to that file directly, so a
    //  running launcher never saw a newly added/changed queue and could
    //  hold dangling client data once the cache below is torn down (#131).
    //  Clear the choice first, then drop the cache so the next
    //  refreshQueues() call re-reads it from disk.
    p_queueChoice->Clear();
    QueueManager::finalize();

    string slctnKey = p_slctPrefs->getItemKey();
    p_slctPrefs = NULL;

    //  Must clear out the machines list
    p_machinesChoice->Clear();

    MachinePreferences::refresh(true);
    this->populateMachinesList();

    int slctnIdx = p_machinesChoice->FindString(slctnKey);

    if (p_numIncl > 0)
    {
        if (slctnIdx < 0)
            slctnIdx = 0;

        p_slctPrefs = (MachinePreferences *)(p_machinesChoice->GetClientData(slctnIdx));
    }

    p_machinesChoice->SetSelection(slctnIdx);

    //  SetSelection() above does not fire wxEVT_CHOICE, so nothing would
    //  otherwise repopulate p_queueChoice (cleared above) -- refreshControls()
    //  is what machinesChoiceSelectedCB() itself calls, and it re-reads the
    //  queue list from the now-reinitialized QueueManager cache.
    if (p_slctPrefs != NULL)
        this->refreshControls();
}



namespace {
//  Counts the times a window is found disabled during a launch, for the
//  "greyed" test hook: every yield sends idle events, so it sees each one.
struct GreyWatch : public wxEventFilter
{
    wxWindow *top;
    int& count;
    bool was;
    GreyWatch(wxWindow *t, int& c) : top(t), count(c), was(true)
        { count = 0; if (top) wxTheApp->AddFilter(this); }
    ~GreyWatch() override { if (top) wxTheApp->RemoveFilter(this); }
    int FilterEvent(wxEvent&) override
    {
        bool on = top->IsEnabled();
        if (was && !on) count++;
        was = on;
        return Event_Skip;
    }
};
}


/**
 *
 *  Set the calculation reference for which machine to launch the
 *  calculation on, validate launch parameters on the compute machine
 *  and launch the job.
 *
 *  Rather than have RefQueueMgr rely on Calculations via the Launch
 *  class, parameters for generating the submit script are created here
 *  and passed into Launch.
 */
void LaunchPanel::launchCalc(const bool& fullLaunchFlag)
{
    //  Events run during a step, so a second Launch (a hook, the editor's
    //  button) would start a second set of steps on the same calculation.
    if (p_launching)
    {
        say("A launch of this calculation is already running.",
            WxFeedback::WARNING);
        return;
    }
    Running running(p_launching);

    string mesg;

    wxBusyCursor cursor;
    
    this->saveJob();

    EcceMap kvargs;
    buildArgs(kvargs);

    // Remote-submit credentials are read only on AuthCache's owning GUI
    // thread, and only for the data-server root that contains this task.
    Launch::authDataForUrl = [](const string& url) {
        if (wxThread::IsMain()) {
            RCommand::applyDeferredPassCache();
            return AuthCache::getCache().pipeDataFor(vector<string>(1, url));
        }
        std::promise<string> data;
        wxTheApp->CallAfter([url, &data]() {
            RCommand::applyDeferredPassCache();
            data.set_value(AuthCache::getCache().pipeDataFor(
                                      vector<string>(1, url)));
        });
        return data.get_future().get();
    };
    //  What the job store's monitor is given, for the same reason.
    Launch::authPipeData = []() {
        if (wxThread::IsMain()) {
            RCommand::applyDeferredPassCache();
            return AuthCache::getCache().pipeData();
        }
        std::promise<string> data;
        wxTheApp->CallAfter([&data]() {
            RCommand::applyDeferredPassCache();
            data.set_value(AuthCache::getCache().pipeData());
        });
        return data.get_future().get();
    };

    // userSubmit configuration setting forces a staged launch
    RefMachine *rgstn = p_slctPrefs->getRegisteredMachine();
    // noRemoteAccess (issue #94) goes further: ECCE must not reach the
    // machine at all, so there is nothing to submit and nothing to stage
    // remotely. Launch stops after generating the deck locally.
    bool localOnly = (rgstn != (RefMachine*)0 && rgstn->noRemoteAccess());
    bool doLaunch =  fullLaunchFlag && !rgstn->userSubmit() && !localOnly;

    p_launchData = new Launch(p_taskJob, kvargs, doLaunch);
    p_launchLogins = loginKeys(rgstn, p_slctPrefs->getRemoteShell(),
                               p_slctPrefs->getUsername());
    if (!p_launchData->settingsNote().empty())
        say(p_launchData->settingsNote(), WxFeedback::INFO);
    bool valid = true;
    p_launchError = "";

    //  The wall time field is hidden without TL, so say why none is sent.
    if (!p_slctPrefs->isOptionSupported("TL") && p_taskJob &&
        !LaunchBatch::noWallTime(p_taskJob->launchdata().maxwall))
        say("This machine entry does not pass a time limit, "
            "so the wall time is not sent. The queue's own limit applies.", WxFeedback::WARNING);

    //  A timed-out earlier submit may have queued the job: warn, never block.
    if (p_taskJob)
    {
        string maybe = p_taskJob->getProp(VDoc::getEcceNamespace() + ":submituncertain");
        if (!maybe.empty())
            say("May already be in the queue: " + maybe,
                                           WxFeedback::WARNING);
    }

    StepGuard guard(p_host, this);
    GreyWatch watch(wxGetTopLevelParent(this), p_launchGreyed);

    while (valid && !p_launchData->done())
    {
        string dscpn = p_launchData->description();
        say(dscpn, WxFeedback::INFO);

        //  The log lines go out without a flush: a flush is wxSafeYield, which
        //  greys every window for each line (#1266); the step paints them.
        if (!(valid = runStep([this]() { return p_launchData->nextOperation(); },
                              p_launchLogins)))
        {
            p_launchError = p_launchData->message();
            LaunchBatch::recordFailure(p_taskJob, p_launchError);
            say(p_launchData->message(), WxFeedback::ERROR);
        }

        else if (p_launchData->message() != "")
            say(p_launchData->message(), WxFeedback::WARNING);

        else if (p_launchData->info() != "")
            say(p_launchData->info(), WxFeedback::INFO);

        if (valid && p_launchData->launchWarning() != "")
        {
            string warning = p_launchData->launchWarning();
            p_launchData->clearLaunchWarning();
            if (!confirmLaunchWarning(warning))
            {
                launchCancelled();
                p_launchData->removeStaging();
                delete p_launchData;
                p_launchData = NULL;
                return;
            }
        }

        this->UpdateWindowUI();
    }

    if (!p_launchData->done())
    {
        say("Launch aborted...", WxFeedback::WARNING);
        p_launchData->removeStaging();
        // Nothing reads it after a failed launch; the panel is ready again.
        delete p_launchData;
        p_launchData = NULL;
        this->refreshLaunchControls();
    }
    else
    {
        string mesg = "";

        if (doLaunch)
        {
            ResourceDescriptor::RUNSTATE currentState = p_taskJob->getState();
            calcStateNotify(currentState);

            if (currentState <= ResourceDescriptor::STATE_COMPLETED)
            {
                mesg = "Successfully submitted job.";
                LaunchBatch::clearFailure(p_taskJob);
                say(mesg, WxFeedback::INFO);
            }
            else
            {
                mesg = "Job submission failed.";
                LaunchBatch::recordFailure(p_taskJob, mesg);
                say(mesg, WxFeedback::ERROR);
            }

            delete p_launchData;
            p_launchData = NULL;
        }
        else
        {
            p_jobStaged = p_launchData->done();

            if (p_jobStaged && localOnly)
            {
                // Deliberately no startShell(): there is no shell to open,
                // which is the whole reason this machine is flagged. The
                // directory IS the deliverable, so name it rather than
                // reporting a vague success.
                mesg = "Input files generated in " +
                       p_launchData->stagingDirectory() +
                       "\nECCE will not submit this job. Copy that directory "
                       "to the machine, submit it yourself, then import the "
                       "output file when it finishes.";
                say(mesg, WxFeedback::INFO);
            }
            else if (p_jobStaged)
            {
                mesg = "Successfully staged calculation for launch.";
                say(mesg, WxFeedback::INFO);

                this->startShell();
            }
            else
            {
                mesg = "Staging calculation failed.";
                say(mesg, WxFeedback::ERROR);
            }

            this->refreshLaunchControls();
        }
    }
}


/**
 * One step on a worker thread while this thread keeps handling events: steps
 * wait on ssh, the data server and the queue's submit command, and a window
 * that stops answering is offered for killing by the desktop.  The caller
 * holds a StepGuard, so nothing else touches the calculation meanwhile.
 * AuthCache has no lock: the step's logins get the stored passwords now, and
 * what they learn is stored here afterwards.
 */
bool LaunchPanel::runStep(const std::function<bool()>& step,
                          const vector<vector<string> >& logins)
{
    RCommand::applyDeferredPassCache();
    RCommand::PassCacheDeferral known;
    for (const vector<string>& k : logins)
        RCommand::prefetchPassCache(known, k[0], k[1], k[2]);

    std::atomic<bool> finished(false);
    bool ok = false;
    std::thread worker([&step, &known, &ok, &finished]() {
        RCommand::deferPassCache(&known);
        try { ok = step(); }
        catch (...) { ok = false; }
        RCommand::deferPassCache(0);
        finished = true;
    });
    p_stepPumps = 0;
    //  At least one pass, so the step's log line is drawn even when it is quick.
    do
    {
        wxTheApp->Yield(true);
        p_stepPumps++;
        wxMilliSleep(20);
    } while (!finished);
    worker.join();
    RCommand::applyDeferredPassCache();
    return ok;
}


bool LaunchPanel::getAuthorization(AuthEvent& event)
{
    if (wxThread::IsMain())
        return WxDavAuth::getAuthorization(event);
    //  Asked from runStep's worker: runStep's loop runs this.
    std::promise<bool> answer;
    this->CallAfter([this, &event, &answer]() {
        answer.set_value(WxDavAuth::getAuthorization(event));
    });
    return answer.get_future().get();
}


void LaunchPanel::buildArgs(EcceMap& kvargs)
{
    //  At this point, the launchdata structure is (or should be) synchronized with whatever appears
    //  in the UI.  However, it may not necessarily be true that the parameters have been saved to the
    //  corresponding MachinePreferences object.
    Launchdata ldat = p_taskJob->launchdata();

    this->showLaunchData(ldat);

    TypedFile infile;
    p_taskJob->getDataFile(JCode::PRIMARY_INPUT, infile);
    kvargs["##input##"] = infile.name();

    TypedFile parsefile;
    p_taskJob->getDataFile(JCode::PARSE_OUTPUT, parsefile);
    kvargs["##parse##"] = parsefile.name();

    TypedFile outfile;
    p_taskJob->getDataFile(JCode::PRIMARY_OUTPUT, outfile);
    kvargs["##output##"] = outfile.name();

    TypedFile propfile;
    p_taskJob->getDataFile(JCode::PROPERTY_OUTPUT, propfile);
    kvargs["##property##"] = propfile.name();

    TypedFile auxfile;
    p_taskJob->getDataFile(JCode::AUXILIARY_OUTPUT, auxfile);
    kvargs["##auxiliary##"] = auxfile.name();

    // Add MD args, if necessary
    MdTask *mdTask = dynamic_cast<MdTask*>(p_taskJob);

    if (mdTask != 0)
    {
        try
        {
            // Fragment
            kvargs["##output_frag##"] = mdTask->getOutputFragmentName();

            // Restart
            kvargs["##restart##"] = mdTask->getRestartName();

            // MD Output
            kvargs["##md_output##"] = mdTask->getMdOutputName();

            // Topology
            kvargs["##topology##"] = mdTask->getTopologyName();
        }
        catch (...)
        {
            string mesg = "Failed to set MD job output file parameters";
            say(mesg, WxFeedback::ERROR);
        }
    }

    // The title of the calc can affect the files so we need to make sure its
    // accurate.  This is a bit of a hack but it does avoid actual problems
    // while leaving potential inconsistencies in place.
    string tmp = p_taskJob->getName();
    char buf[32];

    kvargs["##title##"] = tmp;

    if (p_slctPrefs->isOptionSupported("Q"))
    {
        kvargs["##queue##"] = ldat.queue;
        LaunchBatch::queueArgs(ldat, kvargs);

        if (p_slctPrefs->isOptionSupported("AA"))
            kvargs["##account_no##"] = p_slctPrefs->getProfile(p_profile).account;

        if (p_slctPrefs->isOptionSupported("MM"))
            kvargs["##maxmemory##"] =
                    StringConverter::toString((size_t)ldat.maxmemory);

        if (p_slctPrefs->isOptionSupported("SS"))
            kvargs["##minscratch##"] =
                    StringConverter::toString((size_t)ldat.minscratch);

        if (p_slctPrefs->isOptionSupported("TL"))
        {
            int days, hours, mins;
            sscanf(ldat.maxwall.c_str(), "%d %d:%d:00", &days, &hours, &mins);
            hours += days*24;
            sprintf(buf, "%d:%d:00", hours, mins);
            kvargs["##wall_clock_time##"] = buf;
            int seconds = days*86400 + hours*3600 + mins*60;
            sprintf(buf, "%d", seconds);
            kvargs["##wall_clock_seconds##"] = buf;
            sprintf(buf, "%d:%d", hours, mins);
            kvargs["##wall_clock_hrmin##"] = buf;
        }
    }

    if (p_slctPrefs->isOptionSupported("PW"))
    {
        string ptext1
            = STLUtil::trim((string)(p_password1TextCtrl->GetValue()));

        kvargs["##password1##"] = ptext1;
    }

    sprintf(buf, "%lu", ldat.totalprocs);
    kvargs["##numProcs##"] = buf;

    sprintf(buf, "%lu", ldat.nodes);
    kvargs["##numNodes##"] = buf;

    sprintf(buf, "%lu", ldat.threads > 0 ? ldat.threads : 1UL);
    kvargs["##threads##"] = buf;

    if (p_slctPrefs->isOptionSupported("SD"))
        kvargs["##scratch##"] = ldat.scratchdir;

    Jobdata jobdata = p_taskJob->jobdata();
    kvargs["##runDir##"] = jobdata.jobpath;

    string nicestr = "";
    if (ldat.priority!="" && ldat.priority!="0")
    {
        nicestr = "nice";
        if (ldat.priority != "10")
            nicestr += " -" + ldat.priority;
    }
    kvargs["##priority##"] = nicestr;

    //  DebugLeaveMethod();
}


void LaunchPanel::startShell()
{
    RefMachine *rgstn = p_slctPrefs->getRegisteredMachine();

    string fullName = rgstn->fullname();
    string shell = p_slctPrefs->getRemoteShell();
    string user = p_slctPrefs->getUsername();
    string password = STLUtil::trim((string)(p_password1TextCtrl->GetValue()));

    //  The calculation's own run directory, not the machine's current one: a
    //  later profile or edit must not point the shell elsewhere.
    string pathBase = p_taskJob->launchdata().rundir;
    if (pathBase.empty())
        pathBase = p_slctPrefs->getProfile(p_profile).rundir;
    Jobdata job = p_taskJob->jobdata();
    string pathTail = job.jobpath;

    if (!pathTail.empty())
    {
        EcceShell eshell;
        string mesg = eshell.dirshell(p_taskJob->getName(), fullName, shell,
                                user, password.c_str(), pathBase, pathTail);

        if (mesg != "")
            say(mesg, WxFeedback::WARNING);
    }
    else
        say(
                            "No launch data for calculation available.");
}


void LaunchPanel::machRegisterMenuitemClickCB(wxCommandEvent& event)
{
    //  Under the test hook there is no gateway: record what would be asked.
    if (getenv("ECCE_LAUNCHER_SCRIPT") != NULL)
    {
        p_lastRegisterRequest = "appname=" + string(MACHREGISTER) +
            " initmachine=" +
            ((p_slctPrefs != NULL) ? p_slctPrefs->getItemKey() : string());
        fprintf(stderr, "[LAUNCHER] request: %s\n", p_lastRegisterRequest.c_str());
        return;
    }

    Target trgt(GATEWAY, "");

    JMSMessage* mesg = newMessage();
    mesg->setTarget(trgt);
    mesg->addProperty("action", "start");
    publish("ecce_activity", *mesg);
    delete mesg;

    mesg = newMessage();
    mesg->setTarget(trgt);
    mesg->addProperty("appname", MACHREGISTER);

    if (p_slctPrefs != NULL)
        mesg->addProperty("initmachine", p_slctPrefs->getItemKey());

    mesg->addIntProperty("forcenew", 0);
    publish("ecce_get_app", *mesg);

    delete mesg;
}


void LaunchPanel::stageLaunchMenuItemClickCB(wxCommandEvent& event)
{
    this->stageLaunch();
}


void LaunchPanel::finishLaunchMenuItemClickCB(wxCommandEvent& event)
{
    //  DebugEnterMethod("finishLaunchMenuItemClickCB(wxCommandEvent&)");
    //  Really just adapted from the tu-version.  Not much more.
    this->finishStagedLaunch();
    this->refreshLaunchControls();

    //  DebugLeaveMethod();
}


void LaunchPanel::stageLaunch()
{
    if (p_jobStaged)
        this->cancelStagedLaunch();

    this->refreshLaunchControls();

    sayClear();

    this->saveJob();
    this->ensureEditsApplied(true);

    // false parameter to launchCalc causes the job not to be submitted and
    // a shell in the run directory to be opened
    this->launchCalc(false);
}


void LaunchPanel::cancelStagedLaunch()
{
    if (p_launchData != NULL)
    {
        delete p_launchData;
        p_launchData = NULL;
    }

    p_jobStaged = false;
}



void LaunchPanel::finishStagedLaunch()
{
    if (p_launching || p_launchData == NULL)
        return;

    //  These wait for the machine and for the queue, as the launch does.
    const std::pair<const char*, bool (Launch::*)()> steps[] = {
        {"Validating local directory...", &Launch::validateLocalDir},
        {"Verifying remote login...", &Launch::validateRemoteLogin},
        {"Generating job monitoring configuration files...",
         &Launch::generateJobMonitoringFiles},
        {"Running submit script...", &Launch::doLaunch}};
    bool ok = true;
    p_launchError = "";
    Running running(p_launching);
    //  To the end of this method: a state message handled earlier could
    //  leave the calculation and delete p_launchData.
    StepGuard guard(p_host, this);
    for (const auto& s : steps)
    {
        say(s.first, WxFeedback::INFO);
        auto operation = s.second;
        ok = runStep([this, operation]() { return (p_launchData->*operation)(); },
                     p_launchLogins);
        if (!ok) break;
    }

    if (ok)
    {
        ResourceDescriptor::RUNSTATE currentState = p_taskJob->getState();
        calcStateNotify(currentState);

        if (currentState <= ResourceDescriptor::STATE_COMPLETED)
        {
            say(p_launchData->info(), WxFeedback::INFO);
            say("Successfully submitted job.",
                                           WxFeedback::INFO);
        }
        else
        {
            say("Job submission failed.",
                                           WxFeedback::ERROR);
        }
    }
    else
    {
        p_launchError = p_launchData->message();
        LaunchBatch::recordFailure(p_taskJob, p_launchError);
        say(p_launchError, WxFeedback::ERROR);
        say("Job submission failed.",
                                       WxFeedback::ERROR);
        p_launchData->removeStaging();
    }

    p_jobStaged = false;
    delete p_launchData;

    p_launchData = NULL;
}


void LaunchPanel::quitMenuItemClickCB(wxCommandEvent& event)
{
    p_host->closeRequest();
}


void LaunchPanel::helpLauncherMenuitemClickCB(wxCommandEvent& event)
{
    WxHelpViewer::showKey("Launcher");
}


void LaunchPanel::helpSupportMenuitemClickCB(wxCommandEvent& event)
{
    BrowserHelp help;
    help.showFeedbackPage();
}


/**
 *  Based upon a machine name, validate whether the code required for
 *  the current job is available on that machine.  If not, return
 *  false.
 */
bool LaunchPanel::validateMachineWithCode(const string& machineName,
                                         const string& code)
{
    bool result = false;
    RefMachine* rfrnc = RefMachine::refLookup(machineName);

    if (rfrnc != (RefMachine*)0)
    {
        if (rfrnc->offersCode(code))
            result = true;
    }
    else
    {
         say(machineName +
                             " is not listed as a registered machine in ECCE.",
                             WxFeedback::WARNING);
    }

    return result;
}


void LaunchPanel::saveJob()
{
    //  These should come from the Preferences object itself.  By the time
    //  this gets called, it should already be updated.  Need to double check
    //  that somewhere in the process of the machine preferences getting saved
    //  that the reference to p_slctPrefs does not become invalid.

    string calcName;
    Launchdata ldat = p_taskJob->launchdata();

    ldat.machine = p_slctPrefs->getRegisteredMachine()->refname();

    ldat.queue = "";
    ldat.nodes = 1;
    ldat.maxwall = "0 0:0";
    ldat.maxmemory = 0;
    ldat.minscratch = 0;
    ldat.user = "";
    ldat.totalprocs = 1;
    ldat.remoteShell = "";
    ldat.rundir = "";
    ldat.scratchdir = "";

    if (p_slctPrefs->isOptionSupported("Q"))
    {
        ldat.queue = p_slctPrefs->getProfile(p_profile).queue;
        if (ldat.queue.empty())
            ldat.queue = p_slctPrefs->getQueueName();
        ldat.nodes = p_slctPrefs->getNodes() > 0 ? p_slctPrefs->getNodes() : 1;
        ldat.priority = "";

        if (p_slctPrefs->isOptionSupported("TL"))
            ldat.maxwall = WxTimeSpanEdit::toString(p_slctPrefs->getMaxWallTime());

        if (p_slctPrefs->isOptionSupported("MM"))
            ldat.maxmemory = p_slctPrefs->getMemoryLimit();

        if (p_slctPrefs->isOptionSupported("SS"))
            ldat.minscratch = p_slctPrefs->getScratchSpace();
    }
    else
    {
        ldat.queue = "";
        ldat.nodes = 1;
        ldat.priority = StringConverter::toString(p_slctPrefs->getPriority());

        if (p_slctPrefs->isOptionSupported("TL"))
            ldat.maxwall = "0 0:0";

        if (p_slctPrefs->isOptionSupported("MM"))
            ldat.maxmemory = 0;

        if (p_slctPrefs->isOptionSupported("SS"))
            ldat.minscratch = 0;
    }

    ldat.totalprocs = p_slctPrefs->getProcessors();
    ldat.threads = p_slctPrefs->isOptionSupported("Q") ? p_slctPrefs->getThreads() : 1;
    ldat.gpus = p_slctPrefs->isOptionSupported("Q") ? p_slctPrefs->getGpus() : 0;
    ldat.gpuType = ldat.gpus > 0 ? p_slctPrefs->getGpuType() : string();
    ldat.remoteShell = p_slctPrefs->getRemoteShell();
    AllocationProfiles::Profile prof = p_slctPrefs->getProfile(p_profile);
    ldat.rundir = prof.rundir;
    ldat.scratchdir = prof.scratchdir;
    ldat.profile = AllocationProfiles::isDefault(p_profile) ? "" : prof.name;
    ldat.account = p_slctPrefs->isOptionSupported("AA") ? prof.account : "";

    if (p_slctPrefs->isOptionSupported("UN"))
    {
        ldat.user = p_slctPrefs->getUsername();
    }

    this->showLaunchData(ldat);

    struct Jobdata jobdata;
    string fullFile = TempStorage::getJobRunDirectoryPath(p_taskJob->getURL());
    jobdata.jobpath = ldat.rundir + fullFile;

    // save to calculation
    if (p_taskJob->launchdata(ldat) && p_taskJob->jobdata(jobdata))
    {
        // Send message that the calc was modified so calcmgr updates the
        // machine name for launching.
        launchChangeNotify();
    }
    else
    {
        string msg = "Unable to save launch settings for ";
        msg += p_taskJob->getName();
        msg += ".";
        say(msg, WxFeedback::ERROR);
    }
}


void LaunchPanel::showLaunchData(Launchdata ldat)
{
}


void LaunchPanel::clearContext()
{
    // Can't launch or save a configuration until a machine has been
    // selected.

    p_taskJob = NULL;

    if (p_jobStaged)
        this->cancelStagedLaunch();

    this->populateMachinesList();
    this->refreshLaunchControls();
    sayClear();
    p_messagesFeedback->setContextLabel("");
}


void LaunchPanel::launchChangeNotify()
{
    JMSMessage *mesg = newMessage();
    mesg->addProperty("url", p_taskJob->getURL().toString());
    publish("ecce_url_launch", *mesg);

    delete mesg;
}


void LaunchPanel::calcStateNotify(const ResourceDescriptor::RUNSTATE& state)
{
    string statestr = ResourceUtils::stateToString(state);

    JMSMessage *mesg = new JMSMessage();
    mesg->addProperty("url", p_taskJob->getURL().toString());
    mesg->addProperty("state", statestr);
    publish("ecce_url_state",*mesg);

    delete mesg;
}



//  ---- test hook -----------------------------------------------------------

bool LaunchPanel::selectMachine(const string& refname)
{
    if (p_machinesChoice->FindString(refname) < 0)
        return false;
    p_machinesChoice->SetStringSelection(refname);
    wxCommandEvent ev(wxEVT_CHOICE, p_machinesChoice->GetId());
    ev.SetEventObject(p_machinesChoice);
    this->machinesChoiceSelectedCB(ev);
    return true;
}


/**
 *  A user's pick: the popup changes the shown entry, then the event goes
 *  the choice's own way, through its disabler, as from the GUI.
 */
bool LaunchPanel::pickMachine(const string& refname)
{
    int n = p_machinesChoice->FindString(refname);
    if (n < 0)
        return false;
    p_machinesChoice->wxChoice::SetSelection(n);
    wxCommandEvent ev(wxEVT_CHOICE, p_machinesChoice->GetId());
    ev.SetEventObject(p_machinesChoice);
    ev.SetInt(n);
    ev.SetString(refname);
    p_machinesChoice->GetEventHandler()->ProcessEvent(ev);
    return true;
}


bool LaunchPanel::clickMachineSettings()
{
    wxWindow* b = FindWindow(ID_BUTTON_WXLAUNCHER_MACHSETTINGS);
    if (b != NULL && p_inFold && !p_advOpen)
        this->setAdvanced(true, false);
    if (b == NULL || !b->IsShown() || !b->IsEnabled())
        return false;
    wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
    ev.SetEventObject(b);
    this->GetEventHandler()->ProcessEvent(ev);
    return true;
}


bool LaunchPanel::clickLaunch()
{
    wxWindow* b = FindWindow(ID_BUTTON_WXLAUNCHER_LAUNCH);
    if (b == NULL || !b->IsEnabled())
        return false;
    wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
    ev.SetEventObject(b);
    this->GetEventHandler()->ProcessEvent(ev);
    return true;
}


bool LaunchPanel::selectQueue(const string& name)
{
    if (p_queueChoice->FindString(name) == wxNOT_FOUND)
        return false;
    p_queueChoice->SetStringSelection(name);
    wxCommandEvent ev(wxEVT_CHOICE, p_queueChoice->GetId());
    ev.SetEventObject(p_queueChoice);
    this->queueChoiceSelectedCB(ev);
    return true;
}


/**
 *  The row under Memory Limit for hybrid MPI + OpenMP jobs.  Built here
 *  rather than in the generated layout so that the .pjd stays unchanged.
 */
void LaunchPanel::buildThreadsRow()
{
    wxSizer *sizer = p_maxMemoryPanel->GetContainingSizer();
    wxWindow *parent = p_maxMemoryPanel->GetParent();

    p_threadsPanel = new ewxPanel(parent, wxID_ANY, wxDefaultPosition,
                                  wxDefaultSize, wxNO_BORDER|wxTAB_TRAVERSAL);
    wxBoxSizer *col = new wxBoxSizer(wxVERTICAL);
    wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);

    ewxStaticText *label = new ewxStaticText(p_threadsPanel, wxID_STATIC,
        _("Threads per MPI process:"), wxDefaultPosition, FromDIP(wxSize(170, -1)), wxALIGN_LEFT);
    row->Add(label, 0, wxALIGN_CENTER_VERTICAL, 3);
    row->AddSpacer(10);
    p_threadsSpin = new wxSpinCtrl(p_threadsPanel, wxID_ANY, "1",
        wxDefaultPosition, FromDIP(wxSize(80, -1)), wxSP_ARROW_KEYS, 1, 4096, 1);
    p_threadsSpin->SetToolTip(_("OpenMP threads in each MPI process. The processors "
        "above are divided by this to give the number of processes."));
    row->Add(p_threadsSpin, 0, wxALIGN_CENTER_VERTICAL, 3);
    col->Add(row, 0, wxGROW);
    p_threadsRow = row;

    p_ranksInfoText = new ewxStaticText(p_threadsPanel, wxID_STATIC, "",
                                        wxDefaultPosition, wxDefaultSize, 0);
    col->Add(p_ranksInfoText, 0, wxLEFT|wxTOP, 3);
    p_memNodeText = new ewxStaticText(p_threadsPanel, wxID_STATIC, "",
                                      wxDefaultPosition, wxDefaultSize, 0);
    col->Add(p_memNodeText, 0, wxLEFT|wxTOP, 3);
    p_bookText = new ewxStaticText(p_threadsPanel, wxID_STATIC, "",
                                   wxDefaultPosition, wxDefaultSize, 0);
    col->Add(p_bookText, 0, wxLEFT|wxTOP, 3);
    p_excludeText = new ewxStaticText(p_threadsPanel, wxID_STATIC, "",
                                      wxDefaultPosition, wxDefaultSize, 0);
    col->Add(p_excludeText, 0, wxLEFT|wxTOP, 3);
    p_threadsPanel->SetSizer(col);

    sizer->Add(p_threadsPanel, 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 3);
    p_threadsPanel->Show(false);

    p_threadsSpin->Bind(wxEVT_SPINCTRL, [this](wxCommandEvent&) {
        if (!p_inCtrlUpdate) { p_prefsEdited = true; this->refreshLaunchControls(); }
    });
    p_threadsSpin->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
        if (!p_inCtrlUpdate) { p_prefsEdited = true; this->refreshLaunchControls(); }
    });
}


/**
 *  Whether the calculation's program takes OpenMP threads in each MPI
 *  process.  Without a calculation nothing is known, and the field stays.
 */
bool LaunchPanel::usesThreadsPerProcess() const
{
    if (!p_scriptCode.empty())
    {
        const JCode *code = CodeFactory::lookup(p_scriptCode.c_str());
        return code != NULL && code->supportsThreadsPerProcess();
    }
    return p_taskJob == NULL || p_taskJob->application() == NULL ||
        p_taskJob->application()->supportsThreadsPerProcess();
}


/**
 *  1 for a program without such threads, also when the machine still
 *  remembers more from another program.
 */
int LaunchPanel::threadsPerProcess() const
{
    return p_threadsSpin != NULL && this->usesThreadsPerProcess()
        ? max(1, p_threadsSpin->GetValue()) : 1;
}


void LaunchPanel::setScriptCode(const string& name)
{
    p_scriptCode = name;
    this->refreshLaunchControls();
}


/**
 *  Warning text (empty when fine) for a processor count that the threads
 *  per rank do not divide.  A warning only; launching is never blocked.
 */
string LaunchPanel::ranksWarning() const
{
    if (p_threadsSpin == NULL || p_slctPrefs == NULL
        || !p_slctPrefs->isOptionSupported("Q"))
        return "";

    int procs = p_batchProcsParamEdit->getValue();
    int thr = this->threadsPerProcess();
    int nodes = p_batchNodesPanel->IsShown() ? p_batchNodesParamEdit->getValue() : 1;
    if (thr < 1 || nodes < 1)
        return "";

    if (procs % thr != 0)
        return StringConverter::toString(procs) + " processors is not divisible by "
            + StringConverter::toString(thr) + " threads per rank: the job will run "
            + StringConverter::toString(procs / thr > 0 ? procs / thr : 1) + " rank(s).";
    int ranks = procs / thr;
    if (ranks % nodes != 0)
        return StringConverter::toString(ranks) + " ranks do not divide evenly over "
            + StringConverter::toString(nodes) + " nodes.";
    return "";
}


/**
 *  Derived ranks line and the per-node memory note under the threads field.
 */
void LaunchPanel::refreshRanksInfo()
{
    if (p_threadsPanel == NULL)
        return;

    bool batch = p_slctPrefs != NULL && p_slctPrefs->isOptionSupported("Q");
    p_threadsPanel->Show(batch);
    if (!batch)
        return;

    int procs = p_batchProcsParamEdit->getValue();
    bool threaded = this->usesThreadsPerProcess();
    p_threadsPanel->GetSizer()->Show(p_threadsRow, threaded);
    int thr = this->threadsPerProcess();
    int nodes = p_batchNodesPanel->IsShown() ? max(1, p_batchNodesParamEdit->getValue()) : 1;
    int ranks = max(1, procs / thr);
    //  "6 cores = 6 MPI processes x 1 thread, on 1 node"; when the threads
    //  do not divide the cores, the cores actually used are named instead.
    int used = ranks * thr;
    string line = (used == procs ? StringConverter::toString(procs) + (procs == 1 ? " core = " : " cores = ")
                                 : StringConverter::toString(used) + " of " +
                                   StringConverter::toString(procs) + " cores = ");
    line += StringConverter::toString(ranks) + (ranks == 1 ? " MPI process" : " MPI processes");
    if (thr > 1)
        line += " \xC3\x97 " + StringConverter::toString(thr) + " threads";
    line += ", on " + StringConverter::toString(nodes) + (nodes == 1 ? " node" : " nodes");
    //  How the other programs share out the cores is theirs to say.
    if (!threaded)
        line = StringConverter::toString(procs) + (procs == 1 ? " core, " : " cores, ") +
            StringConverter::toString(nodes) + (nodes == 1 ? " node" : " nodes");
    p_ranksInfoText->SetLabel(line);

    //  The only per-node memory figure a machine entry carries is the
    //  queue's memory limit.
    string note;
    if (p_slctPrefs->isOptionSupported("MM") && p_maxMemoryParamEdit->getRangeVisible())
        note = "The memory is per node; this queue allows at most " +
            StringConverter::toString(p_maxMemoryParamEdit->getMaximum()) +
            " GB per node.";
    else if (p_slctPrefs->isOptionSupported("MM"))
        note = "The memory is per node.";
    p_memNodeText->SetLabel(note);
    p_memNodeText->Show(!note.empty());

    //  What the queue is asked for. The machine entry does not say whether a
    //  queue books whole nodes, so this is the cores as set.
    string booked;
    if (p_slctPrefs->isOptionSupported("TL") && p_wallTimePanel->IsShown())
        booked = LaunchInfoRows::bookedText(procs,
                                            p_wallTimeEdit->getValue() * 60L);
    p_bookText->SetLabel(booked.empty() ? string() :
        "Books " + booked + " (cores \xC3\x97 wall time)");
    p_bookText->Show(!booked.empty());

    this->refreshExcludedNodes();
    this->refreshGpuRow();
    this->refreshCoresWarning();
}


/**
 *  The nodes the machine's settings keep jobs off (#1401).
 */
void LaunchPanel::refreshExcludedNodes()
{
    if (p_excludeText == NULL)
        return;
    string excluded;
    bool bad = false;
    RefMachine *rm = p_slctPrefs ? p_slctPrefs->getRegisteredMachine() : NULL;
    if (rm != NULL)
    {
        const QueueManager *qm = QueueManager::lookup(rm->refname());
        if (qm != NULL)
            excluded = ExcludeNodes::list(RefMachine::config(rm->refname()),
                                          qm->queueMgrName(), bad);
    }
    string shown = excluded;
    if (shown.size() > 45)
        shown = shown.substr(0, shown.rfind(',', 45) == string::npos
                                ? 45 : shown.rfind(',', 45)) + ", ...";
    p_excludeText->SetLabel(bad ? string("Excluded nodes: none, the list is not valid")
                                : "Excluded nodes: " + shown);
    p_excludeText->SetToolTip((bad ? ExcludeNodes::error() : excluded) +
        "\nSet in Register Machines, Job script tab.");
    p_excludeText->Show(bad || !excluded.empty());
    p_threadsPanel->Layout();
}


const Queue *LaunchPanel::selectedQueue() const
{
    int sel = p_queueChoice->GetSelection();
    return sel == wxNOT_FOUND ? NULL
                              : (const Queue *)(p_queueChoice->GetClientData(sel));
}


/**
 *  GPUs for the job (#526), under the threads row.  Shown for a queue that
 *  Register Machines gives GPUs, or while a count is set, so a stored request
 *  is never hidden.
 */
void LaunchPanel::buildGpuRow()
{
    wxSizer *sizer = p_maxMemoryPanel->GetContainingSizer();
    wxWindow *parent = p_maxMemoryPanel->GetParent();

    p_gpuPanel = new ewxPanel(parent, wxID_ANY, wxDefaultPosition,
                              wxDefaultSize, wxNO_BORDER|wxTAB_TRAVERSAL);
    wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
    ewxStaticText *label = new ewxStaticText(p_gpuPanel, wxID_STATIC,
        _("GPUs:"), wxDefaultPosition, FromDIP(wxSize(120, -1)), wxALIGN_LEFT);
    row->Add(label, 0, wxALIGN_CENTER_VERTICAL, 3);
    row->AddSpacer(10);
    p_gpuSpin = new wxSpinCtrl(p_gpuPanel, wxID_ANY, "0", wxDefaultPosition,
        FromDIP(wxSize(80, -1)), wxSP_ARROW_KEYS, 0, 64, 0);
    p_gpuSpin->SetToolTip(_("GPUs to request from the queue. GROMACS then runs "
        "mdrun as one rank with every processor as a thread and the "
        "non-bonded, PME and bonded work on the GPU. Other codes do not use "
        "GPUs."));
    row->Add(p_gpuSpin, 0, wxALIGN_CENTER_VERTICAL, 3);
    row->AddSpacer(10);
    p_gpuTypeChoice = new wxChoice(p_gpuPanel, wxID_ANY);
    p_gpuTypeChoice->SetToolTip(_("GPU type, as the queue names it; Any asks "
        "for no particular type."));
    row->Add(p_gpuTypeChoice, 0, wxALIGN_CENTER_VERTICAL, 3);
    p_gpuPanel->SetSizer(row);
    sizer->Add(p_gpuPanel, 0, wxGROW|wxALIGN_CENTER_VERTICAL|wxALL, 3);
    p_gpuPanel->Show(false);

    auto edited = [this](wxCommandEvent&) {
        if (!p_inCtrlUpdate) { p_prefsEdited = true; this->refreshLaunchControls(); }
    };
    p_gpuSpin->Bind(wxEVT_SPINCTRL, edited);
    p_gpuSpin->Bind(wxEVT_TEXT, edited);
    p_gpuTypeChoice->Bind(wxEVT_CHOICE, edited);
}


void LaunchPanel::refreshGpuRow()
{
    if (p_gpuPanel == NULL)
        return;
    bool batch = p_slctPrefs != NULL && p_slctPrefs->isOptionSupported("Q");
    const Queue *q = batch ? selectedQueue() : NULL;
    bool has = q != NULL && q->hasGpus();
    p_gpuPanel->Show(batch && (has || p_gpuSpin->GetValue() > 0));
    if (!p_gpuPanel->IsShown())
        return;

    p_gpuSpin->SetRange(0, has ? (int)q->maxGpus() : 64);
    string keep = this->chosenGpuType();
    p_gpuTypeChoice->Clear();
    p_gpuTypeChoice->Append("Any");
    std::istringstream types(q ? q->gpuTypes() : string());
    string t;
    while (types >> t)
        p_gpuTypeChoice->Append(t);
    if (!keep.empty() && !p_gpuTypeChoice->SetStringSelection(keep))
    {
        p_gpuTypeChoice->Append(keep);
        p_gpuTypeChoice->SetStringSelection(keep);
    }
    if (keep.empty())
        p_gpuTypeChoice->SetSelection(0);
    p_gpuTypeChoice->Show(p_gpuTypeChoice->GetCount() > 1);
    p_gpuPanel->Layout();
}


//  The GPU type chosen, "" for Any.
string LaunchPanel::chosenGpuType() const
{
    int sel = p_gpuTypeChoice->GetSelection();
    string t = sel == wxNOT_FOUND ? string() : (string)p_gpuTypeChoice->GetString(sel);
    return t == "Any" ? string() : t;
}


//  A count and type as stored; an empty type is Any, not whatever the
//  machine's last choice was.
void LaunchPanel::showGpus(int n, const string& type)
{
    if (p_gpuSpin == NULL)
        return;
    p_gpuSpin->SetValue(n < 0 ? 0 : n);
    this->refreshGpuRow();
    if (type.empty())
        p_gpuTypeChoice->SetSelection(0);
    else if (!p_gpuTypeChoice->SetStringSelection(type))
    {
        p_gpuTypeChoice->Append(type);
        p_gpuTypeChoice->SetStringSelection(type);
    }
}


void LaunchPanel::setGpus(int n, const string& type)
{
    if (p_gpuSpin == NULL)
        return;
    this->showGpus(n, type);
    p_prefsEdited = true;
    this->refreshLaunchControls();
}


void LaunchPanel::setWallTime(long minutes)
{
    p_wallTimeEdit->setValue(minutes);
    p_prefsEdited = true;
    this->refreshLaunchControls();
}


void LaunchPanel::setThreads(int n)
{
    if (p_threadsSpin != NULL)
        p_threadsSpin->SetValue(n < 1 ? 1 : n);
    p_prefsEdited = true;
    this->refreshLaunchControls();
}


void LaunchPanel::setRunDirectory(const string& path)
{
    p_calcDrctyTextCtrl->SetValue(path);
}


void LaunchPanel::setAccount(const string& a)
{
    p_allocAcctTextCtrl->SetValue(a);
}


void LaunchPanel::setProcessors(int n)
{
    if (p_slctPrefs != NULL && p_slctPrefs->isOptionSupported("Q"))
        p_batchProcsParamEdit->setValue(n);
    else
        p_wkstnProcsParamEdit->setValue(n);
    this->refreshCoresWarning();
    p_prefsEdited = true;
    this->ensureEditsApplied(false);
}


string LaunchPanel::hookGet(const string& what)
{
    if (what == "request")
        return p_lastRegisterRequest;
    if (what == "machine")
        return (string)p_machinesChoice->GetStringSelection();
    if (what == "state")
        return hasContext() ? ResourceUtils::stateToString(getContextState()) : "";
    if (what == "machines" || what == "queues")
    {
        ewxChoice* c = (what == "machines") ? p_machinesChoice : p_queueChoice;
        string all;
        for (unsigned i = 0; i < c->GetCount(); i++)
            all += (i ? "," : "") + (string)c->GetString(i);
        return all;
    }
    if (what == "logunused")
        return StringConverter::toString(p_messagesFeedback->unusedHeight());
    if (what == "queue")
        return (string)p_queueChoice->GetStringSelection();
    if (what == "procsmax")
        return StringConverter::toString(p_batchProcsParamEdit->getMaximum());
    if (what == "procs")
        return StringConverter::toString(p_batchProcsParamEdit->getValue());
    if (what == "wsprocs")
        return StringConverter::toString(p_wkstnProcsParamEdit->getValue());
    if (what == "wsprocsmax")
        return StringConverter::toString(p_wkstnProcsParamEdit->getMaximum());
    if (what == "wsprocslabel")
        return p_wkstnProcsParamEdit->getUnitsVisible()
                   ? p_wkstnProcsParamEdit->getUnitsLabel() : "";
    if (what == "coreswarn")
        return p_coresWarnStaticText->IsShown()
                   ? (string)p_coresWarnStaticText->GetLabel() : "";
    if (what == "threads")
        return p_threadsSpin->IsShown() ? StringConverter::toString(p_threadsSpin->GetValue()) : "";
    if (what == "gpus")
        return p_gpuPanel->IsShown() ? StringConverter::toString(p_gpuSpin->GetValue()) : "";
    if (what == "gputype")
        return this->chosenGpuType();
    if (what == "gputypes")
    {
        string all;
        for (unsigned i = 1; i < p_gpuTypeChoice->GetCount(); i++)
            all += (i > 1 ? "," : "") + (string)p_gpuTypeChoice->GetString(i);
        return all;
    }
    if (what == "ranksinfo")
        return p_threadsPanel->IsShown() ? (string)p_ranksInfoText->GetLabel() : "";
    if (what == "booked")
        return p_bookText->IsShown() ? (string)p_bookText->GetLabel() : "";
    if (what == "excluded")
        return p_excludeText->IsShown() ? (string)p_excludeText->GetLabel() : "";
    if (what == "memnode")
        return p_memNodeText->IsShown() ? (string)p_memNodeText->GetLabel() : "";
    if (what == "memory")
        return StringConverter::toString(p_maxMemoryParamEdit->getValue());
    if (what == "scratchspace")
        return StringConverter::toString(p_minScratchParamEdit->getValue());
    if (what == "memrange")
        return p_maxMemoryParamEdit->getRangeVisible()
                   ? p_maxMemoryParamEdit->getRangeLabel() : "";
    if (what == "memunits")
        return p_maxMemoryParamEdit->getUnitsVisible()
                   ? p_maxMemoryParamEdit->getUnitsLabel() : "";
    if (what == "scratchunits")
        return p_minScratchParamEdit->getUnitsVisible()
                   ? p_minScratchParamEdit->getUnitsLabel() : "";
    if (what == "block")
        return FindWindow(ID_PANEL_WXLAUNCHER_6)->IsShown() ? "1" : "0";
    if (what == "password")
        return (p_password1Panel->IsShown() &&
                FindWindow(ID_PANEL_WXLAUNCHER_6)->IsShown()) ? "1" : "0";
    if (what == "username")
        return p_usernameTextCtrl->IsShownOnScreen() ? "1" : "0";
    if (what == "scratchdir")
        return p_scratchDrctyPanel->IsShownOnScreen() ? "1" : "0";
    if (what == "advanced")
        return !p_advButton->IsShown() ? "none" : (p_advOpen ? "open" : "closed");
    if (what == "rundir")
        return STLUtil::trim((string)p_calcDrctyTextCtrl->GetValue());
    if (what == "account")
        return STLUtil::trim((string)p_allocAcctTextCtrl->GetValue());
    if (what == "scratch")
        return STLUtil::trim((string)p_scratchDrctyTextCtrl->GetValue());
    if (what == "profile")
        return p_profile;
    if (what == "profiles")
    {
        vector<string> n = p_slctPrefs->profileNames();
        string all;
        for (size_t i = 0; i < n.size(); i++)
            all += (i ? "," : "") + n[i];
        return all;
    }
    if (what == "profilechoice")
        return p_profileChoice->IsShown() ? "1" : "0";
    if (what == "connect")
        return this->checkConnectAllowed() ? "1" : "0";
    if (what == "pumps")
        return StringConverter::toString(p_stepPumps);
    if (what == "greyed")
        return StringConverter::toString(p_launchGreyed);
    if (what == "launcherror")
        return p_launchError;
    if (what == "testwarning")   // as a check that finds something would
        return this->inlineConfirm("Test warning.") ? "1" : "0";
    if (what == "launchdrawn")
        return string(wxString::Format("%d of %d",
            ToolTabs::drawnWidth(p_launchButton),
            p_launchButton->GetBestSize().x).utf8_str());
    if (what == "launchable")
        return p_launchButton->IsEnabled() ? "1" : "0";
    if (what == "button")
    {
        wxWindow* b = FindWindow(ID_BUTTON_WXLAUNCHER_MACHSETTINGS);
        return (b != NULL && b->IsShown()) ? "1" : "0";
    }
    return "<unknown>";
}


void LaunchPanel::setUsername(const string& u)
{
    //  As typed: the text control sets its value without an event.
    p_usernameTextCtrl->ChangeValue(u);
    wxCommandEvent ev(wxEVT_TEXT, p_usernameTextCtrl->GetId());
    ev.SetEventObject(p_usernameTextCtrl);
    this->usernameTextCtrlUpdateCB(ev);
}
