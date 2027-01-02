#ifndef _BUILDER_H_
#define _BUILDER_H_

namespace PocketFinder { struct Result; }
namespace raytrace { struct Options; }
class RefineProcess;
#include <functional>
#include <deque>
#include <map>
#include <memory>
  using std::map;
#include <set>
  using std::set;
#include <vector>
  using std::vector;

#include <wx/spinctrl.h> // for wxSpinEvent
#include <wx/listctrl.h> // for wxListEvent
#include <wx/tglbtn.h>
#include <wx/bmpbuttn.h>
#include <wx/artprov.h>
#include <wx/wupdlock.h>
#include "inv/SbLinear.H"
#include "inv/draggers/SoDragger.H"
#include "inv/nodes/SoEventCallback.H" 

#include <wx/aui/aui.h>
#include <wx/aui/floatpane.h>
#include "EwxAuiCompat.H"

#include "util/CancelException.H"
#include "util/CommandManager.H"
#include "viz/PointGroupKeeper.H"
#include "util/Event.H"
  using ecce::Event;
#include "util/JMSMessage.H"
#include "util/JMSPublisher.H"
#include "util/Listener.H"
  using ecce::Listener;

#include "wxgui/FeedbackSaveHandler.H"
#include "wxgui/WxDavAuth.H"
#include "wxgui/ewxBitmap.H"
#include "wxgui/ewxWindowUtils.H"
#include "wxgui/ewxSlider.H"
#include "wxgui/WxCalcImportClient.H"

#include "wxviz/MouseEventListener.H"
#include "wxviz/MotionListener.H"
#include "wxviz/WxVizTool.H"
#include "wxviz/WxVizToolFW.H"
#include "wxgui/ewxWindowUtils.H"
#include "wxgui/ToolTabs.H"

#include "BuilderGUI.H"

class ICalculation;
class GUIValues;
class ewxLogTextCtrl;
class ClipPlanePanel;
class AtomMeasureAngle;
class AtomMeasureDist;
class AtomMeasureTorsion;
class ChemistryTask;
class ContextHistory;
class GeomConstraintModel;
class GeomConstraintUse;
class GeomConstraintsPanel;
class FragmentsPanel;
class TearableContent;
class ContextPanel;
class ewxButton;
class ewxBitmapButton;
class ewxTextCtrl;
class Fragment;
class IPropCalculation;
class Job;
class MiniPerTab;
class MoPanel;
class PropertyIndexPanel;
class PropertyPanel;
#include "tdat/IonStarts.H"
#include "tdat/Rotamers.H"

class SFile;
class SGContainer;
class SGContainerManager;
class SGViewer;
class SceneScript;
struct ScriptState;
class StructLib;
class ViewerEvtHandler;
class wxToolBarToolBase;

//  wxMSW paints every intermediate state of a pane change (a column built
//  pane by pane, each new pane drawn where it was before AUI placed it);
//  this holds the frame's redraws until the change is complete, then paints
//  every child (a thaw only invalidates, and the scrolled tool panes kept
//  the pixels of their old layout).  GTK draws once per idle anyway, so it is
//  a no-op there.
class BuilderMessages;
class BuilderRedrawHold
{
  public:
    explicit BuilderRedrawHold(wxWindow *frame);
    ~BuilderRedrawHold();
  private:
    wxWindow *p_frame;
};

//  Floating panels are ordinary windows: wxAUI's default floating frame is
//  always-on-top of the Builder (FLOAT_ON_PARENT) and hides it from the
//  taskbar, which buries the viewer behind a floated MO Diagram (#895).
//  On GTK the frame is a wxMiniFrame, transient for the Builder regardless
//  of style, so that link is cut as well.
class BuilderAuiManager : public wxAuiManager
{
public:
  wxAuiFloatingFrame* CreateFloatingFrame(wxWindow* parent,
                                          const wxAuiPaneInfo& p) override
  {
    // In a tab the managed window is the page, which is deleted on Open in
    // Window and would take the floating frame and its panel with it.
    if (p_floatParent) parent = p_floatParent;
    wxAuiFloatingFrame *f =
        new wxAuiFloatingFrame(parent, this, p, wxID_ANY,
                               wxRESIZE_BORDER | wxSYSTEM_MENU |
                               wxCAPTION | wxCLIP_CHILDREN);
    ewxWindowUtils::detachFromParent(f);
    ToolTabs::secondaryOpened(f, parent);
    return f;
  }

  //  A pane docked into the Properties column goes below the list, also
  //  when dropped on the list's top edge or onto the hidden tab strip.
  bool ProcessDockResult(wxAuiPaneInfo& target,
                         const wxAuiPaneInfo& newPos) override;

  //  A floating panel docks without Ctrl only on the right; on the top,
  //  left and bottom it only moves, and docks there with Ctrl held (#1215).
  //  wxAUI itself never docks while Ctrl is down, hence this override.
  bool CanDockPanel(const wxAuiPaneInfo& p) override
  {
    return p.IsToolbar() ? wxAuiManager::CanDockPanel(p)
                         : !wxGetKeyState(WXK_ALT);
  }
  //  The preview is hidden where the drop would not dock.
  void ShowHint(const wxRect& rect) override;

  //  A pane's own side (the Log's is the bottom in the one-column
  //  layouts) also docks without Ctrl, or a pane moved away could not go
  //  back (#1579).
  void setHomeSide(const wxString& name, int dir) { p_homeSide[name] = dir; }

  //  Test hook: the drop of floating pane <name> on side <dir> (a
  //  wxAUI_DOCK_*) with Ctrl <ctrl>, as a mouse drop would leave it.
  //  Returns true when the pane docked.
  bool simulateDrop(const wxString& name, int dir, bool ctrl);

  static void keepIndexOnTop(wxAuiManager& mgr);

  void setFloatParent(wxWindow *w) { p_floatParent = w; }

  // In a tab (#983) the managed window is the tab's page, but panels made
  // later still have the hidden frame as parent: they move to the page.
  void Update()
  {
    wxWindow *w = GetManagedWindow();
    wxAuiPaneInfoArray& panes = GetAllPanes();
    for (size_t i = 0; w && i < panes.GetCount(); i++) {
      wxWindow *pw = panes[i].window;
      wxWindow *parent = pw ? pw->GetParent() : 0;
      if (parent && parent != w && !parent->IsKindOf(
              CLASSINFO(wxAuiFloatingFrame)))
        pw->Reparent(w);
    }
    //  Update() shows the window of every docked pane, a folded one too,
    //  and draws the panes it moved at once (wxWindow::Update), before GTK
    //  has placed anything: a folded panel was drawn over the viewer where
    //  it last had room and the folded Log at the frame's corner (#1576).
    //  Nothing is drawn until the folded windows are hidden again.
#ifndef __WXMSW__
    std::unique_ptr<ewxDrawHold> hold(w ? new ewxDrawHold(w) : 0);
#endif
    wxAuiManager::Update();
    if (p_afterUpdate) p_afterUpdate();
  }

  void setAfterUpdate(std::function<void()> f) { p_afterUpdate = f; }

private:
  wxWindow *p_floatParent = 0;
  std::function<void()> p_afterUpdate;
  int p_ctrlOverride = -1;   // simulated Ctrl state in the test hook
  bool ctrlHeld() const
  { return p_ctrlOverride >= 0 ? p_ctrlOverride != 0 : wxGetKeyState(WXK_CONTROL); }
  std::map<wxString, int> p_homeSide;
  bool docksWithoutCtrl(const wxString& name, int dir) const
  {
    std::map<wxString, int>::const_iterator h = p_homeSide.find(name);
    return dir == wxAUI_DOCK_RIGHT || (h != p_homeSide.end() && h->second == dir);
  }
  int dragSideAtMouse(wxString *dragged = 0);
};

class Builder: public BuilderGUI,
               public WxDavAuth,
               public JMSPublisher,
               public WxVizToolFW,
               public Listener,
               public MouseEventListener,
               public WxVizTool,
               public FeedbackSaveHandler,
               public MotionListener,
               public WxCalcImportClient
{    
    DECLARE_CLASS( Builder)
    DECLARE_EVENT_TABLE()

   public:
      // The Builder has been put in a tab: its tool column fits the tab.
      void tabOpened();
    //  The Builder a window is in.  Hosted as a tab (#983) its windows sit
    //  in the tab page under the Organizer's frame, so neither GetParent()
    //  nor wxGetTopLevelParent() reaches it.
    static Builder *containing(const wxWindow *w);

    enum WIDGET_ID {
      ID_TOOLMENU_ITEM = 3000,
      ID_TOOLBARMENU_ITEM = 3100,
      ID_CONTEXT_HISTORY_BASE = 3200,
      ID_PROPERTY_MENU_BASE = 3300,
      ID_TEXTCTRL_CMD = 3400,
      ID_SHOW_CMD,
      ID_MODE_TOOLBAR,
      ID_FILE_TOOLBAR,
      ID_STYLE_TOOLBAR,
      ID_VIEW_TOOLBAR,
      ID_MEASURE_TOOLBAR,
      ID_DRAGGER_TOOLBAR,
      ID_DOCK_FLOATING_PANELS,
      ID_GEOM_CONSTRAINTS,
      ID_ADD_DUMMY,
      ID_ADD_SMILES,
      ID_DIFFRACTION,
      ID_REPLACE_GROUP,
      ID_CUT_CLUSTER,
      ID_SOLVATE,
      ID_ROTAMERS,
      ID_WATER_SHELL,
      ID_ION_LIGANDS,
      ID_ION_SITES,
      ID_VINA_BOX,
      ID_FIND_POCKETS,
      ID_RECEPTOR_SURFACE,
      ID_SURF_T0, ID_SURF_T25, ID_SURF_T60, ID_SURF_T80,
      ID_SURF_C_ELEMENT, ID_SURF_C_RESIDUE, ID_SURF_C_POCKET, ID_SURF_HILITE,
      ID_VIEW_TOGGLE_COLUMN,
      ID_VIEW_RESET_LAYOUT,
      ID_VIEW_LOG_HOME,
      ID_VIEW_PANELS_CLASSIC,
      ID_VIEW_PANELS_STACKED,
      ID_VIEW_PANELS_ACCORDION,
      ID_VIEW_PANELS_DETAIL,
    
      ID_MODE_SELECT,
      ID_MODE_ROTATE,
      ID_MODE_TRANSLATE,
      ID_MODE_ZOOM,
      ID_MODE_ATOM,
      ID_MODE_BOND,
      ID_MODE_STRUCTLIB,
      ID_MODE_SHAPE,
      ID_MODE_ELEMENT_LIST,
    
      ID_TOOL_GOHOME,
      ID_TOOL_RESETVIEW,
      ID_TOOL_SETHOME,
      ID_TOOL_STYLE,
      ID_TOOL_TRANSLATEM,
    
      ID_ROT_X,
      ID_ROT_Y,
      ID_ROT_Z,
    
      ID_CHOICE_VIEWER,

      // Ctrl+X/C/V/Z as accelerators (editShortcut)
      ID_ACCEL_CUT,
      ID_ACCEL_COPY,
      ID_ACCEL_PASTE,
      ID_ACCEL_UNDO,
      // the bare Delete key (deleteKey); Edit > Delete Selection is wxID_DELETE
      ID_ACCEL_DELETE,
      // Ctrl+A (selectAllKey); Edit > Select All is wxID_SELECTALL
      ID_ACCEL_SELECTALL,
      // Ctrl+S: Save, or Save As when there is nothing to save into
      ID_ACCEL_SAVE,
      ID_SURFACE_MENU_BASE = 3500,
      ID_DIFFRACTION_ENTRY = 3600
    };

    const static string NAME_TOOL_CONTEXT;
    const static string NAME_TOOL_BUILD;
    const static string NAME_TOOL_COORDINATES;
    const static string NAME_TOOL_SELECTION;
    const static string NAME_TOOL_ATOM_TABLE;
    const static string NAME_TOOL_RESIDUE_TABLE;
    const static string NAME_TOOL_SYMMETRY;
    const static string NAME_TOOL_DNA_BUILDER;
    const static string NAME_TOOL_PEPTIDE_BUILDER;
    const static string NAME_TOOL_LOG;
    const static string NAME_TOOL_COMMAND_LINE;
    const static string NAME_TOOL_STRUCTLIB;
    const static string NAME_TOOL_PBC;
    const static string NAME_TOOL_LAYER;
    const static string NAME_TOOL_POLYMER;
    const static string NAME_TOOL_SLICER;
    const static string NAME_TOOL_CONSTRAINTS;
    const static string NAME_TOOL_FRAGMENTS;

    const static string NAME_TOOLBAR_FILE;
    const static string NAME_TOOLBAR_MODE;
    const static string NAME_TOOLBAR_VIEW;
    const static string NAME_TOOLBAR_STYLE;
    const static string NAME_TOOLBAR_MANIPULATOR;
    const static string NAME_TOOLBAR_MEASURE;

    const static string NAME_MODE_SELECT;
    const static string NAME_MODE_ROTATE;
    const static string NAME_MODE_TRANSLATE;
    const static string NAME_MODE_ZOOM;
    const static string NAME_MODE_ATOM;
    const static string NAME_MODE_BOND;
    const static string NAME_MODE_STRUCTLIB;
    const static string NAME_MODE_SHAPE;
    const static string s_modeText[];

    const static string NAME_COLUMN_TABS;
    const static string NAME_PROPERTY_INDEX;
    const static string NAME_COLUMN_TOGGLE;

    //  List + detail: dock proportions of the list and of the panel below
    //  it.  Equal shares give the list about 8 rows at 720 pixels; the sash between
    //  them moves it, and the saved layout keeps the result.
    static const int INDEX_PROPORTION = 100;
    static const int DETAIL_PROPORTION = 100;
    //  The open panel takes all the height the list does not need for its
    //  rows, whatever share a dragged sash or a saved layout gave the list
    //  (462 against 100 left MOs and Charges a caption and a sliver).
    //  Below the 300000 a panel holds while it needs more room.
    static int detailProportion() { return 100000; }

    //  How the side panels are organised (View > Panel layout).  Classic
    //  is the original arrangement; the other three put everything in one
    //  column on the right with Structure and Properties tabs.
    enum PanelMode {
      PANELS_CLASSIC,
      PANELS_STACKED,
      PANELS_ACCORDION,
      PANELS_DETAIL
    };

    const static string NAME_LAYOUT_PREFIX;
    const static string NAME_LAYOUT_DEFAULT;
    const static string NAME_LAYOUT_READONLY;
    const static string NAME_LAYOUT_STRUCTLIB;

      Builder( );
      Builder(wxWindow* parent, bool standalne = false,
              wxWindowID id = SYMBOL_BUILDERGUI_IDNAME,
              const wxString& caption = SYMBOL_BUILDERGUI_TITLE,
              const wxPoint& pos = SYMBOL_BUILDERGUI_POSITION,
              const wxSize& size = SYMBOL_BUILDERGUI_SIZE,
              long style = SYMBOL_BUILDERGUI_STYLE);
      bool Create( wxWindow* parent, bool standalne = false,
              wxWindowID id = SYMBOL_BUILDERGUI_IDNAME,
              const wxString& caption = SYMBOL_BUILDERGUI_TITLE,
              const wxPoint& pos = SYMBOL_BUILDERGUI_POSITION,
              const wxSize& size = SYMBOL_BUILDERGUI_SIZE,
              long style = SYMBOL_BUILDERGUI_STYLE);
      virtual ~Builder();

      // wxWindow virtuals
      virtual bool Show(bool show=true);
      // As a tab of the Organizer's window (#983): select / retitle the
      // tab, give the windows back before the frame goes.
      void Raise() override;
      void SetTitle(const wxString& title) override;
      bool Destroy() override;
      wxAuiManager *auiManager() { return &p_mgr; }

      // A finished calculation is open and no structure is shown for it.
      bool lacksStructure();

      // ewxTool virtuals
      virtual void setContext(const string& url, const bool& force=false);
      virtual void saveSettings();
      virtual void restoreSettings();

      void applySceneGraphSettings();

      // WxVizToolFW virtual functions
      virtual bool execute(Command *cmd, bool batch=false);
      virtual CommandManager&  getCommandManager();
      virtual SGContainer&     getSceneGraph();
      virtual SGViewer&        getViewer();
      virtual void showMessage(const string& msg, bool error=false);

      // Geometry constraints of the open structure (#306), kept per context
      // and saved with the calculation when the structure is saved.
      void showConstraints();
      /// As its item in the Tools menu does.
      void showTool(const string& name, bool show = true);
      GeomConstraintModel *constraintModel(bool create);
      /// Bring the constraints in line with the atoms; says what changed.
      void constraintsFollowStructure();
      std::vector<int> constraintSelection();
      void constraintsEdited();
      /// The constraints panel's Save: saves the structure.
      bool saveFromConstraints();
      bool constraintsUnsaved() const;
      bool constraintsReadOnly() const;
      std::string constraintRunType() const;
      std::string constraintCodeName() const;
      bool constraintsSupportedByCode() const;
      GeomConstraintUse constraintUse() const;
      bool dummyAtomsSupported(string& codeName) const;
      void startInMode(int modeId);
      int p_pendingMode = 0;   // mode queued by startInMode, 0 if none
      /// Adds an unbonded dummy atom X placed from the selected atoms (see
      /// dummyAtomPosition), as one undoable edit, and selects it.
      /// @param placement a DummyPlacement
      /// @return why nothing was added, or empty
      string addDummyAtom(int placement, double distance);

      /// Add from SMILES (#833): the molecule beside the structure, formal
      /// charges kept as atom charges, cleaned; one undoable edit.
      /// @return why nothing was added, or empty
      string addFromSmiles(const string& smiles, bool extended);

      /// Tools > Diffraction... (#971): the structure as an .xyz file, and the
      /// selected atoms (numbered from 1).
      /// @return why nothing was written, or empty
      // traceStep >= 0 takes the coordinates from that GEOMTRACE step
      /** File > Export Structure...: .gro or .pdb with residues and the
          cell, .xyz without; "" when written, else the reason. */
      string exportStructure(const string& path);
      void OnExportStructureClick(wxCommandEvent& event);
      string writeStructureXyz(const string& path, vector<int>& selected,
                               int traceStep = -1);
      // The calculation has a lattice (#587): powder and single crystal are
      // offered; any calculation with atoms gets the Diffraction entry (fibre).
      bool calcIsPeriodic();
      bool calcHasStructure();
      // Geometry Step Plots only repeats Geometry Trace's plots when the
      // calculation stored per-step structures (#1008), unless the cell or
      // the stress changes from step to step (#702).
      bool panelRedundant(const string& name);
      // Opens Diffraction on the final geometry (last GEOMTRACE step, else the
      // structure); xyz names the file it is written to, "" for a temporary one.
      class DiffractionDialog *openResultsDiffraction(const string& xyz = "");
      void OnDiffractionEntry(wxCommandEvent& event);
      wxString diffractionScript(const vector<string>& args);
      /// "Show plane" of the Diffraction window: opens the Periodic Builder's
      /// plane tool with this plane (#992).
      void showLatticePlane(int h, int k, int l);

      /// Replace Group (#833): the selected terminal group (a bond, or its
      /// first atom) becomes the SMILES fragment, whose [*] is the
      /// attachment point.  @return why nothing changed, or empty
      string replaceGroupFromSmiles(const string& smiles);
      /// The same with the structure selected in the Structure Library;
      /// hydrogen is the library atom that is replaced by the bond, -1 for
      /// the default (the only one, else the first on a carbon).
      string replaceGroupFromLibrary(int hydrogen);
      /// The same with another calculation's last geometry, without the
      /// hydrogen or end group that starts at `atom` ("H5" or "5"); `notes`
      /// gets the warnings (#866).
      string replaceGroupFromCalc(const string& url, const string& atom, string& notes);
      string replaceGroupWith(const string& smiles, const string& fragment);
      string libraryFragmentText(int hydrogen, string& text,
                                 vector<int>& choices, vector<string>& names);
      GeomConstraintsPanel *constraintsPanel() { return p_constraintsPanel; }
      /// The one way to change the fragments (tdat/Counterpoise.H), for the
      /// script and the Fragments panel.  Undoable; in a finished calculation
      /// only the definitions change, without undo.  <edit> returns whether it
      /// changed anything and is run again by Redo: capture by value.
      bool editFragments(const string& name,
                         const std::function<bool(Fragment&, string&)>& edit,
                         string& error);
      IPropCalculation *shownCalculation() const { return p_calculation; }
      virtual void center();
      void startView();
      virtual bool isAutoCenter() const;
      virtual bool atomsOutsideView();
      virtual bool isSelectModeDrag() const;
      virtual bool areLabelsOn() const;

      // Listener virtuals
      virtual void eventMCB(const Event& event);

      // MouseEventListener virtuals
      virtual bool mouseEvent(wxMouseEvent *event);

      // FeedbackSaveHandler virtuals
      virtual void processSave();

      virtual bool writeFragmentToImageFile(SFile *file, wxString type,
                                            wxString ext);
      virtual bool readFragmentFromFile(SFile *file, wxString type,
                                        wxString ext);

      // WxCalcImportClient virtuals
      TaskJob *getContainer(const string& name);
      void importValidationComplete(TaskJob *ipc, bool status, string message);
      bool importCalcFile(const string& path);

      SGContainer*    getSG();
      //  Whether calc is the calculation in the viewer now.
      bool shows(IPropCalculation *calc) const;
      CommandManager* getCM();

      void setStandalone(bool standalone);
      bool isStandalone();

      void showSelectionFromNWChemString(string selection);
      static void selectionChangeCB(void *  data, ChemSelection * sel);
      void processSelectionChange(ChemSelection *sel);
      void pickedInMode(bool doubleClick, int dcatom);
      void setMode(int modeId);
      void applyMode(int modeId);
      bool escapeKey();
      /// Space pauses or resumes a running vibration Animation; true if it did.
      bool pauseVibrationKey();
      void selectAllKey();
      int getMode();

      void deleteSelection();

      // Measure methods
      void viewPosToScreenPos(int& x, int& y);
      void lengthPopup(int x, int y, AtomMeasureDist *dist);
      void anglePopup(int x, int y, AtomMeasureAngle *angle);
      void torsionPopup(int x, int y, AtomMeasureTorsion *torsion);

      // Main window events
      virtual void mainWindowCloseCB( wxCloseEvent& event );
      virtual void OnSize( wxSizeEvent& event );
      virtual void OnKeyDown( wxKeyEvent& event );
      virtual void rotateTo(float x, float y, float z);
      void applyRotation();
      void showRotation();

      // File menu events
      virtual void OnNewClick( wxCommandEvent& event );
      virtual void OnOpenClick( wxCommandEvent& event );
      virtual void OnImportChemsysClick( wxCommandEvent& event );
      virtual void OnImportRemoteClick( wxCommandEvent& event );
      virtual void OnImportDatabaseClick( wxCommandEvent& event );
      virtual void OnOpenRemoteClick( wxCommandEvent& event );
      void openPath(const string& path);
      void importChemicalSystem(const string& path, wxString type,
                                wxString ext);
      virtual void OnImportCalcClick( wxCommandEvent& event );
      virtual void OnCloseClick( wxCommandEvent& event );
      virtual void OnSaveClick( wxCommandEvent& event );
      virtual void OnSaveasClick( wxCommandEvent& event );
      virtual void OnSaveThumbClick( wxCommandEvent& event );
      void OnSaveImageClick( wxCommandEvent& event );
      void OnRayTraceImageClick( wxCommandEvent& event );
      virtual void OnDumpsgClick( wxCommandEvent& event );
      virtual void quitMenuItemClickCB( wxCommandEvent& event );

      // Edit menu events
      virtual void OnUndoClick( wxCommandEvent& event );
      virtual void OnRedoClick( wxCommandEvent& event );
      virtual void OnCutClick( wxCommandEvent& event );
      virtual void OnCopyClick( wxCommandEvent& event );
      virtual void OnPasteClick( wxCommandEvent& event );
      virtual void OnClearClick( wxCommandEvent& event );
      virtual void OnDeleteClick( wxCommandEvent& event );
      virtual void OnSelectallClick( wxCommandEvent& event );
      virtual void OnSelectWithinClick(wxCommandEvent& event);
      bool selectWithin(double radius, bool molecules, bool keep);
      // Build > Cut Cluster (#1033); whole 0 none/1 molecules/2 units, cap 0/1 H/2 OH
      bool cutCluster(double radius, int whole, int cap, string& message);
      // fill: "box", "shell" (thickness, A) or "number" (count, seed)
      /// The structure as Build > Rotamers takes it; false and why if it can't.
      bool rotamerMolecule(rotamers::Molecule& mol, string& message);
      /// Lowest first; the message says how they were optimised.
      vector<rotamers::Rotamer> findRotamers(const rotamers::Molecule& mol,
                                             const vector<rotamers::Group>& groups,
                                             bool forceField, wxWindow *parent,
                                             string& message);
      /// Of the calculation when it fits this many electrons, else 0 or 1.
      int unpairedElectrons(int electrons);
      /// The Refine button: a quick optimisation by the program a code pack
      /// declares, in the background (BuilderRefine.C).  false and a tooltip
      /// when no installed pack offers one.
      bool refineOffered(string& tip);
      bool refineBusy() const { return p_refineProc != 0; }
      void startRefine(bool interactive);
      void cancelRefine();
      bool useRotamer(const rotamers::Rotamer& rotamer);
      /// The one selected metal, or the only one there is; -1 without.
      int shellIon();
      int shellDonors(int ion);
      bool completeShell(int ion, int waters, double distance, string& message);
      /// Build > Ligands round an Ion: what is drawn and what to do with it.
      struct IonLigand {
        string symbol;                      // the ion
        int ion = 0;                        // among the atoms without `nubs`
        rotamers::Vec ionAt;
        vector<int> nubs;                   // open bonds of the ion
        rotamers::Molecule ligand;
        vector<double> orders;              // of its bonds
        bool drawn = false;                 // else water
        int donor = -1, count = 4, starts = 20;
        int ionCharge = 0, ligandCharge = 0;
        double distance = 0;
        unsigned seed = 1;
        bool fast = false;
        rotamers::Molecule placed;          // the ion, then every ligand
      };
      bool ionLigand(IonLigand& job, string& message);
      vector<rotamers::Rotamer> findIonLigands(IonLigand& job, wxWindow *parent,
                                               string& message);
      bool useIonLigands(const IonLigand& job, const rotamers::Rotamer& result);
      /// Build > Ion Sites on a Cluster: the drawing, one ion and what was found.
      struct IonSites {
        rotamers::Molecule cluster;
        string symbol = "Na";
        int ionCharge = 1, clusterCharge = 0, starts = 100;
        unsigned seed = 1;
        ionstarts::SiteScan scan;
        string note;
      };
      bool ionSites(IonSites& job, string& message);
      void findIonSites(IonSites& job, wxWindow *parent, string& message);
      bool useIonSite(const IonSites& job, const ionstarts::Site& site);
      IonSites p_ionSites;                  // the last scan: one site after another
      bool solvateStructure(const string& solvent, double margin, double scale,
                            const string& fill, double thickness, int count,
                            int seed, string& message);
      virtual void OnSelectMoleculeClick( wxCommandEvent& event );
      virtual void OnSelectSolventClick( wxCommandEvent& event );
      virtual void OnSelectIonsClick( wxCommandEvent& event );
      virtual void OnSelectProteinClick( wxCommandEvent& event );
      virtual void OnSelectLigandClick( wxCommandEvent& event );
      virtual void OnSelectLigandItem( wxCommandEvent& event );
      virtual void OnMenuOpen( wxMenuEvent& event );
      void fillLigandMenu();
      bool selectLigandCandidate(int n);
      vector<int> p_ligandFirstAtoms;
      virtual void OnSelectHeteroClick( wxCommandEvent& event );
      bool selectHeteroatoms();
      virtual void OnUpdateSelectResidueItem( wxUpdateUIEvent& event );
      bool selectResidueClass(bool ligand);
      virtual void OnDistortBondsClick( wxCommandEvent& event );
      void applyDistortDialog();
      void refreshDistortDialog();
      virtual void OnTakeCoordsClick( wxCommandEvent& event );
      void takeSources(vector<string>& labels, vector<string>& elems,
                       vector<string>& coords);
      bool takeCoordinates(const string& set, const string& elements,
                           const string& coords, bool align, double *rmsd = 0);
      virtual void OnSelectBackboneClick( wxCommandEvent& event );
      virtual void OnSelectSidechainsClick( wxCommandEvent& event );
      virtual void OnSelectReverseClick( wxCommandEvent& event );
      virtual void OnUnselectClick( wxCommandEvent& event );

      virtual void OnTextctrlCmdEnter( wxCommandEvent& event );

      virtual void OnRotX( wxSpinEvent& event );
      virtual void OnRotY( wxSpinEvent& event );
      virtual void OnRotZ( wxSpinEvent& event );
              void OnViewerChoice( wxCommandEvent& event );

      virtual void OnShowCmdClick( wxCommandEvent& event );
      virtual void OnToolMenuClick( wxCommandEvent& event );
      void OnDockFloatingPanels( wxCommandEvent& event );
      void OnGeomConstraints( wxCommandEvent& event );
      void OnAddDummy( wxCommandEvent& event );
      void OnAddSmiles( wxCommandEvent& event );
      void OnDiffraction( wxCommandEvent& event );
      void OnReplaceGroup( wxCommandEvent& event );
      void OnCutCluster( wxCommandEvent& event );
      void OnSolvate( wxCommandEvent& event );
      void OnRotamers( wxCommandEvent& event );
      void OnWaterShell( wxCommandEvent& event );
      void OnIonLigands( wxCommandEvent& event );
      void OnIonSites( wxCommandEvent& event );
      void OnVinaBoxFromSelection(wxCommandEvent& event);
      void OnFindPockets(wxCommandEvent& event);
      void OnReceptorSurface(wxCommandEvent& event);
      void OnReceptorSurfaceStyle(wxCommandEvent& event);
      void syncSurfaceMenu();

      virtual void OnPaneClose(wxAuiManagerEvent& event);
      void OnPaneButton(wxAuiManagerEvent& event);
      virtual void OnChildFocus(wxChildFocusEvent& event);
      virtual void OnPaneTakeFocus(wxAuiManagerEvent& event);
      virtual void OnPaneAddFocus(wxAuiManagerEvent& event);
      virtual void OnPaneOptions(wxAuiManagerEvent& event);
      virtual void OnPanelContextMenu(wxContextMenuEvent& event);
      virtual void OnPaneOpen(wxAuiManagerEvent& event);
      virtual void OnAuiUpdate(wxAuiManagerEvent& event);

      // Mode events
      virtual void OnModePrevClick( wxCommandEvent& event );
      virtual void OnModeNextClick( wxCommandEvent& event );
      virtual void OnModeClick( wxCommandEvent& event );
      virtual void OnModeElementClick( wxCommandEvent& event );
      void OnModeElementList( wxCommandEvent& event );
      TearableContent *showElementChooser();
      void popupBelowTool(TearableContent *tc, int toolId);
      /// Ctrl+X/C/V/Z: edit the focused text field, else the structure.
      void editShortcut(int accelId);
      void deleteKey();
      /// Give the 3-D view the keyboard (after a structure opens or a Select).
      void focusView();
      virtual void OnModeShapeClick( wxCommandEvent& event );
      virtual void OnModeBondClick( wxCommandEvent& event );
      void syncLassoType(int modeId);

      // Context menu events
              void OnContextRadioClick( wxCommandEvent& event );
              void OnContextListClick( wxListEvent& event );

      // Property menu events
      void focusShownPanel(wxWindow *win);
      void unfocusPanel(wxWindow *win);
      void syncIndexSelection(wxWindow *win);
      void surfacesChanged();
      void setPaneCaption(wxWindow *win, const wxString& caption);
              void OnPropertyMenuClick( wxCommandEvent& event );

      // Help menu events
      virtual void helpSupportMenuitemClick( wxCommandEvent& event );
      virtual void helpBuilderMenuitemClick( wxCommandEvent& event );

      // Tool bar items
      virtual void OnToolStyleClick( wxCommandEvent& event );
      virtual void OnToolTranslatemClick( wxCommandEvent& event );
      virtual void OnToolGohomeClick( wxCommandEvent& event );
      virtual void OnToolResetViewClick( wxCommandEvent& event );
      virtual void OnToolSethomeClick( wxCommandEvent& event );
      virtual void OnToolOrientClick( wxCommandEvent& event );

      void pertabPrefsMCB();
      void urlRenameMCB(JMSMessage& msg);
      void urlRemoveMCB(JMSMessage& msg);
      void urlStateMCB(JMSMessage& msg);
      /** Open the Launcher on a calculation. */
      void openLauncher(const string& url);
      /** Another calculation of the study changed: the Umbrella sampling
          page of a pull run shows the windows' runs. */
      void tellPullPanels(const string& url);
      void propertyChangeMCB(JMSMessage& msg);
      /** What a property-change message does; also the script hook "propchange". */
      void propertyChanged(const string& url, const string& name,
                           const string& value);

      void quit(const bool& allowCancel = true);
      // The window owns its dispatcher (#983) and deletes it with itself.
      void setMessages(BuilderMessages *msgs) { p_msgs = msgs; }
      BuilderMessages *messages() const { return p_msgs; }
      // Opened inside the Organizer's process: Quit closes this window only.
      void setInProcess(bool on) { p_inProcess = on; }
      // The Viewer is this class under another name; its title says so even
      // for a calculation that could be edited.
      void setViewerApp(bool on) { p_viewerApp = on; }

      static void moveStartCB(void *userData, SoDragger *dragger);
      static void moveEndCB(void *userData, SoDragger *dragger);
      static void moveCB(void *userData, SoDragger *dragger);

      static void rotateStartCB(void *userData, SoDragger *dragger);
      static void rotateEndCB(void *userData, SoDragger *dragger);
      static void rotateCB(void *userData, SoDragger *dragger);

      void interpretCommand(const string& command);

   protected:
      void createToolbar();
      void createMenus();
      void createMainPanel();
      void createRotators(wxWindow *parent);
      void createToolPanels();
      void createReadOnlyIds();
      bool handleCommandsIfLattice(Command *cmd);

      // MotionListener virtual
      void motionChanged(const MotionData& data);
      
      IPropCalculation* createCalculation(const string& url);

      Command * createCommand(const string& input);
      Command * createModeCommand(int modeId);

      void updateContextPane();
      void sizeIndexPane();
      bool p_indexSized = false;
      int p_indexPressed = 0;   // the list's height when the mouse went down in the column
      int p_indexWish = 0;      // the height the user dragged it to, 0 = none
      void addToolPanel(wxWindow *panel, const string& name,
                        const bool& readOnlyDisabled=true,
                        const bool& alwaysFixed=true);
      void addToolBar(wxToolBar *toolbar, const string& name);
      void addPropertyPanel(PropertyPanel *panel, const string& name);
      void createPropertyPanel(const string& name);
   public:
      bool openPropertyPanel(const wxString& name, bool testSize = false);
      //  One method of a shared Properties list row (Charges) chosen.
      void showEntryMember(const string& name);
   private:
      void removePropertyPanels(const string& context="");
      void destroyOwnPropertyPanels();

      void toggleTool(int id, bool isChecked);
      bool getToolState(int id) const;
      int checkResidueEditing();

      bool createSolventSoluteStyles(SGFragment& frag);
      bool getPDBOptions(const string& filename, string& altLoc,
                         int& model, string& chain);

      //  --- one-column panel layouts ---------------------------------
      //  Every pane stays an AUI pane in all modes.  In the one-column
      //  modes the panes of the inactive tab are hidden by syncColumn()
      //  and remembered in p_tabHidden, so closing a pane (the user's
      //  choice) stays distinguishable from a tab hiding it.
      enum PaneGroup { GROUP_NONE, GROUP_STRUCTURE, GROUP_PROPERTIES };
      bool isColumnMode() const { return p_panelMode != PANELS_CLASSIC; }
      PaneGroup paneGroup(const wxAuiPaneInfo& pane) const;
      void initPanelMode();
      void setPanelMode(PanelMode mode, bool reset=false);
      void applyGeometry(bool resetSizes=false);
      void placeLog(wxAuiPaneInfo& pane, bool resetSizes);
      void refreshColumn();
      void syncColumn(bool allowSwitch);
      void syncMenuChecks();
      void updatePanes(bool allowSwitch=false);
      void keepIndexOnTop() { BuilderAuiManager::keepIndexOnTop(p_mgr); }
      void initShownPanels();
      void hideFoldedWindows();
      void makeRoomFor(const wxString& name);
      bool fitToolColumn();
      int columnMinWidth();
      void setColumnTab(int tab, bool save=true);
      void selectDetail(const string& name);
      int indexProportion() const;
      void setDetail(wxWindow *win);
      void keepColumnWidth();
      void guardSashDrag();
      void endStuckSashDrag();
      void holdColumnWidth(bool apply);
      void ensureDetail();
      void accordionNormalize(wxWindow *keepOpen=0);
      void foldPane(wxWindow *win, bool fold);
      void updatePropertyIndex();
      void rebuildSurfacesMenu(MoPanel *mo);
      bool imageOnFineSurface(const std::string& path, int w, int h, bool white, int factor,
                               SGViewer *viewer = 0);
      //  A PNG drawn by ECCE's own ray tracer (opt.background already set); the
      //  orbital or density on show is recomputed on a finer grid for a picture
      //  larger than the view.  msg: why not, or what was left out.
      //  The progress dialog offers Cancel; cancelled: nothing was written.
      bool rayTraceImage(const std::string& path, const raytrace::Options& opt,
                         std::string& msg, bool cancelOnceStarted = false,
                         bool *cancelled = 0);
      void collapseLog();
      bool paneWanted(const wxAuiPaneInfo& pane) const;
      string layoutPrefix() const;
      void createViewMenu();
      void setColumnCollapsed(bool collapsed);
      void OnViewColumnTab(wxCommandEvent& event);
      void OnViewToggleColumn(wxCommandEvent& event);
      void OnViewPanelMode(wxCommandEvent& event);
      void OnViewResetLayout(wxCommandEvent& event);
      void OnViewLogHome(wxCommandEvent& event);

      void savePaneLayout(const wxString& layoutName="");
      void loadPaneLayout(const wxString& layoutName, const bool& update=true);
      void loadDefaultPaneLayout(const wxString& layoutName,
                                 const bool& update=true);

      // GUI refresh/update based on current context
      void updateUI();
      void updateSave();
      void updateResource();
      void updatePropertyMenus();
      void updateReadOnly(const bool& loadPaneFlag);
      void updateMenus();
      void updateUndoMenus();
      void updateBondIcon();
      wxBitmapBundle bondIcon(double order);
      void updateElementIcon();
      static wxBitmapBundle elementArrowIcon();
      void updateShapeIcon();
      void updateForAnyEdit();
      void updateModeText();
      void updateAtomResidueText();
      void updateSelectionText();
      void updateViewerText();

      void reportError(const string& msg);
      void toggleModeButton(int toolId);
      /// The menu bar, also while it is on the Organizer's window (a tab).
      wxMenuBar *GetMenuBar() const;

      void setUnsavedState(bool changed);
      bool doSave();
      /// Test hook "savewatch" (#1576): called at each stage of doSave().
      std::function<void(const char*)> p_saveProbe;
      /// Test hook: ECCE_BUILDER_SCRIPT (BuilderScript.C).
      void runBuilderScript(const std::string& file);
      void prepareScript(ScriptState *st, wxTimer *timer);
      //  A command of one script used in the other (#1304).
      std::string runSceneCommand(const std::string& line, const std::string& command,
                                  const std::string& dir);
      static bool isTabCommand(const std::string& command);
      bool runTabCommand(SceneScript& s, const vector<string>& w, const string& dir);
      bool sceneCommand(SceneScript& s, const vector<string>& w, const string& outdir);
      // False when no structure was stored: Cancel, an image, or a failure.
      bool doSaveAs(const bool& imagesOnly=false);
      void doSaveThumb();
      void doClose(const string& context="", const bool& autoOpen=true);
      bool traceStressCommand(SceneScript& s, const vector<string>& w);
      /// Conformers-panel hooks (gten...); "" when done, else the error.
      string ensembleCommand(const vector<string>& w);
      /// Show frame `index` through the Geometry Trace panel (plot marker
      /// included); false when that panel is not open.
      bool traceFrame(int index);
      void createDisplayPanel();
      void showDisplayPanel();
      // Coordination polyhedra (#1432), BuilderDisplayHooks.C.
      void refreshSelectionPolyhedra();
      void polyhedraSettingsChanged(bool clearUnread);
      void applyPolyhedraTransparency();
      bool displayCommand(SceneScript& s, const vector<string>& w,
                          const string& outdir);
      bool shotHookCommand(SceneScript& s, const vector<string>& w,
                           const string& outdir);
      bool nmodeTestCommand(SceneScript& s, const vector<string>& w);
      bool plotShotCommand(SceneScript& s, const vector<string>& w,
                           const string& outdir);
      bool densityMapCommand(SceneScript& s, const vector<string>& w,
                             const string& outdir);
      bool selectOverlayCommand(SceneScript& s, const vector<string>& w);
      bool selectOverlay(const vector<string>& w, string& err);
      //  Script atom numbers (from 1) in w[first..], as 0-based indices.
      bool scriptAtoms(const vector<string>& w, size_t first,
                       vector<int>& atoms);
      string selectionDetailText();
      bool atomNumbersCommand(SceneScript& s, const vector<string>& w);
      bool clipCommand(SceneScript& s, const vector<string>& w,
                       const string& outdir);
      ClipPlanePanel *p_clipPanel = 0;
      bool opdosCommand(SceneScript& s, const vector<string>& w, const string& outdir);
      bool densityProfileCommand(SceneScript& s, const vector<string>& w,
                             const string& outdir);
      bool pbcTestCommand(SceneScript& s, const vector<string>& w,
                          const string& outdir);

      bool isReadOnly() const;
   public:
      //  AutoDock Vina search box (#455, BuilderVinaBox.C).
      struct VinaBox {
        bool valid = false, automatic = true;
        double margin = 5, centre[3] = {0, 0, 0}, size[3] = {0, 0, 0};
      };
      /// The box from Builder selection; "" or why not.  margin < 0: the
      /// calculation's ES.Runtype.Vina.BoxMargin.  receptorInBox, when given,
      /// takes the non-ligand atom count of the box placed, -1 if unknown.
      string vinaBoxFromSelection(double margin, int *receptorInBox = 0);
      /// Non-ligand atoms of the structure shown inside the box, or -1 when the
      /// receptor/ligand split fails (#1423).  ligandAtoms: the stored list.
      int vinaReceptorAtomsInBox(const VinaBox& box, const string& ligandAtoms);
      /// A structure was added at atoms [first, n) of a Vina calculation.
      void vinaPlaceAddedLigand(int first);
      /// Select the stored Ligand atoms of a docking calculation, as on opening it.
      void vinaSelectStoredLigand();
      /// The box around pocket n (1 = best) of the detector; "" or why not.
      /// `what` names the pocket used.
      string vinaBoxFromPocket(int n, double margin, string *what = 0,
                               int *receptorInBox = 0);
      string findPocketsReport(PocketFinder::Result& res, bool fresh = false);
      /// The ONE entry to the pocket picker: searches (off the interface
      /// thread, with a lazily shown progress bar), lists the top `top`
      /// pockets, preselects #1 in the view.  Nothing is applied.  "" or why.
      string showPocketPicker(int top = 5);
      /// Highlight pocket n's lining residues and frame it; "" or why.
      string selectPocket(int n);
      /// Vina box around the selected pocket (button); "" or why.
      string usePocketForBox();
      string pocketScriptCommand(const vector<string>& w);
      /// Receptor surface (#1351): on/off (off the interface thread), the
      /// see-through percentage, colouring "element"|"residue"|"pocket".
      string setReceptorSurface(bool on);
      string receptorScriptCommand(const vector<string>& w);
      string commitVinaBox(TaskJob *job, ICalculation *ic, GUIValues *g,
                           const VinaBox& box, int *receptorInBox = 0);
      /// Redraw for `url`: from the stored details, or from the editor's
      /// unsaved ones when `live` is given.
      void vinaDetailsChanged(const string& url,
                              const std::map<string, string> *live = 0);
      void updateVinaBox();
      string vinaScriptCommand(const vector<string>& w);
   protected:
      TaskJob *vinaJob() const;
      std::shared_ptr<PocketFinder::Result> p_pockets;  // last search
      int p_pocketAtoms = 0, p_pocketSel = 0, p_pocketShown = 5;
      bool p_pocketBusy = false;
      std::shared_ptr<struct MolSurfaceHolder> p_surf;
      bool p_surfOn = false, p_surfBusy = false;
      int p_surfTransp = 60, p_surfAtoms = 0;
      string p_surfColor = "element";
      /// The selected pocket tinted over that colouring, rather than instead.
      bool p_surfHilite = false;
      double p_surfSeconds = 0;
      void drawReceptorSurface();
      wxMenu *p_surfMenu = 0;
      wxMenuItem *p_surfMenuItem = 0;
      class PocketPicker *p_pocketPicker = 0;
      void fillPocketPicker();
      void fitPocketView(int n);
      void drawPocketMarker(int n);   // n < 1 clears it
      /// `error` gets why the ligand split failed, when it did.
      VinaBox vinaBoxFromDetails(const std::map<string, string>& d,
                                 string *error = 0);
      void drawVinaBox(const VinaBox& box);
      bool vinaBoxFromDeck(ICalculation *ic, VinaBox& box,
                           vector<int> *ligand = 0);
      VinaBox p_vinaBox;
      bool isReadOnly(IPropCalculation *calc) const;
      bool isDirty(IPropCalculation *calc=NULL);
      void setDirty(const bool& val, IPropCalculation *calc=NULL);
      /** Mark the current calculation modified and refresh Save. */
      void markModified();
      bool isImport(IPropCalculation *calc=NULL);
      void setImport(const bool& val, IPropCalculation *calc=NULL);

      // JMS utils
      void notifySubject() const;

   private:
      SGContainerManager *p_sgMgr;
      SGViewer *p_sceneViewer = nullptr;   // ECCE_VIEWER_SCENE capture frame
      SGViewer           *p_viewer;

      int                 p_currentMode;
      string              p_currentElement;
      map<string, string> p_currentShapes;
      double              p_currentBond;

      wxSpinCtrl * p_xrot;
      wxSpinCtrl * p_yrot;
      wxSpinCtrl * p_zrot;
      ewxButton  * p_viewerButton;
  
      bool p_homeStored = false;       // by the user, with Set home view
      bool p_errorShown = false;       // the status bar holds an error
      bool p_lineTurned = false;       // startView() laid a line across
      SbRotation p_viewBeforeLine = SbRotation::identity();
      SbRotation p_lineView = SbRotation::identity();
      SbRotation p_rotShown = SbRotation::identity();   // the view the Rotation fields show

      /** buffer for cut/copy/paste. */
      Fragment *p_copyBuffer;

      wxToolBar *p_fileToolbar;
      wxToolBar *p_modeToolbar;
      wxToolBar *p_viewToolbar;
      wxToolBar *p_styleToolbar;
      wxToolBar *p_manipulatorToolbar;
      wxToolBar *p_measureToolbar;
      vector<wxToolBar*> p_toolbars;

      wxMenu *p_fileMenu;
      wxMenu *p_editMenu;
      wxMenu *p_optionsMenu;
      wxMenu *p_renderMenu;
      class DisplayPanel *p_displayPanel = 0;
      wxMenu *p_buildMenu;
      wxMenu *p_modeMenu;
      wxMenu *p_measureMenu;
      wxMenu *p_toolMenu;
      wxMenu *p_toolbarMenu;
      wxMenu *p_propertyMenu;
      wxMenu *p_contextMenu;
      ContextHistory *p_contextHistory;
      ContextPanel *p_contextPanel;
      std::string p_startupContext;   // the blank structure opened at start
      vector<wxMenu*> p_menus;

      wxBoxSizer  *p_mainSizer;
      wxBoxSizer  *p_rotSizer;
      ewxTextCtrl *p_cmd;

      ViewerEvtHandler *p_viewerEvtHandler;
      bool p_builderScriptStarted = false;  // ECCE_BUILDER_SCRIPT_EACH
      BuilderAuiManager p_mgr;

      int p_toolCount;
      int p_toolbarCount;

      MiniPerTab * p_pertab;

      StructLib * p_structLib;

      bool p_standalone;

      BuilderMessages *p_msgs = nullptr;
      // Its log panel as the one-program process's ToolLog sink.
      ewxLogTextCtrl *p_toolLog = nullptr;
      bool p_inProcess = false;
      bool p_viewerApp = false;
      bool p_closing = false;
      bool p_quitting = false;   // inside quit(), see there

      set<int> p_readOnlyDisabledIds;

      map<string, IPropCalculation*> p_calculations;
      map<string, GeomConstraintModel*> p_constraintModels;
      map<string, bool> p_constraintsDirty;
      GeomConstraintsPanel *p_constraintsPanel;
      FragmentsPanel *p_fragmentsPanel = 0;
      class DistortBondsDialog *p_distortDlg = 0;
      class StructureFetchDialog *p_fetchDlg = 0;   // hidden when closed
      wxPoint p_rightDownAt;
      void saveConstraints();

      /// The constraints by atom number, so that they survive an undo, which
      /// replaces the fragment and every atom in it.
      struct ConstraintRecord {
        vector<int> atoms;
        bool restraint;
        double value, spring, scanStep;
        int scanSteps;
      };
      struct ConstraintSnapshot {
        size_t elements;    ///< hash of the elements in order
        size_t structure;   ///< the same with the coordinates
        int numbering;      ///< changes when atoms come, go or are reordered
        vector<ConstraintRecord> records;
      };
      map<string, std::deque<ConstraintSnapshot> > p_constraintHistory;
      static vector<ConstraintRecord> constraintRecords(const GeomConstraintModel& model);
      void rememberConstraints(const string& url, const GeomConstraintModel& model);
      string adoptConstraints(const string& url, GeomConstraintModel& model);
      IPropCalculation *p_calculation;
      map<string, CommandManager*> p_commandManagers;
      // Executed commands no undo stack took; callers may still read them
      // after execute(), so they go with the Builder (#1136).
      set<Command*> p_spentCommands;
      CommandManager *p_commandManager;

      /** Runs, undoes and redoes the commands of every context. */
      PointGroupKeeper p_groupKeeper;
      map<string, bool> p_dirty;
      map<string, bool> p_fragmentsDefined;   // counterpoise fragments not yet stored
      map<string, bool> p_spinChanged;   // multiplicity stored since the last save
      map<string, bool> p_import;

      ewxBitmap p_lockBitmap;
      ewxBitmap p_unlockBitmap;
      ewxBitmap p_orthoBitmap;
      ewxBitmap p_perspBitmap;
      ewxBitmapButton * p_centerLockButton;
      ewxBitmapButton * p_cameraButton;

      map<wxWindow*, wxString> p_propertyPanelInfo;

      // Property panes folded to their caption bar, with what to restore.
      struct FoldState { wxSize best; wxSize min; bool resizable; int proportion;
                         wxSize winMin; int row; };
      map<wxWindow*, FoldState> p_folded;
      //  A shared Properties list row reopens on the method last shown.
      map<string, string> p_entryLast;
      //  Each tool pane's own height floor; fitToolColumn() lowers the
      //  pane's min_size below it while the column is too short.
      map<wxWindow*, int> p_paneFloor;
      //  Tool panes whose height floor is their content (see addToolPanel).
      set<wxWindow*> p_contentFloored;
      wxTimer p_fitTimer;              // see OnSize()
      //  Refine (BuilderRefine.C): the running process and its scratch folder.
      RefineProcess *p_refineProc = 0;
      wxTimer p_refineTimer;
      bool p_refineTimerBound = false;
      bool p_refineInteractive = false;
      wxString p_refineDir;
      string p_refineName;
      int p_refineCharge = 0;
      string p_refineNote;      // what the charge of the last Refine left out
      vector<string> p_refineElements;
      vector<double> p_refineStart;
      int p_refineFragCharge = 0;  // the fragment's own charge when Refine started
      void refineTick();
      void endRefine(const string& outcome, const string& message);
      void discardRefine();
      bool p_fitTimerBound = false;
      void startFitTimer();
      void watchTabSize();
      void onTabSize(wxSizeEvent& event);
      bool columnStarved();
      void toggleFold(wxWindow *win);
      void unfoldPane(wxAuiPaneInfo &pane);
      wxString paneInfoForSave(wxAuiPaneInfo &pane);

      //  >0 while property panels are being created, re-docked or
      //  re-laid-out.  OnChildFocus() refuses to hand a panel the 3-D
      //  viewer while this is set, so building the UI cannot activate an
      //  overlay -- only a real user click or tab into a panel can.
      //  See the comment on OnChildFocus() in Builder.C (#111).
      int p_panelBuildDepth;

      //  Running calculations whose last geometry step was shown when
      //  their first orbitals arrived (#602); reset below Submitted.
      set<string> p_showedLastStep;
      // Calculations whose stored structure another tool replaced
      set<string> p_structureReplaced;
      bool p_quietReload = false;   // read again without coming to the front

      //  The Periodic Builder was opened by the code, not the user: it is
      //  not saved as shown, so a non-periodic calculation opened next
      //  does not inherit it.
      bool p_pbcAutoShown = false;

      PanelMode p_panelMode = PANELS_DETAIL;
      int p_columnTab = 0;               // 0 Structure, 1 Properties
      bool p_columnTabChosen = false;    // the user picked it, this calc
      bool p_columnHidden = false;       // F9
      int p_columnWidth = 0;             // the column's width as last laid out
      //  A drag of a pane's top edge beside folded panes (#346): the two
      //  panes it moves, the press position and their heights at the press.
      wxWindow *p_edgeAbove = 0;
      wxWindow *p_edgeBelow = 0;
      int p_edgeY0 = 0, p_edgeHeightAbove = 0, p_edgeHeightBelow = 0;
      void endEdgeDrag();
      set<wxWindow*> p_tabHidden;        // open, but hidden by tab/F9
      set<wxWindow*> p_columnSeen;       // property panes given mode defaults
      wxWindow *p_detail = 0;            // list + detail: the shown panel
      wxWindow *p_accordionOpen = 0;
      map<wxWindow*, int> p_baseProportion;
      map<string, int> p_toolIndex;
      vector<string> p_toolNames;       // by tool menu index
      size_t p_contextMenuPos = 0;
      set<string> p_structureNames;
      wxPanel *p_tabsPanel = 0;
      wxPanel *p_togglePanel = 0;
      wxBitmapButton *p_toggleButton = 0;
      bool p_stayCollapsed = false;      // a collapsed column stays so
      wxToggleButton *p_tabButtons[2] = { 0, 0 };
      PropertyIndexPanel *p_index = 0;
      wxMenu *p_viewMenu = 0;
      wxMenu *p_panelModeMenu = 0;
      bool p_logAutoOpen = false;

    public:
      void toolPaneResized(const string& name);
      void propertyPaneRoom(wxWindow *win, int need);
      //  The open panel's view changed what it needs below the list.
      void openPanelChanged() { sizeIndexPane(); }
      //  Test hooks (ECCE_PANEL_TEST): what the layout currently holds.
      PanelMode panelMode() const { return p_panelMode; }
      void runPanelLayoutTest();
      void runClipAudit();
      std::string p_clipTag;
};

#endif
