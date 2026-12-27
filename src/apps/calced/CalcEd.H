#ifndef _CALCED_H_
#define _CALCED_H_

#include <map>
#include <vector>
#include <wx/timer.h>
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include "dsm/TGaussianBasisSet.H"
#include "dsm/BasisSteps.H"
using std::pair;
using std::vector;
  using std::string;

#include "wx/wx.h"
#include "wx/socket.h"

#include "util/JMSPublisher.H"
#include "util/EditListener.H"

#include "tdat/SpinMult.H"
#include "tdat/TRunType.H"
#include "tdat/TTheory.H"
#include "dsm/QstStructures.H"
#include "tdat/ESPConstraintModel.H"
#include "tdat/GeomConstraintModel.H"
#include "tdat/GeomConstraintUse.H"

#include "wxgui/WxFeedback.H"
#include "wxgui/FeedbackSaveHandler.H"
#include "wxgui/WxDavAuth.H"

#include "comm/RCommand.H"

#include "CalcEdGUI.H"
#include "InputVerifier.H"

#define wxID_THEORY_CHANGE 10998
#define wxID_RUNTYPE_CHANGE 10999

class EcceTool;
class Fragment;
class GUIValues;
class ICalculation;
class JCode;
class SFile;
class TGBSConfig;
class PartialCharge;

class CalcEdMessages;
class SetupArea;
class BasisPanel;
class CalcEd: public CalcEdGUI,
              public WxDavAuth,
              public JMSPublisher,
              public FeedbackSaveHandler,
              public EditListener
{
  DECLARE_CLASS( CalcEd )
  DECLARE_EVENT_TABLE()

  public:
    //  The quick-pick basis menu's item ids.  wxMSW carries a menu id in
    //  16 bits, so ids above 32767 never reach their handler there.
    static const int ID_BASIS_PICK0 = 30000;

    CalcEd( );
    CalcEd( wxWindow* parent, wxWindowID id = SYMBOL_CALCEDGUI_IDNAME,
            const wxString& caption = SYMBOL_CALCEDGUI_TITLE,
            const wxPoint& pos = SYMBOL_CALCEDGUI_POSITION,
            const wxSize& size = SYMBOL_CALCEDGUI_SIZE,
            long style = SYMBOL_CALCEDGUI_STYLE );
    ~CalcEd( );

    // As a tab of the Organizer's window (#983): select / retitle the tab,
    // give the windows back before the frame goes.
    bool Show(bool show = true) override;
    void Raise() override;
    void SetTitle(const wxString& title) override;
    bool Destroy() override;
    bool Layout() override;
    /// The menu bar, also while it is on the Organizer's window (a tab).
    wxMenuBar *GetMenuBar() const;
    /// The frame's sizer, also while it is in the tab's page.
    wxSizer *mainSizer() const;
    void layoutBoxes();
    // Parent for controls made after the window moved into a tab: a child
    // of the hidden frame would never show.
    wxWindow *clientParent();
    /// Hides wxWindow::FindWindow(long): the controls are in the tab's page.
    wxWindow *FindWindow(long id) const;

    bool Create( wxWindow* parent, wxWindowID id = SYMBOL_CALCEDGUI_IDNAME,
                 const wxString& caption = SYMBOL_CALCEDGUI_TITLE,
                 const wxPoint& pos = SYMBOL_CALCEDGUI_POSITION,
                 const wxSize& size = SYMBOL_CALCEDGUI_SIZE,
                 long style = SYMBOL_CALCEDGUI_STYLE );

    void setContext(const string& url, const string& codeName="");
    string getContext() const;
    void setEditStatus(WxFeedback::EditStatus status);
    /** The user changed something that is not saved. */
    bool hasUnsavedEdits() const;
    Fragment *getFrag() const;
    WxFeedback *getFeedback();
    ESPConstraintModel *getESPConstraintModel();
    string getCodeName() const;

    // FeedbackSaveHandler virtuals
    virtual void processSave();


    // EditListener virtuals
    virtual void processEditCompletion(const EditEvent& ee);

    // Event handlers
    virtual void OnButtonCalcedCodeClick( wxCommandEvent& event );
    virtual void OnToolClick(wxCommandEvent &event);
    virtual void OnCloseWindow( wxCloseEvent& event );
    virtual void OnSaveClick( wxCommandEvent& event );
    virtual void OnMenuCalcedSavePrefClick( wxCommandEvent& event );
    virtual void OnMenuCalcedRegenInputClick( wxCommandEvent& event );
    virtual void OnExitClick( wxCommandEvent& event );
    virtual void OnHelpClick( wxCommandEvent& event );
    virtual void OnMenuFeedbackClick( wxCommandEvent& event );
    virtual void OnTextctrlCalcedNameEnter( wxCommandEvent& event);
    virtual void OnComboboxCalcedChargeSelected( wxCommandEvent& event );
    virtual void OnComboboxCalcedChargeEnter( wxCommandEvent& event );
    virtual void OnComboboxCalcedSpinMultSelected( wxCommandEvent& event );
    virtual void OnComboboxCalcedSpinMultEnter( wxCommandEvent& event );
    virtual void OnCheckboxCalcedIrreducibleClick( wxCommandEvent& event );
    virtual void OnCheckboxCalcedUseSymmetryClick( wxCommandEvent& event );

    /** Read/write the "use symmetry" choice on the calculation. */
    bool getUseSymmetry() const;
    void setUseSymmetry(const bool& value);
    void storeUseSymmetry(const bool& value);
    bool useSymmetryBox() const;
    bool hasDetailsValues(const string& prefix = "ES.") const;
    //  Whether the current theory/run type has a details dialog with fields
    //  to show: a dialog reports its fields as ES.Theory.* / ES.Runtype.*
    //  values, so none means it would open empty (#676).
    bool theoryDetailsAvailable() const;
    bool runtypeDetailsAvailable() const;
    virtual void OnButtonCalcedBasisQuickClick( wxCommandEvent& event );
    virtual void OnChoiceCalcedTheorySelected( wxCommandEvent& event );
    virtual void OnChoiceCalcedRuntypeSelected( wxCommandEvent& event );
            void OnMenuCalcedBasisSetSelected( wxCommandEvent& event );
    virtual void OnCheckboxCalcedUseExponentsClick( wxCommandEvent& event );
    virtual void OnButtonCalcedTheoryClick( wxCommandEvent& event );
    virtual void OnButtonCalcedRuntypeClick( wxCommandEvent& event );
    virtual void OnButtonCalcedPartialClick( wxCommandEvent& event );
    virtual void OnButtonCalcedGuessDefaultClick( wxCommandEvent& event );
    virtual void OnButtonCalcedFinalEditClick( wxCommandEvent& event );
    virtual void OnButtonCalcedVerifyClick( wxCommandEvent& event );
    virtual void OnButtonCalcedLaunchClick( wxCommandEvent& event );

    // Calc/Project change message/event callbacks (MCB)
    void moveMCB(wxCommandEvent& event);
    void deleteMCB(wxCommandEvent& event);
    void basisMCB(wxCommandEvent& event);
    void codeMCB(wxCommandEvent& event);
    void detailsMCB(wxCommandEvent& event);
    void launchMCB(wxCommandEvent& event);
    void runtypeMCB(wxCommandEvent& event);
    void spinMCB(wxCommandEvent& event);
    void stateMCB(wxCommandEvent& event);
    void subjectMCB(wxCommandEvent& event);
    void theoryMCB(wxCommandEvent& event);
    void propertyMCB(wxCommandEvent& event);

    // Sub-dialogs need to be able to call this
    void enableSave(const bool& enable=true);

  protected:
    void CreateControls();
    void replaceBuilderButton();
    void replaceBasisSetButton();
    void fixBuilderButtonId();
    void createCodeButtons();
    void setCurrentCodeButton(const string& currentCode);

    void doSetContext(const string& codeName);
    void enableSaveForDefaults();
    void setContextTheoryRuntype();
    void freeContext();

    // getters for calc values persisted by the GUI
    wxString               getTheoryCategory() const;
    wxString               getTheoryName() const;
    TTheory                getTheory() const;
    wxString               getRuntypeName() const;
    bool                   getRuntypeNoSpherical() const;
    TRunType               getRuntype() const;
    int                    getOpenShells() const;
    bool                   getUseExpCoeff() const;
    bool                   getUseIrreducible() const;
    SpinMult::SpinMultEnum getSpinMult() const;

    // setters for calc values persisted by the GUI
    bool setTheory(const TTheory* value, const bool& overrideFlag);
    bool setRuntype(const TRunType& value);
    void setOpenShells(const int& value);
    void setUseExpCoeff(const bool& value);
    void setUseIrreducible(const bool& value);
    bool setSpinMult(const SpinMult::SpinMultEnum& value,
                     const bool& reportFlag);
    
    // parts of the GUI must be rebuilt based on GUI or calc properties
    void populateTheories();
    void populateRuntypes();
    void populateSpinMultiplicities();
    void populateSummaryFields();
    void populateSummaryField(const string& summaryType);

    void resetTheoryDetails();
    void resetRuntypeDetails();
    void resetMinorDetails();

    void restrictSpinByCharge(const bool& force=false);
    void restrictTheoriesBySpin(const bool& force=false);

    bool isValidCode(const JCode* code);
    bool isDetailsReady() const;
    bool theoryNeedsBasis() const;
    void theoryMethodChanged();
    bool isReady() const;
    bool requiresMissingCell() const;
    enum { BOX_NONE, BOX_CHEMSYS, BOX_BASIS };
    std::string notReadyReason(int *box = 0) const;
    void markBlockingBox(int box, const std::string& why);
    void updateNotes();
    bool wrapNotes();
    void growForNotes();
    bool isGbsValid();

    // refresh & enable/disable & show/hide indicated field sets
    void updateAllFields();
    void refit();
    void revealSettingsWhenShown(int tries);
    // A change that updates several field sets: one refit and one repaint
    // at the end, not a resized, half-drawn window per set (MSW).
    struct UpdateHold;
    void updateChemSysFields();
    void updateBasisSetFields();
    void updateDetailsFields();
    
    // refresh indicated field values
    void refreshAllFields();
    void refreshChemSysFields();
    void refreshChemSysThumb();
    //  Ask the thumbnail renderer for a picture of this calculation's
    //  structure, once: a calculation stored by anything but the Builder
    //  (docking set-up, an import) has none, and the box showed the plain
    //  icon with no structure in it (#1421).
    void requestChemSysThumb();
    //  "stored=<yes|no|empty> shown=<thumbnail|icon> size=<w>x<h> ink=<n>":
    //  what the Chemical System box draws, for the check that it is a picture
    //  of the structure and not a blank square (#1421).
    std::string chemSysThumbInfo();
    void refreshBasisSetFields();
    void refreshDetailsFields();

    // enable/disable indicated field sets
    void enableAllFields();
    void enableChemSysFields();
    void enableBasisSetFields();
    void enableDetailsFields();
    void enableLaunch();
    void enableGeomConstraints();

    // show/hide indicated field sets
    void showAllFields();
    void showChemSysFields();
    bool usesChargeAndSpin() const;
    void showBasisSetFields();
    void showDetailsFields();
    void showGeomEditor();
    std::string p_notReadyWhy;
    wxString p_notesText;
    int p_notesWidth = -1;          // width the shown note is wrapped to
    bool p_notesGrowing = false;    // growForNotes() is already queued
    std::string p_testNote;         // extra note text (script command notetext)
    void refreshOrbitalGuess();
    bool deckNamesOrbitalGuess();
    void showPartialEditor();

    void makeRuntypeNoSphericalConsistent();
    void urlChangeNotify(const string& topic) const;
    void publishVinaBox() const;
    bool generateInput(const bool& paramFlag);
    bool p_keepHandInput = false;   // set by doSave: leave the input alone
    bool p_regenConfirmed = false;  // Regenerate already asked about edits
    bool regenerateConfirmed();

    wxWindowID doClose(const bool& allowCancel=true);
    void doSave();
    void doTheoryChange();
    void doRuntypeChange();

    void saveSettings();
    void restoreSettings();
    /// The constraints are edited in the Builder (#306); the editor only
    /// reports how many the structure has and opens the Builder for them.
    void refreshConstraintCount();
    string constraintNote() const;
    /// What this code's input does with them for the chosen run type.
    GeomConstraintUse constraintUse() const;
    bool constraintsUsed() const;
    void updateESPModel();
    void clearESPModel();

    void startApp(int id, int force, const string& url) const;
    void startApp(const string& app, int force, const string& url) const;
    
    vector<string> buildTheoryRuntypeArgs(const bool& isTheory) const;
    void getOrbitalParams(int &electrons, int &spin, int &frozenOrbs,
                       int &occupiedOrbs, int &virtualOrbs,
                       int &normalModes) const;
    unsigned long getCoreElectrons(const unsigned long atomicNumber) const;

    // wxPython IPC functions
    void startTheoryApp(const bool& localInitFlag);
    void startRuntypeApp(const bool& localInitFlag);
    void OnTheoryIPC(wxSocketEvent& event);
    void OnRuntypeIPC(wxSocketEvent& event);
    void processTheoryInput(const char* databuf);
    void processRuntypeInput(const char* databuf);
    void closeTheoryApp(const bool& sendTerm);
    /// Test hook ECCE_CALCED_SCRIPT (CalcEdScript.C).
    void runCalcEdScript(const string& file);
    void closeRuntypeApp(const bool& sendTerm);

    // input file generation, aka InputController
    /** Opt=QST2/QST3 structures next to the .frag (#419). */
    void setMatchTooltip();

    // Transition-state source of the structure (#419): reactant, product and
    // TS guess are other calculations of the project.
    void createTsControls();
    void loadTsKeys();
    void syncTsKeys();
    void refreshTsBox();
    bool symmetryMustBreak() const;
    void applyNoSymmetryRule();
    string tsMappingText();
    void matchTsStructures(bool neb);
    void tsKeepChanged(bool keep);
    TsLevel tsOwnLevel() const;
    bool tsLevelsDiffer() const;
    vector<string> tsWarnings() const;
    void tsSourceChanged(bool other);
    void tsPicked(int role, int sel);
    void showTsMapping();
    bool tsRuntypeSelected() const;
    bool input_controller(const bool& saveParamFlag, const bool& useExpCoeff,
                          string& message);

    /**
     * Read the stored input file, run the checker over it, and set the
     * lamp (GitHub #148).
     *
     * @param findings  filled in, when the caller wants to show them
     * @return false if the checker could not be run, which leaves the
     *         lamp BLANK rather than green: a light that cannot tell
     *         the difference between "checked and fine" and "not
     *         checked" is worse than no light, because it is the first
     *         one the user will believe.
     */
    bool verifyInput(vector<VerifyFinding>* findings = 0);

    /** A Vina deck whose search box holds almost no receptor (#1423): the
     *  checker script is given no coordinates, so this is judged here. */
    void addVinaBoxFinding(const string& deck, vector<VerifyFinding>& findings);
    void addVinaBoxSizeFinding(const string& deck, vector<VerifyFinding>& findings);
    void addVinaPrepFinding(const string& deck, vector<VerifyFinding>& findings);
    void addVinaDuplicateFinding(const string& deck, vector<VerifyFinding>& findings);

    /** Set the lamp, or clear it when `checked` is false. */
    void setVerifyLight(bool checked, VerifyFinding::Level level,
                        const string& tip);

    /**
     * The structure can change out from under an already-open CalcEd --
     * edited in the Builder viewer while this window stays open on the
     * same calculation (#GitHub, reported live 2026-09-27).  doSave()
     * only regenerates the deck when ITS OWN fields are marked
     * MODIFIED, which a purely-external structure edit never sets, so
     * the stale deck was what got launched.
     *
     * Call this at every point that is about to hand the deck to
     * something else (Launch, switching to another EcceTool).  It asks
     * the calculation directly (ICalculation::isFragmentNew(), a real
     * WebDAV timestamp comparison) rather than trusting this window's
     * own edit-status bookkeeping, and regenerates when the structure
     * is newer than the input file.
     *
     * If the current input file is a Final Edit hand edit, regenerating
     * would silently destroy it, so this asks first (Yes = regenerate
     * and lose the hand edit / No = launch the hand-edited file as is /
     * Cancel = do nothing).
     *
     * @return false only on Cancel -- the caller must not proceed
     *         (launch, tool switch) when this returns false.
     */
    bool regenerateIfStructureChanged();

  public:
    // The combined Set-up tab's detail area (Normal layout, #983): made in
    // the tab's right pane, gone when the editor leaves the tab.
    void makeSetupArea(wxWindow *area);
    SetupArea *setupArea() const { return p_setupArea; }
    // What a details dialog sends, delivered in-process by an embedded one.
    void detailsInput(bool theory, const char *line);
    // The deck the current, unsaved settings would give; the calculation
    // is not written (DeckWriter dryRun).
    bool previewDeck(string& deck, string& error);
    // Test hook "setup ..." on the active Set-up tab.
    wxString setupCommand(const wxString& arg);
    // Test hook "watch start" / "watch" (both script hooks answer it):
    // what a user sees change in the Theory/Runtype controls and the
    // preview note while details open.
    std::string watchCommand(const std::string& arg);

    // The basis panel of the Set-up tab (BasisPanel): the elements of the
    // chemical system, the current assignment (one line per element when
    // mixed), Use for all atoms (assigns and saves), and the Basis Set Tool.
    vector<string> systemElements() const;
    vector<string> basisAssignmentLines() const;
    // The configuration the contraction editor changes in place, and the
    // step that carries such a change to the saved calculation.
    TGBSConfig *basisConfig() const { return p_basis; }
    string basisCodeName() const;
    void basisEdited();
    bool useBasisForAll(const string& name, TGaussianBasisSet::GBSType type,
                        string& message);
    // Per-element assignment on the Basis Set Tool's GBSAssign: an orbital
    // set replaces the elements' sets, an ECP or fitting set is added to
    // them.  Empty elements = the whole system.  Saves when complete.
    bool assignBasis(const string& name, TGaussianBasisSet::GBSType type,
                     const vector<string>& elements, string& message);
    // Several assignments applied to one configuration and checked for
    // completeness once, so "O def2-TZVP, H def2-SVP" is a single step.
    // A target is an element symbol or an atom name (H2); an atom name
    // makes the configuration per-atom, the element's group stays as the
    // default for the other atoms of that element.
    using BasisStep = BasisSteps::Step;
    bool assignBasisSteps(const vector<BasisStep>& steps, string& message);
    // Takes the ECP (kind 1), the fitting sets (2) or the augmenting sets
    // (3) off the named elements or atoms (none: all) and saves, as an
    // assignment does.  False with the reason in `message` when there is
    // nothing of that kind to remove.
    bool removeBasisKind(int kind, const vector<string>& targets,
                         string& message);
    // Back to no basis set at all; saves.
    bool clearBasis(string& message);
    // The names of the atoms (H1, O1, ...) a per-atom assignment can use.
    vector<string> atomNames() const;
    // Tight or diffuse functions appended to one shell of an element's
    // orbital set (the Basis Set Tool's Tight/Diffuse columns).
    bool appendFunctions(bool tight, const string& element, int shell,
                         int count, string& message);
    // Whether the code and theory use fitting sets; if not, why not.
    bool fittingUsed(string& reason);
    // The ECP that goes with an orbital set (#122) and which of the elements
    // it covers; "" when there is none or it covers none of them.
    string matchingEcp(const string& basis, const vector<string>& elements,
                       vector<string>& covered);
    // The basis panel in the Set-up tab, a window moved to tabs first;
    // false without tabs.
    bool showBasisPanel();
    // An editor in a window has no Set-up tab: the same panel in a frame of
    // its own, one per editor.
    bool showBasisFrame();
    wxString basisFrameCommand(const wxString& rest);
    wxString basisCommand(BasisPanel *bp, const wxString& rest);
    /// Shows a new or changed basis set in the panel, wherever it is.
    void basisChanged();
    // The Launch panel in the Set-up tab (saves first, as the Launch...
    // button does); without one, the Launcher tool for this calculation.
    void showLaunchPanel();

    // The window owns its dispatcher (#983) and deletes it with itself.
    void setMessages(CalcEdMessages *msgs) { p_msgs = msgs; }
    CalcEdMessages *messages() const { return p_msgs; }

  private:
    friend class CalcEdMessages;
    friend class SetupArea;
    friend class BasisPanel;
    SetupArea *p_setupArea = nullptr;
    wxTimer *p_watchTimer = nullptr;   // deleted with the window
    std::map<std::string, int> p_watchLast, p_watchOff, p_watchOn;
    std::vector<std::string> p_watchNotes;
    CalcEdMessages *p_msgs = nullptr;
    void runTestCommand(const string& line);

    //  ECCE_TEST_CALCED: keep the generator's working files, as Shift+Save
    //  does, and remember where they went.
    bool   p_testKeepParams = false;
    string p_keptGeneratorDir;
    /** Set during a Save: names each slow step for the progress dialog. */
    std::function<void(const string&)> p_saveStage;

    WxFeedback *p_feedback;
    EcceTool   *p_builderTool;
    std::map<std::string, long> p_thumbAsked;   // calculation -> when the renderer was asked
    // The "Results" box under the buttons once the job is submitted: the
    // Viewer icon, and Terminate (job live) or Duplicate and Reset (ended).
    wxStaticBoxSizer *p_resultsRow = nullptr;
    wxButton *p_terminateBtn = nullptr;
    wxButton *p_duplicateBtn = nullptr;
    wxButton *p_rerunBtn = nullptr;
    void showOutput();
    void updateResultsBox();
    // terminate | duplicate | duplicate-last | duplicate-orbitals | rerun,
    // run by the Organizer; answer "yes"/"cancel" or "" to ask.
    string resultsAction(const string& action, const string& answer);
    EcceTool   *p_basisSetTool;
    wxFrame    *p_basisFrame = nullptr;
    BasisPanel *p_basisFramePanel = nullptr;

    string                  p_codeName;
    const JCode            *p_code;
    SpinMult::SpinMultEnum  p_spinMult;
    GUIValues              *p_GUIValues;

    ICalculation *p_iCalc;
    Fragment     *p_frag;
    // The set last chosen for all atoms: elements without a set of their own
    // fall back to it.
    string                 p_allSetName;
    TGaussianBasisSet::GBSType p_allSetType = TGaussianBasisSet::UnknownGBSType;
    bool commitBasis(TGBSConfig *config);
    Fragment     *p_fullFrag;
    bool          p_lostGroupTold = false;
    void expandFragment();

    TGBSConfig *p_basis;

    TTheory  p_lastTheory;
    TRunType p_lastRuntype;

    /** how many geometry constraints the calculation holds. */
    int p_constraintCount;
    /** of those, the ones that are not a scan, and each scan as text. */
    int p_fixedCount = 0;
    int p_kindCounts[4] = {0, 0, 0, 0};  ///< fixed, bond, angle, torsion
    vector<string> p_scanTexts;

    /** the partial charge dialog. */
    PartialCharge   *p_partialCharge;

    ESPConstraintModel *p_ESPCnstrnt;

    string p_context;
    bool   p_startUp;
    /** MODIFIED was set by opening the calculation, not by an edit. */
    bool   p_markedOnOpen = false;
    int    p_holdDepth = 0;
    bool   p_refitPending = false;
    bool   p_revealSettings = true; // next refit scrolls Settings into view

    /**
     * True once Final Edit has written a hand-edited deck back to DAV
     * (processEditCompletion()), and cleared again the next time
     * generateInput() writes a fresh, editor-generated deck.  Tracks
     * whether the CURRENT input file on disk is a hand edit that
     * regenerateIfStructureChanged() must not silently overwrite.
     */
    bool   p_handEdited;

    /**
     * True when the last generateInput() ran the generator and it failed:
     * the settings describe a deck that cannot be written, and any deck
     * on DAV (if there is one at all) is an older one.  Feeds the Verify
     * lamp/dialog (#148) as a BAD finding -- it does NOT gate Launch or
     * Final Edit (Andy, 2026-09-29: Verify is what should flag a bad
     * deck; Launch should let people do what they want with it).
     */
    bool   p_inputGenFailed;

    /** The generator's own diagnostic, cleaned of shell/session noise,
     *  from the last failed generateInput().  Empty when the last
     *  attempt succeeded or none has run yet. */
    string p_inputGenError;

    /** "ai.<code> warning [anchor]: message" lines from the last
     *  SUCCESSFUL generation, as (anchor, message).  The deck was
     *  written; Verify shows these, anchored on the first deck line
     *  containing the anchor.  Cleared on every generation. */
    vector<pair<string, string> > p_inputGenWarnings;
    /** The generator's facts about the last input file: the code's name on
        the first line, so that another code chosen since hides them. */
    string p_inputFacts;
    /** Its recommendations, in the same form; shown in the details dialogs. */
    string p_inputHints;

    /** What the QST structure mapping did, from the last generation; empty
     *  for any other run type. */
    string p_qstStatus;
    string p_qstDetail;
    string p_qstTable;

    /** Structure from other calculations (TS Search button) and the picks,
     *  as URLs; p_tsUrls/p_tsNames list the choices after "(none)". */
    bool   p_tsSource = false;
    bool   p_noSymKnown = false;
    bool   p_noSymWas = false;
    string p_tsPick[3];
    /** "Keep my numbering": the matching never changes the atom order. */
    bool   p_tsKeepOrder = false;
    /** Levels of the picked reactant/product calculations and the straight
     *  path check (#468); recomputed when a pick changes. */
    TsLevel p_tsPickLevel[2];
    string p_tsPathWarning;
    vector<string> p_tsUrls;
    vector<string> p_tsNames;
    wxButton       *p_tsSearchBtn = 0;
    wxChoice       *p_tsChoice[3] = {0, 0, 0};
    wxPanel        *p_tsPanel = 0;
    wxCheckBox     *p_tsKeep = 0;
    wxStaticText   *p_tsLine = 0;
    wxStaticText   *p_tsNote = 0;

    /** Persist/restore p_inputGenWarnings as a DAV property on the
     *  calculation, so the lamp describes the deck on the server and
     *  not just this session.  Store never writes to a calculation
     *  that is read-only. */
    void writeVinaAutoNote() const;
    void writeHints() const;
    void storeInputGenWarnings();
    void loadInputGenWarnings();

    /**
     * Whether this calculation has an input file at all, as of the last
     * time verifyInput() checked (context open, a generation attempt,
     * a hand edit).  Launch needs a deck to submit -- this is cheaper
     * than a DAV fetch on every enableLaunch(), which runs on nearly
     * every edit.
     */
    bool   p_hasInputFile;

    const static char* p_BASIS_QUICK_PICKS[];
    /// The quick menu's entries for the current code (see CalcEd.C).
    vector<string> quickPicks() const;
    /// A code with a basisSetDefault (ECCE-QM) starts with that basis.
    void applyDefaultBasis();
    /// Message naming the elements the chosen basis does not cover, for a
    /// code that only uses the quick picks; empty when it covers everything.
    string uncoveredElementsMessage() const;
    /// Message naming the elements the chosen basis needs a core potential
    /// for (ECCE-QM); call before makeConsistent() drops the ECP.
    string ecpElementsMessage() const;

    // wxPython IPC for theory dialog
    int               p_theoryPid;
    string            p_theoryInFilePath;
    SFile            *p_theoryOutFile;
    wxDatagramSocket *p_theoryInSocket;
    unsigned short    p_theoryInPort;
    bool              p_theoryInFlag;
    bool              p_theoryHoldFlag;
    bool              p_theoryInitFlag;

    // wxPython IPC for runtype dialog
    int               p_runtypePid;
    string            p_runtypeInFilePath;
    SFile            *p_runtypeOutFile;
    // The Vina note's file, beside the restore file: kept after that file is
    // deleted at #INITIALIZED, since the dialog polls it while it is open.
    string            p_runtypeNotePath;
    string            p_theoryHintsPath;
    string            p_runtypeHintsPath;
    wxDatagramSocket *p_runtypeInSocket;
    unsigned short    p_runtypeInPort;
    bool              p_runtypeInFlag;
    bool              p_runtypeHoldFlag;
    bool              p_runtypeInitFlag;
    // The user changed a runtype detail since the dialog's defaults came.
    bool              p_runtypeEdited = false;
};

#endif // _CALCED_H_
