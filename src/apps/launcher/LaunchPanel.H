/**
 * @file
 * @author Ken Swanson
 *
 */

#ifndef LAUNCHPANEL_HH
#define LAUNCHPANEL_HH

#include <wx/timer.h>

#include <functional>
#include <set>
#include <string>
#include <vector>
    using std::string;

#include "util/EcceMap.H"
#include "util/JMSMessage.H"
#include "util/JMSPublisher.H"
#include "util/Preferences.H"

#include "tdat/Queue.H"
#include "tdat/RefMachine.H"

#include "dsm/MachinePreferences.H"
#include "dsm/TaskJob.H"
#include "dsm/ResourceDescriptor.H"

#include "comm/Launch.H"

#include "wxgui/WxDavAuth.H"
#include "wxgui/WxFeedback.H"
#include "wxgui/WxJMSSubscriber.H"

#include "WxLauncherGUI.H"

class ewxButton;
class ewxCheckBox;
class ewxChoice;
class ewxMenuItem;
class ewxPanel;
class ewxStaticText;
class ewxTextCtrl;
class GUIValues;
class TTheory;

#define WXLAUNCHER_DFLT_LEFT         -1
#define WXLAUNCHER_DFLT_TOP          -1
#define WXLAUNCHER_DFLT_WIDTH        -1
#define WXLAUNCHER_DFLT_HEIGHT       -1



//  What the panel needs from whatever shows it (the Launcher window or tab,
//  the Calculation Editor's Set-up area).
class LaunchHost
{
    public:
        virtual ~LaunchHost() {}
        //  Close the window or tab that holds the panel.
        virtual void closeRequest() = 0;
        //  Broker messages wait while the launch steps use the calculation.
        virtual void deferMessages(bool on) = 0;
        //  The controls changed size: lay the host out again.
        virtual void relayout() = 0;
        //  Launch is possible / a staged launch can be finished (menu items).
        virtual void launchAllowed(bool launch, bool finish) = 0;
        //  A host with no room for pop-ups: warnings are shown in the panel
        //  and the Launch button becomes "Launch anyway".
        virtual bool inlineWarnings() const { return false; }
        //  With inlineWarnings: where the panel's messages go ("" clears).
        virtual void message(const string&, int) {}
};

class LaunchPanel : public WxLauncherGUI,
                   public WxDavAuth,
                   public JMSPublisher
{
    DECLARE_CLASS(LaunchPanel)
    DECLARE_EVENT_TABLE()

    public:
        // Various states for switching context
        //      newContext - Start new context, no save required
        //      saveNew    - Save current job, start new context
        //      cancel     - Cancel invoke or drop
        enum          ContextSwitch { newContext, saveNew, cancel };

        //  Constructor, Destructor
        LaunchPanel(      wxWindow* parent, LaunchHost *host,
                         wxWindowID id = SYMBOL_WXLAUNCHERGUI_IDNAME,
                   const wxString& caption = SYMBOL_WXLAUNCHERGUI_TITLE,
                   const wxPoint& pos = SYMBOL_WXLAUNCHERGUI_POSITION,
                   const wxSize& size = SYMBOL_WXLAUNCHERGUI_SIZE,
                         long style = SYMBOL_WXLAUNCHERGUI_STYLE);
        ~LaunchPanel();


        void setStandAlone(bool w);




        //  Event handler callbacks
        //  Save pending edits (the window is closing).
        void applyEdits() { ensureEditsApplied(); }

        void machinesChoiceSelectedCB(wxCommandEvent& event);

        void queueChoiceSelectedCB(wxCommandEvent& event);
        void allocationAccountTextCtrlUpdateCB( wxCommandEvent& event );

        void wkstnProcsParamValueChangedCB(wxCommandEvent& event);
        void priorityChoiceSelectedCB(wxCommandEvent& event);

        void batchProcsParamValueChangedCB(wxCommandEvent& event);
        void batchNodesParamValueChangedCB(wxCommandEvent& event);
        void maxMemoryParamValueChangedCB(wxCommandEvent& event);
        void minScratchParamValueChangedCB(wxCommandEvent& event);
        void wallTimeLimitChangedCB(wxCommandEvent& event);

        void remshellChoiceSelectedCB(wxCommandEvent& event);
        void usernameTextCtrlUpdateCB( wxCommandEvent& event);
        void password1TextCtrlUpdateCB( wxCommandEvent& event);
        void shellOpenButtonClickCB(wxCommandEvent& event);

        void calculationDirectoryTextCtrlUpdateCB( wxCommandEvent& event );
        void scratchDirectoryTextCtrlUpdateCB( wxCommandEvent& event );
        void launchButtonClickCB(wxCommandEvent& event);


        void focusGainedCB(wxFocusEvent& event);
        void focusLostCB(wxFocusEvent& event);

        void machRegisterMenuitemClickCB(wxCommandEvent& event);

        void buildProfileRow();
        void refreshProfileControls();
        AllocationProfiles::Profile profileFromControls(const string& name);
        void selectProfile(const string& name);
        void profileChoiceCB(wxCommandEvent& event);

        //  Test hook (WxLauncherScript.H); inert unless ECCE_LAUNCHER_SCRIPT is set.
        bool selectMachine(const string& refname);
        bool selectQueue(const string& name);
        bool pickMachine(const string& refname);
        void hookEditAllowed(bool a) { setEditAllowed(a, false); }
        bool clickMachineSettings();
        bool clickLaunch();
        bool launching() const { return p_launching; }
        void toggleAdvanced() { setAdvanced(!p_advOpen, true); }
        void setUsername(const string& u);
        void setRunDirectory(const string& path);
        void setAccount(const string& a);
        bool hookProfile(const string& name);
        string hookGet(const string& what);
        bool confirmMpiLauncher(const string& code);
        bool confirmQmSize();
        // Whether the stored ECCE-QM settings ask for density fitting.
        static bool qmDensityFitting(GUIValues *details, const TTheory *theory);
        bool qmDensityFitting();
        // The text of the size warning, "" when the run is small.
        static string qmSizeWarning(const string& runType, bool dft, size_t atoms, int nbf,
                                    bool raman, bool fitted);
        bool confirmLaunchWarning(const string& text);
        // A launch step runs off the GUI thread; its login window must not.
        bool getAuthorization(AuthEvent& event);
        void setProcessors(int n);
        void setThreads(int n);
        /** Tests: show the fields as for a calculation of this program. */
        void setScriptCode(const string& name);
        void setGpus(int n, const string& type);
        void setWallTime(long minutes);
        void stageLaunchMenuItemClickCB(wxCommandEvent& event);
        void finishLaunchMenuItemClickCB(wxCommandEvent& event);
        void quitMenuItemClickCB(wxCommandEvent& event);

        void helpLauncherMenuitemClickCB(wxCommandEvent& event);
        void helpSupportMenuitemClickCB(wxCommandEvent& event);

        void setContext(string cxtxt);
        void clearContext();
        EcceURL getContext();
        bool hasContext();
        void updateContext(const ResourceDescriptor::RUNSTATE& state);
        ResourceDescriptor::RUNSTATE getContextState();

        void validateCode();

        void showLaunchData(Launchdata ldat);
        void launchChangeNotify();
        void calcStateNotify(const ResourceDescriptor::RUNSTATE& state);
        void prefsChangeNotify(string refname);

        void setFeedbackCaption(string cptn);
        void showFeedbackMessage(string mesg, WxFeedback::Severity severity);

        void updateStatePreferences();

        void reloadMachinePreferences();
        void reloadIfFilesChanged();
        void machRegChanged();   // Register Machines saved: re-read and reload

        static bool connectAllowed(MachinePreferences *prefs);

    private:
        void populateMachinesList();
        string refreshShells(RefMachine *machRgstn);

        const Queue * refreshQueues(RefMachine *machRgstn);
        const Queue * getQueueSelection();

        void saveJob();

        void updatePreferences();
        void createControls();
        void ensureEditsApplied(bool moveToFront = false);

        bool checkConnectAllowed();
        bool checkConnectAllowed(bool pswd2Rqrd);

        bool checkLaunchAllowed();
        bool checkLaunchAllowed(bool cnctAllwd);
        bool checkLaunchAllowed(RefMachine *machRgstn, bool cnctAllwd);


        unsigned long parseWallTime(string s);
        void stageLaunch();
        void cancelStagedLaunch();
        void finishStagedLaunch();

        bool validateMachineWithCode(const string& machineName, const string& code);
/*
        static void DebugEnterMethod(string name, string args);
        static void DebugEnterMethod(string name);
        static void DebugLeaveMethod();
        static void DebugWriteMessage(string mesg);
*/
        void refreshControls();
        void clearControls();
        void updateControls(Launchdata ldat);
        void refreshSubmissionMode();
        void buildSubmissionModeRow();

        void refreshAllocationAccount();
        void refreshProcessors(RefMachine *machRgstn, const Queue *queue);
        void refreshNodes(int numProcs, int maxNodes);

        void refreshProcessors(RefMachine *machRgstn);
        void refreshCoresWarning();
        void buildThreadsRow();
        void buildGpuRow();
        void refreshGpuRow();
        void refreshExcludedNodes();
        string chosenGpuType() const;
        void showGpus(int n, const string& type);
        const Queue *selectedQueue() const;
        void refreshRanksInfo();
        bool usesThreadsPerProcess() const;
        int threadsPerProcess() const;
        string ranksWarning() const;

        void refreshPasswords(const string& shellName,
                              const string& machName, const string& user);

        int computeNodesValue(int numProcs, int numNodes, int slctProcs);
        int calcProcsPerNode(int procs, int nodes);

        void refreshWallTime(const Queue *queue);
        void refreshMemoryLimit(const Queue *slctQueue);
        void refreshScratchSpace(const Queue *slctQueue);

        void refreshCalcDirectory();
        void refreshScratchDirectory();

        bool getEditAllowed();
        void setEditAllowed(bool allwd, bool shellOpenAvbl = true);

        void updatePriority(int pval);
        void refreshAuthentication(RefMachine *machRgstn, string shellName);
        void refreshLocality();
        void refreshRemoteSection();
        bool namesThisHost() const;
        bool runsHere() const;
        void refit();
        void buildAdvanced();
        void setAdvanced(bool open, bool save);
        void placeAdvancedWidgets(bool inFold);

        void refreshLaunchControls();
        void refreshLaunchControls(bool cnctAllwd);
        void sayWhatIsMissing(bool launchAllwd, bool cnctAllwd);

        void verifyMachineListLocation(bool cnctAllwd);
        void relocateMachineListItem(int actlPostn, int trgtPostn);
        void relocateMachineListItem(string refname, int trgtPostn);

        void launchCalc(const bool &fullLaunchFlag);
        void buildArgs(EcceMap& kvargs);
        void startShell();
        bool inlineConfirm(const string& text);
        void setLaunchLabel(const wxString& label);
        void say(const string& text, const WxFeedback::Severity& severity = WxFeedback::WARNING,
                 const bool& clear = false, const bool& flush = false);
        void sayClear();
        void compactLayout();
        void fitLabelColumn();
        void launchCancelled();
        void runLaunch();


        Preferences         *p_toolPrefs;

        ewxChoice           *p_machinesChoice;
        ewxStaticText       *p_machineNameStaticText;

        ewxPanel            *p_batchSpcfcPanel;
        ewxPanel            *p_wkstnSpcfcPanel;

        WxParameterEdit     *p_wkstnProcsParamEdit;
        ewxStaticText       *p_coresWarnStaticText;
        ewxPanel            *p_threadsPanel;
        wxSpinCtrl          *p_threadsSpin;
        wxSizer             *p_threadsRow;
        string               p_scriptCode;
        ewxPanel            *p_gpuPanel;
        wxSpinCtrl          *p_gpuSpin;
        wxChoice            *p_gpuTypeChoice;
        ewxStaticText       *p_ranksInfoText;
        ewxStaticText       *p_memNodeText;
        ewxStaticText       *p_bookText;
        ewxStaticText       *p_excludeText;
        bool                 p_localCores;   // the machine is this computer
        ewxPanel            *p_priorityPanel;
        ewxChoice           *p_priorityChoice;

        ewxPanel            *p_allocAcctPanel;
        ewxTextCtrl         *p_allocAcctTextCtrl;
        ewxPanel            *p_queuePanel;
        ewxStaticText       *p_queueLabelLeft;
        ewxStaticText       *p_queueLabelRight;
        ewxChoice           *p_queueChoice;

        WxParameterEdit     *p_batchProcsParamEdit;
        ewxPanel            *p_batchNodesPanel;
        WxParameterEdit     *p_batchNodesParamEdit;
        ewxStaticText       *p_batchProcsMaxStaticText;
        ewxPanel            *p_batchProcsMaxPanel;

        ewxPanel            *p_maxMemoryPanel;
        WxParameterEdit     *p_maxMemoryParamEdit;
        ewxPanel            *p_minScratchPanel;
        WxParameterEdit     *p_minScratchParamEdit;
        ewxPanel            *p_wallTimePanel;
        WxTimeSpanEdit      *p_wallTimeEdit;
        ewxPanel            *p_maxWallTimePanel;
        ewxStaticText       *p_maxWallTimeStaticText;

        ewxStaticText       *p_remShellLabel;
        ewxChoice           *p_remShellChoice;
        ewxButton           *p_shellOpenButton;

        ewxStaticText       *p_usernameLabel;
        ewxTextCtrl         *p_usernameTextCtrl;

        ewxStaticText       *p_password1Label;
        ewxTextCtrl         *p_password1TextCtrl;
        ewxPanel            *p_password1Panel;

        ewxPanel            *p_calcDrctyPanel;
        ewxTextCtrl         *p_calcDrctyTextCtrl;
        ewxPanel            *p_scratchDrctyPanel;
        ewxTextCtrl         *p_scratchDrctyTextCtrl;

        ewxButton           *p_launchButton;
        ewxButton           *p_machSettingsButton;
        wxPanel             *p_machineSettingsRow = nullptr;
        ewxStaticText       *p_submissionModeText = nullptr;

        //  Allocation profiles (#541): the row is shown only once the machine has
        //  more than one; they are made in Register Machines.
        wxPanel             *p_profilePanel = nullptr;
        wxStaticText        *p_profileLabel = nullptr;
        wxChoice            *p_profileChoice = nullptr;
        string               p_profile;          // "Default" = the machine's own
        string               p_profileMachine;   // the machine p_profile was chosen for
        Launchdata           p_ctxLaunch;        // the context calculation's, when opened
        bool                 p_ctxLaunched = false;

        //  The "Advanced" fold of a machine that runs jobs here: Username,
        //  Scratch Directory and Machine settings move into it.
        struct FoldSlot {
            wxWindow *win; wxWindow *parent; wxSizer *sizer;
            size_t idx; int prop; int flag; int border;
        };
        wxButton            *p_advButton = nullptr;
        wxPanel             *p_advPanel = nullptr;
        FoldSlot             p_slots[3] = {};
        bool                 p_inFold = false;
        bool                 p_advOpen = false;

        ewxMenuItem         *p_jobSaveMenuItem;
        ewxMenuItem         *p_machRegisterMenuItem;
        string               p_lastRegisterRequest;   // hook only
        ewxMenuItem         *p_configAccessMenuItem;
        ewxMenuItem         *p_savePrefsMenuItem;
        ewxMenuItem         *p_stageLaunchMenuItem;
        ewxMenuItem         *p_finishLaunchMenuItem;
        ewxMenuItem         *p_quitMenuItem;
        ewxMenuItem         *p_helpLauncherMenuItem;
        ewxMenuItem         *p_helpSupportMenuItem;

        WxFeedback          *p_messagesFeedback;

        int                  p_maxProcsPerNode;

        MachinePreferences  *p_slctPrefs;
        TaskJob             *p_taskJob;

        bool                 p_prefsEdited;

        int p_numCfgd;
        int p_numIncl;


        bool                 p_inCtrlUpdate;
        bool                 p_editAllwd;
        bool                 p_jobStaged;
        string               p_missingSaid;   // the message shown, if any
        LaunchHost          *p_host;
        std::set<string>     p_acked;        // inline hosts: warnings the user accepted
        string               p_pendingWarning;
        Launch              *p_launchData;
        bool runStep(const std::function<bool()>& step,
                     const std::vector<std::vector<string> >& logins);
        std::vector<std::vector<string> > p_launchLogins;  // of p_launchData
        int                  p_stepPumps = 0;   // event passes in the last step
        wxTimer              p_filesTimer;
        string               p_filesStamp;       // of the machine and queue files shown
        bool                 p_launching = false; // launchCalc is running steps
        int                  p_launchGreyed = 0; // times the window was greyed in the last launch
        string               p_noteShownFor;    // launch.note said for this one
        string               p_launchError;     // last step's failure, for the hook
 };


#endif  //  LAUNCHPANEL_HH
