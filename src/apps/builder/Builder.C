#include <memory>
#include <climits>
#include "util/LiveCount.H"
#include "wxgui/ExportFileDialog.H"
#include "wx/wrapsizer.h"
#include <algorithm>
#include <fstream>
#include <wx/filename.h>
using std::ifstream;
using std::ofstream;
#include <iostream>
using std::cout;
using std::endl;
#include <map>
#include <functional>
using std::map;
#include <sstream>
using std::ostringstream;
using std::ends;
#include <vector>

#include <wx/dcscreen.h>
#include <wx/dcmemory.h>
#include <wx/display.h>
using std::vector;
  
#include <math.h>
#include <cmath>
#include <unistd.h>

// Remove some of these three once the calls are in SoWx::init
#include "inv/nodes/SoCamera.H"
#include "inv/nodes/SoPerspectiveCamera.H"
#include "inv/nodes/SoMaterial.H"
#include "inv/nodes/SoSeparator.H"
#include "inv/SoSceneManager.H"
#include "inv/nodes/SoDirectionalLight.H"
#include "inv/nodes/SoNode.H"
#include "inv/nodes/SoCone.H"
#include "inv/nodes/SoRotationXYZ.H"
#include "inv/actions/SoGLRenderAction.H"
#include "inv/actions/SoSearchAction.H"
#include "inv/nodes/SoIndexedTriangleStripSet.H"
#include "inv/ChemKit/ChemIso.H"
#include "inv/nodes/SoVertexProperty.H"
#include "inv/manips/SoTrackballManip.H"

#include <wx/settings.h>
#include <wx/tglbtn.h>
#include <wx/toolbar.h>
#include <wx/utils.h>

#include "util/Ecce.H"
#include "util/Seed.H"
#include "wxgui/SeedMenus.H"
#include "util/Spawn.H"
#include "util/SystemCommandException.H"
#include "util/MqttLink.H"
#include "util/BrowserHelp.H"
#include "wxgui/WxHelpViewer.H"
#include <wx/stopwatch.h>
#include "util/CancelException.H"
#include "wxviz/ImageConverter.H"
#include "util/Event.H"
  using ecce::Event;
#include "util/EventDispatcher.H"
  using ecce::EventDispatcher;
#include "util/Preferences.H"
#include "util/ResourceUtils.H"
#include "util/RetryException.H"
#include "util/STLUtil.H"
#include "util/StringConverter.H"
#include "util/StringTokenizer.H"
#include "util/TempStorage.H"

#include "tdat/BeadFile.H"
#include "tdat/FragUtil.H"
#include "tdat/GeomConstraintModel.H"
#include "tdat/GeomConstraintRules.H"
#include "tdat/GeomConstraintPick.H"
#include "tdat/GeomRestraint.H"
#include <wx/radiobut.h>
#include "dsm/CodeChoice.H"
#include "dsm/DavCalculation.H"
#include "dsm/DeckWriter.H"
#include "dsm/InputMark.H"
#include "dsm/ICalculation.H"
#include "EnsemblePropertyPanel.H"
#include "dsm/JCode.H"
#include "FragmentsPanel.H"
#include "GeomConstraintsPanel.H"
#include "tdat/ShapeData.H"
#include "tdat/TPerTab.H"
#include "tdat/TBond.H"

#include "dsm/Job.H"
#include "dsm/ChemistryTask.H"
#include "tdat/Counterpoise.H"
#include "dsm/EDSIFactory.H"
#include "dsm/IPropCalculation.H"
#include "dsm/PropertyTask.H"
#include "dsm/ScanPoint.H"
#include "tdat/PropTSVecTable.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceTool.H"
#include "dsm/Session.H"
#include "dsm/EDSIServerCentral.H"

#include "comm/RunMgmt.H"

#include "wxgui/ContextHistory.H"
#include "wxgui/ewxWindowUtils.H"
#include "wxgui/DiffractionDialog.H"
#include "util/Filesystem.H"
#include <wx/dcgraph.h>
#include <wx/eventfilter.h>
#include <wx/weakref.h>
#include <wx/bmpbndl.h>
#include "wxgui/ewxBitmap.H"
#include "wxgui/ewxBitmapButton.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxConfig.H"
#include "wxgui/ewxCursor.H"
#include "wxgui/ewxGenericFileDialog.H"
#include "wxgui/LocalFileDialog.H"
#include "wxgui/ewxLogTextCtrl.H"
#include "wxgui/ToolLog.H"
#include "wxgui/ewxMessageDialog.H"
#include "tdat/CifIO.H"
#include "tdat/MmcifIO.H"
#include "tdat/LatticeDef.H"
#include "wxgui/ewxPanel.H"
#include "wxgui/ewxTextCtrl.H"
#include "wxgui/FeedbackSaveHandler.H"
#include "wxgui/PerTabPanel.H"
#include "wxgui/SaveExperimentAsDialog.H"
#include <wx/bmpcbox.h>
#include <wx/grid.h>
#include <wx/listctrl.h>
#include <wx/generic/filectrlg.h>
#include "wxgui/TearableContent.H"
#include "wxgui/TearableContentProvider.H"
#include "wxgui/WindowEvent.H"
  using ecce::WindowEvent;
#include "wxgui/WxMeasurePrompt.H"
#include "wxgui/WxCifPrompt.H"
#include "wxgui/WxPDBPrompt.H"
#include "wxgui/WxPovrayOptionsDialog.H"
#include "wxgui/WxUnitsPrompt.H"
#include "wxgui/WxCalcImport.H"
#include "wxgui/WxCalcImportClient.H"
#include "ReconnectSelected.H"

#include "inv/ChemKit/ChemInit.H"

#include "inv/SoWx/SoWx.H"

#include "tdat/SingleGrid.H"
#include "viz/EditFragmentsCmd.H"
#include "viz/AtomMeasureAngle.H"
#include "viz/AtomMeasureDist.H"
#include "viz/AtomMeasureTorsion.H"
#include "viz/AtomNodesInit.H"
#include "viz/AtomRTDragger.H"
#include "viz/AtomRotDragger.H"
#include "viz/NodesInit.H"
#include "viz/SGContainer.H"
#include "viz/CoordPolyhedra.H"
#include "viz/SGFragment.H"
#include "viz/PropSGFragment.H"
#include "viz/MoveAction.H"
#include "viz/SGLattice.H"

// Commands
#include "viz/AddFragmentCmd.H"
#include "viz/AngleEditCmd.H"
#include "viz/AtomEditCmd.H"
#include "viz/AtomLabelsCmd.H"
#include "viz/PBCLayerCmd.H"
#include "viz/PBCSuperCmd.H"
#include "viz/PBCReplicateCmd.H"
#include "viz/LatticeBuildCmd.H"
#include "viz/GeneratePeptideCmd.H"
#include "viz/GenerateDNACmd.H"
#include "viz/BondEditCmd.H"
#include "viz/CenterCmd.H"
#include "viz/DistortBondsCmd.H"
#include "DistortBondsDialog.H"
#include "StructureFetchDialog.H"
#include "viz/SelectWithinCmd.H"
#include "viz/ClusterCutCmd.H"
#include "viz/SolvateCmd.H"
#include "tdat/Solvate.H"
#include "wxgui/ewxDialog.H"
#include <wx/checkbox.h>
#include "TakeCoordsDialog.H"
#include "viz/TakeCoordsCmd.H"
#include "viz/SmilesCmd.H"
#include "dsm/EDSIFactory.H"
#include "dsm/Resource.H"
#include "dsm/PropertyTask.H"
#include "viz/ClearResidueInfoCmd.H"
#include "viz/CSLoadColorsCmd.H"
#include "viz/CSRadiiCmd.H"
#include "viz/CSStyleCmd.H"
#include "viz/DeleteCmd.H"
#include "viz/DepthCueCmd.H"
#include "viz/HydrogenBondsCmd.H"
#include "viz/HydrogensCmd.H"
#include "viz/InsertResidueCmd.H"
#include "viz/MakeResidueCmd.H"
#include "viz/LengthEditCmd.H"
#include "viz/NewFragmentCmd.H"
#include "viz/RingsCmd.H"
#include "viz/RmHydrogensCmd.H"
#include "viz/SelectAllCmd.H"
#include "viz/SelectCmd.H"
#include "viz/TorsionEditCmd.H"
#include "viz/UnselectCmd.H"
#include "viz/FragAssignCmd.H"
#include "viz/ShowFragCmd.H"
#include "viz/PBCCmd.H"
#include "viz/TwoDMoveCmd.H"

#include "wxviz/AtomTable.H"
#include "wxviz/ResidueTable.H"
#include "wxviz/ResidueIndexPrompt.H"
#include "wxviz/SGContainerManager.H"
#include "wxviz/SGSelection.H"
#include "wxviz/SGViewer.H"
#include "wxviz/StyleDropDown.H"
#include "wxviz/SceneScript.H"
#include "wxviz/VizRender.H"
#include "wxviz/WxVizTool.H"
#include "wxviz/WxVizToolFW.H"
#include "wxviz/MotionData.H"

// Viewer based commands
#include "wxviz/CenterViewCmd.H"
#include "viz/PropCmd.H"
#include "wxviz/AxisCmd.H"
#include "wxviz/SetHomeCmd.H"
#include "wxviz/GoHomeCmd.H"
#include "wxviz/DumpSGCmd.H"
#include "wxviz/ViewerEvtHandler.H"
#include "wxviz/VizStyleChooser.H"
#include "tdat/DisplayDescriptor.H"
#include "wxviz/PovrayCmd.H"
#include "wxviz/RayTraceScene.H"
#include "RayTraceOptionsDialog.H"
#include "wxviz/RenderFileCmd.H"
#include "wxviz/SelectionPanel.H"

#include "BondDropDown.H"
#include "BuilderDockArt.H"
#include "ContextPanel.H"
#include "CoordPanel.H"
#include "DefaultCalculation.H"
#include "Dna.H"
#include "MiniPerTab.H"
#include "ElementChooser.H"
#include "OpenCalculationDialog.H"
#include "ImportCalculationDialog.H"
#include "Peptide.H"
#include "PropertyIndexPanel.H"
#include "PropertyPanel.H"
#include "inv/SoWx/SoWxRenderArea.H"
#include "wxgui/SliderCombo.H"
#include "NModePanel.H"
#include "Cube.H"
#include "MoPanel.H"
#include "MolSurfaceView.H"
#include "MoDiagramPanel.H"
#include "tdat/PropVector.H"
#include "PropertyPanelFactory.H"
#include "CellStepSeries.H"
#include "UnitCellPanel.H"
#include "ShapeDropDown.H"
#include "StructLib.H"
#include "tdat/FragGraft.H"
#include "FragmentFromCalc.H"
#include "SymmetryPanel.H"
#include "TranslatePanel.H"
#include "VizPropertyPanel.H"
#include "PBC.H"
#include "LayerBuilder.H"
#include "PolymerPanel.H"
#include "Slice.H"
#include "ClipPlanePanel.H"

#include <wx/timer.h>
#include <wx/textentry.h>
#include <wx/spinctrl.h>
#include <wx/accel.h>
#include "wxgui/ToolTabs.H"
#include "PullPanel.H"
#include "wxgui/InProcessTools.H"
#include "wx/stopwatch.h"
#include "Builder.H"
#include "BuilderMessages.H"
#include "CameraFit.H"
#include "wxgui/WheelScrolls.H"
#include "wxviz/LineView.H"

static const char *PERSP_SVG = "svg/view-persp.svg";
static const char *ORTHO_SVG = "svg/view-ortho.svg";

static wxBitmapBundle shapeIcon(ShapeData::Shape shape);


IMPLEMENT_CLASS( Builder, BuilderGUI )

BEGIN_EVENT_TABLE( Builder, BuilderGUI )
    EVT_MENU( ID_SAVE_IMAGE, Builder::OnSaveImageClick )
    EVT_MENU( ID_RAYTRACE_IMAGE, Builder::OnRayTraceImageClick )
    EVT_MENU( ID_EXPORT_STRUCTURE, Builder::OnExportStructureClick )
    EVT_MENU( ID_MODE_SELECT, Builder::OnModeClick )
    EVT_MENU( ID_MODE_ROTATE, Builder::OnModeClick )
    EVT_MENU( ID_MODE_TRANSLATE, Builder::OnModeClick )
    EVT_MENU( ID_MODE_ZOOM, Builder::OnModeClick )
    EVT_MENU( ID_MODE_ATOM, Builder::OnModeElementClick )
    EVT_TOOL_RCLICKED( ID_MODE_ATOM, Builder::OnModeElementList )
    EVT_MENU( ID_MODE_ELEMENT_LIST, Builder::OnModeElementList )
    EVT_MENU( ID_MODE_SHAPE, Builder::OnModeShapeClick )
    EVT_MENU( ID_MODE_BOND, Builder::OnModeBondClick )
    EVT_MENU( ID_MODE_STRUCTLIB, Builder::OnModeClick )
    EVT_BUTTON( ID_TOOL_GOHOME, Builder::OnToolGohomeClick )
    EVT_MENU( ID_TOOL_RESETVIEW, Builder::OnToolResetViewClick )
    EVT_BUTTON( ID_TOOL_SETHOME, Builder::OnToolSethomeClick )
    EVT_MENU( ID_TOOL_STYLE, Builder::OnToolStyleClick )
    EVT_MENU( ID_TOOL_TRANSLATEM, Builder::OnToolTranslatemClick )
    EVT_MENU_RANGE( ID_TOOLMENU_ITEM, ID_TOOLMENU_ITEM+199,
                    Builder::OnToolMenuClick)
    EVT_MENU_RANGE( ID_CONTEXT_HISTORY_BASE, ID_CONTEXT_HISTORY_BASE+99,
                    Builder::OnContextRadioClick )
    EVT_LIST_ITEM_SELECTED( ContextPanel::ID_LIST, Builder::OnContextListClick )
    EVT_EWXAUI_PANE_CLOSE(Builder::OnPaneClose)
    // Stock wx3.2 replacement for the dropped ewxAUI "take focus" caption
    // button (see EwxAuiCompat.H) -- wxChildFocusEvent is a wxCommandEvent
    // and so bubbles up the window hierarchy to Builder (the top-level
    // managed frame) whenever ANY descendant control anywhere in a pane
    // receives keyboard focus (clicking into it, tabbing into it, etc),
    // giving a real, always-available trigger requiring no custom UI.
    // NOTE: this is bound here rather than relying on wxAuiManager's own
    // EVT_AUI_PANE_ACTIVATED/OnChildFocus, because wxAuiManager::GetPane()
    // requires an EXACT match against the pane's own top window
    // (framemanager.cpp's GetPane(wxWindow*): "if (p.window == window)",
    // no ancestor walk) -- so it only ever fires when the pane's own bare
    // panel object receives focus directly, never when focus lands on a
    // control nested inside it (a grid, listbox, etc), which is the
    // overwhelmingly common case. Walking up from the focused window
    // ourselves in OnChildFocus below avoids that exact-match miss.
    EVT_CHILD_FOCUS(Builder::OnChildFocus)
    EVT_EWXAUI_PANE_TAKE_FOCUS(Builder::OnPaneTakeFocus)
    EVT_EWXAUI_PANE_ADD_FOCUS(Builder::OnPaneAddFocus)
    EVT_EWXAUI_PANE_OPTIONS(Builder::OnPaneOptions)
    // ...and the trigger that actually reaches OnPaneOptions' work now
    // that the ewxAUI options caption button is gone: a right-click on
    // any property panel. wxContextMenuEvent propagates up to this
    // frame, and OnPanelContextMenu walks back down the parent chain
    // to find the owning TearableContentProvider, for the same reason
    // OnChildFocus does -- the click lands on a nested control.
    EVT_CONTEXT_MENU(Builder::OnPanelContextMenu)
    EVT_EWXAUI_PANE_OPEN(Builder::OnPaneOpen)
    EVT_EWXAUI_UPDATE(Builder::OnAuiUpdate)
    EVT_MENU( ID_SHOW_CMD, Builder::OnShowCmdClick )
    EVT_TEXT_ENTER(ID_TEXTCTRL_CMD, Builder::OnTextctrlCmdEnter)
    EVT_SPINCTRL(ID_ROT_X, Builder::OnRotX)
    EVT_SPINCTRL(ID_ROT_Y, Builder::OnRotY)
    EVT_SPINCTRL(ID_ROT_Z, Builder::OnRotZ)
    EVT_BUTTON(ID_CHOICE_VIEWER, Builder::OnViewerChoice)
    EVT_MENU(ID_DIFFRACTION_ENTRY, Builder::OnDiffractionEntry)
    EVT_MENU_RANGE(ID_SURFACE_MENU_BASE, ID_SURFACE_MENU_BASE+99,
                   Builder::OnPropertyMenuClick )
    EVT_MENU_RANGE(ID_PROPERTY_MENU_BASE, ID_PROPERTY_MENU_BASE+99,
                   Builder::OnPropertyMenuClick )
END_EVENT_TABLE()


static bool internalSelect = false;

//  Forward declarations: definitions (and their rationale) are with
//  addToolPanel() below, but OnToolMenuClick() needs to call
//  debugPrintPaneSizes() earlier in the file.
static int contentMinWidth(wxWindow *window);
static int contentFixedHeight(wxWindow *window);
static const int FIXED_PANE_HEIGHT_FALLBACK = 150;
static void debugPrintPaneSizes(wxAuiManager &mgr);


namespace {

//  Scoped "we are building the property panels, not the user clicking
//  around in them" flag, for OnChildFocus() to test.  Same idea, and for
//  the same class of bug, as AtomTable's p_internalSelect and
//  PartialCharges' -- a control that fires a genuine event while it is
//  being populated, and a handler with no way to tell that from real user
//  input.  Here the event is wxChildFocusEvent and the "real user input"
//  it is mistaken for is "the user wants this property's overlay in the
//  3-D viewer" (#111).
class PanelBuildGuard
{
  public:
    explicit PanelBuildGuard(int& depth) : p_depth(depth) { ++p_depth; }
    ~PanelBuildGuard() { --p_depth; }
  private:
    PanelBuildGuard(const PanelBuildGuard&);
    PanelBuildGuard& operator=(const PanelBuildGuard&);
    int& p_depth;
};

}  // namespace


const string Builder::NAME_TOOL_CONTEXT(_("Open structures"));
const string Builder::NAME_TOOL_BUILD(_("Build"));
const string Builder::NAME_TOOL_COORDINATES(_("Coordinates"));
const string Builder::NAME_TOOL_SELECTION(_("Selection"));
const string Builder::NAME_TOOL_ATOM_TABLE(_("Atom Table"));
const string Builder::NAME_TOOL_RESIDUE_TABLE(_("Residue Table"));
const string Builder::NAME_TOOL_SYMMETRY(_("Symmetry"));
const string Builder::NAME_TOOL_DNA_BUILDER(_("DNA Builder"));
const string Builder::NAME_TOOL_PEPTIDE_BUILDER(_("Peptide Builder"));
const string Builder::NAME_TOOL_LOG(_("Log"));
const string Builder::NAME_TOOL_COMMAND_LINE(_("Command Line"));
const string Builder::NAME_TOOL_STRUCTLIB(_("Structure Library"));
const string Builder::NAME_TOOL_PBC(_("Periodic Builder"));
const string Builder::NAME_TOOL_LAYER(_("Layer Builder"));
const string Builder::NAME_TOOL_POLYMER(_("Polymer Crystal"));
const string Builder::NAME_TOOL_SLICER(_("Slicer"));
const string Builder::NAME_TOOL_CONSTRAINTS(_("Geometry Constraints"));
const string Builder::NAME_TOOL_FRAGMENTS(_("Fragments"));

const string Builder::NAME_TOOLBAR_FILE(_("File Toolbar"));
const string Builder::NAME_TOOLBAR_MODE(_("Mode Toolbar"));
const string Builder::NAME_TOOLBAR_VIEW(_("View Toolbar"));
const string Builder::NAME_TOOLBAR_STYLE(_("Style Toolbar"));
const string Builder::NAME_TOOLBAR_MANIPULATOR(_("Manipulator Toolbar"));
const string Builder::NAME_TOOLBAR_MEASURE(_("Measure Toolbar"));

const string Builder::NAME_MODE_SELECT(_("Select"));
const string Builder::NAME_MODE_ROTATE(_("Rotate"));
const string Builder::NAME_MODE_TRANSLATE(_("Translate"));
const string Builder::NAME_MODE_ZOOM(_("Zoom"));
const string Builder::NAME_MODE_ATOM(_("Atom"));
const string Builder::NAME_MODE_BOND(_("Bond"));
const string Builder::NAME_MODE_STRUCTLIB(_("Add Structure"));
const string Builder::NAME_MODE_SHAPE(_("Shape"));
const string Builder::s_modeText[] = {
  NAME_MODE_SELECT,
  NAME_MODE_ROTATE,
  NAME_MODE_TRANSLATE,
  NAME_MODE_ZOOM,
  NAME_MODE_ATOM,
  NAME_MODE_BOND,
  NAME_MODE_STRUCTLIB,
  NAME_MODE_SHAPE
};

const string Builder::NAME_COLUMN_TABS("Panel Tabs");
const string Builder::NAME_PROPERTY_INDEX("Property Index");
const string Builder::NAME_COLUMN_TOGGLE("Column Toggle");

const string Builder::NAME_LAYOUT_PREFIX("/PaneLayout/");

//  Key in each saved layout: the folded tools, "Atom Table|Symmetry|".
static const char LAYOUT_FOLDED[] = "FoldedTools";
const string Builder::NAME_LAYOUT_DEFAULT("Default");
const string Builder::NAME_LAYOUT_READONLY("ReadOnly");
const string Builder::NAME_LAYOUT_STRUCTLIB("StructLib");




Builder::Builder()
  : BuilderGUI(),
    WxDavAuth(),
    JMSPublisher(BUILDER),
    WxVizToolFW(),
    Listener("Builder"),
    WxVizTool(),
    FeedbackSaveHandler(),
    p_sgMgr(NULL),
    p_viewer(NULL),
    p_currentMode(ID_MODE_SELECT),
    p_currentElement("C"),
    p_currentShapes(),
    p_currentBond(1.0),
    p_xrot(NULL),
    p_yrot(NULL),
    p_zrot(NULL),
    p_viewerButton(NULL),
    p_copyBuffer(NULL),
    p_fileToolbar(NULL),
    p_modeToolbar(NULL),
    p_viewToolbar(NULL),
    p_styleToolbar(NULL),
    p_manipulatorToolbar(NULL),
    p_measureToolbar(NULL),
    p_toolbars(),
    p_fileMenu(NULL),
    p_editMenu(NULL),
    p_optionsMenu(NULL),
    p_renderMenu(NULL),
    p_buildMenu(NULL),
    p_modeMenu(NULL),
    p_measureMenu(NULL),
    p_toolMenu(NULL),
    p_toolbarMenu(NULL),
    p_propertyMenu(NULL),
    p_contextMenu(NULL),
    p_contextHistory(NULL),
    p_contextPanel(NULL),
    p_menus(),
    p_mainSizer(NULL),
    p_rotSizer(NULL),
    p_cmd(NULL),
    p_viewerEvtHandler(NULL),
    p_mgr(),
    p_toolCount(0),
    p_toolbarCount(0),
    p_pertab(NULL),
    p_structLib(NULL),
    p_standalone(false),
    p_readOnlyDisabledIds(),
    p_calculations(),
    p_constraintModels(),
    p_constraintsDirty(),
    p_constraintsPanel(NULL),
    p_calculation(NULL),
    p_commandManagers(),
    p_commandManager(NULL),
    p_dirty(),
    p_import(),
    p_lockBitmap("svg/center-view-lock.svg"),
    p_unlockBitmap("svg/center-view-unlock.svg"),
    p_orthoBitmap("svg/view-ortho.svg"),
    p_perspBitmap("svg/view-persp.svg"),
    p_centerLockButton(NULL),
    p_cameraButton(NULL),
    p_propertyPanelInfo(),
    p_panelBuildDepth(0)
{
  LiveCount::add("Builder", 1);
}



Builder::Builder( wxWindow* parent, bool standalone, wxWindowID id,
        const wxString& caption, const wxPoint& pos, const wxSize& size,
        long style )
  : BuilderGUI(),
    WxDavAuth(),
    JMSPublisher(BUILDER),
    WxVizToolFW(),
    Listener("Builder"),
    WxVizTool(),
    FeedbackSaveHandler(),
    p_sgMgr(NULL),
    p_viewer(NULL),
    p_currentMode(ID_MODE_SELECT),
    p_currentElement("C"),
    p_currentShapes(),
    p_currentBond(1.0),
    p_xrot(NULL),
    p_yrot(NULL),
    p_zrot(NULL),
    p_viewerButton(NULL),
    p_copyBuffer(NULL),
    p_fileToolbar(NULL),
    p_modeToolbar(NULL),
    p_viewToolbar(NULL),
    p_styleToolbar(NULL),
    p_manipulatorToolbar(NULL),
    p_measureToolbar(NULL),
    p_toolbars(),
    p_fileMenu(NULL),
    p_editMenu(NULL),
    p_optionsMenu(NULL),
    p_renderMenu(NULL),
    p_buildMenu(NULL),
    p_modeMenu(NULL),
    p_measureMenu(NULL),
    p_toolMenu(NULL),
    p_toolbarMenu(NULL),
    p_propertyMenu(NULL),
    p_contextMenu(NULL),
    p_contextHistory(NULL),
    p_contextPanel(NULL),
    p_menus(),
    p_mainSizer(NULL),
    p_rotSizer(NULL),
    p_cmd(NULL),
    p_viewerEvtHandler(NULL),
    p_mgr(),
    p_toolCount(0),
    p_toolbarCount(0),
    p_pertab(NULL),
    p_structLib(NULL),
    p_standalone(standalone),
    p_readOnlyDisabledIds(),
    p_calculations(),
    p_constraintModels(),
    p_constraintsDirty(),
    p_constraintsPanel(NULL),
    p_calculation(NULL),
    p_commandManagers(),
    p_commandManager(NULL),
    p_dirty(),
    p_import(),
    p_lockBitmap("svg/center-view-lock.svg"),
    p_unlockBitmap("svg/center-view-unlock.svg"),
    p_orthoBitmap("svg/view-ortho.svg"),
    p_perspBitmap("svg/view-persp.svg"),
    p_centerLockButton(NULL),
    p_cameraButton(NULL),
    p_propertyPanelInfo(),
    p_panelBuildDepth(0)
{
  LiveCount::add("Builder", 1);
  Create(parent, standalone, id, caption, pos, size, style);
}



bool Builder::Create( wxWindow* parent, bool standalone, wxWindowID id,
        const wxString& caption, const wxPoint& pos, const wxSize& size,
        long style )
{
  if (!BuilderGUI::Create(parent, id, caption, pos, size, style)) {
    wxFAIL_MSG( wxT("Builder creation failed") );
    return false;
  }

  p_standalone = standalone;
  //  Test hook (#1576): windows drawn where no layout has put them yet.
  if (const char *watch = getenv("ECCE_PAINT_WATCH")) ewxWatchPaints(this, watch);

  connectToolKitFW(this);
  setSaveHandler(this);

  p_mgr.SetManagedWindow(this);
  p_mgr.setFloatParent(this);
  p_mgr.setAfterUpdate([this]() { hideFoldedWindows(); });
  //  wxAUI caps a dock at a share of the window (a fraction well under
  //  half by default); a dragged side column may take most of it, the
  //  viewer keeping its own minimum width.
  p_mgr.SetDockSizeConstraint(0.8, 0.8);
  BuilderDockArt *art = new BuilderDockArt;
  art->setFoldedQuery([this](wxWindow *w) { return p_folded.count(w) > 0; });
  p_mgr.SetArtProvider(art);
  //  wx's own pin handler floats the pane.  wx 3.2 pushes the manager onto
  //  the frame, so ours must be on the manager to run first; wx 3.3 binds
  //  its handler on the frame instead, so ours must be there too (bound
  //  later, it runs first).  The pin event is never skipped, so the
  //  handler runs once.
  p_mgr.Bind(wxEVT_AUI_PANE_BUTTON, &Builder::OnPaneButton, this);
  Bind(wxEVT_AUI_PANE_BUTTON, &Builder::OnPaneButton, this);
  guardSashDrag();
  Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& event) {
    SGContainer *sg = p_sgMgr ? getSG() : NULL;
    SGFragment *frag = sg ? sg->getFragment() : NULL;
    event.Enable(frag && !frag->m_atomHighLight.empty());
  }, ID_SELECT_WITHIN);

  p_viewerEvtHandler = new ViewerEvtHandler(this);
  p_viewerEvtHandler->connectToolKitFW(this);
  PushEventHandler(p_viewerEvtHandler);
  Connect(wxEVT_KEY_DOWN, wxKeyEventHandler(Builder::OnKeyDown));
  //  The canvas has the focus, so the frame sees Esc only through the hook.
  Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& ev) {
    const int key = ev.GetKeyCode();
    if (getenv("ECCE_BUILDER_SCRIPT"))
      std::cerr << "BUILDER: charhook key=" << key << std::endl;
    //  Space is the viewer's alone: a button or text field keeps it.
    if (key == WXK_SPACE && dynamic_cast<SoWxRenderArea*>(wxWindow::FindFocus())
        && pauseVibrationKey())
      return;
    //  Delete reaches the frame here whatever has the focus; the accelerator
    //  alone is missed when the focused child consumes the key (#1240, #603).
    //  Editable text keeps it for editing.
    if ((key == WXK_DELETE || key == WXK_NUMPAD_DELETE) && !ev.HasModifiers()) {
      wxWindow *f = wxWindow::FindFocus();
      wxTextEntry *te = dynamic_cast<wxTextEntry*>(f);
      bool editing = f && f->IsEnabled() &&
        ((te && te->IsEditable()) || dynamic_cast<wxSpinCtrl*>(f) ||
         dynamic_cast<wxSpinCtrlDouble*>(f));
      if (!editing) { deleteSelection(); return; }
      ev.Skip();
      return;
    }
    //  Ctrl+Z likewise: the canvas takes the key before the accelerator
    //  table sees it (#1247); editShortcut leaves text fields their own undo.
    if (key == 'Z' && ev.ControlDown() && !ev.AltDown() && !ev.ShiftDown()) {
      editShortcut(ID_ACCEL_UNDO);
      return;
    }
    if (key != WXK_ESCAPE || !escapeKey()) ev.Skip();
  });
  //  The Edit > Select commands leave the keyboard in the 3-D view, so
  //  Delete acts on what they selected (#1240).  Deferred: the closing menu
  //  gives the focus back to its previous owner.
  Bind(wxEVT_MENU, [this](wxCommandEvent& ev) { ev.Skip(); focusView(); },
       ID_SELECT_MOLECULE, ID_SELECT_MOLECULE);
  for (int id : {(int)wxID_SELECTALL, ID_SELECT_SOLVENT, ID_SELECT_IONS,
                 ID_SELECT_PROTEIN, ID_SELECT_HETERO, ID_SELECT_BACKBONE,
                 ID_SELECT_SIDECHAINS, ID_SELECT_REVERSE, ID_UNSELECT})
    Bind(wxEVT_MENU, [this](wxCommandEvent& ev) { ev.Skip(); focusView(); }, id);
  Bind(wxEVT_MENU, [this](wxCommandEvent& ev) { ev.Skip(); focusView(); },
       ID_LIGAND_FIRST, ID_LIGAND_FIRST + 15);
  //  Key events go to the focused child (the 3-D canvas), never the frame,
  //  so Delete is an accelerator: deleteKey leaves editable text fields alone.
  //  The same holds for the File/Select/Mode menu shortcuts (Ctrl+S did
  //  nothing while the view had the focus).  Ctrl+X/C/V/Z are accelerators
  //  too, but go through editShortcut, which gives them to a focused text
  //  field; Ctrl+A likewise (selectAllKey).  Ctrl+Y is left out.
  wxAcceleratorEntry keys[] = {
    wxAcceleratorEntry(wxACCEL_NORMAL, WXK_DELETE, ID_ACCEL_DELETE),
    wxAcceleratorEntry(wxACCEL_NORMAL, WXK_NUMPAD_DELETE, ID_ACCEL_DELETE),
    wxAcceleratorEntry(wxACCEL_CTRL, 'N', wxID_NEW),
    wxAcceleratorEntry(wxACCEL_CTRL, 'O', wxID_OPEN),
    wxAcceleratorEntry(wxACCEL_CTRL, 'W', wxID_CLOSE),
    wxAcceleratorEntry(wxACCEL_CTRL, 'S', ID_ACCEL_SAVE),
    wxAcceleratorEntry(wxACCEL_CTRL, 'E', wxID_SAVEAS),
    wxAcceleratorEntry(wxACCEL_CTRL, 'Q', wxID_EXIT),
    wxAcceleratorEntry(wxACCEL_CTRL, 'D', wxID_DELETE),
    wxAcceleratorEntry(wxACCEL_CTRL, 'R', ID_SELECT_REVERSE),
    wxAcceleratorEntry(wxACCEL_CTRL, 'U', ID_UNSELECT),
    wxAcceleratorEntry(wxACCEL_CTRL, ',', ID_MODE_PREV),
    wxAcceleratorEntry(wxACCEL_CTRL, '.', ID_MODE_NEXT),
    wxAcceleratorEntry(wxACCEL_CTRL, 'H', wxID_HELP),
    wxAcceleratorEntry(wxACCEL_CTRL, 'X', ID_ACCEL_CUT),
    wxAcceleratorEntry(wxACCEL_CTRL, 'C', ID_ACCEL_COPY),
    wxAcceleratorEntry(wxACCEL_CTRL, 'V', ID_ACCEL_PASTE),
    wxAcceleratorEntry(wxACCEL_CTRL, 'Z', ID_ACCEL_UNDO),
    wxAcceleratorEntry(wxACCEL_CTRL, 'A', ID_ACCEL_SELECTALL),
  };
  SetAcceleratorTable(wxAcceleratorTable(sizeof(keys) / sizeof(keys[0]), keys));
  Bind(wxEVT_MENU, [this](wxCommandEvent& ev) { editShortcut(ev.GetId()); },
       ID_ACCEL_CUT, ID_ACCEL_UNDO);
  //  With no calculation behind the Builder there is nothing to save
  //  into, so Ctrl+S asks where, like Save As.
  Bind(wxEVT_MENU, [this](wxCommandEvent&) {
    const int id = dynamic_cast<DefaultCalculation*>(p_calculation)
                   ? wxID_SAVEAS : wxID_SAVE;
    wxCommandEvent ev(wxEVT_MENU, id);
    ProcessWindowEvent(ev);
  }, ID_ACCEL_SAVE);
  Bind(wxEVT_MENU, [this](wxCommandEvent&) { deleteKey(); }, ID_ACCEL_DELETE);
  Bind(wxEVT_MENU, [this](wxCommandEvent&) { selectAllKey(); }, ID_ACCEL_SELECTALL);

  TPerTab tpt;
  ShapeData shapes;
  int numAtoms = tpt.numAtoms();
  for (int ele=0; ele<numAtoms; ele++) {
    p_currentShapes[tpt.atomicSymbol(ele)] = shapes.getGeometryName(ele);
  }

  // Initialize inventor classes
  SoWx::init(this);
  ChemInit::initClasses();
  SGSelection::initClass();
  NodesInit::initClasses();
  AtomNodesInit::initClasses();
  SGFragment::initClass();
  SGContainer::initClass();
  SGContainerManager::initClass();

  initPanelMode();
  createMenus();
  createViewMenu();
  createToolbar();
  createMainPanel();
  createToolPanels();
  createReadOnlyIds();

  // Subscribe to internal eventing system
  subscribe(this);

  if (getenv("ECCE_DEVELOPER")) {
    p_cmd->setLeaveAsEnter(true);
    p_cmd->SetValue("> ");
  }
   
  // Get Registry
  ResourceDescriptor rs = ResourceDescriptor::getResourceDescriptor();
  // Set desktop icon
  ewxWindowUtils::setToolIcon(this, BUILDER);

  // create first (Default) IPropCalculation and setContext
  wxCommandEvent emptyEvent;
  OnNewClick(emptyEvent);
  p_startupContext = p_calculation->getURL().toString();

  // Cannot call this until we have an SGContainer, established by the first
  // call to setContext.  OnNewClick above calls setContext.
  restoreSettings();

  syncLassoType(p_currentMode);

  // For importing output files
  // Also called from the Organizer, but needed here for users who have
  // never run the Organizer. Added by GDB 9/22/11
  string msg = "";
  CodeChoice::upgradeOnce();
  RunMgmt::registerLocalMachine(msg);
  if (msg != "") {
    wxLogMessage("%s", msg.c_str());
  }


  return true;
}



Builder::~Builder()
{
  LiveCount::add("Builder", -1);
  InProcessTools::setClosing(this, false);   // a Quit waiting must not wait for it
  discardRefine();
  destroyOwnPropertyPanels();
  ToolTabs::release(this, false);
  p_mgr.setAfterUpdate(nullptr);   // p_folded goes before p_mgr
  unsubscribe();
  //  Not PopEventHandler: after a tab's release the AUI manager (a member,
  //  pushed again by SetManagedWindow) is on top of the stack, not this.
  if (p_viewerEvtHandler) {
    RemoveEventHandler(p_viewerEvtHandler);
    delete p_viewerEvtHandler;
  }
  //  SoWx::init pushed one on this frame; left there, ~ewxFrame's pop takes
  //  it instead of the frame's help handler.
  SoWx::release(this);
  
  if (p_copyBuffer)
    delete p_copyBuffer;

  if (p_contextHistory) {
    delete p_contextHistory;
  }

  // In one process a closed tab must free its contexts (#1136): undo
  // stacks, constraint models, the scene graphs, and the calculations this
  // Builder made itself.  Calculations from EDSIFactory belong to its pool.
  for (auto& cm : p_commandManagers) delete cm.second;
  for (Command *cmd : p_spentCommands) delete cmd;
  p_spentCommands.clear();
  p_commandManagers.clear();
  for (auto& m : p_constraintModels) delete m.second;
  p_constraintModels.clear();
  for (auto& c : p_calculations)
    if (!dynamic_cast<Resource*>(c.second)) delete c.second;
  p_calculations.clear();
  p_calculation = 0;
  p_commandManager = 0;
  // The viewer, a child destroyed after this body, keeps its own reference.
  if (p_sgMgr) p_sgMgr->unref();
  p_sgMgr = 0;

  if (p_toolLog) {
    ToolLog::unregisterTool(this);
    p_toolLog->detach();
  }
  if (!MqttLink::localDelivery()) wxLog::SetActiveTarget(NULL);
  delete p_msgs;
  // Other windows of the process (#983) may still use their configs.
  ewxConfig::flushConfigs();
  ewxConfig::closeConfig("wxbuilder.ini");
}


bool Builder::Show(bool show)
{
   if (ToolTabs::hosts(this)) {
     if (show) {
       ToolTabs::select(this);
       initShownPanels();
     }
     return true;
   }
   const bool ret = BuilderGUI::Show(show);
   if (show) initShownPanels();
   return ret;
}


void Builder::Raise()
{
  if (ToolTabs::hosts(this)) ToolTabs::select(this);
  else BuilderGUI::Raise();
}


void Builder::SetTitle(const wxString& title)
{
  BuilderGUI::SetTitle(title);
  ToolTabs::setTitle(this, title);
}


bool Builder::Destroy()
{
  destroyOwnPropertyPanels();
  ToolTabs::release(this, false);
  return BuilderGUI::Destroy();
}


/**
 * Create toolbar in code because dialog blocks doesn't provide enough
 * options and control.
 * This code was copied from generated code and then modified.
 */
void Builder::createToolbar()
{
    p_fileToolbar = new wxToolBar(this, ID_FILE_TOOLBAR, wxDefaultPosition,
            wxDefaultSize, wxTB_FLAT|wxTB_HORIZONTAL|wxNO_BORDER);
    p_fileToolbar->SetToolSeparation(0);
    p_fileToolbar->SetToolPacking(0);
    ewxBitmap::toolBitmapSize(p_fileToolbar, wxSize(22, 22));
    p_fileToolbar->AddTool(wxID_NEW, _T(""), ewxBitmap::colorIcon("svg/candidates/e/new.svg", wxSize(22, 22)), _("New"));
    p_fileToolbar->AddTool(wxID_OPEN, _T(""), ewxBitmap::colorIcon("svg/candidates/e/open.svg", wxSize(22, 22)), _("Open"));
    p_fileToolbar->AddTool(wxID_SAVE, _T(""), ewxBitmap::colorIcon("svg/candidates/e/save.svg", wxSize(22, 22)), _("Save"));
    p_fileToolbar->AddTool(wxID_SAVEAS, _T(""), ewxBitmap::colorIcon("svg/candidates/e/saveas.svg", wxSize(22, 22)), _("Save As"));
    p_fileToolbar->AddTool(wxID_UNDO, _T(""), ewxBitmap::colorIcon("svg/candidates/e/undo.svg", wxSize(22, 22)), _("Undo"));
    p_fileToolbar->AddTool(wxID_REDO, _T(""), ewxBitmap::colorIcon("svg/candidates/e/redo.svg", wxSize(22, 22)), _("Redo"));

    p_modeToolbar = new wxToolBar(this, ID_MODE_TOOLBAR, wxDefaultPosition,
            wxDefaultSize, wxTB_FLAT|wxTB_HORIZONTAL|wxNO_BORDER);
    p_modeToolbar->SetToolSeparation(0);
    p_modeToolbar->SetToolPacking(0);
    ewxBitmap::toolBitmapSize(p_modeToolbar, wxSize(22, 22));
    wxBitmapBundle selBitmap = ewxBitmap::colorIcon("svg/candidates/e/select.svg", wxSize(22, 22));
    p_modeToolbar->AddTool(ID_MODE_SELECT, _T(""), selBitmap,
                           _("Select"), wxITEM_CHECK);
    wxBitmapBundle rotBitmap = ewxBitmap::colorIcon("svg/candidates/e/rotate.svg", wxSize(22, 22));
    p_modeToolbar->AddTool(ID_MODE_ROTATE, _T(""), rotBitmap,
                           _("Rotate"), wxITEM_CHECK);
    wxBitmapBundle moveBitmap = ewxBitmap::colorIcon("svg/candidates/e/move.svg", wxSize(22, 22));
    p_modeToolbar->AddTool(ID_MODE_TRANSLATE, _T(""), moveBitmap,
                           _("Translate"), wxITEM_CHECK);
    wxBitmapBundle zoomBitmap = ewxBitmap::colorIcon("svg/candidates/e/zoom.svg", wxSize(22, 22));
    p_modeToolbar->AddTool(ID_MODE_ZOOM, _T(""), zoomBitmap,
                           _("Zoom"), wxITEM_CHECK);
    wxBitmapBundle atomBitmap = ewxBitmap::colorIcon("svg/candidates/e/element.svg", wxSize(22, 22));
    p_modeToolbar->AddTool(ID_MODE_ATOM, _T(""), atomBitmap,
                           _("Build with this element (right-click or the "
                             "element selector: choose another)"), wxITEM_CHECK);
    p_modeToolbar->AddTool(ID_MODE_ELEMENT_LIST, _T(""), elementArrowIcon(),
                           _("Element selector"), wxITEM_NORMAL);
    p_modeToolbar->AddTool(ID_MODE_SHAPE, _T(""), shapeIcon(ShapeData::tetrahedral),
                           _("Coordination geometry of atoms added in Build mode"),
                           wxITEM_NORMAL);
    wxBitmapBundle bondBitmap = ewxBitmap::colorIcon("svg/candidates/e/bond.svg", wxSize(22, 22));
    p_modeToolbar->AddTool(ID_MODE_BOND, _T(""), bondBitmap,
                           _("Draw bonds (bond kind: set in the Build panel)"),
                           wxITEM_CHECK);
    wxBitmapBundle structBitmap = ewxBitmap::colorIcon("svg/candidates/e/library.svg", wxSize(22, 22));
    p_modeToolbar->AddTool(ID_MODE_STRUCTLIB, _T(""), structBitmap,
                           _("Import from Structure Library"), wxITEM_CHECK);
    updateElementIcon();
    p_modeToolbar->ToggleTool(p_currentMode, true);
   
    p_viewToolbar = new wxToolBar(this, ID_VIEW_TOOLBAR, wxDefaultPosition,
            wxDefaultSize, wxTB_FLAT|wxTB_HORIZONTAL|wxNO_BORDER);
    p_viewToolbar->SetToolSeparation(0);
    p_viewToolbar->SetToolPacking(0);
    ewxBitmap::toolBitmapSize(p_viewToolbar, wxSize(22, 22));
    p_viewToolbar->AddTool(ViewerEvtHandler::ID_DEPTH_CUEING, _T(""),
            ewxBitmap::colorIcon("svg/candidates/e/depthcue.svg", wxSize(22, 22)),
            _("Enable/disable depth cueing"), wxITEM_CHECK);
    p_viewToolbar->AddTool(ViewerEvtHandler::ID_ENABLE_SPINNING, _T(""),
            ewxBitmap::colorIcon("svg/candidates/e/spin.svg", wxSize(22, 22)), _("Enable/disable spinning"), wxITEM_CHECK);
    wxBitmapBundle resetIcon = ewxBitmap::colorIcon("svg/candidates/e/home.svg", wxSize(22, 22));
    p_viewToolbar->AddTool(ID_TOOL_RESETVIEW, _T(""), resetIcon,
            _("Reset view (Home)"));

    p_styleToolbar = new wxToolBar(this, ID_STYLE_TOOLBAR, wxDefaultPosition,
            wxDefaultSize, wxTB_FLAT|wxTB_HORIZONTAL|wxNO_BORDER);
    p_styleToolbar->AddTool(ViewerEvtHandler::ID_SHOW_AXES, _T(""),
            ewxBitmap::colorIcon("svg/candidates/e/axes.svg", wxSize(22, 22)), _("Show/hide axis"), wxITEM_CHECK);
    p_styleToolbar->AddTool(ViewerEvtHandler::ID_SHOW_RING, _T(""),
            ewxBitmap::colorIcon("svg/candidates/e/rings.svg", wxSize(22, 22)), _("Display aromatic rings"), wxITEM_CHECK);
    p_styleToolbar->AddTool(ID_TOOL_STYLE, _T(""),
            ewxBitmap::colorIcon("svg/candidates/e/styles.svg", wxSize(22, 22)),
            _("Set global display style")); 
    p_styleToolbar->AddTool(ViewerEvtHandler::ID_BACKGROUND_COLOR, _T(""),
            ewxBitmap::colorIcon("svg/candidates/e/background.svg", wxSize(22, 22)), _("Background Color"), wxITEM_NORMAL);
    p_styleToolbar->AddTool(ViewerEvtHandler::ID_FOREGROUND_COLOR, _T(""),
            ewxBitmap::colorIcon("svg/candidates/e/textcolor.svg", wxSize(22, 22)), _("Atom Label Color"), wxITEM_NORMAL);

    p_manipulatorToolbar = new wxToolBar(this, ID_DRAGGER_TOOLBAR,
            wxDefaultPosition, wxDefaultSize,
            wxTB_FLAT|wxTB_HORIZONTAL|wxNO_BORDER);
    p_manipulatorToolbar->SetToolSeparation(0);
    p_manipulatorToolbar->SetToolPacking(0);
    ewxBitmap::toolBitmapSize(p_manipulatorToolbar, wxSize(22, 22));
    p_manipulatorToolbar->AddTool(ViewerEvtHandler::ID_MANIPULATOR_SPHERE,
            _T(""), ewxBitmap::colorIcon("svg/candidates/e/manip_sphere.svg", wxSize(22, 22)),
            _("Create Sphere Manipulator"), wxITEM_NORMAL);
    p_manipulatorToolbar->AddTool(ViewerEvtHandler::ID_MANIPULATOR_NOSPHERE,
            _T(""), ewxBitmap::colorIcon("svg/candidates/e/manip_nosphere.svg", wxSize(22, 22)),
            _("Clear Sphere Manipulator"), wxITEM_NORMAL);
    p_manipulatorToolbar->AddTool(ViewerEvtHandler::ID_MANIPULATOR_WHEEL,
            _T(""), ewxBitmap::colorIcon("svg/candidates/e/manip_wheel.svg", wxSize(22, 22)),
            _("Create Wheel Manipulator"), wxITEM_NORMAL);
    p_manipulatorToolbar->AddTool(ViewerEvtHandler::ID_MANIPULATOR_NOWHEEL,
            _T(""), ewxBitmap::colorIcon("svg/candidates/e/manip_nowheel.svg", wxSize(22, 22)),
            _("Clear Wheel Manipulator"), wxITEM_NORMAL);
    
    p_measureToolbar = new wxToolBar(this, ID_MEASURE_TOOLBAR,
            wxDefaultPosition, wxDefaultSize,
            wxTB_FLAT|wxTB_HORIZONTAL|wxNO_BORDER);
    p_measureToolbar->SetToolSeparation(0);
    p_measureToolbar->SetToolPacking(0);
    ewxBitmap::toolBitmapSize(p_measureToolbar, wxSize(22, 22));
    p_measureToolbar->AddTool(ViewerEvtHandler::ID_MEASURE_DIST, _T(""),
            ewxBitmap::colorIcon("svg/candidates/e/measure_length.svg", wxSize(22, 22)),
            _("Measure Distance"), wxITEM_NORMAL);
    p_measureToolbar->AddTool(ViewerEvtHandler::ID_MEASURE_ANGLE, _T(""),
            ewxBitmap::colorIcon("svg/candidates/e/measure_angle.svg", wxSize(22, 22)),
            _("Measure Angle"), wxITEM_NORMAL);
    p_measureToolbar->AddTool(ViewerEvtHandler::ID_MEASURE_TORSION, _T(""),
            ewxBitmap::colorIcon("svg/candidates/e/measure_torsion.svg", wxSize(22, 22)),
            _("Measure Dihedral Angle"), wxITEM_NORMAL);
    p_measureToolbar->AddTool(ViewerEvtHandler::ID_MEASURE_CLEAR, _T(""),
            ewxBitmap::colorIcon("svg/candidates/e/measure_clear.svg", wxSize(22, 22)),
            _("Measure Clear"), wxITEM_NORMAL);

    addToolBar(p_fileToolbar, NAME_TOOLBAR_FILE);
    addToolBar(p_modeToolbar, NAME_TOOLBAR_MODE);
    addToolBar(p_viewToolbar, NAME_TOOLBAR_VIEW);
    addToolBar(p_styleToolbar, NAME_TOOLBAR_STYLE);
    addToolBar(p_manipulatorToolbar, NAME_TOOLBAR_MANIPULATOR);
    addToolBar(p_measureToolbar, NAME_TOOLBAR_MEASURE);
}



void Builder::createMenus()
{
  p_fileMenu = GetMenuBar()->GetMenu(GetMenuBar()->FindMenu(_("File")));
  if (!getenv("ECCE_DEVELOPER")) {
    p_fileMenu->Delete(ID_DUMPSG);
  }
  if (isStandalone()) {
    p_fileMenu->Delete(ID_IMPORTCALC);
  }

  p_editMenu = GetMenuBar()->GetMenu(GetMenuBar()->FindMenu(_("Edit")));

  p_optionsMenu = GetMenuBar()->GetMenu(GetMenuBar()->FindMenu(_("Options")));
  ViewerEvtHandler::createOptionMenu(p_optionsMenu);

  p_renderMenu = GetMenuBar()->GetMenu(GetMenuBar()->FindMenu(_("Render")));
  ViewerEvtHandler::createRenderMenu(p_renderMenu);
  {
    // Next to View All; "Home" is the key Open Inventor viewers use for it.
    size_t pos = 0;
    if (p_renderMenu->FindChildItem(wxID_ZOOM_FIT, &pos)) pos++;
    else pos = p_renderMenu->GetMenuItemCount();
    p_renderMenu->Insert(pos, ID_TOOL_RESETVIEW, _("Reset View\tHome"),
                          _("Undo rotation and zoom; atoms are not changed"));
  }

  p_buildMenu = GetMenuBar()->GetMenu(GetMenuBar()->FindMenu(_("Build")));
  ViewerEvtHandler::createBuildMenu(p_buildMenu);
  p_buildMenu->AppendSeparator();
  p_buildMenu->Append(ID_CUT_CLUSTER, _("Cut Cluster..."),
                      _("Turn a periodic structure into a non-periodic cluster around the selected atoms"));
  Bind(wxEVT_MENU, &Builder::OnCutCluster, this, ID_CUT_CLUSTER);
  Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& event) {
    SGContainer *sg = p_sgMgr ? getSG() : NULL;
    SGFragment *frag = sg ? sg->getFragment() : NULL;
    event.Enable(frag && frag->getLattice() && !frag->m_atomHighLight.empty());
  }, ID_CUT_CLUSTER);
  p_buildMenu->Append(ID_SOLVATE, _("Solvate..."),
                      _("Fill the periodic cell, or a box around the structure, with solvent"));
  Bind(wxEVT_MENU, &Builder::OnSolvate, this, ID_SOLVATE);
  Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& event) {
    SGContainer *sg = p_sgMgr ? getSG() : NULL;
    SGFragment *frag = sg ? sg->getFragment() : NULL;
    event.Enable(frag && (frag->getLattice() || frag->numAtoms() > 0));
  }, ID_SOLVATE);
  p_buildMenu->Append(ID_WATER_SHELL, _("Complete Shell with Water..."),
                      _("Add water molecules in the free positions round a metal ion"));
  Bind(wxEVT_MENU, &Builder::OnWaterShell, this, ID_WATER_SHELL);
  p_buildMenu->Append(ID_ION_LIGANDS, _("Ligands round an Ion..."),
                      _("Put n ligands round a metal ion from random starts and find the lowest arrangement"));
  Bind(wxEVT_MENU, &Builder::OnIonLigands, this, ID_ION_LIGANDS);
  p_buildMenu->Append(ID_ION_SITES, _("Ion Sites on a Cluster..."),
                      _("Find the places where an ion settles on a rigid cluster"));
  Bind(wxEVT_MENU, &Builder::OnIonSites, this, ID_ION_SITES);
  p_buildMenu->Append(ID_ROTAMERS, _("Rotamers..."),
                      _("Turn OH, NH2, OCH3 and similar groups and find the lowest arrangement"));
  Bind(wxEVT_MENU, &Builder::OnRotamers, this, ID_ROTAMERS);

  // The choice belongs to the structure, and there are several in one window.
  Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& event) {
    SGContainer *sg = p_sgMgr ? getSG() : NULL;
    event.Check(!sg || !sg->waterIsOff());
  }, ViewerEvtHandler::ID_SHOW_WATER);

  p_modeMenu = GetMenuBar()->GetMenu(GetMenuBar()->FindMenu(_("Mode")));
  p_modeMenu->AppendRadioItem(ID_MODE_SELECT,
                              NAME_MODE_SELECT    + "\tCTRL+1");
  p_modeMenu->AppendRadioItem(ID_MODE_ROTATE,
                              NAME_MODE_ROTATE    + "\tCTRL+2");
  p_modeMenu->AppendRadioItem(ID_MODE_TRANSLATE,
                              NAME_MODE_TRANSLATE + "\tCTRL+3");
  p_modeMenu->AppendRadioItem(ID_MODE_ZOOM,
                              NAME_MODE_ZOOM      + "\tCTRL+4");
  p_modeMenu->AppendRadioItem(ID_MODE_ATOM,
                              NAME_MODE_ATOM      + "\tCTRL+5");
  p_modeMenu->AppendRadioItem(ID_MODE_BOND,
                              NAME_MODE_BOND      + "\tCTRL+6");
  p_modeMenu->AppendRadioItem(ID_MODE_STRUCTLIB,
                              NAME_MODE_STRUCTLIB + "\tCTRL+7");
  p_modeMenu->Check(p_currentMode, true);

  p_measureMenu = GetMenuBar()->GetMenu(GetMenuBar()->FindMenu(_("Measure")));
  ViewerEvtHandler::createMeasureMenu(p_measureMenu);

  p_toolMenu = GetMenuBar()->GetMenu(GetMenuBar()->FindMenu(_("Tools")));
  p_toolbarMenu = new wxMenu;
  p_toolMenu->AppendSubMenu(p_toolbarMenu, _("Toolbars"),
                            _("Show/Hide Toolbars"));
  //  Dragging a floating panel back needs a dock target, and that drag is
  //  unreliable under GTK and impossible on Wayland (#53).
  p_toolMenu->Append(ID_DOCK_FLOATING_PANELS, _("Dock Floating Panels"),
                     _("Return every floating panel to its dock"));
  Bind(wxEVT_MENU, &Builder::OnDockFloatingPanels, this,
       ID_DOCK_FLOATING_PANELS);
  Bind(wxEVT_MENU, &Builder::OnGeomConstraints, this, ID_GEOM_CONSTRAINTS);
  p_toolMenu->Append(ID_ADD_DUMMY, _("Add Dummy Atom..."),
                     _("Place a dummy atom X from the selected atoms"));
  Bind(wxEVT_MENU, &Builder::OnAddDummy, this, ID_ADD_DUMMY);
  p_toolMenu->Append(ID_ADD_SMILES, _("Add from SMILES..."),
                     _("Build a molecule from a SMILES string"));
  Bind(wxEVT_MENU, &Builder::OnAddSmiles, this, ID_ADD_SMILES);
  p_toolMenu->Append(ID_DIFFRACTION, _("Diffraction..."),
                     _("Calculated diffraction pattern of this structure or the selected atoms"));
  Bind(wxEVT_MENU, &Builder::OnDiffraction, this, ID_DIFFRACTION);
  p_toolMenu->Append(ID_REPLACE_GROUP, _("Replace Group..."),
                     _("Replace the selected terminal group by a SMILES fragment"));
  Bind(wxEVT_MENU, &Builder::OnReplaceGroup, this, ID_REPLACE_GROUP);
  p_toolMenu->Append(ID_VINA_BOX, _("Docking Box Around Selection"),
                     _("Set the AutoDock Vina search box of this calculation "
                       "around the selected atoms, plus the margin"));
  Bind(wxEVT_MENU, &Builder::OnVinaBoxFromSelection, this, ID_VINA_BOX);
  p_toolMenu->Append(ID_FIND_POCKETS, _("Find Binding Pockets"),
                     _("List the binding pockets of the receptor; choose one to "
                       "show it or to place the Vina search box"));
  Bind(wxEVT_MENU, &Builder::OnFindPockets, this, ID_FIND_POCKETS);
  p_surfMenu = new wxMenu;
  p_surfMenu->AppendCheckItem(ID_RECEPTOR_SURFACE, _("Show"),
                     _("Draw the receptor as a solvent-excluded molecular surface"));
  p_surfMenu->AppendSeparator();
  p_surfMenu->AppendRadioItem(ID_SURF_T0, _("Opaque"), _("Hides everything inside the surface"));
  p_surfMenu->AppendRadioItem(ID_SURF_T25, _("Solid (25% see-through)"));
  p_surfMenu->AppendRadioItem(ID_SURF_T60, _("See-through (60%)"),
                     _("The default: atoms and a pocket show through"));
  p_surfMenu->AppendRadioItem(ID_SURF_T80, _("Clear (80%)"));
  p_surfMenu->AppendSeparator();
  p_surfMenu->AppendRadioItem(ID_SURF_C_ELEMENT, _("Colour by Element"));
  p_surfMenu->AppendRadioItem(ID_SURF_C_RESIDUE, _("Colour by Residue Type"));
  p_surfMenu->AppendRadioItem(ID_SURF_C_POCKET, _("Colour by Pocket Lining"),
                     _("Only the pocket: its lining orange, the rest pale grey"));
  p_surfMenu->AppendSeparator();
  p_surfMenu->AppendCheckItem(ID_SURF_HILITE, _("Tint the Selected Pocket"),
                     _("Wash the selected pocket's lining in orange, over the "
                       "colouring above, so both can be seen"));
  p_surfMenuItem = p_toolMenu->AppendSubMenu(p_surfMenu, _("Receptor Surface"),
                     _("Draw the receptor as a see-through solvent-excluded surface, "
                       "so a binding pocket reads as a dent"));
  Bind(wxEVT_MENU, &Builder::OnReceptorSurface, this, ID_RECEPTOR_SURFACE);
  Bind(wxEVT_MENU, &Builder::OnReceptorSurfaceStyle, this, ID_SURF_C_POCKET);
  Bind(wxEVT_MENU, &Builder::OnReceptorSurfaceStyle, this, ID_SURF_HILITE);
  Bind(wxEVT_MENU, &Builder::OnReceptorSurfaceStyle, this, ID_SURF_T0, ID_SURF_C_POCKET);
  syncSurfaceMenu();

  p_propertyMenu = GetMenuBar()->GetMenu(
                   GetMenuBar()->FindMenu(_("Properties")));

  p_contextMenu = GetMenuBar()->GetMenu(GetMenuBar()->FindMenu(_("Context")));
  p_contextHistory = new ContextHistory(100, ID_CONTEXT_HISTORY_BASE);
  p_contextHistory->UseMenu(p_contextMenu);

  p_menus.push_back(p_fileMenu);
  p_menus.push_back(p_editMenu);
  p_menus.push_back(p_optionsMenu);
  p_menus.push_back(p_renderMenu);
  p_menus.push_back(p_buildMenu);
  p_menus.push_back(p_modeMenu);
  p_menus.push_back(p_measureMenu);
  p_menus.push_back(p_toolMenu);
  p_menus.push_back(p_toolbarMenu);
  //p_menus.push_back(p_propertyMenu);
  //p_menus.push_back(p_contextMenu);
}



void Builder::createMainPanel()
{
  // At the frame's size, not wx's 20x20 default: the raise in setContext
  // maps the frame before AUI lays the panes out, and a 20x20 layout let the
  // rotation row's wrap sizer give the X spin control 20x1 px, which GTK3
  // reports as "for_size smaller than min-size" (#995).
  wxSize start = GetClientSize();
  start.IncTo(wxSize(400, 300));
  wxPanel * mainPanel = new wxPanel(this, wxID_ANY, wxDefaultPosition, start);
  p_mainSizer = new wxBoxSizer(wxVERTICAL);
  mainPanel->SetSizer(p_mainSizer);


  p_sgMgr = new SGContainerManager();
  p_sgMgr->ref();

  p_viewer = new SGViewer(mainPanel, wxID_ANY);
  p_viewer->getSel()->addFinishCallback(&Builder::selectionChangeCB, this);
  p_viewer->getSel()->addMotionListener(this);
  p_viewer->setText("","","","");
  p_viewer->setSceneGraph(p_sgMgr);
  p_viewer->addMouseEventListener(this);


  //KLS TODO default should be SCREEN_DOOR with an override to DELAYED_ADD
  //p_viewer->setTransparencyType(SoGLRenderAction::DELAYED_ADD);
  p_viewer->setViewing(false);
  p_mainSizer->Add(p_viewer, 1, wxEXPAND|wxALL, 0);

  createRotators(mainPanel);
  
  if (getenv("ECCE_DEVELOPER")) {
    p_cmd = new ewxTextCtrl(mainPanel, ID_TEXTCTRL_CMD, _T(""),
                            wxDefaultPosition, wxDefaultSize,
                            wxTE_PROCESS_ENTER );
    p_mainSizer->Add(p_cmd, 0, wxEXPAND|wxALL, 0);
  }
   
  applyMode(ID_MODE_SELECT);   // the toolbar and panes do not exist yet

  p_mgr.AddPane(mainPanel, wxAuiPaneInfo().CenterPane().
          Name("Viewer").Caption("Viewer").CaptionVisible().
          Show().MaximizeButton()
          );
}



//  Room for "-179" and both buttons, whose width is the theme's.
static wxSize rotatorSize(const wxSpinCtrl *field)
{
  return wxSize(field->GetSizeFromTextSize(field->GetTextExtent("-179").x).x,
                -1);
}


void Builder::createRotators(wxWindow *parent)
{
  //  Where the row no longer fits the pane's width it wraps.  A box sizer
  //  squeezed the Y and Z spin controls to 0 px when the docks on both
  //  sides left the viewer narrow (classic layout, 1366x768, #839).
  p_rotSizer = new wxWrapSizer(wxHORIZONTAL);
  p_mainSizer->Add(p_rotSizer, 0, wxEXPAND|wxALL, 0);
  p_rotSizer->Add(new wxStaticText(parent, -1, "Rotation: X"), 0,
                  wxALIGN_CENTER|wxLEFT, 5);
  p_xrot = new wxSpinCtrl(parent, ID_ROT_X, "0", wxDefaultPosition,
                           wxSize(ewxBitmap::scaled(50), -1), wxSP_WRAP|wxSP_ARROW_KEYS,
                           -179, 180, 0);
  p_xrot->SetMinSize(rotatorSize(p_xrot));
  wheelTurnsField(p_xrot);
  p_rotSizer->Add(p_xrot, 0, wxALIGN_CENTER|wxALL, 0);
  p_rotSizer->Add(new wxStaticText(parent, -1, "Y"), 0,
                  wxALIGN_CENTER|wxLEFT, 5);
  p_yrot = new wxSpinCtrl(parent, ID_ROT_Y, "0", wxDefaultPosition,
                           wxSize(ewxBitmap::scaled(50), -1), wxSP_WRAP|wxSP_ARROW_KEYS,
                           -179, 180, 0);
  p_yrot->SetMinSize(rotatorSize(p_yrot));
  wheelTurnsField(p_yrot);
  p_rotSizer->Add(p_yrot, 0, wxALIGN_CENTER|wxALL, 0);
  p_rotSizer->Add(new wxStaticText(parent, -1, "Z"), 0,
                   wxALIGN_CENTER|wxLEFT, 5);
  p_zrot = new wxSpinCtrl(parent, ID_ROT_Z, "0", wxDefaultPosition,
                           wxSize(ewxBitmap::scaled(50), -1), wxSP_WRAP|wxSP_ARROW_KEYS,
                           -179, 180, 0);
  p_zrot->SetMinSize(rotatorSize(p_zrot));
  wheelTurnsField(p_zrot);
  p_rotSizer->Add(p_zrot, 0, wxALIGN_CENTER|wxALL, 0);
  p_rotSizer->AddStretchSpacer(1);

  //p_viewerButton = new ewxButton(parent, ID_CHOICE_VIEWER, "VCB");
  //p_rotSizer->Add(p_viewerButton);

  ewxBitmap centerBitmap("svg/center-view.svg");
  ewxBitmapButton * zoomFit = new ewxBitmapButton(parent, wxID_ZOOM_FIT,
          centerBitmap, wxDefaultPosition, wxDefaultSize,
          wxBU_AUTODRAW|wxNO_BORDER);
  zoomFit->setSvg("svg/center-view.svg");
  zoomFit->SetToolTip(_T("Center system"));
  p_rotSizer->Add(zoomFit, 0, wxALIGN_CENTER|wxALL, 0);

  p_centerLockButton = new ewxBitmapButton(parent,
                                           ViewerEvtHandler::ID_AUTO_NORMALIZE,
                                           p_unlockBitmap,
                                           wxDefaultPosition, wxDefaultSize,
                                           wxBU_AUTODRAW|wxNO_BORDER);
  p_centerLockButton->setSvg("svg/center-view-unlock.svg");
  p_centerLockButton->SetToolTip(_T("Auto center after each operation"));
  p_rotSizer->Add(p_centerLockButton, 0, wxALIGN_CENTER|wxALL, 0);

  ewxBitmap homeBitmap("svg/home-view.svg");
  ewxBitmapButton * homeView = new ewxBitmapButton(parent, ID_TOOL_GOHOME,
          homeBitmap, wxDefaultPosition, wxDefaultSize,
          wxBU_AUTODRAW|wxNO_BORDER);
  p_rotSizer->Add(homeView, 0, wxALIGN_CENTER|wxALL, 0);
  homeView->setSvg("svg/home-view.svg");
  homeView->SetToolTip(_T("Go to home view"));

  ewxBitmap setHomeBitmap("svg/set-home-view.svg");
  ewxBitmapButton * setHomeView = new ewxBitmapButton(parent, ID_TOOL_SETHOME,
          setHomeBitmap, wxDefaultPosition, wxDefaultSize,
          wxBU_AUTODRAW|wxNO_BORDER);
  p_rotSizer->Add(setHomeView, 0, wxALIGN_CENTER|wxALL, 0);
  setHomeView->setSvg("svg/set-home-view.svg");
  setHomeView->SetToolTip(_T("Set the home view"));

  p_cameraButton = new ewxBitmapButton(parent,
                                       ViewerEvtHandler::ID_CAMERA_TYPE,
                                       p_perspBitmap,
                                       wxDefaultPosition, wxDefaultSize,
                                       wxBU_AUTODRAW|wxNO_BORDER);
  p_rotSizer->Add(p_cameraButton, 0, wxALIGN_CENTER|wxALL, 0);
  p_cameraButton->setSvg(PERSP_SVG);
  p_cameraButton->SetToolTip(_T("Toggle between perpective and orthographic cameras "));

  ewxBitmap zoomToBitmap("svg/zoom-fit.svg");
  ewxBitmapButton * zoomTo = new ewxBitmapButton(parent, 
          ViewerEvtHandler::ID_ZOOM_TO, zoomToBitmap, wxDefaultPosition,
          wxDefaultSize, wxBU_AUTODRAW|wxNO_BORDER);
  zoomTo->setSvg("svg/zoom-fit.svg");
  zoomTo->SetToolTip(_T("Zoom to fit"));
  p_rotSizer->Add(zoomTo, 0, wxALIGN_CENTER|wxALL, 0);

  ewxBitmap zoomInBitmap("svg/zoom-in.svg");
  ewxBitmapButton * zoomIn = new ewxBitmapButton(parent, wxID_ZOOM_IN,
          zoomInBitmap, wxDefaultPosition, wxDefaultSize,
          wxBU_AUTODRAW|wxNO_BORDER);
  zoomIn->setSvg("svg/zoom-in.svg");
  zoomIn->SetToolTip(_T("Zoom in"));
  p_rotSizer->Add(zoomIn, 0, wxALIGN_CENTER|wxALL, 0);

  ewxBitmap zoomOutBitmap("svg/zoom-out.svg");
  ewxBitmapButton * zoomOut = new ewxBitmapButton(parent, wxID_ZOOM_OUT,
          zoomOutBitmap, wxDefaultPosition, wxDefaultSize,
          wxBU_AUTODRAW|wxNO_BORDER);
  zoomOut->setSvg("svg/zoom-out.svg");
  zoomOut->SetToolTip(_T("Zoom out"));
  p_rotSizer->Add(zoomOut, 0, wxALIGN_CENTER|wxALL, 0);
}



void Builder::createToolPanels()
{
  p_contextPanel = new ContextPanel(this);
  addToolPanel(p_contextPanel, NAME_TOOL_CONTEXT, false);

  p_pertab = new MiniPerTab(this, -1);
  //  A callback, not a cast: the pane can float in a frame of its own.
  p_pertab->setRefineHandler([this]() {
    if (refineBusy()) cancelRefine(); else startRefine(true);
  });
  {
    string tip;
    p_pertab->refineButton()->Enable(refineOffered(tip));
    p_pertab->refineButton()->SetToolTip(wxString::FromUTF8(tip.c_str()));
  }
  // alwaysFixed=false: Build's fixed size (the default) is locked in at
  // construction time and never revisited, but its content (12 element
  // buttons + Add H/Del H row) can need more vertical room than that --
  // seen live as buttons clipped/inaccessible with no way to resize the
  // pane to reveal them. Same fix already applied to Atom Table/Residue
  // Table/Log below, for the same reason.
  addToolPanel(p_pertab, NAME_TOOL_BUILD, true, false);

  CoordPanel * coordtools = new CoordPanel(this);
  addToolPanel(coordtools, NAME_TOOL_COORDINATES);

  SelectionPanel * seltools = new SelectionPanel(this);
  addToolPanel(seltools, NAME_TOOL_SELECTION, false);

  AtomTable *geomtable = new AtomTable(this,-1);
  addToolPanel(geomtable, NAME_TOOL_ATOM_TABLE, false, false);
  p_mgr.GetPane(NAME_TOOL_ATOM_TABLE).Left();

  ResidueTable *residuetable = new ResidueTable(this,-1);
  addToolPanel(residuetable, NAME_TOOL_RESIDUE_TABLE, false, false);
  p_mgr.GetPane(NAME_TOOL_RESIDUE_TABLE).Left();

  SymmetryPanel *symmetry = new SymmetryPanel(this,-1);
  addToolPanel(symmetry, NAME_TOOL_SYMMETRY);

  Dna *dna = new Dna(this, -1);
  addToolPanel(dna, NAME_TOOL_DNA_BUILDER);

  Peptide *peptide = new Peptide(this, -1);
  addToolPanel(peptide, NAME_TOOL_PEPTIDE_BUILDER);

  PBC *pbc = new PBC(this,-1);
  addToolPanel(pbc, NAME_TOOL_PBC, false);

  LayerBuilder *layers = new LayerBuilder(this);
  addToolPanel(layers, NAME_TOOL_LAYER, true);

  //  The cell of a new crystal is drawn, whether the Periodic Builder is
  //  open or not.
  PolymerPanel *polymer = new PolymerPanel(this, [this, pbc](bool hasCell) {
    pbc->showLattice(hasCell);
    getViewer().viewAll();
  });
  addToolPanel(polymer, NAME_TOOL_POLYMER, true);

  Slice *slice = new Slice(this,-1);
  addToolPanel(slice, NAME_TOOL_SLICER, false);

  p_clipPanel = new ClipPlanePanel(this, [this]() { return getSG(); });
  addToolPanel(p_clipPanel, "Clipping plane", false);

  p_constraintsPanel = new GeomConstraintsPanel(this);
  addToolPanel(p_constraintsPanel, NAME_TOOL_CONSTRAINTS, false, false);

  p_fragmentsPanel = new FragmentsPanel(this);
  addToolPanel(p_fragmentsPanel, NAME_TOOL_FRAGMENTS, false, false);
  //  A new window counts as shown until the first layout: the structure
  //  would fill the unseen panel, and its new width draw the view twice more.
  p_fragmentsPanel->Hide();
  p_fragmentsPanel->onResize([this]() { updatePanes(); });

  p_toolMenu->AppendSeparator();

  ewxTextCtrl * log = new ewxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
          wxDefaultSize, wxTE_MULTILINE|wxTE_READONLY|wxSUNKEN_BORDER);
  //  The log target is process-wide: in one process (#983) the Organizer's
  //  ToolLog sends this tool's messages here, never to a modal box (#1123).
  if (ToolLog::installed()) {
    p_toolLog = new ewxLogTextCtrl(log, GetStatusBar());
    ToolLog::registerTool(this, p_toolLog);
  } else if (!MqttLink::localDelivery())
    delete wxLog::SetActiveTarget(new ewxLogTextCtrl(log, GetStatusBar()));
  addToolPanel(log, NAME_TOOL_LOG, false, false);
  //  In the one-column layouts the log lives collapsed to its caption bar.
  //  It does not open by itself when written to: that resized the viewer
  //  under the user (on XWayland the scene was then drawn offset), and
  //  the message is shown in the status bar anyway.

  if (getenv("ECCE_DEVELOPER")) {
    p_toolMenu->AppendCheckItem(ID_SHOW_CMD, NAME_TOOL_COMMAND_LINE, "");
  }

  p_structLib = new StructLib(this);
  p_structLib->configure();
  wxAuiPaneInfo pinfo;
  pinfo.Name(NAME_TOOL_STRUCTLIB).Caption(NAME_TOOL_STRUCTLIB)
          .Show(false).CaptionVisible(true).Right().Resizable(true);
  p_mgr.AddPane(p_structLib, pinfo);
  p_structureNames.insert(NAME_TOOL_STRUCTLIB);

  //  The two tab buttons that head the one-column layouts, and the list
  //  that heads the Properties tab in the list + detail layout.  Both are
  //  ordinary panes, hidden unless the layout uses them.
  p_tabsPanel = new wxPanel(this, wxID_ANY);
  wxBoxSizer *tabRow = new wxBoxSizer(wxHORIZONTAL);
  const char *tabNames[2] = { "Structure", "Properties" };
  for (int t = 0; t < 2; ++t) {
    p_tabButtons[t] = new wxToggleButton(p_tabsPanel, wxID_ANY, tabNames[t]);
    p_tabButtons[t]->Bind(wxEVT_TOGGLEBUTTON, [this, t](wxCommandEvent&) {
      CallAfter([this, t]() { setColumnTab(t, true); });
    });
    tabRow->Add(p_tabButtons[t], 1, wxEXPAND | wxALL, 2);
  }
  p_tabsPanel->SetSizer(tabRow);
  //  Windows reports a best height that clips the text once the display is
  //  scaled, so the height comes from the extent of the font actually used
  //  plus padding in DIPs.  Unchanged (34 px) at 100 %.
  int tabH = 34;
  if (ewxBitmap::dpiScale() > 1 || GetContentScaleFactor() > 1.05) {
    //  Padding around the text: 8 DIP above and below, 12 left and right.
    const int textH = p_tabButtons[0]->GetTextExtent("Wg").y;
    const int btnH = std::max(p_tabButtons[0]->GetBestSize().y,
                              textH + 2 * FromDIP(8));
    for (int t = 0; t < 2; ++t) {
      const int btnW = std::max(p_tabButtons[t]->GetBestSize().x,
          p_tabButtons[t]->GetTextExtent(tabNames[t]).x + 2 * FromDIP(12));
      p_tabButtons[t]->SetMinSize(wxSize(btnW, btnH));
    }
    tabH = std::max(ewxBitmap::scaled(34), btnH + 4 + 2 * FromDIP(4));
  }
  p_tabsPanel->SetMinSize(wxSize(ewxBitmap::scaled(200), tabH));
  //  AUI's caption bar keeps its 17 px at any text size.
  if (ewxBitmap::dpiScale() > 1) {
    wxAuiDockArt *art = p_mgr.GetArtProvider();
    wxClientDC dc(this);
    dc.SetFont(art->GetFont(wxAUI_DOCKART_CAPTION_FONT));
    const int need = dc.GetTextExtent("Wg").y + ewxBitmap::scaled(6);
    if (need > art->GetMetric(wxAUI_DOCKART_CAPTION_SIZE))
      art->SetMetric(wxAUI_DOCKART_CAPTION_SIZE, need);
  }
  wxAuiPaneInfo tabInfo;
  tabInfo.Name(NAME_COLUMN_TABS).CaptionVisible(false).Right().Layer(1)
         .Position(0).Fixed().Floatable(false).Movable(false)
         .CloseButton(false).PaneBorder(false).Gripper(false)
         .MinSize(p_tabsPanel->GetMinSize())
         .BestSize(p_tabsPanel->GetMinSize()).Show(false);
  tabInfo.dock_proportion = 1;
  p_mgr.AddPane(p_tabsPanel, tabInfo);

  p_index = new PropertyIndexPanel(this);
  p_index->setSelectHandler([this](const string& name) {
    CallAfter([this, name]() { selectDetail(name); });
  });
  wxAuiPaneInfo indexInfo;
  indexInfo.Name(NAME_PROPERTY_INDEX).Caption("Properties").CaptionVisible(true)
           .Right().Layer(1).Position(1).Resizable(true).CloseButton(false)
           .Floatable(false).MinSize(ewxBitmap::scaled(wxSize(200, 150)))
           .BestSize(ewxBitmap::scaled(wxSize(400, 230))).Show(false);
  indexInfo.dock_proportion = 1;   // sized to its rows: sizeIndexPane
  p_mgr.AddPane(p_index, indexInfo);

  //  The arrow on the border between the viewer and the column: a thin
  //  fixed pane of its own in the innermost right-hand layer, so it stays
  //  put when the column behind it is hidden.
  p_togglePanel = new wxPanel(this, wxID_ANY);
  p_toggleButton = new wxBitmapButton(p_togglePanel, wxID_ANY,
      wxArtProvider::GetBitmap(wxART_GO_FORWARD, wxART_BUTTON),
      wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT | wxBORDER_NONE);
  //  The arrow is its own bitmap plus a margin: the theme's button padding
  //  made the strip beside the viewer wider than a sash.
  const wxSize arrow = p_toggleButton->GetBitmap().GetSize();
  p_toggleButton->SetMinSize(wxSize(arrow.x + 4, arrow.y + 8));
  p_toggleButton->SetToolTip(_("Hide the side panels"));
  p_toggleButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    CallAfter([this]() { setColumnCollapsed(!p_columnHidden); });
  });
  wxBoxSizer *toggleCol = new wxBoxSizer(wxVERTICAL);
  toggleCol->AddStretchSpacer(1);
  toggleCol->Add(p_toggleButton, 0, wxALIGN_CENTER_HORIZONTAL);
  toggleCol->AddStretchSpacer(1);
  p_togglePanel->SetSizer(toggleCol);
  const wxSize toggleSize(arrow.x + 4, 40);
  p_togglePanel->SetMinSize(toggleSize);
  wxAuiPaneInfo toggleInfo;
  toggleInfo.Name(NAME_COLUMN_TOGGLE).CaptionVisible(false).Right().Layer(0)
            .Position(0).Fixed().Floatable(false).Movable(false)
            .CloseButton(false).PaneBorder(false).Gripper(false)
            .MinSize(toggleSize).BestSize(toggleSize);
  p_mgr.AddPane(p_togglePanel, toggleInfo);

  createDisplayPanel();
  applyGeometry();
}



void Builder::createReadOnlyIds()
{
  p_readOnlyDisabledIds.insert(ID_IMPORT);
  p_readOnlyDisabledIds.insert(ID_IMPORT_DATABASE);
  p_readOnlyDisabledIds.insert(ID_ADD_DUMMY);
  p_readOnlyDisabledIds.insert(ID_ADD_SMILES);
  p_readOnlyDisabledIds.insert(ID_REPLACE_GROUP);
  p_readOnlyDisabledIds.insert(ID_CUT_CLUSTER);
  p_readOnlyDisabledIds.insert(ID_SOLVATE);
  p_readOnlyDisabledIds.insert(ID_ROTAMERS);
  p_readOnlyDisabledIds.insert(ID_WATER_SHELL);
  p_readOnlyDisabledIds.insert(ID_ION_LIGANDS);
  p_readOnlyDisabledIds.insert(ID_ION_SITES);

  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_CLEAN_COORD);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_ADD_H);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_DEL_H);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_GENERATE_BOND);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_CLEAR_RESIDUE);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_MAKE_RESIDUE);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_CENTER_X);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_CENTER_Y);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_CENTER_Z);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_CENTER_XYZ);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_ORIENT);

  p_readOnlyDisabledIds.insert(ID_MODE_ATOM);
  p_readOnlyDisabledIds.insert(ID_MODE_ELEMENT_LIST);
  p_readOnlyDisabledIds.insert(ID_MODE_SHAPE);
  p_readOnlyDisabledIds.insert(ID_MODE_BOND);
  p_readOnlyDisabledIds.insert(ID_MODE_STRUCTLIB);
  
  p_readOnlyDisabledIds.insert(ID_DRAGGER_TOOLBAR);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_MANIPULATOR_SPHERE);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_MANIPULATOR_NOSPHERE);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_MANIPULATOR_WHEEL);
  p_readOnlyDisabledIds.insert(ViewerEvtHandler::ID_MANIPULATOR_NOWHEEL);
}



/**
 * Create the IPropCalculation object from the given url.
 */
IPropCalculation* Builder::createCalculation(const string& url)
{
  // A local calculation is a directory (FileEDSI) anywhere on disk, a
  // structure a file; only a path that is neither is refused here.
  if (url != DefaultCalculation::nextURL() && EcceURL(url).isLocal()) {
    string path = EcceURL(url).getFile();
    if (!wxFileExists(path) && !wxDirExists(path)) return NULL;
  }
  return CalculationFactory::open(url);
}



void Builder::reportError(const string& msg)
{
  showMessage(msg, true);
  wxBell();
}


void Builder::interpretCommand(const string& command)
{
   try {
      Command *cmd = createCommand(command);
      execute(cmd);
      vector<string> notes = CifIO::takeWarnings();
      for (size_t i = 0; i < notes.size(); i++) showMessage(notes[i]);
    } catch (EcceException& ex) {
      reportError(ex.what());
    }
}

/**
 * An initial cut at a command interpreter.
 * The real implementation will:
 *   . rely on a text file of command names/classes to generate some code
 *   . support a list of all commands
 *   . support list of parameter names and types
 * One tricky thing is the use of parameters that have no value.
 *   e.g. select all
 */
Command *Builder::createCommand(const string& input)
{
   Command *cmd = 0;
   string cmdname;
   string myinput;
   if (input[0] == '>') {
      myinput = input.substr(1);
   } else {
      myinput = input;
   }
   myinput = STLUtil::trim(myinput);
   size_t space = myinput.find(" ");
   if (space > 0) {
     cmdname = myinput.substr(0,space);
   } else {
     cmdname = myinput;
   }
   if (cmdname != "") {
     //cout << "cmdname=" << cmdname << "!" << endl;
     if (cmdname == "open" || cmdname == "import") {
        cmd = new AddFragmentCmd(cmdname, getSG());
     } else if (cmdname == "clear") {
        cmd = new NewFragmentCmd(cmdname, getSG());
     } else if (cmdname == "add") {
        cmd = new AtomEditCmd(cmdname, getSG());
     } else if (cmdname == "depthcue") {
        cmd = new DepthCueCmd(cmdname, getSG());
     } else if (cmdname == "select") {
        cmd = new SelectCmd(cmdname, getSG());
     } else if (cmdname == "selectall") {
        cmd = new SelectAllCmd(cmdname, getSG());
     } else if (cmdname == "unselect") {
        cmd = new UnselectCmd(cmdname, getSG());
     } else if (cmdname == "centerview") {
        cmd = new CenterViewCmd(cmdname, p_viewer);
     } else if (cmdname == "center") {
        cmd = new CenterCmd(cmdname, getSG());
     } else if (cmdname == "distort") {
        cmd = new DistortBondsCmd(cmdname, getSG());
     } else if (cmdname == "takecoords") {
        cmd = new TakeCoordsCmd(cmdname, getSG());
     } else if (cmdname == "addh") {
        cmd = new HydrogensCmd(cmdname, getSG());
     } else if (cmdname == "removeh") {
        cmd = new RmHydrogensCmd(cmdname, getSG());
     } else {
        throw EcceException(string("Command not defined: ") + cmdname,WHERE);
     }

     string args;
     if (space != string::npos) {
        args = myinput.substr(space);
     }
     cmd->parse(args);
     //cout << *cmd << endl;
   } else {
      throw EcceException("No command specified."  ,WHERE);
      
   }
   return cmd;
}


/**
 *
 */
Command * Builder::createModeCommand(int modeId)
{

  Command * cmd = 0;

  switch (modeId) {
  case ID_MODE_SELECT:
    // No need to do anything here!
    break;
  case ID_MODE_ATOM:
    {
      string codeName;
      if (p_currentElement == "X" && !dummyAtomsSupported(codeName)) {
        showMessage(codeName + " does not support dummy atoms, so none is "
                    "added. Choose another element.", true);
        break;
      }
      try {
        int resIdx = checkResidueEditing();
        cmd = new AtomEditCmd("add", getSG());
        float x,y,z;
        p_viewer->getSel()->getPickCoords(x,y,z);
        cmd->getParameter("x")->setDouble(x);
        cmd->getParameter("y")->setDouble(y);
        cmd->getParameter("z")->setDouble(z);
        cmd->getParameter("elem")->setString(p_currentElement);
        cmd->getParameter("geom")->setString(p_currentShapes[p_currentElement]);
        cmd->getParameter("bondOrder")->setDouble(TBond::Single);
        cmd->getParameter("resIndex")->setInteger(resIdx);
      } catch (CancelException) {}
      //  A cancelled residue prompt adds nothing (it fell into Bond mode).
      break;
    }
  case ID_MODE_BOND:
    cmd = new BondEditCmd("bond", getSG());
    cmd->getParameter("order")->setDouble(p_currentBond);
    //  A Metal bond is never aligned (a pi ligand is placed over its site).
    if (p_currentBond != TBond::Metal &&
        !(getSG()->getFragment()->onSameMolecule())) {
      ewxMessageDialog mdlg(this, 
                            "The current selections are from two molecules.\n"
                            "Do you want to align them along the new bond?",
                            "Align molecules?",
                            wxYES_NO|wxYES_DEFAULT|wxICON_QUESTION);
      cmd->getParameter("orient")->setBoolean(mdlg.ShowModal() == wxID_YES);
    }
    break;
  case ID_MODE_STRUCTLIB:
    {
      Fragment *frag = p_structLib->getSelectedFragment();
      if (!frag) {
        // Report no selection in struct lib error
        ewxMessageDialog mdlg(this,
                              "Please select a structure from the Structure "
                              "Library first.",
                              "No Structure Seleted!",
                              wxOK|wxICON_EXCLAMATION);
        mdlg.ShowModal();
        break;
      }

      cmd = new AddFragmentCmd("Add Structure", getSG());
      ostringstream os;
      frag->dumpMVM(os, true);
      cmd->getParameter("mvmStream")->setString(os.str());
      cmd->getParameter("conatom")->setInteger(p_structLib->getSelectedAtom());
      cmd->getParameter("streamType")->setString("MVM");
      cmd->getParameter("genBondOrders")->setBoolean(false);
      float x,y,z;
      p_viewer->getSel()->getPickCoords(x,y,z);
      cmd->getParameter("x")->setDouble(x);
      cmd->getParameter("y")->setDouble(y);
      cmd->getParameter("z")->setDouble(z);
      break;
    }
    

      
     /*
   case mbFreeBond:
     // @todo Create MetalPiBondCmd here
     break;
   case mbMove:
     break;
   case mbRotate:
     break;
   case mbLength:
     break;
   case mbAngle:
     break;
   case mbTorsion:
     break;
       Should never reach here since createModeCommand won't be called for
       these viewing modes.
       case mbCamRotate:
       case mbCamTranslate:
       case mbCamZoom:
       break;
   case mbGhost:
     break;
   case mbStructure:
     break;
   case mbLine:
     break;
     */
  }
  
  return cmd;
}


int Builder::checkResidueEditing()
{
   int resIndex = -1;
   SGFragment *frag = getSG()->getFragment();
   if (frag->numResidues() > 0 && frag->editResidueIndex() < 0) {
     ResidueIndexPrompt prompt(this);
     prompt.connectToolKitFW(this);
     if (p_viewer->getSel()->isFreePick()) {
       prompt.setInsertResidue();  // as default choice
     } else {
       prompt.setSelectResidue();  // as default choice
     }
     if (prompt.ShowModal() == wxID_OK) {
       resIndex = prompt.getResidueIndex();
       char buf[32];
       sprintf(buf,"%d",resIndex);
       if (prompt.isSelectResidue()) {
         getSG()->getFragment()->editResidueMode(true,resIndex);
         Event notify("ResEditIndexChange",buf);
         EventDispatcher::getDispatcher().publish(notify);
       } else if (prompt.isDeleteResidue()) {
         Command * cmd = new ClearResidueInfoCmd("Clear residue info",getSG());
         execute(cmd);
       } else if (prompt.isInsertResidue()) {
         string name = prompt.getResidueName();
         Command * cmd = new InsertResidueCmd("Insert residue",getSG());
         cmd->getParameter("name")->setString(name);
         cmd->getParameter("index")->setInteger(resIndex);
         execute(cmd);
         // Automatically make this new residue our current edit residue
         getSG()->getFragment()->editResidueMode(true,resIndex);
         Event notify("ResEditIndexChange",buf);
         EventDispatcher::getDispatcher().publish(notify);
       }
     } else {
       throw CancelException(WHERE);
     }
   }
   return resIndex;
}


/**
 * Set the builder in stand alone mode
 */
void Builder::setStandalone(bool standalone)
{
  p_standalone = standalone;
}


/**
 * Return true if the builder is in stand alone mode
 */
bool Builder::isStandalone()
{
  return p_standalone;
}


namespace {

//  The dispatcher is process-wide and a change event carries no sender, so
//  every Builder tab hears the others' edits and loads. The Builder that is
//  publishing marks itself here; eventMCB of any other Builder then leaves
//  its own dirty flag alone. Null (a panel publishing directly) = no scoping.
//  GUI thread only, as the mark is hidden state.
Builder *g_publishingBuilder = 0;

class PublishingBuilderMark
{
public:
  explicit PublishingBuilderMark(Builder *b) : p_prev(g_publishingBuilder)
  {
    if (!wxIsMainThread()) {
      wxLogWarning("Builder change-event mark set off the GUI thread");
      wxFAIL_MSG("Builder publishing mark is GUI-thread only");
    }
    g_publishingBuilder = b;
  }
  ~PublishingBuilderMark() { g_publishingBuilder = p_prev; }
private:
  Builder *p_prev;
  PublishingBuilderMark(const PublishingBuilderMark&);
  PublishingBuilderMark& operator=(const PublishingBuilderMark&);
};

}

// Results are opened to be looked at: an empty view alone looks as if the
// request had failed. A calculation still being set up may be empty.
bool Builder::lacksStructure()
{
  return p_calculation && !dynamic_cast<DefaultCalculation*>(p_calculation) &&
         (p_viewerApp || isReadOnly()) && getSG() &&
         getSG()->getFragment()->numAtoms() == 0;
}


/**
 * Main url context method.
 * Doesn't matter whether the current context has changed since we're not
 * removing it.
 */
void Builder::setContext(const string& url, const bool& force)
{
  // The results of a run or an import can be stored after its Viewer was
  // opened; asked for again, an empty view reads them.
  const bool wasEmpty = p_calculation && p_calculation->getURL()==url && lacksStructure();
  const bool replaced = p_structureReplaced.erase(url) > 0;
  const bool reload = force || wasEmpty || replaced;
  PublishingBuilderMark publishing(this);
  wxBusyCursor busy;
  BuilderRedrawHold hold(this);
  //  Each command below asks for a drawing, seconds for a large structure.
  SGViewer::DrawHold drawHold(*p_viewer);
  //  Creating/re-docking this calculation's property panels must not
  //  hand any of them the 3-D viewer -- see OnChildFocus() (#111).
  PanelBuildGuard buildGuard(p_panelBuildDepth);
  bool newContext = false;

  // Make sure it is raised/uniconified for popup dialogs
  if (!p_quietReload) ewxRaiseWindow(this);

  if (p_calculation) {
    if (p_calculation->getURL()==url && !reload) {
      // Bail if already in context
      return;
    }
    // unset focus of all viz prop panels, if we have any for the last context
    // this fixes seg fault if we're animating a trj, geom trace, vib, etc
    set<VizPropertyPanel*> vizpanels =
            VizPropertyPanel::getPanels(p_calculation->getURL(), "", this);
    set<VizPropertyPanel*>::iterator vizpanel;
    for (vizpanel = vizpanels.begin();
         vizpanel != vizpanels.end();
         ++vizpanel) {
      (*vizpanel)->setFocus(false);
      wxAuiPaneInfo &pane = p_mgr.GetPane(*vizpanel);
      if (pane.IsOk()) {
        // NOTE: wxAuiPaneInfo::Focus() (ewxAUI addition) has no stock
        // wx3.2 equivalent and is dropped here - see EwxAuiCompat.H.
        p_propertyPanelInfo[pane.window] = paneInfoForSave(pane);
      }
    }
  }

  //  Each calculation opens on the tab its state calls for (refreshColumn):
  //  Properties with results, Structure without.
  p_columnTabChosen = false;

  // We don't allow struct lib mode across context switches
  if (p_currentMode == ID_MODE_STRUCTLIB) {
    setMode(ID_MODE_SELECT);
  }

  // If experiment was not previously opened, create it
  if (p_calculations.find(url) == p_calculations.end()) {
    newContext = true;
    // create the IPropCalculation and CommandManager objects
    IPropCalculation *calc = createCalculation(url);
    if (!calc) {
      wxLogError("There was an error parsing %s or it does not exist.",
                 url.c_str());
      return;
    }
    p_calculation = p_calculations[url] = calc;
    p_commandManager = p_commandManagers[url] = new CommandManager(url, 1000);
    p_sgMgr->setSceneGraph(url);

    // append to Context menu
    p_contextHistory->SetContext(url);
  } else {
    // Set experiment, command manager, and scene graph appropriately
    p_calculation = p_calculations[url];
    p_commandManager = p_commandManagers[url];
    p_sgMgr->setSceneGraph(url);
    //  All structures share one camera: a line and what is not one each get
    //  their own view again, a view the user turned stays.
    SoCamera *cam = p_viewer->getCamera();
    if (!reload && cam &&
        (cam->orientation.getValue().equals(p_lineView, 1e-4f) ||
         cam->orientation.getValue().equals(p_viewBeforeLine, 1e-4f)))
      startView();
  }

  if (newContext || reload) {
    // add fragment to scene graph, if one exists
    // NOTE: why do this if its a new context??
    Command *cmd = new NewFragmentCmd("Clear", getSG());
    execute(cmd);
    SGFragment *frag = getSG()->getFragment();
    bool solventFlag = false;

    // Use the ShowFragCmd to load the last geometry
    // Should be ok in normal builder mode since if there are no geometries,
    // we'll get the default geometry.
    cmd = new ShowFragCmd("Load", getSG(), p_calculation);
    cmd->getParameter("index")->setInteger(-1);
    BeadFile::takeMessage();
    execute(cmd);
    const string beadNote = BeadFile::takeMessage();
    if (!beadNote.empty()) showMessage(beadNote);
    if (getSG()->getFragment()->numAtoms() > 0) {

      solventFlag = createSolventSoluteStyles(*(getSG()->getFragment()));
      getSG()->updateColorNodes();

      // TODO?? this is stuff from v4, not sure if it's relevent now
      // re-execute CmdAtomLabels?

      string ename = "GeomChange";
      if (frag->numResidues() > 0) ename = "ResidueChange";
      Event event(ename);
      EventDispatcher::getDispatcher().publish(event);

      center();
      startView();
      //  Looking at a finished structure must not add atoms by accident.
      if (p_currentMode == ID_MODE_ATOM || p_pendingMode == ID_MODE_ATOM)
        startInMode(ID_MODE_SELECT);
    } else if (!isReadOnly()) {
      //  An empty structure shows its element highlighted in the Build
      //  panel; a click in the viewer must then place that element.
      startInMode(ID_MODE_ATOM);
    }

    // restore default styles
    // GDB 3/7/08 conditionalize restoring the display style preference
    // because it will override the solute/solvent style otherwise
    if (!solventFlag) {
      ewxConfig *config = ewxConfig::getConfig("wxbuilder.ini");
      p_viewerEvtHandler->restoreSettings(config);
    }

    // Clear any initialization commands and dirty state
    getCM()->clearCommands();
    setDirty(false);
    setImport(false);

    // A structure that carries a cell shows it, without the Periodic
    // Builder open (the Viewer of a Prepare has no use for the panel).
    PBC *pbcPanel = dynamic_cast<PBC*>(p_mgr.GetPane(NAME_TOOL_PBC).window);
    // A crystal without bonds starts with its box at the origin, so the
    // atoms on the cell boundary land on it (#859); molecules in a box
    // keep the box centred on them.
    {
      SGFragment *lf = getSG()->getFragment();
      if (lf->getLattice() && lf->numAtoms() > 0 && lf->numBonds() == 0)
        lf->getLattice()->setCentering(false);
    }
    if (pbcPanel && getSG()->getFragment()->getLattice()) {
      pbcPanel->showLattice(true);
      pbcPanel->indicateCentering();
    }

    // The constraints follow the atoms of this fragment from here on.
    const string ctxUrl = p_calculation->getURL().toString();
    delete p_constraintModels[ctxUrl];
    p_constraintModels.erase(ctxUrl);
    p_constraintsDirty[ctxUrl] = false;
    if (dynamic_cast<ChemistryTask*>(p_calculation)) constraintModel(true);
  }

  //  The last message was about the structure shown before.
  if (p_constraintsPanel) p_constraintsPanel->clearMessage();
  if (p_constraintsPanel && p_constraintsPanel->IsShown())
    p_constraintsPanel->refresh();
  if (p_fragmentsPanel && p_fragmentsPanel->IsShown())
    p_fragmentsPanel->refresh();

  p_contextPanel->SetContext(url);
  updateContextPane();

  applySceneGraphSettings();

  //  The log still ends with "There is no structure to show".
  if (wasEmpty && !lacksStructure())
    showMessage("The structure is stored now: " +
                std::to_string(getSG()->getFragment()->numAtoms()) + " atoms.");
  if ((newContext || reload) && getSG()->numHiddenWater() > 0)
    showMessage("Water is hidden so that the rest can be seen (" +
                std::to_string(getSG()->numHiddenWater()) + " of " +
                std::to_string(getSG()->getFragment()->numAtoms()) +
                (getSG()->getFragment()->numBeads() > 0 ? " beads" : " atoms") +
                "). Options > Show Water shows it.");
  if (lacksStructure()) {
    string name = url;
    while (!name.empty() && name.back() == '/') name.pop_back();
    showMessage("There is no structure to show: none is stored for " +
                name.substr(name.rfind('/') + 1) + ".");
  }

  // Refresh the GUI based on the current IPropCalculation/Job contexts

  ewxTool::setContext(url);

  updateUndoMenus();
  updateSave();
  updateResource();
  updateReadOnly(true);
  updatePropertyMenus();
  updateMenus();
  updateViewerText();

  // Refresh Tool panels
  EventDispatcher::getDispatcher().publish(Event("UpdateUI"));
  updateVinaBox();
  vinaSelectStoredLigand();

  // auto-open single panels
  set<PropertyPanel*> panels =
          PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
  if (panels.size() == 1) {
    bool doOpen = false;
    TaskJob * taskjob = dynamic_cast<TaskJob*>(p_calculation);
    if (taskjob) {
      if (taskjob->getState() >= ResourceDescriptor::STATE_COMPLETED) {
        doOpen = true;
      }
    } else {
      doOpen = true;
    }
    if (doOpen) {
      wxAuiPaneInfo &info = p_mgr.GetPane(*panels.begin());
      if (info.IsOk()) {
        info.Show();
        if (p_panelMode == PANELS_DETAIL &&
            paneGroup(info) == GROUP_PROPERTIES) {
          setDetail(info.window);
        }
        p_stayCollapsed = true;   // opening a calculation is not a request
        updatePanes(true); // TODO is this needed yet or can it wait?
        p_stayCollapsed = false;
      }
    }
  }

  // The blank structure the Builder starts with is only a placeholder: once a
  // real structure is opened and the blank one is still untouched, drop it.
  if (newContext && !p_startupContext.empty() &&
      p_startupContext != url) {
    const string blank = p_startupContext;
    p_startupContext.clear();
    map<string, IPropCalculation*>::iterator it = p_calculations.find(blank);
    if (it != p_calculations.end() && p_calculations.size() > 1 &&
        dynamic_cast<DefaultCalculation*>(it->second) &&
        !dynamic_cast<DefaultCalculation*>(p_calculation) &&
        !isDirty(it->second)) {
      doClose(blank, false);
    }
  }
}



/**
 * Given the NWChem selection string, select/highlight atoms.  This clears any
 * previous selection so that this is more intuitive for the user.
 */
void Builder::showSelectionFromNWChemString(string selection)
{
  Command * cmd;
  cmd = new UnselectCmd("unselect", getSG());
  execute(cmd);
  cmd = new SelectCmd("select", getSG());
  cmd->getParameter("NWChemSelection")->setString(selection);
  execute(cmd);
}


/**
 * Just forward this to a Builder member function.
 */
void Builder::selectionChangeCB(void *  data, ChemSelection * sel)
{
  if (!internalSelect) {
    ((Builder*)data)->processSelectionChange(sel);
  } else {
    internalSelect = false;
  }
}

bool Builder::mouseEvent(wxMouseEvent *event)
{
   // A right click (not a drag, which rotates) on a selection offers the
   // constraints for it (#306).
   if (event->RightDown()) {
      p_rightDownAt = event->GetPosition();
   } else if (event->RightUp() &&
              abs(event->GetX() - p_rightDownAt.x) < 4 &&
              abs(event->GetY() - p_rightDownAt.y) < 4 &&
              !constraintSelection().empty() && !isReadOnly()) {
      CallAfter([this]() {
        wxMenu menu;
        if (!constraintsReadOnly())
          menu.Append(ID_GEOM_CONSTRAINTS, _("Constrain Selected Atoms..."));
        menu.Append(ID_ADD_DUMMY, _("Add Dummy Atom..."));
        SGFragment *sf = getSG()->getFragment();
        if (sf && sf->m_atomHighLight.size() == 1)
          menu.Append(ID_DISTORT_BONDS, _("Distort Bonds..."));
        ewxPopupMenu(ToolTabs::popupParent(this), menu);
      });
   }
   showRotation();
   return false;
}


/// Puts the angles of the present view into the Rotation fields.  A view the
/// fields themselves made keeps the numbers typed: the same view has others.
void Builder::showRotation()
{
   const SbRotation now = p_viewer->getCamera()->orientation.getValue();
   if (now.equals(p_rotShown, 1e-5f)) return;
   p_rotShown = now;
   SbMatrix mx;
   mx = now;
   const double sinth = std::max(-1.0, std::min(1.0, -(double)mx[2][1]));
   double about_y = 0.0, about_z;
   if (fabs(sinth) < 0.999999) {
      about_z = atan2(mx[0][1], mx[1][1]);
      about_y = atan2(-mx[2][0], mx[2][2]);
   } else {
      about_z = atan2(mx[0][2]*sinth, mx[0][0]);
   }
   auto degrees = [](double a) {
      const int d = (int)lround(a*180.0/M_PI);
      return d == -180 ? 180 : d;
   };
   p_xrot->SetValue(degrees(asin(sinth)));
   p_yrot->SetValue(degrees(about_y));
   p_zrot->SetValue(degrees(about_z));
}


/// The view the three Rotation fields ask for.
void Builder::applyRotation()
{
   rotateTo(p_xrot->GetValue(), p_yrot->GetValue(), p_zrot->GetValue());
   p_rotShown = p_viewer->getCamera()->orientation.getValue();
}


/// A press on an atom, bond or nub in the 3-D view, after the selection
/// was read: doubleClick for the second press of a double-click, on
/// dcatom (-1 for none).
void Builder::pickedInMode(bool doubleClick, int dcatom)
{
  SGFragment *sgfrag = getSG()->getFragment();
  if (doubleClick && dcatom >= 0 && sgfrag &&
      dcatom < (int)sgfrag->numAtoms()) {
    TAtm *atm = sgfrag->atomRef(dcatom);
    Residue *res = sgfrag->findResidue(atm);
    if (res) selectResidue(*res,true);
  }
  //  The first press of the double-click already ran the mode's action;
  //  running it again added a second atom on the first one (#401).
  if (doubleClick && p_currentMode != ID_MODE_SELECT) return;
  Command *cmd = createModeCommand(p_currentMode);
  execute(cmd);
}


void Builder::processSelectionChange(ChemSelection *sel)
{
  refreshDistortDialog();
  SGSelection * esel = ( SGSelection *) sel;
  
  //  tu_busy_activate();

  if (esel->isFreePick() &&
      (p_currentMode == ID_MODE_ATOM
       || p_currentMode == ID_MODE_STRUCTLIB)) {
    // || p_currentMode == mbGhost)) {
    // Current mode: adding an atom or stuct.
    // Not all commands necessarilly use x,y,z coordinates but set them
    // for when they are required.  This seems better than stashing them
    // elsewhere in the interest of keeping the commands as autonomous as
    // possible.

    Command * cmd = createModeCommand(p_currentMode);
    if (cmd)
      execute(cmd);

    /*
    UCommand *cmd = getCM()->getCommand(p_currentCommand);
    if (cmd) {
      // This just dumps the command in XML for debugging
      cout << "Freepick: " << *cmd << endl;
    }
    bool status = getCM()->execute(p_currentCommand,(ICommandObject*)p_SG);
    afterCommand();
    revertToSelect(status);

    // This is a special case.  Since the user is making a selection, by
    // definition, MI will have its selection reset.  However, if the command
    // fails, the previous selection should be restored.  Otherwise MI thinks
    // the selection is cleared by ecce things its set.
    if (status == false) {
      internalSelect = True;
      SGFragment *frag = p_SG->getFragment();
      setSelection(frag->m_atomHighLight, frag->m_bondHighLight);
      internalSelect = False;
    }
    */
  } else if (esel->isFreePick() && p_currentMode == ID_MODE_SELECT) {
    // Click in free space means clear all selection;
    Command * cmd = new UnselectCmd("UnselectCmd", getSG());
    execute(cmd);
    // @todo
    //    indicateSelection(false);
  } else if (esel->isDistancePick()) {
    int x,y;
    esel->getPickPosition(x,y);

    lengthPopup(x, y, (AtomMeasureDist*)esel->getSelectedNode());
    // @todo
    //    indicateSelection(false);
  } else if (esel->isAnglePick()) {
    int x,y;
    esel->getPickPosition(x,y);
    anglePopup(x, y, (AtomMeasureAngle*)esel->getSelectedNode());
    // @todo
    //    indicateSelection(false);

  } else if (esel->isTorsionPick()) {
    int x,y;
    esel->getPickPosition(x,y);
    torsionPopup(x, y, (AtomMeasureTorsion*)esel->getSelectedNode());
    // @todo
    //    indicateSelection(false);
  } else if (esel->isRightClick()) {
    //cout << "popup right click edit " << esel->getRightClickAtom() << endl;
  } else {
    int length = esel->getNumDisplaysSelected();
    //cout << "num displays selected " << length << endl;
    // this is a gentle hack to handle the multiple display styles
    // callbacks when the selction list changes.  It's a long story, but
    // the only times we want to actually process a selection change is
    // when we make a pick (and length = 1) or when we lasso select (and
    // length = 6) or when we use the shift key to do multiple selects.
    // So this eliminates most of the callbacks, but there
    // are still times when length = 6 and this callback is hit 3 or 4
    // times.  I don't know why.
    int numDisplayStyles = getSG()->getNumDisplayStyles();
    if ( length == 1  || length == numDisplayStyles
         || esel->shiftActive() || esel->isDoubleClick() ) {
      // Should be safe to dereference the first child here because if
      // there isn't one, we should not have gotten here.
      SGFragment *sgfrag = getSG()->getFragment();
      if (sgfrag) {
        bool changed = esel->readSelection(sgfrag);
        //cout << "read selection " << changed << endl;
        if (changed || esel->isDoubleClick()) {
          pickedInMode(esel->isDoubleClick(), esel->getDoubleClickAtom());
          /*
          if (cmd) {
            // This just dumps the command in XML for debugging
            //cout << *cmd << endl;
          }
          bool status =
            getCM()->execute(p_currentCommand,(ICommandObject*)p_SG);
          afterCommand();
          revertToSelect(status);
          // This is a special case.  Since the user is making a
          // selection, by definition, MI will have its selection
          // reset.  However, if the command fails, the previous
          // selection should be restored.  Otherwise MI thinks
          // the selection is cleared but ecce thinks its set.
          if (status == false) {
            internalSelect = True;
            SGFragment *frag = p_SG->getFragment();
            setSelection(frag->m_atomHighLight, frag->m_bondHighLight);
            internalSelect = False;
          }
          */
        }
      }
      // messagingNotifySelection();
    }
    else {
      // this else should never happen --happens a lot
      //cout << "not processing " << length << endl;
    } 
  }
  
  // @todo
  //  VizEventManager::getEventManager().notifySelection(this) ;
  EventDispatcher::getDispatcher().publish(Event("SelectionChanged"));
  
  //  tu_busy_deactivate();
}

void Builder::motionChanged(const MotionData& data)
{
   if (data.isButton1() && getMode() == ID_MODE_SELECT) {
      SGFragment *frag = getSG()->getFragment();
      // The command should not be invoked if nothing is highlighted.
      // This helps avoid or at least reduce the possibility of an infinite
      // loop of prompting if the user accidentally drags with a replicated system
      // where the prompting interfers with normal termination of motion
      if (frag && frag->m_atomHighLight.size() > 0 ) {

         Command *cmd = new TwoDMoveCmd("Translate", getSG());
         cmd->getParameter("deltax")->setDouble(data.getDeltaX());
         cmd->getParameter("deltay")->setDouble(data.getDeltaY());
         cmd->getParameter("deltaz")->setDouble(data.getDeltaZ());
         cmd->getParameter("movez")->setBoolean(data.wasShiftDown());
         cmd->getParameter("doundo")->setBoolean(data.wasStartMotion());
         execute(cmd);
      }

      // This may be important in other places...
      // If autonormalize is not on, then even though we think we are updating
      // the selection, we don't see the change.  If autonormalize is on, the
      // deep layers of code call camera->viewAll(...).
      // which apparently causes the selection change to be redrawn.
      // It may be that our setSelection calls should do this but I just hacked
      // this in place for now because I don't really know if/where its a problem.
      // Don't do it if autonormalize is on because afterCommand does this type
      // of thing already.
      /*KLS TODO
      if (!getAutoNormalizeBtni()->getset() ) {
         SoCamera* camera = p_viewer->getCamera() ;
         if ( camera != NULL ) {
            camera->viewAll(p_SG,p_viewer->getViewportRegion());
         }
      }
      */
   }
   getSG()->adjustAtomContainers();

}

/// Select mode: a drag from empty space draws a box and a drag from a
/// selected atom moves the selection (SGSelection decides per press).
/// Elsewhere a click must not turn into a box.
void Builder::syncLassoType(int modeId)
{
  p_viewer->getSel()->setBoxSelect(modeId == ID_MODE_SELECT);
  p_viewer->getSel()->lassoType.setValue(SGSelection::NOLASSO);
}


/**
 * Set the builder mode: the one place that sets the mode in effect, the
 * viewer, the toolbar and the Mode menu together, so they cannot disagree.
 */
void Builder::setMode(int modeId)
{
  applyMode(modeId);
  toggleModeButton(modeId);
}


/**
 * The mode in effect and the viewer's mode; setMode() adds the toolbar.
 *
 * All the builder modes are defined int the header file.
 * All the mbCam* modes set the viewer in viewing mode.
 * All the other modes set the viewer in selecting mode.
 */
void Builder::applyMode(int modeId)
{
  // @todo
  //  Pixel gray = EcceColorFactory::getColor(getBuilder(), Color::WINDOW);
  //  Pixel curMode= EcceColorFactory::getColor(getBuilder(), Color::CURRENTMODE);

  // Set the viewer modes.
  if (modeId == ID_MODE_ZOOM) {
    p_viewer->setStickyMode(SGViewer::DOLLY_MODE);
    p_currentMode = modeId;
    updateModeText();
    return;
  }

  if (modeId == ID_MODE_TRANSLATE) {
    p_viewer->setStickyMode(SGViewer::PAN_MODE);
    p_currentMode = modeId;
    updateModeText();
    return;
  }

  if (modeId == ID_MODE_ROTATE) {
    p_viewer->setStickyMode(SGViewer::VIEW_MODE);
    p_currentMode = modeId;
    updateModeText();
    return;
  }

  // Set the pick modes
  p_viewer->setStickyMode(SGViewer::PICK_MODE);
  

  // Load the cursor based on current mode
  // Defaut cursor image for select mode
  string cursorName = "cursor.xpm";
  if (modeId == ID_MODE_ATOM)
    cursorName = p_currentElement + "-Single.xpm";
  else if (modeId == ID_MODE_BOND)
    cursorName = string(TBond::orderToString(p_currentBond)) + ".xpm";
  // @todo Add structlib cursor here
  else if (modeId == ID_MODE_STRUCTLIB)
    cursorName = "cursor.xpm";
  p_viewer->setCursor(cursorName);


  // clear selections if going from select to atom modes or when
  // switching between any two other modes.  If going from select to
  // a mode other than atom, the selection is to be retained.
  // It doesn't make sense to autoExecute the atom command.
  // Also don't execute if nothing is highlighted.  This is mainly
  // to save potential core dumps.
  bool autoExecute = false;
  if (p_currentMode == ID_MODE_SELECT  && modeId == ID_MODE_ATOM) {
    //cout << "why are we doing an unselect" << endl;
    Command * cmd = new UnselectCmd("UnselectCmd", getSG());
    execute(cmd);
  } else if (modeId != ID_MODE_ATOM
          && modeId != ID_MODE_STRUCTLIB
          && getSG()) {
    SGFragment *frag = getSG()->getFragment();
    if (frag && (frag->m_atomHighLight.size() > 0 ||
                 frag->m_bondHighLight.size() > 0)) {
      autoExecute = true;
    }
  }

  // If we are going into atom mode then lets not use the lasso.
  // This avoids the situation where you have to be so careful not
  // to move the mouse while inserting an atom.
  syncLassoType(modeId);

  // save new value for lastMode
  p_currentMode = modeId;
  updateModeText();
  if (modeId == ID_MODE_STRUCTLIB)
    showMessage("Structure Library: click an open site to attach, or press "
                "Esc for Select");

  //  instructions(s_modeCmd[mode]);

  // Now execute the command.  This is only down when ... (TODO
  // document)
  if (autoExecute && !p_viewer->isViewing()) {
    //    tu_busy_activate();
    try {
      // @todo This won't be working since createCommand also need params.
      Command * cmd = createModeCommand(modeId);
      execute(cmd);
    } catch (EcceException& ex) {
      reportError(ex.what());
    }

    // @todo Do we do this revertToSelect?
    // bool status = getCM()->execute(s_modeCmd[mode], (ICommandObject*)p_SG);
    // revertToSelect(status);

    //    tu_busy_deactivate();
  }
}


int Builder::getMode()
{
  return p_currentMode;
}


/**
 * The current build bond has changed. Reflect the change in the
 * toolbar.
 */
void Builder::updateBondIcon()
{
  //  No toolbar tool: the Build panel shows the bond kind.
}


/**
 * The bond tool's icon: the drop-down's own ball-and-stick drawing.
 */
wxBitmapBundle Builder::bondIcon(double order)
{
  return ewxBitmap::colorIcon(TBond::orderToSmallImage(order), wxSize(22, 22));
}


static wxBitmapBundle shapeIcon(ShapeData::Shape shape)
{
  return ewxBitmap::colorIcon(ShapeData::shapeToSmallImage(shape),
                              wxSize(22, 22));
}



/**
 * The current build element has changed. Reflect the change in the
 * toolbar.
 */
//  A round chip in the element's colour with its symbol, drawn at n pixels
//  on the toolbar's own face colour (the old square of flat colour with
//  plain text showed up as an odd block next to the line icons).
static wxBitmap elementToolBitmap(const wxString& sym, const wxColour& col,
                                  int n)
{
  wxBitmap bitmap(n, n);
  wxMemoryDC mdc;
  mdc.SelectObject(bitmap);
  mdc.SetBackground(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE)));
  mdc.Clear();
  {
    wxGCDC dc(mdc);
    const wxColour rim(col.Red() * 6 / 10, col.Green() * 6 / 10,
                       col.Blue() * 6 / 10);
    const int m = wxMax(1, n / 11);
    wxGraphicsContext *gc = dc.GetGraphicsContext();
    gc->SetBrush(gc->CreateRadialGradientBrush(n * .38, n * .32, n * .38,
        n * .32, n * .62, col.ChangeLightness(170), col.ChangeLightness(70)));
    gc->SetPen(wxPen(rim, wxMax(1, n / 22)));
    gc->DrawEllipse(m, m, n - 2 * m, n - 2 * m);
    wxFont font = ewxStyledWindow::getBoldFont();
    font.SetPixelSize(wxSize(0, wxMax(8, n * 11 / 22)));
    dc.SetFont(font);
    const bool dark = (col.Red() * 299 + col.Green() * 587 + col.Blue() * 114)
                      < 128000;
    dc.SetTextForeground(dark ? *wxWHITE : *wxBLACK);
    wxSize size = dc.GetTextExtent(sym);
    dc.DrawText(sym, (n - size.GetX()) / 2, (n - size.GetY()) / 2);
  }
  mdc.SelectObject(wxNullBitmap);
  return bitmap;
}


//  A small periodic table (svg/candidates/e/periodic.svg): the element
//  tool's selector says what it opens.
wxBitmapBundle Builder::elementArrowIcon()
{
  return ewxBitmap::colorIcon("svg/candidates/e/periodic.svg", wxSize(22, 22));
}


void Builder::updateElementIcon()
{
  TPerTab pertab;
  Preferences prefs("PerTable");
  string color;
  ewxColor col;

  if (prefs.getString(p_currentElement+".Color", color))
    col = ewxColor(color);
  else
    col = ewxColor(pertab.color(pertab.atomicNumber(p_currentElement)));

  const wxString sym(p_currentElement);
  wxBitmapBundle chip = wxBitmapBundle::FromBitmaps(
      elementToolBitmap(sym, col, 22), elementToolBitmap(sym, col, 44));
  p_modeToolbar->SetToolNormalBitmap(ID_MODE_ATOM,
                                     chip.GetBitmapFor(p_modeToolbar));
}



/**
 * The current build shape has changed. Reflect the change in the
 * toolbar.
 */
void Builder::updateShapeIcon()
{
  p_modeToolbar->SetToolNormalBitmap(ID_MODE_SHAPE, shapeIcon(
      ShapeData::stringToShape(p_currentShapes[p_currentElement])));
}


/**
 *
 */
void Builder::toggleModeButton(int modeId)
{
  BuilderRedrawHold hold(this);
  if (modeId == ID_MODE_STRUCTLIB) {
    //  Once only: a second save would store the library layout as the default.
    if (!p_mgr.GetPane(NAME_TOOL_STRUCTLIB).IsShown()) {
      savePaneLayout(NAME_LAYOUT_DEFAULT);
      loadPaneLayout(NAME_LAYOUT_STRUCTLIB);
    }
  }
  else if (p_mgr.GetPane(NAME_TOOL_STRUCTLIB).IsShown()) {
    savePaneLayout(NAME_LAYOUT_STRUCTLIB);
    loadPaneLayout(NAME_LAYOUT_DEFAULT);
  }

  // Restore tool menu status based on layout info
  for (int i=0; i<p_toolCount; ++i) {
    wxString label = p_toolNames[i];
    if (p_toolMenu->FindItem(ID_TOOLMENU_ITEM+i))
      p_toolMenu->Check(ID_TOOLMENU_ITEM+i, p_mgr.GetPane(label).IsShown());
  }
  // Restore toolbar menu status based on layout info
  for (int i = 0; i < p_toolbarCount; ++i) {
    wxString label = p_toolbarMenu->GetLabel(ID_TOOLBARMENU_ITEM+i);
    p_toolbarMenu->Check(ID_TOOLBARMENU_ITEM+i,
                         p_mgr.GetPane(label).IsShown());
  }

  //  Drawing here directly would run outside a paint, where macOS and
  //  Windows have no current GL context and Coin dereferences a null string.
  p_viewer->requestRedraw();

  p_modeToolbar->ToggleTool(ID_MODE_SELECT, modeId == ID_MODE_SELECT);
  p_modeToolbar->ToggleTool(ID_MODE_ROTATE, modeId == ID_MODE_ROTATE);
  p_modeToolbar->ToggleTool(ID_MODE_TRANSLATE, modeId == ID_MODE_TRANSLATE);
  p_modeToolbar->ToggleTool(ID_MODE_ZOOM, modeId == ID_MODE_ZOOM);
  p_modeToolbar->ToggleTool(ID_MODE_ATOM, modeId == ID_MODE_ATOM);
  p_modeToolbar->ToggleTool(ID_MODE_BOND, modeId == ID_MODE_BOND);
  p_modeToolbar->ToggleTool(ID_MODE_STRUCTLIB, modeId == ID_MODE_STRUCTLIB);

  p_modeMenu->Check(modeId, true);
}


void Builder::saveSettings()
{
   ewxConfig * config = ewxConfig::getConfig("wxbuilder.ini");

   for (int i=0; i<p_toolCount; ++i) {
     wxString label = p_toolNames[i];
     WxVizTool* viztool =dynamic_cast<WxVizTool*>(p_mgr.GetPane(label).window);
     if (viztool) {
       viztool->saveSettings(config);
     }
   }

   p_viewerEvtHandler->saveSettings(config);

   config->Write("/AutoResidue", GetMenuBar()->
                 IsChecked(ViewerEvtHandler::ID_AUTO_RESIDUE));
   config->Write("/Axis", getToolState(ViewerEvtHandler::ID_SHOW_AXES));
   config->Write("/Rings", getToolState(ViewerEvtHandler::ID_SHOW_RING));
   config->Write("/TextLabels", getToolState(ViewerEvtHandler::ID_CORNER_LABELS));
   config->Write("/Spin", getToolState(ViewerEvtHandler::ID_ENABLE_SPINNING));
   config->Write("/Fog", getToolState(ViewerEvtHandler::ID_DEPTH_CUEING));
   config->Write("/AutoCenter", isAutoCenter());
   config->Write("/OrthoCamera",getToolState(ViewerEvtHandler::ID_CAMERA_TYPE));
   config->Write("/ShowHydrogen", GetMenuBar()->
                 IsChecked(ViewerEvtHandler::ID_SHOW_HYDROGEN));
   config->Write("/HBondDistance", HydrogenBondsCmd::maxDistance());
   config->Write("/HBondAngle", HydrogenBondsCmd::maxAngle());
   config->Write("/ShowHydrogenBond", GetMenuBar()->
                 IsChecked(ViewerEvtHandler::ID_SHOW_HYDROGEN_BOND));
   config->Write("/ResidueLabels", GetMenuBar()->
                 IsChecked(ViewerEvtHandler::ID_RESIDUE_LABEL));
   config->Write("/BondLabels", GetMenuBar()->
                 IsChecked(ViewerEvtHandler::ID_BOND_LABEL));
   
   if (getenv("ECCE_DEVELOPER")) {
     config->Write("/ShowCmd", p_toolMenu->IsChecked(ID_SHOW_CMD));
   }

   // While the Builder is a tab this frame is not the window on screen, so
   // its position and size are the hidden frame's: writing them would lose
   // the geometry a Builder opened in a window should come back with.  The
   // host saves its own (CalcMgr::saveSettings guards the same way).
   if (!ToolTabs::hosts(this)) saveWindowSettings(config, true);

   // We don't allow struct lib mode across context switches
   if (p_currentMode == ID_MODE_STRUCTLIB) {
     setMode(ID_MODE_SELECT);
   }
 
   // Save the last perspective, if we have one
   if (p_calculation) {
     if (isReadOnly()) {
       savePaneLayout(NAME_LAYOUT_READONLY);
     } else {
       savePaneLayout(NAME_LAYOUT_DEFAULT);
     }
   }

   //  saveWindowSettings() above already flushed once, but every write
   //  after that point -- savePaneLayout() included -- stays buffered in
   //  wxConfig's in-memory copy.  quit() below ends in _exit(0), which
   //  skips static destructors (see its own comment: exit() was tried
   //  and segfaulted in libwx_gtk3u_core's global teardown) and with them
   //  wxConfig's flush-on-destroy -- so a user's rearranged pane layout
   //  was never actually reaching wxbuilder.ini.  Flush explicitly.
   config->Flush();
}


void Builder::restoreSettings()
{
   ewxConfig * config = ewxConfig::getConfig("wxbuilder.ini");
   bool firstRun = !config->HasEntry("/Window/Width");
   restoreWindowSettings(config, true);

   //  First run: a share of the screen it opens on, so a desktop monitor
   //  gets a roomy window and a small remote-desktop one still fits.  A
   //  size the user chose is kept, but never larger than the screen.
   int displayIdx = wxDisplay::GetFromWindow(this);
   wxRect area = wxDisplay(displayIdx == wxNOT_FOUND ? 0 : displayIdx)
                   .GetClientArea();
   wxSize size = GetSize();
   if (getenv("ECCE_PANEL_FULLSCREEN")) {
     SetSize(area);
     Move(area.GetPosition());
   } else if (firstRun) {
     //  Nearly the whole height of a low screen: the side column's tables
     //  need it.  The title bar comes on top of this, and the window is
     //  centred without it, so twice its height stays free.
     size = wxSize(area.width * 8 / 10,
                   wxMax(area.height * 8 / 10,
                         wxMin(area.height - 72, 720)));
     SetSize(size);
     CentreOnScreen();
   } else if (size.x > area.width || size.y > area.height) {
     SetSize(wxSize(wxMin(size.x, area.width), wxMin(size.y, area.height)));
   }
   bool resetPerspective;

   wxString curversion = Ecce::ecceVersion();
   wxString version = config->Read("/Version", "None");
   if (version != curversion) {
      // No notice: a modal shown here, before the frame exists, can open
      // out of sight (macOS) and blocks the Viewer from ever appearing.
      // Use existing infrastructure to delete all perspectives
      // by setting ResetPerspective to true
      config->Write("/ResetPerspective", true);
      config->Write("/Version", curversion);
   }


   // Clear the AUI layout perspective info if toggled to do so
   config->Read("/ResetPerspective", &resetPerspective, false);
   if (resetPerspective) {
     config->DeleteEntry("/Perspective");
     config->DeleteEntry("/ReadOnlyPerspective");
     config->DeleteEntry("/StructLibPerspective");
     config->DeleteGroup("/PaneLayout");
     config->DeleteGroup("/PaneLayoutColumn");
   }

   {
      double hbDist = 3.5, hbAngle = 30.0;
      config->Read("/HBondDistance", &hbDist, 3.5);
      config->Read("/HBondAngle", &hbAngle, 30.0);
      HydrogenBondsCmd::setCriteria(hbDist, hbAngle);
   }

   wxCommandEvent evt(wxEVT_COMMAND_MENU_SELECTED);
   int buffer;
   map<string,wxWindowID> tmp;
   map<string,wxWindowID>::iterator it;

   // these options default to off/false
   tmp["/Axis"] = ViewerEvtHandler::ID_SHOW_AXES;
   tmp["/Rings"] = ViewerEvtHandler::ID_SHOW_RING;
   tmp["/Spin"] = ViewerEvtHandler::ID_ENABLE_SPINNING;
   tmp["/Fog"] = ViewerEvtHandler::ID_DEPTH_CUEING;
   tmp["/OrthoCamera"] = ViewerEvtHandler::ID_CAMERA_TYPE;
   tmp["/ShowHydrogenBond"] = ViewerEvtHandler::ID_SHOW_HYDROGEN_BOND;
   tmp["/ResidueLabels"] = ViewerEvtHandler::ID_RESIDUE_LABEL;
   tmp["/BondLabels"] = ViewerEvtHandler::ID_BOND_LABEL;

   for (it = tmp.begin(); it != tmp.end(); ++it) {
     config->Read(it->first, &buffer, 0);
     if (buffer) {
       evt.SetId(it->second);
       evt.SetInt(buffer);
       //p_viewerEvtHandler->AddPendingEvent(evt);
       p_viewerEvtHandler->ProcessEvent(evt);
     }
     GetMenuBar()->Check(it->second, buffer);
   }

   tmp.clear();
   // these options default to on/true
   tmp["/AutoCenter"] = ViewerEvtHandler::ID_AUTO_NORMALIZE;
   tmp["/TextLabels"] = ViewerEvtHandler::ID_CORNER_LABELS;
   tmp["/AutoResidue"] = ViewerEvtHandler::ID_AUTO_RESIDUE;
   tmp["/ShowHydrogen"] = ViewerEvtHandler::ID_SHOW_HYDROGEN;

   for (it = tmp.begin(); it != tmp.end(); ++it) {
     config->Read(it->first, &buffer, 1);
     if (buffer) {
       evt.SetId(it->second);
       evt.SetInt(buffer);
       //p_viewerEvtHandler->AddPendingEvent(evt);
       p_viewerEvtHandler->ProcessEvent(evt);
     }
     GetMenuBar()->Check(it->second, buffer);
   }

   if (getenv("ECCE_DEVELOPER")) {
     config->Read("/ShowCmd", &buffer, 0);
     evt.SetId(ID_SHOW_CMD);
     evt.SetInt(buffer);
     //AddPendingEvent(evt);
     GetEventHandler()->ProcessEvent(evt);
     SeedMenus::check(p_toolMenu, ID_SHOW_CMD, buffer);
   }
   
   int i;
   for (i=0; i<p_toolCount; ++i) {
     wxString label = p_toolNames[i];
     WxVizTool* viztool =dynamic_cast<WxVizTool*>(p_mgr.GetPane(label).window);
     if (viztool) {
       viztool->restoreSettings(config);
     }
   }
}



void Builder::applySceneGraphSettings()
{
  vector<wxWindowID> tmp;
  tmp.push_back(ViewerEvtHandler::ID_SHOW_HYDROGEN);
  tmp.push_back(ViewerEvtHandler::ID_SHOW_HYDROGEN_BOND);
  tmp.push_back(ViewerEvtHandler::ID_BOND_LABEL);
  tmp.push_back(ViewerEvtHandler::ID_RESIDUE_LABEL);
  tmp.push_back(ViewerEvtHandler::ID_DEPTH_CUEING);
  tmp.push_back(ViewerEvtHandler::ID_SHOW_RING);

  for (vector<wxWindowID>::iterator it = tmp.begin(); it != tmp.end(); ++it) {
    wxCommandEvent evt(wxEVT_COMMAND_MENU_SELECTED);
    evt.SetId(*it);
    evt.SetInt(GetMenuBar()->IsChecked(*it));
    //p_viewerEvtHandler->AddPendingEvent(evt);
    p_viewerEvtHandler->ProcessEvent(evt);
  }
}



/**
 * Create a new context and open it.
 */
void Builder::OnNewClick( wxCommandEvent& event )
{
  setContext(DefaultCalculation::nextURL());
}



/**
 * Import a fragment.
 */
void Builder::OnOpenClick( wxCommandEvent& event )
{
  wxString path;
  if (ecceLocalFile(this, "Open", OpenCalculationDialog::wildcard(),
                    wxFD_OPEN | wxFD_FILE_MUST_EXIST, "BuilderOpen", path))
    openPath(path.ToStdString());
}


void Builder::OnOpenRemoteClick( wxCommandEvent& event )
{
  OpenCalculationDialog dialog(this);
  if (dialog.ShowModal() == wxID_CANCEL) return;
  openPath(dialog.GetPath().ToStdString());
}


void Builder::openPath(const string& path)
{
  EcceURL url(path);
  if (CalculationFactory::canOpen(url)) {
    setContext(url);

  } else {
    string msg = "Cannot open " + url.toString() + " (to view the output "
                 "properties of a calculation, use File > Import "
                 "Calculation from Output File...).";
    wxLogWarning("%s", msg.c_str());
  }
}


void Builder::OnImportChemsysClick(wxCommandEvent& event)
{
  wxString path;
  int filter = 0;
  if (!ecceLocalFile(this, "Add Structure from File",
                     OpenCalculationDialog::wildcard(),
                     wxFD_OPEN | wxFD_FILE_MUST_EXIST, "BuilderAddStructure",
                     path, &filter))
    return;
  importChemicalSystem(path.ToStdString(),
                       OpenCalculationDialog::wildcardLabel(filter),
                       path.AfterLast('/').AfterLast('\\').AfterLast('.'));
}


void Builder::OnImportRemoteClick(wxCommandEvent& event)
{
  ImportCalculationDialog dialog(this);
  if (dialog.ShowModal() == wxID_CANCEL) return;
  importChemicalSystem(dialog.GetPath().ToStdString(), dialog.getType(),
                       dialog.getExt());
}


void Builder::OnImportDatabaseClick(wxCommandEvent& event)
{
  if (!p_fetchDlg)
    p_fetchDlg = new StructureFetchDialog(this, [this](const string& path) {
      //  Another calculation may have been opened during the download.
      if (!GetMenuBar()->IsEnabled(ID_IMPORT_DATABASE)) {
        wxLogWarning("This calculation is read-only: the structure was not "
                     "added. The file is kept as %s.", wxString::FromUTF8(path.c_str()));
        return;
      }
      importChemicalSystem(path, "", "cif");
    });
  p_fetchDlg->Show();
  p_fetchDlg->Raise();
}


/**
 * Add Structure from File after the file dialog; ext is the file's
 * extension (case does not matter).
 */
void Builder::importChemicalSystem(const string& path, wxString type,
                                   wxString ext)
{
  ext.MakeUpper();

  EcceURL url(path);
  Resource *resource = EDSIFactory::getResource(url);
  if (resource == 0) {
    wxLogError("Cannot read %s", url.toString().c_str());
    return;
  }

  // create temporary file for fragment reading
  SFile *file = TempStorage::getTempFile();
  ChemistryTask *task;

  // try to open as a ChemistryTask first
  if ((task = dynamic_cast<ChemistryTask*>(resource))) {
    file->move(file->pathroot() + "/" + resource->getName() + ".mvm");
    ofstream os(file->path().c_str());
    Fragment *frag = task->fragment();
    if (frag) {
      frag->dumpMVM(os);
      delete frag;
      os << ends;
      ext = "MVM";
    } else {
      wxLogError("Could not import %s", url.toString().c_str());
      file->remove();
      delete file;
      return;
    }
  } else {
    if (resource->getDocument(file) == 0) {
      wxLogError("Cannot read %s", url.toString().c_str());
      file->remove();
      delete file;
      return;
    }
    file->move(file->pathroot() + "/" + resource->getName());
  }

  SGViewer::DrawHold drawHold(*p_viewer);

  // now do the real work
  if (!readFragmentFromFile(file, type, ext)) {
    wxLogError("Could not import %s", url.toString().c_str());
    file->remove();
    delete file;
    return;
  }

  file->remove();
  delete file;

  //---------------
  // KLS - copied from the end of setContext to update the UI
  // Need to revisit import vs open
  updateUndoMenus();
  updateSave();
  updateResource();
  updateReadOnly(true);
  updatePropertyMenus();
  updateMenus();
  updateViewerText();

  // Refresh Tool panels
  EventDispatcher::getDispatcher().publish(Event("UpdateUI"));
  // Also add centering
  getViewer().viewAll();
  startView();
  //---------------

  // GDB added 6/15/11 to finish off ECCE 6.1 changes
  PBC *pbc=dynamic_cast<PBC*>(p_mgr.GetPane(NAME_TOOL_PBC).window);
  if (pbc) {
    pbc->updateSpaceGroup();
  }

  //  The cell is drawn only while the Periodic Builder is open, so an
  //  imported file that brings one (.gro, .car, a PDB with CRYST1) opens
  //  it; otherwise the box the file defines is not seen.
  SGFragment *frag = getSG()->getFragment();
  if (pbc && frag && frag->getLattice() &&
      !p_mgr.GetPane(NAME_TOOL_PBC).IsShown()) {
    p_mgr.GetPane(NAME_TOOL_PBC).Show(true);
    pbc->refresh();
    SeedMenus::check(GetMenuBar(), "Tools", NAME_TOOL_PBC, true);
    updatePanes();
  }
}


/*!
 * wxEVT_COMMAND_MENU_SELECTED event handler for wxID_IMPORT
 */
void Builder::OnImportCalcClick( wxCommandEvent& event )
{
  WxCalcImport *dlg = new WxCalcImport(this);
  const string path = dlg->chooseFile();
  dlg->Destroy();
  if (!path.empty()) importCalcFile(path);
}


//  Reads the file beside the window, as the Organizer's import does.  False:
//  the window went away meanwhile; touch nothing of it.
bool Builder::importCalcFile(const string& path)
{
  ReconnectSelected::Wait wait(this);
  if (!wait.run([&]() { WxCalcImport::importFile(path, this, wait.remote()); }))
    return false;
  if (!wait.problem.empty()) showMessage(wait.problem, true);
  return true;
}


CommandManager&  Builder::getCommandManager()
{
   return *(getCM());
}

SGContainer&   Builder::getSceneGraph()
{
   return *(getSG());
}

SGViewer&   Builder::getViewer()
{
   return *p_viewer;
}

SGContainer* Builder::getSG()
{
  // Null once ~Builder has freed the contexts (child windows die after it).
  return p_sgMgr ? p_sgMgr->getSceneGraph() : NULL;
}

CommandManager* Builder::getCM()
{
  return p_commandManager;
}

void Builder::showMessage(const string& msg, bool error )
{
  if (getenv("ECCE_BUILDER_SCRIPT"))      // test hook: the log panel on stderr
    fprintf(stderr, "BUILDER: message: %s\n", msg.c_str());
  p_errorShown = error;
  if (error) {
    wxLogError("%s", msg.c_str());
  } else {
    wxLogWarning("%s", msg.c_str());
  }
}


void Builder::center()
{
   Command *cmd = new CenterViewCmd("CenterView", p_viewer);
   cmd->execute();
   delete cmd;
}

//  The view a structure opens with: a linear molecule from its side, a
//  flat one from its face (LineView.H).  The
//  next structure gets the view back that the turn replaced, unless the user
//  has turned it since; a home view the user stored is never replaced.
void Builder::startView()
{
   SoCamera *cam = p_viewer ? p_viewer->getCamera() : 0;
   SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
   if (!cam) return;
   if (!frag || p_homeStored) {
      showRotation();
      return;
   }
   if (p_lineTurned && cam->orientation.getValue().equals(p_lineView, 1e-4f)) {
      cam->orientation = p_viewBeforeLine;
      p_viewer->viewAll();
   }
   const SbRotation before = cam->orientation.getValue();
   p_lineTurned = faceFlatStructure(*p_viewer, *frag);
   if (p_lineTurned) {
      p_viewBeforeLine = before;
      p_lineView = cam->orientation.getValue();
   }
   showRotation();
}

//  Whether an atom lies outside the 3-D view (a margin of 4 % keeps an
//  atom's sphere from being cut at the edge).
bool Builder::atomsOutsideView()
{
   SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
   if (!frag || !p_viewer || !p_viewer->getCamera()) return false;
   const SbViewportRegion& vpr = p_viewer->getViewportRegion();
   SbViewVolume vv =
       p_viewer->getCamera()->getViewVolume(vpr.getViewportAspectRatio());
   // projectToScreen() builds the matrix for every point: 1 s for 50,000 atoms.
   const SbMatrix m = vv.getMatrix();
   const float lo = 2 * 0.04f - 1, hi = 2 * 0.96f - 1;   // in [-1, 1]
   for (int i = 0; i < frag->numAtoms(); i++) {
      SbVec3f d;
      m.multVecMatrix(frag->getAtomCoordinates(i), d);
      if (d[0] < lo || d[0] > hi || d[1] < lo || d[1] > hi) return true;
   }
   return false;
}


bool Builder::isAutoCenter() const
{
  return getToolState(ViewerEvtHandler::ID_AUTO_NORMALIZE);
}


bool Builder::isSelectModeDrag() const
{
  return p_viewer->getSelectModeDrag();
}


/**
 * Execute the specified command and do standard processing
 * we want to do after every command.  This includes all the code
 * from the old builder afterCommand method.
 */
bool Builder::execute(Command *cmd, bool batch)
{
   bool didit = false;
   // Skip empty command
   if (!cmd)
     return false;
   PublishingBuilderMark publishing(this);

   //////////////////cout << "EXECUTE: " << *cmd << endl;
   try {
      int startNumAtoms = -1;
      //  Atoms already outside a zoomed-in view are the user's choice; only
      //  atoms a command puts outside call for a re-fit (#409, #977).
      const bool wasOutside = !batch && atomsOutsideView();
      // KLS 12/08 what the ???
      //if (getSG() && getSG()->getFragment())
      //  getSG()->getFragment()->numAtoms();

      if (handleCommandsIfLattice(cmd)) {

         if (p_groupKeeper.execute(cmd, *getSG()) && cmd->isUndoable()) {
            didit = true;
            // An edit marks the document modified whether or not the
            // command publishes a change event (#1305).
            if (cmd->changesStructure()) {
               markModified();
               // The error of an earlier attempt would read as this one's.
               if (p_errorShown && GetStatusBar()) {
                  GetStatusBar()->SetStatusText("", 1);
                  GetStatusBar()->SetToolTip("");
               }
               p_errorShown = false;
            }
            getCM()->append(cmd);
            p_spentCommands.erase(cmd);
            updateUndoMenus();
            // A command that succeeds may still have a note for the user.
            string note = cmd->getErrorMessage();
            if (note != "") showMessage(note);
         } else {
            // I guess false means that the command did nothing
            // See if there is an error message for backwards compatability
            string msg = cmd->getErrorMessage();
            if (msg != "") reportError(msg);
            p_spentCommands.insert(cmd);
         }

         // Make camera view all after execute.  Not after a property
         // display (an MO's grid, then its surface): the view zoomed in
         // and out again while an orbital was computed.
         if (!batch) {
            //  Auto Center re-fits only after a command that replaces or
            //  rebuilds the structure (a new or loaded structure, cell
            //  replication); anything else keeps the camera the user chose
            //  (#1260). An edit that puts atoms outside the view still
            //  shows the whole structure again (#409).
            const bool rebuilt = dynamic_cast<NewFragmentCmd*>(cmd) ||
                                 dynamic_cast<GenerateDNACmd*>(cmd) ||
                                 dynamic_cast<GeneratePeptideCmd*>(cmd) ||
                                 dynamic_cast<LatticeBuildCmd*>(cmd) ||
                                 dynamic_cast<PBCReplicateCmd*>(cmd) ||
                                 dynamic_cast<PBCSuperCmd*>(cmd) ||
                                 dynamic_cast<SolvateCmd*>(cmd) ||
                                 dynamic_cast<PBCLayerCmd*>(cmd) ||
                                 dynamic_cast<ClusterCutCmd*>(cmd);
            if ((isAutoCenter() && rebuilt) ||
                  (startNumAtoms == 0 && getSG()->getFragment()->numAtoms() > 0)) {
               center();
            } else if (didit && !wasOutside && atomsOutsideView()) {
               center();
            }
         }
      }
   } catch (EcceException& ex) {
       reportError(ex.what());
   }

   // @todo Lisong Hack: Somehow the viewer selection got lost after
   // cmd operations like translation. The p_atomhighlightt is still there
   // which caused sync problem. For now just reselect whatever in
   // p_atomhighlight and p_bondhighlight. Should fix it when it became
   // a performance problem.
   //   Event event("SelectionChanged");
   //   EventDispatcher::getDispatcher().publish(event);

   // Any edit may move the atoms, and the cell is drawn around them.
   if (didit && getSG()) getSG()->touchLattice();

   if (!batch) {
      SGFragment *frag = NULL;
      if (getSG() && (frag = getSG()->getFragment()))
         setSelection(frag->m_atomHighLight, frag->m_bondHighLight);
      // Polyhedra on the selection follow the selection drawn here, also
      // when a command changed it without saying so.
      refreshSelectionPolyhedra();
      p_viewer->refreshRenderArea();
   }
   return didit;
}

void Builder::markModified()
{
  setDirty(true);
  updateSave();
}


bool Builder::handleCommandsIfLattice(Command *cmd)
{
   bool ret = true;  // all clear
   LatticeDef *lattice = getSG()->getFragment()->getLattice();
   if (lattice) {
      // See PBC.C for information on this design injection
      // Most commands can't work on replicated system.
      // The list that can is hardwired here.
      int na1, na2, na3;
      lattice->getReplicationFactors(na1, na2, na3);
      if (na1 > 1 || na2 > 1 || na3 > 1) {
         PBCCmd *pbcclass = dynamic_cast<PBCCmd*>(cmd);
         FragCloneCmd *fragclass =dynamic_cast<FragCloneCmd*>(cmd);
         if (pbcclass == 0 && fragclass) {
            NewFragmentCmd *nfrag=dynamic_cast<NewFragmentCmd*>(cmd);
            if (!nfrag) {

               long flags = wxYES_NO | wxCANCEL | wxYES_DEFAULT | wxICON_QUESTION;
               ewxMessageDialog dlg(this, 
                     "This command cannot be executed on a replicated system. "
                     "You can choose to revert to a UnitCell or convert "
                     "to the SuperCell and proceed or cancel.",
                     //"Do you want to restore to the unit cell and then "
                     "Remove replication?", flags);
               //"Do you want to restore to the unit cell and then "
               //"execute this command?",
               //"Restore to unit cell?", flags);
               wxButton *btn = (wxButton*)dlg.FindWindow(wxID_YES);
               btn->SetLabel("UnitCell");
               btn = (wxButton*)dlg.FindWindow(wxID_NO);
               btn->SetLabel("SuperLattice");
               int status = dlg.ShowModal();
               if (status == wxID_YES) {
                  PBC *pbc=dynamic_cast<PBC*>(p_mgr.GetPane(NAME_TOOL_PBC).window);
                  if (pbc) {
                     Command *tmpcmd = pbc->restoreUnitCell(); 
                     getCM()->append(tmpcmd);
                     updateUndoMenus();
                     ret = true;
                  }
               } else if (status == wxID_NO) {
                  PBC *pbc=dynamic_cast<PBC*>(p_mgr.GetPane(NAME_TOOL_PBC).window);
                  if (pbc) {
                     pbc->makeSuperLattice(); 
                     ret = true;
                  }
               } else if (status == wxID_CANCEL) {
                  ret = false;
               }
            }
         }
      }
   }
   return ret;
}


wxMenuBar *Builder::GetMenuBar() const
{
  return ToolTabs::menuBar(this, wxFrame::GetMenuBar());
}


/** 
 * Updates the undo and redo menu items.
 */
void Builder::updateUndoMenus()
{
  wxMenuItem *undo = GetMenuBar()->FindItem(wxID_UNDO,0);
  if (getCM()->isUndoable()) {
     string undoLabel = "Undo ";
     undoLabel += getCM()->getUndoLabel();
     undo->SetItemLabel(undoLabel+"\tCtrl+z");
     undo->Enable(true);
     p_fileToolbar->EnableTool(wxID_UNDO, true);
     p_fileToolbar->SetToolShortHelp(wxID_UNDO, undoLabel);
  } else {
     string undoLabel = "Can\'t Undo\tCtrl+z";
     undo->SetItemLabel(undoLabel);
     undo->Enable(false);
     p_fileToolbar->EnableTool(wxID_UNDO, false);
     p_fileToolbar->SetToolShortHelp(wxID_UNDO, "Can\'t Undo");
  }

  wxMenuItem *redo = GetMenuBar()->FindItem(wxID_REDO,0);
  if (getCM()->isRedoable()) {
    redo->Enable(true);
    string redoLabel = "Redo ";
    redoLabel += getCM()->getRedoLabel();
    redo->SetItemLabel(redoLabel+"\tCtrl+y");
    p_fileToolbar->EnableTool(wxID_REDO, true);
    p_fileToolbar->SetToolShortHelp(wxID_REDO, redoLabel);

  } else {
    redo->SetItemLabel("Can\'t Redo\tCtrl+y");
    redo->Enable(false);
    p_fileToolbar->EnableTool(wxID_REDO, false);
    p_fileToolbar->SetToolShortHelp(wxID_REDO, "Can\'t Redo");
  }
}


/**
 * Process user Quit menu item.
 */
void Builder::quitMenuItemClickCB( wxCommandEvent& event )
{
   saveSettings();
   quit();
}


/**
 * Process undo
 */
void Builder::OnUndoClick( wxCommandEvent& event )
{
   Command *undone = getCM()->undoCommand();
   p_groupKeeper.undo(*getCM(), *getSG());
   if (undone && undone->changesStructure()) markModified();
   // Undoing a selection command restores the selection without an event.
   refreshSelectionPolyhedra();

   // Make camera view all after execute.
   if (isAutoCenter()) {
      center();
   }
   updateUndoMenus();

   // @todo Resotore the previous selection no matter it is needed or not
   // Should fix it so that it is called only when needed.
   SGFragment *frag = getSG()->getFragment();
   setSelection(frag->m_atomHighLight, frag->m_bondHighLight);
}

/**
 * Process redo
 */
void Builder::OnRedoClick( wxCommandEvent& event )
{

   try {
      Command *redone = getCM()->redoCommand();
      auto again = [this]() { p_groupKeeper.redo(*getCM(), *getSG()); };
      PBC *pbc = dynamic_cast<PBC*>(p_mgr.GetPane(NAME_TOOL_PBC).window);
      PBCCmd *cellCmd = dynamic_cast<PBCCmd*>(redone);
      if (pbc && cellCmd) pbc->redo(cellCmd, again);
      else again();
      if (redone && redone->changesStructure()) markModified();
      refreshSelectionPolyhedra();
      // Make camera view all after execute.
      if (isAutoCenter()) {
         center();
      }

      updateUndoMenus();

      //  The view's selection still shows the atoms from before the Redo.
      SGFragment *frag = getSG()->getFragment();
      setSelection(frag->m_atomHighLight, frag->m_bondHighLight);

   } catch (EcceException& ex) {
      wxLogWarning("%s", ex.what());
   }

}

void Builder::helpSupportMenuitemClick( wxCommandEvent& event )
{
    BrowserHelp help;
    help.showFeedbackPage();

}

void Builder::helpBuilderMenuitemClick( wxCommandEvent& event )
{
   WxHelpViewer::showKey("WxBuilder");

}


/**
 * Process frame resize.
 */
void Builder::OnSize( wxSizeEvent& event )
{
   BuilderGUI::OnSize(event);
   //  AUI lays out a resize itself.  The tool column's floors follow once
   //  the size has settled, not at every size event: a layout pass answered
   //  each size a window manager imposed (a half-screen tile) with a size
   //  request of our own, and the frame hopped between the two (#275).
   //  fitToolColumn() lays out by itself when a floor changes.
   startFitTimer();
}


void Builder::startFitTimer()
{
   if (!p_fitTimerBound) {
      p_fitTimerBound = true;
      p_fitTimer.SetOwner(this);
      Bind(wxEVT_TIMER, [this](wxTimerEvent&) { sizeIndexPane(); fitToolColumn(); },
           p_fitTimer.GetId());
   }
   p_fitTimer.StartOnce(400);
}


void Builder::mainWindowCloseCB( wxCloseEvent& event )
{
   //  quit() yields to the event loop (wxYieldIfNeeded) while it winds
   //  the property panels down, so a second click on the close box
   //  arrived as a second close event INSIDE the first quit() and ran the
   //  whole shutdown again -- reported as needing two or three clicks and
   //  then "free(): invalid pointer".  One shutdown at a time.
   if (p_closing) {
      fprintf(stderr, "Builder: close already in progress\n");
      if (event.CanVeto()) event.Veto();
      return;
   }
   p_closing = true;
   InProcessTools::setClosing(this, true);
   //  Test hook: stay inside the close, yielding, for this many ms, as a
   //  slow quit() does (one_process_test runQuitDuringClose).
   if (const char *hold = getenv("ECCE_TEST_CLOSE_HOLD")) {
      wxStopWatch sw;
      while (sw.Time() < atol(hold)) {
         ::wxYieldIfNeeded();
         wxMilliSleep(20);
      }
   }
   saveSettings();
   //  A forced close (session end, Organizer Quit in one process) offers
   //  no Cancel: it could not be honoured.
   quit(event.CanVeto());
   InProcessTools::setClosing(this, false);
   p_closing = false;   // reached only when the user cancelled the quit
   //  In one process the Organizer's Quit asks this window first (#983).
   //  After quit()'s Destroy() a frame is only scheduled for deletion and
   //  IsBeingDeleted() is still false: a veto then would cancel the Quit.
   if (p_inProcess && !IsBeingDeleted() &&
       !wxTheApp->IsScheduledForDestruction(this) && event.CanVeto())
     event.Veto();
}


/**
 * Clear the entire fragment to start over.
 */
void Builder::OnClearClick( wxCommandEvent& event )
{
   wxBusyCursor busy;

   Command *cmd = new NewFragmentCmd("Clear", getSG());
   execute(cmd);
}


/**
 * Create a copy buffer and remove selected items.
 */
void Builder::OnCutClick( wxCommandEvent& event )
{
   wxBusyCursor busy;

   SGFragment *frag = getSG()->getFragment();

   // Do the copy
   p_copyBuffer = frag->clipFragment(frag->m_atomHighLight);

   deleteSelection();

}


/**
 * Create a copy buffer.
 */
void Builder::OnCopyClick( wxCommandEvent& event )
{
   wxBusyCursor busy;

   SGFragment *frag = getSG()->getFragment();

   // Delete old one if it exists
   if (p_copyBuffer)  delete p_copyBuffer; 

   p_copyBuffer = frag->clipFragment(frag->m_atomHighLight);
}


/**
 * Paste from the copy buffer.
 */
void Builder::OnPasteClick( wxCommandEvent& event )
{
   if (p_copyBuffer) {
      wxBusyCursor busy;
      ostringstream os;
      p_copyBuffer->dumpMVM(os,true);
      os << ends;

      Command *cmd = new AddFragmentCmd("Paste", getSG());
      cmd->getParameter("streamType")->setString("MVM");
      cmd->getParameter("mvmStream")->setString(os.str());
      cmd->getParameter("genBondOrders")->setBoolean(false);
      execute(cmd);
   }
}


void Builder::editShortcut(int accelId)
{
   //  An accelerator is taken before the focused control sees the key, so
   //  a text field is edited here as its own key binding would.
   wxWindow *focus = wxWindow::FindFocus();
   if (wxTextEntry *te = dynamic_cast<wxTextEntry*>(focus)) {
      switch (accelId) {
         case ID_ACCEL_CUT:   if (te->CanCut()) te->Cut(); break;
         case ID_ACCEL_COPY:  if (te->CanCopy()) te->Copy(); break;
         case ID_ACCEL_PASTE: if (te->CanPaste()) te->Paste(); break;
         case ID_ACCEL_UNDO:  if (te->CanUndo()) te->Undo(); break;
      }
      return;
   }
   //  Other controls with a text field of their own keep the keys idle.
   if (dynamic_cast<wxSpinCtrl*>(focus) || dynamic_cast<wxSpinCtrlDouble*>(focus))
      return;
   int menuId = accelId == ID_ACCEL_CUT   ? wxID_CUT
              : accelId == ID_ACCEL_COPY  ? wxID_COPY
              : accelId == ID_ACCEL_PASTE ? wxID_PASTE : wxID_UNDO;
   wxMenuBar *bar = GetMenuBar();
   if (bar && bar->FindItem(menuId) && !bar->IsEnabled(menuId)) return;
   wxCommandEvent ev(wxEVT_MENU, menuId);
   ev.SetEventObject(this);
   GetEventHandler()->ProcessEvent(ev);
}


void Builder::OnDeleteClick( wxCommandEvent& event )
{
   //  The menu item and Ctrl+D always act on the selection, wherever the
   //  focus is; only the bare Delete key (deleteKey) can belong to a field.
   deleteSelection();
}


/// Ctrl+A selects all atoms, except in a text field, where it is that field's.
void Builder::selectAllKey()
{
   wxWindow *focus = wxWindow::FindFocus();
   if (wxTextEntry *te = dynamic_cast<wxTextEntry*>(focus)) {
      te->SelectAll();
      return;
   }
   if (dynamic_cast<wxSpinCtrl*>(focus) || dynamic_cast<wxSpinCtrlDouble*>(focus))
      return;
   wxCommandEvent ev(wxEVT_MENU, wxID_SELECTALL);
   ev.SetEventObject(this);
   GetEventHandler()->ProcessEvent(ev);
}


void Builder::deleteKey()
{
   //  A read-only field (the Log) must not swallow the key; an editable,
   //  enabled one takes it as an edit.
   wxWindow *focus = wxWindow::FindFocus();
   if (getenv("ECCE_DEBUG_PANELS"))
      fprintf(stderr, "[BUILDER] delete key: focus %s \"%s\"\n",
              focus ? (const char*)focus->GetClassInfo()->GetClassName() : "none",
              focus ? (const char*)focus->GetName().ToUTF8() : "");
   if (focus && focus->IsEnabled()) {
      if (wxTextEntry *te = dynamic_cast<wxTextEntry*>(focus)) {
         if (te->IsEditable()) {
            long from, to;
            te->GetSelection(&from, &to);
            if (getenv("ECCE_DEBUG_PANELS"))
               fprintf(stderr, "[BUILDER] delete key taken by a text field\n");
            if (from == to) to = from + 1;
            te->Remove(from, to);
            return;
         }
      } else if (dynamic_cast<wxSpinCtrl*>(focus) ||
                 dynamic_cast<wxSpinCtrlDouble*>(focus)) {
         if (getenv("ECCE_DEBUG_PANELS"))
            fprintf(stderr, "[BUILDER] delete key taken by a spin field\n");
         return;
      }
   }
   deleteSelection();
}



/**
 * @todo This function should also update the GUI of Builder to reflect
 * the change.
 */
void Builder::eventMCB(const Event& event)
{
   string name = event.getName();
   string value = event.getValue();

   SGFragment *frag = getSG()->getFragment();

   if (name == "ResidueChange" || name == "GeomChange" ||
       name == "LatticeChange") {
     if (!wxIsMainThread())
       wxLogWarning("Builder::eventMCB: %s off the GUI thread", name.c_str());
     // Another Builder's load or edit is no change to this calculation; the
     // refresh below works on this Builder's own fragment, so it is skipped too.
     if (g_publishingBuilder && g_publishingBuilder != this)
       return;
   }

   if (name == "ResidueChange" || name == "GeomChange") {
     // The Save item and toolbar button follow the dirty flag the close
     // prompt reads, so refresh them whenever it is set.
     setDirty(true);
     updateSave();
     updateForAnyEdit();
     constraintsFollowStructure();
     if (p_constraintsPanel && p_constraintsPanel->IsShown())
       p_constraintsPanel->refresh();
     if (p_fragmentsPanel && p_fragmentsPanel->IsShown())
       p_fragmentsPanel->refresh();
   }
   else if (name == "LatticeChange") {
     // Creating or editing a cell publishes only this event; without it
     // the cell never counts as a modification and Save stays greyed.
     setDirty(true);
     updateSave();
   }
   else if (name == "StepChange") {
     updateForAnyEdit();
   }
   else if (name == "PolyhedraChanged") {
     // Settings are process-wide: every tab redraws with them.
     polyhedraSettingsChanged(event.getValue() == "valid");
   }
   else if (name == "LatticePlanesChanged") {
     applyPolyhedraTransparency();
   }
   else if (name == "SelectionChanged") {
      setSelection(frag->m_atomHighLight, frag->m_bondHighLight);
      refreshSelectionPolyhedra();
      if (p_constraintsPanel && p_constraintsPanel->IsShown())
        p_constraintsPanel->refresh();
      if (p_fragmentsPanel && p_fragmentsPanel->IsShown())
        p_fragmentsPanel->refresh();
   }
   else if (name == "ElementChanged") {
     // @todo Update the elt button, shape button and
     // unset the viewer state buttons
     p_currentElement = value;
     string codeName;
     if (value == "X" && !dummyAtomsSupported(codeName))
       showMessage(codeName + " does not support dummy atoms; none can be "
                   "added to this calculation.", false);
     updateElementIcon();
     Event evt("ShapeChanged", p_currentShapes[p_currentElement]);
     EventDispatcher::getDispatcher().publish(evt);
   }
   else if (name == "ElementColorChanged") {
     pertabPrefsMCB();
   }
   else if (name == "BondChanged") {
     //  Covalent or metal-pi; a bond order is not something the user sets.
     p_currentBond = TBond::strToOrder(value) == TBond::Metal ? TBond::Metal
                                                              : TBond::Single;
     setMode(ID_MODE_BOND);
     updateBondIcon();
     updateModeText();
   }
   else if (name == "CleanReport") {
     //  What Clean assumed and any odd bond lengths: the log, never a dialog.
     //  Assumed orders alone are routine, so a note, not a warning.
     if (value.find("Warning") == string::npos &&
         value.find("Not resolved") == string::npos) {
       if (getenv("ECCE_BUILDER_SCRIPT"))
         fprintf(stderr, "BUILDER: message: %s\n", value.c_str());
       wxLogMessage("%s", value.c_str());
     } else {
       showMessage(value, false);
     }
   }
   else if (name == "ShapeChanged") {
     p_currentShapes[p_currentElement] = value;
     setMode(ID_MODE_ATOM);
     updateShapeIcon();
   }
   else if (name == "SyncToggle") {
     wxCommandEvent * evt = (wxCommandEvent *)event.getObject();
     if (evt->GetEventObject() != this) return;
     int id = evt->GetId();
     bool isChecked = evt->IsChecked();
     toggleTool(id, isChecked);
     wxMenuItem * menuItem = GetMenuBar()->FindItem(id);
     if (menuItem)
       menuItem->Check(isChecked);
   }
   else if (name == "AddDragger") {
     //  Another tab's dragger holds atoms of another fragment: its move
     //  callbacks would look them up in ours and run off the end (#1306).
     if (event.getSenderId() != getSceneGraph().eventId()) return;
     SoDragger * dragger = (SoDragger *) event.getObject();
     dragger->addMotionCallback(Builder::moveCB, (void *) this);
     dragger->addStartCallback(Builder::moveStartCB, (void *) this);
     dragger->addFinishCallback(Builder::moveEndCB, (void *) this);
   }
   else if (name == "AddWheel") {
     if (event.getSenderId() != getSceneGraph().eventId()) return;
     SoDragger * dragger = (SoDragger *) event.getObject();
     dragger->addMotionCallback(Builder::rotateCB, (void *) this);
     dragger->addStartCallback(Builder::rotateStartCB, (void *) this);
     dragger->addFinishCallback(Builder::rotateEndCB, (void *) this);
   }

   updateSelectionText();
   //TODO refresh GUI
   updateSave();
}


/**
 * Updates everything in the UI for any kind of edit.
 * Note that some "edits" aren't user edits such as recomputing bonds
 * during visualization.
 */
void Builder::updateForAnyEdit()
{
   SGFragment *frag = getSG()->getFragment();

   updateAtomResidueText();

   getSG()->adjustAtomContainers();
   if (getToolState(ViewerEvtHandler::ID_SHOW_HYDROGEN_BOND)) {
      WxVizToolFW& fw = getFW();
      // Directly, not through execute(): the lines are display only and not
      // undoable, and execute()'s selection refresh and render cost ~0.8 s
      // per trace step on a 12k-atom box (#982); the step redraws anyway.
      HydrogenBondsCmd cmd("Show Hydrogen Bond", &fw.getSceneGraph());
      cmd.execute();
   }

   if (frag->numResidues() &&
         GetMenuBar()->IsChecked(ViewerEvtHandler::ID_AUTO_RESIDUE) &&
         !isReadOnly() &&
         !p_mgr.GetPane("Residue Table").IsShown()) {
      p_mgr.GetPane("Residue Table").Show(true).Show(true);

      // If its a viz tool, call virtual refresh to force updating
      // Works around bug where we can't override show because it gets
      // called too much by AUI
      WxVizTool *panel = 
         dynamic_cast<WxVizTool*>(p_mgr.GetPane("Residue Table").window);
      if (panel) {
         panel->refresh();
      }

      updatePanes();
      SeedMenus::check(GetMenuBar(), "Tools", "Residue Table", true);
   }

   // If we went from residues to no residues, the current 
   // display style might be invalid and need to be fixed.
   if (frag->numResidues() == 0) {
      if (getSG()->proteinStyleExists()) {
         // Hardwired because we no longer have a "default" style
         wxCommandEvent evt(wxEVT_COMMAND_MENU_SELECTED, 
               ViewerEvtHandler::ID_STYLE_BALL_WIREFRAME);
         //p_viewerEvtHandler->AddPendingEvent(evt);
         p_viewerEvtHandler->ProcessEvent(evt);
      }
   }
   getSG()->updateColorNodes();
}


void Builder::updateModeText()
{
  string modeTxt = "Mode: ";
  modeTxt += s_modeText[p_currentMode-ID_MODE_SELECT];
  //  Choosing a bond kind in the Build panel switches to Bond mode; say so,
  //  or clicks that
  //  no longer add atoms read as a fault.
  if (p_currentMode == ID_MODE_BOND)
    modeTxt += p_currentBond == TBond::Metal
      ? " (metal-pi): select a metal and a pi system, then click to join them"
      : " (covalent): click an atom, then Shift+click the second to bond them";
  Residue* res ;

  // add the residue edit information, if applicable
  if (p_currentMode == ID_MODE_ATOM || p_currentMode == ID_MODE_STRUCTLIB) {
    int resIndex = getSG()->getFragment()->editResidueIndex();
    if (resIndex != -1) {
      char buf[32];
      res = getSG()->getFragment()->findResidue(resIndex);
      sprintf(buf, "%s%s%s%d",
              ", ", (res->name()).c_str(), "-", resIndex+1);
      modeTxt.append(buf) ;
    }
  }
  p_viewer->setULeftText(modeTxt);
}


// Bottom-left overlay for one or two selected atoms: the atom's element,
// number, x y z and residue, or the distance of two atoms.
string Builder::selectionDetailText()
{
  SGFragment *frag = getSG()->getFragment();
  const vector<int>& sel = frag->m_atomHighLight;
  char buf[160];
  buf[0] = 0;
  if (sel.size() == 1) {
    TAtm *atm = frag->atomRef(sel[0]);
    snprintf(buf, sizeof buf, "%.60s%d  (%.3f, %.3f, %.3f) %s",
             atm->shownName().c_str(), atm->index() + 1,
             atm->coordinates()[0], atm->coordinates()[1],
             atm->coordinates()[2], frag->lengthSymbol());
    string r = buf;
    if (!atm->residueName().empty()) r += "  " + atm->residueName();
    return r;
  }
  if (sel.size() == 2) {
    TAtm *a = frag->atomRef(sel[0]);
    TAtm *b = frag->atomRef(sel[1]);
    double d2 = 0;
    for (int k = 0; k < 3; k++) {
      const double dx = a->coordinates()[k] - b->coordinates()[k];
      d2 += dx*dx;
    }
    snprintf(buf, sizeof buf, "%.40s%d - %.40s%d  %.3f %s",
             a->shownName().c_str(), a->index() + 1,
             b->shownName().c_str(), b->index() + 1, sqrt(d2), frag->lengthSymbol());
  }
  return buf;
}


void Builder::updateAtomResidueText()
{
  SGFragment *frag = getSG()->getFragment();
  char buf[80];
  strcpy(buf,"");

  // NOTE counting non-nubs much more costly than counting atoms
  if (frag->numAtoms() > 0) {
    if (frag->numResidues() > 0) {
      sprintf(buf,"%zu %s %zu residues", frag->numNonNubs(),
              frag->numBeads() > 0 ? "beads" : "atoms", frag->numResidues());
    } else if (frag->pointGroup() != "C1") {
      sprintf(buf,"%zu atoms, %s",
              frag->numNonNubs(), frag->pointGroup().c_str());
    } else {
      sprintf(buf,"%zu %s", frag->numNonNubs(), frag->numBeads() > 0 ? "beads" : "atoms");
    }
  }
  // The selection's details take the corner while one or two atoms are selected.
  const string detail = selectionDetailText();
  p_viewer->setLLeftText(detail.empty() ? string(buf) : detail);
}


void Builder::updateSelectionText()
{
  SGFragment *frag = getSG()->getFragment();
  char buf[80];
  strcpy(buf,"");

  if (frag->m_atomHighLight.size() > 2) {
    int nonnubs = 0;
    int numHighlights = frag->m_atomHighLight.size();
    for (int idx=0; idx<numHighlights; idx++) {
      if (frag->atomRef(frag->m_atomHighLight[idx])->atomicSymbol() != "Nub")
        nonnubs++;
    }
    sprintf(buf,"%d %s selected",nonnubs, frag->numBeads() > 0 ? "beads" : "atoms");
  }
  p_viewer->setLRightText(buf);
  updateAtomResidueText();
}


void Builder::updateViewerText()
{
  updateModeText();
  updateAtomResidueText();
  updateSelectionText();
}


/**
 * Selects all atoms and bonds.
 */
void Builder::OnSelectallClick( wxCommandEvent& event )
{
   Command *cmd = new SelectAllCmd("Select All", getSG());
   execute(cmd);
}

bool Builder::selectWithin(double radius, bool molecules, bool keep)
{
  Command *cmd = new SelectWithinCmd("Select Within Distance", getSG());
  cmd->getParameter("radius")->setDouble(radius);
  cmd->getParameter("molecules")->setBoolean(molecules);
  cmd->getParameter("keep")->setBoolean(keep);
  return execute(cmd);
}

void Builder::OnSelectWithinClick(wxCommandEvent&)
{
  SGFragment *frag = getSG()->getFragment();
  if (!frag || frag->m_atomHighLight.empty()) return;
  ewxConfig *config = ewxConfig::getConfig("wxbuilder.ini");
  double radius = 3.5;
  config->Read("SelectWithin/Distance", &radius, 3.5);
  radius = std::isfinite(radius) ? std::max(0.1, std::min(50.0, radius)) : 3.5;
  ewxDialog dlg(this, wxID_ANY, _("Select Within Distance"));
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(new wxStaticText(&dlg, wxID_ANY, _("Distance:")), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  wxSpinCtrlDouble *distance = new wxSpinCtrlDouble(&dlg, wxID_ANY, "",
      wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0.1, 50.0, radius, 0.1);
  distance->SetDigits(2);
  row->Add(distance, 0, wxRIGHT, 6);
  row->Add(new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8(frag->lengthSymbol())),
           0, wxALIGN_CENTER_VERTICAL);
  top->Add(row, 0, wxALL, 8);
  wxRadioButton *atoms = new wxRadioButton(&dlg, wxID_ANY, _("Atoms"),
      wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
  wxRadioButton *molecules = new wxRadioButton(&dlg, wxID_ANY, _("Whole molecules"));
  atoms->SetValue(true);
  top->Add(atoms, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
  top->Add(molecules, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
  wxCheckBox *keep = new wxCheckBox(&dlg, wxID_ANY, _("Keep the original selection"));
  keep->SetValue(true);
  top->Add(keep, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
  top->Add(dlg.CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, 8);
  dlg.SetSizerAndFit(top);
  dlg.CentreOnParent();
  if (dlg.ShowModal() != wxID_OK) return;
  config->Write("SelectWithin/Distance", distance->GetValue());
  config->Flush();
  selectWithin(distance->GetValue(), molecules->GetValue(), keep->GetValue());
}

bool Builder::cutCluster(double radius, int whole, int cap, string& message)
{
  ClusterCutCmd *cmd = new ClusterCutCmd("Cut Cluster", getSG(), 0);
  cmd->getParameter("radius")->setDouble(radius);
  cmd->getParameter("whole")->setInteger(whole);
  cmd->getParameter("cap")->setInteger(cap);
  //  Through the Periodic Builder when it exists, so a replicated view is
  //  restored first and undo brings it back.
  PBC *pbc = dynamic_cast<PBC*>(p_mgr.GetPane(NAME_TOOL_PBC).window);
  if (pbc) pbc->execute(cmd);
  else execute(cmd);
  //  Execute reports a failure to the user itself.
  const bool ok = cmd->clusterAtoms() > 0;
  message = cmd->getErrorMessage();
  if (ok) fprintf(stderr, "BUILDER: cluster atoms=%d caps=%d\n",
                  cmd->clusterAtoms(), cmd->clusterCaps());
  return ok;
}

void Builder::OnCutCluster(wxCommandEvent&)
{
  SGFragment *frag = getSG()->getFragment();
  if (!frag || !frag->getLattice() || frag->m_atomHighLight.empty()) return;
  ewxConfig *config = ewxConfig::getConfig("wxbuilder.ini");
  double radius = 6.0;
  long whole = 0, cap = 1;
  config->Read("CutCluster/Radius", &radius, 6.0);
  config->Read("CutCluster/Whole", &whole, 0);
  config->Read("CutCluster/Cap", &cap, 1);
  radius = std::isfinite(radius) ? std::max(0.5, std::min(50.0, radius)) : 6.0;
  ewxDialog dlg(this, wxID_ANY, _("Cut Cluster"));
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(new wxStaticText(&dlg, wxID_ANY, _("Radius:")), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  wxSpinCtrlDouble *rad = new wxSpinCtrlDouble(&dlg, wxID_ANY, "",
      wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0.5, 50.0, radius, 0.5);
  rad->SetDigits(1);
  row->Add(rad, 0, wxRIGHT, 6);
  row->Add(new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8("\xC3\x85 around the selected atoms")),
           0, wxALIGN_CENTER_VERTICAL);
  top->Add(row, 0, wxALL, 8);
  wxArrayString wholeChoices, capChoices;
  wholeChoices.Add(_("Cut through bonds"));
  wholeChoices.Add(_("Keep whole molecules"));
  wholeChoices.Add(_("Keep whole formula units"));
  capChoices.Add(_("No capping"));
  capChoices.Add(_("Cap cut bonds with hydrogen"));
  capChoices.Add(_("Cap cut bonds with hydroxyl"));
  wxRadioBox *wholeBox = new wxRadioBox(&dlg, wxID_ANY, _("Keep whole"),
      wxDefaultPosition, wxDefaultSize, wholeChoices, 1, wxRA_SPECIFY_COLS);
  wxRadioBox *capBox = new wxRadioBox(&dlg, wxID_ANY, _("Capping"),
      wxDefaultPosition, wxDefaultSize, capChoices, 1, wxRA_SPECIFY_COLS);
  wholeBox->SetSelection(std::max(0L, std::min(2L, whole)));
  capBox->SetSelection(std::max(0L, std::min(2L, cap)));
  top->Add(wholeBox, 0, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 8);
  top->Add(capBox, 0, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 8);
  top->Add(dlg.CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, 8);
  dlg.SetSizerAndFit(top);
  dlg.CentreOnParent();
  if (dlg.ShowModal() != wxID_OK) return;
  config->Write("CutCluster/Radius", rad->GetValue());
  config->Write("CutCluster/Whole", (long)wholeBox->GetSelection());
  config->Write("CutCluster/Cap", (long)capBox->GetSelection());
  config->Flush();
  string message;
  cutCluster(rad->GetValue(), wholeBox->GetSelection(),
             capBox->GetSelection(), message);
}

bool Builder::solvateStructure(const string& solvent, double margin,
                               double scale, const string& fill,
                               double thickness, int count, int seed,
                               string& message)
{
  SolvateCmd *cmd = new SolvateCmd("Solvate", getSG(), 0);
  cmd->getParameter("solvent")->setString(solvent);
  cmd->getParameter("margin")->setDouble(margin);
  cmd->getParameter("scale")->setDouble(scale);
  cmd->getParameter("fill")->setString(fill);
  cmd->getParameter("thickness")->setDouble(thickness);
  cmd->getParameter("count")->setInteger(count);
  cmd->getParameter("seed")->setInteger(seed);
  PBC *pbc = dynamic_cast<PBC*>(p_mgr.GetPane(NAME_TOOL_PBC).window);
  if (pbc) pbc->execute(cmd);
  else execute(cmd);
  const bool ok = cmd->molecules() > 0;
  message = cmd->getErrorMessage();
  if (ok) message = cmd->note();
  if (ok) {
    SGFragment *frag = getSG()->getFragment();
    double a = 0, b = 0, c = 0, al, be, ga;
    if (frag && frag->getLattice())
      frag->getLattice()->getLattice(a, b, c, al, be, ga);
    fprintf(stderr, "BUILDER: solvate molecules=%d added=%d atoms=%d cell=%.3f %.3f %.3f density=%.3f fill=%s%s%s\n",
            cmd->molecules(), cmd->atomsAdded(), frag ? (int)frag->numAtoms() : -1,
            a, b, c, cmd->density(), fill.c_str(), message.empty() ? "" : " note=",
            message.c_str());
  }
  return ok;
}

void Builder::OnSolvate(wxCommandEvent&)
{
  SGFragment *frag = getSG()->getFragment();
  if (!frag || (!frag->getLattice() && frag->numAtoms() == 0)) return;
  vector<string> names = solvate::solventNames(string(Ecce::ecceDataPath()) +
                                               "/client/solvents");
  if (names.empty()) return;
  ewxConfig *config = ewxConfig::getConfig("wxbuilder.ini");
  double margin = 10.0, scale = 1.0;
  wxString last;
  config->Read("Solvate/Margin", &margin, 10.0);
  config->Read("Solvate/Scale", &scale, 1.0);
  config->Read("Solvate/Solvent", &last, "water216");
  margin = std::isfinite(margin) ? std::max(1.0, std::min(50.0, margin)) : 10.0;
  scale = std::isfinite(scale) ? std::max(0.3, std::min(2.0, scale)) : 1.0;

  ewxDialog dlg(this, wxID_ANY, _("Solvate"));
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxFlexGridSizer *grid = new wxFlexGridSizer(3, 6, 6);
  grid->Add(new wxStaticText(&dlg, wxID_ANY, _("Solvent box:")), 0, wxALIGN_CENTER_VERTICAL);
  wxChoice *solvent = new wxChoice(&dlg, wxID_ANY);
  for (const string& n : names) solvent->Append(n);
  int sel = solvent->FindString(last);
  if (sel == wxNOT_FOUND && last.Contains("/") && wxFileExists(last))
    sel = solvent->Append(last);
  solvent->SetSelection(sel == wxNOT_FOUND ? 0 : sel);
  grid->Add(solvent, 0);
  wxButton *other = new wxButton(&dlg, wxID_ANY, _("File..."));
  other->SetToolTip(_("A solvent box of your own: an XYZ file in the same format as the shipped ones"));
  other->Bind(wxEVT_BUTTON, [&dlg, solvent](wxCommandEvent&) {
    wxFileDialog fd(&dlg, _("Solvent box"), "", "", "XYZ (*.xyz)|*.xyz",
                    wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (fd.ShowModal() != wxID_OK) return;
    int at = solvent->FindString(fd.GetPath());
    if (at == wxNOT_FOUND) at = solvent->Append(fd.GetPath());
    solvent->SetSelection(at);
  });
  grid->Add(other, 0);
  const bool cell = frag->getLattice() != 0;
  double thickness = 5.0;
  long count = 50, seed = 1;
  wxString fillLast;
  config->Read("Solvate/Thickness", &thickness, 5.0);
  config->Read("Solvate/Count", &count, 50);
  config->Read("Solvate/Seed", &seed, 1);
  config->Read("Solvate/Fill", &fillLast, "box");
  thickness = std::isfinite(thickness) ? std::max(1.0, std::min(30.0, thickness)) : 5.0;
  count = std::max(1L, std::min(100000L, count));
  grid->Add(new wxStaticText(&dlg, wxID_ANY, _("Fill:")), 0, wxALIGN_CENTER_VERTICAL);
  wxChoice *fill = new wxChoice(&dlg, wxID_ANY);
  fill->Append(_("box (the periodic cell)"));
  fill->Append(_("shell round the structure"));
  fill->Append(_("number of molecules"));
  fill->SetSelection(fillLast == "shell" ? 1 : fillLast == "number" ? 2 : 0);
  grid->Add(fill, 0);
  grid->AddSpacer(0);
  // The field that belongs to the choice; the others are hidden.
  wxStaticText *thickLabel = new wxStaticText(&dlg, wxID_ANY, _("Thickness:"));
  wxSpinCtrlDouble *thick = new wxSpinCtrlDouble(&dlg, wxID_ANY, "",
      wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1.0, 30.0, thickness, 0.5);
  thick->SetDigits(1);
  wxStaticText *thickUnit = new wxStaticText(&dlg, wxID_ANY,
      wxString::FromUTF8("\xC3\x85: whole molecules within this of the structure, no cell"));
  wxStaticText *numLabel = new wxStaticText(&dlg, wxID_ANY, _("Molecules:"));
  wxBoxSizer *numBox = new wxBoxSizer(wxHORIZONTAL);
  wxSpinCtrl *num = new wxSpinCtrl(&dlg, wxID_ANY, "", wxDefaultPosition,
      wxDefaultSize, wxSP_ARROW_KEYS, 1, 100000, (int)count);
  wxSpinCtrl *seedCtl = new wxSpinCtrl(&dlg, wxID_ANY, "", wxDefaultPosition,
      wxDefaultSize, wxSP_ARROW_KEYS, 0, 1000000, (int)seed);
  seedCtl->SetToolTip(_("The same seed gives the same placement"));
  numBox->Add(num, 0);
  numBox->Add(new wxStaticText(&dlg, wxID_ANY, _("  Seed:")), 0, wxALIGN_CENTER_VERTICAL);
  numBox->Add(seedCtl, 0, wxLEFT, 4);
  wxStaticText *numUnit = new wxStaticText(&dlg, wxID_ANY, cell
      ? _("into the periodic cell") : _("evenly round the structure"));
  grid->Add(thickLabel, 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(thick, 0);
  grid->Add(thickUnit, 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(numLabel, 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(numBox, 0);
  grid->Add(numUnit, 0, wxALIGN_CENTER_VERTICAL);
  wxStaticText *margLabel = new wxStaticText(&dlg, wxID_ANY, _("Margin:"));
  grid->Add(margLabel, 0, wxALIGN_CENTER_VERTICAL);
  wxSpinCtrlDouble *marg = new wxSpinCtrlDouble(&dlg, wxID_ANY, "",
      wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1.0, 50.0, margin, 0.5);
  marg->SetDigits(1);
  marg->Enable(!cell);
  grid->Add(marg, 0);
  wxStaticText *margUnit = new wxStaticText(&dlg, wxID_ANY,
      wxString::FromUTF8("\xC3\x85 around the structure"));
  grid->Add(margUnit, 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(new wxStaticText(&dlg, wxID_ANY, _("Overlap scale:")), 0, wxALIGN_CENTER_VERTICAL);
  wxSpinCtrlDouble *sc = new wxSpinCtrlDouble(&dlg, wxID_ANY, "",
      wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0.3, 2.0, scale, 0.05);
  sc->SetDigits(2);
  grid->Add(sc, 0);
  grid->Add(new wxStaticText(&dlg, wxID_ANY, _("x sum of van der Waals radii")),
            0, wxALIGN_CENTER_VERTICAL);
  top->Add(grid, 0, wxALL, 8);
  top->Add(new wxStaticText(&dlg, wxID_ANY, cell
      ? _("The periodic cell is filled; the structure stays where it is.")
      : _("A rectangular cell is made around the structure, which is centred in it.")),
      0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
  top->Add(dlg.CreateStdDialogButtonSizer(wxOK | wxCANCEL | wxHELP), 0, wxALL | wxEXPAND, 8);
  dlg.Bind(wxEVT_BUTTON, [](wxCommandEvent&) { WxHelpViewer::showKey("BuilderSolvate"); },
           wxID_HELP);
  auto showField = [&]() {
    const int f = fill->GetSelection();
    for (wxWindow *w : {(wxWindow*)thickLabel, (wxWindow*)thick, (wxWindow*)thickUnit})
      w->Show(f == 1);
    for (wxWindow *w : {(wxWindow*)numLabel, (wxWindow*)num, (wxWindow*)seedCtl, (wxWindow*)numUnit})
      w->Show(f == 2);
    for (wxWindow *w : {(wxWindow*)margLabel, (wxWindow*)marg, (wxWindow*)margUnit})
      w->Show(f == 0);
    top->Layout();
    dlg.Fit();
  };
  fill->Bind(wxEVT_CHOICE, [&showField](wxCommandEvent&) { showField(); });
  dlg.SetSizerAndFit(top);
  showField();
  dlg.CentreOnParent();
  if (dlg.ShowModal() != wxID_OK) return;
  config->Write("Solvate/Margin", marg->GetValue());
  config->Write("Solvate/Scale", sc->GetValue());
  config->Write("Solvate/Solvent", solvent->GetStringSelection());
  const int f = fill->GetSelection();
  const string fillName = f == 1 ? "shell" : f == 2 ? "number" : "box";
  config->Write("Solvate/Fill", wxString(fillName));
  config->Write("Solvate/Thickness", thick->GetValue());
  config->Write("Solvate/Count", (long)num->GetValue());
  config->Write("Solvate/Seed", (long)seedCtl->GetValue());
  config->Flush();
  string message;
  bool ok;
  {
    wxBusyCursor busy;
    ok = solvateStructure(solvent->GetStringSelection().ToStdString(), marg->GetValue(),
                          sc->GetValue(), fillName, thick->GetValue(), num->GetValue(),
                          seedCtl->GetValue(), message);
  }
  // A plain sentence in a message window of its own, never among the controls.
  if (ok && !message.empty())
    wxMessageBox(wxString::FromUTF8(message.c_str()), _("Solvate"), wxOK | wxICON_INFORMATION, this);
}

void Builder::OnSelectMoleculeClick( wxCommandEvent& event )
{
   Command *cmd = new SelectCmd("Select Molecule", getSG());
   cmd->getParameter("molecule")->setBoolean(true);
   execute(cmd);
}


/**
 * Select solvent atoms if present.
 */
void Builder::OnSelectSolventClick( wxCommandEvent& event )
{
   Command *cmd = new SelectCmd("Select Solvent", getSG());
   cmd->getParameter("solvent")->setBoolean(true);
   execute(cmd);
}


/**
 * Edit > Distort Bonds...: the selected atom is the centre (#619).
 */
void Builder::OnDistortBondsClick( wxCommandEvent& event )
{
   if (p_distortDlg) {
      p_distortDlg->Raise();
      return;
   }
   SGFragment *frag = getSG()->getFragment();
   if (!frag || frag->m_atomHighLight.size() != 1) {
      reportError("Select one atom, the centre of the bonds to distort.");
      return;
   }
   int centre = frag->m_atomHighLight[0];
   p_distortDlg = new DistortBondsDialog(this, *frag, centre,
                                         [this]() { applyDistortDialog(); });
   DistortBondsDialog *dlg = p_distortDlg;
   dlg->Bind(wxEVT_DESTROY, [this, dlg](wxWindowDestroyEvent& e) {
      if (e.GetEventObject() == dlg) p_distortDlg = 0;
      e.Skip();
   });
   dlg->Show();
}


/// One Undo step per Apply; the dialog stays open for the next one.
void Builder::applyDistortDialog()
{
   if (!p_distortDlg) return;
   refreshDistortDialog();
   int centre = p_distortDlg->centre();
   std::string list = p_distortDlg->list();
   if (centre < 0 || list.empty()) return;
   Command *cmd = new DistortBondsCmd("Distort Bonds", getSG());
   cmd->getParameter("centre")->setInteger(centre + 1);
   cmd->getParameter("list")->setString(list);
   execute(cmd);
   refreshDistortDialog();
}


void Builder::refreshDistortDialog()
{
   if (!p_distortDlg) return;
   SGFragment *frag = getSG()->getFragment();
   p_distortDlg->refresh(frag, frag ? frag->m_atomHighLight : std::vector<int>());
}


/**
 * The coordinates of `set` taken from another structure (#620); one undo step.
 * Errors reach the user through reportError.
 */
bool Builder::takeCoordinates(const string& set, const string& elements,
                              const string& coords, bool align, double *rmsd)
{
   TakeCoordsCmd *cmd = new TakeCoordsCmd("Take Coordinates", getSG());
   cmd->getParameter("set")->setString(set);
   cmd->getParameter("elements")->setString(elements);
   cmd->getParameter("coords")->setString(coords);
   cmd->getParameter("align")->setBoolean(align);
   bool ok = execute(cmd);
   if (rmsd) *rmsd = cmd->rmsd();
   return ok;
}


/**
 * The structures Take Coordinates can use: for each other calculation in this
 * folder with as many atoms, its final geometry (last GEOMTRACE frame, as
 * Duplicate with final geometry takes it) when it has one, and its input
 * structure.  A trace without the dummy atoms maps onto the other atoms in
 * order.
 */
void Builder::takeSources(vector<string>& labels, vector<string>& elems,
                          vector<string>& coords)
{
   SGFragment *cur = getSG()->getFragment();
   if (!cur || !p_calculation) return;
   Resource *folder = EDSIFactory::getResource(p_calculation->getURL().getParent());
   vector<Resource*> *kids = folder ? folder->getChildren() : 0;
   for (size_t i = 0; kids && i < kids->size(); i++) {
      PropertyTask *other = dynamic_cast<PropertyTask*>((*kids)[i]);
      if (!other || other->getURL().toString() == p_calculation->getURL().toString())
         continue;
      Fragment *f = other->fragment();
      if (!f) continue;
      const size_t n = f->numAtoms();
      vector<double> xyz[2];   // [0] final geometry, [1] input structure
      for (size_t a = 0; a < n; a++) {
         const double *c = f->atomRef(a)->coordinates();
         for (int k = 0; k < 3; k++) xyz[1].push_back(c[k]);
      }
      PropTSVecTable *tr = dynamic_cast<PropTSVecTable*>(other->getProperty("GEOMTRACE"));
      if (tr && tr->tables() > 0) {
         const vector<double>& v = tr->values(ScanPoint::finalFrame(other, tr));
         vector<size_t> real;
         for (size_t a = 0; a < n; a++)
            if (!f->atomRef(a)->isDummy()) real.push_back(a);
         xyz[0] = xyz[1];
         if (v.size() == 3 * n) {
            xyz[0] = vector<double>(v.begin(), v.end());
         } else if (real.size() != n && v.size() == 3 * real.size()) {
            for (size_t k = 0; k < real.size(); k++)
               for (int j = 0; j < 3; j++) xyz[0][3*real[k]+j] = v[3*k+j];
         } else {
            xyz[0].clear();
         }
      }
      string el;
      for (size_t a = 0; a < n; a++) el += f->atomRef(a)->atomicSymbol() + " ";
      const string tail = other->getURL().getFilePathTail();
      for (int w = 0; w < 2; w++) {
         if (n != cur->numAtoms() || xyz[w].empty()) continue;
         string text;
         char buf[128];
         for (size_t a = 0; a < n; a++) {
            snprintf(buf, sizeof buf, "%.12g %.12g %.12g ", xyz[w][3*a],
                     xyz[w][3*a+1], xyz[w][3*a+2]);
            text += buf;
         }
         labels.push_back(tail + (w == 0 ? " (final geometry)" : " (input structure)"));
         elems.push_back(el);
         coords.push_back(text);
      }
      delete f;
   }
}


/**
 * Edit > Take Coordinates From...: other calculations in this folder, final
 * geometry or input structure (#620).  The element order is checked by
 * the command.
 */
void Builder::OnTakeCoordsClick( wxCommandEvent& event )
{
   SGFragment *frag = getSG()->getFragment();
   if (!frag || frag->numAtoms() == 0 || !p_calculation) {
      reportError("Open a structure in a calculation first.");
      return;
   }
   vector<string> names, elems, coords;
   takeSources(names, elems, coords);
   if (names.empty()) {
      wxMessageBox(_("No other calculation in this folder has a structure "
                     "with the same number of atoms."), _("Take Coordinates"),
                   wxOK | wxICON_INFORMATION, this);
      return;
   }
   string sel;
   vector<int> hl = frag->m_atomHighLight;
   sort(hl.begin(), hl.end());
   for (size_t i = 0; i < hl.size(); ) {
      size_t j = i;
      while (j + 1 < hl.size() && hl[j + 1] == hl[j] + 1) j++;
      char buf[48];
      if (j > i) snprintf(buf, sizeof buf, "%s%d-%d", sel.empty() ? "" : ",", hl[i] + 1, hl[j] + 1);
      else snprintf(buf, sizeof buf, "%s%d", sel.empty() ? "" : ",", hl[i] + 1);
      sel += buf;
      i = j + 1;
   }
   TakeCoordsDialog dlg(this, names, sel);
   if (dlg.ShowModal() != wxID_OK || dlg.source() < 0) return;
   double rmsd = 0;
   if (takeCoordinates(dlg.atoms(), elems[dlg.source()], coords[dlg.source()],
                       dlg.align(), &rmsd) && dlg.align())
      wxMessageBox(wxString::Format(_("Fitted over the other atoms: RMSD %.4f A"),
                                    rmsd), _("Take Coordinates"), wxOK, this);
}


/**
 * Select single-atom ions (by residue name, or unbonded ion elements).
 */
void Builder::OnSelectIonsClick( wxCommandEvent& event )
{
   Command *cmd = new SelectCmd("Select Ions", getSG());
   cmd->getParameter("ions")->setBoolean(true);
   execute(cmd);
}


/**
 * Select backbone atoms of recognized biological structure (chain of
 * amino acids)
 */
void Builder::OnSelectBackboneClick( wxCommandEvent& event )
{
   Command *cmd = new SelectCmd("Select Backbone", getSG());
   cmd->getParameter("backbone")->setBoolean(true);
   execute(cmd);
}


/**
 * Select sidechain atoms of recognized biological structure (chain of
 * amino acids)
 */
void Builder::OnSelectSidechainsClick( wxCommandEvent& event )
{
   Command *cmd = new SelectCmd("Select Sidechains", getSG());
   cmd->getParameter("sidechains")->setBoolean(true);
   execute(cmd);
}


/**
 * Reverse selection so that all unselected atoms are selected.
 */
void Builder::OnSelectReverseClick( wxCommandEvent& event )
{
   Command *cmd = new SelectCmd("Invert Selection", getSG());
   cmd->getParameter("reverse")->setBoolean(true);
   execute(cmd);
}


/**
 * Clear selection
 */
void Builder::OnUnselectClick( wxCommandEvent& event )
{
   Command *cmd = new SelectCmd("Clear Selection", getSG());
   cmd->getParameter("clear")->setBoolean(true);
   execute(cmd);
}


/*!
 * Change to previous mode
 */
void Builder::OnModePrevClick( wxCommandEvent& event )
{
  int newmode = p_currentMode - 1;
  if (newmode < ID_MODE_SELECT) {
    newmode = isReadOnly() ? ID_MODE_ZOOM : ID_MODE_STRUCTLIB;
  }
  wxCommandEvent evt(wxEVT_COMMAND_MENU_SELECTED, newmode);
  //AddPendingEvent(evt);
  GetEventHandler()->ProcessEvent(evt);
  event.Skip();
}


/*!
 * Change to next mode
 */
void Builder::OnModeNextClick( wxCommandEvent& event )
{
  int newmode = p_currentMode + 1;
  if (newmode > ID_MODE_STRUCTLIB || (isReadOnly() && newmode > ID_MODE_ZOOM))
    newmode = ID_MODE_SELECT;
  wxCommandEvent evt(wxEVT_COMMAND_MENU_SELECTED, newmode);
  //AddPendingEvent(evt);
  GetEventHandler()->ProcessEvent(evt);
  event.Skip();
}


void Builder::OnTextctrlCmdEnter( wxCommandEvent& event )
{
  string input = p_cmd->GetValue().ToStdString();
  try {
    Command * cmd = createCommand(input);
    execute(cmd);
  } catch (EcceException& ex) {
    reportError(ex.what());
    
  }
  event.Skip();
}


/*
void Builder::OnTextctrlCmdUpdated( wxCommandEvent& event )
{
   string input = p_cmd->GetValue().c_str();
   if (input[input.size()-1] == '=') {
      input = input.erase(input.size()-1);
      try {
         Command * cmd = createCommand(input);
         execute(cmd);

      } catch (EcceException& ex) {
         reportError(ex.what());

      }
   }
}
*/


/**
 * Rotate the camera to a specific orientation.
 * Values in range -180 to 180
 */
void Builder::rotateTo(float x, float y, float z)
{

  // This code dumps the current rotation matrix
  SbMatrix mx;
  mx = p_viewer->getCamera()->orientation.getValue();

  //cout << "TO: x,y,z" << x << "," << y << "," << z << endl;
  //cout << "X"  << mx[0][0] << " " << mx[0][1] << " " << mx[0][2] << " " << mx[0][3] << endl;
  //cout << "Y"  << mx[1][0] << " " << mx[1][1] << " " << mx[1][2] << " " << mx[1][3] << endl;
  //cout << "Z"  << mx[2][0] << " " << mx[2][1] << " " << mx[2][2] << " " << mx[2][3] << endl;
  //cout << "4 " << mx[3][0] << " " << mx[3][1] << " " << mx[3][2] << " " << mx[3][3] << endl;

  // First rotate back to the origin so we can then rotate to our new view.
  // inverse() provides this starting orientation
  SbRotation origin(mx.inverse());
  p_viewer->rotateCamera(origin);

  mx = p_viewer->getCamera()->orientation.getValue();

  // Bruce put your code here to generate a new matrix from teh values
  // The ui values for x,y,z are;
  // theta: elevation
  double theta = x / 180. * M_PI;
  //  phi turns about the line of sight (z), psi about the vertical (y).
  double phi = z / 180. * M_PI;
  double psi = y / 180. * M_PI;
  double costh = cos(theta);
  double sinth = sin(theta);
  double sinphi, cosphi;
  double sinpsi, cospsi;

  //cout << "theta: "<<theta*180.0/M_PI<<endl;
  //cout << "phi: "<<phi*180.0/M_PI<<endl;
  //cout << "psi: "<<psi*180.0/M_PI<<endl;

  costh = cos(theta);
  sinth = sin(theta);
  cospsi = cos(psi);
  sinpsi = sin(psi);
  cosphi = cos(phi);
  sinphi = sin(phi);
  //
  //Then set the matrix
  SbMatrix mo;
  mo[0][0] = cosphi*cospsi-sinphi*sinpsi*sinth;
  mo[0][1] = costh*sinphi;
  mo[0][2] = cosphi*sinpsi+cospsi*sinphi*sinth;
  mo[0][3] = 0.0;
  mo[1][0] = -cospsi*sinphi-cosphi*sinpsi*sinth;
  mo[1][1] = cosphi*costh;
  mo[1][2] = -sinphi*sinpsi+cosphi*cospsi*sinth;
  mo[1][3] = 0.0;
  mo[2][0] = -costh*sinpsi;
  mo[2][1] = -sinth;
  mo[2][2] = cospsi*costh;
  mo[2][3] = 0.0;
  mo[3][0] = 0.0;
  mo[3][1] = 0.0;
  mo[3][2] = 0.0;
  mo[3][3] = 1.0;
  
  /*
  char mbuf[256];
  sprintf(mbuf,"m00: %12.6f m01: %12.6f m02: %12.6f m03: %12.6f\n",mo[0][0],mo[0][1],mo[0][2],mo[0][3]);
  cout<<mbuf<<endl;
  sprintf(mbuf,"m10: %12.6f m11: %12.6f m12: %12.6f m13: %12.6f\n",mo[1][0],mo[1][1],mo[1][2],mo[1][3]);
  cout<<mbuf<<endl;
  sprintf(mbuf,"m20: %12.6f m21: %12.6f m22: %12.6f m23: %12.6f\n",mo[2][0],mo[2][1],mo[2][2],mo[2][3]);
  cout<<mbuf<<endl;
  sprintf(mbuf,"m30: %12.6f m31: %12.6f m32: %12.6f m33: %12.6f\n",mo[3][0],mo[3][1],mo[3][2],mo[3][3]);
  cout<<mbuf<<endl;
  */


  // Now rotate to the new view
  //SbRotation r(mo);
  p_viewer->rotateCamera(SbRotation(mo));



}

void Builder::OnRotX( wxSpinEvent& event )
{
  applyRotation();
  event.Skip();
}


void Builder::OnRotY( wxSpinEvent& event )
{
  applyRotation();
  event.Skip();
}


void Builder::OnRotZ( wxSpinEvent& event )
{
  applyRotation();
  event.Skip();
}


void Builder::OnViewerChoice( wxCommandEvent& event )
{
  SGContainer *sg = p_sgMgr->getSceneGraph();
  sg->ref();
  SGViewer *viewer = new SGViewer(this, wxID_ANY);
  viewer->setSceneGraph(sg);
  wxAuiPaneInfo pinfo;
  pinfo.Name(p_calculation->getURL().toString()).
          Caption(p_calculation->getURL().toString()).
          PinButton(true).MaximizeButton(true).MinimizeButton(true).
          Left().Show(true);
  p_mgr.AddPane(viewer, pinfo);
  updatePanes();
}


void Builder::OnModeClick( wxCommandEvent& event )
{
  setMode(event.GetId());
  event.Skip();
}


void Builder::OnModeElementClick( wxCommandEvent& event )
{
  // Publishing ElementChanged is what enters Atom mode (see
  // Builder::eventMCB's ShapeChanged handler). It is done here and not by
  // reading the toolbar, whose state is only synced by that chain (#158).
  // The click only activates the tool with the current element; the
  // chooser is the arrow beside it, or a right-click (#286).
  Event evt("ElementChanged", p_currentElement);
  EventDispatcher::getDispatcher().publish(evt);
  toggleModeButton(ID_MODE_ATOM);
}


void Builder::OnModeElementList( wxCommandEvent& event )
{
  showElementChooser();
}


//  A drop-down below its mode tool, else below the toolbar under the
//  pointer. Position() opens at origin + size, so a zero width keeps the
//  popup's left edge on the tool's. Never under the pointer: on Windows the
//  rest of the click then lands on the new popup and dismisses it at once.
void Builder::popupBelowTool(TearableContent *tc, int toolId)
{
  wxRect anchor = ewxToolRect(p_modeToolbar, toolId);
  if (anchor.IsEmpty()) {
    const wxPoint at = p_modeToolbar->ScreenToClient(wxGetMousePosition());
    if (wxRect(p_modeToolbar->GetClientSize()).Contains(at))
      anchor = wxRect(at.x, 0, 1, p_modeToolbar->GetClientSize().y);
  }
  if (anchor.IsEmpty()) {
    tc->Position(wxGetMousePosition(), wxSize(1, 1));
  } else {
    tc->Position(p_modeToolbar->ClientToScreen(anchor.GetTopLeft()),
                 wxSize(0, anchor.GetHeight()));
  }
  tc->Popup();
}


//  The periodic table, below the element tool's arrow, not at the pointer.
TearableContent *Builder::showElementChooser()
{
  wxWindow *pertab;
  if (ElementChooser::enabled()) {
    pertab = new ElementChooser(this, p_currentElement);
  } else {
    pertab = new PerTabPanel(this, false, ID_ITEM_DEFAULT, false, true, true);
    pertab->SetName("Elements");
  }
  TearableContent *tc = new TearableContent(pertab);
  popupBelowTool(tc, ID_MODE_ELEMENT_LIST);
  return tc;
}


void Builder::OnModeShapeClick( wxCommandEvent& event )
{
   ShapeDropDown *l = new ShapeDropDown(
           ShapeData::stringToShape(p_currentShapes[p_currentElement]), this);
   TearableContent *tc = new TearableContent(l);
   l->connectToolKitFW(this);
   popupBelowTool(tc, ID_MODE_SHAPE);
}


void Builder::OnModeBondClick( wxCommandEvent& event )
{
  //  Mode > Bond: the bond kind is the Build panel's choice; publishing it
  //  enters Bond mode (there is no toolbar tool or drop-down any more).
  Event evt("BondChanged", TBond::orderToString(p_currentBond));
  EventDispatcher::getDispatcher().publish(evt);
}


void Builder::OnContextRadioClick( wxCommandEvent& event )
{
  if (p_contextHistory->SetContext(event.GetId())) {
    setContext(p_contextHistory->GetContext().ToStdString());
  }
}


void Builder::OnContextListClick( wxListEvent& event )
{
  //  setContext() selects the row itself, and Windows reports that again each
  //  time; an empty view reads its calculation at every request (#528), so
  //  answering here for the calculation in view would never end.
  const string url = p_contextPanel->ContextAt(event.GetIndex()).ToStdString();
  if (p_calculation && p_calculation->getURL() == url) return;
  setContext(url);
}


void Builder::OnPropertyMenuClick( wxCommandEvent& event )
{
  BuilderRedrawHold hold(this);
  wxString name = p_propertyMenu->GetLabelText(event.GetId());
  if (event.GetId() >= ID_SURFACE_MENU_BASE &&
      event.GetId() < ID_SURFACE_MENU_BASE + 100) {
    selectDetail(name.ToStdString());
    return;
  }
  // A panel the menu only offers is made when it is first chosen.
  if (!p_mgr.GetPane(name).IsOk() && event.IsChecked() &&
      name == "Isotope Pattern" && p_calculation) {
    createPropertyPanel(name.ToStdString());
  }
  wxAuiPaneInfo &pane = p_mgr.GetPane(name);
  if (!pane.IsOk()) {
    return;
  }
  wxWindow *win = pane.window;
  const bool docked = paneGroup(pane) == GROUP_PROPERTIES;
  if (!event.IsChecked()) {
    unfoldPane(pane);
    p_tabHidden.erase(win);
    if (p_detail == win) {
      p_detail = 0;
    }
    pane.Show(false);
    unfocusPanel(win);
    if (p_index && p_index->selected() == pane.name.ToStdString())
      p_index->setSelected("");
  } else {
    pane.Show(true);
    if (docked && p_panelMode == PANELS_ACCORDION) {
      accordionNormalize(win);
    } else if (docked && p_panelMode == PANELS_DETAIL) {
      setDetail(win);
    }
  }
  updatePanes(true);
  if (event.IsChecked()) focusShownPanel(win);
}


/**
 * A property pane the user opens (Properties menu, the Properties list, an
 * accordion caption) takes viz focus, so its overlay is drawn at once and
 * the overlay of the panel that had the viewer goes.  Keyboard focus does
 * not follow a shown pane on either toolkit, so OnChildFocus alone left
 * nothing drawn until a click inside the pane.
 */
void Builder::focusShownPanel(wxWindow *win)
{
  VizPropertyPanel *panel = dynamic_cast<VizPropertyPanel*>(win);
  if (panel && panel->drawsInViewer() && !panel->hasFocus())
    panel->setFocus(true);
  if (panel) panel->openedByUser();
  syncIndexSelection(win);
}


//  A pane that is closed, folded or replaced takes its overlay with it.
void Builder::unfocusPanel(wxWindow *win)
{
  VizPropertyPanel *panel = dynamic_cast<VizPropertyPanel*>(win);
  if (panel) {
    panel->setFocus(false);
    panel->closedByUser();
  }
}


/**
 * Process special keyboard events like delete, esc and whatever else we
 * come up with.
 */
void Builder::OnKeyDown(wxKeyEvent& event)
{
   if (event.GetKeyCode() == WXK_DELETE ||
       event.GetKeyCode() == WXK_NUMPAD_DELETE) {
      deleteKey();
   } else if (event.GetKeyCode() == WXK_BACK) {
      deleteSelection();
   } else if (event.GetKeyCode() == WXK_ESCAPE) {
      escapeKey();
   }
   event.Skip();
}


bool Builder::pauseVibrationKey()
{
  if (!p_calculation) return false;
  for (PropertyPanel *p :
       PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this))
    if (NModePanel *nm = dynamic_cast<NModePanel*>(p))
      if (nm->hasFocus() && nm->togglePause()) return true;
  return false;
}


/// Esc leaves Structure Library, Build and Bond for Select, except in a text
/// field, where it is that field's (cancel an edit).  Returns true if it acted.
bool Builder::escapeKey()
{
  wxWindow *focus = wxWindow::FindFocus();
  if (dynamic_cast<wxTextEntry*>(focus) || dynamic_cast<wxSpinCtrl*>(focus) ||
      dynamic_cast<wxSpinCtrlDouble*>(focus))
    return false;
  if (p_currentMode != ID_MODE_STRUCTLIB && p_currentMode != ID_MODE_ATOM &&
      p_currentMode != ID_MODE_BOND)
    return false;
  setMode(ID_MODE_SELECT);
  return true;
}


/**
 * Provide menu of centering options.
 * The callback is currently handled by the generic event
 *    EVT_RADIOBOX( wxID_ANY, Builder::OnRadioClick)
 */
void Builder::OnToolStyleClick( wxCommandEvent& event )
{
   StyleDropDown *dd = new StyleDropDown(this);
   TearableContent *tc = new TearableContent(dd);
   dd->connectToolKitFW(this);
   tc->Position(wxGetMousePosition(), wxSize(1, 1));
   tc->Popup();
}



void Builder::OnToolTranslatemClick( wxCommandEvent& event )
{
   TranslatePanel *tp = new TranslatePanel(this);
   TearableContent *tc = new TearableContent(tp);
   tp->SetName("Translate Coordinates");
   tp->connectToolKitFW(this);
   tc->Position(wxGetMousePosition(), wxSize(1, 1));
   tc->Popup();
}



void Builder::OnToolGohomeClick( wxCommandEvent& event )
{
  Command *cmd = new GoHomeCmd("Go Home", p_viewer);
  execute(cmd);
  showRotation();
}

// Camera only: orientation back to the home orientation and the whole
// system in view.  Atom coordinates and edits are untouched.
void Builder::OnToolResetViewClick( wxCommandEvent& event )
{
  p_viewer->resetToHomePosition();
  p_viewer->viewAll();
  startView();
}

void Builder::OnToolSethomeClick( wxCommandEvent& event )
{
  Command *cmd = new SetHomeCmd("Set Home", p_viewer);
  execute(cmd);
  showRotation();
  p_homeStored = true;
}


void Builder::OnToolOrientClick( wxCommandEvent& event )
{
}


void Builder::OnToolMenuClick( wxCommandEvent& event )
{
  wxAuiPaneInfo &pane = p_mgr.GetPane(GetMenuBar()->GetLabel(event.GetId()));
  if (pane.name == NAME_TOOL_PBC) {
    p_pbcAutoShown = false;
    // Switching the tool off takes the box with it.
    PBC *pbcPanel = dynamic_cast<PBC*>(pane.window);
    if (pbcPanel && !event.IsChecked()) pbcPanel->showLattice(false);
  }
  // A bare atom or fragment has no residue to rename: give it the default
  // ones, as Make into Residue-Based System does, so the table has rows.
  if (pane.name == NAME_TOOL_RESIDUE_TABLE && event.IsChecked() && !isReadOnly()) {
    Fragment *frag = getSG()->getFragment();
    if (frag->numResidues() == 0 && frag->numAtoms() > 0) {
      getFW().execute(new MakeResidueCmd("Make Residue", getSG()));
    }
  }
  pane.Show(event.IsChecked());
  if (!event.IsChecked()) {
    p_tabHidden.erase(pane.window);
  } else if (p_structureNames.count(pane.name.ToStdString())) {
    unfoldPane(pane);     // asked for by name: open, not its caption bar
  }
  // If its a viz tool, call virtual refresh to force updating
  // Works around bug where we can't override show because it gets
  // called too much by AUI
  WxVizTool *panel = dynamic_cast<WxVizTool*>(pane.window);
  if (panel && event.IsChecked()) {
    panel->refresh();
  }
  updatePanes(true);
  if (event.IsChecked()) {
    makeRoomFor(pane.name);
  }
  debugPrintPaneSizes(p_mgr);


  event.Skip();
}


//  Order of the docked panes in the Properties column: tab strip, list,
//  then the rest by their own position.  Only the order is changed.
void BuilderAuiManager::keepIndexOnTop(wxAuiManager& mgr)
{
  wxAuiPaneInfo &idx = mgr.GetPane(Builder::NAME_PROPERTY_INDEX);
  if (!idx.IsOk() || idx.IsFloating()) return;
  vector<wxAuiPaneInfo*> col;
  wxAuiPaneInfoArray &all = mgr.GetAllPanes();
  for (size_t i = 0; i < all.GetCount(); ++i) {
    wxAuiPaneInfo &pi = all.Item(i);
    if (pi.IsFloating() || pi.IsToolbar() ||
        pi.dock_direction != idx.dock_direction ||
        pi.dock_layer != idx.dock_layer || pi.dock_row != idx.dock_row)
      continue;
    col.push_back(&pi);
  }
  const wxString tabs(Builder::NAME_COLUMN_TABS);
  auto rank = [&](wxAuiPaneInfo *p) {
    return p->name == tabs ? 0 : (p == &idx ? 1 : 2);
  };
  std::stable_sort(col.begin(), col.end(),
      [&](wxAuiPaneInfo *a, wxAuiPaneInfo *b) {
        if (rank(a) != rank(b)) return rank(a) < rank(b);
        return a->dock_pos < b->dock_pos;
      });
  for (size_t k = 0; k < col.size(); ++k) col[k]->dock_pos = (int)k;
}


//  The dock side a drop at the mouse would use, following wxAuiManager::
//  DoDrop: the dock or pane under the pointer, else the nearest window edge.
//  wxAUI_DOCK_NONE when no floating panel is being dragged or nothing docks.
int BuilderAuiManager::dragSideAtMouse(wxString *dragged)
{
  wxPoint mouse = wxGetMousePosition();
  bool dragging = false;
  for (size_t i = 0; i < m_panes.GetCount(); ++i) {
    wxAuiPaneInfo &pi = m_panes.Item(i);
    if (pi.IsFloating() && !pi.IsToolbar() && pi.frame &&
        pi.frame->GetScreenRect().Contains(mouse)) {
      dragging = true;
      if (dragged) *dragged = pi.name;
    }
  }
  if (!dragging || !m_frame) return wxAUI_DOCK_NONE;
  wxPoint pt = m_frame->ScreenToClient(mouse);
  wxAuiDockUIPart *part = HitTest(pt.x, pt.y);
  if (part && part->dock && part->dock->dock_direction != wxAUI_DOCK_CENTER)
    return part->dock->dock_direction;
  if (part && part->pane && part->pane->dock_direction != wxAUI_DOCK_CENTER)
    return part->pane->dock_direction;
  const int edge = 30;
  wxSize sz = m_frame->GetClientSize();
  if (pt.y < edge) return wxAUI_DOCK_TOP;
  if (pt.y > sz.y - edge) return wxAUI_DOCK_BOTTOM;
  if (pt.x < edge) return wxAUI_DOCK_LEFT;
  if (pt.x > sz.x - edge) return wxAUI_DOCK_RIGHT;
  return wxAUI_DOCK_NONE;
}


void BuilderAuiManager::ShowHint(const wxRect& rect)
{
  if (!rect.IsEmpty() && !ctrlHeld()) {
    wxString dragged;
    int side = dragSideAtMouse(&dragged);
    if (!docksWithoutCtrl(dragged, side)) {
      HideHint();
      return;
    }
  }
  wxAuiManager::ShowHint(rect);
}


bool BuilderAuiManager::simulateDrop(const wxString& name, int dir, bool ctrl)
{
  wxAuiPaneInfo &pi = GetPane(name);
  if (!pi.IsOk() || !pi.IsFloating()) return false;
  wxAuiPaneInfo drop = pi;
  drop.Dock().Direction(dir);
  wxAuiPaneInfo target = pi;
  p_ctrlOverride = ctrl ? 1 : 0;
  bool ok = CanDockPanel(pi) && ProcessDockResult(target, drop);
  p_ctrlOverride = -1;
  if (!ok) return false;
  pi = target;
  return !pi.IsFloating();
}


bool BuilderAuiManager::ProcessDockResult(wxAuiPaneInfo& target,
                                          const wxAuiPaneInfo& newPos)
{
  if (target.IsFloating() && !target.IsToolbar() && newPos.IsDocked() &&
      !docksWithoutCtrl(target.name, newPos.dock_direction) && !ctrlHeld())
    return false;
  if (!wxAuiManager::ProcessDockResult(target, newPos)) return false;
  wxAuiPaneInfo &idx = GetPane(Builder::NAME_PROPERTY_INDEX);
  if (idx.IsOk() && !target.IsFloating() && target.name != idx.name &&
      target.name != Builder::NAME_COLUMN_TABS &&
      target.dock_direction == idx.dock_direction &&
      target.dock_layer == idx.dock_layer &&
      target.dock_row == idx.dock_row && target.dock_pos <= idx.dock_pos) {
    //  Ties sort after the list in keepIndexOnTop's stable order.
    target.dock_pos = idx.dock_pos + 1;
  }
  return true;
}


/**
 * Dock every floating pane on the side it came from.  wxAUI recreates a
 * dock side that has emptied, so this works with nothing left docked there.
 */
void Builder::OnDockFloatingPanels(wxCommandEvent& event)
{
  wxAuiPaneInfoArray& panes = p_mgr.GetAllPanes();
  bool changed = false;
  for (size_t i = 0; i < panes.GetCount(); ++i) {
    if (panes[i].IsFloating()) {
      panes[i].Dock();
      changed = true;
    }
  }
  if (changed) updatePanes(true);  // a docked property pane takes the detail slot, or it is hidden
}


// The caption's pin button folds a property pane to its caption bar.
// The resize is deferred so it never runs inside AUI's own event handling.
void Builder::OnPaneButton(wxAuiManagerEvent& event)
{
  wxAuiPaneInfo *pane = event.GetPane();
  if (event.GetButton() != wxAUI_BUTTON_PIN || pane == 0 ||
      (dynamic_cast<PropertyPanel*>(pane->window) == 0 &&
       !p_structureNames.count(pane->name.ToStdString()) &&
       pane->name != NAME_TOOL_LOG)) {
    event.Skip();
    return;
  }
  const wxWeakRef<wxWindow> win(pane->window);   // the pane may close first
  CallAfter([this, win]() { if (win) toggleFold(win); });
}


void Builder::toggleFold(wxWindow *win)
{
  wxAuiPaneInfo &pane = p_mgr.GetPane(win);
  if (!pane.IsOk()) {
    return;
  }
  BuilderRedrawHold hold(this);
  const bool opening = p_folded.count(win) > 0;
  foldPane(win, !opening);
  if (opening && p_panelMode == PANELS_ACCORDION &&
      paneGroup(pane) == GROUP_PROPERTIES) {
    accordionNormalize(win);
  }
  updatePanes();
  if (opening) {
    focusShownPanel(win);
    //  The tables skip selection changes while their window is hidden.
    if (WxVizTool *tool = dynamic_cast<WxVizTool*>(win)) tool->refresh();
  }
}


//  Folds a pane to its caption bar or opens it again.  Does not lay out:
//  the caller does, so several panes can change in one Update().
void Builder::foldPane(wxWindow *win, bool fold)
{
  wxAuiPaneInfo &pane = p_mgr.GetPane(win);
  if (!pane.IsOk() || fold == (p_folded.count(win) > 0)) {
    return;
  }
  if (!fold) {
    unfoldPane(pane);
    return;
  }
  FoldState st = { pane.best_size, pane.min_size, pane.IsResizable(),
                   pane.dock_proportion, win->GetMinSize(), pane.dock_row };
  //  A pane docked across the frame (the Log at the bottom): AUI keeps the
  //  dock's height from when it was open, so a folded one stayed tall, and
  //  Fixed() stopped it stretching along the frame (half width).  Fold it
  //  in a row of its own, which AUI sizes from the caption, and remember
  //  the height it had for unfolding.
  const bool across = pane.dock_direction == wxAUI_DOCK_BOTTOM ||
                      pane.dock_direction == wxAUI_DOCK_TOP;
  if (across && pane.rect.height > 1) {
    st.best.y = pane.rect.height;
  }
  p_folded[win] = st;
  //  AUI floors a pane at its window's minimum, so a folded pane would
  //  keep the content height until the window is hidden.
  //  A property panel re-applies its own floor on every SetMinSize.
  if (PropertyPanel *pp = dynamic_cast<PropertyPanel*>(win)) {
    pp->setPaneMinHeight(1);
  }
  win->wxWindow::SetMinSize(wxSize(st.winMin.x, 1));
  unfocusPanel(win);
  pane.BestSize(wxSize(st.best.x, 1)).MinSize(wxSize(st.min.x, 1));
  if (across) {
    pane.Row(st.row + 1);
  } else {
    pane.Fixed();
  }
  //  In a column too short for every floor AUI serves the panes without a
  //  share first; with one, the last bar was pushed out of the window and
  //  fitToolColumn() saw open panes that had all they need.  Along the
  //  frame the share is the pane's width.
  pane.dock_proportion = across ? 1 : 0;
}


// Puts a folded pane's sizes back without touching the manager's layout.
void Builder::unfoldPane(wxAuiPaneInfo &pane)
{
  map<wxWindow*, FoldState>::iterator it = p_folded.find(pane.window);
  if (it == p_folded.end()) {
    return;
  }
  pane.BestSize(it->second.best).MinSize(it->second.min)
      .Resizable(it->second.resizable).Row(it->second.row);
  pane.dock_proportion = it->second.proportion;
  if (PropertyPanel *pp = dynamic_cast<PropertyPanel*>(pane.window)) {
    pp->setPaneMinHeight(it->second.winMin.y);
  }
  pane.window->wxWindow::SetMinSize(it->second.winMin);
  p_folded.erase(it);
}


// Saves a folded pane with its open sizes: a saved 1px pane would reopen
// empty.  Which tools are folded is a list of its own, see savePaneLayout().
wxString Builder::paneInfoForSave(wxAuiPaneInfo &pane)
{
  map<wxWindow*, FoldState>::iterator it = p_folded.find(pane.window);
  if (it == p_folded.end()) {
    wxAuiPaneInfo copy(pane);
    if (p_tabHidden.count(pane.window)) {
      copy.Show(true);
    }
    //  A floor lowered for this screen is not part of the layout.
    map<wxWindow*, int>::const_iterator floor = p_paneFloor.find(pane.window);
    if (floor != p_paneFloor.end() && copy.min_size.y < floor->second) {
      copy.MinSize(wxSize(copy.min_size.x, floor->second));
    }
    return p_mgr.SavePaneInfo(copy);
  }
  wxAuiPaneInfo copy(pane);
  if (p_tabHidden.count(pane.window)) {
    copy.Show(true);
  }
  copy.BestSize(it->second.best).MinSize(it->second.min)
      .Resizable(it->second.resizable).Row(it->second.row);
  copy.dock_proportion = it->second.proportion;
  return p_mgr.SavePaneInfo(copy);
}


void Builder::OnPaneClose(wxAuiManagerEvent& event)
{
  if (event.pane->name == NAME_TOOL_STRUCTLIB) {
    setMode(ID_MODE_SELECT);
    //wxCommandEvent event(wxEVT_COMMAND_MENU_SELECTED, ID_MODE_SELECT);
    //AddPendingEvent(event);
  } else {
    wxString name(event.pane->name);
    wxWindow *win = event.pane->window;
    if (name == NAME_TOOL_PBC) {
      p_pbcAutoShown = false;
      PBC *pbcPanel = dynamic_cast<PBC*>(win);
      if (pbcPanel) pbcPanel->showLattice(false);
    }
    //  A closed tool keeps its fold: the Residue Table comes back by itself
    //  with the next protein, and then as the bar it was.
    if (!p_structureNames.count(name.ToStdString())) unfoldPane(*event.pane);
    p_tabHidden.erase(win);
    if (p_detail == win) {
      p_detail = 0;
    }
    int tool_id = p_toolMenu->FindItem(name);
    int prop_id = p_propertyMenu->FindItem(name);
    if (tool_id != wxNOT_FOUND) {
      p_toolMenu->Check(tool_id, false);
    }
    if (prop_id != wxNOT_FOUND) {
      p_propertyMenu->Check(prop_id, false);
    }
    // turn off focus when panel is not shown
    VizPropertyPanel *panel = dynamic_cast<VizPropertyPanel*>(win);
    if (panel) {
      panel->setFocus(false);
      panel->closedByUser();
    }

    // Fix for saving the open/close state for floated windows
    // Without explicitly telling it to save the pane layout after processing
    // the close, it won't do it automatically like docked panes
    // GDB 3/26/10
    wxAuiManagerEvent evt(wxEVT_EWXAUI_UPDATE);
    AddPendingEvent(evt);
  }
}


void Builder::OnChildFocus(wxChildFocusEvent& event)
{
  // See the comment on this event's binding in the event table above.
  // Walk up from whatever control just received focus until we find the
  // VizPropertyPanel that owns it (the focused window is usually a child
  // control nested inside the panel, not the panel itself), then treat
  // that exactly like the old ewxAUI "take focus" caption-button click.
  // setFocus(true) -> doFocus() already clears focus off any other viz
  // panel for the same calc, so no explicit loop is needed here.
  //
  //  TWO THINGS THIS MUST NOT MISTAKE FOR A USER CLICK (#111).  A panel
  //  taking viz focus is not cosmetic: receiveFocus() puts that property's
  //  overlay into the viewer -- vectors, charge colouring, an animated
  //  geometry trace -- so anything that reaches here without the user
  //  having asked for it ends up as a viewer full of overlapping overlays
  //  that have to be switched off one at a time.
  //
  //  1. Focus changes caused by BUILDING the panels.  updatePropertyMenus()
  //     creates a panel per property the calculation has data for, every
  //     time it gains one, and loadPaneLayout() detaches and re-docks the
  //     lot; both end in wxAuiManager::Update(), which shows, hides and
  //     reparents windows.  Whether GTK moves keyboard focus while that
  //     happens is not ours to decide and differs by version and display
  //     server -- measured as not happening under X11/GTK3 here, which is
  //     exactly why it must not be relied on.  p_panelBuildDepth says
  //     "this focus change is ours, not the user's".
  //  2. Focus landing in a pane that is not even on screen.  A hidden
  //     window should not be focusable at all, but AUI hides panes by
  //     hiding their window mid-Update(), so refuse it explicitly rather
  //     than trusting the ordering.
  //
  if (p_panelBuildDepth > 0) {
    event.Skip();
    return;
  }
  wxWindow *win = event.GetWindow();
  VizPropertyPanel *panel = NULL;
  while (win && !(panel = dynamic_cast<VizPropertyPanel*>(win))) {
    win = win->GetParent();
  }
  //  The panel's own "Show in viewer" box decides for itself; taking focus
  //  here first would make the click that ticks it untick it.
  if (panel && panel->drawsInViewer() && !panel->hasFocus() &&
      !panel->staysHidden() &&
      event.GetWindow() != panel->viewerToggle()) {
    wxAuiPaneInfo &pinfo = p_mgr.GetPane(panel);
    if (pinfo.IsOk() && pinfo.IsShown()) {
      panel->setFocus(true);
    }
  }
  if (panel) {
    wxAuiPaneInfo &shown = p_mgr.GetPane(panel);
    if (shown.IsOk() && shown.IsShown()) syncIndexSelection(panel);
  }
  event.Skip();
}


void Builder::OnPaneTakeFocus(wxAuiManagerEvent& event)
{
  wxBusyCursor c;

  // let the pane's window handle the event first
  if (event.pane->window && event.pane->window->GetEventHandler()->ProcessEvent(event)) {
    return;
  }
  // this will clear the focus on all viz panels while setting the given one
  VizPropertyPanel *panel;
  if ((panel = dynamic_cast<VizPropertyPanel*>(event.pane->window))) {
    // NOTE: wxAuiPaneInfo has no HasFocus() in stock wx3.2 (it was an
    // ewxAUI addition tied to the removed take-focus caption button, whose
    // click is what used to drive this handler - see EwxAuiCompat.H).
    bool gettingFocus = true;
    panel->setFocus(gettingFocus);
    // toggle it open if not already
    if (gettingFocus && !event.pane->IsShown()) {
      event.pane->Show();
    }
  }
}


void Builder::OnPaneAddFocus(wxAuiManagerEvent& event)
{
  wxBusyCursor c;

  // let the pane's window handle the event first
  if (event.pane->window && event.pane->window->GetEventHandler()->ProcessEvent(event)) {
    return;
  }
  // clear focus on all viz panels that aren't pinned and set the given one
  VizPropertyPanel *panel;
  if ((panel = dynamic_cast<VizPropertyPanel*>(event.pane->window))) {
    // NOTE: wxAuiPaneInfo has no IsPinned() in stock wx3.2 (it was an
    // ewxAUI addition tied to the removed add-focus/pin caption button,
    // whose click is what used to drive this handler - see
    // EwxAuiCompat.H).
    bool gettingFocus = true;
    panel->setPinned(gettingFocus);
    // toggle it open if not already
    if (gettingFocus && !event.pane->IsShown()) {
      event.pane->Show();
    }
  }
}


void Builder::OnPaneOptions(wxAuiManagerEvent& event)
{
  // let the pane's window handle the event first
  if (event.pane->window && event.pane->window->GetEventHandler()->ProcessEvent(event)) {
    return;
  }
  TearableContentProvider * tcp;
  if ((tcp = dynamic_cast<TearableContentProvider*>(event.pane->window))) {
    TearableContent * tc = new TearableContent(tcp->GetTearableContent());
    tc->Position(wxGetMousePosition(), wxSize(1,1));
    tc->Popup();
  }
}


void Builder::OnPanelContextMenu(wxContextMenuEvent& event)
{
  // Every TearableContentProvider's options menu became unreachable when
  // the wx3.2 AUI port dropped the custom ewxAUI pane-caption buttons (see
  // EwxAuiCompat.H): NModePanel's Show Table / Show Graph switch, and the
  // equivalents on MoPanel, PartialCharges, GeomTracePropertyPanel,
  // VecAtomSpectrum, VecAtomTensor and Cube. The menus themselves were
  // never removed -- nothing could open them. Restoring one trigger here
  // revives all of them at once rather than adding a control to each.
  wxWindow *win = wxDynamicCast(event.GetEventObject(), wxWindow);
  TearableContentProvider *tcp = NULL;
  while (win && !(tcp = dynamic_cast<TearableContentProvider*>(win))) {
    win = win->GetParent();
  }
  if (!tcp) {
    // Right-clicks anywhere else -- the 3-D viewer above all -- must keep
    // reaching whatever already handles them.
    event.Skip();
    return;
  }

  wxWindow *content = tcp->GetTearableContent();
  if (!content) {
    event.Skip();
    return;
  }
  TearableContent *tc = new TearableContent(content);
  tc->Position(wxGetMousePosition(), wxSize(1,1));
  tc->Popup();
}


void Builder::OnPaneOpen(wxAuiManagerEvent& event)
{
  wxBusyCursor c;

  // let the pane's window handle the event first
  if (event.pane->window && event.pane->window->GetEventHandler()->ProcessEvent(event)) {
    return;
  }
  VizPropertyPanel *panel;
  if ((panel = dynamic_cast<VizPropertyPanel*>(event.pane->window))) {
    bool gettingFocus = !event.pane->IsShown();
    panel->setFocus(gettingFocus);
  }

  // custom user message for the case of animating trajectories with the
  // atom table open
  if (event.pane->name == "Trajectory" &&
      !event.pane->IsShown() &&
      p_mgr.GetPane(NAME_TOOL_ATOM_TABLE).IsShown() &&
      !p_folded.count(p_mgr.GetPane(NAME_TOOL_ATOM_TABLE).window)) {
    showMessage("Animating a trajectory with the atom table open will slow the frame rate.");
  }
}


void Builder::OnAuiUpdate(wxAuiManagerEvent& event)
{
  savePaneLayout();
}


void Builder::OnShowCmdClick( wxCommandEvent& event )
{
  if (getenv("ECCE_DEVELOPER")) {
    p_cmd->Show(event.IsChecked());
    p_mainSizer->Layout();
  }
}


void Builder::OnCloseClick( wxCommandEvent& event )
{
  if (isDirty(p_calculation)) {
    int ret;
    long buttonFlags = wxYES_NO | wxYES_DEFAULT | wxICON_QUESTION | wxCANCEL;
    ewxMessageDialog dlg(this, "The current calculation has unsaved changes!  "
                        "Do you want to save changes before closing?",
                        "Save Builder Changes?", buttonFlags);
    ret = dlg.ShowModal();
    if (ret == wxID_YES) {
      if (!doSave()) return;      // the message says why; nothing is lost
    } else if (ret == wxID_CANCEL) {
      return;
    }
  }

  doClose(p_calculation->getURL());
}


void Builder::OnSaveClick( wxCommandEvent& event )
{
  doSave();
}


void Builder::OnSaveasClick( wxCommandEvent& event )
{
  doSaveAs();
}


void Builder::OnSaveThumbClick( wxCommandEvent& event )
{
  doSaveThumb();
  notifySubject(); // TODO is this abuse of this function?
}


void Builder::OnDumpsgClick( wxCommandEvent& event )
{
   Command *cmd = new DumpSGCmd("Dump scene graph", p_viewer);
   execute(cmd);
}


bool Builder::areLabelsOn() const
{
  return false;
}


/**
 * Updates the statusbar save icon and the menu bar to reflect
 * user's current capability to save the system based on whether or
 * not changes have been made.
 */
void Builder::setUnsavedState(bool flag)
{
  /*
  if (p_task && getEditStatus() != "READONLY") {
    if (flag) {
      // ::modified is tied to Save but not SaveAs
      setEditStatus("MODIFIED");
    } else {
      setEditStatus("EDIT");
    }
    p_fileToolbar->EnableTool(wxID_SAVE, flag);
    p_fileMenu->Enable(wxID_SAVE, flag);
  } else {
    p_fileToolbar->EnableTool(wxID_SAVE, false);
    p_fileMenu->Enable(wxID_SAVE, false);
  }
  */
}


/**
 * Prepare the system and save to calculation.
 * Returns false if the structure was not saved.
 */
bool Builder::doSave()
{
  //  Saving a structure sets the state to Created, which would turn a run
  //  calculation with its results into an unrun one.  The menu is disabled
  //  then, but not every caller goes through it.
  //  The stored state is read again: the job may have been submitted from
  //  another program whose message has not come.
  if (dynamic_cast<TaskJob*>(p_calculation))
    EDSIFactory::changePoolResource(p_calculation->getURL());
  if (p_calculation && isReadOnly()) {
    updateSave();
    //  Fragment definitions change nothing the run computed (#1108).
    ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_calculation);
    const string url = p_calculation->getURL().toString();
    if (task && p_fragmentsDefined[url] && !isDirty()) {
      string why;
      if (!Counterpoise::validate(*getSG()->getFragment(), why)) {
        fprintf(stderr, "BUILDER: fragments not stored: %s\n", why.c_str());
        showMessage("The fragment definitions were not stored.  " + why, true);
        return false;
      }
      if (task->storeFragmentDefinitions(*getSG()->getFragment())) {
        p_fragmentsDefined[url] = false;
        showMessage("The fragment definitions were stored; the calculation itself "
                    "is unchanged.", false);
        return true;
      }
      showMessage("The fragment definitions could not be stored.  " + task->messages(), true);
      return false;
    }
    fprintf(stderr, "BUILDER: save refused, the calculation is read-only\n");
    showMessage("This calculation is read-only: its structure was not saved.  "
                "Use File > Save As to keep a changed structure.", true);
    return false;
  }
  //  Writing back would drop the file's other records (#1259).
  if (p_calculation && !p_calculation->canSaveInPlace()) {
    if (getenv("ECCE_BUILDER_SCRIPT")) {   // test hook: no modal dialog
      fprintf(stderr, "BUILDER: save goes to Save As\n");
      return true;
    }
    return doSaveAs();
  }
  if (p_saveProbe) p_saveProbe("start");
  wxBusyCursor busy;
  if (p_saveProbe) p_saveProbe("busy");

   // Move 'em out prior to save since they cannot be properly handled
   // by our scripts or codes
   //TODO
   //execute("CmdRemoveGhosts", (ICommandObject*)p_SG);

   // forcibly set the name and charge here.  Otherwise, a bad name
   // could be generated (new or clone) and never reset.
   //TODO
   //getCM()->setParam("CmdCSName", "name",getnameTexti()->gettextValue());
   //execute("CmdCSName",(ICommandObject*)p_SG));

   //TODO
   //int comboVal = getchargeComboi()->getintegerValue();
   //getCM()->setParam("CmdCSCharge", "charge", comboVal);
   //afterCommand(getCM()->execute("CmdCSCharge",(ICommandObject*)p_SG));

   /*
      char *symmetry = getsymmetryTexti()->gettextValue();
      if (symmetry && strlen(symmetry) != 0) {
      getCM()->setParam("CmdAssignSymmetry", "group", symmetry);
      } else {
      getCM()->setParam("CmdAssignSymmetry", "group", "C1");
      }
      getCM()->execute("CmdAssignSymmetry",(ICommandObject*)p_SG);
    */

  SGFragment *frag = getSG()->getFragment();
  string msg,title;
  bool abortFlag = false;
  if (p_calculation->promptBeforeSave(frag,msg,title)) {
    ewxMessageDialog dialog(this, msg, title,
                            wxYES_NO|wxNO_DEFAULT|wxICON_QUESTION);
    abortFlag = (dialog.ShowModal() == wxID_NO);
  }
  //  Storing the structure makes the calculation Created.  A Ready one whose
  //  atoms, charge and multiplicity stay as they were keeps its settings: its
  //  deck is written again from them and it stays Ready (#1580).
  ICalculation *icalc = dynamic_cast<ICalculation*>(p_calculation);
  TaskJob *job = dynamic_cast<TaskJob*>(p_calculation);
  const string url = p_calculation->getURL().toString();
  const bool wasReady = icalc && job &&
                        job->getState() == ResourceDescriptor::STATE_READY;
  string changed;
  bool handEdited = false;
  if (wasReady && !abortFlag) {
    std::unique_ptr<Fragment> before(icalc->fragment());
    changed = before ? DeckWriter::atomsChanged(*before, *frag)
                     : string("there was no stored structure");
    if (changed.empty() && p_spinChanged[url])
      changed = "the multiplicity changed";
    //  Regenerating would lose a hand edit; the editor asks about it.
    handEdited = changed.empty() &&
                 InputMark::state(job) != InputMark::UNTOUCHED;
  }
  if (!abortFlag) {
    if (p_calculation->fragment(frag)) {
      if (p_saveProbe) p_saveProbe("stored");
      bool& defined = p_fragmentsDefined[p_calculation->getURL().toString()];
      string why;
      if (defined && !Counterpoise::validate(*frag, why))
        showMessage("Saved, but the fragments cannot be used for a counterpoise "
                    "correction yet.  " + why, false);
      defined = false;
      saveConstraints();
      p_spinChanged[url] = false;
      if (wasReady) {
        string deckWhy;
        if (!changed.empty())
          showMessage("Saved.  The calculation needs the Calculation Editor "
                      "again because " + changed + ": there the runtype "
                      "details, which can number atoms (scan coordinates, "
                      "frozen atoms), go back to their defaults, and the "
                      "geometry constraints and fragment definitions, which "
                      "number atoms too, need checking.", false);
        else if (handEdited)
          showMessage("Saved.  The input file was edited by hand, so it was "
                      "not written again: the Calculation Editor asks whether "
                      "to keep it.", false);
        else if (DeckWriter::makeReadyIfComplete(icalc, deckWhy))
          showMessage("Saved.  Only coordinates changed, so the calculation "
                      "stays Ready with its settings; the input file was "
                      "written again with the new coordinates.", false);
        else
          showMessage("Saved, but the input file could not be written again: " +
                      deckWhy + "  Open the Calculation Editor and save there.",
                      true);
      }
      setDirty(false);
      // Add a check to make warn them if they are saving with nubs
      // Do after save so empirical formula is regenerated
      string formula = frag->formula();
      if (STLUtil::containsString(formula,string("Nub"))) {
        showMessage("Saved as it is. The structure has " + frag->openBondsText() +
            ", drawn as orange balls. A calculation needs them closed: Add H "
            "puts a hydrogen atom on each, or select the balls and delete "
            "them.", false);
      }
      updateSave();
      updateResource();
      doSaveThumb();
      if (p_saveProbe) p_saveProbe("thumb");
      notifySubject();
      return true;
    }
    showMessage("Unable to save changes.", true);
  }
  return false;
}


bool Builder::doSaveAs(const bool& imagesOnly)
{
  bool stored = false;
  SaveExperimentAsDialog dialog(this);
  if (imagesOnly) {
    dialog.setSaveAsFilterIndex(dialog.getImageIndex());
  }
  int returnCode = dialog.ShowModal();
  if (returnCode == wxID_OK) {
    if (dialog.canSave()) {
      string context;
      if (dialog.doSave(getSG()->getFragment(), context)) {
        stored = true;
        if (CalculationFactory::canOpen(context)) {
          string lastContext = p_calculation->getURL();
          setContext(context);
          //doClose(lastContext, false);
        } else if (getSG()->getFragment()->numAtoms() > 0) {
          // An empty structure gives a file no reader accepts (an XYZ
          // with 0 atoms); it was saved, and there is nothing to open.
          wxLogWarning("Can't open recently saved %s", context.c_str());
        }
      } else {
        wxLogError("Save failed");
      }
    } else {
      SFile *file = TempStorage::getTempFile();

      wxString filename = dialog.GetFilename();
      wxString type = dialog.getType();
      wxString ext = dialog.getExt();
      wxString exts = dialog.getExts();
  
      // append extension to filename if one doesn't exist
      if (exts.Upper().Find(ext.Upper()) == wxNOT_FOUND) {
        ext = exts.BeforeFirst('|');
        filename << "." << ext;
      }
      
      // normally, temp filename is not changed, but it's needed for image conv
      file->move(file->path() + "." + ext.ToStdString());
  
      if (writeFragmentToImageFile(file, type, ext)) {
        // now 'upload' new image where we really want it to go
        string path = dialog.GetPath().ToStdString();
        EcceURL url(path);
        Resource * resource = EDSIFactory::getResource(url.getParent());
        if (resource == 0) {
          // shouldn't happen
          wxLogError("Could not save as image for %s", url.toString().c_str());
        } else {
          resource = resource->createChild(filename.ToStdString(), file);
          if (resource == 0) {
            wxLogError("Could not save as image for %s",url.toString().c_str());
          } else {
            dialog.notifyCreate(resource->getURL().toString());
          }
        }
      }
    
      // cleaup
      if (file->exists()) file->remove();
      delete file;
    }
  }
  return stored;
}


bool Builder::editFragments(const string& name,
                            const std::function<bool(Fragment&, string&)>& edit,
                            string& error)
{
  error.clear();
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  if (!frag || frag->numAtoms() == 0) {
    error = "No structure atoms";
    return false;
  }
  bool changed = false;
  if (p_calculation && isReadOnly()) {
    //  Definitions change nothing the run computed (#1108); undo would put
    //  a whole older structure back.
    changed = edit(*frag, error);
  } else {
    //  The command outlives this call, and Redo writes the text again.
    std::shared_ptr<string> why = std::make_shared<string>();
    changed = execute(new EditFragmentsCmd(name, getSG(), [edit, why](Fragment& f) {
      why->clear();
      return edit(f, *why);
    }));
    error = *why;
  }
  if (changed) {
    if (p_calculation) p_fragmentsDefined[p_calculation->getURL().toString()] = true;
    setDirty(true);
    updateSave();
    if (p_fragmentsPanel && p_fragmentsPanel->IsShown())
      p_fragmentsPanel->refresh();
  }
  return changed;
}


void Builder::OnGeomConstraints(wxCommandEvent& event)
{
  showConstraints();
}


void Builder::showConstraints()
{
  showTool(NAME_TOOL_CONSTRAINTS);
}


void Builder::showTool(const string& name, bool show)
{
  const int tool = p_toolMenu->FindItem(name);
  if (tool == wxNOT_FOUND) return;
  p_toolMenu->Check(tool, show);
  wxCommandEvent click(wxEVT_MENU, tool);
  click.SetInt(show);
  GetEventHandler()->ProcessEvent(click);
}


/**
 * The constraints of the current structure.  They are built from the
 * calculation's stored ones (and its code's rules) the first time they are
 * needed, and follow the fragment's atoms by pointer after that.
 */
GeomConstraintModel *Builder::constraintModel(bool create)
{
  if (!p_calculation) return 0;
  const string url = p_calculation->getURL().toString();
  map<string, GeomConstraintModel*>::iterator it = p_constraintModels.find(url);
  SGFragment *frag = getSG()->getFragment();
  if (it != p_constraintModels.end()) {
    if (frag && !it->second->follows(*frag)) constraintsFollowStructure();
    return it->second;
  }
  if (!create || !frag) return 0;

  GeomConstraintModel *model = new GeomConstraintModel(*frag, GeomConstraintRules());
  if (ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_calculation))
    task->getGeomConstraintModel(*model);
  p_constraintModels[url] = model;
  p_constraintHistory.erase(url);
  rememberConstraints(url, *model);
  return model;
}


vector<Builder::ConstraintRecord>
Builder::constraintRecords(const GeomConstraintModel& model)
{
  vector<ConstraintRecord> records;
  vector<GeomConstraint*> *groups[4] = {
      model.getAtomConstraints(), model.getBondConstraints(),
      model.getAngleConstraints(), model.getTorsionConstraints()};
  for (int g = 0; g < 4; g++) {
    for (GeomConstraint *c : *groups[g]) {
      const GeomRestraint *spring = dynamic_cast<const GeomRestraint*>(c);
      ConstraintRecord r = { vector<int>(), spring != 0,
                             c->getNumAtoms() > 1 ? c->getConstraintValue() : 0.0,
                             spring ? spring->getRestraintValue() : 0.0,
                             c->getScanStep(), c->getScanSteps() };
      vector<TAtm*> *atoms = c->getAtoms();
      for (TAtm *atom : *atoms) r.atoms.push_back(atom->index());
      delete atoms;
      records.push_back(r);
    }
    delete groups[g];
  }
  return records;
}


//  Hashes of the elements in order, and of those with the coordinates.
static void structureHashes(const Fragment& frag, size_t& elements,
                            size_t& structure)
{
  auto mix = [](size_t h, size_t v) {
    return h ^ (v + 0x9e3779b9 + (h << 6) + (h >> 2));
  };
  const int n = frag.numAtoms();
  elements = structure = n;
  for (int i = 0; i < n; i++) {
    const TAtm *atom = frag.atomRef(i);
    elements = mix(elements, atom->atomicNumber());
    structure = mix(structure, atom->atomicNumber());
    const double *x = atom->coordinates();
    for (int k = 0; k < 3; k++) structure = mix(structure, std::hash<double>()(x[k]));
  }
}


void Builder::rememberConstraints(const string& url,
                                  const GeomConstraintModel& model)
{
  std::deque<ConstraintSnapshot>& history = p_constraintHistory[url];
  //  Most structures have no constraints: hash nothing for them.
  if (model.size() == 0 && history.empty()) return;
  ConstraintSnapshot now;
  now.records = constraintRecords(model);
  structureHashes(model.getFragment(), now.elements, now.structure);
  now.numbering = 0;
  if (!history.empty()) {
    const ConstraintSnapshot& last = history.back();
    bool same = now.elements == last.elements;
    if (same && now.records.size() == last.records.size())
      for (size_t i = 0; same && i < now.records.size(); i++)
        same = now.records[i].atoms == last.records[i].atoms;
    now.numbering = last.numbering + (same ? 0 : 1);
    if (now.structure == last.structure) history.pop_back();
  }
  history.push_back(now);
  if (history.size() > 200) history.pop_front();
}


/**
 * The structure's fragment was replaced (undo, redo): the model's atoms are
 * freed.  Makes the constraints again on the atoms with the same numbers.
 * After an edit that kept the numbering these are the latest constraints;
 * after one that did not, those of the structure that has come back.
 * @return what the user should know, or empty
 */
string Builder::adoptConstraints(const string& url, GeomConstraintModel& model)
{
  SGFragment *frag = getSG()->getFragment();
  const int before = model.size();
  model.clear();        // before setFragment: it touches no atom
  model.setFragment(*frag);
  std::deque<ConstraintSnapshot>& history = p_constraintHistory[url];
  if (history.empty()) return "";

  size_t elements, structure;
  structureHashes(*frag, elements, structure);
  const ConstraintSnapshot *from = 0;
  for (size_t i = history.size(); !from && i-- > 0; )
    if (history[i].structure == structure) from = &history[i];
  const ConstraintSnapshot& last = history.back();
  if (last.elements == elements && (!from || from->numbering == last.numbering))
    from = &last;

  if (from) {
    for (const ConstraintRecord& r : from->records) {
      try {
        if (r.atoms.size() == 1) {
          model.fixAtoms(r.atoms);
          continue;
        }
        if (r.restraint ? model.addRestraint(r.atoms) : model.addConstraint(r.atoms))
          continue;
        vector<GeomConstraint*> *made = r.atoms.size() == 2 ? model.getBondConstraints()
            : r.atoms.size() == 3 ? model.getAngleConstraints()
            : model.getTorsionConstraints();
        if (!made->empty()) {
          GeomConstraint *c = made->back();
          c->setConstraintValue(r.value);
          if (r.scanSteps > 0) c->setScan(r.scanSteps, r.scanStep);
          if (GeomRestraint *spring = dynamic_cast<GeomRestraint*>(c))
            spring->setRestraintValue(r.spring);
        }
        delete made;
      } catch (InvalidException&) {
        // reported by the count below
      }
    }
  }
  rememberConstraints(url, model);
  if (model.size() == before) return "";
  p_constraintsDirty[url] = true;
  return "The structure was replaced: it had " + std::to_string(before) +
         " constraint(s), now " + std::to_string(model.size()) + ".";
}


/**
 * After every edit of the atoms, whether or not the panel is open: a
 * constraint on a deleted atom has to go now, since a new atom can get the
 * freed address and would take the constraint over.  The only place that
 * takes constraints away for the structure: elsewhere it would happen without
 * a message, and nothing would be left here to report.
 */
void Builder::constraintsFollowStructure()
{
  if (!p_calculation) return;
  const string url = p_calculation->getURL().toString();
  map<string, GeomConstraintModel*>::iterator it = p_constraintModels.find(url);
  if (it == p_constraintModels.end()) return;
  SGFragment *frag = getSG()->getFragment();
  if (!frag) return;
  GeomConstraintModel& model = *it->second;
  string news;
  if (!model.follows(*frag)) {
    news = adoptConstraints(url, model);
  } else if (model.size() > 0 || !p_constraintHistory[url].empty()) {
    const int gone = model.cleanUnmatchedAtoms();
    if (gone > 0) {
      p_constraintsDirty[url] = true;
      news = std::to_string(gone) + (gone == 1 ? " constraint was" : " constraints were") +
             " removed with the deleted atoms. Undo brings the atoms and the "
             "constraints back.";
    }
    rememberConstraints(url, model);
  }
  if (news.empty()) return;
  if (p_constraintsPanel && p_constraintsPanel->IsShown())
    p_constraintsPanel->setMessage(news);   // its refresh() calls this function
  else
    showMessage(news, false);
}


vector<int> Builder::constraintSelection()
{
  SGFragment *frag = getSG()->getFragment();
  return frag ? frag->m_atomHighLight : vector<int>();
}


void Builder::constraintsEdited()
{
  if (!p_calculation) return;
  const string url = p_calculation->getURL().toString();
  p_constraintsDirty[url] = true;
  if (GeomConstraintModel *model = constraintModel(false))
    rememberConstraints(url, *model);
  setDirty(true);
  updateSave();
}


bool Builder::saveFromConstraints()
{
  return doSave();
}


bool Builder::constraintsUnsaved() const
{
  if (!p_calculation) return false;
  auto it = p_constraintsDirty.find(p_calculation->getURL().toString());
  return it != p_constraintsDirty.end() && it->second;
}


void Builder::OnAddDummy(wxCommandEvent& event)
{
  string codeName;
  if (!dummyAtomsSupported(codeName)) {
    showMessage(codeName + " does not support dummy atoms; none can be "
                "added to this calculation.", true);
    return;
  }
  SGFragment *frag = getSG()->getFragment();
  vector<int> pick;
  if (frag)
    for (size_t i = 0; i < frag->m_atomHighLight.size(); i++)
      if (!frag->atomRef(frag->m_atomHighLight[i])->isNub())
        pick.push_back(frag->m_atomHighLight[i]);
  if (pick.size() < 2) {
    showMessage("Select at least two atoms first: the dummy atom is placed "
                "from them.", true);
    return;
  }
  // The axis mode suits a centre bonded to the others (methane's C and H).
  bool allBonded = true;
  const vector<TBond*>& bl = frag->atomRef(pick[0])->bondList();
  for (size_t i = 1; i < pick.size(); i++) {
    bool found = false;
    for (size_t b = 0; b < bl.size(); b++)
      if (bl[b]->atom1() == frag->atomRef(pick[i]) ||
          bl[b]->atom2() == frag->atomRef(pick[i])) found = true;
    allBonded = allBonded && found;
  }

  wxDialog dlg(this, wxID_ANY, "Add Dummy Atom");
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  wxRadioButton *beyond = new wxRadioButton(&dlg, wxID_ANY,
      "On the axis through the atom picked first, beyond it",
      wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
  wxRadioButton *between = new wxRadioButton(&dlg, wxID_ANY,
      "On the axis through the atom picked first, between it and the others");
  wxRadioButton *centre = new wxRadioButton(&dlg, wxID_ANY,
      "At the centre of the selected atoms");
  top->Add(beyond, 0, wxALL, 6);
  top->Add(between, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);
  top->Add(centre, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  wxStaticText *label = new wxStaticText(&dlg, wxID_ANY,
      wxString::FromUTF8("Distance from the atom picked first (\xC3\x85):"));
  wxSpinCtrlDouble *dist = new wxSpinCtrlDouble(&dlg, wxID_ANY, "1.0",
      wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0.1, 10.0, 1.0, 0.1);
  row->Add(label, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
  row->Add(dist, 0);
  top->Add(row, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);
  top->Add(dlg.CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, 6);
  dlg.SetSizerAndFit(top);
  (allBonded ? beyond : centre)->SetValue(true);
  auto sync = [&](wxCommandEvent&) {
    const bool on = !centre->GetValue();
    label->Enable(on);
    dist->Enable(on);
  };
  for (wxRadioButton *r : {beyond, between, centre})
    r->Bind(wxEVT_RADIOBUTTON, sync);
  wxCommandEvent ev;
  sync(ev);
  if (dlg.ShowModal() != wxID_OK) return;

  const string err = addDummyAtom(centre->GetValue() ? DUMMY_CENTRE :
      (beyond->GetValue() ? DUMMY_BEYOND : DUMMY_BETWEEN), dist->GetValue());
  if (!err.empty()) showMessage(err, true);
}


void Builder::OnAddSmiles(wxCommandEvent& event)
{
  wxDialog dlg(this, wxID_ANY, "Add from SMILES");
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  top->Add(new wxStaticText(&dlg, wxID_ANY,
      "SMILES, with charges and stereochemistry, e.g. [NH3+][C@@H](C[S-])C(=O)[O-]"),
      0, wxALL, 6);
  wxTextCtrl *text = new wxTextCtrl(&dlg, wxID_ANY, "", wxDefaultPosition,
                                    wxSize(460, -1));
  top->Add(text, 0, wxLEFT | wxRIGHT | wxEXPAND, 6);
  wxCheckBox *ext = new wxCheckBox(&dlg, wxID_ANY,
      "Fully extended start (chain torsions at 180 degrees)");
  top->Add(ext, 0, wxALL, 6);
  // Room for the message is kept from the start, so nothing jumps.
  wxStaticText *note = new wxStaticText(&dlg, wxID_ANY, " ");
  top->Add(note, 0, wxLEFT | wxRIGHT | wxEXPAND, 6);
  top->Add(dlg.CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, 6);
  dlg.SetSizerAndFit(top);
  dlg.Bind(wxEVT_BUTTON, [text, note](wxCommandEvent& e) {
    wxString smiles = text->GetValue();
    if (!smiles.Trim().Trim(false).empty()) { e.Skip(); return; }
    note->SetLabel(_("Type a SMILES string first, e.g. CCO for ethanol."));
    text->SetFocus();
  }, wxID_OK);
  text->SetFocus();
  if (dlg.ShowModal() != wxID_OK) return;
  addFromSmiles(string(text->GetValue().ToUTF8()), ext->GetValue());
}


string Builder::writeStructureXyz(const string& path, vector<int>& selected,
                                  int traceStep)
{
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  if (!frag || frag->numAtoms() == 0) return "No structure is open.";
  std::ofstream out(path);
  if (!out) return "Cannot write " + path;
  out << frag->numAtoms() << "\n";
  char buf[240];
  //  Extended xyz: the cell goes on the comment line, which ecce-xrd powder reads.
  LatticeDef *lat = frag->getLattice();
  if (lat) {
    vector<MPoint> *v = lat->toVectors();
    snprintf(buf, sizeof buf,
             "Lattice=\"%.8f %.8f %.8f %.8f %.8f %.8f %.8f %.8f %.8f\"",
             (*v)[0].x(), (*v)[0].y(), (*v)[0].z(), (*v)[1].x(), (*v)[1].y(),
             (*v)[1].z(), (*v)[2].x(), (*v)[2].y(), (*v)[2].z());
    delete v;
    out << buf << "\n";
  } else {
    out << "Builder structure\n";
  }
  PropTSVecTable *trace = traceStep >= 0 ?
      dynamic_cast<PropTSVecTable*>(p_calculation ? p_calculation->getProperty("GEOMTRACE") : 0) : 0;
  const bool useTrace = trace && trace->rows() == (int)frag->numAtoms() &&
      trace->columns() >= 3 && trace->tables() > 0;
  const int table = useTrace ? std::min(traceStep, trace->tables() - 1) : 0;
  for (int i = 0; i < (int)frag->numAtoms(); i++) {
    const double *c = frag->atomRef(i)->coordinates();
    const double xyz[3] = {useTrace ? trace->value(table, i, 0) : c[0],
                           useTrace ? trace->value(table, i, 1) : c[1],
                           useTrace ? trace->value(table, i, 2) : c[2]};
    snprintf(buf, sizeof buf, "%s %.6f %.6f %.6f\n",
             frag->atomRef(i)->atomicSymbol().c_str(), xyz[0], xyz[1], xyz[2]);
    out << buf;
  }
  selected.clear();
  for (int a : frag->m_atomHighLight) selected.push_back(a + 1);
  std::sort(selected.begin(), selected.end());
  return "";
}


void Builder::OnDiffraction(wxCommandEvent& event)
{
  static int serial = 0;
  const string xyz = (ecce::fs::temp_directory_path() /
      ("ecce-builder-" + std::to_string(wxGetProcessId()) + "-" +
       std::to_string(serial++) + ".xyz")).string();
  vector<int> selected;
  const string err = writeStructureXyz(xyz, selected);
  if (!err.empty()) { showMessage(err, true); return; }
  DiffractionDialog *dlg = new DiffractionDialog(this, xyz, selected);
  if (p_calculation) dlg->rememberViewFor(p_calculation->getURL().toString());
  dlg->setPlaneHandler([this](int h, int k, int l) { showLatticePlane(h, k, l); });
  dlg->Show();
}


bool Builder::calcIsPeriodic()
{
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  return p_calculation && frag && frag->numAtoms() > 0 && frag->getLattice();
}


bool Builder::calcHasStructure()
{
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  return p_calculation && frag && frag->numAtoms() > 0;
}


bool Builder::panelRedundant(const string& name)
{
  //  The MOs panel lists every surface when there is one.
  if (name == "Surfaces")
    return p_calculation && PropertyPanel::panelExists(
        p_calculation->getURL().toString(), "MOs", this);
  if (name != "Geometry Step Plots" || !p_calculation) return false;
  const vector<string> props = p_calculation->propertyNames();
  const auto has = [&props](const char *key) {
    return std::find(props.begin(), props.end(), key) != props.end(); };
  if (!has("GEOMTRACE")) return false;
  //  Geometry Trace has no cell or stress series; only Step Plots shows them.
  return !(has("STRESSVEC") && CellStepSeries::stresses(p_calculation).size() > 1) &&
         !(has("LATTICEVEC") && CellStepSeries::varies(p_calculation));
}


DiffractionDialog *Builder::openResultsDiffraction(const string& given)
{
  static int serial = 0;
  const string xyz = !given.empty() ? given : (ecce::fs::temp_directory_path() /
      ("ecce-results-" + std::to_string(wxGetProcessId()) + "-" +
       std::to_string(serial++) + ".xyz")).string();
  vector<int> none;
  PropTSVecTable *trace =
      dynamic_cast<PropTSVecTable*>(p_calculation && !dynamic_cast<AbstractPropCalculation*>(p_calculation) ?
          p_calculation->getProperty("GEOMTRACE") : 0);
  const string err = writeStructureXyz(xyz, none,
      ScanPoint::finalFrame(dynamic_cast<PropertyTask*>(p_calculation), trace));
  if (!err.empty()) { showMessage(err, true); return 0; }
  DiffractionDialog *dlg = new DiffractionDialog(this, xyz, none);
  if (p_calculation) dlg->rememberViewFor(p_calculation->getURL().toString());
  return dlg;
}


void Builder::OnDiffractionEntry(wxCommandEvent&)
{
  selectDetail("Diffraction");
}


void Builder::OnReplaceGroup(wxCommandEvent& event)
{
  SGFragment *frag = getSG()->getFragment();
  if (!frag || (frag->m_atomHighLight.size() != 1 &&
                frag->m_atomHighLight.size() != 2 &&
                frag->m_bondHighLight.size() != 1)) {
    showMessage("Select the bond that joins the group (or its two atoms), "
                "or the first atom of the group, first.", true);
    return;
  }
  wxDialog dlg(this, wxID_ANY, "Replace Group");
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  top->Add(new wxStaticText(&dlg, wxID_ANY,
      "SMILES of the new group, with [*] where it attaches, e.g. [*]C(=O)O"),
      0, wxALL, 6);
  wxTextCtrl *text = new wxTextCtrl(&dlg, wxID_ANY, "", wxDefaultPosition,
                                    wxSize(460, -1));
  top->Add(text, 0, wxLEFT | wxRIGHT | wxEXPAND, 6);
  top->Add(new wxStaticText(&dlg, wxID_ANY,
      "or the structure now selected in the Structure Library:"), 0, wxALL, 6);
  wxButton *libBtn = new wxButton(&dlg, wxID_ANY, "From the Structure Library...");
  libBtn->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_YES); });
  top->Add(libBtn, 0, wxLEFT | wxRIGHT, 6);
  top->Add(new wxStaticText(&dlg, wxID_ANY,
      "or a part of another calculation's last geometry:"), 0, wxALL, 6);
  wxButton *calcBtn = new wxButton(&dlg, wxID_ANY, "From Another Calculation...");
  calcBtn->Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_MORE); });
  top->Add(calcBtn, 0, wxLEFT | wxRIGHT, 6);
  top->Add(dlg.CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, 6);
  dlg.SetSizerAndFit(top);
  const int rc = dlg.ShowModal();
  string err;
  if (rc == wxID_YES) {
    // The library is a docked pane and cannot be used while this dialog is
    // open, so its present selection is taken.
    string frText;
    vector<int> choices;
    vector<string> names;
    err = libraryFragmentText(-1, frText, choices, names);
    int pick = -1;
    if (err.empty() && choices.size() > 1) {
      wxArrayString items;
      for (size_t i = 0; i < names.size(); i++)
        items.Add(wxString::Format("%s (atom %d)", names[i], choices[i] + 1));
      wxSingleChoiceDialog hd(this, "The hydrogen that is replaced by the bond:",
                              "Replace Group", items);
      if (hd.ShowModal() != wxID_OK) return;
      pick = choices[hd.GetSelection()];
    }
    if (err.empty()) err = replaceGroupFromLibrary(pick);
  } else if (rc == wxID_OK) {
    err = replaceGroupFromSmiles(string(text->GetValue().ToUTF8()));
  } else if (rc == wxID_MORE) {
    // A structure file has no project to start from.
    const bool stored = p_calculation && !dynamic_cast<AbstractPropCalculation*>(p_calculation);
    FragmentFromCalc::Dialog fd(this, stored ? p_calculation->getURL().toString() : "");
    if (fd.ShowModal() != wxID_OK) return;
    err = replaceGroupWith("", fd.fragment());
    if (err.empty() && !fd.notes().empty()) showMessage(fd.notes());
  } else {
    return;
  }
  if (!err.empty()) showMessage(err, true);
}


string Builder::addFromSmiles(const string& smiles, bool extended)
{
  // The error of an earlier attempt would read as this one's.
  if (p_errorShown && GetStatusBar()) {
    GetStatusBar()->SetStatusText("", 1);
    GetStatusBar()->SetToolTip("");
  }
  p_errorShown = false;
  //  A reason execute() has shown stays: the general text would hide it.
  auto refuse = [this](const string& why) {
    if (!p_errorShown) showMessage(why, true);
    return why;
  };
  if (!getSG() || !getSG()->getFragment()) return refuse("No structure is open.");
  // The menu item is off for a read-only calculation; setDirty() would
  // keep such an edit unmarked and unsaved (#1137).
  if (isReadOnly()) return refuse("The calculation is read-only.");
  SmilesCmd *cmd = new SmilesCmd("Add from SMILES", getSG());
  cmd->getParameter("mode")->setString("add");
  cmd->getParameter("smiles")->setString(smiles);
  cmd->getParameter("extended")->setBoolean(extended);
  const bool wasEmpty = getSG()->getFragment()->numAtoms() == 0;
  if (!execute(cmd)) return refuse("Nothing was added.");
  if (wasEmpty) startView();
  return "";
}


string Builder::replaceGroupFromSmiles(const string& smiles)
{
  return replaceGroupWith(smiles, "");
}


// The selected terminal group becomes `smiles`, or else `fragment` (the text
// FragGraft::molToText writes), in one command and so one undo step.
string Builder::replaceGroupWith(const string& smiles, const string& fragment)
{
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  if (!frag) return "No structure is open.";
  if (isReadOnly()) return "The calculation is read-only.";
  int first = -1, attach = -1;
  if (frag->m_bondHighLight.size() == 1) {
    vector<TBond*> *all = frag->bonds();
    int b = frag->m_bondHighLight[0];
    if (b >= 0 && b < (int)all->size()) {
      first = (*all)[b]->atom1()->index();
      attach = (*all)[b]->atom2()->index();
    }
    delete all;
  } else if (frag->m_atomHighLight.size() == 1) {
    first = frag->m_atomHighLight[0];
  } else if (frag->m_atomHighLight.size() == 2) {
    // Two selected atoms count as the bond between them, as the bond case;
    // the command then picks the terminal side itself.
    const int a = frag->m_atomHighLight[0], b = frag->m_atomHighLight[1];
    vector<TBond*> *all = frag->bonds();
    for (TBond *bd : *all) {
      int i = bd->atom1()->index(), j = bd->atom2()->index();
      if ((i == a && j == b) || (i == b && j == a)) { first = a; attach = b; break; }
    }
    delete all;
  }
  if (first < 0)
    return "Select the bond that joins the group, or the first atom of the group.";
  SmilesCmd *cmd = new SmilesCmd("Replace Group", getSG());
  cmd->getParameter("mode")->setString("replace");
  cmd->getParameter("smiles")->setString(smiles);
  cmd->getParameter("fragment")->setString(fragment);
  cmd->getParameter("first")->setInteger(first);
  cmd->getParameter("attach")->setInteger(attach);
  return execute(cmd) ? "" : "Nothing was replaced.";
}


// The structure selected in the Structure Library, as the plain text the
// replace command takes, with `hydrogen` (a library atom index, -1 for the
// default) as the join.  The hydrogens that can be the join go to `choices`
// (library indices) and their names to `names`.
string Builder::libraryFragmentText(int hydrogen, string& text,
                                    vector<int>& choices, vector<string>& names)
{
  Fragment *lf = p_structLib ? p_structLib->getSelectedFragment() : 0;
  if (!lf) return "Select a structure in the Structure Library first "
                  "(Mode > Add Structure shows it).";
  FragGraft::Mol m;
  vector<int> fromLib;
  vector<int> toMol(lf->numAtoms(), -1);
  for (size_t i = 0; i < lf->numAtoms(); i++) {
    const TAtm *a = lf->atomRef(i);
    if (a->isNub()) continue;
    const double *c = a->coordinates();
    toMol[i] = (int)m.el.size();
    fromLib.push_back((int)i);
    m.el.push_back(a->atomicSymbol());
    m.charge.push_back((int)floor(a->partialCharge() + 0.5));
    m.xyz.push_back({c[0], c[1], c[2]});
  }
  vector<TBond*> *all = lf->bonds();
  for (TBond *b : *all) {
    int i = toMol[b->atom1()->index()], j = toMol[b->atom2()->index()];
    if (i >= 0 && j >= 0) m.bonds.push_back({i, j, b->order()});
  }
  delete all;
  for (int h : FragGraft::joinHydrogens(m)) {
    choices.push_back(fromLib[h]);
    names.push_back(lf->atomRef(fromLib[h])->atomName());
  }
  if (choices.empty()) return "This structure has no hydrogen to join by.";
  if (hydrogen < 0) m.dummy = FragGraft::defaultJoinHydrogen(m);
  else if (hydrogen < (int)toMol.size() && toMol[hydrogen] >= 0 &&
           std::find(choices.begin(), choices.end(), hydrogen) != choices.end())
    m.dummy = toMol[hydrogen];
  else return "That atom is not a hydrogen of the library structure.";
  text = FragGraft::molToText(m);
  return "";
}


string Builder::replaceGroupFromLibrary(int hydrogen)
{
  string text;
  vector<int> choices;
  vector<string> names;
  string err = libraryFragmentText(hydrogen, text, choices, names);
  if (!err.empty()) return err;
  return replaceGroupWith("", text);
}


string Builder::replaceGroupFromCalc(const string& url, const string& atom, string& notes)
{
  FragmentFromCalc::Source src;
  string text;
  string err = FragmentFromCalc::read(EcceURL(url), src);
  if (err.empty()) err = FragmentFromCalc::cut(src, atom, text, notes);
  return err.empty() ? replaceGroupWith("", text) : err;
}


string Builder::addDummyAtom(int placement, double distance)
{
  string codeName;
  if (!dummyAtomsSupported(codeName))
    return codeName + " does not support dummy atoms; none can be added to "
                      "this calculation.";
  SGFragment *frag = getSG()->getFragment();
  if (!frag) return "No structure is open.";
  vector<vector<double> > xyz;
  for (size_t i = 0; i < frag->m_atomHighLight.size(); i++) {
    const TAtm *a = frag->atomRef(frag->m_atomHighLight[i]);
    if (a->isNub()) continue;
    const double *c = a->coordinates();
    xyz.push_back(vector<double>(c, c + 3));
  }
  double pos[3];
  string err = dummyAtomPosition(xyz, (DummyPlacement)placement, distance, pos);
  if (!err.empty()) return err;

  // Same command as a click in Atom mode; "Lone" keeps it unbonded.
  frag->m_atomHighLight.clear();
  AtomEditCmd *cmd = new AtomEditCmd("add", getSG());
  cmd->getParameter("x")->setDouble(pos[0]);
  cmd->getParameter("y")->setDouble(pos[1]);
  cmd->getParameter("z")->setDouble(pos[2]);
  cmd->getParameter("elem")->setString("X");
  cmd->getParameter("geom")->setString("Lone");
  cmd->getParameter("bondOrder")->setDouble(1.0);
  cmd->getParameter("resIndex")->setInteger(-1);
  if (!execute(cmd, true)) return "The dummy atom could not be added.";
  frag->m_atomHighLight.assign(1, (int)frag->numAtoms() - 1);
  EventDispatcher::getDispatcher().publish(Event("SelectionChanged"));
  return "";
}


/// A dummy atom X is written into the input only by codes whose writer and
/// output parser handle it (the SupportsDummyAtoms element of the code).
/// A calculation opened at start-up has no GL context yet: set the mode and
/// the toolbar after the window is up, and leave drawing to the view itself.
void Builder::startInMode(int modeId)
{
  p_pendingMode = modeId;
  CallAfter([this, modeId]() {
    if (p_pendingMode != modeId) return;    // superseded by a later context
    p_pendingMode = 0;
    setMode(modeId);
  });
}


bool Builder::dummyAtomsSupported(string& codeName) const
{
  ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_calculation);
  const JCode *code = task ? task->application() : 0;
  codeName = code ? code->name() : string();
  return !code || code->supportsDummyAtoms();
}


bool Builder::constraintsReadOnly() const
{
  return !p_calculation || isReadOnly();
}


string Builder::constraintRunType() const
{
  ICalculation *calc = dynamic_cast<ICalculation*>(p_calculation);
  return calc ? calc->runtype().name() : string();
}


string Builder::constraintCodeName() const
{
  ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_calculation);
  const JCode *code = task ? task->application() : 0;
  return code ? code->name() : string();
}


bool Builder::constraintsSupportedByCode() const
{
  ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_calculation);
  const JCode *code = task ? task->application() : 0;
  bool supported = true;
  if (code) code->get_bool("SupportsConstraints", supported);
  return supported;
}


GeomConstraintUse Builder::constraintUse() const
{
  ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_calculation);
  const JCode *code = task ? task->application() : 0;
  return code ? code->constraintUse() : GeomConstraintUse();
}


/**
 * Stores the constraints with the calculation, with the structure they
 * describe; a run type that cannot use them leaves them out of the input.
 */
void Builder::saveConstraints()
{
  ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_calculation);
  GeomConstraintModel *model = constraintModel(false);
  if (!task || !model) return;
  const string url = p_calculation->getURL().toString();
  constraintsFollowStructure();
  if (model->size() > 0 || p_constraintsDirty[url]) {
    task->setGeomConstraintModel(model);
    p_constraintsDirty[url] = false;
  }
}


void Builder::doSaveThumb()
{
  ChemistryTask *task = NULL;
  if ((task = dynamic_cast<ChemistryTask*>(p_calculation))) {
    // temporarily turn off labels, but don't let CommandManager know
    AtomLabelsCmd cmd("AtomLabel", getSG());
    cmd.getParameter("type")->setInteger(AtomLabelsCmd::NONE);
    cmd.execute();
    // create thumbnail (without labels)
    // The offscreen render does not see the canvas's background.
    const SbColor bg = p_viewer->getBackgroundColor();
    //  The corner texts ("5 atoms") are part of the viewer's scene graph.
    const bool hadText = p_viewer->textLabelsShown();
    p_viewer->showTextLabels(false);
    //  A thumbnail identifies the structure; polyhedra would hide it.
    getSG()->setPolyhedraEnabled(false);
    //  64 px at 100 %.  On a scaled display twice the button's physical
    //  size: the button shrinks it with a smoothing filter, which gives
    //  clean edges on the atoms and sticks of the small picture.
    const double sc = std::max(ewxBitmap::dpiScale(), GetContentScaleFactor());
    const int tpx = sc > 1.05 ? 2 * (int)(64 * sc + 0.5) : 64;
    //  A flat or linear molecule seen from its edge or end hides atoms.
    SoCamera *cam = p_viewer->getCamera();
    SoCamera *kept = cam ? (SoCamera*)cam->copy() : 0;
    if (kept) kept->ref();
    if (!p_homeStored) faceFlatStructure(*p_viewer, *getSG()->getFragment());
    if (!VizRender::thumbnail(p_viewer->getTopNode(), task, bg[0], bg[1], bg[2],
                              tpx, tpx))
      showMessage(VizRender::msg(), true);
    if (kept) {
      cam->copyFieldValues(kept);
      kept->unref();
    }
    p_viewer->showTextLabels(hadText);
    getSG()->setPolyhedraEnabled(true);
    // turn labels back on
    cmd.undo();
  }
}


/**
 * Closes current IPropCalculation and opens either first availabe
 * IPropCalculation or creates new IPropCalculation.
 */
void Builder::doClose(const string& context, const bool& autoOpen)
{
  string contextToClose = context;
  if (context.empty()) {
    contextToClose = p_calculation->getURL();
  }

  map<string, IPropCalculation*>::iterator iter =
                                           p_calculations.find(contextToClose);
  // fail silent if we're trying to close a context we know nothing about
  if (iter == p_calculations.end()) return;

  // save off the IPropCalc to use it later on
  IPropCalculation *calcToClose = iter->second;

  // unset focus of all viz prop panels
  // this fixes seg fault if we're animating a trj or geom trace
  set<VizPropertyPanel*> panels = VizPropertyPanel::getPanels(contextToClose, "", this);
  set<VizPropertyPanel*>::iterator panel;
  for (panel = panels.begin(); panel != panels.end(); ++panel) {
    (*panel)->setFocus(false);
  }

  // create an empty default context in case we're closing the last non-default
  if (p_calculations.size() == 1) {
    wxCommandEvent emptyEvent;
    OnNewClick(emptyEvent);
  } else if (autoOpen) {
    // find the first calculation that isn't the current one
    map<string,IPropCalculation*>::iterator it;
    for (it = p_calculations.begin(); it != p_calculations.end(); ++it) {
      if (it->first != contextToClose) break;
    }
    setContext(it->first);
  }

  // now remove the old context
  delete p_constraintModels[contextToClose];
  p_constraintModels.erase(contextToClose);
  p_constraintsDirty.erase(contextToClose);
  p_constraintHistory.erase(contextToClose);
  p_calculations.erase(contextToClose);
  delete p_commandManagers[contextToClose];
  p_commandManagers.erase(contextToClose);
  p_sgMgr->removeSceneGraph(contextToClose);
  p_contextHistory->RemoveContext(contextToClose);
  p_contextPanel->RemoveContext(contextToClose);
  updateContextPane();
  removePropertyPanels(contextToClose);

  // delete the entire calculation if it was a transient import
  if (isImport(calcToClose)) {
    EDSI *edsi = EDSIFactory::getEDSI(contextToClose);
    edsi->removeResource();
  }
}


bool Builder::isReadOnly() const
{
   return isReadOnly((IPropCalculation*)0);
}

/**
 * Determines the readonly status of the given calc, or the current calc if 
 * no calc is given.
 */
bool Builder::isReadOnly(IPropCalculation *calc) const
{
  if (!calc) {
    calc = p_calculation;
  }

  return calc->isReadOnly();
}


/**
 * Determines the dirty status of the given calc, or the current calc if
 * no calc is given.
 */
bool Builder::isDirty(IPropCalculation *calc)
{
  if (!calc) {
    calc = p_calculation;
  }
  return p_dirty[calc->getURL().toString()];
}


void Builder::setDirty(const bool& val, IPropCalculation *calc)
{
  if (!calc) {
    calc = p_calculation;
  }
  if (isReadOnly(calc)) {
    p_dirty[calc->getURL().toString()] = false;
  } else {
    p_dirty[calc->getURL().toString()] = val;
  }
}


/**
 * Determines the import status (whether it was imported "transiently" in the
 * builder) of the given calc, or the current calc if no calc is given.
 */
bool Builder::isImport(IPropCalculation *calc)
{
  if (!calc) {
    calc = p_calculation;
  }
  return p_import[calc->getURL().toString()];
}


void Builder::setImport(const bool& val, IPropCalculation *calc)
{
  if (!calc) {
    calc = p_calculation;
  }
  p_import[calc->getURL().toString()] = val;
}


/**
 * Method invoked by feedback save button.
 * This simply calls doSave.
 */
void Builder::processSave()
{
   doSave();
}


/**
 * The ray-traced image's options; the last choices are offered again in
 * this session.  False when cancelled.
 */
static bool askRayTraceOptions(wxWindow *parent, const wxSize& view, const SbColor& bg,
                               raytrace::Options& opt)
{
  static raytrace::Options last;
  static bool lastWhite = true, first = true;   // white unless the user picks the view's
  if (first) {
    RayTraceScene::defaultSize(view.GetWidth(), view.GetHeight(), 2, last.width, last.height);
    first = false;
  }
  RayTraceOptionsDialog dlg(parent, last, lastWhite);
  if (dlg.ShowModal() != wxID_OK) return false;
  last = dlg.options();
  lastWhite = dlg.white();
  opt = last;
  opt.background = lastWhite ? raytrace::Vec3(1, 1, 1) : raytrace::Vec3(bg[0], bg[1], bg[2]);
  return true;
}


/**
 * Method invoked by FragmentExportDialog.
 */
bool Builder::writeFragmentToImageFile(SFile *file, wxString type, wxString ext)
{
  bool ret = true;

  if (type.StartsWith("Ray-traced")) {
    raytrace::Options opt;
    if (!askRayTraceOptions(this, p_viewer->GetSize(), p_viewer->getBackgroundColor(), opt))
      return false;
    string msg;
    bool cancelled = false;
    ret = rayTraceImage(file->path(), opt, msg, false, &cancelled);
    if (!ret && !cancelled) showMessage("Ray-traced image: " + msg, true);
    return ret;
  }

  if (type.StartsWith("POV-Ray")) {
    WxPovrayOptionsDialog po(this);
    if (po.ShowModal() == wxID_OK) {
      Command * cmd = new PovrayCmd("Render POV-Ray", p_viewer);
      cmd->getParameter("filename")->setString(file->path());
      cmd->getParameter("finishStyle")->setString(po.getFinishStyle());
      cmd->getParameter("bondStyle")->setString(po.getBondStyle());
      cmd->getParameter("isosurfaceStyle")->setString(po.getIsoStyle());
      execute(cmd);

      if (po.isDisplayChecked()) {
        SFile *tmpoutfile = TempStorage::getTempFile();
        const vector<string> argv = {
            "povray", "+W" + std::to_string(po.getWidth()),
            "+H" + std::to_string(po.getHeight()), "+A",
            "+O" + tmpoutfile->path(), file->path()};
        try {
            const int status = Spawn::run(argv).status;
            if (status != 0)
              throw SystemCommandException(status,
                  ("Error executing: povray " + file->path()).c_str(), WHERE);
            BrowserHelp().showPage("file:"+tmpoutfile->path()+".png");
        } catch (SystemCommandException& ce) {
            string msg = ce.what();
            msg += "\n\nYou must have POV-Ray installed and in your path.";
            msg += "\n\nSee http://www.povray.org";
            showMessage(msg, true);
            ret = false;
        }
        delete tmpoutfile;
      }
    }
  } else { // not POV-Ray
    wxSize size = p_viewer->GetSize();
    SbColor color = p_viewer->getBackgroundColor();
    Command * cmd = new RenderFileCmd("Render File", p_viewer);
    cmd->getParameter("width")->setInteger(size.GetWidth());
    cmd->getParameter("height")->setInteger(size.GetHeight());
    cmd->getParameter("red")->setDouble(color[0]);
    cmd->getParameter("green")->setDouble(color[1]);
    cmd->getParameter("blue")->setDouble(color[2]);

    if (type.StartsWith("Postscript")) {
      cmd->getParameter("type")->setString(type.ToStdString());
      cmd->getParameter("filename")->setString(file->path());
      execute(cmd);
    } else { // ok, so create RGB and convert to format we want
      SFile *tmp = TempStorage::getTempFile();
      tmp->move(tmp->pathroot() + "/" + tmp->filename() + ".rgb");
      cmd->getParameter("type")->setString("RGB");
      cmd->getParameter("filename")->setString(tmp->path());
      execute(cmd);

      // check whether site has disabled creation of image files
      if (!getenv("ECCE_NO_VIZIMAGES")) {
        ImageConverter imconv;
        try {
          // Note that the file extension is crucial to success
          imconv.convert(tmp->path(), file->path(), 
                         size.GetWidth(), size.GetHeight(),
                         8 /*image depth*/, true /*remove inFile*/);
        } catch (EcceException& ex) {
          ret = false;
        }
      }
      if (tmp->exists()) tmp->remove();
      delete tmp;
    }
  }

  return ret;
}


/**
 * VizRender::image, with the drawn orbital or density recomputed on a finer
 * grid first when the image is larger than the view.
 */
bool Builder::imageOnFineSurface(const string& path, int w, int h, bool white, int factor,
                                 SGViewer *viewer)
{
  //  The scene script turns the camera of the viewer it draws in (a capture
  //  viewer unless ECCE_VIEWER_SCENE_HOLD is set), so render that one (#1090).
  if (!viewer) viewer = p_viewer;
  auto render = [&]() {
    //  What the image is drawn from, for tests (strip indices, not triangles).
    SoSearchAction sa;
    sa.setType(ChemIso::getClassTypeId());
    sa.setInterest(SoSearchAction::ALL);
    sa.setSearchingAll(true);
    if (getSG()) sa.apply(getSG());
    long idx = 0;
    for (int i = 0; i < sa.getPaths().getLength(); i++) {
      ChemIso *iso = (ChemIso *)sa.getPaths()[i]->getTail();
      idx += ((SoIndexedTriangleStripSet *)(*iso->getChildren())[0])->coordIndex.getNum();
    }
    fprintf(stderr, "BUILDER: saveimage x%d surface indices %ld\n", factor, idx);
    return VizRender::image(viewer, path, w, h, white, factor);
  };
  if (factor > 1 && p_calculation != 0) {
    set<PropertyPanel*> panels =
        PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
    for (set<PropertyPanel*>::iterator it = panels.begin(); it != panels.end(); ++it)
      if (MoPanel *mo = dynamic_cast<MoPanel*>(*it))
        return mo->renderOnFineGrid(factor, render);
  }
  return render();
}


string Builder::exportStructure(const string& path)
{
  SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
  if (frag == 0 || frag->numAtoms() == 0) return "no structure";
  string ext = path.size() > 4 ? path.substr(path.size() - 4) : "";
  for (char& c : ext) c = tolower((unsigned char)c);
  if (ext == ".xyz") {
    vector<int> none;
    return writeStructureXyz(path, none);
  }
  if (ext != ".gro" && ext != ".pdb") return "unknown format (use .gro, .pdb or .xyz)";
  ofstream out(path.c_str());
  if (!out) return "cannot write " + path;
  bool ok = ext == ".gro" ? frag->dumpGRO(out) : frag->dumpPDB(out, false);
  out.close();
  return ok && out.good() ? "" : "could not write " + path;
}


/**
 * File > Export Structure...: the structure for another program, with its
 * residues and cell (.gro, .pdb), e.g. a Layer Builder stack for GROMACS.
 */
void Builder::OnExportStructureClick(wxCommandEvent&)
{
  ExportFileDialog fd(this, _("Export Structure"), p_calculation ? p_calculation->getURL().getFilePathTail() : string(), "structure",
                      "GROMACS (*.gro)|*.gro|PDB (*.pdb)|*.pdb|XYZ (*.xyz)|*.xyz");
  if (fd.ShowModal() != wxID_OK) return;
  wxFileName fn(fd.GetPath());
  if (fn.GetExt().empty())
    fn.SetExt(fd.GetFilterIndex() == 1 ? "pdb" : fd.GetFilterIndex() == 2 ? "xyz" : "gro");
  const string err = exportStructure(string(fn.GetFullPath().ToUTF8()));
  if (!err.empty()) showMessage("Export Structure: " + err, true);
}


/**
 * File > Save Image...: a PNG of the 3-D view at 1x, 2x or 4x its size,
 * with blended transparency and smooth edges (VizRender::image).
 */
void Builder::OnSaveImageClick(wxCommandEvent& event)
{
  int factor = 2;
  bool white = false;
  string path;
  if (const char *scripted = getenv("ECCE_SAVE_IMAGE_ANSWERS")) {
    //  Test hook: "<factor> <white|keep> <path>" in place of the three dialogs.
    std::istringstream in(scripted);
    string bgWord;
    in >> factor >> bgWord >> path;
    white = bgWord == "white";
  } else {
    wxArrayString choices;
    choices.Add("1x (the size of the view)");
    choices.Add("2x");
    choices.Add("4x");
    wxSingleChoiceDialog res(this, _("Resolution, as a multiple of the size of the 3-D view:"),
                             _("Save Image"), choices);
    res.SetSelection(1);
    if (res.ShowModal() != wxID_OK) return;
    factor = res.GetSelection() == 0 ? 1 : (res.GetSelection() == 1 ? 2 : 4);
    white = wxMessageBox(_("Use a white background?"), _("Save Image"),
                         wxYES_NO | wxICON_QUESTION, this) == wxYES;
    ExportFileDialog fd(this, _("Save Image"), p_calculation ? p_calculation->getURL().getFilePathTail() : string(), "image",
                        "PNG files (*.png)|*.png");
    if (fd.ShowModal() != wxID_OK) return;
    path = fd.GetPath().ToStdString();
  }
  wxSize size = p_viewer->GetSize();
  if (!imageOnFineSurface(path, size.GetWidth(), size.GetHeight(), white, factor))
    showMessage(VizRender::msg(), true);
}


bool Builder::rayTraceImage(const string& path, const raytrace::Options& opt, string& msg,
                            bool cancelOnceStarted, bool *cancelled)
{
  raytrace::Stats stats;
  RayTraceScene::Run run;
  run.parent = this;
  run.cancelOnceStarted = cancelOnceStarted;
  auto render = [&]() { return RayTraceScene::image(p_viewer, path, opt, msg, &stats, &run); };
  const wxSize view = p_viewer->GetSize();
  const double over = std::max((double)opt.width / std::max(1, view.GetWidth()),
                               (double)opt.height / std::max(1, view.GetHeight()));
  const int factor = std::min(4, std::max(1, (int)std::floor(over + 0.25)));
  bool ok = false, done = false;
  if (factor > 1 && p_calculation != 0) {
    set<PropertyPanel*> panels =
        PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
    for (set<PropertyPanel*>::iterator it = panels.begin(); it != panels.end() && !done; ++it)
      if (MoPanel *mo = dynamic_cast<MoPanel*>(*it)) {
        ok = mo->renderOnFineGrid(factor, render);
        done = true;
      }
  }
  if (!done) ok = render();
  if (cancelled) *cancelled = run.cancelled;
  if (run.cancelled) {
    fprintf(stderr, "BUILDER: raytrace cancelled\n");
    return false;
  }
  fprintf(stderr, "BUILDER: raytrace %dx%d %s %s: %zu primitives, %d samples a pixel, "
          "%d threads, %.2f s%s%s\n", opt.width, opt.height, raytrace::lookName(opt.look),
          raytrace::qualityName(opt.quality),
          stats.primitives, stats.samplesPerPixel, stats.threads, stats.seconds,
          msg.empty() ? "" : "; ", msg.c_str());
  return ok;
}


/**
 * File > Ray-traced Image (PNG)...: the 3-D view drawn by ECCE's own ray
 * tracer, with shadows and ambient occlusion; nothing to install.
 */
void Builder::OnRayTraceImageClick(wxCommandEvent&)
{
  raytrace::Options opt;
  if (!askRayTraceOptions(this, p_viewer->GetSize(), p_viewer->getBackgroundColor(), opt))
    return;
  ExportFileDialog fd(this, _("Ray-traced Image"),
                      p_calculation ? p_calculation->getURL().getFilePathTail() : string(),
                      "image", "PNG files (*.png)|*.png");
  if (fd.ShowModal() != wxID_OK) return;
  wxFileName fn(fd.GetPath());
  if (fn.GetExt().empty()) fn.SetExt("png");
  string msg;
  bool cancelled = false;
  if (!rayTraceImage(string(fn.GetFullPath().ToUTF8()), opt, msg, false, &cancelled)) {
    if (!cancelled) showMessage("Ray-traced image: " + msg, true);
  } else if (!msg.empty())
    showMessage("Ray-traced image: " + msg, false);
}


/**
 * Method invoked by FragmentImportDialog.
 */
bool Builder::readFragmentFromFile(SFile *file, wxString type, wxString ext)
{
  bool ret = true;

  string units = "angstroms";

  const int atomsBefore = getSG()->getFragment() ? getSG()->getFragment()->numAtoms() : 0;
  AddFragmentCmd *cmd = new AddFragmentCmd("Add Fragment", getSG());
  cmd->getParameter("streamType")->setString(ext.ToStdString());
  cmd->getParameter("fileName")->setString(file->path());
  if (ext.IsSameAs("MVM",false)) {
      cmd->getParameter("genBondOrders")->setBoolean(false);
  } else {
      cmd->getParameter("genBondOrders")->setBoolean(true);
  }

  if (ext.IsSameAs("XYZ",false)) {
    WxUnitsPrompt unitsPrompt(this);
    if (unitsPrompt.ShowModal() != wxID_OK) {
      ret = false;
    } else {
      units = unitsPrompt.getUnits();
    }
  }

  string altLoc = " ";  // default alt location
  int selModel = 1;     // default model
  string selChain = " ";

  if (ret) {
    //  A .cif holding a PDBx/mmCIF asks the same questions a PDB does; a
    //  small-molecule CIF asks for its disorder group instead (#1415, #595).
    if (ext.IsSameAs("PDB",false) || ext.IsSameAs("CIF",false)) {
      ret = getPDBOptions(file->path(), altLoc, selModel, selChain);
      cmd->getParameter("selectAltLoc")->setString(altLoc);
      cmd->getParameter("selectModel")->setInteger(selModel);
      cmd->getParameter("selectChainID")->setString(selChain);
    }

    if (ret) {
       cmd->getParameter("units")->setString(units);
       cmd->getParameter("x")->setDouble(0.0);
       cmd->getParameter("y")->setDouble(0.0);
       cmd->getParameter("z")->setDouble(0.0);

       //  The atoms, their styles and the selection share one drawing.
       SGViewer::DrawHold drawHold(*p_viewer);
       BeadFile::takeMessage();
       execute(cmd);
       const string beadNote = BeadFile::takeMessage();
       if (!beadNote.empty()) showMessage(beadNote);

       //  Only a Vina calculation: the added molecule is its ligand.
       if (atomsBefore > 0 && vinaJob()) vinaPlaceAddedLigand(atomsBefore);

       if (ext.IsSameAs("CIF",false)) {
         vector<string> notes = CifIO::takeWarnings();
         for (size_t i = 0; i < notes.size(); i++) showMessage(notes[i]);
       }

       if (ext.IsSameAs("PDB",false)) {
          (void)createSolventSoluteStyles(*(getSG()->getFragment()));
          // Added when we decided on concept of original fragment.
          if (ChemistryTask *task=dynamic_cast<ChemistryTask*>(p_calculation)) {
            ifstream is(file->path().c_str());
            if (is.good()) {
              Fragment *frag = getSG()->getFragment();
              string name;
              if (frag) name = frag->name();
              task->setOriginalFragment(&is,selModel,altLoc,selChain,name);
            }
            is.close();
          }
       }
    }
  }

  if (ret) focusView();
  return ret;
}


/**
 * @ret false means cancel
 */
bool Builder::getPDBOptions(const string& filename, string& altLoc, int& model, string& chain)
{
   ifstream is(filename.c_str());
   if (!is.good()) return true;
   //  A PDBx/mmCIF is read as PDB records, so it has the same models and
   //  alternate locations to choose from (#1415).
   if (MmcifIO::isMmcif(is)) {
      ostringstream pdb;
      string why;
      if (!MmcifIO::toPdb(is, pdb, why)) return true;   // the reader reports it
      std::istringstream records(pdb.str());
      return WxPDBPrompt::askIfNeeded(this, records, model, altLoc, chain);
   }
   if (wxString(filename).Lower().EndsWith(".cif"))
      return WxCifPrompt::askIfNeeded(this, is, altLoc);
   return WxPDBPrompt::askIfNeeded(this, is, model, altLoc, chain);
}


/**
 * The AUI SavePerspective is insufficient for our needs.
 *
 * We don't want to save PropertyPanels as part of our layout.  I didn't want
 * to hack up AUI any further, so I've implemented these.  Nobody said we HAD
 * to use AUI's SavePerspective.
 *
 * @param layoutName_ what we'll call this layout in our preferences file
 */
void Builder::savePaneLayout(const wxString& layoutName_)
{
  // make a copy since it's a const param
  wxString layoutName(layoutName_);

  if (layoutName.IsEmpty()) {
    if (p_currentMode == ID_MODE_STRUCTLIB) {
      layoutName = NAME_LAYOUT_STRUCTLIB;
    } else if (isReadOnly()) {
      layoutName = NAME_LAYOUT_READONLY;
    } else {
      layoutName = NAME_LAYOUT_DEFAULT;
    }
  }

  ewxConfig *config = ewxConfig::getConfig("wxbuilder.ini");
  wxString layoutPrefix = wxString(this->layoutPrefix()) + layoutName + '/'; 
  wxString folded;
  // iterate over all panes and save their layout info
  wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
  for (size_t i = 0, count = panes.GetCount(); i < count; ++i) {
    wxAuiPaneInfo &pane = panes.Item(i);
    if (pane.name == NAME_COLUMN_TOGGLE) {
      continue;
    }
    wxAuiPaneInfo saved(pane);
    //  The Periodic Builder follows the calculation (a crystal code, an
    //  imported cell), not the last session: opened once for a crystal it
    //  would otherwise come back for every molecule.
    if (pane.name == NAME_TOOL_PBC) saved.Hide();
    wxString info = paneInfoForSave(saved);
    if (dynamic_cast<PropertyPanel*>(pane.window)) {
      // prop panel layouts are save elsewhere
      p_propertyPanelInfo[pane.window] = info;
    } else {
      config->Write(layoutPrefix + pane.name, info);
      if (p_folded.count(pane.window) &&
          p_structureNames.count(pane.name.ToStdString())) {
        folded += pane.name + "|";
      }
    }
  }
  config->Write(layoutPrefix + LAYOUT_FOLDED, folded);
}


void Builder::loadPaneLayout(const wxString& layoutName_, const bool& update)
{
  //  Detaching and re-docking every property panel is not the user
  //  picking one -- see OnChildFocus() (#111).
  PanelBuildGuard buildGuard(p_panelBuildDepth);

  // make a copy since it's a const param
  wxString layoutName(layoutName_);

  if (layoutName.IsEmpty()) {
    if (p_currentMode == ID_MODE_STRUCTLIB) {
      layoutName = NAME_LAYOUT_STRUCTLIB;
    } else if (isReadOnly()) {
      layoutName = NAME_LAYOUT_READONLY;
    } else {
      layoutName = NAME_LAYOUT_DEFAULT;
    }
  }

  ewxConfig *config = ewxConfig::getConfig("wxbuilder.ini");
  wxString layoutPrefix = wxString(this->layoutPrefix()) + layoutName; 

  if (!config->HasGroup(layoutPrefix)) {
    // the following also calls savePaneLayout()
    loadDefaultPaneLayout(layoutName, false);
  } else {
    wxString oldpath = config->GetPath();
    config->SetPath(layoutPrefix);
    if (config->GetNumberOfEntries() <= 1) {
      // the following also calls savePaneLayout()
      loadDefaultPaneLayout(layoutName, false);
    }
    config->SetPath(oldpath);
  }

  // Detach all PropertyPanels from aui management -- we'll restore them later
  set<PropertyPanel*> ppanels;
  set<PropertyPanel*>::iterator ppanelIt;
  ppanels = PropertyPanel::getPanels("", "", this);
  for (ppanelIt = ppanels.begin(); ppanelIt != ppanels.end(); ++ppanelIt) {
    wxAuiPaneInfo &pane = p_mgr.GetPane(*ppanelIt);
    if (pane.IsOk()) {
      p_folded.erase(pane.window);
      p_tabHidden.erase(pane.window);
      p_columnSeen.erase(pane.window);
      pane.window->Hide();
      p_mgr.DetachPane(*ppanelIt);
    }
  }

  layoutPrefix += "/";

  //  A layout saved before the folds were has no list: its tools stay open.
  const wxString folded =
      "|" + config->Read(layoutPrefix + LAYOUT_FOLDED, wxString());

  // iterate over all panes and restore their layout info, if any
  wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
  for (size_t i = 0, count = panes.GetCount(); i < count; ++i) {
    wxAuiPaneInfo &pane = panes.Item(i);
    wxString info;
    if (pane.name != NAME_COLUMN_TOGGLE &&
        config->Read(layoutPrefix + pane.name, &info)) {
      unfoldPane(pane);     // the saved info carries the unfolded sizes
      p_mgr.LoadPaneInfo(info, pane);
      //  AUI keeps a fixed pane at its best size only while it has no
      //  minimum size; with one, the row's spare width is shared out among
      //  the toolbars.  Position is a pixel offset in a toolbar row and AUI
      //  only pushes a pane right to stop overlaps, so a saved offset leaves
      //  a gap; the creation order packs them.
      if (pane.IsToolbar() && pane.window) {
        pane.BestSize(pane.window->GetBestSize());
        pane.MinSize(wxDefaultSize);
        for (size_t t = 0; t < p_toolbars.size(); t++)
          if (p_toolbars[t] == pane.window) pane.Position(t);
        continue;
      }
      //  Saved before tool panes could fold: no fold button in the info.
      if (p_structureNames.count(pane.name.ToStdString()) ||
          pane.name == NAME_TOOL_LOG) {
        pane.PinButton(true);
      }
      //  Saved when Open structures was a fixed pane, without a sash.
      if (pane.name == NAME_TOOL_CONTEXT && !p_folded.count(pane.window)) {
        pane.Resizable(true);
        if (pane.dock_proportion <= 0) pane.dock_proportion = 1;
      }
      //  A layout saved under an older build carries whatever flat
      //  min_size.x was in force when it was saved (e.g. the old flat
      //  200) -- LoadPaneInfo() just restored it verbatim, overriding
      //  the content-derived floor addToolPanel() computed for this
      //  session. Reapply it here, same as the property-panel restore
      //  below.
      wxSize minSize = pane.min_size;
      minSize.x = contentMinWidth(pane.window);
      //  Likewise a fixed pane's saved height, which may predate a font
      //  change.
      if ((pane.IsFixed() || p_contentFloored.count(pane.window)) &&
          !pane.IsToolbar() && pane.name != NAME_TOOL_CONTEXT &&
          pane.name != NAME_COLUMN_TABS) {
        minSize.y = contentFixedHeight(pane.window);
      }
      //  Layouts saved before 9.2.2 hold the Log at 150 px minimum: about
      //  eight lines, and it could not be dragged smaller.
      if (pane.name == NAME_TOOL_LOG) {
        const int line = pane.window->GetCharHeight();
        minSize.y = 2 * line + 8;
        if (pane.best_size.y > 3 * line + 8)
          pane.BestSize(wxSize(pane.best_size.x, 3 * line + 8));
      }
      pane.MinSize(minSize);
    }
    if (p_structureNames.count(pane.name.ToStdString())) {
      foldPane(pane.window, folded.Contains("|" + pane.name + "|"));
    }
  }

  // Add property panels back in from our internal layout cache
  ppanels = PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
  for (ppanelIt = ppanels.begin(); ppanelIt != ppanels.end(); ++ppanelIt) {
    PropertyPanel *panel = *ppanelIt;
    wxAuiPaneInfo pane;
    addPropertyPanel(panel, panel->getName());
    wxString info = p_propertyPanelInfo[panel];
    if (!info.IsEmpty()) {
      p_mgr.LoadPaneInfo(info, pane);
      wxAuiPaneInfo &p = p_mgr.GetPane(pane.name);
      if (!p.IsOk()) {
        continue;
      }
      p.SafeSet(pane);
      p.PinButton(true);
      //  Same stale-saved-minimum problem as the tool-pane restore
      //  above: SafeSet() just copied the saved min_size.x verbatim.
      wxSize minSize = p.min_size;
      minSize.x = contentMinWidth(p.window);
      minSize.y = std::max(minSize.y, panel->minimumHeight());
      p.MinSize(minSize);
      //  addPropertyPanel() ticked this panel's Property-menu item from
      //  the pane's visibility as it added it, which was BEFORE the line
      //  above put the saved visibility back.  So a panel restored hidden
      //  kept a ticked menu item -- which is exactly what "the Properties
      //  menu items are all pre-selected" looks like from the menu (#111).
      int menuId = p_propertyMenu->FindItem(p.name);
      if (menuId != wxNOT_FOUND) {
        p_propertyMenu->Check(menuId, p.IsShown());
      }
    }
  }

  SGFragment *frag = getSG()->getFragment();

  if (frag->numResidues() &&
        GetMenuBar()->IsChecked(ViewerEvtHandler::ID_AUTO_RESIDUE) &&
        !isReadOnly() &&
        !p_mgr.GetPane("Residue Table").IsShown()) {
     p_mgr.GetPane("Residue Table").Show(true).Show(true);

     // If its a viz tool, call virtual refresh to force updating
     // Works around bug where we can't override show because it gets
     // called too much by AUI
     WxVizTool *panel = 
        dynamic_cast<WxVizTool*>(p_mgr.GetPane("Residue Table").window);
     if (panel) {
        panel->refresh();
     }

     updatePanes();
     SeedMenus::check(GetMenuBar(), "Tools", "Residue Table", true);
  } else if (frag->numResidues()==0 &&
               p_mgr.GetPane("Residue Table").IsShown()) {
     p_mgr.GetPane("Residue Table").Show(false).Show(false);

     updatePanes();
     SeedMenus::check(GetMenuBar(), "Tools", "Residue Table", false);
  }

  bool symmetryShown = false;
  //  SYMMETRY IS OPEN WHILE A MOLECULE IS BEING DRAWN -- in a saved
  //  layout too, not only the default one (see loadDefaultPaneLayout).
  //  A user who had arranged their own panes before the Symmetry pane
  //  joined the default never saw it open, which is exactly the user
  //  the reminder is for.  Only the editing layout: a finished
  //  calculation opens read-only and has nothing left to symmetrise.
  if (layoutName == NAME_LAYOUT_DEFAULT && !isReadOnly() &&
      p_mgr.GetPane(NAME_TOOL_SYMMETRY).IsOk() &&
      !p_mgr.GetPane(NAME_TOOL_SYMMETRY).IsShown()) {
     p_mgr.GetPane(NAME_TOOL_SYMMETRY).Show(true);
     SeedMenus::check(GetMenuBar(), "Tools", NAME_TOOL_SYMMETRY, true);
     symmetryShown = true;
  }

  //  Build is always open on an editable calculation, in a saved layout too:
  //  a new user starts from it.
  if (layoutName == NAME_LAYOUT_DEFAULT && !isReadOnly()) {
    wxAuiPaneInfo &build = p_mgr.GetPane(NAME_TOOL_BUILD);
    if (build.IsOk() && !build.IsShown()) {
      unfoldPane(build);
      p_tabHidden.erase(build.window);
      build.Show(true);
      SeedMenus::check(GetMenuBar(), "Tools", NAME_TOOL_BUILD, true);
      symmetryShown = true;   // so that updatePanes() runs below
    }
  }

  //  A crystal code's calculation opens with the Periodic Builder, which
  //  holds the cell, since a molecule view cannot define one.  It is only
  //  shown, not made: no cell is invented for a structure without one.
  bool periodicShown = false;
  if (layoutName == NAME_LAYOUT_DEFAULT && !isReadOnly() &&
      p_mgr.GetPane(NAME_TOOL_PBC).IsOk()) {
    ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_calculation);
    const JCode *code = task ? task->application() : 0;
    const bool periodic = code && code->isPeriodic();
    if (!periodic && p_pbcAutoShown) {
      p_mgr.GetPane(NAME_TOOL_PBC).Show(false);
      SeedMenus::check(GetMenuBar(), "Tools", NAME_TOOL_PBC, false);
      p_pbcAutoShown = false;
      periodicShown = true;
    } else if (periodic && !p_mgr.GetPane(NAME_TOOL_PBC).IsShown()) {
      p_pbcAutoShown = true;
      p_mgr.GetPane(NAME_TOOL_PBC).Show(true);
      WxVizTool *panel =
          dynamic_cast<WxVizTool*>(p_mgr.GetPane(NAME_TOOL_PBC).window);
      if (panel) panel->refresh();
      SeedMenus::check(GetMenuBar(), "Tools", NAME_TOOL_PBC, true);
      periodicShown = true;
    }
  }

  if (isColumnMode()) {
    applyGeometry();
    refreshColumn();
    collapseLog();
  }

  if (update || symmetryShown || periodicShown) {
    updatePanes();
    debugPrintPaneSizes(p_mgr);
  }

  //  A table that was hidden while the molecule changed (the Structure
  //  Library layout) comes back empty: refill the ones now on screen.
  const wxString tables[] = { NAME_TOOL_ATOM_TABLE, NAME_TOOL_RESIDUE_TABLE };
  for (const wxString& name : tables) {
    wxAuiPaneInfo &pane = p_mgr.GetPane(name);
    WxVizTool *tool = pane.IsOk() && pane.IsShown()
        ? dynamic_cast<WxVizTool*>(pane.window) : 0;
    if (tool) tool->refresh();
  }
}


void Builder::loadDefaultPaneLayout(const wxString& layoutName,
                                    const bool& update)
{
  set<string> names;
  string name;
  bool show;

  names.clear();
  if (layoutName == NAME_LAYOUT_READONLY) {
    // All tools are hidden except Atom Table, Selection and Log
    names.insert(NAME_TOOL_ATOM_TABLE);
    names.insert(NAME_TOOL_SELECTION);
    names.insert(NAME_TOOL_LOG);
  } else if (layoutName == NAME_LAYOUT_DEFAULT) {
    // All tools are hidden except Build, Coordinate, Symmetry and Log
    names.insert(NAME_TOOL_CONTEXT);
    names.insert(NAME_TOOL_BUILD);
    names.insert(NAME_TOOL_COORDINATES);

    //  SYMMETRY IS OPEN WHILE A MOLECULE IS BEING DRAWN.
    //
    //  A structure that has not been symmetrised is the single most
    //  expensive thing a user can carry forward. The calculation runs
    //  in whatever group the code detects from coordinates that are
    //  almost but not quite symmetric -- Cs for an ethene, C1 for a
    //  benzene -- and the cost only becomes visible afterwards, when
    //  the orbitals have no useful labels and no correlation diagram
    //  can be drawn from them.
    //
    //  The panel told nobody it existed: it was one entry in the
    //  Tools menu, and the advice to use it appeared in the MO
    //  diagram, which is opened AFTER the calculation has run. Advice
    //  that arrives too late to act on is not advice.
    //
    //  This is the default layout only, so anyone who has arranged
    //  their own panes keeps them -- it reaches the people who have
    //  not yet found it, which is the point.
    names.insert(NAME_TOOL_SYMMETRY);

    names.insert(NAME_TOOL_LOG);
    if (isColumnMode()) {
      //  One column is short: Open structures, Build, Selection, Atom
      //  Table and Symmetry fit a 720-pixel screen; Coordinates is one
      //  click away in the Tools menu.
      names.erase(NAME_TOOL_COORDINATES);
      names.insert(NAME_TOOL_SELECTION);
      names.insert(NAME_TOOL_ATOM_TABLE);
    }
  } else if (layoutName == NAME_LAYOUT_STRUCTLIB) {
    // All tools are hidden except Structure Library
    names.insert(NAME_TOOL_CONTEXT);
    names.insert(NAME_TOOL_STRUCTLIB);
  }
  for (int i=0; i<p_toolCount; ++i) {
    name = p_toolNames[i];
    show = names.find(name) != names.end();
    p_mgr.GetPane(name).Show(show).Show(show);
  }
 
  // special cases of positioning
  if (layoutName == NAME_LAYOUT_READONLY) {
    // put Atom tool on right, Log on bottom
    p_mgr.GetPane(NAME_TOOL_ATOM_TABLE).Right();
    p_mgr.GetPane(NAME_TOOL_LOG).Position(p_toolCount+1);
  } else if (layoutName == NAME_LAYOUT_DEFAULT) {
    p_mgr.GetPane(NAME_TOOL_SYMMETRY).Right();
  } else if (layoutName == NAME_LAYOUT_STRUCTLIB) {
    p_mgr.GetPane(NAME_TOOL_STRUCTLIB).Show(true).Show(true).Right();
  }

  //  The tables and Symmetry start as caption bars, which leaves the height
  //  to Build and Selection (#1358).  The Residue Table is folded while still
  //  hidden, so a protein brings up its bar.  In Classic the tables are on
  //  the left, where a bar alone would hold an empty column open.
  names.clear();
  if (layoutName == NAME_LAYOUT_DEFAULT) {
    names.insert(NAME_TOOL_SYMMETRY);
  }
  if (layoutName == NAME_LAYOUT_READONLY ||
      (layoutName == NAME_LAYOUT_DEFAULT && isColumnMode())) {
    names.insert(NAME_TOOL_ATOM_TABLE);
  }
  if (isColumnMode() && layoutName != NAME_LAYOUT_STRUCTLIB) {
    names.insert(NAME_TOOL_RESIDUE_TABLE);
    names.insert(NAME_TOOL_SYMMETRY);
  }
  for (const string& tool : p_structureNames) {
    wxAuiPaneInfo &pane = p_mgr.GetPane(tool);
    if (pane.IsOk()) foldPane(pane.window, names.count(tool) > 0);
  }

  names.clear();
  if (layoutName == NAME_LAYOUT_READONLY) {
    // All toolbars are shown except Manipulator and Style
    names.insert(NAME_TOOLBAR_MANIPULATOR);
    names.insert(NAME_TOOLBAR_STYLE);
  } else if (layoutName == NAME_LAYOUT_DEFAULT) {
    // All toolbars are shown except Style
    names.insert(NAME_TOOLBAR_STYLE);
  } else if (layoutName == NAME_LAYOUT_STRUCTLIB) {
    // noop
  }
  for (int i=0; i<p_toolbarCount; ++i) {
    name = p_toolbarMenu->GetLabel(ID_TOOLBARMENU_ITEM+i);
    show = names.find(name) == names.end();
    p_mgr.GetPane(name).Show(show).Show(show);
  }

  // save this default layout immediately
  savePaneLayout(layoutName);

  if (update) {
    updatePanes();
  }
}


/**
 * Calls all UI updating functions.
 */
void Builder::updateUI()
{
  updateSave();
  updateMenus();
  updateResource();
  updateReadOnly(false);
  updatePropertyMenus();
  updateUndoMenus();
  updateBondIcon();
  updateElementIcon();
  updateShapeIcon();
}


/**
 * Enable Save, SaveAs, etc based on various IPropCalculation/Job properties.
 */
void Builder::updateSave()
{
  // Save As is always enabled...
  //
  // If we only have a DefaultCalculation,
  //    -save is disabled
  //    -edit status is always EDIT, regardless of dirtiness
  // Else (we have any other IPropCalculation)
  //    -if READONLY
  //        -disable Save
  //        -set edit status READONLY
  //    -else
  //        -set edit status MODIFIED if dirty, EDIT otherwise
  //        -enable Save if dirty

  if (dynamic_cast<DefaultCalculation*>(p_calculation)) {
    // DefaultCalculation
    p_fileMenu->Enable(wxID_SAVE, false);
    p_fileToolbar->EnableTool(wxID_SAVE, false);
    setEditStatus("EDIT");
  } else {
    // not a DefaultCalculation
    if (isReadOnly()) {
      p_fileMenu->Enable(wxID_SAVE, false);
      p_fileToolbar->EnableTool(wxID_SAVE, false);
      setEditStatus("READONLY");
    } else {
      // not read only
      if (isDirty()) {
        // not read only and dirty
        p_fileMenu->Enable(wxID_SAVE, true);
        p_fileToolbar->EnableTool(wxID_SAVE, true);
        setEditStatus("MODIFIED");
      } else {
        // not read only and not dirty
        p_fileMenu->Enable(wxID_SAVE, false);
        p_fileToolbar->EnableTool(wxID_SAVE, false);
        setEditStatus("EDIT");
      }
    }
  }
}

/**
 * Update core menu items based on the fragment.
 * Currently defined as Residues or no residues.
 */
void Builder::updateMenus()
{
   Fragment *frag = getSG()->getFragment();
   bool enable = frag->numResidues() > 0;
   SeedMenus::enable(p_editMenu, ID_SELECT_BACKBONE, enable);
   SeedMenus::enable(p_editMenu, ID_SELECT_SIDECHAINS, enable);
   // Never greyed: opening it on a structure without residues gives that
   // structure default ones to name (OnToolMenuClick).
   SeedMenus::enable(GetMenuBar(), "Tools", "Residue Table", true);
   SeedMenus::enable(p_toolMenu, ID_VINA_BOX, vinaJob() != 0);
   p_toolMenu->Enable(ID_FIND_POCKETS, frag->numAtoms() > 0);
   if (p_surfMenuItem) p_surfMenuItem->Enable(frag->numAtoms() > 0);
}

/**
 * Special UI updates whether we have a part of the Resource hierarchy as our
 * IPropCalculation.
 */
void Builder::updateResource()
{
  TaskJob *taskJob = NULL;
  if ((taskJob = dynamic_cast<TaskJob*>(p_calculation))) {
    setRunState(taskJob->getState());
    if (taskJob->getState() >= ResourceDescriptor::STATE_SUBMITTED) {
      taskJob->setReviewed(true);
    }
  } else {
    setRunState(ResourceDescriptor::NUMBER_OF_STATES);
  }

  if (dynamic_cast<Resource*>(p_calculation)) {
    // When currently in the context of a calculation, users will be confused
    // by the distinction between Open and Load so make life easier in this
    // most common usage case
    p_fileMenu->Enable(wxID_OPEN, false);
    p_fileToolbar->EnableTool(wxID_OPEN, false);

    p_fileMenu->Enable(ID_SAVE_THUMB, true);
  } else {
    p_fileMenu->Enable(wxID_OPEN, true);
    p_fileToolbar->EnableTool(wxID_OPEN, true);

    p_fileMenu->Enable(ID_SAVE_THUMB, false);
  }
}


void Builder::updatePropertyMenus()
{
  PanelBuildGuard buildGuard(p_panelBuildDepth);  // see OnChildFocus (#111)
  set<PropertyPanel*> panels;
  set<PropertyPanel*>::iterator panelIt;
  set<string> names;
  set<string>::iterator name;
  bool needUpate = false;
  string urlstr = p_calculation->getURL().toString();

  // clear out current property menu items
  for (int i = p_propertyMenu->GetMenuItemCount()-1; i >= 0; --i) {
    p_propertyMenu->Destroy(p_propertyMenu->FindItemByPosition(i));
  }

  // look up panels to add to menu
  panels = PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
  for (panelIt = panels.begin(); panelIt != panels.end(); ++panelIt) {
    PropertyPanel *panel = *panelIt;
    if (panelRedundant(panel->getName())) continue;
    addPropertyPanel(panel, panel->getName());
    needUpate = true;
  }

  // create any missing property panels
  // Every relevant property panel gets created (so it has a Property-menu
  // entry and is one click away), but only this small default subset is
  // actually shown for a freshly opened calculation -- previously every
  // single relevant panel was force-opened at once, regardless of how
  // many that was, which made the whole property area unusable both from
  // being crowded and from each individual panel getting too little
  // space to lay out properly. See addPropertyPanel() for where this
  // list actually takes effect.
  PropertyPanelFactory &ppf = PropertyPanelFactory::getPropertyPanelFactory();
  names = ppf.getPanelNamesForProperties(p_calculation->propertyNames());
  for (name = names.begin(); name != names.end(); ++name) {
    if (panelRedundant(*name)) {
      continue;
    } else if (name->find("Metadynamics Potential")==string::npos) {
      if (!PropertyPanel::panelExists(urlstr, *name, this)) {
        createPropertyPanel(*name);
        needUpate = true;
      }
    } else if ((*name== "1D Metadynamics Potential" &&
                p_calculation->getProperty("IKCPVEC") &&
                p_calculation->getProperty("METAVEC")) ||
               (*name== "2D Metadynamics Potential" &&
                p_calculation->getProperty("IKCPVEC") &&
                p_calculation->getProperty("METATABLE"))) {
      createPropertyPanel(*name);
      needUpate = true;
    }
  }

  // A docking, conformer or similar run has its panel before any result
  // exists, to say why it is empty (isRelevant decides).
  if (EnsemblePropertyPanel::producesEnsemble(p_calculation)) {
    const string kindName = EnsemblePropertyPanel::kindFor(
        dynamic_cast<ICalculation*>(p_calculation)->runtype().name(), false);
    if (!PropertyPanel::panelExists(urlstr, kindName, this)) {
      createPropertyPanel(kindName);
      needUpate = true;
    }
  }

  // Diffraction is a property of the structure rather than a parsed key.
  if (calcHasStructure() && !Seed::hidesPanel("Diffraction") && !PropertyPanel::panelExists(urlstr, "Diffraction", this)) {
    createPropertyPanel("Diffraction");
    needUpate = true;
  }

  // Two of the surfaces need only the structure (#969).
  MolSurfaceView::dropOrphan(this);
  if (calcHasStructure() && !Seed::hidesPanel("Surfaces") && !panelRedundant("Surfaces") &&
      !PropertyPanel::panelExists(urlstr, "Surfaces", this)) {
    createPropertyPanel("Surfaces");
    needUpate = true;
  }

  // A periodic result has its cell, whichever code made it.
  if (calcHasStructure() && !Seed::hidesPanel("Unit Cell") && !PropertyPanel::panelExists(urlstr, "Unit Cell", this) &&
      (getSG()->getFragment()->getLattice() || p_calculation->getProperty("LATTICEVEC")) &&
      UnitCellPanel::hasCell(p_calculation, *getSG()->getFragment())) {
    createPropertyPanel("Unit Cell");
    needUpate = true;
  }

  // The isotope pattern needs only the formula of the structure. Offered
  // unchecked in the Properties menu and made when chosen
  // (OnPropertyMenuClick), so not every structure's list carries a Mass
  // spectrometry heading (#1552).
  if (calcHasStructure() && !Seed::hidesPanel("Isotope Pattern") && !PropertyPanel::panelExists(urlstr, "Isotope Pattern", this) &&
      p_propertyMenu->FindItem("Isotope Pattern") == wxNOT_FOUND) {
    p_propertyMenu->AppendCheckItem(
        ID_PROPERTY_MENU_BASE + p_propertyMenu->GetMenuItemCount(),
        "Isotope Pattern", "")->Check(false);
  }

  // First shells and hydrogen bonds need only the coordinates (#693).
  if (calcHasStructure() && !Seed::hidesPanel("Contacts") && !PropertyPanel::panelExists(urlstr, "Contacts", this)) {
    createPropertyPanel("Contacts");
    needUpate = true;
  }

  refreshColumn();
  if (needUpate) {
    updatePanes(); // TODO is this needed yet or can it wait?
  }

  //  ECCE_OPEN_PANEL=<name> (#171): headless capture needs a way to open
  //  a specific property panel with no synthetic input.  Done here,
  //  right after every relevant panel for this calc has been created,
  //  by doing exactly what OnPropertyMenuClick() does for a user's
  //  click -- Show() the pane, which is what actually triggers
  //  PropertyPanel::ensureInitialized()/initialize() the first time.
  //  Once only: this runs again on every property the calculation
  //  gains, and a panel the automation (or the user) has since closed
  //  must stay closed. The latch must only be set once the pane is
  //  actually found and shown -- the first call here can run before
  //  any panel exists yet, and latching then means it never retries.
  static bool openPanelDone = false;
  if (!openPanelDone) {
    const char *openPanelName = getenv("ECCE_OPEN_PANEL");
    if (openPanelName != 0) {
      if (openPropertyPanel(wxString(openPanelName), true)) {
        openPanelDone = true;
      } else if (p_propertyMenu->GetMenuItemCount() > 0) {
        // Panels exist now and still no match -- report once rather
        // than on the very first (panel-less) pass.
        openPanelDone = true;
        fprintf(stderr, "ECCE_OPEN_PANEL: no property panel named '%s' "
                        "for this calculation\n", openPanelName);
      }
    }
  }

  //  ECCE_BUILDER_SCRIPT=<file>: the steps of a tutorial, done through the
  //  controls' own handlers (BuilderScript.C).  Inert unless set.
  //  Once per process; with ECCE_BUILDER_SCRIPT_EACH=1 once per Builder,
  //  so each tab of one program runs it.
  static bool builderScriptStarted = false;
  if (const char *bscript = getenv("ECCE_BUILDER_SCRIPT")) {
    const bool each = getenv("ECCE_BUILDER_SCRIPT_EACH") != 0;
    if (!(each ? p_builderScriptStarted : builderScriptStarted) &&
        p_calculation != 0 && getSG() != 0 &&
        p_mgr.GetPane(NAME_TOOL_PBC).IsOk()) {
      builderScriptStarted = true;
      p_builderScriptStarted = true;
      runBuilderScript(bscript);
    }
  }

  //  ECCE_PANEL_METRICS=<file>: once the layout has settled, write the
  //  3-D viewer's width and the window's, and every shown pane's place.
  static bool panelMetricsStarted = false;
  const char *metricsPath = getenv("ECCE_PANEL_METRICS");
  if (metricsPath != 0 && !panelMetricsStarted && p_calculation != 0 &&
      p_propertyMenu->GetMenuItemCount() > 0) {
    panelMetricsStarted = true;
    string path = metricsPath;
    wxTimer *timer = ewxWindowTimer(this);   // deleted with the window (#983)
    timer->Bind(wxEVT_TIMER, [this, path](wxTimerEvent&) {
      wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
      // Hosted as a tab, the panes live in the tab's page, not this frame.
      wxWindow *host = p_mgr.GetManagedWindow();
      const wxSize client = host->GetClientSize();
      FILE *f = fopen(path.c_str(), "w");
      if (f) {
        static const char *modeNames[] = { "classic", "stacked", "accordion",
                                           "detail" };
        fprintf(f, "mode %s\n", modeNames[p_panelMode]);
      }
      for (size_t i = 0; f && i < panes.GetCount(); ++i) {
        if (panes.Item(i).dock_direction == wxAUI_DOCK_CENTER) {
          fprintf(f, "viewer %d of %d px wide, %d of %d px high\n",
                  panes.Item(i).rect.width, client.x,
                  panes.Item(i).rect.height, client.y);
        }
      }
      //  One line per shown pane: where AUI put it, and whether its window
      //  is still the frame's own child (tests/apps/panel_layouts_test.py).
      for (size_t i = 0; f && i < panes.GetCount(); ++i) {
        const wxAuiPaneInfo &p = panes.Item(i);
        if (!p.IsShown() || p.IsToolbar() || !p.window) continue;
        //  "need": the width the pane's own controls take at this font.
        wxSizer *content = p.window->GetSizer();
        //  Rows the pane's first table shows at once.
        int rows = -1, gridH = -1, rowH = -1;
        std::vector<wxWindow*> todo(1, p.window);
        while (!todo.empty() && rows < 0) {
          wxWindow *w = todo.back();
          todo.pop_back();
          wxGrid *g = dynamic_cast<wxGrid*>(w);
          if (g && g->IsShownOnScreen()) {
            gridH = g->GetGridWindow()->GetClientSize().y;
            rowH = g->GetNumberRows() > 0 ? g->GetRowSize(0)
                                          : g->GetDefaultRowSize();
            rows = gridH / std::max(1, rowH);
            break;
          }
          for (wxWindowList::compatibility_iterator n = w->GetChildren().GetFirst();
               n; n = n->GetNext()) todo.push_back(n->GetData());
        }
        fprintf(f, "rows \"%s\" %d grid %d row %d\n",
                p.name.ToStdString().c_str(), rows, gridH, rowH);
        fprintf(f, "pane \"%s\" %d %d %d %d %s %s need %d have %d\n",
                p.name.ToStdString().c_str(), p.rect.x, p.rect.y,
                p.rect.width, p.rect.height,
                p.window->IsShownOnScreen() ? "onscreen" : "hidden",
                p.window->GetParent() == host ? "docked" : "reparented",
                content ? content->GetMinSize().x : 0,
                p.window->GetClientSize().x);
      }
      //  Rows the Properties list has room for; 40 when all of them fit.
      if (f && p_index && p_index->IsShownOnScreen()) {
        int listRows = 0;
        while (listRows < 40 &&
               p_index->preferredHeight(listRows + 1) <= p_index->GetSize().y)
          ++listRows;
        fprintf(f, "list %d\n", listRows);
      }
      if (f) fprintf(f, "client %d %d\n", client.x, client.y);
      if (f) fclose(f);
    });
    timer->StartOnce(12000);
  }

  //  ECCE_PANEL_TEST=<file>: run the panel-layout checks of
  //  BuilderPanels.C once the property panels exist, then exit.
  static bool panelTestStarted = false;
  if (getenv("ECCE_PANEL_TEST") != 0 && !panelTestStarted &&
      p_calculation != 0 && p_propertyMenu->GetMenuItemCount() > 0) {
    panelTestStarted = true;
    wxTimer *timer = ewxWindowTimer(this);   // deleted with the window (#983)
    timer->Bind(wxEVT_TIMER, [this](wxTimerEvent&) { runPanelLayoutTest(); });
    timer->StartOnce(5000);
  }

  //  ECCE_CLIP_AUDIT=<file>: audit the window for clipped controls in every
  //  panel layout, one panel open at a time (tests/apps/clip_test.py).
  static bool clipAuditStarted = false;
  if (getenv("ECCE_CLIP_AUDIT") != 0 && getenv("ECCE_CLIP_BUILDER") != 0 &&
      !clipAuditStarted && p_calculation != 0 &&
      p_propertyMenu->GetMenuItemCount() > 0) {
    clipAuditStarted = true;
    wxTimer *timer = ewxWindowTimer(this);   // deleted with the window (#983)
    timer->Bind(wxEVT_TIMER, [this](wxTimerEvent&) { runClipAudit(); });
    timer->StartOnce(6000);
  }

  //  ECCE_TEST_IMPORT=<file>: run Add Structure from File on <file> once the
  //  Builder is up, as if picked in the file dialog, press OK in any prompt
  //  it raises, then exit. ECCE_TEST_IMPORT_DELAY (seconds) leaves time to
  //  attach a debugger. Inert unless set; for tests/apps/import_test.py.
  static bool importStarted = false;
  const char *importPath = getenv("ECCE_TEST_IMPORT");
  if (importPath != 0 && !importStarted && p_calculation != 0) {
    importStarted = true;
    string path = importPath;
    const char *delay = getenv("ECCE_TEST_IMPORT_DELAY");
    wxTimer *okTimer = new wxTimer();   // both live until the process exits
    okTimer->Bind(wxEVT_TIMER, [](wxTimerEvent&) {
      for (wxWindow *w : wxTopLevelWindows) {
        wxDialog *dlg = dynamic_cast<wxDialog*>(w);
        if (dlg && dlg->IsModal()) {
          fprintf(stderr, "ECCE_TEST_IMPORT: OK in \"%s\"\n",
                  dlg->GetTitle().ToStdString().c_str());
          dlg->EndModal(wxID_OK);
        }
      }
    });
    wxTimer *timer = new wxTimer();
    timer->Bind(wxEVT_TIMER, [this, path, okTimer](wxTimerEvent&) {
      // Copy errors to stderr, where the test reads them; the old target
      // is the Builder's log panel and must survive.
      new wxLogChain(new wxLogStderr());
      okTimer->Start(500);
      fprintf(stderr, "ECCE_TEST_IMPORT: start\n");
      importChemicalSystem(path, "", wxString(path).AfterLast('.'));
      okTimer->Stop();
      //  ECCE_TEST_IMPORT_SETTLE=<ms>: let the viewer draw the imported
      //  structure before exiting (render_alpha_test.py checks those frames).
      if (const char *settle = getenv("ECCE_TEST_IMPORT_SETTLE")) {
        const wxLongLong end = wxGetLocalTimeMillis() + atol(settle);
        while (wxGetLocalTimeMillis() < end) {
          wxTheApp->Yield(true);
          wxMilliSleep(10);
        }
      }
      fprintf(stderr, "ECCE_TEST_IMPORT: done, %zu atoms\n",
              getSG()->getFragment()->numAtoms());
      // Close() would ask to save the imported system.
      fflush(stderr);
      _exit(0);
    });
    timer->StartOnce(1 + 1000 * (delay ? atoi(delay) : 0));
  }

  //  ECCE_TEST_DOCK=1: float every panel docked on the side with the most
  //  of them, so that no dock is left there, run Tools > Dock Floating
  //  Panels, and report what returned to that side; for
  //  tests/apps/dock_test.py.  Inert unless set.
  static bool dockStarted = false;
  if (getenv("ECCE_TEST_DOCK") && !dockStarted) {
    dockStarted = true;
    wxTimer *timer = ewxWindowTimer(this);   // deleted with the window (#983)
    timer->Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
      auto docked = [this](int side) {
        std::vector<wxString> names;
        wxAuiPaneInfoArray& all = p_mgr.GetAllPanes();
        for (size_t i = 0; i < all.GetCount(); ++i)
          if (all[i].IsDocked() && !all[i].IsToolbar() && all[i].IsShown() &&
              all[i].dock_direction == side)
            names.push_back(all[i].name);
        return names;
      };
      auto floating = [this]() {
        int n = 0;
        wxAuiPaneInfoArray& all = p_mgr.GetAllPanes();
        for (size_t i = 0; i < all.GetCount(); ++i)
          if (all[i].IsShown() && !all[i].IsToolbar() && all[i].IsFloating())
            n++;
        return n;
      };
      int side = wxAUI_DOCK_LEFT;
      for (int s : { wxAUI_DOCK_RIGHT, wxAUI_DOCK_TOP, wxAUI_DOCK_BOTTOM })
        if (docked(s).size() > docked(side).size()) side = s;
      std::vector<wxString> moved = docked(side);
      for (const wxString& name : moved)
        p_mgr.GetPane(name).Float();
      p_mgr.Update();
      int floated = floating(), leftBefore = (int)docked(side).size();
      wxCommandEvent ev;
      OnDockFloatingPanels(ev);
      int floatedAfter = floating(), leftAfter = (int)docked(side).size();
      bool back = true;
      for (const wxString& name : moved) {
        wxAuiPaneInfo& pi = p_mgr.GetPane(name);
        if (!pi.IsOk() || !pi.IsDocked() || pi.dock_direction != side)
          back = false;
      }
      fprintf(stderr, "ECCE_TEST_DOCK: moved %d, floating %d, left docked %d; "
              "after: floating %d, left docked %d, all back %d\n",
              (int)moved.size(), floated, leftBefore, floatedAfter, leftAfter,
              back ? 1 : 0);
      fflush(stderr);
      _exit(0);
    });
    timer->StartOnce(3000);
  }

  //  ECCE_TEST_HELP=<png>: run Help > Builder, save the help window to
  //  <png> and exit (tests/apps/help_test.py).
  static bool helpStarted = false;
  if (getenv("ECCE_TEST_HELP") && !helpStarted) {
    helpStarted = true;
    wxTimer *timer = ewxWindowTimer(this);   // deleted with the window (#983)
    timer->Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
      wxCommandEvent ev;
      helpBuilderMenuitemClick(ev);
      WxHelpViewer::testSnapshot("builder");
    });
    timer->StartOnce(1000);
  }

  //  ECCE_TEST_SAVEAS=<type>|<path>[|<structure file>]: add the structure,
  //  if given, then open File > Save As, pick the first type whose label
  //  starts with <type>, save to <path> on the Local Filesystem, cancel the
  //  dialog if it stays open, report the context and exit. Inert unless
  //  set; for tests/apps/saveas_test.py.
  static bool saveAsStarted = false;
  const char *saveAsSpec = getenv("ECCE_TEST_SAVEAS");
  if (saveAsSpec != 0 && !saveAsStarted && p_calculation != 0) {
    saveAsStarted = true;
    wxString spec(saveAsSpec);
    wxString type = spec.BeforeFirst('|'), path = spec.AfterFirst('|');
    wxString structure = path.AfterFirst('|');
    path = path.BeforeFirst('|');
    wxTimer *driver = new wxTimer();   // both live until the process exits
    int *step = new int(0);
    driver->Bind(wxEVT_TIMER, [type, path, step](wxTimerEvent&) {
      SaveExperimentAsDialog *dlg = 0;
      for (wxWindow *w : wxTopLevelWindows) {
        dlg = dynamic_cast<SaveExperimentAsDialog*>(w);
        if (dlg && dlg->IsModal()) break;
        dlg = 0;
      }
      if (!dlg) {
        // A prompt on opening the result, e.g. the units of an XYZ file.
        for (wxWindow *w : wxTopLevelWindows) {
          wxDialog *other = dynamic_cast<wxDialog*>(w);
          if (other && other->IsModal()) {
            fprintf(stderr, "ECCE_TEST_SAVEAS: OK in \"%s\"\n",
                    other->GetTitle().ToStdString().c_str());
            other->EndModal(wxID_OK);
          }
        }
        return;
      }
      if ((*step)++ > 0) {
        fprintf(stderr, "ECCE_TEST_SAVEAS: dialog still open\n");
        dlg->EndModal(wxID_CANCEL);
        return;
      }
      wxBitmapComboBox *combo = 0;
      for (wxWindow *c : dlg->GetChildren())
        if ((combo = dynamic_cast<wxBitmapComboBox*>(c)) != 0) break;
      for (unsigned i = 0; combo && i < combo->GetCount(); i++) {
        if (combo->GetString(i).StartsWith(type)) {
          dlg->setSaveAsFilterIndex(i);
          fprintf(stderr, "ECCE_TEST_SAVEAS: type \"%s\"\n",
                  combo->GetString(i).ToStdString().c_str());
          break;
        }
      }
      dlg->setServerChoice(0);           // Local Filesystem
      dlg->HandleAction(path);
    });
    wxTimer *timer = new wxTimer();
    timer->Bind(wxEVT_TIMER, [this, driver, structure](wxTimerEvent&) {
      new wxLogChain(new wxLogStderr());
      if (!structure.empty())
        importChemicalSystem(structure.ToStdString(), "",
                             structure.AfterLast('.'));
      fprintf(stderr, "ECCE_TEST_SAVEAS: open\n");
      driver->Start(1000);
      doSaveAs(false);
      driver->Stop();
      fprintf(stderr, "ECCE_TEST_SAVEAS: done, context %s, %zu atoms\n",
              p_calculation->getURL().toString().c_str(),
              getSG()->getFragment()->numAtoms());
      fflush(stderr);
      _exit(0);
    });
    timer->StartOnce(1000);
  }

  //  ECCE_TEST_OPEN=<path>: File > Open from Remote Machine... (ECCE's own
  //  dialog; File > Open... is the platform's), go to <path>'s folder on the
  //  Local Filesystem, report how its entry is listed, activate it as a
  //  double click does, report the context and exit. Inert unless set;
  //  for tests/apps/saveas_test.py.
  static bool openStarted = false;
  const char *openSpec = getenv("ECCE_TEST_OPEN");
  if (openSpec != 0 && !openStarted && p_calculation != 0) {
    openStarted = true;
    wxString path(openSpec);
    wxTimer *driver = new wxTimer();   // both live until the process exits
    int *step = new int(0);
    driver->Bind(wxEVT_TIMER, [path, step](wxTimerEvent&) {
      OpenCalculationDialog *dlg = 0;
      for (wxWindow *w : wxTopLevelWindows) {
        dlg = dynamic_cast<OpenCalculationDialog*>(w);
        if (dlg && dlg->IsModal()) break;
        dlg = 0;
      }
      if (!dlg) return;
      if ((*step)++ > 0) {
        fprintf(stderr, "ECCE_TEST_OPEN: dialog still open\n");
        dlg->EndModal(wxID_CANCEL);
        return;
      }
      dlg->setServerChoice(0);           // Local Filesystem
      dlg->HandleAction(path.BeforeLast('/'));
      wxString name = path.AfterLast('/');
      wxListCtrl *list = 0;
      for (wxWindow *c : dlg->GetChildren())
        if ((list = dynamic_cast<wxListCtrl*>(c)) != 0) break;
      long item = list ? list->FindItem(-1, name) : -1;
      wxFileData *fd = item >= 0 ? (wxFileData*)list->GetItemData(item) : 0;
      fprintf(stderr, "ECCE_TEST_OPEN: listed as %s\n",
              !fd ? "missing" : fd->IsDir() ? "folder" : "file");
      dlg->HandleAction(name);
    });
    wxTimer *timer = new wxTimer();
    timer->Bind(wxEVT_TIMER, [this, driver](wxTimerEvent&) {
      new wxLogChain(new wxLogStderr());
      driver->Start(1000);
      wxCommandEvent none;
      OnOpenRemoteClick(none);
      driver->Stop();
      fprintf(stderr, "ECCE_TEST_OPEN: done, context %s, %zu atoms\n",
              p_calculation->getURL().toString().c_str(),
              getSG()->getFragment()->numAtoms());
      fflush(stderr);
      _exit(0);
    });
    timer->StartOnce(1000);
  }

  //  ECCE_VIEWER_SCENE=<script> ECCE_VIEWER_SCENE_OUT=<dir>: render the
  //  scenes of tools/coin/compare.sh in this calculation, then exit. Inert
  //  unless set. Polls until the molecule is loaded, since this method
  //  runs before the fragment is.
  static bool sceneStarted = false;
  const char *sceneScript = getenv("ECCE_VIEWER_SCENE");
  if (sceneScript != 0 && !sceneStarted && p_calculation != 0) {
    sceneStarted = true;
    string script = sceneScript;
    const char *o = getenv("ECCE_VIEWER_SCENE_OUT");
    string outdir = o ? o : ".";
    wxTimer *timer = ewxWindowTimer(this);   // deleted with the window (#983)
    int *ticks = new int(0), *settled = new int(0);
    timer->Bind(wxEVT_TIMER, [this, timer, ticks, settled, script, outdir](wxTimerEvent&) {
      SGContainer *sg = getSG();
      bool loaded = sg && sg->getFragment() && sg->getFragment()->numAtoms() > 0;
      ++*ticks;
      if (loaded) ++*settled;
      bool ready = *settled >= 6;       // 3 s after the atoms appear
      if (!ready && *ticks < 240) return;
      timer->Stop();
      //  The Builder's own canvas is as large as the pane layout leaves it
      //  (181 px wide in the headless layout), so draw in a second viewer of
      //  fixed size on the same scene graph.
      //  ECCE_VIEWER_SCENE_SIZE=<w>x<h> sizes the capture canvas.
      //  ECCE_VIEWER_SCENE_HOLD=<seconds> instead draws in the Builder's
      //  own canvas and keeps the window open that long, so the whole
      //  window can be photographed with the scene on screen
      //  (tools/screenshots/readme.py).
      const char *hold = getenv("ECCE_VIEWER_SCENE_HOLD");
      int capW = 480, capH = 480;
      if (const char *sz = getenv("ECCE_VIEWER_SCENE_SIZE"))
        sscanf(sz, "%dx%d", &capW, &capH);
      //  A "shot" photographs the screen, so its scene must be in the
      //  Builder's own canvas: the capture frame would be in the photo,
      //  over the Builder (#1056).
      bool photographed = false;
      {
        std::ifstream in(script.c_str());
        string line;
        while (!photographed && std::getline(in, line))
          photographed = line.compare(0, 5, "shot ") == 0;
      }
      SGViewer *viewer = p_viewer;
      if (!hold && !photographed) {
        wxFrame *frame = new wxFrame(NULL, wxID_ANY, "scene capture");
        viewer = new SGViewer(frame, wxID_ANY);
        p_sceneViewer = viewer;
        applyPolyhedraTransparency();
        viewer->setText("", "", "", "");
        viewer->setSceneGraph(p_sgMgr);
        viewer->setViewing(false);
        viewer->setDecoration(false);
        wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
        viewer->SetMinSize(wxSize(capW, capH));
        sizer->Add(viewer, 1, wxEXPAND);
        frame->SetSizerAndFit(sizer);
        frame->Show(true);
      }
      for (int i = 0; i < 30; i++) { wxTheApp->Yield(true); wxMilliSleep(10); }
      viewer->viewAll();
      SceneScript run(viewer, sg, p_calculation, outdir);
      run.setImageFunction([this, viewer](const string& path, int w, int h, bool white, int f) {
        return imageOnFineSurface(path, w, h, white, f, viewer);
      });
      run.setTraceStep([this](int index) { return traceFrame(index); });
      run.setExtension([this, outdir](SceneScript& s, const vector<string>& w) {
        return sceneCommand(s, w, outdir);
      });
      if (!ready || !run.run(script)) {
        string msg = ready ? run.message() : "molecule never loaded";
        fprintf(stderr, "ECCE_VIEWER_SCENE: %s\n", msg.c_str());
        std::ofstream(outdir + "/FAILED") << msg << "\n";
      }
      if (hold) {
        wxTimer *closer = ewxWindowTimer(this);   // deleted with the window (#983)
        closer->Bind(wxEVT_TIMER, [this](wxTimerEvent&) { Close(true); });
        closer->StartOnce(1000 * atoi(hold));
        return;
      }
      Close(true);
    });
    timer->Start(500);
  }

  // disable menu if no property guis found
  GetMenuBar()->EnableTop(GetMenuBar()->FindMenu(p_propertyMenu->GetTitle()),
                          p_propertyMenu->GetMenuItemCount()>0);
}


//  The Builder's own scene-script commands (ECCE_VIEWER_SCENE), also run for
//  a Builder script that uses one (runSceneCommand).
//  "mopanel <name>": press the MO panel's Compute, as a user would,
//  recording every frame the Builder's own canvas paints meanwhile.
bool Builder::sceneCommand(SceneScript& s, const vector<string>& w, const string& outdir)
{
        //  First: a prefix below ("vib...") would take the Builder script's names.
        if (isTabCommand(w[0])) return runTabCommand(s, w, outdir);
        if ("quit" == w[0])
          return s.fail("unknown command: quit (the Builder script's; a scene "
                        "ends with its last line)");
        //  "hold <seconds>": keep the event loop running, so the windows
        //  can be captured from outside while the script waits.
        if (w[0] == "hold" && w.size() == 2) {
          wxLongLong end = wxGetLocalTimeMillis() + 1000 * atoi(w[1].c_str());
          while (wxGetLocalTimeMillis() < end) {
            wxTheApp->Yield(true);
            wxMilliSleep(20);
          }
          return true;
        }
        //  "windowsize <w> <h>": resize the Builder window (no window
        //  manager in the headless display to do it).
        if (w[0] == "windowsize" && w.size() == 3) {
          SetSize(0, 0, atoi(w[1].c_str()), atoi(w[2].c_str()));
          for (int i = 0; i < 30; i++) { wxTheApp->Yield(true); wxMilliSleep(20); }
          return true;
        }
        //  "screen <name>": the Builder window, GL canvas included, to
        //  <name>.png (a client DC does not read the canvas back).
        if (w[0] == "screen" && w.size() == 2) {
          wxScreenDC cdc;
          const wxRect r = GetScreenRect();   // the Builder window only
          wxBitmap bmp(r.width, r.height);
          wxMemoryDC mdc(bmp);
          mdc.Blit(0, 0, r.width, r.height, &cdc, r.x, r.y);
          mdc.SelectObject(wxNullBitmap);
          return bmp.SaveFile(outdir + "/" + w[1] + ".png", wxBITMAP_TYPE_PNG) ||
                 s.fail("screen: cannot save " + w[1]);
        }
        //  "savegro|savepdb <path>": File > Export Structure; "savecalc":
        //  File > Save, so a structure built in a scene reaches its task.
        if ((w[0] == "savegro" || w[0] == "savepdb") && w.size() == 2) {
          const string err = exportStructure(w[1]);
          return err.empty() || s.fail(w[0] + ": " + err);
        }
        if (w[0] == "savecalc" && w.size() == 1) {
          doSave();
          return true;
        }
        //  "savewatch <name> [ms]": Ctrl+S on an edited structure; <name>.txt
        //  lists every window that is on screen in the middle of the save but
        //  was not before it (#1576), then "<stage> checked" per stage
        //  reached.  With ms, each stage also stalls that long without
        //  running the event loop, as a slow save does, so a compositor's
        //  frames can show what is on screen at each stage.
        if (w[0] == "savewatch" && (w.size() == 2 || w.size() == 3)) {
          const vector<string> before = ewxShownWindows(this);
          const set<string> base(before.begin(), before.end());
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          const int stall = w.size() == 3 ? atoi(w[2].c_str()) : 0;
          ewxTraceGtk(this, outdir + "/" + w[1] + "-gtk.txt");
          p_saveProbe = [&](const char *stage) {
            ewxTraceGtkMark(stage);
            for (const string& line : ewxShownWindows(this))
              if (!base.count(line)) out << stage << " new " << line << "\n";
            out << stage << " checked " << (long long)wxGetLocalTimeMillis().GetValue() << "\n";
            out.flush();
            {
              //  What the X server shows at this stage, before any repaint.
              wxScreenDC sdc;
              const wxRect r = GetScreenRect();
              wxBitmap bmp(r.width, r.height);
              wxMemoryDC mdc(bmp);
              mdc.Blit(0, 0, r.width, r.height, &sdc, r.x, r.y);
              mdc.SelectObject(wxNullBitmap);
              bmp.SaveFile(outdir + "/" + w[1] + "-" + stage + ".png", wxBITMAP_TYPE_PNG);
            }
            if (stall > 0) wxMilliSleep(stall);
          };
          setDirty(true);
          updateSave();
          wxCommandEvent ev(wxEVT_MENU, ID_ACCEL_SAVE);
          ProcessWindowEvent(ev);
          p_saveProbe = nullptr;
          //  The trace goes on (until the next savewatch): the state message
          //  of a saved Ready calculation is handled after the save.
          ewxTraceGtkMark("saved");
          out << "dirty " << (isDirty() ? 1 : 0) << "\n";
          return true;
        }
        //  "savethumb": the calculation thumbnail, as File > Save writes it.
        if (w[0] == "savethumb" && w.size() == 1) {
          doSaveThumb();
          return true;
        }
        //  "cubegrid <name> <index> <log10 cutoff>": as a click on grid
        //  <index> of the cube panel with its slider at that cutoff.
        if (w[0] == "cubegrid" && w.size() == 4) {
          Cube *cube = 0;
          set<PropertyPanel*> cp =
              PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
          for (set<PropertyPanel*>::iterator it = cp.begin();
               it != cp.end() && !cube; ++it)
            cube = dynamic_cast<Cube*>(*it);
          if (!cube) return s.fail("cubegrid: no cube panel");
          return s.recordFrames(p_viewer, w[1], [cube, w]() {
            cube->selectGrid(atoi(w[2].c_str()), atof(w[3].c_str()));
          });
        }
        //  "propswitch <name> <ms> <property>": a click on <property> in the
        //  Properties list, every frame painted meanwhile and for <ms> after.
        if (w[0] == "propswitch" && w.size() >= 4) {
          if (!p_index) return s.fail("propswitch: no Properties list");
          string prop = w[3];
          for (size_t k = 4; k < w.size(); k++) prop += " " + w[k];
          bool found = true;
          bool ok = s.recordFrames(p_viewer, w[1], [this, prop, &found]() {
            found = p_index->click(prop);
          }, atoi(w[2].c_str()));
          if (!found) return s.fail("propswitch: not in the list: " + prop);
          return ok;
        }
        //  "panelpaints <name> <ms> <property>": a click on <property> in the
        //  Properties list; every paint of a window in the MOs/Surfaces
        //  panel meanwhile and for <ms> after -> <name>.txt, one line per
        //  paint with its size then and now and whether it is still shown.
        if (w[0] == "panelpaints" && w.size() >= 4) {
          wxWindow *panel = p_mgr.GetPane("MOs").window;
          if (!p_index || !panel) return s.fail("panelpaints: no MOs panel");
          string prop = w[3];
          for (size_t k = 4; k < w.size(); k++) prop += " " + w[k];
          struct Paints : public wxEventFilter {
            wxWindow *panel;
            std::vector<std::pair<wxWeakRef<wxWindow>, wxSize>> seen;
            int FilterEvent(wxEvent& ev) override {
              if (ev.GetEventType() != wxEVT_PAINT) return Event_Skip;
              wxWindow *win = wxDynamicCast(ev.GetEventObject(), wxWindow);
              for (wxWindow *p = win; p; p = p->GetParent())
                if (p == panel) { seen.push_back({win, win->GetSize()}); break; }
              return Event_Skip;
            }
          } paints;
          paints.panel = panel;
          wxEvtHandler::AddFilter(&paints);
          bool found = p_index->click(prop);
          wxStopWatch settle;
          while (settle.Time() < atoi(w[2].c_str())) {
            wxTheApp->Yield(true);
            wxMilliSleep(10);
          }
          wxEvtHandler::RemoveFilter(&paints);
          if (!found) return s.fail("panelpaints: not in the list: " + prop);
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          for (auto& e : paints.seen) {
            if (!e.first) { out << "paint gone\n"; continue; }
            out << "paint "
                << wxString(e.first->GetClassInfo()->GetClassName()).utf8_str()
                << " "
                << e.second.x << "x" << e.second.y << " now "
                << e.first->GetSize().x << "x" << e.first->GetSize().y
                << " shown " << (e.first->IsShownOnScreen() ? 1 : 0) << "\n";
          }
          out << "panel " << panel->GetSize().x << "x" << panel->GetSize().y
              << " paints " << paints.seen.size() << "\n";
          return true;
        }
        //  "plotshot <name> <w> <h> <panel name>": show that panel floating
        //  at w x h and save what is on the screen there to <name>.png.
        if (w[0] == "plotshot") return plotShotCommand(s, w, outdir);
        //  "densitymap <name> <w> <h> <orbital|0> <alpha|beta> <plane> [a b c]":
        //  the Density Map panel set up as given, saved to <name>.png (#215).
        if (w[0] == "densitymap" || w[0].compare(0, 2, "dm") == 0)
          return densityMapCommand(s, w, outdir);
        //  "atomnumbers N [panel]": atom N's number in the status line, label and a table.
        if (w[0] == "atomnumbers") return atomNumbersCommand(s, w);
        //  "selectoverlay [N [M]]": select atoms N (and M), from 1, and report
        //  the bottom-left overlay text (#1236); no atoms clears the selection.
        if (w[0] == "selectoverlay") return selectOverlayCommand(s, w);
        //  Photo hooks (#860): assigncharges, panelfloat, panelsize, shot;
        //  the charge difference (#704): chargediff, chargevalues, atomcolours.
        if (w[0] == "assigncharges" || w[0] == "panelfloat" ||
            w[0] == "chargediff" || w[0] == "chargevalues" || w[0] == "atomcolours" ||
            w[0] == "panelsize" || w[0] == "shot")
          return shotHookCommand(s, w, outdir);
        //  "dp...": the Density Profile panel's controls.
        if (w[0].compare(0, 2, "dp") == 0) return densityProfileCommand(s, w, outdir);
        //  "clip...": the Clipping plane panel (#879).
        if (w[0].compare(0, 4, "clip") == 0) return clipCommand(s, w, outdir);
        //  "opdos...": the Density of States (OPDOS) panel (#171).
        if (w[0].compare(0, 5, "opdos") == 0) return opdosCommand(s, w, outdir);
        //  "gt...": the Geometry Trace stress commands (#217).
        if (w[0].compare(0, 2, "gt") == 0) return traceStressCommand(s, w);
        //  "vib...": the Normal Modes panel on an edited structure.
        if (w[0].compare(0, 3, "vib") == 0) return nmodeTestCommand(s, w);
        //  "dockpane <panel name> top|bottom|left|right|float": where a drag
        //  of the panel's caption would leave it.  "layout <name>": every
        //  shown pane's state and rectangle, and the list + detail panel
        //  -> <name>.txt, for comparing layouts.
        if (w[0] == "dockpane" && w.size() >= 3) {
          string name = w[1];
          for (size_t k = 2; k + 1 < w.size(); k++) name += " " + w[k];
          const string where = w.back();
          wxAuiPaneInfo &pi = p_mgr.GetPane(wxString(name));
          if (!pi.IsOk()) return s.fail("dockpane: no pane " + name);
          if (where == "float") pi.Float();
          else if (pi.Dock().IsFloating()) return s.fail("dockpane: floating");
          if (where == "float") {}
          else if (where == "top") pi.Top().Layer(0).Row(0).Position(0);
          else if (where == "bottom") pi.Bottom().Layer(0).Row(1).Position(0);
          else if (where == "left") pi.Left().Layer(0).Row(0).Position(0);
          else if (where == "right") pi.Right().Layer(1).Row(0).Position(2);
          else return s.fail("dockpane: where? " + where);
          pi.Show(true);
          updatePanes(true);
          return true;
        }
        //  "dropside <name> top|bottom|left|right ctrl|noctrl <panel name>":
        //  the drop of a floating panel on that side with or without Ctrl
        //  (#1215); writes "docked=<0|1> floating=<0|1> dir=<n>" to <name>.txt.
        if (w[0] == "dropside" && w.size() >= 5) {
          string name = w[4];
          for (size_t k = 5; k < w.size(); k++) name += " " + w[k];
          int dir = w[2] == "top" ? wxAUI_DOCK_TOP : w[2] == "bottom" ?
              wxAUI_DOCK_BOTTOM : w[2] == "left" ? wxAUI_DOCK_LEFT :
              wxAUI_DOCK_RIGHT;
          wxAuiPaneInfo &pi = p_mgr.GetPane(wxString(name));
          if (!pi.IsOk() || !pi.IsFloating())
            return s.fail("dropside: no floating pane " + name);
          bool docked = p_mgr.simulateDrop(wxString(name), dir, w[3] == "ctrl");
          if (docked) updatePanes(true);
          wxAuiPaneInfo &after = p_mgr.GetPane(wxString(name));
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          out << "docked=" << (docked ? 1 : 0) << " floating="
              << (after.IsFloating() ? 1 : 0) << " dir="
              << after.dock_direction << "\n";
          return true;
        }
        //  "paneorder": the docked panes of the Properties column, top to
        //  bottom, to paneorder.txt.  "dockfloating": the Dock button.  "dropat <panel name> <pos>": a drop
        //  of the panel into that column at dock position <pos>, as the
        //  mouse would leave it.
        if (w[0] == "dockfloating") {
          wxCommandEvent ev;
          OnDockFloatingPanels(ev);
          return true;
        }
        if (w[0] == "paneorder" || (w[0] == "dropat" && w.size() >= 3)) {
          if (w[0] == "dropat") {
            string name = w[1];
            for (size_t k = 2; k + 1 < w.size(); k++) name += " " + w[k];
            wxAuiPaneInfo &pi = p_mgr.GetPane(wxString(name));
            wxAuiPaneInfo &ix = p_mgr.GetPane(NAME_PROPERTY_INDEX);
            if (!pi.IsOk()) return s.fail("dropat: no pane " + name);
            wxAuiPaneInfo drop = pi;
            drop.Dock().Right().Layer(ix.dock_layer).Row(ix.dock_row)
                .Position(atoi(w.back().c_str()));
            wxAuiPaneInfo target = pi;
            if (!p_mgr.ProcessDockResult(target, drop))
              return s.fail("dropat: drop refused");
            pi = target;
            pi.Show(true);
            updatePanes(true);
            return true;
          }
          wxAuiPaneInfo &ix = p_mgr.GetPane(NAME_PROPERTY_INDEX);
          vector<pair<int, string> > order;
          std::ofstream all_(outdir + "/paneall.txt");
          wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
          for (size_t k = 0; k < all.GetCount(); k++) {
            wxAuiPaneInfo &pi = all.Item(k);
            all_ << pi.name.utf8_str().data() << " fl=" << pi.IsFloating()
                 << " sh=" << pi.IsShown() << " dir=" << pi.dock_direction
                 << " L=" << pi.dock_layer << " R=" << pi.dock_row
                 << " P=" << pi.dock_pos << "\n";
            if (!pi.window || pi.IsFloating() || pi.IsToolbar() ||
                !pi.IsShown() || pi.dock_direction != ix.dock_direction ||
                pi.dock_layer != ix.dock_layer || pi.dock_row != ix.dock_row)
              continue;
            order.push_back(make_pair(pi.dock_pos, string(pi.name.utf8_str())));
          }
          std::stable_sort(order.begin(), order.end(),
              [](const pair<int,string>& a, const pair<int,string>& b) {
                return a.first < b.first; });
          std::ofstream out(outdir + "/paneorder.txt");
          for (size_t k = 0; k < order.size(); k++)
            out << order[k].second << "\n";
          return true;
        }
        if (w[0] == "layout" && w.size() == 2) {
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
          vector<string> lines;
          for (size_t k = 0; k < all.GetCount(); k++) {
            wxAuiPaneInfo &pi = all.Item(k);
            if (!pi.window || pi.IsToolbar() || !pi.IsShown()) continue;
            char buf[256];
            snprintf(buf, sizeof buf, "pane %s dir=%d float=%d x=%d y=%d w=%d h=%d",
                     pi.name.utf8_str().data(), pi.dock_direction,
                     pi.IsFloating() ? 1 : 0, pi.rect.x, pi.rect.y,
                     pi.rect.width, pi.rect.height);
            lines.push_back(buf);
          }
          std::sort(lines.begin(), lines.end());
          for (size_t k = 0; k < lines.size(); k++) out << lines[k] << "\n";
          wxAuiPaneInfo &dp = p_mgr.GetPane(p_detail);
          out << "detail " << (p_detail && dp.IsOk() ? dp.name.ToStdString()
                                                     : string("-")) << "\n";
          return true;
        }
        //  "mogrid <name>": the range of the grid last computed (an MO
        //  Compute), "none" without one -> <name>.txt.
        if (w[0] == "mogrid" && w.size() == 2) {
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          SingleGrid *grid = getSG() ? getSG()->getCurrentGrid() : 0;
          if (grid)
            out << "fieldMin " << grid->fieldMin() << "\n"
                << "fieldMax " << grid->fieldMax() << "\n";
          else
            out << "none\n";
          return true;
        }
        //  "gridnuclei <name>": the current grid's value at the grid point
        //  nearest each nucleus: atom, symbol, that point (Angstrom, placed
        //  as ComputeMoCmd places it), value, nucleus -> <name>.txt; checks against
        //  ecce-density-field --at (#892).
        if (w[0] == "gridnuclei" && w.size() == 2) {
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          SingleGrid *grid = getSG() ? getSG()->getCurrentGrid() : 0;
          SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
          if (!grid || !frag || !grid->fieldData()) {
            out << "none\n";
            return true;
          }
          const int *dim = grid->dimensions();
          float delta[3];
          for (int k = 0; k < 3; k++)
            delta[k] = (grid->corner()[k] - grid->origin()[k]) / (dim[k] - 1);
          double *xyz = frag->coordinates();
          out.precision(12);
          for (int a = 0; a < (int)frag->numAtoms(); a++) {
            int ix[3];
            double p[3];
            for (int k = 0; k < 3; k++) {
              ix[k] = (int)floor((xyz[3*a+k] - grid->origin()[k]) / delta[k]
                                 + 0.5);
              ix[k] = std::max(0, std::min(dim[k] - 1, ix[k]));
              p[k] = grid->origin()[k] + ix[k] * delta[k];
            }
            const size_t at = ix[0] + (size_t)dim[0] *
                                      (ix[1] + (size_t)dim[1] * ix[2]);
            out << a + 1 << " " << frag->atomRef(a)->atomicSymbol() << " "
                << p[0] << " " << p[1] << " " << p[2] << " "
                << grid->fieldData()[at] << " " << xyz[3*a] << " "
                << xyz[3*a+1] << " " << xyz[3*a+2] << "\n";
          }
          delete [] xyz;
          return true;
        }
        //  "surfmesh <name>": each isosurface in the scene as triangles ->
        //  <name>.txt: threshold, vertices, triangles, boundary edges (used
        //  by one triangle; 0 for a closed surface), edges used by more than
        //  two, and edges both of whose triangles run the same way (these
        //  show as missing faces under back-face culling) (#1076).
        if (w[0] == "surfmesh" && w.size() == 2) {
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          SoSearchAction sa;
          sa.setType(ChemIso::getClassTypeId());
          sa.setInterest(SoSearchAction::ALL);
          sa.setSearchingAll(true);
          if (getSG()) sa.apply(getSG());
          SoPathList &paths = sa.getPaths();
          out << "surfaces " << paths.getLength() << "\n";
          for (int pi = 0; pi < paths.getLength(); pi++) {
            ChemIso *iso = (ChemIso *)paths[pi]->getTail();
            SoIndexedTriangleStripSet *ts =
                (SoIndexedTriangleStripSet *)(*iso->getChildren())[0];
            const int32_t *ci = ts->coordIndex.getValues(0);
            const int n = ts->coordIndex.getNum();
            std::map<std::pair<int,int>, std::pair<int,int> > edges;
            std::set<int> verts;
            long tris = 0;
            int a = -1, b = -1, k = 0;
            for (int i = 0; i < n; i++) {
              const int c = ci[i];
              if (c < 0) { a = b = -1; k = 0; continue; }
              verts.insert(c);
              if (a >= 0 && b >= 0 && a != b && b != c && a != c) {
                //  Strips alternate winding: odd triangles run b,a,c.
                int t[3] = {a, b, c};
                if (k % 2) std::swap(t[0], t[1]);
                for (int e = 0; e < 3; e++) {
                  const int u = t[e], v = t[(e + 1) % 3];
                  std::pair<int,int> &cnt =
                      edges[std::make_pair(std::min(u, v), std::max(u, v))];
                  if (u < v) cnt.first++; else cnt.second++;
                }
                tris++;
              }
              if (a >= 0 && b >= 0) k++;
              a = b; b = c;
            }
            long boundary = 0, over = 0, sameway = 0;
            for (std::map<std::pair<int,int>, std::pair<int,int> >::iterator
                     it = edges.begin(); it != edges.end(); ++it) {
              const int used = it->second.first + it->second.second;
              if (used == 1) boundary++;
              else if (used > 2) over++;
              else if (it->second.first != 1) sameway++;
            }
            out << "surface " << pi << " threshold " << iso->threshold.getValue()
                << " vertices " << verts.size() << " triangles " << tris
                << " boundary " << boundary << " overused " << over
                << " misoriented " << sameway << "\n";
            //  Connected pieces (by shared edges), each with its boundary
            //  edges and the colour field (sign(l2)rho for NCI) at the
            //  grid node nearest its vertices.
            std::map<int,int> up;
            std::function<int(int)> root = [&](int v) {
              while (up.count(v) && up[v] != v) v = up[v] = up[up[v]];
              return v;
            };
            for (std::set<int>::iterator it = verts.begin(); it != verts.end(); ++it)
              up[*it] = *it;
            for (std::map<std::pair<int,int>, std::pair<int,int> >::iterator
                     it = edges.begin(); it != edges.end(); ++it)
              up[root(it->first.first)] = root(it->first.second);
            std::map<int, std::vector<int> > parts;
            for (std::set<int>::iterator it = verts.begin(); it != verts.end(); ++it)
              parts[root(*it)].push_back(*it);
            std::map<int,long> partBoundary;
            for (std::map<std::pair<int,int>, std::pair<int,int> >::iterator
                     it = edges.begin(); it != edges.end(); ++it)
              if (it->second.first + it->second.second == 1)
                partBoundary[root(it->first.first)]++;
            SingleGrid *g = getSG() ? getSG()->getCurrentGrid() : 0;
            SoVertexProperty *vp =
                (SoVertexProperty *)ts->vertexProperty.getValue();
            const SbVec3f *xyz = vp ? vp->vertex.getValues(0) : 0;
            const float *cf = g ? g->colorFieldData() : 0;
            out << "pieces " << parts.size() << "\n";
            for (std::map<int, std::vector<int> >::iterator it = parts.begin();
                 it != parts.end(); ++it) {
              double cmin = 1e30, cmax = -1e30;
              if (cf && xyz) {
                const int *dim = g->dimensions();
                for (size_t q = 0; q < it->second.size(); q++) {
                  const SbVec3f &p = xyz[it->second[q]];
                  int ix[3];
                  for (int k = 0; k < 3; k++) {
                    const double d = (g->corner()[k] - g->origin()[k]) / (dim[k] - 1);
                    ix[k] = std::max(0, std::min(dim[k] - 1,
                        (int)floor((p[k] - g->origin()[k]) / d + 0.5)));
                  }
                  const double c = cf[ix[0] + (size_t)dim[0] *
                                      (ix[1] + (size_t)dim[1] * ix[2])];
                  cmin = std::min(cmin, c);
                  cmax = std::max(cmax, c);
                }
              }
              out << "piece vertices " << it->second.size() << " boundary "
                  << partBoundary[it->first];
              if (cf) out << " colourmin " << cmin << " colourmax " << cmax;
              out << "\n";
            }
          }
          SingleGrid *grid = getSG() ? getSG()->getCurrentGrid() : 0;
          if (grid) {
            const int *dim = grid->dimensions();
            out << "grid " << dim[0] << " " << dim[1] << " " << dim[2];
            for (int k = 0; k < 3; k++)
              out << " " << (grid->corner()[k] - grid->origin()[k]) / (dim[k] - 1);
            out << "\n";
          }
          return true;
        }
        if (w[0] == "display") return displayCommand(s, w, outdir);
        //  "dsstyle open | slider <name> <value> | info <file>": the Display
        //  Style dialog (Custom Style...), a slider let go in it, and what
        //  the scene then holds -> <file>.txt (#210).
        if (w[0] == "dsstyle" && w.size() >= 2) {
          VizStyleChooser *chooser = p_viewerEvtHandler->openStyleChooser();
          for (int i = 0; i < 20; i++) { wxTheApp->Yield(true); wxMilliSleep(10); }
          if (w[1] == "open") return true;
          if (w[1] == "slider" && w.size() == 4)
            return chooser->scriptSlider(w[2], atoi(w[3].c_str())) ||
                   s.fail("dsstyle: no slider " + w[2]);
          if (w[1] == "info" && w.size() == 3) {
            SGContainer *sg = getSG();
            DisplayDescriptor dd = sg->getDisplayDescriptor("default");
            std::ofstream out(outdir + "/" + w[2] + ".txt");
            out << "atom_opacity " << dd.getAtomOpacity() << "\n"
                << "sphrq " << dd.getSphereRQ() << "\n"
                << "cylrq " << dd.getCylinderRQ() << "\n"
                << "sphere_auto " << dd.isSphereRQAutomatic() << "\n"
                << "cylinder_auto " << dd.isCylinderRQAutomatic() << "\n"
                << "quality_atoms " << sg->getChemDisplayParam(0)->qualityAtomCount.getValue() << "\n"
                << "cell_images " << sg->numCellImages() << "\n";
            DisplayDescriptor roundtrip(dd.toString());
            string prefPath = outdir + "/" + w[2] + "-quality.pref";
            Preferences saved(prefPath, true);
            dd.save(saved);
            saved.saveFile();
            Preferences stored(prefPath, true);
            DisplayDescriptor reloaded("default", dd.getStyle(), dd.getColorScheme());
            reloaded.load(stored, dd.getStyle());
            out << "stored_sphere " << reloaded.getSphereRQ() << " "
                << reloaded.isSphereRQAutomatic() << "\n"
                << "stored_cylinder " << reloaded.getCylinderRQ() << " "
                << reloaded.isCylinderRQAutomatic() << "\n"
                << "roundtrip_sphere " << roundtrip.getSphereRQ() << " "
                << roundtrip.isSphereRQAutomatic() << "\n"
                << "roundtrip_cylinder " << roundtrip.getCylinderRQ() << " "
                << roundtrip.isCylinderRQAutomatic() << "\n"
                << "selected " << sg->getFragment()->m_atomHighLight.size()
                << "\n";
            map<string, int> styles;
            for (int i = 0; i < (int)sg->getFragment()->numAtoms(); i++)
              styles[sg->getFragment()->atomRef(i)->displayStyle().getName()]++;
            for (map<string, int>::iterator it = styles.begin();
                 it != styles.end(); ++it)
              out << "atoms " << it->first << " " << it->second << "\n";
            return true;
          }
          return s.fail("dsstyle: unknown form");
        }
        //  "pbc...", "cmd", "fragdump": Periodic Builder editing (#243).
        if (w[0].compare(0, 3, "pbc") == 0 || w[0] == "cmd" ||
            w[0] == "fragdump" || w[0] == "panelmode" ||
            w[0] == "toolmenu" || w[0] == "paneclose" ||
            w[0] == "panestate" || w[0] == "panefold" ||
            w[0] == "foldclick" ||
            w[0] == "sashdrag" || w[0] == "columnwidth" || w[0] == "xshot" ||
            w[0] == "setcontext" || w[0] == "columntab" ||
            w[0] == "undo" || w[0] == "redo" ||
            w[0] == "narrowcolumn" || w[0] == "toolfloat" || w[0] == "floatstyle" || w[0] == "toolclip" ||
            w[0] == "importfile" || w[0] == "tooldock" || w[0] == "collapse" ||
            w[0] == "measure" || w[0] == "translate")
          return pbcTestCommand(s, w, outdir);
        //  "ptree <name>": the Properties list's highlighted entry beside
        //  the property panes that are shown, -> <name>.txt.
        if (w[0] == "ptree" && w.size() == 2) {
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          out << "mode " << p_panelMode << "\n"
              << "tree " << (p_index ? p_index->selected() : string("-"))
              << "\n";
          wxAuiPaneInfoArray &all = p_mgr.GetAllPanes();
          string shown;
          for (size_t k = 0; k < all.GetCount(); k++) {
            wxAuiPaneInfo &pi = all.Item(k);
            if (dynamic_cast<PropertyPanel*>(pi.window) && pi.IsShown())
              shown += (shown.empty() ? "" : ",") + pi.name.ToStdString();
          }
          out << "shown " << shown << "\n";
          //  A panel that opens in a window of its own (MO Diagram) covers
          //  the list on a small screen: a test clicking rows skips it.
          for (size_t k = 0; k < all.GetCount(); k++) {
            PropertyPanel *pp = dynamic_cast<PropertyPanel*>(all.Item(k).window);
            if (pp && pp->prefersFloating())
              out << "ownwindow " << all.Item(k).name.ToStdString() << "\n";
          }
          if (MoPanel *mo = dynamic_cast<MoPanel*>(p_mgr.GetPane("MOs").window))
            out << "mopanel " << mo->selectedSurface() << "\n";
          if (p_index) for (const auto& entry : p_index->listing())
            out << "entry " << entry << "\n";
          if (p_index) for (const auto& line : p_index->rowRects())
            out << line << "\n";
          return true;
        }
        //  "property <menu item>" / "list <entry>": a Properties menu choice
        //  (as GTK delivers a click on a check item) and a click on the
        //  Properties list, as in the Builder script.
        if ((w[0] == "property" || w[0] == "list") && w.size() >= 2) {
          string name = w[1];
          for (size_t k = 2; k < w.size(); k++) name += " " + w[k];
          if (w[0] == "list") {
            if (!p_index || !p_index->click(name))
              return s.fail("list: not in the Properties list: " + name);
            return true;
          }
          int id = p_propertyMenu->FindItem(name);
          if (id == wxNOT_FOUND)
            return s.fail("property: no Properties menu item " + name);
          const bool checkable = p_propertyMenu->FindItem(id)->IsCheckable();
          bool on = !checkable || !p_propertyMenu->IsChecked(id);
          if (checkable) p_propertyMenu->Check(id, on);
          wxCommandEvent ev(wxEVT_MENU, id);
          ev.SetInt(on ? 1 : 0);
          GetEventHandler()->ProcessEvent(ev);
          return true;
        }
        //  "modiagram <name> aufbau|aufbaupng 0|1": a one-atom calculation's aufbau
        //  view in drawing B (0) or A, energies to scale (1): what it draws
        //  -> <name>.txt, and for aufbaupng the picture -> <name>.png.
        //  "modiagram <name> exportsvg|exportpng <n>": the model diagram alone -> <name>.svg / <name>.png
        //  (n = the PNG scale, 1 to 4).
        //  "modiagram <name> zoom|zoomangle|zoomstate|zoompng <n>": the enlarged phase sketch (#370).
        //  "modiagram <name> tip|click|overlaps|links|status <n>": the diagram's text for molecular
        //  level <n> (the tooltip), or a click on orbital <n> (0-based ORBENG
        //  index); -> <name>.txt, with whether a surface was computed.
        //  "modiagram <name> export <path> [scale]": the model diagram alone to <path>
        //  (.svg, or .png at scale 1 to 4 times the window).
        if (w[0] == "modiagram" && w.size() >= 4 && w.size() <= 5 && w[2] == "export") {
          MoDiagramPanel *md = 0;
          set<PropertyPanel*> dp =
              PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
          for (set<PropertyPanel*>::iterator it = dp.begin();
               it != dp.end() && !md; ++it)
            md = dynamic_cast<MoDiagramPanel*>(*it);
          if (!md) return s.fail("modiagram: no MO diagram panel");
          md->ensureInitialized();
          const int scale = w.size() == 5 ? atoi(w[4].c_str()) : 1;
          if (!md->exportModel(w[3], scale))
            return s.fail("modiagram: no model diagram to export");
          std::ofstream(outdir + "/" + w[1] + ".txt") << "exported " << w[3] << "\n";
          return true;
        }
        if (w[0] == "modiagram" && w.size() == 4) {
          MoDiagramPanel *md = 0;
          set<PropertyPanel*> dp =
              PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
          for (set<PropertyPanel*>::iterator it = dp.begin();
               it != dp.end() && !md; ++it)
            md = dynamic_cast<MoDiagramPanel*>(*it);
          if (!md) return s.fail("modiagram: no MO diagram panel");
          md->ensureInitialized();
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          const int n = atoi(w[3].c_str());
          if (w[2] == "tip") {
            out << md->levelText(n) << "\n";
          } else if (w[2] == "ctip") {
            out << md->calcLevelText(n) << "\n";
          } else if (w[2] == "overlaps") {
            out << "overlaps " << md->centreOverlaps() << "\n";
          } else if (w[2] == "links") {
            out << md->linkGaps();
          } else if (w[2] == "core") {
            //  Show core orbitals on (1) or off (0), then the levels drawn below the break.
            md->setShowCore(n != 0);
            out << md->coreText();
          } else if (w[2] == "calcboxes") {
            out << md->calcBoxesText();
          } else if (w[2] == "hits") {
            out << md->hitsText();
          } else if (w[2] == "frontier") {
            out << md->frontierText() << "\n";
          } else if (w[2] == "zoom" || w[2] == "zoomangle" || w[2] == "zoomstate" ||
                     w[2] == "zoompng") {
            //  The enlarged phase sketch (#370): zoom n opens the n-th small sketch
            //  (-1 closes), zoomangle n turns it to n degrees and holds it,
            //  zoompng writes its picture to <name>.png; all answer with the state.
            const string what = w[2] == "zoom" ? (n < 0 ? "close" : "open")
                              : w[2] == "zoomangle" ? "angle" : w[2] == "zoompng" ? "png" : "state";
            out << md->sketchZoom(what, n, outdir + "/" + w[1] + ".png");
          } else if (w[2] == "corehits") {
            //  The core band's click targets: one per bar, with its tip.
            out << md->coreHitsText();
          } else if (w[2] == "exportsvg" || w[2] == "exportpng") {
            //  The model diagram alone to <name>.svg, or to <name>.png at n times the window.
            const bool svg = w[2] == "exportsvg";
            if (!md->exportModel(outdir + "/" + w[1] + (svg ? ".svg" : ".png"), n))
              return s.fail("modiagram: no model diagram to export");
            out << "exported " << (svg ? "svg" : "png") << "\n";
          } else if (w[2] == "coreshown") {
            //  Whether Show core orbitals is ticked, without changing it.
            out << "showcore " << (md->showCoreChecked() ? 1 : 0) << "\n";
          } else if (w[2] == "status") {
            out << "status " << md->statusText() << "\n";
          } else if (w[2] == "aufbau" || w[2] == "aufbaupng") {
            if (!md->atomView()) return s.fail("modiagram: " + md->aufbauFailure());
            md->setAufbauToScale(n != 0);
            if (w[2] == "aufbaupng" &&
                !md->exportAufbau(outdir + "/" + w[1] + ".png", n != 0, 900, 600))
              return s.fail("modiagram: the picture could not be saved");
            out << md->aufbauText();
          } else {
            md->orbitalClicked(n);
            SingleGrid *grid = getSG()->getCurrentGrid();
            out << "grid " << (grid && grid->fieldMax() > grid->fieldMin()
                               ? "yes" : "no") << "\n";
          }
          return true;
        }
        //  "modipick <name> <atom|-> [<bonded atom>]": choose the atom (and
        //  bond) in the MO diagram and press Compute, as clicked; the text
        //  under the diagram afterwards -> <name>.txt.
        if (w[0] == "modipick" && w.size() >= 3 && w.size() <= 4) {
          MoDiagramPanel *md = 0;
          set<PropertyPanel*> dp =
              PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
          for (set<PropertyPanel*>::iterator it = dp.begin();
               it != dp.end() && !md; ++it)
            md = dynamic_cast<MoDiagramPanel*>(*it);
          if (!md) return s.fail("modipick: no MO diagram panel");
          if (!md->computePick(w[2] == "-" ? string() : w[2],
                               w.size() == 4 ? w[3] : string()))
            return s.fail("modipick: no such atom or bond: " + w[2]);
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          out << md->noteText() << "\n";
          return true;
        }
        //  "modioptions 0|1": fold or unfold the controls under the diagram.
        if (w[0] == "modioptions" && w.size() == 2) {
          MoDiagramPanel *md = 0;
          set<PropertyPanel*> dp =
              PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
          for (set<PropertyPanel*>::iterator it = dp.begin();
               it != dp.end() && !md; ++it)
            md = dynamic_cast<MoDiagramPanel*>(*it);
          if (!md) return s.fail("modioptions: no MO diagram panel");
          md->setOptionsOpen(w[1] != "0");
          return true;
        }
        //  "moselect <number>" picks that row of the MOs table (of the
        //  localised table after "mofield Localised MO"); "gridfaces <name>"
        //  -> <name>.txt: the isovalue the faces were checked at, the grid
        //  edge lengths and the largest |field| on each of the six faces (#892),
        //  the points per axis and the compute time in ms (#1557), and the
        //  share of the integral of field^2 over the grid where |field| is at
        //  least that isovalue, with the integral itself in bohr^-3
        //  ("enclosed", "norm").  "mogridspacing <A>": the spacing of the
        //  next compute.  "mopreset 90|0.05": the Start at list.
        if ((w[0] == "moselect" || w[0] == "gridfaces" ||
             w[0] == "mogridspacing" || w[0] == "mopreset") && w.size() == 2) {
          MoPanel *mo = 0;
          set<PropertyPanel*> mp =
              PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
          for (set<PropertyPanel*>::iterator it = mp.begin();
               it != mp.end() && !mo; ++it)
            mo = dynamic_cast<MoPanel*>(*it);
          if (!mo) return s.fail(w[0] + ": no MO panel");
          if (w[0] == "moselect")
            return mo->selectRowForMo(atoi(w[1].c_str())) ||
                   s.fail("moselect: no MO " + w[1]);
          if (w[0] == "mopreset")
            return mo->chooseIsoPreset(w[1]) ||
                   s.fail("mopreset: 90 or 0.05, not " + w[1]);
          if (w[0] == "mogridspacing") {
            mo->setGridSpacing(atof(w[1].c_str()));
            return true;
          }
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          SingleGrid *grid = getSG() ? getSG()->getCurrentGrid() : 0;
          if (!grid || !grid->fieldData()) {
            out << "none\n";
            return true;
          }
          const int *dim = grid->dimensions();
          const float *f = grid->fieldData();
          double face[6] = {0, 0, 0, 0, 0, 0};
          const double iso = mo->facesCheckedIso();
          double sum2 = 0, inside2 = 0;
          for (int iz = 0; iz < dim[2]; iz++)
            for (int iy = 0; iy < dim[1]; iy++)
              for (int ix = 0; ix < dim[0]; ix++) {
                const double v = fabs(f[ix + (size_t)dim[0] *
                                        (iy + (size_t)dim[1] * iz)]);
                sum2 += v * v;
                if (v >= iso) inside2 += v * v;
                const int i[3] = {ix, iy, iz};
                for (int k = 0; k < 3; k++) {
                  if (i[k] == 0) face[2*k] = std::max(face[2*k], v);
                  if (i[k] == dim[k]-1) face[2*k+1] = std::max(face[2*k+1], v);
                }
              }
          out.precision(9);
          out << "iso " << mo->facesCheckedIso() << "\n";
          out << "edge";
          for (int k = 0; k < 3; k++)
            out << " " << fabs(grid->corner()[k] - grid->origin()[k]);
          out << "\nfaces";
          for (int k = 0; k < 6; k++) out << " " << face[k];
          out << "\ndim " << dim[0] << " " << dim[1] << " " << dim[2];
          out << "\nms " << mo->computeMs();
          double dv = 1.0;
          for (int k = 0; k < 3; k++)
            dv *= fabs(grid->corner()[k] - grid->origin()[k]) /
                  std::max(1, dim[k] - 1) / 0.52917724924;
          out << "\nenclosed " << (sum2 > 0 ? inside2 / sum2 : 0.0);
          out << "\nnorm " << sum2 * dv << "\n";
          return true;
        }
        //  "moclick <number>...": the cursor put on those rows of the MOs
        //  table, one after another without a pause, as clicks or arrow keys
        //  do.  "mowait running|progress|done": let the panel work until an
        //  orbital is being computed in the background, its progress bar is
        //  up, or nothing is left to draw.  "moshow 0|1": a click on the
        //  Show surface box.
        if ((w[0] == "moclick" || w[0] == "mowait" || w[0] == "moshow") &&
            w.size() >= 2) {
          MoPanel *mo = 0;
          for (PropertyPanel *p : PropertyPanel::getPanels(
                   p_calculation->getURL().toString(), "", this))
            if (!mo) mo = dynamic_cast<MoPanel*>(p);
          if (!mo) return s.fail(w[0] + ": no MO panel");
          if (w[0] == "moclick") {
            for (size_t k = 1; k < w.size(); k++)
              if (!mo->clickMo(atoi(w[k].c_str())))
                return s.fail("moclick: no MO " + w[k]);
            return true;
          }
          if (w[0] == "moshow") {
            wxCheckBox *box = mo->viewerToggle();
            if (!box) return s.fail("moshow: no Show surface box");
            box->SetValue(w[1] != "0");
            wxCommandEvent ev(wxEVT_CHECKBOX, box->GetId());
            ev.SetEventObject(box);
            ev.SetInt(w[1] != "0");
            box->GetEventHandler()->ProcessEvent(ev);
            return true;
          }
          wxStopWatch watch;
          while (w[1] == "running" ? !mo->drawRunning()
                 : w[1] == "progress" ? !mo->drawProgressShown()
                 : mo->drawBusy()) {
            if (watch.Time() > 120000) return s.fail("mowait: timed out");
            wxTheApp->Yield(true);
            wxMilliSleep(2);
          }
          return true;
        }
        //  "mofield <type>": the MO panel's field-type choice, as clicked.
        if (w[0] == "mofield" && w.size() >= 2) {
          string type = w[1];
          for (size_t k = 2; k < w.size(); k++) type += " " + w[k];
          MoPanel *mo = 0;
          set<PropertyPanel*> mp =
              PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
          for (set<PropertyPanel*>::iterator it = mp.begin();
               it != mp.end() && !mo; ++it)
            mo = dynamic_cast<MoPanel*>(*it);
          if (!mo) return s.fail("mofield: no MO panel");
          mo->ensureInitialized();
          if (!mo->selectFieldType(type))
            return s.fail("mofield: no field type " + type);
          return true;
        }
        //  "moiso <log10 isovalue>": the slider moved, as a drag does.
        if (w[0] == "moiso" && w.size() == 2) {
          MoPanel *mo = 0;
          set<PropertyPanel*> mp =
              PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
          for (set<PropertyPanel*>::iterator it = mp.begin();
               it != mp.end() && !mo; ++it)
            mo = dynamic_cast<MoPanel*>(*it);
          if (!mo) return s.fail("moiso: no MO panel");
          mo->setIsoLog(atof(w[1].c_str()));
          return true;
        }
        if ((w[0] != "mopanel" && w[0] != "motable" && w[0] != "mobar" &&
             w[0] != "mosurf") ||
            w.size() != 2)
          return s.fail("unknown command: " + w[0]);
        MoPanel *mo = 0;
        set<PropertyPanel*> panels =
            PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this);
        for (set<PropertyPanel*>::iterator it = panels.begin();
             it != panels.end() && !mo; ++it)
          mo = dynamic_cast<MoPanel*>(*it);
        if (!mo) return s.fail(w[0] + ": no MO panel");
        mo->ensureInitialized();
        //  "mobar <name>": the ESP colour bar as drawn -> <name>.txt.
        if (w[0] == "mobar") {
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          out << mo->espBarState();
          return true;
        }
        //  "mosurf <name>": drawn surface kind and node count -> <name>.txt.
        if (w[0] == "mosurf") {
          std::ofstream(outdir + "/" + w[1] + ".txt") << mo->surfaceState();
          return true;
        }
        //  "motable <name>": the MO table's selection and scroll state, and
        //  the alpha HOMO from the parsed occupations, -> <name>.txt.
        if (w[0] == "motable") {
          std::ofstream out(outdir + "/" + w[1] + ".txt");
          out << mo->tableState();
          PropVector *occ =
              dynamic_cast<PropVector*>(p_calculation->getProperty("ORBOCC"));
          if (occ) {
            int homo = 0;
            double sum = 0.0;
            for (int i = 0; i < occ->rows(); i++) {
              if (occ->value(i) > 0.0) homo = i + 1;
              sum += occ->value(i);
            }
            out << "occHomo " << homo << "\n" << "occElectrons " << sum << "\n";
          }
          return true;
        }
        return s.recordFrames(p_viewer, w[1], [mo]() {
          wxCommandEvent ev(wxEVT_BUTTON, MoGUI::ID_BUTTON_MO_COMPUTE);
          ev.SetEventObject(mo->FindWindow(MoGUI::ID_BUTTON_MO_COMPUTE));
          mo->GetEventHandler()->ProcessEvent(ev);
        });
}


/**
 * En/disable Builder-related Tools, Toolbars, etc based on readonly status
 * of current IPropCalculation.
 * Think of this function as setting the UI to look like the Builder (not
 * readonly) vs the Viewer (readonly).
 */
void Builder::updateReadOnly(const bool& loadPaneFlag)
{
  bool isReadOnly = this->isReadOnly();

  //  A viewed calculation has one structure, so the Open structures item
  //  has nothing to offer there (#1242).  The item is looked up by id
  //  everywhere, so it is taken out and put back, not hidden.
  {
    const int id = ID_TOOLMENU_ITEM + p_toolIndex[NAME_TOOL_CONTEXT];
    wxMenuItem *item = p_toolMenu->FindItem(id);
    if (isReadOnly && item) {
      p_mgr.GetPane(NAME_TOOL_CONTEXT).Show(false);
      p_toolMenu->Delete(id);
    } else if (!isReadOnly && !item) {
      p_toolMenu->InsertCheckItem(p_contextMenuPos, id, NAME_TOOL_CONTEXT);
    }
  }

  if (loadPaneFlag) {
    // before layouts are save/restored
    if (isReadOnly) {
      loadPaneLayout(NAME_LAYOUT_READONLY);
    } else { // !isReadOnly
      loadPaneLayout(NAME_LAYOUT_DEFAULT);
    }
  }

  // We've finished with the layout, now on to other ReadOnly things.

  // Iterate through all menu items looking for disabled ones
  // If we end up disabling all menu items for a given menu,
  // the top level menu item is also disabled
  wxMenuBar *menuBar = GetMenuBar();
  int menuCount = menuBar->GetMenuCount();
  for (int menuIdx = 0; menuIdx < menuCount; ++menuIdx) {
    bool allDisabled = true;
    wxMenu *menu = menuBar->GetMenu(menuIdx);
    wxMenuItemList &items = menu->GetMenuItems();
    wxMenuItemList::iterator itemIter;
    for (itemIter = items.begin(); itemIter != items.end(); ++itemIter) {
      wxMenuItem *item = *itemIter;
      if (p_readOnlyDisabledIds.find(item->GetId())
              != p_readOnlyDisabledIds.end()) {
        item->Enable(!isReadOnly);
      } else if (item->GetId() > 0) {
        allDisabled = false;
      }
    }
    if (allDisabled) {
      menuBar->EnableTop(menuIdx, !isReadOnly);
    }
  }
  // These two are in the submenu File > Add Structure, which the loop skips.
  for (int id : { (int)ID_IMPORT, (int)ID_IMPORT_DATABASE })
    if (wxMenuItem *item = menuBar->FindItem(id)) item->Enable(!isReadOnly);
  // Iterate through all toolbars looking for disabled ones
  // There is no way to determine if an all toolbar children were disabled 
  vector<wxToolBar*>::iterator toolbarIter;
  for (toolbarIter = p_toolbars.begin();
       toolbarIter != p_toolbars.end();
       ++toolbarIter) {
    wxToolBar *toolbar = *toolbarIter;
    set<int>::const_iterator idIter;
    for (idIter = p_readOnlyDisabledIds.begin();
         idIter != p_readOnlyDisabledIds.end();
         ++idIter)
    {
      toolbar->EnableTool(*idIter, !isReadOnly);
    }
  }

  // if in a mode that is not supported in Viewer mode, change to select mode
  if (isReadOnly &&
          (p_currentMode > ID_MODE_ZOOM || p_currentMode < ID_MODE_SELECT)) {
    setMode(ID_MODE_SELECT);
  }

  // Restore tool menu status based on layout info
  for (int i=0; i<p_toolCount; ++i) {
    wxString label = p_toolNames[i];
    if (p_toolMenu->FindItem(ID_TOOLMENU_ITEM+i))
      p_toolMenu->Check(ID_TOOLMENU_ITEM+i, p_mgr.GetPane(label).IsShown());
  }
  // Restore toolbar menu status based on layout info
  for (int i = 0; i < p_toolbarCount; ++i) {
    wxString label = p_toolbarMenu->GetLabel(ID_TOOLBARMENU_ITEM+i);
    p_toolbarMenu->Check(ID_TOOLBARMENU_ITEM+i,
                         p_mgr.GetPane(label).IsShown());
  }

  // The title (and a tab's caption) names the tool that was started: a
  // Builder on a run calculation stays "Builder", the Viewer on an editable
  // one stays "Viewer", so two tabs never carry the same name (#1106, #1088).
  const bool viewerApp = getenv("ECCE_INVOKE_VIEWER")
      || (p_msgs && p_msgs->getMyName() == CALCVIEWER);
  wxString title = viewerApp ? "ECCE Viewer" : "ECCE Builder";
  wxString menu_help = "on Builder\tCtrl+h";
  if (isReadOnly || viewerApp) {
    menu_help = "on Viewer\tCtrl+h";
  }
  wxMenuItem * help_menu_item = GetMenuBar()->FindItem(wxID_HELP);
  if (help_menu_item) help_menu_item->SetItemLabel(menu_help);
  SetTitle(title);
  
  updatePanes();
}


/**
 * Notify other tools of the builder selection.  Only the first 4
 * selected atoms are broadcast since we have not identified a need
 * to notify tools of full selection.
 */
void Builder::notifySubject() const
{
   JMSMessage *msg = newMessage();
   msg->addProperty("url",getContext());
   publish("ecce_url_subject",*msg);
   delete msg;
}





/** 
 * Translate viewer pick point to screen position for mapping popups.
 * viewer y is at lower left.  widgets start at upper left.
 * The y is off by a little - not sure why; don't care at the moment.
 */
void Builder::viewPosToScreenPos(int& x, int& y)
{
    wxSize size = p_viewer->GetSize();
    y = size.GetHeight() - y;
    // The pick coordinates belong to the viewer's own window, which is on
    // screen even while this hidden frame is a tab; the frame's origin is not.
    p_viewer->ClientToScreen(&x,  &y);
}


/**
 * Popup a dialog to prompt for a new length the move atoms.
 */
void Builder::lengthPopup(int x, int y, AtomMeasureDist *dist)
{
   viewPosToScreenPos(x, y);
   float startValue = dist->getDistance();
   if (getenv("ECCE_BUILDER_SCRIPT")) {   // test hook: no modal prompt
      fprintf(stderr, "BUILDER: measure popup distance %.3f\n", startValue);
      return;
   }
   float newValue = startValue;
   wxPoint pos(x,y);
   WxMeasurePrompt txt(this, WxMeasurePrompt::DISTANCE, startValue, wxOK|wxCANCEL, pos);
   txt.ShowModal();
   newValue = txt.GetValue();
   if (startValue != newValue) {

      Fragment *frag = getSG()->getFragment();
      int atom1 = frag->atomIndex(*(dist->atom1()));
      int atom2 = frag->atomIndex(*(dist->atom2()));

      Command *cmd = new LengthEditCmd("Edit Bond Length", getSG());
      cmd->getParameter("length")->setDouble(newValue);
      cmd->getParameter("atom1")->setInteger(atom1);
      cmd->getParameter("atom2")->setInteger(atom2);
      cmd->getParameter("all")->setBoolean(txt.isToggleSet());
      execute(cmd);
   }
}


/**
 * Popup a dialog to prompt for a new angle and the move atoms.
 */
void Builder::anglePopup(int x, int y, AtomMeasureAngle *angle)
{
   viewPosToScreenPos(x, y);
   float startValue = angle->getAngle();
   if (getenv("ECCE_BUILDER_SCRIPT")) {   // test hook: no modal prompt
      fprintf(stderr, "BUILDER: measure popup angle %.3f\n", startValue);
      return;
   }
   float newValue = startValue;
   wxPoint pos(x,y);
   WxMeasurePrompt txt(this, WxMeasurePrompt::ANGLE, startValue, wxOK|wxCANCEL, pos);
   txt.ShowModal();
   newValue = txt.GetValue();
   if (startValue != newValue) {

      Fragment *frag = getSG()->getFragment();
      int atom1 = frag->atomIndex(*(angle->atom1()));
      int atom2 = frag->atomIndex(*(angle->atom2()));
      int atom3 = frag->atomIndex(*(angle->atom3()));

      Command *cmd = new AngleEditCmd("Edit Angle", getSG());
      cmd->getParameter("angle")->setDouble(newValue);
      cmd->getParameter("atom1")->setInteger(atom1);
      cmd->getParameter("atom2")->setInteger(atom2);
      cmd->getParameter("atom3")->setInteger(atom3);
      cmd->getParameter("all")->setBoolean(txt.isToggleSet());
      execute(cmd);
   }
}


void Builder::torsionPopup(int x, int y, AtomMeasureTorsion *torsion)
{
   viewPosToScreenPos(x, y);
   float startValue = torsion->getTorsion();
   if (getenv("ECCE_BUILDER_SCRIPT")) {   // test hook: no modal prompt
      fprintf(stderr, "BUILDER: measure popup torsion %.3f\n", startValue);
      return;
   }
   float newValue = startValue;
   wxPoint pos(x,y);
   WxMeasurePrompt txt(this, WxMeasurePrompt::TORSION, startValue, wxOK|wxCANCEL, pos);
   txt.ShowModal();
   newValue = txt.GetValue();
   if (startValue != newValue) {

      Fragment *frag = getSG()->getFragment();
      int atom1 = frag->atomIndex(*(torsion->atom1()));
      int atom2 = frag->atomIndex(*(torsion->atom2()));
      int atom3 = frag->atomIndex(*(torsion->atom3()));
      int atom4 = frag->atomIndex(*(torsion->atom4()));

      Command *cmd = new TorsionEditCmd("Edit Torsion", getSG());
      cmd->getParameter("torsion")->setDouble(newValue);
      cmd->getParameter("atom1")->setInteger(atom1);
      cmd->getParameter("atom2")->setInteger(atom2);
      cmd->getParameter("atom3")->setInteger(atom3);
      cmd->getParameter("atom4")->setInteger(atom4);
      cmd->getParameter("all")->setBoolean(txt.isToggleSet());
      execute(cmd);
   }
}


//  A docked pane's width floor, derived from its own content rather than
//  a flat constant. wxAUI's LayoutAll() raises a dock's width to the
//  largest shown pane's min_size.x, so giving every pane an honest
//  content-based MinSize().x is enough to widen the whole right-hand
//  dock to fit whichever pane needs the most room (reported live: the
//  Build tool pane's element grid clipped against the dock). Used
//  uniformly by addToolPanel(), addPropertyPanel() and loadPaneLayout()
//  (the last one because a saved wxbuilder.ini layout
//  from an older build carries whatever flat minimum was in force when it
//  was saved, and LoadPaneInfo()/SafeSet() would otherwise silently
//  reimpose that stale value over whatever was just computed here).
//
//  PANE_WIDTH_MIN is the same "unpainted GTK3 panel reports ~0" floor
//  described beside PANEL_HEIGHT_MIN below -- a degenerate answer is not
//  evidence the panel wants to be that narrow. PANE_WIDTH_MAX caps the
//  other end: one unusually wide pane (a wide table, a long combo row)
//  must not let the dock swallow the 3-D viewer -- above the cap the pane
//  is resizable/scrolls internally rather than widening the shared dock.
static const int PANE_WIDTH_MIN = 200;
static const int PANE_WIDTH_MAX = 600;

static wxWindow *toolScroller(wxWindow *window);

//  A tool panel's controls live in its ecceToolScroll window, whose
//  vertical scroll bar takes width of its own; the sizer's minimum is
//  re-read here because the controls change after the panel is added
//  (element buttons, pickers).
static int scrolledNeed(wxWindow *window)
{
  wxWindow *scroll = toolScroller(window);
  if (!scroll || !scroll->GetSizer()) {
    return 0;
  }
  //  Always reserved: the bar appears when the pane is short, and GTK
  //  overlay-scrollbar themes report a metric smaller than the bar drawn.
  const int bar = std::max(wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, window),
                           20);
  const int need = scroll->GetSizer()->GetMinSize().x + bar;
  scroll->SetMinSize(wxSize(need, 1));
  window->SetMinSize(wxSize(need, -1));
  return need;
}

static int contentMinWidth(wxWindow *window)
{
  if (!window) {
    return PANE_WIDTH_MIN;
  }
  const int scrolled = scrolledNeed(window);
  if (scrolled > 0) {
    return std::min(std::max(scrolled, PANE_WIDTH_MIN), PANE_WIDTH_MAX);
  }
  // Lay out first -- GetMinSize()/GetBestSize() on a panel with a sizer
  // needs the sizer to have seen its children, and these can be called
  // before the panel has ever been shown.
  window->Layout();
  int w = window->GetMinSize().x;
  if (w <= 0) {
    w = window->GetBestSize().x;
  }
  if (w < PANE_WIDTH_MIN) {
    w = PANE_WIDTH_MIN;
  }
  if (w > PANE_WIDTH_MAX) {
    w = PANE_WIDTH_MAX;
  }
  return w;
}


//  A fixed pane cannot be resized by the user, so its height is what its
//  sizer needs in the current font.  A degenerate answer from a panel
//  not yet laid out falls back to the old flat 150.
static const char TOOL_SCROLL_NAME[] = "ecceToolScroll";

static wxWindow *toolScroller(wxWindow *window)
{
  if (!window) return 0;
  for (wxWindow *child : window->GetChildren()) {
    if (child->GetName() == TOOL_SCROLL_NAME) return child;
  }
  return 0;
}

//  Moves a tool panel's controls into a vertically scrolled window of its
//  own, so that its window has no height floor: a column too short for
//  every open pane can then shrink it (fitToolColumn) and it scrolls.
//  Without that, wxGTK keeps a window at least its min size and the pane
//  AUI could not fit was drawn where it was created, over the viewer.
static void scrollToolContent(wxWindow *panel)
{
  wxSizer *content = panel->GetSizer();
  if (!content || toolScroller(panel)) return;
  panel->Layout();
  const wxSize need = content->GetMinSize();
  wxScrolledWindow *scroll = new wxScrolledWindow(
      panel, wxID_ANY, wxDefaultPosition, panel->GetClientSize(),
      wxVSCROLL | wxTAB_TRAVERSAL | wxNO_BORDER, TOOL_SCROLL_NAME);
  std::vector<wxWindow*> kids(panel->GetChildren().begin(),
                              panel->GetChildren().end());
  for (wxWindow *child : kids) {
    if (child != scroll && !child->IsTopLevel()) child->Reparent(scroll);
  }
  panel->SetSizer(0, false);
  scroll->SetSizer(content);
  scroll->SetScrollRate(0, 10);
  scroll->SetMinSize(wxSize(need.x, 1));
  wxBoxSizer *outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(scroll, 1, wxEXPAND);
  panel->SetSizer(outer);
  panel->SetMinSize(wxSize(need.x, -1));
}

static int contentFixedHeight(wxWindow *window)
{
  wxWindow *scroll = toolScroller(window);
  wxSizer *sizer = scroll ? scroll->GetSizer()
                          : window ? window->GetSizer() : 0;
  if (!sizer) {
    return FIXED_PANE_HEIGHT_FALLBACK;
  }
  int h = sizer->GetMinSize().y;
  return h < FIXED_PANE_HEIGHT_FALLBACK ? FIXED_PANE_HEIGHT_FALLBACK : h;
}


//  ECCE_DEBUG_PANEL_SIZE=1 also prints one [PANESIZE] line per currently
//  shown docked pane, once the frame's layout has actually settled --
//  this is how an affected applet is identified by data rather than by
//  eye. CLIPPED means wxAUI gave the pane less width than its own content
//  asked for.
static void debugPrintPaneSizes(wxAuiManager &mgr)
{
  if (!getenv("ECCE_DEBUG_PANEL_SIZE")) {
    return;
  }
  wxAuiPaneInfoArray &panes = mgr.GetAllPanes();
  for (size_t i = 0, count = panes.GetCount(); i < count; ++i) {
    wxAuiPaneInfo &pane = panes.Item(i);
    if (!pane.IsShown() || !pane.window) {
      continue;
    }
    const wxSize best = pane.window->GetBestSize();
    const bool clipped = pane.rect.width > 0 && pane.rect.width < best.x;
    printf("[PANESIZE] %-28s content=%dx%d min=%d actual=%dx%d%s\n",
           (const char*)pane.name.mb_str(), best.x, best.y, pane.min_size.x,
           pane.rect.width, pane.rect.height,
           clipped ? " CLIPPED" : "");
    fflush(stdout);
  }
}


//  The column is never narrower than its widest docked pane needs.  A
//  width saved by an earlier session, or one dragged narrow, is raised to
//  this; returns the floor.
int Builder::columnMinWidth()
{
  int floor = 0;
  wxAuiPaneInfoArray &panes = p_mgr.GetAllPanes();
  for (size_t i = 0; i < panes.GetCount(); ++i) {
    wxAuiPaneInfo &pane = panes.Item(i);
    //  A floating pane's frame is as wide as its own content needs.
    if (pane.IsShown() && pane.IsFloating() && pane.window &&
        toolScroller(pane.window)) {
      const int w = contentMinWidth(pane.window);
      pane.MinSize(wxSize(w, pane.min_size.y));
      const wxSize chrome = pane.frame
          ? pane.frame->GetSize() - pane.frame->GetClientSize() : wxSize(0, 0);
      if (pane.floating_size.x < w + chrome.x)
        pane.floating_size.x = w + chrome.x;
      if (pane.frame && pane.frame->GetClientSize().x < w)
        pane.frame->SetClientSize(w, pane.frame->GetClientSize().y);
      continue;
    }
    if (!pane.IsShown() || pane.IsFloating() || pane.IsToolbar() ||
        !pane.window || pane.dock_direction != wxAUI_DOCK_RIGHT ||
        pane.dock_layer < 1 || !toolScroller(pane.window)) {
      continue;
    }
    const int w = contentMinWidth(pane.window);
    pane.MinSize(wxSize(w, pane.min_size.y));
    floor = std::max(floor, w);
  }
  if (floor <= 0) return 0;
  for (size_t i = 0; i < panes.GetCount(); ++i) {
    wxAuiPaneInfo &pane = panes.Item(i);
    if (!pane.IsShown() || pane.IsFloating() || pane.IsToolbar() ||
        !pane.window || pane.dock_direction != wxAUI_DOCK_RIGHT ||
        pane.dock_layer < 1 || pane.name == NAME_COLUMN_TOGGLE) {
      continue;
    }
    if (pane.min_size.x < floor) pane.MinSize(wxSize(floor, pane.min_size.y));
    if (pane.best_size.x < floor) pane.BestSize(wxSize(floor, pane.best_size.y));
    if (pane.rect.width > 0 && pane.rect.width < floor) pane.rect.width = floor;
  }
  return floor;
}


void Builder::addToolPanel(wxWindow *panel, const string& name,
                           const bool& readOnlyDisabled,
                           const bool& alwaysFixed)
{
  wxAuiPaneInfo pinfo;
  pinfo.Name(name).Caption(name).Show(false).CaptionVisible(true)
          .Right().Position(p_toolCount).Fixed().PinButton(true);
  int minWidth = contentMinWidth(panel);
  if (alwaysFixed) {
    pinfo.MaximizeButton(false);
    //  Resizable, at a share of the column too small to take surplus, so a
    //  neighbour's sash can move past it; it keeps its content height as a
    //  floor.  A fixed pane here stopped Build's sash at its edge (#293);
    //  AUI gives a fixed pane no sash of its own.
    pinfo.Resizable(true);
    pinfo.dock_proportion = 1;
    if (name != NAME_TOOL_CONTEXT) {
      p_contentFloored.insert(panel);
    }
    //  The context pane is a list that scrolls: about three rows, see
    //  updateContextPane().
    int height = name == NAME_TOOL_CONTEXT
        ? static_cast<ContextPanel*>(panel)->preferredHeight()
        : contentFixedHeight(panel);
    pinfo.MinSize(wxSize(minWidth, height));
  } else {
    pinfo.Resizable(true).MaximizeButton(true);
    // A resizable pane is only actually recoverable if there's a resize
    // grip left to grab -- some panels' content reports a near-zero best
    // size (before it's ever been painted/populated), which without a
    // floor lets the pane collapse to the point where docked it's
    // invisible and floating there's no border left to drag back up.
    // Reported live: Atom Table and Log (both already alwaysFixed=false
    // before this session) collapsing the same way as the newly-
    // resizable panels, confirming this is a pane-level floor problem,
    // not something specific to any one panel's own layout.
    pinfo.MinSize(wxSize(minWidth, 150));
  }

  //  Lists, tables and the Periodic Builder scroll by themselves.
  if (name != NAME_TOOL_CONTEXT && name != NAME_TOOL_ATOM_TABLE &&
      name != NAME_TOOL_RESIDUE_TABLE && name != NAME_TOOL_PBC) {
    scrollToolContent(panel);
  }
  p_paneFloor[panel] = pinfo.min_size.y;

  // NOTE: the OptionsButton() caption button (ewxAUI addition) has no
  // stock wx3.2 wxAuiPaneInfo equivalent and is dropped here - see
  // EwxAuiCompat.H.

  p_mgr.AddPane(panel, pinfo);

  WxVizTool * vizTool = dynamic_cast<WxVizTool *>(panel);
  if (vizTool)
    vizTool->connectToolKitFW(this);

  p_toolIndex[name] = p_toolCount;
  p_toolNames.push_back(name);
  if (name == NAME_TOOL_CONTEXT) p_contextMenuPos = p_toolMenu->GetMenuItemCount();
  if (name != NAME_TOOL_LOG) {
    p_structureNames.insert(name);
  }
  p_toolMenu->AppendCheckItem(ID_TOOLMENU_ITEM+p_toolCount, name, "");
  if (readOnlyDisabled) {
    p_readOnlyDisabledIds.insert(ID_TOOLMENU_ITEM+p_toolCount);
  }
  ++p_toolCount;
}


void Builder::addToolBar(wxToolBar * toolbar, const string& name)
{
  toolbar->Realize();
  ewxBitmap::logDpi(("viewer toolbar " + name).c_str(), toolbar);
  
  wxAuiPaneInfo pinfo;
  pinfo.Name(name).Caption(name).ToolbarPane().Top().Position(p_toolbarCount).
          LeftDockable(false).RightDockable(false);
  p_mgr.AddPane(toolbar, pinfo);

  p_toolbarMenu->AppendCheckItem(ID_TOOLBARMENU_ITEM+p_toolbarCount, name, "");
  ++p_toolbarCount;

  p_toolbars.push_back(toolbar);
}


//  Escape hatch for the content-based property-pane heights below.  Set
//  ECCE_UNIFORM_PANEL_HEIGHT=1 to put every pane back on one fixed
//  height, as it was before #112 -- the same pattern as
//  ECCE_GATEWAY_WINDOW, and for the same reason: a display-server-
//  dependent UI change is worth being able to rule out without a
//  rebuild.
static bool uniformPanelHeight()
{
  static int uniform = -1;
  if (uniform < 0) {
    const char *v = getenv("ECCE_UNIFORM_PANEL_HEIGHT");
    uniform = (v != 0 && *v != '\0' && *v != '0') ? 1 : 0;
  }
  return uniform == 1;
}


void Builder::addPropertyPanel(PropertyPanel *panel, const string& name)
{
  PanelBuildGuard buildGuard(p_panelBuildDepth);  // see OnChildFocus (#111)
  // Don't add this panel if it is already being managed
  wxAuiPaneInfo &pinfo = p_mgr.GetPane(panel);
  if (pinfo.IsOk()) {
    //  Deliberately does NOT Show() it.  This used to, which undid the
    //  defaultShownPanels choice below every time the function ran
    //  again -- and it runs again on every property the calculation
    //  gains.  Leave a calculation open while its job finishes and each
    //  arriving property re-showed every panel already created, so the
    //  viewer ended up covered in overlays; reopening the same
    //  calculation afterwards showed only the default three, because
    //  then the panels were being created rather than re-visited.  That
    //  is exactly the reported difference (#111).
    //
    //  Nothing needs a forced show here.  This function's job is to make
    //  sure the panel exists and has a Property-menu entry; the user
    //  showing or hiding one goes through OnPropertyMenuClick(), which
    //  sets the pane's visibility itself, and the layout-cache path at
    //  the other caller restores saved visibility with LoadPaneInfo()
    //  immediately afterwards.  Leaving it alone is what lets a panel
    //  the user closed stay closed.
  } else {
    wxAuiPaneInfo info = wxAuiPaneInfo();
    info.DefaultPane();
    info.Name(name).Caption(name).CaptionVisible(true).
            PinButton(true).Left().Layer(2).Resizable(true);

    //  A panel too wide for the dock opens floating instead.  It is
    //  still an ordinary AUI pane and can be docked by hand; only where
    //  it starts differs, so it rejoins the common path below rather
    //  than returning -- an early return here would skip the Properties
    //  menu entry and leave the panel unreachable once closed.
    const bool floating = panel->prefersFloating();
    if (floating) {
      //  A student laptop is often 1366x768: a window larger than the
      //  work area opens with its resize corner off-screen (#1578).
      wxSize want = panel->preferredFloatingSize();
      int d = wxDisplay::GetFromWindow(this);
      wxRect area = wxDisplay(d == wxNOT_FOUND ? 0 : d).GetClientArea();
      want.x = std::max(400, std::min(want.x, area.width * 9 / 10));
      want.y = std::max(300, std::min(want.y, area.height * 9 / 10));
      info.Float().FloatingSize(want).MinSize(wxSize(400, 300));
    }
    if (!floating) {
    // Height from the panel's own content, not one number for all of
    // them.  A scalar readout (point group, total energy) wants a couple
    // of lines, a mode table wants height, a spectrum wants width, and
    // giving every pane the same 150px made the small ones mostly empty
    // and the large ones cramped (#112).
    //
    // WHY THE FLOOR AND THE FALLBACK ARE NOT OPTIONAL. The flat 150 was
    // not arbitrary: on GTK3 -- and on Wayland especially -- a panel that
    // has never been painted reports a best size of zero or near-zero,
    // and several of these build their grid or plot after construction,
    // so they do exactly that here. Trusting GetBestSize() unguarded
    // brings back panes with no height at all. So a degenerate answer is
    // rejected outright and falls back to the old constant, and even a
    // plausible one is clamped: a resizable pane is only recoverable if
    // a resize grip survives being collapsed (the same reason
    // addToolPanel() sets a floor).
    //
    // ECCE_UNIFORM_PANEL_HEIGHT=1 restores the old behaviour for a
    // session, so this needs no rebuild to rule in or out if a display
    // server disagrees.
    static const int PANEL_HEIGHT_FALLBACK = 150;  // the old flat value
    static const int PANEL_HEIGHT_MIN      = 80;   // still leaves a grip
    static const int PANEL_HEIGHT_MAX      = 600;  // no pane eats the dock
    static const int PANEL_HEIGHT_PADDING  = 12;

    int paneHeight = PANEL_HEIGHT_FALLBACK;
    if (!uniformPanelHeight()) {
      // Lay out first. GetBestSize() on a panel with a sizer is the
      // sizer's CalcMin(), which needs no paint -- but it does need the
      // sizer to have seen its children, and these panels are measured
      // here before they have ever been shown.
      panel->Layout();
      const wxSize best = panel->GetBestSize();
      if (best.y > PANEL_HEIGHT_MIN) {
        paneHeight = best.y + PANEL_HEIGHT_PADDING;
        if (paneHeight > PANEL_HEIGHT_MAX) {
          paneHeight = PANEL_HEIGHT_MAX;
        }
      }
      // else: zero, negative or implausibly small -- an unpainted or
      // not-yet-populated panel, NOT a panel that genuinely wants to be
      // tiny. Keep the constant.
    }
    //  HOW AUI ACTUALLY SIZES A DOCKED PANE.  Measured, because two
    //  attempts at this were wrong: BestSize and MaxSize are BOTH IGNORED
    //  for panes docked together.  A test harness asking for 90, 200 and
    //  600 with matching MaxSize got back 244, 244, 245 -- an equal split,
    //  which is exactly the reported symptom of a four-line Energies panel
    //  as tall as a mode table.
    //
    //  What AUI does use is dock_proportion: the same three panes with
    //  dock_proportion set to 90, 200 and 600 came back 80, 153 and 500.
    //  MinSize is honoured as a floor -- the smallest landed exactly on
    //  its 80 -- so the pair together give a panel its share of the dock
    //  in proportion to what its content needs, never below the floor.
    //
    //  Proportional rather than absolute, so a taller dock scales all of
    //  them up; a short readout still gets a small share of it instead of
    //  an equal one, which is the point.
    //  The floor's WIDTH comes from the panel, not a constant -- see
    //  contentMinWidth() above, shared with addToolPanel() and
    //  loadPaneLayout(). A hardcoded 200 lets the dock shrink a pane
    //  below what its own content needs, and the controls at the end of
    //  a horizontal row are simply clipped -- reported as the vibration
    //  panel's stop-animation button "not showing, or too narrow", with
    //  the play button beside it visible.  createPropertyPanel() already
    //  gives every property panel SetMinSize(400, -1); honour it.
    int paneMinWidth = contentMinWidth(panel);
    info.MinSize(wxSize(paneMinWidth,
                        std::max(PANEL_HEIGHT_MIN, panel->minimumHeight())));
    info.BestSize(wxSize(paneMinWidth, paneHeight));
    info.dock_proportion = paneHeight;
    //  AUI floors a docked pane at its window's minimum; see
    //  PropertyPanel::setPaneMinHeight().
    panel->setPaneMinHeight(info.min_size.y);
    p_baseProportion[panel] = paneHeight;

    // ECCE_DEBUG_PANEL_SIZE=1 prints what each panel asked for and what
    // it got, so a pane that comes out wrong can be attributed to the
    // panel's own best size rather than guessed at -- the same reason
    // ECCE_DEBUG_GEOMTRACE exists.
    if (getenv("ECCE_DEBUG_PANEL_SIZE")) {
      const wxSize best = panel->GetBestSize();
      printf("[PANELSIZE] %-28s best=%dx%d -> pane height %d%s\n",
             name.c_str(), best.x, best.y, paneHeight,
             (paneHeight == PANEL_HEIGHT_FALLBACK && !uniformPanelHeight())
               ? "  (fallback: best size not usable)" : "");
      fflush(stdout);
    }
    // Only this small default subset is shown for a freshly opened
    // calculation -- previously every single relevant panel was
    // force-opened at once (updatePropertyMenus() creates a panel for
    // every property the calculation has data for), which made the
    // whole property area unusable both from being crowded and from
    // each individual panel getting too little space to lay out
    // properly. Everything else still gets created here (so it has a
    // Property-menu entry, via AppendCheckItem() below, and is one click
    // away), just not shown by default. Decided here rather than by the
    // caller showing/hiding afterward, so the menu checkbox's initial
    // Check(pinfo.IsShown()) state below is correct from the start.
    // Was .Fixed() with no way to override -- every property panel
    // (Energies, Geometry Trace, MOs, ...) was permanently locked at
    // whatever size it happened to get on first show, both docked (no
    // way to make it taller) and floating (dragged out, it could
    // collapse to a tiny unresizable box). Same root cause/fix as the
    // Build tool panel elsewhere in this file.
    // NOTE: the TakeFocusButton()/AddFocusButton()/OptionsButton() caption
    // buttons (ewxAUI additions) have no stock wx3.2 wxAuiPaneInfo
    // equivalent and are dropped here - see EwxAuiCompat.H.
    }

    //  Outside the docked branch, because it applies to both.  It was
    //  inside, so a floating panel never had its visibility set and
    //  inherited wxAuiPaneInfo's default of SHOWN -- which is why the
    //  MO Diagram opened by itself on every calculation that had
    //  orbital energies.
    static const set<string> defaultShown = {
      "Calculation Summary", "Energies"
    };
    bool show = defaultShown.find(name) != defaultShown.end();
    if (p_panelMode == PANELS_DETAIL) {
      show = false;                     // ensureDetail() picks the one
    } else if (p_panelMode == PANELS_ACCORDION && !floating) {
      show = true;                      // all of them, as caption bars
    }
    info.Show(show);

    info.Position(p_propertyMenu->GetMenuItemCount());
    if (!floating) {
      const int order = PropertyPanelFactory::getPropertyPanelFactory()
                          .indexOf(name);
      if (isColumnMode()) {
        info.Right().Layer(1).Row(0).Position(2 + (order < 0 ? 500 : order));
        info.PinButton(true);
        if (p_panelMode == PANELS_DETAIL) {
          info.dock_proportion = detailProportion();
        }
      }
    }
    p_mgr.AddPane(panel, info);
  }

  // add to property menu and Check its item -- re-fetch from the manager
  // rather than reusing `pinfo`: when the pane didn't exist yet, `pinfo`
  // above was bound to wxAuiManager's not-found sentinel
  // (wxAuiNullPaneInfo), whose IsShown() defaults to true (state==0, no
  // optionHidden flag) regardless of what Show() was just called with on
  // the separate `info` object passed to AddPane() -- AddPane() copies
  // `info` into its own internal entry, it doesn't mutate the sentinel
  // `pinfo` still refers to. That made every property-menu item show as
  // checked/selected on open, even for panels deliberately left hidden by
  // the defaultShownPanels logic above.
  wxAuiPaneInfo &added = p_mgr.GetPane(panel);
  // An item the menu offered before the panel existed is reused: removing
  // it would let the next item take an id still in use.
  const int offered = name == "Isotope Pattern"
      ? p_propertyMenu->FindItem(name) : wxNOT_FOUND;
  if (offered != wxNOT_FOUND)
    p_propertyMenu->Check(offered, added.IsShown());
  else
    p_propertyMenu->AppendCheckItem(
            ID_PROPERTY_MENU_BASE+p_propertyMenu->GetMenuItemCount(),
            name, "")->Check(added.IsShown());
  if (MoPanel *mo = dynamic_cast<MoPanel*>(panel)) rebuildSurfacesMenu(mo);
}


//  The Surfaces item follows the MOs item and exists only when the
//  calculation has a density, which the orbital point decides; rebuilt
//  whenever that changes.
void Builder::rebuildSurfacesMenu(MoPanel *mo)
{
  int mosPos = wxNOT_FOUND;
  for (int i = (int)p_propertyMenu->GetMenuItemCount() - 1; i >= 0; --i) {
    wxMenuItem *item = p_propertyMenu->FindItemByPosition(i);
    if (item->GetItemLabelText() == "Surfaces")
      p_propertyMenu->Destroy(item);
  }
  for (size_t i = 0; i < p_propertyMenu->GetMenuItemCount(); ++i)
    if (p_propertyMenu->FindItemByPosition(i)->GetItemLabelText() == "MOs")
      mosPos = (int)i;
  if (mo->surfaceEntries().empty() || mosPos == wxNOT_FOUND) return;
  p_propertyMenu->Insert(mosPos + 1, ID_SURFACE_MENU_BASE, "Surfaces",
                         "Molecular surface, density, spin density, ESP, ELF, LOL and NCI surfaces");
}


//  The pane keeps its name (lookups use it); only the title changes.
void Builder::setPaneCaption(wxWindow *win, const wxString& caption)
{
  wxAuiPaneInfo &pane = p_mgr.GetPane(win);
  if (!pane.IsOk()) return;
  pane.Caption(caption);
  p_mgr.Update();
}


void Builder::surfacesChanged()
{
  if (MoPanel *mo = dynamic_cast<MoPanel*>(p_mgr.GetPane("MOs").window))
    rebuildSurfacesMenu(mo);
  updatePropertyIndex();
}



Builder *Builder::containing(const wxWindow *w)
{
  //  A floating pane's frame has the managed window (the page) as parent.
  for (; w; w = w->GetParent()) {
    if (Builder *b = dynamic_cast<Builder*>(const_cast<wxWindow*>(w))) return b;
    if (wxTopLevelWindow *tool = ToolTabs::pageTool(w))
      return dynamic_cast<Builder*>(tool);
  }
  return 0;
}


//  Show a property panel as a click on its Properties menu entry does: the
//  pane shown, made the detail or accordion panel, and its menu entry
//  checked.  testSize: the ECCE_OPEN_PANEL_SIZE hook for a floating pane.
bool Builder::openPropertyPanel(const wxString& name, bool testSize)
{
  // offered by the Properties menu, made when first opened (#1552)
  if (!p_mgr.GetPane(name).IsOk() && name == "Isotope Pattern" &&
      p_calculation && p_propertyMenu->FindItem(name) != wxNOT_FOUND)
    createPropertyPanel(name.ToStdString());
  wxAuiPaneInfo &pane = p_mgr.GetPane(name);
  if (!pane.IsOk()) return false;
  pane.Show(true);
  if (p_panelMode == PANELS_DETAIL &&
      paneGroup(pane) == GROUP_PROPERTIES) {
    setDetail(pane.window);
  } else if (p_panelMode == PANELS_ACCORDION &&
             paneGroup(pane) == GROUP_PROPERTIES) {
    accordionNormalize(pane.window);
  }
  for (int i = 0; i < p_propertyMenu->GetMenuItemCount(); i++) {
    wxMenuItem *item = p_propertyMenu->FindItemByPosition(i);
    if (item != 0 && item->GetItemLabelText() == name) {
      item->Check(true);
      break;
    }
  }
  //  Test hook: a floating panel of this size (headless screenshots of a small window).
  if (const char *size = testSize ? getenv("ECCE_OPEN_PANEL_SIZE") : 0) {
    int w = 0, h = 0;
    if (sscanf(size, "%dx%d", &w, &h) == 2 && w > 0 && h > 0)
      pane.FloatingSize(w, h).BestSize(w, h);
  }
  p_stayCollapsed = testSize && getenv("ECCE_PANEL_COLLAPSED") != 0;
  updatePanes(true);
  p_stayCollapsed = false;
  focusShownPanel(pane.window);
  return true;
}

void Builder::createPropertyPanel(const string& name)
{
  PanelBuildGuard buildGuard(p_panelBuildDepth);  // see OnChildFocus (#111)
  PropertyPanelFactory &ppf = PropertyPanelFactory::getPropertyPanelFactory();
  PropertyPanel *panel = ppf.createPropertyPanel(name);
  if (!panel) {
    wxLogError("Could not get PropertyPanel with name %s", name.c_str());
    return;
  }

  // Panel relevance is mostly based on static information found in the
  // PropertyPanelDescriptor.xml and whether the given calculation
  // reports certain property keys.  However, there are some cases where
  // dynamic information is needed to determine relevance.
  if (!panel->isRelevant(p_calculation)) {
    // A silent drop here costs a whole investigation (#171) -- the menu
    // entry vanishes with no other trace.
    if (getenv("ECCE_DEBUG_PANELS")) {
      fprintf(stderr, "[PANELS] %s dropped: isRelevant() false\n",
              name.c_str());
    }
    delete panel;
    return;
  }

  // Some of the panels are viz tools
  WxVizTool *viztool = 0;
  if ((viztool = dynamic_cast<WxVizTool*>(panel))) {
    viztool->connectToolKitFW(this);
  }
  
  // Created hidden: a shown child of the frame sits at its (0,0), over the
  // viewer, until AUI places it.
  panel->Hide();
  panel->Create(p_calculation, this, wxID_ANY);
  panel->SetMinSize(wxSize(400,-1));

  addPropertyPanel(panel, name);
}


void Builder::removePropertyPanels(const string& context)
{
  string contextToClose = context;
  if (context.empty()) {
    contextToClose = p_calculation->getURL();
  }

  set<PropertyPanel*> panels =
      PropertyPanel::getPanels(contextToClose, "", this);
  set<PropertyPanel*>::iterator panelIt;
  for (panelIt = panels.begin(); panelIt != panels.end(); ++panelIt) {
    p_folded.erase(*panelIt);
    p_tabHidden.erase(*panelIt);
    p_columnSeen.erase(*panelIt);
    p_baseProportion.erase(*panelIt);
    p_propertyPanelInfo.erase(*panelIt);
    if (p_detail == *panelIt) p_detail = 0;
    if (p_accordionOpen == *panelIt) p_accordionOpen = 0;
    p_mgr.DetachPane(*panelIt);
    (*panelIt)->Destroy();
  }
}


// Panels take their overlays out of the viewer in their destructors, so
// they must go while the viewer exists: the frame's own child teardown
// may delete the viewer's panel first (#1135).  Only this Builder's panes;
// the PropertyPanel registry is shared by every Builder in the process.
void Builder::destroyOwnPropertyPanels()
{
  vector<PropertyPanel*> mine;
  wxAuiPaneInfoArray& panes = p_mgr.GetAllPanes();
  for (size_t i = 0; i < panes.GetCount(); i++)
    if (PropertyPanel *panel = dynamic_cast<PropertyPanel*>(panes[i].window))
      mine.push_back(panel);
  if (mine.empty()) return;
  for (PropertyPanel *panel : mine) {
    if (VizPropertyPanel *viz = dynamic_cast<VizPropertyPanel*>(panel))
      viz->setFocus(false);
    p_folded.erase(panel);
    p_tabHidden.erase(panel);
    p_columnSeen.erase(panel);
    p_baseProportion.erase(panel);
    p_propertyPanelInfo.erase(panel);
    if (p_detail == panel) p_detail = 0;
    if (p_accordionOpen == panel) p_accordionOpen = 0;
    p_mgr.DetachPane(panel);
    panel->Destroy();
  }
  if (!IsBeingDeleted()) p_mgr.Update();
}


// @todo
// Move all the swap bitmap code here
void Builder::toggleTool(int id, bool isChecked)
{
  if (id == ViewerEvtHandler::ID_CAMERA_TYPE) {
    p_cameraButton->setSvg(isChecked ? ORTHO_SVG : PERSP_SVG);
  }
  else if (id == ViewerEvtHandler::ID_AUTO_NORMALIZE) {
    p_centerLockButton->setSvg(isChecked ? "svg/center-view-lock.svg" : "svg/center-view-unlock.svg");
  }
  else if (p_modeToolbar->FindById(id)) {
    p_modeToolbar->ToggleTool(id, isChecked);
  }
  else if (p_viewToolbar->FindById(id)) {
    p_viewToolbar->ToggleTool(id, isChecked);

    //  The depth-cue tool is a toggle: its pressed look says which state
    //  it is in, so the icon stays the same.
  }
  else if (p_styleToolbar->FindById(id)) {
    p_styleToolbar->ToggleTool(id, isChecked);
  }
}


bool Builder::getToolState(int id) const
{
  wxMenuItem * item = GetMenuBar()->FindItem(id);
  if (item && item->IsCheckable())
    return item->IsChecked();
  return false;
}


void Builder::pertabPrefsMCB()
{
  updateElementIcon();
  p_sgMgr->loadAtomColors();  
  p_pertab->setElements();
}


void Builder::urlRenameMCB(JMSMessage& msg)
{
  string oldURL = msg.getProperty("oldurl");
  string newURL = msg.getProperty("newurl");
  
  bool needUpdate = false;
  // if any of our calculations were affected by the rename
  // update the resource pool
  map<string, IPropCalculation*>::iterator iter;
  for (iter = p_calculations.begin(); iter != p_calculations.end(); iter++) {
    if (EcceURL(iter->first).isChildOrMe(oldURL)) {
      EDSIFactory::renamePoolResource(oldURL, newURL);
      needUpdate = true;
      break;
    }
  }

  if (!needUpdate) return;

  // one or more of our calculations were affected by the rename
  // note that if we have a Resource*, its URL already reflects the alteration
  for (iter = p_calculations.begin(); iter != p_calculations.end(); /*no inc*/) {
    if (EcceURL(iter->first).isChildOrMe(oldURL)) {
      string oldContext = iter->first;
      setContext(oldContext);
      wxLogWarning("The current calculation or one of its ancestors "
                   "was renamed.");
      if (dynamic_cast<Resource*>(p_calculation)) {
        string newContext = p_calculation->getURL().toString();
        p_calculations[newContext] = p_calculation;
        p_calculations.erase(iter++);
        ewxTool::setContext(newContext);
        p_contextHistory->RenameContext(oldContext, newContext);
        p_contextPanel->RenameContext(oldContext, newContext);
        p_commandManagers[newContext] = p_commandManagers[oldContext];
        p_commandManagers.erase(oldContext);
        p_sgMgr->renameSceneGraph(oldContext, newContext);
      } else {
        // TODO What if we have a non-Resource?  Would we event get a rename MCB?
      }
    } else {
      iter++;
    }
  }
}


void Builder::urlRemoveMCB(JMSMessage& msg)
{
  string urlstr = msg.getProperty("url");

  bool needUpdate = false;
  map<string, IPropCalculation*>::iterator iter;
  for (iter = p_calculations.begin(); iter != p_calculations.end(); /*no inc*/) {
    if (EcceURL(iter->first).isChildOrMe(urlstr)) {
      needUpdate = true;
      string oldContext = iter->first;
      setContext(iter->first);
      if (dynamic_cast<Resource*>(p_calculation)) {
        // create a new DefaultCalculation, but maintain the same SG
        // and command manager
        IPropCalculation *calc = new DefaultCalculation();
        string newContext = calc->getURL().toString();
        p_calculations[newContext] = calc;
        p_calculations.erase(iter++);
        p_contextHistory->RenameContext(oldContext, newContext);
        p_contextPanel->RenameContext(oldContext, newContext);
        p_commandManagers[newContext] = p_commandManagers[oldContext];
        p_commandManagers.erase(oldContext);
        p_sgMgr->renameSceneGraph(oldContext, newContext);
        setContext(newContext);
        wxLogWarning("%s or one of its ancestors was removed. "
                     "The chemical system was transferred to %s.",
                     oldContext.c_str(), newContext.c_str());
      } else {
        // TODO What if we have a non-Resource?  Would we event get a remove MCB?
      }
    } else {
      iter++;
    }
  }

  if (needUpdate) EDSIFactory::removePoolResource(urlstr);
}


/**
 * MCB for runstate changes.
 * Only updates UI if the changed IPropCalculation is the current context.
 */
void Builder::tellPullPanels(const string& url)
{
  if (!p_calculation) return;
  for (PropertyPanel *p :
       PropertyPanel::getPanels(p_calculation->getURL().toString(), "", this))
    if (PullPanel *pull = dynamic_cast<PullPanel*>(p)) pull->taskChanged(url);
}


void Builder::openLauncher(const string& url)
{
  //  A tab or window of this program where there is one, else the gateway
  //  starts the Launcher.
  if (InProcessTools::handles(LAUNCHER)) {
    JMSMessage *req = newMessage();
    req->addProperty("appname", LAUNCHER);
    req->addIntProperty("forcenew", 0);
    req->addProperty("calcurl", url);
    InProcessTools::open(*req);
    delete req;
    return;
  }
  Target gateway(GATEWAY, "");
  JMSMessage *msg = newMessage(gateway);
  msg->addProperty("appname", LAUNCHER);
  msg->addIntProperty("forcenew", 0);
  msg->addProperty("calcurl", url);
  publish("ecce_get_app", *msg);
  delete msg;
}


void Builder::urlStateMCB(JMSMessage& msg)
{
  string urlstr = msg.getProperty("url");

  // if any of our calculations were affected by the state change
  // update the resource pool
  map<string, IPropCalculation*>::iterator iter = p_calculations.find(urlstr);
  if (iter == p_calculations.end()) { tellPullPanels(urlstr); return; }

  IPropCalculation *calc = iter->second;
  TaskJob * taskjob = dynamic_cast<TaskJob*>(calc);
  if (taskjob) {
    EDSIFactory::changePoolResource(urlstr);
    ResourceDescriptor::RUNSTATE state = taskjob->getState();
    if (state < ResourceDescriptor::STATE_SUBMITTED) {
      p_showedLastStep.erase(urlstr);
      removePropertyPanels(urlstr);
    } else if (state > ResourceDescriptor::STATE_READY) {
      set<PropertyPanel*> panels = PropertyPanel::getPanels(urlstr, "", this);
      set<PropertyPanel*>::iterator panel;
      for (panel = panels.begin(); panel != panels.end(); ++panel) {
        (*panel)->stateChange(state);
      }
    }
  }

  // let's not forget to refresh the UI if the current experiment changed state
  if (p_calculation->getURL() == urlstr) {
    // overkill?  At the very least it calls updatePropertyMenus
    // which will find and create any missing ones
    updateUI(); // overkill?
  }
}


/**
 * A property was modified or a new property created.  Notify
 * all related PropertyPanels.
 */
void Builder::propertyChangeMCB(JMSMessage& msg)
{
  string urlstr = msg.getProperty("url");
  //cout << "Builder::propertyChangeMCB" << endl;
  //cout << "url   = " << urlstr << endl;
  //cout << "name  = " << msg.getProperty("name") << endl;
  //cout << "value = " << msg.getProperty("value") << endl;

  // Don't process it if we are the ones that sent it.
  // This happens with the "isReviewed" property.
  // In one process (#983) the bare pid is every tool's: the sender is this
  // Builder if it is its own publisher or its window's dispatcher.
  const string from = msg.getSender().getID();
  if (MqttLink::localDelivery()) {
    if ((from == getMyID() && msg.getSender().getName() == JMSPublisher::getMyName()) ||
        (p_msgs && from == p_msgs->getMyID()))
      return;
  } else if (from == getMyID()) return;
  propertyChanged(urlstr, msg.getProperty("name"), msg.getProperty("value"));
}


void Builder::propertyChanged(const string& urlstr, const string& propName,
                              const string& value)
{
  //  A running job delivers properties one at a time and each one can
  //  create a panel; none of them may steal the viewer (#111).
  PanelBuildGuard buildGuard(p_panelBuildDepth);
  // See if this change applies to one of our current calcs
  map<string, IPropCalculation*>::iterator iter = p_calculations.find(urlstr);
  if (propName.compare(0, 11, "WINDOWSTATE") == 0) tellPullPanels(urlstr);
  if (iter == p_calculations.end()) return;

  if (propName == "structure") {
    // The user's own unsaved changes stay.
    if (isDirty(iter->second)) return;
    p_structureReplaced.insert(urlstr);
    if (p_calculation && p_calculation->getURL() == urlstr) {
      p_quietReload = true;
      setContext(urlstr);
      p_quietReload = false;
    }
    return;
  }

  bool needUpate = false;
  IPropCalculation *calc = iter->second;
  string key = propName;

  string token;
  StringTokenizer tokenizer(key);
  vector<string> keylist;
  while (!(token=tokenizer.next()).empty()) {
    keylist.push_back(token);
  }

  // if we don't have a property key, no need to continue
  if (keylist.empty()) return;

  key = keylist[0];
  calc->updateProperty(key, value);

  //  Orbitals of a running Opt+Freq belong to the optimised structure, but
  //  the Viewer may still hold the starting atoms (#602).  Once per run,
  //  and never over a step the user picked or is playing.
  TaskJob *runJob = dynamic_cast<TaskJob*>(calc);
  if (key == "MO" && runJob && calc == p_calculation &&
      runJob->getState() < ResourceDescriptor::STATE_COMPLETED &&
      p_showedLastStep.insert(urlstr).second) {
    bool leave = false;
    for (VizPropertyPanel *p : VizPropertyPanel::getPanels(urlstr, "", this)) {
      if (p->isPlaying() || p->hasFocus()) leave = true;
    }
    if (!leave && getSG() && getSG()->getFragment()) {
      Command *cmd = new ShowFragCmd("Load", getSG(), p_calculation);
      cmd->getParameter("index")->setInteger(-1);
      execute(cmd);
    }
  }
  set<PropertyPanel*> panels =
          PropertyPanel::getPanelsForPropertyName(urlstr, key, this);
  set<PropertyPanel*>::iterator panel;
  for (panel = panels.begin(); panel != panels.end(); ++panel) {
    (*panel)->propertyUpdate(propName);
  }
  PropertyPanelFactory &ppf = PropertyPanelFactory::getPropertyPanelFactory();
  set<string> names = ppf.getPanelNamesForProperties(vector<string>(1,key));
  set<string>::iterator name;
  for (name = names.begin(); name != names.end(); ++name) {
    if (!PropertyPanel::panelExists(urlstr, *name, this)) {
      // In this case, we don't have one of these yet
      // so we'll have to add it.

      // GDB 2/26/13  Don't create a property panel for the Metadynamics plots
      // here at all.  It ends up crashing out and the one in
      // updatePropertyMenus works properly and is called both running a live
      // calculation and invoking the viewer on a completed calculation.  For
      // a live calculation this is because the property panel is only
      // created at the very end of the run since it involves parsing a file
      // other than the primary one.  Lucked out on that as far as simplifying
      // the hack to just this spot.
      if (name->find("Metadynamics Potential")==string::npos &&
          calc->getProperty(key)) {
      //if (calc->getProperty(key)) {
        createPropertyPanel(*name);
        needUpate = true;
      }
    }
  }

  if (needUpate) {
    // So that a panel created as the job finishes reaches the Properties index.
    refreshColumn();
    updatePropertyIndex();
    updatePanes();
  }
}


void Builder::deleteSelection()
{
   SGFragment *frag = getSG() ? getSG()->getFragment() : 0;
   if (getenv("ECCE_DEBUG_PANELS")) {
      fprintf(stderr, "[BUILDER] delete: %d atoms, %d bonds selected\n",
              frag ? (int)frag->m_atomHighLight.size() : -1,
              frag ? (int)frag->m_bondHighLight.size() : -1);
   }
   Command *cmd = new DeleteCmd("Delete Selection", getSG());
   execute(cmd);
}


void Builder::quit(const bool& allowCancel)
{
  //  Its save question runs a modal loop, in which another close request
  //  (a second ecce_quit handler, #983) could start a second quit: both
  //  would ask and both Destroy().
  if (p_quitting) {
    fprintf(stderr, "Builder: quit already in progress\n");
    return;
  }
  p_quitting = true;
  struct Reset { bool &f; ~Reset() { f = false; } } reset{p_quitting};
  int ret = wxID_YES;
  long buttonFlags = wxYES_NO | wxYES_DEFAULT | wxICON_QUESTION;
  buttonFlags |= allowCancel ? wxCANCEL : 0;
  ewxMessageDialog dlg(this, "The current calculation has unsaved changes!  "
                       "Do you want to save changes before quitting?",
                       "Save Builder Changes?", buttonFlags);

  map<string, IPropCalculation*>::iterator iter;
  for (iter = p_calculations.begin(); iter != p_calculations.end(); iter++) {
    IPropCalculation *calc = iter->second;
    if (isDirty(calc)) {
      setContext(iter->first); // to show GUI to user
      ret = dlg.ShowModal();
      if (ret == wxID_YES) {
        bool saved = false;
        //  Submitted after the edit: only a copy can keep the change.
        if (dynamic_cast<DefaultCalculation*>(p_calculation) || isReadOnly()) {
          saved = doSaveAs();
        } else {
          saved = doSave();
        }
        //  Not stored after all (Save As dismissed, a refusal): closing
        //  would lose the edit, so it counts as Cancel (#1291).
        if (!saved && allowCancel) ret = wxID_CANCEL;
      }
      if (ret == wxID_CANCEL) {
        break;
      }
    }
    // delete the entire calculation if it was a transient import
    if (isImport(calc)) {
      EDSI *edsi = EDSIFactory::getEDSI(calc->getURL());
      edsi->removeResource();
    }
  }

  //  Cancel keeps the window as it was: no panel wind-down and no yield,
  //  which would run a close queued meanwhile while p_closing is still set
  //  ("close already in progress", the second Quit lost).
  if (ret != wxID_CANCEL) {
    //  Winding down the panels would draw the scene again, unseen.
    if (p_viewer) p_viewer->stopDrawing();
    // unset focus of all viz prop panels
    // this fixes seg fault if we're animating a trj, geom trace, vib, etc
    set<VizPropertyPanel*> panels = VizPropertyPanel::getPanels("", "", this);
    set<VizPropertyPanel*>::iterator panel;
    for (panel = panels.begin(); panel != panels.end(); ++panel) {
      (*panel)->setFocus(false);
    }
    ::wxYieldIfNeeded();

    // GDB 1/22/09 Tired of seg faults so lets see if we can exit ungracefully
    // to avoid that annoyance
    // Destroy();
    // exit() still runs full C++/shared-library static destructor teardown
    // (__cxa_finalize/_dl_fini), which is exactly where the segfault this
    // comment is talking about actually happens (confirmed via a real
    // core dump: crash inside libwx_gtk3u_core's own global destructors,
    // reached from exit() -> __run_exit_handlers -> _dl_fini). _exit()
    // skips all of that and terminates immediately, which is what "exit
    // ungracefully" actually needs.
    if (p_inProcess) {
      // Other windows share the process (#983): close this one only.
      Destroy();
      return;
    }
    _exit(0);
  }
}

/**
 * Does solvent/solute mixed display style if there is solvent
 */
bool Builder::createSolventSoluteStyles(SGFragment& frag)
{
   bool ret = false;

   int lastSoluteAtom = frag.getFirstSolventAtomIndex() - 1;
   if (lastSoluteAtom > 0) {
      ret = true;

      ewxConfig *config = ewxConfig::getConfig("vizstyles.ini");
      int numAtoms = frag.numAtoms();
      int i;

      for (i=0; i<=lastSoluteAtom; i++) {
         frag.m_atomHighLight.push_back(i);
         const vector<TBond*>& abonds = frag.atomRef(i)->bondList();
         for (unsigned int bdx=0; bdx<abonds.size(); bdx++) {
            frag.m_bondHighLight.push_back(abonds[bdx]->index());
         }
      }

      Command *cmd = new CSStyleCmd("Set style", &getSceneGraph());

      // Solute atoms will be made CPK only if they are wireframe
      // First, check for any wireframe style
      bool isWire = false;
      for (i=0; i<=lastSoluteAtom; i++) {
        if (frag.atomRef(i)->displayStyle().getStyle()
                  == DisplayStyle::WIRE) {
          isWire = true;
          break;
        }
      }
      // Only set the descriptor parameters if the display style is
      // being overriden to CPK.  Otherwise, render in the current style
      if (isWire) {
         string cpkconfig = config->Read("/CPK").ToStdString();
         DisplayDescriptor *cpk = 0;
         if (cpkconfig != "") {
            cpk = new DisplayDescriptor(cpkconfig);
         } else {
            cpk = new DisplayDescriptor("Solute", "CPK", "Element");
         }
         cmd->getParameter("descriptor")->setString(cpk->toString());
         delete cpk;
      } else {
         // Restore from styles preferences
         ewxConfig *wxbuilder_ini = ewxConfig::getConfig("wxbuilder.ini");
         string style = wxbuilder_ini->Read("/DefaultStyle", "CPK").ToStdString();
         string styledd = wxbuilder_ini->Read(style).ToStdString();
         string scheme = "Element";
         DisplayDescriptor *dd = 0;
         if (styledd != "")
           dd = new DisplayDescriptor(styledd);
         else
           dd = new DisplayDescriptor("default", style, scheme);
         if (!dd->isValid(dd->getStyle(),dd->getColorScheme(),frag.numResidues()>0))
         {
           dd->setColorScheme(dd->getDefaultColorScheme(dd->getStyle()));
         }
         cmd->getParameter("descriptor")->setString(dd->toString());
         delete dd;
      }

      cmd->getParameter("all")->setBoolean(false);
      //execute(cmd);
      cmd->execute();
      frag.m_atomHighLight.clear();
      frag.m_bondHighLight.clear();

      //
      // Solvent atoms will be made wireframe
      //
      DisplayDescriptor *wire = 0;
      string wireconfig = config->Read("/Wireframe").ToStdString();
      if (wireconfig != "") {
         wire = new DisplayDescriptor(wireconfig.c_str());
      } else {
         wire = new DisplayDescriptor("Solvent", "Wireframe", "Element");
      }
      for (i=lastSoluteAtom+1; i<numAtoms; i++) {
         frag.m_atomHighLight.push_back(i);
         const vector<TBond*>& bonds = frag.atomRef(i)->bondList();
         for (unsigned int bdx=0; bdx<bonds.size(); bdx++) {
            frag.m_bondHighLight.push_back(bonds[bdx]->index());
         }
      }
      cmd = new CSStyleCmd("Set style", &getSceneGraph());
      cmd->getParameter("descriptor")->setString(wire->toString());
      cmd->getParameter("all")->setBoolean(false);
      //execute(cmd);
      cmd->execute();
      delete wire;
      //  The highlight was only the style commands' argument.
      frag.m_atomHighLight.clear();
      frag.m_bondHighLight.clear();
      publishSelection();
   } else {

      /*
      // Not sure we need to do this
      DisplayStyle mainstyle = frag.getMainDisplayStyle();
      ewxConfig *wxbuilder_ini = ewxConfig::getConfig("wxbuilder.ini");
      string style = wxbuilder_ini->Read(style).c_str();
      DisplayDescriptor styledd(style);
      Command *cmd = new CSStyleCmd("Set style", &getSceneGraph());
      cmd->getParameter("descriptor")->setString(styledd.toString());
      cmd->getParameter("all")->setBoolean(true);
      cmd->execute();
      */
   }

   return ret;
}



/**
 */
void Builder::moveStartCB(void *userData, SoDragger *dragger)
{
  Builder *fw = (Builder *)userData;
  FragAssignCmd * cmd = new FragAssignCmd("Move Atoms",
                                          &(fw->getSceneGraph()));
  fw->execute(cmd);
  fw->p_groupKeeper.begin(fw->getSceneGraph());
}


/**
 * This is invoked when the user does a MB release (ie they are finished
 * rotating.  This gives us a chance to make sure the values in the table
 * are up to date.  See moveStartMoveCB().  It cannot update the
 * table each time for performance reasons.
 */
void Builder::moveEndCB(void *userData, SoDragger *dragger)
{
  Builder *fw = static_cast<Builder*>(userData);
  PublishingBuilderMark publishing(fw);
  fw->p_groupKeeper.end(fw->getSceneGraph());
  EventDispatcher::getDispatcher().publish(Event("GeomChange"));
}


/**
 * Respond to the move callback from the dragger manipulator.
 */
void Builder::moveCB(void *userData, SoDragger *dragger)
{
  SGContainer & sg =  ((Builder * ) userData)->getSceneGraph();
  SGFragment *frag = sg.getFragment();

  if (frag->getNumberOfAtoms() > 0) {
    AtomRTDragger *  dd = (AtomRTDragger *) dragger;

    // translate atoms
    int at;
    SbVec3f atom, vec_t;
    double coords[3];
    float x,y,z;
    SbRotation rot_t;

    int cnt = dd->m_selected.size();
    for (int j=0 ; j < cnt  ; j++) {
      at = ((Fragment*)frag)->atomIndex(*( dd->m_selected[j]));
      if (at == INT_MAX) continue;
      atom = frag->getAtomCoordinates(at);
      vec_t = dd->translation.getValue();

      atom = atom -  dd->m_save_scale * dd->m_old_trans;
      atom  = atom - dd->m_center;

      rot_t =  dd->rotation.getValue();
      dd->m_old_rot.multVec(atom,atom);
      rot_t.multVec(atom,atom);

      atom = atom + dd->m_center;
      atom = atom  +  dd->m_save_scale *  vec_t;

      atom.getValue(x, y, z);
      coords[0] = (double)x;
      coords[1] = (double)y;
      coords[2] = (double)z;
      frag->changeCoords(at, coords);
    }
    dd->m_old_trans = dd->translation.getValue();
    dd->m_old_rot = rot_t.invert();
    sg.touchChemDisplay();

    dd->m_alert = true;
    MoveAction act;
    act.apply(sg.getTopRotManip());
    act.apply(sg.getTopManip());
    act.apply(sg.getTopLabel());
    act.apply(sg.getTopLine());
    dd->m_alert = false;
  }

  // TODO Update the text table
  /*
    static int cnt = 0;
    if (cnt++ > updateInterval) {
    if (vrExpt->getTable()) vrExpt->getTable()->refresh();
    cnt=0;
    }
  */
}


/**
 * Unless this become too costly, add undo object for every rotate
 * action.
 */
void Builder::rotateStartCB(void *userData, SoDragger *dragger)
{
  Builder *fw = (Builder *)userData;
  FragAssignCmd * cmd = new FragAssignCmd("Rotate Atoms",
                                          &(fw->getSceneGraph()));
  fw->execute(cmd);
  fw->p_groupKeeper.begin(fw->getSceneGraph());
}


/**
 * This is invoked when the user does a MB release (ie they are finished
 * rotating.  This gives us a chance to make sure the values in the table
 * are up to date.  See insertMoveAtoms_moveCB().  It cannot update the
 * table each time for performance reasons.
 */
void Builder::rotateEndCB(void *userData, SoDragger *dragger)
{
  Builder *fw = static_cast<Builder*>(userData);
  PublishingBuilderMark publishing(fw);
  fw->p_groupKeeper.end(fw->getSceneGraph());
  EventDispatcher::getDispatcher().publish(Event("GeomChange"));
}


/**
 * Respond to the move callback from the dragger manipulator.
 */
void Builder::rotateCB(void *userData, SoDragger *dragger)
{
  SGContainer & sg =  ((Builder * ) userData)->getSceneGraph();
  SGFragment *frag = sg.getFragment();

  if (frag) {
    AtomRotDragger *  dd = (AtomRotDragger *) dragger;

    SbRotation rot_t;
    SbVec3f axis;
    float ang,x,y,z;

    rot_t =  dd->rotation.getValue();

    rot_t.getValue(axis,ang);
    ang = ang*180/M_PI;
    axis.getValue(x,y,z);
    if (z < 0) ang = 360 -ang;

    frag->rotateAboutBond(dd->atom1(),dd->atom2(),
                          (double)(ang-dd->getRotAngle()));

    MoveAction act;
    act.apply(sg.getTopRotManip());
    act.apply(sg.getTopManip());
    act.apply(sg.getTopLabel());
    act.apply(sg.getTopLine());

    dd->setRotAngle(ang);
    sg.touchChemDisplay();
  }
}

///////////////////// WxCalcImportClient virtuals ///////////////////////////

///////////////////////////////////////////////////////////////////////////
// Create an IPropCalculation object from the current url.  This is where
// the imported calc will be located.
///////////////////////////////////////////////////////////////////////////
TaskJob *Builder::getContainer(const string& name)
{
  TaskJob *ret = 0;

  // Create imported calculation within the user's home folder
  EDSIServerCentral servers;
  EcceURL userurl = servers.getDefaultUserHome();
  Resource *parentRes = EDSIFactory::getResource(userurl);

  if (parentRes != 0) {
    Resource *childRes = 0;

    try {
      childRes = parentRes->createChild(name,
              ResourceDescriptor::RT_VIRTUAL_DOCUMENT,
              ResourceDescriptor::CT_CALCULATION,
              ResourceDescriptor::AT_UNDEFINED);
    }
    catch (InvalidException& ex) {
      // create resource failed, let it fall through
      //cerr << "EDSIFactory::createResource failed :: " << ex.what() << endl;
    }

    if (childRes != 0) {
      ret = dynamic_cast<TaskJob*>(childRes);
    }
  }

  return ret;
}


void Builder::importValidationComplete(TaskJob *ipc, bool status,
                                       string message)
{
  if (!status) {
    if (ipc != 0) {
      // Remove the problem calculation, here too: the next import of the same
      // name would get this one's stored properties.
      const EcceURL url = ipc->getURL();
      EDSI *edsi = EDSIFactory::getEDSI(url);
      if (edsi->removeResource()) EDSIFactory::removePoolResource(url);
    }
    showMessage(message, true);
  } else {
    if (message != "")
      showMessage(message, false);

    message = "Calculation output currently being imported--Viewer will be slow to respond.";
    showMessage(message, false);

    // set context to the calculation being imported
    if (CalculationFactory::canOpen(ipc->getURL())) {
      setContext(ipc->getURL());
      // override default import flag setting of false
      setImport(true);
    }
  }
}

