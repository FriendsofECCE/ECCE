/**
 * @file
 * @author Ken Swanson
 *
 *  Utility to allow registration functions for calculation servers.
 *  Supports adding/editing/deleting of registered Machine instances.
 *  Usually this is invoked from the Gateway, but can be invoked from
 *  the command line via "ecce -admin", which edits the site files instead
 *  of the user's own.
 *
 *  One machine at a time is edited in a tabbed frame.  What the form holds
 *  is tracked by a MachineConfigDraft (the CONFIG.<machine> keys, the
 *  Machines line and the queues) so that "unsaved" is a comparison with what
 *  was loaded, not a flag.
 */

#ifndef WXMACHINEREGISTER_HH
#define WXMACHINEREGISTER_HH

#include <deque>
#include <set>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
    using std::string;
    using std::vector;

#include "wx/frame.h"
#include "wx/msgdlg.h"
#include "wx/timer.h"

#include "tdat/MachineConfigDraft.H"
#include "tdat/RefMachine.H"
#include "dsm/AllocationProfiles.H"

#include "util/Preferences.H"

#include "SchedulerQuery.H"

#include "wxgui/ewxFrame.H"

class wxPanel;
class wxSpinCtrlDouble;
class wxListCtrl;
class wxListBox;
class wxHyperlinkCtrl;
class wxListEvent;
class wxCollapsiblePane;
class wxBitmapButton;
class wxRadioButton;
class wxStaticBitmap;
class wxNotebook;
class wxTimer;
class wxDialog;
class wxButton;
class wxCheckBox;
class wxTextCtrl;
class wxStaticText;
class ewxButton;
class ewxCheckBox;
class ewxChoice;
class ewxScrolledWindow;
class ewxSpinCtrl;
class ewxStaticText;
class ewxTextCtrl;
class FlowText;
class MachRegScript;

class SiteRequest;

class WxMachineRegister: public ewxFrame
{
    public:
        WxMachineRegister(wxWindow* parent, const bool admin = false);
        virtual ~WxMachineRegister();

        /// Select a machine in the list; asks about unsaved changes first.
        bool selectMachine(string refName);

        /// Open on a tab by name (machine, connection, codes, job, queues).
        bool showPage(const string& name);

    private:
        friend class MachRegScript;
        friend class AddCodeDialog;

        struct Row { string name, from; };

        //  One CONFIG key on the Connection tab: label, control, source tag
        //  and an undo button for the user's own value.
        enum CfgKind { CfgText, CfgShell, CfgCheck, CfgCheckYes, CfgTri };
        struct CfgRow {
            string key, label;
            CfgKind kind;
            wxWindow *ctrl;
            wxStaticText *tag, *name;
            wxWindow *undoBox;            // keeps the cell when undo is hidden
            wxBitmapButton *undo;
            bool gensubOnly;              // read by gensub, not by C++
            CfgRow() : kind(CfgText), ctrl(NULL), tag(NULL), name(NULL),
                       undoBox(NULL), undo(NULL), gensubOnly(false) {}
        };

        //  A block of text on the Job script tab: the inherited text shown
        //  read-only above, the user's own (replacing it) below.
        struct BlockRow {
            string id;                    // header, setup, wrapup
            string key;                   // the CONFIG key now shown
            wxStaticText *heading, *siteHead, *siteLabel, *yoursLabel, *tag;
            FlowText *note;
            wxTextCtrl *site, *user;
            wxCheckBox *none;
            wxButton *copy;
            wxWindow *undoBox;
            wxBitmapButton *undo;
            wxSizer *box;
            wxWindow *scroll;             // the tab's scrolled window
            wxSizer *row;                 // name, site line, controls
            bool builtin;                 // the box's hint is ECCE's built-in
            BlockRow() : heading(NULL), siteHead(NULL), siteLabel(NULL), yoursLabel(NULL),
                         tag(NULL), note(NULL), site(NULL), user(NULL),
                         none(NULL), copy(NULL), undoBox(NULL), undo(NULL),
                         box(NULL), scroll(NULL), row(NULL), builtin(false) {}
        };

        //  A one-line setting of the code selected on the Codes tab (program,
        //  files to remove): its key is the code's name plus `suffix`.
        struct CodeLine {
            string id, suffix;
            wxTextCtrl *ctrl;
            wxStaticText *name, *tag;
            wxWindow *undoBox;
            wxBitmapButton *undo;
            CodeLine() : ctrl(NULL), name(NULL), tag(NULL), undoBox(NULL),
                         undo(NULL) {}
        };

        //  Construction
        void createControls();
        wxWindow* createMachinePage(wxWindow* parent);
        wxWindow* createConnectionPage(wxWindow* parent);
        wxWindow* createCodesPage(wxWindow* parent);
        wxWindow* createJobScriptPage(wxWindow* parent);
        wxWindow* createQueuesPage(wxWindow* parent);
        ewxScrolledWindow* newPage(wxWindow* parent, wxSizer* sizer);
        void loadQueueManagerList();
        void addCfgRow(wxWindow* page, wxFlexGridSizer* grid, const string& key,
                       const string& label, CfgKind kind, const string& tip);
        void addHeading(wxWindow* page, wxSizer* sizer, const string& text);
        void addTabIntro(wxWindow* page, wxSizer* sizer, const string& text,
                         int inset = 0);
        FlowText* flowText(wxWindow* parent, const wxString& text,
                           int inset = 0);
        void fitMachineList();

        //  Event handlers
        void onClose(wxCloseEvent& event);
        void onListSelected(wxListEvent& event);
        void onFullNameText(wxCommandEvent& event);
        void onFieldChanged(wxCommandEvent& event);
        void onQueueChoice(wxCommandEvent& event);
        void onQueueApply(wxCommandEvent& event);
        void onQueueRemove(wxCommandEvent& event);
        void onQueueClear(wxCommandEvent& event);

        //  Allocation profiles of the selected machine (#541); the hook
        //  commands profile-set / profile-remove call the same two workers.
        void refreshProfiles();
        void onProfileAdd(wxCommandEvent& event);
        void onProfileEdit(wxCommandEvent& event);
        void onProfileDelete(wxCommandEvent& event);
        bool editProfileDialog(AllocationProfiles::Profile& p, bool isNew);
        bool storeProfile(const AllocationProfiles::Profile& p);
        bool dropProfile(const string& name);
        void onSave(wxCommandEvent& event);
        void onDelete(wxCommandEvent& event);
        void onNew(wxCommandEvent& event);
        void onCloseButton(wxCommandEvent& event);
        void onHelp(wxCommandEvent& event);
        static string helpRef(const string& version);

        //  The machine list
        void loadMachinesList();
        int findRow(const string& name) const;
        bool fromSite() const;

        //  Loading and showing a machine
        void loadMachine(const string& refName);
        void showNewMachine();
        MachineConfigDraft* newDraft(const string& refName) const;
        void draftToControls();
        void clearQueues();
        void loadQueues(const string& refName);
        void fillQueues();
        void showQueue(const string& name = "");
        void updateInfoBar(bool fit = false);
        bool slurmWithoutTL() const;
        string explain(const string& refName, string& err) const;
        CfgRow* cfgRow(const string& key);
        string cfgDefault(const CfgRow& r) const;
        string cfgHint(const CfgRow& r) const;
        string cfgCanon(const CfgRow& r, const string& raw) const;
        string cfgCtrlText(const CfgRow& r) const;
        void cfgToControl(const CfgRow& r);
        void cfgToControls();
        void cfgTags();
        void onCfgUndo(wxCommandEvent& event);
        void cfgUndo(const string& key);
        int undoCase(const string& key, bool cppOnly) const;
        string undoTip(int undoCase, const string& what) const;
        void undoKey(const string& key, bool revertOnly);
        void setAdvanced(bool on);
        void cfgTagInfo(const string& key, bool cppOnly,
                        MachineConfigDraft::Tag& tag, string& tip) const;
        void addBlock(wxWindow* page, wxSizer* sizer, const string& id,
                      const string& title, wxWindow* scroll = NULL,
                      int beside = 0);
        void relayout(const BlockRow& b);
        wxStaticText* addBoxHint(wxTextCtrl* t);
        void setBoxHint(wxTextCtrl* t, const string& text);
        void refreshHints();
        string blockExample(const BlockRow& b) const;
        string blockKey(const string& id) const;
        void addCodeLine(wxWindow* page, wxSizer* sizer, int beside,
                         const string& id, const string& label,
                         const string& suffix, const string& tip);
        CodeLine* codeLine(const string& id);
        string codeLineKey(const CodeLine& l) const;
        void codeLineToControl(CodeLine& l);
        void codeLinesToControls();
        void codeLinesTags();
        void codeLineUndo(const string& id);
        void syncCodeLines(MachineConfigDraft* draft);
        void fillCodeList();
        void sortCodeShown();
        void showCode();
        void selectCode(int index);
        bool selectCodeByName(const string& name);
        bool codeInUse(const string& name) const;
        void setCodeAdvanced(bool on);
        void trackFocus(wxTextCtrl* t);
        wxTextCtrl* insertTarget(string& where) const;
        bool insertWord(const string& word);
        BlockRow* block(const string& id);
        string headerKey() const;
        void blocksToControls();
        void blockToControl(BlockRow& b);
        void blocksTags();
        void syncBlocks(MachineConfigDraft* draft);
        void syncBlock(MachineConfigDraft* draft, const BlockRow& b);
        void blockCopySite(const string& id);
        void blockUndo(const string& id);
        void blockNone(const string& id);
        void blocksRetarget();
        void blocksCheckCsh();
        void editFile();
        void showWords();
        wxHyperlinkCtrl* wordsLink(wxWindow* page);
        string rawFileText() const;
        string rawFileCheck(const string& text, bool& errors) const;
        bool rawFileSave(const string& text, string& err);
        void rawFileClosed(bool saved);
        wxBitmapButton* makeUndo(wxWindow* page, wxWindow*& box);
        int jobsIndex() const;
        void jobsToRadios();
        void jobsLine();
        void jobsFromRadios();

        //  Tools that ask or simulate the scheduler (#212;
        //  WxMachineRegisterTools.C)
        void discoverQueues();
        void findProgram();
        string checkProgram();
        static string programCheckText(const string& code,
                                       const string& machine,
                                       const string& path,
                                       const SchedulerQuery::ProgramCheck& c,
                                       string& text);
        //  "Test job" (WxMachineRegisterTestJob.C)
        void testJob();
        void updateTestButton();
        void testTick();
        struct TestRun;
        void addCode();
        void addCodeToForm(const string& code, const string& path,
                           const string& modules);
        bool codeOffered(const string& name) const;
        void showProgramCheck(const string& text);
        string crestNeedsXtb() const;
        void browseProgram();
        void setupMlp();
        string defaultAccount() const;
        bool userPrefsDiffer() const;
        void saveDefaultAccount(const string& name);
        void addDiscovered(const vector<SchedulerQuery::Queue>& picked);
        void previewJobScript(const string& code = "");
        void testSubmission();
        SchedulerQuery::Connection connection();
        bool draftConfigText(string& text, string& err,
                             const string& extra = "");
        vector<string> codesWithPath();
        void showTool(wxDialog* dlg, const string& prefix);
        void toolClosed(const string& prefix);

        //  Dirty tracking
        void syncDraft();
        void syncKey(MachineConfigDraft* draft, const string& key,
                     const string& text, bool cppOnly = false);
        void syncCfg(MachineConfigDraft* draft, const CfgRow& r);
        void syncKeys(MachineConfigDraft* draft);
        void updateDirty();
        bool isDirty();
        bool hasMinimalInput();
        bool queueFormDiffers() const;
        MachineConfigDraft::QueueRow queueFormRow() const;
        void updateQueueButtons();
        int confirmUnsaved(const string& discardLabel);
        bool resolveUnsaved(const string& discardLabel);

        //  Queues
        bool applyQueueForm();
        string queueDefaultsError(const MachineConfigDraft::QueueRow& r) const;
        void removeQueue();

        //  Saving and deleting
        bool save();
        bool verifyInput();
        string collectSettings() const;
        bool writeConfig(const string& name, string& err);
        //  -admin on a -remote client: the central server's site settings.
        bool remoteAdmin() const;
        bool sendToServer(const SiteRequest& request, bool tell = true);
        string p_lastSiteReport;
        bool deleteMachine();
        string removalList(const string& refName) const;
        void redo(const string& refName);

        //  Dialogs; every one goes through ask()/displayMessage() so the
        //  test hook can answer them.
        int ask(const string& title, const string& message, const string& ext,
                long style, const string& yes, const string& no,
                const string& cancel);
        void displayMessage(const string& mesg);
        void notifyUpdate();

        //  Sizing (#187) and the locality note (#144)
        void growToFitSizer(bool fitWholeForm = false);
        wxSize maxClientSizeForDisplay();
        void keepOnScreen();
        bool windowsPrograms() const;
        void showProgramHelp();
        void refreshLocality();
        void updateFooter();
        vector<string> pendingSkeletons() const;
        string editedBase() const;
        void saveSettings(Preferences& prefs);
        void restoreSettings(Preferences& prefs);

        //  Test hook support
        wxWindow* field(const string& name) const;
        //  Test hook: the Advanced dialog, which is shown without a modal loop.
        bool rawDialogOpen() const { return p_rawDlg != NULL; }
        void reg(const string& name, wxWindow* w);

        wxNotebook          *p_book;
        wxListCtrl          *p_list;
        wxPanel             *p_info;
        vector<FlowText*>    p_flowTexts;   // wrapped to their page's width
        FlowText            *p_infoText;
        wxStaticText        *p_storeNote;   // names the files Save writes
        vector<string>      p_pendingSkel;  // codes Save adds empty blocks for
        FlowText            *p_jobNote;
        vector<CfgRow>       p_cfgRows;
        vector<BlockRow>     p_blocks;
        wxSizer             *p_condorGrid;
        FlowText            *p_excludeNote;
        wxWindow            *p_jobPage;
        wxTimer             *p_cshTimer;
        wxDialog            *p_wordsDlg;
        wxDialog            *p_rawDlg;     // Advanced: edit file
        wxDialog            *p_toolDlg;    // discover / preview / test
        ewxButton           *p_testBtn;
        wxTimer              p_testTimer;
        std::shared_ptr<TestRun> p_test;
        bool                 p_addBusy;    // Add code is asking the machine
        wxCheckBox          *p_jobsCheck[3];   // [1] interactive, [2] files only
        wxStaticText        *p_jobsTag, *p_jobsMode;
        wxStaticBitmap      *p_jobsIcon;
        wxWindow            *p_jobsUndoBox;
        wxBitmapButton      *p_jobsUndo;
        wxWindow            *p_cfgPage;
        wxPanel             *p_advanced;
        wxButton            *p_advBtn;
        FlowText            *p_localityText;
        ewxTextCtrl         *p_fullName, *p_refName, *p_vendor, *p_model,
                            *p_proc, *p_queueName;
        ewxSpinCtrl         *p_procs, *p_nodes, *p_qMinProcs, *p_qMaxProcs,
                            *p_qMaxMem, *p_qMinScratch, *p_qDefProcs,
                            *p_qDefMem, *p_qDefScratch;
    ewxTextCtrl* p_qRequest;
    ewxSpinCtrl* p_qMaxGpus;
    ewxTextCtrl* p_qGpuTypes;
    ewxTextCtrl* p_qGpuRequest;
        wxSpinCtrlDouble    *p_qMaxWall, *p_qDefWall;   // hours; stored as minutes
        ewxChoice           *p_qmgrChoice, *p_queueChoice;
        ewxCheckBox         *p_allocAccts;
        ewxButton           *p_queueApply, *p_queueRemoveButton,
                            *p_queueClearButton, *p_saveButton,
                            *p_deleteButton, *p_newButton, *p_closeButton,
                            *p_helpButton;
        vector<ewxTextCtrl*> p_codePaths;
        vector<string>       p_codeNames;
        vector<CodeLine>     p_codeLines;
        vector<std::pair<wxTextCtrl*, wxStaticText*> > p_hints;
        vector<int>          p_codeShown;   // list row -> p_codeNames index
        int                  p_codeSel;
        wxListBox           *p_codeList;
        wxCheckBox          *p_showHidden;   // #1049
        wxStaticText        *p_codeTitle;
        FlowText            *p_codeExample;
        ewxButton           *p_mlpSetup;
        FlowText            *p_codeCheck;
        string              p_codeCheckText;
        FlowText            *p_setupNote, *p_wrapupNote;
        std::set<string>     p_discovered;   // the scheduler's queues, last Discover
        ewxTextCtrl         *p_defAccount;     // per-user, in MachPrefs
        string               p_accountLoaded;
        //  The other per-user MachinePreferences fields of the Machine tab.
        ewxTextCtrl         *p_runDir, *p_scratchDir, *p_userName;
        string               p_runDirLoaded, p_scratchLoaded, p_userLoaded;
        wxListBox           *p_profileList;
        wxButton            *p_profileAdd, *p_profileEdit, *p_profileDelete;
        std::deque<int>      p_choices;   // test hook: answers to a list of paths
        wxWindow            *p_codePage;
        wxPanel             *p_codeAdvanced;
        wxButton            *p_codeAdvBtn;
        wxTextCtrl          *p_lastText;    // the box last typed in
        wxListCtrl          *p_wordsList;
        wxButton            *p_wordsInsert;
        wxStaticText        *p_wordsWhere;
        std::map<string, wxWindow*> p_fields;

        bool                 p_adminFlag;
        bool                 p_infoShown;
        bool                 p_inCtrlUpdate;
        bool                 p_inListUpdate;
        bool                 p_closing;
        string               p_autoRefName;
        string               p_loadedName;   // "" for a new machine
        string               p_loadedFrom;   // yours, site, server
        vector<Row>          p_rows;
        RefMachine          *p_slctRgstn;

        MachineConfigDraft  *p_draft;
        vector<MachineConfigDraft::QueueRow> p_queues;
        MachineConfigDraft::QueueRow p_queueFormBase;

        //  Test hook only; empty otherwise.
        std::deque<int>      p_answers;
        bool                 p_scripted;
        string               p_lastMessage;

};

#endif  // WXMACHINEREGISTER_HH
