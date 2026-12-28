/**
 * @file
 *
 *
 */
#ifndef _MDEDBASE_H_
#define _MDEDBASE_H_


#include "util/IOException.H"
#include "util/EditListener.H"

#include "tdat/TaskApp.H"
#include "tdat/FragmentSummary.H"

#include "dsm/MDCompositeModel.H"

#include "wxgui/WxDavAuth.H"

#include "wxgui/MDEdBaseGUI.H"
#include "wxgui/MDPanelHelper.H"
#include "wxgui/FeedbackSaveHandler.H"
#include "wxgui/RemoteInputCheck.H"

class JCode;
class JMSMessage;
class WxJMSMessageDispatch;
class WxFragmentImport;

class MDCompositeModel;
class wxScrolledWindow;
class GromacsInputsPanel;
class GromacsRunPanel;
class MdTask;
class InteractionPanel;
class ConstraintPanel;
class ControlPanel;
class FilesPanel;


/**
 * A base class for MD editor guis.
 * The editors we know of for NWChem are very similar and much can
 * be abstracted into a superclass.  All functions are virtual.
 * getAppName() is pure virtual. The subclass must implement this and return
 * the registry name for the tool in order to successfully connect with
 * messaging.
 */
class GromacsRunControl;

class MDEdBase: public MDEdBaseGUI,
                public TaskApp,
                public WxDavAuth,
                public EditListener,
                public MDPanelHelper,
                public FeedbackSaveHandler
{    

   // The page reads and writes the model as the other pages do.
   friend class GromacsRunControl;

   public:
      /// Constructors
      MDEdBase( );
      MDEdBase( wxWindow* parent, wxWindowID id = SYMBOL_MDEDBASEGUI_IDNAME, const wxString& caption = SYMBOL_MDEDBASEGUI_TITLE, const wxPoint& pos = SYMBOL_MDEDBASEGUI_POSITION, const wxSize& size = SYMBOL_MDEDBASEGUI_SIZE, long style = SYMBOL_MDEDBASEGUI_STYLE );
      virtual ~MDEdBase();

      // An editor just made in the Organizer's process (#983): shows it and
      // tracks its dispatcher; returns the dispatcher (InProcessTools opener).
      static WxJMSMessageDispatch *openInProcess(MDEdBase *editor);


      // TaskApp virtuals
      virtual string getTitle() const;
      virtual void taskAppRaise();
      virtual void taskAppDestroy();
      virtual void taskAppShow();
      virtual void setUnitFamily(const string& family);

      // MDPanelHelper virtuals
      virtual void setSaveState(bool usavedChanges);
      virtual void setRunState(ResourceDescriptor::RUNSTATE state);
      virtual bool isUnsavedState();
      virtual WxFeedback& getFeedback();
      virtual void notifyChange();
      virtual string extraMdpValue(const string& key) const;


      // FeedbackSaveHandler virtuals
      virtual void processSave();

      virtual void updateDisabledState(ResourceDescriptor::RUNSTATE state, 
            bool forceMsg=false);

      virtual bool Show(bool show);
      // As a tab of the Organizer's window (#983).
      void Raise() override;
      void SetTitle(const wxString& title) override;
      bool Destroy() override;
      /// The menu bar, also while it is on the Organizer's window (a tab).
      wxMenuBar *GetMenuBar() const;
      /// Hides wxWindow::FindWindow(long): the controls are in the tab's page.
      wxWindow *FindWindow(long id) const;

      virtual void clearContext();

      virtual void doQuit(bool force, bool notifyEditor);
      virtual void setContext(const string& url);
      virtual void generateInputFile(MdTask *task);
      /** The input file for the settings on screen, saved or not. */
      virtual string inputText(MdTask *task);
      /** The file name the checks are given; it tells them the kind of task. */
      virtual string checkName(const JCode& code) const;
      /** Puts what a launch would stage into dir. */
      virtual void stageForCheck(MdTask *task, const string& dir);
      /** What the code's <InputChecker> says of the run, for the user. */
      string checkText(std::shared_ptr<RemoteInputCheck::Staged> *kept = nullptr);
      /** The row under the checks that asks the code itself on a compute
       *  machine; 0 when the code has no such check.  text shows the answer. */
      wxWindow *makeRemoteCheck(wxWindow *parent, wxTextCtrl *text,
                                std::shared_ptr<RemoteInputCheck::Staged> staged);
      virtual void OnVerifyClick(wxCommandEvent& event);
      virtual void saveModelAndInputFile(MdTask *task);
      virtual void resetPanel();
      void enableLaunch(bool flag);

      /** The GROMACS inputs (topology, structure) changed: recheck Launch. */
      void gromacsInputsChanged();
      /**
       * While the settings are the defaults, take those the topology asks for
       * (its "; ECCE-RUN" lines) into the model, and say so.  True when the
       * model changed.
       */
      bool takeRunSettings(bool store);
      /** A structure was attached; an endless molecule defaults to periodic molecules. */
      void gromacsStructureAttached(bool endless);

      /**
       * ECCE_TEST_MDED=<dir>: commands appended to <dir>/<tool>.cmd are run
       * as a person would (attach a file, save, switch tab...) and answered
       * in <dir>/<tool>.out.  Inert unless set; see runTestCommand().
       */
      void startTestHook();

   protected:
      friend class GromacsRunPanel;
      // Callbacks
      virtual void doSaveButtonClick(wxCommandEvent &event);
      virtual void OnCloseWindow( wxCloseEvent& event );
      virtual void OnSaveClick( wxCommandEvent& event );
      virtual void OnExitClick( wxCommandEvent& event );
      virtual void OnMenuSupportClick( wxCommandEvent& event );
      virtual void OnMenuHelpClick( wxCommandEvent& event );
      virtual void OnButtonBuilderClick( wxCommandEvent& event );
      virtual void OnButtonFinaleditClick( wxCommandEvent& event );
      virtual void OnButtonLaunchClick( wxCommandEvent& event );
      virtual void OnButtonResetwClick( wxCommandEvent& event );
      virtual void OnButtonResetaClick( wxCommandEvent& event );

      // EditListener virtuals
      virtual void processEditCompletion(const EditEvent& ee);

      // Messaging
      // Could not do this work in base class and have it work on
      // sgi so provide methods we can call from subclasses at least
      virtual void _invokeMCB(JMSMessage& msg);
      virtual void _quitMCB(JMSMessage& msg);
      virtual void _identifyMCB(JMSMessage& msg);
      virtual void _stateMCB(JMSMessage& msg);
      virtual void _statePrefsMCB(JMSMessage& msg);
      virtual void _prefsMCB(JMSMessage& msg);
      virtual void _renameMCB(JMSMessage& msg);
      virtual void _removeMCB(JMSMessage& msg);
      virtual void _molSelectionMCB(JMSMessage& msg);
      virtual void _authMCB(JMSMessage& msg, const string& callerID);

      /** Message dispatcher */
      WxJMSMessageDispatch *p_msgDispatcher = 0;

      /** Last state updateDisabledState saw (per window, not per process). */
      int p_lastState;
      bool p_windowsSaid = false;

      /** Returns the app name that is the name in the resource registry. */
      virtual string getAppName() const = 0;

      virtual void initializeModel();
      virtual void createPanels();
      virtual void constructor();
      virtual void refreshGUI();

      /** The task model, whichever MD code the task belongs to. */
      virtual MDCompositeModel& getMDModel() const;

      /** The GROMACS Inputs page, or 0 where there is none. */
      GromacsInputsPanel *gromacsInputs() const { return p_gmxInputs; }

      /**
       * Make the editor's model, and the panels bound to it, those of the
       * given code (an editor window is reused for tasks of either code).
       */
      void selectCode(bool gromacs);

      /** The test hook's commands (see startTestHook); editors add their own. */
      virtual string runTestCommand(const string& line);

      /** Fill the GROMACS run-control page from the model, where there is one. */
      void refreshRunControl();

      /** Point every panel at the sub-models of the current model. */
      virtual void bindModels();

      /** Hide the controls that mean nothing for GROMACS, or show them. */
      virtual void applyCodeProfile(bool gromacs);

      /** "GROMACS" or "NWChem": the first word of the editor's title. */
      string codeTitle() const;

      /**
       * Notebook pages come and go with the code of the task (the Control
       * page is NWChem's, the Inputs page GROMACS's), so the pages are
       * kept in one list in their canonical order and shown or hidden by
       * identity rather than by index.
       */
      void registerPages();
      void setPageShown(wxWindow *page, bool show);
      wxScrolledWindow *scrollPage();
      wxWindow *putInScrollPage(wxWindow *panel);

      struct PageEntry {
        wxWindow *win;
        wxString  title;
        bool      shown;
      };
      vector<PageEntry> p_pages;
      GromacsInputsPanel *p_gmxInputs;
      GromacsRunPanel *p_gmxRun;
      GromacsRunControl *p_gmxControl = 0;   // GROMACS Optimize/Dynamics: the shared run control
      wxWindow *p_verify;   // shown for a code with checks
      bool p_launchWanted;
      bool p_inputsWarned = false;  // the message area shows the missing-inputs warning
      bool p_checkedBuilt = false;  // Verify used the system as Prepare built it

      /** The panels the current model carries, set by initializeModel(). */
      vector<MDCompositeModel::GUIPanel> p_panelSet;

      bool p_isGromacs;

      /** Used to ignore events generated during initialization */
      bool p_ignoreCodeEventsFlag;

      FragmentSummary p_fragSummary;

      /** Ecce feedback/status area */
      WxFeedback *p_feedback;


};

#endif
